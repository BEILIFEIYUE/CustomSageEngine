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

// RA3DrawScripts.cpp -- CustomSageEngine (Red Alert 3): the Lua of the draw modules' animation states (0x00582930). See
// RA3DrawScripts.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "GameClient/RA3DrawScripts.h"

#include "Common/KindOf.h"
#include "Common/ModelState.h"
#include "Common/ObjectStatusTypes.h"
#include "Common/RandomValue.h"
#include "Common/ThingTemplate.h"
#include "GameClient/Drawable.h"
#include "GameClient/RA3Lua.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"

#include "lua.h"
#include "lauxlib.h"
#include "GameClient/RA3DrawableExtension.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>

namespace
{
struct ScriptVMState
{
	bool tried = false;
	RA3Lua lua;
	std::map<std::string, int> ids;          ///< by text
	std::vector<int> refs;                    ///< id - 1 -> the compiled function (the registry's reference)
	std::set<std::string> failed;             ///< (each logged once)
	RA3DrawScripts::Result *current = nullptr;
	RA3DrawScripts::Context ctx;
};

ScriptVMState &state()
{
	static ScriptVMState s;
	return s;
}

const char *argName(lua_State *L, int idx = 1)
{
	const char *name = lua_tostring(L, idx);
	return name ? name : "";
}

int luaAlert(lua_State *L)
{
	if (RA3DrawScripts::logging())
		fprintf(stderr, "[ra3drawscript] LUA Alert: %s\n", argName(L));
	return 0;
}

int luaGetFrame(lua_State *L)
{
	const UnsignedInt frame = TheGameLogic ? TheGameLogic->getFrame() : 0u;
	lua_pushnumber(L, (lua_Number)frame);
	return 1;
}

int luaModelCondition(lua_State *L)
{
	const char *name = argName(L);
	const Drawable *d = state().ctx.drawable;
	if (d && name && *name)
	{
		Int bit = !strcmp(name, "STRUCTURE_UNPACKING")
			? (Int)MODELCONDITION_PARTIALLY_CONSTRUCTED
			: ModelConditionFlags::getSingleBitFromName(name);
		if (bit >= 0)
		{
			ModelConditionFlags now = RA3DrawableExtension::getDrawConditions(d);
			if (now.test(MODELCONDITION_ACTIVELY_BEING_CONSTRUCTED) ||
			    now.test(MODELCONDITION_AWAITING_CONSTRUCTION) ||
			    now.test(MODELCONDITION_STRUCTURE_UNPACKING))
				now.set(MODELCONDITION_PARTIALLY_CONSTRUCTED);
			if (now.test(bit))
			{
				lua_pushnumber(L, 1.0);
				return 1;
			}
		}
	}
	lua_pushnil(L);
	return 1;
}

int luaObjectStatus(lua_State *L)
{
	const char *name = argName(L);
	const Object *obj = state().ctx.object;
	if (!obj && state().ctx.drawable)
		obj = state().ctx.drawable->getObject();
	if (obj && name && *name)
	{
		const Int canon = RA3WeaponStatuses::statusIndex(name);
		if (canon >= 0 && RA3WeaponStatuses::isOn(obj, canon))
		{
			lua_pushnumber(L, 1.0);
			return 1;
		}
		const Int bit = ObjectStatusMaskType::getSingleBitFromName(name);
		if (bit >= 0 && obj->testStatus((ObjectStatusTypes)bit))
		{
			lua_pushnumber(L, 1.0);
			return 1;
		}
	}
	lua_pushnil(L);
	return 1;
}

int subObject(lua_State *L, bool show, bool permanent)
{
	ScriptVMState &s = state();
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

int moduleToggle(lua_State *L, bool show)
{
	ScriptVMState &s = state();
	if (s.current)
	{
		RA3DrawScripts::ModuleToggle m;
		m.tag = argName(L);
		m.show = show;
		s.current->modules.push_back(m);
	}
	return 0;
}

int luaHideModule(lua_State *L) { return moduleToggle(L, false); }
int luaShowModule(lua_State *L) { return moduleToggle(L, true); }

int luaPrev(lua_State *L)
{
	lua_pushstring(L, state().ctx.prevState.c_str());
	return 1;
}

int luaPrevAnim(lua_State *L)
{
	if (!state().ctx.prevAnim.empty())
		lua_pushstring(L, state().ctx.prevAnim.c_str());
	else
		lua_pushnil(L);
	return 1;
}

int luaPrevAnimFraction(lua_State *L)
{
	lua_pushnumber(L, (lua_Number)state().ctx.prevAnimFraction);
	return 1;
}

static bool currentTargetPos(const ScriptVMState &s, const Object *&selfOut, const Object *&victimOut, Coord3D &targetOut)
{
	const Object *obj = s.ctx.object;
	if (!obj && s.ctx.drawable)
		obj = s.ctx.drawable->getObject();
	selfOut = obj;
	victimOut = nullptr;
	if (!obj)
		return false;
	const AIUpdateInterface *ai = obj->getAI();
	if (!ai)
		return false;
	if (const Object *v = ai->getCurrentVictim())
	{
		victimOut = v;
		targetOut = *v->getPosition();
		return true;
	}
	if (const Coord3D *p = ai->getCurrentVictimPos())
	{
		targetOut = *p;
		return true;
	}
	return false;
}

int luaTargetDistance(lua_State *L)
{
	const Object *self = nullptr, *victim = nullptr;
	Coord3D tgt;
	if (currentTargetPos(state(), self, victim, tgt))
	{
		const Coord3D *p = self->getPosition();
		const float dx = tgt.x - p->x, dy = tgt.y - p->y, dz = tgt.z - p->z;
		lua_pushnumber(L, (lua_Number)sqrtf(dx * dx + dy * dy + dz * dz));
		return 1;
	}
	lua_pushnil(L);
	return 1;
}

int luaTargetHeight(lua_State *L)
{
	const Object *self = nullptr, *victim = nullptr;
	Coord3D tgt;
	if (currentTargetPos(state(), self, victim, tgt))
	{
		lua_pushnumber(L, (lua_Number)(tgt.z - self->getPosition()->z));
		return 1;
	}
	lua_pushnil(L);
	return 1;
}

int luaTargetBearing(lua_State *L)
{
	const Object *self = nullptr, *victim = nullptr;
	Coord3D tgt;
	if (currentTargetPos(state(), self, victim, tgt))
	{
		const Coord3D *p = self->getPosition();
		float ang = atan2f(tgt.y - p->y, tgt.x - p->x) - self->getOrientation();
		while (ang > 3.14159265f)
			ang -= 6.28318530f;
		while (ang < -3.14159265f)
			ang += 6.28318530f;
		lua_pushnumber(L, (lua_Number)ang);
		return 1;
	}
	lua_pushnil(L);
	return 1;
}

int luaTargetIsKindof(lua_State *L)
{
	const char *kindName = argName(L);
	const Object *self = nullptr, *victim = nullptr;
	Coord3D tgt;
	if (kindName && *kindName && currentTargetPos(state(), self, victim, tgt) && victim)
	{
		const Int bit = KindOfMaskType::getSingleBitFromName(kindName);
		if (bit >= 0 && victim->isKindOf((KindOfType)bit))
		{
			lua_pushnumber(L, 1.0);
			return 1;
		}
	}
	lua_pushnil(L);
	return 1;
}

int luaTransition(lua_State *L)
{
	ScriptVMState &s = state();
	if (s.current)
		s.current->transition = argName(L);
	return 0;
}

int luaAllowToContinue(lua_State *)
{
	ScriptVMState &s = state();
	if (s.current)
		s.current->allowToContinue = true;
	return 0;
}

int luaSound(lua_State *L)
{
	ScriptVMState &s = state();
	if (s.current && *argName(L))
		s.current->sounds.push_back(argName(L));
	return 0;
}

int luaClientRandomReal(lua_State *L)
{
	const Real lo = (Real)lua_tonumber(L, 1);
	const Real hi = (Real)lua_tonumber(L, 2);
	const Real val = (hi >= lo) ? GameClientRandomValueReal(lo, hi) : GameClientRandomValueReal(hi, lo);
	lua_pushnumber(L, (lua_Number)val);
	return 1;
}

bool open(ScriptVMState &s)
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
	lua_register(L, "_ALERT", luaAlert);
	lua_register(L, "GetFrame", luaGetFrame);
	lua_register(L, "CurDrawableModelcondition", luaModelCondition);
	lua_register(L, "CurDrawableObjectStatus", luaObjectStatus);
	lua_register(L, "CurDrawableShowSubObject", luaShow);
	lua_register(L, "CurDrawableHideSubObject", luaHide);
	lua_register(L, "CurDrawableShowSubObjectPermanently", luaShowPermanently);
	lua_register(L, "CurDrawableHideSubObjectPermanently", luaHidePermanently);
	lua_register(L, "CurDrawableHideModule", luaHideModule);
	lua_register(L, "CurDrawableShowModule", luaShowModule);
	lua_register(L, "CurDrawablePrevAnimationState", luaPrev);
	lua_register(L, "CurDrawablePrevAnimation", luaPrevAnim);
	lua_register(L, "CurDrawablePrevAnimFraction", luaPrevAnimFraction);
	lua_register(L, "CurDrawableGetCurrentTargetDistance", luaTargetDistance);
	lua_register(L, "CurDrawableGetCurrentTargetHeight", luaTargetHeight);
	lua_register(L, "CurDrawableGetCurrentTargetBearing", luaTargetBearing);
	lua_register(L, "CurDrawableSetTransitionAnimState", luaTransition);
	lua_register(L, "CurDrawableTransitionAnimState", luaTransition);
	lua_register(L, "CurDrawableAllowToContinue", luaAllowToContinue);
	lua_register(L, "CurDrawablePlaySound", luaSound);
	lua_register(L, "CurDrawableIsCurrentTargetKindof", luaTargetIsKindof);
	lua_register(L, "GetClientRandomNumberReal", luaClientRandomReal);
	return true;
}
} // namespace

