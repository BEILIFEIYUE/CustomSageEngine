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

// RA3Lua.cpp -- OpenCNC (Red Alert 3, R7.1): the Lua runtime of the Red Alert 3 user interface (see RA3Lua.h).

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "GameClient/RA3Lua.h"
#include "GameClient/RA3UI.h"

#include "Common/FileSystem.h"
#include "Common/file.h"

// (the Lua library is built as C++: its headers, not lua.hpp, Dependencies/x64-deps/lua/README.md)
#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"

#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>

namespace
{

const Int64 DEFAULT_INSTRUCTION_LIMIT = 50000000;		// in one call: about a second of Lua
const size_t DEFAULT_MEMORY_LIMIT = 256u * 1024u * 1024u;
const int HOOK_STEP = 10000;							// instructions between the count hook's calls
const char *const LOADED_KEY = "ocn.loaded";			// registry: the modules require loaded
char g_loading;											// (its address) the mark of a module being loaded

void luaLog(const char *fmt, ...)
{
	char buf[4096];
	va_list args;
	va_start(args, fmt);
	vsnprintf(buf, sizeof(buf), fmt, args);
	va_end(args);
	DEBUG_LOG(("[ra3lua] %s", buf));
	fprintf(stderr, "[ra3lua] %s\n", buf);
	fflush(stderr);
}

// A script's name as a path under Data\Lua with '/': parts of letters, digits and '_' joined by sep ('/' for
// runScript, '.' for require). Empty if the name is not one (so nothing outside Data\Lua can be named).
std::string scriptName(const char *name, char sep)
{
	std::string path;
	Bool partEmpty = TRUE;
	for (const char *c = name; *c; ++c)
	{
		if (*c == sep)
		{
			if (partEmpty)
				return std::string();
			path += '/';
			partEmpty = TRUE;
		}
		else if (isalnum((unsigned char)*c) || *c == '_')
		{
			path += *c;
			partEmpty = FALSE;
		}
		else
			return std::string();
	}
	return partEmpty ? std::string() : path;
}

// a global's value as an integer (0 if it is not a number; the self-tests)
lua_Integer globalInteger(RA3Lua &lua, const char *name)
{
	lua_State *L = lua.state();
	if (!L)
		return -1;
	lua_getglobal(L, name);
	const lua_Integer value = lua_tointeger(L, -1);
	lua_pop(L, 1);
	return value;
}

}	// namespace

//-------------------------------------------------------------------------------------------------
RA3Lua::RA3Lua() :
	m_state(nullptr),
	m_errors(0),
	m_reloads(0),
	m_instructionLimit(DEFAULT_INSTRUCTION_LIMIT),
	m_instructionsLeft(0),
	m_callDepth(0),
	m_memoryLimit(DEFAULT_MEMORY_LIMIT),
	m_memoryUsed(0),
	m_quiet(FALSE),
	m_openHook(nullptr),
	m_openContext(nullptr)
{
}

//-------------------------------------------------------------------------------------------------
RA3Lua::~RA3Lua()
{
	close();
}

//-------------------------------------------------------------------------------------------------
RA3Lua *RA3Lua::of(lua_State *L)
{
	void *self = nullptr;
	lua_getallocf(L, &self);
	return static_cast<RA3Lua *>(self);
}

//-------------------------------------------------------------------------------------------------
// Lua's memory, counted against the limit (beyond it an allocation fails: Lua raises "not enough memory")
void *RA3Lua::allocate(void *ud, void *ptr, size_t oldSize, size_t newSize)
{
	RA3Lua *self = static_cast<RA3Lua *>(ud);
	const size_t old = ptr ? oldSize : 0;	// (without a block, oldSize is the kind of object)
	if (newSize == 0)
	{
		free(ptr);
		self->m_memoryUsed -= old;
		return nullptr;
	}
	if (newSize > old && self->m_memoryUsed - old + newSize > self->m_memoryLimit)
		return nullptr;
	void *block = realloc(ptr, newSize);
	if (block)
		self->m_memoryUsed = self->m_memoryUsed - old + newSize;
	return block;
}

//-------------------------------------------------------------------------------------------------
// every HOOK_STEP instructions: stops a call that ran too long
void RA3Lua::countHook(lua_State *L, lua_Debug *)
{
	RA3Lua *self = of(L);
	self->m_instructionsLeft -= HOOK_STEP;
	if (self->m_instructionsLeft < 0)
		luaL_error(L, "the script ran too long (more than %I instructions in one call)", (lua_Integer)self->m_instructionLimit);
}

