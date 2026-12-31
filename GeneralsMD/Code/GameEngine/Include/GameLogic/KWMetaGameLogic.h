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
// KWMetaGameLogic.h -- OpenCNC SAGE 2.0 Kane's Wrath 1.02 Global Conquest
// isolated strategic simulation controller, world grid, 5-phase turn state
// machine, base/StrikeForce registries, 93-operation queue, Auto-Resolve &
// Tactical Arena roundtrip state, and strategic AI/script integration:
//   - TheMetaGameLogic (0x00BE0FD4, 0x00513D76 / 0x0051BEC8 / 0x00514060)
//   - TheMetaGameWorldManager (0x004EF5E6 / 0x004F10C5 / 0x0050883F)
//   - TheMetaGameBattleManager (0x00BE0FCC, 0x00511771 / 0x004C020C / 0x004EEC2E)
//   - TheMetaGameBattleTransition (0x00BE0FC8, 0x004D91F0 / 0x00510AAC / 0x004EF0E8)
//   - MetaGameAIPlayer (0x0050D384 / 0x004FBBB7)
// Strictly isolated to Kane's Wrath Global Conquest; zero side effects on
// Generals Zero Hour, Red Alert 3, Uprising, CC3, or standard KW skirmish/campaign.
// ---------------------------------------------------------------------------

#pragma once

#include "Common/AsciiString.h"
#include "Common/GameType.h"
#include "Common/Snapshot.h"
#include "Common/UnicodeString.h"
#include "GameLogic/KWMetaGameData.h"

#include <cstdint>
#include <map>
#include <string>
#include <vector>

class Object;
class Player;
class PlayerTemplate;
class RA3ScriptAction;
class RA3ScriptCondition;
class Xfer;

namespace KWMetaGame
{

enum
{
	MAX_MG_PLAYERS = 8,
	MAX_MG_LOBBY_SLOTS = 4,
	MAX_STRIKEFORCE_UNITS = 64
};

// Lobby configuration set from front-end UI or scenario before launching a strategic map
struct LobbySetupConfig
{
	bool pendingLaunch = false;
	std::string mapPath = "data\\maps\\official\\metagameworld\\metagameworld.map";
	int actMode = 0; // 0 = Freeplay Global Conquest, 1 = Tutorial (Act1), 2 = Act2, 3 = Act3
	int victoryConditionMode = 0; // 0 = Alternate+Military, 1 = Alternate Only, 2 = Military Only
	int startingTiberiumOverride = 0; // 0 = use MetaGameStaticData default (6000)

	struct SlotSetup
	{
		bool occupied = false;
		bool isHuman = false;
		int subfaction = SUBFACTION_GDI; // 0..8
		int aiDifficulty = 1; // 0=Easy, 1=Medium, 2=Hard, 3=Brutal
		int aiPersonality = -1; // -1=Random, 0..N=SkirmishAIData personality index
		int handicapPct = 0;
	};
	SlotSetup slots[MAX_MG_PLAYERS];
};

// Per-player strategic economy & power state (MetaGamePlayer, 0x005012F4 / 0x004C97D3)
struct MetaGamePlayerState
{
	bool active = false;
	bool isHuman = false;
	bool isEliminated = false;
	bool readyToAdvanceOps = false;
	int slotIndex = 0;
	int enginePlayerIndex = -1;
	AsciiString playerName; // e.g. "Player_1", "PlyrGDI", "HumanPlayerNod"
	int subfaction = SUBFACTION_GDI; // 0..8
	ParentFaction parentFaction = PARENT_FACTION_GDI; // 0..2
	int aiDifficulty = 1; // 0=Easy, 1=Medium, 2=Hard, 3=Brutal
	int aiPersonality = -1;

	int tiberium = 6000;
	int maxTiberium = 30000;
	int freeTiberiumPerTurn = 500;
	int opsPoints = 0;
	int reservedTiberium = 0;
	int lastTurnIncome = 0;

	int alienTowersCount = 0; // +128: Scrin owned towers, or GDI/Nod destroyed towers
	int tiberiumSurgeTurns = 0;
	int stateOfEmergencyTurns = 0;
	int mediaBlitzTurns = 0;
	int friendsOfNodTurns = 0;
	int logisticsSnafuTurns = 0;
	uint32_t assimilatedPrereqMask = 0;
	std::map<int, int> opCooldowns; // MetaGameOpId -> turns remaining

