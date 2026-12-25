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
// RA3Scripts.cpp -- Red Alert 3 map chunk loaders, library map script merger,
// and symbolic WorldBuilder script condition/action engine (Phases T1-T3).
// ---------------------------------------------------------------------------

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameLogic/RA3ScriptData.h"
#include "GameLogic/RA3Scripts.h"

#include "Common/PartitionSolver.h"
#include "Common/AudioHandleSpecialValues.h"
#include "Common/AudioAffect.h"
#include "Common/AudioEventRTS.h"
#include "Common/ActionManager.h"
#include "Common/BuildAssistant.h"
#include "Common/GameState.h"
#include "Common/DataChunk.h"
#include "Common/DisabledTypes.h"
#include "Common/Energy.h"
#include "Common/FileSystem.h"
#include "Common/GameAudio.h"
#include "Common/GlobalData.h"
#include "Common/KindOf.h"
#include "Common/LogicSwitch.h"
#include "Common/MapObject.h"
#include "Common/MapReaderWriterInfo.h"
#include "Common/ModelState.h"
#include "Common/Money.h"
#include "Common/NameKeyGenerator.h"
#include "Common/ObjectStatusTypes.h"
#include "Common/Player.h"
#include "Common/RA3Player.h"
#include "Common/PlayerList.h"
#include "Common/PlayerTemplate.h"
#include "Common/RA3CampaignData5.h"
#include "Common/RA3Game.h"
#include "Common/RA3GlobalSettings1C.h"
#include "Common/RA3Tutorial.h"
#include "Common/Radar.h"
#include "Common/RandomValue.h"
#include "Common/SageAssetManager.h"
#include "Common/SageAudio.h"
#include "Common/SageObjectImport.h"
#include "Common/Team.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/WellKnownKeys.h"
#include "Common/Xfer.h"
#include "GameClient/ControlBar.h"
#include "GameClient/Drawable.h"
#include "GameClient/Eva.h"
#include "GameClient/GameText.h"
#include "GameClient/InGameUI.h"
#include "GameClient/LookAtXlat.h"
#include "Common/LogicSwitch.h"
#include "GameClient/RA3AudioSettings4.h"
#include "GameClient/RA3Movie.h"
#include "GameClient/Display.h"
#include "GameClient/RA3DrawableExtension.h"
#include "GameClient/RA3GameAPI.h"
#include "GameClient/ClientInstance.h"
#include "GameClient/RA3Eva.h"
#include "Common/FramePacer.h"
#include "GameClient/RA3Music.h"
#include "GameClient/RA3UIData.h"
#include "GameClient/View.h"
#include "GameLogic/AI.h"
#include "GameLogic/RA3GroupOrders.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/ExperienceTracker.h"
#include "GameLogic/RA3ExperienceTracker.h"
#include "GameLogic/RA3LogicCommandSet.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/RA3OpenContain.h"
#include "GameLogic/Module/ProductionUpdate.h"
#include "GameLogic/Module/RA3OreNodeBehavior.h"
#include "GameLogic/Module/RA3ProductionUpdate.h"
#include "GameLogic/Module/RA3RunOffMapBehavior.h"
#include "GameLogic/Module/RA3SpecialDisguiseUpdate.h"
#include "GameLogic/Module/RA3SpecialPowerModule.h"
#include "GameLogic/Module/RA3StancesBehavior.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Module/StealthUpdate.h"
#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/RA3GarrisonContain.h"
#include "GameLogic/Module/RA3GateOpenAndCloseBehavior.h"
#include "GameLogic/Module/RA3StructureUnpackUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3PartitionManager.h"
#include "GameLogic/PolygonTrigger.h"
#include "GameLogic/RA3AIPlayer.h"
#include "GameLogic/RA3PlayerTech.h"
#include "GameLogic/RA3PlayerTechManager.h"
#include "GameLogic/RA3PlayerTemplate.h"
#include "GameLogic/RA3SpecialPowerTemplate.h"
#include "GameLogic/RA3Visibility.h"
#include "GameLogic/SageFsm.h"
#include "GameLogic/RA3UpgradeTemplate.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/SidesList.h"
#include "GameLogic/Squad.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

