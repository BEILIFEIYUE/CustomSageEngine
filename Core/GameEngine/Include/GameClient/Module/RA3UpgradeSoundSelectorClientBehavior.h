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

#include "GameClient/Module/RA3SoundSelectorClientUpdate.h"

//-------------------------------------------------------------------------------------------------
// RA3UpgradeSoundSelectorClientBehavior -- 1:1 module for UpgradeSoundSelectorClientBehavior.xsd
//-------------------------------------------------------------------------------------------------
class RA3UpgradeSoundSelectorClientBehaviorModuleData : public RA3SoundSelectorClientUpdateModuleData
{
public:
	RA3UpgradeSoundSelectorClientBehaviorModuleData() {}
	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3UpgradeSoundSelectorClientBehavior : public RA3SoundSelectorClientUpdate
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3UpgradeSoundSelectorClientBehavior, "RA3UpgradeSoundSelectorClientBehavior")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3UpgradeSoundSelectorClientBehavior, RA3UpgradeSoundSelectorClientBehaviorModuleData)

public:
	RA3UpgradeSoundSelectorClientBehavior(Thing *thing, const ModuleData *moduleData);
};
