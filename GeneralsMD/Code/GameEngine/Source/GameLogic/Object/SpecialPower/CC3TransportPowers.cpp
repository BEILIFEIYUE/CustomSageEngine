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

// ---------------------------------------------------------------------------
// CC3TransportPowers.cpp -- a called transport leaving (CC3TransportPowers.h, multi-game 1.3.16)
// ---------------------------------------------------------------------------

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine


#include "Common/Xfer.h"
#include "GameLogic/AI.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/CC3TransportPowers.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/RA3Orders.h"	// (S2) commands to units go through here

//-------------------------------------------------------------------------------------------------
CC3FlyOffAfterUnloadUpdate::CC3FlyOffAfterUnloadUpdate( Thing *thing, const ModuleData *moduleData )
	: UpdateModule( thing, moduleData ), m_carried(FALSE), m_leaving(FALSE)
{
	m_edge.zero();
	setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
}

//-------------------------------------------------------------------------------------------------
CC3FlyOffAfterUnloadUpdate::~CC3FlyOffAfterUnloadUpdate()
{
}

//-------------------------------------------------------------------------------------------------
/** twice a second: empty again after carrying someone: off to the nearest edge; there: gone */
//-------------------------------------------------------------------------------------------------
UpdateSleepTime CC3FlyOffAfterUnloadUpdate::update()
{
	const UnsignedInt PERIOD = LOGICFRAMES_PER_SECOND / 2;
	Object *obj = getObject();
	if (obj->isEffectivelyDead())
		return UPDATE_SLEEP_FOREVER;
	AIUpdateInterface *ai = obj->getAI();
	if (m_leaving)
	{
		const Real dx = obj->getPosition()->x - m_edge.x, dy = obj->getPosition()->y - m_edge.y;
		if (dx * dx + dy * dy < 60.0f * 60.0f || (ai && ai->isIdle() && dx * dx + dy * dy < 200.0f * 200.0f))
		{
			TheGameLogic->destroyObject(obj);
			return UPDATE_SLEEP_FOREVER;
		}
		// (sent again if something stopped it)
		if (ai && ai->isIdle())
			RA3Orders::aiMoveToPosition(ai, RA3Orders::ORIGIN_TRANSPORT, &m_edge, CMD_FROM_AI);
		return UPDATE_SLEEP(PERIOD);
	}
	const ContainModuleInterface *contain = obj->getContain();
	const UnsignedInt inside = contain ? contain->getContainCount() : 0;
	if (inside > 0)
		m_carried = TRUE;
	else if (m_carried && ai && ai->isIdle() && !(contain && contain->hasObjectsWantingToEnterOrExit()))
	{
		m_leaving = TRUE;
		m_edge = TheTerrainLogic->findClosestEdgePoint(obj->getPosition());
		RA3Orders::aiMoveToPosition(ai, RA3Orders::ORIGIN_TRANSPORT, &m_edge, CMD_FROM_AI);
	}
	return UPDATE_SLEEP(PERIOD);
}

//-------------------------------------------------------------------------------------------------
void CC3FlyOffAfterUnloadUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
	xfer->xferBool( &m_carried );
	xfer->xferBool( &m_leaving );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version: whether it has carried someone, whether it is leaving and where */
//-------------------------------------------------------------------------------------------------
void CC3FlyOffAfterUnloadUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	xfer->xferBool( &m_carried );
	xfer->xferBool( &m_leaving );
	xfer->xferCoord3D( &m_edge );
}

//-------------------------------------------------------------------------------------------------
void CC3FlyOffAfterUnloadUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
