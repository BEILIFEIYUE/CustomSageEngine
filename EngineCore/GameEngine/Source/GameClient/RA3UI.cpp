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

// RA3UI.cpp -- CustomSageEngine (Red Alert 3, R7.4): see RA3UI.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "GameClient/RA3InGameUI.h"
#include "GameClient/RA3UI.h"

#include "Common/SageTextCase.h"
#include "Common/AudioEventRTS.h"
#include "Common/FileSystem.h"
#include "Common/GameEngine.h"
#include "Common/GameAudio.h"
#include "Common/GameUtility.h"
#include "Common/GlobalData.h"
#include "Common/MessageStream.h"
#include "Common/RA3Game.h"	// (E263 12-14) noteUiFrame, uiHold
#include "Common/Player.h"
#include "Common/SageAssetManager.h"
#include "Common/SageGame.h"
#include "Common/SageXmlView.h"
#include "GameClient/Display.h"
#include "GameClient/GameText.h"
#include "GameClient/KeyDefs.h"
#include "GameClient/RA3HotKeys.h"
#include "GameClient/RA3Movie.h"
#include "GameClient/RA3Plan.h"
#include "GameClient/LookAtXlat.h"
#include "GameClient/MetaEvent.h"
#include "GameClient/Mouse.h"
#include "GameClient/RA3Apt.h"
#include "GameClient/RA3GameAPI.h"
#include "GameClient/RA3Lua.h"
#include "GameClient/RA3Music.h"
#include "Common/RA3Tutorial.h"
#include "GameLogic/GameLogic.h"	// (E263 12-14)
#include "GameLogic/RA3Pathfinder.h"
#include "Common/LogicSwitch.h"

#include "lua.h"
#include "lauxlib.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

using Sage::Apt::Character;
using Sage::Apt::Matrix;

extern HWND ApplicationHWnd;	///< (R10.1) the game's window (WinMain): apt.win32

