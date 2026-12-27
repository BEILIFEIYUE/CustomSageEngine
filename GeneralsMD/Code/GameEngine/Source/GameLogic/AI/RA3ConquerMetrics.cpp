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

// RA3ConquerMetrics.cpp -- see RA3ConquerMetrics.h. The addresses are Red Alert 3 1.12's (E2: read in its machine code, Hex-Rays loses the
// floating point here).
// ---------------------------------------------------------------------------

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameLogic/RA3ConquerMetrics.h"

#include "Common/SageAssetManager.h"
#include "Common/SageEnums.h"
#include "Common/SageGame.h"
#include "Common/SageTokenized.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/RA3AIData.h"
#include "GameLogic/RA3ArmorTemplate.h"
#include "GameLogic/RA3LocomotorTemplate.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Weapon/RA3WeaponEffectNugget.h"
#include "GameLogic/RA3Weapon/RA3WeaponTemplate.h"
#include "GameLogic/Weapon.h"

#include <cfloat>
#include <cmath>
#include <unordered_map>
#include <vector>

const Real RA3ConquerMetrics::CANNOT_KILL = 10000.0f;

namespace
{

/// WeaponAntiBitFlags, by the data's numbers
enum AntiBits
{
	ANTI_GROUND = 1 << 0,
	ANTI_WATER = 1 << 1,
	ANTI_SUBMERGED = 1 << 2,
	ANTI_STRUCTURE = 1 << 3,
	ANTI_PROJECTILE = 1 << 4,
	ANTI_SMALL_MISSILE = 1 << 5,
	ANTI_AIRBORNE_VEHICLE = 1 << 6,
	ANTI_AIRBORNE_INFANTRY = 1 << 7,
	ANTI_BALLISTIC_MISSILE = 1 << 8,
	ANTI_MINE = 1 << 9,
	ANTI_INFANTRY = 1 << 12,
	ANTI_VEHICLE = 1 << 13,
	ANTI_ALL = 0x3FFF
};

/// the surfaces the original asks of a kind's locomotors (7E37A0, 7E37D0, 7E3800)
const UnsignedInt SURFACE_LAND = 1u << 0;
const UnsignedInt SURFACE_SEA = (1u << 1) | (1u << 7);	// WATER, DEEP_WATER
const UnsignedInt SURFACE_SKY = 1u << 3;

const Int DAMAGE_TYPE_UNDEFINED = RA3_DAMAGE_UNDEFINED;

/// a second of the original's logic
const Real ORIGINAL_FRAMES = 15.0f;

UnsignedInt oneWord(const std::vector<uint32_t> &words)
{
	return words.empty() ? 0u : words[0];
}

UnsignedInt antiBits(const Sage::TokenObject &o, const char *field)
{
	return oneWord(o.getFlags(field, Sage::WeaponAntiWords));
}

const Sage::Asset *assetOf(const char *type, const char *dataName)
{
	SageAssetManager *mgr = SageAssetManager::active();
	const Sage::Asset *a = mgr ? mgr->find(type, dataName) : nullptr;
	if (!a)
		return nullptr;
	// (the newest of its streams: a patch's)
	const Sage::Asset *latest = mgr->database().find(a->typeId, a->instanceId);
	return latest && mgr->database().ensureData(latest) && latest->data ? latest : nullptr;
}

/// the data's name of a weapon: a weapon has its game's prefix even where the objects have none (dataObjectName leaves it then).
/// GGC_RA3_AI_WEAPON_DATA_OLD=1: with it, so that no weapon's data was found and none could hurt anything
std::string dataWeaponName(const WeaponTemplate *weapon)
{
	const char *name = weapon->getName().str(), *old = GGC_LOGIC_ENV("GGC_RA3_AI_WEAPON_DATA_OLD");
	return old != nullptr && old[0] == '1' ? Sage::dataObjectName(name) : std::string(Sage::stripDefinitionPrefix(name));
}

const Sage::Asset *referenced(const Sage::TokenObject &o, const char *field, const char *type)
{
	if (const Sage::Asset *a = o.getRef(field))
		return a;
	SageAssetManager *mgr = SageAssetManager::active();
	const UnsignedInt id = o.getU32(field);
	return id != 0 && mgr ? mgr->find(Sage::hash(type), id) : nullptr;
}

const RA3WeaponTemplate *weaponOf(const Sage::Asset *asset)
{
	if (!asset || !TheWeaponStore)
		return nullptr;
	AsciiString name;
	name.format("%s%s", Sage::definitionPrefix().c_str(), asset->instanceName());
	return RA3WeaponTemplate::cast(TheWeaponStore->findWeaponTemplate(name));
}

Bool anySet(const std::vector<uint32_t> &words)
{
	for (uint32_t w : words)
		if (w != 0)
			return TRUE;
	return FALSE;
}

/// (7E3720) the surfaces of all the locomotors of all the kind's locomotor sets
UnsignedInt surfacesOf(const ThingTemplate *kind)
{
	UnsignedInt all = 0;
	const RA3AIUpdateModuleData *ai =
		dynamic_cast<const RA3AIUpdateModuleData *>(const_cast<ThingTemplate *>(kind)->friend_getAIModuleInfo());
	if (ai)
		for (const auto &set : ai->m_ra3LocomotorSets)
			for (const RA3LocomotorSetTemplateEntry &e : set.second)
				if (e.m_template)
					all |= e.m_template->getRA3Surfaces();
	return all;
}

/// (711910) what a weapon must be against to be against one of that kind, by its KindOf and its locomotors
UnsignedInt classesOf(const ThingTemplate *kind, UnsignedInt surfaces)
{
	const RA3GameObjectTemplate &t = RA3GameObjectTemplate::of(kind);
	static const Int mine = RA3GameObjectTemplate::kindOfBit("MINE");
	static const Int smallMissile = RA3GameObjectTemplate::kindOfBit("SMALL_MISSILE");
	static const Int ballistic = RA3GameObjectTemplate::kindOfBit("BALLISTIC_MISSILE");
	static const Int projectile = RA3GameObjectTemplate::kindOfBit("PROJECTILE");
	static const Int structure = RA3GameObjectTemplate::kindOfBit("STRUCTURE");
	static const Int infantry = RA3GameObjectTemplate::kindOfBit("INFANTRY");
	static const Int vehicle = RA3GameObjectTemplate::kindOfBit("VEHICLE");
	static const Int submarine = RA3GameObjectTemplate::kindOfBit("SUBMARINE");
	if (t.hasKindOfBit(mine))
		return ANTI_MINE | ANTI_GROUND;
	if (t.hasKindOfBit(smallMissile))
		return ANTI_SMALL_MISSILE;
	if (t.hasKindOfBit(ballistic))
		return ANTI_BALLISTIC_MISSILE;
	if (t.hasKindOfBit(projectile))
		return ANTI_PROJECTILE;
	if (t.hasKindOfBit(structure))
		return ANTI_STRUCTURE;
	const Bool isInfantry = t.hasKindOfBit(infantry), isVehicle = t.hasKindOfBit(vehicle);
	UnsignedInt out = 0;
	if (surfaces & SURFACE_LAND)
		out |= ANTI_GROUND;
	if (surfaces & SURFACE_SEA)
		out |= ANTI_WATER;
	if (surfaces & SURFACE_SKY)
		out |= (isInfantry ? ANTI_AIRBORNE_INFANTRY : 0) | (isVehicle ? ANTI_AIRBORNE_VEHICLE : 0);
	if (t.hasKindOfBit(submarine))
		out |= ANTI_SUBMERGED;
	if (isInfantry)
		out |= ANTI_INFANTRY;
	if (isVehicle)
		out |= ANTI_VEHICLE;
	return out;
}

/// one moves on land alone and the other on the sea alone (neither flies)
Bool apart(UnsignedInt a, UnsignedInt b)
{
	if ((a | b) & SURFACE_SKY)
		return FALSE;
	const Bool aLand = (a & SURFACE_LAND) != 0, aSea = (a & SURFACE_SEA) != 0;
	const Bool bLand = (b & SURFACE_LAND) != 0, bSea = (b & SURFACE_SEA) != 0;
	return (aLand && !aSea && bSea && !bLand) || (aSea && !aLand && bLand && !bSea);
}

} // namespace

