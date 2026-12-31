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
// RA3HotKeys.h -- CustomSageEngine (Red Alert 3, R11.3): Red Alert 3's keys.
//
// Red Alert 3 names what a key does by a "slot" (HotKeySlot: "AttackMove", "SelectGroup1", ...); its DefaultHotKeys
// gives each slot its key and modifiers (HotKey: Slot, Key: a MappableKey, whose KeyDef is a KEY_* name; Modifiers:
// CTRL, ALT, SHIFT; KEY_NONE with a modifier: the modifier held, as force attack's CTRL). Only Red Alert 3's own data
// is installed, so the engine has no CommandMap.ini: load() reads DefaultHotKeys from the game's assets and
//   - sets the engine's key map (TheMetaMap) for the slots the engine does itself: selecting (all, matching units,
//     groups), scatter, the camera (its bookmarks, turning, zooming, the home base, the last event), the screenshot,
//     a replay's fast forward;
//   - leaves the slots of the interface to it: the key's slot goes with the key to the scripts (RA3UI::key; ui.input.key
//     and game.hotKey), which do the build bar's pages and buttons, the ability, the protocols, the orders...;
//   - does the few that are neither here (handle): the next ore collector, every health bar shown.
// The player may give the slots of the options' groups other keys (the options' hotkeys tab): saved to a file of our
// own, read after DefaultHotKeys.
// Only the interface uses it, the logic never does (what a key does reaches the logic as the player's commands).
// ---------------------------------------------------------------------------

#pragma once

#include "Common/AsciiString.h"

#include <vector>

namespace RA3HotKeys
{

/// DefaultHotKeys' modifiers (HotKeyModifierFlags: bit 0 CTRL, 1 ALT, 2 SHIFT)
enum Modifier
{
	HOTKEY_CTRL = 1,
	HOTKEY_ALT = 2,
	HOTKEY_SHIFT = 4,
};

struct Binding
{
	AsciiString slot;		///< the HotKeySlot's name ("AttackMove")
	AsciiString keyName;	///< the MappableKey's KeyDef ("KEY_A"); "KEY_NONE": the modifiers alone
	Int key = 0;			///< its KEY_* (GameClient/KeyDefs.h); KEY_NONE: the modifiers alone
	Int mods = 0;			///< Modifier bits
	Int group = -1;			///< the slot's HotKeySlotGroup (Camera 0, SideBar 1, UnitCommands 2, Bookmarks 3,
							///< PlayerPowersBar 4, Misc 5, NonConfigurable 6, Cheat 7); -1: not known
	Int index = -1;			///< its place in its group (the options' list)
	Bool engine = FALSE;	///< the engine does it (TheMetaMap)
};

/// Red Alert 3 mode (TheGlobalData->m_ra3Only): reads DefaultHotKeys and sets the engine's key map (after the
/// meta map is made: GameEngine::init)
void load();
/// what was read, in DefaultHotKeys' order
const std::vector<Binding> &bindings();
/// a slot's binding; nullptr if it has none
const Binding *find(const char *slot);
/// the slot of a key: key its KEY_* (a modifier key, CTRL, ALT, SHIFT: that modifier alone), state its KEY_STATE_*
/// (which modifiers are held); nullptr if none
const char *slotFor(Int key, Int state);
/// the same by the key's name as the interface's scripts have it ("A", "F1", "LCTRL") and the modifiers held
const char *slotFor(const char *name, Bool ctrl, Bool alt, Bool shift);
/// the slots neither the engine's key map nor the interface does (CycleHarvesters, ShowAllHealthBars): true if it
/// took the key
Bool handle(const char *slot, Bool down, Bool repeated);
/// ShowAllHealthBars on: every object's health bar is drawn (not only the selected ones' and the one under the mouse)
Bool allHealthBars();

// (R11.3) the options' hotkeys tab: the slots of a group (Camera 0 .. Misc 5) in their order, with their keys now
// (unassigned: KEY_NONE without modifiers); begin keeps them, a change is in effect at once (the engine's key map
// too), the end saves them (the player's file: CSE_RA3_HOTKEYS, else RA3HotKeys.ini in the user's data folder,
// read by load: the slots not as DefaultHotKeys has them) or puts back what was kept
std::vector<const Binding *> group(Int group);
void beginEdit();
Bool endEdit(Bool save);
/// a slot's key and modifiers (KEY_NONE with a modifier: that modifier held); a slot that had them has none now (lost)
Bool assign(const char *slot, Int key, Int mods, std::vector<AsciiString> *lost);
/// every slot of the groups without a key; DefaultHotKeys' again
void clearAll();
void defaults();
/// a key's KEY_* by the interface's name ("A", "F1"; "LCTRL" .. "RSHIFT": KEY_NONE and that modifier); -1 if none
Int keyOf(const char *name, Int &mods);

} // namespace RA3HotKeys
