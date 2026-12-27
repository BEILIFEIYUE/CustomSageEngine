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
// RA3RecallUnitsSpecialPower.h -- 1:1 module for RecallUnitsSpecialPower.xsd
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/RA3SpecialPowerModule.h"

//-------------------------------------------------------------------------------------------------
class RA3RecallUnitsSpecialPowerModuleData : public RA3SpecialPowerModuleData
{
public:
	Int m_maxAircraftToRecall = 0;
	Bool m_playReturnVoice = FALSE;

	RA3RecallUnitsSpecialPowerModuleData() {}
	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3RecallUnitsSpecialPower : public RA3SpecialPowerModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3RecallUnitsSpecialPower, "RA3RecallUnitsSpecialPower" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3RecallUnitsSpecialPower, RA3RecallUnitsSpecialPowerModuleData )

public:
	RA3RecallUnitsSpecialPower( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual void doSpecialPower( UnsignedInt commandOptions ) override;
	virtual Bool ra3CanUse( const Coord3D *at ) const override;

private:
	std::vector<Object *> outside( Int most ) const;

protected:
	virtual void onTriggerSpecialPower( const Coord3D *location ) override;
};