namespace RA3Scripts
{

namespace
{

enum { AT_END_NDX = 0x00FFFFFF };

std::string toLowerStr(const char *s)
{
	std::string out = s ? s : "";
	for (char &c : out)
		c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
	return out;
}

/// Normalizes flag, timer, counter, and script names (lowercased, optional leading '/' global qualifier stripped)
std::string normalizeScriptKey(const char *s)
{
	std::string out = toLowerStr(s);
	while (!out.empty() && out.front() == '/')
		out.erase(out.begin());
	return out;
}

std::string normalizeScriptKey(const AsciiString &s)
{
	return normalizeScriptKey(s.str());
}

std::string normalizeLibraryVfsPath(const AsciiString &rawPath)
{
	std::string p = toLowerStr(rawPath.str());
	for (char &c : p)
		if (c == '/')
			c = '\\';
	while (!p.empty() && p.front() == '\\')
		p.erase(p.begin());
	return p;
}

// ---- the switches of the corrections of 12-23 (proposed.txt); not set: as the original
Bool scriptSwitchOn(const char *oldSwitch)
{
	return !(oldSwitch && oldSwitch[0] == '1');
}
Bool scopeOn() { return scriptSwitchOn(GGC_LOGIC_ENV("GGC_RA3_SCRIPT_SCOPE_OLD")); }
Bool firstEvalOn() { return scriptSwitchOn(GGC_LOGIC_ENV("GGC_RA3_SCRIPT_FIRSTEVAL_OLD")); }
/// not set: the frame a script with a pause is asked first, and the team its conditions name, are settled as the map starts (0x57F610)
Bool preparedOn() { return Sage::isRedAlert3Family() && scriptSwitchOn(GGC_LOGIC_ENV("GGC_RA3_SCRIPT_PREPARE_OLD")); }
/// not set: flags, counters and timers down to the last detail (0x58B390, 0x58AF90, 0x58AEC0, 0x591820, 0x600A80)
Bool countersOn() { return Sage::isRedAlert3Family() && scopeOn() && scriptSwitchOn(GGC_LOGIC_ENV("GGC_RA3_SCRIPT_COUNTER_OLD")); }
Bool sequenceOn() { return scriptSwitchOn(GGC_LOGIC_ENV("GGC_RA3_SCRIPT_SEQ_OLD")); }
Bool disabledRuleOn() { return scriptSwitchOn(GGC_LOGIC_ENV("GGC_RA3_SCRIPT_DISABLED_OLD")); }
Int s_handingOver = 0;	///< inside handOver (RA3ScriptOps.inl)

Bool opsOn() { return scriptSwitchOn(GGC_LOGIC_ENV("GGC_RA3_SCRIPT_OPS_OLD")); }
/// what only Uprising's scripts have (the RAUScript*.inl), for its maps
Bool rauScriptsOn()
{
	return Sage::isUprisingData() && scriptSwitchOn(GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD")) && scriptSwitchOn(GGC_LOGIC_ENV("GGC_RAU_SCRIPTS_OLD"));
}
/// GGC_RA3_SCRIPT_NAMES_OLD=1: the names in the scripts as before 12-25 (RA3ScriptsOld.inl). Not: as they are written, with the player they belong
/// to (0x57FA80, 0x57F8E0, 0x573F90, 0x57FD70)
Bool exactNames() { return Sage::isRedAlert3Family() && opsOn() && scriptSwitchOn(GGC_LOGIC_ENV("GGC_RA3_SCRIPT_NAMES_OLD")); }
Bool teamScriptsOn() { return scriptSwitchOn(GGC_LOGIC_ENV("GGC_RA3_SCRIPT_TEAM_OLD")); }

/// GGC_RA3_SCRIPT_TRACE=1 (a diagnostic): says which scripts run, and every step of the sequential ones
void trace(const char *what, const std::string &owner, const AsciiString &name, Int step = -1)
{
	static const bool s_on = getenv("GGC_RA3_SCRIPT_TRACE") != nullptr;
	if (!s_on)
		return;
	fprintf(stderr, "[ra3script] f%u %s %s/%s", TheGameLogic ? TheGameLogic->getFrame() : 0u, what, owner.c_str(), name.str());
	if (step >= 0)
		fprintf(stderr, " #%d", step);
	fputc('\n', stderr);
}

/// A counter or a countdown timer: one table for both (0x58A820). A running one loses 1 a frame down to -1 (0x5AF510).
struct ScriptCounter
{
	Int value = 0;
	Bool running = FALSE;
	Bool seconds = FALSE;		///< set as a time in seconds (what is displayed of it)
	Int duration = 0;			///< GGC_RA3_SCRIPT_SCOPE_OLD=1 only: what RESTART_TIMER starts again
};

/// A script being executed one action at a time by an object or a team (SequentialScript, 0x56F160).
struct SequentialScript
{
	RA3Script *script = nullptr;
	ObjectID objectID = INVALID_ID;
	TeamID teamID = TEAM_ID_INVALID;
	std::string owner;			///< the player whose script it is: the scope of the names in it
	Int instruction = -1;
	Int timesToLoop = 0;		///< -1: for good
	Int framesToWait = -1;
	Bool dontAdvance = FALSE;

	Bool sameTarget(const SequentialScript &o) const
	{
		return (objectID != INVALID_ID && objectID == o.objectID) || (teamID != TEAM_ID_INVALID && teamID == o.teamID);
	}
};
typedef std::vector<SequentialScript> SequentialChain;	///< what one object or team has to do, one script after the other

/// A team's generic script (0x842D90): still to be tried, and when next.
struct TeamHook
{
	Bool attempt = TRUE;
	UnsignedInt nextFrame = 0;
};
/// A team prototype's copy of one of its generic scripts (0x840250) or of its production condition (0x8432B0).
struct ProtoScript
{
	RA3Script *script = nullptr;
	std::string owner;
	Bool active = FALSE;
	Bool looked = FALSE;		///< looked for already
	Bool alwaysFalse = FALSE;
	UnsignedInt nextFrame = 0;
};
struct ProtoScripts
{
	Bool retrieved = FALSE;
	ProtoScript generic[MAX_GENERIC_SCRIPTS];
	ProtoScript production;
};

/// A use of a special power, until a condition asks for it (0x593E40).
struct PowerUse
{
	std::string power;
	ObjectID source = INVALID_ID;
	Bool hasTarget = FALSE;
	Coord3D target = {0.0f, 0.0f, 0.0f};
};

enum CameraAreaState { CAMERA_AREA_WAITS = 1, CAMERA_AREA_ENTERED = 2 };

struct LibraryListsBuffer
{
	std::vector<std::vector<AsciiString> > perSide;
};

struct KillRecordRule
{
	Int killerPlayerIndex = -1;
	Int victimPlayerIndex = -1;
	std::string killerTemplateNorm;
	std::string victimTemplateNorm;
	Int count = 0;
};

struct ActiveSeqRun
{
	RA3Script *script = nullptr;
	Player *sidePlayer = nullptr;
	AsciiString unitName;
	Team *team = nullptr;
	const RA3ScriptAction *nextAction = nullptr;
	enum WaitKind
	{
		WAIT_NONE = 0,
		WAIT_EXIT_CONTAINER,
		WAIT_MOVE_FINISH,
		WAIT_WAYPOINT_PATH,
		WAIT_IDLE_FRAMES,
		WAIT_ABILITY_FINISH,
	};
	WaitKind waitKind = WAIT_NONE;
	Coord3D waitGoal = {0.0f, 0.0f, 0.0f};
	UnsignedInt waitStartedFrame = 0;
	UnsignedInt waitIdleFrames = 0;
};

struct ActiveWaypointFollow
{
	Coord3D finalPos = {0.0f, 0.0f, 0.0f};
	UnsignedInt startedFrame = 0;
};

struct NamedShroudReveal
{
	Real x = 0.0f;
	Real y = 0.0f;
	Real radius = 0.0f;
	PlayerMaskType playerMask = 0;
	AsciiString area;		///< MAP_REVEAL_PERMANENTLY_IN_TRIGGER: the area itself, and no circle
};

struct MapScriptState
{
	// Map-load state (cleared on beginLogicalMapLoad)
	std::vector<NamedCamera> namedCameras;
	LibraryListsBuffer libraryLists;
	std::vector<IRegion2D> borders;
	Int activeBorder = 0;
	Bool hasRA3 = FALSE;
	unsigned librariesMerged = 0;
	unsigned libraryScriptsMerged = 0;
	unsigned libraryScriptsOverridden = 0;
	std::vector<std::unique_ptr<RA3ScriptList> > sideScripts;	///< by the map's players; SidesInfo's list is Zero Hour's

	// Runtime script execution state (cleared on reset / onNewMap)
	Player *currentSidePlayer = nullptr;
	std::string scope;			///< the player whose script runs: the owner of a name without a '/' (+97632)
	Team *callingTeam = nullptr;		///< the team a script was called for (+97636)
	TeamID conditionTeam = TEAM_ID_INVALID;		///< the team a sequential script runs on (+97644)
	ObjectID conditionObject = INVALID_ID;		///< the object a sequential script runs on (+97648)
	ObjectID callingObject = INVALID_ID;		///< the object a script was called for (+97640); only Uprising sets it
	ObjectID lastCreated = INVALID_ID;			///< (Uprising) the last unit a script made, until its list of scripts ends (0x57C550)
	std::map<std::string, AsciiString> areaRefs;	///< (Uprising) SET_AREA_REFERENCE: normalized name -> area
	std::vector<SequentialChain> sequences;
	std::map<TeamID, std::vector<TeamHook> > teamHooks;
	std::map<TeamID, std::set<ObjectID> > teamGates;	///< the gates a team needs open (its +1240)
	std::map<TeamPrototypeID, ProtoScripts> protoScripts;
	Bool cameraScrollLocked = FALSE;
	Bool selectionLocked = FALSE;				///< (Uprising) isSelectionLocked
	Bool upperSidebarHidden = FALSE;			///< (Uprising) isUpperSidebarHidden
	std::set<std::string> activeImpassableAreas;
	AsciiString saveAsked;			///< the label of the saved game the scripts want made now
	Bool closeAreasAgain = FALSE;		///< (a loaded game) the pathfinder does not know them yet
	std::map<std::string, NamedShroudReveal> namedReveals;

	std::map<std::string, bool> flags;
	std::map<std::string, ScriptCounter> counters;		// counterKey -> counters and countdown timers
	struct Speech		///< a line or a film the scripts want, in EVA's queue (Eva +140, 0x53C500)
	{
		AsciiString name;
		AsciiString subtitle;
		Real subtitleSeconds = 0.0f;
		Bool movie = FALSE;
	};
	std::vector<Speech> speeches;			///< waiting, the first comes next
	Speech speech;							///< the one that runs now (no name: none)
	UnsignedInt speechStart = 0;
	UnsignedInt speechHandle = 0;			///< its sound (not saved)
	Bool speechHeard = FALSE;				///< its sound was playing once (not saved)
	std::map<std::string, UnsignedInt> audioEndFrames;	// normalized audio event -> completion frame
	std::map<std::string, ObjectID> unitRefs;			///< referenceKey -> object (GGC_RA3_SCRIPT_NAMES_OLD=1: normalized name)
	std::map<std::string, ObjectID> aliases;			///< the references' names of objects that have none (0x595280)
	std::map<std::string, UnsignedInt> teamRefs;		///< SET_TEAM_REFERENCE: owner, new line, name -> team (its +93468)
	std::map<std::pair<UnsignedInt, Int>, UnsignedInt> teamPlaces;		///< (a map's team, its place of 32) -> the team there (+1036)
	Bool oldReferences = FALSE;							///< of a game saved before 12-25: by normalized names
	std::map<std::string, std::set<std::string> > objectLists; // normalized _OBJECT LIST_* -> normalized template names

	std::set<std::pair<ObjectID, std::string> > unitWasInsideArea;
	std::set<std::pair<ObjectID, std::string> > unitExitedArea;

	std::map<std::pair<ObjectID, std::string>, ActiveWaypointFollow> activePaths;
	std::set<std::pair<ObjectID, std::string> > completedPaths;

	bool hasLastCam = false;
	Coord3D lastCamPos = {0.0f, 0.0f, 0.0f};
	Real lastCamAngle = 0.0f;
	Real lastCamHeight = 0.0f;
	Real lastCamZoom = 1.0f;
	struct CameraWay		///< (0x4F23E0) what the view told of the way it went
	{
		Real told = 0.0f;
		Real wanted = 0.0f;
		Bool waiting = FALSE;
	};
	CameraWay cameraWays[3];				///< scrolled, turned, its height
	Real cumScrollDist = 0.0f;
	Real cumRotateDeg = 0.0f;
	Real cumZoomDist = 0.0f;
	std::map<const RA3ScriptCondition *, Real> condCamBaseline;

	std::map<Int, std::set<std::string> > triggeredPowers;
	std::map<std::pair<Int, ObjectID>, std::set<std::string> > triggeredPowersFromUnit;
	std::map<Int, std::set<std::string> > lostObjectTypes;
	std::vector<KillRecordRule> killRules;

	std::map<ObjectID, std::set<std::string> > customObjectStatuses;
	std::map<ObjectID, std::set<std::string> > customModelConditions;
	std::map<ObjectID, UnsignedInt> customModelConditionExpirations;
	std::map<ObjectID, unsigned> scriptOutlines;
	std::map<ObjectID, UnsignedInt> scriptFlashUntil;
	std::set<ObjectID> unpowered;		///< the scripts turned their power off (UNIT_AFFECT_OBJECT_PANEL_FLAGS)
	struct Flash { Int left; Color color; };
	std::map<ObjectID, Flash> scriptFlashes;		///< (GGC_RA3_SCRIPT_OPS_OLD=1: scriptFlashUntil) a look only, not saved
	std::map<ObjectID, std::pair<Coord3D, UnsignedInt> > lastScriptMoveGoals;

	std::map<Int, std::set<std::string> > disallowedBuildings;
	std::map<Int, std::set<std::string> > disallowedUpgrades;
	std::map<Int, std::map<std::string, Int> > specialPowerAvail;
	std::map<Int, Int> maxPlayerPowerPoints;
	std::map<Int, Int> activeAIBeacons;

	std::set<Int> aiMakeBasePlayers;
	std::string coopOrder;
	Bool coopHasPos = FALSE;
	Coord3D coopOrderPos = {0.0f, 0.0f, 0.0f};
	ObjectID coopOrderTargetID = INVALID_ID;
	Bool coopHotSpotActive = FALSE;
	Coord3D coopHotSpotPos = {0.0f, 0.0f, 0.0f};
	UnsignedInt nextCoOpDispatchFrame = 0;
	UnsignedInt nextCoOpFallbackSpawnFrame = 0;
	const ThingTemplate *coopAllowedUnit = nullptr;
	std::map<ObjectID, AsciiString> activeTeamAttacks;
	UnsignedInt nextTeamAttackUpdateFrame = 0;

	std::string scriptResult;		// "victory" or "defeat"
	UnsignedInt pendingExitFrame = 0;
	Bool exitTriggered = FALSE;
	std::set<ObjectID> autoAcquireUnits;	///< who may pick AUTO_ACQUIRABLE_BY_AI targets by himself (Object +0x4DD)
	std::set<Int> autoAcquirePlayers;		///< all of these players' units too (+0x109)
	Bool computerPowersPaused = FALSE;		///< while a scene has the input off
	Bool scriptsStopped = FALSE;		///< the end of a lost mission: the scripts and their timers stand still
	std::set<const Team *> populatedTeams;

	std::vector<ActiveSeqRun> activeSeqRuns;

	// Phase 5 campaign script runtime state (GGC_RA3_CAMPAIGN_SCRIPTS_P5_OLD)
	AsciiString currentSeqUnitName;
	Team *currentSeqTeam = nullptr;
	std::map<Int, Int> playerBasePower;
	std::map<Int, Int> playerMoneyCap;
	std::set<Int> threatBonusDisabledPlayers;
	std::map<Int, std::set<std::string> > builtTypesByPlayer;
	std::map<Int, std::map<std::string, Int> > builtCountsByPlayer;
	std::map<ObjectID, std::set<Int> > unitAttackedByPlayers;
	std::map<ObjectID, std::set<std::string> > unitAttackedByTypes;
	std::map<Int, std::set<Int> > playerAttackedByPlayers;
	std::set<ObjectID> attackedUnits;
	std::map<Int, std::set<std::string> > killedNamedUnitsByPlayer;
	std::map<Int, std::map<std::string, Int> > killedTypesByPlayer;
	std::map<std::string, std::map<std::string, Int> > killedTypesByNamedUnit;
	std::map<std::string, std::set<std::string> > namedDestroyedByTypes;
	std::map<std::pair<Int, Int>, Int> destroyedBuildingsByPlayerPair;
	std::map<Int, std::vector<std::pair<std::string, Coord3D> > > triggeredPowersAtPos;
	std::set<const TeamPrototype *> createdTeamProtos;
	std::set<std::pair<const Team *, std::string> > teamWasInsideArea;
	std::set<std::pair<const Team *, std::string> > teamEnteredArea;
	std::set<std::string> disabledSoundEvents;
	std::map<ObjectID, std::map<std::string, UnsignedInt> > buildingStates;	///< until when, 0 for good
	std::set<ObjectID> noHouseColor;		///< (drawable +317, 0x51AD20)
	/// (the audio manager's 0x4FE560) AUDIO_FADE_VOLUME: times in seconds
	struct VolumeFade
	{
		Real level = 1.0f, from = 1.0f, to = 1.0f, in = 0.0f, hold = 0.0f, out = 0.0f, at = 0.0f;
		Bool running = FALSE;
	};
	VolumeFade volumeFade;
	std::set<std::string> soundsNotFaded;	///< AUDIO_MAKE_SOUND_IMMUNE_TO_FADE
	Bool terrainHidden = FALSE;				///< (the terrain's +0x1434) TERRAIN_RENDER_DISABLE
	Bool clientFrozen = FALSE;				///< (+0x182E8) what is seen stands still, the logic goes on
	std::map<Int, std::map<Int, Int> > aiEnemyPriorities;
	std::map<Int, std::string> aiPrioritySchemes;
	std::set<Int> coopAllowedPlayers;
	std::map<Int, Int> coopPartners;			///< a human player's co-commander, by index (his player's +148)
	std::map<Int, UnsignedInt> nextPartnerLook;	///< (+152)
	std::set<Int> skirmishAIActivePlayers;
	std::map<Int, std::string> testPlayerPersonalities;
	std::map<Int, UnsignedInt> scriptEvents;		///< PLAYER_TRIGGERED_SCRIPT_EVENT: a player's, since the last pass (0x598E40)
	std::map<const RA3ScriptCondition *, UnsignedInt> powerLooks;	///< SKIRMISH_SPECIAL_POWER_READY: when it looks again (0x588100)
	Int subroutineDepth = 0;

	// named objects, looked up again when objects were created or names given since (0x5954C0)
	std::unordered_map<std::string, ObjectID> nameIndex;
	ObjectID nameIndexCounter = INVALID_ID;
	std::set<std::string> namesSeen;		///< the names objects had (+97652): NAMED_DESTROYED needs that there was one

	std::map<Int, std::vector<PowerUse> > powerUses;		///< by player
	std::map<std::pair<Int, std::string>, Int> lastTypeCounts;	///< PLAYER_LOST_OBJECT_TYPE: player and type
	std::map<std::string, Int> cameraAreas;		///< CameraAreaState by area
	UnsignedInt nameIndexFrame = 0;

	std::set<std::string> loggedUnknownConditions;
	std::set<std::string> loggedUnknownActions;
};

MapScriptState &state()
{
	static MapScriptState s;
	return s;
}

void clearRuntimeState(MapScriptState &st)
{
	st.activeBorder = 0;
	st.currentSidePlayer = nullptr;
	st.scope.clear();
	st.callingTeam = nullptr;
	st.conditionTeam = TEAM_ID_INVALID;
	st.conditionObject = INVALID_ID;
	st.callingObject = INVALID_ID;
	st.lastCreated = INVALID_ID;
	st.areaRefs.clear();
	st.sequences.clear();
	st.teamHooks.clear();
	st.teamGates.clear();
	st.protoScripts.clear();
	st.nameIndexCounter = INVALID_ID;
	st.nameIndex.clear();
	st.namesSeen.clear();
	st.powerUses.clear();
	st.lastTypeCounts.clear();
	st.cameraAreas.clear();
	st.cameraScrollLocked = FALSE;
	st.selectionLocked = FALSE;
	st.upperSidebarHidden = FALSE;
	st.activeImpassableAreas.clear();
	st.closeAreasAgain = FALSE;
	st.saveAsked.clear();
	st.namedReveals.clear();
	st.flags.clear();
	st.counters.clear();
	st.audioEndFrames.clear();
	st.speeches.clear();
	st.speech = MapScriptState::Speech();
	st.speechStart = 0;
	st.speechHandle = 0;
	st.speechHeard = FALSE;
	st.unitRefs.clear();
	st.aliases.clear();
	st.teamRefs.clear();
	st.teamPlaces.clear();
	st.oldReferences = FALSE;
	st.objectLists.clear();
	st.unitWasInsideArea.clear();
	st.unitExitedArea.clear();
	st.activePaths.clear();
	st.completedPaths.clear();
	st.hasLastCam = false;
	for (MapScriptState::CameraWay &way : st.cameraWays)
		way = MapScriptState::CameraWay();
	st.cumScrollDist = 0.0f;
	st.cumRotateDeg = 0.0f;
	st.cumZoomDist = 0.0f;
	st.condCamBaseline.clear();
	st.triggeredPowers.clear();
	st.triggeredPowersFromUnit.clear();
	st.lostObjectTypes.clear();
	st.killRules.clear();
	st.customObjectStatuses.clear();
	st.customModelConditions.clear();
	st.customModelConditionExpirations.clear();
	st.scriptOutlines.clear();
	st.scriptFlashUntil.clear();
	st.scriptFlashes.clear();
	st.unpowered.clear();
	st.lastScriptMoveGoals.clear();
	st.disallowedBuildings.clear();
	st.disallowedUpgrades.clear();
	st.specialPowerAvail.clear();
	st.maxPlayerPowerPoints.clear();
	st.activeAIBeacons.clear();
	st.aiMakeBasePlayers.clear();
	st.coopOrder.clear();
	st.coopHasPos = FALSE;
	st.coopOrderTargetID = INVALID_ID;
	st.coopHotSpotActive = FALSE;
	st.nextCoOpDispatchFrame = 0;
	st.nextCoOpFallbackSpawnFrame = 0;
	st.coopAllowedUnit = nullptr;
	st.activeTeamAttacks.clear();
	st.nextTeamAttackUpdateFrame = 0;
	st.scriptResult.clear();
	st.pendingExitFrame = 0;
	st.exitTriggered = FALSE;
	st.scriptsStopped = FALSE;
	st.autoAcquireUnits.clear();
	st.autoAcquirePlayers.clear();
	st.computerPowersPaused = FALSE;
	st.populatedTeams.clear();
	st.activeSeqRuns.clear();
	st.currentSeqUnitName.clear();
	st.currentSeqTeam = nullptr;
	st.playerBasePower.clear();
	st.playerMoneyCap.clear();
	st.threatBonusDisabledPlayers.clear();
	st.builtTypesByPlayer.clear();
	st.builtCountsByPlayer.clear();
	st.unitAttackedByPlayers.clear();
	st.unitAttackedByTypes.clear();
	st.playerAttackedByPlayers.clear();
	st.attackedUnits.clear();
	st.killedNamedUnitsByPlayer.clear();
	st.killedTypesByPlayer.clear();
	st.killedTypesByNamedUnit.clear();
	st.namedDestroyedByTypes.clear();
	st.destroyedBuildingsByPlayerPair.clear();
	st.triggeredPowersAtPos.clear();
	st.createdTeamProtos.clear();
	st.teamWasInsideArea.clear();
	st.teamEnteredArea.clear();
	st.disabledSoundEvents.clear();
	st.buildingStates.clear();
	st.noHouseColor.clear();
	st.clientFrozen = FALSE;
	st.volumeFade = MapScriptState::VolumeFade();
	st.soundsNotFaded.clear();
	st.terrainHidden = FALSE;
	if (TheFramePacer)
		TheFramePacer->setClientFrozen(FALSE);
	st.aiEnemyPriorities.clear();
	st.aiPrioritySchemes.clear();
	st.coopAllowedPlayers.clear();
	st.scriptEvents.clear();
	st.powerLooks.clear();
	st.coopPartners.clear();
	st.nextPartnerLook.clear();
	st.skirmishAIActivePlayers.clear();
	st.testPlayerPersonalities.clear();
	st.subroutineDepth = 0;
	st.loggedUnknownConditions.clear();
	st.loggedUnknownActions.clear();
}

// ---------------------------------------------------------------------------
// Names and variables
// ---------------------------------------------------------------------------

/// 0x85D2A0: "owner/name" names a flag, a counter, a timer or a script of that player's; without a '/' it is one of
/// the player's whose script runs; "/name" is player 0's, who has no name.
void splitName(const char *raw, std::string &owner, std::string &name)
{
	const char *slash = strchr(raw, '/');
	if (slash)
	{
		owner.assign(raw, static_cast<size_t>(slash - raw));
		name = slash + 1;
	}
	else
	{
		owner = state().scope;
		name = raw;
	}
}

std::string variableKey(const AsciiString &raw)
{
	if (!scopeOn())
		return normalizeScriptKey(raw);
	std::string owner, name;
	splitName(raw.str(), owner, name);
	owner += '/';
	return owner + name;
}

Int randomBetween(Int lo, Int hi)
{
	if (lo > hi)
		std::swap(lo, hi);
	return lo == hi && !scopeOn() ? lo : GameLogicRandomValue(lo, hi);
}

/// GGC_RA3_SCRIPT_SCOPE_OLD=1: the timers were a table of their own
std::string timerKey(const AsciiString &raw)
{
	return scopeOn() ? variableKey(raw) : "\001" + variableKey(raw);
}

Int counterValue(const AsciiString &raw)
{
	const std::map<std::string, ScriptCounter> &counters = state().counters;
	const auto it = counters.find(variableKey(raw));
	return it != counters.end() ? it->second.value : 0;
}

/// 0x58B390, 0x58AF90: a time in seconds is whole frames, rounded up
Int secondsToFrames(Real seconds)
{
	return static_cast<Int>(std::ceil(seconds * LOGICFRAMES_PER_SECOND));
}

void startTimer(const AsciiString &raw, Int frames, Bool seconds)
{
	ScriptCounter &c = state().counters[timerKey(raw)];
	c.value = frames;
	c.running = TRUE;
	c.seconds = seconds;
	c.duration = frames;
}

/// 0x5AF510, before the scripts of the frame
void countTimersDown()
{
	for (auto &kv : state().counters)
		if (kv.second.running && kv.second.value >= 0)
			--kv.second.value;
}

/// Runs a script's conditions and actions as a player's: the scope of the names, for as long as it lives (0x571180).
class ScopeOfNames
{
public:
	explicit ScopeOfNames(const std::string &owner) : m_saved(state().scope) { state().scope = owner; }
	~ScopeOfNames() { state().scope = m_saved; }
	ScopeOfNames(const ScopeOfNames &) = delete;
	ScopeOfNames &operator=(const ScopeOfNames &) = delete;

private:
	std::string m_saved;
};

/// the name of the map's player i ("" for player 0)
std::string sideName(Int i)
{
	SidesInfo *si = TheSidesList && i < TheSidesList->getNumSides() ? TheSidesList->getSideInfo(i) : nullptr;
	return si ? si->getDict()->getAsciiString(TheKey_playerName).str() : "";
}

RA3ScriptList *sideScriptList(Int i)
{
	std::vector<std::unique_ptr<RA3ScriptList> > &lists = state().sideScripts;
	return i >= 0 && i < static_cast<Int>(lists.size()) ? lists[static_cast<size_t>(i)].get() : nullptr;
}

/// the map's player whose scripts are 'owner''s (0x56F0D0), or -1
Int sideOfOwner(const std::string &owner)
{
	for (Int i = 0; i < static_cast<Int>(state().sideScripts.size()); ++i)
		if (sideName(i) == owner)
			return i;
	return -1;
}

std::string nameOfPlayer(const Player *player)
{
	return player && TheNameKeyGenerator ? TheNameKeyGenerator->keyToName(player->getPlayerNameKey()).str() : "";
}

/// A script or a group of scripts by its name, among the scripts of the player the name says (0x58AE30, 0x58ADA0).
struct FoundScript
{
	RA3Script *script = nullptr;
	RA3ScriptGroup *group = nullptr;
	std::string owner;
};

void findScriptIn(RA3Script *first, RA3ScriptGroup *groups, const std::string &name, FoundScript &found)
{
	for (RA3Script *s = first; s && !found.script; s = s->getNext())
		if (name == s->getName().str())
			found.script = s;
	for (RA3ScriptGroup *g = groups; g; g = g->getNext())
	{
		if (!found.group && name == g->getName().str())
			found.group = g;
		findScriptIn(g->getScript(), g->getFirstChildGroup(), name, found);
	}
}

FoundScript findScoped(const AsciiString &raw)
{
	FoundScript found;
	std::string name;
	splitName(raw.str(), found.owner, name);
	if (RA3ScriptList *sl = sideScriptList(sideOfOwner(found.owner)))
		findScriptIn(sl->getScript(), sl->getScriptGroup(), name, found);
	return found;
}

// ---------------------------------------------------------------------------
// Parameter & Comparison Helpers
// ---------------------------------------------------------------------------

const AsciiString &paramStr(const RA3ScriptCondition *c, Int idx)
{
	const RA3ScriptParameter *p = c ? c->getParameter(idx) : nullptr;
	return p ? p->getString() : AsciiString::TheEmptyString;
}

Int paramInt(const RA3ScriptCondition *c, Int idx, Int defVal = 0)
{
	const RA3ScriptParameter *p = c ? c->getParameter(idx) : nullptr;
	return p ? p->getInt() : defVal;
}

Real paramReal(const RA3ScriptCondition *c, Int idx, Real defVal = 0.0f)
{
	const RA3ScriptParameter *p = c ? c->getParameter(idx) : nullptr;
	return p ? p->getReal() : defVal;
}

Bool compareInts(Int lhs, Int cmpType, Int rhs)
{
	switch (cmpType)
	{
		case RA3ScriptParameter::LESS_THAN:     return lhs < rhs;
		case RA3ScriptParameter::LESS_EQUAL:    return lhs <= rhs;
		case RA3ScriptParameter::EQUAL:         return lhs == rhs;
		case RA3ScriptParameter::GREATER_EQUAL: return lhs >= rhs;
		case RA3ScriptParameter::GREATER:       return lhs > rhs;
		case RA3ScriptParameter::NOT_EQUAL:     return lhs != rhs;
		default:                       return lhs == rhs;
	}
}

Real normalizeAngleRad(Real a)
{
	const Real twoPi = 6.28318530718f;
	const Real pi = 3.14159265359f;
	while (a > pi)
		a -= twoPi;
	while (a < -pi)
		a += twoPi;
	return a;
}

Coord3D effectiveObjectPosition(const Object *obj)
{
	if (!obj)
		return {0.0f, 0.0f, 0.0f};
	if (const Object *container = obj->getContainedBy())
		return *container->getPosition();
	return *obj->getPosition();
}

Bool isPointInsideTrigger(const Coord3D &pos, PolygonTrigger *trig)
{
	if (!trig)
		return FALSE;
	ICoord3D pt;
	pt.x = REAL_TO_INT_FLOOR(pos.x + 0.5f);
	pt.y = REAL_TO_INT_FLOOR(pos.y + 0.5f);
	pt.z = REAL_TO_INT_FLOOR(pos.z + 0.5f);
	return trig->pointInTrigger(pt);
}

Bool evaluateOldCondition(const RA3ScriptCondition *c);		// RA3ScriptsOldConds.inl

#include "RA3ScriptsOld.inl"

/** 0x57FD70 (0x85E1E0): the area of that name, case and all. Four names stand for the areas round a base: the script player's own or his
	* enemy's (0x838920; no enemy: number -1, so no area), by the number of his start position. (Uprising) a reference is asked first (0x589220) */
PolygonTrigger *resolveTriggerArea(const AsciiString &areaName)
{
	if (!exactNames())
		return resolveTriggerAreaOld(areaName);
	const std::map<std::string, AsciiString> &refs = state().areaRefs;
	const auto ref = refs.empty() ? refs.end() : refs.find(normalizeScriptKey(areaName));
	if (ref != refs.end())
		return PolygonTrigger::getPolygonTriggerByName(ref->second);
	static const struct { const char *name; Bool own; const char *area; } s_round[] = {
		{ "[Skirmish]MyInnerPerimeter", TRUE, "InnerPerimeter" },
		{ "[Skirmish]MyOuterPerimeter", TRUE, "OuterPerimeter" },
		{ "[Skirmish]EnemyInnerPerimeter", FALSE, "InnerPerimeter" },
		{ "[Skirmish]EnemyOuterPerimeter", FALSE, "OuterPerimeter" },
	};
	for (const auto &round : s_round)
	{
		if (areaName != round.name)
			continue;
		Player *mine = state().currentSidePlayer;
		if (round.own && mine == nullptr)
			return nullptr;
		Player *whose = round.own ? mine : mine != nullptr ? mine->getCurrentEnemy() : nullptr;
		AsciiString numbered;
		numbered.format("%s%d", round.area, whose != nullptr ? whose->getMpStartIndex() + 1 : -1);
		return PolygonTrigger::getPolygonTriggerByName(numbered);
	}
	return PolygonTrigger::getPolygonTriggerByName(areaName);
}

// ---------------------------------------------------------------------------
// Player, Object, Team, Template, Upgrade & Tech Resolvers
// ---------------------------------------------------------------------------

/// 0x839380
Player *firstHumanPlayer()
{
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
	{
		Player *p = ThePlayerList->getNthPlayer(i);
		if (p != nullptr && p->getPlayerType() == PLAYER_HUMAN)
			return p;
	}
	return nullptr;
}

/** 0x57FA80: the players a parameter names, by their numbers. Nobody at all while no player's script runs (+97672). Without a pointed name:
	* the player of exactly that name */
void resolveTargetPlayers(const AsciiString &rawName, std::vector<Player *> &out)
{
	if (!exactNames())
	{
		resolveTargetPlayersOld(rawName, out);
		return;
	}
	out.clear();
	Player *const mine = ThePlayerList ? state().currentSidePlayer : nullptr;
	if (mine == nullptr)
		return;
	// 0x839170: who is that to whom, with himself or without
	const auto those = [&out](const Player *whom, Relationship what, Bool himself)
	{
		for (Int i = 0; whom != nullptr && i < ThePlayerList->getPlayerCount(); ++i)
		{
			Player *p = ThePlayerList->getNthPlayer(i);
			if (p == nullptr || (p == whom ? !himself : whom->getRelationship(p->getDefaultTeam()) != what))
				continue;
			out.push_back(p);
		}
	};
	const auto one = [&out](Player *p) { if (p != nullptr) out.push_back(p); };
	if (rawName == "<This Player>")
		one(mine);
	else if (rawName == "<This Player's Enemies>")
		those(mine, ENEMIES, FALSE);
	else if (rawName == "<This Player's Allies incl Self>")
		those(mine, ALLIES, TRUE);
	else if (rawName == "<This Player's Allies>")
		those(mine, ALLIES, FALSE);
	else if (rawName == "<This Player's Enemy>")		// 0x5572B0: the one his computer is at, else the first human
		one(mine->getCurrentEnemy() != nullptr ? mine->getCurrentEnemy() : firstHumanPlayer());
	else if (rawName == "<1st Human Player>")
		one(firstHumanPlayer());
	else if (rawName == "<1st Human Player's Enemies>")
		those(firstHumanPlayer(), ENEMIES, FALSE);
	else if (rawName == "<1st Human Player's Allies incl Self>")
		those(firstHumanPlayer(), ALLIES, TRUE);
	else if (rawName == "<1st Human Player's Allies>")
		those(firstHumanPlayer(), ALLIES, FALSE);
	else if (rawName == "<All Human Players>" || rawName == "<All Players>")		// 0x83C1A0 (with a faction one can play), 0x839350
	{
		const Bool humans = rawName == "<All Human Players>";
		for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
			if (Player *p = ThePlayerList->getNthPlayer(i))
				if (!humans || (p->getPlayerType() == PLAYER_HUMAN && p->getPlayerTemplate() != nullptr && p->getPlayerTemplate()->isPlayableSide()))
					out.push_back(p);
	}
	else
		one(ThePlayerList->findPlayerWithNameKey(TheNameKeyGenerator->nameToKey(rawName)));		// 0x838F70
}

/// 0x8390E0: where one player is meant, a name for several means nobody
Player *resolvePlayer(const AsciiString &rawName)
{
	if (!exactNames())
		return resolvePlayerOld(rawName);
	std::vector<Player *> named;
	resolveTargetPlayers(rawName, named);
	return named.size() == 1 ? named.front() : nullptr;
}

/** 0x5954C0's list of the objects with names, the first of a name; one keeps it till it is gone. A name of a reference is one too for an object
	* that has none (0x595280), and goes before */
Object *findObjectByName(const char *wanted)
{
	if (!exactNames())
		return findObjectByNameOld(wanted);
	if (!wanted || !*wanted || !TheGameLogic)
		return nullptr;
	MapScriptState &st = state();
	const auto alias = st.aliases.find(wanted);
	if (alias != st.aliases.end())
		if (Object *obj = TheGameLogic->findObjectByID(alias->second))
			return obj;
	const auto lookUp = [&st, wanted]() -> Object *
	{
		const auto it = st.nameIndex.find(wanted);
		Object *obj = it != st.nameIndex.end() ? TheGameLogic->findObjectByID(it->second) : nullptr;
		return obj != nullptr && obj->getName() == wanted ? obj : nullptr;
	};
	if (Object *known = lookUp())
		return known;
	if (st.nameIndexCounter == TheGameLogic->getObjectIDCounter() && st.nameIndexFrame == TheGameLogic->getFrame())
		return nullptr;
	for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		if (obj->getName().isEmpty())
			continue;
		ObjectID &has = st.nameIndex[obj->getName().str()];
		const Object *before = has != INVALID_ID ? TheGameLogic->findObjectByID(has) : nullptr;
		if (before == nullptr || before->getName() != obj->getName())
			has = obj->getID();
		st.namesSeen.insert(obj->getName().str());
	}
	st.nameIndexCounter = TheGameLogic->getObjectIDCounter();
	st.nameIndexFrame = TheGameLogic->getFrame();
	return lookUp();
}

/// (0x57F8E0, 0x58A9C0) a reference is one of a player's scripts', by the whole of its name
std::string referenceKey(const std::string &owner, const AsciiString &rawName)
{
	return owner + '\n' + rawName.str();
}

/** 0x58A9C0, 0x595280: from now on the name stands for the object. One without a name of its own is known by it to everybody: under that name
	* only, unless there was something of that name before: then what it was called up to now stays too (the list has one entry for a name and is
	* searched for the name and for the object in one go) */
void setUnitReference(const AsciiString &name, const Object *obj)
{
	MapScriptState &st = state();
	const ObjectID id = obj != nullptr ? obj->getID() : INVALID_ID;
	if (!exactNames())
	{
		st.unitRefs[normalizeScriptKey(name)] = id;
		return;
	}
	st.unitRefs[referenceKey(st.scope, name)] = id;
	if (obj != nullptr && obj->getName().isEmpty())
	{
		if (st.namesSeen.count(name.str()) == 0)
			for (auto it = st.aliases.begin(); it != st.aliases.end();)
				it = it->second == id ? st.aliases.erase(it) : std::next(it);
		st.aliases[name.str()] = id;
		st.namesSeen.insert(name.str());
	}
}

/** 0x57F8E0: the object of a name, also a dead one for as long as it is there. A reference of the player the name's prefix says (none: whose
	* script runs) goes first, and when what it stood for is gone there is nobody of that name; then the objects' own names */
Object *resolveUnit(const AsciiString &rawName)
{
	if (!exactNames())
		return resolveUnitOld(rawName);
	if (!TheGameLogic || rawName.isEmpty())
		return nullptr;
	const MapScriptState &st = state();
	if (rawName == "<This Object>")
		return TheGameLogic->findObjectByID(st.callingObject != INVALID_ID ? st.callingObject : st.conditionObject);
	std::string owner, ignored;
	splitName(rawName.str(), owner, ignored);
	const auto ref = st.unitRefs.find(referenceKey(owner, rawName));
	if (ref != st.unitRefs.end())
		return TheGameLogic->findObjectByID(ref->second);
	if (Object *named = findObjectByName(rawName.str()))
		return named;
	const auto saved = st.oldReferences ? st.unitRefs.find(normalizeScriptKey(rawName)) : st.unitRefs.end();		// (a game saved before 12-25)
	return saved != st.unitRefs.end() ? TheGameLogic->findObjectByID(saved->second) : nullptr;
}

/// 0x839F90, 0x839FA0: the player a team was made for by the map, and its name there. (Ours has both in one, "owner/name", but for the players'
/// first teams, and everywhere in a game with slots: SidesList::ParseTeamsListDataChunk)
Bool isTeamOf(const TeamPrototype *proto, const std::string &owner, const std::string &name)
{
	const char *full = proto->getName().str();
	if (strchr(full, '/') != nullptr)
		return owner + '/' + name == full;
	if (name != full)
		return FALSE;
	TeamsInfo *info = TheSidesList ? TheSidesList->findTeamInfo(proto->getName()) : nullptr;
	return owner == (info != nullptr ? std::string(info->getDict()->getAsciiString(TheKey_teamOwner).str()) : nameOfPlayer(proto->getControllingPlayer()));
}

/// 0x8431E0: a team by its player and its name
TeamPrototype *resolveTeamPrototype(const AsciiString &rawName)
{
	if (!exactNames())
		return resolveTeamPrototypeOld(rawName);
	if (rawName.isEmpty() || !TheTeamFactory)
		return nullptr;
	std::string owner, name;
	splitName(rawName.str(), owner, name);
	for (const std::string &full : { owner + '/' + name, name })
	{
		TeamPrototype *proto = TheTeamFactory->findTeamPrototype(AsciiString(full.c_str()));
		if (proto != nullptr && isTeamOf(proto, owner, name))
			return proto;
	}
	return nullptr;
}

/** 0x84E750, 0x840150, 0x83B240: the teams there are of one of the map's, by their places: there are 32, a new one gets the first that is free. (The
	* engine's own list has the newest first. The places are kept up to date when somebody asks: who came and went in between is not seen) */
std::vector<Team *> instancesOf(const TeamPrototype *proto)
{
	enum { PLACES = 32 };
	std::map<std::pair<UnsignedInt, Int>, UnsignedInt> &places = state().teamPlaces;
	std::map<UnsignedInt, Team *> there;		// (the numbers go up: the ones without a place yet get theirs as they were made)
	for (DLINK_ITERATOR<Team> it = proto->iterate_TeamInstanceList(); !it.done(); it.advance())
		there[it.cur()->getID()] = it.cur();
	const UnsignedInt id = proto->getID();
	Team *at[PLACES] = {};
	for (Int i = 0; i < PLACES; ++i)
	{
		const auto place = places.find(std::make_pair(id, i));
		if (place == places.end())
			continue;
		const auto known = there.find(place->second);
		if (known == there.end())
		{
			places.erase(place);
			continue;
		}
		at[i] = known->second;
		there.erase(known);
	}
	Int free = 0;
	for (const auto &unplaced : there)
	{
		while (free < PLACES && at[free] != nullptr)
			++free;
		if (free == PLACES)
			break;
		at[free] = unplaced.second;
		places[std::make_pair(id, free)] = unplaced.first;
	}
	std::vector<Team *> teams;
	for (Team *team : at)
		if (team != nullptr)
			teams.push_back(team);
	return teams;
}

/** 0x573F90: the team of a name. <This Team>, and the name of either: the one a script was called for, then the one a sequential script runs on,
	* so that of a team there is more than once the one at hand is meant. Then a reference of that name (+93468; one to a team that is gone is
	* nobody). Else the first there is of it (0x840150); one there can be only once counts when it was made. make: it is made (0x83CB60, 0x84F920) */
Team *resolveTeam(const AsciiString &rawName, Bool make = FALSE)
{
	if (!exactNames())
		return resolveTeamOld(rawName);
	if (rawName.isEmpty() || !TheTeamFactory)
		return nullptr;
	const MapScriptState &st = state();
	Team *const atHand[] = { st.callingTeam, st.conditionTeam != TEAM_ID_INVALID ? TheTeamFactory->findTeamByID(st.conditionTeam) : nullptr };
	if (rawName == "<This Team>")
		return atHand[0] != nullptr ? atHand[0] : atHand[1];
	std::string owner, name;
	splitName(rawName.str(), owner, name);
	for (Team *team : atHand)
		if (team != nullptr && isTeamOf(team->getPrototype(), owner, name))
			return team;
	const auto ref = st.teamRefs.find(owner + '\n' + name);
	if (ref != st.teamRefs.end())
		return TheTeamFactory->findTeamByID(ref->second);		// (0x843260)
	TeamPrototype *proto = resolveTeamPrototype(rawName);
	if (proto == nullptr)
		return nullptr;
	const std::vector<Team *> teams = instancesOf(proto);
	Team *first = teams.empty() ? nullptr : teams.front();
	if (!proto->getIsSingleton())
		return first == nullptr && make ? TheTeamFactory->createTeam(proto->getName()) : first;
	if (first == nullptr || (!first->isActive() && !make))
		return nullptr;
	if (!first->isActive())
		first->setActive();
	return first;
}

const ThingTemplate *resolveThingTemplate(const char *rawName)
{
	if (!rawName || !*rawName || !TheThingFactory)
		return nullptr;
	if (const ThingTemplate *t = TheThingFactory->findTemplate(AsciiString(rawName), FALSE))
		return t;
	if (TheSageAssetManager)
	{
		if (const Sage::Asset *a = TheSageAssetManager->find("GameObject", rawName))
		{
			const std::string eng = Sage::objectName(a->instanceName());
			if (const ThingTemplate *t = TheThingFactory->findTemplate(AsciiString(eng.c_str()), FALSE))
				return t;
		}
	}
	const std::string pref = Sage::objectName(rawName);
	if (const ThingTemplate *t = TheThingFactory->findTemplate(AsciiString(pref.c_str()), FALSE))
		return t;
	for (const ThingTemplate *it = TheThingFactory->firstTemplate(); it; it = it->friend_getNextTemplate())
		if (it->getName().compareNoCase(rawName) == 0 || it->getName().compareNoCase(pref.c_str()) == 0)
			return it;
	return nullptr;
}

const RA3UpgradeTemplate *resolveUpgradeTemplate(const char *rawName)
{
	if (!rawName || !*rawName || !TheRA3UpgradeCenter)
		return nullptr;
	if (const RA3UpgradeTemplate *u = TheRA3UpgradeCenter->findUpgrade(rawName))
		return u;
	if (TheSageAssetManager)
	{
		if (const Sage::Asset *a = TheSageAssetManager->find("UpgradeTemplate", rawName))
			if (const RA3UpgradeTemplate *u = TheRA3UpgradeCenter->findUpgrade(a->instanceName()))
				return u;
	}
	return nullptr;
}

const RA3PlayerTech *resolvePlayerTech(const char *rawName)
{
	if (!rawName || !*rawName || !TheRA3PlayerTechStore)
		return nullptr;
	if (const RA3PlayerTech *t = TheRA3PlayerTechStore->findPlayerTech(rawName))
		return t;
	if (TheSageAssetManager)
	{
		if (const Sage::Asset *a = TheSageAssetManager->find("PlayerTech", rawName))
			if (const RA3PlayerTech *t = TheRA3PlayerTechStore->findPlayerTech(a->instanceName()))
				return t;
	}
	return nullptr;
}

/// The maps write the lists' names both ways ("_Object List_..." and "_OBJECT LIST_..."), and mean the same list.
Bool isObjectListName(const AsciiString &name)
{
	return opsOn() ? name.startsWithNoCase("_OBJECT LIST_") : name.startsWith("_OBJECT LIST_");
}

Bool objectMatchesTypeOrList(const Object *obj, const AsciiString &typeOrList)
{
	if (!obj || !obj->getTemplate() || typeOrList.isEmpty())
		return FALSE;
	const std::string objNorm = RA3Tutorial::normalizeName(obj->getTemplate()->getName().str());
	if (isObjectListName(typeOrList))
	{
		const std::string listKey = toLowerStr(typeOrList.str());
		const MapScriptState &st = state();
		auto it = st.objectLists.find(listKey);
		if (it != st.objectLists.end())
		{
			if (it->second.count(objNorm) != 0)
				return TRUE;
			for (const std::string &entry : it->second)
				if (const ThingTemplate *tt = resolveThingTemplate(entry.c_str()))
					if (obj->getTemplate()->isEquivalentTo(tt))
						return TRUE;
		}
		return FALSE;
	}

	const std::string wantedNorm = RA3Tutorial::normalizeName(typeOrList.str());
	if (objNorm == wantedNorm)
		return TRUE;
	if (const ThingTemplate *wantedTmpl = resolveThingTemplate(typeOrList.str()))
		if (obj->getTemplate()->isEquivalentTo(wantedTmpl))
			return TRUE;
	return FALSE;
}

Bool unitHasRA3ObjectStatus(const Object *obj, const AsciiString &statusName);

Bool unitHasRA3ModelCondition(const Object *obj, const AsciiString &condName)
{
	if (!obj || obj->isEffectivelyDead() || condName.isEmpty())
		return FALSE;
	const std::string low = toLowerStr(condName.str());
	auto cmIt = state().customModelConditions.find(obj->getID());
	if (cmIt != state().customModelConditions.end() && cmIt->second.count(low) != 0)
		return TRUE;
	const int bit = ModelConditionFlags::getSingleBitFromName(condName.str());
	if (bit >= 0)
	{
		if (const Drawable *d = obj->getDrawable())
			if (d->getModelConditionFlags().test(static_cast<ModelConditionFlagType>(bit)))
				return TRUE;
	}
	if (condName.compareNoCase("DISGUISED") == 0)
	{
		if (obj->testStatus(OBJECT_STATUS_DISGUISED) || obj->isDisguised())
			return TRUE;
	}
	if (condName.compareNoCase("STRUCTURE_UNPACKING") == 0)
	{
		if (obj->isKindOf(KINDOF_STRUCTURE) && obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))
			return TRUE;
	}
	if (condName.compareNoCase("BACKING_UP") == 0)
	{
		if (const AIUpdateInterface *ai = obj->getAI())
			if (!ai->isIdle() && state().customObjectStatuses[obj->getID()].count("next_move_is_reverse") != 0)
				return TRUE;
	}
	if (condName.compareNoCase("SHRINK_EFFECT") == 0)
	{
		if (unitHasRA3ObjectStatus(obj, condName))
			return TRUE;
	}
	return FALSE;
}

/// Whether it has the status, dead or not
Bool hasRA3ObjectStatus(const Object *obj, const AsciiString &statusName)
{
	if (!obj || statusName.isEmpty())
		return FALSE;
	const std::string low = toLowerStr(statusName.str());
	const MapScriptState &st = state();
	auto csIt = st.customObjectStatuses.find(obj->getID());
	if (csIt != st.customObjectStatuses.end() && csIt->second.count(low) != 0)
		return TRUE;

	if (RA3WeaponStatuses::isOn(obj, statusName.str()))
		return TRUE;

	if (statusName.compareNoCase("CONTAINER_OCCUPIED") == 0)
	{
		const ContainModuleInterface *cm = obj->getContain();
		return cm && cm->getContainCount() > 0;
	}
	if (statusName.compareNoCase("NO_ATTACK") == 0)
		return obj->testStatus(OBJECT_STATUS_NO_ATTACK);
	if (statusName.compareNoCase("CANNOT_BE_SOLD") == 0)
		return obj->testScriptStatusBit(OBJECT_STATUS_SCRIPT_UNSELLABLE);
	if (statusName.compareNoCase("UNSELECTABLE") == 0)
		return !obj->isSelectable() || obj->testStatus(OBJECT_STATUS_UNSELECTABLE);

	const int bit = ObjectStatusMaskType::getSingleBitFromName(statusName.str());
	if (bit >= 0 && obj->testStatus(static_cast<ObjectStatusTypes>(bit)))
		return TRUE;
	return FALSE;
}

Bool unitHasRA3ObjectStatus(const Object *obj, const AsciiString &statusName)
{
	return obj && !obj->isEffectivelyDead() && hasRA3ObjectStatus(obj, statusName);
}

void updateCameraDistances()
{
	if (!TheTacticalView)
		return;
	MapScriptState &st = state();
	const Coord3D pos = TheTacticalView->getPosition();
	const Real angle = TheTacticalView->getAngle();
	const Real height = TheTacticalView->getCurrentHeightAboveGround();
	const Real zoom = TheTacticalView->getZoom();

	if (!st.hasLastCam)
	{
		st.hasLastCam = true;
		st.lastCamPos = pos;
		st.lastCamAngle = angle;
		st.lastCamHeight = height;
		st.lastCamZoom = zoom;
		return;
	}

	const bool userActive = !TheTacticalView->isDoingScriptedCamera() && !RA3Tutorial::isInputDisabled();
	if (userActive)
	{
		const Real dx = pos.x - st.lastCamPos.x;
		const Real dy = pos.y - st.lastCamPos.y;
		st.cumScrollDist += std::sqrt(dx * dx + dy * dy);

		const Real dAng = std::fabs(normalizeAngleRad(angle - st.lastCamAngle));
		st.cumRotateDeg += dAng * (180.0f / 3.14159265359f);

		const Real dHeight = std::fabs(height - st.lastCamHeight);
		const Real dZoomScaled = std::fabs(zoom - st.lastCamZoom) * 550.0f;
		st.cumZoomDist += (dHeight > dZoomScaled ? dHeight : dZoomScaled);

		const Real went[3] = { std::sqrt(dx * dx + dy * dy), dAng, dHeight > dZoomScaled ? dHeight : dZoomScaled };
		const Real all[3] = { st.cumScrollDist, st.cumRotateDeg, st.cumZoomDist };
		for (Int kind = 0; kind < 3; ++kind)
			if (MapScriptState::CameraWay &way = st.cameraWays[kind]; way.waiting && went[kind] > 0.0f && all[kind] > way.wanted)
			{
				way.told = all[kind];
				way.waiting = FALSE;
			}
	}

	st.lastCamPos = pos;
	st.lastCamAngle = angle;
	st.lastCamHeight = height;
	st.lastCamZoom = zoom;
}

void updateTrackedPathsAndAreas()
{
	if (!TheGameLogic)
		return;
	MapScriptState &st = state();
	const UnsignedInt now = TheGameLogic->getFrame();

	// Refresh any unit already tracked for NAMED_EXITED_AREA
	for (const auto &kv : st.unitWasInsideArea)
	{
		Object *obj = TheGameLogic->findObjectByID(kv.first);
		if (!obj || obj->isEffectivelyDead())
			continue;
		PolygonTrigger *trig = resolveTriggerArea(AsciiString(kv.second.c_str()));
		if (trig && !isPointInsideTrigger(effectiveObjectPosition(obj), trig))
			st.unitExitedArea.insert(kv);
	}

	// Check active waypoint-following units for NAMED_REACHED_WAYPOINTS_END
	for (auto it = st.activePaths.begin(); it != st.activePaths.end();)
	{
		Object *obj = TheGameLogic->findObjectByID(it->first.first);
		if (!obj || obj->isEffectivelyDead())
		{
			it = st.activePaths.erase(it);
			continue;
		}
		const Coord3D pos = effectiveObjectPosition(obj);
		const Real dx = pos.x - it->second.finalPos.x;
		const Real dy = pos.y - it->second.finalPos.y;
		const Real dist2 = dx * dx + dy * dy;
		const AIUpdateInterface *ai = obj->getAI();
		const bool idle = (ai == nullptr || ai->isIdle()) && (now > it->second.startedFrame + 2);
		if (dist2 <= 40.0f * 40.0f || (idle && dist2 <= 95.0f * 95.0f))
		{
			st.completedPaths.insert(it->first);
			it = st.activePaths.erase(it);
		}
		else
		{
			++it;
		}
	}

	// GGC_RA3_SCRIPT_OPS_OLD=1: enforce maxPlayerPowerPoints and playerMoneyCap if set on any player
	if (ThePlayerList && !opsOn())
	{
		for (const auto &kv : st.maxPlayerPowerPoints)
		{
			Player *p = ThePlayerList->getNthPlayer(kv.first);
			if (p && RA3Player::techManagerOf(p) && RA3Player::techManagerOf(p)->getTechPoints() > kv.second)
				RA3Player::techManagerOf(p)->setTechPoints(kv.second);
		}
		for (const auto &kv : st.playerMoneyCap)
		{
			if (kv.second <= 0)
				continue;
			Player *p = ThePlayerList->getNthPlayer(kv.first);
			if (p && p->getMoney())
			{
				const UnsignedInt cur = p->getMoney()->countMoney();
				if (cur > static_cast<UnsignedInt>(kv.second))
					p->getMoney()->withdraw(cur - static_cast<UnsignedInt>(kv.second), FALSE);
			}
		}
	}
}

Bool objectMatchesKindOfName(const Object *obj, const AsciiString &kindStr)
{
	if (!obj || kindStr.isEmpty())
		return FALSE;
	const int kBit = KindOfMaskType::getSingleBitFromName(kindStr.str());
	if (kBit >= 0 && obj->isKindOf(static_cast<KindOfType>(kBit)))
		return TRUE;
	const ThingTemplate *tt = obj->getTemplate();
	if (tt && RA3GameObjectTemplate::of(tt).hasKindOf())
	{
		const Int ra3Bit = RA3GameObjectTemplate::kindOfBit(kindStr.str());
		if (ra3Bit >= 0 && RA3GameObjectTemplate::of(tt).hasKindOfBit(ra3Bit))
			return TRUE;
	}
	if (TheSageAssetManager && tt && TheSageAssetManager->gameObjectKindOf(tt->getName().str(), kindStr.str()))
		return TRUE;
	return FALSE;
}

Relationship parseScriptRelation(const RA3ScriptParameter *p);
const RA3SpecialPowerTemplate *resolveSpecialPowerTemplate(const char *rawName);

/// 0x9929F0: the cells whose middle is in the area; seen by those players (or no longer)
void lookAtArea(const NamedShroudReveal &reveal, Bool on)
{
	PolygonTrigger *area = resolveTriggerArea(reveal.area);
	if (!area || !ThePartitionManager)
		return;
	for (Int y = 0; y < ThePartitionManager->getCellCountY(); ++y)
		for (Int x = 0; x < ThePartitionManager->getCellCountX(); ++x)
		{
			Coord3D middle = {0.0f, 0.0f, 0.0f};
			ThePartitionManager->getCellCenterPos(x, y, middle.x, middle.y);
			if (!isPointInsideTrigger(middle, area))
				continue;
			for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
				if (BitIsSet(reveal.playerMask, ThePlayerList->getNthPlayer(i)->getPlayerMask()))
				{
					if (on)
						ThePartitionManager->getCellAt(x, y)->addLooker(i);
					else
						ThePartitionManager->getCellAt(x, y)->removeLooker(i);
				}
		}
}

// ---------------------------------------------------------------------------
// Phase T2: All 39 RA3 Symbolic Condition Evaluators
// ---------------------------------------------------------------------------

Relationship parseScriptRelation(const RA3ScriptParameter *p);

#include "RA3ScriptConds.inl"
#include "RAUScriptConds.inl"

#include "RA3ScriptsOldConds.inl"

Bool evaluateRawRA3Condition(const RA3ScriptCondition *c)
{
	if (!c)
		return FALSE;
	MapScriptState &st = state();
	const AsciiString &sym = c->getRA3Name();
	Bool answer = FALSE;
	if (sym.isEmpty())
		return FALSE;
	if (checkedCondition(c, answer) || rauCondition(c, answer))
		return answer;

	// 1. Logic, Flags, Timers, Counters & Media

	if (sym == "UI_STATE_PROPOSITION_STATE")
		return RA3Tutorial::hasProposition(paramStr(c, 0).str()) ? TRUE : FALSE;

	if (sym == "PLAYER_TRIGGERED_SCRIPT_EVENT")
	{
		const AsciiString &ev = paramStr(c, 1);
		if (opsOn() && ev.compareNoCase("ATTACK_MOVE_ISSUED") == 0)	// (0x59AEB0) the event 0
		{
			const Player *p = resolvePlayer(paramStr(c, 0));
			const auto has = p ? st.scriptEvents.find(p->getPlayerIndex()) : st.scriptEvents.end();
			return has != st.scriptEvents.end() && (has->second & 1) != 0;
		}
		// (0x59AEB0) the event 2: made since the last pass, not one that is there
		if (ev.compareNoCase("CONTROL_GROUP_CREATED") == 0 && Sage::isRedAlert3Family() && !(GGC_LOGIC_ENV("GGC_RA3_GROUP_EVENT_OLD") && GGC_LOGIC_ENV("GGC_RA3_GROUP_EVENT_OLD")[0] == '1'))
		{
			const Player *p = resolvePlayer(paramStr(c, 0));
			const auto has = p ? st.scriptEvents.find(p->getPlayerIndex()) : st.scriptEvents.end();
			return has != st.scriptEvents.end() && (has->second & 4) != 0;
		}
		if (RA3Tutorial::hasTriggeredEvent(ev.str()))
			return TRUE;
		if (ev.compareNoCase("CONTROL_GROUP_CREATED") == 0)
		{
			if (Player *p = resolvePlayer(paramStr(c, 0)))
			{
				for (Int sq = 0; sq < NUM_HOTKEY_SQUADS; ++sq)
					if (Squad *s = p->getHotkeySquad(sq))
						if (s->getSizeOfGroup() > 0)
							return TRUE;
			}
		}
		return FALSE;
	}

	// 2. Camera Conditions
	// 3. Named Unit & Trigger Area Conditions

	// 0x593180: open all the way; what is no gate is not open
	if (sym == "GATE_IS_OPEN")
	{
		const RA3GateOpenAndCloseBehavior *gate = opsOn() ? RA3GateOpenAndCloseBehavior::of(resolveUnit(paramStr(c, 0))) : nullptr;
		return gate && gate->isOpen();
	}

	// 4. Team Conditions
	// 5. Player Conditions
	if (sym == "SKIRMISH_PLAYER_FACTION")
	{
		Player *p = resolvePlayer(paramStr(c, 0));
		const AsciiString &wantFac = paramStr(c, 1);
		if (!p || wantFac.isEmpty())
			return FALSE;
		const AsciiString side = p->getSide();
		if (side.compareNoCase(wantFac.str()) == 0)
			return TRUE;
		const RA3PlayerTemplate *ra3Pt = RA3Player::techManagerOf(p) ? RA3Player::techManagerOf(p)->getPlayerTemplate() : nullptr;
		if (ra3Pt && ra3Pt->getSide().compareNoCase(wantFac.str()) == 0)
			return TRUE;
		return FALSE;
	}

	if (sym == "PLAYER_HAS_CREDITS")
	{
		Player *p = resolvePlayer(paramStr(c, 0));
		const Int cmp = paramInt(c, 1, RA3ScriptParameter::EQUAL);
		const Int rhs = paramInt(c, 2, 0);
		const Int lhs = (p && p->getMoney()) ? static_cast<Int>(p->getMoney()->countMoney()) : 0;
		return compareInts(lhs, cmp, rhs);
	}

	if (sym == "PLAYER_HAS_PLAYER_TECH")
	{
		Player *p = resolvePlayer(paramStr(c, 0));
		const RA3PlayerTech *tech = resolvePlayerTech(paramStr(c, 1).str());
		return (p && tech && RA3Player::of(p)->hasRA3Tech(tech)) ? TRUE : FALSE;
	}

	// 6. Phase 5 Campaign, Co-Op, Counter, Sighted, Combat & Area Conditions (45: 0x59AF10)
	if (campaignScriptsP5On())
	{

		if (sym == "PLAYER_HAS_POWER")
		{
			Player *p = resolvePlayer(paramStr(c, 0));
			return (p && p->getEnergy() && p->getEnergy()->hasSufficientPower()) ? TRUE : FALSE;
		}

	}

	return evaluateOldCondition(c);
}

/// 0x58B810: the answer, or its opposite for one marked as such (the condition's +77); one that is off is no obstacle
Bool evaluateRA3Condition(const RA3ScriptCondition *c)
{
	if (c == nullptr)
		return FALSE;
	return !c->isRA3Enabled() || (evaluateRawRA3Condition(c) != FALSE) != (c->isRA3Inverted() != FALSE);
}

/// 0x58B8A0: one of its clauses holds, all of whose conditions hold; a clause with nothing in it does not, one with all of it switched off does.
/// (That last: GGC_RA3_SCRIPT_PREPARE_OLD=1: neither. No official map has such a clause)
Bool evaluateScriptOrConditions(RA3Script *s)
{
	for (const RA3ScriptOrCondition *clause = s != nullptr ? s->getOrCondition() : nullptr; clause; clause = clause->getNextOrCondition())
	{
		const RA3ScriptCondition *c = clause->getFirstAndCondition();
		Bool holds = c != nullptr;
		Bool asked = preparedOn();
		for (; c && holds; c = c->getNext())
			if (c->isRA3Enabled())
			{
				asked = TRUE;
				holds = evaluateRA3Condition(c);
			}
		if (holds && asked)
			return TRUE;
	}
	return FALSE;
}

// Forward declaration for Phase T3 action execution (returns wait kind if sequential script should pause on this action)
ActiveSeqRun::WaitKind executeSingleRA3Action(const RA3ScriptAction *a, Coord3D *outWaitGoal);
void advanceSequentialRun(ActiveSeqRun &run);		// RA3ScriptsOldActions.inl

/// Whether an action is executed: not a disabled one, but for those the script engine does itself (0x5AE1A0), before
/// anything looks at the mark; the others go through 0x5A2B40, which does (0x5A2B50).
Bool actionRuns(const RA3ScriptAction *a)
{
	if (a->isRA3Enabled())
		return TRUE;
	if (!disabledRuleOn())
		return FALSE;
	switch (a->getTemplateId())
	{
		case 1:			// SET_FLAG
		case 2:			// SET_COUNTER
		case 6:			// SET_TIMER
		case 8:			// ENABLE_SCRIPT
		case 9:			// DISABLE_SCRIPT
		case 10:		// CALL_SUBROUTINE
		case 15:		// INCREMENT_COUNTER
		case 16:		// DECREMENT_COUNTER
		case 21:		// SET_MILLISECOND_TIMER
		case 110:		// SET_ATTACK_PRIORITY_THING
		case 111:		// SET_ATTACK_PRIORITY_KIND_OF
		case 112:		// SET_DEFAULT_ATTACK_PRIORITY
		case 121:		// SET_RANDOM_TIMER
		case 122:		// SET_RANDOM_MSEC_TIMER
		case 123:		// STOP_TIMER
		case 124:		// RESTART_TIMER
		case 125:		// ADD_TO_MSEC_TIMER
		case 126:		// SUB_FROM_MSEC_TIMER
		case 275:		// SET_RANDOM_COUNTER
		case 276:		// SET_COUNTER_TO_COUNTER
		case 277:		// SET_FLAG_TO_FLAG
		case 310:		// SET_COUNTER_IN_SECONDS
		case 311:		// SET_RANDOM_COUNTER_IN_SECONDS
			return TRUE;
		default:
			return FALSE;
	}
}

/// 0x5AE1A0: one after the other
void executeActionChainImmediate(const RA3ScriptAction *head)
{
	const RA3ScriptAction *a = head;
	while (a != nullptr)
	{
		if (actionRuns(a))
			executeSingleRA3Action(a, nullptr);
		a = a->getNext();
	}
}

bool isUnitBusyInSequentialScript(const Object *u)
{
	if (!u || u->isEffectivelyDead())
		return false;
	if (const AIUpdateInterface *ai = u->getAI())
	{
		if (!ai->isIdle())
			return true;
	}
	for (BehaviorModule **bm = u->getBehaviorModules(); bm && *bm; ++bm)
	{
		if (const RA3SpecialPowerUpdateInterface *spu = dynamic_cast<const RA3SpecialPowerUpdateInterface *>(*bm))
		{
			if (spu->isPowerCurrentlyInUse())
				return true;
		}
	}
	return false;
}

Bool scriptMatchesDifficulty(const RA3Script *s)
{
	// 0x56D5C0: the easy / normal / hard marks against the difficulty of the player whose script it is, and of the game's
	// when no player runs it. The game's setting itself is the map start's, not Zero Hour's scripts'.
	if (!s || !RA3CampaignData5::campaignMissionR3On())
		return TRUE;
	GameDifficulty diff = TheScriptEngine ? TheScriptEngine->getGlobalDifficulty() : DIFFICULTY_NORMAL;
	if (scopeOn() && state().currentSidePlayer)
		diff = state().currentSidePlayer->getPlayerDifficulty();
	switch (diff)
	{
		case DIFFICULTY_EASY:
			return s->isEasy();
		case DIFFICULTY_HARD:
			return s->isHard();
		case DIFFICULTY_NORMAL:
		default:
			return s->isNormal();
	}
}

/// 0x82C830 with 1: a team stops what it does, so that a sequential script starts at once
void idleTeam(Team *team)
{
	if (!team)
		return;
	for (DLINK_ITERATOR<Object> it = team->iterate_TeamMemberList(); !it.done(); it.advance())
		if (Object *m = it.cur())
			if (AIUpdateInterface *ai = m->getAIUpdateInterface())
				ai->aiIdle(CMD_FROM_SCRIPT);
}

/// 0x598EF0: behind what the object or the team already has to do. copy (Uprising): of the script, which stays as it is
void appendSequence(const SequentialScript &what, Bool copy = FALSE)
{
	SequentialScript next = what;
	if (!copy)
		next.script->m_sequential = TRUE;
	trace("queue", next.owner, next.script->getName(), next.timesToLoop < 0 ? 0 : next.timesToLoop);
	next.instruction = -1;
	std::vector<SequentialChain> &sequences = state().sequences;
	for (SequentialChain &chain : sequences)
		if (!chain.empty() && chain.front().sameTarget(next))
		{
			chain.push_back(next);
			return;
		}
	sequences.push_back(SequentialChain(1, next));
}

/// 0x59E310: a script marked as sequential whose conditions hold (or not)
void startSequentialScript(RA3Script *s)
{
	if (!evaluateScriptOrConditions(s))
	{
		if (s->getFalseAction())
			s->setActive(FALSE);
		return;
	}
	MapScriptState &st = state();
	if (st.currentSidePlayer)
	{
		SequentialScript run;
		run.script = s;
		run.owner = st.scope;
		run.timesToLoop = s->m_sequentialLoopCount;
		if (s->m_sequentialOnUnit)
		{
			const Object *obj = resolveUnit(s->getRA3SequentialUnit());
			if (!obj)
			{
				s->setActive(FALSE);
				return;
			}
			run.objectID = obj->getID();
		}
		else
		{
			Team *team = resolveTeam(s->getRA3SequentialUnit());
			if (!team)
			{
				s->setActive(FALSE);
				return;
			}
			idleTeam(team);
			run.teamID = team->getID();
		}
		appendSequence(run);
	}
	if (s->isOneShot())
		s->setActive(FALSE);
}

/// 0x594FC0: a script that runs once is switched off after its actions (GGC_RA3_SCRIPT_FIRSTEVAL_OLD=1: before them)
void runActionsOnce(RA3Script *s, const RA3ScriptAction *actions)
{
	if (s->isOneShot() && !firstEvalOn())
		s->setActive(FALSE);
	trace(actions == s->getAction() ? "run" : "else", state().scope, s->getName());
	executeActionChainImmediate(actions);
	if (s->isOneShot())
		s->setActive(FALSE);
}

/** 0x594FC0: the conditions, then the one or the other list of actions. When the conditions name a team (m_conditionTeam) all that is done once
	* for every one there is of it, which is <This Team> meanwhile. A script of the kind that runs once is over, but for the rest of this round, when
	* its conditions hold for one of them; the other list of actions ends it only when there is no such team */
void askForEachTeam(RA3Script *s)
{
	MapScriptState &st = state();
	std::vector<TeamID> teams;
	const TeamPrototype *proto = s->m_conditionTeam.isNotEmpty() ? resolveTeamPrototype(s->m_conditionTeam) : nullptr;
	if (proto != nullptr)
		for (const Team *team : instancesOf(proto))
			teams.push_back(team->getID());
	const Bool eachTeam = !teams.empty();
	if (!eachTeam)
		teams.push_back(TEAM_ID_INVALID);
	const TeamID before = st.conditionTeam;
	for (const TeamID team : teams)
	{
		if (eachTeam && TheTeamFactory->findTeamByID(team) == nullptr)
			continue;		// (its place is empty by now)
		st.conditionTeam = team;
		if (evaluateScriptOrConditions(s))
			runActionsOnce(s, s->getAction());
		else if (s->getFalseAction() != nullptr)
		{
			if (!eachTeam)
				runActionsOnce(s, s->getFalseAction());
			else
			{
				trace("else", st.scope, s->getName());
				executeActionChainImmediate(s->getFalseAction());
			}
		}
	}
	st.conditionTeam = before;
}

/// 0x57F610, before a map's first frame: a script with a pause is asked first in one of the first two seconds, by lot; and which team its
/// conditions name, the last of them, but the first of those there can be several of
void prepareScript(RA3Script *s)
{
	s->m_nextEvalFrame = s->getDelayEvalSeconds() > 0 ? static_cast<UnsignedInt>(GameLogicRandomValue(0, 2 * LOGICFRAMES_PER_SECOND)) : 0;
	AsciiString one, several;
	for (const RA3ScriptOrCondition *clause = s->getOrCondition(); clause; clause = clause->getNextOrCondition())
		for (const RA3ScriptCondition *c = clause->getFirstAndCondition(); c; c = c->getNext())
			for (Int i = 0; i < c->getNumParameters(); ++i)
			{
				if (c->getParameter(i)->getParameterType() != RA3ScriptParameter::TEAM)
					continue;
				const TeamPrototype *proto = resolveTeamPrototype(c->getParameter(i)->getString());
				if (proto == nullptr)
					continue;
				std::string owner, name;
				splitName(c->getParameter(i)->getString().str(), owner, name);
				if (proto->getIsSingleton() || proto->getTemplateInfo()->m_maxInstances < 2)
					one = name.c_str();
				else if (several.isEmpty())
					several = name.c_str();
			}
	s->m_conditionTeam = several.isNotEmpty() ? several : one;
}

void gatherScripts(RA3Script *first, RA3ScriptGroup *groups, std::vector<RA3Script *> &all)
{
	for (RA3Script *s = first; s; s = s->getNext())
		all.push_back(s);
	for (RA3ScriptGroup *g = groups; g; g = g->getNext())
		gatherScripts(g->getScript(), g->getFirstChildGroup(), all);
}

/// 0x5A1AB0: the players' scripts in turn, each player's from the last one read back to the first
void prepareScripts()
{
	if (!preparedOn() || !TheTeamFactory)
		return;
	for (size_t i = 0; i < state().sideScripts.size(); ++i)
	{
		RA3ScriptList *list = state().sideScripts[i].get();
		if (list == nullptr)
			continue;
		const ScopeOfNames scope(sideName(static_cast<Int>(i)));
		std::vector<RA3Script *> all;
		gatherScripts(list->getScript(), list->getScriptGroup(), all);
		std::stable_sort(all.begin(), all.end(), [](const RA3Script *l, const RA3Script *r) { return l->m_number > r->m_number; });
		for (RA3Script *s : all)
			prepareScript(s);
	}
}

/// 0x5A1D60: a script whose turn it is
void runScript(RA3Script *s)
{
	const UnsignedInt now = TheGameLogic->getFrame();
	if (!s->isActive() || !scriptMatchesDifficulty(s) || now < s->m_nextEvalFrame)
		return;
	if (s->getDelayEvalSeconds() > 0)
		s->m_nextEvalFrame = now + static_cast<UnsignedInt>(s->getDelayEvalSeconds() * LOGICFRAMES_PER_SECOND);
	if (sequenceOn() && s->isRA3Sequential())
	{
		startSequentialScript(s);
		return;
	}
	if (sequenceOn() && preparedOn())
	{
		askForEachTeam(s);
		return;
	}
	if (evaluateScriptOrConditions(s))
	{
		if (!sequenceOn() && s->isRA3Sequential() && s->getRA3SequentialUnit().isNotEmpty() && s->getAction() != nullptr)
		{
			MapScriptState &st = state();
			if (s->isOneShot())
				s->setActive(FALSE);
			ActiveSeqRun run;
			run.script = s;
			run.sidePlayer = st.currentSidePlayer;
			run.unitName = s->getRA3SequentialUnit();
			if (resolveUnit(run.unitName) == nullptr)
				run.team = resolveTeam(run.unitName);
			run.nextAction = s->getAction();
			advanceSequentialRun(run);
			if (run.nextAction != nullptr || run.waitKind != ActiveSeqRun::WAIT_NONE)
				st.activeSeqRuns.push_back(run);
			return;
		}
		runActionsOnce(s, s->getAction());
	}
	else if (s->getFalseAction() != nullptr)
	{
		runActionsOnce(s, s->getFalseAction());
	}
}

/// 0x5A1E00: the scripts of a list, without the subroutines
void evaluateAndRunScriptList(RA3Script *head)
{
	if (!TheGameLogic)
		return;
	const Bool events = rauScriptsOn();
	for (RA3Script *s = head; s; s = s->getNext())
	{
		if (s->isSubroutine() || (events && s->getEvent() != -1))
			continue;
		if (!firstEvalOn() && s->m_nextEvalFrame == 0 && s->getDelayEvalSeconds() > 0 && s->isActive() && scriptMatchesDifficulty(s))
			s->m_nextEvalFrame = TheGameLogic->getFrame() + static_cast<UnsignedInt>(s->getDelayEvalSeconds() * LOGICFRAMES_PER_SECOND);
		runScript(s);
	}
	state().lastCreated = INVALID_ID;
}

/// 0x5ADFD0, 0x5ADDA0: a subroutine, or a group that is one; the names in it are its owner's
void callSubroutine(const AsciiString &rawName)
{
	MapScriptState &st = state();
	if (st.subroutineDepth >= 64)		// the original has no end to a subroutine that calls itself
		return;
	const FoundScript found = findScoped(rawName);
	const ScopeOfNames scope(found.owner);
	++st.subroutineDepth;
	if (found.group)
	{
		if (found.group->isSubroutine() && found.group->isActive())
			evaluateAndRunScriptList(found.group->getScript());
	}
	else if (found.script && found.script->isSubroutine())
	{
		runScript(found.script);
	}
	--st.subroutineDepth;
}

const AsciiString &actStr(const RA3ScriptAction *a, Int idx);

/// 0x84BD30: a team wants a gate open, or no longer; the gate counts those that do (once each)
void setTeamNeedsGate(TeamID team, ObjectID gateID, Bool needed)
{
	std::set<ObjectID> &gates = state().teamGates[team];
	if (needed ? !gates.insert(gateID).second : gates.erase(gateID) == 0)
		return;
	if (RA3GateOpenAndCloseBehavior *gate = RA3GateOpenAndCloseBehavior::of(TheGameLogic->findObjectByID(gateID)))
		gate->requestOpen(needed);
}

/// 0x593FC0: GATE_READY, asked by 0x5AE550 for the step itself: a gate that is not on its way, and open if teams need it to be
Bool isGateReadyForScript(const RA3ScriptAction *a)
{
	const RA3GateOpenAndCloseBehavior *gate = RA3GateOpenAndCloseBehavior::of(resolveUnit(actStr(a, 0)));
	return gate && gate->isReady() && (!gate->hasOpenRequests() || gate->isOpen());
}

/// what of a sequential script's target can act, as 0x5AE550 looks at it
struct SequenceTarget
{
	Object *obj = nullptr;
	Team *team = nullptr;