//-------------------------------------------------------------------------------------------------
bool RA3DrawScripts::logging()
{
	static const bool log = getenv("CSE_RA3_DRAW_SCRIPTS") && getenv("CSE_RA3_DRAW_SCRIPTS")[0] == '1';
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
	ScriptVMState &s = state();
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
bool RA3DrawScripts::run(int id, const Context &ctx, Result &out)
{
	ScriptVMState &s = state();
	if (id <= 0 || id > (int)s.refs.size() || !s.lua.isOpen())
		return false;
	lua_State *L = s.lua.state();
	lua_rawgeti(L, LUA_REGISTRYINDEX, s.refs[id - 1]);
	s.current = &out;
	s.ctx = ctx;
	const int errors = s.lua.errorCount();
	const bool ok = s.lua.protectedCall(0, 1) != FALSE;
	if (ok)
	{
		if (lua_type(L, -1) == LUA_TSTRING)
		{
			const char *ret = lua_tostring(L, -1);
			if (ret && *ret)
				out.animNickName = ret;
		}
		lua_pop(L, 1);
	}
	s.current = nullptr;
	s.ctx = Context();
	if (!ok && s.lua.errorCount() > errors && s.failed.insert(s.lua.lastError().str()).second)
		fprintf(stderr, "[ra3drawscript] a script failed (logged once): %s\n", s.lua.lastError().str());
	return ok;
}

//-------------------------------------------------------------------------------------------------
bool RA3DrawScripts::run(int id, const std::string &prevState, Result &out)
{
	Context ctx;
	ctx.prevState = prevState;
	return run(id, ctx, out);
}
