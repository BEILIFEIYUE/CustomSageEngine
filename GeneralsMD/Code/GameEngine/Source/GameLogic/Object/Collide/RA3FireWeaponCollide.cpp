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
#include "Common/GlobalData.h"	// OpenCNC (rules 4, E213 12-08, 9-4 BALLOON_COLLIDE) its switch
#include "GameLogic/AIPathfind.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/RA3StancesBehavior.h"
#include "WWMath/DetMath.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>

//-------------------------------------------------------------------------------------------------
static void parseCollideFilter(INI *ini, void *, void *store, const void *)
{
	static_cast<WeaponObjectFilter *>(store)->parse(ini);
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
		// OpenCNC (rules 4, E213 12-08, 9-4 BALLOON_COLLIDE) the importer's object way
		{ "RA3Own", INI::parseBool, nullptr, offsetof(RA3FireWeaponCollideModuleData, m_ra3Own) },
		{ "RA3MustBeMoving", INI::parseBool, nullptr, offsetof(RA3FireWeaponCollideModuleData, m_ra3MustBeMoving) },
		{ "OnlyWhileMoving", INI::parseBool, nullptr, offsetof(RA3FireWeaponCollideModuleData, m_onlyWhileMoving) },
		{ "OnlyFrontCollides", INI::parseBool, nullptr, offsetof(RA3FireWeaponCollideModuleData, m_onlyFrontCollides) },
		{ "NotWhileAttacking", INI::parseBool, nullptr, offsetof(RA3FireWeaponCollideModuleData, m_notWhileAttacking) },
		{ "CheckWeaponAimDelta", INI::parseBool, nullptr, offsetof(RA3FireWeaponCollideModuleData, m_checkAimDelta) },
		{ "EnemiesOnly", INI::parseBool, nullptr, offsetof(RA3FireWeaponCollideModuleData, m_enemiesOnly) },
		{ "StanceOnlyForbiddenWhileStationary", INI::parseBool, nullptr, offsetof(RA3FireWeaponCollideModuleData, m_stanceOnlyWhileStationary) },
		{ "ForbiddenStance", INI::parseAsciiString, nullptr, offsetof(RA3FireWeaponCollideModuleData, m_forbiddenStance) },
		{ "FiringInterval", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3FireWeaponCollideModuleData, m_firingInterval) },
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
	// OpenCNC (rules 4, E213 12-08, 9-4 BALLOON_COLLIDE) an object's own (RA3Own, the importer's only with GGC_RA3_BALLOON_COLLIDE_OLD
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
	// (GGC_RA3_EFFECTS=1: what it ran into, in the log)
	static const bool logEffects = getenv("GGC_RA3_EFFECTS") && getenv("GGC_RA3_EFFECTS")[0] == '1';
	if (logEffects)
		fprintf(stderr, "[ra3effects] frame %u %s %u ran into %s %u\n", TheGameLogic->getFrame(), me->getTemplate()->getName().str(),
			(unsigned)me->getID(), other->getTemplate()->getName().str(), (unsigned)other->getID());
	const Object *source = producer && !producer->isEffectivelyDead() ? producer : me;
	if (d->m_where == RA3FireWeaponCollideModuleData::AT_OBJECT)
		TheWeaponStore->createAndForceFireTempWeapon(d->m_weapon, source, other);
	else
		TheWeaponStore->handleProjectileDetonation(d->m_weapon, source,
			d->m_where == RA3FireWeaponCollideModuleData::AT_POSITION ? other->getPosition() : me->getPosition(), WeaponBonusConditionFlags());
	// (2026-10-30, test5 f11156) it dies there, so what it does when it dies happens (the torpedo spread's
	// FX_WaterTorpedoExplosion, the white column of water: before, it was taken away without a death).
	// GGC_RA3_COLLIDE_KILL_OLD=1: taken away, as before
	const Bool killOld = GGC_LOGIC_ENV("GGC_RA3_COLLIDE_KILL_OLD") && GGC_LOGIC_ENV("GGC_RA3_COLLIDE_KILL_OLD")[0] == '1';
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
	const char *v = GGC_LOGIC_ENV("GGC_RA3_BALLOON_COLLIDE_OLD");
	return TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E213 12-08, the 12-07 order's 9-4: R48B-9 blb48 / MCA-7 / PPW-16; 7A3350, E1; the data E2) an object's own
	FireWeaponCollide (the balloon bomb's: JapanBalloonBombSuicideWeapon, FireOnce, DESTROY_SELF_ON_COLLIDE DO_NOT_COLLIDE_WITH_PRODUCER,
	OWNER_POSITION) in the collision's callback: only with an object (a collision with the ground has none: never); TARGET_MUST_BE_MOVING
	(RA3MustBeMoving): the other's speed above 0.1 (STAND-IN: ours a logic frame's, the original's unit E0; no data has it);
	DO_NOT_COLLIDE_WITH_PRODUCER: not its producer (+0xE4); vt+88: its RequiredStatus / ForbiddenStatus, FireOnce once fired; the
	weapon's readiness (747260: STAND-IN, ours a temporary weapon, always ready); then its weapon fired as this object (790D80), at
	once: at the other (TARGET_OBJECT), at the other's place (TARGET_POSITION) or at its own (OWNER_POSITION); fired (+0x20);
	DESTROY_SELF_ON_COLLIDE: kill(NORMAL) (ours not when its weapon has killed it already: the balloon's suicide weapon kills it
	SUICIDED, OnlyKillOwnerWhenTriggered). No relationship test (the original has none). STAND-IN: which pairs collide (our
	partition's; the original's E0), a dead one or a projectile as the other left out (the HEAD's way) */
//-------------------------------------------------------------------------------------------------
void RA3FireWeaponCollide::ra3OwnCollide( Object *other )
{
	const RA3FireWeaponCollideModuleData *d = getRA3FireWeaponCollideModuleData();
	Object *me = getObject();
	if (other == nullptr || d->m_weapon == nullptr || me->isEffectivelyDead() || other->isEffectivelyDead() || other->isKindOf(KINDOF_PROJECTILE))
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	if (d->m_firingInterval > 0 && now < m_nextFireFrame)
		return;
	if (d->m_enemiesOnly && me->getRelationship(other) != ENEMIES)
		return;
	const Bool meMoving = RA3WeaponStatuses::isOn(me, "IS_MOVING") ||
	                      (me->getAI() != nullptr && me->getAI()->isMoving()) ||
	                      (me->getPhysics() != nullptr && me->getPhysics()->getVelocityMagnitude() > 0.05f);
	if (d->m_onlyWhileMoving && !meMoving)
		return;
	if (d->m_ra3MustBeMoving)
	{
		// (E265M 12-16) the Uprising merge's IS_MOVING / isMoving: for an Uprising object's collide only (a Red Alert 3 one's:
		// the other's speed alone, as before the merge)
		const Bool rauWay = SageAssetManager::gameForEngineName(me->getTemplate()->getName().str()) == Sage::Game::Uprising;
		const Bool otherMoving = (rauWay && (RA3WeaponStatuses::isOn(other, "IS_MOVING") ||
								 (other->getAI() != nullptr && other->getAI()->isMoving()))) ||
		                         (other->getPhysics() != nullptr && other->getPhysics()->getVelocityMagnitude() > 0.1f);
		if (!otherMoving)
			return;
	}
	if (d->m_notProducer && other->getID() == me->getProducerID())
		return;
	if (d->m_notWhileAttacking && (me->testStatus(OBJECT_STATUS_IS_FIRING_WEAPON) || me->testStatus(OBJECT_STATUS_IS_AIMING_WEAPON)))
		return;
	if (d->m_forbiddenStance.isNotEmpty() && !(d->m_stanceOnlyWhileStationary && meMoving))
	{
		const Int forbid = AIUpdateInterface::ra3StanceByName(d->m_forbiddenStance.str());
		if (forbid >= 0)
			if (const RA3StancesBehavior *sb = RA3StancesBehavior::of(me))
				if (sb->currentStance() == forbid)
					return;
	}
	if (d->m_targetFilter.isSet() && !d->m_targetFilter.matches(other, me))
		return;
	if (d->m_onlyFrontCollides || d->m_checkAimDelta)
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
	// (GGC_RA3_BALLOON_LOG=1, prints only: diag/e213/tools/chkballoon.py)
	static const Bool log = getenv("GGC_RA3_BALLOON_LOG") && getenv("GGC_RA3_BALLOON_LOG")[0] == '1';
	if (log)
		fprintf(stderr, "[ra3balloon] f%u %s %u collide %s %u fire %d z %.4f\n", TheGameLogic->getFrame(), me->getTemplate()->getName().str(),
			(unsigned)me->getID(), other->getTemplate()->getName().str(), (unsigned)other->getID(), (int)d->m_where, (double)me->getPosition()->z);
	if (d->m_where == RA3FireWeaponCollideModuleData::AT_OBJECT)
		TheWeaponStore->createAndForceFireTempWeapon(d->m_weapon, me, other);
	else
		TheWeaponStore->handleProjectileDetonation(d->m_weapon, me,
			d->m_where == RA3FireWeaponCollideModuleData::AT_POSITION ? other->getPosition() : me->getPosition(), WeaponBonusConditionFlags());
	m_fired = TRUE;
	if (d->m_firingInterval > 0)
		m_nextFireFrame = now + d->m_firingInterval;
	if (d->m_destroySelf && !me->isEffectivelyDead())
		me->kill();
	if (log)
		fprintf(stderr, "[ra3balloon] f%u %s %u collide done dead %d\n", TheGameLogic->getFrame(), me->getTemplate()->getName().str(),
			(unsigned)me->getID(), (int)me->isEffectivelyDead());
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
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	CollideModule::xfer( xfer );
	xfer->xferBool( &m_fired );
}

//-------------------------------------------------------------------------------------------------
void RA3FireWeaponCollide::loadPostProcess()
{
	CollideModule::loadPostProcess();
}
