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
// RA3UI.h -- CustomSageEngine (Red Alert 3, R7.4): Red Alert 3's interface as Lua scripts see it.
//
// RA3UI binds a Lua state (GameClient/RA3Lua.h) to an interface player (GameClient/RA3Apt.h): the native module `apt`
// (screens, objects, the mouse, events, strings, sounds), on which the scripts' own module `ui` (Data\Lua\ui.lua) is
// built: the screen stack and the screens' controllers, event handlers, timers, input. The interface's API is ui's;
// apt is what it is made of. Both are described in Data\Lua\ui.lua and tools/ra3/README.md. (R7.5) The native module
// `game` (GameClient/RA3GameAPI.h) is the game's state and the player's commands.
//
// An object of the interface is a userdata holding its id: reading a field of one that is gone is an error (`alive`
// says whether it is still there). Frames are counted from 1, as in Flash and Lua.
//
// The game's interface (instance()) has a Lua state of its own; it is made, in Red Alert 3 mode, when -ra3apt or
// -ra3ui is given (R7.6 / R7.7 make it the game's interface). Each frame the device's drawing calls update(), and a
// message translator gives it the mouse and the keyboard first: what it takes does not reach the game.
//
//   -ra3ui <script>   runs Data\Lua\<script>.lua in the game's interface (after -ra3apt's screens are shown)
// ---------------------------------------------------------------------------

#pragma once

#include "Common/AsciiString.h"

#include <memory>

class RA3Lua;
class RA3AptPlayer;
struct lua_State;

//-------------------------------------------------------------------------------------------------
class RA3UI
{
public:
	/// binds a Lua state to a player of its own (now if it is open, and each time it is opened again: reload)
	explicit RA3UI(RA3Lua &lua);
	~RA3UI();

	RA3AptPlayer &player() { return *m_player; }
	RA3Lua &lua() { return *m_lua; }
	/// whether the scripts' module (Data\Lua\ui.lua) is loaded
	Bool ready() const;

	/// a frame of the interface: the time since the last one, the timelines, the scripts' timers and updates
	void update(UnsignedInt width, UnsignedInt height);
	/// input in window pixels (wheel: notches; key: KeyDefType and KEY_STATE_ flags); TRUE if the interface takes it
	Bool mouseMove(Int x, Int y);
	Bool mouseButton(Bool down, Int hasShift = -1);
	Bool mouseRightButton(Bool down, Int hasShift = -1);	///< (R7.6)
	Bool mouseWheel(Int notches);
	Bool key(Int key, Int state);

	/// the game's interface (Red Alert 3 mode, with -ra3apt or -ra3ui, or create: the scenarios' Lua); nullptr otherwise
	static RA3UI *instance(Bool create = FALSE);
	/// (the engine's shutdown) the game's interface goes
	static void shutdown();

	/// (Lua's C functions) the interface a state is bound to; a Lua error if none
	static RA3UI *of(lua_State *L);

	/// (R7.6) scripts play the game with the mouse (a scenario's Lua, apt.inject): the mouse's own messages go, to the
	/// interface and to the game alike (the window may lie under the player's mouse)
	static void scriptedMouse(Bool on);
	static Bool isScriptedMouse();
	/// (2026-10-29) the mouse over the interface (the last move it took); not over the world
	static Bool mouseOverInterface();
	/// whether a world mouse capture (ui.capture: building placement, aiming, sell/repair) is active
	static Bool worldCaptured();
	/// a map's script keeps the radar from use
	static Bool isRadarDisabled();
	/// TacticalHUD.apt main.messageSurface window coordinates for bottom-left UIMessageDisplay
	static Bool tacticalMessagePosition(Int &outX, Int &outY, Bool &outHidden);

private:
	static void opened(RA3Lua &lua, void *self);
	/// registers apt and loads ui
	void bind();
	/// calls ui.<function> with the nargs arguments on the stack; FALSE (logged) if it failed
	Bool callUi(const char *function, Int nargs, Int nresults);
	/// -ra3apt's screens, -ra3ui's script
	void start();

	RA3Lua *m_lua;
	std::unique_ptr<RA3Lua> m_ownLua;
	std::unique_ptr<RA3AptPlayer> m_player;
	int m_uiRef;					///< the ui module in the registry (LUA_NOREF: not loaded)
	UnsignedInt m_lastTime;			///< ms
	UnsignedInt m_translator;		///< (the game's) its message translator
	Int m_failures;					///< ui.update failing one frame after another
};
