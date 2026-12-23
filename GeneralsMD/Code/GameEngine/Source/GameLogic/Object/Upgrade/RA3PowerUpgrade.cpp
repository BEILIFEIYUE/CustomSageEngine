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
void RA3PowerUpgrade::onDelete()
{
	if (!isAlreadyUpgraded())
		return;
	if (Player *player = getObject()->getControllingPlayer())
		player->removePowerBonus(getObject());
	setUpgradeExecuted(FALSE);
}

//-------------------------------------------------------------------------------------------------
void RA3PowerUpgrade::onCapture(Player *oldOwner, Player *newOwner)
{
	if (!isAlreadyUpgraded())
		return;
	if (getObject()->isDisabled())
		return;
	if (oldOwner)
	{
		oldOwner->removePowerBonus(getObject());
		setUpgradeExecuted(FALSE);
	}
	if (newOwner)
	{
		newOwner->addPowerBonus(getObject());
		setUpgradeExecuted(TRUE);
	}
}

//-------------------------------------------------------------------------------------------------
void RA3PowerUpgrade::upgradeImplementation()
{
	if (Player *player = getObject()->getControllingPlayer())
		player->addPowerBonus(getObject());
}

//-------------------------------------------------------------------------------------------------
void RA3PowerUpgrade::undoUpgrade()
{
	if (Player *player = getObject()->getControllingPlayer())
		player->removePowerBonus(getObject());
}

//-------------------------------------------------------------------------------------------------
void RA3PowerUpgrade::crc(Xfer *xfer)
{
	RA3UpgradeModule::crc(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3PowerUpgrade::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	RA3UpgradeModule::xfer(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3PowerUpgrade::loadPostProcess()
{
	RA3UpgradeModule::loadPostProcess();
	if (isAlreadyUpgraded())
	{
		Object *obj = getObject();
		Player *player = obj->getControllingPlayer();
		if (player && !obj->isDisabled())
			player->addPowerBonus(obj);
	}
}
