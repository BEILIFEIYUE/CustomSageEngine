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
// RA3LUAEventListBehavior.cpp -- 1:1 module for LUAEventList.xsd
// (retail LUAEventListBehavior ctor 0x006E3920, hash 0xFA6AC8B6).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "Common/INI.h"
#include "Common/Xfer.h"
#include "GameLogic/Module/RA3LUAEventListBehavior.h"

//-------------------------------------------------------------------------------------------------
void RA3LUAEventListBehaviorModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	BehaviorModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "EventListName", INI::parseAsciiString, nullptr, offsetof(RA3LUAEventListBehaviorModuleData, m_eventListName) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3LUAEventListBehavior::RA3LUAEventListBehavior( Thing *thing, const ModuleData *moduleData )
	: BehaviorModule( thing, moduleData )
{
}

//-------------------------------------------------------------------------------------------------
RA3LUAEventListBehavior::~RA3LUAEventListBehavior()
{
}

//-------------------------------------------------------------------------------------------------
void RA3LUAEventListBehavior::crc( Xfer *xfer )
{
	BehaviorModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3LUAEventListBehavior::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	BehaviorModule::xfer( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3LUAEventListBehavior::loadPostProcess()
{
	BehaviorModule::loadPostProcess();
}
