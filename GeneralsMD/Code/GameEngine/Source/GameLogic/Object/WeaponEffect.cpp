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

// WeaponEffect.cpp -- see WeaponEffect.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/LogicSwitch.h"

#define DEFINE_DEATH_NAMES

#include "GameLogic/WeaponEffect.h"

#include "Common/INI.h"
#include "Common/DrawModule.h"
#include "Common/GlobalData.h"
#include "Common/SageBinaryBinder.h"
#include "Common/SageGame.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/SpecialPower.h"
#include "Common/Upgrade.h"
#include "GameLogic/Module/RA3SpecialPowerModule.h"
#include "GameLogic/RA3SpecialPowerTemplate.h"
#include "GameLogic/RA3UpgradeTemplate.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "GameClient/Drawable.h"
#include "GameClient/RA3FXList/RA3FXList.h"
#include "GameLogic/ExperienceTracker.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3JetAIUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/ActiveBody.h"
#include "GameLogic/Module/RA3ActiveBody.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/CC3SuppressionUpdate.h"
#include "GameLogic/Module/JetAIUpdate.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/RA3AttachUpdate.h"
#include "GameLogic/Module/RA3LaserStateModule.h"
#include "GameLogic/Module/RA3SecondaryObjectListenerModule.h"
#include "GameLogic/Module/RA3AttributeModifierPool.h"
#include "GameLogic/Module/RA3BridgeBuilderBehavior.h"
#include "GameLogic/Module/RA3BuildingDestruction.h"
#include "GameLogic/Module/RA3WeaponScatterEffectUpdate.h"
#include "GameLogic/Module/RA3SlaveWatcher.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Module/SpawnBehavior.h"
#include "GameLogic/Module/RA3SpawnBehavior.h"
#include "GameLogic/RA3Orders.h"
#include "GameLogic/Module/SpecialPowerModule.h"
#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/WeaponSet.h"
#include "GameLogic/Object.h"
#include "GameLogic/ObjectCreationList.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3DOTManager.h"
#include "GameLogic/RA3ExperienceTracker.h"
#include "GameLogic/Weapon.h"

#include <cmath>
#include <map>
#include <cstdio>
#include <cstdlib>
#include <vector>
#include "WWMath/DetMath.h"	// OpenCNC (M1): the logic's transcendental functions
#include "GameLogic/RA3Weapon/RA3WeaponSlots.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"

/// WeaponAimScope: the weapon, its shooter and what it was fired at
static const WeaponTemplate *s_aimWeapon = nullptr;
static ObjectID s_aimSource = INVALID_ID;
static ObjectID s_aimed = INVALID_ID;

WeaponAimScope::WeaponAimScope(const WeaponTemplate *weapon, ObjectID source, ObjectID aimed) :
	m_prevWeapon(s_aimWeapon), m_prevSource(s_aimSource), m_prevAimed(s_aimed)
{
	s_aimWeapon = weapon;
	s_aimSource = source;
	s_aimed = aimed;
}

WeaponAimScope::~WeaponAimScope()
{
	s_aimWeapon = m_prevWeapon;
	s_aimSource = m_prevSource;
	s_aimed = m_prevAimed;
}

ObjectID WeaponAimScope::aimedFor(const WeaponTemplate *weapon, ObjectID source)
{
	return weapon != nullptr && weapon == s_aimWeapon && source == s_aimSource ? s_aimed : INVALID_ID;
}

namespace
{

const Int MAX_WARHEAD_DEPTH = 8;

bool logDamage()
{
	// GGC_RA3_DAMAGE=1: every hit of the Damage effect in the log
	static const bool on = getenv("GGC_RA3_DAMAGE") && getenv("GGC_RA3_DAMAGE")[0] == '1';
	return on;
}

std::vector<WeaponEffect *> &allEffects()
{
	static std::vector<WeaponEffect *> s_all;
	return s_all;
}

std::vector<WeaponObjectFilter *> &allFilters()
{
	static std::vector<WeaponObjectFilter *> s_all;
	return s_all;
}

// --- Standard: the engine weapon's own fields --------------------------------------------------
class StandardEffect : public WeaponEffect
{
public:
	virtual void apply(const WeaponHit &hit) const override
	{
		hit.weapon->dealStandardDamage(hit.sourceID, hit.victimID, hit.pos, *hit.bonus, hit.isProjectileDetonation);
	}
	virtual const char *getTypeName() const override { return "Standard"; }
};

// --- where a shot lands: who it reaches ------------------------------------------------------------
/// damage done by a projectile counts as done by its launcher (as for the engine's weapons)
ObjectID creditOf(Object *source, ObjectID sourceID)
{
	if (source && source->isKindOf(KINDOF_PROJECTILE))
	{
		for (BehaviorModule **u = source->getBehaviorModules(); *u; ++u)
		{
			ProjectileUpdateInterface *pui = (*u)->getProjectileUpdateInterface();
			if (pui)
				return pui->projectileGetLauncherID();
		}
	}
	return sourceID;
}

/// whether the victim is within `arc` degrees about the shooter's facing (Red Alert 3's DamageArc, ShockWaveArc, EffectArc)
Bool inArc(const Object *source, const Object *victim, Real arc, Bool inverted)
{
	if (arc >= 360.0f || !source)
		return TRUE;
	Coord3D d;
	d.x = victim->getPosition()->x - source->getPosition()->x;
	d.y = victim->getPosition()->y - source->getPosition()->y;
	if (d.x * d.x + d.y * d.y < 1e-6f)
		return !inverted;
	Real off = DETMATH_atan2f(d.y, d.x) - source->getOrientation();
	while (off > PI)
		off -= 2 * PI;
	while (off < -PI)
		off += 2 * PI;
	const Bool inside = fabsf(off) * 180.0f / PI <= arc * 0.5f;
	return inside != inverted;
}

/// whether the weapon's RadiusDamageAffects lets it reach `victim` (the targeted object always)
Bool weaponAffects(const WeaponHit &hit, const Object *source, const Object *victim, const Object *primaryVictim)
{
	if (!source || victim == primaryVictim)
		return TRUE;
	const Int affects = hit.weapon->getAffectsMask();
	// (a projectile of its own shooter's: SELF)
	if (victim == source || source->getProducerID() == victim->getID())
		return (affects & WEAPON_AFFECTS_SELF) != 0;
	if ((affects & WEAPON_DOESNT_AFFECT_AIRBORNE) && victim->getID() != hit.victimID && victim->isAirborneTarget())
		return FALSE;
	const Relationship r = victim->getRelationship(source);
	if (r == ALLIES && (affects & WEAPON_DOESNT_AFFECT_SIMILAR) && source->getTemplate()->isEquivalentTo(victim->getTemplate()))
		return FALSE;
	if (hit.forced)
		return TRUE;
	const Int required = r == ALLIES ? WEAPON_AFFECTS_ALLIES : r == ENEMIES ? WEAPON_AFFECTS_ENEMIES : WEAPON_AFFECTS_NEUTRALS;
	return (affects & required) != 0;
}

/** The objects an effect reaches where a shot lands, and their distance from it: those within `radius` of the hit (from
	* their bounding spheres, as the engine's weapons), or without a radius the targeted object (a projectile's warhead: the
	* nearest object it touches, the launcher and the projectile excepted). Then by the weapon's RadiusDamageAffects (the
	* targeted object always), the filter and the arc about the shooter's facing */
template <class F>
void forEachVictim(const WeaponHit &hit, Real radius, const WeaponObjectFilter &filter, Real arc, Bool arcInverted, F f)
{
	Object *source = TheGameLogic->findObjectByID(hit.sourceID);
	Object *primaryVictim = hit.victimID ? TheGameLogic->findObjectByID(hit.victimID) : nullptr;
	const Coord3D *pos = primaryVictim ? primaryVictim->getPosition() : hit.pos;
	if (pos == nullptr)
		return;
	const ObjectID creditID = creditOf(source, hit.sourceID);

	SimpleObjectIterator *iter = nullptr;
	Object *victim;
	Real distSqr = 0.0f;
	// a weapon whose damage is centred on the shooter: measured from the shooter's own bounds, on the ground
	const Bool atSelf = source && !primaryVictim && hit.weapon && hit.weapon->getDamageDealtAtSelfPosition();
	const Real SEARCH_MARGIN = 100.0f;
	if (radius > 0.0f)
	{
		iter = atSelf ? ThePartitionManager->iterateObjectsInRange(source, radius + SEARCH_MARGIN, FROM_BOUNDINGSPHERE_2D)
		              : ThePartitionManager->iterateObjectsInRange(pos, radius, FROM_BOUNDINGSPHERE_3D);   // as the engine's weapons
		victim = iter->firstWithNumeric(&distSqr);
	}
	else
	{
		victim = primaryVictim;
		if (victim == nullptr && hit.isProjectileDetonation)
		{
			const Real TOUCH = 5.0f;
			SimpleObjectIterator *touching = ThePartitionManager->iterateObjectsInRange(pos, TOUCH, FROM_BOUNDINGSPHERE_3D, nullptr, ITER_SORTED_NEAR_TO_FAR);
			MemoryPoolObjectHolder holdTouching(touching);
			for (Object *o = touching->first(); o; o = touching->next())
			{
				if (o == source || o->getID() == creditID || o->isKindOf(KINDOF_PROJECTILE) || o->isEffectivelyDead())
					continue;
				victim = o;
				break;
			}
		}
	}
	MemoryPoolObjectHolder hold(iter);
	const Object *intended = primaryVictim ? primaryVictim : hit.intendedID ? TheGameLogic->findObjectByID(hit.intendedID) : nullptr;
	for (; victim != nullptr; victim = iter ? iter->nextWithNumeric(&distSqr) : nullptr)
	{
		if (atSelf && distSqr > radius * radius)
			continue;
		if (!weaponAffects(hit, source, victim, intended) || !filter.matches(victim, source) || !inArc(source, victim, arc, arcInverted))
			continue;
		f(victim, sqrtf(distSqr), source, creditID, pos);
	}
}

struct DamageScalar
{
	Real scalar;
	WeaponObjectFilter filter;
};

class DamageEffect : public WeaponEffect
{
public:
	Real m_amount = 0;
	Real m_radius = 0;        ///< (LineDamage: the line's length, when not Dynamic)
	Real m_minRadius = 0;     ///< full damage this close
	Real m_taperOff = -1;     ///< the damage at the edge of the radius (Red Alert 3's DamageTaperOff); < 0 = none
	Real m_arc = 360;         ///< degrees about the shooter's facing it hurts in (Red Alert 3's DamageArc)
	Bool m_arcInverted = FALSE;
	DamageType m_damageType = DAMAGE_EXPLOSION;
	DeathType m_deathType = DEATH_NORMAL;
	Int m_damageFXType = -1;        ///< (R10.16) Red Alert 3's DamageFXType: the victim's DamageFX shows it (ActiveBody::doDamageFX)
	WeaponObjectFilter m_filter;
	std::vector<DamageScalar> m_scalars;
	Real m_maxHealthFraction = 0;   ///< (R5.10, StripMaxHealthPercentNugget) a part of the victim's full health instead of Amount
	Real m_healShooter = 0;         ///< (R5.10, LeechHealthDamageNugget) the shooter heals this part of what it takes away
	Bool m_notifyOnKill = FALSE;    ///< (R5.10, NotifyOwnerOnVictimDeath) the shooter's RA3KillListener hears of what it kills
	Bool m_killShooter = FALSE;     ///< (R5.13, OnlyKillOwnerWhenTriggered) it kills the shooter instead (the Burst drone's bomb)
	// LineDamage
	Bool m_line = FALSE;
	Real m_width = 0;         ///< the line's width
	Bool m_dynamic = FALSE;   ///< as long as the distance to the target (and OverShoot beyond); else Radius long
	Real m_overShoot = 0;
	Real m_offsetAngle = 0;   ///< degrees, turning the line away from the target
	Real m_leadIn = 0;        ///< how far behind the shooter it starts
	Real m_leadOut = 0;       ///< how much longer it is

