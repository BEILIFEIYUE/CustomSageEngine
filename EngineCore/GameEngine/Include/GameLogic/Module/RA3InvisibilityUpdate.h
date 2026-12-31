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
// RA3InvisibilityUpdate.h -- Red Alert 3 1.12 InvisibilityUpdate
// (0x6F2850 ctor, 0x6F2A90 update, 0x7114B0 DISABLED_HELD).
// Base class for CC3InvisibilityUpdate.
// ---------------------------------------------------------------------------

#pragma once

#include "Common/AsciiString.h"
#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/WeaponEffect.h"

//-------------------------------------------------------------------------------------------------
class RA3InvisibilityUpdateModuleData : public UpdateModuleData
{
public:
	AsciiString m_invisibilityTemplate;
	Real m_updatePeriodSeconds = 1.0f;
	Real m_inverseRange = 0.0f;
	WeaponObjectFilter m_filter;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3InvisibilityUpdate : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3InvisibilityUpdate, "RA3InvisibilityUpdate")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3InvisibilityUpdate, RA3InvisibilityUpdateModuleData)

public:
	RA3InvisibilityUpdate(Thing *thing, const ModuleData *moduleData);
	// virtual destructor prototype provided by memory pool declaration

	virtual UpdateSleepTime update() override;
	virtual DisabledMaskType getDisabledTypesToProcess() const override { return MAKE_DISABLED_MASK(DISABLED_HELD); }

protected:
	RA3InvisibilityUpdate(Thing *thing, const ModuleData *moduleData, Bool skipInitialWake);
};
