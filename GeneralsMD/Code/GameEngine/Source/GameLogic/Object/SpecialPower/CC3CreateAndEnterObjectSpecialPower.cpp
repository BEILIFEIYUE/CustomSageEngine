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

#include "Common/LogicSwitch.h"
#include "Common/NameKeyGenerator.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/CC3CreateAndEnterObjectSpecialPower.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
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
CC3CreateAndEnterObjectSpecialPower *CC3CreateAndEnterObjectSpecialPower::of( const Object *obj, Bool waiting )
{
	static const NameKeyType key = NAMEKEY( "CC3CreateAndEnterObjectSpecialPower" );
	for (BehaviorModule **module = obj->getBehaviorModules(); *module != nullptr; ++module)
		if ((*module)->getModuleNameKey() == key)
		{
			CC3CreateAndEnterObjectSpecialPower *power = static_cast<CC3CreateAndEnterObjectSpecialPower *>( *module );
			if (!waiting || power->m_called != INVALID_ID)
				return power;
		}
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
Bool CC3CreateAndEnterObjectSpecialPower::entersLater()
{
	const char *old = GGC_LOGIC_ENV("GGC_CC3_CALLTRANSPORT_OLD");
	return !(old != nullptr && old[0] == '1');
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
		else if (entersLater())
		{
			// (640CD6; the status stays: nothing of the original takes it off)
			RA3WeaponStatuses::set( getObject(), "DELAYED_ENTER_STRUCTURE", TRUE );
			m_called = made->getID();
			ai->wakeAIUpNow();
		}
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
	* 1: Initial version
	* 2: what is to be entered later */
//-------------------------------------------------------------------------------------------------
void CC3CreateAndEnterObjectSpecialPower::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 2;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	RA3OCLSpecialPower::xfer( xfer );
	if (version >= 2)
		xfer->xferObjectID( &m_called );
}

//-------------------------------------------------------------------------------------------------
void CC3CreateAndEnterObjectSpecialPower::loadPostProcess()
{
	RA3OCLSpecialPower::loadPostProcess();
}
