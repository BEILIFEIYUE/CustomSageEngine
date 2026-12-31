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

//-------------------------------------------------------------------------------------------------
// RA3AimWeaponBehavior -- 1:1 module for AimWeaponBehavior.xsd (0x007020E0)
//-------------------------------------------------------------------------------------------------
class RA3AimWeaponBehaviorModuleData : public UpdateModuleData
{
public:
	Real m_aimLowThreshold = -0.4f;
	Real m_aimHighThreshold = 0.4f;
	Real m_aimNearDistance = 0.0f;
	Real m_aimFarDistance = 0.0f;

	static void buildFieldParse(MultiIniFieldParse &p);
};

class RA3AimWeaponBehavior : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3AimWeaponBehavior, "RA3AimWeaponBehavior" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3AimWeaponBehavior, RA3AimWeaponBehaviorModuleData )

public:
	RA3AimWeaponBehavior( Thing *thing, const ModuleData *moduleData );

	virtual void onObjectCreated() override;
	virtual UpdateSleepTime update() override;

	static Bool ra3AimWeaponOn();

private:
	UnsignedInt aimStep();

	UnsignedInt m_aimDue = 0;
};
