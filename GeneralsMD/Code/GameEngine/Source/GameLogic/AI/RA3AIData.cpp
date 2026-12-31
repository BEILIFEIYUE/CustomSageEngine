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

// RA3AIData.cpp -- CustomSageEngine (R8.1): Red Alert 3's skirmish AI data. See RA3AIData.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameLogic/RA3AIData.h"
#include "Common/RA3Tutorial.h"

#include "Common/GlobalData.h"
#include "Common/Player.h"
#include "Common/SageAssetManager.h"
#include "Common/SageGame.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/SageTokenized.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/RA3SpecialPowerTemplate.h"
#include "GameLogic/RA3UpgradeTemplate.h"
#include "GameLogic/Object.h"
#include "Common/LogicSwitch.h"    // (KO-1) CSE_LOGIC_ENV
#include "GameLogic/RA3Pathfinder.h"    // (KO-1) RA3Pathfinder::ra3Rules4Game
#include "Common/SageEnums.h"    // (E132 12-01, AIK-4) KindOfNames
#include "GameLogic/GameLogic.h"    // (E132 12-01) the frame
#include "GameLogic/LogicRandomValue.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"    // (E132 12-01, AIK-3) Red Alert 3's statuses
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include <cmath>    // (E132 12-01) ceilf

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>

#include "RA3AILayout.inl"

namespace RA3AI
{

const char *const ROOT_TYPES[] = {
	"AIPersonalityDefinition", "AIStrategicStateDefinition", "AIBuildStateDefinition", "AIBudgetStateDefinition",
	"AIStrategicStateName", "AIMicroManagerData", "AITargetingHeuristic", "SkirmishOpeningMove", "ArmyDefinition",
	"AIData",
};
const int ROOT_TYPE_COUNT = sizeof(ROOT_TYPES) / sizeof(ROOT_TYPES[0]);

const Sage::XmlLayout &layout()
{
	// Red Alert 3's AI types as R8.1 compiled them; the other games' (Uprising, Command & Conquer 3, Kane's Wrath,
	// Tiberian Twilight: other layouts / enum tables) from the game's own compiled layout (Common/SageXmlView.h structLayout)
	const Sage::Game game = Sage::currentGame();
	if (game != Sage::Game::RedAlert3)
		if (const Sage::XmlLayout *own = Sage::structLayout(game))
			return *own;
	return RA3AILayout::s_layout;
}

namespace
{

const Sage::Asset *newest(const Sage::Asset *listed)
{
	SageAssetManager *mgr = SageAssetManager::active();
	if (!mgr || !listed)
		return nullptr;
	Sage::AssetDatabase &db = mgr->database();
	const Sage::Asset *a = db.find(listed->typeId, listed->instanceId);
	if (a && !db.ensureData(a))
		return nullptr;
	return a;
}

} // namespace

Sage::XmlView find(const char *type, UnsignedInt instanceId)
{
	SageAssetManager *mgr = SageAssetManager::active();
	if (!mgr)
		return Sage::XmlView();
	return Sage::XmlView::of(newest(mgr->find(Sage::hash(type), instanceId)), layout());
}

Sage::XmlView find(const char *type, const char *name)
{
	return find(type, Sage::instanceHash(name));
}

Sage::XmlView findOther(const char *type, const char *name)
{
	SageAssetManager *mgr = SageAssetManager::active();
	const Sage::XmlLayout *whole = Sage::structLayout(Sage::currentGame());
	const Sage::Asset *a = mgr && whole ? newest(mgr->find(Sage::hash(type), Sage::instanceHash(name))) : nullptr;
	return a ? Sage::XmlView::of(a, *whole) : Sage::XmlView();
}

std::vector<Sage::XmlView> all(const char *type)
{
	std::vector<Sage::XmlView> out;
	SageAssetManager *mgr = SageAssetManager::active();
	if (!mgr)
		return out;
	for (const Sage::Asset *listed : mgr->database().all(Sage::hash(type)))
	{
		Sage::XmlView v = Sage::XmlView::of(newest(listed), layout());
		if (v.valid())
			out.push_back(v);
	}
	std::sort(out.begin(), out.end(), [](const Sage::XmlView &a, const Sage::XmlView &b) {
		return _stricmp(a.asset()->instanceName(), b.asset()->instanceName()) < 0;
	});
	// (the same asset listed twice: once)
	out.erase(std::unique(out.begin(), out.end(), [](const Sage::XmlView &a, const Sage::XmlView &b) {
		return a.asset() == b.asset();
	}), out.end());
	return out;
}

Int dump(const char *path)
{
	SageAssetManager *mgr = SageAssetManager::active();
	if (!mgr)
		return -1;
	// names for the ids (instance ids: of any asset loaded)
	std::unordered_map<UnsignedInt, const char *> names;
	for (const Sage::AssetStream *s : mgr->database().streams())
		for (size_t i = 0; i < s->getAssetCount(); ++i)
		{
			const Sage::Asset &a = s->getAsset(i);
			names.emplace(a.instanceId, a.instanceName());
		}
	const Sage::XmlView::Names nameOf = [&names](uint32_t id) -> const char * {
		auto it = names.find(id);
		return it == names.end() ? nullptr : it->second;
	};

	std::string out = "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n<RA3AIDump>\n";
	std::vector<std::string> warnings;
	Int count = 0;
	std::string counts;
	for (Int t = 0; t < ROOT_TYPE_COUNT; ++t)
	{
		const std::vector<Sage::XmlView> list = all(ROOT_TYPES[t]);
		for (const Sage::XmlView &v : list)
		{
			std::vector<std::string> w;
			v.dump(out, nameOf, &w);
			for (const std::string &s : w)
				warnings.push_back(std::string(v.asset()->name) + ": " + s);
			++count;
		}
		char buf[96];
		snprintf(buf, sizeof(buf), "%s%s %d", counts.empty() ? "" : ", ", ROOT_TYPES[t], static_cast<int>(list.size()));
		counts += buf;
	}
	out += "</RA3AIDump>\n";
	FILE *f = fopen(path, "wb");
	if (!f)
	{
		fprintf(stderr, "[ra3ai] dump: cannot write %s\n", path);
		return -1;
	}
	fwrite(out.data(), 1, out.size(), f);
	fclose(f);
	std::sort(warnings.begin(), warnings.end());
	warnings.erase(std::unique(warnings.begin(), warnings.end()), warnings.end());
	for (const std::string &w : warnings)
		fprintf(stderr, "[ra3ai] warning: %s\n", w.c_str());
	fprintf(stderr, "[ra3ai] dump: %d assets (%s), %d warnings -> %s\n", static_cast<int>(count), counts.c_str(),
	        static_cast<int>(warnings.size()), path);
	return count;
}

Bool runDump()
{
	if (!TheGlobalData || TheGlobalData->m_ra3AIDump.isEmpty())
		return FALSE;
	dump(TheGlobalData->m_ra3AIDump.str());
	return TRUE;
}

// --- the data as the AI plays by it (R8.2) ------------------------------------------------------------------------

const char *difficultyName(Int difficulty)
{
	static const char *const NAMES[] = {"easy", "medium", "hard", "brutal"};
	return difficulty >= 0 && difficulty < DIFFICULTY_COUNT ? NAMES[difficulty] : "?";
}

Int difficultyByName(const char *name)
{
	for (Int d = 0; name && d < DIFFICULTY_COUNT; ++d)
		if (_stricmp(name, difficultyName(d)) == 0)
			return d;
	return -1;
}

const char *accountName(Int account)
{
	static const char *const NAMES[] = {"INVESTMENT", "SPECIAL_OPERATIONS", "PRODUCTION", "DEFENSE", "TECHNOLOGY",
	                                    "SLUSH_FUND"};
	return account >= 0 && account < ACCOUNT_COUNT ? NAMES[account] : "?";
}

const char *heuristicName(Int kind)
{
	static const char *const NAMES[] = {
		"ConstantHeuristic", "TimerHeuristic", "IntervalHeuristic", "PowerAdvantageHeuristic",
		"IncomeAdvantageHeuristic", "EnemyNearbyHeuristic", "StructureOrHarvesterUnderAttackHeuristic",
		"ProductionAdvantageHeuristic", "OpeningMoveHeuristic", "HarvesterCapHeuristic", "ResourceNodeShareHeuristic",
		"TechBuildingShareHeuristic", "MoneyHeuristic", "TimeSinceLastExpansionHeuristic", "IsBuildingHeuristic",
		"AllNearbyNodesFullHeuristic", "OpenNodeHeuristic", "GarrisonHeuristic", "PathToTargetHeuristic",
		"BridgeExistsHeuristic", "ObjectOfTypeExistsHeuristic", "CanBuildBuildingsOnSurfaceHeuristic",
		"ScriptedFlagHeuristic", "BeaconExistsHeuristic", "StrategicDirectiveHeuristic", "RedAlertHeuristic",
		"OpponentFundsHeuristic", "LinearCombinationHeuristic",
	};
	static_assert(sizeof(NAMES) / sizeof(NAMES[0]) == H_COUNT, "a name for each heuristic");
	return kind >= 0 && kind < H_COUNT ? NAMES[kind] : "?";
}

namespace
{

/// what is compiled for a game (resetData drops it)
struct Compiled
{
	std::map<UnsignedInt, const ThingTemplate *> things;
	std::map<UnsignedInt, const RA3UpgradeTemplate *> upgrades;
	std::map<const Sage::Asset *, std::unique_ptr<StateDef>> states;
	std::map<const Sage::Asset *, std::unique_ptr<TargetDef>> targets;
	std::map<const Sage::Asset *, std::unique_ptr<MicroDef>> micros;
	std::map<const ThingTemplate *, std::vector<AbilityDef>> abilities;
	std::map<std::pair<const Sage::Asset *, Int>, std::unique_ptr<Personality>> personalities;
	std::map<std::string, std::unique_ptr<Army>> armies;
	std::map<const ThingTemplate *, DamageTracking> tracking;    ///< (E132 12-01) damageTrackingOf
	std::map<const ThingTemplate *, SkAIInfo> skai;    ///< (E152 12-05) skaiOf
};
Compiled (&compiledAll())[2]
{
	static Compiled c[2];
	return c;
}
Compiled &compiled()
{
	return compiledAll()[SageAssetManager::activeIsRau() ? 1 : 0];
}

/// a flag set's bits (by the data's numbering) as the names the layout has for them
template <class Mask>
void namedBits(const Sage::XmlView &v, const char *field, Mask &out, std::vector<std::string> *unknown = nullptr)
{
	const Sage::XmlField *f = v.field(field);
	if (!f || !v.has(field))
		return;
	const std::vector<uint32_t> words = v.flagWords(field);
	for (size_t w = 0; w < words.size(); ++w)
		for (Int b = 0; b < 32; ++b)
			if ((words[w] >> b) & 1)
				if (const char *name = layout().enumName(f->enumIndex, static_cast<Int>(w * 32 + b)))
				{
					const Int bit = Mask::getSingleBitFromName(name);
					if (bit >= 0)
						out.set(bit);
					else if (unknown)
						unknown->push_back(name);
				}
}

/// (rules 4, KO-1) a flag set's names by Red Alert 3's bits, as namedBits takes them (the field set)
void ra3Bits(const Sage::XmlView &v, const char *field, RA3Kinds &out)
{
	out = RA3Kinds();
	if (v.field(field) && v.has(field))
		out = ra3KindsOf(v, field);
}

/// CustomSageEngine (rules 4, E132 12-01, AIK-3) a status set's names by Red Alert 3's numbers (RA3WeaponStatuses::statusIndex), as namedBits
/// takes them (the field set)
void ra3StatusBits(const Sage::XmlView &v, const char *field, RA3Statuses &out)
{
	out = RA3Statuses();
	const Sage::XmlField *f = v.field(field);
	if (!f || !v.has(field))
		return;
	const std::vector<uint32_t> words = v.flagWords(field);
	for (size_t w = 0; w < words.size(); ++w)
		for (Int b = 0; b < 32; ++b)
			if ((words[w] >> b) & 1)
				if (const char *name = layout().enumName(f->enumIndex, static_cast<Int>(w * 32 + b)))
				{
					const Int index = RA3WeaponStatuses::statusIndex(name);
					if (index >= 0)
						out.index.push_back(index);
					else
						out.unknown = TRUE;
				}
}

/// CustomSageEngine (rules 4, E132 12-01, AIK-4) a KindOf flag set of a tokenized object (a module's: its words by the game's KindOf table)
/// by Red Alert 3's bits and the engine's names
void tokenKinds(const Sage::TokenObject &o, const char *field, RA3Kinds &ra3, KindOfMaskType &engine)
{
	const std::vector<uint32_t> words = o.getFlags(field, Sage::KindOfWords);
	for (size_t w = 0; w < words.size(); ++w)
		for (Int b = 0; b < 32; ++b)
			if ((words[w] >> b) & 1)
				for (const Sage::EnumName *e = Sage::KindOfNames; e->name; ++e)
					if (e->value == static_cast<Int>(w * 32 + b))
					{
						const Int bit = RA3GameObjectTemplate::kindOfBit(e->name);
						if (bit >= 0)
							ra3.bits.push_back(bit);
						else
							ra3.unknown = TRUE;
						const Int eb = KindOfMaskType::getSingleBitFromName(e->name);
						if (eb >= 0)
							engine.set(eb);
						break;
					}
}

void tokenStatuses(const Sage::TokenObject &o, const char *field, RA3Statuses &ra3, ObjectStatusMaskType &engine)
{
	const std::vector<uint32_t> words = o.getFlags(field, Sage::ObjectStatusWords);
	for (size_t w = 0; w < words.size(); ++w)
		for (Int b = 0; b < 32; ++b)
			if ((words[w] >> b) & 1)
				for (const Sage::EnumName *e = Sage::ObjectStatusNames; e->name; ++e)
					if (e->value == static_cast<Int>(w * 32 + b))
					{
						const Int idx = RA3WeaponStatuses::statusIndex(e->name);
						if (idx >= 0)
							ra3.index.push_back(idx);
						else
							ra3.unknown = TRUE;
						const Int eb = ObjectStatusMaskType::getSingleBitFromName(e->name);
						if (eb >= 0)
							engine.set(eb);
						break;
					}
}

} // namespace

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, KO-1) the AI's KindOf lists by Red Alert 3's bits (CSE_RA3_AI_KINDOF_OLD=1: the engine's, as before) */
//-------------------------------------------------------------------------------------------------
Bool aiKindOfNew()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_AI_KINDOF_OLD");
	return !(v != nullptr && v[0] == '1') && RA3Pathfinder::ra3Rules4Game();
}

