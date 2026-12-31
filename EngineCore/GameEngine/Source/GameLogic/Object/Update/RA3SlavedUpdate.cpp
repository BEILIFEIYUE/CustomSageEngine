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

#include "PreRTS.h"

#define DEFINE_DEATH_NAMES
#include "GameLogic/Damage.h"
#include "GameLogic/Module/RA3SlavedUpdate.h"
#include "GameLogic/Module/RA3SlaveWatcher.h"
#include "GameLogic/Module/RA3CompositeStructureInfoModule.h"
#include "Common/LogicSwitch.h"
#include "Common/SageGame.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/RA3Locomotor.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/RA3Pathfinder.h"	// (S-E2a: RA3Pathfinder::ra3Rules4Game)
#include "GameLogic/RA3Mover.h"	// (S-E1: RA3Mover::wingsOn)
#include "GameLogic/SageFsm.h"	// (F10 third: ra3NativeAircraft)
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/RA3AttachUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/Module/SpawnBehavior.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/TerrainLogic.h"
#include "Common/RandomValue.h"
#include "GameLogic/Weapon.h"
#include <algorithm>
#include <set>
#include "GameLogic/RA3Orders.h"	// (S2) commands to units go through here

namespace
{
const UnsignedInt SLAVE_FRAMES = 10;

// CustomSageEngine (F10 third re-apply, IDA round 25 B 25.3.2 / section 4.1, E1: 7D6C00 / 73F160 / 6DB010): a drone whose machine
// is Red Alert 3's native aircraft one (rules 4, F10: a SageMachine of an aircraft mode; CSE_RA3_AIRCRAFT_OLD=1: none)
static Bool ra3NativeAircraft( Object *obj )
{
	AIUpdateInterface *ai = obj->getAI();
	const SageMachine *m = ai != nullptr ? dynamic_cast<const SageMachine *>( ai->getRootStateMachine() ) : nullptr;
	const Int mode = m != nullptr ? m->getMode() : -1;
	return mode == 1 || mode == 2 || mode == 4 || mode == 13 || mode == 14 || mode == 15 || mode == 16;
}
Real distance2D(const Object *a, const Object *b)
{
	const Real dx = a->getPosition()->x - b->getPosition()->x;
	const Real dy = a->getPosition()->y - b->getPosition()->y;
	return sqrtf(dx * dx + dy * dy);
}
}

// ================================================================================================
// RA3SlavedUpdate
// ================================================================================================