namespace
{

const char *const OBJECT_META = "ocn.apt.object";
char k_self;		// (registry keys: their addresses)
char k_proxies;
char k_methods;

const double DEGREES = 180.0 / 3.14159265358979323846;	// in a radian

std::unique_ptr<RA3UI> g_instance;
Bool g_scriptedMouse = FALSE;	///< (R7.6) RA3UI::scriptedMouse
Bool g_mouseOverInterface = FALSE;	///< (2026-10-29) RA3UI::mouseOverInterface
Bool g_worldCaptured = FALSE;	///< RA3UI::worldCaptured

/// (R7.8 (6)) RA3_SNAPSHOTS="<ms>:<name>,...": the window's picture (VK8_DUMP_DIR\<name>.bmp) at those times after the
/// -ra3ui script started (the window tests' screens, at each resolution)
struct Snapshot
{
	UnsignedInt ms;
	std::string name;
};
std::vector<Snapshot> g_snapshots;
size_t g_nextSnapshot = 0;
UnsignedInt g_scriptStart = 0;

void loadSnapshots()
{
	g_snapshots.clear();
	g_nextSnapshot = 0;
	const char *env = getenv("RA3_SNAPSHOTS");
	for (const char *p = env; p && *p;)
	{
		const char *end = strchr(p, ',');
		const std::string one(p, end ? (size_t)(end - p) : strlen(p));
		const size_t colon = one.find(':');
		if (colon != std::string::npos && colon + 1 < one.size())
			g_snapshots.push_back(Snapshot{(UnsignedInt)atoi(one.substr(0, colon).c_str()), one.substr(colon + 1)});
		p = end ? end + 1 : nullptr;
	}
}
/// (R7.6) the last argument of what apt.inject puts on the message stream (the mouse's own have none such)
const Int INJECTED = 0x4f434e43;	// "OCNC"

/// whether a raw mouse message is a script's (apt.inject)
Bool injected(const GameMessage *msg)
{
	const Int n = msg->getArgumentCount();
	return n > 0 && msg->getArgumentDataType(n - 1) == ARGUMENTDATATYPE_INTEGER && msg->getArgument(n - 1)->integer == INJECTED;
}
bool g_tried = false;

void say(const char *fmt, const char *arg)
{
	DEBUG_LOG((fmt, arg));
	fprintf(stderr, "[ra3ui] ");
	fprintf(stderr, fmt, arg);
	fprintf(stderr, "\n");
	fflush(stderr);
}

/// the events' names in Lua
struct EventName
{
	const char *name;
	uint32_t kind;
};
const EventName EVENT_NAMES[] = {
	{"enter", APT_EVENT_ENTER},
	{"leave", APT_EVENT_LEAVE},
	{"press", APT_EVENT_PRESS},
	{"click", APT_EVENT_CLICK},
	{"releaseOutside", APT_EVENT_RELEASE_OUTSIDE},
	{"wheel", APT_EVENT_WHEEL},
	{"frame", APT_EVENT_FRAME},
	{"gone", APT_EVENT_GONE},
	{"rightClick", APT_EVENT_RIGHT_CLICK},
};

const char *eventName(uint32_t kind)
{
	for (const EventName &e : EVENT_NAMES)
		if (e.kind == kind)
			return e.name;
	return "?";
}

uint32_t eventKind(lua_State *L, int idx)
{
	const char *name = luaL_checkstring(L, idx);
	for (const EventName &e : EVENT_NAMES)
		if (strcmp(e.name, name) == 0)
			return e.kind;
	return static_cast<uint32_t>(luaL_error(L, "no interface event \"%s\"", name));
}

RA3AptPlayer &playerOf(lua_State *L)
{
	return RA3UI::of(L)->player();
}

uint32_t idAt(lua_State *L, int idx)
{
	return *static_cast<uint32_t *>(luaL_checkudata(L, idx, OBJECT_META));
}

RA3AptObject *objectAt(lua_State *L, int idx)
{
	const uint32_t id = idAt(L, idx);
	RA3AptObject *o = playerOf(L).object(id);
	if (!o)
		luaL_error(L, "interface object %d is gone", static_cast<int>(id));
	return o;
}

/// the object's userdata (the same one each time, while Lua holds it), nil for none
void pushObject(lua_State *L, const RA3AptObject *o)
{
	if (!o || !o->id)
	{
		lua_pushnil(L);
		return;
	}
	lua_rawgetp(L, LUA_REGISTRYINDEX, &k_proxies);
	if (lua_rawgeti(L, -1, o->id) == LUA_TUSERDATA)
	{
		lua_remove(L, -2);
		return;
	}
	lua_pop(L, 1);
	uint32_t *id = static_cast<uint32_t *>(lua_newuserdatauv(L, sizeof(uint32_t), 0));
	*id = o->id;
	luaL_setmetatable(L, OBJECT_META);
	lua_pushvalue(L, -1);
	lua_rawseti(L, -3, o->id);
	lua_remove(L, -2);
}

const char *kindName(const RA3AptObject &o)
{
	if (o.clip)
		return "movieclip";
	const Character *ch = o.character_();
	switch (ch ? ch->type : Sage::Apt::CHARACTER_EMPTY)
	{
		case Sage::Apt::CHARACTER_SHAPE: return "shape";
		case Sage::Apt::CHARACTER_BUTTON: return "button";
		case Sage::Apt::CHARACTER_EDITTEXT: return "text";
		case Sage::Apt::CHARACTER_IMAGE: return "image";
		case Sage::Apt::CHARACTER_MORPH: return "morph";
		case Sage::Apt::CHARACTER_SPRITE: return "movieclip";
		default: return "other";
	}
}

bool isText(const RA3AptObject &o)
{
	const Character *ch = o.character_();
	return ch && ch->type == Sage::Apt::CHARACTER_EDITTEXT;
}

void pushUtf8(lua_State *L, const UnicodeString &text)
{
	AsciiString a;
	a.translate(text);
	lua_pushstring(L, a.str());
}

/// a string of the game's: "$Key" (the interface's, APT:KEY), "Category:Key"; nil if there is none
void pushGameString(lua_State *L, const char *key)
{
	std::string k(key ? key : "");
	if (!k.empty() && k[0] == '$')
		k = k.substr(1);
	if (k.find(':') == std::string::npos)
		k = "APT:" + k;
	Bool exists = FALSE;
	const UnicodeString text = TheGameText && !k.empty() ? TheGameText->fetch(k.c_str(), &exists) : UnicodeString();
	if (exists)
		pushUtf8(L, text);
	else
		lua_pushnil(L);
}

/// a frame (1, 2, ...) or a label
bool gotoFrameOrLabel(lua_State *L, RA3AptObject &o, int idx, bool play)
{
	if (!o.clip)
		return false;
	if (lua_type(L, idx) == LUA_TNUMBER)
	{
		const lua_Integer f = luaL_checkinteger(L, idx);
		return f >= 1 && o.clip->gotoFrame(static_cast<uint32_t>(f - 1), play);
	}
	return o.clip->gotoLabel(luaL_checkstring(L, idx), play);
}

// --- objects ------------------------------------------------------------------------------------

int objectIndex(lua_State *L)
{
	const uint32_t id = idAt(L, 1);
	const char *key = luaL_checkstring(L, 2);
	lua_rawgetp(L, LUA_REGISTRYINDEX, &k_methods);
	if (lua_getfield(L, -1, key) != LUA_TNIL)
		return 1;
	lua_pop(L, 2);
	RA3AptPlayer &player = playerOf(L);
	RA3AptObject *o = player.object(id);
	if (strcmp(key, "id") == 0)
	{
		lua_pushinteger(L, id);
		return 1;
	}
	if (strcmp(key, "alive") == 0)
	{
		lua_pushboolean(L, o != nullptr);
		return 1;
	}
	if (!o)
		return luaL_error(L, "interface object %d is gone (reading %s)", static_cast<int>(id), key);
	const Matrix &m = o->matrix;
	if (strcmp(key, "name") == 0)
		lua_pushstring(L, o->name.c_str());
	else if (strcmp(key, "kind") == 0)
		lua_pushstring(L, kindName(*o));
	else if (strcmp(key, "depth") == 0)
		lua_pushinteger(L, o->depth);
	else if (strcmp(key, "parent") == 0)
		pushObject(L, o->parent ? player.object(o->parent->owner()) : nullptr);
	else if (strcmp(key, "screen") == 0)
		lua_pushstring(L, player.screenOf(*o).c_str());
	else if (strcmp(key, "x") == 0)
		lua_pushnumber(L, m.tx);
	else if (strcmp(key, "y") == 0)
		lua_pushnumber(L, m.ty);
	else if (strcmp(key, "scaleX") == 0)
		lua_pushnumber(L, sqrt(static_cast<double>(m.m00) * m.m00 + static_cast<double>(m.m01) * m.m01));
	else if (strcmp(key, "scaleY") == 0)
		lua_pushnumber(L, sqrt(static_cast<double>(m.m10) * m.m10 + static_cast<double>(m.m11) * m.m11));
	else if (strcmp(key, "rotation") == 0)
		lua_pushnumber(L, atan2(static_cast<double>(m.m01), static_cast<double>(m.m00)) * DEGREES);
	else if (strcmp(key, "xrotation") == 0)
		lua_pushnumber(L, o->xrotation);
	else if (strcmp(key, "yrotation") == 0)
		lua_pushnumber(L, o->yrotation);
	else if (strcmp(key, "z") == 0)
		lua_pushnumber(L, o->z);
	else if (strcmp(key, "alpha") == 0)
		lua_pushnumber(L, ((o->color >> 24) & 255) / 255.0);
	else if (strcmp(key, "color") == 0)
		lua_pushinteger(L, static_cast<lua_Integer>(o->color & 0x00ffffffu));
	else if (strcmp(key, "rgbColor") == 0)
	{
		if (o->rgbSet)
			lua_pushinteger(L, static_cast<lua_Integer>(o->rgbColor & 0x00ffffffu));
		else
			lua_pushnil(L);
	}
	else if (strcmp(key, "visible") == 0)
		lua_pushboolean(L, o->visible);
	else if (strcmp(key, "enabled") == 0)
		lua_pushboolean(L, o->enabled);
	else if (strcmp(key, "dynamic") == 0)
		lua_pushboolean(L, o->dynamic);
	else if (strcmp(key, "image") == 0)
	{
		if (o->image.empty())
			lua_pushnil(L);
		else
			lua_pushstring(L, o->image.c_str());
	}
	else if (strcmp(key, "surface") == 0)
	{
		if (o->surface.empty())
			lua_pushnil(L);
		else
			lua_pushstring(L, o->surface.c_str());
	}
	else if (strcmp(key, "imageFits") == 0)
		lua_pushboolean(L, o->imageFits);
	else if (strcmp(key, "font") == 0)
	{
		if (o->font.empty())
			lua_pushnil(L);
		else
			lua_pushstring(L, o->font.c_str());
	}
	// CustomSageEngine (E182 12-07, the interface package) an edit text's textHeight: how tall its text came out when last drawn (read only;
	// nil: not drawn yet)
	else if (strcmp(key, "textHeight") == 0)
	{
		if (o->textHeight >= 0)
			lua_pushnumber(L, o->textHeight);
		else
			lua_pushnil(L);
	}
	// CustomSageEngine (E225 12-11, UI-1) an edit text's textWidth: how wide its text came out when last drawn (read only; nil: not drawn
	// yet); hoverDisabled: a script's, the mouse's enter and leave while disabled (RA3AptObject::hoverDisabled)
	else if (strcmp(key, "textWidth") == 0)
	{
		if (o->textWidth >= 0)
			lua_pushnumber(L, o->textWidth);
		else
			lua_pushnil(L);
	}
	else if (strcmp(key, "hoverDisabled") == 0)
		lua_pushboolean(L, o->hoverDisabled);
	// CustomSageEngine (E227 12-11, UI-2) clickDisabled: a script's, the mouse's clicks while disabled (RA3AptObject::clickDisabled); read
	// back false when RA3Apt does not honour it (CSE_RA3_APT_CLICK_DISABLED_OLD=1: hud/commandbar.lua then shows as before)
	else if (strcmp(key, "clickDisabled") == 0)
		lua_pushboolean(L, o->clickDisabled && RA3AptObject::clickDisabledOn());
	else if (strcmp(key, "fontHeight") == 0)
	{
		if (o->fontHeight > 0)
			lua_pushnumber(L, o->fontHeight);
		else
			lua_pushnil(L);
	}
	else if (strcmp(key, "noGutter") == 0)
		lua_pushboolean(L, o->noGutter);
	else if (strcmp(key, "vcenter") == 0)
	{
		if (o->vcenter < 0)
			lua_pushnil(L);
		else
			lua_pushboolean(L, o->vcenter != 0);
	}
	else if (strcmp(key, "textColor") == 0)
	{
		if (o->textColor)
			lua_pushinteger(L, static_cast<lua_Integer>(o->textColor & 0x00ffffffu));
		else
			lua_pushnil(L);
	}
	else if (strcmp(key, "text") == 0)
	{
		if (isText(*o))
			pushUtf8(L, player.text(*o));
		else
			lua_pushnil(L);
	}
	else if (strcmp(key, "frame") == 0)
	{
		if (o->clip)
			lua_pushinteger(L, static_cast<lua_Integer>(o->clip->frame()) + 1);
		else
			lua_pushnil(L);
	}
	else if (strcmp(key, "frames") == 0)
	{
		if (o->clip)
			lua_pushinteger(L, o->clip->frameCount());
		else
			lua_pushnil(L);
	}
	else if (strcmp(key, "label") == 0)
	{
		const std::string label = o->clip ? o->clip->label() : std::string();
		if (label.empty())
			lua_pushnil(L);
		else
			lua_pushstring(L, label.c_str());
	}
	else if (strcmp(key, "playing") == 0)
	{
		if (o->clip)
			lua_pushboolean(L, o->clip->playing());
		else
			lua_pushnil(L);
	}
	else
		lua_pushnil(L);
	return 1;
}

int objectNewIndex(lua_State *L)
{
	RA3AptObject *o = objectAt(L, 1);
	const char *key = luaL_checkstring(L, 2);
	Matrix &m = o->matrix;
	if (strcmp(key, "x") == 0 || strcmp(key, "y") == 0)
	{
		(key[0] == 'x' ? m.tx : m.ty) = static_cast<float>(luaL_checknumber(L, 3));
		o->scripted = true;
	}
	else if (strcmp(key, "scaleX") == 0 || strcmp(key, "scaleY") == 0)
	{
		// (the axis keeps its direction)
		const bool xAxis = key[5] == 'X';
		float &a = xAxis ? m.m00 : m.m10;
		float &b = xAxis ? m.m01 : m.m11;
		const float want = static_cast<float>(luaL_checknumber(L, 3));
		const float now = sqrtf(a * a + b * b);
		if (now > 1e-6f)
		{
			a *= want / now;
			b *= want / now;
		}
		else if (xAxis)
		{
			a = want;
			b = 0;
		}
		else
		{
			a = 0;
			b = want;
		}
		o->scripted = true;
	}
	else if (strcmp(key, "rotation") == 0)
	{
		// both axes turn (clockwise on the screen)
		const double now = atan2(static_cast<double>(m.m01), static_cast<double>(m.m00));
		const double d = luaL_checknumber(L, 3) / DEGREES - now;
		const float c = static_cast<float>(cos(d)), s = static_cast<float>(sin(d));
		const float a = m.m00, b = m.m01, e = m.m10, f = m.m11;
		m.m00 = a * c - b * s;
		m.m01 = a * s + b * c;
		m.m10 = e * c - f * s;
		m.m11 = e * s + f * c;
		o->scripted = true;
	}
	else if (strcmp(key, "xrotation") == 0 || strcmp(key, "yrotation") == 0 || strcmp(key, "z") == 0)
	{
		// (R7.7) placed in 3D: turned about its x or y axis (degrees), away from the view (APT's _xrotation, ...)
		const float v = static_cast<float>(luaL_checknumber(L, 3));
		(key[0] == 'x' ? o->xrotation : key[0] == 'y' ? o->yrotation : o->z) = v;
		o->scripted = true;
	}
	else if (strcmp(key, "alpha") == 0)
	{
		double v = luaL_checknumber(L, 3);
		v = v < 0 ? 0 : (v > 1 ? 1 : v);
		o->color = (o->color & 0x00ffffffu) | (static_cast<uint32_t>(v * 255.0 + 0.5) << 24);
		o->scripted = true;
	}
	else if (strcmp(key, "color") == 0)
	{
		// (R7.6) its colour multiplier, 0xRRGGBB (white: as drawn; Flash's Color.setRGB on a white shape)
		const uint32_t rgb = static_cast<uint32_t>(luaL_checkinteger(L, 3)) & 0x00ffffffu;
		o->color = (o->color & 0xff000000u) | rgb;
		o->scripted = true;
	}
	else if (strcmp(key, "rgbColor") == 0)
	{
		// Flash Color.setRGB(0xRRGGBB): replaces descendant RGB while preserving alpha (nil clears override)
		if (lua_isnoneornil(L, 3))
		{
			o->rgbSet = false;
			o->rgbColor = 0;
		}
		else
		{
			o->rgbSet = true;
			o->rgbColor = static_cast<uint32_t>(luaL_checkinteger(L, 3)) & 0x00ffffffu;
			o->scripted = true;
		}
	}
	else if (strcmp(key, "visible") == 0)
		o->visible = lua_toboolean(L, 3) != 0;
	else if (strcmp(key, "enabled") == 0)
		o->enabled = lua_toboolean(L, 3) != 0;
	else if (strcmp(key, "hoverDisabled") == 0)	// (E225 12-11, UI-1: UI6-16)
		o->hoverDisabled = lua_toboolean(L, 3) != 0;
	else if (strcmp(key, "clickDisabled") == 0)	// (E227 12-11, UI-2)
		o->clickDisabled = lua_toboolean(L, 3) != 0;
	else if (strcmp(key, "name") == 0)
		o->name = luaL_checkstring(L, 3);
	else if (strcmp(key, "image") == 0)
		o->image = lua_isnoneornil(L, 3) ? std::string() : std::string(luaL_checkstring(L, 3));
	else if (strcmp(key, "surface") == 0)
		o->surface = lua_isnoneornil(L, 3) ? std::string() : std::string(luaL_checkstring(L, 3));
	else if (strcmp(key, "imageFits") == 0)
		o->imageFits = lua_toboolean(L, 3) != 0;
	else if (strcmp(key, "font") == 0)
		o->font = lua_isnoneornil(L, 3) ? std::string() : std::string(luaL_checkstring(L, 3));
	else if (strcmp(key, "fontHeight") == 0)
		o->fontHeight = lua_isnoneornil(L, 3) ? 0.0f : static_cast<float>(luaL_checknumber(L, 3));
	else if (strcmp(key, "noGutter") == 0)
		o->noGutter = lua_toboolean(L, 3) != 0;
	else if (strcmp(key, "vcenter") == 0)
		o->vcenter = lua_isnoneornil(L, 3) ? -1 : (lua_toboolean(L, 3) != 0 ? 1 : 0);
	else if (strcmp(key, "textColor") == 0)
		o->textColor = lua_isnoneornil(L, 3) ? 0u : (0xff000000u | (static_cast<uint32_t>(luaL_checkinteger(L, 3)) & 0x00ffffffu));
	else if (strcmp(key, "text") == 0)
	{
		if (!isText(*o))
			return luaL_error(L, "%s is not a text field", o->name.c_str());
		// (R7.7) "&Outline" (8-neighbor outline) or "&DropShadow" (1px drop shadow) at its end, as the interface's own texts
		std::string t = luaL_checkstring(L, 3);
		o->textOutlined = false;
		o->textStyle = 0;
		if (t.size() >= 8 && _stricmp(t.c_str() + t.size() - 8, "&Outline") == 0)
		{
			t.resize(t.size() - 8);
			o->textOutlined = true;
			o->textStyle = 1;
		}
		else if (t.size() >= 11 && _stricmp(t.c_str() + t.size() - 11, "&DropShadow") == 0)
		{
			t.resize(t.size() - 11);
			o->textOutlined = true;
			o->textStyle = 2;
		}
		o->text.translate(AsciiString(t.c_str()));
		o->textSet = true;
	}
	else
		return luaL_error(L, "an interface object's %s cannot be set", key);
	return 0;
}

int objectEq(lua_State *L)
{
	lua_pushboolean(L, idAt(L, 1) == idAt(L, 2));
	return 1;
}

int objectToString(lua_State *L)
{
	const uint32_t id = idAt(L, 1);
	const RA3AptObject *o = playerOf(L).object(id);
	if (o)
		lua_pushfstring(L, "apt %s %d \"%s\"", kindName(*o), static_cast<int>(id), o->name.c_str());
	else
		lua_pushfstring(L, "apt object %d (gone)", static_cast<int>(id));
	return 1;
}

int mChild(lua_State *L)
{
	RA3AptObject *o = objectAt(L, 1);
	const char *name = luaL_checkstring(L, 2);
	pushObject(L, o->clip ? o->clip->find(name) : nullptr);
	return 1;
}

int mFind(lua_State *L)
{
	RA3AptObject *o = objectAt(L, 1);
	const std::string path = luaL_checkstring(L, 2);
	for (size_t s = 0; o && s <= path.size();)
	{
		size_t e = path.find('.', s);
		if (e == std::string::npos)
			e = path.size();
		const std::string part = path.substr(s, e - s);
		s = e + 1;
		if (part.empty())
			continue;
		o = o->clip ? o->clip->find(part.c_str()) : nullptr;
	}
	pushObject(L, o);
	return 1;
}

int mChildren(lua_State *L)
{
	RA3AptObject *o = objectAt(L, 1);
	lua_newtable(L);
	if (!o->clip)
		return 1;
	lua_Integer n = 0;
	for (const auto &kv : o->clip->objects())
	{
		pushObject(L, &kv.second);
		lua_rawseti(L, -2, ++n);
	}
	return 1;
}

int mGotoAndStop(lua_State *L)
{
	lua_pushboolean(L, gotoFrameOrLabel(L, *objectAt(L, 1), 2, false));
	return 1;
}

int mGotoAndPlay(lua_State *L)
{
	lua_pushboolean(L, gotoFrameOrLabel(L, *objectAt(L, 1), 2, true));
	return 1;
}

int mPlay(lua_State *L)
{
	RA3AptObject *o = objectAt(L, 1);
	if (o->clip)
		o->clip->play();
	return 0;
}

int mStop(lua_State *L)
{
	RA3AptObject *o = objectAt(L, 1);
	if (o->clip)
		o->clip->stop();
	return 0;
}

int mAttach(lua_State *L)
{
	RA3AptObject *o = objectAt(L, 1);
	const char *exported = luaL_checkstring(L, 2);
	const char *name = luaL_optstring(L, 3, "");
	const lua_Integer depth = luaL_optinteger(L, 4, -1);
	std::string error;
	RA3AptObject *made = playerOf(L).attach(*o, exported, name, static_cast<int32_t>(depth), error);
	if (!made)
	{
		lua_pushnil(L);
		lua_pushstring(L, error.c_str());
		return 2;
	}
	pushObject(L, made);
	return 1;
}

int mDuplicate(lua_State *L)
{
	// (R7.7) obj:duplicate(name [, depth]): a copy of it on the same display list (Flash's duplicateMovieClip)
	RA3AptObject *o = objectAt(L, 1);
	const char *name = luaL_optstring(L, 2, "");
	const lua_Integer depth = luaL_optinteger(L, 3, -1);
	std::string error;
	RA3AptObject *made = playerOf(L).duplicate(*o, name, static_cast<int32_t>(depth), error);
	if (!made)
	{
		lua_pushnil(L);
		lua_pushstring(L, error.c_str());
		return 2;
	}
	pushObject(L, made);
	return 1;
}

int mDrawLine(lua_State *L)
{
	// (R7.7) obj:drawLine({ x, y, x, y, ... }, color [, width]): a line through the points (its own coordinates) drawn
	// over it; color 0xRRGGBB (or 0xAARRGGBB with an alpha), width in its units (1)
	RA3AptObject *o = objectAt(L, 1);
	luaL_checktype(L, 2, LUA_TTABLE);
	const uint32_t c = static_cast<uint32_t>(luaL_checkinteger(L, 3));
	RA3AptObject::Line line;
	line.color = c > 0x00ffffffu ? c : (0xff000000u | c);
	line.width = static_cast<float>(luaL_optnumber(L, 4, 1));
	const lua_Integer n = static_cast<lua_Integer>(lua_rawlen(L, 2));
	for (lua_Integer k = 1; k + 1 <= n; k += 2)
	{
		lua_rawgeti(L, 2, k);
		lua_rawgeti(L, 2, k + 1);
		line.points.push_back(static_cast<float>(luaL_checknumber(L, -2)));
		line.points.push_back(static_cast<float>(luaL_checknumber(L, -1)));
		lua_pop(L, 2);
	}
	const bool drawn = line.points.size() >= 4;
	if (drawn)
		o->lines.push_back(std::move(line));
	lua_pushboolean(L, drawn);
	return 1;
}

int mClearLines(lua_State *L)
{
	objectAt(L, 1)->lines.clear();
	return 0;
}

int mDrawImage(lua_State *L)
{
	// obj:drawImage(name, x, y [, scale [, color]]): draws PackedTextureImage / OnDemandTextureImage centered at (x, y)
	RA3AptObject *o = objectAt(L, 1);
	const char *name = luaL_checkstring(L, 2);
	RA3AptObject::Picture pic;
	pic.image = name ? name : "";
	pic.x = static_cast<float>(luaL_checknumber(L, 3));
	pic.y = static_cast<float>(luaL_checknumber(L, 4));
	pic.scale = static_cast<float>(luaL_optnumber(L, 5, 1.0));
	if (!lua_isnoneornil(L, 6))
	{
		const uint32_t c = static_cast<uint32_t>(luaL_checkinteger(L, 6));
		pic.color = c > 0x00ffffffu ? c : (0xff000000u | c);
	}
	const bool valid = !pic.image.empty() && pic.scale > 0.0f && playerOf(L).hasGameImage(pic.image);
	if (!pic.image.empty() && pic.scale > 0.0f)
		o->pictures.push_back(std::move(pic));
	lua_pushboolean(L, valid);
	return 1;
}

int mClearImages(lua_State *L)
{
	objectAt(L, 1)->pictures.clear();
	return 0;
}

int mLoadMovie(lua_State *L)
{
	RA3AptObject *o = objectAt(L, 1);
	std::string error;
	if (!playerOf(L).loadMovie(*o, luaL_checkstring(L, 2), error))
	{
		lua_pushnil(L);
		lua_pushstring(L, error.c_str());
		return 2;
	}
	lua_pushvalue(L, 1);
	return 1;
}

int mRemove(lua_State *L)
{
	lua_pushboolean(L, playerOf(L).remove(*objectAt(L, 1)));
	return 1;
}

int mHitTest(lua_State *L)
{
	RA3AptObject *o = objectAt(L, 1);
	const float x = static_cast<float>(luaL_checknumber(L, 2));
	const float y = static_cast<float>(luaL_checknumber(L, 3));
	lua_pushboolean(L, playerOf(L).hitTest(*o, x, y));
	return 1;
}

int mBounds(lua_State *L)
{
	RA3AptObject *o = objectAt(L, 1);
	float x0, y0, x1, y1;
	if (!playerOf(L).bounds(*o, x0, y0, x1, y1))
	{
		lua_pushnil(L);
		return 1;
	}
	lua_pushnumber(L, x0);
	lua_pushnumber(L, y0);
	lua_pushnumber(L, x1);
	lua_pushnumber(L, y1);
	return 4;
}

int mLocalBounds(lua_State *L)
{
	RA3AptObject *o = objectAt(L, 1);
	float x0, y0, x1, y1;
	if (!playerOf(L).localBounds(*o, x0, y0, x1, y1, lua_toboolean(L, 2) != 0))
	{
		lua_pushnil(L);
		return 1;
	}
	lua_pushnumber(L, x0);
	lua_pushnumber(L, y0);
	lua_pushnumber(L, x1);
	lua_pushnumber(L, y1);
	return 4;
}

int mParams(lua_State *L)
{
	// (R7.7) its placement's construct event's parameters: { name = value (a string) }
	RA3AptObject *o = objectAt(L, 1);
	lua_newtable(L);
	if (o->params)
		for (const auto &kv : *o->params)
		{
			lua_pushstring(L, kv.second.c_str());
			lua_setfield(L, -2, kv.first.c_str());
		}
	return 1;
}

int mListen(lua_State *L)
{
	RA3AptObject *o = objectAt(L, 1);
	const uint32_t kind = eventKind(L, 2);
	playerOf(L).listen(*o, kind, lua_isnoneornil(L, 3) || lua_toboolean(L, 3));
	return 0;
}

int mCues(lua_State *L)
{
	RA3AptObject *o = objectAt(L, 1);
	const Sage::Apt::Screen *scr = (o->clip && o->clip->screen()) ? o->clip->screen() : o->screen;
	if (!scr)
	{
		lua_newtable(L);
		return 1;
	}
	const std::vector<Sage::Apt::FrameCue> cues = Sage::Apt::frameCues(scr->movie);
	lua_createtable(L, static_cast<int>(cues.size()), 0);
	for (size_t i = 0; i < cues.size(); ++i)
	{
		const Sage::Apt::FrameCue &c = cues[i];
		lua_createtable(L, 0, 5);
		lua_pushinteger(L, static_cast<lua_Integer>(c.frame + 1));
		lua_setfield(L, -2, "frame");
		lua_createtable(L, static_cast<int>(c.sounds.size()), 0);
		for (size_t k = 0; k < c.sounds.size(); ++k)
		{
			lua_pushstring(L, c.sounds[k].c_str());
			lua_rawseti(L, -2, static_cast<lua_Integer>(k + 1));
		}
		lua_setfield(L, -2, "sounds");
		if (!c.subtitle.empty())
		{
			lua_pushstring(L, c.subtitle.c_str());
			lua_setfield(L, -2, "subtitle");
		}
		lua_pushboolean(L, c.showSubtitle ? 1 : 0);
		lua_setfield(L, -2, "showSubtitle");
		lua_pushboolean(L, c.hideSubtitle ? 1 : 0);
		lua_setfield(L, -2, "hideSubtitle");
		lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
	}
	return 1;
}

const luaL_Reg OBJECT_METHODS[] = {
	{"child", mChild},
	{"find", mFind},
	{"children", mChildren},
	{"gotoAndStop", mGotoAndStop},
	{"gotoAndPlay", mGotoAndPlay},
	{"play", mPlay},
	{"stop", mStop},
	{"attach", mAttach},
	{"duplicate", mDuplicate},
	{"drawLine", mDrawLine},
	{"clearLines", mClearLines},
	{"drawImage", mDrawImage},
	{"clearImages", mClearImages},
	{"remove", mRemove},
	{"loadMovie", mLoadMovie},
	{"hitTest", mHitTest},
	{"bounds", mBounds},
	{"localBounds", mLocalBounds},
	{"params", mParams},
	{"listen", mListen},
	{"cues", mCues},
	{nullptr, nullptr},
};

// --- apt ----------------------------------------------------------------------------------------

int aShow(lua_State *L)
{
	RA3AptPlayer &player = playerOf(L);
	const char *file = luaL_checkstring(L, 1);
	if (!player.show(file))
	{
		lua_pushnil(L);
		lua_pushstring(L, player.lastError().c_str());
		return 2;
	}
	pushObject(L, player.rootObject(file));
	return 1;
}

int aHide(lua_State *L)
{
	playerOf(L).hide(luaL_checkstring(L, 1));
	return 0;
}

int aHideAll(lua_State *L)
{
	playerOf(L).hideAll();
	return 0;
}

int aRoot(lua_State *L)
{
	pushObject(L, playerOf(L).rootObject(luaL_checkstring(L, 1)));
	return 1;
}

int aShown(lua_State *L)
{
	const std::vector<std::string> files = playerOf(L).shown();
	lua_createtable(L, static_cast<int>(files.size()), 0);
	for (size_t i = 0; i < files.size(); ++i)
	{
		lua_pushstring(L, files[i].c_str());
		lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
	}
	return 1;
}

int aViewport(lua_State *L)
{
	RA3AptPlayer &player = playerOf(L);
	if (!lua_isnoneornil(L, 1))
	{
		const lua_Integer w = luaL_checkinteger(L, 1);
		const lua_Integer h = luaL_checkinteger(L, 2);
		player.setViewport(w > 0 ? static_cast<unsigned>(w) : 1u, h > 0 ? static_cast<unsigned>(h) : 1u);
	}
	lua_pushinteger(L, player.width());
	lua_pushinteger(L, player.height());
	return 2;
}

int aAdvance(lua_State *L)
{
	playerOf(L).update(luaL_checknumber(L, 1));
	return 0;
}

int aPoll(lua_State *L)
{
	RA3AptPlayer &player = playerOf(L);
	const std::vector<RA3AptEvent> events = player.poll();
	if (events.empty())
	{
		lua_pushnil(L);
		return 1;
	}
	lua_createtable(L, static_cast<int>(events.size()), 0);
	for (size_t i = 0; i < events.size(); ++i)
	{
		lua_createtable(L, 0, 4);
		lua_pushinteger(L, events[i].object);
		lua_setfield(L, -2, "id");
		lua_pushstring(L, eventName(events[i].kind));
		lua_setfield(L, -2, "event");
		lua_pushinteger(L, events[i].kind == APT_EVENT_FRAME ? events[i].arg + 1 : events[i].arg);
		lua_setfield(L, -2, "arg");
		pushObject(L, player.object(events[i].object));
		lua_setfield(L, -2, "object");
		lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
	}
	return 1;
}

int aMouse(lua_State *L)
{
	const lua_Number x = luaL_checknumber(L, 1);
	const lua_Number y = luaL_checknumber(L, 2);
	const Bool over = playerOf(L).mouseMove(static_cast<int>(floor(x)), static_cast<int>(floor(y))) ? TRUE : FALSE;
	g_mouseOverInterface = over;
	const char *hudResetOld = CSE_LOGIC_ENV("CSE_RA3_HUD_CURSOR_RESET_OLD");
	if (TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
	    !(hudResetOld != nullptr && hudResetOld[0] == '1') && TheInGameUI)
	{
		RA3InGameUI::get()->refreshWorldCursor();
	}
	lua_pushboolean(L, over != FALSE);
	return 1;
}

int aButton(lua_State *L)
{
	lua_pushboolean(L, playerOf(L).mouseButton(lua_toboolean(L, 1) != 0));
	return 1;
}

int aRightButton(lua_State *L)
{
	lua_pushboolean(L, playerOf(L).mouseRightButton(lua_toboolean(L, 1) != 0));
	return 1;
}

int aWheel(lua_State *L)
{
	lua_pushboolean(L, playerOf(L).mouseWheel(static_cast<int>(luaL_checkinteger(L, 1))));
	return 1;
}

int aHover(lua_State *L)
{
	RA3AptPlayer &player = playerOf(L);
	pushObject(L, player.object(player.hover()));
	return 1;
}

int aObject(lua_State *L)
{
	pushObject(L, playerOf(L).object(static_cast<uint32_t>(luaL_checkinteger(L, 1))));
	return 1;
}

int aString(lua_State *L)
{
	pushGameString(L, luaL_checkstring(L, 1));
	return 1;
}

std::map<std::string, AudioHandle> g_uiSoundHandles;

int aSound(lua_State *L)
{
	const char *name = luaL_checkstring(L, 1);
	bool played = false;
	if (TheAudio && *name)
	{
		AudioEventRTS ev((AsciiString(name)));
		if (TheAudio->isValidAudioEvent(&ev))
		{
			const AudioHandle h = TheAudio->addAudioEvent(&ev);
			g_uiSoundHandles[Sage::lowerCase(name)] = h;
			played = true;
		}
	}
	lua_pushboolean(L, played);
	return 1;
}

int aStopSound(lua_State *L)
{
	if (!TheAudio)
	{
		lua_pushboolean(L, 0);
		return 1;
	}
	if (lua_isnoneornil(L, 1))
	{
		for (const auto &kv : g_uiSoundHandles)
			TheAudio->removeAudioEvent(kv.second);
		g_uiSoundHandles.clear();
		lua_pushboolean(L, 1);
		return 1;
	}
	const char *name = luaL_checkstring(L, 1);
	if (!*name)
	{
		lua_pushboolean(L, 0);
		return 1;
	}
	const auto it = g_uiSoundHandles.find(Sage::lowerCase(name));
	if (it != g_uiSoundHandles.end())
	{
		TheAudio->removeAudioEvent(it->second);
		g_uiSoundHandles.erase(it);
	}
	TheAudio->removeAudioEvent(AsciiString(name));
	lua_pushboolean(L, 1);
	return 1;
}

int aHasScript(lua_State *L)
{
	const std::string name = luaL_checkstring(L, 1);
	bool ok = !name.empty() && name[0] != '/' && name.back() != '/';
	for (size_t i = 0; ok && i < name.size(); ++i)
	{
		const char c = name[i];
		ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_'
			|| (c == '/' && name[i + 1] != '/');
	}
	std::string path = "Data\\Lua\\" + name + ".lua";
	for (char &c : path)
		if (c == '/')
			c = '\\';
	lua_pushboolean(L, ok && TheFileSystem && TheFileSystem->doesFileExist(path.c_str()));
	return 1;
}

/// (R7.6) apt.inject(event, x, y [, dx, dy]): a raw mouse message on the game's message stream, as the mouse gives it:
/// taken next frame by the interface first, then the game (selecting, orders). Events: "move", "leftDown", "leftUp",
/// "leftDrag" (dx, dy: how far since the last), "rightDown", "rightUp". True if it was put there.
int aInject(lua_State *L)
{
	static const struct
	{
		const char *name;
		GameMessage::Type type;
		bool button;
	} EVENTS[] = {
		{"move", GameMessage::MSG_RAW_MOUSE_POSITION, false},
		{"leftDown", GameMessage::MSG_RAW_MOUSE_LEFT_BUTTON_DOWN, true},
		{"leftUp", GameMessage::MSG_RAW_MOUSE_LEFT_BUTTON_UP, true},
		{"leftDrag", GameMessage::MSG_RAW_MOUSE_LEFT_DRAG, false},
		{"rightDown", GameMessage::MSG_RAW_MOUSE_RIGHT_BUTTON_DOWN, true},
		{"rightUp", GameMessage::MSG_RAW_MOUSE_RIGHT_BUTTON_UP, true},
	};
	const char *event = luaL_checkstring(L, 1);
	ICoord2D p;
	p.x = static_cast<Int>(floor(luaL_checknumber(L, 2)));
	p.y = static_cast<Int>(floor(luaL_checknumber(L, 3)));
	for (const auto &e : EVENTS)
	{
		if (strcmp(e.name, event) != 0)
			continue;
		if (!TheMessageStream)
			break;
		GameMessage *msg = TheMessageStream->appendMessage(e.type);
		msg->appendPixelArgument(p);
		if (e.type == GameMessage::MSG_RAW_MOUSE_LEFT_DRAG)
		{
			ICoord2D d;
			d.x = static_cast<Int>(luaL_optinteger(L, 4, 0));
			d.y = static_cast<Int>(luaL_optinteger(L, 5, 0));
			msg->appendPixelArgument(d);
		}
		msg->appendIntegerArgument(0);	// (no modifier keys)
		if (e.button)
			msg->appendIntegerArgument(static_cast<Int>(timeGetTime()));
		msg->appendIntegerArgument(INJECTED);
		lua_pushboolean(L, 1);
		return 1;
	}
	lua_pushboolean(L, 0);
	return 1;
}

/// (R11.3) apt.injectKey(name, down [, ctrl, alt, shift]): a raw key message on the game's message stream, as the
/// keyboard gives it ("A", "F1", "LCTRL"...: the names ui.input.key has), taken next frame by the interface first (its
/// slot found as for the keyboard's), then the engine's key map (Red Alert 3's DefaultHotKeys: RA3HotKeys) and the
/// game. The test of the keys uses it. True if it was put there.
int aInjectKey(lua_State *L)
{
	const char *name = luaL_checkstring(L, 1);
	const Bool down = lua_toboolean(L, 2) != 0;
	Int key = -1;
	static const struct { const char *name; Int key; } MODIFIERS[] = {
		{"LCTRL", KEY_LCTRL}, {"RCTRL", KEY_RCTRL}, {"LALT", KEY_LALT}, {"RALT", KEY_RALT}, {"LSHIFT", KEY_LSHIFT},
		{"RSHIFT", KEY_RSHIFT},
	};
	for (const auto &m : MODIFIERS)
		if (strcmp(m.name, name) == 0)
			key = m.key;
	const std::string full = std::string("KEY_") + name;
	for (const LookupListRec *k = KeyNames; key < 0 && k->name; ++k)
		if (strcmp(k->name, full.c_str()) == 0)
			key = k->value;
	if (key < 0 || !TheMessageStream)
	{
		lua_pushboolean(L, 0);
		return 1;
	}
	Int state = down ? KEY_STATE_DOWN : KEY_STATE_UP;
	if (lua_toboolean(L, 3))
		state |= KEY_STATE_LCONTROL;
	if (lua_toboolean(L, 4))
		state |= KEY_STATE_LALT;
	if (lua_toboolean(L, 5))
		state |= KEY_STATE_LSHIFT;
	GameMessage *msg = TheMessageStream->appendMessage(down ? GameMessage::MSG_RAW_KEY_DOWN : GameMessage::MSG_RAW_KEY_UP);
	msg->appendIntegerArgument(key);
	msg->appendIntegerArgument(state);
	lua_pushboolean(L, 1);
	return 1;
}

/// (R10.1) apt.win32(event, x, y): a mouse message as Windows sends it, posted to the game's window: the window's own
/// handling, the mouse's own timing and its translation into the game's messages (apt.inject skips all that: its press
/// and release come at the same millisecond). Events: "move", "leftDown", "leftUp", "rightDown", "rightUp",
/// "leftDouble" (multi-game 1.3.4: the second press of a double click, as Windows sends it: down, up, double, up); x, y in
/// the window's client area. The test of the real mouse uses it: from then on the mouse is the game's own again (no
/// scriptedMouse), so the player's (over the window) would reach the game too
int aWin32(lua_State *L)
{
	static const struct
	{
		const char *name;
		UINT message;
		WPARAM buttons;
	} EVENTS[] = {
		{"move", WM_MOUSEMOVE, 0},
		{"leftDown", WM_LBUTTONDOWN, MK_LBUTTON},
		{"leftUp", WM_LBUTTONUP, 0},
		{"leftDouble", WM_LBUTTONDBLCLK, MK_LBUTTON},
		{"rightDown", WM_RBUTTONDOWN, MK_RBUTTON},
		{"rightUp", WM_RBUTTONUP, 0},
	};
	const char *event = luaL_checkstring(L, 1);
	const Int x = static_cast<Int>(floor(luaL_checknumber(L, 2)));
	const Int y = static_cast<Int>(floor(luaL_checknumber(L, 3)));
	for (const auto &e : EVENTS)
	{
		if (strcmp(e.name, event) != 0)
			continue;
		if (!ApplicationHWnd || x < 0 || y < 0 || x > 0x7fff || y > 0x7fff)
			break;
		g_scriptedMouse = FALSE;
		lua_pushboolean(L, PostMessage(ApplicationHWnd, e.message, e.buttons, MAKELPARAM(x, y)) != 0);
		return 1;
	}
	lua_pushboolean(L, 0);
	return 1;
}

/// (R10.2) apt.cursor(name or nil): that cursor of the game's (Mouse.ini's names: "SellAllies", "CantRepair", ...)
/// instead of the one the game picks, while the interface is in a mode of its own (selling, repairing); nil: the game's
/// again. true if it is one
int aCursor(lua_State *L)
{
	if (!TheMouse)
	{
		lua_pushboolean(L, 0);
		return 1;
	}
	const char *hudResetOld = CSE_LOGIC_ENV("CSE_RA3_HUD_CURSOR_RESET_OLD");
	const Bool hudResetOn = TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
		!(hudResetOld != nullptr && hudResetOld[0] == '1');
	if (lua_isnoneornil(L, 1))
	{
		TheMouse->setCursorOverride(Mouse::INVALID_MOUSE_CURSOR);
		if (hudResetOn && TheInGameUI)
			RA3InGameUI::get()->refreshWorldCursor();
		lua_pushboolean(L, 1);
		return 1;
	}
	const Int index = TheMouse->getCursorIndex(AsciiString(luaL_checkstring(L, 1)));
	if (index <= Mouse::NONE || index >= Mouse::getCursorCount())
	{
		lua_pushboolean(L, 0);
		return 1;
	}
	const Mouse::MouseCursor mc = static_cast<Mouse::MouseCursor>(index);
	TheMouse->setCursorOverride(mc);
	if (hudResetOn)
	{
		if (g_mouseOverInterface && TheInGameUI)
			TheInGameUI->setMouseCursor(Mouse::ARROW);
		else
			TheMouse->setCursor(mc);
	}
	lua_pushboolean(L, 1);
	return 1;
}

/// CustomSageEngine (E264 12-15: the user's report) apt.skin(faction or nil): the faction's frame for the clips made from now on that have
/// the factions' (RA3AptPlayer::setSkin); nil: none. CSE_RA3_HUD_CLIP_SKIN_OLD=1: never any, as before. Returns whether one is set
int aSkin(lua_State *L)
{
	static const bool old = getenv("CSE_RA3_HUD_CLIP_SKIN_OLD") && getenv("CSE_RA3_HUD_CLIP_SKIN_OLD")[0] == '1';
	const char *faction = old ? "" : luaL_optstring(L, 1, "");
	playerOf(L).setSkin(faction);
	lua_pushboolean(L, faction[0] != 0);
	return 1;
}

/// apt.quit(): the game ends (the main menu's quit)
int aQuit(lua_State *L)
{
	if (TheGameEngine)
		TheGameEngine->setQuitting(TRUE);
	return 0;
}

/// apt.call(f, ...): f(...) with the runtime's limits and error log; true and its results, or false
int aCall(lua_State *L)
{
	luaL_checktype(L, 1, LUA_TFUNCTION);
	RA3UI *ui = RA3UI::of(L);
	const int args = lua_gettop(L) - 1;
	if (!ui->lua().protectedCall(args, LUA_MULTRET))
	{
		lua_pushboolean(L, 0);
		return 1;
	}
	const int results = lua_gettop(L);
	lua_pushboolean(L, 1);
	lua_insert(L, 1);
	return results + 1;
}

const luaL_Reg APT_FUNCTIONS[] = {
	{"show", aShow},
	{"hide", aHide},
	{"hideAll", aHideAll},
	{"root", aRoot},
	{"shown", aShown},
	{"viewport", aViewport},
	{"advance", aAdvance},
	{"poll", aPoll},
	{"mouse", aMouse},
	{"button", aButton},
	{"rightButton", aRightButton},
	{"wheel", aWheel},
	{"hover", aHover},
	{"object", aObject},
	{"string", aString},
	{"sound", aSound},
	{"stopSound", aStopSound},
	{"hasScript", aHasScript},
	{"call", aCall},
	{"quit", aQuit},
	{"inject", aInject},
	{"injectKey", aInjectKey},
	{"win32", aWin32},
	{"cursor", aCursor},
	{"skin", aSkin},	// (E264 12-15)
	{"worldCaptured", [](lua_State *L) -> int {
		g_worldCaptured = lua_toboolean(L, 1) != 0 ? TRUE : FALSE;
		return 0;
	}},
	{nullptr, nullptr},
};

/// the game's input, before the game's interface and the game get it
class RA3UITranslator : public GameMessageTranslator
{
public:
	virtual GameMessageDisposition translateGameMessage(const GameMessage *msg)
	{
		const GameMessage::Type type = msg->getType();
		if (g_scriptedMouse && type > GameMessage::MSG_RAW_MOUSE_BEGIN && type < GameMessage::MSG_RAW_MOUSE_END && !injected(msg))
			return DESTROY_MESSAGE;	// (R7.6: the mouse's own, while scripts play)
		// (E263 12-14, the tester's report 3) while the load screen is held over the game's first frames: no key or
		// button press reaches the game under it (RA3Game::uiHold; CSE_RA3_LOAD_HOLD_OLD=1: never held)
		if (RA3Game::uiHold() && (type == GameMessage::MSG_RAW_KEY_DOWN
								  || type == GameMessage::MSG_RAW_MOUSE_LEFT_BUTTON_DOWN
								  || type == GameMessage::MSG_RAW_MOUSE_LEFT_DOUBLE_CLICK
								  || type == GameMessage::MSG_RAW_MOUSE_RIGHT_BUTTON_DOWN
								  || type == GameMessage::MSG_RAW_MOUSE_RIGHT_DOUBLE_CLICK
								  || type == GameMessage::MSG_RAW_MOUSE_MIDDLE_BUTTON_DOWN
								  || type == GameMessage::MSG_RAW_MOUSE_MIDDLE_DOUBLE_CLICK))
			return DESTROY_MESSAGE;
		RA3UI *ui = g_instance.get();
		if (!ui)
			return KEEP_MESSAGE;
		Bool used = FALSE;
		switch (msg->getType())
		{
			case GameMessage::MSG_RAW_MOUSE_POSITION:
			{
				const ICoord2D p = msg->getArgument(0)->pixel;
				ui->mouseMove(p.x, p.y);
				return KEEP_MESSAGE;	// (the cursor follows it)
			}
			case GameMessage::MSG_RAW_MOUSE_LEFT_BUTTON_DOWN:
			case GameMessage::MSG_RAW_MOUSE_LEFT_DOUBLE_CLICK:
			case GameMessage::MSG_RAW_MOUSE_LEFT_BUTTON_UP:
			{
				const ICoord2D p = msg->getArgument(0)->pixel;
				ui->mouseMove(p.x, p.y);
				// Retail RA3 1.12 BuildButton::onLeftClick (0x00AB72A0): checks live Shift modifier (& 0x230).
				// For real hardware mouse messages (!injected), pass live Shift state; for scripted apt.inject messages,
				// pass -1 so scripted ui.input.key("LSHIFT", ...) state in ui.lua is preserved.
				Int shiftArg = -1;
				if (!injected(msg))
				{
					const Bool msgShift = msg->getArgumentCount() >= 2 && (msg->getArgument(1)->integer & KEY_STATE_SHIFT) != 0;
					const Bool winShift = (!TheGlobalData || !TheGlobalData->m_headless) && (GetKeyState(VK_SHIFT) & 0x8000) != 0;
					shiftArg = (msgShift || winShift) ? 1 : 0;
				}
				used = ui->mouseButton(msg->getType() != GameMessage::MSG_RAW_MOUSE_LEFT_BUTTON_UP, shiftArg);
				break;
			}
			case GameMessage::MSG_RAW_MOUSE_LEFT_DRAG:
			{
				const ICoord2D p = msg->getArgument(0)->pixel;
				ui->mouseMove(p.x, p.y);
				used = ui->player().pressed() != 0;
				break;
			}
			case GameMessage::MSG_RAW_MOUSE_RIGHT_BUTTON_DOWN:
			case GameMessage::MSG_RAW_MOUSE_RIGHT_DOUBLE_CLICK:
			case GameMessage::MSG_RAW_MOUSE_RIGHT_BUTTON_UP:
			{
				// (R7.6) a right click on the interface (a build button: hold, cancel), or what a script takes
				// (placing a building: the right button gives it up)
				const ICoord2D p = msg->getArgument(0)->pixel;
				ui->mouseMove(p.x, p.y);
				Int shiftArg = -1;
				if (!injected(msg))
				{
					const Bool msgShift = msg->getArgumentCount() >= 2 && (msg->getArgument(1)->integer & KEY_STATE_SHIFT) != 0;
					const Bool winShift = (!TheGlobalData || !TheGlobalData->m_headless) && (GetKeyState(VK_SHIFT) & 0x8000) != 0;
					shiftArg = (msgShift || winShift) ? 1 : 0;
				}
				used = ui->mouseRightButton(msg->getType() != GameMessage::MSG_RAW_MOUSE_RIGHT_BUTTON_UP, shiftArg);
				if (used && msg->getType() == GameMessage::MSG_RAW_MOUSE_RIGHT_BUTTON_UP && TheLookAtTranslator &&
					TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game())
				{
					const char *uiOld = CSE_LOGIC_ENV("CSE_RA3_UI_INPUT_CAM_LETTERBOX_OLD");
					if (!(uiOld != nullptr && uiOld[0] == '1'))
						TheLookAtTranslator->stopScrolling();
				}
				// (R10.11) CSE_CLICK_LOG=1: the right button the interface takes
				static const Bool clickLog = getenv("CSE_CLICK_LOG") != nullptr;
				if (clickLog && used)
				{
					fprintf(stderr, "[click] right %s at %d,%d taken by the interface\n",
					        msg->getType() == GameMessage::MSG_RAW_MOUSE_RIGHT_BUTTON_UP ? "release" : "press", p.x, p.y);
					fflush(stderr);
				}
				break;
			}
			case GameMessage::MSG_RAW_MOUSE_MIDDLE_BUTTON_DOWN:
			case GameMessage::MSG_RAW_MOUSE_MIDDLE_DOUBLE_CLICK:
			case GameMessage::MSG_RAW_MOUSE_MIDDLE_BUTTON_UP:
			{
				// (over the interface: not for the game)
				const ICoord2D p = msg->getArgument(0)->pixel;
				used = ui->mouseMove(p.x, p.y);
				break;
			}
			case GameMessage::MSG_RAW_MOUSE_WHEEL:
			{
				const ICoord2D p = msg->getArgument(0)->pixel;
				ui->mouseMove(p.x, p.y);
				const Real notches = msg->getArgument(1)->real;
				const Int n = notches > 0 ? (notches < 1 ? 1 : (Int)floor(notches + 0.5f))
				                          : (notches > -1 ? -1 : (Int)ceil(notches - 0.5f));
				used = notches != 0 && ui->mouseWheel(n);
				break;
			}
			case GameMessage::MSG_RAW_KEY_DOWN:
			case GameMessage::MSG_RAW_KEY_UP:
				used = ui->key(msg->getArgument(0)->integer, msg->getArgument(1)->integer);
				break;
			default:
				break;
		}
		return used ? DESTROY_MESSAGE : KEEP_MESSAGE;
	}
};

} // namespace

