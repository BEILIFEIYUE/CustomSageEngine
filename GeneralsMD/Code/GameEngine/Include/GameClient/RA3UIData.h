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
class Object;	// (E182 12-07, the interface package: the overhead rows)
class Drawable;	// (E231 12-12, UI-4: the selection flash)
class ThingTemplate;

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

/// an active LogicCommandSet by engine ("RA3CS_...", "RAUCS_...") or raw name, falling back to fallbackGameObject's default CommandSet (0x0072B220)
std::vector<Command> commandSetByName(const char *commandSetName, const char *fallbackGameObject = nullptr);

// ---------------------------------------------------------------------------
// OpenCNC (E182 12-07, the interface package no. 6: claude_docs/pkg_ui_1206.md) what the tooltips and the overhead bars show,
// read from the game's assets as the rest of this (the logic's templates are not touched: nothing is imported for this, no
// template is added).
// ---------------------------------------------------------------------------

/// a GameObject's tooltip (the helpbox's UnitTitle, HelpUnitTypeDescription, UnitDescription, HelpPrerequisites; r47_result_D-cont
/// 2.1, E2): its DisplayName, TypeDescription and Description (string keys: "NAME:...", "TYPE:...", "DESC:..."), its
/// EnergyProduction; what it needs (GameDependency: every RequiredObject, one of the ObjectFilter's IncludeThings, every
/// NeededUpgrade: the data's names); the Types of its ProductionUpdates (0 MAIN_STRUCTURE .. 6 WATERCRAFT, in the modules'
/// order; INVALID ones left out); a miner's OreMinerBehavior DeliveryCapacity, an ore node's OreNodeBehavior
/// MaximumGatheredValue and DeliveryAmount (0: none)
struct ObjectHelp
{
	std::string displayName, typeDescription, description;
	std::string buttonImage, selectPortrait;
	std::string displayNameTransformed, typeDescriptionTransformed, descriptionTransformed;
	std::string buttonImageTransformed, selectPortraitTransformed, unitTypeIcon, unitTypeIconImage;
	const Sage::Asset *unitTypeIconAsset = nullptr;
	float unitTypeIconOffX = 0.0f, unitTypeIconOffY = 0.0f;
	std::vector<std::string> displayUpgrades;
	int energy = 0;
	std::vector<std::string> requiredObjects, anyOfObjects, neededUpgrades;
	std::vector<int> queues;
	int minerCapacity = 0;
	int nodeMaximum = 0, nodeAmount = 0;
	float invisibilityOpacityMin = 0.4f, invisibilityOpacityMax = 0.9f;	///< (+368, +372: 52E8E0)
	float healthBoxScale = 1.5f;			///< CC3 1.9 0x005DF693 (+868, AssetTypeGameObject.xsd default 1.5)
	float healthBoxHeightOffset = 10.0f;	///< CC3 1.9 0x0047CA3B (+872, AssetTypeGameObject.xsd default 10.0)
};
/// between which its invisibility's opacity goes, for who sees it all the same
void invisibilityOpacity(const ThingTemplate *what, float &low, float &high);
/// gameObject: the engine's template name (or the data's); false: no such GameObject. Read once, then kept
bool objectHelp(const char *gameObject, ObjectHelp &out);

/// an UpgradeTemplate's DisplayName, Description, TypeDescription and AcquireHint (string keys); upgrade: the engine's name
/// ("RA3_<UpgradeTemplate>") or the data's; false: none
struct UpgradeHelp
{
	std::string displayName, description, typeDescription, acquireHint;
	std::string iconImage;
	std::string evaStarted, evaOnHold, evaCancelled;
};
bool upgradeHelp(const char *upgrade, UpgradeHelp &out);

