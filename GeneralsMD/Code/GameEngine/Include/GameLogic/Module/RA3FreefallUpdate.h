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
// RA3FreefallUpdate.h -- 1:1 module for FreefallUpdate.xsd
// (retail FreefallUpdate ctor 0x006F1C20, hash 0xFC222F04).
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/UpdateModule.h"
#include <vector>

class ThingTemplate;

//-------------------------------------------------------------------------------------------------
class RA3FreefallUpdateModuleData : public UpdateModuleData
{
public:
	Real m_initialVelocity = 0.0f;
	Real m_acceleration = 1.0f;
	Real m_terminalVelocity = 15.0f;
	std::vector<Int> m_conditions;

	static void buildFieldParse(MultiIniFieldParse &p);
	static void parseConditions(INI *ini, void *instance, void *store, const void *userData);
};

//-------------------------------------------------------------------------------------------------
class RA3FreefallUpdate : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3FreefallUpdate, "RA3FreefallUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3FreefallUpdate, RA3FreefallUpdateModuleData )

public:
	RA3FreefallUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	static RA3FreefallUpdate *of( const Object *obj );
	static const RA3FreefallUpdateModuleData *dataOf( const ThingTemplate *t );

	/// (7CCCB0) it falls, from so many frames on, as fast on as it goes now: dead for all from now on, killed where it lands
	void startFall( UnsignedInt delay );
	Bool isFalling() const { return m_falling; }
	/// GGC_RA3_FREEFALL_MODULE_OLD=1: the bridge moves what falls from it (RA3BridgeBuilderBehavior::updateAll), after all the updates
	static Bool fallsItself();

	virtual UpdateSleepTime update() override;
	virtual DisabledMaskType getDisabledTypesToProcess() const override { return DISABLEDMASK_ALL; }	///< (7062C0)

private:
	Bool m_falling = FALSE;
	Coord3D m_speed = { 0.0f, 0.0f, 0.0f };	///< (+36) a frame
	Real m_landZ = 0.0f;										///< (+48)
};
