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

// FILE: RA3GameLogic.cpp
// Desc: Red Alert 3's part of the game logic (RA3GameLogic.h)

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/RA3CampaignData5.h"
#include "Common/RA3Game.h"
#include "GameLogic/RA3GroupOrders.h"
#include "Common/SageAssetStream.h"
#include "GameLogic/Module/RA3SuppressionUpdate.h"
#include "GameLogic/Module/RA3DistributedMoney.h"
#include "GameLogic/RA3OrderChain.h"
#include "GameLogic/SageFsm.h"
#include "GameLogic/RA3Formation.h"
#include "Common/TestSkirmish.h"
#include "Common/AudioAffect.h"
#include "Common/AudioHandleSpecialValues.h"
#include "Common/BuildAssistant.h"
#include "Common/CRCDebug.h"
#include "Common/FramePacer.h"
#include "Common/GameAudio.h"
#include "Common/GameEngine.h"
#include "Common/GameLOD.h"
#include "Common/GameState.h"
#include "Common/GameUtility.h"
#include "Common/INI.h"
#include "Common/LatchRestore.h"
#include "Common/MapObject.h"
#include "Common/MultiplayerSettings.h"
#include "Common/OSDisplay.h"
#include "Common/PerfStats.h"
#include "Common/PerfTimer.h"
#include "Common/Player.h"
#include "Common/RA3Player.h"
#include "Common/PlayerList.h"
#include "Common/PlayerTemplate.h"
#include "GameLogic/RA3PlayerTemplate.h"
#include "GameLogic/RA3Scripts.h"
#include "Common/Radar.h"
#include "Common/OpenCNCRules.h"
#include "Common/RA3GlobalSettings1C.h"
#include "Common/SageGame.h"
#include "Common/LogicSwitch.h"
#include "Common/RandomValue.h"
#include "GameLogic/RA3Orders.h"	// (AI timing package) the AI players' waiting orders
#include "Common/Recorder.h"
#include "Common/StatsCollector.h"
#include "Common/ThingFactory.h"
#include "Common/Team.h"
#include "Common/ThingTemplate.h"
#include "GameClient/DebugMode.h"
#include "GameClient/Water.h"
#include "GameClient/Snow.h"
#include "Common/WellKnownKeys.h"
#include "Common/Xfer.h"
#include "Common/XferCRC.h"
#include "Common/XferSave.h"
#include <algorithm>
#include <string>
#include "Common/XferDeepCRC.h"
#include "Common/GameSpyMiscPreferences.h"
#include "GameClient/ControlBar.h"
#include "GameClient/Drawable.h"
#include "GameClient/GameClient.h"
#include "GameClient/GameText.h"
#include "GameClient/GUICallbacks.h"
#include "GameClient/InGameUI.h"
#include "GameClient/LookAtXlat.h"
#include "GameClient/LoadScreen.h"
#include "GameClient/MapUtil.h"
#include "GameClient/Mouse.h"
#include "GameClient/ParticleSys.h"
#include "GameClient/TerrainVisual.h"
#include "GameClient/View.h"
#include "GameClient/CampaignManager.h"
#include "GameClient/GameWindowTransitions.h"
#include "GameLogic/AI.h"
#include "GameLogic/RA3Invisibility.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/AI/Steering/SteeringBaseline.h" // P1-S1 baseline instrumentation
#include "GameLogic/AI/Steering/SteeringSystem.h" // OpenCNC nav redesign P1
#include "GameLogic/AI/NavMesh/NavMeshSystem.h" // OpenCNC nav redesign P2
#include "GameLogic/AI/FlowField/FlowFieldCache.h" // OpenCNC nav redesign P3
#include "GameLogic/CaveSystem.h"
#include "GameLogic/CrateSystem.h"
#include "GameLogic/FPUControl.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3ObjectStatuses.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/CC3KWBodyFilterExtensions.h"
#include "GameLogic/Module/CreateModule.h"
#include "GameLogic/Module/DestroyModule.h"
#include "GameLogic/Module/OpenContain.h"
#include "GameLogic/Module/RA3BridgeBuilderBehavior.h"
#include "GameLogic/Module/RA3EjectPassengersUpdate.h"
#include "GameLogic/Module/RA3ShieldSphereUpdate.h"	// OpenCNC (rules 4, E178 12-06) the shields' frame work
#include "GameLogic/Module/RA3SuppressionUpdate.h"
#include "GameLogic/Module/RA3DistributedMoney.h"	// OpenCNC (rules 4, E138 12-01) RA3Suppression
#include "GameLogic/Module/RA3WeaponStatuses.h"	// OpenCNC (rules 4, E207 12-08, 9-6 LOADED_FROM_MAP) the map's objects' status 134
#include "GameLogic/Module/SpawnBehavior.h"
#include "GameLogic/Module/RA3SpawnBehavior.h"	// OpenCNC (rules 4, E207 12-08, 9-6 LOADED_FROM_MAP) their spawners woken (6E53B0)
#include "GameLogic/ExperienceTracker.h"
#include "GameLogic/RA3DOTManager.h"
#include "GameLogic/RA3ExperienceTracker.h"	// OpenCNC (rules 4, E151 12-05, XP-3) the deferred level grants
#include "GameLogic/RA3PlayerTechManager.h"
#include "GameLogic/RA3CrushRules.h"	// OpenCNC (rules 4, E138 12-01) the kept crushes
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3MeleeTouch.h"
#include "GameLogic/RA3PartitionManager.h"
#include "GameLogic/Module/RA3ProductionUpdate.h"
#include "GameLogic/PolygonTrigger.h"
#include "GameLogic/ScriptActions.h"
#include "GameLogic/ScriptConditions.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/SidesList.h"
#include "GameLogic/VictoryConditions.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/GhostObject.h"
#include "Common/DataChunk.h"
#include "GameLogic/Scripts.h"
#include "GameNetwork/GameSpy/BuddyThread.h"
#include "GameNetwork/GameSpy/PeerDefs.h"
#include "GameNetwork/GameSpy/ThreadUtils.h"
#include "GameNetwork/GameInfo.h"
#include "GameNetwork/LANAPICallbacks.h"
#include "GameNetwork/NetworkInterface.h"
#include "GameNetwork/GameSpy/PersistentStorageThread.h"
#include "Lib/Profile.h"
#include "Common/UnitTimings.h" //Contains the DO_UNIT_TIMINGS define jba.
#include "GameLogic/RA3Weapon/RA3Weapon.h"
#include "GameLogic/RA3Weapon/RA3WeaponSet.h"
#include "GameLogic/RA3Weapon/RA3WeaponTemplate.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3ProjectedBuildabilityInfo.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/RA3Object/RA3Placing.h"
#include "../../GameEngineDevice/Include/W3DDevice/GameClient/Module/W3DModelDraw.h"
#include "GameLogic/GameLogic.h"
#include "GameClient/RA3GameAPI.h"
#include "GameLogic/KWMetaGameLogic.h"
#include "GameLogic/RA3GameLogic.h"
#include "GameClient/RA3DrawableExtension.h"

DECLARE_PERF_TIMER(RA3GameLogic_updates)

RA3GameLogic *RA3GameLogic::s_instance = nullptr;

//-------------------------------------------------------------------------------------------------
GameLogicExtension *GameLogicExtension::create()
{
	if (TheGlobalData && TheGlobalData->m_ra3Only)
		return NEW RA3GameLogic;
	return NEW GameLogicExtension;
}

//-------------------------------------------------------------------------------------------------
GameLogicExtension &GameLogicExtension::current()
{
	static GameLogicExtension s_zeroHour;
	return TheGameLogic && TheGameLogic->getExtension() ? *TheGameLogic->getExtension() : s_zeroHour;
}

//-------------------------------------------------------------------------------------------------
RA3GameLogic::RA3GameLogic()
{
	for (Int i = 0; i < MAX_SLOTS; ++i)
		m_spellBookID[i] = INVALID_ID;
	s_instance = this;
}

//-------------------------------------------------------------------------------------------------
RA3GameLogic::~RA3GameLogic()
{
	s_instance = nullptr;
}

//-------------------------------------------------------------------------------------------------
void RA3GameLogic::reset()
{
	Thing::setLeastHeight( 0.0f );
	Thing::setPlacing( nullptr );
	RA3Game::reset();
	m_replaced.clear();		// (4F7B20)
	RA3OrderChain::reset();	// OpenCNC (S3-1)
	RA3Formation::reset();	// OpenCNC (IDA round 13)
	RA3WeaponSet::ra3ListHandedShots( nullptr );
	RA3BuildabilityGrid::resetCreated();
	RA3Suppression::reset();	// OpenCNC (rules 4, E138 12-01, NBM-3)
	RA3DistributedMoney::reset();
	RA3Crush::resetPending();	// OpenCNC (rules 4, E138 12-01, NBM-2)
	RA3ExperienceTracker::resetGrants();	// OpenCNC (rules 4, E151 12-05, XP-3)
	CC3KWBodyFilterExtensions::resetAllCaptureTimers();
	if (TheRA3DOTManager)
		TheRA3DOTManager->reset();
}

//-------------------------------------------------------------------------------------------------
void RA3GameLogic::resetObjects()
{
	RA3GlobalSettings1C::clearObjectRegistry();
	RA3EjectPassengersUpdate::clearOrphanedFlights();
}

//-------------------------------------------------------------------------------------------------
// OpenCNC (rules 4, IDA round 25 C (a)): Red Alert 3's update order (the phase arrays) for this game, with Red Alert 3's
// rule set and the full rules 4 (the new physics and the state machines: physics alone made t12_head worse); fixed now, before any object is registered. GGC_RA3_UPDATE_ORDER_OLD=1: the heap
void RA3GameLogic::onGameRules( Bool nothingRegistered )
{
	RA3Pathfinder::chooseForGame();
	// (6D3A40, E1) above the ground is higher than 0.0001. GGC_RA3_GROUND_EPS_OLD=1: than 0
	RA3Placing::choose();
	Thing::setLeastHeight( RA3ObjectExtension::isNew( GGC_LOGIC_ENV("GGC_RA3_GROUND_EPS_OLD") ) ? 0.0001f : 0.0f );
	const Bool orderOld = GGC_LOGIC_ENV("GGC_RA3_UPDATE_ORDER_OLD") && GGC_LOGIC_ENV("GGC_RA3_UPDATE_ORDER_OLD")[0] == '1';
	clearUpdates();
	m_updateOrder = !orderOld && OpenCNCRules::has(OpenCNCRules::FEATURE_NEW_PHYSICS)
		&& OpenCNCRules::has(OpenCNCRules::FEATURE_RA3_STATE_MACHINE) && nothingRegistered;
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
/// OpenCNC (rules 4, E131 2026-12-01, SD-3 / R44A-2 of claude_docs/r44_result_A.md 2 (a), seed_1130.md 3.2 / 4.2): Red Alert 3's
/// start draws (61BBB0: 613160 the start positions first, then 61B770 the factions and colours; E2; t44s E3: t22d-2 one start
/// and six of its commentator's, then two colours of 7; t23 the commentator's start, three colours): no draws thrown away
/// before a random faction (CE2FCC is read by the recorder only, E2); each inline draw the word % n (a draw for n = 1 too);
/// every occupied slot's random colour (the commentator's, an observer's, too: the colours of the data, Red Alert 3's 7).
/// GGC_RA3_START_DRAWS_OLD=1: as before (the colours first, the draws thrown away)
Bool RA3GameLogic::positionsBeforeSides() const
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_START_DRAWS_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

/// each inline draw the word % n (61BA1B the faction: % 1001 % the list's length, randomFactionIndex; 61BB42 the colour, t44s E3: 7; 613715 /
/// 6137F3 the position). One place or one colour to choose from: no draw (613702, 6137E0, 61BB2C, E2; Uprising's colours 626FDC, E2).
/// GGC_RA3_ONE_CHOICE_DRAW_OLD=1: a draw then too
Int RA3GameLogic::randomStartIndex( Int count ) const
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_ONE_CHOICE_DRAW_OLD");
	if (count <= 1 && positionsBeforeSides() && Sage::isRedAlert3Family() && !(old != nullptr && old[0] == '1'))
		return 0;
	return positionsBeforeSides() ? GetGameLogicRandomModulo( count, __FILE__, __LINE__ ) : GameLogicExtension::randomStartIndex( count );
}

/** (613160, E1) beside the nearest player of his team; without one far from all the others: the sum of the distances. The places are gone through
	* once, and each distance is weighed as it comes: what was found before the first team mate was seen stays the mark to beat (the original's
	* own). GGC_RA3_START_MATES_OLD=1: beside the first of the team that got its place by the draw */
Int RA3GameLogic::pickStartPosition( const GameInfo &game, Int slotNum, Int places, const Real *distances ) const
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_START_MATES_OLD");
	if (!Sage::isRedAlert3Family() || !RA3Pathfinder::ra3Rules4Game() || (old != nullptr && old[0] == '1'))
		return -1;
	if (places > MAX_SLOTS)
		places = MAX_SLOTS;
	const GameSlot *at[MAX_SLOTS] = { nullptr };
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		const GameSlot *slot = game.getConstSlot( i );
		if (slot != nullptr && slot->isOccupied() && slot->getPlayerTemplate() != PLAYERTEMPLATE_OBSERVER && slot->getStartPos() >= 0 && slot->getStartPos() < places)
			at[slot->getStartPos()] = slot;
	}
	const auto distance = [distances]( Int from, Int to ) { return distances[from * MAX_SLOTS + to]; };

	Int best = -1;
	Real mark = 0.0f;
	for (Int place = 0; place < places && best < 0; ++place)
	{
		if (at[place] != nullptr)
			continue;
		best = place;
		for (Int other = 0; other < places; ++other)
			if (at[other] != nullptr)
				mark += distance( place, other );
	}

	const Int team = game.getConstSlot( slotNum )->getTeamNumber();
	Bool hasMate = FALSE;
	for (Int place = 0; place < places; ++place)
	{
		if (at[place] != nullptr)
			continue;
		Real all = 0.0f;
		for (Int other = 0; other < places; ++other)
		{
			if (at[other] == nullptr)
				continue;
			Bool better = FALSE;
			Real value = distance( place, other );
			if (team > -1 && at[other]->getTeamNumber() == team)
			{
				hasMate = TRUE;
				better = value < mark;
			}
			else if (!hasMate)
			{
				all += value;
				value = all;
				better = value > mark;
			}
			if (better)
			{
				best = place;
				mark = value;
			}
		}
	}
	return best;
}

