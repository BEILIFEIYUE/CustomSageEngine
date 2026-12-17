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
// SageGameData.h -- a SAGE game's global game data as the engine's INI blocks.
//
// In Red Alert 3 mode (no Zero Hour data) the engine still wants its global
// definitions; the ones the game has are written from its assets, read by
// field name (the game's compiled layout, Common/SageXmlView.h). Red Alert 3:
//   * PlayerTemplate (system/playertemplates.xml): the playable factions
//     (Allies, Soviet, Japan) and the civilian and observer sides, named the
//     way the engine looks for them (FactionAllies, FactionCivilian,
//     FactionObserver...);
//   * MultiplayerColor and MultiplayerSettings (globaldata/), plus the
//     starting money of the factions as the skirmish money choice;
//   * CameraSettings (system/camerasettings.xml): the view's pitch, heights,
//     scrolling and shaking (values for GameData fields);
//   * AIData (skirmishai/aidata.xml, R5.7): the AI settings the engine has
//     too (guard chase time and scan rates, retaliation distances, the
//     skirmish AI's money and timing), as an AIData block.
// Command & Conquer 3 and Kane's Wrath have no PlayerTemplate assets: their
// factions are in data\ini\playertemplate.ini, an INI file of the engine's own
// format (FactionGDI, FactionNOD, FactionAlien...), which the caller reads and
// passes in; they have no secret protocols, CameraSettings, UnitAISettings,
// AIData or MouseCursor assets either (those parts are left out; 1.1.5: the
// camera is in the GameData block of their data\ini\gamedata.ini, which the
// caller passes in too). Their announcements are in data\ini\eva.ini
// (readEvaIni).
//
// Only the standard library is used (tools/sage/stream_test.cpp links it too).
// ---------------------------------------------------------------------------

#pragma once

#include "Common/SageAssetDatabase.h"

#include <functional>
#include <string>
#include <vector>

