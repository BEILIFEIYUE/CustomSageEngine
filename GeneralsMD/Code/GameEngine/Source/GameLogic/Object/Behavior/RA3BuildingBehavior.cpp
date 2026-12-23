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
// RA3BuildingBehavior.cpp -- 1:1 module for Building.xsd
// (XML type BuildingBehavior, retail ctor 0x006E1610, hash 0x815A9161).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "Common/INI.h"
#include "Common/Xfer.h"
#include "GameLogic/Module/RA3BuildingBehavior.h"

//-------------------------------------------------------------------------------------------------
void RA3BuildingBehaviorModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "NightWindowObject",     INI::parseAsciiString, nullptr, offsetof(RA3BuildingBehaviorModuleData, m_nightWindowObject) },
		{ "FireWindowObject",      INI::parseAsciiString, nullptr, offsetof(RA3BuildingBehaviorModuleData, m_fireWindowObject) },
		{ "GlowWindowObject",      INI::parseAsciiString, nullptr, offsetof(RA3BuildingBehaviorModuleData, m_glowWindowObject) },
		{ "NightFireWindowObject", INI::parseAsciiString, nullptr, offsetof(RA3BuildingBehaviorModuleData, m_nightFireWindowObject) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3BuildingBehavior::RA3BuildingBehavior( Thing *thing, const ModuleData *moduleData )
	: UpdateModule( thing, moduleData )
{
	setWakeFrame( getObject(), UPDATE_SLEEP_FOREVER );
}

//-------------------------------------------------------------------------------------------------
RA3BuildingBehavior::~RA3BuildingBehavior()
{
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3BuildingBehavior::update()
{
	return UPDATE_SLEEP_FOREVER;
}

//-------------------------------------------------------------------------------------------------
void RA3BuildingBehavior::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3BuildingBehavior::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3BuildingBehavior::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
