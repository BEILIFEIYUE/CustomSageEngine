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
Bool sequenceOn() { return scriptSwitchOn(GGC_LOGIC_ENV("GGC_RA3_SCRIPT_SEQ_OLD")); }
Bool disabledRuleOn() { return scriptSwitchOn(GGC_LOGIC_ENV("GGC_RA3_SCRIPT_DISABLED_OLD")); }
Int s_handingOver = 0;	///< inside handOver (RA3ScriptOps.inl)

Bool opsOn() { return scriptSwitchOn(GGC_LOGIC_ENV("GGC_RA3_SCRIPT_OPS_OLD")); }
/// what only Uprising's scripts have (the RAUScript*.inl), for its maps
Bool rauScriptsOn()
{
	return Sage::isUprisingData() && scriptSwitchOn(GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD")) && scriptSwitchOn(GGC_LOGIC_ENV("GGC_RAU_SCRIPTS_OLD"));
}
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
	std::map<std::string, ObjectID> unitRefs;			// normalized ref name -> ObjectID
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

PolygonTrigger *resolveTriggerArea(const AsciiString &areaName)
{
	if (areaName.isEmpty())
		return nullptr;
	if (!state().areaRefs.empty())
	{
		const auto ref = state().areaRefs.find(normalizeScriptKey(areaName));
		if (ref != state().areaRefs.end())
			return PolygonTrigger::getPolygonTriggerByName(ref->second);
	}
	if (PolygonTrigger *t = PolygonTrigger::getPolygonTriggerByName(areaName))
		return t;
	for (PolygonTrigger *p = PolygonTrigger::getFirstPolygonTrigger(); p; p = p->getNext())
		if (p->getTriggerName().compareNoCase(areaName.str()) == 0)
			return p;
	return nullptr;
}

// ---------------------------------------------------------------------------
// Player, Object, Team, Template, Upgrade & Tech Resolvers
// ---------------------------------------------------------------------------

Player *resolvePlayer(const AsciiString &rawName)
{
	if (!ThePlayerList)
		return nullptr;
	MapScriptState &st = state();
	if (rawName.isEmpty() || rawName.compareNoCase("<This Player>") == 0)
		return st.currentSidePlayer ? st.currentSidePlayer : ThePlayerList->getLocalPlayer();
	if (rawName.compareNoCase("<Local Player>") == 0 || rawName.compareNoCase("<1st Human Player>") == 0)
		return ThePlayerList->getLocalPlayer();
	if (rawName.compareNoCase("<This Player's Enemy>") == 0
	    || (RA3CampaignData5::campaignMissionR3On()
	        && (rawName.compareNoCase("<This Player's Enemies>") == 0 || rawName.compareNoCase("<1st Human Player's Enemies>") == 0)))
	{
		Player *me = (rawName.compareNoCase("<1st Human Player's Enemies>") == 0)
			? ThePlayerList->getLocalPlayer()
			: (st.currentSidePlayer ? st.currentSidePlayer : ThePlayerList->getLocalPlayer());
		if (me)
		{
			for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
			{
				Player *other = ThePlayerList->getNthPlayer(i);
				if (other && other != me && other->getDefaultTeam() && me->getRelationship(other->getDefaultTeam()) == ENEMIES)
					return other;
			}
		}
		return ThePlayerList->getLocalPlayer();
	}

	if (TheNameKeyGenerator)
	{
		const NameKeyType key = TheNameKeyGenerator->nameToKey(rawName);
		if (Player *p = ThePlayerList->findPlayerWithNameKey(key))
			return p;
	}

	if (TheSidesList)
	{
		for (Int i = 0; i < TheSidesList->getNumSides(); ++i)
		{
			SidesInfo *si = TheSidesList->getSideInfo(i);
			if (!si)
				continue;
			const AsciiString pn = si->getDict()->getAsciiString(TheKey_playerName);
			if (pn.compareNoCase(rawName.str()) == 0)
			{
				if (TheNameKeyGenerator)
					if (Player *p = ThePlayerList->findPlayerWithNameKey(TheNameKeyGenerator->nameToKey(pn)))
						return p;
				return ThePlayerList->getNthPlayer(i);
			}
		}
	}

	// Alias Player_1 <-> Player1 across official RA3 tutorial maps
	if (rawName.compareNoCase("Player_1") == 0 || rawName.compareNoCase("Player1") == 0)
	{
		const char *alt = (rawName.compareNoCase("Player_1") == 0) ? "Player1" : "Player_1";
		if (TheNameKeyGenerator)
			if (Player *p = ThePlayerList->findPlayerWithNameKey(TheNameKeyGenerator->nameToKey(AsciiString(alt))))
				return p;
		return ThePlayerList->getLocalPlayer();
	}

	return nullptr;
}

void resolveTargetPlayers(const AsciiString &rawName, std::vector<Player *> &out)
{
	out.clear();
	if (!ThePlayerList)
		return;
	if (rawName.compareNoCase("<All Players>") == 0)
	{
		for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
			if (Player *p = ThePlayerList->getNthPlayer(i))
				out.push_back(p);
		return;
	}
	if (rawName.compareNoCase("<All Human Players>") == 0)
	{
		for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
			if (Player *p = ThePlayerList->getNthPlayer(i))
				if (p->getPlayerType() == PLAYER_HUMAN)
					out.push_back(p);
		if (out.empty() && ThePlayerList->getLocalPlayer())
			out.push_back(ThePlayerList->getLocalPlayer());
		return;
	}
	if (rawName.compareNoCase("<All Computer Players>") == 0)
	{
		for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
			if (Player *p = ThePlayerList->getNthPlayer(i))
				if (p->getPlayerType() == PLAYER_COMPUTER)
					out.push_back(p);
		return;
	}
	if (RA3CampaignData5::campaignMissionR3On())
	{
		auto firstHumanPlayer = [&]() -> Player *
		{
			for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
				if (Player *p = ThePlayerList->getNthPlayer(i))
					if (p->getPlayerType() == PLAYER_HUMAN)
						return p;
			return ThePlayerList->getLocalPlayer();
		};
		if (rawName.compareNoCase("<1st Human Player's Allies incl Self>") == 0
		    || rawName.compareNoCase("<1st Human Player's Allies>") == 0)
		{
			const bool inclSelf = (rawName.compareNoCase("<1st Human Player's Allies incl Self>") == 0);
			if (Player *hp = firstHumanPlayer())
			{
				for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
				{
					Player *other = ThePlayerList->getNthPlayer(i);
					if (!other)
						continue;
					if (other == hp)
					{
						if (inclSelf)
							out.push_back(other);
					}
					else if (other->getDefaultTeam() && hp->getRelationship(other->getDefaultTeam()) == ALLIES)
					{
						out.push_back(other);
					}
				}
			}
			return;
		}
		if (rawName.compareNoCase("<This Player's Enemies>") == 0
		    || rawName.compareNoCase("<1st Human Player's Enemies>") == 0)
		{
			const MapScriptState &st = state();
			Player *refP = (rawName.compareNoCase("<1st Human Player's Enemies>") == 0)
				? firstHumanPlayer()
				: (st.currentSidePlayer ? st.currentSidePlayer : ThePlayerList->getLocalPlayer());
			if (refP)
			{
				for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
				{
					Player *other = ThePlayerList->getNthPlayer(i);
					if (other && other != refP && other->getDefaultTeam() && refP->getRelationship(other->getDefaultTeam()) == ENEMIES)
						out.push_back(other);
				}
			}
			return;
		}
	}
	if (Player *p = resolvePlayer(rawName))
		out.push_back(p);
}

/// The living object of a name (0x57F8E0's second look, over 0x5954C0's list of the named objects).
Object *findObjectByName(const char *wanted)
{
	if (!wanted || !*wanted || !TheGameLogic)
		return nullptr;
	MapScriptState &st = state();
	const std::string key = toLowerStr(wanted);
	const ObjectID created = TheGameLogic->getObjectIDCounter();
	const UnsignedInt now = TheGameLogic->getFrame();
	for (Int pass = 0; pass < 2; ++pass)
	{
		if (st.nameIndexCounter != created || st.nameIndexFrame != now)
		{
			st.nameIndex.clear();
			const auto add = [&st](const Object *obj)
			{
				if (obj && !obj->isEffectivelyDead() && obj->getName().isNotEmpty())
				{
					const std::string name = toLowerStr(obj->getName().str());
					st.nameIndex.emplace(name, obj->getID());
					st.namesSeen.insert(name);
				}
			};
			for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
			{
				add(obj);
				if (ContainModuleInterface *cm = obj->getContain())
					if (const ContainedItemsList *items = cm->getContainedItemsList())
						for (Object *sub : *items)
							add(sub);
			}
			st.nameIndexCounter = created;
			st.nameIndexFrame = now;
		}
		const auto it = st.nameIndex.find(key);
		if (it == st.nameIndex.end())
			return nullptr;
		Object *obj = TheGameLogic->findObjectByID(it->second);
		if (obj && !obj->isEffectivelyDead() && obj->getName().compareNoCase(wanted) == 0)
			return obj;
		st.nameIndexCounter = INVALID_ID;	// died or renamed since: another may have the name
	}
	return nullptr;
}

Object *resolveUnit(const AsciiString &rawName)
{
	if (rawName.isEmpty() || !TheGameLogic)
		return nullptr;
	MapScriptState &st = state();
	if (rawName.compareNoCase("<This Object>") == 0)
	{
		if (st.callingObject != INVALID_ID)
			return TheGameLogic->findObjectByID(st.callingObject);
		if (sequenceOn())
			return st.conditionObject != INVALID_ID ? TheGameLogic->findObjectByID(st.conditionObject) : nullptr;
		if (st.currentSeqUnitName.isNotEmpty() && st.currentSeqUnitName.compareNoCase("<This Object>") != 0)
			return resolveUnit(st.currentSeqUnitName);
		return nullptr;
	}

	auto tryLookup = [&](const char *str) -> Object *
	{
		if (!str || !*str)
			return nullptr;
		const std::string key = normalizeScriptKey(str);
		auto it = st.unitRefs.find(key);
		if (it != st.unitRefs.end())
		{
			Object *refObj = TheGameLogic->findObjectByID(it->second);
			if (refObj && !refObj->isEffectivelyDead())
				return refObj;
		}
		return findObjectByName(str);
	};

	if (Object *found = tryLookup(rawName.str()))
		return found;

	// Strip optional "Player_1/" or "<Side>/" prefix (e.g. "Player_1/UNIT - Initial Miner")
	const char *slash = strchr(rawName.str(), '/');
	if (slash && slash[1] != '\0')
		if (Object *found = tryLookup(slash + 1))
			return found;

	return nullptr;
}

TeamPrototype *resolveTeamPrototype(const AsciiString &rawName)
{
	if (rawName.isEmpty() || !TheTeamFactory)
		return nullptr;
	if (TeamPrototype *tp = TheTeamFactory->findTeamPrototype(rawName))
		return tp;

	MapScriptState &st = state();
	if (st.currentSidePlayer && strchr(rawName.str(), '/') == nullptr && TheSidesList)
	{
		for (Int i = 0; i < TheSidesList->getNumSides(); ++i)
		{
			SidesInfo *si = TheSidesList->getSideInfo(i);
			if (!si)
				continue;
			const AsciiString pn = si->getDict()->getAsciiString(TheKey_playerName);
			if (pn.isNotEmpty() && resolvePlayer(pn) == st.currentSidePlayer)
			{
				AsciiString qual = pn;
				qual.concat('/');
				qual.concat(rawName);
				if (TeamPrototype *tp = TheTeamFactory->findTeamPrototype(qual))
					return tp;
			}
		}
	}

	const std::string low = toLowerStr(rawName.str());
	const char *slash = strchr(rawName.str(), '/');
	const std::string bareLow = (slash && slash[1] != '\0') ? toLowerStr(slash + 1) : low;
	std::string altLow;
	if (low.compare(0, 9, "player_1/") == 0)
		altLow = "player1/" + low.substr(9);
	else if (low.compare(0, 8, "player1/") == 0)
		altLow = "player_1/" + low.substr(8);

	if (ThePlayerList)
	{
		TeamPrototype *bareMatch = nullptr;
		for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
		{
			Player *p = ThePlayerList->getNthPlayer(i);
			if (!p || !p->getPlayerTeams())
				continue;
			for (TeamPrototype *proto : *p->getPlayerTeams())
			{
				if (!proto)
					continue;
				const std::string pLow = toLowerStr(proto->getName().str());
				if (pLow == low || (!altLow.empty() && pLow == altLow))
					return proto;
				const size_t pSlash = pLow.find('/');
				const std::string pBare = (pSlash != std::string::npos) ? pLow.substr(pSlash + 1) : pLow;
				if (!bareLow.empty() && pBare == bareLow)
				{
					if (p == st.currentSidePlayer)
						return proto;
					if (!bareMatch)
						bareMatch = proto;
				}
			}
		}
		if (bareMatch)
			return bareMatch;
	}
	return nullptr;
}

Team *resolveTeam(const AsciiString &rawName)
{
	if (rawName.isEmpty() || !TheTeamFactory)
		return nullptr;
	MapScriptState &st = state();
	Team *const conditionTeam = st.conditionTeam != TEAM_ID_INVALID ? TheTeamFactory->findTeamByID(st.conditionTeam) : nullptr;
	if (teamScriptsOn() || sequenceOn())
	{
		// 0x573F90: the team a script was called for, then the one a sequential script runs on; also for their names, so
		// that a team with several instances means the one at hand
		if (rawName.compareNoCase("<This Team>") == 0)
			return st.callingTeam ? st.callingTeam : conditionTeam;
		std::string owner, name;
		splitName(rawName.str(), owner, name);
		for (Team *t : { st.callingTeam, conditionTeam })
			if (t && name == t->getName().str() && owner == nameOfPlayer(t->getControllingPlayer()))
				return t;
	}
	if (rawName.compareNoCase("<This Team>") == 0)
	{
		if (st.currentSeqTeam)
			return st.currentSeqTeam;
		if (st.currentSeqUnitName.isNotEmpty() && st.currentSeqUnitName.compareNoCase("<This Team>") != 0)
		{
			if (Team *t = resolveTeam(st.currentSeqUnitName))
				return t;
			if (Object *u = resolveUnit(st.currentSeqUnitName))
				if (u->getTeam())
					return u->getTeam();
		}
		return st.currentSidePlayer ? st.currentSidePlayer->getDefaultTeam() : nullptr;
	}
	if (Team *t = TheTeamFactory->findTeam(rawName))
		return t;
	if (TeamPrototype *proto = resolveTeamPrototype(rawName))
		return TheTeamFactory->findTeam(proto->getName());
	return nullptr;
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

Bool isCompletedPlayerObject(const Object *obj)
{
	if (!obj || obj->isEffectivelyDead())
		return FALSE;
	if (obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) || obj->testStatus(OBJECT_STATUS_SOLD))
		return FALSE;
	if (const Drawable *d = obj->getDrawable())
		if (d->getModelConditionFlags().test(MODELCONDITION_STRUCTURE_UNPACKING))
			return FALSE;
	return TRUE;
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

Bool isUnitSelectedByLocalPlayer(const Object *obj)
{
	if (!obj || obj->isEffectivelyDead())
		return FALSE;
	if (const Drawable *d = obj->getDrawable())
		if (d->isSelected())
			return TRUE;
	Player *local = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
	if (RA3GroupOrders::withoutGroups() && RA3Player::of(local))
	{
		const std::vector<ObjectID> ids = RA3Player::of(local)->getSelectedIDs();
		if (std::find(ids.begin(), ids.end(), obj->getID()) != ids.end())
			return TRUE;
	}
	else if (local && TheAI)
	{
		AIGroupPtr grp = TheAI->createGroup();
		if (grp)
		{
			local->getCurrentSelectionAsAIGroup(grp);
			const Bool inGrp = grp->isMember(const_cast<Object *>(obj));
#if RETAIL_COMPATIBLE_AIGROUP
			TheAI->destroyGroup(grp);
#else
			grp->removeAll();
#endif
			if (inGrp)
				return TRUE;
		}
	}
	return FALSE;
}

void updateUnitAreaExitState(const Object *obj, const AsciiString &areaName, PolygonTrigger *trig)
{
	if (!obj || obj->isEffectivelyDead() || !trig)
		return;
	MapScriptState &st = state();
	const std::pair<ObjectID, std::string> key(obj->getID(), toLowerStr(areaName.str()));
	const Bool inside = isPointInsideTrigger(effectiveObjectPosition(obj), trig);
	if (inside)
	{
		st.unitWasInsideArea.insert(key);
		st.unitExitedArea.erase(key);
	}
	else if (st.unitWasInsideArea.count(key) != 0)
	{
		st.unitExitedArea.insert(key);
	}
}

Waypoint *findFinalWaypointOfPath(const AsciiString &pathLabel, const Coord3D *nearPos)
{
	if (!TheTerrainLogic || pathLabel.isEmpty())
		return nullptr;
	Coord3D ref = nearPos ? *nearPos : Coord3D{0.0f, 0.0f, 0.0f};
	Waypoint *first = TheTerrainLogic->getClosestWaypointOnPath(&ref, pathLabel);
	if (!first)
	{
		for (Waypoint *w = TheTerrainLogic->getFirstWaypoint(); w; w = w->getNext())
		{
			if (w->getPathLabel1().compareNoCase(pathLabel.str()) == 0
			    || w->getPathLabel2().compareNoCase(pathLabel.str()) == 0
			    || w->getPathLabel3().compareNoCase(pathLabel.str()) == 0)
			{
				first = w;
				break;
			}
		}
	}
	if (!first)
		return nullptr;
	Waypoint *cur = first;
	std::set<const Waypoint *> visited;
	while (cur && visited.insert(cur).second && cur->getNumLinks() > 0)
	{
		Waypoint *nxt = cur->getLink(0);
		if (!nxt || visited.count(nxt) != 0)
			break;
		cur = nxt;
	}
	return cur;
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

Bool isObjectDiscoveredByPlayer(const Object *obj, const Player *observer)
{
	if (!obj || obj->isEffectivelyDead() || !observer)
		return FALSE;
	if (obj->getControllingPlayer() == observer)
		return TRUE;
	if (obj->testStatus(OBJECT_STATUS_STEALTHED) && !obj->testStatus(OBJECT_STATUS_DETECTED))
		return FALSE;
	const Int pIdx = observer->getPlayerIndex();
	if (ThePartitionManager)
	{
		const Coord3D pos = effectiveObjectPosition(obj);
		if (ThePartitionManager->getShroudStatusForPlayer(pIdx, &pos) == CELLSHROUD_CLEAR)
			return TRUE;
	}
	const ObjectShroudStatus st = obj->getShroudedStatus(pIdx);
	return (st == OBJECTSHROUD_CLEAR || st == OBJECTSHROUD_PARTIAL_CLEAR) ? TRUE : FALSE;
}

Bool doesUnitSightTarget(const Object *spotter, const Object *target)
{
	if (!spotter || spotter->isEffectivelyDead() || !target || target->isEffectivelyDead() || spotter == target)
		return FALSE;
	if (target->testStatus(OBJECT_STATUS_STEALTHED) && !target->testStatus(OBJECT_STATUS_DETECTED))
		return FALSE;
	const Real vis = std::max(150.0f, spotter->getVisionRange());
	const Coord3D sp = effectiveObjectPosition(spotter);
	const Coord3D tp = effectiveObjectPosition(target);
	const Real dx = tp.x - sp.x;
	const Real dy = tp.y - sp.y;
	return (dx * dx + dy * dy <= vis * vis) ? TRUE : FALSE;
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

Bool isSpecialPowerReadyForPlayer(Player *p, const AsciiString &powerName)
{
	if (!p || powerName.isEmpty() || !TheGameLogic)
		return FALSE;
	const RA3SpecialPowerTemplate *sp = resolveSpecialPowerTemplate(powerName.str());
	if (!sp)
		return FALSE;
	if (specialPowerAvailabilityForPlayer(p, sp->getName().str()) != POWER_AVAIL_AVAILABLE)
		return FALSE;
	const UnsignedInt now = TheGameLogic->getFrame();
	if (Object *book = TheGameLogic->findObjectByID(RA3Player::of(p)->getRA3SpellBook()))
		if (RA3SpecialPowerModule *spm = RA3ObjectExtension::specialPowerModule(book, sp))
			return (spm->isReady() || now >= spm->getReadyFrame()) ? TRUE : FALSE;
	for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		if (!obj || obj->isEffectivelyDead() || obj->getControllingPlayer() != p)
			continue;
		if (RA3SpecialPowerModule *spm = RA3ObjectExtension::specialPowerModule(obj, sp))
			if (spm->isReady() || now >= spm->getReadyFrame())
				return TRUE;
	}
	return FALSE;
}

// ---------------------------------------------------------------------------
// Phase T2: All 39 RA3 Symbolic Condition Evaluators
// ---------------------------------------------------------------------------

Relationship parseScriptRelation(const RA3ScriptParameter *p);

#include "RA3ScriptConds.inl"
#include "RAUScriptConds.inl"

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

	const UnsignedInt now = TheGameLogic ? TheGameLogic->getFrame() : 0;

	// 1. Logic, Flags, Timers, Counters & Media
	if (sym == "CONDITION_TRUE")
		return TRUE;
	if (sym == "CONDITION_FALSE")
		return FALSE;

	if (sym == "FLAG")
	{
		const std::string key = variableKey(paramStr(c, 0));
		const bool want = (paramInt(c, 1, 1) != 0);
		auto it = st.flags.find(key);
		const bool cur = (it != st.flags.end()) ? it->second : false;
		return cur == want;
	}

	if (sym == "TIMER_EXPIRED")
	{
		// 0x58B810 case 4
		const auto it = st.counters.find(timerKey(paramStr(c, 0)));
		return (it != st.counters.end() && it->second.running && it->second.value < 1) ? TRUE : FALSE;
	}

	if (sym == "COUNTER")
	{
		const Int cmp = paramInt(c, 1, RA3ScriptParameter::EQUAL);
		const Int rhs = paramInt(c, 2, 0);
		return compareInts(counterValue(paramStr(c, 0)), cmp, rhs);
	}

	if (sym == "HAS_FINISHED_AUDIO")
	{
		const std::string key = toLowerStr(paramStr(c, 0).str());
		auto it = st.audioEndFrames.find(key);
		return (it == st.audioEndFrames.end() || now >= it->second) ? TRUE : FALSE;
	}

	if (sym == "HAS_FINISHED_VIDEO")
	{
		const AsciiString &vid = paramStr(c, 0);
		return RA3Tutorial::hasFinishedVideo(vid.str()) ? TRUE : FALSE;
	}

	if (sym == "MISSION_HOT_SPOT_ACTIVE")
		return RA3Tutorial::isHotSpotActive(paramStr(c, 0).str()) ? TRUE : FALSE;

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
	if (sym == "CAMERA_ENTERED_AREA")
	{
		if (!TheTacticalView)
			return FALSE;
		PolygonTrigger *trig = resolveTriggerArea(paramStr(c, 0));
		return trig ? isPointInsideTrigger(TheTacticalView->getPosition(), trig) : FALSE;
	}

	if (sym == "CAMERA_SCROLL_DISTANCE")
	{
		const Real threshold = paramReal(c, 0, 0.0f);
		if (RA3Tutorial::isInputDisabled() || (TheTacticalView && TheTacticalView->isDoingScriptedCamera()))
			return FALSE;
		auto it = st.condCamBaseline.find(c);
		if (it == st.condCamBaseline.end())
			it = st.condCamBaseline.emplace(c, st.cumScrollDist).first;
		return (st.cumScrollDist - it->second) >= threshold;
	}

	if (sym == "CAMERA_ROTATE_DISTANCE")
	{
		const Real threshold = paramReal(c, 0, 0.0f);
		if (RA3Tutorial::isInputDisabled() || (TheTacticalView && TheTacticalView->isDoingScriptedCamera()))
			return FALSE;
		auto it = st.condCamBaseline.find(c);
		if (it == st.condCamBaseline.end())
			it = st.condCamBaseline.emplace(c, st.cumRotateDeg).first;
		return (st.cumRotateDeg - it->second) >= threshold;
	}

	if (sym == "CAMERA_ZOOM_DISTANCE")
	{
		const Real threshold = paramReal(c, 0, 0.0f);
		if (RA3Tutorial::isInputDisabled() || (TheTacticalView && TheTacticalView->isDoingScriptedCamera()))
			return FALSE;
		auto it = st.condCamBaseline.find(c);
		if (it == st.condCamBaseline.end())
			it = st.condCamBaseline.emplace(c, st.cumZoomDist).first;
		return (st.cumZoomDist - it->second) >= threshold;
	}

	// 3. Named Unit & Trigger Area Conditions
	if (sym == "NAMED_DESTROYED")
	{
		Object *u = resolveUnit(paramStr(c, 0));
		return (u == nullptr || u->isEffectivelyDead()) ? TRUE : FALSE;
	}

	if (sym == "NAMED_NOT_DESTROYED")
	{
		Object *u = resolveUnit(paramStr(c, 0));
		return (u != nullptr && !u->isEffectivelyDead()) ? TRUE : FALSE;
	}

	if (sym == "NAMED_SELECTED")
	{
		Object *u = resolveUnit(paramStr(c, 0));
		return isUnitSelectedByLocalPlayer(u);
	}

	if (sym == "NAMED_INSIDE_AREA")
	{
		Object *u = resolveUnit(paramStr(c, 0));
		PolygonTrigger *trig = resolveTriggerArea(paramStr(c, 1));
		if (!u || u->isEffectivelyDead() || !trig)
			return FALSE;
		return isPointInsideTrigger(effectiveObjectPosition(u), trig);
	}

	if (sym == "NAMED_OUTSIDE_AREA")
	{
		Object *u = resolveUnit(paramStr(c, 0));
		PolygonTrigger *trig = resolveTriggerArea(paramStr(c, 1));
		if (!u || u->isEffectivelyDead() || !trig)
			return FALSE;
		return !isPointInsideTrigger(effectiveObjectPosition(u), trig);
	}

	if (sym == "NAMED_EXITED_AREA")
	{
		Object *u = resolveUnit(paramStr(c, 0));
		const AsciiString &areaName = paramStr(c, 1);
		PolygonTrigger *trig = resolveTriggerArea(areaName);
		if (!u || u->isEffectivelyDead() || !trig)
			return FALSE;
		updateUnitAreaExitState(u, areaName, trig);
		return st.unitExitedArea.count(std::make_pair(u->getID(), toLowerStr(areaName.str()))) != 0 ? TRUE : FALSE;
	}

	if (sym == "NAMED_REACHED_WAYPOINTS_END")
	{
		Object *u = resolveUnit(paramStr(c, 0));
		const AsciiString &pathName = paramStr(c, 1);
		if (!u || u->isEffectivelyDead() || pathName.isEmpty())
			return FALSE;
		const std::pair<ObjectID, std::string> key(u->getID(), toLowerStr(pathName.str()));
		if (st.completedPaths.count(key) != 0)
			return TRUE;
		if (Waypoint *endWp = findFinalWaypointOfPath(pathName, u->getPosition()))
		{
			const Coord3D pos = effectiveObjectPosition(u);
			const Real dx = pos.x - endWp->getLocation()->x;
			const Real dy = pos.y - endWp->getLocation()->y;
			if (dx * dx + dy * dy <= 40.0f * 40.0f)
			{
				st.completedPaths.insert(key);
				return TRUE;
			}
		}
		return FALSE;
	}

	if (sym == "UNIT_HEALTH")
	{
		Object *u = resolveUnit(paramStr(c, 0));
		const Int cmp = paramInt(c, 1, RA3ScriptParameter::EQUAL);
		const Int rhsPct = paramInt(c, 2, 100);
		if (!u || u->isEffectivelyDead() || !u->getBodyModule())
			return compareInts(0, cmp, rhsPct);
		const Real maxHp = u->getBodyModule()->getMaxHealth();
		const Real curHp = u->getBodyModule()->getHealth();
		const Int pct = (maxHp > 0.0f) ? static_cast<Int>(std::floor((curHp / maxHp) * 100.0f + 0.5f)) : 0;
		return compareInts(pct, cmp, rhsPct);
	}

	if (sym == "UNIT_USING_STANCE")
	{
		Object *u = resolveUnit(paramStr(c, 0));
		const Int wantStance = paramInt(c, 1, 0);
		if (!u || u->isEffectivelyDead())
			return FALSE;
		Int curStance = RA3AIUpdateInterface::RA3_STANCE_GUARD;
		if (const RA3StancesBehavior *sb = RA3StancesBehavior::of(u))
			curStance = sb->currentStance();
		else if (const AIUpdateInterface *ai = u->getAI())
			curStance = RA3AIUpdateInterface::fromAI(ai)->getRA3Stance();
		return curStance == wantStance;
	}

	// 0x593180: open all the way; what is no gate is not open
	if (sym == "GATE_IS_OPEN")
	{
		const RA3GateOpenAndCloseBehavior *gate = opsOn() ? RA3GateOpenAndCloseBehavior::of(resolveUnit(paramStr(c, 0))) : nullptr;
		return gate && gate->isOpen();
	}

	if (sym == "UNIT_HAS_MODELCONDITION")
	{
		Object *u = resolveUnit(paramStr(c, 0));
		return unitHasRA3ModelCondition(u, paramStr(c, 1));
	}

	if (sym == "UNIT_HAS_OBJECT_STATUS")
	{
		Object *u = resolveUnit(paramStr(c, 0));
		return unitHasRA3ObjectStatus(u, paramStr(c, 1));
	}

	if (sym == "UNIT_HAS_UPGRADE")
	{
		Object *u = resolveUnit(paramStr(c, 0));
		const RA3UpgradeTemplate *upg = resolveUpgradeTemplate(paramStr(c, 1).str());
		if (!u || u->isEffectivelyDead() || !upg)
			return FALSE;
		if (RA3ObjectExtension::hasUpgrade(u, upg))
			return TRUE;
		if (upg->getUpgradeType() == RA3_UPGRADE_TYPE_PLAYER && u->getControllingPlayer() && RA3Player::of(u->getControllingPlayer())->hasRA3UpgradeComplete(upg))
			return TRUE;
		return FALSE;
	}

	if (sym == "BUILDING_GARRISONNED_BY_OBJECT_TYPE")
	{
		Object *bldg = resolveUnit(paramStr(c, 0));
		const AsciiString &objType = paramStr(c, 1);
		Player *player = resolvePlayer(paramStr(c, 2));
		if (!bldg || bldg->isEffectivelyDead() || !bldg->getContain())
			return FALSE;
		const ContainedItemsList *items = bldg->getContain()->getContainedItemsList();
		if (!items)
			return FALSE;
		for (Object *sub : *items)
		{
			if (!sub || sub->isEffectivelyDead())
				continue;
			if (player && sub->getControllingPlayer() != player)
				continue;
			if (objectMatchesTypeOrList(sub, objType))
				return TRUE;
		}
		return FALSE;
	}

	// 4. Team Conditions
	auto collectTeamOrAITeam = [&](const AsciiString &tName, std::vector<Object *> &members, Team **outTeam = nullptr) -> Bool
	{
		members.clear();
		Team *t = resolveTeam(tName);
		if (outTeam)
			*outTeam = t;
		if (t)
		{
			for (DLINK_ITERATOR<Object> it = t->iterate_TeamMemberList(); !it.done(); it.advance())
				if (Object *m = it.cur())
					if (!m->isEffectivelyDead())
						members.push_back(m);
			return TRUE;
		}
		if (RA3AI::campaignSkirmishAINew())
			return RA3AIPlayer::collectAITeamMembers(tName.str(), members);
		return FALSE;
	};

	if (sym == "TEAM_DESTROYED")
	{
		Team *t = nullptr;
		std::vector<Object *> members;
		if (!collectTeamOrAITeam(paramStr(c, 0), members, &t))
			return FALSE;
		if (t && st.populatedTeams.count(t) == 0)
			return FALSE;
		return members.empty() ? TRUE : FALSE;
	}

	if (sym == "TEAM_HAS_UNITS")
	{
		std::vector<Object *> members;
		if (!collectTeamOrAITeam(paramStr(c, 0), members))
			return FALSE;
		return !members.empty() ? TRUE : FALSE;
	}

	if (sym == "TEAM_COMPARE_NUM_MEMBERS")
	{
		std::vector<Object *> members;
		collectTeamOrAITeam(paramStr(c, 0), members);
		const Int cmp = paramInt(c, 1, RA3ScriptParameter::EQUAL);
		const Int rhs = paramInt(c, 2, 0);
		return compareInts(static_cast<Int>(members.size()), cmp, rhs);
	}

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

	if (sym == "PLAYER_TRIGGERED_SPECIAL_POWER")
	{
		Player *p = resolvePlayer(paramStr(c, 0));
		if (!p)
			return FALSE;
		const std::string pwr = RA3Tutorial::normalizeName(paramStr(c, 1).str());
		auto it = st.triggeredPowers.find(p->getPlayerIndex());
		return (it != st.triggeredPowers.end() && it->second.count(pwr) != 0) ? TRUE : FALSE;
	}

	if (sym == "PLAYER_TRIGGERED_SPECIAL_POWER_FROM_NAMED")
	{
		Player *p = resolvePlayer(paramStr(c, 0));
		const std::string pwr = RA3Tutorial::normalizeName(paramStr(c, 1).str());
		Object *u = resolveUnit(paramStr(c, 2));
		if (!p || !u)
			return FALSE;
		auto it = st.triggeredPowersFromUnit.find(std::make_pair(p->getPlayerIndex(), u->getID()));
		return (it != st.triggeredPowersFromUnit.end() && it->second.count(pwr) != 0) ? TRUE : FALSE;
	}

	if (sym == "PLAYER_LOST_OBJECT_TYPE")
	{
		Player *p = resolvePlayer(paramStr(c, 0));
		const AsciiString &typeOrList = paramStr(c, 1);
		if (!p || typeOrList.isEmpty())
			return FALSE;
		auto it = st.lostObjectTypes.find(p->getPlayerIndex());
		if (it == st.lostObjectTypes.end())
			return FALSE;
		if (isObjectListName(typeOrList))
		{
			auto listIt = st.objectLists.find(toLowerStr(typeOrList.str()));
			if (listIt != st.objectLists.end())
				for (const std::string &entry : listIt->second)
					if (it->second.count(entry) != 0)
						return TRUE;
			return FALSE;
		}
		return it->second.count(RA3Tutorial::normalizeName(typeOrList.str())) != 0 ? TRUE : FALSE;
	}

	if (sym == "PLAYER_HAS_OBJECT_COMPARISON")
	{
		Player *p = resolvePlayer(paramStr(c, 0));
		const Int cmp = paramInt(c, 1, RA3ScriptParameter::EQUAL);
		const Int rhs = paramInt(c, 2, 0);
		const AsciiString &typeOrList = paramStr(c, 3);
		Int count = 0;
		if (p && TheGameLogic)
		{
			for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
				if (obj->getControllingPlayer() == p && isCompletedPlayerObject(obj) && objectMatchesTypeOrList(obj, typeOrList))
					++count;
		}
		return compareInts(count, cmp, rhs);
	}

	if (sym == "PLAYER_HAS_COMPARISON_UNIT_TYPE_IN_TRIGGER_AREA")
	{
		Player *p = resolvePlayer(paramStr(c, 0));
		const Int cmp = paramInt(c, 1, RA3ScriptParameter::EQUAL);
		const Int rhs = paramInt(c, 2, 0);
		const AsciiString &typeOrList = paramStr(c, 3);
		PolygonTrigger *trig = resolveTriggerArea(paramStr(c, 4));
		Int count = 0;
		if (p && trig && TheGameLogic)
		{
			for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
			{
				if (obj->getControllingPlayer() == p && isCompletedPlayerObject(obj) && objectMatchesTypeOrList(obj, typeOrList)
				    && isPointInsideTrigger(effectiveObjectPosition(obj), trig))
					++count;
			}
		}
		return compareInts(count, cmp, rhs);
	}

	if (sym == "PLAYER_HAS_NUMBER_OBJECTS_WITH_MODELCONDITION")
	{
		Player *p = resolvePlayer(paramStr(c, 0));
		const Int cmp = paramInt(c, 1, RA3ScriptParameter::EQUAL);
		const Int rhs = paramInt(c, 2, 0);
		const AsciiString &condStr = paramStr(c, 3);
		Int count = 0;
		if (p && TheGameLogic)
		{
			for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
				if (obj->getControllingPlayer() == p && !obj->isEffectivelyDead() && unitHasRA3ModelCondition(obj, condStr))
					++count;
		}
		return compareInts(count, cmp, rhs);
	}

	if (sym == "PLAYER_HAS_COMPARISON_UNIT_KIND")
	{
		Player *p = resolvePlayer(paramStr(c, 0));
		const Int cmp = paramInt(c, 1, RA3ScriptParameter::EQUAL);
		const Int rhs = paramInt(c, 2, 0);
		const AsciiString &kindStr = paramStr(c, 3);
		Int count = 0;
		if (p)
		{
			if (kindStr.compareNoCase("BEACON") == 0)
			{
				auto bIt = st.activeAIBeacons.find(p->getPlayerIndex());
				if (bIt != st.activeAIBeacons.end() && bIt->second > 0)
					count += bIt->second;
				if (TheGameLogic && TheSageAssetManager)
				{
					for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
						if (obj->getControllingPlayer() == p && !obj->isEffectivelyDead() && obj->getTemplate()
						    && TheSageAssetManager->gameObjectKindOf(obj->getTemplate()->getName().str(), "BEACON"))
							++count;
				}
			}
			else if (TheGameLogic)
			{
				const int kBit = KindOfMaskType::getSingleBitFromName(kindStr.str());
				for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
				{
					if (obj->getControllingPlayer() != p || !isCompletedPlayerObject(obj))
						continue;
					if (kBit >= 0 && obj->isKindOf(static_cast<KindOfType>(kBit)))
						++count;
					else if (kBit < 0 && TheSageAssetManager && obj->getTemplate()
					         && TheSageAssetManager->gameObjectKindOf(obj->getTemplate()->getName().str(), kindStr.str()))
						++count;
				}
			}
		}
		return compareInts(count, cmp, rhs);
	}

	if (sym == "SKIRMISH_PLAYER_HAS_UNITS_IN_AREA")
	{
		Player *p = resolvePlayer(paramStr(c, 0));
		PolygonTrigger *trig = resolveTriggerArea(paramStr(c, 1));
		if (!p || !trig || !TheGameLogic)
			return FALSE;
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			if (obj->getControllingPlayer() != p || obj->isEffectivelyDead())
				continue;
			if (obj->isKindOf(KINDOF_INERT) || obj->isKindOf(KINDOF_SHRUBBERY) || obj->getID() == RA3Player::of(p)->getRA3SpellBook())
				continue;
			if (isPointInsideTrigger(effectiveObjectPosition(obj), trig))
				return TRUE;
		}
		return FALSE;
	}

	// 6. Phase 5 Campaign, Co-Op, Counter, Sighted, Combat & Area Conditions (45: 0x59AF10)
	if (campaignScriptsP5On())
	{
		if (sym == "CURRENT_PLATFORM")
		{
			// IDA 0x5739B0: PC build returns TRUE iff platform string is "PC" (FALSE for "360"/"PS3").
			return (paramStr(c, 0).compareNoCase("PC") == 0) ? TRUE : FALSE;
		}

		if (sym == "PLAYER_IS_HUMAN_OR_AI_PERSONALITY")
		{
			// IDA 0x58A450: "Human" checks human controller; otherwise matches that specific player's AI personality
			// (AIPlayer + 2224 AIPersonalityDefinition instance name).
			Player *p = resolvePlayer(paramStr(c, 0));
			const AsciiString &want = paramStr(c, 1);
			if (!p || want.isEmpty())
				return FALSE;
			if (opsOn() && RA3AI::campaignSkirmishAINew() && st.testPlayerPersonalities.count(p->getPlayerIndex()) == 0)
			{
				// (0x58A450) "Human": who has no computer to play for him; else that computer's personality, by its exact name
				const RA3AIPlayer *computer = RA3AIPlayer::of(p);
				if (want.compareNoCase("Human") == 0)
					return computer == nullptr;
				if (!computer)
					return FALSE;
				if (computer->getPersonality())
				{
					const char *name = strrchr(want.str(), ':');
					return _stricmp(computer->getPersonality()->name, name ? name + 1 : want.str()) == 0;
				}
			}
			if (want.compareNoCase("Human") == 0)
				return (p->getPlayerType() == PLAYER_HUMAN) ? TRUE : FALSE;
			if (p->getPlayerType() != PLAYER_COMPUTER)
				return FALSE;
			if (RA3CampaignData5::campaignMissionR3On())
			{
				auto stripPersPrefix = [](const char *s) -> const char *
				{
					if (!s)
						return "";
					const char *lastColon = strrchr(s, ':');
					const char *lastSlash = strrchr(s, '/');
					const char *tail = s;
					if (lastColon && lastColon + 1 > tail)
						tail = lastColon + 1;
					if (lastSlash && lastSlash + 1 > tail)
						tail = lastSlash + 1;
					return tail;
				};
				auto persMatch = [&](const char *have, const char *wanted) -> bool
				{
					if (!have || !*have || !wanted || !*wanted)
						return false;
					if (_stricmp(have, wanted) == 0)
						return true;
					const char *h = stripPersPrefix(have);
					const char *w = stripPersPrefix(wanted);
					if (_stricmp(h, w) == 0)
						return true;
					if (h[0] >= '1' && h[0] <= '9' && _stricmp(h + 1, w) == 0)
						return true;
					if (w[0] >= '1' && w[0] <= '9' && _stricmp(h, w + 1) == 0)
						return true;
					return false;
				};

				auto ovIt = st.testPlayerPersonalities.find(p->getPlayerIndex());
				if (ovIt != st.testPlayerPersonalities.end() && !ovIt->second.empty())
					return persMatch(ovIt->second.c_str(), want.str()) ? TRUE : FALSE;

				// (Phase 2: IDA 0x0058A450) Live RA3AIPlayer personality (+2224 AIPersonalityDefinition)
				if (RA3AI::campaignSkirmishAINew())
				{
					if (const RA3AIPlayer *ra3ai = RA3AIPlayer::of(p))
						if (ra3ai->getPersonality() && persMatch(ra3ai->getPersonality()->name, want.str()))
							return TRUE;
				}

				const AsciiString pName = TheNameKeyGenerator
					? TheNameKeyGenerator->keyToName(p->getPlayerNameKey())
					: AsciiString::TheEmptyString;

				if (TheSidesList && pName.isNotEmpty())
				{
					const NameKeyType aiPersKey = NAMEKEY("aiPersonality");
					for (Int i = 0; i < TheSidesList->getNumSides(); ++i)
					{
						SidesInfo *si = TheSidesList->getSideInfo(i);
						if (!si || !si->getDict())
							continue;
						const AsciiString sidePName = si->getDict()->getAsciiString(TheKey_playerName);
						if (sidePName.compareNoCase(pName.str()) == 0)
						{
							Bool exists = FALSE;
							const AsciiString dictPers = si->getDict()->getAsciiString(aiPersKey, &exists);
							if (exists && dictPers.isNotEmpty() && persMatch(dictPers.str(), want.str()))
								return TRUE;
							break;
						}
					}
				}

				if (RA3CampaignData5::isMissionActive()
				    && !RA3CampaignData5::activeMission().commanderPersonality.empty()
				    && (pName.compareNoCase("Player_2") == 0 || pName.compareNoCase("Player2") == 0))
				{
					if (persMatch(RA3CampaignData5::activeMission().commanderPersonality.c_str(), want.str()))
						return TRUE;
				}

				if (_strnicmp(pName.str(), "player", 6) == 0 && std::isdigit(static_cast<unsigned char>(pName.str()[6])))
				{
					const int slot = atoi(pName.str() + 6);
					if (slot >= 0 && slot < 8)
					{
						const char *pers = RA3Game::skirmishAIPersonality(slot);
						if (persMatch(pers, want.str()))
							return TRUE;
					}
				}
				return FALSE;
			}
			for (int slot = 0; slot < 8; ++slot)
			{
				const char *pers = RA3Game::skirmishAIPersonality(slot);
				if (pers && *pers && _stricmp(pers, want.str()) == 0)
					return TRUE;
			}
			return FALSE;
		}

		if (sym == "COUNTER_COUNTER")
		{
			// IDA 0x589440
			return compareInts(counterValue(paramStr(c, 0)), paramInt(c, 1, RA3ScriptParameter::EQUAL), counterValue(paramStr(c, 2)));
		}

		if (sym == "COUNTER_SECONDS")
		{
			// IDA 0x589530: compares counter frame count against ceil(seconds * 15.0f)
			return compareInts(counterValue(paramStr(c, 0)), paramInt(c, 1, RA3ScriptParameter::EQUAL),
			                   secondsToFrames(paramReal(c, 2, 0.0f)));
		}

		if (sym == "BUILT_BY_PLAYER")
		{
			const AsciiString &typeOrList = paramStr(c, 0);
			Player *p = resolvePlayer(paramStr(c, 1));
			if (!p || typeOrList.isEmpty())
				return FALSE;
			auto it = st.builtTypesByPlayer.find(p->getPlayerIndex());
			if (it == st.builtTypesByPlayer.end())
				return FALSE;
			if (typeOrList.startsWithNoCase("_OBJECT LIST_"))
			{
				auto lIt = st.objectLists.find(toLowerStr(typeOrList.str()));
				if (lIt != st.objectLists.end())
					for (const std::string &entry : lIt->second)
						if (it->second.count(entry) != 0)
							return TRUE;
				return FALSE;
			}
			return it->second.count(RA3Tutorial::normalizeName(typeOrList.str())) != 0 ? TRUE : FALSE;
		}

		if (sym == "NAMED_OWNED_BY_PLAYER")
		{
			Player *p = resolvePlayer(paramStr(c, 0));
			Object *u = resolveUnit(paramStr(c, 1));
			return (p && u && !u->isEffectivelyDead() && u->getControllingPlayer() == p) ? TRUE : FALSE;
		}

		if (sym == "NAMED_BUILDING_IS_EMPTY")
		{
			Object *u = resolveUnit(paramStr(c, 0));
			if (!u || u->isEffectivelyDead())
				return FALSE;
			const ContainModuleInterface *cm = u->getContain();
			return (!cm || cm->getContainCount() == 0) ? TRUE : FALSE;
		}

		if (sym == "NAMED_DYING")
		{
			Object *u = resolveUnit(paramStr(c, 0));
			if (!u)
				return TRUE;
			if (u->isEffectivelyDead() || unitHasRA3ModelCondition(u, AsciiString("DYING")))
				return TRUE;
			return FALSE;	// (a body without health is isEffectivelyDead)
		}

		if (sym == "NAMED_DISCOVERED")
		{
			Player *observer = resolvePlayer(paramStr(c, 0));
			Object *u = resolveUnit(paramStr(c, 1));
			return isObjectDiscoveredByPlayer(u, observer);
		}

		if (sym == "TEAM_DISCOVERED")
		{
			Player *observer = resolvePlayer(paramStr(c, 0));
			Team *t = resolveTeam(paramStr(c, 1));
			if (!observer || !t)
				return FALSE;
			for (DLINK_ITERATOR<Object> it = t->iterate_TeamMemberList(); !it.done(); it.advance())
				if (isObjectDiscoveredByPlayer(it.cur(), observer))
					return TRUE;
			return FALSE;
		}

		if (sym == "ENEMY_SIGHTED")
		{
			Object *spotter = resolveUnit(paramStr(c, 0));
			const Relationship wantRel = parseScriptRelation(c->getParameter(1));
			Player *targetPlayer = resolvePlayer(paramStr(c, 2));
			if (!spotter || spotter->isEffectivelyDead() || !TheGameLogic)
				return FALSE;
			for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
			{
				if (!obj || obj->isEffectivelyDead() || obj == spotter || obj->isKindOf(KINDOF_INERT))
					continue;
				if (targetPlayer && obj->getControllingPlayer() != targetPlayer)
					continue;
				if (spotter->getRelationship(obj) != wantRel)
					continue;
				if (doesUnitSightTarget(spotter, obj))
					return TRUE;
			}
			return FALSE;
		}

		if (sym == "ENEMY_SIGHTED_BY_TEAM")
		{
			Team *t = resolveTeam(paramStr(c, 0));
			const Relationship wantRel = parseScriptRelation(c->getParameter(1));
			Player *targetPlayer = resolvePlayer(paramStr(c, 2));
			if (!t || !TheGameLogic)
				return FALSE;
			for (DLINK_ITERATOR<Object> it = t->iterate_TeamMemberList(); !it.done(); it.advance())
			{
				Object *spotter = it.cur();
				if (!spotter || spotter->isEffectivelyDead())
					continue;
				for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
				{
					if (!obj || obj->isEffectivelyDead() || obj == spotter || obj->isKindOf(KINDOF_INERT))
						continue;
					if (targetPlayer && obj->getControllingPlayer() != targetPlayer)
						continue;
					if (spotter->getRelationship(obj) != wantRel)
						continue;
					if (doesUnitSightTarget(spotter, obj))
						return TRUE;
				}
			}
			return FALSE;
		}

		if (sym == "TYPE_SIGHTED")
		{
			Object *spotter = resolveUnit(paramStr(c, 0));
			const AsciiString &typeOrList = paramStr(c, 1);
			Player *targetPlayer = resolvePlayer(paramStr(c, 2));
			if (!spotter || spotter->isEffectivelyDead() || typeOrList.isEmpty() || !TheGameLogic)
				return FALSE;
			for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
			{
				if (!obj || obj->isEffectivelyDead() || obj == spotter)
					continue;
				if (targetPlayer && obj->getControllingPlayer() != targetPlayer)
					continue;
				if (!objectMatchesTypeOrList(obj, typeOrList))
					continue;
				if (doesUnitSightTarget(spotter, obj))
					return TRUE;
			}
			return FALSE;
		}

		if (sym == "TYPE_SELECTED")
		{
			const AsciiString &typeOrList = paramStr(c, 0);
			if (typeOrList.isEmpty() || !TheGameLogic)
				return FALSE;
			for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
			{
				if (!obj || obj->isEffectivelyDead())
					continue;
				if (objectMatchesTypeOrList(obj, typeOrList) && isUnitSelectedByLocalPlayer(obj))
					return TRUE;
			}
			return FALSE;
		}

		if (sym == "NAMED_ATTACKED_BY_PLAYER")
		{
			Object *u = resolveUnit(paramStr(c, 0));
			Player *atk = resolvePlayer(paramStr(c, 1));
			if (!u || !atk)
				return FALSE;
			auto it = st.unitAttackedByPlayers.find(u->getID());
			return (it != st.unitAttackedByPlayers.end() && it->second.count(atk->getPlayerIndex()) != 0) ? TRUE : FALSE;
		}

		if (sym == "NAMED_ATTACKED_BY_OBJECTTYPE")
		{
			Object *u = resolveUnit(paramStr(c, 0));
			const AsciiString &typeOrList = paramStr(c, 1);
			if (!u || typeOrList.isEmpty())
				return FALSE;
			auto it = st.unitAttackedByTypes.find(u->getID());
			if (it == st.unitAttackedByTypes.end())
				return FALSE;
			if (typeOrList.startsWithNoCase("_OBJECT LIST_"))
			{
				auto lIt = st.objectLists.find(toLowerStr(typeOrList.str()));
				if (lIt != st.objectLists.end())
					for (const std::string &entry : lIt->second)
						if (it->second.count(entry) != 0)
							return TRUE;
				return FALSE;
			}
			return it->second.count(RA3Tutorial::normalizeName(typeOrList.str())) != 0 ? TRUE : FALSE;
		}

		if (sym == "TEAM_ATTACKED_BY_PLAYER")
		{
			Team *t = resolveTeam(paramStr(c, 0));
			Player *atk = resolvePlayer(paramStr(c, 1));
			if (!t || !atk)
				return FALSE;
			for (DLINK_ITERATOR<Object> it = t->iterate_TeamMemberList(); !it.done(); it.advance())
			{
				if (Object *m = it.cur())
				{
					auto aIt = st.unitAttackedByPlayers.find(m->getID());
					if (aIt != st.unitAttackedByPlayers.end() && aIt->second.count(atk->getPlayerIndex()) != 0)
						return TRUE;
				}
			}
			return FALSE;
		}

		if (sym == "TEAM_ATTACKED_BY_OBJECTTYPE")
		{
			Team *t = resolveTeam(paramStr(c, 0));
			const AsciiString &typeOrList = paramStr(c, 1);
			if (!t || typeOrList.isEmpty())
				return FALSE;
			const std::string wantNorm = RA3Tutorial::normalizeName(typeOrList.str());
			for (DLINK_ITERATOR<Object> it = t->iterate_TeamMemberList(); !it.done(); it.advance())
			{
				Object *m = it.cur();
				if (!m)
					continue;
				auto aIt = st.unitAttackedByTypes.find(m->getID());
				if (aIt == st.unitAttackedByTypes.end())
					continue;
				if (typeOrList.startsWithNoCase("_OBJECT LIST_"))
				{
					auto lIt = st.objectLists.find(toLowerStr(typeOrList.str()));
					if (lIt != st.objectLists.end())
						for (const std::string &entry : lIt->second)
							if (aIt->second.count(entry) != 0)
								return TRUE;
				}
				else if (aIt->second.count(wantNorm) != 0)
				{
					return TRUE;
				}
			}
			return FALSE;
		}

		if (sym == "SKIRMISH_PLAYER_HAS_BEEN_ATTACKED_BY_PLAYER")
		{
			Player *vic = resolvePlayer(paramStr(c, 0));
			Player *atk = resolvePlayer(paramStr(c, 1));
			if (!vic || !atk)
				return FALSE;
			auto it = st.playerAttackedByPlayers.find(vic->getPlayerIndex());
			return (it != st.playerAttackedByPlayers.end() && it->second.count(atk->getPlayerIndex()) != 0) ? TRUE : FALSE;
		}

		if (sym == "TEAM_IS_ATTACKED_AND_CANNOT_RETALIATE_ANY")
		{
			Team *t = resolveTeam(paramStr(c, 0));
			if (!t)
				return FALSE;
			for (DLINK_ITERATOR<Object> it = t->iterate_TeamMemberList(); !it.done(); it.advance())
			{
				Object *m = it.cur();
				if (!m || m->isEffectivelyDead())
					continue;
				if (st.attackedUnits.count(m->getID()) != 0 && (!m->isKindOf(KINDOF_CAN_ATTACK) || m->isKindOf(KINDOF_CANNOT_RETALIATE)))
					return TRUE;
			}
			return FALSE;
		}

		if (sym == "NAMED_DESTROYED_BY_OBJECTTYPE")
		{
			const std::string unitKey = normalizeScriptKey(paramStr(c, 0));
			const AsciiString &typeOrList = paramStr(c, 1);
			auto it = st.namedDestroyedByTypes.find(unitKey);
			if (it == st.namedDestroyedByTypes.end() || typeOrList.isEmpty())
				return FALSE;
			if (typeOrList.startsWithNoCase("_OBJECT LIST_"))
			{
				auto lIt = st.objectLists.find(toLowerStr(typeOrList.str()));
				if (lIt != st.objectLists.end())
					for (const std::string &entry : lIt->second)
						if (it->second.count(entry) != 0)
							return TRUE;
				return FALSE;
			}
			return it->second.count(RA3Tutorial::normalizeName(typeOrList.str())) != 0 ? TRUE : FALSE;
		}

		if (sym == "PLAYER_HAS_KILLED_NAMED_UNIT")
		{
			Player *killer = resolvePlayer(paramStr(c, 0));
			const std::string vicKey = normalizeScriptKey(paramStr(c, 1));
			if (!killer || vicKey.empty())
				return FALSE;
			const char *slash = strchr(paramStr(c, 1).str(), '/');
			const std::string bareKey = (slash && slash[1] != '\0') ? normalizeScriptKey(slash + 1) : vicKey;
			auto it = st.killedNamedUnitsByPlayer.find(killer->getPlayerIndex());
			if (it == st.killedNamedUnitsByPlayer.end())
				return FALSE;
			return (it->second.count(vicKey) != 0 || it->second.count(bareKey) != 0) ? TRUE : FALSE;
		}

		if (sym == "PLAYER_HAS_KILLED_TYPE_UNITS")
		{
			Player *killer = resolvePlayer(paramStr(c, 0));
			const Int minCount = paramInt(c, 1, 1);
			const AsciiString &typeOrList = paramStr(c, 2);
			if (!killer || typeOrList.isEmpty())
				return FALSE;
			Int count = 0;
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
			return count >= minCount ? TRUE : FALSE;
		}

		if (sym == "NAMED_HAS_KILLED_COMPARISON_UNIT_TYPE")
		{
			const AsciiString &rawUnit = paramStr(c, 0);
			const Int cmp = paramInt(c, 1, RA3ScriptParameter::GREATER_EQUAL);
			const Int rhs = paramInt(c, 2, 1);
			const AsciiString &typeOrList = paramStr(c, 3);
			if (opsOn() && !unitOrRemains(rawUnit))		// 0x594DA0
				return FALSE;
			std::string unitKey = normalizeScriptKey(rawUnit);
			if (Object *u = resolveUnit(rawUnit))
				if (u->getName().isNotEmpty())
					unitKey = normalizeScriptKey(u->getName());
			Int count = 0;
			auto it = st.killedTypesByNamedUnit.find(unitKey);
			if (it != st.killedTypesByNamedUnit.end())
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
			return compareInts(count, cmp, rhs);
		}

		if (sym == "PLAYER_DESTROYED_N_BUILDINGS_PLAYER")
		{
			Player *killer = resolvePlayer(paramStr(c, 0));
			const Int minCount = paramInt(c, 1, 1);
			Player *victim = resolvePlayer(paramStr(c, 2));
			if (!killer || !victim)
				return FALSE;
			auto it = st.destroyedBuildingsByPlayerPair.find(std::make_pair(killer->getPlayerIndex(), victim->getPlayerIndex()));
			const Int count = (it != st.destroyedBuildingsByPlayerPair.end()) ? it->second : 0;
			return count >= minCount ? TRUE : FALSE;
		}

		if (sym == "PLAYER_HAS_POWER")
		{
			Player *p = resolvePlayer(paramStr(c, 0));
			return (p && p->getEnergy() && p->getEnergy()->hasSufficientPower()) ? TRUE : FALSE;
		}

		if (sym == "PLAYER_HAS_NO_POWER")
		{
			Player *p = resolvePlayer(paramStr(c, 0));
			return (p && p->getEnergy() && !p->getEnergy()->hasSufficientPower()) ? TRUE : FALSE;
		}

		if (sym == "PLAYER_EXCESS_POWER_COMPARE_VALUE")
		{
			Player *p = resolvePlayer(paramStr(c, 0));
			const Int cmp = paramInt(c, 1, RA3ScriptParameter::GREATER_EQUAL);
			const Int rhs = paramInt(c, 2, 0);
			const Int excess = (p && p->getEnergy()) ? (p->getEnergy()->getProduction() - p->getEnergy()->getConsumption()) : 0;
			return compareInts(excess, cmp, rhs);
		}

		if (sym == "PLAYER_HAS_COMPARISON_POWER_POINTS")
		{
			// IDA 0x58A5C0: compares player tech/protocol points
			Player *p = resolvePlayer(paramStr(c, 0));
			const Int cmp = paramInt(c, 1, RA3ScriptParameter::GREATER_EQUAL);
			const Int rhs = paramInt(c, 2, 0);
			const Int lhs = (p && RA3Player::techManagerOf(p)) ? RA3Player::techManagerOf(p)->getTechPoints() : 0;
			return compareInts(lhs, cmp, rhs);
		}

		if (sym == "PLAYER_HAS_COMPARISON_UNIT_KIND_IN_TRIGGER_AREA")
		{
			Player *p = resolvePlayer(paramStr(c, 0));
			const Int cmp = paramInt(c, 1, RA3ScriptParameter::EQUAL);
			const Int rhs = paramInt(c, 2, 0);
			const AsciiString &kindStr = paramStr(c, 3);
			PolygonTrigger *trig = resolveTriggerArea(paramStr(c, 4));
			Int count = 0;
			if (p && trig && TheGameLogic)
			{
				for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
				{
					if (obj->getControllingPlayer() == p && isCompletedPlayerObject(obj)
					    && objectMatchesKindOfName(obj, kindStr)
					    && isPointInsideTrigger(effectiveObjectPosition(obj), trig))
						++count;
				}
			}
			return compareInts(count, cmp, rhs);
		}

		if (sym == "PLAYER_HAS_COMPARISON_UNIT_TYPE_IN_TRIGGER_AREA_COMPLETELY_BUILT")
		{
			Player *p = resolvePlayer(paramStr(c, 0));
			const Int cmp = paramInt(c, 1, RA3ScriptParameter::EQUAL);
			const Int rhs = paramInt(c, 2, 0);
			const AsciiString &typeOrList = paramStr(c, 3);
			PolygonTrigger *trig = resolveTriggerArea(paramStr(c, 4));
			Int count = 0;
			if (p && trig && TheGameLogic)
			{
				for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
				{
					if (obj->getControllingPlayer() == p && isCompletedPlayerObject(obj)
					    && !unitHasRA3ObjectStatus(obj, AsciiString("UNPACKING"))
					    && objectMatchesTypeOrList(obj, typeOrList)
					    && isPointInsideTrigger(effectiveObjectPosition(obj), trig))
						++count;
				}
			}
			return compareInts(count, cmp, rhs);
		}

		if (sym == "PLAYER_HAS_NUMBER_OBJECTS_WITH_OBJECT_STATUS")
		{
			Player *p = resolvePlayer(paramStr(c, 0));
			const Int cmp = paramInt(c, 1, RA3ScriptParameter::EQUAL);
			const Int rhs = paramInt(c, 2, 0);
			const AsciiString &statusStr = paramStr(c, 3);
			Int count = 0;
			if (p && TheGameLogic)
			{
				for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
					if (obj->getControllingPlayer() == p && !obj->isEffectivelyDead() && unitHasRA3ObjectStatus(obj, statusStr))
						++count;
			}
			return compareInts(count, cmp, rhs);
		}

		if (sym == "PLAYER_HAS_NUM_UNITS_WITH_UPGRADE")
		{
			Player *p = resolvePlayer(paramStr(c, 0));
			const Int minCount = paramInt(c, 1, 1);
			const RA3UpgradeTemplate *upg = resolveUpgradeTemplate(paramStr(c, 2).str());
			if (!p || !upg || !TheGameLogic)
				return FALSE;
			if (upg->getUpgradeType() == RA3_UPGRADE_TYPE_PLAYER && RA3Player::of(p)->hasRA3UpgradeComplete(upg))
				return (minCount <= 1) ? TRUE : FALSE;
			Int count = 0;
			for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
			{
				if (obj->getControllingPlayer() == p && !obj->isEffectivelyDead() && RA3ObjectExtension::hasUpgrade(obj, upg))
					++count;
			}
			return count >= minCount ? TRUE : FALSE;
		}

		if (sym == "PLAYER_TRIGGERED_SPECIAL_POWER_IN_AREA")
		{
			Player *p = resolvePlayer(paramStr(c, 0));
			const std::string pwr = RA3Tutorial::normalizeName(paramStr(c, 1).str());
			PolygonTrigger *trig = resolveTriggerArea(paramStr(c, 2));
			if (!p || pwr.empty() || !trig)
				return FALSE;
			auto it = st.triggeredPowersAtPos.find(p->getPlayerIndex());
			if (it == st.triggeredPowersAtPos.end())
				return FALSE;
			for (const auto &rec : it->second)
				if (rec.first == pwr && isPointInsideTrigger(rec.second, trig))
					return TRUE;
			return FALSE;
		}

		if (sym == "SKIRMISH_PLAYER_HAS_COMPARISON_GARRISONED")
		{
			Player *p = resolvePlayer(paramStr(c, 0));
			const Int cmp = paramInt(c, 1, RA3ScriptParameter::EQUAL);
			const Int rhs = paramInt(c, 2, 0);
			Int count = 0;
			if (p && TheGameLogic)
			{
				for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
				{
					if (!obj || obj->isEffectivelyDead() || !obj->isKindOf(KINDOF_STRUCTURE))
						continue;
					const ContainModuleInterface *cm = obj->getContain();
					if (!cm || !cm->isGarrisonable() || cm->getContainCount() == 0)
						continue;
					if (cm->getApparentControllingPlayer(p) == p || obj->getControllingPlayer() == p)
						++count;
				}
			}
			return compareInts(count, cmp, rhs);
		}

		if (sym == "SKIRMISH_SPECIAL_POWER_READY")
		{
			return isSpecialPowerReadyForPlayer(resolvePlayer(paramStr(c, 0)), paramStr(c, 1));
		}

		if (sym == "TEAM_ALL_HAS_OBJECT_STATUS")
		{
			std::vector<Object *> members;
			const AsciiString &statusStr = paramStr(c, 1);
			if (!collectTeamOrAITeam(paramStr(c, 0), members) || members.empty())
				return FALSE;
			for (Object *m : members)
				if (!unitHasRA3ObjectStatus(m, statusStr))
					return FALSE;
			return TRUE;
		}

		if (sym == "TEAM_SOME_HAVE_OBJECT_STATUS")
		{
			std::vector<Object *> members;
			const AsciiString &statusStr = paramStr(c, 1);
			if (!collectTeamOrAITeam(paramStr(c, 0), members))
				return FALSE;
			for (Object *m : members)
				if (unitHasRA3ObjectStatus(m, statusStr))
					return TRUE;
			return FALSE;
		}

		if (sym == "TEAM_CREATED")
		{
			if (TeamPrototype *tp = resolveTeamPrototype(paramStr(c, 0)))
			{
				if (st.createdTeamProtos.count(tp) != 0)
					return TRUE;
				if (Team *t = TheTeamFactory ? TheTeamFactory->findTeam(tp->getName()) : nullptr)
				{
					if (st.populatedTeams.count(t) != 0)
						return TRUE;
					for (DLINK_ITERATOR<Object> it = t->iterate_TeamMemberList(); !it.done(); it.advance())
						if (Object *m = it.cur())
							if (!m->isEffectivelyDead())
								return TRUE;
				}
			}
			return FALSE;
		}

		if (sym == "TEAM_CAN_PATH_TO_WAYPOINT")
		{
			std::vector<Object *> members;
			Waypoint *wp = TheTerrainLogic ? TheTerrainLogic->getWaypointByName(paramStr(c, 1)) : nullptr;
			if (!wp || !collectTeamOrAITeam(paramStr(c, 0), members))
				return FALSE;
			for (Object *m : members)
			{
				if (!TheAI || !TheAI->pathfinder())
					return TRUE;
				AIUpdateInterface *ai = m->getAIUpdateInterface();
				if (!ai)
					continue;
				Coord3D dst = *wp->getLocation();
				if (TheAI->pathfinder()->slowDoesPathExist(m, m->getPosition(), &dst))
					return TRUE;
			}
			return FALSE;
		}

		if (sym == "TEAM_HAS_FEWER_THAN_X_UNITS_WITH_KINDOF")
		{
			std::vector<Object *> members;
			collectTeamOrAITeam(paramStr(c, 0), members);
			const Int xLimit = paramInt(c, 1, 0);
			const AsciiString &kindStr = paramStr(c, 2);
			Int count = 0;
			for (Object *m : members)
				if (objectMatchesKindOfName(m, kindStr))
					++count;
			return (count < xLimit) ? TRUE : FALSE;
		}

		if (sym == "TEAM_INSIDE_AREA_PARTIALLY")
		{
			std::vector<Object *> members;
			PolygonTrigger *trig = resolveTriggerArea(paramStr(c, 1));
			if (!trig || !collectTeamOrAITeam(paramStr(c, 0), members))
				return FALSE;
			for (Object *m : members)
				if (isPointInsideTrigger(effectiveObjectPosition(m), trig))
					return TRUE;
			return FALSE;
		}

		if (sym == "TEAM_INSIDE_AREA_ENTIRELY")
		{
			std::vector<Object *> members;
			PolygonTrigger *trig = resolveTriggerArea(paramStr(c, 1));
			if (!trig || !collectTeamOrAITeam(paramStr(c, 0), members) || members.empty())
				return FALSE;
			for (Object *m : members)
				if (!isPointInsideTrigger(effectiveObjectPosition(m), trig))
					return FALSE;
			return TRUE;
		}

		if (sym == "TEAM_OUTSIDE_AREA_ENTIRELY")
		{
			std::vector<Object *> members;
			PolygonTrigger *trig = resolveTriggerArea(paramStr(c, 1));
			if (!trig || !collectTeamOrAITeam(paramStr(c, 0), members) || members.empty())
				return FALSE;
			for (Object *m : members)
				if (isPointInsideTrigger(effectiveObjectPosition(m), trig))
					return FALSE;
			return TRUE;
		}

		if (sym == "TEAM_ENTERED_AREA_PARTIALLY")
		{
			Team *t = resolveTeam(paramStr(c, 0));
			const AsciiString &areaName = paramStr(c, 1);
			PolygonTrigger *trig = resolveTriggerArea(areaName);
			if (!t || !trig)
				return FALSE;
			bool anyInside = false;
			for (DLINK_ITERATOR<Object> it = t->iterate_TeamMemberList(); !it.done(); it.advance())
			{
				Object *m = it.cur();
				if (m && !m->isEffectivelyDead() && isPointInsideTrigger(effectiveObjectPosition(m), trig))
				{
					anyInside = true;
					break;
				}
			}
			const std::pair<const Team *, std::string> key(t, toLowerStr(areaName.str()));
			if (anyInside)
			{
				if (st.teamWasInsideArea.insert(key).second)
					st.teamEnteredArea.insert(key);
				return st.teamEnteredArea.count(key) != 0 ? TRUE : FALSE;
			}
			st.teamWasInsideArea.erase(key);
			st.teamEnteredArea.erase(key);
			return FALSE;
		}
	}

	if (st.loggedUnknownConditions.insert(sym.str()).second)
	{
		fprintf(stderr, "[ra3scripts] WARNING: unknown RA3 condition '%s'\n", sym.str());
		fflush(stderr);
	}
	return FALSE;
}

Bool evaluateRA3Condition(const RA3ScriptCondition *c)
{
	if (!c)
		return FALSE;
	if (!c->isRA3Enabled())
		return TRUE;
	Bool val = evaluateRawRA3Condition(c);
	if (c->isRA3Inverted())
		val = !val;
	return val;
}

Bool evaluateScriptOrConditions(RA3Script *s)
{
	if (!s)
		return FALSE;
	const RA3ScriptOrCondition *orHead = s->getOrCondition();
	if (!orHead)
		return FALSE; // Empty IF list in SAGE/RA3 (e.g. Lib_End_Mission OVERRIDE ME placeholders) is FALSE

	for (const RA3ScriptOrCondition *orC = orHead; orC; orC = orC->getNextOrCondition())
	{
		const RA3ScriptCondition *andHead = orC->getFirstAndCondition();
		if (!andHead)
			continue; // An empty OrCondition clause has 0 conditions -> FALSE
		bool allTrue = true;
		bool anyEnabled = false;
		for (const RA3ScriptCondition *c = andHead; c; c = c->getNext())
		{
			if (!c->isRA3Enabled())
				continue;
			anyEnabled = true;
			if (!evaluateRA3Condition(c))
			{
				allTrue = false;
				break;
			}
		}
		if (anyEnabled && allTrue)
			return TRUE;
	}
	return FALSE;
}

// Forward declaration for Phase T3 action execution (returns wait kind if sequential script should pause on this action)
ActiveSeqRun::WaitKind executeSingleRA3Action(const RA3ScriptAction *a, Coord3D *outWaitGoal);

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

void executeActionChainImmediate(const RA3ScriptAction *head)
{
	for (const RA3ScriptAction *a = head; a; a = a->getNext())
	{
		if (!actionRuns(a))
			continue;
		executeSingleRA3Action(a, nullptr);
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

void advanceSequentialRun(ActiveSeqRun &run)
{
	MapScriptState &st = state();
	Player *savedSidePlayer = st.currentSidePlayer;
	AsciiString savedSeqUnit = st.currentSeqUnitName;
	Team *savedSeqTeam = st.currentSeqTeam;
	st.currentSidePlayer = run.sidePlayer;
	st.currentSeqUnitName = run.unitName;
	st.currentSeqTeam = run.team;
	const UnsignedInt now = TheGameLogic ? TheGameLogic->getFrame() : 0;

	while (run.nextAction)
	{
		if (run.waitKind != ActiveSeqRun::WAIT_NONE)
		{
			bool doneWaiting = false;
			if (run.waitKind == ActiveSeqRun::WAIT_IDLE_FRAMES)
			{
				doneWaiting = (now >= run.waitStartedFrame + run.waitIdleFrames);
			}
			else
			{
				Object *u = resolveUnit(run.unitName);
				if (!u || u->isEffectivelyDead())
				{
					if (run.team)
					{
						bool anyBusy = false;
						for (DLINK_ITERATOR<Object> it = run.team->iterate_TeamMemberList(); !it.done(); it.advance())
						{
							Object *m = it.cur();
							if (m && !m->isEffectivelyDead() && isUnitBusyInSequentialScript(m) && now <= run.waitStartedFrame + 900)
							{
								anyBusy = true;
								break;
							}
						}
						doneWaiting = (now > run.waitStartedFrame) && (!anyBusy || (now > run.waitStartedFrame + 900));
					}
					else
					{
						doneWaiting = true;
					}
				}
				else if (run.waitKind == ActiveSeqRun::WAIT_ABILITY_FINISH)
				{
					// Retail SeqScript_advanceAll (0x005AE550): waits at least one tick and until the sequential unit's AI
					// and active SpecialPower/SpecialAbility update (e.g. Bullfrog EjectPassengers man-cannon) finish.
					doneWaiting = (now > run.waitStartedFrame)
						&& (!isUnitBusyInSequentialScript(u) || (now > run.waitStartedFrame + 900));
				}
				else if (run.waitKind == ActiveSeqRun::WAIT_EXIT_CONTAINER)
				{
					doneWaiting = (u->getContainedBy() == nullptr);
				}
				else if (run.waitKind == ActiveSeqRun::WAIT_MOVE_FINISH)
				{
					const Coord3D pos = effectiveObjectPosition(u);
					const Real dx = pos.x - run.waitGoal.x;
					const Real dy = pos.y - run.waitGoal.y;
					const AIUpdateInterface *ai = u->getAI();
					const bool idle = (ai == nullptr || ai->isIdle()) && (now > run.waitStartedFrame + 1);
					doneWaiting = (dx * dx + dy * dy <= 30.0f * 30.0f) || idle || (now > run.waitStartedFrame + 450);
				}
				else if (run.waitKind == ActiveSeqRun::WAIT_WAYPOINT_PATH)
				{
					const Coord3D pos = effectiveObjectPosition(u);
					const Real dx = pos.x - run.waitGoal.x;
					const Real dy = pos.y - run.waitGoal.y;
					const AIUpdateInterface *ai = u->getAI();
					const bool idle = (ai == nullptr || ai->isIdle()) && (now > run.waitStartedFrame + 2);
					doneWaiting = (dx * dx + dy * dy <= 35.0f * 35.0f) || idle || (now > run.waitStartedFrame + 900);
				}
			}
			if (!doneWaiting)
				break;
			run.waitKind = ActiveSeqRun::WAIT_NONE;
		}

		const RA3ScriptAction *act = run.nextAction;
		run.nextAction = act->getNext();
		if (!actionRuns(act))
			continue;
		Coord3D goal = {0.0f, 0.0f, 0.0f};
		const ActiveSeqRun::WaitKind wk = executeSingleRA3Action(act, &goal);
		if (wk != ActiveSeqRun::WAIT_NONE && run.nextAction != nullptr)
		{
			run.waitKind = wk;
			run.waitGoal = goal;
			run.waitStartedFrame = now;
			if (wk == ActiveSeqRun::WAIT_IDLE_FRAMES)
				run.waitIdleFrames = static_cast<UnsignedInt>(std::max(0.0f, goal.x));
			break;
		}
	}

	st.currentSidePlayer = savedSidePlayer;
	st.currentSeqUnitName = savedSeqUnit;
	st.currentSeqTeam = savedSeqTeam;
}

void updateSequentialRuns()
{
	std::vector<ActiveSeqRun> &runs = state().activeSeqRuns;
	for (size_t i = 0; i < runs.size();)
	{
		advanceSequentialRun(runs[i]);
		if (runs[i].nextAction == nullptr && runs[i].waitKind == ActiveSeqRun::WAIT_NONE)
			runs.erase(runs.begin() + static_cast<ptrdiff_t>(i));
		else
			++i;
	}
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
	// 0x594FC0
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

void evaluateAndRunScriptGroupTree(RA3ScriptGroup *grpHead)
{
	for (RA3ScriptGroup *g = grpHead; g; g = g->getNext())
	{
		if (!g->isActive() || g->isSubroutine())
			continue;
		evaluateAndRunScriptList(g->getScript());
		if (g->getFirstChildGroup())
			evaluateAndRunScriptGroupTree(g->getFirstChildGroup());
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

void setScriptOrGroupEnabledRecursive(RA3ScriptGroup *grpHead, const std::string &targetKey, bool enable)
{
	for (RA3ScriptGroup *g = grpHead; g; g = g->getNext())
	{
		if (normalizeScriptKey(g->getName()) == targetKey)
			g->setActive(enable);
		for (RA3Script *s = g->getScript(); s; s = s->getNext())
		{
			if (normalizeScriptKey(s->getName()) == targetKey)
			{
				s->setActive(enable);
				if (enable && !firstEvalOn())
					s->m_nextEvalFrame = 0;
			}
		}
		if (g->getFirstChildGroup())
			setScriptOrGroupEnabledRecursive(g->getFirstChildGroup(), targetKey, enable);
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

void transferObjectTeamPreservingScriptMove(Object *u, Team *newTeam)
{
	if (!u || !newTeam)
		return;
	const MapScriptState &st = state();
	const UnsignedInt now = TheGameLogic ? TheGameLogic->getFrame() : 0;
	const AIUpdateInterface *aiBefore = u->getAIUpdateInterface();
	const bool wasBusy = aiBefore && !aiBefore->isIdle();

	u->setTeam(newTeam);
	refreshObjectTeamAppearance(u);

	// Object::setTeam -> Object::onCapture calls aiIdle(CMD_FROM_AI) when transferring across non-allied players
	// (e.g. PlyrCivilian -> Player_1 right after MOVE_NAMED_UNIT_TO in Lesson 1 Donut Shop Peacekeeper 04..12 Exit).
	auto it = st.lastScriptMoveGoals.find(u->getID());
	if (it != st.lastScriptMoveGoals.end() && (wasBusy || it->second.second == now))
	{
		if (AIUpdateInterface *ai = u->getAIUpdateInterface())
			if (ai->isIdle())
				ai->aiMoveToPosition(&it->second.first, CMD_FROM_SCRIPT);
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

void contextSensitiveAttackUnit(Object *attacker, Object *target)
{
	if (!attacker || attacker->isEffectivelyDead() || !target || target->isEffectivelyDead())
		return;
	AIUpdateInterface *ai = attacker->getAIUpdateInterface();
	if (!ai)
		return;
	// Engineers / infiltrators / garrisonable buildings enter when appropriate; combat units attack
	ContainModuleInterface *tcm = target->getContainFor(attacker, TRUE);
	if (attacker->isKindOf(KINDOF_INFANTRY) && tcm
	    && (RA3OpenContain::isEngineerContain(tcm) || tcm->isGarrisonable())
	    && tcm->isValidContainerFor(attacker, TRUE)
	    && attacker->getRelationship(target) != ENEMIES)
	{
		ai->aiEnter(target, CMD_FROM_SCRIPT);
		return;
	}
	if (attacker->getTemplate())
	{
		const std::string norm = RA3Tutorial::normalizeName(attacker->getTemplate()->getName().str());
		if (norm.find("engineer") != std::string::npos && target->isKindOf(KINDOF_STRUCTURE))
		{
			ai->aiEnter(target, CMD_FROM_SCRIPT);
			return;
		}
	}
	ai->aiAttackObject(target, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
}

void executeCommandButtonOnUnit(Object *u, const AsciiString &cmdName, Object *targetObj, const Coord3D *targetPos = nullptr)
{
	if (!u || u->isEffectivelyDead() || cmdName.isEmpty())
		return;
	RA3UIData::Command rc;
	bool hasCmd = RA3UIData::command(cmdName.str(), rc);
	if (!hasCmd && _strnicmp(cmdName.str(), "RA3_", 4) == 0)
		hasCmd = RA3UIData::command(cmdName.str() + 4, rc);
	if (hasCmd)
	{
		if (rc.type == "EVACUATE")
		{
			if (ContainModuleInterface *cm = u->getContain())
				cm->orderAllPassengersToExit(CMD_FROM_SCRIPT, FALSE);
			else if (AIUpdateInterface *ai = u->getAIUpdateInterface())
				ai->aiEvacuate(FALSE, CMD_FROM_SCRIPT);
			return;
		}
		if (rc.type == "SPECIAL_POWER" && !rc.power.empty())
		{
			if (const RA3SpecialPowerTemplate *sp = resolveSpecialPowerTemplate(rc.power.c_str()))
			{
				if (RA3SpecialPowerModule *spm = RA3ObjectExtension::specialPowerModule(u, sp))
				{
					spm->setReadyFrame(0);
					if (targetObj)
						spm->doSpecialPowerAtObject(targetObj, 0);
					else if (targetPos)
						spm->doSpecialPowerAtLocation(targetPos, u->getOrientation(), 0);
					else if (rc.targetType == 0 || rc.targetType == 1)
						spm->doSpecialPowerAtLocation(u->getPosition(), u->getOrientation(), 0);
					else
						spm->doSpecialPower(0);
					return;
				}
			}
		}
		if (rc.type == "UNIT_BUILD" && !rc.object.empty())
		{
			const ThingTemplate *tt = resolveThingTemplate(rc.object.c_str());
			ProductionUpdateInterface *pu = u->getProductionUpdateInterface();
			if (tt && pu)
			{
				if (Player *owner = u->getControllingPlayer())
				{
					const Int cost = tt->calcCostToBuild(owner);
					if (static_cast<Int>(owner->getMoney()->countMoney()) < cost)
						owner->getMoney()->deposit(static_cast<UnsignedInt>(cost), FALSE);
				}
				pu->queueCreateUnit(tt, pu->requestUniqueUnitID());
				return;
			}
		}
		if ((rc.type == "OBJECT_UPGRADE" || rc.type == "PLAYER_UPGRADE") && !rc.upgrade.empty())
		{
			if (const RA3UpgradeTemplate *ut = resolveUpgradeTemplate(rc.upgrade.c_str()))
			{
				if (RA3ProductionUpdate *pu = RA3ProductionUpdate::of(u))
					pu->queueRA3Upgrade(ut);
				else
					RA3ObjectExtension::giveUpgrade(u, ut);
				return;
			}
		}
	}
	// Fallback name matching if LogicCommand metadata wasn't found
	const std::string low = toLowerStr(cmdName.str());
	if (low.find("evacuate") != std::string::npos)
	{
		if (ContainModuleInterface *cm = u->getContain())
			cm->orderAllPassengersToExit(CMD_FROM_SCRIPT, FALSE);
	}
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

Bool isCoOpCombatUnit(const Object *obj)
{
	if (!obj || obj->isEffectivelyDead() || !obj->getTemplate())
		return FALSE;
	if (obj->isKindOf(KINDOF_STRUCTURE) || obj->isKindOf(KINDOF_HARVESTER) || obj->isKindOf(KINDOF_IGNORES_SELECT_ALL))
		return FALSE;
	if (obj->getContainedBy() != nullptr || !obj->getAIUpdateInterface())
		return FALSE;
	const std::string norm = RA3Tutorial::normalizeName(obj->getTemplate()->getName().str());
	if (norm.find("miner") != std::string::npos || norm.find("mcv") != std::string::npos
	    || norm.find("spellbook") != std::string::npos || norm.find("engineer") != std::string::npos)
		return FALSE;
	return TRUE;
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

Player *findCoOpAllyAIPlayer()
{
	if (!ThePlayerList)
		return nullptr;
	Player *local = ThePlayerList->getLocalPlayer();
	MapScriptState &st = state();
	for (Int pIdx : st.aiMakeBasePlayers)
	{
		Player *p = ThePlayerList->getNthPlayer(pIdx);
		if (p && p != local && p->getPlayerType() == PLAYER_COMPUTER)
		{
			if (!local || !p->getDefaultTeam() || local->getRelationship(p->getDefaultTeam()) == ALLIES)
				return p;
		}
	}
	if (Player *p2 = resolvePlayer(AsciiString("Player_2")))
		if (p2 != local && p2->getPlayerType() == PLAYER_COMPUTER)
			return p2;
	return nullptr;
}

Object *findNearestEnemyNearPosition(Player *allyAI, const Coord3D &center, Real maxRadius, Bool preferStructures)
{
	if (!allyAI || !TheGameLogic)
		return nullptr;
	Object *best = nullptr;
	Real bestScore = maxRadius * maxRadius;
	for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		if (!obj || obj->isEffectivelyDead() || obj->isKindOf(KINDOF_INERT))
			continue;
		if (allyAI->getRelationship(obj->getTeam()) != ENEMIES)
			continue;
		if (!obj->getBodyModule() || obj->getBodyModule()->isIndestructible())
			continue;
		const Coord3D *p = obj->getPosition();
		const Real dx = p->x - center.x;
		const Real dy = p->y - center.y;
		Real d2 = dx * dx + dy * dy;
		if (d2 > maxRadius * maxRadius)
			continue;
		if (preferStructures && obj->isKindOf(KINDOF_STRUCTURE))
			d2 *= 0.25f;
		if (d2 < bestScore)
		{
			bestScore = d2;
			best = obj;
		}
	}
	return best;
}

Bool buildingHasCommandForUnit(Object *builder, const ThingTemplate *unitTmpl)
{
	if (!builder || !unitTmpl)
		return FALSE;
	if (TheRA3LogicCommandSetStore)
	{
		if (const RA3LogicCommandSet *ra3Cs = TheRA3LogicCommandSetStore->findForObject(builder))
		{
			if (ra3Cs->hasBuildCommandFor(unitTmpl))
				return TRUE;
		}
	}
	if (TheControlBar)
	{
		if (const CommandSet *cs = TheControlBar->findCommandSet(builder->getCommandSetString()))
		{
			for (Int i = 0; i < MAX_COMMANDS_PER_SET; ++i)
			{
				const CommandButton *cb = cs->getCommandButton(i);
				if (cb && (cb->getCommandType() == GUI_COMMAND_UNIT_BUILD || cb->getCommandType() == GUI_COMMAND_DOZER_CONSTRUCT)
				    && cb->getThingTemplate() && cb->getThingTemplate()->isEquivalentTo(unitTmpl))
					return TRUE;
			}
		}
	}
	const std::string bNorm = RA3Tutorial::normalizeName(builder->getTemplate()->getName().str());
	if (unitTmpl->isKindOf(KINDOF_AIRCRAFT))
		return (builder->isKindOf(KINDOF_FS_AIRFIELD) || bNorm.find("airfield") != std::string::npos) ? TRUE : FALSE;
	if (unitTmpl->isKindOf(KINDOF_VEHICLE))
		return (RA3GameObjectTemplate::isNamedKindOf(builder->getTemplate(), "FS_WAR_FACTORY") || bNorm.find("warfactory") != std::string::npos) ? TRUE : FALSE;
	if (unitTmpl->isKindOf(KINDOF_INFANTRY))
		return (builder->isKindOf(KINDOF_FS_BARRACKS) || bNorm.find("barracks") != std::string::npos) ? TRUE : FALSE;
	return FALSE;
}

void queueCoOpAIProductionForNewlyAllowedUnit(Player *aiPlayer, const ThingTemplate *unitTmpl)
{
	if (!aiPlayer || !unitTmpl || !TheGameLogic || unitTmpl->isKindOf(KINDOF_STRUCTURE))
		return;
	const std::string norm = RA3Tutorial::normalizeName(unitTmpl->getName().str());
	if (norm.find("miner") != std::string::npos || norm.find("mcv") != std::string::npos
	    || norm.find("engineer") != std::string::npos)
		return;

	MapScriptState &st = state();
	st.coopAllowedUnit = unitTmpl;
	aiPlayer->setCanBuildUnits(TRUE);

	// (only when no RA3AIPlayer plays it: that one builds with its own budget and states)
	if (RA3AI::mapAIOn() && RA3AIPlayer::of(aiPlayer) != nullptr)
		return;
	for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		if (!obj || obj->isEffectivelyDead() || obj->getControllingPlayer() != aiPlayer || !obj->isKindOf(KINDOF_STRUCTURE))
			continue;
		ProductionUpdateInterface *pu = obj->getProductionUpdateInterface();
		if (!pu || !buildingHasCommandForUnit(obj, unitTmpl))
			continue;
		obj->setScriptStatus(OBJECT_STATUS_SCRIPT_DISABLED, FALSE);
		obj->setScriptStatus(OBJECT_STATUS_SCRIPT_UNPOWERED, FALSE);
		// Ensure Co-Commander has credits to build the scripted strike force
		if (aiPlayer->getMoney()->countMoney() < 25000)
			aiPlayer->getMoney()->deposit(25000, FALSE);
		Int queuedAny = 0;
		while (pu->getProductionCount() < 4)
		{
			if (!pu->queueCreateUnit(unitTmpl, pu->requestUniqueUnitID()))
				break;
			++queuedAny;
		}
		if (queuedAny == 0 && pu->getProductionCount() == 0 && TheThingFactory)
		{
			const UnsignedInt now = TheGameLogic->getFrame();
			if (now >= st.nextCoOpFallbackSpawnFrame && aiPlayer->getDefaultTeam())
			{
				st.nextCoOpFallbackSpawnFrame = now + 45;
				if (Object *spawned = TheThingFactory->newObject(unitTmpl, aiPlayer->getDefaultTeam()))
				{
					if (RA3ObjectExtension::purchasePriceOn())
						RA3ObjectExtension::setPurchasePrice(spawned, (Real)unitTmpl->calcCostToBuild(aiPlayer));
					Coord3D spawnPos = *obj->getPosition();
					const Real ang = obj->getOrientation();
					spawnPos.x += 75.0f * Cos(ang);
					spawnPos.y += 75.0f * Sin(ang);
					if (TheTerrainLogic)
						spawnPos.z = TheTerrainLogic->getGroundHeight(spawnPos.x, spawnPos.y);
					spawned->setPosition(&spawnPos);
					spawned->setOrientation(ang);
					aiPlayer->onUnitCreated(obj, spawned);
				}
			}
		}
		break;
	}
}

void dispatchCoOpAIUnitsNow(Bool forceReissue)
{
	if (!TheGameLogic)
		return;
	MapScriptState &st = state();
	Player *allyAI = findCoOpAllyAIPlayer();
	if (!allyAI)
		return;
	// (an RA3AIPlayer does it by its own states: strategic directives and beacons)
	if (RA3AI::mapAIOn() && RA3AIPlayer::of(allyAI) != nullptr)
		return;

	// Check if a tutorial hotspot is active and grab its linked world coordinate
	if (!st.coopHotSpotActive && RA3Tutorial::isActive())
	{
		for (const RA3Tutorial::HotSpot &hs : RA3Tutorial::state().hotSpots)
		{
			if (hs.active && hs.hasPos)
			{
				st.coopHotSpotActive = TRUE;
				st.coopHotSpotPos = hs.pos;
				forceReissue = TRUE;
				break;
			}
		}
	}

	// Keep Co-Commander strike force topped up during active assault / hotspot objectives
	if (st.coopAllowedUnit && (st.coopHotSpotActive || st.coopOrder == "assault"))
	{
		Int haveOrQueued = 0;
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			if (!obj || obj->isEffectivelyDead() || obj->getControllingPlayer() != allyAI)
				continue;
			if (obj->getTemplate() && obj->getTemplate()->isEquivalentTo(st.coopAllowedUnit))
				++haveOrQueued;
			if (ProductionUpdateInterface *pu = obj->getProductionUpdateInterface())
				haveOrQueued += static_cast<Int>(pu->countUnitTypeInQueue(st.coopAllowedUnit));
		}
		if (haveOrQueued < 4)
			queueCoOpAIProductionForNewlyAllowedUnit(allyAI, st.coopAllowedUnit);
	}

	for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		if (obj->getControllingPlayer() != allyAI || !isCoOpCombatUnit(obj))
			continue;
		AIUpdateInterface *ai = obj->getAIUpdateInterface();
		if (!ai)
			continue;

		const Coord3D *goalPos = nullptr;
		if (st.coopHotSpotActive && obj->isKindOf(KINDOF_AIRCRAFT))
			goalPos = &st.coopHotSpotPos;
		else if ((st.coopOrder == "holdPosition" || st.coopOrder == "assault" || st.coopOrder == "holdObject") && st.coopHasPos)
			goalPos = &st.coopOrderPos;
		else if (st.coopHotSpotActive)
			goalPos = &st.coopHotSpotPos;

		Bool driftedFromOrder = FALSE;
		if (goalPos && (!ai->getGoalObject() || ai->getGoalObject()->isEffectivelyDead()))
		{
			const Real dx = obj->getPosition()->x - goalPos->x;
			const Real dy = obj->getPosition()->y - goalPos->y;
			if (dx * dx + dy * dy > 320.0f * 320.0f)
				driftedFromOrder = TRUE;
		}
		if (!forceReissue && !ai->isIdle() && !driftedFromOrder)
			continue;

		if (st.coopHotSpotActive && obj->isKindOf(KINDOF_AIRCRAFT))
		{
			if (Object *enemy = findNearestEnemyNearPosition(allyAI, st.coopHotSpotPos, 750.0f, TRUE))
				ai->aiAttackObject(enemy, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
			else
				ai->aiAttackMoveToPosition(&st.coopHotSpotPos, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
			continue;
		}

		if (st.coopOrder == "holdObject")
		{
			Object *target = (st.coopOrderTargetID != INVALID_ID) ? TheGameLogic->findObjectByID(st.coopOrderTargetID) : nullptr;
			if (target && !target->isEffectivelyDead())
				ai->aiAttackObject(target, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
			else if (st.coopHasPos)
				ai->aiAttackMoveToPosition(&st.coopOrderPos, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
		}
		else if ((st.coopOrder == "holdPosition" || st.coopOrder == "assault") && st.coopHasPos)
		{
			if (Object *enemy = findNearestEnemyNearPosition(allyAI, st.coopOrderPos, 800.0f, FALSE))
				ai->aiAttackObject(enemy, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
			else
				ai->aiAttackMoveToPosition(&st.coopOrderPos, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
		}
		else if (st.coopHotSpotActive)
		{
			if (Object *enemy = findNearestEnemyNearPosition(allyAI, st.coopHotSpotPos, 750.0f, TRUE))
				ai->aiAttackObject(enemy, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
		}
	}
}

Object *pickClosestAliveTeamMember(const Object *attacker, Team *targetTeam)
{
	if (!attacker || !targetTeam)
		return nullptr;
	Object *best = nullptr;
	Real bestD2 = 1.0e30f;
	const Coord3D *ap = attacker->getPosition();
	for (DLINK_ITERATOR<Object> iter = targetTeam->iterate_TeamMemberList(); !iter.done(); iter.advance())
	{
		Object *m = iter.cur();
		if (!m || m->isEffectivelyDead())
			continue;
		const Coord3D *mp = m->getPosition();
		const Real dx = mp->x - ap->x;
		const Real dy = mp->y - ap->y;
		const Real d2 = dx * dx + dy * dy;
		if (d2 < bestD2)
		{
			bestD2 = d2;
			best = m;
		}
	}
	return best;
}

void issueScriptAttackOnTeam(Object *attacker, const AsciiString &targetTeamName)
{
	if (!attacker || attacker->isEffectivelyDead() || targetTeamName.isEmpty())
		return;
	Team *targetTeam = resolveTeam(targetTeamName);
	if (!targetTeam)
		return;
	state().activeTeamAttacks[attacker->getID()] = targetTeamName;
	if (Object *victim = pickClosestAliveTeamMember(attacker, targetTeam))
		if (AIUpdateInterface *ai = attacker->getAIUpdateInterface())
			ai->aiAttackObject(victim, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
}

void updateActiveTeamAttacks()
{
	if (!TheGameLogic)
		return;
	MapScriptState &st = state();
	if (st.activeTeamAttacks.empty())
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	if (now < st.nextTeamAttackUpdateFrame)
		return;
	st.nextTeamAttackUpdateFrame = now + 8;

	for (auto it = st.activeTeamAttacks.begin(); it != st.activeTeamAttacks.end();)
	{
		Object *attacker = TheGameLogic->findObjectByID(it->first);
		Team *targetTeam = attacker && !attacker->isEffectivelyDead() ? resolveTeam(it->second) : nullptr;
		Object *victim = targetTeam ? pickClosestAliveTeamMember(attacker, targetTeam) : nullptr;
		if (!attacker || attacker->isEffectivelyDead() || !targetTeam || !victim)
		{
			it = st.activeTeamAttacks.erase(it);
			continue;
		}
		if (AIUpdateInterface *ai = attacker->getAIUpdateInterface())
		{
			Object *curGoal = ai->getGoalObject();
			if (!curGoal || curGoal->isEffectivelyDead() || curGoal->getTeam() != targetTeam || ai->isIdle())
				ai->aiAttackObject(victim, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
		}
		++it;
	}
}

void updateCoOpAI()
{
	if (!TheGameLogic)
		return;
	MapScriptState &st = state();
	if (st.aiMakeBasePlayers.empty() && st.coopOrder.empty() && !st.coopHotSpotActive)
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	if (now < st.nextCoOpDispatchFrame)
		return;
	st.nextCoOpDispatchFrame = now + LOGICFRAMES_PER_SECOND;
	dispatchCoOpAIUnitsNow(FALSE);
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

#include "RA3ScriptOps.inl"
#include "RAUScriptOps.inl"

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

	if (sym == "NO_OP")
		return ActiveSeqRun::WAIT_NONE;

	if (sym == "SET_FLAG")
	{
		st.flags[variableKey(actStr(a, 0))] = (actBool(a, 1) != FALSE);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "SET_TIMER")
	{
		startTimer(actStr(a, 0), actInt(a, 1, 0), FALSE);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "SET_MILLISECOND_TIMER")
	{
		startTimer(actStr(a, 0), secondsToFrames(actReal(a, 1, 0.0f)), TRUE);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "SET_COUNTER")
	{
		// 0x58AF90: a running timer goes on from the new value
		ScriptCounter &counter = st.counters[variableKey(actStr(a, 0))];
		counter.value = actInt(a, 1, 0);
		counter.seconds = FALSE;
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "COUNTER_MATH_COUNTER")
	{
		const Int op = actInt(a, 1, 0);
		const Int srcVal = counterValue(actStr(a, 2));
		Int &dstVal = st.counters[variableKey(actStr(a, 0))].value;
		switch (op)
		{
			case 0: dstVal += srcVal; break;
			case 1: dstVal -= srcVal; break;
			case 2: dstVal *= srcVal; break;
			case 3: if (srcVal != 0) dstVal /= srcVal; break;
			case 4: dstVal = srcVal; break;
			default: dstVal += srcVal; break;
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "REGISTER_OBJECT_VS_OBJECT_KILL_RECORDING")
	{
		KillRecordRule rule;
		rule.killerTemplateNorm = RA3Tutorial::normalizeName(actStr(a, 0).str());
		if (Player *kp = resolvePlayer(actStr(a, 1)))
			rule.killerPlayerIndex = kp->getPlayerIndex();
		rule.victimTemplateNorm = RA3Tutorial::normalizeName(actStr(a, 2).str());
		if (Player *vp = resolvePlayer(actStr(a, 3)))
			rule.victimPlayerIndex = vp->getPlayerIndex();
		for (const KillRecordRule &existing : st.killRules)
		{
			if (existing.killerPlayerIndex == rule.killerPlayerIndex
			    && existing.victimPlayerIndex == rule.victimPlayerIndex
			    && existing.killerTemplateNorm == rule.killerTemplateNorm
			    && existing.victimTemplateNorm == rule.victimTemplateNorm)
				return ActiveSeqRun::WAIT_NONE;
		}
		st.killRules.push_back(rule);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "STORE_OBJECT_KILL_COUNT_TO_COUNTER")
	{
		const std::string kNorm = RA3Tutorial::normalizeName(actStr(a, 0).str());
		Player *kp = resolvePlayer(actStr(a, 1));
		const std::string vNorm = RA3Tutorial::normalizeName(actStr(a, 2).str());
		Player *vp = resolvePlayer(actStr(a, 3));
		const std::string cKey = variableKey(actStr(a, 4));
		const Int kIdx = kp ? kp->getPlayerIndex() : -1;
		const Int vIdx = vp ? vp->getPlayerIndex() : -1;
		Int total = 0;
		Bool known = FALSE;
		for (const KillRecordRule &r : st.killRules)
		{
			if (r.killerPlayerIndex == kIdx && r.victimPlayerIndex == vIdx
			    && r.killerTemplateNorm == kNorm && r.victimTemplateNorm == vNorm)
			{
				total += r.count;
				known = TRUE;
			}
		}
		st.counters[cKey].value = opsOn() && !known ? -1 : total;		// 0x592830: a pair no one asked to count
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "ENABLE_SCRIPT")
	{
		setScriptOrGroupEnabledAllSides(actStr(a, 0), true);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "DISABLE_SCRIPT")
	{
		setScriptOrGroupEnabledAllSides(actStr(a, 0), false);
		return ActiveSeqRun::WAIT_NONE;
	}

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

	if (sym == "DEFEAT")
	{
		st.scriptResult = "defeat";
		if (st.pendingExitFrame == 0)
			st.pendingExitFrame = now + 45;
		return ActiveSeqRun::WAIT_NONE;
	}

	// --- 2. Tutorial & Mission HUD Actions (22) ---

	if (sym == "DISPLAY_TUTORIAL_TEXT")
	{
		RA3Tutorial::showTutorialText(actStr(a, 0).str());
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "HIDE_TUTORIAL_TEXT")
	{
		RA3Tutorial::hideTutorialText();
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "NAMED_SHOW_INFOBOX")
	{
		const AsciiString &unitName = actStr(a, 0);
		Object *u = resolveUnit(unitName);
		RA3Tutorial::showInfoBox(unitName.str(), u ? u->getID() : INVALID_ID,
		                         u ? u->getPosition() : nullptr,
		                         actStr(a, 1).str(), actReal(a, 2, 0.0f), actStr(a, 3).str());
		return ActiveSeqRun::WAIT_NONE;
	}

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

	if (sym == "NAMED_REMOVE_INFOBOX")
	{
		const AsciiString &unitName = actStr(a, 0);
		Object *u = resolveUnit(unitName);
		RA3Tutorial::removeInfoBox(unitName.str(), u ? u->getID() : INVALID_ID);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "FLASH_MOUSE_HUD_FIXED_ELEMENT")
	{
		RA3Tutorial::setFlashHudElement(actStr(a, 0).str(), actBool(a, 1) != FALSE);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "DISABLE_MOUSE_HUD_FIXED_ELEMENT")
	{
		RA3Tutorial::setDisableHudElement(actStr(a, 0).str(), actBool(a, 1) != FALSE);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "FLASH_UI_BUILD_BUTTON")
	{
		RA3Tutorial::setFlashBuildButton(actStr(a, 0).str(), actBool(a, 1) != FALSE);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "DISABLE_UI_BUILD_BUTTON")
	{
		RA3Tutorial::setDisableBuildButton(actStr(a, 0).str(), actBool(a, 1) != FALSE);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "FLASH_UI_UNIT_ABILITY_BUTTON")
	{
		const AsciiString &unitName = actStr(a, 0);
		Object *u = resolveUnit(unitName);
		const char *slash = strchr(unitName.str(), '/');
		const char *cleanName = (slash && slash[1] != '\0') ? (slash + 1) : unitName.str();
		RA3Tutorial::setFlashAbilityButton(cleanName, u ? u->getID() : INVALID_ID, actStr(a, 1).str(), actBool(a, 2) != FALSE);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "DISABLE_UI_UNIT_ABILITY_BUTTON")
	{
		const AsciiString &unitName = actStr(a, 0);
		Object *u = resolveUnit(unitName);
		const char *slash = strchr(unitName.str(), '/');
		const char *cleanName = (slash && slash[1] != '\0') ? (slash + 1) : unitName.str();
		RA3Tutorial::setDisableAbilityButton(cleanName, u ? u->getID() : INVALID_ID, actStr(a, 1).str(), actBool(a, 2) != FALSE);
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

	if (sym == "SET_COOP_AI_COMMAND_UI_ENABLED")
	{
		RA3Tutorial::setCoopAIEnabled(actBool(a, 0) != FALSE);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "SET_MISSION_OBJECTIVE_STATUS")
	{
		if (opsOn() && (actInt(a, 1, 0) < 0 || actInt(a, 1, 0) > 3))		// 0x559FA0
			return ActiveSeqRun::WAIT_NONE;
		const Int stCode = std::max(0, std::min(3, actInt(a, 1, 0)));
		// Retail MissionObjective::setStatus (0x004DFB30) suppresses intro/EVA announcements on frames <= 3
		const bool emitPopup = TheGameLogic && TheGameLogic->getFrame() > 3;
		RA3Tutorial::setObjectiveStatus(actStr(a, 0).str(), static_cast<RA3Tutorial::ObjectiveStatus>(stCode), emitPopup);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "LINK_MISSION_OBJECTIVE_TO_OBJECT")
	{
		const AsciiString &objId = actStr(a, 0);
		if (!actBool(a, 2, TRUE))
		{
			RA3Tutorial::unlinkObjective(objId.str());
		}
		else
		{
			Object *u = resolveUnit(actStr(a, 1));
			if (u)
				RA3Tutorial::linkObjectiveObject(objId.str(), u->getID());
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "LINK_MISSION_OBJECTIVE_TO_WAYPOINT")
	{
		const AsciiString &objId = actStr(a, 0);
		if (!actBool(a, 2, TRUE))
		{
			RA3Tutorial::unlinkObjective(objId.str());
		}
		else if (TheTerrainLogic)
		{
			if (Waypoint *wp = TheTerrainLogic->getWaypointByName(actStr(a, 1)))
				RA3Tutorial::linkObjectivePosition(objId.str(), *wp->getLocation());
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "LINK_MISSION_HOT_SPOT_TO_WAYPOINT")
	{
		if (actBool(a, 2, TRUE) && TheTerrainLogic)
		{
			if (Waypoint *wp = TheTerrainLogic->getWaypointByName(actStr(a, 1)))
				RA3Tutorial::linkHotSpotPosition(actStr(a, 0).str(), *wp->getLocation());
		}
		else if (!actBool(a, 2, TRUE) && campaignScriptsP5On())
		{
			RA3Tutorial::unlinkHotSpot(actStr(a, 0).str());
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "SET_MISSION_HOT_SPOT_VISIBILITY")
	{
		RA3Tutorial::setHotSpotVisible(actStr(a, 0).str(), actBool(a, 1) != FALSE);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "RADAR_CREATE_EVENT")
	{
		if (TheRadar && a->getNumParameters() >= 1 && a->getParameter(0))
		{
			Coord3D loc = {0.0f, 0.0f, 0.0f};
			a->getParameter(0)->getCoord3D(&loc);
			TheRadar->createEvent(&loc, mapRA3RadarEventType(actInt(a, 1, 0)));
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "OBJECT_CREATE_RADAR_EVENT")
	{
		if (TheRadar)
		{
			if (Object *u = resolveUnit(actStr(a, 0)))
				TheRadar->createEvent(u->getPosition(), mapRA3RadarEventType(actInt(a, 1, 0)));
		}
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

	if (sym == "MOVE_CAMERA_TO")
	{
		if (TheTacticalView)
		{
			const AsciiString &targetName = actStr(a, 0);
			const Real sec = std::max(0.0f, actReal(a, 1, 0.0f));
			const Int ms = static_cast<Int>(std::round(sec * 1000.0f));
			const Int shutterMs = static_cast<Int>(std::round(std::max(0.0f, actReal(a, 2, 0.0f)) * 1000.0f));
			const Real easeInMs = std::max(0.0f, actReal(a, 3, 0.0f)) * 1000.0f;
			const Real easeOutMs = std::max(0.0f, actReal(a, 4, 0.0f)) * 1000.0f;
			if (const NamedCamera *nc = findNamedCamera(targetName))
			{
				if (ms <= 50)
				{
					TheTacticalView->lookAt(&nc->lookAt);
					TheTacticalView->setAngle(nc->zoom);
					if (nc->pitch > 0.0f)
						TheTacticalView->setZoom(nc->pitch);
				}
				else
				{
					TheTacticalView->moveCameraTo(&nc->lookAt, ms, shutterMs, FALSE, easeInMs, easeOutMs);
					Coord3D lookDirPt;
					lookDirPt.x = nc->lookAt.x - std::sin(nc->zoom) * 100000.0f;
					lookDirPt.y = nc->lookAt.y + std::cos(nc->zoom) * 100000.0f;
					lookDirPt.z = 0.0f;
					TheTacticalView->cameraModLookToward(&lookDirPt);
					if (nc->pitch > 0.0f)
						TheTacticalView->zoomCamera(nc->pitch, ms, easeInMs, easeOutMs);
				}
			}
			else if (TheTerrainLogic)
			{
				if (Waypoint *wp = TheTerrainLogic->getWaypointByName(targetName))
				{
					if (ms <= 50)
						TheTacticalView->lookAt(wp->getLocation());
					else
						TheTacticalView->moveCameraTo(wp->getLocation(), ms, shutterMs, FALSE, easeInMs, easeOutMs);
				}
			}
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "MOVE_CAMERA_TO_NAMED")
	{
		if (TheTacticalView)
		{
			if (Object *u = resolveUnit(actStr(a, 0)))
			{
				const Coord3D loc = effectiveObjectPosition(u);
				const Real sec = std::max(0.0f, actReal(a, 1, 0.0f));
				const Int ms = static_cast<Int>(std::round(sec * 1000.0f));
				const Int shutterMs = static_cast<Int>(std::round(std::max(0.0f, actReal(a, 2, 0.0f)) * 1000.0f));
				const Real easeInMs = std::max(0.0f, actReal(a, 3, 0.0f)) * 1000.0f;
				const Real easeOutMs = std::max(0.0f, actReal(a, 4, 0.0f)) * 1000.0f;
				if (ms <= 50)
					TheTacticalView->lookAt(&loc);
				else
					TheTacticalView->moveCameraTo(&loc, ms, shutterMs, FALSE, easeInMs, easeOutMs);
			}
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "RESET_CAMERA")
	{
		const AsciiString &targetName = actStr(a, 0);
		const NamedCamera *nc = TheTacticalView ? findNamedCamera(targetName) : nullptr;
		if (nc)
			resetCameraTo(&nc->lookAt, nc, a);
		else if (TheTacticalView && TheTerrainLogic)
			if (Waypoint *wp = TheTerrainLogic->getWaypointByName(targetName))
				resetCameraTo(wp->getLocation(), nullptr, a);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "ZOOM_CAMERA")
	{
		if (TheTacticalView)
		{
			const Real zoom = actReal(a, 0, 1.0f);
			const Real sec = std::max(0.0f, actReal(a, 1, 0.0f));
			const Int ms = static_cast<Int>(std::round(sec * 1000.0f));
			const Real easeInMs = std::max(0.0f, actReal(a, 2, 0.0f)) * 1000.0f;
			const Real easeOutMs = std::max(0.0f, actReal(a, 3, 0.0f)) * 1000.0f;
			if (ms <= 50)
				TheTacticalView->setZoom(zoom);
			else
				TheTacticalView->zoomCamera(zoom, ms, easeInMs, easeOutMs);
		}
		return ActiveSeqRun::WAIT_NONE;
	}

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

	if (sym == "CAMERA_LETTERBOX_BEGIN")
	{
		RA3Tutorial::setLetterbox(true, false);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "CAMERA_LETTERBOX_BEGIN_WITH_RADAR")
	{
		RA3Tutorial::setLetterbox(true, true);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "CAMERA_LETTERBOX_END")
	{
		RA3Tutorial::setLetterbox(false, false);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "FADE_OUT_TO_BLACK")
	{
		RA3Tutorial::fadeToBlack(actReal(a, 0, 1.0f));
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "FADE_IN_FROM_BLACK")
	{
		RA3Tutorial::fadeInFromBlack(actReal(a, 0, 1.0f));
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "DISABLE_INPUT")
	{
		RA3Tutorial::setInputDisabled(true);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "ENABLE_INPUT")
	{
		RA3Tutorial::setInputDisabled(false);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "HUMAN_IMPASSABLE_AREA")
	{
		const AsciiString &area = actStr(a, 0);
		if (area.isNotEmpty())
		{
			if (actBool(a, 1))
				st.activeImpassableAreas.insert(area.str());
			else
				st.activeImpassableAreas.erase(area.str());
			if (opsOn())
				closeAreaToHumans(area, actBool(a, 1));
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "MAP_SWITCH_BORDER")
	{
		switchMapBorder(actInt(a, 0, 0));
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "MAP_REVEAL_ALL_PERM")
	{
		if (ThePartitionManager)
		{
			std::vector<Player *> targets;
			resolveTargetPlayers(actStr(a, 0), targets);
			for (Player *p : targets)
				ThePartitionManager->revealMapForPlayerPermanently(p->getPlayerIndex());
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "MAP_REVEAL_ALL_UNDO_PERM")
	{
		if (ThePartitionManager)
		{
			std::vector<Player *> targets;
			resolveTargetPlayers(actStr(a, 0), targets);
			for (Player *p : targets)
				ThePartitionManager->undoRevealMapForPlayerPermanently(p->getPlayerIndex());
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "MAP_REVEAL_PERMANENTLY_AT_WAYPOINT")
	{
		if (ThePartitionManager && TheTerrainLogic)
		{
			Waypoint *wp = TheTerrainLogic->getWaypointByName(actStr(a, 0));
			const Real radius = actReal(a, 1, 200.0f);
			std::vector<Player *> targets;
			resolveTargetPlayers(actStr(a, 2), targets);
			PlayerMaskType mask = 0;
			for (Player *p : targets)
				mask |= p->getPlayerMask();
			if (wp && mask != 0 && radius > 0.0f)
			{
				const std::string key = toLowerStr(actStr(a, 3).str());
				auto prev = st.namedReveals.find(key);
				if (prev != st.namedReveals.end())
				{
					ThePartitionManager->undoShroudReveal(prev->second.x, prev->second.y, prev->second.radius, prev->second.playerMask);
					st.namedReveals.erase(prev);
				}
				NamedShroudReveal rev;
				rev.x = wp->getLocation()->x;
				rev.y = wp->getLocation()->y;
				rev.radius = radius;
				rev.playerMask = mask;
				ThePartitionManager->doShroudReveal(rev.x, rev.y, rev.radius, rev.playerMask);
				if (!key.empty())
					st.namedReveals[key] = rev;
			}
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "MAP_UNDO_REVEAL_PERMANENTLY_AT_WAYPOINT")
	{
		if (ThePartitionManager)
		{
			const std::string key = toLowerStr(actStr(a, 0).str());
			auto it = st.namedReveals.find(key);
			if (it != st.namedReveals.end() && it->second.area.isNotEmpty())
			{
				lookAtArea(it->second, FALSE);
				st.namedReveals.erase(it);
			}
			else if (it != st.namedReveals.end())
			{
				ThePartitionManager->undoShroudReveal(it->second.x, it->second.y, it->second.radius, it->second.playerMask);
				st.namedReveals.erase(it);
			}
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	// --- 4. Units, Teams, Combat, Movement, Garrison, Abilities, Statuses, Panel Flags & Outlines (53) ---

	if (sym == "CREATE_UNNAMED_ON_TEAM_AT_WAYPOINT_WITH_ORIENTATION")
	{
		if (TheThingFactory && TheTerrainLogic)
		{
			const ThingTemplate *tmpl = resolveThingTemplate(actStr(a, 0).str());
			Team *team = resolveTeam(actStr(a, 1));
			if (!team && ThePlayerList && ThePlayerList->getLocalPlayer())
				team = ThePlayerList->getLocalPlayer()->getDefaultTeam();
			Waypoint *wp = TheTerrainLogic->getWaypointByName(actStr(a, 2));
			const Real angle = actReal(a, 3, 0.0f);
			if (tmpl && team && wp)
			{
				Object *obj = TheThingFactory->newObject(tmpl, team);
				if (obj)
				{
					if (RA3ObjectExtension::purchasePriceOn() && obj->getControllingPlayer())
						RA3ObjectExtension::setPurchasePrice(obj, (Real)tmpl->calcCostToBuild(obj->getControllingPlayer()));
					Coord3D pos = *wp->getLocation();
					pos.z = TheTerrainLogic->getGroundHeight(pos.x, pos.y);
					obj->setPosition(&pos);
					obj->setOrientation(angle);
					obj->setProducer(nullptr);
					if (Player *owner = obj->getControllingPlayer())
					{
						if (obj->isKindOf(KINDOF_STRUCTURE))
						{
							if (!RA3Player::footprintWhenBuilt())
								TheAI->pathfinder()->addObjectToPathfindMap(obj);
							owner->onStructureCreated(nullptr, obj);
							owner->onStructureConstructionComplete(nullptr, obj, FALSE);
						}
						else
						{
							owner->onUnitCreated(nullptr, obj);
						}
					}
					notifyObjectReady(obj);	// (Uprising 0x5A1750's 75B950)
				}
			}
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "SET_REF_TO_NEREST_TEAM_OF_TYPE_OWNED_BY_PLAYER")
	{
		const AsciiString &typeOrList = actStr(a, 0);
		Player *owner = resolvePlayer(actStr(a, 1));
		Team *nearTeam = resolveTeam(actStr(a, 2));
		const AsciiString &refName = actStr(a, 3);
		if (owner && refName.isNotEmpty() && TheGameLogic)
		{
			bool hasAnchor = false;
			Coord3D anchor = {0.0f, 0.0f, 0.0f};
			if (nearTeam)
			{
				Int n = 0;
				for (DLINK_ITERATOR<Object> iter = nearTeam->iterate_TeamMemberList(); !iter.done(); iter.advance())
				{
					Object *m = iter.cur();
					if (m && !m->isEffectivelyDead())
					{
						anchor.x += m->getPosition()->x;
						anchor.y += m->getPosition()->y;
						++n;
					}
				}
				if (n > 0)
				{
					anchor.x /= static_cast<Real>(n);
					anchor.y /= static_cast<Real>(n);
					hasAnchor = true;
				}
			}

			Object *best = nullptr;
			Real bestD2 = 1e30f;
			for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
			{
				if (!obj || obj->isEffectivelyDead() || obj->getControllingPlayer() != owner)
					continue;
				if (!objectMatchesTypeOrList(obj, typeOrList))
					continue;
				if (!hasAnchor)
				{
					best = obj;
					break;
				}
				const Real dx = obj->getPosition()->x - anchor.x;
				const Real dy = obj->getPosition()->y - anchor.y;
				const Real d2 = dx * dx + dy * dy;
				if (d2 < bestD2)
				{
					bestD2 = d2;
					best = obj;
				}
			}
			if (best)
			{
				st.unitRefs[normalizeScriptKey(refName)] = best->getID();
				if (best->getName().isEmpty())
					transferObjectName(refName, best);
			}
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "SELECT_OBJECT")
	{
		const ScriptSelects free(st.selectionLocked);
		Player *p = resolvePlayer(actStr(a, 0));
		Object *u = resolveUnit(actStr(a, 1));
		if (u && !u->isEffectivelyDead())
		{
			if (!p || p->isLocalPlayer())
			{
				if (TheInGameUI)
				{
					TheInGameUI->deselectAllDrawables();
					if (Drawable *d = u->getDrawable())
						TheInGameUI->selectDrawable(d);
				}
			}
			if (RA3GroupOrders::withoutGroups() && RA3Player::of(p))
				RA3Player::of(p)->selectOnly(u);
			else if (p && TheAI)
			{
				AIGroupPtr grp = TheAI->createGroup();
				if (grp)
				{
					grp->add(u);
#if RETAIL_COMPATIBLE_AIGROUP
					p->setCurrentlySelectedAIGroup(grp);
					TheAI->destroyGroup(grp);
#else
					p->setCurrentlySelectedAIGroup(grp.Peek());
#endif
				}
			}
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "DESELECT")
	{
		const ScriptSelects free(st.selectionLocked);
		if (TheInGameUI)
			TheInGameUI->deselectAllDrawables();
		if (ThePlayerList && TheAI)
		{
			Player *local = ThePlayerList->getLocalPlayer();
			if (RA3GroupOrders::withoutGroups() && RA3Player::of(local))
				RA3Player::of(local)->selectOnly(nullptr);
			else if (local)
			{
				AIGroupPtr empty = TheAI->createGroup();
				if (empty)
				{
#if RETAIL_COMPATIBLE_AIGROUP
					local->setCurrentlySelectedAIGroup(empty);
					TheAI->destroyGroup(empty);
#else
					local->setCurrentlySelectedAIGroup(empty.Peek());
#endif
				}
			}
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "NAMED_DELETE")
	{
		if (Object *u = resolveUnit(actStr(a, 0)))
		{
			if (Object *container = u->getContainedBy())
				if (ContainModuleInterface *cm = container->getContain())
					cm->removeFromContain(u, TRUE);
			TheGameLogic->destroyObject(u);
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "TEAM_DELETE")
	{
		if (Team *t = resolveTeam(actStr(a, 0)))
		{
			std::vector<Object *> members;
			for (DLINK_ITERATOR<Object> iter = t->iterate_TeamMemberList(); !iter.done(); iter.advance())
				if (Object *m = iter.cur())
					members.push_back(m);
			for (Object *m : members)
			{
				if (Object *container = m->getContainedBy())
					if (ContainModuleInterface *cm = container->getContain())
						cm->removeFromContain(m, TRUE);
				TheGameLogic->destroyObject(m);
			}
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "NAMED_KILL")
	{
		if (Object *u = resolveUnit(actStr(a, 0)))
		{
			if (BodyModuleInterface *body = u->getBodyModule())
				body->setIndestructible(FALSE);
			u->kill();
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "UNIT_TELEPORT_TO_WAYPOINT")
	{
		Object *u = resolveUnit(actStr(a, 0));
		Waypoint *wp = TheTerrainLogic ? TheTerrainLogic->getWaypointByName(actStr(a, 1)) : nullptr;
		if (u && wp)
		{
			if (Object *container = u->getContainedBy())
				if (ContainModuleInterface *cm = container->getContain())
					cm->removeFromContain(u, TRUE);
			Coord3D pos = *wp->getLocation();
			pos.z = TheTerrainLogic->getGroundHeight(pos.x, pos.y);
			if (AIUpdateInterface *ai = u->getAIUpdateInterface())
				ai->aiIdle(CMD_FROM_SCRIPT);
			u->setPosition(&pos);
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "UNIT_SET_HEALTH")
	{
		if (Object *u = resolveUnit(actStr(a, 0)))
		{
			if (BodyModuleInterface *body = u->getBodyModule())
			{
				const Real pct = std::max(0.0f, std::min(100.0f, actReal(a, 1, 100.0f)));
				const Real desired = std::max(1.0f, body->getMaxHealth() * (pct / 100.0f));
				body->internalChangeHealth(desired - body->getHealth());
			}
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "UNIT_SET_TEAM")
	{
		Object *u = resolveUnit(actStr(a, 0));
		Team *t = resolveTeam(actStr(a, 1));
		if (u && t)
			transferObjectTeamPreservingScriptMove(u, t);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "NAMED_TRANSFER_OWNERSHIP_PLAYER")
	{
		Object *u = resolveUnit(actStr(a, 0));
		Player *p = resolvePlayer(actStr(a, 1));
		if (u && p && p->getDefaultTeam())
			transferObjectTeamPreservingScriptMove(u, p->getDefaultTeam());
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "TEAM_TRANSFER_TO_PLAYER")
	{
		Team *t = resolveTeam(actStr(a, 0));
		Player *p = resolvePlayer(actStr(a, 1));
		if (t && p && p->getDefaultTeam())
		{
			std::vector<Object *> members;
			for (DLINK_ITERATOR<Object> iter = t->iterate_TeamMemberList(); !iter.done(); iter.advance())
				if (Object *m = iter.cur())
					members.push_back(m);
			for (Object *m : members)
				transferObjectTeamPreservingScriptMove(m, p->getDefaultTeam());
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "PLAYER_TRANSFER_OWNERSHIP_PLAYER")
	{
		Player *srcPlayer = resolvePlayer(actStr(a, 0));
		Player *dstPlayer = resolvePlayer(actStr(a, 1));
		if (srcPlayer && dstPlayer && srcPlayer != dstPlayer)
		{
			// Preserve per-player RA3SpellBook while transferring units and buildings
			const ObjectID srcSpellBook = RA3Player::of(srcPlayer)->getRA3SpellBook();
			if (dstPlayer->getDefaultTeam() && TheGameLogic)
			{
				std::vector<Object *> toTransfer;
				for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
				{
					if (!obj || obj->isEffectivelyDead() || obj->getID() == srcSpellBook)
						continue;
					if (obj->getControllingPlayer() == srcPlayer)
						toTransfer.push_back(obj);
				}
				for (Object *obj : toTransfer)
				{
					if (TheInGameUI && obj->getDrawable() && obj->getDrawable()->isSelected() && !dstPlayer->isLocalPlayer())
						TheInGameUI->deselectDrawable(obj->getDrawable());
					obj->setTeam(dstPlayer->getDefaultTeam());
					refreshObjectTeamAppearance(obj);
				}
			}
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "MOVE_NAMED_UNIT_TO")
	{
		Object *u = resolveUnit(actStr(a, 0));
		Waypoint *wp = TheTerrainLogic ? TheTerrainLogic->getWaypointByName(actStr(a, 1)) : nullptr;
		if (u && wp)
		{
			st.activeTeamAttacks.erase(u->getID());
			if (AIUpdateInterface *ai = u->getAIUpdateInterface())
			{
				applyReverseMoveIfArmed(u);
				st.lastScriptMoveGoals[u->getID()] = std::make_pair(*wp->getLocation(), now);
				ai->aiMoveToPosition(wp->getLocation(), CMD_FROM_SCRIPT);
				if (outWaitGoal)
				{
					*outWaitGoal = *wp->getLocation();
					return ActiveSeqRun::WAIT_MOVE_FINISH;
				}
			}
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	auto collectActionTeamMembers = [&](const AsciiString &tName, std::vector<Object *> &members, Team **outTeam = nullptr) -> Bool
	{
		members.clear();
		Team *t = resolveTeam(tName);
		if (outTeam)
			*outTeam = t;
		if (t)
		{
			for (DLINK_ITERATOR<Object> iter = t->iterate_TeamMemberList(); !iter.done(); iter.advance())
				if (Object *m = iter.cur())
					if (!m->isEffectivelyDead())
						members.push_back(m);
			return TRUE;
		}
		if (RA3AI::campaignSkirmishAINew())
			return RA3AIPlayer::collectAITeamMembers(tName.str(), members);
		return FALSE;
	};

	if (sym == "MOVE_TEAM_TO")
	{
		std::vector<Object *> members;
		Waypoint *wp = TheTerrainLogic ? TheTerrainLogic->getWaypointByName(actStr(a, 1)) : nullptr;
		if (wp && collectActionTeamMembers(actStr(a, 0), members))
		{
			for (Object *m : members)
			{
				st.activeTeamAttacks.erase(m->getID());
				if (AIUpdateInterface *ai = m->getAIUpdateInterface())
				{
					applyReverseMoveIfArmed(m);
					st.lastScriptMoveGoals[m->getID()] = std::make_pair(*wp->getLocation(), now);
					ai->aiMoveToPosition(wp->getLocation(), CMD_FROM_SCRIPT);
				}
			}
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "ATTACK_MOVE_TEAM_TO")
	{
		std::vector<Object *> members;
		Waypoint *wp = TheTerrainLogic ? TheTerrainLogic->getWaypointByName(actStr(a, 1)) : nullptr;
		if (wp && collectActionTeamMembers(actStr(a, 0), members))
		{
			for (Object *m : members)
				if (AIUpdateInterface *ai = m->getAIUpdateInterface())
					ai->aiAttackMoveToPosition(wp->getLocation(), NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "ATTACK_MOVE_TEAM_TO_NAMED_OBJECT")
	{
		std::vector<Object *> members;
		Object *target = resolveUnit(actStr(a, 1));
		if (target && collectActionTeamMembers(actStr(a, 0), members))
		{
			const Coord3D dst = effectiveObjectPosition(target);
			for (Object *m : members)
				if (AIUpdateInterface *ai = m->getAIUpdateInterface())
					ai->aiAttackMoveToPosition(&dst, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "NAMED_FOLLOW_WAYPOINTS" || sym == "NAMED_FOLLOW_WAYPOINTS_EXACT" || sym == "NAMED_FOLLOW_WAYPOINTS_STARTING_AT_WAYPOINT")
	{
		Object *u = resolveUnit(actStr(a, 0));
		const AsciiString &pathLabel = actStr(a, 1);
		if (u && pathLabel.isNotEmpty() && TheTerrainLogic)
		{
			Waypoint *startWp = nullptr;
			if (sym == "NAMED_FOLLOW_WAYPOINTS_STARTING_AT_WAYPOINT")
				startWp = TheTerrainLogic->getWaypointByName(actStr(a, 2));
			if (!startWp)
				startWp = TheTerrainLogic->getClosestWaypointOnPath(u->getPosition(), pathLabel);
			if (!startWp)
			{
				for (Waypoint *w = TheTerrainLogic->getFirstWaypoint(); w; w = w->getNext())
				{
					if (w->getPathLabel1().compareNoCase(pathLabel.str()) == 0
					    || w->getPathLabel2().compareNoCase(pathLabel.str()) == 0
					    || w->getPathLabel3().compareNoCase(pathLabel.str()) == 0)
					{
						startWp = w;
						break;
					}
				}
			}
			if (startWp)
			{
				Waypoint *endWp = startWp;
				std::set<const Waypoint *> visited;
				while (endWp && visited.insert(endWp).second && endWp->getNumLinks() > 0)
				{
					Waypoint *nxt = endWp->getLink(0);
					if (!nxt || visited.count(nxt) != 0)
						break;
					endWp = nxt;
				}
				if (AIUpdateInterface *ai = u->getAIUpdateInterface())
				{
					applyReverseMoveIfArmed(u);
					if (sym == "NAMED_FOLLOW_WAYPOINTS")
						ai->aiFollowWaypointPath(startWp, CMD_FROM_SCRIPT);
					else
						ai->aiFollowWaypointPathExact(startWp, CMD_FROM_SCRIPT);

					const std::pair<ObjectID, std::string> pKey(u->getID(), toLowerStr(pathLabel.str()));
					st.completedPaths.erase(pKey);
					ActiveWaypointFollow fw;
					fw.finalPos = *endWp->getLocation();
					fw.startedFrame = now;
					st.activePaths[pKey] = fw;

					if (outWaitGoal)
					{
						*outWaitGoal = *endWp->getLocation();
						return ActiveSeqRun::WAIT_WAYPOINT_PATH;
					}
				}
			}
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "TEAM_FOLLOW_WAYPOINTS")
	{
		Team *t = resolveTeam(actStr(a, 0));
		const AsciiString &pathLabel = actStr(a, 1);
		const Bool asTeam = actBool(a, 2, FALSE);
		if (t && pathLabel.isNotEmpty() && TheTerrainLogic)
		{
			for (DLINK_ITERATOR<Object> iter = t->iterate_TeamMemberList(); !iter.done(); iter.advance())
			{
				Object *m = iter.cur();
				AIUpdateInterface *ai = m ? m->getAIUpdateInterface() : nullptr;
				if (!ai)
					continue;
				Waypoint *wp = TheTerrainLogic->getClosestWaypointOnPath(m->getPosition(), pathLabel);
				if (!wp)
					wp = findFinalWaypointOfPath(pathLabel, m->getPosition());
				if (wp)
				{
					if (asTeam)
						ai->aiFollowWaypointPathAsTeam(wp, CMD_FROM_SCRIPT);
					else
						ai->aiFollowWaypointPath(wp, CMD_FROM_SCRIPT);
				}
			}
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "NAMED_STOP")
	{
		if (Object *u = resolveUnit(actStr(a, 0)))
		{
			st.activeTeamAttacks.erase(u->getID());
			if (AIUpdateInterface *ai = u->getAIUpdateInterface())
				ai->aiIdle(CMD_FROM_SCRIPT);
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "TEAM_STOP")
	{
		if (Team *t = resolveTeam(actStr(a, 0)))
			for (DLINK_ITERATOR<Object> iter = t->iterate_TeamMemberList(); !iter.done(); iter.advance())
				if (Object *m = iter.cur())
				{
					st.activeTeamAttacks.erase(m->getID());
					if (AIUpdateInterface *ai = m->getAIUpdateInterface())
						ai->aiIdle(CMD_FROM_SCRIPT);
				}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "NAMED_FACE_NAMED")
	{
		Object *u = resolveUnit(actStr(a, 0));
		Object *target = resolveUnit(actStr(a, 1));
		if (u && target)
		{
			const Coord3D dst = effectiveObjectPosition(target);
			if (AIUpdateInterface *ai = u->getAIUpdateInterface())
				ai->aiFacePosition(&dst, CMD_FROM_SCRIPT);
			else
				u->setOrientation(std::atan2(dst.y - u->getPosition()->y, dst.x - u->getPosition()->x));
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "NAMED_FACE_WAYPOINT")
	{
		Object *u = resolveUnit(actStr(a, 0));
		Waypoint *wp = TheTerrainLogic ? TheTerrainLogic->getWaypointByName(actStr(a, 1)) : nullptr;
		if (u && wp)
		{
			st.activeTeamAttacks.erase(u->getID());
			if (AIUpdateInterface *ai = u->getAIUpdateInterface())
				ai->aiFacePosition(wp->getLocation(), CMD_FROM_SCRIPT);
			else
				u->setOrientation(std::atan2(wp->getLocation()->y - u->getPosition()->y, wp->getLocation()->x - u->getPosition()->x));
		}
		return ActiveSeqRun::WAIT_NONE;
	}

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

	if (sym == "NAMED_ATTACK_NAMED")
	{
		Object *u = resolveUnit(actStr(a, 0));
		Object *target = resolveUnit(actStr(a, 1));
		if (u && target)
			if (AIUpdateInterface *ai = u->getAIUpdateInterface())
			{
				leaveForOwnOrder(u, FALSE);		// 0x58E560
				ai->aiAttackObject(target, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
			}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "NAMED_ATTACK_TEAM")
	{
		issueScriptAttackOnTeam(resolveUnit(actStr(a, 0)), actStr(a, 1));
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "NAMED_FORCE_ATTACK_NAMED")
	{
		Object *u = resolveUnit(actStr(a, 0));
		Object *target = resolveUnit(actStr(a, 1));
		if (u && target)
			if (AIUpdateInterface *ai = u->getAIUpdateInterface())
				ai->aiForceAttackObject(target, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "NAMED_FORCE_ATTACK_WAYPOINT")
	{
		Object *u = resolveUnit(actStr(a, 0));
		Waypoint *wp = TheTerrainLogic ? TheTerrainLogic->getWaypointByName(actStr(a, 1)) : nullptr;
		if (u && wp)
		{
			Coord3D loc = *wp->getLocation();
			loc.z = TheTerrainLogic->getGroundHeight(loc.x, loc.y);
			if (AIUpdateInterface *ai = u->getAIUpdateInterface())
				ai->aiAttackPosition(&loc, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "TEAM_ATTACK_NAMED")
	{
		Team *t = resolveTeam(actStr(a, 0));
		Object *target = resolveUnit(actStr(a, 1));
		if (t && target)
		{
			for (DLINK_ITERATOR<Object> iter = t->iterate_TeamMemberList(); !iter.done(); iter.advance())
				if (Object *m = iter.cur())
					if (AIUpdateInterface *ai = m->getAIUpdateInterface())
						ai->aiAttackObject(target, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "TEAM_ATTACK_TEAM")
	{
		Team *t = resolveTeam(actStr(a, 0));
		const AsciiString &targetTeamName = actStr(a, 1);
		if (t && targetTeamName.isNotEmpty())
		{
			for (DLINK_ITERATOR<Object> iter = t->iterate_TeamMemberList(); !iter.done(); iter.advance())
				if (Object *m = iter.cur())
					issueScriptAttackOnTeam(m, targetTeamName);
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "UNIT_CONTEXT_SENSITIVE_ATTACK")
	{
		contextSensitiveAttackUnit(resolveUnit(actStr(a, 0)), resolveUnit(actStr(a, 1)));
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "TEAM_CONTEXT_SENSITIVE_ATTACK")
	{
		Team *t = resolveTeam(actStr(a, 0));
		Object *target = resolveUnit(actStr(a, 1));
		if (t && target)
		{
			for (DLINK_ITERATOR<Object> iter = t->iterate_TeamMemberList(); !iter.done(); iter.advance())
				contextSensitiveAttackUnit(iter.cur(), target);
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "NAMED_GARRISON_SPECIFIC_BUILDING")
	{
		Object *u = resolveUnit(actStr(a, 0));
		Object *bldg = resolveUnit(actStr(a, 1));
		if (u && bldg)
			if (AIUpdateInterface *ai = u->getAIUpdateInterface())
				ai->aiEnter(bldg, CMD_FROM_SCRIPT);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "NAMED_GARRISON_SPECIFIC_BUILDING_INSTANTLY")
	{
		instantContainObject(resolveUnit(actStr(a, 0)), resolveUnit(actStr(a, 1)));
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "TEAM_GARRISON_SPECIFIC_BUILDING")
	{
		Team *t = resolveTeam(actStr(a, 0));
		Object *bldg = resolveUnit(actStr(a, 1));
		if (t && bldg)
		{
			for (DLINK_ITERATOR<Object> iter = t->iterate_TeamMemberList(); !iter.done(); iter.advance())
				if (Object *m = iter.cur())
					if (AIUpdateInterface *ai = m->getAIUpdateInterface())
						ai->aiEnter(bldg, CMD_FROM_SCRIPT);
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "TEAM_GARRISON_SPECIFIC_BUILDING_INSTANTLY")
	{
		Team *t = resolveTeam(actStr(a, 0));
		Object *container = resolveUnit(actStr(a, 1));
		if (t && container)
		{
			std::vector<Object *> members;
			for (DLINK_ITERATOR<Object> iter = t->iterate_TeamMemberList(); !iter.done(); iter.advance())
				if (Object *m = iter.cur())
					members.push_back(m);
			for (Object *m : members)
				instantContainObject(m, container);
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "NAMED_EXIT_BUILDING")
	{
		if (Object *u = resolveUnit(actStr(a, 0)))
		{
			if (Object *container = u->getContainedBy())
			{
				// Exit synchronously so same-frame MOVE_NAMED_UNIT_TO orders are not overwritten on the next logic frame
				// by AIExitState -> GarrisonContain::exitObjectViaDoor's 1-step door exit path.
				if (ExitInterface *exitIface = container->getObjectExitInterface())
				{
					const ExitDoorType door = exitIface->reserveDoorForExit(u->getTemplate(), u);
					if (door != DOOR_NONE_AVAILABLE)
						exitIface->exitObjectViaDoor(u, door);
					else if (ContainModuleInterface *cm = container->getContain())
						cm->removeFromContain(u, TRUE);
				}
				else if (ContainModuleInterface *cm = container->getContain())
				{
					cm->removeFromContain(u, TRUE);
				}
				if (u->getContainedBy() != nullptr)
				{
					if (AIUpdateInterface *ai = u->getAIUpdateInterface())
						ai->aiExit(container, CMD_FROM_SCRIPT);
					if (u->getContainedBy() != nullptr && outWaitGoal)
						return ActiveSeqRun::WAIT_EXIT_CONTAINER;
				}
			}
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "NAMED_USE_COMMANDBUTTON_ABILITY")
	{
		Object *u = resolveUnit(actStr(a, 0));
		executeCommandButtonOnUnit(u, actStr(a, 1), nullptr);
		return (u && outWaitGoal) ? ActiveSeqRun::WAIT_ABILITY_FINISH : ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "NAMED_USE_COMMANDBUTTON_ABILITY_ON_NAMED")
	{
		Object *u = resolveUnit(actStr(a, 0));
		executeCommandButtonOnUnit(u, actStr(a, 1), resolveUnit(actStr(a, 2)));
		return (u && outWaitGoal) ? ActiveSeqRun::WAIT_ABILITY_FINISH : ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "TEAM_USE_COMMANDBUTTON_ABILITY")
	{
		Team *t = resolveTeam(actStr(a, 0));
		if (t)
		{
			const AsciiString &cmd = actStr(a, 1);
			std::vector<Object *> members;
			for (DLINK_ITERATOR<Object> iter = t->iterate_TeamMemberList(); !iter.done(); iter.advance())
				if (Object *m = iter.cur())
					members.push_back(m);
			for (Object *m : members)
				executeCommandButtonOnUnit(m, cmd, nullptr);
		}
		return (t && outWaitGoal) ? ActiveSeqRun::WAIT_ABILITY_FINISH : ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "UNIT_SET_STANCE")
	{
		setStanceOnObject(resolveUnit(actStr(a, 0)), actInt(a, 1, 0));
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "TEAM_SET_STANCE")
	{
		if (Team *t = resolveTeam(actStr(a, 0)))
		{
			const Int stance = actInt(a, 1, 0);
			for (DLINK_ITERATOR<Object> iter = t->iterate_TeamMemberList(); !iter.done(); iter.advance())
				setStanceOnObject(iter.cur(), stance);
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "NAMED_RECEIVE_UPGRADE")
	{
		// Parameter order verified in tutorial maps: p0 = UpgradeTemplate, p1 = UnitName
		const RA3UpgradeTemplate *ut = resolveUpgradeTemplate(actStr(a, 0).str());
		Object *u = resolveUnit(actStr(a, 1));
		if (!ut && !u)
		{
			ut = resolveUpgradeTemplate(actStr(a, 1).str());
			u = resolveUnit(actStr(a, 0));
		}
		if (ut && u)
			RA3ObjectExtension::giveUpgrade(u, ut);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "UNIT_CHANGE_OBJECT_STATUS")
	{
		applyStatusChangeToObject(resolveUnit(actStr(a, 0)), actStr(a, 1), actBool(a, 2));
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "TEAM_CHANGE_OBJECT_STATUS")
	{
		if (Team *t = resolveTeam(actStr(a, 0)))
		{
			const AsciiString &statusName = actStr(a, 1);
			const Bool on = actBool(a, 2);
			for (DLINK_ITERATOR<Object> iter = t->iterate_TeamMemberList(); !iter.done(); iter.advance())
				applyStatusChangeToObject(iter.cur(), statusName, on);
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "UNIT_SET_MODELCONDITION_GENERIC")
	{
		applyModelConditionToObject(resolveUnit(actStr(a, 0)), actStr(a, 1), actReal(a, 2, 0.0f), TRUE);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "UNIT_CLEAR_MODELCONDITION")
	{
		applyModelConditionToObject(resolveUnit(actStr(a, 0)), actStr(a, 1), 0.0f, FALSE);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "UNIT_AFFECT_OBJECT_PANEL_FLAGS")
	{
		applyPanelFlagToSingleObject(resolveUnit(actStr(a, 0)), actStr(a, 1), actBool(a, 2));
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "TEAM_AFFECT_OBJECT_PANEL_FLAGS")
	{
		if (Team *t = resolveTeam(actStr(a, 0)))
		{
			const AsciiString &flagName = actStr(a, 1);
			const Bool enable = actBool(a, 2);
			for (DLINK_ITERATOR<Object> iter = t->iterate_TeamMemberList(); !iter.done(); iter.advance())
				applyPanelFlagToSingleObject(iter.cur(), flagName, enable);
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "NAMED_FLASH")
	{
		if (Object *u = resolveUnit(actStr(a, 0)))
		{
			const Int sec = actInt(a, 1, 0);
			if (sec > 0)
			{
				st.scriptFlashUntil[u->getID()] = now + static_cast<UnsignedInt>(sec * LOGICFRAMES_PER_SECOND);
				if (Drawable *d = u->getDrawable())
					d->flashAsSelected();
			}
			else
			{
				st.scriptFlashUntil.erase(u->getID());
			}
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "TEAM_FLASH")
	{
		if (Team *t = resolveTeam(actStr(a, 0)))
		{
			const Int sec = actInt(a, 1, 0);
			for (DLINK_ITERATOR<Object> iter = t->iterate_TeamMemberList(); !iter.done(); iter.advance())
			{
				if (Object *m = iter.cur())
				{
					if (sec > 0)
					{
						st.scriptFlashUntil[m->getID()] = now + static_cast<UnsignedInt>(sec * LOGICFRAMES_PER_SECOND);
						if (Drawable *d = m->getDrawable())
							d->flashAsSelected();
					}
					else
					{
						st.scriptFlashUntil.erase(m->getID());
					}
				}
			}
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "NAMED_OUTLINE")
	{
		if (Object *u = resolveUnit(actStr(a, 0)))
		{
			const AsciiString &mode = actStr(a, 1);
			// Match RA3Render::OutlineBits (0x40 = OUTLINE_SELECTED, 0x80 = OUTLINE_HOVER, 0xC0 = OUTLINE_ATTACK)
			unsigned mark = 0;
			if (mode.compareNoCase("HOVER_ATTACK") == 0 || mode.compareNoCase("ATTACK") == 0)
				mark = 0xC0u;
			else if (mode.compareNoCase("SELECTED") == 0)
				mark = 0x40u;
			else if (mode.compareNoCase("HOVER_SELECT") == 0 || mode.compareNoCase("HOVER") == 0)
				mark = 0x80u;
			if (mark != 0)
			{
				st.scriptOutlines[u->getID()] = mark;
				if (Drawable *d = u->getDrawable())
					d->flashAsSelected();
			}
			else
			{
				st.scriptOutlines.erase(u->getID());
			}
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	// --- 5. Tech/Build/Upgrade/Power Restrictions, Money, Diplomacy & Co-Op AI (20) ---

	if (sym == "OBJECTLIST_ADDOBJECTTYPE")
	{
		const std::string objNorm = RA3Tutorial::normalizeName(actStr(a, 0).str());
		const std::string listKey = toLowerStr(actStr(a, 1).str());
		if (!objNorm.empty() && !listKey.empty())
			st.objectLists[listKey].insert(objNorm);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "ALLOW_DISALLOW_ONE_BUILDING")
	{
		std::vector<Player *> players;
		resolveTargetPlayers(actStr(a, 0), players);
		const AsciiString &typeOrList = actStr(a, 1);
		const Bool allow = actBool(a, 2);

		std::vector<std::string> targets;
		if (isObjectListName(typeOrList))
		{
			auto lIt = st.objectLists.find(toLowerStr(typeOrList.str()));
			if (lIt != st.objectLists.end())
				targets.assign(lIt->second.begin(), lIt->second.end());
		}
		else if (typeOrList.isNotEmpty())
		{
			targets.push_back(RA3Tutorial::normalizeName(typeOrList.str()));
		}

		for (Player *p : players)
		{
			std::set<std::string> &dis = st.disallowedBuildings[p->getPlayerIndex()];
			for (const std::string &tNorm : targets)
			{
				if (allow)
					dis.erase(tNorm);
				else
					dis.insert(tNorm);
			}
			if (allow && p->getPlayerType() == PLAYER_COMPUTER && targets.size() == 1)
			{
				if (const ThingTemplate *tt = resolveThingTemplate(typeOrList.str()))
					queueCoOpAIProductionForNewlyAllowedUnit(p, tt);
			}
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "ALLOW_DISALLOW_ONE_UPGRADE")
	{
		std::vector<Player *> players;
		resolveTargetPlayers(actStr(a, 0), players);
		const std::string upgNorm = RA3Tutorial::normalizeName(actStr(a, 1).str());
		const Bool allow = actBool(a, 2);
		if (!upgNorm.empty())
		{
			for (Player *p : players)
			{
				if (allow)
					st.disallowedUpgrades[p->getPlayerIndex()].erase(upgNorm);
				else
					st.disallowedUpgrades[p->getPlayerIndex()].insert(upgNorm);
			}
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "PLAYER_SET_MONEY")
	{
		std::vector<Player *> players;
		resolveTargetPlayers(actStr(a, 0), players);
		const Int targetMoney = std::max(0, actInt(a, 1, 0));
		for (Player *p : players)
		{
			const Int cur = static_cast<Int>(p->getMoney()->countMoney());
			if (targetMoney > cur)
				p->getMoney()->deposit(static_cast<UnsignedInt>(targetMoney - cur), FALSE);
			else if (targetMoney < cur)
				p->getMoney()->withdraw(static_cast<UnsignedInt>(cur - targetMoney), FALSE);
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "PLAYER_GIVE_MONEY")
	{
		std::vector<Player *> players;
		resolveTargetPlayers(actStr(a, 0), players);
		const Int delta = actInt(a, 1, 0);
		for (Player *p : players)
		{
			if (delta > 0)
				p->getMoney()->deposit(static_cast<UnsignedInt>(delta), FALSE);
			else if (delta < 0)
				p->getMoney()->withdraw(static_cast<UnsignedInt>(-delta), FALSE);
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "PLAYER_RELATES_PLAYER")
	{
		Player *pA = resolvePlayer(actStr(a, 0));
		Player *pB = resolvePlayer(actStr(a, 1));
		if (pA && pB && a->getNumParameters() >= 3)
			pA->setPlayerRelationship(pB, parseScriptRelation(a->getParameter(2)));
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "PLAYER_SET_OVERRIDE_RELATION_TO_TEAM")
	{
		Player *p = resolvePlayer(actStr(a, 0));
		Team *t = resolveTeam(actStr(a, 1));
		if (p && t && a->getNumParameters() >= 3)
			p->setTeamRelationship(t, parseScriptRelation(a->getParameter(2)));
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "TEAM_SET_OVERRIDE_RELATION_TO_TEAM")
	{
		Team *tA = resolveTeam(actStr(a, 0));
		Team *tB = resolveTeam(actStr(a, 1));
		if (tA && tB && a->getNumParameters() >= 3)
			tA->setOverrideTeamRelationship(tB->getID(), parseScriptRelation(a->getParameter(2)));
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "PLAYER_LOCK_PLAYER_TECH")
	{
		std::vector<Player *> players;
		resolveTargetPlayers(actStr(a, 0), players);
		const RA3PlayerTech *tech = resolvePlayerTech(actStr(a, 1).str());
		const Bool lock = actBool(a, 2);
		if (tech)
		{
			for (Player *p : players)
				if (p && RA3Player::techManagerOf(p))
					RA3Player::techManagerOf(p)->setTechDisabled(tech, lock);
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "PLAYER_SET_MAX_PLAYER_POWER_POINTS")
	{
		std::vector<Player *> players;
		resolveTargetPlayers(actStr(a, 0), players);
		const Int maxPts = std::max(0, actInt(a, 1, 0));
		for (Player *p : players)
		{
			st.maxPlayerPowerPoints[p->getPlayerIndex()] = maxPts;
			if (RA3Player::techManagerOf(p) && RA3Player::techManagerOf(p)->getTechPoints() > maxPts)
				RA3Player::techManagerOf(p)->setTechPoints(maxPts);
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "PLAYER_SET_PLAYER_POWER_POINTS")
	{
		std::vector<Player *> players;
		resolveTargetPlayers(actStr(a, 0), players);
		const Int pts = std::max(0, actInt(a, 1, 0));
		for (Player *p : players)
		{
			RA3PlayerTechManager *tm = RA3Player::techManagerOf(p);
			if (!tm)
				continue;
			Int capped = pts;
			auto mIt = st.maxPlayerPowerPoints.find(p->getPlayerIndex());
			if (mIt != st.maxPlayerPowerPoints.end() && mIt->second >= 0 && capped > mIt->second)
				capped = mIt->second;
			if (capped > 0)
			{
				const Int maxRanks = std::max(1, tm->getMaxRankLevel());
				const Int wantRank = std::min(maxRanks, 1 + capped);
				if (tm->getRankLevel() < wantRank)
					tm->setRankLevel(wantRank);
			}
			tm->setTechPoints(capped);
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "PLAYER_GRANT_SPECIAL_POWER")
	{
		const RA3SpecialPowerTemplate *sp = resolveSpecialPowerTemplate(actStr(a, 0).str());
		std::vector<Player *> players;
		resolveTargetPlayers(actStr(a, 1), players);
		if (sp)
		{
			for (Player *p : players)
			{
				if (sp->getRequiredPlayerTech() && RA3Player::techManagerOf(p))
					RA3Player::techManagerOf(p)->grantTech(sp->getRequiredPlayerTech());
				st.specialPowerAvail[p->getPlayerIndex()][RA3Tutorial::normalizeName(sp->getName().str())] = POWER_AVAIL_AVAILABLE;
				if (Object *book = TheGameLogic ? TheGameLogic->findObjectByID(RA3Player::of(p)->getRA3SpellBook()) : nullptr)
					if (RA3SpecialPowerModule *spm = RA3ObjectExtension::specialPowerModule(book, sp))
						spm->setReadyFrame(0);
			}
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "PLAYER_SPECIAL_POWER_AVAILABILITY")
	{
		std::vector<Player *> players;
		resolveTargetPlayers(actStr(a, 0), players);
		const std::string normPower = RA3Tutorial::normalizeName(actStr(a, 1).str());
		const AsciiString &availStr = actStr(a, 2);
		Int code = POWER_AVAIL_AVAILABLE;
		if (availStr.compareNoCase("Hidden") == 0)
			code = POWER_AVAIL_HIDDEN;
		else if (availStr.compareNoCase("Disabled") == 0)
			code = POWER_AVAIL_DISABLED;
		for (Player *p : players)
			st.specialPowerAvail[p->getPlayerIndex()][normPower] = code;
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "PLAYER_FIRE_SPECIAL_POWER_AT_WAYPOINT")
	{
		Player *p = resolvePlayer(actStr(a, 0));
		const RA3SpecialPowerTemplate *sp = resolveSpecialPowerTemplate(actStr(a, 1).str());
		Waypoint *wp = TheTerrainLogic ? TheTerrainLogic->getWaypointByName(actStr(a, 2)) : nullptr;
		if (p && sp && wp && TheGameLogic)
		{
			if (sp->getRequiredPlayerTech() && !RA3Player::of(p)->hasRA3Tech(sp->getRequiredPlayerTech()) && RA3Player::techManagerOf(p))
				RA3Player::techManagerOf(p)->grantTech(sp->getRequiredPlayerTech());
			Object *source = TheGameLogic->findObjectByID(RA3Player::of(p)->getRA3SpellBook());
			RA3SpecialPowerModule *spm = source ? RA3ObjectExtension::specialPowerModule(source, sp) : nullptr;
			if (!spm)
			{
				for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
				{
					if (!obj || obj->isEffectivelyDead() || obj->getControllingPlayer() != p)
						continue;
					if ((spm = RA3ObjectExtension::specialPowerModule(obj, sp)) != nullptr)
						break;
				}
			}
			if (spm)
			{
				Coord3D loc = *wp->getLocation();
				loc.z = TheTerrainLogic->getGroundHeight(loc.x, loc.y);
				spm->setReadyFrame(0);
				spm->doSpecialPowerAtLocation(&loc, 0.0f, 0);
			}
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "SKIRMISH_AI_MAKE_BASE")
	{
		Player *p = resolvePlayer(actStr(a, 0));
		if (p)
			st.aiMakeBasePlayers.insert(p->getPlayerIndex());
		if (RA3AI::campaignSkirmishAINew() && TheTerrainLogic)
		{
			Waypoint *wp = a->getNumParameters() >= 2 ? TheTerrainLogic->getWaypointByName(actStr(a, 1)) : nullptr;
			if (!wp && !p && a->getNumParameters() >= 1)
			{
				p = st.currentSidePlayer;
				wp = TheTerrainLogic->getWaypointByName(actStr(a, 0));
			}
			if (RA3AIPlayer *ra3ai = RA3AIPlayer::of(p))
			{
				if (wp)
					ra3ai->makeBaseAt(*wp->getLocation());
			}
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "SKIRMISH_AI_SET_FAVORED_ENEMY")
	{
		if (RA3AI::campaignSkirmishAINew())
		{
			Player *aiP = resolvePlayer(actStr(a, 0));
			Player *enemyP = resolvePlayer(actStr(a, 1));
			if (RA3AIPlayer *ra3ai = RA3AIPlayer::of(aiP))
				if (enemyP)
					ra3ai->setFavoredEnemy(enemyP->getPlayerIndex());
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "SKIRMISH_AI_USE_REBUILD_SYSTEM")
	{
		if (RA3AI::campaignSkirmishAINew())
		{
			if (RA3AIPlayer *ra3ai = RA3AIPlayer::of(resolvePlayer(actStr(a, 0))))
				ra3ai->setUseRebuildSystem(actBool(a, 1, TRUE));
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "SKIRMISH_AI_REBUILD_SYSTEM_SCAN")
	{
		if (RA3AI::campaignSkirmishAINew())
		{
			if (RA3AIPlayer *ra3ai = RA3AIPlayer::of(resolvePlayer(actStr(a, 0))))
				ra3ai->scanRebuildSystem();
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "SKIRMISH_AI_USE_REPAIRS")
	{
		if (RA3AI::campaignSkirmishAINew())
		{
			if (RA3AIPlayer *ra3ai = RA3AIPlayer::of(resolvePlayer(actStr(a, 0))))
				ra3ai->setUseRepairs(actBool(a, 1, TRUE));
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "UNIT_AI_TRANSFER_ALL")
	{
		Player *p = resolvePlayer(actStr(a, 0));
		const Bool rec = actBool(a, 1, TRUE);
		if (RA3AI::campaignSkirmishAINew())
		{
			if (RA3AIPlayer *ra3ai = RA3AIPlayer::of(p))
				ra3ai->transferAll(rec, /*alsoStart=*/TRUE);
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	// --- 6. Audio, Music & Video (6) ---

	if (sym == "PLAY_SOUND_EFFECT")
	{
		const AsciiString &evName = actStr(a, 0);
		notifyAudioPlayed(evName);
		if (TheAudio && evName.isNotEmpty())
		{
			AudioEventRTS ev(evName);
			ev.setIsLogicalAudio(TRUE);
			if (ThePlayerList && ThePlayerList->getLocalPlayer())
				ev.setPlayerIndex(ThePlayerList->getLocalPlayer()->getPlayerIndex());
			TheAudio->addAudioEvent(&ev);
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "AUDIO_MAKE_SOUND_IMMUNE_TO_FADE")
	{
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "EVA_SET_ENABLED_DISABLED")
	{
		if (TheEva)
			TheEva->setEvaEnabled(actBool(a, 0));
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "PATH_MUSIC_PLAY_EVENT")
	{
		const AsciiString &ev = actStr(a, 0);
		if (ev.isNotEmpty())
		{
			RA3Music::event(ev.str());
			if (campaignScriptsP5On())
				RA3AudioSettings4::triggerPathMusicEvent(ev.str());
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "MUSIC_PLAY_TRACK_FINITE_TIMES")
	{
		const AsciiString &track = actStr(a, 0);
		if (TheAudio && track.isNotEmpty())
		{
			AudioEventRTS ev(track);
			TheAudio->addAudioEvent(&ev);
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "MOVIE_PLAY_RADAR")
	{
		RA3Tutorial::playRadarMovie(actStr(a, 0).str());
		return ActiveSeqRun::WAIT_NONE;
	}

	// --- 7. Phase 5 Campaign, Reinforcement, Subroutine, HUD, Power & PathMusic Actions (185: 0x5A2B40) ---
	if (campaignScriptsP5On())
	{
		auto findScriptInGroupTree = [](RA3ScriptGroup *grpHead, const std::string &targetKey, auto &selfRef) -> RA3Script *
		{
			for (RA3ScriptGroup *g = grpHead; g; g = g->getNext())
			{
				for (RA3Script *s = g->getScript(); s; s = s->getNext())
					if (normalizeScriptKey(s->getName()) == targetKey)
						return s;
				if (g->getFirstChildGroup())
					if (RA3Script *found = selfRef(g->getFirstChildGroup(), targetKey, selfRef))
						return found;
			}
			return nullptr;
		};

		auto findScriptByNameAllSides = [&](const AsciiString &rawName, Player **outOwnerSide) -> RA3Script *
		{
			if (!TheSidesList || rawName.isEmpty())
				return nullptr;
			const std::string targetKey = normalizeScriptKey(rawName);
			RA3Script *fallback = nullptr;
			Player *fallbackOwner = nullptr;
			for (Int i = 0; i < TheSidesList->getNumSides(); ++i)
			{
				SidesInfo *si = TheSidesList->getSideInfo(i);
				RA3ScriptList *sl = si ? sideScriptList(i) : nullptr;
				if (!sl)
					continue;
				Player *sideP = resolvePlayer(si->getDict()->getAsciiString(TheKey_playerName));
				if (!sideP && ThePlayerList && i < ThePlayerList->getPlayerCount())
					sideP = ThePlayerList->getNthPlayer(i);
				RA3Script *hit = nullptr;
				for (RA3Script *s = sl->getScript(); s; s = s->getNext())
				{
					if (normalizeScriptKey(s->getName()) == targetKey)
					{
						hit = s;
						break;
					}
				}
				if (!hit)
					hit = findScriptInGroupTree(sl->getScriptGroup(), targetKey, findScriptInGroupTree);
				if (hit)
				{
					if (sideP == st.currentSidePlayer)
					{
						if (outOwnerSide)
							*outOwnerSide = sideP;
						return hit;
					}
					if (!fallback)
					{
						fallback = hit;
						fallbackOwner = sideP;
					}
				}
			}
			if (outOwnerSide)
				*outOwnerSide = fallbackOwner;
			return fallback;
		};

		auto spawnObjectOnTeam = [&](const AsciiString &unitName, const AsciiString &tmplName, const AsciiString &teamName,
		                             const Coord3D &spawnPos, Real angleRad) -> Object *
		{
			if (!TheThingFactory)
				return nullptr;
			const ThingTemplate *tmpl = resolveThingTemplate(tmplName.str());
			Team *team = resolveTeam(teamName);
			if (!team && st.currentSidePlayer)
				team = st.currentSidePlayer->getDefaultTeam();
			if (!team && ThePlayerList && ThePlayerList->getLocalPlayer())
				team = ThePlayerList->getLocalPlayer()->getDefaultTeam();
			if (!tmpl || !team)
				return nullptr;
			Object *obj = TheThingFactory->newObject(tmpl, team);
			if (!obj)
				return nullptr;
			if (RA3ObjectExtension::purchasePriceOn() && obj->getControllingPlayer())
				RA3ObjectExtension::setPurchasePrice(obj, static_cast<Real>(tmpl->calcCostToBuild(obj->getControllingPlayer())));
			Coord3D pos = spawnPos;
			if (TheTerrainLogic)
				pos.z = TheTerrainLogic->getGroundHeight(pos.x, pos.y);
			obj->setPosition(&pos);
			obj->setOrientation(angleRad);
			obj->setProducer(nullptr);
			if (unitName.isNotEmpty() && unitName.compareNoCase("<This Object>") != 0)
			{
				const char *slash = strchr(unitName.str(), '/');
				const AsciiString cleanName((slash && slash[1] != '\0') ? (slash + 1) : unitName.str());
				transferObjectName(cleanName, obj);
				st.unitRefs[normalizeScriptKey(unitName)] = obj->getID();
				st.unitRefs[normalizeScriptKey(cleanName)] = obj->getID();
			}
			if (Player *owner = obj->getControllingPlayer())
			{
				if (obj->isKindOf(KINDOF_STRUCTURE))
				{
					if (!RA3Player::footprintWhenBuilt())
						TheAI->pathfinder()->addObjectToPathfindMap(obj);
					owner->onStructureCreated(nullptr, obj);
					owner->onStructureConstructionComplete(nullptr, obj, FALSE);
				}
				else
				{
					owner->onUnitCreated(nullptr, obj);
				}
			}
			st.populatedTeams.insert(team);
			if (team->getPrototype())
				st.createdTeamProtos.insert(team->getPrototype());
			notifyObjectReady(obj);	// (Uprising 0x5A1750's 75B950)
			return obj;
		};

		auto spawnReinforcementTeamAt = [&](const AsciiString &teamName, const Coord3D &destination, Bool atStructure = FALSE)
		{
			if (!TheTeamFactory || !TheThingFactory)
				return;
			TeamPrototype *proto = resolveTeamPrototype(teamName);
			if (!proto)
				return;
			const TeamTemplateInfo *pInfo = proto->getTemplateInfo();
			if (!pInfo)
				return;
			Coord3D origin = destination;
			bool moveAfterSpawn = false;
			if (TheTerrainLogic && pInfo->m_startReinforceWaypoint.isNotEmpty())
			{
				if (Waypoint *origWp = TheTerrainLogic->getWaypointByName(pInfo->m_startReinforceWaypoint))
				{
					origin = *origWp->getLocation();
					if (origin.x != destination.x || origin.y != destination.y)
						moveAfterSpawn = true;
				}
			}
			Team *theTeam = TheTeamFactory->createInactiveTeam(proto->getName());
			if (!theTeam)
				theTeam = TheTeamFactory->findTeam(proto->getName());
			if (!theTeam)
				return;
			st.createdTeamProtos.insert(proto);
			st.populatedTeams.insert(theTeam);

			Object *transport = nullptr;
			if (pInfo->m_transportUnitType.isNotEmpty())
			{
				if (const ThingTemplate *transTmpl = resolveThingTemplate(pInfo->m_transportUnitType.str()))
				{
					transport = TheThingFactory->newObject(transTmpl, theTeam);
					if (transport)
					{
						Coord3D tPos = origin;
						if (TheTerrainLogic)
							tPos.z = TheTerrainLogic->getGroundHeight(tPos.x, tPos.y);
						transport->setPosition(&tPos);
						transport->setOrientation(0.0f);
						notifyObjectReady(transport);	// (Uprising 0x5975D0's 75B950)
					}
				}
			}

			std::vector<Object *> spawnedMembers;
			Coord3D rowOrigin = origin;
			for (Int i = 0; i < pInfo->m_numUnitsInfo; ++i)
			{
				const ThingTemplate *unitTmpl = resolveThingTemplate(pInfo->m_unitsInfo[i].unitThingName.str());
				if (!unitTmpl)
					continue;
				Object *lastInRow = nullptr;
				for (Int j = 0; j < pInfo->m_unitsInfo[i].maxUnits; ++j)
				{
					Object *obj = TheThingFactory->newObject(unitTmpl, theTeam);
					if (!obj)
						continue;
					if (RA3ObjectExtension::purchasePriceOn() && obj->getControllingPlayer())
						RA3ObjectExtension::setPurchasePrice(obj, static_cast<Real>(unitTmpl->calcCostToBuild(obj->getControllingPlayer())));
					Coord3D pos = rowOrigin;
					const Real radius = opsOn() ? obj->getGeometryInfo().getMajorRadius() : std::max(8.0f, obj->getGeometryInfo().getMajorRadius());
					pos.x = rowOrigin.x + 2.25f * static_cast<Real>(j) * radius;
					// (0x58D8E0, 0x691120) in a building: the nearest place it may stand
					if (atStructure && !moveAfterSpawn && RA3Pathfinder::get())
						if (AIUpdateInterface *ai = obj->getAIUpdateInterface())
							RA3Pathfinder::get()->adjustGoalNearestRA3(obj, ai->getPathfindLocoProps(), &pos, FALSE);
					if (TheTerrainLogic)
						pos.z = TheTerrainLogic->getGroundHeight(pos.x, pos.y);
					obj->setPosition(&pos);
					obj->setOrientation(0.0f);
					notifyObjectReady(obj);	// (Uprising 0x5975D0's 75B950: before its rank)
					if (pInfo->m_veterancy > LEVEL_REGULAR)
					{
						if (RA3ExperienceTracker *ra3Xp = RA3ObjectExtension::experienceTracker(obj))
							ra3Xp->setMinVeterancyLevel(pInfo->m_veterancy, FALSE);
						else if (obj->getExperienceTracker())
							obj->getExperienceTracker()->setMinVeterancyLevel(pInfo->m_veterancy, FALSE);
					}
					if (opsOn())
						equipReinforcement(obj, proto->getName(), i);
					spawnedMembers.push_back(obj);
					lastInRow = obj;
				}
				if (lastInRow)
					rowOrigin.y += 2.0f * (opsOn() ? lastInRow->getGeometryInfo().getMajorRadius() : std::max(8.0f, lastInRow->getGeometryInfo().getMajorRadius()));
			}

			if (pInfo->m_teamStartsFull)
			{
				std::vector<Object *> containers;
				if (transport && transport->getContain())
					containers.push_back(transport);
				for (Object *m : spawnedMembers)
					if (m && m != transport && m->isKindOf(KINDOF_TRANSPORT) && m->getContain())
						containers.push_back(m);
				size_t cIdx = 0;
				for (Object *m : spawnedMembers)
				{
					if (!m || m->isKindOf(KINDOF_TRANSPORT) || containers.empty())
						continue;
					while (cIdx < containers.size())
					{
						ContainModuleInterface *cm = containers[cIdx]->getContain();
						if (cm && cm->getContainCount() < cm->getContainMax())
						{
							instantContainObject(m, containers[cIdx]);
							break;
						}
						++cIdx;
					}
				}
			}

			theTeam->setActive();
			// (0x58D8E0 -> 0x833E80) GGC_RA3_TEAMMOVE_OLD=1: each to the very place
			if (moveAfterSpawn && RA3GroupOrders::teamsOwn())
			{
				const std::vector<Object *> members = commandableMembers(theTeam);
				if (TeamOrder group{members})
					RA3GroupOrders::send(members, destination, FALSE, CMD_FROM_SCRIPT);
			}
			else if (moveAfterSpawn)
			{
				for (DLINK_ITERATOR<Object> it = theTeam->iterate_TeamMemberList(); !it.done(); it.advance())
				{
					Object *m = it.cur();
					if (m && !m->isEffectivelyDead() && m->getContainedBy() == nullptr)
						if (AIUpdateInterface *ai = m->getAIUpdateInterface())
							ai->aiMoveToPosition(&destination, CMD_FROM_SCRIPT);
				}
			}
		};

		auto findNearestMatchingObject = [&](const Coord3D *anchor, const AsciiString &typeOrList, Player *onlyOwner) -> Object *
		{
			if (!TheGameLogic || typeOrList.isEmpty())
				return nullptr;
			Object *best = nullptr;
			Real bestD2 = 1.0e30f;
			for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
			{
				if (!obj || obj->isEffectivelyDead())
					continue;
				if (onlyOwner && obj->getControllingPlayer() != onlyOwner)
					continue;
				if (!objectMatchesTypeOrList(obj, typeOrList))
					continue;
				if (!anchor)
					return obj;
				const Coord3D p = effectiveObjectPosition(obj);
				const Real dx = p.x - anchor->x;
				const Real dy = p.y - anchor->y;
				const Real d2 = dx * dx + dy * dy;
				if (d2 < bestD2)
				{
					bestD2 = d2;
					best = obj;
				}
			}
			return best;
		};

		auto computeTeamCentroid = [](Team *t, Coord3D &outCenter) -> bool
		{
			if (!t)
				return false;
			outCenter = {0.0f, 0.0f, 0.0f};
			Int n = 0;
			for (DLINK_ITERATOR<Object> it = t->iterate_TeamMemberList(); !it.done(); it.advance())
			{
				Object *m = it.cur();
				if (m && !m->isEffectivelyDead())
				{
					const Coord3D p = effectiveObjectPosition(m);
					outCenter.x += p.x;
					outCenter.y += p.y;
					outCenter.z += p.z;
					++n;
				}
			}
			if (n <= 0)
				return false;
			outCenter.x /= static_cast<Real>(n);
			outCenter.y /= static_cast<Real>(n);
			outCenter.z /= static_cast<Real>(n);
			return true;
		};

		// --- 7A. Subroutines, Sequential Scripts, Counters & Timers ---
		if (sym == "CALL_SUBROUTINE")
		{
			if (scopeOn())
			{
				callSubroutine(actStr(a, 0));
				return ActiveSeqRun::WAIT_NONE;
			}
			if (st.subroutineDepth < 16)
			{
				Player *subOwner = nullptr;
				RA3Script *sub = findScriptByNameAllSides(actStr(a, 0), &subOwner);
				if (sub && sub->isActive() && scriptMatchesDifficulty(sub))
				{
					Player *savedSide = st.currentSidePlayer;
					if (subOwner)
						st.currentSidePlayer = subOwner;
					++st.subroutineDepth;
					if (sub->getOrCondition() == nullptr || evaluateScriptOrConditions(sub))
					{
						if (RA3CampaignData5::campaignMissionR3On() && sub->isOneShot())
							sub->setActive(false);
						executeActionChainImmediate(sub->getAction());
					}
					else if (sub->getFalseAction() != nullptr)
					{
						if (RA3CampaignData5::campaignMissionR3On() && sub->isOneShot())
							sub->setActive(false);
						executeActionChainImmediate(sub->getFalseAction());
					}
					--st.subroutineDepth;
					st.currentSidePlayer = savedSide;
				}
				else if (!sub && RA3CampaignData5::campaignMissionR3On() && TheSidesList)
				{
					const std::string targetKey = normalizeScriptKey(actStr(a, 0));
					auto findGroupInTree = [&](RA3ScriptGroup *head, auto &&selfRef) -> RA3ScriptGroup *
					{
						for (RA3ScriptGroup *g = head; g; g = g->getNext())
						{
							if (normalizeScriptKey(g->getName()) == targetKey)
								return g;
							if (g->getFirstChildGroup())
								if (RA3ScriptGroup *found = selfRef(g->getFirstChildGroup(), selfRef))
									return found;
						}
						return nullptr;
					};
					RA3ScriptGroup *grp = nullptr;
					Player *grpOwner = nullptr;
					for (Int i = 0; i < TheSidesList->getNumSides(); ++i)
					{
						SidesInfo *si = TheSidesList->getSideInfo(i);
						RA3ScriptList *sl = si ? sideScriptList(i) : nullptr;
						if (!sl)
							continue;
						if (RA3ScriptGroup *hit = findGroupInTree(sl->getScriptGroup(), findGroupInTree))
						{
							Player *sideP = resolvePlayer(si->getDict()->getAsciiString(TheKey_playerName));
							if (!sideP && ThePlayerList && i < ThePlayerList->getPlayerCount())
								sideP = ThePlayerList->getNthPlayer(i);
							if (sideP == st.currentSidePlayer || !grp)
							{
								grp = hit;
								grpOwner = sideP;
								if (sideP == st.currentSidePlayer)
									break;
							}
						}
					}
					if (grp && grp->isActive() && grp->isSubroutine())
					{
						Player *savedSide = st.currentSidePlayer;
						if (grpOwner)
							st.currentSidePlayer = grpOwner;
						++st.subroutineDepth;
						for (RA3Script *gs = grp->getScript(); gs; gs = gs->getNext())
						{
							if (!gs->isActive() || !scriptMatchesDifficulty(gs))
								continue;
							if (gs->getOrCondition() == nullptr || evaluateScriptOrConditions(gs))
							{
								if (gs->isOneShot())
									gs->setActive(false);
								executeActionChainImmediate(gs->getAction());
							}
							else if (gs->getFalseAction() != nullptr)
							{
								if (gs->isOneShot())
									gs->setActive(false);
								executeActionChainImmediate(gs->getFalseAction());
							}
						}
						--st.subroutineDepth;
						st.currentSidePlayer = savedSide;
					}
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "UNIT_EXECUTE_SEQUENTIAL_SCRIPT")
		{
			const AsciiString &unitName = actStr(a, 0);
			if (sequenceOn())
			{
				// 0x59A8E0
				const Object *obj = resolveUnit(unitName);
				const FoundScript found = findScoped(actStr(a, 1));
				if (obj && found.script)
				{
					SequentialScript run;
					run.script = found.script;
					run.owner = found.owner;
					run.objectID = obj->getID();
					appendSequence(run);
				}
				return ActiveSeqRun::WAIT_NONE;
			}
			Player *subOwner = nullptr;
			RA3Script *seq = findScriptByNameAllSides(actStr(a, 1), &subOwner);
			if (seq && seq->getAction() != nullptr)
			{
				ActiveSeqRun run;
				run.script = seq;
				run.sidePlayer = subOwner ? subOwner : st.currentSidePlayer;
				run.unitName = (unitName.compareNoCase("<This Object>") == 0 && st.currentSeqUnitName.isNotEmpty())
					? st.currentSeqUnitName : unitName;
				run.nextAction = seq->getAction();
				advanceSequentialRun(run);
				if (run.nextAction != nullptr || run.waitKind != ActiveSeqRun::WAIT_NONE)
					st.activeSeqRuns.push_back(run);
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "UNIT_STOP_SEQUENTIAL_SCRIPT")
		{
			if (sequenceOn())
			{
				if (const Object *obj = resolveUnit(actStr(a, 0)))
				{
					SequentialScript target;
					target.objectID = obj->getID();
					stopSequences(target);
				}
				return ActiveSeqRun::WAIT_NONE;
			}
			const std::string wantKey = normalizeScriptKey(actStr(a, 0));
			for (size_t i = st.activeSeqRuns.size(); i-- > 0;)
				if (normalizeScriptKey(st.activeSeqRuns[i].unitName) == wantKey)
					st.activeSeqRuns.erase(st.activeSeqRuns.begin() + static_cast<ptrdiff_t>(i));
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "TEAM_EXECUTE_SEQUENTIAL_SCRIPT")
		{
			Team *t = resolveTeam(actStr(a, 0));
			if (sequenceOn())
			{
				// 0x59A9C0
				const FoundScript found = findScoped(actStr(a, 1));
				if (t && found.script)
				{
					idleTeam(t);
					SequentialScript run;
					run.script = found.script;
					run.owner = found.owner;
					run.teamID = t->getID();
					appendSequence(run);
				}
				return ActiveSeqRun::WAIT_NONE;
			}
			Player *subOwner = nullptr;
			RA3Script *seq = findScriptByNameAllSides(actStr(a, 1), &subOwner);
			if (t && seq && seq->getAction() != nullptr)
			{
				ActiveSeqRun run;
				run.script = seq;
				run.sidePlayer = subOwner ? subOwner : st.currentSidePlayer;
				run.unitName = actStr(a, 0);
				run.team = t;
				run.nextAction = seq->getAction();
				advanceSequentialRun(run);
				if (run.nextAction != nullptr || run.waitKind != ActiveSeqRun::WAIT_NONE)
					st.activeSeqRuns.push_back(run);
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "TEAM_STOP_SEQUENTIAL_SCRIPT")
		{
			Team *t = resolveTeam(actStr(a, 0));
			if (sequenceOn())
			{
				if (t)
				{
					SequentialScript target;
					target.teamID = t->getID();
					stopSequences(target);
				}
				return ActiveSeqRun::WAIT_NONE;
			}
			const std::string wantKey = normalizeScriptKey(actStr(a, 0));
			for (size_t i = st.activeSeqRuns.size(); i-- > 0;)
			{
				if ((t && st.activeSeqRuns[i].team == t) || normalizeScriptKey(st.activeSeqRuns[i].unitName) == wantKey)
					st.activeSeqRuns.erase(st.activeSeqRuns.begin() + static_cast<ptrdiff_t>(i));
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sequenceOn() && (sym == "UNIT_IDLE_FOR_FRAMECOUNT" || sym == "UNIT_IDLE_FOR_SECONDS"))
		{
			// 0x590DE0
			Object *u = resolveUnit(actStr(a, 0));
			AIUpdateInterface *ai = u ? u->getAIUpdateInterface() : nullptr;
			if (ai)
			{
				ai->aiIdle(CMD_FROM_SCRIPT);
				SequentialScript target;
				target.objectID = u->getID();
				setSequenceTimer(target, sym == "UNIT_IDLE_FOR_SECONDS" ? actInt(a, 1, 0) * LOGICFRAMES_PER_SECOND : actInt(a, 1, 0));
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sequenceOn() && (sym == "TEAM_IDLE_FOR_FRAMECOUNT" || sym == "TEAM_IDLE_FOR_SECONDS"))
		{
			// 0x57BC30
			if (Team *t = resolveTeam(actStr(a, 0)))
			{
				idleTeam(t);
				SequentialScript target;
				target.teamID = t->getID();
				setSequenceTimer(target, sym == "TEAM_IDLE_FOR_SECONDS" ? actInt(a, 1, 0) * LOGICFRAMES_PER_SECOND : actInt(a, 1, 0));
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "UNIT_IDLE_FOR_FRAMECOUNT" || sym == "TEAM_IDLE_FOR_FRAMECOUNT")
		{
			const Int frames = std::max(0, actInt(a, 1, 0));
			if (sym == "UNIT_IDLE_FOR_FRAMECOUNT")
			{
				if (Object *u = resolveUnit(actStr(a, 0)))
					if (AIUpdateInterface *ai = u->getAIUpdateInterface())
						ai->aiIdle(CMD_FROM_SCRIPT);
			}
			else if (Team *t = resolveTeam(actStr(a, 0)))
			{
				for (DLINK_ITERATOR<Object> it = t->iterate_TeamMemberList(); !it.done(); it.advance())
					if (Object *m = it.cur())
						if (AIUpdateInterface *ai = m->getAIUpdateInterface())
							ai->aiIdle(CMD_FROM_SCRIPT);
			}
			if (outWaitGoal && frames > 0)
			{
				outWaitGoal->x = static_cast<Real>(frames);
				return ActiveSeqRun::WAIT_IDLE_FRAMES;
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "UNIT_IDLE_FOR_SECONDS" || sym == "TEAM_IDLE_FOR_SECONDS")
		{
			const Real sec = std::max(0.0f, actReal(a, 1, 0.0f));
			const Int frames = static_cast<Int>(std::ceil(sec * LOGICFRAMES_PER_SECOND));
			if (sym == "UNIT_IDLE_FOR_SECONDS")
			{
				if (Object *u = resolveUnit(actStr(a, 0)))
					if (AIUpdateInterface *ai = u->getAIUpdateInterface())
						ai->aiIdle(CMD_FROM_SCRIPT);
			}
			else if (Team *t = resolveTeam(actStr(a, 0)))
			{
				for (DLINK_ITERATOR<Object> it = t->iterate_TeamMemberList(); !it.done(); it.advance())
					if (Object *m = it.cur())
						if (AIUpdateInterface *ai = m->getAIUpdateInterface())
							ai->aiIdle(CMD_FROM_SCRIPT);
			}
			if (outWaitGoal && frames > 0)
			{
				outWaitGoal->x = static_cast<Real>(frames);
				return ActiveSeqRun::WAIT_IDLE_FRAMES;
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "INCREMENT_COUNTER")
		{
			// Parameter order in RA3 .map: p0 = INT delta, p1 = COUNTER name
			const Int delta = actInt(a, 0, 1);
			st.counters[variableKey(actStr(a, 1))].value += delta;
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "DECREMENT_COUNTER")
		{
			// Parameter order in RA3 .map: p0 = INT delta, p1 = COUNTER name
			const Int delta = actInt(a, 0, 1);
			st.counters[variableKey(actStr(a, 1))].value -= delta;
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "SET_COUNTER_TO_COUNTER")
		{
			const Int value = counterValue(actStr(a, 1));
			st.counters[variableKey(actStr(a, 0))].value = value;
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "COUNTER_MATH_VALUE")
		{
			const Int op = actInt(a, 1, 0);
			const Int val = actInt(a, 2, 0);
			Int &dstVal = st.counters[variableKey(actStr(a, 0))].value;
			switch (op)
			{
				case 0: dstVal += val; break;
				case 1: dstVal -= val; break;
				case 2: dstVal *= val; break;
				case 3: if (val != 0) dstVal /= val; break;
				case 4: dstVal = val; break;
				default: dstVal += val; break;
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "SET_RANDOM_COUNTER")
		{
			ScriptCounter &counter = st.counters[variableKey(actStr(a, 0))];
			counter.value = randomBetween(actInt(a, 1, 0), actInt(a, 2, 0));
			counter.seconds = FALSE;
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "SET_RANDOM_TIMER")
		{
			startTimer(actStr(a, 0), randomBetween(actInt(a, 1, 0), actInt(a, 2, 0)), FALSE);
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "SET_RANDOM_MSEC_TIMER")
		{
			// 0x58B390: a whole number of seconds
			const Int lo = static_cast<Int>(actReal(a, 1, 0.0f));
			const Int hi = static_cast<Int>(actReal(a, 2, 0.0f));
			if (scopeOn())
				startTimer(actStr(a, 0), secondsToFrames(static_cast<Real>(randomBetween(lo, hi))), TRUE);
			else
				startTimer(actStr(a, 0), randomBetween(secondsToFrames(actReal(a, 1, 0.0f)), secondsToFrames(actReal(a, 2, 0.0f))), TRUE);
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "STOP_TIMER")
		{
			st.counters[timerKey(actStr(a, 0))].running = FALSE;		// 0x58B510
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "RESTART_TIMER")
		{
			// 0x58B540: goes on with what was left of it
			ScriptCounter &counter = st.counters[timerKey(actStr(a, 0))];
			if (!scopeOn())
				counter.value = counter.duration;
			if (counter.value > 0 || !scopeOn())
				counter.running = TRUE;
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "SUB_FROM_MSEC_TIMER")
		{
			// Parameter order in RA3 .map: p0 = REAL seconds, p1 = COUNTER timer
			st.counters[timerKey(actStr(a, 1))].value += secondsToFrames(-actReal(a, 0, 0.0f));		// 0x58B580
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "SET_UNIT_HEALTH_PERCENTAGE_TO_COUNTER")
		{
			// IDA 0x5927A0: 0 if dead/<=0, else max(1, (Int)(curHp / maxHp * 100.0f))
			Object *u = resolveUnit(actStr(a, 0));
			const std::string cKey = variableKey(actStr(a, 1));
			Int pct = 0;
			if (u && !u->isEffectivelyDead() && u->getBodyModule())
			{
				const Real maxHp = u->getBodyModule()->getMaxHealth();
				const Real curHp = u->getBodyModule()->getHealth();
				if (maxHp > 0.0f && curHp > 0.0f)
					pct = std::max(1, static_cast<Int>((curHp / maxHp) * 100.0f));
			}
			st.counters[cKey].value = pct;
			return ActiveSeqRun::WAIT_NONE;
		}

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

		if (sym == "SET_PLAYER_OWNERSHIP_OF_TYPE_COUNTER" || sym == "SET_PLAYER_OWNERSHIP_OF_TYPE_COUNTER_INCLUDE_DEAD")
		{
			const AsciiString &typeOrList = actStr(a, 0);
			Player *p = resolvePlayer(actStr(a, 1));
			const std::string cKey = variableKey(actStr(a, 2));
			const bool includeDead = (sym == "SET_PLAYER_OWNERSHIP_OF_TYPE_COUNTER_INCLUDE_DEAD");
			Int count = 0;
			if (p && typeOrList.isNotEmpty() && TheGameLogic)
			{
				for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
				{
					if (obj->getControllingPlayer() != p)
						continue;
					if (!includeDead && obj->isEffectivelyDead())
						continue;
					if (objectMatchesTypeOrList(obj, typeOrList))
						++count;
				}
				if (includeDead)
				{
					auto kIt = st.lostObjectTypes.find(p->getPlayerIndex());
					auto bIt = st.builtCountsByPlayer.find(p->getPlayerIndex());
					if (bIt != st.builtCountsByPlayer.end() && kIt != st.lostObjectTypes.end())
					{
						Int builtTotal = 0;
						if (typeOrList.startsWithNoCase("_OBJECT LIST_"))
						{
							auto lIt = st.objectLists.find(toLowerStr(typeOrList.str()));
							if (lIt != st.objectLists.end())
								for (const std::string &entry : lIt->second)
								{
									auto bc = bIt->second.find(entry);
									if (bc != bIt->second.end())
										builtTotal += bc->second;
								}
						}
						else
						{
							auto bc = bIt->second.find(RA3Tutorial::normalizeName(typeOrList.str()));
							if (bc != bIt->second.end())
								builtTotal = bc->second;
						}
						if (builtTotal > count)
							count = builtTotal;
					}
				}
			}
			st.counters[cKey].value = count;
			return ActiveSeqRun::WAIT_NONE;
		}

		// --- 7B. Mission HotSpots, Objectives & HUD Displays ---
		if (sym == "SET_MISSION_HOT_SPOT_ACTIVENESS")
		{
			RA3Tutorial::setHotSpotActiveness(actStr(a, 0).str(), actBool(a, 1) != FALSE);
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "LINK_MISSION_HOT_SPOT_TO_OBJECT")
		{
			if (actBool(a, 2, TRUE))
			{
				if (Object *u = resolveUnit(actStr(a, 1)))
					RA3Tutorial::linkHotSpotObject(actStr(a, 0).str(), u->getID());
			}
			else
			{
				RA3Tutorial::unlinkHotSpot(actStr(a, 0).str());
			}
			return ActiveSeqRun::WAIT_NONE;
		}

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

		if (sym == "MARK_MISSION_OBJECTIVE_COMPLETED")
		{
			const bool emitPopup = TheGameLogic && TheGameLogic->getFrame() > 3;
			RA3Tutorial::setObjectiveStatus(actStr(a, 0).str(), RA3Tutorial::OBJECTIVE_COMPLETED, emitPopup);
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

		if (sym == "LINK_MISSION_OBJECTIVE_TO_WAYPOINT_WITH_CATEGORY")
		{
			// IDA 0x56EE30: p0=objectiveId, p1=waypoint, p2=shouldLink, p3=categoryStr
			const AsciiString &objId = actStr(a, 0);
			if (!actBool(a, 2, TRUE))
			{
				RA3Tutorial::unlinkObjective(objId.str());
			}
			else if (TheTerrainLogic)
			{
				if (actStr(a, 3).isNotEmpty())
					RA3Tutorial::setObjectiveCategory(objId.str(), actStr(a, 3).str());
				if (Waypoint *wp = TheTerrainLogic->getWaypointByName(actStr(a, 1)))
					RA3Tutorial::linkObjectivePosition(objId.str(), *wp->getLocation());
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "LINK_MISSION_OBJECTIVE_TO_OBJECT_WITH_CATEGORY")
		{
			// IDA 0x592570: p0=objectiveId, p1=unit, p2=shouldLink, p3=categoryStr
			const AsciiString &objId = actStr(a, 0);
			if (!actBool(a, 2, TRUE))
			{
				RA3Tutorial::unlinkObjective(objId.str());
			}
			else
			{
				if (actStr(a, 3).isNotEmpty())
					RA3Tutorial::setObjectiveCategory(objId.str(), actStr(a, 3).str());
				if (Object *u = resolveUnit(actStr(a, 1)))
					RA3Tutorial::linkObjectiveObject(objId.str(), u->getID());
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "DISPLAY_COUNTDOWN_TIMER")
		{
			RA3Tutorial::showCountdownTimer(actStr(a, 0).str(), actStr(a, 1).str());
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "HIDE_COUNTDOWN_TIMER")
		{
			RA3Tutorial::hideCountdownTimer(actStr(a, 0).str());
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

		if (sym == "DISPLAY_COUNTER")
		{
			RA3Tutorial::showCounter(actStr(a, 0).str(), actStr(a, 1).str());
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "HIDE_COUNTER")
		{
			RA3Tutorial::hideCounter(actStr(a, 0).str());
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "SHOW_MILITARY_CAPTION")
		{
			RA3Tutorial::showMilitaryCaption(actStr(a, 0).str(), actReal(a, 1, 5.0f));
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "FREEZE_TIME" || sym == "UNFREEZE_TIME")
		{
			// Note: Zero Hour's ScriptEngine::doFreezeTime() halts GameLogic::m_frame altogether, which deadlocks RA3 sequential
			// script waits and frame-based countdown timers before UNFREEZE_TIME can ever be reached (e.g. Tutorial Lesson 1 & campaign
			// talking-head intros). Keep m_frame advancing cleanly while cinematic input-disable/letterbox actions gate player control.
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
		if (sym == "CREATE_REINFORCEMENT_TEAM")
		{
			if (TheTerrainLogic)
				if (Waypoint *wp = TheTerrainLogic->getWaypointByName(actStr(a, 1)))
					spawnReinforcementTeamAt(actStr(a, 0), *wp->getLocation());
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "CREATE_REINFORCEMENT_TEAM_AT_UNIT_POSITION")
		{
			if (opsOn())
			{
				if (const Object *at = unitOrRemains(actStr(a, 1)))
					spawnReinforcementTeamAt(actStr(a, 0), *at->getPosition(), at->isKindOf(KINDOF_STRUCTURE));
			}
			else if (Object *u = resolveUnit(actStr(a, 1)))
				spawnReinforcementTeamAt(actStr(a, 0), effectiveObjectPosition(u));
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "CREATE_NAMED_ON_TEAM_AT_WAYPOINT")
		{
			if (TheTerrainLogic)
				if (Waypoint *wp = TheTerrainLogic->getWaypointByName(actStr(a, 3)))
					spawnObjectOnTeam(actStr(a, 0), actStr(a, 1), actStr(a, 2), *wp->getLocation(), 0.0f);
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "CREATE_NAMED_ON_TEAM_AT_WAYPOINT_WITH_ORIENTATION")
		{
			if (TheTerrainLogic)
				if (Waypoint *wp = TheTerrainLogic->getWaypointByName(actStr(a, 3)))
					spawnObjectOnTeam(actStr(a, 0), actStr(a, 1), actStr(a, 2), *wp->getLocation(), actReal(a, 4, 0.0f));
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "CREATE_UNNAMED_ON_TEAM_AT_WAYPOINT")
		{
			if (TheTerrainLogic)
				if (Waypoint *wp = TheTerrainLogic->getWaypointByName(actStr(a, 2)))
					spawnObjectOnTeam(AsciiString::TheEmptyString, actStr(a, 0), actStr(a, 1), *wp->getLocation(), 0.0f);
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "UNIT_SPAWN_NAMED_OBJECT_ON_TEAM_AT_NAMED_OBJECT_LOCATION")
		{
			if (Object *atObj = resolveUnit(actStr(a, 3)))
				spawnObjectOnTeam(actStr(a, 0), actStr(a, 1), actStr(a, 2), effectiveObjectPosition(atObj), atObj->getOrientation());
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "SET_REF_TO_NEREST_TEAM_OF_UNNAMED_TYPE_OWNED_BY_PLAYER")
		{
			const AsciiString &typeOrList = actStr(a, 0);
			Player *owner = resolvePlayer(actStr(a, 1));
			Team *nearTeam = resolveTeam(actStr(a, 2));
			const AsciiString &refName = actStr(a, 3);
			if (owner && refName.isNotEmpty() && TheGameLogic)
			{
				Coord3D anchor = {0.0f, 0.0f, 0.0f};
				const bool hasAnchor = computeTeamCentroid(nearTeam, anchor);
				Object *best = nullptr;
				Real bestD2 = 1.0e30f;
				for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
				{
					if (!obj || obj->isEffectivelyDead() || obj->getControllingPlayer() != owner)
						continue;
					if (obj->getName().isNotEmpty())
						continue;
					if (!objectMatchesTypeOrList(obj, typeOrList))
						continue;
					if (!hasAnchor)
					{
						best = obj;
						break;
					}
					const Real dx = obj->getPosition()->x - anchor.x;
					const Real dy = obj->getPosition()->y - anchor.y;
					const Real d2 = dx * dx + dy * dy;
					if (d2 < bestD2)
					{
						bestD2 = d2;
						best = obj;
					}
				}
				if (!best)
					best = findNearestMatchingObject(hasAnchor ? &anchor : nullptr, typeOrList, owner);
				if (best)
				{
					st.unitRefs[normalizeScriptKey(refName)] = best->getID();
					if (best->getName().isEmpty())
						transferObjectName(refName, best);
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "TEAM_SET_PLAYERS_NEAREST_UNIT_OF_TYPE_TO_REFERENCE")
		{
			const AsciiString &typeOrList = actStr(a, 0);
			Team *nearTeam = resolveTeam(actStr(a, 1));
			const AsciiString &refName = actStr(a, 2);
			Player *owner = (nearTeam && nearTeam->getControllingPlayer()) ? nearTeam->getControllingPlayer() : st.currentSidePlayer;
			if (refName.isNotEmpty())
			{
				Coord3D anchor = {0.0f, 0.0f, 0.0f};
				const bool hasAnchor = computeTeamCentroid(nearTeam, anchor);
				if (Object *best = findNearestMatchingObject(hasAnchor ? &anchor : nullptr, typeOrList, owner))
				{
					st.unitRefs[normalizeScriptKey(refName)] = best->getID();
					if (best->getName().isEmpty())
						transferObjectName(refName, best);
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "NAMED_SET_MAX_HEALTH")
		{
			// IDA 0x585B60: p0=unit, p1=maxHealthInt, p2=healToFullBool
			if (Object *u = resolveUnit(actStr(a, 0)))
			{
				if (BodyModuleInterface *body = u->getBodyModule())
				{
					const Real newMax = std::max(1.0f, actReal(a, 1, 100.0f));
					const Bool healFull = actBool(a, 2, TRUE);
					body->setMaxHealth(newMax, healFull ? FULLY_HEAL : PRESERVE_RATIO);
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "TEAM_SET_HEALTH")
		{
			if (Team *t = resolveTeam(actStr(a, 0)))
			{
				const Real pct = std::max(0.0f, std::min(100.0f, actReal(a, 1, 100.0f)));
				for (DLINK_ITERATOR<Object> it = t->iterate_TeamMemberList(); !it.done(); it.advance())
				{
					Object *m = it.cur();
					if (m && !m->isEffectivelyDead())
						if (BodyModuleInterface *body = m->getBodyModule())
							body->internalChangeHealth(std::max(1.0f, body->getMaxHealth() * (pct / 100.0f)) - body->getHealth());
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "NAMED_DAMAGE")
		{
			if (Object *u = resolveUnit(actStr(a, 0)))
			{
				DamageInfo di;
				di.in.m_damageType = DAMAGE_UNRESISTABLE;
				di.in.m_deathType = DEATH_NORMAL;
				di.in.m_sourceID = INVALID_ID;
				di.in.m_amount = std::max(0.0f, actReal(a, 1, 0.0f));
				u->attemptDamage(&di);
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "DAMAGE_MEMBERS_OF_TEAM")
		{
			if (Team *t = resolveTeam(actStr(a, 0)))
			{
				const Real dmg = std::max(0.0f, actReal(a, 1, 0.0f));
				std::vector<Object *> members;
				for (DLINK_ITERATOR<Object> it = t->iterate_TeamMemberList(); !it.done(); it.advance())
					if (Object *m = it.cur())
						members.push_back(m);
				for (Object *m : members)
				{
					if (m && !m->isEffectivelyDead())
					{
						DamageInfo di;
						di.in.m_damageType = DAMAGE_UNRESISTABLE;
						di.in.m_deathType = DEATH_NORMAL;
						di.in.m_sourceID = INVALID_ID;
						di.in.m_amount = dmg;
						m->attemptDamage(&di);
					}
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "TEAM_KILL")
		{
			if (Team *t = resolveTeam(actStr(a, 0)))
			{
				std::vector<Object *> members;
				for (DLINK_ITERATOR<Object> it = t->iterate_TeamMemberList(); !it.done(); it.advance())
					if (Object *m = it.cur())
						members.push_back(m);
				for (Object *m : members)
				{
					if (m && !m->isEffectivelyDead())
					{
						if (BodyModuleInterface *body = m->getBodyModule())
							body->setIndestructible(FALSE);
						m->kill();
					}
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "UNIT_KILL_ALL_IN_AREA")
		{
			Player *p = resolvePlayer(actStr(a, 0));
			PolygonTrigger *trig = resolveTriggerArea(actStr(a, 1));
			if (trig && TheGameLogic)
			{
				std::vector<Object *> victims;
				for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
				{
					if (!obj || obj->isEffectivelyDead() || obj->isKindOf(KINDOF_INERT))
						continue;
					if (p && obj->getControllingPlayer() != p)
						continue;
					if (p && obj->getID() == RA3Player::of(p)->getRA3SpellBook())
						continue;
					if (isPointInsideTrigger(effectiveObjectPosition(obj), trig))
						victims.push_back(obj);
				}
				for (Object *v : victims)
				{
					if (BodyModuleInterface *body = v->getBodyModule())
						body->setIndestructible(FALSE);
					v->kill();
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "PLAYER_KILL")
		{
			if (Player *p = resolvePlayer(actStr(a, 0)))
				p->killPlayer();
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "SELL_OBJECT")
		{
			if (Object *u = resolveUnit(actStr(a, 0)))
				if (TheBuildAssistant)
					TheBuildAssistant->sellObject(u);
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "PLAYER_SELL_EVERYTHING")
		{
			Player *p = resolvePlayer(actStr(a, 0));
			if (p && TheBuildAssistant && TheGameLogic)
			{
				std::vector<Object *> structures;
				for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
					if (obj && !obj->isEffectivelyDead() && obj->getControllingPlayer() == p && obj->isKindOf(KINDOF_STRUCTURE))
						structures.push_back(obj);
				for (Object *s : structures)
					TheBuildAssistant->sellObject(s);
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "NAMED_SET_DISABLED")
		{
			if (Object *u = resolveUnit(actStr(a, 0)))
			{
				const AsciiString &dtypeStr = actStr(a, 1);
				const Bool on = actBool(a, 2);
				DisabledType dt = DISABLED_SCRIPT_DISABLED;
				if (dtypeStr.compareNoCase("EMP") == 0)
					dt = DISABLED_EMP;
				else if (dtypeStr.compareNoCase("HACKED") == 0)
					dt = DISABLED_HACKED;
				else if (dtypeStr.compareNoCase("HELD") == 0)
					dt = DISABLED_HELD;
				else if (dtypeStr.compareNoCase("PARALYZED") == 0 || dtypeStr.compareNoCase("TEMPORARILY_BUSY") == 0)
					dt = DISABLED_PARALYZED;
				else if (dtypeStr.compareNoCase("UNMANNED") == 0)
					dt = DISABLED_UNMANNED;
				else if (dtypeStr.compareNoCase("UNDERPOWERED") == 0)
					dt = DISABLED_SCRIPT_UNDERPOWERED;
				if (on)
					u->setDisabled(dt);
				else
					u->clearDisabled(dt);
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "NAMED_REMOVE_UPGRADE")
		{
			const RA3UpgradeTemplate *ut = resolveUpgradeTemplate(actStr(a, 0).str());
			Object *u = resolveUnit(actStr(a, 1));
			if (!ut && !u)
			{
				ut = resolveUpgradeTemplate(actStr(a, 1).str());
				u = resolveUnit(actStr(a, 0));
			}
			if (ut && u)
				RA3ObjectExtension::removeUpgrade(u, ut);
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "TEAM_UPGRADE")
		{
			Team *t = resolveTeam(actStr(a, 0));
			const RA3UpgradeTemplate *ut = resolveUpgradeTemplate(actStr(a, 1).str());
			if (t && ut)
			{
				for (DLINK_ITERATOR<Object> it = t->iterate_TeamMemberList(); !it.done(); it.advance())
					if (Object *m = it.cur())
						if (!m->isEffectivelyDead())
							RA3ObjectExtension::giveUpgrade(m, ut);
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "GIVE_PLAYER_UPGRADE")
		{
			Player *p = resolvePlayer(actStr(a, 0));
			const RA3UpgradeTemplate *ut = resolveUpgradeTemplate(actStr(a, 1).str());
			if (p && ut)
				RA3Player::of(p)->addRA3Upgrade(ut, RA3_UPGRADE_STATUS_COMPLETE);
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "UNIT_GIVE_EXPERIENCE_POINTS")
		{
			if (Object *u = resolveUnit(actStr(a, 0)))
			{
				if (RA3ExperienceTracker *ra3Xp = RA3ObjectExtension::experienceTracker(u))
					ra3Xp->addExperiencePoints(actInt(a, 1, 0), FALSE);
				else if (ExperienceTracker *xp = u->getExperienceTracker())
					xp->addExperiencePoints(actInt(a, 1, 0), FALSE);
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "TEAM_SET_EXPERIENCE_POINTS")
		{
			if (Team *t = resolveTeam(actStr(a, 0)))
			{
				const Int pts = actInt(a, 1, 0);
				for (DLINK_ITERATOR<Object> it = t->iterate_TeamMemberList(); !it.done(); it.advance())
					if (Object *m = it.cur())
						if (!m->isEffectivelyDead())
						{
							if (RA3ExperienceTracker *ra3Xp = RA3ObjectExtension::experienceTracker(m))
								ra3Xp->setExperienceAndLevel(pts, FALSE);
							else if (m->getExperienceTracker())
								m->getExperienceTracker()->setExperienceAndLevel(pts, FALSE);
						}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "UNIT_SET_MODELCONDITION")
		{
			if (Object *u = resolveUnit(actStr(a, 0)))
			{
				const AsciiString &s = actStr(a, 1);
				if (s.isNotEmpty())
				{
					applyModelConditionToObject(u, s, 0.0f, actBool(a, 2));
				}
				else
				{
					const Int bit = actInt(a, 1, -1);
					if (bit >= 0 && bit < ModelConditionFlags::NumBits)
					{
						if (actBool(a, 2))
							u->setModelConditionState(static_cast<ModelConditionFlagType>(bit));
						else
							u->clearModelConditionState(static_cast<ModelConditionFlagType>(bit));
					}
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "TEAM_SET_MODELCONDITION")
		{
			if (Team *t = resolveTeam(actStr(a, 0)))
			{
				const AsciiString &s = actStr(a, 1);
				const Int bit = actInt(a, 1, -1);
				const Bool on = actBool(a, 2);
				for (DLINK_ITERATOR<Object> it = t->iterate_TeamMemberList(); !it.done(); it.advance())
				{
					Object *m = it.cur();
					if (!m || m->isEffectivelyDead())
						continue;
					if (s.isNotEmpty())
						applyModelConditionToObject(m, s, 0.0f, on);
					else if (bit >= 0 && bit < ModelConditionFlags::NumBits)
					{
						if (on)
							m->setModelConditionState(static_cast<ModelConditionFlagType>(bit));
						else
							m->clearModelConditionState(static_cast<ModelConditionFlagType>(bit));
					}
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "UNIT_SET_MODELCONDITION_FOR_DURATION")
		{
			applyModelConditionToObject(resolveUnit(actStr(a, 0)), actStr(a, 1), actReal(a, 2, 1.0f), TRUE);
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "TEAM_SET_MODELCONDITION_FOR_DURATION")
		{
			if (Team *t = resolveTeam(actStr(a, 0)))
			{
				const AsciiString &condStr = actStr(a, 1);
				const Real dur = actReal(a, 2, 1.0f);
				for (DLINK_ITERATOR<Object> it = t->iterate_TeamMemberList(); !it.done(); it.advance())
					applyModelConditionToObject(it.cur(), condStr, dur, TRUE);
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "NAMED_FLASH_WHITE")
		{
			if (Object *u = resolveUnit(actStr(a, 0)))
			{
				const Int sec = actInt(a, 1, 0);
				if (sec > 0)
				{
					st.scriptFlashUntil[u->getID()] = now + static_cast<UnsignedInt>(sec * LOGICFRAMES_PER_SECOND);
					if (Drawable *d = u->getDrawable())
						d->flashAsSelected();
				}
				else
				{
					st.scriptFlashUntil.erase(u->getID());
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "NAMED_CUSTOM_COLOR")
		{
			if (Object *u = resolveUnit(actStr(a, 0)))
			{
				if (Drawable *d = u->getDrawable())
					d->setIndicatorColor(static_cast<Color>(actInt(a, 1, 0)));
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "UNIT_ENABLE_HOUSE_COLOR")
		{
			if (Object *u = resolveUnit(actStr(a, 0)))
				refreshObjectTeamAppearance(u);
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "TEAM_ENABLE_HOUSE_COLOR")
		{
			if (Team *t = resolveTeam(actStr(a, 0)))
				for (DLINK_ITERATOR<Object> it = t->iterate_TeamMemberList(); !it.done(); it.advance())
					refreshObjectTeamAppearance(it.cur());
			return ActiveSeqRun::WAIT_NONE;
		}

		// --- 7D. Movement, Attack, Guard, Hunt, Garrison, Teleport & Abilities ---
		if (sym == "ATTACK_MOVE_NAMED_UNIT_TO")
		{
			Object *u = resolveUnit(actStr(a, 0));
			Waypoint *wp = TheTerrainLogic ? TheTerrainLogic->getWaypointByName(actStr(a, 1)) : nullptr;
			if (u && wp)
			{
				if (AIUpdateInterface *ai = u->getAIUpdateInterface())
				{
					leaveForOwnOrder(u, TRUE);		// 0x58D700
					ai->aiAttackMoveToPosition(wp->getLocation(), NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
					if (outWaitGoal)
					{
						*outWaitGoal = *wp->getLocation();
						return ActiveSeqRun::WAIT_MOVE_FINISH;
					}
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "NAMED_ATTACK_FOLLOW_WAYPOINTS")
		{
			Object *u = resolveUnit(actStr(a, 0));
			const AsciiString &pathLabel = actStr(a, 1);
			if (u && pathLabel.isNotEmpty() && TheTerrainLogic)
			{
				Waypoint *wp = TheTerrainLogic->getClosestWaypointOnPath(u->getPosition(), pathLabel);
				if (!wp)
					wp = findFinalWaypointOfPath(pathLabel, u->getPosition());
				if (wp)
				{
					if (AIUpdateInterface *ai = u->getAIUpdateInterface())
					{
						ai->aiFollowWaypointPath(wp, CMD_FROM_SCRIPT);
						if (Waypoint *endWp = findFinalWaypointOfPath(pathLabel, u->getPosition()))
						{
							const std::pair<ObjectID, std::string> pKey(u->getID(), toLowerStr(pathLabel.str()));
							st.completedPaths.erase(pKey);
							st.activePaths[pKey] = ActiveWaypointFollow{*endWp->getLocation(), now};
							if (outWaitGoal)
							{
								*outWaitGoal = *endWp->getLocation();
								return ActiveSeqRun::WAIT_WAYPOINT_PATH;
							}
						}
					}
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "TEAM_ATTACK_MOVE_FOLLOW_WAYPOINTS" || sym == "TEAM_FOLLOW_WAYPOINTS_EXACT" || sym == "TEAM_FOLLOW_WAYPOINTS_STARTING_AT_WAYPOINT")
		{
			Team *t = resolveTeam(actStr(a, 0));
			const AsciiString &pathLabel = actStr(a, 1);
			const Bool asTeam = actBool(a, 2, FALSE);
			const Bool exact = (sym == "TEAM_FOLLOW_WAYPOINTS_EXACT") ? TRUE : actBool(a, 3, FALSE);
			Waypoint *explicitStart = (sym == "TEAM_FOLLOW_WAYPOINTS_STARTING_AT_WAYPOINT" && TheTerrainLogic)
				? TheTerrainLogic->getWaypointByName(actStr(a, 4)) : nullptr;
			if (t && pathLabel.isNotEmpty() && TheTerrainLogic)
			{
				for (DLINK_ITERATOR<Object> it = t->iterate_TeamMemberList(); !it.done(); it.advance())
				{
					Object *m = it.cur();
					AIUpdateInterface *ai = m ? m->getAIUpdateInterface() : nullptr;
					if (!ai)
						continue;
					Waypoint *wp = explicitStart ? explicitStart : TheTerrainLogic->getClosestWaypointOnPath(m->getPosition(), pathLabel);
					if (!wp)
						wp = findFinalWaypointOfPath(pathLabel, m->getPosition());
					if (!wp)
						continue;
					if (exact)
					{
						if (asTeam)
							ai->aiFollowWaypointPathExactAsTeam(wp, CMD_FROM_SCRIPT);
						else
							ai->aiFollowWaypointPathExact(wp, CMD_FROM_SCRIPT);
					}
					else
					{
						if (asTeam)
							ai->aiFollowWaypointPathAsTeam(wp, CMD_FROM_SCRIPT);
						else
							ai->aiFollowWaypointPath(wp, CMD_FROM_SCRIPT);
					}
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "TEAM_MOVE_TO_NEAREST_OBJECT_OF_TYPE" || sym == "TEAM_ATTACK_MOVE_TOWARDS_NEAREST_OBJECT_TYPE"
		    || sym == "ATTACK_MOVE_TEAM_TO_NEAREST_OBJECT_OF_TYPE_OF_PLAYER")
		{
			Team *t = resolveTeam(actStr(a, 0));
			const AsciiString &typeOrList = actStr(a, 1);
			Player *onlyOwner = (sym == "ATTACK_MOVE_TEAM_TO_NEAREST_OBJECT_OF_TYPE_OF_PLAYER") ? resolvePlayer(actStr(a, 2)) : nullptr;
			if (t && typeOrList.isNotEmpty())
			{
				Coord3D center = {0.0f, 0.0f, 0.0f};
				const bool hasCenter = computeTeamCentroid(t, center);
				if (Object *target = findNearestMatchingObject(hasCenter ? &center : nullptr, typeOrList, onlyOwner))
				{
					const Coord3D dst = effectiveObjectPosition(target);
					for (DLINK_ITERATOR<Object> it = t->iterate_TeamMemberList(); !it.done(); it.advance())
					{
						Object *m = it.cur();
						if (AIUpdateInterface *ai = m ? m->getAIUpdateInterface() : nullptr)
						{
							if (sym == "TEAM_MOVE_TO_NEAREST_OBJECT_OF_TYPE")
								ai->aiMoveToPosition(&dst, CMD_FROM_SCRIPT);
							else
								ai->aiAttackMoveToPosition(&dst, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
						}
					}
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "NAMED_HUNT")
		{
			if (Object *u = resolveUnit(actStr(a, 0)))
				if (AIUpdateInterface *ai = u->getAIUpdateInterface())
					ai->aiHunt(CMD_FROM_SCRIPT);
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "TEAM_HUNT")
		{
			if (Team *t = resolveTeam(actStr(a, 0)))
				for (DLINK_ITERATOR<Object> it = t->iterate_TeamMemberList(); !it.done(); it.advance())
					if (Object *m = it.cur())
						if (AIUpdateInterface *ai = m->getAIUpdateInterface())
							ai->aiHunt(CMD_FROM_SCRIPT);
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "NAMED_ATTACK_AREA")
		{
			Object *u = resolveUnit(actStr(a, 0));
			PolygonTrigger *trig = resolveTriggerArea(actStr(a, 1));
			if (u && trig)
				if (AIUpdateInterface *ai = u->getAIUpdateInterface())
				{
					leaveForOwnOrder(u, FALSE);		// 0x58E600
					ai->aiAttackArea(trig, CMD_FROM_SCRIPT);
				}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "UNIT_GUARD_AREA")
		{
			Object *u = resolveUnit(actStr(a, 0));
			PolygonTrigger *trig = resolveTriggerArea(actStr(a, 1));
			if (u && trig)
				if (AIUpdateInterface *ai = u->getAIUpdateInterface())
					ai->aiGuardArea(trig, GUARDMODE_NORMAL, CMD_FROM_SCRIPT);
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "TEAM_GUARD_AREA")
		{
			Team *t = resolveTeam(actStr(a, 0));
			PolygonTrigger *trig = resolveTriggerArea(actStr(a, 1));
			if (t && trig)
				for (DLINK_ITERATOR<Object> it = t->iterate_TeamMemberList(); !it.done(); it.advance())
					if (Object *m = it.cur())
						if (AIUpdateInterface *ai = m->getAIUpdateInterface())
							ai->aiGuardArea(trig, GUARDMODE_NORMAL, CMD_FROM_SCRIPT);
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "TEAM_GUARD_AREA_FROM_POSITION")
		{
			Team *t = resolveTeam(actStr(a, 0));
			PolygonTrigger *trig = resolveTriggerArea(actStr(a, 1));
			Waypoint *wp = TheTerrainLogic ? TheTerrainLogic->getWaypointByName(actStr(a, 2)) : nullptr;
			if (t)
			{
				for (DLINK_ITERATOR<Object> it = t->iterate_TeamMemberList(); !it.done(); it.advance())
				{
					Object *m = it.cur();
					AIUpdateInterface *ai = m ? m->getAIUpdateInterface() : nullptr;
					if (!ai)
						continue;
					if (wp)
						ai->aiGuardPosition(wp->getLocation(), GUARDMODE_NORMAL, CMD_FROM_SCRIPT);
					else if (trig)
						ai->aiGuardArea(trig, GUARDMODE_NORMAL, CMD_FROM_SCRIPT);
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "TEAM_GUARD_OBJECT")
		{
			Team *t = resolveTeam(actStr(a, 0));
			Object *target = resolveUnit(actStr(a, 1));
			if (t && target)
				for (DLINK_ITERATOR<Object> it = t->iterate_TeamMemberList(); !it.done(); it.advance())
					if (Object *m = it.cur())
						if (AIUpdateInterface *ai = m->getAIUpdateInterface())
							ai->aiGuardObject(target, GUARDMODE_NORMAL, CMD_FROM_SCRIPT);
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "TEAM_GUARD_FOR_SECONDS")
		{
			if (opsOn())
				teamIdle(a);		// 0x57BC30: there is no guarding in it
			else if (Team *t = resolveTeam(actStr(a, 0)))
			{
				for (DLINK_ITERATOR<Object> it = t->iterate_TeamMemberList(); !it.done(); it.advance())
					if (Object *m = it.cur())
						if (AIUpdateInterface *ai = m->getAIUpdateInterface())
							ai->aiGuardPosition(m->getPosition(), GUARDMODE_NORMAL, CMD_FROM_SCRIPT);
			}
			const Int frames = static_cast<Int>(std::ceil(std::max(0.0f, actReal(a, 1, 0.0f)) * LOGICFRAMES_PER_SECOND));
			if (outWaitGoal && frames > 0)
			{
				outWaitGoal->x = static_cast<Real>(frames);
				return ActiveSeqRun::WAIT_IDLE_FRAMES;
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "TEAM_TELEPORT_TO_WAYPOINT")
		{
			Team *t = resolveTeam(actStr(a, 0));
			Waypoint *wp = TheTerrainLogic ? TheTerrainLogic->getWaypointByName(actStr(a, 1)) : nullptr;
			if (t && wp)
			{
				Int idx = 0;
				for (DLINK_ITERATOR<Object> it = t->iterate_TeamMemberList(); !it.done(); it.advance())
				{
					Object *m = it.cur();
					if (!m || m->isEffectivelyDead())
						continue;
					if (Object *container = m->getContainedBy())
						if (ContainModuleInterface *cm = container->getContain())
							cm->removeFromContain(m, TRUE);
					Coord3D pos = *wp->getLocation();
					pos.x += static_cast<Real>(idx % 4) * 20.0f;
					pos.y += static_cast<Real>(idx / 4) * 20.0f;
					if (TheTerrainLogic)
						pos.z = TheTerrainLogic->getGroundHeight(pos.x, pos.y);
					if (AIUpdateInterface *ai = m->getAIUpdateInterface())
						ai->aiIdle(CMD_FROM_SCRIPT);
					m->setPosition(&pos);
					++idx;
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "TEAM_MERGE_INTO_TEAM")
		{
			Team *src = resolveTeam(actStr(a, 0));
			Team *dst = resolveTeam(actStr(a, 1));
			if (src && dst && src != dst)
			{
				std::vector<Object *> members;
				for (DLINK_ITERATOR<Object> it = src->iterate_TeamMemberList(); !it.done(); it.advance())
					if (Object *m = it.cur())
						members.push_back(m);
				for (Object *m : members)
					transferObjectTeamPreservingScriptMove(m, dst);
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "TEAM_GARRISON_TEAM_INSTANTLY")
		{
			Team *passengers = resolveTeam(actStr(a, 0));
			Team *containers = resolveTeam(actStr(a, 1));
			if (passengers && containers)
			{
				std::vector<Object *> pList, cList;
				for (DLINK_ITERATOR<Object> it = passengers->iterate_TeamMemberList(); !it.done(); it.advance())
					if (Object *m = it.cur())
						if (!m->isEffectivelyDead())
							pList.push_back(m);
				for (DLINK_ITERATOR<Object> it = containers->iterate_TeamMemberList(); !it.done(); it.advance())
					if (Object *c = it.cur())
						if (!c->isEffectivelyDead() && c->getContain())
							cList.push_back(c);
				size_t cIdx = 0;
				for (Object *pObj : pList)
				{
					while (cIdx < cList.size())
					{
						ContainModuleInterface *cm = cList[cIdx]->getContain();
						if (cm && cm->getContainCount() < cm->getContainMax())
						{
							instantContainObject(pObj, cList[cIdx]);
							break;
						}
						++cIdx;
					}
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "TEAM_ENTER_NAMED")
		{
			Team *t = resolveTeam(actStr(a, 0));
			Object *target = resolveUnit(actStr(a, 1));
			if (t && target)
				for (DLINK_ITERATOR<Object> it = t->iterate_TeamMemberList(); !it.done(); it.advance())
					if (Object *m = it.cur())
						if (AIUpdateInterface *ai = m->getAIUpdateInterface())
							ai->aiEnter(target, CMD_FROM_SCRIPT);
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "TEAM_GARRISON_NEAREST_BUILDING")
		{
			Team *t = resolveTeam(actStr(a, 0));
			if (t && TheGameLogic)
			{
				Coord3D center = {0.0f, 0.0f, 0.0f};
				if (computeTeamCentroid(t, center))
				{
					Object *bestBldg = nullptr;
					Real bestD2 = 1.0e30f;
					for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
					{
						if (!obj || obj->isEffectivelyDead() || !obj->isKindOf(KINDOF_STRUCTURE))
							continue;
						ContainModuleInterface *cm = obj->getContain();
						if (!cm || !cm->isGarrisonable() || cm->getContainCount() >= cm->getContainMax())
							continue;
						const Real dx = obj->getPosition()->x - center.x;
						const Real dy = obj->getPosition()->y - center.y;
						const Real d2 = dx * dx + dy * dy;
						if (d2 < bestD2)
						{
							bestD2 = d2;
							bestBldg = obj;
						}
					}
					if (bestBldg)
					{
						for (DLINK_ITERATOR<Object> it = t->iterate_TeamMemberList(); !it.done(); it.advance())
							if (Object *m = it.cur())
								if (AIUpdateInterface *ai = m->getAIUpdateInterface())
									ai->aiEnter(bestBldg, CMD_FROM_SCRIPT);
					}
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "EXIT_SPECIFIC_BUILDING")
		{
			if (Object *bldg = resolveUnit(actStr(a, 0)))
				if (ContainModuleInterface *cm = bldg->getContain())
					cm->orderAllPassengersToExit(CMD_FROM_SCRIPT, FALSE);
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "TEAM_EXIT_ALL_BUILDINGS")
		{
			if (Team *t = resolveTeam(actStr(a, 0)))
			{
				std::vector<Object *> members;
				for (DLINK_ITERATOR<Object> it = t->iterate_TeamMemberList(); !it.done(); it.advance())
					if (Object *m = it.cur())
						members.push_back(m);
				for (Object *m : members)
				{
					if (!m || m->isEffectivelyDead())
						continue;
					if (ContainModuleInterface *ownCm = m->getContain())
						if (ownCm->getContainCount() > 0)
							ownCm->orderAllPassengersToExit(CMD_FROM_SCRIPT, FALSE);
					if (Object *container = m->getContainedBy())
					{
						if (ExitInterface *ex = container->getObjectExitInterface())
						{
							const ExitDoorType door = ex->reserveDoorForExit(m->getTemplate(), m);
							if (door != DOOR_NONE_AVAILABLE)
								ex->exitObjectViaDoor(m, door);
							else if (ContainModuleInterface *cm = container->getContain())
								cm->removeFromContain(m, TRUE);
						}
						else if (ContainModuleInterface *cm = container->getContain())
							cm->removeFromContain(m, TRUE);
					}
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "PLAYER_EXIT_ALL_BUILDINGS")
		{
			Player *p = resolvePlayer(actStr(a, 0));
			if (p && TheGameLogic)
			{
				for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
				{
					if (!obj || obj->isEffectivelyDead())
						continue;
					if (ContainModuleInterface *cm = obj->getContain())
						if (cm->getContainCount() > 0 && (obj->getControllingPlayer() == p || cm->getApparentControllingPlayer(p) == p))
							cm->orderAllPassengersToExit(CMD_FROM_SCRIPT, FALSE);
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "PLAYER_SET_ALL_UNITS_TO_FLEE")
		{
			Player *p = resolvePlayer(actStr(a, 0));
			if (p && TheGameLogic)
			{
				for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
				{
					if (!obj || obj->isEffectivelyDead() || obj->getControllingPlayer() != p || obj->isKindOf(KINDOF_STRUCTURE))
						continue;
					if (AIUpdateInterface *ai = obj->getAIUpdateInterface())
					{
						Coord3D fleePos = *obj->getPosition();
						fleePos.x = (fleePos.x > 1500.0f) ? (fleePos.x + 1200.0f) : std::max(50.0f, fleePos.x - 1200.0f);
						if (TheTerrainLogic)
							fleePos.z = TheTerrainLogic->getGroundHeight(fleePos.x, fleePos.y);
						ai->aiMoveToPosition(&fleePos, CMD_FROM_SCRIPT);
					}
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "NAMED_USE_COMMANDBUTTON_ABILITY_AT_WAYPOINT")
		{
			Object *u = resolveUnit(actStr(a, 0));
			Waypoint *wp = TheTerrainLogic ? TheTerrainLogic->getWaypointByName(actStr(a, 2)) : nullptr;
			if (u && wp)
			{
				Coord3D loc = *wp->getLocation();
				loc.z = TheTerrainLogic->getGroundHeight(loc.x, loc.y);
				executeCommandButtonOnUnit(u, actStr(a, 1), nullptr, &loc);
				if (outWaitGoal)
				{
					*outWaitGoal = loc;
					return ActiveSeqRun::WAIT_ABILITY_FINISH;
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "TEAM_USE_COMMANDBUTTON_ABILITY_AT_WAYPOINT")
		{
			Team *t = resolveTeam(actStr(a, 0));
			Waypoint *wp = TheTerrainLogic ? TheTerrainLogic->getWaypointByName(actStr(a, 2)) : nullptr;
			if (t && wp)
			{
				Coord3D loc = *wp->getLocation();
				loc.z = TheTerrainLogic->getGroundHeight(loc.x, loc.y);
				std::vector<Object *> members;
				for (DLINK_ITERATOR<Object> it = t->iterate_TeamMemberList(); !it.done(); it.advance())
					if (Object *m = it.cur())
						members.push_back(m);
				for (Object *m : members)
					executeCommandButtonOnUnit(m, actStr(a, 1), nullptr, &loc);
				if (outWaitGoal)
				{
					*outWaitGoal = loc;
					return ActiveSeqRun::WAIT_ABILITY_FINISH;
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "TEAM_PARTIAL_USE_COMMANDBUTTON")
		{
			// Parameter order in RA3 .map: p0 = REAL percent, p1 = TEAM, p2 = CommandButton
			const Real pct = std::max(0.0f, std::min(100.0f, actReal(a, 0, 100.0f)));
			Team *t = resolveTeam(actStr(a, 1));
			const AsciiString &cmd = actStr(a, 2);
			if (t && cmd.isNotEmpty() && pct > 0.0f)
			{
				std::vector<Object *> members;
				for (DLINK_ITERATOR<Object> it = t->iterate_TeamMemberList(); !it.done(); it.advance())
					if (Object *m = it.cur())
						if (!m->isEffectivelyDead())
							members.push_back(m);
				const size_t wantCount = std::max<size_t>(1, static_cast<size_t>(std::ceil(members.size() * (pct / 100.0f))));
				for (size_t i = 0; i < members.size() && i < wantCount; ++i)
					executeCommandButtonOnUnit(members[i], cmd, nullptr, nullptr);
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		// --- 7E. Player Economy, Power, Special Powers, Diplomacy, Tech & AI Directives ---
		if (sym == "PLAYER_SET_BASE_POWER")
		{
			// IDA 0x585BD0: sets base power delta in kilowatts on player's Energy
			std::vector<Player *> players;
			resolveTargetPlayers(actStr(a, 0), players);
			const Int newBase = actInt(a, 1, 0);
			for (Player *p : players)
			{
				if (!p || !p->getEnergy())
					continue;
				const Int pIdx = p->getPlayerIndex();
				const Int prevBase = st.playerBasePower[pIdx];
				if (prevBase != 0)
					p->getEnergy()->adjustPower(prevBase, FALSE);
				if (newBase != 0)
					p->getEnergy()->adjustPower(newBase, TRUE);
				st.playerBasePower[pIdx] = newBase;
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "PLAYER_SET_MONEY_CAP")
		{
			// IDA 0x584890 -> 0x843360: 0 disables cap; > 0 clamps player credits
			std::vector<Player *> players;
			resolveTargetPlayers(actStr(a, 0), players);
			const Int cap = std::max(0, actInt(a, 1, 0));
			for (Player *p : players)
			{
				if (!p)
					continue;
				st.playerMoneyCap[p->getPlayerIndex()] = cap;
				if (cap > 0 && p->getMoney() && p->getMoney()->countMoney() > static_cast<UnsignedInt>(cap))
					p->getMoney()->withdraw(p->getMoney()->countMoney() - static_cast<UnsignedInt>(cap), FALSE);
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "PLAYER_TOGGLE_RESOURCE_SHARING")
		{
			// IDA 0x585F30: toggles 0x841590 co-op harvester income splitting (Phase 1C m_ra3ShareResources)
			std::vector<Player *> players;
			resolveTargetPlayers(actStr(a, 0), players);
			const Bool share = actBool(a, 1);
			for (Player *p : players)
				if (p)
					RA3Player::of(p)->setRA3ShareResources(share);
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "REDALERT_DISABLE_THREAT_LEVEL_BONUS")
		{
			std::vector<Player *> players;
			resolveTargetPlayers(actStr(a, 0), players);
			for (Player *p : players)
				if (p)
					st.threatBonusDisabledPlayers.insert(p->getPlayerIndex());
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "PLAYER_DISABLE_BASE_CONSTRUCTION")
		{
			if (Player *p = resolvePlayer(actStr(a, 0)))
				p->setCanBuildBase(FALSE);
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "PLAYER_ENABLE_BASE_CONSTRUCTION")
		{
			if (Player *p = resolvePlayer(actStr(a, 0)))
				p->setCanBuildBase(TRUE);
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "PLAYER_DISABLE_UNIT_CONSTRUCTION")
		{
			if (Player *p = resolvePlayer(actStr(a, 0)))
				p->setCanBuildUnits(FALSE);
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "PLAYER_ENABLE_UNIT_CONSTRUCTION")
		{
			if (Player *p = resolvePlayer(actStr(a, 0)))
				p->setCanBuildUnits(TRUE);
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "PLAYER_DISABLE_FACTORIES")
		{
			Player *p = resolvePlayer(actStr(a, 0));
			const std::string tNorm = RA3Tutorial::normalizeName(actStr(a, 1).str());
			if (p && !tNorm.empty())
				st.disallowedBuildings[p->getPlayerIndex()].insert(tNorm);
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "TECHTREE_MODIFY_BUILDABILITY_OBJECT")
		{
			const std::string tNorm = RA3Tutorial::normalizeName(actStr(a, 0).str());
			const Int code = actInt(a, 1, 0); // 0=YES, 1=IGNORE_PREREQUISITES, 2=NO, 3=MP_ONLY
			const bool allow = (code == 0 || code == 1);
			if (!tNorm.empty() && ThePlayerList)
			{
				for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
				{
					if (Player *p = ThePlayerList->getNthPlayer(i))
					{
						if (allow)
							st.disallowedBuildings[p->getPlayerIndex()].erase(tNorm);
						else
							st.disallowedBuildings[p->getPlayerIndex()].insert(tNorm);
					}
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "TEAM_SET_OVERRIDE_RELATION_TO_PLAYER")
		{
			Team *t = resolveTeam(actStr(a, 0));
			Player *p = resolvePlayer(actStr(a, 1));
			if (t && p && a->getNumParameters() >= 3)
				t->setOverridePlayerRelationship(p->getPlayerIndex(), parseScriptRelation(a->getParameter(2)));
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "TEAM_REMOVE_ALL_OVERRIDE_RELATIONS")
		{
			if (Team *t = resolveTeam(actStr(a, 0)))
			{
				t->removeOverrideTeamRelationship(TEAM_ID_INVALID);
				t->removeOverridePlayerRelationship(PLAYER_INDEX_INVALID);
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "NAMED_SET_SPECIAL_POWER_COUNTDOWN")
		{
			Object *u = resolveUnit(actStr(a, 0));
			const RA3SpecialPowerTemplate *sp = resolveSpecialPowerTemplate(actStr(a, 1).str());
			const Int sec = std::max(0, actInt(a, 2, 0));
			if (u && sp)
				if (RA3SpecialPowerModule *spm = RA3ObjectExtension::specialPowerModule(u, sp))
					spm->setReadyFrame(now + static_cast<UnsignedInt>(sec * LOGICFRAMES_PER_SECOND));
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "PLAYER_SET_SPECIAL_POWER_COUNTDOWN")
		{
			Player *p = resolvePlayer(actStr(a, 0));
			const RA3SpecialPowerTemplate *sp = resolveSpecialPowerTemplate(actStr(a, 1).str());
			const Int sec = std::max(0, actInt(a, 2, 0));
			if (p && sp && TheGameLogic)
			{
				const UnsignedInt targetFrame = now + static_cast<UnsignedInt>(sec * LOGICFRAMES_PER_SECOND);
				if (Object *book = TheGameLogic->findObjectByID(RA3Player::of(p)->getRA3SpellBook()))
					if (RA3SpecialPowerModule *spm = RA3ObjectExtension::specialPowerModule(book, sp))
						spm->setReadyFrame(targetFrame);
				for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
					if (obj && !obj->isEffectivelyDead() && obj->getControllingPlayer() == p)
						if (RA3SpecialPowerModule *spm = RA3ObjectExtension::specialPowerModule(obj, sp))
							spm->setReadyFrame(targetFrame);
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "NAMED_FIRE_SPECIAL_POWER_AT_WAYPOINT")
		{
			Object *u = resolveUnit(actStr(a, 0));
			const RA3SpecialPowerTemplate *sp = resolveSpecialPowerTemplate(actStr(a, 1).str());
			Waypoint *wp = TheTerrainLogic ? TheTerrainLogic->getWaypointByName(actStr(a, 2)) : nullptr;
			if (u && sp && wp)
			{
				if (RA3SpecialPowerModule *spm = RA3ObjectExtension::specialPowerModule(u, sp))
				{
					Coord3D loc = *wp->getLocation();
					loc.z = TheTerrainLogic->getGroundHeight(loc.x, loc.y);
					spm->setReadyFrame(0);
					spm->doSpecialPowerAtLocation(&loc, u->getOrientation(), 0);
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "FIRE_SPECIAL_POWER_ON_TEAM")
		{
			Player *p = resolvePlayer(actStr(a, 0));
			const RA3SpecialPowerTemplate *sp = resolveSpecialPowerTemplate(actStr(a, 1).str());
			Team *targetTeam = resolveTeam(actStr(a, 2));
			if (p && sp && targetTeam && TheGameLogic)
			{
				Object *targetObj = nullptr;
				for (DLINK_ITERATOR<Object> it = targetTeam->iterate_TeamMemberList(); !it.done(); it.advance())
					if (Object *m = it.cur())
						if (!m->isEffectivelyDead())
						{
							targetObj = m;
							break;
						}
				if (targetObj)
				{
					Object *book = TheGameLogic->findObjectByID(RA3Player::of(p)->getRA3SpellBook());
					RA3SpecialPowerModule *spm = book ? RA3ObjectExtension::specialPowerModule(book, sp) : nullptr;
					if (!spm)
					{
						for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
							if (obj && !obj->isEffectivelyDead() && obj->getControllingPlayer() == p && (spm = RA3ObjectExtension::specialPowerModule(obj, sp)) != nullptr)
								break;
					}
					if (spm)
					{
						spm->setReadyFrame(0);
						spm->doSpecialPowerAtObject(targetObj, 0);
					}
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "FIRE_SPECIAL_POWER_ON_NEAREST_OBJECTTYPE_BY_PLAYER" || sym == "SKIRMISH_FIRE_SPECIAL_POWER_AT_MOST_COST")
		{
			Player *caster = resolvePlayer(actStr(a, 0));
			const RA3SpecialPowerTemplate *sp = resolveSpecialPowerTemplate(actStr(a, 1).str());
			if (caster && sp && TheGameLogic)
			{
				Object *targetObj = nullptr;
				if (sym == "FIRE_SPECIAL_POWER_ON_NEAREST_OBJECTTYPE_BY_PLAYER")
				{
					Team *fromTeam = resolveTeam(actStr(a, 3));
					Coord3D anchor = {0.0f, 0.0f, 0.0f};
					const bool hasAnchor = computeTeamCentroid(fromTeam, anchor);
					targetObj = findNearestMatchingObject(hasAnchor ? &anchor : nullptr, actStr(a, 2), resolvePlayer(actStr(a, 4)));
				}
				else
				{
					Int bestCost = -1;
					for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
					{
						if (!obj || obj->isEffectivelyDead() || obj->isKindOf(KINDOF_INERT) || caster->getRelationship(obj->getTeam()) != ENEMIES)
							continue;
						const Int cost = obj->getTemplate() ? obj->getTemplate()->calcCostToBuild(caster) : 0;
						if (cost > bestCost)
						{
							bestCost = cost;
							targetObj = obj;
						}
					}
				}
				if (targetObj)
				{
					Object *book = TheGameLogic->findObjectByID(RA3Player::of(caster)->getRA3SpellBook());
					RA3SpecialPowerModule *spm = book ? RA3ObjectExtension::specialPowerModule(book, sp) : nullptr;
					if (!spm)
					{
						for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
							if (obj && !obj->isEffectivelyDead() && obj->getControllingPlayer() == caster && (spm = RA3ObjectExtension::specialPowerModule(obj, sp)) != nullptr)
								break;
					}
					if (spm)
					{
						Coord3D loc = effectiveObjectPosition(targetObj);
						spm->setReadyFrame(0);
						spm->doSpecialPowerAtLocation(&loc, 0.0f, 0);
					}
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "PLAYER_UNIT_TYPE_SPECIAL_POWER_IGNORE_REQUIREMENTS")
		{
			const RA3SpecialPowerTemplate *sp = resolveSpecialPowerTemplate(actStr(a, 0).str());
			Player *p = resolvePlayer(actStr(a, 2));
			if (sp && p && actBool(a, 3, TRUE))
			{
				if (sp->getRequiredPlayerTech() && RA3Player::techManagerOf(p))
					RA3Player::techManagerOf(p)->grantTech(sp->getRequiredPlayerTech());
				st.specialPowerAvail[p->getPlayerIndex()][RA3Tutorial::normalizeName(sp->getName().str())] = POWER_AVAIL_AVAILABLE;
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "UNIT_ALLOW_AI_AUTOACQUIRE")
		{
			if (Object *u = resolveUnit(actStr(a, 0)))
				setStanceOnObject(u, actBool(a, 1, TRUE) ? RA3AIUpdateInterface::RA3_STANCE_GUARD : RA3AIUpdateInterface::RA3_STANCE_HOLD_FIRE);
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "TEAM_ALLOW_AI_AUTOACQUIRE")
		{
			if (Team *t = resolveTeam(actStr(a, 0)))
			{
				const Int stance = actBool(a, 1, TRUE) ? RA3AIUpdateInterface::RA3_STANCE_GUARD : RA3AIUpdateInterface::RA3_STANCE_HOLD_FIRE;
				for (DLINK_ITERATOR<Object> it = t->iterate_TeamMemberList(); !it.done(); it.advance())
					setStanceOnObject(it.cur(), stance);
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "PLAYER_ALLOW_AI_AUTOACQUIRE")
		{
			Player *p = resolvePlayer(actStr(a, 0));
			if (p && TheGameLogic)
			{
				const Int stance = actBool(a, 1, TRUE) ? RA3AIUpdateInterface::RA3_STANCE_GUARD : RA3AIUpdateInterface::RA3_STANCE_HOLD_FIRE;
				for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
					if (obj && !obj->isEffectivelyDead() && obj->getControllingPlayer() == p)
						setStanceOnObject(obj, stance);
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "UNIT_AI_TRANSFER")
		{
			if (Object *u = resolveUnit(actStr(a, 0)))
			{
				const Bool rec = actBool(a, 1);
				if (AIUpdateInterface *ai = u->getAIUpdateInterface())
					ai->setIsRecruitable(rec);
				if (RA3AI::campaignSkirmishAINew())
				{
					if (RA3AIPlayer *ra3ai = RA3AIPlayer::of(u->getControllingPlayer()))
						ra3ai->transferUnit(u, rec);
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "TEAM_AI_TRANSFER")
		{
			const Bool rec = actBool(a, 1);
			std::vector<Object *> members;
			if (collectActionTeamMembers(actStr(a, 0), members))
			{
				for (Object *m : members)
				{
					if (AIUpdateInterface *ai = m->getAIUpdateInterface())
						ai->setIsRecruitable(rec);
					if (RA3AI::campaignSkirmishAINew())
					{
						if (RA3AIPlayer *ra3ai = RA3AIPlayer::of(m->getControllingPlayer()))
							ra3ai->transferUnit(m, rec);
					}
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "SKIRMISH_AI_TRANSFER_ALL")
		{
			Player *p = resolvePlayer(actStr(a, 0));
			const Bool rec = actBool(a, 1, TRUE);
			if (p && TheGameLogic)
			{
				for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
					if (obj && !obj->isEffectivelyDead() && obj->getControllingPlayer() == p)
						if (AIUpdateInterface *ai = obj->getAIUpdateInterface())
							ai->setIsRecruitable(rec);
				if (RA3AI::campaignSkirmishAINew())
				{
					if (RA3AIPlayer *ra3ai = RA3AIPlayer::of(p))
						ra3ai->transferAll(rec, /*alsoStart=*/FALSE);
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "SKIRMISH_AI_START")
		{
			if (Player *p = resolvePlayer(actStr(a, 0)))
			{
				st.skirmishAIActivePlayers.insert(p->getPlayerIndex());
				st.aiMakeBasePlayers.insert(p->getPlayerIndex());
				if (RA3AI::campaignSkirmishAINew())
				{
					if (RA3AIPlayer *ra3ai = RA3AIPlayer::of(p))
						ra3ai->startSkirmishAI();
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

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

		if (sym == "PLAYER_ALLOWED_TOBE_COOPAI")
		{
			if (Player *p = resolvePlayer(actStr(a, 0)))
			{
				const Bool allow = actBool(a, 1);
				if (allow)
					st.coopAllowedPlayers.insert(p->getPlayerIndex());
				else
					st.coopAllowedPlayers.erase(p->getPlayerIndex());
				if (RA3AI::campaignSkirmishAINew())
				{
					if (RA3AIPlayer *ra3ai = RA3AIPlayer::of(p))
						ra3ai->setCoopAllowed(allow);
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "SKIRMISH_AI_SET_ENEMY_PLAYER_PRIORITY")
		{
			Player *aiP = resolvePlayer(actStr(a, 0));
			Player *enemyP = resolvePlayer(actStr(a, 1));
			const Int prio = actInt(a, 2, 0);
			if (aiP && enemyP)
			{
				st.aiEnemyPriorities[aiP->getPlayerIndex()][enemyP->getPlayerIndex()] = prio;
				if (RA3AI::campaignSkirmishAINew())
				{
					if (RA3AIPlayer *ra3ai = RA3AIPlayer::of(aiP))
						ra3ai->setEnemyPriority(enemyP->getPlayerIndex(), prio);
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
		if (sym == "TEAM_CREATE_RADAR_EVENT")
		{
			if (TheRadar)
			{
				Team *t = resolveTeam(actStr(a, 0));
				Coord3D center = {0.0f, 0.0f, 0.0f};
				if (computeTeamCentroid(t, center))
					TheRadar->createEvent(&center, mapRA3RadarEventType(actInt(a, 1, 0)));
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "MAP_REVEAL_ALL")
		{
			if (ThePartitionManager)
			{
				std::vector<Player *> targets;
				resolveTargetPlayers(actStr(a, 0), targets);
				for (Player *p : targets)
					if (p)
						ThePartitionManager->revealMapForPlayer(p->getPlayerIndex());
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "MAP_REVEAL_AT_WAYPOINT")
		{
			if (ThePartitionManager && TheTerrainLogic)
			{
				Waypoint *wp = TheTerrainLogic->getWaypointByName(actStr(a, 0));
				const Real radius = actReal(a, 1, 200.0f);
				std::vector<Player *> targets;
				resolveTargetPlayers(actStr(a, 2), targets);
				PlayerMaskType mask = 0;
				for (Player *p : targets)
					if (p)
						mask |= p->getPlayerMask();
				if (wp && mask != 0 && radius > 0.0f)
					ThePartitionManager->doShroudReveal(wp->getLocation()->x, wp->getLocation()->y, radius, mask);
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "MAP_REVEAL_PERMANENTLY_IN_TRIGGER")
		{
			if (ThePartitionManager)
			{
				PolygonTrigger *trig = resolveTriggerArea(actStr(a, 0));
				std::vector<Player *> targets;
				resolveTargetPlayers(actStr(a, 1), targets);
				PlayerMaskType mask = 0;
				for (Player *p : targets)
					if (p)
						mask |= p->getPlayerMask();
				if (trig && trig->getNumPoints() > 0 && mask != 0)
				{
					Real minX = 1.0e30f, minY = 1.0e30f, maxX = -1.0e30f, maxY = -1.0e30f;
					for (Int i = 0; i < trig->getNumPoints(); ++i)
					{
						const ICoord3D *pt = trig->getPoint(i);
						if (!pt)
							continue;
						minX = std::min(minX, static_cast<Real>(pt->x));
						minY = std::min(minY, static_cast<Real>(pt->y));
						maxX = std::max(maxX, static_cast<Real>(pt->x));
						maxY = std::max(maxY, static_cast<Real>(pt->y));
					}
					const Real cx = 0.5f * (minX + maxX);
					const Real cy = 0.5f * (minY + maxY);
					const Real rad = std::max(100.0f, 0.5f * std::sqrt((maxX - minX) * (maxX - minX) + (maxY - minY) * (maxY - minY)));
					const std::string key = toLowerStr(actStr(a, 2).str());
					auto prev = st.namedReveals.find(key);
					if (prev != st.namedReveals.end())
					{
						ThePartitionManager->undoShroudReveal(prev->second.x, prev->second.y, prev->second.radius, prev->second.playerMask);
						st.namedReveals.erase(prev);
					}
					NamedShroudReveal rev{cx, cy, rad, mask};
					ThePartitionManager->doShroudReveal(rev.x, rev.y, rev.radius, rev.playerMask);
					if (!key.empty())
						st.namedReveals[key] = rev;
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "MAP_UNDO_REVEAL_PERMANENTLY_IN_TRIGGER")
		{
			if (ThePartitionManager)
			{
				const std::string key = toLowerStr(actStr(a, 0).str());
				auto it = st.namedReveals.find(key);
				if (it != st.namedReveals.end() && it->second.area.isNotEmpty())
				{
					lookAtArea(it->second, FALSE);
					st.namedReveals.erase(it);
				}
				else if (it != st.namedReveals.end())
				{
					ThePartitionManager->undoShroudReveal(it->second.x, it->second.y, it->second.radius, it->second.playerMask);
					st.namedReveals.erase(it);
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "MAP_SHROUD_SET_RESHROUD_TIME" || sym == "DISABLE_BORDER_SHROUD")
		{
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "PLAYER_CAMERA_MOVE_TO")
		{
			Player *p = resolvePlayer(actStr(a, 0));
			if (TheTacticalView && (!p || p->isLocalPlayer()))
			{
				const AsciiString &targetName = actStr(a, 1);
				const Int ms = static_cast<Int>(std::round(std::max(0.0f, actReal(a, 2, 0.0f)) * 1000.0f));
				const Int shutterMs = static_cast<Int>(std::round(std::max(0.0f, actReal(a, 3, 0.0f)) * 1000.0f));
				const Real easeInMs = std::max(0.0f, actReal(a, 4, 0.0f)) * 1000.0f;
				const Real easeOutMs = std::max(0.0f, actReal(a, 5, 0.0f)) * 1000.0f;
				if (const NamedCamera *nc = findNamedCamera(targetName))
				{
					if (ms <= 50)
					{
						TheTacticalView->lookAt(&nc->lookAt);
						TheTacticalView->setAngle(nc->zoom);
						if (nc->pitch > 0.0f)
							TheTacticalView->setZoom(nc->pitch);
					}
					else
					{
						TheTacticalView->moveCameraTo(&nc->lookAt, ms, shutterMs, FALSE, easeInMs, easeOutMs);
					}
				}
				else if (TheTerrainLogic)
				{
					if (Waypoint *wp = TheTerrainLogic->getWaypointByName(targetName))
					{
						if (ms <= 50)
							TheTacticalView->lookAt(wp->getLocation());
						else
							TheTacticalView->moveCameraTo(wp->getLocation(), ms, shutterMs, FALSE, easeInMs, easeOutMs);
					}
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "PLAYER_CAMERA_MOVE_TO_NAMED")
		{
			Player *p = resolvePlayer(actStr(a, 0));
			if (TheTacticalView && (!p || p->isLocalPlayer()))
			{
				if (Object *u = resolveUnit(actStr(a, 1)))
				{
					const Coord3D loc = effectiveObjectPosition(u);
					const Int ms = static_cast<Int>(std::round(std::max(0.0f, actReal(a, 2, 0.0f)) * 1000.0f));
					const Int shutterMs = static_cast<Int>(std::round(std::max(0.0f, actReal(a, 3, 0.0f)) * 1000.0f));
					const Real easeInMs = std::max(0.0f, actReal(a, 4, 0.0f)) * 1000.0f;
					const Real easeOutMs = std::max(0.0f, actReal(a, 5, 0.0f)) * 1000.0f;
					if (ms <= 50)
						TheTacticalView->lookAt(&loc);
					else
						TheTacticalView->moveCameraTo(&loc, ms, shutterMs, FALSE, easeInMs, easeOutMs);
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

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

		if (sym == "CAMERA_FOLLOW_NAMED")
		{
			if (TheTacticalView)
			{
				if (Object *u = resolveUnit(actStr(a, 0)))
				{
					TheTacticalView->setCameraLock(u->getID());
					if (actBool(a, 1))
						TheTacticalView->snapToCameraLock();
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "CAMERA_STOP_FOLLOW" || sym == "CAMERA_STOP_TETHER_NAMED")
		{
			if (TheTacticalView)
				TheTacticalView->setCameraLock(INVALID_ID);
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "SETUP_CAMERA")
		{
			if (TheTacticalView && TheTerrainLogic)
			{
				if (Waypoint *wp = TheTerrainLogic->getWaypointByName(actStr(a, 0)))
					TheTacticalView->lookAt(wp->getLocation());
				const Real zoom = actReal(a, 1, 1.0f);
				if (zoom > 0.0f)
					TheTacticalView->setZoom(zoom);
				TheTacticalView->setPitch(actReal(a, 2, 1.0f));
				if (Waypoint *faceWp = TheTerrainLogic->getWaypointByName(actStr(a, 3)))
					if (Waypoint *posWp = TheTerrainLogic->getWaypointByName(actStr(a, 0)))
						TheTacticalView->setAngle(std::atan2(faceWp->getLocation()->y - posWp->getLocation()->y,
						                                     faceWp->getLocation()->x - posWp->getLocation()->x));
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "ROTATE_CAMERA")
		{
			if (TheTacticalView)
			{
				const Real rot = actReal(a, 0, 0.0f);
				const Int frames = std::max(1, static_cast<Int>(std::round(std::max(0.0f, actReal(a, 1, 0.0f)) * LOGICFRAMES_PER_SECOND)));
				TheTacticalView->rotateCamera(rot, frames, actReal(a, 2, 0.0f), actReal(a, 3, 0.0f));
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "PITCH_CAMERA")
		{
			if (TheTacticalView)
			{
				const Int ms = static_cast<Int>(std::round(std::max(0.0f, actReal(a, 1, 0.0f)) * 1000.0f));
				if (ms <= 50)
					TheTacticalView->setPitch(actReal(a, 0, 1.0f));
				else
					TheTacticalView->pitchCamera(actReal(a, 0, 1.0f), ms, actReal(a, 2, 0.0f) * 1000.0f, actReal(a, 3, 0.0f) * 1000.0f);
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "SCREEN_SHAKE")
		{
			if (TheTacticalView)
			{
				const Coord3D pos = TheTacticalView->getPosition();
				const Int intensity = std::max(0, std::min(3, actInt(a, 0, 1)));
				TheTacticalView->shake(&pos, static_cast<View::CameraShakeType>(intensity));
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "SET_CAMERA_CLIP_DEPTH_MULTIPLIER" || sym == "CAMERA_BLOOM_EFFECT_BEGIN")
		{
			return ActiveSeqRun::WAIT_NONE;
		}

		// --- 7G. PathMusic Dynamic System, Dialog, EVA, Sound & Video ---
		if (sym == "PATH_MUSIC_ENABLE_SPECIFIC_DYNAMIC_SYSTEM")
		{
			// IDA 0x56EA10 -> 0x5565F0: binds specific PathMusicGameDynamicStateSet and enables stepping
			RA3AudioSettings4::setDynamicStateSet(actStr(a, 0).str());
			RA3AudioSettings4::setDynamicSystemEnabled(TRUE);
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "PATH_MUSIC_ENABLE_DYNAMIC_SYSTEM")
		{
			// IDA 0x556630: enables default dynamic state system
			RA3AudioSettings4::enableDefaultDynamicSystem();
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "PATH_MUSIC_ENABLE_RESUME_SYSTEM")
		{
			// IDA 0x556600: resumes dynamic music system
			RA3AudioSettings4::resumeDynamicSystem();
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "PATH_MUSIC_STOP_MUSIC")
		{
			// IDA 0x556610: stops dynamic music system and current PathMusic stream
			RA3AudioSettings4::stopDynamicMusic();
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "PATH_MUSIC_FADE_OUT_MUSIC")
		{
			// IDA 0x556620
			RA3AudioSettings4::fadeDynamicMusic(FALSE, actReal(a, 0, 1.0f));
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "PATH_MUSIC_FADE_IN_MUSIC")
		{
			// IDA 0x556640
			RA3AudioSettings4::fadeDynamicMusic(TRUE, actReal(a, 0, 1.0f));
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "PLAY_SOUND_AS_IF_IT_WAS_AN_EVA_EVENT" || sym == "PLAY_SOUND_AS_AI_COCOMMANDER_DIALOG")
		{
			const AsciiString &evName = actStr(a, 0);
			if (evName.isNotEmpty() && st.disabledSoundEvents.count(toLowerStr(evName.str())) == 0)
			{
				notifyAudioPlayed(evName);
				RA3AudioSettings4::notifyEvaEventPlayed(evName.str(), nullptr);
				if (TheAudio)
				{
					AudioEventRTS ev(evName);
					ev.setIsLogicalAudio(TRUE);
					if (ThePlayerList && ThePlayerList->getLocalPlayer())
						ev.setPlayerIndex(ThePlayerList->getLocalPlayer()->getPlayerIndex());
					TheAudio->addAudioEvent(&ev);
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "PLAY_SOUND_AS_IF_IT_WAS_AN_EVA_EVENT_WITH_SUBTITLE" || sym == "PLAY_SOUND_AS_AI_COCOMMANDER_DIALOG_WITH_SUBTITLE")
		{
			const AsciiString &evName = actStr(a, 0);
			const AsciiString &subKey = actStr(a, 1);
			const Real subSec = actReal(a, 2, 0.0f);
			if (evName.isNotEmpty() && st.disabledSoundEvents.count(toLowerStr(evName.str())) == 0)
			{
				notifyAudioPlayed(evName);
				RA3AudioSettings4::notifyEvaEventPlayed(evName.str(), nullptr);
				if (subKey.isNotEmpty())
				{
					// SettingsCommon.xml <UISubtitleDisplay HoldTime="20s">
					const UnsignedInt holdFrames = subSec > 0.0f
						? static_cast<UnsignedInt>(std::ceil(subSec * LOGICFRAMES_PER_SECOND))
						: static_cast<UnsignedInt>(20u * LOGICFRAMES_PER_SECOND);
					RA3Tutorial::showSubtitle(subKey.str(), holdFrames);
				}
				if (TheAudio)
				{
					AudioEventRTS ev(evName);
					ev.setIsLogicalAudio(TRUE);
					if (ThePlayerList && ThePlayerList->getLocalPlayer())
						ev.setPlayerIndex(ThePlayerList->getLocalPlayer()->getPlayerIndex());
					TheAudio->addAudioEvent(&ev);
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "PLAY_SOUND_EFFECT_AT")
		{
			const AsciiString &evName = actStr(a, 0);
			Waypoint *wp = TheTerrainLogic ? TheTerrainLogic->getWaypointByName(actStr(a, 1)) : nullptr;
			if (evName.isNotEmpty() && st.disabledSoundEvents.count(toLowerStr(evName.str())) == 0)
			{
				notifyAudioPlayed(evName);
				if (TheAudio)
				{
					AudioEventRTS ev(evName);
					if (wp)
						ev.setPosition(wp->getLocation());
					TheAudio->addAudioEvent(&ev);
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "SOUND_PLAY_NAMED")
		{
			const AsciiString &evName = actStr(a, 0);
			Object *u = resolveUnit(actStr(a, 1));
			if (evName.isNotEmpty() && st.disabledSoundEvents.count(toLowerStr(evName.str())) == 0)
			{
				notifyAudioPlayed(evName);
				if (TheAudio)
				{
					AudioEventRTS ev(evName);
					if (u)
						ev.setObjectID(u->getID());
					TheAudio->addAudioEvent(&ev);
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "SOUND_DISABLE_TYPE")
		{
			if (actStr(a, 0).isNotEmpty())
				st.disabledSoundEvents.insert(toLowerStr(actStr(a, 0).str()));
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "SOUND_ENABLE_TYPE")
		{
			if (actStr(a, 0).isNotEmpty())
				st.disabledSoundEvents.erase(toLowerStr(actStr(a, 0).str()));
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "SOUND_ENABLE_ALL")
		{
			st.disabledSoundEvents.clear();
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "SOUND_AMBIENT_PAUSE" || sym == "SUSPEND_BACKGROUND_SOUNDS")
		{
			if (TheAudio)
				TheAudio->pauseAmbient(TRUE);
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "SOUND_AMBIENT_RESUME" || sym == "RESUME_BACKGROUND_SOUNDS")
		{
			if (TheAudio)
				TheAudio->pauseAmbient(FALSE);
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "MUSIC_SET_TRACK")
		{
			const AsciiString &track = actStr(a, 0);
			if (track.isNotEmpty())
			{
				if (!RA3Music::event(track.str()) && TheAudio)
				{
					AudioEventRTS ev(track);
					TheAudio->addAudioEvent(&ev);
				}
			}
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

		if (sym == "AUDIO_POP_MUSIC")
		{
			RA3AudioSettings4::resumeDynamicSystem();
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "MOVIE_PLAY_FULLSCREEN")
		{
			const AsciiString &movie = actStr(a, 0);
			if (movie.isNotEmpty())
			{
				if (TheGlobalData && TheGlobalData->m_headless)
					RA3Tutorial::notifyMovieFinished(movie.str());
				else
					RA3Tutorial::playRadarMovie(movie.str());
			}
			return ActiveSeqRun::WAIT_NONE;
		}
	}

	if (st.loggedUnknownActions.insert(sym.str()).second)
	{
		fprintf(stderr, "[ra3scripts] unimplemented RA3 action: %s\n", sym.str());
		fflush(stderr);
	}
	return ActiveSeqRun::WAIT_NONE;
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
		st.namesSeen.insert(toLowerStr(victim->getName().str()));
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

// 0x8562F0
void copySideScripts(const std::vector<Int> &mapSide)
{
	std::vector<std::unique_ptr<RA3ScriptList> > &lists = state().sideScripts;
	std::vector<std::unique_ptr<RA3ScriptList> > given;
	for (const Int from : mapSide)
	{
		const RA3ScriptList *list = from >= 0 && from < static_cast<Int>(lists.size()) ? lists[static_cast<size_t>(from)].get() : nullptr;
		trace("side", sideName(static_cast<Int>(given.size())), list ? "has a list of scripts" : "has none", static_cast<Int>(given.size()));
		given.push_back(list ? list->copy() : nullptr);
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
UnsignedInt incomeUnderCap(Int playerIndex, UnsignedInt money, UnsignedInt income)
{
	if (!ownsTeamScripts() || !opsOn() || ScriptMoney::s_scriptMoney > 0)
		return income;
	const auto it = state().playerMoneyCap.find(playerIndex);
	if (it == state().playerMoneyCap.end())
		return income;
	const UnsignedInt cap = static_cast<UnsignedInt>(it->second);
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
}

void setHasRA3ScriptsForTest(Bool on)
{
	state().hasRA3 = on;
}

Int getCounterValue(const char *counterName)
{
	return counterValue(AsciiString(counterName ? counterName : ""));
}

Bool evaluateConditionForTest(const RA3ScriptCondition *c)
{
	return evaluateRA3Condition(c);
}

void executeActionForTest(const RA3ScriptAction *a)
{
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

	if (oldObj->getName().isNotEmpty())
		st.unitRefs[normalizeScriptKey(oldObj->getName())] = newID;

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
		const XferVersion currentVersion = 10;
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
