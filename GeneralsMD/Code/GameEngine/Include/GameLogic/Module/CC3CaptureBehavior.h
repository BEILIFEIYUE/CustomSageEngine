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
// CC3CaptureBehavior.h -- OpenCNC (Command & Conquer 3, Kane's Wrath: multi-game 1.3.13): what a building does for the
// player who takes it (the games' CaptureBehavior): money (the Tiberium silo's 5000, once if GrantMoneyOneTime), and every
// object of a kind on the map goes with it (the subway hub's stations: SlavedCaptureObject).
//
//   Behavior = CC3CaptureBehavior ModuleTag_CC3Capture
//     GrantMoney = 5000
//     GrantMoneyOneTime = Yes
//     SlavedCaptureObject = CC3_SubwayNode
//   End
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/BehaviorModule.h"

//-------------------------------------------------------------------------------------------------
class CC3CaptureBehaviorModuleData : public BehaviorModuleData
{
public:
	UnsignedInt m_grantMoney = 0;
	Bool m_grantMoneyOneTime = FALSE;
	AsciiString m_slaved;	///< the kind of object that goes with it

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class CC3CaptureBehavior : public BehaviorModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3CaptureBehavior, "CC3CaptureBehavior" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( CC3CaptureBehavior, CC3CaptureBehaviorModuleData )

public:
	CC3CaptureBehavior( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	/// a player (not the neutral one) took it: the money; the slaved objects go to that player too
	virtual void onCapture( Player *oldOwner, Player *newOwner ) override;

private:
	Bool m_granted;	///< the money given (GrantMoneyOneTime)
};