/// (the original's order: 61BBB0: 613160, then 61B770) then an original replay scenario's known results
void RA3GameLogic::onStartDrawn( GameInfo *game )
{
	RA3Game::checkStartDraws( game );
}

//-------------------------------------------------------------------------------------------------
/// the map's assets (its terrain textures are read with the map)
void RA3GameLogic::beforeMapLoad( const AsciiString &mapName )
{
	RA3Game::loadMapAssets( mapName );
}

/// the definitions of the objects the map places
void RA3GameLogic::afterMapLoad( const AsciiString &mapName )
{
	RA3Game::prepareMap( mapName );
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (Red Alert 3, 2026-11-04): the map's start as the original's. The order: IDA round 19 reader B 19.5.2 (E1:
	* 623E40 -> 6234A0 -> 616AF0, 83BF50, 616D60, 616E40); the counts: claude_docs/test13_ids.md (the construction yards'
	* ObjectIDs on five maps, E3). The IDs go, one at a time, from the first free one:
	* (1) the bridges, 9 + n each, in the map file's order (RA3BridgeBuilderBehavior::buildAll, 616AF0; n:
	*     GGC_RA3_BRIDGE_NSEG);
	* (2) the map's objects with KindOf WALK_ON_TOP_OF_WALL (616390 from 616AF0's end);
	* (3) each player's PlayerSpellBook (83BF50 / 83B430: one per player whose template names one; not an observer). Ours
	*     is made later, with his construction yard (placeNetworkBuildingsForPlayer, at his start), with the ID kept for it
	*     here; one that cannot be made leaves its ID unused;
	* (4) the rest of the map's objects (616390 from 616D60), in the file's order. 616390's rule: every one with a
	*     template is an object but a road's points (flags 6), a BRIDGE, an OPTIMIZED_PROP (a prop) and an
	*     OPTIMIZED_SOUND (the ambient sounds, Amb_*: a drawable without an object, which plays the sound as the object's
	*     did) unless the map gives it a name (objectName, CB0728, E2); none in a multiplayer game with bit 0 of
	*     objectDisabledGameplayTypes (CB0898, E2); not done, rare: SHRUBBERY dropped by an option in some single-player games
	*     (v58), an object of an absent Player_ slot without NEVER_CULL_FOR_MP (none on test13's maps); (alignToTerrain:
	*     onMapObjectPlaced);
	* (5) the crate spawner when the game was set up with random crates (GameInfo+116, 616D60, E1; onMapObjectsMade);
	* (6) the construction yards, in the slots' order.
	* Red Alert 3's rule set; GGC_RA3_MAPOBJ_OLD=1: as before (no IDs kept; the map's objects by the Generals branches) */
//-------------------------------------------------------------------------------------------------
static Bool mapStartRule()
{
	const Bool old = GGC_LOGIC_ENV("GGC_RA3_MAPOBJ_OLD") && GGC_LOGIC_ENV("GGC_RA3_MAPOBJ_OLD")[0] == '1';
	return !old && OpenCNCRules::ruleSetOf(nullptr) == OpenCNCRules::RULESET_RA3;
}

void RA3GameLogic::beforeMapObjects( Bool loadingSaveGame )
{
	for (Int i = 0; i < MAX_SLOTS; ++i)
		m_spellBookID[i] = INVALID_ID;
	m_idStart = m_idBridges = m_idWalls = m_idBooks = m_idMapObjects = (UnsignedInt)TheGameLogic->getObjectIDCounter();
	m_sounds = m_soundObjects = m_props = m_propsWereObjects = 0;

	// OpenCNC (Red Alert 3, bridges, commit 2): Red Alert 3's bridges from the map's bridge points (616AF0) with the rules'
	// "bridge", before the ordinary map objects (GGC_RA3_BRIDGE_AFTER=1: after them, below); not when loading a save (the
	// original's 6234A0 neither: the save has them)
	if (!loadingSaveGame && RA3BridgeBuilderBehavior::buildsBridges() && !RA3BridgeBuilderBehavior::buildsAfterMapObjects())
		RA3BridgeBuilderBehavior::buildAll(FALSE);
	m_idBridges = (UnsignedInt)TheGameLogic->getObjectIDCounter();
}

//-------------------------------------------------------------------------------------------------
void RA3GameLogic::onStartObjectMade( Object *obj, Player *owner )
{
	if (RA3ObjectExtension::purchasePriceOn() && owner != nullptr)
		RA3ObjectExtension::setPurchasePrice(obj, (Real)obj->getTemplate()->calcCostToBuild(owner));
}

/// OpenCNC (rules 4, E207 12-08, 9-6 LOADED_FROM_MAP: R48C-19 / R48C-20, claude_docs r48 result C, second part, 6-3) the original makes the map's
/// objects (616390) and the start buildings (605240) with status 134 LOADED_FROM_MAP in their initial status mask (the construction 7C1C90
/// copies it in, 7C21B6, E2), then runs each module's build interface vt+8 (727270): SpawnBehavior's 6E53B0 wakes a SpawnOnUnpack
/// spawner of such an object at now + trunc(15 x InitialDelay) (E1). Ours: Red Alert 3's status set (RA3WeaponStatuses: not in the CRC,
/// saved) where GameLogic makes the object from the map's object (the bridge-like pass and the main pass, before the build-complete
/// loop: 727270's place) and on the start yard (placeNetworkBuildingsForPlayer), then its SpawnOnUnpack spawners woken
/// (SpawnBehavior::ra3WakeLoadedFromMap). Not on what a scenario, a builder, an OCL or a script makes, nor the bridges from the bridge
/// points (616AF0, E0), the spell book or the start units (E0). Its readers: RA3Construction's ra3UnpackHeld (758F70 / 775270: the
/// unpack neither begins nor finishes; ours never begins on these, no change), 6E53B0 (made before their first update: no change).
/// Not read: 4F6490's BLOCKED areas (R50-12, r50_result_D: only BaseOreNode has one, and its StructureUnpackUpdate's finish 6F71C0 -> 4F6880
/// registers it whatever 134: RA3Construction blocksCells agrees), the powers' charge start (R50-12: 737EC0 at the waking with 134, 737EE0
/// at the finish without it, one start each, 720300 the same: ours the constructor, a building put down at its finish, E248 12-13
/// BUILT_POWER_CHARGE).
/// GGC_RA3_LOADED_FROM_MAP_OLD=1 (and rules 2 / 3, Generals): none of it, as before
enum NameRule { NAMES_BY_SWITCH, SLOT_NAMES, START_NAMES };
static NameRule s_nameRule = NAMES_BY_SWITCH;		///< the loaded save's, else the switch's

Bool RA3GameLogic::namesByStart()
{
	if (RA3Scripts::uprisingRules())
		return TRUE;
	if (s_nameRule != NAMES_BY_SWITCH)
		return s_nameRule == START_NAMES;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_SLOT_NAME_OLD");
	return Sage::isRedAlert3Family() && RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

/// (6229B0, E1; Uprising 0x62D830) a player has the name of the map's side for his start position
AsciiString RA3GameLogic::getSlotPlayerName( const GameInfo &game, Int slot ) const
{
	const GameSlot *s = game.getConstSlot(slot);
	if (!namesByStart() || !s)
		return GameLogicExtension::getSlotPlayerName(game, slot);
	AsciiString name;
	// (once the game has begun an observer's slot has the observers' template, and a start position)
	const PlayerTemplate *pt = s->getPlayerTemplate() >= 0 ? ThePlayerTemplateStore->getNthPlayerTemplate(s->getPlayerTemplate()) : nullptr;
	if (s->getPlayerTemplate() == PLAYERTEMPLATE_OBSERVER || s->getStartPos() < 0 || (pt && pt->isObserver()))
		name.format("Observer_%d", slot + 1);
	else
		name.format("Player_%d", s->getStartPos() + 1);
	return name;
}

/// (868610, E1; Uprising 0x876C70) GGC_RA3_SIDES_OLD=1, and the other games: every side of FactionCivilian stays (PlyrNeutral, SkirmishCivilian and
/// SkirmishNeutral too, and the neutral one is made again after the players), no team does
enum SideRule { BY_SWITCH, EVERY_SIDE, ORIGINAL_SIDES };
static SideRule s_sideRule = BY_SWITCH;		///< the loaded save's, else the switch's

static Bool sidesAsOriginal()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_SIDES_OLD");
	if (!RA3Scripts::uprisingRules() && s_sideRule != BY_SWITCH)
		return s_sideRule == ORIGINAL_SIDES;
	return RA3Scripts::uprisingRules() || (Sage::isRedAlert3Family() && RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1'));
}

Bool RA3GameLogic::savesSideRule() const
{
	return Sage::isRedAlert3Family();
}

/// a save from before this was written has every side, one from before version 4 names its players by their slots
void RA3GameLogic::xferSideRule( Xfer *xfer, Int version )
{
	Bool original = version >= 3 && sidesAsOriginal(), byStart = version >= 4 && namesByStart();
	if (version >= 3)
		xfer->xferBool( &original );
	if (version >= 4)
		xfer->xferBool( &byStart );
	if (xfer->getXferMode() == XFER_LOAD)
	{
		s_sideRule = original ? ORIGINAL_SIDES : EVERY_SIDE;
		s_nameRule = byStart ? START_NAMES : SLOT_NAMES;
	}
}

static Bool staysOnTheMap( const AsciiString &side )
{
	return side.isEmpty() || side == "PlyrCivilian" || side == "PlyrCreeps";
}

/// GGC_RA3_SIDE_TEAMS_OLD=1: a team stays by its owner's name, the first of two alike; no teamSkirmishHuman; a side that stays is a skirmish side
/// too; a team a player takes in another's place has that one's place in the list
static Bool sideTeamsAsOriginal()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_SIDE_TEAMS_OLD");
	return !(old != nullptr && old[0] == '1');
}

/// (Uprising 876C70, 864D20, 852FF0, 858050, E1: the steps of 868610, 8562F0, 844A70 and 849AA0) as in Red Alert 3. GGC_RAU_SLOT_SIDES_OLD=1: a player
/// has the teams and the scripts of the map's side of his name only
static Bool uprisingSidesTheSame()
{
	const char *old = GGC_LOGIC_ENV("GGC_RAU_SLOT_SIDES_OLD");
	return !(old != nullptr && old[0] == '1');
}

/// (863EE0, 863D60, 855240, E1) put last; of two with one owner and one name only the one put last is made
static void addTeamLast( const Dict &team )
{
	Int there = -1;
	if (TheSidesList->findTeamInfo(const_cast<Dict &>(team).getAsciiString(TheKey_teamName), &there) != nullptr)
		TheSidesList->removeTeam(there);
	TheSidesList->addTeam(&team);
}

/** (868610, E1; Uprising 0x876C70) of the map's sides only the neutral one, PlyrCivilian and PlyrCreeps stay, played by nobody; (868610) and
	* the teams whose owner stayed, or that have none, in the map's order. The others are the skirmish sides, and with them always, last, an empty
	* SkirmishHuman (a human's, FactionCivilian) and his teamSkirmishHuman: ours has the team only, giveSkirmishSides asks for him by his name.
	* (Not here: the teams of a side's library maps, 868480 -> 867FA0; ours are the scripts', RA3Scripts) */
void RA3GameLogic::onSidesPrepared()
{
	if (!TheGameLogic->isLoadingSave())
	{
		s_sideRule = BY_SWITCH;
		s_nameRule = NAMES_BY_SWITCH;
	}
	if (!sidesAsOriginal())
		return;
	Int before = TheSidesList->getNumSides();
	for (Int i = 0; i < TheSidesList->getNumSkirmishSides(); ++i)
	{
		Dict side = *TheSidesList->getSkirmishSideInfo(i)->getDict();
		if (!staysOnTheMap(side.getAsciiString(TheKey_playerName)))
			continue;
		side.setBool(TheKey_playerIsHuman, FALSE);
		TheSidesList->addSide(&side);
	}
	for (; before > 0; --before)
		TheSidesList->removeSide(0);

	if (RA3Scripts::uprisingRules() && !uprisingSidesTheSame())
		return;		// (its teams: onSlotSidesMade)
	if (!sideTeamsAsOriginal())
	{
		for (Int i = 0; i < TheSidesList->getNumSkirmishTeams(); ++i)
		{
			Dict *team = TheSidesList->getSkirmishTeamInfo(i)->getDict();
			if (staysOnTheMap(team->getAsciiString(TheKey_teamOwner)) && !TheSidesList->findTeamInfo(team->getAsciiString(TheKey_teamName)))
				TheSidesList->addTeam(team);
		}
		return;
	}
	for (Int i = 0; i < TheSidesList->getNumSkirmishTeams(); ++i)
	{
		const Dict team = *TheSidesList->getSkirmishTeamInfo(i)->getDict();
		const AsciiString owner = team.getAsciiString(TheKey_teamOwner);
		if (owner.isEmpty() || TheSidesList->findSideInfo(owner) != nullptr)
			addTeamLast(team);
	}
	Dict human;
	human.setAsciiString(TheKey_teamName, "teamSkirmishHuman");
	human.setAsciiString(TheKey_teamOwner, "SkirmishHuman");
	human.setBool(TheKey_teamIsSingleton, TRUE);
	TheSidesList->addSkirmishTeam(&human);
}

/// (844A70, E1: the template's own two numbers) the first of the skirmish sides with that faction, -1: none
static Int skirmishSideOf( const AsciiString &faction )
{
	const PlayerTemplate *wanted = ThePlayerTemplateStore->findPlayerTemplate(NAMEKEY(faction));
	for (Int i = 0; wanted != nullptr && i < TheSidesList->getNumSkirmishSides(); ++i)
	{
		// (868610) one that stayed is none of them
		if (sideTeamsAsOriginal() && staysOnTheMap(TheSidesList->getSkirmishSideInfo(i)->getDict()->getAsciiString(TheKey_playerName)))
			continue;
		const AsciiString his = TheSidesList->getSkirmishSideInfo(i)->getDict()->getAsciiString(TheKey_playerFaction);
		if (ThePlayerTemplateStore->findPlayerTemplate(NAMEKEY(his)) == wanted)
			return i;
	}
	return -1;
}

static Int skirmishSideNamed( const AsciiString &name )
{
	for (Int i = 0; i < TheSidesList->getNumSkirmishSides(); ++i)
		if (TheSidesList->getSkirmishSideInfo(i)->getDict()->getAsciiString(TheKey_playerName) == name)
			return i;
	return -1;
}

