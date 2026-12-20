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

// RA3Drones.cpp -- drones, the objects that live on what made them (RA3Drones.h, R6.6)

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/LogicSwitch.h"


#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/Upgrade.h"
#include "Common/Xfer.h"
#include "GameClient/FXList.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/AIPathfind.h"	// (S-E2a: Pathfinder::ra3Rules4Game)
#include "GameLogic/RA3Mover.h"	// (S-E1: RA3Mover::wingsOn)
#include "GameLogic/SageFsm.h"	// (F10 third: ra3NativeAircraft)
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/RA3AttachUpdate.h"
#include "GameLogic/Module/RA3Drones.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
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
// how often it looks at its producer (E274 12-18, DRONE_DIE_INTERVAL: R52B-33 = R52-59, 7AA5F0 SleepInterval default 0.5s -> trunc(7.5) = 7, E2)
const UnsignedInt CHECK_FRAMES = 3;
static UnsignedInt ra3DroneDieFrames()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_DRONE_DIE_INTERVAL_OLD");
	return (TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1')) ? 7u : CHECK_FRAMES;
}
// how often a slave looks at its master, a watcher at its slaves
const UnsignedInt SLAVE_FRAMES = 10;

// OpenCNC (F10 third re-apply, IDA round 25 B 25.3.2 / section 4.1, E1: 7D6C00 / 73F160 / 6DB010): a drone whose machine
// is Red Alert 3's native aircraft one (rules 4, F10: a SageMachine of an aircraft mode; GGC_RA3_AIRCRAFT_OLD=1: none)
static Bool ra3NativeAircraft( Object *obj )
{
	AIUpdateInterface *ai = obj->getAI();
	const SageMachine *m = ai != nullptr ? dynamic_cast<const SageMachine *>( ai->ra3RootMachine() ) : nullptr;
	const Int mode = m != nullptr ? m->getMode() : -1;
	return mode == 1 || mode == 2 || mode == 4 || mode == 13 || mode == 14 || mode == 15 || mode == 16;
}
const UnsignedInt WATCH_FRAMES = 15;
// how often an area effect heals, how often its FX shows
const UnsignedInt HEAL_FRAMES = 5;
const UnsignedInt HEAL_FX_FRAMES = 30;
// (R6.9 (4)) how often the whole-map and the non-stacking ones heal (all on the same frames, so that the objects one
// healed this time are known to the others)
const UnsignedInt MAP_HEAL_FRAMES = 15;
// (R6.10 (2)) under attack: hurt in the last 3 s (as the units' "under fire" voices, R5.12)
#define UNDER_ATTACK_FRAMES ((UnsignedInt)(3 * LOGICFRAMES_PER_SECOND))

/// (R6.9 (4)) the objects a non-stacking effect healed this time, and by which (its module data)
struct HealedNow
{
	UnsignedInt frame = 0;
	std::set<std::pair<ObjectID, const void *> > healed;
};
HealedNow s_healedNow;

/// frames from now to the next multiple of MAP_HEAL_FRAMES (at least 1)
UnsignedInt toNextMapHeal()
{
	const UnsignedInt now = TheGameLogic->getFrame();
	return MAP_HEAL_FRAMES - now % MAP_HEAL_FRAMES;
}

void parseFilter(INI *ini, void *, void *store, const void *)
{
	static_cast<WeaponObjectFilter *>(store)->parse(ini);
}

Real distance2D(const Object *a, const Object *b)
{
	const Real dx = a->getPosition()->x - b->getPosition()->x;
	const Real dy = a->getPosition()->y - b->getPosition()->y;
	return sqrtf(dx * dx + dy * dy);
}
} // namespace

//-------------------------------------------------------------------------------------------------
void RA3DieOnProducerDeathModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "DieOnProducerDisabled", INI::parseBool, nullptr, offsetof(RA3DieOnProducerDeathModuleData, m_dieOnProducerDisabled) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3DieOnProducerDeath::RA3DieOnProducerDeath( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData )
{
	setWakeFrame(getObject(), UPDATE_SLEEP(ra3DroneDieFrames()));
}