	// Tutorial / Act script restrictions (Actions 676..684)
	uint32_t disallowedBaseTierMask = 0;
	uint32_t disallowedStratBuildingMask = 0;
	std::map<int, bool> opAllowedOverride;
	bool forceMoneyCap = false;
	int moneyCapValue = 30000;

	// AI state (MetaGameAIPlayer 0x0050D384)
	ObjectID aiFocusBaseID = INVALID_ID;
	ObjectID aiFocusStrikeForceID = INVALID_ID;
	bool aiSavingForSuper = false;
	int aiTurnBudgetSpent = 0;

	int availableTiberium() const { return tiberium - reservedTiberium; }
};

// Strategic base runtime record (MetaGameBase, paired with GDIMetaBase / NODMetaBase / AlienMetaBase Object)
struct MetaBaseState
{
	ObjectID objectID = INVALID_ID;
	int ownerSlot = 0;
	int subfaction = SUBFACTION_GDI;
	std::string customName;
	int tier = 1; // 1..3
	bool hasPower = false;
	bool hasDefenses = false;
	uint32_t stratBuildingMask = 0; // bits 0..4 for StratBuilding 1..5
	std::string stratBuildingObjects[5];

	// Queued upgrades in progress
	int queuedTier = 0;
	bool queuedPower = false;
	bool queuedDefenses = false;
	uint32_t queuedStratMask = 0;

	// Active buffs / debuffs on this base
	int stealthFieldTurns = 0; // -1 = permanent while Stealth Tower alive
	bool boobyTrapped = false;
	int plagueTurns = 0;
	int disabledTurns = 0;
	bool isDecoy = false;
	int decoyTurns = 0;
	uint32_t autoResolveAttacksThisTurn = 0;

	// Persistent tactical structure roster (0x004D8ADD, updated after tactical battles)
	std::vector<std::string> tacticalStructures;
	uint32_t restrictedTierMask = 0;
	uint32_t restrictedStratMask = 0;
};

// Single unit slot inside a strategic StrikeForce (up to 30+ units, 0x004D09ED)
struct MetaStrikeForceUnitEntry
{
	std::string objectName; // raw GameObject name ("GDIPredator", "GDIMARV", etc.)
	float healthFraction = 1.0f; // 0.0..1.0 (<= 0 means destroyed)
	int veterancy = 0; // 0=Regular, 1=Veteran, 2=Elite, 3=Heroic
	int maxCost = 0;
	int popCount = 1;
	bool isAircraft = false;
	bool isBuilder = false;
};

enum StrikeForceMoveMode : int
{
	SF_MOVE_NONE = 0,
	SF_MOVE_STANDARD = 1,
	SF_MOVE_PATROL = 2,
	SF_MOVE_PATROL_REPEATING = 3,
	SF_MOVE_INTERCEPT = 4,
	SF_MOVE_NAVAL = 5,
	SF_MOVE_AIRLIFT = 6,
	SF_MOVE_WORMHOLE = 7
};

// Strategic StrikeForce runtime record (MetaGameStrikeForce, 0x0050E53A)
struct MetaStrikeForceState
{
	ObjectID objectID = INVALID_ID;
	int ownerSlot = 0;
	int subfaction = SUBFACTION_GDI;
	int weightClass = 0; // 0=UL, 1=L, 2=M, 3=H, 4=UH
	std::string templateId;
	std::string customName;
	std::vector<MetaStrikeForceUnitEntry> units;

	// Movement & order state
	StrikeForceMoveMode moveMode = SF_MOVE_NONE;
	Coord3D moveStartPos = {0.0f, 0.0f, 0.0f};
	Coord3D moveTargetPos = {0.0f, 0.0f, 0.0f};
	Coord3D patrolPointA = {0.0f, 0.0f, 0.0f};
	Coord3D patrolPointB = {0.0f, 0.0f, 0.0f};
	bool patrolHeadingToB = true;
	ObjectID interceptTargetID = INVALID_ID;
	std::vector<Coord3D> sampledPath; // 10.0-unit path steps (0x0050E53A)
	size_t sampledPathCursor = 0;
	float moveRangePerTurn = 450.0f;

	// Active buffs / debuffs
	int stealthTurns = 0;
	int phaseFieldTurns = 0;
	int plagueTurns = 0;
	int disabledTurns = 0;
	float damageBonusMult = 1.0f;
	float armorBonusMult = 1.0f;
	bool loneWolfUpgrade = false;
	uint32_t restrictedOpMask = 0;
	int engagedBattleUid = 0;