//-------------------------------------------------------------------------------------------------
RA3UI::RA3UI(RA3Lua &lua) :
	m_lua(&lua),
	m_player(new RA3AptPlayer),
	m_uiRef(LUA_NOREF),
	m_lastTime(0),
	m_translator(0),
	m_failures(0)
{
	lua.setOpenHook(&RA3UI::opened, this);
	if (lua.isOpen())
		bind();
}

//-------------------------------------------------------------------------------------------------
RA3UI::~RA3UI()
{
	m_lua->setOpenHook(nullptr, nullptr);
	if (lua_State *L = m_lua->state())
	{
		if (m_uiRef != LUA_NOREF)
			luaL_unref(L, LUA_REGISTRYINDEX, m_uiRef);
		lua_pushnil(L);
		lua_rawsetp(L, LUA_REGISTRYINDEX, &k_self);
	}
	m_uiRef = LUA_NOREF;
	m_player.reset();
}

//-------------------------------------------------------------------------------------------------
RA3UI *RA3UI::of(lua_State *L)
{
	lua_rawgetp(L, LUA_REGISTRYINDEX, &k_self);
	RA3UI *ui = static_cast<RA3UI *>(lua_touserdata(L, -1));
	lua_pop(L, 1);
	if (!ui || !ui->m_player)
		luaL_error(L, "the interface is not there");
	return ui;
}

