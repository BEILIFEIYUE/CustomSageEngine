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

// CC3StealthDetectorUpdate.cpp -- Command & Conquer 3 1.9 StealthDetectorUpdate (0x602AD6, 0x62404B)

#include "PreRTS.h"

#include "Common/Xfer.h"
#include "GameLogic/Module/CC3StealthDetectorUpdate.h"

//-------------------------------------------------------------------------------------------------
CC3StealthDetectorUpdate::CC3StealthDetectorUpdate(Thing *thing, const ModuleData *moduleData)
	: RA3StealthDetectorUpdate(thing, moduleData)
{
}

//-------------------------------------------------------------------------------------------------
CC3StealthDetectorUpdate::~CC3StealthDetectorUpdate()
{
}

//-------------------------------------------------------------------------------------------------
void CC3StealthDetectorUpdate::crc(Xfer *xfer)
{
	RA3StealthDetectorUpdate::crc(xfer);
	upgradeMuxCRC(xfer);
}

//-------------------------------------------------------------------------------------------------
void CC3StealthDetectorUpdate::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	RA3StealthDetectorUpdate::xfer(xfer);
	upgradeMuxXfer(xfer);
}

//-------------------------------------------------------------------------------------------------
void CC3StealthDetectorUpdate::loadPostProcess()
{
	RA3StealthDetectorUpdate::loadPostProcess();
	upgradeMuxLoadPostProcess();
}
