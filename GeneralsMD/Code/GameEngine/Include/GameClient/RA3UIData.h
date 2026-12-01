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
// RA3UIData.h -- OpenCNC (Red Alert 3, R7.6): what Red Alert 3's interface data says about its buttons: the pictures
// and texts of the player powers' and the protocols' buttons, the protocol store's layout. Read from the game's assets
// (TheSageAssetManager) when first asked; only the interface uses it, the logic never does.
//
// The "Xml" types (tools/sage/layout.py; references: a 1-based index into the asset's references, or the instance's
// hash for a weak one; strings: length, offset):
//   ButtonSingleStateData              +4 State: ButtonState (+0 Image, a PackedTextureImage; +4 Title, +12
//                                      Description, +20 TypeDescription: string keys such as "NAME:...")
//   PlayerPowerButtonTemplate          +4 SpecialPower, +8 Data (offset of a block: +0 its type's hash, +4 StateData;
//                                      the targeted kinds +36 TargetCount (MultipleTargetsTargeted...))
//   PurchasePlayerTechButtonTemplate   +4 PlayerTech, +8 StateData
//   PlayerTechStoreTemplate            +4 Faction (FactionType: Allies 0, Soviet 1, Japan 2), +8 Row (a list: count,
//                                      offset; each row 8 bytes, Button: a list of PurchasePlayerTechButtonTemplates)
//   LogicCommandSet                    +4 Cmd (a list of LogicCommands)
//   LogicCommand                       +4 Type (LogicCommandType), +8 Options (LogicCommandOptions bits: NEED_TARGET_
//                                      ENEMY_OBJECT 0, _NEUTRAL_OBJECT 1, _ALLY_OBJECT 2, NEED_TARGET_POS 8), +12
//                                      SpecialPower, +16 Upgrade, +20 Object (each the offset of a reference)
//   UnitAbilityButtonTemplate          +4 LogicCommand, +8 Data (a block: +0 its type's hash, +4 StateData; the
//                                      ToggleSpecialPower kind: +4 a list of StateData, one for each state)
// A GameObject's command set: its CommandSet (a Tokenized field).
// ---------------------------------------------------------------------------

#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace Sage { struct Asset; }