Bool ra3KindsFor(const ThingTemplate *t)
{
	return t != nullptr && RA3GameObjectTemplate::of(t).hasKindOf() && aiKindOfNew();
}

Bool RA3Kinds::anyOf(const ThingTemplate *t) const
{
	for (Int bit : bits)
		if (RA3GameObjectTemplate::of(t).hasKindOfBit(bit))
			return TRUE;
	return FALSE;
}

Bool RA3Kinds::allOf(const ThingTemplate *t) const
{
	for (Int bit : bits)
		if (!RA3GameObjectTemplate::of(t).hasKindOfBit(bit))
			return FALSE;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, E132 12-01, AIK-3) the AI's status lists by Red Alert 3's numbers (CSE_RA3_AI_STATUSNAMES_OLD=1: the engine's,
	* as before) */
//-------------------------------------------------------------------------------------------------
Bool ra3StatusesFor(const Object *o)
{
	if (o == nullptr || RA3ObjectExtension::weaponStatuses(o) == nullptr || !RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *v = CSE_LOGIC_ENV("CSE_RA3_AI_STATUSNAMES_OLD");
	return !(v != nullptr && v[0] == '1');
}

Bool RA3Statuses::anyOn(const Object *o) const
{
	for (Int i : index)
		if (RA3WeaponStatuses::isOn(o, i))
			return TRUE;
	return FALSE;
}

Bool RA3Statuses::allOn(const Object *o) const
{
	if (unknown)
		return FALSE;
	for (Int i : index)
		if (!RA3WeaponStatuses::isOn(o, i))
			return FALSE;
	return TRUE;
}

RA3Kinds ra3KindsOf(const Sage::XmlView &v, const char *field)
{
	RA3Kinds out;
	const Sage::XmlField *f = v.field(field);
	if (!f)
		return out;
	const std::vector<uint32_t> words = v.flagWords(field);
	for (size_t w = 0; w < words.size(); ++w)
		for (Int b = 0; b < 32; ++b)
			if ((words[w] >> b) & 1)
				if (const char *name = layout().enumName(f->enumIndex, static_cast<Int>(w * 32 + b)))
				{
					const Int bit = RA3GameObjectTemplate::kindOfBit(name);
					if (bit >= 0)
						out.bits.push_back(bit);
					else
						out.unknown = TRUE;
				}
	return out;
}
const ThingTemplate *thingOf(UnsignedInt instanceId)
{
	SageAssetManager *mgr = SageAssetManager::active();
	if (!instanceId || !mgr || !TheThingFactory)
		return nullptr;
	Compiled &c = compiled();
	auto it = c.things.find(instanceId);
	if (it != c.things.end())
		return it->second;
	const Sage::Asset *a = mgr->find(Sage::hash("GameObject"), instanceId);
	// (0.5: the engine's name of the game's object, Common/SageGame.h)
	const ThingTemplate *t = a ? TheThingFactory->findTemplate(AsciiString(Sage::objectName(a->instanceName()).c_str()), FALSE) : nullptr;
	c.things[instanceId] = t;
	return t;
}

const RA3UpgradeTemplate *upgradeOf(UnsignedInt instanceId)
{
	SageAssetManager *mgr = SageAssetManager::active();
	if (!instanceId || !mgr || !TheRA3UpgradeCenter)
		return nullptr;
	Compiled &c = compiled();
	auto it = c.upgrades.find(instanceId);
	if (it != c.upgrades.end())
		return it->second;
	const Sage::Asset *a = mgr->find(Sage::hash("UpgradeTemplate"), instanceId);
	const RA3UpgradeTemplate *u = a ? TheRA3UpgradeCenter->findUpgrade(a->instanceName(), mgr->game()) : nullptr;
	c.upgrades[instanceId] = u;
	return u;
}

const char *buildHeuristicName(Int h)
{
	static const char *const NAMES[] = {
		"CONSTANT", "BEST_UNIT_EXPECTED", "BEST_UNIT_ACTUAL", "BEST_UNIT_WEIGHTED", "FEWEST_UNIT", "RANDOM_UNIT",
		"WORST_UNIT", "NEEDED_UNIT", "FACTORY", "TECH", "POWER", "REFINERY", "HARVESTER", "UNIQUE", "UPGRADE",
		"UPGRADE_TECH", "BUILD_TEST", "UPGRADE_TEST",
	};
	static_assert(sizeof(NAMES) / sizeof(NAMES[0]) == B_COUNT, "a name for each build heuristic");
	return h >= 0 && h < B_COUNT ? NAMES[h] : "?";
}

const char *targetKindName(Int k)
{
	static const char *const NAMES[] = {
		"EnemyStructure", "FriendlyStructure", "EnemyUnit", "FriendlyUnit", "UnderAttackBy", "EnemyUnitCloseToShore",
		"EnemyStructureCloseToShore", "NeutralGarrison", "EnemyGarrison", "Expansion", "TechBuilding", "Bridge", "Beacon",
		"Crate", "Help", "Husk", "Point", "UnpackBuildingPlacement", "NamedObject", "Waypoint", "Team",
	};
	static_assert(sizeof(NAMES) / sizeof(NAMES[0]) == T_COUNT, "a name for each target heuristic");
	return k >= 0 && k < T_COUNT ? NAMES[k] : "?";
}

const char *tacticName(Int k)
{
	static const char *const NAMES[] = {
		"SimpleAttack", "FlankAttack", "DefenseAvoidanceAttack", "SimpleSiege", "Engineer", "SimpleDefense", "StaticDefense",
		"ReactiveDefense", "SimpleExpansion", "ExactExpansion", "Hunt", "RoamingDefense", "GarrisonBuilding", "Scripted",
		"NullTactic",
	};
	static_assert(sizeof(NAMES) / sizeof(NAMES[0]) == TK_COUNT, "a name for each tactic");
	return k >= 0 && k < TK_COUNT ? NAMES[k] : "?";
}

const char *powerUseName(Int u)
{
	static const char *const NAMES[] = {
		"MOVEMENT", "CAPTURE", "UNPACK", "PACK", "AOE_ATTACK", "TOGGLE", "TIME_WARP", "DOMINATE", "DISGUISE", "JUMP", "DEPLOY",
		"SPEED_BOOST", "DUMB_FIRE", "UPGRADE", "INSTAKILL", "INVULNERABILITY", "ATTACHED_BOMB", "RUSH_ATTACK", "DISCHARGE",
		"PLAYER_AOE_ATTACK", "PLAYER_AOE_DEBUFF", "PLAYER_AOE_BUFF", "PLAYER_AOE_SHROUD_CLEAR", "PLAYER_POSITION_SWAP",
		"PLAYER_POWER_MAGNETIC_SATELLITE",
	};
	static_assert(sizeof(NAMES) / sizeof(NAMES[0]) == PU_COUNT, "a name for each power use");
	return u >= 0 && u < PU_COUNT ? NAMES[u] : "?";
}

const char *toggleHintName(Int h)
{
	static const char *const NAMES[] = {
		"TOGGLE_DEFAULT", "TOGGLE_ALWAYS", "TOGGLE_ONE_PER_TARGET", "TOGGLE_DEFENSE_PROTECT_OTHERS", "TOGGLE_DEFENSE_SELF_ONLY",
		"TOGGLE_WEAPON", "TOGGLE_TRANSFORM", "TOGGLE_SHORT_RANGE_WEAPON", "TOGGLE_IMMOBILIZE", "TOGGLE_LOCKDOWN",
		"TOGGLE_NO_HINT", "TOGGLE_AOE_ATTACK", "TOGGLE_LEECH_HEALTH_AND_WEAPON", "TOGGLE_STEALTH_OTHERS", "TOGGLE_SHIELD",
		"TOGGLE_HARPOON",
	};
	static_assert(sizeof(NAMES) / sizeof(NAMES[0]) == TH_COUNT, "a name for each toggle hint");
	return h >= 0 && h < TH_COUNT ? NAMES[h] : "?";
}

void ObjectFilter::compile(const Sage::XmlView &filter)
{
	*this = ObjectFilter();
	if (!filter.valid())
		return;
	m_set = TRUE;
	m_rule = filter.integer("Rule");
	const std::vector<uint32_t> rel = filter.flagWords("Relationship");
	m_relationships = rel.empty() ? 0 : static_cast<Int>(rel[0] & 0xF);
	namedBits(filter, "Include", m_kindInclude);
	namedBits(filter, "Exclude", m_kindExclude);
	ra3Bits(filter, "Include", m_ra3Include);    // (rules 4, KO-1)
	ra3Bits(filter, "Exclude", m_ra3Exclude);
	namedBits(filter, "StatusBitFlags", m_status);
	namedBits(filter, "StatusBitFlagsExclude", m_statusExclude);
	ra3StatusBits(filter, "StatusBitFlags", m_ra3Status);    // (rules 4, E132 12-01, AIK-3)
	ra3StatusBits(filter, "StatusBitFlagsExclude", m_ra3StatusExclude);
	for (uint32_t id : filter.ids("IncludeThing"))
		if (const ThingTemplate *t = thingOf(id))
			m_include.push_back(t);
	for (uint32_t id : filter.ids("ExcludeThing"))
		if (const ThingTemplate *t = thingOf(id))
			m_exclude.push_back(t);
}

void ObjectFilter::compileToken(const Sage::TokenObject &filter)
{
	*this = ObjectFilter();
	if (!filter.valid())
		return;
	m_set = TRUE;
	m_rule = filter.getInt("Rule", 0);
	const std::vector<uint32_t> rel = filter.getFlags("Relationship", 1);
	m_relationships = rel.empty() ? 0 : static_cast<Int>(rel[0] & 0xF);
	tokenKinds(filter, "Include", m_ra3Include, m_kindInclude);
	tokenKinds(filter, "Exclude", m_ra3Exclude, m_kindExclude);
	tokenStatuses(filter, "StatusBitFlags", m_ra3Status, m_status);
	tokenStatuses(filter, "StatusBitFlagsExclude", m_ra3StatusExclude, m_statusExclude);
	for (uint32_t id : filter.ids("IncludeThing"))
		if (const ThingTemplate *t = thingOf(id))
			m_include.push_back(t);
	for (uint32_t id : filter.ids("ExcludeThing"))
		if (const ThingTemplate *t = thingOf(id))
			m_exclude.push_back(t);
}

/// CustomSageEngine (rules 4, E88 11-29, R41C-6) rules 4 and CSE_RA3_AI_FILTER_NONE_OLD not set: the original's NONE and UNPARSED (4DC740)
static Bool aiFilterNoneNew()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_AI_FILTER_NONE_OLD");
	return !(v != nullptr && v[0] == '1') && RA3Pathfinder::ra3Rules4Game();
}

