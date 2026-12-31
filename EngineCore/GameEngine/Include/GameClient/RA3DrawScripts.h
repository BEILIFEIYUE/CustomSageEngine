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
// RA3DrawScripts.h -- CustomSageEngine (Red Alert 3): the Lua of the draw modules' animation states (0x00582930).
//
// A Red Alert 3 draw module's AnimationState may have a <Script>: Lua the game runs when the drawable enters that state.
// All 20 callbacks registered by Drawable_registerLuaAPI (0x00582930) are provided:
// - _ALERT(msg)
// - GetFrame()
// - CurDrawableModelcondition(name)
// - CurDrawableObjectStatus(name)
// - CurDrawableShowSubObject(name), CurDrawableHideSubObject(name)
// - CurDrawableShowSubObjectPermanently(name), CurDrawableHideSubObjectPermanently(name)
// - CurDrawableHideModule([tag]), CurDrawableShowModule([tag])
// - CurDrawablePrevAnimationState()
// - CurDrawablePrevAnimation()
// - CurDrawablePrevAnimFraction()
// - CurDrawableGetCurrentTargetDistance()
// - CurDrawableGetCurrentTargetHeight()
// - CurDrawableGetCurrentTargetBearing()
// - CurDrawableSetTransitionAnimState(name) / CurDrawableTransitionAnimState(name)
// - CurDrawableAllowToContinue()
// - CurDrawablePlaySound(name)
// - CurDrawableIsCurrentTargetKindof(kindName)
// - GetClientRandomNumberReal(lo, hi)
// And when a script returns a string (`return "AnimNickName"`), Result::animNickName receives it (0x0090D620).
//
// Only the client runs them: replays and CRCs do not depend on them. CSE_RA3_DRAW_SCRIPTS=1 logs each run.
// ---------------------------------------------------------------------------

#pragma once

#include "Common/AsciiString.h"

#include <string>
#include <vector>

class Drawable;
class Object;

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
	struct ModuleToggle
	{
		std::string tag;        ///< empty: the current draw module itself
		bool show = false;
	};
	struct Context
	{
		std::string prevState;
		std::string prevAnim;
		float prevAnimFraction = 0.0f;
		const Drawable *drawable = nullptr;
		const Object *object = nullptr;
	};
	/// what a run of a script asked for
	struct Result
	{
		std::vector<SubObject> subObjects;     ///< in the order called
		std::vector<ModuleToggle> modules;     ///< CurDrawableHideModule / CurDrawableShowModule
		std::string transition;                ///< CurDrawableSetTransitionAnimState's (the last one); "" none
		std::string animNickName;              ///< string returned by `return "nick"`, "" none (0x0090D620)
		std::vector<std::string> sounds;       ///< CurDrawablePlaySound's
		bool allowToContinue = false;          ///< CurDrawableAllowToContinue() (0x00555DD0)
	};

	/// a script's id (>= 1; the same text: the same id), compiled the first time; 0 when it is empty or does not compile
	/// (the error logged once). chunkName names it in messages ("AlliedAntiAirVehicleTech1/0 FORMATION_PREVIEW")
	static int compile(const std::string &source, const std::string &chunkName);
	/// runs script `id` with full Drawable/Object context; FALSE when it failed
	static bool run(int id, const Context &ctx, Result &out);
	/// backwards-compatible overload
	static bool run(int id, const std::string &prevState, Result &out);
	/// `CSE_RA3_DRAW_SCRIPTS=1`: each run logged
	static bool logging();
};
