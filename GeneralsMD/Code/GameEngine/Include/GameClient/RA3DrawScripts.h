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
// RA3DrawScripts.h -- OpenCNC (Red Alert 3, 2026-10-29): the Lua of the draw modules' animation states.
//
// A Red Alert 3 draw module's AnimationState may have a <Script>: Lua the game runs when the drawable enters that state
// (891 in the game's data). Before, RA3ModelDraw picked a few patterns out of the text (the sub-object calls anywhere in
// it, `if Prev == "A" then CurDrawableSetTransitionAnimState("T") end` chains); now each script runs in a Lua state of
// its own (RA3Lua: the sandbox and its limits), with the functions it calls:
//
// - CurDrawableShowSubObject(name), CurDrawableHideSubObject(name): a part of the model shown or hidden while in this
//   state; CurDrawableShowSubObjectPermanently(name), CurDrawableHideSubObjectPermanently(name): for good;
// - CurDrawablePrevAnimationState(): the StateName of the state before ("" none), as the data writes it;
// - CurDrawableSetTransitionAnimState(name): the transition state (PARSE_TRANSITION) to play before this one;
// - CurDrawablePlaySound(name): an audio event at the drawable.
//
// The script's globals stay between runs (they are the scripts' own: `Prev = CurDrawablePrevAnimationState()`). What
// it asked for comes back in a Result, in the order it was asked, for the draw to do. Only the client runs them:
// replays and CRCs do not depend on them. GGC_RA3_DRAW_SCRIPTS=1 logs each run and what it did.
// ---------------------------------------------------------------------------

#pragma once

#include "Common/AsciiString.h"

#include <string>
#include <vector>

//-------------------------------------------------------------------------------------------------
class RA3DrawScripts
{
public:
	struct SubObject
	{
		std::string name;
		bool show = false;
		bool permanent = false;
	};
	/// what a run of a script asked for
	struct Result
	{
		std::vector<SubObject> subObjects;     ///< in the order called
		std::string transition;                ///< CurDrawableSetTransitionAnimState's (the last one); "" none
		std::vector<std::string> sounds;       ///< CurDrawablePlaySound's
	};

	/// a script's id (>= 1; the same text: the same id), compiled the first time; 0 when it is empty or does not compile
	/// (the error logged once). chunkName names it in messages ("AlliedAntiAirVehicleTech1/0 FORMATION_PREVIEW")
	static int compile(const std::string &source, const std::string &chunkName);
	/// runs script `id` (prevState: what CurDrawablePrevAnimationState answers); FALSE when it failed (the error logged;
	/// what it asked for before the error is in `out`)
	static bool run(int id, const std::string &prevState, Result &out);
	/// `GGC_RA3_DRAW_SCRIPTS=1`: each run logged
	static bool logging();
};
