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

// CC3TeleportToCasterSpecialPower.cpp -- Command & Conquer 3: a teleport (CC3TeleportToCasterSpecialPower.h)

#include "PreRTS.h"

#include "Common/Xfer.h"
#include "GameLogic/Module/CC3StoreObjectsSpecialPower.h"
#include "GameLogic/Module/CC3TeleportToCasterSpecialPower.h"
#include "GameLogic/Object.h"

//-------------------------------------------------------------------------------------------------
CC3TeleportToCasterSpecialPower::CC3TeleportToCasterSpecialPower( Thing *thing, const ModuleData *moduleData )
	: RA3TeleportToCasterSpecialPower( thing, moduleData )
{
}

//-------------------------------------------------------------------------------------------------
CC3TeleportToCasterSpecialPower::~CC3TeleportToCasterSpecialPower()
{
}

//-------------------------------------------------------------------------------------------------
Bool CC3TeleportToCasterSpecialPower::takeStored( std::vector<ObjectID> &out )
{
	CC3StoreObjectsSpecialPower *store = CC3StoreObjectsSpecialPower::withStored( getObject() );
	if (store == nullptr)
		return FALSE;
	out = store->stored();
	store->clearStored();
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void CC3TeleportToCasterSpecialPower::crc( Xfer *xfer ) { RA3TeleportToCasterSpecialPower::crc( xfer ); }
void CC3TeleportToCasterSpecialPower::xfer( Xfer *xfer )
{
	XferVersion v = 1;
	xfer->xferVersion( &v, 1 );
	RA3TeleportToCasterSpecialPower::xfer( xfer );
}
void CC3TeleportToCasterSpecialPower::loadPostProcess() { RA3TeleportToCasterSpecialPower::loadPostProcess(); }