	static void parseFilter(INI *ini, void *instance, void *store, const void *)
	{
		static_cast<WeaponObjectFilter *>(store)->parse(ini);
	}
	static void parseScalar(INI *ini, void *instance, void *store, const void *)
	{
		DamageScalar d;
		d.scalar = INI::scanPercentToReal(ini->getNextToken());
		d.filter.parse(ini);
		static_cast<std::vector<DamageScalar> *>(store)->push_back(d);
	}

	static const FieldParse *fieldParse()
	{
		static const FieldParse table[] =
		{
			{ "Amount",      INI::parseReal,                          nullptr,       offsetof( DamageEffect, m_amount ) },
			{ "Radius",      INI::parseReal,                          nullptr,       offsetof( DamageEffect, m_radius ) },
			{ "MinRadius",   INI::parseReal,                          nullptr,       offsetof( DamageEffect, m_minRadius ) },
			{ "TaperOff",    INI::parseReal,                          nullptr,       offsetof( DamageEffect, m_taperOff ) },
			{ "Arc",         INI::parseReal,                          nullptr,       offsetof( DamageEffect, m_arc ) },
			{ "ArcInverted", INI::parseBool,                          nullptr,       offsetof( DamageEffect, m_arcInverted ) },
			{ "DamageType",  DamageTypeFlags::parseSingleBitFromINI,  nullptr,       offsetof( DamageEffect, m_damageType ) },
			{ "DeathType",   INI::parseIndexList,                     TheDeathNames, offsetof( DamageEffect, m_deathType ) },
			{ "DamageFXType", INI::parseInt,                          nullptr,       offsetof( DamageEffect, m_damageFXType ) },
			{ "Filter",      parseFilter,                             nullptr,       offsetof( DamageEffect, m_filter ) },
			{ "Scalar",      parseScalar,                             nullptr,       offsetof( DamageEffect, m_scalars ) },
			{ "Width",       INI::parseReal,                          nullptr,       offsetof( DamageEffect, m_width ) },
			{ "Dynamic",     INI::parseBool,                          nullptr,       offsetof( DamageEffect, m_dynamic ) },
			{ "OverShoot",   INI::parseReal,                          nullptr,       offsetof( DamageEffect, m_overShoot ) },
			{ "OffsetAngle", INI::parseReal,                          nullptr,       offsetof( DamageEffect, m_offsetAngle ) },
			{ "LeadIn",      INI::parseReal,                          nullptr,       offsetof( DamageEffect, m_leadIn ) },
			{ "LeadOut",     INI::parseReal,                          nullptr,       offsetof( DamageEffect, m_leadOut ) },
			{ "MaxHealthPercent", INI::parsePercentToReal,            nullptr,       offsetof( DamageEffect, m_maxHealthFraction ) },
			{ "HealShooter", INI::parsePercentToReal,                 nullptr,       offsetof( DamageEffect, m_healShooter ) },
			{ "NotifyOnKill", INI::parseBool,                         nullptr,       offsetof( DamageEffect, m_notifyOnKill ) },
			{ "KillShooter", INI::parseBool,                          nullptr,       offsetof( DamageEffect, m_killShooter ) },
			{ nullptr, nullptr, nullptr, 0 }
		};
		return table;
	}

	virtual const char *getTypeName() const override { return m_line ? "LineDamage" : "Damage"; }

	/// the damage to one victim. (Phase 6b) The direct hits of a bridge's other parts are spared: splashSpares
	void deal(const WeaponHit &hit, Object *victim, Real amount, Real dist, Object *source, ObjectID creditID) const
	{
		if (RA3BridgeBuilderBehavior::splashSpares(victim, hit.victimID, hit.intendedID, m_damageType == DAMAGE_HEALING))
			return;
		for (const DamageScalar &d : m_scalars)
			if (d.filter.matches(victim, source))
			{
				amount *= d.scalar;   // (the first that takes it)
				break;
			}
		if (hit.bonus)
			amount *= hit.bonus->getField(WeaponBonus::DAMAGE);
		// a projectile's: its launcher's DAMAGE_MULT modifiers
		if (source && source->isKindOf(KINDOF_PROJECTILE) && creditID != hit.sourceID)
			if (const RA3AttributeModifierPool *pool = RA3AttributeModifierPool::of(TheGameLogic->findObjectByID(creditID)))
				amount *= pool->multiplier(RA3AttributeModifierPool::DAMAGE_MULT);
		DamageInfo damageInfo;
		damageInfo.in.m_damageType = m_damageType;
		damageInfo.in.m_deathType = m_deathType;
		damageInfo.in.m_sourceID = creditID;
		damageInfo.in.m_sourcePlayerMask = (source && source->getControllingPlayer()) ? source->getControllingPlayer()->getPlayerMask() : 0;
		damageInfo.in.m_amount = amount;
		const Bool wasAlive = !victim->isEffectivelyDead();
		// where the hit is, for the pieces of a building it knocks down
		Coord3D hitAt;
		hitAt.zero();
		ObjectID aimedID = hit.victimID != INVALID_ID ? hit.victimID : hit.intendedID;
		if (aimedID == INVALID_ID)
			aimedID = WeaponAimScope::aimedFor(hit.weapon, hit.sourceID);
		if (aimedID != INVALID_ID && victim->getID() == aimedID)
			hitAt = *victim->getPosition();
		else if (hit.pos)
			hitAt = *hit.pos;
		RA3BuildingDestruction::HitScope hitScope(&damageInfo, hitAt);
		RA3DamageWeaponScope weaponScope(hit.weapon);
		RA3DamageHitScope hitFX(m_damageFXType);
		victim->attemptDamage(&damageInfo);
		if ((m_healShooter > 0.0f || m_notifyOnKill) && creditID != INVALID_ID)
		{
			Object *shooter = TheGameLogic->findObjectByID(creditID);
			if (shooter && !shooter->isEffectivelyDead())
			{
				if (m_healShooter > 0.0f && damageInfo.out.m_actualDamageDealt > 0.0f)
					shooter->attemptHealing(damageInfo.out.m_actualDamageDealt * m_healShooter, shooter);
				if (m_notifyOnKill && wasAlive && victim->isEffectivelyDead())
					RA3SecondaryObjectListenerModule::notifyKill(shooter, victim);
			}
		}
		if (logDamage())
		{
			fprintf(stderr, "[ra3damage] frame %u %s: %s %.0f at %.1f from the %s, %.1f dealt\n", TheGameLogic->getFrame(),
			        hit.weapon->getName().str(), victim->getTemplate()->getName().str(), amount, dist, m_line ? "line" : "hit",
			        damageInfo.out.m_actualDamageDealt);
			fflush(stderr);
		}
	}

	virtual void apply(const WeaponHit &hit) const override
	{
		if (m_killShooter)
		{
			Object *shooter = TheGameLogic->findObjectByID(hit.sourceID);
			if (shooter && !shooter->isEffectivelyDead())
				shooter->kill(m_damageType, m_deathType);
			return;
		}
		if (m_line)
		{
			applyLine(hit);
			return;
		}
		forEachVictim(hit, m_radius, m_filter, m_arc, m_arcInverted,
		              [&](Object *victim, Real dist, Object *source, ObjectID creditID, const Coord3D *)
		{
			Real amount = m_amount;
			if (m_maxHealthFraction > 0.0f)
				amount = victim->getBodyModule() ? victim->getBodyModule()->getMaxHealth() * m_maxHealthFraction : 0.0f;
			else if (m_radius > 0.0f && m_taperOff >= 0.0f)
			{
				Real f = m_radius > m_minRadius ? (dist - m_minRadius) / (m_radius - m_minRadius) : 0.0f;
				f = f < 0.0f ? 0.0f : f > 1.0f ? 1.0f : f;
				amount += (m_taperOff - m_amount) * f;
			}
			deal(hit, victim, amount, dist, source, creditID);
		});
		if (hit.victimID == INVALID_ID && hit.pos != nullptr && m_damageFXType >= 0)
			RA3ActiveBody::playGroundDamageFX(m_damageFXType, m_amount, TheGameLogic->findObjectByID(hit.sourceID), *hit.pos);
	}

	/// LineDamage: everything within Width / 2 of a line from the shooter towards the target (by its bounding circle,
	/// on the ground: what flies is hit only when targeted), by the weapon's RadiusDamageAffects and the filter
	void applyLine(const WeaponHit &hit) const
	{
		Object *source = TheGameLogic->findObjectByID(hit.sourceID);
		Object *primaryVictim = hit.victimID ? TheGameLogic->findObjectByID(hit.victimID) : nullptr;
		const Coord3D *end = primaryVictim ? primaryVictim->getPosition() : hit.pos;
		if (!source || !end)
			return;
		const ObjectID creditID = creditOf(source, hit.sourceID);
		const Coord3D *start = source->getPosition();
		Real dx = end->x - start->x, dy = end->y - start->y;
		const Real toTarget = sqrtf(dx * dx + dy * dy);
		if (toTarget > 0.01f)
		{
			dx /= toTarget;
			dy /= toTarget;
		}
		else
		{
			dx = source->getUnitDirectionVector2D()->x;
			dy = source->getUnitDirectionVector2D()->y;
		}
		if (m_offsetAngle != 0.0f)
		{
			const Real a = m_offsetAngle * PI / 180.0f, c = DETMATH_cosf(a), s = DETMATH_sinf(a);
			const Real rx = dx * c - dy * s;
			dy = dx * s + dy * c;
			dx = rx;
		}
		const Real from = -m_leadIn;
		const Real to = (m_dynamic ? toTarget + m_overShoot : m_radius) + m_leadOut;
		if (to <= from)
			return;
		Coord3D mid;
		mid.x = start->x + dx * (from + to) * 0.5f;
		mid.y = start->y + dy * (from + to) * 0.5f;
		mid.z = start->z;
		const Real halfWidth = m_width * 0.5f;
		SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(&mid, (to - from) * 0.5f + halfWidth, FROM_BOUNDINGSPHERE_2D);
		MemoryPoolObjectHolder hold(iter);
		for (Object *victim = iter->first(); victim; victim = iter->next())
		{
			if (victim != primaryVictim && (victim == source || victim->isAirborneTarget()))
				continue;
			if (!weaponAffects(hit, source, victim, primaryVictim) || !m_filter.matches(victim, source))
				continue;
			// the distance of its centre from the line, less its size
			const Real px = victim->getPosition()->x - start->x, py = victim->getPosition()->y - start->y;
			Real along = px * dx + py * dy;
			along = along < from ? from : along > to ? to : along;
			const Real ox = px - dx * along, oy = py - dy * along;
			const Real off = sqrtf(ox * ox + oy * oy) - victim->getGeometryInfo().getBoundingCircleRadius();
			if (victim != primaryVictim && off > halfWidth)
				continue;
			deal(hit, victim, m_amount, along, source, creditID);
		}
	}
};

// --- Shock: Red Alert 3 MetaImpactNugget: a shock wave that throws infantry down -------------------------
class ShockEffect : public WeaponEffect
{
public:
	Real m_amount = 0;            ///< the push at the centre, distance a second
	Real m_radius = 0;
	Real m_taperOff = 0;          ///< what is left of the push at the edge, a fraction (Red Alert 3's ShockWaveTaperOff)
	Real m_arc = 360;
	Bool m_arcInverted = FALSE;
	Real m_zMult = 1;             ///< the upward push, times the outward one
	Bool m_skipStunned = FALSE;   ///< not those already thrown down (ForbiddenTargetModelCondition STUNNED...)
	// (E252 12-14, R51-05 = R51A-20, r51_result_A-cont 4-2 (d): 7CE130 / 7D64E0 / 757A10, the parser 42B3C8 / 42B21D / 42B320, E2) the
	// original's thrown one lies, once landed, Rand_rangeInt(trunc(ShockStunnedTimeLow x k), trunc(High x k)) (a logic draw) when Low != High,
	// else trunc(Low x k), then gets up trunc(ShockStandingTime x k), k = frames a millisecond: the victim's PhysicsBehavior data, 1 s / 1 s /
	// 1.5 s, which no Red Alert 3 data changes: 15 lying (no draw), 22 getting up = ours below (E2 now; the comment only). Its direct
	// knock-down (757A10: lying ShockStandingTime, 22) is 778D00's heavy branch (ShockwaveResistance >= 100 with the record's +0x7C, 7175A0 ->
	// 7DF6C0, E1): ours throws none of those (apply's ShockwaveResistance gate below), so none lies 22 there: round 52's question
	UnsignedInt m_stunTime = LOGICFRAMES_PER_SECOND;            ///< lying, once landed (Red Alert 3 ShockStunnedTime: 1 s)
	UnsignedInt m_standTime = LOGICFRAMES_PER_SECOND * 3 / 2;   ///< getting up (ShockStandingTime: 1.5 s)
	WeaponObjectFilter m_filter;

