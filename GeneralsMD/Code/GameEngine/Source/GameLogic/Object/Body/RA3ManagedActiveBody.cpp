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

// FILE: RA3ManagedActiveBody.cpp /////////////////////////////////////////////////////////////////
// Standalone Red Alert 3 / Uprising ManagedActiveBody module (ManagedActiveBody.xsd).
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/Xfer.h"
#include "GameLogic/Module/RA3ManagedActiveBody.h"

//-------------------------------------------------------------------------------------------------
RA3ManagedActiveBody::RA3ManagedActiveBody(Thing *thing, const ModuleData *moduleData) :
	RA3ActiveBody(thing, moduleData)
{
}

//-------------------------------------------------------------------------------------------------
RA3ManagedActiveBody::~RA3ManagedActiveBody()
{
}

//-------------------------------------------------------------------------------------------------
void RA3ManagedActiveBody::crc(Xfer *xfer)
{
	RA3ActiveBody::crc(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3ManagedActiveBody::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	RA3ActiveBody::xfer(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3ManagedActiveBody::loadPostProcess()
{
	RA3ActiveBody::loadPostProcess();
}