	int aliveUnitCount() const;
	float averageHealthFraction() const;
	int currentTotalValue() const;
	int maxTotalValue() const;
	bool hasAliveBuilderUnit() const;
};

// Queued or active strategic operation (0x00514060, 0x0050857C)
struct PendingOperation
{
	int uid = 0;
	int opId = MGOP_INVALID;
	int ownerSlot = 0;
	int subfaction = SUBFACTION_GDI;
	ObjectID sourceObjectID = INVALID_ID;
	ObjectID targetObjectID = INVALID_ID;
	Coord3D targetPos = {0.0f, 0.0f, 0.0f};
	Coord3D secondaryPos = {0.0f, 0.0f, 0.0f};
	int turnsToComplete = 0;
	int activeEffectTurns = 0;
	int reservedCost = 0;
	int stratSlot = -1; // 0..4 for MGOP_CONSTRUCT_STRATEGIC_BUILDING
	std::string templateId; // StrikeForce template ID for MGOP_BUILD_STRIKEFORCE / 8..12
	std::string customName;
	ObjectID markerObjectID = INVALID_ID;
	bool executed = false;
	bool cancelled = false;
};

// Combatant entry inside a strategic battle (Auto-Resolve & Tactical Transition)
struct MetaBattleCombatant
{
	int ownerSlot = 0;
	int subfaction = SUBFACTION_GDI;
	bool isBase = false;
	ObjectID strategicObjectID = INVALID_ID;
	std::string displayName;
	bool retreating = false;
	int retreatFramesLeft = 0;
	int initialValue = 0;
};

// Strategic battle instance (MetaGameBattle, 0x00511771)
struct MetaBattleState
{
	int uid = 0;
	Coord3D position = {0.0f, 0.0f, 0.0f};
	ObjectID markerObjectID = INVALID_ID;
	std::string mapZoneName;
	int tiberiumZone = 0; // 0=Green, 1=Yellow, 2=Red
	std::string arenaMapPath;
	std::vector<MetaBattleCombatant> combatants;

	bool awaitingHumanChoice = false;
	bool autoResolving = false;
	bool resolved = false;
	int restrictionMode = 0; // 0=Any, 1=Autoresolve only, 2=Tactical Play only (SET_MGBATTLE_RESTRICTION 0x00559199)
	int autoResolveRound = 0;
	UnsignedInt nextAutoResolveStepFrame = 0;
	int winnerOwnerSlot = -1;
	int casualtiesValue[MAX_MG_PLAYERS] = {0};
};

// Persistent Strategic <-> Tactical Arena roundtrip state (TheMetaGameBattleTransition, 0x00510AAC)
struct BattleTransitionState
{
	bool inTacticalBattle = false;
	bool returningToStrategic = false;
	int battleUid = 0;
	std::string strategicMapPath;
	std::string strategicTempSavePath;
	std::string arenaMapPath;
	int tiberiumZone = 0;
	int strategicTurn = 1;
	int humanStrategicSlot = 0;

	struct ArenaSideSpec
	{
		int strategicSlot = 0;
		int tacticalPlayerIndex = -1;
		AsciiString tacticalPlayerName;
		int subfaction = SUBFACTION_GDI;
		bool isHuman = false;
		int aiDifficulty = 1;
		bool hasBase = false;
		ObjectID strategicBaseID = INVALID_ID;
		int baseTier = 1;
		bool baseHasPower = false;
		bool baseHasDefenses = false;
		uint32_t baseStratMask = 0;
		std::vector<std::string> baseStructures;
		std::vector<ObjectID> strikeForceIDs;
		std::vector<std::vector<MetaStrikeForceUnitEntry> > strikeForceUnits;
		std::vector<ObjectID> spawnedUnitObjectIDs;
		std::vector<int> spawnedUnitSFIndex;
		std::vector<int> spawnedUnitEntryIndex;
		std::vector<ObjectID> spawnedBaseStructureIDs;
	};
	std::vector<ArenaSideSpec> arenaSides;
	int tacticalWinnerStrategicSlot = -1;
};

// Event log entry for UI notifications / strategic feed
struct StrategicEventNote
{
	int turn = 1;
	MetaGamePhase phase = MG_PHASE_OPERATIONS;
	int ownerSlot = -1;
	std::string message;
	Coord3D position = {0.0f, 0.0f, 0.0f};
};

// Triggered MetaGameOperation record for script conditions 216..221 (dword_BE3068 + 122528, 0x00539504..0x0055B1DC)
struct TriggeredOpRecord
{
	int opId = MGOP_INVALID;
	int ownerSlot = 0;
	ObjectID sourceID = INVALID_ID;
	ObjectID targetID = INVALID_ID;
	Coord3D targetPos = {0.0f, 0.0f, 0.0f};
	int turn = 1;
};

// ---------------------------------------------------------------------------
// KWMetaGame::Logic -- Singleton strategic simulation controller
// ---------------------------------------------------------------------------
class Logic : public Snapshot
{
public:
	Logic();
	virtual ~Logic();

