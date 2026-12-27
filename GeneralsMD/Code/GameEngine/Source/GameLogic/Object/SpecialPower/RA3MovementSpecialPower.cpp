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

// RA3MovementSpecialPower.cpp -- Red Alert 3's MovementSpecialPower (1:1 unified module)

#include "PreRTS.h"

#define DEFINE_LOCOMOTORSET_NAMES

#include "Common/SageGame.h"
#include "GameLogic/Module/SageAttributeModifierPool.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/RA3Object/RA3GeometryInfo.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/Module/RA3MovementSpecialPower.h"

#include "Common/BitFlagsIO.h"
#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "Common/NameKeyGenerator.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameLogic/AI.h"
#include "GameLogic/Damage.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/RA3PhysicsBehavior.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3Orders.h"
#include "GameLogic/RA3ContactManager.h"
#include "GameLogic/RA3PushGame.h"
#include "GameLogic/RA3SpecialPowerTemplate.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/WeaponEffect.h"
#include "GameLogic/RA3Weapon/RA3Weapon.h"
#include "GameLogic/RA3Weapon/RA3WeaponSet.h"

#include <cfloat>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace
{
void parseLocomotorSet(INI *, void *, void *store, const void *)
{
	const char *token = INI::getNextToken();
	Int *set = static_cast<Int *>(store);
	*set = -1;
	for (Int i = 0; TheLocomotorSetNames[i]; ++i)
		if (stricmp(token, TheLocomotorSetNames[i]) == 0)
			*set = i;
}

void parseMovementCanAffectFilter(INI *ini, void *instance, void *store, const void *)
{
	static_cast<RA3MovementSpecialPowerModuleData *>(instance)->m_spData.m_hasCanAffectFilter = TRUE;
	static_cast<RA3ObjectFilter *>(store)->parse(ini);
}

Bool ra3ExitParalyzeOn()
{
	if (!TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_MOVE_EXIT_PARALYZE_OLD");
	return !(old != nullptr && old[0] == '1');
}

bool ra3RamLog()
{
	static const bool on = getenv("GGC_RA3_ABILITY") != nullptr && getenv("GGC_RA3_ABILITY")[0] == '1';
	return on;
}

void setStatus(Object *obj, const AsciiString &status, Bool on)
{
	RA3WeaponStatuses::setByData(obj, status.str(), on);
}
} // namespace

//-------------------------------------------------------------------------------------------------
RA3MovementSpecialPowerModuleData::RA3MovementSpecialPowerModuleData()
{
	m_spData.m_updateModuleStartsAttack = TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3MovementSpecialPowerModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "RA3CanAffectFilter", parseMovementCanAffectFilter, nullptr, offsetof(RA3MovementSpecialPowerModuleData, m_spData.m_canAffectFilter) },
		{ "Targeted", INI::parseBool, nullptr, offsetof(RA3MovementSpecialPowerModuleData, m_targeted) },
		{ "Duration", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3MovementSpecialPowerModuleData, m_duration) },
		{ "BusyDurationOnExit", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3MovementSpecialPowerModuleData, m_busyOnExit) },
		{ "Conditions", ModelConditionFlags::parseFromINI, nullptr, offsetof(RA3MovementSpecialPowerModuleData, m_conditions) },
		{ "Status", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3MovementSpecialPowerModuleData, m_statuses) },
		{ "LocomotorSet", parseLocomotorSet, nullptr, offsetof(RA3MovementSpecialPowerModuleData, m_locomotorSet) },
		{ "CollisionBounceHeight", INI::parseReal, nullptr, offsetof(RA3MovementSpecialPowerModuleData, m_ra3BounceHeight) },
		{ "CollisionBounceDistance", INI::parseReal, nullptr, offsetof(RA3MovementSpecialPowerModuleData, m_ra3BounceDistance) },
		{ "CollisionBounceSpeedScalar", INI::parseReal, nullptr, offsetof(RA3MovementSpecialPowerModuleData, m_ra3BounceSpeedScalar) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);

	MultiIniFieldParse spParse;
	RA3SpecialPowerModuleData::buildFieldParse(spParse);
	for (Int i = 0; i < spParse.getCount(); ++i)
		p.add(spParse.getNthFieldParse(i), (UnsignedInt)offsetof(RA3MovementSpecialPowerModuleData, m_spData) + spParse.getNthExtraOffset(i));
}