//-------------------------------------------------------------------------------------------------
/** what the estimate reads of a weapon's data, once */
//-------------------------------------------------------------------------------------------------
struct RA3ConquerMetrics::WeaponData
{
	const RA3WeaponTemplate *weapon = nullptr;
	const RA3WeaponTemplate *countsAs = nullptr;	///< (+252 -> +4) WeaponAiHintInfo's UseAsWarheadForDamageCalculations
	UnsignedInt against = 0;						///< (+208) RequiredAntiMask
	UnsignedInt neverAgainst = 0;					///< (+212) ForbiddenAntiMask
	Real shotsPerSecond = 1.0f;
	Bool longLockOn = FALSE;						///< (+252 -> +9) UseLongLockOnTimeCode
	Hints hints;
};

//-------------------------------------------------------------------------------------------------
/** what the estimate reads of a kind's data, once */
//-------------------------------------------------------------------------------------------------
struct RA3ConquerMetrics::KindData
{
	const ThingTemplate *kind = nullptr;
	Bool hasModules = FALSE;						///< (+468) one without any does no damage
	UnsignedInt surfaces = 0;
	UnsignedInt classes = 0;						///< ConquerMetricsOverrideDefendingAntiMask, else classesOf
	Real health = 0.0f;
	Bool baseDefense = FALSE;						///< KindOf FS_BASE_DEFENSE (64)
	const RA3ArmorTemplate *armor = nullptr;		///< the ArmorSet of no condition
	// SkirmishAIInformation
	Bool dpsGiven = FALSE;							///< (+20) ConquerMetricsOverrideDPS
	Real givenDps = 0.0f;
	Int givenType = DAMAGE_TYPE_UNDEFINED;			///< (+24)
	UnsignedInt givenAgainst = 0;					///< (+28)
	UnsignedInt givenNeverAgainst = 0;				///< (+32)
	Bool hasInformation = FALSE;
	Real versusDefenses = 1.0f;						///< (+40) ConquerMetricsDpsBonusAgainstDefenses
	// its modules
	const ThingTemplate *part = nullptr;			///< CompositeStructureInfoModule: ThingTemplate, Count
	UnsignedInt partCount = 0;
	std::vector<const ThingTemplate *> spawned;		///< SpawnBehavior: SpawnTemplate, SpawnNumberData
	Int spawnedCount = 0;
	std::vector<const RA3WeaponTemplate *> weapons;	///< one of each weapon slot (86FBB0)

