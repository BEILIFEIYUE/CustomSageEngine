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

// CC3CreateAndEnterObjectSpecialPower.cpp -- Command & Conquer 3: what the list makes, its user gets into

#include "PreRTS.h"

#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/CC3CreateAndEnterObjectSpecialPower.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Orders.h"

//-------------------------------------------------------------------------------------------------
CC3CreateAndEnterObjectSpecialPower::CC3CreateAndEnterObjectSpecialPower( Thing *thing, const ModuleData *moduleData )
	: RA3OCLSpecialPower( thing, moduleData )
{
}

//-------------------------------------------------------------------------------------------------
CC3CreateAndEnterObjectSpecialPower::~CC3CreateAndEnterObjectSpecialPower()
{
}

//-------------------------------------------------------------------------------------------------
void CC3CreateAndEnterObjectSpecialPower::enterMade( ObjectID first )
{
	AIUpdateInterface *ai = getObject()->getAI();
	for (ObjectID id = first; ai != nullptr && id < TheGameLogic->getObjectIDCounter(); id = (ObjectID)( (Int)id + 1 ))
	{
		Object *made = TheGameLogic->findObjectByID( id );
		if (made == nullptr)
			continue;
		if (made->getAI() == nullptr)
			RA3Orders::aiEnter( ai, RA3Orders::ORIGIN_TRANSPORT, made, CMD_FROM_SCRIPT );
		else
			fprintf( stderr, "[cc3power] frame %u: %s made, not entered (DELAYED_ENTER_STRUCTURE: not yet)\n", TheGameLogic->getFrame(),
			         made->getTemplate()->getName().str() );
	}
}

//-------------------------------------------------------------------------------------------------
void CC3CreateAndEnterObjectSpecialPower::doSpecialPower( UnsignedInt commandOptions )
{
	const ObjectID first = TheGameLogic->getObjectIDCounter();
	RA3OCLSpecialPower::doSpecialPower( commandOptions );
	enterMade( first );
}

//-------------------------------------------------------------------------------------------------
void CC3CreateAndEnterObjectSpecialPower::doSpecialPowerAtLocation( const Coord3D *loc, Real angle, UnsignedInt commandOptions )
{
	const ObjectID first = TheGameLogic->getObjectIDCounter();
	RA3OCLSpecialPower::doSpecialPowerAtLocation( loc, angle, commandOptions );
	enterMade( first );
}

//-------------------------------------------------------------------------------------------------
void CC3CreateAndEnterObjectSpecialPower::doSpecialPowerAtObject( Object *obj, UnsignedInt commandOptions )
{
	if (obj != nullptr)
		doSpecialPowerAtLocation( obj->getPosition(), INVALID_ANGLE, commandOptions );
}

//-------------------------------------------------------------------------------------------------
void CC3CreateAndEnterObjectSpecialPower::crc( Xfer *xfer )
{
	RA3OCLSpecialPower::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
//-------------------------------------------------------------------------------------------------
void CC3CreateAndEnterObjectSpecialPower::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	RA3OCLSpecialPower::xfer( xfer );
}

//-------------------------------------------------------------------------------------------------
void CC3CreateAndEnterObjectSpecialPower::loadPostProcess()
{
	RA3OCLSpecialPower::loadPostProcess();
}