//-------------------------------------------------------------------------------------------------
RA3MovementSpecialPower::RA3MovementSpecialPower( Thing *thing, const ModuleData *moduleData )
	: UpdateModule( thing, moduleData ),
	  m_spHelper(nullptr), m_state(STATE_IDLE), m_target(INVALID_ID), m_stateEnd(0),
	  m_nextOrder(0), m_ordered(FALSE)
{
	m_spHelper = newInstance(RA3SpecialPowerModule)(thing, &getRA3MovementSpecialPowerModuleData()->m_spData);
	m_targetPos.zero();
	setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
}

//-------------------------------------------------------------------------------------------------
RA3MovementSpecialPower::~RA3MovementSpecialPower()
{
	ra3Arm(FALSE);
	if (m_spHelper != nullptr)
	{
		deleteInstance(m_spHelper);
		m_spHelper = nullptr;
	}
}

//-------------------------------------------------------------------------------------------------
Int RA3MovementSpecialPower::s_ra3Rams = 0;
std::vector<ObjectID> RA3MovementSpecialPower::s_ra3RamIDs;

//-------------------------------------------------------------------------------------------------
Bool RA3MovementSpecialPower::ra3RamCollideFireOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_RAM_COLLIDE_FIRE_OLD");
	return TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

Bool RA3MovementSpecialPower::ra3RamMoveObjectOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_RAM_MOVE_OBJECT_OLD");
	return TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

Bool RA3MovementSpecialPower::ra3RamBounceOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_RAM_BOUNCE_OLD");
	return TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

Bool RA3MovementSpecialPower::ra3RamContactPairOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_RAM_CONTACT_PAIR_OLD");
	return TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
Bool RA3MovementSpecialPower::ra3MovesToObject() const
{
	if (!m_ra3Counted || !ra3RamMoveObjectOn())
		return FALSE;
	const Object *t = TheGameLogic->findObjectByID(m_target);
	return t != nullptr && !t->isEffectivelyDead() && !t->isKindOf(KINDOF_STRUCTURE);
}

//-------------------------------------------------------------------------------------------------
Bool RA3MovementSpecialPower::ra3PairMeets( Object *target )
{
	Object *obj = getObject();
	if (target == nullptr || ThePartitionManager == nullptr)
		return FALSE;
	if (obj->getStatusBits().test( OBJECT_STATUS_NO_COLLISIONS ) || target->getStatusBits().test( OBJECT_STATUS_NO_COLLISIONS ))
		return FALSE;
	if (ThePartitionManager->isColliding( obj, target ))
		return TRUE;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_PART_CONTACT_OLD");
	if (!(old != nullptr && old[0] == '1'))
		return RA3ContactManager::meet( obj, target, 2 );
	return RA3Push::contactBound( obj, target );
}

//-------------------------------------------------------------------------------------------------
void RA3MovementSpecialPower::ra3SweepRams()
{
	if (s_ra3Rams <= 0 || s_ra3RamIDs.empty() || !ra3RamContactPairOn())
		return;
	static const NameKeyType key = NAMEKEY("RA3MovementSpecialPower");
	const std::vector<ObjectID> ids = s_ra3RamIDs;
	const UnsignedInt now = TheGameLogic->getFrame();
	for (ObjectID id : ids)
	{
		Object *obj = TheGameLogic->findObjectByID(id);
		if (obj == nullptr || obj->isEffectivelyDead())
			continue;
		RA3MovementSpecialPower *ram = static_cast<RA3MovementSpecialPower *>(obj->findUpdateModule(key));
		if (ram == nullptr || !ram->m_ra3Counted || ram->m_state != STATE_MOVING || ram->m_ra3ContactFrame == now)
			continue;
		Object *t = TheGameLogic->findObjectByID(ram->m_target);
		if (t == nullptr || t->isEffectivelyDead() || !ram->ra3PairMeets(t))
			continue;
		if (ra3RamLog())
		{
			const Real dx = t->getPosition()->x - obj->getPosition()->x, dy = t->getPosition()->y - obj->getPosition()->y;
			fprintf(stderr, "[ra3ability] frame %u %s %u: its own pair with %u meets at %.1f (not in the partition's contacts this frame)\n", now,
				obj->getTemplate()->getName().str(), (unsigned)id, (unsigned)t->getID(), sqrt((double)(dx * dx + dy * dy)));
		}
		ram->ra3Contact(t);
	}
}