	void read(const Sage::TokenObject &object);
private:
	void readInformation(const Sage::TokenObject &information);
	void readBody(const Sage::TokenObject &object);
	void readWeapons(const Sage::TokenObject &weaponSetUpdate);
};

struct RA3ConquerMetrics::Tables
{
	/// (found by their addresses, never gone through)
	struct Pair
	{
		size_t operator()(const std::pair<const ThingTemplate *, const ThingTemplate *> &p) const
		{
			const std::hash<const void *> h;
			return h(p.first) * 31 + h(p.second);
		}
	};
	UnsignedInt generation = 0;
	std::unordered_map<const WeaponTemplate *, WeaponData> weapons;
	std::unordered_map<const ThingTemplate *, KindData> kinds;
	std::unordered_map<const ThingTemplate *, UnsignedInt> numbers;		///< the hash of a kind's name in the data
	std::unordered_map<std::pair<const ThingTemplate *, const ThingTemplate *>, Real, Pair> dps;	///< (+64)
};

RA3ConquerMetrics::Tables &RA3ConquerMetrics::tables()
{
	static Tables t;
	if (t.generation != RA3AI::dataGeneration())	// (a new game: other templates)
	{
		t = Tables();
		t.generation = RA3AI::dataGeneration();
	}
	return t;
}