/// UnitOverlayIconSettings (528680 reads the runtime copy's +4 AmmoPip, +8 AmmoPipFrame, +0x38 AmmoPipScale, +0x3C
/// AmmoPipRange, E2): the asset's AmmoPipImage (+4), AmmoPipFrameImage (+8), AmmoPipScale (+56), AmmoPipRange (+60)
struct OverlayIcons
{
	const Sage::Asset *ammoPip = nullptr;		///< PackedTextureImages (nullptr: none)
	const Sage::Asset *ammoPipFrame = nullptr;
	float ammoPipScale = 1.0f;
	int ammoPipRange = 10;
	/// OpenCNC (Allied Playtest-17 #5 & #12, GGC_RA3_OVERLAY_PIPS_TYPEICON_OLD: 0x0051EDC0 / 0x0051F1C0, E1 + E2)
	const Sage::Asset *containPip = nullptr;
	const Sage::Asset *containPipFrame = nullptr;
	const Sage::Asset *garrisonPipFrame = nullptr;
	const Sage::Asset *unitTypeIconBg = nullptr;
	float containPipScale = 0.6f;
	float garrisonPipScale = 0.6f;
	float unitTypeIconScale = 0.6f;
	/// OpenCNC (rules 4, E260 12-14, HEAL_ICON: R51-35 = 527900, its 51C6D0 / 51C6E0 / 51C6F0 / 51C720 read the settings' +0x30 / +0x34 /
	/// +0x58 / +0x5C, E2) HealUnitIconImageSequence's and RepairVehicleIconImageSequence's images (their ImageSequence's Image list, in
	/// order), HealingIconScale (a fraction), HealingIconDisplayTime (seconds)
	std::vector<const Sage::Asset *> healUnit, repairVehicle, repairStructure, powerStructure;
	float healingIconScale = 1.0f;
	float statusIconScale = 1.0f;
	float veterancyIconScale = 0.75f;
	float healingIconDisplayTime = 0.0f;
	struct FactionRankIcon
	{
		std::string faction;
		int rank = 0;
		const Sage::Asset *image = nullptr;
	};
	std::vector<FactionRankIcon> factionVeterancy;
	bool valid = false;							///< the asset is there
};
const OverlayIcons &overlayIcons();

/// a PackedTextureImage (or an OnDemandTextureImage): its texture and where in it (pixels: left, top, width, height); false:
/// none, or not one of them
bool packedImage(const Sage::Asset *image, const Sage::Asset *&texture, float rect[4]);
/// ... by name
bool packedImage(const char *image, const Sage::Asset *&texture, float rect[4]);

/// the device's drawer of a part of a texture over the scene, in window pixels (W3DDevice's RA3AptRender sets it; nullptr: none,
/// nothing is drawn): uv the texture's pixels (left, top, right, bottom), box the window's (x0, y0, x1, y1), its colour (ARGB)
/// times the texture's
typedef void (*OverlayDrawer)(const Sage::Asset *texture, const float uv[4], const float box[4], uint32_t argb);
extern OverlayDrawer overlayDrawer;

/// the rows Red Alert 3 draws under an object's health bar (5389D0's order, r47_result_D-cont 1.1, E2), as the local player
/// sees them: PRODUCTION (5282A0: its own or, watching, anyone's; one for each queue type it has, 0..6 in order, idle ones
/// empty), CARGO (528500: a miner's load of its DeliveryCapacity; an ore node's ore left of its MaximumGatheredValue, never
/// less than 5 %), AMMO (528680: its own; each weapon of RETURN_TO_BASE reload: a bar of its clip when the clip is larger
/// than AmmoPipRange, else pips)
struct BarRow
{
	enum Kind { PRODUCTION, CARGO, AMMO_BAR, AMMO_PIPS, UNPACK };
	Kind kind = PRODUCTION;
	int queue = -1;				///< PRODUCTION: its queue type (0 MAIN_STRUCTURE .. 6 WATERCRAFT)
	float ratio = 0;			///< how full (0..1)
	int clip = 0, left = 0;		///< AMMO_*: the clip's size, the shots in it
};
void overheadRows(const Object *o, std::vector<BarRow> &out);
/// the names of the queue types (0..6: "MAIN_STRUCTURE" .. "WATERCRAFT"), nullptr outside them
const char *queueTypeName(int queue);

/// (R47D-10; B207C0 -> AEF420, E2) an ore node's ore left and its MaximumGatheredValue, in money (what the selection panel shows,
/// "left / max", "(Depleted)" at 0); false: not an ore node
bool oreLeft(const Object *o, int &left, int &maximum);
/// a miner's load and its DeliveryCapacity, in money; false: not a miner
bool minerLoad(const Object *o, int &load, int &capacity);
/// (R47D-11; B20DD0 -> B20C90, E2) the selection panel's ammo (SetAmmo): the first RETURN_TO_BASE weapon of the local player's
/// object, its clip and the shots in it; false: none
bool panelAmmo(const Object *o, int &clip, int &left);