/// (8562F0, 849AA0, E1) the teams of a side of the map's become the player's, one of a name he has already in its place. 1.12 knows a team as
/// "<owner>/<name>", so do our scripts; "team<Side>" becomes "team<Player>"
static void takeTeams( const AsciiString &side, const AsciiString &player )
{
	const std::string his = std::string("team") + side.str();
	for (Int i = 0; i < TheSidesList->getNumSkirmishTeams(); ++i)
	{
		Dict team = *TheSidesList->getSkirmishTeamInfo(i)->getDict();
		if (team.getAsciiString(TheKey_teamOwner) != side)
			continue;
		const AsciiString called = team.getAsciiString(TheKey_teamName);
		const char *slash = strchr(called.str(), '/'), *bare = slash != nullptr ? slash + 1 : called.str();
		AsciiString name;
		name.format(his == bare ? "team%s" : "%s/%s", player.str(), bare);
		team.setAsciiString(TheKey_teamName, name);
		team.setAsciiString(TheKey_teamOwner, player);
		if (sideTeamsAsOriginal())
			addTeamLast(team);
		else if (TeamsInfo *there = TheSidesList->findTeamInfo(name))
			there->init(&team);
		else
			TheSidesList->addTeam(&team);
	}
}

/// (8562F0, E1) a computer player's own teams, before he gets those of his skirmish side
static void dropTeamsOf( const AsciiString &player )
{
	for (Int i = TheSidesList->getNumTeams(); i-- > 0;)
		if (TheSidesList->getTeamInfo(i)->getDict()->getAsciiString(TheKey_teamOwner) == player)
			TheSidesList->removeTeam(i);
}

/** (868610, 8562F0, 849AA0, E1; Uprising 876C70, 864D20, 858050) whose scripts and teams each side has: one that stayed on the map its own; a computer those of the first skirmish
	* side of his faction, instead of the teams he had; a human who plays those of SkirmishHuman; then either also those of the map's side with
	* his own name (Player_1), whose scripts stand for the others' of the same names. Several may have the same side's: each a copy */
static void giveSkirmishSides()
{
	std::vector<Int> scriptsOf, ownScripts;
	for (Int i = 0; i < TheSidesList->getNumSides(); ++i)
	{
		const Dict *side = TheSidesList->getSideInfo(i)->getDict();
		const AsciiString name = side->getAsciiString(TheKey_playerName), faction = side->getAsciiString(TheKey_playerFaction);
		const PlayerTemplate *pt = ThePlayerTemplateStore->findPlayerTemplate(NAMEKEY(faction));
		const Bool plays = !staysOnTheMap(name) && pt != nullptr && !pt->isObserver();
		const Bool human = side->getBool(TheKey_playerIsHuman);
		Bool exists = FALSE;
		Int from = -1, own = -1;
		if (staysOnTheMap(name))
			from = skirmishSideNamed(name);
		else if (plays && human)
			from = skirmishSideNamed("SkirmishHuman");
		else if (plays && side->getBool(TheKey_playerIsSkirmish, &exists))
			from = skirmishSideOf(faction);
		if (plays && (human || from >= 0))
		{
			if (!human)
				dropTeamsOf(name);
			if (human && sideTeamsAsOriginal())
				takeTeams("SkirmishHuman", name);		// (there is always one: onSidesPrepared)
			else if (from >= 0)
				takeTeams(TheSidesList->getSkirmishSideInfo(from)->getDict()->getAsciiString(TheKey_playerName), name);
			own = skirmishSideNamed(name);
			if (own >= 0)
				takeTeams(name, name);
		}
		scriptsOf.push_back(from);
		ownScripts.push_back(own);
	}
	TheSidesList->validateSides();		// (OpenCNC: everybody has a "team<Player>")
	RA3Scripts::copySideScripts(scriptsOf, ownScripts);
}

/// (6229B0's end, 6227A0, E1) PlyrCreeps has no allies, and everybody who plays or looks on is his enemy, as he is theirs
static void makeCreepsEnemies()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_CREEPS_ENEMY_OLD");
	SidesInfo *creeps = TheSidesList->findSideInfo("PlyrCreeps");
	if (creeps == nullptr || TheGameInfo == nullptr || !Sage::isRedAlert3Family() || (old != nullptr && old[0] == '1'))
		return;
	AsciiString everybody;
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		const GameSlot *slot = TheGameInfo->getConstSlot(i);
		const AsciiString name = slot != nullptr && slot->isOccupied() ? GameLogicExtension::current().getSlotPlayerName(*TheGameInfo, i) : AsciiString::TheEmptyString;
		SidesInfo *side = name.isNotEmpty() ? TheSidesList->findSideInfo(name) : nullptr;
		if (side == nullptr)
			continue;
		AsciiString enemies = side->getDict()->getAsciiString(TheKey_playerEnemies);
		enemies.concat(" PlyrCreeps");
		side->getDict()->setAsciiString(TheKey_playerEnemies, enemies);
		everybody.concat(' ');
		everybody.concat(name);
	}
	creeps->getDict()->setAsciiString(TheKey_playerAllies, AsciiString::TheEmptyString);
	creeps->getDict()->setAsciiString(TheKey_playerEnemies, everybody);
}

/// (6229B0, E1) the setup's handicaps, on the players' sides
static void giveHandicaps()
{
	for (Int i = 0; i < MAX_SLOTS && TheGameInfo != nullptr && Sage::isRedAlert3Family(); ++i)
	{
		const GameSlot *slot = TheGameInfo->getConstSlot(i);
		if (slot == nullptr || !slot->isOccupied() || slot->getHandicap() == 0)
			continue;
		if (SidesInfo *side = TheSidesList->findSideInfo(GameLogicExtension::current().getSlotPlayerName(*TheGameInfo, i)))
			side->getDict()->setInt(NAMEKEY("playerHandicap"), slot->getHandicap());
	}
}

void RA3GameLogic::onSlotSidesMade()
{
	giveHandicaps();
	makeCreepsEnemies();
	if (!sidesAsOriginal())
		return;
	if (!RA3Scripts::uprisingRules() || uprisingSidesTheSame())
	{
		giveSkirmishSides();
		return;
	}
	// (GGC_RAU_SLOT_SIDES_OLD=1: Uprising 0x858050 alone) a player gets the teams and the scripts of the map's side that has his name; those of the
	// sides that stayed stay too
	for (Int i = 0; i < TheSidesList->getNumSkirmishTeams(); ++i)
	{
		Dict d = *TheSidesList->getSkirmishTeamInfo(i)->getDict();
		const AsciiString owner = d.getAsciiString(TheKey_teamOwner);
		if (owner.isEmpty() || !TheSidesList->findSideInfo(owner))
			continue;
		AsciiString name = d.getAsciiString(TheKey_teamName);
		AsciiString defaultName("team");
		defaultName.concat(owner);
		if (name != defaultName && !strchr(name.str(), '/'))
		{
			// (as ParseTeamsListDataChunk's: how the objects and the scripts call it)
			AsciiString fullName(owner);
			fullName.concat('/');
			fullName.concat(name);
			name = fullName;
			d.setAsciiString(TheKey_teamName, name);
		}
		if (TeamsInfo *existing = TheSidesList->findTeamInfo(name))
			existing->init(&d);
		else
			TheSidesList->addTeam(&d);
	}
	TheSidesList->validateSides();
	std::vector<AsciiString> mapSides;
	for (Int i = 0; i < TheSidesList->getNumSkirmishSides(); ++i)
		mapSides.push_back(TheSidesList->getSkirmishSideInfo(i)->getDict()->getAsciiString(TheKey_playerName));
	RA3Scripts::arrangeSideScripts(mapSides);
}

/// (8562F0; Uprising 864D20) his teams are given before there are players: giveSkirmishSides
Bool RA3GameLogic::ownsSlotTeams() const
{
	return sidesAsOriginal();
}

/// (616390, E1; Uprising 0x621F40) an object the map gives to a Player_N who does not play is not made, but for the KindOf NEVER_CULL_FOR_MP. A
/// prop and an ambient sound are there whoever has them: neither way asks. GGC_RA3_MAP_PROP_OWNER_OLD=1: they are not
static Bool propsHaveNoOwner()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_MAP_PROP_OWNER_OLD");
	return Sage::isRedAlert3Family() && !(old != nullptr && old[0] == '1');
}

static Bool ownerIsMissing( const MapObject *mapObject, const ThingTemplate *tt )
{
	if (!RA3GameLogic::namesByStart() || !TheGameInfo)
		return FALSE;
	Bool exists = FALSE;
	const AsciiString owner = const_cast<MapObject *>(mapObject)->getProperties()->getAsciiString(TheKey_originalOwner, &exists);
	if (!exists || strncmp(owner.str(), "Player_", 7) != 0 || TheTeamFactory->findTeam(owner))
		return FALSE;
	return !RA3GameObjectTemplate::isNamedKindOf(tt, "NEVER_CULL_FOR_MP");
}

/// (Uprising 0x57E7C0, 0x57EC80) PlyrCreeps, who has a playable faction, is not one of those who are left, and never beaten
Bool RA3GameLogic::countsForVictory( const Player *player ) const
{
	return !RA3Scripts::uprisingRules() || player == nullptr || TheNameKeyGenerator->keyToName(player->getPlayerNameKey()) != "PlyrCreeps";
}

void RA3GameLogic::onStartObjectReady( Object *obj )
{
	RA3Scripts::notifyObjectReady( obj );
	if (RA3Pathfinder::get() != nullptr)
		RA3Pathfinder::get()->ra3ClaimBirthPlace( obj, *obj->getPosition() );		// (605240 -> 6DD250: one placed once the cells are there)
}

void RA3GameLogic::onLoadedFromMap( Object *obj )
{
	if (obj == nullptr || !RA3Pathfinder::ra3Rules4Game())
		return;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_LOADED_FROM_MAP_OLD");
	if (old != nullptr && old[0] == '1')
		return;
	RA3WeaponStatuses::set(obj, "LOADED_FROM_MAP", TRUE);
	RA3SpawnBehavior::wakeLoadedFromMap(obj, TheGameLogic->getFrame());
}

/** (83B430, E1; Uprising 84A090 the same) by the game's mode: SpellBookMP in a skirmish and on a network (4D4590), else SpellBookSP; none when that one is empty.
	* GGC_RA3_SPELL_BOOK_MODE_OLD=1: by whether the map has scripts */
static AsciiString spellBookOf( const RA3PlayerTemplate *type )
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_SPELL_BOOK_MODE_OLD");
	if ((old != nullptr && old[0] == '1') || Sage::tiberiumGame())
		return type->getSpellBookForMode( RA3Scripts::hasRA3Scripts() );
	const Bool many = !TheGameLogic->isInSinglePlayerGame() && !TheGameLogic->isInShellGame();
	return many ? type->getSpellBookMP() : type->getSpellBookSP();
}

/// (3): one ID for each player (an occupied slot, not an observer's) whose template names a spell book we have, in the
/// slots' order
void RA3GameLogic::reserveSpellBookIDs()
{
	m_idWalls = (UnsignedInt)TheGameLogic->getObjectIDCounter();
	if (TheGameInfo != nullptr && mapStartRule())
	{
		for (Int i = 0; i < MAX_SLOTS; ++i)
		{
			GameSlot *slot = TheGameInfo->getSlot(i);
			if (slot == nullptr || !slot->isOccupied() || slot->getPlayerTemplate() == PLAYERTEMPLATE_OBSERVER)
				continue;
			const PlayerTemplate *pt = ThePlayerTemplateStore->getNthPlayerTemplate(slot->getPlayerTemplate());
			const RA3PlayerTemplate *ra3Pt = (pt && TheRA3PlayerTemplateStore)
				? TheRA3PlayerTemplateStore->findPlayerTemplateByKey(pt->getNameKey())
				: nullptr;
			const AsciiString spellBookName = ra3Pt
				? spellBookOf(ra3Pt)
				: AsciiString::TheEmptyString;
			if (spellBookName.isNotEmpty() && TheThingFactory->findTemplate(spellBookName, FALSE))
			{
				m_spellBookID[i] = TheGameLogic->allocateObjectID();
				// OpenCNC (rules 4, E131 12-01, SD-4 / R44A-3): the original makes the book here (83B430 -> 4D8420; t44s E3: its
				// draw is the load's first): its draw here; ours, made later with the ID kept, draws none then
				rollKeptID();
			}
		}
	}
	m_idBooks = (UnsignedInt)TheGameLogic->getObjectIDCounter();
}

//-------------------------------------------------------------------------------------------------
/// with the original's rule the map's objects in two passes, as its 616390 is called twice: the WALK_ON_TOP_OF_WALL ones
/// (2), the spell books' IDs (3), then the rest (4); one pass otherwise
Int RA3GameLogic::getMapObjectPasses() const
{
	return mapStartRule() ? 2 : 1;
}

void RA3GameLogic::beginMapObjectPass( Int pass )
{
	if (pass == getMapObjectPasses() - 1)
		reserveSpellBookIDs();
}

/// (4): an OPTIMIZED_SOUND the map gives a sound of its own (objectSoundAmbient, a string that is not empty) is an object
/// OpenCNC (diagnosis, 2026-11-04): with the original's rule, which of the map's objects take the Generals branches again
/// (a tree, prop or fluff the old rule did not make an object of; an ambient sound an object again), to find which of
/// the new objects changes a scenario. GGC_RA3_MAPOBJ_DIAG=<groups> (comma list: tree, prop, fluff, shrub, amb, all),
/// GGC_RA3_MAPOBJ_DIAG_NEAR=x,y,r (only those within r of x, y) / _FAR=x,y,r (only those further), GGC_RA3_MAPOBJ_DIAG_NAME=<a
/// part of the template's name>. Nothing set: none
static Bool mapObjDiag(const char *group, const ThingTemplate *tt, const Coord3D *pos)
{
	static const char *s_groups = getenv("GGC_RA3_MAPOBJ_DIAG");
	static const char *s_name = getenv("GGC_RA3_MAPOBJ_DIAG_NAME");
	static const char *s_near = getenv("GGC_RA3_MAPOBJ_DIAG_NEAR");
	static const char *s_far = getenv("GGC_RA3_MAPOBJ_DIAG_FAR");
	if (s_groups == nullptr && s_name == nullptr)
		return FALSE;
	if (s_groups != nullptr && strstr(s_groups, group) == nullptr && strstr(s_groups, "all") == nullptr)
		return FALSE;
	if (s_name != nullptr && strstr(tt->getName().str(), s_name) == nullptr)
		return FALSE;
	Real x, y, r;
	if (s_near != nullptr && sscanf(s_near, "%f,%f,%f", &x, &y, &r) == 3
		&& (pos->x - x) * (pos->x - x) + (pos->y - y) * (pos->y - y) > r * r)
		return FALSE;
	if (s_far != nullptr && sscanf(s_far, "%f,%f,%f", &x, &y, &r) == 3
		&& (pos->x - x) * (pos->x - x) + (pos->y - y) * (pos->y - y) <= r * r)
		return FALSE;
	return TRUE;
}

