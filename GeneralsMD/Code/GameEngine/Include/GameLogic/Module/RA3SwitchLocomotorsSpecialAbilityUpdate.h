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
// RA3SwitchLocomotorsSpecialAbilityUpdate.h -- Red Alert 3 1.12
// SwitchLocomotorsSpecialAbilityUpdate (0x76BBF0) / SAGE 2.0 base module for
// SwitchLocomotorsSpecialAbilityUpdate.xsd.
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/RA3SpecialAbilityUpdate.h"

//-------------------------------------------------------------------------------------------------
class RA3SwitchLocomotorsSpecialAbilityUpdateModuleData : public RA3SpecialAbilityUpdateModuleData
{
public:
	Bool m_useUpgradedLocomotor = FALSE;
	Bool m_triggersFlight = FALSE;
	Bool m_triggersLanding = FALSE;

	RA3SwitchLocomotorsSpecialAbilityUpdateModuleData() = default;
	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3SwitchLocomotorsSpecialAbilityUpdate : public RA3SpecialAbilityUpdate
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3SwitchLocomotorsSpecialAbilityUpdate, "RA3SwitchLocomotorsSpecialAbilityUpdate")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3SwitchLocomotorsSpecialAbilityUpdate, RA3SwitchLocomotorsSpecialAbilityUpdateModuleData)

public:
	RA3SwitchLocomotorsSpecialAbilityUpdate(Thing *thing, const ModuleData *moduleData);
	virtual Bool ra3CanUseAt(const Coord3D *at, Real angle) const override;

protected:
	virtual void onTriggered(Object *target, const Coord3D &at) override;
};
