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

// ---------------------------------------------------------------------------
// RA3HordeAIUpdate.cpp -- 1:1 module for HordeAIUpdate.xsd
// (retail HordeAIUpdate ctor 0x007CC1C0, hash 0x55D77703).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "Common/Xfer.h"
#include "GameLogic/Module/RA3HordeAIUpdate.h"

//-------------------------------------------------------------------------------------------------
void RA3HordeAIUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	RA3AIUpdateModuleData::buildFieldParse(p);
}

//-------------------------------------------------------------------------------------------------
RA3HordeAIUpdate::RA3HordeAIUpdate( Thing *thing, const ModuleData *moduleData )
	: RA3AIUpdateInterface( thing, moduleData )
{
}

//-------------------------------------------------------------------------------------------------
RA3HordeAIUpdate::~RA3HordeAIUpdate()
{
}

//-------------------------------------------------------------------------------------------------
void RA3HordeAIUpdate::crc( Xfer *xfer )
{
	RA3AIUpdateInterface::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3HordeAIUpdate::xfer( Xfer *xfer )
{
	// Preserve exact XFER_CRC layout of RA3AIUpdateInterface::crc
	if (xfer->getXferMode() == XFER_CRC)
	{
		RA3AIUpdateInterface::xfer( xfer );
		return;
	}
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	RA3AIUpdateInterface::xfer( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3HordeAIUpdate::loadPostProcess()
{
	RA3AIUpdateInterface::loadPostProcess();
}
