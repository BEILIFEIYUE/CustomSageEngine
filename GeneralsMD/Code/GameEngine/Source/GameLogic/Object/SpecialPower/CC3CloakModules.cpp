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

// CC3CloakModules.cpp -- Command & Conquer 3's (CC3CloakModules.h)

#include "PreRTS.h"

#include "Common/Xfer.h"
#include "GameLogic/Module/CC3CloakModules.h"
#include "GameLogic/WeaponSetType.h"
#include "GameLogic/Module/StealthUpdate.h"
#include "GameLogic/Object.h"

//-------------------------------------------------------------------------------------------------
CC3GrantUpgradeAreaSpecialPower::CC3GrantUpgradeAreaSpecialPower( Thing *thing, const ModuleData *moduleData ) : RA3GrantUpgradeAreaSpecialPower( thing, moduleData ) { }
CC3GrantUpgradeAreaSpecialPower::~CC3GrantUpgradeAreaSpecialPower() { }
void CC3GrantUpgradeAreaSpecialPower::crc( Xfer *xfer ) { RA3GrantUpgradeAreaSpecialPower::crc( xfer ); }
/** Xfer method: version 1, initial version */
void CC3GrantUpgradeAreaSpecialPower::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	RA3GrantUpgradeAreaSpecialPower::xfer( xfer );
}
void CC3GrantUpgradeAreaSpecialPower::loadPostProcess() { RA3GrantUpgradeAreaSpecialPower::loadPostProcess(); }

//-------------------------------------------------------------------------------------------------
CC3StealthUpgrade::CC3StealthUpgrade( Thing *thing, const ModuleData *moduleData ) : RA3UpgradeModule( thing, moduleData ) { }
CC3StealthUpgrade::~CC3StealthUpgrade() { }
void CC3StealthUpgrade::crc( Xfer *xfer ) { RA3UpgradeModule::crc( xfer ); }
/** Xfer method: version 1, initial version */
void CC3StealthUpgrade::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	RA3UpgradeModule::xfer( xfer );
}
void CC3StealthUpgrade::loadPostProcess() { RA3UpgradeModule::loadPostProcess(); }

//-------------------------------------------------------------------------------------------------
/// (its InvisibilityUpdate, a StealthUpdate here, that is given its stealth: for good)
void CC3StealthUpgrade::canStealth( Bool on )
{
	StealthUpdate *stealth = getObject()->getStealth();
	if (stealth != nullptr && stealth->isGrantedBySpecialPower())
		stealth->receiveGrant( on, 0 );
	else
		getObject()->setStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_CAN_STEALTH ), on );
}
