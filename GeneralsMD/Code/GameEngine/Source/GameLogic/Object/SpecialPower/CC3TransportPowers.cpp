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
// CC3TransportPowers.cpp -- the transport powers (CC3TransportPowers.h, multi-game 1.3.16)
// ---------------------------------------------------------------------------

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine


#include "Common/Player.h"
#include "Common/SageAssetManager.h"
#include "Common/SageAssetStream.h"
#include "Common/SageTokenized.h"
#include "Common/SpecialPower.h"
#include "Common/Xfer.h"
#include "GameLogic/AI.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/CC3TransportPowers.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/ObjectCreationList.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/RA3Orders.h"	// (S2) commands to units go through here

#include <map>

static Int cc3SpecialPowerMoney( const SpecialPowerTemplate *sp )
{
	if (!sp)
		return 0;
	static std::map<const SpecialPowerTemplate *, Int> s_cache;
	const auto it = s_cache.find(sp);
	if (it != s_cache.end())
		return it->second;
	Int money = 0;
	SageAssetManager *mgr = SageAssetManager::forEngineName(sp->getName().str());
	if (mgr)
	{
		Sage::ScopedGame sg(mgr->game());
		const std::string rawName = Sage::stripDefinitionPrefix(sp->getName().str());
		const Sage::Asset *a = mgr->find("SpecialPowerTemplate", rawName.c_str());
		if (a && a->data)
			money = (Int)Sage::TokenObject::root(*a).getInt("Money");
	}
	s_cache[sp] = money;
	return money;
}

//-------------------------------------------------------------------------------------------------
CC3CreateAndEnterSpecialPower::CC3CreateAndEnterSpecialPower( Thing *thing, const ModuleData *moduleData )
	: OCLSpecialPower( thing, moduleData )
{
}

//-------------------------------------------------------------------------------------------------
CC3CreateAndEnterSpecialPower::~CC3CreateAndEnterSpecialPower()
{
}

//-------------------------------------------------------------------------------------------------
/** what the list makes, at the target (or 300 above it), and the user gets into it */
//-------------------------------------------------------------------------------------------------
void CC3CreateAndEnterSpecialPower::createAndEnter( const Coord3D &target, Real angle, UnsignedInt commandOptions )
{
	Object *obj = getObject();
	DisabledMaskType dis = obj->getDisabledFlags();
	dis.set(DISABLED_HELD, 0);
	const Int cost = cc3SpecialPowerMoney( getSpecialPowerTemplate() );
	const Bool canAfford = cost >= 0 || !obj->getControllingPlayer() || obj->getControllingPlayer()->getMoney()->countMoney() >= (UnsignedInt)-cost;
	// (as the base class would not go on: paused, disabled, not enough money)
	if (m_pausedCount > 0 || dis.any() || !canAfford || obj->isEffectivelyDead())
		return;
	Coord3D at = target;
	SpecialPowerModule::doSpecialPowerAtLocation( &at, angle, commandOptions );
	const OCLSpecialPowerModuleData *d = getOCLSpecialPowerModuleData();
	Coord3D where = target;
	if (d->m_createLoc == CREATE_ABOVE_LOCATION)
		where.z += 300.0f;	// (OCLSpecialPower's CREATE_ABOVE_LOCATION_HEIGHT)
	Object *made = ObjectCreationList::create( findOCL(), obj, &where, &at, angle );
	// (as a script's order: what was just made is not in its player's sight yet, which a player's order to get into it
	// needs: ActionManager::canEnterObject)
	if (made && obj->getAI())
		RA3Orders::aiEnter(obj->getAI(), RA3Orders::ORIGIN_TRANSPORT, made, CMD_FROM_SCRIPT );
}

//-------------------------------------------------------------------------------------------------
void CC3CreateAndEnterSpecialPower::doSpecialPower( UnsignedInt commandOptions )
{
	createAndEnter( *getObject()->getPosition(), INVALID_ANGLE, commandOptions );
}

//-------------------------------------------------------------------------------------------------
void CC3CreateAndEnterSpecialPower::doSpecialPowerAtObject( Object *obj, UnsignedInt commandOptions )
{
	if (obj)
		createAndEnter( *obj->getPosition(), INVALID_ANGLE, commandOptions );
}

//-------------------------------------------------------------------------------------------------
void CC3CreateAndEnterSpecialPower::doSpecialPowerAtLocation( const Coord3D *loc, Real angle, UnsignedInt commandOptions )
{
	if (loc)
		createAndEnter( *loc, angle, commandOptions );
}

//-------------------------------------------------------------------------------------------------
void CC3CreateAndEnterSpecialPower::crc( Xfer *xfer )
{
	OCLSpecialPower::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
//-------------------------------------------------------------------------------------------------
void CC3CreateAndEnterSpecialPower::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	OCLSpecialPower::xfer( xfer );
}

//-------------------------------------------------------------------------------------------------
void CC3CreateAndEnterSpecialPower::loadPostProcess()
{
	OCLSpecialPower::loadPostProcess();
}

//-------------------------------------------------------------------------------------------------
CC3MoveAndEvacuateSpecialPower::CC3MoveAndEvacuateSpecialPower( Thing *thing, const ModuleData *moduleData )
	: SpecialPowerModule( thing, moduleData )
{
}

//-------------------------------------------------------------------------------------------------
CC3MoveAndEvacuateSpecialPower::~CC3MoveAndEvacuateSpecialPower()
{
}

//-------------------------------------------------------------------------------------------------
/** to the place, then everyone out */
//-------------------------------------------------------------------------------------------------
void CC3MoveAndEvacuateSpecialPower::doSpecialPowerAtLocation( const Coord3D *loc, Real angle, UnsignedInt commandOptions )
{
	Object *obj = getObject();
	DisabledMaskType dis = obj->getDisabledFlags();
	dis.set(DISABLED_HELD, 0);
	const Int cost = cc3SpecialPowerMoney( getSpecialPowerTemplate() );
	const Bool canAfford = cost >= 0 || !obj->getControllingPlayer() || obj->getControllingPlayer()->getMoney()->countMoney() >= (UnsignedInt)-cost;
	if (loc == nullptr || m_pausedCount > 0 || dis.any() || !canAfford || obj->isEffectivelyDead())
		return;
	SpecialPowerModule::doSpecialPowerAtLocation( loc, angle, commandOptions );
	if (AIUpdateInterface *ai = obj->getAI())
		RA3Orders::aiMoveToAndEvacuate(ai, RA3Orders::ORIGIN_TRANSPORT, loc, CMD_FROM_PLAYER );
}

//-------------------------------------------------------------------------------------------------
void CC3MoveAndEvacuateSpecialPower::doSpecialPowerAtObject( Object *obj, UnsignedInt commandOptions )
{
	if (obj)
		doSpecialPowerAtLocation( obj->getPosition(), INVALID_ANGLE, commandOptions );
}

//-------------------------------------------------------------------------------------------------
void CC3MoveAndEvacuateSpecialPower::crc( Xfer *xfer )
{
	SpecialPowerModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
//-------------------------------------------------------------------------------------------------
void CC3MoveAndEvacuateSpecialPower::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	SpecialPowerModule::xfer( xfer );
}

//-------------------------------------------------------------------------------------------------
void CC3MoveAndEvacuateSpecialPower::loadPostProcess()
{
	SpecialPowerModule::loadPostProcess();
}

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
