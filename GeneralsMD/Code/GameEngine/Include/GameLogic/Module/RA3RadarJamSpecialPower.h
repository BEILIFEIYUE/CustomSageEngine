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

// RA3RadarJamSpecialPower.h -- a power that takes the radar from the enemies' and the neutral players (RadarJamSpecialPower; Red
// Alert 3 1.12: 7C9930, 6EB030; none of its units has it; the same in Command & Conquer 3 1.9: 631225)
// For JamDuration each has a record: the place, JamRadius. A negative radius: no radar at all (4DBF50, 845B10); a positive one hides
// what is in it from the radar (no data has one: not done)

#pragma once

#include "GameLogic/Module/RA3SpecialPowerModule.h"

//-------------------------------------------------------------------------------------------------
class RA3RadarJamSpecialPowerModuleData : public RA3SpecialPowerModuleData
{
public:
	UnsignedInt m_duration = 0;	///< JamDuration, frames (cut off: 46BD8F, Scale_orCeil)
	Real m_radius = 0.0f;	///< JamRadius
	/// milliseconds; the frames cut off
	static void parseFrames( INI *ini, void *instance, void *store, const void *userData );

	static void buildFieldParse( MultiIniFieldParse &p );
};

//-------------------------------------------------------------------------------------------------
class RA3RadarJamSpecialPower : public RA3SpecialPowerModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3RadarJamSpecialPower, "RA3RadarJamSpecialPower" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3RadarJamSpecialPower, RA3RadarJamSpecialPowerModuleData )

public:
	RA3RadarJamSpecialPower( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

protected:
	virtual void onTriggerSpecialPower( const Coord3D *location ) override;
};
