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

#pragma once

#include "GameLogic/Module/UpdateModule.h"
#include <vector>

//-------------------------------------------------------------------------------------------------
// RA3ChargeWeaponUpdate -- 1:1 module for ChargeWeaponUpdate.xsd (0x006F0F10 / 0x0073C140)
//-------------------------------------------------------------------------------------------------
class RA3ChargeWeaponUpdateModuleData : public UpdateModuleData
{
public:
	Int m_chargeFrames = 0;
	Int m_overChargeFrames = 0;
	Real m_overChargePercent = 0.0f;
	std::vector<AsciiString> m_requiredStatus;
	std::vector<AsciiString> m_forbiddenStatus;

	static void buildFieldParse(MultiIniFieldParse &p);
};

class RA3ChargeWeaponUpdate : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3ChargeWeaponUpdate, "RA3ChargeWeaponUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3ChargeWeaponUpdate, RA3ChargeWeaponUpdateModuleData )

public:
	RA3ChargeWeaponUpdate( Thing *thing, const ModuleData *moduleData );

	virtual void onObjectCreated() override;
	virtual UpdateSleepTime update() override;

	static Bool hasCharge(const Object *obj);
	static Real chargeOf(const Object *obj);
	static void chargeReset(Object *obj);

private:
	UnsignedInt chargeStep();

	Real m_charge = 0.0f;
	UnsignedInt m_chargeStart = 0;
	UnsignedInt m_chargeDue = 0;
};