	static void parseFilter(INI *ini, void *instance, void *store, const void *)
	{
		static_cast<WeaponObjectFilter *>(store)->parse(ini);
	}

	static const FieldParse *fieldParse()
	{
		static const FieldParse table[] =
		{
			{ "Amount",      INI::parseReal,                 nullptr, offsetof( ShockEffect, m_amount ) },
			{ "Radius",      INI::parseReal,                 nullptr, offsetof( ShockEffect, m_radius ) },
			{ "TaperOff",    INI::parseReal,                 nullptr, offsetof( ShockEffect, m_taperOff ) },
			{ "Arc",         INI::parseReal,                 nullptr, offsetof( ShockEffect, m_arc ) },
			{ "ArcInverted", INI::parseBool,                 nullptr, offsetof( ShockEffect, m_arcInverted ) },
			{ "ZMult",       INI::parseReal,                 nullptr, offsetof( ShockEffect, m_zMult ) },
			{ "SkipStunned", INI::parseBool,                 nullptr, offsetof( ShockEffect, m_skipStunned ) },
			{ "StunTime",    INI::parseDurationUnsignedInt,  nullptr, offsetof( ShockEffect, m_stunTime ) },
			{ "StandTime",   INI::parseDurationUnsignedInt,  nullptr, offsetof( ShockEffect, m_standTime ) },
			{ "Filter",      parseFilter,                    nullptr, offsetof( ShockEffect, m_filter ) },
			{ nullptr, nullptr, nullptr, 0 }
		};
		return table;
	}

	virtual const char *getTypeName() const override { return "Shock"; }

	virtual void apply(const WeaponHit &hit) const override
	{
		forEachVictim(hit, m_radius, m_filter, m_arc, m_arcInverted, [&](Object *victim, Real dist, Object *source, ObjectID, const Coord3D *pos)
		{
			if (!victim->isKindOf(KINDOF_INFANTRY) || victim->isAirborneTarget() || victim->isKindOf(KINDOF_PROJECTILE) ||
				victim->isEffectivelyDead())
				return;
			PhysicsBehavior *physics = victim->getPhysics();
			if (!physics)
				return;
			// (still in the air from another throw)
			if (m_skipStunned && physics->getIsStunned() && victim->isSignificantlyAboveTerrain())
				return;
			Real f = m_radius > 0.0f ? dist / m_radius : 0.0f;
			f = f > 1.0f ? 1.0f : f;
			const Real push = m_amount * (1.0f - f * (1.0f - m_taperOff)) / LOGICFRAMES_PER_SECOND;
			if (push <= 0.0f)
				return;
			// away from the hit; right on it, away from the shooter; right on both, the way one faces
			Real dx = victim->getPosition()->x - pos->x, dy = victim->getPosition()->y - pos->y;
			Real len = sqrtf(dx * dx + dy * dy);
			if (len < 0.01f && source && source != victim)
			{
				dx = victim->getPosition()->x - source->getPosition()->x;
				dy = victim->getPosition()->y - source->getPosition()->y;
				len = sqrtf(dx * dx + dy * dy);
			}
			if (len < 0.01f)
			{
				const Coord3D *facing = source ? source->getUnitDirectionVector2D() : victim->getUnitDirectionVector2D();
				dx = facing->x;
				dy = facing->y;
				len = 1.0f;
			}
			Coord3D v;
			v.x = dx / len * push;
			v.y = dy / len * push;
			v.z = push * m_zMult;
			physics->addVelocityTo(&v);
			Coord3D none;
			none.zero();
			physics->applyForce(&none);   // (wakes it)
			physics->setAllowToFall(TRUE);
			physics->setStunned(TRUE);
			victim->clearModelConditionState(MODELCONDITION_STUNNED);
			victim->clearModelConditionState(MODELCONDITION_STUNNED_STANDING_UP);
			victim->setModelConditionState(MODELCONDITION_STUNNED_FLAILING);
			// down for the flight, lying and getting up
			const Real gravity = fabsf(TheGlobalData->m_gravity);
			const UnsignedInt flight = gravity > 0.0f && v.z > 0.0f ? (UnsignedInt)ceilf(2.0f * v.z / gravity) : 0;
			const UnsignedInt until = TheGameLogic->getFrame() + flight + m_stunTime + m_standTime;
			const Bool wasDisabled = victim->isDisabled();
			if (victim->getDisabledUntil(DISABLED_PARALYZED) < until)
				victim->setDisabledUntil(DISABLED_PARALYZED, until);
			RA3ObjectExtension::setStandUpFrame(victim, until > m_standTime ? until - m_standTime : until);
			RA3ObjectExtension::setKnockdownUntil(victim, until);
			// (not darkened as when paralysed by other means)
			if (!wasDisabled && victim->getDrawable())
				victim->getDrawable()->clearTintStatus(TINT_STATUS_DISABLED);
		});
	}
};

// --- Paralyze: Red Alert 3 ParalyzeNugget: disabled for a while (or no longer) --------------------------
class ParalyzeEffect : public WeaponEffect
{
public:
	Real m_radius = 0;
	Real m_arc = 360;
	UnsignedInt m_duration = 0;    ///< logic frames
	static const Int kTypeTemporarilyBusy = -2;
	Int m_type = -1;               ///< DisabledType (EMP, PARALYZED, UNMANNED, HELD), kTypeTemporarilyBusy (-2), or -1 none
	Int m_remove = -1;             ///< the DisabledType (or kTypeTemporarilyBusy) it ends instead
	const RA3FXList *m_fx = nullptr;  ///< on each one it paralyses
	WeaponObjectFilter m_filter;
	Bool m_onlyAffectOwner = FALSE;	///< OpenCNC (Uprising RU1-12, Grinder): ParalyzeNugget OnlyAffectOwnerWhenTriggered="true"

	static void parseFilter(INI *ini, void *instance, void *store, const void *)
	{
		static_cast<WeaponObjectFilter *>(store)->parse(ini);
	}
	/// EMP or DISABLED_EMP, ...; NONE
	static void parseType(INI *ini, void *instance, void *store, const void *)
	{
		const char *token = ini->getNextToken();
		Int bit = -1;
		if (stricmp(token, "TEMPORARILY_BUSY") == 0)
		{
			*static_cast<Int *>(store) = kTypeTemporarilyBusy;
			return;
		}
		if (stricmp(token, "NONE") != 0)
		{
			bit = DisabledMaskType::getSingleBitFromName(token);
			if (bit < 0)
			{
				AsciiString full;
				full.format("DISABLED_%s", token);
				bit = DisabledMaskType::getSingleBitFromName(full.str());
			}
			if (bit < 0)
				DEBUG_CRASH(("unknown disabled type '%s'", token));
		}
		*static_cast<Int *>(store) = bit;
	}

	static const FieldParse *fieldParse()
	{
		static const FieldParse table[] =
		{
			{ "Radius",   INI::parseReal,                nullptr, offsetof( ParalyzeEffect, m_radius ) },
			{ "Arc",      INI::parseReal,                nullptr, offsetof( ParalyzeEffect, m_arc ) },
			{ "Duration", INI::parseDurationUnsignedInt, nullptr, offsetof( ParalyzeEffect, m_duration ) },
			{ "Type",     parseType,                     nullptr, offsetof( ParalyzeEffect, m_type ) },
			{ "Remove",   parseType,                     nullptr, offsetof( ParalyzeEffect, m_remove ) },
			{ "FX",       RA3FXListStore::parseRA3FXList, nullptr, offsetof( ParalyzeEffect, m_fx ) },
			{ "Filter",   parseFilter,                   nullptr, offsetof( ParalyzeEffect, m_filter ) },
			{ "OnlyAffectOwner", INI::parseBool,   nullptr, offsetof( ParalyzeEffect, m_onlyAffectOwner ) },
			{ nullptr, nullptr, nullptr, 0 }
		};
		return table;
	}

	virtual const char *getTypeName() const override { return "Paralyze"; }

