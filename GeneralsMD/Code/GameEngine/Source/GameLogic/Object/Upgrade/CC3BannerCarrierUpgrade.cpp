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

// CC3BannerCarrierUpgrade.cpp -- Command & Conquer 3 1.9 BannerCarrierUpgrade (0x670E2B, 0x636AD6, 0x636B5B).

#include "PreRTS.h"

#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/CC3BannerCarrierUpgrade.h"
#include "GameLogic/Module/RA3HordeContain.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"

//-------------------------------------------------------------------------------------------------
CC3BannerCarrierUpgrade::CC3BannerCarrierUpgrade(Thing *thing, const ModuleData *moduleData)
	: RA3UpgradeModule(thing, moduleData)
{
}

//-------------------------------------------------------------------------------------------------
CC3BannerCarrierUpgrade::~CC3BannerCarrierUpgrade()
{
}

//-------------------------------------------------------------------------------------------------
// CC3 1.9 0x636AD6: apply CustomAnimAndDuration, then if owner is a HORDE with HordeContain and
// not in-progress under construction, invoke HordeContain::addBannerCarrier (0x65DF9F).
void CC3BannerCarrierUpgrade::upgradeImplementation()
{
	Object *me = getObject();
	if (me == nullptr)
		return;

	getCC3BannerCarrierUpgradeModuleData()->m_upgradeMuxData.m_customAnim.show(me, TRUE);

	const Bool isHorde = me->isKindOf(KINDOF_MOB_NEXUS) ||
		RA3GameObjectTemplate::of(me->getTemplate()).hasKindOfExtra(RA3GameObjectTemplate::RA3_KIND_HORDE);
	if (isHorde)
	{
		if (RA3HordeContain *horde = RA3HordeContain::of(me))
		{
			if (!me->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))
				horde->grantBannerCarrier();
		}
	}
}

//-------------------------------------------------------------------------------------------------
// CC3 1.9 0x636B5B: clear CustomAnimAndDuration when upgrade is removed.
void CC3BannerCarrierUpgrade::undoUpgrade()
{
	Object *me = getObject();
	if (me != nullptr)
		getCC3BannerCarrierUpgradeModuleData()->m_upgradeMuxData.m_customAnim.show(me, FALSE);
}

//-------------------------------------------------------------------------------------------------
void CC3BannerCarrierUpgrade::crc(Xfer *xfer)
{
	RA3UpgradeModule::crc(xfer);
	upgradeMuxCRC(xfer);
}

//-------------------------------------------------------------------------------------------------
void CC3BannerCarrierUpgrade::xfer(Xfer *xfer)
{
	xferPlain(xfer);
}

//-------------------------------------------------------------------------------------------------
void CC3BannerCarrierUpgrade::loadPostProcess()
{
	RA3UpgradeModule::loadPostProcess();
	upgradeMuxLoadPostProcess();
}