	explicit SequenceTarget(const SequentialScript &run)
	{
		if (run.objectID != INVALID_ID)
			obj = TheGameLogic->findObjectByID(run.objectID);
		if (run.teamID != TEAM_ID_INVALID)
			team = TheTeamFactory->findTeamByID(run.teamID);
	}
	/// 0x805410 / 0x805460: the dead ones do not count
	Bool teamIdle() const
	{
		for (DLINK_ITERATOR<Object> it = team->iterate_TeamMemberList(); !it.done(); it.advance())
			if (it.cur() && !it.cur()->isEffectivelyDead() && isUnitBusyInSequentialScript(it.cur()))
				return FALSE;
		return TRUE;
	}
	/// 0x8054A0
	Bool teamDead() const
	{
		for (DLINK_ITERATOR<Object> it = team->iterate_TeamMemberList(); !it.done(); it.advance())
			if (it.cur() && !it.cur()->isEffectivelyDead())
				return FALSE;
		return TRUE;
	}
	Bool objectHasAI() const { return obj && obj->getAIUpdateInterface() != nullptr; }
	Bool objectIdle() const { return obj->isEffectivelyDead() || !isUnitBusyInSequentialScript(obj); }
};

Bool evaluatesNow(const SequentialScript &run, Player *player);	// RAUScriptEvents.inl

/// 0x5AE550, after the scripts of the frame: every object and team with sequential scripts goes on with the first of
/// them, action by action for as long as it stays idle.
void advanceSequences()
{
	enum { MAX_SPIN = 20 };
	const size_t none = ~static_cast<size_t>(0);
	MapScriptState &st = state();
	std::vector<SequentialChain> &sequences = st.sequences;
	size_t last = none;
	Int spins = 0;
	Int restarts = 0;		// the original can hang on a looping script of instant actions; here it goes on next frame
	for (size_t i = 0; i < sequences.size();)
	{
		if (i == last)
		{
			if (++spins > MAX_SPIN)
			{
				++i;
				restarts = 0;
				continue;
			}
		}
		else
			spins = 0;
		last = i;

		if (sequences[i].empty())
		{
			sequences.erase(sequences.begin() + static_cast<ptrdiff_t>(i));
			last = none;
			restarts = 0;
			continue;
		}
		const SequenceTarget target(sequences[i].front());
		if (!target.obj && !target.team)
		{
			sequences[i].erase(sequences[i].begin());
			last = none;
			continue;
		}
		if (!target.objectHasAI() && !target.team)
		{
			++i;
			restarts = 0;
			continue;
		}
		SequentialScript &run = sequences[i].front();
		if (!evaluatesNow(run, target.obj ? target.obj->getControllingPlayer() : target.team->getControllingPlayer())
			&& (run.framesToWait > 0 || (target.objectHasAI() && !target.objectIdle()) || (target.team && !target.teamIdle())))
		{
			if (run.framesToWait > 0)
				--run.framesToWait;
			++i;
			restarts = 0;
			continue;
		}
		if (run.dontAdvance)
			run.dontAdvance = FALSE;
		else
			++run.instruction;
		const RA3ScriptAction *action = run.script->getAction();
		for (Int k = run.instruction; action && k > 0; --k)
			action = action->getNext();
		if (!action)
		{
			// the end: once more, behind the others, or the next
			SequentialScript again = run;
			if (again.timesToLoop != 0)
			{
				if (again.timesToLoop != -1)
					--again.timesToLoop;
				again.framesToWait = -1;
				again.dontAdvance = FALSE;
				again.instruction = -1;
				sequences[i].push_back(again);
			}
			sequences[i].erase(sequences[i].begin());
			last = none;
			if (++restarts > MAX_SPIN)
			{
				++i;
				restarts = 0;
			}
			continue;
		}

		run.framesToWait = -1;
		const SequentialScript current = run;	// what an action starts can move the vectors
		trace(action->getRA3Name().str(), current.owner, current.script->getName(), current.instruction);
		st.currentSidePlayer = target.obj ? target.obj->getControllingPlayer() : target.team->getControllingPlayer();
		st.conditionTeam = current.teamID;
		st.conditionObject = current.objectID;
		{
			const ScopeOfNames scope(current.owner);
			// (0x5AEA1E) no action: the same step again until the gate is ready; the step's own mark (disabled) is not asked
			if (action->getTemplateId() == 373 && opsOn())
				run.dontAdvance = !isGateReadyForScript(action);
			else if (actionRuns(action))
				executeSingleRA3Action(action, nullptr);
		}
		if (i >= sequences.size() || sequences[i].empty() || !sequences[i].front().sameTarget(current))
		{
			last = none;		// the action stopped it
			continue;
		}
		const SequenceTarget after(current);
		const Bool goesOn = (after.objectHasAI() && after.objectIdle()) || (after.team && after.teamIdle());
		if (!goesOn)
		{
			++i;
			restarts = 0;
			continue;
		}
		const Player *owner = st.currentSidePlayer;
		if ((after.obj && after.obj->isEffectivelyDead())
			|| (after.team && after.teamDead() && (!owner || owner->getDefaultTeam() != after.team)))
		{
			sequences.erase(sequences.begin() + static_cast<ptrdiff_t>(i));
			last = none;
			restarts = 0;
		}
	}
	st.currentSidePlayer = nullptr;
	st.conditionTeam = TEAM_ID_INVALID;
	st.conditionObject = INVALID_ID;
}

/// 0x56D670, 0x56D6C0: the first script of an object or a team waits so many frames after this action
void setSequenceTimer(const SequentialScript &target, Int frames)
{
	for (SequentialChain &chain : state().sequences)
		if (!chain.empty() && chain.front().sameTarget(target))
		{
			chain.front().framesToWait = frames;
			return;
		}
}

/// 0x598280, 0x595690
void stopSequences(const SequentialScript &target)
{
	std::vector<SequentialChain> &sequences = state().sequences;
	for (size_t i = sequences.size(); i-- > 0;)
		if (sequences[i].empty() || sequences[i].front().sameTarget(target))
			sequences.erase(sequences.begin() + static_cast<ptrdiff_t>(i));
}

/// 0x5ADD30: a group that is on and no subroutine: its scripts, then the groups in it
void evaluateAndRunScriptGroupTree(RA3ScriptGroup *grpHead)
{
	RA3ScriptGroup *group = grpHead;
	while (group != nullptr)
	{
		if (group->isActive() && !group->isSubroutine())
		{
			evaluateAndRunScriptList(group->getScript());
			evaluateAndRunScriptGroupTree(group->getFirstChildGroup());
		}
		group = group->getNext();
	}
}

// ---------------------------------------------------------------------------
// Phase T3: All 134 Symbolic RA3 Script Actions & Helpers
// ---------------------------------------------------------------------------

const AsciiString &actStr(const RA3ScriptAction *a, Int idx)
{
	const RA3ScriptParameter *p = (a && idx >= 0 && idx < a->getNumParameters()) ? a->getParameter(idx) : nullptr;
	return p ? p->getString() : AsciiString::TheEmptyString;
}

Int actInt(const RA3ScriptAction *a, Int idx, Int defVal = 0)
{
	const RA3ScriptParameter *p = (a && idx >= 0 && idx < a->getNumParameters()) ? a->getParameter(idx) : nullptr;
	if (!p)
		return defVal;
	if (p->getInt() != 0 || p->getReal() == 0.0f)
		return p->getInt();
	return static_cast<Int>(p->getReal());
}

Real actReal(const RA3ScriptAction *a, Int idx, Real defVal = 0.0f)
{
	const RA3ScriptParameter *p = (a && idx >= 0 && idx < a->getNumParameters()) ? a->getParameter(idx) : nullptr;
	if (!p)
		return defVal;
	if (p->getReal() != 0.0f || p->getInt() == 0)
		return p->getReal();
	return static_cast<Real>(p->getInt());
}

Bool actBool(const RA3ScriptAction *a, Int idx, Bool defVal = FALSE)
{
	const RA3ScriptParameter *p = (a && idx >= 0 && idx < a->getNumParameters()) ? a->getParameter(idx) : nullptr;
	if (!p)
		return defVal;
	return (p->getInt() != 0 || p->getReal() != 0.0f) ? TRUE : FALSE;
}

/// 0x58D8E0: the upgrades and the rank the team's entry asks for (teamUnitUpgradeList1.., teamUnitExperienceLevel1..)
void equipReinforcement(Object *obj, const AsciiString &teamName, Int entry)
{
	TeamsInfo *info = TheSidesList ? TheSidesList->findTeamInfo(teamName) : nullptr;
	if (!info || !TheNameKeyGenerator)
		return;
	AsciiString key;
	Bool exists = FALSE;
	key.format("teamUnitUpgradeList%d", entry + 1);
	AsciiString upgrades = info->getDict()->getAsciiString(TheNameKeyGenerator->nameToKey(key), &exists);
	AsciiString name;
	while (exists && upgrades.nextToken(&name))
		if (const RA3UpgradeTemplate *upgrade = resolveUpgradeTemplate(name.str()))
			RA3ObjectExtension::giveUpgrade(obj, upgrade);
	key.format("teamUnitExperienceLevel%d", entry + 1);
	const Int level = info->getDict()->getInt(TheNameKeyGenerator->nameToKey(key), &exists);
	if (exists && level > 1)
		if (RA3ExperienceTracker *tracker = RA3ObjectExtension::experienceTracker(obj))
			tracker->setMinVeterancyLevel(static_cast<VeterancyLevel>(level - 1), FALSE);
}

/// 0x842FD0: the same script among the generic scripts of the team it was called for
void enableTeamScripts(const std::string &owner, const AsciiString &rawName, Bool enable)
{
	MapScriptState &st = state();
	if (!st.callingTeam || !st.callingTeam->getPrototype())
		return;
	const TeamPrototype *proto = st.callingTeam->getPrototype();
	const auto it = st.protoScripts.find(proto->getID());
	if (it == st.protoScripts.end() || !it->second.retrieved)
		return;
	std::string ignored, name;
	splitName(rawName.str(), ignored, name);
	std::vector<TeamHook> &hooks = st.teamHooks[st.callingTeam->getID()];
	hooks.resize(MAX_GENERIC_SCRIPTS);
	for (Int i = 0; i < MAX_GENERIC_SCRIPTS; ++i)
	{
		ProtoScript &ps = it->second.generic[i];
		if (ps.script && ps.owner == owner && name == ps.script->getName().str())
		{
			hooks[static_cast<size_t>(i)].attempt = enable;
			ps.active = TRUE;
		}
	}
}

void setScriptOrGroupEnabledAllSides(const AsciiString &rawName, Bool enable)
{
	if (!TheSidesList || rawName.isEmpty())
		return;
	if (scopeOn())
	{
		// 0x58B6B0, 0x58B760
		const FoundScript found = findScoped(rawName);
		if (found.group)
			found.group->setActive(enable);
		if (found.script)
			found.script->setActive(enable);
		enableTeamScripts(found.owner, rawName, enable);
		return;
	}
	const std::string targetKey = normalizeScriptKey(rawName);
	for (Int i = 0; i < TheSidesList->getNumSides(); ++i)
	{
		SidesInfo *si = TheSidesList->getSideInfo(i);
		RA3ScriptList *sl = si ? sideScriptList(i) : nullptr;
		if (!sl)
			continue;
		for (RA3Script *s = sl->getScript(); s; s = s->getNext())
		{
			if (normalizeScriptKey(s->getName()) == targetKey)
			{
				s->setActive(enable);
				if (enable && !firstEvalOn())
					s->m_nextEvalFrame = 0;
			}
		}
		setScriptOrGroupEnabledRecursive(sl->getScriptGroup(), targetKey, enable);
	}
}

Relationship parseScriptRelation(const RA3ScriptParameter *p)
{
	if (!p)
		return NEUTRAL;
	const AsciiString &s = p->getString();
	if (s.isNotEmpty())
	{
		if (s.compareNoCase("Enemy") == 0 || s.compareNoCase("Enemies") == 0)
			return ENEMIES;
		if (s.compareNoCase("Friend") == 0 || s.compareNoCase("Allies") == 0 || s.compareNoCase("Ally") == 0)
			return ALLIES;
		if (s.compareNoCase("Neutral") == 0)
			return NEUTRAL;
	}
	switch (p->getInt())
	{
		case RA3ScriptParameter::REL_ENEMY:   return ENEMIES;
		case RA3ScriptParameter::REL_FRIEND:  return ALLIES;
		case RA3ScriptParameter::REL_NEUTRAL:
		default:                     return NEUTRAL;
	}
}

const RA3SpecialPowerTemplate *resolveSpecialPowerTemplate(const char *rawName)
{
	if (!rawName || !*rawName || !TheRA3SpecialPowerStore)
		return nullptr;
	if (const RA3SpecialPowerTemplate *sp = TheRA3SpecialPowerStore->findSpecialPowerTemplate(rawName))
		return sp;
	if (TheSageAssetManager)
	{
		if (const Sage::Asset *a = TheSageAssetManager->find("SpecialPowerTemplate", rawName))
			if (const RA3SpecialPowerTemplate *sp = TheRA3SpecialPowerStore->findSpecialPowerTemplate(a->instanceName()))
				return sp;
	}
	return nullptr;
}

void refreshObjectTeamAppearance(Object *obj)
{
	if (!obj)
		return;
	obj->updateUpgradeModules();
	if (Drawable *draw = obj->getDrawable())
	{
		if (TheGlobalData && TheGlobalData->m_timeOfDay == TIME_OF_DAY_NIGHT)
			draw->setIndicatorColor(obj->getNightIndicatorColor());
		else
			draw->setIndicatorColor(obj->getIndicatorColor());
	}
}

void applyPanelFlagToSingleObject(Object *obj, const AsciiString &flagName, Bool enable)
{
	if (!obj || obj->isEffectivelyDead())
		return;
	if (flagName.compareNoCase("Enabled") == 0)
	{
		obj->setScriptStatus(OBJECT_STATUS_SCRIPT_DISABLED, !enable);
	}
	else if (flagName.compareNoCase("Powered") == 0)
	{
		if (!opsOn())
			obj->setScriptStatus(OBJECT_STATUS_SCRIPT_UNPOWERED, !enable);
		else if (enable == (state().unpowered.count(obj->getID()) != 0))		// 0x75CC80: only a change switches it
		{
			if (enable)
				state().unpowered.erase(obj->getID());
			else
				state().unpowered.insert(obj->getID());
			RA3Player::switchPowerOf(obj);
		}
	}
	else if (flagName.compareNoCase("Indestructible") == 0)
	{
		if (BodyModuleInterface *body = obj->getBodyModule())
			body->setIndestructible(enable);
	}
	else if (flagName.compareNoCase("Unsellable") == 0)
	{
		obj->setScriptStatus(OBJECT_STATUS_SCRIPT_UNSELLABLE, enable);
	}
	else if (flagName.compareNoCase("Selectable") == 0)
	{
		if (obj->isSelectable() != enable)
			obj->setSelectable(enable);
		if (!enable && TheInGameUI && obj->getDrawable() && obj->getDrawable()->isSelected())
			TheInGameUI->deselectDrawable(obj->getDrawable());
	}
	else if (flagName.compareNoCase("AI Recruitable") == 0)
	{
		if (AIUpdateInterface *ai = obj->getAIUpdateInterface())
			ai->setIsRecruitable(enable);
		if (RA3AI::campaignSkirmishAINew() && !RA3AI::skirmishTeamOn())
		{
			if (RA3AIPlayer *ra3ai = RA3AIPlayer::of(obj->getControllingPlayer()))
				ra3ai->transferUnit(obj, enable);
		}
	}
	else if (flagName.compareNoCase("Player Targetable") == 0)
	{
		obj->setScriptStatus(OBJECT_STATUS_SCRIPT_TARGETABLE, enable);
	}
}

void applyStatusChangeToObject(Object *obj, const AsciiString &statusName, Bool on)
{
	if (!obj || obj->isEffectivelyDead() || statusName.isEmpty())
		return;
	MapScriptState &st = state();
	const std::string low = toLowerStr(statusName.str());
	if (on)
		st.customObjectStatuses[obj->getID()].insert(low);
	else
		st.customObjectStatuses[obj->getID()].erase(low);

	RA3WeaponStatuses::set(obj, statusName.str(), on != FALSE);
	if (opsOn() && statusName.compareNoCase("SHROUD_REVEAL_TO_ALL") == 0)	// (0x727370, its case 190: at once)
		obj->handlePartitionCellMaintenance();

	if (statusName.compareNoCase("CANNOT_BE_SOLD") == 0)
	{
		obj->setScriptStatus(OBJECT_STATUS_SCRIPT_UNSELLABLE, on);
	}
	else if (statusName.compareNoCase("NO_ATTACK") == 0)
	{
		obj->setStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_NO_ATTACK), on);
	}
	else if (statusName.compareNoCase("UNSELECTABLE") == 0)
	{
		obj->setSelectable(!on);
	}
	else if (statusName.compareNoCase("NEXT_MOVE_IS_REVERSE") == 0)
	{
		if (AIUpdateInterface *ai = obj->getAIUpdateInterface())
			RA3AIUpdateInterface::fromAI(ai)->setRA3ReverseMove(on);
	}
	else
	{
		const int bit = ObjectStatusMaskType::getSingleBitFromName(statusName.str());
		if (bit >= 0)
			obj->setStatus(MAKE_OBJECT_STATUS_MASK(static_cast<ObjectStatusTypes>(bit)), on);
	}
}

