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

#include "GameLogic/Module/RA3SpawnedSlaveUpdate.h"
#include "Common/LogicSwitch.h"
#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/RA3AttachUpdate.h"
#include "GameLogic/RA3TargetRecord.h"
#include "GameLogic/Module/RA3SlaveWatcher.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Orders.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"
#include "WWMath/DetMath.h"
#include <cmath>

void RA3SpawnedSlaveUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	RA3SlavedUpdateModuleData::buildFieldParse(p);
}

RA3SpawnedSlaveUpdate::RA3SpawnedSlaveUpdate( Thing *thing, const ModuleData *moduleData )
	: RA3SlavedUpdate( thing, moduleData )
{
}

RA3SpawnedSlaveUpdate::~RA3SpawnedSlaveUpdate() {}

/** (Uprising 1.0: 0x755590, E2) the end of a desolator's spray. It goes when what made it is gone. While it does not attack it is a step before its maker, as high
	* as he is, and on nobody. While it does: is it behind him, seen from what he shoots at, it starts over from a step before him; at a place he shoots at it
	* goes there; it lets go of one that is not his target; and he turns to where it is.
	* (Not here: the turret of an IMMOBILE maker looks there, 0x6E8690; who reads what that writes, the turret's +0xA0 to +0xAC, was not found) */
UpdateSleepTime RA3SpawnedSlaveUpdate::spray()
{
	Object *me = getObject();
	Object *maker = TheGameLogic->findObjectByID(me->getProducerID());
	if (maker == nullptr)
	{
		TheGameLogic->destroyObject(me);
		return UPDATE_SLEEP_FOREVER;
	}
	m_master = maker->getID();
	m_registered = TRUE;
	if (RA3SlaveWatcher *watcher = RA3SlaveWatcher::of(maker))
		watcher->addSlave(me->getID());

	RA3AttachUpdate *hold = RA3AttachUpdate::of(me);
	const ObjectID on = hold != nullptr ? hold->getParentID() : INVALID_ID;
	const Coord3D from = *maker->getPosition();
	if (!me->testStatus(OBJECT_STATUS_IS_ATTACKING))
	{
		const Coord3D *ahead = maker->getUnitDirectionVector2D();
		const Coord3D before = { from.x + ahead->x, from.y + ahead->y, from.z + ahead->z };
		me->setPosition(&before);
		if (on != INVALID_ID)
			hold->forceDetach();
		return UPDATE_SLEEP_NONE;
	}

	if (AIUpdateInterface *ai = me->getAI())
	{
		const RA3AIUpdateInterface *his = RA3AIUpdateInterface::of(maker);
		const Object *victim = his != nullptr ? his->getCurrentVictim() : nullptr;
		const RA3TargetRecord *record = his != nullptr ? his->ra3TargetRecord() : nullptr;
		const Coord3D *place = record != nullptr ? record->place() : nullptr;
		Bool startsOver = FALSE;
		if (const Coord3D *at = victim != nullptr ? victim->getPosition() : place)
		{
			Coord3D way = *at;
			way.sub(from);
			const Coord3D *here = me->getPosition();
			if ((here->x - from.x) * way.x + (here->y - from.y) * way.y < 0.0f)
			{
				way.normalize();
				way.add(from);
				me->setPosition(&way);
				startsOver = TRUE;
			}
		}
		if (victim == nullptr && place != nullptr)
			RA3Orders::aiMoveToPosition(ai, RA3Orders::ORIGIN_SLAVE, place, CMD_FROM_AI);
		if (on != INVALID_ID && (victim == nullptr || victim->getID() != on))
			hold->forceDetach();
		if (startsOver)
			return UPDATE_SLEEP_NONE;
	}
	const Coord3D *here = me->getPosition();
	if (!maker->isKindOf(KINDOF_IMMOBILE))
		maker->setOrientation((Real)DetMath::atan2(here->y - from.y, here->x - from.x));
	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3SpawnedSlaveUpdate::update()
{
	const Bool rauStreamSlave = !(CSE_LOGIC_ENV("CSE_RAU_COMPAT_OLD") && CSE_LOGIC_ENV("CSE_RAU_COMPAT_OLD")[0] == '1') &&
		!(CSE_LOGIC_ENV("CSE_RAU_STREAM_SLAVE_OLD") && CSE_LOGIC_ENV("CSE_RAU_STREAM_SLAVE_OLD")[0] == '1');
	if (!rauStreamSlave)
		return RA3SlavedUpdate::update();
	// CSE_RAU_SPRAY_SLAVE_OLD=1: a leash of its own, orders of its own, the maker does not turn
	const char *sprayOld = CSE_LOGIC_ENV("CSE_RAU_SPRAY_SLAVE_OLD");
	if (!(sprayOld != nullptr && sprayOld[0] == '1'))
		return spray();

	const RA3SpawnedSlaveUpdateModuleData *d = getRA3SpawnedSlaveUpdateModuleData();
	Object *me = getObject();
	if (me->isEffectivelyDead())
		return UPDATE_SLEEP_FOREVER;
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
	m_registered = TRUE;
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

void RA3SpawnedSlaveUpdate::crc( Xfer *xfer ) { RA3SlavedUpdate::crc( xfer ); }
void RA3SpawnedSlaveUpdate::xfer( Xfer *xfer )
{
	XferVersion v = 1;
	xfer->xferVersion( &v, 1 );
	RA3SlavedUpdate::xfer( xfer );
}
void RA3SpawnedSlaveUpdate::loadPostProcess() { RA3SlavedUpdate::loadPostProcess(); }
