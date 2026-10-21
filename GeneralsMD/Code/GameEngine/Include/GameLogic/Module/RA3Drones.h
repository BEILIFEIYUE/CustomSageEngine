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
// RA3Drones.h -- OpenCNC (Red Alert 3, R6.6): drones, the objects that live on what made them.
//
// RA3DieOnProducerDeath (Red Alert 3's DieOnProducerDeathUpdate: the Aircraft carrier's drones): the object dies when
// what made it (its producer: the carrier, whose weapon's OCL made it) is gone or dead, or, with DieOnProducerDisabled,
// disabled. An object that nothing made (put down by a script) lives on.
//
//   Behavior = RA3DieOnProducerDeath ModuleTag_RA3DieOnProducerDeath
//     DieOnProducerDisabled = Yes
//   End
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/UpdateModule.h"

//-------------------------------------------------------------------------------------------------
class RA3DieOnProducerDeathModuleData : public UpdateModuleData
{
public:
	Bool m_dieOnProducerDisabled = FALSE;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3DieOnProducerDeath : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3DieOnProducerDeath, "RA3DieOnProducerDeath" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3DieOnProducerDeath, RA3DieOnProducerDeathModuleData )

public:
	RA3DieOnProducerDeath( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual UpdateSleepTime update() override;
};
