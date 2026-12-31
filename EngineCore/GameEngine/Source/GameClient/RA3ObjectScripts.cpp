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

// RA3ObjectScripts.cpp -- CustomSageEngine (Red Alert 3, R10.10): the game's own object scripts. See RA3ObjectScripts.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "GameClient/RA3ObjectScripts.h"

#include "Common/GlobalData.h"
#include "Common/Player.h"
#include "Common/RA3Player.h"
#include "Common/SageAssetManager.h"
#include "Common/SageGame.h"
#include "Common/SageTokenized.h"
#include "Common/ThingTemplate.h"
#include "GameClient/Drawable.h"
#include "GameClient/RA3Lua.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/RA3ToggleAbilityUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3UpgradeTemplate.h"

#include "lua.h"
#include "lauxlib.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace
{
/// an event list: its events' functions (its own and those it inherits)
typedef std::map<std::string, std::string> Handlers;

struct Scripts
{
	bool loaded = false;
	bool usable = false;
	RA3Lua lua;
	std::map<std::string, Handlers> lists;                   ///< by name, inheritance resolved
	std::map<const ThingTemplate *, const Handlers *> things; ///< each object's (nullptr: none)
	std::set<const ThingTemplate *> withModule;              ///< those that have the module, whatever list it names
	std::set<std::string> logged;                            ///< the functions that do nothing, logged once
};

Scripts &scripts()
{
	static Scripts s;
	return s;
}

bool logCalls()
{
	static const bool log = getenv("CSE_RA3_SCRIPTS") && getenv("CSE_RA3_SCRIPTS")[0] == '1';
	return log;
}

bool readGameFile(const char *path, std::string &out)
{
	std::vector<uint8_t> file;
	if (!TheSageAssetManager || !TheSageAssetManager->files().read(path, file) || file.empty())
		return false;
	if (Sage::isRefPack(file.data(), file.size()))
	{
		std::vector<uint8_t> plain;
		std::string error;
		if (!Sage::refPackDecompress(file.data(), file.size(), plain, error))
			return false;
		file.swap(plain);
	}
	size_t from = file.size() >= 3 && file[0] == 0xEF && file[1] == 0xBB && file[2] == 0xBF ? 3 : 0;
	out.assign(reinterpret_cast<const char *>(file.data()) + from, file.size() - from);
	return true;
}

/// the value of attribute `name` in an element's text (<EventHandler EventName="OnCreated" ...>), "" when absent
std::string attribute(const std::string &element, const char *name)
{
	const std::string key = std::string(name) + "=\"";
	size_t at = 0;
	while ((at = element.find(key, at)) != std::string::npos)
	{
		// (a whole name: not the end of another one)
		if (at == 0 || element[at - 1] == ' ' || element[at - 1] == '\t' || element[at - 1] == '\n' || element[at - 1] == '\r')
		{
			const size_t from = at + key.size();
			const size_t to = element.find('"', from);
			return to == std::string::npos ? std::string() : element.substr(from, to - from);
		}
		at += key.size();
	}
	return std::string();
}

/// scriptevents.xml: the event lists, each with the list it inherits from and its handlers
void readEventLists(std::string xml, Scripts &s)
{
	// the comments out
	for (size_t at = xml.find("<!--"); at != std::string::npos; at = xml.find("<!--", at))
	{
		const size_t end = xml.find("-->", at);
		xml.erase(at, end == std::string::npos ? std::string::npos : end + 3 - at);
	}
	struct List
	{
		std::string inherit;
		Handlers own;
	};
	std::map<std::string, List> lists;
	std::string current;
	size_t at = 0;
	while ((at = xml.find('<', at)) != std::string::npos)
	{
		const size_t end = xml.find('>', at);
		if (end == std::string::npos)
			break;
		const std::string element = xml.substr(at, end + 1 - at);
		at = end + 1;
		if (element.compare(0, 10, "<EventList") == 0 && (element[10] == ' ' || element[10] == '\t' || element[10] == '\r' || element[10] == '\n'))
		{
			current = attribute(element, "Name");
			lists[current].inherit = attribute(element, "Inherit");
		}
		else if (element.compare(0, 12, "</EventList>") == 0)
			current.clear();
		else if (element.compare(0, 13, "<EventHandler") == 0 && !current.empty())
		{
			const std::string event = attribute(element, "EventName"), function = attribute(element, "ScriptFunctionName");
			if (!event.empty() && !function.empty())
				lists[current].own[event] = function;
		}
	}
	// inheritance: what the list inherits, then its own (a list naming one that is not there inherits nothing)
	for (const auto &kv : lists)
	{
		Handlers all;
		std::vector<const List *> chain;
		std::set<std::string> seen;
		for (std::string name = kv.first; !name.empty() && seen.insert(name).second;)
		{
			auto it = lists.find(name);
			if (it == lists.end())
				break;
			chain.push_back(&it->second);
			name = it->second.inherit;
		}
		for (auto c = chain.rbegin(); c != chain.rend(); ++c)
			for (const auto &h : (*c)->own)
				all[h.first] = h.second;
		s.lists[kv.first] = all;
	}
}

Object *objectOf(lua_State *L, int index)
{
	if (!TheGameLogic || !lua_isinteger(L, index))
		return nullptr;
	return TheGameLogic->findObjectByID((ObjectID)lua_tointeger(L, index));
}

/// ObjectHideSubObjectPermanently(self, name, hide)
int luaHide(lua_State *L)
{
	Object *obj = objectOf(L, 1);
	const char *name = lua_tostring(L, 2);
	const bool hide = lua_toboolean(L, 3) != 0;
	if (obj && name && obj->getDrawable())
	{
		obj->getDrawable()->showSubObject(AsciiString(name), hide ? FALSE : TRUE);
		if (logCalls())
			fprintf(stderr, "[ra3script]   %s %s\n", hide ? "hide" : "show", name);
	}
	return 0;
}

/// ObjectHasUpgrade(self, name): 1 when it (or its player) has it, else 0
int luaHasUpgrade(lua_State *L)
{
	const Object *obj = objectOf(L, 1);
	const char *name = lua_tostring(L, 2);
	int has = 0;
	if (obj && name && TheRA3UpgradeCenter)
	{
		const RA3UpgradeTemplate *u = TheRA3UpgradeCenter->findUpgrade(name);
		if (u)
			has = RA3ObjectExtension::hasUpgrade(obj, u) || (obj->getControllingPlayer() && RA3Player::of(obj->getControllingPlayer())->hasRA3UpgradeComplete(u)) ? 1 : 0;
	}
	lua_pushinteger(L, has);
	return 1;
}

/// ObjectDescription(self): its name and ID
int luaDescription(lua_State *L)
{
	const Object *obj = objectOf(L, 1);
	char text[256] = "(no object)";
	if (obj)
		snprintf(text, sizeof(text), "%s %u", obj->getTemplate()->getName().str(), (unsigned)obj->getID());
	lua_pushstring(L, text);
	return 1;
}

/// ObjectTestCanSufferFear(self): no (the fear events are not done)
int luaFalse(lua_State *L)
{
	lua_pushboolean(L, 0);
	return 1;
}

/// the functions that would change the game: nothing (logged once each)
int luaNotDone(lua_State *L)
{
	const char *name = lua_tostring(L, lua_upvalueindex(1));
	if (name && scripts().logged.insert(name).second)
		fprintf(stderr, "[ra3script] %s: not done (it would change the game; the scripts only draw)\n", name);
	return 0;
}

void bind(RA3Lua &lua)
{
	lua_State *L = lua.state();
	lua_register(L, "ObjectHideSubObjectPermanently", luaHide);
	lua_register(L, "ObjectHasUpgrade", luaHasUpgrade);
	lua_register(L, "ObjectDescription", luaDescription);
	lua_register(L, "ObjectTestCanSufferFear", luaFalse);
	static const char *const NOT_DONE[] = {
		"ObjectGrantUpgrade", "ObjectRemoveUpgrade", "ObjectSetObjectStatus", "ObjectBroadcastEventToEnemies",
		"ObjectBroadcastEventToAllies", "ObjectForbidPlayerCommands", "ObjectDoSpecialPower", "ObjectEnterAlertState",
		"ObjectEnterUncontrollableCowerState", "ObjectEnterRunAwayPanicState", "ObjectEnterCowerState", "ExecuteAction"};
	for (const char *name : NOT_DONE)
	{
		lua_pushstring(L, name);
		lua_pushcclosure(L, luaNotDone, 1);
		lua_setglobal(L, name);
	}
}

Scripts &load()
{
	Scripts &s = scripts();
	if (s.loaded)
		return s;
	s.loaded = true;
	std::string events, source;
	if (!readGameFile("data\\scripts\\scriptevents.xml", events) || !readGameFile("data\\scripts\\scripts.lua", source))
	{
		fprintf(stderr, "[ra3script] the game has no data\\scripts\\scriptevents.xml and scripts.lua: no object scripts\n");
		return s;
	}
	readEventLists(events, s);
	if (!s.lua.open())
		return s;
	bind(s.lua);
	if (!s.lua.runString(source.c_str(), "@data/scripts/scripts.lua"))
	{
		fprintf(stderr, "[ra3script] scripts.lua did not run: no object scripts\n");
		s.lua.close();
		return s;
	}
	s.usable = true;
	fprintf(stderr, "[ra3script] %u event lists, scripts.lua %u bytes\n", (unsigned)s.lists.size(), (unsigned)source.size());
	return s;
}

/// the object's event list (its GameObject's LUAEventList module), nullptr when none
const Handlers *ownHandlersOf(Scripts &s, const Object *obj)
{
	const ThingTemplate *t = obj->getTemplate();
	auto it = s.things.find(t);
	if (it != s.things.end())
		return it->second;
	const Handlers *h = nullptr;
	SageAssetManager *mgr = SageAssetManager::forEngineName(t->getName().str());
	Sage::ScopedGame sg(mgr ? mgr->game() : Sage::currentGame());
	const Sage::Asset *go = mgr
		? mgr->find("GameObject", Sage::dataObjectName(t->getName().str()).c_str()) : nullptr;
	if (go)
		for (const Sage::TokenObject &b : Sage::TokenObject::root(*go).list("Behaviors"))
			if (b.isType("LUAEventListBehavior"))
			{
				s.withModule.insert(t);
				auto list = s.lists.find(b.getString("EventListName"));
				if (list != s.lists.end() && !list->second.empty())
					h = &list->second;
				break;
			}
	s.things[t] = h;
	return h;
}

/// the list it was given since, else its own
const Handlers *handlersOf(Scripts &s, const Object *obj)
{
	const Handlers *own = ownHandlersOf(s, obj);
	const std::map<ObjectID, AsciiString> &given = RA3ObjectScripts::givenLists();
	const auto other = given.find(obj->getID());
	if (other == given.end() || s.withModule.count(obj->getTemplate()) == 0)
		return own;
	const auto list = s.lists.find(other->second.str());
	return list != s.lists.end() ? &list->second : nullptr;
}

/// calls the object's function for the event, if it has one: f(self[, data])
void dispatch(Object *obj, const char *event, const char *data)
{
	if (!obj || !TheGlobalData || !TheGlobalData->m_ra3Only || !obj->getDrawable())
		return;
	Scripts &s = load();
	if (!s.usable)
		return;
	const Handlers *h = handlersOf(s, obj);
	if (!h)
		return;
	auto it = h->find(event);
	if (it == h->end())
		return;
	lua_State *L = s.lua.state();
	lua_getglobal(L, it->second.c_str());
	if (lua_type(L, -1) != LUA_TFUNCTION)
	{
		lua_pop(L, 1);
		return;
	}
	if (logCalls())
		fprintf(stderr, "[ra3script] %s %u: %s -> %s(%s)\n", obj->getTemplate()->getName().str(), (unsigned)obj->getID(), event,
		        it->second.c_str(), data ? data : "");
	lua_pushinteger(L, (lua_Integer)obj->getID());
	int args = 1;
	if (data)
	{
		lua_pushstring(L, data);
		++args;
	}
	s.lua.protectedCall(args, 0);
}
/// CustomSageEngine (rules 4, E153 12-05, package 9B Lua: LUA-1) the same with two strings: f(self, a, b)
void dispatch2(Object *obj, const char *event, const char *a, const char *b)
{
	if (!obj || !TheGlobalData || !TheGlobalData->m_ra3Only || !obj->getDrawable())
		return;
	Scripts &s = load();
	if (!s.usable)
		return;
	const Handlers *h = handlersOf(s, obj);
	if (!h)
		return;
	auto it = h->find(event);
	if (it == h->end())
		return;
	lua_State *L = s.lua.state();
	lua_getglobal(L, it->second.c_str());
	if (lua_type(L, -1) != LUA_TFUNCTION)
	{
		lua_pop(L, 1);
		return;
	}
	if (logCalls())
		fprintf(stderr, "[ra3script] %s %u: %s -> %s(%s, %s)\n", obj->getTemplate()->getName().str(), (unsigned)obj->getID(), event,
				it->second.c_str(), a ? a : "", b ? b : "");
	lua_pushinteger(L, (lua_Integer)obj->getID());
	lua_pushstring(L, a ? a : "");
	lua_pushstring(L, b ? b : "");
	s.lua.protectedCall(3, 0);
}
} // namespace

