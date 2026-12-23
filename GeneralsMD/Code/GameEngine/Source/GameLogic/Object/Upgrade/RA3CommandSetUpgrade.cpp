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
// RA3CommandSetUpgrade.cpp -- 1:1 Red Alert 3 module for CommandSetUpgrade.xsd
// (retail 0x0079AB80).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "GameLogic/Module/RA3CommandSetUpgrade.h"

#include "Common/Xfer.h"
#include "GameClient/ControlBar.h"
#include "GameLogic/Object.h"

//-------------------------------------------------------------------------------------------------
void RA3CommandSetUpgradeModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	RA3UpgradeModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "CommandSet", INI::parseAsciiString, nullptr, offsetof(RA3CommandSetUpgradeModuleData, m_newCommandSet) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3CommandSetUpgrade::RA3CommandSetUpgrade(Thing *thing, const ModuleData *moduleData)
	: RA3UpgradeModule(thing, moduleData)
{
}

//-------------------------------------------------------------------------------------------------
RA3CommandSetUpgrade::~RA3CommandSetUpgrade()
{
}

//-------------------------------------------------------------------------------------------------
void RA3CommandSetUpgrade::upgradeImplementation()
{
	Object *obj = getObject();
	if (!obj)
		return;
	obj->setCommandSetStringOverride(getRA3CommandSetUpgradeModuleData()->m_newCommandSet);
	if (TheControlBar)
		TheControlBar->markUIDirty();
}

//-------------------------------------------------------------------------------------------------
void RA3CommandSetUpgrade::undoUpgrade()
{
	Object *obj = getObject();
	if (!obj)
		return;
	const RA3CommandSetUpgradeModuleData *d = getRA3CommandSetUpgradeModuleData();
	const AsciiString &now = obj->getCommandSetString();
	if (d->m_newCommandSet.isNotEmpty() && now == d->m_newCommandSet)
	{
		obj->setCommandSetStringOverride(AsciiString::TheEmptyString);
		if (TheControlBar)
			TheControlBar->markUIDirty();
	}
}

//-------------------------------------------------------------------------------------------------
void RA3CommandSetUpgrade::crc(Xfer *xfer)
{
	RA3UpgradeModule::crc(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3CommandSetUpgrade::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	RA3UpgradeModule::xfer(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3CommandSetUpgrade::loadPostProcess()
{
	RA3UpgradeModule::loadPostProcess();
}
