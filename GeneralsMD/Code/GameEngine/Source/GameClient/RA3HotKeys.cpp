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

// RA3HotKeys.cpp -- OpenCNC (Red Alert 3, R11.3): see RA3HotKeys.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "GameClient/RA3HotKeys.h"

#include "Common/GameAudio.h"
#include "Common/GlobalData.h"
#include "Common/RA3Tutorial.h"
#include "Common/MessageStream.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/SageAssetManager.h"
#include "Common/SageXmlView.h"
#include "Common/ThingTemplate.h"
#include "GameClient/Drawable.h"
#include "GameClient/InGameUI.h"
#include "GameClient/KeyDefs.h"
#include "GameClient/MetaEvent.h"
#include "GameClient/View.h"
#include "GameLogic/Object.h"

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <string>

namespace
{

using RA3HotKeys::Binding;

std::vector<Binding> g_bindings;		// as they are now
std::vector<Binding> g_defaults;		// DefaultHotKeys' (and the slots it has no key for)
std::vector<Binding> g_saved;			// (the options' hotkeys tab) as they were when it began
Bool g_allHealthBars = FALSE;

/// a slot the player may give another key (the options' groups: Camera .. Misc, not NonConfigurable or Cheat)
bool configurable(const Binding &b)
{
	return b.group >= 0 && b.group <= 5;
}

bool unassigned(const Binding &b)
{
	return b.key == KEY_NONE && b.mods == 0;
}

void say(const char *fmt, ...)
{
	char text[512];
	va_list args;
	va_start(args, fmt);
	vsnprintf(text, sizeof(text), fmt, args);
	va_end(args);
	fprintf(stderr, "[ra3] hotkeys: %s\n", text);
	fflush(stderr);
}

/// the newest of an asset (a later stream's), its data loaded
const Sage::Asset *newest(const Sage::Asset *listed)
{
	if (!TheSageAssetManager || !listed)
		return nullptr;
	Sage::AssetDatabase &db = TheSageAssetManager->database();
	const Sage::Asset *a = db.find(listed->typeId, listed->instanceId);
	if (a && !db.ensureData(a))
		return nullptr;
	return a;
}

Int keyOfName(const char *name)
{
	for (const LookupListRec *k = KeyNames; k->name; ++k)
		if (_stricmp(k->name, name) == 0)
			return k->value;
	return -1;
}

/// the engine's modifier state for DefaultHotKeys' modifiers
MappableKeyModState modState(Int mods)
{
	Int s = NONE;
	if (mods & RA3HotKeys::HOTKEY_CTRL)
		s |= CTRL;
	if (mods & RA3HotKeys::HOTKEY_ALT)
		s |= ALT;
	if (mods & RA3HotKeys::HOTKEY_SHIFT)
		s |= SHIFT;
	return static_cast<MappableKeyModState>(s);
}

/// what the engine does for a slot: its message at the key's press (and at its release: the camera turns and zooms
/// while the key is held, the preferred selection lasts while SHIFT is)
struct EngineSlot
{
	const char *slot;
	GameMessage::Type down;
	GameMessage::Type up;
	CommandUsableInType usableIn;
};

const EngineSlot ENGINE_SLOTS[] = {
	{"Scatter", GameMessage::MSG_META_SCATTER, GameMessage::MSG_INVALID, COMMANDUSABLE_GAME},
	{"SelectAll", GameMessage::MSG_META_SELECT_ALL, GameMessage::MSG_INVALID, COMMANDUSABLE_GAME},
	{"SelectMatchingUnits", GameMessage::MSG_META_SELECT_MATCHING_UNITS, GameMessage::MSG_INVALID, COMMANDUSABLE_GAME},
	{"PreferSelection", GameMessage::MSG_META_BEGIN_PREFER_SELECTION, GameMessage::MSG_META_END_PREFER_SELECTION,
	 COMMANDUSABLE_GAME},
	{"ViewHomeBase", GameMessage::MSG_META_VIEW_COMMAND_CENTER, GameMessage::MSG_INVALID, COMMANDUSABLE_GAME},
	{"ViewLastEvaEvent", GameMessage::MSG_META_VIEW_LAST_RADAR_EVENT, GameMessage::MSG_INVALID, COMMANDUSABLE_GAME},
	{"CameraReset", GameMessage::MSG_META_CAMERA_RESET, GameMessage::MSG_INVALID, COMMANDUSABLE_GAME},
	{"CameraRotateLeft", GameMessage::MSG_META_BEGIN_CAMERA_ROTATE_LEFT, GameMessage::MSG_META_END_CAMERA_ROTATE_LEFT,
	 COMMANDUSABLE_GAME},
	{"CameraRotateRight", GameMessage::MSG_META_BEGIN_CAMERA_ROTATE_RIGHT,
	 GameMessage::MSG_META_END_CAMERA_ROTATE_RIGHT, COMMANDUSABLE_GAME},
	{"CameraZoomIn", GameMessage::MSG_META_BEGIN_CAMERA_ZOOM_IN, GameMessage::MSG_META_END_CAMERA_ZOOM_IN,
	 COMMANDUSABLE_GAME},
	{"CameraZoomOut", GameMessage::MSG_META_BEGIN_CAMERA_ZOOM_OUT, GameMessage::MSG_META_END_CAMERA_ZOOM_OUT,
	 COMMANDUSABLE_GAME},
	{"ToggleFastForwardMode", GameMessage::MSG_META_TOGGLE_FAST_FORWARD_REPLAY, GameMessage::MSG_INVALID,
	 COMMANDUSABLE_GAME},
	{"TakeScreenShot", GameMessage::MSG_META_TAKE_SCREENSHOT, GameMessage::MSG_INVALID, COMMANDUSABLE_EVERYWHERE},
};

/// the numbered ones: "<prefix><n>" for n in first..first+count-1, the message of the first plus n - first
struct NumberedSlot
{
	const char *prefix;
	Int first, count;
	GameMessage::Type message;
};

const NumberedSlot NUMBERED_SLOTS[] = {
	{"SelectGroup", 0, 10, GameMessage::MSG_META_SELECT_TEAM0},
	{"CreateGroup", 0, 10, GameMessage::MSG_META_CREATE_TEAM0},
	{"AddToGroup", 0, 10, GameMessage::MSG_META_ADD_TEAM0},
	{"ViewGroup", 0, 10, GameMessage::MSG_META_VIEW_TEAM0},
	{"SaveViewBookmark", 1, 8, GameMessage::MSG_META_SAVE_VIEW1},
	{"GoToViewBookmark", 1, 8, GameMessage::MSG_META_VIEW_VIEW1},
};

/// the engine's messages for a slot (none: the interface's, or not done)
bool engineMessages(const char *slot, GameMessage::Type &down, GameMessage::Type &up, CommandUsableInType &usableIn)
{
	for (const EngineSlot &e : ENGINE_SLOTS)
		if (strcmp(e.slot, slot) == 0)
		{
			down = e.down;
			up = e.up;
			usableIn = e.usableIn;
			return true;
		}
	for (const NumberedSlot &n : NUMBERED_SLOTS)
	{
		const size_t len = strlen(n.prefix);
		if (strncmp(slot, n.prefix, len) != 0 || !slot[len])
			continue;
		char *end = nullptr;
		const long k = strtol(slot + len, &end, 10);
		if (*end || k < n.first || k >= n.first + n.count)
			continue;
		down = static_cast<GameMessage::Type>(n.message + (k - n.first));
		up = GameMessage::MSG_INVALID;
		usableIn = COMMANDUSABLE_GAME;
		return true;
	}
	return false;
}

/// the engine's key map: the engine's slots get their keys; every slot's key and modifiers are taken from the
/// engine's own defaults (GameEngine: MetaMap::generateMetaMap) that used them
void release(GameMessage::Type t)
{
	TheMetaMap->setKey(t, MK_NONE, DOWN, NONE, COMMANDUSABLE_NONE);
}

void apply()
{
	if (!TheMetaMap)
		return;
	// (again after the options changed a key: the engine's messages for the slots lose their keys first)
	for (const EngineSlot &e : ENGINE_SLOTS)
	{
		release(e.down);
		if (e.up != GameMessage::MSG_INVALID)
			release(e.up);
	}
	for (const NumberedSlot &n : NUMBERED_SLOTS)
		for (Int k = 0; k < n.count; ++k)
			release(static_cast<GameMessage::Type>(n.message + k));
	Int engine = 0;
	for (Binding &b : g_bindings)
	{
		const MappableKeyType key = static_cast<MappableKeyType>(b.key);
		const MappableKeyModState mods = modState(b.mods);
		GameMessage::Type down = GameMessage::MSG_INVALID, up = GameMessage::MSG_INVALID;
		CommandUsableInType usableIn = COMMANDUSABLE_NONE;
		b.engine = engineMessages(b.slot.str(), down, up, usableIn);
		if (unassigned(b))
			continue;
		TheMetaMap->claimKey(key, mods, b.engine ? down : GameMessage::MSG_INVALID);
		if (!b.engine)
			continue;
		++engine;
		TheMetaMap->setKey(down, key, DOWN, mods, usableIn);
		if (up != GameMessage::MSG_INVALID)
			TheMetaMap->setKey(up, key, UP, mods, usableIn);
	}
	say("%d keys, %d of them the engine's", static_cast<Int>(g_bindings.size()), engine);
}

/// the player's keys (the options' hotkeys tab): OPENCNC_RA3_HOTKEYS, else RA3HotKeys.ini in the user's data folder
std::string playerFile()
{
	if (const char *env = getenv("OPENCNC_RA3_HOTKEYS"))
		if (*env)
			return env;
	if (!TheGlobalData)
		return std::string();
	return std::string(TheGlobalData->getPath_UserData().str()) + "RA3HotKeys.ini";
}

Binding *findBinding(std::vector<Binding> &list, const char *slot)
{
	for (Binding &b : list)
		if (slot && b.slot.compareNoCase(slot) == 0)
			return &b;
	return nullptr;
}

/// "<Slot> = <KEY_x> [CTRL] [ALT] [SHIFT]" ("NONE": no key) for each slot not as DefaultHotKeys has it
void readPlayerFile()
{
	const std::string path = playerFile();
	FILE *f = path.empty() ? nullptr : fopen(path.c_str(), "r");
	if (!f)
		return;
	char line[256];
	Int read = 0, bad = 0;
	while (fgets(line, sizeof(line), f))
	{
		char slot[128] = {}, key[64] = {}, m1[16] = {}, m2[16] = {}, m3[16] = {};
		if (line[0] == ';' || line[0] == '#')
			continue;
		const int n = sscanf(line, " %127[^= \t] = %63s %15s %15s %15s", slot, key, m1, m2, m3);
		if (n < 2)
			continue;
		Binding *b = findBinding(g_bindings, slot);
		if (!b || !configurable(*b))
		{
			++bad;
			continue;
		}
		if (_stricmp(key, "NONE") == 0)
		{
			b->key = KEY_NONE;
			b->mods = 0;
			b->keyName = "KEY_NONE";
			++read;
			continue;
		}
		const Int k = keyOfName(key);
		if (k < 0)
		{
			++bad;
			continue;
		}
		Int mods = 0;
		for (const char *m : {m1, m2, m3})
			mods |= _stricmp(m, "CTRL") == 0 ? RA3HotKeys::HOTKEY_CTRL : _stricmp(m, "ALT") == 0 ? RA3HotKeys::HOTKEY_ALT :
			        _stricmp(m, "SHIFT") == 0 ? RA3HotKeys::HOTKEY_SHIFT : 0;
		if (k == KEY_NONE && mods == 0)
		{
			++bad;
			continue;
		}
		// (another slot with that key and those modifiers, DefaultHotKeys' or an earlier line's: none now, as the
		// options' tab does)
		for (Binding &other : g_bindings)
			if (&other != b && other.key == k && other.mods == mods)
			{
				other.key = KEY_NONE;
				other.mods = 0;
				other.keyName = "KEY_NONE";
			}
		b->key = k;
		b->mods = mods;
		b->keyName = key;
		++read;
	}
	fclose(f);
	say("%d keys of the player's (%s)%s", read, path.c_str(), bad ? ", some lines not understood" : "");
}

bool writePlayerFile()
{
	const std::string path = playerFile();
	if (path.empty())
		return false;
	std::string text = "; OpenCNC: Red Alert 3's keys as the options' hotkeys tab changed them (DefaultHotKeys otherwise)\n";
	Int written = 0;
	for (const Binding &b : g_bindings)
	{
		const Binding *d = findBinding(g_defaults, b.slot.str());
		if (!configurable(b) || (d && d->key == b.key && d->mods == b.mods))
			continue;
		text += std::string(b.slot.str()) + " = ";
		if (unassigned(b))
			text += "NONE";
		else
		{
			text += b.keyName.str();
			if (b.mods & RA3HotKeys::HOTKEY_CTRL)
				text += " CTRL";
			if (b.mods & RA3HotKeys::HOTKEY_ALT)
				text += " ALT";
			if (b.mods & RA3HotKeys::HOTKEY_SHIFT)
				text += " SHIFT";
		}
		text += "\n";
		++written;
	}
	// (nothing changed and no file yet: none made)
	if (written == 0)
	{
		FILE *had = fopen(path.c_str(), "r");
		if (!had)
			return true;
		fclose(had);
	}
	FILE *f = fopen(path.c_str(), "w");
	if (!f)
	{
		say("cannot write %s", path.c_str());
		return false;
	}
	fputs(text.c_str(), f);
	fclose(f);
	say("%d keys of the player's saved (%s)", written, path.c_str());
	return true;
}

/// (CycleHarvesters) the local player's next ore collector selected, the camera over it
void cycleHarvesters()
{
	Player *me = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
	if (!me || !TheInGameUI || !TheMessageStream)
		return;
	std::vector<Object *> harvesters;
	me->iterateObjects([](Object *o, void *list) {
		if (o && o->isKindOf(KINDOF_HARVESTER) && o->isLocallyControlled() && !o->isContained() &&
		    !o->isEffectivelyDead() && o->getDrawable())
			static_cast<std::vector<Object *> *>(list)->push_back(o);
	}, &harvesters);
	if (harvesters.empty())
		return;
	std::sort(harvesters.begin(), harvesters.end(), [](const Object *a, const Object *b) {
		return a->getID() < b->getID();
	});
	// the one after the one selected (by its id), else the first
	const Drawable *selected = TheInGameUI->getSelectCount() == 1 ? TheInGameUI->getFirstSelectedDrawable() : nullptr;
	const ObjectID current = selected && selected->getObject() ? selected->getObject()->getID() : INVALID_ID;
	Object *next = harvesters.front();
	for (Object *o : harvesters)
		if (current != INVALID_ID && o->getID() > current)
		{
			next = o;
			break;
		}
	TheInGameUI->deselectAllDrawables();
	GameMessage *msg = TheMessageStream->appendMessage(GameMessage::MSG_CREATE_SELECTED_GROUP);
	msg->appendBooleanArgument(TRUE);
	msg->appendObjectIDArgument(next->getID());
	Drawable *draw = next->getDrawable();
	TheInGameUI->selectDrawable(draw);
	if (TheAudio && draw->getTemplate())
	{
		AudioEventRTS voice = *draw->getTemplate()->getVoiceSelect();
		voice.setObjectID(next->getID());
		TheAudio->addAudioEvent(&voice);
	}
	if (TheTacticalView)
		TheTacticalView->userLookAt(draw->getPosition());
}

} // namespace

