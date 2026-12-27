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
// RA3GatherSlavesUpdate.h -- Red Alert 3 1.12 GatherSlavesUpdate (0x7E1CE0 ctor,
// 0x798830 update; CC3 1.9 0x67186F ctor, 0x6342EC update, 0x5D3EDE disabledMask).
// ---------------------------------------------------------------------------

#pragma once

#include "Common/AsciiString.h"
#include "Common/DisabledTypes.h"
#include "GameLogic/Module/UpdateModule.h"

class Thing;

//-------------------------------------------------------------------------------------------------
class RA3GatherSlavesUpdateModuleData : public UpdateModuleData
{
public:
	AsciiString m_slaveTemplate;
	Real m_radius = 0.0f;
	UnsignedInt m_amount = 0;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3GatherSlavesUpdate : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3GatherSlavesUpdate, "RA3GatherSlavesUpdate")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3GatherSlavesUpdate, RA3GatherSlavesUpdateModuleData)

public:
	RA3GatherSlavesUpdate(Thing *thing, const ModuleData *moduleData);
	// virtual destructor prototype provided by memory pool declaration

	virtual UpdateSleepTime update() override;
	virtual DisabledMaskType getDisabledTypesToProcess() const override { return DISABLEDMASK_ALL; }
};