//-------------------------------------------------------------------------------------------------
void RA3MovementSpecialPower::ra3Bounce()
{
	if (!ra3RamBounceOn())
		return;
	const RA3MovementSpecialPowerModuleData *d = getRA3MovementSpecialPowerModuleData();
	Object *obj = getObject();
	RA3PhysicsBehavior *phys = RA3PhysicsBehavior::of(obj);
	AIUpdateInterface *ai = obj->getAI();
	if (phys == nullptr || ai == nullptr || !RA3PhysicsBehavior::ra3Ballistic(obj) || obj->isEffectivelyDead())
		return;
	const Coord3D here = *obj->getPosition();
	const Real ang = obj->getOrientation();
	Coord3D to = here;
	to.x -= (Real)cos((double)ang) * d->m_ra3BounceDistance;
	to.y -= (Real)sin((double)ang) * d->m_ra3BounceDistance;
	if (TheAI != nullptr && TheAI->pathfinder() != nullptr)
		RA3Pathfinder::get()->adjustGoalNearestRA3(obj, ai->getPathfindLocoProps(), &to, FALSE);
	const Real groundHere = TheTerrainLogic->getGroundHeight(here.x, here.y);
	to.z = here.z - groundHere > 1.0f ? here.z : TheTerrainLogic->getGroundHeight(to.x, to.y);
	Real speed = d->m_ra3BounceSpeedScalar * 99999.0f;
	speed = speed < 5.0f ? 5.0f : (speed > 20.0f ? 20.0f : speed);
	const Bool thrown = phys->ra3LaunchCurve(to, d->m_ra3BounceHeight, speed, nullptr, nullptr);
	if (ra3RamLog())
		fprintf(stderr, "[ra3ability] frame %u %s %u: the 4th contact's back-off (757840): from %.1f %.1f %.1f to %.1f %.1f %.1f, apex %.1f, "
			"speed %.1f%s\n", TheGameLogic->getFrame(), obj->getTemplate()->getName().str(), (unsigned)obj->getID(), here.x, here.y, here.z,
			to.x, to.y, to.z, d->m_ra3BounceHeight, speed, thrown ? "" : " (not thrown: contained)");
}

//-------------------------------------------------------------------------------------------------
static Int s_ra3Listeners = 0;		///< how many are on their way: without one no contact is looked at

void RA3MovementSpecialPower::ra3Listen( Bool on )
{
	if (on != m_ra3Listens)
		s_ra3Listeners += on ? 1 : -1;
	m_ra3Listens = on;
}

//-------------------------------------------------------------------------------------------------
void RA3MovementSpecialPower::ra3Arm( Bool on )
{
	if (!on)
		ra3Listen(FALSE);
	if (on == m_ra3Counted)
		return;
	m_ra3Counted = on;
	s_ra3Rams += on ? 1 : -1;
	if (on)
	{
		m_ra3ArmedID = getObject()->getID();
		s_ra3RamIDs.insert(std::lower_bound(s_ra3RamIDs.begin(), s_ra3RamIDs.end(), m_ra3ArmedID), m_ra3ArmedID);
	}
	else
	{
		std::vector<ObjectID>::iterator it = std::find(s_ra3RamIDs.begin(), s_ra3RamIDs.end(), m_ra3ArmedID);
		if (it != s_ra3RamIDs.end())
			s_ra3RamIDs.erase(it);
		m_ra3ArmedID = INVALID_ID;
	}
}

//-------------------------------------------------------------------------------------------------
void RA3MovementSpecialPower::ra3OnContact( Object *obj, Object *other )
{
	if ((s_ra3Rams <= 0 && s_ra3Listeners <= 0) || obj == nullptr || other == nullptr || obj == other)
		return;
	static const NameKeyType key = NAMEKEY("RA3MovementSpecialPower");
	RA3MovementSpecialPower *ram = static_cast<RA3MovementSpecialPower *>(obj->findUpdateModule(key));
	if (ram == nullptr || (ram->m_ra3Listens && ram->ra3Shatters(other)))
		return;
	if (ram->m_ra3Counted)
		ram->ra3Contact(other);
}

//-------------------------------------------------------------------------------------------------
static void dieWhole( Object *victim, DamageType how, DeathType death, ObjectID by )
{
	DamageInfo blow;
	blow.in.m_damageType = how;
	blow.in.m_deathType = death;
	blow.in.m_sourceID = by;
	blow.in.m_amount = victim->getBodyModule() != nullptr ? victim->getBodyModule()->getMaxHealth() : 0.0f;
	blow.in.m_kill = TRUE;
	victim->attemptDamage( &blow );
}