Bool ObjectFilter::ra3KindsRule(Int rule, const RA3Kinds &include, const RA3Kinds &exclude, const ThingTemplate *t)
{
	if (exclude.anyOf(t))
		return FALSE;
	// (4DC740, E1: the Exclude words first, then +4) ALL 1 takes it; ANY 2 one included (4D9B60); NONE 3 something included
	// (4D62E0) and every one of it (4D6300 against nothing forbidden); UNPARSED 0 none. CSE_RA3_AI_FILTER_NONE_OLD=1: NONE and
	// UNPARSED as ANY (as before)
	if (rule == 1)
		return TRUE;
	if (rule != 2 && aiFilterNoneNew())
		return rule == 3 && include.any() && include.allOf(t);
	return include.anyOf(t);
}

Bool ObjectFilter::matchesTemplate(const ThingTemplate *t) const
{
	if (!m_set)
		return TRUE;
	if (!t)
		return FALSE;
	for (const ThingTemplate *x : m_exclude)
		if (x->isEquivalentTo(t))
			return FALSE;
	for (const ThingTemplate *x : m_include)
		if (x->isEquivalentTo(t))
			return TRUE;
	// (rules 4, KO-1) the kinds by Red Alert 3's bits (a template with RA3KindOf); else the engine's, below (as before)
	if (ra3KindsFor(t))
	{
		return ra3KindsRule(m_rule, m_ra3Include, m_ra3Exclude, t);	// (rules 4, E88 11-29, R41C-6: NONE / UNPARSED as 4DC740)
	}
	if (m_kindExclude.any() && t->isAnyKindOf(m_kindExclude))
		return FALSE;
	// ALL: everything not excluded; ANY (and NONE): what it includes (the things it names, the kinds)
	if (m_rule == 1)
		return TRUE;
	// (rules 4, E88 11-29, R41C-6; 4DC740, E1) NONE: every kind it includes (none: no); UNPARSED: none (CSE_RA3_AI_FILTER_NONE_OLD=1:
	// as ANY, as before)
	if (m_rule != 2 && aiFilterNoneNew())
		return m_rule == 3 && m_kindInclude.any() && t->isKindOfMulti(m_kindInclude, KINDOFMASK_NONE);
	return m_kindInclude.any() && t->isAnyKindOf(m_kindInclude);
}

Bool ObjectFilter::matches(const Object *obj, const Player *forPlayer) const
{
	if (!m_set)
		return TRUE;
	if (!obj)
		return FALSE;
	const char *matchOld = CSE_LOGIC_ENV("CSE_RA3_AI_FILTER_MATCH_OLD");
	const Bool match112 = Sage::isRedAlert3Family() && RA3Pathfinder::ra3Rules4Game() && !(matchOld != nullptr && matchOld[0] == '1');
	if (m_relationships && (forPlayer || match112))
	{
		Int bits = 4;	// (4E39C0: without forPlayer, NEUTRAL)
		if (forPlayer)
		{
			const Player *owner = obj->getControllingPlayer();
			if (owner == forPlayer)
				bits = match112 ? (8 | 1) : 8;	// (4D9310: SAME_PLAYER also satisfies ALLIES)
			else
			{
				const Relationship r = obj->getTeam() ? forPlayer->getRelationship(obj->getTeam()) : NEUTRAL;
				bits = r == ALLIES ? 1 : r == ENEMIES ? 2 : 4;
			}
		}
		if ((m_relationships & bits) == 0)
			return FALSE;
	}
	// (rules 4, E132 12-01, AIK-3) by Red Alert 3's numbers (an object with Red Alert 3's statuses); else the engine's, as before
	if (ra3StatusesFor(obj))
	{
		if (m_ra3Status.any() && !(match112 ? m_ra3Status.anyOn(obj) : m_ra3Status.allOn(obj)))	// (4D9280 -> 4D6590: overlap)
			return FALSE;
		if (m_ra3StatusExclude.anyOn(obj))
			return FALSE;
		return matchesTemplate(obj->getTemplate());
	}
	if (m_status.any() && !(match112 ? obj->getStatusBits().testForAny(m_status) : obj->getStatusBits().testForAll(m_status)))
		return FALSE;
	if (m_statusExclude.any() && obj->getStatusBits().testForAny(m_statusExclude))
		return FALSE;
	return matchesTemplate(obj->getTemplate());
}

std::vector<Heuristic> heuristicsOf(const std::vector<Sage::XmlView> &items)
{
	std::vector<Heuristic> out;
	for (const Sage::XmlView &item : items)
	{
		Heuristic h;
		h.data = item;
		h.kind = H_COUNT;
		for (Int k = 0; k < H_COUNT; ++k)
			if (strcmp(item.element(), heuristicName(k)) == 0)
				h.kind = static_cast<HeuristicKind>(k);
		if (h.kind == H_COUNT)
		{
			DEBUG_LOG(("RA3AI: unknown heuristic %s", item.element()));
			continue;
		}
		if (h.kind == H_ENEMY_NEARBY)
			h.filter.compile(item.child("EnemyFilter"));
		else if (h.kind == H_OBJECT_EXISTS)
			h.filter.compile(item.child("ObjectFilter"));
		else if (h.kind == H_LINEAR_COMBINATION)
			for (const Sage::XmlView &w : item.list("WeightedHeuristic"))
			{
				std::vector<Heuristic> part = heuristicsOf(w.list("Heuristic"));
				if (part.empty())
					continue;
				h.weights.push_back(w.real("Weight", 0.5f));
				h.parts.push_back(part.front());
			}
		out.push_back(h);
	}
	return out;
}

