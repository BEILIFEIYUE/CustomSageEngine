/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2025 Electronic Arts Inc.
**
**	This program is free software: you can redistribute it and/or modify
**	it under the terms of the GNU General Public License as published by
**	the Free Software Foundation, either version 3 of the License, or
**	(at your option) any later version.
**
**	This program is distributed in the hope that it will be useful,
**	but WITHOUT ANY WARRANTY; without even the implied warranty of
**	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
**	GNU General Public License for more details.
**
**	You should have received a copy of the GNU General Public License
**	along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/


// SageGameData.cpp -- the global game data of a SAGE game as engine INI blocks. See SageGameData.h.
//
// The assets are read by field name, through the current game's compiled layout (TokenObject::root,
// Common/SageXmlView.h), so the same code reads Red Alert 3's, Uprising's and Command & Conquer 3's.

#include "Common/SageGameData.h"
#include "Common/LogicSwitch.h"
#include "Common/SageGame.h"
#include "Common/SageTokenized.h"
#include "Common/SageEnums.h"	// (base package 2a M-32) the KindOf / status names of the victory filters

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <set>

namespace Sage
{

namespace
{

/// an asset as a structure of the current game's layout; invalid when it is not loaded
TokenObject view(const Asset *a)
{
	return a && a->data ? TokenObject::root(*a) : TokenObject();
}

/// Color3 / Color4 values are stored as bytes B, G, R(, A)
std::string rgb(const TokenObject &t, const char *field)
{
	const uint32_t off = t.offset(field);
	const Asset *a = t.asset();
	char buf[48];
	if (!off || !a || off + 3 > a->size)
		return "R:0 G:0 B:0";
	snprintf(buf, sizeof(buf), "R:%u G:%u B:%u", a->data[off + 2], a->data[off + 1], a->data[off + 0]);
	return buf;
}

// PlayerTemplate Type (PlayerTemplateType: NONPLAYABLE, PLAYABLE, OBSERVER, RANDOM, COMMENTATOR, NULL)
enum
{
	PT_NONPLAYABLE = 0,
	PT_PLAYABLE = 1,
	PT_OBSERVER = 2,
};

/// the instance id a reference slot names: a strong reference (an index into the asset's references, loaded or not) or
/// a weak one (the hash); 0 when not set
uint32_t refId(const Asset &a, uint32_t slot, const char *type)
{
	if (!a.data || !slot || slot + 4 > a.size)
		return 0;
	const uint32_t v = a.u32(slot);
	if (v >= 1 && v <= a.refCount && a.refs && a.refs[v - 1].typeId == hash(type))
		return a.refs[v - 1].instanceId;
	return v;
}

/// the same for a field
uint32_t refId(const TokenObject &t, const char *field, const char *type)
{
	return t.asset() ? refId(*t.asset(), t.offset(field), type) : 0;
}

/// (rules 4, base package 2a M-32) an ObjectFilter (a structure in an asset) as the engine's filter line (GameLogic/WeaponEffect.h
/// WeaponObjectFilter; as the object importer's Importer::objectFilter): the rule, +KINDOF / -KINDOF by the data's names, the
/// relationships, +STATUS: / -STATUS:, +THING: / -THING:
std::string victoryFilterLine(const AssetFinder &find, const TokenObject &f)
{
	static const char *const RULES[] = {"UNPARSED", "ALL", "ANY", "NONE"};
	const int rule = f.has("Rule") ? f.getInt("Rule", 3) : 3;
	std::string s = RULES[rule >= 0 && rule < 4 ? rule : 3];
	auto on = [](const std::vector<uint32_t> &words, int bit)
	{
		return bit >= 0 && (size_t)(bit / 32) < words.size() && (words[bit / 32] >> (bit % 32) & 1) != 0;
	};
	for (const char *sign : {"+", "-"})
	{
		const std::vector<uint32_t> kinds = f.getFlags(sign[0] == '+' ? "Include" : "Exclude", KindOfWords);
		for (const EnumName *e = KindOfNames; e->name; ++e)
			if (on(kinds, e->value))
				s += std::string(" ") + sign + e->name;
	}
	static const char *const RELATIONS[] = {"ALLIES", "ENEMIES", "NEUTRAL", "SAME_PLAYER"};
	const std::vector<uint32_t> rel = f.getFlags("Relationship", 1);
	for (int k = 0; k < 4; ++k)
		if (on(rel, k))
			s += std::string(" ") + RELATIONS[k];
	for (const char *sign : {"+", "-"})
	{
		const std::vector<uint32_t> st = f.getFlags(sign[0] == '+' ? "StatusBitFlags" : "StatusBitFlagsExclude", ObjectStatusWords);
		for (const EnumName *e = ObjectStatusNames; e->name; ++e)
			if (on(st, e->value))
				s += std::string(" ") + sign + "STATUS:" + e->name;
	}
	for (const char *sign : {"+", "-"})
		for (uint32_t id : f.ids(sign[0] == '+' ? "IncludeThing" : "ExcludeThing"))
			if (const Asset *go = find ? find("GameObject", id) : nullptr)
				s += std::string(" ") + sign + "THING:" + objectName(go->instanceName());
	return s;
}

/// the asset of a type the game has one of: by its usual name, else the first there is
const Asset *single(AssetDatabase &db, const char *type, const char *name)
{
	if (const Asset *a = db.find(type, name))
		return a;
	for (const Asset *listed : db.all(hash(type)))
		if (const Asset *a = db.find(listed->typeId, listed->instanceId))
			return a;
	return nullptr;
}

/// "PlayerTemplate <name>" ... "End" blocks of an INI text: name, then key = value (comments and #defines left out; 1.1.5:
/// a block with no name, "GameData", too)
struct IniBlock
{
	std::string name;
	std::vector<std::pair<std::string, std::string>> fields;
	std::string get(const char *key) const
	{
		for (const auto &f : fields)
			if (strcmp(f.first.c_str(), key) == 0)
				return f.second;
		return std::string();
	}
};

std::vector<IniBlock> iniBlocks(const std::string &text, const char *kind)
{
	std::vector<IniBlock> out;
	IniBlock *cur = nullptr;
	size_t pos = 0;
	auto trim = [](std::string s)
	{
		const size_t a = s.find_first_not_of(" \t\r");
		const size_t b = s.find_last_not_of(" \t\r");
		return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
	};
	while (pos < text.size())
	{
		size_t eol = text.find('\n', pos);
		if (eol == std::string::npos)
			eol = text.size();
		std::string line = text.substr(pos, eol - pos);
		pos = eol + 1;
		const size_t comment = line.find_first_of(";");
		if (comment != std::string::npos)
			line.erase(comment);
		const size_t slashes = line.find("//");
		if (slashes != std::string::npos)
			line.erase(slashes);
		line = trim(line);
		if (line.empty() || line[0] == '#')
			continue;
		if (!cur)
		{
			const size_t n = strlen(kind);
			if (line.compare(0, n, kind) == 0 && (line.size() == n || line[n] == ' ' || line[n] == '\t'))
			{
				out.push_back(IniBlock());
				cur = &out.back();
				cur->name = trim(line.substr(n));
			}
			continue;
		}
		if (line == "End" || line == "END")
		{
			cur = nullptr;
			continue;
		}
		const size_t eq = line.find('=');
		if (eq != std::string::npos)
			cur->fields.push_back(std::make_pair(trim(line.substr(0, eq)), trim(line.substr(eq + 1))));
	}
	return out;
}

} // namespace

void writeGameDataIni(AssetDatabase &db, const AssetFinder &find, GameDataIni &out, const std::string *playerTemplateIni,
                      const std::string *gameDataIni)
{
	// --- factions: the engine knows a few by name (FactionCivilian, FactionObserver)
	struct Faction
	{
		const char *ra3;
		const char *engine;
		const char *side;
	};
	static const Faction ra3Factions[] = {
		{"Allies", "FactionAllies", "Allies"},
		{"Soviet", "FactionSoviet", "Soviet"},
		{"Japan", "FactionJapan", "Japan"},
		{"Civilian", "FactionCivilian", "Civilian"},
		{"Observer", "FactionObserver", "Observer"},
	};
	static const Faction dualRauFactions[] = {
		{"Allies", "FactionRAUAllies", "RAUAllies"},
		{"Soviet", "FactionRAUSoviet", "RAUSoviet"},
		{"Japan", "FactionRAUJapan", "RAUJapan"},
		{nullptr, nullptr, nullptr},
		{nullptr, nullptr, nullptr},
	};
	// (0.2.7) Tiberian Twilight's PlayerTemplates (Alien is not playable there)
	static const Faction cc4Factions[] = {
		{"GDI", "FactionGDI", "GDI"},
		{"NOD", "FactionNOD", "NOD"},
		{"Alien", "FactionAlien", "Alien"},
		{"Civilian", "FactionCivilian", "Civilian"},
		{"Observer", "FactionObserver", "Observer"},
	};
	const bool cc4 = currentGame() == Game::TiberianTwilight;
	const bool dualRau = isDualRauMode() && currentGame() == Game::Uprising;
	const Faction (&factions)[5] = cc4 ? cc4Factions : (dualRau ? dualRauFactions : ra3Factions);
	unsigned startMoney = 0;

	// --- (R6.7) the secret protocols: PlayerTech (TechPointsRequired; TechDependency, a list of PlayerTechRefs) as the
	// engine's sciences, named RA3_<PlayerTech>, each after the ones it needs (all of them): a protocol costs its points
	// (0: not bought, the factions' own and the ones the ranks give). Only Red Alert 3 and Uprising have them.
	std::map<uint32_t, const Asset *> techs;
	{
		std::vector<const Asset *> sorted;
		for (const Asset *listed : db.all(hash("PlayerTech")))
		{
			const Asset *a = db.find(listed->typeId, listed->instanceId);
			if (a && a->data)
			{
				techs[a->instanceId] = a;
				sorted.push_back(a);
			}
		}
		std::sort(sorted.begin(), sorted.end(), [](const Asset *a, const Asset *b) { return strcmp(a->instanceName(), b->instanceName()) < 0; });
		std::set<uint32_t> written, visiting;
		std::function<void(const Asset &)> write = [&](const Asset &t)
		{
			if (written.count(t.instanceId) || !visiting.insert(t.instanceId).second)
				return;
			const TokenObject v = view(&t);
			std::string needs;
			for (uint32_t off : v.valueList("TechDependency"))
			{
				const std::map<uint32_t, const Asset *>::const_iterator it = techs.find(refId(t, off, "PlayerTech"));
				if (it == techs.end())
				{
					out.notes.push_back(std::string("PlayerTech:") + t.instanceName() + " needs a protocol that is not loaded");
					continue;
				}
				write(*it->second);
				needs += " " + definitionPrefix() + it->second->instanceName();
			}
			char buf[64];
			snprintf(buf, sizeof(buf), "  SciencePurchasePointCost = %u\n", v.getU32("TechPointsRequired"));
			// (0.5: the current game's prefix, Common/SageGame.h)
			std::string block = "Science " + definitionPrefix() + t.instanceName() + "\n";
			if (!needs.empty())
				block += "  PrerequisiteSciences =" + needs + "\n";
			block += buf;
			block += "  IsGrantable = Yes\nEnd\n\n";
			out.sciences += block;
			written.insert(t.instanceId);
		};
		for (const Asset *a : sorted)
			write(*a);
	}
	auto techName = [&](uint32_t id) -> std::string
	{
		const std::map<uint32_t, const Asset *>::const_iterator it = techs.find(id);
		return it == techs.end() ? std::string() : definitionPrefix() + it->second->instanceName();
	};
	TokenObject firstPlayable;

	for (const Faction &f : factions)
	{
		if (playerTemplateIni)
			break;   // (the factions of Command & Conquer 3 and Kane's Wrath: below)
		if (!f.ra3)
			continue;
		const Asset *pa = db.find("PlayerTemplate", f.ra3);
		const TokenObject pt = view(pa);
		if (!pt.isStructure())
		{
			out.notes.push_back(std::string("PlayerTemplate:") + f.ra3 + " not found");
			continue;
		}
		const uint32_t type = pt.getU32("Type");
		std::string s = std::string("PlayerTemplate ") + f.engine + "\n";
		s += std::string("  Side = ") + f.side + "\n";
		s += std::string("  PlayableSide = ") + (type == PT_PLAYABLE || type == PT_OBSERVER ? "Yes" : "No") + "\n";
		if (type == PT_OBSERVER)
			s += "  IsObserver = Yes\n";
		const std::string name = pt.getString("DisplayNameToken");
		// (Tiberian Twilight: INI:FactionAlien, of a faction not played there, is not among its strings)
		if (!name.empty() && !(cc4 && type == PT_NONPLAYABLE))
			s += "  DisplayName = " + name + "\n";
		s += "  PreferredColor = " + rgb(pt, "PreferredColor") + "\n";
		// (rules 4, XSD fixes package 1, M-02) PowerOutageTurnsOffRadar false (the XSD's default true; Red Alert 3's three
		// factions: false, PlayerTemplates.xml 102 / 161 / 220): "RA3PowerOutageKeepsRadar = Yes", read under rules 4 only
		// (Player::onPowerBrownOutChange); a key of its own, nothing else written changes
		if (!cc4 && !pt.getBool("PowerOutageTurnsOffRadar", true))
			s += "  RA3PowerOutageKeepsRadar = Yes\n";
		// OpenCNC (rules 4, E220 12-08, the 10' leftovers 10'-e FACTION_UPGRADE: R48C-25 / UG-5, mix48 (d)) its InitialUpgrade list (+0x7C count /
		// +0x80 array, 46DFF1 -> 43EC30, E2; the original's player init 855790 gives each, 84D7C0(player, upgrade, 2, 0), E2 + E1): one
		// "RA3InitialUpgrade = <the engine's upgrade>" each, read under rules 4 only (Player.cpp ra3InitialUpgrades); Red Alert 3, Uprising; a
		// key of its own, nothing else written changes
		if (currentGame() == Game::RedAlert3 || currentGame() == Game::Uprising)
			for (uint32_t off : pt.valueList("InitialUpgrade"))
			{
				const Asset *up = find ? find("UpgradeTemplate", refId(*pa, off, "UpgradeTemplate")) : nullptr;
				if (up)
					s += "  RA3InitialUpgrade = " + definitionPrefix() + up->instanceName() + "\n";
				else
					out.notes.push_back(std::string(f.engine) + ": an initial upgrade is not loaded");
			}
		// (its StartingMoney: the multiplayer default below; R7.7: not the faction's own, so that a skirmish's starting
		// money, the game's, is what the players get, as in Red Alert 3)
		const std::vector<TokenObject> money = pt.list("StartingMoney");
		if (!money.empty() && type == PT_PLAYABLE && !startMoney)
			startMoney = money.front().getU32("Amount");
		if (const uint32_t building = pt.getId("StartingBuilding"))
		{
			const Asset *go = find ? find("GameObject", building) : nullptr;
			if (go)
			{
				// (the engine's name, 0.5; startingBuildings has the game's, which the import takes)
				s += "  StartingBuilding = " + objectName(go->instanceName()) + "\n";
				out.startingBuildings.push_back(go->instanceName());
			}
			else
				out.notes.push_back(std::string(f.engine) + ": its starting building is not loaded");
		}
		else if (cc4 && type == PT_PLAYABLE && find)
		{
			// (Tiberian Twilight: a player starts with the crawler of the class chosen before the game, not a
			// PlayerTemplate's; until that choice is there, the offense class's: <Side>CrawlerAVehicle)
			const std::string crawler = std::string(f.ra3) + "CrawlerAVehicle";
			if (const Asset *go = find("GameObject", instanceHash(crawler.c_str())))
			{
				s += "  StartingBuilding = " + objectName(go->instanceName()) + "\n";
				out.startingBuildings.push_back(go->instanceName());
				out.notes.push_back(std::string(f.engine) + ": starts with " + go->instanceName() + " (the offense crawler)");
			}
			else
				out.notes.push_back(std::string(f.engine) + ": no " + crawler);
		}
		// (R6.7) the secret protocols: SpellBookMP (GameObjectWeakRef: the object that holds the player's powers),
		// DefaultTech (the faction's own protocol), PlayerTechUpgradeBinding (its Binding list of {TechDependency,
		// UpgradeToGrant}: the upgrades that come with a protocol), TechRankPointsPerSecond, InitialTechPoints (the protocol
		// points at the start), RedAlertTemplate (an optional hash: the threat)
		if (pt.has("DefaultTech"))
		{
			if (type == PT_PLAYABLE && !firstPlayable.valid())
				firstPlayable = pt;
			const std::string own = techName(refId(pt, "DefaultTech", "PlayerTech"));
			if (!own.empty())
				s += "  IntrinsicSciences = " + own + "\n";
			char buf[96];
			if (pt.getU32("InitialTechPoints"))
			{
				snprintf(buf, sizeof(buf), "  IntrinsicSciencePurchasePoints = %u\n", pt.getU32("InitialTechPoints"));
				s += buf;
			}
			if (pt.getU32("TechRankPointsPerSecond"))
			{
				snprintf(buf, sizeof(buf), "  RA3TechPointsPerSecond = %u\n", pt.getU32("TechRankPointsPerSecond"));
				s += buf;
			}
			if (const uint32_t book = pt.getId("SpellBookMP"))
			{
				if (const Asset *go = find ? find("GameObject", book) : nullptr)
				{
					s += "  RA3SpellBook = " + objectName(go->instanceName()) + "\n";
					if (std::find(out.spellBooks.begin(), out.spellBooks.end(), go->instanceName()) == out.spellBooks.end())
						out.spellBooks.push_back(go->instanceName());
				}
				else
					out.notes.push_back(std::string(f.engine) + ": its spell book is not loaded");
			}
			if (const Asset *bind = db.find(hash("PlayerTechUpgradeBinding"), refId(pt, "PlayerTechUpgradeBinding", "PlayerTechUpgradeBinding")))
				for (const TokenObject &b : view(bind).list("Binding"))
				{
					const std::string tech = techName(refId(b, "TechDependency", "PlayerTech"));
					const Asset *up = find ? find("UpgradeTemplate", refId(b, "UpgradeToGrant", "UpgradeTemplate")) : nullptr;
					if (tech.empty() || !up)
						out.notes.push_back(std::string(f.engine) + ": a protocol's upgrade is not loaded");
					else
						s += "  RA3TechUpgrade = " + tech + " " + definitionPrefix() + up->instanceName() + "\n";
				}
			// RedAlertTemplate: the threat thresholds, the decays a second (yellow, orange, red), the tech point multipliers
			if (pt.has("RedAlertTemplate"))
			{
				const Asset *raa = db.find(hash("RedAlertTemplate"), pt.getU32("RedAlertTemplate"));
				const TokenObject ra = view(raa);
				if (ra.isStructure())
				{
					char t[256];
					snprintf(t, sizeof(t), "  RA3Threat = %u %u %u %g %g %u %u %u %g %g %g\n", ra.getU32("OrangeAreaThreatThreshold"),
					         ra.getU32("RedAreaThreatThreshold"), ra.getU32("MaxAllowedThreat"), ra.getFloat("KillThreatMultiplier"),
					         ra.getFloat("DeathThreatMultiplier"), ra.getU32("YellowAreaThreatDecayPerSecond"),
					         ra.getU32("OrangeAreaThreatDecayPerSecond"), ra.getU32("RedAreaThreatDecayPerSecond"),
					         ra.getFloat("YellowAlertTechPointMultiplier"), ra.getFloat("OrangeAlertTechPointMultiplier"),
					         ra.getFloat("RedAlertTechPointMultiplier"));
					s += t;
					// (R6.9 (4)) the attribute modifiers its objects have at each threat level (yellow, orange, red: the
					// experience x1, x1.5, x2; optional references), "-" for none
					auto modifier = [&](const char *field) -> std::string
					{
						const uint32_t id = refId(ra, field, "AttributeModifier");
						const Asset *am = id && find ? find("AttributeModifier", id) : nullptr;
						return am ? modifierName(am->instanceName()) : "-";
					};
					s += "  RA3ThreatEffects = " + modifier("YellowAreaEffect") + " " + modifier("OrangeAreaEffect") + " " +
					     modifier("RedAreaEffect") + "\n";
					// (R6.9 (4)) the red alert: the structures' damage a second, the one after a time (seconds), the
					// announcements (owner, allies, enemies: EvaEvent ids), its attribute modifier, no building, everything of
					// the player seen by all
					auto eva = [&](const char *field) -> std::string
					{
						const uint32_t id = refId(ra, field, "EvaEvent");
						const Asset *ev = id && find ? find("EvaEvent", id) : nullptr;
						return ev ? ev->instanceName() : "-";
					};
					snprintf(t, sizeof(t), "  RA3RedAlert = %u %u %g %d %d ", ra.getU32("RedAlertBuildingDamagePerSecond"),
					         ra.getU32("RedAlertUpdatedBuildingDamagePerSecond"), ra.getFloat("RedAlertBuildingDamageIncreaseTime"),
					         (int)ra.getBool("RedAlertDisableStructureBuilding"), (int)ra.getBool("RedAlertShowAllUnitsAndStructures"));
					s += t + modifier("RedAlertEffect") + " " + eva("EvaEventToPlayOnRedAlertInitiateOwner") + " " +
					     eva("EvaEventToPlayOnRedAlertInitiateAlly") + " " + eva("EvaEventToPlayOnRedAlertInitiateEnemy") + "\n";
				}
				else
					out.notes.push_back(std::string(f.engine) + ": its RedAlertTemplate is not loaded");
			}
			// (R6.7 (6)) TechProductionBonuses (TechProductionBonusInfo: RequiredTech, then the build cost, build time and
			// harvester bonuses, each for the player and for its allies, as fractions)
			for (const TokenObject &b : pt.list("TechProductionBonuses"))
			{
				const std::string tech = techName(refId(b, "RequiredTech", "PlayerTech"));
				if (tech.empty())
					continue;
				char t[256];
				snprintf(t, sizeof(t), "  RA3TechBonus = %s %g %g %g %g %g %g\n", tech.c_str(), b.getFloat("BuildCostBonus"),
				         b.getFloat("BuildCostBonusAllies"), b.getFloat("BuildTimeBonus"), b.getFloat("BuildTimeBonusAllies"),
				         b.getFloat("HarvesterBonus"), b.getFloat("HarvesterBonusAllies"));
				s += t;
			}
		}
		s += "End\n\n";
		out.playerTemplates += s;
	}

	// --- Command & Conquer 3 and Kane's Wrath keep their factions in an INI file (data\ini\playertemplate.ini, the
	// engine's own format): the fields the engine has, its starting building when that is loaded (FactionRandom is the
	// engine's own choice)
	if (playerTemplateIni)
		for (const IniBlock &b : iniBlocks(*playerTemplateIni, "PlayerTemplate"))
		{
			if (b.get("IsRandom") == "Yes")
				continue;
			std::string s = "PlayerTemplate " + b.name + "\n";
			for (const char *key : {"Side", "PlayableSide", "IsObserver", "DisplayName", "PreferredColor"})
			{
				const std::string v = b.get(key);
				if (!v.empty())
					s += std::string("  ") + key + " = " + v + "\n";
			}
			const std::string building = b.get("StartingBuilding");
			if (!building.empty())
			{
				if (find && find("GameObject", instanceHash(building.c_str())))
				{
					s += "  StartingBuilding = " + objectName(building) + "\n";
					out.startingBuildings.push_back(building);
				}
				else
					out.notes.push_back(b.name + ": its starting building " + building + " is not loaded");
			}
			s += "End\n\n";
			out.playerTemplates += s;
		}

	// --- (R6.7) the ranks: the first playable faction's TechRank (PlayerTechRankRefs; PlayerTechRank:
	// ExperiencePointsToNextRank, TechPointsGranted, the TechGranted list): the rank points they need (added up), the
	// protocol points and protocols they give
	if (firstPlayable.valid())
	{
		uint32_t needed = 0;
		int rank = 0;
		for (uint32_t off : firstPlayable.valueList("TechRank"))
		{
			const Asset *ra = db.find(hash("PlayerTechRank"), refId(*firstPlayable.asset(), off, "PlayerTechRank"));
			const TokenObject r = view(ra);
			if (!r.isStructure())
			{
				out.notes.push_back("a TechRank is not loaded");
				break;
			}
			std::string granted;
			for (uint32_t g : r.valueList("TechGranted"))
			{
				const std::string n = techName(refId(*ra, g, "PlayerTech"));
				if (!n.empty())
					granted += " " + n;
			}
			char buf[160];
			snprintf(buf, sizeof(buf), "Rank %d\n  SkillPointsNeeded = %u\n", ++rank, needed);
			std::string block = buf;
			if (!granted.empty())
				block += "  SciencesGranted =" + granted + "\n";
			snprintf(buf, sizeof(buf), "  SciencePurchasePointsGranted = %u\nEnd\n\n", r.getU32("TechPointsGranted"));
			block += buf;
			out.ranks += block;
			needed += r.getU32("ExperiencePointsToNextRank");
		}
	}

	// --- colours: MultiplayerColor (RGBColor, RGBNightColor, TooltipName)
	for (const Asset *listed : db.all(hash("MultiplayerColor")))
	{
		const TokenObject c = view(listed);
		if (!c.isStructure())
			continue;
		std::string s = std::string("MultiplayerColor ") + listed->instanceName() + "\n";
		s += "  RGBColor = " + rgb(c, "RGBColor") + "\n";
		s += "  RGBNightColor = " + rgb(c, "RGBNightColor") + "\n";
		const std::string tip = c.getString("TooltipName");
		if (!tip.empty())
			s += "  TooltipName = " + tip + "\n";
		s += "End\n\n";
		out.multiplayer += s;
	}

	// --- MultiplayerSettings: StartCountdownTimer, MaxBeaconsPerPlayer, UseShroud, ShowRandomPlayerTemplate,
	// ShowRandomStartPos, ShowRandomColor
	const TokenObject mp = view(single(db, "MultiplayerSettings", "MultiplayerSettings"));
	if (mp.isStructure())
	{
		char buf[256];
		snprintf(buf, sizeof(buf),
		         "MultiplayerSettings\n  StartCountdownTimer = %u\n  MaxBeaconsPerPlayer = %u\n  UseShroud = %s\n"
		         "  ShowRandomPlayerTemplate = %s\n  ShowRandomStartPos = %s\n  ShowRandomColor = %s\nEnd\n\n",
		         mp.getU32("StartCountdownTimer"), mp.getU32("MaxBeaconsPerPlayer"), mp.getBool("UseShroud") ? "Yes" : "No",
		         mp.getBool("ShowRandomPlayerTemplate") ? "Yes" : "No", mp.getBool("ShowRandomStartPos") ? "Yes" : "No",
		         mp.getBool("ShowRandomColor") ? "Yes" : "No");
		out.multiplayer += buf;
	}

	// --- CameraSettings: DefaultMinHeight, DefaultMaxHeight, DefaultPitchAngle, DefaultYawAngle, ScrollAmountCutoff,
	// CameraAdjustSpeed, the shake intensities (subtle, normal, strong, severe, cine extreme, cine insane),
	// MaxShakeIntensity, MaxShakeRange
	const TokenObject cs = view(db.find("CameraSettings", "Settings_Camera"));
	if (cs.isStructure())
	{
		GameDataIni::Camera &cam = out.camera;
		cam.valid = true;
		cam.minHeight = cs.getFloat("DefaultMinHeight");
		cam.maxHeight = cs.getFloat("DefaultMaxHeight");
		// (V2 of the comparison with the original) Red Alert 3's DefaultPitchAngle (52.5) is the view's angle down from the
		// horizon, as the engine's pitch: the original's test2 replay keeps its camera (its place: 550 over the ground; its
		// turn: 37.5 degrees from straight down), and the pictures of our view from there, with Red Alert 3's field of view
		// (W3DView::applyRA3FieldOfView), are the original's video's. (R10.2 took it as from straight down, 37.5 from
		// the horizon, matching screenshots with the engine's narrower view.) GGC_RA3_CAMERA_OLD=1: as R10.2
		const bool cameraOld = GGC_LOGIC_ENV("GGC_RA3_CAMERA_OLD") && GGC_LOGIC_ENV("GGC_RA3_CAMERA_OLD")[0] == '1';
		cam.pitch = cameraOld ? 90.0f - cs.getFloat("DefaultPitchAngle") : cs.getFloat("DefaultPitchAngle");
		cam.yaw = cs.getFloat("DefaultYawAngle");
		cam.scrollAmountCutoff = cs.getFloat("ScrollAmountCutoff");
		cam.adjustSpeed = cs.getFloat("CameraAdjustSpeed");
		static const char *const SHAKES[6] = {"ShakeSubtleIntensity", "ShakeNormalIntensity", "ShakeStrongIntensity",
		                                      "ShakeSevereIntensity", "ShakeCineExtremeIntensity", "ShakeCineInsaneIntensity"};
		for (int i = 0; i < 6; ++i)
			cam.shake[i] = cs.getFloat(SHAKES[i]);
		cam.maxShakeIntensity = cs.getFloat("MaxShakeIntensity");
		cam.maxShakeRange = cs.getFloat("MaxShakeRange");
	}
	else if (gameDataIni)
	{
		// (1.1.5) Command & Conquer 3, Kane's Wrath: the GameData block of data\ini\gamedata.ini (after default\gamedata.ini's):
		// DefaultCameraMinHeight, DefaultCameraMaxHeight, DefaultCameraPitchAngle (from straight down, as Red Alert 3's),
		// DefaultCameraYawAngle, CameraAdjustSpeed, the shake intensities, MaxShakeIntensity, MaxShakeRange; no
		// ScrollAmountCutoff (the engine's stays: -1)
		std::map<std::string, float> v;
		for (const IniBlock &b : iniBlocks(*gameDataIni, "GameData"))
			for (const auto &f : b.fields)
			{
				char *end = nullptr;
				const float x = strtof(f.second.c_str(), &end);
				if (end != f.second.c_str())
					v[f.first] = x;
			}
		static const char *const NEEDED[] = {"DefaultCameraMinHeight", "DefaultCameraMaxHeight", "DefaultCameraPitchAngle"};
		bool all = true;
		for (const char *k : NEEDED)
			all = all && v.count(k);
		if (all)
		{
			GameDataIni::Camera &cam = out.camera;
			auto get = [&v](const char *k, float def) { const auto it = v.find(k); return it == v.end() ? def : it->second; };
			cam.valid = true;
			cam.minHeight = v["DefaultCameraMinHeight"];
			cam.maxHeight = v["DefaultCameraMaxHeight"];
			cam.pitch = 90.0f - v["DefaultCameraPitchAngle"];
			cam.yaw = get("DefaultCameraYawAngle", 0);
			cam.scrollAmountCutoff = get("ScrollAmountCutoff", -1);
			cam.adjustSpeed = get("CameraAdjustSpeed", -1);
			static const char *const SHAKES[6] = {"ShakeSubtleIntensity", "ShakeNormalIntensity", "ShakeStrongIntensity",
			                                      "ShakeSevereIntensity", "ShakeCineExtremeIntensity", "ShakeCineInsaneIntensity"};
			for (int i = 0; i < 6; ++i)
				cam.shake[i] = get(SHAKES[i], -1);
			cam.maxShakeIntensity = get("MaxShakeIntensity", -1);
			cam.maxShakeRange = get("MaxShakeRange", -1);
			out.notes.push_back("camera: from data\\ini\\gamedata.ini");
		}
		else
			out.notes.push_back(gameDataIni->empty() ? "camera: no data\\ini\\gamedata.ini"
			                                          : "camera: gamedata.ini has no DefaultCameraMinHeight/MaxHeight/PitchAngle");
	}

	// --- UnitAISettings: MinLowEnergyProductionSpeed, MaxLowEnergyProductionSpeed, LowEnergyPenaltyModifier,
	// SellPercentage (a fraction), SkipMoveMinDistance (rules 4, F2: 803CB0's 104)
	const TokenObject ua = view(db.find("UnitAISettings", "Settings_UnitAI"));
	if (ua.isStructure())
	{
		GameDataIni::UnitAI &ai = out.unitAI;
		ai.valid = true;
		ai.minLowEnergyProductionSpeed = ua.getFloat("MinLowEnergyProductionSpeed");
		ai.maxLowEnergyProductionSpeed = ua.getFloat("MaxLowEnergyProductionSpeed");
		ai.lowEnergyPenaltyModifier = ua.getFloat("LowEnergyPenaltyModifier");
		ai.sellPercentage = ua.getFloat("SellPercentage");
		ai.skipMoveMinDistance = ua.getFloat("SkipMoveMinDistance", 10.0f);
		ai.formationMoveClusterRange = ua.getFloat("FormationMoveClusterRange", 200.0f);	// (rules 4, M3 commit D)
		// (S-B = SM-04 W-3a) the repeated-command filter's distances (AIUpdateInterface::ra3DupDrops)
		ai.aiIgnoreDuplicateMoveCommandDistance = ua.getFloat("AIIgnoreDuplicateMoveCommandDistance", 20.0f);
		ai.humanIgnoreDuplicateMoveCommandDistance = ua.getFloat("HumanIgnoreDuplicateMoveCommandDistance", 5.0f);
		ai.considerHumanDuplicateMoveCommandDistance = ua.getFloat("ConsiderHumanDuplicateMoveCommandDistance", 100.0f);
		ai.scatterDistance = ua.getFloat("ScatterDistance", 35.0f);
		ai.attackMovementPersistFrames = ua.has("AttackMovementPersistFrames") ? ua.getInt("AttackMovementPersistFrames", 2)
		                                                                       : (currentGame() == Game::Uprising ? 2 : 0);
	}

	// --- AIData: the fields the engine's AIData has too. Times are milliseconds (the engine's durations),
	// GuardChaseUnitFrames too (15000: as Red Alert 3's own scan rates, 500 and 1000)
	const TokenObject ad = view(db.find("AIData", "AIData"));
	if (ad.isStructure())
	{
		auto f = [&ad](const char *field) { return ad.getFloat(field); };
		auto u = [&ad](const char *field) { return ad.getU32(field); };
		auto yes = [&ad](const char *field) { return ad.getBool(field) ? "Yes" : "No"; };
		char buf[2048];
		snprintf(buf, sizeof(buf),
		         "AIData\n"
		         "  StructureSeconds = %g\n  TeamSeconds = %g\n  Wealthy = %u\n  Poor = %u\n"
		         "  StructuresWealthyRate = %g\n  TeamsWealthyRate = %g\n  StructuresPoorRate = %g\n  TeamsPoorRate = %g\n"
		         "  TeamResourcesToStart = %g\n"
		         "  GuardChaseUnitsDuration = %u\n  GuardEnemyScanRate = %u\n  GuardEnemyReturnScanRate = %u\n"
		         "  WallHeight = %g\n  SkirmishGroupFudgeDistance = %g\n  MaxRecruitRadius = %g\n  RepulsedDistance = %g\n"
		         "  MinDistanceForGroup = %g\n  RebuildDelayTimeSeconds = %d\n  SupplyCenterSafeRadius = %g\n"
		         "  AIDozerBoredRadiusModifier = %g\n  MaxRetaliationDistance = %g\n  RetaliationFriendsRadius = %g\n"
		         "  EnableRepulsors = %s\n  ForceSkirmishAI = %s\n  RotateSkirmishBases = %s\n  AttackUsesLineOfSight = %s\n"
		         "  AICrushesInfantry = %s\n"
		         "  RA3CaptureWaitTime = %g\n  RA3CaptureWaitDistance = %g\n"
		         "End\n\n",
		         f("StructureSeconds"), f("TeamSeconds"), u("ResourcesWealthy"), u("ResourcesPoor"), f("StructuresWealthyMod"),
		         f("TeamWealthyMod"), f("StructuresPoorMod"), f("TeamPoorMod"), f("TeamResourcesToBuild"),
		         u("GuardChaseUnitFrames"), u("GuardEnemyScanRate"), u("GuardEnemyReturnScanRate"),
		         f("WallHeight"), f("SkirmishGroupFudgeValue"), f("MaxRecruitDistance"), f("RepulsedDistance"), f("MinDistanceForGroup"),
		         ad.getInt("RebuildDelaySeconds"), f("SupplyCenterSafeRadius"), f("AIDozerBoredRadiusModifier"),
		         f("MaxRetaliateDistance"), f("RetaliateFriendsRadius"),
		         yes("EnableRepulsors"), yes("ForceSkirmishAI"), yes("RotateSkirmishBases"), yes("AttackUsesLineOfSight"),
		         yes("AICrushesInfantry"),
		         // (rules 4, S-C1) UnitAISettings' CaptureWaitTime (seconds) and CaptureWaitDistance (7F6DB0, 803EC0's 3000)
		         ua.isStructure() ? ua.getFloat("CaptureWaitTime", 2.0f) : 2.0f,
		         ua.isStructure() ? ua.getFloat("CaptureWaitDistance", 20.0f) : 20.0f);
		out.aiData = buf;
		// (rules 4, base package 2a M-32; R34-27, E2: 570FF0 mode 3) UnitAISettings' two victory filters (VictoryConditionUnitObjectFilter,
		// VictoryConditionStructureObjectFilter; Red Alert 3 and Uprising): VictoryConditions reads them under rules 4 (TAiData)
		if (ua.isStructure() && (currentGame() == Game::RedAlert3 || currentGame() == Game::Uprising))
		{
			std::string victory;
			const TokenObject vu = ua.object("VictoryConditionUnitObjectFilter");
			if (vu.valid())
				victory += "  RA3VictoryUnitFilter = " + victoryFilterLine(find, vu) + "\n";
			const TokenObject vs = ua.object("VictoryConditionStructureObjectFilter");
			if (vs.valid())
				victory += "  RA3VictoryStructureFilter = " + victoryFilterLine(find, vs) + "\n";
			const size_t end = out.aiData.rfind("End\n");
			if (!victory.empty() && end != std::string::npos)
				out.aiData.insert(end, victory);
		}
	}

	// --- (R10.1) the mouse (Mouse: DragTolerance): without a "Mouse" block the engine's drag tolerances are 0 and no real
	// click is a click (every press that lasts a millisecond or moves a pixel is a drag: no orders). How far a click may
	// move is the game's; how long it may last is the engine's own (250 ms, as Zero Hour: Red Alert 3's DragThreshold,
	// 100 ms, would turn ordinary clicks into drags), the camera's tolerance too
	{
		int tolerance = 0;
		for (const Asset *listed : db.all(hash("Mouse")))
		{
			const TokenObject m = view(db.find(listed->typeId, listed->instanceId));
			if (m.isStructure())
			{
				tolerance = (int)m.getU32("DragTolerance");
				break;
			}
		}
		const bool own = tolerance > 0 && tolerance <= 200;
		char buf[192];
		snprintf(buf, sizeof(buf), "Mouse\n  DragTolerance = %d\n  DragTolerance3D = 25\n  DragToleranceMS = 250\nEnd\n\n",
		         own ? tolerance : 25);
		out.mouse += buf;
		char whose[64];
		snprintf(whose, sizeof(whose), " (%s's)", gameName(currentGame()));
		snprintf(buf, sizeof(buf), "mouse: a click moves at most %d pixels%s", own ? tolerance : 25,
		         own ? whose : " (no Mouse asset: the engine's own)");
		out.notes.push_back(buf);
	}

	// --- (R10.1) the cursors (MouseCursor: File, NumDirections) for the engine's: which of the game's cursors each of the
	// engine's is. The engine's that the game has none for take its Normal one (Command & Conquer 3 has no MouseCursor
	// assets: none)
	if (!db.all(hash("MouseCursor")).empty())
	{
		struct Cursor
		{
			const char *engine;
			const char *ra3;
		};
		static const Cursor cursors[] = {
			{"Normal", "Normal"}, {"Arrow", "Arrow"}, {"Scroll", "Scroll"}, {"Target", "TargetAbility"},
			{"Move", "MoveTo"}, {"AttackMove", "AttackMoveTo"}, {"AttackObj", "AttackObject"},
			{"ForceAttackObj", "ForceAttackObject"}, {"ForceAttackGround", "ForceAttackGround"}, {"Build", "Normal"},
			{"InvalidBuild", "Invalid"}, {"GenericInvalid", "Invalid"}, {"Select", "Selecting"},
			{"EnterFriendly", "Enter"}, {"EnterAggressive", "Enter"}, {"SetRallyPoint", "SetRallyPoint"},
			{"GetRepaired", "ToggleRepair"}, {"GetHealed", "ToggleRepair"}, {"DoRepair", "ToggleRepair"},
			{"ResumeConstruction", "Normal"}, {"CaptureBuilding", "CaptureBuilding"}, {"SnipeVehicle", "TargetAbility"},
			{"LaserGuidedMissiles", "TargetAbility"}, {"TankHunterTNTAttack", "ExplosiveCharge"},
			{"StabAttack", "TargetAbility"}, {"PlaceRemoteCharge", "ExplosiveCharge"}, {"PlaceTimedCharge", "ExplosiveCharge"},
			{"Defector", "TargetAbility"}, {"Dock", "Dock"}, {"FireFlame", "TargetAbility"}, {"FireBomb", "TargetAbility"},
			{"PlaceBeacon", "PlaceMpBeacon"}, {"DisguiseAsVehicle", "Disguise"}, {"Waypoint", "Waypoint"},
			// (R10.4) "OutRange": what is out of reach is attacked after moving (the engine's own look for it); Red Alert 3
			// shows its attack cursor for that too
			{"OutRange", "AttackObject"}, {"StabAttackInvalid", "Invalid"}, {"PlaceChargeInvalid", "Invalid"},
			{"Hack", "TargetAbility"}, {"ParticleUplinkCannon", "TargetAbility"},
			// (R10.2) the command modes
			{"SellAllies", "SellAllies"}, {"SellSoviet", "SellSoviet"}, {"SellJapan", "SellJapan"},
			{"CantSellAllies", "CantSellAllies"}, {"CantSellSoviet", "CantSellSoviet"}, {"CantSellJapan", "CantSellJapan"},
			{"CantRepair", "CantToggleRepair"},
			// (2026-10-29) a power's aim (its button's ValidTargetCursor, AdditionalValidTargetCursor)
			{"RA3ChronoSwapSelect", "ChronoSwapSelect"}, {"RA3ChronoSwapTeleport", "ChronoSwapTeleport"},
			// (Phase 3 Tactical UI & Cursors) remaining retail MouseCursors.xml cursors
			{"RA3ClearGarrison", "ClearGarrison"}, {"RA3CallAirstrike", "CallAirstrike"},
			{"RA3GetCrate", "GetCrate"}, {"RA3MineOre", "MineOre"},
			{"RA3ForceMoveTo", "ForceMoveTo"}, {"RA3ForceAttackMoveTo", "ForceAttackMoveTo"},
			{"RA3ReverseMoveTo", "ReverseMoveTo"}, {"RA3ChargeDefenses", "ChargeDefenses"},
			{"RA3TelestratorDraw", "TelestratorDraw"}, {"RA3PingRadar", "PingRadar"},
			{"RA3EnterText", "EnterText"}, {"RA3PlaceMpBeaconAttached", "PlaceMpBeaconAttached"},
			{"RA3PlaceAssaultBeacon", "PlaceAssaultBeacon"}, {"RA3PlaceAssaultBeaconAttached", "PlaceAssaultBeaconAttached"},
			{"RA3PlaceHoldBeacon", "PlaceHoldBeacon"}, {"RA3PlaceHoldBeaconAttached", "PlaceHoldBeaconAttached"},
			{"RA3InfiltrateVisionStructure", "Infiltrate_VisionStructure"}, {"RA3InfiltrateEnergy", "Infiltrate_Energy"},
			{"RA3InfiltrateStealMoney", "Infiltrate_StealMoney"}, {"RA3InfiltrateVisionUnits", "Infiltrate_VisionUnits"},
			{"RA3InfiltrateResetTimer", "Infiltrate_ResetTimer"},
		};
		auto file = [&db](const char *ra3, unsigned &directions) {
			directions = 1;
			const TokenObject c = view(db.find("MouseCursor", ra3));
			if (!c.isStructure())
				return std::string();
			directions = std::max(1u, std::min(8u, c.getU32("NumDirections")));
			return c.getString("File");
		};
		unsigned normalDirections = 1, own = 0;
		const std::string normal = file("Normal", normalDirections);
		for (const Cursor &c : cursors)
		{
			unsigned directions = 1;
			std::string f = file(c.ra3, directions);
			if (f.empty())
				f = normal, directions = normalDirections;
			else
				++own;
			if (f.empty())
				continue;
			char buf[160];
			snprintf(buf, sizeof(buf), "MouseCursor %s\n  Texture = %s\n  Directions = %u\nEnd\n\n", c.engine, f.c_str(), directions);
			out.mouse += buf;
		}
		char note[128];
		snprintf(note, sizeof(note), "cursors: %u of the engine's %u from %s's own%s", own,
		         (unsigned)(sizeof(cursors) / sizeof(cursors[0])), gameName(currentGame()),
		         normal.empty() ? " (no Normal cursor)" : "");
		out.notes.push_back(note);
	}

	// --- the starting money of the factions is the default choice; Command & Conquer 3's factions have none: its
	// MultiplayerSettings' InitialCreditsMedium
	if (!startMoney && playerTemplateIni && mp.isStructure())
		startMoney = mp.getU32("InitialCreditsMedium");
	if (startMoney)
	{
		char buf[96];
		snprintf(buf, sizeof(buf), "MultiplayerStartingMoneyChoice\n  Value = %u\n  Default = Yes\nEnd\n\n", startMoney);
		out.multiplayer += buf;
	}
}

bool readGameIni(FileSource &files, const char *path, std::string &text)
{
	std::vector<uint8_t> raw, plain;
	std::string error;
	if (!files.read(path, raw))
	{
		// (a folder of loose files: forward slashes)
		std::string p = path;
		std::replace(p.begin(), p.end(), '\\', '/');
		if (!files.read(p, raw))
			return false;
	}
	if (isRefPack(raw.data(), raw.size()) && refPackDecompress(raw.data(), raw.size(), plain, error))
		raw.swap(plain);
	text.assign(raw.begin(), raw.end());
	return true;
}

namespace
{

/// the lines of an INI text without comments (";", "//") and blanks, trimmed; #define NAME value lines become macros, and
/// a value that is a macro's name is its value
struct IniLines
{
	std::vector<std::string> lines;
	std::map<std::string, std::string> macros;