//-------------------------------------------------------------------------------------------------
// the message handler of the protected calls: the error with a traceback
int RA3Lua::luaTraceback(lua_State *L)
{
	const char *message = lua_tostring(L, 1);
	if (!message)
	{
		if (luaL_callmeta(L, 1, "__tostring") && lua_type(L, -1) == LUA_TSTRING)
			message = lua_tostring(L, -1);
		else
			message = lua_pushfstring(L, "(error object is a %s value)", luaL_typename(L, 1));
	}
	luaL_traceback(L, L, message, 1);
	return 1;
}

//-------------------------------------------------------------------------------------------------
// print(...) and ocn.log(...): the values, as text separated by tabs, to the log
int RA3Lua::luaPrint(lua_State *L)
{
	const int n = lua_gettop(L);
	luaL_Buffer buffer;
	luaL_buffinit(L, &buffer);
	for (int i = 1; i <= n; ++i)
	{
		if (i > 1)
			luaL_addchar(&buffer, '\t');
		luaL_tolstring(L, i, nullptr);
		luaL_addvalue(&buffer);
	}
	luaL_pushresult(&buffer);
	luaLog("%s", lua_tostring(L, -1));
	return 0;
}

//-------------------------------------------------------------------------------------------------
// load(chunk [, chunkname [, mode [, env]]]): Lua's load (the upvalue), with text only (precompiled bytecode is not
// checked by Lua and could break the state)
int RA3Lua::luaLoad(lua_State *L)
{
	const int n = lua_gettop(L);
	lua_pushvalue(L, lua_upvalueindex(1));
	lua_pushvalue(L, 1);
	if (n >= 2)
		lua_pushvalue(L, 2);
	else
		lua_pushnil(L);
	lua_pushliteral(L, "t");
	int args = 3;
	if (n >= 4)		// (an env given as nil is not the same as none)
	{
		lua_pushvalue(L, 4);
		args = 4;
	}
	lua_call(L, args, LUA_MULTRET);
	return lua_gettop(L) - n;
}

//-------------------------------------------------------------------------------------------------
// require(name): runs Data\Lua\<name with '.' as '\'>.lua once and gives what it returned (true if nothing); the
// modules are kept in the registry, not in a package table
int RA3Lua::luaRequire(lua_State *L)
{
	RA3Lua *self = of(L);
	const char *name = luaL_checkstring(L, 1);
	lua_settop(L, 1);
	lua_getfield(L, LUA_REGISTRYINDEX, LOADED_KEY);	// 2: the modules loaded
	lua_getfield(L, 2, name);							// 3
	if (lua_touserdata(L, 3) == &g_loading)
		return luaL_error(L, "require: %s is in a loop (it requires itself)", name);
	if (lua_toboolean(L, 3))
		return 1;
	lua_pop(L, 1);

	const std::string script = scriptName(name, '.');
	if (script.empty())
		return luaL_error(L, "require: bad module name '%s'", name);
	if (!self->loadScript(AsciiString(script.c_str())))
		return lua_error(L);	// (its message is on the stack)

	lua_pushlightuserdata(L, &g_loading);
	lua_setfield(L, 2, name);
	lua_pushvalue(L, 1);
	if (lua_pcall(L, 1, 1, 0) != LUA_OK)
	{
		lua_pushnil(L);
		lua_setfield(L, 2, name);	// (it can be required again, once it is fixed)
		return lua_error(L);
	}
	if (lua_isnil(L, -1))
	{
		lua_pop(L, 1);
		lua_pushboolean(L, 1);
	}
	lua_pushvalue(L, -1);
	lua_setfield(L, 2, name);
	return 1;
}