static Bool soundOfItsOwn(MapObject *pMapObj)
{
	Dict *d = pMapObj->getProperties();
	const char *old = GGC_LOGIC_ENV("GGC_RA3_MAP_SOUND_NAME_OLD");
	if (Sage::isRedAlert3Family() && !(old != nullptr && old[0] == '1'))
		return d != nullptr && d->getType(TheKey_objectName) == Dict::DICT_ASCIISTRING && d->getAsciiString(TheKey_objectName).isNotEmpty();
	if (d == nullptr || d->getType(TheKey_objectSoundAmbient) != Dict::DICT_ASCIISTRING)
		return FALSE;
	return d->getAsciiString(TheKey_objectSoundAmbient).isNotEmpty();
}

/// (616390, CB0898: objectDisabledGameplayTypes, bit 0)
static Bool isNotInMultiplayer(MapObject *pMapObj)
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_MAP_NOT_IN_MP_OLD");
	if (!Sage::isRedAlert3Family() || (old != nullptr && old[0] == '1') || !TheGameEngine->isMultiplayerSession())
		return FALSE;
	static const NameKeyType key = NAMEKEY("objectDisabledGameplayTypes");
	const Dict *d = pMapObj->getProperties();
	return d != nullptr && d->getType(key) == Dict::DICT_INT && (d->getInt(key) & 1) != 0;
}

/// (616390 -> 53D040, 5B6310, E1) an ambient sound (OPTIMIZED_SOUND): the original asks the audio manager for a sound at the place, with the map's
/// settings for it, and keeps its handle; there is neither an object nor a drawable. Ours is played, and played again, by a drawable: one without a
/// draw module, so nothing is seen of it (from Drawable::onLevelStart on); no ObjectID
static Bool createAmbientDrawable(const ThingTemplate *tt, MapObject *pMapObj)
{
	Drawable *draw = TheThingFactory->newDrawable(tt);
	if (draw == nullptr)
		return FALSE;
	Coord3D pos = *pMapObj->getLocation();
	pos.z += TheTerrainLogic->getGroundHeight(pos.x, pos.y);
	draw->setOrientation(normalizeAngle(pMapObj->getAngle()));
	draw->setPosition(&pos);
	Object::updateDrawableValuesFromMapProperties(draw, pMapObj->getProperties());
	return TRUE;
}

/// (616390, 85DFC0, E1) whether the map wants it to lean with the ground (alignToTerrain), and how it then stands there
static Bool leansWithGround( const MapObject &mapObject, const Coord3D &at, Matrix3D &leaning )
{
	static const NameKeyType key = NAMEKEY("alignToTerrain");
	const Dict *d = const_cast<MapObject &>(mapObject).getProperties();
	if (d == nullptr || d->getType(key) != Dict::DICT_BOOL || !d->getBool(key))
		return FALSE;
	Coord3D normal;
	TheTerrainLogic->getLayerHeight(at.x, at.y, LAYER_GROUND, &normal);
	makeAlignToNormalMatrix(normalizeAngle(mapObject.getAngle()), at, normal, leaning);
	return TRUE;
}

static Bool addsLeaningProp( const MapObject &mapObject, const ThingTemplate *tt )
{
	const char *off = GGC_LOGIC_ENV("GGC_RA3_PROP_LEAN_OLD");
	const Bool old = off != nullptr && off[0] == '1';
	if (!Sage::isRedAlert3Family())
		return FALSE;
	Coord3D at = *mapObject.getLocation();
	at.z += TheTerrainLogic->getGroundHeight(at.x, at.y);
	const Real scale = RA3DrawableExtension::mapScale(const_cast<MapObject &>(mapObject).getProperties());
	Matrix3D place;
	if (old || !leansWithGround(mapObject, at, place))
	{
		if (scale == 1.0f)
			return FALSE;
		place.Make_Identity();
		place.Rotate_Z(normalizeAngle(mapObject.getAngle()));
		place.Set_Translation(Vector3(at.x, at.y, at.z));
	}
	TheTerrainVisual->addLeaningProp(tt, place, scale);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
// OpenCNC (Red Alert 3, 2026-11-04): the original's rule (mapStartRule, (2) and (4)):
// an object unless its KindOf has OPTIMIZED_PROP (a prop) or OPTIMIZED_SOUND (a drawable without an object,
// unless the map gives it a sound of its own); the branches below (trees, props, fluff, no trees) are not asked
GameLogicExtension::MapObjectUse RA3GameLogic::useMapObject( MapObject *mapObject, const ThingTemplate *tt, Int pass, Bool useTrees, Bool forceFluffToProp )
{
	if (isNotInMultiplayer(mapObject))
		return MAP_OBJECT_SKIPPED;
	if (!(mapStartRule() && propsHaveNoOwner()) && ownerIsMissing(mapObject, tt))
		return MAP_OBJECT_SKIPPED;
	if (!mapStartRule())
		return MAP_OBJECT_BY_KIND;
	if ((pass == 0) != (tt->isKindOf(KINDOF_WALK_ON_TOP_OF_WALL) != 0))
		return MAP_OBJECT_SKIPPED;	// (the other pass's)
	if (RA3GameObjectTemplate::of(tt).hasKindOfExtra(RA3GameObjectTemplate::RA3_KIND_OPTIMIZED_SOUND)
		&& !mapObjDiag("amb", tt, mapObject->getLocation()))
	{
		if (!soundOfItsOwn(mapObject))
		{
			if (createAmbientDrawable(tt, mapObject))
				++m_sounds;
			return MAP_OBJECT_SKIPPED;
		}
		++m_soundObjects;
	}
	const Bool isObject = !RA3GameObjectTemplate::of(tt).hasKindOfExtra(RA3GameObjectTemplate::RA3_KIND_OPTIMIZED_PROP);
	if (isObject && propsHaveNoOwner() && ownerIsMissing(mapObject, tt))
		return MAP_OBJECT_SKIPPED;
	// (diagnosis: GGC_RA3_MAPOBJ_DIAG*, above soundOfItsOwn) the Generals branches for this one
	if (isObject)
	{
		const Bool fluff = tt->isKindOf(KINDOF_CLEARED_BY_BUILD) && tt->getFenceWidth() == 0.0f;
		const char *group = (tt->isKindOf(KINDOF_SHRUBBERY) && !useTrees) ? "shrub"
			: tt->isKindOf(KINDOF_OPTIMIZED_TREE) ? "tree" : tt->isKindOf(KINDOF_PROP) ? "prop"
			: (fluff && forceFluffToProp) ? "fluff" : nullptr;
		if (group != nullptr && mapObjDiag(group, tt, mapObject->getLocation()))
			return MAP_OBJECT_BY_KIND;
	}
	if (!isObject && addsLeaningProp(*mapObject, tt))
	{
		onMapPropMade(TRUE);
		return MAP_OBJECT_SKIPPED;
	}
	return isObject ? MAP_OBJECT_IS_OBJECT : MAP_OBJECT_IS_PROP;
}

/** (Uprising 621BF0: 870510, 86EA80, E1; Red Alert 3's 616390 has no such step) an object the map puts into one of its water areas stands on that
	* water, the highest there above the ground, whatever height the map gives it; not an OPTIMIZED_PROP, a SIMPLE_OBJECT_PROP nor an INERT one.
	* GGC_RAU_MAP_OBJECT_WATER_OLD=1: where the map says */
static void putOnWater( Object *object )
{
	const char *old = GGC_LOGIC_ENV("GGC_RAU_MAP_OBJECT_WATER_OLD");
	if (!Sage::isUprisingData() || (old != nullptr && old[0] == '1'))
		return;
	const ThingTemplate *tt = object->getTemplate();
	if (RA3GameObjectTemplate::isNamedKindOf(tt, "OPTIMIZED_PROP") || RA3GameObjectTemplate::isNamedKindOf(tt, "SIMPLE_OBJECT_PROP") ||
		RA3GameObjectTemplate::isNamedKindOf(tt, "INERT"))
		return;
	Coord3D at = *object->getPosition();
	const ICoord3D point = { REAL_TO_INT_FLOOR(at.x + 0.5f), REAL_TO_INT_FLOOR(at.y + 0.5f), 0 };
	Real highest = 0.0f;
	TheTerrainLogic->isUnderwater(at.x, at.y, nullptr, &highest);		// (the ground, as it is read there)
	Bool found = FALSE;
	for (PolygonTrigger *area = PolygonTrigger::getFirstPolygonTrigger(); area != nullptr; area = area->getNext())
	{
		if (!area->isWaterArea() || area->getNumPoints() < 1 || (Real)area->getPoint(0)->z <= highest)
			continue;
		ICoord3D asked = point;
		if (!area->pointInTrigger(asked))
			continue;
		highest = (Real)area->getPoint(0)->z;
		found = TRUE;
	}
	if (!found)
		return;
	at.z = highest;
	object->setPosition(&at);
}

/// (616390, 85DFC0, E1) alignToTerrain: it leans with the ground
void RA3GameLogic::onMapObjectPlaced( Object *object, const MapObject *mapObject )
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_MAP_LEAN_OLD");
	Matrix3D leaning;
	if (Sage::isRedAlert3Family() && !(old != nullptr && old[0] == '1') && leansWithGround(*mapObject, *object->getPosition(), leaning))
		object->setTransformMatrix(&leaning);
	putOnWater(object);
}

void RA3GameLogic::onMapPropMade( Bool insteadOfObject )
{
	if (!mapStartRule())
		return;
	++m_props;
	if (insteadOfObject)
		++m_propsWereObjects;
}

//-------------------------------------------------------------------------------------------------
void RA3GameLogic::onMapObjectsMade()
{
	// (2026-11-04) Red Alert 3's rule set: the map's start, (1)-(4) (above placeNetworkBuildingsForPlayer)
	m_idMapObjects = (UnsignedInt)TheGameLogic->getObjectIDCounter();
	if (OpenCNCRules::ruleSetOf(nullptr) == OpenCNCRules::RULESET_RA3)
		fprintf(stderr, "[ra3ids] %s: bridges %u-%u, wall objects %u-%u, spell books %u-%u, map objects %u-%u (%u); %d props "
				"(%d of them OPTIMIZED_PROP the old branches made objects of), %d ambient sounds without an object, %d with "
				"a sound of their own as objects\n", mapStartRule() ? "the original's rule" : "GGC_RA3_MAPOBJ_OLD", m_idStart,
				m_idBridges - 1u, m_idBridges, m_idWalls - 1u, m_idWalls, m_idBooks - 1u, m_idBooks,
				m_idMapObjects - 1u, m_idMapObjects - m_idBooks, m_props, m_propsWereObjects, m_sounds,
				m_soundObjects);
	// (616D60, E1) the match was set up with random crates
	if (TheGameInfo != nullptr && TheGameInfo->hasRandomCrates() && Sage::isRedAlert3Family() && !TheGameLogic->isLoadingSave())
		RA3GlobalSettings1C::spawnRandomCrateSpawner();
}

/// OpenCNC (Red Alert 3, bridges, commit 2): GGC_RA3_BRIDGE_AFTER=1: Red Alert 3's bridges after the ordinary map objects
void RA3GameLogic::afterMapObjects( Bool loadingSaveGame )
{
	if (!loadingSaveGame && RA3BridgeBuilderBehavior::buildsBridges() && RA3BridgeBuilderBehavior::buildsAfterMapObjects())
		RA3BridgeBuilderBehavior::buildAll(TRUE);
}

//-------------------------------------------------------------------------------------------------
/// GGC_RA3_START_YARD_OLD=1, and the other games: where the waypoint is, and without a name
static Bool startYardAsOriginal()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_START_YARD_OLD");
	return Sage::isRedAlert3Family() && RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

/// (85B9D0) the ground there, or the water over it
static Real groundOrWater( const Coord3D &at )
{
	Real water = 0.0f;
	const Real ground = TheTerrainLogic->getGroundHeight( at.x, at.y );
	return TheTerrainLogic->isUnderwater( at.x, at.y, &water ) && water > ground ? water : ground;
}

/** (605370, 605240, E1) a player's start: his powers' object (ours: the original makes it elsewhere), then his faction's construction yard, its
	* corner on the grid as it will stand. No units: the data gives no faction any. (Not here: a start whose
	* waypointType, +96, is not Normal has no yard: the maps have none) */
Bool RA3GameLogic::placeStart( Int slotNum, Int startPos, Player *player, const PlayerTemplate *pt )
{
	if (Sage::kwMetaGameCoreOn() && KWMetaGame::TheKWMetaGameLogic().placeStart(slotNum, startPos, player, pt))
		return TRUE;
	AsciiString name;
	name.format("Player_%d_Start", startPos + 1);		// (the map's are counted from 1)
	const Waypoint *start = TheTerrainLogic->getFirstWaypoint();
	while (start != nullptr && !(start->getName() == name))
		start = start->getNext();
	DEBUG_ASSERTCRASH(start, ("Player %d has no starting waypoint (%s)", slotNum, name.str()));
	if (start == nullptr)
		return TRUE;
	Coord3D pos = *start->getLocation();
	pos.z = TheTerrainLogic->getGroundHeight( pos.x, pos.y );

	placeSpellBook( slotNum, player, pt, pos );
	if (pt->getStartingBuilding().isEmpty())
		return TRUE;
	const Bool original = startYardAsOriginal();
	if (original)
	{
		const ThingTemplate *building = TheThingFactory->findTemplate( pt->getStartingBuilding() );
		if (building != nullptr && building->isKindOf( KINDOF_STRUCTURE ))
			RA3PlacementAssist::snapCorner( building, pos, building->getPlacementViewAngle() );
		pos.z = groundOrWater( pos );
	}
	Object *yard = placeObjectAtPosition( slotNum, pt->getStartingBuilding(), pos, player, pt );
	if (yard == nullptr)
		return TRUE;
	if (original)
	{
		AsciiString flag;
		flag.format( "BASE_FLAG_%d", startPos + 1 );
		yard->setName( flag );
	}
	onLoadedFromMap( yard );
	player->onStructureCreated( nullptr, yard );
	settleStartYard( slotNum, yard );
	player->onStructureConstructionComplete( nullptr, yard, FALSE );
	return TRUE;
}

