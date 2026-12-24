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

// CC3MoveToPositionAndEvacuateSpecialPower.cpp -- Command & Conquer 3: a transport to the place, then everyone out

#include "PreRTS.h"

#include "Common/Xfer.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/CC3MoveToPositionAndEvacuateSpecialPower.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Orders.h"

//-------------------------------------------------------------------------------------------------
CC3MoveToPositionAndEvacuateSpecialPower::CC3MoveToPositionAndEvacuateSpecialPower( Thing *thing, const ModuleData *moduleData )
	: RA3SpecialPowerModule( thing, moduleData )
{
}

//-------------------------------------------------------------------------------------------------
CC3MoveToPositionAndEvacuateSpecialPower::~CC3MoveToPositionAndEvacuateSpecialPower()
{
}

//-------------------------------------------------------------------------------------------------
void CC3MoveToPositionAndEvacuateSpecialPower::doSpecialPowerAtLocation( const Coord3D *loc, Real, UnsignedInt )
{
	const ContainModuleInterface *contain = getObject()->getContain();
	AIUpdateInterface *ai = getObject()->getAI();
	if (loc != nullptr && ai != nullptr && contain != nullptr && contain->getContainCount() > 0)
		RA3Orders::aiMoveToAndEvacuate( ai, RA3Orders::ORIGIN_TRANSPORT, loc, CMD_FROM_PLAYER );
}

//-------------------------------------------------------------------------------------------------
void CC3MoveToPositionAndEvacuateSpecialPower::crc( Xfer *xfer )
{
	RA3SpecialPowerModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
//-------------------------------------------------------------------------------------------------
void CC3MoveToPositionAndEvacuateSpecialPower::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	RA3SpecialPowerModule::xfer( xfer );
}

//-------------------------------------------------------------------------------------------------
void CC3MoveToPositionAndEvacuateSpecialPower::loadPostProcess()
{
	RA3SpecialPowerModule::loadPostProcess();
}