/// 0x59AB00
void closeAreaToHumans(const AsciiString &name, Bool closed)
{
	if (const PolygonTrigger *area = resolveTriggerArea(name))
		static_cast<RA3Pathfinder *>(TheAI->pathfinder())->closeToHumans(area, closed);
}

/// (0x6DDED0, 0x6D92D0) before an order of its own a unit leaves its group, and forgets the rest of its way
void leaveForOwnOrder(Object *u, Bool forgetWay)
{
	if (!opsOn())
		return;
	u->leaveGroup();
	if (forgetWay)
		u->getAIUpdateInterface()->clearWaypointQueue();
}

void applyModelConditionToObject(Object *obj, const AsciiString &condName, Real durationSec, Bool setOn)
{
	if (!obj || obj->isEffectivelyDead() || condName.isEmpty())
		return;
	MapScriptState &st = state();
	const std::string low = toLowerStr(condName.str());
	const int bit = ModelConditionFlags::getSingleBitFromName(condName.str());
	const UnsignedInt now = TheGameLogic ? TheGameLogic->getFrame() : 0;

	if (setOn)
	{
		st.customModelConditions[obj->getID()].insert(low);
		if (durationSec > 0.0f)
		{
			// 0x591000: whole seconds
			const Real frames = opsOn() ? std::floor(durationSec) * LOGICFRAMES_PER_SECOND : std::ceil(durationSec * LOGICFRAMES_PER_SECOND);
			const UnsignedInt expFrame = now + static_cast<UnsignedInt>(frames);
			st.customModelConditionExpirations[obj->getID()] = expFrame;
			if (bit >= 0)
				RA3WeaponStatuses::setTimedCondition(obj, static_cast<ModelConditionFlagType>(bit), expFrame);
		}
		else if (bit >= 0)
		{
			obj->setModelConditionState(static_cast<ModelConditionFlagType>(bit));
		}
	}
	else
	{
		st.customModelConditions[obj->getID()].erase(low);
		if (bit >= 0)
			obj->clearModelConditionState(static_cast<ModelConditionFlagType>(bit));
	}
}

void updateExpiredCustomModelConditions()
{
	if (!TheGameLogic)
		return;
	MapScriptState &st = state();
	if (st.customModelConditionExpirations.empty())
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	for (auto it = st.customModelConditionExpirations.begin(); it != st.customModelConditionExpirations.end();)
	{
		if (now >= it->second)
		{
			st.customModelConditions.erase(it->first);
			it = st.customModelConditionExpirations.erase(it);
		}
		else
		{
			++it;
		}
	}
}

void updateScriptFlashes()
{
	if (!TheGameLogic)
		return;
	MapScriptState &st = state();
	const UnsignedInt now = TheGameLogic->getFrame();
	const bool pulseFrame = (now % LOGICFRAMES_PER_SECOND) == 0;
	if (opsOn())
	{
		if (!pulseFrame && now % LOGICFRAMES_PER_SECOND != LOGICFRAMES_PER_SECOND / 2)
			return;
		for (auto it = st.scriptFlashes.begin(); it != st.scriptFlashes.end();)
		{
			const Object *obj = it->second.left > 0 ? TheGameLogic->findObjectByID(it->first) : nullptr;
			if (!obj)
			{
				it = st.scriptFlashes.erase(it);
				continue;
			}
			RGBColor color;
			color.setFromInt(it->second.color);
			if (Drawable *d = obj->getDrawable())
				d->colorFlash(&color);
			--it->second.left;
			++it;
		}
		return;
	}

	for (auto it = st.scriptFlashUntil.begin(); it != st.scriptFlashUntil.end();)
	{
		if (now >= it->second)
		{
			it = st.scriptFlashUntil.erase(it);
		}
		else
		{
			if (pulseFrame)
				if (Object *o = TheGameLogic->findObjectByID(it->first))
					if (!o->isEffectivelyDead())
						if (Drawable *d = o->getDrawable())
							d->flashAsSelected();
			++it;
		}
	}

	if (pulseFrame)
	{
		for (const auto &kv : st.scriptOutlines)
		{
			if (kv.second != 0 && st.scriptFlashUntil.count(kv.first) == 0)
				if (Object *o = TheGameLogic->findObjectByID(kv.first))
					if (!o->isEffectivelyDead())
						if (Drawable *d = o->getDrawable())
							d->flashAsSelected();
		}
	}
}

void applyReverseMoveIfArmed(Object *u)
{
	if (!u)
		return;
	const MapScriptState &st = state();
	auto it = st.customObjectStatuses.find(u->getID());
	if (it != st.customObjectStatuses.end() && it->second.count("next_move_is_reverse") != 0)
		if (AIUpdateInterface *ai = u->getAIUpdateInterface())
			RA3AIUpdateInterface::fromAI(ai)->setRA3ReverseMove(TRUE);
}

void instantContainObject(Object *passenger, Object *container)
{
	if (!passenger || passenger->isEffectivelyDead() || !container || container->isEffectivelyDead())
		return;
	ContainModuleInterface *cm = container->getContain();
	if (!cm)
		return;
	if (Object *prev = passenger->getContainedBy())
	{
		if (prev == container)
			return;
		if (ContainModuleInterface *prevCm = prev->getContain())
			prevCm->removeFromContain(passenger, TRUE);
	}
	if (AIUpdateInterface *ai = passenger->getAIUpdateInterface())
		ai->aiIdle(CMD_FROM_SCRIPT);
	passenger->setPosition(container->getPosition());
	cm->addToContain(passenger);
}

void setStanceOnObject(Object *u, Int stance)
{
	if (!u || u->isEffectivelyDead())
		return;
	if (RA3StancesBehavior *sb = RA3StancesBehavior::of(u))
	{
		if (sb->setStance(stance))
			return;
	}
	if (AIUpdateInterface *ai = u->getAIUpdateInterface())
		RA3AIUpdateInterface::fromAI(ai)->ra3OrderStance(stance);
}

RadarEventType mapRA3RadarEventType(Int ra3Ev)
{
	switch (ra3Ev)
	{
		case 0:  return RADAR_EVENT_INFORMATION;
		case 1:  return RADAR_EVENT_CONSTRUCTION;
		case 2:  return RADAR_EVENT_UPGRADE;
		case 3:  return RADAR_EVENT_UNDER_ATTACK;
		case 4:  return RADAR_EVENT_INFILTRATION;
		case 5:  return RADAR_EVENT_BEACON_PULSE;
		default: return RADAR_EVENT_INFORMATION;
	}
}

/// 0x844B20: his construction yard, else the dearest of his buildings
const Object *startBuildingOf(const Player *p)
{
	const Object *best = nullptr;
	for (const ObjectID id : RA3GlobalSettings1C::playerObjectSet(p->getPlayerIndex(), 10))
	{
		const Object *obj = TheGameLogic->findObjectByID(id);
		if (!obj || obj->isEffectivelyDead())
			continue;
		if (objectMatchesKindOfName(obj, "CONSTRUCTION_YARD"))
			return obj;
		if (!best || obj->getTemplate()->friend_getBuildCost() > best->getTemplate()->friend_getBuildCost())
			best = obj;
	}
	return best;
}

/// 0x838E60: one who only looks on is no partner's player
Bool plays(const Player *p)
{
	return p && !p->isPlayerObserver();
}

/// 0x849940: of his allies' computers that may, with a commander's personality, and that no one has: the nearest
void chooseCoopPartner(const Player *human)
{
	std::map<Int, Int> &partners = state().coopPartners;
	const Object *home = startBuildingOf(human);
	const Player *chosen = nullptr;
	Real nearest = FLT_MAX;
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
	{
		Player *p = ThePlayerList->getNthPlayer(i);
		const RA3AIPlayer *computer = plays(p) ? RA3AIPlayer::of(p) : nullptr;
		if (!computer || !computer->isCoopAllowed() || !computer->getPersonality() || !computer->getPersonality()->coopPersonality
			|| human->getRelationship(p->getDefaultTeam()) != ALLIES
			|| std::any_of(partners.begin(), partners.end(), [i](const std::pair<const Int, Int> &has) { return has.second == i; }))
			continue;
		const Object *there = startBuildingOf(p);
		Real distance = FLT_MAX;
		if (home && there)
		{
			const Coord3D *a = home->getPosition(), *b = there->getPosition();
			distance = sqr(a->x - b->x) + sqr(a->y - b->y) + sqr(a->z - b->z);
		}
		if (!chosen || nearest > distance)
		{
			chosen = p;
			nearest = distance;
		}
	}
	partners[human->getPlayerIndex()] = chosen ? chosen->getPlayerIndex() : -1;
}