//-------------------------------------------------------------------------------------------------
RA3DieOnProducerDeath::~RA3DieOnProducerDeath()
{
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3DieOnProducerDeath::update()
{
	Object *obj = getObject();
	if (obj->isEffectivelyDead())
		return UPDATE_SLEEP_FOREVER;
	// (nothing made it: it lives on)
	const ObjectID producerID = obj->getProducerID();
	if (producerID == INVALID_ID)
		return UPDATE_SLEEP_FOREVER;
	const Object *producer = TheGameLogic->findObjectByID(producerID);
	if (producer == nullptr || producer->isEffectivelyDead() ||
	    (getRA3DieOnProducerDeathModuleData()->m_dieOnProducerDisabled && producer->isDisabled()))
	{
		obj->kill();
		return UPDATE_SLEEP_FOREVER;
	}
	return UPDATE_SLEEP(ra3DroneDieFrames());
}

//-------------------------------------------------------------------------------------------------
void RA3DieOnProducerDeath::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
//-------------------------------------------------------------------------------------------------
void RA3DieOnProducerDeath::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3DieOnProducerDeath::loadPostProcess()
{
	UpdateModule::loadPostProcess();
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
		{ "SpawnedSlave", INI::parseBool, nullptr, offsetof(RA3SlavedUpdateModuleData, m_spawnedSlave) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3SlavedUpdate::RA3SlavedUpdate( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData ),
	m_master(INVALID_ID), m_registered(FALSE)
{
	setWakeFrame(getObject(), UPDATE_SLEEP(1));
}

//-------------------------------------------------------------------------------------------------
RA3SlavedUpdate::~RA3SlavedUpdate()
{
}

//-------------------------------------------------------------------------------------------------
RA3SlavedUpdate *RA3SlavedUpdate::of(const Object *obj)
{
	static const NameKeyType key = NAMEKEY("RA3SlavedUpdate");
	return obj ? static_cast<RA3SlavedUpdate *>(obj->findUpdateModule(key)) : nullptr;
}

//-------------------------------------------------------------------------------------------------
void RA3SlavedUpdate::onEnslave( const Object *slaver )
{
	m_master = slaver ? slaver->getID() : INVALID_ID;
	m_registered = FALSE;
	setWakeFrame(getObject(), UPDATE_SLEEP(1));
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
			me->kill();
		return UPDATE_SLEEP_FOREVER;
	}
	if (!m_registered)
	{
		m_registered = TRUE;
		if (RA3SlaveWatcher *watcher = RA3SlaveWatcher::of(master))
			watcher->addSlave(me->getID());
	}
	const Bool rauStreamSlave = !(GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD") && GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD")[0] == '1') &&
		!(GGC_LOGIC_ENV("GGC_RAU_STREAM_SLAVE_OLD") && GGC_LOGIC_ENV("GGC_RAU_STREAM_SLAVE_OLD")[0] == '1');
	if (d->m_spawnedSlave && rauStreamSlave)
	{
		// RAU 1.0 E2 SpawnedSlaveUpdate::update (0x00755590, 1-frame UPDATE_SLEEP_NONE):
		// - Ensures slave is registered in master's SlaveWatcherBehavior.
		// - When not attacking: detaches AttachUpdate and snaps to masterPos + master->getUnitDirectionVector2D().
		// - When attacking: detaches/retargets if master switched victim, detaches/idles if master stopped attacking
		//   or slave exceeded LeashRange 3D, and snaps 1 unit ahead of master if slave is behind master vs target.
		if (RA3SlaveWatcher *watcher = RA3SlaveWatcher::of(master))
			watcher->addSlave(me->getID());
		if (master->getTeam() != nullptr && me->getTeam() != master->getTeam())
			me->setTeam(master->getTeam());
		AIUpdateInterface *ai = me->getAI();
		const AIUpdateInterface *masterAI = master->getAI();
		RA3AttachUpdate *att = RA3AttachUpdate::of(me);
		const Coord3D *mp = master->getPosition();
		const Coord3D *sp = me->getPosition();
		auto snapInFront = [&](Real ux, Real uy)
		{
			Coord3D snap;
			snap.x = mp->x + ux;
			snap.y = mp->y + uy;
			snap.z = mp->z;
			if (TheTerrainLogic)
			{
				Real seaZ = 0.0f;
				snap.z = TheTerrainLogic->getGroundHeight(snap.x, snap.y);
				if (TheTerrainLogic->isUnderwater(snap.x, snap.y, &seaZ) && seaZ > snap.z)
					snap.z = seaZ;
			}
			me->setPosition(&snap);
			me->setOrientation(master->getOrientation());
		};
		const Coord3D *mdir = master->getUnitDirectionVector2D();
		const Real mux = mdir ? mdir->x : Cos(master->getOrientation());
		const Real muy = mdir ? mdir->y : Sin(master->getOrientation());
		const Bool masterFighting = master->testStatus(OBJECT_STATUS_IS_ATTACKING) ||
			(masterAI != nullptr && masterAI->getCurrentVictim() != nullptr);
		if (!masterFighting)
		{
			if (att != nullptr && att->getParentID() != INVALID_ID)
				att->forceDetach();
			if (ai != nullptr && !ai->isIdle())
				RA3Orders::aiIdle(ai, RA3Orders::ORIGIN_SLAVE, CMD_FROM_AI);
		}
		Bool slaveAttacking = me->testStatus(OBJECT_STATUS_IS_ATTACKING) || (ai != nullptr && !ai->isIdle());
		if (slaveAttacking && d->m_leashRange > 0.0f)
		{
			const Real dx = sp->x - mp->x, dy = sp->y - mp->y, dz = sp->z - mp->z;
			if (dx * dx + dy * dy + dz * dz > d->m_leashRange * d->m_leashRange)
			{
				if (att != nullptr && att->getParentID() != INVALID_ID)
					att->forceDetach();
				RA3WeaponStatuses::set(me, "LEASHED_RETURNING", TRUE);
				if (ai != nullptr)
					RA3Orders::aiIdle(ai, RA3Orders::ORIGIN_SLAVE, CMD_FROM_AI);
				slaveAttacking = FALSE;
			}
		}
		if (!slaveAttacking)
		{
			if (att != nullptr && att->getParentID() != INVALID_ID)
				att->forceDetach();
			if (RA3WeaponStatuses::isOn(me, "LEASHED_RETURNING"))
				RA3WeaponStatuses::set(me, "LEASHED_RETURNING", FALSE);
			snapInFront(mux, muy);
			return UPDATE_SLEEP_NONE;
		}
		Object *masterVictim = masterAI ? masterAI->getCurrentVictim() : nullptr;
		if (masterVictim != nullptr && !masterVictim->isEffectivelyDead())
		{
			if (att != nullptr && att->getParentID() != INVALID_ID && att->getParentID() != masterVictim->getID())
			{
				att->forceDetach();
				if (ai != nullptr)
					RA3Orders::aiAttackObject(ai, RA3Orders::ORIGIN_SLAVE, masterVictim, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
			}
		}
		if (att == nullptr || att->getParentID() == INVALID_ID)
		{
			const Object *goalObj = ai ? ai->getGoalObject() : nullptr;
			const Coord3D *goalPos = goalObj ? goalObj->getPosition() : (ai ? ai->getGoalPosition() : nullptr);
			if (goalPos != nullptr)
			{
				const Real tx = goalPos->x - mp->x, ty = goalPos->y - mp->y;
				const Real sx = sp->x - mp->x, sy = sp->y - mp->y;
				if (tx * sx + ty * sy < 0.0f)
				{
					const Real tlen = sqrtf(tx * tx + ty * ty);
					if (tlen > 1e-4f)
						snapInFront(tx / tlen, ty / tlen);
					else
						snapInFront(mux, muy);
				}
			}
		}
		return UPDATE_SLEEP_NONE;
	}
	// OpenCNC (rules 4, M-36 / V-03; IDA round 39 B R39B-18 / R39B-33 / R39B-34, E1 + E3: 7D6C00 / 73F160) the original's
	// look: every LOGICFRAMES_PER_SECOND >> 2 frames (3) for every slave, also while its attach module has a parent (the
	// original's status 102: its wander points drawn all the same, no order given; t22b-1 983 f3194 / 3197 / 3200 / 3203).
	// GGC_RA3_DRONE_WANDER_OLD=1 (or GGC_RA3_SLAVE_FOLLOW_OLD=1): on a vehicle it repairs, its attach module leads it (as
	// before: no look for SLAVE_FRAMES)
	const Bool followOld = GGC_LOGIC_ENV("GGC_RA3_SLAVE_FOLLOW_OLD") && GGC_LOGIC_ENV("GGC_RA3_SLAVE_FOLLOW_OLD")[0] == '1';
	const Bool wanderNew = Pathfinder::ra3Rules4Game() && !followOld &&
		!(GGC_LOGIC_ENV("GGC_RA3_DRONE_WANDER_OLD") && GGC_LOGIC_ENV("GGC_RA3_DRONE_WANDER_OLD")[0] == '1');
	const RA3AttachUpdate *attach = RA3AttachUpdate::of(me);
	const Bool busy102 = attach != nullptr && attach->ra3HasParent();
	if (busy102 && !wanderNew)
		return UPDATE_SLEEP(SLAVE_FRAMES);
	AIUpdateInterface *ai = me->getAI();
	if (ai == nullptr)
		return UPDATE_SLEEP(SLAVE_FRAMES);
	// (F10 third, r25 B D-1, E1: 6DB010) on the native aircraft path it looks every LOGICFRAMES_PER_SECOND >> 2 frames
	// (3); GGC_RA3_SLAVE_PERIOD_OLD=1: SLAVE_FRAMES (10), as before. (Repairing, our attach module leads: as before)
	const Bool native = ra3NativeAircraft(me);
	const Bool periodOld = GGC_LOGIC_ENV("GGC_RA3_SLAVE_PERIOD_OLD") && GGC_LOGIC_ENV("GGC_RA3_SLAVE_PERIOD_OLD")[0] == '1';
	// (rules 4, M-36; R39B-33, E3) GGC_RA3_DRONE_WANDER_OLD's new way: 3 for every slave (6DB010)
	const UnsignedInt period = ((native && !periodOld) || wanderNew) ? (UnsignedInt)(LOGICFRAMES_PER_SECOND >> 2) : SLAVE_FRAMES;
	// what its master attacks. (IDA round 16, 16.3.1: 7D6C00) The original asks only that AttackRange is not 0: the
	// master's target whatever its distance, before the leash (300 is no radius there). GGC_RA3_SLAVE_ATTACKRANGE_OLD=1:
	// only a target within the master's AttackRange, as before
	const Bool attackRangeOld = GGC_LOGIC_ENV("GGC_RA3_SLAVE_ATTACKRANGE_OLD") && GGC_LOGIC_ENV("GGC_RA3_SLAVE_ATTACKRANGE_OLD")[0] == '1';
	const AIUpdateInterface *masterAI = master->getAI();
	if (d->m_attackRange > 0 && masterAI)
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
	// GGC_RA3_SLAVE_FOLLOW_OLD=1: the leash 2D (GuardMaxRange in its stead), idle back only beyond GuardWanderRange, as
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
	// OpenCNC (rules 4, S-E2a = SM-13 S-1 (a); r26 D S-1, r27 C 27.2.6, E1: 787500 case 0xF / 76EDD0; 73F160: a weapon in
	// its weapon set (6F7C10: any slot's first weapon, reloading or not, r34 E R34-46 (4), E1) -> command 15, none -> 0) a
	// native drone goes back to its master by an attack-move when it has any weapon (on the way it fights what it meets:
	// the jets' 33, S-1 (b)), else by a move. STAND-IN: 73F160's AI+384 = its master (with command 0) not written (no
	// reader of ours). GGC_RA3_SLAVE_CMD15_OLD=1: a move always
	const Bool cmd15Old = GGC_LOGIC_ENV("GGC_RA3_SLAVE_CMD15_OLD") && GGC_LOGIC_ENV("GGC_RA3_SLAVE_CMD15_OLD")[0] == '1';
	const Bool attackBack = native && Pathfinder::ra3Rules4Game() && !cmd15Old && me->hasAnyWeapon();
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
	if (!ai->isIdle())
	{
		// (rules 4, M-36; R39B-18, E1: 73F160) busy with its status 102 (going to its parent, on it): no order (STAND-IN: the
		// original's state 32 beyond the leash not set then)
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
	// GGC_RA3_SLAVE_JETORBIT_OLD=1: sent back each time, as before
	const Bool jetOrbitOld = GGC_LOGIC_ENV("GGC_RA3_SLAVE_JETORBIT_OLD") && GGC_LOGIC_ENV("GGC_RA3_SLAVE_JETORBIT_OLD")[0] == '1';
	Locomotor *loco = ai->getCurLocomotor();
	// OpenCNC (rules 4, S-E1 = SM-13 W step 1; r28 C W-3b / W-3c, E1 + E2) on the winged mover (RA3Mover::wingsOn): no jet
	// orbit (the hold circles: Locomotor::maintainCurrentPositionWings). W-3b: the look is the original's (7D6C00 / 73F160:
	// idle, every 3 frames, more than 20 from its master (XY): sent back, below), the 75 frames between its runs coming from
	// the repeated-command filter (6EFC50, S-B). GGC_RA3_W_HOLDLOOK_STANDIN=1: the 11-10 stand-in, the look does not cut the
	// hold (AI vt+520 taken as false while 7D8120 holds). W-3c: the hold's centre is where it began to hold (778800, E1);
	// GGC_RA3_W_HOLDCENTRE_STANDIN=1: the 11-10 stand-in, its master's position at each look
	const Bool wings = RA3Mover::wingsOn(me);
	const Bool holdLookStandin = GGC_LOGIC_ENV("GGC_RA3_W_HOLDLOOK_STANDIN") && GGC_LOGIC_ENV("GGC_RA3_W_HOLDLOOK_STANDIN")[0] == '1';
	const Bool holdCentreStandin = GGC_LOGIC_ENV("GGC_RA3_W_HOLDCENTRE_STANDIN") && GGC_LOGIC_ENV("GGC_RA3_W_HOLDCENTRE_STANDIN")[0] == '1';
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
	// OpenCNC (rules 4, M-36 / V-03; IDA round 39 B R39B-18 / R39B-34, E1 + E3: 7D6C00 / 73F160) idle, the original's way: its
	// guard point G = its master's position (GuardPosOffset: no Red Alert 3 object has one, not imported). With a
	// GuardMaxRange, more than 15 from G (3D, [CB16CC] = 225) or more than GuardMaxRange from its master (3D): 73F160; with
	// a LeashRange, still idle after that: 73F160 again (on from the point the first drew). 73F160: GuardWanderRange not 0,
	// the point moved by it at a random angle (on the circle: t22b's points all G + 50.00), its z G's; without status 102
	// and more than 20 from it (XY): there (backTo: 15 with a weapon, else 0). A flying drone (75 over G) draws a point at
	// each idle look: the wander round its factory; on its parent the angle is drawn all the same, no order. STAND-INs:
	// 7ABF90 (its locomotor set back to 0) not done; LEASHED_RETURNING cleared as before (idle within its home of its
	// master), not by 73F160's (+132 & 1) test. GGC_RA3_DRONE_WANDER_OLD=1: as before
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

// ================================================================================================
// RA3SlaveWatcher
// ================================================================================================

//-------------------------------------------------------------------------------------------------
void RA3SlaveWatcherModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "RemoveUpgrade", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3SlaveWatcherModuleData, m_removeUpgrades) },
		{ "LetSlaveLive", INI::parseBool, nullptr, offsetof(RA3SlaveWatcherModuleData, m_letSlaveLive) },
		{ "ForceSameTeam", INI::parseBool, nullptr, offsetof(RA3SlaveWatcherModuleData, m_forceSameTeam) },
		{ "WatchingSpawnedSlave", INI::parseBool, nullptr, offsetof(RA3SlaveWatcherModuleData, m_watchingSpawnedSlave) },
		{ "RequiredStatus", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3SlaveWatcherModuleData, m_requiredStatus) },
		{ "ForbiddenStatus", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3SlaveWatcherModuleData, m_forbiddenStatus) },
		{ "RA3LetSlaveLive", INI::parseBool, nullptr, offsetof(RA3SlaveWatcherModuleData, m_ra3LetSlaveLive) },
		{ "RA3ShareUpgrades", INI::parseBool, nullptr, offsetof(RA3SlaveWatcherModuleData, m_ra3ShareUpgrades) },
		{ "RA3GrantUpgrade", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3SlaveWatcherModuleData, m_ra3GrantUpgrades) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3SlaveWatcher::RA3SlaveWatcher( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData )
{
	const RA3SlaveWatcherModuleData *d = getRA3SlaveWatcherModuleData();
	const Bool poll = !d->m_letSlaveLive || d->m_forceSameTeam || d->m_watchingSpawnedSlave;
	setWakeFrame(getObject(), poll ? UPDATE_SLEEP(CHECK_FRAMES) : UPDATE_SLEEP_FOREVER);
}

