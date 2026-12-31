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

// RA3CreateAndEnterObjectSpecialPower.cpp -- SAGE 2.0 CreateAndEnterObjectSpecialPower

#include "PreRTS.h"

#include "Common/LogicSwitch.h"
#include "Common/NameKeyGenerator.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3CreateAndEnterObjectSpecialPower.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Orders.h"

//-------------------------------------------------------------------------------------------------
RA3CreateAndEnterObjectSpecialPower::RA3CreateAndEnterObjectSpecialPower( Thing *thing, const ModuleData *moduleData )
	: RA3OCLSpecialPower( thing, moduleData )
{
}

//-------------------------------------------------------------------------------------------------
RA3CreateAndEnterObjectSpecialPower::~RA3CreateAndEnterObjectSpecialPower()
{
}

//-------------------------------------------------------------------------------------------------
RA3CreateAndEnterObjectSpecialPower *RA3CreateAndEnterObjectSpecialPower::of( const Object *obj, Bool waiting )
{
	if (obj == nullptr)
		return nullptr;
	static const NameKeyType key = NAMEKEY( "RA3CreateAndEnterObjectSpecialPower" );
	for (BehaviorModule **module = obj->getBehaviorModules(); *module != nullptr; ++module)
		if ((*module)->getModuleNameKey() == key)
		{
			RA3CreateAndEnterObjectSpecialPower *power = static_cast<RA3CreateAndEnterObjectSpecialPower *>( *module );
			if (!waiting || power->m_called != INVALID_ID)
				return power;
		}
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
Bool RA3CreateAndEnterObjectSpecialPower::entersLater()
{
	const char *old = CSE_LOGIC_ENV("CSE_CC3_CALLTRANSPORT_OLD");
	return !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
void RA3CreateAndEnterObjectSpecialPower::enterMade( ObjectID first )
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
void RA3CreateAndEnterObjectSpecialPower::doSpecialPower( UnsignedInt commandOptions )
{
	const ObjectID first = TheGameLogic->getObjectIDCounter();
	RA3OCLSpecialPower::doSpecialPower( commandOptions );
	enterMade( first );
}

//-------------------------------------------------------------------------------------------------
void RA3CreateAndEnterObjectSpecialPower::doSpecialPowerAtLocation( const Coord3D *loc, Real angle, UnsignedInt commandOptions )
{
	const ObjectID first = TheGameLogic->getObjectIDCounter();
	RA3OCLSpecialPower::doSpecialPowerAtLocation( loc, angle, commandOptions );
	enterMade( first );
}

//-------------------------------------------------------------------------------------------------
void RA3CreateAndEnterObjectSpecialPower::doSpecialPowerAtObject( Object *obj, UnsignedInt commandOptions )
{
	if (obj != nullptr)
		doSpecialPowerAtLocation( obj->getPosition(), INVALID_ANGLE, commandOptions );
}

//-------------------------------------------------------------------------------------------------
void RA3CreateAndEnterObjectSpecialPower::crc( Xfer *xfer )
{
	RA3OCLSpecialPower::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3CreateAndEnterObjectSpecialPower::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 2;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	RA3OCLSpecialPower::xfer( xfer );
	if (version >= 2)
		xfer->xferObjectID( &m_called );
}

//-------------------------------------------------------------------------------------------------
void RA3CreateAndEnterObjectSpecialPower::loadPostProcess()
{
	RA3OCLSpecialPower::loadPostProcess();
}