//-------------------------------------------------------------------------------------------------
std::map<ObjectID, AsciiString> &RA3ObjectScripts::givenLists()
{
	static std::map<ObjectID, AsciiString> s_given;
	return s_given;
}

//-------------------------------------------------------------------------------------------------
void RA3ObjectScripts::created(Object *obj)
{
	dispatch(obj, "OnCreated", nullptr);
	std::vector<AsciiString> states;
	RA3ToggleAbilityUpdate::luaEventsOf(obj, states);
	for (const AsciiString &data : states)
		dispatch(obj, "OnGenericEvent", data.str());
}

//-------------------------------------------------------------------------------------------------
void RA3ObjectScripts::genericEvent(Object *obj, const AsciiString &data)
{
	if (data.isNotEmpty())
		dispatch(obj, "OnGenericEvent", data.str());
}

//-------------------------------------------------------------------------------------------------
void RA3ObjectScripts::powerChanged(Object *obj, Bool powered)
{
	dispatch(obj, powered ? "OnPowerRestore" : "OnPowerOutage", nullptr);
}

//-------------------------------------------------------------------------------------------------
void RA3ObjectScripts::clipEvent(Object *obj, Bool full)
{
	dispatch(obj, full ? "OnClipFull" : "OnClipEmpty", nullptr);
}

//-------------------------------------------------------------------------------------------------
void RA3ObjectScripts::genericEvent2(Object *obj, const char *eventType, const char *data)
{
	dispatch2(obj, "OnGenericEvent", eventType, data);
}
