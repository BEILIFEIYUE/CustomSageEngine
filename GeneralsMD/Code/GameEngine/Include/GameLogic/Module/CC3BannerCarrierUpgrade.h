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
// CC3BannerCarrierUpgrade.h -- Command & Conquer 3 1.9 BannerCarrierUpgrade
// (BannerCarrierUpgrade.xsd, NODMilitantSquad.xml / NODMilitantRocketSquad.xml;
// IDA 0x670E2B ctor, 0x636AD6 upgradeImplementation -> HordeContain+0x130
// 0x65DF9F addBannerCarrier, 0x636B5B removeUpgrade).
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/RA3UpgradeModule.h"

class CC3BannerCarrierUpgradeModuleData : public RA3UpgradeModuleData
{
public:
	CC3BannerCarrierUpgradeModuleData() = default;

	static void buildFieldParse(MultiIniFieldParse &p)
	{
		RA3UpgradeModuleData::buildFieldParse(p);
	}
};

class CC3BannerCarrierUpgrade : public RA3UpgradeModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(CC3BannerCarrierUpgrade, "CC3BannerCarrierUpgrade")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(CC3BannerCarrierUpgrade, CC3BannerCarrierUpgradeModuleData)

public:
	CC3BannerCarrierUpgrade(Thing *thing, const ModuleData *moduleData);

	virtual void undoUpgrade() override;

protected:
	virtual Bool undoneOnlyIfDone() const override { return TRUE; }
	virtual void upgradeImplementation() override;
};
