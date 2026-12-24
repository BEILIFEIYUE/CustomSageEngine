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

// CC3UpgradeGrantModules.cpp -- Command & Conquer 3's (CC3UpgradeGrantModules.h)

#include "PreRTS.h"

#include "Common/Xfer.h"
#include "GameLogic/Module/CC3UpgradeGrantModules.h"

//-------------------------------------------------------------------------------------------------
CC3GrantUpgradeCreate::CC3GrantUpgradeCreate( Thing *thing, const ModuleData *moduleData ) : RA3GrantUpgradeCreate( thing, moduleData ) { }
CC3GrantUpgradeCreate::~CC3GrantUpgradeCreate() { }
void CC3GrantUpgradeCreate::crc( Xfer *xfer ) { RA3GrantUpgradeCreate::crc( xfer ); }
/** Xfer method: version 1, initial version */
void CC3GrantUpgradeCreate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	RA3GrantUpgradeCreate::xfer( xfer );
}
void CC3GrantUpgradeCreate::loadPostProcess() { RA3GrantUpgradeCreate::loadPostProcess(); }

//-------------------------------------------------------------------------------------------------
CC3UpgradeDie::CC3UpgradeDie( Thing *thing, const ModuleData *moduleData ) : RA3UpgradeDie( thing, moduleData ) { }
CC3UpgradeDie::~CC3UpgradeDie() { }
void CC3UpgradeDie::crc( Xfer *xfer ) { RA3UpgradeDie::crc( xfer ); }
/** Xfer method: version 1, initial version */
void CC3UpgradeDie::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	RA3UpgradeDie::xfer( xfer );
}
void CC3UpgradeDie::loadPostProcess() { RA3UpgradeDie::loadPostProcess(); }

//-------------------------------------------------------------------------------------------------
CC3RemoveUpgradeUpgrade::CC3RemoveUpgradeUpgrade( Thing *thing, const ModuleData *moduleData ) : RA3RemoveUpgradeUpgrade( thing, moduleData ) { }
CC3RemoveUpgradeUpgrade::~CC3RemoveUpgradeUpgrade() { }
void CC3RemoveUpgradeUpgrade::crc( Xfer *xfer ) { RA3RemoveUpgradeUpgrade::crc( xfer ); }
/** Xfer method: version 1, initial version */
void CC3RemoveUpgradeUpgrade::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	RA3RemoveUpgradeUpgrade::xfer( xfer );
}
void CC3RemoveUpgradeUpgrade::loadPostProcess() { RA3RemoveUpgradeUpgrade::loadPostProcess(); }