//-------------------------------------------------------------------------------------------------
void RA3ConquerMetrics::KindData::read(const Sage::TokenObject &object)
{
	surfaces = surfacesOf(kind);
	static const Int defense = RA3GameObjectTemplate::kindOfBit("FS_BASE_DEFENSE");
	baseDefense = RA3GameObjectTemplate::of(kind).hasKindOfBit(defense);
	classes = classesOf(kind, surfaces);
	if (TheRA3ArmorTemplateStore)
		if (const RA3ArmorTemplateSet *set = TheRA3ArmorTemplateStore->findArmorTemplateSet(kind, RA3ArmorSetFlags()))
			armor = set->getArmorTemplate();
	if (!object.valid())
		return;
	readInformation(object.object("SkirmishAIInformation"));
	readBody(object);
	// 869010 takes the first module of each kind
	Bool composite = FALSE, spawner = FALSE, armed = FALSE;
	for (const Sage::TokenObject &m : object.list("Behaviors"))
	{
		hasModules = TRUE;
		if (!composite && m.isType("CompositeStructureInfoModule"))
		{
			composite = TRUE;
			if (const Sage::Asset *a = referenced(m, "ThingTemplate", "GameObject"))
				part = RA3AI::thingOf(a->instanceId);
			partCount = m.getU32("Count");
		}
		else if (!spawner && m.isType("SpawnBehavior"))
		{
			spawner = TRUE;
			for (uint32_t id : m.ids("SpawnTemplate"))
				if (const ThingTemplate *t = RA3AI::thingOf(id))
					spawned.push_back(t);
			spawnedCount = m.getInt("SpawnNumberData");
		}
		else if (!armed && m.isType("WeaponSetUpdate"))
		{
			armed = TRUE;
			readWeapons(m);
		}
	}
}

//-------------------------------------------------------------------------------------------------
void RA3ConquerMetrics::KindData::readInformation(const Sage::TokenObject &information)
{
	if (!information.valid())
		return;
	hasInformation = TRUE;
	if (information.has("ConquerMetricsOverrideDefendingAntiMask"))
		classes = antiBits(information, "ConquerMetricsOverrideDefendingAntiMask");
	dpsGiven = information.has("ConquerMetricsOverrideDPS");
	givenDps = information.getFloat("ConquerMetricsOverrideDPS");
	givenType = information.getInt("ConquerMetricsOverrideDamageType", DAMAGE_TYPE_UNDEFINED);
	givenAgainst = information.has("ConquerMetricsOverrideAntiMask")
		? antiBits(information, "ConquerMetricsOverrideAntiMask") : (ANTI_GROUND | ANTI_WATER);
	givenNeverAgainst = antiBits(information, "ConquerMetricsOverrideForbiddenAntiMask");
	versusDefenses = information.getFloat("ConquerMetricsDpsBonusAgainstDefenses", 1.0f);
}

//-------------------------------------------------------------------------------------------------
/** (86EC56) the health of an ActiveBody, and of a ShieldBody with its shield; any other body counts as none */
//-------------------------------------------------------------------------------------------------
void RA3ConquerMetrics::KindData::readBody(const Sage::TokenObject &object)
{
	Sage::TokenObject body = object.object("Body");
	if (!body.valid() || body.type() == 0)
	{
		const std::vector<Sage::TokenObject> list = object.list("Body");
		if (list.empty())
			return;
		body = list.front();
	}
	if (body.isType("ActiveBody"))
		health = body.getFloat("MaxHealth");
	else if (body.isType("ShieldBody"))
		health = body.getFloat("ShieldAmount") + body.getFloat("MaxHealth");
}

//-------------------------------------------------------------------------------------------------
/** (86FBB0) of each weapon slot the first weapon with ConquerMetricsAlwaysCount, or that needs neither an upgrade nor a status (one it
	is forbidden with does not matter) */
//-------------------------------------------------------------------------------------------------
void RA3ConquerMetrics::KindData::readWeapons(const Sage::TokenObject &weaponSetUpdate)
{
	static const char *const SLOTS[] = {"WeaponSlotHardpoint", "WeaponSlotTurret", "WeaponSlotHierarchicalTurret", "WeaponSlotContained"};
	for (const char *slotKind : SLOTS)
		for (const Sage::TokenObject &slot : weaponSetUpdate.list(slotKind))
			for (const Sage::TokenObject &w : slot.list("Weapon"))
			{
				if (!w.getBool("ConquerMetricsAlwaysCount") &&
				    (w.getU32("Upgrade") != 0 || anySet(w.getFlags("ObjectStatus", Sage::ObjectStatusWords))))
					continue;
				if (const RA3WeaponTemplate *t = weaponOf(referenced(w, "Template", "WeaponTemplate")))
					weapons.push_back(t);
				break;
			}
}

