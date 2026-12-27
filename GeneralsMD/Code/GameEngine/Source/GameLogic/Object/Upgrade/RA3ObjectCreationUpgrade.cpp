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
#include "Common/LogicSwitch.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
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
	: UpdateModule(thing, moduleData),
	  m_ownUpdate(RA3ObjectExtension::isNew(GGC_LOGIC_ENV("GGC_RA3_CREATION_UPDATE_OLD")))
{
}

//-------------------------------------------------------------------------------------------------
RA3ObjectCreationUpgrade::~RA3ObjectCreationUpgrade()
{
}

//-------------------------------------------------------------------------------------------------
void RA3ObjectCreationUpgrade::make()
{
	if (const RA3ObjectCreationList *what = getRA3ObjectCreationUpgradeModuleData()->m_ocl)
		RA3ObjectCreationList::create(what, getObject(), nullptr);
}

//-------------------------------------------------------------------------------------------------
/// (6DBB00, E1) one that is going already goes on as it is
void RA3ObjectCreationUpgrade::upgradeImplementation()
{
	if (!m_ownUpdate)
	{
		make();
		return;
	}
	if (m_going)
		return;
	m_going = TRUE;
	m_due = TheGameLogic->getFrame() + getRA3ObjectCreationUpgradeModuleData()->m_delay;
	setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
}

//-------------------------------------------------------------------------------------------------
/// (78AA80, E1) awake each frame till it has made its object, then asleep. (RemoveUpgrade, GrantUpgrade, UseBuildingProduction, FadeInTime, Angle: nothing in
/// the data has them)
UpdateSleepTime RA3ObjectCreationUpgrade::update()
{
	if (!m_going || TheGameLogic->getFrame() <= m_due)
		return UPDATE_SLEEP_NONE;
	make();
	return UPDATE_SLEEP_FOREVER;
}

//-------------------------------------------------------------------------------------------------
/// (7AC9F0, E1) it can be set going again. (DestroyWhenSold, what it made dies: nothing in the data has it)
void RA3ObjectCreationUpgrade::undoUpgrade()
{
	m_going = FALSE;
	m_due = UPDATE_SLEEP_FOREVER;
}

//-------------------------------------------------------------------------------------------------
/// (75D4B0, 6E8580; RA3UpgradeModule's) a Permanent one is neither undone nor open again
Bool RA3ObjectCreationUpgrade::resetUpgrade(const RA3UpgradeMaskType &keyMask)
{
	return !(RA3UpgradeMuxData::ownSteps() && isPermanent()) && RA3UpgradeMux::resetUpgrade(keyMask);
}

void RA3ObjectCreationUpgrade::takeBack()
{
	if (isPermanent())
		return;
	undoUpgrade();
	setUpgradeExecuted(FALSE);
}

//-------------------------------------------------------------------------------------------------
void RA3ObjectCreationUpgrade::crc(Xfer *xfer)
{
	UpdateModule::crc(xfer);
	RA3UpgradeMux::upgradeMuxCRC(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3ObjectCreationUpgrade::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 2;	// 2: (6F8160) its update, whether it is going, and till when
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	XferVersion one = 1;	// (RA3UpgradeModule's)
	xfer->xferVersion(&one, one);
	if (version >= 2)
	{
		UpdateModule::xfer(xfer);
		xfer->xferBool(&m_going);
		xfer->xferUnsignedInt(&m_due);
	}
	else
	{
		BehaviorModule::xfer(xfer);
	}
	upgradeMuxXfer(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3ObjectCreationUpgrade::loadPostProcess()
{
	UpdateModule::loadPostProcess();
	RA3UpgradeMux::upgradeMuxLoadPostProcess();
}
