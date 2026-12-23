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

#include "Common/ModelState.h"
#include "GameLogic/Module/UpdateModule.h"

class RA3SpecialPowerTemplate;

//-------------------------------------------------------------------------------------------------
class RA3MonitorSpecialPowerTimerUpdateModuleData : public UpdateModuleData
{
public:
	const RA3SpecialPowerTemplate *m_specialPower = nullptr;
	ModelConditionFlags m_readyCondition;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3MonitorSpecialPowerTimerUpdate : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3MonitorSpecialPowerTimerUpdate, "RA3MonitorSpecialPowerTimerUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3MonitorSpecialPowerTimerUpdate, RA3MonitorSpecialPowerTimerUpdateModuleData )

public:
	RA3MonitorSpecialPowerTimerUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual DisabledMaskType getDisabledTypesToProcess() const override { return DISABLEDMASK_ALL; }
	virtual UpdateSleepTime update() override;

private:
	Bool m_ready;
};