/** (61B770, E1) the factions a random one is drawn from: those of Type PLAYABLE (839570), in the order of the store. 853510 puts each last and then
	* sorts them all again (853370 -> 8500B0, E1) by the asset's type and its instance id, the hash of its name (839720, E1 + E2); the one of Type
	* NULL is always the first. The ids (global.12.manifest 11065 to 11073, E2) give Null 0, Observer 1, Japan 2, Commentator 3, Allies 4, Neutral 5,
	* Civilian 6, Random 7, Soviet 8, and so its replays number them (E3: 2, 3, 4 and 8 in tools/ra3/ref). So Japan, Allies, Soviet. Uprising the
	* same (626C20, 861AF0, 8484F0). count: how many the caller has, by their starting building; the same three. Not here: a map may name the
	* factions of each start position (52C3E0), none does. The place in the caller's list; -1: it is another list.
	* GGC_RA3_FACTION_ORDER_OLD=1: by their names, Allies, Japan, Soviet (Uprising: as our store has them) */
static Int placeInOurList( Int drawn, Int count )
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_RANDOM_SIDES_OLD"), *byName = GGC_LOGIC_ENV("GGC_RA3_FACTION_ORDER_OLD");
	const Bool byId = !(byName != nullptr && byName[0] == '1');
	if (!Sage::isRedAlert3Family() || (!byId && Sage::currentGame() != Sage::Game::RedAlert3) || (old != nullptr && old[0] == '1'))
		return -1;
	std::vector<std::pair<AsciiString, Int>> sides;
	for (Int i = 0; i < ThePlayerTemplateStore->getPlayerTemplateCount(); ++i)
	{
		const PlayerTemplate *pt = ThePlayerTemplateStore->getNthPlayerTemplate( i );
		if (pt != nullptr && !pt->getStartingBuilding().isEmpty())
			sides.push_back( { pt->getSide(), (Int)sides.size() } );
	}
	if ((Int)sides.size() != count)
		return -1;
	std::sort( sides.begin(), sides.end(), [byId]( const auto &a, const auto &b )
	{
		return byId ? Sage::instanceHash( a.first.str() ) < Sage::instanceHash( b.first.str() ) : a.first.compare( b.first ) < 0;
	} );
	return sides[drawn].second;
}

/// (61BA1B) the word % 1001 % the list's length. With both games' factions at once (ours, not the original's) the draw is mixed with the seed
/// and the slot, each faction as likely as the others. GGC_RA3_RANDOM_SIDES_OLD=1: by our store's order
Int RA3GameLogic::randomFactionIndex( Int slot, Int count ) const
{
	if (!Sage::isDualRauMode() || count <= 0)
	{
		const Int drawn = GameLogicExtension::randomFactionIndex( slot, count ), ours = placeInOurList( drawn, count );
		return ours >= 0 ? ours : drawn;
	}
	const UnsignedInt n = static_cast<UnsignedInt>(count);
	const UnsignedInt limit = (0xFFFFFFFFu / n) * n;
	UnsignedInt h = static_cast<UnsignedInt>(GetGameLogicRandomModulo(0xFFFFFFFFu, __FILE__, __LINE__))
		^ (GetGameLogicRandomSeed() * 0x9E3779B9u)
		^ (static_cast<UnsignedInt>(slot + 1) * 0x85EBCA6Bu);
	do
	{
		h ^= h >> 16;
		h *= 0x85EBCA6Bu;
		h ^= h >> 13;
		h *= 0xC2B2AE35u;
		h ^= h >> 16;
	} while (h >= limit);
	return static_cast<Int>(h % n);
}

//-------------------------------------------------------------------------------------------------
/// SPELL_BOOK_PLACE (83B430, E1; Uprising 84A090 the same): it is only made, so it is at the map's origin, and what its powers hurt is hurt from there (an armor's sides).
/// GGC_RA3_SPELL_BOOK_PLACE_OLD=1: where its player starts, or at 10, 10
static Coord3D spellBookPlace( const Coord3D &before )
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_SPELL_BOOK_PLACE_OLD");
	if (!Sage::isRedAlert3Family() || !RA3Pathfinder::ra3Rules4Game() || (old != nullptr && old[0] == '1'))
		return before;
	Coord3D origin;
	origin.zero();
	return origin;
}

//-------------------------------------------------------------------------------------------------
void RA3GameLogic::placeSpellBook( Int slotNum, Player *player, const PlayerTemplate *pt, Coord3D &pos )
{
	// OpenCNC (Red Alert 3, R6.7): the object that holds the player's powers (the secret protocols'), at the start
	// position, out of reach (it cannot be selected; it cannot die: ImmortalBody)
	const RA3PlayerTemplate *ra3Pt = (player && RA3Player::techManagerOf(player))
		? RA3Player::techManagerOf(player)->getPlayerTemplate()
		: nullptr;
	const AsciiString spellBookName = ra3Pt
		? spellBookOf(ra3Pt)
		: AsciiString::TheEmptyString;
	if (spellBookName.isNotEmpty()
		&& TheThingFactory->findTemplate(spellBookName, FALSE))
	{
		// (2026-11-04) with the ID kept for it at the map's start (reserveSpellBookIDs)
		const ObjectID kept = slotNum >= 0 && slotNum < MAX_SLOTS ? m_spellBookID[slotNum] : INVALID_ID;
		const ObjectID next = TheGameLogic->getObjectIDCounter();
		if (kept != INVALID_ID)
			TheGameLogic->setObjectIDCounter(kept);
		// OpenCNC (rules 4, E131 12-01, SD-4): its draw came with the kept ID (reserveSpellBookIDs): none now
		skipNextRoll(kept != INVALID_ID);
		Coord3D at = spellBookPlace(pos);
		Object *book = placeObjectAtPosition(slotNum, spellBookName, at, player, pt);
		skipNextRoll(FALSE);
		if (kept != INVALID_ID)
		{
			if ((UnsignedInt)TheGameLogic->getObjectIDCounter() != (UnsignedInt)kept + 1)
				fprintf(stderr, "[ra3ids] player %d's spell book took IDs %u-%u, not just %u\n", (int)slotNum, (unsigned)kept,
						(unsigned)TheGameLogic->getObjectIDCounter() - 1, (unsigned)kept);
			TheGameLogic->setObjectIDCounter(next);
		}
		if (book)
		{
			book->setStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_UNSELECTABLE));
			RA3Player::of(player)->setRA3SpellBook(book->getID());
		}
	}
}

//-------------------------------------------------------------------------------------------------
void RA3GameLogic::settleStartYard( Int slotNum, Object *building )
{
	if (OpenCNCRules::ruleSetOf(nullptr) == OpenCNCRules::RULESET_RA3)	// (2026-11-04) the map's start, (6)
		fprintf(stderr, "[ra3ids] slot %d: construction yard %u (%s)\n", (int)slotNum, (unsigned)building->getID(),
				building->getTemplate()->getName().str());
	// OpenCNC (rules 4, E169 12-06, pwr47 / PT6-2: claude_docs/pkg_pwr_1206.md; r47_result_D 1: 605240 / 727270 / 7191D0 / 6FB280, E2)
	// the original counts the start yard's power once (its +0x471 bit 0x20 keeps it from twice; the three factions' yards alike: 50;
	// the user's reading of the original, 12-06: the Allies' start 50, 150 with a power plant, E3): the count of its team join
	// (becomingTeamMember: not under construction) taken back, the completion's below kept; packed up, nothing of it is left.
	// GGC_RA3_START_YARD_POWER_OLD=1: counted twice, as before
	if (RA3Pathfinder::ra3Rules4Game())
	{
		const char *yardPowerOld = GGC_LOGIC_ENV("GGC_RA3_START_YARD_POWER_OLD");
		if (!(yardPowerOld != nullptr && yardPowerOld[0] == '1'))
			building->friend_adjustPowerForPlayer(FALSE);
	}
}

//-------------------------------------------------------------------------------------------------
void RA3GameLogic::placeWithoutGameInfo()
{
	if (!ThePlayerList)
		return;
	// OpenCNC (T1): in single-player/tutorial games (where TheGameInfo is null), create each faction player's
	// PlayerSpellBook so Top Secret Protocols and scripted special powers work as in original Red Alert 3 (83BF50).
	Coord3D bookPos;
	bookPos.x = 10.0f;
	bookPos.y = 10.0f;
	bookPos.z = TheTerrainLogic ? TheTerrainLogic->getGroundHeight(bookPos.x, bookPos.y) : 0.0f;
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
	{
		Player *player = ThePlayerList->getNthPlayer(i);
		if (!player || player->isPlayerObserver() || RA3Player::of(player)->getRA3SpellBook() != INVALID_ID)
			continue;
		const PlayerTemplate *pt = player->getPlayerTemplate();
		const RA3PlayerTemplate *ra3Pt = RA3Player::techManagerOf(player)
			? RA3Player::techManagerOf(player)->getPlayerTemplate()
			: nullptr;
		const AsciiString spellBookName = ra3Pt
			? spellBookOf(ra3Pt)
			: AsciiString::TheEmptyString;
		if (!pt || spellBookName.isEmpty())
			continue;
		if (!TheThingFactory->findTemplate(spellBookName, FALSE))
			continue;
		Coord3D at = spellBookPlace(bookPos);
		Object *book = placeObjectAtPosition(i, spellBookName, at, player, pt);
		if (book)
		{
			book->setStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_UNSELECTABLE));
			RA3Player::of(player)->setRA3SpellBook(book->getID());
		}
	}
}

//-------------------------------------------------------------------------------------------------
/// (623DB0..623E20, E1) the original looks at UseShroud for the players of a match only; without one it reveals nothing, for what nobody has looked at is
/// in the fog in any case (RA3PartitionManager). GGC_RA3_SHROUD_UNSEEN_OLD=1, and the other games: everybody has looked everywhere once
void RA3GameLogic::revealWithoutGameInfo( const Player *observer )
{
	if (RA3PartitionManager::hasNeverSeenStatus() || !TheMultiplayerSettings || TheMultiplayerSettings->isShroudInMultiplayer())
		return;
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
	{
		const Player *player = ThePlayerList->getNthPlayer(i);
		if (player && player != observer)
			ThePartitionManager->revealMapForPlayer(player->getPlayerIndex());
	}
}

//-------------------------------------------------------------------------------------------------
Bool RA3GameLogic::capsRoundGround() const
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_FLATTEN_ROUND_OLD");
	return Sage::isRedAlert3Family() && !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
Bool RA3GameLogic::waypointsHaveHeights() const
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_WAYPOINT_HEIGHT_OLD");
	return Sage::isRedAlert3Family() && !(old != nullptr && old[0] == '1');
}

Bool RA3GameLogic::hasOneWaterLevel() const
{
	return RA3Pathfinder::ra3Search23( GGC_LOGIC_ENV("GGC_RA3_WATERLEVEL_ONE_OLD") );
}

//-------------------------------------------------------------------------------------------------
void RA3GameLogic::onStartPlaced()
{
	RA3GlobalSettings1C::applyMatchSettings();
	if (Sage::kwMetaGameCoreOn())
		KWMetaGame::TheKWMetaGameLogic().onStartPlaced();
}

// OpenCNC (diagnosis, round 25 C (a); prints only): GGC_RA3_UPDATE_ORDER_LOG=<first frame>,<last frame> with
// GGC_RA3_UPDATE_ORDER_IDS=<id>,<id>... (or <first>-<last>): each update of those objects run in those frames, in its order ("[uorder]")
static Bool orderLogged( const Object *obj, UnsignedInt frame )
{
	static Int s_f0 = -1, s_f1 = -1;
	static UnsignedInt s_ids[8];
	static Int s_n = -1;
	if (s_n < 0)
	{
		s_n = 0;
		const char *f = getenv("GGC_RA3_UPDATE_ORDER_LOG");
		if (f != nullptr)
			sscanf(f, "%d,%d", &s_f0, &s_f1);
		const char *ids = getenv("GGC_RA3_UPDATE_ORDER_IDS");
		for (const char *p = ids; p != nullptr && *p != 0 && s_n < 8; )
		{
			s_ids[s_n++] = (UnsignedInt)atoi(p);
			p = strchr(p, ',');
			if (p != nullptr)
				++p;
		}
	}
	if (s_f0 < 0 || (Int)frame < s_f0 || (Int)frame > s_f1 || obj == nullptr)
		return false;
	const char *ids = getenv("GGC_RA3_UPDATE_ORDER_IDS");
	if (ids != nullptr && strchr(ids, '-') != nullptr)	// a range <first id>-<last id>
		return (UnsignedInt)obj->getID() >= s_ids[0] && (UnsignedInt)obj->getID() <= (UnsignedInt)atoi(strchr(ids, '-') + 1);
	for (Int k = 0; k < s_n; ++k)
		if (s_ids[k] == (UnsignedInt)obj->getID())
			return true;
	return false;
}

/// OpenCNC (rules 4, IDA round 25 C (a), E1): Red Alert 3's update order. Its updates are kept in four phase arrays (the
/// AI 0, the horde contain 1, the rest 2; 3 empty) and a forever list, appended in the order they come (registration in
/// the object's module order: 4EE040; a forever one woken: to the end of its phase's array: 4EDEC0); never reordered, an
/// update's place is where it was put (the heap's place followed its wake frame and the heap's shape). A frame runs the
/// arrays in turn, each from its start, its size read again each step (one appended in this phase runs in it); one due
/// and not disabled beyond its mask runs (an object DESTROYED does not: forever, 4F87C9); then the array's forever ones
/// go to the forever list from its end back (each swapped with the last: 4F8850). A wake between phases is next frame's.
/// Not mapped: phase 0's split in two (25.5.3); the pathfinding before phase 0 (ours after all); the masks (ours as
/// before). Saved games: the arrays are rebuilt in the objects' order as they load (a deviation: the original's order is
/// not saved by us yet)
void RA3GameLogic::appendUpdate( UpdateModulePtr u, Int a )
{
	std::vector<UpdateModulePtr> &arr = a < 0 ? m_forever : m_phase[a];
	u->friend_setPhaseArray(a < 0 ? -1 : a);
	u->friend_setIndexInLogic((Int)arr.size());
	arr.push_back(u);
}

