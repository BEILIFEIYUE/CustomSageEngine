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
// RA3PlayerPowerManagerBehavior.cpp -- 1:1 module for PlayerPowerManagerBehavior.xsd
// (XML type PlayerPowerManager, retail ctor 0x0071CE30, hash 0x2E021907).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "Common/INI.h"
#include "Common/Xfer.h"
#include "GameLogic/Module/RA3PlayerPowerManagerBehavior.h"
#include "GameLogic/RA3SpecialPowerTemplate.h"

//-------------------------------------------------------------------------------------------------
void RA3PlayerPowerManagerBehaviorModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "SpecialPowerTemplate", RA3SpecialPowerStore::parseRA3SpecialPowerTemplateINI, nullptr, offsetof(RA3PlayerPowerManagerBehaviorModuleData, m_specialPowerTemplate) },
		{ "OnAvailableEvaEvent",  INI::parseAsciiString,          nullptr, offsetof(RA3PlayerPowerManagerBehaviorModuleData, m_onAvailableEvaEvent) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3PlayerPowerManagerBehavior::RA3PlayerPowerManagerBehavior( Thing *thing, const ModuleData *moduleData )
	: UpdateModule( thing, moduleData )
{
	setWakeFrame( getObject(), UPDATE_SLEEP_FOREVER );
}

//-------------------------------------------------------------------------------------------------
RA3PlayerPowerManagerBehavior::~RA3PlayerPowerManagerBehavior()
{
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3PlayerPowerManagerBehavior::update()
{
	return UPDATE_SLEEP_FOREVER;
}

//-------------------------------------------------------------------------------------------------
void RA3PlayerPowerManagerBehavior::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3PlayerPowerManagerBehavior::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3PlayerPowerManagerBehavior::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