//-------------------------------------------------------------------------------------------------
const RA3ConquerMetrics::KindData &RA3ConquerMetrics::kindData(const ThingTemplate *kind)
{
	std::unordered_map<const ThingTemplate *, KindData> &kinds = tables().kinds;
	auto it = kinds.find(kind);
	if (it != kinds.end())
		return it->second;
	Sage::ScopedGame game(SageAssetManager::gameForEngineName(kind->getName().str()));
	KindData d;
	d.kind = kind;
	const Sage::Asset *a = assetOf("GameObject", Sage::dataObjectName(kind->getName().str()).c_str());
	d.read(a ? Sage::TokenObject::root(*a) : Sage::TokenObject());
	return kinds.emplace(kind, std::move(d)).first->second;
}

//-------------------------------------------------------------------------------------------------
const RA3ConquerMetrics::WeaponData &RA3ConquerMetrics::weaponData(const WeaponTemplate *weapon)
{
	std::unordered_map<const WeaponTemplate *, WeaponData> &weapons = tables().weapons;
	auto it = weapons.find(weapon);
	if (it != weapons.end())
		return it->second;
	WeaponData d;
	d.weapon = RA3WeaponTemplate::cast(weapon);
	Sage::ScopedGame game(SageAssetManager::gameForEngineName(weapon->getName().str()));
	const Sage::Asset *a = assetOf("WeaponTemplate", dataWeaponName(weapon).c_str());
	if (d.weapon && a)
	{
		const Sage::TokenObject t = Sage::TokenObject::root(*a);
		d.against = antiBits(t, "RequiredAntiMask");
		d.neverAgainst = antiBits(t, "ForbiddenAntiMask");
		const Sage::TokenObject hint = t.object("WeaponAiHintInfo");
		if (hint.valid())
		{
			d.countsAs = weaponOf(referenced(hint, "UseAsWarheadForDamageCalculations", "WeaponTemplate"));
			d.longLockOn = hint.getBool("UseLongLockOnTimeCode");
			d.hints.antiGarrison = hint.getBool("IsAntiGarrisonWeapon");
			d.hints.hasMaxSpeed = hint.has("MaxSpeedOfTarget");
			d.hints.maxSpeed = d.hints.hasMaxSpeed ? hint.getNumber("MaxSpeedOfTarget", 0.0f) : 0.0f;
		}
		// (6F9680) its period in frames: each time by its mean, rounded up; PreAttackDelay for each shot (PreAttackType PER_SHOT) or once
		// (PER_CLIP), not at all for the other types; the reload only when it reloads by itself (AutoReloadsClip AUTO)
		auto mean = [&d](RA3WeaponTemplate::RA3Time time) -> UnsignedInt {
			return (d.weapon->getRA3TimeMin(time) + d.weapon->getRA3TimeMax(time) + 1) >> 1;
		};
		enum { PER_SHOT = 0, PER_CLIP = 1 };
		const Int preAttackType = t.getInt("PreAttackType"), clip = t.getInt("ClipSize");
		UnsignedInt period = 0;
		if (clip <= 0)
		{
			if (preAttackType == PER_SHOT)
				period = mean(RA3WeaponTemplate::RA3_TIME_PREATTACK);
			period += mean(RA3WeaponTemplate::RA3_TIME_FIRING) + mean(RA3WeaponTemplate::RA3_TIME_COOLDOWN);
			if (period != 0)
				d.shotsPerSecond = static_cast<Real>(1.0 / (static_cast<double>(period) / ORIGINAL_FRAMES));
		}
		else
		{
			if (preAttackType == PER_CLIP)
				period = mean(RA3WeaponTemplate::RA3_TIME_PREATTACK);
			else if (preAttackType == PER_SHOT)
				period = clip * mean(RA3WeaponTemplate::RA3_TIME_PREATTACK);
			period += clip * mean(RA3WeaponTemplate::RA3_TIME_FIRING) + (clip - 1) * mean(RA3WeaponTemplate::RA3_TIME_COOLDOWN);
			if (t.getInt("AutoReloadsClip") == 0)
				period += mean(RA3WeaponTemplate::RA3_TIME_RELOAD);
			if (period != 0)
				d.shotsPerSecond = static_cast<Real>(static_cast<double>(clip) / (static_cast<double>(period) / ORIGINAL_FRAMES));
		}
	}
	return weapons.emplace(weapon, d).first->second;
}