namespace
{

/// the index of a name in a names function's (def: not there)
Int enumIndex(const char *name, const char *(*names)(Int), Int count, Int def)
{
	for (Int k = 0; name && k < count; ++k)
		if (strcmp(name, names(k)) == 0)
			return k;
	return def;
}

/// (R8.6) the instance id a tokenized object's reference field names (a strong reference: an index into the asset's
/// references; a weak one: the id itself)
UnsignedInt tokenRefId(const Sage::TokenObject &o, const char *field, const char *type)
{
	const uint32_t off = o.offset(field);
	if (!off || !o.asset())
		return 0;
	const uint32_t v = o.u32At(off);
	const Sage::Asset &a = *o.asset();
	if (v >= 1 && v <= a.refCount && a.refs && a.refs[v - 1].typeId == Sage::hash(type))
		return a.refs[v - 1].instanceId;
	return v;
}

/// the asset a tokenized object's reference field names (its newest version)
const Sage::Asset *tokenRef(const Sage::TokenObject &o, const char *field, const char *type)
{
	const UnsignedInt id = tokenRefId(o, field, type);
	SageAssetManager *mgr = SageAssetManager::active();
	return id && mgr ? newest(mgr->find(Sage::hash(type), id)) : nullptr;
}

/// (R8.6) a weapon (the engine's name: RA3_<its name>)
const WeaponTemplate *weaponOf(const Sage::Asset *asset)
{
	if (!asset || !TheWeaponStore)
		return nullptr;
	AsciiString name;
	name.format("%s%s", Sage::definitionPrefix().c_str(), asset->instanceName());
	return TheWeaponStore->findWeaponTemplate(name);
}

/// (R8.5) a target heuristic, compiled once a game
const TargetDef *targetOf(const Sage::Asset *asset)
{
	if (!asset)
		return nullptr;
	Compiled &c = compiled();
	auto it = c.targets.find(asset);
	if (it != c.targets.end())
		return it->second.get();
	Sage::XmlView v = Sage::XmlView::of(asset, layout());
	if (!v.valid())
	{
		c.targets[asset] = nullptr;
		return nullptr;
	}
	std::unique_ptr<TargetDef> t(new TargetDef);
	t->asset = asset;
	t->name = asset->instanceName();
	t->kind = enumIndex(v.enumName("HeuristicType"), targetKindName, T_COUNT, T_COUNT);
	static const char *const SORTS[] = {"Distance", "ThreatToGround", "ThreatToAir", "ThreatToWater", "Random", "ClosestToEnemy"};
	for (Int k = 0; k < SORT_COUNT; ++k)
		if (strcmp(v.enumName("SortType"), SORTS[k]) == 0)
			t->sort = k;
	std::vector<std::string> unknown;
	namedBits(v, "VitalKindOf", t->vital, &unknown);
	// (Red Alert 3's kinds the engine has not: an MCV, an expander (ArmyDefinition's); another: nothing is one)
	for (const std::string &u : unknown)
	{
		if (u == "MCV")
			t->vitalMCV = TRUE;
		else if (u == "EXPANSION_UNIT")
			t->vitalExpander = TRUE;
		else
			t->impossible = TRUE;
	}
	namedBits(v, "ForbiddenKindOf", t->forbidden);
	ra3Bits(v, "VitalKindOf", t->vitalRA3);    // (rules 4, KO-1)
	ra3Bits(v, "ForbiddenKindOf", t->forbiddenRA3);
	namedBits(v, "VitalObjectStatus", t->vitalStatus);
	namedBits(v, "ForbiddenObjectStatus", t->forbiddenStatus);
	ra3StatusBits(v, "VitalObjectStatus", t->vitalStatusRA3);    // (rules 4, E132 12-01, AIK-3)
	ra3StatusBits(v, "ForbiddenObjectStatus", t->forbiddenStatusRA3);
	t->primaryEnemiesOnly = v.boolean("HighestPriorityEnemyPlayersOnly", true);
	t->hasThreatRange = v.has("ThreatFinderRange");
	if (t->hasThreatRange)
		t->threatRange = v.real("ThreatFinderRange");
	t->searchRange = v.real("SearchRange", 1500.0f);
	if (v.has("Location"))
	{
		// (AITargetLocationType: Water, Land)
		const std::vector<uint32_t> w = v.flagWords("Location");
		t->location = w.empty() ? 0 : static_cast<Int>(w[0] & 3);
	}
	t->maxDistanceToShore = v.real("MaxDistanceToShore", 1000.0f);
	if (v.has("Relationship"))
	{
		const std::vector<uint32_t> w = v.flagWords("Relationship");
		t->relationships = w.empty() ? 0 : static_cast<Int>(w[0] & 0xF);
	}
	t->underAttack = v.boolean("UnderAttack");
	t->unique = v.boolean("RequireUniqueTarget");
	t->minDistanceFromEnemy = v.real("MinDistanceFromEnemy");
	t->beaconType = v.has("Beacon") ? v.integer("Beacon", -1) : -1;
	if (v.has("Name"))
		t->targetName = v.string("Name").c_str();
	t->destroyed = v.boolean("Destroyed");
	t->minDistanceFromConyardEntrance = v.real("MinDistanceFromConyardEntrance");
	t->ignoreConyardEntranceTime = v.real("IgnoreMinDistanceFromConyardEntranceForTime");
	for (const Sage::XmlView &pd : v.list("BuildingPlacementDistance"))
		t->placementDistances.push_back(pd.real("Distance"));
	const TargetDef *out = t.get();
	c.targets[asset] = std::move(t);
	return out;
}

const StateDef *stateOf(const Sage::Asset *asset)
{
	if (!asset)
		return nullptr;
	Compiled &c = compiled();
	auto it = c.states.find(asset);
	if (it != c.states.end())
		return it->second.get();
	Sage::XmlView v = Sage::XmlView::of(asset, layout());
	if (!v.valid())
	{
		c.states[asset] = nullptr;
		return nullptr;
	}
	std::unique_ptr<StateDef> s(new StateDef);
	s->asset = asset;
	s->view = v;
	s->name = asset->instanceName();
	s->heuristics = heuristicsOf(v.list("Heuristic"));
	for (const Sage::XmlView &share : v.child("Budget").list("AccountShare"))
	{
		const Int account = share.integer("Account", -1);
		if (account >= 0 && account < ACCOUNT_COUNT)
			s->share[account] = share.real("Percent");
	}
	for (const Sage::XmlView &e : v.list("BuildEntry"))
	{
		BuildEntry b;
		b.build = thingOf(e.id("Build"));
		b.upgrade = upgradeOf(e.id("Upgrade"));
		// (the data's numbering is the names' order: the layout has them)
		const char *h = e.enumName("Heuristic");
		b.heuristic = B_COUNT;
		for (Int k = 0; k < B_COUNT; ++k)
			if (strcmp(h, buildHeuristicName(k)) == 0)
				b.heuristic = k;
		b.percentLow = e.real("PercentLow");
		b.percentHigh = e.real("PercentHigh");
		b.expectedWeight = e.real("ExpectedEfficiencyWeight", 0.4f);
		b.actualWeight = e.real("ActualEfficiencyWeight", 0.6f);
		b.sampleSize = e.integer("SampleSizeForFullWeight", 10000);
		b.minTime = e.real("MinTime");
		b.forceTime = e.real("ForceTime", 99999.0f);
		b.blockNear.compile(e.child("BlockIfThingNearFactory"));
		b.blockDistance = e.real("BlockIfThingNearFactoryDistance", 150.0f);
		b.countModifier = e.real("CountModifier", 1.0f);
		b.score = e.real("Score");
		// (an entry for something the game has not got: left out)
		if ((b.build || b.upgrade) && b.heuristic < B_COUNT)
			s->entries.push_back(b);
	}
	// (R8.5) a strategic state's: its targets, its tactics
	s->maxTargets = v.integer("MaxTargets", 1);
	s->maxCopies = v.has("MaxRunningCopies") ? v.integer("MaxRunningCopies") : -1;
	s->maxInactiveCopies = v.has("MaxInactiveCopies") ? v.integer("MaxInactiveCopies") : -1;
	s->pathfindingCheckType = v.has("PathfindingCheckType") ? v.integer("PathfindingCheckType") : 0;
	s->cannotAttackTargetReaction = v.has("CannotAttackTargetReaction") ? v.integer("CannotAttackTargetReaction") : 0;
	for (const Sage::XmlView &t : v.list("TargetHeuristic"))
		if (const TargetDef *def = targetOf(t.ref("TargetHeuristic")))
			s->targets.push_back({def, t.integer("Priority", 10)});
	std::stable_sort(s->targets.begin(), s->targets.end(),
	                 [](const StateDef::Target &a, const StateDef::Target &b) { return a.priority > b.priority; });
	for (const Sage::XmlView &t : v.list("Tactic"))
	{
		TacticDef tactic;
		tactic.kind = enumIndex(t.enumName("Tactic"), tacticName, TK_COUNT, TK_NULL);
		tactic.name = tacticName(tactic.kind);
		tactic.targetless = t.boolean("Targetless");
		static const char *const ENDS[] = {"RAMPAGE", "DISBAND", "RETURN_HOME_AND_DISBAND", "PICK_NEW_TARGET"};
		tactic.end = TE_RAMPAGE;
		for (Int k = 0; k < 4; ++k)
			if (strcmp(t.enumName("EndBehavior"), ENDS[k]) == 0)
				tactic.end = k;
		tactic.disbandAfterRetreat = t.integer("DisbandAfterRetreatTeamSize");
		tactic.endIfStateTurnsOff = t.boolean("EndIfStateTurnsOff");
		tactic.difficulties = 0;
		for (Int d = 0; d < DIFFICULTY_COUNT; ++d)
			if (t.flag("Difficulty", d))
				tactic.difficulties |= 1 << d;
		tactic.distance = t.real("Distance", 400.0f);
		tactic.leashSlack = t.real("CombatLeashSlack", 1.5f);
		tactic.updateTime = t.real("UpdateTime", 1.0f);
		tactic.useTransports = t.boolean("UseTransports", true);
		tactic.view = t;
		tactic.useAesthetics = t.boolean("UseAestheticsManager");
		tactic.patrolIdleTime = t.real("AestheticsManagerPatrolIdleTime");
		tactic.harvesterDistance = t.real("AestheticsManagerMinDistanceFromHarvester");
		if (t.has("GatherWaypoint"))
			tactic.gatherWaypoint = t.string("GatherWaypoint").c_str();
		for (const Sage::XmlView &tt : t.list("TeamTemplate"))
		{
			TeamDef team;
			team.minUnits = tt.integer("MinUnits", 1);
			team.maxUnits = tt.has("MaxUnits") ? tt.integer("MaxUnits") : -1;
			team.minPowerAdvantage = tt.has("MinPowerAdvantage") ? tt.real("MinPowerAdvantage") : -1.0f;
			team.maxTypes = tt.has("MaxTypesOfUnits") ? tt.integer("MaxTypesOfUnits") : -1;
			namedBits(tt, "IncludeKindOf", team.include);
			namedBits(tt, "ExcludeKindOf", team.exclude);
			ra3Bits(tt, "IncludeKindOf", team.includeRA3);    // (rules 4, KO-1)
			ra3Bits(tt, "ExcludeKindOf", team.excludeRA3);
			static const char *const PRIORITIES[] = {"DEFAULT", "DEFENSE", "LOW", "STANDARD", "DEFENSE_HIGH", "HIGH", "COOP",
			                                         "SCRIPTED", "HOTSPOT"};
			for (Int k = 0; k < 9; ++k)
				if (strcmp(tt.enumName("Priority"), PRIORITIES[k]) == 0)
					team.priority = k;
			static const char *const RELEASES[] = {"ALWAYS_RELEASE", "RELEASE_TO_PRIORITY", "NEVER_RELEASE"};
			for (Int k = 0; k < 3; ++k)
				if (strcmp(tt.enumName("ReleaseType"), RELEASES[k]) == 0)
					team.release = k;
			team.alwaysRecruit = tt.boolean("AlwaysRecruit");
			team.recruitInCombat = tt.boolean("AllowRecruitUnitsInCombat");
			team.requireCanAttack = tt.boolean("RequireCanAttackTarget");
			team.sortByDistance = tt.boolean("SortByDistance", true);
			team.sortFromHome = strcmp(tt.enumName("DistanceSortPoint"), "HOME_BASE") == 0;
			team.microManager = tt.ref("MicroManager");
			team.micro = microOf(team.microManager);
			if (tt.has("AllowedLocomotorTypes"))
			{
				const std::vector<uint32_t> w = tt.flagWords("AllowedLocomotorTypes");
				team.moves = w.empty() ? 0 : static_cast<Int>(w[0] & 0xF);
			}
			team.filter.compile(tt.child("ObjectFilter"));
			team.baseDefenseTeam = tt.boolean("IsBaseDefenseTeam");
			team.registeredObjectSet = tt.integer("RegisteredObjectSet");
			team.baseDefenseMaxDistance = tt.has("BaseDefenseMaxDistance") ? tt.real("BaseDefenseMaxDistance") : -1.0f;
			for (const Sage::XmlView &cu : tt.list("CreateUnits"))
			{
				TeamDef::Create c;
				c.thing = thingOf(cu.id("UnitName"));
				c.minUnits = cu.integer("MinUnits", 1);
				const char *maxOld = CSE_LOGIC_ENV("CSE_RA3_AI_TEAM_MAX_UNITS_OLD");
				if (Sage::isRedAlert3Family() && !(maxOld != nullptr && maxOld[0] == '1'))
					c.maxUnits = cu.integer("MaxUnits", 1);	// (428940, 889F90: defaults to 1, unclamped by MinUnits)
				else
					c.maxUnits = std::max(cu.integer("MaxUnits", 1), c.minUnits);
				c.experienceLevel = std::max(cu.integer("ExperienceLevel", 1), 1);
				if (c.thing)
					team.create.push_back(c);
			}
			tactic.teams.push_back(team);
		}
		s->tactics.push_back(tactic);
	}
	const StateDef *out = s.get();
	c.states[asset] = std::move(s);
	return out;
}

/// the states of a list (BudgetState, BuildState, StrategicState) for a difficulty, in their order
std::vector<const StateDef *> statesFor(const Sage::XmlView &p, const char *list, Int difficulty)
{
	std::vector<const StateDef *> out;
	for (const Sage::XmlView &e : p.list(list))
		if (e.flag("Difficulty", difficulty))
			if (const StateDef *s = stateOf(e.ref("State")))
				out.push_back(s);
	return out;
}

} // namespace

