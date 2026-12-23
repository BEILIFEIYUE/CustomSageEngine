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
// RA3ObjectCreationUpgrade.cpp -- 1:1 Red Alert 3 module for
// ObjectCreationUpgrade.xsd.
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "GameLogic/Module/RA3ObjectCreationUpgrade.h"

#include "Common/Xfer.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3OCL/RA3ObjectCreationList.h"

//-------------------------------------------------------------------------------------------------
void RA3ObjectCreationUpgradeModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	RA3UpgradeModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "UpgradeObject", RA3ObjectCreationListStore::parseRA3ObjectCreationList, nullptr, offsetof(RA3ObjectCreationUpgradeModuleData, m_ocl) },
		{ "Delay", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3ObjectCreationUpgradeModuleData, m_delay) },
		{ "RemoveUpgrade", INI::parseAsciiString, nullptr, offsetof(RA3ObjectCreationUpgradeModuleData, m_removeUpgrade) },
		{ "GrantUpgrade", INI::parseAsciiString, nullptr, offsetof(RA3ObjectCreationUpgradeModuleData, m_grantUpgrade) },
		{ "ThingToSpawn", INI::parseAsciiString, nullptr, offsetof(RA3ObjectCreationUpgradeModuleData, m_thingToSpawn) },
		{ "Offset", INI::parseCoord3D, nullptr, offsetof(RA3ObjectCreationUpgradeModuleData, m_offset) },
		{ "Angle", INI::parseAngleReal, nullptr, offsetof(RA3ObjectCreationUpgradeModuleData, m_angle) },
		{ "DestroyWhenSold", INI::parseBool, nullptr, offsetof(RA3ObjectCreationUpgradeModuleData, m_destroyWhenSold) },
		{ "FadeInTime", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3ObjectCreationUpgradeModuleData, m_fadeInTime) },
		{ "UseBuildingProduction", INI::parseBool, nullptr, offsetof(RA3ObjectCreationUpgradeModuleData, m_useBuildingProduction) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3ObjectCreationUpgrade::RA3ObjectCreationUpgrade(Thing *thing, const ModuleData *moduleData)
	: RA3UpgradeModule(thing, moduleData)
{
}

//-------------------------------------------------------------------------------------------------
RA3ObjectCreationUpgrade::~RA3ObjectCreationUpgrade()
{
}

//-------------------------------------------------------------------------------------------------
void RA3ObjectCreationUpgrade::onDelete()
{
}

//-------------------------------------------------------------------------------------------------
void RA3ObjectCreationUpgrade::upgradeImplementation()
{
	const RA3ObjectCreationUpgradeModuleData *d = getRA3ObjectCreationUpgradeModuleData();
	if (d && d->m_ocl)
		RA3ObjectCreationList::create(d->m_ocl, getObject(), nullptr);
}

//-------------------------------------------------------------------------------------------------
void RA3ObjectCreationUpgrade::crc(Xfer *xfer)
{
	RA3UpgradeModule::crc(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3ObjectCreationUpgrade::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	RA3UpgradeModule::xfer(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3ObjectCreationUpgrade::loadPostProcess()
{
	RA3UpgradeModule::loadPostProcess();
}