//-------------------------------------------------------------------------------------------------
Bool RA3UI::ready() const
{
	return m_uiRef != LUA_NOREF && m_lua->isOpen();
}

//-------------------------------------------------------------------------------------------------
void RA3UI::opened(RA3Lua &lua, void *self)
{
	RA3UI *ui = static_cast<RA3UI *>(self);
	ui->m_uiRef = LUA_NOREF;	// (the old state's is gone)
	ui->m_failures = 0;
	if (ui->m_player)
		ui->m_player->hideAll();	// (the scripts run again and show what they show)
	ui->bind();
}

//-------------------------------------------------------------------------------------------------
void RA3UI::bind()
{
	g_worldCaptured = FALSE;
	lua_State *L = m_lua->state();
	if (!L)
		return;
	lua_pushlightuserdata(L, this);
	lua_rawsetp(L, LUA_REGISTRYINDEX, &k_self);
	// the objects' userdata, while Lua holds them
	lua_newtable(L);
	lua_newtable(L);
	lua_pushliteral(L, "v");
	lua_setfield(L, -2, "__mode");
	lua_setmetatable(L, -2);
	lua_rawsetp(L, LUA_REGISTRYINDEX, &k_proxies);
	// their methods (ui.lua adds its own: on, off)
	lua_newtable(L);
	luaL_setfuncs(L, OBJECT_METHODS, 0);
	lua_pushvalue(L, -1);
	lua_rawsetp(L, LUA_REGISTRYINDEX, &k_methods);
	luaL_newmetatable(L, OBJECT_META);
	lua_pushcfunction(L, objectIndex);
	lua_setfield(L, -2, "__index");
	lua_pushcfunction(L, objectNewIndex);
	lua_setfield(L, -2, "__newindex");
	lua_pushcfunction(L, objectEq);
	lua_setfield(L, -2, "__eq");
	lua_pushcfunction(L, objectToString);
	lua_setfield(L, -2, "__tostring");
	lua_pushliteral(L, "apt object");
	lua_setfield(L, -2, "__name");
	lua_pop(L, 1);
	// apt
	lua_newtable(L);
	luaL_setfuncs(L, APT_FUNCTIONS, 0);
	lua_insert(L, -2);
	lua_setfield(L, -2, "methods");
	lua_setglobal(L, "apt");
	// (R7.5) game: the game's state and the player's commands
	RA3GameAPI::open(L);
	// ui (Data\Lua\ui.lua)
	lua_getglobal(L, "require");
	lua_pushliteral(L, "ui");
	if (m_lua->protectedCall(1, 1))
	{
		if (lua_istable(L, -1))
			m_uiRef = luaL_ref(L, LUA_REGISTRYINDEX);
		else
			lua_pop(L, 1);
	}
}

