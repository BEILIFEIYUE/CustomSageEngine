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


// RA3FireWeaponCollide.cpp -- a weapon going off when the object runs into another (RA3FireWeaponCollide.h, R5.10)

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/LogicSwitch.h"

#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/RA3FireWeaponCollide.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/Weapon.h"
#include "Common/SageAssetManager.h"	// (E265M 12-16) SageAssetManager::gameForEngineName
#include "Common/GlobalData.h"	// CustomSageEngine (rules 4, E213 12-08, 9-4 BALLOON_COLLIDE) its switch
#include "Common/NameKeyGenerator.h"
#include "GameLogic/RA3CrushRules.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/RA3PushGame.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/SageAttributeModifierPool.h"
#include "GameLogic/Module/RA3StancesBehavior.h"
#include "WWMath/DetMath.h"
#include "GameLogic/RA3Weapon/RA3Weapon.h"
#include "GameLogic/RA3Weapon/RA3WeaponSet.h"
#include "GameLogic/RA3Weapon/RA3WeaponEffectNugget.h"
#include "GameLogic/RA3Weapon/RA3WeaponTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>

//-------------------------------------------------------------------------------------------------
static void parseCollideFilter(INI *ini, void *, void *store, const void *)
{
	static_cast<WeaponObjectFilter *>(store)->parse(ini);
}

static void parseCollideDisableType(INI *ini, void *, void *store, const void *)
{
	const char *token = ini->getNextToken();
	if (stricmp(token, "TEMPORARILY_BUSY") == 0)
	{
		*static_cast<Int *>(store) = -2;
		return;
	}
	Int bit = -1;
	if (stricmp(token, "NONE") != 0 && stricmp(token, "DEFAULT") != 0)
	{
		bit = DisabledMaskType::getSingleBitFromName(token);
		if (bit < 0)
		{
			AsciiString full;
			full.format("DISABLED_%s", token);
			bit = DisabledMaskType::getSingleBitFromName(full.str());
		}
	}
	*static_cast<Int *>(store) = bit;
}

//-------------------------------------------------------------------------------------------------
static void parseWhere(INI *ini, void *, void *store, const void *)
{
	const char *t = ini->getNextToken();
	*static_cast<Int *>(store) = stricmp(t, "POSITION") == 0 ? RA3FireWeaponCollideModuleData::AT_POSITION :
	                             stricmp(t, "SELF") == 0 ? RA3FireWeaponCollideModuleData::AT_SELF : RA3FireWeaponCollideModuleData::AT_OBJECT;
}

