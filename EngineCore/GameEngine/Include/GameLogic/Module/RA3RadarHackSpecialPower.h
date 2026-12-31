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

// RA3RadarHackSpecialPower.h -- a power that stops the enemies' and the neutral players' radar (RadarHackSpecialPower; Red Alert 3
// 1.12: 7C9890; none of its units has it; the same in Command & Conquer 3 1.9: 66054C)
// For HackDuration what is on it stays where it was (B198A0). Its false returns (NumFalseReturns, Radius: 76AB50) are made up and
// kept in the module, and nothing found reads them: left out

#pragma once

#include "GameLogic/Module/RA3SpecialPowerModule.h"

//-------------------------------------------------------------------------------------------------
class RA3RadarHackSpecialPowerModuleData : public RA3SpecialPowerModuleData
{
public:
	UnsignedInt m_duration = 0;	///< HackDuration, frames (cut off: 46BD8F, Scale_orCeil)

	static void buildFieldParse( MultiIniFieldParse &p );
};

//-------------------------------------------------------------------------------------------------
class RA3RadarHackSpecialPower : public RA3SpecialPowerModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3RadarHackSpecialPower, "RA3RadarHackSpecialPower" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3RadarHackSpecialPower, RA3RadarHackSpecialPowerModuleData )

public:
	RA3RadarHackSpecialPower( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

protected:
	virtual void onTriggerSpecialPower( const Coord3D *location ) override;
};