	static std::string trim(const std::string &s)
	{
		const size_t a = s.find_first_not_of(" \t\r");
		const size_t b = s.find_last_not_of(" \t\r");
		return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
	}
	void add(const std::string &text)
	{
		size_t pos = 0;
		while (pos < text.size())
		{
			size_t eol = text.find('\n', pos);
			if (eol == std::string::npos)
				eol = text.size();
			std::string line = text.substr(pos, eol - pos);
			pos = eol + 1;
			const size_t comment = line.find(';');
			if (comment != std::string::npos)
				line.erase(comment);
			const size_t slashes = line.find("//");
			if (slashes != std::string::npos)
				line.erase(slashes);
			line = trim(line);
			if (line.empty())
				continue;
			if (line.compare(0, 8, "#define ") == 0 || line.compare(0, 8, "#define\t") == 0)
			{
				const std::string rest = trim(line.substr(8));
				const size_t sp = rest.find_first_of(" \t");
				if (sp != std::string::npos)
					macros[rest.substr(0, sp)] = trim(rest.substr(sp));
				continue;
			}
			if (line[0] == '#')
				continue;
			lines.push_back(line);
		}
	}
	std::string value(const std::string &v) const
	{
		const std::map<std::string, std::string>::const_iterator it = macros.find(v);
		return it == macros.end() ? v : it->second;
	}
};

/// "Key = value" (false when the line is not one)
bool keyValue(const std::string &line, std::string &key, std::string &value)
{
	const size_t eq = line.find('=');
	if (eq == std::string::npos)
		return false;
	key = IniLines::trim(line.substr(0, eq));
	value = IniLines::trim(line.substr(eq + 1));
	return true;
}

/// the first word of a line, and the rest
void firstWord(const std::string &line, std::string &word, std::string &rest)
{
	const size_t sp = line.find_first_of(" \t");
	word = sp == std::string::npos ? line : line.substr(0, sp);
	rest = sp == std::string::npos ? std::string() : IniLines::trim(line.substr(sp));
}

} // namespace

std::vector<EvaEventData> readEvaIni(const std::string &defaults, const std::string &text, std::vector<std::string> *notes)
{
	IniLines in;
	in.add(defaults);
	const size_t defaultLines = in.lines.size();
	in.add(text);
	EvaEventData base;              // DefaultEvaEvent's values
	base.priority = 5;
	base.timeBetween = 20;
	base.expiration = 1.5f;
	std::vector<EvaEventData> out;
	std::map<std::string, size_t> index;
	unsigned unknown = 0;
	for (size_t i = 0; i < in.lines.size(); ++i)
	{
		std::string word, name;
		firstWord(in.lines[i], word, name);
		const bool predefined = word == "PredefinedEvaEvent";
		if ((!predefined && word != "NewEvaEvent") || name.empty())
			continue;   // (MiscEvaData, EvaEventForwardReference...: below, their lines are skipped as the blocks' are not)
		EvaEventData e = base;
		e.name = name;
		e.predefined = predefined;
		e.sideSounds.clear();
		e.blocks.clear();
		int depth = 1;
		std::string side, sound;
		for (++i; i < in.lines.size() && depth > 0; ++i)
		{
			const std::string &line = in.lines[i];
			std::string key, value;
			if (line == "End" || line == "END")
			{
				if (--depth == 1 && !side.empty())
				{
					// (a SideSound: its sound for each of its sides)
					if (!sound.empty())
						e.sideSounds.push_back(std::make_pair(side, sound));
					side.clear();
					sound.clear();
				}
				continue;
			}
			if (line == "SideSound")
			{
				++depth;
				side = "?";
				sound.clear();
				continue;
			}
			if (!keyValue(line, key, value))
				continue;
			value = in.value(value);
			if (depth == 2)
			{
				if (key == "Side")
					side = value;
				else if (key == "Sound")
					sound = value;
				continue;
			}
			if (key == "Priority")
				e.priority = atoi(value.c_str());
			else if (key == "TimeBetweenEventsMS")
				e.timeBetween = (float)atof(value.c_str()) / 1000;
			else if (key == "ExpirationTimeMS")
				e.expiration = (float)atof(value.c_str()) / 1000;
			else if (key == "QuietTimeMS")
				e.quiet = (float)atof(value.c_str()) / 1000;
			else if (key == "OtherEvaEventsToBlock")
			{
				std::string w, rest = value;
				while (!rest.empty())
				{
					firstWord(rest, w, rest);
					if (!w.empty())
						e.blocks.push_back(w);
				}
			}
			else if (key != "CountAsJumpToLocation" && key != "AlwaysPlayFromHomeBase" && key != "SuppressOnPC" &&
			         key != "SuppressOn360")
				++unknown;
		}
		--i;
		if (i < defaultLines || e.name == "DefaultEvaEvent")
		{
			// (default\eva.ini: the values the others start with)
			if (e.name == "DefaultEvaEvent")
			{
				base = e;
				base.name.clear();
				base.sideSounds.clear();
			}
			continue;
		}
		const std::map<std::string, size_t>::const_iterator it = index.find(e.name);
		if (it != index.end())
			out[it->second] = e;
		else
		{
			index[e.name] = out.size();
			out.push_back(e);
		}
	}
	if (notes && unknown)
		notes->push_back("eva.ini: " + std::to_string(unknown) + " settings the engine has no use for");
	return out;
}

std::vector<EvaEventData> readEvaEvents(AssetDatabase &db, const AssetFinder &find, std::vector<std::string> *notes)
{
	std::vector<EvaEventData> out;
	unsigned noSide = 0, silent = 0;
	for (const Asset *a : db.all(hash("EvaEvent")))
	{
		const TokenObject e = a->data && a->size >= 44 ? TokenObject::root(*a) : TokenObject();
		if (!e.isStructure())
			continue;
		EvaEventData d;
		d.name = a->instanceName();
		d.priority = (int)e.getU32("Priority");
		d.timeBetween = e.getFloat("TimeBetweenEvents");
		d.expiration = e.getFloat("ExpirationTime");
		d.quiet = e.getFloat("QuietTime");
		d.wait = e.getFloat("TimeToWaitBeforePlaying");
		for (const TokenObject &ss : e.list("SideSound"))
		{
			const Asset *sound = ss.getRef("Sound");
			if (!ss.getId("Sound"))
			{
				++silent;   // (no sound for that side in the data: Tiberian Twilight's Alien, often)
				continue;
			}
			std::string side;
			const XmlField *f = ss.view().field("Side");
			if (f && f->value == XV_ENUM)
			{
				// (Tiberian Twilight: a FactionType)
				const char *n = ss.view().enumName("Side");
				side = n ? n : "";
			}
			else if (const Asset *pt = find ? find("PlayerTemplate", ss.getId("Side")) : nullptr)
				side = pt->instanceName();
			if (!sound || side.empty())
			{
				++noSide;
				continue;
			}
			d.sideSounds.push_back(std::make_pair(side, std::string(sound->instanceName())));
		}
		for (uint32_t id : e.ids("OtherEvaEventToBlock"))
			if (const Asset *b = find ? find("EvaEvent", id) : nullptr)
				d.blocks.push_back(b->instanceName());
		out.push_back(d);
	}
	if (notes && silent)
		notes->push_back("EvaEvent: " + std::to_string(silent) + " sides with no sound in the data");
	if (notes && noSide)
		notes->push_back("EvaEvent: " + std::to_string(noSide) + " sounds by side whose sound or side is not loaded");
	return out;
}

} // namespace Sage