//-------------------------------------------------------------------------------------------------
void RA3SlavedUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "LeashRange", INI::parseReal, nullptr, offsetof(RA3SlavedUpdateModuleData, m_leashRange) },
		{ "GuardMaxRange", INI::parseReal, nullptr, offsetof(RA3SlavedUpdateModuleData, m_guardMaxRange) },
		{ "GuardWanderRange", INI::parseReal, nullptr, offsetof(RA3SlavedUpdateModuleData, m_guardWanderRange) },
		{ "AttackRange", INI::parseReal, nullptr, offsetof(RA3SlavedUpdateModuleData, m_attackRange) },
		{ "DieOnMastersDeath", INI::parseBool, nullptr, offsetof(RA3SlavedUpdateModuleData, m_dieOnMastersDeath) },
		{ "DieOnMastersDeathDamageType", DamageTypeFlags::parseSingleBitFromINI, nullptr, offsetof(RA3SlavedUpdateModuleData, m_dieOnMastersDeathDamageType) },
		{ "DieOnMastersDeathType", INI::parseIndexList, TheDeathNames, offsetof(RA3SlavedUpdateModuleData, m_dieOnMastersDeathType) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3SlavedUpdate::RA3SlavedUpdate( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData ),
	m_master(INVALID_ID), m_registered(FALSE)
{
	if (!RA3ObjectExtension::looksWhenMade())		// (6F5CB0, and Uprising's 0x707D40; E2: no frame)
		setWakeFrame(getObject(), UPDATE_SLEEP(1));
}

//-------------------------------------------------------------------------------------------------
RA3SlavedUpdate::~RA3SlavedUpdate()
{
}

//-------------------------------------------------------------------------------------------------
RA3SlavedUpdate *RA3SlavedUpdate::of(const Object *obj)
{
	if (!obj)
		return nullptr;
	static const NameKeyType key = NAMEKEY("RA3SlavedUpdate");
	if (UpdateModule *u = obj->findUpdateModule(key))
		return static_cast<RA3SlavedUpdate *>(u);
	static const NameKeyType spawnedKey = NAMEKEY("RA3SpawnedSlaveUpdate");
	if (UpdateModule *u = obj->findUpdateModule(spawnedKey))
		return static_cast<RA3SlavedUpdate *>(u);
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
void RA3SlavedUpdate::onEnslave( const Object *slaver )
{
	m_master = slaver ? slaver->getID() : INVALID_ID;
	m_registered = FALSE;
	// (73F350 E1 + E2) one logic draw, an angle for a place GuardMaxRange off its master (no reader of that place found: only the draw is
	// made). MarkUnselectable is in no Red Alert 3 data. CSE_RA3_ENSLAVE_DRAW_OLD=1: no draw, as before
	const char *old = CSE_LOGIC_ENV("CSE_RA3_ENSLAVE_DRAW_OLD");
	if (slaver != nullptr && RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !(old != nullptr && old[0] == '1'))
		GameLogicRandomValueReal(0.0f, 2.0f * PI);
	if (!RA3ObjectExtension::looksWhenMade() || getWakeFrame() > UPDATE_SLEEP_NONE)		// (73F350 sets none)
		setWakeFrame(getObject(), UPDATE_SLEEP(1));
}

//-------------------------------------------------------------------------------------------------
/** (7247E0, E1) its master's target, unless it fights that one already, whatever it is at: to its own record and its weapons (717480), then the order
	to attack it (command 11, no limit of shots), its AI's own (source 2) */
static void fightWithMaster( Object *me, AIUpdateInterface *ai, Object *target )
{
	if (ai->getCurrentVictim() == target)	// (6FC780)
		return;
	if (RA3AIUpdateInterface *own = RA3AIUpdateInterface::of( me ))
		own->giveTarget( target );
	RA3Orders::aiAttackObject( ai, RA3Orders::ORIGIN_SLAVE, target, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI );
}

//-------------------------------------------------------------------------------------------------
/// CSE_RA3_SLAVE_LEASH_OLD=1: told once to come back, not at all while its attach module has a parent; LEASHED_RETURNING till it is idle by its master
static Bool leashAsOriginal()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_SLAVE_LEASH_OLD");
	return Sage::isRedAlert3Family() && !(old != nullptr && old[0] == '1');
}

/** (73F160 E1 + E2) sent to a place by its master, or GuardWanderRange off it at a random angle, which the place is from then on. Within that range
	of the place, LEASHED_RETURNING ends, idle or not. at once: what it does stops; else only from more than 20 away and not while ATTACHED. With a
	weapon it fights on its way, without one its master is no obstacle to it (AI+384, 73B320) */
static void sendBack( Object *me, AIUpdateInterface *ai, Object *master, Int range, Coord3D &place, Bool atOnce )
{
	const Coord3D *here = me->getPosition();
	const Real dx = place.x - here->x, dy = place.y - here->y, dz = place.z - here->z;
	if (RA3WeaponStatuses::isOn( me, "LEASHED_RETURNING" ) && dx * dx + dy * dy + dz * dz <= (Real)(range * range))
		RA3WeaponStatuses::set( me, "LEASHED_RETURNING", FALSE );
	if (range != 0)
	{
		const Real angle = GameLogicRandomValueReal( 0.0f, 2.0f * PI );
		place.x += range * Cos( angle );
		place.y += range * Sin( angle );
	}
	if (atOnce)
	{
		RA3Orders::aiIdle( ai, RA3Orders::ORIGIN_SLAVE, CMD_FROM_AI );
		RA3Orders::aiMoveToPosition( ai, RA3Orders::ORIGIN_SLAVE, &place, CMD_FROM_AI );
		return;
	}
	const Real wayX = place.x - here->x, wayY = place.y - here->y;
	if (wayX * wayX + wayY * wayY <= 400.0f || RA3WeaponStatuses::isOn( me, "ATTACHED" ))
		return;
	if (me->hasAnyWeapon())
	{
		RA3Orders::aiAttackMoveToPosition( ai, RA3Orders::ORIGIN_SLAVE, &place, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI );
		return;
	}
	ai->ignoreObstacle( master );
	RA3Orders::aiMoveToPosition( ai, RA3Orders::ORIGIN_SLAVE, &place, CMD_FROM_AI );
}

//-------------------------------------------------------------------------------------------------
/// (6F5D60, BB5D30, E2: 0x46; Uprising's 707BE0, BC17A0, E2: 0x1046, with the freeze's own type, 12, which is in userParalyzed's slot here) frozen, EMP'd or
/// without power it dies with its master all the same. CSE_RA3_SLAVE_DISABLED_OLD=1: once it is well again
DisabledMaskType RA3SlavedUpdate::getDisabledTypesToProcess() const
{
	if (!Sage::isRedAlert3Family() || !RA3ObjectExtension::isNew( CSE_LOGIC_ENV("CSE_RA3_SLAVE_DISABLED_OLD") ))
		return UpdateModule::getDisabledTypesToProcess();
	return MAKE_DISABLED_MASK3( RA3ObjectExtension::userParalyzed(), DISABLED_EMP, DISABLED_UNDERPOWERED );
}

Bool RA3SlavedUpdate::isMasterDeadForHusk() const
{
	const RA3SlavedUpdateModuleData *d = getRA3SlavedUpdateModuleData();
	if (!d->m_dieOnMastersDeath)
		return FALSE;
	if (m_master != INVALID_ID && TheGameLogic != nullptr)
	{
		if (const Object *master = TheGameLogic->findObjectByID(m_master))
			if (!master->isEffectivelyDead())
				return FALSE;
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3SlavedUpdate::update()
{
	const RA3SlavedUpdateModuleData *d = getRA3SlavedUpdateModuleData();
	Object *me = getObject();
	if (me->isEffectivelyDead())
		return UPDATE_SLEEP_FOREVER;
	// (made by an ObjectCreationUpgrade: what made it is its master)
	if (m_master == INVALID_ID)
		m_master = me->getProducerID();
	if (m_master == INVALID_ID)
		return UPDATE_SLEEP_FOREVER;
	Object *master = TheGameLogic->findObjectByID(m_master);
	if (master == nullptr || master->isEffectivelyDead())
	{
		if (d->m_dieOnMastersDeath)
		{
			if (RA3CompositeStructureInfoModule::compositeHuskOn())
				me->kill(d->m_dieOnMastersDeathDamageType, d->m_dieOnMastersDeathType);
			else
				me->kill();
		}
		return UPDATE_SLEEP_FOREVER;
	}
	if (me->isDisabled())		// (7D6C00 -> 6DEFF0) nothing else meanwhile
		return UPDATE_SLEEP(LOGICFRAMES_PER_SECOND >> 2);
	if (!m_registered)
	{
		m_registered = TRUE;
		if (RA3SlaveWatcher *watcher = RA3SlaveWatcher::of(master))
			watcher->addSlave(me->getID());
	}
	// CustomSageEngine (rules 4, M-36 / V-03; IDA round 39 B R39B-18 / R39B-33 / R39B-34, E1 + E3: 7D6C00 / 73F160) the original's
	// look: every LOGICFRAMES_PER_SECOND >> 2 frames (3) for every slave, also while its attach module has a parent (the
	// original's status 102: its wander points drawn all the same, no order given; t22b-1 983 f3194 / 3197 / 3200 / 3203).
	// CSE_RA3_DRONE_WANDER_OLD=1 (or CSE_RA3_SLAVE_FOLLOW_OLD=1): on a vehicle it repairs, its attach module leads it (as
	// before: no look for SLAVE_FRAMES)
	// (7D6C00, 7582B0, E1) its master's team is no ally of its own any more: it defects to that team, and is let go (with DieOnMastersDeath it
	// stays bound). CSE_RA3_SLAVE_TEAM_OLD=1: it keeps its team
	if (RA3ObjectExtension::isNew( CSE_LOGIC_ENV("CSE_RA3_SLAVE_TEAM_OLD") ) && master->getTeam() != nullptr && me->getTeam() != nullptr
		&& master->getTeam()->getRelationship( me->getTeam() ) != ALLIES)
	{
		RA3ObjectExtension::defectWith( me, master->getTeam(), 0, FALSE, FALSE );
		if (!d->m_dieOnMastersDeath)
		{
			m_master = INVALID_ID;
			me->clearStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_UNSELECTABLE ) );
		}
		return UPDATE_SLEEP_FOREVER;
	}
	const Bool followOld = CSE_LOGIC_ENV("CSE_RA3_SLAVE_FOLLOW_OLD") && CSE_LOGIC_ENV("CSE_RA3_SLAVE_FOLLOW_OLD")[0] == '1';
	const Bool wanderNew = RA3Pathfinder::ra3Rules4Game() && !followOld &&
		!(CSE_LOGIC_ENV("CSE_RA3_DRONE_WANDER_OLD") && CSE_LOGIC_ENV("CSE_RA3_DRONE_WANDER_OLD")[0] == '1');
	const RA3AttachUpdate *attach = RA3AttachUpdate::of(me);
	const Bool busy102 = attach != nullptr && attach->ra3HasParent();
	if (busy102 && !wanderNew)
		return UPDATE_SLEEP(SLAVE_FRAMES);
	AIUpdateInterface *ai = me->getAI();
	if (ai == nullptr)
		return UPDATE_SLEEP(SLAVE_FRAMES);
	// (F10 third, r25 B D-1, E1: 6DB010) on the native aircraft path it looks every LOGICFRAMES_PER_SECOND >> 2 frames
	// (3); CSE_RA3_SLAVE_PERIOD_OLD=1: SLAVE_FRAMES (10), as before. (Repairing, our attach module leads: as before)
	const Bool native = ra3NativeAircraft(me);
	const Bool periodOld = CSE_LOGIC_ENV("CSE_RA3_SLAVE_PERIOD_OLD") && CSE_LOGIC_ENV("CSE_RA3_SLAVE_PERIOD_OLD")[0] == '1';
	// (rules 4, M-36; R39B-33, E3) CSE_RA3_DRONE_WANDER_OLD's new way: 3 for every slave (6DB010)
	const UnsignedInt period = ((native && !periodOld) || wanderNew) ? (UnsignedInt)(LOGICFRAMES_PER_SECOND >> 2) : SLAVE_FRAMES;
	// what its master attacks. (IDA round 16, 16.3.1: 7D6C00) The original asks only that AttackRange is not 0: the
	// master's target whatever its distance, before the leash (300 is no radius there). CSE_RA3_SLAVE_ATTACKRANGE_OLD=1:
	// only a target within the master's AttackRange, as before
	const Bool attackRangeOld = CSE_LOGIC_ENV("CSE_RA3_SLAVE_ATTACKRANGE_OLD") && CSE_LOGIC_ENV("CSE_RA3_SLAVE_ATTACKRANGE_OLD")[0] == '1';
	const AIUpdateInterface *masterAI = master->getAI();
	// (7D6C00, 7247E0, E1) CSE_RA3_SLAVE_TARGET_OLD=1: told again whenever its order is not that one or it is idle, as its master's last order came
	const Bool asMaster = d->m_attackRange > 0 && masterAI != nullptr && !attackRangeOld &&
		RA3ObjectExtension::isNew( CSE_LOGIC_ENV("CSE_RA3_SLAVE_TARGET_OLD") );
	if (Object *target = asMaster ? masterAI->getCurrentVictim() : nullptr)
	{
		fightWithMaster( me, ai, target );
		return UPDATE_SLEEP(period);
	}
	if (d->m_attackRange > 0 && masterAI && !asMaster)
	{
		Object *victim = masterAI->getCurrentVictim();
		if (victim && !victim->isEffectivelyDead() && (!attackRangeOld ||
		    distance2D(victim, master) <= d->m_attackRange + victim->getGeometryInfo().getBoundingCircleRadius()))
		{
			if (ai->getGoalObject() != victim || ai->isIdle())
				RA3Orders::aiAttackObject(ai, RA3Orders::ORIGIN_SLAVE, victim, NO_MAX_SHOTS_LIMIT, masterAI->getLastCommandSource());
			return UPDATE_SLEEP(period);
		}
	}
	// (IDA round 16, 16.3.1 / 16.3.3: 7D6C00, 73F160) the leash and the way back:
	// - busy (not idle) and further than LeashRange from its master (3D): it stops, LEASHED_RETURNING, back; within it
	//   it keeps at what it does; further than GuardMaxRange: back all the same;
	// - idle: back by its master (its position, plus GuardWanderRange round it at a random angle when that is not 0)
	//   when more than 20 from it (XY; and, our guess, more than GuardWanderRange: not wandering on for ever);
	//   LEASHED_RETURNING cleared once back.
	// CSE_RA3_SLAVE_FOLLOW_OLD=1: the leash 2D (GuardMaxRange in its stead), idle back only beyond GuardWanderRange, as
	// before
	// (followOld: read above, M-36)
	if (followOld)
	{
		const Real leash = d->m_leashRange > 0 ? d->m_leashRange : d->m_guardMaxRange;
		const Real dist = distance2D(me, master);
		if ((leash > 0 && dist > leash) || (ai->isIdle() && d->m_guardWanderRange > 0 && dist > d->m_guardWanderRange))
			RA3Orders::aiMoveToPosition(ai, RA3Orders::ORIGIN_SLAVE, master->getPosition(), CMD_FROM_AI);
		return UPDATE_SLEEP(period);
	}
	const Coord3D *mp = master->getPosition(), *sp = me->getPosition();
	// CustomSageEngine (rules 4, S-E2a = SM-13 S-1 (a); r26 D S-1, r27 C 27.2.6, E1: 787500 case 0xF / 76EDD0; 73F160: a weapon in
	// its weapon set (6F7C10: any slot's first weapon, reloading or not, r34 E R34-46 (4), E1) -> command 15, none -> 0) a
	// native drone goes back to its master by an attack-move when it has any weapon (on the way it fights what it meets:
	// the jets' 33, S-1 (b)), else by a move (sendBack). CSE_RA3_SLAVE_CMD15_OLD=1: a move always
	const Bool cmd15Old = CSE_LOGIC_ENV("CSE_RA3_SLAVE_CMD15_OLD") && CSE_LOGIC_ENV("CSE_RA3_SLAVE_CMD15_OLD")[0] == '1';
	const Bool attackBack = native && RA3Pathfinder::ra3Rules4Game() && !cmd15Old && me->hasAnyWeapon();
	auto backTo = [&](const Coord3D *to)
	{
		if (attackBack)
			RA3Orders::aiAttackMoveToPosition(ai, RA3Orders::ORIGIN_SLAVE, to, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
		else
			RA3Orders::aiMoveToPosition(ai, RA3Orders::ORIGIN_SLAVE, to, CMD_FROM_AI);
	};
	const Real dx = sp->x - mp->x, dy = sp->y - mp->y, dz = sp->z - mp->z;
	const Real d3 = dx * dx + dy * dy + dz * dz, d2 = dx * dx + dy * dy;
	const Bool returning = RA3WeaponStatuses::isOn(me, "LEASHED_RETURNING");
	const RA3Locomotor *moves = RA3AIUpdateInterface::fromAI(ai)->getRA3CurLocomotor();
	const Bool ourOrbit = !RA3Mover::wingsOn(me) && moves != nullptr && moves->getAppearance() == LOCO_WINGS && moves->getMinSpeed() > 0;
	if (wanderNew && leashAsOriginal() && !ourOrbit)
	{
		// (7D6C00's end, E1) GuardMaxRange: idle, more than 15 from its master or beyond it; busy, only one that attacks, beyond it, at once. Then
		// LeashRange: idle, always; busy, beyond it, told again at each look. Asked anew: the one just sent is not idle any more, so it gets a second
		// point only when the first gave no order (t22b-3, E3: 11 of 12 points 50.00 from the place, one 62.07). CSE_RA3_SLAVE_TWICE_OLD=1: two
		// points and two orders each time
		Coord3D place = *mp;
		const Bool idle = ai->isIdle();
		const Real most = (Real)(d->m_guardMaxRange * d->m_guardMaxRange), leash = (Real)(d->m_leashRange * d->m_leashRange);
		if (d->m_guardMaxRange != 0 && (idle ? d3 > 225.0f || d3 > most : ai->getCurrentVictim() != nullptr && d3 > most))
			sendBack( me, ai, master, (Int)d->m_guardWanderRange, place, !idle );
		const Bool still = RA3ObjectExtension::isNew( CSE_LOGIC_ENV("CSE_RA3_SLAVE_TWICE_OLD") ) ? ai->isIdle() : idle;
		if (d->m_leashRange != 0 && (still || d3 > leash))
		{
			if (!still)
				RA3WeaponStatuses::set( me, "LEASHED_RETURNING", TRUE );
			sendBack( me, ai, master, (Int)d->m_guardWanderRange, place, FALSE );
		}
		return UPDATE_SLEEP(period);
	}
	if (!ai->isIdle())
	{
		// (CSE_RA3_SLAVE_LEASH_OLD=1's from here) busy while its attach module has a parent: no order
		if (wanderNew && busy102)
			return UPDATE_SLEEP(period);
		const Bool beyondLeash = d->m_leashRange > 0 && d3 > d->m_leashRange * d->m_leashRange;
		const Bool beyondMax = d->m_guardMaxRange > 0 && d3 > d->m_guardMaxRange * d->m_guardMaxRange;
		if ((beyondLeash || beyondMax) && !returning)
		{
			if (beyondLeash)
				RA3WeaponStatuses::set(me, "LEASHED_RETURNING", TRUE);
			// (S-E2a S-1 (a)) the leash's way back: 15 with a weapon; GuardMaxRange's (7D6C00 15947-15957: a stop, then a plain
			// move) unchanged
			if (beyondLeash)
				backTo(mp);
			else
				RA3Orders::aiMoveToPosition(ai, RA3Orders::ORIGIN_SLAVE, mp, CMD_FROM_AI);
		}
		return UPDATE_SLEEP(period);
	}
	// (test10, D6) A jet (a winged locomotor with a least speed: it cannot stop) circles with nothing to do, round the
	// point it was last at (Locomotor::maintainCurrentPositionWings). The original's drone circles its master (radius
	// about 57, the centre within 5 of it, clockwise) and follows it at once: sent back to its master each time it is
	// more than 20 from it, it keeps circling round the master's position. Ours, sent there each time, flew through its
	// master over and over. So: within its circle (CirclingRadius + 20) of a master that stands, its circle's centre is
	// the master's position; further, or the master on the move, back to it as before (at its full speed: test10, 3-6
	// frames after the master drove off it was after it at 120-132, within 80 of it, in loops it could not turn out of).
	// CSE_RA3_SLAVE_JETORBIT_OLD=1: sent back each time, as before
	const Bool jetOrbitOld = CSE_LOGIC_ENV("CSE_RA3_SLAVE_JETORBIT_OLD") && CSE_LOGIC_ENV("CSE_RA3_SLAVE_JETORBIT_OLD")[0] == '1';
	RA3Locomotor *loco = RA3AIUpdateInterface::fromAI(ai)->getRA3CurLocomotor();
	// CustomSageEngine (rules 4, S-E1 = SM-13 W step 1; r28 C W-3b / W-3c, E1 + E2) on the winged mover (RA3Mover::wingsOn): no jet
	// orbit (the hold circles: Locomotor::maintainCurrentPositionWings). W-3b: the look is the original's (7D6C00 / 73F160:
	// idle, every 3 frames, more than 20 from its master (XY): sent back, below), the 75 frames between its runs coming from
	// the repeated-command filter (6EFC50, S-B). CSE_RA3_W_HOLDLOOK_STANDIN=1: the 11-10 stand-in, the look does not cut the
	// hold (AI vt+520 taken as false while 7D8120 holds). W-3c: the hold's centre is where it began to hold (778800, E1);
	// CSE_RA3_W_HOLDCENTRE_STANDIN=1: the 11-10 stand-in, its master's position at each look
	const Bool wings = RA3Mover::wingsOn(me);
	const Bool holdLookStandin = CSE_LOGIC_ENV("CSE_RA3_W_HOLDLOOK_STANDIN") && CSE_LOGIC_ENV("CSE_RA3_W_HOLDLOOK_STANDIN")[0] == '1';
	const Bool holdCentreStandin = CSE_LOGIC_ENV("CSE_RA3_W_HOLDCENTRE_STANDIN") && CSE_LOGIC_ENV("CSE_RA3_W_HOLDCENTRE_STANDIN")[0] == '1';
	if (wings && holdCentreStandin && loco != nullptr)
	{
		Coord3D at = *mp;
		at.z = sp->z;
		loco->ra3SetMaintainPos(at);
	}
	if (wings && holdLookStandin)
	{
		if (returning)
			RA3WeaponStatuses::set(me, "LEASHED_RETURNING", FALSE);
		return UPDATE_SLEEP(period);
	}
	if (!wings && !jetOrbitOld && loco && loco->getAppearance() == LOCO_WINGS && loco->getMinSpeed() > 0 && me->isAboveTerrain())
	{
		const Real circle = fabs(loco->getCirclingRadius()) + 20.0f;
		if (d2 <= circle * circle && !(masterAI && masterAI->isMoving()))
		{
			const Coord3D *centre = loco->ra3MaintainPos();
			const Real cx = centre ? centre->x - mp->x : 0.0f, cy = centre ? centre->y - mp->y : 0.0f;
			if (centre == nullptr || cx * cx + cy * cy > 1.0f)
			{
				Coord3D at = *mp;
				at.z = sp->z;
				loco->ra3SetMaintainPos(at);
			}
			if (returning)
				RA3WeaponStatuses::set(me, "LEASHED_RETURNING", FALSE);
			return UPDATE_SLEEP(period);
		}
	}
	// CustomSageEngine (rules 4, M-36 / V-03; IDA round 39 B R39B-18 / R39B-34, E1 + E3: 7D6C00 / 73F160) idle, the original's way: its
	// guard point G = its master's position (GuardPosOffset: no Red Alert 3 object has one, not imported). With a
	// GuardMaxRange, more than 15 from G (3D, [CB16CC] = 225) or more than GuardMaxRange from its master (3D): 73F160; with
	// a LeashRange, still idle after that: 73F160 again (on from the point the first drew). 73F160: GuardWanderRange not 0,
	// the point moved by it at a random angle (on the circle: t22b's points all G + 50.00), its z G's; without status 102
	// and more than 20 from it (XY): there (backTo: 15 with a weapon, else 0). A flying drone (75 over G) draws a point at
	// each idle look: the wander round its factory; on its parent the angle is drawn all the same, no order.
	// (7ABF90 ends a repair of the module's own, which no data has.) CSE_RA3_DRONE_WANDER_OLD=1: as before
	if (wanderNew)
	{
		Coord3D at = *mp;
		auto wander = [&]()
		{
			if (d->m_guardWanderRange != 0)
			{
				const Real a = GameLogicRandomValueReal(0.0f, 2.0f * PI);
				at.x += d->m_guardWanderRange * Cos(a);
				at.y += d->m_guardWanderRange * Sin(a);
			}
			const Real ax = at.x - sp->x, ay = at.y - sp->y;
			if (!busy102 && ax * ax + ay * ay > 400.0f)
				backTo(&at);
		};
		if (d->m_guardMaxRange != 0 && (d3 > 225.0f || d3 > d->m_guardMaxRange * d->m_guardMaxRange))
			wander();
		if (d->m_leashRange != 0 && ai->isIdle())
			wander();
		const Real homeR = d->m_guardWanderRange > 20.0f ? d->m_guardWanderRange : 20.0f;
		if (returning && ai->isIdle() && d2 <= homeR * homeR)
			RA3WeaponStatuses::set(me, "LEASHED_RETURNING", FALSE);
		return UPDATE_SLEEP(period);
	}
	const Real home = d->m_guardWanderRange > 20.0f ? d->m_guardWanderRange : 20.0f;
	if (d2 > home * home)
	{
		Coord3D to = *mp;
		if (d->m_guardWanderRange > 0)
		{
			const Real a = GameLogicRandomValueReal(0.0f, 2.0f * PI);
			to.x += d->m_guardWanderRange * Cos(a);
			to.y += d->m_guardWanderRange * Sin(a);
			to.z = TheTerrainLogic->getGroundHeight(to.x, to.y);
		}
		backTo(&to);	// (S-E2a S-1 (a)) the idle way back
	}
	else if (returning)
		RA3WeaponStatuses::set(me, "LEASHED_RETURNING", FALSE);
	return UPDATE_SLEEP(period);
}

//-------------------------------------------------------------------------------------------------
void RA3SlavedUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
	xfer->xferObjectID( &m_master );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version: its master, whether its master's watcher knows it */
//-------------------------------------------------------------------------------------------------
void RA3SlavedUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	xfer->xferObjectID( &m_master );
	xfer->xferBool( &m_registered );
}

//-------------------------------------------------------------------------------------------------
void RA3SlavedUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
