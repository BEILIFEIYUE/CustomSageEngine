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

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// FILE: SupplyCenterDockUpdate.h /////////////////////////////////////////////////////////////////////////////
// Author: Graham Smallwood Feb 2002
// Desc:   The action of this dock update is taking boxes and turning them into money for my ownerplayer
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "Common/INI.h"
#include "Common/GameMemory.h"
#include "GameLogic/Module/DockUpdate.h"

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
class SupplyCenterDockUpdateModuleData : public DockUpdateModuleData
{
public:
  SupplyCenterDockUpdateModuleData();
	static void buildFieldParse(MultiIniFieldParse& p);

	UnsignedInt m_grantTemporaryStealthFrames;
	UnsignedInt m_cc3MinDockTime;	///< OpenCNC (multi-game 1.4.1): a harvester stays docked at least this long (frames)
};

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
class SupplyCenterDockUpdate : public DockUpdate
{

	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( SupplyCenterDockUpdate, "SupplyCenterDockUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( SupplyCenterDockUpdate, SupplyCenterDockUpdateModuleData )

public:

	SupplyCenterDockUpdate( Thing *thing, const ModuleData* moduleData );

	virtual DockUpdateInterface* getDockUpdateInterface() override { return this; }
	virtual Bool action( Object* docker, Object *drone = nullptr ) override;	///<For me, this means taking boxes and turning them into money for my ownerplayer

	virtual UpdateSleepTime update() override;
	virtual void onDockReached( Object* docker ) override;	///< OpenCNC (Red Alert 3, the miner module): the turntable turns it

	/// OpenCNC (multi-game 1.4.1): how long a harvester stays docked at least (Command & Conquer 3's MinDockTime; 0: none)
	UnsignedInt getCC3MinDockTime() const { return getSupplyCenterDockUpdateModuleData()->m_cc3MinDockTime; }

	/// OpenCNC (rules 4, E234 12-12, the third cycle's P1 "the miner's unload": R50-51 = R50C-1..4; 7F3AD0 / 8493A0, E1 + E2; t24 / t50a,
	/// E3) a Red Alert 3 miner's load paid frame by frame (RA3DockActionState, RA3FsmTable.cpp) and not folded by the refinery's
	/// PRODUCTION (755490 / 6EE260 are not on its way, E2)
	static Bool ra3RefineStepOn();		///< rules 4 and GGC_RA3_REFINE_STEP_OLD unset
	static Bool ra3RefineNoFoldOn();		///< rules 4 and GGC_RA3_REFINE_NOFOLD_OLD unset
	static Bool ra3RefineLog();			///< GGC_RA3_REFINE_LOG=1: [ra3refine] lines (prints only)
	void ra3FoldLoad( Object *docker );	///< (GGC_RA3_REFINE_NOFOLD_OLD=1 with the steps) its load's worth folded once, at the start
	void ra3PayStep( Object *docker, Int units );	///< that much of its load (fewer if less is left; < 0: the rest and its box) paid now

protected:


};