/// 0x844720, 0x859D50: a human player without one looks again every 3 seconds
void updateCoopPartners()
{
	if (!RA3AI::coopPartnerOn())
		return;
	MapScriptState &st = state();
	const UnsignedInt now = TheGameLogic->getFrame();
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
	{
		Player *p = ThePlayerList->getNthPlayer(i);
		if (!plays(p) || p->getPlayerType() != PLAYER_HUMAN || !p->getPlayerTemplate())
			continue;
		const auto has = st.coopPartners.find(i);
		if (has != st.coopPartners.end() && has->second >= 0)
		{
			Player *partner = ThePlayerList->getNthPlayer(has->second);
			const RA3AIPlayer *computer = plays(partner) ? RA3AIPlayer::of(partner) : nullptr;
			if (computer && computer->isCoopAllowed() && p->getRelationship(partner->getDefaultTeam()) == ALLIES)
				continue;
		}
		UnsignedInt &next = st.nextPartnerLook[i];
		if (next > now)
			continue;
		next = now + 3 * LOGICFRAMES_PER_SECOND;
		chooseCoopPartner(p);
	}
}

/// RESET_CAMERA (and Uprising's RESET_CAMERA_AT_OBJECT): there in arguments 1 .. 3 seconds (all of it, easing in, easing out);
/// nc: with that camera's angle and zoom
static void resetCameraTo(const Coord3D *loc, const NamedCamera *nc, const RA3ScriptAction *a)
{
	const Real sec = std::max(0.0f, actReal(a, 1, 0.0f));
	const Int ms = static_cast<Int>(std::round(sec * 1000.0f));
	if (ms > 50)
	{
		TheTacticalView->resetCamera(loc, ms, std::max(0.0f, actReal(a, 2, 0.0f)) * 1000.0f, std::max(0.0f, actReal(a, 3, 0.0f)) * 1000.0f);
		return;
	}
	TheTacticalView->lookAt(loc);
	if (nc)
		TheTacticalView->setAngle(nc->zoom);
	else
		TheTacticalView->setAngleToDefault();
	if (nc && nc->pitch > 0.0f)
		TheTacticalView->setZoom(nc->pitch);
	else
		TheTacticalView->setZoomToDefault();
	if (opsOn())		// 0x5ECF00: all of it, the pitch too, and it follows nobody
	{
		TheTacticalView->setPitchToDefault();
		TheTacticalView->setCameraLock(INVALID_ID);
	}
}

/// a script changes the selection though it is locked: its SELECT_OBJECT and DESELECT do not ask for the lock (0x546C10, 0x543A10)
class ScriptSelects
{
public:
	explicit ScriptSelects(Bool &locked) : m_locked(locked), m_was(locked) { locked = FALSE; }
	~ScriptSelects() { m_locked = m_was; }
	ScriptSelects(const ScriptSelects &) = delete;
	ScriptSelects &operator=(const ScriptSelects &) = delete;
private:
	Bool &m_locked;
	const Bool m_was;
};

ActiveSeqRun::WaitKind executeOldAction(const RA3ScriptAction *a, Coord3D *outWaitGoal);		// RA3ScriptsOldActions.inl

#include "RA3ScriptOps.inl"
#include "RAUScriptOps.inl"

#include "RA3ScriptsOldActions.inl"