//-------------------------------------------------------------------------------------------------
Bool RA3UI::callUi(const char *function, Int nargs, Int nresults)
{
	lua_State *L = m_lua->state();
	if (!L || m_uiRef == LUA_NOREF)
	{
		if (L)
			lua_pop(L, nargs);
		return FALSE;
	}
	// ui.a.b: the function under the arguments
	lua_rawgeti(L, LUA_REGISTRYINDEX, m_uiRef);
	const std::string path(function);
	for (size_t s = 0; s <= path.size();)
	{
		size_t e = path.find('.', s);
		if (e == std::string::npos)
			e = path.size();
		if (lua_type(L, -1) == LUA_TTABLE)
			lua_getfield(L, -1, path.substr(s, e - s).c_str());
		else
			lua_pushnil(L);
		lua_remove(L, -2);
		s = e + 1;
	}
	if (!lua_isfunction(L, -1))
	{
		lua_pop(L, 1 + nargs);
		return FALSE;
	}
	lua_insert(L, -1 - nargs);
	return m_lua->protectedCall(nargs, nresults);
}

//-------------------------------------------------------------------------------------------------
/// an AudioEvent's name in the data's MiscAudio
static AsciiString miscSound(const char *field)
{
	const Sage::XmlLayout *layout = Sage::structLayout();
	if (!TheSageAssetManager || !layout)
		return AsciiString::TheEmptyString;
	for (const Sage::Asset *listed : TheSageAssetManager->database().all(Sage::hash("MiscAudio")))
	{
		const Sage::Asset *a = TheSageAssetManager->database().find(listed->typeId, listed->instanceId);
		if (!a || !TheSageAssetManager->database().ensureData(a))
			continue;
		const Sage::XmlView v = Sage::XmlView::of(a, *layout);
		if (const Sage::Asset *sound = v.valid() ? v.ref(field) : nullptr)
			return sound->instanceName();
	}
	return AsciiString::TheEmptyString;
}