const Personality *personality(const Sage::Asset *asset, Int difficulty)
{
	if (!asset || difficulty < 0 || difficulty >= DIFFICULTY_COUNT)
		return nullptr;
	Compiled &c = compiled();
	const std::pair<const Sage::Asset *, Int> key(asset, difficulty);
	auto it = c.personalities.find(key);
	if (it != c.personalities.end())
		return it->second.get();
	Sage::XmlView v = Sage::XmlView::of(asset, layout());
	if (!v.valid() || strcmp(v.typeName(), "AIPersonalityDefinition") != 0)
	{
		c.personalities[key] = nullptr;
		return nullptr;
	}
	std::unique_ptr<Personality> p(new Personality);
	// (the schema's, E2) where a field is not in the data. Command & Conquer 3's and Kane's Wrath's have not all of these: as they were for them
	const Bool others = Sage::tiberiumGame();
	p->asset = asset;
	p->view = v;
	p->name = asset->instanceName();
	p->difficulty = difficulty;
	p->budgetStates = statesFor(v, "BudgetState", difficulty);
	p->buildStates = statesFor(v, "BuildState", difficulty);
	p->strategicStates = statesFor(v, "StrategicState", difficulty);
	for (const Sage::XmlView &o : v.list("OpeningMove"))
	{
		if (!o.flag("Difficulty", difficulty))
			continue;
		Opening op;
		op.move = Sage::XmlView::of(o.ref("Name"), layout());
		if (!op.move.valid())
			continue;
		op.name = op.move.asset()->instanceName();
		op.weight = o.real("Weight", 1.0f);
		op.heuristics = heuristicsOf(o.list("Heuristic"));
		for (const Sage::XmlView &order : op.move.list("Order"))
		{
			OpeningOrder oo;
			oo.time = order.real("Time");
			oo.buildName = order.string("Build").c_str();
			if (!oo.buildName.isEmpty() && TheThingFactory)
				oo.build = TheThingFactory->findTemplate(AsciiString(Sage::objectName(oo.buildName.str()).c_str()), FALSE);
			if (!oo.buildName.isEmpty() && !oo.build && TheRA3UpgradeCenter)
				oo.upgrade = TheRA3UpgradeCenter->findUpgrade(oo.buildName);
			oo.account = order.integer("Account", ACCOUNT_SLUSH_FUND);
			oo.deposit = static_cast<UnsignedInt>(order.integer("Deposit"));
			op.orders.push_back(oo);
		}
		p->openings.push_back(op);
	}
	// (E274 12-18, AI_CHEAT_FIRST: R52B-8 = R52-28, 886010 / 49BDAE, E2 + compiled streams: inherited entries come first
	// and 886010 returns the FIRST entry matching the difficulty, so skirmish personalities inherit CoopBasePersonality's
	// Brutal 200% income -- already active -- and 53 campaign coop personalities keep Easy 100% / Brutal 200%. =1: last entry)
	const char *cheatFirstOld = CSE_LOGIC_ENV("CSE_RA3_AI_CHEAT_FIRST_OLD");
	const Bool cheatFirst = RA3Pathfinder::ra3Rules4Game() && !(cheatFirstOld != nullptr && cheatFirstOld[0] == '1');
	for (const Sage::XmlView &e : v.list("ResourceMultiplierCheat"))
		if (e.flag("Difficulty", difficulty))
		{
			p->resourceMultiplier = e.real("Percentage", 1.0f);
			if (cheatFirst)
				break;
		}
	for (const Sage::XmlView &e : v.list("UnitCap"))
		if (e.flag("Difficulty", difficulty))
			p->unitCap = e.integer("Cap", 100);
	for (const Sage::XmlView &e : v.list("BuildDelay"))
		if (e.flag("Difficulty", difficulty))
			p->buildDelay = e.real("Delay");
	for (const Sage::XmlView &e : v.list("SpecificUnitCap"))
	{
		if (!e.flag("Difficulty", difficulty))
			continue;
		const ThingTemplate *t = thingOf(e.id("Unit"));
		if (!t)
			continue;
		Bool found = FALSE;
		for (Personality::UnitCap &u : p->specificUnitCaps)
			if (u.thing == t)
			{
				u.cap = e.integer("Cap", 1);
				found = TRUE;
			}
		if (!found)
			p->specificUnitCaps.push_back({t, e.integer("Cap", 1)});
	}
	for (const Sage::XmlView &e : v.list("PowerChoice"))
		if (const Sage::Asset *power = e.ref("PlayerPower"))
			p->powerChoices.push_back({power, e.real("Weight", 0.2f)});
	for (const Sage::XmlView &e : v.list("UnitModifier"))
	{
		if (!e.flag("Difficulty", difficulty))
			continue;
		const ThingTemplate *t = thingOf(e.id("Unit"));
		if (!t)
			continue;
		Bool found = FALSE;
		for (Personality::UnitModifier &u : p->unitModifiers)
			if (u.thing == t)
			{
				u.offense = e.real("OffensiveModifier", 1.0f);
				u.defense = e.real("DefensiveModifier", 1.0f);
				found = TRUE;
			}
		if (!found)
			p->unitModifiers.push_back({t, e.real("OffensiveModifier", 1.0f), e.real("DefensiveModifier", 1.0f)});
	}
	p->costWeight = v.real("UnitBuilderCostEffectivenessWeight", 1.0f);
	p->moneyVersusTime = v.real("UnitBuilderMoneyVersusTimePreference", 0.5f);
	p->offensivePreference = v.real("UnitBuilderOverallOffensivePreference", 1.0f);
	p->defensivePreference = v.real("UnitBuilderOverallDefensivePreference", 1.0f);
	p->towerWeight = v.real("UnitBuilderEnemyTowerWeight", 1.0f);
	p->enemyNearbyDistance = v.real("UnitBuilderEnemyNearbyDistance", 800.0f);
	p->enemyNearbyMultiplier = static_cast<Real>(v.integer("UnitBuilderEnemyNearbyMultiplier", 4));
	p->usePlayerPowers = v.flag("UsePlayerPowersAtDifficulty", difficulty);
	p->repairBuildings = v.flag("RepairBuildingsAtDifficulty", difficulty);
	p->countAsStructure.compile(v.child("CountAsStructureForBuildPurposesFilter"));
	p->skirmishPersonality = v.boolean("SkirmishPersonality");
	p->coopPersonality = v.boolean("CoopPersonality");
	p->canBuildInAlliedBuildRadii = v.boolean("CanBuildInAlliedBuildRadii");
	p->handleNoPower = v.flag("EmergencyManagerHandleNoPowerAtDifficulty", difficulty);
	p->secondsTillTargetsExpire = v.real("SecondsTillTargetsExpire", others ? 14.0f : 15.0f);
	p->defaultThreatFindRadius = v.real("DefaultThreatFindRadius", 500.0f);	// (486670, +32)
	p->buildTechEfficiencyThreshold = v.real("BuildTechEfficiencyThreshold", others ? 0.0f : 0.5f);
	p->buildTechMinPowerAdvantage = v.real("BuildTechMinPowerAdvantage", others ? 0.0f : 1.1f);
	p->buildExtraFactoryMinTime = v.real("BuildExtraFactoryMinTime", others ? 0.0f : 240.0f);
	p->maxStrategicTargets = v.integer("MaxStrategicTargets", others ? 20 : 32);
	p->assaultBeaconRadius = v.real("AssaultBeaconRadius", others ? 250.0f : 300.0f);
	p->holdObjectBeaconRadius = v.real("HoldObjectBeaconRadius", others ? 200.0f : 300.0f);
	p->holdPositionBeaconRadius = v.real("HoldPositionBeaconRadius", others ? 250.0f : 300.0f);
	p->coopMonitorUpdateTime = v.real("CoopMonitorUpdateTime", others ? 1.0f : 5.0f);
	p->structureSaveChance = difficulty == DIFFICULTY_EASY ? v.real("StructureSaveChanceEasy")
	                       : difficulty == DIFFICULTY_MEDIUM ? v.real("StructureSaveChanceMedium")
	                       : v.real("StructureSaveChanceHard");
	for (const Sage::XmlView &e : v.list("BuildDelayRange"))
		if (e.flag("Difficulty", difficulty))
		{
			p->buildDelayMin = e.real("MinDelay");
			p->buildDelayMax = e.real("MaxDelay");
		}
	for (const Sage::XmlView &e : v.list("UnitBuilderUnitChoiceStrategy"))
		if (e.flag("Difficulty", difficulty))
		{
			p->unitChoiceShape = e.integer("Shape");
			p->unitChoiceStdDev = e.real("StandardDeviation", 1.0f);
		}
	for (const Sage::XmlView &e : v.list("UnitBuilderUnitChoiceStrategyAdaptive"))
		if (e.flag("Difficulty", difficulty))
		{
			p->adaptiveMinEff = e.real("MinEffectiveness", 0.5f);
			p->adaptiveMaxEff = e.real("MaxEffectiveness", 0.5f);
			p->adaptiveMinStdDev = e.real("MinStandardDeviation", 0.5f);
			p->adaptiveMaxStdDev = e.real("MaxStandardDeviation", 0.5f);
		}
	for (const Sage::XmlView &e : v.list("UnitBuilderEvaluationDelayRange"))
		if (e.flag("Difficulty", difficulty))
		{
			p->unitEvalMinDelay = e.real("MinDelay");
			p->unitEvalMaxDelay = e.real("MaxDelay");
			p->useAllAvailableQueues = e.boolean("UseAllAvailableQueues", TRUE);
		}
	const Personality *out = p.get();
	c.personalities[key] = std::move(p);
	return out;
}

std::vector<const Sage::Asset *> skirmishPersonalities(const char *side)
{
	Sage::ScopedGame sg(Sage::isDualRauSide(side) ? Sage::Game::Uprising : (TheSageAssetManager ? TheSageAssetManager->game() : Sage::currentGame()));
	const char *baseSide = Sage::baseSideName(side);
	std::vector<const Sage::Asset *> out;
	const UnsignedInt sideId = Sage::instanceHash(baseSide ? baseSide : "");
	for (const Sage::XmlView &v : all("AIPersonalityDefinition"))
	{
		if (!v.boolean("SkirmishPersonality"))
			continue;
		for (uint32_t id : v.ids("Side"))
			if (id == sideId)
			{
				out.push_back(v.asset());
				break;
			}
	}
	return out;
}

const Sage::Asset *personalityForSide(const Sage::Asset *asset, const char *side)
{
	Sage::ScopedGame sg(Sage::isDualRauSide(side) ? Sage::Game::Uprising : (TheSageAssetManager ? TheSageAssetManager->game() : Sage::currentGame()));
	const char *baseSide = Sage::baseSideName(side);
	Sage::XmlView v = Sage::XmlView::of(asset, layout());
	const UnsignedInt sideId = Sage::instanceHash(baseSide ? baseSide : "");
	const char *sideOld = CSE_LOGIC_ENV("CSE_RA3_AI_PERSONALITY_SIDE_OLD");
	if (Sage::isRedAlert3Family() && !(sideOld != nullptr && sideOld[0] == '1') && v.valid())
	{
		// (88B9F0 -> 885E10, 8860E0, E1) non-skirmish personalities return immediately; skirmish ones check Side, then PersonalityMap targets' Side, else 8860E0 draw
		if (!v.boolean("SkirmishPersonality"))
			return asset;
		const auto supportsSide = [sideId](const Sage::XmlView &pv) {
			for (uint32_t id : pv.ids("Side"))
				if (id == sideId)
					return true;
			return false;
		};
		if (!baseSide || !*baseSide || supportsSide(v))
			return asset;
		for (const Sage::XmlView &m : v.list("PersonalityMap"))
			if (const Sage::Asset *p = m.ref("Personality"))
			{
				const Sage::XmlView mpv = Sage::XmlView::of(p, layout());
				if (mpv.valid() && supportsSide(mpv))
					return p;
			}
		const std::vector<const Sage::Asset *> pool = skirmishPersonalities(side);
		if (pool.empty())
		{
			GameLogicRandomValue(0, -1);	// (8860E0: Rand_rangeInt(0, i - 1) still runs when i == 0)
			return nullptr;
		}
		return pool[GameLogicRandomValue(0, static_cast<Int>(pool.size()) - 1)];
	}
	for (const Sage::XmlView &m : v.list("PersonalityMap"))
		if (m.id("Side") == sideId)
			if (const Sage::Asset *p = m.ref("Personality"))
				return p;
	return asset;
}

const std::vector<const ThingTemplate *> &wallPieces()
{
	static std::vector<const ThingTemplate *> walls;
	static UnsignedInt generation = ~0u;
	if (generation != dataGeneration())
	{
		generation = dataGeneration();
		walls.clear();
		for (const Sage::XmlView &v : all("ArmyDefinition"))
			if (const ThingTemplate *wall = thingOf(v.id("WallPiece")))
				if (std::find(walls.begin(), walls.end(), wall) == walls.end())
					walls.push_back(wall);
	}
	return walls;
}

const Army *army(const char *side)
{
	Sage::ScopedGame sg(Sage::isDualRauSide(side) ? Sage::Game::Uprising : (TheSageAssetManager ? TheSageAssetManager->game() : Sage::currentGame()));
	Compiled &c = compiled();
	const std::string key = side ? side : "";
	auto it = c.armies.find(key);
	if (it != c.armies.end())
		return it->second.get();
	std::unique_ptr<Army> a;
	const char *baseSide = Sage::baseSideName(side);
	const std::string want = std::string("PlayerTemplate:") + (baseSide ? baseSide : "");
	for (const Sage::XmlView &v : all("ArmyDefinition"))
	{
		if (_stricmp(v.string("Side").c_str(), want.c_str()) != 0)
			continue;
		a.reset(new Army);
		a->mcv = thingOf(v.id("MCVTemplate"));
		a->gatherer = thingOf(v.id("GathererTemplate"));
		a->expander = thingOf(v.id("ExpanderTemplate"));
		a->energyProducer = thingOf(v.id("EnergyProducer"));
		a->primaryCollector = thingOf(v.id("PrimaryResourceNodeCollector"));
		a->primaryThingToBuild = thingOf(v.id("PrimaryResourceThingToBuild"));
		a->secondaryCollector = thingOf(v.id("SecondaryResourceNodeCollector"));
		a->vehicleRepair = thingOf(v.id("VehicleRepairFacility"));
		a->navalRepair = thingOf(v.id("NavalRepairFacility"));
		a->aircraftRepair = thingOf(v.id("AircraftRepairFacility"));
		a->wall = thingOf(v.id("WallPiece"));
		for (uint32_t tid : v.ids("TechStructure"))
			if (const ThingTemplate *ts = thingOf(tid))
				a->techStructures.push_back(ts);
		break;
	}
	const Army *out = a.get();
	c.armies[key] = std::move(a);
	return out;
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, E132 12-01, AIK-3; CSE_RA3_AI_STATUSNAMES_OLD) a target heuristic's statuses on an object: all the vital ones on,
	* none of the forbidden ones (by Red Alert 3's numbers for an object with Red Alert 3's statuses, else the engine's names, as before);
	* the findTargets test, and the scenarios' "expect <unit> aitargetstatus" (by the heuristic's name; known: it is one) */
