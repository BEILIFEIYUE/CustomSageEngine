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
// RA3ModelConditionEvaEventSelectorClientBehavior -- 1:1 module for ModelConditionEvaEventSelectorClientBehavior.xsd
//-------------------------------------------------------------------------------------------------
class RA3ModelConditionEvaEventSelectorClientBehaviorModuleData : public RA3SoundSelectorClientUpdateModuleData
{
public:
	RA3ModelConditionEvaEventSelectorClientBehaviorModuleData() {}
	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3ModelConditionEvaEventSelectorClientBehavior : public RA3SoundSelectorClientUpdate
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3ModelConditionEvaEventSelectorClientBehavior, "RA3ModelConditionEvaEventSelectorClientBehavior")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3ModelConditionEvaEventSelectorClientBehavior, RA3ModelConditionEvaEventSelectorClientBehaviorModuleData)

public:
	RA3ModelConditionEvaEventSelectorClientBehavior(Thing *thing, const ModuleData *moduleData);
};
