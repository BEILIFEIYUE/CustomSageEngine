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

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// FILE: ImmortalBody.cpp ////////////////////////////////////////////////////////////////////////
// Author: Graham Smallwood, April 2002
// Desc:	 Just like Active Body, but won't let health drop below 1
///////////////////////////////////////////////////////////////////////////////////////////////////

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/Xfer.h"
#include "GameLogic/Object.h"
#include "GameLogic/Damage.h"
#include "GameLogic/Module/ImmortalBody.h"
#include "GameLogic/Module/RA3BridgeBuilderBehavior.h"

// PUBLIC FUNCTIONS ///////////////////////////////////////////////////////////////////////////////

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
ImmortalBody::ImmortalBody( Thing *thing, const ModuleData* moduleData )
						 : ActiveBody( thing, moduleData )
{
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
ImmortalBody::~ImmortalBody()
{

}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void ImmortalBody::internalChangeHealth( Real delta )
{
	// Don't let anything changes us to below one hit point
	// (OpenCNC: its own health, ActiveBody's; a bridge shell's getHealth reports its parts')
	delta = max( delta, -ActiveBody::getHealth() + 1 );

	// extend functionality, but I go first because I can't let you die and then fix it, I must prevent
	ActiveBody::internalChangeHealth( delta );

	// nothing -- never mark it as dead.
	DEBUG_ASSERTCRASH( (getHealth() > 0 && !getObject()->isEffectivelyDead() ), ("Immortal objects should never get marked as dead!"));

}

// ------------------------------------------------------------------------------------------------
/** OpenCNC (Red Alert 3, bridges, commit 4; IDA round 20, 20.11.1): a Red Alert 3 bridge's shell (the original's
	* ManagerBody) reports its parts' average health (RA3BridgeBuilderBehavior::shellHealth; GGC_RA3_BRIDGE_SHELLHP_OWN=1:
	* its own); everything else, and its own body's changes, its own */
// ------------------------------------------------------------------------------------------------
Real ImmortalBody::getHealth() const
{
	Real h;
	if (getObject()->isKindOf(KINDOF_BRIDGE) && RA3BridgeBuilderBehavior::shellHealth(getObject(), &h, nullptr))
		return h;
	return ActiveBody::getHealth();
}

// ------------------------------------------------------------------------------------------------
Real ImmortalBody::getMaxHealth() const
{
	Real m;
	if (getObject()->isKindOf(KINDOF_BRIDGE) && RA3BridgeBuilderBehavior::shellHealth(getObject(), nullptr, &m))
		return m;
	return ActiveBody::getMaxHealth();
}

// ------------------------------------------------------------------------------------------------
/** CRC */
// ------------------------------------------------------------------------------------------------
void ImmortalBody::crc( Xfer *xfer )
{

	// extend base class
	ActiveBody::crc( xfer );

}

// ------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
// ------------------------------------------------------------------------------------------------
void ImmortalBody::xfer( Xfer *xfer )
{

	// version
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	// extend base class
	ActiveBody::xfer( xfer );

}

// ------------------------------------------------------------------------------------------------
/** Load post process */
// ------------------------------------------------------------------------------------------------
void ImmortalBody::loadPostProcess()
{

	// extend base class
	ActiveBody::loadPostProcess();

}
