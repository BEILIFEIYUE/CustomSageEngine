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

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// AIUpdate.cpp //
// Implementation of generic AI mechanisms
// Author: Michael S. Booth, 2001-2002
// Subsequently : John Ahlquist 2002 and a cast of thousands.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/PerfStats.h"
#include "Common/LogicSwitch.h"

#define DEFINE_LOCOMOTORSET_NAMES					// for TheLocomotorSetNames[]
#define DEFINE_AUTOACQUIRE_NAMES

#include "Common/ActionManager.h"
#include "Common/GameState.h"
#include "Common/CRCDebug.h"
#include "Common/GlobalData.h"
#include "Common/OpenCNCRules.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/RandomValue.h"
#include "Common/Team.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Upgrade.h"
#include "Common/PerfTimer.h"
#include "Common/UnitTimings.h"
#include "Common/Xfer.h"
#include "Common/XferCRC.h"

#include "GameClient/ControlBar.h"
#include "GameClient/Drawable.h"
#include "GameClient/InGameUI.h"  // useful for printing quick debug strings when we need to

#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/RA3OrderChain.h"
#include "GameLogic/RA3Orders.h"
#include "Common/RA3Game.h"	// (S-B) the Duplicate distances
#include "Common/SageAssetManager.h"
#include "GameLogic/Module/RA3SpecialAbilityUpdate.h"
#include "GameLogic/Module/SpecialPowerModule.h"	// (S-A2) ra3GiveKeptCommand
#include "GameLogic/Module/RA3SpecialPowerModule.h"
#include "Common/SpecialPower.h"	// (S-A2)
#include "GameLogic/RA3StateMachine.h"
#include "GameLogic/SageFsm.h"
#include <typeinfo>
#include "GameLogic/AI/Steering/SteeringBaseline.h" // P1-S1 baseline instrumentation
#include "GameLogic/AI/Steering/SteeringSystem.h" // OpenCNC nav redesign P1
#include "GameLogic/AI/NavMesh/NavMeshSystem.h" // OpenCNC nav redesign P2-3
#include "GameLogic/Locomotor.h"
#include "GameLogic/RA3Mover.h"	// OpenCNC (rules 4, M2)
#include "GameLogic/Module/RA3BridgeBuilderBehavior.h"	// OpenCNC (bridges, commit 3)
#include "GameLogic/RA3PushGame.h"	// OpenCNC (rules 4, M3)
#include "GameLogic/Module/AIUpdate.h"
#include "Common/UnitTrace.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Module/RA3OCLMonitorUpdate.h"
#include "GameLogic/Module/RA3HitReactionBehavior.h"
#include "GameLogic/Module/RA3EmotionTrackerUpdate.h"
#include "GameLogic/Module/RA3AttackAssistResponseBehavior.h"
#include "GameLogic/Module/RA3LiftObjectUpdate.h"
#include "GameLogic/Module/RA3StrafeAreaUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/RA3OreMinerBehavior.h"
#include "GameLogic/Module/RA3PhysicsBehavior.h"
#include "GameLogic/Module/ProneUpdate.h"
#include "GameLogic/Module/DeliverPayloadAIUpdate.h"
#include "GameLogic/Module/HackInternetAIUpdate.h"
#include "GameLogic/Module/HordeUpdate.h"
#include "GameLogic/Module/JetAIUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/RA3JetAIUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/PolygonTrigger.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/TurretAI.h"
#include "GameLogic/Weapon.h"
#include "GameNetwork/GameInfo.h"	// (merge 12-14) TheGameInfo
#include "Common/Radar.h"									// For TheRadar
#include <map>
#include <cstring>	// (S-C1) strcmp

#define SLEEPY_AI


//-------------------------------------------------------------------------------------------------
AIUpdateModuleData::AIUpdateModuleData()
{
	//m_locomotorTemplates	-- nothing to do
	for (int i = 0; i < MAX_TURRETS; i++)
		m_turretData[i] = nullptr;
	m_autoAcquireEnemiesWhenIdle = 0;
	m_moodAttackCheckRate = LOGICFRAMES_PER_SECOND * 2;
#ifdef ALLOW_SURRENDER
	m_surrenderDuration = LOGICFRAMES_PER_SECOND * 120;
#endif

  m_forbidPlayerCommands = FALSE;
	m_turretsLinked = FALSE;
	m_stateMachineMode = -1;
}

//-------------------------------------------------------------------------------------------------
AIUpdateModuleData::~AIUpdateModuleData()
{
	for (int i = 0; i < MAX_TURRETS; i++)
	{
		if (m_turretData[i])
		{
			TurretAIData* td = const_cast<TurretAIData*>(m_turretData[i]);
			deleteInstance(td);
		}
	}
}

//-------------------------------------------------------------------------------------------------
const LocomotorTemplateVector* AIUpdateModuleData::findLocomotorTemplateVector(LocomotorSetType t) const
{
	if (m_locomotorTemplates.empty())
		return nullptr;

  LocomotorTemplateMap::const_iterator it = m_locomotorTemplates.find(t);
  if (it == m_locomotorTemplates.end())
	{
		return nullptr;
	}
	else
	{
		return &(*it).second;
	}
}

