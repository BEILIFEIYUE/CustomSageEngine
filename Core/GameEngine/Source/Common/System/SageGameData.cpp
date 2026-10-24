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

// SageGameData.cpp -- Red Alert 3's global game data as engine INI blocks. See SageGameData.h.

#include "Common/SageGameData.h"
#include "Common/SageLayout.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <functional>
#include <map>
#include <set>

namespace Sage
{

namespace
{

std::string str(const Asset &a, uint32_t off)
{
	if (off + 8 > a.size)
		return std::string();
	const uint32_t len = a.u32(off);
	const char *p = static_cast<const char *>(a.pointer(off + 4));
	if (!p || a.u32(off + 4) + len > a.size)
		return std::string();
	return std::string(p, len);
}

/// Color3 / Color4 values are stored as bytes B, G, R(, A)
std::string rgb(const Asset &a, uint32_t off)
{
	char buf[48];
	snprintf(buf, sizeof(buf), "R:%u G:%u B:%u", a.data[off + 2], a.data[off + 1], a.data[off + 0]);
	return buf;
}

// PlayerTemplate (runtime layout from the SDK schema): +4 Type (PlayerTemplateType: NONPLAYABLE,
// PLAYABLE, OBSERVER, RANDOM, COMMENTATOR, NULL), +8 DisplayNameToken, +48 Side (FactionType:
// RANDOM = -1, Allies, Soviet, Japan, Neutral), +52 StartingBuilding (GameObject name hash),
// +116 PreferredColor, +144 StartingMoney[] ({account, amount}).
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
	if (!a.data || slot + 4 > a.size)
		return 0;
	const uint32_t v = a.u32(slot);
	if (v >= 1 && v <= a.refCount && a.refs && a.refs[v - 1].typeId == hash(type))
		return a.refs[v - 1].instanceId;
	return v;
}

/// the offsets of the items of a list ({count, offset} at off), itemSize bytes each
std::vector<uint32_t> listItems(const Asset &a, uint32_t off, uint32_t itemSize)
{
	std::vector<uint32_t> out;
	if (!a.data || off + 8 > a.size)
		return out;
	const uint32_t n = a.u32(off), at = a.u32(off + 4);
	for (uint32_t i = 0; i < n && at && (uint64_t)at + itemSize * (i + 1) <= a.size; ++i)
		out.push_back(at + itemSize * i);
	return out;
}

} // namespace

