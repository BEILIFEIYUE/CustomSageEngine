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
// RA3Game.h -- Red Alert 3 game objects in the engine (first steps).
//
//   -ra3game <RA3 folder> -ra3spawn <GameObject>[,<GameObject>...]
//       imports those RA3 game objects as engine objects (Common/SageObjectImport.h:
//       RA3 modules mapped onto engine modules, drawn by RA3ModelDraw) and gives one
//       of each to the local player when a game starts, next to its first unit.
//   -ra3skirmish <maps\name\name.map>
//       starts a skirmish on that map at once (local player against an idle easy AI).
//   -ra3test
//       scripted check of the spawned units: an enemy tank is placed out of range,
//       the units drive towards it and then attack it; positions, turret angle,
//       health and model conditions are logged to stderr ("[ra3game]").
//   -ra3scenario <file>
//       a test scenario: units to place for the local player and its enemy, orders,
//       reports and expectations at given logic frames (the format is described in
//       RA3Game.cpp; examples in tools/ra3/scenarios). Results are logged to stderr
//       ("[ra3scenario]"); tools/ra3/ra3crc.sh runs one twice and compares the CRCs.
// ---------------------------------------------------------------------------

#pragma once

#include <string>
#include <vector>

#include "Common/ModelState.h"

class AsciiString;
class Object;
class GameInfo;