/// (B198A0, 57E1C0, E2) DISABLE_MOUSE_HUD_FIXED_ELEMENT with Radar. CSE_RA3_RADAR_PART_OLD=1: the panel does not mind it
Bool RA3UI::isRadarDisabled()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_RADAR_PART_OLD");
	return Sage::isRedAlert3Family() && !(old != nullptr && old[0] == '1') && RA3Tutorial::state().disabledElements.count("radar") != 0;
}

/** (B198A0, B15E50, E1) the radar panel of the player who is shown: a sound when it goes on and one when it goes off, but none in the first second of the game;
	* it begins off. Off, too, while a map's script keeps the part Radar from use (B19D00's listener: the 5th of BE1B40)
	* CSE_RA3_RADAR_SOUND_OLD=1, and the other games: none here */
static void soundRadar()
{
	static Bool s_on = FALSE;
	static UnsignedInt s_frame = 0;
	const char *old = CSE_LOGIC_ENV("CSE_RA3_RADAR_SOUND_OLD");
	if (!Sage::isRedAlert3Family() || (old != nullptr && old[0] == '1') || !TheGameLogic || !TheGameLogic->isInGame() || TheGameLogic->isInShellGame())
	{
		s_on = FALSE;
		return;
	}
	const UnsignedInt frame = TheGameLogic->getFrame();
	if (frame < s_frame)		// (another game)
		s_on = FALSE;
	s_frame = frame;
	const Player *shown = rts::getObservedOrLocalPlayer_Safe();
	const Bool on = shown != nullptr && shown->hasRadar() && !RA3UI::isRadarDisabled();
	if (on == s_on)
		return;
	s_on = on;
	const AsciiString name = frame > LOGICFRAMES_PER_SECOND && TheAudio ? miscSound(on ? "RadarNotifyOnlineSound" : "RadarNotifyOfflineSound") : AsciiString::TheEmptyString;
	if (name.isEmpty())
		return;
	AudioEventRTS sound(name);
	TheAudio->addAudioEvent(&sound);
}

