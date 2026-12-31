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
// RA3Lua.h -- CustomSageEngine (Red Alert 3, R7.1): the Lua runtime of the Red Alert 3 user interface.
//
// Red Alert 3's screens are Flash movies (APT) whose logic is ActionScript. CustomSageEngine draws the movies itself and writes
// the logic again, in Lua (R7). RA3Lua is one Lua 5.4 state (Dependencies/x64-deps/lua) for those scripts:
//
// - The scripts are CustomSageEngine's own, under Data\Lua\ of the base data (GeneralsMD\RA3Base\Data\Lua): runScript("ui/hud")
//   runs Data\Lua\ui\hud.lua, and require("ui.widgets") in a script runs Data\Lua\ui\widgets.lua once and gives what
//   it returns. Names are letters, digits, '_' and one '/' (runScript) or '.' (require) between parts: nothing outside
//   Data\Lua can be read.
// - A sandbox: the base library without dofile and loadfile (load takes text only, not bytecode), string, table, math,
//   utf8, coroutine, and of os only clock, time, date and difftime. No io, no debug, no package: nothing that writes
//   files, runs programs or reads the environment. print and ocn.log write to the log.
// - Limits: a call that runs more than instructionLimit() instructions is stopped with an error (an endless loop does
//   not hang the game); the state uses at most memoryLimit() bytes (beyond it, allocations fail with Lua's "not
//   enough memory").
// - Errors (in a script, or a call into one) are logged with the file and line, "[ra3lua] Data/Lua/ui/hud.lua:12:
//   attempt to index a nil value (local 'x')", and a traceback, and counted (errorCount, lastError).
// - reload(): a new state that runs again the scripts run with runScript. checkForChanges() does that when a file it
//   loaded changed (compares the files' times; its caller polls it, now and then, while developing).
// - -ra3luatest: runSelfTests() runs each Data\Lua\tests\*.lua in a state of its own (the scripts register cases with
//   require("test"), Data\Lua\test.lua), then the runtime's own checks (errors' file and line, the limits, reload),
//   and logs "[ra3lua] self-tests: <n> passed, <m> failed".
//
// The scripts never touch the game logic: what the user interface does goes to the logic as GameMessages, like a
// player's clicks (R7.5), so replays and CRCs do not depend on Lua.
// ---------------------------------------------------------------------------

#pragma once

#include "Common/AsciiString.h"

#include <vector>

struct lua_State;
struct lua_Debug;

//-------------------------------------------------------------------------------------------------
class RA3Lua
{
public:
	RA3Lua();
	~RA3Lua();

	/// a new state with the sandboxed libraries; FALSE if Lua could not make one
	Bool open();
	/// closes the state (the scripts run, and the files loaded, are forgotten)
	void close();
	Bool isOpen() const { return m_state != nullptr; }
	lua_State *state() const { return m_state; }

	/// runs Data\Lua\<name>.lua ("ui/hud"); remembered for reload(); FALSE (and the error logged) if it failed
	Bool runScript(const char *name);
	/// runs a chunk of Lua text; chunkName names it in messages ("=console")
	Bool runString(const char *source, const char *chunkName);
	/// calls the global function `name` with no arguments; FALSE (logged) if there is none or it failed
	Bool callGlobal(const char *name);
	/// calls what is on the stack (a function, then nargs arguments) with the limits and the error log; on success
	/// nresults results are left on the stack, on failure nothing
	Bool protectedCall(Int nargs, Int nresults);

	/// closes, opens, and runs again the scripts run with runScript; FALSE if one of them failed
	Bool reload();
	/// reload() if a file loaded since the last open changed; TRUE if it reloaded
	Bool checkForChanges();

	Int errorCount() const { return m_errors; }
	const AsciiString &lastError() const { return m_lastError; }	///< the first line of the last error
	Int reloadCount() const { return m_reloads; }

	Int64 instructionLimit() const { return m_instructionLimit; }
	void setInstructionLimit(Int64 instructions) { m_instructionLimit = instructions; }
	size_t memoryLimit() const { return m_memoryLimit; }
	void setMemoryLimit(size_t bytes) { m_memoryLimit = bytes; }
	size_t memoryUsed() const { return m_memoryUsed; }

	/// what binds itself to the state (GameClient/RA3UI.h) is called each time the state is opened (open, reload)
	typedef void (*OpenHook)(RA3Lua &lua, void *context);
	void setOpenHook(OpenHook hook, void *context) { m_openHook = hook; m_openContext = context; }

	/// -ra3luatest: runs the scripts' self-tests and the runtime's checks; returns the failures. Each test script
	/// has the interface's module (GameClient/RA3UI.h) with a player of its own.
	static Int runSelfTests();

private:
	struct LoadedFile
	{
		AsciiString path;	///< Data\Lua\...
		Int64 time;			///< its time when it was loaded
	};

	/// loads Data\Lua\<name>.lua (name: parts joined by '/') as a function on the stack, or an error message
	Bool loadScript(const AsciiString &name);
	void logError(const char *message);

	static void *allocate(void *ud, void *ptr, size_t oldSize, size_t newSize);
	static void countHook(lua_State *L, lua_Debug *ar);
	static RA3Lua *of(lua_State *L);
	static int luaOpen(lua_State *L);
	static int luaRequire(lua_State *L);
	static int luaPrint(lua_State *L);
	static int luaLoad(lua_State *L);
	static int luaTraceback(lua_State *L);

	lua_State *m_state;
	std::vector<AsciiString> m_scripts;		///< run with runScript (reload runs them again)
	std::vector<LoadedFile> m_files;		///< every file loaded since open (checkForChanges)
	Int m_errors;
	Int m_reloads;
	AsciiString m_lastError;
	Int64 m_instructionLimit;
	Int64 m_instructionsLeft;				///< in the current outermost call
	Int m_callDepth;
	size_t m_memoryLimit;
	size_t m_memoryUsed;
	Bool m_quiet;							///< errors are counted, not logged (the self-tests' expected ones)
	OpenHook m_openHook;
	void *m_openContext;
};
