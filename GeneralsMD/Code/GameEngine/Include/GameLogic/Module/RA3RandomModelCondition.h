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
// RA3RandomModelCondition.h -- Red Alert 3 1.12 RandomModelConditionBehavior
// (0x704A20) / SAGE 2.0 base module for RandomModelCondition.xsd.
// ---------------------------------------------------------------------------

#pragma once

#include "Common/ModelState.h"
#include "GameLogic/Module/CreateModule.h"

#include <vector>

//-------------------------------------------------------------------------------------------------
class RA3RandomModelConditionModuleData : public CreateModuleData
{
public:
	std::vector<ModelConditionFlags> m_conditionSets;

	RA3RandomModelConditionModuleData() = default;
	static void buildFieldParse(MultiIniFieldParse &p);
	static void parseConditionsEntry(INI *ini, void *instance, void *store, const void *userData);
};

//-------------------------------------------------------------------------------------------------
class RA3RandomModelCondition : public CreateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3RandomModelCondition, "RA3RandomModelCondition")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3RandomModelCondition, RA3RandomModelConditionModuleData)

public:
	RA3RandomModelCondition(Thing *thing, const ModuleData *moduleData);

	virtual void onCreate() override;
	virtual void onBuildComplete() override;
};