void RA3GameLogic::removeUpdate( UpdateModulePtr u )
{
	const Int a = u->friend_getPhaseArray();
	const Int i = u->friend_getIndexInLogic();
	if (a < -1 || i < 0)
		return;
	std::vector<UpdateModulePtr> &arr = a < 0 ? m_forever : m_phase[a];
	if (i >= (Int)arr.size() || arr[i] != u)
	{
		RELEASE_CRASH("fatal error! update module array index mismatch.");
		return;
	}
	if (i != (Int)arr.size() - 1)
	{
		arr[i] = arr.back();
		arr[i]->friend_setIndexInLogic(i);
	}
	arr.pop_back();
	u->friend_setIndexInLogic(-1);
	u->friend_setPhaseArray(-2);
}

void RA3GameLogic::forgetUpdateOrder()
{
	for (Int p = -1; p < 4; ++p)
	{
		std::vector<UpdateModulePtr> &arr = p < 0 ? m_forever : m_phase[p];
		for (size_t i = 0; i < arr.size(); ++i)
		{
			arr[i]->friend_setIndexInLogic(-1);
			arr[i]->friend_setPhaseArray(-2);
		}
		arr.clear();
	}
}

/// one the map has none of: it was brought in while the game went on. (Not while the map is read: that brings in its own)
Bool RA3GameLogic::needTemplate( const AsciiString &name )
{
	static Bool s_asking = FALSE;
	if (s_asking || name.isEmpty() || TheGameLogic->isLoadingMap())
		return FALSE;
	s_asking = TRUE;
	const Bool there = RA3Game::ensureObjectImported(name.str());
	s_asking = FALSE;
	return there;
}

/// what was kept by the objects' numbers of before they were loaded is made again
void RA3GameLogic::onObjectsLoaded()
{
	forgetUpdateOrder();
	RA3GlobalSettings1C::registerAllAgain();
}

void RA3GameLogic::clearUpdates()
{
	forgetUpdateOrder();
	RA3AIUpdateInterface::ra3ForgetNewborn();
	m_fireQueue.clear();	// (rules 4, E192 12-07, FIRE_ROUND)
	RA3WeaponStatuses::clearActive();
	RA3InvisibilityManager::reset();
}

/// (4F8780-4F87AF, E2) each type its object is disabled by is one the module works through. GGC_RA3_DISABLED_MASK_OLD=1: one of them is enough
static Bool worksThrough( UpdateModulePtr u, const Object *obj )
{
	// (Object+620 bit 8, TEMPORARILY_BUSY: ours is a time of its AI's)
	const RA3AIUpdateInterface *ai = RA3AIUpdateInterface::ra3BusyStopsOn() ? RA3AIUpdateInterface::of( obj ) : nullptr;
	if (ai != nullptr && ai->ra3FrozenNow() && !u->worksWhileBusy())
		return FALSE;
	const DisabledMaskType disabled = obj->getDisabledFlags();
	if (!disabled.any())
		return TRUE;
#if RETAIL_COMPATIBLE_CRC
	const char *old = GGC_LOGIC_ENV("GGC_RA3_DISABLED_MASK_OLD");
	if (old != nullptr && old[0] == '1')
		return disabled.anyIntersectionWith(u->getDisabledTypesToProcess());
#endif
	return u->getDisabledTypesToProcess().testForAll(disabled);
}

/** (4F875C-4F8824, E2) one update whose frame has come: how long it sleeps. A disabled object's: looked at again next frame; a destroyed one's:
	* for good, it is not run; else what the update says, one frame at least */
UpdateSleepTime RA3GameLogic::runUpdate( UpdateModulePtr u, UnsignedInt now, Int phase, size_t place, UpdateModulePtr &current )
{
	const Object *obj = u->friend_getObject();
	if (!worksThrough(u, obj))
		return UPDATE_SLEEP_NONE;
	if (obj->isDestroyed())
		return UPDATE_SLEEP_FOREVER;
	if (orderLogged(obj, now))
		fprintf(stderr, "[uorder] f%u phase %d place %d: %u %s %s at %.1f %.1f %.1f\n", now, phase, (int)place, (unsigned)obj->getID(),
			obj->getTemplate()->getName().str(), u->getModuleNameKey() != NAMEKEY_INVALID ? TheNameKeyGenerator->keyToName(u->getModuleNameKey()).str() : "?",
			obj->getPosition()->x, obj->getPosition()->y, obj->getPosition()->z);
	USE_PERF_TIMER(RA3GameLogic_updates)
	const Int64 perfStart = PerfStats::g_modules ? PerfStats::now() : 0;
	current = u;
	const UpdateSleepTime wanted = u->update();
	if (perfStart != 0)
		PerfStats::moduleUpdate(u->getModuleNameKey(), PerfStats::now() - perfStart);
	current = nullptr;
	return wanted < 1 ? UPDATE_SLEEP_NONE : wanted;
}

/// (7A3AD0, E1: the first function of SquishCollide's update table C30EE8, its phase 880710 = 2, E2; Uprising 7E9A30, C41CE0, AEC1A0) a kept crush
/// kills in phase 2, where the victim's module is; ours for one without physics at the phase's beginning. GGC_RA3_KEPT_CRUSH_PHASE_OLD=1: before the objects' frame start
static Bool crushesInPhase2()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_KEPT_CRUSH_PHASE_OLD");
	return Sage::isRedAlert3Family() && RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

/** (4F81F0's segments 3 to 6, E1 + E2) the four arrays one after the other, each to its end as it is then: what an update adds to it runs this
	* frame too. After each the updates that sleep for good go to the forever list, from the back, the last one into the gap */
void RA3GameLogic::runUpdates( UnsignedInt now, UpdateModulePtr &current )
{
	for (Int phase = 0; phase < 4; ++phase)
	{
		m_phaseNow = phase;
		if (phase == PHASE_NORMAL)
		{
			RA3BuildabilityGrid::settleCreated(now);	// (new buildings on the sea)
			if (crushesInPhase2())
				runKeptCrushes();
		}
		std::vector<UpdateModulePtr> &updates = m_phase[phase];
		Bool split = phase != 0;	// (segment 3 has four fifths of phase 0's, segment 4 the rest)
		for (size_t i = 0; i < updates.size(); ++i)
		{
			if (!split && i >= updates.size() * 4 / 5)
			{
				split = TRUE;
				RA3MeleeTouch::lookAll();
			}
			if (UpdateModulePtr u = updates[i]; u->friend_getNextCallFrame() <= now)
				u->friend_setNextCallFrame(now + runUpdate(u, now, phase, i, current));
		}
		for (size_t i = updates.size(); i-- > 0; )
			if (UpdateModulePtr u = updates[i]; u->friend_getNextCallFrame() >= UPDATE_SLEEP_FOREVER)
			{
				removeUpdate(u);
				appendUpdate(u, -1);
			}
		if (phase == 0)
			RA3MeleeTouch::lookAll();	// (the end of segment 4; segment 5's: runFrame)
		if (phase == 2)
		{
			RA3WeaponStatuses::tickActive(now);
			fireRound();
		}
	}
	m_phaseNow = -1;
}

// ------------------------------------------------------------------------------------------------
/// OpenCNC (rules 4, E192 12-07, FIRE_ROUND: claude_docs/pkg_fireround_1207.md; r48_result_A 1, E1 + E2; R48T-1..4, E3) the round after
/// phase 2: each object whose AI update (phase 0) noted firing runs it once (AIUpdateInterface::ra3RunFireRound), by id. Only
/// what is left: an object's weapon set runs its own at its place in phase 2 (RA3WeaponSetUpdate, runFireRoundOf; 7AD200, E1 + E2), and
/// Red Alert 3's weapons are all in such a module's data. GGC_RA3_WEAPONSET_UPDATE_OLD=1: every one here. The modules of the projectiles it
/// makes are appended after phase 2 has run: they first run next frame (7BB870's wake + 1). Nothing noted with
/// GGC_RA3_FIRE_ROUND_OLD=1: empty
void RA3GameLogic::fireRound()
{
	if (m_fireQueue.empty())
		return;
	std::vector<ObjectID> q;
	q.swap(m_fireQueue);
	std::sort(q.begin(), q.end());
	q.erase(std::unique(q.begin(), q.end()), q.end());
	for (size_t k = 0; k < q.size(); ++k)
	{
		Object *obj = TheGameLogic->findObjectByID(q[k]);
		RA3AIUpdateInterface *ai = obj != nullptr && !obj->isDestroyed() ? RA3AIUpdateInterface::of(obj) : nullptr;
		if (ai != nullptr)
			ai->ra3RunFireRound();
	}
}

//-------------------------------------------------------------------------------------------------
Bool RA3GameLogic::firesThisRound( const Object *obj ) const
{
	return std::find( m_fireQueue.begin(), m_fireQueue.end(), obj->getID() ) != m_fireQueue.end();
}

Bool RA3GameLogic::weaponSetsRun() const
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_WEAPONSET_UPDATE_OLD");
	return m_updateOrder && Sage::isRedAlert3Family() && !(old != nullptr && old[0] == '1');
}

/// in phase 2, where its weapon set is. A projectile it makes is put at the phase's end and would still run this frame: it begins with the
/// next one (7BB870)
void RA3GameLogic::runFireRoundOf( Object *obj, Bool slotBySlot )
{
	const std::vector<ObjectID>::iterator noted = std::find( m_fireQueue.begin(), m_fireQueue.end(), obj->getID() );
	if (noted == m_fireQueue.end() && !slotBySlot)
		return;
	m_fireQueue.erase( std::remove( noted, m_fireQueue.end(), obj->getID() ), m_fireQueue.end() );
	RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( obj );
	if (ai == nullptr)
		return;
	const size_t before = m_phase[PHASE_NORMAL].size();
	ai->ra3RunFireRound( slotBySlot );
	const UnsignedInt next = TheGameLogic->getFrame() + 1;
	for (size_t i = before; i < m_phase[PHASE_NORMAL].size(); ++i)
	{
		UpdateModulePtr made = m_phase[PHASE_NORMAL][i];
		if (made->friend_getObject()->isKindOf( KINDOF_PROJECTILE ) && made->friend_getNextCallFrame() < next)
			made->friend_setNextCallFrame( next );
	}
}

//-------------------------------------------------------------------------------------------------
// OpenCNC (rules 4, round 25 C (a); round 26 C 26.5.1 (2), E1: 4EE040, gl26.c 864-930, its one caller the Object
// constructor 7C1C90): appended to its phase's array (909-913), in the object's module order (885-888); a wake frame
// of forever: to the forever list (900-906) (the original asserts nothing on a wake frame before now)
void RA3GameLogic::registerUpdate( UpdateModulePtr u )
{
	const Object *obj = u->friend_getObject();
	if (orderLogged(obj, TheGameLogic->getFrame()))	// (OpenCNC diagnosis, round 25 C (a))
		fprintf(stderr, "[uorder] f%u register %u %s %s wake %u\n", TheGameLogic->getFrame(), (unsigned)obj->getID(),
			obj->getTemplate()->getName().str(), u->getModuleNameKey() != NAMEKEY_INVALID ? TheNameKeyGenerator->keyToName(u->getModuleNameKey()).str() : "?",
			(unsigned)u->friend_getNextCallFrame());
	appendUpdate(u, u->friend_getNextCallFrame() >= UPDATE_SLEEP_FOREVER ? -1 : u->getUpdatePhaseSlot());
}

// OpenCNC (rules 4, IDA round 25 C (a), E1: 4EDEC0): no reordering: one on the forever list woken goes to the end of
// its phase's array; one in an array (even one that has just returned forever this phase) only gets its frame
void RA3GameLogic::wakeUpdate( UpdateModulePtr u, UnsignedInt when, Bool registered )
{
	if (registered && u->friend_getPhaseArray() == -1 && when < UPDATE_SLEEP_FOREVER)
	{
		removeUpdate(u);
		appendUpdate(u, u->getUpdatePhaseSlot());
	}
	u->friend_setNextCallFrame(when);
}

//-------------------------------------------------------------------------------------------------
void RA3GameLogic::removeUpdatesOf( Object *obj )
{
	const Int MAX_SUO = 256;
	UpdateModulePtr updates[MAX_SUO];
	Int numSUO = 0;
	// OpenCNC (rules 4, round 25 C (a); round 26 C 26.5.1 (4), E1: 4E2F60, gl26.c 3166-3204): out of its array (a phase's or the forever
	// list), each swapped with the last, in the order of the object's module table, each at its place then (not the
	// heap's higher places first)
	for (BehaviorModule** b = obj->getBehaviorModules(); *b && numSUO < MAX_SUO; ++b)
	{
		UpdateModulePtr u = (UpdateModulePtr)((*b)->getUpdate());
		if (u && u->friend_getIndexInLogic() >= 0 && u->friend_getObject() == obj)
			updates[numSUO++] = u;
	}
	for (Int k = 0; k < numSUO; ++k)
		removeUpdate(updates[k]);
}

//-------------------------------------------------------------------------------------------------
/** the script engine's step of a frame, in the original's order (5AF510, E1): the named objects, the two timers of a game that ends (while the
	* second one runs nothing else does), the countdowns and each side's scripts (RA3Scripts), the teams' states, the scripts in sequence.
	* A map whose scripts are not Red Alert 3's (Generals' maps, the test maps) is still run by ScriptEngine itself */
//-------------------------------------------------------------------------------------------------
void RA3GameLogic::runScriptFrame()
{
	ScriptEngine &engine = *TheScriptEngine;
	if (!RA3Scripts::ownsTeamScripts() || engine.isTimeFrozenDebug())
	{
		engine.UPDATE();
		return;
	}
	if (engine.m_firstUpdate)
	{
		engine.createNamedCache();
		engine.m_firstUpdate = false;
	}
	engine.particleEditorUpdate();
	if (engine.m_closeWindowTimer > 0 && --engine.m_closeWindowTimer < 1)
		TheScriptActions->closeWindows( FALSE );
	if (engine.m_endGameTimer > 0 && --engine.m_endGameTimer < 1)
		TheGameLogic->exitGame();
	if (engine.m_fade != ScriptEngine::FADE_NONE)
		engine.updateFades();
	if (engine.m_endGameTimer >= 0)
		return;

	runScripts();
	ThePlayerList->updateTeamStates();
	engine.m_uiInteractions.clear();
	runSequentialScripts();
}