//-------------------------------------------------------------------------------------------------
/*static*/ void AIUpdateModuleData::buildFieldParse(MultiIniFieldParse& p)
{
  ModuleData::buildFieldParse(p);

	static const FieldParse dataFieldParse[] =
	{
		{ "Turret",											AIUpdateModuleData::parseTurret,	nullptr, offsetof(AIUpdateModuleData, m_turretData[0]) },
		{ "AltTurret",									AIUpdateModuleData::parseTurret,	nullptr, offsetof(AIUpdateModuleData, m_turretData[1]) },
		{ "AutoAcquireEnemiesWhenIdle", INI::parseBitString32, TheAutoAcquireEnemiesNames, offsetof(AIUpdateModuleData, m_autoAcquireEnemiesWhenIdle) },
		{ "MoodAttackCheckRate",				INI::parseDurationUnsignedInt,		nullptr, offsetof(AIUpdateModuleData, m_moodAttackCheckRate) },
#ifdef ALLOW_SURRENDER
		{ "SurrenderDuration",					INI::parseDurationUnsignedInt,		nullptr, offsetof(AIUpdateModuleData, m_surrenderDuration) },
#endif
    { "ForbidPlayerCommands",				INI::parseBool,										nullptr, offsetof(AIUpdateModuleData, m_forbidPlayerCommands) },
    { "TurretsLinked",							INI::parseBool,										nullptr, offsetof( AIUpdateModuleData, m_turretsLinked ) },
		{ "StateMachineMode", INI::parseInt, nullptr, offsetof( AIUpdateModuleData, m_stateMachineMode ) },
		{ "RA3MachineMode", INI::parseInt, nullptr, offsetof( AIUpdateModuleData, m_stateMachineMode ) },
		{ nullptr, nullptr, nullptr, 0 }
	};
  p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
/*static*/ void AIUpdateModuleData::parseTurret(INI* ini, void *instance, void * store, const void* /*userData*/)
{
	if (*(TurretAIData**)store)
	{
		DEBUG_CRASH(("Only one turret to a customer, for now"));
		throw INI_INVALID_DATA;
	}

	TurretAIData* td = newInstance(TurretAIData);
	ini->initFromINIMultiProc(td, td->buildFieldParse);
	*(TurretAIData**)store = td;
}

//-------------------------------------------------------------------------------------------------
/*static*/ void AIUpdateModuleData::parseLocomotorSet(INI* ini, void *instance, void * /*store*/, const void* /*userData*/)
{
	ThingTemplate *tt = (ThingTemplate *)instance;
	AIUpdateModuleData *self = tt->friend_getAIModuleInfo();
	if (!self)
	{
		DEBUG_CRASH( ("Attempted to specify a locomotor for object %s without an AIUpdate block.", tt->getName().str() ) );
		throw INI_INVALID_DATA;
	}

	LocomotorSetType set = (LocomotorSetType)INI::scanIndexList(ini->getNextToken(), TheLocomotorSetNames);
	if (!self->m_locomotorTemplates[set].empty())
	{
		if (ini->getLoadType() != INI_LOAD_CREATE_OVERRIDES)
		{
			DEBUG_CRASH(("re-specifying a LocomotorSet is no longer allowed"));
			throw INI_INVALID_DATA;
		}
	}

	self->m_locomotorTemplates[set].clear();
	for (const char* token = ini->getNextToken(); token; token = ini->getNextTokenOrNull())
	{
		if (!*token || stricmp(token, "None") == 0)
			continue;

		NameKeyType locoKey = NAMEKEY(token);
		const LocomotorTemplate* lt = TheLocomotorStore->findLocomotorTemplate(locoKey);
		if (!lt)
		{
			DEBUG_CRASH(("Locomotor %s not found!",token));
			throw INI_INVALID_DATA;
		}
		self->m_locomotorTemplates[set].push_back(lt);
	}
	// OpenCNC (rules 4, E168 12-06, FIRSTMODULE) the original's locomotor sets are the GameObject's (every AI module's): the AI module
	// marked RA3FirstAIModule (the Sea-wing's AIUpdate, after its JetAIUpdate) gets the same
	if (AIUpdateModuleData *other = tt->friend_getRA3FirstAIModuleInfo())
		if (other != self)
			other->m_locomotorTemplates[set] = self->m_locomotorTemplates[set];
}

//-------------------------------------------------------------------------------------------------
// subclasses may want to override this, to use a subclass of AIStateMachine.
AIStateMachine* AIUpdateInterface::makeStateMachine()
{
	if (const SageFsm::GameTable *fsm = OpenCNCRules::fsmTable(getObject()))
	{
		const SageFsm::Site site = RA3OreMinerBehavior::of(getObject()) != nullptr ? SageFsm::SITE_SUPPLY_TRUCK : SageFsm::SITE_UNIT;
		if (AIStateMachine *machine = SageFsm::makeMachine(fsm, site, getObject(), getAIUpdateModuleData()->m_stateMachineMode, "AIUpdateInterfaceMachine"))
			return machine;
	}
	// OpenCNC (S2): Red Alert 3's units get their own machine (for now with exactly AIStateMachine's states)
	if (RA3StateMachine::usedFor(getObject()))
		return newInstance(RA3StateMachine)( getObject(), "AIUpdateInterfaceMachine");
	return newInstance(AIStateMachine)( getObject(), "AIUpdateInterfaceMachine");
}

SupplyTruckAIInterface* AIUpdateInterface::getSupplyTruckAIInterface()
{
	return RA3OreMinerBehavior::of(getObject());
}

const SupplyTruckAIInterface* AIUpdateInterface::getSupplyTruckAIInterface() const
{
	return RA3OreMinerBehavior::of(getObject());
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
AIUpdateInterface::AIUpdateInterface( Thing *thing, const ModuleData* moduleData ) :
	UpdateModule( thing, moduleData )
{
	int i;

	m_priorWaypointID = 0xfacade;
	m_currentWaypointID	= 0xfacade;
	m_stateMachine = nullptr;
	m_nextEnemyScanTime = 0;
	m_currentVictimID = INVALID_ID;
	m_desiredSpeed = FAST_AS_POSSIBLE;
	m_lastCommandSource = CMD_FROM_AI;
	m_guardMode = GUARDMODE_NORMAL;
	m_guardTargetType[0] = m_guardTargetType[1] = GUARDTARGET_NONE;
	m_locationToGuard.zero();
	m_objectToGuard = INVALID_ID;
	m_areaToGuard = nullptr;
	m_attackInfo = nullptr;
	m_waypointCount = 0;
	m_waypointIndex = 0;
	m_completedWaypoint = nullptr;
	m_path = nullptr;
	m_requestedVictimID = INVALID_ID;
	m_requestedDestination.zero();
	m_requestedDestination2.zero();
	m_pathTimestamp = 0;
	m_ignoreObstacleID = INVALID_ID;
	m_pathExtraDistance = 0;
	m_pathfindGoalCell.x = m_pathfindGoalCell.y = -1;
	m_pathfindCurCell.x = m_pathfindCurCell.y = -1;
	m_blockedFrames = 0;
	m_curMaxBlockedSpeed = 0;
	m_bumpSpeedLimit = FAST_AS_POSSIBLE;
	m_ignoreCollisionsUntil = 0;
	m_queueForPathFrame = 0;
	m_finalPosition.zero();
	m_repulsor1 = INVALID_ID;
	m_repulsor2 = INVALID_ID;
	m_nextGoalPathIndex = -1;
	m_moveOutOfWay1 = INVALID_ID;
	m_moveOutOfWay2 = INVALID_ID;
	m_locomotorSet.clear();
	m_curLocomotor = nullptr;
	m_appliedLocomotorTemplate = nullptr;
	m_curLocomotorSet = LOCOMOTORSET_INVALID;
	m_locomotorGoalType = NONE;
	m_locomotorGoalData.zero();
	for (i = 0; i < MAX_TURRETS; i++)
		m_turretAI[i] = nullptr;
	m_turretSyncFlag = TURRET_INVALID;
	m_attitude = ATTITUDE_NORMAL;
	m_allowedToChase = FALSE;
	m_unitStance = UNIT_STANCE_GUARD;
	m_hasExtendedAI = FALSE;
	m_nextMoodCheckTime = 0;
#ifdef ALLOW_DEMORALIZE
	m_demoralizedFramesLeft = 0;
#endif
#ifdef ALLOW_SURRENDER
	m_surrenderedFramesLeft = 0;
	m_surrenderedPlayerIndex = -1;
#endif
	m_crateCreated = INVALID_ID;
	m_tmpInt = 0;
	m_doFinalPosition = FALSE;
	m_waitingForPath = FALSE;
	m_isAttackPath = FALSE;
	m_isFinalGoal = FALSE;
	m_isApproachPath = FALSE;
	m_isSafePath = FALSE;
	m_movementComplete = FALSE;
	m_isMoving = FALSE;
	m_isBlocked = FALSE;
	m_isBlockedAndStuck = FALSE;
	m_upgradedLocomotors = FALSE;
	m_canPathThroughUnits = FALSE;
	m_randomlyOffsetMoodCheck = FALSE;
	m_isAiDead = FALSE;
	m_isRecruitable = TRUE; // Things default to being recruitable.
	m_executingWaypointQueue = FALSE;
	m_retryPath = FALSE;
	m_isInUpdate = FALSE;
	m_fixLocoInPostProcess = FALSE;

	// ---------------------------------------------

	for (i = 0; i < MAX_TURRETS; i++)
	{
		// OpenCNC (rules 4, E254 12-14, the fourth cycle's no. 4 SLOT_TURRET_AIM) a slot turret (the importer's AltTurret / RA3Turret3, RA3SlotTurret)
		// only while TurretAI::ra3SlotTurretsOn (a rules-4 game, GGC_RA3_SLOT_TURRET_AIM_OLD not 1): else none, as before
		if (getAIUpdateModuleData()->m_turretData[i] && (getAIUpdateModuleData()->m_turretData[i]->m_ra3SlotTurret == 0 || TurretAI::ra3SlotTurretsOn()))
		{
			m_turretAI[i] = newInstance(TurretAI)(getObject(), getAIUpdateModuleData()->m_turretData[i], (WhichTurretType)i);
		}
	}

	chooseLocomotorSet(LOCOMOTORSET_NORMAL);

#ifdef SLEEPY_AI
	setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
#endif
}

#ifdef ALLOW_SURRENDER
//=============================================================================
// Object::setSurrendered, and related methods ================================
//=============================================================================
void AIUpdateInterface::setSurrendered( const Object *objWeSurrenderedTo, Bool surrendered )
{
	if (surrendered)
	{
		Bool wasSurrendered = isSurrendered();

		const AIUpdateModuleData* d = getAIUpdateModuleData();

		if (m_surrenderedFramesLeft < d->m_surrenderDuration)
			m_surrenderedFramesLeft = d->m_surrenderDuration;

		const Player* playerWeSurrenderedTo = objWeSurrenderedTo ? objWeSurrenderedTo->getControllingPlayer() : nullptr;
		m_surrenderedPlayerIndex = playerWeSurrenderedTo ? playerWeSurrenderedTo->getPlayerIndex() : -1;

		if (!wasSurrendered)
		{
			//aiIdle(CMD_FROM_AI);
			// srj sez: calling aiIdle() won't work, since we are probably "effectivelyDead"...
			// meaning we won't respong to aiDoCommand! so go straight to the metal here:
			getStateMachine()->clear();
			getStateMachine()->setState( AI_IDLE );
			setLastCommandSource(CMD_FROM_AI);

			// Play our sound surrendered
			AudioEventRTS surrenderSound = *getObject()->getTemplate()->getVoiceSurrender();
			surrenderSound.setObjectID(getObject()->getID());
			TheAudio->addAudioEvent(&surrenderSound);
		}
	}
	else
	{
		// GS During the act of surrendering, we dipped to 0 and then were manually set to have hit points.
		// That made us alive but marked as Dead.  Gotta undo that.

		getObject()->setEffectivelyDead( FALSE );

		m_surrenderedFramesLeft = 0;
		m_surrenderedPlayerIndex = -1;
	}

}
#endif

//=============================================================================
void AIUpdateInterface::setGoalPositionClipped(const Coord3D* in, CommandSourceType cmdSource)
{
	if (in)
	{
		Coord3D tmp  = *in;
		if (cmdSource == CMD_FROM_PLAYER)
		{
			Real fudge = TheGlobalData->m_partitionCellSize * 0.5f;
			if (getObject()->isKindOf(KINDOF_AIRCRAFT) && getObject()->isSignificantlyAboveTerrain() && m_curLocomotor != nullptr)
			{
				// aircraft must stay further away from the map edges, to prevent getting "lost"
				fudge = max(fudge, m_curLocomotor->getPreferredHeight());
			}
			Region3D mapRegion;
			TheTerrainLogic->getExtent( &mapRegion );
			if (tmp.x < mapRegion.lo.x + fudge)
			{
				tmp.x = mapRegion.lo.x + fudge;
			}
			if (tmp.x > mapRegion.hi.x - fudge)
			{
				tmp.x = mapRegion.hi.x - fudge;
			}
			if (tmp.y < mapRegion.lo.y + fudge)
			{
				tmp.y = mapRegion.lo.y + fudge;
			}
			if (tmp.y > mapRegion.hi.y - fudge)
			{
				tmp.y = mapRegion.hi.y - fudge;
			}
		}
		getStateMachine()->setGoalPosition(&tmp);
	}
	else
	{
		getStateMachine()->setGoalPosition(nullptr);
	}
}

/// OpenCNC (rules 4, M3 commit D2) GGC_RA3_GOALCLAIM_EARLY_OLD=1: the goal claimed when the pathfinder's queue reaches
/// the unit (doPathfind), as before; else as the path is asked for (requestPath)
static Bool ra3GoalClaimEarlyOld()
{
	const Bool old = GGC_LOGIC_ENV("GGC_RA3_GOALCLAIM_EARLY_OLD") && GGC_LOGIC_ENV("GGC_RA3_GOALCLAIM_EARLY_OLD")[0] == '1';
	return old;
}

//-------------------------------------------------------------------------------------------------

/* Called by the pathfinder when it processes the pathfind queue.  Basically, it's our turn
to call use the PathfindServicesInterface to do a pathfind operation.  This shouldn't be called
(and in fact is very hard to do because PathfindServicesInterace is private to the pathfinder)
except by the pathfinder during pathfind queue processing.  jba */
//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::doPathfind( PathfindServicesInterface *pathfinder )
{
	if (!m_waitingForPath) {
		return;
	}
	//CRCDEBUG_LOG(("AIUpdateInterface::doPathfind() for object %d", getObject()->getID()));
	m_waitingForPath = FALSE;
	// (P2 LINE_NOW) a request asked for while this one is served is queued (requestPath serves at once only outside doPathfind)
	RA3AIUpdateInterface *const ra3 = RA3AIUpdateInterface::fromAI(this);
	struct RA3InDoPathfind { RA3InDoPathfind() { ++RA3AIUpdateInterface::s_ra3InDoPathfind; } ~RA3InDoPathfind() { --RA3AIUpdateInterface::s_ra3InDoPathfind; } } ra3InDoPathfind;
	const Bool ra3Extend = ra3 != nullptr && ra3->m_ra3Extending;
	if (ra3 != nullptr)
	{
		ra3->m_ra3Extending = FALSE;
		ra3->m_ra3ExtendCount = ra3Extend ? ra3->m_ra3ExtendCount + 1 : 0;
		TheAI->pathfinder()->ra3SetExtendCount( ra3->m_ra3ExtendCount );
	}
	else
		TheAI->pathfinder()->ra3SetExtendCount( 0 );
	UnitTrace::PathScope unitTraceScope(this, getObject());	// OpenCNC (T1): the unit trace, the path it got
	if (m_isSafePath) {
		destroyPath();
		Coord3D pos1, pos2;
		pos1.set(-1000,-1000,0);
		Object *repulsor = TheGameLogic->findObjectByID(m_repulsor1);
		if (repulsor) {
			pos1 = *repulsor->getPosition();
		}
		pos2 = pos1;
		repulsor = TheGameLogic->findObjectByID(m_repulsor2);
		if (repulsor) {
			pos2 = *repulsor->getPosition();
		}
		m_path = pathfinder->findSafePath(getObject(), m_locomotorSet,
			getObject()->getPosition(),
			&pos1, 	&pos2,
			getObject()->getVisionRange() + TheAI->getAiData()->m_repulsedDistance);
		return;
	}
	if (m_isApproachPath & !isDoingGroundMovement()) {
		m_isApproachPath = false;
	}
	if (m_isApproachPath) {
		destroyPath();
		// OpenCNC (new pathfinding, Red Alert 3 survey 2026-11-01): a unit the navmesh serves gets its approach path (as
		// near as it can go) from the navmesh, as its other paths; none there: the grid's closest path, as before (it
		// searched up to 20000 cells for ships sent at targets inland). GGC_NAVMESH_APPROACH_OLD=1: the grid
		const Bool s_approachOld = GGC_LOGIC_ENV("GGC_NAVMESH_APPROACH_OLD") && GGC_LOGIC_ENV("GGC_NAVMESH_APPROACH_OLD")[0] == '1';
		if (!s_approachOld && OpenCNCRules::pathPart(OpenCNCRules::PATH_NAVQUERY) && TheNavMesh != nullptr
			&& NavMeshSystem::kindOf(getObject()) >= 0 && NavMeshSystem::layerServed(getObject()->getLayer())
			&& NavMeshSystem::layerServed(TheTerrainLogic->getLayerForDestination(&m_requestedDestination)) && !m_isBlockedAndStuck)
		{
			Bool toNearest = FALSE;
			m_path = TheNavMesh->findPath(getObject(), getObject()->getPosition(), &m_requestedDestination, &toNearest);
			if (m_path != nullptr)
				m_path->markOptimized();
		}
		// OpenCNC (P-B PF-09; GGC_RA3_GENERALS_ZONES_OLD) without Generals' zones a unit the 20-unit search serves takes it first
		// (its goal backed off by 6B1820, its partial path: as near as it gets); none: the closest path, which then searches
		// our cells without the zones (STAND-IN: the original's 20-unit search gives none there; pbs2: a miner's dock goal
		// the 20-unit search cannot reach, powers6 line 88)
		if (m_path == nullptr && Pathfinder::ra3NoGeneralsZones()
			&& TheAI->pathfinder()->ra3Grid20On(getObject(), m_locomotorSet.getValidSurfaces(), TRUE))
		{
			TheAI->pathfinder()->ra3SetWantPartial( TRUE );
			m_path = pathfinder->findPath(getObject(), m_locomotorSet, getObject()->getPosition(), &m_requestedDestination);
			TheAI->pathfinder()->ra3SetWantPartial( FALSE );
			(void)TheAI->pathfinder()->ra3TakePartial();
		}
		if (m_path == nullptr)
			m_path = pathfinder->findClosestPath(getObject(), m_locomotorSet, getObject()->getPosition(),
				&m_requestedDestination, m_isBlockedAndStuck, 0.2f, FALSE );
		if (isDoingGroundMovement() && getPath()) {
			TheAI->pathfinder()->updateGoal(getObject(), getPath()->getLastNode()->getPosition(),
				getPath()->getLastNode()->getLayer());
		}
		return;
	}
	if (m_isAttackPath) {
		Object *victim = nullptr;
		if (m_requestedVictimID != INVALID_ID) {
			victim = TheGameLogic->findObjectByID(m_requestedVictimID);
		}
		if (computeAttackPath(pathfinder, victim, &m_requestedDestination))	{
			// OpenCNC (P0-5 path cap, rules 4): a partial attack path (6B24E0) places no goal claim (70D310: 6988B0)
			if (getPath() && !TheAI->pathfinder()->ra3TakePartial()) {
				TheAI->pathfinder()->updateGoal(getObject(), getPath()->getLastNode()->getPosition(),
					getPath()->getLastNode()->getLayer());
			}
			//CRCDEBUG_LOG(("AIUpdateInterface::doPathfind() - m_isAttackPath = TRUE after computeAttackPath"));
			m_isAttackPath = TRUE;
			return;
		}
		//CRCDEBUG_LOG(("AIUpdateInterface::doPathfind() - m_isAttackPath = FALSE after computeAttackPath()"));
		m_isAttackPath = FALSE;
		if (victim) {
			m_requestedDestination = *victim->getPosition();
			/* find a pathable destination near the victim.*/
			TheAI->pathfinder()->adjustToPossibleDestination(getObject(), getLocomotorSet(), &m_requestedDestination);
			ignoreObstacle(victim);
		}
	}
	// OpenCNC (rules 4, M3): a stand-in, E3 (test11: of two vehicles sent to one point the later stops ~36 short; round
	// 18 A's guess: whichever plans first claims the goal; mechanism not found, round 19): the final goal moved to the
	// nearest spot no other unit claims (Pathfinder::adjustDestination: no other unit's goal, nor a standing unit, on its
	// cells), then claimed (updateGoal below); the claim goes with the unit's next goal. Red Alert 3's pushing does not
	// keep units apart (they may overlap), so 25 sent to one point stood on one spot. GGC_RA3_GOALCLAIM_OFF=1: the goal as given.
	// (M3 commit D2: round 20 A 20.3.1 confirms it in direction, E1 for the order, the search body not seen; it is made as
	// the path is asked for, requestPath: here only with GGC_RA3_GOALCLAIM_EARLY_OLD=1)
	const Bool s_goalClaimOff = GGC_LOGIC_ENV("GGC_RA3_GOALCLAIM_OFF") && GGC_LOGIC_ENV("GGC_RA3_GOALCLAIM_OFF")[0] == '1';
	if (!s_goalClaimOff && ra3GoalClaimEarlyOld() && m_isFinalGoal && !m_isBlockedAndStuck && isDoingGroundMovement() && RA3Push::active(getObject()))
	{
		const Coord3D asked = m_requestedDestination;
		if (RA3Push::goalAdjust23(getObject()))	// (round 23 23.2.4: 6114D0's 6ACF10, Pathfinder::adjustGoalRA3v23)
		{
			if (!RA3Push::goalAdjust23Nearest() || !TheAI->pathfinder()->adjustGoalNearestRA3(getObject(), m_locomotorSet, &m_requestedDestination, TRUE))	// (c50: 6114D0's, pick)
				TheAI->pathfinder()->adjustGoalRA3v23(getObject(), &m_requestedDestination);
		}
		else if (RA3Push::goalAdjust3x3(getObject()))	// (M3 commit D2, round 21 B D-4: 6ACF10's 3 x 3)
			TheAI->pathfinder()->adjustGoalRA3(getObject(), &m_requestedDestination);
		else if (!TheAI->pathfinder()->adjustDestination(getObject(), m_locomotorSet, &m_requestedDestination))
			m_requestedDestination = asked;
		TheAI->pathfinder()->updateGoal(getObject(), &m_requestedDestination, TheTerrainLogic->getLayerForDestination(&m_requestedDestination));
		if (RA3Push::logs(getObject()))
			fprintf(stderr, "[claim] f%u %u %s: goal %.1f %.1f -> %.1f %.1f\n", TheGameLogic->getFrame(), (unsigned)getObject()->getID(),
				getObject()->getTemplate()->getName().str(), asked.x, asked.y, m_requestedDestination.x, m_requestedDestination.y);
	}
	if (ra3 != nullptr) ra3->m_ra3Extending = ra3Extend;
	computePath(pathfinder, &m_requestedDestination);
	if (ra3 != nullptr) ra3->m_ra3Extending = FALSE;
	if (m_isFinalGoal && isDoingGroundMovement() && getPath() && !(ra3 != nullptr && ra3->m_ra3PathPartial) && !RA3AIUpdateInterface::s_ra3EmptyKept) {
		TheAI->pathfinder()->updateGoal(getObject(), getPath()->getLastNode()->getPosition(),
			getPath()->getLastNode()->getLayer());
	}
	if (m_queueForPathFrame > TheGameLogic->getFrame()) {
		m_waitingForPath = TRUE;
	}
#ifdef SLEEPY_AI
	// if we're no longer waiting for a path, make sure we wake up right away!
	if (!m_waitingForPath)
	{
		wakeUpNow();
	}
#endif
}

//-------------------------------------------------------------------------------------------------
/* Queues a pathfind request.  If we are able to compute a quick path without using the
pathfinder (air units just move point to point) it generates the path immediately.  Otherwise the path
will be processed when we get to the front of the pathfind queue. jba */
//-------------------------------------------------------------------------------------------------
/// OpenCNC (test9): how long a path asked for within 3 frames of the last one waits. Generals: a second (against
/// spinning). Red Alert 3's units (RA3StateMachine) only until those 3 frames have passed: in test9.1 the original's
/// Guardian on GUARD turned back for its guard point as soon as it was 200 out (its VisionRange), ours drove on for
/// 15 more frames (75 further) because the way back came right after the chase's last path. GGC_RA3_REPATH_WAIT_OLD=1:
/// a second, as before
static Int ra3QuickRepathWait(const Object *obj, UnsignedInt pathTimestamp)
{
	const Bool old = GGC_LOGIC_ENV("GGC_RA3_REPATH_WAIT_OLD") && GGC_LOGIC_ENV("GGC_RA3_REPATH_WAIT_OLD")[0] == '1';
	if (old || !TheGlobalData->m_ra3Only || !RA3StateMachine::usedFor(obj))
		return LOGICFRAMES_PER_SECOND;
	const Int wait = (Int)(pathTimestamp + 3) - (Int)TheGameLogic->getFrame();
	return wait > 0 ? wait : 1;
}

void AIUpdateInterface::requestPath( Coord3D *destination, Bool isFinalGoal, Bool ra3MayAdjust )
{

	if (m_locomotorSet.getValidSurfaces() == 0) {
		DEBUG_CRASH(("Attempting to path immobile unit."));
	}
	RA3AIUpdateInterface *const ra3 = RA3AIUpdateInterface::fromAI(this);
	PerfStats::count(PerfStats::CNT_REQ_MOVE);

	//DEBUG_LOG(("Request Frame %d, obj %s %x", TheGameLogic->getFrame(), getObject()->getTemplate()->getName().str(), getObject()));
	m_requestedDestination = *destination;
	m_isFinalGoal = isFinalGoal;
	CRCDEBUG_LOG(("AIUpdateInterface::requestPath() - m_isAttackPath = FALSE for object %d", getObject()->getID()));
	m_isAttackPath = FALSE;
	m_requestedVictimID = INVALID_ID;
	m_isApproachPath = FALSE;
	m_isSafePath = FALSE;
	// OpenCNC (rules 4, M3 commit D2; IDA round 20 A 20.3.1 and item 6, E1: 83 StartMove's enter 820DB0 -> 6114D0 moves
	// the goal (6ACF10, not exported), 85 CreatePath's enter 801F90 -> 6DD230 -> Cell_keep8 claims it at once, the old
	// claim given back first (6982C0), before the path exists): the goal claim (doPathfind's stand-in) as the path is
	// asked for, unit by unit in the frame's order, so a later one sees the claims made before it in the same frame
	// (test11 S1', E3; DEVLOG: "the first plan of a group moves no goal"). Claimed but not moved for a goal object or with
	// the status 93 IS_LEAVING_FACTORY (6FBFD0); not mapped: status 8, the AI's virtual +508 / +648, 690AD0, 6D9BC0, the move machine's
	// +124 "may adjust" byte (taken as m_isFinalGoal). The quick path goes to the claimed point too. (Our fsm's 85 has
	// claimed it already: the same point again.) GGC_RA3_GOALCLAIM_EARLY_OLD=1: as before (doPathfind)
	const Bool s_goalClaimOffEarly = GGC_LOGIC_ENV("GGC_RA3_GOALCLAIM_OFF") && GGC_LOGIC_ENV("GGC_RA3_GOALCLAIM_OFF")[0] == '1';
	Bool ra3Claimed = FALSE;
	if (!s_goalClaimOffEarly && !ra3GoalClaimEarlyOld() && m_isFinalGoal && !m_isBlockedAndStuck && isDoingGroundMovement()
		&& RA3Push::active(getObject()))
	{
		static const Int leaving = RA3WeaponStatuses::statusIndex("IS_LEAVING_FACTORY");
		// (SG2, MAYADJUST) the move machine's +124 0 (ra3MayAdjust FALSE: 85's): claimed, not moved (6FBFD0 false: 6114D0
		// neither picks nor calls 6ACF10); nor with 6FBFD0's status 8 PARACHUTING (R38A R38-01, E1)
		const Bool mayMove = ra3MayAdjust && getStateMachine()->getGoalObject() == nullptr
			&& !(leaving >= 0 && RA3WeaponStatuses::isOn(getObject(), leaving))
			&& !(Pathfinder::ra3Rules4Game() && !Pathfinder::ra3MayAdjustOld() && getObject()->testStatus(OBJECT_STATUS_PARACHUTING));
		const Coord3D asked = m_requestedDestination;
		if (mayMove && RA3Push::goalAdjust23(getObject()))	// (round 23 23.2.4: 6114D0's 6ACF10, Pathfinder::adjustGoalRA3v23)
		{
			if (!RA3Push::goalAdjust23Nearest() || !TheAI->pathfinder()->adjustGoalNearestRA3(getObject(), m_locomotorSet, &m_requestedDestination, TRUE))	// (c50: 6114D0's, pick)
				TheAI->pathfinder()->adjustGoalRA3v23(getObject(), &m_requestedDestination);
		}
		else if (mayMove && RA3Push::goalAdjust3x3(getObject()))	// (round 21 B D-4: 6ACF10's 3 x 3)
			TheAI->pathfinder()->adjustGoalRA3(getObject(), &m_requestedDestination);
		else if (mayMove && !TheAI->pathfinder()->adjustDestination(getObject(), m_locomotorSet, &m_requestedDestination))
			m_requestedDestination = asked;
		TheAI->pathfinder()->updateGoal(getObject(), &m_requestedDestination, TheTerrainLogic->getLayerForDestination(&m_requestedDestination));
		ra3Claimed = TRUE;
		if (RA3Push::logs(getObject()))
			fprintf(stderr, "[claim] f%u %u %s: goal %.1f %.1f -> %.1f %.1f (as asked for%s)\n", TheGameLogic->getFrame(),
				(unsigned)getObject()->getID(), getObject()->getTemplate()->getName().str(), asked.x, asked.y,
				m_requestedDestination.x, m_requestedDestination.y, mayMove ? "" : "; a goal object or leaving its factory: not moved");
	}
	// OpenCNC (rules 4, e14_s56: S6; IDA round 23 786940's head, pq23.c, E1; the node's +32 as rounds 18 / 19 / 27 read it,
	// the coordinator 11-14) a unit with a path whose node after the cursor (the cursor's own at the end) is a special one
	// (+32 not 0x7FFFFFFF, RA3_NODE_NORMAL: bridges, layers, waypoint links) asks for no path: AI+380 (m_pathTimestamp) the
	// frame, AI+400 (m_blockedFrames) 0, done; an ordinary path goes on to the request. After the claim (7A9580 / 6DD230
	// come first), before the quick path. Our mover makes no special node yet (the stored command's test, ra3StoredWaits,
	// is the same): no effect now. GGC_RA3_REPATH_OLD=1: as before
	if (Pathfinder::ra3RepathNew() && m_path != nullptr && ra3 != nullptr && ra3->m_ra3Mover != nullptr)
	{
		const RA3MoverPath &mp = ra3->m_ra3Mover->getPath();
		if (mp.head() >= 0 && mp.cursor() >= 0)
		{
			const Int next = mp.node(mp.cursor()).next;
			if (mp.node(next >= 0 ? next : mp.cursor()).special != RA3_NODE_NORMAL)
			{
				PerfStats::count(PerfStats::CNT_REQ_GATE);	// (e14_s56) -perfReport (reads only)
				m_pathTimestamp = TheGameLogic->getFrame();
				m_blockedFrames = 0;
				return;
			}
		}
	}
	if (canComputeQuickPath()) {
		computeQuickPath(ra3Claimed ? &m_requestedDestination : destination);
		return;
	}
	m_waitingForPath = TRUE;
	// (OpenCNC, IDA round 15, 15.6.2: GGC_RA3_GUARD_RETURN_LOG=1: each way back that is no longer held back)
	static const Bool atOnceLog = getenv("GGC_RA3_GUARD_RETURN_LOG") && getenv("GGC_RA3_GUARD_RETURN_LOG")[0] == '1';
	if (atOnceLog && ra3 != nullptr && ra3->m_ra3PathAtOnce && m_pathTimestamp > TheGameLogic->getFrame()-3)
		fprintf(stderr, "[ra3guardreturn] f%u %s %u: back at once (the last path %d frames ago)\n", TheGameLogic->getFrame(),
			getObject()->getTemplate()->getName().str(), (unsigned)getObject()->getID(), (Int)(TheGameLogic->getFrame() - m_pathTimestamp));
	if (m_pathTimestamp > TheGameLogic->getFrame()-3 && !(ra3 != nullptr && ra3->m_ra3PathAtOnce)) {
		/* Requesting path very quickly.  Can cause a spin. */
		//DEBUG_LOG(("%d Pathfind - repathing in less than 3 frames.  Waiting 1 second",
			//TheGameLogic->getFrame()));
		setQueueForPathTime(ra3QuickRepathWait(getObject(), m_pathTimestamp));
		// See if it has been too soon.
		// jba intense debug
		//DEBUG_LOG(("Info - RePathing very quickly %d, %d.", m_pathTimestamp, TheGameLogic->getFrame()));
		if (m_path && m_isBlockedAndStuck) {
			SteeringBaseline::g_unblockRepaths++; // P1-S1 baseline instrumentation
			setIgnoreCollisionTime(2*LOGICFRAMES_PER_SECOND);
			m_blockedFrames = 0;
			m_isBlocked = FALSE;
			m_isBlockedAndStuck = FALSE;
		}
		return;
	}
	UnitTrace::pathRequest(getObject(), "move", destination);	// OpenCNC (T1)
	// OpenCNC (rules 4, P2 LINE_NOW: ra3LineCase's note) its line goes through: its path now (doPathfind as the queue would
	// serve it: computePath's straight path, its curve, the goal on it, the scan; 786940 -> 7866A0 -> 70D310), not queued
	if (ra3 != nullptr && ra3->ra3LineNow())
	{
		if (RA3Push::logs(getObject()))
			fprintf(stderr, "[linenow] f%u %u %s: to %.1f %.1f: its line goes through, served at once\n", TheGameLogic->getFrame(),
				(unsigned)getObject()->getID(), getObject()->getTemplate()->getName().str(), m_requestedDestination.x, m_requestedDestination.y);
		RA3AIUpdateInterface::s_ra3LineNowFor = getObject()->getID();
		const Bool served = TheAI->pathfinder()->ra3ServeNow(getObject()->getID());
		RA3AIUpdateInterface::s_ra3LineNowFor = INVALID_ID;
		if (served)
			return;
	}
	TheAI->pathfinder()->queueForPath(getObject()->getID());

}

//-------------------------------------------------------------------------------------------------

//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::requestAttackPath( ObjectID victimID, const Coord3D* victimPos )
{
	if (m_locomotorSet.getValidSurfaces() == 0) {
		DEBUG_CRASH(("Attempting to path immobile unit."));
	}
	CRCDEBUG_LOG(("AIUpdateInterface::requestAttackPath() - m_isAttackPath = TRUE for object %d", getObject()->getID()));
	m_requestedDestination = *victimPos;
	m_requestedVictimID = victimID;
	m_isAttackPath = TRUE;
	m_isApproachPath = FALSE;
	m_isSafePath = FALSE;
	m_waitingForPath = TRUE;
	if (m_pathTimestamp > TheGameLogic->getFrame()-3) {
		/* Requesting path very quickly.  Can cause a spin. */
		//DEBUG_LOG(("%d Pathfind - repathing in less than 3 frames.  Waiting 2 second",TheGameLogic->getFrame()));
		setQueueForPathTime(2*LOGICFRAMES_PER_SECOND);
		setLocomotorGoalNone();
		return;
	}
	UnitTrace::pathRequest(getObject(), "attack", victimPos);	// OpenCNC (T1)
	TheAI->pathfinder()->queueForPath(getObject()->getID());
}

//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::requestApproachPath( Coord3D *destination )
{
	if (m_locomotorSet.getValidSurfaces() == 0) {
		DEBUG_CRASH(("Attempting to path immobile unit."));
	}
	m_requestedDestination = *destination;
	m_isFinalGoal = TRUE;
	CRCDEBUG_LOG(("AIUpdateInterface::requestApproachPath() - m_isAttackPath = FALSE for object %d", getObject()->getID()));
	m_isAttackPath = FALSE;
	m_requestedVictimID = INVALID_ID;
	m_isApproachPath = TRUE;
	m_isSafePath = FALSE;
	m_waitingForPath = TRUE;
	if (m_pathTimestamp > TheGameLogic->getFrame()-3) {
		/* Requesting path very quickly.  Can cause a spin. */
		//DEBUG_LOG(("%d Pathfind - repathing in less than 3 frames.  Waiting 2 second",TheGameLogic->getFrame()));
		setQueueForPathTime(2*LOGICFRAMES_PER_SECOND);
		return;
	}
	UnitTrace::pathRequest(getObject(), "approach", destination);	// OpenCNC (T1)
	TheAI->pathfinder()->queueForPath(getObject()->getID());
}

//-------------------------------------------------------------------------------------------------
// Requests a safe path away from the repulsor.
void AIUpdateInterface::requestSafePath( ObjectID repulsor )
{
	if (repulsor != m_repulsor1) {
		m_repulsor2 = m_repulsor1; // save the prior repulsor.
	}
	m_repulsor1 = repulsor;
	m_isFinalGoal = FALSE;
	CRCDEBUG_LOG(("AIUpdateInterface::requestSafePath() - m_isAttackPath = FALSE for object %d", getObject()->getID()));
	m_isAttackPath = FALSE;
	m_requestedVictimID = INVALID_ID;
	m_isApproachPath = FALSE;
	m_isSafePath = TRUE;
	m_waitingForPath = TRUE;
	if (m_pathTimestamp > TheGameLogic->getFrame()-3) {
		/* Requesting path very quickly.  Can cause a spin. */
		//DEBUG_LOG(("%d Pathfind - repathing in less than 3 frames.  Waiting 2 second",TheGameLogic->getFrame()));
		setQueueForPathTime(2*LOGICFRAMES_PER_SECOND);
		return;
	}
	UnitTrace::pathRequest(getObject(), "safe", nullptr);	// OpenCNC (T1)
	TheAI->pathfinder()->queueForPath(getObject()->getID());
}

enum {WAYPOINT_PATH_LIMIT=1024};
//-------------------------------------------------------------------------------------------------
//
void AIUpdateInterface::setPathFromWaypoint(const Waypoint *way, const Coord2D *offset)
{
	destroyPath();
	m_path = newInstance(Path);
	Coord3D pos = *getObject()->getPosition();
	m_path->prependNode( &pos, LAYER_GROUND );
	m_path->markOptimized();
	int count = 0;
	while (way) {
		Coord3D wayPos = *way->getLocation();
		wayPos.x += offset->x;
		wayPos.y += offset->y;
		if (way->getLink(0) == nullptr) {
			TheAI->pathfinder()->snapPosition(getObject(), &wayPos);
		}
		m_path->appendNode( &wayPos, LAYER_GROUND );
		way = way->getLink(0);
		count++;
		if (count>WAYPOINT_PATH_LIMIT) break;
	}
	m_waitingForPath = FALSE;
	TheAI->pathfinder()->setDebugPath(m_path);
#ifdef SLEEPY_AI
	// if we're no longer waiting for a path, make sure we wake up right away!
	wakeUpNow();
#endif
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (round 24 B, 2026-11-08): TRUE inside onObjectCreated's first initDefaultState. The creator (ThingFactory's
	callers: the map, scripts, OCLs, factories) places the object only after newObject returns, so a stance root entered
	there (Idle's 7F23C0 conditions: 16 / 93 take the owner's position as their point, 7F62C0 / 7F4540) would keep the
	origin as the guard point; with it the root is entered at the object's first update, where it stands. (Round 26 D 26.6.4
	and C 26.5.1, E1) the original builds the root machine in the Object constructor (7C1C90 -> each module's main vtable
	+24: the AI's 6D9220) and enters 0 there, before the registration (4EE040) and before it is placed; 0 -> 93 / 16 / 94 /
	95 at the AI's first update (the next frame), the guard point being where it is then (7F62C0); entering our root at the
	first update is the same for the stance roots (that frame, that point). 4EE150 is destroyObject and 787FB0 the AI's
	onDestroy: nothing to do with the root; round 25 D's "placed, then registered" is void. (Round 27 D 27.5.3, E1 + E2)
	6D9220 builds the root only when AI+60 is empty (vt+676 -> AI+60, then the root's vt+24: initialise, enter 0): it is
	idempotent, the root is built once (a load or another vt+24 call neither rebuilds it nor enters 0 again); only the +0x18
	slot of the ten AI vtables holds it (no direct call). The user (11-10) keeps our form. GGC_RA3_STANCE_ROOT_CREATE_OLD=1:
	always FALSE */
//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::onObjectCreated()
{
	if (m_stateMachine == nullptr)
	{
		m_stateMachine = makeStateMachine();
		m_stateMachine->initDefaultState();
	}
	applyLocomotorActiveState();
}

//-------------------------------------------------------------------------------------------------
AIUpdateInterface::~AIUpdateInterface()
{
	m_locomotorSet.clear();
	m_curLocomotor = nullptr;

	if( m_stateMachine ) {
		m_stateMachine->halt();
		deleteInstance(m_stateMachine);
	}

	for (int i = 0; i < MAX_TURRETS; i++)
	{
		deleteInstance(m_turretAI[i]);
		m_turretAI[i] = nullptr;
	}
	m_stateMachine = nullptr;

	// destroy the current path. (destroyPath is nullptr savvy)
	destroyPath();

}

//=============================================================================
void AIUpdateInterface::setTurretTargetObject(WhichTurretType tur, Object* o, Bool forceAttacking)
{
	if (m_turretAI[tur])
	{
		m_turretAI[tur]->setTurretTargetObject(o, forceAttacking);
	}
}

//=============================================================================
Object* AIUpdateInterface::getTurretTargetObject( WhichTurretType tur, Bool clearDeadTargets )
{
	if( m_turretAI[ tur ] )
	{
		Object *obj;
		Coord3D pos;
		if( m_turretAI[ tur ]->friend_getTurretTarget( obj, pos, clearDeadTargets ) == TARGET_OBJECT )
		{
			return obj;
		}
	}
	return nullptr;
}

//=============================================================================
void AIUpdateInterface::setTurretTargetPosition(WhichTurretType tur, const Coord3D* pos)
{
	if (m_turretAI[tur])
	{
		m_turretAI[tur]->setTurretTargetPosition(pos);
	}
}

//=============================================================================
void AIUpdateInterface::setTurretEnabled(WhichTurretType tur, Bool enabled)
{
	if (m_turretAI[tur])
	{
		m_turretAI[tur]->setTurretEnabled( enabled );
	}
}

//=============================================================================
void AIUpdateInterface::recenterTurret(WhichTurretType tur)
{
	if (m_turretAI[tur])
	{
		m_turretAI[tur]->recenterTurret();
	}
}

//=============================================================================
Bool AIUpdateInterface::isTurretEnabled( WhichTurretType tur ) const
{
	if( m_turretAI[ tur ] )
	{
		return m_turretAI[ tur ]->isTurretEnabled();
	}
	return FALSE;
}

//=============================================================================
Bool AIUpdateInterface::isTurretInNaturalPosition(WhichTurretType tur) const
{
	if (m_turretAI[tur])
	{
		return m_turretAI[tur]->isTurretInNaturalPosition();
	}
	return FALSE;
}

//=============================================================================
Bool AIUpdateInterface::isWeaponSlotOnTurretAndAimingAtTarget(WeaponSlotType wslot, const Object* victim) const
{
	for (int i = 0; i < MAX_TURRETS; i++)
	{
		if (m_turretAI[i] && m_turretAI[i]->isWeaponSlotOnTurret(wslot))
		{
			return m_turretAI[i]->isTryingToAimAtTarget(victim);
		}
	}
	return FALSE;
}

//=============================================================================
Bool AIUpdateInterface::getTurretRotAndPitch(WhichTurretType tur, Real* turretAngle, Real* turretPitch) const
{
	if (m_turretAI[tur])
	{
		if (turretAngle)
			*turretAngle = m_turretAI[tur]->getTurretAngle();
		if (turretPitch)
			*turretPitch = m_turretAI[tur]->getTurretPitch();
		return TRUE;
	}
	return FALSE;
}

//=============================================================================
Real AIUpdateInterface::getTurretTurnRate(WhichTurretType tur) const
{
	return (tur != TURRET_INVALID && m_turretAI[tur] != nullptr) ?
					m_turretAI[tur]->getTurnRate() :
					0.0f;
}

//=============================================================================
WhichTurretType AIUpdateInterface::getWhichTurretForCurWeapon() const
{
	for (int i = 0; i < MAX_TURRETS; ++i)
		if (m_turretAI[i] && m_turretAI[i]->isOwnersCurWeaponOnTurret())
			return (WhichTurretType)i;

	return TURRET_INVALID;
}

//=============================================================================
WhichTurretType AIUpdateInterface::getWhichTurretForWeaponSlot(WeaponSlotType wslot, Real* turretAngle, Real* turretPitch) const
{
	for (int i = 0; i < MAX_TURRETS; ++i)
	{
		if (m_turretAI[i] && m_turretAI[i]->isWeaponSlotOnTurret(wslot))
		{
			if (turretAngle)
				*turretAngle = m_turretAI[i]->getTurretAngle();
			if (turretPitch)
				*turretPitch = m_turretAI[i]->getTurretPitch();

			return (WhichTurretType)i;
		}
	}
	return TURRET_INVALID;
}

//=============================================================================
Real AIUpdateInterface::getCurLocomotorSpeed() const
{
	if (m_curLocomotor != nullptr)
		return m_curLocomotor->getMaxSpeedForCondition(getObject()->getBodyModule()->getDamageState());

	DEBUG_LOG(("no current locomotor!"));
	return 0.0f;
}

//=============================================================================
void AIUpdateInterface::setLocomotorUpgrade(Bool set)
{
	m_upgradedLocomotors = set;
	if (m_curLocomotorSet == LOCOMOTORSET_NORMAL || m_curLocomotorSet == LOCOMOTORSET_NORMAL_UPGRADED)
		chooseLocomotorSet(LOCOMOTORSET_NORMAL);
}

//-------------------------------------------------------------------------------------------------
//=============================================================================
Bool AIUpdateInterface::chooseLocomotorSet(LocomotorSetType wst)
{
	DEBUG_ASSERTCRASH(wst != LOCOMOTORSET_NORMAL_UPGRADED, ("never pass LOCOMOTORSET_NORMAL_UPGRADED here"));
	if (wst == LOCOMOTORSET_NORMAL && m_upgradedLocomotors)
		wst = LOCOMOTORSET_NORMAL_UPGRADED;

	if (wst == m_curLocomotorSet)
		return TRUE;

	// OpenCNC (rules 4, R42C-3; 7A9750 copies the locomotor's +0xA8, E1) the ResubmergeDelay lock goes on to the new set's
	// locomotor (Locomotor::ra3ResubmergeHoldOn)
	const UnsignedInt ra3ResubmergeUntil = m_curLocomotor != nullptr ? m_curLocomotor->ra3ResubmergeUntil() : 0;
	const Real ra3SpeedH = m_curLocomotor != nullptr ? m_curLocomotor->getRA3SpeedHeightOffset() : 0.0f;
	const Bool wasGround = isDoingGroundMovement();
	if (chooseLocomotorSetExplicit(wst))
	{
		chooseGoodLocomotorFromCurrentSet();
		if (m_curLocomotor != nullptr && Locomotor::ra3ResubmergeHoldOn())
			m_curLocomotor->ra3SetResubmergeUntil(ra3ResubmergeUntil);
		if (m_curLocomotor != nullptr && Locomotor::ra3LocoXsdOn(getObject()))
			m_curLocomotor->setRA3SpeedHeightOffset(ra3SpeedH);
		// Retail RA3 1.12 IDA (0x007CB660 -> 0x0069D610 unclaim / 0x006B1C90 reclaim):
		// When switching between ground/water and air locomotor sets (e.g. Mecha Tengu <-> Jet Tengu, Striker <-> Chopper VX,
		// Sea-Wing <-> Sky-Wing), immediately unclaim ground pathfinder cells on takeoff and reclaim on landing.
		const char *airTransformOld = GGC_LOGIC_ENV("GGC_RA3_AIRBORNE_TRANSFORM_COLLIDE_OLD");
		if (Pathfinder::ra3Rules4Game() && !(airTransformOld != nullptr && airTransformOld[0] == '1') &&
		    wasGround != isDoingGroundMovement() && TheAI != nullptr && TheAI->pathfinder() != nullptr &&
		    getObject() != nullptr && !getObject()->isEffectivelyDead())
		{
			TheAI->pathfinder()->removePos(getObject());
			if (isDoingGroundMovement())
				TheAI->pathfinder()->updatePos(getObject(), getObject()->getPosition());
		}
		return TRUE;
	}

	return FALSE;
}

//=============================================================================
// this should only be called by load/save, or by chooseLocomotorSet.
// it does no sanity checking; it just jams it in.
static Bool ra3LocoForbidOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_LOCO_FORBID_OLD");
	return Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

static Bool ra3LocomotorForbidden(const Object *obj, const LocomotorTemplate *lt)
{
	for (const AsciiString &s : lt->getRA3LocoForbiddenStatus())
		if (RA3WeaponStatuses::isOn(obj, s.str()))
			return TRUE;
	return FALSE;
}

Bool AIUpdateInterface::chooseLocomotorSetExplicit(LocomotorSetType wst)
{
	const LocomotorTemplateVector* set = getAIUpdateModuleData()->findLocomotorTemplateVector(wst);
	// OpenCNC (rules 4, LC-2; r42_result_C one-Q1-1: 796890, E1) GGC_RA3_LOCO_FORBID_OLD unset: the candidates are the set's
	// locomotors whose ForbiddenObjectStatus the object has none of; none (the flying Sky-Wing's ATTACKING set: its one water
	// locomotor forbids AIRBORNE_TARGET): the set is not taken and nothing changes (7A9750 returns 0 before it writes
	// anything). The pick in the set each frame (chooseGoodLocomotorFromCurrentSet, 73ABC0) does not look again. =1: all
	const Bool ra3Forbid = set != nullptr && ra3LocoForbidOn();
	if (ra3Forbid)
	{
		Bool ra3Any = FALSE;
		for (size_t i = 0; i < set->size(); ++i)
			if (set->at(i) != nullptr && !ra3LocomotorForbidden(getObject(), set->at(i)))
				ra3Any = TRUE;
		if (!ra3Any)
			return FALSE;
	}
	if (set)
	{
		m_locomotorSet.clear();
		m_curLocomotor = nullptr;
		for (size_t i = 0; i < set->size(); ++i)
		{
			const LocomotorTemplate* lt = set->at(i);
			if (lt && ra3Forbid && ra3LocomotorForbidden(getObject(), lt))
				continue;
			if (lt)
				m_locomotorSet.addLocomotor(lt);
		}
		m_curLocomotorSet = wst;
		return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::chooseGoodLocomotorFromCurrentSet()
{
	Locomotor* prevLoco = m_curLocomotor;

	Locomotor* newLoco = Locomotor::ra3LocoXsdOn(getObject())
		? TheAI->pathfinder()->ra3ChooseBestLocomotor(getObject(), getObject()->getLayer(), &m_locomotorSet, getObject()->getPosition(), prevLoco)
		: TheAI->pathfinder()->chooseBestLocomotorForPosition(getObject()->getLayer(), &m_locomotorSet, getObject()->getPosition());

	if (newLoco == nullptr)
	{
		if (prevLoco != nullptr)
		{
		/* due to physics, we might slight into a cell for which we have no loco
			(eg, cliff) and get stuck. this is bad. as a solution, we do this.
			this may look a little funny, but as a practical matter, it works well,
			since the pathfinder will prevent us from doing any significant "wrong" terrain. */
			newLoco = prevLoco;
		}
		else
		{
			/* this can happen for a newly-created object, which might come into being in
				the middle of an obstacle (e.g. a naval yard). Prefer water locomotor when over water. */
			const char *animFirstOld = GGC_LOGIC_ENV("GGC_RA3_ANIM_FIRSTMATCH_LASER_UV_OLD");
			const Coord3D *curPos = getObject()->getPosition();
			if (TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() &&
			    !(animFirstOld != nullptr && animFirstOld[0] == '1') &&
			    TheTerrainLogic && curPos && TheTerrainLogic->isUnderwater(curPos->x, curPos->y))
			{
				newLoco = m_locomotorSet.findLocomotor(LOCOMOTORSURFACE_WATER);
			}
			if (newLoco == nullptr)
				newLoco = m_locomotorSet.findLocomotor(LOCOMOTORSURFACE_GROUND);
		}
	}

	m_curLocomotor = newLoco;

	if (prevLoco != m_curLocomotor)
	{
		// make sure the group's speed will be recalculated
		if (getGroup())
			getGroup()->recomputeGroupSpeed();

		// turn off precision-z-pos anytime the loco changes, just in case,
		// since it should only be enabled in very special cases
		m_curLocomotor->setUsePreciseZPos(FALSE);
		// ditto for no-slow-down.
		m_curLocomotor->setNoSlowDownAsApproachingDest(FALSE);
		// ditto for ultra-accuracy.
		m_curLocomotor->setUltraAccurate(FALSE);
		if (prevLoco != nullptr && Locomotor::ra3LocoXsdOn(getObject()))
			m_curLocomotor->setRA3SpeedHeightOffset(prevLoco->getRA3SpeedHeightOffset());
	}
	applyLocomotorActiveState();
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (Red Alert 3, R11.1): what the object is while it has its current locomotor: Red Alert 3's
	ActiveObjectStatus and ActiveModelConditions (a water locomotor's WATER_LOCOMOTOR_ACTIVE and OVER_WATER: the Riptide
	ACV's torpedoes need the first, the user's issue 32). The last locomotor's off, this one's on. The engine's own
	locomotors have none: nothing changes for them */
void AIUpdateInterface::applyLocomotorActiveState()
{
	const LocomotorTemplate *now = m_curLocomotor ? m_curLocomotor->getLocomotorTemplate() : nullptr;
	if (!now || now == m_appliedLocomotorTemplate)
		return;
	const LocomotorTemplate *was = m_appliedLocomotorTemplate;
	const Bool OLD = (GGC_LOGIC_ENV("GGC_RA3_LOCOSTATUS_OLD") && GGC_LOGIC_ENV("GGC_RA3_LOCOSTATUS_OLD")[0] == '1');	// (as before R11.1: none of it; to compare)
	const Bool seawingStatusNew = Pathfinder::ra3Rules4Game() &&
		!(GGC_LOGIC_ENV("GGC_RA3_SKYWING_AIR_WEAPON_OLD") && GGC_LOGIC_ENV("GGC_RA3_SKYWING_AIR_WEAPON_OLD")[0] == '1') &&
		!(GGC_LOGIC_ENV("GGC_RA3_SEAWING_WEAPON_STATUS_OLD") && GGC_LOGIC_ENV("GGC_RA3_SEAWING_WEAPON_STATUS_OLD")[0] == '1');
	const Bool smoothZChanged = seawingStatusNew && ((was && was->getRA3SmoothZ()) || now->getRA3SmoothZ());
	if (OLD || (!smoothZChanged && !now->hasRA3ActiveState() && !(was && was->hasRA3ActiveState())))
	{
		m_appliedLocomotorTemplate = now;
		return;
	}
	Object *obj = getObject();
	// not yet when the object's statuses are not there yet (RA3WeaponStatuses, made after this module when the object is
	// made: it asks again once it is)
	if (!obj->getRA3WeaponStatuses())
		return;
	m_appliedLocomotorTemplate = now;
	if (was)
	{
		for (const AsciiString &s : was->getRA3ActiveStatus())
			RA3WeaponStatuses::set(obj, s.str(), FALSE);
		if (was->getRA3ActiveModelConditions().any())
			obj->clearModelConditionFlags(was->getRA3ActiveModelConditions());
		if (seawingStatusNew && was->getRA3SmoothZ() && !now->getRA3SmoothZ())
		{
			RA3WeaponStatuses::set(obj, "SUBMERGED", FALSE);
			RA3WeaponStatuses::set(obj, "SURFACED", FALSE);
		}
	}
	for (const AsciiString &s : now->getRA3ActiveStatus())
		RA3WeaponStatuses::set(obj, s.str(), TRUE);
	if (now->getRA3ActiveModelConditions().any())
		obj->setModelConditionFlags(now->getRA3ActiveModelConditions());
	if (seawingStatusNew && now->getRA3SmoothZ())
	{
		Real seaZ = 0.0f;
		const Coord3D *pos = obj->getPosition();
		if (TheTerrainLogic && pos && TheTerrainLogic->isUnderwater(pos->x, pos->y, &seaZ))
		{
			const Bool under = fabs(pos->z - (seaZ + now->getRA3WaterSurfaceOffset())) >= 0.1f;
			RA3WeaponStatuses::set(obj, "SUBMERGED", under);
			RA3WeaponStatuses::set(obj, "SURFACED", !under);
		}
	}
	// OpenCNC (rules 4, MC-1 L3; R38-02, E1 + E2: 73AAE0 clears the old locomotor's ActiveModelConditions and sets the new one's)
	// their OVER_WATER, kept apart by the importer (RA3ActiveOverWater): off with the last locomotor, on with this one (each
	// locomotor's flag, Locomotor::ra3OverWater744, sees to its own steps). GGC_RA3_OVER_WATER_744_OLD=1: not
	if (Locomotor::ra3OverWater744On())
	{
		if (was && was->getRA3ActiveOverWater() && !now->getRA3ActiveOverWater())
			obj->clearModelConditionState(MODELCONDITION_OVER_WATER);
		if (now->getRA3ActiveOverWater())
			obj->setModelConditionState(MODELCONDITION_OVER_WATER);
	}
}

//----------------------------------------------------------------------------------------------------------
// TheSuperHackers @bugfix WebbontheWeb 07/10/2026 The function can now return the crate object.
Object* AIUpdateInterface::checkForCrateToPickup()
{
	if (m_crateCreated != INVALID_ID)
	{
#if RETAIL_COMPATIBLE_CRC
		m_crateCreated = INVALID_ID; // we have processed it, so clear it.
#endif
		Object* crate = TheGameLogic->findObjectByID(m_crateCreated);
		m_crateCreated = INVALID_ID; // we have processed it, so clear it.
		if (crate)
		{
			for (BehaviorModule** m = crate->getBehaviorModules(); *m; ++m)
			{
				CollideModuleInterface* collide = (*m)->getCollide();
				if (!collide)
					continue;

				if( collide->wouldLikeToCollideWith(getObject()))
				{
					return crate;
				}
			}
		}
	}
	return nullptr;
}

#ifdef ALLOW_SURRENDER
//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::doSurrenderUpdateStuff()
{
	RELEASE_CRASH(("Read the comment in doSurrenderUpdateStuff"));

	/*
		If you ever re-enable this code, you must convert it to be
		properly sleepy. It is crucial that we avoid requiring a call
		to AIUpdate every frame just to support this. (srj)
	*/

	UnsignedInt prevSurrenderedFrames = m_surrenderedFramesLeft;

	if (m_surrenderedFramesLeft > 0)
		--m_surrenderedFramesLeft;

	if (m_surrenderedFramesLeft > 0)
		getObject()->setModelConditionState( MODELCONDITION_SURRENDER );
	else
		getObject()->clearModelConditionState( MODELCONDITION_SURRENDER );

	//
	// when we leave a surrendered state we give ourselves an idle command ... why you ask? Well
	// during the surrender sequence we might have started moving towards a POW truck come
	// to pick us up, but now we should stop and be all normal again
	//
	if( prevSurrenderedFrames > 0 && m_surrenderedFramesLeft == 0 )
	{
		m_surrenderedPlayerIndex = -1;
		aiIdle( CMD_FROM_AI );
	}
}
#endif

//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::setQueueForPathTime(Int frames)
{
#ifdef SLEEPY_AI
	if (frames >= UPDATE_SLEEP_NONE && getWakeFrame() > UPDATE_SLEEP(frames))
	{
		if (m_isInUpdate)
		{
			// we're changing this while in our own update (probably via a move state).
			// just do nothing, since update will calculate the correct sleep behavior at the end.
		}
		else
		{
			setWakeFrame(getObject(), UPDATE_SLEEP(frames));
		}
	}
#endif
	m_queueForPathFrame = frames ? (TheGameLogic->getFrame() + frames) : 0;
}

//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::wakeUpNow()
{
#ifdef SLEEPY_AI
	if (getWakeFrame() > UPDATE_SLEEP_NONE)
	{
		if (m_isInUpdate)
		{
			// we're changing this while in our own update (probably via a move state).
			// just do nothing, since update will calculate the correct sleep behavior at the end.
		}
		else
		{
			setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
		}
	}
#endif
}

//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::friend_notifyStateMachineChanged()
{
	wakeUpNow();
}

//-------------------------------------------------------------------------------------------------
/**
 * The "main loop" of the AI subsystem
 */
DECLARE_PERF_TIMER(AIUpdateInterface_update)
UpdateSleepTime AIUpdateInterface::update()
{
	USE_PERF_TIMER(AIUpdateInterface_update)
	UnitTrace::AIScope unitTraceScope(this, getObject());

	m_isInUpdate = TRUE;
	m_completedWaypoint = nullptr;
	UpdateSleepTime subMachineSleep = UPDATE_SLEEP_FOREVER;

	StateReturnType stRet = getStateMachine()->updateStateMachine();
	if (IS_STATE_SLEEP(stRet))
	{
		Int frames = GET_STATE_SLEEP_FRAMES(stRet);
		if (frames < subMachineSleep)
			subMachineSleep = UPDATE_SLEEP(frames);
	}
	else
	{
		subMachineSleep = UPDATE_SLEEP_NONE;
	}

	if (m_movementComplete)
	{
		setQueueForPathTime(0);
		destroyPath();
		setLocomotorGoalNone();
		getObject()->clearModelConditionState(MODELCONDITION_MOVING);

		Coord3D goalPos;
		if (TheAI->pathfinder()->goalPosition(getObject(), &goalPos))
		{
			Real dx = goalPos.x - getObject()->getPosition()->x;
			Real dy = goalPos.y - getObject()->getPosition()->y;
			if (dx * dx + dy * dy >= PATHFIND_CELL_SIZE_F * PATHFIND_CELL_SIZE_F)
			{
				goalPos = *getObject()->getPosition();
				TheAI->pathfinder()->snapPosition(getObject(), &goalPos);
			}
			setFinalPosition(&goalPos);
			TheAI->pathfinder()->updateGoal(getObject(), &goalPos, getObject()->getLayer());
		}
		m_movementComplete = FALSE;
		ignoreObstacle(nullptr);
	}

	UnsignedInt now = TheGameLogic->getFrame();
	if (m_queueForPathFrame != 0)
	{
		if (now >= m_queueForPathFrame)
		{
			TheAI->pathfinder()->queueForPath(getObject()->getID());
			setQueueForPathTime(0);
		}
		else
		{
			UnsignedInt sleepForPathDelta = m_queueForPathFrame - now;
			if (sleepForPathDelta < subMachineSleep)
				subMachineSleep = UPDATE_SLEEP(sleepForPathDelta);
		}
	}

	Object *obj = getObject();
	if (!obj->isEffectivelyDead() &&
		!obj->isDisabledByType(DISABLED_PARALYZED) &&
		!obj->isDisabledByType(DISABLED_UNMANNED) &&
		!obj->isDisabledByType(DISABLED_EMP) &&
		!obj->isDisabledByType(DISABLED_SUBDUED) &&
		!obj->isDisabledByType(DISABLED_HACKED))
	{
		for (int i = 0; i < MAX_TURRETS; ++i)
		{
			if (m_turretAI[i])
			{
				UpdateSleepTime tmp = m_turretAI[i]->updateTurretAI();
				if (tmp < subMachineSleep)
					subMachineSleep = tmp;
			}
		}
		if (obj->getIndependentWeaponSlots() != 0 && obj->testStatus(OBJECT_STATUS_IS_ATTACKING))
		{
			if (Object *victim = getCurrentVictim())
			{
				obj->fireIndependentWeapons(victim);
				subMachineSleep = UPDATE_SLEEP_NONE;
			}
			else if (const Coord3D *vPos = getCurrentVictimPos())
			{
				obj->fireIndependentWeapons(vPos);
				subMachineSleep = UPDATE_SLEEP_NONE;
			}
		}
	}

	if (isAiInDeadState() && !(getCurrentStateID() == AI_DEAD))
	{
		getStateMachine()->clear();
		getStateMachine()->setState(AI_DEAD);
		getStateMachine()->lock("AIUpdateInterface::update");
		subMachineSleep = UPDATE_SLEEP_NONE;
	}

	if (getAIUpdateModuleData()->findLocomotorTemplateVector(LOCOMOTORSET_ATTACKING))
	{
		UpdateSleepTime attackSleep = updateAttackingLocomotorSet();
		if (attackSleep < subMachineSleep)
			subMachineSleep = attackSleep;
	}

	UpdateSleepTime tmp = doLocomotor();
	if (tmp < subMachineSleep)
		subMachineSleep = tmp;

#ifdef ALLOW_DEMORALIZE
	RELEASE_CRASH(("If ALLOW_DEMORALIZE is ever defined, this code must be redone to do proper SLEEPY updates. (srj)"));
	if (m_demoralizedFramesLeft > 0)
		setDemoralized(m_demoralizedFramesLeft - 1);
#endif

#ifdef ALLOW_SURRENDER
	RELEASE_CRASH(("If ALLOW_SURRENDER is ever defined, this code must be redone to do proper SLEEPY updates. (srj)"));
	doSurrenderUpdateStuff();
#endif

	m_isInUpdate = FALSE;

	if (m_completedWaypoint != nullptr)
		return UPDATE_SLEEP_NONE;
#ifdef SLEEPY_AI
	return subMachineSleep;
#else
	return UPDATE_SLEEP_NONE;
#endif
}



//-------------------------------------------------------------------------------------------------
/**
 * Append waypoint to queue for later movement
 */
Bool AIUpdateInterface::queueWaypoint( const Coord3D *pos )
{
	if (m_waypointCount < MAX_WAYPOINTS)
	{
		m_waypointQueue[ m_waypointCount++ ] = *pos;
		return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/**
 * Start moving along the waypoint path in the queue
 */
void AIUpdateInterface::executeWaypointQueue()
{
	// the dead don't listen very well
	if (isAiInDeadState())
		return;

//	m_actionStack->clear();

	if (m_waypointCount > 0)
	{
		m_waypointIndex = 0;
		m_executingWaypointQueue = TRUE;
	}
}

//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::clearWaypointQueue()
{
	m_waypointCount = 0;
	m_executingWaypointQueue = FALSE;
}

//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::markAsDead()
{
	m_isAiDead = TRUE;
	getObject()->setEffectivelyDead(TRUE);
	wakeUpNow();	// wake us up immediately so that our anim plays promptly!
}

//-------------------------------------------------------------------------------------------------
/* Returns TRUE if this ai has a higher path priority than the other one.
The way to have a higher priority is:
1. If the paths were assigned when both units were in the same ai group, we use the path priority assigned.
2. If not, the unit that is in front has the higher priority.
3. If exactly tied (usually beacause both units got unfortunately snapped to the same location), ObjectID is used
to break the tie.
*/
Bool AIUpdateInterface::hasHigherPathPriority(AIUpdateInterface *otherAI) const
{
	Object *other = otherAI->getObject();

	// Dozers have highest priority.
	if (getObject()->isKindOf(KINDOF_DOZER) && !other->isKindOf(KINDOF_DOZER)) {
		return TRUE;
	}
	if (!getObject()->isKindOf(KINDOF_DOZER) && other->isKindOf(KINDOF_DOZER)) {
		return FALSE;
	}

	// Vehicles always have higher priority than infantry.
	if (getObject()->isKindOf(KINDOF_VEHICLE) && other->isKindOf(KINDOF_INFANTRY)) {
		return TRUE;
	}
	if (getObject()->isKindOf(KINDOF_INFANTRY) && other->isKindOf(KINDOF_VEHICLE)) {
		return FALSE;
	}

	// The paths aren't of the same group, so see which unit is in front.
	Coord3D ourDir = *getObject()->getUnitDirectionVector2D();
	Coord3D otherDir = *other->getUnitDirectionVector2D();
	if (ourDir.x*otherDir.x + ourDir.y*otherDir.y <= 0) {
		return getObject()->getID() < other->getID();
	}
	Coord2D	combinedDir;
	combinedDir.x = ourDir.x + otherDir.x;
	combinedDir.y = ourDir.y + otherDir.y;
	Coord2D vectorToOther;
	vectorToOther.x = other->getPosition()->x - getObject()->getPosition()->x;
	vectorToOther.y = other->getPosition()->y - getObject()->getPosition()->y;
	// Dot product is our directions projected onto each other.
	Real dotProduct = combinedDir.x*vectorToOther.x	+ combinedDir.y*vectorToOther.y;
	if (dotProduct>0) return FALSE;  // other is ahead of us along our directional vector.
	if (dotProduct<0) return TRUE; // We are ahead of other.
	// Exactly equal.  Use object id's to break the tie.
	return getObject()->getID() < other->getID();
}

//-------------------------------------------------------------------------------------------------
/* Returns max speed we can have and not run into unit that is blocking us.
*/
Real AIUpdateInterface::calculateMaxBlockedSpeed(Object *other) const
{
	Coord3D ourDir = *getObject()->getUnitDirectionVector2D();
	Coord3D otherDir = *other->getUnitDirectionVector2D();
	// Dot product is our directions projected onto each other.
	Coord2D vectorToOther;
	vectorToOther.x = other->getPosition()->x - getObject()->getPosition()->x;
	vectorToOther.y = other->getPosition()->y - getObject()->getPosition()->y;
	vectorToOther.normalize();
	Real dotProduct = vectorToOther.x*otherDir.x	+ vectorToOther.y*otherDir.y;
	if (dotProduct<0) return 0; // They are running into us.

	Real speedFactor = dotProduct;
	PhysicsBehavior *otherPhysics = other->getPhysics();
	if (!otherPhysics) {
		return m_curMaxBlockedSpeed;
	}
	Coord3D otherVel = *otherPhysics->getVelocity();
	otherVel.z = 0;
	// Calculate how fast other is moving away from us...
	Real awaySpeed = otherVel.length() * speedFactor;

	// Now calculate the amount we are moving relative to towards them...
	dotProduct = vectorToOther.x*ourDir.x	+ vectorToOther.y*ourDir.y;
	if (dotProduct<=0) {
		// Unexpected - we are moving away.  Shouldn't be blocked...
		return m_curMaxBlockedSpeed;
	}
	Real maxSpeed = awaySpeed / dotProduct;
	if (other->getFormationID()!=NO_FORMATION_ID && getObject()->getFormationID()==other->getFormationID()) {
		maxSpeed *= 0.55f; // don't let formations crowd each other.
	}
	if (maxSpeed>m_curMaxBlockedSpeed) return m_curMaxBlockedSpeed;
	return maxSpeed;
}


//-------------------------------------------------------------------------------------------------
Bool AIUpdateInterface::blockedBy(Object *other)
/* Returns TRUE if we are blocked from moving by the other object.*/
{
	Coord3D goalPos = *getStateMachine()->getGoalPosition();
	Object *obj = getObject();
	Coord3D pos = *obj->getPosition();
	ICoord2D goalCell = *getPathfindGoalCell();

	// If we are near our final goal, don't get stuck.
	if (goalCell.x>0 && goalCell.y>0) {
		Real dx = fabs(goalPos.x-pos.x);
		Real dy = fabs(goalPos.y-pos.y);
		if (dx<PATHFIND_CELL_SIZE_F && dy<PATHFIND_CELL_SIZE_F) {
			return FALSE; // If we're approaching our goal, ignore obstacles.
		}
	}

	Bool canCrush = obj->canCrushOrSquish(other, TEST_CRUSH_OR_SQUISH);
	if (canCrush) return FALSE; // just run over them.

	AIUpdateInterface* aiOther = other->getAI();

	if (!aiOther->isDoingGroundMovement()) {
		return FALSE; // Can't be blocked if the other is airborne.
	}
	if (!aiOther) return FALSE; // Ignore it.

	if (getCurLocomotor() && getCurLocomotor()->isMovingBackwards()) {
		return false; // don't collide.
	}
	Bool otherMoving = ( aiOther->m_locomotorGoalType != NONE );
	Coord3D otherPos = *other->getPosition();
	Real dx = pos.x-otherPos.x;
	Real dy = pos.y-otherPos.y;
	Real curDSqr = dx*dx+dy*dy;

	if (obj->isKindOf(KINDOF_INFANTRY) && other->isKindOf(KINDOF_INFANTRY)) {
		// Infantry doesn't tend to impede other infantry...
#ifdef INFANTRY_MOVES_THROUGH_INFANTRY
		if (!otherMoving) {
			return FALSE;  // Infantry can run through other infantry.
		}
		return FALSE;
#else
		// If we are crossing, just pass through.
		Coord3D ourDir = *obj->getUnitDirectionVector2D();
		Coord3D theirDir = *other->getUnitDirectionVector2D();
		// Dot product is our directions projected onto each other.
		Real dotProduct = ourDir.x*theirDir.x	+ ourDir.y*theirDir.y;
		if (dotProduct<=0.25) return FALSE;  // we are not moving in the same direction.
#endif
	}

	if (curDSqr < PATHFIND_CELL_SIZE_F*PATHFIND_CELL_SIZE_F*0.0001f) {
		// Somehow 2 units ended up on the same grid.
		// Lowest path priority wins.
		return (hasHigherPathPriority(aiOther));
	}

	// we've been blocked for a while.  If we're crossing, just move through.
	Coord3D ourDir = *obj->getUnitDirectionVector2D();
	Coord3D theirDir = *other->getUnitDirectionVector2D();
	// Dot product is our directions projected onto each other.
	Real dotProduct = ourDir.x*theirDir.x	+ ourDir.y*theirDir.y;
	if (getNumFramesBlocked()>LOGICFRAMES_PER_SECOND) {
		if (dotProduct<=0.0f) return FALSE;  // we are not moving in the same direction.
	}

	Real collisionAngle = ThePartitionManager->getRelativeAngle2D( obj, &otherPos );
	Real otherAngle = ThePartitionManager->getRelativeAngle2D( other, &pos );
	//DEBUG_LOG(("Collision angle %.2f, %.2f, %s, %x %s", collisionAngle*180/PI, otherAngle*180/PI, obj->getTemplate()->getName().str(), obj, other->getTemplate()->getName().str()));
	Real angleLimit = PI/4; // 45 degrees.
	if (collisionAngle>PI/2 || collisionAngle<-PI/2) {
		return FALSE; // we're moving away.
	}
	if (!otherMoving) angleLimit *= 0.75f;
	if (collisionAngle>angleLimit || collisionAngle<-angleLimit) {
		if (dotProduct<=0.0f) return FALSE;  // we are not moving in the same direction.
		if (otherMoving && (otherAngle>angleLimit || otherAngle<-angleLimit) ) {
			// See if we're running into each other.
			Coord3D ourDir = *obj->getUnitDirectionVector2D();
			Coord3D theirDir = *other->getUnitDirectionVector2D();
			dx += ourDir.x - theirDir.x;
			dy += ourDir.y - theirDir.y;
			if (curDSqr>dx*dx+dy*dy) {
				if (hasHigherPathPriority(aiOther)) {
					// Lowest path priority wins.
					return FALSE;
				}
			}	else {
				//DEBUG_LOG(("Moving Away From EachOther"));
				return FALSE;  // moving away, so no need for corrective action.
			}
		} else {
			return FALSE;	 // Off angle, and they're not moving, so we aren't moving into each other.
		}
	}


	if (!aiOther->isAiInDeadState())
	{
		return TRUE;
	}

	return FALSE;
}

//-------------------------------------------------------------------------------------------------
Bool AIUpdateInterface::needToRotate()
/* Returns TRUE if we need to rotate to point in our path's direction.*/
{
	if (isWaitingForPath())
		return TRUE; // new path will probably require rotation.

	if (this->getCurLocomotor() && this->getCurLocomotor()->getWanderWidthFactor()>0.0f)
		return FALSE; // wanderers don't need to rotate.

	Real deltaAngle = 0;
	if (getPath())
	{
		ClosestPointOnPathInfo info;
		CRCDEBUG_LOG(("AIUpdateInterface::needToRotate() - calling computePointOnPath() for object %d", getObject()->getID()));
		getPath()->computePointOnPath(getObject(), m_locomotorSet, *getObject()->getPosition(), info);
		deltaAngle = ThePartitionManager->getRelativeAngle2D( getObject(), &info.posOnPath );
	}

	if (fabs(deltaAngle)>PI/30)
	{
		return TRUE;
	}

	return FALSE;
}


//-------------------------------------------------------------------------------------------------
/* Returns TRUE if the physics collide should apply the force.  Normally not.
Also determines whether objects are blocked, and if so, if they are stuck.  jba.*/
Bool AIUpdateInterface::processCollision(PhysicsBehavior *physics, Object *other)
{

#ifdef DO_UNIT_TIMINGS
	return false;
#endif

	if (m_ignoreCollisionsUntil > TheGameLogic->getFrame())
		return FALSE;

	if (m_canPathThroughUnits)
		return FALSE;

	AIUpdateInterface* aiOther = other->getAI();
	if (aiOther == nullptr)
		return FALSE;

	SteeringBaseline::g_collisionCalls++; // P1-S1 baseline instrumentation

	Bool selfMoving = isMoving();
	Bool otherMoving = ( aiOther && aiOther->isMoving() );
	if (!isDoingGroundMovement()) return FALSE;
	if (!aiOther->isDoingGroundMovement()) return FALSE;
	if (selfMoving)
	{
		Bool blocked = blockedBy(other);
		if (blocked)
		{
			if (getObject()->isKindOf(KINDOF_INFANTRY))
			{
				// Panic bounces around.
				if (getCurrentStateID() == AI_PANIC)	// (S3-0) in Generals' numbers
				{
					return TRUE; // just bounce off of other humans.
				}
			}
			m_isBlocked = TRUE; // we are blocked.
			SteeringBaseline::g_blockedUnitFrames++; // P1-S1 baseline instrumentation
 			if (otherMoving && aiOther->isWaitingForPath())
			{
				return FALSE; // let them get their path;
			}

			Real maxSpeed = calculateMaxBlockedSpeed(other);
			if (maxSpeed < m_curMaxBlockedSpeed)
			{
				m_curMaxBlockedSpeed = maxSpeed;
			}

			if (!aiOther->isMovingAwayFrom(getObject())) {

				if (other->isKindOf(KINDOF_INFANTRY) && !getObject()->isKindOf(KINDOF_INFANTRY))
				{
					//Kris: Patch 1.01 -- November 5, 2003
					//Prevent busy units from being told to move out of the way!
					if( other->testStatus( OBJECT_STATUS_IS_USING_ABILITY ) || (other->getAI() && other->getAI()->isBusy()) )
					{
						return FALSE;
					}
					// (rules 4, M3 item 3: not with Red Alert 3's giving way; it is asked on the path, not by bumping)
					if (!(RA3AIUpdateInterface::fromAI(this) != nullptr && RA3AIUpdateInterface::fromAI(this)->ra3YieldOn()))
						aiOther->aiMoveAwayFromUnit(getObject(), CMD_FROM_AI);
					return FALSE;
				}
#define dont_MOVE_AROUND // It just causes more problems than it fixes. jba.
#ifdef MOVE_AROUND
				if (m_curLocomotor!= nullptr && (other->isKindOf(KINDOF_INFANTRY)==getObject()->isKindOf(KINDOF_INFANTRY))) {
					Real myMaxSpeed = m_curLocomotor->getMaxSpeedForCondition(getObject()->getBodyModule()->getDamageState());
					Locomotor *hisLoco = aiOther->getCurLocomotor();
					if (hisLoco) {
						Real hisMaxSpeed = hisLoco->getMaxSpeedForCondition(other->getBodyModule()->getDamageState());
						if (hisMaxSpeed > 0.05 && hisMaxSpeed < 0.6f*myMaxSpeed)	{
							aiOther->aiMoveAwayFromUnit(getObject(), CMD_FROM_AI);
							return FALSE;
						}
					}
				}
#endif
			}

			//DEBUG_LOG(("Blocked %s, %x, %s", getObject()->getTemplate()->getName().str(), getObject(), other->getTemplate()->getName().str()));
			if (m_blockedFrames==0) m_blockedFrames = 1;
			if (!needToRotate())
			{
				// If we are already pointing in the right direction, we may be stuck.
				if (!otherMoving)
				{
					// Intense logging jba
					// DEBUG_LOG(("Blocked&Stuck !otherMoving"));
					m_isBlockedAndStuck = TRUE;
					SteeringBaseline::g_stuckUnitFrames++; // P1-S1 baseline instrumentation
					return FALSE;
				}

				// See if other is blocked by us.
				if (aiOther->blockedBy(getObject()))
				{
					if (!aiOther->needToRotate())
					{
						// Deadlocked.
						if (!hasHigherPathPriority(aiOther))
						{
							// get out of his way.
							// (rules 4, M3 item 3: not with Red Alert 3's giving way, which is asked on the path, not by bumping)
							if (!(RA3AIUpdateInterface::fromAI(this) != nullptr && RA3AIUpdateInterface::fromAI(this)->ra3YieldOn()))
								aiMoveAwayFromUnit(aiOther->getObject(), CMD_FROM_AI);
							//m_isBlockedAndStuck = TRUE;
							// Intense logging jba.
							// DEBUG_LOG(("Blocked&Stuck other is blockedByUs, has higher priority"));
						}
					}
				}
				else
				{
					// Just wait.
				}
			}
			else
			{
				// We are rotating, so don't accumulate blocked frames.
				m_blockedFrames = 1;
			}
		}
	}
	else
	{
		if (isAiInDeadState())
		{
			// Dead infantry get pushed around by crushers.
			if (getObject()->isKindOf(KINDOF_INFANTRY) && other->canCrushOrSquish(getObject(), TEST_SQUISH_ONLY))
			{
				return TRUE;
			}
		}

		Coord3D otherPos = *other->getPosition();
		Real dx = getObject()->getPosition()->x - otherPos.x;
		Real dy = getObject()->getPosition()->y - otherPos.y;
		Real curDSqr = dx*dx+dy*dy;
		if (!otherMoving && curDSqr < PATHFIND_CELL_SIZE_F*PATHFIND_CELL_SIZE_F*0.25f)
		{
			if (this->getCurrentStateID() == AI_BUSY) {
				return false;
			}
			if (getObject()->testStatus(OBJECT_STATUS_IS_USING_ABILITY)) {
				return false;  // we are doing a special ability.  Shouldn't move at this time.  jba.
			}
			// jba intense debug
			//DEBUG_LOG(("*****Units ended up on top of each other.  Shouldn't happen."));
			if (isIdle()) {
				Coord3D safePosition = *getObject()->getPosition();

				TheAI->pathfinder()->adjustToPossibleDestination(getObject(), getLocomotorSet(), &safePosition);
				aiMoveToPosition( &safePosition, CMD_FROM_AI );
			}
			if (aiOther->isIdle()) {
				TheAI->pathfinder()->adjustToPossibleDestination(other, aiOther->getLocomotorSet(),
					&otherPos);
				aiOther->aiMoveToPosition( &otherPos, CMD_FROM_AI);
			}
		}
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/**
 * See if we can do a quick path without pathfinding.
 */
Bool AIUpdateInterface::canComputeQuickPath()
{
	/* Basically, if a unit is moving through the air, we can quick path.  jba. */
	Bool landBound = FALSE;
	// Note - if a truck happens to pop into the air and gets a move to command, it still
	// needs to pathfind.  So only skip pathfinding for airborne things that can fly... jba.
	if (!(m_locomotorSet.getValidSurfaces() & LOCOMOTORSURFACE_AIR))
  {
		landBound = TRUE;
	}

	Bool unitIsFlyingThroughTheAir = FALSE;
	if (landBound) {
		unitIsFlyingThroughTheAir = FALSE; // Land bound units never fly.
	}	else {
		if (!isDoingGroundMovement()) {
			// If it can fly, and it isn't moving on the ground, we're flying.
			unitIsFlyingThroughTheAir = TRUE;
		}
	}
	return unitIsFlyingThroughTheAir;
}

//-------------------------------------------------------------------------------------------------
/**
 * Create a quick path.  (Just places the start & end point as the path). jba.
 */
Bool AIUpdateInterface::computeQuickPath( const Coord3D *destination )
{
	// for now, quick path objects don't pathfind, generally airborne units
	// build a trivial one-node path containing destination


	// First, see if our path already goes to the destination.
	if (m_path) {
		PathNode *closeNode = nullptr;
		closeNode = m_path->getLastNode();
		if (closeNode && closeNode->getNextOptimized()==nullptr) {
			Real dxSqr = destination->x - closeNode->getPosition()->x;
			dxSqr *= dxSqr;
			Real dySqr = destination->y - closeNode->getPosition()->y;
			dySqr *= dySqr;
			Real dzSqr = destination->z - closeNode->getPosition()->z;
			dzSqr *= dzSqr;
			if (dxSqr+dySqr+dzSqr<0.25f) {
				return TRUE;
			}
		}
	}
	// destroy previous path
	destroyPath();
	if (getObject()->isKindOf(KINDOF_AIRCRAFT) && !getObject()->isKindOf(KINDOF_PROJECTILE)) {
		m_path = TheAI->pathfinder()->getAircraftPath(getObject(), destination);
	} else {
		m_path = newInstance(Path);
		m_path->prependNode( destination, LAYER_GROUND );
		Coord3D pos = *getObject()->getPosition();
		pos.z = destination->z;
		m_path->prependNode( &pos, getObject()->getLayer() );
		m_path->getFirstNode()->setNextOptimized(m_path->getFirstNode()->getNext());

		if (TheGlobalData->m_debugAI==AI_DEBUG_PATHS)
		{
			TheAI->pathfinder()->setDebugPath(m_path);
		}
	}


	// timestamp when the path was created
	m_pathTimestamp = TheGameLogic->getFrame();

	m_blockedFrames = 0;
	m_isBlockedAndStuck = FALSE;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool AIUpdateInterface::computePath( PathfindServicesInterface *pathServices, Coord3D *destination )
{
	if (!m_isBlockedAndStuck)
		destroyPath();

	if (canComputeQuickPath())
		return computeQuickPath(destination);

	m_retryPath = false;
	Region3D extent;
	TheTerrainLogic->getMaximumPathfindExtent(&extent);
	if (!extent.containsWithin(destination->asCoord2D()))
	{
		Coord3D pos = *getObject()->getPosition();
		if (!extent.containsWithin(pos.asCoord2D()))
			return computeQuickPath(destination);
	}

	if ((getCurrentStateID() == AI_FOLLOW_EXITPRODUCTION_PATH) && canPathThroughUnits())
	{
		Bool ok = computeQuickPath(destination);
		if (ok)
		{
			TheAI->pathfinder()->moveAlliesAwayFromDestination(getObject(), *destination);
			setCanPathThroughUnits(false);
			setGoalPositionClipped(destination, CMD_FROM_AI);
			return ok;
		}
	}

	Path *theNewPath = nullptr;
	TheAI->pathfinder()->setIgnoreObstacleID(getIgnoredObstacleID());
	Coord3D originalDestination = *destination;
	LocomotorSurfaceTypeMask surfaces = m_locomotorSet.getValidSurfaces();
	if (!m_isFinalGoal && TheAI->pathfinder()->isLinePassable(getObject(), surfaces,
			getObject()->getLayer(), *getObject()->getPosition(), originalDestination, false, true))
	{
		return computeQuickPath(destination);
	}

	PathfindLayerEnum destinationLayer = TheTerrainLogic->getLayerForDestination(destination);
	if (TheAI->pathfinder()->validMovementPosition(getObject()->getCrusherLevel() > 0, destinationLayer, m_locomotorSet, destination) == FALSE)
	{
		const Bool s_invalidGoalOld = GGC_LOGIC_ENV("GGC_NAVMESH_INVALIDGOAL_OLD") && GGC_LOGIC_ENV("GGC_NAVMESH_INVALIDGOAL_OLD")[0] == '1';
		if (!s_invalidGoalOld && OpenCNCRules::pathPart(OpenCNCRules::PATH_NAVQUERY) && TheNavMesh != nullptr
			&& NavMeshSystem::kindOf(getObject()) >= 0 && NavMeshSystem::layerServed(getObject()->getLayer())
			&& NavMeshSystem::layerServed(destinationLayer) && !m_isBlockedAndStuck)
		{
			Bool toNearest = FALSE;
			theNewPath = TheNavMesh->findPath(getObject(), getObject()->getPosition(), destination, &toNearest);
			theNewPath = TheAI->pathfinder()->ra3HoldPathToSurfaces(getObject(), theNewPath);
			if (theNewPath != nullptr)
			{
				theNewPath->markOptimized();
				m_retryPath = true;
			}
		}
	}
	else
	{
		const Bool s_navWaterOld = GGC_LOGIC_ENV("GGC_NAVMESH_WATER_OLD") && GGC_LOGIC_ENV("GGC_NAVMESH_WATER_OLD")[0] == '1';
		if (OpenCNCRules::pathPart(OpenCNCRules::PATH_NAVQUERY) && TheNavMesh != nullptr
			&& (s_navWaterOld ? surfaces == LOCOMOTORSURFACE_GROUND : NavMeshSystem::kindOf(getObject()) >= 0)
			&& NavMeshSystem::layerServed(getObject()->getLayer())
			&& NavMeshSystem::layerServed(destinationLayer) && !m_isBlockedAndStuck)
		{
			Bool toNearest = FALSE;
			theNewPath = TheNavMesh->findPath(getObject(), getObject()->getPosition(), destination, &toNearest);
			if (theNewPath != nullptr)
				theNewPath->markOptimized();
			if (toNearest)
				m_retryPath = true;
			const Bool s_pocketExitOld = GGC_LOGIC_ENV("GGC_NAVMESH_POCKET_EXIT_OLD") && GGC_LOGIC_ENV("GGC_NAVMESH_POCKET_EXIT_OLD")[0] == '1';
			Coord3D exitPos;
			if (theNewPath == nullptr && !s_pocketExitOld && getIgnoredObstacleID() != INVALID_ID
				&& TheNavMesh->findPocketExit(getObject(), getObject()->getPosition(), destination, &exitPos))
			{
				Path *out = pathServices->findPath(getObject(), m_locomotorSet, getObject()->getPosition(), &exitPos);
				if (out != nullptr && out->getFirstNode() != nullptr)
				{
					Bool onNearest = FALSE;
					Path *on = TheNavMesh->findPath(getObject(), &exitPos, destination, &onNearest);
					if (on != nullptr && on->getFirstNode() != nullptr)
					{
						for (PathNode *n = on->getFirstNode()->getNext(); n != nullptr; n = n->getNext())
							out->appendNode(n->getPosition(), n->getLayer());
						out->markOptimized();
						theNewPath = out;
						out = nullptr;
						if (onNearest)
							m_retryPath = true;
					}
					if (on != nullptr)
						deleteInstance(on);
				}
				if (out != nullptr)
					deleteInstance(out);
			}
		}
		if (theNewPath == nullptr)
		{
			if (m_isBlockedAndStuck)
				theNewPath = pathServices->patchPath(getObject(), m_locomotorSet, getPath(), m_isBlockedAndStuck);
			else
				theNewPath = pathServices->findPath(getObject(), m_locomotorSet, getObject()->getPosition(), destination);
		}
	}

	if (theNewPath == nullptr && m_path == nullptr)
	{
		theNewPath = pathServices->findClosestPath(getObject(), m_locomotorSet, getObject()->getPosition(),
			destination, m_isBlockedAndStuck, 0.0f, FALSE);
		m_retryPath = true;
	}
	TheAI->pathfinder()->setIgnoreObstacleID(INVALID_ID);

	if (theNewPath)
	{
		destroyPath();
		m_path = theNewPath;
		if (getCurLocomotor() && getCurLocomotor()->isUltraAccurate())
			theNewPath->updateLastNode(&originalDestination);
		setLocomotorGoalPositionOnPath();
		if (!getObject()->isKindOf(KINDOF_NO_COLLIDE))
			TheAI->pathfinder()->moveAllies(getObject(), theNewPath);
	}
	else if (m_path && m_isBlockedAndStuck)
	{
		destroyPath();
		setQueueForPathTime(LOGICFRAMES_PER_SECOND);
		Coord3D goalPos = *getObject()->getPosition();
		TheAI->pathfinder()->snapPosition(getObject(), &goalPos);
		setFinalPosition(&goalPos);
		setLocomotorGoalNone();
		m_blockedFrames = 0;
		m_isBlocked = FALSE;
		m_isBlockedAndStuck = FALSE;
	}

	m_pathTimestamp = TheGameLogic->getFrame();
	m_blockedFrames = 0;
	m_isBlockedAndStuck = FALSE;
	return m_path != nullptr;
}
//-------------------------------------------------------------------------------------------------
Bool AIUpdateInterface::computeAttackPath( PathfindServicesInterface *pathServices, const Object *victim, const Coord3D* victimPos )
{
	RA3AIUpdateInterface *const ra3 = RA3AIUpdateInterface::fromAI(this);
	//CRCDEBUG_LOG(("AIUpdateInterface::computeAttackPath() for object %d", getObject()->getID()));
	// See if it has been too soon.
	if (m_pathTimestamp >= TheGameLogic->getFrame()-2)
	{
		// jba intense debug
		//CRCDEBUG_LOG(("Info - RePathing very quickly %d, %d.", m_pathTimestamp, TheGameLogic->getFrame()));
		if (m_path && m_isBlockedAndStuck)
		{
			setIgnoreCollisionTime(2*LOGICFRAMES_PER_SECOND);
			m_blockedFrames = 0;
			m_isBlocked = FALSE;
			m_isBlockedAndStuck = FALSE;
			return TRUE;
		}
	}
	Bool landBound = FALSE;
	// Note - if a truck happens to pop into the air and gets a move to command, it still
	// needs to pathfind.  So only skip pathfinding for airborne things that can fly... jba.
	if (!(m_locomotorSet.getValidSurfaces() & LOCOMOTORSURFACE_AIR))
  {
		landBound = TRUE;
	}

	Object* source = getObject();
	if (!victim && !victimPos)
	{
		//CRCDEBUG_LOG(("AIUpdateInterface::computeAttackPath() - victim is null"));
		return FALSE;
	}

	PathfindLayerEnum victimLayer = LAYER_GROUND;
	if (victim) {
		victimLayer = victim->getLayer();
	}

	Weapon *weapon = source->getCurrentWeapon();
	if (!weapon)
	{
		DEBUG_CRASH(("no weapon in AIUpdateInterface::computeAttackPath"));
		return FALSE;
	}

	// is our weapon within attack range?
	// if so, just return TRUE with no path.
	// OpenCNC (rules 4, E253 12-14, BIRTH_RELOAD_ALL's: r27 C section 8 / 786C80, E1: a circling jet's path request skips "in range: no move"
	// (vt+592), its path the circle's below (S-E3 = SM-13 W-7)) a circling jet (ra3CirclePathOn) in the air asks no range here: a new plane
	// whose weapon still reloads over its target loops round again, as the original's 811FC0 1 -> 1 (before, this "in range" gave no path
	// and 85 failed: its attack ended). With GGC_RA3_BIRTH_RELOAD_ALL_OLD=1 (the HEAD's, the plane full and firing on its first pass): as
	// before
	const Bool ra3CircleNoRange = !landBound && RA3AIUpdateInterface::ra3CirclePathOn(source) && Weapon::ra3BirthReloadAllOn() && source->isAboveTerrain();
	if (ra3CircleNoRange)
	{
	}
	else if (victim != nullptr)
	{
		if (weapon->isWithinAttackRange(source, victim))
		{
			Bool viewBlocked = FALSE;
			if (isDoingGroundMovement() && !victim->isSignificantlyAboveTerrain())
			{
				viewBlocked = TheAI->pathfinder()->isAttackViewBlockedByObstacle(source, *source->getPosition(), victim, *victim->getPosition());
			}
			if (!viewBlocked)
			{
				destroyPath();
				//CRCDEBUG_LOG(("AIUpdateInterface::computeAttackPath() - target is in range and visible"));
				return TRUE;
			}

		}
	}
	else if (victimPos != nullptr)
	{
		if (weapon->isWithinAttackRange(source, victimPos))
		{
			Bool viewBlocked = FALSE;
			if (isDoingGroundMovement())
			{
				viewBlocked = TheAI->pathfinder()->isAttackViewBlockedByObstacle(source, *source->getPosition(), nullptr, *victimPos);
			}
			if (!viewBlocked) {
				destroyPath();
				//CRCDEBUG_LOG(("AIUpdateInterface::computeAttackPath() target pos is in range and visible"));
				return TRUE;
			}
		}
	}

	// Contact weapon
	if (weapon->isContactWeapon())
	{
		// Weapon is basically a contact weapon, like a car bomb.  The approach target logic
		// has been modified to let it approach the object, so just approach the target position.	jba.
		Coord3D tmp = *victimPos;
		destroyPath();
		if (this->getCurLocomotor())
		{
			getCurLocomotor()->setNoSlowDownAsApproachingDest(TRUE);
		}
		Bool ok = computePath(pathServices, &tmp);
		if (m_path==nullptr) return false;
		Real dx, dy;
		dx = victimPos->x - m_path->getLastNode()->getPosition()->x;
		dy = victimPos->y - m_path->getLastNode()->getPosition()->y;
		if (sqr(dx)+sqr(dy) < sqr(PATHFIND_CELL_SIZE_F*3)) {
			if (m_path)
			{
				m_path->updateLastNode(victimPos); // jam in the coordinates of the target.
			}
		}
		dx = source->getPosition()->x - m_path->getLastNode()->getPosition()->x;
		dy = source->getPosition()->y - m_path->getLastNode()->getPosition()->y;
		if (sqr(dx)+sqr(dy) < sqr(PATHFIND_CELL_SIZE_F)) {
			// Very short path - we can't get to the goal.
			destroyPath();
			return false;
		}
		//CRCDEBUG_LOG(("AIUpdateInterface::computeAttackPath() is contact weapon"));
		return ok;
	}


	Coord3D localVictimPos;
	if (victim != nullptr)
	{
		if (victim->isKindOf(KINDOF_BRIDGE))
		{
			TBridgeAttackInfo info;
			TheTerrainLogic->getBridgeAttackPoints(victim, &info);
			Real distSqr1 = ThePartitionManager->getDistanceSquared( source, &info.attackPoint1, FROM_BOUNDINGSPHERE_3D );
			Real distSqr2 = ThePartitionManager->getDistanceSquared( source, &info.attackPoint2, FROM_BOUNDINGSPHERE_3D );
			if (distSqr2<distSqr1) {
 				localVictimPos = info.attackPoint2;
			} else {
 				localVictimPos = info.attackPoint1;
			}
		}
		else
		{
			localVictimPos = *victim->getPosition();
		}
	}
	else
	{
		localVictimPos = *victimPos;
	}

	localVictimPos.z = TheTerrainLogic->getLayerHeight( localVictimPos.x, localVictimPos.y, victimLayer );

	if (getObject()->isAboveTerrain() && !landBound)
	{
		// for now, airborne objects don't pathfind
		// build a trivial one-node path containing destination

		// OpenCNC (rules 4, S-E3 = SM-13 W-7; r27 C section 8, E1: 786C80 12464-12476 / 12494-12516 / 12568-12684 /
		// 12698-12722; r34 B R34-18, E1 + E2: 7870FB-787186, 600B10) a circling jet on the winged mover (ra3CirclePathOn):
		// 1. its path not done yet (the mover's cursor short of the last segment): kept;
		// 2. no "in range: no move" (vt+592 skips it), no approach point;
		// 3. T = the target's place (localVictimPos: a bridge's attack point, z the layer's height there), S = its XY at T.z;
		// 4. trail = max(1, AttackPathTrailDistance); XY |T - S| <= 50: E = T + (cos, sin of its heading) x trail (off the
		//    map: T minus that), the path [S, E]; else E = T + unit(T - S) x k x trail, k = a logic random value in
		//    MinScale .. MaxScale (none drawn when MaxScale - MinScale <= 0: MaxScale, 600B10), the path [S, T, E] (E off the
		//    map: [S, T]). STAND-IN: the spread (object +144 bit 8, the members at AI+1300) not done;
		// 5. the curve the locomotor's (ra3NewPath, 6AD3A0 for WINGS), as every path here;
		// 6. done, 811FC0's 1 -> 1 asks again (the next run). The firing is the weapon set's (F3 stand-in 3).
		// GGC_RA3_W_ATTACKPATH_OLD=1: as below ([itself, target])
		if (RA3AIUpdateInterface::ra3CirclePathOn(source))
		{
			if (m_path != nullptr && ra3 != nullptr && ra3->m_ra3Mover != nullptr && ra3->m_ra3Mover->madeFrom(m_path))
			{
				const RA3MoverPath &mp = ra3->m_ra3Mover->getPath();
				const Int at = mp.cursor() >= 0 ? mp.cursor() : mp.head();
				if (at >= 0 && mp.node(at).next >= 0 && mp.node(at).next != mp.tail())
					return TRUE;
			}
			const Coord3D T = localVictimPos;
			Coord3D S = *source->getPosition();
			S.z = T.z;
			Real trail = m_curLocomotor != nullptr ? m_curLocomotor->getRA3AttackPathTrailDistance() : 0.0f;
			if (trail < 1.0f)
				trail = 1.0f;
			Region3D extent;
			TheTerrainLogic->getExtent(&extent);
			auto onMap = [&extent](const Coord3D &c) { return c.x >= extent.lo.x && c.x <= extent.hi.x && c.y >= extent.lo.y && c.y <= extent.hi.y; };
			const Real tx = T.x - S.x, ty = T.y - S.y;
			const Real d2 = tx * tx + ty * ty;
			Coord3D E = T;
			Bool viaT = TRUE;
			if (d2 <= 50.0f * 50.0f)
			{
				const Real h = source->getOrientation();
				E.x = T.x + Cos(h) * trail;
				E.y = T.y + Sin(h) * trail;
				if (!onMap(E))
				{
					E.x = T.x - Cos(h) * trail;
					E.y = T.y - Sin(h) * trail;
				}
				viaT = FALSE;
			}
			else
			{
				const Real lo = m_curLocomotor != nullptr ? m_curLocomotor->getRA3AttackPathTrailMinScale() : 1.0f;
				const Real hi = m_curLocomotor != nullptr ? m_curLocomotor->getRA3AttackPathTrailMaxScale() : 1.0f;
				const Real k = hi - lo > 0.0f ? GameLogicRandomValueReal(lo, hi) : hi;
				const Real d = sqrtf(d2);
				E.x = T.x + tx / d * k * trail;
				E.y = T.y + ty / d * k * trail;
				if (!onMap(E))
					E = T;
			}
			destroyPath();
			m_path = newInstance(Path);
			if (!viaT || E.x != T.x || E.y != T.y)
				m_path->prependNode( &E, LAYER_GROUND );
			if (viaT)
				m_path->prependNode( &T, LAYER_GROUND );
			m_path->prependNode( &S, LAYER_GROUND );
			for (PathNode *node = m_path->getFirstNode(); node != nullptr && node->getNext() != nullptr; node = node->getNext())
				node->setNextOptimized(node->getNext());
			if (TheGlobalData->m_debugAI==AI_DEBUG_PATHS)
				TheAI->pathfinder()->setDebugPath(m_path);
			static const Bool w7Log = getenv("GGC_RA3_W_ATTACKPATH_LOG") && getenv("GGC_RA3_W_ATTACKPATH_LOG")[0] == '1';
			if (w7Log)
				fprintf(stderr, "[w7] f%u %u %s: from %.1f %.1f via %s %.1f %.1f to %.1f %.1f (trail %.1f)\n", TheGameLogic->getFrame(),
					(unsigned)source->getID(), source->getTemplate()->getName().str(), S.x, S.y, viaT ? "T" : "-", T.x, T.y, E.x, E.y, trail);
			m_pathTimestamp = TheGameLogic->getFrame();
			m_blockedFrames = 0;
			m_isBlockedAndStuck = FALSE;
			if (getCurLocomotor())
				getCurLocomotor()->ra3NewPath(getObject(), m_path);
			return TRUE;
		}

		// OpenCNC (Red Alert 3, test10 D2; IDA round 16, 16.2.2: 82B930): an aircraft that circles for its attack (JetAIUpdate
		// CirclesForAttack: the Hammer tank's leeched drone) flies at its target itself, not at a point its weapon's range
		// short of it (test10: straight at it, heading 50 degrees, the target at 44), and fires as it passes
		// (AIAttackApproachTargetState). GGC_RA3_CIRCLES_PATH_OLD=1: at that point, as before
		const Bool circlesPathOld = GGC_LOGIC_ENV("GGC_RA3_CIRCLES_PATH_OLD") && GGC_LOGIC_ENV("GGC_RA3_CIRCLES_PATH_OLD")[0] == '1';
		const RA3JetAIUpdate *jet = RA3JetAIUpdate::fromAI(this);
		const Bool atTarget = TheGlobalData->m_ra3Only && !circlesPathOld && jet && jet->friend_ra3CirclesForAttack() &&
		                      getCurLocomotor() && getCurLocomotor()->getMinSpeed() > 0;
		if (!atTarget)
			weapon->computeApproachTarget(getObject(), victim, &localVictimPos, 0, localVictimPos);
		//DEBUG_ASSERTCRASH(weapon->isGoalPosWithinAttackRange(getObject(), &localVictimPos, victim, victimPos, nullptr),
		//	("position we just calced is not acceptable"));

		// First, see if our path already goes to the destination.
		if (m_path)
		{
			PathNode *startNode, *closeNode = nullptr;
			startNode = m_path->getFirstNode();
			closeNode = startNode->getNextOptimized();
			if (closeNode && closeNode->getNextOptimized()==nullptr) {
				Real dxSqr = localVictimPos.x - closeNode->getPosition()->x;
				dxSqr *= dxSqr;
				Real dySqr = localVictimPos.y - closeNode->getPosition()->y;
				dySqr *= dySqr;
				if (dxSqr+dySqr<0.25f)
				{
					return TRUE;
				}
			}
		}
		// destroy previous path
		destroyPath();
		m_path = newInstance(Path);
		m_path->prependNode( &localVictimPos, LAYER_GROUND );
		Coord3D pos = *getObject()->getPosition();
		pos.z = localVictimPos.z;
		m_path->prependNode( &pos, LAYER_GROUND );
		m_path->getFirstNode()->setNextOptimized(m_path->getFirstNode()->getNext());
		if (TheGlobalData->m_debugAI==AI_DEBUG_PATHS)
		{
			TheAI->pathfinder()->setDebugPath(m_path);
		}
	}
	else
	{
		// destroy previous path
		destroyPath();

		TheAI->pathfinder()->setIgnoreObstacleID( getIgnoredObstacleID() );

		// compute a ground-based path
		m_path = pathServices->findAttackPath( getObject(), m_locomotorSet, getObject()->getPosition(),
			victim, &localVictimPos, weapon);
		if (m_path) {
			Coord3D goal = *m_path->getLastNode()->getPosition();
			if (!weapon->isGoalPosWithinAttackRange(getObject(), &goal, victim, &localVictimPos)) {
				// We didn't actually find a path we can attack from. [8/14/2003]
				// If the move is a short distance, just do a find closest path to our current
				// position.  This will unstack us if we are on top of another unit. jba.
				Coord3D objPos = *getObject()->getPosition();
				goal.sub(objPos);
				if (goal.length()<3*PATHFIND_CELL_SIZE_F) {
					destroyPath();
					TheAI->pathfinder()->adjustDestination(getObject(), m_locomotorSet, &objPos);
					m_path = pathServices->findClosestPath(getObject(), m_locomotorSet, getObject()->getPosition(),
								&objPos, false, 0.2f, true );
				}
				if (m_path==nullptr) {
					return false;
				}
			}
			goal = *m_path->getLastNode()->getPosition();
			TheAI->pathfinder()->updateGoal(getObject(), &goal, TheTerrainLogic->getLayerForDestination(&goal));
			// OpenCNC (Red Alert 3, IDA round 15, 15.2.2: 82B930) the attack point behind it: with the target ahead (its
			// direction and the facing's dot product > 0) and the point chosen more than 135 degrees (3 x CB1A5C, pi/4) off
			// the facing, one whose locomotor can reverse goes there backwards (a minimum range: a V4 backing off from
			// what is too near in front). Nothing here clears it (a move done does). GGC_RA3_ATTACK_REVERSE_OLD=1: not
			const Bool attackReverseOld = GGC_LOGIC_ENV("GGC_RA3_ATTACK_REVERSE_OLD") && GGC_LOGIC_ENV("GGC_RA3_ATTACK_REVERSE_OLD")[0] == '1';
			// (rules 4, M2: not with the new mover, RA3Mover::handles)
			if (!attackReverseOld && OpenCNCRules::ruleSetOf(getObject()) == OpenCNCRules::RULESET_RA3 && m_curLocomotor &&
			    m_curLocomotor->ra3CanReverseMove() && !RA3Mover::handles(getObject(), m_curLocomotor))
			{
				const Coord3D *me = getObject()->getPosition();
				const Real fx = Cos(getObject()->getOrientation()), fy = Sin(getObject()->getOrientation());
				const Real tx = localVictimPos.x - me->x, ty = localVictimPos.y - me->y;
				const Real gx = goal.x - me->x, gy = goal.y - me->y;
				const Real gLen = sqrtf(gx * gx + gy * gy);
				if (fx * tx + fy * ty > 0.0f && gLen > 0.0f && (fx * gx + fy * gy) / gLen < -0.70710677f)
				{
					if (ra3 != nullptr) ra3->m_ra3ReverseMove = TRUE;
					// GGC_RA3_ATTACK_REVERSE_LOG=1: which and where (only printed)
					static const Bool reverseLog = getenv("GGC_RA3_ATTACK_REVERSE_LOG") && getenv("GGC_RA3_ATTACK_REVERSE_LOG")[0] == '1';
					if (reverseLog)
						fprintf(stderr, "[ra3atkrev] f%u %s %u at %.0f %.0f: backwards to %.0f %.0f (target at %.0f %.0f)\n", TheGameLogic->getFrame(),
							getObject()->getTemplate()->getName().str(), (unsigned)getObject()->getID(), me->x, me->y, goal.x, goal.y,
							localVictimPos.x, localVictimPos.y);
				}
			}
			if (m_path->getBlockedByAlly())
			{
	 			if( !getObject()->isKindOf(KINDOF_NO_COLLIDE))// If I don't collide with things, I don't need to tell them to get out of the way
					TheAI->pathfinder()->moveAllies(getObject(), m_path);
			}
		}
		TheAI->pathfinder()->setIgnoreObstacleID( INVALID_ID );
	}

	// timestamp when the path was created
	m_pathTimestamp = TheGameLogic->getFrame();

	m_blockedFrames = 0;
	m_isBlockedAndStuck = FALSE;
	//CRCDEBUG_LOG(("AIUpdateInterface::computeAttackPath() done"));
	// OpenCNC (IDA round 14, 14.4.1) Red Alert 3: a path with straight lines stops it if too sharp a step ahead
	if (m_path && getCurLocomotor())
		getCurLocomotor()->ra3NewPath(getObject(), m_path);
	if (m_path)
		return TRUE;

	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/**
 * Destroy the current path, and set it to null
 */
void AIUpdateInterface::destroyPath()
{
	// destroy previous path
	deleteInstance(m_path);
	m_path = nullptr;
	if (RA3AIUpdateInterface *ra3 = RA3AIUpdateInterface::fromAI(this)) ra3->m_ra3PathPartial = FALSE;

	m_waitingForPath = FALSE; // we no longer need it.
	//CRCDEBUG_LOG(("AIUpdateInterface::destroyPath() - m_isAttackPath = FALSE for object %d", getObject()->getID()));
	m_isAttackPath = FALSE;
	setLocomotorGoalNone();
}

//-------------------------------------------------------------------------------------------------
/**
 * This is used by the internal move to state to indicate that a move started.
 */
void AIUpdateInterface::friend_startingMove()
{
	m_movementComplete = FALSE; // we aren't finished moving.
	if (RA3AIUpdateInterface *ra3 = RA3AIUpdateInterface::fromAI(this)) ra3->m_ra3MoveEndKeep = FALSE;
	m_isMoving = TRUE;
	m_blockedFrames = 0;
	m_isBlockedAndStuck = FALSE;
}

//-------------------------------------------------------------------------------------------------
/**
 * This is used by the internal move to state to indicate that a move completed.
 */
void AIUpdateInterface::friend_endingMove()
{
	m_movementComplete = TRUE;
	if (RA3AIUpdateInterface *ra3 = RA3AIUpdateInterface::fromAI(this)) ra3->m_ra3MoveEndKeep = FALSE;
	m_isMoving = FALSE;
	// OpenCNC (rules 4, M3 commit D) 6D9320: AI+1081 and AI+324 cleared (RA3Push::onMoveEnd)
	RA3Push::onMoveEnd(getObject());
}

//-------------------------------------------------------------------------------------------------
/**
 * This is used by the jetai to set a specific path.
 */
void AIUpdateInterface::friend_setPath(Path *path)
{
	destroyPath();
	m_path = path;
}

//-------------------------------------------------------------------------------------------------
/**
 * This is used by the guard tunnel network state to set a target object.
 */
void AIUpdateInterface::friend_setGoalObject(Object *obj)
{
	Bool locked = getStateMachine()->isLocked();
	getStateMachine()->unlock();
	getStateMachine()->setGoalObject(obj);
	if (locked) {
		getStateMachine()->lock("Friend_setGlobalObject re-locking");
	}
}

//-------------------------------------------------------------------------------------------------
/** Is there a path at all that exists from us to the destination location */
//-------------------------------------------------------------------------------------------------
Bool AIUpdateInterface::isPathAvailable( const Coord3D *destination ) const
{

	// sanity
	if( destination == nullptr )
		return FALSE;

	const Coord3D *myPos = getObject()->getPosition();

	// (GZ5 B, rules 4) the contact weapon's spot by 6AF940 (STAND-IN: how the original's contact weapon finds its spot is not
	// known, a round 32 question); GGC_RA3_GZ_QUICK2_OLD=1: Generals' zones' quick path
	if( Pathfinder::ra3GZQuick2New() )
		return TheAI->pathfinder()->ra3QuickReach( "isPathAvailable", getObject(), m_locomotorSet, myPos, destination );
	return TheAI->pathfinder()->gzNotedQuick( "AIUpdateInterface::isPathAvailable", m_locomotorSet, myPos, destination );	// (GZ2)

}

//-------------------------------------------------------------------------------------------------
/** Is there a path (computed using the less accurate but quick method )
	* at all that exists from us to the destination location */
//-------------------------------------------------------------------------------------------------
Bool AIUpdateInterface::isQuickPathAvailable( const Coord3D *destination ) const
{

	// sanity
	if( destination == nullptr )
		return FALSE;

	const Coord3D *myPos = getObject()->getPosition();

#if RTS_GENERALS && RETAIL_COMPATIBLE_PATHFINDING
	return TheAI->pathfinder()->clientSafeQuickDoesPathExist(m_locomotorSet, myPos, destination);
#else
	Pathfinder::GZTag gzTag( Pathfinder::GZT_ISQUICKPATH );	// (GZ5 gzreads)
	TheAI->pathfinder()->gzNoted( "AIUpdateInterface::isQuickPathAvailable" );	// (GZ2)
	return TheAI->pathfinder()->clientSafeQuickDoesPathExistForUI(m_locomotorSet, myPos, destination);
#endif

}




//-------------------------------------------------------------------------------------------------
Bool AIUpdateInterface::isValidLocomotorPosition(const Coord3D* pos) const
{
	return TheAI->pathfinder()->validMovementPosition( getObject()->getCrusherLevel()>0, getObject()->getLayer(), m_locomotorSet, pos );
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E255 12-13, the fourth cycle's no. 5: MOVER_IMMOBILE; R51-86, r51_result_C-cont2, R51C-86-3, E2: 7DCFD0, the AI's
	move each frame (AI vt+0x3D0), 7DD01F-7DD061 after its KindOf 4 test: status 51 IMMOBILE -> 1, no move; 52 IMMOBILE_ALLOW_ROTATE (53
	PAUSING the same) -> 1 unless the locomotor's goal (AI+0x224) is 3, the angle; E274 12-18, R52-49, E2: 7DCFD0 returns 1 immediately
	leaving locomotor speed +0x38 intact with no friction slide -- E255-D1 promoted final) TRUE: doLocomotor does not move obj this frame: a Red
	Alert 3 game of rules 4 with GGC_RA3_MOVER_IMMOBILE_OLD not 1, obj with Red Alert 3's status 51, or with 52 and its goal not an angle
	(turning: m_locomotorGoalType ANGLE; GGC_RA3_MOVER_IMMOBILE_ROTATE_OLD=1: 52 not looked at). 53 PAUSING is our RA3Push's pause
	(RA3Push::beforeStep: no path step), not looked at here. GGC_RA3_MOVER_IMMOBILE_LOG=1: [moverimmobile] each frame it holds one
	(prints only) */
static Bool ra3MoverImmobileHolds(const Object *obj, Bool turning)
{
	if (!TheGlobalData->m_ra3Only || !Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_MOVER_IMMOBILE_OLD");
	if (old != nullptr && old[0] == '1')
		return FALSE;
	static const Int immobile = RA3WeaponStatuses::statusIndex("IMMOBILE");
	static const Int allowRotate = RA3WeaponStatuses::statusIndex("IMMOBILE_ALLOW_ROTATE");
	Int held = 0;
	if (immobile >= 0 && RA3WeaponStatuses::isOn(obj, immobile))
		held = 51;
	else if (!turning && allowRotate >= 0 && RA3WeaponStatuses::isOn(obj, allowRotate))
	{
		const char *rotateOld = GGC_LOGIC_ENV("GGC_RA3_MOVER_IMMOBILE_ROTATE_OLD");
		if (!(rotateOld != nullptr && rotateOld[0] == '1'))
			held = 52;
	}
	if (held == 0)
		return FALSE;
	static const Bool log = getenv("GGC_RA3_MOVER_IMMOBILE_LOG") != nullptr && getenv("GGC_RA3_MOVER_IMMOBILE_LOG")[0] == '1';
	if (log)
		fprintf(stderr, "[moverimmobile] f%u %u %s: status %d, no move this frame\n", TheGameLogic->getFrame(), (unsigned)obj->getID(),
			obj->getTemplate()->getName().str(), (int)held);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
DECLARE_PERF_TIMER(doLocomotor)
/**
 * Compute drive forces
 */
UpdateSleepTime AIUpdateInterface::doLocomotor()
{
	USE_PERF_TIMER(doLocomotor)
	RA3AIUpdateInterface *const ra3 = RA3AIUpdateInterface::fromAI(this);

	if (getObject()->isKindOf(KINDOF_IMMOBILE))
		return UPDATE_SLEEP_FOREVER;

	if (RA3LiftObjectUpdate::isCrashingAirborne(getObject()))
	{
		if (PhysicsBehavior *phys = getObject()->getPhysics())
		{
			phys->scrubVelocity2D(0.0f);
			phys->scrubVelocityZ(0.0f);
		}
		if (ra3 != nullptr && ra3->m_ra3Mover != nullptr)
			ra3->m_ra3Mover->ra3HoverStop();
		return UPDATE_SLEEP_NONE;
	}

	// OpenCNC (rules 4, E255 12-13, the fourth cycle's no. 5: MOVER_IMMOBILE; R51-86, 7DCFD0 7DD01F-7DD061, E2) Red Alert 3's status 51
	// IMMOBILE (52 IMMOBILE_ALLOW_ROTATE unless turning): no move this frame (ra3MoverImmobileHolds); the move under way is kept (86
	// holds while immobile, RA3FsmTable ra3Immobile: the original's 813800), so an Athena whose shield goes up on the move stops from the
	// next frame and drives on to its goal once the shield is down (R51C-86-4; the playtest of 12-13 item 4). STAND-IN: no step at all
	// this frame, its speed kept for the next (how far the original's physics carries a unit its mover does not step: E0, round 52).
	// GGC_RA3_MOVER_IMMOBILE_OLD=1: moved, as before. (E255 phase B, e255pk1: miner_h0, E3 ours) held with no goal (a miner unloading at a
	// refinery, 52): the h0 drop locoUpdate_maintainCurrentPosition made each frame (778800, E197 MOVER_H0_CLEAR) still made, else the
	// facing its path's first node took before the dock lasts into the next path and the miner swings out of the refinery (-69 -53 -45,
	// the original's 1922 in t35d drives straight, E3). STAND-IN: which of the original's steps drops Loc64 0x2000 while 7DCFD0 holds a
	// docked miner is E0 (E255-D8)
	// (E265 12-16, a comment; R52A-42, E2: 7DCFD0 returning 1 leaves the position as it is that frame, no slide, the locomotor's speed
	// kept: the "no step at all" above is the original's, E255-D1 final)
	if (ra3MoverImmobileHolds(getObject(), m_locomotorGoalType == ANGLE))
	{
		// OpenCNC (rules 4, E265 12-16, the fifth cycle's no. 1: H0_CLEAR_NOW; R52TA-19, r52_result_TA 8, E2 + E3: nothing clears Loc64
		// 0x2000 while a miner is docked (52); the 86 of its way out clears it at its enter, 8136B0 -> 6FAA30, before that frame's step)
		// E255-D8's drop here is not the original's: gone, RA3Mover::ra3StartMove drops it at the move's start.
		// GGC_RA3_H0_CLEAR_NOW_OLD=1: the STAND-IN above, as before
		if (m_locomotorGoalType == NONE && ra3 != nullptr && ra3->m_ra3Mover != nullptr && RA3Mover::h0ClearOn(getObject()) && !RA3Mover::h0ClearNowOn(getObject()))
			ra3->m_ra3Mover->ra3H0Drop();
		if (Pathfinder::ra3Rules4Game() &&
		    !(GGC_LOGIC_ENV("GGC_RA3_STASIS_VEL_SCRUB_OLD") && GGC_LOGIC_ENV("GGC_RA3_STASIS_VEL_SCRUB_OLD")[0] == '1') &&
		    !RA3Mover::wingSpeedCarry(getObject()))
		{
			if (PhysicsBehavior *phys = getObject()->getPhysics())
				phys->scrubVelocity2D(0.0f);
			if (ra3 != nullptr && ra3->m_ra3Mover != nullptr && getObject()->isDisabledByType(DISABLED_HELD))
				ra3->m_ra3Mover->ra3HoverStop();
		}
		return UPDATE_SLEEP_NONE;
	}

	chooseGoodLocomotorFromCurrentSet();

	// OpenCNC nav redesign P1: the moving unit takes part in the ORCA steering
	// pass (flag off: at once; the entry drops again when the path is gone).
	// (rules 4, M3 item 2: not an object with Red Alert 3's pushing, RA3Push::active: one kind of avoidance)
	if (TheSteering && m_path && getObject()->getLayer() == LAYER_GROUND && !RA3Push::active(getObject()))
		TheSteering->registerUnit(getObject());
	// (rules 4, M3) a STAND-IN, KEPT (M3 commit D2): a moving crusher on the ground asks the idle friends just ahead to
	// give way (ra3ForwardYield; 77C090 is a gate's, round 18). Round 20 A (20.4, item 7, E1) found the original's asking
	// mechanism: 694930's walk of a new path's footprint (Pathfinder::moveAlliesRA3), no crush or type test; the crush
	// notifier is unused in Red Alert 3's data. But that mechanism alone loses test11 S2's step-aside (E3: c2 steps ~42
	// aside with the tank ~35 away; without this stand-in the Hammer pushes c2, 2026-11-05): something else in the
	// original produces S2 (asked in IDA round 22). Kept by default; GGC_RA3_FOOTPRINT_YIELD_ON=1: item 7 instead (from
	// rules 3 on: RA3Push::rules3Up). test12 G's lunge is still open (20.4.1)
	if (m_path && isMoving() && getObject()->isKindOf(KINDOF_VEHICLE) && !getObject()->isKindOf(KINDOF_AIRCRAFT)
		&& isDoingGroundMovement() && ra3 != nullptr && ra3->ra3YieldOn() && (!RA3AIUpdateInterface::ra3FootprintYieldOn() || !RA3Push::rules3Up(getObject())))
		ra3->ra3ForwardYield();

	if (m_isBlocked)
	{
		++m_blockedFrames;
	}
	else
	{
		m_blockedFrames = 0;
	}

	m_isBlocked = FALSE;

	Bool blocked = m_blockedFrames > 0;
	Bool requiresConstantCalling = TRUE;	// assume the worst.

	if (m_curLocomotor)
	{
		m_curLocomotor->setPhysicsOptions(getObject());

		// OpenCNC (rules 4, E153 12-05, package 9: LC-5 / M-20; 7DCFD0: !AI+1086 || the current locomotor's +371, E1 dlayer37) the dead's
		// locomotor goes on with Red Alert 3's LocomotorWorksWhenDead too (Locomotor::ra3LocoDeadOn; GGC_RA3_LOCODEAD_OLD=1: not)
		if (isAiInDeadState() && !m_curLocomotor->getLocomotorWorksWhenDead() &&
			!(Locomotor::ra3LocoDeadOn() && m_curLocomotor->getRA3LocomotorWorksWhenDead()))
		{
			// now it's over, I'm dead, and I haven't done anything that I want,
			// or, I'm still alive, and there's nothing I want to do
		}
		else
		{
			switch (m_locomotorGoalType)
			{
				case POSITION_EXPLICIT:
					{
						// (P-D PF-07 (1); 7DD2B0, E1: STAND-IN, no case seen) under rules 4 the direct move takes 85F8C0's layer of
						// its own place each frame, no gate; GGC_RA3_UNIT_LAYER_OLD=1: not (as before)
						if (RA3BridgeBuilderBehavior::buildsBridges() && Pathfinder::ra3Rules4Game() && !Pathfinder::ra3UnitLayerOld() &&
							m_curLocomotor != nullptr && RA3Mover::handles(getObject(), m_curLocomotor))
							TheAI->pathfinder()->ra3DirectLayer(getObject());
						Real speed = m_desiredSpeed;
						Real myMaxSpeed = m_curLocomotor->getMaxSpeedForCondition(getObject()->getBodyModule()->getDamageState());
						if( speed == FAST_AS_POSSIBLE || speed > myMaxSpeed )
							speed = myMaxSpeed;
						m_curLocomotor->locoUpdate_moveTowardsPosition(getObject(),
							m_locomotorGoalData, 0.0f, speed, &blocked);
						m_doFinalPosition = FALSE;
					}
					break;

				case POSITION_ON_PATH:
					{
						// OpenCNC (rules 4, M2): Red Alert 3's mover (physics' mover part on, a first-batch locomotor:
						// RA3Mover::handles) moves it on its path: 7DCFD0's path case, then 7D7BA0 (doRA3MoverStep)
						// (S-E3 = r26 D W-2 / W-3, E1: 7DCFD0's path case -> 7D7BA0 -> 7C1C30 for Appearance WINGS too) a winged one on
						// the mover (RA3Mover::wingsOn) follows its path by the mover as well (ours counts no aircraft as "ground
						// movement", 6EFC10's question for other parts); GGC_RA3_W_PATH_OLD=1: its path by Zero Hour's flight, as
						// 11-10's W (only the hold on the mover)
						const Bool ra3WingsPath = !isDoingGroundMovement() && RA3Mover::wingsOn(getObject()) &&
							!(GGC_LOGIC_ENV("GGC_RA3_W_PATH_OLD") && GGC_LOGIC_ENV("GGC_RA3_W_PATH_OLD")[0] == '1');
						// OpenCNC (rules 4, E181 12-06, the aircraft move package; GGC_RA3_HOVER_FLY_MOVER_OLD) a HOVER flier in the air
						// (RA3Mover::hoverFlyOn) follows its path by the mover too (7DCFD0's path case -> 7D7BA0 -> 79CFA0)
						if (ra3 != nullptr && getPath() && !isDoingGroundMovement() && RA3Mover::hoverFlyOn(getObject(), m_curLocomotor))
						{
							ra3->doRA3MoverStep(blocked);
							m_doFinalPosition = FALSE;
							break;
						}
						const Bool ra3NoPhysPath = getObject()->getPhysics() == nullptr && Locomotor::ra3NoPhysicsMoverOn();
						if (ra3 != nullptr && getPath() && (isDoingGroundMovement() || ra3WingsPath || ra3NoPhysPath) && RA3Mover::handles(getObject(), m_curLocomotor))
						{
							ra3->doRA3MoverStep(blocked);
							m_doFinalPosition = FALSE;
							break;
						}
						if (!getPath())
						{
							if (m_waitingForPath)
							{
								return UPDATE_SLEEP_FOREVER;  // Can't move till we get our path.
							}
							DEBUG_LOG(("Dead %d, obj %s %x", isAiInDeadState(), getObject()->getTemplate()->getName().str(), getObject()));
#ifdef STATE_MACHINE_DEBUG
							DEBUG_LOG(("Waiting %d, state %s", m_waitingForPath, getStateMachine()->getCurrentStateName().str()));
							m_stateMachine->setDebugOutput(1);
#endif
							DEBUG_CRASH(("must have a path here (doLocomotor)"));
							break;
						}
						Coord3D goalPos;
						Real onPathDistToGoal;
						if (!isDoingGroundMovement())
						{
							// airborne locomotor.  Get the goal and distance direct to the goal, don't consider obstacles.
							onPathDistToGoal = getPath()->computeFlightDistToGoal(getObject()->getPosition(), goalPos);
						}
						else
						{
							// Compute the actual goal position along the path to move towards.  Consider
							// obstacles, and follow the intermediate path points.
							ClosestPointOnPathInfo info;
							CRCDEBUG_LOG(("AIUpdateInterface::doLocomotor() - calling computePointOnPath() for %s",
								DebugDescribeObject(getObject()).str()));
							getPath()->computePointOnPath(getObject(), m_locomotorSet, *getObject()->getPosition(), info);
							onPathDistToGoal = info.distAlongPath;
							goalPos = info.posOnPath;
							// layer is a possible bridge in the path.  Check & set the layer if applicable.
							TheAI->pathfinder()->updateLayer(getObject(), info.layer);
						}

						Real speed = m_desiredSpeed;
						Real myMaxSpeed = m_curLocomotor->getMaxSpeedForCondition(getObject()->getBodyModule()->getDamageState());
						if( speed == FAST_AS_POSSIBLE || speed > myMaxSpeed )
							speed = myMaxSpeed;

						if (blocked && speed>m_curMaxBlockedSpeed)
						{
							speed = m_curMaxBlockedSpeed;
							if (m_bumpSpeedLimit>speed) {
								m_bumpSpeedLimit = speed;
							}
							m_bumpSpeedLimit *= 0.95f;
							speed = m_bumpSpeedLimit;
						}
						else
						{
							blocked = FALSE;
							if (m_bumpSpeedLimit<FAST_AS_POSSIBLE) {
								if (m_bumpSpeedLimit<speed*0.2f) {
									m_bumpSpeedLimit = speed*0.2f;
								}
								m_bumpSpeedLimit *= 1.05f;
							}
							if (speed>m_bumpSpeedLimit) {
								speed = m_bumpSpeedLimit;
							}
						}

						// OpenCNC (B2, pathfinding bug 1): the steering's solved velocity
						// bends the goal and caps the speed; the locomotor drives as always
						if (TheSteering != nullptr && isDoingGroundMovement())
							TheSteering->steerLocomotorGoal(getObject(), goalPos, speed);

						m_curLocomotor->locoUpdate_moveTowardsPosition(getObject(), goalPos,
							onPathDistToGoal+getPathExtraDistance(), speed, &blocked);

						m_doFinalPosition = FALSE;
					}
					break;

				case ANGLE:
					{
						m_curLocomotor->locoUpdate_moveTowardsAngle(getObject(), m_locomotorGoalData.x);
						m_doFinalPosition = FALSE;
					}
					break;

				case NONE:
					{
						if (m_doFinalPosition)
						{
							Coord3D pos = *getObject()->getPosition();
							Bool onGround = !getObject()->isAboveTerrain() && getObject()->getLayer() == LAYER_GROUND;
							// OpenCNC (Red Alert 3): a ship on the sea stays at its height there, not on the sea's floor
							Real seaZ;
							if (onGround && m_curLocomotor->getSeaLevelZ(pos.x, pos.y, &seaZ))
								onGround = FALSE;
							Real dx = m_finalPosition.x - pos.x;
							Real dy = m_finalPosition.y - pos.y;
							Real dSqr = dx*dx+dy*dy;
							const Real DARN_CLOSE = 0.25f;
							if (dSqr < DARN_CLOSE)
							{
								m_doFinalPosition = FALSE;
								if (onGround)
									m_finalPosition.z = TheTerrainLogic->getGroundHeight( m_finalPosition.x, m_finalPosition.y );
								else
									m_finalPosition.z = pos.z;
								getObject()->setPosition(&m_finalPosition);
							}
							else
							{
								Real dist = sqrtf(dSqr);
								if (dist<1) dist = 1;
								pos.x += 2*PATHFIND_CELL_SIZE_F*dx/(dist*LOGICFRAMES_PER_SECOND);
								pos.y += 2*PATHFIND_CELL_SIZE_F*dy/(dist*LOGICFRAMES_PER_SECOND);
								if (onGround)
									pos.z = TheTerrainLogic->getGroundHeight( pos.x, pos.y );
								getObject()->setPosition(&pos);
							}
						}
						requiresConstantCalling = m_curLocomotor->locoUpdate_maintainCurrentPosition(getObject());
					}
					break;
			}
		}

		if (!blocked && m_blockedFrames>1)
		{
			m_blockedFrames = 1;
		}

		// OpenCNC (rules 4, LC-1) the AirborneTarget flag (and the armor flag AIRBORNE) after our movement for the frame
		// (ra3AirborneTargetStep, the same as here before): here unless rules 4 sets it before the move (update(),
		// GGC_RA3_AIRBORNE_ATH_OLD unset)
		if (!RA3AIUpdateInterface::ra3AirborneAthOn())
			RA3AIUpdateInterface::ra3AirborneTargetStep(getObject(), m_curLocomotor);

		m_curMaxBlockedSpeed = FAST_AS_POSSIBLE;
	}

	if (m_curLocomotor != nullptr &&
			m_locomotorGoalType == NONE &&
			m_doFinalPosition == FALSE &&
			m_isBlocked == FALSE &&
			requiresConstantCalling == FALSE)
	{
		return UPDATE_SLEEP_FOREVER;
	}
	else
	{
		return UPDATE_SLEEP_NONE;
	}

}

//-------------------------------------------------------------------------------------------------
/// (rules 4, S-E2b W-3d) a jet's hover after its take-off ends as its locomotor gets another goal (the original's AI+548
/// overwritten by vt+604 / +608 / +616); "none" (vt+624) does not end it (the take-off's own move ends that way)
static void ra3HoverEnds( AIUpdateInterface *ai )
{
	if ( RA3JetAIUpdate *jet = RA3JetAIUpdate::fromAI( ai ) )
		jet->ra3SetHover( FALSE, nullptr );
}

//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::setLocomotorGoalPositionOnPath()
{
	ra3HoverEnds( this );	// (S-E2b W-3d)
	m_locomotorGoalType = POSITION_ON_PATH;
	m_locomotorGoalData.zero();
}

//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::setLocomotorGoalPositionExplicit(const Coord3D& newPos)
{
	ra3HoverEnds( this );	// (S-E2b W-3d)
	m_locomotorGoalType = POSITION_EXPLICIT;
	m_locomotorGoalData = newPos;
#ifdef RTS_DEBUG
if (_isnan(m_locomotorGoalData.x) || _isnan(m_locomotorGoalData.y) || _isnan(m_locomotorGoalData.z))
{
	DEBUG_CRASH(("NAN in setLocomotorGoalPositionExplicit"));
}
#endif
}

//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::setLocomotorGoalOrientation(Real angle)
{
	ra3HoverEnds( this );	// (S-E2b W-3d)
	m_locomotorGoalType = ANGLE;
	m_locomotorGoalData.x = angle;
#ifdef RTS_DEBUG
if (_isnan(m_locomotorGoalData.x) || _isnan(m_locomotorGoalData.y) || _isnan(m_locomotorGoalData.z))
{
	DEBUG_CRASH(("NAN in setLocomotorGoalOrientation"));
}
#endif
}

//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::setLocomotorGoalNone()
{
	m_locomotorGoalType = NONE;
}

//-------------------------------------------------------------------------------------------------
/// (OpenCNC, round 26 D 26.4.2: Red Alert 3's 6EFC10 = not on an air surface, not HELD (disabled bit 3), its movement group
/// not 8; ours does not look at HELD: noted, not changed, no scenario meets it. Round 27 C 27.2.7, E1 + E2: 6EFC10 =
/// AI+528 (the current locomotor set's Surfaces bits) != AIR (8), the locomotor's Surfaces (the copy at the mover's +4
/// record's +8) without AIR, and not HELD (Object+620 bit 3))
/// OpenCNC (rules 4, E148 12-04, GOA-1 release list) the factory's HELD (a new unit's JustBuiltTime: timed, with MC JUST_BUILT, not
/// contained) is not "held" for moving: the original's units move out through it (R44A-13 / R45B-7 E3). GGC_RA3_JUSTBUILT_HELD_OLD=1:
/// as before
/// (E255 12-13, the fourth cycle's no. 5: EXIT_HELD_CLEAR; R51-88, r51_result_C-cont, E2 + E3: 7BB3F4 sets the HELD, 7B6A00 clears it at
/// 7B6FF7 in the same call, before the exit path's command) with GGC_RA3_EXIT_HELD_CLEAR_OLD unset the exit clears it in its frame
/// (QueueProductionExitUpdate::exitObjectViaDoor) and this list meets no factory HELD: kept as that switch's old way
static Bool ra3TimedHeldMoves( const Object *obj )
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_JUSTBUILT_HELD_OLD");
	return Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1') && obj->getDisabledUntil( DISABLED_HELD ) != FOREVER &&
		   obj->getContainedBy() == nullptr && obj->getDrawable() != nullptr &&
		   obj->getDrawable()->getModelConditionFlags().test( MODELCONDITION_JUST_BUILT );
}

Bool AIUpdateInterface::isDoingGroundMovement() const
{

  if (getObject()->isDisabledByType( DISABLED_UNMANNED ) &&
   getObject()->isKindOf( KINDOF_PRODUCED_AT_HELIPAD ) )
  {
    return TRUE; // an unmanned helicopter gets grounded, eventually.
  }

	if (m_locomotorSet.getValidSurfaces() == LOCOMOTORSURFACE_AIR)
	{
		return FALSE;  // air only loco.
	}

	if (m_curLocomotor == nullptr)
	{
		return FALSE;	// No loco, so we aren't moving.
	}

	// Cur loco is air, so not ground.
	if (m_curLocomotor->getLegalSurfaces() & LOCOMOTORSURFACE_AIR)
	{
		return FALSE;
	}

	// We are held, so not moving on ground.
	if( getObject()->isDisabledByType( DISABLED_HELD ) && !ra3TimedHeldMoves( getObject() ) )	// (rules 4, E148 12-04, GOA-1)
	{
		return FALSE;
	}

	// if we're airborne and "allowed to fall", we are probably deliberately in midair
	// due to rappel or accident...
	const PhysicsBehavior* physics = getObject()->getPhysics();
	if (getObject()->isAboveTerrain() && physics != nullptr && physics->getAllowToFall())
	{
		return FALSE;
	}

	// After all exceptions, we must be doing ground movement.
	//DEBUG_ASSERTLOG(getObject()->isSignificantlyAboveTerrain(), ("Object %s is significantly airborne but also doing ground movement. What?",getObject()->getTemplate()->getName().str()));
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** Some aircraft (comanche in particular, which hover) shouldn't stack destinations.
Others, like missles, should stack destinations.  AdjustDestination in pathfinder unstacks
destinations, and this routine identifies non-ground units that should unstack. */

Bool AIUpdateInterface::isAircraftThatAdjustsDestination() const
{
	if (m_curLocomotor == nullptr)
	{
		return FALSE;	// No loco, so we aren't moving.
	}

	if (m_curLocomotor->getAppearance() == LOCO_HOVER)
	{
		return TRUE;	// Hover adjusts.
	}
	if (m_curLocomotor->getAppearance() == LOCO_WINGS)
	{
		return TRUE; // wings adjusts.
	}
	if (m_curLocomotor->getAppearance() == LOCO_THRUST)
	{
		return FALSE; // thrust doesn't adjust.
	}

	return FALSE;
}

//-------------------------------------------------------------------------------------------------
Bool AIUpdateInterface::getTreatAsAircraftForLocoDistToGoal() const
{
	Bool treatAsAircraft = !isDoingGroundMovement();
	if (getPathExtraDistance() > PATHFIND_CLOSE_ENOUGH)
	{
		// We are following a waypoint or other multiple point path, so use the "easy" success criteria.
		treatAsAircraft = TRUE;
	}
	if (m_curLocomotor && m_curLocomotor->getAppearance() == LOCO_HOVER)
	{
		// Hovercrafts are very sloppy.  So use aircraft tests for distance to goal.  jba.
		treatAsAircraft = TRUE;
	}
	return treatAsAircraft;
}

//-------------------------------------------------------------------------------------------------
Real AIUpdateInterface::getLocomotorDistanceToGoal()
{
	switch (m_locomotorGoalType)
	{
		case POSITION_EXPLICIT:
			DEBUG_CRASH(("not yet implemented"));
			return 0.0f;

		case POSITION_ON_PATH:
			if (!getPath())
			{
				DEBUG_CRASH(("must have a path here (getLocomotorDistanceToGoal)"));
				return 0.0f;
			}
			else if (!m_curLocomotor)
			{
				//DEBUG_LOG(("no locomotor here, so no dist. (this is ok.)"));
				return 0.0f;
			}
			else if( m_curLocomotor->isCloseEnoughDist3D() || getObject()->isKindOf(KINDOF_PROJECTILE))
			{
				const Object *me = getObject();
				const Coord3D *dest = getGoalPosition();
				if (m_path->getLastNode()) {
					dest = m_path->getLastNode()->getPosition();
				}
				Real distance = ThePartitionManager->getDistanceSquared( me, dest, FROM_CENTER_3D );
				return sqrt( distance );// Other paths return dots of normalized vectors, so one sqrt ain't so bad
			}
			else
			{
				Coord3D goalPos;
				Bool treatAsAircraft = getTreatAsAircraftForLocoDistToGoal();
				Real dist;
				if (treatAsAircraft)
				{
					// airborne locomotor.  Get the goal and distance direct to the goal, don't consider obstacles.
					dist =  getPath()->computeFlightDistToGoal(getObject()->getPosition(), goalPos);
				}	else {
					// Ground based locomotor.
					ClosestPointOnPathInfo info;
					CRCDEBUG_LOG(("AIUpdateInterface::getLocomotorDistanceToGoal() - calling computePointOnPath() for object %d", getObject()->getID()));
					getPath()->computePointOnPath(getObject(), m_locomotorSet, *getObject()->getPosition(), info);
					goalPos = info.posOnPath;
					dist = info.distAlongPath;
				}
				if (m_path->getLastNode()) {
					goalPos = *m_path->getLastNode()->getPosition();
				}
				// We are trying to get to goal.  So,
				// If the actual distance is farther, then use the actual distance so we get there.
				Real dx = goalPos.x - getObject()->getPosition()->x;
				Real dy = goalPos.y - getObject()->getPosition()->y;
				Real distSqr = dx*dx + dy*dy;

				if (treatAsAircraft)
				{
					if (sqr(dist) > distSqr)
					{
						return sqrt(distSqr);
					}
					else
					{
						return dist;
					}
				}

				if (dist<PATHFIND_CELL_SIZE_F || sqr(dist) < distSqr)
					return sqrtf(distSqr);
				else
					return dist;

			}

		case ANGLE:
		case NONE:
			// If it isn't a positional goal, we are there already.
			return 0.0f;
	}

	return 0.0f;
}


/**
 * Catch up with the rest of the team.
 */
void AIUpdateInterface::joinTeam()
{
	// the dead don't listen very well
	if (isAiInDeadState())
		return;

	if (getObject()->isMobile() == FALSE)
		return;

	chooseLocomotorSet(LOCOMOTORSET_NORMAL);
	getStateMachine()->clear();
	getStateMachine()->setGoalWaypoint(nullptr);
	Object *obj = getObject();
	Object *other = nullptr;
	Team *team = obj->getTeam();
	for (DLINK_ITERATOR<Object> iter = team->iterate_TeamMemberList(); !iter.done(); iter.advance())
	{
		Object *anObj = iter.cur();
		if (!anObj)
		{
			continue;
		}
		if (obj == anObj)
		{
			// it's us.
			continue;
		}
		else if (anObj->getAI())
		{
			if( !anObj->isDisabledByType( DISABLED_HELD ) )
			{
				other = anObj;
				break;
			}
		}
	}
	if (other) {
		AIUpdateInterface* ai = other->getAI();
		if (ai->isIdle()) {
			aiMoveToPosition(other->getPosition(), CMD_FROM_AI);
			return;
		}
		if (ai->getGoalObject()) {
			getStateMachine()->setGoalObject(ai->getGoalObject());
		} else {
			getStateMachine()->setGoalPosition(ai->getGoalPosition());
		}
		StateID	state = getCurrentStateID();
		setLastCommandSource( CMD_FROM_AI );
		// Match the state.
		getStateMachine()->setState( state );
	}

}

//-------------------------------------------------------------------------------------------------
Bool AIUpdateInterface::isAllowedToRespondToAiCommands(const AICommandParms* parms) const
{
	// the dead don't listen very well
	// (unless they are seeking to feed on the brains of the living)
	// [urrr, need brains]
	if (getObject()->isEffectivelyDead())
		return FALSE;

	// We're catching the sleep mood here. AI Units that are asleep actually ignore all commands.
	// (See the AI Mood matrix for more info)
	UnsignedInt moodParms = getMoodMatrixValue();
	if ((moodParms & MM_Controller_AI) && (moodParms & MM_Mood_Sleep) && (parms->m_cmd != AICMD_MOVE_TO_POSITION_EVEN_IF_SLEEPING))
		return FALSE;

  const AIUpdateModuleData *data = getAIUpdateModuleData();

  Bool forbidden = data->m_forbidPlayerCommands;

  if ( parms->m_cmdSource == CMD_FROM_PLAYER && forbidden )
    return FALSE;
  // THIS IS JUST FOR THE SPECTREGUNSHIP FOR NOW...
  // IT LOCKS OUT USER INPUT,
  // ALLOWING ONLY THE SPECTREUPDATE TO COMMAND IT VIA CMD_FROM_AI
  // AUTHOR, LORENZEN... 5/15/03


	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::aiDoCommand(const AICommandParms* parms)
{
	if (parms->m_cmdSource == CMD_FROM_AI)
		PerfStats::count(PerfStats::CNT_AI_COMMANDS);
	if (!isAllowedToRespondToAiCommands(parms))
		return;

#ifdef ALLOW_SURRENDER
	// surrendered items have very limited options, and only via AI cmds
	if (isSurrendered())
	{
		if (parms->m_cmdSource != CMD_FROM_AI)
			return;

		switch (parms->m_cmd)
		{
			case AICMD_MOVE_TO_POSITION:
			case AICMD_MOVE_TO_OBJECT:
			case AICMD_IDLE:
			case AICMD_ENTER:
			case AICMD_EXIT:
				break;

			default:
				DEBUG_LOG(("ignoring ai cmd due to surrender condition"));
				return;
		}
	}
#endif


	switch (parms->m_cmd)
	{
		case AICMD_MOVE_TO_POSITION:
		case AICMD_MOVE_TO_POSITION_EVEN_IF_SLEEPING:
			privateMoveToPosition(&parms->m_pos, parms->m_cmdSource);
			break;
		case AICMD_MOVE_TO_OBJECT:
			privateMoveToObject(parms->m_obj, parms->m_cmdSource);
			break;
		case AICMD_TIGHTEN_TO_POSITION:
			privateTightenToPosition(&parms->m_pos, parms->m_cmdSource);
			break;
		case AICMD_MOVE_TO_POSITION_AND_EVACUATE:
			privateMoveToAndEvacuate(&parms->m_pos, parms->m_cmdSource);
			break;
		case AICMD_MOVE_TO_POSITION_AND_EVACUATE_AND_EXIT:
			privateMoveToAndEvacuateAndExit(&parms->m_pos, parms->m_cmdSource);
			break;
		case AICMD_IDLE:
			// OpenCNC (rules 4, E236 12-12, the third cycle's L5 9-5 STRAFE_NOIDLE: R50-18 = R50D-36; 721AD0, E2) an object whose
			// StrafeAreaUpdate has CANNOT_IDLE (the Final Squadron's planes) does not take "stop" from anyone: not done
			// (RA3StrafeAreaUpdate::ra3IgnoresIdle). GGC_RA3_STRAFE_NOIDLE_OLD=1: done, as before
			// (E251 12-14: R51-59 = R51E-95, E2: every command 5 is 54B0A0's or 7AF220's and goes 787500 -> the AI's vt+140 = 721AD0, the gate:
			// ours here covers them all; no longer a STAND-IN)
			privateIdle(parms->m_cmdSource);
			break;
		case AICMD_FOLLOW_WAYPOINT_PATH:
			privateFollowWaypointPath(parms->m_waypoint, parms->m_cmdSource);
			break;
		case AICMD_FOLLOW_WAYPOINT_PATH_AS_TEAM:
			privateFollowWaypointPathAsTeam(parms->m_waypoint, parms->m_cmdSource);
			break;
		case AICMD_FOLLOW_WAYPOINT_PATH_EXACT:
			privateFollowWaypointPathExact(parms->m_waypoint, parms->m_cmdSource);
			break;
		case AICMD_FOLLOW_WAYPOINT_PATH_AS_TEAM_EXACT:
			privateFollowWaypointPathAsTeamExact(parms->m_waypoint, parms->m_cmdSource);
			break;
		case AICMD_FOLLOW_PATH:
		{
			std::vector<Coord3D> coords = parms->m_coords;
			privateFollowPath(&coords, parms->m_obj, parms->m_cmdSource, FALSE);
			break;
		}
		case AICMD_FOLLOW_PATH_APPEND:
			privateFollowPathAppend(&parms->m_pos, parms->m_cmdSource);
			break;
		case AICMD_FOLLOW_EXITPRODUCTION_PATH:
		{
			std::vector<Coord3D> coords = parms->m_coords;
			privateFollowPath(&coords, parms->m_obj, parms->m_cmdSource, TRUE);
			break;
		}
		case AICMD_ATTACK_OBJECT:
			privateAttackObject(parms->m_obj, parms->m_intValue, parms->m_cmdSource);
			break;
		case AICMD_FORCE_ATTACK_OBJECT:
			privateForceAttackObject(parms->m_obj, parms->m_intValue, parms->m_cmdSource);
			break;
		case AICMD_GUARD_RETALIATE:
			privateGuardRetaliate( parms->m_obj, &parms->m_pos, parms->m_intValue, parms->m_cmdSource );
			break;
		case AICMD_ATTACK_TEAM:
			privateAttackTeam(parms->m_team, parms->m_intValue, parms->m_cmdSource);
			break;
		case AICMD_ATTACK_POSITION:
			privateAttackPosition(&parms->m_pos, parms->m_intValue, parms->m_cmdSource);
			break;
		case AICMD_ATTACKMOVE_TO_POSITION:
			privateAttackMoveToPosition(&parms->m_pos, parms->m_intValue, parms->m_cmdSource);
			break;
		case AICMD_ATTACKFOLLOW_WAYPOINT_PATH:
			privateAttackFollowWaypointPath(parms->m_waypoint, parms->m_intValue, FALSE, parms->m_cmdSource);
			break;
		case AICMD_ATTACKFOLLOW_WAYPOINT_PATH_AS_TEAM:
			privateAttackFollowWaypointPath(parms->m_waypoint, parms->m_intValue, TRUE, parms->m_cmdSource);
			break;
		case AICMD_HUNT:
			privateHunt(parms->m_cmdSource);
			break;
		case AICMD_ATTACK_AREA:
			privateAttackArea(parms->m_polygon, parms->m_cmdSource);
			break;
		case AICMD_REPAIR:
			privateRepair(parms->m_obj, parms->m_cmdSource);
			break;
#ifdef ALLOW_SURRENDER
		case AICMD_PICK_UP_PRISONER:
			privatePickUpPrisoner( parms->m_obj, parms->m_cmdSource );
			break;
		case AICMD_RETURN_PRISONERS:
			privateReturnPrisoners( parms->m_obj, parms->m_cmdSource );
			break;
#endif
		case AICMD_RESUME_CONSTRUCTION:
			privateResumeConstruction(parms->m_obj, parms->m_cmdSource);
			break;
		case AICMD_GET_HEALED:
			privateGetHealed(parms->m_obj, parms->m_cmdSource);
			break;
		case AICMD_GET_REPAIRED:
			privateGetRepaired(parms->m_obj, parms->m_cmdSource);
			break;
		case AICMD_ENTER://///////////////////////////////////////////////////////////////
			privateEnter(parms->m_obj, parms->m_cmdSource);
			break;
		case AICMD_DOCK:
			privateDock(parms->m_obj, parms->m_cmdSource);
			break;
		case AICMD_EXIT:////////////////////////////////////////////////////////////////////
			privateExit(parms->m_obj, parms->m_cmdSource);
			break;
		case AICMD_EXIT_INSTANTLY://///////////////////////////////////////////////////////
			privateExitInstantly( parms->m_obj, parms->m_cmdSource );
			break;
		case AICMD_EVACUATE://///////////////////////////////////////////////////////////
			privateEvacuate(parms->m_intValue, parms->m_cmdSource);
			break;
		case AICMD_EVACUATE_INSTANTLY:////////////////////////////////////////////////////
			privateEvacuateInstantly( parms->m_intValue, parms->m_cmdSource );
			break;
		case AICMD_EXECUTE_RAILED_TRANSPORT:
			privateExecuteRailedTransport( parms->m_cmdSource );
			break;
		case AICMD_GO_PRONE:
			privateGoProne(&parms->m_damage, parms->m_cmdSource);
			break;
		case AICMD_GUARD_POSITION:
		{
			//Kris: Aug 18, 2003 -- If you were retaliating and ordered to enter guard mode,
			//the state needs to be cleared before doing so or else we leave the state too
			//late and clear data AFTER we go into the new guard mode causing units to
			//move to zero (bottom left corner).
			AIStateMachine *state = getStateMachine();
			if( state && state->aiStateTypeOf( state->getCurrentStateID() ) == AI_GUARD_RETALIATE )	// (S3-0) in Generals' numbers
			{
				state->clear();
			}

			privateGuardPosition(&parms->m_pos, (GuardMode)parms->m_intValue, parms->m_cmdSource);
			break;
		}
		case AICMD_GUARD_OBJECT:
		{
			//Kris: Aug 18, 2003 -- If you were retaliating and ordered to enter guard mode,
			//the state needs to be cleared before doing so or else we leave the state too
			//late and clear data AFTER we go into the new guard mode causing units to
			//move to zero (bottom left corner).
			AIStateMachine *state = getStateMachine();
			if( state && state->aiStateTypeOf( state->getCurrentStateID() ) == AI_GUARD_RETALIATE )	// (S3-0) in Generals' numbers
			{
				state->clear();
			}

			privateGuardObject(parms->m_obj, (GuardMode)parms->m_intValue, parms->m_cmdSource);
			break;
		}
		case AICMD_GUARD_TUNNEL_NETWORK:
		{
			//Kris: Aug 18, 2003 -- If you were retaliating and ordered to enter guard mode,
			//the state needs to be cleared before doing so or else we leave the state too
			//late and clear data AFTER we go into the new guard mode causing units to
			//move to zero (bottom left corner).
			AIStateMachine *state = getStateMachine();
			if( state && state->aiStateTypeOf( state->getCurrentStateID() ) == AI_GUARD_RETALIATE )	// (S3-0) in Generals' numbers
			{
				state->clear();
			}

			privateGuardTunnelNetwork((GuardMode)parms->m_intValue, parms->m_cmdSource);
			break;
		}
		case AICMD_GUARD_AREA:
		{
			//Kris: Aug 18, 2003 -- If you were retaliating and ordered to enter guard mode,
			//the state needs to be cleared before doing so or else we leave the state too
			//late and clear data AFTER we go into the new guard mode causing units to
			//move to zero (bottom left corner).
			AIStateMachine *state = getStateMachine();
			if( state && state->aiStateTypeOf( state->getCurrentStateID() ) == AI_GUARD_RETALIATE )	// (S3-0) in Generals' numbers
			{
				state->clear();
			}

			privateGuardArea(parms->m_polygon, (GuardMode)parms->m_intValue, parms->m_cmdSource);
			break;
		}
		case AICMD_HACK_INTERNET:
			privateHackInternet( parms->m_cmdSource );
			break;
		case AICMD_FACE_OBJECT:
			privateFaceObject( parms->m_obj, parms->m_cmdSource );
			break;
		case AICMD_FACE_POSITION:
			privateFacePosition( &parms->m_pos, parms->m_cmdSource );
			break;
		case AICMD_RAPPEL_INTO:
			privateRappelInto( parms->m_obj, parms->m_pos, parms->m_cmdSource );
			break;
		case AICMD_COMBATDROP:
			privateCombatDrop( parms->m_obj, parms->m_pos, parms->m_cmdSource );
			break;
		case AICMD_COMMANDBUTTON:
			privateCommandButton( parms->m_commandButton, parms->m_cmdSource );
			break;
		case AICMD_COMMANDBUTTON_OBJ:
			privateCommandButtonObject( parms->m_commandButton, parms->m_obj, parms->m_cmdSource );
			break;
		case AICMD_COMMANDBUTTON_POS:
			privateCommandButtonPosition( parms->m_commandButton, &parms->m_pos, parms->m_cmdSource );
			break;
		case AICMD_WANDER:
			privateWander( parms->m_waypoint, parms->m_cmdSource );
			break;
		case AICMD_WANDER_IN_PLACE:
			privateWanderInPlace(parms->m_cmdSource);
			break;
		case AICMD_PANIC:
			privatePanic( parms->m_waypoint, parms->m_cmdSource );
			break;
		case AICMD_BUSY:
			privateBusy( parms->m_cmdSource );
			break;
		case AICMD_MOVE_AWAY_FROM_UNIT:
			privateMoveAwayFromUnit( parms->m_obj, parms->m_cmdSource );
			break;
		default:
			DEBUG_CRASH(("unhandled AI command!"));
			break;
	}
}


//-------------------------------------------------------------------------------------------------
// AI Command Interface implementation for AIUpdateInterface
//

/**
 * Move to given position(s)
 */
void AIUpdateInterface::privateMoveToPosition( const Coord3D *pos, CommandSourceType cmdSource )
{
	if (getObject()->isMobile() == FALSE)
		return;

	//Resetting the locomotor here was initially added for scripting purposes. It has been moved
	//to the responsibility of the script to reset the locomotor before moving. This is needed because
	//other systems (like the battle drone) change the locomotor based on what it's trying to do, and
	//doesn't want to get reset when ordered to move.
	//chooseLocomotorSet(LOCOMOTORSET_NORMAL);

	// OpenCNC (Red Alert 3, 2026-11-04): the skirmish AI player's move (RA3Orders, ORIGIN_AI_PLAYER: a team gathering,
	// retreating home, guarding) is an order, as a player's or a script's: before, it came here as CMD_FROM_AI and, the
	// unit being busy, was taken for a state's own move: a temporary move for 20 seconds, after which the unit went back
	// to its old order (aitransport on Secret Shrine: the conscripts retreating home turned back to their attack-move at
	// bridge 7, 20 s after the retreat, and went to and fro). Original (IDA round 20 A, 20.13.1): 883210 sends 501 + 532;
	// 4F23E0 handles 532 / 533 / 534 / 566 / 568 the same for every player through the player's order manager; no timer
	// (E1). The team senders 896980 / 8BC2C0 are E2 (their bodies not exported: whether they give or call off orders of
	// their own is round 21's). (Until round 20 a stand-in, our inference from that bounce.) Red Alert 3's rule set only.
	// GGC_RA3_AI_MOVE_TEMP_OLD=1: as before
	const Bool s_aiMoveTempOld = GGC_LOGIC_ENV("GGC_RA3_AI_MOVE_TEMP_OLD") && GGC_LOGIC_ENV("GGC_RA3_AI_MOVE_TEMP_OLD")[0] == '1';
	const Bool aiPlayerOrder = !s_aiMoveTempOld && RA3Orders::givingAIPlayerOrder()
		&& OpenCNCRules::ruleSetOf(getObject()) == OpenCNCRules::RULESET_RA3;
	// (rules 4, e21_amove; the coordinator 11-14) a unit's ability sending it into its range (RA3SpecialAbilityUpdate's
	// "into range first": RA3Orders::aiAbilityApproach) is an order too, not a state's own move. A unit just out of its
	// factory (7 AIFollowExitProductionPathState) went on the 20 s temporary move, then 7 took it back to the exit path's
	// end, and the ability, which sends its move again only to a unit not moving, never did: a nanocore 512 from its place
	// to the game's end, the AI's new MCV driving back to the war factory's exit until it gave up (e20a). STAND-IN: what
	// command the original's ability (73F6E0) moves the unit with is not known (round 32). (c50, the coordinator 11-15) new by
	// default: old at first (with it ai2 forked and its third refinery was bombed, line 13), the other half of that was the AI's
	// miners left idle after a dodge (RA3AIPlayer::updateHarvesters, c50); both new, ai2 passes (e23e). GGC_RA3_ABILITY_MOVE_OLD=1,
	// or not rules 4: as before
	const char *abilityMoveOld = GGC_LOGIC_ENV("GGC_RA3_ABILITY_MOVE_OLD");
	const Bool abilityOrder = !(abilityMoveOld != nullptr && abilityMoveOld[0] == '1') && RA3Orders::givingAbilityApproach()
		&& (OpenCNCRules::has(OpenCNCRules::FEATURE_NEW_PHYSICS) || OpenCNCRules::has(OpenCNCRules::FEATURE_RA3_STATE_MACHINE));
	const char *droneIdleOld = GGC_LOGIC_ENV("GGC_RA3_DRONE_DETACH_IDLE_OLD");
	const Bool droneModuleOrder = !(droneIdleOld != nullptr && droneIdleOld[0] == '1') && RA3Orders::givingAttachOrSlaveOrder()
		&& TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game();
	if (!isIdle() && cmdSource == CMD_FROM_AI && !aiPlayerOrder && !abilityOrder && !droneModuleOrder) {
		// This is an internally generated move to, and we are in a non-idle state. [8/19/2003]
		// Our state could be the source of this command, so
		// Move for 20 seconds [8/19/2003]
		// Things like attack state don't take kindly to being booted out unceremoniously. jba. [8/19/2003]
		setGoalPositionClipped(pos, cmdSource);
		m_blockedFrames = 0;
		m_isBlocked = FALSE;
		m_isBlockedAndStuck = FALSE;
		getStateMachine()->setTemporaryState(AI_MOVE_TO, LOGICFRAMES_PER_SECOND * 20);
	} else {
		// Normal user or script command, just do it. [8/19/2003]
		getStateMachine()->clear();
		setGoalPositionClipped(pos, cmdSource);
		m_blockedFrames = 0;
		m_isBlocked = FALSE;
		m_isBlockedAndStuck = FALSE;
		setLastCommandSource( cmdSource );
		getStateMachine()->setState( AI_MOVE_TO );
	}

}

//-------------------------------------------------------------------------------------------------
/**
 * Move to given object
 */
void AIUpdateInterface::privateMoveToObject( Object *obj, CommandSourceType cmdSource )
{
	// the dead don't listen very well
	if (m_isAiDead)
		return;

	if (getObject()->isMobile() == FALSE)
		return;

	//Resetting the locomotor here was initially added for scripting purposes. It has been moved
	//to the responsibility of the script to reset the locomotor before moving. This is needed because
	//other systems (like the battle drone) change the locomotor based on what it's trying to do, and
	//doesn't want to get reset when ordered to move.
	//chooseLocomotorSet(LOCOMOTORSET_NORMAL);

	getStateMachine()->clear();
	getStateMachine()->setGoalObject( obj );
	m_blockedFrames = 0;
	m_isBlocked = FALSE;
	m_isBlockedAndStuck = FALSE;
	setLastCommandSource( cmdSource );
	getStateMachine()->setState( AI_MOVE_TO );

}

//----------------------------------------------------------------------------------------
// Face a specified object -- succeed when facing
//----------------------------------------------------------------------------------------
void AIUpdateInterface::privateFaceObject( Object *obj, CommandSourceType cmdSource )
{
	if( !getObject()->isMobile() )
	{
		return;
	}

	//Resetting the locomotor here was initially added for scripting purposes. It has been moved
	//to the responsibility of the script to reset the locomotor before moving. This is needed because
	//other systems (like the battle drone) change the locomotor based on what it's trying to do, and
	//doesn't want to get reset when ordered to move.
	//chooseLocomotorSet(LOCOMOTORSET_NORMAL);

	getStateMachine()->clear();
	getStateMachine()->setGoalObject( obj );
	m_blockedFrames = 0;
	m_isBlocked = FALSE;
	m_isBlockedAndStuck = FALSE;
	setLastCommandSource( cmdSource );
	getStateMachine()->setState( AI_FACE_OBJECT );
}

//----------------------------------------------------------------------------------------
// Face a specified position -- succeed when facing
//----------------------------------------------------------------------------------------
void AIUpdateInterface::privateFacePosition( const Coord3D *pos, CommandSourceType cmdSource )
{
	if( !getObject()->isMobile() )
	{
		return;
	}

	//Resetting the locomotor here was initially added for scripting purposes. It has been moved
	//to the responsibility of the script to reset the locomotor before moving. This is needed because
	//other systems (like the battle drone) change the locomotor based on what it's trying to do, and
	//doesn't want to get reset when ordered to move.
	//chooseLocomotorSet(LOCOMOTORSET_NORMAL);

	getStateMachine()->clear();
	setGoalPositionClipped(pos, cmdSource);
	m_blockedFrames = 0;
	m_isBlocked = FALSE;
	m_isBlockedAndStuck = FALSE;
	setLastCommandSource( cmdSource );
	getStateMachine()->setState( AI_FACE_POSITION );
}

//----------------------------------------------------------------------------------------
// Rappel into target and devastate contents (if not empty).
// If target is null, rappel to ground.
//----------------------------------------------------------------------------------------
void AIUpdateInterface::privateRappelInto( Object *target, const Coord3D& pos, CommandSourceType cmdSource )
{

	//Resetting the locomotor here was initially added for scripting purposes. It has been moved
	//to the responsibility of the script to reset the locomotor before moving. This is needed because
	//other systems (like the battle drone) change the locomotor based on what it's trying to do, and
	//doesn't want to get reset when ordered to move.
	//chooseLocomotorSet(LOCOMOTORSET_NORMAL);

	getStateMachine()->clear();
	getStateMachine()->setGoalObject( target );
	setGoalPositionClipped(&pos, cmdSource);
	m_blockedFrames = 0;
	m_isBlocked = FALSE;
	m_isBlockedAndStuck = FALSE;
	setLastCommandSource( cmdSource );
	getStateMachine()->setState( AI_RAPPEL_INTO );
}


//----------------------------------------------------------------------------------------
/**
 * Move to given position(s)
 * If transportExits, transport returns and deletes itself.
 */
void AIUpdateInterface::privateMoveToAndEvacuate( const Coord3D *pos, CommandSourceType cmdSource )
{
	if (getObject()->isMobile() == FALSE)
		return;

	//Resetting the locomotor here was initially added for scripting purposes. It has been moved
	//to the responsibility of the script to reset the locomotor before moving. This is needed because
	//other systems (like the battle drone) change the locomotor based on what it's trying to do, and
	//doesn't want to get reset when ordered to move.
	//chooseLocomotorSet(LOCOMOTORSET_NORMAL);

	getStateMachine()->clear();
	setGoalPositionClipped(pos, cmdSource);
	m_blockedFrames = 0;
	m_isBlocked = FALSE;
	m_isBlockedAndStuck = FALSE;
	setLastCommandSource( cmdSource );

	m_stateMachine->setState( AI_MOVE_AND_EVACUATE );
}

//----------------------------------------------------------------------------------------
/**
 * Move to given position(s)
 * If transportExits, transport returns and deletes itself.
 */
void AIUpdateInterface::privateMoveToAndEvacuateAndExit( const Coord3D *pos, CommandSourceType cmdSource )
{
	if (getObject()->isMobile() == FALSE)
		return;

	//Resetting the locomotor here was initially added for scripting purposes. It has been moved
	//to the responsibility of the script to reset the locomotor before moving. This is needed because
	//other systems (like the battle drone) change the locomotor based on what it's trying to do, and
	//doesn't want to get reset when ordered to move.
	//chooseLocomotorSet(LOCOMOTORSET_NORMAL);

	getStateMachine()->clear();
	setGoalPositionClipped(pos, cmdSource);
	m_blockedFrames = 0;
	m_isBlocked = FALSE;
	m_isBlockedAndStuck = FALSE;
	setLastCommandSource( cmdSource );

	static NameKeyType key_DeliverPayloadAIUpdate = NAMEKEY("DeliverPayloadAIUpdate");
	DeliverPayloadAIUpdate *dp = (DeliverPayloadAIUpdate*)getObject()->findUpdateModule( key_DeliverPayloadAIUpdate );
	if( dp )
	{
		dp->deliverPayloadViaModuleData( pos );
	}
	else
	{
		getStateMachine()->setState( AI_MOVE_AND_EVACUATE_AND_EXIT);
	}

}

//----------------------------------------------------------------------------------------
/**
 * Enter idle state.
 */
void AIUpdateInterface::privateIdle(CommandSourceType cmdSource)
{
	if (RA3OreMinerBehavior *ra3Miner = RA3OreMinerBehavior::of(getObject()))
		ra3Miner->onPrivateIdle(cmdSource);
	if (getObject()->isKindOf(KINDOF_PROJECTILE))
		return;

	getStateMachine()->clear();
	getStateMachine()->setState( AI_IDLE );
	setLastCommandSource( cmdSource );
	// OpenCNC (Allied Playtest-17 #3, GGC_RA3_DEFENSE_STOP_CLEAR_OLD: 0x00787500 -> 0x00717480(owner, 0), E1 + E2)
	// non-AI idle/stop commands clear main victim, all turret/slot-turret object & ground targets, and FORCE_ATTACKING.
	if (TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && cmdSource != CMD_FROM_AI)
	{
		const char *stopOld = GGC_LOGIC_ENV("GGC_RA3_DEFENSE_STOP_CLEAR_OLD");
		if (!(stopOld != nullptr && stopOld[0] == '1'))
		{
			Object *me = getObject();
			setCurrentVictim(nullptr);
			for (Int t = 0; t < MAX_TURRETS; ++t)
			{
				setTurretTargetObject((WhichTurretType)t, nullptr, FALSE);
				setTurretTargetPosition((WhichTurretType)t, nullptr);
			}
			if (RA3AIUpdateInterface *ra3 = RA3AIUpdateInterface::fromAI(this))
			{
				ra3->ra3SetSlotTurretTargets(nullptr, FALSE);
				ra3->ra3SetSlotTurretTargetPositions(nullptr);
			}
			RA3WeaponStatuses::set(me, "FORCE_ATTACKING", FALSE);
			me->clearStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_IS_ATTACKING));
			me->clearRA3WeaponFiringConditions();
		}
	}

	ContainModuleInterface *contain = getObject()->getContain();
	if (contain)
	{
		const ContainedItemsList* items = contain->getContainedItemsList();
		if (items)
		{
			for (ContainedItemsList::const_iterator it = items->begin(); it != items->end(); ++it)
			{
				Object* obj = *it;
				AIUpdateInterface* ai = obj ? obj->getAI() : nullptr;
				if (ai)
					ai->aiIdle(cmdSource);
			}
		}
	}

}

//----------------------------------------------------------------------------------------
Bool AIUpdateInterface::isIdle() const
{
	const AIStateMachine *state = getStateMachine();
	if( state->aiStateTypeOf( state->getCurrentStateID() ) == AI_IDLE )	// (S3-0) in Generals' numbers
	{
		return TRUE;
	}
	return state->isInIdleState();
}

//----------------------------------------------------------------------------------------
/** OpenCNC (Red Alert 3): an object with an ATTACKING locomotor set (the submarines: they come up to the surface to
	fire) uses it while it attacks, and until its locomotor's ResubmergeDelay after its last shot; then the NORMAL set
	again. Only the chosen set is kept, so nothing new is saved. */
//----------------------------------------------------------------------------------------
UpdateSleepTime AIUpdateInterface::updateAttackingLocomotorSet()
{
	// OpenCNC (rules 4, LC-3; r42_result_C one-Q1-3, E2) GGC_RA3_ATTACKSET_AIM_OLD unset: the aim states take ATTACKING and
	// give the set back (ra3AimEnterSet / ra3AimExitSet); nothing here (ResubmergeDelay: the sea-level step's lock,
	// Locomotor::ra3ResubmergeHoldOn)
	if (RA3AIUpdateInterface::ra3AttackSetAimOn())
		return UPDATE_SLEEP_FOREVER;
	Object *obj = getObject();
	if (obj->isEffectivelyDead())
		return UPDATE_SLEEP_FOREVER;
	if (isAttacking())
	{
		if (m_curLocomotorSet != LOCOMOTORSET_ATTACKING)
			chooseLocomotorSet(LOCOMOTORSET_ATTACKING);
		return UPDATE_SLEEP_FOREVER;
	}
	if (m_curLocomotorSet != LOCOMOTORSET_ATTACKING)
		return UPDATE_SLEEP_FOREVER;
	UnsignedInt lastShot = 0;
	for (Int i = 0; i < WEAPONSLOT_COUNT; ++i)
		if (const Weapon *w = obj->getWeaponInWeaponSlot((WeaponSlotType)i))
			lastShot = max(lastShot, w->getLastShotFrame());
	const UnsignedInt until = lastShot + (m_curLocomotor ? m_curLocomotor->getResubmergeDelay() : 0);
	const UnsignedInt now = TheGameLogic->getFrame();
	if (now >= until)
	{
		chooseLocomotorSet(LOCOMOTORSET_NORMAL);
		return UPDATE_SLEEP_FOREVER;
	}
	return UPDATE_SLEEP(until - now);
}

//----------------------------------------------------------------------------------------
/** OpenCNC (Red Alert 3, R5.7): a unit's stance (Red Alert 3's StancesBehavior: RA3StancesBehavior), for every player's
	units in Red Alert 3 mode (getMoodMatrixActionAdjustment, getNextMoodTarget, AIIdleState, ActiveBody::shouldRetaliate):
	  GUARD (the default)  takes targets as far as it sees, goes after them a little way and comes back (the engine's
	                       guard-retaliate: as far as it sees from where it stood, for GuardChaseUnitsDuration)
	  AGGRESSIVE           takes targets as far as it sees and goes after them (the engine's aggressive attitude, chasing)
	  HOLD_POSITION        takes only targets in its weapons' range and never moves for them
	  HOLD_FIRE            takes no targets by itself, and does not shoot back (the engine's passive attitude)
	The attitude and the chase flag follow it (for the engine's mood matrix of computer players' units). */
//----------------------------------------------------------------------------------------
static const char *const s_unitStanceNames[AIUpdateInterface::UNIT_STANCE_COUNT] =
{
	"GUARD", "AGGRESSIVE", "HOLD_POSITION", "HOLD_FIRE"
};

Int AIUpdateInterface::unitStanceByName(const char *name)
{
	if (name)
		for (Int i = 0; i < UNIT_STANCE_COUNT; ++i)
			if (!stricmp(name, s_unitStanceNames[i]))
				return i;
	return -1;
}

const char *AIUpdateInterface::unitStanceName(Int stance)
{
	return stance >= 0 && stance < UNIT_STANCE_COUNT ? s_unitStanceNames[stance] : "";
}

Bool AIUpdateInterface::setUnitStance(const char *stance)
{
	const Int s = unitStanceByName(stance);
	if (s < 0)
		return FALSE;
	setUnitStance(s);
	return TRUE;
}

void AIUpdateInterface::setUnitStance(Int stance)
{
	if (stance < 0 || stance >= UNIT_STANCE_COUNT)
		return;
	m_unitStance = stance;
	switch (stance)
	{
		case UNIT_STANCE_AGGRESSIVE:
			setAttitude(ATTITUDE_AGGRESSIVE);
			setAllowedToChase(TRUE);
			break;
		case UNIT_STANCE_HOLD_FIRE:
			setAttitude(ATTITUDE_PASSIVE);
			setAllowedToChase(FALSE);
			break;
		default:
			setAttitude(ATTITUDE_NORMAL);
			setAllowedToChase(FALSE);
			break;
	}
}

//----------------------------------------------------------------------------------------
//----------------------------------------------------------------------------------------
Bool AIUpdateInterface::isAttacking() const
{
	return getStateMachine()->isInAttackState();
}

//----------------------------------------------------------------------------------------
//Definition of busy -- when explicitly in the busy state. Moving or attacking is not considered busy!
//----------------------------------------------------------------------------------------
Bool AIUpdateInterface::isBusy() const
{
	return getStateMachine()->isInBusyState();
}

//----------------------------------------------------------------------------------------
Bool AIUpdateInterface::isClearingMines() const
{
	// if we are attacking with an anti-mine weapon, we are clearing mines, regardless
	// of our target.

	if (!getObject()->testStatus(OBJECT_STATUS_IS_ATTACKING))
		return FALSE;

	const Weapon* weapon = getObject()->getCurrentWeapon();
	if (!weapon)
		return FALSE;

	if ((weapon->getAntiMask() & WEAPON_ANTI_MINE) == 0)
		return FALSE;

	return TRUE;
}

//----------------------------------------------------------------------------------------
/**
 * Take the shortest path towards pos in order to tighten up a formation
 */
void AIUpdateInterface::privateTightenToPosition( const Coord3D *pos, CommandSourceType cmdSource )
{
	if (getObject()->isMobile() == FALSE)
		return;
	getStateMachine()->clear();
	getStateMachine()->setGoalObject( nullptr );
	setGoalPositionClipped(pos, cmdSource);
	setLastCommandSource( cmdSource );
	getStateMachine()->setState( AI_MOVE_AND_TIGHTEN );
}
//----------------------------------------------------------------------------------------
/**
 * Is this moving out of the way of another unit.
 */
Bool AIUpdateInterface::isMovingAwayFrom(Object *obj)	 const
{
	// (rules 4, M3 item 3) giving way as Red Alert 3 does: the root state 26
	if (const RA3AIUpdateInterface *ra3 = RA3AIUpdateInterface::fromAI(this))
		if (ra3->ra3YieldOn())
			return ra3->ra3GivingWayTo(obj->getID());
	ObjectID id = obj->getID();
	if (m_stateMachine->aiStateTypeOf( m_stateMachine->getTemporaryState() ) == AI_MOVE_OUT_OF_THE_WAY) {	// (S3-0) in Generals' numbers
		if (m_moveOutOfWay1 == id) return TRUE;
		if (m_moveOutOfWay2 == id) return TRUE;
	}
	return FALSE;
}
//----------------------------------------------------------------------------------------
/**
 * Is this moving out of the way of another unit.
 */
Bool AIUpdateInterface::isMoving() const
{
	if (isIdle()) {
		return false;
	}
	if (m_locomotorGoalType != NONE) {
		return TRUE;
	}
	if (m_isMoving) {
		return TRUE;
	}
	return FALSE;
}

//----------------------------------------------------------------------------------------
/**
 * Move out of the way of another unit.
 */
void AIUpdateInterface::privateMoveAwayFromUnit( Object *unit, CommandSourceType cmdSource )
{
	// the dead don't listen very well
	if (isAiInDeadState() || (getObject()->isMobile() == FALSE) || !isAllowedToMoveAwayFromUnit())
	{
		return;
	}

	// TheSuperHacker @bugfix Mauller 26/05/2025 Fix dereferencing a nullptr when a delayed ai command refers to a deleted object.
	// This can occur when a hacker is told to move away from an object when in its hacking state and is transitioning to a movement state.
	if (!unit)
		return;

	// OpenCNC (rules 4, M3 item 3; IDA round 17, 17.1.3.2 / .3 / .7 and our check 5; test11 S2, E3): Red Alert 3's
	// receiving end (755CD0). Not when it is already giving way to this one (77C090's check, here for every sender). A
	// unit in a formation (the original's IN_FORMATION_TEMPLATE: a user formation here) refuses while idle: the asker's
	// "refused" byte (AI+1084). In a container: to the container. Else the last two askers (AI+488 / 492), awake, and the
	// root state 26 (not a temporary state): when it ends, success or failure, idle (0) and the old order gone. Its 85
	// finds the way off (ra3FindMoveAwayPath); without fsm (the physics only) the way is found here and 26 is Generals'
	// AIMoveOutOfTheWayState as a root state
	RA3AIUpdateInterface *const ra3 = RA3AIUpdateInterface::fromAI(this);
	if (ra3 != nullptr && ra3->ra3YieldOn())
	{
		const ObjectID askerId = unit->getID();
		if (ra3->ra3GivingWayTo(askerId))
			return;
		if (getObject()->getFormationID() != NO_FORMATION_ID && m_stateMachine->aiStateTypeOf(m_stateMachine->getCurrentStateID()) == AI_IDLE)
		{
			if (RA3AIUpdateInterface *unitRA3 = RA3AIUpdateInterface::of(unit))
				unitRA3->getRA3PushState().yieldRefused = TRUE;
			return;
		}
		Object *container = getObject()->getContainedBy();
		if (container != nullptr)
		{
			if (container->getAI())
				container->getAI()->aiMoveAwayFromUnit(unit, cmdSource);
			return;
		}
		m_moveOutOfWay2 = m_moveOutOfWay1;
		m_moveOutOfWay1 = askerId;
		wakeUpNow();
		static const Bool s_log = (getenv("GGC_RA3_PUSH_LOG") && getenv("GGC_RA3_PUSH_LOG")[0] == '1') ||
			(getenv("GGC_FSM_LOG") && getenv("GGC_FSM_LOG")[0] == '1');
		if (s_log)
			fprintf(stderr, "[yield] f%u %u %s: command 48 from %u %s\n", TheGameLogic->getFrame(), (unsigned)getObject()->getID(),
				getObject()->getTemplate()->getName().str(), (unsigned)askerId, unit->getTemplate()->getName().str());
		if (!SageFsm::nativeRow(getObject(), RA3States::MOVE_OUT_OF_THE_WAY) && !ra3->ra3FindMoveAwayPath())
			return;
		m_stateMachine->setState(AI_MOVE_OUT_OF_THE_WAY);
		return;
	}

	ObjectID id = unit->getID();
	if (m_stateMachine->aiStateTypeOf( m_stateMachine->getTemporaryState() ) == AI_MOVE_OUT_OF_THE_WAY) {	// (S3-0) in Generals' numbers
		if (m_moveOutOfWay1 == id) {
			if (m_isBlocked) {
				setIgnoreCollisionTime(LOGICFRAMES_PER_SECOND*2); // cheat for 2 seconds.
			}
			return;
		}
		if (m_moveOutOfWay2 == id) {
			if (m_isBlocked) {
				setIgnoreCollisionTime(LOGICFRAMES_PER_SECOND*2); // cheat for 2 seconds.
			}
			return;
		}
	}
	m_moveOutOfWay2 = m_moveOutOfWay1;
	m_moveOutOfWay1 = id;
	Object *obj2 = TheGameLogic->findObjectByID(m_moveOutOfWay2);
	Path *path2 = nullptr;
	if (obj2 && obj2->getAI()) {
		path2 = obj2->getAI()->getPath();
	}

	Path* unitPath = nullptr;
	if (unit && unit->getAI()) {
		unitPath = unit->getAI()->getPath();
	}
	if (unitPath == nullptr) return;
	Path *newPath = TheAI->pathfinder()->getMoveAwayFromPath(getObject(), unit, unitPath, obj2, path2);
	if (newPath==nullptr && !canPathThroughUnits())	{
		setCanPathThroughUnits(TRUE);
		newPath = TheAI->pathfinder()->getMoveAwayFromPath(getObject(), unit, unitPath, obj2, path2);
	}

	if (newPath) {
		destroyPath();
		m_path = newPath;
		wakeUpNow();
		m_stateMachine->setTemporaryState(AI_MOVE_OUT_OF_THE_WAY, 10*LOGICFRAMES_PER_SECOND);
		if (m_path)
		{
	 		if( !getObject()->isKindOf(KINDOF_NO_COLLIDE))// If I don't collide with things, I don't need to tell them to get out of the way
				TheAI->pathfinder()->moveAllies(getObject(), m_path);
		}
	}

}

//----------------------------------------------------------------------------------------
/**
 * Start following the path from the given point
 */
void AIUpdateInterface::privateFollowWaypointPath( const Waypoint *way, CommandSourceType cmdSource )
{
	if (getObject()->isMobile() == FALSE)
		return;

	//Resetting the locomotor here was initially added for scripting purposes. It has been moved
	//to the responsibility of the script to reset the locomotor before moving. This is needed because
	//other systems (like the battle drone) change the locomotor based on what it's trying to do, and
	//doesn't want to get reset when ordered to move.
	//chooseLocomotorSet(LOCOMOTORSET_NORMAL);

	getStateMachine()->clear();
	getStateMachine()->setGoalWaypoint( way );
	setLastCommandSource( cmdSource );
	getStateMachine()->setState( AI_FOLLOW_WAYPOINT_PATH_AS_INDIVIDUALS );
}

//----------------------------------------------------------------------------------------
/**
 * Start following the path from the given point
 */
void AIUpdateInterface::privateFollowWaypointPathExact( const Waypoint *way, CommandSourceType cmdSource )
{
	if (getObject()->isMobile() == FALSE)
		return;

	//Resetting the locomotor here was initially added for scripting purposes. It has been moved
	//to the responsibility of the script to reset the locomotor before moving. This is needed because
	//other systems (like the battle drone) change the locomotor based on what it's trying to do, and
	//doesn't want to get reset when ordered to move.
	//chooseLocomotorSet(LOCOMOTORSET_NORMAL);

	getStateMachine()->clear();
	getStateMachine()->setGoalWaypoint( way );
	setLastCommandSource( cmdSource );
	getStateMachine()->setState( AI_FOLLOW_WAYPOINT_PATH_AS_INDIVIDUALS_EXACT );
}

//----------------------------------------------------------------------------------------
/**
 * Start following the path from the given point
 */
void AIUpdateInterface::privateFollowWaypointPathAsTeam( const Waypoint *way, CommandSourceType cmdSource )
{
	if (getObject()->isMobile() == FALSE)
		return;

	//Resetting the locomotor here was initially added for scripting purposes. It has been moved
	//to the responsibility of the script to reset the locomotor before moving. This is needed because
	//other systems (like the battle drone) change the locomotor based on what it's trying to do, and
	//doesn't want to get reset when ordered to move.
	//chooseLocomotorSet(LOCOMOTORSET_NORMAL);

	getStateMachine()->clear();
	getStateMachine()->setGoalWaypoint( way );
	setLastCommandSource( cmdSource );
	getStateMachine()->setState( AI_FOLLOW_WAYPOINT_PATH_AS_TEAM );
}

//----------------------------------------------------------------------------------------
/**
 * Start following the path from the given point
 */
void AIUpdateInterface::privateFollowWaypointPathAsTeamExact( const Waypoint *way, CommandSourceType cmdSource )
{
	if (getObject()->isMobile() == FALSE)
		return;

	//Resetting the locomotor here was initially added for scripting purposes. It has been moved
	//to the responsibility of the script to reset the locomotor before moving. This is needed because
	//other systems (like the battle drone) change the locomotor based on what it's trying to do, and
	//doesn't want to get reset when ordered to move.
	//chooseLocomotorSet(LOCOMOTORSET_NORMAL);

	getStateMachine()->clear();
	getStateMachine()->setGoalWaypoint( way );
	setLastCommandSource( cmdSource );
	getStateMachine()->setState( AI_FOLLOW_WAYPOINT_PATH_AS_TEAM_EXACT );
}

//----------------------------------------------------------------------------------------
void AIUpdateInterface::privateFollowPathAppend( const Coord3D *pos, CommandSourceType cmdSource )
{
	// We're adding a dynamic waypoint!
	Bool effectivelyMoving = isMoving() || isWaitingForPath();

	if (getAIStateType() == AI_FOLLOW_PATH && getStateMachine()->getGoalPathSize() > 0 && effectivelyMoving)
	{
		//We already have a path, so simply add the point to the end of it!
		getStateMachine()->addToGoalPath(pos);
	}
	else if (effectivelyMoving)
	{
		//Our unit is moving to a point already so simply add our waypoint after that point
		//and convert it to a waypoint command!
		std::vector<Coord3D> path;
		path.push_back( *getGoalPosition() );
		path.push_back( *pos );
		privateFollowPath( &path, nullptr, cmdSource, false );
	}
	else
	{
		//Hopefully we're idle or doing something that doesn't require movement.
		std::vector<Coord3D> path;
		path.push_back( *pos );
		privateFollowPath( &path, nullptr, cmdSource, false );
	}
}

//----------------------------------------------------------------------------------------
/**
 * Follow the path defined by the given array of points
 */
void AIUpdateInterface::privateFollowPath( std::vector<Coord3D>* path, Object *ignoreObject, CommandSourceType cmdSource, Bool exitProduction )
{
	if (getObject()->isMobile() == FALSE)
		return;

	//Resetting the locomotor here was initially added for scripting purposes. It has been moved
	//to the responsibility of the script to reset the locomotor before moving. This is needed because
	//other systems (like the battle drone) change the locomotor based on what it's trying to do, and
	//doesn't want to get reset when ordered to move.
	//chooseLocomotorSet(LOCOMOTORSET_NORMAL);

	// clear current state machine
	getStateMachine()->clear();

	if (!path->empty()) {
		const Coord3D goal = (*path)[path->size()-1];
		getStateMachine()->setGoalPosition(&goal);
	}
	// set path info
	getStateMachine()->setGoalPath( path );


	// set the command source
	setLastCommandSource( cmdSource );

	ignoreObstacle(ignoreObject);

	// start us following
	getStateMachine()->setState( exitProduction ? AI_FOLLOW_EXITPRODUCTION_PATH : AI_FOLLOW_PATH );

}

//----------------------------------------------------------------------------------------
/**
 * Attack given object
 */
void AIUpdateInterface::privateAttackObject( Object *victim, Int maxShotsToFire, CommandSourceType cmdSource )
{
	//Resetting the locomotor here was initially added for scripting purposes. It has been moved
	//to the responsibility of the script to reset the locomotor before moving. This is needed because
	//other systems (like the battle drone) change the locomotor based on what it's trying to do, and
	//doesn't want to get reset when ordered to move.
	//chooseLocomotorSet(LOCOMOTORSET_NORMAL);

	if (!victim)
	{
		// Hard to kill em if they're already dead.  jba
		return;
	}

	getStateMachine()->clear();
	getStateMachine()->setGoalObject( victim );
	setLastCommandSource( cmdSource );
	getStateMachine()->setState( AI_ATTACK_OBJECT );

	// do this after setting it as the current state, as the max-shots-to-fire is reset in AttackState::onEnter()
	Weapon* weapon = getObject()->getCurrentWeapon();
	if (weapon)
		weapon->setMaxShotCount(maxShotsToFire);
}

//-----------------------------------------------------------------------------------------
void AIUpdateInterface::privateForceAttackObject( Object *victim, Int maxShotsToFire, CommandSourceType cmdSource )
{
	if (!victim) {
		return;
	}

	getStateMachine()->clear();
	getStateMachine()->setGoalObject( victim );
	setLastCommandSource( cmdSource );
	getStateMachine()->setState( AI_FORCE_ATTACK_OBJECT );

	// do this after setting it as the current state, as the max-shots-to-fire is reset in AttackState::onEnter()
	Weapon* weapon = getObject()->getCurrentWeapon();
	if (weapon)
		weapon->setMaxShotCount(maxShotsToFire);
}

//-----------------------------------------------------------------------------------------
void AIUpdateInterface::privateGuardRetaliate( Object *victim, const Coord3D *pos, Int maxShotsToFire, CommandSourceType cmdSource )
{
	if (!victim) {
		return;
	}

	getStateMachine()->clear();
	getStateMachine()->setGoalObject( victim );
	setGoalPositionClipped( pos, cmdSource );
	setLastCommandSource( cmdSource );
	getStateMachine()->setState( AI_GUARD_RETALIATE );

	// do this after setting it as the current state, as the max-shots-to-fire is reset in AttackState::onEnter()
	Weapon* weapon = getObject()->getCurrentWeapon();
	if (weapon)
		weapon->setMaxShotCount(maxShotsToFire);
}

//----------------------------------------------------------------------------------------
/**
 * Attack the given team
 */
void AIUpdateInterface::privateAttackTeam( const Team *team, Int maxShotsToFire, CommandSourceType cmdSource )
{
	//Resetting the locomotor here was initially added for scripting purposes. It has been moved
	//to the responsibility of the script to reset the locomotor before moving. This is needed because
	//other systems (like the battle drone) change the locomotor based on what it's trying to do, and
	//doesn't want to get reset when ordered to move.
	//chooseLocomotorSet(LOCOMOTORSET_NORMAL);

	getStateMachine()->clear();
	getStateMachine()->setGoalTeam( team );
	setLastCommandSource( cmdSource );
	getStateMachine()->setState( AI_ATTACK_SQUAD );

	// do this after setting it as the current state, as the max-shots-to-fire is reset in AttackState::onEnter()
	Weapon* weapon = getObject()->getCurrentWeapon();
	if (weapon)
		weapon->setMaxShotCount(maxShotsToFire);
}

//----------------------------------------------------------------------------------------
/**
 * Attack given spot
 */
void AIUpdateInterface::privateAttackPosition( const Coord3D *pos, Int maxShotsToFire, CommandSourceType cmdSource )
{
	//Resetting the locomotor here was initially added for scripting purposes. It has been moved
	//to the responsibility of the script to reset the locomotor before moving. This is needed because
	//other systems (like the battle drone) change the locomotor based on what it's trying to do, and
	//doesn't want to get reset when ordered to move.
	//chooseLocomotorSet(LOCOMOTORSET_NORMAL);

	Coord3D localPos = *pos;
	pos = nullptr;

	// ick... rather grody hack for disarming stuff. if we attack a position,
	// but have a "continue range" for the weapon, try to find a suitable object
	// to attack first.
	Weapon* weapon = getObject()->getCurrentWeapon();
	Real continueRange = weapon ? weapon->getContinueAttackRange() : 0.0f;
	if (continueRange > 0.0f)
	{
		// ick. set this bit so we can find the mine to go target, even if stealthed. (srj)
		getObject()->setStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_IGNORING_STEALTH ) );
		PartitionFilterPossibleToAttack filterAttack(ATTACK_NEW_TARGET, getObject(), cmdSource);
		PartitionFilterSameMapStatus filterMapStatus(getObject());
		PartitionFilter *filters[] = { &filterAttack, &filterMapStatus, nullptr };
		Object* victim = ThePartitionManager->getClosestObject(&localPos, continueRange, FROM_CENTER_2D, filters);
		getObject()->clearStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_IGNORING_STEALTH ) );

		if (victim)
		{
			// OpenCNC (rules 4, S-B4; r35 R35-02 (8), ai26.c 76EA80 order9 (787500 case 14 -> vt+208), E1: 572280 cmd 11 with
			// the attack's shots and source, b = 1: through 787500) through the repeated-command filter. STAND-IN: the
			// original's last-command slot keeps the outer 14 (its 787500 tail runs after this one's), ours the 11; Red Alert 3's
			// weapons have no ContinueAttackRange of ours (0: this way not taken; the original's +144 field E0).
			// GGC_RA3_DUPCMD_MOD_ATKPOS_OLD=1 (DEBUG) or GGC_RA3_DUPCMD_MODULES_OLD=1: not
			RA3AIUpdateInterface::Ra3DupOrderScope ra3Entry( Pathfinder::ra3Rules4Game() && RA3AIUpdateInterface::ra3DupModuleOn( "GGC_RA3_DUPCMD_MOD_ATKPOS_OLD" ) );
 			aiAttackObject(victim, maxShotsToFire, cmdSource);
			return;
		}
		else
		{
			// limit 'em to one shot, and fall thru.
			maxShotsToFire = 1;
		}
	}

	// if it's a contact weapon, we must be able to path to the target pos. if not, find a spot close by.
	// this fixes an obscure bug with mine-clearing: if you tell someone to clear mines and put the centerpoint
	// inside a building, the dozer/worker will just go thru the building to that spot. ick. so if you find that
	// this clause (below) is problematic, you'll probably have to find another way to fix this mine-clearing bug. (srj)
#if RETAIL_COMPATIBLE_CRC
	if (weapon && weapon->isContactWeapon() && !isPathAvailable(&localPos))
#else
  // TheSuperHackers @bugfix Stubbjax 23/08/2026 Only find a new position if the target is not within the attack range of the weapon.
	// This allows contact weapons such as suicide bombs to immediately detonate without first pathing to a nearby position.
	if (weapon && weapon->isContactWeapon() && !weapon->isWithinAttackRange(getObject(), &localPos) && !isPathAvailable(&localPos))
#endif
	{
		FindPositionOptions fpOptions;
		fpOptions.minRadius = 0.0f;
		fpOptions.maxRadius = 100.0f;
		fpOptions.sourceToPathToDest = getObject();// This makes it find a place forWhom can get to.
		Coord3D tmp;
		if (ThePartitionManager->findPositionAround(&localPos, &fpOptions, &tmp))
			localPos = tmp;
	}

	getStateMachine()->clear();
	destroyPath();
	setGoalPositionClipped(&localPos, cmdSource);
	setLastCommandSource( cmdSource );
	getStateMachine()->setState( AI_ATTACK_POSITION );


	//Set the goal object to nullptr because if we are attacking a location, we need to be able to move up to it properly.
	//When this isn't set, the move aborts before getting into firing range, thus deadlocks.
	getStateMachine()->setGoalObject( nullptr );

	const char *banzaiOverrideOld = GGC_LOGIC_ENV("GGC_RA3_BANZAI_GROUND_OVERRIDE_OLD");
	if (TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() &&
	    !(banzaiOverrideOld != nullptr && banzaiOverrideOld[0] == '1'))
	{
		getObject()->chooseBestWeaponForTarget(nullptr, PREFER_MOST_DAMAGE, cmdSource);
	}

	// do this after setting it as the current state, as the max-shots-to-fire is reset in AttackState::onEnter()
	weapon = getObject()->getCurrentWeapon();
	if (weapon)
		weapon->setMaxShotCount(maxShotsToFire);
}

//----------------------------------------------------------------------------------------
/**
 * Attack move to the given location
 */
void AIUpdateInterface::privateAttackMoveToPosition( const Coord3D *pos, Int maxShotsToFire, CommandSourceType cmdSource )
{
	if (m_isAiDead || getObject()->isMobile() == FALSE)
		return;

	//Resetting the locomotor here was initially added for scripting purposes. It has been moved
	//to the responsibility of the script to reset the locomotor before moving. This is needed because
	//other systems (like the battle drone) change the locomotor based on what it's trying to do, and
	//doesn't want to get reset when ordered to move.
	//chooseLocomotorSet(LOCOMOTORSET_NORMAL);

	getStateMachine()->clear();
	setGoalPositionClipped(pos, cmdSource);
	setLastCommandSource( cmdSource );
	getStateMachine()->setState( AI_ATTACK_MOVE_TO );

	// do this after setting it as the current state, as the max-shots-to-fire is reset in AttackState::onEnter()
	Weapon* weapon = getObject()->getCurrentWeapon();
	if (weapon)
		weapon->setMaxShotCount(maxShotsToFire);
}

//----------------------------------------------------------------------------------------
/**
 * Attack move down a given waypoint path. If asTeam is TRUE, do so as a team.
 */
void AIUpdateInterface::privateAttackFollowWaypointPath( const Waypoint *way, Int maxShotsToFire, Bool asTeam, CommandSourceType cmdSource )
{
	if (m_isAiDead || getObject()->isMobile() == FALSE)
		return;

	//Resetting the locomotor here was initially added for scripting purposes. It has been moved
	//to the responsibility of the script to reset the locomotor before moving. This is needed because
	//other systems (like the battle drone) change the locomotor based on what it's trying to do, and
	//doesn't want to get reset when ordered to move.
	//chooseLocomotorSet(LOCOMOTORSET_NORMAL);

	getStateMachine()->clear();
	getStateMachine()->setGoalWaypoint( way );
	setLastCommandSource( cmdSource );
	getStateMachine()->setState( (asTeam ? AI_ATTACKFOLLOW_WAYPOINT_PATH_AS_TEAM : AI_ATTACKFOLLOW_WAYPOINT_PATH_AS_INDIVIDUALS) );

	// do this after setting it as the current state, as the max-shots-to-fire is reset in AttackState::onEnter()
	Weapon* weapon = getObject()->getCurrentWeapon();
	if (weapon)
		weapon->setMaxShotCount(maxShotsToFire);
}


//----------------------------------------------------------------------------------------
/**
 * Begin "seek and destroy"
 */
void AIUpdateInterface::privateHunt( CommandSourceType cmdSource )
{
	if (getObject()->isMobile() == FALSE)
		return;

	if (getObject()->isKindOf(KINDOF_PROJECTILE))
		return;

	//Resetting the locomotor here was initially added for scripting purposes. It has been moved
	//to the responsibility of the script to reset the locomotor before moving. This is needed because
	//other systems (like the battle drone) change the locomotor based on what it's trying to do, and
	//doesn't want to get reset when ordered to move.
	//chooseLocomotorSet(LOCOMOTORSET_NORMAL);

	getStateMachine()->clear();
	setLastCommandSource( cmdSource );
	getStateMachine()->setState( AI_HUNT );
}

//----------------------------------------------------------------------------------------
/**
 * Begin "seek and destroy"
 */
void AIUpdateInterface::privateAttackArea( const PolygonTrigger *areaToGuard, CommandSourceType cmdSource )
{
	if (getObject()->isMobile() == FALSE)
		return;

	if (getObject()->isKindOf(KINDOF_PROJECTILE))
		return;

	m_areaToGuard = areaToGuard;

	//Resetting the locomotor here was initially added for scripting purposes. It has been moved
	//to the responsibility of the script to reset the locomotor before moving. This is needed because
	//other systems (like the battle drone) change the locomotor based on what it's trying to do, and
	//doesn't want to get reset when ordered to move.
	//chooseLocomotorSet(LOCOMOTORSET_NORMAL);

	getStateMachine()->clear();
	setLastCommandSource( cmdSource );
	getStateMachine()->setState( AI_ATTACK_AREA);
}

//----------------------------------------------------------------------------------------
/**
 * Repair the given object
 */
void AIUpdateInterface::privateRepair( Object *obj, CommandSourceType cmdSource )
{

	// there is no "default" way for generic objects to repair each other

}

#ifdef ALLOW_SURRENDER
//----------------------------------------------------------------------------------------
/**
	* Pick up prisoner
	*/
void AIUpdateInterface::privatePickUpPrisoner( Object *prisoner, CommandSourceType cmdSource )
{

	// there is no "default" way for generic units to pick up prisoners

}
#endif

#ifdef ALLOW_SURRENDER
//----------------------------------------------------------------------------------------
/**
	* Return prisoners
	*/
void AIUpdateInterface::privateReturnPrisoners( Object *prison, CommandSourceType cmdSource )
{

	// there is no "default" way for generic units to return prisoners

}
#endif

//----------------------------------------------------------------------------------------
/**
	* Resume construction of object
	*/
void AIUpdateInterface::privateResumeConstruction( Object *obj, CommandSourceType cmdSource )
{

	// there is no "default" way for generic objects to resume construction

}

//----------------------------------------------------------------------------------------
/**
 * Get healed at the heal depot
 */
void AIUpdateInterface::privateGetHealed( Object *healDepot, CommandSourceType cmdSource )
{

  // sanity, if we can't get healed from here get outta here
	if( TheActionManager->canGetHealedAt( getObject(), healDepot, cmdSource ) == FALSE )
		return;

	// enter the heal dest for healing
	aiEnter( healDepot, cmdSource );

}

//----------------------------------------------------------------------------------------
/**
 * Get repaired at the repair depot
 */
void AIUpdateInterface::privateGetRepaired( Object *repairDepot, CommandSourceType cmdSource )
{

	// sanity, if we can't get repaired from here get out of here
	if( TheActionManager->canGetRepairedAt( getObject(), repairDepot, cmdSource ) == FALSE )
		return;

	// dock with the repair depot
	aiDock( repairDepot, cmdSource );

}

//----------------------------------------------------------------------------------------
/**
 * Enter the given object
 */
void AIUpdateInterface::privateEnter( Object *obj, CommandSourceType cmdSource )
{
	Object *me = getObject();
	if( me->isMobile() == FALSE )
		return;

	//Resetting the locomotor here was initially added for scripting purposes. It has been moved
	//to the responsibility of the script to reset the locomotor before moving. This is needed because
	//other systems (like the battle drone) change the locomotor based on what it's trying to do, and
	//doesn't want to get reset when ordered to move.
	//chooseLocomotorSet(LOCOMOTORSET_NORMAL);

	if( TheActionManager->canEnterObject( me, obj, cmdSource, DONT_CHECK_CAPACITY ) )
	{
		getStateMachine()->clear();
		getStateMachine()->setGoalObject( obj );
		setLastCommandSource( cmdSource );
		// OpenCNC (rules 4, S-C1 = SM-07; IDA round 34 R34-41 sec. 1, E1: command 61 -> 796E70 -> setState(54)) the root's 54
		// MoveToGoalAndEnter where the machine has it native (RA3FsmTable: modes 7 / 3 / 12, unless GGC_RA3_ENTER54_OLD=1),
		// else 15 (AI_ENTER) as before
		if ( SageMachine *sage = dynamic_cast<SageMachine *>( getStateMachine() ) )
		{
			const SageFsm::StateDef *row = sage->rowFor( RA3States::MOVE_TO_GOAL_AND_ENTER );
			if ( row != nullptr && row->origClass != nullptr && strcmp( row->origClass, "UnitAIMoveToGoalAndEnterState" ) == 0 &&
			     sage->isNative( RA3States::MOVE_TO_GOAL_AND_ENTER ) )
			{
				sage->enterGameState( RA3States::MOVE_TO_GOAL_AND_ENTER );
				return;
			}
		}
		getStateMachine()->setState( AI_ENTER );
	}
}

//----------------------------------------------------------------------------------------
/**
 * Dock with the given object
 */
void AIUpdateInterface::privateDock( Object *obj, CommandSourceType cmdSource )
{
	if (RA3OreMinerBehavior *ra3Miner = RA3OreMinerBehavior::of(getObject()))
		if (ra3Miner->onPrivateDock(this, obj, cmdSource))
			return;
	if (getObject()->isMobile() == FALSE)
		return;

	getStateMachine()->clear();
	getStateMachine()->setGoalObject( obj );
	setLastCommandSource( cmdSource );
	getStateMachine()->setState( AI_DOCK );
}

//----------------------------------------------------------------------------------------
void AIUpdateInterface::privateCombatDrop( Object *target, const Coord3D& pos, CommandSourceType cmdSource )
{
	DEBUG_CRASH(("default implementation, should never be called"));
	if( getObject()->getContain() )
	{
		getObject()->getContain()->removeAllContained(FALSE);
	}
}

//----------------------------------------------------------------------------------------
/**
 * Get out of whatever it is inside of
 */
void AIUpdateInterface::privateExit( Object *objectToExit, CommandSourceType cmdSource )
{
	Object *us = getObject();
	if (!objectToExit)
	{
		objectToExit = us->getContainedBy();

		if (!objectToExit)
			return;
	}
	else
	{
		// TheSuperHackers @bugfix Caball009 / Okladnoj 10/08/2026 Don't process invalid exit commands,
		// because an object should not attempt to exit something it's not contained by.
#if !RETAIL_COMPATIBLE_CRC
		const ContainModuleInterface *contain = objectToExit->getContain();
		if (contain == nullptr || !contain->isContained(us))
			return;
#endif
	}

  if ( objectToExit->isDisabledByType( DISABLED_SUBDUED ) && !Object::ra3FreezeTypeOn() )	// OpenCNC (rules 4, E205 12-08, the damage leftovers 8f-2: FREEZE_TYPE; DMG-8) not the freeze (as a paralysis)
    return;

	// we must go thru this state (rather than calling exitObjectViaDoor directly!),
	// because a few containers might need to delay to allow
	// us to exit (eg, Chinooks must land), meaning we might have to wait a bit, and coordinate
	// with the container by actually NOTIFYING it that we want to exit...
	getStateMachine()->clear();
	getStateMachine()->setGoalObject( objectToExit );
	setLastCommandSource( cmdSource );
	getStateMachine()->setState( AI_EXIT );
}

//----------------------------------------------------------------------------------------
/**
 * Get out of whatever it is inside of this frame
 */
void AIUpdateInterface::privateExitInstantly( Object *objectToExit, CommandSourceType cmdSource )
{
	Object *us = getObject();
	if (!objectToExit)
	{
		objectToExit = us->getContainedBy();

		if (!objectToExit)
			return;
	}
	else
	{
		// TheSuperHackers @bugfix Caball009 / Okladnoj 10/08/2026 Don't process invalid exit commands,
		// because an object should not attempt to exit something it's not contained by.
#if !RETAIL_COMPATIBLE_CRC
		const ContainModuleInterface *contain = objectToExit->getContain();
		if (contain == nullptr || !contain->isContained(us))
			return;
#endif
	}

  if ( objectToExit->isDisabledByType( DISABLED_SUBDUED ) && !Object::ra3FreezeTypeOn() )	// OpenCNC (rules 4, E205 12-08, the damage leftovers 8f-2: FREEZE_TYPE; DMG-8) not the freeze (as a paralysis)
    return;

	// we must go thru this state (rather than calling exitObjectViaDoor directly!),
	// because a few containers might need to delay to allow
	// us to exit (eg, Chinooks must land), meaning we might have to wait a bit, and coordinate
	// with the container by actually NOTIFYING it that we want to exit...
	getStateMachine()->clear();
	getStateMachine()->setGoalObject( objectToExit );
	setLastCommandSource( cmdSource );
	getStateMachine()->setState( AI_EXIT_INSTANTLY );
}


//----------------------------------------------------------------------------------------
/**
 * Get out of whatever it is inside of
 */
void AIUpdateInterface::doQuickExit( std::vector<Coord3D>* path )
{

	Bool locked = getStateMachine()->isLocked();
	getStateMachine()->unlock();

	// set path info
	getStateMachine()->setGoalPath( path );

	getStateMachine()->setTemporaryState( AI_FOLLOW_EXITPRODUCTION_PATH, 10*LOGICFRAMES_PER_SECOND);
	if (locked) {
		getStateMachine()->lock("Relocking in doQuickExit.");
	}
}

//----------------------------------------------------------------------------------------
/**
 * Empty its contents
 */
void AIUpdateInterface::privateEvacuate( Int exposeStealthUnits, CommandSourceType cmdSource )
{

  if ( getObject()->isDisabledByType( DISABLED_SUBDUED ) && !Object::ra3FreezeTypeOn() )	// OpenCNC (rules 4, E205 12-08, the damage leftovers 8f-2: FREEZE_TYPE; DMG-8) not the freeze (as a paralysis)
    return;

	// OpenCNC (V3 of the comparison with the original): in Red Alert 3 the player's order to let them out replaces what the
	// transport was doing: an attack stops (the original's test2: the IFV firing at the ground with its Peacekeeper was
	// silent once he got out; ours went on firing at the ground for 45 s, until its next order). GGC_RA3_EVACFIRE=1: as before
	const Bool evacFire = GGC_LOGIC_ENV("GGC_RA3_EVACFIRE") && GGC_LOGIC_ENV("GGC_RA3_EVACFIRE")[0] == '1';
	if (TheGlobalData->m_ra3Only && !evacFire && cmdSource == CMD_FROM_PLAYER && isAttacking())
		privateIdle(cmdSource);

	ContainModuleInterface *contain = getObject()->getContain();
	if( contain )
	{
		if( exposeStealthUnits )
		{
			contain->markAllPassengersDetected();
		}
		contain->orderAllPassengersToExit( cmdSource, FALSE );
	}
}

//----------------------------------------------------------------------------------------
/**
 * Empty its contents this frame
 */
void AIUpdateInterface::privateEvacuateInstantly( Int exposeStealthUnits, CommandSourceType cmdSource )
{

  if ( getObject()->isDisabledByType( DISABLED_SUBDUED ) && !Object::ra3FreezeTypeOn() )	// OpenCNC (rules 4, E205 12-08, the damage leftovers 8f-2: FREEZE_TYPE; DMG-8) not the freeze (as a paralysis)
    return;


	ContainModuleInterface *contain = getObject()->getContain();
	if( contain )
	{
		if( exposeStealthUnits )
		{
			contain->markAllPassengersDetected();
		}
		contain->orderAllPassengersToExit( cmdSource, TRUE );
	}
}

// ------------------------------------------------------------------------------------------------
void AIUpdateInterface::privateExecuteRailedTransport( CommandSourceType cmdSource )
{

	// there is no default implementation for this

}

//----------------------------------------------------------------------------------------
///< life altering state change, if this AI can do it
void AIUpdateInterface::privateGoProne( const DamageInfo *damageInfo, CommandSourceType )
{
	static NameKeyType proneModuleKey = TheNameKeyGenerator->nameToKey( "ProneUpdate" );
	ProneUpdate *proneModule = (ProneUpdate *)getObject()->findUpdateModule( proneModuleKey );

	if( proneModule )
		proneModule->goProne( damageInfo );
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
/**
 * Wander around
 */
void AIUpdateInterface::privateWander( const Waypoint *way, CommandSourceType cmdSource )
{
	if (getObject()->isMobile() == FALSE)
		return;

	//Resetting the locomotor here was initially added for scripting purposes. It has been moved
	//to the responsibility of the script to reset the locomotor before moving. This is needed because
	//other systems (like the battle drone) change the locomotor based on what it's trying to do, and
	//doesn't want to get reset when ordered to move.
	//chooseLocomotorSet(LOCOMOTORSET_WANDER);

	getStateMachine()->clear();
	setLastCommandSource( cmdSource );
	getStateMachine()->setGoalWaypoint( way );
	getStateMachine()->setState( AI_WANDER );

}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
/**
 * Wander around
 */
void AIUpdateInterface::privateWanderInPlace( CommandSourceType cmdSource )
{
	if (getObject()->isMobile() == FALSE)
		return;

	//Resetting the locomotor here was initially added for scripting purposes. It has been moved
	//to the responsibility of the script to reset the locomotor before moving. This is needed because
	//other systems (like the battle drone) change the locomotor based on what it's trying to do, and
	//doesn't want to get reset when ordered to move.
	//chooseLocomotorSet(LOCOMOTORSET_WANDER);

	getStateMachine()->clear();
	setLastCommandSource( cmdSource );
	getStateMachine()->setState( AI_WANDER_IN_PLACE );

}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
/**
 * Panic
 */
void AIUpdateInterface::privatePanic( const Waypoint *way, CommandSourceType cmdSource )
{
	if (getObject()->isMobile() == FALSE)
		return;

	//Resetting the locomotor here was initially added for scripting purposes. It has been moved
	//to the responsibility of the script to reset the locomotor before moving. This is needed because
	//other systems (like the battle drone) change the locomotor based on what it's trying to do, and
	//doesn't want to get reset when ordered to move.
	//chooseLocomotorSet(LOCOMOTORSET_PANIC);

	getStateMachine()->clear();
	setLastCommandSource( cmdSource );
	getStateMachine()->setGoalWaypoint( way );
	getStateMachine()->setState( AI_PANIC );

}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
/**
 * Busy
 */
void AIUpdateInterface::privateBusy( CommandSourceType cmdSource )
{
	getStateMachine()->clear();
	setLastCommandSource( cmdSource );
	getStateMachine()->setState( AI_BUSY );
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
/**
 * Guard the given spot
 */
void AIUpdateInterface::privateGuardPosition( const Coord3D *pos, GuardMode guardMode, CommandSourceType cmdSource )
{
	if (getObject()->isMobile() == FALSE)
		return;

	if (getObject()->isKindOf(KINDOF_PROJECTILE))
		return;

	if (m_guardTargetType[1] == GUARDTARGET_NONE) {
		m_guardTargetType[1] = GUARDTARGET_LOCATION;
	} else {
		m_guardTargetType[0] = GUARDTARGET_LOCATION;
	}
	Coord3D adjPos = *pos;
	if (cmdSource==CMD_FROM_PLAYER) {
		// Clip to playable area.
		Region3D r;
		TheTerrainLogic->getExtent(&r);
		if (!r.containsWithin(adjPos.asCoord2D()))
			adjPos = TheTerrainLogic->findClosestEdgePoint(&adjPos);
	}
	m_locationToGuard = adjPos;
	m_guardMode = guardMode;

	getStateMachine()->clear();
	setLastCommandSource( cmdSource );
	getStateMachine()->setState( AI_GUARD );
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
/**
 * Guard the given spot
 */
void AIUpdateInterface::privateGuardTunnelNetwork( GuardMode guardMode, CommandSourceType cmdSource )
{
	if (getObject()->isMobile() == FALSE)
		return;

	if (getObject()->isKindOf(KINDOF_PROJECTILE))
		return;

	m_guardMode = guardMode;

	getStateMachine()->clear();
	setLastCommandSource( cmdSource );
	getStateMachine()->setState( AI_GUARD_TUNNEL_NETWORK );
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
/**
 * Guard the given spot
 */
void AIUpdateInterface::privateGuardObject( Object *objectToGuard, GuardMode guardMode, CommandSourceType cmdSource )
{
	if (!objectToGuard)
		return;

	if (getObject()->isMobile() == FALSE)
		return;

	if (getObject()->isKindOf(KINDOF_PROJECTILE))
		return;

	if (m_guardTargetType[1] == GUARDTARGET_NONE) {
		m_guardTargetType[1] = GUARDTARGET_OBJECT;
	} else {
		m_guardTargetType[0] = GUARDTARGET_OBJECT;
	}
	m_guardMode = guardMode;
	m_objectToGuard = objectToGuard->getID();

	getStateMachine()->clear();
	setLastCommandSource( cmdSource );
	getStateMachine()->setState( AI_GUARD );
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
/**
 * Guard the given spot
 */
void AIUpdateInterface::privateGuardArea( const PolygonTrigger *areaToGuard, GuardMode guardMode, CommandSourceType cmdSource )
{
	if (getObject()->isMobile() == FALSE)
		return;

	if (getObject()->isKindOf(KINDOF_PROJECTILE))
		return;

	if (m_guardTargetType[1] == GUARDTARGET_NONE) {
		m_guardTargetType[1] = GUARDTARGET_AREA;
	} else {
		m_guardTargetType[0] = GUARDTARGET_AREA;
	}
	m_areaToGuard = areaToGuard;
	m_guardMode = guardMode;

	Coord3D pos;
	m_areaToGuard->getCenterPoint(&pos);
	m_locationToGuard = pos;
	m_objectToGuard = INVALID_ID; //just in case.
	getStateMachine()->clear();
	setLastCommandSource( cmdSource );
	getStateMachine()->setState( AI_GUARD );
}

//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::privateHackInternet( CommandSourceType cmdSource )
{
	// We need to be able to hack in containers
//	if (getObject()->isMobile() == FALSE)
//		return;

	getStateMachine()->clear();
	setLastCommandSource( cmdSource );

	static NameKeyType key_HackInternetAIUpdate = NAMEKEY("HackInternetAIUpdate");
	HackInternetAIUpdate *ai = (HackInternetAIUpdate*)getObject()->findUpdateModule( key_HackInternetAIUpdate );
	if( ai )
	{
		ai->hackInternet();
	}
	else
	{
		DEBUG_CRASH(("Unit %s is expecting a 'Update = HackInternetAIUpdate' entry in FactionUnit.ini", getObject()->getTemplate()->getName().str() ) );
	}
}

/// if we are attacking "fromID", stop that and attack "toID" instead
void AIUpdateInterface::transferAttack(ObjectID fromID, ObjectID toID)
{
	Object *newTarget = TheGameLogic->findObjectByID( toID );

	if (m_currentVictimID == fromID)
		m_currentVictimID = toID;

	Object* goalObj = getStateMachine()->getGoalObject();
	if (goalObj && goalObj->getID() == fromID)
		getStateMachine()->setGoalObject( newTarget );

	//Transfer the turrets too this frame.
	for( Int i = 0; i < MAX_TURRETS; i++ )
	{
		goalObj = getTurretTargetObject( (WhichTurretType)i, FALSE );
		if( goalObj && goalObj->getID() == fromID )
		{
			setTurretTargetObject( (WhichTurretType)i, newTarget, TRUE );
		}
	}

}

//----------------------------------------------------------------------------------------------------------
/**
 * Indicate who we are attacking.
 */
void AIUpdateInterface::setCurrentVictim( const Object *victim )
{
	if (victim == nullptr)
	{
		// be paranoid, in case we are called from dtors, etc.
		if (m_currentVictimID != INVALID_ID)
		{
			Object* self = getObject();
			Object* target = TheGameLogic->findObjectByID(m_currentVictimID);
			if (self != nullptr && target != nullptr)
			{
				AIUpdateInterface* targetAI = target->getAI();
				if (targetAI)
				{
					targetAI->addTargeter(self->getID(), FALSE);
				}
			}
		}

		m_currentVictimID = INVALID_ID;
	}
	else
	{
		// we don't add a targeter here, since we usually want to defer
		// that until we are actually aiming (as opposed to, say, approaching)
		// the victim.
		m_currentVictimID = victim->getID();
	}
}

/**
 * Who is our current victim?
 */
Object *AIUpdateInterface::getCurrentVictim() const
{
	if (m_currentVictimID != INVALID_ID)
		return TheGameLogic->findObjectByID( m_currentVictimID );

	return nullptr;
}

// if we are attacking a position (and NOT an object), return it. otherwise return null.
const Coord3D *AIUpdateInterface::getCurrentVictimPos() const
{
	if (getObject()->testStatus(OBJECT_STATUS_IS_ATTACKING))
	{
		const char *multi2Old = GGC_LOGIC_ENV("GGC_RA3_MULTITURRET_2PLUS_OLD");
		const Bool atGroundPos = TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() &&
			!(multi2Old != nullptr && multi2Old[0] == '1') && getStateMachine() != nullptr &&
			getStateMachine()->getGoalObject() == nullptr && getAIStateType() == AI_ATTACK_POSITION;
		if (m_currentVictimID == INVALID_ID || atGroundPos)
		{
			return getStateMachine()->getGoalPosition();
		}
	}

	return nullptr;
}


/**
 * Set the behavior modifier for this agent
 */
void AIUpdateInterface::setAttitude( AttitudeType tude )
{
	m_attitude = tude;
}

/**
 * Get the current behavior modifier state
 */
AttitudeType AIUpdateInterface::getAttitude() const
{
	return m_attitude;
}

/**
 * Return the current state the AI is in.
 */
AIStateType AIUpdateInterface::getAIStateType() const
{
	// (OpenCNC S3-0) in Generals' numbers (Red Alert 3's machine has its own: aiStateTypeOf)
	return (AIStateType)getStateMachine()->aiStateTypeOf( getStateMachine()->getCurrentStateID() );
}

//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::ignoreObstacle( const Object *obj )
{
	m_ignoreObstacleID = obj ? obj->getID() : INVALID_ID;
}

//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::ignoreObstacleID( ObjectID id )
{
	m_ignoreObstacleID = id;
}

//-------------------------------------------------------------------------------------------------
ObjectID AIUpdateInterface::getIgnoredObstacleID() const
{
	return m_ignoreObstacleID;
}

//-------------------------------------------------------------------------------------------------
Object* AIUpdateInterface::getEnterTarget()
{
	AIStateType stateType = getAIStateType();

	if( stateType != AI_ENTER &&
			stateType != AI_GUARD_TUNNEL_NETWORK &&
			stateType != AI_GET_REPAIRED )
		return nullptr;

	return getStateMachine()->getGoalObject();
}

//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::setLastCommandSource( CommandSourceType source )
{
	m_lastCommandSource = source;
}

//-------------------------------------------------------------------------------------------------
UnsignedInt AIUpdateInterface::getMoodMatrixValue() const
{
	UnsignedInt returnVal = 0;
	// seems like a weird way to get my controlling object, but I don't see another
	if (!getStateMachine())
	{
		return returnVal;
	}

	const Object *owner = getObject();
	Player *player = owner->getControllingPlayer();

	if (!player)
	{
		return returnVal;
	}

	if (player->getPlayerType() == PLAYER_HUMAN)
	{
		returnVal |= MM_Controller_Player;
		// Human units don't have a mood.

	}
	else
	{
		returnVal |= MM_Controller_AI;
		switch (getAttitude())
		{
			case ATTITUDE_SLEEP:			returnVal |= MM_Mood_Sleep; break;
			case ATTITUDE_PASSIVE:		returnVal |= MM_Mood_Passive; break;
			case ATTITUDE_NORMAL:			returnVal |= MM_Mood_Normal; break;
			case ATTITUDE_ALERT:			returnVal |= MM_Mood_Alert; break;
			case ATTITUDE_AGGRESSIVE:	returnVal |= MM_Mood_Aggressive; break;
			default:
				DEBUG_CRASH(("Unknown mood '%d' in getMoodMatrixValue. (Team '%s'). Using normal. (jkmcd)", getAttitude(), getObject()->getTeam()->getName().str() ));
				returnVal |= MM_Mood_Normal;
				break;
		}
	}

	if (getLocomotorSet().getValidSurfaces() & LOCOMOTORSURFACE_AIR)
	{
		returnVal |= MM_UnitType_Air;
	}
	else
	{
		if (m_turretAI[0] != nullptr)
		{
			returnVal |= MM_UnitType_Turreted;
		}
		else
		{
			returnVal |= MM_UnitType_NonTurreted;
		}
	}

	return returnVal;
}

//-------------------------------------------------------------------------------------------------
UnsignedInt AIUpdateInterface::getMoodMatrixActionAdjustment( MoodMatrixAction action ) const
{
	// Angry Mob Members (but not Nexi) are never subject to moods. In particular,
	// they must never, ever, ever convert a move into an attack move, or Bad Things
	// will happen, since MobMemberSlavedUpdate expects a moveto to remain a moveto.
	// Mark L sez that members do not, in fact, need any mood adjustment whatsoever,
	// since the mood of the nexus wants to control all this anyway. Unfortunately, there
	// is no KINDOF_MOB_MEMBER, and we don't want to add one at the eleventh hour...
	// this, however, is a unique and safe combination that applies only to mob members. (srj)
	if (getObject()->isKindOf(KINDOF_INFANTRY) && getObject()->isKindOf(KINDOF_IGNORED_IN_GUI))
	{
		return MAA_Action_Ok;
	}

	UnsignedInt moodMatrix = getMoodMatrixValue();
	UnsignedInt returnVal = 0;

	// OpenCNC (Red Alert 3, R5.7): every player's units have stances (setRA3Stance): HOLD_FIRE takes no targets by
	// itself, not even the one shooting at it; the others do (how far: getNextMoodTarget)
	if (TheGlobalData->m_ra3Only && action == MM_Action_Idle && moodMatrix != 0)
	{
		if (m_unitStance == UNIT_STANCE_HOLD_FIRE)
			return MAA_Action_Ok | MAA_Affect_Range_IgnoreAll;
		if (m_unitStance == UNIT_STANCE_AGGRESSIVE)
			return MAA_Action_Ok | MAA_Affect_Range_Aggressive;
		return MAA_Action_Ok;
	}

	if (moodMatrix & MM_Controller_Player)
	{
		// Player-controlled units can always do actions (from a mood perspective, at any rate)
		returnVal = MAA_Action_Ok;
		return returnVal;
	}

	returnVal = MAA_Action_Ok;
	switch (action)
	{
		case MM_Action_Idle:
		{
			switch( moodMatrix & MM_Mood_Bitmask )
			{
				case MM_Mood_Sleep:				returnVal = MAA_Action_Ok | MAA_Affect_Range_IgnoreAll; break;
				case MM_Mood_Passive:			returnVal = MAA_Action_Ok | MAA_Affect_Range_WaitForAttack; break;
				case MM_Mood_Normal:			returnVal = MAA_Action_Ok; break;
				case MM_Mood_Alert:				returnVal = MAA_Action_Ok | MAA_Affect_Range_Alert; break;
				case MM_Mood_Aggressive:	returnVal = MAA_Action_Ok | MAA_Affect_Range_Aggressive; break;
			}
			break;
		}
		case MM_Action_Move:
		{
			switch( moodMatrix & MM_Mood_Bitmask )
			{
				case MM_Mood_Sleep:				returnVal = MAA_Action_To_Idle | MAA_Affect_Range_IgnoreAll; break;
				case MM_Mood_Passive:			returnVal = MAA_Action_Ok | MAA_Affect_Range_WaitForAttack; break;
				case MM_Mood_Normal:			returnVal = MAA_Action_Ok; break;
				case MM_Mood_Alert:				returnVal = MAA_Action_To_AttackMove | MAA_Affect_Range_Alert; break;
				case MM_Mood_Aggressive:	returnVal = MAA_Action_To_AttackMove | MAA_Affect_Range_Aggressive; break;
			}
			break;
		}
		case MM_Action_Attack:
		{
			switch( moodMatrix & MM_Mood_Bitmask )
			{
				case MM_Mood_Sleep:				returnVal = MAA_Action_To_Idle | MAA_Affect_Range_IgnoreAll; break;
				case MM_Mood_Passive:			returnVal = MAA_Action_Ok; break;
				case MM_Mood_Normal:			returnVal = MAA_Action_Ok; break;
				case MM_Mood_Alert:				returnVal = MAA_Action_Ok; break;
				case MM_Mood_Aggressive:	returnVal = MAA_Action_Ok; break;
			}
			break;
		}
		case MM_Action_AttackMove:
		{
			switch( moodMatrix & MM_Mood_Bitmask )
			{
				case MM_Mood_Sleep:				returnVal = MAA_Action_To_Idle | MAA_Affect_Range_IgnoreAll; break;
				case MM_Mood_Passive:			returnVal = MAA_Action_Ok; break;
				case MM_Mood_Normal:			returnVal = MAA_Action_Ok; break;
				case MM_Mood_Alert:				returnVal = MAA_Action_Ok | MAA_Affect_Range_Alert; break;
				case MM_Mood_Aggressive:	returnVal = MAA_Action_Ok | MAA_Affect_Range_Aggressive; break;
			}
			break;
		}
	};

	return returnVal;
}

//----------------------------------------------------------------------------------------------
void AIUpdateInterface::wakeUpAndAttemptToTarget()
{
	// OpenCNC (rules 4, S-C3) the target chooser's timer is 8264F0's alone (STAND-IN: no other writer of its +0x18 known, r36)
	if (RA3AIUpdateInterface *ra3 = RA3AIUpdateInterface::fromAI(this))
		if (ra3->ra3ScanTimerOn())
			return;
	if (!isIdle()) {
		return;
	}

	UnsignedInt now = TheGameLogic->getFrame();
	m_nextMoodCheckTime = now;
	m_randomlyOffsetMoodCheck = TRUE;
}

//----------------------------------------------------------------------------------------------
/**
 * Reset when we should next look for a target. Usually called by *Idle::onEnter
 */
void AIUpdateInterface::resetNextMoodCheckTime()
{
	// OpenCNC (rules 4, S-C3) not when a state goes idle: the target chooser's timer runs on (8264F0)
	if (RA3AIUpdateInterface *ra3 = RA3AIUpdateInterface::fromAI(this))
		if (ra3->ra3ScanTimerOn())
			return;
	UnsignedInt now = TheGameLogic->getFrame();
	m_nextMoodCheckTime = now + TheAI->getAiData()->m_forceIdleFramesCount;
	m_randomlyOffsetMoodCheck = TRUE;
}

//----------------------------------------------------------------------------------------------
void AIUpdateInterface::setNextMoodCheckTime( UnsignedInt frame )
{
	m_nextMoodCheckTime = frame;
	m_randomlyOffsetMoodCheck = false;
}

//-------------------------------------------------------------------------------------------------
// OpenCNC (rules 4, S-C3; IDA round 34 R34-07 (80E310, 7FE4C0, E1), round 27 gs27 837E90 and tu27 8264F0 (E1), round 25
// A (CDBC94 = 1/15 s, E1 + E2)) the target chooser's scan timer. The original's record (AI+1156) keeps +24 (0x18), the
// time since its last scan: 837E90 runs each frame; while 7FE520 lets the owner pick targets itself, 8264F0 asks
// whether to scan: with no target (or none it accepts) when +24 >= IdleScanDelay x G, with an accepted target when
// +24 > ReacquireDelay x G; a scan (8378F0) sets +24 to 0, else +24 += 1/15 (float). 80E310 starts it at
// -(G x StartupDelay) when that is above 0, else at (the object's ID mod P) x 1/15, P = trunc(G x 15 x IdleScanDelay)
// (G, the game's speed: 1). Ours: the frames from a scan to the next found once by adding the float 1/15 as 837E90 does
// (0.8 s: 13 frames, not Generals' 12; 0: every frame), the next scans as frames (m_nextMoodCheckTime: no scan, as
// before; m_ra3ReacqDue: with a live target, RA3FsmTable's lookRound), no random offset and no reset when a state goes
// idle (Generals' resetNextMoodCheckTime / wakeUpAndAttemptToTarget: nothing). IDA round 35 R35-12 (scan35, E1): the
// AI's first update (837E90's first run) is the frame after it is made (7B71A0 wakes it at now + 1): the dues count from
// that frame (m_ra3ScanBase); P = 0 (IdleScanDelay 0): the phase 0 (80E310: no modulo), every update a scan; 7FE520
// false freezes +24 (837E90 neither adds nor scans, the record's own target +0x24 dropped): ra3ScanMayRun / ra3ScanFrozen
// (GGC_RA3_SCAN_FREEZE_OLD=1: the timer runs on, as before). STAND-INS: the freeze seen at the looks, not each frame (our
// AI update sleeps, SLEEPY_AI: no hook each frame; a look that finds it may run again moves the dues on by the frames it
// stood still); of 7FE520's tests left out: the emotion (model condition 362), the repair-allies branch (7FE450, status
// 196), an ordered victim (+0x28 / +0x70: ours is one victim for the order and the chooser), status 73's record test,
// stealth (our object has no INVISIBLE_STEALTH / CAMOUFLAGE model condition) (r36); NO_AUTO_ACQUIRE and the FREEFALL
// model condition taken (E11, r35_result_B.md sec. 4); 837E90 counts its calls (1/15 each), ours frames (the
// original's AI update each
// frame or not: r36); our object's ID for the original's; one timer for the object and its turrets (the original's
// turret records have their own, 81C600 / 80E310 by the same rule, the importer gives the shortest chooser's)
//-------------------------------------------------------------------------------------------------




Bool AIUpdateInterface::canAutoAcquireWhileStealthed() const
{
  if ( getObject() && ( ( getObject()->getStealth() && getObject()->getStealth()->isGrantedBySpecialPower() ) ||
       RA3WeaponStatuses::hasFieldInvisibilityGrant( getObject() ) ) )
    return TRUE;
  return getAIUpdateModuleData()->m_autoAcquireEnemiesWhenIdle & AAS_Idle_Stealthed;
}


//----------------------------------------------------------------------------------------------
/**
 * Return the next object that our mood suggests we should attack.
 */
/// OpenCNC (rules 4, E254 12-14, TURRET_ARC_PICK: R51E-84, 80E250, E2) the look's candidates inside an arc of the object's turrets (a turret
/// without a MaxDeflection takes all; AIUpdateInterface::ra3AnyTurretInArc), from the body's facing to the candidate's position
class PartitionFilterRA3ArcAny : public PartitionFilter
{
public:
	PartitionFilterRA3ArcAny( const Object *owner ) : m_owner( owner ) { }
	virtual Bool allow( Object *other ) override
	{
		const RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(m_owner);
		return ai == nullptr || ai->ra3AnyTurretInArc( ThePartitionManager->getRelativeAngle2D( m_owner, other->getPosition() ) );
	}
#if defined(RTS_DEBUG)
	virtual const char* debugGetName() override { return "PartitionFilterRA3ArcAny"; }
#endif
private:
	const Object *m_owner;
};

class PartitionFilterRA3ChooserGate : public PartitionFilter
{
public:
	PartitionFilterRA3ChooserGate( const Object *owner, Real baseVision, Bool checkVisionRules, Bool frontOnly, PartitionFilter *inner )
		: m_owner( owner ), m_baseVision( baseVision ), m_checkVisionRules( checkVisionRules ), m_frontOnly( frontOnly ), m_inner( inner ) { }
	virtual Bool allow( Object *other ) override
	{
		if ( m_inner != nullptr && !m_inner->allow( other ) )
			return FALSE;
		if ( m_frontOnly )
		{
			const Coord3D *dir = m_owner->getUnitDirectionVector2D();
			const Real dx = other->getPosition()->x - m_owner->getPosition()->x;
			const Real dy = other->getPosition()->y - m_owner->getPosition()->y;
			if ( dx * dir->x + dy * dir->y < 0.0f )
				return FALSE;
		}
		if ( m_checkVisionRules )
		{
			const RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(m_owner);
			const Real mult = ai != nullptr ? ai->ra3VisionMultiplierFor( other ) : 1.0f;
			const Real maxDist = m_baseVision * mult;
			const Real distSq = ThePartitionManager->getDistanceSquared( m_owner, other, FROM_BOUNDINGSPHERE_2D );
			if ( distSq > maxDist * maxDist )
				return FALSE;
		}
		return TRUE;
	}
#if defined(RTS_DEBUG)
	virtual const char* debugGetName() override { return "PartitionFilterRA3ChooserGate"; }
#endif
private:
	const Object *m_owner;
	Real m_baseVision;
	Bool m_checkVisionRules;
	Bool m_frontOnly;
	PartitionFilter *m_inner;
};

Object* AIUpdateInterface::getNextMoodTarget( Bool calledByAI, Bool calledDuringIdle, Real ra3ScanRadius, PartitionFilter *ra3Filter )
{
	Object *obj = getObject();
	RA3AIUpdateInterface *const ra3 = RA3AIUpdateInterface::fromAI(this);
	const RA3AIUpdateModuleData *const ra3Data = ra3 != nullptr ? ra3->getRA3AIUpdateModuleData() : nullptr;

	// if we're dead, we can't attack
	if (obj->isEffectivelyDead())
		return nullptr;

	if (obj->testStatus(OBJECT_STATUS_IS_USING_ABILITY) && !(ra3 != nullptr && ra3->m_ra3ActiveTurretAllowInAbility)) {
		return nullptr;  // we are doing a special ability.  Shouldn't auto-acquire a target at this time.  jba.
	}

	// OpenCNC (IDA round 14, 14.2.1): Red Alert 3's timed NO_AUTO_ACQUIRE (ra3NoAutoAcquireFor)
	if (ra3 != nullptr && TheGameLogic->getFrame() < ra3->m_ra3NoAutoAcquireUntil)
		return nullptr;

	const AIUpdateModuleData* d = getAIUpdateModuleData();

	if (calledDuringIdle)
	{
		if ((d->m_autoAcquireEnemiesWhenIdle & AAS_Idle) == 0)
		{
			return nullptr;
		}
	}

// srj sez: this should ignore calledDuringIdle, despite what the name of the bit implies.
	if (isAttacking() && BitIsSet(d->m_autoAcquireEnemiesWhenIdle, AAS_Idle_Not_While_Attacking))
	{
		return nullptr;
	}

	//Check if unit is stealthed... is so we won't acquire targets unless he has
	//AutoAcquireWhenIdle = Yes Stealthed.
	if ( calledDuringIdle )
	{
		if( obj->getStatusBits().test( OBJECT_STATUS_STEALTHED ) )
		{
			if( !canAutoAcquireWhileStealthed() )
			{
  			const Object *container = obj->getContainedBy();
  			if( ! (container && container->getContain()->isPassengerAllowedToFire()) )
  			{
					// Sorry, stealthed and not allowed to idle fire when stealthed.
					// Being in a firing container is an exception to this veto.
  				return nullptr;
  			}
			}
		}
	}

	UnsignedInt now = TheGameLogic->getFrame();

	// Check if team auto targets same victim.
	Object *teamVictim = nullptr;
	if (calledByAI && obj->getTeam()->getPrototype()->getTemplateInfo()->m_attackCommonTarget)
	{
		teamVictim = obj->getTeam()->getTeamTargetObject();
		if (teamVictim) {
			// Make sure we can attack the team victim.  Mixed teams can acquire aircraft, and units
			// like toxin tractors shouldn't acquire aircraft. jba. [8/27/2003]
			CanAttackResult result = obj->getAbleToAttackSpecificObject( ATTACK_NEW_TARGET, teamVictim, CMD_FROM_AI );
			if( result != ATTACKRESULT_POSSIBLE && result != ATTACKRESULT_POSSIBLE_AFTER_MOVING ) {
				teamVictim = nullptr; // Can't attack him. jba [8/27/2003]
			}
		}

		if (teamVictim && getAttitude()>=ATTITUDE_NORMAL)
			return teamVictim;
	}

	// OpenCNC (rules 4, S-C3) the target chooser's own look (calledByAI): with the timer on, 7FE520 first (ra3ScanFrozen:
	// no look, the timer stands still, R35-12), 7FE4C0 (ra3MayPickDynamic: no look), then 8264F0's timer
	// (ra3ScanTimerOn: its frames, no random offset); a look made notes the scan
	const Bool ra3Timer = calledByAI && ra3 != nullptr && ra3->ra3ScanTimerOn();
	if (ra3Timer && ra3->ra3ScanFrozen())
		return nullptr;
	if (calledByAI && ra3 != nullptr && !ra3->ra3MayPickDynamic())
		return nullptr;
	if (ra3Timer)
	{
		ra3->ra3SetUpScan();
		if (now < m_nextMoodCheckTime)
			return nullptr;
		ra3->ra3NoteScan();
	}

	DEBUG_ASSERTCRASH(m_nextMoodCheckTime != 0 || ra3Timer, ("m_nextMoodCheckTime should never be zero here."));

	if (calledByAI && !ra3Timer)	// (S-C3: the timer above when on)
	{
		// make sure it's time to check again.
		if (now < m_nextMoodCheckTime)
			return nullptr;

		Int checkRate = d->m_moodAttackCheckRate;
		m_nextMoodCheckTime = now + checkRate;
		if (m_randomlyOffsetMoodCheck)
		{
			Int halfRate = checkRate >> 1;
			m_nextMoodCheckTime = (UnsignedInt)((Int)m_nextMoodCheckTime + GameLogicRandomValue(-halfRate, halfRate));
			m_randomlyOffsetMoodCheck = FALSE;
		}
	}

	// Use Guard Outer, which typically corresponds to the total range
	// (OpenCNC, rules 4, r27 D D4-1 (b): the caller's radius for Red Alert 3's second scan, RA3FsmTable.cpp guardVictim)
	const char *aiFsmOld = GGC_LOGIC_ENV("GGC_RAU_AI_FSM_OLD");
	const Bool rauChooserNew = Pathfinder::ra3Rules4Game() && !(aiFsmOld != nullptr && aiFsmOld[0] == '1');
	const Real baseVision = TheAI->getAdjustedVisionRangeForObject(obj, AI_VISIONFACTOR_OWNERTYPE | AI_VISIONFACTOR_MOOD);
	const Real tplMult = rauChooserNew ? obj->getTemplate()->getRA3VisionScanMultiplier() : 1.0f;
	Real rangeToFindWithin = ra3ScanRadius > 0.0f ? ra3ScanRadius
		: (baseVision * (tplMult > 1.0f ? tplMult : 1.0f));

	if (rangeToFindWithin <= 0.0f)
		return nullptr;

	//If we are contained by an object, add it's bounding radius so that large buildings can auto acquire everything in
	//outer ranges. Calculating this from the center is bad... although this code makes it possible to acquire a target
	//outside of range, but in that case, it'll just fail and continue.
	const Object *container = obj->getContainedBy();
	if( container )
	{
		rangeToFindWithin += container->getGeometryInfo().getBoundingCircleRadius();
	}

	UnsignedInt moodMatrixVal = getMoodMatrixValue();
	if ((moodMatrixVal & MM_Controller_AI) && (moodMatrixVal & MM_Mood_Passive))
	{
		// (OpenCNC, Red Alert 3: HOLD_FIRE does not shoot back either)
		if (TheGlobalData->m_ra3Only)
			return nullptr;
		BodyModuleInterface *bmi = obj->getBodyModule();
		if (!bmi)
			return nullptr;

		//Kris: August 26, 2003
		//Do not allow units that healed me to get acquired! They are our friends!!!
		if( bmi->getLastDamageInfo()->in.m_damageType != DAMAGE_HEALING )
		{
			return TheGameLogic->findObjectByID(bmi->getLastDamageInfo()->in.m_sourceID);
		}
	}
	UnsignedInt flags = AI::CAN_ATTACK;
	if (TheAI->getAiData()->m_attackUsesLineOfSight) {
		if (obj->isKindOf(KINDOF_ATTACK_NEEDS_LINE_OF_SIGHT)) {
			flags |= AI::CAN_SEE;
		}
	}

	if (TheAI->getAiData()->m_attackIgnoreInsignificantBuildings) {
		flags |= AI::IGNORE_INSIGNIFICANT_BUILDINGS;
	}

	if( d->m_autoAcquireEnemiesWhenIdle & AAS_Idle_Attack_Buildings )
	{
		flags |= AI::ATTACK_BUILDINGS;
	}
	// OpenCNC (rules 4, the auto-acquire KindOf package; 836A80, E2) its chooser's CanAutoAcquireNonAutoAcquirable: the scan adds
	// no NOT_AUTOACQUIRABLE filter at all (the hunts and the guard-retaliate's look do: 8361E0 / 8058D0 do not read it)
	if( ra3Data != nullptr && ra3Data->m_ra3CanAutoAcquireNonAutoAcquirable && PartitionFilterRA3AutoAcquire::appliesTo( obj ) )
		flags |= AI::ATTACK_BUILDINGS;

	// if we're called by AI, and are human controlled, then our AI will not
	// allow us to pursue the target. therefore, we should ensure that we only
	// look for targets that are already within attack range (as opposed to vision range).
	// (OpenCNC, Red Alert 3: by the stance, for every player's units: only HOLD_POSITION stays within its range;
	// GUARD and AGGRESSIVE go after what they see: setRA3Stance)
	// (OpenCNC, rules 4, r27 D D4-1 (b): not with the second scan's radius: 80E700 tests no weapon range)
	if (TheGlobalData->m_ra3Only ? (calledByAI && m_unitStance == UNIT_STANCE_HOLD_POSITION && ra3ScanRadius <= 0.0f && !(rauChooserNew && ra3Data != nullptr && ra3Data->m_ra3CheckVisionRange))
			: (calledByAI && obj->getControllingPlayer()->getPlayerType() == PLAYER_HUMAN))
	{
		flags |= AI::WITHIN_ATTACK_RANGE;
	}

	// Instead of shroud affecting the ability to attack, it affects the ability to target.
	// The same checks apply as the old WeaponSet check (now commented out, search for getShroudedStatus)
	if( calledByAI &&
			obj->getControllingPlayer() &&
			obj->getControllingPlayer()->getPlayerType() == PLAYER_HUMAN
		)
	{
		flags |= AI::UNFOGGED;
	}

	// OpenCNC (rules 4, E254 12-14, TURRET_ARC_PICK) the turret's arc as one more candidate filter (TurretAI's idle look; nullptr: none);
	// and the AI's own look where it stands in for its turrets' choosers (its own CanPickDynamicTargets false: ra3MayPickDynamic lets it look
	// only for a turret; the guard / stance roots' scans, e254rk1: the Athena took a target behind it there): inside a turret's arc too
	// (80E250, E2). GGC_RA3_TURRET_ARC_PICK_OLD=1: none, as before
	PartitionFilterRA3ArcAny ra3ArcAny(obj);
	if (ra3Filter == nullptr && calledByAI && ra3Data != nullptr && !ra3Data->m_ra3CanPickDynamicTargets && Pathfinder::ra3Rules4Game() &&
		!(GGC_LOGIC_ENV("GGC_RA3_TURRET_ARC_PICK_OLD") != nullptr && GGC_LOGIC_ENV("GGC_RA3_TURRET_ARC_PICK_OLD")[0] == '1'))
	{
		Bool arcs = FALSE;
		for (int t = 0; t < MAX_TURRETS; ++t)
			arcs = arcs || (m_turretAI[t] != nullptr && m_turretAI[t]->ra3PicksInArc());
		if (arcs)
			ra3Filter = &ra3ArcAny;
	}
	const Bool useVisionRules = rauChooserNew && ra3Data != nullptr && (ra3 == nullptr || ra3->m_ra3ActiveScanTurret == nullptr) && !ra3Data->m_ra3VisionRules.empty() &&
		(ra3ScanRadius > 0.0f || tplMult > 1.0f);
	const Bool frontOnly = rauChooserNew && ra3Data != nullptr && (ra3 == nullptr || ra3->m_ra3ActiveScanTurret == nullptr) && ra3Data->m_ra3CanOnlyAttackTargetsInFront;
	PartitionFilterRA3ChooserGate ra3ChooserGate(obj, baseVision, useVisionRules, frontOnly, ra3Filter);
	PartitionFilter *finalFilter = (useVisionRules || frontOnly) ? &ra3ChooserGate : ra3Filter;
	Object *newVictim = TheAI->findClosestEnemy(obj, rangeToFindWithin, flags, getAttackInfo(), finalFilter);

/*
DEBUG_LOG(("GNMT frame %d: %s %08lx (con %s %08lx) uses range %f, flags %08lx, %s finds %s %08lx",
	now,
	obj->getTemplate()->getName().str(),
	obj,
	container ? container->getTemplate()->getName().str() : "",
	container,
	rangeToFindWithin,
	flags,
	getAttackInfo() != nullptr && getAttackInfo() != TheScriptEngine->getDefaultAttackInfo() ? "ATTACKINFO," : "",
	newVictim ? newVictim->getTemplate()->getName().str() : "",
	newVictim
));
*/

	if (newVictim)
	{
		CRCDEBUG_LOG(("AIUpdateInterface::getNextMoodTarget() - %d is attacking %d", obj->getID(), newVictim->getID()));
/*
srj debug hack. ignore.
Int ot = getTmpValue();
if (ot!=0&&now>ot&&now-ot<=4)
ot=ot;
setTmpValue(now);
*/
	}

	return newVictim;
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
Bool AIUpdateInterface::hasNationalism() const
{
	if (const Player *player = getObject()->getControllingPlayer())
	{
		///@todo Find a better way to represent nationalism without hard coding here (CBD)
		static const UpgradeTemplate *nationalismTemplate = TheUpgradeCenter->findUpgrade( "Upgrade_Nationalism" );
		if (nationalismTemplate != nullptr)
		{
			return player->hasUpgradeComplete( nationalismTemplate );
		}
	}
	return false;
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
Bool AIUpdateInterface::hasFanaticism() const
{
	if (const Player *player = getObject()->getControllingPlayer())
	{
		///@todo Find a better way to represent fanaticism without hard coding here (MAL)
		static const UpgradeTemplate *fanaticismTemplate = TheUpgradeCenter->findUpgrade( "Upgrade_Fanaticism" );
		if (fanaticismTemplate != nullptr)
		{
			return player->hasUpgradeComplete( fanaticismTemplate );
		}
	}
	return false;
}

// ------------------------------------------------------------------------------------------------
// TheSuperHackers @refactor The implementation has been improved and simplified.
// ------------------------------------------------------------------------------------------------
void AIUpdateInterface::evaluateMoraleBonus( Bool inHorde, Bool allowNationalism, HordeActionType type )
{
#ifdef ALLOW_DEMORALIZE

	// if we are demoralized, then we can not have horde and nationalism effects
	if( isDemoralized() )
	{
		Object *us = getObject();

		// demoralized
		us->setWeaponBonusCondition( WEAPONBONUSCONDITION_DEMORALIZED );

		// we cannot have horde bonuses
		us->clearWeaponBonusCondition( WEAPONBONUSCONDITION_HORDE );
		us->clearWeaponBonusCondition( WEAPONBONUSCONDITION_NATIONALISM );
		us->clearWeaponBonusCondition( WEAPONBONUSCONDITION_FANATICISM );

		Drawable *draw = us->getDrawable();
		if( draw && !us->isKindOf( KINDOF_PORTABLE_STRUCTURE ) )
		{
			draw->setTerrainDecal(TERRAIN_DECAL_DEMORALIZED);
		}

		return;
	}

	// demoralized
	us->clearWeaponBonusCondition( WEAPONBONUSCONDITION_DEMORALIZED );

#endif // ALLOW_DEMORALIZE

	//Lorenzen temporarily disabled, since it fights with the horde buff
	//Object *us = getObject();
	//Drawable *draw = us->getDrawable();
	//if ( draw && !us->isKindOf( KINDOF_PORTABLE_STRUCTURE ) )
	//	draw->setTerrainDecal(TERRAIN_DECAL_NONE);

	switch (type)
	{
	case HORDEACTION_HORDE:
		evaluateNationalismBonusClassic(inHorde, allowNationalism);
		break;

#if !RETAIL_COMPATIBLE_CRC
	case HORDEACTION_HORDE_FIXED:
		evaluateNationalismBonus(inHorde, allowNationalism);
		break;
#endif
	}
}

// ------------------------------------------------------------------------------------------------
// TheSuperHackers @info The classic Nationalism Bonus implementation.
// Is not great, because Nationalism and Fanaticism bonuses are not disabled when leaving the horde.
// ------------------------------------------------------------------------------------------------
void AIUpdateInterface::evaluateNationalismBonusClassic( Bool inHorde, Bool allowNationalism )
{
	Object *us = getObject();

	if( inHorde )
	{
		us->setWeaponBonusCondition( WEAPONBONUSCONDITION_HORDE );
	}
	else
	{
		us->clearWeaponBonusCondition( WEAPONBONUSCONDITION_HORDE );
	}

	if( allowNationalism && hasNationalism() )
	{
		us->setWeaponBonusCondition( WEAPONBONUSCONDITION_NATIONALISM );

		if ( hasFanaticism() )
		{
			us->setWeaponBonusCondition( WEAPONBONUSCONDITION_FANATICISM );
		}
		else
		{
			us->clearWeaponBonusCondition( WEAPONBONUSCONDITION_FANATICISM );
		}
	}
	else
	{
		us->clearWeaponBonusCondition( WEAPONBONUSCONDITION_NATIONALISM );
	}
}

// ------------------------------------------------------------------------------------------------
// TheSuperHackers @bugfix The fixed Nationalism Bonus implementation.
// Nationalism and Fanaticism are now tied to the horde status.
// And Fanaticism is no longer dependent on Nationalism.
// ------------------------------------------------------------------------------------------------
void AIUpdateInterface::evaluateNationalismBonus( Bool inHorde, Bool allowNationalism )
{
	Object *us = getObject();

	if( inHorde )
	{
		us->setWeaponBonusCondition( WEAPONBONUSCONDITION_HORDE );

		if( allowNationalism && hasNationalism() )
		{
			us->setWeaponBonusCondition( WEAPONBONUSCONDITION_NATIONALISM );
		}

		if( allowNationalism && hasFanaticism() )
		{
			us->setWeaponBonusCondition( WEAPONBONUSCONDITION_FANATICISM );
		}
	}
	else
	{
		us->clearWeaponBonusCondition( WEAPONBONUSCONDITION_HORDE );
		us->clearWeaponBonusCondition( WEAPONBONUSCONDITION_NATIONALISM );
		us->clearWeaponBonusCondition( WEAPONBONUSCONDITION_FANATICISM );
	}
}

#ifdef ALLOW_DEMORALIZE
// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void AIUpdateInterface::setDemoralized( UnsignedInt durationInFrames )
{
	UnsignedInt prevDemoralizedFrames = m_demoralizedFramesLeft;

	// overwrite the previous demoralized time left
	m_demoralizedFramesLeft = durationInFrames;

	// if we turned on or turned off we need to re-evaluate our bonus conditions
	if( (prevDemoralizedFrames == 0 && m_demoralizedFramesLeft > 0) ||
			(prevDemoralizedFrames > 0 && m_demoralizedFramesLeft == 0) )
	{
		// evaluate demoralization, nationalism, and horde effect as they are all intertwined
		Object *us = getObject();
		for( BehaviorModule** u = us->getBehaviorModules(); *u; ++u )
		{
			if ( HordeUpdateInterface *hui = (*u)->getHordeUpdateInterface() )
			{
				evaluateMoraleBonus( hui->isInHorde(), hui->isAllowedNationalism(), hui->getHordeActionType() );
			}
		}
	}
}
#endif

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void AIUpdateInterface::privateCommandButton( const CommandButton *commandButton, CommandSourceType cmdSource )
{
	if( !commandButton )
	{
		return;
	}

	if (getObject()->isKindOf(KINDOF_PROJECTILE))
		return;

	//First of all, it's quite possible to get this far with an object incapable of performing such a task. Scripts will have
	//entire teams of multiple unit types and want to order units to do something... if they can, great.. if not, ignore.
	Object *owner = getObject();
	if( owner )
	{
		AIUpdateInterface *ai = owner->getAI();
		if( ai )
		{
			//Make sure the owner has the same command button.
			const CommandSet *commandSet = TheControlBar->findCommandSet( owner->getCommandSetString() );
			if( commandSet )
			{
				for( int i = 0; i < MAX_COMMANDS_PER_SET; i++ )
				{
					const CommandButton *aCommandButton = commandSet->getCommandButton(i);
					if( commandButton == aCommandButton )
					{
						//We found the matching command button so now order the unit to do what the button wants.
						switch( commandButton->getCommandType() )
						{
							//ONLY NO TARGET VIA AI BUTTONS NEED BE IMPLEMENTED HERE!
							case GUI_COMMAND_STOP:
								ai->aiIdle( cmdSource );
								break;
							default:
								if( owner->getName().isNotEmpty() )
								{
									DEBUG_CRASH( ("AIUpdate::privateCommandButton() -- unit %s ('%s'), command %s not implemented.",
										owner->getTemplate()->getName().str(), owner->getName().str(), commandButton->getTextLabel().str() ) );
								}
								else
								{
									DEBUG_CRASH( ("AIUpdate::privateCommandButton() -- unit %s, command %s not implemented.",
										owner->getTemplate()->getName().str(), commandButton->getTextLabel().str() ) );
								}
						}
					}
				}
			}
		}
	}
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void AIUpdateInterface::privateCommandButtonPosition( const CommandButton *commandButton, const Coord3D *pos, CommandSourceType cmdSource )
{
	if( !commandButton )
	{
		return;
	}

	if (getObject()->isKindOf(KINDOF_PROJECTILE))
		return;

	//First of all, it's quite possible to get this far with an object incapable of performing such a task. Scripts will have
	//entire teams of multiple unit types and want to order units to do something... if they can, great.. if not, ignore.
	Object *owner = getObject();
	if( owner )
	{
		AIUpdateInterface *ai = owner->getAI();
		if( ai )
		{
			//Make sure the owner has the same command button.
			const CommandSet *commandSet = TheControlBar->findCommandSet( owner->getCommandSetString() );
			if( commandSet )
			{
				for( int i = 0; i < MAX_COMMANDS_PER_SET; i++ )
				{
					const CommandButton *aCommandButton = commandSet->getCommandButton(i);
					if( commandButton == aCommandButton )
					{
						//We found the matching command button so now order the unit to do what the button wants.
						switch( commandButton->getCommandType() )
						{
							//LOCATION BASED COMMANDS ONLY VIA AI
							case GUI_COMMAND_NONE:
							default:
								if( owner->getName().isNotEmpty() )
								{
									DEBUG_CRASH( ("AIUpdate::privateCommandButtonPosition() -- unit %s ('%s'), command %s not implemented.",
										owner->getTemplate()->getName().str(), owner->getName().str(), commandButton->getTextLabel().str() ) );
								}
								else
								{
									DEBUG_CRASH( ("AIUpdate::privateCommandButtonPosition() -- unit %s, command %s not implemented.",
										owner->getTemplate()->getName().str(), commandButton->getTextLabel().str() ) );
								}
								break;
						}
					}
				}
			}
		}
	}
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void AIUpdateInterface::privateCommandButtonObject( const CommandButton *commandButton, Object *obj, CommandSourceType cmdSource )
{
	if( !commandButton || !obj )
		return;

	if (getObject()->isKindOf(KINDOF_PROJECTILE))
		return;

	//First of all, it's quite possible to get this far with an object incapable of performing such a task. Scripts will have
	//entire teams of multiple unit types and want to order units to do something... if they can, great.. if not, ignore.
	Object *owner = getObject();
	if( owner )
	{
		AIUpdateInterface *ai = owner->getAI();
		//Make sure the owner has the same command button.
		const CommandSet *commandSet = TheControlBar->findCommandSet( owner->getCommandSetString() );
		if( commandSet )
		{
			for( int i = 0; i < MAX_COMMANDS_PER_SET; i++ )
			{
				const CommandButton *aCommandButton = commandSet->getCommandButton(i);
				if( commandButton == aCommandButton )
				{
					//We found the matching command button so now order the unit to do what the button wants.
					switch( commandButton->getCommandType() )
					{
						//OBJECT BASED COMMANDS ONLY VIA AI
						case GUI_COMMAND_COMBATDROP:
							if( ai )
							{
								ai->aiCombatDrop( obj, *(obj->getPosition()), cmdSource );
							}
							break;
						default:
						{
							AsciiString myName = owner->getTemplate()->getName().str();
							AsciiString myNickname;
							AsciiString targetName = obj->getTemplate()->getName().str();
							AsciiString targetNickname;
							if( owner->getName().isNotEmpty() )
							{
								myNickname.format( "('%s')", owner->getName().str() );
							}
							if( obj->getName().isNotEmpty() )
							{
								targetNickname.format( "('%s')", obj->getName().str() );
							}

							DEBUG_CRASH( ("AIUpdate::privateCommandButtonPosition() -- unit %s %s, command %s at unit %s %s not implemented.",
								myName.str(), myNickname.str(), commandButton->getTextLabel().str(), targetName.str(), targetNickname.str() ) );
						}
					}
				}
			}
		}
	}
}

// ------------------------------------------------------------------------------------------------
AIGroup *AIUpdateInterface::getGroup()
{
	return getObject()->getGroup();
}


///////////////////////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////

// ------------------------------------------------------------------------------------------------
/** CRC */
// ------------------------------------------------------------------------------------------------
void AIUpdateInterface::crc( Xfer *x )
{
	CRCGEN_LOG(("AIUpdateInterface::crc() begin - %8.8X", ((XferCRC *)x)->getCRC()));
	// extend base class
	UpdateModule::crc( x );

	xfer(x);

	CRCGEN_LOG(("AIUpdateInterface::crc() end - %8.8X", ((XferCRC *)x)->getCRC()));

}

// ------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version, contains specific surrender and demoralize variables
	* 2: Added m_demoralizedFramesLeft (behind ALLOW_DEMORALIZE)
	* 3: Removed lastFrameMoved and repulsorCountdown; removed surrender and demoralize variables
	* 4: Read m_curLocomotorSet from ini
	* 5: TheSuperHackers @fix Fixed out-of-bounds xfer of m_guardTargetType
	*/
// ------------------------------------------------------------------------------------------------
void AIUpdateInterface::xfer( Xfer *xfer )
{
  // version
#if RETAIL_COMPATIBLE_CRC || RETAIL_COMPATIBLE_XFER_SAVE
	XferVersion currentVersion = 4;
#else
	XferVersion currentVersion = 5;
#endif
  XferVersion version = currentVersion;
  xfer->xferVersion( &version, currentVersion );

 // extend base class
  UpdateModule::xfer( xfer );

	xfer->xferUnsignedInt(&m_priorWaypointID);
	xfer->xferUnsignedInt(&m_currentWaypointID);
	xfer->xferSnapshot(m_stateMachine);
	xfer->xferBool(&m_isAiDead);
	xfer->xferBool(&m_isRecruitable);

	xfer->xferUnsignedInt(&m_nextEnemyScanTime);
	xfer->xferObjectID(&m_currentVictimID);
	xfer->xferReal(&m_desiredSpeed);
	xfer->xferUser(&m_lastCommandSource, sizeof(m_lastCommandSource));

	if (version < 5)
	{
		// TheSuperHackers @fix The original code effectively accessed m_guardTargetType[0], [1], [1], [2].
		// The last one is out-of-bounds and points to m_locationToGuard.
		static_assert(sizeof(m_locationToGuard) >= sizeof(m_guardTargetType[2]), "Xfer size must not exceed variable size");

		xfer->xferUser(&m_guardTargetType[0], sizeof(m_guardTargetType));
		xfer->xferUser(&m_guardTargetType[1], sizeof(m_guardTargetType[1]));
		xfer->xferUser(&m_locationToGuard, sizeof(m_guardTargetType[2]));
	}
	else
	{
		xfer->xferUser(m_guardTargetType, sizeof(m_guardTargetType));
	}

	xfer->xferCoord3D(&m_locationToGuard);

	xfer->xferObjectID(&m_objectToGuard);

	AsciiString triggerName;
	if (m_areaToGuard) triggerName = m_areaToGuard->getTriggerName();
	xfer->xferAsciiString(&triggerName);
	if (xfer->getXferMode() == XFER_LOAD)
	{
		if (triggerName.isNotEmpty()) {
			m_areaToGuard = TheTerrainLogic->getTriggerAreaByName(triggerName);
		}
	}

	AsciiString attackName;
	if (m_attackInfo) attackName = m_attackInfo->getName();
	xfer->xferAsciiString(&attackName);
	if (xfer->getXferMode() == XFER_LOAD)
	{
		if (attackName.isNotEmpty()) {
			m_attackInfo = TheScriptEngine->getAttackInfo(attackName);
		}
	}

	xfer->xferInt(&m_waypointCount);
	if (m_waypointCount<0 || m_waypointCount>MAX_WAYPOINTS) {
		DEBUG_CRASH(("Invalid waypoint count %d, max = %d", m_waypointCount, MAX_WAYPOINTS));
		throw SC_INVALID_DATA;
	}
	Int i;
	for (i=0; i<m_waypointCount; i++) {
		xfer->xferCoord3D(&m_waypointQueue[i]);
	}
	xfer->xferInt(&m_waypointIndex);
	xfer->xferBool(&m_executingWaypointQueue);

	UnsignedInt id = INVALID_WAYPOINT_ID;
	if (m_completedWaypoint) {
		id = m_completedWaypoint->getID();
	}
	xfer->xferUnsignedInt(&id);
	if (xfer->getXferMode() == XFER_LOAD)
	{
		m_completedWaypoint = TheTerrainLogic->getWaypointByID(id);
	}

	xfer->xferBool(&m_waitingForPath);
	Bool gotPath = (m_path != nullptr);
	xfer->xferBool(&gotPath);
	if (xfer->getXferMode() == XFER_LOAD)	{
		if (gotPath) {
			m_path = newInstance(Path);
		}
	}
	if (gotPath) {
		xfer->xferSnapshot(m_path);
	}
	xfer->xferObjectID(&m_requestedVictimID);
	xfer->xferCoord3D(&m_requestedDestination);
	xfer->xferCoord3D(&m_requestedDestination2);

	// Not needed - we will recompute paths on load.
	//xfer->xferUnsignedInt(&m_pathTimestamp);

	xfer->xferObjectID(&m_ignoreObstacleID);
	xfer->xferReal(&m_pathExtraDistance);
	xfer->xferICoord2D(&m_pathfindGoalCell);
	xfer->xferICoord2D(&m_pathfindCurCell);

	// Not needed - jba.
	//Int					m_blockedFrames;						///< Number of frames we've been blocked.
	//Real				m_curMaxBlockedSpeed;				///< Max speed we can have and not run into blocking things.
	//Bool				m_isBlocked;
	//Bool				m_isBlockedAndStuck;				///< True if we are stuck & need to recompute path.
	//Bool				m_isInUpdate;
	//Bool				m_fixLocoInPostProcess;

	xfer->xferUnsignedInt(&m_ignoreCollisionsUntil);
	xfer->xferUnsignedInt(&m_queueForPathFrame);
	xfer->xferCoord3D(&m_finalPosition);
	xfer->xferBool(&m_doFinalPosition);
	xfer->xferBool(&m_isAttackPath);
	xfer->xferBool(&m_isFinalGoal);
	xfer->xferBool(&m_isApproachPath);
	xfer->xferBool(&m_isSafePath);
	xfer->xferBool(&m_movementComplete);
	xfer->xferBool(&m_isSafePath);
	xfer->xferBool(&m_upgradedLocomotors);
	xfer->xferBool(&m_canPathThroughUnits);
	xfer->xferBool(&m_randomlyOffsetMoodCheck);
	xfer->xferObjectID(&m_repulsor1);
	xfer->xferObjectID(&m_repulsor2);

	if (version < 3)
	{
		Int lastFrameMoved = 0;
		xfer->xferInt(&lastFrameMoved);
	}

	xfer->xferObjectID(&m_moveOutOfWay1);
	xfer->xferObjectID(&m_moveOutOfWay2);

	if (xfer->getXferMode() == XFER_LOAD && version < 4)
	{
		// Read in from .ini
		//LocomotorSet			m_locomotorSet;
		AsciiString setName;
		if (m_curLocomotorSet > LOCOMOTORSET_INVALID && m_curLocomotorSet < LOCOMOTORSET_COUNT)
			setName = TheLocomotorSetNames[m_curLocomotorSet];

		xfer->xferAsciiString(&setName);

		if (setName.isNotEmpty())
			m_curLocomotorSet = (LocomotorSetType)INI::scanIndexList(setName.str(), TheLocomotorSetNames);

		m_fixLocoInPostProcess = TRUE;
	}
	else
	{
		if (xfer->getXferMode() == XFER_LOAD)
		{
			// our ctor choose a NORMAL set for us. it's simpler
			// to simply clear out whatever we have here and allow
			// xferSelfAndCurLocoPtr() to continue to require a pristine,
			// empty set. (srj)
			m_locomotorSet.clear();
			m_curLocomotor = nullptr;
		}
		m_locomotorSet.xferSelfAndCurLocoPtr(xfer, &m_curLocomotor);
		xfer->xferUser(&m_curLocomotorSet, sizeof(m_curLocomotorSet));
	}

	xfer->xferUser(&m_locomotorGoalType, sizeof(m_locomotorGoalType));
	xfer->xferCoord3D(&m_locomotorGoalData);

	for (i=0; i<MAX_TURRETS; i++) {
		// OpenCNC (E254, SLOT_TURRET_AIM) a slot turret in version 15 up only (a save from before has none: it stays as made)
		if (m_turretAI[i] && !m_turretAI[i]->isRA3SlotTurret()) {
			xfer->xferSnapshot(m_turretAI[i]);
		}
	}
	xfer->xferUser(&m_turretSyncFlag, sizeof(m_turretSyncFlag));
	xfer->xferUser(&m_attitude, sizeof(m_attitude));

	xfer->xferUnsignedInt(&m_nextMoodCheckTime);
	if (version == 1)
	{
		// surrender + demoralize
#ifdef ALLOW_DEMORALIZE
		xfer->xferUnsignedInt(&m_demoralizedFramesLeft);
#else
		UnsignedInt demoralizedFramesLeft = 0;
		xfer->xferUnsignedInt(&demoralizedFramesLeft);
#endif
#ifdef ALLOW_SURRENDER
		xfer->xferUnsignedInt(&m_surrenderedFramesLeft);
		xfer->xferInt(&m_surrenderedPlayerIndex);
#else
		UnsignedInt surrenderedFramesLeft = 0;
		Int surrenderedPlayerIndex = 0;
		xfer->xferUnsignedInt(&surrenderedFramesLeft);
		xfer->xferInt(&surrenderedPlayerIndex);
#endif
	}
	else if (version == 2)
	{
#ifdef ALLOW_SURRENDER
		DEBUG_CRASH(("fix me ALLOW_SURRENDER"));	// should not happen
#endif
		// demoralize only
#ifdef ALLOW_DEMORALIZE
		xfer->xferUnsignedInt(&m_demoralizedFramesLeft);
#else
		UnsignedInt tmp0 = 0;
		xfer->xferUnsignedInt(&tmp0);
#endif
	}
	else
	{
		// else no surrender or demoralize
#ifdef ALLOW_SURRENDER
		DEBUG_CRASH(("fix me ALLOW_SURRENDER"));	// should not happen
#endif
#ifdef ALLOW_DEMORALIZE
		DEBUG_CRASH(("fix me ALLOW_DEMORALIZE"));	// should not happen
#endif
	}

	xfer->xferObjectID(&m_crateCreated);
	if (version < 3)
	{
		Int repulsorCountdown = 0;
		xfer->xferInt(&repulsorCountdown);
	}
}

// ------------------------------------------------------------------------------------------------
/** Load post process */
// ------------------------------------------------------------------------------------------------
void AIUpdateInterface::loadPostProcess()
{
	UpdateModule::loadPostProcess();

	if (m_fixLocoInPostProcess && m_curLocomotorSet!=LOCOMOTORSET_INVALID)
	{
		m_fixLocoInPostProcess = FALSE;

		LocomotorSetType lst = m_curLocomotorSet;
		// Set the current to invalid, because chooseLocomotorSet aborts if it is already set to the desired value.
		m_curLocomotorSet = LOCOMOTORSET_INVALID;
		chooseLocomotorSet(lst);
	}

	if (!isMoving()) {
		m_pathfindGoalCell.x = -1;
		m_pathfindGoalCell.y = -1;
		TheAI->pathfinder()->updateGoal(getObject(), getObject()->getPosition(), getObject()->getLayer());
		m_pathfindCurCell.x = -1;
		m_pathfindCurCell.y = -1;
		TheAI->pathfinder()->updatePos(getObject(), getObject()->getPosition());
	}	else {
		if (m_pathfindGoalCell.x >= 0 && m_pathfindGoalCell.y >= 0) {
			Coord3D goalPos;
			goalPos.x = m_pathfindGoalCell.x * PATHFIND_CELL_SIZE_F + PATHFIND_CELL_SIZE_F*0.5f;
			goalPos.y = m_pathfindGoalCell.y * PATHFIND_CELL_SIZE_F + PATHFIND_CELL_SIZE_F*0.5f;
			m_pathfindGoalCell.x = -1;
			m_pathfindGoalCell.y = -1;
			TheAI->pathfinder()->updateGoal(getObject(), &goalPos, getObject()->getLayer());
		}
	}

}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
Int AIUpdateInterface::friend_getWaypointGoalPathSize() const
{
			//
			// it is VERY IMPORTANT to check for the current state type as being follow-path,
			// because "getGoalPath" and friends are used for other things (eg, jet takeoff and landing).
			// if you don't do this check, you will end up with really bizarre behavior in obscure jet-related
			// cases, and our users will all laugh at us.
			//
			// the goalpath should really be completely private, but at this point, this ugly scheme
			// has to be lived with. (srj)
			//
	if (getAIStateType() != AI_FOLLOW_PATH)
		return 0;

	return getStateMachine()->getGoalPathSize();
}

// ------------------------------------------------------------------------------------------------
Bool AIUpdateInterface::hasLocomotorForSurface(LocomotorSurfaceType surfaceType)
{
	LocomotorSurfaceTypeMask surfaceMask = (LocomotorSurfaceTypeMask)surfaceType;
	if (m_locomotorSet.findLocomotor(surfaceMask))
		return TRUE;
	else
		return FALSE;
}