//-------------------------------------------------------------------------------------------------
RA3SlaveWatcher::~RA3SlaveWatcher()
{
}

//-------------------------------------------------------------------------------------------------
RA3SlaveWatcher *RA3SlaveWatcher::of(const Object *obj)
{
	static const NameKeyType key = NAMEKEY("RA3SlaveWatcher");
	return obj ? static_cast<RA3SlaveWatcher *>(obj->findUpdateModule(key)) : nullptr;
}

static Bool ra3SlaveWatcherOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_SLAVE_WATCHER_RA3_OLD");
	return TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

static void ra3SyncSlaveUpgrades( const Object *master, Object *slave )
{
	if (master == nullptr || slave == nullptr || TheUpgradeCenter == nullptr)
		return;
	for (const UpgradeTemplate *u = TheUpgradeCenter->firstUpgradeTemplate(); u != nullptr; u = u->friend_getNext())
	{
		if (u->getUpgradeType() != UPGRADE_TYPE_OBJECT)
			continue;
		const Bool mHas = master->hasUpgrade(u);
		const Bool sHas = slave->hasUpgrade(u);
		if (mHas && !sHas)
			slave->giveUpgrade(u);
		else if (!mHas && sHas)
			slave->removeUpgrade(u);
	}
}

//-------------------------------------------------------------------------------------------------
void RA3SlaveWatcher::addSlave( ObjectID slave )
{
	if (std::find(m_slaves.begin(), m_slaves.end(), slave) == m_slaves.end())
		m_slaves.push_back(slave);
	const RA3SlaveWatcherModuleData *d = getRA3SlaveWatcherModuleData();
	if (ra3SlaveWatcherOn() && d->m_ra3ShareUpgrades)
		if (Object *s = TheGameLogic->findObjectByID(slave))
			ra3SyncSlaveUpgrades(getObject(), s);
	const Bool poll = !d->m_letSlaveLive || d->m_forceSameTeam || d->m_watchingSpawnedSlave || (ra3SlaveWatcherOn() && d->m_ra3ShareUpgrades);
	setWakeFrame(getObject(), UPDATE_SLEEP(poll ? CHECK_FRAMES : WATCH_FRAMES));
}