	// Snapshot interface (CHUNK_KWMetaGame)
	virtual void crc(Xfer *xfer) override;
	virtual void xfer(Xfer *xfer) override;
	virtual void loadPostProcess() override;

	// Lobby setup & lifecycle hooks (called from guarded 1-3 line hooks in RA3Game / RA3GameLogic)
	LobbySetupConfig &lobbyConfig() { return m_lobby; }
	const LobbySetupConfig &lobbyConfig() const { return m_lobby; }
	void configureDefaultFreeplayLobby(int humanSubfaction = SUBFACTION_GDI);
	void configureActCampaignLobby(int actNumber);

	void reset();
	void onBeforeMapLoad(const AsciiString &mapName);
	void onAfterMapLoad(const AsciiString &mapName);
	void onStartPlaced();
	Bool placeStart(Int slotNum, Int startPos, Player *player, const PlayerTemplate *pt);
	bool launchConfiguredStrategicGame(std::string &outWhy);
	void update();
	void xferCRC(Xfer *xfer);

	// Mode & Turn / Phase queries
	MetaGameMode mode() const { return m_mode; }
	bool isStrategicActive() const { return m_mode == METAGAME_MODE_STRATEGIC; }
	bool isTacticalBattleActive() const { return m_mode == METAGAME_MODE_TACTICAL_BATTLE; }
	int currentTurn() const { return m_turn; }
	MetaGamePhase currentPhase() const { return m_phase; }
	int actMode() const { return m_actMode; }
	int victoryConditionMode() const { return m_victoryConditionMode; }
	bool isGameOver() const { return m_gameOver; }
	int winningSlot() const { return m_winningSlot; }
	const std::string &victoryReason() const { return m_victoryReason; }
	int localHumanSlot() const;

	// Player queries
	int playerCount() const { return MAX_MG_PLAYERS; }
	MetaGamePlayerState *player(int slot);
	const MetaGamePlayerState *player(int slot) const;
	MetaGamePlayerState *playerByEnginePlayer(const Player *p);
	const MetaGamePlayerState *playerByEnginePlayer(const Player *p) const;
	int slotForEnginePlayer(const Player *p) const;
	Player *enginePlayerForSlot(int slot) const;
	uint32_t computePlayerPowerPrereqMask(int slot, const MetaBaseState *specificBase = nullptr) const;

	// World grid, AOI, Aura & Victory metrics (0x004EF5E6, 0x004F10C5, 0x0050883F, 0x005403EB)
	void rescanWorldObjects();
	void recalculateAOIAndAuras();
	void syncAllVisualConditions();
	void updateAlienTowerControl();
	void processUpkeepEconomyAndAuras();
	void evaluateVictoryConditions();

	float computeWorldOwnershipFraction(int slot) const;
	float computeCitiesAtFullUnrestFraction() const;
	int countCitiesControlledBySlot(int slot) const;
	int countTiberiumNodesControlledBySlot(int slot) const;
	int countAlienTowersForSlot(int slot) const;
	float computeLocalTiberiumDensity(const Coord3D &pos) const; // 0x004D90F4 50.0 radius average -> 0..100
	int classifyTiberiumZone(const Coord3D &pos) const; // 0=Green, 1=Yellow, 2=Red
	std::string findMapZoneAtPosition(const Coord3D &pos) const;
	const std::vector<ObjectID> &cityObjectIDs() const { return m_cities; }
	const std::vector<ObjectID> &tiberiumNodeObjectIDs() const { return m_tiberiumNodes; }
	const std::vector<ObjectID> &portObjectIDs() const { return m_ports; }
	const std::vector<ObjectID> &alienTowerObjectIDs() const { return m_alienTowers; }
	const std::vector<Coord3D> &alienTowerSpawnSpots() const { return m_alienTowerSpots; }

	// Turn & Phase state machine (0x00513D76 / 0x0051BEC8)
	void commitEndOperationsPhase(int slot);
	void advanceToPhase(MetaGamePhase nextPhase);