/// OpenCNC (E231 12-12, UI-4: the playtest 12-09 issue 36; R471-A5 / r47_result_D-cont 1.1, E1: 52EA60 makes the health bar as wide as
/// the object's HealthBarTemplate's Length (Drawable +0x2C0, filled when the map opens: 7E3EA0 / 5223B0) times the interface's scale,
/// 5 high, centred over the object) the object's HealthBarTemplate Length: its GameObject's HealthBar, else the first ObjectMapping of
/// HealthBarSettings whose filter takes it (the first that does: E260 12-14, the 51st round's R51-54 = R51E-3, 5223B0 returns at 522423 the
/// first ObjectMapping whose filter takes the template, made once a template when the map opens (7E3EA0), E2: E231-BAR-MAPPING made
/// final; the data lists the walls and base defences under Medium
/// though they are STRUCTUREs too), else its DefaultHealthBar. 0: none (no HealthBarSettings), or GGC_RA3_HEALTHBAR_TEMPLATE_OLD=1
int healthBarLength(const Object *o);
/// ... in window pixels: the Length times the interface's scale (OpenCNC, rules 4, E260 12-14, HEALTHBAR_SCALE: 51A3B0's, interfaceScale,
/// R51-54 = R51E-3, E2; GGC_RA3_HEALTHBAR_SCALE_OLD=1 (and rules 2 / 3): the HUD's, min(width / 1365, height / 768), as before (E231's
/// STAND-IN)).
/// 0: none (the caller keeps its own)
float healthBarWidth(const Object *o);
/// OpenCNC (rules 4, E260 12-14, the fourth cycle's no. 10: R51-54 = R51E-3, 51A3B0's 51A3DF-51A3FE: 768 x width < 1024 x height ? width /
/// 1024 : height / 768, the display's size, E2; 1920 x 1080: 1.406, the user's shots, E3) the interface's scale (1 without a display)
float interfaceScale();
/// (E231 12-12, UI-4: issue 3, the user's Q3 building / Q3 building 2 and Q4.mp4, E3) whether the object, under the mouse with no
/// order's cursor, is outlined white (OUTLINE_HOVER): one's own selectable object (as before) and, unless
/// GGC_RA3_OUTLINE_NEUTRAL_OLD=1, a selectable one neutral to the local player (a civilian building, a tech building, an ore node);
/// an enemy's not (E0)
bool hoverOutlined(const Object *o);
/// (E231 12-12, UI-4: issue 4, Q4.mp4 E3) the selection flash as Red Alert 3 draws it: the colour to multiply the drawable's by (one
/// plus it): the envelope Drawable::flashAsSelected plays (its peak: white saturated by SelectionFlashSaturationFactor, 0.25 at the
/// data's 0.5, E2) shaped as Q4 shows it (STAND-IN: P x clamp(2 (c / P - 0.25), 0, 1): about 0.13 s at the peak, 0.13 s back). False:
/// none now, or GGC_RA3_SELECT_FLASH_OLD=1
/// (E260 12-14, the 51st round's: R51-54 = R51E-1 / -2, 532A60 calls 52E680 for every selected drawable whatever its owner (532AB4-532AB8)
/// and 529450(peak, 0, 4, 1) is attack 0, decay 4, sustain 1 as flashAsSelected's play(colour, 0, 4), E2: whom it flashes and its envelope
/// made final (E231-FLASH-SHAPE's first half); how bright the peak 1 + F looks (the shader's multiply or add, the envelope's clock) still
/// E0: the shape above stays a STAND-IN)
bool selectionFlash(const Drawable *d, float out[3]);

/// OpenCNC (Allied Playtest-17 #5, #6, #12, GGC_RA3_OVERLAY_PIPS_TYPEICON_OLD: 0x0051EDC0 / 0x0051F1C0 / 0x00AAAF20, E1 + E2)
bool overlayPipsTypeIconOn();
bool unitTypeIconOf(const Object *o, const Sage::Asset *&outImage, float &outOffX, float &outOffY);
struct ContainPipSlot
{
	bool occupied = false;
	const Sage::Asset *icon = nullptr;
	float offX = 0.0f, offY = 0.0f;
};
bool containPipsOf(const Object *o, bool &outIsGarrison, std::vector<ContainPipSlot> &outSlots);
/// CC3 1.9 0x005DF693 / 0x0047CA3B / 0x0046FAC8: GameObject HealthBoxScale (+868), HealthBoxHeightOffset (+872), and faction rank icon
void cc3HealthBoxParams(const ThingTemplate *what, float &outScale, float &outHeightOffset);
const Sage::Asset *cc3VeterancyIcon(const char *side, int rank);
}