//-------------------------------------------------------------------------------------------------
// the libraries of a new state, the sandbox (in a protected call: they allocate)
int RA3Lua::luaOpen(lua_State *L)
{
	static const luaL_Reg libraries[] =
	{
		{ LUA_GNAME, luaopen_base },
		{ LUA_COLIBNAME, luaopen_coroutine },
		{ LUA_TABLIBNAME, luaopen_table },
		{ LUA_OSLIBNAME, luaopen_os },
		{ LUA_STRLIBNAME, luaopen_string },
		{ LUA_MATHLIBNAME, luaopen_math },
		{ LUA_UTF8LIBNAME, luaopen_utf8 },
	};
	for (const luaL_Reg &library : libraries)
	{
		luaL_requiref(L, library.name, library.func, 1);
		lua_pop(L, 1);
	}

	// base: no files; load takes text only; print to the log
	lua_pushnil(L);
	lua_setglobal(L, "dofile");
	lua_pushnil(L);
	lua_setglobal(L, "loadfile");
	lua_getglobal(L, "load");
	lua_pushcclosure(L, luaLoad, 1);
	lua_setglobal(L, "load");
	lua_pushcfunction(L, luaPrint);
	lua_setglobal(L, "print");

	// os: the clock and dates only
	static const char *const unsafe[] = { "execute", "exit", "getenv", "remove", "rename", "tmpname", "setlocale" };
	lua_getglobal(L, LUA_OSLIBNAME);
	for (const char *name : unsafe)
	{
		lua_pushnil(L);
		lua_setfield(L, -2, name);
	}
	lua_pop(L, 1);

	// require, from Data\Lua
	lua_newtable(L);
	lua_setfield(L, LUA_REGISTRYINDEX, LOADED_KEY);
	lua_pushcfunction(L, luaRequire);
	lua_setglobal(L, "require");

	// ocn: the engine's functions for the scripts (the user interface's come with R7.4)
	lua_newtable(L);
	lua_pushcfunction(L, luaPrint);
	lua_setfield(L, -2, "log");
	lua_setglobal(L, "ocn");
	return 0;
}