//-------------------------------------------------------------------------------------------------
void RA3FireWeaponCollideModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	CollideModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "Weapon", INI::parseWeaponTemplate, nullptr, offsetof(RA3FireWeaponCollideModuleData, m_weapon) },
		{ "Where", parseWhere, nullptr, offsetof(RA3FireWeaponCollideModuleData, m_where) },
		{ "FireOnce", INI::parseBool, nullptr, offsetof(RA3FireWeaponCollideModuleData, m_fireOnce) },
		{ "DestroySelf", INI::parseBool, nullptr, offsetof(RA3FireWeaponCollideModuleData, m_destroySelf) },
		{ "NotProducer", INI::parseBool, nullptr, offsetof(RA3FireWeaponCollideModuleData, m_notProducer) },
		{ "RequiredStatus", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3FireWeaponCollideModuleData, m_requiredStatus) },
		{ "ForbiddenStatus", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3FireWeaponCollideModuleData, m_forbiddenStatus) },
		// CustomSageEngine (rules 4, E213 12-08, 9-4 BALLOON_COLLIDE) the importer's object way
		{ "RA3Own", INI::parseBool, nullptr, offsetof(RA3FireWeaponCollideModuleData, m_ra3Own) },
		{ "RA3MustBeMoving", INI::parseBool, nullptr, offsetof(RA3FireWeaponCollideModuleData, m_ra3MustBeMoving) },
		{ "OnlyWhileMoving", INI::parseBool, nullptr, offsetof(RA3FireWeaponCollideModuleData, m_onlyWhileMoving) },
		{ "WhenBeingCrushed", INI::parseBool, nullptr, offsetof(RA3FireWeaponCollideModuleData, m_whenBeingCrushed) },
		{ "OnlyFrontCollides", INI::parseBool, nullptr, offsetof(RA3FireWeaponCollideModuleData, m_onlyFrontCollides) },
		{ "DisableWhileFiring", INI::parseBool, nullptr, offsetof(RA3FireWeaponCollideModuleData, m_disableWhileFiring) },
		{ "NotWhileAttacking", INI::parseBool, nullptr, offsetof(RA3FireWeaponCollideModuleData, m_notWhileAttacking) },
		{ "CheckWeaponAimDelta", INI::parseBool, nullptr, offsetof(RA3FireWeaponCollideModuleData, m_checkAimDelta) },
		{ "EnemiesOnly", INI::parseBool, nullptr, offsetof(RA3FireWeaponCollideModuleData, m_enemiesOnly) },
		{ "StanceOnlyForbiddenWhileStationary", INI::parseBool, nullptr, offsetof(RA3FireWeaponCollideModuleData, m_stanceOnlyWhileStationary) },
		{ "ForbiddenStance", INI::parseAsciiString, nullptr, offsetof(RA3FireWeaponCollideModuleData, m_forbiddenStance) },
		{ "FiringInterval", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3FireWeaponCollideModuleData, m_firingInterval) },
		{ "FiringIntervalR4", INI::parseUnsignedInt, nullptr, offsetof(RA3FireWeaponCollideModuleData, m_firingIntervalR4) },
		{ "DisableType", parseCollideDisableType, nullptr, offsetof(RA3FireWeaponCollideModuleData, m_disableType) },
		{ "DisableDuration", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3FireWeaponCollideModuleData, m_disableDuration) },
		{ "AimDirection", INI::parseAngleReal, nullptr, offsetof(RA3FireWeaponCollideModuleData, m_aimDirection) },
		{ "AcceptableAimDelta", INI::parseAngleReal, nullptr, offsetof(RA3FireWeaponCollideModuleData, m_acceptableAimDelta) },
		{ "TargetFilter", parseCollideFilter, nullptr, offsetof(RA3FireWeaponCollideModuleData, m_targetFilter) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3FireWeaponCollide::RA3FireWeaponCollide( Thing *thing, const ModuleData *moduleData ) : CollideModule( thing, moduleData ),
	m_fired(FALSE)
{
}

//-------------------------------------------------------------------------------------------------
RA3FireWeaponCollide::~RA3FireWeaponCollide()
{
}

//-------------------------------------------------------------------------------------------------
void RA3FireWeaponCollide::onCollide( Object *other, const Coord3D *, const Coord3D * )
{
	// CustomSageEngine (rules 4, E213 12-08, 9-4 BALLOON_COLLIDE) an object's own (RA3Own, the importer's only with CSE_RA3_BALLOON_COLLIDE_OLD
	// unset): 7A3350's way (ra3OwnCollide); not under rules 4, or with the switch =1 at play: nothing (the HEAD had no such module)
	if (getRA3FireWeaponCollideModuleData()->m_ra3Own)
	{
		if (ra3OwnOn())
			ra3OwnCollide(other);
		return;
	}
	const RA3FireWeaponCollideModuleData *d = getRA3FireWeaponCollideModuleData();
	Object *me = getObject();
	if (!other || !d->m_weapon || me->isEffectivelyDead() || other->isEffectivelyDead() || other->isKindOf(KINDOF_PROJECTILE))
		return;
	if (m_fired && d->m_fireOnce)
		return;
	Object *producer = TheGameLogic->findObjectByID(me->getProducerID());
	if (d->m_notProducer && other == producer)
		return;
	for (const AsciiString &st : d->m_requiredStatus)
		if (!RA3WeaponStatuses::isOn(me, st.str()))
			return;
	for (const AsciiString &st : d->m_forbiddenStatus)
		if (RA3WeaponStatuses::isOn(me, st.str()))
			return;
	m_fired = TRUE;
	// (CSE_RA3_EFFECTS=1: what it ran into, in the log)
	static const bool logEffects = getenv("CSE_RA3_EFFECTS") && getenv("CSE_RA3_EFFECTS")[0] == '1';
	if (logEffects)
		fprintf(stderr, "[ra3effects] frame %u %s %u ran into %s %u\n", TheGameLogic->getFrame(), me->getTemplate()->getName().str(),
			(unsigned)me->getID(), other->getTemplate()->getName().str(), (unsigned)other->getID());
	const Object *source = producer && !producer->isEffectivelyDead() ? producer : me;
	if (d->m_where == RA3FireWeaponCollideModuleData::AT_OBJECT)
		TheRA3WeaponStore->createAndForceFireTempWeapon(d->m_weapon, source, other);
	else
		TheWeaponStore->handleProjectileDetonation(d->m_weapon, source,
			d->m_where == RA3FireWeaponCollideModuleData::AT_POSITION ? other->getPosition() : me->getPosition(), WeaponBonusConditionFlags());
	// (2026-10-30, test5 f11156) it dies there, so what it does when it dies happens (the torpedo spread's
	// FX_WaterTorpedoExplosion, the white column of water: before, it was taken away without a death).
	// CSE_RA3_COLLIDE_KILL_OLD=1: taken away, as before
	const Bool killOld = CSE_LOGIC_ENV("CSE_RA3_COLLIDE_KILL_OLD") && CSE_LOGIC_ENV("CSE_RA3_COLLIDE_KILL_OLD")[0] == '1';
	if (d->m_destroySelf)
	{
		if (killOld)
			TheGameLogic->destroyObject(me);
		else
			me->kill();
	}
}

//-------------------------------------------------------------------------------------------------
Bool RA3FireWeaponCollide::ra3OwnOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_BALLOON_COLLIDE_OLD");
	return TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

/// (747260: 7138F0, 713950, then its nuggets, E1) its weapon may be fired at the other, dead or not. CSE_RA3_COLLIDE_FILTER_OLD=1, and Uprising's objects: at
/// nobody dead and at no projectile, and not when it is dead itself (unless it is being crushed)
static Bool mayFireAt( const Object *me, const Object *other, const WeaponTemplate *weapon, Bool beingCrushed )
{
	const Bool uprising = SageAssetManager::gameForEngineName( me->getTemplate()->getName().str() ) == Sage::Game::Uprising;
	if (uprising || !RA3ObjectExtension::isNew( CSE_LOGIC_ENV("CSE_RA3_COLLIDE_FILTER_OLD") ))
		return (beingCrushed || !me->isEffectivelyDead()) && !other->isEffectivelyDead() && !other->isKindOf( KINDOF_PROJECTILE );
	const RA3WeaponTemplate &its = RA3WeaponTemplate::of( weapon );
	return RA3WeaponSet::antiMaskTakes( weapon->getAntiMask(), other, its.getForbiddenAntiMask() ) && RA3WeaponEffectNugget::weaponTakes( its, me, other, FALSE ) &&
		!its.ra3EffectsRefuse( other, me, 0, FALSE );
}

static Bool crushesAnew()
{
	return !Sage::isUprisingData() && RA3ObjectExtension::isNew( CSE_LOGIC_ENV("CSE_RA3_CRUSH_REVENGE_OLD") );
}

/** (75CE20 -> 75CD30 with 2, then 78E220, E1) a rush over one that is frozen; else neither ENCLOSED nor INSIDE_GARRISON, its level above mine (716770, 716800), on
	* its way with a path or a quick one to me (755BD0, 6AF940). Then in either case my enemy, unless I am a VEHICLE without a crew; and fast enough.
	* CSE_RA3_CRUSHED_BY_OLD=1: by the crusher's own rule (its own side's too when it crushes those), and at a rush whoever it is */
static Bool isCrushedBy( Object *me, Object *it )
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_CRUSHED_BY_OLD");
	if (!(old != nullptr && old[0] == '1'))
	{
		if (!RA3WeaponStatuses::isOn( it, "UNDER_RUSH_ATTACK" ) || !RA3WeaponStatuses::isOn( me, "UNDER_FROZEN" ))
		{
			const UnsignedByte level = it->getCrusherLevel();
			if (RA3WeaponStatuses::isOn( me, "ENCLOSED" ) || RA3WeaponStatuses::isOn( me, "INSIDE_GARRISON" ) || level == 0 || me->getCrushableLevel() >= level)
				return FALSE;
			const AIUpdateInterface *ai = it->getAI();
			if (ai == nullptr || (!( RA3Push::stillMoving( it, FALSE ) && ai->getPath() != nullptr ) &&
				!RA3Pathfinder::get()->ra3QuickReach( "RA3FireWeaponCollide", it, ai->getPathfindLocoProps(), it->getPosition(), me->getPosition() )))
				return FALSE;
		}
		return ((me->isDisabledByType( DISABLED_UNMANNED ) && me->isKindOf( KINDOF_VEHICLE )) || it->getRelationship( me ) == ENEMIES) && RA3Crush::fastEnough( it );
	}
	if (!RA3WeaponStatuses::isOn( it, "UNDER_RUSH_ATTACK" ) || !RA3WeaponStatuses::isOn( me, "UNDER_FROZEN" ))
	{
		if (RA3WeaponStatuses::isOn( me, "ENCLOSED" ) || RA3WeaponStatuses::isOn( me, "INSIDE_GARRISON" ) || RA3Crush::statusForbids( it, me ) ||
			!RA3Crush::mayCrush( it, me, it->canCrushOrSquish( me, TEST_CRUSH_ONLY ) ))
			return FALSE;
		AIUpdateInterface *ai = it->getAI();
		if (ai == nullptr || (!( RA3Push::stillMoving( it, FALSE ) && ai->getPath() != nullptr ) &&
			!RA3Pathfinder::get()->ra3QuickReach( "RA3FireWeaponCollide", it, ai->getPathfindLocoProps(), it->getPosition(), me->getPosition() )))
			return FALSE;
	}
	return RA3Crush::fastEnough( it );
}

