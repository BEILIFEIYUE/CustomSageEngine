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

// CC3ReplaceSelfUpgrade.cpp -- Command & Conquer 3's (CC3ReplaceSelfUpgrade.h)

#include "PreRTS.h"

#include "Common/Xfer.h"
#include "GameLogic/Module/CC3ReplaceSelfUpgrade.h"

//-------------------------------------------------------------------------------------------------
CC3ReplaceSelfUpgrade::CC3ReplaceSelfUpgrade( Thing *thing, const ModuleData *moduleData ) : RA3ReplaceSelfUpgrade( thing, moduleData ) { }
CC3ReplaceSelfUpgrade::~CC3ReplaceSelfUpgrade() { }
void CC3ReplaceSelfUpgrade::crc( Xfer *xfer ) { RA3ReplaceSelfUpgrade::crc( xfer ); }
/** Xfer method: version 1, initial version */
void CC3ReplaceSelfUpgrade::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	RA3ReplaceSelfUpgrade::xfer( xfer );
}
void CC3ReplaceSelfUpgrade::loadPostProcess() { RA3ReplaceSelfUpgrade::loadPostProcess(); }

//-------------------------------------------------------------------------------------------------
/// (636E4A) at once, facing as it does; a building with no room is left out, this one goes all the same
void CC3ReplaceSelfUpgrade::upgradeImplementation() { replace( TRUE ); }

//-------------------------------------------------------------------------------------------------
CC3GiveOrRestoreUpgradeSpecialPower::CC3GiveOrRestoreUpgradeSpecialPower( Thing *thing, const ModuleData *moduleData ) : RA3GiveOrRestoreUpgradeSpecialPower( thing, moduleData ) { }
CC3GiveOrRestoreUpgradeSpecialPower::~CC3GiveOrRestoreUpgradeSpecialPower() { }
void CC3GiveOrRestoreUpgradeSpecialPower::crc( Xfer *xfer ) { RA3GiveOrRestoreUpgradeSpecialPower::crc( xfer ); }
/** Xfer method: version 1, initial version */
void CC3GiveOrRestoreUpgradeSpecialPower::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	RA3GiveOrRestoreUpgradeSpecialPower::xfer( xfer );
}
void CC3GiveOrRestoreUpgradeSpecialPower::loadPostProcess() { RA3GiveOrRestoreUpgradeSpecialPower::loadPostProcess(); }