//-------------------------------------------------------------------------------------------------
Bool RA3Lua::open()
{
	close();
	m_memoryUsed = 0;
	lua_State *L = lua_newstate(allocate, this);
	if (!L)
	{
		logError("could not make a Lua state");
		return FALSE;
	}
	m_state = L;
	lua_sethook(L, countHook, LUA_MASKCOUNT, HOOK_STEP);
	lua_pushcfunction(L, luaOpen);
	if (!protectedCall(0, 0))
	{
		close();
		return FALSE;
	}
	if (m_openHook)
		m_openHook(*this, m_openContext);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3Lua::close()
{
	m_instructionsLeft = m_instructionLimit;	// (a __gc metamethod can run while closing)
	if (m_state)
		lua_close(m_state);
	m_state = nullptr;
	m_scripts.clear();
	m_files.clear();
	m_callDepth = 0;
}

//-------------------------------------------------------------------------------------------------
void RA3Lua::logError(const char *message)
{
	++m_errors;
	if (!message)
		message = "(an error without a message)";
	const char *end = strchr(message, '\n');
	const std::string first = end ? std::string(message, end - message) : std::string(message);
	m_lastError = first.c_str();
	if (m_quiet)
		return;
	luaLog("ERROR %s", first.c_str());
	while (end)
	{
		const char *line = end + 1;
		end = strchr(line, '\n');
		const std::string text = end ? std::string(line, end - line) : std::string(line);
		luaLog("  %s", text.c_str());
	}
}

//-------------------------------------------------------------------------------------------------
Bool RA3Lua::protectedCall(Int nargs, Int nresults)
{
	lua_State *L = m_state;
	if (!L)
		return FALSE;
	const int handler = lua_gettop(L) - nargs;	// where the function is: the handler goes below it
	lua_pushcfunction(L, luaTraceback);
	lua_insert(L, handler);
	if (m_callDepth++ == 0)
		m_instructionsLeft = m_instructionLimit;
	const int status = lua_pcall(L, nargs, nresults, handler);
	--m_callDepth;
	lua_remove(L, handler);
	if (status != LUA_OK)
	{
		logError(lua_tostring(L, -1));
		lua_pop(L, 1);
		return FALSE;
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3Lua::loadScript(const AsciiString &name)
{
	lua_State *L = m_state;
	std::string path = std::string("Data\\Lua\\") + name.str() + ".lua";
	for (char &c : path)
		if (c == '/')
			c = '\\';
	const std::string chunk = std::string("@Data/Lua/") + name.str() + ".lua";

	File *file = TheFileSystem ? TheFileSystem->openFile(path.c_str(), File::READ | File::BINARY) : nullptr;
	if (!file)
	{
		lua_pushfstring(L, "no script %s", chunk.c_str() + 1);
		return FALSE;
	}
	const Int size = file->size();
	char *data = file->readEntireAndClose();
	const char *text = data;
	size_t length = size > 0 ? (size_t)size : 0;
	if (length >= 3 && (unsigned char)text[0] == 0xEF && (unsigned char)text[1] == 0xBB && (unsigned char)text[2] == 0xBF)
	{
		text += 3;	// (a UTF-8 byte order mark)
		length -= 3;
	}
	const int status = luaL_loadbufferx(L, text, length, chunk.c_str(), "t");
	delete[] data;

	// its time, for checkForChanges
	FileInfo info;
	const Int64 time = TheFileSystem->getFileInfo(AsciiString(path.c_str()), &info) ? info.timestamp() : 0;
	Bool known = FALSE;
	for (LoadedFile &loaded : m_files)
		if (loaded.path.compareNoCase(path.c_str()) == 0)
		{
			loaded.time = time;
			known = TRUE;
		}
	if (!known)
	{
		LoadedFile loaded;
		loaded.path = path.c_str();
		loaded.time = time;
		m_files.push_back(loaded);
	}
	return status == LUA_OK;
}

//-------------------------------------------------------------------------------------------------
Bool RA3Lua::runScript(const char *name)
{
	if (!m_state)
		return FALSE;
	std::string given = name ? name : "";
	if (given.size() > 4 && given.compare(given.size() - 4, 4, ".lua") == 0)
		given.resize(given.size() - 4);
	const std::string script = scriptName(given.c_str(), '/');
	if (script.empty())
	{
		AsciiString message;
		message.format("bad script name '%s'", name ? name : "");
		logError(message.str());
		return FALSE;
	}
	const AsciiString key(script.c_str());
	Bool known = FALSE;
	for (const AsciiString &s : m_scripts)
		if (s == key)
			known = TRUE;
	if (!known)
		m_scripts.push_back(key);	// (also when it fails: reload tries it again once it is fixed)

	if (!loadScript(key))
	{
		logError(lua_tostring(m_state, -1));
		lua_pop(m_state, 1);
		return FALSE;
	}
	return protectedCall(0, 0);
}

//-------------------------------------------------------------------------------------------------
Bool RA3Lua::runString(const char *source, const char *chunkName)
{
	if (!m_state || !source)
		return FALSE;
	if (luaL_loadbufferx(m_state, source, strlen(source), chunkName ? chunkName : "=string", "t") != LUA_OK)
	{
		logError(lua_tostring(m_state, -1));
		lua_pop(m_state, 1);
		return FALSE;
	}
	return protectedCall(0, 0);
}

//-------------------------------------------------------------------------------------------------
Bool RA3Lua::callGlobal(const char *name)
{
	if (!m_state || !name)
		return FALSE;
	lua_rawgeti(m_state, LUA_REGISTRYINDEX, LUA_RIDX_GLOBALS);
	lua_pushstring(m_state, name);
	lua_rawget(m_state, -2);	// (raw: a metatable on the globals cannot raise an error here)
	lua_remove(m_state, -2);
	if (lua_type(m_state, -1) != LUA_TFUNCTION)
	{
		lua_pop(m_state, 1);
		AsciiString message;
		message.format("no function %s", name);
		logError(message.str());
		return FALSE;
	}
	return protectedCall(0, 0);
}

//-------------------------------------------------------------------------------------------------
Bool RA3Lua::reload()
{
	const std::vector<AsciiString> scripts = m_scripts;
	if (!open())
		return FALSE;
	++m_reloads;
	if (!m_quiet)
		luaLog("reloading %d script(s)", (Int)scripts.size());
	Bool ok = TRUE;
	for (const AsciiString &script : scripts)
		if (!runScript(script.str()))
			ok = FALSE;
	return ok;
}

//-------------------------------------------------------------------------------------------------
Bool RA3Lua::checkForChanges()
{
	if (!m_state || !TheFileSystem)
		return FALSE;
	for (const LoadedFile &file : m_files)
	{
		FileInfo info;
		const Int64 time = TheFileSystem->getFileInfo(file.path, &info) ? info.timestamp() : 0;
		if (time != file.time)
		{
			if (!m_quiet)
				luaLog("%s changed", file.path.str());
			reload();
			return TRUE;
		}
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
Int RA3Lua::runSelfTests()
{
	Int passed = 0;
	Int failed = 0;
	auto check = [&](Bool ok, const char *what)
	{
		if (ok)
			++passed;
		else
		{
			++failed;
			luaLog("FAIL %s", what);
		}
	};

	// the scripts' tests (Data\Lua\tests\*.lua), each in a state of its own
	FilenameList files;
	if (TheFileSystem)
		TheFileSystem->getFileListInDirectory("Data\\Lua\\tests\\", "*.lua", files, FALSE);
	check(!files.empty(), "there are tests in Data\\Lua\\tests");
	for (const AsciiString &file : files)
	{
		std::string base = file.str();
		const size_t slash = base.find_last_of("\\/");
		if (slash != std::string::npos)
			base = base.substr(slash + 1);
		if (base.size() > 4)
			base.resize(base.size() - 4);
		const std::string name = "tests/" + base;

		RA3Lua lua;
		Int filePassed = 0;
		Int fileFailed = 0;
		const Bool opened = lua.open();
		RA3UI ui(lua);	// (the interface's module, with a player of its own)
		if (opened && lua.runScript(name.c_str()))
		{
			lua_State *L = lua.state();
			lua_getglobal(L, "require");
			lua_pushliteral(L, "test");
			if (lua.protectedCall(1, 1) && lua_istable(L, -1))
			{
				lua_getfield(L, -1, "run");
				lua_remove(L, -2);
				if (lua.protectedCall(0, 2))
				{
					filePassed = (Int)lua_tointeger(L, -2);
					fileFailed = (Int)lua_tointeger(L, -1);
					lua_pop(L, 2);
				}
				else
					++fileFailed;
			}
			else
				++fileFailed;
		}
		else
			++fileFailed;
		if (filePassed + fileFailed == 0)
		{
			++fileFailed;
			luaLog("FAIL %s: no test cases", name.c_str());
		}
		luaLog("%s: %d passed, %d failed", name.c_str(), filePassed, fileFailed);
		passed += filePassed;
		failed += fileFailed;
	}

	// the runtime's own checks: errors, names, the limits
	{
		RA3Lua lua;
		lua.m_quiet = TRUE;
		check(lua.open(), "a state opens");
		check(!lua.runScript("tests/fixtures/bad") && lua.lastError().startsWith("Data/Lua/tests/fixtures/bad.lua:3:")
			&& lua.errorCount() == 1, "an error gives the script's file and line");
		check(!lua.runString("x = = 1", "=probe") && lua.lastError().startsWith("probe:1:"),
			"a syntax error gives the chunk's name and line");
		check(!lua.runScript("../secret") && !lua.runScript("tests\\fixtures\\bad") && !lua.runScript("/tests/x")
			&& !lua.runScript("tests//x") && !lua.runScript("C:/x"), "names outside Data\\Lua are refused");
		check(!lua.runScript("tests/fixtures/missing") && lua.lastError().startsWith("no script Data/Lua/tests/fixtures/missing.lua"),
			"a missing script");
		check(!lua.callGlobal("noSuchFunction") && lua.lastError().startsWith("no function noSuchFunction"),
			"calling a missing function");
		check(lua.runString("function bump() bumped = (bumped or 0) + 1 end\nfunction broken() local t = nil return t.x end",
			"=define") && lua.callGlobal("bump") && lua.callGlobal("bump") && globalInteger(lua, "bumped") == 2,
			"calling a function");
		check(!lua.callGlobal("broken") && lua.lastError().startsWith("define:2:"), "an error in a called function");

		lua.setInstructionLimit(1000000);
		check(!lua.runString("while true do end", "=loop") && strstr(lua.lastError().str(), "ran too long") != nullptr,
			"an endless loop is stopped");
		check(lua.runString("after_loop = 1", "=after"), "the state works after a stopped loop");
		lua.setInstructionLimit(DEFAULT_INSTRUCTION_LIMIT);

		lua.setMemoryLimit(lua.memoryUsed() + 4 * 1024 * 1024);
		check(!lua.runString("local t = {} for i = 1, 10000000 do t[i] = i end", "=memory")
			&& strstr(lua.lastError().str(), "not enough memory") != nullptr, "the memory limit");
		lua.runString("collectgarbage()", "=gc");
		check(lua.runString("after_memory = { 1, 2, 3 }", "=after"), "the state works after running out of memory");
		lua.setMemoryLimit(DEFAULT_MEMORY_LIMIT);
	}

	// reload: a new state runs the scripts again; a changed file reloads
	{
		RA3Lua lua;
		lua.m_quiet = TRUE;
		check(lua.open() && lua.runScript("tests/fixtures/probe") && lua.runScript("tests/fixtures/probe.lua"), "a script runs");
		check(globalInteger(lua, "probe_runs") == 2 && globalInteger(lua, "probe_bumps") == 2
			&& globalInteger(lua, "counter_loads") == 1, "a module required twice is loaded once");
		lua.runString("old_state = 1", "=old");
		check(lua.reload() && lua.reloadCount() == 1 && globalInteger(lua, "probe_runs") == 1
			&& globalInteger(lua, "counter_loads") == 1 && globalInteger(lua, "old_state") == 0,
			"reload runs the scripts again, in a new state");
		check(!lua.checkForChanges() && lua.reloadCount() == 1, "no change, no reload");
		if (!lua.m_files.empty())
			lua.m_files.back().time -= 1;	// (as when the file is saved again)
		check(lua.checkForChanges() && lua.reloadCount() == 2 && globalInteger(lua, "probe_runs") == 1,
			"a changed file reloads");
	}

	luaLog("self-tests: %d passed, %d failed", passed, failed);
	return failed;
}