//-------------------------------------------------------------------------------------------------
void RA3UI::update(UnsignedInt width, UnsignedInt height)
{
	// (R7.7) the music's next samples made ready, its volume
	RA3Music::update();
	// (R11.3) the planning mode's plan carried out; the interface's movie (the unit profile)
	RA3Plan::update();
	RA3Movie::update();
	soundRadar();
	RA3Game::noteUiFrame();	// (E263 12-14) the hold after a load counts the drawn frames
	m_player->setViewport(width, height);
	const UnsignedInt now = timeGetTime();
	const double ms = m_lastTime ? static_cast<double>(now - m_lastTime) : 0.0;
	m_lastTime = now;
	// (R7.8 (6)) RA3_SNAPSHOTS: the next picture due
	if (g_scriptStart && g_nextSnapshot < g_snapshots.size() && now - g_scriptStart >= g_snapshots[g_nextSnapshot].ms && TheDisplay)
	{
		TheDisplay->dumpNextFrame(g_snapshots[g_nextSnapshot].name.c_str());
		say("snapshot %s", g_snapshots[g_nextSnapshot].name.c_str());
		++g_nextSnapshot;
	}
	auto syncCutsceneCursorVisibility = [&]()
	{
		// Retail CAMERA_LETTERBOX_BEGIN / _WITH_RADAR (0x00AB5470) hides the mouse cursor during letterbox cutscenes
		// and CAMERA_LETTERBOX_END (0x00AB54B0) restores it; keep cursor visible whenever an interactive modal screen
		// (Pause Menu, Options, MessageBox, EndGame/PostGame, UnitIntro) is open or once back in the shell.
		if (!TheMouse || !TheGlobalData || !TheGlobalData->m_ra3Apt.isEmpty())
			return;
		const bool inCutsceneLetterbox = TheGameLogic && TheGameLogic->isInGame() && RA3Tutorial::state().letterbox;
		const char *cc3HudOld = CSE_LOGIC_ENV("CSE_CC3_TACTICAL_HUD_OLD");
		const bool cc3ModalOpen = Sage::tiberiumGame() && !(cc3HudOld != nullptr && cc3HudOld[0] == '1') && (
			m_player->root("tacticalpausedialog") != nullptr
			|| m_player->root("options") != nullptr
			|| m_player->root("saveload") != nullptr
			|| m_player->root("yesnodialog") != nullptr
			|| m_player->root("tacticalobjectivesdialog") != nullptr
			|| m_player->root("tacticalplayerstatusdialog") != nullptr
			|| m_player->root("inteldatabase") != nullptr);
		const bool modalOpen = cc3ModalOpen
			|| m_player->root("igm_pausemenu") != nullptr
			|| m_player->root("feg_m_optionssettings") != nullptr
			|| m_player->root("feg_m_messagebox") != nullptr
			|| m_player->root("endgame") != nullptr
			|| m_player->root("postgame") != nullptr
			|| m_player->root("igm_unitintrodialog") != nullptr;
		const Bool wantVisible = (!inCutsceneLetterbox || modalOpen) ? TRUE : FALSE;
		if (TheMouse->getVisibility() != wantVisible)
			TheMouse->setVisibility(wantVisible);
	};

	syncCutsceneCursorVisibility();
	if (ready() && m_failures < 10)
	{
		lua_State *L = m_lua->state();
		lua_pushnumber(L, ms);
		if (callUi("update", 1, 0))
		{
			m_failures = 0;
			syncCutsceneCursorVisibility();
			return;
		}
		if (++m_failures == 10)
			say("%s", "ui.update keeps failing: the scripts' updates stop (the screens still play)");
	}
	m_player->update(ms);
	syncCutsceneCursorVisibility();
}

//-------------------------------------------------------------------------------------------------
Bool RA3UI::mouseMove(Int x, Int y)
{
	lua_State *L = m_lua->state();
	if (!ready())
		return g_mouseOverInterface = m_player->mouseMove(x, y);
	lua_pushinteger(L, x);
	lua_pushinteger(L, y);
	if (!callUi("input.move", 2, 1))
		return g_mouseOverInterface = FALSE;
	const Bool used = lua_toboolean(L, -1) != 0;
	lua_pop(L, 1);
	g_mouseOverInterface = used;
	const char *hudResetOld = CSE_LOGIC_ENV("CSE_RA3_HUD_CURSOR_RESET_OLD");
	if (TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
	    !(hudResetOld != nullptr && hudResetOld[0] == '1') && TheInGameUI)
	{
		RA3InGameUI::get()->refreshWorldCursor();
	}
	return g_mouseOverInterface;
}

//-------------------------------------------------------------------------------------------------
Bool RA3UI::mouseButton(Bool down, Int hasShift)
{
	lua_State *L = m_lua->state();
	if (!ready())
		return m_player->mouseButton(down != FALSE);
	if (hasShift >= 0)
		lua_pushboolean(L, hasShift != 0);
	if (!callUi(down ? "input.press" : "input.release", hasShift >= 0 ? 1 : 0, 1))
		return FALSE;
	const Bool used = lua_toboolean(L, -1) != 0;
	lua_pop(L, 1);
	return used;
}

//-------------------------------------------------------------------------------------------------
Bool RA3UI::mouseRightButton(Bool down, Int hasShift)
{
	lua_State *L = m_lua->state();
	if (!ready())
		return m_player->mouseRightButton(down != FALSE);
	if (hasShift >= 0)
		lua_pushboolean(L, hasShift != 0);
	if (!callUi(down ? "input.rightPress" : "input.rightRelease", hasShift >= 0 ? 1 : 0, 1))
		return FALSE;
	const Bool used = lua_toboolean(L, -1) != 0;
	lua_pop(L, 1);
	return used;
}

//-------------------------------------------------------------------------------------------------
Bool RA3UI::mouseWheel(Int notches)
{
	lua_State *L = m_lua->state();
	if (!ready())
		return m_player->mouseWheel(notches);
	lua_pushinteger(L, notches);
	if (!callUi("input.wheel", 1, 1))
		return FALSE;
	const Bool used = lua_toboolean(L, -1) != 0;
	lua_pop(L, 1);
	return used;
}