//-------------------------------------------------------------------------------------------------
Bool targetStatusesTake(const TargetDef &def, const Object *o)
{
	if (ra3StatusesFor(o))
		return !((def.vitalStatusRA3.any() && !def.vitalStatusRA3.allOn(o)) || def.forbiddenStatusRA3.anyOn(o));
	return !((def.vitalStatus.any() && !o->getStatusBits().testForAll(def.vitalStatus)) ||
			 (def.forbiddenStatus.any() && o->getStatusBits().testForAny(def.forbiddenStatus)));
}

Bool targetStatusesTake(const char *heuristic, const Object *o, Bool &known)
{
	known = FALSE;
	if (heuristic == nullptr || o == nullptr)
		return FALSE;
	Sage::ScopedGame sg(o->getTemplate() ? SageAssetManager::gameForEngineName(o->getTemplate()->getName().str()) : Sage::currentGame());
	SageAssetManager *mgr = SageAssetManager::active();
	if (!mgr)
		return FALSE;
	const TargetDef *def = targetOf(newest(mgr->find("AITargetingHeuristic", heuristic)));
	if (def == nullptr)
		return FALSE;
	known = TRUE;
	return targetStatusesTake(*def, o);
}

const MicroDef *microOf(const Sage::Asset *asset)
{
	if (!asset)
		return nullptr;
	Compiled &c = compiled();
	auto it = c.micros.find(asset);
	if (it != c.micros.end())
		return it->second.get();
	Sage::XmlView v = Sage::XmlView::of(asset, layout());
	if (!v.valid())
	{
		c.micros[asset] = nullptr;
		return nullptr;
	}
	std::unique_ptr<MicroDef> m(new MicroDef);
	m->name = asset->instanceName();
	m->view = v;
	m->retreatPowerAdvantage = v.real("RetreatPowerAdvantage", 0.25f);
	m->retreatMinDistanceFromBase = v.real("RetreatMinDistanceFromBase", 900.0f);
	m->pullbackInjured = v.boolean("PullbackInjured", true);
	m->pullbackHealth = v.real("PullbackInjuredHealthPct", 0.2f);
	m->useSpecialPowers = v.boolean("UseSpecialPowers", true);
	m->powerDelayMin = v.real("SpecialPowerDelayMinimum");
	m->powerDelayMax = v.real("SpecialPowerDelayMaximum");
	m->harvesterManager = v.boolean("IsHarvesterManager");
	m->crush = v.boolean("Crush");
	m->crushPreference = v.real("CrushPreference", 1.0f);
	m->enterGarrisons = v.boolean("EnterGarrisons", true);
	m->garrisonDistance = v.real("EnterGarrisonableStructureDistance", 150.0f);
	m->clearGarrisons = v.boolean("ClearGarrisons", true);
	m->dodgeThreats = v.boolean("DodgeThreats", true);
	m->dodgeReactionMin = v.real("DodgeThreatsReactionTimeMin");
	m->dodgeReactionMax = v.real("DodgeThreatsReactionTimeMax");
	m->dodgeReaction = 0.5f * (v.real("DodgeThreatsReactionTimeMin") + v.real("DodgeThreatsReactionTimeMax"));
	m->unitIdleTime = v.real("MaxUnitIdleTime", 10.0f);
	m->unitIdleDistance = v.real("MaxUnitIdleDistanceChange", 50.0f);
	m->blockedToDestroyWalls = v.real("FractionBlockedToDestroyWalls", 0.5f);
	// CustomSageEngine (rules 4, E89 11-29, R42A-2; CSE_RA3_AI_MICRO_STATE_OLD) the state machine's fields (read whatever the switch: only
	// updateTeamMicro uses them)
	m->updateTime = v.real("UpdateTime", 1.0f);
	m->engageHostile = v.boolean("EngageHostileTargets", true);
	m->engagePassive = v.boolean("EngagePassiveTargets", true);
	m->engageTactical = v.boolean("EngageTacticalTarget", true);
	m->searchMultiplier = v.real("EnemySearchDistanceVisionMultiplier", 1.25f);
	m->tempBonusTime = v.real("MinTimeToKeepTempVisionRangeBonus", 10.0f);
	m->gatherBonus = v.real("GatherTempVisionRangeBonus", 1.5f);
	m->retreatBonus = v.real("RetreatTempVisionRangeBonus", 1.5f);
	m->armyDistance = v.real("MaxDistanceFromTeamToIncludeInArmy", 600.0f);
	m->keepTargetMin = v.real("TimeToKeepTargetMin");
	m->keepTargetMax = v.real("TimeToKeepTargetMax");
	m->cleanupAdvantage = v.real("CleanupPowerAdvantage", 4.0f);
	m->useGather = v.boolean("UseGatherState", true);
	m->canSiege = v.boolean("CanUseSiegeState", true);
	m->siegeBuffer = v.real("SiegeWeaponBuffer", 1.15f);
	m->alphaHealth = v.real("AlphaStrikeTargetHealthPct", 0.5f);
	m->alphaTimeToKill = v.real("AlphaStrikeTargetTimeToKill", 4.0f);
	m->alphaEngineerDistance = v.real("AlphaStrikeEngineerDistanceFromStructure", 200.0f);
	m->ignoreBaseDistance = v.real("MinDistanceFromBaseToIgnoreTargets");
	m->ignoreTargets.compile(v.child("IgnoreTargets"));
	// CustomSageEngine (rules 4, E152 12-05, package 8B) COMBAT's and GATHER's fields (read whatever the switches: only they use them)
	m->randomScore = v.real("RandomTargetScoreModifier");
	m->maxTeamIdleTime = v.real("MaxTeamIdleTime", 30.0f);
	// CustomSageEngine (rules 4, E132 12-01, R44B-3; CSE_RA3_AI_POWER_DRAWS_OLD) the delays after a power of one use (SpecificSpecialPowerDelay)
	for (const Sage::XmlView &d : v.list("SpecificSpecialPowerDelay"))
	{
		MicroDef::PowerDelay p;
		p.use = enumIndex(d.enumName("PowerType"), powerUseName, PU_COUNT, PU_COUNT);
		p.hint = enumIndex(d.enumName("TogglePowerSubType"), toggleHintName, TH_COUNT, TH_DEFAULT);
		p.min = d.real("MinimumDelay");
		p.max = d.real("MaximumDelay");
		m->powerDelays.push_back(p);
	}
	m->passiveSearchDistance = v.real("PassiveTargetSearchDistance", 200.0f);
	m->maxTeamIdleDistanceChange = v.real("MaxTeamIdleDistanceChange", 50.0f);
	m->retreatMinDistanceToFallback = v.real("RetreatMinDistanceToFallback", 300.0f);
	m->retreatSpeedBuffer = v.real("RetreatSpeedBuffer");
	m->maxSecondaryDamageFraction = v.real("MaxSecondaryDamageFraction", 0.25f);
	m->reverseMove = v.boolean("ReverseMove");
	m->enterBaseDefenses = v.boolean("EnterBaseDefenses");
	m->enterBaseDefensesWhenIdle = v.boolean("EnterBaseDefensesWhenIdle");
	m->canCollectCratesWhenIdle = v.boolean("CanCollectCratesWhenIdle");
	for (const Sage::XmlView &tb : v.list("TargetBias"))
	{
		MicroDef::TargetBias b;
		b.unit = thingOf(tb.id("UnitName"));
		b.healthMult = tb.real("HealthMultiplier", 1.0f);
		b.damageMult = tb.real("DamageMultiplier", 1.0f);
		b.healthOverride = tb.has("HealthOverride") ? tb.real("HealthOverride") : -1.0f;
		b.damageOverride = tb.has("DamageOverride") ? tb.real("DamageOverride") : -1.0f;
		if (b.unit)
			m->targetBiases.push_back(b);
	}
	const MicroDef *out = m.get();
	c.micros[asset] = std::move(m);
	return out;
}