namespace RA3Game
{
// --- (R11.1) the gap log ("[ra3gap]", CSE_RA3_GAP=1): where Red Alert 3's objects meet what the engine does not do,
// as a game goes. It only writes to the log (the logic is the same with it on: the CRCs do not change).
//   import     what the importer left out of an object's definition (its "left out" list): each item counted by the
//              objects made with it;
//   status     a Red Alert 3 status a check asked for that nothing set during the game (and that neither the engine's
//              own status of that name nor the engine's state stands for: RA3WeaponStatuses);
//   condition  a model condition the Red Alert 3 models' states need that no drawable had during the game; one the
//              engine does not have at all;
//   rule       a place where the engine went by Zero Hour's rule for a Red Alert 3 object (note()).
// The first of each is written as it happens ("[ra3gap] first ..."), the summary when the scenario quits or the game
// ends ("[ra3gap] <kind> ..."). tools/ra3/gapsum.py adds up the logs of many runs.
/// whether the gap log is on (CSE_RA3_GAP=1)
bool gapLogging();
/// the importer left these out of the definition of this engine template (and its own objects', "<name>: ..." items)
void gapTemplate(const std::string &templateName, const std::vector<std::string> &items);
/// an object of an imported template was made (RA3WeaponStatuses::onObjectCreated)
void gapObjectCreated(const Object *obj);
/// a Red Alert 3 status was asked for and is off (index: Sage::ObjectStatusNames' value)
void gapStatusChecked(int index, const Object *obj);
/// a Red Alert 3 status was set
void gapStatusSet(int index);
/// a Red Alert 3 model's state needs this model condition (where: the GameObject)
void gapConditionNeeded(int bit, const char *where);
/// a model condition of Red Alert 3's data the engine does not have
void gapConditionUnknown(const std::string &name);
/// a drawable's model conditions now (Drawable: whenever they change)
void gapConditionsSet(const ModelConditionFlags &flags);
/// the engine went by Zero Hour's rule here for a Red Alert 3 object (kind: "rule"; what: the rule; where: the
/// object or definition)
void gapNote(const char *kind, const char *what, const char *where);
/// the summary so far ("[ra3gap] ..." lines), then all of it is forgotten (when: why it is written now)
void gapReport(const char *when);

/// GameEngine::init, after the audio manager: Red Alert 3's AudioEvents and Multisounds become
/// engine audio events of the same name (names the engine already has are left alone)
void importAudio();
/// (R6.8 (2)) Red Alert 3's announcements (EvaEvent, MiscEvaEvents) for the announcer, once it is there (GameClient::init)
void importEva();
/// GameEngine::init, after the player templates: in Red Alert 3 mode (no Zero Hour data) its
/// factions, multiplayer colours and settings (Common/SageGameData.h)
void importGameData();
/// GameEngine::init, after TheAI: in Red Alert 3 mode its AIData (what importGameData read; R5.7)
void importAIData();
/// (R10.1) GameClient::init, after TheMouse read its INI: in Red Alert 3 mode the mouse's settings (how far a click may
/// move) and its cursors (what importGameData read)
void importMouse();
/// GameEngine::init, after the thing factory: import the -ra3spawn objects (and in Red Alert 3
/// mode the buildings the factions start with)
void importObjects();
/// Imports a single Red Alert 3 GameObject template on demand if not yet imported.
bool ensureObjectImported(const char *name);
/// GameEngine::init, after TheGameClient (its control bar holds the command sets): the command buttons and sets of
/// the objects imported before it (R6.3); all: again, every one (InGameUI::recreateControlBar made a new control bar)
void importCommands(bool all = false);
/// (E263 12-14, the tester's reports 2 and 3) what game.mode() tells the interface's scripts: "shell", "loading" or "game" as
/// the game logic has it, but "loading" too while a game is about to start (noteStartPending; CSE_RA3_START_PENDING_OLD=1:
/// not) and for the first drawn frames after a load (CSE_RA3_LOAD_HOLD_OLD=1: not). Not without graphics, not in a scenario
const char *uiMode();
/// (E263 12-14) a new game was asked for (MSG_NEW_GAME is on its way); afterClear: the game going on is cleared first
void noteStartPending(bool afterClear = false);
/// (E263 12-14) RA3UI::update, each drawn frame: the hold after a load counts them
void noteUiFrame();
/// (E263 12-14) the load screen is held over the game's first frames: the interface drops key and button presses
bool uiHold();
/// GameEngine::init, at the end: -ra3skirmish
void startSkirmish();
/// -ra3skirmish has started a mission's map (camp_, tutorial_) as a skirmish, for a test: its scripts decide it, as in the campaign
Bool isTestMission();
/// (rules 4, E131 12-01, SD-3 of claude_docs/seed_1130.md 4.2 (6)) GameLogic, right after Red Alert 3's start draws: an
/// original replay scenario's known start positions and colours ("starts:", "colors:"); one drawn otherwise is set to the
/// known one and logged ("[ra3original] ... drawn ..., the original's ...": STAND-IN, the stream has parted already)
void checkStartDraws(GameInfo *game);

/// (R7.7) a slot of a skirmish set up in the front end (GameClient/RA3GameAPI.h: game.startSkirmish)
struct SkirmishSlot
{
	int state = 1;					///< SlotState: SLOT_PLAYER (the local player: the first slot), an AI's, SLOT_CLOSED
	int faction = -1;				///< a player template's index (-1 random, -2 an observer)
	int color = -1;					///< a multiplayer colour's index (-1 random)
	int team = -1;					///< -1 none, 0..
	int position = -1;				///< a start position (0..), -1 random
	int handicap = 0;				///< 0, or -5 .. -100 by fives
	char difficulty[16] = {};		///< an AI's: Red Alert 3's difficulty ("easy", "medium", "hard", "brutal"; R8)
	char personality[64] = {};		///< an AI's: an AIPersonalityDefinition ("" the faction's own; R8)
};
/// starts a skirmish on a map (its map cache name, or its short name: "map_mp_2_feasel1") with these slots and starting
/// money, as the skirmish screen does (MSG_NEW_GAME); false and why if it cannot. challenge: the Commander's Challenge of
/// Uprising it is ("Scenario_08"; RA3Profile::scenarioCatalog), nullptr: none
bool startSkirmish(const char *map, unsigned money, const SkirmishSlot *slots, int count, AsciiString &why, const char *challenge = nullptr,
	bool randomCrates = false);
/// the Commander's Challenge that is played (0x4F8BA0 +24); "": none
const char *activeChallenge();
/// ... also once its game is no more
const char *lastChallenge();
/// the starting money a skirmish can have (MpGameRules' SkirmishStartCash, 0x8603B0), and what it has unless another is chosen
std::vector<Int> skirmishMoney(Int &byDefault);
void clearChallenge();
/// (R8) the difficulty and personality the front end chose for a slot's AI ("": none)
const char *skirmishAIDifficulty(int slot);
const char *skirmishAIPersonality(int slot);
void setSkirmishAIPersonalityForTest(int slot, const char *personality);
/// GameLogic::startNewGame, before the map is read: in Red Alert 3 mode the map's own assets
/// (streams) are loaded
void loadMapAssets(const AsciiString &mapName);
/// the map a saved game was played on (a loaded game reads its copy in the save folder, without what is beside the map); else mapName
AsciiString originalMap(const AsciiString &mapName);
/// GameLogic::startNewGame, right after the map is read: in Red Alert 3 mode the kinds of objects the
/// map places are imported, so that the map objects have templates
void prepareMap(const AsciiString &mapName);
/// (R7.7) a player of the last game, as the front end's statistics show it (fem_m_postgameRoundup)
struct PostGamePlayer
{
	int slot = -1;							///< its slot (0..; -1: none)
	std::string name;						///< UTF-8
	std::string side;						///< its faction's side ("Allies", "Soviet", "Japan")
	std::string faction;					///< its faction's name as shown (UTF-8)
	std::string templateName;				///< its PlayerTemplate ("FactionAllies")
	unsigned color = 0;						///< 0xRRGGBB
	int team = 0;							///< 1.. (0: none)
	bool local = false;
	bool human = false;
	bool won = false;						///< it (its alliance) won
	bool defeated = false;					///< it was out ...
	unsigned defeatedAt = 0;				///< ... at this logic frame
	unsigned sessionFrames = 0;				///< active frames for this player (defeatedAt when defeated, else match frames; 0x839A20)
	int outcome = 3;						///< 0: Victory, 1: Defeat, 2: Disconnected, 3: None (0x601B60)
	// what it did (its ScoreKeeper)
	int unitsBuilt = 0, unitsLost = 0, unitsKilled = 0;
	int structuresBuilt = 0, structuresLost = 0, structuresKilled = 0, structuresCaptured = 0;
	int structuresCapturedByEnemy = 0, structuresSold = 0, enemyStructuresInfiltrated = 0;
	int unitAbilitiesUsed = 0, commanderPowersUsed = 0;
	int valueOfUnitsKilled = 0, valueOfUnitsLost = 0;
	int superWeaponsBuilt = 0;
	int moneyEarned = 0, moneySpent = 0;
	std::vector<unsigned> superweaponFrames;	///< logic frames when SUPER_WEAPON structures finished (0x8513A0 +1368)
	/// over time (a sample every PostGame::every logic frames, the last when the game ended): its units and structures
	/// alive (those counted for the score), the money it had earned
	std::vector<int> units, structures, money;
};
/// (R7.7) how the last game went: recorded while it is played (from the players' score keepers, their objects and the
/// victory conditions: the logic is only read), kept after it until the next starts
struct PostGame
{
	bool recorded = false;					///< a game has been recorded ...
	bool over = false;						///< ... and it has ended
	std::string map;						///< its map's file
	unsigned frames = 0;					///< how long it went on (logic frames)
	unsigned every = 30;					///< the samples' interval (logic frames; doubled as a long game goes on)
	std::vector<unsigned> sampleFrames;		///< when each sample was taken (logic frames)
	std::vector<PostGamePlayer> players;	///< by slot
};
/// the last game's record (recorded: false before the first)
const PostGame &postGame();
/// GameLogic::update, every logic frame: spawning and the test script (R7.7: the game's record)
void update();
/// GameLogic: a game ended or was reset (R7.7: its record is kept)
void reset();
}