namespace RA3HotKeys
{

void load()
{
	g_bindings.clear();
	g_allHealthBars = FALSE;
	if (!TheGlobalData || !TheGlobalData->m_ra3Only || !TheSageAssetManager)
		return;
	const Sage::XmlLayout *layout = Sage::structLayout();
	if (!layout)
		return;
	const Sage::Asset *asset = newest(TheSageAssetManager->find(Sage::hash("DefaultHotKeys"),
	                                                            Sage::instanceHash("DefaultHotKeys")));
	const Sage::XmlView keys = Sage::XmlView::of(asset, *layout);
	if (!keys.valid())
	{
		say("%s", "no DefaultHotKeys in the game's data: the engine's own keys only");
		return;
	}
	Int unknown = 0;
	for (const Sage::XmlView &k : keys.child("Map").list("HotKey"))
	{
		Binding b;
		const Sage::XmlView slot = Sage::XmlView::of(newest(k.ref("Slot")), *layout);
		if (slot.valid())
		{
			b.slot = slot.string("Name").c_str();
			b.group = slot.integer("Group", -1);
			b.index = slot.integer("Index", -1);
			if (b.slot.isEmpty())
				b.slot = slot.asset()->instanceName();
		}
		const Sage::XmlView mappable = Sage::XmlView::of(newest(k.ref("Key")), *layout);
		const std::string def = mappable.valid() ? mappable.string("KeyDef") : std::string();
		const Int key = def.empty() ? -1 : keyOfName(def.c_str());
		if (b.slot.isEmpty() || key < 0)
		{
			++unknown;		// (a key the engine has no name for: KEY_XBUTTON1, the mouse's own)
			continue;
		}
		b.keyName = def.c_str();
		b.key = key;
		b.mods = (k.flag("Modifiers", 0) ? HOTKEY_CTRL : 0) | (k.flag("Modifiers", 1) ? HOTKEY_ALT : 0) |
		         (k.flag("Modifiers", 2) ? HOTKEY_SHIFT : 0);
		if (!findBinding(g_bindings, b.slot.str()))
			g_bindings.push_back(b);
	}
	if (unknown)
		say("%d keys not read (no slot, or a key the engine does not have)", unknown);
	// the slots DefaultHotKeys gives no key (the options list them: "--"), by group and place
	std::vector<Binding> others;
	for (const Sage::Asset *listed : TheSageAssetManager->database().all(Sage::hash("HotKeySlot")))
	{
		const Sage::XmlView slot = Sage::XmlView::of(newest(listed), *layout);
		if (!slot.valid())
			continue;
		Binding b;
		b.slot = slot.string("Name").c_str();
		if (b.slot.isEmpty())
			b.slot = slot.asset()->instanceName();
		b.group = slot.integer("Group", -1);
		b.index = slot.integer("Index", -1);
		b.key = KEY_NONE;
		b.keyName = "KEY_NONE";
		if (!b.slot.isEmpty() && !findBinding(g_bindings, b.slot.str()) && !findBinding(others, b.slot.str()))
			others.push_back(b);
	}
	std::sort(others.begin(), others.end(), [](const Binding &a, const Binding &b) {
		return a.group != b.group ? a.group < b.group : a.index < b.index;
	});
	g_bindings.insert(g_bindings.end(), others.begin(), others.end());
	g_defaults = g_bindings;
	readPlayerFile();
	apply();
}

const std::vector<Binding> &bindings()
{
	return g_bindings;
}

const Binding *find(const char *slot)
{
	for (const Binding &b : g_bindings)
		if (slot && b.slot.compareNoCase(slot) == 0)
			return &b;
	return nullptr;
}

const char *slotFor(Int key, Int state)
{
	Int mods = 0;
	switch (key)
	{
		case KEY_LCTRL:
		case KEY_RCTRL:
			key = KEY_NONE;
			mods = HOTKEY_CTRL;
			break;
		case KEY_LALT:
		case KEY_RALT:
			key = KEY_NONE;
			mods = HOTKEY_ALT;
			break;
		case KEY_LSHIFT:
		case KEY_RSHIFT:
			key = KEY_NONE;
			mods = HOTKEY_SHIFT;
			break;
		default:
			mods = ((state & KEY_STATE_CONTROL) ? HOTKEY_CTRL : 0) | ((state & KEY_STATE_ALT) ? HOTKEY_ALT : 0) |
			       ((state & KEY_STATE_SHIFT) ? HOTKEY_SHIFT : 0);
			break;
	}
	for (const Binding &b : g_bindings)
		if (b.key == key && b.mods == mods)
			return b.slot.str();
	return nullptr;
}

const char *slotFor(const char *name, Bool ctrl, Bool alt, Bool shift)
{
	if (!name)
		return nullptr;
	static const struct { const char *name; Int key; } MODIFIERS[] = {
		{"LCTRL", KEY_LCTRL}, {"RCTRL", KEY_RCTRL}, {"LALT", KEY_LALT}, {"RALT", KEY_RALT}, {"LSHIFT", KEY_LSHIFT},
		{"RSHIFT", KEY_RSHIFT},
	};
	Int key = -1;
	for (const auto &m : MODIFIERS)
		if (_stricmp(m.name, name) == 0)
			key = m.key;
	if (key < 0)
	{
		const std::string full = std::string("KEY_") + name;
		key = keyOfName(full.c_str());
	}
	if (key < 0)
		return nullptr;
	const Int state = (ctrl ? KEY_STATE_CONTROL : 0) | (alt ? KEY_STATE_ALT : 0) | (shift ? KEY_STATE_SHIFT : 0);
	return slotFor(key, state);
}

Bool handle(const char *slot, Bool down, Bool repeated)
{
	if (!slot || !TheGlobalData || !TheGlobalData->m_ra3Only)
		return FALSE;
	if (RA3Tutorial::isHotKeySlotBlocked(slot))
		return TRUE;
	if (strcmp(slot, "CycleHarvesters") == 0)
	{
		if (down && !repeated)
			cycleHarvesters();
		return TRUE;
	}
	if (strcmp(slot, "ShowAllHealthBars") == 0)
	{
		// (a press turns them on or off: whether the original shows them only while the keys are held is not known)
		if (down && !repeated)
			g_allHealthBars = !g_allHealthBars;
		return TRUE;
	}
	return FALSE;
}

Bool allHealthBars()
{
	return g_allHealthBars;
}

std::vector<const Binding *> group(Int group)
{
	std::vector<const Binding *> out;
	for (const Binding &b : g_bindings)
		if (b.group == group && configurable(b))
			out.push_back(&b);
	std::stable_sort(out.begin(), out.end(), [](const Binding *a, const Binding *b) { return a->index < b->index; });
	return out;
}

void beginEdit()
{
	g_saved = g_bindings;
}

Bool endEdit(Bool save)
{
	if (save)
		return writePlayerFile() ? TRUE : FALSE;
	if (!g_saved.empty())
	{
		g_bindings = g_saved;
		apply();
	}
	return TRUE;
}

Bool assign(const char *slot, Int key, Int mods, std::vector<AsciiString> *lost)
{
	Binding *b = findBinding(g_bindings, slot);
	if (!b || !configurable(*b) || (key == KEY_NONE && mods == 0) || key < 0)
		return FALSE;
	const char *name = nullptr;
	for (const LookupListRec *k = KeyNames; k->name; ++k)
		if (k->value == key)
			name = k->name;
	if (!name)
		return FALSE;
	// (another slot that had this key and these modifiers: none now)
	for (Binding &other : g_bindings)
		if (&other != b && other.key == key && other.mods == mods && !unassigned(other))
		{
			other.key = KEY_NONE;
			other.mods = 0;
			other.keyName = "KEY_NONE";
			if (lost)
				lost->push_back(other.slot);
		}
	b->key = key;
	b->mods = mods;
	b->keyName = name;
	apply();
	return TRUE;
}

void clearAll()
{
	for (Binding &b : g_bindings)
		if (configurable(b))
		{
			b.key = KEY_NONE;
			b.mods = 0;
			b.keyName = "KEY_NONE";
		}
	apply();
}

void defaults()
{
	if (g_defaults.empty())
		return;
	g_bindings = g_defaults;
	apply();
}

Int keyOf(const char *name, Int &mods)
{
	mods = 0;
	if (!name)
		return -1;
	static const struct { const char *name; Int mods; } MODIFIERS[] = {
		{"LCTRL", HOTKEY_CTRL}, {"RCTRL", HOTKEY_CTRL}, {"LALT", HOTKEY_ALT}, {"RALT", HOTKEY_ALT},
		{"LSHIFT", HOTKEY_SHIFT}, {"RSHIFT", HOTKEY_SHIFT},
	};
	for (const auto &m : MODIFIERS)
		if (_stricmp(m.name, name) == 0)
		{
			mods = m.mods;
			return KEY_NONE;
		}
	const std::string full = std::string("KEY_") + name;
	return keyOfName(full.c_str());
}

} // namespace RA3HotKeys
