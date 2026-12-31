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
/// (79AB40 -> 6FD900, E1) the object's command set is this one
void RA3CommandSetUpgrade::upgradeImplementation()
{
	setOverride(getRA3CommandSetUpgradeModuleData()->m_newCommandSet);
}

//-------------------------------------------------------------------------------------------------
/// (6FD900, 6FD980: 86B2D0 tells the command bar, only when it changes. Before: told every time)
void RA3CommandSetUpgrade::setOverride(const AsciiString &commandSet)
{
	Object *obj = getObject();
	const AsciiString before = obj->getCommandSetString();
	obj->setCommandSetStringOverride(commandSet);
	if (TheControlBar != nullptr && (!RA3UpgradeMuxData::ownSteps() || before != obj->getCommandSetString()))
		TheControlBar->markUIDirty();
}

//-------------------------------------------------------------------------------------------------
/// (79AB80 -> 6FD980, E1) the template's own again, unless another has set its own since
void RA3CommandSetUpgrade::undoUpgrade()
{
	const AsciiString &mine = getRA3CommandSetUpgradeModuleData()->m_newCommandSet;
	if (mine.isNotEmpty() && getObject()->getCommandSetString() == mine)
		setOverride(AsciiString::TheEmptyString);
}

//-------------------------------------------------------------------------------------------------
/// (775940, E1; asked of every module whenever the object's upgrades are looked at: 779220) undone and done again: of several whose upgrades
/// are held the last module's command set stays, whichever came first
void RA3CommandSetUpgrade::lookAgain(const RA3UpgradeMaskType &held)
{
	if (isAlreadyUpgraded())
	{
		undoUpgrade();
		setUpgradeExecuted(FALSE);
	}
	attemptUpgrade(held);
}

//-------------------------------------------------------------------------------------------------
void RA3CommandSetUpgrade::crc(Xfer *xfer)
{
	RA3UpgradeModule::crc(xfer);
}

//-------------------------------------------------------------------------------------------------
/// (6F8130, E1) its version, and what every upgrade module saves
void RA3CommandSetUpgrade::xfer(Xfer *xfer) { xferPlain(xfer); }

//-------------------------------------------------------------------------------------------------
void RA3CommandSetUpgrade::loadPostProcess()
{
	RA3UpgradeModule::loadPostProcess();
}
