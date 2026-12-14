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

// FILE: SpecialAbility.cpp /////////////////////////////////////////////////////////////
// Author: Kris Morness, July 2002
// Desc:   This is the class that handles processing of any special attack from a unit. There are
//         many different styles and rules for various attacks.
///////////////////////////////////////////////////////////////////////////////////////////////////

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/Player.h"
#include "Common/Xfer.h"
#include "GameLogic/Object.h"
#include "GameLogic/Module/SpecialAbility.h"

///////////////////////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
SpecialAbility::SpecialAbility( Thing *thing, const ModuleData *moduleData )
												: SpecialPowerModule( thing, moduleData )
{

}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
SpecialAbility::~SpecialAbility()
{

}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void SpecialAbility::doSpecialPowerAtLocation( const Coord3D *loc, Real angle, UnsignedInt commandOptions )
{
	// (OpenCNC, R5.13: Red Alert 3's are used while held in place, SpecialPowerModule::isBlockedByDisabled)
	// OpenCNC (rules 4, E256 12-14, SP_DISABLED_GATE: R51-16, 70AB10, E2) the original's gate (SpecialPowerModule::ra3GateBlocks; =1:
	// isBlockedByDisabled, as before)
	if (ra3GateBlocks())
		return;

	// sanity
	if( loc == nullptr )
		return;

	// call the base class action cause we are *EXTENDING* functionality
	SpecialPowerModule::doSpecialPowerAtLocation( loc, angle, commandOptions );
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void SpecialAbility::doSpecialPowerAtObject( Object *obj, UnsignedInt commandOptions )
{
	// (OpenCNC, R5.13: Red Alert 3's are used while held in place, SpecialPowerModule::isBlockedByDisabled)
	// OpenCNC (rules 4, E256 12-14, SP_DISABLED_GATE: R51-16, 70AB10, E2) the original's gate (SpecialPowerModule::ra3GateBlocks; =1:
	// isBlockedByDisabled, as before)
	if (ra3GateBlocks())
		return;

	if (!obj)
		return;

	// call the base class action cause we are *EXTENDING* functionality
	SpecialPowerModule::doSpecialPowerAtObject( obj, commandOptions );
}


// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void SpecialAbility::doSpecialPower( UnsignedInt commandOptions )
{
	// (OpenCNC, R5.13: Red Alert 3's are used while held in place, SpecialPowerModule::isBlockedByDisabled)
	// OpenCNC (rules 4, E256 12-14, SP_DISABLED_GATE: R51-16, 70AB10, E2) the original's gate (SpecialPowerModule::ra3GateBlocks; =1:
	// isBlockedByDisabled, as before)
	if (ra3GateBlocks())
		return;

	// call the base class action cause we are *EXTENDING* functionality
	SpecialPowerModule::doSpecialPower( commandOptions );
}

// ------------------------------------------------------------------------------------------------
/** CRC */
// ------------------------------------------------------------------------------------------------
void SpecialAbility::crc( Xfer *xfer )
{

	// extend base class
	SpecialPowerModule::crc( xfer );

}

// ------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
// ------------------------------------------------------------------------------------------------
void SpecialAbility::xfer( Xfer *xfer )
{

	// version
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	// extend base class
	SpecialPowerModule::xfer( xfer );

}

// ------------------------------------------------------------------------------------------------
/** Load post process */
// ------------------------------------------------------------------------------------------------
void SpecialAbility::loadPostProcess()
{

	// extend base class
	SpecialPowerModule::loadPostProcess();

}