//-------------------------------------------------------------------------------------------------
Real RA3ConquerMetrics::shotsPerSecond(const WeaponTemplate *weapon)
{
	return weapon ? weaponData(weapon).shotsPerSecond : 0.0f;
}

//-------------------------------------------------------------------------------------------------
UnsignedInt RA3ConquerMetrics::locomotorSurfaces(const ThingTemplate *kind)
{
	return surfacesOf(kind);
}

//-------------------------------------------------------------------------------------------------
const RA3ConquerMetrics::Hints &RA3ConquerMetrics::hintsOf(const WeaponTemplate *weapon)
{
	return weaponData(weapon).hints;
}

Bool RA3ConquerMetrics::locksOnLong(const WeaponTemplate *weapon)
{
	return weapon && weaponData(weapon).longLockOn;
}

//-------------------------------------------------------------------------------------------------
Real RA3ConquerMetrics::shotDamage(const RA3WeaponTemplate *weapon, const RA3ArmorTemplate *armor, const ThingTemplate *victim)
{
	Real damage = 0.0f;
	for (const RA3WeaponEffectNugget *nugget : weapon->getNuggets())
		damage += nugget->estimateOnTemplate(armor, victim);
	const RA3WeaponTemplate *countsAs = weaponData(weapon).countsAs;
	return countsAs ? damage + shotDamage(countsAs, armor, victim) : damage;
}

//-------------------------------------------------------------------------------------------------
/** (869010) */
//-------------------------------------------------------------------------------------------------
Real RA3ConquerMetrics::reckonDps(const KindData &attacker, const KindData *victim)
{
	if (!attacker.hasModules)
		return 0.0f;
	const UnsignedInt classes = victim ? victim->classes : static_cast<UnsignedInt>(ANTI_ALL);
	if (victim && apart(attacker.surfaces, victim->surfaces))
		return 0.0f;
	const RA3ArmorTemplate *armor = victim ? victim->armor : nullptr;

	// the data says it (ConquerMetricsOverrideDPS): that alone, against what it is good for
	if (attacker.dpsGiven)
	{
		if ((attacker.givenAgainst & classes) == 0 || (attacker.givenNeverAgainst & classes) != 0)
			return 0.0f;
		const Real scale = armor ? armor->coefficientForRA3Type(attacker.givenType, TRUE, TRUE) : 1.0f;
		const Real given = scale * attacker.givenDps;
		return std::isnan(given) ? 0.0f : given;
	}

	Real total = 0.0f;
	const ThingTemplate *victimKind = victim ? victim->kind : nullptr;
	if (attacker.part)
		total = reckonDps(kindData(attacker.part), victim) * static_cast<Real>(attacker.partCount);
	for (const ThingTemplate *spawned : attacker.spawned)	// (each kind it spawns by the whole number: as the original)
		total += reckonDps(kindData(spawned), victim) * static_cast<Real>(attacker.spawnedCount);
	for (const RA3WeaponTemplate *weapon : attacker.weapons)
	{
		const WeaponData &w = weaponData(weapon);
		if (victim && ((w.against & classes) == 0 || (w.neverAgainst & classes) != 0))
			continue;
		total = static_cast<Real>(static_cast<double>(shotDamage(weapon, armor, victimKind)) * w.shotsPerSecond + total);
	}
	if (victim && attacker.hasInformation && victim->baseDefense)
		total *= attacker.versusDefenses;
	return std::isnan(total) ? 0.0f : total;
}

