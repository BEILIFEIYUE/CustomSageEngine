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
//   * PlayerTemplate: Tiberian Twilight's factions, named the way the engine looks for them (FactionGDI...);
//   * Mouse and MouseCursor.
// The settings assets (UnitAISettings, AIData, CameraSettings, MultiplayerSettings, MultiplayerColor...) are
// Common/SageSettings', Red Alert 3's and Uprising's factions GameLogic/RA3PlayerTemplate's.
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
#include <map>
#include <string>
#include <vector>

namespace Sage
{

struct GameDataIni
{
	std::string playerTemplates;            ///< "PlayerTemplate ..." blocks
	unsigned startMoney = 0;                ///< what the factions start with; 0: they do not say
	/// (1.1.5) the camera of gamedata.ini (Command & Conquer 3, Kane's Wrath; the others have a CameraSettings asset:
	/// Common/SageSettings/SageCameraSettings.h). A value it has not got is -1 (the engine's stays)
	struct Camera
	{
		bool valid = false;
		float minHeight = 0, maxHeight = 0, pitch = 0, rawPitch = 0, yaw = 0, scrollAmountCutoff = 0, adjustSpeed = 0;
		float scrollSpeedScalar = 1.0f;             ///< +0xDC: DefaultCameraScrollSpeedScalar (ctor 1.0)
		float heightMapSmoothnessScalar = 1.0f;     ///< +0xE7C: DefaultCameraMapHeightSmoothnessScalar (ctor 1.0)
		float scrollPitchMultiplier = 0.15f;        ///< +0xB10: ScrollPitchMultiplier (ctor 0.15)
		float lockHeightDelta = 250.0f;             ///< +0xE6C: CameraLockHeightDelta (ctor 250.0, gamedata.ini 150.0)
		float terrainSampleRadiusForHeight = 0.0f;  ///< +0xE70: CameraTerrainSampleRadiusForHeight (ctor 0.0, gamedata.ini 1.0)
		float easeFactor = 0.2f;                    ///< +0xE78: CameraEaseFactor (ctor 0.2)
		float horizontalScrollSpeedFactor = 1.0f;   ///< +0xAFC: HorizontalScrollSpeedFactor (ctor 1.0, gamedata.ini 0.4)
		float verticalScrollSpeedFactor = 1.0f;     ///< +0xB00: VerticalScrollSpeedFactor (ctor 1.0, gamedata.ini 0.5)
		float screenEdgeScrollSpeedFactor = 1.0f;   ///< +0xB04: ScreenEdgeScrollSpeedFactor (ctor 1.0)
		float screenEdgeScrollRampTime = 0.3f;      ///< +0xB08: ScreenEdgeScrollRampTime (ctor 0.3, gamedata.ini 0.25)
		float keyboardScrollSpeedFactor = 1.0f;     ///< +0xBF8: KeyboardScrollSpeedFactor (ctor 1.0)
		float keyboardCameraRotateSpeed = 0.1f;     ///< +0xD34: KeyboardCameraRotateSpeed (ctor 0.1, gamedata.ini 0.03)
		float shake[6] = {};                        ///< subtle, normal, strong, severe, cine extreme, cine insane
		float maxShakeIntensity = 0, maxShakeRange = 0;
	} camera;
	/// every number of the GameData block of their gamedata.ini by its name (50% is 50): Common/SageSettings/SageUnitAISettings.h
	std::map<std::string, float> gameData;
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
/// and data\ini\gamedata.ini, for the camera when the game has no CameraSettings asset (Command & Conquer 3, Kane's Wrath).
/// mouseIni: the text of its data\ini\mouse.ini when the game has no MouseCursor assets (Command & Conquer 3, Kane's Wrath)
void writeGameDataIni(AssetDatabase &db, const AssetFinder &find, GameDataIni &out, const std::string *playerTemplateIni = nullptr,
                      const std::string *gameDataIni = nullptr, const std::string *mouseIni = nullptr);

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