	virtual void apply(const WeaponHit &hit) const override
	{
		auto applyTo = [&](Object *victim)
		{
			if (!victim || victim->isEffectivelyDead())
				return;
			if (m_remove == kTypeTemporarilyBusy)
			{
				if (RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(victim))
					ai->ra3ClearFreeze();
			}
			else if (m_remove >= 0 && victim->isDisabledByType((DisabledType)m_remove))
				victim->clearDisabled((DisabledType)m_remove);
			if (m_type == kTypeTemporarilyBusy)
			{
				if (m_duration > 0)
				{
					const UnsignedInt until = TheGameLogic->getFrame() + m_duration;
					if (RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(victim))
						ai->ra3StartFreeze(until);
					if (m_fx)
						RA3FXList::doFXObj(m_fx, victim);
				}
				return;
			}
			if (m_type == DISABLED_UNMANNED && m_duration == 0)
			{
				// (R5.9) the pilot sniped (Natasha's pilot snipe): for good, the vehicle empty and neutral, as the
				// engine's sniped vehicles
				if (!victim->isDisabledByType(DISABLED_UNMANNED))
				{
					victim->setDisabled(DISABLED_UNMANNED);
					TheGameLogic->deselectObject(victim, PLAYERMASK_ALL, TRUE);
					if (victim->getAI())
						victim->getAI()->aiIdle(CMD_FROM_AI);
					victim->setTeam(ThePlayerList->getNeutralPlayer()->getDefaultTeam());
				}
				if (m_fx)
					RA3FXList::doFXObj(m_fx, victim);
				return;
			}
			if (m_type < 0 || m_duration == 0)
				return;
			const UnsignedInt until = TheGameLogic->getFrame() + m_duration;
			if (victim->getDisabledUntil((DisabledType)m_type) < until)
				victim->setDisabledUntil((DisabledType)m_type, until);
			if (m_fx)
				RA3FXList::doFXObj(m_fx, victim);
		};
		if (m_onlyAffectOwner)
		{
			Bool triggered = FALSE;
			forEachVictim(hit, m_radius, m_filter, m_arc, FALSE,
			              [&](Object *victim, Real, Object *, ObjectID, const Coord3D *)
			{
				if (!victim->isEffectivelyDead())
					triggered = TRUE;
			});
			if (triggered)
				applyTo(TheGameLogic->findObjectByID(hit.sourceID));
			return;
		}
		forEachVictim(hit, m_radius, m_filter, m_arc, FALSE,
		              [&](Object *victim, Real, Object *, ObjectID, const Coord3D *)
		{
			applyTo(victim);
		});
	}
};

// --- AttributeModifier: Red Alert 3 AttributeModifierNugget: modifiers for a while ------------------------
class AttributeModifierEffect : public WeaponEffect
{
public:
	AsciiString m_modifier;        ///< on each object it reaches (RA3AttributeModifierPool)
	AsciiString m_ownerModifier;   ///< on the shooter, once a hit
	Real m_radius = 0;
	Real m_arc = 360;
	WeaponObjectFilter m_filter;
	Int m_damageFXType = -1;

	static void parseFilter(INI *ini, void *instance, void *store, const void *)
	{
		static_cast<WeaponObjectFilter *>(store)->parse(ini);
	}

	static const FieldParse *fieldParse()
	{
		static const FieldParse table[] =
		{
			{ "Modifier",      INI::parseAsciiString, nullptr, offsetof( AttributeModifierEffect, m_modifier ) },
			{ "OwnerModifier", INI::parseAsciiString, nullptr, offsetof( AttributeModifierEffect, m_ownerModifier ) },
			{ "Radius",        INI::parseReal,        nullptr, offsetof( AttributeModifierEffect, m_radius ) },
			{ "Arc",           INI::parseReal,        nullptr, offsetof( AttributeModifierEffect, m_arc ) },
			{ "Filter",        parseFilter,           nullptr, offsetof( AttributeModifierEffect, m_filter ) },
			{ "DamageFXType",  INI::parseInt,     nullptr, offsetof( AttributeModifierEffect, m_damageFXType ) },
			{ nullptr, nullptr, nullptr, 0 }
		};
		return table;
	}

	virtual const char *getTypeName() const override { return "AttributeModifier"; }

	virtual void apply(const WeaponHit &hit) const override
	{
		Bool any = FALSE;
		if (m_modifier.isNotEmpty())
			forEachVictim(hit, m_radius, m_filter, m_arc, FALSE,
			              [&](Object *victim, Real, Object *source, ObjectID, const Coord3D *)
			{
				if (victim->isEffectivelyDead())
					return;
				if (RA3AttributeModifierPool *pool = RA3AttributeModifierPool::of(victim))
					any |= pool->add(m_modifier);
				if (m_damageFXType >= 0 && victim->getBodyModule())
				{
					DamageInfo di;
					di.in.m_sourceID = source ? source->getID() : hit.sourceID;
					di.in.m_damageType = DAMAGE_UNRESISTABLE;
					di.in.m_amount = 0.0f;
					RA3DamageHitScope ra3HitFX(m_damageFXType);
					victim->attemptDamage(&di);
				}
			});
		if (hit.victimID == INVALID_ID && hit.pos != nullptr && m_damageFXType >= 0)
			RA3ActiveBody::playGroundDamageFX(m_damageFXType, 0.0f, TheGameLogic->findObjectByID(hit.sourceID), *hit.pos);
		// the shooter's own (the dog holding on, the drone in the tank): when it reached one
		if (m_ownerModifier.isNotEmpty() && (any || m_modifier.isEmpty()))
			if (RA3AttributeModifierPool *pool = RA3AttributeModifierPool::of(TheGameLogic->findObjectByID(hit.sourceID)))
				pool->add(m_ownerModifier);
	}
};

// --- OCL: Red Alert 3 WeaponOCLNugget: objects made where the shot lands, or at the shooter ---------------
class OCLEffect : public WeaponEffect
{
public:
	AsciiString m_oclName;
	mutable const ObjectCreationList *m_ocl = nullptr;
	Bool m_atTarget = FALSE;   ///< where the shot lands (the target's middle), not at the shooter (Red Alert 3 CREATE_AT_TARGET)
	Bool m_attackVictim = FALSE;   ///< (R6.6) what it makes attacks the shot's victim (ISSUE_ATTACK_AFTER_CREATION)
	Bool m_returnToSource = FALSE; ///< (R6.6) then comes back to the shooter and goes in (RETURN_TO_SOURCE: the carrier's drones)
	/// (R6.7) the victim is the list's primary object (TargetAsPrimaryObject): the objects are its player's, made at it
	Bool m_primaryIsVictim = FALSE;
	Bool m_attachToPrimary = FALSE;   ///< (R6.7) what it makes attaches to the primary object (ATTACH_TO_SOURCE: its AttachUpdate)
	Bool m_ownedBySecondary = FALSE;  ///< (R6.7) ... and is the shooter's (OWNED_BY_SECONDARY_OBJECT)
	Bool m_reflectToSource = FALSE;   ///< (Uprising) CREATE_AT_SOURCE_IF_TARGET_REFLECTS: create at source if victim has REFLECTING

	static const FieldParse *fieldParse()
	{
		static const FieldParse table[] =
		{
			{ "OCL",      INI::parseAsciiString, nullptr, offsetof( OCLEffect, m_oclName ) },
			{ "AtTarget", INI::parseBool,        nullptr, offsetof( OCLEffect, m_atTarget ) },
			{ "AttackVictim",   INI::parseBool,  nullptr, offsetof( OCLEffect, m_attackVictim ) },
			{ "ReturnToSource", INI::parseBool,  nullptr, offsetof( OCLEffect, m_returnToSource ) },
			{ "PrimaryIsVictim",  INI::parseBool, nullptr, offsetof( OCLEffect, m_primaryIsVictim ) },
			{ "AttachToPrimary",  INI::parseBool, nullptr, offsetof( OCLEffect, m_attachToPrimary ) },
			{ "OwnedBySecondary", INI::parseBool, nullptr, offsetof( OCLEffect, m_ownedBySecondary ) },
			{ "ReflectToSource",  INI::parseBool, nullptr, offsetof( OCLEffect, m_reflectToSource ) },
			{ nullptr, nullptr, nullptr, 0 }
		};
		return table;
	}

	virtual const char *getTypeName() const override { return "OCL"; }

	virtual void apply(const WeaponHit &hit) const override
	{
		if (!m_ocl)
		{
			if (TheObjectCreationListStore)
				m_ocl = TheObjectCreationListStore->findObjectCreationList(m_oclName.str());
		}
		Object *source = TheGameLogic->findObjectByID(hit.sourceID);
		if (!m_ocl || !source)
			return;
		Object *victim = hit.victimID ? TheGameLogic->findObjectByID(hit.victimID) : nullptr;
		const Bool reflectToSource = m_reflectToSource && victim != nullptr && RA3WeaponStatuses::isOn(victim, "REFLECTING");
		// (R6.7) the victim as the primary object: the objects are made at it, for its player
		Object *primary = (m_primaryIsVictim && !reflectToSource) ? victim : source;
		if (!primary)
			return;
		Coord3D pos;
		if (m_primaryIsVictim && !reflectToSource)
			pos = *victim->getPosition();
		else if (!m_atTarget || reflectToSource)
			pos = *source->getPosition();
		else if (victim)
			victim->getGeometryInfo().getCenterPosition(*victim->getPosition(), pos);
		else if (hit.pos)
			pos = *hit.pos;
		else
			return;
		// (R6.8) where the shot goes, for the nuggets that make things there wherever the list is made (FlingObject: the
		// Proton Collider's beams thrown at its target from the sky)
		Coord3D target = pos;
		if (victim)
			victim->getGeometryInfo().getCenterPosition(*victim->getPosition(), target);
		else if (hit.pos)
			target = *hit.pos;
		Object *made = ObjectCreationList::create(m_ocl, primary, &pos, &target, primary->getOrientation());
		if (!made)
			return;
		if (m_ownedBySecondary && primary != source && source->getControllingPlayer())
			made->setTeam(source->getControllingPlayer()->getDefaultTeam());
		if (m_attachToPrimary)
			if (RA3AttachUpdate *attach = RA3AttachUpdate::of(made))
				attach->attachTo(primary);
		// what it makes earns its maker experience (Red Alert 3's PASS_EXPERIENCE_TO_PRODUCER)
		if (RA3ExperienceTracker *ra3Xp = RA3ObjectExtension::experienceTracker(made))
			ra3Xp->setExperienceSink(creditOf(source, hit.sourceID));
		else if (ExperienceTracker *xp = made->getExperienceTracker())
			xp->setExperienceSink(creditOf(source, hit.sourceID));
		// (R6.6) told to attack the victim (or where the shot went), then to come back (the Aircraft carrier's drones:
		// aircraft, which take the attack at their first update, when their weapons are there)
		if (AIUpdateInterface *ai = made->getAI())
		{
			if (RA3JetAIUpdate *jet = RA3JetAIUpdate::fromAI(ai))
			{
				if (m_returnToSource)
					jet->ra3SetReturnTo(source->getID());
				if (m_attackVictim)
				{
					Coord3D at = pos;
					if (victim)
						at = *victim->getPosition();
					else if (hit.pos)
						at = *hit.pos;
					const AIUpdateInterface *sourceAI = source->getAI();
					jet->ra3SetAttackAfterCreation(victim ? victim->getID() : INVALID_ID, at,
					                               sourceAI ? sourceAI->getLastCommandSource() : CMD_FROM_AI);
				}
			}
		}
		// a Prism node does not fire again at what the shot hit
		if (victim)
			if (RA3WeaponScatterEffectUpdate *scatter = RA3WeaponScatterEffectUpdate::of(made))
				scatter->setExcluded(victim->getID());
	}
};

// --- FireOnObjects: Red Alert 3's FireOnObjectsNugget: another weapon fired at each object around (R6.7: the player powers
// that do something to every unit in an area: Emperor's Rage, Point Defense Drones, Production Kickbacks) ------------------
class FireOnObjectsEffect : public WeaponEffect
{
public:
	Real m_radius = 0.0f;
	AsciiString m_weaponName;
	mutable const WeaponTemplate *m_weapon = nullptr;
	WeaponObjectFilter m_filter;
	Bool m_aliveOnly = TRUE;   ///< (VictimMustBeAlive)

