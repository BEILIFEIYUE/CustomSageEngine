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
// RA3PowerUpgrade.cpp -- 1:1 Red Alert 3 module for PowerUpgrade.xsd.
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "GameLogic/Module/RA3PowerUpgrade.h"

#include "Common/Player.h"
#include "Common/Xfer.h"
#include "GameLogic/Object.h"

//-------------------------------------------------------------------------------------------------
RA3PowerUpgrade::RA3PowerUpgrade(Thing *thing, const ModuleData *moduleData)
	: RA3UpgradeModule(thing, moduleData)
{
}

//-------------------------------------------------------------------------------------------------
RA3PowerUpgrade::~RA3PowerUpgrade()
{
}

//-------------------------------------------------------------------------------------------------
/// (6F81C0, E1) gone: its player's power without it
void RA3PowerUpgrade::onDelete()
{
	if (isAlreadyUpgraded())
		passBonus(getObject()->getControllingPlayer(), nullptr);
}

//-------------------------------------------------------------------------------------------------
/// (84D790, 84D760) from the one, to the other
void RA3PowerUpgrade::passBonus(Player *from, Player *to)
{
	Object *plant = getObject();
	if (from != nullptr)
		from->removePowerBonus(plant);
	if (from != nullptr || to == nullptr)
		setUpgradeExecuted(FALSE);
	if (to != nullptr)
	{
		to->addPowerBonus(plant);
		setUpgradeExecuted(TRUE);
	}
}

//-------------------------------------------------------------------------------------------------
/// (6F8200, E1) not while it is disabled
void RA3PowerUpgrade::onCapture(Player *oldOwner, Player *newOwner)
{
	if (isAlreadyUpgraded() && !getObject()->isDisabled() && (oldOwner != nullptr || newOwner != nullptr))
		passBonus(oldOwner, newOwner);
}

//-------------------------------------------------------------------------------------------------
/// (6F8270, E1)
void RA3PowerUpgrade::upgradeImplementation()
{
	if (Player *owner = getObject()->getControllingPlayer())
		owner->addPowerBonus(getObject());
}

//-------------------------------------------------------------------------------------------------
/// (its slot 36 is empty in 1.12, C36714: the power stays when the upgrade is taken away. Before, and in Command & Conquer 3: taken back)
void RA3PowerUpgrade::undoUpgrade()
{
	Player *owner = getObject()->getControllingPlayer();
	if (owner != nullptr && !RA3UpgradeMuxData::ownSteps())
		owner->removePowerBonus(getObject());
}

//-------------------------------------------------------------------------------------------------
void RA3PowerUpgrade::crc(Xfer *xfer)
{
	RA3UpgradeModule::crc(xfer);
}

//-------------------------------------------------------------------------------------------------
/// (6F8130, E1) its version, and what every upgrade module saves
void RA3PowerUpgrade::xfer(Xfer *xfer) { xferPlain(xfer); }

//-------------------------------------------------------------------------------------------------
/// (6F8290, E1) the player's power is not in the file. (Before: a disabled one's stayed away, and nothing brought it back)
void RA3PowerUpgrade::loadPostProcess()
{
	RA3UpgradeModule::loadPostProcess();
	if (isAlreadyUpgraded() && (RA3UpgradeMuxData::ownSteps() || !getObject()->isDisabled()))
		upgradeImplementation();
}
