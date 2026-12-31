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
// RA3SwitchLocomotorUpdate.h -- 1:1 module for SwitchLocomotorUpdate.xsd
// (retail SwitchLocomotorUpdate ctor 0x006F7630, update 0x007BC7D0, hash 0x4EDFB24B).
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/LocomotorSet.h"
#include "GameLogic/Module/UpdateModule.h"
#include <vector>

//-------------------------------------------------------------------------------------------------
class RA3SwitchLocomotorUpdateModuleData : public UpdateModuleData
{
public:
	AsciiString m_moduleId;
	Int m_locomotorSet = -1;
	UnsignedInt m_updatePeriodFrames = 15;
	Real m_revealShroudRadius = 0.0f;
	Real m_minimumHealth = 0.0f;
	std::vector<AsciiString> m_objectStatusWhileActive;
	ModelConditionFlags m_modelConditionWhileActive;

	static void buildFieldParse(MultiIniFieldParse &p);
	static void parseLocomotorSet(INI *ini, void *instance, void *store, const void *userData);
	static void parseStatusList(INI *ini, void *instance, void *store, const void *userData);
};

//-------------------------------------------------------------------------------------------------
class RA3SwitchLocomotorUpdate : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3SwitchLocomotorUpdate, "RA3SwitchLocomotorUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3SwitchLocomotorUpdate, RA3SwitchLocomotorUpdateModuleData )

public:
	RA3SwitchLocomotorUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	static Bool ra3SwitchLocoOn();
	static void ra3ListWake( Object *obj, const AsciiString &moduleId, Bool on, Bool stateSetsLocomotor );

	void activateSwitch( Bool on, Bool stateSetsLocomotor );

	virtual UpdateSleepTime update() override;

private:
	void show( Bool on );
	void take( LocomotorSetType set );

	Bool m_active = FALSE;
};
