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
// SageGameData.h -- Red Alert 3's global game data as the engine's INI blocks.
//
// In Red Alert 3 mode (no Zero Hour data) the engine still wants its global
// definitions; the ones Red Alert 3 has are written from its assets:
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
	/// as the resolution, as GlobalData::parseGameDataDefinition does)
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

void writeGameDataIni(AssetDatabase &db, const AssetFinder &find, GameDataIni &out);

} // namespace Sage
