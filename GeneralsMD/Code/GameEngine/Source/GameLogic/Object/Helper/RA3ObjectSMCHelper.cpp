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
// RA3ObjectSMCHelper.cpp -- 1:1 module for ObjectSMCHelper.xsd
// (retail ObjectSMCHelper ctor 0x0071FB50, hash 0x7F72F242).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "Common/Xfer.h"
#include "GameLogic/Module/RA3ObjectSMCHelper.h"
#include "GameLogic/Object.h"

//-------------------------------------------------------------------------------------------------
void RA3ObjectSMCHelperModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
}

//-------------------------------------------------------------------------------------------------
RA3ObjectSMCHelper::RA3ObjectSMCHelper( Thing *thing, const ModuleData *moduleData )
	: ObjectHelper( thing, moduleData )
{
	setWakeFrame( getObject(), UPDATE_SLEEP_FOREVER );
}

//-------------------------------------------------------------------------------------------------
RA3ObjectSMCHelper::~RA3ObjectSMCHelper()
{
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3ObjectSMCHelper::update()
{
	getObject()->clearSpecialModelConditionStates();
	return UPDATE_SLEEP_FOREVER;
}

//-------------------------------------------------------------------------------------------------
void RA3ObjectSMCHelper::crc( Xfer *xfer )
{
	ObjectHelper::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3ObjectSMCHelper::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	ObjectHelper::xfer( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3ObjectSMCHelper::loadPostProcess()
{
	ObjectHelper::loadPostProcess();
}
