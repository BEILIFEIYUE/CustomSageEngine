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
#include "GameLogic/Module/RA3AttachUpdate.h"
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

UpdateSleepTime RA3SpawnedSlaveUpdate::update()
{
	const Bool rauStreamSlave = !(GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD") && GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD")[0] == '1') &&
		!(GGC_LOGIC_ENV("GGC_RAU_STREAM_SLAVE_OLD") && GGC_LOGIC_ENV("GGC_RAU_STREAM_SLAVE_OLD")[0] == '1');
	if (!rauStreamSlave)
		return RA3SlavedUpdate::update();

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
