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
// RA3WanderAIUpdate.h -- Red Alert 3 1.12 WanderAIUpdate (0x7E1340, 0x7DCE20) /
// SAGE 2.0 base module for WanderAIUpdate.xsd (decoupled from ZH WanderAIUpdate).
// ---------------------------------------------------------------------------

#pragma once

#include "Common/ModelState.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"

//-------------------------------------------------------------------------------------------------
class RA3WanderAIUpdateModuleData : public RA3AIUpdateModuleData
{
public:
	ModelConditionFlags m_entryCondition;
	Int m_wanderDistance = 0;
	Bool m_attackAll = FALSE;
	Bool m_selectable = FALSE;

	RA3WanderAIUpdateModuleData() = default;
	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3WanderAIUpdate : public RA3AIUpdateInterface
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3WanderAIUpdate, "RA3WanderAIUpdate")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3WanderAIUpdate, RA3WanderAIUpdateModuleData)

public:
	RA3WanderAIUpdate(Thing *thing, const ModuleData *moduleData);

	virtual UpdateSleepTime update() override;
};