Bool RA3FireWeaponCollide::rauGrinderCollideOn()
{
	const char *compatOld = CSE_LOGIC_ENV("CSE_RAU_COMPAT_OLD");
	const char *grinderOld = CSE_LOGIC_ENV("CSE_RAU_GRINDER_COLLIDE_OLD");
	return !(compatOld && compatOld[0] == '1') && !(grinderOld && grinderOld[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, E213 12-08, the 12-07 order's 9-4: R48B-9 blb48 / MCA-7 / PPW-16; 7A3350, E1; the data E2) an object's own
	FireWeaponCollide (the balloon bomb's: JapanBalloonBombSuicideWeapon, FireOnce, DESTROY_SELF_ON_COLLIDE DO_NOT_COLLIDE_WITH_PRODUCER,
	OWNER_POSITION) in the collision's callback: only with an object (a collision with the ground has none: never); TARGET_MUST_BE_MOVING
	(RA3MustBeMoving): the other's speed above 0.1 (its locomotor's +56, the number the mover keeps: ra3LocomotorCurrentSpeed; no data has it);
	DO_NOT_COLLIDE_WITH_PRODUCER: not its producer (+0xE4); vt+88: its RequiredStatus / ForbiddenStatus, FireOnce once fired; the
	weapon at the other (747260: mayFireAt; its last argument 1: the clip is not asked about), its clip filled (719BF0) and its weapon, one of its own
	whose machine nothing moves, fired as this object (790D80), so always ready as a temporary one is; at once: at the other (TARGET_OBJECT), at the other's place (TARGET_POSITION) or at its own (OWNER_POSITION); fired (+0x20);
	DESTROY_SELF_ON_COLLIDE: kill(NORMAL) (ours not when its weapon has killed it already: the balloon's suicide weapon kills it
	SUICIDED, OnlyKillOwnerWhenTriggered). No relationship test (the original has none). Which pairs collide is not asked here: the contacts of
	RA3ContactManager (7B78D0), dead ones and projectiles as the others */
//-------------------------------------------------------------------------------------------------
void RA3FireWeaponCollide::ra3OwnCollide( Object *other )
{
	const RA3FireWeaponCollideModuleData *d = getRA3FireWeaponCollideModuleData();
	Object *me = getObject();
	if (other == nullptr || d->m_weapon == nullptr || !mayFireAt( me, other, d->m_weapon, d->m_whenBeingCrushed ))
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	const Bool rauExt = rauGrinderCollideOn();
	const UnsignedInt baseInterval = d->m_firingIntervalR4 > 0 ? d->m_firingIntervalR4 : d->m_firingInterval;
	if (rauExt && baseInterval > 0 && now < m_nextFireFrame)
		return;
	if (rauExt && d->m_enemiesOnly && me->getRelationship(other) != ENEMIES)
		return;
	if (d->m_whenBeingCrushed && !( crushesAnew() ? isCrushedBy( me, other ) : other->canCrushOrSquish( me, TEST_CRUSH_ONLY ) ))
		return;
	const Bool meMoving = RA3WeaponStatuses::isOn(me, "IS_MOVING") ||
	                      (me->getAI() != nullptr && me->getAI()->isMoving()) ||
	                      (me->getPhysics() != nullptr && me->getPhysics()->getVelocityMagnitude() > 0.05f);
	if (rauExt && d->m_onlyWhileMoving && !meMoving)
		return;
	if (d->m_ra3MustBeMoving)
	{
		// CustomSageEngine (rules 4, Route 1 R1-2 COLLIDE_MOVING_LOCO: 0x7A3350 TARGET_MUST_BE_MOVING checks AI + CurLocomotor + *(float*)(loco+56) > 0.1f, E1)
		const Bool rauWay = SageAssetManager::gameForEngineName(me->getTemplate()->getName().str()) == Sage::Game::Uprising;
		const char *locoOld = CSE_LOGIC_ENV("CSE_RA3_COLLIDE_MOVING_LOCO_OLD");
		const Bool ra3LocoSpeed = !rauWay && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(locoOld != nullptr && locoOld[0] == '1');
		const Bool otherMoving = ra3LocoSpeed
			? (RA3AIUpdateInterface::of(other) != nullptr && RA3AIUpdateInterface::of(other)->ra3LocomotorSpeedAbove(0.1f))
			: ((rauWay && (RA3WeaponStatuses::isOn(other, "IS_MOVING") ||
			               (other->getAI() != nullptr && other->getAI()->isMoving()))) ||
			   (other->getPhysics() != nullptr && other->getPhysics()->getVelocityMagnitude() > 0.1f));
		if (!otherMoving)
			return;
	}
	if (d->m_notProducer && other->getID() == me->getProducerID())
		return;
	// Uprising 0x007E8F60 (& 0x100): checks IS_ATTACKING (bit 24) | IS_RELOADING_WEAPON (bit 15) | IS_FIRING_WEAPON (bit 14)
	if (rauExt && d->m_notWhileAttacking &&
	    (me->testStatus(OBJECT_STATUS_IS_ATTACKING) || me->testStatus(OBJECT_STATUS_IS_FIRING_WEAPON) ||
	     RA3WeaponStatuses::isOn(me, "IS_ATTACKING") || RA3WeaponStatuses::isOn(me, "IS_RELOADING_WEAPON")))
		return;
	if (rauExt && d->m_forbiddenStance.isNotEmpty() && !(d->m_stanceOnlyWhileStationary && meMoving))
	{
		const Int forbid = RA3AIUpdateInterface::ra3StanceByName(d->m_forbiddenStance.str());
		if (forbid >= 0)
			if (const RA3StancesBehavior *sb = RA3StancesBehavior::of(me))
				if (sb->currentStance() == forbid)
					return;
	}
	if (rauExt && d->m_targetFilter.isSet() && !d->m_targetFilter.matches(other, me))
		return;
	if (rauExt && (d->m_onlyFrontCollides || d->m_checkAimDelta))
	{
		const Real dx = other->getPosition()->x - me->getPosition()->x;
		const Real dy = other->getPosition()->y - me->getPosition()->y;
		if (d->m_onlyFrontCollides)
		{
			const Real fx = DETMATH_cosf(me->getOrientation()), fy = DETMATH_sinf(me->getOrientation());
			if (dx * fx + dy * fy < 0.0f)
				return;
		}
		if (d->m_checkAimDelta && (dx * dx + dy * dy > 1e-4f))
		{
			const Real toOther = DETMATH_atan2f(dy, dx);
			Real diff = toOther - (me->getOrientation() + d->m_aimDirection);
			while (diff > PI) diff -= 2.0f * PI;
			while (diff < -PI) diff += 2.0f * PI;
			const Real tol = d->m_acceptableAimDelta > 0.087266f ? d->m_acceptableAimDelta : 0.087266f;
			if (fabsf(diff) > tol)
				return;
		}
	}
	for (const AsciiString &st : d->m_requiredStatus)
		if (!RA3WeaponStatuses::isOn(me, st.str()))
			return;
	for (const AsciiString &st : d->m_forbiddenStatus)
		if (RA3WeaponStatuses::isOn(me, st.str()))
			return;
	if (m_fired && d->m_fireOnce)
		return;
	// (CSE_RA3_BALLOON_LOG=1, prints only: diag/e213/tools/chkballoon.py)
	static const Bool log = getenv("CSE_RA3_BALLOON_LOG") && getenv("CSE_RA3_BALLOON_LOG")[0] == '1';
	if (log)
		fprintf(stderr, "[ra3balloon] f%u %s %u collide %s %u fire %d z %.4f\n", TheGameLogic->getFrame(), me->getTemplate()->getName().str(),
			(unsigned)me->getID(), other->getTemplate()->getName().str(), (unsigned)other->getID(), (int)d->m_where, (double)me->getPosition()->z);
	if (d->m_where == RA3FireWeaponCollideModuleData::AT_OBJECT)
		TheRA3WeaponStore->createAndForceFireTempWeapon(d->m_weapon, me, other);
	else
		TheWeaponStore->handleProjectileDetonation(d->m_weapon, me,
			d->m_where == RA3FireWeaponCollideModuleData::AT_POSITION ? other->getPosition() : me->getPosition(), WeaponBonusConditionFlags());
	m_fired = TRUE;
	if (rauExt && baseInterval > 0)
	{
		Real rofMult = 1.0f;
		if (const SageAttributeModifierPool *pool = SageAttributeModifierPool::of(me))
		{
			Real fold = 1.0f;
			if (pool->fold(SageAttributeModifierPool::RATE_OF_FIRE, fold) && fold > 0.01f)
				rofMult = fold;
		}
		const UnsignedInt effInterval = std::max<UnsignedInt>(1u, (UnsignedInt)((Real)baseInterval / rofMult));
		m_nextFireFrame = now + effInterval;
	}
	if (rauExt && d->m_disableWhileFiring && d->m_disableDuration > 0 && !me->isEffectivelyDead())
	{
		const UnsignedInt until = now + d->m_disableDuration;
		if (d->m_disableType == -2)
		{
			if (RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(me))
				ai->ra3StartFreeze(until);
		}
		else if (d->m_disableType >= 0 && me->getDisabledUntil((DisabledType)d->m_disableType) < until)
		{
			me->setDisabledUntil((DisabledType)d->m_disableType, until);
		}
	}
	if (d->m_destroySelf && !me->isEffectivelyDead())
		me->kill();
	if (log)
		fprintf(stderr, "[ra3balloon] f%u %s %u collide done dead %d\n", TheGameLogic->getFrame(), me->getTemplate()->getName().str(),
			(unsigned)me->getID(), (int)me->isEffectivelyDead());
}

//-------------------------------------------------------------------------------------------------
void RA3FireWeaponCollide::onCrushed( Object *victim, Object *crusher )
{
	if (victim == nullptr)
		return;
	static const NameKeyType key = NAMEKEY("RA3FireWeaponCollide");
	for (BehaviorModule **m = victim->getBehaviorModules(); m && *m; ++m)
	{
		if ((*m)->getModuleNameKey() != key)
			continue;
		RA3FireWeaponCollide *fwc = static_cast<RA3FireWeaponCollide *>(*m);
		const RA3FireWeaponCollideModuleData *d = fwc->getRA3FireWeaponCollideModuleData();
		if (!d->m_whenBeingCrushed || d->m_weapon == nullptr || (fwc->m_fired && d->m_fireOnce))
			continue;
		if (crusher != nullptr && !crusher->isEffectivelyDead())
		{
			fwc->ra3OwnCollide(crusher);
			if (fwc->m_fired)
				continue;
		}
		if (d->m_ra3Own && crushesAnew())
			continue;	// (7A3350: in the collision or not at all. Here because the crusher's side may be told of the two first and kill it)
		Bool ok = TRUE;
		for (const AsciiString &st : d->m_requiredStatus)
			if (!RA3WeaponStatuses::isOn(victim, st.str()))
				ok = FALSE;
		for (const AsciiString &st : d->m_forbiddenStatus)
			if (RA3WeaponStatuses::isOn(victim, st.str()))
				ok = FALSE;
		if (!ok)
			continue;
		if (d->m_where == RA3FireWeaponCollideModuleData::AT_OBJECT && crusher != nullptr && !crusher->isEffectivelyDead())
			TheRA3WeaponStore->createAndForceFireTempWeapon(d->m_weapon, victim, crusher);
		else
			TheWeaponStore->handleProjectileDetonation(d->m_weapon, victim,
				(d->m_where == RA3FireWeaponCollideModuleData::AT_POSITION && crusher != nullptr) ? crusher->getPosition() : victim->getPosition(),
				WeaponBonusConditionFlags());
		fwc->m_fired = TRUE;
	}
}

//-------------------------------------------------------------------------------------------------
void RA3FireWeaponCollide::crc( Xfer *xfer )
{
	CollideModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version: whether it has gone off */
//-------------------------------------------------------------------------------------------------
void RA3FireWeaponCollide::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 2;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	CollideModule::xfer( xfer );
	xfer->xferBool( &m_fired );
	if (version >= 2)
		xfer->xferUnsignedInt( &m_nextFireFrame );
}

//-------------------------------------------------------------------------------------------------
void RA3FireWeaponCollide::loadPostProcess()
{
	CollideModule::loadPostProcess();
}