const std::vector<AbilityDef> &abilitiesOf(const ThingTemplate *t)
{
	static const std::vector<AbilityDef> none;
	if (!t)
		return none;
	Sage::ScopedGame sg(SageAssetManager::gameForEngineName(t->getName().str()));
	SageAssetManager *mgr = SageAssetManager::active();
	if (!mgr)
		return none;
	Compiled &c = compiled();
	auto it = c.abilities.find(t);
	if (it != c.abilities.end())
		return it->second;
	std::vector<AbilityDef> &out = c.abilities[t];
	// (RA3_AI_ABILITIES=1: what is found, to stderr)
	static const bool tell = getenv("RA3_AI_ABILITIES") != nullptr;
	// its Red Alert 3 / Uprising GameObject: its command set, its toggles' states
	const Sage::Asset *go = newest(mgr->find("GameObject", Sage::dataObjectName(t->getName().str()).c_str()));
	if (!go || !go->data)
	{
		if (tell)
			fprintf(stderr, "[ra3abilities] %s: no GameObject\n", t->getName().str());
		return out;
	}
	const Sage::TokenObject root = Sage::TokenObject::root(*go);
	const Sage::Asset *set = tokenRef(root, "CommandSet", "LogicCommandSet");
	const Sage::XmlView sv = set ? Sage::XmlView::of(set, layout()) : Sage::XmlView();
	if (!sv.valid())
	{
		if (tell)
			fprintf(stderr, "[ra3abilities] %s: no command set (%s)\n", t->getName().str(), set ? set->instanceName() : "none");
		return out;
	}
	if (tell)
		fprintf(stderr, "[ra3abilities] %s: command set %s, %d commands\n", t->getName().str(), set->instanceName(),
		        static_cast<int>(sv.ids("Cmd").size()));
	const std::vector<Sage::TokenObject> behaviors = root.list("Behaviors");
	for (uint32_t id : sv.ids("Cmd"))
	{
		const Sage::Asset *cmd = newest(mgr->find(Sage::hash("LogicCommand"), id));
		const Sage::XmlView cv = cmd ? Sage::XmlView::of(cmd, layout()) : Sage::XmlView();
		const Sage::XmlView info = cv.valid() ? cv.child("AISpecialPowerInfo") : Sage::XmlView();
		const Sage::Asset *sp = cv.valid() ? cv.ref("SpecialPower") : nullptr;
		if (tell)
			fprintf(stderr, "[ra3abilities]   command %08X: %s, info %d, power %s\n", id, cmd ? cmd->instanceName() : "?",
			        info.valid() ? 1 : 0, sp ? sp->instanceName() : "-");
		if (!info.valid() || !sp || !TheRA3SpecialPowerStore)
			continue;
		AbilityDef a;
		a.power = TheRA3SpecialPowerStore->findSpecialPowerTemplate(sp->instanceName(), mgr->game());
		if (!a.power)
			continue;
		a.command = cmd->instanceName();
		a.use = enumIndex(info.enumName("Heuristic"), powerUseName, PU_COUNT, PU_COUNT);
		static const char *const MANAGERS[] = {"SKIRMISH_AI", "TACTIC", "MICRO_MANAGER", "BUILDER"};
		for (Int k = 0; k < 4; ++k)
			if (strcmp(info.enumName("Manager"), MANAGERS[k]) == 0)
				a.manager = k;
		// (LogicCommandOptions: NEED_TARGET_ENEMY_OBJECT, _NEUTRAL_, _ALLY_ 0..2; NEED_TARGET_POS 8)
		a.atObject = cv.flag("Options", 0) || cv.flag("Options", 1) || cv.flag("Options", 2);
		a.atPosition = cv.flag("Options", 8);
		// (S-A2, SM-03) its power's TargetType (SpecialPowerTemplateTargetType, as RA3UIData reads it: LOCATION 0,
		// LOCATION_AND_ANGLE 1, OBJECT 2, OBJECT_OR_LOCATION 3, NONE 4; RA3AIMicro's atObjectOf)
		a.targetType = sp->data ? Sage::TokenObject::root(*sp).getInt("TargetType", 4) : 4;
		// CustomSageEngine (rules 4, E132 12-01, the computer's powers package) its power's NumTargets, IS_PLAYER_POWER, its radius (83C7B0:
		// FIND_REACHABLE_TARGETS ? ReachableTargetsCircleDisplayRadius : RadiusCursorRadius, E2 layout)
		if (sp->data)
		{
			const Sage::TokenObject spt = Sage::TokenObject::root(*sp);
			a.numTargets = spt.getInt("NumTargets", 1);
			a.playerPower = spt.flagNamed("Flags", "IS_PLAYER_POWER");
			a.powerRadius = spt.flagNamed("Flags", "FIND_REACHABLE_TARGETS") ? spt.getFloat("ReachableTargetsCircleDisplayRadius")
																			  : spt.getFloat("RadiusCursorRadius");
			// (rules 4, E149 12-05, spec F) MaxCastRange / MinCastRange (8A5DB0's DEPLOY distances, +228 / +232)
			a.maxCastRange = spt.getFloat("MaxCastRange", 1000000.0f);
			a.minCastRange = spt.getFloat("MinCastRange", 0.0f);
		}
		a.distance = info.real("Distance", 100.0f);
		a.healthFraction = info.real("HealthFraction");
		namedBits(info, "TargetObjectInclude", a.include);
		namedBits(info, "TargetObjectExclude", a.exclude);
		ra3Bits(info, "TargetObjectInclude", a.includeRA3);    // (rules 4, KO-1)
		ra3Bits(info, "TargetObjectExclude", a.excludeRA3);
		if (info.has("UseOnlyWhenPowerAdvantageIsAbove"))
			a.powerAdvantageAbove = info.real("UseOnlyWhenPowerAdvantageIsAbove");
		a.notWhileRetreating = info.boolean("NeverUseWhileRetreating");
		// (R8.8) the player's powers
		a.maxTargetSpeed = info.real("MaxTargetSpeed", 99999.0f);
		a.requireKill = info.boolean("RequireKillTargets", TRUE);
		a.minKillValue = info.real("MinKillValue");
		a.minTargetsHit = info.integer("MinTargetsHit", 1);
		a.minEnemiesNearby = info.integer("MinEnemiesNearby", 1);
		a.searchRadius = info.real("SearchRadius", 150.0f);
		// CustomSageEngine (rules 4, E132 12-01, the computer's powers package; r44_result_B 2-(c)..(g)) the use objects' fields
		a.invLookAhead = info.real("InvulnerabilityDamageLookAheadTime", 1.0f);
		a.invLookBehind = info.real("InvulnerabilityDamageLookBehindTime", 1.0f);
		a.invOut = info.real("InvulnerabilityDamageFractionWhenOutOfRangeOfTarget", 0.3f);
		a.invIn = info.real("InvulnerabilityDamageFractionWhenInRangeOfTarget", 0.6f);
		a.invAngle = info.real("InvulnerabilityAvoidUseIfAngleToNextPathNodeIsMoreThan", 6.2831853f);
		{
			const std::vector<uint32_t> st = info.flagWords("UseInMicroManagerState");
			a.useInStates = st.empty() ? 0u : static_cast<UnsignedInt>(st[0]);
		}
		a.useNearTactical = info.boolean("UseNearTacticalTarget");
		a.useWhenOutOfAmmo = info.boolean("UseWhenOutOfAmmo");
		a.notWhilePullingBack = info.boolean("NeverUseWhilePullingBack");
		a.counterGarrison = info.has("UseToCounterGarrison") && info.boolean("UseToCounterGarrison");
		a.hasMaxUpdatables = info.has("MaxUpdatables");
		a.updateObject = thingOf(info.id("UpdateObject"));    // (rules 4, E149 12-05, spec E) the magnetic satellite's beam
		a.maxUpdatables = a.hasMaxUpdatables ? info.integer("MaxUpdatables") : 0;
		if (const Sage::Asset *nextCmd = info.ref("NextLogicCommand"))
		{
			a.nextLogicCommand = nextCmd->instanceName();
			const Sage::XmlView next = Sage::XmlView::of(nextCmd, layout());
			const Sage::Asset *its = next.valid() ? next.ref("SpecialPower") : nullptr;
			a.nextPower = its ? TheRA3SpecialPowerStore->findSpecialPowerTemplate(its->instanceName(), mgr->game()) : nullptr;
		}
		a.objectFilter.compile(info.child("ObjectFilter"));
		const Sage::XmlView w = info.child("SpecialPowerWeapon");
		if (w.valid())
		{
			a.weapon = weaponOf(w.ref("Weapon"));
			a.totalValue = w.integer("TotalValueGreaterThan");
			a.affectsFriendlies = w.boolean("AffectsFriendlies");
			// (rules 4, E132 12-01) IsDisablingAttack, AffectsSelf, where an AOE goes, its block, where a targetless one is centred
			a.disabling = w.boolean("IsDisablingAttack");
			a.affectsSelf = w.boolean("AffectsSelf");
			a.toggleShortRangeForcesTarget = w.boolean("ToggleShortRangeTargetForcesTarget");
			const char *pref = w.enumName("AoeAttackPowerLocationPreference");
			a.locPref = pref && strcmp(pref, "PREFER_CENTER_OF_ENEMIES") == 0 ? 1 : pref && strcmp(pref, "PREFER_MAXIMUM_DAMAGE") == 0 ? 2 : 0;
			a.blockTime = w.real("AoeAttackPowerBlockAreaAfterActivationTime");
			const char *em = w.enumName("AoeAttackEmanationLocation");
			a.emanation = em && strcmp(em, "EMANATE_FROM_TARGET") == 0 ? 1 : 0;
		}
		if (info.has("Location"))
		{
			const std::vector<uint32_t> words = info.flagWords("Location");
			a.location = words.empty() ? 0 : static_cast<Int>(words[0] & 3);
		}
		// a toggle: its states (the ToggleStatusSpecialAbilityUpdate of that power)
		if (a.use == PU_TOGGLE)
			for (const Sage::TokenObject &m : behaviors)
			{
				if (!m.isType("ToggleStatusSpecialAbilityUpdate") ||
				    tokenRefId(m, "SpecialPowerTemplate", "SpecialPowerTemplate") != sp->instanceId)
					continue;
				for (const Sage::TokenObject &ts : m.list("ToggleState"))
				{
					ToggleStateDef state;
					const Sage::TokenObject ai = ts.object("SkirmishAiInfo");
					if (ai.valid())
					{
						state.hint = ai.getInt("ToggleHint", TH_DEFAULT);
						const auto number = [&ai](const char *name) {
							ToggleStateDef::Optional o;
							o.given = ai.has(name);
							o.value = o.given ? ai.getNumber(name, 0.0f) : 0.0f;
							return o;
						};
						const auto bits = [&ai](const char *name) {
							const std::vector<uint32_t> words = ai.has(name) ? ai.getFlags(name, 1) : std::vector<uint32_t>();
							return words.empty() ? 0u : static_cast<UnsignedInt>(words[0]);
						};
						state.hasInfo = TRUE;
						state.powerAbove = number("UseOnlyWhenPowerAdvantageIsAbove");
						state.powerBelow = number("UseOnlyWhenPowerAdvantageIsBelow");
						state.costAbove = number("UseOnlyWhenCostAdvantageIsAbove");
						state.costBelow = number("UseOnlyWhenCostAdvantageIsBelow");
						state.notFarther = number("NeverUseWhenFurtherThanNUnitsFromTarget");
						state.notNearer = number("NeverUseWhenCloserThanNUnitsFromTarget");
						state.healthAbove = number("NeverUseWhenHealthIsBelow");
						state.maxZ = number("MaxZDifferenceFromTarget");
						state.neverInStates = bits("NeverUseInState");
						state.neverInTasks = bits("NeverUseDuringTask");
						state.notWhenClear = ai.getBool("NeverUseWhenClear");
						state.mustSee = ai.getBool("EnemyMustBeInVisionRange");
						state.lookAhead = number("SelfDefenseDamageLookAheadTime");
						state.lookBehind = number("SelfDefenseDamageLookBehindTime");
						state.damagePart = number("SelfDefenseDamageFraction");
						if (const Sage::Asset *upgrade = tokenRef(ai, "LeechWeaponUpgrade", "UpgradeTemplate"))
							state.leechUpgrade = upgradeOf(upgrade->instanceId);
						state.leechTargetPart = ai.getNumber("LeechWeaponTargetHealthFraction", 0.1f);
						state.leechBySecondary = ai.has("LeechWeaponSOLModuleId");
						state.stealthsOthers = ai.has("StealthOthersInvisibilityModuleId");
						const Sage::TokenObject sw = ai.object("StateWeapon");
						if (sw.valid())
						{
							state.weapon = weaponOf(tokenRef(sw, "Weapon", "WeaponTemplate"));
							state.totalValue = sw.getInt("TotalValueGreaterThan");
							state.hysteresis = sw.getFloat("ToggleRangeHysteresis");
							state.disabling = sw.getBool("IsDisablingAttack");
							state.affectsFriendlies = sw.getBool("AffectsFriendlies");
							state.affectsSelf = sw.getBool("AffectsSelf");
							state.atTarget = sw.getInt("AoeAttackEmanationLocation") == 1;
							state.forcesTarget = sw.getBool("ToggleShortRangeTargetForcesTarget");
						}
						state.otherAttackers = ai.getInt("NumOtherAttackersOnTarget", 1);
						state.leechOn = ai.getNumber("LeechHealthActivatePowerAdvantage", 1.7f);
						state.leechOff = ai.getNumber("LeechHealthDeactivatePowerAdvantage", 1.2f);
						state.dontUseIfInRange = ai.getBool("DontUseIfInRange");
						state.onlyWithTarget = ai.getBool("OnlyUseWhenHaveTarget");
						// (rules 4, E132 12-01, AIK-4) NeverUseWhenTargetIsAnyKindOf
						tokenKinds(ai, "NeverUseWhenTargetIsAnyKindOf", state.neverRA3, state.never);
						state.hasNever = state.never.any() || state.neverRA3.any() || state.neverRA3.unknown;
						if (ai.has("Location"))
						{
							const std::vector<uint32_t> words = ai.getFlags("Location", 1);
							state.location = words.empty() ? 0 : static_cast<Int>(words[0] & 3);
						}
					}
					a.states.push_back(state);
				}
				break;
			}
		// CustomSageEngine (rules 4, E132 12-01, the computer's powers package; r44_result_B 2-(h), E2: 48BA58) the unit's ability module of
		// this power (the SpecialAbilityUpdate family: one with a StartAbilityRange): its StartAbilityRange and SpecialWeapon
		// (not written: the XSD's default 10000000)
		for (const Sage::TokenObject &m : behaviors)
		{
			if (tokenRefId(m, "SpecialPowerTemplate", "SpecialPowerTemplate") != sp->instanceId)
				continue;
			if (m.has("SpecialWeapon") && !a.specialWeapon)
				a.specialWeapon = weaponOf(tokenRef(m, "SpecialWeapon", "WeaponTemplate"));
			if (m.has("StartAbilityRange"))
			{
				a.startRange = m.getFloat("StartAbilityRange");
				break;
			}
		}
		if (tell)
			fprintf(stderr, "[ra3abilities]   %s: %s %s, %d states\n", a.command, powerUseName(a.use), a.power->getName().str(),
			        static_cast<int>(a.states.size()));
		out.push_back(a);
	}
	return out;
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, E132 12-01, NBM-5 / NUG-7 / inf44: r44_result_C 3-(a), E1; CSE_RA3_INFORM_TARGET_OLD) see the header. The
	* incoming records (7648F0: {firer, weapon, damage, now + earliest, now + latest}; 74D850 drops those whose latest is past;
	* 74D930 drops the firer's first of that weapon when it hits; 74D8D0 sums those
	* that arrive within the window); the damage taken (768FF0: {amount, frame}, not an instant weapon's with InstantWeaponsOnly;
	* 752050 sums those within the window; dropped past TimeToTrack, 751F60). Every 300 frames the
	* objects gone or with nothing kept are forgotten. Cleared with resetData */