namespace Sage
{

struct GameDataIni
{
	std::string playerTemplates;            ///< "PlayerTemplate ..." blocks
	std::string multiplayer;                ///< "MultiplayerColor", "MultiplayerSettings", "MultiplayerStartingMoneyChoice" blocks
	std::string aiData;                     ///< an "AIData" block (loaded once TheAI is there)
	/// CameraSettings (not an INI block: a GameData block would also reset the user's preferences, such
	/// as the resolution, as GlobalData::parseGameDataDefinition does). From gamedata.ini (1.1.5), a value it has not
	/// got is -1 (the engine's stays)
	struct Camera
	{
		bool valid = false;
		float minHeight = 0, maxHeight = 0, pitch = 0, yaw = 0, scrollAmountCutoff = 0, adjustSpeed = 0;
		float shake[6] = {};                ///< subtle, normal, strong, severe, cine extreme, cine insane
		float maxShakeIntensity = 0, maxShakeRange = 0;
	} camera;
	/// (R6.2) UnitAISettings: how fast factories build at low power (MinLowEnergyProductionSpeed,
	/// MaxLowEnergyProductionSpeed, LowEnergyPenaltyModifier, as the engine's GameData) and what selling gives back
	struct UnitAI
	{
		bool valid = false;
		float minLowEnergyProductionSpeed = 0, maxLowEnergyProductionSpeed = 0, lowEnergyPenaltyModifier = 0;
		float sellPercentage = 0;           ///< a fraction (0.5: 50%)
		float skipMoveMinDistance = 10;     ///< (rules 4, F2) a move to a nearer goal is skipped (SDK default 10)
		float formationMoveClusterRange = 200;  ///< (rules 4, M3 commit D) a group move's clustering distance (SDK default 200)
		// (S-B = SM-04 W-3a; r29 C 29.4.2, E1: the parser 45C8B0, +140 / +144 / +148) the repeated-command filter's distances
		float aiIgnoreDuplicateMoveCommandDistance = 20;      ///< (SDK default 20)
		float humanIgnoreDuplicateMoveCommandDistance = 5;    ///< (SDK default 5; Red Alert 3's data 2.0)
		float considerHumanDuplicateMoveCommandDistance = 100; ///< (SDK default 100)
		float scatterDistance = 35.0f;                         ///< (EP1 0x0083C7F0 +136, SDK default 35.0)
		int attackMovementPersistFrames = 0;                   ///< (EP1 0x00811000 +140, EP1 default 2)
	} unitAI;
	std::vector<std::string> startingBuildings;   ///< GameObjects the factions start with
	/// (R6.7) the secret protocols: every PlayerTech as a "Science" block (named RA3_<PlayerTech>, the ones it needs first),
	/// the ranks of the first playable faction's TechRank as "Rank" blocks (the engine's ranks are the same for everyone)
	std::string sciences;
	std::string ranks;
	std::vector<std::string> spellBooks;          ///< GameObjects that hold the players' powers (SpellBookMP)
	/// (R10.1) the mouse: a "Mouse" block (how far a click may move: Red Alert 3's Mouse DragTolerance) and Red Alert 3's
	/// MouseCursors as the engine's "MouseCursor" blocks (Texture: the .ani file's name, the files are loose in Red Alert 3's
	/// Data\Cursors; Win32Mouse::initCursorResources)
	std::string mouse;
	std::vector<std::string> notes;
};

/// finds an asset by type name and instance id (name hash), for weak references
typedef std::function<const Asset *(const char *type, uint32_t instanceId)> AssetFinder;

/// playerTemplateIni: the text of the game's data\ini\playertemplate.ini (Command & Conquer 3, Kane's Wrath); nullptr:
/// the PlayerTemplate assets (Red Alert 3, Uprising). gameDataIni (1.1.5): the text of its data\ini\default\gamedata.ini
/// and data\ini\gamedata.ini, for the camera when the game has no CameraSettings asset (Command & Conquer 3, Kane's Wrath)
void writeGameDataIni(AssetDatabase &db, const AssetFinder &find, GameDataIni &out, const std::string *playerTemplateIni = nullptr,
                      const std::string *gameDataIni = nullptr);

/// (1.1.5) an INI file of the game's archives (Command & Conquer 3, Kane's Wrath keep theirs RefPack-compressed there):
/// false when there is none
bool readGameIni(FileSource &files, const char *path, std::string &text);

/// (1.1.5) an announcement as the engine gets it: Red Alert 3's, Uprising's and Tiberian Twilight's EvaEvent assets
/// (readEvaEvents), Command & Conquer 3's and Kane's Wrath's data\ini\eva.ini (readEvaIni: PredefinedEvaEvent,
/// NewEvaEvent; the values of data\ini\default\eva.ini's DefaultEvaEvent unless it sets them)
struct EvaEventData
{
	std::string name;
	bool predefined = false;
	int priority = 0;
	float timeBetween = 0, expiration = 0, quiet = 0, wait = 0;   ///< seconds
	std::vector<std::pair<std::string, std::string>> sideSounds;   ///< side (GDI, Nod, Allies...), its sound (an audio event)
	std::vector<std::string> blocks;   ///< OtherEvaEventsToBlock
};

/// the announcements of an eva.ini (its #defines replaced), each once (the last definition); defaults: the text of
/// default\eva.ini (may be empty)
std::vector<EvaEventData> readEvaIni(const std::string &defaults, const std::string &text, std::vector<std::string> *notes = nullptr);

/// the EvaEvent assets, by field name (Priority, TimeBetweenEvents, ExpirationTime, QuietTime, TimeToWaitBeforePlaying,
/// SideSound: {Sound, Side}, OtherEvaEventToBlock); a side is a PlayerTemplate (Red Alert 3, Uprising: its name) or a
/// FactionType (Tiberian Twilight: GDI, NOD, Alien; its FirstOccurrenceSound, said the first time instead, is left out),
/// in the order the database lists them
std::vector<EvaEventData> readEvaEvents(AssetDatabase &db, const AssetFinder &find, std::vector<std::string> *notes = nullptr);

} // namespace Sage
