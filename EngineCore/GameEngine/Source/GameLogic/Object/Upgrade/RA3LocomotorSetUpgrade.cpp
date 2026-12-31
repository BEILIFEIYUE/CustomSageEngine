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

// RA3LocomotorSetUpgrade.cpp -- Red Alert 3 1.12 (0x7E1740) / CC3 1.9 (0x670FA5, 0x5C923B, 0x5C925B)
// LocomotorSetUpgrade.

#include "PreRTS.h"

#include "Common/INI.h"
#include "Common/Xfer.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3LocomotorSetUpgrade.h"
#include "GameLogic/Object.h"

//-------------------------------------------------------------------------------------------------
void RA3LocomotorSetUpgradeModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	RA3UpgradeModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "KillLocomotorUpgrade", INI::parseBool, nullptr, offsetof(RA3LocomotorSetUpgradeModuleData, m_killLocomotorUpgrade) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3LocomotorSetUpgrade::RA3LocomotorSetUpgrade(Thing *thing, const ModuleData *moduleData)
	: RA3UpgradeModule(thing, moduleData)
{
}

//-------------------------------------------------------------------------------------------------
RA3LocomotorSetUpgrade::~RA3LocomotorSetUpgrade()
{
}

//-------------------------------------------------------------------------------------------------
// CC3 1.9 0x5C923B / RA3 1.12 0x7E1740: apply or clear LOCOMOTORSET_UPGRADED per KillLocomotorUpgrade.
void RA3LocomotorSetUpgrade::upgradeImplementation()
{
	Object *obj = getObject();
	AIUpdateInterface *ai = obj ? obj->getAIUpdateInterface() : nullptr;
	if (ai != nullptr)
		ai->setLocomotorUpgrade(!getRA3LocomotorSetUpgradeModuleData()->m_killLocomotorUpgrade ? TRUE : FALSE);
}

//-------------------------------------------------------------------------------------------------
// CC3 1.9 0x5C925B: restore LOCOMOTORSET_NORMAL when upgrade is removed.
void RA3LocomotorSetUpgrade::undoUpgrade()
{
	Object *obj = getObject();
	AIUpdateInterface *ai = obj ? obj->getAIUpdateInterface() : nullptr;
	if (ai != nullptr)
		ai->setLocomotorUpgrade(FALSE);
	setUpgradeExecuted(FALSE);
}

//-------------------------------------------------------------------------------------------------
void RA3LocomotorSetUpgrade::crc(Xfer *xfer)
{
	RA3UpgradeModule::crc(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3LocomotorSetUpgrade::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	RA3UpgradeModule::xfer(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3LocomotorSetUpgrade::loadPostProcess()
{
	RA3UpgradeModule::loadPostProcess();
}