	// Base & StrikeForce management (KWMetaGameOperations.cpp)
	std::vector<MetaBaseState> &bases() { return m_bases; }
	const std::vector<MetaBaseState> &bases() const { return m_bases; }
	MetaBaseState *findBase(ObjectID id);
	const MetaBaseState *findBase(ObjectID id) const;
	MetaBaseState *registerBaseObject(Object *obj, int ownerSlot, int subfaction, int initialTier = 0);
	void syncBaseVisualConditions(MetaBaseState &base);
	Object *createStrategicBaseAt(int ownerSlot, int subfaction, const Coord3D &pos, int initialTier = 1, const char *customName = nullptr);
	bool decommissionBase(ObjectID baseId, bool grantRefund = true);

	std::vector<MetaStrikeForceState> &strikeForces() { return m_strikeForces; }
	const std::vector<MetaStrikeForceState> &strikeForces() const { return m_strikeForces; }
	MetaStrikeForceState *findStrikeForce(ObjectID id);
	const MetaStrikeForceState *findStrikeForce(ObjectID id) const;
	MetaStrikeForceState *spawnStrikeForceFromTemplate(int ownerSlot, int subfaction, const StrikeForceTemplateSpec &tmpl,
		const Coord3D &pos, const char *customName = nullptr);
	MetaStrikeForceState *registerPreplacedStrikeForceObject(Object *obj, int ownerSlot, int subfaction);
	bool resupplyStrikeForce(ObjectID sfId, bool chargeCost = true);
	bool upgradeStrikeForceLoneWolf(ObjectID sfId, bool chargeCost = true);
	bool decommissionStrikeForce(ObjectID sfId, bool grantRefund = true);
	void buildSampledMovePath(MetaStrikeForceState &sf, const Coord3D &dest);
	void stepMovementPhase();

	// 93-case MetaGameOperation queue & execution (0x00514060, KWMetaGameOperations.cpp)
	const std::vector<PendingOperation> &pendingOperations() const { return m_pendingOps; }
	int computeOperationCost(int opId, int subfaction, ObjectID sourceID = INVALID_ID, const char *templateId = nullptr, int stratSlot = -1) const;
	bool canEnqueueOperation(int ownerSlot, int opId, ObjectID sourceID, ObjectID targetID, const Coord3D &targetPos,
		const char *templateId, int stratSlot, std::string *outReason = nullptr) const;
	int enqueueOperation(int ownerSlot, int opId, ObjectID sourceID, ObjectID targetID, const Coord3D &targetPos,
		const Coord3D *secondaryPos = nullptr, const char *templateId = nullptr, int stratSlot = -1, const char *customName = nullptr);
	bool cancelPendingOperation(int opUid, int requestingSlot = -1);
	void processPhaseOperations(MetaGamePhase phase);
	bool executeOperationNow(PendingOperation &op);

	// Battles, Auto-Resolve & Tactical Arena Transition (KWMetaGameBattle.cpp)
	std::vector<MetaBattleState> &battles() { return m_battles; }
	const std::vector<MetaBattleState> &battles() const { return m_battles; }
	MetaBattleState *findBattle(int battleUid);
	const MetaBattleState *findBattle(int battleUid) const;
	BattleTransitionState &battleTransition() { return m_transition; }
	const BattleTransitionState &battleTransition() const { return m_transition; }

	void detectAndCreateBattles();
	std::string selectTacticalArenaMap(const Coord3D &pos, int participantCount, int &outTibZone, std::string &outZoneName);
	bool startAutoResolveBattle(int battleUid, bool instant = false);
	bool requestAutoResolveRetreat(int battleUid, int ownerSlot);
	void updateBattlePhase();
	bool beginTacticalArenaBattle(int battleUid);
	Bool placeTacticalArenaStart(Int slotNum, Int startPos, Player *player, const PlayerTemplate *pt);
	void updateTacticalArenaMonitor();
	void completeTacticalArenaAndReturn(int winnerStrategicSlot);

	// Strategic Save / Load & Deferred Between-Frame Transition Persistence
	bool saveGlobalConquest(const char *saveFileName, std::string *outPath = nullptr);
	bool loadGlobalConquest(const char *saveFileName);
	std::vector<std::string> listGlobalConquestSaves() const;
	void requestTacticalArenaBattle(int battleUid);
	void requestLoadGlobalConquest(const char *saveFileName);
	void requestFinishTacticalArena(int winnerStrategicSlot);
	void processPendingTransitions();

