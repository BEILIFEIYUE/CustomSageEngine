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
// RA3ObjectScripts.h -- CustomSageEngine (Red Alert 3, R10.10): the game's own object scripts.
//
// A Red Alert 3 object may name an event list (its LUAEventList module, EventListName): the game's
// data\scripts\scriptevents.xml says which Lua function of data\scripts\scripts.lua answers which of the object's
// events (EventList Name, Inherit; EventHandler EventName -> ScriptFunctionName). Both files are the installed game's
// (Misc.big, the patch's Core13.big), read as they are. The events answered:
//
// - OnCreated(self): the object made (after its modules; its drawable is there);
// - OnGenericEvent(self, data): a toggle ability's state entered (ToggleState GenericLuaEventParameter: the Javelin
//   soldier's laser_on / laser_off), and its first state when the object is made;
// - OnPowerOutage(self) / OnPowerRestore(self): the object underpowered / powered again (DISABLED_UNDERPOWERED);
// - OnClipEmpty(self) / OnClipFull(self): one of its weapons begins / ends its reload (Red Alert 3's and Uprising's objects).
//
// What the functions do is the drawing only: ObjectHideSubObjectPermanently(self, name, hide) hides or shows a part of
// the object's model for good (Drawable::showSubObject: the laser's beam, a building's lights, the upgrades' parts).
// ObjectHasUpgrade(self, name) reads (1 or 0), ObjectDescription(self) names the object. The functions that would
// change the game (ObjectGrantUpgrade, the fear events, ObjectDoSpecialPower...) do nothing but log once: replays and
// CRCs do not depend on the scripts (the client calls them; nothing goes back to the logic).
//
// self is the object's ID (an integer). An object without a drawable (none to draw on) calls nothing.
// CSE_RA3_SCRIPTS=1 logs each call ("[ra3script] AlliedAntiVehicleInfantry 12: OnGenericEvent -> ...(laser_off)").
// ---------------------------------------------------------------------------

#pragma once

#include <map>

#include "Common/AsciiString.h"
#include "Common/GameType.h"

class Object;

//-------------------------------------------------------------------------------------------------
class RA3ObjectScripts
{
public:
	/// OnCreated, then OnGenericEvent with its toggle abilities' states (GameLogic: the object made)
	static void created(Object *obj);
	/// OnGenericEvent(self, data) (a toggle ability's state entered)
	static void genericEvent(Object *obj, const AsciiString &data);
	/// OnPowerOutage / OnPowerRestore
	static void powerChanged(Object *obj, Bool powered);
	/// OnClipEmpty (17, 7BDF60: a clip's reload begins) / OnClipFull (18, 742590: it is over, or left). No event list of Red Alert 3's answers them
	static void clipEvent(Object *obj, Bool full);
	/// CustomSageEngine (rules 4, E153 12-05, package 9B Lua: LUA-1) OnGenericEvent(self, eventType, data) (a disguise put on: onDisguiseAs)
	static void genericEvent2(Object *obj, const char *eventType, const char *data);
	/// (983700, 5AFB20) from now on this event list answers instead of its own; a name that is no list: none does. Only for an object that has a
	/// LUAEventList module. By object: saved, and forgotten with the game (RA3GroupOrders)
	static std::map<ObjectID, AsciiString> &givenLists();
};