void writeGameDataIni(AssetDatabase &db, const AssetFinder &find, GameDataIni &out)
{
	// --- factions: the engine knows a few by name (FactionCivilian, FactionObserver)
	struct Faction
	{
		const char *ra3;
		const char *engine;
		const char *side;
	};
	static const Faction factions[] = {
		{"Allies", "FactionAllies", "Allies"},
		{"Soviet", "FactionSoviet", "Soviet"},
		{"Japan", "FactionJapan", "Japan"},
		{"Civilian", "FactionCivilian", "Civilian"},
		{"Observer", "FactionObserver", "Observer"},
	};
	unsigned startMoney = 0;

	// --- (R6.7) the secret protocols: PlayerTech (tools/sage/layout.py PlayerTech: +4 TechPointsRequired, +8 TechDependency
	// list of PlayerTechRefs; Uprising's at +12, after GrantFX: Common/SageLayout.h) as the engine's sciences, named RA3_<PlayerTech>, each after the ones it needs (all of them):
	// a protocol costs its points (0: not bought, the factions' own and the ones the ranks give)
	std::map<uint32_t, const Asset *> techs;
	{
		std::vector<const Asset *> sorted;
		for (const Asset *listed : db.all(hash("PlayerTech")))
		{
			const Asset *a = db.find(listed->typeId, listed->instanceId);
			if (a && a->data && a->size >= Layout::PlayerTech::TechDependency() + 8)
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
			std::string needs;
			for (uint32_t off : listItems(t, Layout::PlayerTech::TechDependency(), 4))
			{
				const std::map<uint32_t, const Asset *>::const_iterator it = techs.find(refId(t, off, "PlayerTech"));
				if (it == techs.end())
				{
					out.notes.push_back(std::string("PlayerTech:") + t.instanceName() + " needs a protocol that is not loaded");
					continue;
				}
				write(*it->second);
				needs += std::string(" RA3_") + it->second->instanceName();
			}
			char buf[64];
			snprintf(buf, sizeof(buf), "  SciencePurchasePointCost = %u\n", t.u32(Layout::PlayerTech::TechPointsRequired()));
			std::string block = std::string("Science RA3_") + t.instanceName() + "\n";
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
		return it == techs.end() ? std::string() : std::string("RA3_") + it->second->instanceName();
	};
	const Asset *firstPlayable = nullptr;

	for (const Faction &f : factions)
	{
		const Asset *pt = db.find("PlayerTemplate", f.ra3);
		if (!pt || pt->size < 152)
		{
			out.notes.push_back(std::string("PlayerTemplate:") + f.ra3 + " not found");
			continue;
		}
		const uint32_t type = pt->u32(4);
		std::string s = std::string("PlayerTemplate ") + f.engine + "\n";
		s += std::string("  Side = ") + f.side + "\n";
		s += std::string("  PlayableSide = ") + (type == PT_PLAYABLE || type == PT_OBSERVER ? "Yes" : "No") + "\n";
		if (type == PT_OBSERVER)
			s += "  IsObserver = Yes\n";
		const std::string name = str(*pt, 8);
		if (!name.empty())
			s += "  DisplayName = " + name + "\n";
		s += "  PreferredColor = " + rgb(*pt, 116) + "\n";
		// (its StartingMoney: the multiplayer default below; R7.7: not the faction's own, so that a skirmish's starting
		// money, the game's, is what the players get, as in Red Alert 3)
		const uint32_t count = pt->u32(144), at = pt->u32(148);
		if (count && at + 8 <= pt->size && type == PT_PLAYABLE && !startMoney)
			startMoney = pt->u32(at + 4);
		if (const uint32_t building = pt->u32(52))
		{
			const Asset *go = find ? find("GameObject", building) : nullptr;
			if (go)
			{
				s += std::string("  StartingBuilding = ") + go->instanceName() + "\n";
				out.startingBuildings.push_back(go->instanceName());
			}
			else
				out.notes.push_back(std::string(f.engine) + ": its starting building is not loaded");
		}
		// (R6.7) the secret protocols (tools/sage/layout.py PlayerTemplate): +60 SpellBookMP (GameObjectWeakRef: the object
		// that holds the player's powers), +96 DefaultTech (the faction's own protocol), +100 PlayerTechUpgradeBinding
		// (Binding list at +4 of {TechDependency, UpgradeToGrant}: the upgrades that come with a protocol), +104
		// TechRankPointsPerSecond, +108 InitialTechPoints (the protocol points at the start), +112 RedAlertTemplate (a
		// pointer to its hash: the threat)
		if (pt->size >= 188)
		{
			if (type == PT_PLAYABLE && !firstPlayable)
				firstPlayable = pt;
			const std::string own = techName(refId(*pt, 96, "PlayerTech"));
			if (!own.empty())
				s += "  IntrinsicSciences = " + own + "\n";
			char buf[96];
			if (pt->u32(108))
			{
				snprintf(buf, sizeof(buf), "  IntrinsicSciencePurchasePoints = %u\n", pt->u32(108));
				s += buf;
			}
			if (pt->u32(104))
			{
				snprintf(buf, sizeof(buf), "  RA3TechPointsPerSecond = %u\n", pt->u32(104));
				s += buf;
			}
			if (const uint32_t book = pt->u32(60))
			{
				if (const Asset *go = find ? find("GameObject", book) : nullptr)
				{
					s += std::string("  RA3SpellBook = ") + go->instanceName() + "\n";
					if (std::find(out.spellBooks.begin(), out.spellBooks.end(), go->instanceName()) == out.spellBooks.end())
						out.spellBooks.push_back(go->instanceName());
				}
				else
					out.notes.push_back(std::string(f.engine) + ": its spell book is not loaded");
			}
			if (const Asset *bind = db.find(hash("PlayerTechUpgradeBinding"), refId(*pt, 100, "PlayerTechUpgradeBinding")))
				for (uint32_t b : listItems(*bind, 4, 8))
				{
					const std::string tech = techName(refId(*bind, b, "PlayerTech"));
					const Asset *up = find ? find("UpgradeTemplate", refId(*bind, b + 4, "UpgradeTemplate")) : nullptr;
					if (tech.empty() || !up)
						out.notes.push_back(std::string(f.engine) + ": a protocol's upgrade is not loaded");
					else
						s += "  RA3TechUpgrade = " + tech + " RA3_" + up->instanceName() + "\n";
				}
			// RedAlertTemplate (tools/sage/layout.py RedAlertTemplate): +4 OrangeAreaThreatThreshold, +8 RedAreaThreatThreshold,
			// +12 MaxAllowedThreat, +16 KillThreatMultiplier, +20 DeathThreatMultiplier, +24..+32 the decays a second
			// (yellow, orange, red), +60..+68 the tech point multipliers
			if (const void *p = pt->pointer(112))
			{
				uint32_t h;
				memcpy(&h, p, 4);
				const Asset *ra = db.find(hash("RedAlertTemplate"), h);
				// (the game's offsets, Common/SageLayout.h: Uprising's from YellowAreaEffect on are 4 bytes later)
				namespace RA = Layout::RedAlertTemplate;
				if (ra && ra->data && ra->size >= RA::RedAlertTechPointMultiplier() + 4)
				{
					auto fl = [ra](uint32_t off) { float v; memcpy(&v, ra->data + off, 4); return v; };
					char t[256];
					snprintf(t, sizeof(t), "  RA3Threat = %u %u %u %g %g %u %u %u %g %g %g\n", ra->u32(RA::OrangeAreaThreatThreshold()),
					         ra->u32(RA::RedAreaThreatThreshold()), ra->u32(RA::MaxAllowedThreat()), fl(RA::KillThreatMultiplier()),
					         fl(RA::DeathThreatMultiplier()), ra->u32(RA::YellowAreaThreatDecayPerSecond()),
					         ra->u32(RA::OrangeAreaThreatDecayPerSecond()), ra->u32(RA::RedAreaThreatDecayPerSecond()),
					         fl(RA::YellowAlertTechPointMultiplier()), fl(RA::OrangeAlertTechPointMultiplier()),
					         fl(RA::RedAlertTechPointMultiplier()));
					s += t;
					// (R6.9 (4)) the attribute modifiers its objects have at each threat level (+72 yellow, +76 orange, +80 red:
					// the experience x1, x1.5, x2), "-" for none
					auto modifier = [&](uint32_t off) -> std::string
					{
						const uint32_t at = ra->size >= off + 4 ? ra->u32(off) : 0;
						const uint32_t id = at && at + 4 <= ra->size ? refId(*ra, at, "AttributeModifier") : 0;
						const Asset *am = id && find ? find("AttributeModifier", id) : nullptr;
						return am ? am->instanceName() : "-";
					};
					s += "  RA3ThreatEffects = " + modifier(RA::YellowAreaEffect()) + " " + modifier(RA::OrangeAreaEffect()) + " " +
					     modifier(RA::RedAreaEffect()) + "\n";
					// (R6.9 (4)) the red alert: +36 the structures' damage a second, +40 after +44 (Time, seconds), +48..+56 the
					// announcements (owner, allies, enemies: EvaEvent ids), +84 its attribute modifier, +89 no building,
					// +90 everything of the player seen by all
					auto eva = [&](uint32_t off) -> std::string
					{
						const uint32_t id = refId(*ra, off, "EvaEvent");
						const Asset *ev = id && find ? find("EvaEvent", id) : nullptr;
						return ev ? ev->instanceName() : "-";
					};
					if (ra->size >= RA::RedAlertShowAllUnitsAndStructures() + 2)
					{
						snprintf(t, sizeof(t), "  RA3RedAlert = %u %u %g %d %d ", ra->u32(RA::RedAlertBuildingDamagePerSecond()),
						         ra->u32(RA::RedAlertUpdatedBuildingDamagePerSecond()), fl(RA::RedAlertBuildingDamageIncreaseTime()),
						         (int)ra->data[RA::RedAlertDisableStructureBuilding()], (int)ra->data[RA::RedAlertShowAllUnitsAndStructures()]);
						s += t + modifier(RA::RedAlertEffect()) + " " + eva(RA::EvaEventToPlayOnRedAlertInitiateOwner()) + " " +
						     eva(RA::EvaEventToPlayOnRedAlertInitiateAlly()) + " " + eva(RA::EvaEventToPlayOnRedAlertInitiateEnemy()) + "\n";
					}
				}
				else
					out.notes.push_back(std::string(f.engine) + ": its RedAlertTemplate is not loaded");
			}
			// (R6.7 (6)) TechProductionBonuses (+176, a list of TechProductionBonusInfo, 28 bytes: +0 RequiredTech, then the
			// build cost, build time and harvester bonuses, each for the player and for its allies, as fractions)
			for (uint32_t b : listItems(*pt, 176, 28))
			{
				const std::string tech = techName(refId(*pt, b, "PlayerTech"));
				if (tech.empty())
					continue;
				auto fl = [pt](uint32_t off) { float v = 0; if (off + 4 <= pt->size) memcpy(&v, pt->data + off, 4); return v; };
				char t[256];
				snprintf(t, sizeof(t), "  RA3TechBonus = %s %g %g %g %g %g %g\n", tech.c_str(), fl(b + 4), fl(b + 8), fl(b + 12),
				         fl(b + 16), fl(b + 20), fl(b + 24));
				s += t;
			}
		}
		s += "End\n\n";
		out.playerTemplates += s;
	}

	// --- (R6.7) the ranks: the first playable faction's TechRank (+168, PlayerTechRankRefs; tools/sage/layout.py
	// PlayerTechRank: +4 ExperiencePointsToNextRank, +8 TechPointsGranted, +12 TechGranted list): the rank points they
	// need (added up), the protocol points and protocols they give
	if (firstPlayable)
	{
		uint32_t needed = 0;
		int rank = 0;
		for (uint32_t off : listItems(*firstPlayable, 168, 4))
		{
			const Asset *r = db.find(hash("PlayerTechRank"), refId(*firstPlayable, off, "PlayerTechRank"));
			if (!r || !r->data || r->size < 20)
			{
				out.notes.push_back("a TechRank is not loaded");
				break;
			}
			std::string granted;
			for (uint32_t g : listItems(*r, 12, 4))
			{
				const std::string n = techName(refId(*r, g, "PlayerTech"));
				if (!n.empty())
					granted += " " + n;
			}
			char buf[160];
			snprintf(buf, sizeof(buf), "Rank %d\n  SkillPointsNeeded = %u\n", ++rank, needed);
			std::string block = buf;
			if (!granted.empty())
				block += "  SciencesGranted =" + granted + "\n";
			snprintf(buf, sizeof(buf), "  SciencePurchasePointsGranted = %u\nEnd\n\n", r->u32(8));
			block += buf;
			out.ranks += block;
			needed += r->u32(4);
		}
	}

	// --- colours: MultiplayerColor: +4 RGBColor, +8 RGBColorT, +12 RGBNightColor, +16 TooltipName
	for (const Asset *c : db.all(hash("MultiplayerColor")))
	{
		if (c->size < 24)
			continue;
		std::string s = std::string("MultiplayerColor ") + c->instanceName() + "\n";
		s += "  RGBColor = " + rgb(*c, 4) + "\n";
		s += "  RGBNightColor = " + rgb(*c, 12) + "\n";
		const std::string tip = str(*c, 16);
		if (!tip.empty())
			s += "  TooltipName = " + tip + "\n";
		s += "End\n\n";
		out.multiplayer += s;
	}

	// --- MultiplayerSettings: +24 StartCountdownTimer, +28 MaxBeaconsPerPlayer, +40 UseShroud,
	// +41 ShowRandomPlayerTemplate, +42 ShowRandomStartPos, +43 ShowRandomColor
	if (const Asset *m = db.find("MultiplayerSettings", "MultiplayerSettings"))
		if (m->size >= 44)
		{
			char buf[256];
			snprintf(buf, sizeof(buf),
			         "MultiplayerSettings\n  StartCountdownTimer = %u\n  MaxBeaconsPerPlayer = %u\n  UseShroud = %s\n"
			         "  ShowRandomPlayerTemplate = %s\n  ShowRandomStartPos = %s\n  ShowRandomColor = %s\nEnd\n\n",
			         m->u32(24), m->u32(28), m->data[40] ? "Yes" : "No", m->data[41] ? "Yes" : "No",
			         m->data[42] ? "Yes" : "No", m->data[43] ? "Yes" : "No");
			out.multiplayer += buf;
		}

	// --- CameraSettings: +4 DefaultMinHeight, +8 DefaultMaxHeight, +12 DefaultPitchAngle, +16 DefaultYawAngle,
	// +28 ScrollAmountCutoff, +36 CameraAdjustSpeed, +40..+60 the shake intensities (subtle, normal, strong,
	// severe, cine extreme, cine insane), +64 MaxShakeIntensity, +68 MaxShakeRange
	if (const Asset *c = db.find("CameraSettings", "Settings_Camera"))
		if (c->size >= 72)
		{
			auto f = [c](uint32_t off) { float v; memcpy(&v, c->data + off, 4); return v; };
			GameDataIni::Camera &cam = out.camera;
			cam.valid = true;
			cam.minHeight = f(4);
			cam.maxHeight = f(8);
			// (R10.2) Red Alert 3's DefaultPitchAngle (52.5) is the view's angle from straight down: the engine's pitch is
			// from the ground (52.5 as the engine's looked nearly straight down; 37.5 gives Red Alert 3's own pictures)
			cam.pitch = 90.0f - f(12);
			cam.yaw = f(16);
			cam.scrollAmountCutoff = f(28);
			cam.adjustSpeed = f(36);
			for (int i = 0; i < 6; ++i)
				cam.shake[i] = f(40 + 4 * i);
			cam.maxShakeIntensity = f(64);
			cam.maxShakeRange = f(68);
		}

	// --- UnitAISettings (tools/sage/layout.py UnitAISettings): +28 MinLowEnergyProductionSpeed,
	// +32 MaxLowEnergyProductionSpeed, +36 LowEnergyPenaltyModifier, +44 SellPercentage (a fraction)
	if (const Asset *u = db.find("UnitAISettings", "Settings_UnitAI"))
		if (u->size >= 48)
		{
			auto f = [u](uint32_t off) { float v; memcpy(&v, u->data + off, 4); return v; };
			GameDataIni::UnitAI &ai = out.unitAI;
			ai.valid = true;
			ai.minLowEnergyProductionSpeed = f(28);
			ai.maxLowEnergyProductionSpeed = f(32);
			ai.lowEnergyPenaltyModifier = f(36);
			ai.sellPercentage = f(44);
		}

	// --- AIData (tools/sage/layout.py AIData): the fields the engine's AIData has too. Times are milliseconds (the
	// engine's durations), GuardChaseUnitFrames too (15000: as Red Alert 3's own scan rates, 500 and 1000)
	if (const Asset *a = db.find("AIData", "AIData"))
		if (a->size >= 212)
		{
			auto f = [a](uint32_t off) { float v; memcpy(&v, a->data + off, 4); return v; };
			auto yes = [a](uint32_t off) { return a->data[off] ? "Yes" : "No"; };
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
			         "End\n\n",
			         f(4), f(8), a->u32(12), a->u32(16), f(20), f(24), f(28), f(32), f(36),
			         a->u32(40), a->u32(44), a->u32(48),
			         f(52), f(56), f(60), f(64), f(68), (int)a->u32(76), f(80), f(84), f(132), f(136),
			         yes(204), yes(205), yes(206), yes(207), yes(208));
			out.aiData = buf;
		}

	// --- (R10.1) the mouse (Mouse, AssetTypeMouse.xsd: +4 DragTolerance, +8 DragThreshold): without a "Mouse" block the
	// engine's drag tolerances are 0 and no real click is a click (every press that lasts a millisecond or moves a pixel is
	// a drag: no orders). How far a click may move is Red Alert 3's; how long it may last is the engine's own (250 ms, as Zero
	// Hour: Red Alert 3's DragThreshold, 100 ms, would turn ordinary clicks into drags), the camera's tolerance too
	{
		int tolerance = 0;
		for (const Asset *listed : db.all(hash("Mouse")))
			if (const Asset *a = db.find(listed->typeId, listed->instanceId))
				if (a->data && a->size >= 8)
				{
					tolerance = (int)a->u32(4);
					break;
				}
		const bool own = tolerance > 0 && tolerance <= 200;
		char buf[192];
		snprintf(buf, sizeof(buf), "Mouse\n  DragTolerance = %d\n  DragTolerance3D = 25\n  DragToleranceMS = 250\nEnd\n\n",
		         own ? tolerance : 25);
		out.mouse += buf;
		snprintf(buf, sizeof(buf), "mouse: a click moves at most %d pixels%s", own ? tolerance : 25,
		         own ? " (Red Alert 3's)" : " (no Mouse asset: the engine's own)");
		out.notes.push_back(buf);
	}

	// --- (R10.1) the cursors (MouseCursor, AssetTypeMouseCursor.xsd: +4 File, +12 NumDirections) for the engine's: which
	// Red Alert 3 cursor each of the engine's is. The engine's that Red Alert 3 has none for take its Normal one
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
		};
		auto file = [&db](const char *ra3, unsigned &directions) {
			directions = 1;
			const Asset *a = db.find("MouseCursor", ra3);
			if (!a || !a->data || a->size < 16)
				return std::string();
			directions = std::max(1u, std::min(8u, a->u32(12)));
			return str(*a, 4);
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
		char note[96];
		snprintf(note, sizeof(note), "cursors: %u of the engine's %u from Red Alert 3's own%s", own,
		         (unsigned)(sizeof(cursors) / sizeof(cursors[0])), normal.empty() ? " (no Normal cursor)" : "");
		out.notes.push_back(note);
	}

	// --- the starting money of the factions is the default choice
	if (startMoney)
	{
		char buf[96];
		snprintf(buf, sizeof(buf), "MultiplayerStartingMoneyChoice\n  Value = %u\n  Default = Yes\nEnd\n\n", startMoney);
		out.multiplayer += buf;
	}
}

} // namespace Sage