//-------------------------------------------------------------------------------------------------
void RA3GameLogic::runFirstPaths()
{
	// OpenCNC (rules 4, the four-switch package A; r31 trace T6 E3, 6B4C00 static) the pathfinding queue's first batch: after
	// the commands, before the objects' updates (the second in AI::update, after them). GGC_RA3_PF_TWICE_OLD=1: none here
	if (TheAI != nullptr && TheAI->pathfinder() != nullptr && RA3Pathfinder::ra3PfTwiceOn())
	{
		PerfStats::Scope perf(PerfStats::PATHFIND);
		RA3Pathfinder::get()->ra3PathfindFirstBatch();
	}
}

//-------------------------------------------------------------------------------------------------
void RA3GameLogic::runDamageOverTime()
{
	// OpenCNC (rules 4, E138 12-01, NBM-3 / NUG-1 / NBM-2; claude_docs/dmgpkg1_1201.md) Red Alert 3's suppression (the entries' frames:
	// segment 1's 4D99C0; the SuppressionUpdates' looks due here too) and the vehicle-style crushes kept for victims without
	// physics; nothing unless rules 4 (GGC_RA3_SUPPRESSION_OLD / GGC_RA3_CRUSH_KILLFLAG_OLD)
	RA3Suppression::update();

	// the damage over time (4F81F0's segment 1: after the suppression's manager, before the modules' updates, E1; the original's is
	// before the commands: so is this, GGC_RA3_FRAME_SEG1_OLD=1: after them)
	if (TheRA3DOTManager)
		TheRA3DOTManager->update();
	RA3InvisibilityManager::update();
}

//-------------------------------------------------------------------------------------------------
/// (NBM-2) the vehicle-style crushes kept for victims without physics
void RA3GameLogic::runKeptCrushes()
{
	RA3Crush::runPending();
}

//-------------------------------------------------------------------------------------------------
static Bool placedAsOriginal( const char *old );

/** (78E360, E1) the things kept for an object that are due reach it in the order they were made: the weapons' records, the hits it leeches for what
	* it is attached to, a kill from its AI's update. GGC_RA3_ONE_QUEUE_OLD=1: the leeched hits not here but in its statuses' update */
static void deliverKept( Object *obj, UnsignedInt now )
{
	std::vector<UnsignedInt> others;		// which of them are not records
	if (RA3ObjectExtension::isNew( GGC_LOGIC_ENV("GGC_RA3_ONE_QUEUE_OLD") ))
		RA3WeaponStatuses::ra3DueLeeched( obj, now, others );
	const UnsignedInt kill = RA3ObjectExtension::dueKill( obj, now );
	if (kill != 0)
		others.push_back( kill );
	RA3ObjectExtension::dueHits( obj, now, others );
	std::sort( others.begin(), others.end() );
	others.erase( std::unique( others.begin(), others.end() ), others.end() );

	UnsignedInt done = 0;
	for (UnsignedInt next : others)
	{
		if (TheRA3WeaponStore)
			TheRA3WeaponStore->ra3DeliverRecordsTo( obj, done, next );
		RA3WeaponStatuses::ra3LeechDeliverOne( obj, next, now );
		if (next == kill)
			RA3ObjectExtension::deliverKeptKill( obj, now );
		RA3ObjectExtension::deliverKeptHit( obj, next );
		done = next;
	}
	if (TheRA3WeaponStore)
		TheRA3WeaponStore->ra3DeliverRecordsTo( obj, done );
}

//-------------------------------------------------------------------------------------------------
/** (4F89D3-4F89F1, E2: 78E560 for each, the first made first, E1) what is over goes off, what was kept for it hits it, where it is is
	* remembered; then the next one. What its damage makes meanwhile is at the list's end: only its place is still to be remembered.
	* (Not here: IGNORE_AI_COMMAND's end is our AI's own; the drawable's part) */
void RA3GameLogic::startEachObject( UnsignedInt now )
{
	std::vector<Object *> all;
	for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		all.push_back( obj );
	if (!all.empty() && all.front()->getID() > all.back()->getID())
		std::reverse( all.begin(), all.end() );		// (our list has the last one made first)
	const Bool expiry = RA3ObjectExtension::disableExpiryOn();
	if (TheRA3WeaponStore)
		TheRA3WeaponStore->ra3TakeDueRecords( now );
	for (Object *obj : all)
	{
		if (expiry && obj->isDisabled())
			RA3ObjectExtension::expireDisabled( obj );
		RA3ObjectExtension::expireNoCollisions( obj, now );
		deliverKept( obj, now );
		RA3ShieldSphereUpdate::ra3SavePose( obj, now );
	}
	if (TheRA3WeaponStore)
		TheRA3WeaponStore->ra3DeliverOtherRecords();
	RA3ShieldSphereUpdate::ra3SavePoses( now );
}

//-------------------------------------------------------------------------------------------------
void RA3GameLogic::startObjectsFrame( UnsignedInt now )
{
	if (placedAsOriginal( GGC_LOGIC_ENV("GGC_RA3_OBJECT_FRAME_OLD") ))
	{
		startEachObject( now );
		return;
	}
	// OpenCNC (rules 4, E271 12-16, the fifth cycle's no. 7 DISABLE_EXPIRY: R52-37 = R52B-11, dxp52, E2: 4F81F0 calls Object_onFrame
	// 78E560 for each object at segment 1's end (4F89D3-4F89F1), whose first step is 745E10: each of the 12 disabled types with the
	// frame >= its end frame off (745A50), 7191D0(1) when none is left; t52a 47958 -> 48108, E3) the disabled types whose frame has come
	// go off here. This frame's order: the scripts, the terrain, the CRC, the commands, the AI players' orders, the first pathfinding
	// batch, the suppression and the kept crushes (segment 1: a command of frame F still meets the unit disabled and is kept), then this
	// pass, then the delayed records' hand-over and the shields' frame start, then every module's update (the AI's too: a unit disabled
	// till frame F acts in F, its kept command given by F's AI update), the AI players, the destroy list, and the frame's end pass. The
	// steps of 78E560 (745E10, the two timers judged with >, the records, the pose) run here step by step, not object by object
	// (every object's expiry, then every record): this is GGC_RA3_OBJECT_FRAME_OLD=1's way, startEachObject has the original's. The pass at the frame's end stays for the knock-down's frames (ours by the
	// recordings: not moved, R52B-11) and meets no type due but those this pass left to it. Red Alert 3's type 8 TEMPORARILY_BUSY is ours
	// AIUpdateInterface::ra3StartFreeze, which ends in its frame's AI update already (>=); status 77's busy time (>) is not this.
	// GGC_RA3_DISABLE_EXPIRY_OLD=1 (and rules 2 / 3): only the frame's end, a frame late, as before
	if (RA3ObjectExtension::disableExpiryOn())
		for (Object *ra3Obj = TheGameLogic->getFirstObject(); ra3Obj; ra3Obj = ra3Obj->getNextObject())
			if (ra3Obj->isDisabled())
				RA3ObjectExtension::expireDisabled(ra3Obj);
	for (Object *ra3Obj = TheGameLogic->getFirstObject(); ra3Obj; ra3Obj = ra3Obj->getNextObject())	// (78E560's second timer, E1)
	{
		RA3ObjectExtension::expireNoCollisions(ra3Obj, now);
		RA3ObjectExtension::deliverKeptKill(ra3Obj, now);
		RA3ObjectExtension::deliverKeptHits(ra3Obj, now);
	}

	// OpenCNC (rules 4, E178 12-06, SYS-2 / BOMB-9: Object_onFrame 78E560 at segment 1's end, TheShieldSphereManager 773080 in segment 2,
	// before the modules' updates, E1 + E2; claude_docs/pkg_shield_1206.md) every object's pose saved, then the shields' sweep of the
	// projectiles; nothing unless rules 4 and GGC_RA3_SHIELD_SWEEP_OLD or GGC_RA3_MAGNET_PULL_OLD not 1
	// OpenCNC (rules 4, E222 12-12, 10'-b DELAY_RECORD_PHASE: R49-14, 78E560 Object_onFrame at segment 1's end hands each object's due
	// records to its body, E1 + E2; t50e LD: F+T+1, E3) the delayed records whole (WeaponStore::ra3DeliverRecords; none unless rules 4 and
	// GGC_RA3_DELAY_RECORD_OLD / GGC_RA3_DELAY_RECORD_PHASE_OLD not 1). In the records' order, not the objects' (startEachObject's); here, before the
	// objects' frame start
	// (E260 12-14, the 51st round's: R51-42 = R51D-7, 4F81F0 hands each object's records over at segment 1's end (78E560 per object,
	// 4F89D3-4F89F1), its last step, before the modules' updates, E2: the place, E222-DR-PHASE. (Segment 1 in order: the suppression 4F85BB,
	// the damage over time 4F85C3, the stealth 4F85CE, the players' commands 4F85FD, the computer players' 4F8627, then this)
	// (made final; the order, the objects' by the records', is startEachObject's)
	if (TheRA3WeaponStore)	// (none: a Generals game without SAGE 2's data)
		TheRA3WeaponStore->ra3DeliverRecords( now );
	RA3ShieldSphereUpdate::ra3SavePoses( now );
}

//-------------------------------------------------------------------------------------------------
/// the updates by their wake frames, as Generals keeps them: only when the phases' arrays are off (onGameRules)
void RA3GameLogic::runSleepyUpdates( GameLogic &logic, UnsignedInt now )
{
	RA3BuildabilityGrid::settleCreated(now);
	while (!logic.m_sleepyUpdates.empty())
	{
		UpdateModulePtr u = logic.peekSleepyUpdate();
		if (u->friend_getNextCallFrame() > now)
			break;
		Object *obj = const_cast<Object *>(u->friend_getObject());
		const DisabledMaskType dis = obj->getDisabledFlags();
		UpdateSleepTime sleepLen = UPDATE_SLEEP_NONE;	// disabled: again next frame
#if RETAIL_COMPATIBLE_CRC
		if (!dis.any() || dis.anyIntersectionWith(u->getDisabledTypesToProcess()))
#else
		if (u->getDisabledTypesToProcess().testForAll(dis))
#endif
		{
			if (orderLogged(obj, now))	// (OpenCNC diagnosis, round 25 C (a))
				fprintf(stderr, "[uorder] f%u heap phase %d: %u %s %s at %.1f %.1f %.1f\n", now, (int)u->friend_getNextCallPhase(),
					(unsigned)obj->getID(), obj->getTemplate()->getName().str(),
					u->getModuleNameKey() != NAMEKEY_INVALID ? TheNameKeyGenerator->keyToName(u->getModuleNameKey()).str() : "?",
					obj->getPosition()->x, obj->getPosition()->y, obj->getPosition()->z);
			logic.m_curUpdateModule = u;
			const Int64 perfStart = PerfStats::g_modules ? PerfStats::now() : 0;
			sleepLen = u->update();
			if (perfStart != 0)
				PerfStats::moduleUpdate(u->getModuleNameKey(), PerfStats::now() - perfStart);
			if (sleepLen < 1)
				sleepLen = UPDATE_SLEEP_NONE;
			logic.m_curUpdateModule = nullptr;
		}
		u->friend_setNextCallFrame(now + sleepLen);
		logic.rebalanceSleepyUpdate(0);
	}
	RA3WeaponStatuses::tickActive(now);
}