	static void parseFilter(INI *ini, void *, void *store, const void *)
	{
		static_cast<WeaponObjectFilter *>(store)->parse(ini);
	}
	static const FieldParse *fieldParse()
	{
		static const FieldParse table[] =
		{
			{ "Radius",    INI::parseReal,        nullptr, offsetof( FireOnObjectsEffect, m_radius ) },
			{ "Weapon",    INI::parseAsciiString, nullptr, offsetof( FireOnObjectsEffect, m_weaponName ) },
			{ "Filter",    parseFilter,           nullptr, offsetof( FireOnObjectsEffect, m_filter ) },
			{ "AliveOnly", INI::parseBool,        nullptr, offsetof( FireOnObjectsEffect, m_aliveOnly ) },
			{ nullptr, nullptr, nullptr, 0 }
		};
		return table;
	}

	virtual const char *getTypeName() const override { return "FireOnObjects"; }

	virtual void apply(const WeaponHit &hit) const override
	{
		if (!m_weapon && TheWeaponStore)
			m_weapon = TheWeaponStore->findWeaponTemplate(m_weaponName);
		if (!m_weapon || hit.depth >= MAX_WARHEAD_DEPTH)
			return;
		// (the objects first: what the weapon does may make or kill some)
		std::vector<ObjectID> victims;
		forEachVictim(hit, m_radius, m_filter, 360.0f, FALSE, [&](Object *victim, Real, Object *, ObjectID, const Coord3D *)
		{
			if (!m_aliveOnly || !victim->isEffectivelyDead())
				victims.push_back(victim->getID());
		});
		for (ObjectID id : victims)
		{
			const Object *victim = TheGameLogic->findObjectByID(id);
			if (!victim)
				continue;
			WeaponHit inner = hit;
			inner.weapon = m_weapon;
			inner.victimID = id;
			inner.pos = victim->getPosition();
			inner.depth = hit.depth + 1;
			inner.isProjectileDetonation = FALSE;
			m_weapon->applyEffects(inner);
		}
	}
};

// --- DOT: Red Alert 3's DOTNugget: damage over time on what it hits (its RA3AttributeModifierPool keeps it, R6.7: the
// Irradiate Target protocol) --------------------------------------------------------------------------------------
class DOTEffect : public WeaponEffect
{
public:
	Real m_damage = 0.0f;
	Real m_radius = 0.0f;
	UnsignedInt m_interval = 1;    ///< logic frames
	UnsignedInt m_duration = 0;    ///< logic frames; 0: until healed or dead
	DamageType m_damageType = DAMAGE_EXPLOSION;
	DeathType m_deathType = DEATH_NORMAL;
	Bool m_removeIfHealed = FALSE;
	WeaponObjectFilter m_filter;

	static void parseFilter(INI *ini, void *, void *store, const void *)
	{
		static_cast<WeaponObjectFilter *>(store)->parse(ini);
	}
	static const FieldParse *fieldParse()
	{
		static const FieldParse table[] =
		{
			{ "Damage",         INI::parseReal,                          nullptr,       offsetof( DOTEffect, m_damage ) },
			{ "Radius",         INI::parseReal,                          nullptr,       offsetof( DOTEffect, m_radius ) },
			{ "Interval",       INI::parseDurationUnsignedInt,           nullptr,       offsetof( DOTEffect, m_interval ) },
			{ "Duration",       INI::parseDurationUnsignedInt,           nullptr,       offsetof( DOTEffect, m_duration ) },
			{ "DamageType",     DamageTypeFlags::parseSingleBitFromINI,  nullptr,       offsetof( DOTEffect, m_damageType ) },
			{ "DeathType",      INI::parseIndexList,                     TheDeathNames, offsetof( DOTEffect, m_deathType ) },
			{ "RemoveIfHealed", INI::parseBool,                          nullptr,       offsetof( DOTEffect, m_removeIfHealed ) },
			{ "Filter",         parseFilter,                             nullptr,       offsetof( DOTEffect, m_filter ) },
			{ nullptr, nullptr, nullptr, 0 }
		};
		return table;
	}

	virtual const char *getTypeName() const override { return "DOT"; }

	virtual void apply(const WeaponHit &hit) const override
	{
		forEachVictim(hit, m_radius, m_filter, 360.0f, FALSE, [&](Object *victim, Real, Object *, ObjectID creditID, const Coord3D *)
		{
			RA3DOTManager::addDamageOverTime(victim, m_damage, m_interval, m_duration, creditID, (Int)m_damageType, (Int)m_deathType, m_removeIfHealed);
		});
	}
};

// --- Delayed: another weapon's effects at the same place later (Red Alert 3's DelayTimeSeconds) -----
class DelayedEffect : public WeaponEffect
{
public:
	UnsignedInt m_delay = 0;       ///< logic frames
	AsciiString m_weaponName;
	mutable const WeaponTemplate *m_weapon = nullptr;

	static const FieldParse *fieldParse()
	{
		static const FieldParse table[] =
		{
			{ "Delay",  INI::parseDurationUnsignedInt, nullptr, offsetof( DelayedEffect, m_delay ) },
			{ "Weapon", INI::parseAsciiString,         nullptr, offsetof( DelayedEffect, m_weaponName ) },
			{ nullptr, nullptr, nullptr, 0 }
		};
		return table;
	}

	virtual const char *getTypeName() const override { return "Delayed"; }
	virtual void apply(const WeaponHit &hit) const override
	{
		if (!m_weapon && TheWeaponStore)
			m_weapon = TheWeaponStore->findWeaponTemplate(m_weaponName);
		if (!m_weapon || !TheWeaponStore)
			return;
		Coord3D pos;
		if (hit.pos)
			pos = *hit.pos;
		else if (const Object *victim = hit.victimID ? TheGameLogic->findObjectByID(hit.victimID) : nullptr)
			pos = *victim->getPosition();
		else
			return;
		TheWeaponStore->setDelayedDamage(m_weapon, &pos, TheGameLogic->getFrame() + (m_delay ? m_delay : 1), hit.sourceID,
		                                 hit.victimID, *hit.bonus);
	}
};

// --- Warhead: another weapon's effects at the same place -----------------------------------------
class WarheadEffect : public WeaponEffect
{
public:
	AsciiString m_weaponName;
	mutable const WeaponTemplate *m_weapon = nullptr;
	WeaponObjectFilter m_filter;   ///< (Red Alert 3: the ProjectileNugget's) only against a targeted object it takes

	static void parseFilter(INI *ini, void *instance, void *store, const void *)
	{
		static_cast<WeaponObjectFilter *>(store)->parse(ini);
	}

	static const FieldParse *fieldParse()
	{
		static const FieldParse table[] =
		{
			{ "Weapon", INI::parseAsciiString, nullptr, offsetof( WarheadEffect, m_weaponName ) },
			{ "Filter", parseFilter,           nullptr, offsetof( WarheadEffect, m_filter ) },
			{ nullptr, nullptr, nullptr, 0 }
		};
		return table;
	}

	virtual const char *getTypeName() const override { return "Warhead"; }
	virtual void apply(const WeaponHit &hit) const override
	{
		if (!m_weapon && TheWeaponStore)
			m_weapon = TheWeaponStore->findWeaponTemplate(m_weaponName);
		if (!m_weapon || hit.depth >= MAX_WARHEAD_DEPTH)
			return;
		if (m_filter.isSet() && hit.victimID != INVALID_ID)
		{
			const Object *victim = TheGameLogic->findObjectByID(hit.victimID);
			if (!victim || !m_filter.matches(victim, TheGameLogic->findObjectByID(hit.sourceID)))
				return;
		}
		WeaponHit inner = hit;
		inner.weapon = m_weapon;
		inner.depth = hit.depth + 1;
		inner.isProjectileDetonation = TRUE;   // the warhead lands where the shot did
		m_weapon->applyEffects(inner);
	}
};

// --- Upgraded: another weapon's effects, if the shooter has an upgrade (Red Alert 3's RequiredUpgrade on a nugget:
// the protocols' weapon upgrades), R6.7 (6) ------------------------------------------------------------
class UpgradedEffect : public WeaponEffect
{
public:
	std::vector<AsciiString> m_upgradeNames;   ///< any of them (its own, or its player's)
	AsciiString m_weaponName;
	mutable const WeaponTemplate *m_weapon = nullptr;
	mutable std::vector<const UpgradeTemplate *> m_upgrades;
	mutable std::vector<const RA3UpgradeTemplate *> m_ra3Upgrades;
	mutable Bool m_resolved = FALSE;

	static void parseNames(INI *ini, void *, void *store, const void *)
	{
		std::vector<AsciiString> *names = static_cast<std::vector<AsciiString> *>(store);
		for (const char *token = ini->getNextTokenOrNull(); token; token = ini->getNextTokenOrNull())
			names->push_back(AsciiString(token));
	}

	static const FieldParse *fieldParse()
	{
		static const FieldParse table[] =
		{
			{ "Upgrade", parseNames,               nullptr, offsetof( UpgradedEffect, m_upgradeNames ) },
			{ "Weapon",  INI::parseAsciiString,    nullptr, offsetof( UpgradedEffect, m_weaponName ) },
			{ nullptr, nullptr, nullptr, 0 }
		};
		return table;
	}

	virtual const char *getTypeName() const override { return "Upgraded"; }
	// (only with an upgrade: no say)

	virtual void apply(const WeaponHit &hit) const override
	{
		if (!m_resolved)
		{
			m_resolved = TRUE;
			if (TheWeaponStore)
				m_weapon = TheWeaponStore->findWeaponTemplate(m_weaponName);
			if (TheGlobalData && TheGlobalData->m_ra3Only)
			{
				for (const AsciiString &n : m_upgradeNames)
					if (const RA3UpgradeTemplate *u = TheRA3UpgradeCenter ? TheRA3UpgradeCenter->findUpgrade(n) : nullptr)
						m_ra3Upgrades.push_back(u);
			}
			else
			{
				for (const AsciiString &n : m_upgradeNames)
					if (const UpgradeTemplate *u = TheUpgradeCenter ? TheUpgradeCenter->findUpgrade(n) : nullptr)
						m_upgrades.push_back(u);
			}
		}
		if (!m_weapon || hit.depth >= MAX_WARHEAD_DEPTH)
			return;
		const Object *source = TheGameLogic->findObjectByID(hit.sourceID);
		if (!source)
			return;
		const Player *player = source->getControllingPlayer();
		Bool has = FALSE;
		if (TheGlobalData && TheGlobalData->m_ra3Only)
		{
			for (const RA3UpgradeTemplate *u : m_ra3Upgrades)
				has |= RA3ObjectExtension::hasUpgrade(source, u) || (player && player->hasRA3UpgradeComplete(u));
		}
		else
		{
			for (const UpgradeTemplate *u : m_upgrades)
				has |= source->hasUpgrade(u) || (player && player->hasUpgradeComplete(u));
		}
		if (!has)
			return;
		WeaponHit inner = hit;
		inner.weapon = m_weapon;
		inner.depth = hit.depth + 1;
		m_weapon->applyEffects(inner);
	}
};

// --- FX: an FXList where the shot lands (a Red Alert 3 warhead's FireFX: the impact) -------------
class FXEffect : public WeaponEffect
{
public:
	const RA3FXList *m_fx = nullptr;

	static const FieldParse *fieldParse()
	{
		static const FieldParse table[] =
		{
			{ "FXList", RA3FXListStore::parseRA3FXList, nullptr, offsetof( FXEffect, m_fx ) },
			{ nullptr, nullptr, nullptr, 0 }
		};
		return table;
	}

