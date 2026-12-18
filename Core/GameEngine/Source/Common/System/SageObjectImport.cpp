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

// SageObjectImport.cpp -- see SageObjectImport.h.

#include "Common/SageObjectImport.h"
#include "Common/LogicSwitch.h"
#include "Common/SageEnums.h"
#include "Common/SageTokenized.h"

#include <algorithm>
#include <map>
#include <memory>
#include <set>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cstdlib>

namespace Sage
{

namespace
{

const float kPi = 3.14159265358979f;

std::string num(float v)
{
	char b[32];
	if (fabsf(v - roundf(v)) < 1e-4f)
		snprintf(b, sizeof(b), "%d", (int)roundf(v));
	else
	{
		snprintf(b, sizeof(b), "%.4f", v);
		char *e = b + strlen(b) - 1;
		while (*e == '0')
			*e-- = 0;
		if (*e == '.')
			*e = 0;
	}
	return b;
}

/// (rules 4, M0) a value as the data holds it: enough digits to read back the same float
std::string rawNum(float v)
{
	char b[32];
	snprintf(b, sizeof(b), "%.9g", v);
	return b;
}


/// (P2) GGC_RA3_BALLISTIC_OLD=1: Red Alert 3's flights as before (FlingObjects straight at half their speed, without
/// physics); GameLogic/LogicPhysics.h's ballisticOld
static bool ballisticOldImport()
{
	const bool old = GGC_LOGIC_ENV("GGC_RA3_BALLISTIC_OLD") != nullptr && GGC_LOGIC_ENV("GGC_RA3_BALLISTIC_OLD")[0] == '1';
	return old;
}

std::string hex(uint32_t h)
{
	char b[16];
	snprintf(b, sizeof(b), "#%08X", h);
	return b;
}

bool flagSet(const std::vector<uint32_t> &words, int bit)
{
	return bit >= 0 && (size_t)(bit / 32) < words.size() && (words[bit / 32] >> (bit % 32) & 1) != 0;
}

/// what a weapon can target: its RequiredAntiMask (Command & Conquer 3 and Kane's Wrath name it AntiMask)
std::vector<uint32_t> antiMask(const TokenObject &weapon)
{
	const bool own = weapon.has("RequiredAntiMask") || !weapon.has("AntiMask");
	return weapon.getFlags(own ? "RequiredAntiMask" : "AntiMask", WeaponAntiWords);
}

/// a weapon's engine fields for what it can target (RequiredAntiMask) and must not (ForbiddenAntiMask): the air classes
/// as the engine has them, and Red Alert 3's classes of what is not in the air instead of the engine's AntiGround
/// (Weapon.h, WEAPON_ANTI_RA3_SURFACE)
int enumValue(const EnumName *table, const char *name);

std::string antiLines(const TokenObject &t)
{
	static const struct { const char *ra3, *engine; } ANTI[] = {
		{"ANTI_GROUND", "AntiLand"}, {"ANTI_WATER", "AntiWater"}, {"ANTI_SUBMERGED", "AntiSubmerged"},
		{"ANTI_STRUCTURE", "AntiStructure"}, {"ANTI_PROJECTILE", "AntiProjectile"}, {"ANTI_SMALL_MISSILE", "AntiSmallMissile"},
		{"ANTI_AIRBORNE_VEHICLE", "AntiAirborneVehicle"}, {"ANTI_AIRBORNE_INFANTRY", "AntiAirborneInfantry"},
		{"ANTI_BALLISTIC_MISSILE", "AntiBallisticMissile"}, {"ANTI_MINE", "AntiMine"}, {"ANTI_PARACHUTE", "AntiParachute"},
		{"ANTI_LIFTED_GROUND_UNIT", "AntiLiftedGroundUnit"}, {"ANTI_INFANTRY", "AntiInfantry"}, {"ANTI_VEHICLE", "AntiVehicle"},
	};
	std::string s;
	const std::vector<uint32_t> anti = antiMask(t);
	s += "  AntiGround = No\n";
	for (const auto &a : ANTI)
		if (flagSet(anti, enumValue(WeaponAntiNames, a.ra3)))
			s += std::string("  ") + a.engine + " = Yes\n";
	// (R11.2 (3)) what it must not target (ForbiddenAntiMask: the dolphin's sonar and the Naginata's torpedoes
	// at what is on land), Red Alert 3 and Uprising
	if (Sage::isRedAlert3Family() && t.has("ForbiddenAntiMask"))
	{
		const std::vector<uint32_t> forbidden = t.getFlags("ForbiddenAntiMask", WeaponAntiWords);
		for (const auto &a : ANTI)
			if (flagSet(forbidden, enumValue(WeaponAntiNames, a.ra3)))
				s += std::string("  Forbidden") + a.engine + " = Yes\n";
	}
	return s;
}

/// a value of one of the current game's enumerations in Red Alert 3's numbering (the tables written out here are
/// in it), by its name; -1 when Red Alert 3 has no such value (Uprising's sound slots soundRotateStart...)
int ra3Value(const EnumName *current, const EnumName *ra3, int value)
{
	const char *name = enumName(current, value);
	if (!name)
		return -1;
	for (; ra3->name; ++ra3)
		if (strcmp(ra3->name, name) == 0)
			return ra3->value;
	return -1;
}

/// the names of the bits set (bit flags), space separated
std::string flagNames(const std::vector<uint32_t> &words, const EnumName *table)
{
	std::string s;
	for (const EnumName *e = table; e->name; ++e)
		if (flagSet(words, e->value))
			s += std::string(s.empty() ? "" : " ") + e->name;
	return s;
}

bool allZero(const std::vector<uint32_t> &words)
{
	for (uint32_t w : words)
		if (w)
			return false;
	return true;
}

int enumValue(const EnumName *table, const char *name)
{
	for (; table->name; ++table)
		if (strcmp(table->name, name) == 0)
			return table->value;
	return -1;
}

/// module type names, so the list of skipped modules is readable
const char *const MODULE_NAMES[] = {
	"TruckDraw", "TankDraw", "ScriptedModelDraw", "W3DModelDraw", "W3DScriptedModelDraw", "LaserDraw",
	"W3DLaserDraw", "W3DStreamDraw", "StreamDraw", "W3DTruckDraw", "W3DTankDraw", "W3DDefaultDraw", "W3DHordeModelDraw", "InfantryDraw",
	"ObjectSMCHelper", "ObjectDefectionHelper", "AttributeModifierPoolUpdate", "SquishCollide", "DynamicsUpdate",
	"FireWeaponWhenDead", "AutoHealBehavior", "StancesBehavior", "LevelUpUpgrade", "SecondaryDamageTracker",
	"RunOffMapBehavior", "WeaponSetUpdate", "LaserState", "Physics", "PhysicsBehavior", "CreateObjectDie",
	"DestroyDie", "FXListBehavior", "SpecialPower", "ToggleStatusSpecialAbilityUpdate", "AttributeModifierUpgrade",
	"StatusBitsUpgrade", "AIUpdate", "ActiveBody", "ShieldBody", "ModelConditionAudioLoopClientBehavior",
	"ModelConditionSoundSelectorClientBehavior", "SlowDeathBehavior", "ExperienceLevelCreate", "HordeContain",
	"TransportContain", "HordeTransportContain", "GarrisonContain", "AnimationSoundClientBehavior", "BezierProjectileBehavior",
	"InfantryDeathBehavior", "VeterancyGainCreate", "ProjectileUpdate", "PropBody", "LifetimeUpdate", "FireWeaponUpdate",
	"WeaponScatterEffectUpdate", "LaserScatterUpdate", "DestroyObjectsUpdate", "ScriptedModelDraw", "AutoHealBehavior",
	"ProductionUpdate", "AttributeModifierAuraUpdate", "ContestableGarrisonContain", "BuildingBehavior", "InvisibilityBehavior",
	"BuildingDestruction", "StructureUnpackUpdate", "AutoDepositUpdate", "EngineerContain", "RepairUpdate", "LUAEventListBehavior",
	"FireWeaponWhenDeadBehavior", "CrushDie", "SuppressionUpdate", "FindCoverBehavior", "FreefallUpdate", "EmotionTrackerUpdate",
	"PassiveAreaEffectBehavior", "CaptureSpecialAbilityUpdate", "InfiltratorContain", "SlaughterHordeContain", "JetAIUpdate",
	"TransportAIUpdate", "SecondaryObjectListenerModule", "SubObjectsUpgrade", "TunnelContain",
	"StructureSellUpdate", "QueueProductionExitUpdate", "WeaponFireSpecialAbilityUpdate", "ReplaceSelfSpecialAbility",
	"ProjectileReplaceSelfSpecialAbility", "UnitUnpackUpdate", "SweepingLaserState",
	"DamageSphereUpdate", "BeamSpecialAbilityUpdate", "SpawnedSlaveUpdate", "StreamState",
	"AttachUpdate", "ProductionUpdateInfo", "SpawnBehavior", "TrackDamage", "TrackIncomingWeaponFireBehavior",
	"SlavedUpdate", "WallBuilderBehavior", "OreMiner", "MonitorSpecialPowerTimerUpdate", "SubStructureStorageBehavior",
	"AttackAssistResponseBehavior", "AssignSlavesTargetObjectSpecialPower", "OCLSpecialPower", "CommandSetUpgrade",
	"QueueDock", "SpecialAbilityUpdate", "ActivateModuleSpecialPower", "EjectPassengersSpecialAbilityUpdate",
	"TechUpgradeReceiver", "StructurePlacementBehavior", "ParkingPlaceBehavior", "LiftObjectUpdate",
	"AssistedPlacementBehavior", "SpecialDisguiseUpdate", "StealthDetectorUpdate", "MovementSpecialPower",
	"ParabolicCurveUpdate", "ReturnToProducerSpecialPower", "TechUpgrade", "OCLMonitorUpdate", "AimWeaponBehavior",
	"SpiderHoleUpdate", "PowerUpgrade", "LoseHealthUpdate", "PrematureDischargeSpecialPower", "HitReactionBehavior",
	"RecallUnitsSpecialPower", "SubStructureBehavior", "MonitorConditionUpdate", "NotifyWhenAttackingBehavior",
	"ModelConditionEvaEventSelectorClientBehavior", "TimedOpacityUpdate", "ActivateSpecialPowerOnCreate",
	"StoreCurrentStateUpdate", "SlaveWatcherBehavior", "InvisibilityBroadcastUpdate", "FireWeaponCollide",
	"StoreObjectsSpecialPower", "DominateEnemySpecialPower", "OreNode", "AssistedPlacementInfoBehavior",
	"CircularDamageUpdate", "MagneticEffectUpdate", "AssembleStructureSpecialAbilityUpdate", "ShieldSphereUpdate",
	"ObjectCreationUpgrade", "SwitchLocomotorUpdate", "ReconstituteStateSpecialAbility",
	"TeleportStoredObjectsSpecialPower", "RadarBehavior", "CaptureAndGiveUpgradeBehavior", "ChargeWeaponUpdate", "AudioLoopUpgrade",
	"LinearDamageUpdate", "TeleportStoredObjectsUpdate", "DieOnProducerDeathUpdate", "GrapplingHookUpdate",
	"StrafeAreaUpdate", "PlayerPowerManager", "PlayerUpgradeSpecialPower", "GiveProductionBonusSpecialPower",
	"EvaAnnounceSpecialPowerReadyClientUpdate", "BombardAreaUpdate", "SqueezeFlingUpdate", "SuckUpObjectsUpdate",
	"LineSegmentDamageUpdate", "MoneyGainAttachUpdate", "HeightDieUpdate", "EncloseBehavior", "SelectiveVisibilityBehavior",
	"BridgeBuilder", "ManagerBody", "ManagedActiveBody", "ManagedImmortalBody",
	"AnimalAIUpdate", "SetLocomotorSpeedUpdate",
	"RandomSoundSelectorClientBehavior", "UpgradeSoundSelectorClientBehavior", "EvaAnnounceClientCreate",
	"AddObjectsToLiftUpdateSpecialPower", "AddObjectsToLureUpdateSpecialPower", "FlingStoredObjectsSpecialPower",
	"LureObjectsUpdate", "YurikoShieldSphereUpdate", "ReactionFXOnDamage", "ArmorUpgrade",
	"GateOpenAndCloseBehavior", "DamageDynamicsCollide", "AudioDynamicsCollide", "EnableDynamicsCollide", "ToppleUpdate",
	"CrateCollide", "HealCrateCollide", "MoneyCrateCollide", "VeterancyCrateCollide", "UnitCrateCollide",
	"SalvageCrateCollide", "AttributeCrateCollide", "RandomCrateCollide", "SpawnCrateUpdate",
	"DistributeEnergyToAlliesBehavior", "EnergyDisablingBehavior", "UnitVisionBehavior",
};

/// a module container: a list of modules, or a single one
std::vector<TokenObject> modules(const TokenObject &t, const char *field)
{
	std::vector<TokenObject> l = t.list(field);
	if (l.empty())
	{
		const TokenObject o = t.object(field);
		if (o.valid() && o.type())
			l.push_back(o);
	}
	return l;
}

/// the statuses an object has from the start: the default (first) state of each of its toggle abilities
/// (ToggleStatusSpecialAbilityUpdate: e.g. the Hammer tank's GENERIC_TOGGLE_STATE, under which its cannon
/// fires; the other state switches to the leech beam)
std::vector<uint32_t> initialStatus(const TokenObject &t)
{
	std::vector<uint32_t> out(ObjectStatusWords, 0);
	for (const TokenObject &m : t.list("Behaviors"))
	{
		if (!m.isType("ToggleStatusSpecialAbilityUpdate"))
			continue;
		const std::vector<TokenObject> states = m.list("ToggleState");
		if (states.empty())
			continue;
		const std::vector<uint32_t> st = states[0].getFlags("ObjectStatus", ObjectStatusWords);
		for (size_t i = 0; i < out.size() && i < st.size(); ++i)
			out[i] |= st[i];
	}
	return out;
}

/// whether a weapon set entry is available with these statuses: all it needs (ObjectStatus), none it forbids
/// (ForbiddenObjectStatus)
bool statusAllows(const TokenObject &w, const std::vector<uint32_t> &status)
{
	const std::vector<uint32_t> need = w.getFlags("ObjectStatus", ObjectStatusWords);
	const std::vector<uint32_t> forbid = w.getFlags("ForbiddenObjectStatus", ObjectStatusWords);
	for (size_t i = 0; i < status.size(); ++i)
	{
		if (i < need.size() && (need[i] & ~status[i]) != 0)
			return false;
		if (i < forbid.size() && (forbid[i] & status[i]) != 0)
			return false;
	}
	return true;
}

std::string moduleName(uint32_t typeHash)
{
	for (const char *n : MODULE_NAMES)
		for (const char *suffix : {"", "ModuleData", "Type", "Data"})
			if (hash((std::string(n) + suffix).c_str()) == typeHash)
				return n;
	return hex(typeHash);
}

/// the weapon slots line of the draw modules (RA3ModelDraw WeaponSlots), filled in once the weapon set is known
const char *const WEAPON_SLOTS_LINE = "@WEAPONSLOTS@\n";

void fillWeaponSlots(std::string &s, const std::string &line)
{
	const std::string key = WEAPON_SLOTS_LINE;
	for (size_t at = s.find(key); at != std::string::npos; at = s.find(key, at + line.size()))
		s.replace(at, key.size(), line);
}

/// what the engine uses for a damage type it has not got (Uprising's NEUTRON, the Future Tank X-1's neutron weapon:
/// STORM_SHIELD, an unused RA3 damage slot so DAMAGE_NUM_TYPES stays 64 for Generals replays while armors use Default
/// instead of RADIATION's 0% on structures; GGC_RAU_COMPAT_OLD=1 keeps RADIATION); nullptr when it has it
const char *engineDamageStandIn(const char *name)
{
	if (name && strcmp(name, "NEUTRON") == 0)
	{
		const char *old = GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD");
		return (old && old[0] == '1') ? "RADIATION" : "STORM_SHIELD";
	}
	return nullptr;
}

/// maps a SAGE DisabledType name to the engine's DisabledMaskType token (FROZEN is stored in DISABLED_SUBDUED: Object.h)
const char *engineDisabledName(const char *dis)
{
	if (!dis)
		return nullptr;
	if (strcmp(dis, "USER_PARALYZED") == 0)
		return "PARALYZED";
	if (strcmp(dis, "INFILTRATED") == 0)
		return "HACKED";
	if (strcmp(dis, "FROZEN") == 0)
		return "SUBDUED";
	if (strcmp(dis, "TEMPORARILY_BUSY") == 0)
		return nullptr;
	return dis;
}

/// RA3 damage types are engine damage types (Damage.h): the same name (engineDamageStandIn for the others)
const char *damageType(int ra3)
{
	const char *n = enumName(DamageTypeNames, ra3);
	if (const char *standIn = engineDamageStandIn(n))
		return standIn;
	return n && strcmp(n, "ALL") != 0 ? n : "EXPLOSION";
}

/// a space separated list of damage type names (flagNames) with the stand-ins of those the engine has not got, each once
std::string engineDamageNames(const std::string &names)
{
	std::string out;
	size_t p = 0;
	while (p < names.size())
	{
		size_t e = names.find(' ', p);
		if (e == std::string::npos)
			e = names.size();
		std::string n = names.substr(p, e - p);
		p = e + 1;
		if (n.empty())
			continue;
		if (const char *standIn = engineDamageStandIn(n.c_str()))
			n = standIn;
		if ((" " + out + " ").find(" " + n + " ") == std::string::npos)
			out += (out.empty() ? "" : " ") + n;
	}
	return out;
}

/// Red Alert 3's deaths the engine has by the same name (Damage.h: R5.11 added Red Alert 3's own, but MAULED and
/// SLAUGHTERED, which nothing uses)
const char *engineDeath(const char *ra3)
{
	static const char *const SAME[] = {"NORMAL", "CRUSHED", "BURNED", "EXPLODED", "POISONED", "TOPPLED", "FLOODED",
	                                   "SUICIDED", "LASERED", "DETONATED", "SPLATTED", "POISONED_BETA", "ELECTROCUTED",
	                                   "STABBED", "IRRADIATED", "BITTEN", "CATALYST", "SHATTERED", "FADED",
	                                   "INTERNAL_DESTRUCTION", "KNOCKBACK", "SUPERNATURAL", "PRODUCTION_CANCELLED"};
	if (ra3)
		for (const char *s : SAME)
			if (strcmp(s, ra3) == 0)
				return s;
	return nullptr;
}

const char *deathType(int ra3)
{
	const char *n = engineDeath(enumName(DeathTypeNames, ra3));
	return n ? n : "NORMAL";
}

/// OpenCNC (E194 12-07, the playtest package: PT7-4, a test aid; reads only) GGC_RA3_DIEMUX_LOG=1: each DieMuxData's DeathTypes /
/// DeathTypesForbidden as the data holds them (bit n = Red Alert 3's DeathType n, bit 0 NONE), and whether bits 1..32 are all set
/// (what dieMuxDeaths takes for ALL): does the data's ALL hold NONE (E2)
static void ra3DieMuxLog(const char *field, const std::vector<uint32_t> &w)
{
	static const bool on = getenv("GGC_RA3_DIEMUX_LOG") != nullptr && getenv("GGC_RA3_DIEMUX_LOG")[0] == '1';
	if (!on)
		return;
	const uint32_t w0 = w.size() > 0 ? w[0] : 0u, w1 = w.size() > 1 ? w[1] : 0u;
	fprintf(stderr, "[diemux] %s %08x %08x bit0 %u bits1to32 %s\n", field, (unsigned)w0, (unsigned)w1, (unsigned)(w0 & 1u),
		((w0 | 1u) == 0xffffffffu && (w1 & 1u)) ? "all" : "not all");
}

/// (R5.10) a DieMuxData's deaths as the engine's DeathTypes line: the ones the engine has; none set: all. Empty: none
/// the engine has (the module would never go off).
std::string dieMuxDeaths(const TokenObject &mux)
{
	static const unsigned DEATH_WORDS = 2;   // DeathBitFlags: bit n = DeathType n (NONE .. EXTRA_7), ALL is not a bit
	auto names = [&](const char *field, unsigned &count, unsigned &all)
	{
		std::vector<std::string> out;
		count = all = 0;
		if (!mux.valid() || !mux.has(field))
			return out;
		const std::vector<uint32_t> w = mux.getFlags(field, DEATH_WORDS);
		ra3DieMuxLog(field, w);	// (E194 12-07, PT7-4: GGC_RA3_DIEMUX_LOG=1, a test aid)
		for (int v = 1; v < 33; ++v)
		{
			++all;
			if (!flagSet(w, v))
				continue;
			++count;
			if (const char *e = engineDeath(enumName(DeathTypeNames, v)))
				out.push_back(e);
		}
		return out;
	};
	unsigned count, all;
	const std::vector<std::string> types = names("DeathTypes", count, all);
	unsigned fcount, fall;
	const std::vector<std::string> forbidden = names("DeathTypesForbidden", fcount, fall);
	std::string s;
	if (count == 0 || count >= all)
		s = "ALL";
	else if (types.empty())
		return s;
	else
	{
		s = "NONE";
		for (const std::string &n : types)
			s += " +" + n;
	}
	for (const std::string &n : forbidden)
		s += " -" + n;
	return s;
}

/// (R5.11) a DieMuxData as the engine's lines (DeathTypes; its statuses, Red Alert 3's names: RA3ExemptStatus,
/// RA3RequiredStatus; VeterancyLevels: not yet). Empty: it never goes off in the engine (a death it does not have).
std::string dieMux(const TokenObject &mux)
{
	const std::string deaths = dieMuxDeaths(mux);
	if (deaths.empty())
		return std::string();
	std::string s = "    DeathTypes = " + deaths + "\n";
	if (mux.valid())
	{
		const std::string exempt = flagNames(mux.getFlags("ExemptStatus", ObjectStatusWords), ObjectStatusNames);
		const std::string required = flagNames(mux.getFlags("RequiredStatus", ObjectStatusWords), ObjectStatusNames);
		if (!exempt.empty())
			s += "    RA3ExemptStatus = " + exempt + "\n";
		if (!required.empty())
			s += "    RA3RequiredStatus = " + required + "\n";
	}
	return s;
}

// (defined with the reports, below)
bool firstDamage(const Asset &w, const ImportOptions &opt, TokenObject &out, int depth);

/// (1.3.1) the GameObjects squads are made of (Command & Conquer 3, Kane's Wrath: what the HordeContain of any object
/// names in its InitialPayload), by instance id; none in the other games. Found once (the game's data do not change).
const std::set<uint32_t> &hordeMembers(const ImportOptions &opt)
{
	static const std::set<uint32_t> none;
	static std::set<uint32_t> members;
	static int foundFor = -1;
	if ((currentGame() != Game::TiberiumWars && currentGame() != Game::KanesWrath) || !opt.all)
		return none;
	if (foundFor == (int)currentGame())
		return members;
	foundFor = (int)currentGame();
	members.clear();
	for (const Asset *a : opt.all("GameObject"))
		if (a)
			for (const TokenObject &m : TokenObject::root(*a).list("Behaviors"))
				if (m.isType("HordeContain"))
					for (const TokenObject &p : m.list("InitialPayload"))
						if (const uint32_t id = p.getId("Name"))
							members.insert(id);
	return members;
}

/// (1.3.1) a squad: a HordeContain with members (Kane's Wrath's Mechapedes have none: they grow by a power, 2.2)
bool hasHordeMembers(const TokenObject &t)
{
	for (const TokenObject &m : t.list("Behaviors"))
		if (m.isType("HordeContain"))
			for (const TokenObject &p : m.list("InitialPayload"))
				if (p.getId("Name") && p.getInt("Count") > 0)
					return true;
	return false;
}

class Importer
{
public:
	Importer(const ImportOptions &o, std::set<std::string> &done, ImportResult &r) : opt(o), done(done), res(r) {}

	bool run(const Asset &go);
	/// OpenCNC (rules 4, E204 12-08, 8f-1: VET_PROJECTILE) one projectile object alone, as a weapon's ProjectileNugget makes it (importProjectile)
	bool runProjectile(const Asset &go) { return !projectile(go).empty(); }
	/// OpenCNC (rules 4, E220 12-08, 10'-e WEAPON_NONUGGET) one weapon alone (importWeapon)
	bool runWeapon(const Asset &w) { return !weapon(w, 0).empty(); }

private:
	/// (R11.1) while an object's definition is made, what is left out is its (ImportResult::skippedOwners)
	struct SkippedOwner
	{
		ImportResult &res;
		std::string previous;
		SkippedOwner(ImportResult &r, const std::string &name) : res(r)
		{
			previous = res.skippedOwners.empty() ? std::string() : res.skippedOwners.back().second;
			res.skippedOwners.push_back(std::make_pair(res.skipped.size(), name));
		}
		~SkippedOwner() { res.skippedOwners.push_back(std::make_pair(res.skipped.size(), previous)); }
	};

	const ImportOptions &opt;
	std::set<std::string> &done;
	ImportResult &res;

	const Asset *ref(const TokenObject &o, const char *field, const char *type)
	{
		if (const Asset *a = o.getRef(field))
			return a;
		const uint32_t h = o.getU32(field);
		return h && opt.find ? opt.find(type, h) : nullptr;
	}
	/// (1.1.5) an announcement a field names: Red Alert 3's, an EvaEvent reference (its name); Command & Conquer 3's and
	/// Kane's Wrath's, its name (a string: their announcements are in data\ini\eva.ini, RA3Game::importEvaEvents)
	std::string evaName(const TokenObject &o, const char *field)
	{
		if (o.isStructure())
		{
			const XmlField *f = o.view().field(field);
			if (f && f->value == XV_STRING)
				return o.getString(field);
		}
		const Asset *a = ref(o, field, "EvaEvent");
		return a ? std::string(a->instanceName()) : std::string();
	}
	/// (multi-game 1.3.10) Command & Conquer 3's ChainedButton (a SpecialAbilityUpdate's): the line naming the special power
	/// of the button it chains to (RA3SpecialAbilityUpdate ChainedPower), "" when none
	std::string chainedPower(const TokenObject &m)
	{
		// (Command & Conquer 4's few: with its rules, 3.2)
		if (!structuredGame(currentGame()))
			return std::string();
		const Asset *cmd = ref(m, "ChainedButton", "LogicCommand");
		if (!cmd || !cmd->data)
			return std::string();
		const uint32_t sp = refId(TokenObject::root(*cmd), "SpecialPower", "SpecialPowerTemplate");
		return sp ? "    ChainedPower = " + specialPower(sp) + "\n" : std::string();
	}
	/// (multi-game 1.3.17b) Command & Conquer 3's, Kane's Wrath's ActivateModuleSpecialPower: the first of the modules it
	/// switches on (its SpecialPowerModules' ModuleId: the object's module of that id) that is of that type; invalid: none
	TokenObject activatedModule(const TokenObject &t, const TokenObject &a, const char *type)
	{
		for (const TokenObject &mod : a.list("SpecialPowerModules"))
			for (const TokenObject &m : t.list("Behaviors"))
				if (m.getU32("id") != 0 && m.getU32("id") == mod.getU32("ModuleId") && m.isType(type))
					return m;
		return TokenObject();
	}
	/// (multi-game 1.3.17b) the special power of the ActivateModuleSpecialPower that switches that module on; 0: none
	uint32_t activatingPower(const TokenObject &t, const TokenObject &m)
	{
		for (const TokenObject &a : t.list("Behaviors"))
			if (a.isType("ActivateModuleSpecialPower"))
				for (const TokenObject &mod : a.list("SpecialPowerModules"))
					if (m.getU32("id") != 0 && mod.getU32("ModuleId") == m.getU32("id"))
						return refId(a, "SpecialPowerTemplate", "SpecialPowerTemplate");
		return 0;
	}
	/// (multi-game 1.3.17b) Command & Conquer 3's, Kane's Wrath's plain SpecialPower module of that power on the object (its
	/// update module does the work); invalid: none
	TokenObject plainPower(const TokenObject &t, uint32_t spId)
	{
		for (const TokenObject &m : t.list("Behaviors"))
			if (m.isType("SpecialPower") && refId(m, "SpecialPowerTemplate", "SpecialPowerTemplate") == spId)
				return m;
		return TokenObject();
	}
	/// (multi-game 1.3.17b) whether the object's power of that template is an RA3ChronoSpecialPower (Command & Conquer 3's,
	/// Kane's Wrath's StoreObjectsSpecialPowerUpdate, TeleportToCasterSpecialPower: the Mastermind's teleport)
	bool chronoPower(const TokenObject &t, uint32_t spId)
	{
		if (!structuredGame(currentGame()) || !spId)
			return false;
		for (const TokenObject &m : t.list("Behaviors"))
			if ((m.isType("StoreObjectsSpecialPower") || m.isType("TeleportToCasterSpecialPower")) &&
			    refId(m, "SpecialPowerTemplate", "SpecialPowerTemplate") == spId)
				return true;
		return false;
	}
	/// the instance id (name hash) a reference field names, strong (an index into the asset's references) or weak (the
	/// hash), loaded or not; 0 when not set
	uint32_t refId(const TokenObject &o, const char *field, const char *type)
	{
		const uint32_t off = o.offset(field);
		if (!off || !o.asset())
			return 0;
		const uint32_t v = o.u32At(off);
		const Asset &a = *o.asset();
		if (v >= 1 && v <= a.refCount && a.refs && a.refs[v - 1].typeId == hash(type))
			return a.refs[v - 1].instanceId;
		return v;
	}
	/// the instance id a list item names (at off: a strong reference, an index into the asset's references; or a weak
	/// one, the hash)
	uint32_t refIdAt(const TokenObject &o, uint32_t off, const char *type)
	{
		if (!o.asset())
			return 0;
		const Asset &a = *o.asset();
		const uint32_t v = o.u32At(off);
		return v >= 1 && v <= a.refCount && a.refs && a.refs[v - 1].typeId == hash(type) ? a.refs[v - 1].instanceId : v;
	}
	/// whether the object has that KindOf (by Red Alert 3's name: those the engine has not got too)
	bool hasKindOf(const TokenObject &t, const char *name)
	{
		const std::vector<uint32_t> kind = t.getFlags("KindOf", KindOfWords);
		for (const EnumName *e = KindOfNames; e->name; ++e)
			if (!strcmp(e->name, name))
				return flagSet(kind, e->value);
		return false;
	}
	/// (R6.7 (4)) an airstrike's bomber (it has a ParabolicCurveUpdate): it flies with RA3ParabolicCurveUpdate
	bool curved(const TokenObject &t)
	{
		for (const TokenObject &m : t.list("Behaviors"))
			if (m.isType("ParabolicCurveUpdate"))
				return true;
		return false;
	}
	/// (multi-game 1.3.16) Command & Conquer 3's and Kane's Wrath's transport helicopter AI (the Ox, the Nod transport):
	/// the engine's JetAIUpdate as a transport helicopter (as Red Alert 3's Twinblade)
	bool transportHelicopterAI(const TokenObject &a)
	{
		return structuredGame(currentGame()) && a.isType("TransportHelicopterAIUpdate");
	}
	/// (R6.7 (5)) an aircraft the engine's JetAIUpdate flies (it needs physics)
	bool jetAI(const TokenObject &t)
	{
		for (const TokenObject &a : modules(t, "AI"))
			if (a.isType("JetAIUpdate") || transportHelicopterAI(a))
				return true;
		return false;
	}
	/// (R6.7 (5)) a plane sent at a place (it has a StrafeAreaUpdate): it flies with RA3StrafeAreaUpdate
	bool strafes(const TokenObject &t)
	{
		for (const TokenObject &m : t.list("Behaviors"))
			if (m.isType("StrafeAreaUpdate"))
				return true;
		return false;
	}
	/// a name stored either as a string or as its hash
	std::string nameOrHash(const TokenObject &o, const char *field)
	{
		std::string s = o.getString(field);
		bool printable = !s.empty();
		for (char c : s)
			if ((unsigned char)c < 32 || (unsigned char)c > 126)
				printable = false;
		if (printable)
			return s;
		const uint32_t h = o.getU32(field);
		return h ? hex(h) : std::string();
	}

	std::string weapon(const Asset &w, int depth = 0);
	std::string weaponBinary(const Asset &w, int depth);
	std::string object(const Asset &go, BinaryObjectItem *binOut = nullptr);
	std::string createdObject(const Asset &go);
	/// OpenCNC (rules 4, E82 11-29, MT-9) while set: what an OCL makes is only named (its engine names added here), not defined
	/// with it: RA3Game's prepareMap defines it last, so that the others' template numbers stay (the computers' save state, in
	/// the CRC, names templates by their numbers: E48's debris)
	std::vector<std::string> *laterObjects = nullptr;
	// (R6.6) the orders a CreateObject gives what it makes (the carrier's drones): only where they can be given (a
	// weapon's OCL: its victim)
	// (R6.7) attach: what it makes attaches to the list's primary object (ATTACH_TO_SOURCE); ownedBySecondary: it is the
	// other object's (OWNED_BY_SECONDARY_OBJECT: the shooter's, when the victim is the primary object)
	struct OclOrders { bool attack = false, returnToSource = false, attach = false, ownedBySecondary = false, reflectToSource = false; };
	/// (R6.7 (3)) the objects a FlingObject nugget throws: they fly with RA3FlungUpdate (with their physics: P2's
	/// ballistic flight; GGC_RA3_BALLISTIC_OLD=1 without)
	std::set<uint32_t> flung;
	/// OpenCNC (rules 4, E213 12-08, the 12-07 order's 9-4) the objects a FALL_TO_GROUND CreateObject makes (their locomotor's z step:
	/// ra3FallStepLines), kept for the importers after this one (the rising balloon: named here, defined last by RA3Game's prepareMap
	/// with an importer of its own); and the new helpers (not inlined: Importer::object's frame)
	static std::set<uint32_t> &ra3FallersAll() { static std::set<uint32_t> s; return s; }
	std::set<uint32_t> &ra3Fallers = ra3FallersAll();
	void ra3LateFallerModule(std::string &behaviors, const TokenObject &t, uint32_t id);
	void ra3CreateFXBlock(std::string &s, const TokenObject &t);	// OpenCNC (E243 12-13, V1 CREATE_FX)
	std::map<uint32_t, std::string> ra3HeightDieKeys;	///< (E213) an object's RA3HeightDie line, for its RA3FlungUpdate
	void ra3HeightDieModule(const TokenObject &m, uint32_t id);
	bool ra3OwnCollideModule(std::string &behaviors, const TokenObject &m);
	void ra3FallStepLines(std::string &behaviors, const TokenObject &t, uint32_t id);
	std::string ocl(const Asset &a, bool &atTarget, OclOrders *orders = nullptr);
	std::string objectFilter(const TokenObject &f);
	/// OpenCNC (rules 4, E212 12-08, 9-5 STRAFE_CHOOSER) a StrafeAreaTargetChooser as RA3StrafeChooser (not inlined: Importer::object's frame)
	void ra3StrafeChooserModule(std::string &behaviors, const TokenObject &m);
	std::string assistedPlacementKeys(const TokenObject &n);
	std::string objectFilterAsset(const Asset &a);
	std::string nuggetFilter(const TokenObject &n);
	std::string powerFilter(uint32_t spId);
	std::string powerTargets(uint32_t spId);
	std::string fxList(const Asset &fx);
	std::string commandSet(const Asset &cs);
	std::set<std::string> constructionSets;   ///< (R6.4) the command sets with CONSTRUCTION_YARD_CONSTRUCT commands
	/// (R6.3) the asset a reference slot names (a strong reference: an index into the asset's references; a weak one:
	/// the name hash), loaded or not
	const Asset *refAt(const Asset &a, uint32_t slot, const char *type)
	{
		if (!a.data || slot + 4 > a.size || !opt.find)
			return nullptr;
		const uint32_t v = a.u32(slot);
		if (v >= 1 && v <= a.refCount && a.refs && a.refs[v - 1].typeId == hash(type))
			return opt.find(type, a.refs[v - 1].instanceId);
		return v ? opt.find(type, v) : nullptr;
	}
	std::string projectile(const Asset &go);
	std::string projectileBinary(const Asset &go);
	void collectModelDraws(const TokenObject &t, std::vector<BinaryDrawModuleSpec> &out);
	void collectSounds(const TokenObject &t, BinaryObjectItem &bin);
	bool collectDieMux(const TokenObject &mux, BinaryDieMuxSpec &out);
	void collectObjectHeaderAndCrush(const Asset &go, const TokenObject &t, bool vehicle, bool infantry, bool structure,
		const std::string &kinds, int &crusherLevel, int &crushableLevel, bool &wroteCrushDelay, bool &wroteCrushDir,
		ExperienceLevelData *levels, BinaryObjectItem &bin);
	void collectCommandSetAndBuildability(const TokenObject &t, BinaryObjectItem &bin);
	void collectPrereqsVisionArmor(const TokenObject &t, BinaryObjectItem &bin);
	void collectLocomotorSetsFromLines(const std::string &locoLine, BinaryObjectItem &bin);
	void collectWeaponSlotsAndSetsFromLines(const std::string &nativeSlotLines, const std::string &weaponSets,
		const std::string &slotMap, BinaryObjectItem &bin);
	void collectBodyModule(const TokenObject &t, bool spellBook, BinaryObjectItem &bin);
	void appendModulesFromBlockText(BinaryObjectItem &bin, const std::string &blockText, int moduleType);
	void collectCreateFX(const TokenObject &t, BinaryObjectItem &bin);
	void collectGeometry(const TokenObject &t, const std::string &id, BinaryObjectItem &bin);
	void collectEvaEvents(const TokenObject &t, BinaryObjectItem &bin);
	float projectileSpeed(const Asset &go, float distance = 300.0f);
	std::string kindOf(const TokenObject &t, bool *vehicle = nullptr, bool *infantry = nullptr, bool *structure = nullptr);
	std::string modelDraw(const TokenObject &t);
	std::string sounds(const TokenObject &t);
	void audioArrays(const TokenObject &t, std::string *fields, std::vector<std::pair<std::string, std::string>> &named);
	std::string conditionNames(const TokenObject &m, const char *field, bool *ok);
	std::string soundClientBehaviors(const TokenObject &t);
	std::string evaClientUpdates(const TokenObject &t);
	std::string infiltratorLines(const TokenObject &t);
	std::string abilityVoice(const TokenObject &t, uint32_t spId);
	std::string armor(const Asset &a);
	std::string locomotor(const Asset &l, float speed, float gravityMult = 1, bool squad = false);
	std::string upgrade(uint32_t id);
	std::string specialPower(uint32_t id);
	void ra3RiftTeleportModule(std::string &behaviors, const TokenObject &m, const TokenObject &update, int link,
							   std::vector<const Asset *> &riftBeacons);	// OpenCNC (rules 4, E219 12-08, 10'-d PP_RIFT_TELEPORT; below)
	void ra3SlaughterLines(std::string &behaviors, const TokenObject &t);	// OpenCNC (rules 4, E216 12-08, 9-3 SLAUGHTER; below)
	void ra3AssignSlavesPower(std::string &behaviors, const TokenObject &m);	// OpenCNC (rules 4, E215 12-08, 9-2b ASSIGN_SLAVES; below)
	void ra3SqueezeKillLines(std::string &behaviors, const TokenObject &m);	// OpenCNC (rules 4, E224 12-11, L1 SQUEEZE_KILL; below)
	std::string specialPowerPrevent(uint32_t id);
	std::string dependencyKeys(const TokenObject &dep, const std::string &name, const char *tag);
	void collectDependencyData(const TokenObject &dep, const std::string &name, const char *tag, BinaryDependencyData &out);
	void appendObjectDepConditions(std::string &pre, const TokenObject &dep);
	std::string upgradeMux(const TokenObject &m);
	std::string container(const TokenObject &m, const std::string &id, const char *engineModule, bool slots,
	                      const std::string &passengerUpgrades);
	bool damageOf(const Asset &w, float &damage, float &radius, int &dtype, int &death, int depth);
	void ra3SweepingLaserModule(std::string &behaviors, const TokenObject &m, int &sweeps);
	void ra3DamageSphereModule(std::string &behaviors, const TokenObject &m, int &sweeps);
	void ra3ProjectileReplaceModule(std::string &behaviors, const TokenObject &m, const TokenObject &t, int &weaponFireAbilities);
	void ra3BeamSpecialAbilityModule(std::string &behaviors, const TokenObject &m, const TokenObject &t, int &weaponFireAbilities);
	void ra3UnitUnpackLines(std::string &behaviors, const TokenObject &m);
	void ra3ToggleUprisingStateToken(std::string &state, const TokenObject &ts);
	void rauCrusherInfoExtraLines(std::string &s, const TokenObject &ci, bool &wroteCrushDelay, bool &wroteCrushDir);
	void rauWeaponExtraLines(std::string &s, const TokenObject &t);
	void rauLinearDamageExtraLines(std::string &behaviors, const TokenObject &m);
	void rauSpecialAbilityLocoLine(std::string &locoLine, const TokenObject &t, float gravityMult);
	void rauSpecialPowerBusyIgnoreLine(std::string &behaviors, const TokenObject &m);
	void rauMinimumUnpackLine(std::string &s, const TokenObject &m);
	void rauWeaponSetActiveLine(std::string &s, const std::vector<TokenObject> &weaponSetUpdates);
	void ra3LocoXsdLines(std::string &s, const TokenObject &t);
	std::string ra3CompareListSpec(const TokenObject &chooser, bool isTurret);
	void ra3EmitChooserLines(std::string &s, const TokenObject &aiMod, float turretScan, float turretReacquire, float turretStartup);
	void ra3EmitFirstAIModuleBlock(std::string &s, const TokenObject &t, const TokenObject &aiModule, const std::string &turret, float turretScan, float turretReacquire, float turretStartup, bool curvedOne, const std::vector<TokenObject> &weaponSetUpdates);
public:
	void ra3EmitTurretExtraChooserLines(std::string &turret, const TokenObject &ts);
private:
	void ra3EmitCategoryLines(std::string &s, const TokenObject &t);
	void ra3EmitRecallExtraLines(std::string &behaviors, const TokenObject &m);
	bool ra3EmitBehaviorP2Module(std::string &behaviors, const TokenObject &m);
	bool ra3EmitAnimalAI(std::string &s, const TokenObject &t, const std::string &turret, bool &ai);
	void ra3EmitLifetimePart5Lines(std::string &behaviors, const TokenObject &m);
	void ra3EmitFireWhenDeadPart5Lines(std::string &behaviors, const TokenObject &m);
	void ra3EmitAutoHealPart5Lines(std::string &behaviors, const TokenObject &m);
	void ra3EmitLiftObjectPart5Lines(std::string &behaviors, const TokenObject &m);
	void ra3EmitShieldSpherePart5Lines(std::string &behaviors, const TokenObject &m);
	void ra3EmitAuraPart5Lines(std::string &behaviors, const TokenObject &m);
	void ra3EmitEjectPart5Lines(std::string &behaviors, const TokenObject &m);
	bool ra3EmitBehaviorPart5Module(std::string &behaviors, const TokenObject &m, const TokenObject &t, int &part5Seq);
	void ra3EmitNativeWeaponSlots(std::string &outLines, std::string &ra3TurretLater, std::set<std::string> &turretSlotWeapons,
		std::vector<std::pair<std::string, std::string>> &hardpointAt, const std::vector<TokenObject> &weaponSetUpdates,
		int maxEngineSlots, bool slotChoice, bool recordAllTurretNotes);
};

static std::string ra3TruncatedMs(float seconds, int minFrames);

// (R5.7) an UpgradeTemplate the object's modules wait for (TriggeredBy) or a veterancy level gives, as an engine
// Upgrade: its type (PLAYER, OBJECT: the same numbers), time and cost. One the data does not have (not loaded): an
// object upgrade under its hash, so the modules naming it are still accepted. UpgradeTemplate is an "Xml" type, read
// by field name through the game's compiled layout (Common/SageXmlView.h; Red Alert 3: Type 36, BuildTime 40,
// BuildCost 44)
std::string Importer::upgrade(uint32_t id)
{
	const Asset *u = id && opt.find ? opt.find("UpgradeTemplate", id) : nullptr;
	const std::string name = opt.prefix + (u ? std::string(u->instanceName()) : "Upgrade_" + hex(id).substr(1));
	if (done.count("U:" + name))
		return name;
	done.insert("U:" + name);
	if (opt.directBinaryTemplates)
	{
		BinaryUpgradeItem item;
		item.name = name;
		item.id = id;
		item.asset = u;
		std::string reqLog, needLog;
		if (u && u->data)
		{
			const TokenObject t = TokenObject::root(*u);
			const TokenObject dep = t.object("GameDependency");
			const bool prereqOld = GGC_LOGIC_ENV("GGC_RA3_UPGRADE_PREREQ_OLD") && GGC_LOGIC_ENV("GGC_RA3_UPGRADE_PREREQ_OLD")[0] == '1';
			if (dep.valid() && !prereqOld && (currentGame() == Game::RedAlert3 || currentGame() == Game::Uprising))
			{
				for (const uint32_t off : dep.valueList("RequiredObject"))
				{
					if (const Asset *o = opt.find ? opt.find("GameObject", dep.u32At(off)) : nullptr)
					{
						const std::string on = objectName(o->instanceName());
						item.requiredObjects.push_back(on);
						reqLog += " " + on;
					}
				}
				for (const uint32_t off : dep.valueList("NeededUpgrade"))
				{
					if (dep.u32At(off) != id)
					{
						const std::string un = upgrade(dep.u32At(off));
						item.neededUpgrades.push_back(un);
						needLog += " " + un;
					}
				}
			}
			if (dep.valid() && (currentGame() == Game::RedAlert3 || currentGame() == Game::Uprising))
			{
				collectDependencyData(dep, name, "[ra3upgrade]", item.dep);
				for (const uint32_t off : dep.valueList("NeededUpgrade"))
				{
					if (dep.u32At(off) == id)
						item.depNeedsItself = true;
				}
			}
		}
		if (!reqLog.empty() || !needLog.empty())
		{
			fprintf(stderr, "[ra3upgrade] %s: requires%s, needs%s\n", name.c_str(),
				reqLog.empty() ? " nothing" : reqLog.c_str(), needLog.empty() ? " nothing" : needLog.c_str());
		}
		res.binaryUpgrades.push_back(std::move(item));
		return name;
	}
	uint32_t type = 1;
	float buildTime = 0;
	int32_t cost = 0;
	uint32_t options = 0;	// (E83 11-29, UG-6) its Options (one value), Red Alert 3 / Uprising
	// (2026-10-30) Red Alert 3, Uprising: what the player must have to research it (GameDependency: every RequiredObject,
	// every NeededUpgrade: Advanced Clearance needs a refinery, Top Secret the Advanced; UpgradeTemplate::ra3Allows)
	std::string requiredObjects, needs;
	std::string depKeys;	// (rules 4, MC-1 L1: dependencyKeys)
	if (u && u->data)
	{
		const TokenObject t = TokenObject::root(*u);
		type = t.getU32("Type", 1);
		buildTime = t.getFloat("BuildTime");
		cost = t.getInt("BuildCost");
		if (currentGame() == Game::RedAlert3 || currentGame() == Game::Uprising)
			options = t.getU32("Options", 0);
		const TokenObject dep = t.object("GameDependency");
		const bool prereqOld = GGC_LOGIC_ENV("GGC_RA3_UPGRADE_PREREQ_OLD") && GGC_LOGIC_ENV("GGC_RA3_UPGRADE_PREREQ_OLD")[0] == '1';
		if (dep.valid() && !prereqOld && (currentGame() == Game::RedAlert3 || currentGame() == Game::Uprising))
		{
			for (const uint32_t off : dep.valueList("RequiredObject"))
				if (const Asset *o = opt.find ? opt.find("GameObject", dep.u32At(off)) : nullptr)
					requiredObjects += " " + objectName(o->instanceName());
			for (const uint32_t off : dep.valueList("NeededUpgrade"))
				if (dep.u32At(off) != id)
					needs += " " + upgrade(dep.u32At(off));
		}
		// OpenCNC (rules 4, MC-1 L1: GD-3 / GD-8; R41A-8, E2: the compiled Upgrade_AlliedTech2 / 3 keep STRUCTURE_UNPACKING) its
		// GameDependency's other fields (dependencyKeys), whatever GGC_RA3_UPGRADE_PREREQ_OLD; a NeededUpgrade naming itself (left
		// out above; the original's 4D7C00 asks it as it is: never researched; the data has none): RA3DepNeedsItself
		if (dep.valid() && (currentGame() == Game::RedAlert3 || currentGame() == Game::Uprising))
		{
			depKeys = dependencyKeys(dep, name, "[ra3upgrade]");
			for (const uint32_t off : dep.valueList("NeededUpgrade"))
				if (dep.u32At(off) == id)
					depKeys += "  RA3DepNeedsItself = Yes\n";
		}
	}
	res.upgradeIni += "Upgrade " + name + "\n";
	res.upgradeIni += std::string("  Type = ") + (type == 0 ? "PLAYER" : "OBJECT") + "\n";
	res.upgradeIni += "  BuildTime = " + num(buildTime) + "\n";
	res.upgradeIni += "  BuildCost = " + std::to_string(cost) + "\n";
	// (E83 11-29, UG-6; 547140 / 4D7C00, E1 / E2: their readers test its bits) kept by the engine (UpgradeTemplate::getRA3Options;
	// no reader yet: GD-5); 0 (DO_NOT_TRANSFER, or not written) not written
	if (options != 0)
		res.upgradeIni += "  RA3UpgradeOptions = " + std::to_string(options) + "\n";
	if (!requiredObjects.empty())
		res.upgradeIni += "  RA3RequiredObjects =" + requiredObjects + "\n";
	if (!needs.empty())
		res.upgradeIni += "  RA3NeededUpgrades =" + needs + "\n";
	res.upgradeIni += depKeys;
	res.upgradeIni += "End\n\n";
	if (!requiredObjects.empty() || !needs.empty())
		fprintf(stderr, "[ra3upgrade] %s: requires%s, needs%s\n", name.c_str(), requiredObjects.empty() ? " nothing" : requiredObjects.c_str(),
		        needs.empty() ? " nothing" : needs.c_str());
	return name;
}

// (R5.9) a SpecialPowerTemplate (an ability's: its reload time) as an engine SpecialPower. An "Xml" type, read by
// field name (the game's layout: Uprising's is longer from PreventConditions on, its ObjectStatus sets being a word
// longer; Command & Conquer 3's has no PlayerTech)
std::string Importer::specialPower(uint32_t id)
{
	const Asset *sp = id && opt.find ? opt.find("SpecialPowerTemplate", id) : nullptr;
	const std::string name = opt.prefix + (sp ? std::string(sp->instanceName()) : "SpecialPower_" + hex(id).substr(1));
	if (done.count("S:" + name))
		return name;
	done.insert("S:" + name);
	if (opt.knowsSpecialPower && opt.knowsSpecialPower(name.c_str()))
		return name;
	const TokenObject t = sp && sp->data ? TokenObject::root(*sp) : TokenObject();
	if (opt.directBinaryTemplates)
	{
		BinarySpecialPowerItem item;
		item.name = name;
		item.id = id;
		item.asset = sp;
		if (t.valid() && opt.knowsScience)
		{
			auto tech = [&](uint32_t tid) -> std::string
			{
				const Asset *pt = tid && opt.find ? opt.find("PlayerTech", tid) : nullptr;
				const std::string n = pt ? opt.prefix + pt->instanceName() : std::string();
				return !n.empty() && opt.knowsScience(n.c_str()) ? n : std::string();
			};
			item.requiredScience = tech(refId(t, "RequiredPlayerTech", "PlayerTech"));
			if (!item.requiredScience.empty())
			{
				for (uint32_t off : t.valueList("ForbiddenPlayerTech"))
				{
					const std::string f = tech(refIdAt(t, off, "PlayerTech"));
					if (!f.empty())
						item.forbiddenSciences.push_back(f);
				}
				for (uint32_t ro : t.object("GameDependency").ids("RequiredObject"))
				{
					if (const Asset *go = opt.find ? opt.find("GameObject", ro) : nullptr)
						item.requiredObjects.push_back(objectName(go->instanceName()));
				}
			}
		}
		if (t.valid() && (currentGame() == Game::RedAlert3 || currentGame() == Game::Uprising))
		{
			const TokenObject dep = t.object("GameDependency");
			if (dep.valid())
			{
				collectDependencyData(dep, name, "[ra3power]", item.dep);
				for (const uint32_t off : dep.valueList("NeededUpgrade"))
					item.depNeededUpgrades.push_back(upgrade(dep.u32At(off)));
				if (item.requiredObjects.empty())
				{
					for (uint32_t ro : dep.ids("RequiredObject"))
					{
						if (const Asset *go = opt.find ? opt.find("GameObject", ro) : nullptr)
							item.depRequiredObjects.push_back(objectName(go->instanceName()));
					}
				}
				const TokenObject depFilter = dep.object("ObjectFilter");
				if (depFilter.valid())
				{
					const int rule = depFilter.has("Rule") ? depFilter.getInt("Rule", 3) : 3;
					bool included = !depFilter.valueList("IncludeThing").empty();
					for (const uint32_t w : depFilter.getFlags("Include", KindOfWords))
						included = included || w != 0;
					if (rule == 1 || rule == 2 || (rule == 3 && included))
						item.depObjectFilter = objectFilter(depFilter);
				}
			}
			const TokenObject filter = t.object("ObjectFilter");
			if (t.flagNamed("Flags", "NEEDS_OBJECT_FILTER") && filter.valid())
				item.objectFilter = objectFilter(filter);
			const TokenObject forbiddenFilter = t.object("ForbiddenObjectFilter");
			if (t.flagNamed("Flags", "NO_FORBIDDEN_OBJECTS") && forbiddenFilter.valid())
				item.forbiddenObjectFilter = objectFilter(forbiddenFilter);
			if (t.flagNamed("Flags", "NO_FORBIDDEN_MODEL_STATES"))
			{
				bool known = true;
				const std::string states = conditionNames(t, "DisallowedTargetModelStates", &known);
				if (!known)
					res.skipped.push_back("SpecialPowerTemplate/DisallowedTargetModelStates (a model condition the engine has not got)");
				size_t p = 0;
				while (p < states.size())
				{
					while (p < states.size() && states[p] == ' ')
						++p;
					size_t e = states.find(' ', p);
					if (e == std::string::npos)
						e = states.size();
					if (e > p)
						item.disallowedTargetModelStates.push_back(states.substr(p, e - p));
					p = e + 1;
				}
			}
		}
		res.binarySpecialPowers.push_back(std::move(item));
		return name;
	}
	const float reload = t.getFloat("ReloadTime");
	// (R5.9) Money: what using it gives, < 0 costs (the spy's bribe: -1000)
	const int32_t money = t.getInt("Money");
	const size_t powerFrom = res.specialPowerIni.size();	// (rules 4, MC-1 GD-9: below)
	res.specialPowerIni += "SpecialPower " + name + "\n";
	res.specialPowerIni += "  ReloadTime = " + num(roundf(reload * 1000)) + "\n";
	if (money != 0)
		res.specialPowerIni += "  RA3Money = " + std::to_string(money) + "\n";
	// (R10.15) the size of its radius cursor (the interface's: RA3UIData::powerRadiusCursor)
	const float cursorRadius = t.getFloat("RadiusCursorRadius");
	if (cursorRadius > 0)
		res.specialPowerIni += "  RadiusCursorRadius = " + num(cursorRadius) + "\n";
	if (t.getFloat("ViewObjectDuration") > 0.0f)
		res.specialPowerIni += "  ViewObjectDuration = " + num(roundf(t.getFloat("ViewObjectDuration") * 1000.0f)) + "\n";
	if (t.getFloat("ViewObjectRange") > 0.0f)
		res.specialPowerIni += "  ViewObjectRange = " + num(t.getFloat("ViewObjectRange")) + "\n";
	{
		const std::string dispName = t.getString("DisplayName");
		if (!dispName.empty())
			res.specialPowerIni += "  RA3DisplayName = " + dispName + "\n";
		const std::string desc = t.getString("Description");
		if (!desc.empty())
			res.specialPowerIni += "  RA3Description = " + desc + "\n";
	}
	if (t.getInt("NumTargets", 1) != 1)
		res.specialPowerIni += "  RA3NumTargets = " + std::to_string(t.getInt("NumTargets", 1)) + "\n";
	if (t.getInt("RestrictionType", 0) != 0)
		res.specialPowerIni += "  RA3RestrictionType = " + std::to_string(t.getInt("RestrictionType", 0)) + "\n";
	if (!t.getBool("WaypointModeTerminal", true))
		res.specialPowerIni += "  RA3WaypointModeTerminal = No\n";
	if (t.getFloat("ReachableTargetsCircleDisplayRadius") > 0.0f)
		res.specialPowerIni += "  RA3ReachableTargetsRadius = " + num(t.getFloat("ReachableTargetsCircleDisplayRadius")) + "\n";
	{
		static const struct { const char *field, *key; } VOICES[] = {
			{"NameOfVoiceNameToUseAsInitiateIntendToDoVoice", "RA3VoiceInitiate"},
			{"NameOfVoiceNameToUseAsInitiateIntendToDoAfterMoveVoice", "RA3VoiceInitiateAfterMove"},
			{"NameOfVoiceNameToUseAsInitiateIntendToDoWhileUnderAttackVoice", "RA3VoiceInitiateUnderAttack"},
			{"NameOfVoiceNameToUseAsInitiateIntendToDoAfterMoveWhileUnderAttackVoice", "RA3VoiceInitiateAfterMoveUnderAttack"},
			{"NameOfVoiceNameToUseAsEnterStateInitiateIntendToDoVoice", "RA3VoiceEnterState"},
			{"NameOfVoiceNameToUseAsEnterStateInitiateIntendToDoAfterMoveVoice", "RA3VoiceEnterStateAfterMove"},
			{"NameOfVoiceNameToUseAsEnterStateInitiateIntendToDoWhileUnderAttackVoice", "RA3VoiceEnterStateUnderAttack"},
			{"NameOfVoiceNameToUseAsEnterStateInitiateIntendToDoAfterMoveWhileUnderAttackVoice", "RA3VoiceEnterStateAfterMoveUnderAttack"}};
		for (const auto &v : VOICES)
			if (const uint32_t vh = t.getU32(v.field))
				res.specialPowerIni += std::string("  ") + v.key + " = " + std::to_string(vh) + "\n";
	}
	// (R6.7) a secret protocol's power: the protocol it needs (RequiredPlayerTech, a PlayerTechRef: the engine's science
	// RA3_<PlayerTech>, Common/SageGameData.h), not once a higher rank of it is bought (the ForbiddenPlayerTech list),
	// only with the objects the player must have (GameDependency: its RequiredObject list of GameObjectWeakRefs; the
	// faction's construction yard)
	if (t.valid() && opt.knowsScience)
	{
		auto tech = [&](uint32_t id) -> std::string
		{
			const Asset *pt = id && opt.find ? opt.find("PlayerTech", id) : nullptr;
			const std::string n = pt ? opt.prefix + pt->instanceName() : std::string();
			return !n.empty() && opt.knowsScience(n.c_str()) ? n : std::string();
		};
		const std::string required = tech(refId(t, "RequiredPlayerTech", "PlayerTech"));
		if (!required.empty())
		{
			res.specialPowerIni += "  RequiredScience = " + required + "\n";
			std::string forbidden;
			for (uint32_t off : t.valueList("ForbiddenPlayerTech"))
			{
				const std::string f = tech(refIdAt(t, off, "PlayerTech"));
				if (!f.empty())
					forbidden += " " + f;
			}
			if (!forbidden.empty())
				res.specialPowerIni += "  RA3ForbiddenSciences =" + forbidden + "\n";
			std::string objects;
			for (uint32_t id : t.object("GameDependency").ids("RequiredObject"))
				if (const Asset *go = opt.find ? opt.find("GameObject", id) : nullptr)
					objects += std::string(" ") + objectName(go->instanceName());
			if (!objects.empty())
				res.specialPowerIni += "  RA3RequiredObjects =" + objects + "\n";
		}
	}
	// OpenCNC (rules 4, MC-1 L1: GD-3 / GD-8 / GD-9; r41_result_A 2.2, E2: 70A610 -> 4E2C10) its GameDependency's other fields
	// (dependencyKeys), its NeededUpgrade (RA3DepNeededUpgrades; the data has none) and its RequiredObject when it has no
	// RequiredPlayerTech (RA3DepRequiredObjects: the original reads it either way; every one in the data has one: RA3RequiredObjects
	// above), read only under rules 4 (SpecialPowerTemplate::ra3DepAllows)
	if (t.valid() && (currentGame() == Game::RedAlert3 || currentGame() == Game::Uprising))
	{
		const TokenObject dep = t.object("GameDependency");
		if (dep.valid())
		{
			res.specialPowerIni += dependencyKeys(dep, name, "[ra3power]");
			std::string needed, objects;
			for (const uint32_t off : dep.valueList("NeededUpgrade"))
				needed += " " + upgrade(dep.u32At(off));
			if (!needed.empty())
				res.specialPowerIni += "  RA3DepNeededUpgrades =" + needed + "\n";
			if (res.specialPowerIni.find("  RA3RequiredObjects =", powerFrom) == std::string::npos)
				for (uint32_t ro : dep.ids("RequiredObject"))
					if (const Asset *go = opt.find ? opt.find("GameObject", ro) : nullptr)
						objects += std::string(" ") + objectName(go->instanceName());
			if (!objects.empty())
				res.specialPowerIni += "  RA3DepRequiredObjects =" + objects + "\n";
			const TokenObject depFilter = dep.object("ObjectFilter");
			if (depFilter.valid())
			{
				const int rule = depFilter.has("Rule") ? depFilter.getInt("Rule", 3) : 3;
				bool included = !depFilter.valueList("IncludeThing").empty();
				for (const uint32_t w : depFilter.getFlags("Include", KindOfWords))
					included = included || w != 0;
				if (rule == 1 || rule == 2 || (rule == 3 && included))
					res.specialPowerIni += "  RA3DepObjectFilter = " + objectFilter(depFilter) + "\n";
			}
		}
	}
	// (R5.12) its sounds when it is used: InitiateSound, InitiateAtLocationSound (AudioEventInfoRefs)
	if (const Asset *a = t.getRef("InitiateSound"))
		res.specialPowerIni += std::string("  InitiateSound = ") + a->instanceName() + "\n";
	if (const Asset *a = t.getRef("InitiateAtLocationSound"))
		res.specialPowerIni += std::string("  InitiateAtLocationSound = ") + a->instanceName() + "\n";
	// (R6.8 (2)) its announcements, EvaEventRefs
	static const struct { const char *field, *engine; } EVA[] = {
		{"EvaEventToPlayOnSuccess", "RA3EvaSuccess"}, {"EvaEventToPlayWhenSelectingTarget", "RA3EvaSelectingTarget"},
		{"EvaEventToPlayOnInitiateOwner", "RA3EvaInitiateOwner"}, {"EvaEventToPlayOnInitiateAlly", "RA3EvaInitiateAlly"},
		{"EvaEventToPlayOnInitiateEnemy", "RA3EvaInitiateEnemy"}};
	for (const auto &e : EVA)
	{
		const std::string ev = evaName(t, e.field);
		if (!ev.empty())
			res.specialPowerIni += std::string("  ") + e.engine + " = " + ev + "\n";
	}
	// (R7.6) the interface's timers: its countdown shown to all (Flags HAS_PUBLIC_TIMER), its picture (TimerImage, a
	// PackedTextureImage)
	if (t.flagNamed("Flags", "HAS_PUBLIC_TIMER"))
		res.specialPowerIni += "  RA3PublicTimer = Yes\n";
	// (S-A5, r35 B R35-08) usable while scrambled (Flags CAN_NOT_BE_SCRAMBLED, bit 28: SpecialPowerTemplate::ra3ScrambleBlocks)
	if (t.flagNamed("Flags", "CAN_NOT_BE_SCRAMBLED"))
		res.specialPowerIni += "  RA3CannotBeScrambled = Yes\n";
	// OpenCNC (rules 4 in use, E268 12-16, the fifth cycle's no. 4 ABILITY_REACQUIRE: R52A-27, SpecialPowerTemplateFlag 26
	// DO_NOT_REACQUIRE_TARGET, read by 7F56E0, E2; the data: the spy's and the raider transport's disguises) 96's entry writes no target
	// (SpecialPowerTemplate::ra3DoNotReacquireTarget; RA3FsmTable.cpp RA3DoSpecialPowerState)
	if (t.flagNamed("Flags", "DO_NOT_REACQUIRE_TARGET"))
		res.specialPowerIni += "  RA3DoNotReacquireTarget = Yes\n";
	if (const Asset *a = t.getRef("TimerImage"))
		res.specialPowerIni += std::string("  RA3TimerImage = ") + a->instanceName() + "\n";
	// (R11.2 (7)) its conditions (IDA round 5, 4.11; round 6, 6.18): its user's, not while one of PreventConditions is on,
	// only while one of RequiredConditions is (when it has any; the original's 0x83FA00); its target's, only with
	// TARGET_NEEDS_OBJECT_STATUS among its Flags: all of RequiredTargetObjectStatus, none of DisallowedTargetObjectStatus
	// (0x6EC6D0). ObjectStatusBitFlags, by name (Red Alert 3's statuses: RA3WeaponStatuses)
	if (t.valid() && (currentGame() == Game::RedAlert3 || currentGame() == Game::Uprising))
	{
		auto statuses = [&](const char *field, const char *engine)
		{
			if (!t.has(field))
				return;
			const std::string names = flagNames(t.getFlags(field, ObjectStatusWords), ObjectStatusNames);
			if (!names.empty())
				res.specialPowerIni += std::string("  ") + engine + " = " + names + "\n";
		};
		statuses("PreventConditions", "RA3PreventConditions");
		statuses("RequiredConditions", "RA3RequiredConditions");
		if (t.flagNamed("Flags", "TARGET_NEEDS_OBJECT_STATUS"))
		{
			statuses("RequiredTargetObjectStatus", "RA3RequiredTargetStatus");
			statuses("DisallowedTargetObjectStatus", "RA3DisallowedTargetStatus");
		}
		// (2026-10-30, test6) with NEEDS_OBJECT_FILTER among its Flags: its ObjectFilter, what it may be aimed at (the
		// Cryocopter's Shrink ray: any vehicle, its own side's too; the interface's cursor, RA3AimCursor)
		const TokenObject filter = t.object("ObjectFilter");
		if (t.flagNamed("Flags", "NEEDS_OBJECT_FILTER") && filter.valid())
			res.specialPowerIni += "  RA3ObjectFilter = " + objectFilter(filter) + "\n";
		// OpenCNC (rules 4, E114 11-30, the special-power target validity package; r43_result_A 4.0 / 4.2, SPT-1..10;
		// claude_docs/sptpkg_1130.md) what the original's per-unit check of a power command reads (7D9910 / 7D9C50 / 7D9DB0,
		// 70A610) and its recharge (839C50, 845430), as keys only rules 4 reads (SpecialPowerModule::ra3TargetValid, its recharge):
		// TargetType; the Flags bits; RadiusCursorRadius as it is (RA3RadiusLogic, the logic's; RadiusCursorRadius above stays the
		// interface's); ForbiddenObjectFilter / ForbiddenObjectRange (NO_FORBIDDEN_OBJECTS); DisallowedTargetModelStates
		// (NO_FORBIDDEN_MODEL_STATES); Max / MinCastRange (LIMIT_DISTANCE); the ReloadTime's seconds as they are; SHARED_SYNC as
		// RA3SharedSync (not Generals' SharedSyncedTimer: rules 3 reads the same import)
		res.specialPowerIni += "  RA3TargetType = " + std::to_string(t.getInt("TargetType", 4)) + "\n";
		static const struct { const char *flag, *key; } TARGET_FLAGS[] = {
			{"FOGGED_SHROUDED_CELLS_OK", "RA3FoggedCellsOK"}, {"NOT_IN_NANOSWARM", "RA3NotInNanoswarm"},
			{"CANNOT_LEAVE_ENCLOSURE", "RA3CannotLeaveEnclosure"}, {"NOT_WHILE_BENEATH_BRIDGE", "RA3NotWhileBeneathBridge"},
			{"NOT_ON_BRIDGE", "RA3NotOnBridge"}, {"NOT_BENEATH_BRIDGE", "RA3NotBeneathBridge"},
			{"IGNORE_MAP_EXTENTS", "RA3IgnoreMapExtents"}, {"WATER_OK", "RA3WaterOK"}, {"PATHABLE_ONLY", "RA3PathableOnly"},
			{"PATHABLE_ONLY_NO_LOCOMOTOR_CHECK", "RA3PathableOnlyNoLoco"},
			{"NOT_CLIFF_CELL", "RA3NotCliffCell"}, {"NOT_ON_OBSTACLES", "RA3NotOnObstacles"},
			{"NO_FORBIDDEN_MODEL_STATES", "RA3NoForbiddenModelStates"}, {"CANNOT_TARGET_SELF", "RA3CannotTargetSelf"},
			{"SHARED_SYNC", "RA3SharedSync"}, {"RESPECT_RECHARGE_TIME_DISCOUNT", "RA3RespectRechargeDiscount"},
			{"FIND_REACHABLE_TARGETS", "RA3FindReachableTargets"}, {"IGNORE_SELF_IN_NEEDED_OBJECT_FILTER", "RA3IgnoreSelfInFilter"},
			{"DISABLE_FOR_MULTIPLE_SELECTION", "RA3DisableForMultipleSelection"}, {"TREAT_BRIDGES_AS_LOCATIONS", "RA3TreatBridgesAsLocations"},
			{"IS_PLAYER_POWER", "RA3IsPlayerPower"}, {"KILL_SPECIAL_OBJECTS", "RA3KillSpecialObjects"},
			{"CHECK_SPECIALPOWERSTORE_CANUSE", "RA3CheckSpecialPowerStoreCanUse"}, {"USE_CHAINED_COMMAND_MONEY", "RA3UseChainedCommandMoney"}};
		for (const auto &f : TARGET_FLAGS)
			if (t.flagNamed("Flags", f.flag))
				res.specialPowerIni += std::string("  ") + f.key + " = Yes\n";
		char value[96];
		if (cursorRadius != 0)
		{
			snprintf(value, sizeof(value), "%.9g", (double)cursorRadius);
			res.specialPowerIni += std::string("  RA3RadiusLogic = ") + value + "\n";
		}
		snprintf(value, sizeof(value), "%.9g", (double)reload);
		res.specialPowerIni += std::string("  RA3ReloadSeconds = ") + value + "\n";
		const TokenObject forbiddenFilter = t.object("ForbiddenObjectFilter");
		if (t.flagNamed("Flags", "NO_FORBIDDEN_OBJECTS") && forbiddenFilter.valid())
		{
			snprintf(value, sizeof(value), "%.9g", (double)t.getFloat("ForbiddenObjectRange"));
			res.specialPowerIni += "  RA3ForbiddenObjectFilter = " + objectFilter(forbiddenFilter) + "\n";
			res.specialPowerIni += std::string("  RA3ForbiddenObjectRange = ") + value + "\n";
		}
		if (t.flagNamed("Flags", "NO_FORBIDDEN_MODEL_STATES"))
		{
			bool known = true;
			const std::string states = conditionNames(t, "DisallowedTargetModelStates", &known);
			if (!known)
				res.skipped.push_back("SpecialPowerTemplate/DisallowedTargetModelStates (a model condition the engine has not got)");
			if (!states.empty())
				res.specialPowerIni += "  RA3DisallowedTargetModelStates =" + states + "\n";
		}
		if (t.flagNamed("Flags", "LIMIT_DISTANCE"))
		{
			snprintf(value, sizeof(value), "%.9g %.9g", (double)t.getFloat("MaxCastRange", 1000000.0f), (double)t.getFloat("MinCastRange"));
			res.specialPowerIni += std::string("  RA3CastRange = ") + value + "\n";
		}
	}
	res.specialPowerIni += "End\n\n";
	return name;
}

/// OpenCNC (rules 4, E219 12-08, 10'-d PP_RIFT_TELEPORT: OCP2-11 / CHR-R1 plan A, the coordinator 12-08) whether a Chronal Rift's teleport
/// (TeleportStoredObjectsSpecialPower with a GetObjectsCurrentlyAtStorePosition update and a DelayTime: the human's button) is imported as
/// its own module (Importer::ra3RiftTeleportModule): Red Alert 3, Uprising, GGC_RA3_PP_RIFT_TELEPORT_OLD not 1 (=1: skipped, as the HEAD:
/// its store does it all). Not inlined (Importer::object's frame)
#if defined(_MSC_VER)
__declspec(noinline)
#endif
bool ra3RiftTeleportImport()
{
	return (currentGame() == Game::RedAlert3 || currentGame() == Game::Uprising) &&
		!(GGC_LOGIC_ENV("GGC_RA3_PP_RIFT_TELEPORT_OLD") && GGC_LOGIC_ENV("GGC_RA3_PP_RIFT_TELEPORT_OLD")[0] == '1');
}

/// OpenCNC (rules 4, E260 12-14, the fourth cycle's no. 10 RIFT_SHADER: R51-87 = R51C-87; 7CAA70 takes its TeleportStoredObjectsUpdate's
/// data +0x28 Shader (r45, E1) and 7CABC7-7CABE1 draws what it takes with it, E2; the XSD's ShaderOverrideRef, the rift's
/// ShaderOverride_ObjectsChronoRift, PlayerSpellBook.xml, E2) "    RA3RiftShader = <its name>\n" on the module that carries the teleport
/// out; "" without one (the swap's, the Chronosphere's) or not Red Alert 3 / Uprising. Read only under rules 4 (RA3Chrono.cpp,
/// GGC_RA3_RIFT_SHADER_OLD). Not inlined (Importer::object's frame)
#if defined(_MSC_VER)
__declspec(noinline)
#endif
std::string ra3RiftShaderLine(const TokenObject &update)
{
	if (!update.valid() || (currentGame() != Game::RedAlert3 && currentGame() != Game::Uprising))
		return std::string();
	const Asset *s = update.has("Shader") ? update.getRef("Shader") : nullptr;
	return s ? std::string("    RA3RiftShader = ") + s->instanceName() + "\n" : std::string();
}

/// OpenCNC (rules 4, E219 12-08, 10'-d PP_RIFT_TELEPORT; r47_result_A 4-3, oclpkg2_1205 section 7 plan A; 76BD10 / 7B62A0, E1) the rift's teleport
/// as an RA3ChronoSpecialPower: Mode TELEPORT, its LinkID (StoreObjectsLinkID), its template, its ranks' leech (as the store's are written),
/// its filter; its TeleportStoredObjectsUpdate's times, GetObjectsCurrentlyAtStorePosition, Telefrag, InstaKill / CollidesWith filters (as
/// the store's are written for the HEAD's way); its OCL (the beacon) by name, defined after the modules (riftBeacons); RA3RiftTeleport (the
/// engine keeps it inert but in a Red Alert 3 game of rules 4 with the switch not 1). Tagged apart (ModuleTag_RA3RiftTeleport<link>: the
/// others' tags stay). Appended to behaviors. Not inlined (Importer::object's frame)
#if defined(_MSC_VER)
__declspec(noinline)
#endif
void Importer::ra3RiftTeleportModule(std::string &behaviors, const TokenObject &m, const TokenObject &update, int link,
									 std::vector<const Asset *> &riftBeacons)
{
	const uint32_t spId = refId(m, "SpecialPowerTemplate", "SpecialPowerTemplate");
	if (!spId || !update.valid())
		return;
	std::string e = "  Behavior = RA3ChronoSpecialPower ModuleTag_RA3RiftTeleport" + std::to_string(link) + "\n";
	e += "    SpecialPowerTemplate = " + specialPower(spId) + "\n";
	e += "    Mode = TELEPORT\n";
	e += "    LinkID = " + std::to_string(link) + "\n";
	// its ranks' leech (PPW-1: the object's leechKeys, by name)
	const uint32_t ptId = refId(m, "LeechRechargePercentPlayerTechTrigger", "PlayerTech");
	const uint32_t spFrom = refId(m, "LeechRechargePercentFromSpecialPower", "SpecialPowerTemplate");
	const Asset *pt = ptId && opt.find ? opt.find("PlayerTech", ptId) : nullptr;
	const Asset *from = spFrom && opt.find ? opt.find("SpecialPowerTemplate", spFrom) : nullptr;
	if (pt && from)
	{
		const std::string science = opt.prefix + pt->instanceName();
		if (opt.knowsScience && opt.knowsScience(science.c_str()))
			e += "    RA3LeechTrigger = " + science + "\n    RA3LeechFrom = " + opt.prefix + from->instanceName() + "\n";
	}
	const uint32_t filterId = refId(m, "CanAffectObjectFilter", "ObjectFilterAsset");
	if (const Asset *fa = filterId && opt.find ? opt.find("ObjectFilterAsset", filterId) : ref(m, "CanAffectObjectFilter", "ObjectFilterAsset"))
	{
		const std::string f = objectFilterAsset(*fa);
		if (!f.empty())
			e += "    Filter = " + f + "\n";
	}
	e += "    RA3InitialDelay = " + rawNum(update.getFloat("InitialDelayTime")) + "\n";
	e += "    RA3DelayTime = " + rawNum(update.getFloat("DelayTime")) + "\n";
	e += "    RA3FadeInTime = " + rawNum(update.getFloat("FadeInTime")) + "\n";
	if (update.getFloat("ScaleFadeInTimeByDistance") != 0.0f)
		e += "    RA3FadeScale = " + rawNum(update.getFloat("ScaleFadeInTimeByDistance")) + "\n";
	if (update.getBool("GetObjectsCurrentlyAtStorePosition"))
		e += "    RA3GetObjectsAtStore = Yes\n";
	e += ra3RiftShaderLine(update);	// OpenCNC (rules 4, E260 12-14, RIFT_SHADER)
	static const char *const TELEFRAG[] = {"NONE", "HEALTH_SUBTRACTION", "INSTANT_DEATH_TELEPORTER_ONLY", "SWAP"};
	const int tf = update.getInt("Telefrag");
	if (tf > 0 && tf < 4)
		e += std::string("    Telefrag = ") + TELEFRAG[tf] + "\n";
	const TokenObject ik = update.object("InstaKillObjectFilter");
	if (ik.valid())
		e += "    InstaKillFilter = " + objectFilter(ik) + "\n";
	const TokenObject cw = update.object("CollidesWithOnTeleport");
	if (cw.valid())
		e += "    CollidesWith = " + objectFilter(cw) + "\n";
	if (const Asset *bo = ref(m, "OCL", "ObjectCreationList"))
	{
		e += "    RA3TeleportOCL = " + std::string(nameTag()) + "OCL_" + bo->instanceName() + "\n";
		if (std::find(riftBeacons.begin(), riftBeacons.end(), bo) == riftBeacons.end())
			riftBeacons.push_back(bo);
	}
	e += "    RA3RiftTeleport = Yes\n";
	if (m.getBool("AvailableAtStart", true))
		e += "    StartsReady = Yes\n";
	behaviors += e + "  End\n";
}

// (R5.10) a SpecialPowerTemplate's PreventConditions (ObjectStatusBitFlags): the statuses it cannot be used in, by
// name (empty: none)
std::string Importer::specialPowerPrevent(uint32_t id)
{
	const Asset *sp = id && opt.find ? opt.find("SpecialPowerTemplate", id) : nullptr;
	if (!sp || !sp->data)
		return std::string();
	const TokenObject t = TokenObject::root(*sp);
	if (!t.has("PreventConditions"))
		return std::string();
	return flagNames(t.getFlags("PreventConditions", ObjectStatusWords), ObjectStatusNames);
}

// OpenCNC (rules 4, MC-1 L1: GD-3 / GD-8; r41_result_A 2.1 / 2.2, E2: 467F00's 40 bytes, 4E2C10's rules; gamedep_audit_1128) a
// GameDependency's fields besides RequiredObject and an upgrade's NeededUpgrade, as keys read only under rules 4
// (UpgradeTemplate::ra3DepOn; GGC_RA3_DEP_FORBIDMC_OLD=1: none read): ForbiddenUpgrade (RA3DepForbiddenUpgrades),
// ForbiddenModelConditions (RA3DepForbiddenConditions), RequiredModelConditionsAny (RA3DepRequiredConditionsAny),
// RequiredObjectStatusAny (RA3DepRequiredStatusAny, Red Alert 3's names); a model condition the engine has not got is left
// out (skipped). In the log: "<tag> <name>: GameDependency ..." (R41A-8's step 0)
#if defined(_MSC_VER)
__declspec(noinline)
#endif
void Importer::appendObjectDepConditions(std::string &pre, const TokenObject &dep)
{
	if (currentGame() != Game::RedAlert3 && currentGame() != Game::Uprising)
		return;
	static const struct { const char *field, *key; } MC[] = {
		{"ForbiddenModelConditions", "RA3DepForbiddenConditions"},
		{"RequiredModelConditionsAny", "RA3DepRequiredConditionsAny"}};
	for (const auto &f : MC)
	{
		bool ok = true;
		const std::string names = conditionNames(dep, f.field, &ok);
		if (!ok)
			res.skipped.push_back(std::string("GameDependency/") + f.field + " (a model condition the engine has not got)");
		if (!names.empty())
			pre += std::string("    ") + f.key + " =" + names + "\n";
	}
	const std::string st = flagNames(dep.getFlags("RequiredObjectStatusAny", ObjectStatusWords), ObjectStatusNames);
	if (!st.empty())
		pre += "    RA3DepRequiredStatusAny = " + st + "\n";
}

std::string Importer::dependencyKeys(const TokenObject &dep, const std::string &name, const char *tag)
{
	std::string s, log, forbidden;
	for (const uint32_t off : dep.valueList("ForbiddenUpgrade"))
		forbidden += " " + upgrade(dep.u32At(off));
	if (!forbidden.empty())
	{
		s += "  RA3DepForbiddenUpgrades =" + forbidden + "\n";
		log += " ForbiddenUpgrade" + forbidden + ";";
	}
	static const struct { const char *field, *key; } MC[] = {
		{"ForbiddenModelConditions", "RA3DepForbiddenConditions"}, {"RequiredModelConditionsAny", "RA3DepRequiredConditionsAny"}};
	for (const auto &f : MC)
	{
		bool ok = true;
		const std::string names = conditionNames(dep, f.field, &ok);
		if (!ok)
			res.skipped.push_back(std::string("GameDependency/") + f.field + " (a model condition the engine has not got)");
		if (!names.empty())
		{
			s += std::string("  ") + f.key + " =" + names + "\n";
			log += std::string(" ") + f.field + names + ";";
		}
	}
	const std::string st = flagNames(dep.getFlags("RequiredObjectStatusAny", ObjectStatusWords), ObjectStatusNames);
	if (!st.empty())
	{
		s += "  RA3DepRequiredStatusAny = " + st + "\n";
		log += " RequiredObjectStatusAny " + st + ";";
	}
	if (!log.empty())
		fprintf(stderr, "%s %s: GameDependency%s\n", tag, name.c_str(), log.c_str());
	return s;
}

void Importer::collectDependencyData(const TokenObject &dep, const std::string &name, const char *tag, BinaryDependencyData &out)
{
	auto pushTokens = [](const std::string &str, std::vector<std::string> &vec)
	{
		size_t p = 0;
		while (p < str.size())
		{
			while (p < str.size() && str[p] == ' ')
				++p;
			size_t e = str.find(' ', p);
			if (e == std::string::npos)
				e = str.size();
			if (e > p)
				vec.push_back(str.substr(p, e - p));
			p = e + 1;
		}
	};
	std::string log, forbidden;
	for (const uint32_t off : dep.valueList("ForbiddenUpgrade"))
	{
		const std::string u = upgrade(dep.u32At(off));
		out.forbiddenUpgrades.push_back(u);
		forbidden += " " + u;
	}
	if (!forbidden.empty())
		log += " ForbiddenUpgrade" + forbidden + ";";
	{
		bool ok = true;
		const std::string names = conditionNames(dep, "ForbiddenModelConditions", &ok);
		if (!ok)
			res.skipped.push_back("GameDependency/ForbiddenModelConditions (a model condition the engine has not got)");
		if (!names.empty())
		{
			pushTokens(names, out.forbiddenConditions);
			log += " ForbiddenModelConditions" + names + ";";
		}
	}
	{
		bool ok = true;
		const std::string names = conditionNames(dep, "RequiredModelConditionsAny", &ok);
		if (!ok)
			res.skipped.push_back("GameDependency/RequiredModelConditionsAny (a model condition the engine has not got)");
		if (!names.empty())
		{
			pushTokens(names, out.requiredConditionsAny);
			log += " RequiredModelConditionsAny" + names + ";";
		}
	}
	const std::string st = flagNames(dep.getFlags("RequiredObjectStatusAny", ObjectStatusWords), ObjectStatusNames);
	if (!st.empty())
	{
		pushTokens(st, out.requiredStatusAny);
		log += " RequiredObjectStatusAny " + st + ";";
	}
	if (!log.empty())
		fprintf(stderr, "%s %s: GameDependency%s\n", tag, name.c_str(), log.c_str());
}
// (R5.7) the upgrade conditions of an upgrade module (Red Alert 3's and the engine's alike): the upgrades that start
// it (TriggeredBy, any one unless RequiresAllTriggers) and those that keep it off (ConflictsWith)
std::string Importer::upgradeMux(const TokenObject &m)
{
	std::string triggers, conflicts, s;
	for (const char *field : {"TriggeredBy", "ConflictsWith"})
		for (uint32_t off : m.valueList(field))
			(field[0] == 'T' ? triggers : conflicts) += " " + upgrade(m.u32At(off));
	if (!triggers.empty())
		s += "    TriggeredBy =" + triggers + "\n";
	if (!conflicts.empty())
		s += "    ConflictsWith =" + conflicts + "\n";
	if (m.getBool("RequiresAllTriggers"))
		s += "    RequiresAllTriggers = Yes\n";
	// OpenCNC (rules 4, E104 11-30, UG-4; R42C-14: the module data's byte +0x1E, E1) Permanent: its effects stay when the
	// upgrade is taken away (UpgradeMuxData::m_ra3Permanent, read under rules 4 only; in the data only the two CC3 flags'
	// SubObjectsUpgrade, below)
	if (!s.empty() && m.getBool("Permanent"))
		s += "    RA3Permanent = Yes\n";
	return s;
}

bool Importer::damageOf(const Asset &w, float &damage, float &radius, int &dtype, int &death, int depth)
{
	if (depth > 4)
		return false;
	const TokenObject t = TokenObject::root(w);
	for (const TokenObject &n : t.list("Nuggets"))
	{
		// (R6.7 (6)) not one that needs an upgrade
		if (!n.list("RequiredUpgrade").empty() || !n.valueList("RequiredUpgrade").empty())
			continue;
		if (n.isType("DamageNugget") || n.isType("LineDamageNugget") || n.isType("LeechHealthDamageNugget"))
		{
			damage = n.getFloat("Damage");
			radius = n.isType("DamageNugget") ? n.getFloat("Radius") : 0.0f;
			dtype = n.getInt("DamageType");
			death = n.getInt("DeathType", 1);
			return true;
		}
		if (n.isType("ProjectileNugget") || n.isType("DOTNugget") || n.isType("ActivateStreamNugget"))
		{
			if (const Asset *wh = ref(n, "WarheadTemplate", "WeaponTemplate"))
				if (damageOf(*wh, damage, radius, dtype, death, depth + 1))
					return true;
		}
	}
	return false;
}

// OpenCNC (rules 4, E204 12-08, the damage leftovers 8f-1: NUGGET_FRAMES; NUG-2 / R44C-15 / R44C-16) a nugget's seconds as the original's
// frames: truncated (DelayTimeSeconds 75B78B, Paralyze DurationSeconds 7CFA60, DOT 7ADAAF / 7ADB0F: fistp with RC truncating, E1 / E2) or
// rounded up (MetaImpact ShockwaveDelaySeconds 74310F -> 4D460E, E1 + E2), of the x87's product (double: 1.2 s is 18.0000007, 19 up);
// G, the game speed factor, STAND-IN 1 (as S-A3)
static int ra3NuggetTrunc(float seconds) { return seconds > 0.0f ? (int)(15.0 * (double)seconds) : 0; }
static int ra3NuggetCeil(float seconds) { return seconds > 0.0f ? (int)ceil(15.0 * (double)seconds) : 0; }
static uint32_t ra3TruncatedMsU32(float seconds, int minFrames);

static void antiMaskBits(const TokenObject &t, uint32_t &outAnti, uint32_t &outForbidden)
{
	static const struct { const char *ra3; uint32_t bit; } ANTI_BITS[] = {
		{"ANTI_GROUND", 0x100u}, {"ANTI_WATER", 0x200u}, {"ANTI_SUBMERGED", 0x400u},
		{"ANTI_STRUCTURE", 0x800u}, {"ANTI_PROJECTILE", 0x04u}, {"ANTI_SMALL_MISSILE", 0x08u},
		{"ANTI_AIRBORNE_VEHICLE", 0x01u}, {"ANTI_AIRBORNE_INFANTRY", 0x20u},
		{"ANTI_BALLISTIC_MISSILE", 0x40u}, {"ANTI_MINE", 0x10u}, {"ANTI_PARACHUTE", 0x80u},
		{"ANTI_LIFTED_GROUND_UNIT", 0x1000u}, {"ANTI_INFANTRY", 0x2000u}, {"ANTI_VEHICLE", 0x4000u},
	};
	outAnti = 0;
	outForbidden = 0;
	const std::vector<uint32_t> anti = antiMask(t);
	for (const auto &a : ANTI_BITS)
		if (flagSet(anti, enumValue(WeaponAntiNames, a.ra3)))
			outAnti |= a.bit;
	if (Sage::isRedAlert3Family() && t.has("ForbiddenAntiMask"))
	{
		const std::vector<uint32_t> forbidden = t.getFlags("ForbiddenAntiMask", WeaponAntiWords);
		for (const auto &a : ANTI_BITS)
			if (flagSet(forbidden, enumValue(WeaponAntiNames, a.ra3)))
				outForbidden |= a.bit;
	}
}

#if defined(_MSC_VER)
__declspec(noinline)
#endif
std::string Importer::weaponBinary(const Asset &w, int depth)
{
	const std::string name = opt.prefix + w.instanceName();
	if (done.count("W:" + name) || depth > 4)
		return name;
	done.insert("W:" + name);
	if (opt.knowsWeapon && opt.knowsWeapon(name.c_str()))
		return name;
	const TokenObject t = TokenObject::root(w);
	float damage = 0, radius = 0;
	int dtype = -1, death = 1;
	damageOf(w, damage, radius, dtype, death, 0);
	const bool disguiseNuggetOld = GGC_LOGIC_ENV("GGC_RA3_DISGUISE_NUGGET_OLD") && GGC_LOGIC_ENV("GGC_RA3_DISGUISE_NUGGET_OLD")[0] == '1';
	auto filteredPower = [&](const TokenObject &n)
	{
		if (disguiseNuggetOld || !n.isType("SpecialPowerNugget") ||
		    !(currentGame() == Game::RedAlert3 || currentGame() == Game::Uprising))
			return false;
		const Asset *spa = ref(n, "SpecialPowerTemplate", "SpecialPowerTemplate");
		return spa && spa->data && TokenObject::root(*spa).flagNamed("Flags", "NEEDS_OBJECT_FILTER");
	};
	if (damage <= 0)
	{
		bool makes = false;
		for (const TokenObject &n : t.list("Nuggets"))
			makes |= n.isType("WeaponOCLNugget");
		if (makes)
			if (const Asset *hint = ref(t.object("WeaponAiHintInfo"), "UseAsWarheadForDamageCalculations", "WeaponTemplate"))
				damageOf(*hint, damage, radius, dtype, death, 1);
		const bool zeroOld = GGC_LOGIC_ENV("GGC_RA3_ZERO_DAMAGE_OLD") && GGC_LOGIC_ENV("GGC_RA3_ZERO_DAMAGE_OLD")[0] == '1';
		const bool ra3Holds = !zeroOld && (currentGame() == Game::RedAlert3 || currentGame() == Game::Uprising);
		const bool hinted = ref(t.object("WeaponAiHintInfo"), "UseAsWarheadForDamageCalculations", "WeaponTemplate") != nullptr;
		for (const TokenObject &n : t.list("Nuggets"))
		{
			if (n.isType("AttachNugget"))
				damage = std::max(damage, 1.0f);
			else if (n.isType("GrapplingHookNugget") || n.isType("DamageContainedNugget"))
				damage = std::max(damage, std::max(n.getFloat("Damage"), 1.0f));
			else if (n.isType("StripMaxHealthPercentNugget"))
				damage = std::max(damage, n.getFloat("AmountToStrip", 0.5f) * 1000.0f);
			else if (ra3Holds && (n.isType("ParalyzeNugget") || (n.isType("SpecialPowerNugget") && (hinted || filteredPower(n)))))
				damage = std::max(damage, 1.0f);
			else if (n.isType("ActivateLinearDamageNugget") || n.isType("ActivateCircularDamageNugget") ||
					 n.isType("SecondaryDamageNugget") ||
					 (currentGame() == Game::Uprising && (n.isType("ActivateLaserNugget") ||
					  n.isType("ActivateStreamNugget") || n.isType("SlavesAttackNugget"))))
				damage = std::max(damage, 1.0f);
			else if (n.isType("SpecialPowerNugget") && structuredGame(currentGame()) &&
			         !powerFilter(refId(n, "SpecialPowerTemplate", "SpecialPowerTemplate")).empty())
				damage = std::max(damage, 1.0f);
			else if (n.isType("WeaponOCLNugget"))
			{
				bool atTarget = false;
				OclOrders orders;
				if (const Asset *o = ref(n, "WeaponOCL", "ObjectCreationList"))
					if (!ocl(*o, atTarget, &orders).empty() && orders.attack)
						damage = std::max(damage, 1.0f);
			}
			else if (n.isType("AttributeModifierNugget") && t.has("RequiredFiringObjectStatus"))
				damage = std::max(damage, 1.0f);
			else if (n.isType("ProjectileNugget"))
			{
				const bool warheadAttachOld = GGC_LOGIC_ENV("GGC_RA3_WARHEAD_ATTACH_OLD") && GGC_LOGIC_ENV("GGC_RA3_WARHEAD_ATTACH_OLD")[0] == '1';
				if (const Asset *wh = ref(n, "WarheadTemplate", "WeaponTemplate"))
					for (const TokenObject &m : TokenObject::root(*wh).list("Nuggets"))
						if (m.isType("WeaponOCLNugget") || (m.isType("AttachNugget") && !warheadAttachOld))
							damage = std::max(damage, 1.0f);
				if (const Asset *pr = ref(n, "ProjectileTemplate", "GameObject"))
					for (const TokenObject &m : TokenObject::root(*pr).list("Behaviors"))
						if (m.isType("FireWeaponWhenDeadBehavior"))
							if (const Asset *dw = ref(m, "DeathWeapon", "WeaponTemplate"))
							{
								float dd = 0, dr = 0;
								int dt = -1, de = 1;
								damageOf(*dw, dd, dr, dt, de, 1);
								damage = std::max(damage, std::max(dd, 1.0f));
							}
			}
		}
	}

	auto clampMsU32 = [](float sec) -> uint32_t
	{
		const int ms = (int)roundf(sec * 1000.0f);
		return ms > 0 ? (uint32_t)ms : 0u;
	};

	std::vector<BinaryWeaponEffectSpec> binEffects, binSavedEffects;
	std::string projectileName;
	const Asset *projectileAsset = nullptr;
	std::vector<BinaryWeaponItem::ProjectileEntry> allProjectiles;
	std::vector<BinaryWeaponItem::VetProjectileEntry> allVetProjectiles;
	std::string warheadsDone;
	int projectileCount = 0;
	bool projectileOffsets = false, projectilesCollideThemselves = false;
	std::map<int, std::vector<BinaryWeaponEffectSpec> > binDelayed, binSavedDelayed;
	std::map<std::string, std::pair<std::vector<std::string>, std::vector<BinaryWeaponEffectSpec> > > binUpgraded;
	std::string upgradeNamesKey;
	std::vector<std::string> upgradeNamesVec;

	const bool r4Weapon = currentGame() == Game::RedAlert3 || currentGame() == Game::Uprising;
	const bool r4NugFrames = r4Weapon && !(GGC_LOGIC_ENV("GGC_RA3_NUGGET_FRAMES_OLD") && GGC_LOGIC_ENV("GGC_RA3_NUGGET_FRAMES_OLD")[0] == '1');
	const bool r4UpgOrder = r4Weapon && !(GGC_LOGIC_ENV("GGC_RA3_UPGNUG_ORDER_OLD") && GGC_LOGIC_ENV("GGC_RA3_UPGNUG_ORDER_OLD")[0] == '1');
	const bool r4VetProj = r4Weapon && !(GGC_LOGIC_ENV("GGC_RA3_VET_PROJECTILE_OLD") && GGC_LOGIC_ENV("GGC_RA3_VET_PROJECTILE_OLD")[0] == '1');
	const bool r4TestType = r4Weapon && !(GGC_LOGIC_ENV("GGC_RA3_NUGGET_TESTTYPE_OLD") && GGC_LOGIC_ENV("GGC_RA3_NUGGET_TESTTYPE_OLD")[0] == '1');
	const bool r4PowerNugget = r4Weapon && !(GGC_LOGIC_ENV("GGC_RA3_POWER_NUGGET_OLD") && GGC_LOGIC_ENV("GGC_RA3_POWER_NUGGET_OLD")[0] == '1');
	const bool r4DelayF = r4NugFrames || r4UpgOrder;
	std::map<std::pair<int, int>, std::vector<BinaryWeaponEffectSpec> > binDelayedF, binSavedDelayedF;
	std::vector<std::pair<std::string, std::vector<BinaryWeaponEffectSpec> > > binUpgOrdered, binUpgOrderedDelays, binSplitDelays;
	int upgOrderedCount = 0;

	auto flushUpgraded = [&]()
	{
		if (upgradeNamesKey.empty())
			return;
		auto &ugEntry = binUpgraded[upgradeNamesKey];
		if (ugEntry.first.empty())
			ugEntry.first = upgradeNamesVec;
		ugEntry.second.insert(ugEntry.second.end(), binEffects.begin(), binEffects.end());
		for (const auto &d : binDelayed)
			ugEntry.second.insert(ugEntry.second.end(), d.second.begin(), d.second.end());
		if (r4UpgOrder)
		{
			const std::string own = name + "_UpgO" + std::to_string(++upgOrderedCount);
			std::vector<BinaryWeaponEffectSpec> body = binEffects;
			for (const auto &d : binDelayedF)
			{
				const std::string later = own + "_Delay" + std::to_string(d.first.first) + "F" + std::to_string(d.first.second);
				binUpgOrderedDelays.push_back(std::make_pair(later, d.second));
				BinaryWeaponEffectSpec de;
				de.type = BinaryWeaponEffectSpec::EFF_DELAYED;
				de.durationMs = (uint32_t)d.first.first;
				de.ra3Frames1 = r4NugFrames ? d.first.second : -1;
				de.targetName = later;
				body.push_back(std::move(de));
			}
			if (!body.empty())
			{
				binUpgOrdered.push_back(std::make_pair(own, std::move(body)));
				BinaryWeaponEffectSpec ue;
				ue.type = BinaryWeaponEffectSpec::EFF_UPGRADED;
				ue.upgradeNames = upgradeNamesVec;
				ue.targetName = own;
				ue.ra3Switch = 2; // UPGNUG_ORDER
				ue.ra3SwitchNew = true;
				binSavedEffects.push_back(std::move(ue));
			}
		}
		binEffects.swap(binSavedEffects);
		binDelayed.swap(binSavedDelayed);
		binSavedEffects.clear();
		binSavedDelayed.clear();
		binDelayedF.swap(binSavedDelayedF);
		binSavedDelayedF.clear();
		upgradeNamesKey.clear();
		upgradeNamesVec.clear();
	};

	const bool ra3Rules = currentGame() == Game::RedAlert3 || currentGame() == Game::Uprising;
	std::vector<BinaryWeaponNuggetCheckSpec> binNuggetChecks;
	const bool powerNuggetsOld = GGC_LOGIC_ENV("GGC_RA3_ZERO_DAMAGE_OLD") && GGC_LOGIC_ENV("GGC_RA3_ZERO_DAMAGE_OLD")[0] == '1';
	const bool hintedPower = ra3Rules && !powerNuggetsOld &&
	                         ref(t.object("WeaponAiHintInfo"), "UseAsWarheadForDamageCalculations", "WeaponTemplate") != nullptr;
	auto powerOfHint = [&](const TokenObject &) { return hintedPower; };

	std::set<uint32_t> forbidHeld;
	for (const TokenObject &n : t.list("Nuggets"))
		if (n.isType("LeechPercentMaxHealthDamageNugget"))
			for (uint32_t off : n.valueList("RequiredUpgrade"))
				if (const uint32_t u = refIdAt(n, off, "UpgradeTemplate"))
					forbidHeld.insert(u);
	std::string forbidNamesLog;
	std::vector<std::string> forbidNamesVec;
	bool forbidLeech = false;
	size_t forbidFrom = 0;
	std::map<int, size_t> forbidDelayedFrom;
	std::map<std::pair<int, int>, size_t> forbidDelayedFFrom;
	auto startForbidden = [&](const TokenObject &n)
	{
		forbidLeech = false;
		forbidNamesLog.clear();
		forbidNamesVec.clear();
		forbidDelayedFrom.clear();
		forbidDelayedFFrom.clear();
		if (!ra3Rules)
			return;
		bool held = false;
		for (uint32_t off : n.valueList("ForbiddenUpgrade"))
			if (const uint32_t u = refIdAt(n, off, "UpgradeTemplate"))
			{
				held |= forbidHeld.count(u) != 0;
				const Asset *ua = opt.find ? opt.find("UpgradeTemplate", u) : nullptr;
				const std::string un = opt.prefix + (ua ? std::string(ua->instanceName()) : "Upgrade_" + hex(u).substr(1));
				forbidNamesLog += " " + un;
				forbidNamesVec.push_back(un);
			}
		forbidLeech = held && !forbidNamesVec.empty();
		forbidFrom = binEffects.size();
		for (const auto &d : binDelayed)
			forbidDelayedFrom[d.first] = d.second.size();
		for (const auto &d : binDelayedF)
			forbidDelayedFFrom[d.first] = d.second.size();
	};
	auto markForbidden = [&]()
	{
		if (forbidNamesVec.empty())
			return;
		int marked = 0;
		auto markVec = [&](std::vector<BinaryWeaponEffectSpec> &vec, size_t from)
		{
			for (size_t i = std::min(from, vec.size()); i < vec.size(); ++i)
			{
				vec[i].ra3ForbiddenUpgrades = forbidNamesVec;
				if (forbidLeech)
					vec[i].ra3ForbiddenLeechHeld = true;
				++marked;
			}
		};
		markVec(binEffects, forbidFrom);
		for (auto &d : binDelayed)
		{
			const auto f = forbidDelayedFrom.find(d.first);
			markVec(d.second, f == forbidDelayedFrom.end() ? 0 : f->second);
		}
		for (auto &d : binDelayedF)
		{
			const auto f = forbidDelayedFFrom.find(d.first);
			markVec(d.second, f == forbidDelayedFFrom.end() ? 0 : f->second);
		}
		if (marked == 0)
			res.notes.push_back(std::string(w.name) + ": a nugget's ForbiddenUpgrade" + forbidNamesLog + ": no effect to mark");
		forbidNamesLog.clear();
		forbidNamesVec.clear();
		forbidDelayedFrom.clear();
		forbidDelayedFFrom.clear();
	};

	for (const TokenObject &n : t.list("Nuggets"))
	{
		if (ra3Rules)
		{
			BinaryWeaponNuggetCheckSpec nc;
			nc.kind = BinaryWeaponNuggetCheckSpec::KIND_ATTACK;
			if (n.isType("TintObjectsNugget") || n.isType("InformTargetNugget"))
				nc.kind = BinaryWeaponNuggetCheckSpec::KIND_NOT_ATTACK;
			else if (n.isType("LuaEventNugget"))
				nc.kind = BinaryWeaponNuggetCheckSpec::KIND_ALWAYS;
			else if (n.isType("DamageNugget") || n.isType("LineDamageNugget") || n.isType("LeechHealthDamageNugget") ||
			         n.isType("DOTNugget") || n.isType("FireOnObjectsNugget") || n.isType("LeechPercentMaxHealthDamageNugget") ||
			         n.isType("GrapplingHookNugget") || n.isType("DamageAndSpawnNugget"))
				nc.kind = BinaryWeaponNuggetCheckSpec::KIND_DAMAGE;
			else if (n.isType("ProjectileNugget"))
				nc.kind = BinaryWeaponNuggetCheckSpec::KIND_PROJECTILE;
			else if (n.isType("DamageContainedNugget"))
				nc.kind = BinaryWeaponNuggetCheckSpec::KIND_CONTAINED;
			if (!n.list("RequiredUpgrade").empty() || !n.valueList("RequiredUpgrade").empty())
			{
				for (uint32_t off : n.valueList("RequiredUpgrade"))
					if (const uint32_t u = refIdAt(n, off, "UpgradeTemplate"))
						nc.upgradeNames.push_back(upgrade(u));
				if (nc.upgradeNames.empty())
					nc.upgradeNames.push_back("RA3_NO_SUCH_UPGRADE");
			}
			nc.filter = nuggetFilter(n);
			if (nc.kind == BinaryWeaponNuggetCheckSpec::KIND_DAMAGE)
			{
				nc.amount = n.getFloat("Damage");
				nc.damageType = damageType(n.getInt("DamageType"));
				for (const TokenObject &sd : n.list("DamageScalarDetails"))
				{
					if (!sd.list("RequiredUpgrade").empty() || !sd.valueList("RequiredUpgrade").empty())
						continue;
					const TokenObject sf = sd.object("Filter");
					nc.scalars.push_back(std::make_pair(sd.getFloat("Scalar", 1.0f), sf.valid() ? objectFilter(sf) : std::string("ALL")));
				}
			}
			else if (nc.kind == BinaryWeaponNuggetCheckSpec::KIND_PROJECTILE)
			{
				if (const Asset *wh = ref(n, "WarheadTemplate", "WeaponTemplate"))
					nc.warheadName = weapon(*wh, depth + 1);
			}
			else if (nc.kind == BinaryWeaponNuggetCheckSpec::KIND_CONTAINED)
			{
				const TokenObject inside = n.object("DamageObjectFilter");
				if (inside.valid())
					nc.insideFilter = objectFilter(inside);
			}
			binNuggetChecks.push_back(std::move(nc));
		}
		markForbidden();
		flushUpgraded();
		if (!n.list("RequiredUpgrade").empty() || !n.valueList("RequiredUpgrade").empty())
		{
			std::string namesKey;
			std::vector<std::string> namesVec;
			for (uint32_t off : n.valueList("RequiredUpgrade"))
				if (const uint32_t u = refIdAt(n, off, "UpgradeTemplate"))
				{
					const std::string un = upgrade(u);
					namesKey += " " + un;
					namesVec.push_back(un);
				}
			if (namesKey.empty())
			{
				res.skipped.push_back(std::string(w.name) + ": " + moduleName(n.type()) + " (needs an upgrade)");
				continue;
			}
			upgradeNamesKey = std::move(namesKey);
			upgradeNamesVec = std::move(namesVec);
			binSavedEffects.swap(binEffects);
			binSavedDelayed.swap(binDelayed);
			binSavedDelayedF.swap(binDelayedF);
		}
		startForbidden(n);
		const std::string filter = nuggetFilter(n);
		bool skipStunned = false;
		{
			const std::vector<uint32_t> forbid = n.getFlags("ForbiddenTargetModelCondition", ModelConditionWords);
			for (const EnumName *e = ModelConditionNames; e->name; ++e)
				if (flagSet(forbid, e->value))
				{
					if (strncmp(e->name, "STUNNED", 7) == 0 && n.isType("MetaImpactNugget"))
						skipStunned = true;
					else
						res.notes.push_back(std::string(w.name) + ": " + moduleName(n.type()) + " ForbiddenTargetModelCondition " + e->name + " (not yet)");
				}
		}
		if (n.isType("DamageNugget") || n.isType("LineDamageNugget") || n.isType("LeechHealthDamageNugget") ||
			n.isType("LeechPercentMaxHealthDamageNugget"))
		{
			const bool line = n.isType("LineDamageNugget");
			BinaryWeaponEffectSpec e;
			e.type = line ? BinaryWeaponEffectSpec::EFF_LINEDAMAGE : BinaryWeaponEffectSpec::EFF_DAMAGE;
			e.amount = n.getFloat("Damage");
			e.radius = n.getFloat("Radius");
			if (line)
			{
				e.width = n.getFloat("LineWidth");
				e.dynamic = n.getBool("UseDynamicLineLength");
				e.overShoot = n.getFloat("OverShootDistance");
				e.offsetAngleDeg = n.getFloat("OffsetAngle") != 0.0f ? (n.getFloat("OffsetAngle") * 180.0f / kPi) : 0.0f;
				e.leadIn = n.getFloat("LineLengthLeadIn");
				e.leadOut = n.getFloat("LineLengthLeadOut");
				if (n.has("PartitionFilterTestType"))
				{
					e.hasTestType = true;
					e.testType = n.getInt("PartitionFilterTestType", 4);
				}
			}
			else
			{
				e.minRadius = n.getFloat("MinRadius");
				e.taperOff = n.getFloat("DamageTaperOff", -1.0f);
				if (n.has("DamageArc") && n.getFloat("DamageArc", 2 * kPi) < 2 * kPi - 0.001f)
				{
					e.hasArc = true;
					e.arcDeg = n.getFloat("DamageArc") * 180.0f / kPi;
					e.arcInverted = n.getBool("DamageArcInverted");
				}
				if (n.has("PartitionFilterTestType"))
				{
					e.hasTestType = true;
					e.testType = n.getInt("PartitionFilterTestType", 4);
				}
				std::string invalid = "ALL";
				if (n.has("InvalidTargetStatus"))
				{
					const std::vector<uint32_t> st = n.getFlags("InvalidTargetStatus", ObjectStatusWords);
					for (const EnumName *en = ObjectStatusNames; en->name; ++en)
						if (flagSet(st, en->value))
							invalid += std::string(" -STATUS:") + en->name;
				}
				else
					invalid += " -STATUS:INSIDE_GARRISON -STATUS:UNATTACKABLE -STATUS:UNDER_IRON_CURTAIN";
				e.secondFilter = std::move(invalid);
			}
			if (n.has("DamageMaxHeight") && n.getFloat("DamageMaxHeight", -1.0f) != -1.0f)
			{
				e.hasMaxHeight = true;
				e.maxHeight = n.getFloat("DamageMaxHeight", -1.0f);
			}
			if (n.has("DamageMaxHeightAboveTerrain") && n.getFloat("DamageMaxHeightAboveTerrain", -1.0f) != -1.0f)
			{
				e.hasMaxHeightAboveTerrain = true;
				e.maxHeightAboveTerrain = n.getFloat("DamageMaxHeightAboveTerrain", -1.0f);
			}
			e.damageType = damageType(n.getInt("DamageType"));
			e.deathType = deathType(n.getInt("DeathType", 1));
			e.hasDamageFXType = true;
			e.damageFXType = n.getInt("DamageFXType");
			e.filter = filter;
			if (n.isType("LeechHealthDamageNugget"))
			{
				e.hasHealShooter = true;
				e.healShooterFraction = n.getFloat("PercentDamageToHeal", 1.0f);
			}
			if (n.isType("LeechPercentMaxHealthDamageNugget"))
			{
				e.ra3LeechCrush = true;
				e.ra3HealMaxHealthFraction = n.getFloat("PercentMaxHealthToTake", 0.0f);
			}
			e.notifyOnKill = n.getBool("NotifyOwnerOnVictimDeath");
			e.killShooter = n.getBool("OnlyKillOwnerWhenTriggered");
			e.radiusAffectsBridges = n.getBool("RadiusAffectsBridges");
			e.forceFXPosition = n.getBool("ForceFXPositionToVictim");
			for (const TokenObject &sd : n.list("DamageScalarDetails"))
			{
				if (!sd.list("RequiredUpgrade").empty() || !sd.valueList("RequiredUpgrade").empty())
					continue;
				const TokenObject f = sd.object("Filter");
				BinaryWeaponDamageScalarSpec sc;
				sc.scalarFraction = sd.getFloat("Scalar", 1.0f);
				sc.hasRaw = true;
				sc.ra3Raw = sd.getFloat("Scalar", 1.0f);
				sc.filter = f.valid() ? objectFilter(f) : std::string("ALL");
				e.scalars.push_back(std::move(sc));
			}
			const int delayMs = (int)roundf(n.getFloat("DelayTimeSeconds") * 1000.0f);
			if (r4DelayF && delayMs > 0)
				binDelayedF[std::make_pair(delayMs, ra3NuggetTrunc(n.getFloat("DelayTimeSeconds")))].push_back(e);
			if (delayMs > 0)
				binDelayed[delayMs].push_back(std::move(e));
			else
				binEffects.push_back(std::move(e));
		}
		else if (n.isType("ProjectileNugget"))
		{
			const Asset *wh = ref(n, "WarheadTemplate", "WeaponTemplate");
			const Asset *pr = ref(n, "ProjectileTemplate", "GameObject");
			if (pr)
			{
				const std::string pName = projectile(*pr);
				if (projectileName.empty())
				{
					projectileName = pName;
					projectileAsset = pr;
				}
				float ox = 0.0f, oy = 0.0f;
				if (const uint32_t off = n.offset("AttackOffset"))
				{
					ox = n.floatAt(off);
					oy = n.floatAt(off + 4);
				}
				projectileOffsets |= ox != 0.0f || oy != 0.0f;
				++projectileCount;
				BinaryWeaponItem::ProjectileEntry pe;
				pe.name = pName;
				pe.x = ox;
				pe.y = oy;
				allProjectiles.push_back(std::move(pe));
				if (r4VetProj)
					for (const TokenObject &vp : n.list("VeterancyProjectiles"))
						if (const Asset *vpr = ref(vp, "ProjectileTemplate", "GameObject"))
						{
							BinaryWeaponItem::VetProjectileEntry vpe;
							vpe.index = projectileCount - 1;
							vpe.level = vp.getInt("VeterancyLevel");
							vpe.name = objectName(vpr->instanceName());
							allVetProjectiles.push_back(std::move(vpe));
						}
				for (const TokenObject &m : TokenObject::root(*pr).list("Behaviors"))
					if (m.isType("FireWeaponCollide"))
						projectilesCollideThemselves = true;
			}
			if (wh)
			{
				const std::string warhead = weapon(*wh, depth + 1);
				if ((" " + warheadsDone + " ").find(" " + warhead + " ") == std::string::npos)
				{
					warheadsDone += " " + warhead;
					BinaryWeaponEffectSpec e;
					e.type = BinaryWeaponEffectSpec::EFF_WARHEAD;
					e.targetName = warhead;
					e.filter = filter;
					binEffects.push_back(std::move(e));
				}
			}
		}
		else if (n.isType("StripMaxHealthPercentNugget"))
		{
			BinaryWeaponEffectSpec e;
			e.type = BinaryWeaponEffectSpec::EFF_DAMAGE;
			e.amount = 0.0f;
			e.radius = 0.0f;
			e.taperOff = -1.0f;
			e.hasMaxHealthPercent = true;
			e.maxHealthFraction = n.getFloat("AmountToStrip", 0.5f);
			e.damageType = damageType(n.getInt("DamageType"));
			e.deathType = deathType(n.getInt("DeathType", 1));
			const bool stripFxOld = GGC_LOGIC_ENV("GGC_RA3_STRIP_FX_OLD") && GGC_LOGIC_ENV("GGC_RA3_STRIP_FX_OLD")[0] == '1';
			if (n.has("DamageFXType") && !stripFxOld)
			{
				e.hasDamageFXType = true;
				e.damageFXType = n.getInt("DamageFXType");
			}
			e.filter = filter;
			binEffects.push_back(std::move(e));
		}
		else if (n.isType("DamageContainedNugget"))
		{
			BinaryWeaponEffectSpec e;
			e.type = BinaryWeaponEffectSpec::EFF_DAMAGECONTAINED;
			e.amount = n.getFloat("Damage");
			e.radius = n.getFloat("Radius");
			e.maxUnits = n.getInt("MaxUnitsToDamage", 100);
			e.damageType = damageType(n.getInt("DamageType"));
			e.deathType = deathType(n.getInt("DeathType", 1));
			e.filter = filter;
			const TokenObject inside = n.object("DamageObjectFilter");
			if (inside.valid())
				e.secondFilter = objectFilter(inside);
			const int delayMs = (int)roundf(n.getFloat("DelayTimeSeconds") * 1000.0f);
			if (r4DelayF && delayMs > 0)
				binDelayedF[std::make_pair(delayMs, ra3NuggetTrunc(n.getFloat("DelayTimeSeconds")))].push_back(e);
			if (delayMs > 0)
				binDelayed[delayMs].push_back(std::move(e));
			else
				binEffects.push_back(std::move(e));
		}
		else if (n.isType("ActivateLiftObjectNugget"))
		{
			BinaryWeaponEffectSpec e;
			e.type = BinaryWeaponEffectSpec::EFF_LIFTOBJECT;
			e.durationMs = clampMsU32(n.getFloat("Lifetime", 1.0f));
			e.filter = filter;
			binEffects.push_back(std::move(e));
		}
		else if (n.isType("ActivateLinearDamageNugget") || n.isType("ActivateCircularDamageNugget"))
		{
			BinaryWeaponEffectSpec e;
			e.type = BinaryWeaponEffectSpec::EFF_ACTIVATESWEEP;
			e.circle = n.isType("ActivateCircularDamageNugget");
			e.durationMs = clampMsU32(n.getFloat("Lifetime", 1.0f));
			e.filter = filter;
			binEffects.push_back(std::move(e));
		}
		else if (n.isType("GrapplingHookNugget"))
		{
			BinaryWeaponEffectSpec e1;
			e1.type = BinaryWeaponEffectSpec::EFF_DAMAGE;
			e1.amount = n.getFloat("Damage");
			e1.radius = n.getFloat("Radius");
			e1.taperOff = -1.0f;
			e1.damageType = damageType(n.getInt("DamageType"));
			e1.deathType = deathType(n.getInt("DeathType", 1));
			e1.filter = filter;
			binEffects.push_back(std::move(e1));
			BinaryWeaponEffectSpec e2;
			e2.type = BinaryWeaponEffectSpec::EFF_GRAPPLINGHOOK;
			e2.filter = filter;
			binEffects.push_back(std::move(e2));
		}
		else if (n.isType("SecondaryDamageNugget"))
		{
			BinaryWeaponEffectSpec e;
			e.type = BinaryWeaponEffectSpec::EFF_SECONDARYDAMAGE;
			e.amount = n.getNumber("Amount");
			if (n.getFloat("Radius") > 0.0f)
			{
				e.radius = n.getFloat("Radius");
				e.taperOff = n.getFloat("DamageTaperOff", -1.0f);
			}
			if (n.has("Arc") && n.getFloat("Arc", 2 * kPi) < 0.99f * 2 * kPi)
			{
				e.hasArc = true;
				e.arcDeg = n.getFloat("Arc") * 180.0f / kPi;
				e.arcInverted = n.getBool("ArcInverted");
			}
			if (n.has("PartitionFilterTestType"))
			{
				e.hasTestType = true;
				e.testType = n.getInt("PartitionFilterTestType", 4);
			}
			e.secondFilter = "ALL -STATUS:INSIDE_GARRISON -STATUS:UNATTACKABLE -STATUS:IN_SHIELD_SPHERE";
			e.filter = filter;
			binEffects.push_back(std::move(e));
		}
		else if (n.isType("AttachNugget"))
		{
			BinaryWeaponEffectSpec e;
			e.type = BinaryWeaponEffectSpec::EFF_ATTACH;
			e.filter = filter;
			if (n.getFloat("Radius") > 0.0f)
				e.radius = n.getFloat("Radius");
			binEffects.push_back(std::move(e));
		}
		else if (n.isType("MetaImpactNugget"))
		{
			BinaryWeaponEffectSpec e;
			e.type = BinaryWeaponEffectSpec::EFF_SHOCK;
			e.amount = n.getFloat("ShockWaveAmount");
			e.radius = n.getFloat("ShockWaveRadius");
			e.shockTaperOff = n.getFloat("ShockWaveTaperOff");
			if (n.has("ShockWaveArc") && n.getFloat("ShockWaveArc", 2 * kPi) < 2 * kPi - 0.001f)
			{
				e.hasArc = true;
				e.arcDeg = n.getFloat("ShockWaveArc") * 180.0f / kPi;
				e.arcInverted = n.getBool("ShockWaveArcInverted");
			}
			e.zMult = n.getFloat("ShockWaveZMult", 1.0f);
			e.skipStunned = skipStunned;
			e.filter = filter;
			{
				const TokenObject kf = n.object("KillObjectFilter");
				const std::string kill = kf.valid() && kf.has("Rule") && kf.getInt("Rule", 3) != 0 ? objectFilter(kf) : std::string();
				if (!kill.empty())
				{
					e.secondFilter = kill;
					res.notes.push_back(std::string(w.name) + ": MetaImpactNugget KillObjectFilter " + kill);
				}
			}
			const int shockDelayMs = (int)roundf(n.getFloat("ShockwaveDelaySeconds") * 1000.0f);
			if (r4DelayF && shockDelayMs > 0)
				binDelayedF[std::make_pair(shockDelayMs, ra3NuggetCeil(n.getFloat("ShockwaveDelaySeconds")))].push_back(e);
			if (shockDelayMs > 0)
				binDelayed[shockDelayMs].push_back(std::move(e));
			else
				binEffects.push_back(std::move(e));
			if (n.getFloat("ShockWaveSpeed") > 0 || n.getFloat("CyclonicFactor") != 0 ||
			    n.getBool("InvertShockWave") || n.getBool("FlipDirection") || n.getBool("OnlyWhenJustDied") ||
			    n.object("KillObjectFilter").valid())
				res.notes.push_back(std::string(w.name) + ": MetaImpactNugget speed / cyclonic / inverted / kill filter (not yet)");
		}
		else if (n.isType("AttributeModifierNugget"))
		{
			auto modRef = [&](const char *field) -> std::string
			{
				if (const Asset *m = ref(n, field, "AttributeModifier"))
					return Sage::modifierName(m->instanceName());
				const uint32_t h = refId(n, field, "AttributeModifier");
				return h ? Sage::modifierName(hex(h)) : std::string();
			};
			const std::string mod = modRef("AttributeModifierName"), owner = modRef("AttributeModifierOwnerName");
			if (!mod.empty() || !owner.empty())
			{
				BinaryWeaponEffectSpec e;
				e.type = BinaryWeaponEffectSpec::EFF_ATTRIBUTEMODIFIER;
				e.targetName = mod;
				e.secondName = owner;
				if (n.getFloat("Radius") > 0.0f)
					e.radius = n.getFloat("Radius");
				if (r4TestType && n.has("PartitionFilterTestType"))
				{
					e.hasTestType = true;
					e.testType = n.getInt("PartitionFilterTestType", 4);
				}
				if (n.has("DamageArc") && n.getFloat("DamageArc", 2 * kPi) < 2 * kPi - 0.001f)
				{
					e.hasArc = true;
					e.arcDeg = n.getFloat("DamageArc") * 180.0f / kPi;
				}
				e.filter = filter;
				binEffects.push_back(std::move(e));
			}
		}
		else if (n.isType("WeaponOCLNugget"))
		{
			bool atTarget = false;
			OclOrders orders;
			const Asset *o = ref(n, "WeaponOCL", "ObjectCreationList");
			const std::string oName = o ? ocl(*o, atTarget, &orders) : std::string();
			if (!oName.empty())
			{
				BinaryWeaponEffectSpec e;
				e.type = BinaryWeaponEffectSpec::EFF_OCL;
				e.targetName = oName;
				e.atTarget = atTarget;
				e.attackVictim = orders.attack;
				e.returnToSource = orders.returnToSource;
				e.primaryIsVictim = n.getBool("TargetAsPrimaryObject", false);
				e.attachToPrimary = orders.attach;
				e.ownedBySecondary = orders.ownedBySecondary;
				e.reflectToSource = orders.reflectToSource;
				binEffects.push_back(std::move(e));
			}
			else
				res.notes.push_back(std::string(w.name) + ": WeaponOCLNugget makes nothing the engine can (yet)");
		}
		else if (n.isType("ParalyzeNugget"))
		{
			auto type = [&](const char *field) -> const char *
			{
				const char *pt = n.has(field) ? enumName(ParalyzeEffectNames, n.getInt(field)) : nullptr;
				if (!pt)
					return "NONE";
				if (strcmp(pt, "USER_PARALYZE") == 0 || strcmp(pt, "FROZEN") == 0)
					return "PARALYZED";
				if (strcmp(pt, "TEMPORARILY_BUSY") == 0)
				{
					const char *compatOld = GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD");
					const char *busyOld = GGC_LOGIC_ENV("GGC_RAU_PARALYZE_BUSY_OLD");
					if (isUprisingData() && !(compatOld && compatOld[0] == '1') && !(busyOld && busyOld[0] == '1'))
						return "TEMPORARILY_BUSY";
					res.notes.push_back(std::string(w.name) + ": ParalyzeNugget " + field + " TEMPORARILY_BUSY (not yet: NONE)");
					return "NONE";
				}
				return pt;
			};
			BinaryWeaponEffectSpec e;
			e.type = BinaryWeaponEffectSpec::EFF_PARALYZE;
			if (n.getFloat("Radius") > 0.0f)
				e.radius = n.getFloat("Radius");
			if (n.has("EffectArc") && n.getFloat("EffectArc", 2 * kPi) < 2 * kPi - 0.001f)
			{
				e.hasArc = true;
				e.arcDeg = n.getFloat("EffectArc") * 180.0f / kPi;
			}
			e.durationMs = clampMsU32(n.getFloat("DurationSeconds"));
			if (r4NugFrames)
				e.ra3Frames1 = ra3NuggetTrunc(n.getFloat("DurationSeconds"));
			e.paralyzeType = type("ParalyzeType");
			e.removeParalyzeType = type("RemoveParalyzeType");
			if (isUprisingData() && n.getBool("OnlyAffectOwnerWhenTriggered", false))
			{
				const char *compatOld = GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD");
				const char *grinderOld = GGC_LOGIC_ENV("GGC_RAU_GRINDER_COLLIDE_OLD");
				if (!(compatOld && compatOld[0] == '1') && !(grinderOld && grinderOld[0] == '1'))
					e.onlyAffectOwner = true;
			}
			if (const Asset *fx = ref(n, "ParalyzeFX", "FXList"))
				e.targetName = fxList(*fx);
			e.filter = filter;
			binEffects.push_back(std::move(e));
		}
		else if (n.isType("SuppressionNugget"))
		{
			BinaryWeaponEffectSpec e;
			e.type = BinaryWeaponEffectSpec::EFF_SUPPRESSION;
			e.radius = n.getFloat("Radius");
			e.amount = n.getFloat("Suppression");
			e.suppressionDurationSec = n.getFloat("DurationSeconds");
			if (structuredGame(currentGame()))
				e.filter = filter;
			binEffects.push_back(std::move(e));
		}
		else if (n.isType("InformTargetNugget"))
		{
			BinaryWeaponEffectSpec e;
			e.type = BinaryWeaponEffectSpec::EFF_INFORMTARGET;
			e.minFudge = n.getFloat("MinTimeToImpactFudgeFactor", 0.85f);
			e.maxFudge = n.getFloat("MaxTimeToImpactFudgeFactor", 1.15f);
			binEffects.push_back(std::move(e));
		}
		else if (n.isType("FireOnObjectsNugget"))
		{
			const Asset *sub = ref(n, "Weapon", "WeaponTemplate");
			const TokenObject f = n.object("Filter");
			if (!sub)
				res.skipped.push_back(std::string(w.name) + ": FireOnObjectsNugget (no weapon)");
			else
			{
				BinaryWeaponEffectSpec e;
				e.type = BinaryWeaponEffectSpec::EFF_FIREONOBJECTS;
				e.targetName = weapon(*sub, depth + 1);
				e.radius = n.getFloat("Radius");
				if (r4TestType && n.has("PartitionFilterTestType"))
				{
					e.hasTestType = true;
					e.testType = n.getInt("PartitionFilterTestType", 4);
				}
				if (f.valid())
					e.filter = objectFilter(f);
				e.aliveOnly = n.getBool("VictimMustBeAlive", true);
				binEffects.push_back(std::move(e));
			}
		}
		else if (n.isType("DOTNugget"))
		{
			const float duration = n.getFloat("DamageDuration");
			BinaryWeaponEffectSpec e;
			e.type = BinaryWeaponEffectSpec::EFF_DOT;
			e.amount = n.getFloat("Damage");
			if (n.getFloat("Radius") > 0.0f)
				e.radius = n.getFloat("Radius");
			e.intervalMs = clampMsU32(n.getFloat("DamageInterval", 1.0f));
			if (r4NugFrames)
				e.ra3Frames1 = std::max(1, ra3NuggetTrunc(n.getFloat("DamageInterval", 1.0f)));
			if (duration > 0.0f && duration < 3600.0f)
			{
				e.hasDuration = true;
				e.durationMs = clampMsU32(duration);
				if (r4NugFrames)
					e.ra3Frames2 = ra3NuggetTrunc(duration);
			}
			e.damageType = damageType(n.getInt("DamageType"));
			e.deathType = deathType(n.getInt("DeathType", 1));
			e.removeIfHealed = n.getBool("RemoveIfHealed");
			e.filter = filter;
			binEffects.push_back(std::move(e));
		}
		else if (n.isType("TintObjectsNugget"))
		{
		}
		else if (n.isType("SpecialPowerNugget") && (structuredGame(currentGame()) || powerOfHint(n) || filteredPower(n)))
		{
			const uint32_t sp = refId(n, "SpecialPowerTemplate", "SpecialPowerTemplate");
			if (!sp)
				res.skipped.push_back(std::string(w.name) + ": SpecialPowerNugget (no power)");
			else
			{
				BinaryWeaponEffectSpec e;
				e.type = BinaryWeaponEffectSpec::EFF_SPECIALPOWER;
				e.targetName = specialPower(sp);
				e.filter = structuredGame(currentGame()) || filteredPower(n) ? powerFilter(sp) : nuggetFilter(n);
				binEffects.push_back(std::move(e));
			}
		}
		else if (n.isType("SpecialPowerNugget") && r4PowerNugget)
		{
			const uint32_t sp = refId(n, "SpecialPowerTemplate", "SpecialPowerTemplate");
			const Asset *spa = sp && opt.find ? opt.find("SpecialPowerTemplate", sp) : nullptr;
			if (!sp)
				res.skipped.push_back(std::string(w.name) + ": SpecialPowerNugget (no power)");
			else
			{
				BinaryWeaponEffectSpec e;
				e.type = BinaryWeaponEffectSpec::EFF_SPECIALPOWER;
				e.targetName = opt.prefix + (spa ? std::string(spa->instanceName()) : "SpecialPower_" + hex(sp).substr(1));
				e.ra3NuggetPower = true;
				e.filter = filter;
				binEffects.push_back(std::move(e));
			}
		}
		else if (n.isType("ActivateLaserNugget"))
		{
			const char *rauCompatOld = GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD");
			const char *rauSweepOld = GGC_LOGIC_ENV("GGC_RAU_SWEEP_LASER_OLD");
			const bool rauSweep = isUprisingData() && !(rauCompatOld && rauCompatOld[0] == '1') && !(rauSweepOld && rauSweepOld[0] == '1');
			BinaryWeaponEffectSpec e;
			e.type = BinaryWeaponEffectSpec::EFF_LASER;
			e.beamId = n.getInt("LaserId");
			e.durationMs = rauSweep ? ra3TruncatedMsU32(n.getFloat("Lifetime", 1.0f), 1) : clampMsU32(n.getFloat("Lifetime", 1.0f));
			e.overShoot = n.getFloat("OverShootDistance");
			e.onlyIfInactive = rauSweep && n.getBool("OnlyIfInactive");
			binEffects.push_back(std::move(e));
		}
		else if (n.isType("ActivateStreamNugget"))
		{
			BinaryWeaponEffectSpec e;
			e.type = BinaryWeaponEffectSpec::EFF_STREAM;
			e.beamId = n.getInt("StreamId");
			e.durationMs = clampMsU32(n.getFloat("Lifetime", 1.0f));
			e.filter = filter;
			binEffects.push_back(std::move(e));
		}
		else if (n.isType("SlavesAttackNugget") || n.isType("SlaveAttackNugget"))
		{
			BinaryWeaponEffectSpec e;
			e.type = BinaryWeaponEffectSpec::EFF_SLAVESATTACK;
			e.filter = filter;
			binEffects.push_back(std::move(e));
		}
		else
			res.skipped.push_back(std::string(w.name) + ": nugget " + hex(n.type()));
	}
	markForbidden();
	flushUpgraded();

	uint32_t affectsMask = 0;
	{
		const std::vector<uint32_t> aff = t.getFlags("RadiusDamageAffects", 1);
		for (const EnumName *e = WeaponAffectsNames; e->name; ++e)
			if (e->value < 7 && flagSet(aff, e->value))
				affectsMask |= (1u << (unsigned)e->value);
		if (affectsMask == 0)
			affectsMask = 0x04u;
	}
	uint32_t mainAntiMask = 0, mainForbiddenAntiMask = 0;
	antiMaskBits(t, mainAntiMask, mainForbiddenAntiMask);

	auto emitSubWeapon = [&](const std::string &wn, std::vector<BinaryWeaponEffectSpec> subEffects, bool withAnti)
	{
		BinaryWeaponItem sw;
		sw.name = wn;
		sw.isSyntheticSubWeapon = true;
		sw.primaryDamage = 0.0f;
		sw.primaryDamageRadius = 0.0f;
		sw.attackRange = 1.0f;
		sw.weaponSpeed = 99999.0f;
		sw.radiusDamageAffectsMask = affectsMask;
		if (withAnti)
		{
			sw.hasAntiMask = true;
			sw.antiMask = mainAntiMask;
			sw.forbiddenAntiMask = mainForbiddenAntiMask;
		}
		sw.effects = std::move(subEffects);
		res.binaryWeapons.push_back(std::move(sw));
	};

	{
		int k = 0;
		for (auto &u : binUpgraded)
		{
			if (u.second.second.empty())
				continue;
			const std::string withIt = name + "_Upg" + std::to_string(++k);
			if (done.insert("W:" + withIt).second)
				emitSubWeapon(withIt, u.second.second, false);
			BinaryWeaponEffectSpec ue;
			ue.type = BinaryWeaponEffectSpec::EFF_UPGRADED;
			ue.upgradeNames = u.second.first;
			ue.targetName = withIt;
			if (r4UpgOrder)
			{
				ue.ra3Switch = 2; // UPGNUG_ORDER
				ue.ra3SwitchNew = false;
			}
			binEffects.push_back(std::move(ue));
		}
	}

	for (auto &d : binDelayed)
	{
		const std::string later = name + "_Delay" + std::to_string(d.first);
		if (done.insert("W:" + later).second)
			emitSubWeapon(later, d.second, true);
		BinaryWeaponEffectSpec de;
		de.type = BinaryWeaponEffectSpec::EFF_DELAYED;
		de.durationMs = (uint32_t)d.first;
		de.targetName = later;
		if (r4NugFrames)
		{
			std::vector<int> frames;
			for (const auto &g : binDelayedF)
				if (g.first.first == d.first)
					frames.push_back(g.first.second);
			if (frames.size() == 1)
			{
				de.ra3Frames1 = frames[0];
				binEffects.push_back(std::move(de));
			}
			else if (frames.size() > 1)
			{
				de.ra3Switch = 1; // NUGGET_FRAMES
				de.ra3SwitchNew = false;
				binEffects.push_back(std::move(de));
				for (const int f : frames)
				{
					const std::string split = later + "F" + std::to_string(f);
					binSplitDelays.push_back(std::make_pair(split, binDelayedF[std::make_pair(d.first, f)]));
					BinaryWeaponEffectSpec sde;
					sde.type = BinaryWeaponEffectSpec::EFF_DELAYED;
					sde.durationMs = (uint32_t)d.first;
					sde.ra3Frames1 = f;
					sde.targetName = split;
					sde.ra3Switch = 1; // NUGGET_FRAMES
					sde.ra3SwitchNew = true;
					binEffects.push_back(std::move(sde));
				}
			}
			else
				binEffects.push_back(std::move(de));
		}
		else
			binEffects.push_back(std::move(de));
	}

	for (auto &u : binUpgOrdered)
		if (!u.second.empty() && done.insert("W:" + u.first).second)
			emitSubWeapon(u.first, std::move(u.second), false);
	for (auto &u : binUpgOrderedDelays)
		if (!u.second.empty() && done.insert("W:" + u.first).second)
			emitSubWeapon(u.first, std::move(u.second), true);
	for (auto &u : binSplitDelays)
		if (!u.second.empty() && done.insert("W:" + u.first).second)
			emitSubWeapon(u.first, std::move(u.second), true);

	std::string fireFX;
	if (const Asset *fx = ref(t, "FireFX", "FXList"))
	{
		if (depth == 0)
			fireFX = fxList(*fx);
		else
		{
			BinaryWeaponEffectSpec fxe;
			fxe.type = BinaryWeaponEffectSpec::EFF_FX;
			fxe.targetName = fxList(*fx);
			binEffects.push_back(std::move(fxe));
		}
	}
	if (binEffects.empty())
		res.notes.push_back(std::string(w.name) + ": no effect the engine knows, the weapon does nothing where it hits");

	BinaryWeaponItem item;
	item.name = name;
	item.primaryDamage = damage;
	item.primaryDamageRadius = radius;
	item.attackRange = t.getFloat("AttackRange");
	item.minimumAttackRange = t.getFloat("MinimumAttackRange");
	item.hasAimDelta = true;
	item.acceptableAimDeltaDeg = t.getFloat("AcceptableAimDelta") * 180.0f / kPi;
	const bool rangefinder = (currentGame() == Game::TiberiumWars || currentGame() == Game::KanesWrath) &&
	                         t.getBool("LeechRangeWeapon") && damage <= 0;
	item.hasDamageAndDeathType = true;
	item.damageType = rangefinder ? std::string("UNRESISTABLE") : std::string(damageType(dtype));
	item.deathType = deathType(death);

	float speed = t.getFloat("WeaponSpeed", 99999.0f);
	if (speed <= 0.0f)
		speed = (t.getFloat("MinWeaponSpeed", 99999.0f) + t.getFloat("MaxWeaponSpeed", 99999.0f)) / 2.0f;
	if (const Asset *pr = projectileAsset)
		if (const float own = projectileSpeed(*pr, std::min(std::max(t.getFloat("AttackRange"), 100.0f), 300.0f)))
			speed = own;
	const bool speedOld = GGC_LOGIC_ENV("GGC_RA3_SPEED_OLD") && GGC_LOGIC_ENV("GGC_RA3_SPEED_OLD")[0] == '1';
	const bool instant = ra3Rules && !speedOld && projectileName.empty() && !t.getBool("ProjectileSelf");
	if (instant)
		speed = 99999.0f;
	item.weaponSpeed = speed > 0.0f ? speed : 99999.0f;
	if (t.getBool("ScaleWeaponSpeed") && t.has("MinWeaponSpeed") && !instant)
	{
		item.scaleWeaponSpeed = true;
		item.minWeaponSpeed = t.getFloat("MinWeaponSpeed");
	}
	item.projectileObject = projectileName;
	if (projectileCount > 1 || projectileOffsets)
		item.ra3Projectiles = std::move(allProjectiles);
	item.ra3VetProjectiles = std::move(allVetProjectiles);
	item.projectilesCollideNone = projectilesCollideThemselves;
	item.radiusDamageAffectsMask = affectsMask;

	const bool meleeOld = GGC_LOGIC_ENV("GGC_RA3_MELEE_OLD") && GGC_LOGIC_ENV("GGC_RA3_MELEE_OLD")[0] == '1';
	item.ra3MeleeWeapon = ra3Rules && t.getBool(meleeOld ? "ChaseWeapon" : "MeleeWeapon");
	item.ra3CanFireWhileMoving = ra3Rules && t.getBool("CanFireWhileMoving");
	if (ra3Rules)
	{
		item.hasRA3ReAcquireDetail = true;
		item.ra3ReAcquireDetail = t.getInt("ReAcquireDetailType");
	}
	item.damageDealtAtSelfPosition = t.getBool("DamageDealtAtSelfPosition");
	item.ra3ProjectileSelf = t.getBool("ProjectileSelf");
	item.ra3ScaleRangeByAmmo = ra3Rules && t.getBool("ScaleAttackRangeByAmmoRemaining");
	if (ra3Rules && t.getBool("HitStoredTarget"))
	{
		item.ra3HitStoredTarget = true;
		const TokenObject hf = t.object("HitStoredObjectFilter");
		if (hf.valid())
			item.ra3HitStoredFilter = objectFilter(hf);
	}
	if (t.getFloat("ScatterRadius") > 0.0f)
		item.scatterRadius = t.getFloat("ScatterRadius");
	item.ra3ScatterIndependently = t.getBool("ScatterIndependently");

	if (isUprisingData())
	{
		const char *compatOld = GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD");
		const char *wpnOld = GGC_LOGIC_ENV("GGC_RAU_WEAPON_MISC_OLD");
		if (!(compatOld && compatOld[0] == '1') && !(wpnOld && wpnOld[0] == '1'))
		{
			item.ra3FromUprising = true;
			item.ra3ScatterAlways = t.getBool("ScatterAlways");
			item.ra3ProjectileSelfUsesPathfinder = t.getBool("ProjectileSelf") && t.getBool("ProjectileSelfUsesPathfinder", true);
			item.ra3UpdateBarrelConditions = t.getBool("UpdateBarrelModelConditions");
			if (const Asset *pre = ref(t, "PreAttackWeapon", "WeaponTemplate"))
				item.ra3PreAttackWeapon = weapon(*pre, 1);
		}
	}

	if (ra3Rules)
	{
		for (uint32_t off : t.valueList("IncompatibleAttributeModifier"))
		{
			const Asset *a = t.asset() ? t.asset()->reference(off) : nullptr;
			if (!a && opt.find)
				a = opt.find("AttributeModifier", t.u32At(off));
			if (a)
				item.ra3IncompatibleModifiers.push_back(Sage::modifierName(a->instanceName()));
		}
	}
	if (t.getFloat("HitPercentage", 1.0f) < 1.0f)
	{
		item.hasRA3HitPercentage = true;
		item.ra3HitPercentageFraction = t.getFloat("HitPercentage", 1.0f);
	}
	item.ra3IgnoresContactPoints = t.getBool("IgnoresContactPoints");
	for (const TokenObject &sv : t.list("ScatterRadiusVsType"))
	{
		const TokenObject f = sv.object("Filter");
		bool known = true;
		const std::string need = conditionNames(sv, "RequiredModelConditions", &known);
		if (!known)
			continue;
		std::string conditions;
		for (size_t a = 0, b; a < need.size(); a = b)
		{
			while (a < need.size() && need[a] == ' ')
				++a;
			b = need.find(' ', a);
			if (b == std::string::npos)
				b = need.size();
			if (b > a)
				conditions += " +CONDITION:" + need.substr(a, b - a);
		}
		item.scatterRadiusVsType.push_back(std::make_pair(sv.getFloat("Radius"), (f.valid() ? objectFilter(f) : std::string("ALL")) + conditions));
	}

	auto ms = [&](const char *field, bool longest) -> float
	{
		const TokenObject d = t.object(field);
		return d.valid() ? roundf(d.getFloat(longest ? "MaxSeconds" : "MinSeconds") * 1000.0f) : 0.0f;
	};
	const bool timeOld = GGC_LOGIC_ENV("GGC_RA3_TIME_OLD") && GGC_LOGIC_ENV("GGC_RA3_TIME_OLD")[0] == '1';
	const bool ra3Times = ra3Rules && !timeOld;
	auto frames15 = [&](const char *field, bool longest) -> int
	{
		const TokenObject d = t.object(field);
		const float sec = d.valid() ? d.getFloat(longest ? "MaxSeconds" : "MinSeconds") : 0.0f;
		return sec > 0.0f ? (int)ceilf(15.0f * sec) * (LOGICFRAMES_PER_SECOND / 15) : 0;
	};
	auto msOfFrames = [](int frames) -> float { return (float)((frames * 1000) / LOGICFRAMES_PER_SECOND); };
	const int prefire = t.getInt("PreAttackType");
	const int aimFrames = (frames15("PreAttackDelay", false) + frames15("PreAttackDelay", true)) / 2;
	const float preAttack = ra3Times ? msOfFrames(aimFrames) : roundf((ms("PreAttackDelay", false) + ms("PreAttackDelay", true)) / 2.0f);
	const float aimPerShot = prefire == 0 ? preAttack : 0.0f;
	const float aimPerClip = prefire <= 2 ? preAttack : 0.0f;
	auto span = [&](const char *first, const char *then, bool longest, bool aims) -> float
	{
		if (ra3Times)
			return msOfFrames(frames15(first, longest) + frames15(then, longest) + (aims ? aimFrames : 0));
		return ms(first, longest) + ms(then, longest) + (aims ? preAttack : 0.0f);
	};
	{
		const float firing = ra3Times ? msOfFrames((frames15("FiringDuration", false) + frames15("FiringDuration", true)) / 2)
		                              : roundf((ms("FiringDuration", false) + ms("FiringDuration", true)) / 2.0f);
		if (firing > 0.0f)
			item.ra3FiringDurationMs = (uint32_t)(int)roundf(firing);
	}
	item.delayBetweenShotsMinMs = (uint32_t)std::max(0, (int)roundf(span("FiringDuration", "CoolDownDelayBetweenShots", false, aimPerShot > 0)));
	item.delayBetweenShotsMaxMs = (uint32_t)std::max(0, (int)roundf(span("FiringDuration", "CoolDownDelayBetweenShots", true, aimPerShot > 0)));
	const int clip = t.getInt("ClipSize");
	if (clip > 0)
	{
		item.clipSize = clip;
		item.clipReloadMinMs = (uint32_t)std::max(0, (int)roundf(span("FiringDuration", "ClipReloadTime", false, aimPerClip > 0)));
		item.clipReloadMaxMs = (uint32_t)std::max(0, (int)roundf(span("FiringDuration", "ClipReloadTime", true, aimPerClip > 0)));
		const int reloadType = t.getInt("AutoReloadsClip");
		item.autoReloadsClip = (reloadType >= 0 && reloadType < 3) ? reloadType : 0;
	}
	const bool weaponTimeOld = GGC_LOGIC_ENV("GGC_RA3_WEAPONTIME_OLD") && GGC_LOGIC_ENV("GGC_RA3_WEAPONTIME_OLD")[0] == '1';
	const bool segments = ra3Times && !weaponTimeOld;
	if (segments)
	{
		auto orig = [&](const char *field, bool longest) -> int
		{
			const TokenObject d = t.object(field);
			const float sec = d.valid() ? d.getFloat(longest ? "MaxSeconds" : "MinSeconds") : 0.0f;
			return sec > 0.0f ? (int)ceilf(15.0f * sec) : 0;
		};
		static const char *const kTimeFields[4] = {"FiringDuration", "CoolDownDelayBetweenShots", "ClipReloadTime", "PreAttackDelay"};
		item.hasRA3Times = true;
		for (int ti = 0; ti < 4; ++ti)
		{
			item.ra3Times[ti][0] = orig(kTimeFields[ti], false);
			item.ra3Times[ti][1] = orig(kTimeFields[ti], true);
		}
	}
	if (preAttack > 0.0f)
	{
		item.preAttackDelayMs = (uint32_t)(int)roundf(preAttack);
		if (!segments)
			item.preAttackType = 1; // PREFIRE_PER_ATTACK
		else
		{
			item.preAttackType = (prefire == 0) ? 0 : (prefire <= 2 ? 2 : 1);
			if (prefire == 3 || prefire == 4)
				item.ra3PreAttackPer = prefire;
		}
	}
	item.ra3FinishAttackOnceStarted = ra3Rules && t.getBool("FinishAttackOnceStarted");
	item.ra3AttackNeedsLineOfSight = ra3Rules && t.flagNamed("Flags", "ATTACK_NEEDS_LINE_OF_SIGHT");
	const std::vector<uint32_t> wFlags = ra3Rules ? t.getFlags("Flags", 1) : std::vector<uint32_t>();
	item.ra3LineOfSightFlag = ra3Rules && flagSet(wFlags, 4);
	item.ra3IgnoreWallRelationship = ra3Rules && flagSet(wFlags, 10);
	item.ra3HoldDuringReload = ra3Rules && t.getBool("HoldDuringReload");
	item.ra3ForceEmptyEntireClip = ra3Rules && flagSet(wFlags, 9);
	item.ra3ReloadWhenAttackStops = ra3Rules && flagSet(wFlags, 5);
	item.ra3NotAttractedByMagnets = ra3Rules && flagSet(wFlags, 7);
	item.ra3SyncAmmoOnActivate = ra3Rules && flagSet(wFlags, 1);
	item.ra3CapableOfFollowingWaypoints = ra3Rules && t.getBool("CapableOfFollowingWaypoints");
	item.ra3ChaseWeapon = ra3Rules && t.getBool("ChaseWeapon");
	item.ra3InstantLoadClip = ra3Rules && t.getBool("InstantLoadClipOnActivate");
	if (ra3Rules)
	{
		item.ra3RangeBonusMinHeight = t.getFloat("RangeBonusMinHeight");
		item.ra3RangeBonus = t.getFloat("RangeBonus");
		item.ra3RangeBonusPerFoot = t.getFloat("RangeBonusPerFoot");
		item.ra3RestrictedHeightRange = t.getFloat("RestrictedHeightRange");
		item.ra3UseCenterForRangeCheck = t.getBool("UseCenterForRangeCheck");
		item.ra3ContactWeapon = t.getBool("ContactWeapon");
	}
	item.hasAntiMask = true;
	item.antiMask = mainAntiMask;
	item.forbiddenAntiMask = mainForbiddenAntiMask;
	if (const Asset *fire = t.getRef("FireSound"))
		item.fireSound = fire->instanceName();
	if (const Asset *clipSnd = t.getRef("FireSoundPerClip"))
		item.ra3FireSoundPerClip = clipSnd->instanceName();
	if (const Asset *loop = t.getRef("FiringLoopSound"))
	{
		item.ra3FiringLoopSound = loop->instanceName();
		if (!t.getBool("FiringLoopSoundContinuesDuringReload", true))
			item.ra3FiringLoopSoundStopsOnReload = true;
	}
	item.fireFX = fireFX;
	item.effects = std::move(binEffects);
	if (ra3Rules)
	{
		item.ra3NuggetsGiven = true;
		item.nuggetChecks = std::move(binNuggetChecks);
	}
	res.binaryWeapons.push_back(std::move(item));
	return name;
}

// A RA3 weapon keeps its firing (range, aim, delays, clip, speed, projectile) and describes
// what it does where it hits with Effect blocks (GameLogic/WeaponEffect.h), one per nugget.
std::string Importer::weapon(const Asset &w, int depth)
{
	if (opt.directBinaryTemplates)
		return weaponBinary(w, depth);
	const std::string name = opt.prefix + w.instanceName();
	if (done.count("W:" + name) || depth > 4)
		return name;
	done.insert("W:" + name);
	if (opt.knowsWeapon && opt.knowsWeapon(name.c_str()))
		return name;
	const TokenObject t = TokenObject::root(w);
	float damage = 0, radius = 0;
	int dtype = -1, death = 1;
	damageOf(w, damage, radius, dtype, death, 0);   // the direct damage, for the AI's estimates
	// (2026-10-30, test6) Red Alert 3, Uprising: a SpecialPowerNugget whose power picks its targets by an ObjectFilter
	// (Flags NEEDS_OBJECT_FILTER: the disguises, the spy's and the Sudden transport's): its shooter uses that power at
	// what it hits (the original's spy told to attack, or force attack, an infantryman, his own side's too, looks like
	// him). GGC_RA3_DISGUISE_NUGGET_OLD=1: not (the weapon did nothing)
	const bool disguiseNuggetOld = GGC_LOGIC_ENV("GGC_RA3_DISGUISE_NUGGET_OLD") && GGC_LOGIC_ENV("GGC_RA3_DISGUISE_NUGGET_OLD")[0] == '1';
	auto filteredPower = [&](const TokenObject &n)
	{
		if (disguiseNuggetOld || !n.isType("SpecialPowerNugget") ||
		    !(currentGame() == Game::RedAlert3 || currentGame() == Game::Uprising))
			return false;
		const Asset *spa = ref(n, "SpecialPowerTemplate", "SpecialPowerTemplate");
		return spa && spa->data && TokenObject::root(*spa).flagNamed("Flags", "NEEDS_OBJECT_FILTER");
	};
	// (R5.4) a weapon whose damage comes from what it makes (the Athena cannon's beam): the weapon its AI hint names.
	// Not for the others with a hint (Natasha's laser for her bombing run, an ability: with the bombing run's
	// damage the engine would choose it over her rifle)
	if (damage <= 0)
	{
		bool makes = false;
		for (const TokenObject &n : t.list("Nuggets"))
			makes |= n.isType("WeaponOCLNugget");
		if (makes)
			if (const Asset *hint = ref(t.object("WeaponAiHintInfo"), "UseAsWarheadForDamageCalculations", "WeaponTemplate"))
				damageOf(*hint, damage, radius, dtype, death, 1);
		// (R5.9) one that attaches its shooter (the terror drone's leap): some damage for the AI's estimate, which
		// would not use it with none. (R5.10) Likewise the harpoon's, the molotov's in a garrison, and a part of the
		// full health (Yuriko's psychic crush, 4%: as of a 1000 one)
		const bool zeroOld = GGC_LOGIC_ENV("GGC_RA3_ZERO_DAMAGE_OLD") && GGC_LOGIC_ENV("GGC_RA3_ZERO_DAMAGE_OLD")[0] == '1';
		const bool ra3Holds = !zeroOld && (currentGame() == Game::RedAlert3 || currentGame() == Game::Uprising);
		const bool hinted = ref(t.object("WeaponAiHintInfo"), "UseAsWarheadForDamageCalculations", "WeaponTemplate") != nullptr;
		for (const TokenObject &n : t.list("Nuggets"))
		{
			if (n.isType("AttachNugget"))
				damage = std::max(damage, 1.0f);
			else if (n.isType("GrapplingHookNugget") || n.isType("DamageContainedNugget"))
				damage = std::max(damage, std::max(n.getFloat("Damage"), 1.0f));
			else if (n.isType("StripMaxHealthPercentNugget"))
				damage = std::max(damage, n.getFloat("AmountToStrip", 0.5f) * 1000.0f);
			// (2026-10-29) Red Alert 3, Uprising: one that holds what it hits (the Terror Drone's stasis ray, the Rocket
			// Angel's lockdown): the original attacks with it (its nugget is an ATTACK one, R11.2 (4)); the engine needs
			// some damage for its estimate (Weapon::estimateWeaponDamage, WeaponSet::getAbleToUseWeaponAgainstTarget).
			// Likewise one whose harm is a power it calls (Natasha's laser for her bombing run: SpecialPowerNugget, its
			// WeaponAiHintInfo names the bombing run's warhead). GGC_RA3_ZERO_DAMAGE_OLD=1: as before
			else if (ra3Holds && (n.isType("ParalyzeNugget") || (n.isType("SpecialPowerNugget") && (hinted || filteredPower(n)))))
				damage = std::max(damage, 1.0f);
			else if (n.isType("ActivateLinearDamageNugget") || n.isType("ActivateCircularDamageNugget") ||
					 n.isType("SecondaryDamageNugget") ||
			// (E265M 12-16) the Uprising merge's three nuggets: Uprising's weapons only (Red Alert 3's as before the merge: its
			// shrink ray and prism link keep PrimaryDamage 0)
					 (currentGame() == Game::Uprising && (n.isType("ActivateLaserNugget") ||
					  n.isType("ActivateStreamNugget") || n.isType("SlavesAttackNugget"))))
				damage = std::max(damage, 1.0f);
			// (multi-game 1.3.17b) Command & Conquer 3's, Kane's Wrath's power at what it hits (the SpecialPower effect), when the
			// power names its targets (its template's ObjectFilter: the Mastermind's mind control, the commandos' satchel
			// charges; not yet the beam cannons' BeamSpecialAbilityUpdate)
			else if (n.isType("SpecialPowerNugget") && structuredGame(currentGame()) &&
			         !powerFilter(refId(n, "SpecialPowerTemplate", "SpecialPowerTemplate")).empty())
				damage = std::max(damage, 1.0f);
			// (R6.6) one that makes what attacks its target (the Aircraft carrier's drones: their missiles do the harm)
			else if (n.isType("WeaponOCLNugget"))
			{
				bool atTarget = false;
				OclOrders orders;
				if (const Asset *o = ref(n, "WeaponOCL", "ObjectCreationList"))
					if (!ocl(*o, atTarget, &orders).empty() && orders.attack)
						damage = std::max(damage, 1.0f);
			}
			// (R5.10) one of a toggle's that only marks what it hits (the Guardian tank's target painter, the Hydrofoil's
			// weapon scrambler: RequiredFiringObjectStatus)
			else if (n.isType("AttributeModifierNugget") && t.has("RequiredFiringObjectStatus"))
				damage = std::max(damage, 1.0f);
			// (R5.10) one whose projectile's warhead makes what does the harm (the flak trooper's magnetic bomb: a
			// SovietMagneticBomb that sticks to the vehicle and goes off)
			else if (n.isType("ProjectileNugget"))
			{
				// (2026-10-31, test5) or attaches its shooter (the Burst Drone's: its warhead's AttachNugget; with none the
				// engine never attacks with it: WeaponSet::getAbleToAttackSpecificObject's INVALID_SHOT, the drone told to
				// attack a vehicle flew up to it and stopped; the original's f6442 sticks on). GGC_RA3_WARHEAD_ATTACH_OLD=1: not
				const bool warheadAttachOld = GGC_LOGIC_ENV("GGC_RA3_WARHEAD_ATTACH_OLD") && GGC_LOGIC_ENV("GGC_RA3_WARHEAD_ATTACH_OLD")[0] == '1';
				if (const Asset *wh = ref(n, "WarheadTemplate", "WeaponTemplate"))
					for (const TokenObject &m : TokenObject::root(*wh).list("Nuggets"))
						if (m.isType("WeaponOCLNugget") || (m.isType("AttachNugget") && !warheadAttachOld))
							damage = std::max(damage, 1.0f);
				// (R5.11) one whose projectile does the harm when it dies (the V4's MIRV rocket: its FireWeaponWhenDead's
				// rockets): that weapon's damage
				if (const Asset *pr = ref(n, "ProjectileTemplate", "GameObject"))
					for (const TokenObject &m : TokenObject::root(*pr).list("Behaviors"))
						if (m.isType("FireWeaponWhenDeadBehavior"))
							if (const Asset *dw = ref(m, "DeathWeapon", "WeaponTemplate"))
							{
								float dd = 0, dr = 0;
								int dt = -1, de = 1;
								damageOf(*dw, dd, dr, dt, de, 1);
								damage = std::max(damage, std::max(dd, 1.0f));
							}
			}
		}
	}

	std::string effects, projectileName;
	const Asset *projectileAsset = nullptr;
	// (R5.10) every ProjectileNugget's projectile and AttackOffset (RA3Projectile lines, for a weapon of several or of
	// offsets: the Naginata's torpedo spread); the warheads they share go once; whether one goes off by running into
	// things itself (its FireWeaponCollide: then the weapon's projectiles do not, ProjectileCollidesWith NONE)
	std::string ra3Projectiles, warheadsDone;
	int projectileCount = 0;
	bool projectileOffsets = false, projectilesCollideThemselves = false;
	std::map<int, std::string> delayed;     // DelayTimeSeconds (ms) -> the effects that come that much later
	// (R6.7 (6)) a nugget that needs an upgrade (RequiredUpgrade: the protocols' weapon upgrades): its effects go into a
	// weapon of their own, run by the Upgraded effect when the shooter or its player has one of the upgrades; one an
	// upgrade forbids: always. The nugget is read as any other into empty effects, which go there before the next one
	std::map<std::string, std::string> upgraded;   // the upgrades (names) -> their effects
	std::string upgradeNames, savedEffects;
	std::map<int, std::string> savedDelayed;
	// OpenCNC (rules 4, E204 12-08, the damage leftovers 8f-1) what the new ways read, written only when that switch is not 1 (=1: this
	// weapon as before, byte for byte). Red Alert 3, Uprising. NUGGET_FRAMES: the delays', the paralyses' and the DOTs' frames;
	// UPGNUG_ORDER: a nugget needing an upgrade run where it is in the list (75A5D0), its delay kept; VET_PROJECTILE: the veteran
	// projectiles; NUGGET_TESTTYPE: AttributeModifier's / FireOnObjects' PartitionFilterTestType; POWER_NUGGET: a SpecialPowerNugget
	// of the shooter's own power
	const bool r4Weapon = currentGame() == Game::RedAlert3 || currentGame() == Game::Uprising;
	const bool r4NugFrames = r4Weapon && !(GGC_LOGIC_ENV("GGC_RA3_NUGGET_FRAMES_OLD") && GGC_LOGIC_ENV("GGC_RA3_NUGGET_FRAMES_OLD")[0] == '1');
	const bool r4UpgOrder = r4Weapon && !(GGC_LOGIC_ENV("GGC_RA3_UPGNUG_ORDER_OLD") && GGC_LOGIC_ENV("GGC_RA3_UPGNUG_ORDER_OLD")[0] == '1');
	const bool r4VetProj = r4Weapon && !(GGC_LOGIC_ENV("GGC_RA3_VET_PROJECTILE_OLD") && GGC_LOGIC_ENV("GGC_RA3_VET_PROJECTILE_OLD")[0] == '1');
	const bool r4TestType = r4Weapon && !(GGC_LOGIC_ENV("GGC_RA3_NUGGET_TESTTYPE_OLD") && GGC_LOGIC_ENV("GGC_RA3_NUGGET_TESTTYPE_OLD")[0] == '1');
	const bool r4PowerNugget = r4Weapon && !(GGC_LOGIC_ENV("GGC_RA3_POWER_NUGGET_OLD") && GGC_LOGIC_ENV("GGC_RA3_POWER_NUGGET_OLD")[0] == '1');
	const bool r4DelayF = r4NugFrames || r4UpgOrder;
	std::map<std::pair<int, int>, std::string> delayedF, savedDelayedF;	// (r4DelayF) the delayed effects by (ms, the original's frames)
	std::vector<std::pair<std::string, std::string> > upgOrdered, upgOrderedDelays, ra3SplitDelays;	// weapons to write: name, effects
	int upgOrderedCount = 0;
	std::string ra3VetLines;	// (VET_PROJECTILE) RA3VetProjectile lines
	auto flushUpgraded = [&]()
	{
		if (upgradeNames.empty())
			return;
		std::string got = effects;
		for (const auto &d : delayed)
			got += d.second;   // (their DelayTimeSeconds: at once, not yet later)
		upgraded[upgradeNames] += got;
		// OpenCNC (rules 4, E204 12-08, 8f-1: UPGNUG_ORDER; NUG-9 / P10B-5, 75A5D0 E1) its own weapon too (_UpgO<n>), its delays kept as
		// Delayed effects of its own (the harpoon crush's 1 s), run by an Upgraded effect where the nugget is (RA3Switch NEW)
		if (r4UpgOrder)
		{
			const std::string own = name + "_UpgO" + std::to_string(++upgOrderedCount);
			std::string body = effects;
			for (const auto &d : delayedF)
			{
				const std::string later = own + "_Delay" + std::to_string(d.first.first) + "F" + std::to_string(d.first.second);
				upgOrderedDelays.push_back(std::make_pair(later, d.second));
				body += "  Effect = Delayed\n    Delay = " + std::to_string(d.first.first) + "\n" +
						(r4NugFrames ? "    RA3DelayFrames = " + std::to_string(d.first.second) + "\n" : std::string()) +
						"    Weapon = " + later + "\n  End\n";
			}
			if (!body.empty())
			{
				upgOrdered.push_back(std::make_pair(own, body));
				savedEffects += "  Effect = Upgraded\n    Upgrade =" + upgradeNames + "\n    Weapon = " + own + "\n    RA3Switch = UPGNUG_ORDER NEW\n  End\n";
			}
		}
		effects.swap(savedEffects);
		delayed.swap(savedDelayed);
		savedEffects.clear();
		savedDelayed.clear();
		delayedF.swap(savedDelayedF);	// OpenCNC (rules 4, E204 12-08, 8f-1) the outer ones back
		savedDelayedF.clear();
		upgradeNames.clear();
	};
	// (R11.2 (4)) Red Alert 3, Uprising: every nugget as the original checks them to choose targets (WeaponEffect.h,
	// WeaponNuggetCheck): its kind, its upgrades and filter, a damage nugget's damage, a projectile's warhead
	const bool ra3Rules = currentGame() == Game::RedAlert3 || currentGame() == Game::Uprising;
	std::string nuggetChecks;
	// (2026-10-29) Red Alert 3, Uprising: a SpecialPowerNugget of a weapon whose AI hint names a warhead (Natasha's laser:
	// the bombing run's) calls that power at what it hits, as Command & Conquer 3's (SpecialPower: her OCLSpecialPower's
	// bombers); the others not yet (the disguises, the target painter: their powers are other modules').
	// GGC_RA3_ZERO_DAMAGE_OLD=1: none
	const bool powerNuggetsOld = GGC_LOGIC_ENV("GGC_RA3_ZERO_DAMAGE_OLD") && GGC_LOGIC_ENV("GGC_RA3_ZERO_DAMAGE_OLD")[0] == '1';
	const bool hintedPower = ra3Rules && !powerNuggetsOld &&
	                         ref(t.object("WeaponAiHintInfo"), "UseAsWarheadForDamageCalculations", "WeaponTemplate") != nullptr;
	auto powerOfHint = [&](const TokenObject &) { return hintedPower; };
	// (rules 4, XSD fixes package 1, M-14) a nugget an upgrade forbids (its ForbiddenUpgrade: 11 in Red Alert 3's data, High
	// Technology, Enhanced Kamikaze, the heroic Athena's beam, Crush Puppies): each of its effects gets "RA3ForbiddenUpgrade =
	// <upgrades>" (WeaponEffect.h), and WeaponTemplate::applyEffects skips it under rules 4 when the shooter or its player has one
	// (the nugget that needs the upgrade, an Upgraded effect, runs instead). A key of its own in the effect's block: nothing
	// else written changes (the upgrades are named, not defined here: their order, so their bits, stay). The effects are marked
	// once the nugget is read (what it added to effects / delayed); Red Alert 3 and Uprising only.
	// STAND-IN (until M-47): not when the upgrade's own nugget has no effect yet (LeechPercentMaxHealthDamageNugget: Crush
	// Puppies' SovietCrushWeapon, SovietHarpoonCrushWeapon), else a crush would kill nothing
	std::set<uint32_t> forbidHeld;
	for (const TokenObject &n : t.list("Nuggets"))
		if (n.isType("LeechPercentMaxHealthDamageNugget"))
			for (uint32_t off : n.valueList("RequiredUpgrade"))
				if (const uint32_t u = refIdAt(n, off, "UpgradeTemplate"))
					forbidHeld.insert(u);
	std::string forbidNames;
	bool forbidLeech = false;	// (rules 4, E154 12-05, the package 10 B2: NUG-3) its forbidding upgrade is a leech nugget's
	size_t forbidFrom = 0;
	std::map<int, size_t> forbidDelayedFrom;
	std::map<std::pair<int, int>, size_t> forbidDelayedFFrom;	// OpenCNC (rules 4, E204 12-08, 8f-1) the same for delayedF
	auto startForbidden = [&](const TokenObject &n)
	{
		forbidLeech = false;
		forbidNames.clear();
		forbidDelayedFrom.clear();
		forbidDelayedFFrom.clear();	// OpenCNC (rules 4, E204 12-08, 8f-1)
		if (!ra3Rules)
			return;
		bool held = false;
		for (uint32_t off : n.valueList("ForbiddenUpgrade"))
			if (const uint32_t u = refIdAt(n, off, "UpgradeTemplate"))
			{
				held |= forbidHeld.count(u) != 0;
				const Asset *ua = opt.find ? opt.find("UpgradeTemplate", u) : nullptr;
				forbidNames += " " + opt.prefix + (ua ? std::string(ua->instanceName()) : "Upgrade_" + hex(u).substr(1));
			}
		// OpenCNC (rules 4, E154 12-05, the package 10 B2: NUG-3 / M-47) marked as the others, with RA3ForbiddenLeechHeld: it runs all the
		// same while GGC_RA3_LEECHCRUSH_OLD=1 (the M-14 STAND-IN before: not kept, the leech nugget having no effect)
		forbidLeech = held && !forbidNames.empty();
		forbidFrom = effects.size();
		for (const auto &d : delayed)
			forbidDelayedFrom[d.first] = d.second.size();
		for (const auto &d : delayedF)	// OpenCNC (rules 4, E204 12-08, 8f-1)
			forbidDelayedFFrom[d.first] = d.second.size();
	};
	auto markForbidden = [&]()
	{
		if (forbidNames.empty())
			return;
		const std::string line = "    RA3ForbiddenUpgrade =" + forbidNames + "\n" +
								 (forbidLeech ? "    RA3ForbiddenLeechHeld = Yes\n" : "");	// (rules 4, E154 12-05, B2)
		int marked = 0;
		auto mark = [&](std::string &text, size_t from)
		{
			static const std::string head = "  Effect = ";
			size_t at = text.find(head, std::min(from, text.size()));
			while (at != std::string::npos)
			{
				const size_t eol = text.find('\n', at);
				if (eol == std::string::npos)
					break;
				if (at == 0 || text[at - 1] == '\n')
				{
					text.insert(eol + 1, line);
					++marked;
					at = text.find(head, eol + 1 + line.size());
				}
				else
					at = text.find(head, eol + 1);
			}
		};
		mark(effects, forbidFrom);
		for (auto &d : delayed)
		{
			const auto f = forbidDelayedFrom.find(d.first);
			mark(d.second, f == forbidDelayedFrom.end() ? 0 : f->second);
		}
		for (auto &d : delayedF)	// OpenCNC (rules 4, E204 12-08, 8f-1) the same effects by their frames
		{
			const auto f = forbidDelayedFFrom.find(d.first);
			mark(d.second, f == forbidDelayedFFrom.end() ? 0 : f->second);
		}
		if (marked == 0)
			res.notes.push_back(std::string(w.name) + ": a nugget's ForbiddenUpgrade" + forbidNames + ": no effect to mark");
		forbidNames.clear();
		forbidDelayedFrom.clear();
		forbidDelayedFFrom.clear();	// OpenCNC (rules 4, E204 12-08, 8f-1)
	};
	for (const TokenObject &n : t.list("Nuggets"))
	{
		if (ra3Rules)
		{
			const char *kind = "ATTACK";
			if (n.isType("TintObjectsNugget") || n.isType("InformTargetNugget"))
				kind = "NOT_ATTACK";
			else if (n.isType("LuaEventNugget"))
				kind = "ALWAYS";
			else if (n.isType("DamageNugget") || n.isType("LineDamageNugget") || n.isType("LeechHealthDamageNugget") ||
			         n.isType("DOTNugget") || n.isType("FireOnObjectsNugget") || n.isType("LeechPercentMaxHealthDamageNugget") ||
			         n.isType("GrapplingHookNugget") || n.isType("DamageAndSpawnNugget"))
				kind = "DAMAGE";
			else if (n.isType("ProjectileNugget"))
				kind = "PROJECTILE";
			else if (n.isType("DamageContainedNugget"))
				kind = "CONTAINED";
			std::string c = std::string("  RA3Nugget = ") + kind + "\n";
			if (!n.list("RequiredUpgrade").empty() || !n.valueList("RequiredUpgrade").empty())
			{
				std::string names;
				for (uint32_t off : n.valueList("RequiredUpgrade"))
					if (const uint32_t u = refIdAt(n, off, "UpgradeTemplate"))
						names += " " + upgrade(u);
				// (one we cannot name: never)
				c += "    Upgrade =" + (names.empty() ? std::string(" RA3_NO_SUCH_UPGRADE") : names) + "\n";
			}
			const std::string f = nuggetFilter(n);
			if (!f.empty())
				c += "    Filter = " + f + "\n";
			if (strcmp(kind, "DAMAGE") == 0)
			{
				c += "    Amount = " + num(n.getFloat("Damage")) + "\n";
				c += std::string("    DamageType = ") + damageType(n.getInt("DamageType")) + "\n";
				for (const TokenObject &sd : n.list("DamageScalarDetails"))
				{
					if (!sd.list("RequiredUpgrade").empty() || !sd.valueList("RequiredUpgrade").empty())
						continue;   // (no upgrades yet, as the Damage effect)
					const TokenObject sf = sd.object("Filter");
					c += "    Scalar = " + num(sd.getFloat("Scalar", 1) * 100) + "% " + (sf.valid() ? objectFilter(sf) : std::string("ALL")) + "\n";
				}
			}
			else if (strcmp(kind, "PROJECTILE") == 0)
			{
				if (const Asset *wh = ref(n, "WarheadTemplate", "WeaponTemplate"))
					c += "    Warhead = " + weapon(*wh, depth + 1) + "\n";
			}
			else if (strcmp(kind, "CONTAINED") == 0)
			{
				const TokenObject inside = n.object("DamageObjectFilter");
				if (inside.valid())
				{
					const std::string in = objectFilter(inside);
					if (!in.empty())
						c += "    Inside = " + in + "\n";
				}
			}
			nuggetChecks += c + "  End\n";
		}
		markForbidden();	// (XSD fixes package 1, M-14) the nugget before's effects
		flushUpgraded();
		if (!n.list("RequiredUpgrade").empty() || !n.valueList("RequiredUpgrade").empty())
		{
			std::string names;
			for (uint32_t off : n.valueList("RequiredUpgrade"))
				if (const uint32_t u = refIdAt(n, off, "UpgradeTemplate"))
					names += " " + upgrade(u);
			if (names.empty())
			{
				res.skipped.push_back(std::string(w.name) + ": " + moduleName(n.type()) + " (needs an upgrade)");
				continue;
			}
			upgradeNames = names;
			savedEffects.swap(effects);
			savedDelayed.swap(delayed);
			savedDelayedF.swap(delayedF);	// OpenCNC (rules 4, E204 12-08, 8f-1)
		}
		startForbidden(n);	// (XSD fixes package 1, M-14) its effects from here on
		// the nugget's SpecialObjectFilter, with its ForbiddenTargetObjectStatus
		const std::string filter = nuggetFilter(n);
		const std::string filterLine = filter.empty() ? std::string() : "    Filter = " + filter + "\n";
		// ForbiddenTargetModelCondition: those already thrown down (STUNNED...) for the Shock effect; others not yet
		bool skipStunned = false;
		{
			const std::vector<uint32_t> forbid = n.getFlags("ForbiddenTargetModelCondition", ModelConditionWords);
			for (const EnumName *e = ModelConditionNames; e->name; ++e)
				if (flagSet(forbid, e->value))
				{
					if (strncmp(e->name, "STUNNED", 7) == 0 && n.isType("MetaImpactNugget"))
						skipStunned = true;
					else
						res.notes.push_back(std::string(w.name) + ": " + moduleName(n.type()) + " ForbiddenTargetModelCondition " + e->name + " (not yet)");
				}
		}
		// (rules 4, E154 12-05, the package 10 B2: NUG-3) and Crush Puppies' LeechPercentMaxHealthDamageNugget (RA3LeechCrush)
		if (n.isType("DamageNugget") || n.isType("LineDamageNugget") || n.isType("LeechHealthDamageNugget") ||
			n.isType("LeechPercentMaxHealthDamageNugget"))
		{
			// (R5.4) DamageTaperOff is the damage at the edge of the radius; MinRadius, DamageArc, the nugget's
			// filter and its DamageScalarDetails; DelayTimeSeconds: in a weapon of its own that the Delayed
			// effect runs later. LineDamageNugget: the damage along a line from the shooter (LineWidth wide)
			const bool line = n.isType("LineDamageNugget");
			std::string e = line ? "  Effect = LineDamage\n" : "  Effect = Damage\n";
			e += "    Amount = " + num(n.getFloat("Damage")) + "\n";
			e += "    Radius = " + num(n.getFloat("Radius")) + "\n";
			if (line)
			{
				e += "    Width = " + num(n.getFloat("LineWidth")) + "\n";
				if (n.getBool("UseDynamicLineLength"))
					e += "    Dynamic = Yes\n";
				if (n.getFloat("OverShootDistance") != 0)
					e += "    OverShoot = " + num(n.getFloat("OverShootDistance")) + "\n";
				if (n.getFloat("OffsetAngle") != 0)
					e += "    OffsetAngle = " + num(n.getFloat("OffsetAngle") * 180.0f / kPi) + "\n";
				if (n.getFloat("LineLengthLeadIn") != 0)
					e += "    LeadIn = " + num(n.getFloat("LineLengthLeadIn")) + "\n";
				if (n.getFloat("LineLengthLeadOut") != 0)
					e += "    LeadOut = " + num(n.getFloat("LineLengthLeadOut")) + "\n";
				// (rules 4, e13_dmgc; IDA round 31 C p1 4.1) its PartitionFilterTestType (the base nugget's; default 4)
				if (n.has("PartitionFilterTestType"))
					e += "    TestType = " + std::to_string(n.getInt("PartitionFilterTestType", 4)) + "\n";
			}
			else
			{
				if (n.getFloat("MinRadius") > 0)
					e += "    MinRadius = " + num(n.getFloat("MinRadius")) + "\n";
				e += "    TaperOff = " + num(n.getFloat("DamageTaperOff", -1)) + "\n";
				if (n.has("DamageArc") && n.getFloat("DamageArc", 2 * kPi) < 2 * kPi - 0.001f)
				{
					e += "    Arc = " + num(n.getFloat("DamageArc") * 180.0f / kPi) + "\n";
					if (n.getBool("DamageArcInverted"))
						e += "    ArcInverted = Yes\n";
				}
				// (rules 4, IDA round 29 C 29.3.1, E1 + E2: 468AA0 +4, 483DC0 +108) how its blast measures whom it reaches
				// (PartitionFilterTestType, the base nugget's; the schema's default EXTENTS_3D, 4) and the statuses it never
				// reaches (InvalidTargetStatus, 7 words; the schema's default INSIDE_GARRISON UNATTACKABLE UNDER_IRON_CURTAIN)
				if (n.has("PartitionFilterTestType"))
					e += "    TestType = " + std::to_string(n.getInt("PartitionFilterTestType", 4)) + "\n";
				std::string invalid = "ALL";
				if (n.has("InvalidTargetStatus"))
				{
					const std::vector<uint32_t> st = n.getFlags("InvalidTargetStatus", ObjectStatusWords);
					for (const EnumName *en = ObjectStatusNames; en->name; ++en)
						if (flagSet(st, en->value))
							invalid += std::string(" -STATUS:") + en->name;
				}
				else
					invalid += " -STATUS:INSIDE_GARRISON -STATUS:UNATTACKABLE -STATUS:UNDER_IRON_CURTAIN";
				e += "    InvalidStatus = " + invalid + "\n";
			}
			// (rules 4, e13_dmgc; IDA round 31 C p2 6, E1: 483DC0 +56 / +60) DamageMaxHeight / DamageMaxHeightAboveTerrain (-1: none)
			if (n.has("DamageMaxHeight") && n.getFloat("DamageMaxHeight", -1) != -1)
				e += "    MaxHeight = " + num(n.getFloat("DamageMaxHeight", -1)) + "\n";
			if (n.has("DamageMaxHeightAboveTerrain") && n.getFloat("DamageMaxHeightAboveTerrain", -1) != -1)
				e += "    MaxHeightAboveTerrain = " + num(n.getFloat("DamageMaxHeightAboveTerrain", -1)) + "\n";
			e += std::string("    DamageType = ") + damageType(n.getInt("DamageType")) + "\n";
			e += std::string("    DeathType = ") + deathType(n.getInt("DeathType", 1)) + "\n";
			// (R10.16) the effects the victim's DamageFX has for it (ActiveBody::doDamageFX); Red Alert 3's enumeration's value
			e += "    DamageFXType = " + std::to_string(n.getInt("DamageFXType")) + "\n";
			e += filterLine;
			// (R5.10) the Hammer tank's leech beam: the shooter heals by what it takes away, and hears of what it kills
			if (n.isType("LeechHealthDamageNugget"))
				e += "    HealShooter = " + num(n.getFloat("PercentDamageToHeal", 1) * 100) + "%\n";
			// OpenCNC (rules 4, E154 12-05, the package 10 B2: NUG-3 / M-47; 7BEEB0, E1) Crush Puppies' crush: the damage as a DamageNugget's,
			// then the shooter healed by the victim's full health times PercentMaxHealthToTake; only under GGC_RA3_LEECHCRUSH_OLD's new way
			// (RA3LeechCrush: with =1 the effect does nothing, the nugget was not read). STAND-IN: in the upgrade's weapon its
			// DelayTimeSeconds (the harpoon's 1 s) comes at once, as every upgraded nugget's (flushUpgraded)
			if (n.isType("LeechPercentMaxHealthDamageNugget"))
				e += "    RA3HealShooterMaxHealth = " + num(n.getFloat("PercentMaxHealthToTake", 0) * 100) + "%\n    RA3LeechCrush = Yes\n";
			if (n.getBool("NotifyOwnerOnVictimDeath"))
				e += "    NotifyOnKill = Yes\n";
			// (R5.13) it kills the shooter, nothing else (the Burst drone's self destruction, 3 s after: DelayTimeSeconds)
			if (n.getBool("OnlyKillOwnerWhenTriggered"))
				e += "    KillShooter = Yes\n";
			// (rules 4, round 26 D S-8, E1: 483DC0 +151, default false; E2: AssetTypeWeaponTemplate.xsd 335) its blast hurts
			// a bridge's parts too
			if (n.getBool("RadiusAffectsBridges"))
				e += "    RadiusAffectsBridges = Yes\n";
			// (rules 4, R40D-11; r40 D-cont 5, E1: 75B330 reads the nugget's +0x96, ForceFXPositionToVictim by the XSD's order, E0)
			// another victim of its blast hit at its own position (WeaponEffect's DamageEffect)
			if (n.getBool("ForceFXPositionToVictim"))
				e += "    ForceFXPosition = Yes\n";
			for (const TokenObject &sd : n.list("DamageScalarDetails"))
			{
				if (!sd.list("RequiredUpgrade").empty() || !sd.valueList("RequiredUpgrade").empty())
					continue;   // (no upgrades yet)
				const TokenObject f = sd.object("Filter");
				e += "    Scalar = " + num(sd.getFloat("Scalar", 1) * 100) + "% " + (f.valid() ? objectFilter(f) : std::string("ALL")) + "\n";
				// OpenCNC (rules 4, E153 12-05, package 9B: ARP-8 / R42B-26) the Scalar as the data holds it (n x 0.01f), for the one above (GGC_RA3_RAWPCT_SCALAR_OLD)
				e += "    RA3ScalarRaw = " + rawNum(sd.getFloat("Scalar", 1)) + "\n";
			}
			e += "  End\n";
			const int delayMs = (int)roundf(n.getFloat("DelayTimeSeconds") * 1000);
			if (r4DelayF && delayMs > 0)	// OpenCNC (rules 4, E204 12-08, 8f-1: NUGGET_FRAMES; 75B78B E2) its frames truncated
				delayedF[std::make_pair(delayMs, ra3NuggetTrunc(n.getFloat("DelayTimeSeconds")))] += e;
			if (delayMs > 0)
				delayed[delayMs] += e;
			else
				effects += e;
		}
		else if (n.isType("ProjectileNugget"))
		{
			const Asset *wh = ref(n, "WarheadTemplate", "WeaponTemplate");
			const Asset *pr = ref(n, "ProjectileTemplate", "GameObject");
			if (pr)
			{
				const std::string name = projectile(*pr);
				if (projectileName.empty())
				{
					projectileName = name;
					projectileAsset = pr;
				}
				// AttackOffset: a Vector2, its x and y inline
				float ox = 0.0f, oy = 0.0f;
				if (const uint32_t off = n.offset("AttackOffset"))
				{
					ox = n.floatAt(off);
					oy = n.floatAt(off + 4);
				}
				projectileOffsets |= ox != 0.0f || oy != 0.0f;
				++projectileCount;
				ra3Projectiles += "  RA3Projectile = " + name + " " + num(ox) + " " + num(oy) + "\n";
				// OpenCNC (rules 4, E204 12-08, 8f-1: VET_PROJECTILE; NUG-4 / R44C-21, 6F9C50 E1 + E2) its VeterancyProjectiles: "RA3VetProjectile =
				// <its index among the weapon's projectiles> <VeterancyLevel: the game's enum, 0 REGULAR .. 3 HEROIC> <object>" each (the first
				// whose level is the shooter's is fired: WeaponTemplate::ra3VetProjectile); the objects imported last (RA3Game::prepareMap: the
				// other templates' numbers stay)
				if (r4VetProj)
					for (const TokenObject &vp : n.list("VeterancyProjectiles"))
						if (const Asset *vpr = ref(vp, "ProjectileTemplate", "GameObject"))
							ra3VetLines += "  RA3VetProjectile = " + std::to_string(projectileCount - 1) + " " + std::to_string(vp.getInt("VeterancyLevel")) +
										   " " + objectName(vpr->instanceName()) + "\n";
				for (const TokenObject &m : TokenObject::root(*pr).list("Behaviors"))
					if (m.isType("FireWeaponCollide"))
						projectilesCollideThemselves = true;
			}
			// (R5.4) its filter: only against a target it takes (torpedoes for bridges, the dog's bite)
			if (wh)
			{
				const std::string warhead = weapon(*wh, depth + 1);
				if ((" " + warheadsDone + " ").find(" " + warhead + " ") == std::string::npos)
				{
					warheadsDone += " " + warhead;
					effects += "  Effect = Warhead\n    Weapon = " + warhead + "\n" + filterLine + "  End\n";
				}
			}
		}
		else if (n.isType("StripMaxHealthPercentNugget"))
		{
			// (R5.10) a part of the victim's full health (Yuriko's psychic crush: 4% a shot)
			effects += "  Effect = Damage\n    Amount = 0\n    Radius = 0\n";
			effects += "    MaxHealthPercent = " + num(n.getFloat("AmountToStrip", 0.5f) * 100) + "%\n";
			effects += std::string("    DamageType = ") + damageType(n.getInt("DamageType")) + "\n";
			effects += std::string("    DeathType = ") + deathType(n.getInt("DeathType", 1)) + "\n";
			// (2026-10-30, test5) its DamageFXType (JAPAN_PSIONIC: the purple glow round what Yuriko holds,
			// FX_JapanPsyonicMind each hit). GGC_RA3_STRIP_FX_OLD=1: none, as before
			const bool stripFxOld = GGC_LOGIC_ENV("GGC_RA3_STRIP_FX_OLD") && GGC_LOGIC_ENV("GGC_RA3_STRIP_FX_OLD")[0] == '1';
			if (n.has("DamageFXType") && !stripFxOld)
				effects += "    DamageFXType = " + std::to_string(n.getInt("DamageFXType")) + "\n";
			effects += filterLine + "  End\n";
		}
		else if (n.isType("DamageContainedNugget"))
		{
			// (R5.10) those inside what it hits (the molotov: one infantryman of a garrison), DamageObjectFilter: which
			std::string e = "  Effect = DamageContained\n";
			e += "    Amount = " + num(n.getFloat("Damage")) + "\n";
			e += "    Radius = " + num(n.getFloat("Radius")) + "\n";
			e += "    MaxUnits = " + std::to_string(n.getInt("MaxUnitsToDamage", 100)) + "\n";
			e += std::string("    DamageType = ") + damageType(n.getInt("DamageType")) + "\n";
			e += std::string("    DeathType = ") + deathType(n.getInt("DeathType", 1)) + "\n";
			e += filterLine;
			const TokenObject inside = n.object("DamageObjectFilter");
			if (inside.valid())
				e += "    Inside = " + objectFilter(inside) + "\n";
			e += "  End\n";
			const int delayMs = (int)roundf(n.getFloat("DelayTimeSeconds") * 1000);
			if (r4DelayF && delayMs > 0)	// OpenCNC (rules 4, E204 12-08, 8f-1: NUGGET_FRAMES; 75B78B E2) its frames truncated
				delayedF[std::make_pair(delayMs, ra3NuggetTrunc(n.getFloat("DelayTimeSeconds")))] += e;
			if (delayMs > 0)
				delayed[delayMs] += e;
			else
				effects += e;
		}
		else if (n.isType("ActivateLiftObjectNugget"))
		{
			// (R5.10) the shooter's LiftObjectUpdate holds the target (Yuriko)
			effects += "  Effect = LiftObject\n    Lifetime = " + num(roundf(n.getFloat("Lifetime", 1) * 1000)) + "\n" + filterLine + "  End\n";
		}
		else if (n.isType("ActivateLinearDamageNugget") || n.isType("ActivateCircularDamageNugget"))
		{
			// (R5.10) the shooter's LinearDamageUpdate / CircularDamageUpdate (RA3SweepDamageUpdate): the Dolphin's sonar,
			// the Stingray's Tesla nova
			effects += std::string("  Effect = ActivateSweep\n    Shape = ") + (n.isType("ActivateCircularDamageNugget") ? "CIRCLE" : "LINE") + "\n";
			// (R11.2 (3)) and its filter: the dolphin's sonar for bridges starts its sweep only at a bridge
			effects += "    Lifetime = " + num(roundf(n.getFloat("Lifetime", 1) * 1000)) + "\n" + filterLine + "  End\n";
		}
		else if (n.isType("GrapplingHookNugget"))
		{
			// (R5.10) its damage, and the shooter's GrapplingHookUpdate hooks the target (the Apocalypse's harpoon)
			std::string e = "  Effect = Damage\n";
			e += "    Amount = " + num(n.getFloat("Damage")) + "\n";
			e += "    Radius = " + num(n.getFloat("Radius")) + "\n";
			e += std::string("    DamageType = ") + damageType(n.getInt("DamageType")) + "\n";
			e += std::string("    DeathType = ") + deathType(n.getInt("DeathType", 1)) + "\n";
			e += filterLine + "  End\n";
			e += "  Effect = GrapplingHook\n" + filterLine + "  End\n";
			effects += e;
		}
		else if (n.isType("SecondaryDamageNugget"))
		{
			// (R5.10) cold into what it hits (its SecondaryDamageTracker: RA3SecondaryDamageTracker); Amount falling to
			// DamageTaperOff at the Radius (PercentDamageToContained: not yet)
			effects += "  Effect = SecondaryDamage\n";
			effects += "    Amount = " + num(n.getNumber("Amount")) + "\n";
			if (n.getFloat("Radius") > 0)
			{
				effects += "    Radius = " + num(n.getFloat("Radius")) + "\n";
				effects += "    TaperOff = " + num(n.getFloat("DamageTaperOff", -1)) + "\n";
			}
			if (n.has("Arc") && n.getFloat("Arc", 2 * kPi) < 0.99f * 2 * kPi)
			{
				effects += "    Arc = " + num(n.getFloat("Arc") * 180.0f / kPi) + "\n";
				if (n.getBool("ArcInverted"))
					effects += "    ArcInverted = Yes\n";
			}
			// (rules 4, e13_dmgc; IDA round 31 C p1 1-2, E2) its PartitionFilterTestType (the base nugget's +4; default 4) and
			// the statuses 7DADD0 leaves out, a fixed mask in its code (not data)
			if (n.has("PartitionFilterTestType"))
				effects += "    TestType = " + std::to_string(n.getInt("PartitionFilterTestType", 4)) + "\n";
			effects += "    InvalidStatus = ALL -STATUS:INSIDE_GARRISON -STATUS:UNATTACKABLE -STATUS:IN_SHIELD_SPHERE\n";
			effects += filterLine + "  End\n";
		}
		else if (n.isType("AttachNugget"))
		{
			// (R5.9) the shooter onto what it hits (its AttachUpdate: RA3AttachUpdate); its filter and
			// ForbiddenTargetObjectStatus (VEHICLE_ATTACHED: one drone a vehicle)
			// (R5.10) Radius: fired at a place, onto the nearest within it (the magnetic bomb, lying on a vehicle)
			effects += "  Effect = Attach\n" + filterLine;
			if (n.getFloat("Radius") > 0)
				effects += "    Radius = " + num(n.getFloat("Radius")) + "\n";
			effects += "  End\n";
		}
		else if (n.isType("MetaImpactNugget"))
		{
			// (R5.4) a shock wave: infantry thrown away from the hit and down for a while (WeaponEffect.h, Shock).
			// ShockWaveAmount is a speed a second (the SDK: converted to frames by the game's code). (R5.9)
			// ShockwaveDelaySeconds: with the effects that come that much later (Yuriko's blast: damage and throw
			// together, a second after)
			std::string e;
			e += "  Effect = Shock\n";
			e += "    Amount = " + num(n.getFloat("ShockWaveAmount")) + "\n";
			e += "    Radius = " + num(n.getFloat("ShockWaveRadius")) + "\n";
			e += "    TaperOff = " + num(n.getFloat("ShockWaveTaperOff")) + "\n";
			if (n.has("ShockWaveArc") && n.getFloat("ShockWaveArc", 2 * kPi) < 2 * kPi - 0.001f)
			{
				e += "    Arc = " + num(n.getFloat("ShockWaveArc") * 180.0f / kPi) + "\n";
				if (n.getBool("ShockWaveArcInverted"))
					e += "    ArcInverted = Yes\n";
			}
			e += "    ZMult = " + num(n.getFloat("ShockWaveZMult", 1)) + "\n";
			if (skipStunned)
				e += "    SkipStunned = Yes\n";
			e += filterLine;
			// (rules 4, E145 12-04, the weapon package one: K-3; R46B-7, 7ADC50 E1) KillObjectFilter (the nugget's +84; the data: none):
			// those passing it are killed, not thrown (WeaponEffect.cpp ShockEffect, GGC_RA3_SHOCK_RESIST_OLD)
			{
				const TokenObject kf = n.object("KillObjectFilter");
				const std::string kill = kf.valid() && kf.has("Rule") && kf.getInt("Rule", 3) != 0 ? objectFilter(kf) : std::string();
				if (!kill.empty())
				{
					e += "    KillFilter = " + kill + "\n";
					res.notes.push_back(std::string(w.name) + ": MetaImpactNugget KillObjectFilter " + kill);
				}
			}
			e += "  End\n";
			const int shockDelayMs = (int)roundf(n.getFloat("ShockwaveDelaySeconds") * 1000);
			if (r4DelayF && shockDelayMs > 0)	// OpenCNC (rules 4, E204 12-08, 8f-1: NUGGET_FRAMES; R44C-15, 74310F E1 + E2) rounded up
				delayedF[std::make_pair(shockDelayMs, ra3NuggetCeil(n.getFloat("ShockwaveDelaySeconds")))] += e;
			if (shockDelayMs > 0)
				delayed[shockDelayMs] += e;
			else
				effects += e;
			if (n.getFloat("ShockWaveSpeed") > 0 || n.getFloat("CyclonicFactor") != 0 ||
			    n.getBool("InvertShockWave") || n.getBool("FlipDirection") || n.getBool("OnlyWhenJustDied") ||
			    n.object("KillObjectFilter").valid())
				res.notes.push_back(std::string(w.name) + ": MetaImpactNugget speed / cyclonic / inverted / kill filter (not yet)");
		}
		else if (n.isType("AttributeModifierNugget"))
		{
			// (R5.4) Red Alert 3 AttributeModifier assets on what it hits (and on the shooter), for their Duration
			// (WeaponEffect.h, AttributeModifier; the engine reads the assets)
			auto modRef = [&](const char *field) -> std::string
			{
				if (const Asset *m = ref(n, field, "AttributeModifier"))
					return Sage::modifierName(m->instanceName());
				const uint32_t h = refId(n, field, "AttributeModifier");
				return h ? Sage::modifierName(hex(h)) : std::string();
			};
			const std::string mod = modRef("AttributeModifierName"), owner = modRef("AttributeModifierOwnerName");
			if (!mod.empty() || !owner.empty())
			{
				effects += "  Effect = AttributeModifier\n";
				if (!mod.empty())
					effects += "    Modifier = " + mod + "\n";
				if (!owner.empty())
					effects += "    OwnerModifier = " + owner + "\n";
				if (n.getFloat("Radius") > 0)
					effects += "    Radius = " + num(n.getFloat("Radius")) + "\n";
				// OpenCNC (rules 4, E204 12-08, 8f-1: NUGGET_TESTTYPE; NUG-15, 75B055 E2) its PartitionFilterTestType (the Nanoswarm Hive's SPHERE)
				if (r4TestType && n.has("PartitionFilterTestType"))
					effects += "    RA3TestType = " + std::to_string(n.getInt("PartitionFilterTestType", 4)) + "\n";
				if (n.has("DamageArc") && n.getFloat("DamageArc", 2 * kPi) < 2 * kPi - 0.001f)
					effects += "    Arc = " + num(n.getFloat("DamageArc") * 180.0f / kPi) + "\n";
				effects += filterLine;
				effects += "  End\n";
			}
		}
		else if (n.isType("WeaponOCLNugget"))
		{
			// (R5.4) objects made where the shot lands (a Prism node) or at the shooter: the engine's OCL, with what
			// it makes (WeaponEffect.h, OCL)
			bool atTarget = false;
			OclOrders orders;
			const Asset *o = ref(n, "WeaponOCL", "ObjectCreationList");
			const std::string name = o ? ocl(*o, atTarget, &orders) : std::string();
			if (!name.empty())
			{
				effects += "  Effect = OCL\n    OCL = " + name + "\n";
				if (atTarget)
					effects += "    AtTarget = Yes\n";
				// (R6.6) what it makes attacks the victim (ISSUE_ATTACK_AFTER_CREATION), then comes back to the shooter
				// and goes in (RETURN_TO_SOURCE): the Aircraft carrier's drones
				if (orders.attack)
					effects += "    AttackVictim = Yes\n";
				if (orders.returnToSource)
					effects += "    ReturnToSource = Yes\n";
				// (R6.7) the victim as the list's primary object (TargetAsPrimaryObject: made at it, its player's), what it
				// makes attached to that (ATTACH_TO_SOURCE), and the shooter's (OWNED_BY_SECONDARY_OBJECT)
				if (n.getBool("TargetAsPrimaryObject", false))
					effects += "    PrimaryIsVictim = Yes\n";
				if (orders.attach)
					effects += "    AttachToPrimary = Yes\n";
				if (orders.ownedBySecondary)
					effects += "    OwnedBySecondary = Yes\n";
				if (orders.reflectToSource)
					effects += "    ReflectToSource = Yes\n";
				effects += "  End\n";
			}
			else
				res.notes.push_back(std::string(w.name) + ": WeaponOCLNugget makes nothing the engine can (yet)");
		}
		else if (n.isType("ParalyzeNugget"))
		{
			// (R5.4) disabled for a while, or no longer (RemoveParalyzeType). ParalyzeEffectType (by name: Uprising
			// inserts FROZEN and TEMPORARILY_BUSY before NONE): EMP, USER_PARALYZE (the engine's PARALYZED), UNMANNED,
			// HELD, NONE. Uprising's FROZEN is a PARALYZED here; its TEMPORARILY_BUSY has no engine counterpart yet
			auto type = [&](const char *field) -> const char *
			{
				const char *t = n.has(field) ? enumName(ParalyzeEffectNames, n.getInt(field)) : nullptr;
				if (!t)
					return "NONE";
				if (strcmp(t, "USER_PARALYZE") == 0 || strcmp(t, "FROZEN") == 0)
					return "PARALYZED";
				if (strcmp(t, "TEMPORARILY_BUSY") == 0)
				{
					const char *compatOld = GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD");
					const char *busyOld = GGC_LOGIC_ENV("GGC_RAU_PARALYZE_BUSY_OLD");
					if (isUprisingData() && !(compatOld && compatOld[0] == '1') && !(busyOld && busyOld[0] == '1'))
						return "TEMPORARILY_BUSY";
					res.notes.push_back(std::string(w.name) + ": ParalyzeNugget " + field + " TEMPORARILY_BUSY (not yet: NONE)");
					return "NONE";
				}
				return t;
			};
			effects += "  Effect = Paralyze\n";
			if (n.getFloat("Radius") > 0)
				effects += "    Radius = " + num(n.getFloat("Radius")) + "\n";
			if (n.has("EffectArc") && n.getFloat("EffectArc", 2 * kPi) < 2 * kPi - 0.001f)
				effects += "    Arc = " + num(n.getFloat("EffectArc") * 180.0f / kPi) + "\n";
			effects += "    Duration = " + num(roundf(n.getFloat("DurationSeconds") * 1000)) + "\n";
			if (r4NugFrames)	// OpenCNC (rules 4, E204 12-08, 8f-1: NUGGET_FRAMES; 7CFA60 E1) trunc(15 x s): 1.1 s 16, 0.3 s 4
				effects += "    RA3DurationFrames = " + std::to_string(ra3NuggetTrunc(n.getFloat("DurationSeconds"))) + "\n";
			effects += std::string("    Type = ") + type("ParalyzeType") + "\n";
			effects += std::string("    Remove = ") + type("RemoveParalyzeType") + "\n";
			if (isUprisingData() && n.getBool("OnlyAffectOwnerWhenTriggered", false))
			{
				const char *compatOld = GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD");
				const char *grinderOld = GGC_LOGIC_ENV("GGC_RAU_GRINDER_COLLIDE_OLD");
				if (!(compatOld && compatOld[0] == '1') && !(grinderOld && grinderOld[0] == '1'))
					effects += "    OnlyAffectOwner = Yes\n";
			}
			if (const Asset *fx = ref(n, "ParalyzeFX", "FXList"))
				effects += "    FX = " + fxList(*fx) + "\n";
			effects += filterLine;
			effects += "  End\n";
		}
		else if (n.isType("SuppressionNugget"))
		{
			effects += "  Effect = Suppression\n";
			effects += "    Radius = " + num(n.getFloat("Radius")) + "\n";
			effects += "    Amount = " + num(n.getFloat("Suppression")) + "\n";
			effects += "    Duration = " + num(n.getFloat("DurationSeconds")) + "\n";
			// (1.3.14) who it reaches: Command & Conquer 3's and Kane's Wrath's (CC3SuppressionUpdate; Red Alert 3's
			// and Uprising's reach no one)
			if (structuredGame(currentGame()))
				effects += filterLine;
			effects += "  End\n";
		}
		else if (n.isType("InformTargetNugget"))
		{
			// (rules 4, E132 12-01, NBM-5 / NUG-7: 742B60, E1) its time-to-impact fudge factors (InformTargetEffect reads them only under
			// rules 4, GGC_RA3_INFORM_TARGET_OLD unset)
			effects += "  Effect = InformTarget\n";
			effects += "    MinFudge = " + num(n.getFloat("MinTimeToImpactFudgeFactor", 0.85f)) + "\n";
			effects += "    MaxFudge = " + num(n.getFloat("MaxTimeToImpactFudgeFactor", 1.15f)) + "\n";
			effects += "  End\n";
		}
		else if (n.isType("FireOnObjectsNugget"))
		{
			// (R6.7) another weapon fired at each object around that the filter takes (the player powers on an area: Emperor's
			// Rage, Point Defense Drones, Production Kickbacks): FireOnObjects
			const Asset *sub = ref(n, "Weapon", "WeaponTemplate");
			const TokenObject f = n.object("Filter");
			if (!sub)
				res.skipped.push_back(std::string(w.name) + ": FireOnObjectsNugget (no weapon)");
			else
			{
				effects += "  Effect = FireOnObjects\n";
				effects += "    Weapon = " + weapon(*sub, depth + 1) + "\n";
				effects += "    Radius = " + num(n.getFloat("Radius")) + "\n";
				// OpenCNC (rules 4, E204 12-08, 8f-1: NUGGET_TESTTYPE; NUG-15, E2) its PartitionFilterTestType (the player powers' CIRCLE)
				if (r4TestType && n.has("PartitionFilterTestType"))
					effects += "    RA3TestType = " + std::to_string(n.getInt("PartitionFilterTestType", 4)) + "\n";
				if (f.valid())
				{
					const std::string filter = objectFilter(f);
					if (!filter.empty())
						effects += "    Filter = " + filter + "\n";
				}
				if (!n.getBool("VictimMustBeAlive", true))
					effects += "    AliveOnly = No\n";
				effects += "  End\n";
			}
		}
		else if (n.isType("DOTNugget"))
		{
			// (R6.7) damage over time (the Irradiate Target protocol: 10 every 0.1 s until healed or dead): DamageInterval,
			// DamageDuration (a very long one: no end), RemoveIfHealed; kept by the victim's RA3AttributeModifierPool
			const float duration = n.getFloat("DamageDuration");
			effects += "  Effect = DOT\n";
			effects += "    Damage = " + num(n.getFloat("Damage")) + "\n";
			if (n.getFloat("Radius") > 0)
				effects += "    Radius = " + num(n.getFloat("Radius")) + "\n";
			effects += "    Interval = " + num(roundf(n.getFloat("DamageInterval", 1) * 1000)) + "\n";
			if (r4NugFrames)	// OpenCNC (rules 4, E204 12-08, 8f-1: NUGGET_FRAMES; R44C-16, 7ADAAF E2) trunc(15 x s), 0.1 s: 1 (no data under a frame)
				effects += "    RA3IntervalFrames = " + std::to_string(std::max(1, ra3NuggetTrunc(n.getFloat("DamageInterval", 1)))) + "\n";
			if (duration > 0 && duration < 3600)
				effects += "    Duration = " + num(roundf(duration * 1000)) + "\n";
			if (r4NugFrames && duration > 0 && duration < 3600)	// OpenCNC (rules 4, E204 12-08, 8f-1: NUGGET_FRAMES; 7ADB0F E2)
				effects += "    RA3DurationFrames = " + std::to_string(ra3NuggetTrunc(duration)) + "\n";
			effects += std::string("    DamageType = ") + damageType(n.getInt("DamageType")) + "\n";
			effects += std::string("    DeathType = ") + deathType(n.getInt("DeathType", 1)) + "\n";
			if (n.getBool("RemoveIfHealed"))
				effects += "    RemoveIfHealed = Yes\n";
			effects += filterLine;
			effects += "  End\n";
		}
		else if (n.isType("TintObjectsNugget"))
		{
			// (a colour on what it hits: drawing, R7)
		}
		else if (n.isType("SpecialPowerNugget") && (structuredGame(currentGame()) || powerOfHint(n) || filteredPower(n)))
		{
			// (multi-game 1.3.17b) Command & Conquer 3, Kane's Wrath: the shooter uses that power at what it hits, if it is
			// ready and its template's ObjectFilter takes it (the Mastermind told to attack: its mind control): SpecialPower
			const uint32_t sp = refId(n, "SpecialPowerTemplate", "SpecialPowerTemplate");
			if (!sp)
				res.skipped.push_back(std::string(w.name) + ": SpecialPowerNugget (no power)");
			else
			{
				effects += "  Effect = SpecialPower\n";
				effects += "    Power = " + specialPower(sp) + "\n";
				// (Red Alert 3's: the nugget's own filter)
				const std::string filter = structuredGame(currentGame()) || filteredPower(n) ? powerFilter(sp) : nuggetFilter(n);
				if (!filter.empty())
					effects += "    Filter = " + filter + "\n";
				effects += "  End\n";
			}
		}
		// OpenCNC (rules 4, E204 12-08, 8f-1: POWER_NUGGET; NUG-6 / R44C-12 / R45C-12 / R46B-17: 726AB0 / 726AF0 -> 7176C0, E1 + E2) Red Alert 3's
		// other SpecialPowerNuggets: the shooter's own power (the Guardian's target painter, the Hydrofoil's scrambler, the Burst Drone's
		// attach dummy): a SpecialPower effect with RA3NuggetPower and the nugget's filter. The power named, not imported here (its unit's
		// module imports it: the templates' numbers stay). =1: skipped as before
		else if (n.isType("SpecialPowerNugget") && r4PowerNugget)
		{
			const uint32_t sp = refId(n, "SpecialPowerTemplate", "SpecialPowerTemplate");
			const Asset *spa = sp && opt.find ? opt.find("SpecialPowerTemplate", sp) : nullptr;
			if (!sp)
				res.skipped.push_back(std::string(w.name) + ": SpecialPowerNugget (no power)");
			else
				effects += "  Effect = SpecialPower\n    Power = " + opt.prefix + (spa ? std::string(spa->instanceName()) : "SpecialPower_" + hex(sp).substr(1)) +
						   "\n    RA3NuggetPower = Yes\n" + filterLine + "  End\n";
		}
		else if (n.isType("ActivateLaserNugget"))
		{
			// the shooter's beam of that id (its LaserState and LaserDraw: RA3LaserDraw) for Lifetime
			const char *rauCompatOld = GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD");
			const char *rauSweepOld = GGC_LOGIC_ENV("GGC_RAU_SWEEP_LASER_OLD");
			const bool rauSweep = isUprisingData() && !(rauCompatOld && rauCompatOld[0] == '1') && !(rauSweepOld && rauSweepOld[0] == '1');
			effects += "  Effect = Laser\n";
			effects += "    LaserId = " + std::to_string(n.getInt("LaserId")) + "\n";
			effects += "    Lifetime = " + (rauSweep ? ra3TruncatedMs(n.getFloat("Lifetime", 1.0f), 1) : num(roundf(n.getFloat("Lifetime", 1) * 1000))) + "\n";
			if (n.getFloat("OverShootDistance") != 0)
				effects += "    OverShoot = " + num(n.getFloat("OverShootDistance")) + "\n";
			if (rauSweep && n.getBool("OnlyIfInactive"))
				effects += "    OnlyIfInactive = Yes\n";
			effects += "  End\n";
		}
		else if (n.isType("ActivateStreamNugget"))
		{
			effects += "  Effect = Stream\n";
			effects += "    StreamId = " + std::to_string(n.getInt("StreamId")) + "\n";
			effects += "    Lifetime = " + num(roundf(n.getFloat("Lifetime", 1) * 1000)) + "\n";
			effects += filterLine + "  End\n";
		}
		else if (n.isType("SlavesAttackNugget") || n.isType("SlaveAttackNugget"))
		{
			effects += "  Effect = SlavesAttack\n" + filterLine + "  End\n";
		}
		else
			res.skipped.push_back(std::string(w.name) + ": nugget " + hex(n.type()));
	}
	markForbidden();	// (XSD fixes package 1, M-14) the last nugget's effects
	flushUpgraded();
	// (R6.7 (6)) the nuggets that need an upgrade: a weapon of their own, run by the Upgraded effect
	{
		int k = 0;
		for (const auto &u : upgraded)
		{
			if (u.second.empty())
				continue;
			const std::string withIt = name + "_Upg" + std::to_string(++k);
			if (done.insert("W:" + withIt).second)
			{
				std::string affects;
				const std::vector<uint32_t> aff = t.getFlags("RadiusDamageAffects", 1);
				for (const EnumName *e = WeaponAffectsNames; e->name; ++e)
					if (e->value < 7 && flagSet(aff, e->value))
						affects += std::string(affects.empty() ? "" : " ") + e->name;
				std::string ws = "Weapon " + withIt + "\n";
				ws += "  PrimaryDamage = 0\n  PrimaryDamageRadius = 0\n  AttackRange = 1\n  WeaponSpeed = 99999\n";
				ws += "  RadiusDamageAffects = " + (affects.empty() ? std::string("ENEMIES") : affects) + "\n";
				ws += u.second;
				ws += "End\n\n";
				res.weaponIni += ws;
			}
			effects += "  Effect = Upgraded\n    Upgrade =" + u.first + "\n    Weapon = " + withIt + "\n  End\n";
			if (r4UpgOrder)	// OpenCNC (rules 4, E204 12-08, 8f-1: UPGNUG_ORDER) the merged one at the end: the old way's only
				effects.insert(effects.size() - 6, "    RA3Switch = UPGNUG_ORDER OLD\n");
		}
	}
	// the nuggets that come later (DelayTimeSeconds): a weapon of their own, run by the Delayed effect
	for (const auto &d : delayed)
	{
		const std::string later = name + "_Delay" + std::to_string(d.first);
		if (done.insert("W:" + later).second)
		{
			std::string affects;
			const std::vector<uint32_t> aff = t.getFlags("RadiusDamageAffects", 1);
			for (const EnumName *e = WeaponAffectsNames; e->name; ++e)
				if (e->value < 7 && flagSet(aff, e->value))
					affects += std::string(affects.empty() ? "" : " ") + e->name;
			std::string ws = "Weapon " + later + "\n";
			ws += "  PrimaryDamage = 0\n  PrimaryDamageRadius = 0\n  AttackRange = 1\n  WeaponSpeed = 99999\n";
			ws += "  RadiusDamageAffects = " + (affects.empty() ? std::string("ENEMIES") : affects) + "\n";
			// (R11.2 (6)) and what its weapon can target: its damage reaches only that (DamageEffect, the Apollo's cannon
			// at aircraft 0.1 s after the shot)
			ws += antiLines(t);
			ws += d.second;
			ws += "End\n\n";
			res.weaponIni += ws;
		}
		effects += "  Effect = Delayed\n    Delay = " + std::to_string(d.first) + "\n    Weapon = " + later + "\n  End\n";
		// OpenCNC (rules 4, E204 12-08, 8f-1: NUGGET_FRAMES; NUG-2 / R44C-15) its frames as the original's (RA3DelayFrames); a group the frames
		// part (a DamageNugget truncated, a MetaImpact rounded up: JapanMechaKingKatana's 1.9 s, 28 / 29) is this effect under the old way only
		// (RA3Switch OLD) and a Delayed effect of a weapon of its own for each frame (NEW)
		if (r4NugFrames)
		{
			std::vector<int> frames;
			for (const auto &g : delayedF)
				if (g.first.first == d.first)
					frames.push_back(g.first.second);
			if (frames.size() == 1)
				effects.insert(effects.size() - 6, "    RA3DelayFrames = " + std::to_string(frames[0]) + "\n");
			else if (frames.size() > 1)
			{
				effects.insert(effects.size() - 6, "    RA3Switch = NUGGET_FRAMES OLD\n");
				for (const int f : frames)
				{
					const std::string split = later + "F" + std::to_string(f);
					ra3SplitDelays.push_back(std::make_pair(split, delayedF[std::make_pair(d.first, f)]));
					effects += "  Effect = Delayed\n    Delay = " + std::to_string(d.first) + "\n    RA3DelayFrames = " + std::to_string(f) +
							   "\n    Weapon = " + split + "\n    RA3Switch = NUGGET_FRAMES NEW\n  End\n";
				}
			}
		}
	}
	// OpenCNC (rules 4, E204 12-08, the damage leftovers 8f-1) the weapons of UPGNUG_ORDER's nuggets (and their delays) and of NUGGET_FRAMES's
	// parted groups, as the ones above (none when both switches are 1)
	{
		auto ra3SubWeapon = [&](const std::string &wn, const std::string &body, bool anti)
		{
			if (body.empty() || !done.insert("W:" + wn).second)
				return;
			std::string affects;
			const std::vector<uint32_t> aff = t.getFlags("RadiusDamageAffects", 1);
			for (const EnumName *e = WeaponAffectsNames; e->name; ++e)
				if (e->value < 7 && flagSet(aff, e->value))
					affects += std::string(affects.empty() ? "" : " ") + e->name;
			std::string ws = "Weapon " + wn + "\n";
			ws += "  PrimaryDamage = 0\n  PrimaryDamageRadius = 0\n  AttackRange = 1\n  WeaponSpeed = 99999\n";
			ws += "  RadiusDamageAffects = " + (affects.empty() ? std::string("ENEMIES") : affects) + "\n";
			if (anti)
				ws += antiLines(t);
			ws += body;
			ws += "End\n\n";
			res.weaponIni += ws;
		};
		for (const auto &u : upgOrdered)
			ra3SubWeapon(u.first, u.second, false);
		for (const auto &u : upgOrderedDelays)
			ra3SubWeapon(u.first, u.second, true);
		for (const auto &u : ra3SplitDelays)
			ra3SubWeapon(u.first, u.second, true);
	}

	// FireFX: where the weapon fires (muzzle flash, sound); a warhead's is where its shot lands
	std::string fireFX;
	if (const Asset *fx = ref(t, "FireFX", "FXList"))
	{
		if (depth == 0)
			fireFX = fxList(*fx);
		else
			effects += "  Effect = FX\n    FXList = " + fxList(*fx) + "\n  End\n";
	}
	if (effects.empty())
		res.notes.push_back(std::string(w.name) + ": no effect the engine knows, the weapon does nothing where it hits");

	const float range = t.getFloat("AttackRange");
	const float minRange = t.getFloat("MinimumAttackRange");
	const float aim = t.getFloat("AcceptableAimDelta") * 180.0f / kPi;
	const int clip = t.getInt("ClipSize");
	// times (RangeDuration: MinSeconds, MaxSeconds), in ms
	auto ms = [&](const char *field, bool longest) -> float
	{
		const TokenObject d = t.object(field);
		return d.valid() ? roundf(d.getFloat(longest ? "MaxSeconds" : "MinSeconds") * 1000) : 0.0f;
	};
	std::string affects;
	const std::vector<uint32_t> aff = t.getFlags("RadiusDamageAffects", 1);
	for (const EnumName *e = WeaponAffectsNames; e->name; ++e)
		if (e->value < 7 && flagSet(aff, e->value))     // SELF .. NOT_AIRBORNE: the engine's names and order
			affects += std::string(affects.empty() ? "" : " ") + e->name;
	std::string s = "Weapon " + name + "\n";
	s += "  PrimaryDamage = " + num(damage) + "\n";
	s += "  PrimaryDamageRadius = " + num(radius) + "\n";
	if (range > 0)
		s += "  AttackRange = " + num(range) + "\n";
	if (minRange > 0)
		s += "  MinimumAttackRange = " + num(minRange) + "\n";
	s += "  AcceptableAimDelta = " + num(aim) + "\n";
	// (1.3.3) a Command & Conquer 3 / Kane's Wrath squad's rangefinder (LeechRangeWeapon with nothing in it): it only
	// says how close the squad goes, its members do the shooting. The engine picks no weapon that does no damage, except
	// an unresistable one (Weapon::chooseBestWeaponForTarget): so it is that, and still does nothing
	const bool rangefinder = (currentGame() == Game::TiberiumWars || currentGame() == Game::KanesWrath) &&
	                         t.getBool("LeechRangeWeapon") && damage <= 0;
	s += std::string("  DamageType = ") + (rangefinder ? std::string("UNRESISTABLE") : damageType(dtype)) + "\n";
	s += std::string("  DeathType = ") + deathType(death) + "\n";
	// the projectile's speed (R5.3): WeaponSpeed, or when it is 0 a speed between MinWeaponSpeed and
	// MaxWeaponSpeed (here the middle); a projectile that moves itself (ProjectileUpdate) flies at its own speed
	float speed = t.getFloat("WeaponSpeed", 99999);
	if (speed <= 0)
		speed = (t.getFloat("MinWeaponSpeed", 99999) + t.getFloat("MaxWeaponSpeed", 99999)) / 2;
	if (const Asset *pr = projectileAsset)
		if (const float own = projectileSpeed(*pr, std::min(std::max(t.getFloat("AttackRange"), 100.0f), 300.0f)))
			speed = own;
	// (R11.2 (4)) Red Alert 3, Uprising: without a projectile the damage comes when its nuggets say (DelayTimeSeconds:
	// the Delayed effect), not after the distance / WeaponSpeed (the original's DamageNugget: 0x75B330, 0x7AD680; the
	// Soviet engineer's pistol, WeaponSpeed 2). GGC_RA3_SPEED_OLD=1: as before
	// (one that is itself the projectile, ProjectileSelf: its leap's speed)
	const bool speedOld = GGC_LOGIC_ENV("GGC_RA3_SPEED_OLD") && GGC_LOGIC_ENV("GGC_RA3_SPEED_OLD")[0] == '1';
	const bool instant = ra3Rules && !speedOld && projectileName.empty() && !t.getBool("ProjectileSelf");
	if (instant)
		speed = 99999;
	s += "  WeaponSpeed = " + num(speed > 0 ? speed : 99999) + "\n";
	if (t.getBool("ScaleWeaponSpeed") && t.has("MinWeaponSpeed") && !instant)
	{
		s += "  ScaleWeaponSpeed = Yes\n";
		s += "  MinWeaponSpeed = " + num(t.getFloat("MinWeaponSpeed")) + "\n";
	}
	if (!projectileName.empty())
		s += "  ProjectileObject = " + projectileName + "\n";
	if (projectileCount > 1 || projectileOffsets)
		s += ra3Projectiles;
	s += ra3VetLines;	// OpenCNC (rules 4, E204 12-08, 8f-1: VET_PROJECTILE) (none when it is 1)
	if (projectilesCollideThemselves)
		s += "  ProjectileCollidesWith = NONE\n";
	s += "  RadiusDamageAffects = " + (affects.empty() ? std::string("ENEMIES") : affects) + "\n";
	// (R11.2 (5)) PREFER_LEAST_MOVEMENT counts a melee weapon's whole distance: MeleeWeapon (IDA round 6, 6.5: the
	// original's 0x6F8B60 reads the template's +303, MeleeWeapon; R11.2 (7). GGC_RA3_MELEE_OLD=1: ChaseWeapon, as before)
	const bool meleeOld = GGC_LOGIC_ENV("GGC_RA3_MELEE_OLD") && GGC_LOGIC_ENV("GGC_RA3_MELEE_OLD")[0] == '1';
	if (ra3Rules && t.getBool(meleeOld ? "ChaseWeapon" : "MeleeWeapon"))
		s += "  RA3MeleeWeapon = Yes\n";
	// OpenCNC (rules 4, E145 12-04, the weapon package two: WPN-1; 759DF0 / 6DC3B0, E1 + E2) CanFireWhileMoving (+298): without it
	// (nor MeleeWeapon) a moving unit gets no fire request (Weapon::ra3MoveGateBlocks)
	if (ra3Rules && t.getBool("CanFireWhileMoving"))
		s += "  RA3CanFireWhileMoving = Yes\n";
	// OpenCNC (rules 4, E145 12-04, the weapon package two: WPN-2; 747810's callers, E1 + E2: the template's +180) when the contact
	// point is chosen again: PRE_SHOT 0, PER_SHOT 1, PER_CLIP 2, PER_ATTACK 3, PRE_FIRE 4, POST_FIRE 5 (Weapon::ra3Reacquire)
	if (ra3Rules)
		s += "  RA3ReAcquireDetail = " + std::to_string(t.getInt("ReAcquireDetailType")) + "\n";
	// (R5.4) the damage is centred on the shooter (shotguns: a cone with the DamageNugget's DamageArc)
	if (t.getBool("DamageDealtAtSelfPosition"))
		s += "  DamageDealtAtSelfPosition = Yes\n";
	// (R5.13) the shooter itself is the projectile (its BezierProjectile flies it: RA3SelfProjectileUpdate)
	if (t.getBool("ProjectileSelf"))
		s += "  RA3ProjectileSelf = Yes\n";
	// (R11.2 (8)) a warhead that lands on the target the shot was fired at (HitStoredTarget; when its HitStoredObjectFilter,
	// if it has one, takes it: the molotov on a building), not where the projectile is (IDA round 6, 6.2)
	// (R11.5) its range times the shots left of its clip (the Century bomber)
	if (ra3Rules && t.getBool("ScaleAttackRangeByAmmoRemaining"))
		s += "  RA3ScaleRangeByAmmo = Yes\n";
	if (ra3Rules && t.getBool("HitStoredTarget"))
	{
		s += "  RA3HitStoredTarget = Yes\n";
		const TokenObject hf = t.object("HitStoredObjectFilter");
		if (hf.valid())
			s += "  RA3HitStoredFilter = " + objectFilter(hf) + "\n";
	}
	// (R5.4) shots land anywhere within ScatterRadius of the target; ScatterRadiusVsType: another radius against
	// the objects its filter takes
	if (t.getFloat("ScatterRadius") > 0)
		s += "  ScatterRadius = " + num(t.getFloat("ScatterRadius")) + "\n";
	// (R5.11) each projectile of several its own scatter (the V4's MIRV rockets)
	if (t.getBool("ScatterIndependently"))
		s += "  RA3ScatterIndependently = Yes\n";
	rauWeaponExtraLines(s, t);
	// OpenCNC (rules 4, E101 11-30, the garrison aura package: AM-3; 6F9260 / 4D7410, E1) IncompatibleAttributeModifier: the
	// modifiers whose Category its range fold leaves out (Weapon::computeBonus), read only under rules 4
	if (ra3Rules)
	{
		std::string incompatible;
		for (uint32_t off : t.valueList("IncompatibleAttributeModifier"))
		{
			const Asset *a = t.asset() ? t.asset()->reference(off) : nullptr;
			if (!a && opt.find)
				a = opt.find("AttributeModifier", t.u32At(off));
			if (a)
				incompatible += std::string(" ") + Sage::modifierName(a->instanceName());
		}
		if (!incompatible.empty())
			s += "  RA3IncompatibleModifier =" + incompatible + "\n";
	}
	// (IDA round 15, 15.1.2-3) the chance to hit: below 100% a roll a shot (unless it scatters: then a miss anyway)
	if (t.getFloat("HitPercentage", 1) < 1)
		s += "  RA3HitPercentage = " + num(t.getFloat("HitPercentage", 1) * 100) + "%\n";
	// (round 25 D section 8 (b) step 1, E1: the template's +294, 747810) aimed at the victim's position, not a contact point
	if (t.getBool("IgnoresContactPoints"))
		s += "  RA3IgnoresContactPoints = Yes\n";
	for (const TokenObject &sv : t.list("ScatterRadiusVsType"))
	{
		const TokenObject f = sv.object("Filter");
		// (R5.13) only against objects in these model conditions (ScatterableWeapon: 70 against what the Shrink ray
		// shrank, SHRINK_EFFECT); one the engine does not have: never
		bool known = true;
		const std::string need = conditionNames(sv, "RequiredModelConditions", &known);
		if (!known)
			continue;
		std::string conditions;
		for (size_t a = 0, b; a < need.size(); a = b)
		{
			while (a < need.size() && need[a] == ' ')
				++a;
			b = need.find(' ', a);
			if (b == std::string::npos)
				b = need.size();
			if (b > a)
				conditions += " +CONDITION:" + need.substr(a, b - a);
		}
		s += "  ScatterRadiusVsType = " + num(sv.getFloat("Radius")) + " " + (f.valid() ? objectFilter(f) : std::string("ALL")) + conditions + "\n";
	}
	// Firing (R5.2): every shot takes FiringDuration, then CoolDownDelayBetweenShots before the next one of the
	// clip; after the last shot of a clip its FiringDuration, then ClipReloadTime. Each a random time between
	// MinSeconds and MaxSeconds. Aiming (PreAttackDelay, the middle of its range) comes before every shot
	// (PreAttackType PER_SHOT, the default), before a clip's first shot (PER_CLIP, PER_BURST) or before the
	// first shot at a target (PER_TARGET, PER_POSITION).
	// The engine waits DelayBetweenShots after a shot while the clip has more and ClipReloadTime once it is
	// empty (both Min / Max ranges; a clip of 0 never empties); its own aiming only reliably delays the first
	// shot of an attack. So the aiming of later shots is added to those waits, and the engine aims once per
	// attack (PER_ATTACK).
	// (R11.5) Red Alert 3 and Uprising: each of these times in the original's logic frames (15 a second), rounded up
	// (IDA round 5, 4.5; round 6, 6.6: 0x6DC3C0, 0x6DC440 PreAttackDelay, 0x6DC4C0, 0x6DC540 FiringDuration, 0x6DC5E0,
	// 0x6DC660 CoolDownDelayBetweenShots, 0x6DC6E0, 0x6DC760 ClipReloadTime, their Min and Max), two engine frames each
	// (the engine's 30 a second); the sums written as the milliseconds the engine rounds up to those frames exactly.
	// GGC_RA3_TIME_OLD=1: milliseconds, each sum rounded up to the engine's frames
	const bool timeOld = GGC_LOGIC_ENV("GGC_RA3_TIME_OLD") && GGC_LOGIC_ENV("GGC_RA3_TIME_OLD")[0] == '1';
	const bool ra3Times = ra3Rules && !timeOld;
	auto frames15 = [&](const char *field, bool longest) -> int
	{
		const TokenObject d = t.object(field);
		const float sec = d.valid() ? d.getFloat(longest ? "MaxSeconds" : "MinSeconds") : 0.0f;
		return sec > 0.0f ? (int)ceilf(15.0f * sec) * (LOGICFRAMES_PER_SECOND / 15) : 0;   // (R11.5 (6): engine frames)
	};
	auto msOfFrames = [](int frames) -> float { return (float)((frames * 1000) / LOGICFRAMES_PER_SECOND); };
	const int prefire = t.getInt("PreAttackType");      // PER_SHOT, PER_CLIP, PER_BURST, PER_TARGET, PER_POSITION
	// the aiming: the middle of its range
	const int aimFrames = (frames15("PreAttackDelay", false) + frames15("PreAttackDelay", true)) / 2;
	const float preAttack = ra3Times ? msOfFrames(aimFrames) : roundf((ms("PreAttackDelay", false) + ms("PreAttackDelay", true)) / 2);
	const float aimPerShot = prefire == 0 ? preAttack : 0.0f;
	const float aimPerClip = prefire <= 2 ? preAttack : 0.0f;
	auto span = [&](const char *first, const char *then, bool longest, bool aims) -> float
	{
		if (ra3Times)
			return msOfFrames(frames15(first, longest) + frames15(then, longest) + (aims ? aimFrames : 0));
		return ms(first, longest) + ms(then, longest) + (aims ? preAttack : 0.0f);
	};
	// (2026-10-29) how long a shot still fires (the middle of its range): the drawing only (the Athena's converging lasers
	// lit on the target meanwhile, RA3BeamDraw)
	{
		const float firing = ra3Times ? msOfFrames((frames15("FiringDuration", false) + frames15("FiringDuration", true)) / 2)
		                              : roundf((ms("FiringDuration", false) + ms("FiringDuration", true)) / 2);
		if (firing > 0)
			s += "  RA3FiringDuration = " + num(firing) + "\n";
	}
	s += "  DelayBetweenShots = Min:" + num(span("FiringDuration", "CoolDownDelayBetweenShots", false, aimPerShot > 0)) +
	     " Max:" + num(span("FiringDuration", "CoolDownDelayBetweenShots", true, aimPerShot > 0)) + "\n";
	if (clip > 0)
	{
		s += "  ClipSize = " + std::to_string(clip) + "\n";
		s += "  ClipReloadTime = Min:" + num(span("FiringDuration", "ClipReloadTime", false, aimPerClip > 0)) +
		     " Max:" + num(span("FiringDuration", "ClipReloadTime", true, aimPerClip > 0)) + "\n";
		// AutoReloadsClip: AUTO, NONE, RETURN_TO_BASE (the engine's YES, NO, RETURN_TO_BASE)
		static const char *const RELOAD[] = {"YES", "NO", "RETURN_TO_BASE"};
		const int reloadType = t.getInt("AutoReloadsClip");
		s += std::string("  AutoReloadsClip = ") + RELOAD[reloadType >= 0 && reloadType < 3 ? reloadType : 0] + "\n";
	}
	// (S3-2, IDA round 11 11.5) Red Alert 3's weapon states: each of the four times on its own (the original's frames, 15
	// a second, rounded up; a random whole number drawn each time, WeaponTemplate::getRA3Frames): FiringDuration after the
	// shot, then CoolDownDelayBetweenShots before the next of the clip or ClipReloadTime after its last; PreAttackDelay as
	// the original's PreAttackType has it (PER_SHOT: every shot; PER_CLIP, PER_BURST: from Ready, a clip's first shot;
	// PER_TARGET, PER_POSITION: the engine's PER_ATTACK, from Ready at another target: our guess). The folded
	// DelayBetweenShots and ClipReloadTime above stay for the engine's estimates.
	// GGC_RA3_WEAPONTIME_OLD=1: the folded times fire, aiming once an attack (PER_ATTACK)
	const bool weaponTimeOld = GGC_LOGIC_ENV("GGC_RA3_WEAPONTIME_OLD") && GGC_LOGIC_ENV("GGC_RA3_WEAPONTIME_OLD")[0] == '1';
	const bool segments = ra3Times && !weaponTimeOld;
	if (segments)
	{
		auto orig = [&](const char *field, bool longest) -> int
		{
			const TokenObject d = t.object(field);
			const float sec = d.valid() ? d.getFloat(longest ? "MaxSeconds" : "MinSeconds") : 0.0f;
			return sec > 0.0f ? (int)ceilf(15.0f * sec) : 0;
		};
		s += "  RA3Times =";
		for (const char *field : {"FiringDuration", "CoolDownDelayBetweenShots", "ClipReloadTime", "PreAttackDelay"})
			s += " " + std::to_string(orig(field, false)) + " " + std::to_string(orig(field, true));
		s += "\n";
	}
	if (preAttack > 0)
	{
		s += "  PreAttackDelay = " + num(preAttack) + "\n";
		if (!segments)
			s += "  PreAttackType = PER_ATTACK\n";
		else
		{
			s += std::string("  PreAttackType = ") + (prefire == 0 ? "PER_SHOT" : prefire <= 2 ? "PER_CLIP" : "PER_ATTACK") + "\n";
			// (IDA round 14, 14.2.4) which of the original's two the engine's PER_ATTACK is: PER_TARGET 3, PER_POSITION 4
			if (prefire == 3 || prefire == 4)
				s += "  RA3PreAttackPer = " + std::to_string(prefire) + "\n";
		}
	}
	// (IDA round 14, 14.2.1) FinishAttackOnceStarted: its unit's attack keeps at what the weapon began (Weapon::ra3Finishing)
	if (ra3Rules && t.getBool("FinishAttackOnceStarted"))
		s += "  RA3FinishAttackOnceStarted = Yes\n";
	// (F3-3, IDA round 22 A 22.1.5) Flags ATTACK_NEEDS_LINE_OF_SIGHT (the template's +172 bit 4, E2 by the schema's
	// order): 69FED0's attack view test (RA3FsmTable.cpp, attackViewBlocker)
	if (ra3Rules && t.flagNamed("Flags", "ATTACK_NEEDS_LINE_OF_SIGHT"))
		s += "  RA3AttackNeedsLineOfSight = Yes\n";
	// OpenCNC (rules 4, E89 11-29; GGC_RA3_WEAPON_LOS_FLAG_OLD) flagNamed is never true for a weapon (no XmlView: see
	// IGNORE_WALL_RELATIONSHIP below), so RA3AttackNeedsLineOfSight above is never set; the flag by its bit too, WeaponFlagsType's
	// 4 (AssetTypeWeaponTemplate.xsd's order, NONE 0; 69FED0's Bit_at172(weapon, 4), E1), a key of its own: read only by the skirmish
	// AI micromanager's view test (RA3FsmTable.cpp RA3AI::attackViewBlocked, under rules 4); the units' own view tests as before
	if (ra3Rules && flagSet(t.getFlags("Flags", 1), 4))
		s += "  RA3LineOfSightFlag = Yes\n";
	// (r28 B 8.10, E1 + E2: the template's +172 bit 10, 713950 item 4) Flags IGNORE_WALL_RELATIONSHIP: a wall victim
	// (WALL_PIECE / WALL_HUB) passes the direct victim filter whatever the relationship (SovietCrushWeapon,
	// JapanEmperorMechaRushAttackWeapon): LogicPhysics.cpp ra3WeaponAffectsVictim. The weapon is no XmlView (flagNamed: never),
	// so its Flags word by the bit: WeaponFlagsType's 10 (AssetTypeWeaponTemplate.xsd's order, NONE 0)
	if (ra3Rules && flagSet(t.getFlags("Flags", 1), 10))
		s += "  RA3IgnoreWallRelationship = Yes\n";
	// (rules 4, result-A package 2 A; R40A-2 / R41B-1: the template's +297, the r25 parser, E2) HoldDuringReload: 7BDF60's
	// Reload disables its unit TEMPORARILY_BUSY till the reload's end (Weapon::reloadWithBonus; the dog's maul, the terror
	// drone's leap)
	if (ra3Rules && t.getBool("HoldDuringReload"))
		s += "  RA3HoldDuringReload = Yes\n";
	// (rules 4, result-A package 2 B; R40A-4 / R41B-2: Flags bit 9 FORCE_EMPTY_ENTIRE_CLIP, the template's +172 & 0x200, E2 by
	// the schema's order) 7AD5F0's Fire puts 77 IGNORE_AI_COMMAND on its unit till the FiringDuration is over (742510; the
	// Century bomber's bombs, the Shogun's guns): Weapon::privateFireWeapon
	if (ra3Rules && flagSet(t.getFlags("Flags", 1), 9))
		s += "  RA3ForceEmptyEntireClip = Yes\n";
	// OpenCNC (rules 4, E203 12-07, 8c RELOAD_STOPS: WPN-11 / R44C-18; Flags bit 5 RELOAD_WHEN_ATTACK_STOPS, the template's +172 & 0x20,
	// 742510's Bit_at172(+0x60, 5), E1 + E2 by the schema's order; 7 of Weapon.xml's 337) its Fire ending with rounds left and no fire
	// request enters the Reload (Weapon::ra3EnterAfterFire, GGC_RA3_RELOAD_STOPS_OLD)
	if (ra3Rules && flagSet(t.getFlags("Flags", 1), 5))
		s += "  RA3ReloadWhenAttackStops = Yes\n";
	// OpenCNC (rules 4, E178 12-06, WPN-19 / MCB1-5: Flags bit 7 NOT_ATTRACTED_BY_MAGNETS, the template's +172 & 0x80, 757060 E1; 189 of
	// Weapon.xml's 337) a black hole armor does not turn the unit firing it on itself (RA3MagneticEffectUpdate, GGC_RA3_MAGNET_PULL_OLD)
	if (ra3Rules && flagSet(t.getFlags("Flags", 1), 7))
		s += "  RA3NotAttractedByMagnets = Yes\n";
	// OpenCNC (rules 4 in use, E253 12-14, the fourth cycle's no. 3 SYNC_AMMO: R51-82 = R51E-14 / -15: Flags bit 1 SYNC_AMMO_ON_ACTIVATE, the
	// template's +0xAC & 2, 75A210 75A2D3, E2 by the schema's order; 2 of Weapon.xml's 337, "+SYNC_AMMO_ON_ACTIVATE" on their inheritFrom's
	// Flags: the compiled instance's word) put in its slot at a weapon set change it takes the rounds of the one before, at most its clip
	// (WeaponSet::updateWeaponSet, GGC_RA3_SYNC_AMMO_OLD)
	if (ra3Rules && flagSet(t.getFlags("Flags", 1), 1))
		s += "  RA3SyncAmmoOnActivate = Yes\n";
	// (round 24 B 24.3.1) 836700's weapon test: the template's byte +304 (stand-in: CapableOfFollowingWaypoints)
	if (ra3Rules && t.getBool("CapableOfFollowingWaypoints"))
		s += "  RA3CapableOfFollowingWaypoints = Yes\n";
	// (F10 third, round 25 B 25.4.1, E1 + E2) +304 is ChaseWeapon (the parser's store): 836700's weapon test reads it
	if (ra3Rules && t.getBool("ChaseWeapon"))
		s += "  RA3ChaseWeapon = Yes\n";
	// (rules 4, E145 12-04, the weapon package one: WPN-3; R44-A5 / R44C-25 / T26B-1, 6FE7D0 / 742470 / 725830 E1 + E2, t44w and
	// test26 E3) InstantLoadClipOnActivate (the template's +319): a new weapon of it has its clip full at once (742470); any other
	// with a clip starts empty and reloads first (725830): WeaponSet::updateWeaponSet, Weapon::ra3StartNew
	if (ra3Rules && t.getBool("InstantLoadClipOnActivate"))
		s += "  RA3InstantLoadClip = Yes\n";
	// (f3d, IDA round 23 B 23.3.3) 725950 / 713770's fields: the height bonus (RangeBonusMinHeight +12, RangeBonus +16,
	// RangeBonusPerFoot +20), RestrictedHeightRange (+168), UseCenterForRangeCheck (+325), ContactWeapon (+324): rules 4's
	// range test (RA3FsmTable.cpp objectInRange, Weapon::getRA3Reach)
	if (ra3Rules)
	{
		for (const char *field : {"RangeBonusMinHeight", "RangeBonus", "RangeBonusPerFoot", "RestrictedHeightRange"})
			if (t.getFloat(field) != 0)
				s += std::string("  RA3") + field + " = " + num(t.getFloat(field)) + "\n";
		if (t.getBool("UseCenterForRangeCheck"))
			s += "  RA3UseCenterForRangeCheck = Yes\n";
		if (t.getBool("ContactWeapon"))
			s += "  RA3ContactWeapon = Yes\n";
	}
	// what it can target (RequiredAntiMask): the air classes as the engine has them, and Red Alert 3's classes
	// of what is not in the air instead of the engine's AntiGround (Weapon.h, WEAPON_ANTI_RA3_SURFACE)
	s += antiLines(t);
	// RA3 audio events become engine audio events of the same name (Common/SageAudio.h)
	if (const Asset *fire = t.getRef("FireSound"))
		s += std::string("  FireSound = ") + fire->instanceName() + "\n";
	// (R5.12) once a clip, while it fires (on during its reloads unless FiringLoopSoundContinuesDuringReload is false)
	if (const Asset *clip = t.getRef("FireSoundPerClip"))
		s += std::string("  RA3FireSoundPerClip = ") + clip->instanceName() + "\n";
	if (const Asset *loop = t.getRef("FiringLoopSound"))
	{
		s += std::string("  RA3FiringLoopSound = ") + loop->instanceName() + "\n";
		if (!t.getBool("FiringLoopSoundContinuesDuringReload", true))
			s += "  RA3FiringLoopSoundStopsOnReload = Yes\n";
	}
	if (!fireFX.empty())
		s += "  FireFX = " + fireFX + "\n";
	s += effects;
	if (ra3Rules)
		s += "  RA3Nuggets = Yes\n" + nuggetChecks;
	s += "End\n\n";
	res.weaponIni += s;
	return name;
}

/// (multi-game 1.4.1) Command & Conquer 3's, Kane's Wrath's Tiberium economy (fields, crystals, harvesters, refineries,
/// storage) imported; GGC_CC3_ECONOMY_OLD=1: as before (to tell what it changes)
static bool cc3Economy()
{
	const bool old = GGC_LOGIC_ENV("GGC_CC3_ECONOMY_OLD") && GGC_LOGIC_ENV("GGC_CC3_ECONOMY_OLD")[0] == '1';
	return structuredGame(currentGame()) && !old;
}

/// (multi-game 1.3.17c2) a KindOf name in a filter as the engine knows it: Command & Conquer 3's, Kane's Wrath's NEUTRAL_TECH is
/// the engine's TECH_BUILDING, as their objects' (kindOf; Red Alert 3's filters as before)
static const char *filterKindName(const char *name)
{
	return structuredGame(currentGame()) && !strcmp(name, "NEUTRAL_TECH") ? "TECH_BUILDING" : name;
}
/// (rules 4, base package 2a M-09; R11.2 (4), E2: the filter 4E39C0 judges an object's every KindOf) every KindOf of the object
/// by the data's own names, those the engine has not got too ("RA3KindOf = ...": ThingTemplate::hasRA3KindOfBit,
/// WeaponObjectFilter); Red Alert 3 and Uprising only; "" when it has none
static std::string ra3KindOfLine(const TokenObject &t)
{
	if (currentGame() != Game::RedAlert3 && currentGame() != Game::Uprising)
		return std::string();
	const std::vector<uint32_t> kind = t.getFlags("KindOf", KindOfWords);
	std::string s;
	for (const EnumName *e = KindOfNames; e->name; ++e)
		if (flagSet(kind, e->value))
			s += std::string(" ") + e->name;
	return s.empty() ? s : "  RA3KindOf =" + s + "\n";
}


/// a Red Alert 3 ObjectFilter as the engine's filter line (GameLogic/WeaponEffect.h WeaponObjectFilter): the rule,
/// +KINDOF / -KINDOF, relationships, +STATUS: / -STATUS:, +THING: / -THING:; the engine leaves out names it does
/// not know
std::string Importer::objectFilter(const TokenObject &f)
{
	// ObjectFilterRule: UNPARSED, ALL, ANY, NONE (the default). (R11.2 (1)) UNPARSED as itself (no object passes the
	// KindOf step; before: NONE, the same without included KindOfs)
	static const char *const RULES[] = {"UNPARSED", "ALL", "ANY", "NONE"};
	const int rule = f.has("Rule") ? f.getInt("Rule", 3) : 3;
	std::string s = RULES[rule >= 0 && rule < 4 ? rule : 3];
	auto kinds = [&](const char *field, const char *sign)
	{
		const std::vector<uint32_t> words = f.getFlags(field, KindOfWords);
		for (const EnumName *e = KindOfNames; e->name; ++e)
			if (flagSet(words, e->value))
				s += std::string(" ") + sign + filterKindName(e->name);
	};
	kinds("Include", "+");
	kinds("Exclude", "-");
	// ObjectFilterRelationship: ALLIES, ENEMIES, NEUTRAL, SAME_PLAYER
	static const char *const RELATIONS[] = {"ALLIES", "ENEMIES", "NEUTRAL", "SAME_PLAYER"};
	const std::vector<uint32_t> rel = f.getFlags("Relationship", 1);
	for (int i = 0; i < 4; ++i)
		if (flagSet(rel, i))
			s += std::string(" ") + RELATIONS[i];
	auto statuses = [&](const char *field, const char *sign)
	{
		const std::vector<uint32_t> words = f.getFlags(field, ObjectStatusWords);
		for (const EnumName *e = ObjectStatusNames; e->name; ++e)
			if (flagSet(words, e->value))
				s += std::string(" ") + sign + "STATUS:" + e->name;
	};
	statuses("StatusBitFlags", "+");
	statuses("StatusBitFlagsExclude", "-");
	auto things = [&](const char *field, const char *sign)
	{
		for (uint32_t off : f.valueList(field))
		{
			const Asset *a = f.asset()->reference(off);
			if (!a && opt.find)
				a = opt.find("GameObject", f.u32At(off));
			if (a)
				s += std::string(" ") + sign + "THING:" + objectName(a->instanceName());
			else if (isUprisingData() && f.u32At(off) != 0)
			{
				const char *compatOld = GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD");
				const char *linOld = GGC_LOGIC_ENV("GGC_RAU_LINEAR_FILTER_OLD");
				if (!(compatOld && compatOld[0] == '1') && !(linOld && linOld[0] == '1'))
				{
					char hb[24];
					snprintf(hb, sizeof(hb), "0x%08X", (unsigned)f.u32At(off));
					s += std::string(" ") + sign + "THINGHASH:" + hb;
				}
			}
		}
	};
	things("IncludeThing", "+");
	things("ExcludeThing", "-");
	return s;
}

/// (rules 4, base package 1 / M-43; IDA r27 sm27.c AA31C0 / 6E0740 / 71BC40 and 8B2330, r38 B R38-12 A867A0) the rest of Red Alert
/// 3's assisted placement, read by the interface under rules 4 only (RA3PlacementAssist, GameClient/RA3GameAPI.h; the keys:
/// GameLogic/Module/DockUpdate.h): an AssistedPlacementInfoBehavior's (an ore node's) AllowShrouded (written only when
/// false: the XSD's default true), PlacementRestriction (FilterRadius, its RestrictedObjectFilter: "-" none) and each
/// HintObject in order (HintDisplayObject: "-" not found, HintOpacity, HintUsesShaders, PlayerTemplate: "-" any, its
/// ObjectFilter); an AssistedPlacementBehavior's (a refinery's) PlacementHint, SnappingDistance, RequirementObjectFilter.
/// "" for other modules
std::string Importer::assistedPlacementKeys(const TokenObject &n)
{
	std::string s;
	if (n.isType("AssistedPlacementInfoBehavior"))
	{
		if (n.has("AllowShrouded") && !n.getBool("AllowShrouded", true))
			s += "    RA3PlacementAllowShrouded = No\n";
		const TokenObject r = n.object("PlacementRestriction");
		if (r.valid())
		{
			const TokenObject f = r.object("RestrictedObjectFilter");
			s += "    RA3PlacementRestriction = " + num(r.getFloat("FilterRadius", 0)) + " " + (f.valid() ? objectFilter(f) : std::string("-")) + "\n";
		}
		for (const TokenObject &h : n.list("HintObject"))
		{
			const Asset *shown = ref(h, "HintDisplayObject", "GameObject");
			const Asset *pt = ref(h, "PlayerTemplate", "PlayerTemplate");
			const TokenObject f = h.object("ObjectFilter");
			s += "    RA3PlacementHintObject = " + (shown ? objectName(shown->instanceName()) : std::string("-")) + " " +
			     num(h.getFloat("HintOpacity", 1)) + " " + (h.getBool("HintUsesShaders", false) ? "Yes" : "No") + " " +
			     (pt ? std::string(pt->instanceName()) : std::string("-")) + (f.valid() ? " " + objectFilter(f) : std::string()) + "\n";
		}
	}
	else if (n.isType("AssistedPlacementBehavior"))
	{
		static const char *const HINTS[] = {"NONE", "FACING_TOWARDS", "FACING_AWAY", "ALLOW_SHROUDED"};
		const std::vector<uint32_t> flags = n.getFlags("PlacementHint", 1);
		std::string hint;
		for (int k = 0; k < 4; ++k)
			if (flagSet(flags, k))
				hint += std::string(" ") + HINTS[k];
		s += "    RA3PlacementHint =" + (hint.empty() ? std::string(" NONE") : hint) + "\n";
		s += "    RA3SnappingDistance = " + num(n.getFloat("SnappingDistance", 0)) + "\n";
		const TokenObject f = n.object("RequirementObjectFilter");
		if (f.valid())
			s += "    RA3PlacementRequirement = " + objectFilter(f) + "\n";
	}
	return s;
}

/// (R6.8 (3)) an ObjectFilterAsset's filter, as objectFilter: an "Xml" type, read by field name (its Filter: Rule,
/// Relationship, Include and Exclude (KindOf sets), StatusBitFlags and StatusBitFlagsExclude, IncludeThing and
/// ExcludeThing (GameObject weak references); the game's layout: Uprising's KindOf sets are a word longer)
std::string Importer::objectFilterAsset(const Asset &a)
{
	const TokenObject f = a.data ? TokenObject::root(a).object("Filter") : TokenObject();
	if (!f.valid())
		return std::string();
	static const char *const RULES[] = {"UNPARSED", "ALL", "ANY", "NONE"};
	const uint32_t rule = f.has("Rule") ? f.getU32("Rule") : 3;
	std::string s = RULES[rule < 4 ? rule : 3];
	for (const char *sign : {"+", "-"})
	{
		const std::vector<uint32_t> kinds = f.getFlags(sign[0] == '+' ? "Include" : "Exclude", KindOfWords);
		for (const EnumName *e = KindOfNames; e->name; ++e)
			if (flagSet(kinds, e->value))
				s += std::string(" ") + sign + filterKindName(e->name);
	}
	static const char *const RELATIONS[] = {"ALLIES", "ENEMIES", "NEUTRAL", "SAME_PLAYER"};
	const uint32_t rel = f.getU32("Relationship");
	for (int i = 0; i < 4; ++i)
		if (rel & (1u << i))
			s += std::string(" ") + RELATIONS[i];
	for (const char *sign : {"+", "-"})
	{
		const char *field = sign[0] == '+' ? "StatusBitFlags" : "StatusBitFlagsExclude";
		if (!f.has(field))
			continue;
		const std::vector<uint32_t> st = f.getFlags(field, ObjectStatusWords);
		for (const EnumName *e = ObjectStatusNames; e->name; ++e)
			if (flagSet(st, e->value))
				s += std::string(" ") + sign + "STATUS:" + e->name;
	}
	for (const char *sign : {"+", "-"})
		for (uint32_t id : f.ids(sign[0] == '+' ? "IncludeThing" : "ExcludeThing"))
			if (const Asset *g = opt.find ? opt.find("GameObject", id) : nullptr)
				s += std::string(" ") + sign + "THING:" + objectName(g->instanceName());
	return s;
}

/// a nugget's filter line: its SpecialObjectFilter, and the statuses ForbiddenTargetObjectStatus forbids (empty: none)
std::string Importer::nuggetFilter(const TokenObject &n)
{
	const TokenObject f = n.object("SpecialObjectFilter");
	std::string s = f.valid() ? objectFilter(f) : std::string();
	const std::vector<uint32_t> forbid = n.getFlags("ForbiddenTargetObjectStatus", ObjectStatusWords);
	for (const EnumName *e = ObjectStatusNames; e->name; ++e)
		if (flagSet(forbid, e->value))
			s += std::string(s.empty() ? "ALL" : "") + " -STATUS:" + e->name;
	return s;
}

/// (multi-game 1.3.17b) Command & Conquer 3's, Kane's Wrath's special power's targets as a filter line (objectFilter): its
/// template's ObjectFilter (UNPARSED: none) and the statuses DisallowedTargetObjectStatus forbids; empty: none
std::string Importer::powerFilter(uint32_t spId)
{
	const Asset *sp = spId && opt.find ? opt.find("SpecialPowerTemplate", spId) : nullptr;
	const TokenObject t = sp && sp->data ? TokenObject::root(*sp) : TokenObject();
	if (!t.valid())
		return std::string();
	const TokenObject f = t.object("ObjectFilter");
	std::string s;
	if (f.valid() && f.has("Rule") && f.getInt("Rule", 3) != 0)
		s = objectFilter(f);
	const std::vector<uint32_t> forbid = t.getFlags("DisallowedTargetObjectStatus", ObjectStatusWords);
	for (const EnumName *e = ObjectStatusNames; e->name; ++e)
		if (flagSet(forbid, e->value))
			s += std::string(s.empty() ? "ALL" : "") + " -STATUS:" + e->name;
	return s;
}

/// (multi-game 1.3.17c1) Command & Conquer 3's, Kane's Wrath's special power's TargetType (SpecialPowerTemplateTargetType,
/// in the schema's order): LOCATION, OBJECT, OBJECT_OR_LOCATION, NONE; empty: not known
std::string Importer::powerTargets(uint32_t spId)
{
	const Asset *sp = spId && opt.find ? opt.find("SpecialPowerTemplate", spId) : nullptr;
	const TokenObject t = sp && sp->data ? TokenObject::root(*sp) : TokenObject();
	static const char *const TARGETS[] = {"LOCATION", "OBJECT", "OBJECT_OR_LOCATION", "NONE"};
	const int k = t.valid() && t.has("TargetType") ? t.getInt("TargetType", -1) : -1;
	return k >= 0 && k < 4 ? TARGETS[k] : std::string();
}

/// (R6.3) a Red Alert 3 LogicCommandSet as the engine's CommandSet (named RA3CS_<name>): its UNIT_BUILD commands (a
/// factory's units, imported too) as CommandButtons (RA3CB_<command>); the others (construction, upgrades,
/// abilities, stances...): later (R6.4, R6.5, R6.7). "Xml" types, read by field name: LogicCommandSet Cmd (the
/// commands' references); LogicCommand Type, Upgrade, Object (optional references)
std::string Importer::commandSet(const Asset &cs)
{
	const std::string name = std::string(nameTag()) + "CS_" + cs.instanceName();
	if (done.count("C:" + name))
		return name;
	done.insert("C:" + name);
	if (!cs.data)
		return std::string();
	const TokenObject t = TokenObject::root(cs);
	const int UNIT_BUILD = enumValue(LogicCommandTypeNames, "UNIT_BUILD");
	const int YARD_CONSTRUCT = enumValue(LogicCommandTypeNames, "CONSTRUCTION_YARD_CONSTRUCT");
	const int OBJECT_UPGRADE = enumValue(LogicCommandTypeNames, "OBJECT_UPGRADE");
	const int PLAYER_UPGRADE = enumValue(LogicCommandTypeNames, "PLAYER_UPGRADE");
	std::string set;
	std::vector<std::pair<int, std::string> > setSlots;
	int slot = 0;
	for (uint32_t off : t.valueList("Cmd"))
	{
		const Asset *cmd = refAt(cs, off, "LogicCommand");
		if (!cmd || !cmd->data)
			continue;
		const TokenObject c = TokenObject::root(*cmd);
		++slot;   // (the slot it has in Red Alert 3's set, used or not)
		// (R6.4) a construction yard's building (built, then put down: RA3ConstructionQueue) as the engine's
		// DOZER_CONSTRUCT, which BuildAssistant::isPossibleToMakeUnit takes for a building
		const int type = c.getInt("Type");
		// (R6.5) an upgrade to research: the engine's OBJECT_UPGRADE / PLAYER_UPGRADE (the Allied security clearance, a
		// Japanese factory's tech); those of a special power (the protocols): R6.7
		if (type == OBJECT_UPGRADE || type == PLAYER_UPGRADE)
		{
			const uint32_t upSlot = c.offset("Upgrade");
			const Asset *up = upSlot ? refAt(*cmd, upSlot, "UpgradeTemplate") : nullptr;
			if (!up)
				continue;
			const std::string button = std::string(nameTag()) + "CB_" + cmd->instanceName();
			if (!done.count("B:" + button))
			{
				done.insert("B:" + button);
				const std::string upName = upgrade(up->instanceId);
				if (opt.directBinaryTemplates)
				{
					BinaryCommandButtonItem b;
					b.name = button;
					b.kind = type == OBJECT_UPGRADE ? BinaryCommandButtonItem::CMD_OBJECT_UPGRADE : BinaryCommandButtonItem::CMD_PLAYER_UPGRADE;
					b.targetName = upName;
					res.binaryCommandButtons.push_back(std::move(b));
				}
				else
				{
					res.commandIni += "CommandButton " + button + "\n  Command = " + (type == OBJECT_UPGRADE ? "OBJECT_UPGRADE" : "PLAYER_UPGRADE") +
					                  "\n  Upgrade = " + upName + "\nEnd\n\n";
				}
			}
			if (opt.directBinaryTemplates)
				setSlots.push_back(std::make_pair(slot, button));
			else
				set += "  " + std::to_string(slot) + " = " + button + "\n";
			continue;
		}
		if (type != UNIT_BUILD && type != YARD_CONSTRUCT)
			continue;
		const uint32_t objSlot = c.offset("Object");
		const Asset *what = objSlot ? refAt(*cmd, objSlot, "GameObject") : nullptr;
		if (!what)
			continue;
		const std::string button = std::string(nameTag()) + "CB_" + cmd->instanceName();
		const std::string unit = createdObject(*what);
		// (each button where it is first defined: a set imported meanwhile with the objects -- a construction yard's
		// crane -- may name it)
		if (!done.count("B:" + button))
		{
			done.insert("B:" + button);
			if (opt.directBinaryTemplates)
			{
				BinaryCommandButtonItem b;
				b.name = button;
				b.kind = type == YARD_CONSTRUCT ? BinaryCommandButtonItem::CMD_DOZER_CONSTRUCT : BinaryCommandButtonItem::CMD_UNIT_BUILD;
				b.targetName = unit;
				res.binaryCommandButtons.push_back(std::move(b));
			}
			else
			{
				res.commandIni += "CommandButton " + button + "\n  Command = " + (type == YARD_CONSTRUCT ? "DOZER_CONSTRUCT" : "UNIT_BUILD") +
				           "\n  Object = " + unit + "\nEnd\n\n";
			}
		}
		if (type == YARD_CONSTRUCT)
			constructionSets.insert(name);
		if (opt.directBinaryTemplates)
			setSlots.push_back(std::make_pair(slot, button));
		else
			set += "  " + std::to_string(slot) + " = " + button + "\n";
	}
	if (opt.directBinaryTemplates)
	{
		if (setSlots.empty())
			return std::string();
		BinaryCommandSetItem csItem;
		csItem.name = name;
		csItem.slots = std::move(setSlots);
		res.binaryCommandSets.push_back(std::move(csItem));
		return name;
	}
	if (set.empty())
		return std::string();
	res.commandIni += "CommandSet " + name + "\n" + set + "End\n\n";
	return name;
}

/// a Red Alert 3 FXList as an engine FXList with one RA3FXList nugget: the Red Alert 3 effects code
/// plays it (its particle systems, sounds, view shakes)
std::string Importer::fxList(const Asset &fx)
{
	const std::string name = std::string(nameTag()) + "FX_" + fx.instanceName();
	if (done.count("F:" + name))
		return name;
	done.insert("F:" + name);
	const TokenObject root = TokenObject::root(fx);
	const bool playEvenIfShrouded = root.valid() && root.getBool("PlayEvenIfShrouded");
	for (const TokenObject &n : root.list("NuggetList"))
	{
		if (n.isType("RayEffectFXNugget"))
		{
			if (const Asset *go = ref(n, "Thing", "GameObject"))
				object(*go);
		}
		else if (n.isType("LaserFXNugget"))
		{
			if (const Asset *go = ref(n, "LaserTemplate", "GameObject"))
				object(*go);
		}
	}
	if (opt.directBinaryTemplates)
	{
		BinaryFXListItem item;
		item.name = name;
		item.fxListId = fx.instanceId;
		item.playEvenIfShrouded = playEvenIfShrouded;
		res.binaryFXLists.push_back(std::move(item));
		return name;
	}
	res.fxListIni += "FXList " + name + "\n";
	if (playEvenIfShrouded)
		res.fxListIni += "  PlayEvenIfShrouded = Yes\n";
	res.fxListIni += "  RA3FXList\n    FXList = " + hex(fx.instanceId) + "\n  End\nEnd\n\n";
	return name;
}

// OpenCNC (rules 4, E128 12-01, the OCL package 1) the original's frames of a time, truncated (defined below)
static std::string ra3TruncatedMs(float seconds, int minFrames);
static uint32_t ra3TruncatedMsU32(float seconds, int minFrames);
// OpenCNC (rules 4, E179 12-06, the seconds-to-frames package: BHR-7) a LifetimeUpdate's rules-4 times (defined below)
void ra3LifetimeR4Lines(std::string &out, float minSeconds, float maxSeconds);
// OpenCNC (rules 4, E188 / E194 12-07, the playtest package: R48C-7) a LifetimeUpdate dying NONE as the original's (defined below)
void ra3LifetimeNoneLine(std::string &out, int deathType);
// OpenCNC (rules 4, E220 12-08, 10'-e DISGUISE_INSTANT: R48C-9) a disguise's StealthUpdate without a transition (defined below)
void ra3DisguiseInstantLine(std::string &out);
// OpenCNC (rules 4, E233 12-12, L7 FIELD_FIRESTATUS: R49A-5) the Mirage field's StealthUpdate: the default ForbiddenConditions (defined below)
void ra3FieldFireStatusLine(std::string &out);
// OpenCNC (rules 4, E204 12-08, the damage leftovers 8f-1: POWER_NUGGET) a SpecialPower module's IdleWhenStartingPower (defined below)
void ra3IdleWhenStartingLine(std::string &out, const TokenObject &m);
// OpenCNC (rules 4, E234 12-12, P1 REFINE_STEP: R50C-2) a miner's DeliveryCapacity for its SupplyTruckAIUpdate (defined below)
void ra3MinerCapacityLine(std::string &out, const TokenObject &miner);
// OpenCNC (rules 4, E215 12-08, 9-2b SPAWN_KILL / ASSIGN_SLAVES) a SpawnBehavior's kill keys; whether AssignSlavesTargetObjectSpecialPower is
// imported (defined below)
void ra3SpawnKillLines(std::string &out, const TokenObject &m);
bool ra3AssignSlavesImport();

/// a Red Alert 3 ObjectCreationList as the engine's (GameLogic/ObjectCreationList.h): its CreateObject nuggets, the
/// objects imported too (createdObject); the other kinds of nugget and the ones that give orders: not yet. atTarget:
/// its first nugget makes its objects where the shot lands (CREATE_AT_TARGET). Empty: nothing the engine can make.
std::string Importer::ocl(const Asset &a, bool &atTarget, OclOrders *orders)
{
	const std::string name = std::string(nameTag()) + "OCL_" + a.instanceName();
	atTarget = false;
	// an "Xml" type, read by field name: its nugget lists; the nuggets are stored inline
	if (!a.data)
		return std::string();
	const TokenObject t = TokenObject::root(a);
	// a Vector3's X, Y and Z (inline, or behind a pointer when optional)
	auto xyz = [&](const TokenObject &n, const char *field) -> std::string
	{
		const uint32_t off = n.offset(field);
		return off ? "X:" + num(n.floatAt(off)) + " Y:" + num(n.floatAt(off + 4)) + " Z:" + num(n.floatAt(off + 8)) : std::string();
	};
	auto xyzRaw = [&](const TokenObject &n, const char *field, float &ox, float &oy, float &oz) -> bool
	{
		const uint32_t off = n.offset(field);
		if (!off)
			return false;
		ox = n.floatAt(off);
		oy = n.floatAt(off + 4);
		oz = n.floatAt(off + 8);
		return true;
	};
	auto clampMsU32 = [](float sec) -> uint32_t
	{
		const int ms = (int)roundf(sec * 1000.0f);
		return ms > 0 ? (uint32_t)ms : 0u;
	};
	BinaryOCLItem binItem;
	binItem.name = name;
	bool hasAnyNugget = false;
	std::string nuggets;
	// FireWeapon (FireWeaponNugget): Weapon (WeaponRef) -> engine FireWeapon (ra3OrderKind 1)
	for (const TokenObject &n : t.list("FireWeapon"))
	{
		if (const Asset *w = ref(n, "Weapon", "WeaponTemplate"))
		{
			const std::string wn = weapon(*w);
			if (!wn.empty())
			{
				hasAnyNugget = true;
				if (opt.directBinaryTemplates)
					binItem.fireWeapons.push_back(wn);
				else
					nuggets += "  FireWeapon\n    Weapon = " + wn + "\n  End\n";
			}
		}
	}
	// Attack (AttackNugget): NumberOfShots, WeaponSlot, DeliveryDecalRadius -> engine Attack (ra3OrderKind 2)
	for (const TokenObject &n : t.list("Attack"))
	{
		static const char *const SLOTS[] = {
			"PRIMARY", "SECONDARY", "TERTIARY", "RA3_SLOT4", "RA3_SLOT5", "RA3_SLOT6", "RA3_SLOT7", "RA3_SLOT8", "RA3_SLOT9"};
		const int ws = n.getInt("WeaponSlot", 0);
		hasAnyNugget = true;
		if (opt.directBinaryTemplates)
		{
			BinaryOCLAttackNugget an;
			an.numberOfShots = (int)(n.getU32("NumberOfShots") ? n.getU32("NumberOfShots") : 1u);
			an.weaponSlot = (ws >= 0 && ws < 9) ? ws : 0;
			an.deliveryDecalRadius = n.getFloat("DeliveryDecalRadius") > 0.0f ? n.getFloat("DeliveryDecalRadius") : 0.0f;
			binItem.attacks.push_back(an);
		}
		else
		{
			std::string c = "  Attack\n";
			c += "    NumberOfShots = " + std::to_string(n.getU32("NumberOfShots") ? n.getU32("NumberOfShots") : 1u) + "\n";
			if (ws >= 0 && ws < 9)
				c += std::string("    WeaponSlot = ") + SLOTS[ws] + "\n";
			if (n.getFloat("DeliveryDecalRadius") > 0.0f)
				c += "    DeliveryDecalRadius = " + num(n.getFloat("DeliveryDecalRadius")) + "\n";
			c += "  End\n";
			nuggets += c;
		}
	}
	// (R6.7 (5)) StrafeAreaSquad (StrafeAreaNugget): CreateObject (a weak reference), Count, Height, DistanceFromTarget,
	// InterOffset, IntraOffset (Vector3s), MaintainOffestToTarget: the engine's RA3StrafeAreaSquad (each plane always goes
	// for its own point)
	for (const TokenObject &n : t.list("StrafeAreaSquad"))
	{
		const Asset *go = opt.find ? opt.find("GameObject", n.getId("CreateObject")) : nullptr;
		if (!go)
			continue;
		const std::string objName = createdObject(*go);
		hasAnyNugget = true;
		if (opt.directBinaryTemplates)
		{
			BinaryOCLStrafeNugget sn;
			sn.objectName = objName;
			sn.count = (int)(n.getU32("Count") ? n.getU32("Count") : 1u);
			sn.height = n.getFloat("Height");
			sn.distanceFromTarget = n.getFloat("DistanceFromTarget");
			sn.hasInterOffset = xyzRaw(n, "InterOffset", sn.interX, sn.interY, sn.interZ);
			sn.hasIntraOffset = xyzRaw(n, "IntraOffset", sn.intraX, sn.intraY, sn.intraZ);
			sn.maintainOffsetToTarget = n.getBool("MaintainOffestToTarget", true);
			binItem.strafes.push_back(std::move(sn));
		}
		else
		{
			std::string c = "  RA3StrafeAreaSquad\n    ObjectName = " + objName + "\n";
			c += "    Count = " + std::to_string(n.getU32("Count") ? n.getU32("Count") : 1u) + "\n";
			c += "    Height = " + num(n.getFloat("Height")) + "\n    DistanceFromTarget = " + num(n.getFloat("DistanceFromTarget")) + "\n";
			const std::string inter = xyz(n, "InterOffset"), intra = xyz(n, "IntraOffset");
			if (!inter.empty())
				c += "    InterOffset = " + inter + "\n";
			if (!intra.empty())
				c += "    IntraOffset = " + intra + "\n";
			if (!n.getBool("MaintainOffestToTarget", true))
				c += "    MaintainOffsetToTarget = No\n";
			c += "  End\n";
			nuggets += c;
		}
	}
	// (R6.7 (4)) ParabolicCurve (ParabolicCurveNugget): Options (TRACK_TARGET_OBJECT), CreateObject (a weak reference),
	// InitialDelay, ApproachTime (seconds), Start- and EndDistanceFromTarget, CruiseHeight, AttackHeight, ApproachRoll,
	// LeaveRoll, Offset (a Vector3): the engine's RA3ParabolicCurve (the rolls are for the eye)
	for (const TokenObject &n : t.list("ParabolicCurve"))
	{
		const Asset *go = opt.find ? opt.find("GameObject", n.getId("CreateObject")) : nullptr;
		if (!go)
			continue;
		const std::string objName = createdObject(*go);
		hasAnyNugget = true;
		if (opt.directBinaryTemplates)
		{
			BinaryOCLParabolicNugget pn;
			pn.objectName = objName;
			pn.initialDelayMs = clampMsU32(n.getFloat("InitialDelay"));
			pn.approachTimeMs = clampMsU32(n.getFloat("ApproachTime"));
			pn.ra3InitialDelaySeconds = n.getFloat("InitialDelay");
			pn.ra3ApproachSeconds = n.getFloat("ApproachTime");
			pn.ra3ApproachRoll = n.getFloat("ApproachRoll");
			pn.ra3LeaveRoll = n.getFloat("LeaveRoll");
			pn.startDistance = n.getFloat("StartDistanceFromTarget");
			pn.endDistance = n.getFloat("EndDistanceFromTarget");
			pn.cruiseHeight = n.getFloat("CruiseHeight");
			pn.attackHeight = n.getFloat("AttackHeight");
			pn.hasOffset = xyzRaw(n, "Offset", pn.offsetX, pn.offsetY, pn.offsetZ);
			pn.trackTarget = n.flagNamed("Options", "TRACK_TARGET_OBJECT");
			binItem.parabolics.push_back(std::move(pn));
		}
		else
		{
			std::string c = "  RA3ParabolicCurve\n    ObjectName = " + objName + "\n";
			c += "    InitialDelay = " + num(roundf(n.getFloat("InitialDelay") * 1000)) + "\n";
			c += "    ApproachTime = " + num(roundf(n.getFloat("ApproachTime") * 1000)) + "\n";
			// OpenCNC (rules 4, E146 12-04, spec A / R46A-1: 73D8E0 keeps them as seconds, 7B9F60 rolls in radians) read only under rules 4
			// (GGC_RA3_PP_CURVE_OLD)
			c += "    RA3InitialDelaySeconds = " + rawNum(n.getFloat("InitialDelay")) + "\n    RA3ApproachSeconds = " + rawNum(n.getFloat("ApproachTime")) + "\n";
			c += "    RA3ApproachRoll = " + rawNum(n.getFloat("ApproachRoll")) + "\n    RA3LeaveRoll = " + rawNum(n.getFloat("LeaveRoll")) + "\n";
			c += "    StartDistance = " + num(n.getFloat("StartDistanceFromTarget")) + "\n    EndDistance = " +
			     num(n.getFloat("EndDistanceFromTarget")) + "\n";
			c += "    CruiseHeight = " + num(n.getFloat("CruiseHeight")) + "\n    AttackHeight = " + num(n.getFloat("AttackHeight")) + "\n";
			const std::string offset = xyz(n, "Offset");
			if (!offset.empty())
				c += "    Offset = " + offset + "\n";
			if (n.flagNamed("Options", "TRACK_TARGET_OBJECT"))
				c += "    TrackTarget = Yes\n";
			c += "  End\n";
			nuggets += c;
		}
	}
	// (R6.7 (3)) FlingObject (FlingObjectNugget): CreateObject (a weak reference), Speed (a Red Alert 3 logic frame: 1/15
	// s), Count, Offset (a Vector3), DistanceFromTarget and AngleAroundTarget (RealRanges; degrees), DistanceAtTarget (a
	// RealRange): the engine's RA3FlingObject
	for (const TokenObject &n : t.list("FlingObject"))
	{
		const Asset *go = opt.find ? opt.find("GameObject", n.getId("CreateObject")) : nullptr;
		if (!go)
			continue;
		flung.insert(go->instanceId);
		const std::string objName = createdObject(*go);
		hasAnyNugget = true;
		if (opt.directBinaryTemplates)
		{
			BinaryOCLFlingNugget fn;
			fn.objectName = objName;
			fn.count = (int)(n.getU32("Count") ? n.getU32("Count") : 1u);
			fn.hasOffset = xyzRaw(n, "Offset", fn.offsetX, fn.offsetY, fn.offsetZ);
			const uint32_t dist = n.offset("DistanceFromTarget"), angle = n.offset("AngleAroundTarget");
			fn.distanceMin = n.floatAt(dist);
			fn.distanceMax = n.floatAt(dist + 4);
			fn.angleMin = n.floatAt(angle);
			fn.angleMax = n.floatAt(angle + 4);
			if (const uint32_t at = n.offset("DistanceAtTarget"))
			{
				fn.hasLandDistance = true;
				fn.landMin = n.floatAt(at);
				fn.landMax = n.floatAt(at + 4);
			}
			fn.ra3UsePrimaryForOffsets = n.getBool("UsePrimaryObjectForOffsets");
			fn.speed = n.getFloat("Speed") * (ballisticOldImport() ? 0.5f : 1.0f);
			fn.height = n.getFloat("Height");
			if (n.getFloat("InitialDelay") > 0.0f)
			{
				fn.hasInitialDelay = true;
				fn.initialDelayMs = clampMsU32(n.getFloat("InitialDelay"));
			}
			binItem.flings.push_back(std::move(fn));
		}
		else
		{
			std::string c = "  RA3FlingObject\n    ObjectName = " + objName + "\n";
			c += "    Count = " + std::to_string(n.getU32("Count") ? n.getU32("Count") : 1u) + "\n";
			const std::string offset = xyz(n, "Offset");
			if (!offset.empty())
				c += "    Offset = " + offset + "\n";
			const uint32_t dist = n.offset("DistanceFromTarget"), angle = n.offset("AngleAroundTarget");
			c += "    DistanceMin = " + num(n.floatAt(dist)) + "\n    DistanceMax = " + num(n.floatAt(dist + 4)) + "\n";
			c += "    AngleMin = " + num(n.floatAt(angle)) + "\n    AngleMax = " + num(n.floatAt(angle + 4)) + "\n";
			if (const uint32_t at = n.offset("DistanceAtTarget"))
				c += "    LandMin = " + num(n.floatAt(at)) + "\n    LandMax = " + num(n.floatAt(at + 4)) + "\n";
			// OpenCNC (rules 4, E150 12-05, OC-7 / OC-5 (d); 75D740, E1) UsePrimaryObjectForOffsets; DistanceAtTarget given (without it the
			// original lands at the centre and draws nothing); read only under rules 4 (GGC_RA3_FLING_PRIMARY_OLD)
			if (n.getBool("UsePrimaryObjectForOffsets"))
				c += "    RA3UsePrimaryForOffsets = Yes\n";
			if (n.offset("DistanceAtTarget"))
				c += "    RA3HasLandDistance = Yes\n";
			// (P2) the curve's speed: a sample (a logic frame) as it is; GGC_RA3_BALLISTIC_OLD=1: halved, as when the logic ran
			// at 30 frames a second (a straight flight)
			c += "    Speed = " + num(n.getFloat("Speed") * (ballisticOldImport() ? 0.5f : 1.0f)) + "\n";
			if (n.getFloat("Height") != 0.0f)
				c += "    Height = " + num(n.getFloat("Height")) + "\n";
			// (V3 of the comparison with the original) InitialDelay (seconds): the Proton Collider's five beams, one a second
			if (n.getFloat("InitialDelay") > 0.0f)
				c += "    InitialDelay = " + num(roundf(n.getFloat("InitialDelay") * 1000)) + "\n";
			c += "  End\n";
			nuggets += c;
		}
	}
	bool first = true;
	for (const TokenObject &n : t.list("CreateObject"))
	{
		const std::vector<uint32_t> options = n.getFlags("Options", OCNuggetOptionWords);
		const std::vector<uint32_t> disposition = n.getFlags("Disposition", DispositionWords);
		auto option = [&](const char *o) { return flagSet(options, enumValue(OCNuggetOptionNames, o)); };
		auto disp = [&](const char *d) { return flagSet(disposition, enumValue(DispositionNames, d)); };
		if (first)
			atTarget = option("CREATE_AT_TARGET");
		first = false;
		// (R6.6) attack and come back: where the orders can be given (a weapon's OCL); the others (move, attach, special
		// power: the protocols' planes, R6.7) not yet
		const bool attackReturn = option("ISSUE_ATTACK_AFTER_CREATION") || option("RETURN_TO_SOURCE");
		// (R6.7) attached to the primary object (a weapon's OCL: the irradiated unit's damage dealer, the point defense drone)
		const bool attach = option("ATTACH_TO_SOURCE");
		// (R6.7 (5)) a move it makes with its StrafeAreaUpdate (MOVE_USES_STRAFE_UPDATE: the Surveillance Sweep, to the
		// target: RA3StrafeMove); one where it is made at the target (the balloons') goes nowhere
		const bool strafeMove = option("ISSUE_MOVE_AFTER_CREATION") && option("MOVE_USES_STRAFE_UPDATE");
		const bool moveInPlace = option("ISSUE_MOVE_AFTER_CREATION") && option("CREATE_AT_TARGET") && !strafeMove;
		// OpenCNC (rules 4, E128 12-01, OC-1; 7CFBB0 / 7CFE10, E1; R43B-3) the general ISSUE_MOVE_AFTER_CREATION (the Terror Drone
		// Eggs, the rising balloon): kept, made under rules 4 only (RA3OrdersR4Only; what it makes only named here, defined last
		// by RA3Game's prepareMap: the others' template numbers stay); Red Alert 3, Uprising. GGC_RA3_OCL_MOVE_OLD=1: dropped, as
		// before
		const bool oclMoveOld = GGC_LOGIC_ENV("GGC_RA3_OCL_MOVE_OLD") && GGC_LOGIC_ENV("GGC_RA3_OCL_MOVE_OLD")[0] == '1';
		const bool fireSpecialPower = option("FIRE_SPECIAL_POWER");
		const bool ordersR4Only = (currentGame() == Game::RedAlert3 || currentGame() == Game::Uprising) &&
								  ((option("ISSUE_MOVE_AFTER_CREATION") && !strafeMove && !moveInPlace) || fireSpecialPower) &&
								  !oclMoveOld && !((attackReturn || attach) && !orders);
		if (!ordersR4Only && ((option("ISSUE_MOVE_AFTER_CREATION") && !strafeMove && !moveInPlace) || fireSpecialPower ||
			((attackReturn || attach) && !orders)))
		{
			res.notes.push_back(std::string(a.name) + ": a CreateObject that gives orders (attack, move, return, attach, special power: not yet)");
			continue;
		}
		// the objects: GameObject weak references (name hashes)
		const std::vector<uint32_t> objects = n.ids("CreateObject");
		// (R6.7 (5)) FALL_TO_GROUND: it comes down straight below where it is made at its locomotor's speed (the balloon
		// bombs: RA3FallSpeed, with RA3FlungUpdate, without physics; it dies on the ground)
		float fallSpeed = 0;
		if (disp("FALL_TO_GROUND"))
		{
			for (uint32_t id : objects)
				if (const Asset *go = opt.find ? opt.find("GameObject", id) : nullptr)
				{
					flung.insert(go->instanceId);
					ra3Fallers.insert(go->instanceId);	// OpenCNC (rules 4, E213 12-08, 9-4 OCP1-2)
					for (const TokenObject &ls : TokenObject::root(*go).list("LocomotorSet"))
						if (fallSpeed <= 0)
							fallSpeed = ls.getFloat("Speed", 0);
				}
			if (fallSpeed <= 0)
				fallSpeed = 50;
		}
		if (orders)
		{
			orders->attack |= option("ISSUE_ATTACK_AFTER_CREATION");
			orders->returnToSource |= option("RETURN_TO_SOURCE");
			orders->attach |= attach;
			orders->ownedBySecondary |= option("OWNED_BY_SECONDARY_OBJECT");
			orders->reflectToSource |= option("CREATE_AT_SOURCE_IF_TARGET_REFLECTS");
		}
		// (OC-1) what one kept for rules 4 makes: named only (laterObjects), unless it is defined already
		std::vector<std::string> *const laterBefore = laterObjects;
		std::vector<std::string> namedOnly;
		if (ordersR4Only && laterObjects == nullptr)
			laterObjects = &namedOnly;
		std::string names;
		std::vector<std::string> objNamesVec;
		for (uint32_t id : objects)
			if (const Asset *go = opt.find ? opt.find("GameObject", id) : nullptr)
			{
				const std::string created = createdObject(*go);
				objNamesVec.push_back(created);
				names += " " + created;
			}
		std::string containerName;
		if (const uint32_t cid = n.getId("PutInContainer"))
			if (const Asset *cgo = opt.find ? opt.find("GameObject", cid) : nullptr)
				containerName = createdObject(*cgo);
		laterObjects = laterBefore;
		if (objNamesVec.empty())
			continue;
		hasAnyNugget = true;
		if (opt.directBinaryTemplates)
		{
			BinaryOCLCreateObjectNugget cn;
			cn.objectNames = std::move(objNamesVec);
			cn.putInContainer = containerName;
			if (const Asset *cfx = n.getRef("CreateFX"))
				cn.ra3CreateFX = fxList(*cfx);
			cn.count = (int)(n.getU32("Count") ? n.getU32("Count") : 1u);
			cn.hasOffset = xyzRaw(n, "Offset", cn.offsetX, cn.offsetY, cn.offsetZ);
			static const std::pair<const char *, uint32_t> kDispBits[] = {
				{"LIKE_EXISTING", 0x01u}, {"ON_GROUND_ALIGNED", 0x02u}, {"SEND_IT_FLYING", 0x04u}, {"SEND_IT_UP", 0x08u},
				{"SEND_IT_OUT", 0x10u}, {"RANDOM_FORCE", 0x20u}, {"FLOATING", 0x40u}, {"INHERIT_VELOCITY", 0x80u}};
			uint32_t dispMask = 0;
			for (const auto &db : kDispBits)
				if (disp(db.first))
					dispMask |= db.second;
			cn.dispositionMask = dispMask ? dispMask : 0x01u;
			const bool oclWaterOld = GGC_LOGIC_ENV("GGC_RA3_OCL_WATER_OLD") && GGC_LOGIC_ENV("GGC_RA3_OCL_WATER_OLD")[0] == '1';
			cn.ra3UseWaterSurface = disp("USE_WATER_SURFACE") && !oclWaterOld;
			if (n.getFloat("MaxLifetime") > 0)
			{
				cn.hasLifetime = true;
				cn.minLifetimeMs = clampMsU32(n.getFloat("MinLifetime"));
				cn.maxLifetimeMs = clampMsU32(n.getFloat("MaxLifetime"));
			}
			if (n.getFloat("InvulnerableTime") > 0)
			{
				cn.hasInvulnerableTime = true;
				cn.invulnerableTimeMs = clampMsU32(n.getFloat("InvulnerableTime"));
			}
			const float minHealth = n.getFloat("MinHealth"), maxHealth = n.getFloat("MaxHealth");
			if ((minHealth > 0 && minHealth < 1) || (maxHealth > 0 && maxHealth < 1))
			{
				cn.hasHealth = true;
				cn.minHealthFraction = minHealth;
				cn.maxHealthFraction = maxHealth;
			}
			cn.skipIfSignificantlyAirborne = option("SKIP_IF_SIGNIFICANTLY_AIRBORNE");
			cn.containInsideSourceObject = option("CONTAIN_INSIDE_SOURCE_OBJECT");
			cn.requiresLivePlayer = option("REQUIRES_LIVE_PLAYER");
			cn.cc3ScaleTiberiumField = cc3Economy() && option("SCALE_TIBERIUM_FIELD");
			cn.ra3StrafeMove = strafeMove;
			cn.ra3FallSpeed = fallSpeed > 0 ? fallSpeed : 0.0f;
			if (option("ISSUE_MOVE_AFTER_CREATION") || fireSpecialPower)
			{
				cn.ra3IssueMove = option("ISSUE_MOVE_AFTER_CREATION");
				cn.ra3OrdersR4Only = ordersR4Only;
				cn.ra3CreateAtTarget = option("CREATE_AT_TARGET");
				cn.ra3MoveToGround = disp("FALL_TO_GROUND");
				cn.ra3OrientToMoveDest = option("ORIENT_TOWARD_MOVE_DESTINATION");
				cn.ra3MoveTargetUsesOffset = option("MOVE_TARGET_USES_OFFSET");
				cn.ra3MoveEvacuate = option("MOVE_USES_EVACUATE_AND_EXIT");
				if (fireSpecialPower)
				{
					const uint32_t spId = refId(n, "FireSpecialPowerTemplate", "SpecialPowerTemplate");
					if (const Asset *sp = spId && opt.find ? opt.find("SpecialPowerTemplate", spId) : nullptr)
						cn.ra3FireSpecialPower = ordersR4Only ? opt.prefix + sp->instanceName() : specialPower(spId);
				}
			}
			cn.ra3ReflectToSource = option("CREATE_AT_SOURCE_IF_TARGET_REFLECTS");
			if (option("CREATE_AT_TARGET") && !(option("ISSUE_MOVE_AFTER_CREATION") || fireSpecialPower))
				cn.ra3CreateAtTarget = true;
			if (n.getFloat("StartingBusyTime") > 0)
			{
				cn.hasStartBusy = true;
				cn.ra3StartBusyMs = ra3TruncatedMsU32(n.getFloat("StartingBusyTime"), 0);
			}
			cn.ra3DisabledWhileBusy = n.getBool("DisabledWhileBusy");
			if (n.getFloat("TempModelConditionTime") > 0)
				if (const char *mc = enumName(ModelConditionNames, n.getInt("TempModelCondition", -1)))
				{
					cn.ra3TempCondition = mc;
					cn.ra3TempConditionMs = ra3TruncatedMsU32(n.getFloat("TempModelConditionTime"), 0);
				}
			cn.ra3CopyUpgrades = option("COPY_CREATORS_UPGRADES");
			if ((option("ISSUE_MOVE_AFTER_CREATION") || option("ISSUE_ATTACK_AFTER_CREATION") || isUprisingData()) && n.has("StatusToCopyFromParent"))
				if (const char *st = enumName(ObjectStatusNames, n.getInt("StatusToCopyFromParent", -1)))
					cn.ra3StatusFromParent = st;
			if (option("ORIENT_IN_PRIMARY_DIRECTION") || option("ORIENT_IN_SECONDARY_DIRECTION"))
			{
				cn.ra3OrientToPrimary = option("ORIENT_IN_PRIMARY_DIRECTION");
				cn.ra3OrientToSecondary = option("ORIENT_IN_SECONDARY_DIRECTION");
				if (n.getFloat("OrientationOffset") != 0)
				{
					cn.hasOrientOffset = true;
					cn.ra3OrientOffsetDeg = n.getFloat("OrientationOffset") * 180.0f / kPi;
				}
			}
			cn.ra3OffsetLocal = option("OFFSET_IN_LOCAL_SPACE");
			cn.orientInForceDirection = option("ORIENT_IN_FORCE_DIRECTION");
			cn.okToChangeModelColor = option("OK_TO_CHANGE_MODEL_COLOR");
			cn.ra3InheritScriptingName = option("INHERIT_SCRIPTING_NAME");
			cn.ra3DoNotTreatAsStructure = option("DO_NOT_TREAT_AS_STRUCTURE");
			cn.ra3CreatorsHealthAsBase = option("USE_CREATORS_HEALTH_AS_BASE");
			cn.ra3CreatorsHealthPercent = option("USE_CREATORS_HEALTH_PERCENTAGE");
			cn.ra3DoNotCopyScale = option("DO_NOT_COPY_SCALE");
			if (option("SPREAD_FORMATION"))
			{
				cn.spreadFormation = true;
				cn.minDistanceAFormation = n.getFloat("MinDistanceAFormation");
				cn.minDistanceBFormation = n.getFloat("MinDistanceBFormation");
				cn.maxDistanceFormation = n.getFloat("MaxDistanceFormation");
			}
			cn.fadeIn = option("FADE_IN");
			cn.fadeOut = option("FADE_OUT");
			if (n.getFloat("FadeTime") > 0)
			{
				cn.hasFadeTime = true;
				cn.fadeTimeMs = clampMsU32(n.getFloat("FadeTime"));
			}
			if (const Asset *fs = n.getRef("FadeSound"))
				cn.fadeSound = fs->instanceName();
			if (n.has("StartingModelConditions"))
			{
				bool ok = true;
				const std::string smc = conditionNames(n, "StartingModelConditions", &ok);
				for (size_t p = 0; p < smc.size();)
				{
					while (p < smc.size() && smc[p] == ' ')
						++p;
					size_t e = p;
					while (e < smc.size() && smc[e] != ' ')
						++e;
					if (e > p)
						cn.ra3StartingConditions.push_back(smc.substr(p, e - p));
					p = e;
				}
			}
			cn.ra3DestinationPlayer = n.getString("DestinationPlayer");
			cn.ra3WaypointSpawn = n.getString("WaypointSpawn");
			if (n.getFloat("JustBuiltFrames") > 0)
			{
				cn.hasJustBuiltTime = true;
				cn.ra3JustBuiltMs = ra3TruncatedMsU32(n.getFloat("JustBuiltFrames"), 0);
			}
			if (n.getInt("VeterancyLevel") > 0)
				cn.ra3VeterancyLevel = n.getInt("VeterancyLevel");
			cn.ra3UseUpgradedLocomotor = n.getBool("UseUpgradedLocomotor");
			cn.ra3VelocityScale = n.getFloat("VelocityScale", 1.0f);
			if (n.getFloat("MinHordeDensity", 1.0f) != 1.0f || n.getFloat("MaxHordeDensity", 1.0f) != 1.0f)
			{
				cn.hasHordeDensity = true;
				cn.ra3MinHordeDensity = n.getFloat("MinHordeDensity", 1.0f);
				cn.ra3MaxHordeDensity = n.getFloat("MaxHordeDensity", 1.0f);
			}
			cn.ra3ClampToGround = disp("CLAMP_TO_GROUND");
			for (const uint32_t off : n.valueList("RequiredUpgrade"))
				cn.ra3RequiredUpgrades.push_back(upgrade(refIdAt(n, off, "UpgradeTemplate")));
			for (const uint32_t off : n.valueList("ForbiddenUpgrade"))
				cn.ra3ForbiddenUpgrades.push_back(upgrade(refIdAt(n, off, "UpgradeTemplate")));
			cn.ra3DispositionIntensity = n.getFloat("DispositionIntensity");
			cn.ra3PreserveLayer = option("PRESERVE_LAYER");
			cn.ra3NoProducer = option("DONT_SET_PRODUCER");
			if (n.has("MinForceYaw"))
			{
				cn.hasMinForceYaw = true;
				cn.ra3MinForceYawDeg = n.getFloat("MinForceYaw") * 180.0f / kPi;
			}
			if (n.has("MaxForceYaw"))
			{
				cn.hasMaxForceYaw = true;
				cn.ra3MaxForceYawDeg = n.getFloat("MaxForceYaw") * 180.0f / kPi;
			}
			if (!disp("LIKE_EXISTING") && !disp("SPAWN_AROUND"))
			{
				cn.ra3AngleMode = disp("ABSOLUTE_ANGLE") ? 1 : disp("RELATIVE_ANGLE") ? 2 : 3;
				if (n.getFloat("DispositionAngle") != 0)
				{
					cn.hasDispositionAngle = true;
					cn.ra3DispositionAngleDeg = n.getFloat("DispositionAngle") * 180.0f / kPi;
				}
			}
			if (disp("RANDOM_FORCE") && n.getFloat("MaxForceMagnitude") > 0)
			{
				cn.hasRandomForce = true;
				cn.minForceMagnitude = n.getFloat("MinForceMagnitude");
				cn.maxForceMagnitude = n.getFloat("MaxForceMagnitude");
				cn.minForcePitchDeg = n.getFloat("MinForcePitch") * 180.0f / kPi;
				cn.maxForcePitchDeg = n.getFloat("MaxForcePitch") * 180.0f / kPi;
			}
			binItem.creates.push_back(std::move(cn));
			continue;
		}
		std::string c = "  CreateObject\n    ObjectNames =" + names + "\n";
		if (!containerName.empty())
			c += "    PutInContainer = " + containerName + "\n";
		if (const Asset *cfx = n.getRef("CreateFX"))
		{
			const std::string fxn = fxList(*cfx);
			if (!fxn.empty())
				c += "    RA3CreateFX = " + fxn + "\n";
		}
		c += "    Count = " + std::to_string(n.getU32("Count") ? n.getU32("Count") : 1u) + "\n";
		const std::string offset = xyz(n, "Offset");
		if (!offset.empty())
			c += "    Offset = " + offset + "\n";
		// where it goes: the engine's dispositions; none (DISPOSITION_NONE): just there
		std::string d;
		for (const char *e : {"LIKE_EXISTING", "ON_GROUND_ALIGNED", "SEND_IT_FLYING", "SEND_IT_UP", "SEND_IT_OUT", "RANDOM_FORCE",
		                      "FLOATING", "INHERIT_VELOCITY"})
			if (disp(e))
				d += std::string(d.empty() ? "" : " ") + e;
		c += "    Disposition = " + (d.empty() ? std::string("LIKE_EXISTING") : d) + "\n";
		// (2026-10-29) USE_WATER_SURFACE: over the sea on its surface (the Chronosphere's sphere was under the water).
		// GGC_RA3_OCL_WATER_OLD=1: on the sea floor, as before
		const bool oclWaterOld = GGC_LOGIC_ENV("GGC_RA3_OCL_WATER_OLD") && GGC_LOGIC_ENV("GGC_RA3_OCL_WATER_OLD")[0] == '1';
		if (disp("USE_WATER_SURFACE") && !oclWaterOld)
			c += "    RA3UseWaterSurface = Yes\n";
		if (n.getFloat("MaxLifetime") > 0)
		{
			c += "    MinLifetime = " + num(roundf(n.getFloat("MinLifetime") * 1000)) + "\n";
			c += "    MaxLifetime = " + num(roundf(n.getFloat("MaxLifetime") * 1000)) + "\n";
		}
		if (n.getFloat("InvulnerableTime") > 0)
			c += "    InvulnerableTime = " + num(roundf(n.getFloat("InvulnerableTime") * 1000)) + "\n";
		// (R6.4) its health on coming out, a random fraction MinHealth..MaxHealth of the full (a building's survivor:
		// 0.3..0.75)
		const float minHealth = n.getFloat("MinHealth"), maxHealth = n.getFloat("MaxHealth");
		if ((minHealth > 0 && minHealth < 1) || (maxHealth > 0 && maxHealth < 1))
		{
			c += "    MinHealth = " + num(minHealth * 100) + "%\n";
			c += "    MaxHealth = " + num(maxHealth * 100) + "%\n";
		}
		if (option("SKIP_IF_SIGNIFICANTLY_AIRBORNE"))
			c += "    SkipIfSignificantlyAirborne = Yes\n";
		if (option("CONTAIN_INSIDE_SOURCE_OBJECT"))
			c += "    ContainInsideSourceObject = Yes\n";
		if (option("REQUIRES_LIVE_PLAYER"))
			c += "    RequiresLivePlayer = Yes\n";
		// (multi-game 1.4.1) a Tiberium field with what the dying harvester or storage building had (CC3TiberiumField)
		if (cc3Economy() && option("SCALE_TIBERIUM_FIELD"))
			c += "    CC3ScaleTiberiumField = Yes\n";
		if (strafeMove)
			c += "    RA3StrafeMove = Yes\n";
		if (fallSpeed > 0)
			c += "    RA3FallSpeed = " + num(fallSpeed) + "\n";
		// OpenCNC (rules 4, E128 12-01, the OCL package 1; claude_docs/oclpkg1_1201.md) keys read under rules 4 only (each by its
		// switch; nothing written before changes). (OC-1; 7CFE10, E1) ISSUE_MOVE_AFTER_CREATION: RA3IssueMove (the one kept for
		// rules 4: RA3OrdersR4Only); with CREATE_AT_TARGET (7CFBB0: a secondary object, made there without orders); FALL_TO_GROUND
		// (the move's goal: its own x, y on the ground); ORIENT_TOWARD_MOVE_DESTINATION
		if (option("ISSUE_MOVE_AFTER_CREATION") || fireSpecialPower)
		{
			if (option("ISSUE_MOVE_AFTER_CREATION"))
				c += "    RA3IssueMove = Yes\n";
			if (ordersR4Only)
				c += "    RA3OrdersR4Only = Yes\n";
			if (option("CREATE_AT_TARGET"))
				c += "    RA3CreateAtTarget = Yes\n";
			if (disp("FALL_TO_GROUND"))
				c += "    RA3MoveToGround = Yes\n";
			if (option("ORIENT_TOWARD_MOVE_DESTINATION"))
				c += "    RA3OrientToMoveDest = Yes\n";
			if (option("MOVE_TARGET_USES_OFFSET"))
				c += "    RA3MoveTargetUsesOffset = Yes\n";
			if (option("MOVE_USES_EVACUATE_AND_EXIT"))
				c += "    RA3MoveEvacuate = Yes\n";
			if (fireSpecialPower)
			{
				const uint32_t spId = refId(n, "FireSpecialPowerTemplate", "SpecialPowerTemplate");
				if (const Asset *sp = spId && opt.find ? opt.find("SpecialPowerTemplate", spId) : nullptr)
					c += "    RA3FireSpecialPower = " + (ordersR4Only ? opt.prefix + sp->instanceName() : specialPower(spId)) + "\n";
			}
		}
		if (option("CREATE_AT_SOURCE_IF_TARGET_REFLECTS"))
			c += "    RA3ReflectToSource = Yes\n";
		if (option("CREATE_AT_TARGET") && !(option("ISSUE_MOVE_AFTER_CREATION") || fireSpecialPower))
			c += "    RA3CreateAtTarget = Yes\n";
		// (OC-2; 7BF320, E1) StartingBusyTime, DisabledWhileBusy, TempModelCondition for TempModelConditionTime (the original's
		// frames, truncated)
		if (n.getFloat("StartingBusyTime") > 0)
			c += "    RA3StartBusy = " + ra3TruncatedMs(n.getFloat("StartingBusyTime"), 0) + "\n";
		if (n.getBool("DisabledWhileBusy"))
			c += "    RA3DisabledWhileBusy = Yes\n";
		if (n.getFloat("TempModelConditionTime") > 0)
			if (const char *mc = enumName(ModelConditionNames, n.getInt("TempModelCondition", -1)))
			{
				c += std::string("    RA3TempCondition = ") + mc + "\n";
				c += "    RA3TempConditionTime = " + ra3TruncatedMs(n.getFloat("TempModelConditionTime"), 0) + "\n";
			}
		// (OC-3; 7BF320 / 7CFE10, E1; Uprising 7DC2F0 -> 70C300) COPY_CREATORS_UPGRADES; StatusToCopyFromParent (RA3 1.12 copies
		// it in the orders' loop only; Uprising moved it into 7DC2F0 so OCL_AlliedFutureTankNeutronScramblerNode copies
		// FORCE_ATTACKING without ISSUE_MOVE / ISSUE_ATTACK); ORIENT_IN_PRIMARY_DIRECTION / ORIENT_IN_SECONDARY_DIRECTION
		// (+ OrientationOffset); OFFSET_IN_LOCAL_SPACE
		if (option("COPY_CREATORS_UPGRADES"))
			c += "    RA3CopyUpgrades = Yes\n";
		if ((option("ISSUE_MOVE_AFTER_CREATION") || option("ISSUE_ATTACK_AFTER_CREATION") || isUprisingData()) && n.has("StatusToCopyFromParent"))
			if (const char *st = enumName(ObjectStatusNames, n.getInt("StatusToCopyFromParent", -1)))
				c += std::string("    RA3StatusFromParent = ") + st + "\n";
		if (option("ORIENT_IN_PRIMARY_DIRECTION") || option("ORIENT_IN_SECONDARY_DIRECTION"))
		{
			if (option("ORIENT_IN_PRIMARY_DIRECTION"))
				c += "    RA3OrientToPrimary = Yes\n";
			if (option("ORIENT_IN_SECONDARY_DIRECTION"))
				c += "    RA3OrientToSecondary = Yes\n";
			if (n.getFloat("OrientationOffset") != 0)
				c += "    RA3OrientOffset = " + num(n.getFloat("OrientationOffset") * 180.0f / kPi) + "\n";
		}
		if (option("OFFSET_IN_LOCAL_SPACE"))
			c += "    RA3OffsetLocal = Yes\n";
		if (option("ORIENT_IN_FORCE_DIRECTION"))
			c += "    OrientInForceDirection = Yes\n";
		if (option("OK_TO_CHANGE_MODEL_COLOR"))
			c += "    OkToChangeModelColor = Yes\n";
		if (option("INHERIT_SCRIPTING_NAME"))
			c += "    RA3InheritScriptingName = Yes\n";
		if (option("DO_NOT_TREAT_AS_STRUCTURE"))
			c += "    RA3DoNotTreatAsStructure = Yes\n";
		if (option("USE_CREATORS_HEALTH_AS_BASE"))
			c += "    RA3CreatorsHealthAsBase = Yes\n";
		if (option("USE_CREATORS_HEALTH_PERCENTAGE"))
			c += "    RA3CreatorsHealthPercent = Yes\n";
		if (option("DO_NOT_COPY_SCALE"))
			c += "    RA3DoNotCopyScale = Yes\n";
		if (option("SPREAD_FORMATION"))
		{
			c += "    SpreadFormation = Yes\n";
			c += "    MinDistanceAFormation = " + num(n.getFloat("MinDistanceAFormation")) + "\n";
			c += "    MinDistanceBFormation = " + num(n.getFloat("MinDistanceBFormation")) + "\n";
			c += "    MaxDistanceFormation = " + num(n.getFloat("MaxDistanceFormation")) + "\n";
		}
		if (option("FADE_IN"))
			c += "    FadeIn = Yes\n";
		if (option("FADE_OUT"))
			c += "    FadeOut = Yes\n";
		if (n.getFloat("FadeTime") > 0)
			c += "    FadeTime = " + num(roundf(n.getFloat("FadeTime") * 1000)) + "\n";
		if (const Asset *fs = n.getRef("FadeSound"))
			c += std::string("    FadeSound = ") + fs->instanceName() + "\n";
		if (n.has("StartingModelConditions"))
		{
			bool ok = true;
			const std::string smc = conditionNames(n, "StartingModelConditions", &ok);
			if (!smc.empty())
				c += "    RA3StartingConditions =" + smc + "\n";
		}
		{
			const std::string destPlayer = n.getString("DestinationPlayer");
			if (!destPlayer.empty())
				c += "    RA3DestinationPlayer = " + destPlayer + "\n";
			const std::string wpSpawn = n.getString("WaypointSpawn");
			if (!wpSpawn.empty())
				c += "    RA3WaypointSpawn = " + wpSpawn + "\n";
		}
		if (n.getFloat("JustBuiltFrames") > 0)
			c += "    RA3JustBuiltTime = " + ra3TruncatedMs(n.getFloat("JustBuiltFrames"), 0) + "\n";
		if (n.getInt("VeterancyLevel") > 0)
			c += "    RA3VeterancyLevel = " + std::to_string(n.getInt("VeterancyLevel")) + "\n";
		if (n.getBool("UseUpgradedLocomotor"))
			c += "    RA3UseUpgradedLocomotor = Yes\n";
		if (n.getFloat("VelocityScale", 1.0f) != 1.0f)
			c += "    RA3VelocityScale = " + num(n.getFloat("VelocityScale", 1.0f)) + "\n";
		if (n.getFloat("MinHordeDensity", 1.0f) != 1.0f || n.getFloat("MaxHordeDensity", 1.0f) != 1.0f)
		{
			c += "    RA3MinHordeDensity = " + num(n.getFloat("MinHordeDensity", 1.0f)) + "\n";
			c += "    RA3MaxHordeDensity = " + num(n.getFloat("MaxHordeDensity", 1.0f)) + "\n";
		}
		if (disp("CLAMP_TO_GROUND"))
			c += "    RA3ClampToGround = Yes\n";
		{
			std::string reqUpg, forbUpg;
			for (const uint32_t off : n.valueList("RequiredUpgrade"))
				reqUpg += " " + upgrade(refIdAt(n, off, "UpgradeTemplate"));
			for (const uint32_t off : n.valueList("ForbiddenUpgrade"))
				forbUpg += " " + upgrade(refIdAt(n, off, "UpgradeTemplate"));
			if (!reqUpg.empty())
				c += "    RA3RequiredUpgrades =" + reqUpg + "\n";
			if (!forbUpg.empty())
				c += "    RA3ForbiddenUpgrades =" + forbUpg + "\n";
		}
		// OpenCNC (rules 4, E150 12-05, the OCL package 2 6A; claude_docs/oclpkg2_1205.md) keys read under rules 4 only (each by its switch;
		// nothing written before changes). (OC-6; 7BF320, E1) DispositionIntensity (GGC_RA3_OCL_FORCE_OLD); (OC-9; 7C0650)
		// PRESERVE_LAYER (GGC_RA3_OCL_LAYER_OLD); (OC-10; 7C0650) DONT_SET_PRODUCER (GGC_RA3_OCL_PRODUCER_OLD); (OC-5 (e); 7BF320)
		// MinForceYaw / MaxForceYaw when the data gives them (none does: 0 / 359d; GGC_RA3_OCL_DRAWS_OLD)
		if (n.getFloat("DispositionIntensity") != 0)
			c += "    RA3DispositionIntensity = " + num(n.getFloat("DispositionIntensity")) + "\n";
		if (option("PRESERVE_LAYER"))
			c += "    RA3PreserveLayer = Yes\n";
		if (option("DONT_SET_PRODUCER"))
			c += "    RA3NoProducer = Yes\n";
		if (n.has("MinForceYaw"))
			c += "    RA3MinForceYaw = " + num(n.getFloat("MinForceYaw") * 180.0f / kPi) + "\n";
		if (n.has("MaxForceYaw"))
			c += "    RA3MaxForceYaw = " + num(n.getFloat("MaxForceYaw") * 180.0f / kPi) + "\n";
		// (OC-4; 7BF320, E1) its facing when it is not LIKE_EXISTING's: ABSOLUTE_ANGLE, RELATIVE_ANGLE (DispositionAngle), none
		// (not set); SPAWN_AROUND (no data): not yet
		if (!disp("LIKE_EXISTING") && !disp("SPAWN_AROUND"))
		{
			c += std::string("    RA3AngleMode = ") + (disp("ABSOLUTE_ANGLE") ? "ABSOLUTE" : disp("RELATIVE_ANGLE") ? "RELATIVE" : "NONE") + "\n";
			if (n.getFloat("DispositionAngle") != 0)
				c += "    RA3DispositionAngle = " + num(n.getFloat("DispositionAngle") * 180.0f / kPi) + "\n";
		}
		// (R5.11) RANDOM_FORCE: a push of MinForceMagnitude..MaxForceMagnitude, its pitch MinForcePitch..MaxForcePitch (the
		// collapsing wrecks)
		if (disp("RANDOM_FORCE") && n.getFloat("MaxForceMagnitude") > 0)
		{
			c += "    MinForceMagnitude = " + num(n.getFloat("MinForceMagnitude")) + "\n";
			c += "    MaxForceMagnitude = " + num(n.getFloat("MaxForceMagnitude")) + "\n";
			c += "    MinForcePitch = " + num(n.getFloat("MinForcePitch") * 180.0f / kPi) + "\n";
			c += "    MaxForcePitch = " + num(n.getFloat("MaxForcePitch") * 180.0f / kPi) + "\n";
		}
		c += "  End\n";
		nuggets += c;
	}
	if (!hasAnyNugget)
		return std::string();
	const bool chooseOne = t.flagNamed("Flags", "CHOOSE_ONE_CREATE_NUGGET_FROM_LIST");
	if (opt.directBinaryTemplates)
	{
		binItem.chooseOne = chooseOne;
		if (done.insert("C:" + name).second)
			res.binaryOCLs.push_back(std::move(binItem));
		return name;
	}
	// (R5.11) CHOOSE_ONE_CREATE_NUGGET_FROM_LIST (Flags): one of them at random (the engine's RA3ChooseOne)
	if (chooseOne)
		nuggets = "  RA3ChooseOne = Yes\n" + nuggets;
	if (done.insert("C:" + name).second)
		res.oclIni += "ObjectCreationList " + name + "\n" + nuggets + "End\n\n";
	return name;
}

// Red Alert 3 logic frames a second: the speeds of ProjectileUpdate are per logic frame (weapon firing times
// are multiples of 1/15 s: 0.07, 0.13, 0.27 s)
const float RA3_LOGIC_FPS = 15.0f;

/// (R11.5 (4)) a time of seconds as the original takes it in its logic frames, 15 a second, truncated (its time conversion
/// 0x4D45D0 without its flag; IDA round 6, 6.6: DetectionRate, ContinuousFireWeaponDelay, TimePerPassenger,
/// NodeLifetime, FireWeaponUpdate's FireInterval), at least minFrames of them; as engine milliseconds (two engine frames
/// each: the engine rounds milliseconds up to its frames, exactly these). Not for Red Alert 3, Uprising, or with
/// GGC_RA3_TIME_OLD=1: the milliseconds, rounded (the engine then rounds them up to its frames)
static bool ra3TimesOn()
{
	const bool old = GGC_LOGIC_ENV("GGC_RA3_TIME_OLD") && GGC_LOGIC_ENV("GGC_RA3_TIME_OLD")[0] == '1';
	return !old && (currentGame() == Game::RedAlert3 || currentGame() == Game::Uprising);
}
static std::string ra3TruncatedMs(float seconds, int minFrames = 0)
{
	if (!ra3TimesOn())
		return num(roundf(seconds * 1000));
	const int frames = std::max(minFrames, seconds > 0.0f ? (int)(RA3_LOGIC_FPS * seconds) : 0);
	// (R11.5 (6)) as many engine frames (Red Alert 3's 15 a second: the same; 30: twice as many) in milliseconds
	return std::to_string((frames * (LOGICFRAMES_PER_SECOND / 15) * 1000) / LOGICFRAMES_PER_SECOND);
}
static uint32_t ra3TruncatedMsU32(float seconds, int minFrames = 0)
{
	if (!ra3TimesOn())
	{
		const int ms = (int)roundf(seconds * 1000.0f);
		return ms > 0 ? (uint32_t)ms : 0u;
	}
	const int frames = std::max(minFrames, seconds > 0.0f ? (int)(RA3_LOGIC_FPS * seconds) : 0);
	const int ms = (frames * (LOGICFRAMES_PER_SECOND / 15) * 1000) / LOGICFRAMES_PER_SECOND;
	return ms > 0 ? (uint32_t)ms : 0u;
}
/// (the BUSY package, B4; the coordinator 11-18: one parse of an ability's Options for every ability block) Red Alert 3's
/// and Uprising's Options bits as they are, by number ("AbilityOptions = 12 26 28": MUST_FINISH_ABILITY 12,
/// RECONSTITUTE_STORED_COMMAND 26, BUSY_DURING_UNPACK 28, BUSY_DURING_PACK 29 ...): RA3SpecialAbilityUpdate,
/// RA3ToggleAbilityUpdate, RA3EjectPassengersUpdate, RA3TimeBeltUpdate keep them; rules 4 reads them unless
/// GGC_RA3_ABILITY_OPTPARSE_OLD=1. The old keys of each option stay as they were (where they were)
static std::string abilityOptionsLine(const TokenObject &m)
{
	if (currentGame() != Game::RedAlert3 && currentGame() != Game::Uprising)
		return std::string();
	const std::vector<uint32_t> words = m.getFlags("Options", 2);
	std::string bits;
	for (int b = 0; b < 64; ++b)
		if (flagSet(words, b))
			bits += " " + std::to_string(b);
	return bits.empty() ? std::string() : "    AbilityOptions =" + bits + "\n";
}
/// (the BUSY package, B2 / B5; I34's capstone reading of 7BBFD0, E2, STAND-IN till IDA R34-04) FreezeAfterTriggerDuration
/// as the original takes it: its seconds truncated to whole ones first (7BC126-7BC155), then x 15
/// (ra3TruncatedMs' way: 0.5 s -> 0; the data's 1 s / 2 s as they are)
static std::string ra3WholeSecondsMs(float seconds)
{
	return ra3TruncatedMs((float)(int)seconds);
}
/// (rules 4, F-13; R34-05, E1: SpecialAbilityUpdate md+0x38 ParalyzeDurationWhenAborted, 773E10: trunc(G x 15 x seconds))
/// RA3SpecialAbilityUpdate's ParalyzeAbortTime, only when set (Red Alert 3, Uprising)
static std::string ra3ParalyzeAbortLine(const TokenObject &m)
{
	if ((currentGame() != Game::RedAlert3 && currentGame() != Game::Uprising) || !(m.getFloat("ParalyzeDurationWhenAborted") > 0.0f))
		return std::string();
	return "    ParalyzeAbortTime = " + ra3TruncatedMs(m.getFloat("ParalyzeDurationWhenAborted")) + "\n";
}
// values of the type Velocity are stored per 1/5 s (tools/sage/decode.py, checked against source XML)
const float RA3_VELOCITY_SCALE = 5.0f;

/// a projectile's own speed (distance a second), when its module moves it (ProjectileUpdate); else 0 (BezierProjectile
/// flies at the firing weapon's speed)
float Importer::projectileSpeed(const Asset &go, float distance)
{
	for (const TokenObject &m : TokenObject::root(go).list("Behaviors"))
	{
		if (!m.isType("ProjectileUpdate"))
			continue;
		const TokenObject move = m.object("Movement");
		if (move.isType("ProjectileMoveInStraightLine"))
		{
			// (R5.13) one that speeds up (Acceleration, up to TerminalVelocity: the Akula's ultra torpedoes, from 0.01):
			// the mean speed over that distance (the engine's projectiles fly at one speed)
			const float v0 = move.getFloat("MuzzleVelocity"), a = move.getFloat("Acceleration");
			if (a <= 0 || distance <= 0)
				return v0 * RA3_LOGIC_FPS;
			const float top = move.getFloat("TerminalVelocity", 1e9f);
			float v = v0, d = 0;
			int frames = 0;
			while (d < distance && frames < 10000)
			{
				v = std::min(v + a, top);
				d += v;
				++frames;
			}
			return distance / frames * RA3_LOGIC_FPS;
		}
		if (move.isType("ProjectileMoveToGround"))     // falls from InitialSpeed with Acceleration up to TerminalVelocity
		{
			const float v = move.getFloat("TerminalVelocity", move.getFloat("InitialSpeed"));
			return v * RA3_LOGIC_FPS;
		}
	}
	return 0;
}

/// OpenCNC (rules 4, E169 12-06, bomb47 / PT6-B2: r47_result_C part 2, section 2; the data's layouts 4321C0 / 4760C0, E2) a ProjectileUpdate of
/// StateMachine BombProjectile (the schema's first, 0) with Movement MoveToGround: its fall's numbers as the data holds them (a Red
/// Alert 3 logic frame's distances; the angles in radians), for DumbProjectileBehavior's fall, read under rules 4 only
/// (GGC_RA3_BOMB_FALL_OLD). Appended to flight. Not inlined (Importer::object's frame, as the helpers below)
#if defined(_MSC_VER)
__declspec(noinline)
#endif
static void ra3BombFallLines(std::string &flight, const TokenObject &m, const TokenObject &move)
{
	if (!move.isType("ProjectileMoveToGround") || m.getInt("StateMachine", -1) != 0)
		return;
	flight += "    RA3BombFall = Yes\n";
	flight += "    RA3BombInitialSpeed = " + rawNum(move.getFloat("InitialSpeed")) + "\n";
	flight += "    RA3BombAccel = " + rawNum(move.getFloat("Acceleration")) + "\n";
	flight += "    RA3BombTerminal = " + rawNum(move.getFloat("TerminalVelocity")) + "\n";
	flight += "    RA3BombForwardDamping = " + rawNum(move.getFloat("ForwardVelocityDamping", 1.0f)) + "\n";
	flight += "    RA3BombRotSpeed = " + rawNum(move.getFloat("RotationSpeedPerSecond")) + "\n";
	flight += "    RA3BombTerminalRot = " + rawNum(move.getFloat("TerminalRotation")) + "\n";
	flight += "    RA3MinDetonationHeight = " + rawNum(m.getFloat("MinDetonationHeight")) + "\n";
	flight += "    RA3MinTargetDistance = " + rawNum(m.getFloat("MinTargetDistance")) + "\n";
	// Flags: LAUNCH_AT_TARGET_POS, the schema's only one (bit 0)
	if (flagSet(m.getFlags("Flags", 1), 0))
		flight += "    RA3LaunchAtTargetPos = Yes\n";
}

/// OpenCNC (rules 4, E178 12-06, BOMB-9 / CONST-3: 772C40 takes a ProjectileUpdate's step by 6DAB30, a BezierProjectile's by 6E1290; a
/// StraightLineProjectile flies MoveInStraightLine 709680 / 7096D0 / 6EA4A0, E1) a ProjectileUpdate's StateMachine (the schema's order:
/// BombProjectile 0, StraightLineProjectile 1, BalloonProjectile 2, BezierSplineProjectile 3) and a straight one's numbers as the data
/// holds them (a Red Alert 3 logic frame's distances), for the shields' sweep, read under rules 4 only (GGC_RA3_SHIELD_SWEEP_OLD).
/// Appended to flight. Not inlined (Importer::object's frame, as the helpers below)
#if defined(_MSC_VER)
__declspec(noinline)
#endif
static void ra3ShotSweepLines(std::string &flight, const TokenObject &m, const TokenObject &move)
{
	flight += "    RA3ProjectileUpdateSM = " + std::to_string(m.getInt("StateMachine", -1)) + "\n";
	if (m.getInt("StateMachine", -1) != 1 || !move.isType("ProjectileMoveInStraightLine"))
		return;
	flight += "    RA3LineMuzzle = " + rawNum(move.getFloat("MuzzleVelocity")) + "\n";
	flight += "    RA3LineAccel = " + rawNum(move.getFloat("Acceleration")) + "\n";
	flight += "    RA3LineTerminal = " + rawNum(move.getFloat("TerminalVelocity")) + "\n";
	flight += "    RA3LineMinTargetDistance = " + rawNum(m.getFloat("MinTargetDistance")) + "\n";
	// Flags: LAUNCH_AT_TARGET_POS, the schema's only one (bit 0)
	if (flagSet(m.getFlags("Flags", 1), 0))
		flight += "    RA3LineLaunchAtTargetPos = Yes\n";
}

// A RA3 projectile (a GameObject with BezierProjectile or ProjectileUpdate) becomes an engine projectile that
// flies to the target (DumbProjectileBehavior) and detonates there; the firing weapon's effects (its warhead)
// then run. The flight (R5.3):
//  - BezierProjectile: a Bezier curve from the launcher to the target. Its two inner points are FirstPercentIndent
//    and SecondPercentIndent of the way along, FirstHeight and SecondHeight above the highest point between (each
//    shot a height between ...HeightMin and ...HeightMax); the curve follows a target that moves by up to
//    FlightPathAdjustDistPerSecond; SidewaysDrift bends it sideways (PING_PONG_SIDEWAYS_DRIFT: shots alternate
//    sides). It flies at the weapon's speed. The engine's DumbProjectileBehavior is the same flight (Generals'
//    code was its origin); the random heights and the bend are its RA3 fields.
//  - ProjectileUpdate: StraightLineProjectile (shells: straight at MuzzleVelocity) or BombProjectile (bombs:
//    falling up to TerminalVelocity); here a straight flight at that speed (projectileSpeed), that keeps on the
//    target.
// Not read yet: Acceleration (the speed is the weapon's from the start), MaxDistanceToTravel,
// FIRE_STRAIGHT_THEN_CURVE (torpedoes), GroundHitFX, the bounces.
std::string Importer::projectile(const Asset &go)
{
	if (opt.directBinaryTemplates)
		return projectileBinary(go);
	const std::string name = objectName(go.instanceName());
	if (done.count("P:" + name))
		return name;
	done.insert("P:" + name);
	const SkippedOwner owner(res, name);
	const TokenObject t = TokenObject::root(go);
	std::string s = "Object " + name + "\n";
	s += modelDraw(t);
	std::string kinds = kindOf(t);
	if (kinds.find("PROJECTILE") == std::string::npos)
		kinds += std::string(kinds.empty() ? "" : " ") + "PROJECTILE";
	s += "  KindOf = " + kinds + "\n";
	s += ra3KindOfLine(t);	// (base package 2a M-09) every KindOf, the data's names
	s += "  EditorSorting = SYSTEM\n";
	s += "  VisionRange = 0\n";
	for (const TokenObject &as : t.list("ArmorSet"))
	{
		if (!allZero(as.getFlags("Conditions", 1)))
			continue;
		if (const Asset *a = ref(as, "Armor", "ArmorTemplate"))
			s += "  ArmorSet\n    Conditions = None\n    Armor = " + armor(*a) + "\n  End\n";
		break;
	}
	s += "  Body = ActiveBody ModuleTag_RA3Body\n    MaxHealth = 100\n    InitialHealth = 100\n";
	// OpenCNC (rules 4, E138 12-01, NBM-2 (b) / R34-20: 7A32D0 / ActiveBody_ctor 7934C0, E1 + E2; data E3) the projectile's own
	// body: a PropBody (the shells, bombs, torpedoes: only a kill ends one) or an ActiveBody of its own MaxHealth / InitialHealth
	// (the Bullfrog's flak 400); ActiveBody reads them under rules 4 (GGC_RA3_PROJ_BODY_OLD), 100 as before otherwise
	for (const TokenObject &b : modules(t, "Body"))
	{
		if (b.isType("PropBody"))
			s += "    RA3ProjectilePropBody = Yes\n";
		else if (b.isType("ActiveBody"))
		{
			const float maxHealth = b.getFloat("MaxHealth", 100);
			float initial = b.getFloat("InitialHealth", -1);
			if (initial <= 0)
				initial = maxHealth;
			s += "    RA3ProjectileMaxHealth = " + num(maxHealth) + "\n    RA3ProjectileInitialHealth = " + num(initial) + "\n";
		}
		break;
	}
	s += "  End\n";
	s += "  Behavior = DestroyDie ModuleTag_RA3Die\n  End\n";
	std::string flight, others;
	int collides = 0, fxDies = 0, deathWeapons = 0;
	bool runsIntoThings = false;
	for (const TokenObject &m : t.list("Behaviors"))
		runsIntoThings |= m.isType("FireWeaponCollide");
	for (const TokenObject &m : t.list("Behaviors"))
	{
		if (m.isType("BezierProjectileBehavior") && flight.empty())
		{
			const std::vector<uint32_t> flags = m.getFlags("Flags", BezierProjectileFlagWords);
			auto flag = [&](const char *f) { return flagSet(flags, enumValue(BezierProjectileFlagNames, f)); };
			// a height, or a range of heights (FirstHeightMin / FirstHeightMax)
			auto height = [&](const char *which, std::string &out)
			{
				const std::string h = which;
				if (!m.has((h + "HeightMin").c_str()) && !m.has((h + "HeightMax").c_str()))
				{
					out += "    " + h + "Height = " + num(m.getFloat((h + "Height").c_str())) + "\n";
					return;
				}
				const float lo = m.getFloat((h + "HeightMin").c_str()), hi = m.getFloat((h + "HeightMax").c_str());
				out += "    " + h + "Height = " + num(std::min(lo, hi)) + "\n";
				if (hi != lo)
					out += "    " + h + "HeightMax = " + num(std::max(lo, hi)) + "\n";
			};
			height("First", flight);
			height("Second", flight);
			flight += "    FirstPercentIndent = " + num(m.getFloat("FirstPercentIndent") * 100) + "%\n";
			flight += "    SecondPercentIndent = " + num(m.getFloat("SecondPercentIndent") * 100) + "%\n";
			// OpenCNC (rules 4, E153 12-05, package 9B: ARP-8 / R42B-26) both as the data holds them (GGC_RA3_RAWPCT_INDENT_OLD)
			flight += "    RA3FirstPercentIndentRaw = " + rawNum(m.getFloat("FirstPercentIndent")) + "\n";
			flight += "    RA3SecondPercentIndentRaw = " + rawNum(m.getFloat("SecondPercentIndent")) + "\n";
			const float adjust = flag("DONT_TRACK_TARGET") ? 0.0f : m.getFloat("FlightPathAdjustDistPerSecond") * RA3_VELOCITY_SCALE;
			flight += "    FlightPathAdjustDistPerSecond = " + num(adjust) + "\n";
			// OpenCNC (rules 4 in use, E247 12-13, the third cycle's group 2 no. 18 (one) BEZIER_ADJUST; R50-55, E2: 488FE0 stores it at +0xB8 as
			// parsed, 7D8670 caps a frame's follow with it at 7D89F9) the data's value as it is (a frame's cap, not x 5 / 15); read only under
			// rules 4 (DumbProjectileBehavior's ra3BezierAdjustOn); written whatever the rules (template data, as RA3FirstPercentIndentRaw)
			flight += "    RA3FlightPathAdjustRaw = " + rawNum(flag("DONT_TRACK_TARGET") ? 0.0f : m.getFloat("FlightPathAdjustDistPerSecond")) + "\n";
			// (2026-10-29, test4; IDA: BezierProjectileBehavior 0x760FB0, 0x6E0FB0) the curve has at most 42 points, one a frame
			// (the V4's rocket: 54 at its speed); Acceleration: it sets off standing and goes faster by that each Red Alert 3
			// logic frame (15 a second; the V4 rocket, 0.25: off its launcher slowly, down on its target 13 frames later than
			// at its full speed all the way); CurveFlattenMinDist. GGC_RA3_BEZIER_OLD=1: none of these, as before
			const bool bezierOld = GGC_LOGIC_ENV("GGC_RA3_BEZIER_OLD") && GGC_LOGIC_ENV("GGC_RA3_BEZIER_OLD")[0] == '1';
			if (!bezierOld)
			{
				flight += "    RA3MaxPathPoints = 42\n";
				if (m.getFloat("Acceleration") > 0)
					flight += "    RA3Acceleration = " + num(m.getFloat("Acceleration") * 15 * 15) + "\n";
				if (m.getFloat("CurveFlattenMinDist") > 0)
					flight += "    RA3CurveFlattenMinDist = " + num(m.getFloat("CurveFlattenMinDist")) + "\n";
			}
			if (m.getFloat("SidewaysDrift") != 0)
			{
				flight += "    SidewaysDrift = " + num(m.getFloat("SidewaysDrift")) + "\n";
				if (flag("PING_PONG_SIDEWAYS_DRIFT"))
					flight += "    PingPongSidewaysDrift = Yes\n";
			}
			flight += std::string("    OrientToFlightPath = ") + (flag("ORIENT_TO_FLIGHT_PATH") ? "Yes" : "No") + "\n";
			if (flag("TUMBLE_RANDOMLY"))
				flight += "    TumbleRandomly = Yes\n";
			if (flag("DETONATE_CALLS_KILL"))
				flight += "    DetonateCallsKill = Yes\n";
			// (R5.11) going off at the top of its flight (the V4's MIRV, which then sends its rockets on: its FireWeaponWhenDead)
			if (flag("DETONATE_ON_APEX"))
				flight += "    RA3DetonateOnApex = Yes\n";
			// (round 25 D section 8 (b) step 1, E1: the data's +8 & 0x4000, 7B0040) not to a contact point
			if (flag("IGNORE_CONTACT_POINTS"))
				flight += "    RA3IgnoreContactPoints = Yes\n";
			// OpenCNC (rules 4, E179 12-06, NBM-16 / R34-20: 6E1190 / 7D8670, E1) MaxDistanceToTravel (the schema's 1000000: none; the data's
			// 19 anti-air missiles 600 / 200) and MaxDistanceReachedFX: read by DumbProjectileBehavior under rules 4 (GGC_RA3_PROJ_MAXDIST_OLD)
			{
				const float maxDistance = m.getFloat("MaxDistanceToTravel", 1000000.0f);
				if (maxDistance > 0.0f && maxDistance < 1000000.0f)
				{
					flight += "    RA3MaxDistanceToTravel = " + rawNum(maxDistance) + "\n";
					if (const Asset *fx = ref(m, "MaxDistanceReachedFX", "FXList"))
						flight += "    RA3MaxDistanceReachedFX = " + fxList(*fx) + "\n";
				}
			}
			// (R11.2 (6)) a torpedo goes on under the sea's surface (Type: MISSILE, TORPEDO, in the schema's order)
			const int BEZIER_TORPEDO = 1;
			if (m.getInt("Type") == BEZIER_TORPEDO)
				flight += "    RA3Torpedo = Yes\n";
			// RAU 1.0 E2: BezierProjectileBehavior::handleImpact (0x007F2AC0 -> 0x007F7F90, moduleData + 172 GroundHitFX
			// played via 0x004DAE40 when bounceCount == 0). Gated on Uprising so RA3 1.12 INI stays unchanged.
			if (isUprisingData() && !(GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD") && GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD")[0] == '1'))
				if (const Asset *fx = ref(m, "GroundHitFX", "FXList"))
					flight += "    RA3GroundHitFX = " + fxList(*fx) + "\n";
		}
		else if (m.isType("ProjectileUpdate") && flight.empty())
		{
			flight += "    FirstHeight = 0\n    SecondHeight = 0\n";
			flight += "    FirstPercentIndent = 30%\n    SecondPercentIndent = 70%\n";
			flight += "    FlightPathAdjustDistPerSecond = 1000\n";
			// (2026-10-29, test4) it dies where it goes off, so what it does when it dies happens (its FXListBehavior's
			// onDeath: the Kirov's bombs, FX_SOV_KirovV4Explosion; before, the engine took it away without a death).
			// GGC_RA3_PROJ_KILL_OLD=1: as before
			const bool projKillOld = GGC_LOGIC_ENV("GGC_RA3_PROJ_KILL_OLD") && GGC_LOGIC_ENV("GGC_RA3_PROJ_KILL_OLD")[0] == '1';
			if (!projKillOld)
				flight += "    DetonateCallsKill = Yes\n";
			if (projectileSpeed(go) <= 0)
				res.notes.push_back(name + ": ProjectileUpdate without a speed, flies at the weapon's");
			// (IDA round 9, 9.1.1) a straight shell without Acceleration: there in a whole number of frames (the engine)
			const TokenObject move = m.object("Movement");
			if (move.isType("ProjectileMoveInStraightLine") && move.getFloat("Acceleration") <= 0)
				flight += "    RA3StraightLine = Yes\n";
			// OpenCNC (rules 4, E169 12-06, bomb47) a bomb's fall (BombProjectile, MoveToGround): ra3BombFallLines
			ra3BombFallLines(flight, m, move);
			// OpenCNC (rules 4, E178 12-06, BOMB-9 / CONST-3) its StateMachine, a straight one's numbers: ra3ShotSweepLines
			ra3ShotSweepLines(flight, m, move);
		}
		else if (m.isType("LifetimeUpdate") && runsIntoThings)
		{
			// (R5.10) how long one that goes off by running into things flies before it runs out (a torpedo of the spread;
			// the others' with what they do when they die, R5.11)
			others += "  Behavior = LifetimeUpdate ModuleTag_RA3Lifetime\n";
			others += "    MinLifetime = " + num(roundf(m.getFloat("MinLifetime") * 1000)) + "\n";
			others += "    MaxLifetime = " + num(roundf(m.getFloat("MaxLifetime", m.getFloat("MinLifetime")) * 1000)) + "\n";
			ra3LifetimeR4Lines(others, m.getFloat("MinLifetime"), m.getFloat("MaxLifetime", m.getFloat("MinLifetime")));	// (rules 4, E179 12-06, BHR-7)
			ra3LifetimeNoneLine(others, m.getInt("DeathType", -1));	// (rules 4, E188 / E194 12-07, R48C-7: one that runs out alike)
			others += "  End\n";
		}
		else if (m.isType("FireWeaponCollide"))
		{
			// (R5.10) what it runs into gets its weapon: RA3FireWeaponCollide
			const Asset *cw = ref(m, "CollideWeapon", "WeaponTemplate");
			if (!cw)
				continue;
			const std::vector<uint32_t> flags = m.getFlags("Flags", FireWeaponFlagsWords);
			auto flag = [&](const char *f) { return flagSet(flags, enumValue(FireWeaponFlagsNames, f)); };
			const char *where = enumName(WhereToFireNames, m.getInt("WhereToFire", 0));
			others += "  Behavior = RA3FireWeaponCollide ModuleTag_RA3FireWeaponCollide" + std::to_string(++collides) + "\n";
			others += "    Weapon = " + weapon(*cw) + "\n";
			others += std::string("    Where = ") + (where && !strcmp(where, "TARGET_POSITION") ? "POSITION" :
			                                          where && !strcmp(where, "OWNER_POSITION") ? "SELF" : "OBJECT") + "\n";
			if (m.getBool("FireOnce"))
				others += "    FireOnce = Yes\n";
			if (flag("DESTROY_SELF_ON_COLLIDE"))
				others += "    DestroySelf = Yes\n";
			if (flag("DO_NOT_COLLIDE_WITH_PRODUCER"))
				others += "    NotProducer = Yes\n";
			const std::string required = flagNames(m.getFlags("RequiredStatus", ObjectStatusWords), ObjectStatusNames);
			const std::string forbidden = flagNames(m.getFlags("ForbiddenStatus", ObjectStatusWords), ObjectStatusNames);
			if (!required.empty())
				others += "    RequiredStatus = " + required + "\n";
			if (!forbidden.empty())
				others += "    ForbiddenStatus = " + forbidden + "\n";
			others += "  End\n";
		}
		else if (m.isType("FireWeaponWhenDeadBehavior"))
		{
			// (R5.11) its DeathWeapon when it goes off or is shot down (the V4's MIRV: its rockets, on to where it was going,
			// ContinueToBezierDestination)
			const Asset *dw = ref(m, "DeathWeapon", "WeaponTemplate");
			const std::string mux = dieMux(m.object("DieMuxData"));
			if (dw && !mux.empty() && m.getBool("InitiallyActive"))
			{
				others += "  Behavior = FireWeaponWhenDeadBehavior ModuleTag_RA3DeathWeapon" + std::to_string(++deathWeapons) + "\n";
				others += "    DeathWeapon = " + weapon(*dw) + "\n    StartsActive = Yes\n" + mux;
				if (m.getBool("ContinueToBezierDestination"))
					others += "    RA3AtDestination = Yes\n";
				if (m.getBool("UseMyKillerAsWeaponSource"))
					others += "    RA3KillerIsSource = Yes\n";
				// (round 26 D S-7, E1: 7A0C90 3308-3346) FocusFireKindOfFlag: the mother's stored target of one of these
				// kinds is fired at as the victim (no Red Alert 3 object in the faction dirs sets it: E2)
				const std::string focus = flagNames(m.getFlags("FocusFireKindOfFlag", KindOfWords), KindOfNames);
				if (!focus.empty())
					others += "    RA3FocusFireKindOf = " + focus + "\n";
				others += "  End\n";
			}
			else
				res.skipped.push_back(name + ": Behaviors/FireWeaponWhenDead");
		}
		else if (m.isType("FXListBehavior"))
		{
			// (R5.10) its onDeath events: FXListDie (where it goes off or runs out)
			for (const TokenObject &ev : m.list("Event"))
			{
				const Asset *fx = ref(ev, "FX", "FXList");
				if (!fx || ev.getInt("Index") != 0)
					continue;
				others += "  Behavior = FXListDie ModuleTag_RA3FXDie" + std::to_string(++fxDies) + "\n";
				others += "    DeathFX = " + fxList(*fx) + "\n  End\n";
			}
		}
		else if (!m.isType("DestroyDie"))
			res.skipped.push_back(name + ": Behaviors/" + moduleName(m.type()));
	}
	s += others;
	if (flight.empty())
	{
		res.notes.push_back(name + ": no BezierProjectile or ProjectileUpdate, flown in a straight line");
		flight = "    FirstHeight = 0\n    SecondHeight = 0\n    FirstPercentIndent = 30%\n    SecondPercentIndent = 70%\n"
		         "    FlightPathAdjustDistPerSecond = 1000\n";
	}
	fillWeaponSlots(s, "");
	s += "  Behavior = DumbProjectileBehavior ModuleTag_RA3Projectile\n" + flight + "  End\n";
	s += "  Behavior = PhysicsBehavior ModuleTag_RA3Physics\n    Mass = 0.01\n  End\n";
	// (R5.10) one that goes off by running into things is as wide as its geometry says (a torpedo: 20 to each side)
	float runnerRadius = 0.0f;
	if (runsIntoThings)
	{
		const TokenObject geo = t.object("Geometry");
		const std::vector<TokenObject> shapes = geo.valid() ? geo.list("Shape") : std::vector<TokenObject>();
		if (!shapes.empty())
			runnerRadius = std::max(shapes[0].getFloat("MajorRadius", 1), shapes[0].getFloat("MinorRadius", 1));
	}
	if (runnerRadius > 1.0f)
		s += "  Geometry = SPHERE\n  GeometryIsSmall = No\n  GeometryMajorRadius = " + num(runnerRadius) + "\n";
	else
		s += "  Geometry = SPHERE\n  GeometryIsSmall = Yes\n  GeometryMajorRadius = 1\n";
	s += "End\n\n";
	res.projectileIni += s;
	return name;
}

std::string Importer::armor(const Asset &a)
{
	const std::string name = opt.prefix + a.instanceName();
	if (done.count("A:" + name))
		return name;
	done.insert("A:" + name);
	if (opt.directBinaryTemplates)
	{
		res.binaryArmors.push_back({name, &a});
		return name;
	}
	const TokenObject t = TokenObject::root(a);
	std::string s = "Armor " + name + "\n";
	s += "  Armor = DEFAULT " + num(t.getFloat("Default", 1) * 100) + "%\n";
	for (const TokenObject &e : t.list("Armor"))
	{
		// (a value for a damage type the engine has not got would overwrite its stand-in's own: left out)
		if (engineDamageStandIn(enumName(DamageTypeNames, e.getInt("Damage"))))
			continue;
		s += std::string("  Armor = ") + damageType(e.getInt("Damage")) + " " + num(e.getFloat("Percent", 1) * 100) + "%\n";
	}
	if (t.getFloat("DamageScalar", 1) != 1)
		s += "  DamageScalar = " + num(t.getFloat("DamageScalar", 1) * 100) + "%\n";
	if (t.getFloat("SideDamageScalar", 1) != 1)
		s += "  SideDamageScalar = " + num(t.getFloat("SideDamageScalar", 1) * 100) + "%\n";
	if (t.getFloat("RearDamageScalar", 1) != 1)
		s += "  RearDamageScalar = " + num(t.getFloat("RearDamageScalar", 1) * 100) + "%\n";
	// OpenCNC (rules 4, E95 11-30, the armor package: AR-4 / AR-2; r42 result B part 2 six-3 B; 6FA100 reads the compiled
	// entries, E1 + E2) the table as the compiled data holds it, read only under rules 4 (ArmorTemplate::ra3Coefficient): the
	// default and each entry in the compiled order with its repeats, each its value as the data holds it (20% compiled as
	// 20 x 0.01f: 0.199999988) and as the Armor lines above have it
	s += "  RA3ArmorDefault = " + rawNum(t.getFloat("Default", 1)) + " " + num(t.getFloat("Default", 1) * 100) + "%\n";
	for (const TokenObject &e : t.list("Armor"))
	{
		if (engineDamageStandIn(enumName(DamageTypeNames, e.getInt("Damage"))))
			continue;
		s += std::string("  RA3Armor = ") + damageType(e.getInt("Damage")) + " " + rawNum(e.getFloat("Percent", 1)) + " " +
		     num(e.getFloat("Percent", 1) * 100) + "%\n";
	}
	s += "End\n\n";
	res.armorIni += s;
	return name;
}

/// OpenCNC (E181 12-06, the aircraft move package: GGC_RA3_AIR_BANK_OLD; r47_result_C (continued) 4 (c), E1: 51E800) the original
/// client's roll of a HOVER / HOVER_TANK / WINGS one from its path's bend: LateralVelocityRollFactor (the XSD's 0.0) and
/// UniformAxialDamping (1.0) as new keys (the engine's keys of these names go into another formula). Red Alert 3, Uprising. Not
/// inlined (Importer::locomotor's chain)
#if defined(_MSC_VER)
__declspec(noinline)
#endif
void ra3BankLines(std::string &s, const TokenObject &t)
{
	s += "  RA3LateralRollFactor = " + rawNum(t.getFloat("LateralVelocityRollFactor", 0.0f)) + "\n";
	s += "  RA3UniformAxialDamping = " + rawNum(t.getFloat("UniformAxialDamping", 1.0f)) + "\n";
}

static bool ra3LocoXsdImportOn()
{
	if (GGC_LOGIC_ENV("GGC_RA3_LOCO_XSD_OLD") && GGC_LOGIC_ENV("GGC_RA3_LOCO_XSD_OLD")[0] == '1')
		return false;
	if (isUprisingData() &&
		((GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD") && GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD")[0] == '1') ||
		 (GGC_LOGIC_ENV("GGC_RAU_LOCOMOTOR_OLD") && GGC_LOGIC_ENV("GGC_RAU_LOCOMOTOR_OLD")[0] == '1')))
		return false;
	return true;
}

#if defined(_MSC_VER)
__declspec(noinline)
#endif
static void ra3DefaultLocomotorSetLine(std::string &s, const TokenObject &aiMod)
{
	if (!aiMod.valid())
		return;
	const int normal = enumValue(LocomotorSetTypeNames, "NORMAL");
	const int set = aiMod.getInt("DefaultLocomotorSet", normal);
	const int supersonic = enumValue(LocomotorSetTypeNames, "SUPERSONIC");
	const int attacking = enumValue(LocomotorSetTypeNames, "ATTACKING");
	const int exiting = enumValue(LocomotorSetTypeNames, "EXITING_PRODUCTION_STRUCTURE");
	const int specAct = enumValue(LocomotorSetTypeNames, "SPECIALABILITY_ACTIVE");
	int ours = 0;
	if (set >= 1 && set <= supersonic)
		ours = set;
	else if (set == attacking)
		ours = 8;
	else if (ra3LocoXsdImportOn() && exiting >= 0 && set == exiting)
		ours = 9;
	else if (ra3LocoXsdImportOn() && specAct >= 0 && set == specAct)
		ours = 10;
	if (ours != 0)
		s += "    RA3DefaultLocomotorSet = " + std::to_string(ours) + "\n";
}

#if defined(_MSC_VER)
__declspec(noinline)
#endif
void Importer::ra3LocoXsdLines(std::string &s, const TokenObject &t)
{
	if ((currentGame() != Game::RedAlert3 && currentGame() != Game::Uprising) || !ra3LocoXsdImportOn())
		return;
	const float accelPitchDeg = t.getFloat("AccelPitchLimit") * 180.0f / kPi;
	if (accelPitchDeg != 0.0f)
		s += "  DecelerationPitchLimit = " + num(accelPitchDeg) + "\n";
	if (t.getBool("DontNegateDeceleratePitchFactor"))
		s += "  RA3DontNegateDecelPitch = Yes\n";
	const float bounceDeg = t.getFloat("BounceKick") * 180.0f / kPi;
	if (bounceDeg != 0.0f)
		s += "  BounceAmount = " + num(bounceDeg) + "\n";
	if (t.getFloat("PitchByZVelCoef") != 0.0f)
		s += "  PitchInDirectionOfZVelFactor = " + rawNum(t.getFloat("PitchByZVelCoef")) + "\n";
	if (t.getFloat("ForwardVelocityPitchFactor") != 0.0f)
		s += "  ForwardVelocityPitchFactor = " + rawNum(t.getFloat("ForwardVelocityPitchFactor")) + "\n";
	const float wheelTurnDeg = t.getFloat("WheelTurnAngle") * 180.0f / kPi;
	if (wheelTurnDeg != 0.0f)
		s += "  FrontWheelTurnAngle = " + num(wheelTurnDeg) + "\n";
	if (t.getFloat("MaximumWheelExtension") != 0.0f)
		s += "  MaximumWheelExtension = " + rawNum(t.getFloat("MaximumWheelExtension")) + "\n";
	if (t.getFloat("MaximumWheelCompression") != 0.0f)
		s += "  MaximumWheelCompression = " + rawNum(t.getFloat("MaximumWheelCompression")) + "\n";
	if (t.getFloat("RudderCorrectionDegree") != 0.0f)
		s += "  RudderCorrectionDegree = " + rawNum(t.getFloat("RudderCorrectionDegree")) + "\n";
	if (t.getFloat("RudderCorrectionRate") != 0.0f)
		s += "  RudderCorrectionRate = " + rawNum(t.getFloat("RudderCorrectionRate")) + "\n";
	if (t.getFloat("ElevatorCorrectionDegree") != 0.0f)
		s += "  ElevatorCorrectionDegree = " + rawNum(t.getFloat("ElevatorCorrectionDegree")) + "\n";
	if (t.getFloat("ElevatorCorrectionRate") != 0.0f)
		s += "  ElevatorCorrectionRate = " + rawNum(t.getFloat("ElevatorCorrectionRate")) + "\n";
	if (t.getFloat("AeleronCorrectionDegree") != 0.0f)
		s += "  RA3AeleronCorrectionDegree = " + rawNum(t.getFloat("AeleronCorrectionDegree")) + "\n";
	if (t.getFloat("AeleronCorrectionRate") != 0.0f)
		s += "  RA3AeleronCorrectionRate = " + rawNum(t.getFloat("AeleronCorrectionRate")) + "\n";
	if (const Asset *bktm = ref(t, "BounceKickTerrainMap", "BounceKickTerrainMapping"))
	{
		if (bktm->data && bktm->size >= 12)
		{
			const uint32_t cnt = bktm->u32(4);
			const uint32_t off = bktm->u32(8);
			if (cnt > 0 && (uint64_t)off + (uint64_t)cnt * 8 <= bktm->size)
			{
				std::string entries;
				for (uint32_t i = 0; i < cnt; ++i)
				{
					const int32_t cls = (int32_t)bktm->u32(off + i * 8);
					float mult = 1.0f;
					memcpy(&mult, bktm->data + off + i * 8 + 4, 4);
					entries += " " + std::to_string(cls) + ":" + rawNum(mult);
				}
				if (!entries.empty())
					s += "  RA3BounceKickTerrainMap =" + entries + "\n";
			}
		}
	}
	s += "  RA3LookAheadMult = " + rawNum(t.getFloat("LookAheadMult", 1.0f)) + "\n";
	s += "  RA3AbsoluteMinHeightWorldSpace = " + rawNum(t.getFloat("AbsoluteMinHeightWorldSpace", -1000.0f)) + "\n";
	if (t.getFloat("SpeedBasedHeightOffset") != 0.0f)
		s += "  RA3SpeedBasedHeightOffset = " + rawNum(t.getFloat("SpeedBasedHeightOffset")) + "\n";
	if (t.getFloat("PreferredAttackHeight") != 0.0f)
		s += "  RA3PreferredAttackHeight = " + rawNum(t.getFloat("PreferredAttackHeight")) + "\n";
	if (t.getFloat("PreferredHeightPitchingEpsilon", 10.0f) != 10.0f)
		s += "  RA3PreferredHeightPitchingEpsilon = " + rawNum(t.getFloat("PreferredHeightPitchingEpsilon", 10.0f)) + "\n";
	if (t.getBool("BrakeBeforeReorienting"))
		s += "  RA3BrakeBeforeReorienting = Yes\n";
	if (t.has("IgnoreLowSpeedAngleMultiplier") && t.getBool("IgnoreLowSpeedAngleMultiplier"))
		s += "  RA3IgnoreLowSpeedAngleMultiplier = Yes\n";
	const TokenObject jld = t.object("JetLocomotorData");
	if (jld.valid())
	{
		const std::vector<uint32_t> opts = jld.getFlags("Options", 1);
		if (!opts.empty() && (opts[0] & 1u) != 0)
			s += "  RA3JetNoCircleWhileUsingSpecialPower = Yes\n";
		if (jld.getFloat("AttackPathClimbDistance") != 0.0f)
			s += "  RA3AttackPathClimbDistance = " + rawNum(jld.getFloat("AttackPathClimbDistance")) + "\n";
		if (jld.getFloat("AttackPathDiveDistanceStart") != 0.0f)
			s += "  RA3AttackPathDiveDistanceStart = " + rawNum(jld.getFloat("AttackPathDiveDistanceStart")) + "\n";
		if (jld.getFloat("AttackPathDiveDistanceEnd") != 0.0f)
			s += "  RA3AttackPathDiveDistanceEnd = " + rawNum(jld.getFloat("AttackPathDiveDistanceEnd")) + "\n";
	}
}

/// OpenCNC (rules 4, E210 12-08, the 12-07 order's 9-8 SEA_Z744; 744630 / 6FAF10, E1; the data E2: claude_docs/loco_tools/c9_loco.xml) a
/// SEA_LEVEL_SMOOTH_Z locomotor's own step as its data holds it, for Locomotor::ra3SeaStep (read only there, GGC_RA3_SEA_Z744_OLD unset):
/// TakeOffAndLandingSpeed (a logic frame's), TakeOffAndLandingSlowDownDelta, TakeOffAndLandingSlowDownTime (seconds, the XSD's 2 s),
/// EasingPercentage with EasingTakeOffAndLanding, PreferredHeightDamping (the XSD's 1.0), AbsoluteMinHeightWorldSpace (the data's
/// -1000). New keys: the engine's TakeOffAndLandingSpeed / PreferredHeightDamping and the aircraft's RA3TakeOffAndLanding* are read
/// elsewhere (JetAIUpdate asks the current locomotor's). Red Alert 3, Uprising. Not inlined (Importer::locomotor's chain)
#if defined(_MSC_VER)
__declspec(noinline)
#endif
static void ra3SeaStepLines(std::string &s, const TokenObject &t)
{
	s += "  RA3SeaStepSpeed = " + rawNum(t.getFloat("TakeOffAndLandingSpeed")) + "\n";
	s += "  RA3SeaStepSlowDownDelta = " + rawNum(t.getFloat("TakeOffAndLandingSlowDownDelta")) + "\n";
	s += "  RA3SeaStepSlowDownTime = " + rawNum(t.getFloat("TakeOffAndLandingSlowDownTime", 2.0f)) + "\n";
	if (t.getBool("EasingTakeOffAndLanding"))
		s += "  RA3SeaStepEasing = " + rawNum(t.getFloat("EasingPercentage")) + "\n";
	s += "  RA3SeaHeightDamping = " + rawNum(t.getFloat("PreferredHeightDamping", 1.0f)) + "\n";
	s += "  RA3SeaMinZ = " + rawNum(t.getFloat("AbsoluteMinHeightWorldSpace", -1000.0f)) + "\n";
}

// LocomotorTemplate is an "Xml"-group type (plain structure), read by field name (the game's compiled layout)
std::string Importer::locomotor(const Asset &l, float speed, float gravityMult, bool squad)
{
	const TokenObject t = l.data ? TokenObject::root(l) : TokenObject();
	auto f = [&](const char *field) { return t.getFloat(field); };
	auto b = [&](const char *field) { return t.getBool(field); };
	const uint32_t surfaces = t.getU32("Surfaces", 1);
	const int appearance = t.getInt("Appearance", 1);
	// (multi-game 1.3.10b) a squad's (the invisible centre of Command & Conquer 3's and Kane's Wrath's infantry squads)
	// winged one (the Shadow squad's gliders) hovers: it does not circle (its members, hovering, would chase it round)
	const char *appName = enumName(AppearanceNames, appearance);
	const bool squadHovers = squad && structuredGame(currentGame()) && appName && !strcmp(appName, "WINGS");
	char suffix[48];
	snprintf(suffix, sizeof(suffix), "_%d", (int)roundf(speed));
	// (for an object with its own gravity: the lift is in parts of it)
	if (gravityMult != 1)
		snprintf(suffix + strlen(suffix), sizeof(suffix) - strlen(suffix), "_g%g", gravityMult);
	if (squadHovers)
		snprintf(suffix + strlen(suffix), sizeof(suffix) - strlen(suffix), "_squad");
	const std::string name = opt.prefix + l.instanceName() + suffix;
	if (done.count("L:" + name))
		return name;
	done.insert("L:" + name);
	if (opt.directBinaryTemplates)
	{
		const bool w2aOld = GGC_LOGIC_ENV("GGC_RA3_W2A_OLD") && GGC_LOGIC_ENV("GGC_RA3_W2A_OLD")[0] == '1';
		const Asset *waterFx = w2aOld ? nullptr : ref(t, "WaterToAirTransitionFX", "FXList");
		std::string waterFxName = waterFx ? fxList(*waterFx) : std::string();
		res.binaryLocomotors.push_back({name, &l, speed, gravityMult, squad, std::move(waterFxName)});
		return name;
	}
	const float damagedPct = f("MaxSpeedDamaged"), turnTime = f("TurnTimeSeconds"), turnTimeDamaged = f("TurnTimeDamagedSeconds"),
	            accelS = f("AccelerationSeconds"), brakeS = f("BrakingSeconds");
	// LocomotorSurface: GROUND, WATER, CLIFF, AIR, RUBBLE as the engine's; DEEP_WATER (the ships': R5.6) is water to the
	// engine too
	std::string surf;
	static const char *const ENGINE_SURFACES[] = {"GROUND", "WATER", "CLIFF", "AIR", "RUBBLE"};
	for (int bit = 0; bit < 5; ++bit)
		if ((surfaces >> bit & 1) || (bit == 1 && (surfaces >> enumValue(LocomotorSurfaceNames, "DEEP_WATER") & 1)))
			surf += std::string(surf.empty() ? "" : " ") + ENGINE_SURFACES[bit];
	if (surf.empty())
		surf = "GROUND";
	// BehaviorZ: the ships keep to the sea's surface (SEA_LEVEL, SEA_LEVEL_SMOOTH_Z); what flies (an AIR surface) keeps
	// to its preferred height over the ground or the sea, as the engine's (R5.6); the rest has no height of its own
	const int behaviorZ = t.getInt("BehaviorZ");
	const char *zName = enumName(LocoZNames, behaviorZ);
	const char *app = enumName(AppearanceNames, appearance);
	const bool air = (surfaces >> enumValue(LocomotorSurfaceNames, "AIR") & 1) != 0;
	const bool rauShipSeaLevel = isUprisingData() && !air && app && !strcmp(app, "SHIP") &&
		zName && !strcmp(zName, "SURFACE_RELATIVE_HEIGHT") &&
		!(GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD") && GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD")[0] == '1') &&
		!(GGC_LOGIC_ENV("GGC_RAU_UNIT_UNPACK_OLD") && GGC_LOGIC_ENV("GGC_RAU_UNIT_UNPACK_OLD")[0] == '1');
	const bool seaLevel = (zName && (!strcmp(zName, "SEA_LEVEL") || !strcmp(zName, "SEA_LEVEL_SMOOTH_Z"))) || rauShipSeaLevel;
	const char *engineZ = seaLevel ? "SEA_LEVEL" : "NO_Z_MOTIVE_FORCE";
	if (air && zName)
	{
		static const char *const Z_NAMES[][2] = {
			{"SURFACE_RELATIVE_HEIGHT", "SURFACE_RELATIVE_HEIGHT"},
			{"SURFACE_RELATIVE_HEIGHT_ALLOW_ZERO_HEIGHT", "SURFACE_RELATIVE_HEIGHT"},
			{"ABSOLUTE_HEIGHT", "ABSOLUTE_HEIGHT"},
			{"FIXED_SURFACE_RELATIVE_HEIGHT", "FIXED_SURFACE_RELATIVE_HEIGHT"},
			{"FIXED_ABSOLUTE_HEIGHT", "FIXED_ABSOLUTE_HEIGHT"},
			{"RELATIVE_TO_GROUND_AND_BUILDINGS", "FIXED_RELATIVE_TO_GROUND_AND_BUILDINGS"},
			{"SMOOTH_RELATIVE_TO_HIGHEST_LAYER", "RELATIVE_TO_HIGHEST_LAYER"},
		};
		for (const auto &z : Z_NAMES)
			if (!strcmp(zName, z[0]))
				engineZ = z[1];
	}
	const char *engineApp = "TREADS";
	if (app)
	{
		if (!strcmp(app, "TWO_LEGS") || !strcmp(app, "HUGE_TWO_LEGS") || !strcmp(app, "HORDE")) engineApp = "TWO_LEGS";
		else if (!strcmp(app, "FOUR_WHEELS")) engineApp = "FOUR_WHEELS";
		else if (!strcmp(app, "HOVER") || !strcmp(app, "HOVER_TANK") || !strcmp(app, "SHIP")) engineApp = "HOVER";
		else if (!strcmp(app, "WINGS")) engineApp = squadHovers ? "HOVER" : "WINGS";
		else if (!strcmp(app, "OTHER")) engineApp = "OTHER";
	}
	// The engine wants degrees per second. (IDA round 13, 13.2.2: 6FAA90) Red Alert 3's TurnTimeSeconds is a whole turn's
	// time, in steps: a logic frame turns at most 2 pi / ceil(seconds x 15) (the Hammer's 1.25 s: 19 steps, 18.947 degrees
	// a frame), so the rate that makes that a frame at 15 a second. Before: a half turn's time, half as fast
	// (GGC_RA3_TURNTIME_OLD=1; and the other SAGE games, not checked)
	const bool turnOld = GGC_LOGIC_ENV("GGC_RA3_TURNTIME_OLD") && GGC_LOGIC_ENV("GGC_RA3_TURNTIME_OLD")[0] == '1';
	const bool wholeTurn = !turnOld && (currentGame() == Game::RedAlert3 || currentGame() == Game::Uprising);
	auto rateOf = [wholeTurn](float seconds, float fallback) -> float
	{
		if (seconds <= 0.01f)
			return fallback;
		if (!wholeTurn)
			return 180.0f / seconds;
		const float steps = ceilf(seconds * 15.0f);
		return 360.0f / steps * 15.0f;
	};
	const float turnRate = rateOf(turnTime, 360.0f);
	const float turnRateDamaged = rateOf(turnTimeDamaged, turnRate);
	const float accel = speed / (accelS > 0.05f ? accelS : 0.05f);
	float brake = speed / (brakeS > 0.05f ? brakeS : 0.05f);
	// (IDA round 14, 14.4.3: 777B80) Red Alert 3 brakes by its top speed / ceil(BrakingSeconds x 15) a logic frame (the
	// Hammer's 0.01 s: all of it in one frame; 0.5 s: in 8); none of BrakingSeconds: at once (the engine's default).
	// GGC_RA3_MOVE14_OLD=1: speed / BrakingSeconds (at least 0.05 s), as before
	const bool move14Old = GGC_LOGIC_ENV("GGC_RA3_MOVE14_OLD") && GGC_LOGIC_ENV("GGC_RA3_MOVE14_OLD")[0] == '1';
	const bool brakeSteps = !move14Old && (currentGame() == Game::RedAlert3 || currentGame() == Game::Uprising);
	if (brakeSteps)
	{
		const float steps = ceilf(brakeS * 15.0f);
		brake = steps >= 1.0f ? speed * 15.0f / steps : 0.0f;
	}
	std::string s = "Locomotor " + name + "\n";
	s += "  Surfaces = " + surf + "\n";
	s += "  Speed = " + num(speed) + "\n";
	s += "  SpeedDamaged = " + num(speed * (damagedPct > 0 ? damagedPct : 1)) + "\n";
	s += "  TurnRate = " + num(turnRate) + "\n";
	s += "  TurnRateDamaged = " + num(turnRateDamaged) + "\n";
	s += "  Acceleration = " + num(accel) + "\n";
	s += "  AccelerationDamaged = " + num(accel) + "\n";
	if (brake > 0.0f)
		s += "  Braking = " + num(brake) + "\n";
	s += "  MinTurnSpeed = " + num(speed * f("MinTurnSpeed")) + "\n";
	s += std::string("  ZAxisBehavior = ") + engineZ + "\n";
	// (2026-11-01) SURFACE_RELATIVE_HEIGHT on water without AIR (the Mecha Tengu's water locomotor): it stands on the
	// water's surface (Locomotor::locoUpdate_moveTowardsPosition: its height from there, not the sea's floor)
	if (!air && zName && !strcmp(zName, "SURFACE_RELATIVE_HEIGHT") && ((surfaces >> enumValue(LocomotorSurfaceNames, "WATER") & 1)
		|| (surfaces >> enumValue(LocomotorSurfaceNames, "DEEP_WATER") & 1)))
		s += "  RA3StandsOnWater = Yes\n";
	// on the sea: the height under (the submarines) or over the water's surface (Locomotor::getSeaLevelZ)
	if (seaLevel && f("PreferredHeight") != 0)
		s += "  PreferredHeight = " + num(f("PreferredHeight")) + "\n";
	if (seaLevel)
	{
		// (R5.6) SEA_LEVEL_SMOOTH_Z: it goes up or down to that height at TakeOffAndLandingSpeed, taken as units per
		// Red Alert 3 logic frame (15 a second: a submarine comes up from 40 down in about 1.8 s); 0, at once. And how
		// long after its last shot it stays up (ResubmergeDelay, its ATTACKING locomotor set)
		const float takeOffAndLanding = f("TakeOffAndLandingSpeed");
		if (zName && !strcmp(zName, "SEA_LEVEL_SMOOTH_Z") && takeOffAndLanding > 0)
			s += "  SeaLevelZSpeed = " + num(takeOffAndLanding * 15) + "\n";
		if (t.has("ResubmergeDelay"))
			s += "  ResubmergeDelay = " + num(f("ResubmergeDelay") * 1000) + "\n";
		// OpenCNC (rules 4, R42C-3; 744630, E1) and its seconds as they are, for the lock of the sea-level step against going
		// down (Locomotor.cpp, read only under rules 4: trunc(15 x 3 s) = 45 frames)
		if (t.has("ResubmergeDelay") && (currentGame() == Game::RedAlert3 || currentGame() == Game::Uprising))
			s += "  RA3ResubmergeDelaySeconds = " + rawNum(f("ResubmergeDelay")) + "\n";
		// (R11.2 (6)) where the surface counts as (WaterSurfaceHeightOffset: the Akula attacking, 9 under the water), and
		// whether it sets its object's SUBMERGED / SURFACED by it (SEA_LEVEL_SMOOTH_Z: Locomotor::handleBehaviorZ)
		if (f("WaterSurfaceHeightOffset") != 0)
			s += "  RA3WaterSurfaceOffset = " + num(f("WaterSurfaceHeightOffset")) + "\n";
		if (zName && !strcmp(zName, "SEA_LEVEL_SMOOTH_Z"))
			s += "  RA3SmoothZ = Yes\n";
		// OpenCNC (rules 4, E210 12-08, SEA_Z744) and its own step's numbers as the data holds them (ra3SeaStepLines; Locomotor::ra3SeaStep)
		if (zName && !strcmp(zName, "SEA_LEVEL_SMOOTH_Z") && (currentGame() == Game::RedAlert3 || currentGame() == Game::Uprising))
			ra3SeaStepLines(s, t);
		// (2026-10-29, test4) on the sea it has friction as on the ground: high over the sea floor the engine counts it as
		// in the air, where there is none (no AerodynamicFriction), so whatever pushed it sideways (stopping after a turn,
		// another ship) went on for ever: the Dreadnought made at f3276 drifted 600 off sideways onto the beach.
		// GGC_RA3_SEA_FRICTION_OLD=1: as before
		const bool seaFrictionOld = GGC_LOGIC_ENV("GGC_RA3_SEA_FRICTION_OLD") && GGC_LOGIC_ENV("GGC_RA3_SEA_FRICTION_OLD")[0] == '1';
		if (!air && !seaFrictionOld)
			s += "  Apply2DFrictionWhenAirborne = Yes\n";
	}
	if (air)
	{
		// (R5.6) flying: the height over the ground or the sea it keeps, how quickly it gets there, the lift that holds
		// it up (Red Alert 3 gives it in parts of the object's gravity: RA3Base's GameData.ini has 64 per second
		// squared, the aircraft's Physics 30 times that), when it counts as in the air (for the anti-air weapons). It
		// flies under its own power, without sliding sideways in the turns; the winged ones (WINGS) keep their speed
		// (MinSpeed, in parts of its speed: Red Alert 3's are above 1) and circle
		const float RA3_GRAVITY = 64.0f * gravityMult;
		const float lift = f("Lift"), liftDamaged = f("LiftDamaged");
		if (f("PreferredHeight") != 0)
			s += "  PreferredHeight = " + num(f("PreferredHeight")) + "\n";
		if (f("PreferredHeightDamping") > 0)
			s += "  PreferredHeightDamping = " + num(f("PreferredHeightDamping")) + "\n";
		s += "  Lift = " + num(lift * RA3_GRAVITY) + "\n";
		s += "  LiftDamaged = " + num((liftDamaged > 0 ? liftDamaged : lift) * RA3_GRAVITY) + "\n";
		s += "  AllowAirborneMotiveForce = Yes\n";
		s += "  Apply2DFrictionWhenAirborne = Yes\n";
		if (t.has("AirborneTargetingHeight"))
			s += "  AirborneTargetingHeight = " + std::to_string(t.getInt("AirborneTargetingHeight")) + "\n";
		if (f("MinSpeed") > 0 && !squadHovers)
			s += "  MinSpeed = " + num(speed * std::min(f("MinSpeed"), 1.0f)) + "\n";
		if (f("CirclingRadius") != 0 && !squadHovers)
			s += "  CirclingRadius = " + num(f("CirclingRadius")) + "\n";
		// (test10) CirclingSpeed: the speed it circles at with nothing to do, a part of its top speed (the leeched drone's 50%:
		// it circles its master at about 75), though its MinSpeed is more (Locomotor::maintainCurrentPositionWings).
		// GGC_RA3_CIRCLING_SPEED_OLD=1: at its least speed, as before
		const bool circlingSpeedOld = GGC_LOGIC_ENV("GGC_RA3_CIRCLING_SPEED_OLD") && GGC_LOGIC_ENV("GGC_RA3_CIRCLING_SPEED_OLD")[0] == '1';
		if (f("CirclingSpeed") > 0 && !squadHovers && !circlingSpeedOld)
			s += "  RA3CirclingSpeed = " + num(f("CirclingSpeed")) + "\n";
		// (rules 4, F10 S5; IDA round 23 B 23.4.5.2) AttackPathTrailDistance (the template's +324): 80DD30's "too
		// close to strafe" is 0.75 of it (RA3FsmTable.cpp tooCloseToStrafe)
		if (f("AttackPathTrailDistance") > 0)
			s += "  RA3AttackPathTrailDistance = " + num(f("AttackPathTrailDistance")) + "\n";
		// (rules 4, S-E3 = SM-13 W-7; r34 B R34-18, E1 + E2: +0x148 / +0x14C, read by 786C80 and 7FFE20 through 600B10)
		// AttackPathTrailDistanceMinScale / MaxScale: the random scale of the trail (XSD's default 1.0 each when not given;
		// the data: the Vindicator's 0.8 / 1.2, the leeched drone's none)
		if (t.has("AttackPathTrailDistanceMinScale"))
			s += "  RA3AttackPathTrailDistanceMinScale = " + num(f("AttackPathTrailDistanceMinScale")) + "\n";
		if (t.has("AttackPathTrailDistanceMaxScale"))
			s += "  RA3AttackPathTrailDistanceMaxScale = " + num(f("AttackPathTrailDistanceMaxScale")) + "\n";
		// (rules 4, F10; the original's test16-5,6, E3) its aircraft go straight up out of their pad and down into it at
		// TakeOffAndLandingSpeed a logic frame (the Vindicator 20, the Apollo 10: times 15 a second, as the Japanese
		// transformers' TakeOffAndLandingSpeed below), slower within TakeOffAndLandingSlowDownDelta (25) of the end: read
		// only by Red Alert 3's aircraft machine (JetAIUpdate.cpp RA3AirVerticalState); the engine's own
		// TakeOffAndLandingSpeed (handleBehaviorZ for every rules) stays as it is
		if (f("TakeOffAndLandingSpeed") > 0)
		{
			s += "  RA3TakeOffAndLandingSpeed = " + num(f("TakeOffAndLandingSpeed") * 15) + "\n";
			s += "  RA3TakeOffAndLandingSlowDownDelta = " + num(f("TakeOffAndLandingSlowDownDelta")) + "\n";
			// OpenCNC (rules 4, T38-11 / W-05; IDA round 32 C R32-22, E1: 6FAF10 reads the template's +0x13C SlowDownTime and,
			// with EasingTakeOffAndLanding (+0x188), its EasingPercentage (+0x140)) both, for RA3AirVerticalState's step
			// (JetAIUpdate.cpp ra3VerticalStep, GGC_RA3_VSTEP_6FAF10_OLD): the time in seconds, the percentage only with the flag
			s += "  RA3TakeOffAndLandingSlowDownTime = " + num(f("TakeOffAndLandingSlowDownTime")) + "\n";
			if (b("EasingTakeOffAndLanding"))
				s += "  RA3TakeOffAndLandingEasing = " + num(f("EasingPercentage") * 100) + "%\n";
		}
	}
	// (R5.9) EasingTakeOffAndLanding (the Japanese transformers, flying or walking): up to its height or down to the
	// ground at TakeOffAndLandingSpeed (units per Red Alert 3 logic frame, as SEA_LEVEL_SMOOTH_Z's), slower near the end
	// (EasingPercentage), whatever its lift
	// (multi-game 1.3.10b) and Command & Conquer 3's and Kane's Wrath's flying one whose lift only holds it up (100%: the
	// Shadows' gliders; their aircraft's is more): up and down at TakeOffAndLandingSpeed too (on its lift it would not
	// climb)
	const bool liftOnly = air && structuredGame(currentGame()) && f("Lift") <= 1.0f && zName &&
	                      !strcmp(zName, "SURFACE_RELATIVE_HEIGHT");
	// (2026-10-30, test5 f12044) the Sea-Wing's aircraft (an air locomotor with WaterToAirTransitionFX): out of the water
	// at its TakeOffAndLandingSpeed too (the original's was in the air within a few frames; on its lift, 120% of gravity,
	// it took over 2 s to reach the surface). And that FX where it crosses the water's surface (RA3WaterTransitionFX: the
	// white splash; the water locomotor's, FX_JapanAntiAirShipTransitionToWater, as it goes in). GGC_RA3_W2A_OLD=1: neither
	const bool w2aOld = GGC_LOGIC_ENV("GGC_RA3_W2A_OLD") && GGC_LOGIC_ENV("GGC_RA3_W2A_OLD")[0] == '1';
	const Asset *waterFx = w2aOld ? nullptr : ref(t, "WaterToAirTransitionFX", "FXList");
	if (waterFx)
		s += "  RA3WaterTransitionFX = " + fxList(*waterFx) + "\n";
	if ((b("EasingTakeOffAndLanding") || liftOnly || (waterFx && air)) && f("TakeOffAndLandingSpeed") > 0 && strcmp(engineZ, "SEA_LEVEL") != 0)
	{
		s += "  TakeOffAndLandingSpeed = " + num(f("TakeOffAndLandingSpeed") * 15) + "\n";
		if (f("EasingPercentage") > 0)
			s += "  TakeOffAndLandingEasing = " + num(f("EasingPercentage") * 100) + "%\n";
	}
	// OpenCNC (rules 4, E153 12-05, package 9B: ARP-8 / R42B-26) EasingPercentage as the data holds it, for TakeOffAndLandingEasing / RA3TakeOffAndLandingEasing
	// (GGC_RA3_RAWPCT_EASING_OLD; LC-11)
	if (f("EasingPercentage") > 0)
		s += "  RA3EasingRaw = " + rawNum(f("EasingPercentage")) + "\n";
	s += std::string("  Appearance = ") + engineApp + "\n";
	// (S3-3, IDA round 13 13.2.1) ReorientIfTurnTooSharp with SlowTurnRadius 0, not in the air: Red Alert 3's move machine
	// turns it on the spot to its path before it moves (RotateToPath; within 9 degrees it takes the heading at once:
	// Locomotor::ra3StartTurn). GGC_RA3_STARTTURN_OLD=1: it turns as it goes, as before
	const bool startTurnOld = GGC_LOGIC_ENV("GGC_RA3_STARTTURN_OLD") && GGC_LOGIC_ENV("GGC_RA3_STARTTURN_OLD")[0] == '1';
	if (!startTurnOld && !air && (currentGame() == Game::RedAlert3 || currentGame() == Game::Uprising) &&
	    b("ReorientIfTurnTooSharp") && f("SlowTurnRadius") == 0)
	{
		s += "  RA3ReorientAtStart = Yes\n";
	}
	// (rules 4, M0) Red Alert 3's own values for the new mover, as its data holds them (inheritance resolved): angles in
	// radians, MinSpeed a part of its speed (may be above 1: the engine's MinSpeed above is clamped), times in seconds,
	// Appearance its own (ships and four-wheelers apart). Read by nothing yet but RA3FastTurnRadius, which
	// Locomotor::ra3NewPath uses only with RA3ReorientAtStart (IDA round 14, 14.4.1: the turning radius it has when it moves
	// faster than a quarter of its top speed: a new path is then a curve, else it keeps its straight lines)
	if (currentGame() == Game::RedAlert3 || currentGame() == Game::Uprising)
	{
		// (e7_surf) Red Alert 3's surface bits as they are (the engine's Surfaces above keeps five): 696FC0's gate (CB122C) and
		// 688C70's surface class read them (Pathfinder::ra3SurfMask, rules 4)
		s += "  RA3Surfaces = " + std::to_string((unsigned long)surfaces) + "\n";
		s += "  RA3FastTurnRadius = " + rawNum(f("FastTurnRadius")) + "\n";
		s += "  RA3SlowTurnRadius = " + rawNum(f("SlowTurnRadius")) + "\n";
		s += "  RA3MinRandomTurnRadiusScale = " + rawNum(t.getFloat("MinRandomTurnRadiusScale", 1.0f)) + "\n";
		s += "  RA3MaxRandomTurnRadiusScale = " + rawNum(t.getFloat("MaxRandomTurnRadiusScale", 1.0f)) + "\n";
		s += "  RA3MaxTurnWithoutReform = " + rawNum(t.getFloat("MaxTurnWithoutReform", 2.0f * kPi)) + "\n";
		s += "  RA3TurnThresholdHS = " + rawNum(t.getFloat("TurnThresholdHS", kPi)) + "\n";
		s += "  RA3MinSpeed = " + rawNum(f("MinSpeed")) + "\n";
		s += "  RA3AccelerationSeconds = " + rawNum(t.getFloat("AccelerationSeconds", 1.0f)) + "\n";
		s += "  RA3BrakingSeconds = " + rawNum(t.getFloat("BrakingSeconds", 1.0f)) + "\n";
		s += std::string("  RA3TurnWhileMoving = ") + (t.getBool("TurnWhileMoving", true) ? "Yes" : "No") + "\n";
		if (app)
			s += std::string("  RA3Appearance = ") + app + "\n";
		const TokenObject jet = t.object("JetLocomotorData");
		if (jet.valid() && jet.has("AttackPathStartRunDistance"))
			s += "  RA3AttackPathStartRunDistance = " + rawNum(jet.getFloat("AttackPathStartRunDistance")) + "\n";
		// (rules 4, M2) the rest the new mover reads (RA3Mover: 6AD3A0 the curve, 79C930 / 78D1D0 / 78D6C0 the facing,
		// 6FAA90 the turn rate, 6FAD50 the slowing down, the backing up): BehaviorZ its own (FLOATING_Z: no second try at
		// a curve), the turn times in seconds, angles in radians, BackingUpAngle a part of pi, BackingUpSpeed of its speed
		if (zName)
			s += std::string("  RA3BehaviorZ = ") + zName + "\n";
		s += std::string("  RA3CanMoveBackward = ") + (b("CanMoveBackward") ? "Yes" : "No") + "\n";
		s += std::string("  RA3ReorientIfTurnTooSharp = ") + (b("ReorientIfTurnTooSharp") ? "Yes" : "No") + "\n";
		s += std::string("  RA3ClampOrientationToPathTangent = ") + (b("ClampOrientationToPathTangent") ? "Yes" : "No") + "\n";
		s += "  RA3TurnTimeSeconds = " + rawNum(t.getFloat("TurnTimeSeconds", 1.0f)) + "\n";
		s += "  RA3TurnTimeDamagedSeconds = " + rawNum(t.getFloat("TurnTimeDamagedSeconds", 0.0f)) + "\n";
		s += "  RA3TurnThreshold = " + rawNum(t.getFloat("TurnThreshold", kPi / 12.0f)) + "\n";
		s += "  RA3TurnPivotOffset = " + rawNum(f("TurnPivotOffset")) + "\n";
		s += "  RA3BackingUpSpeed = " + rawNum(t.getFloat("BackingUpSpeed", 0.75f)) + "\n";
		s += std::string("  RA3BackingUpStopWhenTurning = ") + (b("BackingUpStopWhenTurning") ? "Yes" : "No") + "\n";
		s += "  RA3BackingUpDistanceMin = " + rawNum(f("BackingUpDistanceMin")) + "\n";
		s += "  RA3BackingUpDistanceMax = " + rawNum(f("BackingUpDistanceMax")) + "\n";
		s += "  RA3BackingUpAngle = " + rawNum(t.getFloat("BackingUpAngle", 0.5f)) + "\n";
		// (M2) 777DC0's model conditions (ACCELERATE / DECELERATE below AccDecTrigger times its top speed, WALKING within
		// WalkDistance of the end) and 79CD10's CirclingRadius
		s += "  RA3AccDecTrigger = " + rawNum(t.getFloat("AccDecTrigger", 0.5f)) + "\n";
		s += "  RA3WalkDistance = " + rawNum(f("WalkDistance")) + "\n";
		s += "  RA3CirclingRadius = " + rawNum(f("CirclingRadius")) + "\n";
		ra3BankLines(s, t);	// (E181 12-06, the aircraft move package: GGC_RA3_AIR_BANK_OLD)
	}
	// (2026-10-29, test4) the ships and hovercraft (the engine's HOVER, which keeps its speed in the turns) slow down to
	// turn as Red Alert 3's (Locomotor::ra3TurnSpeed); ClampOrientationToPathTangent: already at 15 degrees.
	// GGC_RA3_SHIP_TURN_OLD=1: at full speed, as before
	const bool shipTurnOld = GGC_LOGIC_ENV("GGC_RA3_SHIP_TURN_OLD") && GGC_LOGIC_ENV("GGC_RA3_SHIP_TURN_OLD")[0] == '1';
	if (!air && !strcmp(engineApp, "HOVER") && !shipTurnOld)
	{
		s += "  RA3TurnSlowdown = Yes\n";
		if (b("ClampOrientationToPathTangent"))
			s += "  RA3ClampToPathTangent = Yes\n";
	}
	s += "  AccelerationPitchLimit = " + num(f("AccelPitchLimit") * 180.0f / kPi) + "\n";
	s += "  PitchStiffness = " + num(f("PitchStiffness")) + "\n";
	s += "  RollStiffness = " + num(f("RollStiffness")) + "\n";
	s += "  PitchDamping = " + num(f("PitchDamping")) + "\n";
	s += "  RollDamping = " + num(f("RollDamping")) + "\n";
	s += "  ForwardAccelerationPitchFactor = " + num(f("ForwardAccelerationPitchFactor")) + "\n";
	s += "  LateralAccelerationRollFactor = " + num(f("LateralAccelerationRollFactor")) + "\n";
	// (R5.13) a part of the bounding radius, from -1 (the rear) to 1 (the front); the Bullfrog's water locomotor says -25
	// (it swung round a point 750 behind it, 45 a frame): the rear
	s += "  TurnPivotOffset = " + num(std::max(-1.0f, std::min(1.0f, f("TurnPivotOffset")))) + "\n";
	s += std::string("  HasSuspension = ") + (b("HasSuspension") ? "Yes" : "No") + "\n";
	// OpenCNC (E194 12-07, the playtest package: PT7-1 / PT6-B1; 525AA0's template +0x17C, E1 + E2) UseTerrainSmoothing (33 templates,
	// FOUR_WHEELS / TREADS): the client's pose from the body's four corners, a corner over the water at the water's surface
	// (Drawable's ra3TerrainSmoothGround, GGC_RA3_WATER_WHEELS_OLD; read by no logic)
	if ((currentGame() == Game::RedAlert3 || currentGame() == Game::Uprising) && b("UseTerrainSmoothing"))
		s += "  RA3UseTerrainSmoothing = Yes\n";
	s += std::string("  CanMoveBackwards = ") + (b("CanMoveBackward") ? "Yes" : "No") + "\n";
	// OpenCNC (rules 4, E153 12-05, package 9: LC-5 / M-20 / R37-32; 7DCFD0's gate on the current locomotor's +371, E1 dlayer37)
	// LocomotorWorksWhenDead (the aircraft's and drones', Yuriko's: 21 templates): RA3LocomotorWorksWhenDead, read under rules 4
	// only (Locomotor::ra3LocoDeadOn; not the engine's key: rules 3 kept). GGC_RA3_LOCODEAD_OLD=1: not, as before
	if (b("LocomotorWorksWhenDead"))
		s += "  RA3LocomotorWorksWhenDead = Yes\n";
	// (R11.3) the reverse move order: it drives backwards all the way, at ReverseMoveSpeed (75%: a part of its speed)
	if (b("CanReverseMove"))
	{
		s += "  RA3CanReverseMove = Yes\n";
		s += "  RA3ReverseMoveSpeed = " + num(t.getFloat("ReverseMoveSpeed", 0.75f) * 100) + "%\n";
	}
	// (R11.1) what its object is while this is its locomotor (ActiveObjectStatus, ActiveModelConditions; the engine's
	// AIUpdateInterface::applyRA3LocomotorState): a water locomotor's WATER_LOCOMOTOR_ACTIVE (the Riptide ACV's torpedoes
	// need it) and OVER_WATER. Not SUBMERGED / SURFACED (a submarine's, kept by its SEA_LEVEL_SMOOTH_Z locomotor where it
	// is: R11.2 (6); before, by AIUpdateInterface: R5.6) nor the model condition OVER_WATER (kept by the locomotor where it
	// goes: R5.12, R10.14)
	{
		std::string status;
		const std::string all = flagNames(t.getFlags("ActiveObjectStatus", ObjectStatusWords), ObjectStatusNames);
		size_t from = 0;
		while (from < all.size())
		{
			size_t to = all.find(' ', from);
			if (to == std::string::npos)
				to = all.size();
			const std::string st = all.substr(from, to - from);
			from = to + 1;
			if (!st.empty() && st != "SUBMERGED" && st != "SURFACED")
				status += " " + st;
		}
		if (!status.empty())
			s += "  RA3ActiveStatus =" + status + "\n";
		std::string mc = conditionNames(t, "ActiveModelConditions", nullptr);
		const size_t ow = (mc + " ").find(" OVER_WATER ");
		if (ow != std::string::npos)
			mc.erase(ow, strlen(" OVER_WATER"));
		if (!mc.empty())
			s += "  RA3ActiveModelConditions =" + mc + "\n";
		// OpenCNC (rules 4, MC-1 L3; R38-02, E1 + E2: 73AAE0 clears the old locomotor's ActiveModelConditions and sets the new
		// one's) its OVER_WATER, left out above: RA3ActiveOverWater, read only under rules 4 (Locomotor::ra3OverWater744On)
		if (ow != std::string::npos)
			s += "  RA3ActiveOverWater = Yes\n";
	}
	// OpenCNC (rules 4, the locomotor package E102 11-30: LC-1 / LC-2; r42_result_C two-Q3 / one-Q1-1, E1) for every Red
	// Alert 3 locomotor its AirborneTargetingHeight (73AEA0 reads it for every one: the compiled data's 30, 2, 5, -10; the
	// engine's key above only for what flies) and its ForbiddenObjectStatus (796890: the Sea-Wing's water locomotors
	// forbid AIRBORNE_TARGET), read only under rules 4 (AIUpdate.cpp ra3AirborneTargetStep, ra3LocomotorForbidden)
	if (currentGame() == Game::RedAlert3 || currentGame() == Game::Uprising)
	{
		if (t.has("AirborneTargetingHeight"))
			s += "  RA3AirborneTargetingHeight = " + std::to_string(t.getInt("AirborneTargetingHeight")) + "\n";
		const std::string forbidden = flagNames(t.getFlags("ForbiddenObjectStatus", ObjectStatusWords), ObjectStatusNames);
		if (!forbidden.empty())
			s += "  RA3LocoForbiddenStatus = " + forbidden + "\n";
	}
	ra3LocoXsdLines(s, t);
	s += "End\n\n";
	res.locomotorIni += s;
	return name;
}

/// One RA3ModelDraw per draw module with model condition states (ScriptedModelDraw and the draw
/// modules built on it). The draw module reads its states, animations and sub-object scripts
/// from the GameObject itself (GameObject + DrawModule); the default state's model and turret are
/// written too, for when the states cannot be read. "" when no draw module has states.
std::string Importer::modelDraw(const TokenObject &t)
{
	std::string out;
	const std::vector<TokenObject> draws = t.list("Draws");
	for (size_t i = 0; i < draws.size(); ++i)
	{
		const TokenObject &d = draws[i];
		// a beam (LaserDraw) and tracers (TracerModelDraw): drawn by their own modules, which read the
		// GameObject's draw module and LaserStates at run time (R5.3)
		const char *beams = (d.isType("W3DLaserDraw") || d.isType("LaserDraw") || d.isType("W3DStreamDraw") || d.isType("StreamDraw")) ? "RA3LaserDraw"
		                  : (d.isType("W3DTracerDraw") || d.isType("TracerDraw") || d.isType("TracerModelDraw")) ? "RA3TracerDraw" : nullptr;
		if (beams)
		{
			out += std::string("  Draw = ") + beams + " ModuleTag_RA3Draw" + std::to_string(i) + "\n";
			out += "    GameObject = " + Sage::drawGameObjectTag(hex(t.asset()->instanceId)) + "\n";
			out += "    DrawModule = " + std::to_string(i) + "\n";
			out += WEAPON_SLOTS_LINE;
			out += "  End\n";
			continue;
		}
		// (R10.3) a prop's model (PropDraw, W3DPropDrawModuleData: the shrubs, the coral, the small rocks, the crates): no states, the one model
		if (d.isType("W3DPropDraw") || d.isType("PropDraw"))
		{
			if (const Asset *c = ref(d, "Model", "W3DContainer"))
			{
				out += "  Draw = RA3ModelDraw ModuleTag_RA3Draw" + std::to_string(i) + "\n";
				out += "    GameObject = " + Sage::drawGameObjectTag(hex(t.asset()->instanceId)) + "\n";
				out += "    DrawModule = " + std::to_string(i) + "\n";
				out += "    Model = " + hex(c->instanceId) + "\n";
				out += "  End\n";
			}
			else
				res.skipped.push_back("Draws/PropDraw (no model)");
			continue;
		}
		const std::vector<TokenObject> states = d.list("ModelConditionState");
		if (states.empty())
		{
			res.skipped.push_back("Draws/" + moduleName(d.type()));
			continue;
		}
		std::string model, turretBone, pitchBone;
		for (const TokenObject &st : states)
		{
			// (CC3, KW: the conditions are a string of names)
			if (!allZero(st.getFlags("ConditionsYes", ModelConditionWords)) || !st.getString("ConditionsYes").empty())
				continue;
			const TokenObject m = st.object("Model");
			if (m.valid())
				if (const Asset *c = ref(m, "Name", "W3DContainer"))
					model = hex(c->instanceId);
			const TokenObject tu = st.object("Turret");
			if (tu.valid())
			{
				turretBone = nameOrHash(tu, "TurretNameKey");
				pitchBone = nameOrHash(tu, "TurretPitch");
			}
			break;
		}
		std::string s = "  Draw = RA3ModelDraw ModuleTag_RA3Draw" + std::to_string(i) + "\n";
		s += "    GameObject = " + Sage::drawGameObjectTag(hex(t.asset()->instanceId)) + "\n";
		s += "    DrawModule = " + std::to_string(i) + "\n";
		if (!model.empty())
			s += "    Model = " + model + "\n";
		if (!turretBone.empty())
			s += "    TurretBone = " + turretBone + "\n";
		if (!pitchBone.empty())
			s += "    TurretPitchBone = " + pitchBone + "\n";
		s += WEAPON_SLOTS_LINE;
		s += "  End\n";
		out += s;
	}
	return out;
}

/// the KindOf names the engine knows
std::string Importer::kindOf(const TokenObject &t, bool *vehicle, bool *infantry, bool *structure)
{
	const std::vector<uint32_t> kind = t.getFlags("KindOf", KindOfWords);
	std::string kinds;
	for (const EnumName *e = KindOfNames; e->name; ++e)
		if (flagSet(kind, e->value))
		{
			if (vehicle && !strcmp(e->name, "VEHICLE")) *vehicle = true;
			if (infantry && !strcmp(e->name, "INFANTRY")) *infantry = true;
			if (structure && !strcmp(e->name, "STRUCTURE")) *structure = true;
			// (R6.6) the same kind under another name: an airfield (FS_AIR_FIELD), where the aircraft land; (R8.7) a
			// neutral tech building (NEUTRAL_TECH: the skirmish AI's TechBuilding targets, its share of them)
			const char *name = !strcmp(e->name, "FS_AIR_FIELD") ? "FS_AIRFIELD" : !strcmp(e->name, "NEUTRAL_TECH") ? "TECH_BUILDING" : e->name;
			if (opt.knowsKindOf && !opt.knowsKindOf(name))
			{
				res.skipped.push_back(std::string("KindOf ") + e->name);
				continue;
			}
			kinds += std::string(kinds.empty() ? "" : " ") + name;
		}
	// the engine's skirmish victory counts the structures marked MP_COUNT_FOR_VICTORY; Red Alert 3 counts
	// every structure except the ones marked IGNORE_FOR_VICTORY, and (R6.9 (1): VictoryConditions in Red Alert 3 mode
	// counts what is marked so, structure or not) the MCVs and the Japanese nanocores (EGG)
	bool isStructure = false, ignored = false, counted = false, base = false;
	for (const EnumName *e = KindOfNames; e->name; ++e)
		if (flagSet(kind, e->value))
		{
			isStructure |= !strcmp(e->name, "STRUCTURE");
			ignored |= !strcmp(e->name, "IGNORE_FOR_VICTORY");
			counted |= !strcmp(e->name, "MP_COUNT_FOR_VICTORY");
			base |= !strcmp(e->name, "MCV") || !strcmp(e->name, "EGG");
		}
	if ((isStructure || base) && !ignored && !counted && (!opt.knowsKindOf || opt.knowsKindOf("MP_COUNT_FOR_VICTORY")))
		kinds += std::string(kinds.empty() ? "" : " ") + "MP_COUNT_FOR_VICTORY";
	return kinds;
}

// AudioArrayVoice / AudioArraySound: {Sound, AudioType} entries. The sounds are RA3 audio events,
// which the engine knows by the same name (Common/SageAudio.h). AudioType values follow ThingTemplateVoiceType /
// ThingTemplateSoundType. (R5.12) The types the engine has a field for go there too (VoiceSelect...); every type goes to
// the unit's named sounds (UnitSpecificSounds), which the engine and OpenCNC ask for by name: the engine's own names
// where it has the sound (VoiceSupply, TurretMoveLoop, Deploy...), else the type's (VoiceSelectUnderFire,
// SoundCrushing...). The voices for a kind of object (ObjectSpecificEntry: attacking it, getting into it) are
// VoiceAttackUnit_<object>, VoiceEnterUnit_<object>; the voices others name (NamedEntry: an ability's, by its
// SpecialPowerTemplate) Named<hash>. An entry with an EvaEvent instead of a sound (a building captured) is not a unit's
// sound. t: the object, or an Override of its ModelConditionSoundSelectorClientBehavior (the same arrays)
void Importer::audioArrays(const TokenObject &t, std::string *fields, std::vector<std::pair<std::string, std::string>> &named)
{
	enum
	{
		FIELD = 1,  // the engine's field
		NAMED = 2,  // UnitSpecificSounds
		BOTH = FIELD | NAMED,
	};
	struct Field
	{
		int type;
		const char *name;
		int where;
	};
	static const Field voices[] = {
		{0, "VoiceSelect", BOTH}, {1, "VoiceSelectUnderConstruction", NAMED}, {2, "VoiceSelectBattle", NAMED},
		{3, "VoiceSelectIdleWorker", NAMED}, {4, "VoiceSelectUnderFire", NAMED}, {5, "VoiceMove", BOTH},
		{6, "VoiceMoveToHigherGround", NAMED}, {7, "VoiceMoveOverWalls", NAMED}, {8, "VoiceMoveWhileAttacking", NAMED},
		{9, "VoiceMoveLandToWater", NAMED}, {10, "VoiceMoveWaterToLand", NAMED}, {11, "VoiceRetreat", NAMED},
		{12, "VoiceRetreatToCastle", NAMED}, {13, "VoiceMoveToCamp", NAMED}, {14, "VoiceAttackMove", NAMED},
		{15, "VoiceCreated", BOTH}, {16, "VoiceFullyCreated", NAMED}, {17, "VoiceAttack", BOTH},
		{18, "VoiceAttackCharge", NAMED}, {19, "VoiceAttackStructure", NAMED}, {20, "VoiceAttackGarrisonedStructure", NAMED},
		{21, "VoiceAttackMachine", NAMED}, {22, "VoiceAttackAir", BOTH}, {23, "VoiceAttackAfterMoving", NAMED},
		{24, "VoiceDesperateAttack", NAMED}, {25, "VoiceBombard", NAMED}, {26, "VoiceFear", BOTH},
		{27, "VoiceCreatedUpgrade", NAMED},
		{28, "VoiceTaskComplete", BOTH}, {29, "VoiceDefect", BOTH}, {30, "VoiceDefectingTowards", NAMED},
		{31, "VoiceGuard", BOTH}, {32, "VoiceAlert", NAMED}, {33, "VoiceSalvage", NAMED}, {34, "VoiceSupply", NAMED},
		{35, "VoiceDock", NAMED}, {36, "VoiceUnload", NAMED}, {37, "VoiceRepair", NAMED}, {38, "VoiceCombatDrop", NAMED},
		{39, "VoiceEnter", BOTH}, {40, "VoiceEnterHostile", NAMED}, {41, "VoiceGetHealed", NAMED},
		{42, "VoiceGarrison", BOTH}, {43, "VoiceBuildResponse", NAMED}, {44, "VoicePrimaryWeaponMode", NAMED},
		{45, "VoiceSecondaryWeaponMode", NAMED}, {46, "VoiceTertiaryWeaponMode", NAMED},
		{47, "VoiceCaptureBuildingComplete", NAMED}, {48, "VoiceRapidFire", NAMED}, {49, "VoiceStartCharging", NAMED},
		{50, "VoiceNoBuild", NAMED}, {51, "VoiceLowFuel", NAMED}, {-1, nullptr, 0}};
	static const Field soundTypes[] = {
		{0, "SoundMoveStart", BOTH}, {1, "SoundMoveStartDamaged", BOTH}, {2, "SoundMoveLoop", BOTH},
		{3, "SoundMoveLoopDamaged", BOTH}, {4, "SoundAmbient", BOTH}, {5, "SoundAmbientDamaged", BOTH},
		{6, "SoundAmbientReallyDamaged", BOTH}, {7, "SoundAmbientRubble", BOTH}, {8, "SoundAmbientBattle", NAMED},
		{9, "SoundStealthOn", BOTH}, {10, "SoundStealthOff", BOTH}, {11, "SoundCreated", BOTH},
		{12, "SoundReenabled", NAMED}, {13, "SoundDisabled", NAMED}, {14, "SoundDisabledOnCreation", NAMED},
		{15, "SoundOnDamaged", BOTH}, {16, "SoundOnReallyDamaged", BOTH}, {17, "SoundEnter", BOTH},
		{18, "SoundExit", BOTH}, {19, "SoundPromotedVeteran", BOTH}, {20, "SoundPromotedElite", BOTH},
		{21, "SoundPromotedHero", BOTH}, {22, "SoundFallingFromPlane", BOTH}, {23, "SoundImpact", NAMED},
		{24, "SoundImpactCyclonic", NAMED}, {25, "SoundCrushing", NAMED}, {26, "Deploy", NAMED}, {27, "Undeploy", NAMED},
		{28, "UnderConstruction", NAMED}, {29, "SoundUnderRepairFromRubble", NAMED},
		{30, "SoundUnderRepairFromDamage", NAMED}, {31, "Afterburner", NAMED}, {32, "DisguiseStarted", NAMED},
		{33, "DisguiseRevealedSuccess", NAMED}, {34, "DisguiseRevealedFailure", NAMED}, {35, "TurretMoveLoop", NAMED},
		{36, "SoundPrepositioned", NAMED}, {-2, "SoundRotateStart", NAMED}, {-3, "SoundRotateStartDamaged", NAMED}, {-1, nullptr, 0}};
	const struct
	{
		const char *array;
		const Field *fields;
	} arrays[] = {{"AudioArrayVoice", voices}, {"AudioArraySound", soundTypes}};
	std::set<std::string> written;
	for (const auto &arr : arrays)
	{
		const TokenObject a = t.object(arr.array);
		if (!a.valid())
			continue;
		for (const TokenObject &e : a.list("AudioEntry"))
		{
			const Asset *ev = e.getRef("Sound");
			int type = e.getInt("AudioType", -1);
			// (the sound slots above are in Red Alert 3's numbering of ThingTemplateSoundType; Uprising inserts
			// soundRotateStart and soundRotateStartDamaged at 4)
			if (arr.fields == soundTypes)
			{
				const char *sn = enumName(ThingTemplateSoundNames, type);
				if (sn && strcmp(sn, "soundRotateStart") == 0)
					type = -2;
				else if (sn && strcmp(sn, "soundRotateStartDamaged") == 0)
					type = -3;
				else
					type = ra3Value(ThingTemplateSoundNames, Enums::RedAlert3::ThingTemplateSoundNames, type);
			}
			const Field *field = nullptr;
			for (const Field *f = arr.fields; f->name; ++f)
				if (f->type == type)
					field = f;
			if (!ev || !field || !written.insert(field->name).second)
			{
				if (ev && !field)
					res.skipped.push_back(std::string(arr.array) + ": type " + std::to_string(type) + " (" + ev->instanceName() + ")");
				continue;
			}
			if ((field->where & FIELD) && fields)
				*fields += std::string("  ") + field->name + " = " + ev->instanceName() + "\n";
			if (field->where & NAMED)
				named.push_back(std::make_pair(std::string(field->name), std::string(ev->instanceName())));
		}
		if (arr.fields != voices)
			continue;
		// ThingTemplateObjectSpecificVoiceType: voiceAttackUnit 0, voiceEnterStateAttackUnit, voiceEnterUnit 2,
		// voiceEnterStateEnterUnit, voiceCreatedFrom 4, voiceFullyCreatedFrom
		for (const TokenObject &e : a.list("ObjectSpecificEntry"))
		{
			const Asset *ev = e.getRef("Sound");
			const Asset *target = ref(e, "TargetObject", "GameObject");
			const int type = e.getInt("AudioType", -1);
			const char *kind = type == 0 ? "VoiceAttackUnit_" :
			                   type == 1 ? "VoiceEnterStateAttackUnit_" :
			                   type == 2 ? "VoiceEnterUnit_" :
			                   type == 3 ? "VoiceEnterStateEnterUnit_" :
			                   type == 4 ? "VoiceCreatedFrom_" :
			                   type == 5 ? "VoiceFullyCreatedFrom_" : nullptr;
			if (!ev || !target || !kind)
				continue;
			// (the engine looks the voice up by the target's template name)
			const std::string name = kind + objectName(target->instanceName());
			if (written.insert(name).second)
				named.push_back(std::make_pair(name, std::string(ev->instanceName())));
		}
		for (const TokenObject &e : a.list("NamedEntry"))
		{
			const Asset *ev = e.getRef("Sound");
			const uint32_t h = e.getU32("Name");
			const std::string name = "Named" + hex(h).substr(1);
			if (ev && h && written.insert(name).second)
				named.push_back(std::make_pair(name, std::string(ev->instanceName())));
		}
	}
}

std::string Importer::sounds(const TokenObject &t)
{
	std::string out;
	std::vector<std::pair<std::string, std::string>> named;
	audioArrays(t, &out, named);
	if (!named.empty())
	{
		out += "  UnitSpecificSounds\n";
		for (const auto &n : named)
			out += "    " + n.first + " = " + n.second + "\n";
		out += "  End\n";
	}
	return out;
}

// (R5.12) model conditions by name, those the engine has (ok: false when a required one is not: then it never matches)
std::string Importer::conditionNames(const TokenObject &m, const char *field, bool *ok)
{
	std::string out;
	const std::vector<uint32_t> mc = m.getFlags(field, ModelConditionWords);
	for (const EnumName *e = ModelConditionNames; e->name; ++e)
		if (flagSet(mc, e->value))
		{
			if (opt.knowsModelCondition && !opt.knowsModelCondition(e->name))
			{
				if (ok)
					*ok = false;
				continue;
			}
			out += std::string(" ") + e->name;
		}
	return out;
}

// (R5.12) the sounds of a unit's ClientBehaviors: ModelConditionAudioLoopClientBehavior (a sound while the model is in
// some conditions: RA3AudioLoopClientUpdate), ModelConditionSoundSelectorClientBehavior (other voices and sounds while
// it is: RA3SoundSelectorClientUpdate). The first entry, the first override that matches is the one; a required
// condition the engine does not have is never there (the entry is left out), an excluded one never either (dropped)
#if defined(_MSC_VER)
__declspec(noinline)
#endif
std::string Importer::soundClientBehaviors(const TokenObject &t)
{
	std::string s;
	int loops = 0, selectors = 0;
	// its move loop (soundMoveLoop, soundMoveLoopDamaged) while it moves: a loop of its own (the engine's move state
	// plays only the start sound in Red Alert 3 mode)
	{
		std::vector<std::pair<std::string, std::string>> named;
		audioArrays(t, nullptr, named);
		std::string loop, damaged;
		for (const auto &n : named)
		{
			if (n.first == "SoundMoveLoop")
				loop = n.second;
			else if (n.first == "SoundMoveLoopDamaged")
				damaged = n.second;
		}
		std::string e;
		if (!damaged.empty())
			for (const char *how : {"DAMAGED", "REALLYDAMAGED"})
				e += "    Sound = " + damaged + "\n    RequiredFlags = MOVING " + how + "\n    ExcludedFlags = DYING\n";
		if (!loop.empty())
			e += "    Sound = " + loop + "\n    RequiredFlags = MOVING\n    ExcludedFlags = DYING\n";
		if (!e.empty())
			s += "  ClientUpdate = RA3AudioLoopClientUpdate ModuleTag_RA3MoveLoop\n" + e + "  End\n";
	}
	for (const TokenObject &m : t.list("ClientBehaviors"))
	{
		if (m.isType("ModelConditionAudioLoopClientBehavior"))
		{
			std::string e;
			for (const TokenObject &c : m.list("ModelConditionSound"))
			{
				bool ok = true;
				const std::string req = conditionNames(c, "RequiredFlags", &ok), exc = conditionNames(c, "ExcludedFlags", nullptr);
				if (!ok)
					continue;
				const Asset *ev = c.getRef("Sound");
				e += std::string("    Sound = ") + (ev ? ev->instanceName() : "NoSound") + "\n";
				if (!req.empty())
					e += "    RequiredFlags =" + req + "\n";
				if (!exc.empty())
					e += "    ExcludedFlags =" + exc + "\n";
			}
			if (!e.empty())
				s += "  ClientUpdate = RA3AudioLoopClientUpdate ModuleTag_RA3AudioLoop" + std::to_string(++loops) + "\n" + e + "  End\n";
		}
		else if (m.isType("ModelConditionSoundSelectorClientBehavior"))
		{
			std::string e;
			for (const TokenObject &o : m.list("Override"))
			{
				bool ok = true;
				const std::string req = conditionNames(o, "RequiredFlags", &ok), exc = conditionNames(o, "ExcludedFlags", nullptr);
				std::vector<std::pair<std::string, std::string>> named;
				audioArrays(o, nullptr, named);
				const bool hasVp = o.has("VoicePriorityOverride");
				if (!ok || (named.empty() && !hasVp))
					continue;
				const std::string vp = hasVp ? " Priority: " + std::to_string(o.getInt("VoicePriorityOverride")) : std::string();
				e += "    Override =" + (req.empty() ? std::string() : " Required:" + req) +
				     (exc.empty() ? std::string() : " Excluded:" + exc) + vp + "\n";
				for (const auto &n : named)
					e += "    Sound = " + n.first + " " + n.second + "\n";
			}
			if (!e.empty())
				s += "  ClientUpdate = RA3SoundSelectorClientUpdate ModuleTag_RA3SoundSelector" + std::to_string(++selectors) + "\n" + e +
				     "  End\n";
		}
		else if (m.isType("UpgradeSoundSelectorClientBehavior"))
		{
			std::string e;
			for (const TokenObject &o : m.list("Override"))
			{
				bool ok = true;
				const std::string req = conditionNames(o, "RequiredModelConditions", &ok);
				const std::string exc = conditionNames(o, "ConflictingModelConditions", nullptr);
				std::string reqUp, excUp;
				for (uint32_t upId : o.ids("RequiredUpgrade"))
					if (upId)
						reqUp += " " + upgrade(upId);
				for (uint32_t upId : o.ids("ConflictingUpgrade"))
					if (upId)
						excUp += " " + upgrade(upId);
				std::vector<std::pair<std::string, std::string>> named;
				audioArrays(o, nullptr, named);
				const bool hasVp = o.has("VoicePriorityOverride");
				if (!ok || (named.empty() && !hasVp))
					continue;
				const std::string vp = hasVp ? " Priority: " + std::to_string(o.getInt("VoicePriorityOverride")) : std::string();
				e += "    Override =" + (req.empty() ? std::string() : " Required:" + req) +
				     (exc.empty() ? std::string() : " Excluded:" + exc) +
				     (reqUp.empty() ? std::string() : " ReqUpgrade:" + reqUp) +
				     (excUp.empty() ? std::string() : " ExcUpgrade:" + excUp) + vp + "\n";
				for (const auto &n : named)
					e += "    Sound = " + n.first + " " + n.second + "\n";
			}
			if (!e.empty())
				s += "  ClientUpdate = RA3SoundSelectorClientUpdate ModuleTag_RA3SoundSelector" + std::to_string(++selectors) + "\n" + e +
				     "  End\n";
		}
		else if (m.isType("RandomSoundSelectorClientBehavior"))
		{
			std::vector<std::pair<std::string, std::string>> named;
			audioArrays(m, nullptr, named);
			const bool hasVp = m.has("VoicePriorityOverride");
			if (!named.empty() || hasVp)
			{
				const float chance = m.getFloat("Chance", 0.5f);
				const bool reroll = m.getBool("RerollOnEveryFrame", false);
				const std::string vp = hasVp ? " Priority: " + std::to_string(m.getInt("VoicePriorityOverride")) : std::string();
				std::string e = "    Override = Chance: " + num(chance) + " Reroll: " + (reroll ? "1" : "0") + vp + "\n";
				for (const auto &n : named)
					e += "    Sound = " + n.first + " " + n.second + "\n";
				s += "  ClientUpdate = RA3SoundSelectorClientUpdate ModuleTag_RA3SoundSelector" + std::to_string(++selectors) + "\n" + e +
				     "  End\n";
			}
		}
		else if (m.isType("ModelConditionEvaEventSelectorClientBehavior"))
		{
			static const char *const EVA_TYPES[] = {"dieOwner", "dieAlly", "dieEnemy", "soldOwner", "damagedOwner",
				"damagedFromShroudedSourceOwner", "damagedByFireOwner", "secondDamageFarFromFirstOwner",
				"secondDamageFarFromFirstScanRange", "secondDamageFarFromFirstTimeoutMS", "damagedAlly", "ambushed", "repairingOwner",
				"enemyObjectSighted", "enemyObjectSightedAfterRespawn", "onFirstSightingEnemy", "onFirstSightingNonEnemy", "detectedEnemy",
				"detectedAlly", "detectedOwner", "availableForProduction", "productionStarted", "productionComplete", "placementFailed",
				"cannotBuildDueToFullBuildQueue", "buildOnHold", "buildCancelled", "promotedOwner", "manuallyPoweredOff",
				"manuallyPoweredOn"};
			std::string e;
			for (const TokenObject &o : m.list("Override"))
			{
				bool ok = true;
				const std::string req = conditionNames(o, "RequiredFlags", &ok), exc = conditionNames(o, "ExcludedFlags", nullptr);
				if (!ok)
					continue;
				std::string evLines;
				const TokenObject arr = o.object("EvaEventArray");
				if (arr.valid())
					for (const TokenObject &ee : arr.list("EvaEntry"))
					{
						const int type = ee.getInt("EvaType", -1);
						if (type < 0 || type >= (int)(sizeof(EVA_TYPES) / sizeof(EVA_TYPES[0])))
							continue;
						const Asset *ev = ref(ee, "EvaEvent", "EvaEvent");
						evLines += std::string("    Eva = ") + EVA_TYPES[type] + " " + (ev ? ev->instanceName() : "NoEva") + "\n";
					}
				if (evLines.empty())
					continue;
				e += "    Override =" + (req.empty() ? std::string() : " Required:" + req) +
				     (exc.empty() ? std::string() : " Excluded:" + exc) + "\n" + evLines;
			}
			if (!e.empty())
				s += "  ClientUpdate = RA3SoundSelectorClientUpdate ModuleTag_RA3SoundSelector" + std::to_string(++selectors) + "\n" + e +
				     "  End\n";
		}
	}
	return s;
}

// (R6.9 (2)) Red Alert 3's InfiltratorContains of an object (spies), as lines of the engine's RA3EngineerContain: who may
// get in (CanEnterFilter, an ObjectFilterAsset), how long after none may (BlockedDuration, the longest), the FX and the
// announcements (the first ones), and each one's Effect with its Duration (-1: for good; 0 with an ObjectRef that has a
// LifetimeUpdate: that object's lifetime, the EnergyDisabler's), UnitDuration, Amount, UnitFilter, StructureFilter
std::string Importer::infiltratorLines(const TokenObject &t)
{
	// InfiltratorEffectType: INVALID (-1), then these
	static const char *const EFFECTS[] = {"RADAR_FREEZE", "DISABLE", "STEAL_MONEY", "VISION", "ENERGY", "RESET", "VISION_UNITS",
	                                      "PARALYZE", "KILL"};
	std::string head, entries;
	float blocked = 0;
	auto filterAsset = [&](const TokenObject &m, const char *field) -> std::string
	{
		const uint32_t id = refId(m, field, "ObjectFilterAsset");
		const Asset *fa = id && opt.find ? opt.find("ObjectFilterAsset", id) : nullptr;
		return fa ? objectFilterAsset(*fa) : std::string();
	};
	for (const TokenObject &m : t.list("Behaviors"))
	{
		if (!m.isType("InfiltratorContain"))
			continue;
		const int effect = m.getInt("Effect", -1);
		if (effect < 0 || effect >= (int)(sizeof(EFFECTS) / sizeof(EFFECTS[0])))
		{
			res.skipped.push_back("Behaviors/InfiltratorContain (no effect)");
			continue;
		}
		if (head.empty())
		{
			const std::string who = filterAsset(m, "CanEnterFilter");
			head += "    InfiltratorFilter = " + (who.empty() ? std::string("NONE") : who) + "\n";
			if (const Asset *fx = ref(m, "FXForInfiltrate", "FXList"))
				head += "    InfiltrateFX = " + fxList(*fx) + "\n";
			const Asset *a = ref(m, "EvaEventForInfiltratingPlayer", "EvaEvent");
			const Asset *b = ref(m, "EvaEventForInfiltratedPlayer", "EvaEvent");
			if (a || b)
				head += std::string("    InfiltrateEva = ") + (a ? a->instanceName() : "-") + " " + (b ? b->instanceName() : "-") + "\n";
			// (R11.1 (2)) the building's status once infiltrated (ObjectStatusToSet: NO_REFUND)
			const std::string status = flagNames(m.getFlags("ObjectStatusToSet", ObjectStatusWords), ObjectStatusNames);
			if (!status.empty())
				head += "    InfiltrateStatus = " + status + "\n";
		}
		blocked = std::max(blocked, m.getFloat("BlockedDuration", 2));
		float duration = m.getFloat("Duration");
		if (duration == 0)
			if (const Asset *o = ref(m, "ObjectRef", "GameObject"))
				for (const TokenObject &b : TokenObject::root(*o).list("Behaviors"))
					if (b.isType("LifetimeUpdate"))
						duration = b.getFloat("MinLifetime");
		entries += std::string("    Infiltrate = ") + EFFECTS[effect] + "\n";
		entries += "    InfiltrateDuration = " + std::to_string(duration < 0 ? -1 : (int)roundf(duration * 1000)) + "\n";
		if (m.getFloat("UnitDuration") > 0)
			entries += "    InfiltrateUnitDuration = " + std::to_string((int)roundf(m.getFloat("UnitDuration") * 1000)) + "\n";
		if (m.getFloat("Amount") != 0)
			entries += "    InfiltrateAmount = " + num(m.getFloat("Amount")) + "\n";
		const std::string units = filterAsset(m, "UnitFilter"), structures = filterAsset(m, "StructureFilter");
		if (!units.empty())
			entries += "    InfiltrateUnits = " + units + "\n";
		if (!structures.empty())
			entries += "    InfiltrateStructures = " + structures + "\n";
	}
	if (entries.empty())
		return std::string();
	return head + "    InfiltrateBlocked = " + num(roundf(blocked * 1000)) + "\n" + entries;
}

// (R6.8 (2)) what the announcer says about it, its ClientUpdates: EvaAnnounceSpecialPowerReadyClientUpdate (one of its
// powers ready: "Iron Curtain ready") and EvaAnnounceClientCreate (it is there: "Warning: Iron Curtain detected"), as
// the engine's RA3EvaAnnounceClientUpdate; the announcements by their EvaEvent names (RA3Game::importAudio defines them)
std::string Importer::evaClientUpdates(const TokenObject &t)
{
	std::string s;
	int n = 0;
	for (const TokenObject &m : t.list("ClientUpdates"))
	{
		const bool ready = m.isType("EvaAnnounceSpecialPowerReadyClientUpdate");
		if (!ready && !m.isType("EvaAnnounceClientCreate"))
			continue;
		std::string e;
		bool says = false;
		for (const char *who : {"Owner", "Ally", "Enemy"})
		{
			const std::string ev = evaName(m, (std::string("AnnouncementEvent") + who).c_str());
			if (!ev.empty())
			{
				e += std::string("    ") + who + " = " + ev + "\n";
				says = true;
			}
		}
		if (ready)
		{
			const uint32_t spId = refId(m, "SpecialPowerTemplate", "SpecialPowerTemplate");
			if (!spId)
				continue;
			e += "    SpecialPowerTemplate = " + specialPower(spId) + "\n";
			if (m.getBool("JustMonitorPercentReady"))
				e += "    JustMonitorPercentReady = Yes\n";
			if (m.getBool("CheckPlayerPowerVisibility"))
				e += "    CheckPlayerPowerVisibility = Yes\n";
		}
		else
		{
			if (m.getInt("DelayBeforeAnnouncementLogicFrames", 0) > 0)
				e += "    Delay = " + std::to_string(m.getInt("DelayBeforeAnnouncementLogicFrames")) + "\n";
			if (m.getBool("OnlyIfVisible"))
				e += "    OnlyIfVisible = Yes\n";
			if (m.getBool("CountAsFirstSightedAnnouncement"))
				e += "    CountAsFirstSighted = Yes\n";
		}
		if (says)
			s += "  ClientUpdate = RA3EvaAnnounceClientUpdate ModuleTag_RA3Eva" + std::to_string(++n) + "\n" + e + "  End\n";
	}
	return s;
}

// (R5.12) the voice a unit says when it is told to use an ability: the NamedEntry of its AudioArrayVoice that the
// ability's SpecialPowerTemplate names (NameOfVoiceNameToUseAsInitiateIntendToDoVoice, an optional StringHash); ""
// when none
std::string Importer::abilityVoice(const TokenObject &t, uint32_t spId)
{
	const Asset *sp = spId && opt.find ? opt.find("SpecialPowerTemplate", spId) : nullptr;
	if (!sp || !sp->data)
		return std::string();
	const uint32_t want = TokenObject::root(*sp).getU32("NameOfVoiceNameToUseAsInitiateIntendToDoVoice");
	const TokenObject a = t.object("AudioArrayVoice");
	if (!want || !a.valid())
		return std::string();
	for (const TokenObject &e : a.list("NamedEntry"))
		if (e.getU32("Name") == want)
			if (const Asset *ev = e.getRef("Sound"))
				return ev->instanceName();
	return std::string();
}

bool Importer::run(const Asset &go)
{
	// (made by an OCL of an object imported before: defined there)
	if (done.count(std::string("O:") + go.instanceName()))
	{
		res.objectIni.clear();
		return true;
	}
	if (opt.directBinaryTemplates)
	{
		std::unique_ptr<BinaryObjectItem> bin(new BinaryObjectItem());
		object(go, bin.get());
		res.binaryObjects.push_back(std::move(*bin));
		res.objectIni.clear();
		return true;
	}
	res.objectIni = object(go);
	return true;
}

/// what an object made by an ObjectCreationList is (a Prism node, the Athena's beam): imported as any other object,
/// its block in createdIni
std::string Importer::createdObject(const Asset &go)
{
	// (the engine's name: Common/SageGame.h objectName; done has the game's)
	const std::string name = objectName(go.instanceName());
	if (done.count(std::string("O:") + go.instanceName()))
		return name;
	// OpenCNC (rules 4, E82 11-29, MT-9) an ore dump's pile: named only (laterObjects)
	if (laterObjects)
	{
		laterObjects->push_back(name);
		return name;
	}
	if (opt.directBinaryTemplates)
	{
		std::unique_ptr<BinaryObjectItem> bin(new BinaryObjectItem());
		object(go, bin.get());
		res.binaryCreatedObjects.push_back(std::move(*bin));
		return name;
	}
	res.createdIni += object(go);
	return name;
}

/// (R5.8) a Red Alert 3 container (OpenContain and the ones built on it: TransportContain, GarrisonContain) as the engine's
/// engineModule. The fields they share: how many fit (ContainMax: a transport's slots, each passenger taking its
/// TransportSlotCount), who may get in (PassengerFilter, the relationships, AllowOwnPlayerInsideOverride), whether the
/// passengers fire from inside (CAN_ATTACK in ObjectStatusOfContained), what becomes of them when it dies
/// (KillPassengersOnDeath: the engine's DamagePercentToUnits 100%), its sounds; a transport's exit and healing
std::string Importer::container(const TokenObject &m, const std::string &id, const char *engineModule, bool slots,
                                const std::string &passengerUpgrades)
{
	std::string s = std::string("  Behavior = ") + engineModule + " ModuleTag_RA3Contain\n";
	const int max = (int)m.getNumber("ContainMax");
	s += std::string(slots ? "    Slots = " : "    ContainMax = ") + std::to_string(max) + "\n";
	const TokenObject pf = m.object("PassengerFilter");
	if (pf.valid())
		s += "    PassengerFilter = " + objectFilter(pf) + "\n";
	s += std::string("    AllowAlliesInside = ") + (m.getBool("AllowAlliesInside", true) ? "Yes" : "No") + "\n";
	s += std::string("    AllowEnemiesInside = ") + (m.getBool("AllowEnemiesInside", true) ? "Yes" : "No") + "\n";
	s += std::string("    AllowNeutralInside = ") + (m.getBool("AllowNeutralInside", true) ? "Yes" : "No") + "\n";
	if (m.getBool("AllowOwnPlayerInsideOverride", false))
		s += "    AllowOwnPlayerInsideOverride = Yes\n";
	// OpenCNC (rules 4, result-A package 3 C; R41B-4: the parser 489950, +0x8D / +0x24, E1) a disable of the container passed on
	// to each rider (PassDisabilityToRiders: the Soviet bunker, the Multigunner turret, the civilian garrisons), not of the types
	// IgnoreDisabledBitsForRiders names (default UNDERPOWERED EMP), as the engine's: USER_PARALYZED as PARALYZED, INFILTRATED as
	// HACKED, TEMPORARILY_BUSY none (not a type of ours: never passed, STAND-IN). EngineerContain / InfiltratorContain never
	// (7A8B80): not made here
	if ((currentGame() == Game::RedAlert3 || currentGame() == Game::Uprising) && m.getBool("PassDisabilityToRiders", false))
	{
		std::string ignore;
		if (m.has("IgnoreDisabledBitsForRiders"))
		{
			const std::vector<uint32_t> bits = m.getFlags("IgnoreDisabledBitsForRiders", DisabledTypeWords);
			for (int b = 0; b < (int)DisabledTypeWords * 32; ++b)
				if (flagSet(bits, b))
					if (const char *dis = enumName(DisabledTypeNames, b))
					{
						const std::string e = strcmp(dis, "USER_PARALYZED") == 0 ? "PARALYZED" : strcmp(dis, "INFILTRATED") == 0 ? "HACKED" : dis;
						if (e != "TEMPORARILY_BUSY")
							ignore += e == "DEFAULT" ? std::string(" DEFAULT") : " DISABLED_" + e;
					}
		}
		else
			ignore = " DISABLED_UNDERPOWERED DISABLED_EMP";
		s += "    RA3PassDisabilityToRiders = Yes\n";
		s += "    RA3IgnoreDisabledBitsForRiders =" + (ignore.empty() ? std::string(" NONE") : ignore) + "\n";
	}
	// the passengers fire from inside when the status they get has CAN_ATTACK
	const std::vector<uint32_t> st = m.getFlags("ObjectStatusOfContained", ObjectStatusWords);
	const int canAttack = enumValue(ObjectStatusNames, "CAN_ATTACK");
	if (flagSet(st, canAttack))
		s += "    PassengersAllowedToFire = Yes\n";
	// (R11.1 (2)) its statuses while anyone is inside (ObjectStatusWhileContaining, CONTAINER_OCCUPIED unless the data
	// says otherwise: the Twinblade's CANNOT_LAND_AT_AIRFIELD too)
	const std::string whileContaining = flagNames(m.getFlags("ObjectStatusWhileContaining", ObjectStatusWords), ObjectStatusNames);
	if (!whileContaining.empty() && whileContaining != "CONTAINER_OCCUPIED")
		s += "    RA3StatusWhileContaining = " + whileContaining + "\n";
	if (m.getBool("PassengersInTurret", false))
		s += "    PassengersInTurret = Yes\n";
	// where they sit to fire: PassengerData's BonePrefix (BONEGARRISON: <prefix>01, 02...) for those its Filter takes
	// (ANY / ALL; NONE: nobody, the transports that hide them). (multi-game 1.3.9) Command & Conquer 3, Kane's Wrath: NONE
	// with what it includes takes those (their garrisons' NONE +INFANTRY)
	{
		std::vector<TokenObject> pds = m.list("PassengerData");
		if (pds.empty() && m.object("PassengerData").valid())
			pds.push_back(m.object("PassengerData"));
		for (const TokenObject &pd : pds)
		{
			const std::string prefix = nameOrHash(pd, "BonePrefix");
			const TokenObject f = pd.object("Filter");
			const int rule = f.valid() && f.has("Rule") ? f.getInt("Rule", 3) : 3;
			const bool includes = rule == 3 && f.valid() && structuredGame(currentGame()) &&
			                      objectFilter(f).find('+') != std::string::npos;
			if (!prefix.empty() && prefix != "NONE" && prefix[0] != '#' && (rule == 1 || rule == 2 || includes))
			{
				s += "    FirePointBone = " + prefix + "\n";
				break;
			}
		}
	}
	// (not the engine's burnt death)
	s += "    BurnedDeathToUnits = No\n";
	if (m.getBool("KillPassengersOnDeath", false))
		s += "    DamagePercentToUnits = 100%\n";
	else if (m.getFloat("DamagePercentToUnits") > 0)
		s += "    DamagePercentToUnits = " + num(m.getFloat("DamagePercentToUnits") * 100) + "%\n";
	if (const Asset *a = m.getRef("EnterSound"))
		s += std::string("    EnterSound = ") + a->instanceName() + "\n";
	if (const Asset *a = m.getRef("ExitSound"))
		s += std::string("    ExitSound = ") + a->instanceName() + "\n";
	if (slots)
	{
		s += std::string("    ScatterNearbyOnExit = ") + (m.getBool("ScatterNearbyOnExit", true) ? "Yes" : "No") + "\n";
		if (m.getBool("OrientLikeContainerOnExit", false))
			s += "    OrientLikeContainerOnExit = Yes\n";
		if (m.getBool("DestroyRidersWhoAreNotFreeToExit", false))
			s += "    DestroyRidersWhoAreNotFreeToExit = Yes\n";
		if (m.getFloat("HealthRegenPercentPerSec") > 0)
			s += "    HealthRegen%PerSec = " + num(m.getFloat("HealthRegenPercentPerSec")) + "\n";
		if (m.getU32("ExitDelay"))
			s += "    ExitDelay = " + std::to_string(m.getU32("ExitDelay")) + "\n";
		if (m.object("InitialPayload").valid() || !m.list("InitialPayload").empty())
			res.skipped.push_back("Behaviors/" + std::string(engineModule) + " (InitialPayload)");
		// (R5.8 (3): the weapon by who is inside, TypeOneForWeaponState...)
	}
	else
	{
		// a garrison: one that moves keeps them with it; the Multigunner turret's do not fire (NO_ATTACK: it fires for
		// them)
		if (m.getBool("MobileGarrison", false))
			s += "    MobileGarrison = Yes\n";
		if (m.getBool("ImmuneToClearBuildingAttacks", false))
			s += "    ImmuneToClearBuildingAttacks = Yes\n";
		if (flagSet(st, enumValue(ObjectStatusNames, "NO_ATTACK")))
			s += "    PassengersHoldFire = Yes\n";
	}
	// the upgrades a passenger gives (the object's SecondaryObjectListenerModule)
	s += passengerUpgrades;
	s += "  End\n";
	(void)id;
	return s;
}

/// OpenCNC (rules 4, E153 12-05, package 9 Kirov: BHR-4 / BHR-5 / R45C-6; 7CB660 -> 70B170 E1 + E2; claude_docs/pkg9_1205.md) a
/// ToggleState's Module list: the modules it wakes the next frame on entering (asleep for good on leaving). Read of them: a
/// SwitchLocomotorUpdate (" SWITCHLOCO:<its set>:<MinimumHealth as the data holds it>:<trunc(15 x UpdatePeriod)>", 7AC2B0 / 7BC7D0:
/// the Kirov's afterburners) and a LoseHealthUpdate (" WAKE:LOSEHEALTH", 6F36D0). Used under rules 4 only (GGC_RA3_SWITCHLOCO_OLD /
/// GGC_RA3_LOSEHEALTH_TICK_OLD). Appended to out. Not inlined, as the two below: their temporaries stay out of Importer::object's
/// frame (~155 KB a level, recursive; the yard's chain 6 deep: xmake z_generals /STACK, E153 12-05)
#if defined(_MSC_VER)
__declspec(noinline)
#endif
void ra3ToggleModuleTokens(std::string &out, const TokenObject &t, const TokenObject &ts)
{
	for (const TokenObject &mod : ts.list("Module"))
		for (const TokenObject &b : t.list("Behaviors"))
		{
			if (b.getU32("id") == 0 || b.getU32("id") != mod.getU32("ModuleId"))
				continue;
			if (b.isType("SwitchLocomotorUpdate"))
			{
				std::string set;
				const int ls = b.getInt("LocomotorSet", -1);
				for (const EnumName *e = LocomotorSetTypeNames; e->name; ++e)
					if (e->value == ls && ls >= 0)
						set = e->name;
				if (!set.empty())
					out += " SWITCHLOCO:" + set + ":" + rawNum(b.getFloat("MinimumHealth")) + ":" +
						   std::to_string((long long)(b.getFloat("UpdatePeriod", 1.0f) * 15.0f));
			}
			else if (b.isType("LoseHealthUpdate"))
				out += " WAKE:LOSEHEALTH";
		}
}

/// OpenCNC (rules 4, E179 12-06, the seconds-to-frames package: BHR-3; 760850 / 702770 / 6E0AC0 with 4D45D0's truncation, E1;
/// claude_docs/pkg_s2f_1206.md) an AutoHealBehavior's rules-4 times: HealingDelayR4 / StartHealingDelayR4, the original's frames
/// (trunc(15 x s) in single precision: 0.5 s 7, 0.25 s 3; ra3TruncatedMs), beside the old keys (rules 3). Red Alert 3, Uprising.
/// Not inlined (Importer::object's frame)
#if defined(_MSC_VER)
__declspec(noinline)
#endif
void ra3AutoHealR4Lines(std::string &behaviors, const TokenObject &m)
{
	if (currentGame() != Game::RedAlert3 && currentGame() != Game::Uprising)
		return;
	behaviors += "    HealingDelayR4 = " + ra3TruncatedMs(m.getFloat("HealingDelay", 1)) + "\n";
	behaviors += "    StartHealingDelayR4 = " + ra3TruncatedMs(m.getFloat("StartHealingDelay")) + "\n";
}

/// OpenCNC (rules 4, E188 / E194 12-07, the playtest package: R48C-7, cst48 (c); 4BAA5D memset 0 + 42BD60's preamble, E2) a LifetimeUpdate
/// without a DeathType (or with NONE) dies NONE in the original (Red Alert 3's DeathType 0 = NONE; ours NORMAL):
/// RA3LifetimeDeathNone = Yes, read under rules 4 (LifetimeUpdate::update, GGC_RA3_LIFETIME_NONE_OLD). Red Alert 3, Uprising.
/// Not inlined (Importer::object's frame)
#if defined(_MSC_VER)
__declspec(noinline)
#endif
void ra3LifetimeNoneLine(std::string &out, int deathType)
{
	if (currentGame() != Game::RedAlert3 && currentGame() != Game::Uprising)
		return;
	if (deathType <= 0)	// not written (-1) or NONE (0)
		out += "    RA3LifetimeDeathNone = Yes\n";
}

/// OpenCNC (rules 4, E220 12-08, the 10' leftovers 10'-e DISGUISE_INSTANT: R48C-9, cst48 (e); DisguiseTransitionTime's hash nowhere in .text,
/// E2; SpecialDisguiseUpdate overrides the special power base's +0x5C 76B540 (the opacity while it unpacks: drawn only) and +0x6C 7CA0D0 (the
/// trigger frame: the target's template, colour and tint taken, OnDisguiseAs sent), E1 sm27) a Red Alert 3 disguise has no transition:
/// RA3DisguiseInstant = Yes on its StealthUpdate, read under rules 4 (StealthUpdate::ra3DisguiseInstantOn, GGC_RA3_DISGUISE_INSTANT_OLD); the
/// transition times stay written (the HEAD's way, =1, rules 3). Red Alert 3, Uprising. Not inlined (Importer::object's frame)
#if defined(_MSC_VER)
__declspec(noinline)
#endif
void ra3DisguiseInstantLine(std::string &out)
{
	if (currentGame() != Game::RedAlert3 && currentGame() != Game::Uprising)
		return;
	out += "    RA3DisguiseInstant = Yes\n";
}

/// OpenCNC (rules 4, E233 12-12, the third cycle's L7 FIELD_FIRESTATUS: R49-01 / R49A-5, E2: the Mirage tank's InvisibilityTemplate
/// AlliedAntiVehicleVehicleTech3InvisibilityBroadcastTemplate (InvisibilityTemplates.xml) writes ForbiddenStatus IS_FIRING_WEAPON and no
/// ForbiddenConditions: the XSD's default, the 15 weapon model conditions (PREATTACK / FIRING / FIRING_OR_PREATTACK / RELOADING / USING_WEAPON
/// of A..C); t50a segment r, R50TB-2, E3: a Guardian in the field seen from the frame after its shot to the frame after its reload) the field's
/// StealthUpdate: RA3FieldFireStatus = Yes, read under rules 4 (StealthUpdate::ra3FieldFireStatusOn, GGC_RA3_FIELD_FIRESTATUS_OLD); its
/// StealthForbiddenConditions stay written (the HEAD's way, =1, rules 3). Red Alert 3, Uprising. Not inlined (Importer::object's frame)
#if defined(_MSC_VER)
__declspec(noinline)
#endif
void ra3FieldFireStatusLine(std::string &out)
{
	if (currentGame() != Game::RedAlert3 && currentGame() != Game::Uprising)
		return;
	out += "    RA3FieldFireStatus = Yes\n";
}

/// OpenCNC (rules 4, E204 12-08, the damage leftovers 8f-1: POWER_NUGGET; R46B-17, 76B600 E1) a SpecialPower module's IdleWhenStartingPower (the
/// Burst Drone's attach dummy, its SpecialPowerNugget's power): RA3IdleWhenStartingPower = Yes, read under rules 4
/// (SpecialPowerModule::triggerSpecialPower); written only when GGC_RA3_POWER_NUGGET_OLD is not 1. Red Alert 3, Uprising. Not inlined
/// (Importer::object's frame)
#if defined(_MSC_VER)
__declspec(noinline)
#endif
void ra3IdleWhenStartingLine(std::string &out, const TokenObject &m)
{
	if (currentGame() != Game::RedAlert3 && currentGame() != Game::Uprising)
		return;
	if (GGC_LOGIC_ENV("GGC_RA3_POWER_NUGGET_OLD") && GGC_LOGIC_ENV("GGC_RA3_POWER_NUGGET_OLD")[0] == '1')
		return;
	if (m.getBool("IdleWhenStartingPower", false))
		out += "    RA3IdleWhenStartingPower = Yes\n";
}

/// OpenCNC (rules 4, E234 12-12, the third cycle's P1 REFINE_STEP: R50-51 = R50C-2, 7F3AD0 E1 + E2: each frame of the unload the miner's
/// OreMinerBehavior DeliveryCapacity (data +8) / D units of its load; t50a, E3: 250 / 30 = 8 a frame, an empty mine's 60 as 7 x 8 + 4) a
/// Red Alert 3 or Uprising miner's SupplyTruckAIUpdate: RA3DeliveryCapacity = its DeliveryCapacity (the XSD's default 1000; the data's 250, a
/// campaign's 200), read under rules 4 only (RA3DockActionState, GGC_RA3_REFINE_STEP_OLD; none: 0, the load paid at once). Not inlined
/// (Importer::object's frame)
#if defined(_MSC_VER)
__declspec(noinline)
#endif
void ra3MinerCapacityLine(std::string &out, const TokenObject &miner)
{
	if (currentGame() != Game::RedAlert3 && currentGame() != Game::Uprising)
		return;
	out += "    RA3DeliveryCapacity = " + std::to_string(miner.getU32("DeliveryCapacity", 1000)) + "\n";
}

/// OpenCNC (rules 4, E228 12-11, the third cycle's L3 TOGGLE_RELOAD_UNMADE / TOGGLE_BIRTH_UNMADE: R49-25 (4), r49_result_C 2 (4); 78B830 puts
/// each entry of a slot's data (+0x14, 72 bytes each) into one of 6 tables by its Ordering, a weapon template once a table, and 79A980
/// goes slot by slot, table by table, E1 + E2) a Red Alert 3 or Uprising toggle's RA3ReloadEntry lines: every weapon of the object's
/// WeaponSetUpdate slots, whatever status or upgrade it needs, in that order (the engine's weapon names; each defined by the weapon set's
/// import). STAND-IN: the slots' order across their kinds (turrets, hardpoints, hierarchical turrets: the importer's own; the original's
/// +0x37C list E0; the data's toggle units have one slot). Read only under rules 4 (RA3ToggleAbilityUpdate). Appended to out. Not inlined
/// (Importer::object's frame)
#if defined(_MSC_VER)
__declspec(noinline)
#endif
static void ra3ReloadEntryLines(std::string &out, const TokenObject &t, const ImportOptions &opt)
{
	if (currentGame() != Game::RedAlert3 && currentGame() != Game::Uprising)
		return;
	for (const TokenObject &m : t.list("Behaviors"))
	{
		if (!m.isType("WeaponSetUpdate"))
			continue;
		for (const char *slotKind : {"WeaponSlotTurret", "WeaponSlotHardpoint", "WeaponSlotHierarchicalTurret"})
			for (const TokenObject &slot : m.list(slotKind))
				for (int ordering = 0; ordering < 6; ++ordering)
				{
					std::vector<std::string> table;
					for (const TokenObject &w : slot.list("Weapon"))
					{
						if (w.getInt("Ordering") != ordering)
							continue;
						const Asset *wt = w.getRef("Template");
						if (!wt && w.getU32("Template") && opt.find)
							wt = opt.find("WeaponTemplate", w.getU32("Template"));
						if (!wt)
							continue;
						const std::string name = opt.prefix + wt->instanceName();
						if (std::find(table.begin(), table.end(), name) == table.end())
							table.push_back(name);
					}
					for (const std::string &name : table)
						out += "    RA3ReloadEntry = " + name + "\n";
				}
	}
}

/// OpenCNC (rules 4, E188 / E194 12-07, the playtest package: R48B-8, tog48; 7BBFD0 7BC19C-7BC213, E2 + E1) a toggle's trigger modifier's
/// frames as the original's: trunc(trunc(AttributeModifierDuration s) x 15) (single precision; x the game speed 1.0), over the
/// modifier's own Duration (RA3ToggleAbilityUpdate, GGC_RA3_TRIGGER_MODDUR_OLD). 0 frames: not written (the pool's 0 = for good;
/// the original's 0 E0, no data has it). The whole seconds first look like an original bug (1.6 s gives 1 s): copied as it is.
/// Red Alert 3, Uprising. Not inlined (Importer::object's frame)
#if defined(_MSC_VER)
__declspec(noinline)
#endif
void ra3TriggerModFramesLine(std::string &out, const TokenObject &m, bool hasTrigger)
{
	if (!hasTrigger || (currentGame() != Game::RedAlert3 && currentGame() != Game::Uprising))
		return;
	const float s = m.getFloat("AttributeModifierDuration");
	const int frames = (int)((float)(int)s * 15.0f);
	if (frames >= 1)
		out += "    RA3TriggerModifierFrames = " + std::to_string(frames) + "\n";
}

/// OpenCNC (rules 4, E179 12-06, the seconds-to-frames package: BHR-7 / MCA-6; 70E590 / 6F3300, E1) a LifetimeUpdate's rules-4 times:
/// MinLifetimeR4 / MaxLifetimeR4, the original's frames (trunc(15 x s), single precision; ra3TruncatedMs: 0.5 s 7, 0.45 s 6, 0.1 s 1,
/// 3.6 s 54 as before), beside the old keys. Red Alert 3, Uprising. Not inlined (Importer::object's frame)
#if defined(_MSC_VER)
__declspec(noinline)
#endif
void ra3LifetimeR4Lines(std::string &out, float minSeconds, float maxSeconds)
{
	if (currentGame() != Game::RedAlert3 && currentGame() != Game::Uprising)
		return;
	out += "    MinLifetimeR4 = " + ra3TruncatedMs(minSeconds) + "\n";
	out += "    MaxLifetimeR4 = " + ra3TruncatedMs(maxSeconds) + "\n";
}

/// OpenCNC (rules 4, E179 12-06, the seconds-to-frames package: MCA-1 / R32-28; 7C4790 / 7C4E40, E1 + E2: r32_results_C 1) a SlowDeath's
/// rules-4 lines: SinkDelay / DestructionDelay / FadeDelay as the original's frames (trunc(15 x s), single precision: 8.5 s 127, 0.5 s
/// 7, 0.1 s 1; ra3TruncatedMs) and SinkRate as the data holds it (the asset's XML / 5: a frame's sink, RA3SinkRatePerFrame), beside the
/// old keys. Red Alert 3, Uprising. Not inlined (Importer::object's frame)
#if defined(_MSC_VER)
__declspec(noinline)
#endif
void ra3SlowDeathR4Lines(std::string &e, const TokenObject &m)
{
	if (currentGame() != Game::RedAlert3 && currentGame() != Game::Uprising)
		return;
	e += "    RA3SinkDelayR4 = " + ra3TruncatedMs(m.getFloat("SinkDelay")) + "\n";
	e += "    RA3DestructionDelayR4 = " + ra3TruncatedMs(m.getFloat("DestructionDelay")) + "\n";
	if (m.getBool("Fade"))
		e += "    RA3FadeDelayR4 = " + ra3TruncatedMs(m.getFloat("FadeDelay")) + "\n";
	e += "    RA3SinkRatePerFrame = " + rawNum(m.getFloat("SinkRate")) + "\n";
}

/// OpenCNC (rules 4, E179 12-06, the command give-back package: R45C-18; StoreCurrentStateUpdate 6F6615-6F6629, E2) the time belt's
/// SnapshotIntervalR4: SleepTime as the original's frames (trunc(15 x s), at least 1; 0.25 s = 3), beside SnapshotInterval (rules 3).
/// Red Alert 3, Uprising. Not inlined (Importer::object's frame)
#if defined(_MSC_VER)
__declspec(noinline)
#endif
void ra3TimeBeltR4Line(std::string &behaviors, float interval)
{
	if (currentGame() != Game::RedAlert3 && currentGame() != Game::Uprising)
		return;
	behaviors += "    SnapshotIntervalR4 = " + ra3TruncatedMs(interval, 1) + "\n";
}

/// OpenCNC (rules 4, E153 12-05, package 9 Kirov: NBM-13) a ShipSlowDeathBehavior's RA3ShipSlowDeath line (its DestructionDelay in
/// seconds as the data holds it), appended to e; nothing for another slow death. Not inlined (Importer::object's frame)
#if defined(_MSC_VER)
__declspec(noinline)
#endif
void ra3ShipSlowDeathLine(std::string &e, const TokenObject &m)
{
	if (m.isType("ShipSlowDeathBehavior"))
		e += "    RA3ShipSlowDeath = " + rawNum(m.getFloat("DestructionDelay")) + "\n";
}

/// OpenCNC (rules 4, E258 12-14, the fourth cycle's no. 8 WRECK_DETONATE: R51-65 = R51TE-11, E3; the data: SovietBomberAircraft_Dying /
/// _Special_Dying, E2) a ShipSlowDeathBehavior on a GameObject that also has a ProjectileUpdate of StateMachine BombProjectile with Movement
/// MoveToGround: its RA3WreckDetonate line (that ProjectileUpdate's MinDetonationHeight as the data holds it), appended to e; nothing
/// otherwise. Read only under rules 4 (SlowDeathBehavior, GGC_RA3_WRECK_DETONATE_OLD); written whatever the rules (template data). Not
/// inlined (Importer::object's frame)
#if defined(_MSC_VER)
__declspec(noinline)
#endif
void ra3WreckDetonateLine(std::string &e, const TokenObject &m, const TokenObject &t)
{
	if (!m.isType("ShipSlowDeathBehavior"))
		return;
	for (const TokenObject &p : t.list("Behaviors"))
		if (p.isType("ProjectileUpdate") && p.getInt("StateMachine", -1) == 0 && p.object("Movement").isType("ProjectileMoveToGround"))
		{
			e += "    RA3WreckDetonate = " + rawNum(p.getFloat("MinDetonationHeight")) + "\n";
			return;
		}
}

/// OpenCNC (rules 4, E258 12-14, the fourth cycle's no. 8 SELF_ADJUST: R51-84 = R51E-19, E2; under SHOCK_ARC: R51-61) a unit's own
/// BezierProjectile (RA3SelfProjectileUpdate): its FlightPathAdjustDistPerSecond as the data holds it (RA3FlightPathAdjustRaw; 0 with
/// DONT_TRACK_TARGET, as ours of before) and its ORIENT_TO_FLIGHT_PATH (RA3OrientToFlightPath), appended to behaviors. Read only under rules
/// 4; written whatever the rules (template data). Not inlined (Importer::object's frame)
#if defined(_MSC_VER)
__declspec(noinline)
#endif
void ra3SelfFlightLines(std::string &behaviors, const TokenObject &m, bool dontTrack, bool orient)
{
	behaviors += "    RA3FlightPathAdjustRaw = " + rawNum(dontTrack ? 0.0f : m.getFloat("FlightPathAdjustDistPerSecond")) + "\n";
	if (orient)
		behaviors += "    RA3OrientToFlightPath = Yes\n";
}

/// OpenCNC (rules 4, E153 12-05, package 9 Kirov: BHR-5) a LoseHealthUpdate's RA3HealthTrigger line (HealthTrigger as the data holds
/// it, the schema's 10 % without one), appended to behaviors. Not inlined (Importer::object's frame)
#if defined(_MSC_VER)
__declspec(noinline)
#endif
void ra3HealthTriggerLine(std::string &behaviors, const TokenObject &m)
{
	behaviors += "    RA3HealthTrigger = " + rawNum(m.getFloat("HealthTrigger", 0.1f)) + "\n";
}

/// OpenCNC (rules 4, E153 12-05, package 9B: ARP-8 / R42B-26) a projectile's FirstPercentIndent / SecondPercentIndent as the data holds them (RA3FirstPercentIndentRaw /
/// RA3SecondPercentIndentRaw), appended to behaviors. Not inlined, as the one below: Importer::object's frame (~155 KB a level,
/// recursive) not made bigger (E153 12-05, the stack commit)
#if defined(_MSC_VER)
__declspec(noinline)
#endif
void ra3IndentRawLines(std::string &behaviors, const TokenObject &m)
{
	behaviors += "    RA3FirstPercentIndentRaw = " + rawNum(m.getFloat("FirstPercentIndent")) + "\n";
	behaviors += "    RA3SecondPercentIndentRaw = " + rawNum(m.getFloat("SecondPercentIndent")) + "\n";
}

/// OpenCNC (rules 4, E153 12-05, package 9B: ARP-8 / R42B-26) HealingPercentPerSecond as the data holds it (RA3HealingPercentRaw), appended to behaviors. Not inlined
#if defined(_MSC_VER)
__declspec(noinline)
#endif
void ra3HealPctRawLine(std::string &behaviors, const TokenObject &m)
{
	behaviors += "    RA3HealingPercentRaw = " + rawNum(m.getFloat("HealingPercentPerSecond")) + "\n";
}

/// OpenCNC (rules 4, E154 12-05, the package 10 A2: DRW-9; 703200 / 6E1E20, E1; BuildingDestructionModuleData +52, E2; claude_docs/
/// pkg10_1205.md) a BuildingDestruction's RA3DebrisDraw line: the draw module its pieces' bones come from, the one its AssociatedModule
/// names (its place in the GameObject's Draws); nothing when not written, the first or not found (STAND-IN: the first). Read only by
/// GGC_RA3_DEBRIS_BONES_OLD's new way. Appended to pieces. Not inlined (Importer::object's frame, E153 12-05)
#if defined(_MSC_VER)
__declspec(noinline)
#endif
void ra3DebrisDrawLine(std::string &pieces, const TokenObject &t, const TokenObject &m)
{
	const uint32_t am = m.getU32("AssociatedModule");
	if (am == 0)
		return;
	const std::vector<TokenObject> draws = t.list("Draws");
	for (size_t di = 0; di < draws.size(); ++di)
		if (draws[di].getU32("id") == am)
		{
			if (di > 0)
				pieces += "    RA3DebrisDraw = " + std::to_string(di) + "\n";
			return;
		}
}

/// OpenCNC (rules 4, E215 12-08, the 12-07 order's 9-2b SPAWN_KILL: R48B-3 spw48 1-3; the parser 48F9F0, data +86 / +88, E2) a SpawnBehavior's
/// KillSpawnsOnDisabled / KillSpawnsOnCaptured (RA3KillOnDisabled / RA3KillOnCaptured, read only under rules 4: SpawnBehavior::ra3KillOn);
/// written only when GGC_RA3_SPAWN_KILL_OLD is not 1. Red Alert 3, Uprising. Not written: SetPurchasePrice (+90: the slave's +0x430, whose
/// readers are E0; ours has no such field), CanReclaimOrphans (no reader, E0), FadeInTime (the client's). Not inlined (Importer::object's frame)
#if defined(_MSC_VER)
__declspec(noinline)
#endif
void ra3SpawnKillLines(std::string &out, const TokenObject &m)
{
	if (currentGame() != Game::RedAlert3 && currentGame() != Game::Uprising)
		return;
	if (GGC_LOGIC_ENV("GGC_RA3_SPAWN_KILL_OLD") && GGC_LOGIC_ENV("GGC_RA3_SPAWN_KILL_OLD")[0] == '1')
		return;
	if (m.getBool("KillSpawnsOnDisabled", false))
		out += "    RA3KillOnDisabled = Yes\n";
	if (m.getBool("KillSpawnsOnCaptured", false))
		out += "    RA3KillOnCaptured = Yes\n";
	if (currentGame() == Game::Uprising && m.getBool("KillSpawnsWhenObjectInvalid", false))
	{
		const char *compatOld = GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD");
		const char *streamSlaveOld = GGC_LOGIC_ENV("GGC_RAU_STREAM_SLAVE_OLD");
		if (!(compatOld && compatOld[0] == '1') && !(streamSlaveOld && streamSlaveOld[0] == '1'))
			out += "    RA3KillWhenInvalid = Yes\n";
	}
	const TokenObject v = m.object("ObjectStatusValidation");
	if (v.valid())
	{
		const std::string required = flagNames(v.getFlags("RequiredStatus", ObjectStatusWords), ObjectStatusNames);
		const std::string forbidden = flagNames(v.getFlags("ForbiddenStatus", ObjectStatusWords), ObjectStatusNames);
		if (!required.empty())
			out += "    RA3RequiredStatus = " + required + "\n";
		if (!forbidden.empty())
			out += "    RA3ForbiddenStatus = " + forbidden + "\n";
	}
}

/// OpenCNC (rules 4, E215 12-08, 9-2b ASSIGN_SLAVES: R48B-1 asl48) whether an AssignSlavesTargetObjectSpecialPower is imported (as
/// RA3AssignSlavesPower: Importer::ra3AssignSlavesPower): Red Alert 3, Uprising, GGC_RA3_ASSIGN_SLAVES_OLD not 1 (=1: skipped, as the
/// HEAD). Not inlined (Importer::object's frame)
#if defined(_MSC_VER)
__declspec(noinline)
#endif
bool ra3AssignSlavesImport()
{
	return (currentGame() == Game::RedAlert3 || currentGame() == Game::Uprising) &&
		!(GGC_LOGIC_ENV("GGC_RA3_ASSIGN_SLAVES_OLD") && GGC_LOGIC_ENV("GGC_RA3_ASSIGN_SLAVES_OLD")[0] == '1');
}

/// OpenCNC (rules 4, E215 12-08, 9-2b ASSIGN_SLAVES: R48B-1 asl48 1 / 5; the module C3B298, E1) an AssignSlavesTargetObjectSpecialPower (the
/// factories' Repair Vehicle button) as RA3AssignSlavesPower (RA3AttachUpdate.h): its SpecialPowerTemplate, ready from the start
/// (AvailableAtStart, the XSD's true). Appended to behaviors. Not inlined (Importer::object's frame)
#if defined(_MSC_VER)
__declspec(noinline)
#endif
void Importer::ra3AssignSlavesPower(std::string &behaviors, const TokenObject &m)
{
	const uint32_t spId = refId(m, "SpecialPowerTemplate", "SpecialPowerTemplate");
	if (!spId)
	{
		res.skipped.push_back("Behaviors/AssignSlavesTargetObjectSpecialPower (no template)");
		return;
	}
	behaviors += "  Behavior = RA3AssignSlavesPower ModuleTag_RA3AssignSlaves\n";
	behaviors += "    SpecialPowerTemplate = " + specialPower(spId) + "\n";
	if (m.getBool("AvailableAtStart", true))
		behaviors += "    StartsReady = Yes\n";
	behaviors += "  End\n";
}

/// OpenCNC (rules 4, E216 12-08, the 12-07 order's 9-3 SLAUGHTER: R48B-11 / BHR-10; the parser 48AEC0: CashBackPercent +176,
/// CanAlwaysEnterObjectFilter, SlaughterFX +208, E2) the object's SlaughterHordeContain when it is imported (Red Alert 3, Uprising;
/// GGC_RA3_SLAUGHTER_OLD not 1): into *out. Not inlined (Importer::object's frame)
#if defined(_MSC_VER)
__declspec(noinline)
#endif
bool ra3Slaughter(const TokenObject &t, TokenObject *out)
{
	if (currentGame() != Game::RedAlert3 && currentGame() != Game::Uprising)
		return false;
	const char *v = GGC_LOGIC_ENV("GGC_RA3_SLAUGHTER_OLD");
	if (v != nullptr && v[0] == '1')
		return false;
	for (const TokenObject &m : t.list("Behaviors"))
		if (m.isType("SlaughterHordeContain"))
		{
			if (out != nullptr)
				*out = m;
			return true;
		}
	return false;
}

/// OpenCNC (rules 4, E216 12-08, 9-3 SLAUGHTER) the EngineerContain's module line: RA3SlaughterContain when the object's SlaughterHordeContain
/// is imported (the Soviet crane, the three salvage yards), else RA3EngineerContain as before. Not inlined (Importer::object's frame)
#if defined(_MSC_VER)
__declspec(noinline)
#endif
void ra3SlaughterHead(std::string &behaviors, const TokenObject &t, bool auxTag = false)
{
	const char *tag = auxTag ? "ModuleTag_RA3AuxContain\n" : "ModuleTag_RA3Contain\n";
	behaviors += (ra3Slaughter(t, nullptr) ? "  Behavior = RA3SlaughterContain " : "  Behavior = RA3EngineerContain ") + std::string(tag);
}

/// OpenCNC (rules 4, E216 12-08, 9-3 SLAUGHTER) the SlaughterHordeContain's keys for RA3SlaughterContain (RA3EngineerContain.h): its
/// CanAlwaysEnterObjectFilter (RA3SlaughterFilter; none: NONE), CashBackPercent (a fraction), SlaughterFX. Not written:
/// ResetInitialTeamOnCapture (no reader of ours). Nothing when it is not imported. Not inlined (Importer::object's frame)
#if defined(_MSC_VER)
__declspec(noinline)
#endif
void Importer::ra3SlaughterLines(std::string &behaviors, const TokenObject &t)
{
	TokenObject m;
	if (!ra3Slaughter(t, &m))
		return;
	const TokenObject f = m.object("CanAlwaysEnterObjectFilter");
	behaviors += "    RA3SlaughterFilter = " + (f.valid() ? objectFilter(f) : std::string("NONE")) + "\n";
	behaviors += "    RA3CashBackPercent = " + num(m.getFloat("CashBackPercent", 0)) + "\n";
	if (const Asset *fx = ref(m, "SlaughterFX", "FXList"))
		behaviors += "    RA3SlaughterFX = " + fxList(*fx) + "\n";
}

/// OpenCNC (rules 4, E224 12-11, the third cycle's L1 SQUEEZE_KILL: R49-08; r49_result_A-cont 7-3: 4716C0's offsets E1, the hashes E2) the
/// rest of a SqueezeFlingUpdate, read by RA3SqueezeFlingUpdate under rules 4 only (GGC_RA3_SQUEEZE_KILL_OLD not 1): RA3ScanTime
/// (ScanTime, seconds, the XSD's 0.2), RA3DelayTime (DelayBetweenVictimsTime, seconds, 0.3: there the frames are cut, not rounded as the
/// HEAD's DelayBetweenVictims), RA3KillFilter (KillFilter; none: not written), RA3ArmTemplate (ArmTemplate, the engine's name: imported
/// last by RA3Game::prepareMap in a rules-4 game only). Not written: ModelLength, VictimShader, ParticleData (drawn only). Keys of their
/// own on the module there already (no module more: rules 3's update heap as it is). Red Alert 3, Uprising. Not inlined
/// (Importer::object's frame)
#if defined(_MSC_VER)
__declspec(noinline)
#endif
void Importer::ra3SqueezeKillLines(std::string &behaviors, const TokenObject &m)
{
	if (currentGame() != Game::RedAlert3 && currentGame() != Game::Uprising)
		return;
	behaviors += "    RA3ScanTime = " + num(m.getFloat("ScanTime", 0.2f)) + "\n";
	behaviors += "    RA3DelayTime = " + num(m.getFloat("DelayBetweenVictimsTime", 0.3f)) + "\n";
	const TokenObject kf = m.object("KillFilter");
	if (kf.valid())
		behaviors += "    RA3KillFilter = " + objectFilter(kf) + "\n";
	if (const Asset *arm = ref(m, "ArmTemplate", "GameObject"))
		behaviors += "    RA3ArmTemplate = " + objectName(arm->instanceName()) + "\n";
}

/// OpenCNC (rules 4, E154 12-05, the package 10 B1: AM-13 / R43B-19; 48EF6A, E2) an AttachUpdate's ModifierToLeechFromParent (the
/// point defence drone's: AttributeMod_TargetPainted, _HighTechnology): RA3LeechModifier lines, read only by
/// GGC_RA3_ATTACH_LEECHMOD_OLD's new way. Appended to behaviors. Not inlined (Importer::object's frame, E153 12-05)
#if defined(_MSC_VER)
__declspec(noinline)
#endif
static void appendTaggedModifier(std::string &dst, const char *prefix, const Asset *am, uint32_t fallbackId, const char *suffix)
{
	dst += prefix;
	dst += am ? Sage::modifierName(am->instanceName()) : Sage::modifierName(hex(fallbackId));
	dst += suffix;
}

#if defined(_MSC_VER)
__declspec(noinline)
#endif
void ra3LeechModifierLines(std::string &behaviors, const TokenObject &m, const ImportOptions &opt)
{
	for (uint32_t off : m.valueList("ModifierToLeechFromParent"))
	{
		const Asset *lm = m.asset() ? m.asset()->reference(off) : nullptr;
		if (!lm && opt.find)
			lm = opt.find("AttributeModifier", m.u32At(off));
		if (lm)
			behaviors += "    RA3LeechModifier = " + Sage::modifierName(lm->instanceName()) + "\n";
	}
}

/// OpenCNC (rules 4, E214 12-08, the 12-07 order's 9-2a: R48B-2 att48 1, E2: the XSD's bit order = data +264) an AttachUpdate's Flags by their
/// bits (RA3Flags; none given: the XSD's STICK_TO_PARENT TELEPORT USE_GEOMETRY), with GGC_RA3_ATTACH_ABSORB_OLD unset its DamageTypesToNotLeech /
/// DeathTypesToNotLeech (RA3NotLeechDamage / RA3NotLeechDeath: the engine's names), with GGC_RA3_ATTACH_FLAGS2_OLD unset its ParentStatusToCopy,
/// ParentDeathTypeToListenFor (ALL or none of the engine's: none written), ForbiddenParentStatusDieDeathType (none of the engine's -- the
/// damage dealer's EXTRA_1 -- : none written, NORMAL), NoDieIfStatusActive, BounceTimeout (trunc(s x 15)), BounceAmount. Red Alert 3, Uprising;
/// both switches =1: nothing (the HEAD's INI). Appended to behaviors. Not inlined (Importer::object's frame)
#if defined(_MSC_VER)
__declspec(noinline)
#endif
void ra3AttachFlagsLines(std::string &behaviors, const TokenObject &m)
{
	const bool absorbOld = GGC_LOGIC_ENV("GGC_RA3_ATTACH_ABSORB_OLD") && GGC_LOGIC_ENV("GGC_RA3_ATTACH_ABSORB_OLD")[0] == '1';
	const bool flags2Old = GGC_LOGIC_ENV("GGC_RA3_ATTACH_FLAGS2_OLD") && GGC_LOGIC_ENV("GGC_RA3_ATTACH_FLAGS2_OLD")[0] == '1';
	if ((absorbOld && flags2Old) || (currentGame() != Game::RedAlert3 && currentGame() != Game::Uprising))
		return;
	uint32_t bits = (1u << 4) | (1u << 5) | (1u << 6);
	if (m.has("Flags"))
	{
		const std::vector<uint32_t> w = m.getFlags("Flags", 1);
		bits = 0;
		for (int b = 0; b < 32; ++b)
			if (flagSet(w, b))
				bits |= 1u << b;
	}
	behaviors += "    RA3Flags = " + std::to_string(bits) + "\n";
	if (!absorbOld)
	{
		const std::string damage = engineDamageNames(flagNames(m.getFlags("DamageTypesToNotLeech", 4), DamageTypeNames));
		if (!damage.empty())
		{
			std::string line;
			size_t p = 0;
			while (p < damage.size())
			{
				size_t e = damage.find(' ', p);
				if (e == std::string::npos)
					e = damage.size();
				line += " +" + damage.substr(p, e - p);
				p = e + 1;
			}
			behaviors += (" " + damage + " ").find(" ALL ") != std::string::npos ? std::string("    RA3NotLeechDamage = ALL\n")
																			   : "    RA3NotLeechDamage = NONE" + line + "\n";
		}
		if (m.has("DeathTypesToNotLeech"))
		{
			const std::vector<uint32_t> w = m.getFlags("DeathTypesToNotLeech", 2);
			std::string line;
			for (int v = 1; v < 33; ++v)
				if (flagSet(w, v))
					if (const char *e = engineDeath(enumName(DeathTypeNames, v)))
						line += std::string(" +") + e;
			if (!line.empty())
				behaviors += "    RA3NotLeechDeath = NONE" + line + "\n";
		}
	}
	if (!flags2Old)
	{
		const std::string copy = flagNames(m.getFlags("ParentStatusToCopy", ObjectStatusWords), ObjectStatusNames);
		if (!copy.empty())
			behaviors += "    RA3ParentStatusToCopy = " + copy + "\n";
		if (const char *e = engineDeath(enumName(DeathTypeNames, m.getInt("ParentDeathTypeToListenFor", 33))))
			behaviors += std::string("    RA3ParentDeathType = ") + e + "\n";
		if (const char *e = engineDeath(enumName(DeathTypeNames, m.getInt("ForbiddenParentStatusDieDeathType", 1))))
			behaviors += std::string("    RA3ForbiddenDeathType = ") + e + "\n";
		const std::string noDie = flagNames(m.getFlags("NoDieIfStatusActive", ObjectStatusWords), ObjectStatusNames);
		if (!noDie.empty())
			behaviors += "    RA3NoDieIfStatus = " + noDie + "\n";
		behaviors += "    RA3BounceFrames = " + std::to_string((int)(m.getFloat("BounceTimeout", 0.33f) * 15.0f)) + "\n";
		behaviors += "    RA3BounceAmount = " + num(m.getFloat("BounceAmount", 0.2f)) + "\n";
	}
}

/// OpenCNC (rules 4, E154 12-06, the package 10D: BHR-11 / R45A-13; 7AB730 / 771170, E1; from E150's 6B) a GameObject's OCLMonitorUpdate,
/// kept by its RA3WeaponStatuses (no module of its own: the pool table stays 790): RA3Monitor, RA3MonitorOptions (bit 0 MASTER,
/// 1 KILL_WHEN_RELEASED, 2 RELEASE_WHEN_MASTER_CHANGES_TARGET), RA3MonitorRequired (RequiredMasterObjectStatus); read only under rules 4
/// (GGC_RA3_OCLMONITOR_OLD). Appended to behaviors. Not inlined (Importer::object's frame, E153 12-05)
#if defined(_MSC_VER)
__declspec(noinline)
#endif
void ra3MonitorLines(std::string &behaviors, const TokenObject &t)
{
	for (const TokenObject &m : t.list("Behaviors"))
		if (m.isType("OCLMonitorUpdate"))
		{
			static const char *const OPT[] = {"MASTER", "KILL_WHEN_RELEASED", "RELEASE_WHEN_MASTER_CHANGES_TARGET"};
			std::string opts;
			for (int b = 0; b < 3; ++b)
				if (m.getU32("Options") & (1u << b))
					opts += std::string(" ") + OPT[b];
			behaviors += "    RA3Monitor = Yes\n";
			if (!opts.empty())
				behaviors += "    RA3MonitorOptions =" + opts + "\n";
			const std::string required = flagNames(m.getFlags("RequiredMasterObjectStatus", ObjectStatusWords), ObjectStatusNames);
			if (!required.empty())
				behaviors += "    RA3MonitorRequired = " + required + "\n";
			return;
		}
}

/// OpenCNC (rules 4, E168 12-06, the Sea-wing package FIRSTMODULE: r47_result_C 3-1, seawing_1206 5-1; 7C1C90 / 79D530, E1 + E2) a Red
/// Alert 3 or Uprising GameObject with an AIUpdate and a JetAIUpdate (the Sea-wing only, in the SDK data) gets both AI modules
/// (ra3FirstAIModuleBlock, ra3ToggleAIModuleToken) unless GGC_RA3_AI_FIRSTMODULE_OLD=1 (the JetAIUpdate only, as before). Not inlined,
/// as the two below: Importer::object's frame (~155 KB a level, recursive) not made bigger (E153 12-05)
#if defined(_MSC_VER)
__declspec(noinline)
#endif
bool ra3TwoAIModules(const TokenObject &t)
{
	if (currentGame() != Game::RedAlert3 && currentGame() != Game::Uprising)
		return false;
	if (GGC_LOGIC_ENV("GGC_RA3_AI_FIRSTMODULE_OLD") && GGC_LOGIC_ENV("GGC_RA3_AI_FIRSTMODULE_OLD")[0] == '1')
		return false;
	bool jet = false;
	int plainCount = 0;
	for (const TokenObject &a : modules(t, "AI"))
	{
		jet |= a.isType("JetAIUpdate");
		if (a.isType("AIUpdate"))
			++plainCount;
	}
	if (jet && plainCount >= 1)
		return true;
	// RAU 1.0 E2 (0x007D42D0 / 0x0070F460 / 0x007BFC40): AlliedArtilleryVehicle defines two AIUpdate modules
	// (ModuleTag_AI UnitAIStateMachine=7, ModuleTag_DeployedAI OffensiveStructureAIStateMachine=5) swapped by
	// ToggleStatusSpecialAbilityUpdate's ToggleState AIUpdateModuleId (+112).
	if (currentGame() == Game::Uprising && plainCount >= 2)
	{
		const char *compatOld = GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD");
		const char *toggleOld = GGC_LOGIC_ENV("GGC_RAU_TOGGLE_OLD");
		if (!(compatOld && compatOld[0] == '1') && !(toggleOld && toggleOld[0] == '1'))
			return true;
	}
	return false;
}

#if defined(_MSC_VER)
__declspec(noinline)
#endif
static TokenObject ra3FirstPlainAIModule(const TokenObject &t)
{
	for (const TokenObject &a : modules(t, "AI"))
		if (a.isType("AIUpdate"))
			return a;
	return TokenObject();
}

/// OpenCNC (rules 4, E168 12-06, FIRSTMODULE) such an object's AIUpdate (the original's first AI module: UnitAIStateMachine, its own
/// target chooser), after its JetAIUpdate (ModuleTag_RA3AI, written as before: first in the template, so the Locomotor lines go to
/// it and are copied to this one): an AIUpdateInterface ModuleTag_RA3AIFirst marked RA3FirstAIModule (kept beside the other by
/// ThingTemplate::parseModuleName; made under rules 4 only, then the object's AI: Object), written as Importer::object's
/// AIUpdateInterface branch writes one (its turret, machine mode, chooser's scan, auto-acquire). Appended to s; nothing for another
/// object. Not inlined (Importer::object's frame)
#if defined(_MSC_VER)
__declspec(noinline)
#endif
void ra3FirstAIModuleBlock(std::string &s, const TokenObject &t, const TokenObject &aiModule, const std::string &turret, float turretScan,
						   float turretReacquire, float turretStartup, bool curvedOne)
{
	if (!aiModule.valid() || !ra3TwoAIModules(t))
		return;
	s += "  Behavior = AIUpdateInterface ModuleTag_RA3AIFirst\n";
	s += "    RA3FirstAIModule = Yes\n";
	s += turret;
	s += "    RA3MachineMode = " + num((float)aiModule.getInt("StateMachine", 0)) + "\n";
	const bool idleScanOld = GGC_LOGIC_ENV("GGC_RA3_IDLESCAN_OLD") && GGC_LOGIC_ENV("GGC_RA3_IDLESCAN_OLD")[0] == '1';
	if (!idleScanOld)
	{
		const TokenObject own = aiModule.object("UnitAITargetChooserData");
		float scan = turretScan;
		if (scan < 0 || !own.valid() || own.getBool("CanPickDynamicTargets", true))
		{
			const float delay = own.valid() ? own.getFloat("IdleScanDelay", 0.8f) : 0.8f;
			scan = scan < 0 ? delay : std::min(scan, delay);
		}
		s += "    MoodAttackCheckRate = " + num(roundf(scan * 1000)) + "\n";
		const float ownScan = own.valid() ? own.getFloat("IdleScanDelay", 0.8f) : 0.8f;
		const bool fromOwn = turretScan < 0 || ((!own.valid() || own.getBool("CanPickDynamicTargets", true)) && ownScan < turretScan);
		const float reacquire = fromOwn ? (own.valid() ? own.getFloat("ReacquireDelay", 60.0f) : 60.0f) : turretReacquire;
		const float startup = fromOwn ? (own.valid() ? own.getFloat("StartupDelay", 0.0f) : 0.0f) : turretStartup;
		s += "    RA3IdleScanDelay = " + num(scan) + "\n";
		s += "    RA3ReacquireDelay = " + num(reacquire) + "\n";
		s += "    RA3StartupDelay = " + num(startup) + "\n";
		s += "    RA3SympathyRange = " + num(own.valid() ? own.getFloat("SympathyRange", 25.0f) : 25.0f) + "\n";
		if (own.valid() && !own.getBool("CanPickDynamicTargets", true))
			s += "    RA3CanPickDynamicTargets = No\n";
		if (own.valid())
		{
			const std::vector<uint32_t> type = own.getFlags("CanPickDynamicTargetType", 1);
			const uint32_t bits = type.empty() ? 0u : type[0];
			static const char *const TYPE_NAMES[] = { "NEVER", "ATTACK_MOVE", "AGGRESSIVE_STANCE", "ALWAYS" };
			std::string names;
			for (int b = 0; b < 4; ++b)
				if (bits & (1u << b))
					names += std::string(" ") + TYPE_NAMES[b];
			if (!names.empty())
				s += "    RA3CanPickDynamicTargetType =" + names + "\n";
		}
		if (own.valid() && own.getBool("CanAutoAcquireNonAutoAcquirable", false))
			s += "    RA3CanAutoAcquireNonAutoAcquirable = Yes\n";
	}
	if (ra3LocoXsdImportOn())
		ra3DefaultLocomotorSetLine(s, aiModule);
	s += curvedOne ? "    AutoAcquireEnemiesWhenIdle = No\n" : "    AutoAcquireEnemiesWhenIdle = Yes Stealthed\n";
	s += "  End\n";
}

/// OpenCNC (rules 4, E168 12-06, FIRSTMODULE; 7CB660's old[26] / new[26], E1 + E2) a ToggleState's AIUpdateModuleId as our module's tag
/// (" AIMODULE:ModuleTag_RA3AI" the JetAIUpdate, " AIMODULE:ModuleTag_RA3AIFirst" the AIUpdate) when both are written
/// (ra3TwoAIModules): RA3ToggleAbilityUpdate hands the object over at the switch. Appended to state. Not inlined (Importer::object's frame)
#if defined(_MSC_VER)
__declspec(noinline)
#endif
void ra3ToggleAIModuleToken(std::string &state, const TokenObject &t, const TokenObject &ts)
{
	const uint32_t id = ts.getU32("AIUpdateModuleId");
	if (id == 0 || !ra3TwoAIModules(t))
		return;
	bool hasJet = false;
	uint32_t firstPlainId = 0;
	for (const TokenObject &a : modules(t, "AI"))
	{
		if (a.isType("JetAIUpdate"))
			hasJet = true;
		else if (a.isType("AIUpdate") && firstPlainId == 0)
			firstPlainId = a.getU32("id");
	}
	for (const TokenObject &a : modules(t, "AI"))
		if (a.getU32("id") == id)
		{
			if (hasJet)
			{
				if (a.isType("JetAIUpdate"))
					state += " AIMODULE:ModuleTag_RA3AI";
				else if (a.isType("AIUpdate"))
					state += " AIMODULE:ModuleTag_RA3AIFirst";
			}
			else if (a.isType("AIUpdate"))
			{
				// RAU 1.0 E2 (0x007D42D0 -> 0x0070F460 -> 0x007BFC40): first AIUpdate is ModuleTag_RA3AIFirst
				// (active on creation), second AIUpdate is ModuleTag_RA3AI.
				state += (id == firstPlainId) ? " AIMODULE:ModuleTag_RA3AIFirst" : " AIMODULE:ModuleTag_RA3AI";
			}
			return;
		}
}

/// OpenCNC (rules 4, E178 12-06, R44C-7 / NBM-12: ShieldSphereUpdate's data, 7245D0 / 78A160 / 7731D0 / 772C40, E1 + E2) Duration and
/// ScanFrequency as the data holds them, seconds (it takes MaxDamage / (Duration x 15) a frame; its scan every trunc(ScanFrequency x 15)
/// frames), PositionOffset (the sphere's middle from its owner), InitiallyActive: read under rules 4 only (GGC_RA3_SHIELD_ABSORB_OLD /
/// GGC_RA3_SHIELD_SWEEP_OLD). Appended to behaviors. Not inlined (Importer::object's frame)
#if defined(_MSC_VER)
__declspec(noinline)
#endif
static void ra3ShieldSphereLines(std::string &behaviors, const TokenObject &m)
{
	behaviors += "    RA3DurationSeconds = " + rawNum(m.getFloat("Duration", 10)) + "\n";
	behaviors += "    RA3ScanFrequency = " + rawNum(m.getFloat("ScanFrequency", 1)) + "\n";
	const TokenObject offset = m.object("PositionOffset");
	if (offset.valid())
		behaviors += "    RA3PositionOffset = X:" + rawNum(offset.getFloat("x")) + " Y:" + rawNum(offset.getFloat("y")) + " Z:" +
					 rawNum(offset.getFloat("z")) + "\n";
	if (m.getBool("InitiallyActive"))
		behaviors += "    RA3InitiallyActive = Yes\n";
}

/// OpenCNC (rules 4, E178 12-06, NBM-11: MagneticEffectUpdate's data +28 MinimumPullVelocity / +24 MaximumPullVelocity, 723A10, E1 + E2)
/// as the data holds them (a Red Alert 3 logic frame's distances): read under rules 4 only (GGC_RA3_MAGNET_PULL_OLD). Appended to
/// behaviors. Not inlined (Importer::object's frame)
#if defined(_MSC_VER)
__declspec(noinline)
#endif
static void ra3MagneticEffectLines(std::string &behaviors, const TokenObject &m)
{
	behaviors += "    RA3MinPull = " + rawNum(m.getFloat("MinimumPullVelocity", 4)) + "\n";
	behaviors += "    RA3MaxPull = " + rawNum(m.getFloat("MaximumPullVelocity", 20)) + "\n";
}

#if defined(_MSC_VER)
__declspec(noinline)
#endif
void Importer::rauCrusherInfoExtraLines(std::string &s, const TokenObject &ci, bool &wroteCrushDelay, bool &wroteCrushDir)
{
	const char *compatOld = GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD");
	const char *old = GGC_LOGIC_ENV("GGC_RAU_CRUSH_SCHEMA_OLD");
	if (!isUprisingData() || !ci.valid() || (compatOld && compatOld[0] == '1') || (old && old[0] == '1'))
		return;
	if (ci.has("DefaultCrushKillDelay"))
	{
		s += "  RA3CrushKillDelay = " + std::to_string((int)roundf(ci.getFloat("DefaultCrushKillDelay", 0.5f) * 1000)) + "\n";
		wroteCrushDelay = true;
	}
	if (ci.has("UseDirectionCheck"))
	{
		s += std::string("  RA3CrushDirectionCheck = ") + (ci.getBool("UseDirectionCheck", true) ? "Yes" : "No") + "\n";
		wroteCrushDir = true;
	}
	if (ci.getBool("CannotCrushTarget", false))
		s += "  RA3CannotCrushTarget = Yes\n";
	if (ci.getBool("CrushAircraftWhileStationary", false))
		s += "  RA3CrushAircraftWhileStationary = Yes\n";
	if (ci.getBool("ShouldSquishOnCollide", false))
		s += "  RA3ShouldSquishOnCollide = Yes\n";
	if (ci.getBool("DecelerateForAllCollides", false))
		s += "  RA3DecelerateForAllCollides = Yes\n";
	for (const TokenObject &ed : ci.list("ExtraCrushKillDelays"))
	{
		const TokenObject edf = ed.object("ObjectFilter");
		if (!edf.valid())
			continue;
		const int delayMs = (int)roundf(ed.getFloat("CrushKillDelay", 0.0f) * 1000);
		const float decel = ed.getFloat("CrushDecelerationPercent", -1.0f);
		s += "  RA3ExtraCrushDelay = " + std::to_string(delayMs) + " " + num(decel) + " | " + objectFilter(edf) + "\n";
	}
}

/// OpenCNC (rules 4, E187 12-07, the damage package: NBM-6 / R44C-10; 6E3490 / 72C4F0, E1) a Red Alert 3 or Uprising GameObject's
/// HitReactionBehavior, kept by its RA3WeaponStatuses (no module of its own: the pool table stays 790): RA3HitReaction, the three
/// LifeTimers as frames, trunc(seconds x 15) (72C4F0: (int64)(seconds x [CDBC58]), no game speed; 2 s = 30, 1.3 s = 19), the three
/// thresholds as the data holds them, RequiredDeathTypes as the engine's names (a bit for the death's number; none the engine has:
/// NONE), ObjectStatusValidation's two lists, the three bools; read only under rules 4 (GGC_RA3_HIT_REACTION_OLD). The XSD's
/// defaults: 0 s, 0, false. Appended to behaviors. Not inlined (Importer::object's frame)
#if defined(_MSC_VER)
__declspec(noinline)
#endif
static void ra3HitReactionLines(std::string &behaviors, const TokenObject &t)
{
	if (currentGame() != Game::RedAlert3 && currentGame() != Game::Uprising)
		return;
	for (const TokenObject &m : t.list("Behaviors"))
		if (m.isType("HitReactionBehavior"))
		{
			static const char *const LEVEL[] = {"Light", "Medium", "Heavy"};
			behaviors += "    RA3HitReaction = Yes\n";
			for (int k = 0; k < 3; ++k)
			{
				const std::string n = LEVEL[k];
				const double seconds = m.getFloat((n + "DamageHitReactionLifeTimer").c_str(), 0);
				behaviors += "    RA3Hit" + n + "Frames = " + std::to_string((int)(seconds * 15.0)) + "\n";
				behaviors += "    RA3Hit" + n + "Threshold = " + rawNum(m.getFloat((n + "DamageHitReactionThreshold").c_str(), 0)) + "\n";
			}
			const std::vector<uint32_t> deaths = m.getFlags("RequiredDeathTypes", 2);
			bool anyDeath = false;
			std::string names;
			for (int b = 0; b < 64; ++b)
				if (flagSet(deaths, b))
				{
					anyDeath = true;
					if (const char *e = engineDeath(enumName(DeathTypeNames, b)))
						names += std::string(" +") + e;
				}
			if (anyDeath)
				behaviors += "    RA3HitDeathTypes = NONE" + names + "\n";
			const TokenObject validation = m.object("ObjectStatusValidation");
			if (validation.valid())
			{
				const std::string required = flagNames(validation.getFlags("RequiredStatus", ObjectStatusWords), ObjectStatusNames);
				const std::string forbidden = flagNames(validation.getFlags("ForbiddenStatus", ObjectStatusWords), ObjectStatusNames);
				if (!required.empty())
					behaviors += "    RA3HitRequired = " + required + "\n";
				if (!forbidden.empty())
					behaviors += "    RA3HitForbidden = " + forbidden + "\n";
			}
			if (m.getBool("RotateToSourceWhenDamaged"))
				behaviors += "    RA3HitRotate = Yes\n";
			if (m.getBool("RotateToSourceIgnoreIdleCheck"))
				behaviors += "    RA3HitIgnoreIdle = Yes\n";
			if (m.getBool("GoIdleWhenDamaged"))
				behaviors += "    RA3HitGoIdle = Yes\n";
			return;
		}
}

/// OpenCNC (rules 4, E203 12-07, 8c BOMBARD_DRAW: R48C-23 / MCB1-4; 722A60 -> 6F0C80, E1 + E2) a BombardAreaUpdate's TimeDelayRange in the
/// original's frames, each bound truncated: trunc(15 x Low), trunc(15 x High) (single precision, as the data's floats); read only under
/// rules 4 (RA3BombardAreaUpdate, GGC_RA3_BOMBARD_DRAW_OLD). Appended to behaviors. Not inlined (Importer::object's frame)
#if defined(_MSC_VER)
__declspec(noinline)
#endif
static void ra3BombardDelayFrames(std::string &behaviors, const TokenObject &delay)
{
	if ((currentGame() != Game::RedAlert3 && currentGame() != Game::Uprising) || !delay.valid())
		return;
	const float lo = (float)delay.getFloat("Low"), hi = (float)delay.getFloat("High");
	behaviors += "    RA3DelayFramesMin = " + std::to_string((int)(RA3_LOGIC_FPS * lo)) + "\n";
	behaviors += "    RA3DelayFramesMax = " + std::to_string((int)(RA3_LOGIC_FPS * hi)) + "\n";
}

/// OpenCNC (rules 4, E241 12-13, the third cycle's group 2 no. 15 BOMBARD_PLAYER_STORE: R50-39; the data's UsePlayerStore +0x28, 722A7B,
/// E2) a BombardAreaUpdate's UsePlayerStore (the Orbital Refuse's three effects): RA3UsePlayerStore, read only under rules 4
/// (RA3BombardAreaUpdate, GGC_RA3_BOMBARD_PLAYER_STORE_OLD). Red Alert 3, Uprising. Appended to behaviors. Not inlined (Importer::object's
/// frame)
#if defined(_MSC_VER)
__declspec(noinline)
#endif
static void ra3BombardPlayerStore(std::string &behaviors, const TokenObject &m)
{
	if ((currentGame() != Game::RedAlert3 && currentGame() != Game::Uprising) || !m.getBool("UsePlayerStore"))
		return;
	behaviors += "    RA3UsePlayerStore = Yes\n";
}

/// OpenCNC (rules 4, E241 12-13, BOMBARD_PLAYER_STORE: R50-39 = R50B-28; the XSD StoreTemplateIDBehaviorModuleData: no field) an object with a
/// StoreTemplateIDBehavior (Red Alert 3's / Uprising's PlayerSpellBook, PlayerSpellBook.xml 450): "RA3StoreTemplateID = Yes" on its
/// template, no module (the store is the player's: Player::ra3StorePush). Read under rules 4 only. Not inlined (Importer::object's frame)
#if defined(_MSC_VER)
__declspec(noinline)
#endif
static void ra3StoreTemplateID(std::string &s, const TokenObject &t)
{
	if (currentGame() != Game::RedAlert3 && currentGame() != Game::Uprising)
		return;
	// OpenCNC (rules 4, E257 12-14, STORE_CONSUME: R51-62 = R51E-57 / -58; the XSD's element RenderStoredThingTemplate, type
	// ReplaceDrawModuleBehaviorModuleData, its one field ConsumeItem true by default; OrbitalRefuseSatteliteDebris.xml 255 the one user, E2) a
	// RenderStoredThingTemplate with ConsumeItem: "RA3ConsumeStoreItem = Yes" on the template, no module (the update heap as it is: the item
	// taken by Object::initObject, RA3BombardAreaUpdate::ra3StoreConsumeOnBirth; its draw of the stored template not built). Written whatever
	// the rules (the powers' objects are imported before a game's rules are known), read under rules 4 only. Nothing with
	// GGC_RA3_STORE_CONSUME_OLD=1 (the HEAD's: not read, the module skipped)
	const char *consumeOld = GGC_LOGIC_ENV("GGC_RA3_STORE_CONSUME_OLD");
	if (!(consumeOld != nullptr && consumeOld[0] == '1'))
		for (const TokenObject &m : t.list("Behaviors"))
			if ((m.isType("ReplaceDrawModuleBehavior") || m.isType("RenderStoredThingTemplate")) && m.getBool("ConsumeItem", true))
			{
				s += "  RA3ConsumeStoreItem = Yes\n";
				break;
			}
	for (const TokenObject &m : t.list("Behaviors"))
		if (m.isType("StoreTemplateIDBehavior"))
		{
			s += "  RA3StoreTemplateID = Yes\n";
			return;
		}
}

/// OpenCNC (rules 4, E201 12-07, 8b-2 AIM_WEAPON: MCB1-1; 7020E0, E1) a Red Alert 3 or Uprising GameObject's AimWeapon
/// (AimWeaponBehaviorModuleData: the Javelin's, the Flak trooper's), kept by its RA3WeaponStatuses (no module of its own: the pool table
/// stays 790): RA3AimWeapon and its four values as the data holds them (the XSD's defaults -0.4 / 0.4 / 0 / 0; both of the data's take
/// them, E2); read only under rules 4 (GGC_RA3_AIM_WEAPON_OLD). Appended to behaviors. Not inlined (Importer::object's frame)
#if defined(_MSC_VER)
__declspec(noinline)
#endif
static void ra3AimWeaponLines(std::string &behaviors, const TokenObject &t)
{
	if (currentGame() != Game::RedAlert3 && currentGame() != Game::Uprising)
		return;
	for (const TokenObject &m : t.list("Behaviors"))
		if (m.isType("AimWeaponBehavior"))
		{
			behaviors += "    RA3AimWeapon = Yes\n";
			behaviors += "    RA3AimLow = " + rawNum(m.getFloat("AimLowThreshold", -0.4)) + "\n";
			behaviors += "    RA3AimHigh = " + rawNum(m.getFloat("AimHighThreshold", 0.4)) + "\n";
			behaviors += "    RA3AimNear = " + rawNum(m.getFloat("AimNearDistance", 0)) + "\n";
			behaviors += "    RA3AimFar = " + rawNum(m.getFloat("AimFarDistance", 0)) + "\n";
			return;
		}
}

/// OpenCNC (rules 4, E187 12-07, the damage package: NBM-7 / R44C-11; 7CEAB0, E1 + E2 7CEB37) a SecondaryDamageTracker EffectInfo's
/// entering effects the tracker did not take before: OnEnterCancelSpecialAbilities (" CANCEL") and Options DIE_ON_ENTER (its bit 0:
/// " DIE"); read under rules 4 only (GGC_RA3_SDT_ENTER_OLD). Appended to the Effect line. Not inlined (Importer::object's frame)
#if defined(_MSC_VER)
__declspec(noinline)
#endif
static void ra3ColdEffectFlags(std::string &behaviors, const TokenObject &ei)
{
	if (ei.getBool("OnEnterCancelSpecialAbilities"))
		behaviors += " CANCEL";
	if (flagSet(ei.getFlags("Options", 1), 0))
		behaviors += " DIE";
}

/// OpenCNC (rules 4, E212 12-08, the 12-07 order's 9-5 STRAFE_DIVE: R48B-4; 4319A0's offsets E2) a StrafeAreaUpdate's MinRadius (+20),
/// DivingFloor (+36) and TargetJitterOffset (+44) as the data holds them: RA3MinRadius / RA3DivingFloor / RA3JitterOffset (read only
/// under GGC_RA3_STRAFE_DIVE_OLD unset). Not inlined (Importer::object's frame)
#if defined(_MSC_VER)
__declspec(noinline)
#endif
static void ra3StrafeDiveLines(std::string &behaviors, const TokenObject &m)
{
	behaviors += "    RA3MinRadius = " + num(m.getFloat("MinRadius")) + "\n";
	behaviors += "    RA3DivingFloor = " + num(m.getFloat("DivingFloor")) + "\n";
	behaviors += "    RA3JitterOffset = " + num(m.getFloat("TargetJitterOffset")) + "\n";
	// OpenCNC (rules 4, E236 12-12, the third cycle's L5 9-5 STRAFE_NOIDLE: R50-18 = R50D-36) Options bit 3 CANNOT_IDLE: RA3CannotIdle
	// (read only under GGC_RA3_STRAFE_NOIDLE_OLD unset: RA3StrafeAreaUpdate::ra3IgnoresIdle)
	if (m.getU32("Options") & 8u)
		behaviors += "    RA3CannotIdle = Yes\n";
}

/// OpenCNC (rules 4, E212 12-08, 9-5 SCATTER_PICK: R48B-5; 45B8D0 E2) a WeaponScatterEffectUpdate's RandomScatter3D (+132):
/// RA3Scatter3D (read only under GGC_RA3_SCATTER_PICK_OLD unset). Not inlined (Importer::object's frame)
#if defined(_MSC_VER)
__declspec(noinline)
#endif
static void ra3ScatterLines(std::string &scatter, const TokenObject &m)
{
	if (m.getBool("RandomScatter3D"))
		scatter += "    RA3Scatter3D = Yes\n";
}

/// OpenCNC (rules 4, E212 12-08, 9-5 STRAFE_CHOOSER: R48B-4; 471D40's offsets E2) a StrafeAreaTargetChooser (the Final Squadron's seeds
/// JapanFinalSquadronSeed_L1..L3, and its aircraft's own) as RA3StrafeChooser: Radius, MaxAttacksPerTarget (the parser's -1),
/// OverflowOptions bit 0 CHOOSE_RANDOM_POSITION, ObjectFilter. Red Alert 3, Uprising; GGC_RA3_STRAFE_CHOOSER_OLD=1: not imported
/// (skipped, as before). Not inlined (Importer::object's frame)
#if defined(_MSC_VER)
__declspec(noinline)
#endif
void Importer::ra3StrafeChooserModule(std::string &behaviors, const TokenObject &m)
{
	const bool old = GGC_LOGIC_ENV("GGC_RA3_STRAFE_CHOOSER_OLD") && GGC_LOGIC_ENV("GGC_RA3_STRAFE_CHOOSER_OLD")[0] == '1';
	if (old || (currentGame() != Game::RedAlert3 && currentGame() != Game::Uprising))
	{
		res.skipped.push_back("Behaviors/" + moduleName(m.type()));
		return;
	}
	std::string s = "  Behavior = RA3StrafeChooser ModuleTag_RA3StrafeChooser\n";
	s += "    Radius = " + num(m.getFloat("Radius")) + "\n";
	s += "    MaxAttacksPerTarget = " + std::to_string(m.getInt("MaxAttacksPerTarget", -1)) + "\n";
	if (m.getU32("OverflowOptions") & 1u)
		s += "    RandomPositionOnOverflow = Yes\n";
	const TokenObject f = m.object("ObjectFilter");
	if (f.valid())
		s += "    Filter = " + objectFilter(f) + "\n";
	behaviors += s + "  End\n";
}

/// OpenCNC (rules 4, E213 12-08, the 12-07 order's 9-4: R48B-9 blb48; 7AAAE0's data E1, the balloon bomb's E2) a HeightDieUpdate of an
/// object with RA3FlungUpdate (the balloon bomb, the only one in the data: `flung` or ra3Fallers): its data as "RA3HeightDie = <TargetHeight>
/// <InitialDelay frames: trunc(15 x seconds), none in the data> <TargetHeightIncludesStructures> <OnlyWhenMovingDown>
/// <SnapToGroundOnDeath>" kept for its RA3FlungUpdate (ra3FallStepLines writes it; not a module of its own: an update module more changes
/// the update heap's shape, rules 3's CRC, and the importer does not know the rules when it imports the powers' objects). Another
/// object's: skipped, as before (STAND-IN; none in the data). Red Alert 3, Uprising; GGC_RA3_HEIGHT_DIE_OLD=1: skipped, as before. Not
/// inlined (Importer::object's frame)
#if defined(_MSC_VER)
__declspec(noinline)
#endif
void Importer::ra3HeightDieModule(const TokenObject &m, uint32_t id)
{
	const bool old = GGC_LOGIC_ENV("GGC_RA3_HEIGHT_DIE_OLD") && GGC_LOGIC_ENV("GGC_RA3_HEIGHT_DIE_OLD")[0] == '1';
	if (old || (!flung.count(id) && !ra3Fallers.count(id)) || (currentGame() != Game::RedAlert3 && currentGame() != Game::Uprising))
	{
		res.skipped.push_back("Behaviors/" + moduleName(m.type()));
		return;
	}
	const float delay = m.getFloat("InitialDelay");
	ra3HeightDieKeys[id] = "    RA3HeightDie = " + rawNum(m.getFloat("TargetHeight")) + " " +
						   std::to_string(delay > 0.0f ? (unsigned)(delay * 15.0f) : 0u) + " " +
						   (m.getBool("TargetHeightIncludesStructures") ? "1" : "0") + " " + (m.getBool("OnlyWhenMovingDown") ? "1" : "0") + " " +
						   (m.getBool("SnapToGroundOnDeath") ? "1" : "0") + "\n";
}

/// OpenCNC (rules 4, E213 12-08, the 12-07 order's 9-4: R48B-9 blb48; 7A3350, E1) an object's FireWeaponCollide that does not fire when it
/// is crushed (that one: the HEAD's FireWeaponWhenDeadBehavior on CRUSHED): RA3FireWeaponCollide with RA3Own, all of its flags (Where by
/// WhereToFire, FireOnce, DestroySelf, NotProducer, RA3MustBeMoving, Required / ForbiddenStatus). Red Alert 3, Uprising; false (nothing
/// written) with GGC_RA3_BALLOON_COLLIDE_OLD=1. Not inlined (Importer::object's frame)
#if defined(_MSC_VER)
__declspec(noinline)
#endif
bool Importer::ra3OwnCollideModule(std::string &behaviors, const TokenObject &m)
{
	const bool old = GGC_LOGIC_ENV("GGC_RA3_BALLOON_COLLIDE_OLD") && GGC_LOGIC_ENV("GGC_RA3_BALLOON_COLLIDE_OLD")[0] == '1';
	const Asset *cw = ref(m, "CollideWeapon", "WeaponTemplate");
	if (old || !cw || (currentGame() != Game::RedAlert3 && currentGame() != Game::Uprising))
		return false;
	const std::vector<uint32_t> flags = m.getFlags("Flags", FireWeaponFlagsWords);
	auto flag = [&](const char *f) { return flagSet(flags, enumValue(FireWeaponFlagsNames, f)); };
	const char *where = enumName(WhereToFireNames, m.getInt("WhereToFire", 0));
	size_t n = 0;
	for (size_t at = behaviors.find("ModuleTag_RA3OwnCollide"); at != std::string::npos; at = behaviors.find("ModuleTag_RA3OwnCollide", at + 1))
		++n;
	std::string s = "  Behavior = RA3FireWeaponCollide ModuleTag_RA3OwnCollide" + std::to_string(n + 1) + "\n";
	s += "    Weapon = " + weapon(*cw) + "\n";
	s += std::string("    Where = ") + (where && !strcmp(where, "TARGET_POSITION") ? "POSITION" :
										where && !strcmp(where, "OWNER_POSITION") ? "SELF" : "OBJECT") + "\n";
	if (m.getBool("FireOnce"))
		s += "    FireOnce = Yes\n";
	if (flag("DESTROY_SELF_ON_COLLIDE"))
		s += "    DestroySelf = Yes\n";
	if (flag("DO_NOT_COLLIDE_WITH_PRODUCER"))
		s += "    NotProducer = Yes\n";
	if (flag("TARGET_MUST_BE_MOVING"))
		s += "    RA3MustBeMoving = Yes\n";
	const char *compatOld = GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD");
	const char *grinderOld = GGC_LOGIC_ENV("GGC_RAU_GRINDER_COLLIDE_OLD");
	if (isUprisingData() && !(compatOld && compatOld[0] == '1') && !(grinderOld && grinderOld[0] == '1'))
	{
		if (flag("ONLY_WHILE_MOVING"))
			s += "    OnlyWhileMoving = Yes\n";
		if (flag("WHEN_BEING_CRUSHED"))
			s += "    WhenBeingCrushed = Yes\n";
		if (flag("ONLY_FRONT_COLLIDES"))
			s += "    OnlyFrontCollides = Yes\n";
		if (flag("DISABLE_WHILE_FIRING"))
			s += "    DisableWhileFiring = Yes\n";
		if (flag("NOT_WHILE_ATTACKING"))
			s += "    NotWhileAttacking = Yes\n";
		if (!flag("COLLIDE_WITH_FRIENDS"))
			s += "    EnemiesOnly = Yes\n";
		if (flag("CHECK_WEAPON_AIM_DELTA") && cw->data)
		{
			const TokenObject wt = TokenObject::root(*cw);
			s += "    CheckWeaponAimDelta = Yes\n";
			s += "    AimDirection = " + num(wt.getFloat("AimDirection") * 180.0f / kPi) + "\n";
			s += "    AcceptableAimDelta = " + num(wt.getFloat("AcceptableAimDelta", kPi) * 180.0f / kPi) + "\n";
		}
		if (flag("STANCE_ONLY_FORBIDDEN_WHILE_STATIONARY"))
			s += "    StanceOnlyForbiddenWhileStationary = Yes\n";
		if (m.has("ForbiddenStance"))
		{
			static const char *const STANCES[] = {"GUARD", "AGGRESSIVE", "HOLD_POSITION", "HOLD_FIRE"};
			const int stIdx = m.getInt("ForbiddenStance", -1);
			if (stIdx >= 0 && stIdx < 4)
				s += std::string("    ForbiddenStance = ") + STANCES[stIdx] + "\n";
		}
		if (m.getFloat("FiringInterval") > 0.0f)
		{
			const float fi = m.getFloat("FiringInterval");
			s += "    FiringInterval = " + num(roundf(fi * 1000.0f)) + "\n";
			const int fiFrames = (int)(fi * 15.0f);
			if (fiFrames > 0)
				s += "    FiringIntervalR4 = " + std::to_string(fiFrames) + "\n";
		}
		if (m.has("DisableType"))
		{
			const char *dt = enumName(DisabledTypeNames, m.getInt("DisableType", 0));
			if (dt && strcmp(dt, "TEMPORARILY_BUSY") == 0)
				s += "    DisableType = TEMPORARILY_BUSY\n";
			else if (const char *mapped = engineDisabledName(dt))
				s += std::string("    DisableType = ") + mapped + "\n";
		}
		if (m.getFloat("DisableDuration") > 0.0f)
			s += "    DisableDuration = " + num(roundf(m.getFloat("DisableDuration") * 1000.0f)) + "\n";
		const TokenObject tf = m.object("TargetObjectFilter");
		if (tf.valid())
			s += "    TargetFilter = " + objectFilter(tf) + "\n";
	}
	const std::string required = flagNames(m.getFlags("RequiredStatus", ObjectStatusWords), ObjectStatusNames);
	const std::string forbidden = flagNames(m.getFlags("ForbiddenStatus", ObjectStatusWords), ObjectStatusNames);
	if (!required.empty())
		s += "    RequiredStatus = " + required + "\n";
	if (!forbidden.empty())
		s += "    ForbiddenStatus = " + forbidden + "\n";
	s += "    RA3Own = Yes\n";
	behaviors += s + "  End\n";
	return true;
}

#if defined(_MSC_VER)
__declspec(noinline)
#endif
void Importer::ra3SweepingLaserModule(std::string &behaviors, const TokenObject &m, int &sweeps)
{
	const Asset *sw = ref(m, "SweepWeapon", "WeaponTemplate");
	if (!sw)
		return;
	const std::vector<uint32_t> optBits = m.getFlags("SweepingLaserOptions", 1);
	const uint32_t sweepOpt = !optBits.empty() && optBits[0] != 0 ? optBits[0] : 2u;
	behaviors += "  Behavior = RA3SweepDamageUpdate ModuleTag_RA3Sweep" + std::to_string(++sweeps) + "\n";
	behaviors += "    Shape = LASER_SWEEP\n";
	behaviors += "    LaserId = " + std::to_string(m.getInt("LaserId", 0)) + "\n";
	behaviors += "    Radius = " + num(m.getFloat("Radius", 200.0f)) + "\n";
	behaviors += "    SweepOptions = " + std::to_string(sweepOpt) + "\n";
	if (m.getFloat("Angle") != 0.0f)
		behaviors += "    SweepAngle = " + num(m.getFloat("Angle") * 180.0f / kPi) + "\n";
	behaviors += "    SweepWeapon = " + weapon(*sw) + "\n";
	const TokenObject validation = m.object("ObjectStatusValidation");
	if (validation.valid())
	{
		const std::string required = flagNames(validation.getFlags("RequiredStatus", ObjectStatusWords), ObjectStatusNames);
		const std::string forbidden = flagNames(validation.getFlags("ForbiddenStatus", ObjectStatusWords), ObjectStatusNames);
		if (!required.empty())
			behaviors += "    RequiredStatus = " + required + "\n";
		if (!forbidden.empty())
			behaviors += "    ForbiddenStatus = " + forbidden + "\n";
	}
	behaviors += "  End\n";
}

#if defined(_MSC_VER)
__declspec(noinline)
#endif
void Importer::ra3DamageSphereModule(std::string &behaviors, const TokenObject &m, int &sweeps)
{
	const Asset *sw = ref(m, "Weapon", "WeaponTemplate");
	if (!sw)
	{
		res.skipped.push_back("Behaviors/DamageSphereUpdate (no Weapon)");
		return;
	}
	auto ms = [&](const char *field, float defVal = 0.0f) { return num(roundf(m.getFloat(field, defVal) * 1000.0f)); };
	behaviors += "  Behavior = RA3SweepDamageUpdate ModuleTag_RA3Sweep" + std::to_string(++sweeps) + "\n";
	behaviors += "    Shape = SPHERE\n";
	behaviors += "    Radius = " + num(m.getFloat("RadiusMin", 10.0f)) + "\n";
	behaviors += "    MaxRadius = " + num(m.getFloat("RadiusMax", 40.0f)) + "\n";
	behaviors += "    SphereUnpackTime = " + ms("UnpackTime", 0.0f) + "\n";
	behaviors += "    SphereDuration = " + ms("Duration", 10.0f) + "\n";
	behaviors += "    SphereScanInterval = " + ms("ScanFrequency", 1.0f) + "\n";
	if (m.getFloat("ExpansionPerSecond") > 0.0f)
		behaviors += "    SphereExpansionPerSecond = " + num(m.getFloat("ExpansionPerSecond")) + "\n";
	auto knownConds = [&](const char *field) {
		std::string out;
		const std::vector<uint32_t> bits = m.getFlags(field, ModelConditionWords);
		for (const EnumName *e = ModelConditionNames; e->name; ++e)
			if (flagSet(bits, e->value) && (!opt.knowsModelCondition || opt.knowsModelCondition(e->name)))
				out += (out.empty() ? "" : " ") + std::string(e->name);
		return out;
	};
	const std::string unpackCond = knownConds("UnpackModelConditions");
	const std::string activeCond = knownConds("ModelConditions");
	const std::string unpackSt = flagNames(m.getFlags("UnpackObjectStatus", ObjectStatusWords), ObjectStatusNames);
	const std::string activeSt = flagNames(m.getFlags("ObjectStatus", ObjectStatusWords), ObjectStatusNames);
	if (!unpackCond.empty())
		behaviors += "    SphereUnpackConditions = " + unpackCond + "\n";
	if (!activeCond.empty())
		behaviors += "    SphereActiveConditions = " + activeCond + "\n";
	if (!unpackSt.empty())
		behaviors += "    SphereUnpackStatus = " + unpackSt + "\n";
	if (!activeSt.empty())
		behaviors += "    SphereActiveStatus = " + activeSt + "\n";
	const TokenObject f = m.object("ObjectFilter");
	if (f.valid())
		behaviors += "    Filter = " + objectFilter(f) + "\n";
	behaviors += "    SweepWeapon = " + weapon(*sw) + "\n";
	behaviors += "  End\n";
}

#if defined(_MSC_VER)
__declspec(noinline)
#endif
void Importer::ra3BeamSpecialAbilityModule(std::string &behaviors, const TokenObject &m, const TokenObject &t, int &weaponFireAbilities)
{
	const uint32_t spId = refId(m, "SpecialPowerTemplate", "SpecialPowerTemplate");
	const Asset *wt = ref(m, "WeaponTemplate", "WeaponTemplate");
	if (!spId)
	{
		res.skipped.push_back("Behaviors/BeamSpecialAbilityUpdate (no SpecialPowerTemplate)");
		return;
	}
	auto ms = [&](const char *field, float defVal = 0.0f) { return num(roundf(m.getFloat(field, defVal) * 1000.0f)); };
	std::string s = "  Behavior = RA3SpecialAbilityUpdate ModuleTag_RA3SpecialAbility" + std::to_string(++weaponFireAbilities) + "\n";
	s += ra3ParalyzeAbortLine(m);
	s += "    SpecialPowerTemplate = " + specialPower(spId) + "\n";
	s += abilityOptionsLine(m);
	if (wt)
		s += "    Weapon = " + weapon(*wt) + "\n";
	s += "    StartAbilityRange = " + num(m.getFloat("StartAbilityRange", 250.0f)) + "\n";
	if ((m.has("FaceTarget") && !m.getBool("FaceTarget", true)) || hasKindOf(t, "SPELL_BOOK"))
		s += "    FaceTarget = No\n";
	s += "    UnpackTime = " + ms("UnpackTime") + "\n";
	rauMinimumUnpackLine(s, m);
	s += "    PackTime = " + ms("PackTime") + "\n";
	s += "    BeamDuration = " + ms("BeamDuration", 1.0f) + "\n";
	if (m.getFloat("SweepDistance") > 0.0f)
		s += "    BeamSweepDistance = " + num(m.getFloat("SweepDistance")) + "\n";
	if (m.getFloat("DamageInterval") > 0.0f)
		s += "    BeamDamageInterval = " + ms("DamageInterval") + "\n";
	const std::vector<uint32_t> bopts = m.getFlags("BeamOptions", 1);
	if (!bopts.empty() && bopts[0] != 0)
		s += "    BeamOptions = " + std::to_string(bopts[0]) + "\n";
	if (m.getBool("DissapateWhenTargetDead", false))
		s += "    BeamDissipateWhenTargetDead = Yes\n";
	std::vector<int> laserIds;
	for (const TokenObject &b : t.list("Behaviors"))
	{
		if (!b.isType("LaserState"))
			continue;
		const int lid = b.getInt("LaserId", -1);
		if (lid >= 0 && std::find(laserIds.begin(), laserIds.end(), lid) == laserIds.end())
			laserIds.push_back(lid);
	}
	if (!laserIds.empty())
	{
		s += "    BeamLaserIds =";
		for (int lid : laserIds)
			s += " " + std::to_string(lid);
		s += "\n";
	}
	std::string unpackConds, activeConds;
	for (const char *field : {"ModelConditionsOnUnpack", "ActiveModelCondition"})
		if (m.has(field))
		{
			const int c = m.getInt(field, -1);
			if (c <= 0 && strcmp(field, "ActiveModelCondition") == 0)
				continue;
			std::string &into = strcmp(field, "ActiveModelCondition") == 0 ? activeConds : unpackConds;
			for (const EnumName *e = ModelConditionNames; e->name; ++e)
				if (e->value == c && strcmp(e->name, "INVALID") != 0 &&
				    (!opt.knowsModelCondition || opt.knowsModelCondition(e->name)))
					into += (into.empty() ? "" : " ") + std::string(e->name);
		}
	if (!unpackConds.empty())
		s += "    UnpackConditions = " + unpackConds + "\n";
	if (!activeConds.empty())
		s += "    ActiveConditions = " + activeConds + "\n";
	if (const Asset *snd = ref(m, "TriggerSound", "AudioEvent"))
		s += "    TriggerSound = " + std::string(snd->instanceName()) + "\n";
	const std::string on = flagNames(m.getFlags("SetObjectStatusOnTrigger", ObjectStatusWords), ObjectStatusNames);
	const std::string off = flagNames(m.getFlags("ClearObjectStatusOnExit", ObjectStatusWords), ObjectStatusNames);
	if (!on.empty())
	{
		s += "    TriggerStatus = " + on + "\n";
		s += "    TriggerStatusR4 = " + on + "\n";
	}
	if (!off.empty())
	{
		s += "    ExitClearStatus = " + off + "\n";
		s += "    ExitClearStatusR4 = " + off + "\n";
	}
	s += "  End\n";
	behaviors += s;
}

#if defined(_MSC_VER)
__declspec(noinline)
#endif
void Importer::ra3ProjectileReplaceModule(std::string &behaviors, const TokenObject &m, const TokenObject &t, int &weaponFireAbilities)
{
	const char *compatOld = GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD");
	const char *projOld = GGC_LOGIC_ENV("GGC_RAU_PROJ_REPLACE_OLD");
	if (isUprisingData() && ((compatOld && compatOld[0] == '1') || (projOld && projOld[0] == '1')))
	{
		res.skipped.push_back("Behaviors/ProjectileReplaceSelfSpecialAbility (disabled by switch)");
		return;
	}
	const uint32_t spId = refId(m, "SpecialPowerTemplate", "SpecialPowerTemplate");
	const Asset *wt = ref(m, "LaunchingWeapon", "WeaponTemplate");
	std::string with;
	for (const uint32_t off : m.valueList("ReplacementTemplate"))
		if (const Asset *go = opt.find ? opt.find("GameObject", m.u32At(off)) : nullptr)
		{
			with = createdObject(*go);
			break;
		}
	if (!spId || !wt || with.empty())
	{
		res.skipped.push_back("Behaviors/ProjectileReplaceSelfSpecialAbility (no template or weapon)");
		return;
	}
	auto ms = [&](const char *field) { return num(roundf(m.getFloat(field) * 1000.0f)); };
	std::string s = "  Behavior = RA3SpecialAbilityUpdate ModuleTag_RA3SpecialAbility" + std::to_string(++weaponFireAbilities) + "\n";
	s += ra3ParalyzeAbortLine(m);
	s += "    SpecialPowerTemplate = " + specialPower(spId) + "\n";
	s += abilityOptionsLine(m);
	s += "    Weapon = " + weapon(*wt) + "\n";
	s += "    StartAbilityRange = " + num(m.getFloat("StartAbilityRange", 200.0f)) + "\n";
	if ((m.has("FaceTarget") && !m.getBool("FaceTarget", true)) || hasKindOf(t, "SPELL_BOOK"))
		s += "    FaceTarget = No\n";
	s += "    UnpackTime = " + ms("UnpackTime") + "\n";
	rauMinimumUnpackLine(s, m);
	s += "    PackTime = " + ms("PackTime") + "\n";
	s += "    ReplaceWith = " + with + "\n";
	if (const Asset *otherOcl = ref(m, "OtherObjectCreationList", "ObjectCreationList"))
	{
		bool atTarget = false;
		s += "    ProjectileReplaceOCL = " + ocl(*otherOcl, atTarget) + "\n";
	}
	if (m.getFloat("NewObjectUnpackTime") > 0.0f)
		s += "    ReplaceUnpackTime = " + ms("NewObjectUnpackTime") + "\n";
	static const char *const OPTIONS[] = {"COPY_TARGET_OBJECT", "IGNORE_TERRAIN_RESTRICTIONS", "COPY_UPGRADES",
	                                      "DISABLE_DURING_REPLACE", "CHECK_BUILD_ASSISTANT",
	                                      "DISABLE_NEW_OBJECT_DURING_UNPACK", "CLEAR_LOCATION",
	                                      "REPLACE_OVER_ENEMIES", "TRANSFER_EXPERIENCE"};
	const std::vector<uint32_t> flags = m.getFlags("ReplaceOptions", 1);
	std::string options;
	for (int i = 1; i < 9; ++i)
		if (flagSet(flags, i))
			options += std::string(" ") + OPTIONS[i];
	if (!options.empty())
		s += "    ReplaceOptions =" + options + "\n";
	const std::string on = flagNames(m.getFlags("SetObjectStatusOnTrigger", ObjectStatusWords), ObjectStatusNames);
	const std::string off = flagNames(m.getFlags("ClearObjectStatusOnExit", ObjectStatusWords), ObjectStatusNames);
	if (!on.empty())
	{
		s += "    TriggerStatus = " + on + "\n";
		s += "    TriggerStatusR4 = " + on + "\n";
	}
	if (!off.empty())
	{
		s += "    ExitClearStatus = " + off + "\n";
		s += "    ExitClearStatusR4 = " + off + "\n";
	}
	s += "    ClearTriggerDistance = " + num(m.getFloat("ClearTriggerDistance", 120.0f)) + "\n";
	if (const Asset *snd = m.getRef("TriggerSound"))
		s += std::string("    TriggerSound = ") + snd->instanceName() + "\n";
	behaviors += s + "  End\n";
}

#if defined(_MSC_VER)
__declspec(noinline)
#endif
void Importer::ra3UnitUnpackLines(std::string &behaviors, const TokenObject &m)
{
	const char *compatOld = GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD");
	const char *unpackOld = GGC_LOGIC_ENV("GGC_RAU_UNIT_UNPACK_OLD");
	if (!isUprisingData() || (compatOld && compatOld[0] == '1') || (unpackOld && unpackOld[0] == '1'))
		return;
	behaviors += "    UnitUnpack = Yes\n";
	const float offWater = m.getFloat("OffsetHeightAboveWater", 5.0f);
	if (offWater != 0.0f)
		behaviors += "    OffsetHeightAboveWater = " + num(offWater) + "\n";
	if (const Asset *snd = m.getRef("UnpackCompleteSound"))
		behaviors += std::string("    UnpackCompleteSound = ") + snd->instanceName() + "\n";
}

#if defined(_MSC_VER)
__declspec(noinline)
#endif
void Importer::rauLinearDamageExtraLines(std::string &behaviors, const TokenObject &m)
{
	if (!isUprisingData())
		return;
	const char *compatOld = GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD");
	const char *linOld = GGC_LOGIC_ENV("GGC_RAU_LINEAR_FILTER_OLD");
	if ((compatOld && compatOld[0] == '1') || (linOld && linOld[0] == '1'))
		return;
	behaviors += "    RawSpeed = " + num(m.getFloat("Speed", 0.2f)) + "\n";
	const TokenObject bf = m.object("BlockingObjectFilter");
	if (bf.valid())
		behaviors += "    BlockingFilter = " + objectFilter(bf) + "\n";
	if (const Asset *loco = ref(m, "Locomotor", "LocomotorTemplate"))
		if (loco->data)
		{
			const uint32_t surfaces = TokenObject::root(*loco).getU32("Surfaces", 1);
			const int deepBit = enumValue(LocomotorSurfaceNames, "DEEP_WATER");
			const bool hasWater = ((surfaces >> 1) & 1u) != 0 || (deepBit >= 0 && ((surfaces >> deepBit) & 1u) != 0);
			if (!hasWater)
				behaviors += "    SweepLocomotorNoWater = Yes\n";
		}
}

#if defined(_MSC_VER)
__declspec(noinline)
#endif
void Importer::rauSpecialAbilityLocoLine(std::string &locoLine, const TokenObject &t, float gravityMult)
{
	if (!isUprisingData() || locoLine.empty())
		return;
	const char *compatOld = GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD");
	const char *toggleOld = GGC_LOGIC_ENV("GGC_RAU_TOGGLE_OLD");
	if ((compatOld && compatOld[0] == '1') || (toggleOld && toggleOld[0] == '1'))
		return;
	const int specAct = enumValue(LocomotorSetTypeNames, "SPECIALABILITY_ACTIVE");
	if (specAct < 0)
		return;
	std::string specLine;
	const int normal = enumValue(LocomotorSetTypeNames, "NORMAL");
	for (const TokenObject &ls : t.list("LocomotorSet"))
		if (ls.getInt("Condition", normal) == specAct)
			if (const Asset *l = ref(ls, "Locomotor", "LocomotorTemplate"))
				specLine += " " + locomotor(*l, ls.getFloat("Speed", 30.0f), gravityMult, hasHordeMembers(t));
	if (!specLine.empty())
		locoLine += "  Locomotor = SET_SPECIALABILITY_ACTIVE" + specLine + "\n";
}

#if defined(_MSC_VER)
__declspec(noinline)
#endif
void Importer::rauSpecialPowerBusyIgnoreLine(std::string &behaviors, const TokenObject &m)
{
	if (!isUprisingData() || !m.has("DisabledTypesToIgnore"))
		return;
	const char *compatOld = GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD");
	const char *grinderOld = GGC_LOGIC_ENV("GGC_RAU_GRINDER_COLLIDE_OLD");
	if ((compatOld && compatOld[0] == '1') || (grinderOld && grinderOld[0] == '1'))
		return;
	const int busyBit = enumValue(DisabledTypeNames, "TEMPORARILY_BUSY");
	if (busyBit >= 0 && flagSet(m.getFlags("DisabledTypesToIgnore", DisabledTypeWords), busyBit))
		behaviors += "    RA3IgnoreTemporarilyBusy = Yes\n";
}

#if defined(_MSC_VER)
__declspec(noinline)
#endif
void Importer::rauMinimumUnpackLine(std::string &s, const TokenObject &m)
{
	if (!isUprisingData())
		return;
	const char *compatOld = GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD");
	if (compatOld && compatOld[0] == '1')
		return;
	if (m.isType("BeamSpecialAbilityUpdate"))
	{
		const char *beamOld = GGC_LOGIC_ENV("GGC_RAU_BEAM_ABILITY_OLD");
		if (beamOld && beamOld[0] == '1')
			return;
	}
	else
	{
		const char *projOld = GGC_LOGIC_ENV("GGC_RAU_PROJ_REPLACE_OLD");
		if (projOld && projOld[0] == '1')
			return;
	}
	const float minUnpack = m.getFloat("MinimumUnpackTimeAfterSpecialPowerInitiation");
	if (minUnpack > 0.0f && flagSet(m.getFlags("Options", 1), 31))
		s += "    MinimumUnpackTime = " + num(roundf(minUnpack * 1000.0f)) + "\n";
}

#if defined(_MSC_VER)
__declspec(noinline)
#endif
static void rauSpawnedSlaveLine(std::string &behaviors, const TokenObject &m)
{
	if (currentGame() != Game::Uprising || !m.isType("SpawnedSlaveUpdate"))
		return;
	const char *compatOld = GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD");
	const char *streamSlaveOld = GGC_LOGIC_ENV("GGC_RAU_STREAM_SLAVE_OLD");
	if ((compatOld && compatOld[0] == '1') || (streamSlaveOld && streamSlaveOld[0] == '1'))
		return;
	behaviors += "    SpawnedSlave = Yes\n";
}

#if defined(_MSC_VER)
__declspec(noinline)
#endif
static void rauParkingProducedAboveLine(std::string &behaviors, const TokenObject &m)
{
	if (currentGame() != Game::Uprising || !m.has("ProducedAboveHeight"))
		return;
	const char *compatOld = GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD");
	const char *gunshipOld = GGC_LOGIC_ENV("GGC_RAU_GUNSHIP_FSM_OLD");
	if ((compatOld && compatOld[0] == '1') || (gunshipOld && gunshipOld[0] == '1'))
		return;
	const float h = m.getFloat("ProducedAboveHeight");
	if (h > 0.0f)
	{
		char buf[64];
		snprintf(buf, sizeof(buf), "    RA3ProducedAboveHeight = %.6g\n", h);
		behaviors += buf;
	}
}

#if defined(_MSC_VER)
__declspec(noinline)
#endif
static void rauBeamAbilityDynamicStatuses(const TokenObject &t, std::vector<std::string> &dynamicNames, std::vector<std::string> &rules4Names)
{
	if (currentGame() != Game::Uprising)
		return;
	const char *compatOld = GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD");
	if (compatOld && compatOld[0] == '1')
		return;
	const char *beamOld = GGC_LOGIC_ENV("GGC_RAU_BEAM_ABILITY_OLD");
	const char *projOld = GGC_LOGIC_ENV("GGC_RAU_PROJ_REPLACE_OLD");
	const bool allowBeam = !(beamOld && beamOld[0] == '1');
	const bool allowProj = !(projOld && projOld[0] == '1');
	bool want = false;
	for (const TokenObject &m : t.list("Behaviors"))
	{
		if ((allowBeam && m.isType("BeamSpecialAbilityUpdate")) ||
		    (allowProj && m.isType("ProjectileReplaceSelfSpecialAbility")))
		{
			want = true;
			break;
		}
	}
	if (!want)
		return;
	for (const char *st : {"SPECIALABILITY_ACTIVE", "SPECIAL_POWER_SELECTED"})
	{
		if (std::find(dynamicNames.begin(), dynamicNames.end(), st) == dynamicNames.end())
		{
			dynamicNames.push_back(st);
			rules4Names.push_back(st);
		}
	}
}

#if defined(_MSC_VER)
__declspec(noinline)
#endif
static void rauPruneEmittedWeaponSkips(std::vector<std::string> &skipped, const std::string &weaponSets, const std::string &prefix)
{
	if (currentGame() != Game::Uprising || weaponSets.empty())
		return;
	const char *compatOld = GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD");
	if (compatOld && compatOld[0] == '1')
		return;
	static const char kPrefix[] = "Weapon ";
	static const char kSuffix[] = " (needs another status or an upgrade: not in the weapon set)";
	const size_t prefLen = sizeof(kPrefix) - 1;
	const size_t suffLen = sizeof(kSuffix) - 1;
	for (auto it = skipped.begin(); it != skipped.end();)
	{
		if (it->size() > prefLen + suffLen &&
		    it->compare(0, prefLen, kPrefix) == 0 &&
		    it->compare(it->size() - suffLen, suffLen, kSuffix) == 0)
		{
			const std::string rawName = it->substr(prefLen, it->size() - prefLen - suffLen);
			const std::string needle = " " + prefix + rawName + "\n";
			if (weaponSets.find(needle) != std::string::npos)
			{
				it = skipped.erase(it);
				continue;
			}
		}
		++it;
	}
}

#if defined(_MSC_VER)
__declspec(noinline)
#endif
void Importer::rauWeaponSetActiveLine(std::string &s, const std::vector<TokenObject> &weaponSetUpdates)
{
	if (!isUprisingData() || weaponSetUpdates.empty())
		return;
	const char *compatOld = GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD");
	const char *arcOld = GGC_LOGIC_ENV("GGC_RAU_TURRET_ARC_FORCE_OLD");
	if ((compatOld && compatOld[0] == '1') || (arcOld && arcOld[0] == '1'))
		return;
	for (const TokenObject &m : weaponSetUpdates)
	{
		if (!m.has("ActiveWhenDisabledBy"))
			continue;
		const std::vector<uint32_t> bits = m.getFlags("ActiveWhenDisabledBy", DisabledTypeWords);
		std::string list;
		for (int b = 0; b < (int)DisabledTypeWords * 32; ++b)
			if (flagSet(bits, b))
			{
				const char *dn = enumName(DisabledTypeNames, b);
				if (dn && strcmp(dn, "TEMPORARILY_BUSY") == 0)
					list += " TEMPORARILY_BUSY";
				else if (const char *mapped = engineDisabledName(dn))
					list += std::string(" ") + mapped;
			}
		s += "    RA3WeaponSetActiveWhenDisabled =" + (list.empty() ? std::string(" NONE") : list) + "\n";
		break;
	}
}

#if defined(_MSC_VER)
__declspec(noinline)
#endif
void Importer::ra3ToggleUprisingStateToken(std::string &state, const TokenObject &ts)
{
	if (!isUprisingData())
		return;
	const char *compatOld = GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD");
	const char *toggleOld = GGC_LOGIC_ENV("GGC_RAU_TOGGLE_OLD");
	if ((compatOld && compatOld[0] == '1') || (toggleOld && toggleOld[0] == '1'))
		return;
	for (const uint32_t off : ts.valueList("ActiveGeometry"))
	{
		const std::string g = ts.stringAt(off);
		if (!g.empty() && g.find_first_of(" \t\r\n") == std::string::npos)
			state += " GEOMETRY:" + g;
	}
}

#if defined(_MSC_VER)
__declspec(noinline)
#endif
void Importer::rauWeaponExtraLines(std::string &s, const TokenObject &t)
{
	if (!isUprisingData())
		return;
	const char *compatOld = GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD");
	const char *wpnOld = GGC_LOGIC_ENV("GGC_RAU_WEAPON_MISC_OLD");
	if ((compatOld && compatOld[0] == '1') || (wpnOld && wpnOld[0] == '1'))
		return;
	s += "  RA3FromUprising = Yes\n";
	if (t.getBool("ScatterAlways"))
		s += "  RA3ScatterAlways = Yes\n";
	if (t.getBool("ProjectileSelf") && t.getBool("ProjectileSelfUsesPathfinder", true))
		s += "  RA3ProjectileSelfUsesPathfinder = Yes\n";
	if (t.getBool("UpdateBarrelModelConditions"))
		s += "  RA3UpdateBarrelConditions = Yes\n";
	// RAU 1.0 E2: WeaponPreFireState::onEnter (0x007BE5C0) -> Weapon::preFireWeapon (0x007B5FA0) reads
	// WeaponTemplate + 232 (PreAttackWeapon) and fires a temporary weapon (0x007B5DD0) at target/position.
	if (const Asset *pre = ref(t, "PreAttackWeapon", "WeaponTemplate"))
		s += "  RA3PreAttackWeapon = " + weapon(*pre, 1) + "\n";
}

/// OpenCNC (rules 4, E213 12-08, the 12-07 order's 9-4: OCP1-2; 744BA0 / 6FAF10, E1) what a FALL_TO_GROUND CreateObject makes (ra3Fallers):
/// its NORMAL LocomotorSet's locomotor's z step as the data holds it, for RA3FlungUpdate::ra3Descend: RA3FallStepSpeed =
/// TakeOffAndLandingSpeed (a logic frame's), RA3FallStepDelta = TakeOffAndLandingSlowDownDelta, RA3FallStepTime =
/// TakeOffAndLandingSlowDownTime (seconds; the XSD's 2), RA3FallStepEasing = EasingPercentage with EasingTakeOffAndLanding (else -1),
/// RA3FallStepHeight = PreferredHeight, RA3FallStepDamping = PreferredHeightDamping (the XSD's 1); and its RA3HeightDie line. Red Alert 3,
/// Uprising; nothing with
/// GGC_RA3_HEIGHT_DIE_OLD=1. Not inlined (Importer::object's frame)
#if defined(_MSC_VER)
__declspec(noinline)
#endif
void Importer::ra3FallStepLines(std::string &behaviors, const TokenObject &t, uint32_t id)
{
	const bool old = GGC_LOGIC_ENV("GGC_RA3_HEIGHT_DIE_OLD") && GGC_LOGIC_ENV("GGC_RA3_HEIGHT_DIE_OLD")[0] == '1';
	if (old || (currentGame() != Game::RedAlert3 && currentGame() != Game::Uprising))
		return;
	// (E213, HEIGHT_DIE) its HeightDieUpdate's line (ra3HeightDieModule)
	const auto hd = ra3HeightDieKeys.find(id);
	if (hd != ra3HeightDieKeys.end())
	{
		behaviors += hd->second;
		ra3HeightDieKeys.erase(hd);
	}
	if (!ra3Fallers.count(id))
		return;
	const int normal = enumValue(LocomotorSetTypeNames, "NORMAL");
	for (const TokenObject &ls : t.list("LocomotorSet"))
		if (ls.getInt("Condition", normal) == normal)
			if (const Asset *l = ref(ls, "Locomotor", "LocomotorTemplate"))
			{
				const TokenObject lt = TokenObject::root(*l);
				behaviors += "    RA3FallStepSpeed = " + rawNum(lt.getFloat("TakeOffAndLandingSpeed")) + "\n";
				behaviors += "    RA3FallStepDelta = " + rawNum(lt.getFloat("TakeOffAndLandingSlowDownDelta")) + "\n";
				behaviors += "    RA3FallStepTime = " + rawNum(lt.getFloat("TakeOffAndLandingSlowDownTime", 2.0f)) + "\n";
				behaviors += "    RA3FallStepEasing = " + (lt.getBool("EasingTakeOffAndLanding") ? rawNum(lt.getFloat("EasingPercentage")) : std::string("-1")) + "\n";
				behaviors += "    RA3FallStepHeight = " + rawNum(lt.getFloat("PreferredHeight")) + "\n";
				behaviors += "    RA3FallStepDamping = " + rawNum(lt.getFloat("PreferredHeightDamping", 1.0f)) + "\n";
				return;
			}
}

/// OpenCNC (rules 4 in use, E245 12-13, the third cycle's group 2 insert TURRET_LATER_WEAPONS = E240-D2: the Hammer's WeaponSlotTurret ID 1
/// holds its cannon, its leech beam and every Leech_* weapon, E2; the original's turret is its slot's, r28 B 28.5.1 E1 + E2) one weapon of a
/// weapon set combination laid in an engine slot (Importer::object's slots loop), noted for ra3TurretLaterLine: "F <id>" for a turret slot
/// of the first combination (the one ControlledWeaponSlots comes from), "T <id> <engine slot> <weapon>" for a turret slot's weapon. Not
/// inlined (Importer::object's frame)
#if defined(_MSC_VER)
__declspec(noinline)
#endif
static void ra3TurretLaterNote(std::string &notes, bool first, bool turretSlot, uint32_t id, const std::string &weaponName, const char *slot)
{
	if (!turretSlot)
		return;
	if (first)
		notes += "F " + std::to_string(id) + "\n";
	notes += "T " + std::to_string(id) + " " + slot + " " + weaponName + "\n";
}

/// OpenCNC (rules 4 in use, E245 12-13, TURRET_LATER_WEAPONS) after the combinations: the turret's RA3TurretWeapons line (after its
/// ControlledWeaponSlots line) = the weapons of the first combination's turret slots that a later combination lays in an engine slot
/// ControlledWeaponSlots does not name (the Hammer's Leech_* in SECONDARY), none that is a hardpoint slot's weapon too; read by
/// TurretAI::isWeaponSlotOnTurret under rules 4 (GGC_RA3_TURRET_LATER_WEAPONS_OLD unset). Written whatever the rules, as
/// RA3HardpointWeapons is (template data, not a module: the update heap as it is). Another turret slot's weapons (the Riptide's torpedoes,
/// slot 2, not in its first combination) are not ours: not listed. Not inlined (Importer::object's frame)
#if defined(_MSC_VER)
__declspec(noinline)
#endif
static void ra3TurretLaterLine(std::string &turret, const std::string &notes, const std::string &controlled,
	const std::vector<std::pair<std::string, std::string>> &hardpointAt)
{
	const size_t at = turret.find("      ControlledWeaponSlots = ");
	if (at == std::string::npos || notes.empty())
		return;
	const std::string ctl = " " + (controlled.empty() ? std::string("PRIMARY") : controlled) + " ";
	std::vector<std::string> lines;
	for (size_t p = 0; p < notes.size();)
	{
		size_t q = notes.find('\n', p);
		if (q == std::string::npos)
			q = notes.size();
		lines.push_back(notes.substr(p, q - p));
		p = q + 1;
	}
	std::string ids = " ";
	for (const std::string &l : lines)
		if (l.compare(0, 2, "F ") == 0 && ids.find(" " + l.substr(2) + " ") == std::string::npos)
			ids += l.substr(2) + " ";
	std::string list;
	for (const std::string &l : lines)
	{
		if (l.compare(0, 2, "T ") != 0)
			continue;
		const size_t a = l.find(' ', 2);
		const size_t b = a == std::string::npos ? std::string::npos : l.find(' ', a + 1);
		if (b == std::string::npos)
			continue;
		const std::string id = l.substr(2, a - 2), slot = l.substr(a + 1, b - a - 1), name = l.substr(b + 1);
		if (ids.find(" " + id + " ") == std::string::npos || ctl.find(" " + slot + " ") != std::string::npos)
			continue;
		bool hardpoint = false;
		for (const std::pair<std::string, std::string> &h : hardpointAt)
			hardpoint = hardpoint || h.first == name;
		if (hardpoint || (" " + list + " ").find(" " + name + " ") != std::string::npos)
			continue;
		list += (list.empty() ? "" : " ") + name;
	}
	if (!list.empty())
		turret.insert(turret.find("\n", at) + 1, "      RA3TurretWeapons = " + list + "\n");
}

/// OpenCNC (rules 4 in use, E254 12-14, the fourth cycle's no. 4 SLOT_TURRET_AIM) a weapon laid in an engine slot (Importer::object's slots
/// loop): "RA3SlotOf = <engine slot> <Red Alert 3 slot ID> TURRET|HARDPOINT" in its weapon set (WeaponTemplateSet: the slot turret a slot is
/// aimed by, AIUpdateInterface::ra3SlotTurretFor; a hardpoint's independent slot the body aims, WeaponSet's ra3SlotAimPasses). Template data,
/// whatever the rules (read only under SLOT_TURRET_AIM). Red Alert 3, Uprising. Not inlined (Importer::object's frame)
#if defined(_MSC_VER)
__declspec(noinline)
#endif
static void ra3SlotOfLine(std::string &weaponSet, const char *slot, uint32_t id, bool turretSlot)
{
	if (currentGame() != Game::RedAlert3 && currentGame() != Game::Uprising)
		return;
	weaponSet += std::string("    RA3SlotOf = ") + slot + " " + std::to_string(id) + (turretSlot ? " TURRET\n" : " HARDPOINT\n");
}

/// OpenCNC (rules 4 in use, E267 12-16, the fifth cycle's no. 3 "the slot turrets") a turret block's lines from the turret's own
/// TurretAITargetChooserData (TurretAIData; each read under rules 4 only: lines of a block, no module more, so rules 3's objects are
/// as they were): RA3AcquireDynamicOutOfRange (CanAcquireDynamicIfAssignedOutOfRange, the XSD's default false; 35 turret slots of
/// the SDK's data have it, rd/survey_dynoor_ra3.txt), RA3ActiveWhenPerformingSpecialAbility (default false; the Aircraft Carrier's
/// alone), RA3TurretIdleScanDelay (IdleScanDelay in seconds, the default 0.8 as the unit's), RA3TurretVisionMultiplier
/// (max(1, each ObjectVisionRange's Range), as the unit's RA3VisionScanMultiplier; written above 1 only. Audit rule 4: the data's
/// one turret chooser with an ObjectVisionRange is JapanBaseDefense's, Range 100, and it has no
/// CanAcquireDynamicIfAssignedOutOfRange: no reader of it today). No chooser: no line (TurretAIData's -1: no look of its own).
/// Not inlined (Importer::object's frame)
#if defined(_MSC_VER)
__declspec(noinline)
#endif
static void ra3TurretChooserLines(std::string &turret, const TokenObject &chooser)
{
	if (!chooser.valid())
		return;
	if (chooser.getBool("CanAcquireDynamicIfAssignedOutOfRange"))
		turret += "      RA3AcquireDynamicOutOfRange = Yes\n";
	if (chooser.getBool("ActiveWhenPerformingSpecialAbility"))
		turret += "      RA3ActiveWhenPerformingSpecialAbility = Yes\n";
	turret += "      RA3TurretIdleScanDelay = " + num(chooser.getFloat("IdleScanDelay", 0.8f)) + "\n";
	float multiple = 1.0f;
	for (const TokenObject &r : chooser.list("ObjectVisionRange"))
		multiple = std::max(multiple, r.getFloat("Range", 1.0f));
	if (multiple > 1.0f)
		turret += "      RA3TurretVisionMultiplier = " + num(multiple) + "\n";
}

/// OpenCNC (rules 4 in use, E254 12-14, TURRET_ARC_PICK: R51E-84, 80E250 reads the turret chooser's +0x2A CanPickTargetsOutOfTurretAngle, E2;
/// the XSD's default false, the data sets it nowhere) a turret block's RA3CanPickTargetsOutOfTurretAngle line (TurretAIData m_ra3PickOutOfArc)
#if defined(_MSC_VER)
__declspec(noinline)
#endif
static void ra3ChooserArcLine(std::string &turret, const TokenObject &ts, Importer *imp = nullptr)
{
	if (currentGame() != Game::RedAlert3 && currentGame() != Game::Uprising)
		return;
	const TokenObject chooser = ts.object("TurretAITargetChooserData");
	if (chooser.valid() && chooser.getBool("CanPickTargetsOutOfTurretAngle"))
		turret += "      RA3CanPickTargetsOutOfTurretAngle = Yes\n";
	ra3TurretChooserLines(turret, chooser);	// (E267 12-16)
	if (imp)
		imp->ra3EmitTurretExtraChooserLines(turret, ts);
}

static bool rauMultiTurretSlotsOn()
{
	if (currentGame() != Game::Uprising)
		return false;
	const char *compatOld = GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD");
	const char *multiOld = GGC_LOGIC_ENV("GGC_RAU_MULTITURRET_OLD");
	return !(compatOld && compatOld[0] == '1') && !(multiOld && multiOld[0] == '1');
}

#if defined(_MSC_VER)
__declspec(noinline)
#endif
static void rauTurretSlotLines(std::string &block, uint32_t slotId, const std::vector<TokenObject> &weaponSetUpdates)
{
	if (currentGame() != Game::Uprising)
		return;
	const char *compatOld = GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD");
	const char *arcOld = GGC_LOGIC_ENV("GGC_RAU_TURRET_ARC_FORCE_OLD");
	if ((compatOld && compatOld[0] == '1') || (arcOld && arcOld[0] == '1'))
		return;
	TokenObject targetSlot;
	for (const TokenObject &m : weaponSetUpdates)
		for (const char *slotKind : {"WeaponSlotTurret", "WeaponSlotHierarchicalTurret"})
			for (const TokenObject &slot : m.list(slotKind))
				if (!targetSlot.valid() && slot.getU32("ID") == slotId)
					targetSlot = slot;
	if (!targetSlot.valid())
		return;
	if (targetSlot.has("ForceRotateObjectToMaintainFiringArc") && !targetSlot.getBool("ForceRotateObjectToMaintainFiringArc", true))
		block += "      RA3ForceRotateObjectToMaintainFiringArc = No\n";
	if (rauMultiTurretSlotsOn())
		return;
	std::vector<uint32_t> myTemplates;
	for (const TokenObject &w : targetSlot.list("Weapon"))
		if (const uint32_t tid = w.getU32("Template"))
			myTemplates.push_back(tid);
	if (myTemplates.empty())
		return;
	struct Arc { float nat, cw, acw; };
	std::vector<Arc> twinArcs;
	for (const TokenObject &m : weaponSetUpdates)
		for (const char *slotKind : {"WeaponSlotTurret", "WeaponSlotHierarchicalTurret"})
			for (const TokenObject &slot : m.list(slotKind))
			{
				std::vector<uint32_t> tpls;
				for (const TokenObject &w : slot.list("Weapon"))
					if (const uint32_t tid = w.getU32("Template"))
						tpls.push_back(tid);
				if (tpls == myTemplates)
				{
					const TokenObject ts = slot.object("TurretSettings");
					if (ts.valid())
						twinArcs.push_back({ts.getFloat("NaturalTurretAngle"), ts.getFloat("MaxDeflectionClockwise", kPi), ts.getFloat("MaxDeflectionAntiClockwise", kPi)});
				}
			}
	if (twinArcs.size() >= 2)
	{
		bool full360 = true;
		for (int deg = 0; deg < 360; deg += 10)
		{
			const float ang = (float)deg * kPi / 180.0f;
			bool covered = false;
			for (const Arc &a : twinArcs)
			{
				float d = ang - a.nat;
				while (d > kPi) d -= 2.0f * kPi;
				while (d <= -kPi) d += 2.0f * kPi;
				if (d >= -a.cw - 1e-3f && d <= a.acw + 1e-3f)
				{
					covered = true;
					break;
				}
			}
			if (!covered)
			{
				full360 = false;
				break;
			}
		}
		if (full360)
		{
			for (const char *key : {"      RA3MaxDeflection = ", "      NaturalTurretAngle = "})
			{
				const size_t pos = block.find(key);
				if (pos != std::string::npos)
				{
					const size_t eol = block.find('\n', pos);
					if (eol != std::string::npos)
						block.erase(pos, eol - pos + 1);
				}
			}
		}
	}
}

/// OpenCNC (rules 4 in use, E254 12-14, SLOT_TURRET_AIM) the first turret's block begun: its slot's ID noted ("M <id>", ra3SlotTurretBlocks: not
/// a slot turret) and its chooser's line (ra3ChooserArcLine). Not inlined (Importer::object's frame)
#if defined(_MSC_VER)
__declspec(noinline)
#endif
static void ra3MainTurretNote(std::string &turret, std::string &notes, uint32_t id, const TokenObject &ts, Importer *imp = nullptr)
{
	notes += "M " + std::to_string(id) + "\n";
	ra3ChooserArcLine(turret, ts, imp);
}

/// OpenCNC (rules 4 in use, E254 12-14, the fourth cycle's no. 4 SLOT_TURRET_AIM: R51-29 = R51C-29-1..4, the original's every WeaponSlotTurret
/// has its own TurretAI, E1 + E2; the user's decision of 12-12) after the combinations: a turret block for each later turret slot (by its first
/// weapon's place in the notes' "T" lines: the combinations in order; not the first turret's, "M"), at most two (AltTurret, RA3Turret3:
/// MAX_TURRETS 3; a fourth's noted skipped: its slot fires as before), its TurretSettings as the first turret's lines (the idle scan, the arc,
/// the pitch; not InvalidIdleScanObjectStatus nor BlindFireDistance: the data has none on a later turret slot), ControlledWeaponSlots = the
/// engine slots its weapons take in any combination, RA3SlotTurret = its slot ID (the engine makes it only under SLOT_TURRET_AIM). Template
/// data, whatever the rules (as RA3TurretWeapons). Red Alert 3, Uprising (the Giga-Fortress's nine: two). Not inlined (Importer::object's frame)
#if defined(_MSC_VER)
__declspec(noinline)
#endif
static void ra3SlotTurretBlocks(std::string &turret, const std::string &notes, const std::vector<TokenObject> &weaponSetUpdates,
	std::vector<std::string> &skipped, Importer *imp = nullptr)
{
	if (turret.empty() || (currentGame() != Game::RedAlert3 && currentGame() != Game::Uprising))
		return;
	std::string mainId;
	std::vector<std::string> ids, slotsOf;
	for (size_t p = 0; p < notes.size();)
	{
		size_t q = notes.find('\n', p);
		if (q == std::string::npos)
			q = notes.size();
		const std::string l = notes.substr(p, q - p);
		p = q + 1;
		if (l.compare(0, 2, "M ") == 0)
		{
			if (mainId.empty())
				mainId = l.substr(2);
			continue;
		}
		if (l.compare(0, 2, "T ") != 0)
			continue;
		const size_t a = l.find(' ', 2);
		const size_t b = a == std::string::npos ? std::string::npos : l.find(' ', a + 1);
		if (b == std::string::npos)
			continue;
		const std::string id = l.substr(2, a - 2), slot = l.substr(a + 1, b - a - 1);
		size_t k = 0;
		while (k < ids.size() && ids[k] != id)
			++k;
		if (k == ids.size())
		{
			ids.push_back(id);
			slotsOf.push_back(" ");
		}
		if (slotsOf[k].find(" " + slot + " ") == std::string::npos)
			slotsOf[k] += slot + " ";
	}
	if (mainId.empty())
		return;
	static const char *const NAMES[] = {
		"AltTurret", "RA3Turret3", "RA3Turret4", "RA3Turret5",
		"RA3Turret6", "RA3Turret7", "RA3Turret8", "RA3Turret9"
	};
	const size_t maxExtraTurrets = rauMultiTurretSlotsOn() ? 8 : 2;
	const bool turretDataOld = GGC_LOGIC_ENV("GGC_RA3_TURRETDATA_OLD") && GGC_LOGIC_ENV("GGC_RA3_TURRETDATA_OLD")[0] == '1';
	size_t made = 0;
	for (size_t k = 0; k < ids.size(); ++k)
	{
		if (ids[k] == mainId)
			continue;
		TokenObject ts;
		for (const TokenObject &m : weaponSetUpdates)
			for (const char *slotKind : {"WeaponSlotTurret", "WeaponSlotHierarchicalTurret"})
				for (const TokenObject &slot : m.list(slotKind))
					if (!ts.valid() && std::to_string(slot.getU32("ID")) == ids[k])
						ts = slot.object("TurretSettings");
		if (!ts.valid())
			continue;
		if (made >= maxExtraTurrets)
		{
			skipped.push_back("WeaponSlotTurret " + ids[k] + "'s turret (two slot turrets already: it fires without one)");
			continue;
		}
		std::string b = std::string("    ") + NAMES[made] + "\n";
		b += "      TurretTurnRate = " + num(ts.getFloat("TurretTurnRate", 180)) + "\n";
		if (!turretDataOld)
		{
			const float scanTime = ts.getFloat("MaxIdleScanTime"), scanAngle = ts.getFloat("MaxIdleScanAngle");
			if (scanTime > 0 || scanAngle > 0)
			{
				b += "      MinIdleScanInterval = " + num(roundf(ts.getFloat("MinIdleScanTime") * 1000)) + "\n";
				b += "      MaxIdleScanInterval = " + num(roundf(scanTime * 1000)) + "\n";
				b += "      MinIdleScanAngle = " + num(ts.getFloat("MinIdleScanAngle")) + "\n";
				b += "      MaxIdleScanAngle = " + num(scanAngle) + "\n";
			}
			b += "      RA3IdleTurnRateModifier = " + num(ts.getFloat("IdleTurnRateModifier", 0.5f)) + "\n";
			const float natural = ts.getFloat("NaturalTurretAngle");
			if (natural != 0)
				b += "      NaturalTurretAngle = " + num(natural * 180.0f / kPi) + "\n";
			const float cw = ts.getFloat("MaxDeflectionClockwise", kPi), acw = ts.getFloat("MaxDeflectionAntiClockwise", kPi);
			if (cw < kPi - 1e-4f || acw < kPi - 1e-4f)
				b += "      RA3MaxDeflection = " + num(cw * 180.0f / kPi) + " " + num(acw * 180.0f / kPi) + "\n";
			if (!ts.getBool("RecenterWhenOutOfTurnRange", true))
				b += "      RA3RecenterWhenOutOfTurnRange = No\n";
		}
		if (ts.getBool("AllowsPitch"))
		{
			b += "      AllowsPitch = Yes\n";
			b += "      TurretPitchRate = " + num(ts.getFloat("TurretPitchRate", 180)) + "\n";
			b += "      MinPhysicalPitch = " + num(ts.getFloat("MinimumPitch") * 180.0f / kPi) + "\n";
		}
		b += "      ControlledWeaponSlots =" + slotsOf[k].substr(0, slotsOf[k].size() - 1) + "\n";
		b += "      RA3SlotTurret = " + ids[k] + "\n";
		ra3ChooserArcLine(b, ts, imp);
		rauTurretSlotLines(b, (uint32_t)strtoul(ids[k].c_str(), nullptr, 10), weaponSetUpdates);
		b += "    End\n";
		turret += b;
		++made;
	}
}

/// OpenCNC (rules 4 in use, E254 12-14, the fourth cycle's no. 4 ROTATE_AIM: R46B-12 / R51C-29-5, 6D93A0 reads the chooser's +0x1E, E2 + E1)
/// the AI module's own UnitAITargetChooserData RotateToTargetWhenAiming (the XSD's default false; true: the Riptide, the infantry squads, the
/// Harbinger, ...: only the Riptide has a turret) as RA3RotateToTargetWhenAiming (AIUpdateModuleData; read under rules 4 only). STAND-IN: no
/// chooser read as false (R46B-12's "or no chooser" E1; the data's one turret object without one: AlliedSuperWeaponAdvanced). Not inlined
/// (Importer::object's frame)
#if defined(_MSC_VER)
__declspec(noinline)
#endif
static void ra3RotateAimLine(std::string &s, const TokenObject &aiModule)
{
	if (!aiModule.valid() || (currentGame() != Game::RedAlert3 && currentGame() != Game::Uprising))
		return;
	const TokenObject own = aiModule.object("UnitAITargetChooserData");
	// OpenCNC (rules 4 in use, E267 12-16, AIM_HELD_SLOT: R52A-24, 6D93A0 returns 1 without a chooser, E2; the STAND-IN above gone)
	// no chooser: RA3NoTargetChooser (AIUpdateModuleData; AIUpdateInterface::ra3RotateToTargetOn reads it under rules 4)
	if (!own.valid())
		s += "    RA3NoTargetChooser = Yes\n";
	if (own.valid() && own.getBool("RotateToTargetWhenAiming"))
		s += "    RA3RotateToTargetWhenAiming = Yes\n";
}

/// OpenCNC (rules 4, E213 12-08, the 12-07 order's 9-4: OCP1-2; 7CFE10 / 744BA0 / 6FAF10, E1) a FALL_TO_GROUND object a CreateObject of an
/// earlier importer named only (ra3Fallers; not in this importer's `flung`: the rising balloon JapanRisingBalloon of OCL_JapanRisingBalloon,
/// RA3OrdersR4Only, defined last by RA3Game's prepareMap): RA3FlungUpdate with its locomotor's step (ra3FallStepLines), so that
/// ra3GiveOrders takes it by the step (its TakeOffAndLandingSpeed -1: up 1 a frame) instead of our locomotor's move to the ground. Not
/// written without a step (it would be the straight fall). Red Alert 3, Uprising, a rules-4 game (ImportOptions::ra3Rules4: an update module
/// more changes the update heap's shape, rules 3's CRC; this import is prepareMap's, after the rules are set); nothing with
/// GGC_RA3_HEIGHT_DIE_OLD=1 (the HEAD's: no
/// such module, our locomotor takes it down). Not inlined (Importer::object's frame)
#if defined(_MSC_VER)
__declspec(noinline)
#endif
void Importer::ra3LateFallerModule(std::string &behaviors, const TokenObject &t, uint32_t id)
{
	if (!opt.ra3Rules4)
		return;
	std::string step;
	ra3FallStepLines(step, t, id);
	if (!step.empty())
		behaviors += "  Behavior = RA3FlungUpdate ModuleTag_RA3Flung\n" + step + "  End\n";
}

/// OpenCNC (E243 12-13, the third cycle's group 2 no. 16 V1 CREATE_FX: the playtest 12-09 issue 43; FXListBehavior's Event Index onCreate,
/// 2 in the XSD's order (onDeath 0, onDamaged 1, onCreate 2), E2 data: the time bomb's seeds' FX_TimeBombChrono, the Final Squadron's and
/// the vacuum implosion bomb's seeds' flares, the satellite sweep's grid...) the object's onCreate effects as "UnitSpecificFX
/// RA3CreateFX<n> = <the FXList>" (n from 1, in the modules' order): not a module (the update heap as it is); its drawable plays them
/// once (Drawable.cpp ra3PlayCreateFX: rules 4 only). Written whatever the rules: the protocols' seeds are imported before a game's
/// rules are known (E213's note), and the line does nothing by itself. Nothing with GGC_RA3_CREATE_FX_OLD=1 (the HEAD's: Index 0
/// only). Not inlined (Importer::object's frame)
#if defined(_MSC_VER)
__declspec(noinline)
#endif
void Importer::ra3CreateFXBlock(std::string &s, const TokenObject &t)
{
	if (GGC_LOGIC_ENV("GGC_RA3_CREATE_FX_OLD") && GGC_LOGIC_ENV("GGC_RA3_CREATE_FX_OLD")[0] == '1')
		return;
	const int ON_CREATE = 2;
	std::string lines;
	unsigned n = 0;
	for (const TokenObject &m : t.list("Behaviors"))
	{
		if (!m.isType("FXListBehavior"))
			continue;
		for (const TokenObject &ev : m.list("Event"))
		{
			const Asset *fx = ev.getInt("Index") == ON_CREATE ? ref(ev, "FX", "FXList") : nullptr;
			if (fx)
				lines += "    RA3CreateFX" + std::to_string(++n) + " = " + fxList(*fx) + "\n";
		}
	}
	if (!lines.empty())
		s += "  UnitSpecificFX\n" + lines + "  End\n";
}

/// OpenCNC (rules 4, E266 12-16, the fifth cycle's no. 2: GARRISON_PARKED; R52TA-9, E2: 71F570 reads KindOf 251 of the container's owner)
/// "RA3KindOfExtra"'s AIRCRAFT_TRANSPORT_ONLY_GARRISONABLE_WHILE_PARKED (ThingTemplate::RA3KindOfExtra; the data: AlliedBomberAircraft
/// alone; CAMP_AlliedBomberAircraft_Infantry_1 / _2 take it off, "-AIRCRAFT_TRANSPORT_ONLY_GARRISONABLE_WHILE_PARKED"). Written whatever
/// the rules (a name: its one reader, OpenContain::isValidContainerFor, has the gate). Not inlined (Importer::object's frame)
#if defined(_MSC_VER)
__declspec(noinline)
#endif
static void ra3KindExtraParked(std::string &extra, bool has)
{
	if (has)
		extra += " AIRCRAFT_TRANSPORT_ONLY_GARRISONABLE_WHILE_PARKED";
}

std::string Importer::object(const Asset &go, BinaryObjectItem *binOut)
{
	const TokenObject t = TokenObject::root(go);
	const std::string id = go.instanceName();
	done.insert("O:" + id);
	const SkippedOwner owner(res, objectName(id));
	std::string s = binOut ? std::string() : ("Object " + objectName(id) + "\n");
	if (binOut)
		binOut->name = objectName(id);
	// the name the game shows: Red Alert 3's and Uprising's string file has NAME:<object> (GameText adds it); (0.4) the
	// other games' objects name their own label (DisplayName: Command & Conquer 3's Name:GDIPredatorTank), and a
	// label without text is left out (the engine does not accept it)
	std::string label = "NAME:" + id;
	if (currentGame() != Game::RedAlert3 && currentGame() != Game::Uprising)
	{
		const std::string own = t.getString("DisplayName");
		if (!own.empty())
			label = own;
	}
	else
	{
		// (R11.1, the user's issue 30) Red Alert 3's objects name their label too, and it is often another's: an object's
		// copy (the Riptide ACV the war factory makes, AlliedAntiInfantryVehicle_Ground: Name:AlliedAntiInfantryVehicle;
		// the naval MCVs and ore collectors), the tech buildings (OilDerrick: Name:TechBuildingOilDerrick), the ore nodes,
		// the walls, the civilian buildings; the Mecha Tengu's (Name:JapanAntiInfantryVehicle_ground) is its land form's.
		// NAME:<object> when it names none, or one without text
		const std::string own = t.getString("DisplayName");
		if (!own.empty() && (!opt.hasText || opt.hasText(own.c_str())))
			label = own;
	}
	if (!opt.hasText || opt.hasText(label.c_str()))
	{
		if (binOut)
			binOut->displayNameLabel = label;
		else
			s += "  DisplayName = " + label + "\n";
	}
	else
		res.notes.push_back(id + ": its name " + label + " has no text (no DisplayName)");

	// --- draw & sounds ---
	if (binOut)
	{
		collectModelDraws(t, binOut->draws);
		if (binOut->draws.empty())
			res.notes.push_back(id + ": no draw module with model states (imported without one: not drawn)");
		collectSounds(t, *binOut);
	}
	else
	{
		const std::string draw = modelDraw(t);
		if (draw.empty())
			res.notes.push_back(id + ": no draw module with model states (imported without one: not drawn)");
		s += draw;
		s += sounds(t);
	}

	// --- KindOf ---
	bool vehicle = false, infantry = false, structure = false;
	std::string kinds = kindOf(t, &vehicle, &infantry, &structure);
	// (R6.1) an ore mine is the engine's supply source, a refinery (a dock without one) its supply center
	{
		bool oreNode = false, dock = false;
		for (const TokenObject &m : t.list("Behaviors"))
		{
			oreNode |= m.isType("OreNode");
			dock |= m.isType("QueueDock");
		}
		if (oreNode)
			kinds += std::string(kinds.empty() ? "" : " ") + "SUPPLY_SOURCE";
		else if (dock)
			kinds += std::string(kinds.empty() ? "" : " ") + "CASH_GENERATOR";
	}
	// (R6.6) an aircraft that keeps no parking space (JetAIUpdate without KeepsParkingSpaceWhenAirborne: the Twinblade,
	// the Kirov, the Cryocopter) comes out at the airfield's helipad and lands there for nothing
	for (const TokenObject &a : modules(t, "AI"))
		if ((a.isType("JetAIUpdate") || transportHelicopterAI(a)) && !a.getBool("KeepsParkingSpaceWhenAirborne"))
			kinds += std::string(kinds.empty() ? "" : " ") + "PRODUCED_AT_HELIPAD";
	// (1.3.1) a squad (Command & Conquer 3, Kane's Wrath) is the engine's mob nexus (nobody sees it; it is what is
	// selected and given orders); its members are ignored by the GUI
	if (hasHordeMembers(t))
		kinds += std::string(kinds.empty() ? "" : " ") + "MOB_NEXUS";
	const bool hordeMember = hordeMembers(opt).count(go.instanceId) != 0;
	if (hordeMember)
		kinds += std::string(kinds.empty() ? "" : " ") + "IGNORED_IN_GUI";
	int crusherLevel = 0, crushableLevel = 127;
	bool wroteCrushDelay = false, wroteCrushDir = false;
	std::unique_ptr<ExperienceLevelData[]> levels(new ExperienceLevelData[4]());
	if (binOut)
	{
		collectObjectHeaderAndCrush(go, t, vehicle, infantry, structure, kinds, crusherLevel, crushableLevel,
			wroteCrushDelay, wroteCrushDir, levels.get(), *binOut);
		collectCommandSetAndBuildability(t, *binOut);
		collectPrereqsVisionArmor(t, *binOut);
	}
	else
	{
	if (!kinds.empty())
		s += "  KindOf = " + kinds + "\n";
	s += ra3KindOfLine(t);	// (base package 2a M-09) every KindOf, the data's names
	// (the engine has no "UNIT" sorting: everything else is filed as man-made). (2026-10-28) A tree (Red Alert 3's
	// KindOf CAN_TOPPLE, which the engine has not got) is filed as SHRUBBERY: what the Mirage tank looks for to look
	// like (RA3DisguiseUpdate). The sorting is only the WorldBuilder's otherwise
	const bool tree = !structure && hasKindOf(t, "CAN_TOPPLE");
	s += std::string("  EditorSorting = ") + (structure ? "STRUCTURE" : infantry ? "INFANTRY" : vehicle ? "VEHICLE" : tree ? "SHRUBBERY" : "MISC_MAN_MADE") + "\n";
	// (R5.6) crushing: CrusherInfo's levels; a crusher crushes what has a lower crushable level (the engine's rule too);
	// 127, the default, is never crushed. (R5.10) The levels while in some model conditions (ExtraCrushLevels: the King
	// Oni charging, a tank buster in its hole): RA3ExtraCrushLevels
	{
		const TokenObject ci = t.object("CrusherInfo");
		auto level = [&](const char *field, int fallback)
		{
			const uint32_t off = ci.valid() ? ci.offset(field) : 0;
			return off ? (int)(int8_t)ci.asset()->data[off] : fallback;
		};
		crusherLevel = std::max(0, level("CrusherLevel", 0));
		crushableLevel = std::max(0, level("CrushableLevel", 127));
		s += "  CrusherLevel = " + std::to_string(crusherLevel) + "\n";
		s += "  CrushableLevel = " + std::to_string(crushableLevel) + "\n";
		// (round 24 C 24.6.2, the crush ally rule: 7A34E0 / 78E220) CrushAllies, CrushWhileStationary, MinCrushVelocityPercent
		if (ci.valid())
		{
			if (ci.getBool("CrushAllies", false))
				s += "  RA3CrushAllies = Yes\n";
			// (round 25 C c1, round 26 C 8 (c)) its CrushWeapon (7A3AD0 / 7A34E0 fire it at the victim)
			if (const Asset *cw = ref(ci, "CrushWeapon", "WeaponTemplate"))
				s += "  RA3CrushWeapon = " + weapon(*cw) + "\n";
			if (ci.getBool("CrushWhileStationary", false))
				s += "  RA3CrushWhileStationary = Yes\n";
			if (ci.has("MinCrushVelocityPercent"))
				s += "  RA3MinCrushVelocity = " + num(ci.getFloat("MinCrushVelocityPercent", 0.01f)) + "\n";
			rauCrusherInfoExtraLines(s, ci, wroteCrushDelay, wroteCrushDir);
		}
		const char *crushSchemaOld = GGC_LOGIC_ENV("GGC_RAU_CRUSH_SCHEMA_OLD");
		const bool rauCrushSchema = !(crushSchemaOld && crushSchemaOld[0] == '1');
		for (const TokenObject &ex : ci.valid() ? ci.list("ExtraCrushLevels") : std::vector<TokenObject>())
		{
			auto exLevel = [&](const char *field, int fallback)
			{
				const uint32_t off = ex.offset(field);
				return off ? (int)(int8_t)ex.asset()->data[off] : fallback;
			};
			std::string conditions;
			if (ex.has("ModelConditionMatch"))
			{
				static const uint32_t FLAGS = hash("ModelConditionBitFlags");
				if (ex.fieldType("ModelConditionMatch") == FLAGS)
				{
					const std::vector<uint32_t> set = ex.getFlags("ModelConditionMatch", ModelConditionWords);
					for (const EnumName *e = ModelConditionNames; e->name; ++e)
						if (flagSet(set, e->value) && (!opt.knowsModelCondition || opt.knowsModelCondition(e->name)))
						{
							conditions += std::string(" ") + e->name;
							if (!rauCrushSchema)
								break;
						}
				}
				else if (const char *match = enumName(ModelConditionNames, (int)ex.getU32("ModelConditionMatch")))
				{
					if (!opt.knowsModelCondition || opt.knowsModelCondition(match))
						conditions = std::string(" ") + match;
				}
			}
			std::string filterSuffix;
			if (rauCrushSchema)
			{
				const TokenObject exf = ex.object("ObjectFilter");
				if (exf.valid())
					filterSuffix = " | " + objectFilter(exf);
			}
			if (!conditions.empty() || !filterSuffix.empty())
				s += "  RA3ExtraCrushLevels = " + std::to_string(std::max(0, exLevel("CrusherLevel", crusherLevel))) + " " +
				     std::to_string(std::max(0, exLevel("CrushableLevel", crushableLevel))) + conditions + filterSuffix + "\n";
		}
	}
	s += "  BuildTime = " + num(t.getFloat("BuildTime", 1)) + "\n";
	// (rules 4, XSD fixes package 1, M-01 / M-08) MaxSimultaneousOfType (the commandos, the six superweapons, the Japanese
	// superweapons' two cores: 1) and RefundValue (the refineries 500 / 300 / 550, the Soviet bunker 250) as keys of Red Alert
	// 3's own: the engine's MaxSimultaneousOfType / RefundValue stay unwritten, so rules 3 is as before; Player::canBuildMoreOfType
	// and RA3StructureSellUpdate read them under rules 4. Both SageUnsignedShort: the value's low 16 bits
	if (currentGame() == Game::RedAlert3 || currentGame() == Game::Uprising)
	{
		auto u16 = [&](const char *field) -> uint32_t
		{
			const uint32_t off = t.offset(field);
			const Asset *a = t.asset();
			return off && a && a->data && off + 2 <= a->size ? (uint32_t)a->data[off] | ((uint32_t)a->data[off + 1] << 8) : 0;
		};
		if (const uint32_t most = u16("MaxSimultaneousOfType"))
			s += "  RA3MaxSimultaneousOfType = " + std::to_string(most) + "\n";
		if (const uint32_t refund = u16("RefundValue"))
			s += "  RA3RefundValue = " + std::to_string(refund) + "\n";
		// (rules 4, E148 12-04, GOA-1: the GameObject's JustBuiltTime, layout 0x68; 7DF760 / 7BA770 E1 + E2) a new unit's HELD at its
		// exit; written when given (the engine's ProductionUpdate reads it under rules 4)
		if (t.getFloat("JustBuiltTime") > 0.0f)
			s += "  RA3JustBuiltTime = " + num(t.getFloat("JustBuiltTime")) + "\n";
		ra3StoreTemplateID(s, t);	// (rules 4, E241 12-13, BOMBARD_PLAYER_STORE) a StoreTemplateIDBehavior: RA3StoreTemplateID (not inlined)
		// (rules 4, base package 2a M-45; R34-11, E2: 7E43F0) EquivalentTo (GameObject weak references): what it counts as
		// (ThingTemplate::isEquivalentTo under rules 4: the naval / ground variants, the Japanese superweapons' cores, the beacons)
		std::string equivalent;
		for (uint32_t id : t.ids("EquivalentTo"))
			if (const Asset *g = opt.find ? opt.find("GameObject", id) : nullptr)
				equivalent += " " + objectName(g->instanceName());
		if (!equivalent.empty())
			s += "  RA3EquivalentTo =" + equivalent + "\n";
	}
	// (R10.10) the angle it is placed at (the construction yard 315 degrees, the barracks and the airfield 225: the
	// buildings stand at 45 degrees to the view); the field is in radians, the engine's INI in degrees
	if (t.has("PlacementViewAngle"))
		s += "  PlacementViewAngle = " + num(t.getFloat("PlacementViewAngle") * 180.0f / kPi) + "\n";
	// (R7.6) what the interface shows of it: the build queue it is made in (its page), its button's and portrait's
	// images (weak references to PackedTextureImages: their names' hashes)
	{
		const char *queue = enumName(ProductionQueueTypeNames, t.getInt("ProductionQueueType", -1));
		if (queue && strcmp(queue, "INVALID") != 0)
			s += std::string("  RA3QueueType = ") + queue + "\n";
		auto image = [&](const char *field, const char *key)
		{
			const uint32_t hash = t.has(field) ? t.getU32(field) : 0;
			const Asset *a = hash && opt.find ? opt.find("PackedTextureImage", hash) : nullptr;
			if (a)
				s += std::string("  ") + key + " = " + a->instanceName() + "\n";
		};
		image("ButtonImage", "RA3ButtonImage");
		image("SelectPortrait", "RA3Portrait");
		// (R11.3) its place among the kinds selected together (the selection panel's subgroups: the lower first)
		if (t.has("SubGroupPriority"))
			s += "  RA3SubGroupPriority = " + std::to_string(t.getInt("SubGroupPriority", 500)) + "\n";
		// (rules 4, M3 commit D; IDA round 20 A 20.2.3, E2: 4B0350 -> +0x12C) its PathPriority: 786210's a6 / a7 (the larger
		// goes on); the XSD's default 25, BaseVehicle.xml 30
		if (t.has("PathPriority"))
			s += "  RA3PathPriority = " + std::to_string(t.getInt("PathPriority", 25)) + "\n";
		ra3EmitCategoryLines(s, t);
		// (rules 4, M3) the KindOfs the engine has not got that the pushing reads (786210, 7B78D0, 796AA0, 68BCB0);
		// (2026-11-04) and the two the map's start reads (616390: OPTIMIZED_PROP, OPTIMIZED_SOUND are no objects)
		{
			std::string extra;
			for (const char *k : { "MOVE_FOR_NOONE", "PATH_THROUGH_INFANTRY", "HORDE", "PATH_THROUGH_EACH_OTHER", "OPTIMIZED_PROP",
			                       "OPTIMIZED_SOUND",
			                       // (bridges, commit 4) the three 7D1030 reads (a bridge breaking under it)
			                       "COMMANDO", "CAN_PLACE_CHARGE", "SNIPER",
			                       // (round 24 C 24.6.2) the two 7A34E0's ally rule reads
			                       "CRUSHABLE_OBSTACLE", "CRUSHABLE_BUILDING",
			                       // (round 25 C c1) 7A3AD0's: a simple prop dies without the crush weapon
			                       "SIMPLE_OBJECT_PROP",
			                       // (push E, round 26 A 26.1.1 / 26.1.2) the six 6A8EB0 reads (a structure's cells)
			                       "WALL_PIECE", "CLASSIFY_ENTIRE_FOOTPRINT", "SCALEABLE_WALL", "CAN_BUILD_ON_WATER",
			                       "CAN_BUILD_ON_DEEP_WATER", "DO_NOT_CLASSIFY",
			                       // (r28 B 8.10) 713950 item 4: WALL_PIECE's fellow wall kind (no Red Alert 3 object has it)
			                       "WALL_HUB",
			                       // (P-D R32-30) the bridge's query (7D1030) takes a collapse debris (BaseCollapsingObject)
			                       "DEBRIS",
			                       // (S-C1) 7F6DB0's: an engineer waits before it takes an enemy building
			                       "CAN_CAPTURE",
			                       // (the exit package, R37-26') 7B6A00's gate (QueueProductionExitUpdate): no exit path while busy
			                       "EXPANSION_UNIT",
			                       // (the miner package 2, M2) 696E40: a miner leaving its factory passes its structure cells
			                       "ORE_NODE",
			                       // (the pad package, R38-11 (3)) 6F48F0 / 723F50's: the player's aircraft against its airfields' spots
			                       "LIMITED_PRODUCTION_AIRCRAFT",
			                       "PATH_THROUGH_ENEMY_VEHICLES" })
				if (hasKindOf(t, k))
					extra += std::string(" ") + k;
			ra3KindExtraParked(extra, hasKindOf(t, "AIRCRAFT_TRANSPORT_ONLY_GARRISONABLE_WHILE_PARKED"));	// (E266 12-16, GARRISON_PARKED)
			if (!extra.empty())
				s += "  RA3KindOfExtra =" + extra + "\n";
		}
		// (R11.3) its unit profile (UnitIntro, a reference to the asset): the movie (Video, a weak reference to a
		// VideoEventList: Red Alert 3's 64 are each one movie of that name, Data\Movies\<name>.vp6) and its sound
		// (Audio, an AudioEvent)
		const Asset *intro = t.has("UnitIntro") ? t.getRef("UnitIntro") : nullptr;
		if (intro && !intro->data && opt.find)
			intro = opt.find("UnitIntro", intro->instanceId);
		if (intro && intro->data)
		{
			const TokenObject u = TokenObject::root(*intro);
			const uint32_t video = u.getId("Video");
			const Asset *list = video && opt.find ? opt.find("VideoEventList", video) : nullptr;
			const Asset *audio = u.getRef("Audio");
			if (list)
			{
				s += std::string("  RA3UnitIntroVideo = ") + list->instanceName() + "\n";
				if (audio)
					s += std::string("  RA3UnitIntroAudio = ") + audio->instanceName() + "\n";
			}
		}
		// how it shows on the radar (RadarPriorityType: NOT_ON_RADAR -2, INVALID -1, STRUCTURE 0, UNIT 1, COMMANDO 2;
		// the engine has no commandos' own: as units)
		switch (t.getInt("RadarPriority", -1))
		{
			case -2: s += "  RadarPriority = NOT_ON_RADAR\n"; break;
			case 0: s += "  RadarPriority = STRUCTURE\n"; break;
			case 1:
			case 2: s += "  RadarPriority = UNIT\n"; break;
			default: break;
		}
	}
	// (R5.8) the slots it takes in a transport (infantry 1, vehicles 5; 0: none takes it)
	// (an unsigned byte)
	if (const uint32_t off = t.offset("TransportSlotCount"))
		s += "  TransportSlotCount = " + std::to_string((int)go.data[off]) + "\n";
	// (R5.7) veterancy: the ExperienceLevelTemplates naming this object (Rank 1..4: the engine's REGULAR..HEROIC): the
	// experience to reach each level, what killing it at each level is worth; and what each level brings (its
	// upgrades and attribute modifiers: RA3AttributeModifierPool, LevelModifier / LevelUpgrade)
	bool hasLevels = false;
	if (opt.all)
		for (const Asset *el : opt.all("ExperienceLevelTemplate"))
		{
			ExperienceLevelData d;
			if (!el || !readExperienceLevel(*el, d) || d.rank < 1 || d.rank > 4)
				continue;
			if (std::find(d.targets.begin(), d.targets.end(), go.instanceId) == d.targets.end())
				continue;
			levels[d.rank - 1] = d;
			hasLevels = true;
		}
	if (hasLevels)
	{
		std::string value, required;
		for (int i = 0; i < 4; ++i)
		{
			value += " " + std::to_string(levels[i].experienceAward);
			required += " " + std::to_string(i == 0 ? 0 : levels[i].requiredExperience);
		}
		s += "  ExperienceValue =" + value + "\n";
		s += "  ExperienceRequired =" + required + "\n";
		s += std::string("  IsTrainable = ") + (t.getBool("IsTrainable", true) ? "Yes" : "No") + "\n";
		// (rules 4, E109 11-30, XP-1) how many levels it has from Rank 1 on (1 or 4 in the data): the original's level
		// check (6DCD20) stops where there is no next level, so an object with Rank 1 alone stays at Rank 1; read under
		// rules 4 only (ExperienceTracker, GGC_RA3_VET_MISSING_RANK_OLD). The missing levels' ExperienceRequired /
		// ExperienceValue above stay as they were (rules 3)
		int ranks = 0;
		while (ranks < 4 && levels[ranks].rank == ranks + 1)
			++ranks;
		if (ranks > 0)
			s += "  RA3ExperienceLevels = " + std::to_string(ranks) + "\n";
		// (rules 4, E151 12-05, XP-4; 7437E0, E1) the experience it is born with: its Rank 1's RequiredExperience (1 in the data);
		// read under rules 4 only (ExperienceTracker, GGC_RA3_VET_FLOAT_XP_OLD)
		if (levels[0].rank == 1)
			s += "  RA3StartExperience = " + std::to_string(levels[0].requiredExperience) + "\n";
	}
	const TokenObject resInfo = t.object("ObjectResourceInfo");
	if (resInfo.valid())
	{
		const std::vector<TokenObject> costs = resInfo.list("BuildCost");
		if (!costs.empty())
			s += "  BuildCost = " + num(costs[0].getNumber("Amount")) + "\n";
	}
	// (0.4) Command & Conquer 3's and Kane's Wrath's cost is the object's own field
	else if (t.has("BuildCost"))
		s += "  BuildCost = " + num(t.getNumber("BuildCost")) + "\n";
	// (R6.3) what it can make (its LogicCommandSet: the engine's CommandSet)
	if (const uint32_t setId = refId(t, "CommandSet", "LogicCommandSet"))
		if (const Asset *cs = opt.find ? opt.find("LogicCommandSet", setId) : nullptr)
		{
			const std::string set = commandSet(*cs);
			if (!set.empty())
				s += "  CommandSet = " + set + "\n";
			// (R6.4) a construction yard: its queues (the Types of its ProductionUpdates), one building at a time in each
			if (constructionSets.count(set))
			{
				std::string queues;
				for (const TokenObject &m : t.list("Behaviors"))
					if (m.isType("ProductionUpdate"))
						if (const char *q = enumName(ProductionQueueTypeNames, m.getInt("Type", -1)))
							if (strcmp(q, "INVALID") != 0)
								queues += std::string(" ") + q;
				s += "  Behavior = RA3ConstructionQueue ModuleTag_RA3Construction\n    Queues =" +
				                   (queues.empty() ? std::string(" MAIN_STRUCTURE") : queues) + "\n  End\n";
			}
		}
	// (R6.4) a building: what it is when it is put down, the queue that builds it, where it lets its player build
	// (ProjectedBuildabilityInfo: Radius, RadiusY, BuildPlacementTypes, AllowedObjectFilter)
	{
		const char *placement = enumName(BuildPlacementTypeNames, t.getInt("BuildPlacementTypeFlag", 0));
		const char *queue = enumName(ProductionQueueTypeNames, t.getInt("ProductionQueueType", -1));
		std::string areas;
		for (const TokenObject &b : t.list("ProjectedBuildabilityInfo"))
		{
			const float rx = b.getFloat("Radius"), ry = b.has("RadiusY") ? b.getFloat("RadiusY") : rx;
			std::string types;
			const std::vector<uint32_t> flags = b.getFlags("BuildPlacementTypes", BuildPlacementTypeFlagsWords);
			for (const EnumName *e = BuildPlacementTypeFlagsNames; e->name; ++e)
				if (e->value > 0 && flagSet(flags, e->value))
					types += std::string(" ") + e->name;
			if (types.empty() || rx <= 0)
				continue;
			// (test8) which objects the area takes: as the original's filters (IDA round 5, 4.1) -- the objects named by
			// IncludeThing pass, then ExcludeThing refuses, then Rule judges the kinds: ALL lets the rest through, ANY and
			// NONE need kinds the filter lists (none here), so only the named ones pass. The yards' second area (Rule NONE,
			// the naval yards named) takes only the naval yards. Was: NONE read as EXCEPT, so that area took every other
			// building out to 600 and refused the naval yards.
			std::string restriction;
			const TokenObject f = b.object("AllowedObjectFilter");
			if (f.valid())
			{
				const int rule = f.getInt("Rule", 3);   // (ObjectFilterRule: UNPARSED, ALL, ANY, NONE)
				std::string named[2];
				const char *lists[2] = {"IncludeThing", "ExcludeThing"};
				for (int k = 0; k < 2; ++k)
					for (uint32_t off : f.valueList(lists[k]))
					{
						const Asset *a = f.asset()->reference(off);
						if (!a && opt.find)
							a = opt.find("GameObject", f.u32At(off));
						if (a)
							named[k] += std::string(" ") + objectName(a->instanceName());
					}
				// (GGC_RA3_NAVALAREA_OLD=1: as before)
				const bool navalOld = GGC_LOGIC_ENV("GGC_RA3_NAVALAREA_OLD") && GGC_LOGIC_ENV("GGC_RA3_NAVALAREA_OLD")[0] == '1';
				if (navalOld)
					restriction = named[0].empty() ? std::string() : (rule == 2 ? " ONLY" : " EXCEPT") + named[0];
				else if (rule != 1)
					restriction = " ONLY" + named[0];
				else if (!named[1].empty())
					restriction = " EXCEPT" + named[1];
			}
			// (IDA round 12) AllowedBuildabilityHeightVariation (50 unless given; the yards' naval area -1: no limit): written
			// when not 50
			const float heightVariation = b.getFloat("AllowedBuildabilityHeightVariation", 50.0f);
			const std::string height = heightVariation != 50.0f ? " HEIGHT " + num(heightVariation) : std::string();
			areas += "    Area = " + num(rx) + " " + num(ry) + height + types + restriction + "\n";
		}
		const bool placed = placement && strcmp(placement, "INVALID") != 0;
		const bool unitPlaced = hasKindOf(t, "UNIT_BUILT_LIKE_STRUCTURE");
		if (placed || unitPlaced || !areas.empty())
		{
			s += "  Behavior = RA3Buildability ModuleTag_RA3Buildability\n";
			if (placed)
				s += std::string("    PlacementType = ") + placement + "\n";
			if (queue && strcmp(queue, "INVALID") != 0)
				s += std::string("    QueueType = ") + queue + "\n";
			// (R7.8 (2)) where it may be put down: on land (not CAN_NOT_BUILD_ON_LAND: a naval yard), on water
			// (CAN_BUILD_ON_WATER), on deep water (CAN_BUILD_ON_DEEP_WATER); BaseStructure has both water kinds, the
			// barracks and the war factories take them away
			{
				std::string on;
				if (!hasKindOf(t, "CAN_NOT_BUILD_ON_LAND"))
					on += " LAND";
				if (hasKindOf(t, "CAN_BUILD_ON_WATER"))
					on += " WATER";
				if (hasKindOf(t, "CAN_BUILD_ON_DEEP_WATER"))
					on += " DEEP_WATER";
				if (on != " LAND")
					s += "    BuildOn =" + (on.empty() ? std::string(" NOWHERE") : on) + "\n";
			}
			// (rules 4, base package 1 / M-43) StructurePlacementBehavior's RestrictedAreaShape (the refineries': a box 30 x 45, 5 high,
			// Offset 90 0 0, the ground in front of the door): RA3RestrictedArea = <type> <major> <minor> <height> <x> <y> <z>, read
			// under rules 4 only (RA3Buildability::restrictedBy)
			for (const TokenObject &bm : t.list("Behaviors"))
				if (bm.isType("StructurePlacementBehavior"))
				{
					const TokenObject sh = bm.object("RestrictedAreaShape");
					if (!sh.valid())
						continue;
					const char *type = enumName(GeometryTypeNames, sh.getInt("Type"));
					const uint32_t off = sh.offset("Offset");
					s += std::string("    RA3RestrictedArea = ") +
					     (type && !strcmp(type, "BOX") ? "BOX" : type && !strcmp(type, "CYLINDER") ? "CYLINDER" : "SPHERE") + " " +
					     num(sh.getFloat("MajorRadius", 0)) + " " + num(sh.getFloat("MinorRadius", 0)) + " " + num(sh.getFloat("Height", 0)) +
					     " " + num(off ? sh.floatAt(off) : 0.0f) + " " + num(off ? sh.floatAt(off + 4) : 0.0f) + " " +
					     num(off ? sh.floatAt(off + 8) : 0.0f) + "\n";
				}
			// (rules 4, terrain package R40C-5 / M-42; IDA round 40 4F6940 / 98C300, E1) Geometry's PlacementShape (12 of the
			// factions' buildings, all BOX: AlliedBaseDefense 15 x 15, the superweapons 60 x 45, ...): RA3PlacementShape = <type>
			// <major> <minor> <height> <x> <y> <z>, read under rules 4 only (RA3BuildGrid::footprint, GGC_RA3_PLACESHAPE_OLD)
			if (currentGame() == Game::RedAlert3 || currentGame() == Game::Uprising)
			{
				const TokenObject geo = t.object("Geometry");
				const TokenObject ps = geo.valid() ? geo.object("PlacementShape") : TokenObject();
				if (ps.valid())
				{
					const char *type = enumName(GeometryTypeNames, ps.getInt("Type"));
					const uint32_t off = ps.offset("Offset");
					s += std::string("    RA3PlacementShape = ") +
					     (type && !strcmp(type, "BOX") ? "BOX" : type && !strcmp(type, "CYLINDER") ? "CYLINDER" : "SPHERE") + " " +
					     num(ps.getFloat("MajorRadius", 0)) + " " + num(ps.getFloat("MinorRadius", 0)) + " " + num(ps.getFloat("Height", 0)) +
					     " " + num(off ? ps.floatAt(off) : 0.0f) + " " + num(off ? ps.floatAt(off + 4) : 0.0f) + " " +
					     num(off ? ps.floatAt(off + 8) : 0.0f) + "\n";
				}
			}
			s += areas + "  End\n";
		}
	}
	// (R6.3) what the player must have to make it (GameDependency): every RequiredObject (each a line of its own: all
	// of them), any one of an ObjectFilter's things (one line: any), every NeededUpgrade (a player upgrade:
	// "Upgrade =", an OpenCNC prerequisite)
	{
		const TokenObject dep = t.object("GameDependency");
		std::string pre;
		if (dep.valid())
		{
			for (const uint32_t off : dep.valueList("RequiredObject"))
				if (const Asset *o = opt.find ? opt.find("GameObject", dep.u32At(off)) : nullptr)
					pre += "    Object = " + objectName(o->instanceName()) + "\n";
			const TokenObject filter = dep.object("ObjectFilter");
			if (filter.valid())
			{
				std::string any;
				for (const uint32_t off : filter.valueList("IncludeThing"))
					if (const Asset *o = opt.find ? opt.find("GameObject", filter.u32At(off)) : nullptr)
						any += " " + objectName(o->instanceName());
				if (!any.empty())
					pre += "    RA3AnyObject =" + any + "\n";	// (GD-1) as "Object =", counted its own way (ThingTemplate.cpp)
				// OpenCNC (rules 4, E91 11-29, GD-6 / R42C-13; 4DB800, E1) and the filter as a whole when the original asks it (Rule ALL or
				// ANY, or NONE with an Include or an IncludeThing; else it passes): RA3DepObjectFilter, read under rules 4 instead of
				// counting the things (ProductionPrerequisite; GGC_RA3_DEP_OBJFILTER_OLD=1: not read). Red Alert 3 and Uprising
				if (currentGame() == Game::RedAlert3 || currentGame() == Game::Uprising)
				{
					const int rule = filter.has("Rule") ? filter.getInt("Rule", 3) : 3;
					bool included = !filter.valueList("IncludeThing").empty();
					for (const uint32_t w : filter.getFlags("Include", KindOfWords))
						included = included || w != 0;
					if (rule == 1 || rule == 2 || (rule == 3 && included))
						pre += "    RA3DepObjectFilter = " + objectFilter(filter) + "\n";
				}
			}
			for (const uint32_t off : dep.valueList("NeededUpgrade"))
				pre += "    Upgrade = " + upgrade(dep.u32At(off)) + "\n";
			// OpenCNC (rules 4, MC-1 GD-8; 4D7CC0, E2) every ForbiddenUpgrade (the data has none; before, only noted as skipped):
			// RA3ForbiddenUpgrade, read only under rules 4 (ProductionPrerequisite; GGC_RA3_DEP_FORBIDMC_OLD=1: not)
			for (const uint32_t off : dep.valueList("ForbiddenUpgrade"))
				pre += "    RA3ForbiddenUpgrade = " + upgrade(dep.u32At(off)) + "\n";
			appendObjectDepConditions(pre, dep);
		}
		if (!pre.empty())
			s += "  Prerequisites\n" + pre + "  End\n";
	}
	// (R6.2) power: what it makes (positive) or uses (negative), and what its power upgrade adds (PowerUpgrade)
	if (const int32_t energy = t.getInt("EnergyProduction"))
		s += "  EnergyProduction = " + std::to_string(energy) + "\n";
	if (const int32_t bonus = t.getInt("EnergyBonus"))
		s += "  EnergyBonus = " + std::to_string(bonus) + "\n";
	const TokenObject vision = t.object("VisionInfo");
	if (vision.valid())
	{
		s += "  VisionRange = " + num(vision.getFloat("VisionRange")) + "\n";
		s += "  ShroudClearingRange = " + num(vision.getFloat("ShroudClearingRange")) + "\n";
	}

	// --- armor: every set, with its conditions (R5.5: the engine has Red Alert 3's by the same names, GameLogic/ArmorSet.h;
	// a set with others is left out); the first of each combination ---
	{
		static const char *const ENGINE_ARMOR_SETS[] = {"VETERAN", "ELITE", "HERO", "PLAYER_UPGRADE", "WEAK_VERSUS_BASEDEFENSES",
		                                                 "PLAYER_UPGRADE_2", "PLAYER_UPGRADE_3", "AIRBORNE", "SECONDARY_DAMAGE",
		                                                 "SHRINK_EFFECT", "IN_SPIDER_HOLE", "SHIELDBODY_ENABLED",
		                                                 "ALTERNATE_FORMATION", "MOUNTED", "UNBESIEGEABLE"};
		std::set<std::string> written;
		for (const TokenObject &as : t.list("ArmorSet"))
		{
			const Asset *a = ref(as, "Armor", "ArmorTemplate");
			if (!a)
				continue;
			const std::vector<uint32_t> cond = as.getFlags("Conditions", ArmorSetWords);
			std::string names, unknown;
			for (const EnumName *e = ArmorSetNames; e->name; ++e)
				if (flagSet(cond, e->value))
				{
					bool known = false;
					for (const char *n : ENGINE_ARMOR_SETS)
						known |= strcmp(n, e->name) == 0;
					(known ? names : unknown) += std::string(" ") + e->name;
				}
			if (!unknown.empty())
			{
				res.skipped.push_back("ArmorSet" + unknown);
				continue;
			}
			if (!written.insert(names).second)
				continue;
			s += "  ArmorSet\n    Conditions = " + (names.empty() ? std::string("None") : names.substr(1)) + "\n    Armor = " + armor(*a) + "\n";
			// (R10.16) its DamageFX: the effects of the hits it takes (ActiveBody::doDamageFX)
			if (const uint32_t fx = refId(as, "DamageFX", "DamageFX"))
				s += "    RA3DamageFX = " + std::to_string(fx) + "\n";
			s += "  End\n";
		}
	}
	} // end if (!binOut)

	// --- locomotor: the NORMAL sets (written after the AI module, which owns the locomotor sets); more than one: an
	// amphibious unit's, one for the water and one for the land (the engine takes the one for the surface, R5.6) ---
	std::string locoLine, attackLocoLine, upgradedLocoLine, supersonicLocoLine, taxiLocoLine, exitLocoLine;
	const int NORMAL = enumValue(LocomotorSetTypeNames, "NORMAL");
	const int ATTACKING = enumValue(LocomotorSetTypeNames, "ATTACKING");
	const int NORMAL_UPGRADED = enumValue(LocomotorSetTypeNames, "NORMAL_UPGRADED");
	const int SUPERSONIC = enumValue(LocomotorSetTypeNames, "SUPERSONIC");
	const int TAXIING = enumValue(LocomotorSetTypeNames, "TAXIING");
	const int EXITING = enumValue(LocomotorSetTypeNames, "EXITING_PRODUCTION_STRUCTURE");	// (P-D PF-15; -1: the game has none)
	// the object's gravity (Physics: the aircraft's is 30 times the world's), for its lift
	float gravityMult = 1;
	for (const TokenObject &m : t.list("Behaviors"))
		if (m.isType("Physics") || m.isType("PhysicsBehavior"))
			gravityMult = m.getFloat("GravityMultiplier", 1);
	for (const TokenObject &ls : t.list("LocomotorSet"))
	{
		// (R5.6) also the ATTACKING set: what it moves with while it attacks (the submarines come up to fire). (R5.9)
		// NORMAL_UPGRADED and SUPERSONIC: the abilities choose them (the Kirov's afterburners, the King Oni's charge,
		// the Japanese transformations). (R6.6) TAXIING: an aircraft's on its pad (JetAIUpdate, not flying). (P-D PF-15)
		// EXITING_PRODUCTION_STRUCTURE (17): a ship's as it leaves its naval yard (the deep-water ships' shallow water too;
		// SET_EXITING_PRODUCTION, taken under rules 4 by AIFollowExitProductionPathState). The others: not yet
		const int condition = ls.getInt("Condition", NORMAL);
		std::string *line = condition == NORMAL ? &locoLine : condition == ATTACKING ? &attackLocoLine :
		                    condition == NORMAL_UPGRADED ? &upgradedLocoLine : condition == SUPERSONIC ? &supersonicLocoLine :
		                    condition == TAXIING ? &taxiLocoLine : (EXITING >= 0 && condition == EXITING) ? &exitLocoLine : nullptr;
		if (!line)
			continue;
		// (0.4) Command & Conquer 3 and Kane's Wrath have no amphibious sets: a second one of a condition is an object's
		// own after the one it inherits (xai:joinAction Overwrite: the Tiberium rock's 800 after the Stormrider's 175),
		// and replaces it
		if (structuredGame(currentGame()))
			line->clear();
		if (const Asset *l = ref(ls, "Locomotor", "LocomotorTemplate"))
			*line += " " + locomotor(*l, ls.getFloat("Speed", 30), gravityMult, hasHordeMembers(t));
	}
	const bool allowNonNormalLocoOnly = (currentGame() == Game::RedAlert3 || currentGame() == Game::Uprising) && ra3LocoXsdImportOn();
	if (!locoLine.empty())
		locoLine = "  Locomotor = SET_NORMAL" + locoLine + "\n";
	if ((!locoLine.empty() || allowNonNormalLocoOnly) && !attackLocoLine.empty())
		locoLine += "  Locomotor = SET_ATTACKING" + attackLocoLine + "\n";
	if ((!locoLine.empty() || allowNonNormalLocoOnly) && !upgradedLocoLine.empty())
		locoLine += "  Locomotor = SET_NORMAL_UPGRADED" + upgradedLocoLine + "\n";
	if ((!locoLine.empty() || allowNonNormalLocoOnly) && !supersonicLocoLine.empty())
		locoLine += "  Locomotor = SET_SUPERSONIC" + supersonicLocoLine + "\n";
	if ((!locoLine.empty() || allowNonNormalLocoOnly) && !taxiLocoLine.empty())
		locoLine += "  Locomotor = SET_TAXIING" + taxiLocoLine + "\n";
	if ((!locoLine.empty() || allowNonNormalLocoOnly) && !exitLocoLine.empty())
		locoLine += "  Locomotor = SET_EXITING_PRODUCTION" + exitLocoLine + "\n";	// (P-D PF-15)
	rauSpecialAbilityLocoLine(locoLine, t, gravityMult);
	if (binOut)
		collectLocomotorSetsFromLines(locoLine, *binOut);

	// --- weapons and turret (WeaponSetUpdate) ---
	// Red Alert 3's weapon slots (hardpoints and turrets, by ID) each hold weapons in order (Ordering) and fire
	// on their own, at the same time. The engine has three weapon slots: the first Red Alert 3 slot's weapons
	// are alternatives (the engine picks the one for the target), every later slot's first weapon fires
	// besides them (IndependentSlots). Weapons that need another status than the object starts with (its toggle
	// abilities' default states), or an upgrade, are left out for now (R5.7, R5.9).
	struct RA3Slot
	{
		bool turret = false;
		bool interleaved = false;       // AllowInterleavedFiring: a reloading weapon gives way to a ready one
		int criteria = 0;               // (R11.2 (5)) WeaponChoiceCriteria (PREFER_MOST_DAMAGE...)
		uint32_t id = 0;
		std::vector<std::pair<int, const Asset *>> weapons;     // (Ordering, template)
		TokenObject turretSettings;
	};
	const std::vector<uint32_t> status = initialStatus(t);
	std::vector<TokenObject> weaponSetUpdates;
	// the slots and their weapons with these statuses (with the statuses the object starts with: its toggle abilities'
	// default states). The others are imported all the same (not in the weapon set): abilities and upgrades use them
	// later, tests can fire them (the scenario command fire)
	// (R5.8) activeUpgrade: the one weapon upgrade the object has for this weapon set (0: none); the weapons needing
	// another are left out
	auto slotsFor = [&](const std::vector<uint32_t> &st, bool note, uint32_t activeUpgrade)
	{
		std::vector<RA3Slot> out;
		for (const TokenObject &m : weaponSetUpdates)
			for (const char *slotKind : {"WeaponSlotTurret", "WeaponSlotHardpoint", "WeaponSlotHierarchicalTurret"})
				for (const TokenObject &slot : m.list(slotKind))
				{
					RA3Slot rs;
					rs.turret = strcmp(slotKind, "WeaponSlotHardpoint") != 0;
					rs.id = slot.getU32("ID");
					rs.interleaved = slot.getBool("AllowInterleavedFiring");
					rs.criteria = slot.getInt("WeaponChoiceCriteria");
					rs.turretSettings = slot.object("TurretSettings");
					// (multi-game 1.3.17c1) Command & Conquer 3's, Kane's Wrath's buzzers combined with a vehicle: the slot's
					// weapon for COMBINED_ATTACHED only (not those it may use otherwise too: the swarm's own, 30 short of the 150)
					const int combined = structuredGame(currentGame()) ? enumValue(ObjectStatusNames, "COMBINED_ATTACHED") : -1;
					bool combinedOnly = false;
					if (combined >= 0 && flagSet(st, combined))
						for (const TokenObject &w : slot.list("Weapon"))
							if (flagSet(w.getFlags("ObjectStatus", ObjectStatusWords), combined) && statusAllows(w, st))
								combinedOnly = true;
					for (const TokenObject &w : slot.list("Weapon"))
					{
						const Asset *wt = ref(w, "Template", "WeaponTemplate");
						if (!wt)
							continue;
						const uint32_t needs = refId(w, "Upgrade", "UpgradeTemplate");
						if (!statusAllows(w, st) || (needs && needs != activeUpgrade) ||
						    (combinedOnly && !flagSet(w.getFlags("ObjectStatus", ObjectStatusWords), combined)))
						{
							weapon(*wt);
							if (note)
								res.skipped.push_back(std::string("Weapon ") + wt->instanceName() + " (needs another status or an upgrade: not in the weapon set)");
							continue;
						}
						rs.weapons.push_back(std::make_pair(w.getInt("Ordering"), wt));
					}
					std::stable_sort(rs.weapons.begin(), rs.weapons.end(),
					                 [](const std::pair<int, const Asset *> &a, const std::pair<int, const Asset *> &b) { return a.first < b.first; });
					if (!rs.weapons.empty())
						out.push_back(rs);
				}
		return out;
	};
	std::string behaviors, scatter;
	int deathWeapons = 0, destroyDies = 0, slowDeaths = 0, createDies = 0, buildingDestructions = 0, commandSetUpgrades = 0, techUpgrades = 0,
	    subObjectsUpgrades = 0, passiveAreaEffects = 0, objectCreationUpgrades = 0, spawnSlaves = 0;
	int fxDies = 0, fireWeapons = 0, autoHeals = 0, levelUps = 0, modifierUpgrades = 0, statusBitsUpgrades = 0, conditionUpgrades = 0;
	int specialPowers = 0, toggles = 0, weaponFireAbilities = 0, sweeps = 0, oclPowers = 0, chronoPowers = 0, auras = 0, monitors = 0;
	int dispatchPowers = 0, unpauseUpgrades = 0, temporaryOwners = 0, liftUpdates = 0, shieldSpheres = 0;
	int conditionMonitors = 0;	// (rules 4, E82 11-29, MT-9) RA3MonitorConditionUpdate
	// OpenCNC (rules 4, E146 12-04, R46A-7) the rifts' teleports' OCLs (their beacons), defined after the modules (an object they make,
	// imported before by another module, keeps its place: no template number moves)
	std::vector<const Asset *> riftBeacons;
	// OpenCNC (rules 4, E146 12-04, PPW-1: SpecialPowerModuleData's LeechRechargePercentPlayerTechTrigger / FromSpecialPower, 70AAA0) a
	// rank 2 / 3 power's protocol and the lower rank's power it takes its charge from, by name (neither defined here); read only
	// under rules 4 (GGC_RA3_PP_LEECH_OLD)
	auto leechKeys = [&](const TokenObject &lm) -> std::string
	{
		const uint32_t ptId = refId(lm, "LeechRechargePercentPlayerTechTrigger", "PlayerTech");
		const uint32_t spFrom = refId(lm, "LeechRechargePercentFromSpecialPower", "SpecialPowerTemplate");
		const Asset *pt = ptId && opt.find ? opt.find("PlayerTech", ptId) : nullptr;
		const Asset *sp = spFrom && opt.find ? opt.find("SpecialPowerTemplate", spFrom) : nullptr;
		if (!pt || !sp)
			return std::string();
		const std::string science = opt.prefix + pt->instanceName();
		if (!opt.knowsScience || !opt.knowsScience(science.c_str()))
			return std::string();
		return "    RA3LeechTrigger = " + science + "\n    RA3LeechFrom = " + opt.prefix + sp->instanceName() + "\n";
	};
	// (multi-game 1.3.12) Command & Conquer 3's stealth (InvisibilityUpdate): the engine's StealthUpdate, one an object (the
	// one of its own, STARTS_ACTIVE, before one it is given)
	bool stealthWritten = false, hasOwnStealth = false;
	if (structuredGame(currentGame()))
		for (const TokenObject &m : t.list("Behaviors"))
			if (m.isType("InvisibilityUpdate"))
			{
				const std::vector<uint32_t> o = m.getFlags("Options", 1);
				hasOwnStealth |= flagSet(o, 0) && !flagSet(o, 1) && !flagSet(o, 2);
			}
	// (R5.8) the upgrades a passenger gives the object (SecondaryObjectListenerModule's ObjectEffectTuples: an
	// ObjectFilter and the UpgradeSelf it gives; the IFV's weapon by who is inside), for its container: PassengerUpgrade
	std::string passengerUpgrades;
	const bool multiContainImport = !(GGC_LOGIC_ENV("GGC_RA3_MULTICONTAIN_OLD") && GGC_LOGIC_ENV("GGC_RA3_MULTICONTAIN_OLD")[0] == '1');
	bool hasContainer = false, hasEngineerContain = false, hasListener = false, otherContainer = false;
	for (const TokenObject &m : t.list("Behaviors"))
		otherContainer |= m.isType("TransportContain") || m.isType("GarrisonContain") || m.isType("ContestableGarrisonContain") ||
		                  m.isType("HordeTransportContain") || (m.isType("HordeGarrisonContain") && structuredGame(currentGame())) ||
		                  (m.isType("TunnelContain") && structuredGame(currentGame()));
	// (R6.9 (2)) its InfiltratorContains (one or more), for its RA3EngineerContain (co-exists as ModuleTag_RA3AuxContain when otherContainer)
	const std::string infiltration = (otherContainer && !multiContainImport) ? std::string() : infiltratorLines(t);
	for (const TokenObject &m : t.list("Behaviors"))
		if (m.isType("SecondaryObjectListenerModule"))
		{
			hasListener = true;
			for (const TokenObject &tu : m.list("ObjectEffectTuple"))
			{
				const TokenObject f = tu.object("ObjectFilter");
				if (!f.valid())
					continue;
				const std::string filter = objectFilter(f);
				for (uint32_t off : tu.valueList("UpgradeSelf"))
				{
					// (a strong reference: an index into the asset's references; a weak one: the hash)
					const Asset &a = *tu.asset();
					const uint32_t v = tu.u32At(off);
					const uint32_t u = v >= 1 && v <= a.refCount && a.refs && a.refs[v - 1].typeId == hash("UpgradeTemplate") ? a.refs[v - 1].instanceId : v;
					if (u)
						passengerUpgrades += "    PassengerUpgrade = " + upgrade(u) + " " + filter + "\n";
				}
			}
		}
	float laserLifetime = -1;
	for (const TokenObject &m : t.list("Behaviors"))
	{
		bool unhandled = false;	// (bridges) for the second chain below
		if (m.isType("WeaponSetUpdate"))
			weaponSetUpdates.push_back(m);
		else if ((m.isType("Physics") || m.isType("PhysicsBehavior")) &&
		         ((flung.count(go.instanceId) && ballisticOldImport()) || ((curved(t) || strafes(t)) && !jetAI(t))))
		{
			// (R6.7 (3)) thrown by a FlingObject: it flies with RA3FlungUpdate, without physics (P2: with them, along the
			// physics' curve; GGC_RA3_BALLISTIC_OLD=1 as before); (R6.7 (4)) an airstrike's
			// bomber: with RA3ParabolicCurveUpdate; (R6.7 (5)) a plane sent at a place: with RA3StrafeAreaUpdate. Not one
			// that flies with the engine's JetAIUpdate too (it needs its physics: SovietSupportBomber_S07)
		}
		else if (m.isType("StrafeAreaUpdate"))
		{
			// (R6.7 (5)) a plane sent at a place (the Final Squadron's, the Surveillance Sweep): the engine's
			// RA3StrafeAreaUpdate. Options (StrafeAreaUpdateFlagType): bit 0 FLEE_STRAIGHT_AHEAD, 1 USE_TARGET_CHOOSER,
			// 2 DO_NOT_AVOID_TALLBUILDING, 3 CANNOT_IDLE. Its StrafeAreaTargetChooser (ObjectFilter; OverflowOptions bit 0
			// CHOOSE_RANDOM_POSITION). The sweeping (SweepFrequency, SweepAmplitude), DivingFloor, MinRadius: not yet
			behaviors += "  Behavior = RA3StrafeAreaUpdate ModuleTag_RA3StrafeArea\n";
			if (const Asset *w = ref(m, "WeaponName", "WeaponTemplate"))
				behaviors += "    Weapon = " + weapon(*w) + "\n";
			behaviors += "    Radius = " + num(m.getFloat("Radius")) + "\n";
			behaviors += "    PreattackDistance = " + num(m.getFloat("PreattackDistance")) + "\n";
			// OpenCNC (rules 4, E212 12-08, 9-5 STRAFE_DIVE) MinRadius, DivingFloor, TargetJitterOffset (ra3StrafeDiveLines)
			ra3StrafeDiveLines(behaviors, m);
			// (rules 4, E133 12-01, BTN-2's logic half: 6F69C0, E1) Options bit 0 FLEE_STRAIGHT_AHEAD: its way out ends where its line
			// leaves the playable area (RA3StrafeAreaUpdate; read under rules 4, GGC_RA3_SWEEP_PATHLINE_OLD not 1)
			if (m.getU32("Options") & 1u)
				behaviors += "    RA3FleeStraightAhead = Yes\n";
			if (m.getU32("Options") & 2u)
			{
				behaviors += "    UseTargetChooser = Yes\n";
				for (const TokenObject &c : t.list("Behaviors"))
					if (c.isType("StrafeAreaTargetChooser"))
					{
						const TokenObject f = c.object("ObjectFilter");
						if (f.valid())
							behaviors += "    ChooserFilter = " + objectFilter(f) + "\n";
						if (c.getU32("OverflowOptions") & 1u)
							behaviors += "    RandomPositionOnOverflow = Yes\n";
					}
			}
			behaviors += "  End\n";
		}
		else if (m.isType("ParabolicCurveUpdate"))
		{
			// (R6.7 (4)) an airstrike's bomber (an OCL's ParabolicCurve launches it): the engine's RA3ParabolicCurveUpdate
			behaviors += "  Behavior = RA3ParabolicCurveUpdate ModuleTag_RA3ParabolicCurve\n  End\n";
		}
		else if (m.isType("Physics") || m.isType("PhysicsBehavior"))
		{
			behaviors += "  Behavior = PhysicsBehavior ModuleTag_RA3Physics\n    Mass = 50.0\n";
			// (R5.6) its own gravity: the aircraft's is 30 times the world's (and their lift is in parts of it)
			const float gravityMult = m.getFloat("GravityMultiplier", 1);
			if (gravityMult != 1)
				behaviors += "    GravityMult = " + num(gravityMult) + "\n";
			// (R5.11) one that dies where it comes to rest on the ground (a shot-down aircraft falling: its _Dying object)
			if (m.getBool("KillWhenRestingOnGround"))
				behaviors += "    KillWhenRestingOnGround = Yes\n";
			// (P2) the ballistic flight's fields (claude/P2弹道运动规格.md §0.1, §3): only those not at the XSD's defaults.
			// BounceDistance, GroundBounceFX, ShockStunnedTime*: not used on this way (the shock wave's lying is its own)
			{
				auto pair = [&](const char *key, const char *a, const char *b, float da, float db)
				{
					const float va = m.getFloat(a, da), vb = m.getFloat(b, db);
					if (va != da || vb != db)
						behaviors += std::string("    ") + key + " = " + num(va) + " " + num(vb) + "\n";
				};
				pair("RA3CurveHeights", "FirstHeight", "SecondHeight", 1.3f, 1.3f);
				pair("RA3CurveIndents", "FirstPercentIndent", "SecondPercentIndent", 0.33f, 0.66f);
				pair("RA3BounceHeights", "BounceFirstHeight", "BounceSecondHeight", 1.3f, 1.3f);
				pair("RA3BounceIndents", "BounceFirstPercentIndent", "BounceSecondPercentIndent", 0.33f, 0.66f);
				pair("RA3CurvePercentHeights", "FirstPercentHeight", "SecondPercentHeight", 0.33f, 0.66f);
				if (m.getFloat("CurveFlattenMinDist", 0) != 0)
					behaviors += "    RA3CurveFlattenMinDist = " + num(m.getFloat("CurveFlattenMinDist", 0)) + "\n";
				if (m.getBool("IgnoreTerrainHeight"))
					behaviors += "    RA3IgnoreTerrainHeight = Yes\n";
				if (m.getBool("TumbleRandomly"))
					behaviors += "    RA3TumbleRandomly = Yes\n";
				const float rx = m.getFloat("MaxXRotationVelocity", 360), ry = m.getFloat("MaxYRotationVelocity", 360),
				            rz = m.getFloat("MaxZRotationVelocity", 360);
				if (rx != 360 || ry != 360 || rz != 360)
					behaviors += "    RA3MaxRotationVelocity = " + num(rx) + " " + num(ry) + " " + num(rz) + "\n";
				if (m.getBool("OrientToFlightPath"))
					behaviors += "    RA3OrientToFlightPath = Yes\n";
				if (m.getBool("AllowBouncing"))
					behaviors += "    RA3AllowBouncing = Yes\n";
				if (m.getInt("BounceCount", 2) != 2)
					behaviors += "    RA3BounceCount = " + std::to_string(m.getInt("BounceCount", 2)) + "\n";
				if (const Asset *fx = ref(m, "GroundHitFX", "FXList"))
					behaviors += "    RA3GroundHitFX = " + fxList(*fx) + "\n";
			}
			// (R6.6) Red Alert 3's physics hurts nothing that comes down: an aircraft (its gravity 30 times the world's)
			// set down on its pad, or made on it, takes no falling damage
			for (const TokenObject &a : modules(t, "AI"))
				if (a.isType("JetAIUpdate") || transportHelicopterAI(a))
					behaviors += "    MinFallHeightForDamage = 100000\n";
			behaviors += "  End\n";
		}
		else if (m.isType("DestroyDie"))
		{
			// (R5.11) for the deaths and statuses of its DieMuxData (an infantryman's: only when frozen)
			const std::string mux = dieMux(m.object("DieMuxData"));
			if (mux.empty())
				res.skipped.push_back("Behaviors/DestroyDie (a death the engine does not have)");
			else
				behaviors += "  Behavior = DestroyDie ModuleTag_RA3Die" + std::to_string(++destroyDies) + "\n" + mux + "  End\n";
		}
		else if (m.isType("CrushDie"))
		{
			// (R5.11) crushed (CRUSHED): the engine's CrushDie, the FRONTCRUSHED / BACKCRUSHED looks (sounds: not yet)
			const std::string mux = dieMux(m.object("DieMuxData"));
			if (!mux.empty())
				behaviors += "  Behavior = CrushDie ModuleTag_RA3CrushDie\n" + mux + "  End\n";
		}
		else if (m.isType("FireWeaponCollide"))
		{
			// (R5.11) one that fires when it is crushed (WHEN_BEING_CRUSHED: the flak trooper with its mines armed, under the
			// vehicle crushing it): its weapon where it dies of CRUSHED, with its RequiredStatus (the engine's
			// FireWeaponWhenDeadBehavior). Other objects' FireWeaponCollide: not yet
			const Asset *cw = ref(m, "CollideWeapon", "WeaponTemplate");
			const std::vector<uint32_t> flags = m.getFlags("Flags", FireWeaponFlagsWords);
			// OpenCNC (rules 4, E213 12-08, 9-4 BALLOON_COLLIDE) the others (the balloon bomb's): RA3FireWeaponCollide with RA3Own
			// (ra3OwnCollideModule; GGC_RA3_BALLOON_COLLIDE_OLD=1: skipped below, as before)
			if (cw && !flagSet(flags, enumValue(FireWeaponFlagsNames, "WHEN_BEING_CRUSHED")) && ra3OwnCollideModule(behaviors, m))
				continue;
			if (!cw || !flagSet(flags, enumValue(FireWeaponFlagsNames, "WHEN_BEING_CRUSHED")))
			{
				res.skipped.push_back("Behaviors/FireWeaponCollide");
				continue;
			}
			behaviors += "  Behavior = FireWeaponWhenDeadBehavior ModuleTag_RA3DeathWeapon" + std::to_string(++deathWeapons) + "\n";
			behaviors += "    DeathWeapon = " + weapon(*cw) + "\n";
			behaviors += "    StartsActive = Yes\n";
			behaviors += "    DeathTypes = NONE +CRUSHED\n";
			const std::string required = flagNames(m.getFlags("RequiredStatus", ObjectStatusWords), ObjectStatusNames);
			const std::string forbidden = flagNames(m.getFlags("ForbiddenStatus", ObjectStatusWords), ObjectStatusNames);
			if (!required.empty())
				behaviors += "    RA3RequiredStatus = " + required + "\n";
			if (!forbidden.empty())
				behaviors += "    RA3ExemptStatus = " + forbidden + "\n";
			behaviors += "  End\n";
		}
		else if (m.isType("CreateObjectDie"))
		{
			// (R5.11) what it leaves for the deaths and statuses of its DieMuxData (CreationList: the wreck that collapses, a
			// shot-down aircraft falling, a frozen infantryman's shards): the engine's CreateObjectDie; (R6.4) only with, or
			// without, some upgrades (UpgradeRequired, UpgradeForbidden: RA3UpgradeRequired, RA3UpgradeForbidden; a building's
			// survivor not with Upgrade_NoSpawnUponDestruction)
			const Asset *list = ref(m, "CreationList", "ObjectCreationList");
			const std::string mux = dieMux(m.object("DieMuxData"));
			bool atTarget = false;
			const std::string name = list ? ocl(*list, atTarget) : std::string();
			std::string upgrades;
			for (uint32_t id : m.valueList("UpgradeRequired"))
				upgrades += "    RA3UpgradeRequired = " + upgrade(id) + "\n";
			for (uint32_t id : m.valueList("UpgradeForbidden"))
				upgrades += "    RA3UpgradeForbidden = " + upgrade(id) + "\n";
			if (name.empty() || mux.empty())
				res.skipped.push_back("Behaviors/CreateObjectDie (" + std::string(name.empty() ? "nothing the engine can make" : "a death the engine does not have") + ")");
			else
				behaviors += "  Behavior = CreateObjectDie ModuleTag_RA3CreateDie" + std::to_string(++createDies) + "\n" + mux + upgrades +
				             "    CreationList = " + name + "\n  End\n";
		}
		else if (m.isType("SlowDeathBehavior") || m.isType("ShipSlowDeathBehavior"))
		{
			// (R5.11) a death that takes a while (the infantry's): the engine's SlowDeathBehavior, chosen among those its
			// DieMuxData takes by ProbabilityModifier; it sinks (SinkRate, a Velocity: stored as a second's / 5) after
			// SinkDelay, goes after DestructionDelay; its FX, OCL, Weapon at INITIAL, MIDPOINT, FINAL (HIT_GROUND: not
			// yet); DeathFlags: the model conditions of its look (RA3DeathFlags, those the engine has: DEATH_1..5, 9, 10);
			// (R5.12) its sounds; (V4 step 4) Fade (RA3Fade: after FadeDelay over FadeTime). Not yet: DecayBeginTime,
			// DeathObjectStatusBits
			const std::string mux = dieMux(m.object("DieMuxData"));
			if (mux.empty())
			{
				res.skipped.push_back("Behaviors/SlowDeathBehavior (a death the engine does not have)");
				continue;
			}
			std::string e = "  Behavior = SlowDeathBehavior ModuleTag_RA3SlowDeath" + std::to_string(++slowDeaths) + "\n" + mux;
			e += "    ProbabilityModifier = " + std::to_string(std::max(1, (int)m.getInt("ProbabilityModifier", 10))) + "\n";
			if (m.getFloat("ModifierBonusPerOverkillPercent") != 0)
				e += "    ModifierBonusPerOverkillPercent = " + num(m.getFloat("ModifierBonusPerOverkillPercent") * 100) + "%\n";
			auto ms = [&](const char *field) { return num(roundf(m.getFloat(field) * 1000)); };
			e += "    SinkDelay = " + ms("SinkDelay") + "\n";
			e += "    SinkDelayVariance = " + ms("SinkDelayVariance") + "\n";
			e += "    SinkRate = " + num(m.getFloat("SinkRate") * 5.0f) + "\n";
			e += "    DestructionDelay = " + ms("DestructionDelay") + "\n";
			e += "    DestructionDelayVariance = " + ms("DestructionDelayVariance") + "\n";
			// OpenCNC (rules 4, E153 12-05, package 9 Kirov: NBM-13 / R46B-16 / R45C-10 / R45C-11; 705020 / 7D1DE0 / 7D1EB0 E1 + E2,
			// claude_docs/pkg9_1205.md) a ShipSlowDeath (only the Kirov's wrecks SovietBomberAircraft_Dying / _Special_Dying): the
			// same slow death with RA3ShipSlowDeath = its DestructionDelay in seconds as the data holds it (7D1DE0's turn rate).
			// Inert but under rules 4 (SlowDeathBehavior::ra3ShipOn; GGC_RA3_SHIP_SLOWDEATH_OLD=1: inert, as before). A helper
			// appending (ra3ShipSlowDeathLine): Importer::object's frame not made bigger
			ra3ShipSlowDeathLine(e, m);
			ra3WreckDetonateLine(e, m, t);	// OpenCNC (rules 4, E258 12-14, WRECK_DETONATE: the wreck's MinDetonationHeight; a helper appending)
			ra3SlowDeathR4Lines(e, m);	// (rules 4, E179 12-06, MCA-1 / R32-28)
			if (m.getBool("Fade"))
				e += "    RA3Fade = Yes\n    RA3FadeTime = " + ms("FadeTime") + "\n    RA3FadeDelay = " + ms("FadeDelay") + "\n";
			if (m.getFloat("FlingForce") > 0)
			{
				e += "    FlingForce = " + num(m.getFloat("FlingForce")) + "\n";
				e += "    FlingForceVariance = " + num(m.getFloat("FlingForceVariance")) + "\n";
				e += "    FlingPitch = " + num(m.getFloat("FlingPitch") * 180.0f / kPi) + "\n";
				e += "    FlingPitchVariance = " + num(m.getFloat("FlingPitchVariance") * 180.0f / kPi) + "\n";
			}
			static const char *const PHASES[] = {"INITIAL", "MIDPOINT", "FINAL"};
			auto refs = [&](const TokenObject &o, const char *field, const char *type)
			{
				std::vector<const Asset *> out;
				for (uint32_t off : o.valueList(field))
				{
					const Asset *a = o.asset() ? o.asset()->reference(off) : nullptr;
					if (!a && opt.find)
						a = opt.find(type, o.u32At(off));
					if (a)
						out.push_back(a);
				}
				return out;
			};
			for (const TokenObject &ph : m.list("FX"))
			{
				const int phase = ph.getInt("Type");
				std::string names;
				for (const Asset *fx : refs(ph, "FX", "FXList"))
					names += " " + fxList(*fx);
				if (phase >= 0 && phase < 3 && !names.empty())
					e += std::string("    FX = ") + PHASES[phase] + names + "\n";
			}
			for (const TokenObject &ph : m.list("OCL"))
			{
				const int phase = ph.getInt("Type");
				std::string names;
				for (const Asset *o : refs(ph, "OCL", "ObjectCreationList"))
				{
					bool atTarget = false;
					// (an OCL not imported has no name: Tiberian Twilight's, 0.2.7)
					const std::string one = ocl(*o, atTarget);
					if (!one.empty())
						names += " " + one;
				}
				if (phase >= 0 && phase < 3 && !names.empty())
					e += std::string("    OCL = ") + PHASES[phase] + names + "\n";
			}
			for (const TokenObject &ph : m.list("Weapon"))
			{
				const int phase = ph.getInt("Type");
				std::string names;
				for (const Asset *w : refs(ph, "Weapon", "WeaponTemplate"))
					names += " " + weapon(*w);
				if (phase >= 0 && phase < 3 && !names.empty())
					e += std::string("    Weapon = ") + PHASES[phase] + names + "\n";
			}
			// (R5.12) its sounds (List: audio event names, strings: AudioEventInfoRefList is a list of xs:string; all of
			// them play): RA3Sound
			for (const TokenObject &ph : m.list("Sound"))
			{
				const int phase = ph.getInt("Type");
				std::string names;
				for (uint32_t off : ph.valueList("List"))
				{
					const std::string n = ph.stringAt(off);
					if (!n.empty() && n.find_first_of(" \t\r\n") == std::string::npos)
						names += " " + n;
				}
				if (phase >= 0 && phase < 3 && !names.empty())
					e += std::string("    RA3Sound = ") + PHASES[phase] + names + "\n";
			}
			{
				static const char *const LOOKS[] = {"DEATH_1", "DEATH_2", "DEATH_3", "DEATH_4", "DEATH_5", "DEATH_9", "DEATH_10"};
				const std::vector<uint32_t> flags = m.getFlags("DeathFlags", ModelConditionWords);
				std::string looks;
				for (const char *l : LOOKS)
					if (flagSet(flags, enumValue(ModelConditionNames, l)))
						looks += std::string(" ") + l;
				if (!looks.empty())
					e += "    RA3DeathFlags =" + looks + "\n";
			}
			behaviors += e + "  End\n";
		}
		else if (m.isType("FireWeaponWhenDeadBehavior"))
		{
			// (R5.10) its DeathWeapon where it dies, for the deaths of its DieMuxData (the flak trooper's magnetic bomb
			// going off): the engine's FireWeaponWhenDeadBehavior; one an upgrade starts, with its upgrade conditions.
			// Not yet: the deaths only Red Alert 3 has (CATALYST: every unit's), its statuses, DelayTime, WeaponOffset,
			// UseMyKillerAsWeaponSource (R5.11)
			const Asset *dw = ref(m, "DeathWeapon", "WeaponTemplate");
			const std::string deaths = dieMux(m.object("DieMuxData"));
			const std::string mux = upgradeMux(m);
			if (!dw || deaths.empty() || (!m.getBool("InitiallyActive") && mux.empty()))
				res.skipped.push_back("Behaviors/FireWeaponWhenDead (" + std::string(!dw ? "no weapon" : deaths.empty() ? "a death the engine does not have" : "nothing starts it") + ")");
			else
			{
				behaviors += "  Behavior = FireWeaponWhenDeadBehavior ModuleTag_RA3DeathWeapon" + std::to_string(++deathWeapons) + "\n";
				behaviors += "    DeathWeapon = " + weapon(*dw) + "\n";
				behaviors += std::string("    StartsActive = ") + (m.getBool("InitiallyActive") ? "Yes" : "No") + "\n";
				behaviors += deaths;
				// OpenCNC (rules 4, E128 12-01, NBM-15; 7A0C90, E1) WeaponFireProbability: "RA3FireChance = <ChancePercentage>
				// <its DeathType as DeathTypes>" each, in order (FireWeaponWhenDeadBehavior: one draw 1..100 under rules 4)
				for (const TokenObject &p : m.list("WeaponFireProbability"))
				{
					const std::vector<uint32_t> w = p.getFlags("DeathType", 2);
					unsigned count = 0, all = 0;
					std::string named;
					for (int v = 1; v < 33; ++v)
					{
						++all;
						if (!flagSet(w, v))
							continue;
						++count;
						if (const char *e = engineDeath(enumName(DeathTypeNames, v)))
							named += std::string(" +") + e;
					}
					behaviors += "    RA3FireChance = " + std::to_string(p.getU32("ChancePercentage")) + " " +
								 (count == 0 || count >= all ? std::string("ALL") : "NONE" + named) + "\n";
				}
				if (m.getBool("ContinueToBezierDestination"))
					behaviors += "    RA3AtDestination = Yes\n";
				if (m.getBool("UseMyKillerAsWeaponSource"))
					behaviors += "    RA3KillerIsSource = Yes\n";
				ra3EmitFireWhenDeadPart5Lines(behaviors, m);
				behaviors += mux + "  End\n";
			}
		}
		else if (m.isType("FXListBehavior"))
		{
			// its onDeath events: the engine's FXListDie (the other events: not yet); (R5.11) for the deaths and statuses of
			// its DieMuxData
			const std::string mux = dieMux(m.object("DieMuxData"));
			for (const TokenObject &ev : m.list("Event"))
			{
				const Asset *fx = ref(ev, "FX", "FXList");
				if (!fx || ev.getInt("Index") != 0 || mux.empty())
					continue;
				behaviors += "  Behavior = FXListDie ModuleTag_RA3FXDie" + std::to_string(++fxDies) + "\n" + mux;
				behaviors += "    DeathFX = " + fxList(*fx) + "\n";
				behaviors += std::string("    OrientToObject = ") + (ev.getBool("OrientToObject", true) ? "Yes" : "No") + "\n";
				behaviors += "  End\n";
			}
		}
		else if (m.isType("LaserState") || m.isType("ConvergingLaserState") || m.isType("SweepingLaserState") || m.isType("StreamState"))
		{
			if (m.isType("SweepingLaserState"))
				ra3SweepingLaserModule(behaviors, m, sweeps);
		}
		// (R5.4) what effect objects (made by OCLs) do
		// (0.2.7) a lifetime that waits (WaitForWakeUp) to be woken by the object's own power -- a RecycleLifetimeUpdate (the
		// self-destruct button), a LifetimeUpdate a WakeupLifetimeSpecialPower names (LifetimeUpdateModuleId): Tiberian
		// Twilight's crawlers -- does not count down from the start: left out (not yet). (Red Alert 3's lifetimes that wait,
		// VisionObserver's, EnergyDisabler's..., are woken by what makes them: counted from the start, below)
		else if ((m.isType("RecycleLifetimeUpdate") || m.isType("LifetimeUpdate")) && m.getBool("WaitForWakeUp") &&
		         [&]() {
			         if (m.isType("RecycleLifetimeUpdate"))
				         return true;
			         for (const TokenObject &w : t.list("Behaviors"))
				         if (w.isType("WakeupLifetimeSpecialPower") && m.getU32("id") != 0 &&
				             w.getU32("LifetimeUpdateModuleId") == m.getU32("id"))
					         return true;
			         return false;
		         }())
			res.skipped.push_back("Behaviors/LifetimeUpdate (woken by a power of its own: not yet)");
		else if (m.isType("LifetimeUpdate"))
		{
			behaviors += "  Behavior = LifetimeUpdate ModuleTag_RA3Lifetime\n";
			behaviors += "    MinLifetime = " + num(roundf(m.getFloat("MinLifetime") * 1000)) + "\n";
			behaviors += "    MaxLifetime = " + num(roundf(m.getFloat("MaxLifetime") * 1000)) + "\n";
			ra3LifetimeR4Lines(behaviors, m.getFloat("MinLifetime"), m.getFloat("MaxLifetime"));	// (rules 4, E179 12-06, BHR-7)
			ra3LifetimeNoneLine(behaviors, m.getInt("DeathType", -1));	// (rules 4, E188 / E194 12-07, R48C-7)
			// (2026-10-31, test5) the death it dies (DeathType: the Nanoswarm dome's FADED, whose SlowDeath fades it out over
			// 2 s; with NORMAL it sank for 5 s: the original's f9616-9646 gone, ours till f9691).
			// GGC_RA3_LIFETIME_DEATH_OLD=1: NORMAL, as before
			const bool lifetimeDeathOld = GGC_LOGIC_ENV("GGC_RA3_LIFETIME_DEATH_OLD") && GGC_LOGIC_ENV("GGC_RA3_LIFETIME_DEATH_OLD")[0] == '1';
			if (!lifetimeDeathOld)
				if (const char *death = engineDeath(enumName(DeathTypeNames, m.getInt("DeathType", -1))))
					if (strcmp(death, "NORMAL") != 0)
						behaviors += std::string("    RA3DeathType = ") + death + "\n";
			ra3EmitLifetimePart5Lines(behaviors, m);
			behaviors += "  End\n";
		}
		else if (m.isType("FireWeaponUpdate"))
		{
			// each FireWeaponNugget: its weapon where the object is, FireDelay after it is made and then every FireInterval
			// (without one: the weapon's firing and cool-down time; at least a Red Alert 3 logic frame); OneShot once.
			// The weapon's aiming (PreAttackDelay) does not count (RA3FireWeaponUpdate)
			for (const TokenObject &fw : m.list("FireWeaponNugget"))
				if (const Asset *wt = ref(fw, "WeaponName", "WeaponTemplate"))
				{
					const TokenObject wr = TokenObject::root(*wt);
					auto avg = [&](const char *field)
					{
						const TokenObject d = wr.object(field);
						return d.valid() ? (d.getFloat("MinSeconds") + d.getFloat("MaxSeconds")) / 2 : 0.0f;
					};
					float interval = m.getFloat("FireInterval");
					if (interval <= 0)
						interval = avg("FiringDuration") + avg("CoolDownDelayBetweenShots");
					interval = std::max(interval, 1.0f / RA3_LOGIC_FPS);
					behaviors += "  Behavior = RA3FireWeaponUpdate ModuleTag_RA3FireWeapon" + std::to_string(++fireWeapons) + "\n";
					behaviors += "    Weapon = " + weapon(*wt) + "\n";
					behaviors += "    InitialDelay = " + num(roundf(fw.getFloat("FireDelay") * 1000)) + "\n";
					// (S-A3; IDA R34-06, E2: 7AA700 fires a nugget when now - its start >= trunc(G x 15 x FireDelay), FireDelay the
					// list element's +4) rules 4: FireDelay as the original's frames, truncated (0.1 s: 1 frame, before 2); G
					// (GameLogic+0x1BC, the game speed factor) is STAND-IN 1. RA3FireWeaponUpdate reads it unless
					// GGC_RA3_TIME_TRUNC_OLD=1
					if (fw.getFloat("FireDelay") > 0)
						behaviors += "    InitialDelayR4 = " + ra3TruncatedMs(fw.getFloat("FireDelay")) + "\n";
					// (in ms that come back as that many 1/30 s frames: the engine rounds ms up to frames). (R11.5 (4)) Its
					// FireInterval as the original takes it: in its frames, truncated, at least one (0x73C780)
					const int frames = std::max(1, (int)roundf(interval * LOGICFRAMES_PER_SECOND));
					if (m.getFloat("FireInterval") > 0 && ra3TimesOn())
						behaviors += "    Interval = " + ra3TruncatedMs(m.getFloat("FireInterval"), 1) + "\n";
					else
						behaviors += "    Interval = " + std::to_string(frames * 1000 / LOGICFRAMES_PER_SECOND) + "\n";
					if (fw.getBool("OneShot"))
						behaviors += "    OneShot = Yes\n";
					// (R5.13) only while it has some statuses (ObjectStatusValidation: the Tesla trooper's short circuit,
					// while his toggle is on); and while held (ActiveWhenDisabled)
					const TokenObject v = m.object("ObjectStatusValidation");
					if (v.valid())
					{
						const std::string required = flagNames(v.getFlags("RequiredStatus", ObjectStatusWords), ObjectStatusNames);
						const std::string forbidden = flagNames(v.getFlags("ForbiddenStatus", ObjectStatusWords), ObjectStatusNames);
						if (!required.empty())
							behaviors += "    RequiredStatus = " + required + "\n";
						if (!forbidden.empty())
							behaviors += "    ForbiddenStatus = " + forbidden + "\n";
					}
					const std::string active = flagNames(m.getFlags("ActiveWhenDisabled", DisabledTypeWords), DisabledTypeNames);
					if (!active.empty())
						behaviors += "    ActiveWhenDisabled = " + active + "\n";
					behaviors += "  End\n";
				}
		}
		else if (m.isType("WeaponScatterEffectUpdate"))
		{
			// with the LaserScatterUpdate (its beams' time) as one engine module
			scatter = "  Behavior = RA3ScatterUpdate ModuleTag_RA3Scatter\n";
			if (const Asset *wt = ref(m, "WeaponTemplate", "WeaponTemplate"))
				scatter += "    Weapon = " + weapon(*wt) + "\n";
			const TokenObject ss = m.object("ScatterSettings");
			scatter += "    Amount = " + std::to_string(ss.valid() ? ss.getInt("ScatterAmount") : 0) + "\n";
			ra3ScatterLines(scatter, m);	// OpenCNC (rules 4, E212 12-08, 9-5 SCATTER_PICK) RandomScatter3D
			if (ss.valid() && ss.getFloat("ScatterDelay") > 0)
				scatter += "    Delay = " + num(roundf(ss.getFloat("ScatterDelay") * 1000)) + "\n";
			const TokenObject f = m.object("Filter");
			if (f.valid())
				scatter += "    Filter = " + objectFilter(f) + "\n";
		}
		else if (m.isType("LaserScatterUpdate"))
			laserLifetime = m.getFloat("LaserLifetime", 1);
		else if (m.isType("SquishCollide"))
		{
			// (R5.6) infantry run over: the engine's SquishCollide lets any crusher squash it, so only for those any crusher
			// may crush (crushable level 0); the others by the levels
			if (crushableLevel == 0)
				behaviors += "  Behavior = SquishCollide ModuleTag_RA3Squish\n  End\n";
			// (rules 4's crush, 2026-11-08) its data (Modules/SquishCollide.xsd): the kill's delay, the direction check, the
			// vehicle-style crush (LogicPhysics::vehicleStyleCrush / vehicleCrushKillDelay / crushDirectionPasses)
			const char *compatOldSq = GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD");
			const char *crushOldSq = GGC_LOGIC_ENV("GGC_RAU_CRUSH_SCHEMA_OLD");
			const bool rauVehStyle = isUprisingData() && !(crushOldSq && crushOldSq[0] == '1') && !(compatOldSq && compatOldSq[0] == '1') && !m.has("UseVehicleStyleCrush");
			const bool vehStyleVal = rauVehStyle ? vehicle : m.getBool("UseVehicleStyleCrush", false);
			if (binOut)
			{
				if (!wroteCrushDelay || m.has("CrushKillDelay"))
				{
					binOut->hasRA3CrushKillDelay = true;
					binOut->ra3CrushKillDelayMs = (int)roundf(m.getFloat("CrushKillDelay", 0.5f) * 1000);
				}
				if (!wroteCrushDir || m.has("UseDirectionCheck"))
				{
					binOut->hasRA3CrushDirectionCheck = true;
					binOut->ra3CrushDirectionCheck = m.getBool("UseDirectionCheck", true);
				}
				binOut->hasRA3VehicleStyleCrush = true;
				binOut->ra3VehicleStyleCrush = vehStyleVal;
				if (m.getBool("AllowAllyCrush", false))
					binOut->ra3AllowAllyCrush = true;
			}
			else
			{
				if (!wroteCrushDelay || m.has("CrushKillDelay"))
					s += "  RA3CrushKillDelay = " + std::to_string((int)roundf(m.getFloat("CrushKillDelay", 0.5f) * 1000)) + "\n";
				if (!wroteCrushDir || m.has("UseDirectionCheck"))
					s += std::string("  RA3CrushDirectionCheck = ") + (m.getBool("UseDirectionCheck", true) ? "Yes" : "No") + "\n";
				s += std::string("  RA3VehicleStyleCrush = ") + (vehStyleVal ? "Yes" : "No") + "\n";
				// (round 24 C 24.6.2) AllowAllyCrush (+18): its allies may crush it (the walls)
				if (m.getBool("AllowAllyCrush", false))
					s += "  RA3AllowAllyCrush = Yes\n";
			}
		}
		else if (m.isType("AutoHealBehavior"))
		{
			// (R5.5) healing by itself (the engine's AutoHealBehavior); those that need a status (ObjectStatusValidation):
			// with the abilities (R5.9)
			// (R5.7) those an upgrade starts: the engine's upgrade conditions (StartsActive No till then)
			const std::string mux = upgradeMux(m);
			const bool triggered = !mux.empty();
			// (R5.9 (4)) one that needs a status (ObjectStatusValidation RequiredStatus: the Tsunami tank's nano armor) heals
			// while it is on (RA3RequiredStatus); one with a ForbiddenStatus is left out
			const TokenObject validation = m.object("ObjectStatusValidation");
			const std::string required = validation.valid() ? flagNames(validation.getFlags("RequiredStatus", ObjectStatusWords), ObjectStatusNames) : "";
			const std::string forbidden = validation.valid() ? flagNames(validation.getFlags("ForbiddenStatus", ObjectStatusWords), ObjectStatusNames) : "";
			if ((!m.getBool("InitiallyActive") && !triggered) || !forbidden.empty())
				res.skipped.push_back("Behaviors/AutoHealBehavior (a status starts it)");
			else
			{
				behaviors += "  Behavior = AutoHealBehavior ModuleTag_RA3AutoHeal" + std::to_string(++autoHeals) + "\n";
				behaviors += std::string("    StartsActive = ") + (m.getBool("InitiallyActive") ? "Yes" : "No") + "\n";
				if (!required.empty())
					behaviors += "    RA3RequiredStatus = " + required + "\n";
				behaviors += mux;
				behaviors += "    HealingAmount = " + num(m.getNumber("HealingAmount")) + "\n";
				behaviors += "    HealingDelay = " + num(roundf(m.getFloat("HealingDelay", 1) * 1000)) + "\n";
				behaviors += "    StartHealingDelay = " + num(roundf(m.getFloat("StartHealingDelay") * 1000)) + "\n";
				ra3AutoHealR4Lines(behaviors, m);	// (rules 4, E179 12-06, BHR-3)
				ra3EmitAutoHealPart5Lines(behaviors, m);
				behaviors += "  End\n";
			}
		}
		else if (m.isType("AttributeModifierPoolUpdate"))
		{
			// (R5.4) the attribute modifiers it has for now (weapons', upgrades', veterancy's, later auras'); (R5.7) what
			// each veterancy level brings (engine levels 0..3): its attribute modifiers and upgrades
			behaviors += "  Behavior = RA3AttributeModifierPool ModuleTag_RA3AttributeModifiers\n";
			for (int i = 0; i < 4; ++i)
			{
				for (uint32_t id : levels[i].modifiers)
				{
					const Asset *am = opt.find ? opt.find("AttributeModifier", id) : nullptr;
					behaviors += "    LevelModifier = " + std::to_string(i);
					appendTaggedModifier(behaviors, " ", am, id, "\n");
				}
				for (uint32_t id : levels[i].upgrades)
					behaviors += "    LevelUpgrade = " + std::to_string(i) + " " + upgrade(id) + "\n";
			}
			behaviors += "  End\n";
		}
		else if (m.isType("LevelUpUpgrade"))
		{
			// (R5.7) levels gained when an upgrade comes (made at a building with the veterancy upgrades), up to LevelCap
			// (Red Alert 3's ranks: 4 is heroic)
			behaviors += "  Behavior = RA3LevelUpUpgrade ModuleTag_RA3LevelUp" + std::to_string(++levelUps) + "\n" + upgradeMux(m);
			behaviors += "    LevelsToGain = " + std::to_string(m.getInt("LevelsToGain", 1)) + "\n";
			behaviors += "    LevelCap = " + std::to_string(m.getInt("LevelCap", 4)) + "\n";
			behaviors += "  End\n";
		}
		else if (m.isType("StatusBitsUpgrade"))
		{
			// (R5.7) statuses from when an upgrade comes (heroic: WEAPON_UPGRADED_01, the veteran weapons): RA3StatusBitsUpgrade
			const std::string set = flagNames(m.getFlags("StatusToSet", ObjectStatusWords), ObjectStatusNames);
			const std::string clear = flagNames(m.getFlags("StatusToClear", ObjectStatusWords), ObjectStatusNames);
			behaviors += "  Behavior = RA3StatusBitsUpgrade ModuleTag_RA3StatusBits" + std::to_string(++statusBitsUpgrades) + "\n" + upgradeMux(m);
			if (!set.empty())
				behaviors += "    StatusToSet = " + set + "\n";
			if (!clear.empty())
				behaviors += "    StatusToClear = " + clear + "\n";
			behaviors += "  End\n";
		}
		else if (m.isType("UnpauseSpecialPowerUpgrade") && structuredGame(currentGame()))
		{
			// (multi-game 1.3.17a) Command & Conquer 3, Kane's Wrath: a power of its own usable from when an upgrade comes
			// (StartsPaused till then: the Shock Troopers' blink packs, the Firehawk's stratofighter booster, the Venom's
			// signature generator): the engine's UnpauseSpecialPowerUpgrade
			const uint32_t spId = refId(m, "SpecialPowerTemplate", "SpecialPowerTemplate");
			if (!spId)
				res.skipped.push_back("Behaviors/UnpauseSpecialPowerUpgrade (no template)");
			else
			{
				behaviors += "  Behavior = UnpauseSpecialPowerUpgrade ModuleTag_CC3Unpause" + std::to_string(++unpauseUpgrades) + "\n" + upgradeMux(m);
				behaviors += "    SpecialPowerTemplate = " + specialPower(spId) + "\n";
				behaviors += "  End\n";
			}
		}
		else if (m.isType("ModelConditionUpgrade"))
		{
			// (R5.7) model conditions from when an upgrade comes (mostly the factions' looks: USER_8 / USER_9 with
			// Upgrade_AlliesFaction ...): the engine's ModelConditionUpgrade, one per flag it adds
			const std::string add = flagNames(m.getFlags("AddConditionFlags", ModelConditionWords), ModelConditionNames);
			const std::string mux = upgradeMux(m);
			size_t from = 0;
			while (from < add.size())
			{
				size_t to = add.find(' ', from);
				if (to == std::string::npos)
					to = add.size();
				const std::string flag = add.substr(from, to - from);
				from = to + 1;
				if (flag.empty())
					continue;
				if (opt.knowsModelCondition && !opt.knowsModelCondition(flag.c_str()))
				{
					res.skipped.push_back("Behaviors/ModelConditionUpgrade (" + flag + ")");
					continue;
				}
				behaviors += "  Behavior = ModelConditionUpgrade ModuleTag_RA3ConditionUpgrade" + std::to_string(++conditionUpgrades) + "\n" + mux;
				behaviors += "    ConditionFlag = " + flag + "\n  End\n";
			}
			if (m.getFlags("RemoveConditionFlags", ModelConditionWords).size() &&
			    !flagNames(m.getFlags("RemoveConditionFlags", ModelConditionWords), ModelConditionNames).empty())
				res.skipped.push_back("Behaviors/ModelConditionUpgrade (RemoveConditionFlags)");
		}
		else if (m.isType("TransportContain"))
		{
			// (R5.8) a transport: the engine's TransportContain
			behaviors += container(m, id, "TransportContain", true, passengerUpgrades);
			hasContainer = true;
		}
		else if (m.isType("HordeTransportContain"))
		{
			// (multi-game 1.3.8) Command & Conquer 3, Kane's Wrath: a transport that takes infantry squads (their members
			// with them): TransportContain's fields, CC3HordeTransportContain
			behaviors += container(m, id, "CC3HordeTransportContain", true, passengerUpgrades);
			hasContainer = true;
		}
		else if (m.isType("HordeGarrisonContain") && structuredGame(currentGame()))
		{
			// (multi-game 1.3.9) Command & Conquer 3, Kane's Wrath: a building infantry squads garrison (their members
			// with them; the civilian buildings, the bunkers): GarrisonContain's fields, CC3HordeGarrisonContain.
			// (Command & Conquer 4's few: with its rules, 3.2)
			behaviors += container(m, id, "CC3HordeGarrisonContain", false, passengerUpgrades);
			hasContainer = true;
		}
		else if (m.isType("TunnelContain") && structuredGame(currentGame()))
		{
			// (multi-game 1.3.16b) Command & Conquer 3, Kane's Wrath: a subway station (all of a player's stations one
			// network: in at one, out at any): the engine's tunnels the games' way, CC3TunnelContain; where they come out,
			// ExitOffset. (TunnelMasterObject, DeleteRemoved, EntryPosition: not yet)
			std::string c = container(m, id, "CC3TunnelContain", false, passengerUpgrades);
			if (const uint32_t off = m.offset("ExitOffset"))
				c.insert(c.size() - std::string("  End\n").size(), "    ExitOffset = X:" + num(m.floatAt(off)) + " Y:" +
				         num(m.floatAt(off + 4)) + " Z:" + num(m.floatAt(off + 8)) + "\n");
			behaviors += c;
			hasContainer = true;
		}
		else if (m.isType("GarrisonContain") || m.isType("ContestableGarrisonContain"))
		{
			// (R5.8) a garrison (a bunker, a civilian building: whoever garrisons a civilian one has it): the engine's
			// GarrisonContain. ContestableGarrisonContain's clearing by CAN_CONTEST_GARRISON units: with the abilities
			// (R5.9)
			behaviors += container(m, id, "GarrisonContain", false, passengerUpgrades);
			hasContainer = true;
		}
		else if (m.isType("InfiltratorContain"))
		{
			// (R6.9 (2)) with the EngineerContain (infiltratorLines); one without: below
			if (otherContainer && !multiContainImport)
				res.skipped.push_back("Behaviors/InfiltratorContain (it has another container)");
		}
		else if (m.isType("EngineerContain"))
		{
			// (R5.8) engineers capture it (an enemy's or neutral building) or repair it (his side's): RA3EngineerContain.
			// Co-exists with a transport or garrison container via ModuleTag_RA3AuxContain when multiContainImport is on.
			if (otherContainer && !multiContainImport)
				res.skipped.push_back("Behaviors/EngineerContain (it has another container)");
			else
			{
				ra3SlaughterHead(behaviors, t, otherContainer);	// OpenCNC (rules 4, E216 12-08, 9-3 SLAUGHTER) RA3SlaughterContain with a SlaughterHordeContain (not inlined)
				const TokenObject cf = m.object("CanEnterFilter");
				if (cf.valid())
					behaviors += "    PassengerFilter = " + objectFilter(cf) + "\n";
				if (const Asset *fx = ref(m, "FXForCapture", "FXList"))
					behaviors += "    FXForCapture = " + fxList(*fx) + "\n";
				if (const Asset *fx = ref(m, "FXForRepair", "FXList"))
					behaviors += "    FXForRepair = " + fxList(*fx) + "\n";
				// (R6.9 (4)) what the announcer says to the engineer's player
				const std::string capture = evaName(m, "EvaEventForCapture"), repair = evaName(m, "EvaEventForRepair");
				if (!capture.empty())
					behaviors += "    EvaForCapture = " + capture + "\n";
				if (!repair.empty())
					behaviors += "    EvaForRepair = " + repair + "\n";
				// (R11.1 (2)) the building's status once captured (ObjectStatusToSet: NO_REFUND)
				const std::string captureStatus = flagNames(m.getFlags("ObjectStatusToSet", ObjectStatusWords), ObjectStatusNames);
				if (!captureStatus.empty())
					behaviors += "    CaptureStatus = " + captureStatus + "\n";
				behaviors += infiltration;
				ra3SlaughterLines(behaviors, t);	// OpenCNC (rules 4, E216 12-08, 9-3 SLAUGHTER) its keys (not inlined)
				behaviors += "  End\n";
				hasContainer = true;
				hasEngineerContain = true;
			}
		}
		else if (m.isType("ActivateModuleSpecialPower") && structuredGame(currentGame()) &&
		         activatedModule(t, m, "TemporaryOwnerSpecialPower").valid())
		{
			// (multi-game 1.3.17b) Command & Conquer 3, Kane's Wrath: an ActivateModuleSpecialPower is an ability's update
			// (into StartAbilityRange, facing its target) that switches on the modules it names (SpecialPowerModules) at the
			// target: RA3SpecialAbilityUpdate, its ChainedPower the power of the module it switches on (the Mastermind's,
			// the cultist's mind control: TemporaryOwnerSpecialPower). The order goes to the plain SpecialPower module of
			// its power (one without: a SpecialAbility of its own). (Those switching on others, the GDI snipers' airstrike,
			// Nod's radar jamming missile: not yet)
			const uint32_t spId = refId(m, "SpecialPowerTemplate", "SpecialPowerTemplate");
			const uint32_t chained = refId(activatedModule(t, m, "TemporaryOwnerSpecialPower"), "SpecialPowerTemplate", "SpecialPowerTemplate");
			if (!spId || !chained)
				res.skipped.push_back("Behaviors/ActivateModuleSpecialPower (no template)");
			else
			{
				auto ms = [&](const char *field) { return num(roundf(m.getFloat(field) * 1000)); };
				behaviors += "  Behavior = RA3SpecialAbilityUpdate ModuleTag_RA3SpecialAbility" + std::to_string(++weaponFireAbilities) + "\n";
				behaviors += ra3ParalyzeAbortLine(m);	// (rules 4, F-13)
				behaviors += "    SpecialPowerTemplate = " + specialPower(spId) + "\n";
				behaviors += "    StartAbilityRange = " + num(m.getFloat("StartAbilityRange", 10000000.0f)) + "\n";
				if (m.has("FaceTarget") && !m.getBool("FaceTarget", true))
					behaviors += "    FaceTarget = No\n";
				behaviors += "    UnpackTime = " + ms("UnpackTime") + "\n";
				rauMinimumUnpackLine(behaviors, m);
				behaviors += "    PackTime = " + ms("PackTime") + "\n";
				behaviors += "    ChainedPower = " + specialPower(chained) + "\n";
				behaviors += "  End\n";
				if (!plainPower(t, spId).valid())
				{
					behaviors += "  Behavior = SpecialAbility ModuleTag_RA3SpecialPower" + std::to_string(++specialPowers) + "\n";
					behaviors += "    SpecialPowerTemplate = " + specialPower(spId) + "\n";
					behaviors += "    UpdateModuleStartsAttack = Yes\n";
					behaviors += "    StartsReady = Yes\n";
					behaviors += "  End\n";
				}
			}
		}
		else if (m.isType("TemporaryOwnerSpecialPower") && structuredGame(currentGame()))
		{
			// (multi-game 1.3.17b) Command & Conquer 3, Kane's Wrath: mind control (switched on by an
			// ActivateModuleSpecialPower): CC3TemporaryOwnerSpecialPower, its Filter the activating power's targets
			const uint32_t spId = refId(m, "SpecialPowerTemplate", "SpecialPowerTemplate");
			const uint32_t by = activatingPower(t, m);
			if (!spId || !by)
				res.skipped.push_back("Behaviors/TemporaryOwnerSpecialPower (no template, or nothing switches it on)");
			else
			{
				behaviors += "  Behavior = CC3TemporaryOwnerSpecialPower ModuleTag_CC3TemporaryOwner" + std::to_string(++temporaryOwners) + "\n";
				behaviors += "    SpecialPowerTemplate = " + specialPower(spId) + "\n";
				const std::string filter = powerFilter(by);
				if (!filter.empty())
					behaviors += "    Filter = " + filter + "\n";
				if (m.getBool("AvailableAtStart", true))
					behaviors += "    StartsReady = Yes\n";
				behaviors += "  End\n";
			}
		}
		else if ((m.isType("CombineSpecialPower") || m.isType("UncombineSpecialPower")) && structuredGame(currentGame()))
		{
			// (multi-game 1.3.17c1) Command & Conquer 3, Kane's Wrath: the buzzers combine with a Scrin vehicle (the order goes
			// to a SpecialAbility of the power, its CC3CombineUpdate does it: Filter, the template's ObjectFilter, or the
			// module's CombineWithObjectFilter), the vehicle lets them go (CC3UncombineSpecialPower)
			const uint32_t spId = refId(m, "SpecialPowerTemplate", "SpecialPowerTemplate");
			const bool combine = m.isType("CombineSpecialPower");
			if (!spId)
				res.skipped.push_back(std::string("Behaviors/") + (combine ? "CombineSpecialPower" : "UncombineSpecialPower") + " (no template)");
			else if (combine)
			{
				behaviors += "  Behavior = SpecialAbility ModuleTag_RA3SpecialPower" + std::to_string(++specialPowers) + "\n";
				behaviors += "    SpecialPowerTemplate = " + specialPower(spId) + "\n";
				behaviors += "    UpdateModuleStartsAttack = Yes\n";
				const std::string voice = abilityVoice(t, spId);
				if (!voice.empty())
					behaviors += "    InitiateSound = " + voice + "\n";
				if (m.getBool("AvailableAtStart", true))
					behaviors += "    StartsReady = Yes\n";
				behaviors += "  End\n";
				behaviors += "  Behavior = CC3CombineUpdate ModuleTag_CC3Combine\n";
				behaviors += "    SpecialPowerTemplate = " + specialPower(spId) + "\n";
				const TokenObject own = m.object("CombineWithObjectFilter");
				const std::string filter = own.valid() && own.has("Rule") && own.getInt("Rule", 3) != 0 ? objectFilter(own) : powerFilter(spId);
				if (!filter.empty())
					behaviors += "    Filter = " + filter + "\n";
				behaviors += "  End\n";
			}
			else
			{
				behaviors += "  Behavior = CC3UncombineSpecialPower ModuleTag_CC3Uncombine\n";
				behaviors += "    SpecialPowerTemplate = " + specialPower(spId) + "\n";
				if (m.getBool("AvailableAtStart", true))
					behaviors += "    StartsReady = Yes\n";
				behaviors += "  End\n";
			}
		}
		else if (m.isType("SpecialPower") && chronoPower(t, refId(m, "SpecialPowerTemplate", "SpecialPowerTemplate")))
		{
			// (multi-game 1.3.17b) the plain SpecialPower module of the Mastermind's teleport: its RA3ChronoSpecialPower is the
			// power's module (below)
		}
		else if (m.isType("SpecialPower") || m.isType("ActivateModuleSpecialPower") || m.isType("MovementSpecialPower") ||
		         m.isType("ReturnToProducerSpecialPower") || m.isType("RecallUnitsSpecialPower"))
		{
			// (R5.9) an ability: the engine's SpecialAbility, a SpecialPowerModule (its reload, ready from the start: AvailableAtStart); what
			// it does: its update module (UpdateModuleStartsAttack), e.g. RA3ToggleAbilityUpdate. (R5.9 (4)) Its attribute
			// modifier on itself when it triggers (AttributeModifierAffectsSelf: SelfAttributeModifier); a
			// MovementSpecialPower moves the object too (RA3MovementAbilityUpdate, which triggers it); an
			// ActivateModuleSpecialPower's modules (the Tsunami tank's healing: it needs the modifier's status; the Athena
			// cannon's shield) are not switched on
			const uint32_t spId = refId(m, "SpecialPowerTemplate", "SpecialPowerTemplate");
			const bool movement = m.isType("MovementSpecialPower");
			if (!spId)
				res.skipped.push_back("Behaviors/SpecialPower (no template)");
			else
			{
				behaviors += "  Behavior = SpecialAbility ModuleTag_RA3SpecialPower" + std::to_string(++specialPowers) + "\n";
				behaviors += "    SpecialPowerTemplate = " + specialPower(spId) + "\n";
				behaviors += std::string("    UpdateModuleStartsAttack = ") + (movement || m.getBool("UpdateModuleStartsAttack", false) ? "Yes" : "No") + "\n";
				// (R5.12) what the unit says when told to use it
				const std::string voice = abilityVoice(t, spId);
				if (!voice.empty())
					behaviors += "    InitiateSound = " + voice + "\n";
				if (m.getBool("AttributeModifierAffectsSelf", false))
					if (const Asset *am = ref(m, "AttributeModifier", "AttributeModifier"))
						appendTaggedModifier(behaviors, "    SelfAttributeModifier = ", am, 0, "\n");
				ra3IdleWhenStartingLine(behaviors, m);	// OpenCNC (rules 4, E204 12-08, 8f-1: POWER_NUGGET) not inlined (Importer::object's frame)
				// (2026-10-31, test5) the TimedOpacityUpdate it switches on (its Modules' ModuleId): the object see-through
				// that much for Duration (the Shinobi's smoke bomb: half for 10 s; the original's f5304-5455)
				if (m.isType("ActivateModuleSpecialPower"))
					for (const TokenObject &mod : m.list("Modules"))
						for (const TokenObject &b : t.list("Behaviors"))
							if (b.isType("TimedOpacityUpdate") && b.getU32("id") != 0 && b.getU32("id") == mod.getU32("ModuleId"))
							{
								behaviors += "    RA3SelfOpacity = " + num(b.getFloat("Opacity", 1)) + "\n";
								behaviors += "    RA3SelfOpacityTime = " + num(roundf(b.getFloat("Duration", 0) * 1000)) + "\n";
							}
				// (R6.7) on the objects around where it goes off (AttributeModifierRange; AffectAllies: the allies, the
				// player's own too; AffectEvil taken as the enemies: the Emperor's Rage)
				if (!m.getBool("AttributeModifierAffectsSelf", false) && m.getFloat("AttributeModifierRange") > 0)
					if (const Asset *am = ref(m, "AttributeModifier", "AttributeModifier"))
					{
						std::string affects;
						if (m.getBool("AffectAllies", true))
							affects += " ALLIES";
						if (m.getBool("AffectEvil", false))
							affects += " ENEMIES";
						if (!affects.empty())
						{
							appendTaggedModifier(behaviors, "    RA3AreaModifier = ", am, 0, "\n");
							behaviors += "    RA3AreaModifierRange = " + num(m.getFloat("AttributeModifierRange")) + "\n";
							behaviors += "    RA3AreaModifierAffects =" + affects + "\n";
							// OpenCNC (rules 4, E146 12-04, PPW-4: 737F00's filters, E1; the user's 12-01 test: the enemy's too) what it takes,
							// any player's (AttributeModifierAffects); read only under rules 4 (GGC_RA3_PP_AREAMOD_FILTER_OLD)
							const TokenObject amf = m.object("AttributeModifierAffects");
							if (amf.valid())
								behaviors += "    RA3AreaModifierFilter = " + objectFilter(amf) + "\n";
						}
					}
				behaviors += leechKeys(m);	// OpenCNC (rules 4, E146 12-04, PPW-1: the Emperor's Rage's ranks 2 / 3)
				// OpenCNC (rules 4, E146 12-04, spec B: SpecialPower.xsd DisabledTypesToIgnore +0x54, default HELD, 70AB10) the ones that are not
				// HELD alone (the time belt's HELD PARALYZED, GenericUnpackPower's none), as the engine's names (USER_PARALYZED as PARALYZED,
				// INFILTRATED as HACKED, TEMPORARILY_BUSY none); read only under rules 4 (GGC_RA3_PP_DISABLEPAUSE_OLD)
				if (m.has("DisabledTypesToIgnore"))
				{
					const std::vector<uint32_t> bits = m.getFlags("DisabledTypesToIgnore", DisabledTypeWords);
					std::string ignore;
					for (int b = 0; b < (int)DisabledTypeWords * 32; ++b)
						if (flagSet(bits, b))
							if (const char *mapped = engineDisabledName(enumName(DisabledTypeNames, b)))
							{
								const std::string e(mapped);
								const std::string full = e == "DEFAULT" ? std::string("DEFAULT") : "DISABLED_" + e;
								if ((ignore + " ").find(" " + full + " ") == std::string::npos)
									ignore += " " + full;
							}
					if (ignore != " DISABLED_HELD")
						behaviors += "    RA3DisabledTypesToIgnore =" + (ignore.empty() ? std::string(" NONE") : ignore) + "\n";
					rauSpecialPowerBusyIgnoreLine(behaviors, m);
				}
				if (m.getBool("StartsPaused", false))
					behaviors += "    StartsPaused = Yes\n";
				if (m.getBool("AvailableAtStart", true))
					behaviors += "    StartsReady = Yes\n";
				// (R6.6) an aircraft's return button, an airfield's recall
				if (m.isType("ReturnToProducerSpecialPower"))
					behaviors += "    RA3ReturnToProducer = Yes\n";
				if (m.isType("RecallUnitsSpecialPower"))
				{
					behaviors += "    RA3RecallUnits = Yes\n";
					ra3EmitRecallExtraLines(behaviors, m);
				}
				behaviors += "  End\n";
				if (movement)
				{
					// MovementType: NONE, STRAIGHT_AHEAD, TARGETED
					behaviors += "  Behavior = RA3MovementAbilityUpdate ModuleTag_RA3Movement" + std::to_string(specialPowers) + "\n";
					behaviors += "    SpecialPowerTemplate = " + specialPower(spId) + "\n";
					behaviors += std::string("    Targeted = ") + (m.getInt("MovementType", 0) != 0 ? "Yes" : "No") + "\n";
					behaviors += "    Duration = " + num(roundf(m.getFloat("Duration") * 1000)) + "\n";
					behaviors += "    BusyDurationOnExit = " + num(roundf(m.getFloat("BusyDurationOnExit") * 1000)) + "\n";
					std::string conditions;
					const std::vector<uint32_t> mc = m.getFlags("ModelCondition", ModelConditionWords);
					for (const EnumName *e = ModelConditionNames; e->name; ++e)
						if (flagSet(mc, e->value) && (!opt.knowsModelCondition || opt.knowsModelCondition(e->name)))
							conditions += std::string(" ") + e->name;
					if (!conditions.empty())
						behaviors += "    Conditions =" + conditions + "\n";
					const std::string statuses = flagNames(m.getFlags("ObjectStatus", ObjectStatusWords), ObjectStatusNames);
					if (!statuses.empty())
						behaviors += "    Status = " + statuses + "\n";
					if (m.has("LocomotorSet"))
					{
						const int ls = m.getInt("LocomotorSet", -1);
						for (const EnumName *e = LocomotorSetTypeNames; e->name; ++e)
							if (e->value == ls && ls >= 0 && strcmp(e->name, "INVALID") != 0)
								behaviors += std::string("    LocomotorSet = SET_") + e->name + "\n";
					}
					behaviors += "  End\n";
				}
			}
		}
		else if (m.isType("LiftObjectUpdate"))
		{
			// (R5.10) Yuriko's psychic crush holds and lifts its target: RA3LiftObjectUpdate
			++liftUpdates;
			behaviors += "  Behavior = RA3LiftObjectUpdate ModuleTag_RA3Lift" + (liftUpdates > 1 ? std::to_string(liftUpdates) : std::string()) + "\n";
			behaviors += "    LiftVelocity = " + num(m.getFloat("LiftVelocity", 4)) + "\n";
			behaviors += "    MaxElevation = " + num(m.getFloat("MaxElevationFromGround", 200)) + "\n";
			behaviors += "    MaxTimeLifted = " + num(roundf(m.getFloat("MaxTimeLifted", 1) * 1000)) + "\n";
			// (P2) each hold adds this much to how long it is held (MaxTimeLifted at most)
			behaviors += "    TimeIncrement = " + num(roundf(m.getFloat("TimeIncrement", 0) * 1000)) + "\n";
			ra3EmitLiftObjectPart5Lines(behaviors, m);
			behaviors += "  End\n";
		}
		else if (m.isType("GrapplingHookUpdate"))
		{
			// (R5.10) the Apocalypse's harpoon pulls in what it hooks: RA3GrapplingHookUpdate
			behaviors += "  Behavior = RA3GrapplingHookUpdate ModuleTag_RA3GrapplingHook\n";
			behaviors += "    PullRate = " + num(m.getFloat("PullRate", 40)) + "\n";
			if (const Asset *w1 = ref(m, "SingleFireWeapon", "WeaponTemplate"))
				behaviors += "    SingleFireWeapon = " + weapon(*w1) + "\n";
			if (const Asset *w2 = ref(m, "ContinuousFireWeapon", "WeaponTemplate"))
				behaviors += "    ContinuousFireWeapon = " + weapon(*w2) + "\n";
			behaviors += "    ContinuousFireWeaponDelay = " + ra3TruncatedMs(m.getFloat("ContinuousFireWeaponDelay", 0.5f)) + "\n";
			const TokenObject validation = m.object("ObjectStatusValidation");
			const std::string required = validation.valid() ? flagNames(validation.getFlags("RequiredStatus", ObjectStatusWords), ObjectStatusNames) : "";
			if (!required.empty())
				behaviors += "    RequiredStatus = " + required + "\n";
			behaviors += "  End\n";
		}
		else if (m.isType("LinearDamageUpdate") || m.isType("CircularDamageUpdate"))
		{
			// (R5.10) a sweep its weapon starts (ActivateLinearDamageNugget / ActivateCircularDamageNugget): RA3SweepDamageUpdate
			const bool circle = m.isType("CircularDamageUpdate");
			behaviors += "  Behavior = RA3SweepDamageUpdate ModuleTag_RA3Sweep" + std::to_string(++sweeps) + "\n";
			behaviors += std::string("    Shape = ") + (circle ? "CIRCLE" : "LINE") + "\n";
			if (circle)
			{
				behaviors += "    MaxRadius = " + num(m.getFloat("MaxRadius", 100)) + "\n";
				// (2026-10-29) its SweepFX round the ring: ArcDistance apart, every FXTimeout (a Time: seconds)
				behaviors += "    ArcDistance = " + num(m.getFloat("ArcDistance", 10)) + "\n";
				behaviors += "    FXTimeout = " + num(roundf(m.getFloat("FXTimeout", 0.25f) * 1000)) + "\n";
				// (CircularDamageUpdateOptionsType: ONLY_ON_WATER, its only one)
				if (flagSet(m.getFlags("Flags", 1), 0))
					behaviors += "    OnlyOnWater = Yes\n";
				const TokenObject f = m.object("ObjectFilter");
				if (f.valid())
					behaviors += "    Filter = " + objectFilter(f) + "\n";
			}
			else
			{
				behaviors += "    StartOffset = " + num(m.getFloat("StartDistanceOffset", 0)) + "\n";
				behaviors += "    Radius = " + num(m.getFloat("Radius", 10)) + "\n";
				behaviors += "    Length = " + num(m.getFloat("Length", 100)) + "\n";
				// (a Velocity: stored as a second's / 5, tools/sage/decode.py: the Dolphin's 170 as 34)
				behaviors += "    Speed = " + num(m.getFloat("Speed", 0.2f) * 5.0f) + "\n";
				rauLinearDamageExtraLines(behaviors, m);
				// (2026-10-29) its front's SweepFX on the ground or at the start's height (the Dolphin's: FollowTerrain false)
				if (!m.getBool("FollowTerrain", true))
					behaviors += "    FollowTerrain = No\n";
			}
			if (const Asset *w = ref(m, "SweepWeapon", "WeaponTemplate"))
				behaviors += "    SweepWeapon = " + weapon(*w) + "\n";
			if (const Asset *fx = ref(m, "SweepFXList", "FXList"))
				behaviors += "    SweepFX = " + fxList(*fx) + "\n";
			const TokenObject validation = m.object("ObjectStatusValidation");
			if (validation.valid())
			{
				const std::string required = flagNames(validation.getFlags("RequiredStatus", ObjectStatusWords), ObjectStatusNames);
				const std::string forbidden = flagNames(validation.getFlags("ForbiddenStatus", ObjectStatusWords), ObjectStatusNames);
				if (!required.empty())
					behaviors += "    RequiredStatus = " + required + "\n";
				if (!forbidden.empty())
					behaviors += "    ForbiddenStatus = " + forbidden + "\n";
			}
			behaviors += "  End\n";
		}
		else if (m.isType("DieOnProducerDeathUpdate"))
		{
			// (R6.6) dies with what made it (the Aircraft carrier's drones: their carrier), or when it is disabled
			behaviors += "  Behavior = RA3DieOnProducerDeath ModuleTag_RA3DieOnProducerDeath\n";
			if (m.getBool("DieOnProducerDisabled"))
				behaviors += "    DieOnProducerDisabled = Yes\n";
			behaviors += "  End\n";
		}
		else if (m.isType("LoseHealthUpdate"))
		{
			// (R5.10) health lost while a toggle is on (the Kirov's afterburners, the Dreadnought's rapid launch):
			// RA3LoseHealthUpdate (HealthTrigger: not yet)
			behaviors += "  Behavior = RA3LoseHealthUpdate ModuleTag_RA3LoseHealth\n";
			behaviors += "    DamagePerSecond = " + num(m.getFloat("DamagePerSecond", 100)) + "\n";
			// OpenCNC (rules 4, E153 12-05, package 9 Kirov: BHR-5 / R45C-6; 6F3820 / 6F3890 E1) HealthTrigger as the data holds it
			// (the Kirov's 0 %, the Dreadnought's 101 %): RA3HealthTrigger, read under rules 4 only (GGC_RA3_LOSEHEALTH_TICK_OLD;
			// ra3HealthTriggerLine: Importer::object's frame not made bigger)
			ra3HealthTriggerLine(behaviors, m);
			behaviors += std::string("    DeathType = ") + deathType(m.getInt("DeathType", 1)) + "\n";
			const TokenObject validation = m.object("ObjectStatusValidation");
			if (validation.valid())
			{
				const std::string required = flagNames(validation.getFlags("RequiredStatus", ObjectStatusWords), ObjectStatusNames);
				const std::string forbidden = flagNames(validation.getFlags("ForbiddenStatus", ObjectStatusWords), ObjectStatusNames);
				if (!required.empty())
					behaviors += "    RequiredStatus = " + required + "\n";
				if (!forbidden.empty())
					behaviors += "    ForbiddenStatus = " + forbidden + "\n";
			}
			behaviors += "  End\n";
		}
		else if (m.isType("SpiderHoleUpdate"))
		{
			// (R5.10) the tank buster's hole: its IN_SPIDER_HOLE armor set while it is dug in (RA3SpiderHoleUpdate); (IDA round
			// 16, 16.1.5: 458EE0) its scan for the vehicles on top of it: Radius, ScanFrequency, ObjectFilter
			behaviors += "  Behavior = RA3SpiderHoleUpdate ModuleTag_RA3SpiderHole\n";
			if (m.getFloat("Radius") > 0)
				behaviors += "    Radius = " + num(m.getFloat("Radius")) + "\n";
			if (m.getFloat("ScanFrequency") > 0)
				behaviors += "    ScanFrequency = " + num(roundf(m.getFloat("ScanFrequency") * 1000)) + "\n";
			const TokenObject sf = m.object("ObjectFilter");
			if (sf.valid())
				behaviors += "    Filter = " + objectFilter(sf) + "\n";
			behaviors += "  End\n";
		}
		else if (m.isType("SecondaryDamageTracker"))
		{
			// (R5.10) the cold an object can take (the Cryocopter's beam): RA3SecondaryDamageTracker; each EffectInfo a part
			// of the full health with its attribute modifier, OnEnterDisable, SetUpgradedArmor (the SECONDARY_DAMAGE armor
			// set). Not yet: OnEnterCancelSpecialAbilities (the disabling pauses them), Options, its Color
			// (rules 4, E187 12-07, NBM-7) OnEnterCancelSpecialAbilities (CANCEL) and Options DIE_ON_ENTER (DIE) now (ra3ColdEffectFlags);
			// its Color not
			behaviors += "  Behavior = RA3SecondaryDamageTracker ModuleTag_RA3SecondaryDamage\n";
			behaviors += "    UpdateDuration = " + num(roundf(m.getFloat("UpdateDuration", 1) * 1000)) + "\n";
			behaviors += "    DissipateAmount = " + std::to_string(m.getU32("DissipateAmount")) + "\n";
			behaviors += "    MaxDamageClamp = " + num(m.getFloat("MaxDamageClampScaler", 1.25f) * 100) + "%\n";
			for (const TokenObject &ei : m.list("EffectInfo"))
			{
				const Asset *am = ref(ei, "AttributeModifier", "AttributeModifier");
				behaviors += "    Effect = " + num(ei.getFloat("Fraction")) + " " + (am ? am->instanceName() : std::string("NONE"));
				if (ei.getBool("OnEnterDisable"))
					behaviors += " DISABLE";
				if (ei.getBool("SetUpgradedArmor"))
					behaviors += " ARMOR";
				ra3ColdEffectFlags(behaviors, ei);	// (rules 4, E187 12-07, NBM-7) CANCEL, DIE
				behaviors += "\n";
			}
			const TokenObject validation = m.object("ObjectStatusValidation");
			if (validation.valid())
			{
				const std::string forbidden = flagNames(validation.getFlags("ForbiddenStatus", ObjectStatusWords), ObjectStatusNames);
				if (!forbidden.empty())
					behaviors += "    ForbiddenStatus = " + forbidden + "\n";
			}
			behaviors += "  End\n";
		}
		else if (m.isType("PrematureDischargeSpecialPower"))
		{
			// (R5.10) the Wave-force artillery's discharge: the engine's SpecialAbility (the power's reload) and what it does,
			// RA3PrematureDischargeUpdate (the shot now, in proportion to the charge)
			const uint32_t spId = refId(m, "SpecialPowerTemplate", "SpecialPowerTemplate");
			if (!spId)
				res.skipped.push_back("Behaviors/PrematureDischargeSpecialPower (no template)");
			else
			{
				behaviors += "  Behavior = SpecialAbility ModuleTag_RA3SpecialPower" + std::to_string(++specialPowers) + "\n";
				behaviors += "    SpecialPowerTemplate = " + specialPower(spId) + "\n";
				behaviors += "    UpdateModuleStartsAttack = No\n    StartsReady = Yes\n  End\n";
				behaviors += "  Behavior = RA3PrematureDischargeUpdate ModuleTag_RA3PrematureDischarge\n";
				behaviors += "    SpecialPowerTemplate = " + specialPower(spId) + "\n";
				behaviors += "  End\n";
			}
		}
		else if (m.isType("MagneticEffectUpdate"))
		{
			// (R5.10) the Assault destroyer's black hole armor: RA3MagneticEffectUpdate (what is around it drawn to it)
			behaviors += "  Behavior = RA3MagneticEffectUpdate ModuleTag_RA3MagneticEffect\n";
			behaviors += "    Radius = " + num(m.getFloat("Radius", 250)) + "\n";
			const TokenObject validation = m.object("ObjectStatusValidation");
			const std::string required = validation.valid() ? flagNames(validation.getFlags("RequiredStatus", ObjectStatusWords), ObjectStatusNames) : "";
			if (!required.empty())
				behaviors += "    RequiredStatus = " + required + "\n";
			const TokenObject f = m.object("ObjectFilter");
			if (f.valid())
				behaviors += "    Filter = " + objectFilter(f) + "\n";
			const char *victimStatus = m.has("VictimStatusToSet") ? enumName(ObjectStatusNames, m.getInt("VictimStatusToSet")) : "MAGNETIZED";
			if (victimStatus)
				behaviors += std::string("    VictimStatus = ") + victimStatus + "\n";
			ra3MagneticEffectLines(behaviors, m);	// OpenCNC (rules 4, E178 12-06, NBM-11)
			behaviors += "  End\n";
		}
		else if (m.isType("ShieldSphereUpdate") || m.isType("YurikoShieldSphereUpdate"))
		{
			// (R5.10) the Athena cannon's shield: RA3ShieldSphereUpdate, switched on by the ActivateModuleSpecialPower naming it
			// (its Modules' ModuleId; the only one, if none names it)
			uint32_t spId = 0;
			int activators = 0;
			uint32_t onlyOne = 0;
			for (const TokenObject &a : t.list("Behaviors"))
				if (a.isType("ActivateModuleSpecialPower"))
				{
					++activators;
					onlyOne = refId(a, "SpecialPowerTemplate", "SpecialPowerTemplate");
					for (const TokenObject &mod : a.list("Modules"))
						if (m.getU32("id") != 0 && mod.getU32("ModuleId") == m.getU32("id"))
							spId = onlyOne;
				}
			if (!spId && activators == 1)
				spId = onlyOne;
			if (!spId)
				res.skipped.push_back("Behaviors/ShieldSphereUpdate (nothing switches it on)");
			else
			{
				++shieldSpheres;
				behaviors += "  Behavior = RA3ShieldSphereUpdate ModuleTag_RA3ShieldSphere" + (shieldSpheres > 1 ? std::to_string(shieldSpheres) : std::string()) + "\n";
				behaviors += "    SpecialPowerTemplate = " + specialPower(spId) + "\n";
				behaviors += "    RadiusMin = " + num(m.getFloat("RadiusMin", 10)) + "\n";
				behaviors += "    RadiusMax = " + num(m.getFloat("RadiusMax", 40)) + "\n";
				behaviors += "    Duration = " + num(roundf(m.getFloat("Duration", 10) * 1000)) + "\n";
				behaviors += "    MaxDamage = " + num(m.getFloat("MaxDamage", 0)) + "\n";
				const std::string notAbsorbed = engineDamageNames(flagNames(m.getFlags("DamageTypesNotToAbsorb", 4), DamageTypeNames));
				if (!notAbsorbed.empty())
					behaviors += "    NotAbsorbed = " + notAbsorbed + "\n";
				const std::string status = flagNames(m.getFlags("ObjectStatus", ObjectStatusWords), ObjectStatusNames);
				if (!status.empty())
					behaviors += "    Status = " + status + "\n";
				// (R10.18) the model condition while it is up (the Athena's dome)
				const std::string conditions = flagNames(m.getFlags("ModelCondition", ModelConditionWords), ModelConditionNames);
				if (!conditions.empty())
					behaviors += "    ModelCondition = " + conditions + "\n";
				// (R10.18) what of the model is the dome (what hangs off this bone), and its size (Uprising SphereModuleUpdate.xsd: SphereBoneName / SphereSizeMultiplier)
				const std::string bone = m.has("SphereBoneName") ? m.getString("SphereBoneName") : m.getString("ShieldBoneName");
				if (!bone.empty())
					behaviors += "    ShieldBone = " + bone + "\n";
				const float shieldSz = m.has("SphereSizeMultiplier") ? m.getFloat("SphereSizeMultiplier", 1.0f) : m.getFloat("ShieldSizeMultiplier", 1.0f);
				behaviors += "    ShieldSize = " + num(shieldSz) + "\n";
				ra3EmitShieldSpherePart5Lines(behaviors, m);
				// (ShieldSphereUpdateOptionFlag: ALLOW_ALLIES_PROJECTTILE_GOTHROUGH, its only one)
				if (flagSet(m.getFlags("Options", 1), 0))
					behaviors += "    AlliesPass = Yes\n";
				const TokenObject f = m.object("ObjectFilter");
				if (f.valid())
					behaviors += "    Filter = " + objectFilter(f) + "\n";
				const TokenObject inside = m.object("IgnoreInsideToInsideCheck");
				if (inside.valid())
					behaviors += "    InsideFilter = " + objectFilter(inside) + "\n";
				ra3ShieldSphereLines(behaviors, m);	// OpenCNC (rules 4, E178 12-06, R44C-7 / NBM-12)
				behaviors += "  End\n";
			}
		}
		else if (m.isType("TiberiumField") && cc3Economy())
		{
			// (multi-game 1.4.1) a Tiberium field: CC3TiberiumField (its crystals, ThingToSpawn, laid out over Radius in
			// FieldResolution steps, StartingFieldMoney's worth, growing back by CrystalGrowthRate a second up to MaxFieldMoney);
			// with the crystal's worth and growth (its TiberiumCrystal: NumBoxes, ValuePerBox, GrowthStages,
			// TimeBetweenGrowthStages)
			const Asset *crystal = ref(m, "ThingToSpawn", "GameObject");
			if (!crystal && opt.find)
				crystal = opt.find("GameObject", m.getId("ThingToSpawn"));
			TokenObject grows;
			if (crystal && crystal->data)
				for (const TokenObject &n : TokenObject::root(*crystal).list("Behaviors"))
					if (n.isType("TiberiumCrystal"))
						grows = n;
			if (!grows.valid())
				res.skipped.push_back("Behaviors/TiberiumField (no crystal to grow)");
			else
			{
				behaviors += "  Behavior = CC3TiberiumField ModuleTag_CC3TiberiumField\n";
				behaviors += "    Crystal = " + createdObject(*crystal) + "\n";
				behaviors += "    CrystalBoxes = " + std::to_string(grows.getU32("NumBoxes", 1)) + "\n";
				behaviors += "    CrystalBoxValue = " + std::to_string(grows.getU32("ValuePerBox", 0)) + "\n";
				behaviors += "    CrystalStages = " + std::to_string(std::max<uint32_t>(grows.getU32("GrowthStages", 1), 1)) + "\n";
				behaviors += "    StageTime = " + num(roundf(grows.getFloat("TimeBetweenGrowthStages", 5) * 1000)) + "\n";
				behaviors += "    Radius = " + num(m.getFloat("Radius")) + "\n";
				behaviors += "    FieldResolution = " + std::to_string(m.getInt("FieldResolution", 40)) + "\n";
				behaviors += "    SpawnOffset = " + num(m.getFloat("SpawnOffset")) + "\n";
				behaviors += "    StartingFieldMoney = " + std::to_string(m.getInt("StartingFieldMoney")) + "\n";
				behaviors += "    MaxFieldMoney = " + std::to_string(m.getInt("MaxFieldMoney")) + "\n";
				behaviors += "    CrystalGrowthRate = " + std::to_string(m.getInt("CrystalGrowthRate")) + "\n";
				if (m.getBool("KillWhenEmptyAndFinishedSpawning"))
					behaviors += "    KillWhenEmptyAndFinishedSpawning = Yes\n";
				if (m.getBool("AllowStartingFieldCrystalsToGrow"))
					behaviors += "    AllowStartingFieldCrystalsToGrow = Yes\n";
				behaviors += "  End\n";
			}
		}
		else if (m.isType("TiberiumCrystal") && cc3Economy())
		{
			// (multi-game 1.4.1) a Tiberium crystal: one of the engine's supply warehouses (its field gives it its boxes, NumBoxes
			// when full, each worth ValuePerBox: RA3DeliveryAmount), gone when it is harvested empty; a harvester at a time
			behaviors += "  Behavior = SupplyWarehouseDockUpdate ModuleTag_RA3Dock\n";
			behaviors += "    NumberApproachPositions = 1\n    AllowsPassthrough = No\n";
			behaviors += "    StartingBoxes = " + std::to_string(m.getU32("NumBoxes", 1)) + "\n";
			behaviors += "    DeleteWhenEmpty = Yes\n";
			behaviors += "    RA3DeliveryAmount = " + std::to_string(m.getU32("ValuePerBox", 0)) + "\n";
			behaviors += "  End\n";
			behaviors += "  Behavior = SupplyWarehouseCreate ModuleTag_RA3DockCreate\n  End\n";
		}
		else if (m.isType("SupplyCenterDockUpdate") && cc3Economy())
		{
			// (multi-game 1.4.1) a refinery: the engine's supply center (where its harvesters wait: NumberApproachPositions,
			// -1 as many as come; AllowsPassthrough), a harvester docked at least MinDockTime (CC3MinDockTime)
			behaviors += "  Behavior = SupplyCenterDockUpdate ModuleTag_CC3Dock\n";
			behaviors += "    NumberApproachPositions = " + std::to_string(m.getInt("NumberApproachPositions", -1)) + "\n";
			behaviors += std::string("    AllowsPassthrough = ") + (m.getBool("AllowsPassthrough", true) ? "Yes" : "No") + "\n";
			if (m.getFloat("MinDockTime") > 0)
				behaviors += "    CC3MinDockTime = " + num(roundf(m.getFloat("MinDockTime") * 1000)) + "\n";
			behaviors += "  End\n";
		}
		else if (m.isType("SupplyCenterCreate") && cc3Economy())
		{
			// (multi-game 1.4.1) a refinery the player's harvesters know of
			behaviors += "  Behavior = SupplyCenterCreate ModuleTag_CC3DockCreate\n  End\n";
		}
		else if (m.isType("DistributedMoney") && cc3Economy())
		{
			// (multi-game 1.4.1) a storage building (the refineries, the silos): CC3DistributedMoney
			behaviors += "  Behavior = CC3DistributedMoney ModuleTag_CC3DistributedMoney\n";
			behaviors += "    Capacity = " + std::to_string(m.getU32("Capacity", 1)) + "\n";
			behaviors += "    OnDieSpawnPercentage = " + num(m.getFloat("OnDieSpawnPercentage", 1) * 100) + "%\n";
			if (const char *death = enumName(DeathTypeNames, m.getInt("RedistributeMoneyOnDeathType", -1)))
				behaviors += std::string("    RedistributeMoneyOnDeathType = ") + death + "\n";
			behaviors += "  End\n";
		}
		else if (m.isType("QueueDock"))
		{
			// (R6.1) a dock miners queue at: an ore mine's (with its OreNodeBehavior: the engine's SupplyWarehouseDockUpdate,
			// a trip worth DeliveryAmount, MaximumGatheredValue in all, then DeliveryAmountWhenEmpty without end; a miner
			// is at it for the mine's four times), else a refinery's (SupplyCenterDockUpdate). Its bones: DockStart,
			// DockAction, DockEnd and the waiting places QueueBonePrefix01...; (the miner module) TurnTableBoneName: the
			// turntable that turns the miner about (RA3TurnTableBone), the ore mine's crane (OreNodeBehavior's times and
			// animations: RA3DeliveryTime...)
			TokenObject node;
			// (the dock package W1) the object's assisted placement, for DockCanGoDirect (81F0F0): an ore node's
			// AssistedPlacementInfoBehavior (its SuggestedOffset, a Vector3), a refinery's AssistedPlacementBehavior
			std::string placement;
			for (const TokenObject &n : t.list("Behaviors"))
			{
				if (n.isType("OreNode"))
					node = n;
				else if (n.isType("AssistedPlacementInfoBehavior"))
				{
					const uint32_t off = n.offset("SuggestedOffset");
					if (off)
						placement += "    RA3PlacementInfo = Yes\n    RA3PlacementOffset = X:" + num(n.floatAt(off)) + " Y:" + num(n.floatAt(off + 4)) +
						             " Z:" + num(n.floatAt(off + 8)) + "\n";
				}
				else if (n.isType("AssistedPlacementBehavior"))
					placement += "    RA3AssistedPlacement = Yes\n";
			}
			// (rules 4, base package 1 / M-43) the rest of those two modules, for the interface (assistedPlacementKeys)
			for (const TokenObject &n : t.list("Behaviors"))
				placement += assistedPlacementKeys(n);
			const std::string queue = m.getString("QueueBonePrefix");
			const std::string table = m.getString("TurnTableBoneName");
			// (the miner module: onto the turntable, inside the dock's shape: an ore mine's platform)
			const std::string dockBones = std::string("    NumberApproachPositions = 5\n    AllowsPassthrough = ") +
				(table.empty() ? "No" : "Yes") + "\n" +
				(queue.empty() ? std::string() : "    ApproachBonePrefix = " + queue + "\n") +
				(table.empty() ? std::string() : "    RA3TurnTableBone = " + table + "\n") + placement;
			if (node.valid())
			{
				const float amount = std::max(1.0f, (float)node.getInt("DeliveryAmount", 1000));
				const int trips = (int)ceilf(node.getInt("MaximumGatheredValue", 20000) / amount);
				const float dockTime = node.getFloat("MoveToExtractTime", 1) + node.getFloat("ExtractTime", 1) +
				                       node.getFloat("MoveToDeliverTime", 1) + node.getFloat("DeliveryTime", 1);
				behaviors += "  Behavior = SupplyWarehouseDockUpdate ModuleTag_RA3Dock\n" + dockBones;
				behaviors += "    StartingBoxes = " + std::to_string(trips) + "\n";
				behaviors += "    DeleteWhenEmpty = No\n";
				behaviors += "    RA3DeliveryAmount = " + std::to_string((int)amount) + "\n";
				behaviors += "    RA3DeliveryAmountWhenEmpty = " + std::to_string(node.getInt("DeliveryAmountWhenEmpty", 0)) + "\n";
				behaviors += "    RA3CashMultiplier = " + num(node.getFloat("CashMultiplier", 1) * 100) + "%\n";
				behaviors += "    RA3ActionTime = " + num(roundf(dockTime * 1000)) + "\n";
				behaviors += "    RA3DeliveryTime = " + num(roundf(std::max(1.0f / 30.0f, node.getFloat("DeliveryTime", 1)) * 1000)) + "\n";
				behaviors += "    RA3MoveToExtractTime = " + num(roundf(node.getFloat("MoveToExtractTime", 1) * 1000)) + "\n";
				behaviors += "    RA3ExtractTime = " + num(roundf(node.getFloat("ExtractTime", 1) * 1000)) + "\n";
				behaviors += "    RA3MoveToDeliverTime = " + num(roundf(node.getFloat("MoveToDeliverTime", 1) * 1000)) + "\n";
				const std::pair<const char *, const char *> craneStates[] = { {"DeliveryAnimation", "RA3DeliveryCondition"},
					{"ReturnAnimation", "RA3ReturnCondition"}, {"ExtractAnimation", "RA3ExtractCondition"},
					{"MoveBackAnimation", "RA3MoveBackCondition"} };
				for (const auto &cs : craneStates)
					if (const char *cond = node.has(cs.first) ? enumName(ModelConditionNames, node.getInt(cs.first, -1)) : nullptr)
						behaviors += std::string("    ") + cs.second + " = " + cond + "\n";
				behaviors += "  End\n";
				behaviors += "  Behavior = SupplyWarehouseCreate ModuleTag_RA3DockCreate\n  End\n";
			}
			else
			{
				behaviors += "  Behavior = SupplyCenterDockUpdate ModuleTag_RA3Dock\n" + dockBones + "  End\n";
				behaviors += "  Behavior = SupplyCenterCreate ModuleTag_RA3DockCreate\n  End\n";
			}
		}
		else if (m.isType("OreNode") || m.isType("OreMiner"))
		{
			// (R6.1) with the dock above; a miner's: its AI (below)
		}
		else if (m.isType("StructureUnpackUpdate") || m.isType("UnitUnpackUpdate"))
		{
			// (R6.4) once put down by a construction yard: under construction for UnpackTime (RA3StructureUnpackUpdate)
			behaviors += "  Behavior = RA3StructureUnpackUpdate ModuleTag_RA3Unpack\n    UnpackTime = " +
			             num(roundf(m.getFloat("UnpackTime") * 1000)) + "\n";
			// (S-A3; IDA R34-06, E2: seconds as the original's frames, truncated; G STAND-IN 1) rules 4: UnpackTimeR4 (1.5 s:
			// 22 frames, before 23; 2.5 s: 37, before 38; the whole seconds of the $..._LOCAL_UNPACK_TIME defines as they
			// were). RA3StructureUnpackUpdate reads it unless GGC_RA3_TIME_TRUNC_OLD=1
			if (m.getFloat("UnpackTime") > 0)
				behaviors += "    UnpackTimeR4 = " + ra3TruncatedMs(m.getFloat("UnpackTime")) + "\n";
			if (m.isType("UnitUnpackUpdate"))
				ra3UnitUnpackLines(behaviors, m);
			behaviors += "  End\n";
		}
		else if (m.isType("BuildingDestruction"))
		{
			// (R6.4 (3)) destroyed (not sold): each Item's FX at the bones BonePrefix01, 02, ... (RA3BuildingDestruction).
			// OpenCNC (rules 4, E48 11-27, M-31 = base package 2b; R39-02, E1 + E3) and the debris objects: every Item again, in
			// its order, as RA3Debris = <BonePrefix> <CreationObject (the logic object a piece makes when it breaks; the object
			// itself imported last, by RA3Game's prepareMap, so that the others' template numbers stay), None without one>
			// <FlingVelocity>, its pieces at the bones <BonePrefix>01, 02 ...; RA3DebrisPerSecond = the module's
			// MaxDebrisCloudsPerSecond (2 unless the data says). The module as before: when an Item has an FX
			const std::string mux = dieMux(m.object("DieMuxData"));
			std::string items;
			std::vector<std::pair<std::string, std::pair<const Asset *, float> > > debris;
			for (const TokenObject &it : m.list("Item"))
			{
				const std::string prefix = it.getString("BonePrefix");
				const Asset *fx = ref(it, "FX", "FXList");
				if (!prefix.empty() && fx)
					items += "    Item = " + prefix + " " + fxList(*fx) + "\n";
				const Asset *co = ref(it, "CreationObject", "GameObject");
				if (!co && opt.find && it.getId("CreationObject"))
					co = opt.find("GameObject", it.getId("CreationObject"));
				if (!prefix.empty())
					debris.push_back(std::make_pair(prefix, std::make_pair(co, it.getFloat("FlingVelocity", 1.0f))));
			}
			if (!mux.empty() && !items.empty())
			{
				std::string pieces;
				for (const auto &d : debris)
					pieces += "    RA3Debris = " + d.first + " " + (d.second.first ? objectName(d.second.first->instanceName()) : std::string("None")) +
					          " " + num(d.second.second) + "\n";
				if (!pieces.empty())
					pieces += "    RA3DebrisPerSecond = " + rawNum(m.getFloat("MaxDebrisCloudsPerSecond", 2.0f)) + "\n";
				ra3DebrisDrawLine(pieces, t, m);	// (rules 4, E154 12-05, the package 10 A2: DRW-9)
				behaviors += "  Behavior = RA3BuildingDestruction ModuleTag_RA3Destruction" + std::to_string(++buildingDestructions) + "\n" +
				             mux + items + pieces + "  End\n";
			}
		}
		else if (m.isType("WallBuilderBehavior"))
		{
			// (R6.4 (3)) a wall piece: which pieces it joins (ConnectingObjectFilter), how many in a line (MaxNumSegments),
			// a segment's look and status (SecondaryModelConditions, SecondaryObjectStatus: RA3WallPiece)
			std::string connects;
			const TokenObject filter = m.object("ConnectingObjectFilter");
			if (filter.valid())
				for (const uint32_t off : filter.valueList("IncludeThing"))
					if (const Asset *o = opt.find ? opt.find("GameObject", filter.u32At(off)) : nullptr)
						connects += " " + objectName(o->instanceName());
			std::string cond = flagNames(m.getFlags("SecondaryModelConditions", ModelConditionWords), ModelConditionNames);
			std::string status = flagNames(m.getFlags("SecondaryObjectStatus", ObjectStatusWords), ObjectStatusNames);
			cond = cond.substr(0, cond.find(' '));
			status = status.substr(0, status.find(' '));
			behaviors += "  Behavior = RA3WallPiece ModuleTag_RA3Wall\n";
			if (!connects.empty())
				behaviors += "    Connects =" + connects + "\n";
			behaviors += "    MaxSegments = " + std::to_string(m.getInt("MaxNumSegments", 5)) + "\n";
			if (!cond.empty())
				behaviors += "    SegmentCondition = " + cond + "\n";
			if (!status.empty())
				behaviors += "    SegmentStatus = " + status + "\n";
			behaviors += std::string("    StartAsSegment = ") + (m.getBool("StartInSecondaryModel") ? "Yes" : "No") + "\n  End\n";
		}
		else if (m.isType("StructureSellUpdate"))
		{
			// (R6.4 (3)) sold: its look for SellTime, then gone, the money back (RA3StructureSellUpdate)
			// (2026-10-29: ActiveModelCondition has no default, an unset one reads 0, TOPPLED: none; the data names only USER_*)
			const int activeCond = m.has("ActiveModelCondition") ? m.getInt("ActiveModelCondition", -1) : -1;
			const char *cond = activeCond > 0 ? enumName(ModelConditionNames, activeCond) : nullptr;
			behaviors += "  Behavior = RA3StructureSellUpdate ModuleTag_RA3Sell\n    SellTime = " +
			             num(roundf(m.getFloat("SellTime") * 1000)) + "\n" +
			             (cond ? std::string("    ActiveCondition = ") + cond + "\n" : std::string());
			// (S-A3; R34-06, E2; G STAND-IN 1) rules 4: SellTimeR4, its frames truncated (the data's 2 s: 30 either way).
			// RA3StructureSellUpdate reads it unless GGC_RA3_TIME_TRUNC_OLD=1
			if (m.getFloat("SellTime") > 0)
				behaviors += "    SellTimeR4 = " + ra3TruncatedMs(m.getFloat("SellTime")) + "\n";
			behaviors += "  End\n";
		}
		else if (m.isType("RepairUpdate"))
		{
			// (R6.4 (3)) the player's repair: HealAmountPerSecond, PercentOfBuildCostToRebuildInfo (RA3RepairUpdate)
			const TokenObject cost = m.object("PercentOfBuildCostToRebuildInfo");
			const char *const STATES[] = {"Pristine", "Damaged", "ReallyDamaged", "Rubble"};
			std::string percent;
			for (const char *st : STATES)
				percent += " " + num(roundf((cost.valid() ? cost.getFloat(st, 0.5f) : 0.5f) * 1000) / 10);
			behaviors += "  Behavior = RA3RepairUpdate ModuleTag_RA3Repair\n    HealPerSecond = " +
			             num(m.getNumber("HealAmountPerSecond", 10)) + "\n    CostPercent =" + percent +
			             "\n    Toggleable = " + (m.getBool("Toggleable", true) ? "Yes" : "No") + "\n  End\n";
		}
		else if (m.isType("ProductionUpdate"))
		{
			// (R6.3) a factory's production: the engine's ProductionUpdate (its queue, the door's times); what it makes: its
			// CommandSet. Only the first (a construction yard's second queue for defences: R6.4); (R6.5) the veteran
			// factory's upgrades (GiveUpgradeToProduced: RA3GiveUpgrade). Not yet: the queue's Type, ProductionModifier
			// (protocols, R6.7)
			if (behaviors.find("ModuleTag_RA3Production\n") != std::string::npos)
				res.skipped.push_back("Behaviors/ProductionUpdate (a second queue)");
			else
			{
				behaviors += "  Behavior = ProductionUpdate ModuleTag_RA3Production\n";
				behaviors += "    MaxQueueEntries = " + std::to_string(m.getU32("MaxQueueEntries", 99)) + "\n";
				// (rules 4, E151 12-05, XP-2; 7BA770 +0x50, E1) GiveNoXP: no experience to the factory for what it makes (read under
				// rules 4 only: ProductionUpdate, GGC_RA3_VET_PRODUCE_XP_OLD)
				if (m.getBool("GiveNoXP"))
					behaviors += "    RA3GiveNoXP = Yes\n";
				if (m.getInt("NumDoorAnimations") > 0)
				{
					behaviors += "    NumDoorAnimations = " + std::to_string(m.getInt("NumDoorAnimations")) + "\n";
					behaviors += "    DoorOpeningTime = " + num(roundf(m.getFloat("DoorOpeningTime") * 1000)) + "\n";
					behaviors += "    DoorWaitOpenTime = " + num(roundf(m.getFloat("DoorWaitOpenTime") * 1000)) + "\n";
					behaviors += "    DoorCloseTime = " + num(roundf(m.getFloat("DoorCloseTime") * 1000)) + "\n";
					// (rules 4, E90 11-29, T42-3; 70F600, E2: fldcw 0xC00, trunc(G x 15 x seconds); t42u E3) the door's times in
					// frames as the original's, truncated (0.66 s: 9 frames, the unit out 10 after it is done; the keys above give
					// 10 / 11); ProductionUpdate reads them unless GGC_RA3_DOOR_TRUNC_OLD=1 (G STAND-IN 1, as ExitDelayR4)
					behaviors += "    DoorOpeningTimeR4 = " + ra3TruncatedMs(m.getFloat("DoorOpeningTime")) + "\n";
					behaviors += "    DoorWaitOpenTimeR4 = " + ra3TruncatedMs(m.getFloat("DoorWaitOpenTime")) + "\n";
					behaviors += "    DoorCloseTimeR4 = " + ra3TruncatedMs(m.getFloat("DoorCloseTime")) + "\n";
				}
				const TokenObject give = m.object("GiveUpgradeToProduced");
				if (give.valid())
					for (const TokenObject &tr : give.list("UpgradeTranslate"))
					{
						const uint32_t required = refId(tr, "RequiredUpgrade", "UpgradeTemplate");
						const uint32_t provided = refId(tr, "ProvidedUpgrade", "UpgradeTemplate");
						if (required && provided)
							behaviors += "    RA3GiveUpgrade = " + upgrade(required) + " " + upgrade(provided) + "\n";
					}
				behaviors += "  End\n";
			}
		}
		else if (m.isType("QueueProductionExitUpdate"))
		{
			// (R6.1) where what it makes comes out (UnitCreatePoint) and goes (NaturalRallyPoint), in its own frame: the
			// engine's QueueProductionExitUpdate (the refinery's free miner; the factories: R6.3)
			auto point = [&](const char *f)
			{
				const uint32_t off = m.offset(f);
				return off ? "X:" + num(m.floatAt(off)) + " Y:" + num(m.floatAt(off + 4)) + " Z:" + num(m.floatAt(off + 8))
				           : std::string("X:0 Y:0 Z:0");
			};
			behaviors += "  Behavior = QueueProductionExitUpdate ModuleTag_RA3Exit\n";
			behaviors += "    UnitCreatePoint = " + point("UnitCreatePoint") + "\n";
			behaviors += "    NaturalRallyPoint = " + point("NaturalRallyPoint") + "\n";
			if (m.getFloat("ExitDelaySeconds") > 0)
				behaviors += "    ExitDelay = " + num(roundf(m.getFloat("ExitDelaySeconds") * 1000)) + "\n";
			// (S-A3; R34-06, E2; G STAND-IN 1) rules 4: ExitDelayR4, its frames truncated (the factories' 0.07 s: 1 frame,
			// before 2). QueueProductionExitUpdate reads it unless GGC_RA3_TIME_TRUNC_OLD=1
			if (m.getFloat("ExitDelaySeconds") > 0)
				behaviors += "    ExitDelayR4 = " + ra3TruncatedMs(m.getFloat("ExitDelaySeconds")) + "\n";
			if (m.getBool("AllowAirborneCreation"))
				behaviors += "    AllowAirborneCreation = Yes\n";
			if (m.getInt("InitialBurst") > 0)
				behaviors += "    InitialBurst = " + std::to_string(m.getInt("InitialBurst")) + "\n";
			behaviors += "  End\n";
		}
		else if (m.isType("HordeContain") && hasHordeMembers(t))
		{
			// (1.3.1) a squad's members (Command & Conquer 3, Kane's Wrath): CC3HordeContain makes them, InitialPayload's
			// objects and counts, at the places of their ranks (RankInfo: x forward, y to the left of the squad's
			// middle); the ranks that pick their own targets when the squad fights (RankToReleaseWhenAttacking), and
			// whether it goes as fast as its slowest member. Not yet: the banner carrier, flanking, melee, the formation
			// preview, MinimumHordeSize, KillIfEmptyTime (0 in all the data), transports and garrisons by squad (1.3)
			behaviors += "  Behavior = CC3HordeContain ModuleTag_CC3Horde\n";
			for (const TokenObject &p : m.list("InitialPayload"))
				if (const Asset *mg = opt.find && p.getInt("Count") > 0 ? opt.find("GameObject", p.getId("Name")) : nullptr)
					behaviors += "    Member = " + createdObject(*mg) + " " + std::to_string(p.getInt("Count")) + "\n";
			for (const TokenObject &r : m.list("RankInfo"))
			{
				const Asset *ut = opt.find ? opt.find("GameObject", r.getId("UnitType")) : nullptr;
				const std::vector<TokenObject> places = r.list("Position");
				if (!ut || places.empty())
					continue;
				std::string line = "    Rank = " + std::to_string(r.getInt("RankID")) + " " + objectName(ut->instanceName());
				for (const TokenObject &pl : places)
					line += " " + num(pl.getFloat("X")) + " " + num(pl.getFloat("Y"));
				behaviors += line + "\n";
			}
			std::string release;
			for (const uint32_t off : m.valueList("RankToReleaseWhenAttacking"))
				release += " " + std::to_string((int)m.u32At(off));
			if (!release.empty())
				behaviors += "    ReleaseRanks =" + release + "\n";
			if (m.getBool("UseSlowHordeMovement"))
				behaviors += "    SlowHordeMovement = Yes\n";
			behaviors += "  End\n";
		}
		// OpenCNC (rules 4, E215 12-08, 9-2b ASSIGN_SLAVES: R48B-1 asl48) the factories' Repair Vehicle button: RA3AssignSlavesPower (not
		// inlined: Importer::object's frame); =1 (or another game): skipped, as before
		else if (m.isType("AssignSlavesTargetObjectSpecialPower") && ra3AssignSlavesImport())
			ra3AssignSlavesPower(behaviors, m);
		else if (m.isType("SpawnBehavior") && !m.getBool("IsOneShotData"))
		{
			// (R6.6) the slaves a building keeps (the factories' repair drones): the engine's SpawnBehavior, SpawnNumber of
			// them (InitialBurst at once), one more SpawnReplaceDelay after one dies; they die with it
			// (SpawnedRequireSpawner); their RA3SlavedUpdate keeps them by it. Not yet: SpawnInsideBuilding,
			// KillSpawnsOnDisabled, KillSpawnsOnCaptured, the triggers
			std::string names;
			for (const uint32_t off : m.valueList("SpawnTemplate"))
				if (const Asset *go = opt.find ? opt.find("GameObject", m.u32At(off)) : nullptr)
					names += " " + createdObject(*go);
			if (names.empty())
				res.skipped.push_back("Behaviors/SpawnBehavior (no SpawnTemplate)");
			else
			{
				behaviors += "  Behavior = SpawnBehavior ModuleTag_RA3SpawnSlaves" + std::to_string(++spawnSlaves) + "\n";
				behaviors += "    SpawnNumber = " + std::to_string(std::max(1, (int)m.getInt("SpawnNumberData"))) + "\n";
				behaviors += "    SpawnReplaceDelay = " + num(roundf(m.getFloat("SpawnReplaceDelayData") * 1000)) + "\n";
				if (m.getInt("InitialBurst") > 0)
					behaviors += "    InitialBurst = " + std::to_string(m.getInt("InitialBurst")) + "\n";
				if (m.getBool("SpawnedRequireSpawner"))
					behaviors += "    SpawnedRequireSpawner = Yes\n";
				// OpenCNC (rules 4, SM-14 E3; r31_rec_M3.md, E3) SpawnInsideBuilding: made at the building's origin
				if (m.getBool("SpawnInsideBuilding"))
					behaviors += "    RA3SpawnInsideBuilding = Yes\n";
				// (the miner package 2, MR-12; IDA round 38 R38-03 (b): 6E5470 wakes a SpawnOnUnpack spawner when it is up, E1)
				if (m.getBool("SpawnOnUnpack"))
					behaviors += "    RA3SpawnOnUnpack = Yes\n";
				ra3SpawnKillLines(behaviors, m);	// OpenCNC (rules 4, E215 12-08, 9-2b SPAWN_KILL) not inlined (Importer::object's frame)
				behaviors += "    SpawnTemplateName =" + names + "\n";
				behaviors += "  End\n";
			}
		}
		else if (m.isType("SpawnBehavior") && m.getBool("IsOneShotData"))
		{
			// (R6.1) what a building gives once (a refinery's free miner; SpawnOnUnpack: once it is up, for now as soon as it
			// is built): the engine's SpawnBehavior, out of its exit; the objects are on their own (no SlavedUpdate). The
			// repair drones (not one-shot): R6.4
			std::string names;
			for (const uint32_t off : m.valueList("SpawnTemplate"))
				if (const Asset *go = opt.find ? opt.find("GameObject", m.u32At(off)) : nullptr)
					names += " " + createdObject(*go);
			if (names.empty())
				res.skipped.push_back("Behaviors/SpawnBehavior (no SpawnTemplate)");
			else
			{
				behaviors += "  Behavior = SpawnBehavior ModuleTag_RA3Spawn\n";
				behaviors += "    SpawnNumber = " + std::to_string(std::max(1, (int)m.getInt("SpawnNumberData"))) + "\n";
				behaviors += "    SpawnReplaceDelay = " + num(roundf(m.getFloat("SpawnReplaceDelayData") * 1000)) + "\n";
				behaviors += "    OneShot = Yes\n";
				// (the miner package 2, MR-12; R38-03 (b)) the free miner's spawner: woken when the refinery is up (6E5470)
				if (m.getBool("SpawnOnUnpack"))
					behaviors += "    RA3SpawnOnUnpack = Yes\n";
				ra3SpawnKillLines(behaviors, m);	// OpenCNC (rules 4, E215 12-08, 9-2b SPAWN_KILL) not inlined (Importer::object's frame)
				behaviors += "    SpawnTemplateName =" + names + "\n";
				behaviors += "  End\n";
			}
		}
		else if (m.isType("SubObjectsUpgrade"))
		{
			// (R6.5) parts of the model shown and hidden once upgraded (a factory's tech level, the Allied yard's dish):
			// the engine's SubObjectsUpgrade, one for each Nugget (its Upgrade: what starts it); the model's parts by name
			// (RA3ModelDraw). Not yet: the fading, UpgradeTexture, CustomAnimAndDuration
			std::string conflicts;
			for (uint32_t off : m.valueList("ConflictsWith"))
				conflicts += " " + upgrade(m.u32At(off));
			for (const TokenObject &n : m.list("Nugget"))
			{
				std::string show, hide;
				for (uint32_t off : n.valueList("ShowSubObjects"))
					show += " " + n.stringAt(off);
				for (uint32_t off : n.valueList("HideSubObjects"))
					hide += " " + n.stringAt(off);
				const uint32_t up = n.getU32("Upgrade");
				if (!up || (show.empty() && hide.empty()))
					continue;
				std::string e = "  Behavior = SubObjectsUpgrade ModuleTag_RA3SubObjectsUpgrade" + std::to_string(++subObjectsUpgrades) + "\n";
				e += "    TriggeredBy = " + upgrade(up) + "\n";
				if (!conflicts.empty())
					e += "    ConflictsWith =" + conflicts + "\n";
				if (!show.empty())
					e += "    ShowSubObjects =" + show + "\n";
				if (!hide.empty())
					e += "    HideSubObjects =" + hide + "\n";
				// (2026-10-29) the upgrade gone (the IFV's passenger out): its parts back as before (before, the IFV kept the
				// last passenger's gun). GGC_RA3_SUBOBJECTS_REMOVE_OLD=1: as before
				const bool removeOld = GGC_LOGIC_ENV("GGC_RA3_SUBOBJECTS_REMOVE_OLD") && GGC_LOGIC_ENV("GGC_RA3_SUBOBJECTS_REMOVE_OLD")[0] == '1';
				if (!removeOld && n.getBool("HideSubObjectsOnRemove"))
					e += "    RA3HideSubObjectsOnRemove = Yes\n";
				if (!removeOld && n.getBool("UnHideSubObjectsOnRemove"))
					e += "    RA3UnHideSubObjectsOnRemove = Yes\n";
				// (rules 4, E104 UG-4: above) the module's Permanent
				if (m.getBool("Permanent"))
					e += "    RA3Permanent = Yes\n";
				behaviors += e + "  End\n";
			}
		}
		else if (m.isType("ParkingPlaceBehavior"))
		{
			// (R6.6) an airfield's pads (NumRows x NumCols, bones Runway<col>Park<row>Han from 0): the engine's
			// ParkingPlaceBehavior without runways; what it makes comes out on a free pad (ParkInHangars) or, the aircraft
			// that keep none, at its helipad bone (HelipadBoneName). Not yet: CanParkHereFilter, the doors
			behaviors += "  Behavior = ParkingPlaceBehavior ModuleTag_RA3Parking\n";
			behaviors += "    NumRows = " + std::to_string(m.getInt("NumRows")) + "\n";
			behaviors += "    NumCols = " + std::to_string(m.getInt("NumCols")) + "\n";
			behaviors += "    ApproachHeight = " + num(m.getFloat("ApproachHeight")) + "\n";
			behaviors += "    HasRunways = No\n";
			behaviors += std::string("    ParkInHangars = ") + (m.getBool("ParkInHangars") ? "Yes" : "No") + "\n";
			behaviors += "    RA3Bones = Yes\n";
			const std::string helipad = m.has("HelipadBoneName") ? m.getString("HelipadBoneName") : std::string("HeliPark01");
			if (!helipad.empty())
				behaviors += "    RA3HelipadBone = " + helipad + "\n";
			// (the pad package, R38-11 (3); IDA round 38 B, E2: 474420 / 47447E, the module data's +0x20) its
			// LimitedProductionAircraftSpots (the XSD's default 0): its share of its player's limit of aircraft of KindOf
			// LIMITED_PRODUCTION_AIRCRAFT (ParkingPlaceBehavior::ra3AircraftSpotsFull)
			if (m.has("LimitedProductionAircraftSpots") && m.getInt("LimitedProductionAircraftSpots") > 0)
				behaviors += "    RA3LimitedProductionAircraftSpots = " + std::to_string(m.getInt("LimitedProductionAircraftSpots")) + "\n";
			// (the air package 4, PD-2; IDA round 39 B R39B-15, E2: the module data's +28, read by 763790 / 7B1590) its
			// QueueDistance when the data sets it (the XSD's default 100 is the module's own; the SDK's XML never sets it): the
			// landing queue's points round the airfield (ParkingPlaceBehavior::ra3QueuePoint, GGC_RA3_LANDING_QUEUE_OLD)
			if (m.has("QueueDistance"))
				behaviors += "    RA3QueueDistance = " + num(m.getFloat("QueueDistance")) + "\n";
			rauParkingProducedAboveLine(behaviors, m);
			behaviors += "  End\n";
		}
		else if (m.isType("CommandSetUpgrade"))
		{
			// (R6.5) another command set once upgraded (the Japanese factories' tech, the Allied yard's level 2): the
			// engine's CommandSetUpgrade
			const std::string mux = upgradeMux(m);
			const uint32_t setId = refId(m, "CommandSet", "LogicCommandSet");
			const Asset *cs = setId && opt.find ? opt.find("LogicCommandSet", setId) : nullptr;
			const std::string set = cs ? commandSet(*cs) : std::string();
			if (mux.empty() || set.empty())
				res.skipped.push_back("Behaviors/CommandSetUpgrade (no TriggeredBy or command set)");
			else
				behaviors += "  Behavior = CommandSetUpgrade ModuleTag_RA3CommandSetUpgrade" + std::to_string(++commandSetUpgrades) + "\n" + mux +
				             "    CommandSet = " + set + "\n  End\n";
		}
		else if (m.isType("TechUpgrade") || m.isType("TechUpgradeReceiver"))
		{
			// (R6.5) the Allied tech levels: the yard (or outpost) hands its upgrade to the factories within Radius
			// (RA3TechUpgrade); a factory finished later takes it from a yard near it that has it (RA3TechUpgradeReceiver).
			// DistanceType RECTANGULAR (1): a square
			const bool receiver = m.isType("TechUpgradeReceiver");
			std::string names;
			const TokenObject filter = m.object("ObjectFilter");
			if (filter.valid())
				for (const uint32_t off : filter.valueList("IncludeThing"))
					if (const Asset *o = opt.find ? opt.find("GameObject", filter.u32At(off)) : nullptr)
						names += " " + objectName(o->instanceName());
			const std::vector<uint32_t> triggers = m.valueList("TriggeredBy");
			if (names.empty() || triggers.empty())
				res.skipped.push_back(std::string("Behaviors/") + (receiver ? "TechUpgradeReceiver" : "TechUpgrade") + " (no filter or upgrade)");
			else
			{
				std::string e = receiver ? "  Behavior = RA3TechUpgradeReceiver ModuleTag_RA3TechReceiver" + std::to_string(++techUpgrades) + "\n" +
				                           "    Upgrade = " + upgrade(m.u32At(triggers.front())) + "\n"
				                         : "  Behavior = RA3TechUpgrade ModuleTag_RA3TechUpgrade" + std::to_string(++techUpgrades) + "\n" + upgradeMux(m);
				e += "    Radius = " + num(m.getFloat("Radius")) + "\n";
				if (m.getInt("DistanceType") == 1)
					e += "    Rectangular = Yes\n";
				e += std::string(receiver ? "    Sources =" : "    Objects =") + names + "\n  End\n";
				behaviors += e;
			}
		}
		else if (m.isType("PowerUpgrade"))
		{
			// (R6.2) the power plant's upgrade (the Soviet turbines): EnergyBonus more power once it comes (the engine's
			// PowerPlantUpgrade)
			const std::string mux = upgradeMux(m);
			if (mux.empty())
				res.skipped.push_back("Behaviors/PowerUpgrade (no TriggeredBy)");
			else
				behaviors += "  Behavior = PowerPlantUpgrade ModuleTag_RA3PowerUpgrade\n" + mux + "  End\n";
		}
		else if (m.isType("AutoDepositUpdate"))
		{
			// (R6.1) money by itself once a player has it (the oil derrick: 500 when captured, then 15 every 2 s): the
			// engine's AutoDepositUpdate (the amounts of its Deposit and InitialCaptureBonus transactions)
			int deposit = 0, bonus = 0;
			for (const TokenObject &d : m.list("Deposit"))
				deposit += (int)d.getU32("Amount");
			for (const TokenObject &d : m.list("InitialCaptureBonus"))
				bonus += (int)d.getU32("Amount");
			if (m.getBool("OnlyWhenGarrisoned"))
				res.skipped.push_back("Behaviors/AutoDepositUpdate (only when garrisoned)");
			else
			{
				behaviors += "  Behavior = AutoDepositUpdate ModuleTag_RA3AutoDeposit\n";
				behaviors += "    DepositTiming = " + num(roundf(m.getFloat("DepositInterval") * 1000)) + "\n";
				behaviors += "    DepositAmount = " + std::to_string(deposit) + "\n";
				behaviors += "    InitialCaptureBonus = " + std::to_string(bonus) + "\n";
				behaviors += "    ActualMoney = Yes\n";
				behaviors += "  End\n";
			}
		}
		else if (m.isType("BezierProjectileBehavior"))
		{
			// (R5.13) a unit's own BezierProjectile: it flies itself when an ability's weapon has ProjectileSelf (the
			// Sickle's leap, the Dolphin's jump, the Yari's last dive): RA3SelfProjectileUpdate
			const std::vector<uint32_t> flags = m.getFlags("Flags", BezierProjectileFlagWords);
			auto flag = [&](const char *f) { return flagSet(flags, enumValue(BezierProjectileFlagNames, f)); };
			behaviors += "  Behavior = RA3SelfProjectileUpdate ModuleTag_RA3SelfProjectile\n";
			for (const char *which : {"First", "Second"})
			{
				const std::string h = which;
				if (!m.has((h + "HeightMin").c_str()) && !m.has((h + "HeightMax").c_str()))
					behaviors += "    " + h + "Height = " + num(m.getFloat((h + "Height").c_str())) + "\n";
				else
				{
					const float lo = m.getFloat((h + "HeightMin").c_str()), hi = m.getFloat((h + "HeightMax").c_str());
					behaviors += "    " + h + "Height = " + num(std::min(lo, hi)) + "\n";
					if (hi != lo)
						behaviors += "    " + h + "HeightMax = " + num(std::max(lo, hi)) + "\n";
				}
			}
			behaviors += "    FirstPercentIndent = " + num(m.getFloat("FirstPercentIndent") * 100) + "%\n";
			behaviors += "    SecondPercentIndent = " + num(m.getFloat("SecondPercentIndent") * 100) + "%\n";
			// OpenCNC (rules 4, E153 12-05, package 9B: ARP-8 / R42B-26) both as the data holds them (GGC_RA3_RAWPCT_INDENT_OLD; a helper appending: Importer::object's frame not made bigger)
			ra3IndentRawLines(behaviors, m);
			const float adjust = flag("DONT_TRACK_TARGET") ? 0.0f : m.getFloat("FlightPathAdjustDistPerSecond") * RA3_VELOCITY_SCALE;
			behaviors += "    FlightPathAdjustDistPerSecond = " + num(adjust) + "\n";
			// OpenCNC (rules 4, E258 12-14, SELF_ADJUST / under SHOCK_ARC) the data's value as it is and its ORIENT_TO_FLIGHT_PATH (a helper appending)
			ra3SelfFlightLines(behaviors, m, flag("DONT_TRACK_TARGET"), flag("ORIENT_TO_FLIGHT_PATH"));
			if (flag("NO_DETONATE"))
				behaviors += "    NoDetonate = Yes\n";
			if (flag("DETONATE_CALLS_KILL"))
				behaviors += "    DetonateCallsKill = Yes\n";
			if (flag("DONT_DETONATE_WITHOUT_COLLISION"))
				behaviors += "    OnlyOnCollision = Yes\n";
			if (const Asset *gw = ref(m, "GroundHitWeapon", "WeaponTemplate"))
				behaviors += "    GroundHitWeapon = " + weapon(*gw) + "\n";
			if (const Asset *fx = ref(m, "GroundHitFX", "FXList"))
				behaviors += "    GroundHitFX = " + fxList(*fx) + "\n";
			if (m.getFloat("FinalStuckTime") > 0)
				behaviors += "    FinalStuckTime = " + num(roundf(m.getFloat("FinalStuckTime") * 1000)) + "\n";
			behaviors += "  End\n";
		}
		else if (m.isType("SpecialDisguiseUpdate"))
		{
			// (R5.10) disguises: the engine's (a StealthUpdate with DisguisesAsTeam) and when, RA3DisguiseUpdate. At an object
			// (the spy, the Sudden transport) or, with TerrainData, by itself as a prop when it stands still (the Mirage
			// tank). (2026-10-28) Which prop: the nearest tree within ScanRadiusForPropDisguise (PropScanRadius), else
			// the TerrainData for the ground it stands on (TerrainDisguise: TerrainClassType, object), else the first
			const uint32_t spId = refId(m, "SpecialPowerTemplate", "SpecialPowerTemplate");
			if (!spId)
				res.skipped.push_back("Behaviors/SpecialDisguiseUpdate (no template)");
			else
			{
				behaviors += "  Behavior = StealthUpdate ModuleTag_RA3DisguiseStealth\n";
				behaviors += "    StealthDelay = 0\n    InnateStealth = Yes\n    DisguisesAsTeam = Yes\n";
				// (rules 4, E88 11-29, R41C-7) the GameObject's ReinvisibilityDelay (+0x16C, 0.5 s; read under rules 4 only)
				behaviors += "    RA3ReinvisibilityDelay = " + num(t.getFloat("ReinvisibilityDelay", 0.5f)) + "\n";
				behaviors += "    DisguiseTransitionTime = 500\n    DisguiseRevealTransitionTime = 500\n";
				ra3DisguiseInstantLine(behaviors);	// (rules 4, E220 12-08, 10'-e DISGUISE_INSTANT: R48C-9, no transition)
				if (const Asset *fx = ref(m, "DisguiseFX", "FXList"))
					behaviors += "    DisguiseFX = " + fxList(*fx) + "\n";
				behaviors += "    FriendlyOpacityMin = " + num(roundf(std::max(m.getFloat("OpacityTarget", 0.5f), 0.2f) * 100)) + "%\n";
				behaviors += "  End\n";
				behaviors += "  Behavior = RA3DisguiseUpdate ModuleTag_RA3Disguise\n";
				behaviors += "    SpecialPowerTemplate = " + specialPower(spId) + "\n";
				behaviors += "    UnpackTime = " + num(roundf(m.getFloat("UnpackTime") * 1000)) + "\n";
				bool first = true;
				for (const TokenObject &td : m.list("TerrainData"))
					if (const Asset *prop = ref(td, "ObjectTemplate", "GameObject"))
					{
						if (first)
							behaviors += "    PropDisguise = " + createdObject(*prop) + "\n";
						first = false;
						behaviors += "    TerrainDisguise = " + num(td.getInt("TerrainClass")) + " " + createdObject(*prop) + "\n";
					}
				if (m.getFloat("ScanRadiusForPropDisguise") > 0)
					behaviors += "    PropScanRadius = " + num(m.getFloat("ScanRadiusForPropDisguise")) + "\n";
				const std::string prevent = specialPowerPrevent(spId);
				if (!prevent.empty())
					behaviors += "    PreventStatus = " + prevent + "\n";
				behaviors += "  End\n";
			}
		}
		else if (m.isType("StealthDetectorUpdate"))
		{
			// (R5.10) the scouts (the dog, the bear) find what is stealthed or disguised around them: the engine's
			behaviors += "  Behavior = StealthDetectorUpdate ModuleTag_RA3StealthDetector\n";
			behaviors += "    DetectionRate = " + ra3TruncatedMs(m.getFloat("DetectionRate", 0.4f)) + "\n";
			behaviors += "    DetectionRange = " + num(m.getFloat("DetectionRange", 0)) + "\n";
			if (m.getBool("InitiallyDisabled"))
				behaviors += "    InitiallyDisabled = Yes\n";
			if (m.getBool("CanDetectWhileGarrisoned"))
				behaviors += "    CanDetectWhileGarrisoned = Yes\n";
			if (m.getBool("CanDetectWhileContained"))
				behaviors += "    CanDetectWhileContained = Yes\n";
			for (const char *field : {"ExtraRequiredKindOf", "ExtraForbiddenKindOf"})
			{
				const std::string k = flagNames(m.getFlags(field, KindOfWords), KindOfNames);
				if (!k.empty())
					behaviors += std::string("    ") + field + " = " + k + "\n";
			}
			behaviors += "  End\n";
		}
		else if (m.isType("InvisibilityBroadcastUpdate"))
		{
			// (R5.10) the Mirage tank's field: RA3InvisibilityBroadcastUpdate (with the stealth every infantryman and vehicle
			// gets, below; its InvisibilityTemplate: that it goes while they fire)
			behaviors += "  Behavior = RA3InvisibilityBroadcastUpdate ModuleTag_RA3InvisibilityBroadcast\n";
			behaviors += "    BroadcastRange = " + num(m.getFloat("BroadcastRange", 0)) + "\n";
			behaviors += "    UpdatePeriod = " + num(roundf(std::max(m.getFloat("UpdatePeriod", 1), 0.034f) * 1000)) + "\n";
			behaviors += std::string("    AffectsSelf = ") + (m.getBool("AffectsSelf", true) ? "Yes" : "No") + "\n";
			const TokenObject f = m.object("BroadcastObjectFilter");
			behaviors += "    Filter = " + (f.valid() ? objectFilter(f) : std::string("ALL ALLIES")) + "\n";
			const TokenObject validation = m.object("ObjectStatusValidation");
			const std::string required = validation.valid() ? flagNames(validation.getFlags("RequiredStatus", ObjectStatusWords), ObjectStatusNames) : "";
			if (!required.empty())
				behaviors += "    RequiredStatus = " + required + "\n";
			behaviors += "  End\n";
		}
		else if (m.isType("CaptureBehavior") && structuredGame(currentGame()))
		{
			// (multi-game 1.3.13) what a building does for the player who takes it: CC3CaptureBehavior (money: the Tiberium
			// silo's; the objects that go with it: the subway hub's stations)
			behaviors += "  Behavior = CC3CaptureBehavior ModuleTag_CC3Capture\n";
			behaviors += "    GrantMoney = " + std::to_string(m.getU32("GrantMoney", 0)) + "\n";
			behaviors += std::string("    GrantMoneyOneTime = ") + (m.getBool("GrantMoneyOneTime") ? "Yes" : "No") + "\n";
			if (const Asset *slaved = ref(m, "SlavedCaptureObject", "GameObject"))
				behaviors += "    SlavedCaptureObject = " + objectName(slaved->instanceName()) + "\n";
			behaviors += "  End\n";
		}
		else if (m.isType("CreateAndEnterObjectSpecialPower") && structuredGame(currentGame()))
		{
			// (multi-game 1.3.16) made and got into: the foxhole at the target (digging in), a transport above itself (calling
			// for one): CC3CreateAndEnterSpecialPower (an OCLSpecialPower)
			const uint32_t spId = refId(m, "SpecialPowerTemplate", "SpecialPowerTemplate");
			const int loc = m.getInt("CreateLocation", 3);
			bool atTarget = false;
			const Asset *o = ref(m, "OCL", "ObjectCreationList");
			const std::string list = o ? ocl(*o, atTarget) : std::string();
			if (!spId || list.empty() || (loc != 3 && loc != 5))
				res.skipped.push_back("Behaviors/CreateAndEnterObjectSpecialPower (no template, nothing to make, or made elsewhere)");
			else
			{
				behaviors += "  Behavior = CC3CreateAndEnterSpecialPower ModuleTag_CC3CreateAndEnter" + std::to_string(++oclPowers) + "\n";
				behaviors += "    SpecialPowerTemplate = " + specialPower(spId) + "\n";
				behaviors += "    OCL = " + list + "\n";
				behaviors += std::string("    CreateLocation = ") + (loc == 5 ? "CREATE_ABOVE_LOCATION" : "CREATE_AT_LOCATION") + "\n";
				if (m.getBool("AvailableAtStart", true))
					behaviors += "    StartsReady = Yes\n";
				behaviors += "  End\n";
			}
		}
		else if (m.isType("MoveToPositionAndEvacuateSpecialPower") && structuredGame(currentGame()))
		{
			// (multi-game 1.3.16) a transport to the target, then everyone out: CC3MoveAndEvacuateSpecialPower
			const uint32_t spId = refId(m, "SpecialPowerTemplate", "SpecialPowerTemplate");
			if (!spId)
				res.skipped.push_back("Behaviors/MoveToPositionAndEvacuateSpecialPower (no template)");
			else
			{
				behaviors += "  Behavior = CC3MoveAndEvacuateSpecialPower ModuleTag_CC3MoveAndEvacuate\n";
				behaviors += "    SpecialPowerTemplate = " + specialPower(spId) + "\n";
				if (m.getBool("AvailableAtStart", true))
					behaviors += "    StartsReady = Yes\n";
				behaviors += "  End\n";
			}
		}
		else if (m.isType("ShieldBodyUpdate") && structuredGame(currentGame()))
		{
			// (multi-game 1.3.15) the force field's status and recharge (CC3ShieldBody.h)
			behaviors += "  Behavior = CC3ShieldBodyUpdate ModuleTag_CC3ShieldUpdate\n  End\n";
		}
		else if (m.isType("SuppressionUpdate") && structuredGame(currentGame()))
		{
			// (multi-game 1.3.14) infantry pinned down by fire (the weapons' Suppression effects): CC3SuppressionUpdate; its
			// IgnoreSuppressionObjectStatus: the statuses the engine has of those names
			auto ms = [&](float s) { return num(roundf(std::max(s, 0.034f) * 1000)); };
			auto modifier = [&](const char *field) -> std::string
			{
				if (const Asset *am = ref(m, field, "AttributeModifier"))
					return am->instanceName();
				const uint32_t h = refId(m, field, "AttributeModifier");
				return h ? hex(h) : std::string();
			};
			behaviors += "  Behavior = CC3SuppressionUpdate ModuleTag_CC3Suppression\n";
			behaviors += "    Suppressability = " + num(m.getFloat("Suppressability", 0)) + "\n";
			behaviors += "    UpdateDelay = " + ms(m.getFloat("UpdateDelay", 1)) + "\n";
			behaviors += "    SuppressionDuration = " + ms(m.getFloat("SuppressionDuration", 3)) + "\n";
			const std::string suppressed = modifier("AttributeModifierSuppressed"), forceMove = modifier("AttributeModifierForceMove");
			if (!suppressed.empty())
				behaviors += "    AttributeModifierSuppressed = " + suppressed + "\n";
			if (!forceMove.empty())
				behaviors += "    AttributeModifierForceMove = " + forceMove + "\n";
			static const char *const KNOWN_STATUS[] = {"AIRBORNE_TARGET", "STEALTHED", "DETECTED", "UNDER_CONSTRUCTION", "SOLD",
				"IS_FIRING_WEAPON", "IS_ATTACKING", "IS_AIMING_WEAPON", "USING_ABILITY", "PARACHUTING", "DISGUISED", "DEPLOYED"};
			const std::string ignore = " " + flagNames(m.getFlags("IgnoreSuppressionObjectStatus", ObjectStatusWords), ObjectStatusNames) + " ";
			std::string known;
			for (const char *k : KNOWN_STATUS)
				if (ignore.find(std::string(" ") + k + " ") != std::string::npos)
					known += std::string(known.empty() ? "" : " ") + k;
			if (!known.empty())
				behaviors += "    IgnoreSuppressionObjectStatus = " + known + "\n";
			behaviors += "  End\n";
		}
		else if (m.isType("FindCoverBehavior") && structuredGame(currentGame()))
		{
			// (multi-game 1.3.14) infantry in cover (by what is marked COVER): CC3FindCoverBehavior
			std::string modifier;
			if (const Asset *am = ref(m, "AttributeModifierInCover", "AttributeModifier"))
				modifier = am->instanceName();
			else if (const uint32_t h = refId(m, "AttributeModifierInCover", "AttributeModifier"))
				modifier = hex(h);
			behaviors += "  Behavior = CC3FindCoverBehavior ModuleTag_CC3FindCover\n";
			behaviors += "    CoverScanRange = " + num(m.getFloat("CoverScanRange", 0)) + "\n";
			if (!modifier.empty())
				behaviors += "    AttributeModifierInCover = " + modifier + "\n";
			behaviors += "  End\n";
		}
		else if (m.isType("InvisibilityUpdate") && structuredGame(currentGame()))
		{
			// (multi-game 1.3.12) Command & Conquer 3's and Kane's Wrath's stealth. Options: STARTS_ACTIVE (its own: the
			// stealth tank, the snipers, the mines), BROADCAST (the Disruption Tower's field: RA3InvisibilityBroadcastUpdate,
			// as the Mirage tank's), BROADCAST_INVERSE (in Tiberium: not yet). Without STARTS_ACTIVE it is given (by a
			// field; the ones with RequiresUpgrade by the Operations Center's cloaking field too: not yet). When it shows:
			// its nugget's ForbiddenConditions (model conditions: firing, aiming, reloading with a weapon; MOVING;
			// REALLYDAMAGED) and ForbiddenStatus (the engine's statuses of those names)
			const std::vector<uint32_t> o = m.getFlags("Options", 1);
			const bool active = flagSet(o, 0), broadcast = flagSet(o, 1), inverse = flagSet(o, 2);
			auto ms = [&](float s) { return num(roundf(std::max(s, 0.034f) * 1000)); };
			if (broadcast)
			{
				behaviors += "  Behavior = RA3InvisibilityBroadcastUpdate ModuleTag_CC3InvisibilityBroadcast\n";
				behaviors += "    BroadcastRange = " + num(m.getFloat("BroadcastRange", 0)) + "\n";
				behaviors += "    UpdatePeriod = " + ms(m.getFloat("UpdatePeriod", 1)) + "\n";
				behaviors += "    AffectsSelf = No\n";
				const TokenObject f = m.object("BroadcastObjectFilter");
				behaviors += "    Filter = " + (f.valid() ? objectFilter(f) : std::string("ALL ALLIES")) + "\n";
				behaviors += "  End\n";
			}
			else if (!inverse && !stealthWritten && (active || !hasOwnStealth))
			{
				stealthWritten = true;
				const TokenObject n = m.object("InvisibilityNugget");
				std::set<std::string> levels;
				std::string status, hint;
				if (n.valid())
				{
					const std::string conditions = flagNames(n.getFlags("ForbiddenConditions", ModelConditionWords), ModelConditionNames);
					size_t from = 0;
					while (from < conditions.size())
					{
						size_t to = conditions.find(' ', from);
						if (to == std::string::npos)
							to = conditions.size();
						const std::string c = conditions.substr(from, to - from);
						from = to + 1;
						const bool weaponCondition = c.rfind("PREATTACK_", 0) == 0 || c.rfind("FIRING_", 0) == 0 ||
						                             c.rfind("RELOADING_", 0) == 0 || c.rfind("USING_WEAPON_", 0) == 0;
						if (weaponCondition && c.size() > 2 && c[c.size() - 2] == '_')
							levels.insert(c.back() == 'A' ? "FIRING_PRIMARY" : c.back() == 'B' ? "FIRING_SECONDARY" : "FIRING_TERTIARY");
						else if (c == "ATTACKING" || c == "MOVING")
							levels.insert(c);
						else if (c == "REALLYDAMAGED")
							levels.insert("REALLY_DAMAGED");
					}
					// (the statuses the engine has of those names)
					static const char *const KNOWN_STATUS[] = {"IS_FIRING_WEAPON", "IS_AIMING_WEAPON", "USING_ABILITY", "IS_ATTACKING"};
					auto known = [&](const std::string &names) {
						std::string out;
						for (const char *k : KNOWN_STATUS)
							if ((" " + names + " ").find(std::string(" ") + k + " ") != std::string::npos)
								out += std::string(out.empty() ? "" : " ") + k;
						return out;
					};
					status = known(flagNames(n.getFlags("ForbiddenStatus", ObjectStatusWords), ObjectStatusNames));
					hint = known(flagNames(n.getFlags("HintDetectableStates", ObjectStatusWords), ObjectStatusNames));
				}
				behaviors += "  Behavior = StealthUpdate ModuleTag_CC3Stealth\n";
				behaviors += "    StealthDelay = " + ms(m.getFloat("UpdatePeriod", 1)) + "\n";
				if (active)
					behaviors += "    InnateStealth = Yes\n";
				else
					behaviors += "    InnateStealth = No\n    GrantedBySpecialPower = Yes\n    GrantKeptOnCommands = Yes\n";
				if (!levels.empty())
				{
					std::string l;
					for (const std::string &x : levels)
						l += std::string(l.empty() ? "" : " ") + x;
					behaviors += "    StealthForbiddenConditions = " + l + "\n";
				}
				if (!status.empty())
					behaviors += "    ForbiddenStatus = " + status + "\n";
				if (!hint.empty())
					behaviors += "    HintDetectableConditions = " + hint + "\n";
				behaviors += "    FriendlyOpacityMin = " + num(roundf(m.getFloat("OpacityMin", 0.4f) * 100)) + "%\n";
				behaviors += "    FriendlyOpacityMax = " + num(roundf(m.getFloat("OpacityMax", 1.0f) * 100)) + "%\n";
				behaviors += "  End\n";
			}
		}
		else if (m.isType("AttachUpdate") || m.isType("MoneyGainAttachUpdate") ||
		         (m.isType("BoobyTrapUpdate") && structuredGame(currentGame())))
		{
			// (R5.9) a weapon's AttachNugget puts the object onto its target: RA3AttachUpdate (its statuses on both,
			// its model conditions, what makes it let go or die). (multi-game 1.3.17c2) Command & Conquer 3's, Kane's Wrath's
			// BoobyTrapUpdate (an AttachUpdate that goes off: the Saboteur's booby traps) too
			static const char *const KNOWN_FLAGS[] = {"ONE_ATTACH_PER_PARENT", "STICK_TO_PARENT",
				"DIE_WHEN_PARENT_HAS_FORBIDDEN_STATUS", "DIE_WHEN_PARENT_DIES_FROM_NOT_ME", "DETACH_WHEN_PARENT_UNMANNED",
				"MOVE_ORDER_FORCES_DETACH", "DETACH_WHEN_IDLE", "DETACH_WHEN_PARENT_HEALED", "PARENT_MUST_BE_FULL_HEALTH_TO_DETACH",
				"DETACH_WHEN_PARENT_OUT_OF_SLAVE_RANGE", "FIND_BEST_PARENT", "SCAN_FOR_NEW_PARENT_WHEN_DETACHED", "UNCONTAINED_ONLY",
				"USE_GEOMETRY",
				// (rules 4, M-36) TELEPORT (put on its parent): read only by GGC_RA3_ATTACH_MOVEGATE_OLD's new way, where one
				// without it flies after its parent (the repair drones; the burst drone, the terror drone have it)
				"TELEPORT"};
			behaviors += "  Behavior = RA3AttachUpdate ModuleTag_RA3Attach\n";
			const std::string parentStatus = flagNames(m.getFlags("ParentStatus", ObjectStatusWords), ObjectStatusNames);
			const std::string attachedStatus = flagNames(m.getFlags("AttachedObjectStatus", ObjectStatusWords), ObjectStatusNames);
			const std::string forbidden = flagNames(m.getFlags("ForbiddenParentStatus", ObjectStatusWords), ObjectStatusNames);
			const std::string ignore = flagNames(m.getFlags("IgnoreForbiddenParentStatusStatus", ObjectStatusWords), ObjectStatusNames);
			if (!parentStatus.empty())
				behaviors += "    ParentStatus = " + parentStatus + "\n";
			if (!attachedStatus.empty())
				behaviors += "    AttachedStatus = " + attachedStatus + "\n";
			const std::string conditions = flagNames(m.getFlags("AttachedModelConditions", ModelConditionWords), ModelConditionNames);
			if (!conditions.empty())
				behaviors += "    AttachedConditions = " + conditions + "\n";
			if (!forbidden.empty())
				behaviors += "    ForbiddenParentStatus = " + forbidden + "\n";
			if (!ignore.empty())
				behaviors += "    IgnoreForbiddenParentStatus = " + ignore + "\n";
			// Flags (default STICK_TO_PARENT TELEPORT USE_GEOMETRY): the ones it knows
			std::string flags;
			std::string all = m.has("Flags") ? flagNames(m.getFlags("Flags", AttachUpdateFlagsWords), AttachUpdateFlagsNames)
			                                 : std::string("STICK_TO_PARENT TELEPORT");	// (M-36: TELEPORT; USE_GEOMETRY still not, as before)
			// (multi-game 1.3.17c1) Command & Conquer 3's, Kane's Wrath's have fields for what Red Alert 3's Flags say; and one
			// looks for its parent itself (the sticky sensor pod, the booby traps: within Range of where it is made)
			if (structuredGame(currentGame()))
			{
				static const struct { const char *field, *flag; bool fallback; } FIELDS[] = {
					{"ShouldStickToParent", "STICK_TO_PARENT", true}, {"UseGeometry", "USE_GEOMETRY", true},
					{"DetachWhenParentHealed", "DETACH_WHEN_PARENT_HEALED", false},
					{"DetachWhenParentOutOfSlavedRange", "DETACH_WHEN_PARENT_OUT_OF_SLAVE_RANGE", false},
					{"RequireFullyHealedToDetach", "PARENT_MUST_BE_FULL_HEALTH_TO_DETACH", false},
					{"ScanForNewParentWhenDetached", "SCAN_FOR_NEW_PARENT_WHEN_DETACHED", false}};
				for (const auto &f : FIELDS)
					if (m.getBool(f.field, f.fallback))
						all += std::string(" ") + f.flag;
				if ((" " + all + " ").find(" FIND_BEST_PARENT ") == std::string::npos)
					all += " FIND_BEST_PARENT";
				// (a booby trap goes with what it is on)
				if (m.isType("BoobyTrapUpdate"))
					all += " DIE_WHEN_PARENT_DIES_FROM_NOT_ME";
			}
			for (const char *f : KNOWN_FLAGS)
				if ((" " + all + " ").find(std::string(" ") + f + " ") != std::string::npos)
					flags += std::string(" ") + f;
			behaviors += "    Flags =" + (flags.empty() ? std::string(" NONE") : flags) + "\n";
			ra3LeechModifierLines(behaviors, m, opt);	// (rules 4, E154 12-05, the package 10 B1: AM-13)
			ra3AttachFlagsLines(behaviors, m);	// OpenCNC (rules 4, E214 12-08, 9-2a ATTACH_ABSORB / ATTACH_FLAGS2)
			if (const Asset *fx = ref(m, "AttachFXList", "FXList"))
				behaviors += "    AttachFX = " + fxList(*fx) + "\n";
			if (const Asset *fx = ref(m, "DetachFXList", "FXList"))
				behaviors += "    DetachFX = " + fxList(*fx) + "\n";
			// (R6.6) one that finds its parents itself (the repair drones): where it looks, how close it attaches, which
			// it takes and prefers, the parent's status while it is on it
			const std::string attachedParent = flagNames(m.getFlags("ParentStatusAttached", ObjectStatusWords), ObjectStatusNames);
			const std::string prefer = flagNames(m.getFlags("ParentStatusToPrefer", ObjectStatusWords), ObjectStatusNames);
			if (!attachedParent.empty())
				behaviors += "    ParentStatusAttached = " + attachedParent + "\n";
			if (!prefer.empty())
				behaviors += "    ParentStatusToPrefer = " + prefer + "\n";
			if (m.getFloat("Range") > 0)
				behaviors += "    Range = " + num(m.getFloat("Range")) + "\n";
			if (m.has("CloseEnoughRange"))
				behaviors += "    CloseEnoughRange = " + num(m.getFloat("CloseEnoughRange", 1000)) + "\n";
			if (m.getFloat("InitialAttachDelay") > 0)
				behaviors += "    InitialAttachDelay = " + num(roundf(m.getFloat("InitialAttachDelay") * 1000)) + "\n";
			behaviors += "    IdleScanDelay = " + num(roundf(m.getFloat("IdleScanDelay", 0.35f) * 1000)) + "\n";
			const TokenObject af = m.object("ObjectFilter");
			if (af.valid())
				behaviors += "    Filter = " + objectFilter(af) + "\n";
			// (multi-game 1.3.17c2) a booby trap: what it fires, the parent's statuses that set it off, the one it gives the
			// parent when someone would get in, whether its player's allies set it off too
			if (m.isType("BoobyTrapUpdate"))
			{
				if (const Asset *sw = ref(m, "SpecialWeapon", "WeaponTemplate"))
					behaviors += "    SpecialWeapon = " + weapon(*sw) + "\n";
				const std::string fire = flagNames(m.getFlags("FireWeaponConditionsOnParent", ObjectStatusWords), ObjectStatusNames);
				const std::string prevent = flagNames(m.getFlags("PreventEnteringSetStatusOnParent", ObjectStatusWords), ObjectStatusNames);
				if (!fire.empty())
					behaviors += "    FireConditionsOnParent = " + fire + "\n";
				if (!prevent.empty())
					behaviors += "    PreventEnteringStatusOnParent = " + prevent + "\n";
				if (m.getBool("AllowTriggerOnAllies"))
					behaviors += "    AllowTriggerOnAllies = Yes\n";
			}
			// (R6.7) one that pays when its parent dies (MoneyGainAttachUpdate, ON_DETACH_PARENT_DEAD: the Production
			// Kickbacks): PurchasePricePercent of what the parent cost
			if (m.isType("MoneyGainAttachUpdate"))
			{
				behaviors += "    MoneyOnParentDeath = " + num(m.getFloat("PurchasePricePercent", 1) * 100) + "%\n";
				// (R11.1 (2)) its MoneyGainObjectStatusValidation (no money for a NO_REFUND parent)
				const TokenObject v = m.object("MoneyGainObjectStatusValidation");
				if (v.valid())
				{
					const std::string required = flagNames(v.getFlags("RequiredStatus", ObjectStatusWords), ObjectStatusNames);
					const std::string forbidden = flagNames(v.getFlags("ForbiddenStatus", ObjectStatusWords), ObjectStatusNames);
					if (!required.empty())
						behaviors += "    MoneyRequiredStatus = " + required + "\n";
					if (!forbidden.empty())
						behaviors += "    MoneyForbiddenStatus = " + forbidden + "\n";
				}
			}
			behaviors += "  End\n";
		}
		else if (m.isType("MinefieldBehavior") && structuredGame(currentGame()))
		{
			// (multi-game 1.3.17c2) a mine (Command & Conquer 3's, Kane's Wrath's: the Saboteur's booby trap on a bridge): the
			// engine's MinefieldBehavior. Those it is DetonatedBy (ObjectFilterRelationshipBitMask: ALLIES ENEMIES NEUTRAL
			// SAME_PLAYER) touching it set it off: DetonationWeapon where it is. (DetonationFX: the weapon's)
			const Asset *dw = ref(m, "DetonationWeapon", "WeaponTemplate");
			const std::vector<uint32_t> by = m.getFlags("DetonatedBy", 1);
			std::string who;
			if (flagSet(by, 0) || flagSet(by, 3))
				who += " ALLIES";
			if (flagSet(by, 1))
				who += " ENEMIES";
			if (flagSet(by, 2))
				who += " NEUTRAL";
			if (!dw || who.empty())
				res.skipped.push_back("Behaviors/MinefieldBehavior (no weapon, or no one sets it off)");
			else
			{
				behaviors += "  Behavior = MinefieldBehavior ModuleTag_CC3Minefield\n";
				behaviors += "    DetonationWeapon = " + weapon(*dw) + "\n";
				behaviors += "    DetonatedBy =" + who + "\n";
				behaviors += "    NumVirtualMines = " + std::to_string(std::max<uint32_t>(m.getU32("NumVirtualMines", 1), 1)) + "\n";
				behaviors += "    RepeatDetonateMoveThresh = " + num(m.getFloat("RepeatDetonateMoveThresh", 1)) + "\n";
				behaviors += "    WorkersDetonate = Yes\n";
				behaviors += "  End\n";
			}
		}
		else if (m.isType("SlavedUpdate") || m.isType("SpawnedSlaveUpdate"))
		{
			// (R6.6) one that serves a master (the Hammer tank's leeched drone, the factories' repair drones,
			// Uprising Desolator's SpawnedSlaveUpdate): RA3SlavedUpdate
			behaviors += "  Behavior = RA3SlavedUpdate ModuleTag_RA3Slaved\n";
			for (const char *field : {"LeashRange", "GuardMaxRange", "GuardWanderRange", "AttackRange"})
				if (m.getInt(field) > 0)
					behaviors += std::string("    ") + field + " = " + std::to_string(m.getInt(field)) + "\n";
			if (m.getBool("DieOnMastersDeath"))
				behaviors += "    DieOnMastersDeath = Yes\n";
			rauSpawnedSlaveLine(behaviors, m);
			behaviors += "  End\n";
		}
		else if (m.isType("SlaveWatcherBehavior"))
		{
			const uint32_t up = refId(m, "RemoveUpgrade", "UpgradeTemplate");
			// (E265M 12-16) the Uprising merge's fields (LetSlaveLive, ForceSameTeam, WatchingSpawnedSlave, the statuses): read for
			// Uprising's objects only; Red Alert 3's watcher as before the merge (its RemoveUpgrade alone, none without one)
			const bool rauWatcher = currentGame() == Game::Uprising;
			const bool letLive = !rauWatcher || m.getBool("LetSlaveLive", true);
			const bool forceTeam = rauWatcher && m.getBool("ForceSameTeam", false);
			const bool watchSpawned = rauWatcher && m.getBool("WatchingSpawnedSlave", false);
			const TokenObject v = m.object("ObjectStatusValidation");
			const std::string req = rauWatcher && v.valid() ? flagNames(v.getFlags("RequiredStatus", ObjectStatusWords), ObjectStatusNames) : "";
			const std::string forb = rauWatcher && v.valid() ? flagNames(v.getFlags("ForbiddenStatus", ObjectStatusWords), ObjectStatusNames) : "";
			if (!up && letLive && !forceTeam && !watchSpawned && req.empty() && forb.empty())
				res.skipped.push_back("Behaviors/SlaveWatcherBehavior (no RemoveUpgrade)");
			else
			{
				behaviors += "  Behavior = RA3SlaveWatcher ModuleTag_RA3SlaveWatcher\n";
				if (up)
					behaviors += "    RemoveUpgrade = " + upgrade(up) + "\n";
				if (!letLive)
					behaviors += "    LetSlaveLive = No\n";
				if (forceTeam)
					behaviors += "    ForceSameTeam = Yes\n";
				if (watchSpawned)
					behaviors += "    WatchingSpawnedSlave = Yes\n";
				if (!req.empty())
					behaviors += "    RequiredStatus = " + req + "\n";
				if (!forb.empty())
					behaviors += "    ForbiddenStatus = " + forb + "\n";
				behaviors += "  End\n";
			}
		}
		else if (m.isType("PassiveAreaEffectBehavior"))
		{
			// (R6.6) healing around it or what it is attached to (the repair drones' welding, the Allied engineer's tent):
			// RA3PassiveAreaEffect. (R6.9 (4)) A radius below 0: the whole map (the tech buildings); NonStackable,
			// AffectContained, ContainerFilter; (R6.10 (2)) AffectUnderAttack. Not yet: Modifier, the anti-categories
			behaviors += "  Behavior = RA3PassiveAreaEffect ModuleTag_RA3PassiveAreaEffect" + std::to_string(++passiveAreaEffects) + "\n";
			if (m.getFloat("EffectRadius") > 0)
				behaviors += "    EffectRadius = " + num(m.getFloat("EffectRadius")) + "\n";
			else if (m.getFloat("EffectRadius") < 0)
				behaviors += "    EffectRadius = -1\n";
			if (m.getBool("NonStackable"))
				behaviors += "    NonStackable = Yes\n";
			if (m.getBool("AffectUnderAttack"))
				behaviors += "    AffectUnderAttack = Yes\n";
			if (m.getBool("AffectContained"))
			{
				behaviors += "    AffectContained = Yes\n";
				const TokenObject cf = m.object("ContainerFilter");
				if (cf.valid())
					behaviors += "    ContainerFilter = " + objectFilter(cf) + "\n";
			}
			if (m.getFloat("HealingPointsPerSecond") > 0)
				behaviors += "    HealingPointsPerSecond = " + num(m.getFloat("HealingPointsPerSecond")) + "\n";
			if (m.getFloat("HealingPercentPerSecond") > 0)
			{
				behaviors += "    HealingPercentPerSecond = " + num(m.getFloat("HealingPercentPerSecond") * 100) + "%\n";
				// OpenCNC (rules 4, E153 12-05, package 9B: ARP-8 / R42B-26) as the data holds it (GGC_RA3_RAWPCT_HEALPCT_OLD; ra3HealPctRawLine: Importer::object's frame not made bigger)
				ra3HealPctRawLine(behaviors, m);
			}
			if (m.getInt("MaxBeneficiaries") > 0)
				behaviors += "    MaxBeneficiaries = " + std::to_string(m.getInt("MaxBeneficiaries")) + "\n";
			if (m.getBool("AffectAttached"))
				behaviors += "    AffectAttached = Yes\n";
			if (m.getBool("AffectWoundedOnly"))
				behaviors += "    AffectWoundedOnly = Yes\n";
			// (rules 4, M-36; R39B-21, E1: 763BA0) how often a local one heals (frames; the module's default 20), only when the
			// data sets it
			if (m.has("SurveyDelayFrames"))
				behaviors += "    SurveyDelayFrames = " + std::to_string(m.getInt("SurveyDelayFrames", 20)) + "\n";
			const TokenObject pf = m.object("AllowFilter");
			if (pf.valid())
				behaviors += "    Filter = " + objectFilter(pf) + "\n";
			const TokenObject v = m.object("ObjectStatusValidation");
			if (v.valid())
			{
				const std::string required = flagNames(v.getFlags("RequiredStatus", ObjectStatusWords), ObjectStatusNames);
				const std::string forbidden = flagNames(v.getFlags("ForbiddenStatus", ObjectStatusWords), ObjectStatusNames);
				if (!required.empty())
					behaviors += "    RequiredStatus = " + required + "\n";
				if (!forbidden.empty())
					behaviors += "    ForbiddenStatus = " + forbidden + "\n";
			}
			if (const Asset *fx = ref(m, "HealFX", "FXList"))
				behaviors += "    HealFX = " + fxList(*fx) + "\n";
			// (while disabled so: the engineer is HELD while his tent is up) the engine's names of them
			std::string process;
			std::vector<std::string> disabled;
			{
				const std::string names = flagNames(m.getFlags("DisabledTypesToProcess", DisabledTypeWords), DisabledTypeNames);
				for (size_t from = 0; from < names.size();)
				{
					const size_t to = names.find(' ', from);
					const std::string word = names.substr(from, to == std::string::npos ? std::string::npos : to - from);
					if (!word.empty())
						disabled.push_back(word);
					from = to == std::string::npos ? names.size() : to + 1;
				}
			}
			for (const std::string &dis : disabled)
			{
				const std::string engine = dis == "USER_PARALYZED" ? "PARALYZED" : dis;
				if (engine == "DEFAULT" || engine == "EMP" || engine == "HELD" || engine == "PARALYZED" || engine == "UNMANNED" ||
				    engine == "UNDERPOWERED" || engine == "FREEFALL" || engine == "SCRIPT_DISABLED" || engine == "SCRIPT_UNDERPOWERED")
					process += (engine == "DEFAULT" ? " " : " DISABLED_") + engine;
			}
			if (!process.empty())
				behaviors += "    DisabledTypesToProcess =" + process + "\n";
			behaviors += "  End\n";
		}
		else if (m.isType("ObjectCreationUpgrade"))
		{
			// (R6.6) objects made once upgraded (the Hammer tank's drone, from leeching a carrier): the engine's
			// ObjectCreationUpgrade with its OCL (UpgradeObject), or one that makes ThingToSpawn there. Not yet: Delay,
			// RemoveUpgrade, GrantUpgrade, DestroyWhenSold
			const std::string mux = upgradeMux(m);
			std::string oclName;
			bool atTarget = false;
			if (const Asset *o = ref(m, "UpgradeObject", "ObjectCreationList"))
				oclName = ocl(*o, atTarget);
			else if (const Asset *go = opt.find && m.getU32("ThingToSpawn") ? opt.find("GameObject", m.getU32("ThingToSpawn")) : nullptr)
			{
				const std::string thing = createdObject(*go);
				oclName = std::string(nameTag()) + "OCL_Spawn_" + thing;
				if (done.insert("C:" + oclName).second)
				{
					const TokenObject offset = m.object("Offset");
					if (opt.directBinaryTemplates)
					{
						BinaryOCLItem item;
						item.name = oclName;
						BinaryOCLCreateObjectNugget cn;
						cn.objectNames.push_back(thing);
						cn.count = 1;
						cn.dispositionMask = 0x01u;
						if (offset.valid())
						{
							cn.hasOffset = true;
							cn.offsetX = offset.getFloat("x");
							cn.offsetY = offset.getFloat("y");
							cn.offsetZ = offset.getFloat("z");
						}
						item.creates.push_back(std::move(cn));
						res.binaryOCLs.push_back(std::move(item));
					}
					else
					{
						std::string c = "ObjectCreationList " + oclName + "\n  CreateObject\n    ObjectNames = " + thing +
						                "\n    Count = 1\n    Disposition = LIKE_EXISTING\n";
						if (offset.valid())
							c += "    Offset = X:" + num(offset.getFloat("x")) + " Y:" + num(offset.getFloat("y")) + " Z:" + num(offset.getFloat("z")) + "\n";
						res.oclIni += c + "  End\nEnd\n\n";
					}
				}
			}
			if (mux.empty() || oclName.empty())
				res.skipped.push_back("Behaviors/ObjectCreationUpgrade (no TriggeredBy or nothing the engine can make)");
			else
				behaviors += "  Behavior = ObjectCreationUpgrade ModuleTag_RA3ObjectCreationUpgrade" + std::to_string(++objectCreationUpgrades) +
				             "\n" + mux + "    UpgradeObject = " + oclName + "\n  End\n";
		}
		else if (m.isType("EjectPassengersSpecialAbilityUpdate"))
		{
			// (R5.9) the passengers out one after another: at a place (the Bullfrog's man-cannon) or below it (the
			// Century bomber's paratroopers): RA3EjectPassengersUpdate
			const uint32_t spId = refId(m, "SpecialPowerTemplate", "SpecialPowerTemplate");
			if (!spId)
				res.skipped.push_back("Behaviors/EjectPassengersSpecialAbilityUpdate (no template)");
			else
			{
				behaviors += "  Behavior = RA3EjectPassengersUpdate ModuleTag_RA3Eject\n";
				behaviors += "    SpecialPowerTemplate = " + specialPower(spId) + "\n";
				behaviors += abilityOptionsLine(m);	// (the BUSY package, B4)
				const float range = m.getFloat("StartAbilityRange", 10000000.0f);
				behaviors += "    StartAbilityRange = " + num(range >= 1000000.0f ? 0.0f : range) + "\n";
				behaviors += "    TimePerPassenger = " + ra3TruncatedMs(m.getFloat("TimePerPassenger", 1)) + "\n";
				behaviors += "    Speed = " + num(m.getFloat("Speed", 10)) + "\n";
				behaviors += "    Height = " + num(m.getFloat("Height", 100)) + "\n";
				behaviors += "    ApexHeight = " + num(m.getFloat("ApexHeight", 0)) + "\n";
				if (const Asset *fx = ref(m, "EjectionFX", "FXList"))
					behaviors += "    EjectionFX = " + fxList(*fx) + "\n";
				ra3EmitEjectPart5Lines(behaviors, m);
				behaviors += "  End\n";
			}
		}
		else if (m.isType("ReconstituteStateSpecialAbility"))
		{
			// (R5.9) Tanya's time belt, with the StoreCurrentStateUpdate it reads: RA3TimeBeltUpdate
			const uint32_t spId = refId(m, "SpecialPowerTemplate", "SpecialPowerTemplate");
			float interval = 0.25f, maxTime = 5.0f;
			for (const TokenObject &other : t.list("Behaviors"))
				if (other.isType("StoreCurrentStateUpdate"))
				{
					interval = other.getFloat("SleepTime", 0.25f);
					maxTime = other.getFloat("MaxTime", 5.0f);
				}
			if (!spId)
				res.skipped.push_back("Behaviors/ReconstituteStateSpecialAbility (no template)");
			else
			{
				behaviors += "  Behavior = RA3TimeBeltUpdate ModuleTag_RA3TimeBelt\n";
				behaviors += "    SpecialPowerTemplate = " + specialPower(spId) + "\n";
				behaviors += abilityOptionsLine(m);	// (the BUSY package, B4)
				behaviors += "    SnapshotInterval = " + num(roundf(std::max(interval, 0.034f) * 1000)) + "\n";
				ra3TimeBeltR4Line(behaviors, interval);	// (rules 4, E179 12-06, R45C-18)
				behaviors += "    MaxTime = " + num(roundf(maxTime * 1000)) + "\n";
				behaviors += "    TimeStepsBack = " + num(roundf(m.getFloat("TimeStepsBack") * 1000)) + "\n";
				if (const Asset *fx = ref(m, "LeavePositionFX", "FXList"))
					behaviors += "    LeaveFX = " + fxList(*fx) + "\n";
				if (const Asset *fx = ref(m, "ReturnPositionFX", "FXList"))
					behaviors += "    ReturnFX = " + fxList(*fx) + "\n";
				if (const Asset *am = ref(m, "PostReconstituteAttributeModifier", "AttributeModifier"))
					appendTaggedModifier(behaviors, "    Modifier = ", am, 0, "\n");
				behaviors += "  End\n";
			}
		}
		else if (m.isType("StoreCurrentStateUpdate"))
		{
			// (R5.9) with ReconstituteStateSpecialAbility
		}
		else if (m.isType("DominateEnemySpecialPower"))
		{
			// (R5.9) the spy's bribe: once unpacked, the objects around it that AttributeModifierAffects takes become
			// its owner's (DominateRadius): RA3SpecialAbilityUpdate without a weapon
			const uint32_t spId = refId(m, "SpecialPowerTemplate", "SpecialPowerTemplate");
			if (!spId)
				res.skipped.push_back("Behaviors/DominateEnemySpecialPower (no template)");
			else
			{
				auto ms = [&](const char *field) { return num(roundf(m.getFloat(field) * 1000)); };
				behaviors += "  Behavior = RA3SpecialAbilityUpdate ModuleTag_RA3SpecialAbility" + std::to_string(++weaponFireAbilities) + "\n";
				behaviors += ra3ParalyzeAbortLine(m);	// (rules 4, F-13)
				behaviors += "    SpecialPowerTemplate = " + specialPower(spId) + "\n";
				behaviors += abilityOptionsLine(m);	// (the BUSY package, B4)
				const float range = m.getFloat("StartAbilityRange", 10000000.0f);
				behaviors += "    StartAbilityRange = " + num(range > 0.0f ? range : 10000000.0f) + "\n";
				behaviors += "    UnpackTime = " + ms("UnpackTime") + "\n";
				rauMinimumUnpackLine(behaviors, m);
				behaviors += "    PackTime = " + ms("PackTime") + "\n";
				behaviors += "    DominateRadius = " + num(m.getFloat("DominateRadius")) + "\n";
				const TokenObject f = m.object("AttributeModifierAffects");
				behaviors += "    DominateFilter = " + (f.valid() ? objectFilter(f) : std::string("ALL ENEMIES")) + "\n";
				if (const Asset *fx = ref(m, "DominatedFX", "FXList"))
					behaviors += "    DominatedFX = " + fxList(*fx) + "\n";
				behaviors += "  End\n";
			}
		}
		else if (m.isType("ReplaceSelfSpecialAbility"))
		{
			// (R6.4) becomes another object (a Japanese nanocore its building, an MCV its construction yard and back, a
			// Sputnik its outpost): RA3SpecialAbilityUpdate with ReplaceWith -- it goes to the place, packs (PackTime) and
			// the new one is there, unpacking (NewObjectUnpackTime, or its own)
			const uint32_t spId = refId(m, "SpecialPowerTemplate", "SpecialPowerTemplate");
			std::string with;
			for (const uint32_t off : m.valueList("ReplacementTemplate"))
				if (const Asset *go = opt.find ? opt.find("GameObject", m.u32At(off)) : nullptr)
				{
					with = createdObject(*go);
					break;
				}
			if (!spId || with.empty())
				res.skipped.push_back("Behaviors/ReplaceSelfSpecialAbility (no template)");
			else
			{
				auto ms = [&](const char *field) { return num(roundf(m.getFloat(field) * 1000)); };
				behaviors += "  Behavior = RA3SpecialAbilityUpdate ModuleTag_RA3SpecialAbility" + std::to_string(++weaponFireAbilities) + "\n";
				behaviors += ra3ParalyzeAbortLine(m);	// (rules 4, F-13)
				behaviors += "    SpecialPowerTemplate = " + specialPower(spId) + "\n";
				behaviors += abilityOptionsLine(m);	// (the BUSY package, B4)
				behaviors += "    StartAbilityRange = " + num(m.getFloat("StartAbilityRange", 10000000.0f)) + "\n";
				behaviors += "    FaceTarget = No\n";
				behaviors += "    UnpackTime = " + ms("UnpackTime") + "\n";
				rauMinimumUnpackLine(behaviors, m);
				behaviors += "    PackTime = " + ms("PackTime") + "\n";
				behaviors += "    ReplaceWith = " + with + "\n";
				if (m.getFloat("NewObjectUnpackTime") > 0)
					behaviors += "    ReplaceUnpackTime = " + ms("NewObjectUnpackTime") + "\n";
				// (ReplaceSelfOptions, in their order)
				static const char *const OPTIONS[] = {"COPY_TARGET_OBJECT", "IGNORE_TERRAIN_RESTRICTIONS", "COPY_UPGRADES",
				                                      "DISABLE_DURING_REPLACE", "CHECK_BUILD_ASSISTANT",
				                                      "DISABLE_NEW_OBJECT_DURING_UNPACK", "CLEAR_LOCATION"};
				const std::vector<uint32_t> flags = m.getFlags("ReplaceOptions", 1);
				std::string options;
				for (int i = 1; i < 7; ++i)
					if (flagSet(flags, i))
						options += std::string(" ") + OPTIONS[i];
				if (!options.empty())
					behaviors += "    ReplaceOptions =" + options + "\n";
				// OpenCNC (rules 4, E147 12-04, the RP11 package (b); R46T-2: 70A300 reads the data's +0xF8, E2) ClearTriggerDistance (the
				// XSD's default 120 when the data has none: the stock data has none), read by the logic only in rules 4
				// (GGC_RA3_REPLACE_EARLY_CLEAR_OLD)
				behaviors += "    ClearTriggerDistance = " + num(m.getFloat("ClearTriggerDistance", 120.0f)) + "\n";
				behaviors += "  End\n";
			}
		}
		else if (m.isType("AssembleStructureSpecialAbilityUpdate"))
		{
			// (R6.4 (3)) puts a building up at the place (the Soviet combat engineer's bunker): RA3SpecialAbilityUpdate with
			// Assemble -- it goes there, the building is there under construction for NewObjectAssemblyTime, it busy
			// meanwhile (BusyDuringAssembly) with ModelConditionsOnAssembly
			const uint32_t spId = refId(m, "SpecialPowerTemplate", "SpecialPowerTemplate");
			std::string what;
			for (const uint32_t off : m.valueList("StructureTemplate"))
				if (const Asset *go = opt.find ? opt.find("GameObject", m.u32At(off)) : nullptr)
				{
					what = createdObject(*go);
					break;
				}
			if (!spId || what.empty())
				res.skipped.push_back("Behaviors/AssembleStructureSpecialAbilityUpdate (no template)");
			else
			{
				auto ms = [&](const char *field) { return num(roundf(m.getFloat(field) * 1000)); };
				const char *cond = m.has("ModelConditionsOnAssembly") ? enumName(ModelConditionNames, m.getInt("ModelConditionsOnAssembly", -1)) : nullptr;
				behaviors += "  Behavior = RA3SpecialAbilityUpdate ModuleTag_RA3SpecialAbility" + std::to_string(++weaponFireAbilities) + "\n";
				behaviors += ra3ParalyzeAbortLine(m);	// (rules 4, F-13)
				behaviors += "    SpecialPowerTemplate = " + specialPower(spId) + "\n";
				behaviors += "    StartAbilityRange = " + num(m.getFloat("StartAbilityRange", 10000000.0f)) + "\n";
				behaviors += "    UnpackTime = " + ms("UnpackTime") + "\n";
				rauMinimumUnpackLine(behaviors, m);
				behaviors += "    PackTime = " + ms("PackTime") + "\n";
				behaviors += "    Assemble = " + what + "\n";
				behaviors += "    AssemblyTime = " + ms("NewObjectAssemblyTime") + "\n";
				if (cond && strcmp(cond, "INVALID") != 0)
					behaviors += std::string("    AssemblyCondition = ") + cond + "\n";
				behaviors += std::string("    BusyDuringAssembly = ") + (m.getBool("BusyDuringAssembly") ? "Yes" : "No") + "\n";
				behaviors += "  End\n";
			}
		}
		else if (m.isType("SpecialAbilityUpdate") ||
		         (m.isType("SwitchLocomotorsSpecialAbilityUpdate") && structuredGame(currentGame()) &&
		          (m.getBool("TriggersFlight") || m.getBool("TriggersLanding"))))
		{
			// (R5.9 (4)) an ability that only triggers its power (the attribute modifier on itself: SpecialPowerModule) once
			// in range and unpacked, with statuses on from then (SetObjectStatusOnTrigger) till it has packed
			// (ClearObjectStatusOnExit): RA3SpecialAbilityUpdate without a weapon (the Imperial Warrior's banzai, the
			// Shinobi's smoke bomb, the Tsunami tank's nano armor). (Multi-game 1.3.10b) Command & Conquer 3's and Kane's
			// Wrath's SwitchLocomotorsSpecialAbilityUpdate that takes off (TriggersFlight: its upgraded locomotor set) or
			// lands (TriggersLanding, gliding down from LandingRange): the Shadows' gliders. (The battleship's that only
			// takes its locomotor away, in the campaign, is not.)
			const uint32_t spId = refId(m, "SpecialPowerTemplate", "SpecialPowerTemplate");
			if (!spId)
				res.skipped.push_back("Behaviors/SpecialAbilityUpdate (no template)");
			else
			{
				auto ms = [&](const char *field) { return num(roundf(m.getFloat(field) * 1000)); };
				behaviors += "  Behavior = RA3SpecialAbilityUpdate ModuleTag_RA3SpecialAbility" + std::to_string(++weaponFireAbilities) + "\n";
				behaviors += ra3ParalyzeAbortLine(m);	// (rules 4, F-13)
				behaviors += "    SpecialPowerTemplate = " + specialPower(spId) + "\n";
				behaviors += abilityOptionsLine(m);	// (the BUSY package, B4)
				// (the BUSY package, B2 / B5) FreezeAfterTriggerDuration: its whole seconds x 15 (7BBFD0; rules 4 unless
				// GGC_RA3_ABILITY_FREEZE_OLD=1)
				if (m.getFloat("FreezeAfterTriggerDuration") > 0.0f)
					behaviors += "    FreezeTime = " + ra3WholeSecondsMs(m.getFloat("FreezeAfterTriggerDuration")) + "\n";
				behaviors += "    StartAbilityRange = " + num(m.getFloat("StartAbilityRange", 10000000.0f)) + "\n";
				// (R5.13) it turns to face its target first, unless FaceTarget is false (the carrier's EMP missile); (R6.7) a
				// spell book cannot turn
				if ((m.has("FaceTarget") && !m.getBool("FaceTarget", true)) || hasKindOf(t, "SPELL_BOOK"))
					behaviors += "    FaceTarget = No\n";
				behaviors += "    UnpackTime = " + ms("UnpackTime") + "\n";
				rauMinimumUnpackLine(behaviors, m);
				behaviors += "    PackTime = " + ms("PackTime") + "\n";
				// (IDA round 13, 13.5) Options RECONSTITUTE_STORED_COMMAND (bit 26, 0x04000000): done normally, it gives the
				// unit's command from before it back (Red Alert 3, Uprising; the other games' option lists not checked)
				if ((currentGame() == Game::RedAlert3 || currentGame() == Game::Uprising) && flagSet(m.getFlags("Options", 1), 26))
					behaviors += "    ReconstituteStoredCommand = Yes\n";
				// (S3-3, IDA round 11 11.6) MUST_FINISH_ABILITY (bit 12): a command does not call it off; BUSY_DURING_UNPACK
				// (bit 28), BUSY_DURING_PACK (bit 29): not while it unpacks / packs (Red Alert 3, Uprising)
				if (currentGame() == Game::RedAlert3 || currentGame() == Game::Uprising)
				{
					const std::vector<uint32_t> options = m.getFlags("Options", 1);
					if (flagSet(options, 12))
						behaviors += "    MustFinish = Yes\n";
					if (flagSet(options, 28))
						behaviors += "    BusyDuringUnpack = Yes\n";
					if (flagSet(options, 29))
						behaviors += "    BusyDuringPack = Yes\n";
				}
				const std::string on = flagNames(m.getFlags("SetObjectStatusOnTrigger", ObjectStatusWords), ObjectStatusNames);
				const std::string off = flagNames(m.getFlags("ClearObjectStatusOnExit", ObjectStatusWords), ObjectStatusNames);
				if (!on.empty())
					behaviors += "    TriggerStatus = " + on + "\n";
				if (!off.empty())
					behaviors += "    ExitClearStatus = " + off + "\n";
				if (const Asset *snd = m.getRef("TriggerSound"))
					behaviors += std::string("    TriggerSound = ") + snd->instanceName() + "\n";
				behaviors += chainedPower(m);
				if (m.isType("SwitchLocomotorsSpecialAbilityUpdate"))
				{
					// (the model condition SAGE's abilities have while they unpack: the Shadows open their gliders)
					if (m.getFloat("UnpackTime") > 0 && (!opt.knowsModelCondition || opt.knowsModelCondition("UNPACKING")))
						behaviors += "    UnpackConditions = UNPACKING\n";
					behaviors += std::string("    SwitchLocomotors = ") + (m.getBool("TriggersFlight") ? "FLY" : "LAND") + "\n";
					if (!m.getBool("TriggersFlight") && m.getFloat("LandingRange") > 0.0f)
						behaviors += "    LandingRange = " + num(m.getFloat("LandingRange")) + "\n";
				}
				behaviors += "  End\n";
			}
		}
		else if (m.isType("TeleportSpecialAbilityUpdate") && structuredGame(currentGame()))
		{
			// (multi-game 1.3.17a) Command & Conquer 3, Kane's Wrath: a teleport (the Shock Troopers' blink packs, within
			// MaxDistance; the Firehawk's stratofighter booster, HeightToTeleportTo above the ground there), its weapons
			// fired where it was and where it is: RA3SpecialAbilityUpdate's Teleport. (FadeInTime: not yet)
			const uint32_t spId = refId(m, "SpecialPowerTemplate", "SpecialPowerTemplate");
			if (!spId)
				res.skipped.push_back("Behaviors/TeleportSpecialAbilityUpdate (no template)");
			else
			{
				auto ms = [&](const char *field) { return num(roundf(m.getFloat(field) * 1000)); };
				behaviors += "  Behavior = RA3SpecialAbilityUpdate ModuleTag_RA3SpecialAbility" + std::to_string(++weaponFireAbilities) + "\n";
				behaviors += ra3ParalyzeAbortLine(m);	// (rules 4, F-13)
				behaviors += "    SpecialPowerTemplate = " + specialPower(spId) + "\n";
				behaviors += abilityOptionsLine(m);	// (the BUSY package, B4)
				behaviors += "    StartAbilityRange = " + num(m.getFloat("StartAbilityRange", 10000000.0f)) + "\n";
				if (m.has("FaceTarget") && !m.getBool("FaceTarget", true))
					behaviors += "    FaceTarget = No\n";
				behaviors += "    UnpackTime = " + ms("UnpackTime") + "\n";
				rauMinimumUnpackLine(behaviors, m);
				behaviors += "    PackTime = " + ms("PackTime") + "\n";
				behaviors += "    BusyTime = " + ms("BusyDuration") + "\n";
				behaviors += "    Teleport = Yes\n";
				if (m.getFloat("MaxDistance") > 0.0f)
					behaviors += "    TeleportMaxDistance = " + num(m.getFloat("MaxDistance")) + "\n";
				if (m.getFloat("HeightToTeleportTo") > 0.0f)
					behaviors += "    TeleportHeight = " + num(m.getFloat("HeightToTeleportTo")) + "\n";
				if (const Asset *w = ref(m, "SourceWeapon", "WeaponTemplate"))
					behaviors += "    SourceWeapon = " + weapon(*w) + "\n";
				if (const Asset *w = ref(m, "DestinationWeapon", "WeaponTemplate"))
					behaviors += "    DestinationWeapon = " + weapon(*w) + "\n";
				behaviors += chainedPower(m);
				behaviors += "  End\n";
			}
		}
		else if (m.isType("ToggleStatusSpecialAbilityUpdate"))
		{
			// (R5.9) an ability that switches between states (statuses, model conditions, an armor set, an attribute
			// modifier): RA3ToggleAbilityUpdate. One state only: it and none
			const uint32_t spId = refId(m, "SpecialPowerTemplate", "SpecialPowerTemplate");
			const std::vector<TokenObject> states = m.list("ToggleState");
			if (!spId || states.empty())
				res.skipped.push_back("Behaviors/ToggleStatusSpecialAbilityUpdate (no template or state)");
			else
			{
				behaviors += "  Behavior = RA3ToggleAbilityUpdate ModuleTag_RA3Toggle" + std::to_string(++toggles) + "\n";
				behaviors += "    SpecialPowerTemplate = " + specialPower(spId) + "\n";
				behaviors += abilityOptionsLine(m);	// (the BUSY package, B4)
				for (const TokenObject &ts : states)
				{
					std::string state;
					const std::vector<uint32_t> st = ts.getFlags("ObjectStatus", ObjectStatusWords);
					for (const EnumName *e = ObjectStatusNames; e->name; ++e)
						if (flagSet(st, e->value))
							state += std::string(" STATUS:") + e->name;
					const std::string conditions = flagNames(ts.getFlags("ModelConditions", ModelConditionWords), ModelConditionNames);
					// its locomotor set (LocomotorSet; the Kirov's afterburners: the model condition
					// LOCOMOTOR_NORMAL_UPGRADED)
					std::string locoSet;
					if (ts.has("LocomotorSet"))
					{
						const int ls = ts.getInt("LocomotorSet", -1);
						for (const EnumName *e = LocomotorSetTypeNames; e->name; ++e)
							if (e->value == ls && ls >= 0)
								locoSet = e->name;
					}
					if ((" " + conditions + " ").find(" LOCOMOTOR_NORMAL_UPGRADED ") != std::string::npos)
						locoSet = "NORMAL_UPGRADED";
					if (!locoSet.empty())
						state += " LOCOMOTOR:" + locoSet;
					// OpenCNC (rules 4, E153 12-05, package 9 Kirov: BHR-4 / BHR-5 / R45C-6) the state's Module list (ra3ToggleModuleTokens)
					ra3ToggleModuleTokens(state, t, ts);
					// OpenCNC (rules 4, E168 12-06, FIRSTMODULE) the state's AI module (AIUpdateModuleId) as our tag (ra3ToggleAIModuleToken)
					ra3ToggleAIModuleToken(state, t, ts);
					ra3ToggleUprisingStateToken(state, ts);
					size_t from = 0;
					while (from < conditions.size())
					{
						size_t to = conditions.find(' ', from);
						if (to == std::string::npos)
							to = conditions.size();
						const std::string c = conditions.substr(from, to - from);
						from = to + 1;
						if (!c.empty() && (!opt.knowsModelCondition || opt.knowsModelCondition(c.c_str())))
							state += " CONDITION:" + c;
					}
					if (ts.has("ArmorSet"))
					{
						const int armor = ts.getInt("ArmorSet", -1);
						for (const EnumName *e = ArmorSetNames; e->name; ++e)
							if (e->value == armor && strcmp(e->name, "INVALID") != 0)
								state += std::string(" ARMOR:") + e->name;
					}
					if (const Asset *am = ref(ts, "AttributeModifier", "AttributeModifier"))
						appendTaggedModifier(state, " MODIFIER:", am, 0, "");
					if (const Asset *snd = ts.getRef("EnterStateSound"))
						state += std::string(" SOUND:") + snd->instanceName();
					// (R10.10) the object scripts' OnGenericEvent on entering it (the Javelin soldier's laser_on, laser_off)
					{
						const std::string lua = ts.getString("GenericLuaEventParameter");
						if (!lua.empty() && lua.find_first_of(" \t\r\n") == std::string::npos)
							state += " LUA:" + lua;
					}
					// (R5.13) disabled while in it (DisabledType: HELD, the engineer's medical tent)
					// (one value: DisabledType, DEFAULT none)
					if (ts.has("DisabledType"))
						if (const char *dis = enumName(DisabledTypeNames, ts.getInt("DisabledType", 0)))
							if (strcmp(dis, "DEFAULT") != 0)
								state += std::string(" DISABLED:") + dis;
					behaviors += "    State =" + (state.empty() ? std::string(" NONE") : state) + "\n";
				}
				if (states.size() == 1)
					behaviors += "    State = NONE\n";
				// (R5.13) unpacking to a state but the first, packing up back to it
				if (m.getFloat("UnpackTime") > 0)
					behaviors += "    UnpackTime = " + num(roundf(m.getFloat("UnpackTime") * 1000)) + "\n";
				if (m.getFloat("PackTime") > 0)
					behaviors += "    PackTime = " + num(roundf(m.getFloat("PackTime") * 1000)) + "\n";
				// (test11b T3 / T4) Options RECONSTITUTE_STORED_COMMAND (bit 26, as the abilities' above): the unit's command
				// given back after each switch (the Tank Bounty Hunter's dig in and out)
				if ((currentGame() == Game::RedAlert3 || currentGame() == Game::Uprising) && flagSet(m.getFlags("Options", 1), 26))
					behaviors += "    ReconstituteStoredCommand = Yes\n";
				// (S-A4 = SM-08 (2); t33cE, E3) a state with its own AI module (AIUpdateModuleId: the Sea-wing's ModuleTag_AI /
				// ModuleTag_JetAI): the switch hands the unit's command to the new module there and then (7AF220)
				if (currentGame() == Game::RedAlert3 || currentGame() == Game::Uprising)
				{
					bool aiModule = false;
					for (const TokenObject &ts : states)
						if (ts.getU32("AIUpdateModuleId") != 0)	// (a module id: every state has the field, 0 when unset)
							aiModule = true;
					if (aiModule)
						behaviors += "    HandOverCommand = Yes\n";
				}
				// (rules 4, E145 12-04, the weapon package one: BHR-1; R45C-1 / R45C-2, 7CB660 -> 7A8420 E1 + E2, test26 E3)
				// ReloadAllWeaponsOnToggle (the module's +0xF8, the schema's default true; false for the Tesla trooper's only): each
				// switch reloads its unit's weapons (RA3ToggleAbilityUpdate::ra3ReloadAll)
				if ((currentGame() == Game::RedAlert3 || currentGame() == Game::Uprising) && !m.getBool("ReloadAllWeaponsOnToggle", true))
					behaviors += "    RA3ReloadAllOnToggle = No\n";
				if (currentGame() == Game::Uprising && m.getBool("ForceIdleAfterToggle"))
					behaviors += "    ForceIdleAfterToggle = Yes\n";
				// an attribute modifier on each switch (the transformers': the transformation's animation)
				if (const Asset *tm = ref(m, "TriggerAttributeModifier", "AttributeModifier"))
					appendTaggedModifier(behaviors, "    TriggerModifier = ", tm, 0, "\n");
				ra3TriggerModFramesLine(behaviors, m, ref(m, "TriggerAttributeModifier", "AttributeModifier") != nullptr);	// (rules 4, E188 / E194 12-07, R48B-8)
				ra3ReloadEntryLines(behaviors, t, opt);	// (rules 4, E228 12-11, L3 TOGGLE_RELOAD_UNMADE / TOGGLE_BIRTH_UNMADE: R49-25 (4))
				behaviors += "  End\n";
			}
		}
		else if (m.isType("WeaponFireSpecialAbilityUpdate"))
		{
			// (R5.9) an ability that fires a special weapon (at a unit, a place, or around itself) once in range, after
			// unpacking: RA3SpecialAbilityUpdate
			const uint32_t spId = refId(m, "SpecialPowerTemplate", "SpecialPowerTemplate");
			const Asset *wt = ref(m, "SpecialWeapon", "WeaponTemplate");
			if (!spId || !wt)
				res.skipped.push_back("Behaviors/WeaponFireSpecialAbilityUpdate (no template or weapon)");
			else
			{
				auto ms = [&](const char *field) { return num(roundf(m.getFloat(field) * 1000)); };
				behaviors += "  Behavior = RA3SpecialAbilityUpdate ModuleTag_RA3SpecialAbility" + std::to_string(++weaponFireAbilities) + "\n";
				behaviors += ra3ParalyzeAbortLine(m);	// (rules 4, F-13)
				behaviors += "    SpecialPowerTemplate = " + specialPower(spId) + "\n";
				behaviors += abilityOptionsLine(m);	// (the BUSY package, B4)
				behaviors += "    Weapon = " + weapon(*wt) + "\n";
				behaviors += "    StartAbilityRange = " + num(m.getFloat("StartAbilityRange", 10000000.0f)) + "\n";
				// (R5.13) it turns to face its target first, unless FaceTarget is false (the carrier's EMP missile); (R6.7) a
				// spell book cannot turn
				if ((m.has("FaceTarget") && !m.getBool("FaceTarget", true)) || hasKindOf(t, "SPELL_BOOK"))
					behaviors += "    FaceTarget = No\n";
				// (2026-10-29, the user's issue) the game's weapon slot whose bones its weapon fires from, when not slot 1's
				// PRIMARY_WEAPON (the default): the carrier's EMP missile (slot 2, RunwayTakeOff), the Cryocopter's shrink ray
				if (m.has("WeaponSlotID"))
				{
					const int slotId = m.getInt("WeaponSlotID", 1), slotType = m.getInt("WeaponSlotType", 0);
					if (slotId != 1 || slotType != 0)
						behaviors += "    WeaponSlotID = " + std::to_string(slotId) + "\n    WeaponSlotOrdering = " +
						             std::to_string(slotType) + "\n";
				}
				behaviors += "    UnpackTime = " + ms("UnpackTime") + "\n";
				rauMinimumUnpackLine(behaviors, m);
				behaviors += "    PackTime = " + ms("PackTime") + "\n";
				behaviors += "    BusyTime = " + ms("BusyForDuration") + "\n";
				// (the BUSY package, B1 / B2 / B3 / B5; the coordinator 11-18) BusyForDuration as trunc(Busy x 15) (7CBA60) and
				// FreezeAfterTriggerDuration as its whole seconds x 15 (7BBFD0) (rules 4 unless GGC_RA3_ABILITY_BUSY_OLD=1 /
				// _FREEZE_OLD=1: BusyTime above is the old way's, rounded up); SetObjectStatusOnTrigger / ClearObjectStatusOnExit (the Sickle's leap:
				// IGNORE_AI_COMMAND; rules 4 unless GGC_RA3_ABILITY_TRIGSTATUS_OLD=1)
				if (m.getFloat("BusyForDuration") > 0.0f)
					behaviors += "    BusyTimeR4 = " + ra3TruncatedMs(m.getFloat("BusyForDuration")) + "\n";
				if (m.getFloat("FreezeAfterTriggerDuration") > 0.0f)
					behaviors += "    FreezeTime = " + ra3WholeSecondsMs(m.getFloat("FreezeAfterTriggerDuration")) + "\n";
				{
					const std::string on = flagNames(m.getFlags("SetObjectStatusOnTrigger", ObjectStatusWords), ObjectStatusNames);
					const std::string off = flagNames(m.getFlags("ClearObjectStatusOnExit", ObjectStatusWords), ObjectStatusNames);
					if (!on.empty())
						behaviors += "    TriggerStatusR4 = " + on + "\n";
					if (!off.empty())
						behaviors += "    ExitClearStatusR4 = " + off + "\n";
				}
				// (IDA round 13, 13.5) Options RECONSTITUTE_STORED_COMMAND (bit 26, 0x04000000): done normally, it gives the
				// unit's command from before it back (Red Alert 3, Uprising; the other games' option lists not checked)
				if ((currentGame() == Game::RedAlert3 || currentGame() == Game::Uprising) && flagSet(m.getFlags("Options", 1), 26))
					behaviors += "    ReconstituteStoredCommand = Yes\n";
				// (S3-3, IDA round 11 11.6) MUST_FINISH_ABILITY (bit 12): a command does not call it off; BUSY_DURING_UNPACK
				// (bit 28), BUSY_DURING_PACK (bit 29): not while it unpacks / packs (Red Alert 3, Uprising)
				if (currentGame() == Game::RedAlert3 || currentGame() == Game::Uprising)
				{
					const std::vector<uint32_t> options = m.getFlags("Options", 1);
					if (flagSet(options, 12))
						behaviors += "    MustFinish = Yes\n";
					if (flagSet(options, 28))
						behaviors += "    BusyDuringUnpack = Yes\n";
					if (flagSet(options, 29))
						behaviors += "    BusyDuringPack = Yes\n";
				}
				// (single model conditions: while unpacking and firing)
				// (IDA round 9, 9.3.5) ActiveModelCondition is on for all the ability does, from the order to its end
				// (ActiveConditions: Natasha's USER_1); ModelConditionsOnUnpack from its unpacking till it starts packing up
				// (UnpackConditions: the Proton Collider's USER_6); UNPACKING besides them. GGC_RA3_ABILITY_TIMING_OLD=1: both as
				// UnpackConditions, UNPACKING only when it names neither, as before
				const bool timingOld = GGC_LOGIC_ENV("GGC_RA3_ABILITY_TIMING_OLD") && GGC_LOGIC_ENV("GGC_RA3_ABILITY_TIMING_OLD")[0] == '1';
				std::string conditions, activeConditions;
				for (const char *field : {"ModelConditionsOnUnpack", "ActiveModelCondition"})
					if (m.has(field))
					{
						// (2026-10-29: ActiveModelCondition has no default, so an unset one reads 0, TOPPLED: none; the data
						// names only USER_1, USER_6. Before, every such ability set TOPPLED and never UNPACKING)
						const int c = m.getInt(field, -1);
						if (c == 0 && strcmp(field, "ActiveModelCondition") == 0)
							continue;
						std::string &into = !timingOld && strcmp(field, "ActiveModelCondition") == 0 ? activeConditions : conditions;
						for (const EnumName *e = ModelConditionNames; e->name; ++e)
							if (e->value == c && strcmp(e->name, "INVALID") != 0 &&
							    (!opt.knowsModelCondition || opt.knowsModelCondition(e->name)))
								into += std::string(" ") + e->name;
					}
				if (!conditions.empty())
					behaviors += "    UnpackConditions =" + conditions + "\n";
				if (!activeConditions.empty())
					behaviors += "    ActiveConditions =" + activeConditions + "\n";
				// (2026-10-29, test4) as the engine's abilities: UNPACKING while it unpacks (when it names none of its
				// own: the Stingray's charge, StingrayWepCharge2nd), PACKING while it packs up (the bear's roar,
				// SUScoutInfantry_RORA). GGC_RA3_PACKING_OLD=1: neither
				const bool packingOld = GGC_LOGIC_ENV("GGC_RA3_PACKING_OLD") && GGC_LOGIC_ENV("GGC_RA3_PACKING_OLD")[0] == '1';
				auto known = [&](const char *c) { return !opt.knowsModelCondition || opt.knowsModelCondition(c); };
				if (!packingOld && (conditions.empty() || !timingOld) && m.getFloat("UnpackTime") > 0 && known("UNPACKING"))
					behaviors += "    UnpackingConditions = UNPACKING\n";
				if (!packingOld && m.getFloat("PackTime") > 0 && known("PACKING"))
					behaviors += "    PackingConditions = PACKING\n";
				// OpenCNC (rules 4, MC-1 L2; busy34.c 76C3E0 / 785870, E1: data +244) WhichSpecialWeapon 1..6: SPECIAL_WEAPON_ONE..SIX
				// from its unpacking's start to its end (SpecialWeaponConditions; the Sickle's leap: its ExtraCrushLevels), read only
				// under rules 4. STAND-IN: 76C3E0 leaves it off when SkipContinue and a field of the module (+0x2C, E0) are both set;
				// ours sets it always (the two stock ones, the Sickle and the Yari, have no SkipContinue)
				{
					static const char *const SW[] = {"SPECIAL_WEAPON_ONE", "SPECIAL_WEAPON_TWO", "SPECIAL_WEAPON_THREE", "SPECIAL_WEAPON_FOUR",
					                                  "SPECIAL_WEAPON_FIVE", "SPECIAL_WEAPON_SIX"};
					const int which = m.getInt("WhichSpecialWeapon", 0);
					if (which >= 1 && which <= 6 && known(SW[which - 1]))
						behaviors += std::string("    SpecialWeaponConditions = ") + SW[which - 1] + "\n";
				}
				if (const Asset *snd = m.getRef("TriggerSound"))
					behaviors += std::string("    TriggerSound = ") + snd->instanceName() + "\n";
				behaviors += chainedPower(m);
				behaviors += "  End\n";
			}
		}
		// OpenCNC (rules 4, E241 12-13, BOMBARD_PLAYER_STORE) a StoreTemplateIDBehavior here too: read as the template's RA3StoreTemplateID
		// (ra3StoreTemplateID), no module
		else if (m.isType("SecondaryObjectListenerModule") || m.isType("StoreTemplateIDBehavior"))
		{
			// (R5.8) with its container (PassengerUpgrade)
		}
		else if (m.isType("BombardAreaUpdate"))
		{
			// (R6.7 (3)) its weapon fired MaxShots times round it (the Orbital Refuse, the Balloon Bombs): RA3BombardAreaUpdate
			const Asset *bw = ref(m, "WeaponName", "WeaponTemplate");
			const TokenObject delay = m.object("TimeDelayRange"), spread = m.object("RadiusSpreadRange");
			if (!bw)
				res.skipped.push_back("Behaviors/BombardAreaUpdate (no weapon)");
			else
			{
				behaviors += "  Behavior = RA3BombardAreaUpdate ModuleTag_RA3BombardArea\n";
				behaviors += "    Weapon = " + weapon(*bw) + "\n";
				behaviors += "    MaxShots = " + std::to_string(m.getInt("MaxShots", 1)) + "\n";
				if (delay.valid())
					behaviors += "    DelayMin = " + num(roundf(delay.getFloat("Low") * 1000)) + "\n    DelayMax = " +
					             num(roundf(delay.getFloat("High") * 1000)) + "\n";
				ra3BombardDelayFrames(behaviors, delay);	// (rules 4, E203 12-07, 8c BOMBARD_DRAW) the original's frames
				ra3BombardPlayerStore(behaviors, m);	// (rules 4, E241 12-13, BOMBARD_PLAYER_STORE) its UsePlayerStore (not inlined)
				if (spread.valid())
					behaviors += "    SpreadMin = " + num(spread.getFloat("Low")) + "\n    SpreadMax = " + num(spread.getFloat("High")) + "\n";
				behaviors += "  End\n";
			}
		}
		else if (m.isType("SuckUpObjectsUpdate"))
		{
			// (R6.7 (3)) what comes within its Radius lifted to DeathHeight, where it dies (the Magnetic Satellite)
			behaviors += "  Behavior = RA3SuckUpObjectsUpdate ModuleTag_RA3SuckUp\n";
			behaviors += "    InitialDelay = " + num(roundf(m.getFloat("InitialDelay", 0.5f) * 1000)) + "\n";
			behaviors += "    Duration = " + num(roundf(m.getFloat("Duration", 10) * 1000)) + "\n";
			behaviors += "    Radius = " + num(m.getFloat("Radius", 10)) + "\n";
			behaviors += "    DeathHeight = " + num(m.getFloat("DeathHeight", 420)) + "\n";
			// (P2) the speed of the curve it is lifted along (a sample's arc: 0.005 makes 128 samples)
			behaviors += "    LiftVelocity = " + num(m.getFloat("LiftVelocity", 1)) + "\n";
			const TokenObject f = m.object("ObjectFilter");
			if (f.valid())
				behaviors += "    Filter = " + objectFilter(f) + "\n";
			behaviors += "  End\n";
		}
		else if (m.isType("LineSegmentDamageUpdate"))
		{
			// (R6.10 (2)) the trail it leaves where it goes, hurting what is on it (the Irradiate Target power's dealer):
			// RA3LineSegmentDamageUpdate. Not yet: its particle system along the trail (FXParticleSystemTemplate)
			behaviors += "  Behavior = RA3LineSegmentDamageUpdate ModuleTag_RA3LineSegment\n";
			const char *lsCompatOld = GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD");
			const char *lsOldTop = GGC_LOGIC_ENV("GGC_RAU_LINESEG_WEAPON_OLD");
			const bool rauLineSeg = isUprisingData() && !(lsCompatOld && lsCompatOld[0] == '1') && !(lsOldTop && lsOldTop[0] == '1');
			behaviors += "    NodeLifetime = " + ra3TruncatedMs(m.getFloat("NodeLifetime", 0)) + "\n";
			behaviors += "    DamageInterval = " + (rauLineSeg ? ra3TruncatedMs(m.getFloat("DamageInterval", 0))
			                                                   : num(roundf(m.getFloat("DamageInterval", 0) * 1000))) + "\n";
			behaviors += "    Distance = " + num(m.getFloat("Distance", 0)) + "\n";
			float damage = m.getFloat("Damage", 0);
			int dtype = m.getInt("DamageType"), death = m.getInt("DeathType");
			// (Uprising: no Damage of its own, a weapon's, WeaponName: import full WeaponTemplate and fallback first damage)
			if (!m.has("Damage"))
				if (const Asset *weaponAsset = ref(m, "WeaponName", "WeaponTemplate"))
				{
					const char *lsOld = GGC_LOGIC_ENV("GGC_RAU_LINESEG_WEAPON_OLD");
					if (!(lsOld && lsOld[0] == '1'))
						behaviors += "    Weapon = " + weapon(*weaponAsset) + "\n";
					TokenObject d;
					if (firstDamage(*weaponAsset, opt, d, 0))
					{
						damage = d.getFloat("Damage");
						dtype = d.getInt("DamageType");
						death = d.getInt("DeathType", 1);
					}
					else
						res.notes.push_back(std::string(weaponAsset->instanceName()) + ": LineSegmentDamageUpdate's weapon has no damage");
				}
			behaviors += "    Damage = " + num(damage) + "\n";
			behaviors += std::string("    DamageType = ") + damageType(dtype) + "\n";
			behaviors += std::string("    DeathType = ") + deathType(death) + "\n";
			behaviors += "    Tolerance = " + num(m.getFloat("MinDistanceTolerance", 10)) + "\n";
			behaviors += "    MaxHeight = " + num(m.getFloat("MaxValidHeightOffGround", 0)) + "\n";
			const std::string forbidden = flagNames(m.getFlags("ObjectStatusForbiddenForDamage", ObjectStatusWords), ObjectStatusNames);
			if (!forbidden.empty())
				behaviors += "    ForbiddenDamageStatus = " + forbidden + "\n";
			const TokenObject v = m.object("ObjectStatusValidation");
			if (v.valid())
			{
				const std::string required = flagNames(v.getFlags("RequiredStatus", ObjectStatusWords), ObjectStatusNames);
				if (!required.empty())
					behaviors += "    RequiredStatus = " + required + "\n";
			}
			const TokenObject f = m.object("ObjectFilter");
			if (f.valid())
				behaviors += "    Filter = " + objectFilter(f) + "\n";
			if (const Asset *fx = ref(m, "NodeFXList", "FXList"))
				behaviors += "    NodeFX = " + fxList(*fx) + "\n";
			behaviors += "  End\n";
		}
		else if (m.isType("SqueezeFlingUpdate"))
		{
			// (R6.7 (3)) the units round it drawn in and crushed one after another (the Magnetic Singularity)
			behaviors += "  Behavior = RA3SqueezeFlingUpdate ModuleTag_RA3SqueezeFling\n";
			behaviors += "    DelayBetweenVictims = " + num(roundf(m.getFloat("DelayBetweenVictimsTime", 0.3f) * 1000)) + "\n";
			behaviors += "    EffectDistance = " + num(m.getFloat("EffectDistance", 125)) + "\n";
			behaviors += "    GatherAcceleration = " + num(m.getFloat("GatherAcceleration", 0.01f)) + "\n";
			behaviors += "    HeightOffGround = " + num(m.getFloat("HeightOffGround", 50)) + "\n";
			const TokenObject f = m.object("Filter");
			if (f.valid())
				behaviors += "    Filter = " + objectFilter(f) + "\n";
			ra3SqueezeKillLines(behaviors, m);	// (rules 4, E224 12-11, L1 SQUEEZE_KILL: R49-08)
			behaviors += "  End\n";
		}
		else if (m.isType("DestroyObjectsUpdate"))
		{
			// (R6.7 (3)) what its filter takes within Radius taken off the map at once (the Time Bomb's)
			behaviors += "  Behavior = RA3DestroyObjectsUpdate ModuleTag_RA3DestroyObjects\n";
			behaviors += "    Radius = " + num(m.getFloat("Radius")) + "\n";
			const TokenObject f = m.object("ObjectFilter");
			behaviors += "    Filter = " + (f.valid() ? objectFilter(f) : std::string("NONE")) + "\n";
			behaviors += "  End\n";
		}
		else if ((m.isType("SpecialPowerDispatchSpecialPower") || m.isType("HordeDispatchSpecialPower")) && structuredGame(currentGame()))
		{
			// (multi-game 1.3.10) Command & Conquer 3, Kane's Wrath: a power that uses others: on the object itself, each
			// of its SpecialPower list at the same target (CC3DispatchSpecialPower); on each member of the squad, its power
			// of the same name, a place each member's own place there (CC3HordeDispatchSpecialPower: the Zone Troopers'
			// jump jets). (1.3.17c1) Each of the list used at the targets it takes (its TargetType; at a unit, the ones its
			// ObjectFilter takes: the sensor pods, the booby traps)
			const bool horde = m.isType("HordeDispatchSpecialPower");
			const uint32_t spId = refId(m, "SpecialPowerTemplate", "SpecialPowerTemplate");
			std::string powers;
			if (!horde)
				for (const TokenObject &e : m.list("SpecialPower"))
					if (const uint32_t p = refId(e, "SpecialPowerTemplate", "SpecialPowerTemplate"))
					{
						const std::string targets = powerTargets(p);
						powers += "    Power = " + specialPower(p) + (targets.empty() ? std::string() : " " + targets) + "\n";
						const std::string filter = powerFilter(p);
						if (!filter.empty())
							powers += "    PowerFilter = " + filter + "\n";
					}
			if (!spId || (!horde && powers.empty()))
				res.skipped.push_back(std::string("Behaviors/") + (horde ? "HordeDispatchSpecialPower" : "SpecialPowerDispatchSpecialPower") +
				                      " (no template or power)");
			else
			{
				behaviors += std::string("  Behavior = ") + (horde ? "CC3HordeDispatchSpecialPower" : "CC3DispatchSpecialPower") +
				             " ModuleTag_CC3Dispatch" + std::to_string(++dispatchPowers) + "\n";
				behaviors += "    SpecialPowerTemplate = " + specialPower(spId) + "\n";
				behaviors += std::string("    UpdateModuleStartsAttack = ") + (m.getBool("UpdateModuleStartsAttack", false) ? "Yes" : "No") + "\n";
				if (m.getBool("AvailableAtStart", true))
					behaviors += "    StartsReady = Yes\n";
				behaviors += powers;
				behaviors += "  End\n";
			}
		}
		else if (m.isType("OCLSpecialPower"))
		{
			// (R6.7) a power that makes objects (the secret protocols': satellites, the ambush...): the engine's
			// OCLSpecialPower. CreateLocation (OCLCreateLocType, in the schema's order): at the target (CREATE_AT_LOCATION);
			// (R6.7 (4)) USE_SECONDARY_OBJECT_LOCATION (the airstrikes' bombers, Natasha's: their ParabolicCurve finds its
			// own way in) the same; (R6.7 (5)) CREATE_AT_OFFSET_FROM_TARGET_ALONG_SECONDARY_OBJECT_VECTOR_AND_MOVE_TO_TARGET
			// (the Final Squadron: its StrafeAreaSquad finds its own way in) too; CREATE_AT_EDGE_ALONG_PATH_LINE (the
			// Surveillance Sweep): the engine's RA3_CREATE_AT_EDGE_ALONG_PATH_LINE. DestinationOCL: made at the target too
			// (the beacon)
			static const char *const LOCATIONS[] = {"CREATE_AT_EDGE_NEAR_SOURCE", "CREATE_AT_EDGE_NEAR_TARGET",
			    "CREATE_AT_EDGE_NEAR_TARGET_AND_MOVE_TO_LOCATION", "CREATE_AT_LOCATION", "USE_OWNER_OBJECT", "CREATE_ABOVE_LOCATION",
			    "CREATE_AT_EDGE_FARTHEST_FROM_TARGET", "CREATE_CLOSEST_TO_SPAWN_POINT", "USE_SECONDARY_OBJECT_LOCATION",
			    "USE_MULTIPLE_SECONDARY_OBJECT_LOCATIONS", "CREATE_AT_EDGE_ALONG_PATH_LINE", "CREATE_AT_EDGE_NEAR_SECONDARY_TARGET",
			    "CREATE_AT_OFFSET_FROM_TARGET", "CREATE_AT_OFFSET_FROM_TARGET_AND_MOVE_TO_TARGET",
			    "CREATE_AT_OFFSET_FROM_TARGET_ALONG_SECONDARY_OBJECT_VECTOR_AND_MOVE_TO_TARGET"};
			const uint32_t spId = refId(m, "SpecialPowerTemplate", "SpecialPowerTemplate");
			const int loc = m.getInt("CreateLocation", 3);
			const char *where = loc >= 0 && loc < 15 ? LOCATIONS[loc] : "?";
			bool atTarget = false;
			const Asset *o = ref(m, "OCL", "ObjectCreationList");
			const std::string list = o ? ocl(*o, atTarget) : std::string();
			if (!spId || list.empty())
				res.skipped.push_back("Behaviors/OCLSpecialPower (no template, or nothing the engine can make)");
			else if (strcmp(where, "CREATE_AT_LOCATION") != 0 && strcmp(where, "USE_SECONDARY_OBJECT_LOCATION") != 0 &&
			         strcmp(where, "CREATE_AT_EDGE_ALONG_PATH_LINE") != 0 &&
			         strcmp(where, "CREATE_AT_EDGE_NEAR_SECONDARY_TARGET") != 0 &&
			         strcmp(where, "CREATE_AT_OFFSET_FROM_TARGET") != 0 &&
			         strcmp(where, "CREATE_AT_OFFSET_FROM_TARGET_AND_MOVE_TO_TARGET") != 0 &&
			         strcmp(where, "CREATE_AT_OFFSET_FROM_TARGET_ALONG_SECONDARY_OBJECT_VECTOR_AND_MOVE_TO_TARGET") != 0)
				res.skipped.push_back(std::string("Behaviors/OCLSpecialPower (") + where + ": not yet)");
			else
			{
				behaviors += "  Behavior = OCLSpecialPower ModuleTag_RA3OCLPower" + std::to_string(++oclPowers) + "\n";
				behaviors += "    SpecialPowerTemplate = " + specialPower(spId) + "\n";
				behaviors += "    OCL = " + list + "\n";
				behaviors += leechKeys(m);	// OpenCNC (rules 4, E146 12-04, PPW-1)
				// (R6.7 (5)) the Surveillance Sweep from the map's edge; the Final Squadron's planes find their own way in
				behaviors += std::string("    CreateLocation = ") + (strcmp(where, "CREATE_AT_EDGE_ALONG_PATH_LINE") == 0 ?
				             "RA3_CREATE_AT_EDGE_ALONG_PATH_LINE" : "CREATE_AT_LOCATION") + "\n";
				if (m.getBool("AvailableAtStart", true))
					behaviors += "    StartsReady = Yes\n";
				if (const Asset *d = ref(m, "DestinationOCL", "ObjectCreationList"))
				{
					bool dAtTarget = false;
					const std::string dest = ocl(*d, dAtTarget);
					if (!dest.empty())
						behaviors += "    RA3DestinationOCL = " + dest + "\n";
				}
				behaviors += "  End\n";
			}
		}
		else if (m.isType("StoreObjectsSpecialPower") || m.isType("TeleportStoredObjectsSpecialPower") ||
		         (m.isType("TeleportToCasterSpecialPower") && structuredGame(currentGame())))
		{
			// (R6.7 (6)) the Chrono Swap and the Chronal Rift: the engine's RA3ChronoSpecialPower (Common/RA3Chrono.h). A
			// store and a teleport are linked by TeleportLinkID / StoreObjectsLinkID; the teleport's TeleportStoredObjectsUpdate
			// (by its SpecialPowerTemplate) says how long: with GetObjectsCurrentlyAtStorePosition (the rift) the store does
			// it all (RiftDelay, RiftDuration: what it takes is out of time, then back) and the teleport is not needed; else
			// (the swap) the teleport changes the two places after its DelayTime. (Multi-game 1.3.17b) Command & Conquer 3's,
			// Kane's Wrath's Mastermind: StoreObjectsSpecialPowerUpdate (the store: the place, what its power's template's
			// ObjectFilter takes) and TeleportToCasterSpecialPower (the teleport), LinkID 0; ready from the start as their
			// plain SpecialPower modules (AvailableAtStart), which are not written
			const bool store = m.isType("StoreObjectsSpecialPower");
			const int link = m.getInt(store ? "TeleportLinkID" : "StoreObjectsLinkID");
			// the linked teleport's update
			TokenObject update;
			for (const TokenObject &tp : t.list("Behaviors"))
				if (tp.isType("TeleportStoredObjectsSpecialPower") && tp.getInt("StoreObjectsLinkID") == link)
				{
					const uint32_t sp = refId(tp, "SpecialPowerTemplate", "SpecialPowerTemplate");
					for (const TokenObject &u : t.list("Behaviors"))
						if (u.isType("TeleportStoredObjectsUpdate") && refId(u, "SpecialPowerTemplate", "SpecialPowerTemplate") == sp)
							update = u;
				}
			// (R6.8) the Chronosphere's teleport takes what is at the store's place too, but at once (DelayTime 0): to the
			// place of its second pick
			const bool rift = update.valid() && update.getBool("GetObjectsCurrentlyAtStorePosition") &&
			                  update.getFloat("DelayTime") > 0;
			const uint32_t spId = refId(m, "SpecialPowerTemplate", "SpecialPowerTemplate");
			// OpenCNC (rules 4, E219 12-08, 10'-d PP_RIFT_TELEPORT: OCP2-11 / CHR-R1 plan A; R47A-12, E1 + E2) the rift's teleport its own module
			// (the human's button; inert but in a Red Alert 3 game of rules 4; its store only picks then: RA3Chrono.cpp). =1: skipped, as before
			if (spId && !store && rift && ra3RiftTeleportImport())
				ra3RiftTeleportModule(behaviors, m, update, link, riftBeacons);
			if (!spId || (!store && rift))
				continue;
			behaviors += "  Behavior = RA3ChronoSpecialPower ModuleTag_RA3Chrono" + std::to_string(++chronoPowers) + "\n";
			behaviors += "    SpecialPowerTemplate = " + specialPower(spId) + "\n";
			behaviors += std::string("    Mode = ") + (store ? "STORE" : "TELEPORT") + "\n";
			behaviors += "    LinkID = " + std::to_string(link) + "\n";
			behaviors += leechKeys(m);	// OpenCNC (rules 4, E146 12-04, PPW-1: the rift's ranks 2 / 3)
			// OpenCNC (rules 4, E146 12-04, r45 2.1 / R45A-2: Store +464 TargetMarkerObjectRef, 76BA10) the marker it makes on each object it
			// stores (the Chrono Swap's ChronoTargetMarker), by name: imported last by RA3Game's prepareMap (no template number moves); read
			// only under rules 4 (GGC_RA3_PP_CHRONOMARKER_OLD)
			if (store)
			{
				const uint32_t markerId = refId(m, "TargetMarkerObjectRef", "GameObject");
				if (const Asset *mk = markerId && opt.find ? opt.find("GameObject", markerId) : nullptr)
					behaviors += "    RA3TargetMarker = " + objectName(mk->instanceName()) + "\n";
			}
			if (store && m.getFloat("Radius") > 0)
				behaviors += "    Radius = " + num(m.getFloat("Radius")) + "\n";
			// (R6.8 (3): by its id, loaded or not when the reference was resolved: the Chronosphere's, the rift's)
			const uint32_t filterId = refId(m, "CanAffectObjectFilter", "ObjectFilterAsset");
			if (const Asset *fa = filterId && opt.find ? opt.find("ObjectFilterAsset", filterId) : ref(m, "CanAffectObjectFilter", "ObjectFilterAsset"))
			{
				// (an "Xml" type: R6.8 (3), objectFilterAsset)
				const std::string f = objectFilterAsset(*fa);
				if (!f.empty())
					behaviors += "    Filter = " + f + "\n";
			}
			else if (store && structuredGame(currentGame()))
			{
				const std::string f = powerFilter(spId);
				if (!f.empty())
					behaviors += "    Filter = " + f + "\n";
			}
			if (store && rift)
			{
				behaviors += "    RiftDelay = " + num(roundf(update.getFloat("InitialDelayTime") * 1000)) + "\n";
				behaviors += "    RiftDuration = " + num(roundf(update.getFloat("DelayTime") * 1000)) + "\n";
				// OpenCNC (rules 4, E146 12-04, R46A-7: 76BD10 makes the teleport's OCL where it is used, E1) the rift's teleport is not made
				// (this store does it all): its OCL (the beacon) by name, defined after the modules (riftBeacons); read only under rules 4
				// (GGC_RA3_PP_CHRONOTIME_OLD)
				for (const TokenObject &tp : t.list("Behaviors"))
					if (tp.isType("TeleportStoredObjectsSpecialPower") && tp.getInt("StoreObjectsLinkID") == link)
						if (const Asset *bo = ref(tp, "OCL", "ObjectCreationList"))
						{
							behaviors += "    RA3TeleportOCL = " + std::string(nameTag()) + "OCL_" + bo->instanceName() + "\n";
							riftBeacons.push_back(bo);
						}
			}
			else if (!store && update.valid())
				behaviors += "    SwapDelay = " + num(roundf(update.getFloat("DelayTime") * 1000)) + "\n";
			// (R6.8 (3)) what the teleport does to what arrives (its TeleportStoredObjectsUpdate's): on the store that does the
			// rift, on the teleport otherwise
			// OpenCNC (rules 4, E146 12-04, r45 2.2 / R45A-1: TeleportStoredObjectsUpdate +0x10 FadeInTime, +0x14 InitialDelayTime, +0x18
			// DelayTime, +0x1C ScaleFadeInTimeByDistance, +0x38 GetObjectsCurrentlyAtStorePosition) as the original reads them (seconds, cut to
			// frames by the engine), on the module that carries it out (the rift's store, else the teleport); read only under rules 4
			// (GGC_RA3_PP_CHRONOTIME_OLD)
			if (update.valid() && store == rift)
			{
				behaviors += "    RA3InitialDelay = " + rawNum(update.getFloat("InitialDelayTime")) + "\n";
				behaviors += "    RA3DelayTime = " + rawNum(update.getFloat("DelayTime")) + "\n";
				behaviors += "    RA3FadeInTime = " + rawNum(update.getFloat("FadeInTime")) + "\n";
				if (update.getFloat("ScaleFadeInTimeByDistance") != 0.0f)
					behaviors += "    RA3FadeScale = " + rawNum(update.getFloat("ScaleFadeInTimeByDistance")) + "\n";
				if (update.getBool("GetObjectsCurrentlyAtStorePosition"))
					behaviors += "    RA3GetObjectsAtStore = Yes\n";
				behaviors += ra3RiftShaderLine(update);	// OpenCNC (rules 4, E260 12-14, RIFT_SHADER: the rift's store that carries it out)
			}
			if (update.valid() && store == rift)
			{
				static const char *const TELEFRAG[] = {"NONE", "HEALTH_SUBTRACTION", "INSTANT_DEATH_TELEPORTER_ONLY", "SWAP"};
				const int tf = update.getInt("Telefrag");
				if (tf > 0 && tf < 4)
					behaviors += std::string("    Telefrag = ") + TELEFRAG[tf] + "\n";
				const TokenObject ik = update.object("InstaKillObjectFilter");
				if (ik.valid())
					behaviors += "    InstaKillFilter = " + objectFilter(ik) + "\n";
				const TokenObject cw = update.object("CollidesWithOnTeleport");
				if (cw.valid())
					behaviors += "    CollidesWith = " + objectFilter(cw) + "\n";
			}
			if (const Asset *o = ref(m, "OCL", "ObjectCreationList"))
			{
				bool oAtTarget = false;
				const std::string marks = ocl(*o, oAtTarget);
				if (!marks.empty())
					behaviors += "    OCL = " + marks + "\n";
			}
			const TokenObject plain = structuredGame(currentGame()) ? plainPower(t, spId) : TokenObject();
			if (plain.valid() ? plain.getBool("AvailableAtStart", true) : m.getBool("AvailableAtStart", true))
				behaviors += "    StartsReady = Yes\n";
			behaviors += "  End\n";
			if (chronoPowers == 1)
				behaviors += "  Behavior = RA3ChronoUpdate ModuleTag_RA3ChronoUpdate\n  End\n";
		}
		else if (m.isType("AttributeModifierAuraUpdate"))
		{
			// (R6.8) the Iron Curtain's effect: the engine's RA3AttributeModifierAuraUpdate (only the ones on from the start;
			// the conditions, ranks, horde and contained options: not yet)
			std::string mod;
			if (const Asset *a = ref(m, "AttributeModifierName", "AttributeModifier"))
				appendTaggedModifier(mod, "", a, 0, "");
			if (mod.empty() || !m.getBool("InitiallyActive", true))
				res.skipped.push_back("Behaviors/AttributeModifierAuraUpdate (" + std::string(mod.empty() ? "no modifier" : "not on from the start") + ")");
			else
			{
				behaviors += "  Behavior = RA3AttributeModifierAuraUpdate ModuleTag_RA3Aura" + std::to_string(++auras) + "\n";
				behaviors += "    Modifier = " + mod + "\n";
				behaviors += "    RefreshDelay = " + num(roundf(m.getFloat("RefreshDelay", 2) * 1000)) + "\n";
				behaviors += "    Range = " + num(m.getFloat("Range")) + "\n";
				const TokenObject f = m.object("ObjectFilter");
				if (f.valid())
					behaviors += "    Filter = " + objectFilter(f) + "\n";
				if (m.getBool("AllowSelf"))
					behaviors += "    AllowSelf = Yes\n";
				// OpenCNC (rules 4, E101 11-30, the garrison aura package: r42 result B part 2 six-2 A; 756520 / 722860 / 6D9C10,
				// E1 + E2) the rest of its fields, read only under rules 4 (RA3AttributeModifierAuraUpdate): AffectContainedOnly,
				// AffectAttacheeOnly, AffectHordeMembersOnly, RequiredObjectStatusFlags (Red Alert 3's status names), RunWhileDead,
				// MaxActiveRank, AntiCategory (its bits), RefreshDelay in seconds as the data holds it
				if (currentGame() == Game::RedAlert3 || currentGame() == Game::Uprising)
				{
					if (m.getBool("AffectContainedOnly"))
						behaviors += "    RA3ContainedOnly = Yes\n";
					if (m.getBool("AffectAttacheeOnly"))
						behaviors += "    RA3AttacheeOnly = Yes\n";
					if (m.getBool("AffectHordeMembersOnly"))
						behaviors += "    RA3HordeMembersOnly = Yes\n";
					const std::string required = flagNames(m.getFlags("RequiredObjectStatusFlags", ObjectStatusWords), ObjectStatusNames);
					if (!required.empty())
						behaviors += "    RA3RequiredStatus = " + required + "\n";
					if (m.getBool("RunWhileDead"))
						behaviors += "    RA3RunWhileDead = Yes\n";
					if (m.getInt("MaxActiveRank") > 0)
						behaviors += "    RA3MaxActiveRank = " + std::to_string(m.getInt("MaxActiveRank")) + "\n";
					const std::vector<uint32_t> anti = m.getFlags("AntiCategory", 1);
					if (!anti.empty() && (anti[0] & 0x7FFFu) != 0)
						behaviors += "    RA3AntiCategory = " + std::to_string(anti[0] & 0x7FFFu) + "\n";
					behaviors += "    RA3RefreshSeconds = " + rawNum(m.getFloat("RefreshDelay", 2)) + "\n";
					ra3EmitAuraPart5Lines(behaviors, m);
				}
				behaviors += "  End\n";
			}
		}
		else if (m.isType("GatherEjectUpdate"))
		{
			// (R6.8) the Vacuum Imploder's effect: the engine's RA3GatherEjectUpdate (R6.8 (3): the group's cells, its spin,
			// dragged along the ground till LiftOffGroundDistance)
			behaviors += "  Behavior = RA3GatherEjectUpdate ModuleTag_RA3GatherEject\n";
			behaviors += "    Lifetime = " + num(roundf(m.getFloat("Lifetime", 10) * 1000)) + "\n";
			behaviors += "    Slots = " + std::to_string(std::max(1, m.getInt("Slots", 5))) + "\n";
			behaviors += "    ScanTime = " + num(roundf(m.getFloat("ScanTime", 0.2f) * 1000)) + "\n";
			behaviors += "    HeightOffGround = " + num(m.getFloat("HeightOffGround", 50)) + "\n";
			behaviors += "    EffectDistance = " + num(m.getFloat("EffectDistance", 125)) + "\n";
			behaviors += "    LiftOffGroundDistance = " + num(m.getFloat("LiftOffGroundDistance", 75)) + "\n";
			behaviors += "    GatherAcceleration = " + num(m.getFloat("GatherAcceleration", 0.01f)) + "\n";
			for (const char *v : {"RotationSpeed", "UnitSpacing"})
			{
				const TokenObject o = m.object(v);
				if (o.valid())
					behaviors += std::string("    ") + v + " = X:" + num(o.getFloat("x")) + " Y:" + num(o.getFloat("y")) + " Z:" + num(o.getFloat("z")) + "\n";
			}
			const TokenObject f = m.object("Filter");
			if (f.valid())
				behaviors += "    Filter = " + objectFilter(f) + "\n";
			behaviors += "  End\n";
		}
		else if (m.isType("EncloseBehavior"))
		{
			// (R6.8) the Nanoswarm Hive's dome: the engine's RA3EncloseUpdate (R6.8 (3): EnclosureHitFX where a shot stops)
			behaviors += "  Behavior = RA3EncloseUpdate ModuleTag_RA3Enclose\n";
			behaviors += "    Radius = " + num(m.getFloat("EnclosureRadius")) + "\n";
			// (rules 4, E133 12-01, SPT-2 / R44A-20: 6A8EB0, E1) a STRUCTURE with KindOf ENCLOSURE: its first RING shape's inner radius
			// (MinorRadius): the original's "in the dome" cells (RA3EncloseUpdate::domeAt; read under rules 4, GGC_RA3_SP_DOME_RING_OLD
			// not 1)
			if (hasKindOf(t, "STRUCTURE") && hasKindOf(t, "ENCLOSURE"))
			{
				const TokenObject g = t.object("Geometry");
				if (g.valid())
					for (const TokenObject &sh : g.list("Shape"))
					{
						const char *type = enumName(GeometryTypeNames, sh.getInt("Type"));
						if (type && !strcmp(type, "RING") && !(sh.has("BActive") && !sh.getBool("BActive")))
						{
							behaviors += "    RA3RingInnerRadius = " + num(sh.getFloat("MinorRadius", 10)) + "\n";
							break;
						}
					}
			}
			if (const Asset *fx = ref(m, "EnclosureHitFX", "FXList"))
				behaviors += "    HitFX = " + fxList(*fx) + "\n";
			const TokenObject f = m.object("Filter");
			if (f.valid())
				behaviors += "    Filter = " + objectFilter(f) + "\n";
			behaviors += "  End\n";
		}
		else if (m.isType("RadarBehavior"))
		{
			// (R6.9 (1)) its owner has radar while it is there: the engine's RA3RadarBehavior
			behaviors += "  Behavior = RA3RadarBehavior ModuleTag_RA3Radar\n  End\n";
		}
		else if (m.isType("CaptureAndGiveUpgradeBehavior"))
		{
			// (R6.9 (4)) so many of these buildings, so many upgrades for the player (the veteran academy): the engine's
			// RA3CaptureAndGiveUpgrade. Not yet: CaptureBehavior's GrantMoney, SlavedCaptureObject
			std::string grants;
			for (const TokenObject &g : m.list("UpgradeMap"))
				if (const uint32_t up = refId(g, "ProvidedUpgrade", "UpgradeTemplate"))
					grants += "    UpgradeMap = " + std::to_string(g.getInt("OwnershipAmount")) + " " + upgrade(up) + "\n";
			if (grants.empty())
				res.skipped.push_back("Behaviors/CaptureAndGiveUpgradeBehavior (no upgrades)");
			else
				behaviors += "  Behavior = RA3CaptureAndGiveUpgrade ModuleTag_RA3CaptureAndGiveUpgrade\n    Unification = " +
				             std::string(m.getInt("UnificationType") == 1 ? "ALLIED_PLAYERS" : "SAME_PLAYER") + "\n" + grants + "  End\n";
			if (m.getInt("GrantMoney") > 0 || m.getU32("SlavedCaptureObject") != 0)
				res.notes.push_back("CaptureAndGiveUpgradeBehavior: GrantMoney / SlavedCaptureObject (not yet)");
		}
		else if (m.isType("MonitorSpecialPowerTimerUpdate"))
		{
			// (R6.8 (2)) a superweapon's look when it is ready: the engine's RA3MonitorSpecialPowerTimerUpdate
			const uint32_t spId = refId(m, "SpecialPowerTemplate", "SpecialPowerTemplate");
			bool ok = true;
			const std::string ready = conditionNames(m, "ReadyCondition", &ok);
			if (!spId || ready.empty())
				res.skipped.push_back("Behaviors/MonitorSpecialPowerTimerUpdate (" + std::string(!spId ? "no template" : "a condition the engine does not have") + ")");
			else
				behaviors += "  Behavior = RA3MonitorSpecialPowerTimerUpdate ModuleTag_RA3MonitorTimer" + std::to_string(++monitors) +
				             "\n    SpecialPowerTemplate = " + specialPower(spId) + "\n    ReadyCondition =" + ready + "\n  End\n";
		}
		else if (m.isType("TeleportStoredObjectsUpdate") || m.isType("GiveProductionBonusSpecialPower"))
		{
			// (R6.7 (6)) with the chrono powers above; the production bonuses: the faction's TechProductionBonuses
			// (Common/SageGameData.h)
		}
		else if (m.isType("PlayerUpgradeSpecialPower"))
		{
			// (R6.7) a passive protocol's upgrades (the spell book's): the player gets them with the protocol
			// (PlayerTechUpgradeBinding, Common/SageGameData.h); defined here, so that they are there
			for (uint32_t off : m.valueList("Upgrade"))
				if (const uint32_t u = refIdAt(m, off, "UpgradeTemplate"))
					upgrade(u);
		}
		else if (m.isType("StancesBehavior"))
		{
			// (R5.7) the stances it may be put on: its StanceTemplate's StanceDefinitions {Type, AttributeModifier} (none
			// of Red Alert 3's has a modifier): RA3StancesBehavior
			static const char *const STANCES[] = {"GUARD", "AGGRESSIVE", "HOLD_POSITION", "HOLD_FIRE"};
			const Asset *st = ref(m, "StanceTemplate", "StanceTemplate");
			std::string list;
			if (st && st->data)
				for (const TokenObject &d : TokenObject::root(*st).list("StanceDefinition"))
				{
					const uint32_t type = d.getU32("Type");
					if (type < 4)
						list += std::string(list.empty() ? "" : " ") + STANCES[type];
				}
			if (list.empty())
				res.skipped.push_back("Behaviors/StancesBehavior (no StanceTemplate)");
			else
				behaviors += "  Behavior = RA3StancesBehavior ModuleTag_RA3Stances\n    Stances = " + list + "\n  End\n";
		}
		else if (m.isType("AttributeModifierUpgrade"))
		{
			// (R5.7) an attribute modifier from when an upgrade comes (RA3AttributeModifierPool)
			const Asset *am = ref(m, "AttributeModifier", "AttributeModifier");
			const uint32_t h = am ? 0 : refId(m, "AttributeModifier", "AttributeModifier");
			if (!am && !h)
				res.skipped.push_back("Behaviors/AttributeModifierUpgrade (no AttributeModifier)");
			else
			{
				behaviors += "  Behavior = RA3AttributeModifierUpgrade ModuleTag_RA3ModifierUpgrade" + std::to_string(++modifierUpgrades) + "\n" + upgradeMux(m);
				appendTaggedModifier(behaviors, "    AttributeModifier = ", am, h, "\n");
				behaviors += "  End\n";
			}
		}
		else
			unhandled = true;
		// (bridges, commit 1) a second chain for the modules the first one did not take: one more "else if" up there
		// passes MSVC's block nesting limit (C1061)
		if (!unhandled)
			continue;
		if (m.isType("BridgeBuilder") && opt.ra3Bridges)
		{
			// (bridges, commit 1; with the rules' "bridge") a bridge's shell: RA3BridgeBuilderBehavior, read by field name
			// (Schemas/Modules/BridgeBuilderBehavior.xsd); the parts it names are imported with it (their CreateObjectDie
			// brings their *_Dying props). The Percentage is a fraction already
			std::string bb = "  Behavior = RA3BridgeBuilderBehavior ModuleTag_RA3BridgeBuilder\n";
			bool complete = true;
			for (const char *f : {"EndCap", "EndCap2", "CenterPiece", "CenterPieceB", "GateHouse", "GateHouse2"})
			{
				if (const Asset *go = ref(m, f, "GameObject"))
					bb += std::string("    ") + f + " = " + createdObject(*go) + "\n";
				else if (!strcmp(f, "EndCap") || !strcmp(f, "CenterPiece") || !strcmp(f, "GateHouse"))
					complete = false;	// (required)
			}
			for (const char *f : {"EndCapLen", "CenterPieceLen", "CenterPieceBLen", "Width"})
				if (m.has(f))
					bb += std::string("    ") + f + " = " + num(m.getFloat(f)) + "\n";
			bb += "    DamageNeighborSegementsAtHealthPercent = " +
				  num(m.getFloat("DamageNeighborSegementsAtHealthPercent", 0.6666666f)) + "\n";
			// (bridges, commit 4; test14's U3) the gatehouse's ManagedImmortalBody DamageRangeModifier (BaseBridge.xml:
			// Min 0, Max 0.1, AttributeModifier_BridgeImmortalDeath: UNATTACKABLE; the end caps' is the same): the bridge
			// puts it on its gatehouses and end caps while their health is in it (RA3BridgeBuilderBehavior's
			// updateDeathModifiers)
			if (const Asset *gh = ref(m, "GateHouse", "GameObject"))
			{
				const TokenObject g = TokenObject::root(*gh);
				for (const TokenObject &body : modules(g, "Body"))
					if (body.isType("ManagedImmortalBody"))
						for (const TokenObject &r : body.list("DamageRangeModifier"))
							if (const Asset *am = ref(r, "AttributeModifier", "AttributeModifier"))
							{
								bb += "    PartDamageRangeMin = " + num(r.getFloat("Min", 0)) +
									  "\n    PartDamageRangeMax = " + num(r.getFloat("Max", 0));
								appendTaggedModifier(bb, "\n    PartDamageRangeModifier = ", am, 0, "\n");
							}
			}
			bb += "  End\n";
			if (complete)
				behaviors += bb;
			else
				res.skipped.push_back("Behaviors/BridgeBuilder (a part it needs is not in the data)");
		}
		else if (m.isType("FreefallUpdate"))
		{
			// (bridges, commit 1) Red Alert 3's FreefallUpdate (BaseInfantry, the King Oni: 7CCCB0 drops them when the
			// bridge under them breaks): the template's RA3Freefall, not a module (a sleeping update module on every
			// infantry would change the update heap: the bridge design); the numbers as the data has them (SageReal)
			behaviors += "  RA3Freefall = " + num(m.getFloat("InitialVelocity", 0)) + " " + num(m.getFloat("Acceleration", 1)) +
						 " " + num(m.getFloat("TerminalVelocity", 15)) + conditionNames(m, "ModelConditionsToSet", nullptr) + "\n";
		}
		else if (m.isType("MonitorConditionUpdate") && (currentGame() == Game::RedAlert3 || currentGame() == Game::Uprising))
		{
			// OpenCNC (rules 4, E82 11-29, MT-9 / R41B-16; 757220 / 723E30, E1) the Japanese miners' ore dump (JapanMiner.xml
			// 835-841: CARRYING WEAPONSTATE_ONE, DUMP_ORE, OCL_DroppedOrePile, 0.5 s / 5 s): RA3MonitorConditionUpdate
			// (SupplyTruckAIUpdate.h); its delays the original's frames (truncated: 7 / 75); ActionsOnTriggered bit 0 DUMP_ORE
			// (the only action of the type: MonitorConditionUpdate.xsd); what its OCL makes only named (LaterObject: defined
			// last, by RA3Game's prepareMap). GGC_RA3_DUMP_ORE_OLD=1: not imported (skipped, as before)
			const bool dumpOreOld = GGC_LOGIC_ENV("GGC_RA3_DUMP_ORE_OLD") && GGC_LOGIC_ENV("GGC_RA3_DUMP_ORE_OLD")[0] == '1';
			bool known = true;
			const std::string conds = dumpOreOld ? std::string() : conditionNames(m, "ModelConditionFlags", &known);
			if (dumpOreOld)
				res.skipped.push_back("Behaviors/" + moduleName(m.type()));
			else if (!known)
				res.skipped.push_back("Behaviors/MonitorConditionUpdate (a condition the engine does not have)");
			else
			{
				std::vector<std::string> later;
				std::string list;
				if (const Asset *o = ref(m, "OCL", "ObjectCreationList"))
				{
					bool atTarget = false;
					laterObjects = &later;
					list = ocl(*o, atTarget);
					laterObjects = nullptr;
				}
				std::string e = "  Behavior = RA3MonitorConditionUpdate ModuleTag_RA3MonitorCondition" + std::to_string(++conditionMonitors) + "\n";
				e += "    ModelConditionFlags =" + conds + "\n";
				e += "    PreDelay = " + ra3TruncatedMs(m.getFloat("PreDelay")) + "\n";
				e += "    PostDelay = " + ra3TruncatedMs(m.getFloat("PostDelay")) + "\n";
				if (flagSet(m.getFlags("ActionsOnTriggered", 1), 0))
					e += "    DumpOre = Yes\n";
				if (!list.empty())
					e += "    OCL = " + list + "\n";
				for (const std::string &n : later)
					e += "    LaterObject = " + n + "\n";
				behaviors += e + "  End\n";
			}
		}
		else if (m.isType("StrafeAreaTargetChooser"))
			ra3StrafeChooserModule(behaviors, m);	// OpenCNC (rules 4, E212 12-08, 9-5 STRAFE_CHOOSER) the seeds' (=1: skipped)
		else if (m.isType("HeightDieUpdate"))
			ra3HeightDieModule(m, go.instanceId);	// OpenCNC (rules 4, E213 12-08, 9-4 HEIGHT_DIE) the balloon bomb's (=1: skipped)
		else if (m.isType("ProjectileReplaceSelfSpecialAbility"))
			ra3ProjectileReplaceModule(behaviors, m, t, weaponFireAbilities);
		else if (m.isType("DamageSphereUpdate"))
			ra3DamageSphereModule(behaviors, m, sweeps);
		else if (m.isType("BeamSpecialAbilityUpdate"))
			ra3BeamSpecialAbilityModule(behaviors, m, t, weaponFireAbilities);
		else if (ra3EmitBehaviorP2Module(behaviors, m))
			;
		else if (ra3EmitBehaviorPart5Module(behaviors, m, t, specialPowers))
			;
		else
			res.skipped.push_back("Behaviors/" + moduleName(m.type()));
	}
	// OpenCNC (rules 4, E146 12-04, R46A-7) the rifts' beacon OCLs defined now (RA3TeleportOCL: by name, the engine finds it when used)
	// (an object one makes that is not imported yet stays named only: laterObjects, so nothing is imported here)
	for (const Asset *bo : riftBeacons)
	{
		std::vector<std::string> notYet;
		std::vector<std::string> *const laterBefore = laterObjects;
		laterObjects = &notYet;
		bool boAtTarget = false;
		ocl(*bo, boAtTarget);
		laterObjects = laterBefore;
	}
	// (R6.9 (2)) spies but no engineers (primary when no other container, auxiliary ModuleTag_RA3AuxContain when garrison/transport exists)
	if (!infiltration.empty() && !hasEngineerContain && (!hasContainer || multiContainImport))
	{
		const char *tag = hasContainer ? "ModuleTag_RA3AuxContain" : "ModuleTag_RA3Contain";
		behaviors += std::string("  Behavior = RA3EngineerContain ") + tag + "\n    PassengerFilter = NONE\n" + infiltration + "  End\n";
		hasContainer = true;
		hasEngineerContain = true;
	}
	if (hasListener && !hasContainer)
	{
		// (R5.10) without a container (the Hammer tank): told of what its weapon killed, the upgrade for it (RA3KillListener)
		for (const TokenObject &m : t.list("Behaviors"))
		{
			if (!m.isType("SecondaryObjectListenerModule"))
				continue;
			std::string entries;
			for (const TokenObject &tu : m.list("ObjectEffectTuple"))
			{
				const TokenObject f = tu.object("ObjectFilter");
				if (!f.valid())
					continue;
				const std::string filter = objectFilter(f);
				for (uint32_t off : tu.valueList("UpgradeSelf"))
				{
					const Asset &a = *tu.asset();
					const uint32_t v = tu.u32At(off);
					const uint32_t u = v >= 1 && v <= a.refCount && a.refs && a.refs[v - 1].typeId == hash("UpgradeTemplate") ? a.refs[v - 1].instanceId : v;
					if (u)
						entries += "    Upgrade = " + upgrade(u) + " " + filter + "\n";
				}
			}
			if (entries.empty())
				continue;
			behaviors += "  Behavior = RA3KillListener ModuleTag_RA3KillListener\n" + entries;
			const TokenObject validation = m.object("SelfValidation");
			if (validation.valid())
			{
				const std::string required = flagNames(validation.getFlags("RequiredStatus", ObjectStatusWords), ObjectStatusNames);
				const std::string forbidden = flagNames(validation.getFlags("ForbiddenStatus", ObjectStatusWords), ObjectStatusNames);
				if (!required.empty())
					behaviors += "    RequiredStatus = " + required + "\n";
				if (!forbidden.empty())
					behaviors += "    ForbiddenStatus = " + forbidden + "\n";
			}
			behaviors += "  End\n";
			break;
		}
	}
	if (!scatter.empty() || laserLifetime >= 0)
	{
		if (scatter.empty())
			scatter = "  Behavior = RA3ScatterUpdate ModuleTag_RA3Scatter\n";
		scatter += "    LaserLifetime = " + num(roundf((laserLifetime >= 0 ? laserLifetime : 1) * 1000)) + "\n";
		behaviors += scatter + "  End\n";
	}
	static const char *const SLOTS[] = {
		"PRIMARY", "SECONDARY", "TERTIARY",
		"RA3_SLOT4", "RA3_SLOT5", "RA3_SLOT6", "RA3_SLOT7", "RA3_SLOT8",
		"RA3_SLOT9", "RA3_SLOT10", "RA3_SLOT11", "RA3_SLOT12"
	};
	const int maxEngineSlots = rauMultiTurretSlotsOn() ? 12 : 3;
	// (R5.6) weapons for statuses the object comes into and out of: one engine weapon set for each combination. (R5.9) Each
	// such status the object's weapons depend on has one of the flags RA3_STATUS_1..8 (RA3WeaponStatuses: in the order
	// listed there): its SEA_LEVEL_SMOOTH_Z locomotor sets SUBMERGED / SURFACED (R11.2 (6): a submarine under the sea has
	// its dummy weapon, up at the surface its torpedoes), RA3StatusBitsUpgrade WEAPON_UPGRADED_* (a heroic Apocalypse tank's cannon), OpenContain
	// CONTAINER_OCCUPIED (the IFV), its toggle abilities their states' statuses (GENERIC_TOGGLE_STATE: the Hammer tank's
	// cannon or leech beam). The other statuses: as the object starts
	// (R11.1 (2)) OpenContain INSIDE_GARRISON (the Shinobi's sword not from a garrison)
	std::vector<std::string> dynamicNames = {"AIRBORNE_TARGET", "SUBMERGED", "SURFACED", "WEAPON_UPGRADED_01", "WEAPON_UPGRADED_02",
	                                         "WEAPON_UPGRADED_03", "CONTAINER_OCCUPIED", "ATTACHED", "INSIDE_GARRISON"};
	// (multi-game 1.3.17c1) Command & Conquer 3's, Kane's Wrath's buzzers combined with a vehicle (CC3CombineUpdate)
	if (structuredGame(currentGame()))
		dynamicNames.push_back("COMBINED_ATTACHED");
	for (const TokenObject &m : t.list("Behaviors"))
		if (m.isType("ToggleStatusSpecialAbilityUpdate"))
			for (const TokenObject &ts : m.list("ToggleState"))
			{
				const std::vector<uint32_t> f = ts.getFlags("ObjectStatus", ObjectStatusWords);
				for (const EnumName *e = ObjectStatusNames; e->name; ++e)
					if (flagSet(f, e->value) && std::find(dynamicNames.begin(), dynamicNames.end(), e->name) == dynamicNames.end())
						dynamicNames.push_back(e->name);
			}
	// (R11.1) and its locomotors' (ActiveObjectStatus: a water locomotor's WATER_LOCOMOTOR_ACTIVE, OVER_WATER, on while it
	// is the one: AIUpdateInterface::applyRA3LocomotorState; the Riptide ACV's torpedoes on the sea)
	for (const TokenObject &ls : t.list("LocomotorSet"))
		if (const Asset *l = ref(ls, "Locomotor", "LocomotorTemplate"))
			if (l->data)
			{
				const std::vector<uint32_t> f = TokenObject::root(*l).getFlags("ActiveObjectStatus", ObjectStatusWords);
				for (const EnumName *e = ObjectStatusNames; e->name; ++e)
					if (flagSet(f, e->value) && std::find(dynamicNames.begin(), dynamicNames.end(), e->name) == dynamicNames.end())
						dynamicNames.push_back(e->name);
			}
	// OpenCNC (rules 4, E103 11-30, the ability leftovers package AP1-3; R42A-8: 727530 / 727370 tell nothing of a status
	// changed but 2 / 90 / 122 / 190 (no "pick the weapons again" hook, E1); WeaponSetUpdate reads each weapon's ObjectStatus /
	// ForbiddenObjectStatus mask as it picks (C45A18); the Shogun's and the King Oni's MovementSpecialPower ObjectStatus
	// SPECIALABILITY_ACTIVE NO_SQUISHCOLLIDE_DELAY, their ram weapons' ObjectStatus SPECIALABILITY_ACTIVE, the only two in the
	// data, E2) its MovementSpecialPower's statuses come and go too (approach 1: those its weapons name, below; after the
	// others): Rules4Statuses, their weapon set flags turned only under rules 4 (RA3WeaponStatuses::slotOf).
	// GGC_RA3_ABILITY_WEAPONSET_OLD=1: not (the import as before)
	const bool abilityWeaponSetOld = GGC_LOGIC_ENV("GGC_RA3_ABILITY_WEAPONSET_OLD") && GGC_LOGIC_ENV("GGC_RA3_ABILITY_WEAPONSET_OLD")[0] == '1';
	std::vector<std::string> rules4Names;
	if (!abilityWeaponSetOld)
		for (const TokenObject &m : t.list("Behaviors"))
			if (m.isType("MovementSpecialPower"))
			{
				const std::vector<uint32_t> f = m.getFlags("ObjectStatus", ObjectStatusWords);
				for (const EnumName *e = ObjectStatusNames; e->name; ++e)
					if (flagSet(f, e->value) && std::find(dynamicNames.begin(), dynamicNames.end(), e->name) == dynamicNames.end())
					{
						dynamicNames.push_back(e->name);
						rules4Names.push_back(e->name);
					}
			}
	if (!abilityWeaponSetOld)
		rauBeamAbilityDynamicStatuses(t, dynamicNames, rules4Names);
	const bool nativeWeaponSlots = !(GGC_LOGIC_ENV("GGC_RA3_NATIVE_WEAPONSLOTS_OLD") && GGC_LOGIC_ENV("GGC_RA3_NATIVE_WEAPONSLOTS_OLD")[0] == '1');
	const bool skipComboWeaponSets = nativeWeaponSlots && currentGame() != Game::RedAlert3;
	std::vector<std::string> dynamicStatuses;  // those this object's weapons depend on, in their flags' order
	for (const std::string &name : dynamicNames)
	{
		const int bit = enumValue(ObjectStatusNames, name.c_str());
		bool used = false;
		for (const TokenObject &m : weaponSetUpdates)
			for (const char *slotKind : {"WeaponSlotTurret", "WeaponSlotHardpoint", "WeaponSlotHierarchicalTurret"})
				for (const TokenObject &slot : m.list(slotKind))
					for (const TokenObject &w : slot.list("Weapon"))
						for (const char *field : {"ObjectStatus", "ForbiddenObjectStatus"})
							if (flagSet(w.getFlags(field, ObjectStatusWords), bit))
								used = true;
		if (!used)
			continue;
		if (dynamicStatuses.size() < 8)
			dynamicStatuses.push_back(name);
		else if (!nativeWeaponSlots)
			res.skipped.push_back("Weapon status " + name + " (more than 8)");
	}
	// (R5.9 (4)) every object has one: it also keeps all its Red Alert 3 statuses (those it starts with: Initial)
	{
		std::string list, initial;
		for (const std::string &name : dynamicStatuses)
			list += " " + name;
		for (const EnumName *e = ObjectStatusNames; e->name; ++e)
			if (flagSet(status, e->value))
				initial += std::string(" ") + e->name;
		behaviors += "  Behavior = RA3WeaponStatuses ModuleTag_RA3WeaponStatuses\n";
		if (!list.empty())
			behaviors += "    Statuses =" + list + "\n";
		// (rules 4, AP1-3: above) those of them from its MovementSpecialPower
		{
			std::string rules4List;
			for (const std::string &name : dynamicStatuses)
				if (std::find(rules4Names.begin(), rules4Names.end(), name) != rules4Names.end())
					rules4List += " " + name;
			if (!rules4List.empty())
				behaviors += "    Rules4Statuses =" + rules4List + "\n";
		}
		if (!initial.empty())
			behaviors += "    Initial =" + initial + "\n";
		ra3MonitorLines(behaviors, t);	// (rules 4, E154 12-06, the package 10D: BHR-11) its OCLMonitorUpdate
		ra3HitReactionLines(behaviors, t);	// (rules 4, E187 12-07, the damage package: NBM-6) its HitReactionBehavior
		ra3AimWeaponLines(behaviors, t);	// (rules 4, E201 12-07, 8b-2 AIM_WEAPON: MCB1-1) its AimWeapon
		// OpenCNC (rules 4, E150 12-05, the OCL package 2 6B: PPW-11, R45A-13; 7AAD90, E1) its InvalidTargetsDeathUpdate (InvalidStatus):
		// kept by this module (no module of its own: the pool table stays 790); read only under rules 4 (GGC_RA3_PP_BEACONDEATH_OLD)
		for (const TokenObject &m : t.list("Behaviors"))
			if (m.isType("InvalidTargetsDeathUpdate"))
			{
				behaviors += "    RA3InvalidTargetsDeath = Yes\n";
				const std::string invalid = flagNames(m.getFlags("InvalidStatus", ObjectStatusWords), ObjectStatusNames);
				if (!invalid.empty())
					behaviors += "    RA3InvalidStatus = " + invalid + "\n";
				break;
			}
		// OpenCNC (rules 4, E145 12-04, the weapon package two: BHR-2; R45C-3: 6F0F10 / 73C140, E1 + E2) a ChargeWeaponUpdate (the
		// Wave-force tower's): its frames as the original takes them, trunc(trunc(seconds) x 15), its OverChargePercent and its
		// ObjectStatusValidation; kept by this module (no module of its own: the pool table stays 790); read only under rules 4
		for (const TokenObject &m : t.list("Behaviors"))
			if (m.isType("ChargeWeaponUpdate"))
			{
				behaviors += "    RA3ChargeFrames = " + std::to_string((int)((float)(int)m.getFloat("ChargeTime") * 15.0f)) + "\n";
				behaviors += "    RA3OverChargeFrames = " + std::to_string((int)((float)(int)m.getFloat("OverChargeTime") * 15.0f)) + "\n";
				behaviors += "    RA3OverChargePercent = " + num(m.getFloat("OverChargePercent")) + "\n";
				const TokenObject validation = m.object("ObjectStatusValidation");
				if (validation.valid())
				{
					const std::string required = flagNames(validation.getFlags("RequiredStatus", ObjectStatusWords), ObjectStatusNames);
					const std::string forbidden = flagNames(validation.getFlags("ForbiddenStatus", ObjectStatusWords), ObjectStatusNames);
					if (!required.empty())
						behaviors += "    RA3ChargeRequired = " + required + "\n";
					if (!forbidden.empty())
						behaviors += "    RA3ChargeForbidden = " + forbidden + "\n";
				}
				break;
			}
		// OpenCNC (rules 4, E148 12-05, the launch-point and garrison package C: AttackAssist; R44B-14 / R45B-9: 7C4400 / 7C34D0 /
		// 72AD40, E1 + E2) a NotifyWhenAttackingBehavior (the initiator: the Tesla coil, the Spectrum tower) and an
		// AttackAssistResponseBehavior (the responder: the coil, the Tesla trooper / tank, the Stingray), kept by this module (no
		// module of their own: the pool table stays 790); read only under rules 4. STAND-IN: AcceptableFriends as its
		// IncludeThing names (Relationship ALLIES), WeaponSlotID not written (ours: a slot a type)
		if (currentGame() == Game::RedAlert3 || currentGame() == Game::Uprising)
			for (const TokenObject &m : t.list("Behaviors"))
			{
				if (m.isType("NotifyWhenAttackingBehavior"))
				{
					behaviors += "    RA3NotifyRadius = " + num(m.getFloat("NotifyRadius")) + "\n";
					behaviors += "    RA3NotifyMaxFriends = " + std::to_string(m.getInt("MaxFriendsToNotify", 100)) + "\n";
					behaviors += "    RA3NotifyWeaponSlotType = " + std::to_string(m.getInt("WeaponSlotType", 0)) + "\n";
					behaviors += std::string("    RA3NotifyMobileFriends = ") + (m.getBool("HasMobileFriends") ? "Yes" : "No") + "\n";
					behaviors += std::string("    RA3NotifyIgnoreDisabled = ") + (m.getBool("IgnoreDisabledStatus") ? "Yes" : "No") + "\n";
					std::string friends;
					const TokenObject f = m.object("AcceptableFriends");
					if (f.valid())
						for (uint32_t id : f.ids("IncludeThing"))
							if (const Asset *g = opt.find ? opt.find("GameObject", id) : nullptr)
								friends += " " + objectName(g->instanceName());
					if (!friends.empty())
						behaviors += "    RA3NotifyFriends =" + friends + "\n";
				}
				else if (m.isType("AttackAssistResponseBehavior"))
				{
					behaviors += "    RA3AssistResponse = Yes\n";
					const std::string st = flagNames(m.getFlags("ObjectStatus", ObjectStatusWords), ObjectStatusNames);
					if (!st.empty())
						behaviors += "    RA3AssistStatus = " + st + "\n";
					if (m.has("WeaponSlotType"))
						behaviors += "    RA3AssistWeaponSlotType = " + std::to_string(m.getInt("WeaponSlotType", 0)) + "\n";
				}
			}
		behaviors += "  End\n";
	}
	// (R6.7 (3)) thrown by a FlingObject nugget: it flies there by itself
	if (flung.count(go.instanceId))
	{
		behaviors += "  Behavior = RA3FlungUpdate ModuleTag_RA3Flung\n";
		// (2026-10-29) a projectile (ProjectileUpdate: the Proton Collider's five beams) points along its way (down:
		// before, only turned to it about z, it lay on its side). GGC_RA3_FLUNG_TURN_OLD=1: as before
		const bool flungTurnOld = GGC_LOGIC_ENV("GGC_RA3_FLUNG_TURN_OLD") && GGC_LOGIC_ENV("GGC_RA3_FLUNG_TURN_OLD")[0] == '1';
		bool projectileFlight = false;
		for (const TokenObject &m : t.list("Behaviors"))
			projectileFlight |= m.isType("ProjectileUpdate");
		if (projectileFlight && !flungTurnOld)
			behaviors += "    OrientToFlight = Yes\n";
		ra3FallStepLines(behaviors, t, go.instanceId);	// OpenCNC (rules 4, E213 12-08, 9-4 OCP1-2) a FALL_TO_GROUND one's locomotor step
		behaviors += "  End\n";
	}
	// OpenCNC (rules 4, E213 12-08, 9-4 OCP1-2) a FALL_TO_GROUND one named by another importer (the rising balloon, defined last by
	// RA3Game's prepareMap): its RA3FlungUpdate with its locomotor's step (ra3LateFallerModule; GGC_RA3_HEIGHT_DIE_OLD=1: none, as before)
	if (!flung.count(go.instanceId))
		ra3LateFallerModule(behaviors, t, go.instanceId);
	// (R5.8) weapons that need an upgrade (Weapon Upgrade=...): one weapon set more for each, with the flags
	// RA3_UPGRADE_BIT0..4 of its index (1..31) that RA3WeaponSetUpgrade sets while the object has it (the IFV's
	// weapon by who is inside; one at a time)
	std::vector<uint32_t> weaponUpgrades;
	for (const TokenObject &m : weaponSetUpdates)
		for (const char *slotKind : {"WeaponSlotTurret", "WeaponSlotHardpoint", "WeaponSlotHierarchicalTurret"})
			for (const TokenObject &slot : m.list(slotKind))
				for (const TokenObject &w : slot.list("Weapon"))
				{
					const uint32_t u = refId(w, "Upgrade", "UpgradeTemplate");
					if (u && std::find(weaponUpgrades.begin(), weaponUpgrades.end(), u) == weaponUpgrades.end())
					{
						if (skipComboWeaponSets)
						{
							upgrade(u);
							weaponUpgrades.push_back(u);
						}
						else if (weaponUpgrades.size() < 31)
						{
							weaponUpgrades.push_back(u);
						}
						else
						{
							if (nativeWeaponSlots)
								upgrade(u);
							else
								res.skipped.push_back("Weapon upgrade " + hex(u) + " (more than 31)");
						}
					}
				}
	if (!skipComboWeaponSets)
	{
		for (size_t k = 0; k < weaponUpgrades.size(); ++k)
			behaviors += "  Behavior = RA3WeaponSetUpgrade ModuleTag_RA3WeaponSetUpgrade" + std::to_string(k + 1) + "\n    TriggeredBy = " +
			             upgrade(weaponUpgrades[k]) + "\n    Index = " + std::to_string(k + 1) + "\n  End\n";
	}
	std::string weaponSets, turret, independent, controlled, nativeSlotLines;
	std::string ra3TurretLater;	// OpenCNC (rules 4 in use, E245 12-13, TURRET_LATER_WEAPONS) ra3TurretLaterNote's notes
	// (rules 4 in use, r26 D S-6) the weapons of turret slots, and of hardpoint slots with their engine slot
	std::set<std::string> turretSlotWeapons;
	std::vector<std::pair<std::string, std::string>> hardpointAt;
	std::string slotMap;        // for the draw modules: engine slot n is RA3 slot <ID> weapon <Ordering>
	std::vector<RA3Slot> ra3Slots;  // the first combination with weapons: the slot map, the turret
	float turretScan = -1;          // (IDA round 15, 15.6.1) its turrets' target choosers' IdleScanDelay, the shortest; -1: none
	float turretReacquire = 60.0f, turretStartup = 0.0f;	// (S-C3) of the chooser the shortest comes from
	const bool choiceOldForNative = GGC_LOGIC_ENV("GGC_RA3_CHOICE_OLD") && GGC_LOGIC_ENV("GGC_RA3_CHOICE_OLD")[0] == '1';
	const bool slotChoiceForNative = !choiceOldForNative && (currentGame() == Game::RedAlert3 || currentGame() == Game::Uprising);
	if (nativeWeaponSlots && !weaponSetUpdates.empty())
		ra3EmitNativeWeaponSlots(nativeSlotLines, ra3TurretLater, turretSlotWeapons, hardpointAt, weaponSetUpdates,
			maxEngineSlots, slotChoiceForNative, skipComboWeaponSets);
	const unsigned upgradeChoices = skipComboWeaponSets ? 1u : ((unsigned)weaponUpgrades.size() + 1u);
	const unsigned totalCombos = skipComboWeaponSets ? 1u : ((1u << dynamicStatuses.size()) * upgradeChoices);
	for (unsigned comboAll = 0; comboAll < totalCombos; ++comboAll)
	{
		const unsigned combo = comboAll / upgradeChoices, upgradeIndex = comboAll % upgradeChoices;
		std::vector<uint32_t> st = status;
		std::string conditions;
		for (unsigned b = 0; b < 5; ++b)
			if (upgradeIndex >> b & 1)
				conditions += std::string(conditions.empty() ? "" : " ") + "RA3_UPGRADE_BIT" + std::to_string(b);
		for (size_t d = 0; d < dynamicStatuses.size(); ++d)
		{
			// (on in this combination, else off: also one the object starts with)
			const int bit = enumValue(ObjectStatusNames, dynamicStatuses[d].c_str());
			if (combo >> d & 1)
			{
				st[bit / 32] |= 1u << (bit % 32);
				conditions += std::string(conditions.empty() ? "" : " ") + "RA3_STATUS_" + std::to_string(d + 1);
			}
			else
				st[bit / 32] &= ~(1u << (bit % 32));
		}
		const std::vector<RA3Slot> slots = slotsFor(st, comboAll == 0 && !nativeWeaponSlots, upgradeIndex ? weaponUpgrades[upgradeIndex - 1] : 0);
		std::vector<RA3Slot> fallbackSlots;
		if (skipComboWeaponSets && slots.empty())
		{
			for (const TokenObject &m : weaponSetUpdates)
				for (const char *slotKind : {"WeaponSlotTurret", "WeaponSlotHardpoint", "WeaponSlotHierarchicalTurret"})
					for (const TokenObject &slot : m.list(slotKind))
					{
						RA3Slot rs;
						rs.turret = strcmp(slotKind, "WeaponSlotHardpoint") != 0;
						rs.id = slot.getU32("ID");
						rs.interleaved = slot.getBool("AllowInterleavedFiring");
						rs.criteria = slot.getInt("WeaponChoiceCriteria");
						rs.turretSettings = slot.object("TurretSettings");
						for (const TokenObject &w : slot.list("Weapon"))
							if (const Asset *wt = ref(w, "Template", "WeaponTemplate"))
								rs.weapons.push_back(std::make_pair(w.getInt("Ordering"), wt));
						std::stable_sort(rs.weapons.begin(), rs.weapons.end(),
							[](const std::pair<int, const Asset *> &a, const std::pair<int, const Asset *> &b) { return a.first < b.first; });
						if (!rs.weapons.empty())
							fallbackSlots.push_back(rs);
					}
		}
		const std::vector<RA3Slot> &metaSlots = (!slots.empty() || !skipComboWeaponSets) ? slots : fallbackSlots;
		const bool first = ra3Slots.empty() && !metaSlots.empty();
		if (first)
			ra3Slots = metaSlots;
		std::string weaponSet, setIndependent;
		int used = 0;
		// (R11.2 (5)) Red Alert 3, Uprising: each engine slot's RA3 slot and that slot's WeaponChoiceCriteria (a later slot's
		// alternatives too, while there are engine slots: the Riptide's torpedo for bridges); GGC_RA3_CHOICE_OLD=1: as before
		const bool choiceOld = GGC_LOGIC_ENV("GGC_RA3_CHOICE_OLD") && GGC_LOGIC_ENV("GGC_RA3_CHOICE_OLD")[0] == '1';
		const bool slotChoice = !choiceOld && (currentGame() == Game::RedAlert3 || currentGame() == Game::Uprising);
		std::string slotGroups, slotCriteria;
		int groupIdx = -1, lastGroupK = -1;
		for (size_t k = 0; k < slots.size(); ++k)
		{
			const RA3Slot &rs = slots[k];
			const char *rauCompatOld = GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD");
			if (!rauMultiTurretSlotsOn() && currentGame() == Game::Uprising && !(rauCompatOld && rauCompatOld[0] == '1') && slots.size() > 3 && k > 0 && !rs.weapons.empty())
			{
				auto samePod = [](const RA3Slot &a, const RA3Slot &b) {
					if (a.weapons.size() != b.weapons.size() || a.weapons.empty())
						return false;
					for (size_t w = 0; w < a.weapons.size(); ++w)
						if (a.weapons[w].second != b.weapons[w].second)
							return false;
					return true;
				};
				bool earlierTwin = false;
				for (size_t j = 0; j < k; ++j)
					if (samePod(rs, slots[j]))
						earlierTwin = true;
				int laterDistinctWeapons = 0;
				for (size_t mIdx = k + 1; mIdx < slots.size(); ++mIdx)
				{
					if (slots[mIdx].weapons.empty())
						continue;
					bool seenBefore = false;
					for (size_t j = 0; j < mIdx; ++j)
						if (samePod(slots[mIdx], slots[j]))
							seenBefore = true;
					if (!seenBefore)
						laterDistinctWeapons += (int)slots[mIdx].weapons.size();
				}
				if (earlierTwin && (used >= 3 || used + (int)rs.weapons.size() + laterDistinctWeapons > 3))
					continue; // reserve engine slots for distinct weapon pods and skip already-represented twin pods
			}
			for (size_t i = 0; i < rs.weapons.size(); ++i)
			{
				if (!rauMultiTurretSlotsOn() && currentGame() == Game::Uprising && !(rauCompatOld && rauCompatOld[0] == '1') && i > 0 && used < 3)
				{
					int laterDistinctPods = 0;
					for (size_t mIdx = k + 1; mIdx < slots.size(); ++mIdx)
					{
						if (slots[mIdx].weapons.empty())
							continue;
						bool seenBefore = false;
						for (size_t j = 0; j < mIdx; ++j)
							if (!slots[j].weapons.empty() && slots[mIdx].weapons[0].second == slots[j].weapons[0].second)
								seenBefore = true;
						if (!seenBefore)
							++laterDistinctPods;
					}
					if (used + 1 + laterDistinctPods > 3)
						continue; // reserve 1 slot for each remaining distinct pod's primary weapon
				}
				if ((!slotChoice && k > 0 && i > 0) || used >= maxEngineSlots)
				{
					res.skipped.push_back(std::string("Weapon ") + rs.weapons[i].second->instanceName() +
					                      (used >= maxEngineSlots ? " (no engine weapon slot left)" : " (a later slot's alternative)"));
					continue;
				}
				const std::string weaponName = weapon(*rs.weapons[i].second);
				weaponSet += std::string("    Weapon = ") + SLOTS[used] + " " + weaponName + "\n";
				ra3SlotOfLine(weaponSet, SLOTS[used], rs.id, rs.turret);	// OpenCNC (rules 4 in use, E254 12-14, SLOT_TURRET_AIM)
				if (rs.turret)
					turretSlotWeapons.insert(weaponName);
				else
					hardpointAt.push_back(std::make_pair(weaponName, std::string(SLOTS[used])));
				ra3TurretLaterNote(ra3TurretLater, first, rs.turret, rs.id, weaponName, SLOTS[used]);	// OpenCNC (E245 12-13, TURRET_LATER_WEAPONS)
				if (k > 0)
					setIndependent += std::string(setIndependent.empty() ? "" : " ") + SLOTS[used];
				if (slotChoice)
				{
					if ((int)k != lastGroupK)
					{
						lastGroupK = (int)k;
						++groupIdx;
					}
					static const char *const CRITERIA[] = { "PREFER_MOST_DAMAGE", "PREFER_LONGEST_RANGE", "PREFER_GRAB_OVER_DAMAGE",
					                                        "PREFER_LEAST_MOVEMENT", "SELECT_AT_RANDOM", "USE_WEAPONSET_DEFAULT_CRITERIA" };
					slotGroups += " " + std::to_string(groupIdx);
					slotCriteria += std::string(" ") + CRITERIA[rs.criteria >= 0 && rs.criteria < 6 ? rs.criteria : 0];
				}
				if (first)
				{
					slotMap += " " + std::to_string(rs.id) + " " + std::to_string(rs.weapons[i].first);
					if (rs.turret)
						controlled += std::string(controlled.empty() ? "" : " ") + SLOTS[used];
				}
				++used;
			}
			const TokenObject &ts = rs.turretSettings;
			if (first && rs.turret && ts.valid())
			{
				const TokenObject chooser = ts.object("TurretAITargetChooserData");
				const float delay = chooser.valid() ? chooser.getFloat("IdleScanDelay", 0.8f) : 0.8f;
				if (turretScan < 0 || delay < turretScan)	// (S-C3) the chooser the shortest comes from: its other two
				{
					turretReacquire = chooser.valid() ? chooser.getFloat("ReacquireDelay", 60.0f) : 60.0f;
					turretStartup = chooser.valid() ? chooser.getFloat("StartupDelay", 0.0f) : 0.0f;
				}
				turretScan = turretScan < 0 ? delay : std::min(turretScan, delay);
			}
			if (first && rs.turret && ts.valid() && turret.empty())
			{
				turret = "    Turret\n";
				ra3MainTurretNote(turret, ra3TurretLater, rs.id, ts, this);	// OpenCNC (rules 4 in use, E254 12-14, SLOT_TURRET_AIM / TURRET_ARC_PICK)
				turret += "      TurretTurnRate = " + num(ts.getFloat("TurretTurnRate", 180)) + "\n";
				// (S3-2, IDA round 11 11.9, round 13 13.6) Red Alert 3's turret when idle: Idle waits MinIdleScanTime to
				// MaxIdleScanTime, Scan turns up to MaxIdleScanAngle either side of its natural angle, Hold 2 s, Recenter; idle
				// turning at IdleTurnRateModifier of its rate (attack aiming at the full rate); its natural angle and turn range
				// (MaxDeflectionClockwise / AntiClockwise, RecenterWhenOutOfTurnRange); with an InvalidIdleScanObjectStatus (the
				// busy branch) no idle scan. GGC_RA3_TURRETDATA_OLD=1: only the turn rate and pitch, as before
				const bool turretDataOld = GGC_LOGIC_ENV("GGC_RA3_TURRETDATA_OLD") && GGC_LOGIC_ENV("GGC_RA3_TURRETDATA_OLD")[0] == '1';
				if (!turretDataOld && (currentGame() == Game::RedAlert3 || currentGame() == Game::Uprising))
				{
					const float scanTime = ts.getFloat("MaxIdleScanTime"), scanAngle = ts.getFloat("MaxIdleScanAngle");
					if (scanTime > 0 || scanAngle > 0)
					{
						turret += "      MinIdleScanInterval = " + num(roundf(ts.getFloat("MinIdleScanTime") * 1000)) + "\n";
						turret += "      MaxIdleScanInterval = " + num(roundf(scanTime * 1000)) + "\n";
						turret += "      MinIdleScanAngle = " + num(ts.getFloat("MinIdleScanAngle")) + "\n";
						turret += "      MaxIdleScanAngle = " + num(scanAngle) + "\n";
					}
					turret += "      RA3IdleTurnRateModifier = " + num(ts.getFloat("IdleTurnRateModifier", 0.5f)) + "\n";
					const float natural = ts.getFloat("NaturalTurretAngle");
					if (natural != 0)
						turret += "      NaturalTurretAngle = " + num(natural * 180.0f / kPi) + "\n";
					const float cw = ts.getFloat("MaxDeflectionClockwise", kPi), acw = ts.getFloat("MaxDeflectionAntiClockwise", kPi);
					if (cw < kPi - 1e-4f || acw < kPi - 1e-4f)
						turret += "      RA3MaxDeflection = " + num(cw * 180.0f / kPi) + " " + num(acw * 180.0f / kPi) + "\n";
					if (!ts.getBool("RecenterWhenOutOfTurnRange", true))
						turret += "      RA3RecenterWhenOutOfTurnRange = No\n";
					const std::string busy = flagNames(ts.getFlags("InvalidIdleScanObjectStatus", ObjectStatusWords), ObjectStatusNames);
					if (!busy.empty())
						turret += "      RA3InvalidIdleScanStatus = " + busy + "\n";
					// (rules 4 only in use, r26 D S-5) BlindFireDistance (TurretAIData +80; only the Kirov has one, 100)
					if (ts.getFloat("BlindFireDistance") > 0)
						turret += "      RA3BlindFireDistance = " + num(ts.getFloat("BlindFireDistance")) + "\n";
				}
				if (ts.getBool("AllowsPitch"))
				{
					turret += "      AllowsPitch = Yes\n";
					turret += "      TurretPitchRate = " + num(ts.getFloat("TurretPitchRate", 180)) + "\n";
					turret += "      MinPhysicalPitch = " + num(ts.getFloat("MinimumPitch") * 180.0f / kPi) + "\n";
				}
				turret += "      ControlledWeaponSlots = @SLOTS@\n";
				rauTurretSlotLines(turret, rs.id, weaponSetUpdates);
				turret += "    End\n";
			}
		}
		if (first && slots.empty() && !metaSlots.empty())
		{
			int metaUsed = 0;
			for (size_t k = 0; k < metaSlots.size(); ++k)
			{
				const RA3Slot &rs = metaSlots[k];
				for (size_t i = 0; i < rs.weapons.size() && metaUsed < maxEngineSlots; ++i)
				{
					if (!slotChoice && k > 0 && i > 0)
						continue;
					slotMap += " " + std::to_string(rs.id) + " " + std::to_string(rs.weapons[i].first);
					if (rs.turret)
						controlled += std::string(controlled.empty() ? "" : " ") + SLOTS[metaUsed];
					++metaUsed;
				}
				const TokenObject &ts = rs.turretSettings;
				if (rs.turret && ts.valid())
				{
					const TokenObject chooser = ts.object("TurretAITargetChooserData");
					const float delay = chooser.valid() ? chooser.getFloat("IdleScanDelay", 0.8f) : 0.8f;
					if (turretScan < 0 || delay < turretScan)
					{
						turretReacquire = chooser.valid() ? chooser.getFloat("ReacquireDelay", 60.0f) : 60.0f;
						turretStartup = chooser.valid() ? chooser.getFloat("StartupDelay", 0.0f) : 0.0f;
					}
					turretScan = turretScan < 0 ? delay : std::min(turretScan, delay);
				}
				if (rs.turret && ts.valid() && turret.empty())
				{
					turret = "    Turret\n";
					ra3MainTurretNote(turret, ra3TurretLater, rs.id, ts, this);
					turret += "      TurretTurnRate = " + num(ts.getFloat("TurretTurnRate", 180)) + "\n";
					const bool turretDataOld = GGC_LOGIC_ENV("GGC_RA3_TURRETDATA_OLD") && GGC_LOGIC_ENV("GGC_RA3_TURRETDATA_OLD")[0] == '1';
					if (!turretDataOld && (currentGame() == Game::RedAlert3 || currentGame() == Game::Uprising))
					{
						const float scanTime = ts.getFloat("MaxIdleScanTime"), scanAngle = ts.getFloat("MaxIdleScanAngle");
						if (scanTime > 0 || scanAngle > 0)
						{
							turret += "      MinIdleScanInterval = " + num(roundf(ts.getFloat("MinIdleScanTime") * 1000)) + "\n";
							turret += "      MaxIdleScanInterval = " + num(roundf(scanTime * 1000)) + "\n";
							turret += "      MinIdleScanAngle = " + num(ts.getFloat("MinIdleScanAngle")) + "\n";
							turret += "      MaxIdleScanAngle = " + num(scanAngle) + "\n";
						}
						turret += "      RA3IdleTurnRateModifier = " + num(ts.getFloat("IdleTurnRateModifier", 0.5f)) + "\n";
						const float natural = ts.getFloat("NaturalTurretAngle");
						if (natural != 0)
							turret += "      NaturalTurretAngle = " + num(natural * 180.0f / kPi) + "\n";
						const float cw = ts.getFloat("MaxDeflectionClockwise", kPi), acw = ts.getFloat("MaxDeflectionAntiClockwise", kPi);
						if (cw < kPi - 1e-4f || acw < kPi - 1e-4f)
							turret += "      RA3MaxDeflection = " + num(cw * 180.0f / kPi) + " " + num(acw * 180.0f / kPi) + "\n";
						if (!ts.getBool("RecenterWhenOutOfTurnRange", true))
							turret += "      RA3RecenterWhenOutOfTurnRange = No\n";
						const std::string busy = flagNames(ts.getFlags("InvalidIdleScanObjectStatus", ObjectStatusWords), ObjectStatusNames);
						if (!busy.empty())
							turret += "      RA3InvalidIdleScanStatus = " + busy + "\n";
						if (ts.getFloat("BlindFireDistance") > 0)
							turret += "      RA3BlindFireDistance = " + num(ts.getFloat("BlindFireDistance")) + "\n";
					}
					if (ts.getBool("AllowsPitch"))
					{
						turret += "      AllowsPitch = Yes\n";
						turret += "      TurretPitchRate = " + num(ts.getFloat("TurretPitchRate", 180)) + "\n";
						turret += "      MinPhysicalPitch = " + num(ts.getFloat("MinimumPitch") * 180.0f / kPi) + "\n";
					}
					turret += "      ControlledWeaponSlots = @SLOTS@\n";
					rauTurretSlotLines(turret, rs.id, weaponSetUpdates);
					turret += "    End\n";
				}
			}
		}
		if (weaponSet.empty() && dynamicStatuses.empty() && weaponUpgrades.empty() && nativeSlotLines.empty())
			continue;
		weaponSets += "  WeaponSet\n    Conditions = " + (conditions.empty() ? std::string("None") : conditions) + "\n" + weaponSet;
		if (!setIndependent.empty())
			weaponSets += "    IndependentSlots = " + setIndependent + "\n";
		if (!slotGroups.empty())
			weaponSets += "    RA3SlotGroups =" + slotGroups + "\n    RA3SlotCriteria =" + slotCriteria + "\n";
		if (!slots.empty() && !slots[0].interleaved)
			weaponSets += "    NoInterleavedFiring = Yes\n";
		weaponSets += "  End\n";
		if (independent.empty())
			independent = setIndependent;
	}
	{
		const size_t at = turret.find("@SLOTS@");
		if (at != std::string::npos)
			turret.replace(at, 7, controlled.empty() ? std::string("PRIMARY") : controlled);
	}
	{
		// (rules 4 in use, r26 D S-6) a hardpoint slot's weapon (WeaponSlotHardpoint) in an engine slot the turret controls
		// (the Apocalypse's harpoon: PRIMARY, as its turret's cannon) is not the turret's (TurretAI::isOwnersCurWeaponOnTurret)
		const std::string ctl = " " + (controlled.empty() ? std::string("PRIMARY") : controlled) + " ";
		std::string list;
		for (const std::pair<std::string, std::string> &h : hardpointAt)
			if (ctl.find(" " + h.second + " ") != std::string::npos && !turretSlotWeapons.count(h.first) &&
			    (" " + list + " ").find(" " + h.first + " ") == std::string::npos)
				list += (list.empty() ? "" : " ") + h.first;
		const size_t at = turret.find("      ControlledWeaponSlots = ");
		if (!list.empty() && at != std::string::npos)
			turret.insert(turret.find("\n", at) + 1, "      RA3HardpointWeapons = " + list + "\n");
	}
	ra3TurretLaterLine(turret, ra3TurretLater, controlled, hardpointAt);	// OpenCNC (rules 4 in use, E245 12-13, TURRET_LATER_WEAPONS)
	ra3SlotTurretBlocks(turret, ra3TurretLater, weaponSetUpdates, res.skipped, this);	// OpenCNC (rules 4 in use, E254 12-14, SLOT_TURRET_AIM)
	rauPruneEmittedWeaponSkips(res.skipped, weaponSets + nativeSlotLines, opt.prefix);
	const std::string weaponSet = (ra3Slots.empty() && nativeSlotLines.empty()) ? std::string() : (nativeSlotLines + weaponSets);
	if (binOut)
		collectWeaponSlotsAndSetsFromLines(nativeSlotLines, weaponSets, slotMap, *binOut);
	else
		s += weaponSet;

	// --- body: every engine object needs one ---
	// (R6.7) the player's spell book (its powers' holder) cannot die: ImmortalBody (an InactiveBody is dead to its modules:
	// its powers would not go off)
	const bool spellBook = hasKindOf(t, "SPELL_BOOK");
	if (binOut)
	{
		collectBodyModule(t, spellBook, *binOut);
		s.clear();
	}
	else
	{
	bool hasBody = false;
	for (const TokenObject &b : modules(t, "Body"))
	{
		if (spellBook)
			break;
		// the bodies that can be hurt become the engine's ActiveBody (StructureBody and PropBody are
		// ActiveBody with a few more fields in RA3); immortal and highlander bodies keep their names. (0.4) The shield of
		// the Scrin's and Tiberian Twilight's ShieldBody (ShieldAmount...) not yet: its health only
		const char *engineBody = nullptr;
		if (b.isType("ActiveBody") || b.isType("StructureBody") || b.isType("PropBody"))
			engineBody = "ActiveBody";
		else if (b.isType("ShieldBody") && structuredGame(currentGame()))
			engineBody = "CC3ShieldBody";   // (multi-game 1.3.15) the Scrin's force field: below
		else if (b.isType("ShieldBody"))
		{
			engineBody = "ActiveBody";
			res.skipped.push_back("Body/ShieldBody shield (ShieldAmount " + num(b.getFloat("ShieldAmount")) + ": not yet)");
		}
		else if (b.isType("HighlanderBody"))
			engineBody = "HighlanderBody";
		else if (b.isType("ImmortalBody"))
			engineBody = "ImmortalBody";
		// (bridges, commit 1; with the rules' "bridge") the bridges' bodies: the shell's ManagerBody (Red Alert 3's
		// ImmortalBody under it), the centre pieces' ManagedActiveBody, the end caps' and gatehouses' ManagedImmortalBody.
		// What makes them managed (the shell's damage passed on to the pieces: B8, round 19) is not known yet: the engine's
		// bodies alone (the shell's part list says which objects are a bridge's)
		else if (opt.ra3Bridges && b.isType("ManagerBody"))
			engineBody = "ImmortalBody";
		else if (opt.ra3Bridges && b.isType("ManagedActiveBody"))
			engineBody = "ActiveBody";
		else if (opt.ra3Bridges && b.isType("ManagedImmortalBody"))
		{
			engineBody = "ImmortalBody";
			// (bridges, commit 4) its DamageRangeModifier: the shell's BridgeBuilder carries the gatehouse's
		}
		if (!engineBody)
		{
			res.skipped.push_back("Body/" + moduleName(b.type()));
			continue;
		}
		const float maxHealth = b.getFloat("MaxHealth", 100);
		float initial = b.getFloat("InitialHealth", -1);
		if (initial <= 0)
			initial = maxHealth;
		s += std::string("  Body = ") + engineBody + " ModuleTag_RA3Body\n";
		s += "    MaxHealth = " + num(maxHealth) + "\n    InitialHealth = " + num(initial) + "\n";
		// OpenCNC (rules 4, E138 12-01, NBM-2 (a) / GOC-1 / R44C-1: PropBody's body interface 7A32D0, E1 + E2) a PropBody (the
		// props, the trees, the collapse and dying objects: no MaxHealth, 0 in the original) takes a hit only with its kill flag;
		// ActiveBody reads RA3PropBody under rules 4 (GGC_RA3_PROPBODY_OLD), its 100 kept for the readers of the full health
		if (b.isType("PropBody"))
			s += "    RA3PropBody = Yes\n";
		if (!strcmp(engineBody, "CC3ShieldBody"))
		{
			// (multi-game 1.3.15) the shield: its amount, armor, recharge, model condition and effects (CC3ShieldBody.h)
			s += "    ShieldAmount = " + num(b.getFloat("ShieldAmount")) + "\n";
			if (const Asset *a = ref(b, "ShieldArmor", "ArmorTemplate"))
				s += "    ShieldArmor = " + armor(*a) + "\n";
			s += "    ShieldRechargeIdleTime = " + num(roundf(b.getFloat("ShieldRechargeIdleTime") * 1000)) + "\n";
			if (const char *c = b.has("ShieldActiveModelCondition") ? enumName(ModelConditionNames, b.getInt("ShieldActiveModelCondition", -1)) : nullptr)
				if (strcmp(c, "INVALID") != 0)
					s += std::string("    ShieldActiveModelCondition = ") + c + "\n";
			for (const char *f : {"ShieldEnabledFX", "ShieldDepleteFX", "ShieldRechargeEndFX", "ShieldTakeDamageFX"})
				if (const Asset *fx = ref(b, f, "FXList"))
					s += std::string("    ") + f + " = " + fxList(*fx) + "\n";
		}
		s += "  End\n";
		hasBody = true;
		break;
	}
	if (spellBook)
		s += "  Body = ImmortalBody ModuleTag_RA3Body\n    MaxHealth = 100\n    InitialHealth = 100\n  End\n";
	else if (!hasBody)
		s += "  Body = InactiveBody ModuleTag_RA3Body\n  End\n";
	} // end if (!binOut)

	// --- AI ---
	bool ai = false;
	TokenObject jet, harvester, aiModule;
	for (const TokenObject &a : modules(t, "AI"))
	{
		// (R6.6) an aircraft's: the engine's JetAIUpdate (below); (multi-game 1.3.16) Command & Conquer 3's transport helicopters
		if (a.isType("JetAIUpdate") || transportHelicopterAI(a))
			jet = a;
		// (multi-game 1.4.1) Command & Conquer 3's, Kane's Wrath's harvesters (below)
		else if (a.isType("SupplyTruckAIUpdate") && cc3Economy() && a.getBool("HarvestTiberium"))
			harvester = a;
		else if (a.isType("AnimalAIUpdate") && (opt.ra3Rules4 || currentGame() == Game::Uprising) &&
		         !(GGC_LOGIC_ENV("GGC_RAU_AI_FSM_OLD") && GGC_LOGIC_ENV("GGC_RAU_AI_FSM_OLD")[0] == '1'))
			;
		else if (!a.isType("AIUpdate"))
		{
			res.skipped.push_back("AI/" + moduleName(a.type()));
			continue;
		}
		else
			aiModule = a;
		ai = true;
	}
	// (R6.1) a miner (OreMinerBehavior): the engine's supply truck, one load a trip (the ore mine says what it is worth
	// and how long it takes), DeliveryTime at the refinery; it goes to work by itself, to the best mine anywhere
	TokenObject miner;
	for (const TokenObject &m : t.list("Behaviors"))
		if (m.isType("OreMiner"))
			miner = m;
	// (S3-0) which of the original's main state machines the AI module asks for (its StateMachine: the schema's
	// StateMachineType, 0 AIStateMachine .. 15 DiveBomberJetAIStateMachine; 7 UnitAIStateMachine for most units):
	// RA3StateMachine builds its table by it
	auto machineMode = [](const TokenObject &m) { return "    RA3MachineMode = " + num((float)m.getInt("StateMachine", 0)) + "\n"; };
	if (miner.valid())
	{
		s += "  Behavior = SupplyTruckAIUpdate ModuleTag_RA3AI\n";
		s += turret;
		if (aiModule.valid())
			s += machineMode(aiModule);
		ra3RotateAimLine(s, aiModule);
		rauWeaponSetActiveLine(s, weaponSetUpdates);
		if ((currentGame() == Game::RedAlert3 || currentGame() == Game::Uprising) && ra3LocoXsdImportOn())
			ra3DefaultLocomotorSetLine(s, aiModule);
		ra3EmitChooserLines(s, aiModule, turretScan, turretReacquire, turretStartup);
		s += "    AutoAcquireEnemiesWhenIdle = Yes Stealthed\n";
		s += "    MaxBoxes = 1\n";
		s += "    SupplyCenterActionDelay = " + num(roundf(miner.getFloat("DeliveryTime", 1) * 1000)) + "\n";
		ra3MinerCapacityLine(s, miner);	// (rules 4, E234 12-12, P1 REFINE_STEP: R50C-2) not inlined (Importer::object's frame)
		s += "    SupplyWarehouseActionDelay = 0\n";
		s += "    SupplyWarehouseScanDistance = 100000\n";
		s += "    RA3StartsGathering = Yes\n";
		// (not while it has a status its ObjectStatusValidation forbids: the Soviet miner's armour, the Japanese one's gun)
		const TokenObject v = miner.object("ObjectStatusValidation");
		const std::string forbidden = v.valid() ? flagNames(v.getFlags("ForbiddenStatus", ObjectStatusWords), ObjectStatusNames) : "";
		if (!forbidden.empty())
			s += "    RA3ForbiddenStatus = " + forbidden + "\n";
		s += "  End\n";
	}
	else if (harvester.valid())
	{
		// (multi-game 1.4.1) Command & Conquer 3's, Kane's Wrath's harvester (SupplyTruckAIUpdate with HarvestTiberium): the
		// engine's supply truck at the Tiberium crystals (each a supply warehouse: CC3TiberiumField), MaxBoxes a load (200: green
		// Tiberium's 1400), a full crystal in HarvestPreparationTime + HarvestActionTime (CC3HarvestTime), on to the next crystal
		// of the same field (within 250: a field's radius is 200) till it is full, then to the refinery; to work by itself
		s += "  Behavior = SupplyTruckAIUpdate ModuleTag_RA3AI\n";
		s += turret;
		s += "    AutoAcquireEnemiesWhenIdle = Yes Stealthed\n";
		s += "    MaxBoxes = " + std::to_string(harvester.getU32("MaxBoxes", 1)) + "\n";
		s += "    SupplyCenterActionDelay = " + num(roundf(harvester.getFloat("SupplyCenterActionDelay") * 1000)) + "\n";
		s += "    SupplyWarehouseActionDelay = 0\n";
		s += "    SupplyWarehouseScanDistance = " + num(harvester.getFloat("SupplyWarehouseScanDistance", 5000)) + "\n";
		s += "    CC3HarvestTime = " + num(roundf((harvester.getFloat("HarvestPreparationTime") + harvester.getFloat("HarvestActionTime")) * 1000)) + "\n";
		s += "    CC3HarvestNearRange = 250\n";
		s += "    RA3StartsGathering = Yes\n";
		s += "  End\n";
	}
	else if (jet.valid())
	{
		// (R6.6) an aircraft: the engine's JetAIUpdate without a runway (its helicopter state machine: up and down where it
		// is), its parking space at its airfield kept while it flies (KeepsParkingSpaceWhenAirborne), back there when its
		// weapons that reload there are empty (AutoReloadsClip RETURN_TO_BASE) or its victim is dead
		// (ReturnToBaseWhenVictimDead), damage when they are empty and it has nowhere to go (OutOfAmmoDamagePerSecond),
		// another pass when it cannot aim (CirclesForAttack)
		s += "  Behavior = JetAIUpdate ModuleTag_RA3AI\n";
		s += turret;
		s += machineMode(jet);
		s += "    AutoAcquireEnemiesWhenIdle = Yes Stealthed\n";
		s += "    NeedsRunway = No\n";
		s += std::string("    KeepsParkingSpaceWhenAirborne = ") + (jet.getBool("KeepsParkingSpaceWhenAirborne") ? "Yes" : "No") + "\n";
		if (jet.getFloat("OutOfAmmoDamagePerSecond") > 0)
			s += "    OutOfAmmoDamagePerSecond = " + num(jet.getFloat("OutOfAmmoDamagePerSecond") * 100) + "%\n";
		if (jet.getBool("ReturnToBaseWhenVictimDead"))
			s += "    RA3ReturnToBaseWhenVictimDead = Yes\n";
		// (R6.6) a transport helicopter (StateMachine TransportHelicopterAIStateMachine, 13 in the schema's StateMachineType:
		// the Twinblade): it lands where it is for its passengers
		if (jet.getInt("StateMachine") == 13 || transportHelicopterAI(jet))
			s += "    RA3TransportHelicopter = Yes\n";
		// (R6.10 (2)) one that comes round again when it cannot aim at its target from where it is (CirclesForAttack: the
		// leeched drone, the Vindicator, the Century bomber)
		if (jet.getBool("CirclesForAttack"))
			s += "    RA3CirclesForAttack = Yes\n";
		if (jet.getFloat("ParkingOffset") != 0.0f)
			s += "    RA3ParkingOffset = " + num(jet.getFloat("ParkingOffset")) + "\n";
		ra3RotateAimLine(s, jet);
		rauWeaponSetActiveLine(s, weaponSetUpdates);
		// (rules 4, F10; round 24 B A2) the locomotor set its take-off and landing take (DefaultLocomotorSet: the Sea-Wing's
		// SUPERSONIC); the schema's numbers are the engine's LocomotorSetType up to SUPERSONIC, ATTACKING is its own
		ra3DefaultLocomotorSetLine(s, jet);
		ra3EmitChooserLines(s, jet, turretScan, turretReacquire, turretStartup);
		s += "  End\n";
		// OpenCNC (rules 4, E168 12-06, FIRSTMODULE) the Sea-wing's other AI module after this one (ra3FirstAIModuleBlock)
		ra3EmitFirstAIModuleBlock(s, t, aiModule, turret, turretScan, turretReacquire, turretStartup, curved(t), weaponSetUpdates);
		// (multi-game 1.3.16) one called for (the Ox): gone once it has let its passengers out (FlyOffMapOnUnload)
		if (transportHelicopterAI(jet) && jet.getBool("FlyOffMapOnUnload"))
			s += "  Behavior = CC3FlyOffAfterUnloadUpdate ModuleTag_CC3FlyOff\n  End\n";
	}
	else if (ra3EmitAnimalAI(s, t, turret, ai))
	{
	}
	else if (ai || !weaponSet.empty())
	{
		s += "  Behavior = AIUpdateInterface ModuleTag_RA3AI\n";
		s += turret;
		if (aiModule.valid())
			s += machineMode(aiModule);
		ra3RotateAimLine(s, aiModule);	// OpenCNC (rules 4 in use, E254 12-14, ROTATE_AIM)
		rauWeaponSetActiveLine(s, weaponSetUpdates);	// OpenCNC (Uprising RU1-13)
		if ((currentGame() == Game::RedAlert3 || currentGame() == Game::Uprising) && ra3LocoXsdImportOn())
			ra3DefaultLocomotorSetLine(s, aiModule);
		ra3EmitChooserLines(s, aiModule, turretScan, turretReacquire, turretStartup);
		// (R5.10) also while stealthed or disguised (a Mirage tank firing from where it stood as a tree); (R6.7 (4)) an
		// airstrike's bomber keeps its bombs for its target (RA3ParabolicCurveUpdate drops them)
		s += curved(t) ? "    AutoAcquireEnemiesWhenIdle = No\n" : "    AutoAcquireEnemiesWhenIdle = Yes Stealthed\n";
		s += "  End\n";
		ra3EmitFirstAIModuleBlock(s, t, ra3FirstPlainAIModule(t), turret, turretScan, turretReacquire, turretStartup, curved(t), weaponSetUpdates);
	}
	if (binOut)
	{
		appendModulesFromBlockText(*binOut, s, 0);
		s.clear();
	}
	// (S-D, SM-10 (a); IDA round 34 R34-07, E1: 80E310 keeps the target record's +32 = max(1.0, each ObjectVisionRange's
	// Range); 836A80's second scan reaches the vision times it) its own target chooser's, as an object key of Red Alert
	// 3's (1.0 when not written: Generals' INI never has it). guardVictim reads it under rules 4 unless
	// GGC_RA3_VISION_MULT_OLD=1
	if ((aiModule.valid() || jet.valid()) && (currentGame() == Game::RedAlert3 || currentGame() == Game::Uprising))
	{
		const TokenObject chooser = (aiModule.valid() ? aiModule : jet).object("UnitAITargetChooserData");
		float multiple = 1.0f;
		if (chooser.valid())
			for (const TokenObject &r : chooser.list("ObjectVisionRange"))
				multiple = std::max(multiple, r.getFloat("Range", 1.0f));
		if (multiple > 1.0f)
		{
			if (binOut)
			{
				binOut->hasRA3VisionScanMultiplier = true;
				binOut->ra3VisionScanMultiplier = multiple;
			}
			else
				s += "  RA3VisionScanMultiplier = " + num(multiple) + "\n";
		}
	}
	if (!locoLine.empty())
	{
		if (ai || !weaponSet.empty())
		{
			if (binOut)
				binOut->bindLocomotorsAfterModuleIndex = (int)binOut->modules.size();
			else
				s += locoLine;
		}
		else
			res.notes.push_back(id + ": a locomotor without an AI module is left out");
	}
	if (binOut)
	{
		appendModulesFromBlockText(*binOut, behaviors, 0);
		if ((vehicle || infantry) && !structuredGame(currentGame()))
		{
			bool disguises = false;
			for (const TokenObject &m : t.list("Behaviors"))
				disguises |= m.isType("SpecialDisguiseUpdate");
			if (!disguises)
			{
				const bool fieldOpacityOld = GGC_LOGIC_ENV("GGC_RA3_FIELD_OPACITY_OLD") && GGC_LOGIC_ENV("GGC_RA3_FIELD_OPACITY_OLD")[0] == '1';
				BinaryModuleSpec ms;
				ms.kind = BinaryModuleSpec::MOD_INVISIBILITY_STEALTH;
				ms.moduleType = 0;
				ms.className = "StealthUpdate";
				ms.moduleTag = "ModuleTag_RA3Invisibility";
				ms.invisStealth.ra3ReinvisibilityDelay = t.getFloat("ReinvisibilityDelay", 0.5f);
				ms.invisStealth.friendlyOpacityFull = !fieldOpacityOld;
				ms.invisStealth.ra3FieldFireStatus = (currentGame() == Game::RedAlert3 || currentGame() == Game::Uprising);
				binOut->modules.push_back(std::move(ms));
			}
		}
		if (hordeMember)
		{
			BinaryModuleSpec hm;
			hm.kind = BinaryModuleSpec::MOD_EMPTY;
			hm.moduleType = 0;
			hm.className = "CC3HordeMemberUpdate";
			hm.moduleTag = "ModuleTag_CC3HordeMember";
			binOut->modules.push_back(std::move(hm));
		}
		collectCreateFX(t, *binOut);
		collectGeometry(t, id, *binOut);
		appendModulesFromBlockText(*binOut, soundClientBehaviors(t), 2);
		appendModulesFromBlockText(*binOut, evaClientUpdates(t), 2);
		collectEvaEvents(t, *binOut);
		for (const char *list : {"ClientBehaviors"})
			for (const TokenObject &m : t.list(list))
				if (!m.isType("ModelConditionAudioLoopClientBehavior") &&
				    !m.isType("ModelConditionSoundSelectorClientBehavior") &&
				    !m.isType("AnimationSoundClientBehavior") &&
				    !m.isType("UpgradeSoundSelectorClientBehavior") &&
				    !m.isType("RandomSoundSelectorClientBehavior") &&
				    !m.isType("ModelConditionEvaEventSelectorClientBehavior"))
					res.skipped.push_back(std::string(list) + "/" + moduleName(m.type()));
		return std::string();
	}
	// (R5.10) a Mirage tank's field (RA3InvisibilityBroadcastUpdate) stealths the infantry and vehicles around it: every
	// one of them can be (the engine's StealthUpdate, given for a while; not while it fires), but for the ones that
	// disguise (their StealthUpdate is that)
	// (multi-game 1.3.12: not Command & Conquer 3's, Kane's Wrath's: only those with stealth of their own can be given it)
	if ((vehicle || infantry) && !structuredGame(currentGame()))
	{
		bool disguises = false;
		for (const TokenObject &m : t.list("Behaviors"))
			disguises |= m.isType("SpecialDisguiseUpdate");
		if (!disguises)
		{
			behaviors += "  Behavior = StealthUpdate ModuleTag_RA3Invisibility\n";
			behaviors += "    StealthDelay = 0\n    InnateStealth = No\n    GrantedBySpecialPower = Yes\n    GrantKeptOnCommands = Yes\n";
			// (rules 4, E88 11-29, R41C-7) the GameObject's ReinvisibilityDelay (+0x16C, 0.5 s; read under rules 4 only)
			behaviors += "    RA3ReinvisibilityDelay = " + num(t.getFloat("ReinvisibilityDelay", 0.5f)) + "\n";
			// (2026-10-30, test7) its own player and his allies see it as it is: the original's units in the field are
			// drawn whole (not the engine's see-through pulse, 50%..100%). GGC_RA3_FIELD_OPACITY_OLD=1: the pulse, as before
			const bool fieldOpacityOld = GGC_LOGIC_ENV("GGC_RA3_FIELD_OPACITY_OLD") && GGC_LOGIC_ENV("GGC_RA3_FIELD_OPACITY_OLD")[0] == '1';
			if (!fieldOpacityOld)
				behaviors += "    FriendlyOpacityMin = 100%\n    FriendlyOpacityMax = 100%\n";
			behaviors += "    StealthForbiddenConditions = FIRING_PRIMARY FIRING_SECONDARY FIRING_TERTIARY\n";
			ra3FieldFireStatusLine(behaviors);	// (rules 4, E233 12-12, L7 FIELD_FIRESTATUS: R49A-5, the default ForbiddenConditions)
			behaviors += "  End\n";
		}
	}
	// (1.3.1) a squad's member: CC3HordeMemberUpdate (its squad; it dies when its squad is gone)
	if (hordeMember)
		behaviors += "  Behavior = CC3HordeMemberUpdate ModuleTag_CC3HordeMember\n  End\n";
	s += behaviors;
	ra3CreateFXBlock(s, t);	// OpenCNC (E243 12-13, V1 CREATE_FX) its onCreate effects (no module)

	// --- geometry ---
	const TokenObject geo = t.object("Geometry");
	if (geo.valid())
	{
		const std::vector<TokenObject> shapes = geo.list("Shape");
		if (!shapes.empty())
		{
			const TokenObject &sh = shapes[0];
			const char *type = enumName(GeometryTypeNames, sh.getInt("Type"));
			s += std::string("  Geometry = ") + (type && !strcmp(type, "BOX") ? "BOX" : type && !strcmp(type, "CYLINDER") ? "CYLINDER" : "SPHERE") + "\n";
			s += "  GeometryMajorRadius = " + num(sh.getFloat("MajorRadius", 10)) + "\n";
			s += "  GeometryMinorRadius = " + num(sh.getFloat("MinorRadius", 10)) + "\n";
			s += "  GeometryHeight = " + num(sh.getFloat("Height", 10)) + "\n";
			s += std::string("  GeometryIsSmall = ") + (geo.getBool("IsSmall") ? "Yes" : "No") + "\n";
			// (R11.5 (5)) all its shapes (IDA round 5, 4.4: the bounding circle over them all, collisions with any of them),
			// when it has more than one or one off its position; Red Alert 3 and Uprising. GGC_RA3_SHAPES_OLD=1: the first one
			const bool shapesOld = GGC_LOGIC_ENV("GGC_RA3_SHAPES_OLD") && GGC_LOGIC_ENV("GGC_RA3_SHAPES_OLD")[0] == '1';
			// (a shape's Offset: a Vector3, its X, Y, Z one after the other)
			auto offsetOf = [](const TokenObject &shape, int axis) -> float
			{
				const uint32_t off = shape.offset("Offset");
				return off ? shape.floatAt(off + 4 * axis) : 0.0f;
			};
			bool offset = false;
			for (const TokenObject &other : shapes)
				offset |= offsetOf(other, 0) != 0 || offsetOf(other, 1) != 0 || offsetOf(other, 2) != 0;
			if (!shapesOld && (currentGame() == Game::RedAlert3 || currentGame() == Game::Uprising) && (shapes.size() > 1 || offset))
				for (const TokenObject &other : shapes)
				{
					if (other.has("BActive") && !other.getBool("BActive"))
						continue;
					const char *ot = enumName(GeometryTypeNames, other.getInt("Type"));
					std::string shapeName;
					if (currentGame() == Game::Uprising)
					{
						const std::string sn = other.getString("Name");
						bool okName = !sn.empty();
						for (char ch : sn)
							if ((unsigned char)ch <= 32 || (unsigned char)ch > 126)
								okName = false;
						if (okName)
							shapeName = " " + sn;
					}
					s += std::string("  RA3GeometryShape = ") + (ot && !strcmp(ot, "BOX") ? "BOX" : ot && !strcmp(ot, "CYLINDER") ? "CYLINDER" : "SPHERE") +
					     " " + num(other.getFloat("Height", 10)) + " " + num(other.getFloat("MajorRadius", 10)) + " " +
					     num(other.getFloat("MinorRadius", 10)) + " " + num(offsetOf(other, 0)) + " " + num(offsetOf(other, 1)) + " " +
					     num(offsetOf(other, 2)) + shapeName + "\n";
				}
			// (rules 4, round 25 D section 8 (b) step 1) the stand-in contact points: one per shape whose
			// ContactPointGeneration is not NONE, its centre in the object's frame (Offset; z + half its height, a sphere's
			// its Offset). The original's points are the asset compiler's, made from ContactPointGeneration (no making in
			// game.dat, E1): to be read from the compiled assets (step 2). Red Alert 3 and Uprising
			if (currentGame() == Game::RedAlert3 || currentGame() == Game::Uprising)
				for (const TokenObject &other : shapes)
				{
					if (other.has("BActive") && !other.getBool("BActive"))
						continue;
					if (other.getInt("ContactPointGeneration", 0) == 0)
						continue;
					const char *ot = enumName(GeometryTypeNames, other.getInt("Type"));
					const bool sphere = !(ot && (!strcmp(ot, "BOX") || !strcmp(ot, "CYLINDER")));
					s += "  RA3ContactPoint = " + num(offsetOf(other, 0)) + " " + num(offsetOf(other, 1)) + " " +
					     num(offsetOf(other, 2) + (sphere ? 0.0f : other.getFloat("Height", 10) / 2)) + "\n";
				}
			// (diagnosis, reads only) GGC_RA3_CONTACT_DUMP=<object>: its shapes' ContactPointGeneration and the asset's own
			// ContactPoint list (whether the game's compiled assets carry points: step 2)
			if (const char *dump = getenv("GGC_RA3_CONTACT_DUMP"))
				if (id == dump)
				{
					fprintf(stderr, "[contactdump] %s: %zu shapes:", id.c_str(), shapes.size());
					for (const TokenObject &other : shapes)
						fprintf(stderr, " [type %d gen %d has %d h %.1f off %.1f %.1f %.1f]", (int)other.getInt("Type"),
							(int)other.getInt("ContactPointGeneration", -1), (int)other.has("ContactPointGeneration"),
							other.getFloat("Height", 10), offsetOf(other, 0), offsetOf(other, 1), offsetOf(other, 2));
					const std::vector<TokenObject> cps = geo.list("ContactPoint");
					fprintf(stderr, "; %zu contact points:", cps.size());
					for (const TokenObject &cp : cps)
					{
						const uint32_t off = cp.offset("Pos");
						fprintf(stderr, " (%.1f %.1f %.1f)", off ? cp.floatAt(off) : 0.0f, off ? cp.floatAt(off + 4) : 0.0f,
							off ? cp.floatAt(off + 8) : 0.0f);
					}
					fprintf(stderr, "\n");
				}
			// (R10.2) the health bar over the highest of the shapes (the engine's geometry is the first one only). (R11.5 (5)
			// its offset's Z: read as a Vector3 now, before always 0)
			if (currentGame() == Game::RedAlert3 || currentGame() == Game::Uprising)
			{
				float top = 0.0f;
				for (const TokenObject &other : shapes)
				{
					if (other.has("BActive") && !other.getBool("BActive"))
						continue;
					if (!other.getBool("UsedForHealthBox", true))
						continue;
					top = std::max(top, other.getFloat("Height", 0) + offsetOf(other, 2));
				}
				const float hbOffset = t.getFloat("HealthBoxHeightOffset", 10.0f);
				s += "  RA3HealthBoxHeight = " + num(std::max(0.0f, top + hbOffset)) + "\n";
			}
			else
			{
				float top = 0;
				for (const TokenObject &other : shapes)
					top = std::max(top, other.getFloat("Height", 0) + offsetOf(other, 2));
				if (top > sh.getFloat("Height", 10) + 1)
					s += "  RA3HealthBoxHeight = " + num(top) + "\n";
			}
		}
	}
	// (rules 4, IDA round 30 C 30.4.2, E1 + E2, correcting round 29 C's "no shapes") a template without a Geometry: none
	// written, so the engine's default, a sphere of radius 1 (ThingTemplate); the original's at run time is the same, one
	// SPHERE of height 1 and radius 1, active (7EC920 / 98C240), with no contact points (a bridge's shell, BaseBridge)
	// (R5.12) their sounds
	s += soundClientBehaviors(t);
	// (R6.8 (2)) what the announcer says about it
	s += evaClientUpdates(t);
	// (R6.9 (3)) and its own announcements (EvaEventArray: EvaEntry {EvaEvent, EvaType})
	{
		// ThingTemplateEvaEventType
		static const char *const TYPES[] = {"dieOwner", "dieAlly", "dieEnemy", "soldOwner", "damagedOwner",
			"damagedFromShroudedSourceOwner", "damagedByFireOwner", "secondDamageFarFromFirstOwner",
			"secondDamageFarFromFirstScanRange", "secondDamageFarFromFirstTimeoutMS", "damagedAlly", "ambushed", "repairingOwner",
			"enemyObjectSighted", "enemyObjectSightedAfterRespawn", "onFirstSightingEnemy", "onFirstSightingNonEnemy", "detectedEnemy",
			"detectedAlly", "detectedOwner", "availableForProduction", "productionStarted", "productionComplete", "placementFailed",
			"cannotBuildDueToFullBuildQueue", "buildOnHold", "buildCancelled", "promotedOwner", "manuallyPoweredOff",
			"manuallyPoweredOn"};
		const TokenObject arr = t.object("EvaEventArray");
		if (arr.valid())
			for (const TokenObject &e : arr.list("EvaEntry"))
			{
				const int type = e.getInt("EvaType", -1);
				const Asset *ev = ref(e, "EvaEvent", "EvaEvent");
				if (ev && type >= 0 && type < (int)(sizeof(TYPES) / sizeof(TYPES[0])))
					s += std::string("  RA3Eva = ") + TYPES[type] + " " + ev->instanceName() + "\n";
			}
		// (1.1.5) Command & Conquer 3's and Kane's Wrath's: EvaEvents (GameObjectEvaEvents: EvaEvent<Type>, the same types
		// but damagedAlly; the announcements by name)
		const TokenObject named = t.object("EvaEvents");
		if (named.isStructure())
		{
			static const struct { const char *field, *type; } FIELDS[] = {
				{"EvaEventDieOwner", "dieOwner"}, {"EvaEventDieAlly", "dieAlly"}, {"EvaEventDieEnemy", "dieEnemy"},
				{"EvaEventSoldOwner", "soldOwner"}, {"EvaEventDamagedOwner", "damagedOwner"},
				{"EvaEventDamagedFromShroudedSourceOwner", "damagedFromShroudedSourceOwner"},
				{"EvaEventDamagedByFireOwner", "damagedByFireOwner"},
				{"EvaEventSecondDamageFarFromFirstOwner", "secondDamageFarFromFirstOwner"}, {"EvaEventAmbushed", "ambushed"},
				{"EvaEventRepairingOwner", "repairingOwner"}, {"EvaEnemyObjectSightedEvent", "enemyObjectSighted"},
				{"EvaEnemyObjectSightedAfterRespawnEvent", "enemyObjectSightedAfterRespawn"},
				{"EvaOnFirstSightingEventEnemy", "onFirstSightingEnemy"}, {"EvaOnFirstSightingEventNonEnemy", "onFirstSightingNonEnemy"},
				{"EvaEventDetectedEnemy", "detectedEnemy"}, {"EvaEventDetectedAlly", "detectedAlly"},
				{"EvaEventDetectedOwner", "detectedOwner"}, {"EvaEventAvailableForProduction", "availableForProduction"},
				{"EvaEventProductionStarted", "productionStarted"}, {"EvaEventProductionComplete", "productionComplete"},
				{"EvaEventPlacementFailed", "placementFailed"},
				{"EvaEventCannotBuildDueToFullBuildQueue", "cannotBuildDueToFullBuildQueue"}, {"EvaEventBuildOnHold", "buildOnHold"},
				{"EvaEventBuildCancelled", "buildCancelled"}, {"EvaEventPromotedOwner", "promotedOwner"},
				{"EvaEventManuallyPoweredOff", "manuallyPoweredOff"}, {"EvaEventManuallyPoweredOn", "manuallyPoweredOn"}};
			for (const auto &f : FIELDS)
			{
				const std::string ev = named.getString(f.field);
				if (!ev.empty())
					s += std::string("  RA3Eva = ") + f.type + " " + ev + "\n";
			}
		}
		// (R6.9 (4)) its voices that are announcements: taken (voiceDefectingTowards, to the new owner: "hospital
		// captured"), lost (voiceDefectingAway, to the old one: "building stolen")
		const TokenObject voices = t.object("AudioArrayVoice");
		if (voices.valid())
			for (const TokenObject &e : voices.list("AudioEntry"))
			{
				const int type = e.getInt("AudioType", -1);
				const Asset *ev = type == 29 || type == 30 ? ref(e, "EvaEvent", "EvaEvent") : nullptr;
				if (ev)
					s += std::string("  RA3Eva = ") + (type == 29 ? "defectingAway " : "defectingTowards ") + ev->instanceName() + "\n";
			}
	}
	for (const char *list : {"ClientBehaviors"})
		for (const TokenObject &m : t.list(list))
			if (!m.isType("ModelConditionAudioLoopClientBehavior") &&
			    !m.isType("ModelConditionSoundSelectorClientBehavior") &&
			    !m.isType("AnimationSoundClientBehavior") &&
			    !m.isType("UpgradeSoundSelectorClientBehavior") &&
			    !m.isType("RandomSoundSelectorClientBehavior") &&
			    !m.isType("ModelConditionEvaEventSelectorClientBehavior"))
				res.skipped.push_back(std::string(list) + "/" + moduleName(m.type()));
	s += "End\n\n";
	// which RA3 weapon each engine slot is, for the bones of the draw modules (launch, FireFX)
	fillWeaponSlots(s, slotMap.empty() ? std::string() : "    WeaponSlots =" + slotMap + "\n");
	return s;
}

static void splitSpaceTokens(const std::string &str, std::vector<std::string> &out)
{
	size_t p = 0;
	while (p < str.size())
	{
		while (p < str.size() && (str[p] == ' ' || str[p] == '\t' || str[p] == '\r' || str[p] == '\n'))
			++p;
		size_t e = p;
		while (e < str.size() && str[e] != ' ' && str[e] != '\t' && str[e] != '\r' && str[e] != '\n')
			++e;
		if (e > p)
			out.push_back(str.substr(p, e - p));
		p = e;
	}
}

#if defined(_MSC_VER)
__declspec(noinline)
#endif
void Importer::collectModelDraws(const TokenObject &t, std::vector<BinaryDrawModuleSpec> &out)
{
	const std::vector<TokenObject> draws = t.list("Draws");
	for (size_t i = 0; i < draws.size(); ++i)
	{
		const TokenObject &d = draws[i];
		const char *beams = (d.isType("W3DLaserDraw") || d.isType("LaserDraw") || d.isType("W3DStreamDraw") || d.isType("StreamDraw")) ? "RA3LaserDraw"
		                  : (d.isType("W3DTracerDraw") || d.isType("TracerDraw") || d.isType("TracerModelDraw")) ? "RA3TracerDraw" : nullptr;
		if (beams)
		{
			BinaryDrawModuleSpec ds;
			ds.className = beams;
			ds.moduleTag = "ModuleTag_RA3Draw" + std::to_string(i);
			ds.gameObjectTag = Sage::drawGameObjectTag(hex(t.asset()->instanceId));
			ds.drawModuleIndex = (int)i;
			ds.takesWeaponSlots = true;
			out.push_back(std::move(ds));
			continue;
		}
		if (d.isType("W3DPropDraw") || d.isType("PropDraw"))
		{
			if (const Asset *c = ref(d, "Model", "W3DContainer"))
			{
				BinaryDrawModuleSpec ds;
				ds.className = "RA3ModelDraw";
				ds.moduleTag = "ModuleTag_RA3Draw" + std::to_string(i);
				ds.gameObjectTag = Sage::drawGameObjectTag(hex(t.asset()->instanceId));
				ds.drawModuleIndex = (int)i;
				ds.model = hex(c->instanceId);
				ds.takesWeaponSlots = false;
				out.push_back(std::move(ds));
			}
			else
				res.skipped.push_back("Draws/PropDraw (no model)");
			continue;
		}
		const std::vector<TokenObject> states = d.list("ModelConditionState");
		if (states.empty())
		{
			res.skipped.push_back("Draws/" + moduleName(d.type()));
			continue;
		}
		BinaryDrawModuleSpec ds;
		ds.className = "RA3ModelDraw";
		ds.moduleTag = "ModuleTag_RA3Draw" + std::to_string(i);
		ds.gameObjectTag = Sage::drawGameObjectTag(hex(t.asset()->instanceId));
		ds.drawModuleIndex = (int)i;
		ds.takesWeaponSlots = true;
		for (const TokenObject &st : states)
		{
			if (!allZero(st.getFlags("ConditionsYes", ModelConditionWords)) || !st.getString("ConditionsYes").empty())
				continue;
			const TokenObject m = st.object("Model");
			if (m.valid())
				if (const Asset *c = ref(m, "Name", "W3DContainer"))
					ds.model = hex(c->instanceId);
			const TokenObject tu = st.object("Turret");
			if (tu.valid())
			{
				ds.turretBone = nameOrHash(tu, "TurretNameKey");
				ds.turretPitchBone = nameOrHash(tu, "TurretPitch");
			}
			break;
		}
		out.push_back(std::move(ds));
	}
}

#if defined(_MSC_VER)
__declspec(noinline)
#endif
void Importer::collectSounds(const TokenObject &t, BinaryObjectItem &bin)
{
	std::string fieldsText;
	audioArrays(t, &fieldsText, bin.perUnitSounds);
	size_t p = 0;
	while (p < fieldsText.size())
	{
		size_t eol = fieldsText.find('\n', p);
		if (eol == std::string::npos)
			eol = fieldsText.size();
		const std::string line = fieldsText.substr(p, eol - p);
		p = eol + 1;
		std::vector<std::string> toks;
		splitSpaceTokens(line, toks);
		if (toks.size() == 3 && toks[1] == "=")
			bin.audioFields.push_back(std::make_pair(toks[0], toks[2]));
	}
}

#if defined(_MSC_VER)
__declspec(noinline)
#endif
bool Importer::collectDieMux(const TokenObject &mux, BinaryDieMuxSpec &out)
{
	const std::string deaths = dieMuxDeaths(mux);
	if (deaths.empty())
		return false;
	out.deathTypesSpec = deaths;
	if (mux.valid())
	{
		splitSpaceTokens(flagNames(mux.getFlags("ExemptStatus", ObjectStatusWords), ObjectStatusNames), out.ra3ExemptStatus);
		splitSpaceTokens(flagNames(mux.getFlags("RequiredStatus", ObjectStatusWords), ObjectStatusNames), out.ra3RequiredStatus);
	}
	return true;
}

#if defined(_MSC_VER)
__declspec(noinline)
#endif
std::string Importer::projectileBinary(const Asset &go)
{
	const std::string name = objectName(go.instanceName());
	if (done.count("P:" + name))
		return name;
	done.insert("P:" + name);
	const SkippedOwner owner(res, name);
	const TokenObject t = TokenObject::root(go);

	std::unique_ptr<BinaryObjectItem> item(new BinaryObjectItem());
	item->name = name;
	collectModelDraws(t, item->draws);

	std::string kinds = kindOf(t);
	if (kinds.find("PROJECTILE") == std::string::npos)
		kinds += std::string(kinds.empty() ? "" : " ") + "PROJECTILE";
	splitSpaceTokens(kinds, item->kindOfNames);

	if (currentGame() == Game::RedAlert3 || currentGame() == Game::Uprising)
	{
		const std::vector<uint32_t> kind = t.getFlags("KindOf", KindOfWords);
		for (const EnumName *e = KindOfNames; e->name; ++e)
			if (flagSet(kind, e->value))
				item->ra3KindOfNames.push_back(e->name);
		if (!item->ra3KindOfNames.empty())
			item->hasRA3KindOf = true;
	}

	item->editorSorting = "SYSTEM";
	item->hasVisionRange = true;
	item->visionRange = 0.0f;

	for (const TokenObject &as : t.list("ArmorSet"))
	{
		if (!allZero(as.getFlags("Conditions", 1)))
			continue;
		if (const Asset *a = ref(as, "Armor", "ArmorTemplate"))
		{
			BinaryArmorSetSpec asSpec;
			asSpec.armorName = armor(*a);
			item->armorSets.push_back(std::move(asSpec));
		}
		break;
	}

	{
		BinaryModuleSpec bodyMod;
		bodyMod.kind = BinaryModuleSpec::MOD_BODY;
		bodyMod.moduleType = 0;
		bodyMod.className = "ActiveBody";
		bodyMod.moduleTag = "ModuleTag_RA3Body";
		bodyMod.body.className = "ActiveBody";
		bodyMod.body.moduleTag = "ModuleTag_RA3Body";
		bodyMod.body.maxHealth = 100.0f;
		bodyMod.body.initialHealth = 100.0f;
		for (const TokenObject &b : modules(t, "Body"))
		{
			if (b.isType("PropBody"))
				bodyMod.body.ra3ProjPropBody = true;
			else if (b.isType("ActiveBody"))
			{
				const float maxHealth = b.getFloat("MaxHealth", 100.0f);
				float initial = b.getFloat("InitialHealth", -1.0f);
				if (initial <= 0.0f)
					initial = maxHealth;
				bodyMod.body.ra3ProjMaxHealth = maxHealth;
				bodyMod.body.ra3ProjInitialHealth = initial;
			}
			break;
		}
		item->modules.push_back(std::move(bodyMod));
	}

	{
		BinaryModuleSpec dieMod;
		dieMod.kind = BinaryModuleSpec::MOD_EMPTY;
		dieMod.moduleType = 0;
		dieMod.className = "DestroyDie";
		dieMod.moduleTag = "ModuleTag_RA3Die";
		item->modules.push_back(std::move(dieMod));
	}

	auto clampMsU32 = [](float sec) -> uint32_t
	{
		const int ms = (int)roundf(sec * 1000.0f);
		return ms > 0 ? (uint32_t)ms : 0u;
	};

	bool hasFlight = false;
	BinaryDumbProjectileSpec flightSpec;
	int collides = 0, fxDies = 0, deathWeapons = 0;
	bool runsIntoThings = false;
	for (const TokenObject &m : t.list("Behaviors"))
		runsIntoThings |= m.isType("FireWeaponCollide");

	for (const TokenObject &m : t.list("Behaviors"))
	{
		if (m.isType("BezierProjectileBehavior") && !hasFlight)
		{
			hasFlight = true;
			const std::vector<uint32_t> flags = m.getFlags("Flags", BezierProjectileFlagWords);
			auto flag = [&](const char *f) { return flagSet(flags, enumValue(BezierProjectileFlagNames, f)); };
			if (!m.has("FirstHeightMin") && !m.has("FirstHeightMax"))
			{
				flightSpec.firstHeight = m.getFloat("FirstHeight");
			}
			else
			{
				const float lo = m.getFloat("FirstHeightMin"), hi = m.getFloat("FirstHeightMax");
				flightSpec.firstHeight = std::min(lo, hi);
				if (hi != lo)
				{
					flightSpec.hasFirstHeightMax = true;
					flightSpec.firstHeightMax = std::max(lo, hi);
				}
			}
			if (!m.has("SecondHeightMin") && !m.has("SecondHeightMax"))
			{
				flightSpec.secondHeight = m.getFloat("SecondHeight");
			}
			else
			{
				const float lo = m.getFloat("SecondHeightMin"), hi = m.getFloat("SecondHeightMax");
				flightSpec.secondHeight = std::min(lo, hi);
				if (hi != lo)
				{
					flightSpec.hasSecondHeightMax = true;
					flightSpec.secondHeightMax = std::max(lo, hi);
				}
			}
			flightSpec.firstPercentIndentPct = m.getFloat("FirstPercentIndent") * 100.0f;
			flightSpec.secondPercentIndentPct = m.getFloat("SecondPercentIndent") * 100.0f;
			flightSpec.hasRA3PercentIndentRaw = true;
			flightSpec.ra3FirstPercentIndentRaw = m.getFloat("FirstPercentIndent");
			flightSpec.ra3SecondPercentIndentRaw = m.getFloat("SecondPercentIndent");
			flightSpec.flightPathAdjustDistPerSec = flag("DONT_TRACK_TARGET") ? 0.0f : m.getFloat("FlightPathAdjustDistPerSecond") * RA3_VELOCITY_SCALE;
			flightSpec.hasRA3FlightPathAdjustRaw = true;
			flightSpec.ra3FlightPathAdjustRaw = flag("DONT_TRACK_TARGET") ? 0.0f : m.getFloat("FlightPathAdjustDistPerSecond");
			const bool bezierOld = GGC_LOGIC_ENV("GGC_RA3_BEZIER_OLD") && GGC_LOGIC_ENV("GGC_RA3_BEZIER_OLD")[0] == '1';
			if (!bezierOld)
			{
				flightSpec.ra3MaxPathPoints = 42;
				if (m.getFloat("Acceleration") > 0)
					flightSpec.ra3AccelerationPerSecSq = m.getFloat("Acceleration") * 15.0f * 15.0f;
				if (m.getFloat("CurveFlattenMinDist") > 0)
					flightSpec.ra3CurveFlattenMinDist = m.getFloat("CurveFlattenMinDist");
			}
			if (m.getFloat("SidewaysDrift") != 0)
			{
				flightSpec.sidewaysDrift = m.getFloat("SidewaysDrift");
				if (flag("PING_PONG_SIDEWAYS_DRIFT"))
					flightSpec.pingPongSidewaysDrift = true;
			}
			flightSpec.orientToFlightPath = flag("ORIENT_TO_FLIGHT_PATH");
			flightSpec.tumbleRandomly = flag("TUMBLE_RANDOMLY");
			flightSpec.detonateCallsKill = flag("DETONATE_CALLS_KILL");
			flightSpec.ra3DetonateOnApex = flag("DETONATE_ON_APEX");
			flightSpec.ra3IgnoreContactPoints = flag("IGNORE_CONTACT_POINTS");
			const float maxDistance = m.getFloat("MaxDistanceToTravel", 1000000.0f);
			if (maxDistance > 0.0f && maxDistance < 1000000.0f)
			{
				flightSpec.ra3MaxDistance = maxDistance;
				if (const Asset *fx = ref(m, "MaxDistanceReachedFX", "FXList"))
					flightSpec.ra3MaxDistanceFX = fxList(*fx);
			}
			if (m.getInt("Type") == 1)
				flightSpec.ra3Torpedo = true;
			if (isUprisingData() && !(GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD") && GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD")[0] == '1'))
				if (const Asset *fx = ref(m, "GroundHitFX", "FXList"))
					flightSpec.ra3GroundHitFX = fxList(*fx);
		}
		else if (m.isType("ProjectileUpdate") && !hasFlight)
		{
			hasFlight = true;
			flightSpec.firstHeight = 0.0f;
			flightSpec.secondHeight = 0.0f;
			flightSpec.firstPercentIndentPct = 30.0f;
			flightSpec.secondPercentIndentPct = 70.0f;
			flightSpec.flightPathAdjustDistPerSec = 1000.0f;
			flightSpec.orientToFlightPath = true;
			const bool projKillOld = GGC_LOGIC_ENV("GGC_RA3_PROJ_KILL_OLD") && GGC_LOGIC_ENV("GGC_RA3_PROJ_KILL_OLD")[0] == '1';
			if (!projKillOld)
				flightSpec.detonateCallsKill = true;
			if (projectileSpeed(go) <= 0)
				res.notes.push_back(name + ": ProjectileUpdate without a speed, flies at the weapon's");
			const TokenObject move = m.object("Movement");
			if (move.isType("ProjectileMoveInStraightLine") && move.getFloat("Acceleration") <= 0)
				flightSpec.ra3StraightLine = true;
			if (move.isType("ProjectileMoveToGround") && m.getInt("StateMachine", -1) == 0)
			{
				flightSpec.ra3BombFall = true;
				flightSpec.ra3BombInitialSpeed = move.getFloat("InitialSpeed");
				flightSpec.ra3BombAccel = move.getFloat("Acceleration");
				flightSpec.ra3BombTerminal = move.getFloat("TerminalVelocity");
				flightSpec.ra3BombForwardDamping = move.getFloat("ForwardVelocityDamping", 1.0f);
				flightSpec.ra3BombRotSpeed = move.getFloat("RotationSpeedPerSecond");
				flightSpec.ra3BombTerminalRot = move.getFloat("TerminalRotation");
				flightSpec.ra3MinDetonationHeight = m.getFloat("MinDetonationHeight");
				flightSpec.ra3MinTargetDistance = m.getFloat("MinTargetDistance");
				if (flagSet(m.getFlags("Flags", 1), 0))
					flightSpec.ra3LaunchAtTargetPos = true;
			}
			flightSpec.ra3UpdateSM = m.getInt("StateMachine", -1);
			if (flightSpec.ra3UpdateSM == 1 && move.isType("ProjectileMoveInStraightLine"))
			{
				flightSpec.ra3LineMuzzle = move.getFloat("MuzzleVelocity");
				flightSpec.ra3LineAccel = move.getFloat("Acceleration");
				flightSpec.ra3LineTerminal = move.getFloat("TerminalVelocity");
				flightSpec.ra3LineMinTarget = m.getFloat("MinTargetDistance");
				if (flagSet(m.getFlags("Flags", 1), 0))
					flightSpec.ra3LineAtTarget = true;
			}
		}
		else if (m.isType("LifetimeUpdate") && runsIntoThings)
		{
			BinaryModuleSpec lm;
			lm.kind = BinaryModuleSpec::MOD_LIFETIME;
			lm.moduleType = 0;
			lm.className = "LifetimeUpdate";
			lm.moduleTag = "ModuleTag_RA3Lifetime";
			const float minS = m.getFloat("MinLifetime");
			const float maxS = m.getFloat("MaxLifetime", minS);
			lm.lifetime.minLifetimeMs = clampMsU32(minS);
			lm.lifetime.maxLifetimeMs = clampMsU32(maxS);
			if (currentGame() == Game::RedAlert3 || currentGame() == Game::Uprising)
			{
				lm.lifetime.hasR4 = true;
				lm.lifetime.minLifetimeR4Ms = ra3TruncatedMsU32(minS, 0);
				lm.lifetime.maxLifetimeR4Ms = ra3TruncatedMsU32(maxS, 0);
				if (m.getInt("DeathType", -1) <= 0)
					lm.lifetime.ra3DeathNone = true;
			}
			item->modules.push_back(std::move(lm));
		}
		else if (m.isType("FireWeaponCollide"))
		{
			const Asset *cw = ref(m, "CollideWeapon", "WeaponTemplate");
			if (!cw)
				continue;
			const std::vector<uint32_t> flags = m.getFlags("Flags", FireWeaponFlagsWords);
			auto flag = [&](const char *f) { return flagSet(flags, enumValue(FireWeaponFlagsNames, f)); };
			const char *where = enumName(WhereToFireNames, m.getInt("WhereToFire", 0));
			BinaryModuleSpec cm;
			cm.kind = BinaryModuleSpec::MOD_FIRE_WEAPON_COLLIDE;
			cm.moduleType = 0;
			cm.className = "RA3FireWeaponCollide";
			cm.moduleTag = "ModuleTag_RA3FireWeaponCollide" + std::to_string(++collides);
			cm.fireWeaponCollide.weaponName = weapon(*cw);
			cm.fireWeaponCollide.where = (where && !strcmp(where, "TARGET_POSITION")) ? 1 :
			                             (where && !strcmp(where, "OWNER_POSITION")) ? 2 : 0;
			cm.fireWeaponCollide.fireOnce = m.getBool("FireOnce");
			cm.fireWeaponCollide.destroySelf = flag("DESTROY_SELF_ON_COLLIDE");
			cm.fireWeaponCollide.notProducer = flag("DO_NOT_COLLIDE_WITH_PRODUCER");
			splitSpaceTokens(flagNames(m.getFlags("RequiredStatus", ObjectStatusWords), ObjectStatusNames), cm.fireWeaponCollide.requiredStatus);
			splitSpaceTokens(flagNames(m.getFlags("ForbiddenStatus", ObjectStatusWords), ObjectStatusNames), cm.fireWeaponCollide.forbiddenStatus);
			item->modules.push_back(std::move(cm));
		}
		else if (m.isType("FireWeaponWhenDeadBehavior"))
		{
			const Asset *dw = ref(m, "DeathWeapon", "WeaponTemplate");
			BinaryDieMuxSpec dmux;
			const bool muxOk = collectDieMux(m.object("DieMuxData"), dmux);
			if (dw && muxOk && m.getBool("InitiallyActive"))
			{
				BinaryModuleSpec dm;
				dm.kind = BinaryModuleSpec::MOD_FIRE_WEAPON_WHEN_DEAD;
				dm.moduleType = 0;
				dm.className = "FireWeaponWhenDeadBehavior";
				dm.moduleTag = "ModuleTag_RA3DeathWeapon" + std::to_string(++deathWeapons);
				dm.fireWeaponWhenDead.deathWeaponName = weapon(*dw);
				dm.fireWeaponWhenDead.startsActive = true;
				dm.fireWeaponWhenDead.dieMux = std::move(dmux);
				dm.fireWeaponWhenDead.ra3AtDestination = m.getBool("ContinueToBezierDestination");
				dm.fireWeaponWhenDead.ra3KillerIsSource = m.getBool("UseMyKillerAsWeaponSource");
				splitSpaceTokens(flagNames(m.getFlags("FocusFireKindOfFlag", KindOfWords), KindOfNames), dm.fireWeaponWhenDead.ra3FocusFireKindOf);
				item->modules.push_back(std::move(dm));
			}
			else
				res.skipped.push_back(name + ": Behaviors/FireWeaponWhenDead");
		}
		else if (m.isType("FXListBehavior"))
		{
			for (const TokenObject &ev : m.list("Event"))
			{
				const Asset *fx = ref(ev, "FX", "FXList");
				if (!fx || ev.getInt("Index") != 0)
					continue;
				BinaryModuleSpec fm;
				fm.kind = BinaryModuleSpec::MOD_FXLIST_DIE;
				fm.moduleType = 0;
				fm.className = "FXListDie";
				fm.moduleTag = "ModuleTag_RA3FXDie" + std::to_string(++fxDies);
				fm.fxListDie.deathFXName = fxList(*fx);
				fm.fxListDie.orientToObject = true;
				fm.fxListDie.hasDieMux = false;
				item->modules.push_back(std::move(fm));
			}
		}
		else if (!m.isType("DestroyDie"))
			res.skipped.push_back(name + ": Behaviors/" + moduleName(m.type()));
	}

	if (!hasFlight)
	{
		res.notes.push_back(name + ": no BezierProjectile or ProjectileUpdate, flown in a straight line");
		flightSpec.firstHeight = 0.0f;
		flightSpec.secondHeight = 0.0f;
		flightSpec.firstPercentIndentPct = 30.0f;
		flightSpec.secondPercentIndentPct = 70.0f;
		flightSpec.flightPathAdjustDistPerSec = 1000.0f;
		flightSpec.orientToFlightPath = true;
	}

	{
		BinaryModuleSpec pm;
		pm.kind = BinaryModuleSpec::MOD_DUMB_PROJECTILE;
		pm.moduleType = 0;
		pm.className = "DumbProjectileBehavior";
		pm.moduleTag = "ModuleTag_RA3Projectile";
		pm.dumbProjectile = std::move(flightSpec);
		item->modules.push_back(std::move(pm));
	}
	{
		BinaryModuleSpec phys;
		phys.kind = BinaryModuleSpec::MOD_PHYSICS;
		phys.moduleType = 0;
		phys.className = "PhysicsBehavior";
		phys.moduleTag = "ModuleTag_RA3Physics";
		phys.physics.mass = 0.01f;
		item->modules.push_back(std::move(phys));
	}

	float runnerRadius = 0.0f;
	if (runsIntoThings)
	{
		const TokenObject geo = t.object("Geometry");
		const std::vector<TokenObject> shapes = geo.valid() ? geo.list("Shape") : std::vector<TokenObject>();
		if (!shapes.empty())
			runnerRadius = std::max(shapes[0].getFloat("MajorRadius", 1.0f), shapes[0].getFloat("MinorRadius", 1.0f));
	}
	item->hasGeometry = true;
	item->isProjectileRawSphere = true;
	item->geometryType = "SPHERE";
	item->geometryIsSmall = !(runnerRadius > 1.0f);
	item->geometryMajorRadius = runnerRadius > 1.0f ? runnerRadius : 1.0f;
	item->geometryMinorRadius = 1.0f;
	item->geometryHeight = 1.0f;

	res.binaryProjectiles.push_back(std::move(*item));
	return name;
}

#if defined(_MSC_VER)
__declspec(noinline)
#endif
void Importer::collectObjectHeaderAndCrush(const Asset &go, const TokenObject &t, bool vehicle, bool infantry, bool structure,
	const std::string &kinds, int &crusherLevel, int &crushableLevel, bool &wroteCrushDelay, bool &wroteCrushDir,
	ExperienceLevelData *levels, BinaryObjectItem &bin)
{
	splitSpaceTokens(kinds, bin.kindOfNames);
	if (currentGame() == Game::RedAlert3 || currentGame() == Game::Uprising)
	{
		const std::vector<uint32_t> kind = t.getFlags("KindOf", KindOfWords);
		for (const EnumName *e = KindOfNames; e->name; ++e)
			if (flagSet(kind, e->value))
				bin.ra3KindOfNames.push_back(e->name);
		if (!bin.ra3KindOfNames.empty())
			bin.hasRA3KindOf = true;
	}
	const bool tree = !structure && hasKindOf(t, "CAN_TOPPLE");
	bin.editorSorting = structure ? "STRUCTURE" : infantry ? "INFANTRY" : vehicle ? "VEHICLE" : tree ? "SHRUBBERY" : "MISC_MAN_MADE";

	{
		const TokenObject ci = t.object("CrusherInfo");
		auto level = [&](const char *field, int fallback)
		{
			const uint32_t off = ci.valid() ? ci.offset(field) : 0;
			return off ? (int)(int8_t)ci.asset()->data[off] : fallback;
		};
		crusherLevel = std::max(0, level("CrusherLevel", 0));
		crushableLevel = std::max(0, level("CrushableLevel", 127));
		bin.hasCrushLevels = true;
		bin.crusherLevel = crusherLevel;
		bin.crushableLevel = crushableLevel;
		if (ci.valid())
		{
			if (ci.getBool("CrushAllies", false))
				bin.ra3CrushAllies = true;
			if (const Asset *cw = ref(ci, "CrushWeapon", "WeaponTemplate"))
				bin.ra3CrushWeapon = weapon(*cw);
			if (ci.getBool("CrushWhileStationary", false))
				bin.ra3CrushWhileStationary = true;
			if (ci.has("MinCrushVelocityPercent"))
			{
				bin.hasRA3MinCrushVelocity = true;
				bin.ra3MinCrushVelocity = ci.getFloat("MinCrushVelocityPercent", 0.01f);
			}
			const char *compatOld = GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD");
			const char *old = GGC_LOGIC_ENV("GGC_RAU_CRUSH_SCHEMA_OLD");
			if (isUprisingData() && !(compatOld && compatOld[0] == '1') && !(old && old[0] == '1'))
			{
				if (ci.has("DefaultCrushKillDelay"))
				{
					bin.hasRA3CrushKillDelay = true;
					bin.ra3CrushKillDelayMs = (int)roundf(ci.getFloat("DefaultCrushKillDelay", 0.5f) * 1000);
					wroteCrushDelay = true;
				}
				if (ci.has("UseDirectionCheck"))
				{
					bin.hasRA3CrushDirectionCheck = true;
					bin.ra3CrushDirectionCheck = ci.getBool("UseDirectionCheck", true);
					wroteCrushDir = true;
				}
				if (ci.getBool("CannotCrushTarget", false))
					bin.ra3CannotCrushTarget = true;
				if (ci.getBool("CrushAircraftWhileStationary", false))
					bin.ra3CrushAircraftWhileStationary = true;
				if (ci.getBool("ShouldSquishOnCollide", false))
					bin.ra3ShouldSquishOnCollide = true;
				if (ci.getBool("DecelerateForAllCollides", false))
					bin.ra3DecelerateForAllCollides = true;
				for (const TokenObject &ed : ci.list("ExtraCrushKillDelays"))
				{
					const TokenObject edf = ed.object("ObjectFilter");
					if (!edf.valid())
						continue;
					BinaryExtraCrushDelaySpec ds;
					ds.delayMs = (int)roundf(ed.getFloat("CrushKillDelay", 0.0f) * 1000);
					ds.deceleratePct = ed.getFloat("CrushDecelerationPercent", -1.0f);
					ds.filter = objectFilter(edf);
					if (!ds.filter.empty())
						bin.ra3ExtraCrushDelays.push_back(std::move(ds));
				}
			}
		}
		const char *crushSchemaOld = GGC_LOGIC_ENV("GGC_RAU_CRUSH_SCHEMA_OLD");
		const bool rauCrushSchema = !(crushSchemaOld && crushSchemaOld[0] == '1');
		for (const TokenObject &ex : ci.valid() ? ci.list("ExtraCrushLevels") : std::vector<TokenObject>())
		{
			auto exLevel = [&](const char *field, int fallback)
			{
				const uint32_t off = ex.offset(field);
				return off ? (int)(int8_t)ex.asset()->data[off] : fallback;
			};
			BinaryExtraCrushSpec ecs;
			ecs.crusher = std::max(0, exLevel("CrusherLevel", crusherLevel));
			ecs.crushable = std::max(0, exLevel("CrushableLevel", crushableLevel));
			if (ex.has("ModelConditionMatch"))
			{
				static const uint32_t FLAGS = hash("ModelConditionBitFlags");
				if (ex.fieldType("ModelConditionMatch") == FLAGS)
				{
					const std::vector<uint32_t> set = ex.getFlags("ModelConditionMatch", ModelConditionWords);
					for (const EnumName *e = ModelConditionNames; e->name; ++e)
						if (flagSet(set, e->value) && (!opt.knowsModelCondition || opt.knowsModelCondition(e->name)))
						{
							ecs.conditions.push_back(e->name);
							if (!rauCrushSchema)
								break;
						}
				}
				else if (const char *match = enumName(ModelConditionNames, (int)ex.getU32("ModelConditionMatch")))
				{
					if (!opt.knowsModelCondition || opt.knowsModelCondition(match))
						ecs.conditions.push_back(match);
				}
			}
			if (rauCrushSchema)
			{
				const TokenObject exf = ex.object("ObjectFilter");
				if (exf.valid())
					ecs.filter = objectFilter(exf);
			}
			if (!ecs.conditions.empty() || !ecs.filter.empty())
				bin.ra3ExtraCrush.push_back(std::move(ecs));
		}
	}

	bin.hasBuildTime = true;
	bin.buildTime = t.getFloat("BuildTime", 1.0f);

	if (currentGame() == Game::RedAlert3 || currentGame() == Game::Uprising)
	{
		auto u16 = [&](const char *field) -> uint32_t
		{
			const uint32_t off = t.offset(field);
			const Asset *a = t.asset();
			return off && a && a->data && off + 2 <= a->size ? (uint32_t)a->data[off] | ((uint32_t)a->data[off + 1] << 8) : 0;
		};
		bin.ra3MaxSimultaneousOfType = u16("MaxSimultaneousOfType");
		bin.ra3RefundValue = u16("RefundValue");
		if (t.getFloat("JustBuiltTime") > 0.0f)
			bin.ra3JustBuiltTime = t.getFloat("JustBuiltTime");
		const char *consumeOld = GGC_LOGIC_ENV("GGC_RA3_STORE_CONSUME_OLD");
		if (!(consumeOld != nullptr && consumeOld[0] == '1'))
			for (const TokenObject &m : t.list("Behaviors"))
				if ((m.isType("ReplaceDrawModuleBehavior") || m.isType("RenderStoredThingTemplate")) && m.getBool("ConsumeItem", true))
				{
					bin.ra3ConsumeStoreItem = true;
					break;
				}
		for (const TokenObject &m : t.list("Behaviors"))
			if (m.isType("StoreTemplateIDBehavior"))
			{
				bin.ra3StoreTemplateID = true;
				break;
			}
		for (uint32_t eqId : t.ids("EquivalentTo"))
			if (const Asset *g = opt.find ? opt.find("GameObject", eqId) : nullptr)
				bin.ra3EquivalentTo.push_back(objectName(g->instanceName()));
	}

	if (t.has("PlacementViewAngle"))
	{
		bin.hasPlacementViewAngle = true;
		bin.placementViewAngleDeg = t.getFloat("PlacementViewAngle") * 180.0f / kPi;
	}
	{
		const char *queue = enumName(ProductionQueueTypeNames, t.getInt("ProductionQueueType", -1));
		if (queue && strcmp(queue, "INVALID") != 0)
			bin.ra3QueueType = queue;
		auto image = [&](const char *field, std::string &dst)
		{
			const uint32_t h = t.has(field) ? t.getU32(field) : 0;
			const Asset *a = h && opt.find ? opt.find("PackedTextureImage", h) : nullptr;
			if (a)
				dst = a->instanceName();
		};
		image("ButtonImage", bin.ra3ButtonImage);
		image("SelectPortrait", bin.ra3Portrait);
		if (t.has("SubGroupPriority"))
		{
			bin.hasRA3SubGroupPriority = true;
			bin.ra3SubGroupPriority = t.getInt("SubGroupPriority", 500);
		}
		if (t.has("PathPriority"))
		{
			bin.hasRA3PathPriority = true;
			bin.ra3PathPriority = t.getInt("PathPriority", 25);
		}
		if ((currentGame() == Game::RedAlert3 || currentGame() == Game::Uprising) &&
		    !(GGC_LOGIC_ENV("GGC_RAU_AI_FSM_OLD") && GGC_LOGIC_ENV("GGC_RAU_AI_FSM_OLD")[0] == '1'))
		{
			const int uCat = t.getInt("UnitCategory", -1);
			if (uCat >= 0)
				bin.ra3UnitCategory = uCat;
			const int wCat = t.getInt("WeaponCategory", -1);
			if (wCat >= 0)
				bin.ra3WeaponCategory = wCat;
			if (t.has("Scale") && t.getFloat("Scale", 1.0f) != 1.0f)
			{
				bin.hasScale = true;
				bin.scale = t.getFloat("Scale", 1.0f);
			}
			if (t.getFloat("InstanceScaleFuzziness", 0.0f) != 0.0f)
			{
				bin.hasInstanceScaleFuzziness = true;
				bin.instanceScaleFuzziness = t.getFloat("InstanceScaleFuzziness");
			}
		}
		for (const char *k : { "MOVE_FOR_NOONE", "PATH_THROUGH_INFANTRY", "HORDE", "PATH_THROUGH_EACH_OTHER", "OPTIMIZED_PROP",
		                       "OPTIMIZED_SOUND", "COMMANDO", "CAN_PLACE_CHARGE", "SNIPER", "CRUSHABLE_OBSTACLE", "CRUSHABLE_BUILDING",
		                       "SIMPLE_OBJECT_PROP", "WALL_PIECE", "CLASSIFY_ENTIRE_FOOTPRINT", "SCALEABLE_WALL", "CAN_BUILD_ON_WATER",
		                       "CAN_BUILD_ON_DEEP_WATER", "DO_NOT_CLASSIFY", "WALL_HUB", "DEBRIS", "CAN_CAPTURE", "EXPANSION_UNIT",
		                       "ORE_NODE", "LIMITED_PRODUCTION_AIRCRAFT", "PATH_THROUGH_ENEMY_VEHICLES",
		                       "AIRCRAFT_TRANSPORT_ONLY_GARRISONABLE_WHILE_PARKED" })
			if (hasKindOf(t, k))
				bin.ra3KindOfExtraNames.push_back(k);

		const Asset *intro = t.has("UnitIntro") ? t.getRef("UnitIntro") : nullptr;
		if (intro && !intro->data && opt.find)
			intro = opt.find("UnitIntro", intro->instanceId);
		if (intro && intro->data)
		{
			const TokenObject u = TokenObject::root(*intro);
			const uint32_t video = u.getId("Video");
			const Asset *list = video && opt.find ? opt.find("VideoEventList", video) : nullptr;
			const Asset *audio = u.getRef("Audio");
			if (list)
			{
				bin.ra3UnitIntroVideo = list->instanceName();
				if (audio)
					bin.ra3UnitIntroAudio = audio->instanceName();
			}
		}
		switch (t.getInt("RadarPriority", -1))
		{
			case -2: bin.radarPriority = "NOT_ON_RADAR"; break;
			case 0: bin.radarPriority = "STRUCTURE"; break;
			case 1:
			case 2: bin.radarPriority = "UNIT"; break;
			default: break;
		}
	}
	if (const uint32_t off = t.offset("TransportSlotCount"))
	{
		bin.hasTransportSlotCount = true;
		bin.transportSlotCount = (int)go.data[off];
	}
	bool hasLevels = false;
	if (opt.all)
		for (const Asset *el : opt.all("ExperienceLevelTemplate"))
		{
			ExperienceLevelData d;
			if (!el || !readExperienceLevel(*el, d) || d.rank < 1 || d.rank > 4)
				continue;
			if (std::find(d.targets.begin(), d.targets.end(), go.instanceId) == d.targets.end())
				continue;
			levels[d.rank - 1] = d;
			hasLevels = true;
		}
	if (hasLevels)
	{
		bin.hasVeterancy = true;
		for (int i = 0; i < 4; ++i)
		{
			bin.experienceValue[i] = levels[i].experienceAward;
			bin.experienceRequired[i] = (i == 0) ? 0 : levels[i].requiredExperience;
		}
		bin.isTrainable = t.getBool("IsTrainable", true);
		int ranks = 0;
		while (ranks < 4 && levels[ranks].rank == ranks + 1)
			++ranks;
		bin.ra3ExperienceLevels = ranks;
		if (levels[0].rank == 1)
			bin.ra3StartExperience = levels[0].requiredExperience;
	}
	const TokenObject resInfo = t.object("ObjectResourceInfo");
	if (resInfo.valid())
	{
		const std::vector<TokenObject> costs = resInfo.list("BuildCost");
		if (!costs.empty())
		{
			bin.hasBuildCost = true;
			bin.buildCost = (int)roundf((float)costs[0].getNumber("Amount"));
		}
	}
	else if (t.has("BuildCost"))
	{
		bin.hasBuildCost = true;
		bin.buildCost = (int)roundf((float)t.getNumber("BuildCost"));
	}
}

#if defined(_MSC_VER)
__declspec(noinline)
#endif
void Importer::collectCommandSetAndBuildability(const TokenObject &t, BinaryObjectItem &bin)
{
	std::string earlyBlocks;
	if (const uint32_t setId = refId(t, "CommandSet", "LogicCommandSet"))
		if (const Asset *cs = opt.find ? opt.find("LogicCommandSet", setId) : nullptr)
		{
			const std::string set = commandSet(*cs);
			if (!set.empty())
				bin.commandSet = set;
			if (constructionSets.count(set))
			{
				std::string queues;
				for (const TokenObject &m : t.list("Behaviors"))
					if (m.isType("ProductionUpdate"))
						if (const char *q = enumName(ProductionQueueTypeNames, m.getInt("Type", -1)))
							if (strcmp(q, "INVALID") != 0)
								queues += std::string(" ") + q;
				earlyBlocks += "  Behavior = RA3ConstructionQueue ModuleTag_RA3Construction\n    Queues =" +
				               (queues.empty() ? std::string(" MAIN_STRUCTURE") : queues) + "\n  End\n";
			}
		}
	const char *placement = enumName(BuildPlacementTypeNames, t.getInt("BuildPlacementTypeFlag", 0));
	const char *queue = enumName(ProductionQueueTypeNames, t.getInt("ProductionQueueType", -1));
	std::string areas;
	for (const TokenObject &b : t.list("ProjectedBuildabilityInfo"))
	{
		const float rx = b.getFloat("Radius"), ry = b.has("RadiusY") ? b.getFloat("RadiusY") : rx;
		std::string types;
		const std::vector<uint32_t> flags = b.getFlags("BuildPlacementTypes", BuildPlacementTypeFlagsWords);
		for (const EnumName *e = BuildPlacementTypeFlagsNames; e->name; ++e)
			if (e->value > 0 && flagSet(flags, e->value))
				types += std::string(" ") + e->name;
		if (types.empty() || rx <= 0)
			continue;
		std::string restriction;
		const TokenObject f = b.object("AllowedObjectFilter");
		if (f.valid())
		{
			const int rule = f.getInt("Rule", 3);
			std::string named[2];
			const char *lists[2] = {"IncludeThing", "ExcludeThing"};
			for (int k = 0; k < 2; ++k)
				for (uint32_t off : f.valueList(lists[k]))
				{
					const Asset *a = f.asset()->reference(off);
					if (!a && opt.find)
						a = opt.find("GameObject", f.u32At(off));
					if (a)
						named[k] += std::string(" ") + objectName(a->instanceName());
				}
			const bool navalOld = GGC_LOGIC_ENV("GGC_RA3_NAVALAREA_OLD") && GGC_LOGIC_ENV("GGC_RA3_NAVALAREA_OLD")[0] == '1';
			if (navalOld)
				restriction = named[0].empty() ? std::string() : (rule == 2 ? " ONLY" : " EXCEPT") + named[0];
			else if (rule != 1)
				restriction = " ONLY" + named[0];
			else if (!named[1].empty())
				restriction = " EXCEPT" + named[1];
		}
		const float heightVariation = b.getFloat("AllowedBuildabilityHeightVariation", 50.0f);
		const std::string height = heightVariation != 50.0f ? " HEIGHT " + num(heightVariation) : std::string();
		areas += "    Area = " + num(rx) + " " + num(ry) + height + types + restriction + "\n";
	}
	const bool placed = placement && strcmp(placement, "INVALID") != 0;
	const bool unitPlaced = hasKindOf(t, "UNIT_BUILT_LIKE_STRUCTURE");
	if (placed || unitPlaced || !areas.empty())
	{
		earlyBlocks += "  Behavior = RA3Buildability ModuleTag_RA3Buildability\n";
		if (placed)
			earlyBlocks += std::string("    PlacementType = ") + placement + "\n";
		if (queue && strcmp(queue, "INVALID") != 0)
			earlyBlocks += std::string("    QueueType = ") + queue + "\n";
		{
			std::string on;
			if (!hasKindOf(t, "CAN_NOT_BUILD_ON_LAND"))
				on += " LAND";
			if (hasKindOf(t, "CAN_BUILD_ON_WATER"))
				on += " WATER";
			if (hasKindOf(t, "CAN_BUILD_ON_DEEP_WATER"))
				on += " DEEP_WATER";
			if (on != " LAND")
				earlyBlocks += "    BuildOn =" + (on.empty() ? std::string(" NOWHERE") : on) + "\n";
		}
		for (const TokenObject &bm : t.list("Behaviors"))
			if (bm.isType("StructurePlacementBehavior"))
			{
				const TokenObject sh = bm.object("RestrictedAreaShape");
				if (!sh.valid())
					continue;
				const char *type = enumName(GeometryTypeNames, sh.getInt("Type"));
				const uint32_t off = sh.offset("Offset");
				earlyBlocks += std::string("    RA3RestrictedArea = ") +
				     (type && !strcmp(type, "BOX") ? "BOX" : type && !strcmp(type, "CYLINDER") ? "CYLINDER" : "SPHERE") + " " +
				     num(sh.getFloat("MajorRadius", 0)) + " " + num(sh.getFloat("MinorRadius", 0)) + " " + num(sh.getFloat("Height", 0)) +
				     " " + num(off ? sh.floatAt(off) : 0.0f) + " " + num(off ? sh.floatAt(off + 4) : 0.0f) + " " +
				     num(off ? sh.floatAt(off + 8) : 0.0f) + "\n";
			}
		if (currentGame() == Game::RedAlert3 || currentGame() == Game::Uprising)
		{
			const TokenObject geo = t.object("Geometry");
			const TokenObject ps = geo.valid() ? geo.object("PlacementShape") : TokenObject();
			if (ps.valid())
			{
				const char *type = enumName(GeometryTypeNames, ps.getInt("Type"));
				const uint32_t off = ps.offset("Offset");
				earlyBlocks += std::string("    RA3PlacementShape = ") +
				     (type && !strcmp(type, "BOX") ? "BOX" : type && !strcmp(type, "CYLINDER") ? "CYLINDER" : "SPHERE") + " " +
				     num(ps.getFloat("MajorRadius", 0)) + " " + num(ps.getFloat("MinorRadius", 0)) + " " + num(ps.getFloat("Height", 0)) +
				     " " + num(off ? ps.floatAt(off) : 0.0f) + " " + num(off ? ps.floatAt(off + 4) : 0.0f) + " " +
				     num(off ? ps.floatAt(off + 8) : 0.0f) + "\n";
			}
		}
		earlyBlocks += areas + "  End\n";
	}
	if (!earlyBlocks.empty())
		appendModulesFromBlockText(bin, earlyBlocks, 0);
}

#if defined(_MSC_VER)
__declspec(noinline)
#endif
void Importer::collectPrereqsVisionArmor(const TokenObject &t, BinaryObjectItem &bin)
{
	const TokenObject dep = t.object("GameDependency");
	if (dep.valid())
	{
		for (const uint32_t off : dep.valueList("RequiredObject"))
			if (const Asset *o = opt.find ? opt.find("GameObject", dep.u32At(off)) : nullptr)
			{
				BinaryPrerequisiteSpec p;
				p.kind = BinaryPrerequisiteSpec::PREREQ_OBJECT;
				p.names.push_back(objectName(o->instanceName()));
				bin.prerequisites.push_back(std::move(p));
			}
		const TokenObject filter = dep.object("ObjectFilter");
		if (filter.valid())
		{
			std::vector<std::string> anyVec;
			for (const uint32_t off : filter.valueList("IncludeThing"))
				if (const Asset *o = opt.find ? opt.find("GameObject", filter.u32At(off)) : nullptr)
					anyVec.push_back(objectName(o->instanceName()));
			std::string depFilterStr;
			if (currentGame() == Game::RedAlert3 || currentGame() == Game::Uprising)
			{
				const int rule = filter.has("Rule") ? filter.getInt("Rule", 3) : 3;
				bool included = !filter.valueList("IncludeThing").empty();
				for (const uint32_t w : filter.getFlags("Include", KindOfWords))
					included = included || w != 0;
				if (rule == 1 || rule == 2 || (rule == 3 && included))
					depFilterStr = objectFilter(filter);
			}
			if (!anyVec.empty())
			{
				BinaryPrerequisiteSpec p;
				p.kind = BinaryPrerequisiteSpec::PREREQ_ANY_OBJECT;
				p.names = std::move(anyVec);
				p.depObjectFilter = std::move(depFilterStr);
				bin.prerequisites.push_back(std::move(p));
			}
			else if (!depFilterStr.empty())
			{
				BinaryPrerequisiteSpec p;
				p.kind = BinaryPrerequisiteSpec::PREREQ_DEP_FILTER_ONLY;
				p.depObjectFilter = std::move(depFilterStr);
				bin.prerequisites.push_back(std::move(p));
			}
		}
		for (const uint32_t off : dep.valueList("NeededUpgrade"))
		{
			BinaryPrerequisiteSpec p;
			p.kind = BinaryPrerequisiteSpec::PREREQ_UPGRADE;
			p.names.push_back(upgrade(dep.u32At(off)));
			bin.prerequisites.push_back(std::move(p));
		}
		for (const uint32_t off : dep.valueList("ForbiddenUpgrade"))
		{
			BinaryPrerequisiteSpec p;
			p.kind = BinaryPrerequisiteSpec::PREREQ_FORBIDDEN_UPGRADE;
			p.names.push_back(upgrade(dep.u32At(off)));
			bin.prerequisites.push_back(std::move(p));
		}
		if (currentGame() == Game::RedAlert3 || currentGame() == Game::Uprising)
		{
			{
				bool ok = true;
				const std::string names = conditionNames(dep, "ForbiddenModelConditions", &ok);
				if (!ok)
					res.skipped.push_back("GameDependency/ForbiddenModelConditions (a model condition the engine has not got)");
				if (!names.empty())
				{
					BinaryPrerequisiteSpec p;
					p.kind = BinaryPrerequisiteSpec::PREREQ_DEP_FORBIDDEN_CONDITIONS;
					splitSpaceTokens(names, p.names);
					bin.prerequisites.push_back(std::move(p));
				}
			}
			{
				bool ok = true;
				const std::string names = conditionNames(dep, "RequiredModelConditionsAny", &ok);
				if (!ok)
					res.skipped.push_back("GameDependency/RequiredModelConditionsAny (a model condition the engine has not got)");
				if (!names.empty())
				{
					BinaryPrerequisiteSpec p;
					p.kind = BinaryPrerequisiteSpec::PREREQ_DEP_REQUIRED_CONDITIONS_ANY;
					splitSpaceTokens(names, p.names);
					bin.prerequisites.push_back(std::move(p));
				}
			}
			const std::string st = flagNames(dep.getFlags("RequiredObjectStatusAny", ObjectStatusWords), ObjectStatusNames);
			if (!st.empty())
			{
				BinaryPrerequisiteSpec p;
				p.kind = BinaryPrerequisiteSpec::PREREQ_DEP_REQUIRED_STATUS_ANY;
				splitSpaceTokens(st, p.names);
				bin.prerequisites.push_back(std::move(p));
			}
		}
	}

	bin.energyProduction = t.getInt("EnergyProduction");
	bin.energyBonus = t.getInt("EnergyBonus");
	const TokenObject vision = t.object("VisionInfo");
	if (vision.valid())
	{
		bin.hasVisionRange = true;
		bin.visionRange = vision.getFloat("VisionRange");
		bin.hasShroudClearingRange = true;
		bin.shroudClearingRange = vision.getFloat("ShroudClearingRange");
	}

	static const char *const ENGINE_ARMOR_SETS[] = {"VETERAN", "ELITE", "HERO", "PLAYER_UPGRADE", "WEAK_VERSUS_BASEDEFENSES",
	                                                 "PLAYER_UPGRADE_2", "PLAYER_UPGRADE_3", "AIRBORNE", "SECONDARY_DAMAGE",
	                                                 "SHRINK_EFFECT", "IN_SPIDER_HOLE", "SHIELDBODY_ENABLED",
	                                                 "ALTERNATE_FORMATION", "MOUNTED", "UNBESIEGEABLE"};
	std::set<std::string> written;
	for (const TokenObject &as : t.list("ArmorSet"))
	{
		const Asset *a = ref(as, "Armor", "ArmorTemplate");
		if (!a)
			continue;
		const std::vector<uint32_t> cond = as.getFlags("Conditions", ArmorSetWords);
		std::string namesKey, unknown;
		std::vector<std::string> condVec;
		for (const EnumName *e = ArmorSetNames; e->name; ++e)
			if (flagSet(cond, e->value))
			{
				bool known = false;
				for (const char *n : ENGINE_ARMOR_SETS)
					known |= strcmp(n, e->name) == 0;
				if (known)
				{
					namesKey += std::string(" ") + e->name;
					condVec.push_back(e->name);
				}
				else
					unknown += std::string(" ") + e->name;
			}
		if (!unknown.empty())
		{
			res.skipped.push_back("ArmorSet" + unknown);
			continue;
		}
		if (!written.insert(namesKey).second)
			continue;
		BinaryArmorSetSpec asSpec;
		asSpec.conditions = std::move(condVec);
		asSpec.armorName = armor(*a);
		asSpec.ra3DamageFX = refId(as, "DamageFX", "DamageFX");
		bin.armorSets.push_back(std::move(asSpec));
	}
}

#if defined(_MSC_VER)
__declspec(noinline)
#endif
void Importer::collectLocomotorSetsFromLines(const std::string &locoLine, BinaryObjectItem &bin)
{
	size_t p = 0;
	while (p < locoLine.size())
	{
		size_t eol = locoLine.find('\n', p);
		if (eol == std::string::npos)
			eol = locoLine.size();
		const std::string line = locoLine.substr(p, eol - p);
		p = eol + 1;
		std::vector<std::string> toks;
		splitSpaceTokens(line, toks);
		if (toks.size() >= 3 && toks[0] == "Locomotor" && toks[1] == "=")
		{
			BinaryLocomotorSetSpec ls;
			ls.setName = toks[2];
			for (size_t i = 3; i < toks.size(); ++i)
				ls.locomotorNames.push_back(toks[i]);
			bin.locomotorSets.push_back(std::move(ls));
		}
	}
}

#if defined(_MSC_VER)
__declspec(noinline)
#endif
void Importer::collectWeaponSlotsAndSetsFromLines(const std::string &nativeSlotLines, const std::string &weaponSets,
	const std::string &slotMap, BinaryObjectItem &bin)
{
	if (!slotMap.empty())
	{
		std::vector<std::string> mapToks;
		splitSpaceTokens(slotMap, mapToks);
		std::vector<std::pair<int, int> > pairs;
		for (size_t i = 0; i + 1 < mapToks.size(); i += 2)
			pairs.push_back(std::make_pair(atoi(mapToks[i].c_str()), atoi(mapToks[i + 1].c_str())));
		if (!pairs.empty())
			for (BinaryDrawModuleSpec &d : bin.draws)
				if (d.takesWeaponSlots)
					d.weaponSlots = pairs;
	}

	static const char *const SLOT_NAMES[12] = {
		"PRIMARY", "SECONDARY", "TERTIARY",
		"RA3_SLOT4", "RA3_SLOT5", "RA3_SLOT6", "RA3_SLOT7", "RA3_SLOT8",
		"RA3_SLOT9", "RA3_SLOT10", "RA3_SLOT11", "RA3_SLOT12"
	};
	static const char *const CRIT_NAMES[6] = {
		"PREFER_MOST_DAMAGE", "PREFER_LONGEST_RANGE", "PREFER_GRAB_OVER_DAMAGE",
		"PREFER_LEAST_MOVEMENT", "SELECT_AT_RANDOM", "USE_WEAPONSET_DEFAULT_CRITERIA"
	};
	auto findSlotIdx = [&](const std::string &nm) -> int
	{
		for (int i = 0; i < 12; ++i)
			if (nm == SLOT_NAMES[i])
				return i;
		return -1;
	};

	size_t p = 0;
	while (p < nativeSlotLines.size())
	{
		size_t eol = nativeSlotLines.find('\n', p);
		if (eol == std::string::npos)
			eol = nativeSlotLines.size();
		const std::string line = nativeSlotLines.substr(p, eol - p);
		p = eol + 1;
		std::vector<std::string> toks;
		splitSpaceTokens(line, toks);
		if (toks.size() >= 8 && toks[0] == "RA3WeaponSlot" && toks[1] == "=")
		{
			BinaryWeaponSlotSpec ws;
			ws.slotId = atoi(toks[2].c_str());
			ws.isTurret = (toks[3] != "HARDPOINT");
			ws.interleaved = (atoi(toks[4].c_str()) != 0);
			ws.criteria = atoi(toks[5].c_str());
			ws.maxEngineSlots = atoi(toks[6].c_str());
			ws.slotChoice = (atoi(toks[7].c_str()) != 0);
			ws.checkCombined = (toks.size() >= 9 && atoi(toks[8].c_str()) != 0);
			bin.ra3WeaponSlots.push_back(std::move(ws));
		}
		else if (toks.size() >= 5 && toks[0] == "RA3WeaponSlotEntry" && toks[1] == "=" && !bin.ra3WeaponSlots.empty())
		{
			BinaryWeaponSlotEntrySpec e;
			e.ordering = atoi(toks[2].c_str());
			e.weaponName = toks[3];
			if (toks[4] != "-")
				e.upgradeName = toks[4];
			for (size_t k = 5; k < toks.size(); ++k)
			{
				if (toks[k].size() > 1 && toks[k][0] == '+')
					e.requiredStatuses.push_back(toks[k].substr(1));
				else if (toks[k].size() > 1 && toks[k][0] == '-')
					e.forbiddenStatuses.push_back(toks[k].substr(1));
			}
			std::vector<BinaryWeaponSlotEntrySpec> &entries = bin.ra3WeaponSlots.back().entries;
			std::vector<BinaryWeaponSlotEntrySpec>::iterator pos = entries.end();
			for (std::vector<BinaryWeaponSlotEntrySpec>::iterator it = entries.begin(); it != entries.end(); ++it)
			{
				if (e.ordering < it->ordering)
				{
					pos = it;
					break;
				}
			}
			entries.insert(pos, std::move(e));
		}
	}

	bool inSet = false;
	BinaryWeaponSetSpec cur;
	p = 0;
	while (p < weaponSets.size())
	{
		size_t eol = weaponSets.find('\n', p);
		if (eol == std::string::npos)
			eol = weaponSets.size();
		const std::string line = weaponSets.substr(p, eol - p);
		p = eol + 1;
		std::vector<std::string> toks;
		splitSpaceTokens(line, toks);
		if (toks.empty())
			continue;
		if (!inSet)
		{
			if (toks[0] == "WeaponSet")
			{
				inSet = true;
				cur = BinaryWeaponSetSpec();
			}
			continue;
		}
		if (toks[0] == "End")
		{
			bin.weaponSets.push_back(std::move(cur));
			inSet = false;
			continue;
		}
		if (toks.size() >= 3 && toks[0] == "Conditions" && toks[1] == "=")
		{
			cur.conditions.clear();
			for (size_t k = 2; k < toks.size(); ++k)
				if (toks[k] != "None")
					cur.conditions.push_back(toks[k]);
		}
		else if (toks.size() >= 4 && toks[0] == "Weapon" && toks[1] == "=")
		{
			const int idx = findSlotIdx(toks[2]);
			if (idx >= 0)
				cur.weapons[idx] = toks[3];
		}
		else if (toks.size() >= 5 && toks[0] == "RA3SlotOf" && toks[1] == "=")
		{
			const int idx = findSlotIdx(toks[2]);
			if (idx >= 0)
			{
				cur.hasSlotOf[idx] = true;
				cur.slotId[idx] = atoi(toks[3].c_str());
				cur.isHardpoint[idx] = (toks[4] == "HARDPOINT");
			}
		}
		else if (toks.size() >= 3 && toks[0] == "IndependentSlots" && toks[1] == "=")
		{
			for (size_t k = 2; k < toks.size(); ++k)
				cur.independentSlots.push_back(toks[k]);
		}
		else if (toks.size() >= 2 && toks[0] == "RA3SlotGroups" && toks[1] == "=")
		{
			cur.hasSlotGroups = true;
			for (size_t k = 2; k < toks.size() && cur.slotGroups.size() < 12; ++k)
				cur.slotGroups.push_back(atoi(toks[k].c_str()));
		}
		else if (toks.size() >= 2 && toks[0] == "RA3SlotCriteria" && toks[1] == "=")
		{
			for (size_t k = 2; k < toks.size() && cur.slotCriteria.size() < 12; ++k)
			{
				int cVal = 0;
				for (int c = 0; c < 6; ++c)
					if (toks[k] == CRIT_NAMES[c])
						cVal = c;
				cur.slotCriteria.push_back(cVal);
			}
		}
		else if (toks.size() >= 3 && toks[0] == "NoInterleavedFiring" && toks[1] == "=")
		{
			cur.noInterleavedFiring = (toks[2] == "Yes" || toks[2] == "1");
		}
	}
}

#if defined(_MSC_VER)
__declspec(noinline)
#endif
void Importer::collectBodyModule(const TokenObject &t, bool spellBook, BinaryObjectItem &bin)
{
	bool hasBody = false;
	for (const TokenObject &b : modules(t, "Body"))
	{
		if (spellBook)
			break;
		const char *engineBody = nullptr;
		if (b.isType("ActiveBody") || b.isType("StructureBody") || b.isType("PropBody"))
			engineBody = "ActiveBody";
		else if (b.isType("ShieldBody") && structuredGame(currentGame()))
			engineBody = "CC3ShieldBody";
		else if (b.isType("ShieldBody"))
		{
			engineBody = "ActiveBody";
			res.skipped.push_back("Body/ShieldBody shield (ShieldAmount " + num(b.getFloat("ShieldAmount")) + ": not yet)");
		}
		else if (b.isType("HighlanderBody"))
			engineBody = "HighlanderBody";
		else if (b.isType("ImmortalBody"))
			engineBody = "ImmortalBody";
		else if (opt.ra3Bridges && b.isType("ManagerBody"))
			engineBody = "ImmortalBody";
		else if (opt.ra3Bridges && b.isType("ManagedActiveBody"))
			engineBody = "ActiveBody";
		else if (opt.ra3Bridges && b.isType("ManagedImmortalBody"))
			engineBody = "ImmortalBody";
		if (!engineBody)
		{
			res.skipped.push_back("Body/" + moduleName(b.type()));
			continue;
		}
		const float maxHealth = b.getFloat("MaxHealth", 100.0f);
		float initial = b.getFloat("InitialHealth", -1.0f);
		if (initial <= 0.0f)
			initial = maxHealth;
		BinaryModuleSpec bm;
		bm.kind = BinaryModuleSpec::MOD_BODY;
		bm.moduleType = 0;
		bm.className = engineBody;
		bm.moduleTag = "ModuleTag_RA3Body";
		bm.body.className = engineBody;
		bm.body.moduleTag = "ModuleTag_RA3Body";
		bm.body.maxHealth = maxHealth;
		bm.body.initialHealth = initial;
		bm.body.ra3PropBody = b.isType("PropBody");
		if (!strcmp(engineBody, "CC3ShieldBody"))
		{
			bm.body.isCC3Shield = true;
			bm.body.shieldAmount = b.getFloat("ShieldAmount");
			if (const Asset *a = ref(b, "ShieldArmor", "ArmorTemplate"))
				bm.body.shieldArmor = armor(*a);
			const int rechMs = (int)roundf(b.getFloat("ShieldRechargeIdleTime") * 1000.0f);
			bm.body.shieldRechargeMs = rechMs > 0 ? (uint32_t)rechMs : 0u;
			if (const char *c = b.has("ShieldActiveModelCondition") ? enumName(ModelConditionNames, b.getInt("ShieldActiveModelCondition", -1)) : nullptr)
				if (strcmp(c, "INVALID") != 0)
					bm.body.shieldActiveModelCondition = c;
			if (const Asset *fx = ref(b, "ShieldEnabledFX", "FXList"))
				bm.body.shieldEnabledFX = fxList(*fx);
			if (const Asset *fx = ref(b, "ShieldDepleteFX", "FXList"))
				bm.body.shieldDepleteFX = fxList(*fx);
			if (const Asset *fx = ref(b, "ShieldRechargeEndFX", "FXList"))
				bm.body.shieldRechargeEndFX = fxList(*fx);
			if (const Asset *fx = ref(b, "ShieldTakeDamageFX", "FXList"))
				bm.body.shieldTakeDamageFX = fxList(*fx);
		}
		bin.modules.push_back(std::move(bm));
		hasBody = true;
		break;
	}
	if (spellBook)
	{
		BinaryModuleSpec bm;
		bm.kind = BinaryModuleSpec::MOD_BODY;
		bm.moduleType = 0;
		bm.className = "ImmortalBody";
		bm.moduleTag = "ModuleTag_RA3Body";
		bm.body.className = "ImmortalBody";
		bm.body.moduleTag = "ModuleTag_RA3Body";
		bm.body.maxHealth = 100.0f;
		bm.body.initialHealth = 100.0f;
		bin.modules.push_back(std::move(bm));
	}
	else if (!hasBody)
	{
		BinaryModuleSpec bm;
		bm.kind = BinaryModuleSpec::MOD_BODY;
		bm.moduleType = 0;
		bm.className = "InactiveBody";
		bm.moduleTag = "ModuleTag_RA3Body";
		bm.body.className = "InactiveBody";
		bm.body.moduleTag = "ModuleTag_RA3Body";
		bm.body.isInactive = true;
		bin.modules.push_back(std::move(bm));
	}
}

#if defined(_MSC_VER)
__declspec(noinline)
#endif
void Importer::appendModulesFromBlockText(BinaryObjectItem &bin, const std::string &blockText, int moduleType)
{
	size_t p = 0;
	while (p < blockText.size())
	{
		size_t eol = blockText.find('\n', p);
		if (eol == std::string::npos)
			eol = blockText.size();
		const std::string line = blockText.substr(p, eol - p);
		p = eol + 1;
		if (line.empty())
			continue;
		if (line.compare(0, 16, "  RA3Freefall = ") == 0)
		{
			std::vector<std::string> toks;
			splitSpaceTokens(line.substr(16), toks);
			if (toks.size() >= 3)
			{
				bin.freefall.has = true;
				bin.freefall.initialVelocity = (float)atof(toks[0].c_str());
				bin.freefall.acceleration = (float)atof(toks[1].c_str());
				bin.freefall.terminalVelocity = (float)atof(toks[2].c_str());
				bin.freefall.conditions.clear();
				for (size_t k = 3; k < toks.size(); ++k)
					bin.freefall.conditions.push_back(toks[k]);
			}
			continue;
		}
		const bool isBeh = line.compare(0, 13, "  Behavior = ") == 0;
		const bool isCli = !isBeh && line.compare(0, 17, "  ClientUpdate = ") == 0;
		if (!isBeh && !isCli)
			continue;
		std::vector<std::string> hdr;
		splitSpaceTokens(line.substr(isBeh ? 13 : 17), hdr);
		if (hdr.size() < 2)
			continue;
		std::string inner;
		while (p < blockText.size())
		{
			size_t innerEol = blockText.find('\n', p);
			if (innerEol == std::string::npos)
				innerEol = blockText.size();
			const std::string innerLine = blockText.substr(p, innerEol - p);
			p = innerEol + 1;
			if (innerLine == "  End")
				break;
			inner += innerLine + "\n";
		}
		BinaryModuleSpec ms;
		ms.moduleType = isCli ? 2 : moduleType;
		ms.className = hdr[0];
		ms.moduleTag = hdr[1];
		if (inner.empty())
		{
			ms.kind = BinaryModuleSpec::MOD_EMPTY;
		}
		else if (ms.moduleType == 0 && ms.className == "RA3WeaponSetUpgrade")
		{
			std::vector<std::string> toks;
			splitSpaceTokens(inner, toks);
			if (toks.size() == 6 && toks[0] == "TriggeredBy" && toks[1] == "=" && toks[3] == "Index" && toks[4] == "=")
			{
				ms.kind = BinaryModuleSpec::MOD_WEAPONSET_UPGRADE;
				ms.weaponSetUpgrade.triggeredBy = toks[2];
				ms.weaponSetUpgrade.index = atoi(toks[5].c_str());
			}
			else
			{
				ms.kind = BinaryModuleSpec::MOD_INI_SNIPPET;
				ms.iniSnippet = inner + "End\n";
			}
		}
		else
		{
			ms.kind = BinaryModuleSpec::MOD_INI_SNIPPET;
			ms.iniSnippet = inner + "End\n";
		}
		bin.modules.push_back(std::move(ms));
	}
}

#if defined(_MSC_VER)
__declspec(noinline)
#endif
void Importer::collectCreateFX(const TokenObject &t, BinaryObjectItem &bin)
{
	if (GGC_LOGIC_ENV("GGC_RA3_CREATE_FX_OLD") && GGC_LOGIC_ENV("GGC_RA3_CREATE_FX_OLD")[0] == '1')
		return;
	const int ON_CREATE = 2;
	unsigned n = 0;
	for (const TokenObject &m : t.list("Behaviors"))
	{
		if (!m.isType("FXListBehavior"))
			continue;
		for (const TokenObject &ev : m.list("Event"))
		{
			const Asset *fx = ev.getInt("Index") == ON_CREATE ? ref(ev, "FX", "FXList") : nullptr;
			if (fx)
				bin.perUnitFX.push_back(std::make_pair("RA3CreateFX" + std::to_string(++n), fxList(*fx)));
		}
	}
}

#if defined(_MSC_VER)
__declspec(noinline)
#endif
void Importer::collectGeometry(const TokenObject &t, const std::string &id, BinaryObjectItem &bin)
{
	const TokenObject geo = t.object("Geometry");
	if (!geo.valid())
		return;
	const std::vector<TokenObject> shapes = geo.list("Shape");
	if (shapes.empty())
		return;
	const TokenObject &sh = shapes[0];
	const char *type = enumName(GeometryTypeNames, sh.getInt("Type"));
	bin.hasGeometry = true;
	bin.isProjectileRawSphere = false;
	bin.geometryType = (type && !strcmp(type, "BOX")) ? "BOX" : (type && !strcmp(type, "CYLINDER")) ? "CYLINDER" : "SPHERE";
	bin.geometryMajorRadius = sh.getFloat("MajorRadius", 10.0f);
	bin.geometryMinorRadius = sh.getFloat("MinorRadius", 10.0f);
	bin.geometryHeight = sh.getFloat("Height", 10.0f);
	bin.geometryIsSmall = geo.getBool("IsSmall");

	const bool shapesOld = GGC_LOGIC_ENV("GGC_RA3_SHAPES_OLD") && GGC_LOGIC_ENV("GGC_RA3_SHAPES_OLD")[0] == '1';
	auto offsetOf = [](const TokenObject &shape, int axis) -> float
	{
		const uint32_t off = shape.offset("Offset");
		return off ? shape.floatAt(off + 4 * axis) : 0.0f;
	};
	bool offset = false;
	for (const TokenObject &other : shapes)
		offset |= offsetOf(other, 0) != 0 || offsetOf(other, 1) != 0 || offsetOf(other, 2) != 0;
	if (!shapesOld && (currentGame() == Game::RedAlert3 || currentGame() == Game::Uprising) && (shapes.size() > 1 || offset))
		for (const TokenObject &other : shapes)
		{
			if (other.has("BActive") && !other.getBool("BActive"))
				continue;
			const char *ot = enumName(GeometryTypeNames, other.getInt("Type"));
			BinaryGeometryShapeSpec gs;
			gs.type = (ot && !strcmp(ot, "BOX")) ? "BOX" : (ot && !strcmp(ot, "CYLINDER")) ? "CYLINDER" : "SPHERE";
			gs.height = other.getFloat("Height", 10.0f);
			gs.majorRadius = other.getFloat("MajorRadius", 10.0f);
			gs.minorRadius = other.getFloat("MinorRadius", 10.0f);
			gs.x = offsetOf(other, 0);
			gs.y = offsetOf(other, 1);
			gs.z = offsetOf(other, 2);
			if (currentGame() == Game::Uprising)
			{
				const std::string sn = other.getString("Name");
				bool okName = !sn.empty();
				for (char ch : sn)
					if ((unsigned char)ch <= 32 || (unsigned char)ch > 126)
						okName = false;
				if (okName)
					gs.name = sn;
			}
			bin.ra3Shapes.push_back(std::move(gs));
		}
	if (currentGame() == Game::RedAlert3 || currentGame() == Game::Uprising)
		for (const TokenObject &other : shapes)
		{
			if (other.has("BActive") && !other.getBool("BActive"))
				continue;
			if (other.getInt("ContactPointGeneration", 0) == 0)
				continue;
			const char *ot = enumName(GeometryTypeNames, other.getInt("Type"));
			const bool sphere = !(ot && (!strcmp(ot, "BOX") || !strcmp(ot, "CYLINDER")));
			BinaryObjectItem::ContactPt cp;
			cp.x = offsetOf(other, 0);
			cp.y = offsetOf(other, 1);
			cp.z = offsetOf(other, 2) + (sphere ? 0.0f : other.getFloat("Height", 10.0f) * 0.5f);
			bin.ra3ContactPoints.push_back(cp);
		}
	if (const char *dump = getenv("GGC_RA3_CONTACT_DUMP"))
		if (id == dump)
		{
			fprintf(stderr, "[contactdump] %s: %zu shapes:", id.c_str(), shapes.size());
			for (const TokenObject &other : shapes)
				fprintf(stderr, " [type %d gen %d has %d h %.1f off %.1f %.1f %.1f]", (int)other.getInt("Type"),
					(int)other.getInt("ContactPointGeneration", -1), (int)other.has("ContactPointGeneration"),
					other.getFloat("Height", 10), offsetOf(other, 0), offsetOf(other, 1), offsetOf(other, 2));
			const std::vector<TokenObject> cps = geo.list("ContactPoint");
			fprintf(stderr, "; %zu contact points:", cps.size());
			for (const TokenObject &cp : cps)
			{
				const uint32_t off = cp.offset("Pos");
				fprintf(stderr, " (%.1f %.1f %.1f)", off ? cp.floatAt(off) : 0.0f, off ? cp.floatAt(off + 4) : 0.0f,
					off ? cp.floatAt(off + 8) : 0.0f);
			}
			fprintf(stderr, "\n");
		}
	if (currentGame() == Game::RedAlert3 || currentGame() == Game::Uprising)
	{
		float top = 0.0f;
		for (const TokenObject &other : shapes)
		{
			if (other.has("BActive") && !other.getBool("BActive"))
				continue;
			if (!other.getBool("UsedForHealthBox", true))
				continue;
			top = std::max(top, other.getFloat("Height", 0.0f) + offsetOf(other, 2));
		}
		const float hbOffset = t.getFloat("HealthBoxHeightOffset", 10.0f);
		bin.hasRA3HealthBoxHeight = true;
		bin.ra3HealthBoxHeight = std::max(0.0f, top + hbOffset);
	}
	else
	{
		float top = 0.0f;
		for (const TokenObject &other : shapes)
			top = std::max(top, other.getFloat("Height", 0.0f) + offsetOf(other, 2));
		if (top > sh.getFloat("Height", 10.0f) + 1.0f)
		{
			bin.hasRA3HealthBoxHeight = true;
			bin.ra3HealthBoxHeight = top;
		}
	}
}

#if defined(_MSC_VER)
__declspec(noinline)
#endif
void Importer::collectEvaEvents(const TokenObject &t, BinaryObjectItem &bin)
{
	static const char *const TYPES[] = {"dieOwner", "dieAlly", "dieEnemy", "soldOwner", "damagedOwner",
		"damagedFromShroudedSourceOwner", "damagedByFireOwner", "secondDamageFarFromFirstOwner",
		"secondDamageFarFromFirstScanRange", "secondDamageFarFromFirstTimeoutMS", "damagedAlly", "ambushed", "repairingOwner",
		"enemyObjectSighted", "enemyObjectSightedAfterRespawn", "onFirstSightingEnemy", "onFirstSightingNonEnemy", "detectedEnemy",
		"detectedAlly", "detectedOwner", "availableForProduction", "productionStarted", "productionComplete", "placementFailed",
		"cannotBuildDueToFullBuildQueue", "buildOnHold", "buildCancelled", "promotedOwner", "manuallyPoweredOff",
		"manuallyPoweredOn"};
	const TokenObject arr = t.object("EvaEventArray");
	if (arr.valid())
		for (const TokenObject &e : arr.list("EvaEntry"))
		{
			const int type = e.getInt("EvaType", -1);
			const Asset *ev = ref(e, "EvaEvent", "EvaEvent");
			if (ev && type >= 0 && type < (int)(sizeof(TYPES) / sizeof(TYPES[0])))
				bin.ra3Eva.push_back(std::make_pair(std::string(TYPES[type]), std::string(ev->instanceName())));
		}
	const TokenObject named = t.object("EvaEvents");
	if (named.isStructure())
	{
		static const struct { const char *field, *type; } FIELDS[] = {
			{"EvaEventDieOwner", "dieOwner"}, {"EvaEventDieAlly", "dieAlly"}, {"EvaEventDieEnemy", "dieEnemy"},
			{"EvaEventSoldOwner", "soldOwner"}, {"EvaEventDamagedOwner", "damagedOwner"},
			{"EvaEventDamagedFromShroudedSourceOwner", "damagedFromShroudedSourceOwner"},
			{"EvaEventDamagedByFireOwner", "damagedByFireOwner"},
			{"EvaEventSecondDamageFarFromFirstOwner", "secondDamageFarFromFirstOwner"}, {"EvaEventAmbushed", "ambushed"},
			{"EvaEventRepairingOwner", "repairingOwner"}, {"EvaEnemyObjectSightedEvent", "enemyObjectSighted"},
			{"EvaEnemyObjectSightedAfterRespawnEvent", "enemyObjectSightedAfterRespawn"},
			{"EvaOnFirstSightingEventEnemy", "onFirstSightingEnemy"}, {"EvaOnFirstSightingEventNonEnemy", "onFirstSightingNonEnemy"},
			{"EvaEventDetectedEnemy", "detectedEnemy"}, {"EvaEventDetectedAlly", "detectedAlly"},
			{"EvaEventDetectedOwner", "detectedOwner"}, {"EvaEventAvailableForProduction", "availableForProduction"},
			{"EvaEventProductionStarted", "productionStarted"}, {"EvaEventProductionComplete", "productionComplete"},
			{"EvaEventPlacementFailed", "placementFailed"},
			{"EvaEventCannotBuildDueToFullBuildQueue", "cannotBuildDueToFullBuildQueue"}, {"EvaEventBuildOnHold", "buildOnHold"},
			{"EvaEventBuildCancelled", "buildCancelled"}, {"EvaEventPromotedOwner", "promotedOwner"},
			{"EvaEventManuallyPoweredOff", "manuallyPoweredOff"}, {"EvaEventManuallyPoweredOn", "manuallyPoweredOn"}};
		for (const auto &f : FIELDS)
		{
			const std::string ev = named.getString(f.field);
			if (!ev.empty())
				bin.ra3Eva.push_back(std::make_pair(std::string(f.type), ev));
		}
	}
	const TokenObject voices = t.object("AudioArrayVoice");
	if (voices.valid())
		for (const TokenObject &e : voices.list("AudioEntry"))
		{
			const int type = e.getInt("AudioType", -1);
			const Asset *ev = type == 29 || type == 30 ? ref(e, "EvaEvent", "EvaEvent") : nullptr;
			if (ev)
				bin.ra3Eva.push_back(std::make_pair(std::string(type == 29 ? "defectingAway" : "defectingTowards"), std::string(ev->instanceName())));
		}
}

} // namespace

bool importGameObject(const Asset &gameObject, const ImportOptions &options, std::set<std::string> &done,
                      ImportResult &out)
{
	Importer imp(options, done, out);
	out.ok = imp.run(gameObject);
	return out.ok;
}

// OpenCNC (rules 4, E204 12-08, the damage leftovers 8f-1: VET_PROJECTILE) see the header
bool importProjectile(const Asset &projectile, const ImportOptions &options, std::set<std::string> &done, ImportResult &out)
{
	Importer imp(options, done, out);
	out.ok = imp.runProjectile(projectile);
	return out.ok;
}

/// OpenCNC (rules 4, E220 12-08, 10'-e WEAPON_NONUGGET: WPN-NONUGGET-1) one weapon alone and what it uses (SageObjectImport.h)
bool importWeapon(const Asset &weapon, const ImportOptions &options, std::set<std::string> &done, ImportResult &out)
{
	Importer imp(options, done, out);
	out.ok = imp.runWeapon(weapon);
	return out.ok;
}

// --- what Red Alert 3's data says about a unit (R5's reference values) -------------------------
namespace
{

std::string jsonString(const std::string &v)
{
	std::string s = "\"";
	for (char c : v)
	{
		if (c == '"' || c == '\\')
			s += '\\';
		if ((unsigned char)c >= 32)
			s += c;
	}
	return s + "\"";
}

/// a RangeDuration (MinSeconds, MaxSeconds) as "[min, max]"; [0, 0] when absent
std::string duration(const TokenObject &t, const char *field)
{
	const TokenObject d = t.object(field);
	if (!d.valid())
		return "[0, 0]";
	return "[" + num(d.getFloat("MinSeconds")) + ", " + num(d.getFloat("MaxSeconds")) + "]";
}

const char *const NUGGET_NAMES[] = {
	"DamageNugget", "ProjectileNugget", "SuppressionNugget", "InformTargetNugget", "DOTNugget", "AttributeModifierNugget",
	"ActivateLaserNugget", "MetaImpactNugget", "WeaponOCLNugget", "SpecialPowerNugget", "LineDamageNugget", "AttachNugget",
	"ParalyzeNugget", "TintObjectsNugget", "LeechHealthDamageNugget", "ActivateLinearDamageNugget",
	"ActivateCircularDamageNugget",
	"ActivateLiftObjectNugget", "SecondaryDamageNugget", "StripMaxHealthPercentNugget", "ActivateStreamNugget",
	"DamageFieldNugget", "FireLogicNugget", "GrabNugget", "HordeTransferNugget", "LuaEventNugget", "SlaveAttackNugget", "SlavesAttackNugget",
	"SpawnAndFadeNugget", "DamageContainedNugget", "ClearNuggets", "EmotionWeaponNugget", "CaptureNugget",
	"FlammableNugget", "HealthUpgradeNugget", "DecalNugget", "TeleportNugget", "TerrainMagicNugget",
};

std::string nuggetName(uint32_t typeHash)
{
	for (const char *n : NUGGET_NAMES)
		for (const char *suffix : {"", "Type", "Data"})
			if (hash((std::string(n) + suffix).c_str()) == typeHash)
				return n;
	return hex(typeHash);
}

const Asset *refOf(const TokenObject &o, const char *field, const char *type, const ImportOptions &opt)
{
	if (const Asset *a = o.getRef(field))
		return a;
	const uint32_t h = o.getU32(field);
	return h && opt.find ? opt.find(type, h) : nullptr;
}

/// the first DamageNugget (or LineDamageNugget) the weapon reaches (through warheads): damage, radius, taper-off, type
bool firstDamage(const Asset &w, const ImportOptions &opt, TokenObject &out, int depth)
{
	if (depth > 4)
		return false;
	for (const TokenObject &n : TokenObject::root(w).list("Nuggets"))
	{
		if (n.isType("DamageNugget") || n.isType("LineDamageNugget"))
		{
			out = n;
			return true;
		}
		if (const Asset *wh = refOf(n, "WarheadTemplate", "WeaponTemplate", opt))
			if (firstDamage(*wh, opt, out, depth + 1))
				return true;
	}
	return false;
}

std::string weaponFacts(const Asset &w, const ImportOptions &opt, int depth)
{
	const TokenObject t = TokenObject::root(w);
	std::string s = "{\"name\": " + jsonString(w.instanceName());
	s += ", \"range\": " + num(t.getFloat("AttackRange"));
	s += ", \"min_range\": " + num(t.getFloat("MinimumAttackRange"));
	s += ", \"aim_delta\": " + num(t.getFloat("AcceptableAimDelta") * 180.0f / kPi);
	s += ", \"clip\": " + std::to_string(t.getInt("ClipSize"));
	s += ", \"auto_reload\": " + std::to_string(t.getInt("AutoReloadsClip"));
	s += ", \"pre_attack\": " + duration(t, "PreAttackDelay");
	static const char *const PREFIRE[] = {"PER_SHOT", "PER_CLIP", "PER_BURST", "PER_TARGET", "PER_POSITION"};
	const int prefire = t.getInt("PreAttackType");
	s += ", \"pre_attack_type\": " + jsonString(PREFIRE[prefire >= 0 && prefire < 5 ? prefire : 0]);
	s += ", \"firing\": " + duration(t, "FiringDuration");
	s += ", \"cooldown\": " + duration(t, "CoolDownDelayBetweenShots");
	s += ", \"reload\": " + duration(t, "ClipReloadTime");
	s += ", \"anti\": " + jsonString(flagNames(antiMask(t), WeaponAntiNames));
	s += ", \"fire_while_moving\": " + std::string(t.getBool("CanFireWhileMoving") ? "true" : "false");
	s += ", \"speed\": " + num(t.getFloat("WeaponSpeed"));
	// (R5.13) the damage comes from the shooter (a shotgun: it tapers off over the distance to the target)
	if (t.getBool("DamageDealtAtSelfPosition"))
		s += ", \"at_self\": true";
	// (R5.13) shots land anywhere within it (their damage tapers off with the miss)
	if (t.getFloat("ScatterRadius") > 0)
		s += ", \"scatter\": " + num(t.getFloat("ScatterRadius"));
	if (!t.list("ScatterRadiusVsType").empty())
		s += ", \"scatter_vs_type\": true";
	// (IDA round 15, 15.1.2-3) the chance to hit (below 1: a roll a shot unless it scatters), whether the target's
	// DodgePercent counts, and the aim at the target's middle whatever its contact points
	if (t.getFloat("HitPercentage", 1) < 1)
		s += ", \"hit\": " + num(t.getFloat("HitPercentage", 1));
	if (t.getBool("CanBeDodged"))
		s += ", \"dodgeable\": true";
	if (t.getBool("IgnoresContactPoints"))
		s += ", \"ignores_contact_points\": true";
	std::string nuggets;
	for (const TokenObject &n : t.list("Nuggets"))
		nuggets += std::string(nuggets.empty() ? "" : ", ") + jsonString(nuggetName(n.type()));
	s += ", \"nuggets\": [" + nuggets + "]";
	TokenObject d;
	bool found = firstDamage(w, opt, d, depth);
	// (the weapon its AI hint names, when the damage comes from what it makes: the Athena cannon)
	if (!found)
		if (const Asset *hint = refOf(t.object("WeaponAiHintInfo"), "UseAsWarheadForDamageCalculations", "WeaponTemplate", opt))
			found = firstDamage(*hint, opt, d, depth + 1);
	if (found)
	{
		const char *type = enumName(DamageTypeNames, d.getInt("DamageType"));
		s += ", \"damage\": " + num(d.getFloat("Damage"));
		s += ", \"radius\": " + num(d.getFloat("Radius"));
		s += ", \"taper_off\": " + num(d.getFloat("DamageTaperOff"));
		s += ", \"damage_type\": " + jsonString(type ? type : "?");
	}
	return s + "}";
}

} // namespace

ObjectSummary objectSummary(const Asset &go, const std::function<const Asset *(const char *type, uint32_t id)> &find)
{
	ObjectSummary out;
	const TokenObject t = go.data ? TokenObject::root(go) : TokenObject();
	if (!t.valid())
		return out;
	out.side = t.getString("Side");
	// (3.1a: a PlayerTemplate reference, Tiberian Twilight's and Red Alert 3's)
	if (out.side.empty() && find)
		if (const uint32_t id = t.getId("Side"))
			if (const Asset *pt = find("PlayerTemplate", id))
				out.side = pt->instanceName();
	out.commandPoints = t.getInt("CommandPoints");
	const TokenObject resInfo = t.object("ObjectResourceInfo");
	const std::vector<TokenObject> costs = resInfo.valid() ? resInfo.list("BuildCost") : std::vector<TokenObject>();
	out.cost = !costs.empty() ? costs[0].getNumber("Amount") : !resInfo.valid() ? t.getNumber("BuildCost") : 0;
	const std::vector<uint32_t> kinds = t.getFlags("KindOf", KindOfWords);
	for (const EnumName *e = KindOfNames; e->name; ++e)
		if (strcmp(e->name, "STRUCTURE") == 0 && e->value >= 0 && (size_t)e->value / 32 < kinds.size())
			out.structure = (kinds[e->value / 32] >> (e->value % 32) & 1) != 0;
	return out;
}

std::string unitFacts(const Asset &go, const ImportOptions &opt, std::vector<const Asset *> &armors)
{
	const TokenObject t = TokenObject::root(go);
	std::string s = "{\"name\": " + jsonString(go.instanceName());
	s += ", \"source\": " + jsonString(go.source ? go.source : "");
	s += ", \"side\": " + jsonString(t.getString("Side"));
	s += ", \"kind\": " + jsonString(flagNames(t.getFlags("KindOf", KindOfWords), KindOfNames));
	const TokenObject resInfo = t.object("ObjectResourceInfo");
	const std::vector<TokenObject> costs = resInfo.valid() ? resInfo.list("BuildCost") : std::vector<TokenObject>();
	// (0.4: Command & Conquer 3's and Kane's Wrath's cost and vision are the object's own fields)
	s += ", \"cost\": " + num(!costs.empty() ? costs[0].getNumber("Amount") : !resInfo.valid() ? t.getNumber("BuildCost") : 0);
	s += ", \"build_time\": " + num(t.getFloat("BuildTime"));
	s += ", \"energy\": " + std::to_string(t.getInt("EnergyProduction")) + ", \"energy_bonus\": " + std::to_string(t.getInt("EnergyBonus"));
	const TokenObject vision = t.object("VisionInfo");
	s += ", \"vision\": " + num(vision.valid() ? vision.getFloat("VisionRange") : t.getFloat("VisionRange"));
	float health = 0, dodge = 0;
	for (const TokenObject &b : modules(t, "Body"))
		if ((health = b.getFloat("MaxHealth")) > 0)
		{
			dodge = b.getFloat("DodgePercent");
			break;
		}
	s += ", \"health\": " + num(health);
	// (IDA round 15, 15.1.2) the chance to dodge a shot of a weapon with CanBeDodged
	if (dodge > 0)
		s += ", \"dodge\": " + num(dodge);
	// the first shape of the geometry (weapons reach to its edge)
	const TokenObject geo = t.object("Geometry");
	const std::vector<TokenObject> shapes = geo.valid() ? geo.list("Shape") : std::vector<TokenObject>();
	if (!shapes.empty())
	{
		const char *type = enumName(GeometryTypeNames, shapes[0].getInt("Type"));
		s += ", \"geometry\": {\"type\": " + jsonString(type ? type : "?") + ", \"major\": " + num(shapes[0].getFloat("MajorRadius")) +
		     ", \"minor\": " + num(shapes[0].getFloat("MinorRadius")) + ", \"height\": " + num(shapes[0].getFloat("Height")) + "}";
	}
	// armor: the set without conditions
	std::string armor;
	for (const TokenObject &as : t.list("ArmorSet"))
	{
		if (!allZero(as.getFlags("Conditions", 1)))
			continue;
		if (const Asset *a = refOf(as, "Armor", "ArmorTemplate", opt))
		{
			armor = a->instanceName();
			if (std::find(armors.begin(), armors.end(), a) == armors.end())
				armors.push_back(a);
		}
		break;
	}
	s += ", \"armor\": " + jsonString(armor);
	// movement: the NORMAL locomotor set (speed) and its locomotor (turn and acceleration times)
	const int NORMAL = enumValue(LocomotorSetTypeNames, "NORMAL");
	// (R5.13) an amphibious unit has two NORMAL sets (land, water): every speed of them
	std::string speeds, turns;
	for (const TokenObject &ls : t.list("LocomotorSet"))
		if (ls.getInt("Condition", NORMAL) == NORMAL)
		{
			speeds += std::string(speeds.empty() ? "" : ", ") + num(ls.getFloat("Speed"));
			if (const Asset *l = refOf(ls, "Locomotor", "LocomotorTemplate", opt))
			{
				const float v = l->data ? TokenObject::root(*l).getFloat("TurnTimeSeconds") : 0.0f;
				turns += std::string(turns.empty() ? "" : ", ") + num(v);
			}
		}
	if (!speeds.empty())
		s += ", \"speeds\": [" + speeds + "]";
	if (!turns.empty())
		s += ", \"turn_times\": [" + turns + "]";
	for (const TokenObject &ls : t.list("LocomotorSet"))
	{
		if (ls.getInt("Condition", NORMAL) != NORMAL)
			continue;
		s += ", \"speed\": " + num(ls.getFloat("Speed"));
		if (const Asset *l = refOf(ls, "Locomotor", "LocomotorTemplate", opt))
		{
			auto f = [&](uint32_t off) { float v = 0; if (off + 4 <= l->size) memcpy(&v, l->data + off, 4); return v; };
			s += ", \"locomotor\": " + jsonString(l->instanceName());
			s += ", \"turn_time\": " + num(f(20)) + ", \"accel_time\": " + num(f(52)) + ", \"brake_time\": " + num(f(64));
		}
		break;
	}
	// weapons: every slot of the weapon set modules, with the conditions a weapon needs; "available": with the
	// statuses the object starts with (its toggle abilities' default states) and no upgrade
	const std::vector<uint32_t> start = initialStatus(t);
	s += ", \"initial_status\": " + jsonString(flagNames(start, ObjectStatusNames));
	std::string weapons;
	for (const TokenObject &m : t.list("Behaviors"))
	{
		if (!m.isType("WeaponSetUpdate"))
			continue;
		for (const char *slotKind : {"WeaponSlotTurret", "WeaponSlotHardpoint", "WeaponSlotHierarchicalTurret", "WeaponSlotContained"})
			for (const TokenObject &slot : m.list(slotKind))
				for (const TokenObject &w : slot.list("Weapon"))
				{
					const Asset *wt = refOf(w, "Template", "WeaponTemplate", opt);
					if (!wt)
						continue;
					const char *ordering = enumName(WeaponSlotTypeNames, w.getInt("Ordering"));
					std::string e = "{\"slot\": " + jsonString(slotKind + 10) + ", \"slot_id\": " + std::to_string(slot.getU32("ID"));
					e += ", \"ordering\": " + jsonString(ordering ? ordering : "?");
					e += ", \"status\": " + jsonString(flagNames(w.getFlags("ObjectStatus", ObjectStatusWords), ObjectStatusNames));
					e += ", \"forbidden\": " + jsonString(flagNames(w.getFlags("ForbiddenObjectStatus", ObjectStatusWords), ObjectStatusNames));
					e += std::string(", \"available\": ") + (statusAllows(w, start) && !refOf(w, "Upgrade", "UpgradeTemplate", opt) ? "true" : "false");
					const Asset *up = refOf(w, "Upgrade", "UpgradeTemplate", opt);
					e += ", \"upgrade\": " + jsonString(up ? up->instanceName() : "");
					e += ", \"weapon\": " + weaponFacts(*wt, opt, 0) + "}";
					weapons += std::string(weapons.empty() ? "" : ", ") + e;
				}
	}
	s += ", \"weapons\": [" + weapons + "]";
	// (R6.10 (4)) what upgrades bring it (AttributeModifierUpgrade: the upgrades that start it, whether each is a
	// player's, and its attribute modifier) and what its veterancy levels bring (the ExperienceLevelTemplates naming it:
	// each rank's attribute modifiers)
	std::string upgradeModifiers;
	for (const TokenObject &m : t.list("Behaviors"))
	{
		if (!m.isType("AttributeModifierUpgrade"))
			continue;
		const Asset *am = refOf(m, "AttributeModifier", "AttributeModifier", opt);
		if (!am)
			continue;
		std::string ups, players;
		for (uint32_t off : m.valueList("TriggeredBy"))
		{
			const Asset *u = opt.find ? opt.find("UpgradeTemplate", m.u32At(off)) : nullptr;
			ups += std::string(ups.empty() ? "" : ", ") + jsonString(u ? u->instanceName() : hex(m.u32At(off)));
			players += std::string(players.empty() ? "" : ", ") + (u && u->data && TokenObject::root(*u).getU32("Type", 1) == 0 ? "true" : "false");
		}
		upgradeModifiers += std::string(upgradeModifiers.empty() ? "" : ", ") + "{\"upgrades\": [" + ups + "], \"player\": [" + players +
		                    "], \"modifier\": " + attributeModifierFacts(*am) + "}";
	}
	s += ", \"upgrade_modifiers\": [" + upgradeModifiers + "]";
	// (the statuses upgrades give it: StatusBitsUpgrade -- the heroic weapons' WEAPON_UPGRADED_01)
	std::string statusUpgrades;
	for (const TokenObject &m : t.list("Behaviors"))
	{
		if (!m.isType("StatusBitsUpgrade"))
			continue;
		std::string ups;
		for (uint32_t off : m.valueList("TriggeredBy"))
		{
			const Asset *u = opt.find ? opt.find("UpgradeTemplate", m.u32At(off)) : nullptr;
			ups += std::string(ups.empty() ? "" : ", ") + jsonString(u ? u->instanceName() : hex(m.u32At(off)));
		}
		statusUpgrades += std::string(statusUpgrades.empty() ? "" : ", ") + "{\"upgrades\": [" + ups + "], \"set\": " +
		                  jsonString(flagNames(m.getFlags("StatusToSet", ObjectStatusWords), ObjectStatusNames)) + "}";
	}
	s += ", \"status_upgrades\": [" + statusUpgrades + "]";
	// (an aircraft that comes round for its passes: JetAIUpdate CirclesForAttack)
	for (const TokenObject &a : modules(t, "AI"))
		if (a.isType("JetAIUpdate") && a.getBool("CirclesForAttack"))
			s += ", \"circles_for_attack\": true";
	std::string levels;
	if (opt.all)
		for (const Asset *el : opt.all("ExperienceLevelTemplate"))
		{
			ExperienceLevelData d;
			if (!el || !readExperienceLevel(*el, d) ||
			    std::find(d.targets.begin(), d.targets.end(), go.instanceId) == d.targets.end())
				continue;
			std::string mods, ups;
			for (uint32_t id : d.modifiers)
				if (const Asset *am = opt.find ? opt.find("AttributeModifier", id) : nullptr)
					mods += std::string(mods.empty() ? "" : ", ") + attributeModifierFacts(*am);
			for (uint32_t id : d.upgrades)
			{
				const Asset *u = opt.find ? opt.find("UpgradeTemplate", id) : nullptr;
				ups += std::string(ups.empty() ? "" : ", ") + jsonString(u ? u->instanceName() : hex(id));
			}
			levels += std::string(levels.empty() ? "" : ", ") + "{\"rank\": " + std::to_string(d.rank) + ", \"modifiers\": [" + mods +
			          "], \"upgrades\": [" + ups + "]}";
		}
	s += ", \"levels\": [" + levels + "]";
	// (R5.13) its abilities (the special powers of its SpecialPower modules), for the coverage of the scenarios
	std::string abilities;
	for (const TokenObject &m : t.list("Behaviors"))
		if (m.isType("SpecialPower") || m.isType("ActivateModuleSpecialPower") || m.isType("MovementSpecialPower"))
			if (const Asset *sp = refOf(m, "SpecialPowerTemplate", "SpecialPowerTemplate", opt))
				abilities += std::string(abilities.empty() ? "" : ", ") + jsonString(sp->instanceName());
	s += ", \"abilities\": [" + abilities + "]";
	// (R6.3) production: what it makes (its command set's UNIT_BUILD commands) and its door's opening time; what the
	// player must have to make it (GameDependency: every RequiredObject, any of the ObjectFilter's things, every
	// NeededUpgrade)
	{
		auto slotRef = [&](const Asset &a, uint32_t slot, const char *type) -> const Asset *
		{
			if (!a.data || slot + 4 > a.size || !opt.find)
				return nullptr;
			const uint32_t v = a.u32(slot);
			if (v >= 1 && v <= a.refCount && a.refs && a.refs[v - 1].typeId == hash(type))
				return opt.find(type, a.refs[v - 1].instanceId);
			return v ? opt.find(type, v) : nullptr;
		};
		std::string builds;
		const Asset *cs = refOf(t, "CommandSet", "LogicCommandSet", opt);
		const int UNIT_BUILD = enumValue(LogicCommandTypeNames, "UNIT_BUILD");
		if (cs && cs->data)
			for (uint32_t off : TokenObject::root(*cs).valueList("Cmd"))
			{
				const Asset *cmd = slotRef(*cs, off, "LogicCommand");
				if (!cmd || !cmd->data)
					continue;
				const TokenObject c = TokenObject::root(*cmd);
				if (c.getInt("Type") != UNIT_BUILD || !c.offset("Object"))
					continue;
				if (const Asset *what = slotRef(*cmd, c.offset("Object"), "GameObject"))
					builds += std::string(builds.empty() ? "" : ", ") + jsonString(what->instanceName());
			}
		s += ", \"builds\": [" + builds + "]";
		float door = 0;
		for (const TokenObject &m : t.list("Behaviors"))
			if (m.isType("ProductionUpdate"))
			{
				door = m.getInt("NumDoorAnimations") > 0 ? m.getFloat("DoorOpeningTime") : 0;
				break;
			}
		s += ", \"door_open\": " + num(door);
		// what it gives once when it is up (SpawnBehavior IsOneShotData: a refinery's free miner)
		std::string spawns;
		for (const TokenObject &m : t.list("Behaviors"))
			if (m.isType("SpawnBehavior") && m.getBool("IsOneShotData"))
				for (const uint32_t off : m.valueList("SpawnTemplate"))
					if (const Asset *o = opt.find ? opt.find("GameObject", m.u32At(off)) : nullptr)
						spawns += std::string(spawns.empty() ? "" : ", ") + jsonString(o->instanceName());
		s += ", \"spawns\": [" + spawns + "]";
		std::string required, anyOf, upgrades;
		const TokenObject dep = t.object("GameDependency");
		if (dep.valid())
		{
			for (const uint32_t off : dep.valueList("RequiredObject"))
				if (const Asset *o = opt.find ? opt.find("GameObject", dep.u32At(off)) : nullptr)
					required += std::string(required.empty() ? "" : ", ") + jsonString(o->instanceName());
			const TokenObject filter = dep.object("ObjectFilter");
			if (filter.valid())
				for (const uint32_t off : filter.valueList("IncludeThing"))
					if (const Asset *o = opt.find ? opt.find("GameObject", filter.u32At(off)) : nullptr)
						anyOf += std::string(anyOf.empty() ? "" : ", ") + jsonString(o->instanceName());
			for (const uint32_t off : dep.valueList("NeededUpgrade"))
			{
				const Asset *u = opt.find ? opt.find("UpgradeTemplate", dep.u32At(off)) : nullptr;
				upgrades += std::string(upgrades.empty() ? "" : ", ") + jsonString(u ? u->instanceName() : hex(dep.u32At(off)));
			}
		}
		s += ", \"requires\": [" + required + "], \"requires_any\": [" + anyOf + "], \"needs_upgrades\": [" + upgrades + "]";
	}
	// (R5.13) a sweep the weapon starts (LinearDamageUpdate / CircularDamageUpdate: the Dolphin's sonar wave), the
	// first that needs no status: its damage comes on top of the shot's
	for (const TokenObject &m : t.list("Behaviors"))
	{
		if (!m.isType("LinearDamageUpdate") && !m.isType("CircularDamageUpdate"))
			continue;
		const TokenObject v = m.object("ObjectStatusValidation");
		if (v.valid() && !allZero(v.getFlags("RequiredStatus", ObjectStatusWords)))
			continue;
		TokenObject d;
		if (const Asset *sw = refOf(m, "SweepWeapon", "WeaponTemplate", opt))
			if (firstDamage(*sw, opt, d, 0))
			{
				const char *type = enumName(DamageTypeNames, d.getInt("DamageType"));
				s += ", \"sweep\": {\"damage\": " + num(d.getFloat("Damage")) + ", \"damage_type\": " + jsonString(type ? type : "?") + "}";
				break;
			}
	}
	return s + "}";
}

const char *mapEngineDamageType(int sageDamageType, bool *outIsStandIn)
{
	const char *n = enumName(DamageTypeNames, sageDamageType);
	const char *standIn = engineDamageStandIn(n);
	if (outIsStandIn)
		*outIsStandIn = (standIn != nullptr);
	if (standIn)
		return standIn;
	return n && strcmp(n, "ALL") != 0 ? n : "EXPLOSION";
}

std::string armorFacts(const Asset &a)
{
	const TokenObject t = TokenObject::root(a);
	std::string s = "{\"name\": " + jsonString(a.instanceName());
	s += ", \"default\": " + num(t.getFloat("Default", 1));
	std::string types;
	for (const TokenObject &e : t.list("Armor"))
	{
		const char *type = enumName(DamageTypeNames, e.getInt("Damage"));
		types += std::string(types.empty() ? "" : ", ") + jsonString(type ? type : "?") + ": " + num(e.getFloat("Percent", 1));
	}
	s += ", \"types\": {" + types + "}";
	s += ", \"front\": " + num(t.getFloat("DamageScalar", 1));
	s += ", \"side\": " + num(t.getFloat("SideDamageScalar", 1));
	s += ", \"rear\": " + num(t.getFloat("RearDamageScalar", 1));
	s += ", \"flanked\": " + num(t.getFloat("FlankedPenalty", 0));
	return s + "}";
}

// --- AttributeModifier (R5.4) ------------------------------------------------------------------
/// (1.3.14) the game's AttributeType as Red Alert 3's number, which the attribute modifier pool goes by: Command & Conquer 3,
/// Kane's Wrath and Tiberian Twilight have no PRODUCTION_COST after PRODUCTION (Tiberian Twilight's comes later), so from
/// HEALTH on theirs are one lower (their VISION was Red Alert 3's HEALTH_MULT); by name (Tiberian Twilight's
/// KNOCKBACK_RESISTANCE is RESIST_KNOCKBACK); those Red Alert 3 has not got keep their number (all above Red Alert 3's)
static int ra3AttributeType(int gameType)
{
	if (AttributeTypeNames == Enums::RedAlert3::AttributeTypeNames)
		return gameType;
	const char *name = enumName(AttributeTypeNames, gameType);
	if (!name)
		return gameType;
	if (!strcmp(name, "KNOCKBACK_RESISTANCE"))
		name = "RESIST_KNOCKBACK";
	const int ra3 = enumValue(Enums::RedAlert3::AttributeTypeNames, name);
	return ra3 >= 0 ? ra3 : gameType;
}

bool readAttributeModifier(const Asset &a, AttributeModifierData &out)
{
	// an "Xml" type, read by field name (the game's compiled layout: Uprising has no RemoveWhenDisabledByTypes, Command
	// & Conquer 3 keeps the flag sets inline and has no ArmorSetType): Category, Duration, RemoveWhenDisabledByTypes,
	// StartFX, EndFX, (R10.15) Shader, ModelConditionsSet / ModelConditionsClear / ObjectStatusToSet (empty when not set), StackingLimit,
	// ArmorSetType, the Modifier list ({Type, Value}), ReplaceInCategoryIfLongest, IgnoreIfAnticategoryActive
	const TokenObject t = a.data ? TokenObject::root(a) : TokenObject();
	if (!t.isStructure())
		return false;
	auto words = [&](const char *field, unsigned count, const EnumName *names)
	{
		return t.has(field) ? t.getFlags(field, count, names) : std::vector<uint32_t>();
	};
	out = AttributeModifierData();
	out.game = currentGame();
	out.category = t.getInt("Category");
	out.duration = t.getFloat("Duration");
	out.removeWhenDisabled = t.getU32("RemoveWhenDisabledByTypes");
	out.startFX = t.getRef("StartFX");
	out.endFX = t.getRef("EndFX");
	out.shader = t.has("Shader") ? t.getRef("Shader") : nullptr;
	out.modelConditionsSet = words("ModelConditionsSet", ModelConditionWords, ModelConditionNames);
	out.modelConditionsClear = words("ModelConditionsClear", ModelConditionWords, ModelConditionNames);
	out.statusToSet = words("ObjectStatusToSet", ObjectStatusWords, ObjectStatusNames);
	out.stackingLimit = t.getU32("StackingLimit");
	out.armorSetType = t.getInt("ArmorSetType");
	out.replaceInCategoryIfLongest = t.getBool("ReplaceInCategoryIfLongest");
	out.ignoreIfAnticategoryActive = t.getBool("IgnoreIfAnticategoryActive");
	for (const TokenObject &m : t.list("Modifier"))
	{
		AttributeModifierData::Modifier mod;
		mod.gameType = m.getInt("Type");
		mod.type = ra3AttributeType(mod.gameType);
		mod.value = m.getFloat("Value");
		out.modifiers.push_back(mod);
	}
	return true;
}

bool readExperienceLevel(const Asset &a, ExperienceLevelData &out)
{
	// an "Xml" type, read by field name: Rank, RequiredExperience, ExperienceAward; the lists Upgrade, Target (weak
	// references in Red Alert 3: instance ids) and AttributeModifier (strong: those not loaded are left out)
	const TokenObject t = a.data ? TokenObject::root(a) : TokenObject();
	if (!t.isStructure())
		return false;
	out = ExperienceLevelData();
	out.rank = t.getInt("Rank");
	out.requiredExperience = t.getInt("RequiredExperience");
	out.experienceAward = t.getInt("ExperienceAward");
	out.upgrades = t.ids("Upgrade");
	out.targets = t.ids("Target");
	for (uint32_t id : t.ids("AttributeModifier"))
		if (id)
			out.modifiers.push_back(id);
	return true;
}

std::string attributeModifierFacts(const Asset &a)
{
	AttributeModifierData d;
	std::string s = "{\"name\": " + jsonString(a.instanceName());
	if (!readAttributeModifier(a, d))
		return s + ", \"error\": \"too small\"}";
	const char *cat = enumName(AttributeModifierCategoryNames, d.category);
	s += ", \"category\": " + jsonString(cat ? cat : "?");
	s += ", \"duration\": " + num(d.duration);
	s += ", \"stacking\": " + std::to_string(d.stackingLimit);
	if (d.replaceInCategoryIfLongest)
		s += ", \"replace_if_longest\": true";
	if (d.ignoreIfAnticategoryActive)
		s += ", \"ignore_if_anticategory\": true";
	if (d.removeWhenDisabled)
		s += ", \"remove_when_disabled\": " + jsonString(flagNames(std::vector<uint32_t>(1, d.removeWhenDisabled), DisabledTypeNames));
	if (!d.statusToSet.empty() && !allZero(d.statusToSet))
		s += ", \"status\": " + jsonString(flagNames(d.statusToSet, ObjectStatusNames));
	if (!d.modelConditionsSet.empty() && !allZero(d.modelConditionsSet))
		s += ", \"conditions_set\": " + jsonString(flagNames(d.modelConditionsSet, ModelConditionNames));
	if (!d.modelConditionsClear.empty() && !allZero(d.modelConditionsClear))
		s += ", \"conditions_clear\": " + jsonString(flagNames(d.modelConditionsClear, ModelConditionNames));
	if (d.armorSetType > 0)
	{
		const char *as = enumName(ArmorSetNames, d.armorSetType);
		s += ", \"armor_set\": " + jsonString(as ? as : "?");
	}
	if (d.startFX)
		s += ", \"start_fx\": " + jsonString(d.startFX->instanceName());
	std::string mods;
	for (const AttributeModifierData::Modifier &m : d.modifiers)
	{
		const char *t = enumName(AttributeTypeNames, m.gameType);
		mods += std::string(mods.empty() ? "" : ", ") + "[" + jsonString(t ? t : "?") + ", " + num(m.value) + "]";
	}
	s += ", \"modifiers\": [" + mods + "]";
	return s + "}";
}

#if defined(_MSC_VER)
__declspec(noinline)
#endif
std::string Importer::ra3CompareListSpec(const TokenObject &chooser, bool isTurret)
{
	if (!chooser.valid())
		return isTurret ? std::string("IN_TURRET_ARC+DISTANCE:30") : std::string("DISTANCE:30");
	const Asset *cl = ref(chooser, "TargetingCompareList", "TargetingCompareList");
	if (cl && cl->data)
	{
		const TokenObject root = TokenObject::root(*cl);
		std::string spec;
		for (uint32_t off : root.valueList("Compare"))
		{
			const Asset *ca = root.asset() ? root.asset()->reference(off) : nullptr;
			uint32_t typeId = ca ? ca->typeId : 0;
			uint32_t instId = ca ? ca->instanceId : 0;
			if (!ca && root.asset())
			{
				const uint32_t v = root.u32At(off);
				const Asset &ra = *root.asset();
				if (v >= 1 && v <= ra.refCount && ra.refs)
				{
					typeId = ra.refs[v - 1].typeId;
					instId = ra.refs[v - 1].instanceId;
				}
			}
			if (typeId == hash("TargetingCombatChainCompare"))
				spec += std::string(spec.empty() ? "" : "+") + "COMBAT_CHAIN";
			else if (typeId == hash("TargetingInTurretArcCompare"))
				spec += std::string(spec.empty() ? "" : "+") + "IN_TURRET_ARC";
			else if (typeId == hash("TargetingDistanceCompare"))
			{
				if (!ca && instId && opt.find)
					ca = opt.find("TargetingDistanceCompare", instId);
				const float tol = (ca && ca->data) ? TokenObject::root(*ca).getFloat("Tolerance", 30.0f) : 30.0f;
				spec += std::string(spec.empty() ? "" : "+") + "DISTANCE:" + num(tol);
			}
		}
		if (!spec.empty())
			return spec;
	}
	const uint32_t clId = refId(chooser, "TargetingCompareList", "TargetingCompareList");
	if (clId == hash("CommandoTargetingCompareList"))
		return "COMBAT_CHAIN+DISTANCE:30";
	if (clId == hash("DefaultTurretTargetingCompareList"))
		return "IN_TURRET_ARC+DISTANCE:30";
	if (clId == hash("DefaultTargetingCompareList"))
		return "DISTANCE:30";
	return isTurret ? "IN_TURRET_ARC+DISTANCE:30" : "DISTANCE:30";
}

#if defined(_MSC_VER)
__declspec(noinline)
#endif
void Importer::ra3EmitChooserLines(std::string &s, const TokenObject &aiMod, float turretScan, float turretReacquire, float turretStartup)
{
	if (!aiMod.valid() || (currentGame() != Game::RedAlert3 && currentGame() != Game::Uprising))
		return;
	const bool idleScanOld = GGC_LOGIC_ENV("GGC_RA3_IDLESCAN_OLD") && GGC_LOGIC_ENV("GGC_RA3_IDLESCAN_OLD")[0] == '1';
	const bool fsmOld = GGC_LOGIC_ENV("GGC_RAU_AI_FSM_OLD") && GGC_LOGIC_ENV("GGC_RAU_AI_FSM_OLD")[0] == '1';
	const TokenObject own = aiMod.object("UnitAITargetChooserData");
	if (!idleScanOld)
	{
		float scan = turretScan;
		if (scan < 0 || !own.valid() || own.getBool("CanPickDynamicTargets", true))
		{
			const float delay = own.valid() ? own.getFloat("IdleScanDelay", 0.8f) : 0.8f;
			scan = scan < 0 ? delay : std::min(scan, delay);
		}
		s += "    MoodAttackCheckRate = " + num(roundf(scan * 1000)) + "\n";
		const float ownScan = own.valid() ? own.getFloat("IdleScanDelay", 0.8f) : 0.8f;
		const bool fromOwn = turretScan < 0 || ((!own.valid() || own.getBool("CanPickDynamicTargets", true)) && ownScan < turretScan);
		const float reacquire = fromOwn ? (own.valid() ? own.getFloat("ReacquireDelay", 60.0f) : 60.0f) : turretReacquire;
		const float startup = fromOwn ? (own.valid() ? own.getFloat("StartupDelay", 0.0f) : 0.0f) : turretStartup;
		s += "    RA3IdleScanDelay = " + num(scan) + "\n";
		s += "    RA3ReacquireDelay = " + num(reacquire) + "\n";
		s += "    RA3StartupDelay = " + num(startup) + "\n";
		s += "    RA3SympathyRange = " + num(own.valid() ? own.getFloat("SympathyRange", 25.0f) : 25.0f) + "\n";
		if (own.valid() && !own.getBool("CanPickDynamicTargets", true))
			s += "    RA3CanPickDynamicTargets = No\n";
		if (own.valid())
		{
			const std::vector<uint32_t> type = own.getFlags("CanPickDynamicTargetType", 1);
			const uint32_t bits = type.empty() ? 0u : type[0];
			static const char *const TYPE_NAMES[] = { "NEVER", "ATTACK_MOVE", "AGGRESSIVE_STANCE", "ALWAYS" };
			std::string names;
			for (int b = 0; b < 4; ++b)
				if (bits & (1u << b))
					names += std::string(" ") + TYPE_NAMES[b];
			if (!names.empty())
				s += "    RA3CanPickDynamicTargetType =" + names + "\n";
		}
		if (own.valid() && own.getBool("CanAutoAcquireNonAutoAcquirable", false))
			s += "    RA3CanAutoAcquireNonAutoAcquirable = Yes\n";
	}
	if (!fsmOld)
	{
		if (aiMod.has("ComboLocoAttackDistance") && aiMod.getFloat("ComboLocoAttackDistance", 80.0f) != 80.0f)
			s += "    RA3ComboLocoAttackDistance = " + num(aiMod.getFloat("ComboLocoAttackDistance", 80.0f)) + "\n";
		if (aiMod.has("StopChaseDistance") && aiMod.getFloat("StopChaseDistance", 500.0f) != 500.0f)
			s += "    RA3StopChaseDistance = " + num(aiMod.getFloat("StopChaseDistance", 500.0f)) + "\n";
		if (own.valid())
		{
			if (!own.getBool("CanChaseAttack", true))
				s += "    RA3CanChaseAttack = No\n";
			if (own.getBool("CheckVisionRange", false))
				s += "    RA3CheckVisionRange = Yes\n";
			if (own.getBool("CanOnlyAttackTargetsInFront", false))
				s += "    RA3CanOnlyAttackTargetsInFront = Yes\n";
			const std::string cmpSpec = ra3CompareListSpec(own, false);
			if (!cmpSpec.empty())
				s += "    RA3TargetingCompare = " + cmpSpec + "\n";
			for (const TokenObject &r : own.list("ObjectVisionRange"))
			{
				const TokenObject rf = r.object("Filter");
				s += "    RA3ObjectVisionRule = " + num(r.getFloat("Range", 1.0f)) + " " +
				     (rf.valid() ? objectFilter(rf) : std::string("ALL")) + "\n";
			}
		}
	}
}

#if defined(_MSC_VER)
__declspec(noinline)
#endif
void Importer::ra3EmitFirstAIModuleBlock(std::string &s, const TokenObject &t, const TokenObject &aiModule, const std::string &turret,
	float turretScan, float turretReacquire, float turretStartup, bool curvedOne, const std::vector<TokenObject> &weaponSetUpdates)
{
	if (!aiModule.valid() || !ra3TwoAIModules(t))
		return;
	s += "  Behavior = AIUpdateInterface ModuleTag_RA3AIFirst\n";
	s += "    RA3FirstAIModule = Yes\n";
	s += turret;
	s += "    RA3MachineMode = " + num((float)aiModule.getInt("StateMachine", 0)) + "\n";
	ra3RotateAimLine(s, aiModule);
	rauWeaponSetActiveLine(s, weaponSetUpdates);
	ra3EmitChooserLines(s, aiModule, turretScan, turretReacquire, turretStartup);
	if (ra3LocoXsdImportOn())
		ra3DefaultLocomotorSetLine(s, aiModule);
	s += curvedOne ? "    AutoAcquireEnemiesWhenIdle = No\n" : "    AutoAcquireEnemiesWhenIdle = Yes Stealthed\n";
	s += "  End\n";
}

#if defined(_MSC_VER)
__declspec(noinline)
#endif
void Importer::ra3EmitTurretExtraChooserLines(std::string &turret, const TokenObject &ts)
{
	if (currentGame() != Game::RedAlert3 && currentGame() != Game::Uprising)
		return;
	if (GGC_LOGIC_ENV("GGC_RAU_AI_FSM_OLD") && GGC_LOGIC_ENV("GGC_RAU_AI_FSM_OLD")[0] == '1')
		return;
	const TokenObject chooser = ts.object("TurretAITargetChooserData");
	if (!chooser.valid())
		return;
	if (chooser.getBool("CheckVisionRange", false))
		turret += "      RA3TurretCheckVisionRange = Yes\n";
	const std::string cmpSpec = ra3CompareListSpec(chooser, true);
	if (!cmpSpec.empty())
		turret += "      RA3TurretTargetingCompare = " + cmpSpec + "\n";
	for (const TokenObject &r : chooser.list("ObjectVisionRange"))
	{
		const TokenObject rf = r.object("Filter");
		turret += "      RA3TurretVisionRule = " + num(r.getFloat("Range", 1.0f)) + " " +
		          (rf.valid() ? objectFilter(rf) : std::string("ALL")) + "\n";
	}
}

#if defined(_MSC_VER)
__declspec(noinline)
#endif
void Importer::ra3EmitCategoryLines(std::string &s, const TokenObject &t)
{
	if (currentGame() != Game::RedAlert3 && currentGame() != Game::Uprising)
		return;
	if (GGC_LOGIC_ENV("GGC_RAU_AI_FSM_OLD") && GGC_LOGIC_ENV("GGC_RAU_AI_FSM_OLD")[0] == '1')
		return;
	const int uCat = t.getInt("UnitCategory", -1);
	if (uCat >= 0)
		s += "  RA3UnitCategory = " + std::to_string(uCat) + "\n";
	const int wCat = t.getInt("WeaponCategory", -1);
	if (wCat >= 0)
		s += "  RA3WeaponCategory = " + std::to_string(wCat) + "\n";
	if (t.has("Scale") && t.getFloat("Scale", 1.0f) != 1.0f)
		s += "  Scale = " + num(t.getFloat("Scale", 1.0f)) + "\n";
	if (t.getFloat("InstanceScaleFuzziness", 0.0f) != 0.0f)
		s += "  InstanceScaleFuzziness = " + num(t.getFloat("InstanceScaleFuzziness")) + "\n";
}

#if defined(_MSC_VER)
__declspec(noinline)
#endif
void Importer::ra3EmitRecallExtraLines(std::string &behaviors, const TokenObject &m)
{
	if (currentGame() != Game::RedAlert3 && currentGame() != Game::Uprising)
		return;
	if (GGC_LOGIC_ENV("GGC_RAU_AI_FSM_OLD") && GGC_LOGIC_ENV("GGC_RAU_AI_FSM_OLD")[0] == '1')
		return;
	behaviors += "    RA3MaxAircraftToRecall = " + std::to_string(m.getInt("MaxAircraftToRecall", 4)) + "\n";
	if (m.getBool("PlayReturnVoiceFromRecalledUnit", true))
		behaviors += "    RA3PlayReturnVoice = Yes\n";
}

#if defined(_MSC_VER)
__declspec(noinline)
#endif
bool Importer::ra3EmitBehaviorP2Module(std::string &behaviors, const TokenObject &m)
{
	if (currentGame() != Game::RedAlert3 && currentGame() != Game::Uprising)
		return false;
	if (!opt.ra3Rules4 && currentGame() != Game::Uprising)
		return false;
	if (GGC_LOGIC_ENV("GGC_RAU_AI_FSM_OLD") && GGC_LOGIC_ENV("GGC_RAU_AI_FSM_OLD")[0] == '1')
		return false;
	if (m.isType("RunOffMapBehavior"))
	{
		const bool reqTrigger = m.getBool("RequiresSpecificTrigger", true);
		const std::string wp = nameOrHash(m, "RunOffMapWaypointName");
		const bool dieOnMap = m.getBool("DieOnMap", false);
		const bool flyingOff = m.getBool("FlyingOffMap", false);
		// BaseObject.xml puts an inert <RunOffMapBehavior RequiresSpecificTrigger="true" /> on every GameObject;
		// only emit an UpdateModule when an object actually configures RunOffMapBehavior so skirmish update heaps stay clean.
		if (reqTrigger && wp.empty() && !dieOnMap && !flyingOff)
			return true;
		const uint32_t mid = m.getU32("id");
		std::string e = "  Behavior = RA3RunOffMapBehavior ModuleTag_RA3RunOffMap_" + (mid ? hex(mid) : std::string("0")) + "\n";
		e += std::string("    RequiresSpecificTrigger = ") + (reqTrigger ? "Yes" : "No") + "\n";
		if (!wp.empty())
			e += "    RunOffMapWaypointName = " + wp + "\n";
		if (dieOnMap)
			e += "    DieOnMap = Yes\n";
		if (flyingOff)
			e += "    FlyingOffMap = Yes\n";
		behaviors += e + "  End\n";
		return true;
	}
	if (m.isType("SetLocomotorSpeedUpdate"))
	{
		const uint32_t mid = m.getU32("id");
		std::string e = "  Behavior = RA3SetLocomotorSpeedUpdate ModuleTag_RA3SetLocoSpeed_" + (mid ? hex(mid) : std::string("0")) + "\n";
		e += "    Type = " + std::to_string(m.getInt("Type", 0)) + "\n";
		e += "    LocomotorSpeedToSet = " + num(m.getFloat("LocomotorSpeedToSet", 0.0f)) + "\n";
		e += "    LocomotorDeltaPerUpdate = " + num(m.getFloat("LocomotorDeltaPerUpdate", 0.0f)) + "\n";
		e += "    OtherScaredScanRangeMultiplier = " + num(m.getFloat("OtherScaredScanRangeMultiplier", 0.0f)) + "\n";
		e += "    ObjectFilterRange = " + num(m.getFloat("ObjectFilterRange", 0.0f)) + "\n";
		e += "    UpdatePeriod = " + num(roundf(m.getFloat("UpdatePeriod", 1.0f) * 1000.0f)) + "\n";
		e += "    VisionArc = " + num(m.getFloat("VisionArc", kPi) * 180.0f / kPi) + "\n";
		const TokenObject f = m.object("ObjectFilter");
		if (f.valid())
			e += "    Filter = " + objectFilter(f) + "\n";
		behaviors += e + "  End\n";
		return true;
	}
	return false;
}

#if defined(_MSC_VER)
__declspec(noinline)
#endif
bool Importer::ra3EmitAnimalAI(std::string &s, const TokenObject &t, const std::string &turret, bool &ai)
{
	if (currentGame() != Game::RedAlert3 && currentGame() != Game::Uprising)
		return false;
	if (!opt.ra3Rules4 && currentGame() != Game::Uprising)
		return false;
	if (GGC_LOGIC_ENV("GGC_RAU_AI_FSM_OLD") && GGC_LOGIC_ENV("GGC_RAU_AI_FSM_OLD")[0] == '1')
		return false;
	TokenObject animal;
	for (const TokenObject &a : modules(t, "AI"))
		if (a.isType("AnimalAIUpdate"))
			animal = a;
	if (!animal.valid())
		return false;
	ai = true;
	s += "  Behavior = RA3AnimalAIUpdate ModuleTag_RA3AI\n";
	s += turret;
	s += "    RA3MachineMode = " + num((float)animal.getInt("StateMachine", 0)) + "\n";
	if (ra3LocoXsdImportOn())
		ra3DefaultLocomotorSetLine(s, animal);
	s += "    AutoAcquireEnemiesWhenIdle = No\n";
	s += "    FleeRadius = " + std::to_string(animal.getInt("FleeRadius", 20)) + "\n";
	s += "    FleeDistance = " + std::to_string(animal.getInt("FleeDistance", 100)) + "\n";
	s += "    WanderPercentage = " + std::to_string(animal.getInt("WanderPercentage", 35)) + "\n";
	s += "    MinDistance = " + std::to_string(animal.getInt("MinDistance", 15)) + "\n";
	s += "    MaxDistance = " + std::to_string(animal.getInt("MaxDistance", 50)) + "\n";
	s += "    Radius = " + std::to_string(animal.getInt("Radius", 25)) + "\n";
	s += "    FleeUpdateTimer = " + num(roundf(animal.getFloat("FleeUpdateTimer", 0.8f) * 1000.0f)) + "\n";
	s += "    WanderUpdateTimer = " + num(roundf(animal.getFloat("WanderUpdateTimer", 2.0f) * 1000.0f)) + "\n";
	s += std::string("    AfraidOfCastles = ") + (animal.getBool("AfraidOfCastles", true) ? "Yes" : "No") + "\n";
	s += "    InitialFleeBlindlyRadius = " + num(animal.getFloat("InitialFleeBlindlyRadius", 50.0f)) + "\n";
	s += "  End\n";
	return true;
}

#if defined(_MSC_VER)
__declspec(noinline)
#endif
void Importer::ra3EmitLifetimePart5Lines(std::string &behaviors, const TokenObject &m)
{
	if (currentGame() != Game::RedAlert3 && currentGame() != Game::Uprising)
		return;
	if (GGC_LOGIC_ENV("GGC_RAU_BEHAVIORS_XSD_OLD") && GGC_LOGIC_ENV("GGC_RAU_BEHAVIORS_XSD_OLD")[0] == '1')
		return;
	if (m.getBool("IgnoreProjectileState", false))
		behaviors += "    RA3IgnoreProjectileState = Yes\n";
	const int plays = m.getInt("NumberOfCountdownSoundPlays", 0);
	if (plays > 0)
	{
		behaviors += "    RA3CountdownPlays = " + std::to_string(plays) + "\n";
		if (const Asset *snd = m.getRef("CountdownSound"))
			behaviors += std::string("    RA3CountdownSound = ") + snd->instanceName() + "\n";
		if (const Asset *csnd = m.getRef("CountdownCompleteSound"))
			behaviors += std::string("    RA3CountdownCompleteSound = ") + csnd->instanceName() + "\n";
		const int leadFrames = (int)(m.getFloat("TimeBeforeDeathThatCountdownCompletes", 0.0f) * 15.0f) * (LOGICFRAMES_PER_SECOND / 15);
		const int ivFrames = (int)(m.getFloat("TimeBetweenCountdownSounds", 1.0f) * 15.0f) * (LOGICFRAMES_PER_SECOND / 15);
		behaviors += "    RA3CountdownCompleteLeadFrames = " + std::to_string(std::max(0, leadFrames)) + "\n";
		behaviors += "    RA3CountdownIntervalFrames = " + std::to_string(std::max(1, ivFrames)) + "\n";
	}
}

#if defined(_MSC_VER)
__declspec(noinline)
#endif
void Importer::ra3EmitFireWhenDeadPart5Lines(std::string &behaviors, const TokenObject &m)
{
	if (currentGame() != Game::RedAlert3 && currentGame() != Game::Uprising)
		return;
	if (GGC_LOGIC_ENV("GGC_RAU_BEHAVIORS_XSD_OLD") && GGC_LOGIC_ENV("GGC_RAU_BEHAVIORS_XSD_OLD")[0] == '1')
		return;
	if (m.getBool("FireAtGround", false))
		behaviors += "    RA3FireAtGround = Yes\n";
}

#if defined(_MSC_VER)
__declspec(noinline)
#endif
void Importer::ra3EmitAutoHealPart5Lines(std::string &behaviors, const TokenObject &m)
{
	if (currentGame() != Game::RedAlert3 && currentGame() != Game::Uprising)
		return;
	if (GGC_LOGIC_ENV("GGC_RAU_BEHAVIORS_XSD_OLD") && GGC_LOGIC_ENV("GGC_RAU_BEHAVIORS_XSD_OLD")[0] == '1')
		return;
	if (m.getBool("HealOnlyIfNotUnderAttack", false))
		behaviors += "    HealOnlyIfNotUnderAttack = Yes\n";
	if (m.getBool("HealOnlyIfNotInCombat", false))
		behaviors += "    HealOnlyIfNotInCombat = Yes\n";
}

#if defined(_MSC_VER)
__declspec(noinline)
#endif
void Importer::ra3EmitLiftObjectPart5Lines(std::string &behaviors, const TokenObject &m)
{
	if (currentGame() != Game::RedAlert3 && currentGame() != Game::Uprising)
		return;
	if (GGC_LOGIC_ENV("GGC_RAU_BEHAVIORS_XSD_OLD") && GGC_LOGIC_ENV("GGC_RAU_BEHAVIORS_XSD_OLD")[0] == '1')
		return;
	if (m.has("LiftObjectLinkID"))
		behaviors += "    LiftObjectLinkID = " + std::to_string(m.getInt("LiftObjectLinkID", 0)) + "\n";
	if (!m.getBool("CrusherModifiesVelocity", true))
		behaviors += "    CrusherModifiesVelocity = No\n";
	if (m.getFloat("MaxStructureShakeVelocity") > 0.0f)
		behaviors += "    MaxStructureShakeVelocity = " + num(m.getFloat("MaxStructureShakeVelocity")) + "\n";
	if (const Asset *aw = ref(m, "AirplaneCrashWeapon", "WeaponTemplate"))
		behaviors += "    AirplaneCrashWeapon = " + weapon(*aw) + "\n";
	if (const Asset *sw = ref(m, "SoftLandingWeapon", "WeaponTemplate"))
		behaviors += "    SoftLandingWeapon = " + weapon(*sw) + "\n";
	if (m.getFloat("ShakeIntensity") > 0.0f)
		behaviors += "    ShakeIntensity = " + num(m.getFloat("ShakeIntensity")) + "\n";
	if (m.has("ShakeRadius"))
		behaviors += "    ShakeRadius = " + num(m.getFloat("ShakeRadius", -1.0f)) + "\n";
	const TokenObject msList = m.object("ModelStateObjectFilters");
	for (const TokenObject &item : (msList.valid() ? msList.list("LiftedUnitModelState") : m.list("ModelStateObjectFilters")))
	{
		const char *mcName = enumName(ModelConditionNames, item.getInt("ModelState", -1));
		if (!mcName || (opt.knowsModelCondition && !opt.knowsModelCondition(mcName)))
			continue;
		const TokenObject flt = item.object("ObjectFilter");
		behaviors += std::string("    ModelStateFilter = ") + mcName + " " + (flt.valid() ? objectFilter(flt) : std::string("ALL")) + "\n";
	}
}

#if defined(_MSC_VER)
__declspec(noinline)
#endif
void Importer::ra3EmitShieldSpherePart5Lines(std::string &behaviors, const TokenObject &m)
{
	if (!m.isType("YurikoShieldSphereUpdate"))
		return;
	if (GGC_LOGIC_ENV("GGC_RAU_BEHAVIORS_XSD_OLD") && GGC_LOGIC_ENV("GGC_RAU_BEHAVIORS_XSD_OLD")[0] == '1')
		return;
	behaviors += "    YurikoReflect = Yes\n";
	if (const Asset *majFx = ref(m, "MajorShieldHitFX", "FXList"))
		behaviors += "    MajorShieldHitFX = " + fxList(*majFx) + "\n";
	if (const Asset *minFx = ref(m, "MinorShieldHitFX", "FXList"))
		behaviors += "    MinorShieldHitFX = " + fxList(*minFx) + "\n";
	const std::string minorTypes = engineDamageNames(flagNames(m.getFlags("MinorShieldDamageTypes", 4), DamageTypeNames));
	if (!minorTypes.empty())
		behaviors += "    MinorShieldDamageTypes = " + minorTypes + "\n";
}

#if defined(_MSC_VER)
__declspec(noinline)
#endif
void Importer::ra3EmitAuraPart5Lines(std::string &behaviors, const TokenObject &m)
{
	if (GGC_LOGIC_ENV("GGC_RAU_BEHAVIORS_XSD_OLD") && GGC_LOGIC_ENV("GGC_RAU_BEHAVIORS_XSD_OLD")[0] == '1')
		return;
	if (!m.getBool("AllowPowerWhenAttacking", true))
		behaviors += "    AllowPowerWhenAttacking = No\n";
}

#if defined(_MSC_VER)
__declspec(noinline)
#endif
void Importer::ra3EmitEjectPart5Lines(std::string &behaviors, const TokenObject &m)
{
	if (GGC_LOGIC_ENV("GGC_RAU_BEHAVIORS_XSD_OLD") && GGC_LOGIC_ENV("GGC_RAU_BEHAVIORS_XSD_OLD")[0] == '1')
		return;
	const std::string bone = m.getString("EjectionBoneName");
	if (!bone.empty())
		behaviors += "    EjectionBoneName = " + bone + "\n";
	const TokenObject off = m.object("EjectionBoneOffset");
	if (off.valid())
		behaviors += "    EjectionBoneOffset = X:" + num(off.getFloat("x")) + " Y:" + num(off.getFloat("y")) + " Z:" + num(off.getFloat("z")) + "\n";
	if (m.getBool("RunOffMapWhenDone", false))
		behaviors += "    RunOffMapWhenDone = Yes\n";
	if (m.getBool("IgnoreTargetLocation", false))
		behaviors += "    IgnoreTargetLocation = Yes\n";
}

#if defined(_MSC_VER)
__declspec(noinline)
#endif
bool Importer::ra3EmitBehaviorPart5Module(std::string &behaviors, const TokenObject &m, const TokenObject &t, int &part5Seq)
{
	if (currentGame() != Game::RedAlert3 && currentGame() != Game::Uprising)
		return false;
	if (!opt.ra3Rules4 && currentGame() != Game::Uprising)
		return false;
	if (GGC_LOGIC_ENV("GGC_RAU_BEHAVIORS_XSD_OLD") && GGC_LOGIC_ENV("GGC_RAU_BEHAVIORS_XSD_OLD")[0] == '1')
		return false;

	const uint32_t mid = m.getU32("id");
	const std::string tagSuf = (mid ? hex(mid) : std::string("0")) + "_" + std::to_string(++part5Seq);

	// 1. AddObjectsToLiftUpdateSpecialPower (RAU 0x007D9010)
	if (m.isType("AddObjectsToLiftUpdateSpecialPower"))
	{
		const uint32_t spId = refId(m, "SpecialPowerTemplate", "SpecialPowerTemplate");
		if (!spId)
			return false;
		std::string e = "  Behavior = RA3AddToLiftSpecialPower ModuleTag_RA3AddLift_" + tagSuf + "\n";
		e += "    SpecialPowerTemplate = " + specialPower(spId) + "\n";
		e += "    LiftObjectLinkID = " + std::to_string(m.getInt("LiftObjectLinkID", 0)) + "\n";
		e += "    StoreObjectsLinkID = " + std::to_string(m.getInt("TeleportLinkID", 0)) + "\n";
		e += "    Radius = " + num(m.getFloat("Radius", 100.0f)) + "\n";
		if (m.getBool("StartsPaused", false))
			e += "    StartsPaused = Yes\n";
		if (m.getBool("AvailableAtStart", true))
			e += "    StartsReady = Yes\n";
		const uint32_t filterId = refId(m, "CanAffectObjectFilter", "ObjectFilterAsset");
		if (const Asset *fa = filterId && opt.find ? opt.find("ObjectFilterAsset", filterId) : ref(m, "CanAffectObjectFilter", "ObjectFilterAsset"))
		{
			const std::string f = objectFilterAsset(*fa);
			if (!f.empty())
				e += "    Filter = " + f + "\n";
		}
		else
		{
			const TokenObject f = m.object("ObjectFilter");
			if (f.valid())
				e += "    Filter = " + objectFilter(f) + "\n";
		}
		if (const Asset *o = ref(m, "OCL", "ObjectCreationList"))
		{
			bool atTgt = false;
			const std::string list = ocl(*o, atTgt);
			if (!list.empty())
				e += "    OCL = " + list + "\n";
		}
		behaviors += e + "  End\n";
		return true;
	}

	// 2. FlingStoredObjectsSpecialPower (RAU 0x007F3F60)
	if (m.isType("FlingStoredObjectsSpecialPower"))
	{
		const uint32_t spId = refId(m, "SpecialPowerTemplate", "SpecialPowerTemplate");
		if (!spId)
			return false;
		std::string e = "  Behavior = RA3FlingStoredSpecialPower ModuleTag_RA3Fling_" + tagSuf + "\n";
		e += "    SpecialPowerTemplate = " + specialPower(spId) + "\n";
		e += "    LiftObjectLinkID = " + std::to_string(m.getInt("LiftObjectLinkID", 0)) + "\n";
		e += "    StoreObjectsLinkID = " + std::to_string(m.getInt("StoreObjectsLinkID", 0)) + "\n";
		e += "    MinimumVelocity = " + num(m.getFloat("MinimumVelocity", 800.0f)) + "\n";
		e += "    MaximumVelocity = " + num(m.getFloat("MaximumVelocity", 800.0f)) + "\n";
		if (m.getBool("StartsPaused", false))
			e += "    StartsPaused = Yes\n";
		if (m.getBool("AvailableAtStart", true))
			e += "    StartsReady = Yes\n";
		for (const TokenObject &om : m.list("ObjectMap"))
		{
			const uint32_t srcId = refId(om, "Source", "GameObject");
			const uint32_t dstId = refId(om, "Target", "GameObject");
			const Asset *srcGo = srcId && opt.find ? opt.find("GameObject", srcId) : nullptr;
			const Asset *dstGo = dstId && opt.find ? opt.find("GameObject", dstId) : nullptr;
			if (srcGo && dstGo)
				e += "    ObjectMap = " + objectName(srcGo->instanceName()) + " " + objectName(dstGo->instanceName()) + "\n";
		}
		behaviors += e + "  End\n";
		return true;
	}

	// 3. LureObjectsUpdate (RAU 0x007FA1C0 / 0x007FA460 / 0x007F9150)
	if (m.isType("LureObjectsUpdate"))
	{
		std::string e = "  Behavior = RA3LureObjectsUpdate ModuleTag_RA3Lure_" + tagSuf + "\n";
		e += "    LureObjectLinkID = " + std::to_string(m.getInt("LureObjectLinkID", 0)) + "\n";
		e += "    GuardRadiusMaxSqr = " + num(m.getFloat("GuardRadiusMaxSqr", 40000.0f)) + "\n";
		e += "    GuardAttackRange = " + num(m.getFloat("GuardAttackRange", 175.0f)) + "\n";
		e += "    UpdateRate = " + std::to_string(std::max(1, m.getInt("UpdateRate", 4))) + "\n";
		const std::string gs = flagNames(m.getFlags("GuardStatus", ObjectStatusWords), ObjectStatusNames);
		if (!gs.empty())
			e += "    GuardStatus = " + gs + "\n";
		const uint32_t mkId = refId(m, "GuardMarkerObjectRef", "GameObject");
		if (const Asset *mkGo = mkId && opt.find ? opt.find("GameObject", mkId) : nullptr)
			e += "    GuardMarkerObjectRef = " + objectName(mkGo->instanceName()) + "\n";
		for (const TokenObject &goff : m.list("GuardOffset"))
			e += "    GuardOffset = X:" + num(goff.getFloat("x")) + " Y:" + num(goff.getFloat("y")) + " Z:" + num(goff.getFloat("z")) + "\n";
		behaviors += e + "  End\n";
		return true;
	}

	// 4. AddObjectsToLureUpdateSpecialPower (RAU 0x007FA760)
	if (m.isType("AddObjectsToLureUpdateSpecialPower"))
	{
		const uint32_t spId = refId(m, "SpecialPowerTemplate", "SpecialPowerTemplate");
		if (!spId)
			return false;
		std::string e = "  Behavior = RA3AddToLureSpecialPower ModuleTag_RA3AddLure_" + tagSuf + "\n";
		e += "    SpecialPowerTemplate = " + specialPower(spId) + "\n";
		e += "    LureObjectLinkID = " + std::to_string(m.getInt("LureObjectLinkID", 0)) + "\n";
		e += "    Radius = " + num(m.getFloat("Radius", 100.0f)) + "\n";
		if (m.getBool("StartsPaused", false))
			e += "    StartsPaused = Yes\n";
		if (m.getBool("AvailableAtStart", true))
			e += "    StartsReady = Yes\n";
		const uint32_t filterId = refId(m, "CanAffectObjectFilter", "ObjectFilterAsset");
		if (const Asset *fa = filterId && opt.find ? opt.find("ObjectFilterAsset", filterId) : ref(m, "CanAffectObjectFilter", "ObjectFilterAsset"))
		{
			const std::string f = objectFilterAsset(*fa);
			if (!f.empty())
				e += "    Filter = " + f + "\n";
		}
		else
		{
			const TokenObject f = m.object("ObjectFilter");
			if (f.valid())
				e += "    Filter = " + objectFilter(f) + "\n";
		}
		if (const Asset *o = ref(m, "OCL", "ObjectCreationList"))
		{
			bool atTgt = false;
			const std::string list = ocl(*o, atTgt);
			if (!list.empty())
				e += "    OCL = " + list + "\n";
		}
		behaviors += e + "  End\n";
		return true;
	}

	// 5. ReactionFXOnDamage (RAU 0x007AAF80 / 0x007AB070 / 0x006E6630)
	if (m.isType("ReactionFXOnDamage"))
	{
		std::string e = "  Behavior = RA3ReactionFXOnDamage ModuleTag_RA3ReactionFX_" + tagSuf + "\n";
		auto emitTriggers = [&](const char *listName, const char *iniKey) {
			for (const TokenObject &tr : m.list(listName))
			{
				const float thr = tr.getFloat("PercentDamagedThreshold", 0.0f);
				const int cdFrames = (int)(tr.getFloat("TimeBetweenTriggers", 0.0f) * 15.0f) * (LOGICFRAMES_PER_SECOND / 15);
				const int rst = tr.getBool("ResetTimerWhenTimerBlocks", false) ? 1 : 0;
				const std::string voice = nameOrHash(tr, "NameOfVoiceToPlay");
				const Asset *snd = tr.getRef("SoundToPlay");
				const TokenObject sf = tr.object("SourceFilter");
				e += std::string("    ") + iniKey + " = " + num(thr) + " " + std::to_string(std::max(0, cdFrames)) + " " +
				     std::to_string(rst) + " " + (voice.empty() ? "-" : voice) + " " +
				     (snd ? std::string(snd->instanceName()) : std::string("-")) + " " +
				     (sf.valid() ? objectFilter(sf) : std::string("ALL")) + "\n";
			}
		};
		emitTriggers("DamageReactionFXTrigger", "DamageTrigger");
		emitTriggers("HealingReactionFXTrigger", "HealingTrigger");
		behaviors += e + "  End\n";
		return true;
	}

	// 6. ArmorUpgrade (RAU 0x007B17F0)
	if (m.isType("ArmorUpgrade"))
	{
		const std::string mux = upgradeMux(m);
		if (mux.empty())
			return true;
		const char *asFlag = enumName(ArmorSetNames, m.getInt("ArmorSetFlag", -1));
		std::string e = "  Behavior = ArmorUpgrade ModuleTag_RA3ArmorUpgrade_" + tagSuf + "\n" + mux;
		if (asFlag && strcmp(asFlag, "INVALID") != 0)
			e += std::string("    ArmorSetFlag = ") + asFlag + "\n";
		if (m.getBool("KillArmorUpgrade", false))
			e += "    KillArmorUpgrade = Yes\n";
		if (m.getBool("IgnoreArmorUpgrade", false))
			e += "    IgnoreArmorUpgrade = Yes\n";
		behaviors += e + "  End\n";
		return true;
	}

	// 7. GateOpenAndCloseBehavior (RAU 0x006F3330 / 0x00776920 / 0x007407D0)
	if (m.isType("GateOpenAndCloseBehavior"))
	{
		std::string e = "  Behavior = RA3GateOpenAndCloseBehavior ModuleTag_RA3Gate_" + tagSuf + "\n";
		e += "    ResetFrames = " + std::to_string(std::max(1, m.getInt("ResetFrames", 30))) + "\n";
		e += "    PercentOpenForPathing = " + num(m.getFloat("PercentOpenForPathing", 50.0f)) + "\n";
		e += std::string("    OpenByDefault = ") + (m.getBool("OpenByDefault", false) ? "Yes" : "No") + "\n";
		e += std::string("    RepelCollidingUnits = ") + (m.getBool("RepelCollidingUnits", true) ? "Yes" : "No") + "\n";
		for (const char *sndField : {"SoundOpeningGateLoop", "SoundClosingGateLoop", "SoundFinishedOpeningGate", "SoundFinishedClosingGate"})
			if (const Asset *snd = m.getRef(sndField))
				e += std::string("    ") + sndField + " = " + snd->instanceName() + "\n";
		behaviors += e + "  End\n";
		return true;
	}

	// 8. DamageDynamicsCollide / AudioDynamicsCollide / EnableDynamicsCollide
	if (m.isType("DamageDynamicsCollide") || m.isType("AudioDynamicsCollide") || m.isType("EnableDynamicsCollide"))
	{
		std::string e = "  Behavior = RA3DynamicsCollideBehavior ModuleTag_RA3DynCollide_" + tagSuf + "\n";
		if (m.isType("DamageDynamicsCollide"))
		{
			e += "    HasDamage = Yes\n";
			e += "    MaxMagnitude = " + num(m.getFloat("MaxMagnitude", 200.0f)) + "\n";
			const TokenObject dn = m.object("DamageNugget");
			if (dn.valid())
			{
				e += "    DamageAmount = " + num(dn.getFloat("Damage", 0.0f)) + "\n";
				e += "    DamageRadius = " + num(dn.getFloat("Radius", 0.0f)) + "\n";
				const std::string dt = engineDamageNames(enumName(DamageTypeNames, dn.getInt("DamageType", 0)) ? enumName(DamageTypeNames, dn.getInt("DamageType", 0)) : "");
				if (!dt.empty())
					e += "    DamageType = " + dt + "\n";
				if (const char *dth = engineDeath(enumName(DeathTypeNames, dn.getInt("DeathType", 1))))
					e += std::string("    DeathType = ") + dth + "\n";
				if (dn.getBool("KillSelf", false))
					e += "    KillSelfOnImpact = Yes\n";
				const std::string flt = nuggetFilter(dn);
				if (!flt.empty())
					e += "    DamageFilter = " + flt + "\n";
			}
		}
		else if (m.isType("AudioDynamicsCollide"))
		{
			e += "    HasAudio = Yes\n";
			e += "    MinimumImpactVelocity = " + num(m.getFloat("MinimumImpactVelocity", 5.0f)) + "\n";
			for (const TokenObject &ms : m.list("MagnitudeSoundSelector"))
			{
				if (const Asset *snd = ms.getRef("Sound"))
					e += "    SoundBand = " + num(ms.getFloat("MinMagnitudeSqr", 0.0f)) + " " +
					     num(ms.getFloat("MaxMagnitudeSqr", 1e12f)) + " " + snd->instanceName() + "\n";
			}
		}
		else
		{
			e += "    EnableDynamicsOnCollide = Yes\n";
			e += "    Weight = " + num(m.getFloat("Weight", 100.0f)) + "\n";
		}
		behaviors += e + "  End\n";
		return true;
	}

	// 9. CrateCollide family (9 modules: CrateCollide, HealCrateCollide, MoneyCrateCollide, VeterancyCrateCollide,
	//    UnitCrateCollide, SalvageCrateCollide, AttributeCrateCollide, RandomCrateCollide, SpawnCrateUpdate)
	if (m.isType("HealCrateCollide") || m.isType("MoneyCrateCollide") || m.isType("VeterancyCrateCollide") ||
	    m.isType("UnitCrateCollide") || m.isType("SalvageCrateCollide") || m.isType("AttributeCrateCollide") ||
	    m.isType("RandomCrateCollide") || m.isType("CrateCollide"))
	{
		auto emitCrateBase = [&](std::string &out) {
			auto emitKinds = [&](const char *field, const char *iniKey) {
				const std::vector<uint32_t> bits = m.getFlags(field, KindOfWords);
				std::string ks;
				for (const EnumName *en = KindOfNames; en->name; ++en)
					if (flagSet(bits, en->value))
					{
						const char *kn = !strcmp(en->name, "FS_AIR_FIELD") ? "FS_AIRFIELD" : !strcmp(en->name, "NEUTRAL_TECH") ? "TECH_BUILDING" : en->name;
						if (!opt.knowsKindOf || opt.knowsKindOf(kn))
							ks += (ks.empty() ? "" : " ") + std::string(kn);
					}
				if (!ks.empty())
					out += std::string("    ") + iniKey + " = " + ks + "\n";
			};
			emitKinds("KindOf", "RequiredKindOf");
			emitKinds("KindOfNot", "ForbiddenKindOf");
			if (m.getBool("IsForbidOwnerPlayer", false))
				out += "    ForbidOwnerPlayer = Yes\n";
			if (m.getBool("IsBuildingPickup", false))
				out += "    BuildingPickup = Yes\n";
			if (m.getBool("IsHumanOnlyPickup", false) || m.getBool("IsHumanOnlyPickupInSinglePlayerCampaign", false))
				out += "    HumanOnly = Yes\n";
			if (const Asset *fx = ref(m, "ExecuteFX", "FXList"))
				out += "    ExecuteFX = " + fxList(*fx) + "\n";
			if (const Asset *snd = m.getRef("ExecuteAudioEvent"))
				out += std::string("    ExecuteAudioEvent = ") + snd->instanceName() + "\n";
			if (!m.getBool("KillOnPickup", true))
				out += "    KillOnPickup = No\n";
		};

		if (m.isType("HealCrateCollide"))
		{
			std::string e = "  Behavior = HealCrateCollide ModuleTag_RA3HealCrate_" + tagSuf + "\n";
			emitCrateBase(e);
			e += "    Range = " + num(m.getFloat("Range", 0.0f)) + "\n";
			const TokenObject f = m.object("ObjectFilter");
			if (f.valid())
				e += "    Filter = " + objectFilter(f) + "\n";
			behaviors += e + "  End\n";
			return true;
		}
		if (m.isType("MoneyCrateCollide"))
		{
			std::string e = "  Behavior = MoneyCrateCollide ModuleTag_RA3MoneyCrate_" + tagSuf + "\n";
			emitCrateBase(e);
			e += "    MoneyProvided = " + std::to_string(m.getU32("MoneyProvided", 1000)) + "\n";
			behaviors += e + "  End\n";
			return true;
		}
		if (m.isType("VeterancyCrateCollide"))
		{
			std::string e = "  Behavior = VeterancyCrateCollide ModuleTag_RA3VetCrate_" + tagSuf + "\n";
			emitCrateBase(e);
			e += "    EffectRange = " + std::to_string(m.getU32("RangeOfEffect", 0)) + "\n";
			e += std::string("    AddsOwnerVeterancy = ") + (m.getBool("AddsOwnerVeterancy", false) ? "Yes" : "No") + "\n";
			e += std::string("    IsPilot = ") + (m.getBool("IsPilot", false) ? "Yes" : "No") + "\n";
			e += "    AffectsUpToLevel = " + std::to_string(m.getInt("AffectsUpToLevel", 9)) + "\n";
			behaviors += e + "  End\n";
			return true;
		}
		if (m.isType("UnitCrateCollide"))
		{
			std::string e = "  Behavior = UnitCrateCollide ModuleTag_RA3UnitCrate_" + tagSuf + "\n";
			emitCrateBase(e);
			e += "    UnitCount = " + std::to_string(m.getU32("UnitCount", 1)) + "\n";
			const uint32_t utId = refId(m, "UnitType", "GameObject");
			if (const Asset *utGo = utId && opt.find ? opt.find("GameObject", utId) : nullptr)
				e += "    UnitName = " + objectName(utGo->instanceName()) + "\n";
			behaviors += e + "  End\n";
			return true;
		}
		if (m.isType("SalvageCrateCollide"))
		{
			std::string e = "  Behavior = SalvageCrateCollide ModuleTag_RA3SalvageCrate_" + tagSuf + "\n";
			emitCrateBase(e);
			e += "    WeaponChance = 0%\n";
			e += "    LevelChance = " + std::to_string(m.getInt("LevelUpChance", 0)) + "%\n";
			e += "    MoneyChance = " + std::to_string(m.getInt("ResourceChance", 100)) + "%\n";
			e += "    MinMoney = " + std::to_string(m.getInt("MinimumResource", 1000)) + "\n";
			e += "    MaxMoney = " + std::to_string(m.getInt("MaximumResource", 1000)) + "\n";
			e += "    LevelUpRadius = " + num(m.getFloat("LevelUpRadius", 0.0f)) + "\n";
			e += std::string("    AllowAIPickup = ") + (m.getBool("AllowAIPickup", true) ? "Yes" : "No") + "\n";
			e += "    RA3AnyUnitPickup = Yes\n";
			behaviors += e + "  End\n";
			return true;
		}
		if (m.isType("AttributeCrateCollide"))
		{
			std::string e = "  Behavior = RA3AttributeCrateCollide ModuleTag_RA3AttrCrate_" + tagSuf + "\n";
			emitCrateBase(e);
			e += "    Mode = 1\n";
			if (const Asset *am = ref(m, "AttributeModifier", "AttributeModifier"))
				appendTaggedModifier(e, "    AttributeModifier = ", am, 0, "\n");
			if (m.getBool("ApplyToSelf", false))
				e += "    ApplyToSelf = Yes\n";
			behaviors += e + "  End\n";
			return true;
		}
		if (m.isType("RandomCrateCollide"))
		{
			std::string e = "  Behavior = RA3AttributeCrateCollide ModuleTag_RA3RandomCrate_" + tagSuf + "\n";
			emitCrateBase(e);
			e += "    Mode = 2\n";
			e += std::string("    AllowAIPickup = ") + (m.getBool("AllowAIPickup", true) ? "Yes" : "No") + "\n";
			for (const char *ch : {"AttributeCrateChance", "UnitCrateChance", "BombCrateChance", "HealCrateChance",
			                       "MoneyCrateChance", "ShroudCrateChance", "VeterancyCrateChance"})
				e += std::string("    ") + ch + " = " + num(m.getFloat(ch, 0.0f)) + "\n";
			e += "    RandomTemplates = " + objectName("AttributeCrate") + " " + objectName("UnitCrate") + " " +
			     objectName("BombCrate") + " " + objectName("HealCrate") + " " + objectName("MoneyCrate") + " " +
			     objectName("ShroudCrate") + " " + objectName("VeterancyCrate") + "\n";
			behaviors += e + "  End\n";
			return true;
		}
		// Base CrateCollide (ShroudCrate vs BombCrate)
		const bool isShroud = t.getString("id").find("Shroud") != std::string::npos;
		if (isShroud)
		{
			std::string e = "  Behavior = ShroudCrateCollide ModuleTag_RA3ShroudCrate_" + tagSuf + "\n";
			emitCrateBase(e);
			behaviors += e + "  End\n";
			return true;
		}
		std::string e = "  Behavior = RA3AttributeCrateCollide ModuleTag_RA3BaseCrate_" + tagSuf + "\n";
		emitCrateBase(e);
		e += "    Mode = 0\n";
		behaviors += e + "  End\n";
		return true;
	}

	// 10. SpawnCrateUpdate (RAU 0x00784600)
	if (m.isType("SpawnCrateUpdate"))
	{
		std::string e = "  Behavior = RA3SpawnCrateUpdate ModuleTag_RA3SpawnCrate_" + tagSuf + "\n";
		e += "    MaxCrates = " + std::to_string(m.getInt("MaxCrates", 10)) + "\n";
		e += "    CreateFrequency = " + num(roundf(m.getFloat("CreateFrequency", 3.0f) * 1000.0f)) + "\n";
		e += "    CrateLifetime = " + num(roundf(m.getFloat("CrateLifetime", 120.0f) * 1000.0f)) + "\n";
		e += "    MapExclusionMargin = " + num(m.getFloat("MapExclusionMargin", 50.0f)) + "\n";
		e += "    BlockingUnitRange = " + num(m.getFloat("BlockingUnitRange", 100.0f)) + "\n";
		e += "    BlockingStartPositionRange = " + num(m.getFloat("BlockingStartPositionRange", 200.0f)) + "\n";
		if (flagSet(m.getFlags("Flags", 1), 0))
			e += "    DeleteExpiredCrates = Yes\n";
		std::string crates;
		for (uint32_t off : m.valueList("CrateList"))
			if (const Asset *cgo = opt.find ? opt.find("GameObject", m.u32At(off)) : nullptr)
				crates += (crates.empty() ? "" : " ") + objectName(cgo->instanceName());
		if (!crates.empty())
			e += "    CrateList = " + crates + "\n";
		const TokenObject bf = m.object("BlockingUnits");
		if (bf.valid())
			e += "    BlockingFilter = " + objectFilter(bf) + "\n";
		behaviors += e + "  End\n";
		return true;
	}

	// 11. DistributeEnergyToAlliesBehavior (RAU 0x007C18C0)
	if (m.isType("DistributeEnergyToAlliesBehavior"))
	{
		std::string e = "  Behavior = RA3DistributeEnergyBehavior ModuleTag_RA3DistEnergy_" + tagSuf + "\n";
		e += "    ComradePercentage = " + num(m.getNumber("ComradePercentage", 1.0f) * 100.0f) + "%\n";
		behaviors += e + "  End\n";
		return true;
	}

	// 12. EnergyDisablingBehavior (RAU 0x006F2700)
	if (m.isType("EnergyDisablingBehavior"))
	{
		behaviors += "  Behavior = RA3EnergyDisablingBehavior ModuleTag_RA3EnergyDisable_" + tagSuf + "\n  End\n";
		return true;
	}

	// 13. SelectiveVisibilityBehavior (RAU 0x00730750)
	if (m.isType("SelectiveVisibilityBehavior"))
	{
		const std::vector<uint32_t> mask = m.getFlags("AllowedPlayers", 1);
		std::string e = "  Behavior = RA3SelectiveVisibilityBehavior ModuleTag_RA3SelVis_" + tagSuf + "\n";
		e += "    AllowedMask = " + std::to_string(mask.empty() ? 0xFFFFFFFFu : mask[0]) + "\n";
		e += "    UpdateRate = " + num(roundf(m.getFloat("UpdateRate", 0.5f) * 1000.0f)) + "\n";
		behaviors += e + "  End\n";
		return true;
	}

	// 14. UnitVisionBehavior (RAU 0x007435B0)
	if (m.isType("UnitVisionBehavior"))
	{
		std::string e = "  Behavior = RA3UnitVisionBehavior ModuleTag_RA3UnitVision_" + tagSuf + "\n";
		e += "    UpdateRate = " + num(roundf(m.getFloat("UpdateRate", 0.5f) * 1000.0f)) + "\n";
		behaviors += e + "  End\n";
		return true;
	}

	// 15. AudioLoopUpgrade (RAU 0x006EB1C0)
	if (m.isType("AudioLoopUpgrade"))
	{
		const std::string mux = upgradeMux(m);
		if (mux.empty())
			return true;
		std::string e = "  Behavior = RA3AudioLoopUpgrade ModuleTag_RA3AudioUpgrade_" + tagSuf + "\n" + mux;
		if (const Asset *snd = m.getRef("SoundToPlay"))
			e += std::string("    SoundToPlay = ") + snd->instanceName() + "\n";
		if (m.getFloat("KillAfterMS") > 0.0f)
			e += "    KillAfterMS = " + std::to_string((uint32_t)m.getFloat("KillAfterMS")) + "\n";
		e += std::string("    KillOnDeath = ") + (m.getBool("KillOnDeath", true) ? "Yes" : "No") + "\n";
		behaviors += e + "  End\n";
		return true;
	}

	// 16. ActivateSpecialPowerOnCreate (RAU 0x007200D0)
	if (m.isType("ActivateSpecialPowerOnCreate"))
	{
		const uint32_t spId = refId(m, "SpecialPowerTemplate", "SpecialPowerTemplate");
		if (spId)
		{
			std::string e = "  Behavior = RA3ActivatePowerOnCreate ModuleTag_RA3ActOnCreate_" + tagSuf + "\n";
			e += "    SpecialPowerTemplate = " + specialPower(spId) + "\n";
			behaviors += e + "  End\n";
		}
		return true;
	}

	// 17. ToppleUpdate (RAU 0x007F1930 / 0x007F6590; gated on GGC_RAU_TOPPLE_OLD != 1)
	if (m.isType("ToppleUpdate") && !(GGC_LOGIC_ENV("GGC_RAU_TOPPLE_OLD") && GGC_LOGIC_ENV("GGC_RAU_TOPPLE_OLD")[0] == '1'))
	{
		std::string e = "  Behavior = ToppleUpdate ModuleTag_RA3Topple_" + tagSuf + "\n";
		if (const Asset *tfx = ref(m, "ToppleFX", "FXList"))
			e += "    ToppleFX = " + fxList(*tfx) + "\n";
		if (const Asset *bfx = ref(m, "BounceFX", "FXList"))
			e += "    BounceFX = " + fxList(*bfx) + "\n";
		const uint32_t stumpId = refId(m, "StumpId", "GameObject");
		if (const Asset *sgo = stumpId && opt.find ? opt.find("GameObject", stumpId) : nullptr)
			e += "    StumpName = " + objectName(sgo->instanceName()) + "\n";
		e += "    InitialVelocityPercent = " + num(m.getNumber("InitialVelocityPercent", 0.07f) * 100.0f) + "%\n";
		e += "    InitialAccelPercent = " + num(m.getNumber("InitialAccelPercent", 0.01f) * 100.0f) + "%\n";
		e += "    BounceVelocityPercent = " + num(m.getNumber("BounceVelocityPercent", 0.3f) * 100.0f) + "%\n";
		e += std::string("    KillWhenToppled = ") + (m.getBool("KillWhenToppled", true) ? "Yes" : "No") + "\n";
		e += std::string("    KillWhenStartToppled = ") + (m.getBool("KillWhenStartToppled", false) ? "Yes" : "No") + "\n";
		e += std::string("    KillStumpWhenToppled = ") + (m.getBool("KillStumpWhenToppled", false) ? "Yes" : "No") + "\n";
		e += std::string("    ToppleLeftOrRightOnly = ") + (m.getBool("ToppleLeftOrRightOnly", false) ? "Yes" : "No") + "\n";
		e += std::string("    ReorientToppledRubble = ") + (m.getBool("ReorientToppledRubble", false) ? "Yes" : "No") + "\n";
		behaviors += e + "  End\n";
		return true;
	}

	// 18. Engine-intrinsic or subsystem-handled <Behaviors> modules (already instantiated on Object, UI, Script, or AI subsystem)
	if (m.isType("ObjectSMCHelper") || m.isType("ObjectDefectionHelper") || m.isType("DynamicsUpdate") ||
	    m.isType("PlayerPowerManager") || m.isType("LUAEventList") || m.isType("BuildingBehavior") ||
	    m.isType("SubStructureBehavior") || m.isType("SubStructureStorageBehavior") || m.isType("ProductionUpdateInfo") ||
	    m.isType("EmotionTrackerUpdate") || m.isType("TrackDamage") || m.isType("TrackIncomingWeaponFireBehavior") ||
	    m.isType("CaptureSpecialAbilityUpdate") || m.isType("InvisibilityBehavior"))
	{
		return true;
	}

	return false;
}

#if defined(_MSC_VER)
__declspec(noinline)
#endif
void Importer::ra3EmitNativeWeaponSlots(std::string &outLines, std::string &ra3TurretLater, std::set<std::string> &turretSlotWeapons,
	std::vector<std::pair<std::string, std::string>> &hardpointAt, const std::vector<TokenObject> &weaponSetUpdates,
	int maxEngineSlots, bool slotChoice, bool recordAllTurretNotes)
{
	static const char *const SLOTS[] = {
		"PRIMARY", "SECONDARY", "TERTIARY",
		"RA3_SLOT4", "RA3_SLOT5", "RA3_SLOT6", "RA3_SLOT7", "RA3_SLOT8",
		"RA3_SLOT9", "RA3_SLOT10", "RA3_SLOT11", "RA3_SLOT12"
	};
	const bool checkCombined = structuredGame(currentGame());
	int slotOrdinal = 0;
	int firstTurretId = -1;
	for (const TokenObject &m : weaponSetUpdates)
	{
		for (const char *slotKind : {"WeaponSlotTurret", "WeaponSlotHardpoint", "WeaponSlotHierarchicalTurret"})
		{
			for (const TokenObject &slot : m.list(slotKind))
			{
				const bool isTurret = strcmp(slotKind, "WeaponSlotHardpoint") != 0;
				const uint32_t slotId = slot.getU32("ID");
				const bool interleaved = slot.getBool("AllowInterleavedFiring");
				const int criteria = slot.getInt("WeaponChoiceCriteria");
				std::vector<std::string> entryLines;
				std::vector<std::string> slotWeaponNames;

				for (const TokenObject &w : slot.list("Weapon"))
				{
					const Asset *wt = ref(w, "Template", "WeaponTemplate");
					if (!wt)
						continue;
					const std::string wName = weapon(*wt);
					const uint32_t upgId = refId(w, "Upgrade", "UpgradeTemplate");
					const std::string upgName = upgId ? upgrade(upgId) : std::string("-");
					const std::vector<uint32_t> need = w.getFlags("ObjectStatus", ObjectStatusWords);
					const std::vector<uint32_t> forbid = w.getFlags("ForbiddenObjectStatus", ObjectStatusWords);
					bool impossible = false;
					std::string conds;
					for (int b = 0; b < (int)(ObjectStatusWords * 32); ++b)
					{
						if (flagSet(need, b))
						{
							const char *nm = enumName(ObjectStatusNames, b);
							if (!nm)
							{
								impossible = true;
								break;
							}
							conds += std::string(" +") + nm;
						}
					}
					if (impossible)
						continue;
					for (int b = 0; b < (int)(ObjectStatusWords * 32); ++b)
					{
						if (flagSet(forbid, b))
						{
							if (const char *nm = enumName(ObjectStatusNames, b))
								conds += std::string(" -") + nm;
						}
					}
					const int ordering = w.getInt("Ordering");
					entryLines.push_back("  RA3WeaponSlotEntry = " + std::to_string(ordering) + " " + wName + " " + upgName + conds + "\n");
					slotWeaponNames.push_back(wName);
				}

				if (entryLines.empty())
					continue;

				outLines += "  RA3WeaponSlot = " + std::to_string(slotId) + (isTurret ? " TURRET " : " HARDPOINT ") +
				            (interleaved ? "1 " : "0 ") + std::to_string(criteria) + " " + std::to_string(maxEngineSlots) +
				            (slotChoice ? " 1 " : " 0 ") + (checkCombined ? "1\n" : "0\n");
				for (const std::string &el : entryLines)
					outLines += el;

				if (recordAllTurretNotes)
				{
					if (isTurret && firstTurretId < 0)
					{
						firstTurretId = (int)slotId;
						ra3TurretLater += "F " + std::to_string(slotId) + "\n";
					}
					const int approxIdx = std::min(slotOrdinal, maxEngineSlots - 1);
					for (const std::string &wName : slotWeaponNames)
					{
						if (isTurret)
						{
							turretSlotWeapons.insert(wName);
							ra3TurretLater += "T " + std::to_string(slotId) + " " + SLOTS[approxIdx] + " " + wName + "\n";
							if ((int)slotId == firstTurretId && maxEngineSlots > 1)
								ra3TurretLater += "T " + std::to_string(slotId) + " " + SLOTS[1] + " " + wName + "\n";
						}
						else
						{
							for (int sIdx = 0; sIdx < maxEngineSlots; ++sIdx)
								hardpointAt.push_back(std::make_pair(wName, std::string(SLOTS[sIdx])));
						}
					}
				}
				++slotOrdinal;
			}
		}
	}
}

} // namespace Sage