ActiveSeqRun::WaitKind executeSingleRA3Action(const RA3ScriptAction *a, Coord3D *outWaitGoal)
{
	if (!a)
		return ActiveSeqRun::WAIT_NONE;
	const AsciiString &sym = a->getRA3Name();
	if (sym.isEmpty() || runCheckedAction(a) || runRauAction(a))
		return ActiveSeqRun::WAIT_NONE;

	MapScriptState &st = state();
	const UnsignedInt now = TheGameLogic ? TheGameLogic->getFrame() : 0;

	// --- 1. Flow, Flags, Timers, Counters, Enable/Disable, Victory/Defeat (14) ---

	if (sym == "VICTORY_SCREEN")
	{
		st.scriptResult = "victory";
		if (RA3CampaignData5::campaignMissionR3On())
			RA3CampaignData5::notifyMissionVictory();
		if (RA3Tutorial::isActive() && RA3Tutorial::state().lesson >= 1)
			RA3Tutorial::setLessonCompleted(RA3Tutorial::state().lesson, true, false);
		if (opsOn())		// 0x58D3E0: it does not end the game; nothing stays selected, EVA is quiet, the computers stop
		{
			if (TheInGameUI)
				TheInGameUI->deselectAllDrawables();
			if (TheEva)
				TheEva->setEvaEnabled(FALSE);
			for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
				if (RA3AIPlayer *computer = RA3AIPlayer::of(ThePlayerList->getNthPlayer(i)))
					computer->setSkirmishAIPaused(TRUE);
		}
		else if (st.pendingExitFrame == 0)
			st.pendingExitFrame = now + 50; // ~3.3s fallback in case QUICKVICTORY does not follow
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "QUICKVICTORY")
	{
		st.scriptResult = "victory";
		if (RA3CampaignData5::campaignMissionR3On())
			RA3CampaignData5::notifyMissionVictory();
		if (RA3Tutorial::isActive() && RA3Tutorial::state().lesson >= 1)
			RA3Tutorial::setLessonCompleted(RA3Tutorial::state().lesson, true, false);
		st.pendingExitFrame = now + 1;
		return ActiveSeqRun::WAIT_NONE;
	}

	// --- 2. Tutorial & Mission HUD Actions (22) ---

	// 0x5916F0, 0x591670: nothing for one that is on its way
	if (sym == "GATE_OPEN" || sym == "GATE_CLOSE")
	{
		if (RA3GateOpenAndCloseBehavior *gate = opsOn() ? RA3GateOpenAndCloseBehavior::of(resolveUnit(actStr(a, 0))) : nullptr)
		{
			if (sym == "GATE_OPEN")
				gate->open();
			else
				gate->close();
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	// 0x591770
	if (sym == "TEAM_NEEDS_OPEN_GATE")
	{
		const Team *team = opsOn() ? resolveTeam(actStr(a, 0)) : nullptr;
		const Object *gate = team ? resolveUnit(actStr(a, 1)) : nullptr;
		if (gate)
			setTeamNeedsGate(team->getID(), gate->getID(), actBool(a, 2));
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "DISABLE_UI_BUILD_BUTTON")
	{
		RA3Tutorial::setDisableBuildButton(actStr(a, 0).str(), actBool(a, 1) != FALSE);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "FLASH_UI_PLAYER_POWER_BUTTON")
	{
		RA3Tutorial::setFlashPowerButton(actStr(a, 0).str(), actBool(a, 1) != FALSE);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "HIDE_UI")
	{
		RA3Tutorial::setUIHidden(true);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "SHOW_UI")
	{
		RA3Tutorial::setUIHidden(false);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "PLACE_AI_BEACON_LOCATION" || sym == "PLACE_AI_BEACON_OBJECT")
	{
		Player *p = resolvePlayer(actStr(a, 0));
		Int bType = actInt(a, 1, 0);
		const AsciiString &bStr = actStr(a, 1);
		if (bStr.compareNoCase("HoldPosition") == 0 || bStr.compareNoCase("HOLD_POSITION") == 0)
			bType = RA3AIPlayer::BEACON_HOLD_POSITION;
		else if (bStr.compareNoCase("HoldObject") == 0 || bStr.compareNoCase("HOLD_OBJECT") == 0)
			bType = RA3AIPlayer::BEACON_HOLD_OBJECT;
		else if (bStr.compareNoCase("Assault") == 0 || bStr.compareNoCase("ASSAULT") == 0)
			bType = RA3AIPlayer::BEACON_ASSAULT;
		if (p)
			st.activeAIBeacons[p->getPlayerIndex()] = 1;
		const Coord3D *locPtr = nullptr;
		ObjectID targetId = INVALID_ID;
		if (sym == "PLACE_AI_BEACON_LOCATION")
		{
			Waypoint *wp = TheTerrainLogic ? TheTerrainLogic->getWaypointByName(actStr(a, 2)) : nullptr;
			if (wp)
				locPtr = wp->getLocation();
		}
		else
		{
			if (Object *u = resolveUnit(actStr(a, 2)))
			{
				targetId = u->getID();
				locPtr = u->getPosition();
			}
		}
		if (locPtr && TheRadar)
			TheRadar->createEvent(locPtr, RADAR_EVENT_BEACON_PULSE);
		if (RA3AI::campaignSkirmishAINew() && (locPtr || targetId != INVALID_ID))
		{
			const Int dir = bType == RA3AIPlayer::BEACON_HOLD_POSITION ? RA3AIPlayer::DIR_HOLD_POSITION
			              : bType == RA3AIPlayer::BEACON_HOLD_OBJECT ? RA3AIPlayer::DIR_HOLD_OBJECT
			              : RA3AIPlayer::DIR_ASSAULT;
			if (RA3AIPlayer *selfAI = RA3AIPlayer::of(p))
				selfAI->setStrategicDirective(dir, bType, locPtr, targetId);
			for (RA3AIPlayer *allyAI : RA3AIPlayer::livePlayers())
			{
				if (!allyAI || allyAI->ownerPlayer() == p || !p || !p->getDefaultTeam())
					continue;
				if (allyAI->isCoopAllowed() && (!RA3AI::coopPartnerOn() || (allyAI->getPersonality() && allyAI->getPersonality()->coopPersonality)) && allyAI->ownerPlayer() && allyAI->ownerPlayer()->getRelationship(p->getDefaultTeam()) == ALLIES)
					allyAI->setStrategicDirective(dir, bType, locPtr, targetId);
			}
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	// --- 3. Camera, Border, Shroud, Fade, Letterbox, Input & Impassable Areas (19) ---

	if (sym == "CAMERA_LOOK_TOWARD_OBJECT")
	{
		if (TheTacticalView)
		{
			if (Object *u = resolveUnit(actStr(a, 0)))
			{
				const Int ms = static_cast<Int>(std::round(std::max(0.0f, actReal(a, 1, 0.0f)) * 1000.0f));
				const Int holdMs = static_cast<Int>(std::round(std::max(0.0f, actReal(a, 2, 0.0f)) * 1000.0f));
				const Real easeInMs = std::max(0.0f, actReal(a, 3, 0.0f)) * 1000.0f;
				const Real easeOutMs = std::max(0.0f, actReal(a, 4, 0.0f)) * 1000.0f;
				TheTacticalView->rotateCameraTowardObject(u->getID(), ms, holdMs, easeInMs, easeOutMs);
			}
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "LOCK_CAMERA_SCROLL")
	{
		st.cameraScrollLocked = actBool(a, 0);
		if (st.cameraScrollLocked && TheLookAtTranslator && TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game())
		{
			const char *uiOld = GGC_LOGIC_ENV("GGC_RA3_UI_INPUT_CAM_LETTERBOX_OLD");
			if (!(uiOld != nullptr && uiOld[0] == '1'))
				TheLookAtTranslator->stopScrolling();
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	// --- 4. Units, Teams, Combat, Movement, Garrison, Abilities, Statuses, Panel Flags & Outlines (53) ---

	if (sym == "TEAM_FACE_NAMED")
	{
		Team *t = resolveTeam(actStr(a, 0));
		Object *target = resolveUnit(actStr(a, 1));
		if (t && target)
		{
			const Coord3D dst = effectiveObjectPosition(target);
			for (DLINK_ITERATOR<Object> iter = t->iterate_TeamMemberList(); !iter.done(); iter.advance())
				if (Object *m = iter.cur())
					if (AIUpdateInterface *ai = m->getAIUpdateInterface())
					{
						leaveForOwnOrder(m, TRUE);
						ai->aiFacePosition(&dst, CMD_FROM_SCRIPT);
					}
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "TEAM_FACE_WAYPOINT")
	{
		Team *t = resolveTeam(actStr(a, 0));
		Waypoint *wp = TheTerrainLogic ? TheTerrainLogic->getWaypointByName(actStr(a, 1)) : nullptr;
		if (t && wp)
		{
			for (DLINK_ITERATOR<Object> iter = t->iterate_TeamMemberList(); !iter.done(); iter.advance())
				if (Object *m = iter.cur())
					if (AIUpdateInterface *ai = m->getAIUpdateInterface())
					{
						leaveForOwnOrder(m, TRUE);		// 0x57D160
						ai->aiFacePosition(wp->getLocation(), CMD_FROM_SCRIPT);
					}
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	// --- 5. Tech/Build/Upgrade/Power Restrictions, Money, Diplomacy & Co-Op AI (20) ---

	if (sym == "SKIRMISH_AI_REBUILD_SYSTEM_SCAN")
	{
		if (RA3AI::campaignSkirmishAINew())
		{
			if (RA3AIPlayer *ra3ai = RA3AIPlayer::of(resolvePlayer(actStr(a, 0))))
				ra3ai->scanRebuildSystem();
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	// --- 6. Audio, Music & Video (6) ---

	// --- 7. Phase 5 Campaign, Reinforcement, Subroutine, HUD, Power & PathMusic Actions (185: 0x5A2B40) ---
	if (campaignScriptsP5On())
	{

		// --- 7A. Subroutines, Sequential Scripts, Counters & Timers ---

		if (sym == "SET_PLAYER_MONEY_TO_COUNTER")
		{
			Player *p = resolvePlayer(actStr(a, 0));
			const std::string cKey = variableKey(actStr(a, 1));
			st.counters[cKey].value = (p && p->getMoney()) ? static_cast<Int>(p->getMoney()->countMoney()) : 0;
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "SET_PLAYER_KILLS_OF_TYPE_TO_COUNTER")
		{
			Player *killer = resolvePlayer(actStr(a, 0));
			const AsciiString &typeOrList = actStr(a, 1);
			const std::string cKey = variableKey(actStr(a, 2));
			Int count = 0;
			if (!killer && opsOn())		// 0x591D60
				return ActiveSeqRun::WAIT_NONE;
			if (killer && typeOrList.isNotEmpty())
			{
				auto it = st.killedTypesByPlayer.find(killer->getPlayerIndex());
				if (it != st.killedTypesByPlayer.end())
				{
					if (typeOrList.startsWithNoCase("_OBJECT LIST_"))
					{
						auto lIt = st.objectLists.find(toLowerStr(typeOrList.str()));
						if (lIt != st.objectLists.end())
							for (const std::string &entry : lIt->second)
							{
								auto cIt = it->second.find(entry);
								if (cIt != it->second.end())
									count += cIt->second;
							}
					}
					else
					{
						auto cIt = it->second.find(RA3Tutorial::normalizeName(typeOrList.str()));
						if (cIt != it->second.end())
							count = cIt->second;
					}
				}
			}
			st.counters[cKey].value = count;
			return ActiveSeqRun::WAIT_NONE;
		}

		// --- 7B. Mission HotSpots, Objectives & HUD Displays ---

		if (sym == "SHOW_MISSION_OBJECTIVE")
		{
			// Retail ScriptOp403 (0x00559E60): only transitions Hidden (0) -> Active (1)
			const AsciiString &oid = actStr(a, 0);
			bool shouldShow = true;
			for (const RA3Tutorial::Objective &ob : RA3Tutorial::state().objectives)
			{
				if (_stricmp(ob.id.c_str(), oid.str()) == 0 && ob.status != RA3Tutorial::OBJECTIVE_HIDDEN)
				{
					shouldShow = false;
					break;
				}
			}
			if (shouldShow)
			{
				const bool emitPopup = TheGameLogic && TheGameLogic->getFrame() > 3;
				RA3Tutorial::setObjectiveStatus(oid.str(), RA3Tutorial::OBJECTIVE_ACTIVE, emitPopup);
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "MARK_MISSION_OBJECTIVE_NOT_COMPLETED")
		{
			// Retail ScriptOp408 (0x00559F60): reverts Completed (2) -> Active (1)
			const AsciiString &oid = actStr(a, 0);
			for (const RA3Tutorial::Objective &ob : RA3Tutorial::state().objectives)
			{
				if (_stricmp(ob.id.c_str(), oid.str()) == 0 && ob.status == RA3Tutorial::OBJECTIVE_COMPLETED)
				{
					RA3Tutorial::setObjectiveStatus(oid.str(), RA3Tutorial::OBJECTIVE_ACTIVE, false);
					break;
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "ENABLE_COUNTDOWN_TIMER_DISPLAY")
		{
			RA3Tutorial::setCountdownTimerDisplayEnabled(true);
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "DISABLE_COUNTDOWN_TIMER_DISPLAY")
		{
			RA3Tutorial::setCountdownTimerDisplayEnabled(false);
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "FLASH_JOYPAD_COMMANDBAR_BUTTON" || sym == "FLASH_JOYPAD_HUD_FIXED_ELEMENT"
		    || sym == "DISABLE_JOYPAD_COMMANDBAR_BUTTON" || sym == "CAMPAIGN_CREATE_AUTO_SAVE"
		    || sym == "OPTIONS_SET_OCCLUSION_MODE")
		{
			// Joypad UI elements are Xbox 360 controller prompts (no-op on PC UI); autosave/occlusion non-fatal checkpoints.
			return ActiveSeqRun::WAIT_NONE;
		}

		// --- 7C. Spawning, Reinforcements, References, Health, Damage, Kill, Sell & Status ---

		if (sym == "PLAYER_KILL")
		{
			if (Player *p = resolvePlayer(actStr(a, 0)))
				p->killPlayer();
			return ActiveSeqRun::WAIT_NONE;
		}

		// --- 7D. Movement, Attack, Guard, Hunt, Garrison, Teleport & Abilities ---

		if (sym == "UNIT_GUARD_AREA")
		{
			Object *u = resolveUnit(actStr(a, 0));
			PolygonTrigger *trig = resolveTriggerArea(actStr(a, 1));
			if (u && trig)
				if (AIUpdateInterface *ai = u->getAIUpdateInterface())
					ai->aiGuardArea(trig, GUARDMODE_NORMAL, CMD_FROM_SCRIPT);
			return ActiveSeqRun::WAIT_NONE;
		}

		// --- 7E. Player Economy, Power, Special Powers, Diplomacy, Tech & AI Directives ---

		if (sym == "PLAYER_TOGGLE_SKIRMISH_AI")
		{
			if (Player *p = resolvePlayer(actStr(a, 0)))
			{
				const Bool enable = actBool(a, 1);
				if (enable)
					st.skirmishAIActivePlayers.insert(p->getPlayerIndex());
				else
					st.skirmishAIActivePlayers.erase(p->getPlayerIndex());
				if (RA3AI::campaignSkirmishAINew())
				{
					if (RA3AIPlayer *ra3ai = RA3AIPlayer::of(p))
						ra3ai->setSkirmishAIPaused(!enable);
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "SKIRMISH_AI_CLEAR_ENEMY_PLAYER_PRIORITY")
		{
			Player *aiP = resolvePlayer(actStr(a, 0));
			Player *enemyP = resolvePlayer(actStr(a, 1));
			if (aiP && enemyP)
			{
				st.aiEnemyPriorities[aiP->getPlayerIndex()].erase(enemyP->getPlayerIndex());
				if (RA3AI::campaignSkirmishAINew())
				{
					if (RA3AIPlayer *ra3ai = RA3AIPlayer::of(aiP))
						ra3ai->clearEnemyPriority(enemyP->getPlayerIndex());
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "SKIRMISH_AI_SET_ALL_ENEMY_PLAYERS_PRIORITIES")
		{
			Player *aiP = resolvePlayer(actStr(a, 0));
			const Int prio = actInt(a, 1, 0);
			if (aiP && ThePlayerList)
			{
				for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
					if (Player *other = ThePlayerList->getNthPlayer(i))
						if (other != aiP && aiP->getRelationship(other->getDefaultTeam()) == ENEMIES)
							st.aiEnemyPriorities[aiP->getPlayerIndex()][other->getPlayerIndex()] = prio;
				if (RA3AI::campaignSkirmishAINew())
				{
					if (RA3AIPlayer *ra3ai = RA3AIPlayer::of(aiP))
						ra3ai->setAllEnemyPriorities(prio);
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "SKIRMISH_AI_CLEAR_ALL_ENEMY_PLAYERS_PRIORITIES")
		{
			if (Player *aiP = resolvePlayer(actStr(a, 0)))
			{
				st.aiEnemyPriorities.erase(aiP->getPlayerIndex());
				if (RA3AI::campaignSkirmishAINew())
				{
					if (RA3AIPlayer *ra3ai = RA3AIPlayer::of(aiP))
						ra3ai->clearAllEnemyPriorities();
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "SKIRMISH_AI_USE_AUTOMATIC_ENEMY_PLAYER_PRIORITY_SCHEME")
		{
			if (Player *aiP = resolvePlayer(actStr(a, 0)))
			{
				st.aiPrioritySchemes[aiP->getPlayerIndex()] = actStr(a, 1).str();
				if (RA3AI::campaignSkirmishAINew())
				{
					if (RA3AIPlayer *ra3ai = RA3AIPlayer::of(aiP))
					{
						const Int mode = RA3AI::enemyPrioNew() ? RA3AIPlayer::ra3EnemyModeOf(actStr(a, 1).str()) : -1;
						if (mode >= 0 || !RA3AI::enemyPrioNew())	// (583EA0: an unknown scheme changes nothing)
							ra3ai->useAutomaticEnemyPriorityScheme(mode);
					}
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "SKIRMISH_AI_CONSIDER_ENEMY_WHEN_BUILDING" || sym == "SKIRMISH_AI_DONT_CONSIDER_ENEMY_WHEN_BUILDING")
		{
			if (RA3AI::campaignSkirmishAINew())
			{
				Player *aiP = resolvePlayer(actStr(a, 0));
				Player *enemyP = resolvePlayer(actStr(a, 1));
				if (RA3AIPlayer *ra3ai = RA3AIPlayer::of(aiP))
					if (enemyP)
						ra3ai->setConsiderEnemyWhenBuilding(enemyP->getPlayerIndex(), sym == "SKIRMISH_AI_CONSIDER_ENEMY_WHEN_BUILDING");
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "SKIRMISH_AI_CONSIDER_ALL_ENEMIES_WHEN_BUILDING")
		{
			if (RA3AI::campaignSkirmishAINew())
			{
				if (RA3AIPlayer *ra3ai = RA3AIPlayer::of(resolvePlayer(actStr(a, 0))))
					ra3ai->considerAllEnemiesWhenBuilding();
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "PLAYER_AI_CHANGEBASEBUILDER" || sym == "PLAYER_AI_CHANGEUNITBUILDER"
		    || sym == "PLAYER_AI_CHANGETEAMBUILDER" || sym == "PLAYER_AI_CHANGE_ECONOMY_MANAGER"
		    || sym == "PLAYER_AI_CHANGESCIENCEUPGRADER" || sym == "PLAYER_AI_CHANGEUNITUPGRADER"
		    || sym == "PLAYER_AI_CHANGEWALLBUILDER" || sym == "PLAYER_AI_CHANGETACTICAL")
		{
			if (RA3AI::campaignSkirmishAINew())
			{
				if (RA3AIPlayer *ra3ai = RA3AIPlayer::of(resolvePlayer(actStr(a, 0))))
				{
					Int mgr = -1;
					if (sym == "PLAYER_AI_CHANGEBASEBUILDER") mgr = RA3AIPlayer::MGR_BASE_BUILDER;
					else if (sym == "PLAYER_AI_CHANGE_ECONOMY_MANAGER") mgr = RA3AIPlayer::MGR_ECONOMY_BUILDER;
					else if (sym == "PLAYER_AI_CHANGEUNITUPGRADER") mgr = RA3AIPlayer::MGR_UNIT_UPGRADER;
					else if (sym == "PLAYER_AI_CHANGESCIENCEUPGRADER") mgr = RA3AIPlayer::MGR_SCIENCE_UPGRADER;
					else if (sym == "PLAYER_AI_CHANGETACTICAL") mgr = RA3AIPlayer::MGR_TACTICAL;
					else if (sym == "PLAYER_AI_CHANGETEAMBUILDER") mgr = RA3AIPlayer::MGR_TEAM_BUILDER;
					else if (sym == "PLAYER_AI_CHANGEUNITBUILDER") mgr = RA3AIPlayer::MGR_UNIT_BUILDER;
					else if (sym == "PLAYER_AI_CHANGEWALLBUILDER") mgr = RA3AIPlayer::MGR_WALL_BUILDER;
					if (mgr >= 0)
						ra3ai->setManagerEnabled(mgr, actBool(a, 1, TRUE));
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		// --- 7F. Camera, Radar, Shroud & Map Reveal ---

		if (sym == "PLAYER_CAMERA_TETHER_NAMED")
		{
			Player *p = resolvePlayer(actStr(a, 0));
			if (TheTacticalView && (!p || p->isLocalPlayer()))
			{
				if (Object *u = resolveUnit(actStr(a, 1)))
				{
					TheTacticalView->setCameraLock(u->getID());
					TheTacticalView->setSnapMode(View::LOCK_TETHER, actReal(a, 3, 0.0f));
					if (actBool(a, 2))
						TheTacticalView->snapToCameraLock();
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		// --- 7G. PathMusic Dynamic System, Dialog, EVA, Sound & Video ---

		if (sym == "PATH_MUSIC_ENABLE_DYNAMIC_SYSTEM")
		{
			// IDA 0x556630: enables default dynamic state system
			RA3AudioSettings4::enableDefaultDynamicSystem();
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "MUSIC_SET_VOLUME")
		{
			if (TheAudio)
			{
				const Real raw = actReal(a, 0, 100.0f);
				const Real vol = std::max(0.0f, std::min(1.0f, raw > 1.0f ? raw / 100.0f : raw));
				TheAudio->setVolume(vol, AudioAffect_Music);
			}
			return ActiveSeqRun::WAIT_NONE;
		}

	}

	return executeOldAction(a, outWaitGoal);
}

// ---------------------------------------------------------------------------
// Phase T1 Chunk & Library Parsers
// ---------------------------------------------------------------------------

Bool ParseSingleLibraryMapsSubChunk(DataChunkInput &file, DataChunkInfo *info, void *userData)
{
	LibraryListsBuffer *buf = static_cast<LibraryListsBuffer *>(userData);
	std::vector<AsciiString> list;
	if (info->version >= 1 && !file.atEndOfChunk())
	{
		const Int count = file.readInt();
		for (Int i = 0; i < count && !file.atEndOfChunk(); ++i)
		{
			AsciiString path = file.readAsciiString();
			if (path.isNotEmpty())
				list.push_back(path);
		}
	}
	if (buf)
		buf->perSide.push_back(list);
	return TRUE;
}

void collectGroupScriptNames(RA3ScriptGroup *grp, std::set<std::string> &names, Bool *foundRA3 = nullptr)
{
	for (RA3ScriptGroup *g = grp; g; g = g->getNext())
	{
		for (RA3Script *s = g->getScript(); s; s = s->getNext())
		{
			names.insert(toLowerStr(s->getName().str()));
			if (foundRA3)
			{
				for (const RA3ScriptOrCondition *orC = s->getOrCondition(); orC && !*foundRA3; orC = orC->getNextOrCondition())
					for (const RA3ScriptCondition *c = orC->getFirstAndCondition(); c; c = c->getNext())
						if (c->getRA3Name().isNotEmpty())
						{
							*foundRA3 = TRUE;
							break;
						}
				for (const RA3ScriptAction *a = s->getAction(); a && !*foundRA3; a = a->getNext())
					if (a->getRA3Name().isNotEmpty())
						*foundRA3 = TRUE;
			}
		}
		if (g->getFirstChildGroup())
			collectGroupScriptNames(g->getFirstChildGroup(), names, foundRA3);
	}
}

void collectListScriptNames(RA3ScriptList *sl, std::set<std::string> &names, Bool *foundRA3 = nullptr)
{
	if (!sl)
		return;
	for (RA3Script *s = sl->getScript(); s; s = s->getNext())
	{
		names.insert(toLowerStr(s->getName().str()));
		if (foundRA3)
		{
			for (const RA3ScriptOrCondition *orC = s->getOrCondition(); orC && !*foundRA3; orC = orC->getNextOrCondition())
				for (const RA3ScriptCondition *c = orC->getFirstAndCondition(); c; c = c->getNext())
					if (c->getRA3Name().isNotEmpty())
					{
						*foundRA3 = TRUE;
						break;
					}
			for (const RA3ScriptAction *a = s->getAction(); a && !*foundRA3; a = a->getNext())
				if (a->getRA3Name().isNotEmpty())
					*foundRA3 = TRUE;
		}
	}
	collectGroupScriptNames(sl->getScriptGroup(), names, foundRA3);
}

/// Takes a library's scripts out of its lists into the side's, but for those the side has a script of the same name of
/// already: that is how a map replaces a library's "(OVERRIDE ME)" scripts.
void takeScripts(std::unique_ptr<RA3Script> from, std::set<std::string> &existingNames, const std::function<void(std::unique_ptr<RA3Script>)> &add)
{
	MapScriptState &st = state();
	while (from)
	{
		std::unique_ptr<RA3Script> one = std::move(from);
		from = std::move(one->m_next);
		if (existingNames.insert(toLowerStr(one->getName().str())).second)
		{
			++st.libraryScriptsMerged;
			add(std::move(one));
		}
		else
			++st.libraryScriptsOverridden;
	}
}

std::unique_ptr<RA3ScriptGroup> filterGroup(std::unique_ptr<RA3ScriptGroup> group, std::set<std::string> &existingNames)
{
	std::unique_ptr<RA3Script> scripts = std::move(group->m_script);
	takeScripts(std::move(scripts), existingNames, [&group](std::unique_ptr<RA3Script> one) { group->addScript(std::move(one)); });
	std::unique_ptr<RA3ScriptGroup> child = std::move(group->m_firstChild);
	while (child)
	{
		std::unique_ptr<RA3ScriptGroup> one = std::move(child);
		child = std::move(one->m_next);
		one = filterGroup(std::move(one), existingNames);
		if (one->getScript() || one->getFirstChildGroup())
			group->addChildGroup(std::move(one));
	}
	return group;
}

struct LibraryContents
{
	LibraryListsBuffer *libraries;
	std::vector<std::unique_ptr<RA3ScriptList> > *scripts;
};

Bool ParseNestedLibraryMapListsChunk(DataChunkInput &file, DataChunkInfo *info, void *userData)
{
	file.registerParser("LibraryMaps", info->label, ParseSingleLibraryMapsSubChunk);
	return file.parse(static_cast<LibraryContents *>(userData)->libraries);
}

Bool ParseLibraryScriptsChunk(DataChunkInput &file, DataChunkInfo *info, void *userData)
{
	return RA3ScriptList::ParsePlayerScriptsList(file, info, static_cast<LibraryContents *>(userData)->scripts);
}

void mergeLibraryIntoSide(Int sideIndex, const AsciiString &rawLibPath, std::set<std::string> &visitedLibs,
                          std::set<std::string> &existingNames)
{
	const std::string vfsPath = normalizeLibraryVfsPath(rawLibPath);
	if (vfsPath.empty() || !visitedLibs.insert(vfsPath).second)
		return;

	CachedFileInputStream libStream;
	if (!libStream.open(AsciiString(vfsPath.c_str())))
	{
		fprintf(stderr, "[ra3scripts] library map not found in VFS: %s\n", vfsPath.c_str());
		return;
	}

	LibraryListsBuffer nestedLibs;
	std::vector<std::unique_ptr<RA3ScriptList> > libScripts;
	try
	{
		DataChunkInput libFile(&libStream);
		if (libFile.isValidFileType())
		{
			libFile.registerParser("LibraryMapLists", AsciiString::TheEmptyString, ParseNestedLibraryMapListsChunk);
			libFile.registerParser("PlayerScriptsList", AsciiString::TheEmptyString, ParseLibraryScriptsChunk);
			LibraryContents contents{ &nestedLibs, &libScripts };
			libFile.parse(&contents);
		}
		libStream.close();
	}
	catch (...)
	{
		libStream.close();
		fprintf(stderr, "[ra3scripts] exception while reading library map: %s\n", vfsPath.c_str());
		return;
	}

	for (const std::vector<AsciiString> &sideLibs : nestedLibs.perSide)
		for (const AsciiString &nestedPath : sideLibs)
			mergeLibraryIntoSide(sideIndex, nestedPath, visitedLibs, existingNames);

	RA3ScriptList *dstList = sideScriptList(sideIndex);
	if (!dstList)
		return;
	++state().librariesMerged;
	for (std::unique_ptr<RA3ScriptList> &srcList : libScripts)
	{
		takeScripts(std::move(srcList->m_script), existingNames, [dstList](std::unique_ptr<RA3Script> one) { dstList->addScript(std::move(one)); });
		std::unique_ptr<RA3ScriptGroup> group = std::move(srcList->m_group);
		while (group)
		{
			std::unique_ptr<RA3ScriptGroup> one = std::move(group);
			group = std::move(one->m_next);
			one = filterGroup(std::move(one), existingNames);
			if (one->getScript() || one->getFirstChildGroup())
				dstList->addGroup(std::move(one));
		}
	}
}

void scanScriptAssets(RA3Script *s, std::set<std::string> &objs, std::set<std::string> &upgrades)
{
	for (; s; s = s->getNext())
	{
		for (const RA3ScriptOrCondition *orC = s->getOrCondition(); orC; orC = orC->getNextOrCondition())
			for (const RA3ScriptCondition *c = orC->getFirstAndCondition(); c; c = c->getNext())
				for (Int i = 0; i < c->getNumParameters(); ++i)
					if (const RA3ScriptParameter *p = c->getParameter(i))
					{
						const Int pt = static_cast<Int>(p->getParameterType());
						if ((pt == RA3ScriptParameter::OBJECT_TYPE || pt == 61) && p->getString().isNotEmpty()
						    && !isObjectListName(p->getString()))
							objs.insert(p->getString().str());
						else if (pt == RA3ScriptParameter::UPGRADE && p->getString().isNotEmpty())
							upgrades.insert(p->getString().str());
					}
		for (const RA3ScriptAction *actHead : {s->getAction(), s->getFalseAction()})
			for (const RA3ScriptAction *a = actHead; a; a = a->getNext())
				for (Int i = 0; i < a->getNumParameters(); ++i)
					if (const RA3ScriptParameter *p = a->getParameter(i))
					{
						const Int pt = static_cast<Int>(p->getParameterType());
						if ((pt == RA3ScriptParameter::OBJECT_TYPE || pt == 61) && p->getString().isNotEmpty()
						    && !isObjectListName(p->getString()))
							objs.insert(p->getString().str());
						else if (pt == RA3ScriptParameter::UPGRADE && p->getString().isNotEmpty())
							upgrades.insert(p->getString().str());
					}
	}
}

void scanGroupAssets(RA3ScriptGroup *g, std::set<std::string> &objs, std::set<std::string> &upgrades)
{
	for (; g; g = g->getNext())
	{
		scanScriptAssets(g->getScript(), objs, upgrades);
		if (g->getFirstChildGroup())
			scanGroupAssets(g->getFirstChildGroup(), objs, upgrades);
	}
}

} // namespace

// ---------------------------------------------------------------------------
// Public API
// ---------------------------------------------------------------------------

void reset()
{
	clearRuntimeState(state());
}

void beginLogicalMapLoad()
{
	MapScriptState &st = state();
	st.namedCameras.clear();
	st.libraryLists.perSide.clear();
	st.sideScripts.clear();
	st.borders.clear();
	st.hasRA3 = FALSE;
	st.librariesMerged = 0;
	st.libraryScriptsMerged = 0;
	st.libraryScriptsOverridden = 0;
	clearRuntimeState(st);
}

void finishLogicalMapLoad()
{
	if (!TheSidesList)
		return;
	MapScriptState &st = state();
	const Int numSides = TheSidesList->getNumSides();
	for (Int i = 0; i < numSides; ++i)
	{
		std::set<std::string> existingNames;
		Bool foundRA3 = FALSE;
		collectListScriptNames(sideScriptList(i), existingNames, &foundRA3);
		if (foundRA3)
			st.hasRA3 = TRUE;
		if (i < static_cast<Int>(st.libraryLists.perSide.size()) && !st.libraryLists.perSide[i].empty())
		{
			std::set<std::string> visitedLibs;
			for (const AsciiString &libPath : st.libraryLists.perSide[i])
				mergeLibraryIntoSide(i, libPath, visitedLibs, existingNames);
			collectListScriptNames(sideScriptList(i), existingNames, &foundRA3);
			if (foundRA3)
				st.hasRA3 = TRUE;
		}
	}
	TheSidesList->validateSides();
	if (TheGlobalData && TheGlobalData->m_ra3Only && (st.hasRA3 || !st.namedCameras.empty()))
		reportLoadedScripts();
}

Bool ParseTopLevelPlayerScriptsChunk(DataChunkInput &file, DataChunkInfo *info, void *userData)
{
	(void)userData;
	state().sideScripts.clear();
	if (!RA3ScriptList::ParsePlayerScriptsList(file, info, &state().sideScripts))
		return FALSE;
	if (TheSidesList)
		TheSidesList->validateSides();
	return TRUE;
}

Bool ParseLibraryMapListsChunk(DataChunkInput &file, DataChunkInfo *info, void *userData)
{
	(void)userData;
	state().libraryLists.perSide.clear();
	file.registerParser("LibraryMaps", info->label, ParseSingleLibraryMapsSubChunk);
	return file.parse(&state().libraryLists);
}

Bool ParseMissionObjectivesChunk(DataChunkInput &file, DataChunkInfo *info, void *userData)
{
	(void)userData;
	if (info->version < 3)
		return TRUE;
	const Int count = file.readInt();
	if (count > 0 && TheGlobalData && TheGlobalData->m_ra3Only && !RA3Tutorial::isActive())
	{
		const std::string curMap = toLowerStr(RA3Game::originalMap(TheGlobalData->m_mapName).str());
		int matched = 0;
		for (const RA3Tutorial::Lesson &l : RA3Tutorial::lessons(false))
		{
			const std::string lm = toLowerStr(l.map.c_str());
			if (!lm.empty() && curMap.find(lm) != std::string::npos)
			{
				matched = l.index;
				break;
			}
		}
		RA3Tutorial::setActive(true, matched);
	}
	for (Int i = 0; i < count && !file.atEndOfChunk(); ++i)
	{
		const AsciiString id = file.readAsciiString();
		const AsciiString titleKey = file.readAsciiString();
		const AsciiString descKey = file.readAsciiString();
		const Bool isBonus = (file.readByte() != 0);
		const Int category = file.readInt();
		const char *catName = "Attack";
		switch (category)
		{
			case 0: catName = "Attack"; break;
			case 1: catName = "Defend"; break;
			case 2: catName = "Capture"; break;
			case 3: catName = "Build"; break;
			case 4: catName = "Move"; break;
			default: catName = "Attack"; break;
		}
		if (TheGlobalData && TheGlobalData->m_ra3Only)
			RA3Tutorial::defineObjective(id.str(), titleKey.str(), descKey.str(), catName, isBonus != FALSE, /*initialActive=*/true);
	}
	return TRUE;
}

Bool ParseMissionHotSpotsChunk(DataChunkInput &file, DataChunkInfo *info, void *userData)
{
	(void)userData;
	if (info->version < 1)
		return TRUE;
	const Int count = file.readInt();
	for (Int i = 0; i < count && !file.atEndOfChunk(); ++i)
	{
		const AsciiString id = file.readAsciiString();
		const AsciiString titleKey = file.readAsciiString();
		const AsciiString descKey = file.readAsciiString();
		if (TheGlobalData && TheGlobalData->m_ra3Only)
			RA3Tutorial::defineHotSpot(id.str(), titleKey.str(), descKey.str());
	}
	return TRUE;
}

Bool ParseNamedCamerasChunk(DataChunkInput &file, DataChunkInfo *info, void *userData)
{
	(void)userData;
	if (info->version < 2)
		return TRUE;
	MapScriptState &st = state();
	const Int count = file.readInt();
	for (Int i = 0; i < count && !file.atEndOfChunk(); ++i)
	{
		NamedCamera cam;
		cam.lookAt.x = file.readReal();
		cam.lookAt.y = file.readReal();
		cam.lookAt.z = file.readReal();
		cam.name = file.readAsciiString();
		cam.pitch = file.readReal();	// (0x5D5BB0: this order)
		cam.roll = file.readReal();
		cam.yaw = file.readReal();
		cam.zoom = file.readReal();
		cam.fovRadians = file.readReal();
		cam.height = file.readReal();
		st.namedCameras.push_back(cam);
	}
	return TRUE;
}

Bool ParseBuildListsChunk(DataChunkInput &file, DataChunkInfo *info, void *userData)
{
	(void)userData;
	if (info->version < 1)
		return TRUE;
	const Int numSides = file.readInt();
	for (Int i = 0; i < numSides && !file.atEndOfChunk(); ++i)
	{
		/* AsciiString playerTemplate = */ file.readAsciiString();
		const Int numBuildings = file.readInt();
		if (numBuildings > 0)
			break;
	}
	return TRUE;
}

void setMapBorders(const std::vector<IRegion2D> &borders)
{
	state().borders = borders;
	state().activeBorder = 0;
}

void switchMapBorder(Int borderIndex)
{
	MapScriptState &st = state();
	if (borderIndex < 0 || borderIndex >= static_cast<Int>(st.borders.size()))
		return;
	const IRegion2D &b = st.borders[borderIndex];
	if (b.hi.x <= b.lo.x || b.hi.y <= b.lo.y)
		return;
	if (mapBordersOn())
	{
		// (85FF10, E1) the one that is on already: nothing
		if (borderIndex == st.activeBorder)
			return;
		st.activeBorder = borderIndex;
		RA3PartitionManager::get()->noteMapArea();	// (995260, before 6FC1A0)
		std::vector<Object *> all;
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
			all.push_back(obj);
		for (Object *obj : all)
		{
			obj->friend_noteMapArea();	// (6FC1A0)
			if (TheRadar)
				TheRadar->removeObject(obj);
		}
		if (TheRadar)
		{
			TheRadar->newMap(TheTerrainLogic);
			for (Object *obj : all)
				TheRadar->addObject(obj);
		}
		ThePartitionManager->refreshShroudForLocalPlayer();
		if (TheTacticalView)
			TheTacticalView->forceCameraAreaConstraintRecalc();
		return;
	}
	st.activeBorder = borderIndex;
	if (TheTacticalView)
		TheTacticalView->forceCameraAreaConstraintRecalc();
}

Int activeMapBorderIndex()
{
	return state().activeBorder;
}

Bool mapBordersOn()
{
	return RA3Pathfinder::ra3Rules4Game() && scriptSwitchOn(GGC_LOGIC_ENV("GGC_RA3_MAP_BORDER_OLD"));
}

Bool placeMapArea(Region3D &extent, Bool all)
{
	const MapScriptState &st = state();
	Region3D area;
	if (st.borders.empty() || !mapBordersOn())
		return FALSE;
	if (!all)
	{
		if (!mapBorderWorldRegion(st.activeBorder, area))
			return FALSE;
		extent.lo.x = area.lo.x;
		extent.lo.y = area.lo.y;
		extent.hi.x = area.hi.x;
		extent.hi.y = area.hi.y;
		return TRUE;
	}
	// (5C6290, E1) from the origin to the farthest corner (the original's also to what lies before the origin: our pathfinder's
	// and partition's cells begin there)
	for (size_t i = 0; i < st.borders.size(); ++i)
		if (mapBorderWorldRegion(static_cast<Int>(i), area))
		{
			extent.hi.x = std::max(extent.hi.x, area.hi.x);
			extent.hi.y = std::max(extent.hi.y, area.hi.y);
		}
	return TRUE;
}

Bool activeMapBorderWorldRegion(Region3D &out)
{
	const MapScriptState &st = state();
	if (st.activeBorder <= 0 && !mapBordersOn())
		return FALSE;
	return mapBorderWorldRegion(st.activeBorder, out);
}

Bool mapBorderWorldRegion(Int index, Region3D &out)
{
	const MapScriptState &st = state();
	if (index < 0 || index >= static_cast<Int>(st.borders.size()))
		return FALSE;
	const IRegion2D &b = st.borders[index];
	if (b.hi.x <= b.lo.x || b.hi.y <= b.lo.y)
		return FALSE;
	out.lo.x = static_cast<Real>(b.lo.x * MAP_XY_FACTOR);
	out.lo.y = static_cast<Real>(b.lo.y * MAP_XY_FACTOR);
	out.lo.z = 0.0f;
	out.hi.x = static_cast<Real>(b.hi.x * MAP_XY_FACTOR);
	out.hi.y = static_cast<Real>(b.hi.y * MAP_XY_FACTOR);
	out.hi.z = 0.0f;
	return TRUE;
}

const NamedCamera *findNamedCamera(const AsciiString &name)
{
	if (name.isEmpty())
		return nullptr;
	const std::vector<NamedCamera> &cams = state().namedCameras;
	for (const NamedCamera &c : cams)
		if (c.name == name)
			return &c;
	for (const NamedCamera &c : cams)
		if (c.name.compareNoCase(name.str()) == 0)
			return &c;
	return nullptr;
}

Bool isPositionHumanImpassable(const Coord3D &pos)
{
	const MapScriptState &st = state();
	if (st.activeImpassableAreas.empty() || opsOn())		// (0x696FC0: the paths themselves do not go there)
		return FALSE;
	for (const std::string &areaName : st.activeImpassableAreas)
	{
		PolygonTrigger *trig = resolveTriggerArea(AsciiString(areaName.c_str()));
		if (trig && isPointInsideTrigger(pos, trig))
			return TRUE;
	}
	return FALSE;
}

Bool isCameraScrollLocked()
{
	return state().cameraScrollLocked;
}

Bool isSelectionLocked()
{
	return state().selectionLocked;
}

Bool isUpperSidebarHidden()
{
	return state().upperSidebarHidden;
}

unsigned scriptOutlineOf(const Object *obj)
{
	if (!obj)
		return 0;
	const MapScriptState &st = state();
	auto it = st.scriptOutlines.find(obj->getID());
	return (it != st.scriptOutlines.end()) ? it->second : 0;
}

Bool isBuildingAllowedForPlayer(const Player *player, const ThingTemplate *tmpl)
{
	if (!player || !tmpl)
		return TRUE;
	const MapScriptState &st = state();
	auto it = st.disallowedBuildings.find(player->getPlayerIndex());
	if (it == st.disallowedBuildings.end() || it->second.empty())
		return TRUE;
	const std::string norm = RA3Tutorial::normalizeName(tmpl->getName().str());
	return it->second.count(norm) == 0 ? TRUE : FALSE;
}

Bool isUpgradeAllowedForPlayer(const Player *player, const RA3UpgradeTemplate *upg)
{
	if (!player || !upg)
		return TRUE;
	const MapScriptState &st = state();
	auto it = st.disallowedUpgrades.find(player->getPlayerIndex());
	if (it == st.disallowedUpgrades.end() || it->second.empty())
		return TRUE;
	const std::string norm = RA3Tutorial::normalizeName(upg->getUpgradeName().str());
	return it->second.count(norm) == 0 ? TRUE : FALSE;
}

Int specialPowerAvailabilityForPlayer(const Player *player, const char *powerName)
{
	if (!player || !powerName || !*powerName)
		return POWER_AVAIL_AVAILABLE;
	const MapScriptState &st = state();
	auto it = st.specialPowerAvail.find(player->getPlayerIndex());
	if (it == st.specialPowerAvail.end())
		return POWER_AVAIL_AVAILABLE;
	const std::string norm = RA3Tutorial::normalizeName(powerName);
	auto pIt = it->second.find(norm);
	return (pIt != it->second.end()) ? pIt->second : static_cast<Int>(POWER_AVAIL_AVAILABLE);
}

Bool campaignScriptsP5On()
{
	if (!TheGlobalData || !TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_CAMPAIGN_SCRIPTS_P5_OLD");
	if (old && old[0] == '1')
		return FALSE;
	return TRUE;
}

void collectReferencedAssets(std::vector<AsciiString> &outObjects, std::vector<AsciiString> &outUpgrades)
{
	outObjects.clear();
	outUpgrades.clear();
	if (!TheSidesList)
		return;
	std::set<std::string> objs, upgrades;
	for (Int i = 0; i < TheSidesList->getNumSides(); ++i)
	{
		RA3ScriptList *sl = sideScriptList(i);
		if (!sl)
			continue;
		scanScriptAssets(sl->getScript(), objs, upgrades);
		scanGroupAssets(sl->getScriptGroup(), objs, upgrades);
	}
	if (RA3CampaignData5::campaignData5On())
	{
		const char *wm = RA3CampaignData5::waypointMarkerTemplateName();
		if (wm && *wm)
			objs.insert(wm);
	}
	if (campaignScriptsP5On())
	{
		const NameKeyType unitTypeKeys[8] = {
			TheKey_teamUnitType1, TheKey_teamUnitType2, TheKey_teamUnitType3, TheKey_teamUnitType4,
			TheKey_teamUnitType5, TheKey_teamUnitType6, TheKey_teamUnitType7, TheKey_teamTransport
		};
		for (Int t = 0; t < TheSidesList->getNumTeams(); ++t)
		{
			TeamsInfo *ti = TheSidesList->getTeamInfo(t);
			Dict *d = ti ? ti->getDict() : nullptr;
			if (!d)
				continue;
			for (size_t k = 0; k < 8; ++k)
			{
				Bool exists = FALSE;
				const AsciiString tn = d->getAsciiString(unitTypeKeys[k], &exists);
				if (exists && tn.isNotEmpty() && !tn.startsWithNoCase("_OBJECT LIST_"))
					objs.insert(tn.str());
			}
		}
	}
	for (const std::string &s : objs)
		outObjects.push_back(AsciiString(s.c_str()));
	for (const std::string &s : upgrades)
		outUpgrades.push_back(AsciiString(s.c_str()));
}

Bool hasRA3Scripts()
{
	return state().hasRA3;
}

const char *scriptVictoryResult()
{
	const std::string &res = state().scriptResult;
	return res.empty() ? nullptr : res.c_str();
}

void onNewMap()
{
	// (AD14E8, 60D683, E2) a mission's order panel works until the map turns its buttons off
	if (RA3AI::coopPartnerOn() && RA3AI::mapAIOn())
		RA3Tutorial::setCoopAIEnabled(true);
	clearRuntimeState(state());
	prepareScripts();
	RA3Music::setLevel(1.0f);		// 0x9169A0
	if (TheTacticalView)
		TheTacticalView->setFarClipScale(1.0f);
}

void setBuildingState(const Object *obj, const char *condition, UnsignedInt frames)
{
	if (hasRA3Scripts() && obj)
		state().buildingStates[obj->getID()][toLowerStr(condition)] = frames != 0 ? TheGameLogic->getFrame() + frames : 0;
}

void clearBuildingStates(const Object *obj)
{
	if (obj)
		state().buildingStates.erase(obj->getID());
}

Bool showsHouseColor(const Object *obj)
{
	const std::set<ObjectID> &none = state().noHouseColor;
	return none.empty() || none.count(obj->getID()) == 0;
}

/// 0x503980: the level AUDIO_FADE_VOLUME leaves a sound of that name
Real soundLevel(const AsciiString &name)
{
	const MapScriptState &st = state();
	return st.volumeFade.level == 1.0f || st.soundsNotFaded.count(toLowerStr(name.str())) != 0 ? 1.0f : st.volumeFade.level;
}

/// 0x4FE560: there, a rest, and back to where it began; it stands still with the game
void updateSoundLevel(Real seconds)
{
	MapScriptState::VolumeFade &fade = state().volumeFade;
	if (!fade.running)
		return;
	fade.at += seconds;
	Real at = fade.at;
	if (at <= fade.in)
		fade.level = fade.from + (fade.to - fade.from) * (at / fade.in);
	else if ((at -= fade.in) <= fade.hold)
		fade.level = fade.to;
	else if ((at -= fade.hold) <= fade.out)
		fade.level = fade.to + (fade.from - fade.to) * (at / fade.out);
	else
	{
		fade.level = fade.from;
		fade.running = FALSE;
	}
	if (TheAudio)
		TheAudio->refreshVolumes();
}

/// Only Uprising's program looks at the mark (0x5FB6B0: its ground is not drawn at all); Red Alert 3's 1.12 sets it and never asks
Bool terrainHidden()
{
	return state().terrainHidden && Sage::isUprisingData();
}

Bool soundAllowed(const AsciiString &name)
{
	const std::set<std::string> &off = state().disabledSoundEvents;
	return off.empty() || !opsOn() || off.count(toLowerStr(name.str())) == 0;
}

void update()
{
	if (!TheSidesList || !ThePlayerList || !TheGameLogic)
		return;
	MapScriptState &st = state();
	if (!st.hasRA3)
		return;

	if (st.scriptsStopped)
	{
		if (!st.exitTriggered && TheGameLogic->getFrame() >= st.pendingExitFrame)
		{
			st.exitTriggered = TRUE;
			TheGameLogic->exitGame();
		}
		return;
	}

	for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		if (!obj->isEffectivelyDead() && obj->getTeam())
			st.populatedTeams.insert(obj->getTeam());

	updateExpiredCustomModelConditions();
	updateScriptFlashes();
	if (state().closeAreasAgain && opsOn())
	{
		state().closeAreasAgain = FALSE;
		for (const std::string &area : state().activeImpassableAreas)
			closeAreaToHumans(AsciiString(area.c_str()), TRUE);
	}
	updateCameraDistances();
	updateCameraAreas();
	updateSpeeches();
	updateTrackedPathsAndAreas();
	countTimersDown();
	if (!sequenceOn())
		updateSequentialRuns();
	updateActiveTeamAttacks();
	updateCoOpAI();
	updateCoopPartners();

	const Int numSides = TheSidesList->getNumSides();
	for (Int i = 0; i < numSides; ++i)
	{
		SidesInfo *si = TheSidesList->getSideInfo(i);
		RA3ScriptList *sl = si ? sideScriptList(i) : nullptr;
		if (!sl)
			continue;
		const AsciiString sidePlayerName = si->getDict()->getAsciiString(TheKey_playerName);
		Player *sidePlayer = nullptr;
		if (sidePlayerName.isNotEmpty() && TheNameKeyGenerator)
			sidePlayer = ThePlayerList->findPlayerWithNameKey(TheNameKeyGenerator->nameToKey(sidePlayerName));
		if (!sidePlayer && i < ThePlayerList->getPlayerCount())
			sidePlayer = ThePlayerList->getNthPlayer(i);

		st.currentSidePlayer = sidePlayer;
		const ScopeOfNames scope(sidePlayerName.str());
		evaluateAndRunScriptList(sl->getScript());
		evaluateAndRunScriptGroupTree(sl->getScriptGroup());
	}
	st.currentSidePlayer = nullptr;

	if (!st.exitTriggered && st.pendingExitFrame > 0 && TheGameLogic->getFrame() >= st.pendingExitFrame)
	{
		st.exitTriggered = TRUE;
		TheGameLogic->exitGame();
	}
}

void notifySpecialPowerTriggered(Player *player, const AsciiString &powerName, ObjectID sourceID, const Coord3D *targetPos)
{
	if (!player || powerName.isEmpty())
		return;
	MapScriptState &st = state();
	const std::string norm = RA3Tutorial::normalizeName(powerName.str());
	const Int pIdx = player->getPlayerIndex();
	PowerUse use;
	use.power = norm;
	use.source = sourceID;
	use.hasTarget = targetPos != nullptr;
	if (targetPos)
		use.target = *targetPos;
	st.powerUses[pIdx].push_back(use);
	st.triggeredPowers[pIdx].insert(norm);
	if (sourceID != INVALID_ID)
		st.triggeredPowersFromUnit[std::make_pair(pIdx, sourceID)].insert(norm);
	if (campaignScriptsP5On())
	{
		if (targetPos)
		{
			st.triggeredPowersAtPos[pIdx].push_back(std::make_pair(norm, *targetPos));
		}
		else if (sourceID != INVALID_ID && TheGameLogic)
		{
			if (Object *src = TheGameLogic->findObjectByID(sourceID))
				st.triggeredPowersAtPos[pIdx].push_back(std::make_pair(norm, effectiveObjectPosition(src)));
		}
	}
}

namespace
{
Bool kindOf(const Object *obj, Int bit)
{
	return bit >= 0 && RA3GameObjectTemplate::of(obj->getTemplate()).hasKindOfBit(bit);
}

/// (0x857890, E1; its mask 0xCE8DC8 filled by 0x8538F0, E2) what the score counts: a base's buildings and what is SCORE
Bool isScored(const Object *victim)
{
	static std::vector<Int> s_buildings;
	static Int s_unpacks = -1, s_score = -1;
	if (s_buildings.empty())
	{
		for (const char *kind : { "FS_POWER", "FS_FACTORY", "FS_BASE_DEFENSE", "FS_TECHNOLOGY", "FS_CASH_PRODUCER", "FS_MONEY_STORAGE", "FS_WAR_FACTORY",
				"FS_BARRACKS", "FS_RADAR", "FS_AIR_FIELD", "FS_TECH_CENTER", "SUPER_WEAPON", "OUTPOST" })
			s_buildings.push_back(RA3GameObjectTemplate::kindOfBit(kind));
		s_unpacks = RA3GameObjectTemplate::kindOfBit("UNPACKS_INTO_BUILDING");
		s_score = RA3GameObjectTemplate::kindOfBit("SCORE");
	}
	if (RA3WeaponStatuses::isOn(victim, "DO_NOT_SCORE") || !TheGameLogic->isScoringEnabled())
		return FALSE;
	if (kindOf(victim, s_score))
		return TRUE;
	return !kindOf(victim, s_unpacks) && std::any_of(s_buildings.begin(), s_buildings.end(), [&](Int bit) { return kindOf(victim, bit) != FALSE; });
}

/** (0x75D230, E1) who is credited with a kill: a drone's is its producer's. Only an enemy's death is one, of another player, and
	* neither a clone's nor that of what the interface ignores; of anyone's bridge the score counts the segments */
void creditKill(MapScriptState &st, const Object *victim, const Object *killer, const std::string &type)
{
	static const Int s_passes = RA3GameObjectTemplate::kindOfBit("PASS_EXPERIENCE_TO_PRODUCER");
	static const Int s_segment = RA3GameObjectTemplate::kindOfBit("BRIDGE_SEGMENT");
	while (kindOf(killer, s_passes) && killer->getProducerID() != killer->getID())
	{
		const Object *producer = TheGameLogic->findObjectByID(killer->getProducerID());
		if (!producer)
			break;
		killer = producer;
	}
	const Player *owner = killer->getControllingPlayer();
	if (!owner || RA3WeaponStatuses::isOn(victim, "CLONED") || victim->isKindOf(KINDOF_IGNORED_IN_GUI))
		return;
	const Bool enemy = killer->getRelationship(victim) == ENEMIES;
	if (enemy ? owner == victim->getControllingPlayer() : !kindOf(victim, s_segment))
		return;
	if (enemy && victim->getName().isNotEmpty())
		st.killedNamedUnitsByPlayer[owner->getPlayerIndex()].insert(normalizeScriptKey(victim->getName()));
	if (!isScored(victim))
		return;
	st.killedTypesByPlayer[owner->getPlayerIndex()][type] += 1;
	if (killer->getName().isNotEmpty())
		st.killedTypesByNamedUnit[normalizeScriptKey(killer->getName())][type] += 1;
}
}	// namespace

void notifyObjectKilled(Object *victim, Object *killer)
{
	if (!victim || !victim->getTemplate())
		return;
	MapScriptState &st = state();
	const std::string vicNorm = RA3Tutorial::normalizeName(victim->getTemplate()->getName().str());
	const Int vicOwner = victim->getControllingPlayer() ? victim->getControllingPlayer()->getPlayerIndex() : -1;
	if (victim->getName().isNotEmpty())
		st.namesSeen.insert(exactNames() ? std::string(victim->getName().str()) : toLowerStr(victim->getName().str()));
	if (vicOwner >= 0)
		st.lostObjectTypes[vicOwner].insert(vicNorm);
	if (victim->isKindOf(KINDOF_STRUCTURE) && RA3AI::campaignSkirmishAINew())
	{
		if (RA3AIPlayer *ra3ai = RA3AIPlayer::of(victim->getControllingPlayer()))
			ra3ai->noteStructureLost(victim);
	}

	if (killer && killer->getTemplate())
	{
		const std::string kilNorm = RA3Tutorial::normalizeName(killer->getTemplate()->getName().str());
		const Int kilOwner = killer->getControllingPlayer() ? killer->getControllingPlayer()->getPlayerIndex() : -1;
		for (KillRecordRule &r : st.killRules)
		{
			if ((r.killerPlayerIndex < 0 || r.killerPlayerIndex == kilOwner)
			    && (r.victimPlayerIndex < 0 || r.victimPlayerIndex == vicOwner)
			    && (r.killerTemplateNorm.empty() || r.killerTemplateNorm == kilNorm)
			    && (r.victimTemplateNorm.empty() || r.victimTemplateNorm == vicNorm))
			{
				++r.count;
			}
		}

		if (campaignScriptsP5On())
		{
			if (opsOn())
				creditKill(st, victim, killer, vicNorm);
			else if (kilOwner >= 0)
			{
				st.killedTypesByPlayer[kilOwner][vicNorm] += 1;
				if (victim->getName().isNotEmpty())
					st.killedNamedUnitsByPlayer[kilOwner].insert(normalizeScriptKey(victim->getName()));
				for (const auto &refKv : st.unitRefs)
					if (refKv.second == victim->getID())
						st.killedNamedUnitsByPlayer[kilOwner].insert(refKv.first);
				if (vicOwner >= 0 && victim->isKindOf(KINDOF_STRUCTURE))
					st.destroyedBuildingsByPlayerPair[std::make_pair(kilOwner, vicOwner)] += 1;
			}
			if (victim->getName().isNotEmpty())
				st.namedDestroyedByTypes[normalizeScriptKey(victim->getName())].insert(kilNorm);
			for (const auto &refKv : st.unitRefs)
				if (refKv.second == victim->getID())
					st.namedDestroyedByTypes[refKv.first].insert(kilNorm);
			if (opsOn())
				return;
			if (killer->getName().isNotEmpty())
				st.killedTypesByNamedUnit[normalizeScriptKey(killer->getName())][vicNorm] += 1;
			for (const auto &refKv : st.unitRefs)
				if (refKv.second == killer->getID())
					st.killedTypesByNamedUnit[refKv.first][vicNorm] += 1;
		}
	}
}

/** (0x54B120, E1 + E2) the scripts' saved game: ten files in turn, the first there is none of, else the oldest; called by the text
	* the scripts name, or GUI:AUTOSAVENAME. Not in a network game (the original lets the players save it together). Several
	* games run at once for the tests share the folder: none then */
void makeAskedSave()
{
	MapScriptState &st = state();
	if (st.saveAsked.isEmpty() || !TheGameState || !TheGameLogic || !TheGameText)
		return;
	const AsciiString label = st.saveAsked;
	st.saveAsked.clear();
	if (TheGameLogic->isInMultiplayerGame() || rts::ClientInstance::isMultiInstance())
	{
		trace("auto save left out", "", label);
		return;
	}
	Bool known = FALSE;
	UnicodeString name = TheGameText->fetch(label.str(), &known);
	if (!known)
		name = TheGameText->fetch("GUI:AUTOSAVENAME");
	AsciiString file;
	SaveDate oldest;
	for (Int i = 0; i < 10; ++i)
	{
		AsciiString slot;
		slot.format("RA3_CHECKPOINT_SAVE_%d.sav", i);
		if (!TheGameState->doesSaveGameExist(slot))
		{
			file = slot;
			break;
		}
		SaveGameInfo info;
		try
		{
			TheGameState->getSaveGameInfoFromFile(slot, &info);
		}
		catch (...)		// (a damaged one is the first to go)
		{
			file = slot;
			break;
		}
		if (file.isEmpty() || oldest.isNewerThan(&info.date))
		{
			file = slot;
			oldest = info.date;
		}
	}
	const SaveResult made = TheGameState->saveGame(file, name, SAVE_FILE_TYPE_NORMAL);
	fprintf(stderr, "[ra3script] f%u saved game %s: %s\n", TheGameLogic->getFrame(), file.str(), made.saveCode == SC_OK ? "made" : "could not be made");
}

Int counterOf(const std::string &key)
{
	const MapScriptState &st = state();
	const auto it = st.counters.find(key);
	return it != st.counters.end() ? it->second.value : 0;
}

Bool checkedOpsOn()
{
	return opsOn();
}

void notifyObjectDamaged(Object *victim, Object *attacker)
{
	if (!campaignScriptsP5On() || !victim || !attacker || victim == attacker)
		return;
	MapScriptState &st = state();
	st.attackedUnits.insert(victim->getID());
	const Int atkOwner = attacker->getControllingPlayer() ? attacker->getControllingPlayer()->getPlayerIndex() : -1;
	const Int vicOwner = victim->getControllingPlayer() ? victim->getControllingPlayer()->getPlayerIndex() : -1;
	if (atkOwner >= 0)
	{
		st.unitAttackedByPlayers[victim->getID()].insert(atkOwner);
		if (vicOwner >= 0 && (vicOwner != atkOwner || opsOn()))		// 0x7D2310: also by his own
			st.playerAttackedByPlayers[vicOwner].insert(atkOwner);
	}
	if (attacker->getTemplate())
	{
		const std::string atkNorm = RA3Tutorial::normalizeName(attacker->getTemplate()->getName().str());
		if (!atkNorm.empty())
			st.unitAttackedByTypes[victim->getID()].insert(atkNorm);
	}
}

void notifyObjectBuilt(Player *builderPlayer, Object *createdObj)
{
	if (!campaignScriptsP5On() || !builderPlayer || !createdObj || !createdObj->getTemplate())
		return;
	MapScriptState &st = state();
	const Int pIdx = builderPlayer->getPlayerIndex();
	const std::string norm = RA3Tutorial::normalizeName(createdObj->getTemplate()->getName().str());
	if (!norm.empty())
	{
		st.builtTypesByPlayer[pIdx].insert(norm);
		st.builtCountsByPlayer[pIdx][norm] += 1;
	}
}

void updateSequences()
{
	if (sequenceOn() && state().hasRA3 && !state().scriptsStopped && TheGameLogic && TheTeamFactory)
		advanceSequences();
	state().scriptEvents.clear();	// (0x5AF510) the end of the pass
}

void noteAttackMoveOrder(const Player *player)
{
	if (player && ownsTeamScripts())
		state().scriptEvents[player->getPlayerIndex()] |= 1;
}

void noteControlGroupMade(const Player *player)
{
	if (player && ownsTeamScripts())
		state().scriptEvents[player->getPlayerIndex()] |= 4;
}

// ---------------------------------------------------------------------------
// The teams' scripts: Zero Hour's Team asks these when the map's scripts are Red Alert 3's
// ---------------------------------------------------------------------------

namespace
{

/// Runs something as a team's script: the names are 'owner''s, <This Team> the team, <This Player> its player (0x5ADDA0).
class TeamContext
{
public:
	TeamContext(const std::string &owner, Team *team, Player *player) : m_scope(owner)
	{
		MapScriptState &st = state();
		m_team = st.callingTeam;
		m_player = st.currentSidePlayer;
		m_conditionTeam = st.conditionTeam;
		m_conditionObject = st.conditionObject;
		st.callingTeam = team;
		st.currentSidePlayer = team ? team->getControllingPlayer() : player;
		st.conditionTeam = TEAM_ID_INVALID;
		st.conditionObject = INVALID_ID;
	}
	~TeamContext()
	{
		MapScriptState &st = state();
		st.callingTeam = m_team;
		st.currentSidePlayer = m_player;
		st.conditionTeam = m_conditionTeam;
		st.conditionObject = m_conditionObject;
	}
	TeamContext(const TeamContext &) = delete;
	TeamContext &operator=(const TeamContext &) = delete;

private:
	ScopeOfNames m_scope;
	Team *m_team;
	Player *m_player;
	TeamID m_conditionTeam;
	ObjectID m_conditionObject;
};

#include "RAUScriptEvents.inl"

void findProtoScript(const std::string &teamOwner, const AsciiString &name, ProtoScript &out)
{
	if (name.isEmpty())
		return;
	const ScopeOfNames scope(teamOwner);
	const FoundScript found = findScoped(name);
	out.script = found.script;
	out.owner = found.owner;
	out.active = found.script && found.script->isActive();
}

/// 0x840250
ProtoScripts &genericScriptsOf(const TeamPrototype *proto)
{
	ProtoScripts &scripts = state().protoScripts[proto->getID()];
	if (!scripts.retrieved)
	{
		scripts.retrieved = TRUE;
		const std::string owner = nameOfPlayer(proto->getControllingPlayer());
		for (Int i = 0; i < MAX_GENERIC_SCRIPTS; ++i)
			findProtoScript(owner, proto->getTemplateInfo()->m_teamGenericScripts[i], scripts.generic[i]);
	}
	return scripts;
}

} // namespace

// 0x7E1A60, at its end: whatever the damage did; 0x73B510, at its end; 0x7E4F40, at its end
void notifyObjectHit(Object *victim) { postEvent(victim, 0); }
void notifyObjectReady(Object *obj) { postEvent(obj, 1); }
void notifyObjectDied(Object *victim) { postEvent(victim, 2); }

Bool uprisingRules()
{
	return rauScriptsOn();
}

void arrangeSideScripts(const std::vector<AsciiString> &mapSides)
{
	std::vector<std::unique_ptr<RA3ScriptList> > &lists = state().sideScripts;
	std::vector<std::unique_ptr<RA3ScriptList> > arranged(static_cast<size_t>(TheSidesList->getNumSides()));
	for (size_t i = 0; i < arranged.size(); ++i)
	{
		const std::string name = sideName(static_cast<Int>(i));
		for (size_t k = 0; k < mapSides.size() && k < lists.size() && !arranged[i]; ++k)
			if (name == mapSides[k].str())
				arranged[i] = std::move(lists[k]);
		trace("side", name, arranged[i] ? "has a list of scripts" : "has none", static_cast<Int>(i));
	}
	lists = std::move(arranged);
}

// 0x8562F0, 0x849AA0
void copySideScripts(const std::vector<Int> &mapSide, const std::vector<Int> &ownSide)
{
	std::vector<std::unique_ptr<RA3ScriptList> > &lists = state().sideScripts;
	const auto copyOf = [&lists](Int from) -> std::unique_ptr<RA3ScriptList>
	{
		const RA3ScriptList *list = from >= 0 && from < static_cast<Int>(lists.size()) ? lists[static_cast<size_t>(from)].get() : nullptr;
		return list ? list->copy() : nullptr;
	};
	std::vector<std::unique_ptr<RA3ScriptList> > given;
	for (size_t i = 0; i < mapSide.size(); ++i)
	{
		std::unique_ptr<RA3ScriptList> list = copyOf(mapSide[i]), own = copyOf(ownSide[i]);
		if (list && own)
			list->join(std::move(own));
		else if (own)
			list = std::move(own);
		trace("side", sideName(static_cast<Int>(i)), list ? "has a list of scripts" : "has none", static_cast<Int>(i));
		given.push_back(std::move(list));
	}
	lists.swap(given);
}

Bool ownsTeamScripts()
{
	return TheGlobalData && TheGlobalData->m_ra3Only && state().hasRA3;
}

void runTeamScript(const AsciiString &scriptName, Team *team)
{
	if (scriptName.isEmpty() || scriptName == "<none>" || !team || !team->getPrototype() || !teamScriptsOn())
		return;
	const TeamContext context(nameOfPlayer(team->getPrototype()->getControllingPlayer()), team, nullptr);
	trace("team", state().scope, scriptName);
	callSubroutine(scriptName);
}

void equipTeamUnit(Object *unit, const TeamPrototype *proto, Int entry)
{
	equipReinforcement(unit, proto->getName(), entry);
}

// 0x84EAE0
void notifyTeamDestroyed(const Team *team)
{
	MapScriptState &st = state();
	const auto it = st.teamGates.find(team->getID());
	if (it == st.teamGates.end() || !TheGameLogic)
		return;
	const std::set<ObjectID> gates = it->second;
	for (const ObjectID gate : gates)
		setTeamNeedsGate(team->getID(), gate, FALSE);
	st.teamGates.erase(team->getID());
}

// 0x842D90
void updateGenericScripts(Team *team)
{
	if (!team || !team->getPrototype() || !TheGameLogic || !teamScriptsOn())
		return;
	MapScriptState &st = state();
	ProtoScripts &scripts = genericScriptsOf(team->getPrototype());
	const TeamID id = team->getID();
	const UnsignedInt now = TheGameLogic->getFrame();
	st.teamHooks[id].resize(MAX_GENERIC_SCRIPTS);
	for (size_t i = 0; i < MAX_GENERIC_SCRIPTS; ++i)
	{
		if (!st.teamHooks[id][i].attempt)
			continue;
		ProtoScript &ps = scripts.generic[i];
		if (!ps.script || !ps.active)
		{
			st.teamHooks[id][i].attempt = FALSE;
			continue;
		}
		const Int delay = ps.script->getDelayEvalSeconds();
		if (delay > 0 && st.teamHooks[id][i].nextFrame > now)
			continue;
		const TeamContext context(ps.owner, team, nullptr);
		if (evaluateScriptOrConditions(ps.script))
		{
			if (ps.script->isOneShot())
				st.teamHooks[id][i].attempt = FALSE;
			if (!ps.script->isRA3Sequential())
			{
				trace("generic", ps.owner, ps.script->getName());
				executeActionChainImmediate(ps.script->getAction());
			}
			else if (ps.script->isOneShot() && sequenceOn())
			{
				SequentialScript run;
				run.script = ps.script;
				run.owner = ps.owner;
				run.teamID = id;
				run.timesToLoop = ps.script->m_sequentialLoopCount;
				appendSequence(run);
			}
		}
		if (delay > 0)
			st.teamHooks[id][i].nextFrame = now + static_cast<UnsignedInt>(delay * LOGICFRAMES_PER_SECOND);
	}
}

// 0x8432B0
Bool evaluateProductionCondition(const TeamPrototype *proto)
{
	if (!proto || !TheGameLogic || !teamScriptsOn())
		return FALSE;
	ProtoScript &ps = state().protoScripts[proto->getID()].production;
	if (ps.alwaysFalse)
		return FALSE;
	Player *player = proto->getControllingPlayer();
	const UnsignedInt now = TheGameLogic->getFrame();
	if (ps.looked)
	{
		if (now < ps.nextFrame)
			return FALSE;
		if (ps.script->getDelayEvalSeconds() > 0)
			ps.nextFrame = now + static_cast<UnsignedInt>(ps.script->getDelayEvalSeconds() * LOGICFRAMES_PER_SECOND);
	}
	else
	{
		ps.looked = TRUE;
		findProtoScript(nameOfPlayer(player), proto->getTemplateInfo()->m_productionCondition, ps);
		const GameDifficulty difficulty = player ? player->getPlayerDifficulty() : DIFFICULTY_NORMAL;
		if (!ps.script || (difficulty == DIFFICULTY_EASY && !ps.script->isEasy())
			|| (difficulty == DIFFICULTY_NORMAL && !ps.script->isNormal()) || (difficulty == DIFFICULTY_HARD && !ps.script->isHard()))
		{
			ps.alwaysFalse = TRUE;
			return FALSE;
		}
	}
	const TeamContext context(ps.owner, nullptr, player);
	return evaluateScriptOrConditions(ps.script);
}

Bool productionConditionHasActions(const TeamPrototype *proto)
{
	if (!proto || !teamScriptsOn())
		return FALSE;
	ProtoScript ps;
	findProtoScript(nameOfPlayer(proto->getControllingPlayer()), proto->getTemplateInfo()->m_productionCondition, ps);
	return ps.script && ps.script->getAction();
}

void runProductionActions(const TeamPrototype *proto, Team *team)
{
	if (!productionConditionHasActions(proto))
		return;
	ProtoScript ps;
	findProtoScript(nameOfPlayer(proto->getControllingPlayer()), proto->getTemplateInfo()->m_productionCondition, ps);
	const TeamContext context(ps.owner, team, proto->getControllingPlayer());
	executeActionChainImmediate(ps.script->getAction());
}

// 0x8493A0
UnsignedInt incomeUnderCap(Int playerIndex, UnsignedInt money, UnsignedInt income, UnsignedInt ownCap)
{
	if (ScriptMoney::s_scriptMoney > 0)
		return income;
	const auto it = state().playerMoneyCap.find(playerIndex);
	const Bool set = ownsTeamScripts() && opsOn() && it != state().playerMoneyCap.end();
	if (!set && ownCap == 0)
		return income;
	const UnsignedInt cap = set ? static_cast<UnsignedInt>(it->second) : ownCap;
	return cap > money ? std::min(income, cap - money) : 0u;
}

Bool mayAutoAcquire(const Object *obj)
{
	const MapScriptState &st = state();
	return st.autoAcquireUnits.count(obj->getID()) != 0
		|| (obj->getControllingPlayer() && st.autoAcquirePlayers.count(obj->getControllingPlayer()->getPlayerIndex()) != 0);
}

Bool revealsToAll(const Object *obj)
{
	static const Int s_status = RA3WeaponStatuses::statusIndex("SHROUD_REVEAL_TO_ALL");
	return opsOn() && RA3WeaponStatuses::isOn(obj, s_status);
}

Bool speaking()
{
	return state().speech.name.isNotEmpty();
}

Bool computerPowersPaused()
{
	return state().computerPowersPaused;
}

Bool handingOver()
{
	return s_handingOver > 0;
}

RA3AIPlayer *coopPartnerOf(const Player *human)
{
	if (!human || !ThePlayerList)
		return nullptr;
	const std::map<Int, Int> &partners = state().coopPartners;
	const auto has = partners.find(human->getPlayerIndex());
	Player *partner = has != partners.end() && has->second >= 0 ? ThePlayerList->getNthPlayer(has->second) : nullptr;
	return partner ? RA3AIPlayer::of(partner) : nullptr;
}

Bool killedForGood()
{
	return hasRA3Scripts() && opsOn();
}

Bool threatBonusDisabled(Int playerIndex)
{
	return ownsTeamScripts() && opsOn() && state().threatBonusDisabledPlayers.count(playerIndex) != 0;
}

void transferObjectName(const AsciiString &name, Object *to)
{
	if (!to || name.isEmpty())
		return;
	if (const Object *from = findObjectByName(name.str()))
		if (from != to)
		{
			if (from->hasCustomIndicatorColor())
				to->setCustomIndicatorColor(from->getIndicatorColor());
			else
				to->removeCustomIndicatorColor();
		}
	to->setName(name);
	state().nameIndexCounter = INVALID_ID;
	if (exactNames())
	{
		// (0x574200) the name is his at once, though the other is still there
		state().nameIndex[name.str()] = to->getID();
		state().namesSeen.insert(name.str());
	}
}

void setHasRA3ScriptsForTest(Bool on)
{
	state().hasRA3 = on;
}

Int getCounterValue(const char *counterName)
{
	return counterValue(AsciiString(counterName ? counterName : ""));
}

namespace
{
/// the test tools' scripts are the local player's, when no script runs
class AsLocalPlayer
{
public:
	AsLocalPlayer() : m_before(state().currentSidePlayer)
	{
		if (m_before == nullptr && ThePlayerList != nullptr)
			state().currentSidePlayer = ThePlayerList->getLocalPlayer();
	}
	~AsLocalPlayer() { state().currentSidePlayer = m_before; }
	AsLocalPlayer(const AsLocalPlayer &) = delete;
	AsLocalPlayer &operator=(const AsLocalPlayer &) = delete;
private:
	Player *const m_before;
};
}

Bool evaluateConditionForTest(const RA3ScriptCondition *c)
{
	const AsLocalPlayer as;
	return evaluateRA3Condition(c);
}

void executeActionForTest(const RA3ScriptAction *a)
{
	const AsLocalPlayer as;
	executeSingleRA3Action(a, nullptr);
}

void runSequenceForTest(const Object *obj, std::unique_ptr<RA3ScriptAction> first)
{
	static std::vector<std::unique_ptr<RA3Script> > s_scripts;	// (what runs points at them)
	s_scripts.push_back(std::make_unique<RA3Script>());
	s_scripts.back()->m_action = std::move(first);
	SequentialScript run;
	run.script = s_scripts.back().get();
	run.objectID = obj->getID();
	appendSequence(run);
}

Bool isScriptFlagSet(const char *flagName)
{
	if (!flagName || !*flagName)
		return FALSE;
	const MapScriptState &st = state();
	const auto it = st.flags.find(variableKey(AsciiString(flagName)));
	return (it != st.flags.end() && it->second) ? TRUE : FALSE;
}

Object *findNamedObject(const char *objectName)
{
	if (!objectName || !*objectName)
		return nullptr;
	return resolveUnit(AsciiString(objectName));
}

void setSidePersonalityForTest(const char *playerName, const char *personality)
{
	const AsLocalPlayer as;
	Player *p = resolvePlayer(AsciiString(playerName ? playerName : ""));
	if (!p)
		return;
	MapScriptState &st = state();
	if (!personality || !*personality || _stricmp(personality, "clear") == 0)
		st.testPlayerPersonalities.erase(p->getPlayerIndex());
	else
		st.testPlayerPersonalities[p->getPlayerIndex()] = personality;
	if (RA3AI::campaignSkirmishAINew() && personality && *personality && _stricmp(personality, "clear") != 0)
	{
		if (RA3AIPlayer *ra3ai = RA3AIPlayer::of(p))
			ra3ai->setPersonalityOverride(personality);
	}
}

Bool evalDifficultyScriptForTest(Bool easy, Bool normal, Bool hard)
{
	RA3Script s;
	s.setActive(TRUE);
	s.setEasy(easy != FALSE);
	s.setNormal(normal != FALSE);
	s.setHard(hard != FALSE);
	return scriptMatchesDifficulty(&s);
}

void notifyObjectReplaced(Object *oldObj, Object *newObj)
{
	if (!oldObj || !newObj)
		return;
	if (RA3AI::campaignSkirmishAINew())
	{
		for (RA3AIPlayer *ra3ai : RA3AIPlayer::livePlayers())
			if (ra3ai)
				ra3ai->onObjectReplaced(oldObj, newObj);
	}
	MapScriptState &st = state();
	const ObjectID oldID = oldObj->getID();
	const ObjectID newID = newObj->getID();

	for (auto &kv : st.unitRefs)
		if (kv.second == oldID)
			kv.second = newID;

	for (auto &kv : st.aliases)
		if (kv.second == oldID)
			kv.second = newID;
	if (oldObj->getName().isNotEmpty())
	{
		if (exactNames())
			st.nameIndex[oldObj->getName().str()] = newID;
		else
			st.unitRefs[normalizeScriptKey(oldObj->getName())] = newID;
	}

	// Migrate triggeredPowersFromUnit entries so PLAYER_TRIGGERED_SPECIAL_POWER_FROM_NAMED matches post-replaceSelf unit
	std::vector<std::pair<std::pair<Int, ObjectID>, std::set<std::string> > > migrated;
	for (const auto &kv : st.triggeredPowersFromUnit)
		if (kv.first.second == oldID)
			migrated.emplace_back(std::make_pair(kv.first.first, newID), kv.second);
	for (const auto &m : migrated)
		st.triggeredPowersFromUnit[m.first].insert(m.second.begin(), m.second.end());

	auto outIt = st.scriptOutlines.find(oldID);
	if (outIt != st.scriptOutlines.end())
	{
		st.scriptOutlines[newID] = outIt->second;
		st.scriptOutlines.erase(outIt);
	}
	auto flashIt = st.scriptFlashUntil.find(oldID);
	if (flashIt != st.scriptFlashUntil.end())
	{
		st.scriptFlashUntil[newID] = flashIt->second;
		st.scriptFlashUntil.erase(flashIt);
	}
	auto moveIt = st.lastScriptMoveGoals.find(oldID);
	if (moveIt != st.lastScriptMoveGoals.end())
	{
		st.lastScriptMoveGoals[newID] = moveIt->second;
		st.lastScriptMoveGoals.erase(moveIt);
	}
}

void notifyAudioPlayed(const AsciiString &eventName)
{
	if (eventName.isEmpty() || !TheGameLogic)
		return;
	MapScriptState &st = state();
	const UnsignedInt now = TheGameLogic->getFrame();
	UnsignedInt durFrames = 30; // 2.0s fallback if asset has no audio samples
	static const bool fastAudio = getenv("RA3_TUTORIAL_FAST_AUDIO") && getenv("RA3_TUTORIAL_FAST_AUDIO")[0] == '1';
	if (TheSageAssetManager)
	{
		const Sage::Asset *a = TheSageAssetManager->find("DialogEvent", eventName.str());
		if (!a)
			a = TheSageAssetManager->find("AudioEvent", eventName.str());
		if (!a)
			a = TheSageAssetManager->find("Multisound", eventName.str());
		if (a)
		{
			const unsigned ms = Sage::audioEventDurationMs(*a);
			if (ms > 0)
				durFrames = static_cast<UnsignedInt>((ms * LOGICFRAMES_PER_SECOND + 999u) / 1000u) + 2u;
		}
	}
	if (fastAudio && durFrames > 45u)
	{
		durFrames = 45u;
	}
	st.audioEndFrames[toLowerStr(eventName.str())] = now + durFrames;

	if (TheGameText)
	{
		std::string upperEv = eventName.str();
		for (char &ch : upperEv)
			ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
		const std::string subKey = "DIALOGEVENT:" + upperEv;
		Bool exists = FALSE;
		const UnicodeString subText = TheGameText->fetch(subKey.c_str(), &exists);
		// Retail 0x00AC4BF0 / 0x00AC4CB0 + UIComponentInGameText.xml (SubtitleStringExclusionChar="*") + SettingsCommon.xml (HoldTime="20s"):
		// DIALOGEVENT:* strings with leading '*' are mission dialog subtitles (unit barks without '*' are excluded), held for 20s in the 8-line scrolling box.
		if (exists && !subText.isEmpty() && subText.str()[0] == L'*')
		{
			const UnsignedInt holdFrames = std::max<UnsignedInt>(durFrames + LOGICFRAMES_PER_SECOND, 20u * LOGICFRAMES_PER_SECOND);
			RA3Tutorial::showSubtitle(subKey.c_str(), holdFrames);
		}
	}
}

void notifyCoOpAIOrder(const AsciiString &order, ObjectID targetID, const Coord3D *targetPos)
{
	MapScriptState &st = state();
	if (!st.hasRA3 && !RA3AI::campaignSkirmishAINew())
		return;

	Player *local = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
	const Int localIdx = local ? local->getPlayerIndex() : 0;

	auto forwardToCoOpAI = [&](Int dir, Int beacon, const Coord3D *posPtr, ObjectID tid)
	{
		if (!RA3AI::campaignSkirmishAINew() || !local || !local->getDefaultTeam())
			return;
		// (4F526D, E1) his partner, and no other ally
		if (RA3AI::coopPartnerOn() && RA3AI::mapAIOn())
		{
			if (RA3AIPlayer *partner = coopPartnerOf(local))
				partner->setStrategicDirective(dir, beacon, posPtr, tid);
			return;
		}
		for (RA3AIPlayer *ra3ai : RA3AIPlayer::livePlayers())
		{
			if (!ra3ai || !ra3ai->ownerPlayer() || ra3ai->ownerPlayer() == local)
				continue;
			if (ra3ai->ownerPlayer()->getRelationship(local->getDefaultTeam()) != ALLIES)
				continue;
			if (ra3ai->isCoopAllowed() || (ra3ai->getPersonality() && ra3ai->getPersonality()->coopPersonality))
				ra3ai->setStrategicDirective(dir, beacon, posPtr, tid);
		}
	};

	if (order.isEmpty() || order.compareNoCase("normal") == 0)
	{
		st.activeAIBeacons[localIdx] = 0;
		st.coopOrder = "normal";
		st.coopHasPos = FALSE;
		st.coopOrderTargetID = INVALID_ID;
		if (RA3AIPlayer *partner = coopPartnerOf(local))
			partner->sayOfDirective(RA3AIPlayer::DIRECTIVE_CANCEL);		// (0x8A0A90)
		forwardToCoOpAI(RA3AIPlayer::DIR_NORMAL, RA3AIPlayer::BEACON_INVALID, nullptr, INVALID_ID);
		return;
	}

	st.activeAIBeacons[localIdx] = 1;
	st.coopOrder = order.str();
	st.coopOrderTargetID = targetID;
	if (targetPos)
	{
		st.coopHasPos = TRUE;
		st.coopOrderPos = *targetPos;
		if (TheTerrainLogic)
			st.coopOrderPos.z = TheTerrainLogic->getGroundHeight(st.coopOrderPos.x, st.coopOrderPos.y);
	}
	else if (targetID != INVALID_ID && TheGameLogic)
	{
		if (Object *tObj = TheGameLogic->findObjectByID(targetID))
		{
			st.coopHasPos = TRUE;
			st.coopOrderPos = *tObj->getPosition();
		}
	}

	Int dir = RA3AIPlayer::DIR_ASSAULT;
	Int beacon = RA3AIPlayer::BEACON_ASSAULT;
	if (order.compareNoCase("holdPosition") == 0 || order.compareNoCase("HOLD_POSITION") == 0)
	{
		dir = RA3AIPlayer::DIR_HOLD_POSITION;
		beacon = RA3AIPlayer::BEACON_HOLD_POSITION;
	}
	else if (order.compareNoCase("holdObject") == 0 || order.compareNoCase("HOLD_OBJECT") == 0)
	{
		dir = RA3AIPlayer::DIR_HOLD_OBJECT;
		beacon = RA3AIPlayer::BEACON_HOLD_OBJECT;
	}
	else if (order.compareNoCase("help") == 0 || order.compareNoCase("HELP") == 0)
	{
		dir = RA3AIPlayer::DIR_HELP;
		beacon = RA3AIPlayer::BEACON_INVALID;
	}
	forwardToCoOpAI(dir, beacon, st.coopHasPos ? &st.coopOrderPos : targetPos, targetID);

	if (st.hasRA3)
		dispatchCoOpAIUnitsNow(TRUE);
}

void notifyHotSpotActivated(const AsciiString &id)
{
	MapScriptState &st = state();
	if (!st.hasRA3 || id.isEmpty())
		return;
	for (const RA3Tutorial::HotSpot &hs : RA3Tutorial::state().hotSpots)
	{
		if (_stricmp(hs.id.c_str(), id.str()) == 0)
		{
			if (hs.hasPos)
			{
				st.coopHotSpotActive = TRUE;
				st.coopHotSpotPos = hs.pos;
			}
			else if (hs.objectId != INVALID_ID && TheGameLogic)
			{
				if (Object *o = TheGameLogic->findObjectByID(hs.objectId))
				{
					st.coopHotSpotActive = TRUE;
					st.coopHotSpotPos = *o->getPosition();
				}
			}
			break;
		}
	}
	st.nextCoOpDispatchFrame = 0;
}

namespace
{
void countGroupStats(RA3ScriptGroup *g, unsigned &groups, unsigned &nestedGroups, unsigned &scripts,
                     unsigned &conds, unsigned &acts, bool nested)
{
	for (; g; g = g->getNext())
	{
		if (nested)
			++nestedGroups;
		else
			++groups;
		for (RA3Script *s = g->getScript(); s; s = s->getNext())
		{
			++scripts;
			for (const RA3ScriptOrCondition *orC = s->getOrCondition(); orC; orC = orC->getNextOrCondition())
				for (const RA3ScriptCondition *c = orC->getFirstAndCondition(); c; c = c->getNext())
					++conds;
			for (const RA3ScriptAction *a = s->getAction(); a; a = a->getNext())
				++acts;
			for (const RA3ScriptAction *a = s->getFalseAction(); a; a = a->getNext())
				++acts;
		}
		if (g->getFirstChildGroup())
			countGroupStats(g->getFirstChildGroup(), groups, nestedGroups, scripts, conds, acts, true);
	}
}
} // namespace

void reportLoadedScripts()
{
	if (!TheSidesList)
		return;
	unsigned groups = 0, nestedGroups = 0, scripts = 0, conds = 0, acts = 0, triggers = 0;
	for (Int i = 0; i < TheSidesList->getNumSides(); ++i)
	{
		RA3ScriptList *sl = sideScriptList(i);
		if (!sl)
			continue;
		for (RA3Script *s = sl->getScript(); s; s = s->getNext())
		{
			++scripts;
			for (const RA3ScriptOrCondition *orC = s->getOrCondition(); orC; orC = orC->getNextOrCondition())
				for (const RA3ScriptCondition *c = orC->getFirstAndCondition(); c; c = c->getNext())
					++conds;
			for (const RA3ScriptAction *a = s->getAction(); a; a = a->getNext())
				++acts;
			for (const RA3ScriptAction *a = s->getFalseAction(); a; a = a->getNext())
				++acts;
		}
		countGroupStats(sl->getScriptGroup(), groups, nestedGroups, scripts, conds, acts, false);
	}
	for (PolygonTrigger *p = PolygonTrigger::getFirstPolygonTrigger(); p; p = p->getNext())
		if (!p->isWaterArea())
			++triggers;
	const MapScriptState &st = state();
	fprintf(stderr, "[ra3scripts] loaded: %d sides, %u groups (%u nested), %u scripts (%u from %u libraries, %u overridden), "
	        "%u conditions, %u actions, %u trigger areas, %u named cameras, %u borders\n",
	        (int)TheSidesList->getNumSides(), groups, nestedGroups, scripts, st.libraryScriptsMerged, st.librariesMerged,
	        st.libraryScriptsOverridden, conds, acts, triggers, (unsigned)st.namedCameras.size(), (unsigned)st.borders.size());
	fflush(stderr);
}

// ---------------------------------------------------------------------------
// Saved games (the original's: ScriptEngine 0x59E510, SequentialScript 0x598FE0)
// ---------------------------------------------------------------------------

namespace
{

/// The values of the state by one overload each, and the containers of them.
class StateXfer
{
public:
	explicit StateXfer(Xfer *xfer) : m_xfer(xfer), m_loading(xfer->getXferMode() == XFER_LOAD) {}

	void item(Bool &v) { m_xfer->xferBool(&v); }
	void item(Int &v) { m_xfer->xferInt(&v); }
	void item(UnsignedInt &v) { m_xfer->xferUnsignedInt(&v); }
	void item(ObjectID &v) { m_xfer->xferObjectID(&v); }
	void item(Real &v) { m_xfer->xferReal(&v); }
	void item(Coord3D &v) { m_xfer->xferCoord3D(&v); }
	void item(AsciiString &v) { m_xfer->xferAsciiString(&v); }
	void item(std::string &v)
	{
		AsciiString text(v.c_str());
		m_xfer->xferAsciiString(&text);
		if (m_loading)
			v = text.str();
	}
	void item(PowerUse &v) { item(v.power); item(v.source); item(v.hasTarget); item(v.target); }
	void item(MapScriptState::Speech &v) { item(v.name); item(v.subtitle); item(v.subtitleSeconds); item(v.movie); }
	void item(RA3Tutorial::InfoBox &v)
	{
		item(v.key); item(v.objectId); item(v.hasPos); item(v.pos); item(v.message); item(v.image); item(v.expireFrame);
	}
	void item(RA3Tutorial::MissionLink &v) { item(v.objectId); item(v.hasPos); item(v.pos); }
	void item(RA3Tutorial::Objective &v)
	{
		item(v.id); item(v.title); item(v.description); item(v.category); item(v.bonus);
		Int status = v.status;
		item(status);
		v.status = static_cast<RA3Tutorial::ObjectiveStatus>(status);
		item(v.objectId); item(v.hasPos); item(v.pos); item(v.links); item(v.ordinal); item(v.activationOrder);
	}
	void item(RA3Tutorial::ObjectivePopup &v)
	{
		item(v.serial); item(v.objectiveId); item(v.title); item(v.text); item(v.category); item(v.bonus);
	}
	void item(RA3Tutorial::HotSpot &v)
	{
		item(v.id); item(v.title); item(v.description); item(v.visible); item(v.active); item(v.objectId); item(v.hasPos); item(v.pos); item(v.links);
	}
	void item(RA3Tutorial::AbilityRef &v) { item(v.unitName); item(v.objectId); item(v.command); }
	void item(RA3Tutorial::DisplayedTimer &v) { item(v.key); item(v.rawName); item(v.labelKey); }
	void item(RA3Tutorial::DisplayedCounter &v) { item(v.key); item(v.rawName); item(v.labelKey); }
	void item(RA3Tutorial::CounterRow &v) { item(v.name); item(v.labelKey); item(v.counterKey); item(v.timer); }
	void item(RA3Tutorial::SubtitleLine &v) { item(v.keyOrText); clock(v.addedMs); item(v.expireFrame); }
	/// a time on the machine's clock: how long ago it is
	void clock(unsigned &v)
	{
		const unsigned now = static_cast<unsigned>(timeGetTime());
		UnsignedInt ago = now - v;
		item(ago);
		if (m_loading)
			v = now - ago;
	}
	/// what the mission shows: its objectives, hot spots, films seen, counters, what is hidden or refused. (The original's blocks
	/// CHUNK_MissionObjectives and CHUNK_MissionHotSpots, 0x548750, and the rest of its scripts')
	void shown(RA3Tutorial::State &v)
	{
		item(v.active); item(v.lesson); item(v.tutorialText); item(v.subtitle); item(v.subtitleExpireFrame); item(v.counterRows);
		item(v.subtitleLines); item(v.nextObjectiveOrder); item(v.infoBoxes);
		item(v.flashElements); item(v.flashBuilds); item(v.flashAbilities); item(v.flashPowers);
		item(v.disabledElements); item(v.disabledBuilds); item(v.disabledAbilities); item(v.disabledPowers);
		item(v.objectives); item(v.popups); item(v.hotSpots); item(v.letterbox); item(v.letterboxRadar);
		item(v.fadeFrom); item(v.fadeTo); clock(v.fadeStartMs); item(v.fadeDurationMs); item(v.inputDisabled); item(v.uiHidden);
		item(v.coopAIEnabled); item(v.coopAIOrder); item(v.coopAIHasTarget); item(v.coopAITargetPos); item(v.coopAITargetObject);
		item(v.finishedVideos); item(v.propositions); item(v.triggeredEvents); item(v.countdownTimerDisplayEnabled);
		item(v.displayedTimers); item(v.displayedCounters); item(v.militaryCaption); item(v.militaryCaptionExpireFrame);
	}
	void item(ScriptCounter &v) { item(v.value); item(v.running); item(v.seconds); item(v.duration); }
	void item(NamedShroudReveal &v) { item(v.x); item(v.y); item(v.radius); m_xfer->xferPlayerMask(&v.playerMask); if (m_version >= 5) item(v.area); }
	XferVersion m_version = 0;		///< of the block
	void item(KillRecordRule &v)
	{
		item(v.killerPlayerIndex);
		item(v.victimPlayerIndex);
		item(v.killerTemplateNorm);
		item(v.victimTemplateNorm);
		item(v.count);
	}
	void item(ActiveWaypointFollow &v) { item(v.finalPos); item(v.startedFrame); }
	void item(TeamHook &v) { item(v.attempt); item(v.nextFrame); }
	void item(MapScriptState::VolumeFade &v)
	{
		item(v.level); item(v.from); item(v.to); item(v.in); item(v.hold); item(v.out); item(v.at); item(v.running);
	}
	void item(ProtoScript &v) { item(v.active); item(v.looked); item(v.nextFrame); }
	void item(SequentialScript &v)
	{
		std::string name = v.script ? v.script->getName().str() : "";
		item(v.owner);
		item(name);
		item(v.objectID);
		item(v.teamID);
		item(v.instruction);
		item(v.timesToLoop);
		item(v.framesToWait);
		item(v.dontAdvance);
		if (m_loading)
			v.script = findScoped(AsciiString((v.owner + '/' + name).c_str())).script;
	}
	template <class A, class B> void item(std::pair<A, B> &v) { item(v.first); item(v.second); }
	template <class T> void item(std::vector<T> &v)
	{
		UnsignedInt n = static_cast<UnsignedInt>(v.size());
		m_xfer->xferUnsignedInt(&n);
		if (m_loading)
			v.assign(n, T());
		for (T &one : v)
			item(one);
	}
	template <class T> void item(std::set<T> &v)
	{
		std::vector<T> all(v.begin(), v.end());
		item(all);
		if (m_loading)
			v = std::set<T>(all.begin(), all.end());
	}
	template <class K, class T> void item(std::map<K, T> &v)
	{
		std::vector<std::pair<K, T> > all(v.begin(), v.end());
		item(all);
		if (m_loading)
			v = std::map<K, T>(all.begin(), all.end());
	}
	/// flags: std::vector<bool>-like pairs do not go through item()
	void flags(std::map<std::string, bool> &v)
	{
		std::map<std::string, Int> all;
		for (const auto &kv : v)
			all[kv.first] = kv.second ? 1 : 0;
		item(all);
		if (m_loading)
		{
			v.clear();
			for (const auto &kv : all)
				v[kv.first] = kv.second != 0;
		}
	}
	/// what of the map's scripts changes in a game; the scripts themselves come with the map
	void script(RA3Script *s)
	{
		for (; s; s = s->getNext())
		{
			item(s->m_active);
			item(s->m_sequential);
			item(s->m_nextEvalFrame);
			for (const RA3ScriptOrCondition *any = s->getOrCondition(); any; any = any->getNextOrCondition())
				for (const RA3ScriptCondition *c = any->getFirstAndCondition(); c; c = c->getNext())
					item(c->m_asked);
		}
	}
	void group(RA3ScriptGroup *g)
	{
		for (; g; g = g->getNext())
		{
			item(g->m_active);
			script(g->getScript());
			group(g->getFirstChildGroup());
		}
	}

private:
	Xfer *m_xfer;
	const bool m_loading;
};

UnsignedInt countScripts(const RA3Script *s, const RA3ScriptGroup *g)
{
	UnsignedInt n = 0;
	for (; s; s = s->getNext())
		++n;
	for (; g; g = g->getNext())
		n += 1 + countScripts(g->getScript(), g->getFirstChildGroup());
	return n;
}

class ScriptStateSnapshot : public Snapshot
{
protected:
	virtual void crc(Xfer *) override {}
	virtual void loadPostProcess() override {}
	virtual void xfer(Xfer *xfer) override
	{
		const XferVersion currentVersion = 11;
		XferVersion version = currentVersion;
		xfer->xferVersion(&version, currentVersion);
		MapScriptState &st = state();
		UnsignedInt scripts = 0;
		for (const std::unique_ptr<RA3ScriptList> &list : st.sideScripts)
			if (list)		// (Uprising: a side may have none, arrangeSideScripts)
				scripts += countScripts(list->getScript(), list->getScriptGroup());
		UnsignedInt saved = scripts;
		xfer->xferUnsignedInt(&saved);
		if (saved != scripts)
		{
			DEBUG_CRASH(("Red Alert 3 scripts: the save has %u scripts, the map %u", saved, scripts));
			throw SC_INVALID_DATA;
		}
		StateXfer x(xfer);
		x.m_version = version;
		for (std::unique_ptr<RA3ScriptList> &list : st.sideScripts)
		{
			if (!list)
				continue;
			x.script(list->getScript());
			x.group(list->getScriptGroup());
		}
		x.item(st.activeBorder);
		x.item(st.cameraScrollLocked);
		x.item(st.activeImpassableAreas);
		x.item(st.namedReveals);
		x.flags(st.flags);
		x.item(st.counters);
		x.item(st.audioEndFrames);
		x.item(st.unitRefs);
		x.item(st.objectLists);
		x.item(st.unitWasInsideArea);
		x.item(st.unitExitedArea);
		x.item(st.activePaths);
		x.item(st.completedPaths);
		x.item(st.triggeredPowers);
		x.item(st.triggeredPowersFromUnit);
		x.item(st.lostObjectTypes);
		x.item(st.killRules);
		x.item(st.customObjectStatuses);
		x.item(st.customModelConditions);
		x.item(st.customModelConditionExpirations);
		x.item(st.scriptOutlines);
		x.item(st.scriptFlashUntil);
		x.item(st.disallowedBuildings);
		x.item(st.disallowedUpgrades);
		x.item(st.specialPowerAvail);
		x.item(st.maxPlayerPowerPoints);
		x.item(st.activeAIBeacons);
		x.item(st.aiMakeBasePlayers);
		x.item(st.activeTeamAttacks);
		x.item(st.scriptResult);
		x.item(st.pendingExitFrame);
		x.item(st.scriptsStopped);
		if (version >= 2)
		{
			x.item(st.autoAcquireUnits);
			x.item(st.autoAcquirePlayers);
			x.item(st.computerPowersPaused);
		}
		if (version >= 3)
		{
			x.item(st.speeches);
			x.item(st.speech);
			x.item(st.speechStart);
		}
		x.item(st.playerBasePower);
		x.item(st.playerMoneyCap);
		x.item(st.threatBonusDisabledPlayers);
		x.item(st.builtTypesByPlayer);
		x.item(st.builtCountsByPlayer);
		x.item(st.unitAttackedByPlayers);
		x.item(st.unitAttackedByTypes);
		x.item(st.playerAttackedByPlayers);
		x.item(st.attackedUnits);
		x.item(st.killedNamedUnitsByPlayer);
		x.item(st.killedTypesByPlayer);
		x.item(st.killedTypesByNamedUnit);
		x.item(st.namedDestroyedByTypes);
		x.item(st.destroyedBuildingsByPlayerPair);
		x.item(st.triggeredPowersAtPos);
		x.item(st.disabledSoundEvents);
		x.item(st.aiEnemyPriorities);
		x.item(st.aiPrioritySchemes);
		x.item(st.coopAllowedPlayers);
		x.item(st.skirmishAIActivePlayers);
		x.item(st.namesSeen);
		x.item(st.powerUses);
		x.item(st.lastTypeCounts);
		x.item(st.cameraAreas);
		x.item(st.sequences);
		x.item(st.teamHooks);
		xferTeams(x);
		if (version >= 4)
		{
			x.item(st.coopPartners);
			x.item(st.nextPartnerLook);
		}
		if (version >= 6)
			x.item(st.unpowered);
		if (version >= 7)
			x.shown(RA3Tutorial::savedState());
		if (version >= 8)
		{
			x.item(st.buildingStates);
			x.item(st.noHouseColor);
			x.item(st.clientFrozen);
			x.item(RA3Tutorial::savedState().uiShown);
		}
		if (version >= 9)
			x.item(st.areaRefs);
		if (version >= 10)
		{
			x.item(st.teamGates);
			x.item(st.volumeFade);
			x.item(st.soundsNotFaded);
			x.item(st.terrainHidden);
		}
		if (version >= 11)
		{
			x.item(st.aliases);
			x.item(st.teamRefs);
			x.item(st.teamPlaces);
			x.item(st.oldReferences);
		}
		else
			st.oldReferences = TRUE;
		if (xfer->getXferMode() == XFER_LOAD)
		{
			// (0x91E740, 0x91E230) a film that had not played to its end is queued again, from its beginning
			RA3Tutorial::savedState().radarMoviePlaying = false;
			if (version < 8)
				RA3Tutorial::showMilitaryCaption("", 0.0f);
			TheFramePacer->setClientFrozen(st.clientFrozen);
			if (st.speech.movie && st.speech.name.isNotEmpty())
			{
				st.speeches.insert(st.speeches.begin(), st.speech);
				st.speech = MapScriptState::Speech();
			}
			st.nameIndexCounter = INVALID_ID;
			st.nameIndex.clear();
			st.closeAreasAgain = !st.activeImpassableAreas.empty();
		}
	}

private:
	/// the teams' marks, kept by pointer, by the teams' ids
	static void xferTeams(StateXfer &x)
	{
		MapScriptState &st = state();
		std::set<TeamID> populated;
		std::set<TeamPrototypeID> created;
		for (const Team *t : st.populatedTeams)
			if (t)
				populated.insert(t->getID());
		for (const TeamPrototype *p : st.createdTeamProtos)
			if (p)
				created.insert(p->getID());
		x.item(populated);
		x.item(created);
		std::map<TeamPrototypeID, std::vector<ProtoScript> > protos;
		for (const auto &kv : st.protoScripts)
		{
			std::vector<ProtoScript> &all = protos[kv.first];
			all.assign(kv.second.generic, kv.second.generic + MAX_GENERIC_SCRIPTS);
			all.push_back(kv.second.production);
		}
		x.item(protos);
		if (!TheTeamFactory)
			return;
		st.populatedTeams.clear();
		for (const TeamID id : populated)
			if (const Team *t = TheTeamFactory->findTeamByID(id))
				st.populatedTeams.insert(t);
		st.createdTeamProtos.clear();
		for (const TeamPrototypeID id : created)
			if (const TeamPrototype *p = TheTeamFactory->findTeamPrototypeByID(id))
				st.createdTeamProtos.insert(p);
		for (auto &kv : protos)
		{
			const TeamPrototype *proto = TheTeamFactory->findTeamPrototypeByID(kv.first);
			if (!proto || kv.second.size() != MAX_GENERIC_SCRIPTS + 1)
				continue;
			ProtoScripts &scripts = genericScriptsOf(proto);
			for (size_t i = 0; i < MAX_GENERIC_SCRIPTS; ++i)
				scripts.generic[i].active = kv.second[i].active;
			ProtoScript &production = scripts.production;
			production.looked = FALSE;
			production.alwaysFalse = FALSE;
			if (kv.second.back().looked)
			{
				evaluateProductionCondition(proto);
				production.nextFrame = kv.second.back().nextFrame;
			}
		}
	}
};

} // namespace

Snapshot *stateSnapshot()
{
	static ScriptStateSnapshot s_snapshot;
	return &s_snapshot;
}

} // namespace RA3Scripts