	virtual const char *getTypeName() const override { return "FX"; }
	// (for the eye, or a notice: no say in what it can target)

	// (an effect for the eye: no game state changes)
	virtual void apply(const WeaponHit &hit) const override
	{
		if (m_fx && hit.pos)
			RA3FXList::doFXPos(m_fx, hit.pos);
	}
};

// --- Laser: Red Alert 3 ActivateLaserNugget: the shooter's beam of that id, to the target ----------
class LaserEffect : public WeaponEffect
{
public:
	Int m_laserId = 0;
	UnsignedInt m_lifetime = 0;     ///< logic frames
	Real m_overShoot = 0;
	Bool m_onlyIfInactive = FALSE;  ///< Uprising ActivateLaserNugget OnlyIfInactive (RU1-09)
	const RA3FXList *m_hitGroundFX = nullptr;

	static const FieldParse *fieldParse()
	{
		static const FieldParse table[] =
		{
			{ "LaserId",        INI::parseInt,                 nullptr, offsetof( LaserEffect, m_laserId ) },
			{ "Lifetime",       INI::parseDurationUnsignedInt, nullptr, offsetof( LaserEffect, m_lifetime ) },
			{ "OverShoot",      INI::parseReal,                nullptr, offsetof( LaserEffect, m_overShoot ) },
			{ "OnlyIfInactive", INI::parseBool,                nullptr, offsetof( LaserEffect, m_onlyIfInactive ) },
			{ "HitGroundFX",    RA3FXListStore::parseRA3FXList, nullptr, offsetof( LaserEffect, m_hitGroundFX ) },
			{ nullptr, nullptr, nullptr, 0 }
		};
		return table;
	}

	virtual const char *getTypeName() const override { return "Laser"; }
	// (for the eye, or a notice: no say in what it can target)

	// (an effect for the eye: the shooter's draw modules show the beam; no game state changes)
	virtual void apply(const WeaponHit &hit) const override
	{
		Object *source = TheGameLogic->findObjectByID(hit.sourceID);
		if (!source)
			return;
		Object *victim = hit.victimID ? TheGameLogic->findObjectByID(hit.victimID) : nullptr;
		Coord3D target;
		if (victim)
			victim->getGeometryInfo().getCenterPosition(*victim->getPosition(), target);
		else if (hit.pos)
		{
			target = *hit.pos;
			if (m_hitGroundFX)
				RA3FXList::doFXPos(m_hitGroundFX, hit.pos);
		}
		else
			return;
		// Uprising SweepingLaserStateModule (0x7CE640): run SweepWeapon logic even in headless mode
		RA3LaserStateModule::activateLaser(source, m_laserId, target, m_lifetime, m_onlyIfInactive);
		Drawable *draw = source->getDrawable();
		if (!draw)
			return;
		// the slot of the weapon that fired (the beam starts at its bone)
		WeaponSlotType wslot = PRIMARY_WEAPON;
		for (Int i = 0; i < RA3_WEAPONSLOT_COUNT; ++i)
		{
			const Weapon *w = source->getWeaponInWeaponSlot((WeaponSlotType)i);
			if (w && w->getTemplate() == hit.weapon)
			{
				wslot = (WeaponSlotType)i;
				break;
			}
		}
		for (DrawModule **dm = draw->getDrawModules(); *dm; ++dm)
			if (LaserBeamDrawInterface *li = (*dm)->getLaserBeamDrawInterface())
				li->activateLaser(m_laserId, wslot, victim ? victim->getID() : INVALID_ID, target, m_lifetime, m_overShoot,
					m_onlyIfInactive);
	}
};

// --- Stream: Uprising ActivateStreamNugget (0x758EC0): lights the shooter's StreamDraw tube ----------
class StreamEffect : public WeaponEffect
{
public:
	Int m_streamId = 0;
	UnsignedInt m_lifetime = 0;
	WeaponObjectFilter m_filter;

	static void parseStreamFilter(INI *ini, void *, void *store, const void *)
	{
		static_cast<WeaponObjectFilter *>(store)->parse(ini);
	}
	static const FieldParse *fieldParse()
	{
		static const FieldParse table[] =
		{
			{ "StreamId", INI::parseInt,                 nullptr, offsetof( StreamEffect, m_streamId ) },
			{ "Lifetime", INI::parseDurationUnsignedInt, nullptr, offsetof( StreamEffect, m_lifetime ) },
			{ "Filter",   parseStreamFilter,             nullptr, offsetof( StreamEffect, m_filter ) },
			{ nullptr, nullptr, nullptr, 0 }
		};
		return table;
	}

	virtual const char *getTypeName() const override { return "Stream"; }

	virtual void apply(const WeaponHit &hit) const override
	{
		Object *source = TheGameLogic->findObjectByID(hit.sourceID);
		if (!source)
			return;
		Object *victim = hit.victimID ? TheGameLogic->findObjectByID(hit.victimID) : nullptr;
		if (victim && m_filter.isSet() && !m_filter.matches(victim, source))
			return;
		Coord3D target;
		if (victim)
			victim->getGeometryInfo().getCenterPosition(*victim->getPosition(), target);
		else if (hit.pos)
			target = *hit.pos;
		else
			return;
		Drawable *draw = source->getDrawable();
		if (!draw)
			return;
		WeaponSlotType wslot = PRIMARY_WEAPON;
		for (Int i = 0; i < RA3_WEAPONSLOT_COUNT; ++i)
		{
			const Weapon *w = source->getWeaponInWeaponSlot((WeaponSlotType)i);
			if (w && w->getTemplate() == hit.weapon)
			{
				wslot = (WeaponSlotType)i;
				break;
			}
		}
		for (DrawModule **dm = draw->getDrawModules(); *dm; ++dm)
			if (LaserBeamDrawInterface *li = (*dm)->getLaserBeamDrawInterface())
				li->activateLaser(m_streamId, wslot, (victim ? victim->getID() : INVALID_ID), target, m_lifetime, 0.0f);
	}
};

// --- SlavesAttack: Uprising SlavesAttackNugget (0x70B950): sends the shooter's slaves to attack ------
class SlavesAttackEffect : public WeaponEffect
{
public:
	WeaponObjectFilter m_filter;

	static void parseSlavesFilter(INI *ini, void *, void *store, const void *)
	{
		static_cast<WeaponObjectFilter *>(store)->parse(ini);
	}
	static const FieldParse *fieldParse()
	{
		static const FieldParse table[] =
		{
			{ "Filter", parseSlavesFilter, nullptr, offsetof( SlavesAttackEffect, m_filter ) },
			{ nullptr, nullptr, nullptr, 0 }
		};
		return table;
	}