//-------------------------------------------------------------------------------------------------
void RA3SlaveWatcher::onDelete( void )
{
	UpdateModule::onDelete();
	const RA3SlaveWatcherModuleData *d = getRA3SlaveWatcherModuleData();
	if (ra3SlaveWatcherOn() && !d->m_ra3LetSlaveLive && TheGameLogic != nullptr)
	{
		// OpenCNC (rules 4, Route 1 R1-1 SLAVE_WATCHER_RA3: 0x7A29D0 SlaveWatcherBehavior_dtorBody kills watched slave with
		// DAMAGE_PENALTY (0) / DEATH_DETONATED (27) when LetSlaveLive (+17) is false, E1 + E2)
		for (ObjectID sid : m_slaves)
		{
			Object *slave = TheGameLogic->findObjectByID(sid);
			if (slave != nullptr && !slave->isEffectivelyDead())
			{
				if (RA3AttachUpdate *att = RA3AttachUpdate::of(slave))
					att->forceDetach();
				slave->kill(DAMAGE_PENALTY, DEATH_DETONATED);
			}
		}
		m_slaves.clear();
	}
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3SlaveWatcher::update()
{
	const RA3SlaveWatcherModuleData *d = getRA3SlaveWatcherModuleData();
	Object *obj = getObject();
	if (obj->isEffectivelyDead())
		return UPDATE_SLEEP_FOREVER;
	if (d->m_watchingSpawnedSlave)
	{
		std::vector<ObjectID> spawned;
		SpawnBehavior::ra3SlavesOf(obj, spawned);
		for (ObjectID sid : spawned)
			if (std::find(m_slaves.begin(), m_slaves.end(), sid) == m_slaves.end())
				m_slaves.push_back(sid);
	}
	Bool valid = TRUE;
	for (const AsciiString &st : d->m_requiredStatus)
		if (!RA3WeaponStatuses::isOn(obj, st.str()))
			valid = FALSE;
	for (const AsciiString &st : d->m_forbiddenStatus)
		if (RA3WeaponStatuses::isOn(obj, st.str()))
			valid = FALSE;
	Bool lost = FALSE;
	for (size_t i = 0; i < m_slaves.size();)
	{
		Object *slave = TheGameLogic->findObjectByID(m_slaves[i]);
		if (slave == nullptr || slave->isEffectivelyDead())
		{
			m_slaves.erase(m_slaves.begin() + i);
			lost = TRUE;
			continue;
		}
		if (!valid && !d->m_letSlaveLive)
		{
			if (RA3AttachUpdate *att = RA3AttachUpdate::of(slave))
				att->forceDetach();
			slave->kill();
			m_slaves.erase(m_slaves.begin() + i);
			lost = TRUE;
			continue;
		}
		if (d->m_forceSameTeam && obj->getTeam() != nullptr && slave->getTeam() != obj->getTeam())
			slave->setTeam(obj->getTeam());
		if (ra3SlaveWatcherOn() && d->m_ra3ShareUpgrades)
			ra3SyncSlaveUpgrades(obj, slave);
		++i;
	}
	// a slave gone: what gave it, again to be had; and 0x77C980 GrantUpgrade (+8) granted
	if (lost)
	{
		for (const AsciiString &name : d->m_removeUpgrades)
			if (const UpgradeTemplate *up = TheUpgradeCenter->findUpgrade(name))
				if (obj->hasUpgrade(up))
					obj->removeUpgrade(up);
		if (ra3SlaveWatcherOn())
			for (const AsciiString &name : d->m_ra3GrantUpgrades)
				if (const UpgradeTemplate *up = TheUpgradeCenter->findUpgrade(name))
					if (!obj->hasUpgrade(up))
						obj->giveUpgrade(up);
	}
	const Bool poll = !d->m_letSlaveLive || d->m_forceSameTeam || d->m_watchingSpawnedSlave || (ra3SlaveWatcherOn() && d->m_ra3ShareUpgrades && !m_slaves.empty());
	if (m_slaves.empty())
		return poll ? UPDATE_SLEEP(CHECK_FRAMES) : UPDATE_SLEEP_FOREVER;
	return UPDATE_SLEEP(poll ? CHECK_FRAMES : WATCH_FRAMES);
}

//-------------------------------------------------------------------------------------------------
void RA3SlaveWatcher::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version: its slaves */
//-------------------------------------------------------------------------------------------------
void RA3SlaveWatcher::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	UnsignedShort count = (UnsignedShort)m_slaves.size();
	xfer->xferUnsignedShort( &count );
	if (xfer->getXferMode() == XFER_LOAD)
		m_slaves.resize(count);
	for (UnsignedShort i = 0; i < count; ++i)
		xfer->xferObjectID( &m_slaves[i] );
}

