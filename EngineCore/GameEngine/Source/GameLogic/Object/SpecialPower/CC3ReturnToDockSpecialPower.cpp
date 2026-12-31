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

// CC3ReturnToDockSpecialPower.cpp -- Command & Conquer 3's (CC3ReturnToDockSpecialPower.h)

#include "PreRTS.h"

#include "Common/Xfer.h"
#include "GameLogic/Module/CC3ReturnToDockSpecialPower.h"
#include "GameLogic/Module/CC3SupplyTruckAIUpdate.h"

//-------------------------------------------------------------------------------------------------
CC3ReturnToDockSpecialPower::CC3ReturnToDockSpecialPower( Thing *thing, const ModuleData *moduleData ) : RA3ReturnToDockSpecialPower( thing, moduleData ) { }
CC3ReturnToDockSpecialPower::~CC3ReturnToDockSpecialPower() { }
void CC3ReturnToDockSpecialPower::crc( Xfer *xfer ) { RA3ReturnToDockSpecialPower::crc( xfer ); }
/** Xfer method: version 1, initial version */
void CC3ReturnToDockSpecialPower::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	RA3ReturnToDockSpecialPower::xfer( xfer );
}
void CC3ReturnToDockSpecialPower::loadPostProcess() { RA3ReturnToDockSpecialPower::loadPostProcess(); }

//-------------------------------------------------------------------------------------------------
Object *CC3ReturnToDockSpecialPower::refinery( Bool empty ) const
{
	const CC3SupplyTruckAIUpdate *truck = CC3SupplyTruckAIUpdate::of( getObject() );
	return truck ? truck->findRefinery( empty ) : nullptr;
}
