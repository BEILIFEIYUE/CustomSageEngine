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

// RA3MoveToPositionAndEvacuateSpecialPower.cpp -- SAGE 2.0 MoveToPositionAndEvacuateSpecialPower

#include "PreRTS.h"

#include "Common/Xfer.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/RA3MoveToPositionAndEvacuateSpecialPower.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Orders.h"

//-------------------------------------------------------------------------------------------------
RA3MoveToPositionAndEvacuateSpecialPower::RA3MoveToPositionAndEvacuateSpecialPower( Thing *thing, const ModuleData *moduleData )
	: RA3SpecialPowerModule( thing, moduleData )
{
}

//-------------------------------------------------------------------------------------------------
RA3MoveToPositionAndEvacuateSpecialPower::~RA3MoveToPositionAndEvacuateSpecialPower()
{
}

//-------------------------------------------------------------------------------------------------
void RA3MoveToPositionAndEvacuateSpecialPower::doSpecialPowerAtLocation( const Coord3D *loc, Real, UnsignedInt )
{
	const ContainModuleInterface *contain = getObject()->getContain();
	AIUpdateInterface *ai = getObject()->getAI();
	if (loc != nullptr && ai != nullptr && contain != nullptr && contain->getContainCount() > 0)
		RA3Orders::aiMoveToAndEvacuate( ai, RA3Orders::ORIGIN_TRANSPORT, loc, CMD_FROM_PLAYER );
}

//-------------------------------------------------------------------------------------------------
void RA3MoveToPositionAndEvacuateSpecialPower::crc( Xfer *xfer )
{
	RA3SpecialPowerModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3MoveToPositionAndEvacuateSpecialPower::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	RA3SpecialPowerModule::xfer( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3MoveToPositionAndEvacuateSpecialPower::loadPostProcess()
{
	RA3SpecialPowerModule::loadPostProcess();
}