//-------------------------------------------------------------------------------------------------
namespace
{
struct IncomingShot
{
	ObjectID firer;
	const WeaponTemplate *weapon;
	Real damage;
	UnsignedInt earliest, latest;
};
struct TakenDamage
{
	Real amount;
	UnsignedInt frame;
};
struct Tracked
{
	std::vector<IncomingShot> incoming;
	std::vector<TakenDamage> taken;
};
std::map<ObjectID, Tracked> g_tracked;
UnsignedInt g_trackedSweep = 0;
/// CSE_DIAG_AITRACK=1 (prints only): each record
Bool trackDiag()
{
	static const Bool on = getenv("CSE_DIAG_AITRACK") != nullptr;
	return on;
}

/// (751F60) TimeToTrack in whole frames
UnsignedInt trackFrames(Real seconds)
{
	return seconds > 0.0f ? static_cast<UnsignedInt>(static_cast<Int>(seconds * LOGICFRAMES_PER_SECOND)) : 0u;
}

void pruneTracked(Tracked &t, const DamageTracking &d, UnsignedInt now)
{
	t.incoming.erase(std::remove_if(t.incoming.begin(), t.incoming.end(), [now](const IncomingShot &s) { return s.latest < now; }),
					 t.incoming.end());
	const UnsignedInt keep = trackFrames(d.timeToTrack);
	t.taken.erase(std::remove_if(t.taken.begin(), t.taken.end(), [now, keep](const TakenDamage &x) { return x.frame + keep < now; }),
				  t.taken.end());
}

void sweepTracked(UnsignedInt now)
{
	if (now < g_trackedSweep)
		return;
	g_trackedSweep = now + 300;
	for (auto it = g_tracked.begin(); it != g_tracked.end();)
	{
		const Object *o = TheGameLogic->findObjectByID(it->first);
		if (o != nullptr)
			pruneTracked(it->second, damageTrackingOf(o->getTemplate()), now);
		it = o == nullptr || (it->second.incoming.empty() && it->second.taken.empty()) ? g_tracked.erase(it) : std::next(it);
	}
}
} // namespace

Bool informTargetNew()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_INFORM_TARGET_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

Bool trackAnyDamage()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_TRACK_DAMAGE_OLD");
	return informTargetNew() && !Sage::tiberiumGame() && !(v != nullptr && v[0] == '1');
}

Bool campaignSkirmishAINew()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_CAMPAIGN_SKIRMISH_AI_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

Bool mapAIOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_TUTORIAL_AI_OLD");
	return campaignSkirmishAINew() && (RA3Tutorial::state().lesson == 0 || !(v != nullptr && v[0] == '1'));
}

Bool coopPartnerOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_COOP_PARTNER_OLD");
	return Sage::isRedAlert3Family() && campaignSkirmishAINew() && !(v != nullptr && v[0] == '1');
}

Bool skirmishTeamOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_AI_TEAM_OLD");
	return Sage::isRedAlert3Family() && campaignSkirmishAINew() && !(v != nullptr && v[0] == '1');
}

const DamageTracking &damageTrackingOf(const ThingTemplate *t)
{
	static const DamageTracking none;
	if (!t)
		return none;
	Sage::ScopedGame sg(SageAssetManager::gameForEngineName(t->getName().str()));
	SageAssetManager *mgr = SageAssetManager::active();
	if (!mgr)
		return none;
	Compiled &c = compiled();
	auto it = c.tracking.find(t);
	if (it != c.tracking.end())
		return it->second;
	DamageTracking &d = c.tracking[t];
	const Sage::Asset *go = newest(mgr->find("GameObject", Sage::dataObjectName(t->getName().str()).c_str()));
	if (!go || !go->data)
		return d;
	for (const Sage::TokenObject &m : Sage::TokenObject::root(*go).list("Behaviors"))
	{
		if (m.isType("TrackIncomingWeaponFireBehavior"))
			d.incoming = TRUE;
		else if (m.isType("TrackDamage"))
		{
			d.taken = TRUE;
			d.timeToTrack = m.getFloat("TimeToTrack");
			d.instantOnly = m.getBool("InstantWeaponsOnly");
		}
	}
	if (getenv("RA3_AI_ABILITIES") != nullptr && (d.incoming || d.taken))
		fprintf(stderr, "[ra3abilities] %s: tracks incoming %d, damage %d (%.2f s, instant only %d)\n", t->getName().str(),
				(int)d.incoming, (int)d.taken, d.timeToTrack, (int)d.instantOnly);
	return d;
}

static void readBaseChoice(const Sage::TokenObject &o, SkAIInfo::BaseChoice &out)
{
	if (!o.valid())
		return;
	out.given = TRUE;
	auto flags = [&o](const char *field) { return o.has(field) ? o.getFlags(field, 1)[0] : 0u; };
	out.required = flags("RequiredBaseTypes");
	out.excluded = flags("ExcludedBaseTypes");
	out.preferred = flags("PreferredBaseTypes");
	out.preferredNot = flags("PreferredNotBaseTypes");
	out.order = o.getInt("SortOrder", 1);
}

const SkAIInfo &skaiOf(const ThingTemplate *t)
{
	static const SkAIInfo none;
	if (!t)
		return none;
	Sage::ScopedGame sg(SageAssetManager::gameForEngineName(t->getName().str()));
	SageAssetManager *mgr = SageAssetManager::active();
	if (!mgr)
		return none;
	Compiled &c = compiled();
	auto it = c.skai.find(t);
	if (it != c.skai.end())
		return it->second;
	SkAIInfo &s = c.skai[t];
	const Sage::Asset *go = newest(mgr->find("GameObject", Sage::dataObjectName(t->getName().str()).c_str()));
	if (!go || !go->data)
		return s;
	const Sage::TokenObject info = Sage::TokenObject::root(*go).object("SkirmishAIInformation");
	if (!info.valid())
		return s;
	s.present = TRUE;
	s.outOfRangePenalty = info.getFloat("OutOfRangePenalty", 1.3f);
	s.hasOverrideDps = info.has("ConquerMetricsOverrideDPS");
	s.overrideDps = s.hasOverrideDps ? info.getFloat("ConquerMetricsOverrideDPS") : 0.0f;
	s.dodgeSafetyDistance = info.getFloat("DodgeSafetyDistance", 300.0f);
	s.combatUnit = info.getBool("UnitBuilderStandardCombatUnit");
	s.containedProvideWeapon = info.getBool("ContainedMembersProvideWeapon");
	s.canFireUpCliffs = info.getBool("CanFireUpCliffs");
	s.targetDuringCrush = info.getBool("TargetDuringCrush");
	s.doesSecondaryDamage = info.getBool("DoesSecondaryDamage");
	s.crushSpeedBonus = info.getFloat("CrushSpeedBonus", 0.0f);
	s.hasInnerDistance = info.has("OverrideInnerDistanceToTarget");
	s.innerDistance = s.hasInnerDistance ? info.getFloat("OverrideInnerDistanceToTarget") : 0.0f;
	s.hasOuterDistance = info.has("OverrideOuterDistanceToTarget");
	s.outerDistance = s.hasOuterDistance ? info.getFloat("OverrideOuterDistanceToTarget") : 0.0f;
	s.blockIfCannotRebuild = info.getBool("BlockIfUnpackTargetBuildingCannotBeRebuilt", true);
	s.location = info.getInt("BaseBuildingLocation");
	s.rotation = info.getFloat("AdditionalRotation");
	s.maxNudges = info.getInt("BaseBuildingMaxNudges", 3);
	s.nodeType = info.getInt("NearResourceNodeType", 1);
	readBaseChoice(info.object("ConstructionBaseSelectionCriteria"), s.construction);
	readBaseChoice(info.object("ResourceNodeBaseClosenessTestSelectionCriteria"), s.closeness);
	tokenStatuses(info, "DodgingRequiredObjectStatus", s.dodgingReqStatus, s.dodgingReqEngineStatus);
	s.dodgeWithUnits.compileToken(info.object("DodgeWithUnits"));
	if (getenv("RA3_AI_ABILITIES") != nullptr)
	{
		for (const SkAIInfo::BaseChoice *b : {&s.construction, &s.closeness})
			if (b->given)
				fprintf(stderr, "[ra3abilities] %s: %s: required %X, excluded %X, preferred %X, preferred not %X, order %d\n", t->getName().str(),
						b == &s.construction ? "ConstructionBaseSelectionCriteria" : "ResourceNodeBaseClosenessTestSelectionCriteria",
						b->required, b->excluded, b->preferred, b->preferredNot, b->order);
		fprintf(stderr, "[ra3abilities] %s: SkirmishAIInformation, OutOfRangePenalty %.2f, ConquerMetricsOverrideDPS %d %.2f\n",
				t->getName().str(), s.outOfRangePenalty, (int)s.hasOverrideDps, s.overrideDps);
	}
	return s;
}

void informTarget(const Object *target, ObjectID firer, const WeaponTemplate *weapon, Real damage, UnsignedInt earliest,
				  UnsignedInt latest)
{
	if (target == nullptr || !damageTrackingOf(target->getTemplate()).incoming)
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	sweepTracked(now);
	Tracked &t = g_tracked[target->getID()];
	pruneTracked(t, damageTrackingOf(target->getTemplate()), now);
	t.incoming.push_back({firer, weapon, damage, earliest, latest});
	if (trackDiag())
		fprintf(stderr, "[aitrack] f%u %u %s: incoming from %u, %.1f, frames %u..%u\n", now, (unsigned)target->getID(),
				target->getTemplate()->getName().str(), (unsigned)firer, damage, earliest, latest);
}

void noteDamage(const Object *victim, ObjectID source, const WeaponTemplate *weapon, Real amount, Bool instant, Bool byWeapon, const WeaponTemplate *fired)
{
	if (victim == nullptr)
		return;
	const DamageTracking &d = damageTrackingOf(victim->getTemplate());
	if (!d.incoming && !d.taken)
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	if (trackDiag())
		fprintf(stderr, "[aitrack] f%u %u %s: took %.1f from %u (instant %d)\n", now, (unsigned)victim->getID(),
				victim->getTemplate()->getName().str(), amount, (unsigned)source, (int)instant);
	sweepTracked(now);
	Tracked &t = g_tracked[victim->getID()];
	pruneTracked(t, d, now);
	const char *weaponlessOld = CSE_LOGIC_ENV("CSE_RA3_TRACK_WEAPONLESS_OLD");
	const Bool takesOff = byWeapon || !Sage::isRedAlert3Family() || (weaponlessOld != nullptr && weaponlessOld[0] == '1');
	for (size_t k = 0; takesOff && k < t.incoming.size(); ++k)
		if (t.incoming[k].firer == source && (weapon == nullptr || t.incoming[k].weapon == weapon || (fired != nullptr && t.incoming[k].weapon == fired)))	// (74D930)
		{
			t.incoming.erase(t.incoming.begin() + k);
			break;
		}
	if (d.taken && amount > 0.0f && (instant || !d.instantOnly))
		t.taken.push_back({amount, now});
}

Real incomingDamage(const Object *o, UnsignedInt frames)
{
	auto it = o != nullptr ? g_tracked.find(o->getID()) : g_tracked.end();
	if (it == g_tracked.end())
		return 0.0f;
	const UnsignedInt now = TheGameLogic->getFrame();
	pruneTracked(it->second, damageTrackingOf(o->getTemplate()), now);
	Real sum = 0.0f;
	for (const IncomingShot &s : it->second.incoming)
		if (s.earliest <= now + frames)
			sum += s.damage;
	return sum;
}

Real takenDamage(const Object *o, UnsignedInt frames)
{
	auto it = o != nullptr ? g_tracked.find(o->getID()) : g_tracked.end();
	if (it == g_tracked.end())
		return 0.0f;
	const UnsignedInt now = TheGameLogic->getFrame();
	pruneTracked(it->second, damageTrackingOf(o->getTemplate()), now);
	Real sum = 0.0f;
	for (const TakenDamage &x : it->second.taken)
		if (x.frame + frames >= now)
			sum += x.amount;
	return sum;
}

namespace
{
UnsignedInt g_generation = 0;
}

UnsignedInt dataGeneration()
{
	return g_generation;
}

void resetData()
{
	++g_generation;
	for (Compiled &c : compiledAll())
	{
		c.armies.clear();
		c.things.clear();
		c.upgrades.clear();
		c.states.clear();
		c.targets.clear();
		c.micros.clear();
		c.abilities.clear();
		c.tracking.clear();    // (E132 12-01)
		c.skai.clear();    // (E152 12-05)
		c.personalities.clear();
	}
	g_tracked.clear();
	g_trackedSweep = 0;
}

} // namespace RA3AI
