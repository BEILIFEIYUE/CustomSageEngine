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

// RA3DrawScripts.cpp -- OpenCNC (Red Alert 3, 2026-10-29): the Lua of the draw modules' animation states. See
// RA3DrawScripts.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "GameClient/RA3DrawScripts.h"

#include "GameClient/RA3Lua.h"

#include "lua.h"
#include "lauxlib.h"

#include <cstdio>
#include <cstdlib>
#include <map>
#include <set>

namespace
{
struct State
{
	bool tried = false;
	RA3Lua lua;
	std::map<std::string, int> ids;          ///< by text
	std::vector<int> refs;                    ///< id - 1 -> the compiled function (the registry's reference)
	std::set<std::string> failed;             ///< (each logged once)
	RA3DrawScripts::Result *current = nullptr;
	std::string prev;
};

State &state()
{
	static State s;
	return s;
}

const char *argName(lua_State *L)
{
	const char *name = lua_tostring(L, 1);
	return name ? name : "";
}

int subObject(lua_State *L, bool show, bool permanent)
{
	State &s = state();
	if (s.current)
	{
		RA3DrawScripts::SubObject c;
		c.name = argName(L);
		c.show = show;
		c.permanent = permanent;
		s.current->subObjects.push_back(c);
	}
	return 0;
}

int luaShow(lua_State *L) { return subObject(L, true, false); }
int luaHide(lua_State *L) { return subObject(L, false, false); }
int luaShowPermanently(lua_State *L) { return subObject(L, true, true); }
int luaHidePermanently(lua_State *L) { return subObject(L, false, true); }

int luaPrev(lua_State *L)
{
	lua_pushstring(L, state().prev.c_str());
	return 1;
}

int luaTransition(lua_State *L)
{
	State &s = state();
	if (s.current)
		s.current->transition = argName(L);
	return 0;
}

int luaSound(lua_State *L)
{
	State &s = state();
	if (s.current && *argName(L))
		s.current->sounds.push_back(argName(L));
	return 0;
}

bool open(State &s)
{
	if (s.tried)
		return s.lua.isOpen();
	s.tried = true;
	if (!s.lua.open())
	{
		fprintf(stderr, "[ra3drawscript] no Lua state: the draw modules' scripts do nothing\n");
		return false;
	}
	lua_State *L = s.lua.state();
	lua_register(L, "CurDrawableShowSubObject", luaShow);
	lua_register(L, "CurDrawableHideSubObject", luaHide);
	lua_register(L, "CurDrawableShowSubObjectPermanently", luaShowPermanently);
	lua_register(L, "CurDrawableHideSubObjectPermanently", luaHidePermanently);
	lua_register(L, "CurDrawablePrevAnimationState", luaPrev);
	lua_register(L, "CurDrawableSetTransitionAnimState", luaTransition);
	lua_register(L, "CurDrawablePlaySound", luaSound);
	return true;
}
} // namespace

//-------------------------------------------------------------------------------------------------
bool RA3DrawScripts::logging()
{
	static const bool log = getenv("GGC_RA3_DRAW_SCRIPTS") && getenv("GGC_RA3_DRAW_SCRIPTS")[0] == '1';
	return log;
}

//-------------------------------------------------------------------------------------------------
int RA3DrawScripts::compile(const std::string &source, const std::string &chunkName)
{
	bool blank = true;
	for (char c : source)
		blank = blank && (c == ' ' || c == '\t' || c == '\r' || c == '\n');
	if (blank)
		return 0;
	State &s = state();
	auto it = s.ids.find(source);
	if (it != s.ids.end())
		return it->second;
	int id = 0;
	if (open(s))
	{
		lua_State *L = s.lua.state();
		const std::string name = "=" + chunkName;
		if (luaL_loadbuffer(L, source.data(), source.size(), name.c_str()) == LUA_OK)
		{
			s.refs.push_back(luaL_ref(L, LUA_REGISTRYINDEX));
			id = (int)s.refs.size();
		}
		else
		{
			fprintf(stderr, "[ra3drawscript] %s does not compile: %s\n", chunkName.c_str(), lua_tostring(L, -1));
			lua_pop(L, 1);
		}
	}
	s.ids[source] = id;
	return id;
}

//-------------------------------------------------------------------------------------------------
bool RA3DrawScripts::run(int id, const std::string &prevState, Result &out)
{
	State &s = state();
	if (id <= 0 || id > (int)s.refs.size() || !s.lua.isOpen())
		return false;
	lua_State *L = s.lua.state();
	lua_rawgeti(L, LUA_REGISTRYINDEX, s.refs[id - 1]);
	s.current = &out;
	s.prev = prevState;
	const int errors = s.lua.errorCount();
	const bool ok = s.lua.protectedCall(0, 0) != FALSE;
	s.current = nullptr;
	if (!ok && s.lua.errorCount() > errors && s.failed.insert(s.lua.lastError().str()).second)
		fprintf(stderr, "[ra3drawscript] a script failed (logged once): %s\n", s.lua.lastError().str());
	return ok;
}
