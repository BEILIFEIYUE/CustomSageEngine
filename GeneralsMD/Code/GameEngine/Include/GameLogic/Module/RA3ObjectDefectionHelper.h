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
// RA3ObjectDefectionHelper.h -- 1:1 module for ObjectDefectionHelper.xsd
// (retail ObjectDefectionHelper ctor 0x00709370, hash 0x18A4208F).
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/ObjectHelper.h"

//-------------------------------------------------------------------------------------------------
class AudioEventRTS;

class RA3ObjectDefectionHelperModuleData : public UpdateModuleData
{
public:
	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3ObjectDefectionHelper : public ObjectHelper
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3ObjectDefectionHelper, "RA3ObjectDefectionHelper" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3ObjectDefectionHelper, RA3ObjectDefectionHelperModuleData )

public:
	RA3ObjectDefectionHelper( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual DisabledMaskType getDisabledTypesToProcess() const override { return DISABLEDMASK_ALL; }
	virtual UpdateSleepTime update() override;
	/// (6EA1B0) it passes for nobody's that long (Object's flag is set already); show: it flashes meanwhile
	void start( UnsignedInt frames, Bool show );

private:
	void playSound( AudioEventRTS sound );

	UnsignedInt m_defectionStartFrame = 0;
	UnsignedInt m_defectionEndFrame = 0;
	Bool m_isDefected = FALSE;
	Real m_phase = 0.0f;			///< the flashing, quicker and quicker
	Bool m_show = FALSE;
};
