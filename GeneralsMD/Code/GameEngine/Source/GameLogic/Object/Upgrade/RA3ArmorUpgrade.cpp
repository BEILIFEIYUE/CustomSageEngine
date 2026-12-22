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
// RA3ArmorUpgrade.cpp -- 1:1 Red Alert 3 module for ArmorUpgrade.xsd
// (retail RAU 0x007B17F0).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "GameLogic/Module/RA3ArmorUpgrade.h"

#include "Common/Xfer.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Object.h"

//-------------------------------------------------------------------------------------------------
RA3ArmorUpgrade::RA3ArmorUpgrade(Thing *thing, const ModuleData *moduleData)
	: RA3UpgradeModule(thing, moduleData)
{
}

//-------------------------------------------------------------------------------------------------
RA3ArmorUpgrade::~RA3ArmorUpgrade()
{
}

//-------------------------------------------------------------------------------------------------
void RA3ArmorUpgrade::upgradeImplementation()
{
	Object *obj = getObject();
	if (!obj)
		return;
	const RA3ArmorUpgradeModuleData *d = getRA3ArmorUpgradeModuleData();
	if (d && d->m_ignoreArmorUpgrade)
		return;
	if (BodyModuleInterface *body = obj->getBodyModule())
	{
		const ArmorSetType flag = d ? d->m_armorSetFlag : ARMORSET_PLAYER_UPGRADE;
		if (d && d->m_killArmorUpgrade)
			body->clearArmorSetFlag(flag);
		else
			body->setArmorSetFlag(flag);
	}
}

//-------------------------------------------------------------------------------------------------
void RA3ArmorUpgrade::undoUpgrade()
{
	Object *obj = getObject();
	if (!obj)
		return;
	const RA3ArmorUpgradeModuleData *d = getRA3ArmorUpgradeModuleData();
	if (d && d->m_ignoreArmorUpgrade)
		return;
	if (BodyModuleInterface *body = obj->getBodyModule())
	{
		const ArmorSetType flag = d ? d->m_armorSetFlag : ARMORSET_PLAYER_UPGRADE;
		if (d && d->m_killArmorUpgrade)
			body->setArmorSetFlag(flag);
		else
			body->clearArmorSetFlag(flag);
	}
}

//-------------------------------------------------------------------------------------------------
void RA3ArmorUpgrade::crc(Xfer *xfer)
{
	RA3UpgradeModule::crc(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3ArmorUpgrade::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	RA3UpgradeModule::xfer(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3ArmorUpgrade::loadPostProcess()
{
	RA3UpgradeModule::loadPostProcess();
}