//-------------------------------------------------------------------------------------------------
/// a step's place in the frame is the original's (read for Red Alert 3: the Tiberium games keep ours); the switch = 1: ours
static Bool placedAsOriginal( const char *old )
{
	return Sage::isRedAlert3Family() && RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

/** (4F8245-4F8373, E2) time stands still for a camera's movement (CAMERA_MOD_FREEZE_TIME, till the movement is over: 5EACB0, 5B9840) or for the debug
	* window's pause (5571F0: ours is asked after the scripts, whose update alone lets the window answer anew), and no message 1 (5AF510's, the game's end: MSG_CLEAR_GAME_DATA) waits: that one lets the debug window go on and the
	* frame runs. Not a script's FREEZE_TIME: that (5A6E5F, +182E8) stops only what is seen, 4F81F0 does not read it (freezeClient).
	* (OpenCNC: not in a network game, as GameEngine::isTimeFrozen; 4F81F0 does not ask) */
static Bool standsStill()
{
	if (TheNetwork != nullptr || TheTacticalView == nullptr || !TheTacticalView->isTimeFrozen() || TheTacticalView->isCameraMovementFinished())
		return FALSE;
	if (!TheCommandList->containsMessageOfType( GameMessage::MSG_CLEAR_GAME_DATA ))
		return TRUE;
	TheScriptEngine->forceUnfreezeTime();
	return FALSE;
}

/// Red Alert 3's frame. The original's (4F81F0) has six segments; what each does, and where this one still differs:
/// claude_docs, 43
Bool RA3GameLogic::runFrame( GameLogic &logic )
{
	const UnsignedInt now = logic.beginFrame();
	// segment 1: the suppression and the damage over time come before the commands
	const Bool damageFirst = placedAsOriginal( GGC_LOGIC_ENV("GGC_RA3_FRAME_SEG1_OLD") );
	// segment 3 opens with the first batch of paths: after the objects' frame start (1) and the shields (2)
	const Bool pathsLast = placedAsOriginal( GGC_LOGIC_ENV("GGC_RA3_FRAME_PATHS_OLD") );
	// segment 2: the queries' trees and the contacts, then the shields; at the frame's end only the shroud is left
	const Bool contactsFirst = placedAsOriginal( GGC_LOGIC_ENV("GGC_RA3_FRAME_CONTACTS_OLD") ) && RA3PartitionManager::hasOwnContacts();
	// segment 5: the levels gained come after the victory conditions
	const Bool grantsLast = placedAsOriginal( GGC_LOGIC_ENV("GGC_RA3_FRAME_GRANTS_OLD") );
	// after the segments: the destroyed objects are still there for the victory conditions and the levels
	const Bool destroyLast = placedAsOriginal( GGC_LOGIC_ENV("GGC_RA3_FRAME_DESTROY_OLD") );

	// looked at before the scripts: they stand still too, and the frame whose script freezes the camera's time still runs to its end.
	// GGC_RA3_FRAME_FREEZE_OLD=1: after them
	const Bool freezeFirst = placedAsOriginal( GGC_LOGIC_ENV("GGC_RA3_FRAME_FREEZE_OLD") );
	if (freezeFirst)
	{
		TheFramePacer->setTimeFrozen(standsStill());
		if (TheFramePacer->isTimeFrozen())
			return TRUE;
	}
	{
		PerfStats::Scope perf(PerfStats::SCRIPTS);
		runScriptFrame();
	}
	// (ScriptEngine's own freeze, of the maps whose scripts are not Red Alert 3's: a script must be able to end it, so it is asked after them)
	TheFramePacer->setTimeFrozen(freezeFirst ? TheNetwork == nullptr && (TheScriptEngine->isTimeFrozenScript() || TheScriptEngine->isTimeFrozenDebug()) :
		TheGameEngine->isTimeFrozen());
	if (TheFramePacer->isTimeFrozen())
		return TRUE;
	{
		PerfStats::SubScope perfSub(PerfStats::SUB_TERRAIN);
		TheTerrainLogic->UPDATE();
	}
	logic.noteFrameCRC();
	if (TheStatsCollector)
		TheStatsCollector->update();

	{
		PerfStats::SubScope perfSub(PerfStats::SUB_COMMANDS);
		{
			PerfStats::SubScope perfRec(PerfStats::SUB_RECORDER);
			TheRecorder->UPDATE();
		}
		if (damageFirst)
			runDamageOverTime();
		logic.processCommandList( TheCommandList );
		// (R33-12 (2)) the orders the computer players gave in the last frame, after the players' commands
		RA3Orders::runAIPlayerOrders();
	}

	if (!pathsLast)
		runFirstPaths();
	if (!damageFirst)
		runDamageOverTime();
	if (!m_updateOrder || !crushesInPhase2())
		runKeptCrushes();
	RA3MeleeTouch::lookAll();		// (the end of segment 1, before the objects' frame start)
	startObjectsFrame( now );
	RA3MeleeTouch::forget();
	if (contactsFirst)
	{
		PerfStats::Scope perf(PerfStats::PARTITION);
		RA3PartitionManager::get()->updateContacts();
	}
	RA3ShieldSphereUpdate::ra3SweepShots();
	RA3MeleeTouch::lookAll();		// (segment 2's)
	if (pathsLast)
		runFirstPaths();

	const Int64 perfObjectsStart = PerfStats::g_enabled ? PerfStats::now() : 0;
	// (77D260 in phase 2, E2) one made since the last updates has no stance till those of this frame are over, so its AI's first update still finds
	// its root in 0; one made as the map is read has none till frame 1's (4EE040: the first any is due in).
	// GGC_RA3_NEWBORN_PHASE_OLD=1: before the updates, a frame early
	const Bool stancesInPhase2 = placedAsOriginal( GGC_LOGIC_ENV("GGC_RA3_NEWBORN_PHASE_OLD") );
	if (!stancesInPhase2)
		RA3AIUpdateInterface::ra3BeginNewborn();
	if (m_updateOrder)
		runUpdates( now, logic.m_curUpdateModule );
	else
		runSleepyUpdates( logic, now );
	if (!stancesInPhase2 || now != 0)
		RA3AIUpdateInterface::ra3BeginNewborn();
	RA3WeaponSet::ra3RunHandedShots();
	RA3ObjectExtension::lookAtWeapons( logic.m_objList );
	RA3ObjectExtension::lookFromNewHeights( logic.m_objList );
	logic.validateSleepyUpdate();
	if (perfObjectsStart != 0)
		PerfStats::add(PerfStats::OBJECTS, PerfStats::now() - perfObjectsStart);

	RA3BridgeBuilderBehavior::updateAll();		// the units falling from a broken bridge (7CCCB0)
	RA3EjectPassengersUpdate::updateOrphanedFlights();

	TheAI->UPDATE();
	RA3MeleeTouch::lookAll();		// (segment 5's)
	if (!grantsLast)
		RA3ExperienceTracker::flushGrants();		// (4DE030) what the levels gained this frame bring
	TheBuildAssistant->UPDATE();
	{
		PerfStats::Scope perf(PerfStats::PARTITION);
		ThePartitionManager->UPDATE();
	}
	if (!destroyLast)
	{
		PerfStats::SubScope perfSub(PerfStats::SUB_DESTROY);
		RA3ProductionUpdate::settleQueues();		// (619BD0: 771BF0, then what was destroyed goes)
		logic.processDestroyList();
	}
	TheCommandList->reset();

	{
		PerfStats::SubScope perfSub(PerfStats::SUB_STORES);
		TheWeaponStore->UPDATE();
		TheLocomotorStore->UPDATE();
		TheVictoryConditions->UPDATE();
		if (grantsLast)
			RA3ExperienceTracker::flushGrants();
		if (destroyLast)
		{
			RA3ProductionUpdate::settleQueues();
			logic.processDestroyList();
		}
		// the disabled types whose frame has come, and a knock-down's own frames (E226)
		for (Object *obj = logic.m_objList; obj; obj = obj->getNextObject())
			if (obj->isDisabled() || RA3ObjectExtension::knockTicks(obj))
				obj->checkDisabledStatus();
	}

	if (!logic.m_startNewGame)
		RA3Game::update();		// the scenarios, -ra3spawn, -ra3test
	logic.finishFrame();
	RA3Weapon::ra3StepMachines( logic.getFrame() );	// (WEAPON_MACHINE: the frame counted, before anything of it asks)
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3GameLogic::onPaused()
{
	if (!TheLookAtTranslator || !RA3Pathfinder::ra3Rules4Game())
		return;
	const char *uiOld = GGC_LOGIC_ENV("GGC_RA3_UI_INPUT_CAM_LETTERBOX_OLD");
	if (!(uiOld != nullptr && uiOld[0] == '1'))
		TheLookAtTranslator->stopScrolling();
}

/// OpenCNC (S3-1): Red Alert 3's order chains (nothing when there are none)
void RA3GameLogic::xferCRC( Xfer *xfer )
{
	RA3OrderChain::xferCRC(xfer);
	if (Sage::kwMetaGameCoreOn())
		KWMetaGame::TheKWMetaGameLogic().xferCRC(xfer);
}

// OpenCNC (rules 4, E222 12-12, the 10' leftovers 10'-b E205-DDI; R50-36: Object::xfer 78F460 saves each object's delayed records, E2)
// version 12: 11's way (the objects from the list's last) and at the end the WeaponStore's delayed damage with its records (WeaponStore::
// ra3XferDelayed; STAND-IN: in one place, not with each victim); written only in a Red Alert 3 game of rules 4 with GGC_RA3_DDI_SAVE_OLD
// unset, read back in a Red Alert 3 game (WeaponStore::ra3GameLogicVersion). 10 / 11 (Generals', older saves): as before, no delayed damage
XferVersion RA3GameLogic::getXferVersion( Xfer *xfer, XferVersion version ) const
{
	DEBUG_ASSERTCRASH(m_fireQueue.empty(), ("the fire round's queue is not empty at a save (E192 FIRE_ROUND: it lives inside a frame)"));
	const Int used = RA3WeaponTemplateStore::ra3GameLogicVersion( xfer, version );
	return (XferVersion)(used == 12 ? 14 : used);	// 13: 12's way, then the damage over time; 14: then the suppression
}

/// the delayed damage and its records (the objects are in by now; read back, a record whole goes off at the frame its due
/// frame passed, F+T+1's segment 1, as before the save)
void RA3GameLogic::xferSaved( Xfer *xfer, XferVersion version )
{
	if (TheRA3WeaponStore)
		TheRA3WeaponStore->ra3XferDelayed( xfer );
	if (version >= 13 && TheRA3DOTManager)
		TheRA3DOTManager->xferAll( xfer );
	if (version >= 14)
	{
		RA3Suppression::xferAll( xfer );
		if (Sage::tiberiumGame())
			RA3DistributedMoney::xferAll( xfer );
	}
	if (xfer->getXferMode() == XFER_LOAD)
		RA3WeaponSet::ra3ListHandedShots( TheGameLogic->getFirstObject() );
}

void RA3GameLogic::onMoneyWithdraw( Int playerIndex, UnsignedInt amount )
{
	RA3DistributedMoney::onPlayerWithdraw( playerIndex, amount );
}

void RA3GameLogic::onSetStartingCash( Int playerIndex, UnsignedInt amount )
{
	RA3DistributedMoney::onSetStartingCash( playerIndex, amount );
}

XferVersion RA3GameLogic::getMoneyXferVersion( Xfer *xfer, XferVersion baseVersion ) const
{
	return (XferVersion)( xfer->getXferMode() == XFER_LOAD ? 3 : baseVersion );
}

void RA3GameLogic::onTeamDestroyed( const Team &team )
{
	if (RA3Scripts::ownsTeamScripts())
		RA3Scripts::forgetTeam( team );
}

void RA3GameLogic::registerCampaignSnapshot( GameState &state )
{
	state.addSnapshotBlock( "CHUNK_RA3Campaign", RA3CampaignData5::missionSnapshot(), SNAPSHOT_SAVELOAD );
}

void RA3GameLogic::registerLogicSnapshots( GameState &state )
{
	state.addSnapshotBlock( "CHUNK_RA3Scripts", RA3Scripts::stateSnapshot(), SNAPSHOT_SAVELOAD );
	state.addSnapshotBlock( "CHUNK_RA3GroupOrders", RA3GroupOrders::stateSnapshot(), SNAPSHOT_SAVELOAD );
	state.addSnapshotBlock( "CHUNK_RA3Pathfinder", RA3Pathfinder::requestsSnapshot(), SNAPSHOT_SAVELOAD );
	if (Sage::kwMetaGameCoreOn())
		state.addSnapshotBlock( "CHUNK_KWMetaGame", &KWMetaGame::TheKWMetaGameLogic(), SNAPSHOT_SAVELOAD );
}

Bool RA3GameLogic::usesExactTriggerEdges() const
{
	const char *edgeOld = GGC_LOGIC_ENV("GGC_RA3_AREA_EDGE_OLD");
	return Sage::isRedAlert3Family() && !(edgeOld != nullptr && edgeOld[0] == '1');	// (999230)
}

Bool RA3GameLogic::logsWaterAreas() const
{
	return getenv("GGC_RA3_WATER") != nullptr;
}

void RA3GameLogic::normalizeMapSideDict( Dict &d ) const
{
	if (Sage::kwMetaGameCoreOn() && TheGlobalData && KWMetaGame::isStrategicMapName(TheGlobalData->m_mapName.str()))
	{
		const AsciiString pName = d.getAsciiString( TheKey_playerName );
		const int act = KWMetaGame::TheKWMetaGameLogic().actMode();
		const KWMetaGame::LobbySetupConfig &lobby = KWMetaGame::TheKWMetaGameLogic().lobbyConfig();
		if (act == 0)
		{
			int slotIdx = -1;
			if (pName.compareNoCase("Player_1") == 0) slotIdx = 0;
			else if (pName.compareNoCase("Player_2") == 0) slotIdx = 1;
			else if (pName.compareNoCase("Player_3") == 0) slotIdx = 2;
			if (slotIdx >= 0)
			{
				if (lobby.pendingLaunch && !lobby.slots[slotIdx].occupied)
				{
					d.setAsciiString( TheKey_playerFaction, "FactionObserver" );
					d.setBool( TheKey_playerIsHuman, false );
					return;
				}
				const int defSub[3] = { KWMetaGame::SUBFACTION_GDI, KWMetaGame::SUBFACTION_NOD, KWMetaGame::SUBFACTION_ALIEN };
				const int sub = lobby.slots[slotIdx].occupied ? lobby.slots[slotIdx].subfaction : defSub[slotIdx];
				const bool hum = lobby.slots[slotIdx].occupied ? lobby.slots[slotIdx].isHuman : (slotIdx == 0);
				d.setAsciiString( TheKey_playerFaction, AsciiString(KWMetaGame::subfactionPlayerTemplateName(sub)) );
				d.setBool( TheKey_playerIsHuman, hum );
				static const char *const kSlotNames[3] = { "Player_1", "Player_2", "Player_3" };
				AsciiString enemies;
				for (int o = 0; o < 3; ++o)
				{
					if (o == slotIdx)
						continue;
					if (lobby.pendingLaunch && !lobby.slots[o].occupied)
						continue;
					if (enemies.isNotEmpty())
						enemies.concat(" ");
					enemies.concat(kSlotNames[o]);
				}
				d.setAsciiString( TheKey_playerEnemies, enemies );
				return;
			}
		}
		else if (act == 1 && pName.compareNoCase("PlyrGDI") != 0)
		{
			d.setBool( TheKey_playerIsHuman, false );
		}
	}
	AsciiString faction = d.getAsciiString( TheKey_playerFaction );
	const char *prefix = "PlayerTemplate:";
	if (!faction.startsWithNoCase( prefix ))
		return;
	AsciiString name = faction.str() + strlen( prefix );
	AsciiString engineName;
	if (name.startsWithNoCase( "Faction" ))
		engineName = name;
	else if (name.compareNoCase( "Allies" ) == 0 || name.compareNoCase( "Soviet" ) == 0 || name.compareNoCase( "Japan" ) == 0
	         || name.compareNoCase( "Civilian" ) == 0 || name.compareNoCase( "Observer" ) == 0)
		engineName.format( "Faction%s", name.str() );
	else if (name.compareNoCase( "GDI" ) == 0)
		engineName = "FactionGDI";
	else if (name.compareNoCase( "NOD" ) == 0)
		engineName = "FactionNOD";
	else if (name.compareNoCase( "Alien" ) == 0)
		engineName = "FactionAlien";
	else if (name.compareNoCase( "Neutral" ) == 0)
		engineName = "FactionCivilian";
	else if (name.compareNoCase( "Commentator" ) == 0)
		engineName = "FactionObserver";
	else
	{
		AsciiString own;
		own.format( "Faction%s", name.str() );
		if (ThePlayerTemplateStore && ThePlayerTemplateStore->findPlayerTemplate( NAMEKEY( own ) ))
			engineName = own;
	}
	d.setAsciiString( TheKey_playerFaction, engineName );
	if (engineName.isEmpty() || engineName.compareNoCase( "FactionCivilian" ) == 0 || engineName.compareNoCase( "FactionObserver" ) == 0)
		d.setBool( TheKey_playerIsHuman, false );
}

Bool RA3GameLogic::describeObjectStateMachine( const Object *obj, char *buf, size_t cap ) const
{
	return SageFsm::describeObject( obj, buf, cap );
}