/// GGC_RA3_RAM_FROZEN_OLD=1: neither
Bool RA3MovementSpecialPower::ra3Shatters( Object *other )
{
	Object *obj = getObject();
	if (m_state != STATE_MOVING || obj->isEffectivelyDead() || other->isEffectivelyDead()
		|| !RA3ObjectExtension::isNew( GGC_LOGIC_ENV("GGC_RA3_RAM_FROZEN_OLD") ))
		return FALSE;
	if (RA3WeaponStatuses::isOn( other, "UNDER_FROZEN" ))
	{
		const Bool wasTarget = other->getID() == m_target;
		dieWhole( other, DAMAGE_CRUSH, DEATH_CRUSHED, obj->getID() );
		if (wasTarget && m_ticks > 0)
			stopMoving();
		else if (wasTarget)
			endMovement();
		return TRUE;
	}
	if (RA3WeaponStatuses::isOn( obj, "SHRUNK" ) && other->isKindOf( KINDOF_STRUCTURE ))
	{
		const Int explosive = DamageTypeFlags::getSingleBitFromName( "EXPLOSIVE" );
		dieWhole( obj, explosive >= 0 ? static_cast<DamageType>(explosive) : DAMAGE_EXPLOSION, DEATH_EXPLODED, INVALID_ID );
		return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
void RA3MovementSpecialPower::ra3Contact( Object *other )
{
	Object *obj = getObject();
	if (ra3Shatters( other ))
		return;
	if (m_state != STATE_MOVING || other->getID() != m_target || obj->isEffectivelyDead())
		return;
	if (ra3RamContactPairOn())
	{
		if (m_ra3ContactFrame == TheGameLogic->getFrame())
			return;
		m_ra3ContactFrame = TheGameLogic->getFrame();
	}
	// (7C8940: 6DB500 with 1, E1 + E2) its next look, 7C8870, comes in the next frame, then every tenth of Duration from there: each contact takes one of
	// the ten looks early, and the ram is over that much sooner. GGC_RA3_RAM_CONTACT_WAKE_OLD=1: the looks as they were
	if (m_ticks > 0 && RA3ObjectExtension::isNew(GGC_LOGIC_ENV("GGC_RA3_RAM_CONTACT_WAKE_OLD")))
		setWakeFrame(obj, UPDATE_SLEEP(1));
	if (m_ra3Fire)
	{
		m_ra3Fire = FALSE;
		Weapon *w = obj->getCurrentWeapon();
		if (ra3RamLog())
			fprintf(stderr, "[ra3ability] frame %u %s %u rams %s %u: its first contact, %s fired straight at it (7C8940)\n", TheGameLogic->getFrame(),
				obj->getTemplate()->getName().str(), (unsigned)obj->getID(), other->getTemplate()->getName().str(), (unsigned)other->getID(),
				w != nullptr ? w->getName().str() : "(no weapon)");
		RA3StraightShot ra3Straight(other->getID());
		if (w != nullptr && !other->isEffectivelyDead())
			RA3Weapon::orNone(w).ra3FireStraight(obj, obj->getID(), other->getID(), other->getPosition());
	}
	++m_ra3Hits;
	if (ra3RamLog())
		fprintf(stderr, "[ra3ability] frame %u %s %u: contact %d with its target\n", TheGameLogic->getFrame(), obj->getTemplate()->getName().str(),
			(unsigned)obj->getID(), (int)m_ra3Hits);
	if (m_ra3Hits > 3)
	{
		if (ra3RamLog())
			fprintf(stderr, "[ra3ability] frame %u %s %u: the ram ends at its 4th contact\n", TheGameLogic->getFrame(),
				obj->getTemplate()->getName().str(), (unsigned)obj->getID());
		ra3Bounce();
		if (m_ticks > 0)		// (7C8940 -> 71FF00, 7B58F0)
		{
			if (AIUpdateInterface *ai = obj->getAI())
				RA3Orders::aiIdle(ai, RA3Orders::ORIGIN_ABILITY, CMD_FROM_AI);
			stopMoving();
		}
		else
			endMovement();
	}
}

//-------------------------------------------------------------------------------------------------
void RA3MovementSpecialPower::apply( Bool on )
{
	const RA3MovementSpecialPowerModuleData *d = getRA3MovementSpecialPowerModuleData();
	Object *obj = getObject();
	if (d->m_conditions.any())
	{
		if (on)
			obj->setModelConditionFlags(d->m_conditions);
		else
			obj->clearModelConditionFlags(d->m_conditions);
	}
	for (const AsciiString &st : d->m_statuses)
		setStatus(obj, st, on);
	if (d->m_locomotorSet >= 0)
		if (AIUpdateInterface *ai = obj->getAI())
		{
			ai->chooseLocomotorSet(on ? (LocomotorSetType)d->m_locomotorSet : LOCOMOTORSET_NORMAL);
			ai->wakeAIUpNow();
		}
}

//-------------------------------------------------------------------------------------------------
Bool RA3MovementSpecialPower::initiateIntentToDoSpecialPower( const RA3SpecialPowerTemplate *specialPowerTemplate,
	const Object *targetObj, const Coord3D *targetPos, const Waypoint *, UnsignedInt )
{
	const RA3MovementSpecialPowerModuleData *d = getRA3MovementSpecialPowerModuleData();
	if (!specialPowerTemplate || specialPowerTemplate != d->m_spData.m_specialPowerTemplate || m_state != STATE_IDLE)
		return FALSE;
	if (moves112On())
	{
		startMoving(targetObj, targetPos);
		return TRUE;
	}
	if (d->m_targeted && !targetObj && !targetPos)
		return FALSE;
	Object *obj = getObject();
	const UnsignedInt now = TheGameLogic->getFrame();
	m_target = targetObj ? targetObj->getID() : INVALID_ID;
	m_targetPos = targetObj ? *targetObj->getPosition() : targetPos ? *targetPos : *obj->getPosition();
	m_state = STATE_MOVING;
	m_stateEnd = now + d->m_duration;
	m_nextOrder = now;
	m_ordered = FALSE;
	m_ra3Hits = 0;
	ra3Arm(d->m_targeted && targetObj != nullptr && ra3RamCollideFireOn());
	m_ra3Fire = m_ra3Counted;
	ra3Listen(TRUE);
	apply(TRUE);
	markSpecialPowerTriggered(&m_targetPos);
	setWakeFrame(obj, UPDATE_SLEEP_NONE);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3MovementSpecialPower::endMovement()
{
	const RA3MovementSpecialPowerModuleData *d = getRA3MovementSpecialPowerModuleData();
	ra3Arm(FALSE);
	apply(FALSE);
	const Bool ra3NoIdle = m_ra3EndNoIdle;
	m_ra3EndNoIdle = FALSE;
	if (m_target != INVALID_ID && ra3RamMoveObjectOn())
		if (AIUpdateInterface *ra3Ai = getObject()->getAI())
			if (ra3Ai->getIgnoredObstacleID() == m_target)
				ra3Ai->ignoreObstacle(nullptr);
	if (!ra3NoIdle)
	if (d->m_targeted)
		if (AIUpdateInterface *ai = getObject()->getAI())
			RA3Orders::aiIdle(ai, RA3Orders::ORIGIN_ABILITY, CMD_FROM_AI);
	m_target = INVALID_ID;
	m_state = STATE_BUSY;
	m_stateEnd = TheGameLogic->getFrame() + d->m_busyOnExit;
	if (d->m_busyOnExit > 0 && ra3ExitParalyzeOn() && !getObject()->isEffectivelyDead())
	{
		const UnsignedInt until = TheGameLogic->getFrame() + d->m_busyOnExit;
		getObject()->setDisabledUntil(DISABLED_PARALYZED, until);
		RA3WeaponStatuses::setTimedCondition(getObject(), MODELCONDITION_PACKING_TYPE_1, until);
	}
}

//-------------------------------------------------------------------------------------------------
/// GGC_RA3_MOVE_POWER_OLD=1: its move ordered a frame later, by its update, and every frame looked at
Bool RA3MovementSpecialPower::moves112On()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_MOVE_POWER_OLD");
	return TheGlobalData->m_ra3Only && !Sage::tiberiumGame() && RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

/// (717190 with 0: 9892A0) the contact point of target nearest to from; FALSE: it has none
static Bool nearestContactPoint(const Object *target, const Coord3D &from, Coord3D &at)
{
	const std::vector<Coord3D> &points = RA3GeometryInfo::of(target->getTemplate()).getContactPoints();
	const Coord3D *pos = target->getPosition();
	const Real c = Cos(target->getOrientation()), s = Sin(target->getOrientation());
	Real nearest = FLT_MAX;
	const Real top = target->getGeometryInfo().getMaxHeightAbovePosition();
	const Bool only = points.size() == 1;		// (it is not measured: as it is)
	for (const Coord3D &p : points)
	{
		const Real high = only ? p.z : min( p.z, top );
		const Coord3D there = { pos->x + p.x * c - p.y * s, pos->y + p.x * s + p.y * c, pos->z + high };
		const Real dx = there.x - from.x, dy = there.y - from.y, dz = there.z - from.z, off = dx * dx + dy * dy + dz * dz;
		if (off < nearest)
		{
			nearest = off;
			at = there;
			if (!only)
				at.z = pos->z + max( high, top * 0.1f );
		}
	}
	return !points.empty();
}

//-------------------------------------------------------------------------------------------------
/** (6D74B0, 6D7480, 7C8380) its locomotor set, its power's effects (its modifier too), then with MovementType TARGETED the order to go, all as it is
	* used: to its target, which it does not go round, a building's nearest contact point (its draw is not used); or to the place. ModelCondition and
	* ObjectStatus on. It is looked after every tenth of Duration */
void RA3MovementSpecialPower::startMoving( const Object *targetObj, const Coord3D *targetPos )
{
	const RA3MovementSpecialPowerModuleData *d = getRA3MovementSpecialPowerModuleData();
	Object *obj = getObject();
	AIUpdateInterface *ai = obj->getAI();
	m_target = targetObj ? targetObj->getID() : INVALID_ID;
	m_targetPos = targetObj ? *targetObj->getPosition() : targetPos ? *targetPos : *obj->getPosition();
	m_state = STATE_MOVING;
	m_ticks = 10;
	m_tickFrames = d->m_duration / 10;
	m_hasTarget = FALSE;
	m_oldLocomotorSet = -1;
	if (d->m_locomotorSet >= 0 && ai != nullptr)
	{
		m_oldLocomotorSet = (Int)ai->getCurLocomotorSetType();
		ai->chooseLocomotorSet((LocomotorSetType)d->m_locomotorSet);
	}
	markSpecialPowerTriggered(nullptr);
	Object *target = TheGameLogic->findObjectByID(m_target);
	if (d->m_targeted && ai != nullptr)
	{
		Coord3D at = m_targetPos;
		m_hasTarget = target != nullptr && !target->isEffectivelyDead();
		if (m_hasTarget)
			ai->ignoreObstacle(target);
		if (m_hasTarget && target->isKindOf(KINDOF_STRUCTURE))
			GameLogicRandomValue(0, 12345678);
		if (m_hasTarget && !(target->isKindOf(KINDOF_STRUCTURE) && nearestContactPoint(target, *obj->getPosition(), at)))
			RA3Orders::aiMoveToObject(ai, RA3Orders::ORIGIN_ABILITY, target, CMD_FROM_AI);
		else
		{
			RA3Orders::aiMoveToPosition(ai, RA3Orders::ORIGIN_ABILITY, &at, CMD_FROM_AI);
			// (73B2D0, 727930, E1) till Duration is over it takes no command. GGC_RA3_MOVE_POWER_HOLDS_OLD=1: it does
			const char *holdsOld = GGC_LOGIC_ENV("GGC_RA3_MOVE_POWER_HOLDS_OLD");
			if (d->m_duration > 0 && moves112On() && !(holdsOld != nullptr && holdsOld[0] == '1'))
				RA3AIUpdateInterface::fromAI(ai)->ra3StartBusy(TheGameLogic->getFrame() + d->m_duration);
		}
	}
	m_ra3Hits = 0;
	ra3Arm(m_hasTarget && ra3RamCollideFireOn());
	m_ra3Fire = m_ra3Counted;
	ra3Listen(TRUE);
	if (d->m_conditions.any())
		obj->setModelConditionFlags(d->m_conditions);
	for (const AsciiString &status : d->m_statuses)
		setStatus(obj, status, TRUE);
	if (ai != nullptr)
		ai->wakeAIUpNow();
	setWakeFrame(obj, UPDATE_SLEEP(m_tickFrames > 0 ? m_tickFrames : 1));
}

/// (7C8870) over after Duration, or once its target is gone, or without one its AI is idle (vt+520). GGC_RA3_MOVE_POWER_IDLE_OLD=1: or it stands
UpdateSleepTime RA3MovementSpecialPower::moveTick()
{
	const AIUpdateInterface *ai = getObject()->getAI();
	const Int left = m_ticks - 1;
	Bool over = left <= 0 || getObject()->isEffectivelyDead();
	if (getRA3MovementSpecialPowerModuleData()->m_targeted)
	{
		const Object *target = TheGameLogic->findObjectByID(m_target);
		const char *idleOld = GGC_LOGIC_ENV("GGC_RA3_MOVE_POWER_IDLE_OLD");
		const Bool goes = ai != nullptr && (moves112On() && !(idleOld != nullptr && idleOld[0] == '1') ? !ai->isIdle() : ai->isMoving() || ai->isWaitingForPath());
		over = over || (m_hasTarget ? target == nullptr || target->isEffectivelyDead() : !goes);
	}
	if (over)
	{
		stopMoving();
		return UPDATE_SLEEP_FOREVER;
	}
	m_ticks = left;
	return UPDATE_SLEEP(m_tickFrames > 0 ? m_tickFrames : 1);
}

/// (7B58F0) its conditions, statuses and modifier off, commands taken again, its own locomotors; it goes on where it was going. Then
/// BusyDurationOnExit: PARALYZED, with PACKING_TYPE_1
void RA3MovementSpecialPower::stopMoving()
{
	const RA3MovementSpecialPowerModuleData *d = getRA3MovementSpecialPowerModuleData();
	Object *obj = getObject();
	AIUpdateInterface *ai = obj->getAI();
	if (d->m_conditions.any())
		obj->clearModelConditionFlags(d->m_conditions);
	for (const AsciiString &status : d->m_statuses)
		setStatus(obj, status, FALSE);
	RA3WeaponStatuses::set(obj, "IGNORE_AI_COMMAND", FALSE);
	if (d->m_spData.m_selfAttributeModifier.isNotEmpty())
		if (SageAttributeModifierPool *pool = SageAttributeModifierPool::of(obj))
			pool->remove(d->m_spData.m_selfAttributeModifier);
	if (ai != nullptr)
	{
		if (m_oldLocomotorSet >= 0)
			ai->chooseLocomotorSet((LocomotorSetType)m_oldLocomotorSet);
		ai->ignoreObstacle(nullptr);
		ai->wakeAIUpNow();
	}
	ra3Arm(FALSE);
	m_target = INVALID_ID;
	m_hasTarget = FALSE;
	m_ticks = 0;
	m_state = STATE_IDLE;
	if (d->m_busyOnExit > 0 && !obj->isEffectivelyDead())
	{
		const UnsignedInt until = TheGameLogic->getFrame() + d->m_busyOnExit;
		obj->setDisabledUntil(DISABLED_PARALYZED, until);
		RA3WeaponStatuses::setTimedCondition(obj, MODELCONDITION_PACKING_TYPE_1, until);
	}
}

//-------------------------------------------------------------------------------------------------
/// 7C8B60 (E1 + E2: the module's +100 table C3C994, its second entry; 6DD630 calls it for each module as a type new on the object comes): as long as
/// it dashes (+124), 7B58F0 and it is told to stop. GGC_RA3_DASH_DISABLED_OLD=1: it waits till it is itself again and dashes on
/*static*/ void RA3MovementSpecialPower::ra3NoteDisabled(Object *obj)
{
	static const NameKeyType key = NAMEKEY("RA3MovementSpecialPower");
	for (BehaviorModule **m = obj->getBehaviorModules(); *m; ++m)
	{
		if ((*m)->getModuleNameKey() != key)
			continue;
		RA3MovementSpecialPower *dash = static_cast<RA3MovementSpecialPower *>(*m);
		if (dash->m_ticks <= 0 || !RA3ObjectExtension::isNew(GGC_LOGIC_ENV("GGC_RA3_DASH_DISABLED_OLD")))
			continue;
		dash->stopMoving();
		if (AIUpdateInterface *ai = obj->getAI())
			RA3Orders::aiIdle(ai, RA3Orders::ORIGIN_ABILITY, CMD_FROM_AI);
	}
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3MovementSpecialPower::update()
{
	const RA3MovementSpecialPowerModuleData *d = getRA3MovementSpecialPowerModuleData();
	Object *obj = getObject();
	const UnsignedInt now = TheGameLogic->getFrame();
	if (m_state == STATE_IDLE)
		return UPDATE_SLEEP_FOREVER;
	if (m_ticks > 0)
		return moveTick();
	if (obj->isEffectivelyDead())
	{
		if (m_state == STATE_MOVING)
			apply(FALSE);
		ra3Arm(FALSE);
		m_state = STATE_IDLE;
		return UPDATE_SLEEP_FOREVER;
	}
	if (m_state == STATE_MOVING)
	{
		AIUpdateInterface *ai = obj->getAI();
		Bool done = now >= m_stateEnd;
		if (!done && m_ra3Counted)
		{
			const Object *t = TheGameLogic->findObjectByID(m_target);
			if (t == nullptr || t->isEffectivelyDead())
				done = TRUE;
		}
		const Bool ra3ToObject = !done && ai != nullptr && ra3MovesToObject();
		if (ra3ToObject)
		{
			Object *t = TheGameLogic->findObjectByID(m_target);
			const Real mx = t->getPosition()->x - m_targetPos.x, my = t->getPosition()->y - m_targetPos.y;
			if (!m_ordered || (mx * mx + my * my > 40.0f * 40.0f && now + 2 * LOGICFRAMES_PER_SECOND < m_stateEnd))
			{
				m_targetPos = *t->getPosition();
				ai->ignoreObstacle(t);
				RA3Orders::aiMoveToObject(ai, RA3Orders::ORIGIN_ABILITY, t, CMD_FROM_AI);
				m_ordered = TRUE;
				if (ra3RamLog())
					fprintf(stderr, "[ra3ability] frame %u %s %u: the ram moves to the object %s %u at %.1f %.1f, ignored (7C8380 mode 2)\n", now,
						obj->getTemplate()->getName().str(), (unsigned)obj->getID(), t->getTemplate()->getName().str(), (unsigned)t->getID(),
						m_targetPos.x, m_targetPos.y);
			}
		}
		if (!ra3ToObject)
		if (!done && d->m_targeted && ai)
		{
			Coord3D goal = m_targetPos;
			if (m_target != INVALID_ID)
				if (const Object *t = TheGameLogic->findObjectByID(m_target))
					if (!t->isEffectivelyDead())
						goal = *t->getPosition();
			const Real dx = goal.x - obj->getPosition()->x, dy = goal.y - obj->getPosition()->y;
			const Real r = obj->getGeometryInfo().getBoundingCircleRadius() + 5.0f;
			const Real mx = goal.x - m_targetPos.x, my = goal.y - m_targetPos.y;
			if (dx * dx + dy * dy <= r * r)
				done = done || !m_ra3Counted;
			else if (!m_ordered || (mx * mx + my * my > 40.0f * 40.0f && now + 2 * LOGICFRAMES_PER_SECOND < m_stateEnd))
			{
				m_targetPos = goal;
				goal.z = TheTerrainLogic->getGroundHeight(goal.x, goal.y);
				RA3Orders::aiMoveToPosition(ai, RA3Orders::ORIGIN_ABILITY, &goal, CMD_FROM_AI);
				m_ordered = TRUE;
				m_nextOrder = now + LOGICFRAMES_PER_SECOND;
			}
			else if (now >= m_nextOrder && !ai->isMoving() && !ai->isWaitingForPath())
				done = TRUE;
		}
		if (done && m_ra3Counted && ra3RamMoveObjectOn())
			m_ra3EndNoIdle = TRUE;
		if (done)
			endMovement();
		else
			return UPDATE_SLEEP_NONE;
	}
	if (m_state == STATE_BUSY)
	{
		if (now < m_stateEnd)
			return UPDATE_SLEEP(m_stateEnd - now);
		m_state = STATE_IDLE;
	}
	return UPDATE_SLEEP_FOREVER;
}

//-------------------------------------------------------------------------------------------------
void RA3MovementSpecialPower::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
	xfer->xferInt( &m_state );
	xfer->xferUnsignedInt( &m_stateEnd );
}

//-------------------------------------------------------------------------------------------------
void RA3MovementSpecialPower::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 4;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	if (version >= 3 && m_spHelper != nullptr)
		xfer->xferSnapshot( m_spHelper );
	xfer->xferInt( &m_state );
	xfer->xferObjectID( &m_target );
	xfer->xferCoord3D( &m_targetPos );
	xfer->xferUnsignedInt( &m_stateEnd );
	xfer->xferUnsignedInt( &m_nextOrder );
	xfer->xferBool( &m_ordered );
	if (version >= 2)
	{
		Bool counted = m_ra3Counted;
		xfer->xferBool( &counted );
		xfer->xferBool( &m_ra3Fire );
		xfer->xferInt( &m_ra3Hits );
		if (xfer->getXferMode() == XFER_LOAD)
		{
			ra3Arm(counted);
			ra3Listen(m_state == STATE_MOVING);
		}
	}
	if (version >= 4)
	{
		xfer->xferInt( &m_ticks );
		xfer->xferUnsignedInt( &m_tickFrames );
		xfer->xferInt( &m_oldLocomotorSet );
		xfer->xferBool( &m_hasTarget );
	}
}

//-------------------------------------------------------------------------------------------------
void RA3MovementSpecialPower::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
