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

// CC3CombineSpecialPowerModule.cpp -- Command & Conquer 3's (CC3CombineSpecialPowerModule.h)

#include "PreRTS.h"

#include "Common/Xfer.h"
#include "GameLogic/Module/CC3CombineSpecialPowerModule.h"

//-------------------------------------------------------------------------------------------------
CC3CombineSpecialPowerModule::CC3CombineSpecialPowerModule( Thing *thing, const ModuleData *moduleData ) : RA3CombineSpecialPower( thing, moduleData ) { }
CC3CombineSpecialPowerModule::~CC3CombineSpecialPowerModule() { }
void CC3CombineSpecialPowerModule::crc( Xfer *xfer ) { RA3CombineSpecialPower::crc( xfer ); }
/** Xfer method: version 1, initial version */
void CC3CombineSpecialPowerModule::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	RA3CombineSpecialPower::xfer( xfer );
}
void CC3CombineSpecialPowerModule::loadPostProcess() { RA3CombineSpecialPower::loadPostProcess(); }

//-------------------------------------------------------------------------------------------------
CC3UncombineSpecialPowerModule::CC3UncombineSpecialPowerModule( Thing *thing, const ModuleData *moduleData ) : RA3UncombineSpecialPower( thing, moduleData ) { }
CC3UncombineSpecialPowerModule::~CC3UncombineSpecialPowerModule() { }
void CC3UncombineSpecialPowerModule::crc( Xfer *xfer ) { RA3UncombineSpecialPower::crc( xfer ); }
/** Xfer method: version 1, initial version */
void CC3UncombineSpecialPowerModule::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	RA3UncombineSpecialPower::xfer( xfer );
}
void CC3UncombineSpecialPowerModule::loadPostProcess() { RA3UncombineSpecialPower::loadPostProcess(); }