	virtual const char *getTypeName() const override { return "SlavesAttack"; }
	virtual void apply(const WeaponHit &hit) const override
	{
		Object *source = TheGameLogic->findObjectByID(hit.sourceID);
		if (!source || source->isEffectivelyDead())
			return;
		Object *victim = hit.victimID ? TheGameLogic->findObjectByID(hit.victimID) : nullptr;
		if (victim && m_filter.isSet() && !m_filter.matches(victim, source))
			return;
		if (!victim && !hit.pos)
			return;
		std::vector<ObjectID> slaveIds;
		RA3SpawnBehavior::slavesOf(source, slaveIds);
		if (const RA3SlaveWatcher *watcher = RA3SlaveWatcher::of(source))
			for (ObjectID sid : watcher->slaves())
				if (std::find(slaveIds.begin(), slaveIds.end(), sid) == slaveIds.end())
					slaveIds.push_back(sid);
		for (ObjectID sid : slaveIds)
		{
			Object *slave = TheGameLogic->findObjectByID(sid);
			if (!slave || slave->isEffectivelyDead())
				continue;
			if (RA3AttachUpdate *att = RA3AttachUpdate::of(slave))
				if (att->getParentID() != INVALID_ID && (!victim || att->getParentID() != victim->getID()))
					att->forceDetach();
			AIUpdateInterface *slaveAI = slave->getAI();
			if (!slaveAI)
				continue;
			if (victim && !victim->isEffectivelyDead())
			{
				if (slaveAI->getGoalObject() != victim || slaveAI->isIdle())
					RA3Orders::aiAttackObject(slaveAI, RA3Orders::ORIGIN_SLAVE, victim, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
			}
			else if (hit.pos)
			{
				RA3Orders::aiAttackMoveToPosition(slaveAI, RA3Orders::ORIGIN_SLAVE, hit.pos, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
			}
		}
	}
};

// --- Suppression: the SuppressionNugget: fire that pins infantry down (multi-game 1.3.14) ----------------
class SuppressionEffect : public WeaponEffect
{
public:
	Real m_radius = 0;
	Real m_amount = 0;
	Real m_duration = 0;            ///< seconds
	WeaponObjectFilter m_filter;

	static void parseFilter(INI *ini, void *, void *store, const void *)
	{
		static_cast<WeaponObjectFilter *>(store)->parse(ini);
	}

	static const FieldParse *fieldParse()
	{
		static const FieldParse table[] =
		{
			{ "Radius",   INI::parseReal, nullptr, offsetof( SuppressionEffect, m_radius ) },
			{ "Amount",   INI::parseReal, nullptr, offsetof( SuppressionEffect, m_amount ) },
			{ "Duration", INI::parseReal, nullptr, offsetof( SuppressionEffect, m_duration ) },
			{ "Filter",   parseFilter,    nullptr, offsetof( SuppressionEffect, m_filter ) },
			{ nullptr, nullptr, nullptr, 0 }
		};
		return table;
	}
	virtual const char *getTypeName() const override { return "Suppression"; }
	// Amount for Duration to the CC3SuppressionUpdate of each one it reaches (those without one: nothing)
	virtual void apply(const WeaponHit &hit) const override
	{
		if (m_amount <= 0.0f || m_duration <= 0.0f)
			return;
		const Int f = (Int)ceilf(m_duration * LOGICFRAMES_PER_SECOND - 0.001f);
		const UnsignedInt frames = f > 0 ? (UnsignedInt)f : 1u;
		forEachVictim(hit, m_radius, m_filter, 360.0f, FALSE, [&](Object *victim, Real, Object *, ObjectID, const Coord3D *)
		{
			if (CC3SuppressionUpdate *s = CC3SuppressionUpdate::of(victim))
				s->suppress(m_amount, frames);
		});
	}
};

// --- SpecialPower: Command & Conquer 3's SpecialPowerNugget: the shooter uses its power at what it hits (multi-game 1.3.17b:
// the Mastermind told to attack takes the unit over; the commandos' satchel charges) --------------------------------
class SpecialPowerEffect : public WeaponEffect
{
public:
	AsciiString m_powerName;
	WeaponObjectFilter m_filter;    ///< the power's targets (its template's ObjectFilter)
	mutable const SpecialPowerTemplate *m_power = nullptr;
	mutable const RA3SpecialPowerTemplate *m_ra3Power = nullptr;
	mutable Bool m_looked = FALSE;

	static void parseFilter(INI *ini, void *, void *store, const void *)
	{
		static_cast<WeaponObjectFilter *>(store)->parse(ini);
	}

	static const FieldParse *fieldParse()
	{
		static const FieldParse table[] =
		{
			{ "Power",  INI::parseAsciiString, nullptr, offsetof( SpecialPowerEffect, m_powerName ) },
			{ "Filter", parseFilter,           nullptr, offsetof( SpecialPowerEffect, m_filter ) },
			{ nullptr, nullptr, nullptr, 0 }
		};
		return table;
	}
	virtual const char *getTypeName() const override { return "SpecialPower"; }
	// at a unit its filter takes, the shooter's power of that name, if it is ready (then as if told to use it)
	virtual void apply(const WeaponHit &hit) const override
	{
		if (!m_looked)
		{
			if (TheGlobalData && TheGlobalData->m_ra3Only)
				m_ra3Power = TheRA3SpecialPowerStore ? TheRA3SpecialPowerStore->findSpecialPowerTemplate(m_powerName) : nullptr;
			else
				m_power = TheSpecialPowerStore ? TheSpecialPowerStore->findSpecialPowerTemplate(m_powerName) : nullptr;
			m_looked = TRUE;
		}
		Object *source = TheGameLogic->findObjectByID(hit.sourceID);
		Object *victim = hit.victimID != INVALID_ID ? TheGameLogic->findObjectByID(hit.victimID) : nullptr;
		if ((!m_power && !m_ra3Power) || !source || !victim || source->isEffectivelyDead() || victim->isEffectivelyDead())
			return;
		if (m_filter.isSet() && !m_filter.matches(victim, source))
			return;
		if (m_ra3Power)   // (the game's own powers, RA3SpecialPowerStore's)
		{
			RA3SpecialPowerModule *own = RA3ObjectExtension::specialPowerModule(source, m_ra3Power);
			if (own && own->isReady())
				own->doSpecialPowerAtObject(victim, 0);
			return;
		}
		SpecialPowerModuleInterface *spm = source->getSpecialPowerModule(m_power);
		if (!spm || !spm->isReady())
			return;
		source->doSpecialPowerAtObject(m_power, victim, 0);
	}
};

// --- read but not acted on yet --------------------------------------------------------------------

/// what the game's data has but the engine does nothing for (an InformTargetNugget): not the weapon's standard damage
class NothingEffect : public WeaponEffect
{
public:
	virtual const char *getTypeName() const override { return "Nothing"; }
	virtual void apply(const WeaponHit &) const override {}
};

// --- DamageContained: Red Alert 3's DamageContainedNugget: those inside what it hits (the molotov in a garrison) --
class DamageContainedEffect : public WeaponEffect
{
public:
	Real m_amount = 0;
	Real m_radius = 0;
	Int m_maxUnits = 100;
	DamageType m_damageType = DAMAGE_EXPLOSION;
	DeathType m_deathType = DEATH_NORMAL;
	WeaponObjectFilter m_filter;       ///< which containers
	WeaponObjectFilter m_inside;       ///< which of those inside (DamageObjectFilter)

	static void parseFilter(INI *ini, void *, void *store, const void *)
	{
		static_cast<WeaponObjectFilter *>(store)->parse(ini);
	}
	static const FieldParse *fieldParse()
	{
		static const FieldParse table[] =
		{
			{ "Amount",     INI::parseReal,                         nullptr,       offsetof( DamageContainedEffect, m_amount ) },
			{ "Radius",     INI::parseReal,                         nullptr,       offsetof( DamageContainedEffect, m_radius ) },
			{ "MaxUnits",   INI::parseInt,                          nullptr,       offsetof( DamageContainedEffect, m_maxUnits ) },
			{ "DamageType", DamageTypeFlags::parseSingleBitFromINI, nullptr,       offsetof( DamageContainedEffect, m_damageType ) },
			{ "DeathType",  INI::parseIndexList,                    TheDeathNames, offsetof( DamageContainedEffect, m_deathType ) },
			{ "Filter",     parseFilter,                            nullptr,       offsetof( DamageContainedEffect, m_filter ) },
			{ "Inside",     parseFilter,                            nullptr,       offsetof( DamageContainedEffect, m_inside ) },
			{ nullptr, nullptr, nullptr, 0 }
		};
		return table;
	}
	virtual const char *getTypeName() const override { return "DamageContained"; }
	virtual void apply(const WeaponHit &hit) const override
	{
		forEachVictim(hit, m_radius, m_filter, 360.0f, FALSE, [&](Object *container, Real, Object *source, ObjectID creditID, const Coord3D *)
		{
			ContainModuleInterface *contain = container->getContain();
			const ContainedItemsList *items = contain ? contain->getContainedItemsList() : nullptr;
			if (!items)
				return;
			std::vector<Object *> hurt;
			for (Object *o : *items)
				if ((Int)hurt.size() < m_maxUnits && !o->isEffectivelyDead() && m_inside.matches(o, source))
					hurt.push_back(o);
			for (Object *o : hurt)
			{
				DamageInfo damageInfo;
				damageInfo.in.m_damageType = m_damageType;
				damageInfo.in.m_deathType = m_deathType;
				damageInfo.in.m_sourceID = creditID;
				damageInfo.in.m_sourcePlayerMask = (source && source->getControllingPlayer()) ? source->getControllingPlayer()->getPlayerMask() : 0;
				damageInfo.in.m_amount = m_amount * (hit.bonus ? hit.bonus->getField(WeaponBonus::DAMAGE) : 1.0f);
				RA3DamageWeaponScope weaponScope(hit.weapon);
				o->attemptDamage(&damageInfo);
			}
		});
	}
};

template <class T>
WeaponEffect *parseInto(INI *ini)
{
	T *e = new T;
	allEffects().push_back(e);
	ini->initFromINI(e, T::fieldParse());
	return e;
}

} // namespace

WeaponEffect *WeaponEffect::parse(INI *ini)
{
	const char *type = ini->getNextToken();
	if (stricmp(type, "Damage") == 0)
		return parseInto<DamageEffect>(ini);
	if (stricmp(type, "Warhead") == 0)
		return parseInto<WarheadEffect>(ini);
	if (stricmp(type, "Suppression") == 0)
		return parseInto<SuppressionEffect>(ini);
	if (stricmp(type, "SpecialPower") == 0)
		return parseInto<SpecialPowerEffect>(ini);
	if (stricmp(type, "FX") == 0)
		return parseInto<FXEffect>(ini);
	if (stricmp(type, "Laser") == 0)
		return parseInto<LaserEffect>(ini);
	if (stricmp(type, "Stream") == 0)
		return parseInto<StreamEffect>(ini);
	if (stricmp(type, "SlavesAttack") == 0)
		return parseInto<SlavesAttackEffect>(ini);
	if (stricmp(type, "Delayed") == 0)
		return parseInto<DelayedEffect>(ini);
	if (stricmp(type, "Upgraded") == 0)
		return parseInto<UpgradedEffect>(ini);
	if (stricmp(type, "OCL") == 0)
		return parseInto<OCLEffect>(ini);
	if (stricmp(type, "FireOnObjects") == 0)
		return parseInto<FireOnObjectsEffect>(ini);
	if (stricmp(type, "DOT") == 0)
		return parseInto<DOTEffect>(ini);
	if (stricmp(type, "AttributeModifier") == 0)
		return parseInto<AttributeModifierEffect>(ini);
	if (stricmp(type, "Shock") == 0)
		return parseInto<ShockEffect>(ini);
	if (stricmp(type, "Paralyze") == 0)
		return parseInto<ParalyzeEffect>(ini);
	if (stricmp(type, "DamageContained") == 0)
		return parseInto<DamageContainedEffect>(ini);
	if (stricmp(type, "LineDamage") == 0)
	{
		DamageEffect *e = new DamageEffect;
		e->m_line = TRUE;
		allEffects().push_back(e);
		ini->initFromINI(e, DamageEffect::fieldParse());
		return e;
	}
	if (stricmp(type, "Standard") == 0)
	{
		static const FieldParse none[] = { { nullptr, nullptr, nullptr, 0 } };
		ini->initFromINI(nullptr, none);
		return const_cast<WeaponEffect *>(standard());
	}
	DEBUG_CRASH(("unknown weapon effect type '%s'", type));
	throw INI_INVALID_DATA;
}

const WeaponEffect *WeaponEffect::standard()
{
	static StandardEffect s_standard;
	return &s_standard;
}

const WeaponObjectFilter *WeaponEffect::parseFilter(INI *ini)
{
	WeaponObjectFilter *f = new WeaponObjectFilter;
	allFilters().push_back(f);
	f->parse(ini);
	return f;
}

const WeaponObjectFilter *WeaponEffect::createFilterFromSageString(const char *text)
{
	WeaponObjectFilter *f = new WeaponObjectFilter;
	allFilters().push_back(f);
	if (text && *text)
		f->parseString(text);
	return f;
}

namespace
{

void bindDamageTypeFromName(const std::string &name, DamageType &dst)
{
	if (name.empty())
		return;
	const Int bit = DamageTypeFlags::getSingleBitFromName(name.c_str());
	if (bit >= 0)
		dst = (DamageType)bit;
}

void bindDeathTypeFromName(const std::string &name, DeathType &dst)
{
	if (name.empty())
		return;
	for (Int i = 0; TheDeathNames[i] != nullptr; ++i)
	{
		if (stricmp(name.c_str(), TheDeathNames[i]) == 0)
		{
			dst = (DeathType)i;
			return;
		}
	}
}

Int bindParalyzeTypeFromName(const std::string &name)
{
	if (name.empty() || stricmp(name.c_str(), "NONE") == 0)
		return -1;
	if (stricmp(name.c_str(), "TEMPORARILY_BUSY") == 0)
		return ParalyzeEffect::kTypeTemporarilyBusy;
	Int bit = DisabledMaskType::getSingleBitFromName(name.c_str());
	if (bit < 0)
	{
		AsciiString full;
		full.format("DISABLED_%s", name.c_str());
		bit = DisabledMaskType::getSingleBitFromName(full.str());
	}
	return bit;
}

} // namespace

WeaponEffect *WeaponEffect::createFromSageBinary(const Sage::BinaryWeaponEffectSpec &spec)
{
	WeaponEffect *created = nullptr;
	switch (spec.type)
	{
	case Sage::BinaryWeaponEffectSpec::EFF_DAMAGE:
	case Sage::BinaryWeaponEffectSpec::EFF_LINEDAMAGE:
	{
		DamageEffect *e = new DamageEffect;
		e->m_line = (spec.type == Sage::BinaryWeaponEffectSpec::EFF_LINEDAMAGE) ? TRUE : FALSE;
		e->m_amount = SageBinaryBinder::iniQuantizeNum(spec.amount);
		e->m_radius = SageBinaryBinder::iniQuantizeNum(spec.radius);
		if (e->m_line)
		{
			e->m_width = SageBinaryBinder::iniQuantizeNum(spec.width);
			e->m_dynamic = spec.dynamic ? TRUE : FALSE;
			if (spec.overShoot != 0.0f)
				e->m_overShoot = SageBinaryBinder::iniQuantizeNum(spec.overShoot);
			if (spec.offsetAngleDeg != 0.0f)
				e->m_offsetAngle = SageBinaryBinder::iniQuantizeNum(spec.offsetAngleDeg);
			if (spec.leadIn != 0.0f)
				e->m_leadIn = SageBinaryBinder::iniQuantizeNum(spec.leadIn);
			if (spec.leadOut != 0.0f)
				e->m_leadOut = SageBinaryBinder::iniQuantizeNum(spec.leadOut);
		}
		else
		{
			if (spec.minRadius > 0.0f)
				e->m_minRadius = SageBinaryBinder::iniQuantizeNum(spec.minRadius);
			e->m_taperOff = SageBinaryBinder::iniQuantizeNum(spec.taperOff);
			if (spec.hasArc)
			{
				e->m_arc = SageBinaryBinder::iniQuantizeNum(spec.arcDeg);
				e->m_arcInverted = spec.arcInverted ? TRUE : FALSE;
			}
		}
		bindDamageTypeFromName(spec.damageType, e->m_damageType);
		bindDeathTypeFromName(spec.deathType, e->m_deathType);
		if (spec.hasDamageFXType)
			e->m_damageFXType = spec.damageFXType;
		if (!spec.filter.empty())
			e->m_filter.parseString(spec.filter.c_str());
		if (spec.hasMaxHealthPercent)
			e->m_maxHealthFraction = SageBinaryBinder::percentToReal(spec.maxHealthFraction);
		if (spec.hasHealShooter)
			e->m_healShooter = SageBinaryBinder::percentToReal(spec.healShooterFraction);
		if (spec.notifyOnKill)
			e->m_notifyOnKill = TRUE;
		if (spec.killShooter)
			e->m_killShooter = TRUE;
		for (const Sage::BinaryWeaponDamageScalarSpec &sc : spec.scalars)
		{
			DamageScalar ds;
			ds.scalar = SageBinaryBinder::percentToReal(sc.scalarFraction);
			ds.filter.parseString(sc.filter.c_str());
			e->m_scalars.push_back(std::move(ds));
		}
		created = e;
		break;
	}
	case Sage::BinaryWeaponEffectSpec::EFF_WARHEAD:
	{
		WarheadEffect *e = new WarheadEffect;
		e->m_weaponName.set(spec.targetName.c_str());
		if (!spec.filter.empty())
			e->m_filter.parseString(spec.filter.c_str());
		created = e;
		break;
	}
	case Sage::BinaryWeaponEffectSpec::EFF_SUPPRESSION:
	{
		SuppressionEffect *e = new SuppressionEffect;
		e->m_radius = SageBinaryBinder::iniQuantizeNum(spec.radius);
		e->m_amount = SageBinaryBinder::iniQuantizeNum(spec.amount);
		e->m_duration = SageBinaryBinder::iniQuantizeNum(spec.suppressionDurationSec);
		if (!spec.filter.empty())
			e->m_filter.parseString(spec.filter.c_str());
		created = e;
		break;
	}
	case Sage::BinaryWeaponEffectSpec::EFF_SPECIALPOWER:
	{
		SpecialPowerEffect *e = new SpecialPowerEffect;
		e->m_powerName.set(spec.targetName.c_str());
		if (!spec.filter.empty())
			e->m_filter.parseString(spec.filter.c_str());
		created = e;
		break;
	}
	case Sage::BinaryWeaponEffectSpec::EFF_FX:
	{
		FXEffect *e = new FXEffect;
		if (!spec.targetName.empty())
			e->m_fx = TheRA3FXListStore ? TheRA3FXListStore->findFXList(spec.targetName.c_str()) : nullptr;
		created = e;
		break;
	}
	case Sage::BinaryWeaponEffectSpec::EFF_LASER:
	{
		LaserEffect *e = new LaserEffect;
		e->m_laserId = spec.beamId;
		e->m_lifetime = SageBinaryBinder::msToFramesDuration(spec.durationMs);
		if (spec.overShoot != 0.0f)
			e->m_overShoot = SageBinaryBinder::iniQuantizeNum(spec.overShoot);
		e->m_onlyIfInactive = spec.onlyIfInactive ? TRUE : FALSE;
		if (!spec.hitGroundFX.empty())
			e->m_hitGroundFX = TheRA3FXListStore ? TheRA3FXListStore->findFXList(spec.hitGroundFX.c_str()) : nullptr;
		created = e;
		break;
	}
	case Sage::BinaryWeaponEffectSpec::EFF_STREAM:
	{
		StreamEffect *e = new StreamEffect;
		e->m_streamId = spec.beamId;
		e->m_lifetime = SageBinaryBinder::msToFramesDuration(spec.durationMs);
		if (!spec.filter.empty())
			e->m_filter.parseString(spec.filter.c_str());
		created = e;
		break;
	}
	case Sage::BinaryWeaponEffectSpec::EFF_SLAVESATTACK:
	{
		SlavesAttackEffect *e = new SlavesAttackEffect;
		if (!spec.filter.empty())
			e->m_filter.parseString(spec.filter.c_str());
		created = e;
		break;
	}
	case Sage::BinaryWeaponEffectSpec::EFF_DELAYED:
	{
		DelayedEffect *e = new DelayedEffect;
		e->m_delay = SageBinaryBinder::msToFramesDuration(spec.durationMs);
		e->m_weaponName.set(spec.targetName.c_str());
		created = e;
		break;
	}
	case Sage::BinaryWeaponEffectSpec::EFF_UPGRADED:
	{
		UpgradedEffect *e = new UpgradedEffect;
		for (const std::string &un : spec.upgradeNames)
			e->m_upgradeNames.push_back(AsciiString(un.c_str()));
		e->m_weaponName.set(spec.targetName.c_str());
		created = e;
		break;
	}
	case Sage::BinaryWeaponEffectSpec::EFF_OCL:
	{
		OCLEffect *e = new OCLEffect;
		e->m_oclName.set(spec.targetName.c_str());
		e->m_atTarget = spec.atTarget ? TRUE : FALSE;
		e->m_attackVictim = spec.attackVictim ? TRUE : FALSE;
		e->m_returnToSource = spec.returnToSource ? TRUE : FALSE;
		e->m_primaryIsVictim = spec.primaryIsVictim ? TRUE : FALSE;
		e->m_attachToPrimary = spec.attachToPrimary ? TRUE : FALSE;
		e->m_ownedBySecondary = spec.ownedBySecondary ? TRUE : FALSE;
		e->m_reflectToSource = spec.reflectToSource ? TRUE : FALSE;
		created = e;
		break;
	}
	case Sage::BinaryWeaponEffectSpec::EFF_FIREONOBJECTS:
	{
		FireOnObjectsEffect *e = new FireOnObjectsEffect;
		e->m_weaponName.set(spec.targetName.c_str());
		e->m_radius = SageBinaryBinder::iniQuantizeNum(spec.radius);
		if (!spec.filter.empty())
			e->m_filter.parseString(spec.filter.c_str());
		e->m_aliveOnly = spec.aliveOnly ? TRUE : FALSE;
		created = e;
		break;
	}
	case Sage::BinaryWeaponEffectSpec::EFF_DOT:
	{
		DOTEffect *e = new DOTEffect;
		e->m_damage = SageBinaryBinder::iniQuantizeNum(spec.amount);
		if (spec.radius > 0.0f)
			e->m_radius = SageBinaryBinder::iniQuantizeNum(spec.radius);
		e->m_interval = SageBinaryBinder::msToFramesDuration(spec.intervalMs);
		if (spec.hasDuration)
			e->m_duration = SageBinaryBinder::msToFramesDuration(spec.durationMs);
		bindDamageTypeFromName(spec.damageType, e->m_damageType);
		bindDeathTypeFromName(spec.deathType, e->m_deathType);
		e->m_removeIfHealed = spec.removeIfHealed ? TRUE : FALSE;
		if (!spec.filter.empty())
			e->m_filter.parseString(spec.filter.c_str());
		created = e;
		break;
	}
	case Sage::BinaryWeaponEffectSpec::EFF_ATTRIBUTEMODIFIER:
	{
		AttributeModifierEffect *e = new AttributeModifierEffect;
		if (!spec.targetName.empty())
			e->m_modifier.set(spec.targetName.c_str());
		if (!spec.secondName.empty())
			e->m_ownerModifier.set(spec.secondName.c_str());
		if (spec.radius > 0.0f)
			e->m_radius = SageBinaryBinder::iniQuantizeNum(spec.radius);
		if (spec.hasArc)
			e->m_arc = SageBinaryBinder::iniQuantizeNum(spec.arcDeg);
		if (spec.hasDamageFXType)
			e->m_damageFXType = spec.damageFXType;
		if (!spec.filter.empty())
			e->m_filter.parseString(spec.filter.c_str());
		created = e;
		break;
	}
	case Sage::BinaryWeaponEffectSpec::EFF_SHOCK:
	{
		ShockEffect *e = new ShockEffect;
		e->m_amount = SageBinaryBinder::iniQuantizeNum(spec.amount);
		e->m_radius = SageBinaryBinder::iniQuantizeNum(spec.radius);
		e->m_taperOff = SageBinaryBinder::iniQuantizeNum(spec.shockTaperOff);
		if (spec.hasArc)
		{
			e->m_arc = SageBinaryBinder::iniQuantizeNum(spec.arcDeg);
			e->m_arcInverted = spec.arcInverted ? TRUE : FALSE;
		}
		e->m_zMult = SageBinaryBinder::iniQuantizeNum(spec.zMult);
		e->m_skipStunned = spec.skipStunned ? TRUE : FALSE;
		if (!spec.filter.empty())
			e->m_filter.parseString(spec.filter.c_str());
		created = e;
		break;
	}
	case Sage::BinaryWeaponEffectSpec::EFF_PARALYZE:
	{
		ParalyzeEffect *e = new ParalyzeEffect;
		if (spec.radius > 0.0f)
			e->m_radius = SageBinaryBinder::iniQuantizeNum(spec.radius);
		if (spec.hasArc)
			e->m_arc = SageBinaryBinder::iniQuantizeNum(spec.arcDeg);
		e->m_duration = SageBinaryBinder::msToFramesDuration(spec.durationMs);
		e->m_type = bindParalyzeTypeFromName(spec.paralyzeType);
		e->m_remove = bindParalyzeTypeFromName(spec.removeParalyzeType);
		e->m_onlyAffectOwner = spec.onlyAffectOwner ? TRUE : FALSE;
		if (!spec.targetName.empty())
			e->m_fx = TheRA3FXListStore ? TheRA3FXListStore->findFXList(spec.targetName.c_str()) : nullptr;
		if (!spec.filter.empty())
			e->m_filter.parseString(spec.filter.c_str());
		created = e;
		break;
	}
	case Sage::BinaryWeaponEffectSpec::EFF_DAMAGECONTAINED:
	{
		DamageContainedEffect *e = new DamageContainedEffect;
		e->m_amount = SageBinaryBinder::iniQuantizeNum(spec.amount);
		e->m_radius = SageBinaryBinder::iniQuantizeNum(spec.radius);
		e->m_maxUnits = spec.maxUnits;
		bindDamageTypeFromName(spec.damageType, e->m_damageType);
		bindDeathTypeFromName(spec.deathType, e->m_deathType);
		if (!spec.filter.empty())
			e->m_filter.parseString(spec.filter.c_str());
		if (!spec.secondFilter.empty())
			e->m_inside.parseString(spec.secondFilter.c_str());
		created = e;
		break;
	}
	default:
		break;
	}
	if (!created)
		created = new NothingEffect;   // (none of the kinds this engine acts on: not its standard damage)
	allEffects().push_back(created);
	return created;
}

void WeaponEffect::deleteAll()
{
	for (WeaponEffect *e : allEffects())
		delete e;
	allEffects().clear();
	for (WeaponObjectFilter *f : allFilters())
		delete f;
	allFilters().clear();
}