//-------------------------------------------------------------------------------------------------
// CustomSageEngine (E263 12-14, the tester's report 9): Esc in a game with the in-game interface shown is the interface's (the
// pause menu's) whatever its script answered, an error in it too: it never falls through to Generals' key map (its quit
// menu). CSE_RA3_ESC_PAUSE_OLD=1: as before. CSE_RA3_KEY_LOG=1: "[ra3ui] key <name> down <0|1> repeat <0|1> slot <s>
// script <ok|failed> used <0|1>" for each key
static Bool ra3EscTaken(RA3AptPlayer &player, Int key)
{
	static const Bool old = getenv("CSE_RA3_ESC_PAUSE_OLD") && getenv("CSE_RA3_ESC_PAUSE_OLD")[0] == '1';
	return !old && key == KEY_ESC && TheGameLogic && TheGameLogic->isInGame() && player.root("tacticalhud") != nullptr;
}

static void ra3KeyLog(const char *name, Int state, const char *slot, Bool called, Bool used)
{
	static const Bool wanted = getenv("CSE_RA3_KEY_LOG") != nullptr;
	if (!wanted)
		return;
	fprintf(stderr, "[ra3ui] key %s down %d repeat %d slot %s script %s used %d\n", name, (state & KEY_STATE_DOWN) ? 1 : 0,
			(state & KEY_STATE_AUTOREPEAT) ? 1 : 0, slot ? slot : "-", called ? "ok" : "failed", used ? 1 : 0);
	fflush(stderr);
}
Bool RA3UI::key(Int key, Int state)
{
	lua_State *L = m_lua->state();
	if (!ready())
		return FALSE;
	// the key's name: KEY_ESC -> "ESC"
	const char *name = nullptr;
	for (const LookupListRec *k = KeyNames; k->name; ++k)
		if (k->value == key)
		{
			name = k->name;
			break;
		}
	// (R11.3) the modifier keys (not in the command map's names): Red Alert 3's force attack (CTRL held), waypoints (ALT)
	static const struct { Int key; const char *name; } MODIFIERS[] = {
		{KEY_LCTRL, "LCTRL"}, {KEY_RCTRL, "RCTRL"}, {KEY_LALT, "LALT"}, {KEY_RALT, "RALT"}, {KEY_LSHIFT, "LSHIFT"},
		{KEY_RSHIFT, "RSHIFT"},
	};
	for (const auto &m : MODIFIERS)
		if (!name && m.key == key)
			name = m.name;
	char unknown[16];
	if (!name)
	{
		snprintf(unknown, sizeof(unknown), "KEY_%d", key);
		name = unknown;
	}
	if (strncmp(name, "KEY_", 4) == 0)
		name += 4;
	lua_pushstring(L, name);
	lua_pushboolean(L, (state & KEY_STATE_DOWN) != 0);
	lua_pushboolean(L, (state & KEY_STATE_AUTOREPEAT) != 0);
	// (R7.8) shift held, caps lock on: what a text field types
	lua_pushboolean(L, (state & KEY_STATE_SHIFT) != 0);
	lua_pushboolean(L, (state & KEY_STATE_CAPSLOCK) != 0);
	// (R11.3) control, alt held; the key's slot (Red Alert 3's DefaultHotKeys: "AttackMove", ...; nil: none)
	lua_pushboolean(L, (state & KEY_STATE_CONTROL) != 0);
	lua_pushboolean(L, (state & KEY_STATE_ALT) != 0);
	const char *slot = RA3HotKeys::slotFor(key, state);
	if (slot)
		lua_pushstring(L, slot);
	else
		lua_pushnil(L);
	if (!callUi("input.key", 8, 1))
	{
		// (E263 12-14) the script failed: Esc is still the interface's
		const Bool taken = ra3EscTaken(*m_player, key);
		ra3KeyLog(name, state, slot, FALSE, taken);
		return taken;
	}
	Bool used = lua_toboolean(L, -1) != 0;
	lua_pop(L, 1);
	// (R11.3) what neither the interface nor the engine's key map does (the next ore collector, every health bar)
	if (!used)
		used = RA3HotKeys::handle(slot, (state & KEY_STATE_DOWN) != 0, (state & KEY_STATE_AUTOREPEAT) != 0);
	if (!used && ra3EscTaken(*m_player, key))	// (E263 12-14)
		used = TRUE;
	ra3KeyLog(name, state, slot, TRUE, used);
	return used;
}

//-------------------------------------------------------------------------------------------------
void RA3UI::start()
{
	// -ra3apt <screen>[@<frame or label>][,...]
	const std::string list = TheGlobalData->m_ra3Apt.str();
	for (size_t s = 0; s <= list.size();)
	{
		size_t e = list.find(',', s);
		if (e == std::string::npos)
			e = list.size();
		const std::string one = list.substr(s, e - s);
		s = e + 1;
		if (one.empty())
			continue;
		const size_t at = one.find('@');
		const std::string file = one.substr(0, at);
		Bool shown = FALSE;
		if (ready())
		{
			lua_pushstring(m_lua->state(), file.c_str());
			if (callUi("show", 1, 1))
			{
				shown = !lua_isnil(m_lua->state(), -1);
				lua_pop(m_lua->state(), 1);
			}
		}
		else
			shown = m_player->show(file.c_str());
		if (!shown)
		{
			say("cannot show %s", (file + ": " + m_player->lastError()).c_str());
			continue;
		}
		say("showing %s", file.c_str());
		if (at != std::string::npos)
		{
			const std::string where = one.substr(at + 1);
			RA3AptClip *root = m_player->root(file.c_str());
			const bool ok = root && !where.empty() && where.find_first_not_of("0123456789") == std::string::npos
				? root->gotoFrame(static_cast<uint32_t>(atoi(where.c_str())))
				: root && root->gotoLabel(where.c_str());
			if (!ok)
				say("no frame %s", where.c_str());
		}
	}
	// (R10.10) the mouse shown: the engine starts with it hidden and Generals' main menu shows it; with Red Alert 3's
	// front end nothing did until the first game's load screen ended (no cursor in the front end before a first game)
	if (TheMouse && TheGlobalData->m_ra3Apt.isEmpty())
	{
		TheMouse->setVisibility(TRUE);
		TheMouse->setCursor(Mouse::ARROW);
	}
	// -ra3ui <script>
	if (TheGlobalData->m_ra3UI.isNotEmpty())
	{
		// (R7.7) a test's: the tester's own mouse (held at the edge of the window wherever it was) does not scroll the
		// view (a game's start showed the bottom of the map instead of the player's base)
		if (TheLookAtTranslator)
			TheLookAtTranslator->setScreenEdgeScrollMode(0);
		loadSnapshots();
		g_scriptStart = timeGetTime();
		if (m_lua->runScript(TheGlobalData->m_ra3UI.str()))
			say("ran %s", TheGlobalData->m_ra3UI.str());
		else
			say("%s failed", TheGlobalData->m_ra3UI.str());
	}
	// (R7.7) else the game's interface: Data\Lua\main.lua (the front end, the game's interface in a game)
	else if (TheGlobalData->m_ra3Apt.isEmpty())
	{
		if (m_lua->runScript("main"))
			say("%s", "ran main");
		else
			say("%s", "main failed");
	}
}

//-------------------------------------------------------------------------------------------------
RA3UI *RA3UI::instance(Bool create)
{
	if (g_instance)
		return g_instance.get();
	if (g_tried && !create)
		return nullptr;
	if (!TheGlobalData || !TheGlobalData->m_ra3Only || !TheSageAssetManager)
		return nullptr;
	// (R7.7) in a window it is the game's interface (the front end, the game's); without graphics only for what asks for
	// it (a scenario's Lua); not for the model viewer
	if (!create && (TheGlobalData->m_headless || TheGlobalData->m_ra3View.isNotEmpty()))
		return nullptr;
	g_tried = true;
	std::unique_ptr<RA3Lua> lua(new RA3Lua);
	if (!lua->open())
		say("%s", "no Lua state: the screens are shown without their scripts");
	RA3UI *ui = new RA3UI(*lua);
	ui->m_ownLua = std::move(lua);
	g_instance.reset(ui);
	if (TheMessageStream)
		ui->m_translator = TheMessageStream->attachTranslator(new RA3UITranslator, 5);
	ui->start();
	return ui;
}

//-------------------------------------------------------------------------------------------------
void RA3UI::scriptedMouse(Bool on)
{
	g_scriptedMouse = on;
}

//-------------------------------------------------------------------------------------------------
Bool RA3UI::isScriptedMouse()
{
	return g_scriptedMouse;
}

//-------------------------------------------------------------------------------------------------
Bool RA3UI::mouseOverInterface()
{
	return g_mouseOverInterface;
}

//-------------------------------------------------------------------------------------------------
Bool RA3UI::worldCaptured()
{
	return g_worldCaptured;
}

//-------------------------------------------------------------------------------------------------
Bool RA3UI::tacticalMessagePosition(Int &outX, Int &outY, Bool &outHidden)
{
	outHidden = FALSE;
	if (!g_instance || !g_instance->m_player)
		return FALSE;
	RA3AptClip *root = g_instance->m_player->root("tacticalhud");
	if (!root)
		return FALSE;
	RA3AptObject *mainObj = root->find("main");
	if (!mainObj || !mainObj->clip)
		return FALSE;
	RA3AptObject *surf = mainObj->clip->find("messageSurface");
	if (!surf)
		return FALSE;
	if (!mainObj->visible || !surf->visible || ((mainObj->color >> 24) == 0u) || ((surf->color >> 24) == 0u))
		outHidden = TRUE;
	float wx = 0.0f, wy = 0.0f;
	if (!g_instance->m_player->toWindow(*surf, 0.0f, 0.0f, wx, wy))
		return FALSE;
	outX = static_cast<Int>(floorf(wx + 0.5f));
	outY = static_cast<Int>(floorf(wy + 0.5f));
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3UI::shutdown()
{
	RA3Music::shutdown();
	g_worldCaptured = FALSE;
	g_tried = true;
	if (!g_instance)
		return;
	if (g_instance->m_translator && TheMessageStream)
		TheMessageStream->removeTranslator(g_instance->m_translator);
	g_instance.reset();
}