//-------------------------------------------------------------------------------------------------
void RA3SlaveWatcher::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}

// ================================================================================================
// RA3PassiveAreaEffect
// ================================================================================================

//-------------------------------------------------------------------------------------------------
void RA3PassiveAreaEffectModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "EffectRadius", INI::parseReal, nullptr, offsetof(RA3PassiveAreaEffectModuleData, m_radius) },
		{ "HealingPointsPerSecond", INI::parseReal, nullptr, offsetof(RA3PassiveAreaEffectModuleData, m_pointsPerSecond) },
		{ "HealingPercentPerSecond", INI::parsePercentToReal, nullptr, offsetof(RA3PassiveAreaEffectModuleData, m_percentPerSecond) },
		{ "RA3HealingPercentRaw", INI::parseReal, nullptr, offsetof(RA3PassiveAreaEffectModuleData, m_ra3PercentRaw) },	// (E153 12-05, ARP-8)
		{ "MaxBeneficiaries", INI::parseUnsignedInt, nullptr, offsetof(RA3PassiveAreaEffectModuleData, m_maxBeneficiaries) },
		{ "AffectAttached", INI::parseBool, nullptr, offsetof(RA3PassiveAreaEffectModuleData, m_affectAttached) },
		{ "AffectWoundedOnly", INI::parseBool, nullptr, offsetof(RA3PassiveAreaEffectModuleData, m_woundedOnly) },
		{ "NonStackable", INI::parseBool, nullptr, offsetof(RA3PassiveAreaEffectModuleData, m_nonStackable) },
		{ "AffectContained", INI::parseBool, nullptr, offsetof(RA3PassiveAreaEffectModuleData, m_affectContained) },
		{ "AffectUnderAttack", INI::parseBool, nullptr, offsetof(RA3PassiveAreaEffectModuleData, m_affectUnderAttack) },
		{ "Filter", parseFilter, nullptr, offsetof(RA3PassiveAreaEffectModuleData, m_filter) },
		{ "ContainerFilter", parseFilter, nullptr, offsetof(RA3PassiveAreaEffectModuleData, m_containerFilter) },
		{ "RequiredStatus", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3PassiveAreaEffectModuleData, m_requiredStatus) },
		{ "ForbiddenStatus", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3PassiveAreaEffectModuleData, m_forbiddenStatus) },
		{ "HealFX", INI::parseFXList, nullptr, offsetof(RA3PassiveAreaEffectModuleData, m_healFX) },
		{ "DisabledTypesToProcess", DisabledMaskType::parseFromINI, nullptr, offsetof(RA3PassiveAreaEffectModuleData, m_disabledTypesToProcess) },
		{ "SurveyDelayFrames", INI::parseUnsignedInt, nullptr, offsetof(RA3PassiveAreaEffectModuleData, m_surveyDelayFrames) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3PassiveAreaEffect::RA3PassiveAreaEffect( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData )
{
	const RA3PassiveAreaEffectModuleData *d = getRA3PassiveAreaEffectModuleData();
	setWakeFrame(getObject(), UPDATE_SLEEP(d->m_radius < 0 || d->m_nonStackable ? toNextMapHeal() : HEAL_FRAMES));
}

//-------------------------------------------------------------------------------------------------
RA3PassiveAreaEffect::~RA3PassiveAreaEffect()
{
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3PassiveAreaEffect::update()
{
	const RA3PassiveAreaEffectModuleData *d = getRA3PassiveAreaEffectModuleData();
	Object *obj = getObject();
	if (obj->isEffectivelyDead())
		return UPDATE_SLEEP_FOREVER;
	// (R6.9 (4)) the whole map's and the non-stacking ones heal on the same frames, more rarely
	const Bool aligned = d->m_radius < 0 || d->m_nonStackable;
	// OpenCNC (rules 4, M-36; IDA round 39 B R39B-21 / R39B-33, E1 + E3: 763BA0 / 7A2080 / 74C640) a local one (not the whole
	// map's, not a non-stacking one) looks every SurveyDelayFrames (20; its own phase, not set again when it attaches: t22b-1
	// 983 0, 981 10, 982 5 (mod 20)), each time healing (HealingPercentPerSecond x the maximum + HealingPointsPerSecond) / 15
	// x that (the repair drone's 26.67 a pulse); AffectAttached only a parent within CloseEnoughRange (73B730).
	// GGC_RA3_PASSIVE_PULSE_OLD=1: every HEAL_FRAMES (5), as before
	const Bool pulseNew = !aligned && Pathfinder::ra3Rules4Game() &&
		!(GGC_LOGIC_ENV("GGC_RA3_PASSIVE_PULSE_OLD") && GGC_LOGIC_ENV("GGC_RA3_PASSIVE_PULSE_OLD")[0] == '1');
	const UnsignedInt local = pulseNew ? std::max<UnsignedInt>(d->m_surveyDelayFrames, 1) : HEAL_FRAMES;
	const UnsignedInt frames = aligned ? MAP_HEAL_FRAMES : local;
	const UpdateSleepTime again = UPDATE_SLEEP(aligned ? toNextMapHeal() : local);
	if (aligned && TheGameLogic->getFrame() % MAP_HEAL_FRAMES != 0)
		return again;
	if (obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) || obj->testStatus(OBJECT_STATUS_SOLD))
		return again;
	for (const AsciiString &st : d->m_requiredStatus)
		if (!RA3WeaponStatuses::isOn(obj, st.str()))
			return again;
	for (const AsciiString &st : d->m_forbiddenStatus)
		if (RA3WeaponStatuses::isOn(obj, st.str()))
			return again;
	const Bool fx = d->m_healFX && TheGameLogic->getFrame() % HEAL_FX_FRAMES < frames;
	if (d->m_nonStackable && s_healedNow.frame != TheGameLogic->getFrame())
	{
		s_healedNow.frame = TheGameLogic->getFrame();
		s_healedNow.healed.clear();
	}
	auto heal = [&](Object *target)
	{
		BodyModuleInterface *body = target->getBodyModule();
		if (body == nullptr || target->isEffectivelyDead() || body->getHealth() >= body->getMaxHealth())
			return;
		// (R6.10 (2)) not the ones under attack (hurt in the last 3 s)
		if (!d->m_affectUnderAttack)
		{
			const UnsignedInt *hurt = body->getLastDamageTimestamp();
			const UnsignedInt now = TheGameLogic->getFrame();
			if (hurt && now >= *hurt && now - *hurt < UNDER_ATTACK_FRAMES)
				return;
		}
		// OpenCNC (rules 4, E153 12-05, package 9B: ARP-8 / R42B-26) HealingPercentPerSecond as the data holds it;
		// GGC_RA3_RAWPCT_HEALPCT_OLD=1: the percent read back, as before
		const Bool rawPct = d->m_ra3PercentRaw >= 0.0f && Pathfinder::ra3Rules4Game() &&
			!(GGC_LOGIC_ENV("GGC_RA3_RAWPCT_HEALPCT_OLD") && GGC_LOGIC_ENV("GGC_RA3_RAWPCT_HEALPCT_OLD")[0] == '1');
		const Real amount = (d->m_pointsPerSecond + (rawPct ? d->m_ra3PercentRaw : d->m_percentPerSecond) * body->getMaxHealth()) * (Real)frames / (Real)LOGICFRAMES_PER_SECOND;
		if (amount <= 0)
			return;
		if (d->m_nonStackable && !s_healedNow.healed.insert(std::make_pair(target->getID(), (const void *)d)).second)
			return;
		target->attemptHealing(amount, obj);
		if (fx)
			FXList::doFXObj(d->m_healFX, target);
	};
	// (R6.9 (4)) the whole map: its player's (not the neutral one's) and his allies' that the filter takes, also inside
	// what the container filter takes
	if (d->m_radius < 0)
	{
		const Player *owner = obj->getControllingPlayer();
		if (!owner || !owner->isPlayableSide())
			return again;
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
		{
			if (o == obj || o->isEffectivelyDead() || (d->m_filter.isSet() && !d->m_filter.matches(o, obj)))
				continue;
			if (const Object *in = o->getContainedBy())
				if (!d->m_affectContained || (d->m_containerFilter.isSet() && !d->m_containerFilter.matches(in, obj)))
					continue;
			const BodyModuleInterface *body = o->getBodyModule();
			if (d->m_woundedOnly && (body == nullptr || body->getHealth() >= body->getMaxHealth()))
				continue;
			heal(o);
		}
		return again;
	}
	// the one it is attached to (a repair drone on its vehicle)
	if (d->m_affectAttached)
		if (const RA3AttachUpdate *attach = RA3AttachUpdate::of(obj))
			if (Object *parent = TheGameLogic->findObjectByID(attach->getParentID()))
				if (!pulseNew || attach->ra3CloseToParent())
					heal(parent);
	// the ones around it, the nearest first
	if (d->m_radius > 0)
	{
		SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(obj, d->m_radius, FROM_BOUNDINGSPHERE_2D, nullptr,
		                                                                          ITER_SORTED_NEAR_TO_FAR);
		MemoryPoolObjectHolder hold(iter);
		UnsignedInt count = 0;
		for (Object *o = iter->first(); o; o = iter->next())
		{
			if (o == obj || o->isEffectivelyDead() || (d->m_filter.isSet() && !d->m_filter.matches(o, obj)))
				continue;
			const BodyModuleInterface *body = o->getBodyModule();
			if (d->m_woundedOnly && (body == nullptr || body->getHealth() >= body->getMaxHealth()))
				continue;
			heal(o);
			if (d->m_maxBeneficiaries > 0 && ++count >= d->m_maxBeneficiaries)
				break;
		}
	}
	return again;
}

//-------------------------------------------------------------------------------------------------
void RA3PassiveAreaEffect::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
//-------------------------------------------------------------------------------------------------
void RA3PassiveAreaEffect::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3PassiveAreaEffect::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
