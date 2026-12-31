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
// RA3Scripts.h -- Red Alert 3 map chunk loaders, library map script merger,
// and symbolic WorldBuilder script condition/action engine (Phases T1-T3).
// ---------------------------------------------------------------------------

#pragma once

#include <memory>
#include "Common/AsciiString.h"
#include "Common/GameType.h"

#include <vector>

class DataChunkInput;
struct DataChunkInfo;
class Object;
class Player;
class RA3AIPlayer;
class RA3UpgradeTemplate;
class RA3ScriptAction;
class RA3ScriptCondition;
class Snapshot;
class Team;
class TeamPrototype;
class ThingTemplate;

namespace RA3Scripts
{
/// the map's scripts alone say who has won: a mission. Uprising's skirmishes and challenges have maps with scripts too, there
/// the players can also be eliminated (0x57E7C0)
Bool decideVictoryAlone();
/// 0x853FD0: the player may not make it (as ALLOW_DISALLOW_ONE_BUILDING)
void disallowBuilding(const Player *player, const char *name);

struct NamedCamera
{
	AsciiString name;
	Coord3D lookAt;
	Real pitch = 1.0f;			///< of the default pitch
	Real roll = 0.0f;
	Real yaw = 0.0f;
	Real zoom = 1.0f;
	Real fovRadians = 0.0f;		///< 50 degrees in every official map, the view's own
	Real height = 0.0f;
};

/// Special power availability states set by PLAYER_SPECIAL_POWER_AVAILABILITY
enum PowerAvailability
{
	POWER_AVAIL_AVAILABLE = 0,
	POWER_AVAIL_DISABLED = 1,
	POWER_AVAIL_HIDDEN = 2,
};

/// Reset runtime script execution state (called on ScriptEngine::reset / game exit)
void reset();

/// Begin a new logical map load (clears map-level cameras, library lists, borders)
void beginLogicalMapLoad();

/// Finish logical map load (recursively merges LibraryMapLists into TheSidesList)
void finishLogicalMapLoad();

/// RA3 .map chunk parsers (registered by WorldHeightMap in logicalDataOnly mode)
Bool ParseTopLevelPlayerScriptsChunk(DataChunkInput &file, DataChunkInfo *info, void *userData);
Bool ParseLibraryMapListsChunk(DataChunkInput &file, DataChunkInfo *info, void *userData);
Bool ParseMissionObjectivesChunk(DataChunkInput &file, DataChunkInfo *info, void *userData);
Bool ParseMissionHotSpotsChunk(DataChunkInput &file, DataChunkInfo *info, void *userData);
Bool ParseNamedCamerasChunk(DataChunkInput &file, DataChunkInfo *info, void *userData);

/// Multi-border support (HeightMapData v6 sub-rectangles in heightmap cells)
void setMapBorders(const std::vector<IRegion2D> &borders);
void switchMapBorder(Int borderIndex);
Bool radarWaits();			///< the border has changed, the radar shows what it was till its cover is shut
void remakeRadar();		///< the radar of what is played in now, at once
void updateRadarWaits();	///< (each of the client's frames)
Int activeMapBorderIndex();
Bool activeMapBorderWorldRegion(Region3D &out);
/// the map's borders are areas anywhere on it, and MAP_SWITCH_BORDER changes the one that is played in (CSE_RA3_MAP_BORDER_OLD)
Bool mapBordersOn();
Bool placeMapArea(Region3D &extent, Bool all);
/// a border by its number; FALSE: there is none
Bool mapBorderWorldRegion(Int index, Region3D &out);
/// (0x5C61A0) all of them together, empty ones too; FALSE: the map has none
Bool mapBordersSpan(Region3D &out);

/// Named cameras (NamedCameras v2)
const NamedCamera *findNamedCamera(const AsciiString &name);

/// Human impassable area & camera scroll lock checks (HUMAN_IMPASSABLE_AREA, LOCK_CAMERA_SCROLL)
Bool isPositionHumanImpassable(const Coord3D &pos);
Bool isCameraScrollLocked();
Bool isCameraLocked();		///< (LOCK_CAMERA)

/// (Uprising) TOGGLE_LOCK_CURRENT_SELECTION: the player's selection stays as it is; only scripts change it
Bool isSelectionLocked();
/// (Uprising) TOGGLE_RADAR_UI: the upper sidebar (the radar, the build bar) faded out
Bool isUpperSidebarHidden();

/// Scripted shader outline on speaking/highlighted objects (NAMED_OUTLINE: RA3Render::OutlineBits 0x40/0x80/0xC0)
unsigned scriptOutlineOf(const Object *obj);

/// Per-player script tech/build/upgrade/power restrictions (ALLOW_DISALLOW_ONE_BUILDING, ALLOW_DISALLOW_ONE_UPGRADE, PLAYER_SPECIAL_POWER_AVAILABILITY)
Bool isBuildingAllowedForPlayer(const Player *player, const ThingTemplate *tmpl);
Bool isUpgradeAllowedForPlayer(const Player *player, const RA3UpgradeTemplate *upg);
Int specialPowerAvailabilityForPlayer(const Player *player, const char *powerName);

/// Collect all GameObject & UpgradeTemplate names referenced by loaded RA3 scripts (for RA3Game::prepareMap)
void collectReferencedAssets(std::vector<AsciiString> &outObjects, std::vector<AsciiString> &outUpgrades);

/// Whether the loaded map contains RA3 v4/v6/v3 symbolic scripts
Bool hasRA3Scripts();

/// Scripted victory/defeat state ("victory", "defeat", or nullptr while mission is active)
const char *scriptVictoryResult();

/// Per-newMap and per-frame RA3 script engine hooks (called from ScriptEngine::newMap / ScriptEngine::update)
void onNewMap();
void update();
/// the player scrolled the camera so far, turned it by so many radians, moved it up or down so far (0x5EC230, 0x5EC4E0, 0x5EC730)
enum CameraMove { CAMERA_SCROLLED, CAMERA_TURNED, CAMERA_RAISED, CAMERA_MOVES };
void noteCameraMoved(CameraMove how, Real amount);
/// after the teams' own updates: the sequential scripts (0x5AE550)
void updateSequences();
/// a unit of his is told to attack on its way (0x598E40 from 0x6F0290, 0x76EDD0, 0x76EE90): the script event 0, until the pass ends
void noteAttackMoveOrder(const Player *player);
/// he gave an order in waypoint mode (0x598E40 from 0x4EC460): the script event 1, until the pass ends
void noteWaypointOrder(const Player *player);
/// he has made a control group (0x598E40 from 0x845810): the script event 2, until the pass ends
void noteControlGroupMade(const Player *player);

/// What only Uprising has of the map scripts, for its maps (CSE_RAU_SCRIPTS_OLD=1: not)
Bool uprisingRules();
/// (0x57C2A0) a script's flag, if one of that name has been set (value is left as it is otherwise)
Bool getFlag( const char *name, Bool &value );
/// (Uprising) the map's lists of scripts put to TheSidesList's sides as they are now; mapSides: the names of the map's own, in
/// its order
void arrangeSideScripts(const std::vector<AsciiString> &mapSides);
/// (8562F0, 849AA0) the scripts of each side as it is now: a copy of those of the map's side with that number, and of the one of his own
/// name, whose scripts stand for the first ones' of the same names; -1: none
void copySideScripts(const std::vector<Int> &mapSide, const std::vector<Int> &ownSide);

/// Whether the teams' scripts are Red Alert 3's; Zero Hour's Team then asks the functions below instead of its own engine
Bool ownsTeamScripts();
/// (595690) a team is no more: what it still had to do, and the pointers to it
void forgetTeam(const Team &team);
/// (56F3C0) which way an object falls, when a script has said to what place
void turnToppling(const Object &object, Coord3D &direction);
/// a team's "on create", "on destroyed", "enemy sighted"... script (0x5ADDA0)
void runTeamScript(const AsciiString &scriptName, Team *team);
/// the same for no team; only on a map with Red Alert 3's scripts
void runNamedScript(const AsciiString &scriptName);
/// a team's generic scripts, every frame (0x842D90)
void updateGenericScripts(Team *team);
/// a team goes (0x84EAE0): the gates it needed open are told
void notifyTeamDestroyed(const Team *team);
/// whether a computer player may make a team (0x8432B0), and the actions of that script
Bool evaluateProductionCondition(const TeamPrototype *proto);
Bool productionConditionHasActions(const TeamPrototype *proto);
void runProductionActions(const TeamPrototype *proto, Team *team);
/// the upgrades and the rank a map's team wants for the units of its entry (0 and up)
void equipTeamUnit(Object *unit, const TeamPrototype *proto, Int entry);

/// how much of an income a player may keep under his money cap (PLAYER_SET_MONEY_CAP, else his own, 0: none; 0x8493A0)
UnsignedInt incomeUnderCap(Int playerIndex, UnsignedInt money, UnsignedInt income, UnsignedInt ownCap = 0);
/// REDALERT_DISABLE_THREAT_LEVEL_BONUS (0x585C40): the threat level gives this player's units nothing
Bool threatBonusDisabled(Int playerIndex);
/// *_ALLOW_AI_AUTOACQUIRE (717540): it may pick targets with the KindOf AUTO_ACQUIRABLE_BY_AI by itself
Bool mayAutoAcquire(const Object *obj);
/// (717F70) every player sees what it sees: the object status SHROUD_REVEAL_TO_ALL
Bool revealsToAll(const Object *obj);
/// PLAYER_KILL (0x84D4E0): a mission's computer player stays dead and loses his money
Bool killedForGood();
/// a script gives something to a player or a team right now: no capture (0x7AE280, not 0x7AEDB0): its orders go on, no score, no sale
Bool handingOver();
/// DISABLE_INPUT (0x584540, 0x8C34E0): the computers use no player powers while a scene runs
Bool computerPowersPaused();
/// the computer that takes this human player's orders (0x83B330); nullptr: he has none
RA3AIPlayer *coopPartnerOf(const Player *human);
/// the beacon he gave his partner an order with is gone (0x8A0940)
void forgetBeacon(const Player *human);
/// a line or a film of the scripts' is on: EVA waits for its end (0x539760)
Bool speaking();

/// gives an object a name, and with it the player colour the scripts gave the one that had it
void transferObjectName(const AsciiString &name, Object *to);

/// the scripts' part of a saved game
Snapshot *stateSnapshot();

/// Whether Phase 5 campaign script extensions are active (!CSE_RA3_CAMPAIGN_SCRIPTS_P5_OLD under RA3 rules 4)
Bool campaignScriptsP5On();

/// Lookup helpers shared with RA3AIPlayer (H_SCRIPTED_FLAG, T_NAMED_OBJECT)
Bool isScriptFlagSet(const char *flagName);
Object *findNamedObject(const char *objectName);

/// Event notifications from game logic / commands / UI
void notifySpecialPowerTriggered(Player *player, const AsciiString &powerName, ObjectID sourceID, const Coord3D *targetPos = nullptr);
void notifyObjectKilled(Object *victim, Object *killer);
void notifyObjectDamaged(Object *victim, Object *attacker);
void notifyObjectBuilt(Player *builderPlayer, Object *createdObj);
void notifyObjectReplaced(Object *oldObj, Object *newObj);
/// (7D8FA0, E1) what a spy left on it (753AA0: the model conditions 431 to 437, for as long as they had left) is on what it becomes, and the mission
/// objectives that point at it point at that (86B700 -> 4EA7D0)
void takeOverMarks(const Object *was, const Object *now);
/// (Uprising) what the event scripts of its maps wait for: an object was hit (0x7E1A60), is made and at its place (0x73B510:
/// a building though it still unpacks), has died (0x7E4F40). Nothing for the maps of the other games
void notifyObjectHit(Object *victim);
void notifyObjectReady(Object *obj);
void notifyObjectDied(Object *victim);
void notifyAudioPlayed(const AsciiString &eventName);
void notifyCoOpAIOrder(const AsciiString &order, ObjectID targetID, const Coord3D *targetPos);
void notifyHotSpotActivated(const AsciiString &id);

/// Scenario / test helpers for deterministic condition & action verification
void setHasRA3ScriptsForTest(Bool on);
Int getCounterValue(const char *counterName);
Bool evaluateConditionForTest(const RA3ScriptCondition *c);
void executeActionForTest(const RA3ScriptAction *a);
/// these actions one after the other, as a sequential script of that object
void runSequenceForTest(const Object *obj, std::unique_ptr<RA3ScriptAction> first);
void setSidePersonalityForTest(const char *playerName, const char *personality);
Bool evalDifficultyScriptForTest(Bool easy, Bool normal, Bool hard);

/// Audit summary of loaded scripts (sides, groups, scripts, conditions, actions, libraries, triggers, cameras)
void reportLoadedScripts();

/// Whether the scripts go by what was checked against the original (CSE_RA3_SCRIPT_OPS_OLD=1: not)
Bool checkedOpsOn();
/// CSE_RA3_SCRIPT_RECHECK_OLD=1: a few actions as they were before the second look at them
Bool recheckedOn();
/// CSE_RA3_SCRIPT_MOSTUSED_OLD=1: the most used of the actions and conditions as before they were looked at again
Bool mostUsedOn();
/// CSE_RA3_SCRIPT_SIDES_OLD=1: whom the scripts take for a player's allies and enemies, whose sound a team's is, and no TEAM_STOP_AND_DISBAND: as before
Bool sidesOn();
/// UNIT_ENABLE_HOUSE_COLOR (0x585950)
Bool showsHouseColor(const Object *obj);
/// a model condition the engine has no bit for, that UNIT_HAS_MODELCONDITION asks for (0x5940A0): for so many frames, 0 for good
void setBuildingState(const Object *obj, const char *condition, UnsignedInt frames);
void clearBuildingStates(const Object *obj);
/// whether the scripts let a sound of that name start (SOUND_DISABLE_TYPE, 0x518400)
Bool soundAllowed(const AsciiString &name);
/// how loud the scripts let a sound of that name be (AUDIO_FADE_VOLUME, 0x503980): 0 to 1
Real soundLevel(const AsciiString &name);
void updateSoundLevel(Real seconds);
/// TERRAIN_RENDER_DISABLE, in Uprising
Bool terrainHidden();
void makeAskedSave();						///< between two frames: the saved game a script asked for
Int counterOf(const std::string &key);		///< the scripts' counter (a timer's: its frames left), by the key they keep it under

// Guarded Kane's Wrath 1.02 Global Conquest strategic script helpers (CSE_KW_METAGAME_AI_SCRIPT_OLD)
std::string startMetagameTurnTimer(const AsciiString &rawName, Int turns);
void decrementTimerByKey(const std::string &key);
void setScopedCounterValue(const AsciiString &rawName, Int value);
Object *resolveScopedUnit(const AsciiString &rawName);
Team *resolveScopedTeam(const AsciiString &rawTeamName);
Bool isPointInScopedTriggerArea(const Coord3D &pos, const AsciiString &areaName);
Bool objectMatchesScriptKindOf(const Object *obj, const AsciiString &kindOfName);

} // namespace RA3Scripts