	// Strategic AI & Script Engine bridges (KWMetaGameAI.cpp)
	void runStrategicAIForAllComputerPlayers();
	void runStrategicAIForSlot(int slot);
	bool shouldEvaluateScriptNow(bool isShellScript, int shellPhase) const;
	bool evaluateScriptCondition(const char *condName, const RA3ScriptCondition *c, Bool &outResult) const;
	bool executeScriptAction(const char *actName, const RA3ScriptAction *a);

	bool isStrategicTurnTimerKey(const std::string &key) const;
	void registerStrategicTurnTimerKey(const std::string &key);
	void recordTriggeredOperation(int ownerSlot, int opId, ObjectID sourceID, ObjectID targetID, const Coord3D &targetPos);
	const std::vector<TriggeredOpRecord> &triggeredOperationsHistory() const { return m_triggeredOpsHistory; }
	void setDialogState(int dialogId, int stateVal);
	int dialogState(int dialogId) const;
	void setActiveTargetingPower(const char *powerName, ObjectID sourceID = INVALID_ID);
	const std::string &activeTargetingPower() const { return m_targetingPowerName; }
	ObjectID activeTargetingSourceID() const { return m_targetingSourceID; }
	void modifyScriptStrikeForceList(const char *listName, const char *sfTemplateName, bool add);
	void setActiveScriptStrikeForceList(const char *listName, bool enableRestriction);
	bool isStrikeForceTemplateAllowedByScript(const char *templateId) const;
	std::vector<StrikeForceTemplateSpec> availableBuildableStrikeForces(int subfaction, int baseTier) const;
	void setBattleRestriction(ObjectID objId, int mode);
	int battleRestriction(ObjectID objId) const;

	// Event feed
	void addEventNote(int ownerSlot, const std::string &msg, const Coord3D *pos = nullptr);
	const std::vector<StrategicEventNote> &eventNotes() const { return m_events; }

private:
	void initStrategicPlayersFromMap();
	Object *spawnMapPawn(const char *rawTemplateName, int ownerSlot, const Coord3D &pos, Real angle = 0.0f);
	void destroyMapPawn(ObjectID &id);
	void pruneDeadReferences();

	LobbySetupConfig m_lobby;
	MetaGameMode m_mode = METAGAME_MODE_NONE;
	int m_actMode = 0; // 0=Freeplay, 1=Act1 Tutorial, 2=Act2, 3=Act3
	int m_victoryConditionMode = 0;
	int m_turn = 1;
	MetaGamePhase m_phase = MG_PHASE_OPERATIONS;
	UnsignedInt m_phaseEnterFrame = 0;
	UnsignedInt m_lastMovementStepFrame = 0;
	bool m_initialScriptsSettled = false;
	bool m_gameOver = false;
	int m_winningSlot = -1;
	std::string m_victoryReason;
	AsciiString m_activeMapName;

	MetaGamePlayerState m_players[MAX_MG_PLAYERS];
	std::vector<ObjectID> m_cities;
	std::vector<ObjectID> m_tiberiumNodes;
	std::vector<ObjectID> m_ports;
	std::vector<ObjectID> m_alienTowers;
	std::vector<ObjectID> m_baseSpots; // MGE_01..MGE_32
	std::vector<Coord3D> m_alienTowerSpots; // 'Spawn Alien Tower 01..16'

	std::vector<MetaBaseState> m_bases;
	std::vector<MetaStrikeForceState> m_strikeForces;
	std::vector<PendingOperation> m_pendingOps;
	std::vector<MetaBattleState> m_battles;
	BattleTransitionState m_transition;
	std::vector<StrategicEventNote> m_events;
	std::vector<TriggeredOpRecord> m_triggeredOpsHistory;
	std::vector<std::string> m_turnTimerKeys;
	std::map<int, int> m_dialogStates;
	std::string m_targetingPowerName;
	ObjectID m_targetingSourceID = INVALID_ID;
	std::map<std::string, std::vector<std::string> > m_scriptStrikeForceLists;
	std::string m_activeStrikeForceListName;
	std::map<ObjectID, int> m_battleRestrictions;
	int m_pendingTacticalBattleUid = 0;
	std::string m_pendingLoadSaveName;
	bool m_hasPendingFinishTactical = false;
	int m_pendingFinishWinnerSlot = -1;
	bool m_pendingLaunchStrategic = false;
	int m_nextOpUid = 1;
	int m_nextBattleUid = 1;
};

Logic &TheKWMetaGameLogic();

} // namespace KWMetaGame