//-------------------------------------------------------------------------------------------------
Real RA3ConquerMetrics::dps(const ThingTemplate *attacker, const ThingTemplate *victim)
{
	if (!attacker)
		return 0.0f;
	const std::pair<const ThingTemplate *, const ThingTemplate *> key(attacker, victim);
	auto it = tables().dps.find(key);
	if (it != tables().dps.end())
		return it->second;
	const Real d = reckonDps(kindData(attacker), victim ? &kindData(victim) : nullptr);
	tables().dps[key] = d;
	return d;
}

//-------------------------------------------------------------------------------------------------
UnsignedInt RA3ConquerMetrics::numberOf(const ThingTemplate *kind)
{
	std::unordered_map<const ThingTemplate *, UnsignedInt> &numbers = tables().numbers;
	const auto it = numbers.find(kind);
	if (it != numbers.end())
		return it->second;
	Sage::ScopedGame game(SageAssetManager::gameForEngineName(kind->getName().str()));
	return numbers[kind] = Sage::instanceHash(Sage::dataObjectName(kind->getName().str()).c_str());
}

//-------------------------------------------------------------------------------------------------
void RA3ConquerMetrics::Army::add(const ThingTemplate *kind, Int count)
{
	if (!kind)
		return;
	const Key key(numberOf(kind), kind->getTemplateID());
	std::pair<const ThingTemplate *, Int> &entry = m_kinds[key];
	entry.first = kind;
	entry.second += count;
}

//-------------------------------------------------------------------------------------------------
Real RA3ConquerMetrics::timeToKill(const Army &army, const ThingTemplate *victim)
{
	return timeToKill(army, nullptr, 1.0f, victim, 1.0f);
}

Real RA3ConquerMetrics::timeToKill(const Army &army, const Army *more, Real weight, const ThingTemplate *victim, Real times)
{
	const Real health = victim ? kindData(victim).health * times : 0.0f;
	if (health <= 0.0f)
		return 0.0f;
	Real damage = 0.0f;
	for (const auto &k : army.m_kinds)
		damage = static_cast<Real>(static_cast<double>(dps(k.second.first, victim)) * k.second.second + damage);
	if (more)
		for (const auto &k : more->m_kinds)
			damage = static_cast<Real>(static_cast<double>(dps(k.second.first, victim)) * k.second.second * weight + damage);
	if (damage <= 0.0f)
		return CANNOT_KILL;
	const Real time = health / damage;
	return time < CANNOT_KILL ? time : CANNOT_KILL;
}

//-------------------------------------------------------------------------------------------------
Real RA3ConquerMetrics::timeToKillAll(const Army &army, const Army &victims)
{
	Real total = 0.0f;
	Bool any = FALSE;
	for (const auto &k : victims.m_kinds)
	{
		const Real one = timeToKill(army, k.second.first);
		any = any || one < CANNOT_KILL;
		total += static_cast<Real>(k.second.second) * one;
	}
	return any ? total : FLT_MAX;
}

//-------------------------------------------------------------------------------------------------
Real RA3ConquerMetrics::timeToKillAll(const Army &army, const Army &more, Real weight, const Army &victims, const Army &further, Real health)
{
	Real total = 0.0f;
	Bool any = FALSE;
	auto add = [&](const Army &those, Real times)
	{
		for (const auto &k : those.m_kinds)
		{
			const Real one = timeToKill(army, &more, weight, k.second.first, times);
			any = any || one < CANNOT_KILL;
			total += static_cast<Real>(k.second.second) * one;
		}
	};
	add(victims, 1.0f);
	add(further, health);
	return any ? total : FLT_MAX;
}

//-------------------------------------------------------------------------------------------------
Bool RA3ConquerMetrics::advantage(const Army &mine, const Army &theirs, Real value, Bool above)
{
	const Real NEVER = 9999.0f;	// (C20C78)
	const Real winning = timeToKillAll(mine, theirs);
	const Real losing = timeToKillAll(theirs, mine);
	if (losing > NEVER)
		return above;
	if (winning > NEVER)
		return !above;
	return losing / winning > value ? above : !above;
}
