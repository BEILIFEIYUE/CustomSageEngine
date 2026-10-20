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
// RA3EngineerContain.h -- OpenCNC (Red Alert 3, R5.8): Red Alert 3's EngineerContain. An engineer (who its
// PassengerFilter takes: the CanEnterFilter) gets in and is used up: an enemy's or a neutral building (a tech
// building) becomes his player's; his own or an ally's, when damaged, is repaired to full (and only then may he get
// in). The work is done the frame after he got in (update). FXForCapture / FXForRepair play on the building.
//
//   Behavior = RA3EngineerContain ModuleTag_RA3Contain
//     PassengerFilter = NONE +THING:AlliedEngineer +THING:SovietEngineer +THING:JapanEngineer
//     FXForCapture = RA3FX_FX_Building_Captured
//     FXForRepair = RA3FX_FX_Building_Repaired
//   End
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/OpenContain.h"

class FXList;

//-------------------------------------------------------------------------------------------------
class RA3EngineerContainModuleData : public OpenContainModuleData
{
public:
	const FXList *m_fxForCapture;
	const FXList *m_fxForRepair;

	RA3EngineerContainModuleData();
	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3EngineerContain : public OpenContain
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3EngineerContain, "RA3EngineerContain" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3EngineerContain, RA3EngineerContainModuleData )

public:
	RA3EngineerContain( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual UpdateSleepTime update() override;
	virtual Bool isValidContainerFor( const Object *obj, Bool checkCapacity ) const override;
	virtual Bool isRA3EngineerContain() const override { return TRUE; }

private:
	/// whether the engineer works for the building's player (or an ally): a repair, else a capture
	Bool isFriendly( const Object *engineer ) const;
};
