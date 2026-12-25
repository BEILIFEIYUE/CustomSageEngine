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

// RA3SupplyCenterCreate.cpp -- a refinery the players' harvesters know of (RA3SupplyCenterCreate.h)

#include "PreRTS.h"

#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/ResourceGatheringManager.h"
#include "Common/Xfer.h"
#include "GameLogic/Module/RA3SupplyCenterCreate.h"

//-------------------------------------------------------------------------------------------------
RA3SupplyCenterCreate::RA3SupplyCenterCreate( Thing *thing, const ModuleData *moduleData ) : CreateModule( thing, moduleData )
{
}

//-------------------------------------------------------------------------------------------------
RA3SupplyCenterCreate::~RA3SupplyCenterCreate()
{
}

//-------------------------------------------------------------------------------------------------
/** (6D6F70) once: in every player's list, the last player's first */
//-------------------------------------------------------------------------------------------------
void RA3SupplyCenterCreate::onBuildComplete()
{
	if (!shouldDoOnBuildComplete())
		return;
	CreateModule::onBuildComplete();
	if (ThePlayerList == nullptr)
		return;
	for (Int i = ThePlayerList->getPlayerCount() - 1; i >= 0; --i)
		if (Player *player = ThePlayerList->getNthPlayer( i ))
			if (ResourceGatheringManager *manager = player->getResourceGatheringManager())
				manager->addSupplyCenter( getObject() );
}

//-------------------------------------------------------------------------------------------------
void RA3SupplyCenterCreate::crc( Xfer *xfer )
{
	CreateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method: version 1, initial version */
//-------------------------------------------------------------------------------------------------
void RA3SupplyCenterCreate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	CreateModule::xfer( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3SupplyCenterCreate::loadPostProcess()
{
	CreateModule::loadPostProcess();
}