namespace RA3UIData
{

/// what a button shows
struct Button
{
	std::string image;			///< the picture (a PackedTextureImage)
	std::string title;			///< string keys ("NAME:...", "DESC:...", "TYPE:...")
	std::string description;
	std::string typeDescription;
};

/// a player power's button (the protocol bar): power is the engine's special power ("RA3_<SpecialPowerTemplate>") or
/// the template's own name; targets: how many places the player picks for it (0: none, it goes off at once). False
/// if it has no button.
bool powerButton(const char *power, Button &out, int *targets = nullptr, std::vector<std::string> *steps = nullptr);

/// OpenCNC (E121 11-30, the interface package BTN-3; r43_result_A-cont 8-2, R43A-13: the original's power bar aims by the power's
/// TargetType, B0F7C0, E1) a special power's TargetType (its SpecialPowerTemplate's: 0 LOCATION, 1 LOCATION_AND_ANGLE, 2 OBJECT,
/// 3 OBJECT_OR_LOCATION, 4 NONE); -1: no such power. power: the engine's name ("RA3_<SpecialPowerTemplate>") or the template's
int powerTargetType(const char *power);

/// OpenCNC (E121 11-30, BTN-2; r43_result_A-cont 8-3, R43A-14: B1B780 hands its pick mode Data +28 TargetMarkerTemplate and +32
/// TargetMarkerFXList, E1) what a player power picked more than once (MultipleTargetsTargetedPlayerPowerButtonTemplateData: the
/// Surveillance Sweep) shows at each pick but the last: its marker's GameObject (PlayerPowerTargetMarker) and its FXList (an
/// instance hash: TheRA3FXListPlayer); false when its button has neither
bool powerTargetMarker(const char *power, std::string &object, uint32_t &fxList);

/// (the user's superweapon fix) the powers a spell book (its GameObject's name) lists for its player, in order (its
/// PlayerPowerManager modules' SpecialPowerTemplate: the protocols and the superweapons, whose powers are on their
/// buildings); Red Alert 3's names
std::vector<std::string> playerPowers(const char *spellBook);

/// (R10.15, the user's issue 19) one part of a radius cursor (Red Alert 3's RadiusDecalComponent): a texture laid on the
/// ground around the place aimed at, added or blended, its opacity pulsing between two values (OpacityMin/Max, so many
/// times a second), turning, its size pulsing (MinRadius/MaxRadius: of the power's RadiusCursorRadius), tinted
struct DecalComponent
{
	const Sage::Asset *texture = nullptr;
	bool additive = false;			///< ADDITIVE_DECAL(_DYNAMIC); else blended by its alpha
	float opacityMin = 1, opacityMax = 1, opacityPulses = 0;
	float rotationPerSecond = 0;	///< degrees
	float radiusMin = 1, radiusMax = 1, radiusPulses = 0;
	float color[4] = {1, 1, 1, 1};
};
/// a player power's radius cursor (its PlayerPowerButtonTemplate's targeted data's RadiusCursor, RadiusCursors.xml): the
/// decal drawn on the ground under the mouse while the power is aimed; false if it has none
bool powerRadiusCursor(const char *power, std::vector<DecalComponent> &out, int step = -1);

/// (2026-10-29) the mouse cursors while a power is aimed (MouseCursor names, "TargetAbility"): its button's targeted data's
/// ValidTargetCursor (default Arrow: the pointer) over what it can be aimed at, InvalidTargetCursor (default Invalid: the
/// stop sign) elsewhere; a button aimed more than once (the Chrono Swap's): that pick's AdditionalValidTargetCursor. The
/// button: the player power's (PlayerPowerButtonTemplate), else a unit ability's (UnitAbilityButtonTemplate of a
/// LogicCommand that uses the power: the Sickle's leap, Natasha's pilot snipe, the carrier's EMP missile...). The
/// defaults when it has neither, or one that is not aimed; false then
bool powerAimCursors(const char *power, int step, std::string &valid, std::string &invalid);

/// a protocol's button in the store (playerTech: "PlayerTech_Allied_SatelliteSweep"); false if it has none
bool protocolButton(const char *playerTech, Button &out);

/// the protocol store of a faction ("Allies", "Soviet", "Japan"): its rows, each of protocols (PlayerTech names);
/// empty if none
std::vector<std::vector<std::string> > protocolStore(const char *faction);

/// a command of an object's (a LogicCommand) and its button (UnitAbilityButtonTemplate)
struct Command
{
	std::string name;				///< the LogicCommand
	std::string type;				///< its LogicCommandType ("SPECIAL_POWER", "EVACUATE", "OBJECT_UPGRADE", ...)
	uint32_t options = 0;			///< LogicCommandOptions bits
	std::string power;				///< the SpecialPowerTemplate it uses (Red Alert 3's name; the engine's: RA3_<name>)
	int targetType = -1;			///< (the user's ability fix) its TargetType: 0 LOCATION, 1 LOCATION_AND_ANGLE, 2 OBJECT,
									///< 3 OBJECT_OR_LOCATION, 4 NONE; -1: no special power
	std::string upgrade;			///< the UpgradeTemplate
	std::string object;				///< the GameObject
	std::vector<Button> states;		///< its button's states (a toggle: one for each); empty: no button
	bool toggle = false;			///< its button switches between states (ToggleSpecialPower)
	/// OpenCNC (E121 11-30, the interface package BTN-1; r43_result_A-cont 8-1) its button's Data kind: the type's name less
	/// "UnitAbilityButtonTemplateData" ("Unpack", "AssembleStructure", "TargetedSpecialPower", "ToggleSpecialPower", ...; Unpack and
	/// AssembleStructure place a building, their base ProduceStructure); empty: no button
	std::string kind;
};

/// a LogicCommand; false if there is none
bool command(const char *logicCommand, Command &out);

/// an object's command set (gameObject: its template's name), in order
std::vector<Command> commandSet(const char *gameObject);

}
