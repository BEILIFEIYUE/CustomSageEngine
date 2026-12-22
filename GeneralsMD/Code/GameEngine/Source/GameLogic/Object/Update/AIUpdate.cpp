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
#include "GameLogic/Module/RA3LiftObjectUpdate.h"
#include "GameLogic/Module/RA3PlayerPowers.h"	// OpenCNC (rules 4, E236 12-12, L5 9-5 STRAFE_NOIDLE)
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/ProneUpdate.h"
#include "GameLogic/Module/DeliverPayloadAIUpdate.h"
#include "GameLogic/Module/HackInternetAIUpdate.h"
#include "GameLogic/Module/HordeUpdate.h"
#include "GameLogic/Module/JetAIUpdate.h"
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
	m_ra3MachineMode = -1;
	m_ra3IdleScanDelay = -1.0f;	// (S-C3) none given
	m_ra3ReacquireDelay = 60.0f;	// (the XSD's defaults)
	m_ra3StartupDelay = 0.0f;
	m_ra3SympathyRange = 0.0f;
	m_ra3CanPickDynamicTargets = TRUE;
	m_ra3CanPickDynamicTargetType = 8;	// ALWAYS
	m_ra3CanAutoAcquireNonAutoAcquirable = FALSE;	// (the auto-acquire KindOf package)
	m_ra3FirstAIModule = FALSE;	// (rules 4, E168 12-06, FIRSTMODULE)
	m_ra3RotateToTarget = FALSE;	// (rules 4 in use, E254 12-14, ROTATE_AIM: the XSD's default)
	m_ra3NoChooser = FALSE;	// (rules 4 in use, E267 12-16, AIM_HELD_SLOT: R52A-24)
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
/// (rules 4, S-C3) CanPickDynamicTargetType's flags (Red Alert 3's TargetChooserDynamicTargetFlag, in its order)
static const char *const TheRA3DynamicTargetTypeNames[] = { "NEVER", "ATTACK_MOVE", "AGGRESSIVE_STANCE", "ALWAYS", nullptr };

/*static*/ void AIUpdateModuleData::buildFieldParse(MultiIniFieldParse& p)
{
  ModuleData::buildFieldParse(p);

	static const FieldParse dataFieldParse[] =
	{
		{ "Turret",											AIUpdateModuleData::parseTurret,	nullptr, offsetof(AIUpdateModuleData, m_turretData[0]) },
		{ "AltTurret",									AIUpdateModuleData::parseTurret,	nullptr, offsetof(AIUpdateModuleData, m_turretData[1]) },
		// OpenCNC (rules 4 in use, E254 12-14, SLOT_TURRET_AIM) a Red Alert 3 object's third turret slot's own turret (the importer's)
		{ "RA3Turret3",									AIUpdateModuleData::parseTurret,	nullptr, offsetof(AIUpdateModuleData, m_turretData[TURRET_RA3_THIRD]) },
		{ "RA3Turret4",									AIUpdateModuleData::parseTurret,	nullptr, offsetof(AIUpdateModuleData, m_turretData[TURRET_RA3_4]) },
		{ "RA3Turret5",									AIUpdateModuleData::parseTurret,	nullptr, offsetof(AIUpdateModuleData, m_turretData[TURRET_RA3_5]) },
		{ "RA3Turret6",									AIUpdateModuleData::parseTurret,	nullptr, offsetof(AIUpdateModuleData, m_turretData[TURRET_RA3_6]) },
		{ "RA3Turret7",									AIUpdateModuleData::parseTurret,	nullptr, offsetof(AIUpdateModuleData, m_turretData[TURRET_RA3_7]) },
		{ "RA3Turret8",									AIUpdateModuleData::parseTurret,	nullptr, offsetof(AIUpdateModuleData, m_turretData[TURRET_RA3_8]) },
		{ "RA3Turret9",									AIUpdateModuleData::parseTurret,	nullptr, offsetof(AIUpdateModuleData, m_turretData[TURRET_RA3_9]) },
		{ "AutoAcquireEnemiesWhenIdle", INI::parseBitString32, TheAutoAcquireEnemiesNames, offsetof(AIUpdateModuleData, m_autoAcquireEnemiesWhenIdle) },
		{ "MoodAttackCheckRate",				INI::parseDurationUnsignedInt,		nullptr, offsetof(AIUpdateModuleData, m_moodAttackCheckRate) },
#ifdef ALLOW_SURRENDER
		{ "SurrenderDuration",					INI::parseDurationUnsignedInt,		nullptr, offsetof(AIUpdateModuleData, m_surrenderDuration) },
#endif
    { "ForbidPlayerCommands",				INI::parseBool,										nullptr, offsetof(AIUpdateModuleData, m_forbidPlayerCommands) },
    { "TurretsLinked",							INI::parseBool,										nullptr, offsetof( AIUpdateModuleData, m_turretsLinked ) },
		{ "RA3MachineMode",							INI::parseInt,										nullptr, offsetof( AIUpdateModuleData, m_ra3MachineMode ) },
		// (rules 4, S-C3) the target chooser's (SageObjectImport; AIUpdateInterface::ra3ScanTimerOn / ra3MayPickDynamic)
		{ "RA3IdleScanDelay",						INI::parseReal,										nullptr, offsetof( AIUpdateModuleData, m_ra3IdleScanDelay ) },
		{ "RA3ReacquireDelay",					INI::parseReal,										nullptr, offsetof( AIUpdateModuleData, m_ra3ReacquireDelay ) },
		{ "RA3StartupDelay",						INI::parseReal,										nullptr, offsetof( AIUpdateModuleData, m_ra3StartupDelay ) },
		{ "RA3SympathyRange",						INI::parseReal,										nullptr, offsetof( AIUpdateModuleData, m_ra3SympathyRange ) },
		{ "RA3CanPickDynamicTargets",		INI::parseBool,										nullptr, offsetof( AIUpdateModuleData, m_ra3CanPickDynamicTargets ) },
		{ "RA3CanPickDynamicTargetType",	INI::parseBitString32,						TheRA3DynamicTargetTypeNames, offsetof( AIUpdateModuleData, m_ra3CanPickDynamicTargetType ) },
		{ "RA3CanAutoAcquireNonAutoAcquirable",	INI::parseBool,				nullptr, offsetof( AIUpdateModuleData, m_ra3CanAutoAcquireNonAutoAcquirable ) },
		{ "RA3FirstAIModule",						INI::parseBool,										nullptr, offsetof( AIUpdateModuleData, m_ra3FirstAIModule ) },	// (rules 4, E168 12-06, FIRSTMODULE)
		{ "RA3RotateToTargetWhenAiming",	INI::parseBool,									nullptr, offsetof( AIUpdateModuleData, m_ra3RotateToTarget ) },	// (rules 4 in use, E254 12-14, ROTATE_AIM)
		{ "RA3NoTargetChooser",	INI::parseBool,	nullptr, offsetof( AIUpdateModuleData, m_ra3NoChooser ) },	// (rules 4 in use, E267 12-16, AIM_HELD_SLOT)
		{ "RA3WeaponSetActiveWhenDisabled",	AIUpdateModuleData::parseRA3WeaponSetActive,	nullptr, 0 },	// (Uprising RU1-13)
		{ "RA3DefaultLocomotorSet",	INI::parseInt,	nullptr, offsetof( AIUpdateModuleData, m_ra3DefaultLocomotorSet ) },
		{ "RA3CanChaseAttack",	INI::parseBool,	nullptr, offsetof( AIUpdateModuleData, m_ra3CanChaseAttack ) },
		{ "RA3CheckVisionRange",	INI::parseBool,	nullptr, offsetof( AIUpdateModuleData, m_ra3CheckVisionRange ) },
		{ "RA3CanOnlyAttackTargetsInFront",	INI::parseBool,	nullptr, offsetof( AIUpdateModuleData, m_ra3CanOnlyAttackTargetsInFront ) },
		{ "RA3ComboLocoAttackDistance",	INI::parseReal,	nullptr, offsetof( AIUpdateModuleData, m_ra3ComboLocoAttackDistance ) },
		{ "RA3StopChaseDistance",	INI::parseReal,	nullptr, offsetof( AIUpdateModuleData, m_ra3StopChaseDistance ) },
		{ "RA3TargetingCompare",	INI::parseQuotedAsciiString,	nullptr, offsetof( AIUpdateModuleData, m_ra3CompareList ) },
		{ "RA3ObjectVisionRule",	AIUpdateModuleData::parseRA3VisionRule,	nullptr, 0 },
		{ nullptr, nullptr, nullptr, 0 }
	};
  p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
/*static*/ void AIUpdateModuleData::parseRA3VisionRule(INI* ini, void *instance, void * /*store*/, const void* /*userData*/)
{
	AIUpdateModuleData *self = static_cast<AIUpdateModuleData *>(instance);
	const char *multTok = ini->getNextTokenOrNull();
	if (multTok == nullptr)
		return;
	RA3VisionRangeRule rule;
	rule.mult = (Real)atof(multTok);
	rule.filter.parse(ini);
	self->m_ra3VisionRules.push_back(rule);
}

//-------------------------------------------------------------------------------------------------
/*static*/ void AIUpdateModuleData::parseRA3WeaponSetActive(INI* ini, void *instance, void * /*store*/, const void* /*userData*/)
{
	AIUpdateModuleData *self = static_cast<AIUpdateModuleData *>(instance);
	self->m_ra3WeaponSetActiveMask.clear();
	self->m_ra3WeaponSetActiveWhileBusy = FALSE;
	self->m_ra3HasWeaponSetActiveSpec = TRUE;
	for (const char *token = ini->getNextTokenOrNull(); token != nullptr; token = ini->getNextTokenOrNull())
	{
		if (stricmp(token, "NONE") == 0)
			continue;
		if (stricmp(token, "TEMPORARILY_BUSY") == 0)
		{
			self->m_ra3WeaponSetActiveWhileBusy = TRUE;
			continue;
		}
		Int bit = DisabledMaskType::getSingleBitFromName(token);
		if (bit < 0)
		{
			AsciiString full;
			full.format("DISABLED_%s", token);
			bit = DisabledMaskType::getSingleBitFromName(full.str());
		}
		if (bit >= 0)
			self->m_ra3WeaponSetActiveMask.set((DisabledType)bit, 1);
	}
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
	// OpenCNC (rules 4, F0): with fsm on, the machine of the object's game table (SageFsm) when it builds one here (F0: the neutral table, RA3StateMachine's states);
	// otherwise as before
	if (const SageFsm::GameTable *fsm = OpenCNCRules::fsmTable(getObject()))
		if (AIStateMachine *machine = SageFsm::makeMachine(fsm, SageFsm::SITE_UNIT, getObject(), getAIUpdateModuleData()->m_ra3MachineMode, "AIUpdateInterfaceMachine"))
			return machine;
	// OpenCNC (S2): Red Alert 3's units get their own machine (for now with exactly AIStateMachine's states)
	if (RA3StateMachine::usedFor(getObject()))
		return newInstance(RA3StateMachine)( getObject(), "AIUpdateInterfaceMachine");
	return newInstance(AIStateMachine)( getObject(), "AIUpdateInterfaceMachine");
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
	m_ra3LocomotorApplied = nullptr;
	m_curLocomotorSet = LOCOMOTORSET_INVALID;
	m_locomotorGoalType = NONE;
	m_locomotorGoalData.zero();
	for (i = 0; i < MAX_TURRETS; i++)
		m_turretAI[i] = nullptr;
	m_turretSyncFlag = TURRET_INVALID;
	m_attitude = ATTITUDE_NORMAL;
	m_allowedToChase = FALSE;
	m_ra3Stance = RA3_STANCE_GUARD;
	m_ra3ReverseMove = FALSE;
	m_ra3Mover = nullptr;
	m_ra3HasFinalFacing = FALSE;
	m_ra3FinalFacing = 0;
	m_ra3GuardPoint.zero();
	m_ra3DupPos.zero();	// (S-B)
	m_nextMoodCheckTime = 0;
	m_ra3ReacqDue = 0;	// (S-C3)
	m_ra3IdleFrames = ~0u;
	m_ra3ReacqFrames = 0;
	m_ra3ScanBase = TheGameLogic ? TheGameLogic->getFrame() + 1 : 1;	// (R35-12 (c): 7B71A0 wakes the AI at now + 1)
	m_ra3FrozenSince = ~0u;
	m_ra3SympathyTarget = FALSE;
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
	m_ra3MoveEndKeep = FALSE;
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
	m_ra3PathPartial = FALSE;	// OpenCNC (P0-5 path cap)
	m_ra3ExtendNow = FALSE;	// (round 25 C b4)
	m_ra3Extending = FALSE;
	m_ra3ExtendCount = 0;	// (e10_perf)
	m_ra3PathFromSearch = FALSE;
	m_ra3ExtendGoal.set(0.0f, 0.0f, 0.0f);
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
/// OpenCNC (P-D (4) EMPTYPATH; r31_results_B_p3.md 31.1.12, E1 + E2: 70D310 gp27.c 7113-7180) GGC_RA3_EMPTYPATH_OLD=1: an
/// empty delivery drops the path in hand, as before (computePath)
static Bool ra3EmptyPathOld()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_EMPTYPATH_OLD");
	return v != nullptr && v[0] == '1';
}
/// (P-D (4) EMPTYPATH) set by computePath: this request found none and the path in hand was kept (doPathfind reads it)
static Bool s_ra3EmptyKept = FALSE;
/// OpenCNC (rules 4, P2 LINE_NOW; the coordinator 11-22, the user 11-22 "as the original, the whole range"; IDA round 27
/// 786940 gp27.c 9890-10069, 7866A0, 70D310; round 18 801F90 / 7A9580, round 11 7A9510, E1; miner_issues_1122.md 8.1; t35d
/// 1922, E3): a move request (7A9580 -> 7A9510 -> 786940, called at once, in the commands as in the updates) whose line
/// goes through gets its straight path in the request (7866A0 -> 70D310), so 85's enter has its answer (7F51E0 -1) and
/// 37 / 86 follow in the same call (609B20); ours queued every request, and one asked in an object's update waited for
/// the frame's second batch, 85 seeing it the frame after (the miner's one-frame stop at each exit bone; DEFERRED 300).
/// 786940's tests before its query (ra3LineCase): the goal or the unit off the map: the straight path at once (the
/// pathfinder's extent: STAND-IN for 786940's map test; both off: Generals' quick path, as before); the unit's layer (the
/// object's +1108) or the goal's (85F8C0, getLayerForDestination) 2-15: no line query, queued; else the line query
/// (computePath's: 0x3E, 0x3C with AI+1084). computePath's straight branch takes the same tests, so what requestPath
/// serves at once is served without a search. Not here: a unit blocked and stuck (Generals' patch; 85 clears it only
/// after its request, friend_startingMove) and an extend (its seeded search) are queued as before, and requestPath's
/// three-frame wait (ra3QuickRepathWait, not in 7A9510 / 786940) comes first, as before. GGC_RA3_LINE_NOW_OLD=1: as before
enum { RA3_LINE_NONE = 0, RA3_LINE_QUERY = 1, RA3_LINE_OFFMAP = 2 };
static Int ra3LineCase( const Object *obj, const Coord3D *destination )
{
	Region3D extent;
	TheTerrainLogic->getMaximumPathfindExtent(&extent);
	if (!extent.containsWithin(destination->asCoord2D()) || !extent.containsWithin(obj->getPosition()->asCoord2D()))
		return RA3_LINE_OFFMAP;
	const Int mine = (Int)obj->getLayer();
	const Int goal = (Int)TheTerrainLogic->getLayerForDestination(destination);
	if ((mine > LAYER_GROUND && mine <= LAYER_LAST) || (goal > LAYER_GROUND && goal <= LAYER_LAST))
		return RA3_LINE_NONE;
	return RA3_LINE_QUERY;
}
/// (P2 LINE_NOW) the doPathfind calls under way: a request asked for meanwhile is queued (as before)
static Int s_ra3InDoPathfind = 0;
/// (P2 LINE_NOW) the unit requestPath serves at once (computePath logs a mismatch: its line test refused)
static ObjectID s_ra3LineNowFor = INVALID_ID;
Bool AIUpdateInterface::ra3LineNowOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_LINE_NOW_OLD");
	return Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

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
	struct RA3InDoPathfind { RA3InDoPathfind() { ++s_ra3InDoPathfind; } ~RA3InDoPathfind() { --s_ra3InDoPathfind; } } ra3InDoPathfind;
	// OpenCNC (P0-5 path cap): an extend (ra3MaybeExtendPath) is for computePath below only
	const Bool ra3Extend = m_ra3Extending;
	m_ra3Extending = FALSE;
	// (e10_perf; r29 A 29.1.1 (4), E1: 6B4830 ++req+152) the request's extend count for 6B1820 (Pathfinder::ra3SetExtendCount)
	m_ra3ExtendCount = ra3Extend ? m_ra3ExtendCount + 1 : 0;
	TheAI->pathfinder()->ra3SetExtendCount( m_ra3ExtendCount );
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
	m_ra3Extending = ra3Extend;	// OpenCNC (P0-5 path cap)
	computePath(pathfinder, &m_requestedDestination);
	m_ra3Extending = FALSE;
	// (P0-5 path cap, rules 4) a partial path places no goal claim (70D310: 6988B0 false); the claim made as it was asked
	// for stays. (P-D (4) EMPTYPATH) nor an empty delivery that kept the path in hand (70D310 claims with a path only)
	if (m_isFinalGoal && isDoingGroundMovement() && getPath() && !m_ra3PathPartial && !s_ra3EmptyKept) {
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
/// OpenCNC (P0-5 path cap, rules 4; IDA round 23 23.1: ring 1 -> 70D950 -> 6B4830, E1): a partial path (computePath:
/// Red Alert 3's search cap cut it, m_ra3PathPartial) is not searched on: the same request is made again from where the
/// unit is ("extend": 6B4830 copies the path's request, ++req+152, puts the object's position as its start and swaps the
/// new path into the old one). When: who pushes ring 1 is not known (E0); ours when less than RA3_PATH_EXTEND_DIST of
/// the partial path is left. Queued as any request (the frame's budget holds it back, as it holds back ring 1); the old
/// path stays until the new one is there (computePath, m_ra3Extending), and is kept, then complete, when none is found.
/// Red Alert 3's 86 and Generals' move do not end on a partial path (they wait for the extend)
/// (aiwalls step 6, round 24 C 24.4.1 (7): 69D770 -> 698960, the path not complete (6988B0) and 600 or less of it left
/// -> ring 1; E0 from round 23's pth23.c, its caller E1 in hp24) RA3_PATH_EXTEND_DIST24; GGC_RA3_EXTEND600_OLD=1 (or
/// GGC_RA3_HIER24_OLD=1): 4 cells, as before
static const Real RA3_PATH_EXTEND_DIST = 4.0f * PATHFIND_CELL_SIZE_F;
static const Real RA3_PATH_EXTEND_DIST24 = 600.0f;
/// OpenCNC (push E change 1, round 25 A 25.1.5 (1), E1: 68C720) a path's length left as Red Alert 3 measures it: from pos
/// along the optimized chain to its end, each piece max(|dx|, |dy|) + min / 4; segStart: the node the piece nearest to pos
/// starts at (the first such on a tie)
static Real ra3PathLeft(Path *path, const Coord3D &pos, PathNode **segStart)
{
	PathNode *first = path->getFirstNode();
	if (segStart != nullptr)
		*segStart = first;
	if (first == nullptr)
		return 0.0f;
	PathNode *best = first;
	Real bestD2 = 1.0e30f;
	for (PathNode *a = first; a != nullptr; )
	{
		PathNode *b = a->getNextOptimized() != nullptr ? a->getNextOptimized() : a->getNext();
		if (b == nullptr)
			break;
		const Real abx = b->getPosition()->x - a->getPosition()->x, aby = b->getPosition()->y - a->getPosition()->y;
		const Real apx = pos.x - a->getPosition()->x, apy = pos.y - a->getPosition()->y;
		const Real len2 = abx * abx + aby * aby;
		Real t = len2 > 0.0f ? (apx * abx + apy * aby) / len2 : 0.0f;
		t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
		const Real ox = apx - t * abx, oy = apy - t * aby;
		const Real d2 = ox * ox + oy * oy;
		if (d2 < bestD2)
		{
			bestD2 = d2;
			best = a;
		}
		a = b;
	}
	if (segStart != nullptr)
		*segStart = best;
	PathNode *next = best->getNextOptimized() != nullptr ? best->getNextOptimized() : best->getNext();
	Coord3D at = pos;
	Real left = 0.0f;
	for (PathNode *n = next; n != nullptr; )
	{
		const Real dx = fabs(n->getPosition()->x - at.x), dy = fabs(n->getPosition()->y - at.y);
		left += dx > dy ? dx + 0.25f * dy : dy + 0.25f * dx;
		at = *n->getPosition();
		n = n->getNextOptimized() != nullptr ? n->getNextOptimized() : n->getNext();
	}
	return left;
}

/// OpenCNC (e5_r29; IDA round 29 A 29.1.1 (2), E1: 6B45F0's ring 1 -> 70D950 -> 6B4830) a cut route search's extend runs in
/// the pathfinder's ring 1 in the frame of the cut (Pathfinder::ra3Ring1Run), as a queued extend would (doPathfind), a
/// complete path's too (6D9200 pushes on the cut whatever the NORMAL search gave; 70D950 / 6B4830 extend any path)
Bool AIUpdateInterface::ra3RingExtendReady() const
{
	return m_path != nullptr && m_ra3ExtendNow && !m_waitingForPath && Pathfinder::ra3PathCapOn();
}
void AIUpdateInterface::ra3RunRingExtend( PathfindServicesInterface *pathfinder )
{
	m_ra3ExtendNow = FALSE;
	m_requestedDestination = m_ra3ExtendGoal;
	m_waitingForPath = TRUE;
	m_ra3Extending = TRUE;
	doPathfind(pathfinder);
}

Bool AIUpdateInterface::ra3Cursor600On() const
{
	const Bool extendOld = (GGC_LOGIC_ENV("GGC_RA3_EXTEND600_OLD") && GGC_LOGIC_ENV("GGC_RA3_EXTEND600_OLD")[0] == '1')
		|| (GGC_LOGIC_ENV("GGC_RA3_HIER24_OLD") && GGC_LOGIC_ENV("GGC_RA3_HIER24_OLD")[0] == '1');
	return Pathfinder::ra3SeedCursorOn() && !extendOld && !Pathfinder::ra3ExtendSeedOld() && Pathfinder::ra3E1R4(getObject())
		&& m_ra3Mover != nullptr && m_curLocomotor != nullptr && RA3Mover::handles(getObject(), m_curLocomotor);
}

void AIUpdateInterface::ra3PathStepped( Real speed )
{
	Path *path = m_path;
	if (path == nullptr || path->getFirstNode() == nullptr || !Pathfinder::ra3Rules4Game())
		return;
	const Bool seedOn = ra3Cursor600On();
	const Bool ring2On = Pathfinder::ra3Ring2CursorOn();
	if (!seedOn && !ring2On)
		return;	// (no reader of the cursor)
	Coord3D P;
	// (P-D PF-04) the curve in the path: one cursor, the mover's (its 691D70 point, then 69D770's node), not worked out again
	PathNode *moverNode = nullptr;
	Real moverT = 0.0f;
	if (m_ra3Mover != nullptr && m_ra3Mover->ra3CursorOnSource( path, moverNode, moverT, P ))
		path->ra3SetCursor( moverNode, moverT );
	else
	{
		path->ra3Lookahead( speed, P );
		path->ra3UpdateCursor( P, TRUE );
	}
	Real left = -1.0f;
	Bool r600 = FALSE;
	if (speed > 0.0f)
	{
		// 698960: not complete (6988B0 false: ours the partial path) and 600 or less from P on
		if (m_ra3PathPartial)
		{
			left = path->ra3LenFromCursor( P );
			r600 = left <= RA3_PATH_EXTEND_DIST24;
		}
		if (r600)
		{
			if (seedOn)
				ra3MaybeExtendPath( TRUE );
		}
		else if (ring2On && !path->ra3Ring2Done())
			TheAI->pathfinder()->ra3PushRing2Cursor( getObject()->getID() );
	}
	if (RA3Push::logs(getObject()))
	{
		// (diagnosis: prints only) P2, the point a step on from the new cursor (777DC0's step goal: not used, DEFERRED)
		Coord3D P2;
		path->ra3Lookahead( speed, P2 );
		const PathNode *c = path->ra3CursorNode();
		fprintf(stderr, "[cursor] f%u %u: speed %.2f P %.1f %.1f cursor %.1f %.1f t %.3f left %.1f%s P2 %.1f %.1f\n",
			TheGameLogic->getFrame(), (unsigned)getObject()->getID(), speed, P.x, P.y, c->getPosition()->x, c->getPosition()->y,
			path->ra3CursorT(), left, r600 ? " (600: extend)" : "", P2.x, P2.y);
	}
}

void AIUpdateInterface::ra3MaybeExtendPath( Bool fromCursor )
{
	if (m_path == nullptr || !m_isMoving || m_waitingForPath || m_locomotorGoalType != POSITION_ON_PATH
		|| !Pathfinder::ra3PathCapOn())
		return;
	// (e5_r29) in ring 1 (its extend this frame or the next): not asked again (692830: once in the ring)
	if (TheAI->pathfinder()->ra3InRing1(getObject()->getID()))
		return;
	const Bool extendOld = (GGC_LOGIC_ENV("GGC_RA3_EXTEND600_OLD") && GGC_LOGIC_ENV("GGC_RA3_EXTEND600_OLD")[0] == '1')
		|| (GGC_LOGIC_ENV("GGC_RA3_HIER24_OLD") && GGC_LOGIC_ENV("GGC_RA3_HIER24_OLD")[0] == '1');
	// (round 25 C b4, E1: 6D9200 -> ring 1) after a cut hierarchical search the extend is asked for at once, not near the
	// partial path's end (its search resumes: Pathfinder::m_ra3HierResume). (push E change 1, round 25 A 25.1.5 (1)) else
	// 600 left along the optimized chain as Red Alert 3 measures it (ra3PathLeft); GGC_RA3_EXTEND_SEED_OLD=1: the
	// locomotor's distance to the goal, as before
	// (the four-switch package B, T6-2; r32 B R32-06 2 / 5) a unit the new mover moves: its 600 rule is the move step's
	// (ra3PathStepped: from the lookahead point along the path from its cursor), not here; here then only the cut's at once
	if (fromCursor || m_ra3ExtendNow)
	{
	}
	else if (ra3Cursor600On())
		return;
	else if (!extendOld && !Pathfinder::ra3ExtendSeedOld() && Pathfinder::ra3E1R4(getObject()))
	{
		if (ra3PathLeft(m_path, *getObject()->getPosition(), nullptr) > RA3_PATH_EXTEND_DIST24)
			return;
	}
	else if (getLocomotorDistanceToGoal() > (extendOld ? RA3_PATH_EXTEND_DIST : RA3_PATH_EXTEND_DIST24))
		return;
	m_ra3ExtendNow = FALSE;
	m_requestedDestination = m_ra3ExtendGoal;
	m_waitingForPath = TRUE;
	m_ra3Extending = TRUE;
	if (!TheAI->pathfinder()->queueForPath(getObject()->getID()))
	{
		m_waitingForPath = FALSE;
		m_ra3Extending = FALSE;
		m_ra3PathPartial = FALSE;
	}
}

/* Requests a path to be found.  Note that if it is possible to do it without having to use the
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
	PerfStats::count(PerfStats::CNT_REQ_MOVE);	// (e14_s56) -perfReport (reads only)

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
	if (Pathfinder::ra3RepathNew() && m_path != nullptr && m_ra3Mover != nullptr)
	{
		const RA3MoverPath &mp = m_ra3Mover->getPath();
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
	if (atOnceLog && m_ra3PathAtOnce && m_pathTimestamp > TheGameLogic->getFrame()-3)
		fprintf(stderr, "[ra3guardreturn] f%u %s %u: back at once (the last path %d frames ago)\n", TheGameLogic->getFrame(),
			getObject()->getTemplate()->getName().str(), (unsigned)getObject()->getID(), (Int)(TheGameLogic->getFrame() - m_pathTimestamp));
	if (m_pathTimestamp > TheGameLogic->getFrame()-3 && !m_ra3PathAtOnce) {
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
	if (ra3LineNow())
	{
		if (RA3Push::logs(getObject()))
			fprintf(stderr, "[linenow] f%u %u %s: to %.1f %.1f: its line goes through, served at once\n", TheGameLogic->getFrame(),
				(unsigned)getObject()->getID(), getObject()->getTemplate()->getName().str(), m_requestedDestination.x, m_requestedDestination.y);
		s_ra3LineNowFor = getObject()->getID();
		const Bool served = TheAI->pathfinder()->ra3ServeNow(getObject()->getID());
		s_ra3LineNowFor = INVALID_ID;
		if (served)
			return;
	}
	TheAI->pathfinder()->queueForPath(getObject()->getID());

}

//-------------------------------------------------------------------------------------------------
/// OpenCNC (rules 4, P2 LINE_NOW: ra3LineCase's note) the request (m_requestedDestination, asked for now) goes straight through
/// as computePath would take it: its straight branch is ra3E1's (Pathfinder::ra3E1R4; the others search: navmesh, grid);
/// not blocked and stuck (Generals' patch), no extend (the seeded search), no goal claim to be moved in doPathfind first
/// (GGC_RA3_GOALCLAIM_EARLY_OLD=1); 786940's tests (ra3LineCase); the line query with computePath's ignored obstacle
/// (setIgnoreObstacleID) and req+56 (its RA3LineMovingScope: blocked before, with a path in hand). Not inside a doPathfind
Bool AIUpdateInterface::ra3LineNow()
{
	if (s_ra3InDoPathfind > 0 || !ra3LineNowOn() || !Pathfinder::ra3E1R4(getObject()))
		return FALSE;
	if (m_isBlockedAndStuck || m_ra3Extending)
		return FALSE;
	const Bool goalClaimOff = GGC_LOGIC_ENV("GGC_RA3_GOALCLAIM_OFF") && GGC_LOGIC_ENV("GGC_RA3_GOALCLAIM_OFF")[0] == '1';
	if (!goalClaimOff && ra3GoalClaimEarlyOld() && m_isFinalGoal && isDoingGroundMovement() && RA3Push::active(getObject()))
		return FALSE;
	const Int lineCase = ra3LineCase(getObject(), &m_requestedDestination);
	if (lineCase != RA3_LINE_QUERY)
		return lineCase == RA3_LINE_OFFMAP;
	Pathfinder *pf = TheAI->pathfinder();
	const ObjectID wasMoving = pf->ra3LineMovingId();
	const Bool lineMoving = !Pathfinder::ra3LineMovingOld() && m_ra3Push.blockCount > 0 && m_path != nullptr;
	pf->ra3SetLineMoving(lineMoving ? getObject()->getID() : INVALID_ID);
	pf->setIgnoreObstacleID(getIgnoredObstacleID());
	Bool passed = FALSE;
	// (rules 4, T38-1) AI+1084 as computePath's line query reads it (ra3Ai1084)
	const Bool through = pf->ra3LineQuery(getObject(), *getObject()->getPosition(), m_requestedDestination,
		ra3Ai1084() ? 0x3C : 0x3E, FALSE, &passed);
	pf->setIgnoreObstacleID(INVALID_ID);
	pf->ra3SetLineMoving(wasMoving);
	return through;
}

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
static Bool s_ra3MachineCreating = FALSE;
Bool AIUpdateInterface::ra3MachineCreating()
{
	return s_ra3MachineCreating;
}

//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::onObjectCreated()
{
	// create the behavior state machine.
	// can't do this in the ctor because makeStateMachine is a protected virtual func,
	// and overrides to virtual funcs don't exist in our ctor. (look it up.)
	if (m_stateMachine == nullptr)
	{
		m_stateMachine = makeStateMachine();
		static const Bool s_createOld = GGC_LOGIC_ENV("GGC_RA3_STANCE_ROOT_CREATE_OLD") && GGC_LOGIC_ENV("GGC_RA3_STANCE_ROOT_CREATE_OLD")[0] == '1';
		s_ra3MachineCreating = !s_createOld;
		m_stateMachine->initDefaultState();
		s_ra3MachineCreating = FALSE;
		// (S2) GGC_RA3_FSM_LOG=1: which machine each AI object got
		static const Bool s_fsmLog = getenv("GGC_RA3_FSM_LOG") != nullptr;
		if (s_fsmLog)
			fprintf(stderr, "[fsm] %s %s mode %d\n", getObject()->getTemplate()->getName().str(), typeid(*m_stateMachine).name(),
				getAIUpdateModuleData()->m_ra3MachineMode);	// (S3-0) the original's StateMachine mode (-1: not given)
	}
	if (Locomotor::ra3LocoXsdOn(getObject()) && getJetAIUpdate() == nullptr && getObject()->getAI() == this)
	{
		const Int defSet = getAIUpdateModuleData()->m_ra3DefaultLocomotorSet;
		if (defSet > LOCOMOTORSET_NORMAL && defSet < LOCOMOTORSET_COUNT)
			chooseLocomotorSet((LocomotorSetType)defSet);
	}
	applyRA3LocomotorState();	// (R11.1)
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

	// OpenCNC (rules 4, M2)
	if (m_ra3Mover)
	{
		deleteInstance(m_ra3Mover);
		m_ra3Mover = nullptr;
	}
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
Bool AIUpdateInterface::isTurretRA3Busy(WhichTurretType tur) const
{
	return tur != TURRET_INVALID && m_turretAI[tur] != nullptr && m_turretAI[tur]->isRA3Busy();
}

//=============================================================================
/// OpenCNC (rules 4, E235 12-12, the third cycle's P2 TURRET_ARC_AIM: 7F2940) RA3FsmTable's aimTurn asks it
Bool AIUpdateInterface::isTurretRA3InArc(WhichTurretType tur, Real bodyAngle) const
{
	return tur == TURRET_INVALID || m_turretAI[tur] == nullptr || m_turretAI[tur]->isRA3InArc(bodyAngle);
}

Bool AIUpdateInterface::rauTurretArcForceOn()
{
	const char *compatOld = GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD");
	const char *arcOld = GGC_LOGIC_ENV("GGC_RAU_TURRET_ARC_FORCE_OLD");
	return !(compatOld && compatOld[0] == '1') && !(arcOld && arcOld[0] == '1');
}

Bool AIUpdateInterface::ra3TurretForcesBodyRotate(WhichTurretType tur) const
{
	if (tur == TURRET_INVALID || m_turretAI[tur] == nullptr || !rauTurretArcForceOn())
		return TRUE;
	return m_turretAI[tur]->ra3ForcesBodyRotate();
}

Bool AIUpdateInterface::ra3WeaponSetAllowsDisabled() const
{
	const Object *obj = getObject();
	const AIUpdateModuleData *d = getAIUpdateModuleData();
	if (!rauTurretArcForceOn() || !d->m_ra3HasWeaponSetActiveSpec)
		return MAKE_DISABLED_MASK(DISABLED_HELD).testForAll(obj->getDisabledFlags());
	if (!d->m_ra3WeaponSetActiveMask.testForAll(obj->getDisabledFlags()))
		return FALSE;
	if (ra3FrozenNow() && !d->m_ra3WeaponSetActiveWhileBusy)
		return FALSE;
	return TRUE;
}

Bool AIUpdateInterface::ra3ObjectWeaponSetAllowsDisabled(const Object *obj)
{
	if (obj == nullptr)
		return FALSE;
	if (const AIUpdateInterface *ai = obj->getAI())
		return ai->ra3WeaponSetAllowsDisabled();
	return MAKE_DISABLED_MASK(DISABLED_HELD).testForAll(obj->getDisabledFlags());
}

//=============================================================================
/// OpenCNC (rules 4, E254 12-14, the fourth cycle's no. 4 SLOT_TURRET_AIM) AIUpdate.h: the slot turret whose Red Alert 3 slot ID the current
/// weapon set gives the engine slot (WeaponTemplateSet's RA3SlotOf: the importer's); none (no such turret made: rules 3, the switch =1, a
/// hardpoint's slot, the first turret's): nullptr
const TurretAI *AIUpdateInterface::ra3SlotTurretFor(WeaponSlotType wslot) const
{
	const Int id = getObject()->getRA3SlotIdOf(wslot);
	if (id <= 0)
		return nullptr;
	for (int i = 0; i < MAX_TURRETS; ++i)
		if (m_turretAI[i] != nullptr && m_turretAI[i]->isRA3SlotTurret() && (Int)m_turretAI[i]->getRA3SlotTurretId() == id)
			return m_turretAI[i];
	return nullptr;
}

Bool AIUpdateInterface::ra3HasSlotTurretFor(WeaponSlotType wslot) const
{
	return ra3SlotTurretFor(wslot) != nullptr;
}

Bool AIUpdateInterface::ra3SlotTurretAimedAt(WeaponSlotType wslot, const Object *victim) const
{
	const TurretAI *t = ra3SlotTurretFor(wslot);
	return t != nullptr && t->ra3SlotAimedAt(victim);
}

Bool AIUpdateInterface::ra3MainTurretSlotAimedAt(WeaponSlotType wslot, const Object *victim) const
{
	const TurretAI *t = m_turretAI[TURRET_MAIN];
	if (t == nullptr || t->isRA3SlotTurret() || !t->isWeaponSlotOnTurret(wslot))
		return TRUE;
	return t->ra3SlotAimedAt(victim);
}

Bool AIUpdateInterface::ra3SlotTurretAimedAtPos(WeaponSlotType wslot, const Coord3D *pos) const
{
	const TurretAI *t = ra3SlotTurretFor(wslot);
	return t != nullptr && t->ra3SlotAimedAtPos(pos);
}

/// (E254, SLOT_TURRET_AIM: 717480 gives the AI's target to every slot's turret, not looking at its arc, R51C-29-2, E1 + E2) RA3FsmTable's
/// setAttackTarget; nullptr clears them (TurretAI::setTurretTargetObject: a slot turret takes it while a slot of its holds a weapon)
void AIUpdateInterface::ra3SetSlotTurretTargets(Object *victim, Bool forceAttacking)
{
	for (int i = 0; i < MAX_TURRETS; ++i)
		if (m_turretAI[i] != nullptr && m_turretAI[i]->isRA3SlotTurret())
			m_turretAI[i]->setTurretTargetObject(victim, forceAttacking);
}

void AIUpdateInterface::ra3SetSlotTurretTargetPositions(const Coord3D *pos)
{
	for (int i = 0; i < MAX_TURRETS; ++i)
		if (m_turretAI[i] != nullptr && m_turretAI[i]->isRA3SlotTurret())
			m_turretAI[i]->setTurretTargetPosition(pos);
}

/// (E254, TURRET_ARC_PICK) TurretAI's look filter: an aim at bodyAngle (from the body's facing) inside any of its turrets' arcs
/// (TurretAI::isRA3InArc; a turret without a MaxDeflection takes all); no turret: TRUE
Bool AIUpdateInterface::ra3AnyTurretInArc(Real bodyAngle) const
{
	Bool any = FALSE;
	for (int i = 0; i < MAX_TURRETS; ++i)
		if (m_turretAI[i] != nullptr)
		{
			if (m_turretAI[i]->isRA3InArc(bodyAngle))
				return TRUE;
			any = TRUE;
		}
	return !any;
}

//=============================================================================
// OpenCNC (rules 4, E267 12-16, the fifth cycle's no. 3 "the slot turrets"; AIUpdate.h)
Int AIUpdateInterface::s_ra3OnlySlotTurret = 0;

Bool AIUpdateInterface::ra3AimHeldSlotOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_AIM_HELD_SLOT_OLD");
	return Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

/// (E267, AIM_HELD_SLOT: R52TB-3, 7F4650 asks 601580(1) -> 6FB750: the first slot in the slot table's order (by ID, 6DF2D0) whose
/// weapon holds a target, else the current weapon; E2 + E3 t52b: the Shogun's hull does not turn for a target astern, its rear
/// turret holds it) the lowest Red Alert 3 slot ID whose turret holds an object target: a slot turret by its ID, the first turret for
/// a slot it controls. STAND-INS: only an object with a slot turret (the others as before); a hardpoint's slot never "holds" (E254's
/// SLOT_BODY_AIM is its branch, before this one); "holds" is the turret's, not the weapon's +0x5C
WhichTurretType AIUpdateInterface::ra3HeldSlotTurret(WeaponSlotType *wslot) const
{
	if (!ra3AimHeldSlotOn() || !TurretAI::ra3SlotTurretsOn())
		return TURRET_INVALID;
	Bool any = FALSE;
	for (int t = 0; t < MAX_TURRETS; ++t)
		any = any || (m_turretAI[t] != nullptr && m_turretAI[t]->isRA3SlotTurret());
	if (!any)
		return TURRET_INVALID;
	const Object *obj = getObject();
	Int bestId = 0;
	WhichTurretType best = TURRET_INVALID;
	for (Int i = 0; i < WEAPONSLOT_COUNT; ++i)
	{
		const Int id = obj->getRA3SlotIdOf((WeaponSlotType)i);
		if (id <= 0 || obj->getWeaponInWeaponSlot((WeaponSlotType)i) == nullptr || (best != TURRET_INVALID && id >= bestId))
			continue;
		Int tur = -1;
		for (int t = 0; t < MAX_TURRETS; ++t)
			if (m_turretAI[t] != nullptr && m_turretAI[t]->isRA3SlotTurret() && (Int)m_turretAI[t]->getRA3SlotTurretId() == id)
				tur = t;
		if (tur < 0 && m_turretAI[TURRET_MAIN] != nullptr && !m_turretAI[TURRET_MAIN]->isRA3SlotTurret() &&
				m_turretAI[TURRET_MAIN]->isWeaponSlotOnTurret((WeaponSlotType)i))
			tur = TURRET_MAIN;
		if (tur < 0 || !m_turretAI[tur]->ra3HoldsTarget())
			continue;
		best = (WhichTurretType)tur;
		bestId = id;
		if (wslot != nullptr)
			*wslot = (WeaponSlotType)i;
	}
	return best;
}

Bool AIUpdateInterface::ra3TurretHoldsTarget(WhichTurretType tur) const
{
	return tur != TURRET_INVALID && m_turretAI[tur] != nullptr && m_turretAI[tur]->ra3HoldsTarget();
}

/// (E267, DROP: R52TB-2, the weapon of a turret that gave its assigned target up does not choose its contact point again)
Bool AIUpdateInterface::ra3TurretDroppedFor(WeaponSlotType wslot) const
{
	if (!TurretAI::ra3DropOn())
		return FALSE;
	for (int t = 0; t < MAX_TURRETS; ++t)
		if (m_turretAI[t] != nullptr && m_turretAI[t]->ra3AssignedDropped() && m_turretAI[t]->ra3OwnsSlot(wslot))
			return TRUE;
	return FALSE;
}

Bool AIUpdateInterface::ra3SlotTurretAngles(WeaponSlotType wslot, Real *angle, Real *pitch, Real *natural) const
{
	const TurretAI *t = ra3SlotTurretFor(wslot);
	if (t == nullptr)
		return FALSE;
	*angle = t->getTurretAngle();
	*pitch = t->getTurretPitch();
	*natural = t->getNaturalTurretAngle();
	return TRUE;
}

Bool AIUpdateInterface::rauMultiTurretOn(const Object *obj)
{
	if (obj == nullptr || !Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *compatOld = GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD");
	const char *multiOld = GGC_LOGIC_ENV("GGC_RAU_MULTITURRET_OLD");
	if ((compatOld != nullptr && compatOld[0] == '1') || (multiOld != nullptr && multiOld[0] == '1'))
		return FALSE;
	if (SageAssetManager::gameForEngineName(obj->getTemplate()->getName().str()) == Sage::Game::Uprising)
		return TRUE;
	// OpenCNC (Soviet Playtest-20 S4 + Empire Playtest-2 E5: 0x007AD200 / 0x0079A2D0 / 0x007AD3C0 WeaponSetUpdate::update independent
	// multi-turret slots in base RA3 1.12, matching SageObjectImport::ra3BaseMultiTurretObjectOn turretIds.size() >= 2 so 2-turret units
	// like JapanAntiStructureShip Shogun Battleship activate both TurretA and TurretB independently and simultaneously on broadside).
	const char *sickleOld = GGC_LOGIC_ENV("GGC_RA3_SICKLE_MULTITURRET_OLD");
	if (TheGlobalData && TheGlobalData->m_ra3Only && !(sickleOld != nullptr && sickleOld[0] == '1'))
	{
		const char *multi2Old = GGC_LOGIC_ENV("GGC_RA3_MULTITURRET_2PLUS_OLD");
		const Bool allow2Plus = !(multi2Old != nullptr && multi2Old[0] == '1');
		Int slotTurrets = 0;
		const AIUpdateInterface *ai = obj->getAI();
		if (ai != nullptr)
		{
			for (int t = 0; t < MAX_TURRETS; ++t)
				if (ai->m_turretAI[t] != nullptr && ai->m_turretAI[t]->isRA3SlotTurret())
					++slotTurrets;
		}
		if (allow2Plus)
			return slotTurrets >= 1 && ai != nullptr && ai->m_turretAI[TURRET_MAIN] != nullptr;
		return slotTurrets >= 2;
	}
	return FALSE;
}

Bool AIUpdateInterface::ra3GetTurretRotAndPitchBySlotId(Int slotId, Real *angle, Real *pitch) const
{
	if (slotId > 0)
	{
		for (int t = 0; t < MAX_TURRETS; ++t)
		{
			if (m_turretAI[t] != nullptr && m_turretAI[t]->isRA3SlotTurret() && (Int)m_turretAI[t]->getRA3SlotTurretId() == slotId)
			{
				if (angle) *angle = m_turretAI[t]->getTurretAngle();
				if (pitch) *pitch = m_turretAI[t]->getTurretPitch();
				return TRUE;
			}
		}
		const Object *obj = getObject();
		if (obj != nullptr && m_turretAI[TURRET_MAIN] != nullptr && !m_turretAI[TURRET_MAIN]->isRA3SlotTurret())
		{
			for (Int i = 0; i < WEAPONSLOT_COUNT; ++i)
			{
				if (obj->getRA3SlotIdOf((WeaponSlotType)i) == slotId && m_turretAI[TURRET_MAIN]->isWeaponSlotOnTurret((WeaponSlotType)i))
				{
					if (angle) *angle = m_turretAI[TURRET_MAIN]->getTurretAngle();
					if (pitch) *pitch = m_turretAI[TURRET_MAIN]->getTurretPitch();
					return TRUE;
				}
			}
		}
		return FALSE;
	}
	return getTurretRotAndPitch(TURRET_MAIN, angle, pitch);
}

/// (E267, SCAN: R52A-22, the slot fires at its turret record's target, the unit attacking or not, E1 + E3) each slot turret's own
/// target (TurretAI::ra3OwnTarget), when it is not the victim the round's fireIndependentWeapons has just had: the independent
/// slots' way, let through for that turret's slot ID alone (ra3SlotAimPasses: its turret aimed at it). STAND-IN: a slot that is
/// not independent (the current weapon's group) does not fire at its turret's own target
void AIUpdateInterface::ra3FireSlotTurretsOwn()
{
	if (!TurretAI::ra3ScanOn() || !TurretAI::ra3SlotTurretsOn())
		return;
	Object *obj = getObject();
	if (obj->getIndependentWeaponSlots() == 0)
		return;
	const Object *had = obj->testStatus(OBJECT_STATUS_IS_ATTACKING) ? getCurrentVictim() : nullptr;
	const Bool multiOn = rauMultiTurretOn(obj);
	for (int t = 0; t < MAX_TURRETS; ++t)
	{
		if (m_turretAI[t] == nullptr)
			continue;
		Int slotId = 0;
		if (m_turretAI[t]->isRA3SlotTurret())
		{
			slotId = (Int)m_turretAI[t]->getRA3SlotTurretId();
		}
		else if (multiOn && t == TURRET_MAIN)
		{
			for (Int ws = 0; ws < WEAPONSLOT_COUNT; ++ws)
				if (m_turretAI[t]->isWeaponSlotOnTurret((WeaponSlotType)ws))
				{
					slotId = obj->getRA3SlotIdOf((WeaponSlotType)ws);
					if (slotId > 0)
						break;
				}
		}
		if (slotId <= 0)
			continue;
		Object *own = m_turretAI[t]->ra3OwnTarget();
		if (own == nullptr || own == had)
			continue;
		if (!m_turretAI[t]->ra3AllowsFireInAbility())
			continue;
		s_ra3OnlySlotTurret = slotId;
		obj->fireIndependentWeapons(own);
		s_ra3OnlySlotTurret = 0;
	}
}
/// (E254, ROTATE_AIM: R46B-12 / R51C-29-5, 7F4681 call 6D93A0 / jne, E2) its chooser's RotateToTargetWhenAiming in a rules-4 game;
/// GGC_RA3_ROTATE_AIM_OLD=1: never (RA3FsmTable's aimTurn as before)
Bool AIUpdateInterface::ra3RotateToTargetOn() const
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_ROTATE_AIM_OLD");
	// OpenCNC (rules 4, E267 12-16, AIM_HELD_SLOT: R52A-24, 6D93A0 returns 1 when the AI has no chooser, E2; E254's STAND-IN "no
	// chooser read as false" gone) no chooser: rotates too (the data's one turret object without one: AlliedSuperWeaponAdvanced, a
	// structure). GGC_RA3_AIM_HELD_SLOT_OLD=1: the chooser's alone, as before
	const Bool rotates = getAIUpdateModuleData()->m_ra3RotateToTarget || ( getAIUpdateModuleData()->m_ra3NoChooser && ra3AimHeldSlotOn() );
	return rotates && Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

/// (E254, SLOT_BODY_AIM) AIUpdate.h
Bool AIUpdateInterface::ra3SlotBodyAimOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_SLOT_BODY_AIM_OLD");
	return TurretAI::ra3SlotTurretsOn() && !(old != nullptr && old[0] == '1');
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
/** OpenCNC (rules 4, the locomotor package E102 11-30; claude_docs/locopkg_1130.md, r42_result_C-continued five) its
	switches here: LC-1 GGC_RA3_AIRBORNE_ATH_OLD (73AEA0), LC-2 GGC_RA3_LOCO_FORBID_OLD (796890), LC-3
	GGC_RA3_ATTACKSET_AIM_OLD (7EE570 / 7EE650 / 7EE5B0); each =1: as before (R42C-3: Locomotor::ra3ResubmergeHoldOn) */
static Bool ra3AirborneAthOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_AIRBORNE_ATH_OLD");
	return Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}
static Bool ra3LocoForbidOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_LOCO_FORBID_OLD");
	return Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}
static Bool ra3AttackSetAimOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_ATTACKSET_AIM_OLD");
	return Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

/** (rules 4, LC-2; r42_result_C one-Q1-1: 796890, E1) a locomotor its object may not take now: one of its
	ForbiddenObjectStatus (RA3LocoForbiddenStatus) is on (the Sea-Wing's water locomotors while it is an AIRBORNE_TARGET) */
static Bool ra3LocomotorForbidden(const Object *obj, const LocomotorTemplate *lt)
{
	for (const AsciiString &s : lt->getRA3LocoForbiddenStatus())
		if (RA3WeaponStatuses::isOn(obj, s.str()))
			return TRUE;
	return FALSE;
}

/** (rules 4, LC-1; r42_result_C two-Q3, -continued five-1: 73AEA0, E1) the AirborneTarget flag by the current locomotor
	(there is one) and the height the object has now, and with it the armor flag AIRBORNE (result-A package 3 E).
	ra3AirborneAthOn: the limit is the template's RA3AirborneTargetingHeight, which the importer writes for every Red Alert
	3 locomotor (the walkers' and the ships' 30, the Sea-Wing's water ones 2 and 5): 10000 or more never, else above it
	(over the ground or the water's surface, over the bridge on a bridge layer: Object::calculateHeightAboveTerrain, as
	73AEA0's 7E2A90 and its bridge branch); AIUpdateInterface::update runs it each AI update after the machine and before
	the move (7D9F10: 73AEA0 before 7215B0), the move or not (waiting for a path, thrown or lifted). Else Zero Hour's limit
	(INT_MAX where the importer wrote none: the ground and water locomotors), after the move in doLocomotor, as before.
	Not done: the lift's own status 7 at once (7CDEB0, r42_result_C two-Q3) */
// (E249 12-13, the third cycle's group 2 no. 20 L9: R50-05 = r50_result_B R50B-4, 73AEA0, E2: this step for step; t50e BB =
// r50_trace_result R50T-8, E3: a balloon AIRBORNE_TARGET from its second frame to its HeightDie, its death the falling bomb's and the
// rising balloon's, never the warhead's: E213-HD-AIRBORNE) E1 -> E2 / E3 (the comment only)
static void ra3AirborneTargetStep(Object *obj, Locomotor *loco)
{
	const LocomotorTemplate *ra3Tmpl = loco->getLocomotorTemplate();
	const Bool ra3Ath = ra3AirborneAthOn() && ra3Tmpl != nullptr && ra3Tmpl->hasRA3AirborneTargetingHeight();
	const Bool ra3WasAirborneTarget = obj->testStatus( OBJECT_STATUS_AIRBORNE_TARGET );	// (result-A package 3 E)
	Bool ra3Above;
	if (ra3Ath)
		ra3Above = ra3Tmpl->getRA3AirborneTargetingHeight() < 10000 &&
		           obj->getHeightAboveTerrain() > (Real)ra3Tmpl->getRA3AirborneTargetingHeight();
	else
		ra3Above = obj->getHeightAboveTerrain() > loco->getAirborneTargetingHeight();
	// After our movement for the frame, update our AirborneTarget flag.
	if( ra3Above )
		obj->setStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_AIRBORNE_TARGET ) );
	else
		obj->clearStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_AIRBORNE_TARGET ) );
	// OpenCNC (rules 4, result-A package 3 E; R40A-11: clear21.c 73AEA0, E1) as the bit changes, the armor flag AIRBORNE with it
	// (the body's vt+92 / +96): the AIRBORNE armor sets of the Jet Tengu, the Sea-Wing and the VX while they are lifted or
	// between their states. GGC_RA3_AIRBORNE_ARMOR_OLD=1: not, as before
	if ( ra3WasAirborneTarget != obj->testStatus( OBJECT_STATUS_AIRBORNE_TARGET ) )
	{
		// (merge 12-14) the weapon status only without a game info (the tutorials, the scripted single player maps): in a skirmish, a
		// network game or their replays as before (the frozen rules 3); in rules 4 skirmishes enabled unless GGC_RA3_SEAWING_WEAPON_STATUS_OLD=1
		const Bool seawingStatusOld = GGC_LOGIC_ENV("GGC_RA3_SEAWING_WEAPON_STATUS_OLD") && GGC_LOGIC_ENV("GGC_RA3_SEAWING_WEAPON_STATUS_OLD")[0] == '1';
		if ( TheGameInfo == nullptr || (Pathfinder::ra3Rules4Game() && !seawingStatusOld) )
			RA3WeaponStatuses::setByEngine( obj, "AIRBORNE_TARGET", !ra3WasAirborneTarget );
		if ( Pathfinder::ra3Rules4Game() &&
		     !( GGC_LOGIC_ENV("GGC_RA3_AIRBORNE_ARMOR_OLD") && GGC_LOGIC_ENV("GGC_RA3_AIRBORNE_ARMOR_OLD")[0] == '1' ) )
		{
			if ( ra3WasAirborneTarget )
				obj->clearArmorSetFlag( ARMORSET_AIRBORNE );
			else
				obj->setArmorSetFlag( ARMORSET_AIRBORNE );
		}
	}
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, LC-3; r42_result_C one-Q1-3, E2 + E1) the aim states' locomotor set: 7EE570 / 7EE650 (the enter of
	91 / 92, the garrison's 10, the helicopters' 91: RA3AimFireState) keep the set the AI has (+0x20) and take 12 ATTACKING
	(7A9750); it fails where the object has none or LC-2 forbids it (the flying Sky-Wing): none kept. 7EE5B0 (their exit)
	gives the kept one back. Rules 4 and GGC_RA3_ATTACKSET_AIM_OLD unset; else none kept, and updateAttackingLocomotorSet
	takes ATTACKING while it attacks, as before */
Int AIUpdateInterface::ra3AimEnterSet()
{
	if (!ra3AttackSetAimOn() || !getAIUpdateModuleData()->findLocomotorTemplateVector(LOCOMOTORSET_ATTACKING))
		return (Int)LOCOMOTORSET_INVALID;
	Int kept = (Int)m_curLocomotorSet;
	if (!chooseLocomotorSet(LOCOMOTORSET_ATTACKING))
		kept = (Int)LOCOMOTORSET_INVALID;
	return kept;
}

void AIUpdateInterface::ra3AimExitSet(Int kept)
{
	if (kept == (Int)LOCOMOTORSET_INVALID)
		return;
	// (STAND-IN: NORMAL_UPGRADED given as NORMAL, which chooseLocomotorSet turns into the upgraded one while it has the
	// upgrade; 7A9750 takes the number as it is)
	const LocomotorSetType back = (LocomotorSetType)kept;
	chooseLocomotorSet(back == LOCOMOTORSET_NORMAL_UPGRADED ? LOCOMOTORSET_NORMAL : back);
}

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
Bool AIUpdateInterface::ra3LocomotorSetWorksHere(LocomotorSetType set) const
{
	const LocomotorTemplateVector *templates = getAIUpdateModuleData()->findLocomotorTemplateVector(set);
	if (!templates || templates->empty())
		return TRUE;
	const Coord3D *pos = getObject()->getPosition();
	if (Locomotor::ra3LocoXsdOn(getObject()) && TheAI != nullptr && TheAI->pathfinder() != nullptr)
	{
		for (const LocomotorTemplate *t : *templates)
		{
			if (t == nullptr)
				continue;
			if ((t->getSurfaceMask() & LOCOMOTORSURFACE_AIR) != 0)
				return TRUE;
			if (t->getRA3Surfaces() != 0)
			{
				if (TheAI->pathfinder()->ra3LocomotorTemplateWorksAt(getObject()->getLayer(), t, pos))
					return TRUE;
			}
			else
			{
				const Bool water = TheTerrainLogic->isUnderwater(pos->x, pos->y);
				if (t->getSurfaceMask() & (water ? LOCOMOTORSURFACE_WATER : LOCOMOTORSURFACE_GROUND))
					return TRUE;
			}
		}
		return FALSE;
	}
	const Bool water = TheTerrainLogic->isUnderwater(pos->x, pos->y);
	for (const LocomotorTemplate *t : *templates)
	{
		const LocomotorSurfaceTypeMask surfaces = t->getSurfaceMask();
		if ((surfaces & LOCOMOTORSURFACE_AIR) || (surfaces & (water ? LOCOMOTORSURFACE_WATER : LOCOMOTORSURFACE_GROUND)))
			return TRUE;
	}
	return FALSE;
}

//=============================================================================
// this should only be called by load/save, or by chooseLocomotorSet.
// it does no sanity checking; it just jams it in.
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
	applyRA3LocomotorState();
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (Red Alert 3, R11.1): what the object is while it has its current locomotor: Red Alert 3's
	ActiveObjectStatus and ActiveModelConditions (a water locomotor's WATER_LOCOMOTOR_ACTIVE and OVER_WATER: the Riptide
	ACV's torpedoes need the first, the user's issue 32). The last locomotor's off, this one's on. The engine's own
	locomotors have none: nothing changes for them */
void AIUpdateInterface::applyRA3LocomotorState()
{
	const LocomotorTemplate *now = m_curLocomotor ? m_curLocomotor->getLocomotorTemplate() : nullptr;
	if (!now || now == m_ra3LocomotorApplied)
		return;
	const LocomotorTemplate *was = m_ra3LocomotorApplied;
	const Bool OLD = (GGC_LOGIC_ENV("GGC_RA3_LOCOSTATUS_OLD") && GGC_LOGIC_ENV("GGC_RA3_LOCOSTATUS_OLD")[0] == '1');	// (as before R11.1: none of it; to compare)
	const Bool seawingStatusNew = Pathfinder::ra3Rules4Game() &&
		!(GGC_LOGIC_ENV("GGC_RA3_SKYWING_AIR_WEAPON_OLD") && GGC_LOGIC_ENV("GGC_RA3_SKYWING_AIR_WEAPON_OLD")[0] == '1') &&
		!(GGC_LOGIC_ENV("GGC_RA3_SEAWING_WEAPON_STATUS_OLD") && GGC_LOGIC_ENV("GGC_RA3_SEAWING_WEAPON_STATUS_OLD")[0] == '1');
	const Bool smoothZChanged = seawingStatusNew && ((was && was->getRA3SmoothZ()) || now->getRA3SmoothZ());
	if (OLD || (!smoothZChanged && !now->hasRA3ActiveState() && !(was && was->hasRA3ActiveState())))
	{
		m_ra3LocomotorApplied = now;
		return;
	}
	Object *obj = getObject();
	// not yet when the object's statuses are not there yet (RA3WeaponStatuses, made after this module when the object is
	// made: it asks again once it is)
	if (!obj->getRA3WeaponStatuses())
		return;
	m_ra3LocomotorApplied = now;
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
// OpenCNC (new pathfinding survey) GGC_PATH_STUCKLOG=<seconds>: a unit moving on the ground along a path whose end is
// more than 20 away, that has not moved 15 from where it was in that long, is printed once ("[stuck]"); when it moves
// on, gets a new path or none, "[unstuck]" with how long. Only prints: nothing here goes into the game's state.
struct SurveyStuckRec { Coord3D end; Coord3D anchor; UnsignedInt bestFrame; Bool printed; };
static std::map<ObjectID, SurveyStuckRec> s_surveyStuck;
static void surveyStuck(const Object *obj, Path *path, Bool blocked, Bool retry, Int state, const Coord3D *requested,
	Int secs)
{
	const ObjectID id = obj->getID();
	const UnsignedInt now = TheGameLogic->getFrame();
	auto it = s_surveyStuck.find(id);
	auto release = [&](const char *why)
	{
		if (it != s_surveyStuck.end() && it->second.printed)
			fprintf(stderr, "[unstuck] f%u %u %s after %.1f s: %s\n", now, (unsigned)id, obj->getTemplate()->getName().str(),
				(now - it->second.bestFrame) / (double)LOGICFRAMES_PER_SECOND, why);
	};
	if (path == nullptr || path->getLastNode() == nullptr || obj->isEffectivelyDead() || obj->isContained()
		|| obj->isAirborneTarget())
	{
		release("no path");
		if (it != s_surveyStuck.end())
			s_surveyStuck.erase(it);
		return;
	}
	const Coord3D *end = path->getLastNode()->getPosition();
	const Coord3D *pos = obj->getPosition();
	const double dx = end->x - pos->x, dy = end->y - pos->y;
	const Real d = (Real)sqrt(dx * dx + dy * dy);
	if (it == s_surveyStuck.end() || fabs(it->second.end.x - end->x) + fabs(it->second.end.y - end->y) > 20.0f)
	{
		release("new path");
		SurveyStuckRec r = { *end, *pos, now, FALSE };
		s_surveyStuck[id] = r;
		return;
	}
	SurveyStuckRec &r = it->second;
	const double ax = pos->x - r.anchor.x, ay = pos->y - r.anchor.y;
	if (ax * ax + ay * ay > 15.0 * 15.0 || d <= 20.0f)
	{
		release("moving again");
		r.anchor = *pos;
		r.bestFrame = now;
		r.printed = FALSE;
		return;
	}
	if (!r.printed && now - r.bestFrame > (UnsignedInt)(secs * LOGICFRAMES_PER_SECOND))
	{
		const double rx = requested->x - pos->x, ry = requested->y - pos->y;
		fprintf(stderr, "[stuck] f%u %u %s player %d pos %.0f %.0f end %.0f %.0f dist %.0f asked %.0f blocked %d retry %d state %d\n",
			now, (unsigned)id, obj->getTemplate()->getName().str(),
			obj->getControllingPlayer() ? obj->getControllingPlayer()->getPlayerIndex() : -1, pos->x, pos->y, end->x, end->y,
			d, sqrt(rx * rx + ry * ry), blocked ? 1 : 0, retry ? 1 : 0, state);
		// GGC_PATH_STUCKDUMP=1: the grid round it (48 x 48 cells: . clear, ~ water, ^ cliff, r rubble, # structure,
		// x impassable, m a unit moving, u a unit standing, g a unit's goal; @ this unit) and its path's nodes
		static const Bool s_dump = getenv("GGC_PATH_STUCKDUMP") && getenv("GGC_PATH_STUCKDUMP")[0] == '1';
		if (s_dump && TheAI != nullptr && TheAI->pathfinder() != nullptr)
		{
			const Int cx = REAL_TO_INT_FLOOR(pos->x / PATHFIND_CELL_SIZE_F), cy = REAL_TO_INT_FLOOR(pos->y / PATHFIND_CELL_SIZE_F);
			const Int half = 24;
			fprintf(stderr, "[stuckgrid] %u x0 %d y0 %d w %d h %d\n", (unsigned)id, cx - half, cy - half, 2 * half, 2 * half);
			for (Int y = cy + half - 1; y >= cy - half; --y)
			{
				char row[2 * 24 + 1];
				for (Int x = cx - half; x < cx + half; ++x)
				{
					const PathfindCell *c = TheAI->pathfinder()->getCell(LAYER_GROUND, x, y);
					char ch = ' ';
					if (c != nullptr)
					{
						static const char types[] = ".~^r#xx";
						const Int t = (Int)c->getType();
						ch = t >= 0 && t < 7 ? types[t] : '?';
						if (ch == '.')
						{
							const Int f = (Int)c->getFlags();
							if (f == PathfindCell::UNIT_PRESENT_FIXED) ch = 'u';
							else if (f == PathfindCell::UNIT_PRESENT_MOVING || f == PathfindCell::UNIT_GOAL_OTHER_MOVING) ch = 'm';
							else if (f == PathfindCell::UNIT_GOAL) ch = 'g';
						}
					}
					if (x == cx && y == cy)
						ch = '@';
					row[x - (cx - half)] = ch;
				}
				row[2 * half] = 0;
				fprintf(stderr, "[stuckgrid] %u %s\n", (unsigned)id, row);
			}
			fprintf(stderr, "[stuckpath] %u", (unsigned)id);
			for (PathNode *n = path->getFirstNode(); n != nullptr; n = n->getNext())
				fprintf(stderr, " %.0f,%.0f", n->getPosition()->x, n->getPosition()->y);
			fprintf(stderr, "\n");
		}
		r.printed = TRUE;
	}
}

//-------------------------------------------------------------------------------------------------
/// OpenCNC (rules 4, E201 12-07, 8b-2 ENGAGED_MC: R47A-21 7215B0, E2 + XSD) a Red Alert 3 game of rules 4, GGC_RA3_ENGAGED_MC_OLD not 1
static Bool ra3EngagedMcOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_ENGAGED_MC_OLD");
	return TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

/// OpenCNC (rules 4, E228 12-11, the third cycle's L3 ENGAGED_GOALDIST: R49-25 (1), r49_result_C 2 (1); 7215B0 7216C1-7216ED, E1 + E2)
/// GGC_RA3_ENGAGED_GOALDIST_OLD=1: ENGAGED renewed by distance as before (ATTACKING within 150 of its victim)
static Bool ra3EngagedGoalDistOld()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_ENGAGED_GOALDIST_OLD");
	return old != nullptr && old[0] == '1';
}

/// OpenCNC (rules 4, E251 12-14, the fourth cycle's no. 1 ENGAGED_SLEEP: R51-50 = R51D-24, r51_result_D 13-2; E228-D3: EngagedStateTimeout is
/// the module data's +0x104 as a 32-bit integer (4B0D88 / 4B0D9B), logic frames (the XSD, default 30), E2; 7215B0 returns, its timer not
/// over, min(the frames left, trunc((T >> 1) x G) + 1) = 16 for 30, and 7D9F10 sleeps the smaller of it and the machine's sleep
/// (7DA13F-7DA148), E2) under ENGAGED_MC: the AI awake at least every (30 >> 1) + 1 = 16 frames while ENGAGED's timer runs (STAND-IN: G
/// taken as 1, the result 16 as read). GGC_RA3_ENGAGED_SLEEP_OLD=1: asleep to its timer's end, as before
/// (E265 12-16, a comment; R52B-24, r52_result_B-cont 10, E2: G is GameLogic +0x1BC = max(1, 100 / the game speed's percent), 1 at
/// the speed 100 every game of ours has; the end frame itself is not multiplied: E251-D4 final. A game speed option would bring G)
static Bool ra3EngagedSleepOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_ENGAGED_SLEEP_OLD");
	return !(old != nullptr && old[0] == '1');
}

namespace RA3FireRound { void heldRequest( Object *obj, Object *victim, const Coord3D *pos = nullptr ); void fireNow( Object *obj, Object *victim, const Coord3D *pos ); }	// (E252 12-14, KNOCK_AI_FREEZE; E274 KNOCK_AI_WAKE: RA3FsmTable.cpp)

static Bool ra3KnockWakeOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_KNOCK_AI_WAKE_OLD");
	return TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

void AIUpdateInterface::ra3KnockWake()
{
	if (ra3KnockWakeOn())
		wakeUpNow();
}

UpdateSleepTime AIUpdateInterface::update()
{
	// OpenCNC (rules 4, E168 12-06, FIRSTMODULE; 722700 / 7AF220) not its object's AI (the Sea-wing's other module): asleep, its machine
	// as it is. An object with one AI module: never
	if (getObject()->getAI() != this && getObject()->getAI() != nullptr)
		return UPDATE_SLEEP_FOREVER;
	//DEBUG_LOG(("AIUpdateInterface frame %d: %08lx",TheGameLogic->getFrame(),getObject()));
	{
		static const Int s_stuckSecs = getenv("GGC_PATH_STUCKLOG") ? atoi(getenv("GGC_PATH_STUCKLOG")) : 0;
		if (s_stuckSecs > 0)
			surveyStuck(getObject(), getPath(), m_isBlockedAndStuck, m_retryPath, (Int)getCurrentStateID(),
				&m_requestedDestination, s_stuckSecs);
	}

	USE_PERF_TIMER(AIUpdateInterface_update)
	UnitTrace::AIScope unitTraceScope(this, getObject());	// OpenCNC (T1): the unit trace, after this update

	m_isInUpdate = TRUE;

	m_completedWaypoint = nullptr; // Reset so state machine update can set it if we just completed the path.

	// assume we can sleep forever, unless the state machine (or turret, etc) demand otherwise
	UpdateSleepTime subMachineSleep = UPDATE_SLEEP_FOREVER;

	// OpenCNC (S3-2, IDA round 11 §11.9): Red Alert 3's AI update runs the turrets first, then the order chain, the
	// pending command, the order chain again, the machine and the move (Generals': the machine first, the turrets after
	// it). So a target the machine gives the turret this frame is aimed at from the next. GGC_RA3_FSM_TURRET_OLD=1: as
	// Generals
	Object *self = getObject();
	auto turretsMayAct = [this, self]()
	{
		if (self->isEffectivelyDead())
			return false;
		if (rauTurretArcForceOn() && getAIUpdateModuleData()->m_ra3HasWeaponSetActiveSpec)
			return ra3WeaponSetAllowsDisabled() == TRUE;
		return !self->isDisabledByType( DISABLED_PARALYZED ) &&
			!self->isDisabledByType( DISABLED_UNMANNED ) && !self->isDisabledByType( DISABLED_EMP ) &&
			!self->isDisabledByType( DISABLED_SUBDUED ) && !self->isDisabledByType( DISABLED_HACKED );
	};
	auto updateTurrets = [this, &subMachineSleep]()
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
	};
	// OpenCNC (rules 4, E192 12-07, FIRE_ROUND: claude_docs/pkg_fireround_1207.md; GGC_RA3_FIRE_ROUND_OLD) nothing fires in this update:
	// what would is noted (below) and run in GameLogic's round after phase 2 (ra3RunFireRound), from where this frame's move put it
	// (r48_result_A 1, E1 + E2: 7D9F10 has no firing; R48T-1, E3: every shot after every AI update)
	const Bool ra3FireOn = ra3FireRoundOn(self);
	if (ra3FireOn)
		ra3FireRoundClear();
	// OpenCNC (rules 4, E203 12-07, 8c WEAPON_DRAW_ENTER: R47A-18 742510 -> 7136A0 / 7BDF60, E1 + E2; R47T3-11, E3) without the fire round
	// (GGC_RA3_FIRE_ROUND_OLD=1) the owner's weapons whose shot's Fire is over enter their next state here, before anything fires (the
	// turrets, the machine), not while disabled by more than HELD (the weapon set's mask 0x8). With the round: its first step
	if (!ra3FireOn && Weapon::ra3EnterPending(self) != 0 && TheGameLogic->getFrame() >= Weapon::ra3EnterPending(self) &&
		ra3WeaponSetAllowsDisabled())
		Weapon::ra3EnterStep(self);
	// OpenCNC (rules 4, E221 12-12, the third cycle's 10'-a PREFIRE_ABORT / LOS-10-1 (b): 6F9100, the PreFire's own update in 7AD200 before
	// 759DF0, E1 + E2) without the fire round (GGC_RA3_FIRE_ROUND_OLD=1) the weapon step here, before anything fires (STAND-IN: before the
	// move; with the round: its start, ra3RunFireRound). Both switches =1: nothing
	if (!ra3FireOn)
		Weapon::ra3PreFireStep(self);
	const Bool turretsFirstOld = GGC_LOGIC_ENV("GGC_RA3_FSM_TURRET_OLD") != nullptr && GGC_LOGIC_ENV("GGC_RA3_FSM_TURRET_OLD")[0] == '1';
	const Bool turretsFirst = !turretsFirstOld && OpenCNCRules::ruleSetOf(self) == OpenCNCRules::RULESET_RA3;
	// (FIRE_ROUND; SM-15, r34 E / r48_result_A 1: 7AD3C0 runs the turret's AI 838150 in the weapon set, after every move) in the round
	if (ra3FireOn)
		m_ra3FireTurrets = turretsFirst && turretsMayAct();
	else
	if (turretsFirst && turretsMayAct())
		updateTurrets();

	// OpenCNC (rules 4, M3 commit C; IDA round 19 A correction 6, E1: aiupd.c 391-392) 7D9F10 clears AI+0x1A9 and culls
	// the ignore table (7560C0) first, before the order queue (419), the stored command (421-440) and the machine (443):
	// RA3Push::aiUpdateBefore; the countdowns after the move (RA3Push::aiUpdateAfter, after doLocomotor below).
	// GGC_RA3_AIUPD_ORDER_OLD=1: all of it just before the machine, as before
	const Bool ra3PushOn = RA3Push::active(getObject());
	const Bool ra3PushOrderOld = RA3Push::aiUpdateOrderOld();
	if (ra3PushOn && !ra3PushOrderOld)
		RA3Push::aiUpdateBefore(getObject());

	// OpenCNC (S3-1): Red Alert 3's order chain: a head order done gives way to the next, before and after the machine
	// (GameLogic/RA3OrderChain.h)
	RA3OrderChain::beforeAIUpdate(getObject(), this);

	// OpenCNC (IDA round 13, 13.5): the pending command: the stored one given back by an ability done.
	// (rules 4, M3 commit C; IDA round 19 A, E1: 7D9F10 aiupd.c 421-440, 6D3AD0 aiupd.c 996-1016) With the push part on it
	// is given back only when the unit has no path (AI+336: its mover's), or no locomotor goal (AI+548: m_locomotorGoalType
	// NONE), or the node after its path's cursor (the cursor's own at the end) is an ordinary one (+32 0x7FFFFFFF:
	// RA3_NODE_NORMAL), and it has neither status 77 IGNORE_AI_COMMAND nor 93 IS_LEAVING_FACTORY (Object+136 0x2000 /
	// 0x20000000); else it waits, looked at again each AI update (kept awake). Not mapped: Object+620's 0x100 (which of
	// ours is not known: taken as clear), the status 111 held round the command (74AD30 / 74AD80), AI+1188 = -1 and
	// AI+1284 = 0 after it. Rules 2 and 3, and GGC_RA3_STORED_GATE_OLD=1: at the next AI update whatever (68137d814)
	// (rules 4, E199 12-07, 8d; R48A-15 / R48A-17, E2: Object+620 is the disabled word, its 0x100 TEMPORARILY_BUSY = our frozen time,
	// ra3FrozenNow, looked at above; a command kept while disabled otherwise (aiDoCommand's ra3DisabledKeeps) needs no test here: this
	// update does not run while those types are on)
	auto ra3StoredWaits = [this]() -> Bool
	{
		const Bool gateOld = GGC_LOGIC_ENV("GGC_RA3_STORED_GATE_OLD") && GGC_LOGIC_ENV("GGC_RA3_STORED_GATE_OLD")[0] == '1';
		Object *me = getObject();
		// OpenCNC (rules 4, F-21c) the one slot may hold a command kept while 77 / 93 / frozen: it waits for them whatever the
		// push part (given back at once it would only be kept again)
		if (ra3OneSlotOn() && (gateOld || !RA3Push::active(me)))
		{
			static const Int ignoreAI1 = RA3WeaponStatuses::statusIndex("IGNORE_AI_COMMAND");
			static const Int leaving1 = RA3WeaponStatuses::statusIndex("IS_LEAVING_FACTORY");
			return (ignoreAI1 >= 0 && RA3WeaponStatuses::isOn(me, ignoreAI1)) || (leaving1 >= 0 && RA3WeaponStatuses::isOn(me, leaving1)) ||
				ra3FrozenNow();
		}
		if (gateOld || !RA3Push::active(me))
			return FALSE;
		static const Int ignoreAI = RA3WeaponStatuses::statusIndex("IGNORE_AI_COMMAND");
		static const Int leaving = RA3WeaponStatuses::statusIndex("IS_LEAVING_FACTORY");
		if ((ignoreAI >= 0 && RA3WeaponStatuses::isOn(me, ignoreAI)) || (leaving >= 0 && RA3WeaponStatuses::isOn(me, leaving)) ||
		    ra3FrozenNow())	// (the BUSY package, B2)
			return TRUE;
		if (m_ra3Mover == nullptr || m_locomotorGoalType == NONE)
			return FALSE;
		const RA3MoverPath &p = m_ra3Mover->getPath();
		if (p.head() < 0 || p.cursor() < 0)
			return FALSE;
		const Int next = p.node(p.cursor()).next;
		return p.node(next >= 0 ? next : p.cursor()).special != RA3_NODE_NORMAL;
	};
	// OpenCNC (rules 4, the BUSY package B1 / B2; STAND-IN till IDA R34-01 (b): who clears status 77 at Object+0x468, 78E560?,
	// and with ">=" or ">") the busy time's end: IGNORE_AI_COMMAND off when the busy time put it on; the frozen time's end;
	// both over: the command kept meanwhile runs (ra3GiveKeptCommand: given back below, or later while 77 / 93 is on)
	// OpenCNC (rules 4, result-A package 2 A; R40A-2 / R41B-1, E1 + E2: 7BDF60 / 742590) a HoldDuringReload weapon's reload:
	// its frozen time begins once its shot's Fire is over (ra3StartFreezeFrom), and status 15 IS_RELOADING_WEAPON goes off at
	// the reload's end
	if (m_ra3FreezeAtFrom != 0 || m_ra3Reloading15Until != 0)
	{
		const UnsignedInt ra3Now = TheGameLogic->getFrame();
		if (m_ra3FreezeAtFrom != 0 && ra3Now >= m_ra3FreezeAtFrom)
		{
			const UnsignedInt ra3Until = m_ra3FreezeAtUntil;
			m_ra3FreezeAtFrom = 0;
			m_ra3FreezeAtUntil = 0;
			ra3StartFreezeFrom(ra3Now, ra3Until);
		}
		if (m_ra3Reloading15Until != 0 && ra3Now >= m_ra3Reloading15Until)
		{
			m_ra3Reloading15Until = 0;
			RA3WeaponStatuses::set(getObject(), "IS_RELOADING_WEAPON", FALSE);
		}
		subMachineSleep = UPDATE_SLEEP_NONE;
	}
	Bool ra3ClipCheckAfter = FALSE;	// (rules 4, E103 AP2-4: below, and after the machine)
	if (m_ra3BusyUntil != 0 || m_ra3FreezeUntil != 0)
	{
		const UnsignedInt ra3Now = TheGameLogic->getFrame();
		Bool ra3Ended = FALSE;
		// (S-A1 v3, B1; R34-01 (b), E1+E2: 78E560 at segment 1's end clears 77 once the frame is past the deadline, strictly,
		// whoever put 77 on; t33cE (E3): the Yari 1021 told at cf2207, unpacked 7, busy 45 from the trigger, the command kept
		// meanwhile run at 2207 + 7 + 45 + 1 = 2260)
		// OpenCNC (rules 4, E103 11-30, the ability leftovers package AP2-4; R42A-11: 742510, WeaponFireState's update, reacq34.c,
		// E1: once now >= its start + its FiringDuration the Fire is over and a FORCE_EMPTY_ENTIRE_CLIP weapon's 77 off, on the
		// deadline's frame, not after it as 78E560's) a busy time that is such a shot's (ra3NoteClipBusy: no later deadline on)
		// ends on its deadline's frame. Not here when the weapon may fire again on it (742510 -> 3 WeaponCoolDownState, 0 frames
		// -> the Fire again inside the weapon's own machine while the weapon is asked to fire, +96, 6DC1F0 / 7136A0, E1: 77 off
		// and on again before a command is looked at; ours: ra3ClipFiresOn): after the machine, if no shot came (below).
		// GGC_RA3_CLIP77_END_OLD=1: after the deadline, as before
		const Bool ra3ClipDue = m_ra3BusyClipUntil != 0 && m_ra3BusyClipUntil == m_ra3BusyUntil && ra3Now >= m_ra3BusyUntil;
		ra3ClipCheckAfter = ra3ClipDue && ra3ClipFiresOn();
		// OpenCNC (rules 4, E192 12-07, FIRE_ROUND; GGC_RA3_FIRE_ROUND_CLIPBACK_OLD; the coordinator 12-07) a clip's deadline with no shot to
		// come (742510 in the weapon set, phase 2, E1: 77 off there, after this AI update; the kept command at the next one, 7DA034): not
		// here, in the round (ra3RunFireRound's step 4), the command a frame later. CLIPBACK_OLD=1: here, as before
		if (ra3FireOn && ra3ClipDue && !ra3ClipCheckAfter && !(ra3Now > m_ra3BusyUntil) &&
			!(GGC_LOGIC_ENV("GGC_RA3_FIRE_ROUND_CLIPBACK_OLD") && GGC_LOGIC_ENV("GGC_RA3_FIRE_ROUND_CLIPBACK_OLD")[0] == '1'))
			m_ra3ClipCheckDue = TRUE;
		else
		if (m_ra3BusyUntil != 0 && (ra3Now > m_ra3BusyUntil || (ra3ClipDue && !ra3ClipCheckAfter)))
		{
			m_ra3BusyUntil = 0;
			m_ra3BusyOwnsIgnore = FALSE;
			m_ra3BusyClipUntil = 0;	// (rules 4, E103 AP2-4)
			RA3SpecialAbilityUpdate::setNamedStatus(getObject(), "IGNORE_AI_COMMAND", FALSE);
			ra3Ended = TRUE;
		}
		if (m_ra3FreezeUntil != 0 && ra3Now >= m_ra3FreezeUntil)
		{
			m_ra3FreezeUntil = 0;
			ra3Ended = TRUE;
		}
		if (ra3Ended && ra3StoredLog())
			fprintf(stderr, "[ra3stored] frame %u object %u: busy / frozen time over (busy %u, frozen %u left)\n", ra3Now,
				(unsigned)getObject()->getID(), m_ra3BusyUntil, m_ra3FreezeUntil);
		if (ra3Ended && m_ra3BusyUntil == 0 && m_ra3FreezeUntil == 0)
			ra3GiveKeptCommand();
		subMachineSleep = UPDATE_SLEEP_NONE;
		// (S-A1 v3, B2; R34-04, E1+E2: a TEMPORARILY_BUSY unit's AI update, moving, firing and the stored command, does not
		// run; STAND-IN: its physics and weapon set run on, the mover not stepped, STOP_DRIFT clears its velocity)
		// (FIRE_ROUND) a frozen unit's turrets (run above, before: R34-04's STAND-IN, its weapon set runs on) in the round too
		if (ra3FrozenNow() && rauTurretArcForceOn() && getAIUpdateModuleData()->m_ra3HasWeaponSetActiveSpec &&
		    getAIUpdateModuleData()->m_ra3WeaponSetActiveWhileBusy && ra3WeaponSetAllowsDisabled())
		{
			Object *victim = getCurrentVictim();
			if (victim != nullptr && !victim->isEffectivelyDead() && self->isAbleToAttack())
			{
				if (Weapon *cur = self->getCurrentWeapon())
				{
					if (cur->isWithinAttackRange(self, victim))
					{
						if (ra3FireOn)
						{
							m_ra3FireSet = TRUE;
							m_ra3FireIndependent = TRUE;
							m_ra3FireVictimID = victim->getID();
							m_ra3FireHasPos = FALSE;
						}
						else
						{
							RA3FireRound::fireNow(self, victim, nullptr);
						}
					}
				}
			}
		}
		if (ra3FireOn && ra3FrozenNow())
			ra3FireRoundEnqueue();
		if (ra3FrozenNow())
			return UPDATE_SLEEP_NONE;
	}
	// OpenCNC (rules 4, E103 11-30, the ability leftovers package AP1-7; R42A-9: 7D9F10 calls 837E90 at each AI update that runs
	// (forget35.c 413), whatever state its machine is in (the ability's 96 too), but not with the model condition 16 FREEFALL
	// on; 837E90 neither adds nor scans while 7FE520 is false, E1) the target chooser's freeze noted at each AI update that runs
	// (a frozen unit's does not, above), not only at the looks (FREEFALL is one of ra3ScanMayRun's gates: the timer stands
	// still then, as with 837E90 not called); also at status 25's edges (RA3SpecialAbilityUpdate), our AI sleeping between.
	// GGC_RA3_SCAN_FREEZE_EDGE_OLD=1: at the looks only, as before
	ra3ScanFreezeEdge();
	// OpenCNC (rules 4, G-17; 7D9F10 aiupd.c 421-440 with 802690, E1; t22d 1027 / t22c 1021, E3: the toggle the frame after
	// the exit flags went) what was kept while it left its factory (status 93: aiDoCommand's gate, ra3HoldWhileLeaving) runs
	// at the first AI update after 7 ended (ra3LeftFactory), before the machine: a power's order through its module, a command
	// given back below (ra3GiveKeptCommand). While 93, 77 or the frozen time is on again it waits; a busy time's end gives it
	// itself (above)
	// OpenCNC (rules 4, E192 12-07, FIRE_ROUND; GGC_RA3_FIRE_ROUND_CLIPBACK_OLD) a clip's busy time the round ended (AP2-4's check after the
	// shots): what was kept meanwhile is given at this next AI update (742510 takes 77 off in the weapon set, phase 2; the kept command
	// runs at the next 7D9F10, 7DA034). Set by the round only
	if (m_ra3GiveKeptNextUpdate)
	{
		m_ra3GiveKeptNextUpdate = FALSE;
		if (m_ra3BusyUntil == 0 && m_ra3FreezeUntil == 0 && !getObject()->isEffectivelyDead())
			ra3GiveKeptCommand();
		subMachineSleep = UPDATE_SLEEP_NONE;
	}
	if (m_ra3GiveKeptAfterExit)
	{
		static const Int ra3Ignore77 = RA3WeaponStatuses::statusIndex("IGNORE_AI_COMMAND");
		static const Int ra3Leaving93 = RA3WeaponStatuses::statusIndex("IS_LEAVING_FACTORY");
		Object *ra3Me = getObject();
		if (ra3Me->isEffectivelyDead() || !m_ra3KeptWhileIgnoring || m_ra3BusyUntil != 0)
			m_ra3GiveKeptAfterExit = FALSE;
		else if (!((ra3Ignore77 >= 0 && RA3WeaponStatuses::isOn(ra3Me, ra3Ignore77)) ||
		           (ra3Leaving93 >= 0 && RA3WeaponStatuses::isOn(ra3Me, ra3Leaving93)) || ra3FrozenNow()))
		{
			m_ra3GiveKeptAfterExit = FALSE;
			if (ra3StoredLog())
				fprintf(stderr, "[ra3stored] frame %u object %u: out of its factory: the command kept meanwhile runs\n",
					TheGameLogic->getFrame(), (unsigned)ra3Me->getID());
			ra3GiveKeptCommand();
		}
		subMachineSleep = UPDATE_SLEEP_NONE;
	}
	if (m_ra3RestorePending && m_ra3HasStored && !getObject()->isEffectivelyDead() && ra3StoredWaits())
	{
		subMachineSleep = UPDATE_SLEEP_NONE;
		if (ra3StoredLog())
			fprintf(stderr, "[ra3stored] frame %u object %u: given back later (status 77 / 93, or on a special path node)\n",
				TheGameLogic->getFrame(), (unsigned)getObject()->getID());
	}
	else if (m_ra3RestorePending)
	{
		m_ra3RestorePending = FALSE;
		if (m_ra3HasStored && !getObject()->isEffectivelyDead())
		{
			m_ra3HasStored = FALSE;
			AICommandParms parms(AICMD_NO_COMMAND, CMD_FROM_AI);
			m_ra3Stored.reconstitute(parms);
			// (76D5D0: backwards again if its locomotor is going backwards now)
			const Bool reversing = m_ra3ReverseMove;
			if (ra3StoredLog())
				fprintf(stderr, "[ra3stored] frame %u object %u: command %d given back\n", TheGameLogic->getFrame(),
					(unsigned)getObject()->getID(), (int)parms.m_cmd);
			ra3DupForget();	// (S-B; r34 A (c), E1: 7D9F10)
			// OpenCNC (rules 4, F-21a; R37-21 (a), E1: 7DA0D9 gives it through 787500 -> 6EFC50) through the filter as an entry:
			// never dropped (forgotten above), remembered as its type is, the frame stamped. GGC_RA3_GIVEBACK_REMEMBER_OLD=1: not
			Ra3DupOrderScope ra3Entry( ra3GiveBackRememberOn() );
			aiDoCommand(&parms);
			if (reversing && m_curLocomotor && m_curLocomotor->ra3CanReverseMove())
				m_ra3ReverseMove = TRUE;
		}
		subMachineSleep = UPDATE_SLEEP_NONE;
	}

	// OpenCNC (IDA round 14, 14.3.2: 7A9870) Red Alert 3: in the air on a physics curve (thrown, lifted, sucked up) its AI
	// keeps its state but neither runs it nor moves: its path and move requests go (it finds its way again on the
	// ground); the turrets go on (above), new shots do not. Landed, it goes on with what it was doing (7CE130: no
	// idling)
	const Bool ra3Aloft = ra3InFlightNow() || RA3LiftObjectUpdate::isCrashingAirborne(getObject());
	const Bool ra3KnockWake = ra3KnockWakeOn();
	if (ra3Aloft)
	{
		destroyPath();
		setLocomotorGoalNone();
		if (ra3KnockWake)
		{
			TheAI->pathfinder()->removeGoal(getObject());
			subMachineSleep = UPDATE_SLEEP_NONE;
		}
	}
	// OpenCNC (rules 4, E252 12-14, the fourth cycle's no. 2 KNOCK_AI_FREEZE: R51-05 = R51A-18, r51_result_A-cont 4-2 (b): 7A9870-7A99A0, called
	// at 7DA106, E2; E274 12-18, KNOCK_AI_WAKE: R52A-14 / -15 = R52-06, kfr52 E2: 778D00 wakes AI for next frame via 6EF560, 7A9870 calls
	// 69D5F0 releasing goal claim even when idle and returns 1; current state vt+0x18 is no-op across 286/287 states, dying handled by death
	// check -- promoted final) knocked down (the physics' +0xE0: lying and getting up; in the air the hold above): its machine is not updated; a
	// state other than idle drops its path and locomotor goal; moving looks go (MC 143 MOVING, 157 BACKING_UP).
	// GGC_RA3_KNOCK_AI_FREEZE_OLD=1: its machine runs, as before
	const Bool ra3KnockFrozen = !ra3Aloft && getObject()->ra3KnockFreezesAi() && RA3StateMachine::usedFor(getObject()) &&
		!getObject()->isEffectivelyDead();
	if (ra3KnockFrozen)
	{
		const Bool ra3WasIdle = isIdle();
		if (!ra3WasIdle)
		{
			destroyPath();
			setLocomotorGoalNone();
		}
		if (ra3KnockWake)
		{
			TheAI->pathfinder()->removeGoal(getObject());
			subMachineSleep = UPDATE_SLEEP_NONE;
		}
		getObject()->clearModelConditionState(MODELCONDITION_MOVING);
		getObject()->clearModelConditionState(MODELCONDITION_BACKING_UP);
		if (getObject()->testStatus(OBJECT_STATUS_IS_ATTACKING))
		{
			if (Object *ra3Victim = getCurrentVictim())
			{
				if (!ra3Victim->isEffectivelyDead())
					RA3FireRound::heldRequest(getObject(), ra3Victim);
			}
			else if (ra3KnockWake && getMachineStateID() == RA3States::ATTACK_POSITION && getStateMachine()->getGoalPosition() != nullptr)
			{
				RA3FireRound::heldRequest(getObject(), nullptr, getStateMachine()->getGoalPosition());
			}
		}
		static const Bool s_knockLog = getenv("GGC_RA3_KNOCK_LOG") != nullptr && getenv("GGC_RA3_KNOCK_LOG")[0] == '1';
		if (s_knockLog)	// (prints only)
			fprintf(stderr, "[ra3knock] frame %u %s %u: AI frozen (state %d%s)\n", TheGameLogic->getFrame(),
				getObject()->getTemplate()->getName().str(), (unsigned)getObject()->getID(), (int)getCurrentStateID(),
				ra3WasIdle ? ", idle" : ", its path dropped");
	}

	// OpenCNC (rules 4, M3) 7D9F10: AI+0x1A9 cleared, Red Alert 3's pause (73B040) and cap (AI+0x1A8) counted down before
	// the machine with GGC_RA3_AIUPD_ORDER_OLD=1 (M3 commit C: else the first part above, the countdowns after the move);
	// 76F200's status 201 (a path made again: RA3PushState::rebuildPath) lasts to this machine update (the move states
	// take it; the original clears it after the countdowns, aiupd.c 492-495: nothing in between reads it)
	if (ra3PushOn && ra3PushOrderOld)
	{
		RA3Push::aiUpdateBefore(getObject());
		RA3Push::aiUpdateAfter(getObject());
	}
	const Bool ra3Had201 = m_ra3Push.rebuildPath;
	StateReturnType stRet = ( ra3Aloft || ra3KnockFrozen ) ? STATE_CONTINUE : getStateMachine()->updateStateMachine();	// (E252: KNOCK_AI_FREEZE)
	// OpenCNC (rules 4, E103 11-30, AP2-4; R42A-11: 742510, E1) a shot's busy time on its deadline's frame with its weapon due
	// to fire again (above): its machine has run; no shot came (the deadline not moved on: the bomber past its target) -> over
	// now (742510's exit with no fire asked for: 77 off on the deadline's frame), the command kept meanwhile given back now.
	// GGC_RA3_CLIP77_END_OLD=1: never set (ra3NoteClipBusy)
	// (FIRE_ROUND) the check after the shots: in the round, after its firing (ra3RunFireRound's step 4)
	if (ra3FireOn)
		m_ra3ClipCheckDue = m_ra3ClipCheckDue || ra3ClipCheckAfter;
	else
	if (ra3ClipCheckAfter && m_ra3BusyClipUntil != 0 && m_ra3BusyClipUntil == m_ra3BusyUntil && TheGameLogic->getFrame() >= m_ra3BusyUntil)
	{
		m_ra3BusyUntil = 0;
		m_ra3BusyClipUntil = 0;
		m_ra3BusyOwnsIgnore = FALSE;
		RA3SpecialAbilityUpdate::setNamedStatus(getObject(), "IGNORE_AI_COMMAND", FALSE);
		if (ra3StoredLog())
			fprintf(stderr, "[ra3stored] frame %u object %u: busy time over after its machine (a shot's deadline, no shot)\n",
			    TheGameLogic->getFrame(), (unsigned)getObject()->getID());
		if (m_ra3FreezeUntil == 0)
			ra3GiveKeptCommand();
		subMachineSleep = UPDATE_SLEEP_NONE;
	}
	// (M3 commit D, round 20 A item 10: t12_merge) the status 201: taken by the move machine (803CB0's 37 / 86 -> 83) or not
	if (ra3Had201 && RA3Push::logs(getObject()))
		fprintf(stderr, "[push] f%u %u %s: status 201 %s\n", TheGameLogic->getFrame(), (unsigned)getObject()->getID(),
			getObject()->getTemplate()->getName().str(), m_ra3Push.rebuildPath ? "not taken" : "taken: back to 83, a new path");
	m_ra3Push.rebuildPath = FALSE;

	if (IS_STATE_SLEEP(stRet))
	{
		Int frames = GET_STATE_SLEEP_FRAMES(stRet);
		if (frames < subMachineSleep)
			subMachineSleep = UPDATE_SLEEP(frames);
	}
	else
	{
		// it's STATE_CONTINUE, STATE_SUCCESS, or STATE_FAILURE,
		// any of which will probably require next frame
		subMachineSleep = UPDATE_SLEEP_NONE;
	}

	// OpenCNC (rules 4, E201 12-07, 8b-2 ENGAGED_MC: R47A-21 7215B0, E2; E3: the coil's ENGAGED ~30 frames after its attack's end) the
	// AI's ENGAGED (67): off -> on when the object has USING_WEAPON_A..C or IS_ENGAGED (147), its timer now + EngagedStateTimeout (30:
	// the XSD's, no object sets it, E2); on -> its timer again while so, or ATTACKING within MaxDistanceForEngaged (150, the same) of its
	// victim (STAND-IN: 70D500's two ends E0; ours the victim, 2D centres), else off at its timer (721712), the AI awake till then.
	// GGC_RA3_ENGAGED_MC_OLD=1: none (the drawing's ATTACKING -> ENGAGED only, as before)
	// (rules 4, E228 12-11, the third cycle's L3 ENGAGED_GOALDIST: R49-25 (1), r49_result_C 2 (1): 7216C1 test MC 64, 7216CA fld +0x100,
	// 7216D8 call 70D500, fcomip / ja 721742 = renewed when the distance is MORE, E2, checked again by the analysis session; 70D500, E1)
	// the renewal by distance is ATTACKING and the AI's way left to its locomotor goal MORE than MaxDistanceForEngaged (150): a path (AI
	// +0x224 = 1): the way left on it (getLocomotorDistanceToGoal, Generals' = 70D500's branch: the path's length or the 2-D distance to its
	// end, the larger, the smaller for an aircraft; 3-D to the end for a close-enough-3D locomotor or a projectile), 200 with no path; a
	// place (2): the 3-D distance from its position to it; none / an angle: 0. So a unit chasing a far goal keeps it; one standing to fire
	// lets it go 30 frames after its weapon is Ready again (the field's name and its use the other way round: the original's quirk, kept).
	// This replaces the STAND-IN above (its victim, 2-D centres, within). STAND-IN: the 3-D branch's end (ours the path's last node, else
	// the machine's goal; 70D500's the path's goal object when it has one, E1); the length / 2-D pick below 20 (ours PATHFIND_CELL_SIZE_F
	// 10: both far below 150); the original's goal type 4 (none in ours). The AI's sleep as before (the original's trunc(+0x104 / 2 x G)
	// + 1: E251 12-14 ENGAGED_SLEEP below). GGC_RA3_ENGAGED_GOALDIST_OLD=1: the STAND-IN above, as before
	if (ra3EngagedMcOn() && getObject()->getDrawable() != nullptr)
	{
		static const Int engagedStatus = RA3WeaponStatuses::statusIndex("IS_ENGAGED");
		static const UnsignedInt ENGAGED_TIMEOUT = 30;
		static const Real ENGAGED_DISTANCE = 150.0f;
		Object *me = getObject();
		const UnsignedInt nowEg = TheGameLogic->getFrame();
		const ModelConditionFlags &mc = me->getDrawable()->getModelConditionFlags();
		const Bool usingWeapon = mc.test(MODELCONDITION_USING_WEAPON_A) || mc.test(MODELCONDITION_USING_WEAPON_B) ||
			mc.test(MODELCONDITION_USING_WEAPON_C) || (engagedStatus >= 0 && RA3WeaponStatuses::isOn(me, engagedStatus));
		static const Bool egLog = getenv("GGC_RA3_WEAPON_MC_LOG") != nullptr && getenv("GGC_RA3_WEAPON_MC_LOG")[0] == '1';
		// (rules 4, E228 12-11, L3 ENGAGED_GOALDIST) 70D500: the AI's way left to its locomotor goal (above)
		auto ra3GoalDistance = [this, me]() -> Real
		{
			switch (m_locomotorGoalType)
			{
				case POSITION_ON_PATH:
					return getPath() != nullptr ? getLocomotorDistanceToGoal() : 200.0f;
				case POSITION_EXPLICIT:
				{
					const Coord3D *p = me->getPosition();
					const Real dx = m_locomotorGoalData.x - p->x, dy = m_locomotorGoalData.y - p->y, dz = m_locomotorGoalData.z - p->z;
					return sqrtf(dx * dx + dy * dy + dz * dz);
				}
				default:
					return 0.0f;
			}
		};
		Real ra3GoalDist = 0.0f;	// (E228) its value when looked at (the log's)
		if (!mc.test(MODELCONDITION_ENGAGED))
		{
			if (usingWeapon)
			{
				me->setModelConditionState(MODELCONDITION_ENGAGED);
				m_ra3EngagedUntil = nowEg + ENGAGED_TIMEOUT;
				if (egLog)
					fprintf(stderr, "[wmc] f%u %u %s ENGAGED on\n", nowEg, (unsigned)me->getID(), me->getTemplate()->getName().str());
			}
		}
		else
		{
			const Object *victim = getCurrentVictim();
			if (usingWeapon)
				m_ra3EngagedUntil = nowEg + ENGAGED_TIMEOUT;
			else if (!ra3EngagedGoalDistOld() && mc.test(MODELCONDITION_ATTACKING) && (ra3GoalDist = ra3GoalDistance()) > ENGAGED_DISTANCE)
			{
				// (E228 12-11, L3 ENGAGED_GOALDIST) ATTACKING, its goal more than 150 away (7216C1-7216ED)
				m_ra3EngagedUntil = nowEg + ENGAGED_TIMEOUT;
				if (egLog)
					fprintf(stderr, "[wmc] f%u %u %s ENGAGED kept: goal %.1f\n", nowEg, (unsigned)me->getID(), me->getTemplate()->getName().str(),
						(double)ra3GoalDist);
			}
			else if (ra3EngagedGoalDistOld() && mc.test(MODELCONDITION_ATTACKING) && victim != nullptr &&
					 ThePartitionManager->getDistanceSquared(me, victim, FROM_CENTER_2D) < ENGAGED_DISTANCE * ENGAGED_DISTANCE)
				m_ra3EngagedUntil = nowEg + ENGAGED_TIMEOUT;
			else if (m_ra3EngagedUntil <= nowEg)
			{
				me->clearModelConditionState(MODELCONDITION_ENGAGED);
				m_ra3EngagedUntil = 0;
				if (egLog)
					fprintf(stderr, "[wmc] f%u %u %s ENGAGED off\n", nowEg, (unsigned)me->getID(), me->getTemplate()->getName().str());
			}
		}
		if (m_ra3EngagedUntil > nowEg)
		{
			UnsignedInt left = m_ra3EngagedUntil - nowEg;
			// OpenCNC (rules 4, E251 12-14, ENGAGED_SLEEP: R51-50, 7215B0 / 7D9F10, E2) at most (EngagedStateTimeout >> 1) + 1 (ra3EngagedSleepOn)
			if (ra3EngagedSleepOn() && left > (ENGAGED_TIMEOUT >> 1) + 1)
				left = (ENGAGED_TIMEOUT >> 1) + 1;
			if (left < (UnsignedInt)subMachineSleep)
				subMachineSleep = UPDATE_SLEEP(left);
		}
	}
	if (m_ra3MovingPersistUntil != 0)
	{
		const UnsignedInt nowMv = TheGameLogic->getFrame();
		Object *meMv = getObject();
		if (meMv != nullptr && meMv->getDrawable() != nullptr && meMv->getDrawable()->getModelConditionFlags().test(MODELCONDITION_MOVING))
		{
			if (nowMv >= m_ra3MovingPersistUntil)
			{
				meMv->clearModelConditionState(MODELCONDITION_MOVING);
				m_ra3MovingPersistUntil = 0;
			}
			else
			{
				const UnsignedInt left = m_ra3MovingPersistUntil - nowMv;
				if (left < (UnsignedInt)subMachineSleep)
					subMachineSleep = UPDATE_SLEEP(left);
			}
		}
		else
		{
			m_ra3MovingPersistUntil = 0;
		}
	}

	// OpenCNC (rules 4, E202 12-07, 8b-3 WEAPON_TARGETSYNC: R47A-1..5 75A070 / 6F9110, E1 + E2; R48T-13 / R48T-14, E3) after the machine (its
	// target for this frame chosen): a weapon the notify tail left without its target (+0x5C = -1) finds it again only when the target
	// changes, else its PreFire ends (Weapon::ra3TargetSyncStep). STAND-IN: here, not at the weapon set's own place (phase 2); kept awake
	// while one is lost. GGC_RA3_WEAPON_TARGETSYNC_OLD=1: nothing
	if (Weapon::ra3TargetSyncStep(getObject()))
		subMachineSleep = UPDATE_SLEEP_NONE;
	// OpenCNC (rules 4, E222 12-12, the 10' leftovers 10'-b R47B-17: 75A070 at the weapon set's update start, E1) after the machine (its
	// target for this frame chosen): the target changed -> each weapon's contact point again (an object) or dropped (Weapon::
	// ra3ReacquireStep). STAND-IN: here, not at the weapon set's own place (phase 2). GGC_RA3_REACQUIRE_ORDER_OLD=1: nothing
	Weapon::ra3ReacquireStep(getObject());
	// OpenCNC (rules 4, E221 12-12, 10'-a PREFIRE_ABORT / LOS-10-1 (b)) a PreFire under way, or a weapon marked (Weapon::ra3PreFirePending):
	// awake each frame (STAND-IN: the original's weapon set never sleeps) and, with the round, in it (its step: ra3RunFireRound)
	if (Weapon::ra3PreFirePending(self))
	{
		subMachineSleep = UPDATE_SLEEP_NONE;
		if (ra3FireOn)
			TheGameLogic->ra3FireQueuePush(self->getID());
	}

	// OpenCNC (rules 4, E203 12-07, 8c WEAPON_DRAW_ENTER) a shot's Fire under way (Weapon::ra3EnterPending): awake each frame (its fire
	// requests noted: RELOAD_STOPS reads them); over now: the fire round's first step enters its next state. Not saved (the round's)
	m_ra3EnterDueNow = FALSE;
	{
		const UnsignedInt ra3EnterAt = Weapon::ra3EnterPending(self);
		if (ra3EnterAt != 0)
		{
			subMachineSleep = UPDATE_SLEEP_NONE;
			if (ra3FireOn && TheGameLogic->getFrame() >= ra3EnterAt)
			{
				m_ra3EnterDueNow = TRUE;
				TheGameLogic->ra3FireQueuePush(self->getID());
			}
		}
	}

	// OpenCNC (rules 4, E154 12-05, the package 10D: OCP2-14; 742510, E1: the Fire state's update takes 14 off once now >= its start +
	// FiringDuration, and the next shot's Fire, cooling down 0 frames, puts it on again in the same weapon update) IS_FIRING_WEAPON off on
	// its deadline's frame, after the machine (a shot it fired now moved the deadline on: no frame without it while firing on).
	// STAND-IN: a turret's weapon fires in its TurretAI's update, after this one (it may be off between the two on such a frame); not saved
	// (FIRE_ROUND) off in the round, before its shots there (742510 takes 14 off, the next shot's Fire puts it on in the same weapon update)
	if (ra3FireOn)
	{
		if (m_ra3Firing14Until != 0)
		{
			m_ra3Firing14Due = TRUE;
			if (TheGameLogic->getFrame() < m_ra3Firing14Until)
				subMachineSleep = UPDATE_SLEEP_NONE;
		}
	}
	else
	if (m_ra3Firing14Until != 0)
	{
		if (TheGameLogic->getFrame() >= m_ra3Firing14Until)
		{
			if (m_ra3Firing14Owns)
				getObject()->clearStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_IS_FIRING_WEAPON));
			if (getenv("GGC_RA3_FIRING_LOG") && getenv("GGC_RA3_FIRING_LOG")[0] == '1')
				fprintf(stderr, "[ra3firing] f%u %u %s: IS_FIRING_WEAPON off%s\n", TheGameLogic->getFrame(), (unsigned)getObject()->getID(),
						getObject()->getTemplate()->getName().str(), m_ra3Firing14Owns ? "" : " (not ours: left on)");
			m_ra3Firing14Until = 0;
			m_ra3Firing14Owns = FALSE;
			RA3WeaponStatuses::ra3MonitorFiringOff(getObject());	// (rules 4, E219 12-08 / 12-09, 10'-d MONITOR_SAME_FRAME: its monitor now)
		}
		else
			subMachineSleep = UPDATE_SLEEP_NONE;
	}

	// note that this is all OK with sleepiness, since m_movementComplete can
	// only be set via our statemachine (via friend_startingMove or friend_endMove),
	// which we just called. thus we should
	// never have worry about waking ourselves up when this changes, since
	// if it changes the code will always flow thru here anyway. (srj)
	// OpenCNC (rules 4, F-21c corrected; R39-03 (d) / R39A-21, E3: t22d-2 995 / 996, t22c 1024 drove the way they had to its end
	// after the give-back's cmd 9) a move ended into the empty 6 (AIFollowPathState / RA3UnitFollowPathState with no point): its
	// path and locomotor goal kept, the mover drives it to its end (STAND-IN: what the original does with AI+1080 after 6D9320
	// not read, E0); with no path yet (one still asked for: t22d-2 992 stopped at once, E0) as before. GGC_RA3_STORED_ONESLOT_OLD=1:
	// as before
	if (m_movementComplete && getPath() != nullptr && ra3OneSlotOn() && getStateMachine() != nullptr &&
	    getAIStateType() == AI_FOLLOW_PATH && getStateMachine()->getGoalPathPosition( 0 ) == nullptr)
	{
		m_ra3ReverseMove = FALSE;
		setQueueForPathTime(0);
		m_movementComplete = FALSE;
	}
	// OpenCNC (rules 4, R40D-6; the user 11-27 23:51: as the original) a move's end drops no path by itself: 6D9320
	// (friend_endingMove) sets AI+0x438, which nothing in the original reads (E2: 6D9322 sets it, 76D473 clears it, 797449
	// saves it); a path goes where a state's cleanup drops it (7F6D30 / 802FD0 without status 157 RESET_GOAL_POSITION, E1;
	// ours: RA3UnitMoveToGoalState, RA3MoveToAttackState and the aircraft's 86 drop it themselves, a ground 86 leaves it to
	// below: its path kept to brake on till this update's end, STAND-IN). A move whose cleanup keeps it (AIInternalMoveToState's,
	// 808370 / 80BA70, E1; an 86 with status 157, 802FD0, E1: ra3SetMoveEndKeep) keeps its path and the locomotor's goal here:
	// the mover drives it to its end, nothing else starts or stops it (MT-2's empty 6 above was one case). Its moving look goes
	// (808370: model condition 143). Only while the locomotor's goal is still the path (POSITION_ON_PATH): a goal another
	// state gave it since (an aircraft's park orient's angle after its landing approach, JetAIUpdate's hosted 1019 -> 1013)
	// goes as before (STAND-IN: those classes' cleanups in the original E0; air3_vstep's t38k landing, E3, is the old way's).
	// GGC_RA3_MOVEEND_KEEPPATH_OLD=1: dropped below, as before
	if (m_movementComplete && m_ra3MoveEndKeep && getPath() != nullptr && m_locomotorGoalType == POSITION_ON_PATH &&
		ra3MoveEndKeepPathOn())
	{
		static const Bool s_keepLog = getenv("GGC_RA3_KEEPPATH_LOG") != nullptr;
		if (s_keepLog)
			fprintf(stderr, "[keeppath] f%u %u %s: the move ended, its path kept (state %d, waiting %d, goal %d)\n",
				TheGameLogic->getFrame(), (unsigned)getObject()->getID(), getObject()->getTemplate()->getName().str(),
				(int)getAIStateType(), (int)m_waitingForPath, (int)m_locomotorGoalType);
		m_ra3ReverseMove = FALSE;
		setQueueForPathTime(0);
		getObject()->clearModelConditionState(MODELCONDITION_MOVING);
		m_movementComplete = FALSE;
	}
	m_ra3MoveEndKeep = FALSE;
	if (m_movementComplete)
	{
		m_ra3ReverseMove = FALSE;	// OpenCNC (R11.3): there
		setQueueForPathTime(0);

		const Bool ra3HitTurn = m_locomotorGoalType == ANGLE && RA3WeaponStatuses::ra3HitTurnPending(getObject());	// (rules 4, E195 12-07, NBM-6)
		// destroy path
		destroyPath();
		setLocomotorGoalNone();
		// OpenCNC (rules 4, E195 12-07, the damage package: NBM-6; 6EFBF0 only writes AI +0x224 / +0x228, E1) a turn a HitReactionBehavior
		// asked for after this move ended (the conscript's GoIdleWhenDamaged stopped it, then turned it: the same hit) is kept: its angle
		// still in m_locomotorGoalData (destroyPath and setLocomotorGoalNone change only the type). GGC_RA3_HIT_REACTION_OLD=1: cleared
		if (ra3HitTurn)
			m_locomotorGoalType = ANGLE;
		// (rules 4, E226 12-11, the third cycle's L2; R49-11, r49_result_B 1: AI +0x224's writers, E2; 72C4F0 sends command 5 first, 787500 ->
		// 721AD0 changes the state at once and the move state's exit 70D440 clears the goal, then 6EFBF0 sets the angle, E1; the original has
		// no "the move done, the goal cleared") the angle kept here is the original's result: no longer a STAND-IN (the comment only). Still
		// E1 only (R49B-3, a prediction; the recording's segment E): a command 5 kept while disabled (a dog's bite) and given back later
		// clears the original's angle (70D440); ours keeps it
		// (E249 12-13, the third cycle's group 2 no. 20 L9: t50a e-2 = r50_t50a_result_B 3-2, E3: a bitten conscript is not disabled (the
		// dog is), it stops and turns at once: no command 5 kept, so that case does not come; t50a e-1 = R50TB-14, E3: the turn from F+1's
		// AI update, 45 degrees a frame, as hit_react's) E1 -> E3 (the comment only)

		getObject()->clearModelConditionState(MODELCONDITION_MOVING);

		Coord3D goalPos;
		if (TheAI->pathfinder()->goalPosition(getObject(), &goalPos))
		{
			// Pop to goal - This shouldn't happen (often), but make sure we got to where we're going.
			Real dx = goalPos.x-getObject()->getPosition()->x;
			Real dy = goalPos.y-getObject()->getPosition()->y;
			if (dx*dx+dy*dy>=PATHFIND_CELL_SIZE_F*PATHFIND_CELL_SIZE_F)
			{
				// Too far, so just grid current pos.
				goalPos = *getObject()->getPosition();
				TheAI->pathfinder()->snapPosition(getObject(), &goalPos);
			}
			setFinalPosition(&goalPos);
			TheAI->pathfinder()->updateGoal(getObject(), &goalPos, getObject()->getLayer());
		}
		m_movementComplete = FALSE;
		ignoreObstacle(nullptr);
	}

	// OpenCNC (Red Alert 3, S3): there after a move dragged to face: it turns to the facing (before the order chain:
	// the order is done when the turn is)
	if (m_ra3HasFinalFacing && isIdle() && !getObject()->isEffectivelyDead())
	{
		m_ra3HasFinalFacing = FALSE;
		// (S3-3, IDA round 13 13.2.1: the move machine's RotateToAngle, 87) within 9 degrees it takes the facing at once
		const Bool snapOld = GGC_LOGIC_ENV("GGC_RA3_STARTTURN_OLD") && GGC_LOGIC_ENV("GGC_RA3_STARTTURN_OLD")[0] == '1';
		const Real off = stdAngleDiff(m_ra3FinalFacing, getObject()->getOrientation());
		// (rules 4, M2: not with the new mover, RA3Mover::handles)
		if (!snapOld && !RA3Mover::handles(getObject(), m_curLocomotor) && fabs(off) < PI / 20.0f)
			getObject()->setOrientation(normalizeAngle(m_ra3FinalFacing));
		else if (getenv("GGC_RA3_FACING_LOG") && (UnsignedInt)atoi(getenv("GGC_RA3_FACING_LOG")) == (UnsignedInt)getObject()->getID())
			fprintf(stderr, "[facing] f%u %u S3-3 final facing: face %.0f degrees (from %.0f)\n", TheGameLogic->getFrame(),
				(unsigned)getObject()->getID(), m_ra3FinalFacing * 180.0f / PI, getObject()->getOrientation() * 180.0f / PI);
		else
		{
			Coord3D toward = *getObject()->getPosition();
			toward.x += 100.0f * Cos(m_ra3FinalFacing);
			toward.y += 100.0f * Sin(m_ra3FinalFacing);
			aiFacePosition(&toward, getLastCommandSource());
		}
		subMachineSleep = UPDATE_SLEEP_NONE;
	}

	// OpenCNC (S3-1): the order chain again, after the machine (an object with a chain does not sleep)
	if (RA3OrderChain::afterAIUpdate(getObject(), this))
		subMachineSleep = UPDATE_SLEEP_NONE;

	// OpenCNC (P0-5 path cap, rules 4): a partial path near its end is asked for again (ra3MaybeExtendPath)
	if (m_ra3PathPartial)
		ra3MaybeExtendPath();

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

	if (! obj->isEffectivelyDead() &&
			! obj->isDisabledByType( DISABLED_PARALYZED ) &&
			! obj->isDisabledByType( DISABLED_UNMANNED ) &&
			! obj->isDisabledByType( DISABLED_EMP ) &&
			! obj->isDisabledByType( DISABLED_SUBDUED ) &&
			! obj->isDisabledByType( DISABLED_HACKED ) )
	{
		// If we are dead, don't let the turrets do anything anymore, or else they will keep attacking
		// (OpenCNC S3-2: Red Alert 3's turrets ran before the machine)
		if (ra3FireOn)
			m_ra3FireTurrets = m_ra3FireTurrets || !turretsFirst;	// (FIRE_ROUND: GGC_RA3_FSM_TURRET_OLD=1's turrets in the round too)
		else
		if (!turretsFirst)
			updateTurrets();

		// OpenCNC: Red Alert 3's weapon slots fire at the same time: while attacking, the slots besides the
		// current weapon fire at the victim whenever they are ready (WeaponSet::fireIndependentWeapons)
		// (FIRE_ROUND) the other slots in the round, at the victim it has then
		if (ra3FireOn)
		{
			const char *multiPosOld = GGC_LOGIC_ENV("GGC_RA3_MULTI_TURRET_POS_OLD");
			const Bool allowIndepPos = !(multiPosOld != nullptr && multiPosOld[0] == '1') && getCurrentVictimPos() != nullptr;
			Bool hasSlotOwnTarget = FALSE;
			if (!ra3Aloft && obj->getIndependentWeaponSlots() != 0 && rauMultiTurretOn(obj))
			{
				for (int t = 0; t < MAX_TURRETS; ++t)
					if (m_turretAI[t] != nullptr && m_turretAI[t]->ra3OwnTarget() != nullptr)
						hasSlotOwnTarget = TRUE;
			}
			if (obj->getIndependentWeaponSlots() != 0 && !ra3Aloft &&
			    ((obj->testStatus(OBJECT_STATUS_IS_ATTACKING) && (getCurrentVictim() != nullptr || allowIndepPos)) || hasSlotOwnTarget))
			{
				m_ra3FireIndependent = TRUE;
				subMachineSleep = UPDATE_SLEEP_NONE;
			}
		}
		else
		if (obj->getIndependentWeaponSlots() != 0 && obj->testStatus(OBJECT_STATUS_IS_ATTACKING) && !ra3Aloft)
		{
			const char *multi2Old = GGC_LOGIC_ENV("GGC_RA3_MULTITURRET_2PLUS_OLD");
			const Bool atGroundPos = TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() &&
				!(multi2Old != nullptr && multi2Old[0] == '1') && getStateMachine() != nullptr &&
				getStateMachine()->getGoalObject() == nullptr && getAIStateType() == AI_ATTACK_POSITION;
			if (atGroundPos)
			{
				if (const Coord3D *vPos = getCurrentVictimPos())
				{
					obj->fireIndependentWeapons(vPos);
					subMachineSleep = UPDATE_SLEEP_NONE;
				}
			}
			else if (Object *victim = getCurrentVictim())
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

	// must do death check outside of the state machine update, to avoid corruption
	// (OpenCNC S3-0) the state asked for in Generals' numbers (getCurrentStateID: Red Alert 3's machine has its own)
	if (isAiInDeadState() && !(getCurrentStateID() == AI_DEAD) )
	{
		/// @todo Yikes! If we are not interruptible, and we die, what do we do? (MSB)
		getStateMachine()->clear();
		getStateMachine()->setState( AI_DEAD );
		getStateMachine()->lock("AIUpdateInterface::update");
		// strangely, dead things need to NOT sleep at all. (but they don't stay dead for long,
		// so this is not too bad.)
		subMachineSleep = UPDATE_SLEEP_NONE;
	}

	// OpenCNC (Red Alert 3): the ATTACKING locomotor set (for what has one) before moving
	if (getAIUpdateModuleData()->findLocomotorTemplateVector(LOCOMOTORSET_ATTACKING))
	{
		UpdateSleepTime attackSleep = updateAttackingLocomotorSet();
		if (attackSleep < subMachineSleep)
			subMachineSleep = attackSleep;
	}

	// OpenCNC (rules 4, LC-1; 7D9F10, E1: 73AEA0 after the machine, before 7215B0, the move) the AirborneTarget flag by the
	// height it has now, each AI update with a locomotor, the move or not (ra3AirborneTargetStep). GGC_RA3_AIRBORNE_ATH_OLD=1:
	// after the move, in doLocomotor, as before
	if (ra3AirborneAthOn() && m_curLocomotor != nullptr)
		ra3AirborneTargetStep(getObject(), m_curLocomotor);
	// do this objects movement
	UpdateSleepTime tmp = ra3Aloft ? UPDATE_SLEEP_NONE : doLocomotor();
	if (tmp < subMachineSleep)
		subMachineSleep = tmp;

	// OpenCNC (rules 4, M3 commit C; IDA round 19 A correction 6, E1: aiupd.c 466-491, after 7215B0, the move) the pause
	// and the cap behind another counted down after the machine and the move: a pause of n frames holds n (before: n - 1)
	if (ra3PushOn && !ra3PushOrderOld)
		RA3Push::aiUpdateAfter(getObject());

	// OpenCNC (Red Alert 3): under the sea's surface or not, for the weapons that need one or the other (a submarine:
	// its torpedoes once it is up). Its height above the sea: Object::calculateHeightAboveTerrain. (R11.2 (6)) not
	// so: its SEA_LEVEL_SMOOTH_Z locomotor sets them (Locomotor::handleBehaviorZ), nothing else; GGC_RA3_SUBMERGE_OLD=1:
	// here, as before
	if (TheGlobalData->m_ra3Only && !obj->isEffectivelyDead() && Locomotor::ra3SubmergeOld())
	{
		const Coord3D *pos = obj->getPosition();
		const Real RA3_SUBMERGED_DEPTH = 10.0f;	// as WeaponSet's getVictimAntiMask
		const Bool submerged = obj->getHeightAboveTerrain() < -RA3_SUBMERGED_DEPTH && TheTerrainLogic->isUnderwater(pos->x, pos->y);
		RA3WeaponStatuses::set(obj, "SUBMERGED", submerged);
		RA3WeaponStatuses::set(obj, "SURFACED", !submerged);
	}

#ifdef ALLOW_DEMORALIZE
	RELEASE_CRASH(("If ALLOW_DEMORALIZE is ever defined, this code must be redone to do proper SLEEPY updates. (srj)"));
	// update the demoralized frames if present
	if( m_demoralizedFramesLeft > 0 )
	{
		setDemoralized( m_demoralizedFramesLeft - 1 );
	}
#endif

#ifdef ALLOW_SURRENDER
	RELEASE_CRASH(("If ALLOW_SURRENDER is ever defined, this code must be redone to do proper SLEEPY updates. (srj)"));
	doSurrenderUpdateStuff();
#endif

	// (G-17) 7 ended in this update with a command kept: the next frame's update gives it (ra3LeftFactory)
	if (m_ra3GiveKeptAfterExit)
		subMachineSleep = UPDATE_SLEEP_NONE;

	// (FIRE_ROUND) anything noted: to the round (GameLogic::ra3FireRound); the turrets' sleep of their last round kept (STAND-IN: the
	// original's weapon set never sleeps; ours, as before, not while the AI sleeps)
	if (ra3FireOn)
	{
		if (m_ra3FireTurrets && m_ra3TurretSleepLast < subMachineSleep)
			subMachineSleep = m_ra3TurretSleepLast;
		ra3FireRoundEnqueue();
	}

	m_isInUpdate = FALSE;

	if (m_completedWaypoint != nullptr)
	{
		// sleep NONE here so that it will get reset next frame.
		// this happen infrequently, so it shouldn't be an issue.
		return UPDATE_SLEEP_NONE;
	}
	else
	{
#ifdef SLEEPY_AI
		return subMachineSleep;
#else
		return UPDATE_SLEEP_NONE;
#endif
	}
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
					if (!ra3YieldOn())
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
							if (!ra3YieldOn())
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
/**
 * Invoke the pathfinder to compute a path to the desired location.
 */
Bool AIUpdateInterface::computePath( PathfindServicesInterface *pathServices, Coord3D *destination )
{
	// OpenCNC (e4_r28, r28 B 8.8: 786940 reads AI+336) the path in hand as the request is made (ours drops it just below)
	const Bool ra3HadPath = m_path != nullptr;
	TheAI->pathfinder()->ra3TakeG20NoProgress();	// (e5_r29: this request's own, below)
	TheAI->pathfinder()->ra3TakeG20NoBest();	// (the pathfinding small package: this request's own, below)

	// OpenCNC (P0-5 path cap): an extend keeps the partial path until the new one is there (6B4830 swaps it in)
	// (P-D (4) EMPTYPATH; r31_results_B_p3.md 31.1.12 (1), E1 + E2: 70D310 gp27.c 7113-7180; 7A9580 -> 7A9510 -> 786940 ->
	// 6B3150 / 6B3360 / 6B3250 drop no path) rules 4 (ra3E1R4) and GGC_RA3_EMPTYPATH_OLD unset: the path in hand is held
	// aside, not dropped, while the request searches (m_path none, its partial flag and the locomotor's goal as
	// destroyPath leaves them, so the search is as before); a new path replaces it as before; none found: it is put back
	// (AI+336 untouched) and AI+400 / AI+1082 (the push's blockCount and blocked mark) go to 0. The move states then go on
	// along it (AIInternalMoveToState after its wait, 8084B0; 85's answer, 7F51E0) or, with none, fail at once (as before).
	// The quick paths drop it first, as before. GGC_RA3_EMPTYPATH_OLD=1: dropped first, as before
	s_ra3EmptyKept = FALSE;
	Path *ra3Held = nullptr;
	Bool ra3HeldPartial = FALSE;
	LocoGoalType ra3HeldGoalType = NONE;
	Coord3D ra3HeldGoalData;
	ra3HeldGoalData.zero();
	auto ra3DropHeld = [&]()
	{
		if (ra3Held != nullptr)
		{
			m_path = ra3Held;
			ra3Held = nullptr;
			destroyPath();
		}
	};
	if (!m_isBlockedAndStuck && !m_ra3Extending)	{
		if (m_path != nullptr && Pathfinder::ra3Rules4Game() && Pathfinder::ra3E1R4(getObject()) && !ra3EmptyPathOld())
		{
			ra3Held = m_path;
			ra3HeldPartial = m_ra3PathPartial;
			ra3HeldGoalType = m_locomotorGoalType;
			ra3HeldGoalData = m_locomotorGoalData;
			m_path = nullptr;
			m_ra3PathPartial = FALSE;
			m_waitingForPath = FALSE;
			m_isAttackPath = FALSE;
			setLocomotorGoalNone();
		}
		else
			destroyPath();
	}

	if (canComputeQuickPath())
	{
		ra3DropHeld();
		return computeQuickPath(destination);
	}
	m_retryPath = false;
	Region3D extent;
	TheTerrainLogic->getMaximumPathfindExtent(&extent);
	if (!extent.containsWithin(destination->asCoord2D())) {
		// We're going off the map.
		Coord3D pos = *getObject()->getPosition();
		if (!extent.containsWithin(pos.asCoord2D()))	{
			// We're starting off the map.  Since we're off the map, we can't pathfind so just build a path.
			ra3DropHeld();	// (P-D (4) EMPTYPATH)
			return computeQuickPath(destination);
		}
	}

	// Special case of exit factory. jba.
	if ((getCurrentStateID() == AI_FOLLOW_EXITPRODUCTION_PATH) && canPathThroughUnits()) {	// (S3-0) in Generals' numbers
		ra3DropHeld();	// (P-D (4) EMPTYPATH)
		Bool ok = computeQuickPath(destination);
		if (ok) {
			// OpenCNC (push E change 1, round 24 A 24.1.1.4: AI+1084 is set while leaving the factory, and 7866A0 flags the
			// path with it): the path flagged and scanned (70CD00); Generals' push of the units at the destination is not
			// done (rules 4: Pathfinder::ra3E1R4). GGC_RA3_PUSH_E1_OLD=1: Generals', as before
			if (Pathfinder::ra3E1R4(getObject())) {
				if (m_path != nullptr) {
					m_path->setBlockedByAlly(TRUE);
					if (!getObject()->isKindOf(KINDOF_NO_COLLIDE))
						TheAI->pathfinder()->moveAllies(getObject(), m_path);
				}
			} else
			TheAI->pathfinder()->moveAlliesAwayFromDestination(getObject(), *destination);
			setCanPathThroughUnits(false);
			setGoalPositionClipped(destination, CMD_FROM_AI);
			return ok;
		}
	}

	Path *theNewPath = nullptr;
	TheAI->pathfinder()->setIgnoreObstacleID( getIgnoredObstacleID() );
	Bool ra3Partial = FALSE;	// OpenCNC (P0-5 path cap): the new path is partial
	Bool ra3HierCut = FALSE;	// (round 25 C b4) its hierarchical search was cut (Pathfinder::ra3TakeHierCut)

	Coord3D originalDestination = *destination;
	// sanity check - if destination cell is invalid, don't bother pathing

	LocomotorSurfaceTypeMask surfaces = m_locomotorSet.getValidSurfaces();
	// OpenCNC (push E change 1, round 24 A 24.1.1, E1: 786940): Red Alert 3 asks its line query first, for every goal
	// (0x3E; 0x3C with AI+1084: one asked refused, RA3PushState::yieldRefused); through: the straight path (7866A0),
	// flagged (+31) when it let a friend through or with AI+1084, and scanned. A goal on another layer, or blocked and
	// stuck: as before. GGC_RA3_PUSH_E1_OLD=1: Generals' test for a goal not final, as before. (Round 25 A section 8.0: rules
	// 4 only, Pathfinder::ra3E1R4; under rules 3 the path as before, ra3PathOverStandingAllies' +31)
	const Bool ra3E1 = Pathfinder::ra3E1R4(getObject());
	// (e4_r28; IDA round 28 B 8.8, 28.2.2, E1 + E2: 786940 -> 6B3360) a unit blocked before (AI+400: the push's blockCount
	// > 0) with a path in hand asks with req+56 = 1: this request's line tests (the line query below and the optimizer's)
	// look at moving friends too (69BBF0's ctx+17: one not at its goal cell, not still moving, within 2 s, by 0x20); a
	// first path, an extend (6B4830) and a giving way (6B4CF0) with 0. STAND-INs: the path in hand as computePath begins;
	// 786940's region test (Pack_call440) taken as passed (its other branch, 6B3250 with AI+400 > 0 alone: not mapped).
	// GGC_RA3_LINE_MOVING_OLD=1: never, as before
	struct RA3LineMovingScope
	{
		ObjectID m_was;
		RA3LineMovingScope( ObjectID id ) : m_was( TheAI->pathfinder()->ra3LineMovingId() ) { TheAI->pathfinder()->ra3SetLineMoving( id ); }
		~RA3LineMovingScope() { TheAI->pathfinder()->ra3SetLineMoving( m_was ); }
	};
	const Bool ra3LineMoving = ra3E1 && !Pathfinder::ra3LineMovingOld() && !m_ra3Extending && m_ra3Push.blockCount > 0 && ra3HadPath;
	RA3LineMovingScope ra3LineMovingScope( ra3LineMoving ? getObject()->getID() : INVALID_ID );
	// (e4_bridge, STAND-IN: Pathfinder::ra3G20BridgeOld's note) under rules 4 on a map with Red Alert 3 bridges, a unit that goes
	// on the ground alone (no water, no air: a ship, an amphibious unit or an aircraft is never sent back for a line over a
	// bridge) whose line to the goal crosses a bridge's quadrangle, or whose navmesh path (the mesh has the bridges' layers)
	// goes over a bridge's layer: this request takes the way before E4. Decided for each request from its input alone (the
	// unit, its position, the goal, the bridges as they stand: a broken one has its gaps in the mesh); nothing is kept
	struct RA3BridgeScope
	{
		ObjectID m_was;
		RA3BridgeScope( ObjectID id ) : m_was( TheAI->pathfinder()->ra3BridgeRequestId() ) { TheAI->pathfinder()->ra3SetBridgeRequest( id ); }
		~RA3BridgeScope() { TheAI->pathfinder()->ra3SetBridgeRequest( m_was ); }
	};
	Bool ra3NeedsBridge = FALSE;
	{
		const LocomotorSurfaceTypeMask ra3Surf = m_locomotorSet.getValidSurfaces();
		// (e6_r30; r30 A B6 9) with the bridges' layers on the 20-unit cells (rules 4, GGC_RA3_G20_LAYERS_OLD unset) no request
		// is sent this way: the 20-unit search crosses the bridges itself
		if (ra3E1 && !Pathfinder::ra3G20BridgeOld() && !TheAI->pathfinder()->ra3G20LayersBuilt() && (ra3Surf & LOCOMOTORSURFACE_GROUND) != 0
			&& (ra3Surf & (LOCOMOTORSURFACE_WATER | LOCOMOTORSURFACE_AIR)) == 0
			&& getObject()->getLayer() == LAYER_GROUND && TheTerrainLogic->getLayerForDestination(destination) == LAYER_GROUND
			&& TheTerrainLogic->hasRA3Bridge() && TheAI->pathfinder()->ra3Grid20On(getObject(), ra3Surf))
		{
			ra3NeedsBridge = TheTerrainLogic->lineCrossesRA3Bridge(getObject()->getPosition(), destination);
			if (!ra3NeedsBridge && OpenCNCRules::pathPart(OpenCNCRules::PATH_NAVQUERY) && TheNavMesh != nullptr
				&& NavMeshSystem::kindOf(getObject()) >= 0)
			{
				Bool toNearest = FALSE;
				Path *nav = TheNavMesh->findPath(getObject(), getObject()->getPosition(), destination, &toNearest);
				if (nav != nullptr)
				{
					for (PathNode *q = nav->getFirstNode(); q != nullptr && !ra3NeedsBridge; q = q->getNext())
						if (q->getLayer() != LAYER_GROUND)
							ra3NeedsBridge = TRUE;
					deleteInstance(nav);
				}
			}
			if (ra3NeedsBridge && RA3Push::logs(getObject()))
				fprintf(stderr, "[g20] f%u %u: toward %.0f %.0f over a bridge: the way before E4\n", TheGameLogic->getFrame(),
					(unsigned)getObject()->getID(), destination->x, destination->y);
		}
	}
	RA3BridgeScope ra3BridgeScope( ra3NeedsBridge ? getObject()->getID() : TheAI->pathfinder()->ra3BridgeRequestId() );
	if (ra3LineMoving && RA3Push::logs(getObject()))
		fprintf(stderr, "[yield] f%u %u %s: a request with req+56 (blocked count %d): its line tests see moving friends\n",
			TheGameLogic->getFrame(), (unsigned)getObject()->getID(), getObject()->getTemplate()->getName().str(), m_ra3Push.blockCount);
	// (push E change 1, round 25 A 25.1.5 (2) / (3), E1: 70D950 -> 6B4830 -> 6A61A0) an extend of a partial path Red Alert
	// 3's NORMAL search gave (the cost mode: m_ra3PathFromSearch) searches on from the old path: seeded with it from the node
	// the unit's piece of it starts at (Pathfinder::ra3SeedSearch), straight into that search (no line query, no navmesh);
	// its +31 its own; none found: as any extend (the closest path, below). GGC_RA3_EXTEND_SEED_OLD=1: as before
	Bool ra3FromSearch = FALSE;
	Bool ra3SeedTried = FALSE;
	if (ra3E1 && m_ra3Extending && m_ra3PathFromSearch && m_path != nullptr && !m_isBlockedAndStuck
		&& !Pathfinder::ra3ExtendSeedOld())
	{
		PathNode *segStart = nullptr;
		// (the four-switch package B, T6-2; r32 B section 6, E1 + E3: 6B4830 -> 69D770 on the raw chain's copy, then 6A61A0 from
		// its cursor) the seeds from the path's seed cursor, moved now to the unit's position on the raw chain (speed 0);
		// GGC_RA3_G20_SEED_OLD=1: the node of the piece nearest the unit (ra3PathLeft), as before
		if (Pathfinder::ra3SeedCursorOn())
		{
			m_path->ra3UpdateSeedCursor( *getObject()->getPosition() );
			segStart = m_path->ra3SeedCursorNode();
		}
		else
			ra3PathLeft(m_path, *getObject()->getPosition(), &segStart);
		ra3SeedTried = TRUE;
		TheAI->pathfinder()->ra3SetAllyCostMode(TRUE);
		TheAI->pathfinder()->ra3SetWantPartial(TRUE);
		TheAI->pathfinder()->ra3SetSeed(m_path, segStart);
		theNewPath = pathServices->findPath(getObject(), m_locomotorSet, getObject()->getPosition(), destination);
		TheAI->pathfinder()->ra3SetSeed(nullptr, nullptr);
		TheAI->pathfinder()->ra3SetWantPartial(FALSE);
		TheAI->pathfinder()->ra3SetAllyCostMode(FALSE);
		const Bool seededPartial = TheAI->pathfinder()->ra3TakePartial();
		ra3HierCut = TheAI->pathfinder()->ra3TakeHierCut(getObject()->getID());	// (e4_r28) its route search cut again: the extend at once
		if (theNewPath != nullptr && theNewPath->getFirstNode() == nullptr)
		{
			deleteInstance(theNewPath);
			theNewPath = nullptr;
		}
		ra3Partial = theNewPath != nullptr && seededPartial;
		ra3FromSearch = theNewPath != nullptr;
		if (RA3Push::logs(getObject()))
			fprintf(stderr, "[yield] f%u %u %s: extend seeded from %.0f %.0f: %s%s%s\n", TheGameLogic->getFrame(),
				(unsigned)getObject()->getID(), getObject()->getTemplate()->getName().str(),
				segStart != nullptr ? segStart->getPosition()->x : 0.0f, segStart != nullptr ? segStart->getPosition()->y : 0.0f,
				theNewPath != nullptr ? "a path" : "none", ra3Partial ? " (partial)" : "",
				theNewPath != nullptr ? (theNewPath->getBlockedByAlly() ? ", flagged" : "") : "");
	}
	// OpenCNC (rules 4, P2 LINE_NOW) 786940's tests before its line query (ra3LineCase; requestPath's at once takes the same):
	// the goal or the unit off the map: the straight path; a layer 2-15 (the unit's or the goal's): no line query (the search
	// below); GGC_RA3_LINE_NOW_OLD=1: the line query when the goal's layer is the unit's, as before
	const Bool ra3LineNew = ra3E1 && ra3LineNowOn();
	const Int ra3Line = ra3LineNew ? ra3LineCase(getObject(), destination) : RA3_LINE_QUERY;
	if (ra3SeedTried) {
		// (above)
	}
	else if (ra3E1 && !m_isBlockedAndStuck && (TheTerrainLogic->getLayerForDestination(destination) == getObject()->getLayer() || (ra3LineNew && ra3Line != RA3_LINE_NONE))) {
		// OpenCNC (rules 4, T38-1) AI+1084: one asked refused, or leaving its factory (the root in 7: 802610 / 802690; t38m's three
		// exit queries b26 = 1, E3) unless GGC_RA3_EXIT_1084_OLD=1 (ra3Ai1084). STAND-IN: the first request in 7 still takes
		// Generals' quick path above (canPathThroughUnits), flagged as this one would be
		const Bool ai1084 = ra3Ai1084();
		Bool passed = FALSE;
		const UnsignedInt flags = ai1084 ? 0x3C : 0x3E;
		if (ra3Line == RA3_LINE_OFFMAP || (ra3Line == RA3_LINE_QUERY && TheAI->pathfinder()->ra3LineQuery(getObject(), *getObject()->getPosition(), originalDestination, flags, FALSE, &passed))) {
			// the straight path (computeQuickPath's two nodes), handed over below as the others are (the curve, the goal
			// on the path, the scan: 70D310)
			theNewPath = newInstance(Path);
			theNewPath->prependNode( destination, LAYER_GROUND );
			Coord3D from = *getObject()->getPosition();
			from.z = destination->z;
			theNewPath->prependNode( &from, getObject()->getLayer() );
			theNewPath->getFirstNode()->setNextOptimized(theNewPath->getFirstNode()->getNext());
			theNewPath->setBlockedByAlly(passed || ai1084);
			if (RA3Push::logs(getObject()))
				fprintf(stderr, "[yield] f%u %u %s: line query 0x%X through%s\n", TheGameLogic->getFrame(),
					(unsigned)getObject()->getID(), getObject()->getTemplate()->getName().str(), flags,
					(passed || ai1084) ? ", flagged" : "");
		}
	}
	else if (!m_isFinalGoal && TheAI->pathfinder()->isLinePassable( getObject(), surfaces,
			getObject()->getLayer(), *getObject()->getPosition(), originalDestination, false, true)) {
		ra3DropHeld();	// (P-D (4) EMPTYPATH)
		return computeQuickPath(destination);
	}

	// (P2 LINE_NOW) requestPath served this one at once for its line: computePath's line test must have said so too (else
	// it searches in the request; a log, nothing else)
	if (s_ra3LineNowFor == getObject()->getID() && theNewPath == nullptr)
		fprintf(stderr, "[linenow] f%u %u %s: MISMATCH: served at once but computePath's line test refused\n", TheGameLogic->getFrame(),
			(unsigned)getObject()->getID(), getObject()->getTemplate()->getName().str());
	PathfindLayerEnum destinationLayer = TheTerrainLogic->getLayerForDestination(destination);
	// OpenCNC (rules 4, SG2 11-22, E30; IDA r27 gp27.c 786940, w27.c 6B26E0, r18 fsm_child.c 801F90 / 7F51E0, E1;
	// claude_docs/r37_result_A.md 2.7) the original has no navmesh: a goal Generals' cells refuse goes to the 20-unit search as
	// any other for a unit it serves (the goal snapped first: 690F20 / pick with 696FC0), whose failure gives its best cell's
	// partial path (6B26E0), not (C3)'s navmesh line (nor SURFGOAL (b)'s cut of it). A unit the 20-unit search does not serve
	// (a ship) keeps (C3) and (b). STAND-IN: a goal on a bridge's layer, or under a bridge's deck, keeps (C3) too (the
	// original's pick on the bridge's layer and its layered search are not ours yet; t30_bridge: the scenario's order on the
	// deck (z 280) reaches 85 at z 80, layer 1, and our search's extend backs it off to the bridge's end; sg2_rows G-11 /
	// G-16).
	// GGC_RA3_NAVMESH_GOAL_OLD=1: (C3) for every unit, as before
	// OpenCNC (rules 4, bridge package 2, E45 11-24; GGC_RA3_DECK_GOAL_OLD; claude_docs/bridge2_plan_1123.md, bridge2_1124.md)
	// the STAND-IN above narrowed: a goal on a bridge's layer (2..14; the layers built) goes to the 20-unit layered search as
	// any other, not (C3). The original has no navmesh: t38d (E3, 4 / 4: units in the water ordered onto bridge 1's deck: the
	// goal kept on the bridge's layer at z 280, no line query, the NORMAL search, which failed, its partial path (6B26E0)) and
	// t22e (E3: two dogs in the water under the deck ordered onto it went round to the south ramp and stopped on the deck at the
	// clicked cell's centre, z 280; no stop under the click). A ground goal under a deck keeps (C3) (STAND-IN: not seen).
	// GGC_RA3_DECK_GOAL_OLD=1 (or the layers not built, GGC_RA3_G20_LAYERS_OLD=1): a goal on a bridge's layer keeps (C3)
	const Bool ra3NoC3 = ra3E1 && Pathfinder::ra3Rules4Game() && !Pathfinder::ra3NavMeshGoalOld() && !m_isBlockedAndStuck
		&& (destinationLayer == LAYER_GROUND ? TheTerrainLogic->findBridgeAt(destination) == nullptr
			: (destinationLayer > LAYER_GROUND && destinationLayer < LAYER_WALL && !Pathfinder::ra3DeckGoalOld()
				&& TheAI->pathfinder()->ra3G20LayersBuilt()))	// (bridge package 2, DECK_GOAL: above)
		&& TheAI->pathfinder()->ra3Grid20On(getObject(), m_locomotorSet.getValidSurfaces(), TRUE)
		&& !TheAI->pathfinder()->ra3G20FallbackOn(getObject(), destination);
	if (ra3NoC3 && destinationLayer != LAYER_GROUND && theNewPath == nullptr && !ra3SeedTried && RA3Push::logs(getObject()))
		fprintf(stderr, "[deckgoal] f%u %u %s: goal %.2f %.2f %.1f on layer %d: the 20-unit search, not (C3)%s\n", TheGameLogic->getFrame(),
			(unsigned)getObject()->getID(), getObject()->getTemplate()->getName().str(), destination->x, destination->y, destination->z,
			(int)destinationLayer, TheAI->pathfinder()->validMovementPosition( getObject()->getCrusherLevel()>0, destinationLayer,
			m_locomotorSet, destination ) == FALSE ? " (Generals' cells refuse it: (C3) before)" : "");
	if (theNewPath != nullptr || ra3SeedTried)
	{
		// (push E change 1) the line query's straight path, or the extend's seeded search (above)
	}
	else if (!ra3NoC3	// (SG2, NAVMESH_GOAL: above)
		&& TheAI->pathfinder()->validMovementPosition( getObject()->getCrusherLevel()>0, destinationLayer, m_locomotorSet,
			destination ) == FALSE)
	{
		theNewPath = nullptr;
		// (C3) a goal where the unit cannot stand (a ship's on the shore): the navmesh's nearest point, if it has one near;
		// else the grid's closest path searches (for ships: often the whole sea). GGC_NAVMESH_INVALIDGOAL_OLD=1: the grid
		const Bool s_invalidGoalOld = GGC_LOGIC_ENV("GGC_NAVMESH_INVALIDGOAL_OLD") && GGC_LOGIC_ENV("GGC_NAVMESH_INVALIDGOAL_OLD")[0] == '1';
		if (!s_invalidGoalOld && OpenCNCRules::pathPart(OpenCNCRules::PATH_NAVQUERY) && TheNavMesh != nullptr
			&& NavMeshSystem::kindOf(getObject()) >= 0 && NavMeshSystem::layerServed(getObject()->getLayer())
			&& NavMeshSystem::layerServed(destinationLayer) && !m_isBlockedAndStuck)
		{
			Bool toNearest = FALSE;
			theNewPath = TheNavMesh->findPath(getObject(), getObject()->getPosition(), destination, &toNearest);
			// OpenCNC (rules 4, pt1 11-22, E14; STAND-IN, GGC_RA3_INVALIDGOAL_SURF_OLD) a path ending on a cell the unit's surfaces
			// cannot use (the navmesh's near search: the goal itself) cut before it (Pathfinder::ra3HoldPathToSurfaces)
			theNewPath = TheAI->pathfinder()->ra3HoldPathToSurfaces(getObject(), theNewPath);
			if (theNewPath != nullptr)
			{
				theNewPath->markOptimized();
				m_retryPath = true;
			}
		}
	}
	else if (ra3E1 && !m_isBlockedAndStuck && (destinationLayer == LAYER_GROUND || TheAI->pathfinder()->ra3G20LayersBuilt())
		&& TheAI->pathfinder()->ra3Grid20On(getObject(), m_locomotorSet.getValidSurfaces(), TRUE)
		&& !TheAI->pathfinder()->ra3G20FallbackOn(getObject(), destination))
	{
		// OpenCNC (push E rewrite 3, e4_grid20; IDA round 27 A section 8, rules 4): the line query refused, Red Alert 3's
		// NORMAL search (6B3150) on its 20-unit cells with its optimizer (Pathfinder::ra3Grid20Search): no navmesh, no band
		// test; capped: its best cell's path, partial (extended as P0-5's). None: the closest path below.
		// GGC_RA3_GRID20_OLD=1: as before (the navmesh, then the band's grid search)
		TheAI->pathfinder()->ra3SetAllyCostMode(TRUE);
		TheAI->pathfinder()->ra3SetWantPartial(TRUE);
		Path *grid = pathServices->findPath(getObject(), m_locomotorSet, getObject()->getPosition(), destination);
		TheAI->pathfinder()->ra3SetWantPartial(FALSE);
		TheAI->pathfinder()->ra3SetAllyCostMode(FALSE);
		const Bool gridPartial = TheAI->pathfinder()->ra3TakePartial();
		ra3HierCut = TheAI->pathfinder()->ra3TakeHierCut(getObject()->getID());	// (e4_r28) its route search cut: the extend at once
		if (grid != nullptr && grid->getFirstNode() == nullptr)
		{
			deleteInstance(grid);
			grid = nullptr;
		}
		theNewPath = grid;
		ra3Partial = grid != nullptr && gridPartial;
		ra3FromSearch = grid != nullptr;
		if (RA3Push::logs(getObject()))
			fprintf(stderr, "[yield] f%u %u %s: grid20 search: %s%s%s (count %d)\n", TheGameLogic->getFrame(),
				(unsigned)getObject()->getID(), getObject()->getTemplate()->getName().str(),
				grid != nullptr ? "a path" : "none", ra3Partial ? " (partial)" : "",
				grid != nullptr && grid->getBlockedByAlly() ? ", flagged" : "", TheAI->pathfinder()->ra3SearchCount());
	}
	else
	{
		// compute a ground-based path
		// OpenCNC nav redesign P2-3: the Detour navmesh serves the query first;
		// any miss falls through to the grid pathfinder exactly as before.
		// (B1, pathfinding bug 5) The navmesh is the ground layer's land: only
		// for units that go on land alone, on the ground layer both ends; a unit
		// blocked and stuck keeps the grid's patched path.
		// (C3) and the water's: ships and amphibious units too (GGC_NAVMESH_WATER_OLD=1: land alone, as before)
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
			// OpenCNC (rules 4, M3; round 17 fresh check: 70CD00 scans only a path flagged blocked by an ally; test11 crowd
			// / S2 and test12 B, E3: the original goes round standing friends where it can and asks them to give way where it
			// cannot): the navmesh does not see units, so its path over a standing friend
			// (Pathfinder::ra3PathOverStandingAllies) is planned on the grid instead, whose cells of standing friends cost
			// 3 x COST_DIAGONAL more and which flags the path blocked by an ally only when it goes over them; the grid
			// finding none, the navmesh's path stays, so flagged. Only with Red Alert 3's giving way (ra3YieldOn)
			// The cost (3 x COST_DIAGONAL a cell, Generals' grid's) is ours: round 18 (18.2.1) found none in the original, nor
			// that it routes round standing friends (only test11 / test12 B, E3, by their outcome). GGC_RA3_PLAN_ALLY_COST_OFF=1:
			// the navmesh's path as it is (never flagged: no scan on it)
			const Bool s_planCostOff = GGC_LOGIC_ENV("GGC_RA3_PLAN_ALLY_COST_OFF") && GGC_LOGIC_ENV("GGC_RA3_PLAN_ALLY_COST_OFF")[0] == '1';
			// OpenCNC (push E change 1, round 24 A 24.1.2 / section 7.2, E1 + E2): the line query said no; the original's
			// NORMAL search (6B3150) never lets friends block: they cost (+50, +30 a claimed goal) and mark the cells; its
			// optimizer (6ADDD0, 0x3C) straightens past lower-priority ones (+31 when it does). Ours: the navmesh's path when
			// its band holds no standing friend (Pathfinder::ra3BandHasStandingFriends), else the grid's search in the cost
			// mode with Red Alert 3's optimizer; none: the navmesh's, flagged (as E); a capped one: partial, extended (P0-5)
			if (theNewPath != nullptr && !toNearest && ra3E1)
			{
				if (TheAI->pathfinder()->ra3BandHasStandingFriends(getObject(), theNewPath))
				{
					TheAI->pathfinder()->ra3SetAllyCostMode(TRUE);
					TheAI->pathfinder()->ra3SetWantPartial(TRUE);
					Path *grid = pathServices->findPath(getObject(), m_locomotorSet, getObject()->getPosition(), destination);
					TheAI->pathfinder()->ra3SetWantPartial(FALSE);
					TheAI->pathfinder()->ra3SetAllyCostMode(FALSE);
					const Bool gridPartial = TheAI->pathfinder()->ra3TakePartial();
					ra3HierCut = TheAI->pathfinder()->ra3TakeHierCut(getObject()->getID());	// (e4_r28) its route search cut: the extend at once
					const Bool useGrid = grid != nullptr && grid->getFirstNode() != nullptr;
					if (RA3Push::logs(getObject()))
						fprintf(stderr, "[yield] f%u %u %s: standing friends in the band: %s%s%s (count %d)\n", TheGameLogic->getFrame(),
							(unsigned)getObject()->getID(), getObject()->getTemplate()->getName().str(),
							useGrid ? "grid" : "no grid path, the navmesh's flagged", useGrid && gridPartial ? " (partial)" : "",
							useGrid ? (grid->getBlockedByAlly() ? ", flagged" : ", round them") : "", TheAI->pathfinder()->ra3SearchCount());
					if (useGrid)
					{
						deleteInstance(theNewPath);
						theNewPath = grid;
						ra3Partial = gridPartial;
						ra3FromSearch = TRUE;
					}
					else
					{
						if (grid != nullptr)
							deleteInstance(grid);
						theNewPath->setBlockedByAlly(TRUE);
					}
				}
			}
			else if (theNewPath != nullptr && !toNearest && !s_planCostOff && ra3YieldOn()
				&& TheAI->pathfinder()->ra3PathOverStandingAllies(getObject(), theNewPath))
			{
				Path *grid = pathServices->findPath(getObject(), m_locomotorSet, getObject()->getPosition(), destination);
				const Bool useGrid = grid != nullptr && grid->getFirstNode() != nullptr;
				if (RA3Push::logs(getObject()))
					fprintf(stderr, "[yield] f%u %u %s: path over standing friends: %s\n", TheGameLogic->getFrame(),
						(unsigned)getObject()->getID(), getObject()->getTemplate()->getName().str(),
						useGrid ? (grid->getBlockedByAlly() ? "grid, through them" : "grid, round them") : "no grid path, through them");
				if (useGrid)
				{
					deleteInstance(theNewPath);
					theNewPath = grid;
				}
				else
				{
					if (grid != nullptr)
						deleteInstance(grid);
					theNewPath->setBlockedByAlly(TRUE);
				}
			}
			// (C2) the goal cannot be reached: the path goes to the nearest point; try again later, as after the grid's
			// closest path
			if (toNearest)
				m_retryPath = true;
			// (2026-11-02) just out of its factory, in a pocket its own base closes in: the grid only through the
			// building to just beyond it (NavMeshSystem::findPocketExit), the navmesh on from there; before, the grid
			// searched the whole way (about 18000 cells, 40-50 ms: the rules-3 baseline's worst frames).
			// GGC_NAVMESH_POCKET_EXIT_OLD=1: the grid the whole way, as before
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
						static const Bool s_exitLog = getenv("GGC_NAVMESH_STATS") && getenv("GGC_NAVMESH_STATS")[0] == '2';
						if (s_exitLog)
							fprintf(stderr, "[navexit] f%u %s %u: out of its pocket at %.0f %.0f, on to %.0f %.0f\n", TheGameLogic->getFrame(),
								getObject()->getTemplate()->getName().str(), (unsigned)getObject()->getID(), exitPos.x, exitPos.y,
								destination->x, destination->y);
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
			if (m_isBlockedAndStuck) {
				theNewPath = pathServices->patchPath( getObject(), m_locomotorSet,
					getPath(), m_isBlockedAndStuck);
			}	else {
				// OpenCNC (P0-5 path cap, rules 4): Red Alert 3's NORMAL search may give a partial path (6B26E0)
				TheAI->pathfinder()->ra3SetWantPartial( TRUE );
				theNewPath = pathServices->findPath( getObject(), m_locomotorSet, getObject()->getPosition(),
					destination);
				TheAI->pathfinder()->ra3SetWantPartial( FALSE );
				const Bool ra3FindPartial = TheAI->pathfinder()->ra3TakePartial();
				ra3Partial = theNewPath != nullptr && ra3FindPartial;
				// (round 25 C b4) its hierarchical search was cut and kept: the extend at once
				ra3HierCut = TheAI->pathfinder()->ra3TakeHierCut( getObject()->getID() );
			}
		}
	}
	// OpenCNC (P0-5 path cap, p05f gap ii; the user's decision of 2026-11-07): an extend toward a goal the main search
	// cannot reach (its quick test says no way, so it gives none) takes the closest path too, as the first request did;
	// the partial path stays meanwhile. Before, the extend found none and the unit stopped at the first partial path's
	// end (naval: the Naginata 415 from mk). GGC_RA3_PATHCAP_EXTEND_OLD=1: as before
	const Bool ra3ExtendOld = GGC_LOGIC_ENV("GGC_RA3_PATHCAP_EXTEND_OLD") && GGC_LOGIC_ENV("GGC_RA3_PATHCAP_EXTEND_OLD")[0] == '1';
	// OpenCNC (P-B PF-09; GGC_RA3_GENERALS_ZONES_OLD) without Generals' zones the closest path searches our cells without them
	// (Pathfinder::findClosestPath: no hierarchical search). A unit the 20-unit search serves comes here only when that search
	// gave nothing (6B1820's back-off and the partial path came first); STAND-IN: the original gives no path then (pbs2: a
	// miner's dock goal the 20-unit search cannot reach, powers6 line 88, needed it)
	// (P-D (4) EMPTYPATH) a unit with its path held aside has one in hand: no closest path for it (the original delivers none)
	// OpenCNC (rules 4, the pathfinding small package, E49 11-27, the user's decision of 11-27; claude_docs/pf3_1127.md) the
	// 20-unit search served this request and gave no path for want of a best cell (6B26E0 gp27.c 4802-4913: this+204 0 -> no
	// path, E1; Pathfinder::ra3TakeG20NoBest: 1, 2 when its count had reached the cap):
	// - an extend, GGC_RA3_EXTEND_NONE_KEEP_OLD unset: no closest path (p05f gap ii, above, undone for it); the path in hand
	//   stays as it was, partial still (below), followed, and its extend asked for again by the move step's 600 rule
	//   (ra3PathStepped). 6B4830 swaps in a path found only (E1). t22e (E3; claude_docs/r39_result_A_p2.md section 6): the dog
	//   A's extends found no best cell in 11 frames running (f1937-1947, n 500-503), its path kept, the dog swimming on along
	//   it; one again at f1948; up the south ramp, on the deck at f2310. =1: the closest path, as before
	// - a new request with no path in hand (none held aside: EMPTYPATH's above), its search at the cap,
	//   GGC_RA3_NEWREQ_FAIL_IDLE_OLD unset: no closest path, no path; the move fails, the unit idle. t21r5 f7102 (E3;
	//   claude_docs/r39_result_B_p2.md section 7.1): the Guardian 1002 ordered into deep water: the NORMAL search n 501, best 0,
	//   no partial path, no extend, 85 failed (999998 -> 0), it stayed at (1001, 1341). Below the cap (as the start's box
	//   refused: pbs2, powers6 line 88): the closest path, as before (STAND-IN, above). =1: the closest path, as before
	const Int ra3NoBest = TheAI->pathfinder()->ra3TakeG20NoBest();
	const Bool ra3NoBestR4 = theNewPath == nullptr && ra3NoBest != 0 && Pathfinder::ra3Rules4Game();
	const Bool ra3ExtendKeep = ra3NoBestR4 && m_ra3Extending && !ra3ExtendOld
		&& !(GGC_LOGIC_ENV("GGC_RA3_EXTEND_NONE_KEEP_OLD") && GGC_LOGIC_ENV("GGC_RA3_EXTEND_NONE_KEEP_OLD")[0] == '1');
	const Bool ra3NewFailIdle = ra3NoBestR4 && ra3NoBest == 2 && !m_ra3Extending && m_path == nullptr && ra3Held == nullptr
		&& !(GGC_LOGIC_ENV("GGC_RA3_NEWREQ_FAIL_IDLE_OLD") && GGC_LOGIC_ENV("GGC_RA3_NEWREQ_FAIL_IDLE_OLD")[0] == '1');
	{
		static const Bool s_pf3Log = getenv("GGC_RA3_PF3_LOG") != nullptr;	// (a log, not a logic switch)
		if (ra3NoBestR4 && (s_pf3Log || RA3Push::logs(getObject())))
			fprintf(stderr, "[pf3] f%u %u %s at %.1f %.1f to %.1f %.1f: %s, no best cell (%s): %s\n", TheGameLogic->getFrame(),
				(unsigned)getObject()->getID(), getObject()->getTemplate()->getName().str(), getObject()->getPosition()->x,
				getObject()->getPosition()->y, destination->x, destination->y, m_ra3Extending ? "an extend"
				: (m_path != nullptr || ra3Held != nullptr ? "a new request, a path in hand" : "a new request"),
				ra3NoBest == 2 ? "at the cap" : "below the cap", ra3ExtendKeep ? "no closest path, the path in hand kept"
				: (ra3NewFailIdle ? "no closest path, no path (the move fails)" : "as before"));
	}
	if (theNewPath==nullptr && !ra3ExtendKeep && !ra3NewFailIdle && ((m_path==nullptr && ra3Held==nullptr) || (m_ra3Extending && !ra3ExtendOld))) {
		Real pathCostFactor = 0.0f;
		theNewPath = pathServices->findClosestPath( getObject(), m_locomotorSet, getObject()->getPosition(),
			destination, m_isBlockedAndStuck, pathCostFactor, FALSE );
		m_retryPath = true;
		const Bool ra3ClosestCut = TheAI->pathfinder()->ra3TakePartial();	// (OpenCNC P0-5 path cap) cut by the cap
		ra3Partial = theNewPath != nullptr && ra3ClosestCut;
		// OpenCNC (rules 4, SG2 11-22, E30; STAND-IN, GGC_RA3_CLOSEST_SURF_OLD; IDA r27 w27.c 6B26E0, E1: the original's partial
		// path holds only expanded cells, each through 696FC0) the closest path, ending on a 20-unit cell the unit's surfaces
		// cannot use, cut before the first such cell (Pathfinder::ra3HoldPathToSurfaces; t21r5 step 3 f5637: our hydrofoil's
		// into a type 1 cell, the original's stop at the deep water's edge, E3); none left: no path
		theNewPath = TheAI->pathfinder()->ra3HoldPathToSurfaces(getObject(), theNewPath, TRUE);
		if (theNewPath == nullptr)
			ra3Partial = FALSE;
	}
	// (P-D (4) EMPTYPATH) the path held aside: dropped for a new one (below, as before), else put back (70D310)
	if (ra3Held != nullptr)
	{
		m_path = ra3Held;
		ra3Held = nullptr;
		if (theNewPath == nullptr)
		{
			m_ra3PathPartial = ra3HeldPartial;
			m_locomotorGoalType = ra3HeldGoalType;
			m_locomotorGoalData = ra3HeldGoalData;
			m_ra3Push.blockCount = 0;
			m_ra3Push.blockedMark = FALSE;
			s_ra3EmptyKept = TRUE;
			static const Bool s_emptyLog = getenv("GGC_RA3_EMPTYPATH_LOG") != nullptr;	// (a log, not a logic switch)
			if (s_emptyLog || RA3Push::logs(getObject()))
				fprintf(stderr, "[emptypath] f%u %u %s at %.1f %.1f: none to %.1f %.1f, the path in hand to %.1f %.1f kept (70D310)\n",
					TheGameLogic->getFrame(), (unsigned)getObject()->getID(), getObject()->getTemplate()->getName().str(),
					getObject()->getPosition()->x, getObject()->getPosition()->y, destination->x, destination->y,
					m_path->getLastNode() != nullptr ? m_path->getLastNode()->getPosition()->x : 0.0f,
					m_path->getLastNode() != nullptr ? m_path->getLastNode()->getPosition()->y : 0.0f);
		}
	}
	TheAI->pathfinder()->setIgnoreObstacleID( INVALID_ID );
	// OpenCNC (diagnosis, 2026-11-04): GGC_PATH_LOG=<object ID>: each path computePath gives that unit, with the layer of
	// each node ("[pathlog]"); only prints
	static const UnsignedInt s_pathLogId = getenv("GGC_PATH_LOG") ? (UnsignedInt)atoi(getenv("GGC_PATH_LOG")) : 0u;
	if (s_pathLogId != 0u && (UnsignedInt)getObject()->getID() == s_pathLogId)
	{
		const Coord3D *p = getObject()->getPosition();
		Int count = 0;
		for (PathNode *n = theNewPath != nullptr ? theNewPath->getFirstNode() : nullptr; n != nullptr; n = n->getNext())
			++count;
		fprintf(stderr, "[pathlog] f%u %u state %d at %.0f %.0f %.0f layer %d to %.0f %.0f %.0f (layer %d)%s%s, %d nodes:",
			TheGameLogic->getFrame(), (unsigned)getObject()->getID(), (int)getCurrentStateID(), p->x, p->y, p->z,
			(int)getObject()->getLayer(), originalDestination.x, originalDestination.y, originalDestination.z,
			(int)TheTerrainLogic->getLayerForDestination(&originalDestination), theNewPath == nullptr ? " none" : "",
			m_retryPath ? " retry" : "", count);
		Int k = 0, lastLayer = -1;
		for (PathNode *n = theNewPath != nullptr ? theNewPath->getFirstNode() : nullptr; n != nullptr; n = n->getNext(), ++k)
			if (k % 8 == 0 || n->getNext() == nullptr || (int)n->getLayer() != lastLayer)
			{
				fprintf(stderr, " %d(%.0f %.0f L%d)", k, n->getPosition()->x, n->getPosition()->y, (int)n->getLayer());
				lastLayer = (int)n->getLayer();
			}
		fprintf(stderr, "\n");
	}
	if (theNewPath) {
		// destroy previous path
		destroyPath();
		m_path = theNewPath;
		// (the four-switch package B; r32 B R32-08 4: 6B4830) an extend's path: its cursor the head, t 0, then 69D770 with the
		// unit's position (no speed: no 600 rule)
		if (m_ra3Extending && Pathfinder::ra3SeedCursorOn() && ra3E1)
		{
			m_path->ra3ResetCursor();
			m_path->ra3UpdateCursor( *getObject()->getPosition(), TRUE );
		}
		// OpenCNC (P0-5 path cap, rules 4): a partial path is asked for again near its end (ra3MaybeExtendPath), for the
		// goal asked now; one ending where the unit is (no way on) is taken as complete
		// (e4_r28, the coordinator's (c); STAND-IN: Pathfinder::ra3G20NoteStuck) a 20-unit search's path: one such turns the
		// unit's requests toward this goal to the way before E4, asked again at once; any other clears the net
		// (e5_r29) the 20-unit search's path (not the net's, not a bridge's)
		const Bool ra3G20Searched = ra3E1 && ra3FromSearch
			&& TheAI->pathfinder()->ra3Grid20On(getObject(), m_locomotorSet.getValidSurfaces(), TRUE)
			&& !TheAI->pathfinder()->ra3G20FallbackOn(getObject(), &originalDestination);
		const Bool ra3G20Path = ra3G20Searched && !Pathfinder::ra3G20FallbackOld();
		Bool ra3G20Stuck = FALSE;
		// (e5_r29; IDA round 29 A 29.1.3, E1: 6B26E0 has no distance rule) the 20-unit search's partial path is complete only
		// as 6B26E0 / 6988B0 say (Pathfinder::ra3Grid20Search) with GGC_RA3_G20_COMPLETE_OLD=0: no 40 here (off by default:
		// within 40 of the unit too, and the net, as before). STAND-IN (the net kept, e5_r29): complete by 6B26E0 (its best cell the old path's end:
		// no way on found) sets the net off instead (hiercap: the route through a gap our regions, ZONE's STAND-IN, let by and
		// the 2 x 2 box does not; the original's way there not known: test19 H1). GGC_RA3_G20_FALLBACK_OLD=1: never
		if (ra3G20Searched && !Pathfinder::ra3G20CompleteOld() && TheAI->pathfinder()->ra3TakeG20NoProgress())
			ra3G20Stuck = TRUE;
		if (ra3Partial && theNewPath->getLastNode() != nullptr && (!ra3G20Searched || Pathfinder::ra3G20CompleteOld()))
		{
			const Coord3D *end = theNewPath->getLastNode()->getPosition();
			const Coord3D *at = getObject()->getPosition();
			const Real ex = end->x - at->x;
			const Real ey = end->y - at->y;
			if (ex * ex + ey * ey <= RA3_PATH_EXTEND_DIST * RA3_PATH_EXTEND_DIST)
			{
				ra3Partial = FALSE;
				ra3G20Stuck = TRUE;
			}
		}
		if (ra3G20Path && TheAI->pathfinder()->ra3G20NoteStuck(getObject(), &originalDestination, ra3G20Stuck))
		{
			ra3Partial = TRUE;	// (the net: asked again at once, the way before E4: not seeded, the navmesh's first)
			ra3HierCut = TRUE;
			ra3FromSearch = FALSE;
			if (RA3Push::logs(getObject()))
				fprintf(stderr, "[g20] f%u %u: the 20-unit search is stuck (its partial path ends where the unit is): the way before E4 toward %.0f %.0f\n",
					TheGameLogic->getFrame(), (unsigned)getObject()->getID(), originalDestination.x, originalDestination.y);
		}
		m_ra3PathPartial = ra3Partial;
		m_ra3PathFromSearch = ra3Partial && ra3FromSearch;	// (push E change 1: its extend is seeded)
		m_ra3ExtendNow = ra3Partial && ra3HierCut;	// (round 25 C b4)
		// (e5_r29; r29 A 29.1.1 (1), E1: 6ABD90 -> 6D9200) the 20-unit route search cut: its extend in ring 1, this frame while
		// the frame's count is under its budget, the path partial or not (6D9200 is the cut's; 6B4830 extends any path: seeded,
		// toward this goal). Unless GGC_RA3_ROUTE_RESUME_OLD=1 (on by default in a rules-4 game since the four-switch package B;
		// =1: a partial path's, through the queue, as before)
		if (ra3HierCut && ra3FromSearch && ra3G20Searched && Pathfinder::ra3Ring1On())
		{
			m_ra3ExtendNow = TRUE;
			m_ra3PathFromSearch = TRUE;
			m_ra3ExtendGoal = originalDestination;
			TheAI->pathfinder()->ra3PushRing1(getObject()->getID());
		}
		if (ra3Partial)
		{
			m_ra3ExtendGoal = originalDestination;
			m_retryPath = true;
		}
		if (getCurLocomotor() && getCurLocomotor()->isUltraAccurate()) {
			// Move exactly to the destination.  Normal ground pathfinding moves to a gridded location.
			theNewPath->updateLastNode(&originalDestination);
		}
		// OpenCNC (IDA round 14, 14.4.1) Red Alert 3: a path with straight lines stops it if too sharp a step ahead
		if (getCurLocomotor())
			getCurLocomotor()->ra3NewPath(getObject(), m_path);
		// (P-D PF-04) the curve written into the path there (the original's 6AD3A0 comes before 6B4830): an extend's cursor put
		// on it again as 6B4830 puts it (the head, t 0, then 69D770 with the unit's position, no speed), the mover's with it
		if (m_ra3Extending && Pathfinder::ra3SeedCursorOn() && ra3E1 && m_path->ra3Curved())
		{
			m_path->ra3ResetCursor();
			m_path->ra3UpdateCursor( *getObject()->getPosition(), TRUE );
			if (m_ra3Mover != nullptr)
				m_ra3Mover->ra3TakeCursor( m_path );
		}
		setLocomotorGoalPositionOnPath();
 		if( !getObject()->isKindOf(KINDOF_NO_COLLIDE))// If I don't collide with things, I don't need to tell them to get out of the way
			TheAI->pathfinder()->moveAllies(getObject(), theNewPath);
	} else {
		// OpenCNC (P0-5 path cap): an extend that found none: the partial path is all there is (no more extends)
		// (the pathfinding small package, GGC_RA3_EXTEND_NONE_KEEP_OLD unset: above) one the 20-unit search found no best cell
		// for: as it was (partial, extended again)
		if (m_ra3Extending && !ra3ExtendKeep)
			m_ra3PathPartial = FALSE;
		// Keep using the old path.
 		if (m_path && m_isBlockedAndStuck) {
			destroyPath();
			// Stop and wait one second.

			setQueueForPathTime(LOGICFRAMES_PER_SECOND);
			Coord3D goalPos;
			Object *obj = getObject();
			goalPos = *obj->getPosition();
			TheAI->pathfinder()->snapPosition(obj, &goalPos);
			setFinalPosition(&goalPos);
			setLocomotorGoalNone();

			m_blockedFrames = 0;
			m_isBlocked = FALSE;
			m_isBlockedAndStuck = FALSE;
		}
	}
	// timestamp when the path was created
	m_pathTimestamp = TheGameLogic->getFrame();

	m_blockedFrames = 0;
	m_isBlockedAndStuck = FALSE;
	if (m_path)
		return TRUE;

	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/**
 * Invoke the pathfinder to compute a path to attack the current victim.
 */
Bool AIUpdateInterface::ra3CirclePathOn( const Object *obj )
{
	if (GGC_LOGIC_ENV("GGC_RA3_W_ATTACKPATH_OLD") && GGC_LOGIC_ENV("GGC_RA3_W_ATTACKPATH_OLD")[0] == '1')
		return FALSE;
	if (obj == nullptr || !RA3Mover::wingsOn(obj))
		return FALSE;
	const AIUpdateInterface *ai = const_cast<Object *>(obj)->getAI();
	const JetAIUpdate *jet = ai != nullptr ? ai->getJetAIUpdate() : nullptr;
	return jet != nullptr && jet->friend_ra3CirclesForAttack();
}

//-------------------------------------------------------------------------------------------------
Bool AIUpdateInterface::computeAttackPath( PathfindServicesInterface *pathServices, const Object *victim, const Coord3D* victimPos )
{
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
	const Bool ra3CircleNoRange = !landBound && ra3CirclePathOn(source) && Weapon::ra3BirthReloadAllOn() && source->isAboveTerrain();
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
		if (ra3CirclePathOn(source))
		{
			if (m_path != nullptr && m_ra3Mover != nullptr && m_ra3Mover->madeFrom(m_path))
			{
				const RA3MoverPath &mp = m_ra3Mover->getPath();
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
		const JetAIUpdate *jet = getJetAIUpdate();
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
					m_ra3ReverseMove = TRUE;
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
	m_ra3PathPartial = FALSE;	// OpenCNC (P0-5 path cap)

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
	m_ra3MoveEndKeep = FALSE;	// OpenCNC (rules 4, R40D-6)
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
	m_ra3MoveEndKeep = FALSE;	// OpenCNC (rules 4, R40D-6): set again by a cleanup that keeps the path (ra3SetMoveEndKeep)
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
/** (S-E1) the winged hold's mover (RA3Mover::holdStep): the one the path moves use, made here if there is none yet */
RA3Mover *AIUpdateInterface::ra3MoverForHold()
{
	if (m_ra3Mover == nullptr)
		m_ra3Mover = newInstance(RA3Mover);
	return m_ra3Mover;
}

//-------------------------------------------------------------------------------------------------
Real AIUpdateInterface::ra3LocomotorCurrentSpeed() const
{
	if (m_curLocomotor == nullptr)
		return 0.0f;
	const Object *obj = getObject();
	if (m_ra3Mover != nullptr && (RA3Mover::handles(obj, m_curLocomotor) || RA3Mover::wingsOn(obj) || RA3Mover::hoverFlyOn(obj, m_curLocomotor)))
	{
		const UnsignedInt now = TheGameLogic->getFrame();
		const Bool activeNow = m_ra3Mover->takePose(now, nullptr, nullptr, nullptr);
		if (m_locomotorGoalType == NONE && !activeNow)
			return 0.0f;
		if (activeNow || m_ra3Mover->steppedBefore(now))
			return m_ra3Mover->getLoco().speed;
		return 0.0f;
	}
	return obj->getPhysics() != nullptr ? obj->getPhysics()->getVelocityMagnitude() : 0.0f;
}

Bool AIUpdateInterface::ra3LocomotorSpeedAbove( Real threshold ) const
{
	return m_curLocomotor != nullptr && ra3LocomotorCurrentSpeed() > threshold;
}

Bool AIUpdateInterface::ra3WeaponSlotAllowsFireInAbility( WeaponSlotType wslot ) const
{
	if (!TurretAI::ra3AbilityActiveOn())
		return TRUE;
	const Object *obj = getObject();
	if (!RA3WeaponStatuses::isOn(obj, "SPECIAL_ABILITY_PACKING_UNPACKING_OR_USING"))
		return TRUE;
	for (int t = 0; t < MAX_TURRETS; ++t)
		if (m_turretAI[t] != nullptr && m_turretAI[t]->ra3OwnsSlot(wslot))
			return m_turretAI[t]->ra3AllowsFireInAbility();
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, M2): doLocomotor's path move with Red Alert 3's mover. 7DCFD0's path case: the speed it wants (its
	top speed at most), held down while blocked (x 0.95 a frame from the blocked speed) and let up after (from 0.3 of it,
	x 1.4 a frame) -- Zero Hour's bump limit with the original's numbers; then Locomotor::locoUpdate_ra3Mover (7D7BA0).
	A path the mover was not made from (one that came another way than Locomotor::ra3NewPath) becomes its curve first. */
void AIUpdateInterface::doRA3MoverStep(Bool &blocked)
{
	Object *obj = getObject();
	if (m_ra3Mover == nullptr)
		m_ra3Mover = newInstance(RA3Mover);
	// (P-D PF-04) the curved path changed in place (ring 2, 6B1F50): taken again as it is, the following goes on (no 76D470)
	if (getPath() != nullptr && getPath() == m_ra3Mover->ra3Source() && m_ra3Mover->ra3TakesAsIs(getPath())
		&& !m_ra3Mover->madeFrom(getPath()))
		m_ra3Mover->ra3Resync(getPath());
	if (!m_ra3Mover->madeFrom(getPath()))
	{
		m_ra3Mover->newPath(obj, m_curLocomotor, getPath());
		if (getPath() != nullptr)
			RA3Push::onPathEnter(obj);	// (M3 commit D) 76D470: the path following starts
	}
	Bool stepBlocked = blocked;	// (7DCFD0's +400 > 0, as 7D7BA0 gets it)
	// (M3 item 2) with the push part on, 7DCFD0's own count (RA3Push::beforeStep): its blocked frames, and no step while
	// it pauses (PAUSING, counted down by the AI's update: RA3Push::aiUpdate); Generals' blocked (processCollision) is not set for it then (GGC_RA3_PUSH_CAP_OLD=1: it is, by
	// a unit following another, for the bump limit)
	if (RA3Push::active(obj))
	{
		const Bool capOld = GGC_LOGIC_ENV("GGC_RA3_PUSH_CAP_OLD") && GGC_LOGIC_ENV("GGC_RA3_PUSH_CAP_OLD")[0] == '1';
		Bool ra3Blocked = FALSE;
		if (!RA3Push::beforeStep(obj, &ra3Blocked))
			return;
		stepBlocked = ra3Blocked;
		blocked = ra3Blocked || (capOld && blocked);
	}
	Real speed = m_desiredSpeed;
	const Real myMaxSpeed = m_curLocomotor->getMaxSpeedForCondition(obj->getBodyModule()->getDamageState());
	if (speed == FAST_AS_POSSIBLE || speed > myMaxSpeed)
		speed = myMaxSpeed;
	if (blocked && speed > m_curMaxBlockedSpeed)
	{
		if (m_bumpSpeedLimit > m_curMaxBlockedSpeed)
			m_bumpSpeedLimit = m_curMaxBlockedSpeed;
		m_bumpSpeedLimit *= 0.95f;
		speed = m_bumpSpeedLimit;
	}
	else
	{
		blocked = FALSE;
		if (m_bumpSpeedLimit < FAST_AS_POSSIBLE)
		{
			if (speed * 0.3f > m_bumpSpeedLimit)
				m_bumpSpeedLimit = speed * 0.3f;
			m_bumpSpeedLimit *= 1.4f;
		}
		if (speed > m_bumpSpeedLimit)
			speed = m_bumpSpeedLimit;
	}
	// OpenCNC (Red Alert 3, bridges, commit 3): the layer from the path, as Generals' path follower takes it (doLocomotor:
	// Path::computePointOnPath, then Pathfinder::updateLayer, which this case does not reach): the bridge layer of the
	// mover's node, of the one before it or of the next one (its nodes keep the pathfinder's layers: RA3Mover::setPath);
	// updateLayer keeps the ground until the unit is on that bridge at its deck's height. With Red Alert 3's bridges
	// (P-D PF-07 (1); r31_trace_T2RR.md section 4, E3: the 16 crossings of T2 / T2R / T2RR) under rules 4 7DCFD0's path case
	// for a unit able to go on the ground (6EFC10): the point this frame's speed (0.1 at least) ahead on its path (691A70: the
	// mover's own sample of this frame, the same call RA3Mover's step makes) classified (85F8C0) inside a segment, else the
	// node's layer (6D3A60), then 69F000 / 6DD870 / 695E80 (Pathfinder::ra3UnitLayerStep). GGC_RA3_UNIT_LAYER_OLD=1: below
	if (RA3BridgeBuilderBehavior::buildsBridges() && Pathfinder::ra3Rules4Game() && !Pathfinder::ra3UnitLayerOld())
	{
		if (RA3Push::canMoveOnGround(obj))
		{
			RA3MoverPath &mp = m_ra3Mover->getPath();
			Int nodeLayer = 1;
			Coord3D at;
			Bool inSegment = FALSE;
			if (mp.head() >= 0)
			{
				RA3MoverGameEnv env;
				const RA3PathSample s = mp.sampleAhead(speed, env);
				if (s.node >= 0 && mp.node(s.node).next >= 0)
				{
					inSegment = TRUE;
					at.x = s.pos.x;
					at.y = s.pos.y;
					at.z = s.pos.z;
				}
				else if (s.node >= 0)
					nodeLayer = mp.node(s.node).layer;
			}
			TheAI->pathfinder()->ra3UnitLayerStep(obj, inSegment ? &at : nullptr, nodeLayer);
		}
	}
	else if (RA3BridgeBuilderBehavior::buildsBridges())
	{
		const RA3MoverPath &mp = m_ra3Mover->getPath();
		const int at = mp.cursor() >= 0 ? mp.cursor() : mp.head();
		PathfindLayerEnum layer = LAYER_GROUND;
		if (at >= 0)
		{
			const RA3MoverNode &n = mp.node(at);
			if (n.prev >= 0 && mp.node(n.prev).layer > LAYER_GROUND)
				layer = (PathfindLayerEnum)n.layer;
			if (n.layer > LAYER_GROUND)
				layer = (PathfindLayerEnum)n.layer;
			if (n.next >= 0 && mp.node(n.next).layer > LAYER_GROUND)
				layer = (PathfindLayerEnum)mp.node(n.next).layer;
		}
		TheAI->pathfinder()->updateLayer(obj, layer);
	}
	m_curLocomotor->locoUpdate_ra3Mover(obj, m_ra3Mover, speed, getPathExtraDistance(), stepBlocked);
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, M3 item 2, GGC_RA3_PUSH_CAP_OLD=1): blocked by other as Generals' processCollision holds a unit
	down (the bump limit at calculateMaxBlockedSpeed), for a unit that follows another instead of the speed cap */
void AIUpdateInterface::ra3OldBlockedSpeed(Object *other)
{
	m_isBlocked = TRUE;
	const Real maxSpeed = calculateMaxBlockedSpeed(other);
	if (maxSpeed < m_curMaxBlockedSpeed)
		m_curMaxBlockedSpeed = maxSpeed;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, M3): 76F200's splice (round 17 fresh check, E1 fsm_frame.c 3997-4119): the way round a unit
	(RA3Push) becomes the path; the curve made anew from it (Locomotor::ra3NewPath, 6AD3A0) */
void AIUpdateInterface::ra3SetDetourPath(Path *path)
{
	if (path == nullptr)
		return;
	// (push E change 2, round 24 A 24.1.3.3, E1: 76F200 splices the detour into the main path, whose +31 stays, and scans
	// it) the path's blocked-by-a-friend flag carried to the detour; GGC_RA3_PUSH_E1_OLD=1: dropped, as before
	// (round 25 A section 8.0: rules 4 only, Pathfinder::ra3E1R4; rules 3 has the scan and its candidate test alone)
	const Bool keepFlag = Pathfinder::ra3E1R4(getObject()) && m_path != nullptr && m_path->getBlockedByAlly();
	// (the four-switch package B, the coordinator 11-16; E1: 76F200 splices into the same path object, its record kept) a
	// partial path stays partial (and its extend's goal and kind): destroyPath cleared it, and the unit stopped at the old
	// partial end for good (game_soviet's Conscript 991, e6b4). Rules 4; GGC_RA3_DETOUR_KEEP_PARTIAL_OLD=1: cleared, as before
	const Bool keepPartial = Pathfinder::ra3Rules4Game() && !(GGC_LOGIC_ENV("GGC_RA3_DETOUR_KEEP_PARTIAL_OLD")
		&& GGC_LOGIC_ENV("GGC_RA3_DETOUR_KEEP_PARTIAL_OLD")[0] == '1');
	const Bool wasPartial = m_ra3PathPartial, wasFromSearch = m_ra3PathFromSearch;
	const Coord3D extendGoal = m_ra3ExtendGoal;
	destroyPath();
	m_path = path;
	if (keepPartial)
	{
		m_ra3PathPartial = wasPartial;
		m_ra3PathFromSearch = wasFromSearch;
		m_ra3ExtendGoal = extendGoal;
	}
	if (keepFlag)
		m_path->setBlockedByAlly(TRUE);
	if (getCurLocomotor())
		getCurLocomotor()->ra3NewPath(getObject(), m_path);
	setLocomotorGoalPositionOnPath();
	m_blockedFrames = 0;
	// (70CD00 on the new path too, round 18: the scan, behind its blocked-by-an-ally gate)
	if (!getObject()->isKindOf(KINDOF_NO_COLLIDE))
		TheAI->pathfinder()->moveAllies(getObject(), m_path);
}

//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::ra3MoverNewPath(Path *path)
{
	if (path == nullptr)
		return;
	if (m_ra3Mover == nullptr)
		m_ra3Mover = newInstance(RA3Mover);
	m_ra3Mover->newPath(getObject(), m_curLocomotor, path);
	// OpenCNC (rules 4, M3 commit D) 76D470: the path following starts (RA3Push::onPathEnter)
	RA3Push::onPathEnter(getObject());
}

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

	if (getObject()->isKindOf(KINDOF_IMMOBILE))
		return UPDATE_SLEEP_FOREVER;

	if (RA3LiftObjectUpdate::isCrashingAirborne(getObject()))
	{
		if (PhysicsBehavior *phys = getObject()->getPhysics())
		{
			phys->scrubVelocity2D(0.0f);
			phys->scrubVelocityZ(0.0f);
		}
		if (m_ra3Mover != nullptr)
			m_ra3Mover->ra3HoverStop();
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
		if (m_locomotorGoalType == NONE && m_ra3Mover != nullptr && RA3Mover::h0ClearOn(getObject()) && !RA3Mover::h0ClearNowOn(getObject()))
			m_ra3Mover->ra3H0Drop();
		if (Pathfinder::ra3Rules4Game() &&
		    !(GGC_LOGIC_ENV("GGC_RA3_STASIS_VEL_SCRUB_OLD") && GGC_LOGIC_ENV("GGC_RA3_STASIS_VEL_SCRUB_OLD")[0] == '1') &&
		    !RA3Mover::wingSpeedCarry(getObject()))
		{
			if (PhysicsBehavior *phys = getObject()->getPhysics())
				phys->scrubVelocity2D(0.0f);
			if (m_ra3Mover != nullptr && getObject()->isDisabledByType(DISABLED_HELD))
				m_ra3Mover->ra3HoverStop();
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
		&& isDoingGroundMovement() && ra3YieldOn() && (!ra3FootprintYieldOn() || !RA3Push::rules3Up(getObject())))
		ra3ForwardYield();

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
						if (getPath() && !isDoingGroundMovement() && RA3Mover::hoverFlyOn(getObject(), m_curLocomotor))
						{
							doRA3MoverStep(blocked);
							m_doFinalPosition = FALSE;
							break;
						}
						const Bool ra3NoPhysPath = getObject()->getPhysics() == nullptr && Locomotor::ra3NoPhysicsMoverOn();
						if (getPath() && (isDoingGroundMovement() || ra3WingsPath || ra3NoPhysPath) && RA3Mover::handles(getObject(), m_curLocomotor))
						{
							doRA3MoverStep(blocked);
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
		if (!ra3AirborneAthOn())
			ra3AirborneTargetStep(getObject(), m_curLocomotor);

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
	if ( JetAIUpdate *jet = ai->getJetAIUpdate() )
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
/** OpenCNC (IDA round 13, 13.5): GGC_RA3_STORED_OLD=1: no stored commands (an ability done leaves the unit idle, as
	before); GGC_RA3_STORED_LOG=1 prints them */
Bool AIUpdateInterface::ra3StoredCommandsOn()
{
	const Bool old = GGC_LOGIC_ENV("GGC_RA3_STORED_OLD") && GGC_LOGIC_ENV("GGC_RA3_STORED_OLD")[0] == '1';
	return !old;
}

Bool AIUpdateInterface::ra3StoredLog()
{
	static const Bool on = getenv("GGC_RA3_STORED_LOG") != nullptr;
	return on;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, S-A4b) the root at rest, by its AIStateType: idle, guard or a stance's state (the original's 0 / 16 /
	93 / 94 / 95, as ra3OrderStance's), where a command's end or failure leaves a unit, a stance's own fight in it included.
	STAND-IN (e12sa4bdiag2, 11-21): the Tank Bounty Hunter's move or attack given back in its hole fails into 95 the frame
	after and is given back again when it comes out (as before S-A4b, the original's: tbmove, togglegive); the miner's
	loop (105 / 14 / 2000-2003) is not at rest: its exit path or an old order is not given back (mining 66) */
static Bool ra3RootAtRest( StateID t )
{
	return t == (StateID)AI_IDLE || t == (StateID)AI_GUARD ||
		t == (StateID)( RA3States::RA3_ONLY_BASE + RA3States::AGGRESSIVE ) ||
		t == (StateID)( RA3States::RA3_ONLY_BASE + RA3States::HOLD_GROUND ) ||
		t == (StateID)( RA3States::RA3_ONLY_BASE + RA3States::HOLD_FIRE );
}

//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::ra3StoreCommand()
{
	// OpenCNC (rules 4, F-21c; R37-21 (c), E1: 787EC0, case 85: 76D500(AI+0x3D0, AI+0x370), the last command run kept whatever
	// the unit is doing now: no state looked at, #79; R39-03 (a) / (b), E3: a working miner's, its ore loop not through 787500,
	// is its birth's cmd 9; the command 85 itself run with its b byte set clears the stored slot at 787500's end).
	// GGC_RA3_STORED_ONESLOT_OLD=1: as before (below)
	if (ra3OneSlotOn())
	{
		m_ra3Has976 = m_ra3HasCurrent && m_ra3Current.getCommandType() != AICMD_NO_COMMAND;
		if (m_ra3Has976)
			m_ra3Kept976 = m_ra3Current;
		m_ra3HasStored = FALSE;
		m_ra3RestorePending = FALSE;
		m_ra3KeptWhileIgnoring = FALSE;
		m_ra3KeptPower = nullptr;
		if (ra3StoredLog())
			fprintf(stderr, "[ra3stored] frame %u object %u: command %d kept to give back (976; the one slot cleared)\n",
				TheGameLogic->getFrame(), (unsigned)getObject()->getID(), m_ra3Has976 ? (int)m_ra3Current.getCommandType() : -1);
		return;
	}
	m_ra3HasStored = m_ra3HasCurrent && m_ra3Current.getCommandType() != AICMD_NO_COMMAND;
	// OpenCNC (rules 4, S-A4b) GGC_RA3_STORED_LOG: the state the switch sees and the one noted (reads only)
	if (ra3StoredLog())
		fprintf(stderr, "[ra3stored] frame %u object %u: at the switch command %d, current state %d (AI type %d), noted %d, pending %d\n",
			TheGameLogic->getFrame(), (unsigned)getObject()->getID(), m_ra3HasStored ? (int)m_ra3Current.getCommandType() : -1,
			getStateMachine() != nullptr ? (int)getMachineStateID() : -1, getStateMachine() != nullptr ? (int)getAIStateType() : -1,
			(int)m_ra3CurrentState, (int)m_ra3CurrentPending);
	// OpenCNC (rules 4, S-A4b; 7DA0D9 gives back the command running before the switch, E3) none when the unit's own machine
	// has put its root in a working state of its own since its last command (a miner's ore loop): neither the state that
	// command put it in nor a rest state (ra3RootAtRest: a failed move in a hole leaves it there; e12sa4bdiag2).
	// GGC_RA3_GIVEBACK_CURRENT_OLD=1: as before
	if ( m_ra3HasStored && !m_ra3CurrentPending && getStateMachine() != nullptr && Pathfinder::ra3Rules4Game() && !( GGC_LOGIC_ENV("GGC_RA3_GIVEBACK_CURRENT_OLD") && GGC_LOGIC_ENV("GGC_RA3_GIVEBACK_CURRENT_OLD")[0] == '1' ) &&
		getMachineStateID() != m_ra3CurrentState && !ra3RootAtRest( (StateID)getAIStateType() ) )
		m_ra3HasStored = FALSE;
	m_ra3RestorePending = FALSE;
	if (m_ra3HasStored)
		m_ra3Stored = m_ra3Current;
	if (ra3StoredLog())
		fprintf(stderr, "[ra3stored] frame %u object %u: command %d stored\n", TheGameLogic->getFrame(),
			(unsigned)getObject()->getID(), m_ra3HasStored ? (int)m_ra3Current.getCommandType() : -1);
}

//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::ra3RestoreStoredCommand()
{
	// OpenCNC (rules 4, F-21c; 773E10 -> 76D5D0 only with AI+0x3D0 set: 76D500 copies it over the stored slot, whatever was
	// kept there, and 0x3D0 = -1) GGC_RA3_STORED_ONESLOT_OLD=1: as before (below)
	if (ra3OneSlotOn())
	{
		if (!m_ra3Has976)
			return;
		m_ra3Stored = m_ra3Kept976;
		m_ra3Has976 = FALSE;
		m_ra3HasStored = TRUE;
		m_ra3KeptWhileIgnoring = FALSE;
		m_ra3KeptPower = nullptr;
		if (ra3StoredLog())
			fprintf(stderr, "[ra3stored] frame %u object %u: 976 over the one slot (command %d)\n", TheGameLogic->getFrame(),
				(unsigned)getObject()->getID(), (int)m_ra3Stored.getCommandType());
	}
	if (!m_ra3HasStored)
		return;
	m_ra3RestorePending = TRUE;
	wakeUpNow();
}

//-------------------------------------------------------------------------------------------------
/** (S-A4 = SM-08 (2)) see AIUpdate.h. 7AF220 -> 7CB909 -> 7AF308 in the message's segment: the old module's command run by the
	new one; ours gives the current command (the last one it was given, ra3StoreCommand's) again as it was, its source too */
void AIUpdateInterface::ra3HandOverCommand()
{
	m_ra3HasStored = FALSE;
	m_ra3Has976 = FALSE;	// (rules 4, F-21c: 7AF220 clears AI+0x3D0)
	m_ra3RestorePending = FALSE;
	// OpenCNC (rules 4, E148 12-05, the launch-point and garrison package B: the Sea-wing's two AI modules, SWITCH_CMD; 7AF220,
	// E1 + E2 + E3: r44_result_B-cont 8-2, R45B-10) the old module's last command is not handed over when it is an attack (the
	// original's -1 / 11 / 12 / 13 / 14 = ours NO_COMMAND / ATTACK_OBJECT / FORCE_ATTACK_OBJECT / ATTACK_TEAM / ATTACK_POSITION:
	// the same numbers, as AICMD_EXIT's 0x19) or when its object is gone (828ED0 (5, 2, 1): idle, from the AI); the new module
	// starts with no command. STAND-IN: ours has one AI module (FIRSTMODULE not done): it is put idle (CMD_FROM_AI).
	// GGC_RA3_AI_SWITCH_CMD_OLD=1: every command handed over, as before
	{
		const char *switchOld = GGC_LOGIC_ENV("GGC_RA3_AI_SWITCH_CMD_OLD");
		if (Pathfinder::ra3Rules4Game() && !(switchOld != nullptr && switchOld[0] == '1') && !getObject()->isEffectivelyDead())
		{
			const AICommandType t = m_ra3HasCurrent ? m_ra3Current.getCommandType() : AICMD_NO_COMMAND;
			Bool drop = t == AICMD_NO_COMMAND || t == AICMD_ATTACK_OBJECT || t == AICMD_FORCE_ATTACK_OBJECT ||
				t == AICMD_ATTACK_TEAM || t == AICMD_ATTACK_POSITION;
			if (!drop && m_ra3Current.ra3ObjectID() != INVALID_ID && TheGameLogic->findObjectByID(m_ra3Current.ra3ObjectID()) == nullptr)
				drop = TRUE;
			if (drop)
			{
				if (ra3StoredLog())
					fprintf(stderr, "[ra3stored] frame %u object %u: command %d not handed over (an attack, none, or its object gone): idle\n",
						TheGameLogic->getFrame(), (unsigned)getObject()->getID(), (int)t);
				ra3DupForget();
				aiIdle(CMD_FROM_AI);
				return;
			}
		}
	}
	if (!m_ra3HasCurrent || m_ra3Current.getCommandType() == AICMD_NO_COMMAND || getObject()->isEffectivelyDead())
		return;
	AICommandParms parms(AICMD_NO_COMMAND, CMD_FROM_AI);
	m_ra3Current.reconstitute(parms);
	const Bool reversing = m_ra3ReverseMove;
	if (ra3StoredLog())
		fprintf(stderr, "[ra3stored] frame %u object %u: command %d handed over (the switch's new AI module)\n", TheGameLogic->getFrame(),
			(unsigned)getObject()->getID(), (int)parms.m_cmd);
	ra3DupForget();	// (S-B, STAND-IN: the original's new AI module has nothing remembered)
	aiDoCommand(&parms);
	if (reversing && m_curLocomotor && m_curLocomotor->ra3CanReverseMove())
		m_ra3ReverseMove = TRUE;
}

//-------------------------------------------------------------------------------------------------
/** (rules 4, E168 12-06, FIRSTMODULE) see AIUpdate.h */
Bool AIUpdateInterface::ra3FirstModuleOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_AI_FIRSTMODULE_OLD");
	return Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

Bool AIUpdateInterface::ra3IsFirstAIModule() const
{
	return getAIUpdateModuleData()->m_ra3FirstAIModule;
}

void AIUpdateInterface::ra3SleepForGood()
{
	setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
}

void AIUpdateInterface::ra3BecomeObjectsAI()
{
	getObject()->ra3SetAI(this);
	SageFsm::ra3SetObjectMachine(getObject(), getStateMachine());
}

/** (rules 4, E168 12-06, FIRSTMODULE; r47_result_C 1-(a) / 1-(b) / 3-3, E1 + E2) see AIUpdate.h. 7AF220: rec = 828ED0(5, 2, 1); 830320
	takes the old module's +0x3D0 (ours m_ra3Current: an ability's 85 copies +0x370 there, the Sea-wing's toggle hands over with no
	store in between); +0x3D0 = -1; the old one asleep (+0x258 = -2); 76F6B0 (the timed statuses moved, the same-way groups left);
	obj+0x374 = new; new +0x258 = 0, awake at now + 1; 7A9750(new, set); rec not -1 / 11-14 -> new's +0x24 vt+0 (rec) now. The old
	module's machine is not touched (no exit, no path dropped, no locomotor goal changed): frozen in 96 till a switch wakes it */
void AIUpdateInterface::ra3SwapTo( AIUpdateInterface *newAI, Int set )
{
	Object *obj = getObject();
	if (newAI == nullptr || newAI == this || obj->getAI() != this)
		return;
	// the command handed over (7AF220 / 830320, E1: the old module's +0x3D0, ours m_ra3Current; its object gone -> 828ED0's default
	// (5, 2, 1): idle from the AI; -1 / 11-14 not given). GGC_RA3_AI_SWITCH_CMD_OLD=1: any but none, as it was (ra3HandOverCommand's)
	const AICommandType t = m_ra3HasCurrent ? m_ra3Current.getCommandType() : AICMD_NO_COMMAND;
	const char *switchOld = GGC_LOGIC_ENV("GGC_RA3_AI_SWITCH_CMD_OLD");
	const Bool gone = t != AICMD_NO_COMMAND && m_ra3Current.ra3ObjectID() != INVALID_ID &&
		TheGameLogic->findObjectByID(m_ra3Current.ra3ObjectID()) == nullptr;
	Int give = 0;	// 0 nothing, 1 the command, 2 idle from the AI
	if (t != AICMD_NO_COMMAND && !obj->isEffectivelyDead())
	{
		if (switchOld != nullptr && switchOld[0] == '1')
			give = 1;
		else if (gone)
			give = 2;
		else if (t != AICMD_ATTACK_OBJECT && t != AICMD_FORCE_ATTACK_OBJECT && t != AICMD_ATTACK_TEAM && t != AICMD_ATTACK_POSITION)
			give = 1;
	}
	AICommandParms parms(AICMD_NO_COMMAND, CMD_FROM_AI);
	if (give == 1)
		m_ra3Current.reconstitute(parms);
	const Bool reversing = m_ra3ReverseMove;
	// the old module: its stored command cleared, asleep for good, its machine as it is (a path request of ours waiting dropped:
	// the original's are made at once, STAND-IN)
	m_ra3HasStored = FALSE;
	m_ra3Has976 = FALSE;
	m_ra3RestorePending = FALSE;
	m_waitingForPath = FALSE;
	setWakeFrame(obj, UPDATE_SLEEP_FOREVER);
	// 76F6B0: the timed statuses go with the object (ours: NO_AUTO_ACQUIRE's, ra3NoAutoAcquireFor)
	newAI->m_ra3NoAutoAcquireUntil = m_ra3NoAutoAcquireUntil;
	m_ra3NoAutoAcquireUntil = 0;
	// the pathfinder's cells: the original's are the object's (+0x10C), ours the module's: handed over
	newAI->m_pathfindCurCell = m_pathfindCurCell;
	newAI->m_pathfindGoalCell = m_pathfindGoalCell;
	newAI->m_ra3AirClaimN = m_ra3AirClaimN;	// (E266 12-16, AIR_GOAL_SPREAD) with the goal cell: the air goal's claim's size
	m_ra3AirClaimN = 0;
	m_pathfindCurCell.x = m_pathfindCurCell.y = -1;
	m_pathfindGoalCell.x = m_pathfindGoalCell.y = -1;
	newAI->ra3BecomeObjectsAI();
	newAI->setWakeFrame(obj, UPDATE_SLEEP(1));
	newAI->ra3TakingOver();
	if (set >= 0)
		newAI->chooseLocomotorSet((LocomotorSetType)set);
	else if (Locomotor::ra3LocoXsdOn(obj) && newAI->getJetAIUpdate() == nullptr)
	{
		const Int defSet = newAI->getAIUpdateModuleData()->m_ra3DefaultLocomotorSet;
		if (defSet > LOCOMOTORSET_NORMAL && defSet < LOCOMOTORSET_COUNT)
			newAI->chooseLocomotorSet((LocomotorSetType)defSet);
	}
	if (ra3StoredLog())
		fprintf(stderr, "[ra3stored] frame %u object %u: AI module handed over (FIRSTMODULE), command %d %s\n", TheGameLogic->getFrame(),
			(unsigned)obj->getID(), (int)t, give == 1 ? "given to the new module" : give == 2 ? "its object gone: idle given" : "not handed over");
	if (give == 1)
	{
		newAI->ra3DupForget();	// (S-B, STAND-IN: as ra3HandOverCommand)
		newAI->aiDoCommand(&parms);
		if (reversing && newAI->m_curLocomotor && newAI->m_curLocomotor->ra3CanReverseMove())
			newAI->m_ra3ReverseMove = TRUE;
	}
	else if (give == 2)
	{
		newAI->ra3DupForget();
		newAI->aiIdle(CMD_FROM_AI);
	}
	// 7CB660's tail: the object's AI takes the set again; its ground movement changed: out of the pathfinder's cells, in again
	AIUpdateInterface *now = obj->getAI();
	if (now != nullptr && set >= 0 && !obj->isEffectivelyDead())
	{
		const Bool ground = now->isDoingGroundMovement();
		now->chooseLocomotorSet((LocomotorSetType)set);
		if (ground != now->isDoingGroundMovement() && TheAI != nullptr && TheAI->pathfinder() != nullptr)
		{
			TheAI->pathfinder()->removePos(obj);
			TheAI->pathfinder()->updatePos(obj, obj->getPosition());
		}
	}
}

//-------------------------------------------------------------------------------------------------
/** (S-A4) see AIUpdate.h */
Bool AIUpdateInterface::ra3GiveBackNowOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_TOGGLE_GIVEBACK_OLD");
	return Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/** (F-21a / F-21b / F-13) see AIUpdate.h */
Bool AIUpdateInterface::ra3GiveBackRememberOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_GIVEBACK_REMEMBER_OLD");
	return Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

Bool AIUpdateInterface::ra3GiveBackSegmentOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_GIVEBACK_SEGMENT_OLD");
	return Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

/** (rules 4, F-21c corrected) see AIUpdate.h */
Bool AIUpdateInterface::ra3OneSlotOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_STORED_ONESLOT_OLD");
	return Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

/** (rules 4, R40D-6) see AIUpdate.h */
Bool AIUpdateInterface::ra3MoveEndKeepPathOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_MOVEEND_KEEPPATH_OLD");
	return Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

/** (rules 4, result-A package 1) see AIUpdate.h */
Bool AIUpdateInterface::ra3AttackMoveMc153On()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_ATTACKMOVE_MC153_OLD");
	return Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

/** (rules 4, R40D-6) see AIUpdate.h */
void AIUpdateInterface::ra3MoveEndAs7F6D30()
{
	static const Int resetGoal = RA3WeaponStatuses::statusIndex("RESET_GOAL_POSITION");
	m_ra3MoveEndKeep = resetGoal >= 0 && RA3WeaponStatuses::isOn(getObject(), resetGoal);
}

/** (rules 4, R40D-6) see AIUpdate.h */
void AIUpdateInterface::ra3AbilityDropsKeptPath()
{
	if (m_path == nullptr || m_isMoving || !ra3MoveEndKeepPathOn())
		return;
	static const Int resetGoal = RA3WeaponStatuses::statusIndex("RESET_GOAL_POSITION");
	if (resetGoal >= 0 && RA3WeaponStatuses::isOn(getObject(), resetGoal))
		return;
	static const Bool s_keepLog = getenv("GGC_RA3_KEEPPATH_LOG") != nullptr;
	if (s_keepLog)
		fprintf(stderr, "[keeppath] f%u %u %s: an ability starts, the path kept past its move dropped (state %d, goal %d)\n",
			TheGameLogic->getFrame(), (unsigned)getObject()->getID(), getObject()->getTemplate()->getName().str(),
			(int)getAIStateType(), (int)m_locomotorGoalType);
	destroyPath();
}

Bool AIUpdateInterface::ra3WakeForGiveBack()
{
	if (!m_ra3RestorePending || !m_ra3HasStored || getObject()->isEffectivelyDead())
		return FALSE;
	if (m_isInUpdate)
		return ra3GiveStoredNow();
	TheGameLogic->friend_awakenUpdateModule(getObject(), this, TheGameLogic->getFrame());
	if (ra3StoredLog())
		fprintf(stderr, "[ra3stored] frame %u object %u: its AI update woken for this frame (the give-back before its machine)\n",
			TheGameLogic->getFrame(), (unsigned)getObject()->getID());
	return TRUE;
}

void AIUpdateInterface::ra3BusyFor( UnsignedInt frames )
{
	if (frames == 0 || getObject()->isEffectivelyDead() || getStateMachine() == nullptr)
		return;
	setLastCommandSource( CMD_FROM_AI );
	getStateMachine()->setTemporaryState( AI_BUSY, (Int)frames );
	if (ra3StoredLog())
		fprintf(stderr, "[ra3stored] frame %u object %u: busy for %u frames (an ability's abort)\n", TheGameLogic->getFrame(),
			(unsigned)getObject()->getID(), frames);
}

//-------------------------------------------------------------------------------------------------
/** (S-A4) see AIUpdate.h. The gate is update()'s ra3StoredWaits (7DA0D9's), the give-back its pending branch's */
Bool AIUpdateInterface::ra3GiveStoredNow()
{
	Object *me = getObject();
	if (!m_ra3RestorePending || !m_ra3HasStored || me->isEffectivelyDead())
		return FALSE;
	const Bool gateOld = GGC_LOGIC_ENV("GGC_RA3_STORED_GATE_OLD") && GGC_LOGIC_ENV("GGC_RA3_STORED_GATE_OLD")[0] == '1';
	if (!gateOld && RA3Push::active(me))
	{
		static const Int ignoreAI = RA3WeaponStatuses::statusIndex("IGNORE_AI_COMMAND");
		static const Int leaving = RA3WeaponStatuses::statusIndex("IS_LEAVING_FACTORY");
		if ((ignoreAI >= 0 && RA3WeaponStatuses::isOn(me, ignoreAI)) || (leaving >= 0 && RA3WeaponStatuses::isOn(me, leaving)) ||
			ra3FrozenNow())
			return FALSE;
		if (m_ra3Mover != nullptr && m_locomotorGoalType != NONE)
		{
			const RA3MoverPath &p = m_ra3Mover->getPath();
			if (p.head() >= 0 && p.cursor() >= 0)
			{
				const Int next = p.node(p.cursor()).next;
				if (p.node(next >= 0 ? next : p.cursor()).special != RA3_NODE_NORMAL)
					return FALSE;
			}
		}
	}
	m_ra3RestorePending = FALSE;
	m_ra3HasStored = FALSE;
	AICommandParms parms(AICMD_NO_COMMAND, CMD_FROM_AI);
	m_ra3Stored.reconstitute(parms);
	const Bool reversing = m_ra3ReverseMove;
	if (ra3StoredLog())
		fprintf(stderr, "[ra3stored] frame %u object %u: command %d given back at once (the switch's or the ability's frame)\n",
			TheGameLogic->getFrame(), (unsigned)me->getID(), (int)parms.m_cmd);
	ra3DupForget();	// (S-B; r34 A (c), E1: 7D9F10)
	// OpenCNC (rules 4, F-21a) through the filter as one of 787500's entries (update()'s pending branch). GGC_RA3_GIVEBACK_REMEMBER_OLD=1: not
	Ra3DupOrderScope ra3Entry( ra3GiveBackRememberOn() );
	aiDoCommand(&parms);
	if (reversing && m_curLocomotor && m_curLocomotor->ra3CanReverseMove())
		m_ra3ReverseMove = TRUE;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** (S-B = SM-04 W-3a) see AIUpdate.h */
//-------------------------------------------------------------------------------------------------
Bool AIUpdateInterface::ra3DupOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_DUPCMD_OLD");
	return Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

/// (S-B) GGC_RA3_DUPCMD_LOG=1: each command dropped ("[dupcmd]"; prints only)
static Bool ra3DupLog()
{
	static const Bool on = getenv("GGC_RA3_DUPCMD_LOG") != nullptr && getenv("GGC_RA3_DUPCMD_LOG")[0] == '1';
	return on;
}

/// (S-B step 2) the original's 787500 entries only (AIUpdate.h ra3DupDrops); GGC_RA3_DUPCMD_ALL_OLD=1: step 1's scope
static Bool ra3DupAllOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_DUPCMD_ALL_OLD");
	return !(v != nullptr && v[0] == '1');
}

Int AIUpdateInterface::s_ra3DupOrders = 0;	// (S-B step 2) Ra3DupOrderScope
Int AIUpdateInterface::s_ra3DupAs = 0;	// (S-B3 B3-3) Ra3DupDetachScope

/// (S-B3 B3-3) the original's 0x59 (the detach, 6F0050) as a type of ours: none of Generals' AICMD
static const Int RA3_DUP_CMD89 = 0x10000 + 0x59;

Bool AIUpdateInterface::ra3DupModuleOn( const char *modOld )
{
	const char *all = GGC_LOGIC_ENV("GGC_RA3_DUPCMD_MODULES_OLD");
	if ( all != nullptr && all[0] == '1' )
		return FALSE;
	const char *one = modOld != nullptr ? ggcLogicEnv( modOld ) : nullptr;
	return !( one != nullptr && one[0] == '1' );
}

Bool AIUpdateInterface::ra3DupForgetOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_DUPCMD_FORGET_OLD");
	return ra3DupOn() && !( v != nullptr && v[0] == '1' );
}

void AIUpdateInterface::ra3DupForgetB3()
{
	if ( ra3DupForgetOn() && RA3StateMachine::usedFor( getObject() ) )
		ra3DupForget();
}

void AIUpdateInterface::ra3DupNote5()
{
	if ( !ra3DupOn() || !RA3StateMachine::usedFor( getObject() ) )
		return;
	ra3DupPassed( (Int)AICMD_IDLE, nullptr, INVALID_ID, FALSE );
}

/// (S-B3 B3-4; E11's review A; r20 A 20.1.4, E1: 755E20 (0x19, order38), 755F10 (0x39, order51) write -1 to 784 / 880 /
/// 976 themselves, +88 or not) ours AICMD_EXIT / AICMD_EXIT_INSTANTLY
static Bool ra3DupExitType( Int type )
{
	return type == (Int)AICMD_EXIT || type == (Int)AICMD_EXIT_INSTANTLY;
}

/// (S-B3 B3-3) GGC_RA3_DUPCMD_NOREMEMBER_OLD=1: only command 48 not remembered (S-B step 2)
static Bool ra3DupNoRememberOld()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_DUPCMD_NOREMEMBER_OLD");
	return v != nullptr && v[0] == '1';
}

/// (S-B3 B3-4) GGC_RA3_DUPCMD_LASTSLOT_OLD=1: every command run writes the stored and last-command slots, as before
static Bool ra3DupLastSlotOld()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_DUPCMD_LASTSLOT_OLD");
	return v != nullptr && v[0] == '1';
}

/// (S-B step 2) GGC_RA3_DUPCMD_NOPOINT_OLD=1: the remembered point compared for a command without a point too (as before
/// 6EFC50's point rule, E2)
static Bool ra3DupNoPointOld()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_DUPCMD_NOPOINT_OLD");
	return v != nullptr && v[0] == '1';
}

/// (S-B step 2, CMD48) whether 6EFC50 remembers this type: the original's command record +88 byte, 828ED0's third argument
/// (the author's E2 reading, r35_tools/builders_out.tsv; to be checked by IDA r35). 1 but in 71B6C0 (command 85: its
/// argument) and ten builders that clear it after the constructor; of those only command 48 (693960, 6939A3) is ours yet
/// (AICMD_MOVE_AWAY_FROM_UNIT): the other nine wait for S-B3. GGC_RA3_DUPCMD_48_OLD=1: every type remembered (sb2c)
static Bool ra3DupRemembers( Int type )
{
	// (S-B3 B3-3; r35 R35-01 (a), E1 + E2: the builders that clear +88) the exits: 4DDBD0 0x19 (order38, 38
	// UnitAIExitGoalState) = ours AICMD_EXIT (the same number, the same state); the detach 71BB40 0x59: RA3_DUP_CMD89
	// (RA3AttachUpdate::detach). STAND-IN (E11's review C): AICMD_EXIT_INSTANTLY (53) is not the original's 0x39 (57, order51
	// UnitAIHordeExitGoalState, a horde's exit; our 53 is the original's 0x35, which has no order function of its own,
	// a_cmdb_out.tsv): not remembered all the same, as every exit of the original clears +88 (0x19 / 0x39 / 0x46-0x50); 0x52
	// (572D80, 6D97D0) and the evacuation's five (0x46-0x50, 82A3A0 / 82A440 / 82A570: the evacuate states' own calls) not
	// matched to ours (our evacuation has its passengers exit by AICMD_EXIT: not remembered as well)
	if ( !ra3DupNoRememberOld() && ( type == (Int)AICMD_EXIT || type == (Int)AICMD_EXIT_INSTANTLY || type == RA3_DUP_CMD89 ) )
		return FALSE;
	const char *v = GGC_LOGIC_ENV("GGC_RA3_DUPCMD_48_OLD");
	return (v != nullptr && v[0] == '1') || type != (Int)AICMD_MOVE_AWAY_FROM_UNIT;
}

/// (S-B, STAND-IN) the original's command 85 (state 96) as a type of ours: none of Generals' AICMD
static const Int RA3_DUP_CMD85 = 0x10000 + 85;
Int AIUpdateInterface::ra3DupAbilityType() { return RA3_DUP_CMD85; }	// (E47) the scenario tool's

Bool AIUpdateInterface::ra3DupDrops( const AICommandParms *parms )
{
	Object *me = getObject();
	if (!ra3DupOn() || !RA3StateMachine::usedFor(me))
		return FALSE;
	// (S-B step 2) only the original's 787500 commands reach 6EFC50: those given in a Ra3DupOrderScope (a player's unit
	// order message, a script action, a scenario's order), the AI player's and the drones' (RA3Orders' origin), command 48
	// from anyone. Any other (a module's or a state's own call: sb2diag2 11-20; STAND-IN, the original's own calls without
	// 787500) neither dropped nor remembered. GGC_RA3_DUPCMD_ALL_OLD=1: step 1's (every command passed remembered)
	const Bool all = ra3DupAllOn();
	if (all && s_ra3DupOrders <= 0 && parms->m_cmd != AICMD_MOVE_AWAY_FROM_UNIT && !RA3Orders::givingAIPlayerOrder() &&
		!RA3Orders::givingSlaveOrder())
		return FALSE;
	const UnsignedInt now = TheGameLogic->getFrame();
	const Int type = s_ra3DupAs != 0 ? s_ra3DupAs : (Int)parms->m_cmd;	// (S-B3 B3-3: the detach as 0x59)
	const Coord3D &p = parms->m_pos;
	const Object *target = parms->m_obj;
	// 6EFC50 (r29 C 29.4.2, E1): the same type (a2+0 == AI+1188); the same object (one given, its id AI+1208's)
	const Bool sameType = type == m_ra3DupType;
	const Bool sameTarget = sameType && target != nullptr && target->getID() == m_ra3DupTarget;
	// the distance: AIIgnore..., or HumanIgnore... for a human player's unit (player +144 == 0) whose last command run was its
	// player's (AI+80 == FROM_PLAYER: r30 C 30.4.4, E1 + E2), the point not zero and within ConsiderHuman... of it in XY
	Real limit = RA3Game::dupIgnoreAIDistance();
	if (sameType && !sameTarget && p.x * p.x + p.y * p.y + p.z * p.z > 1.0e-4f)
	{
		const Player *owner = me->getControllingPlayer();
		const Real dx = p.x - me->getPosition()->x, dy = p.y - me->getPosition()->y;
		const Real consider = RA3Game::dupConsiderHumanDistance();
		if (owner != nullptr && owner->getPlayerType() == PLAYER_HUMAN && getLastCommandSource() == CMD_FROM_PLAYER &&
			dx * dx + dy * dy < consider * consider)
			limit = RA3Game::dupIgnoreHumanDistance();
	}
	// near the remembered point in 3D (AI+1196), compared only when the new point is not zero: |p|^2 > [C1C6F8] = 1e-4 (6EFC8E-
	// 6EFCCD), else not near (6EFCD5 -> 6EFD9B), so a command without a point is the same only by the same object (S-B step 2,
	// NOPOINT: the author's E2 reading, to be checked by IDA r35 #27 (b); GGC_RA3_DUPCMD_NOPOINT_OLD=1: any point). The
	// angle (a2+72 against AI+1264, within 10 degrees: [CB1658] x [BE66D4]) taken as the same: ours carries none, its facing
	// is set after the command (STAND-IN)
	const Bool pointGiven = p.x * p.x + p.y * p.y + p.z * p.z > 1.0e-4f;
	const Real ex = p.x - m_ra3DupPos.x, ey = p.y - m_ra3DupPos.y, ez = p.z - m_ra3DupPos.z;
	const Bool nearPoint = (pointGiven || ra3DupNoPointOld()) && ex * ex + ey * ey + ez * ez <= limit * limit;
	const Bool same = sameType && (sameTarget || nearPoint);
	// within 6D8E40() x 5 = 75 frames of the last one passed (AI+1284): dropped, the frame not changed. Step 2: any command
	// that reaches here; GGC_RA3_DUPCMD_ALL_OLD=1: only the drones' (ORIGIN_SLAVE: step 1)
	if (same && now - m_ra3DupFrame < (UnsignedInt)(5 * LOGICFRAMES_PER_SECOND) && (all || RA3Orders::givingSlaveOrder()))
	{
		if (ra3DupLog())
			fprintf(stderr, "[dupcmd] frame %u object %u %s: command %d from %d%s dropped (the same as the last one passed, %u frames before; target %u, point %.1f %.1f %.1f)\n",
				now, (unsigned)me->getID(), me->getTemplate()->getName().str(), type, (int)parms->m_cmdSource,
				RA3Orders::givingSlaveOrder() ? " (a drone's order)" : RA3Orders::givingAIPlayerOrder() ? " (the AI player's order)" :
				s_ra3DupOrders > 0 ? " (an entry's order)" : " (command 48)", now - m_ra3DupFrame,
				target != nullptr ? (unsigned)target->getID() : 0u, p.x, p.y, p.z);
		++m_ra3DupDropped;	// (E47) the scenario tool's count (reads only)
		return TRUE;
	}
	// (CMD48) a type not remembered (+88 byte 0): passed as "the same", so only the frame is stamped (6EFE35 skips 830220,
	// 6EFE43 writes AI+1284)
	ra3DupPassed(type, &p, target != nullptr ? target->getID() : INVALID_ID, same || !ra3DupRemembers(type));
	return FALSE;
}

void AIUpdateInterface::ra3DupPassed( Int type, const Coord3D *pos, ObjectID target, Bool same )
{
	// (6EFC50 step 5: one not the same is remembered, 830220; the frame in any case, the same one past 75 frames too)
	if (!same)
	{
		m_ra3DupType = type;
		if (pos != nullptr)
			m_ra3DupPos = *pos;
		else
			m_ra3DupPos.zero();
		m_ra3DupTarget = target;
	}
	m_ra3DupFrame = TheGameLogic->getFrame();
}

void AIUpdateInterface::ra3DupForget()
{
	m_ra3DupType = -1;
	m_ra3DupFrame = 0;
}

void AIUpdateInterface::ra3DupNote85()
{
	if (!ra3DupOn() || !RA3StateMachine::usedFor(getObject()))
		return;
	// (its point zero, no object: the same as the last one when that was one too)
	ra3DupPassed(RA3_DUP_CMD85, nullptr, INVALID_ID, m_ra3DupType == RA3_DUP_CMD85);
}

//-------------------------------------------------------------------------------------------------
/** (the BUSY package, B1) see AIUpdate.h */
//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::ra3StartBusy( UnsignedInt until )
{
	static const Int ignoreAI = RA3WeaponStatuses::statusIndex("IGNORE_AI_COMMAND");
	Object *me = getObject();
	if (ignoreAI >= 0 && !RA3WeaponStatuses::isOn(me, ignoreAI))
	{
		RA3SpecialAbilityUpdate::setNamedStatus(me, "IGNORE_AI_COMMAND", TRUE);
		m_ra3BusyOwnsIgnore = TRUE;
	}
	if (until > m_ra3BusyUntil)
		m_ra3BusyUntil = until;
	setWakeFrame(me, UPDATE_SLEEP_NONE);
	if (ra3StoredLog())
		fprintf(stderr, "[ra3stored] frame %u object %u: busy till %u (IGNORE_AI_COMMAND %s)\n", TheGameLogic->getFrame(),
			(unsigned)me->getID(), m_ra3BusyUntil, m_ra3BusyOwnsIgnore ? "put on" : "on already");
}

//-------------------------------------------------------------------------------------------------
/** (rules 4, E103 11-30, AP2-4) see AIUpdate.h */
//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::ra3NoteClipBusy( UnsignedInt until, Int slot )
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_CLIP77_END_OLD");
	if ( !Pathfinder::ra3Rules4Game() || ( v != nullptr && v[0] == '1' ) || until < m_ra3BusyUntil )
		return;
	m_ra3BusyClipUntil = until;
	m_ra3BusyClipSlot = slot;
}

Bool AIUpdateInterface::ra3ClipFiresOn() const
{
	if ( m_ra3BusyClipSlot < 0 || m_ra3BusyClipSlot >= WEAPONSLOT_COUNT )
		return FALSE;
	const Weapon *w = getObject()->getWeaponInWeaponSlot( (WeaponSlotType)m_ra3BusyClipSlot );
	return w != nullptr && w->getPossibleNextShotFrame() <= TheGameLogic->getFrame() && w->getRemainingAmmo() > 0 && isAttacking();
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E154 12-05, the package 10D: OCP2-14; claude_docs/pkg10_1205.md) see AIUpdate.h */
//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::ra3NoteFiring( UnsignedInt until )
{
	Object *me = getObject();
	if (m_ra3Firing14Until == 0)
		m_ra3Firing14Owns = !me->testStatus(OBJECT_STATUS_IS_FIRING_WEAPON);
	me->setStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_IS_FIRING_WEAPON));
	if (until > m_ra3Firing14Until)
		m_ra3Firing14Until = until;
	setWakeFrame(me, UPDATE_SLEEP_NONE);
	if (getenv("GGC_RA3_FIRING_LOG") && getenv("GGC_RA3_FIRING_LOG")[0] == '1')
		fprintf(stderr, "[ra3firing] f%u %u %s: IS_FIRING_WEAPON on till %u\n", TheGameLogic->getFrame(), (unsigned)me->getID(),
				me->getTemplate()->getName().str(), m_ra3Firing14Until);
}

Bool AIUpdateInterface::ra3FiringStatusOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_FIRING_STATUS_OLD");
	return Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E202 12-07, 8b-3: PREFIRE_STATUS, WEAPON_TARGETSYNC, ASSIST_EXACT) see AIUpdate.h */
//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::ra3EndPreFireFiring()
{
	if (m_ra3Firing14Until == 0)
		return;
	Object *me = getObject();
	if (m_ra3Firing14Owns)
		me->clearStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_IS_FIRING_WEAPON));
	if (getenv("GGC_RA3_FIRING_LOG") && getenv("GGC_RA3_FIRING_LOG")[0] == '1')
		fprintf(stderr, "[ra3firing] f%u %u %s: IS_FIRING_WEAPON off%s (the PreFire cut short)\n", TheGameLogic->getFrame(), (unsigned)me->getID(),
				me->getTemplate()->getName().str(), m_ra3Firing14Owns ? "" : " (not ours: left on)");
	m_ra3Firing14Until = 0;
	m_ra3Firing14Owns = FALSE;
	RA3WeaponStatuses::ra3MonitorFiringOff(getObject());	// (rules 4, E219 12-08 / 12-09, 10'-d MONITOR_SAME_FRAME: its monitor now)
}

Int AIUpdateInterface::ra3SyncTarget( ObjectID &id, Coord3D &pos ) const
{
	// (712DF0: the manager's +0x70 == 1 -> its point, else its object) attacking a point (no goal object: root 9, the ground) -> the
	// point the weapon set fires at (weaponSetFire's pos), whatever victim the AI still holds (e202dg1: ours keeps it); else its victim
	if (getObject()->testStatus(OBJECT_STATUS_IS_ATTACKING) && getStateMachine()->getGoalObject() == nullptr)
	{
		pos = *getStateMachine()->getGoalPosition();
		return 2;
	}
	if (const Object *v = getCurrentVictim())
	{
		id = v->getID();
		return 1;
	}
	return 0;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E268 12-16, the fifth cycle's no. 4 "the target and the PreFire": PREFIRE_CMD_CLEAR) see AIUpdate.h. R52TB-14 (t52a,
	E3: 35 scans by three rules): a command clears the record's assigned target (+0x28) and its own (+0x24), not the timer (+0x18); with
	no target a scan every 13 frames (0.8 s); with a target the timer runs on and no scan; while an attack command holds (7FE520 false)
	it stands still. R52TB-15: the same frame's scan finds the same target -> the PreFire goes on (35926 -> 35928); no scan, or another
	target -> 75A070 ends it that frame (35860 -> 35862). Ours: one victim for the command and the chooser, kept or not by the command's
	state; so the command itself is taken as the clearing, and the scan is tried here without moving the timer (the states' own looks
	keep their frames; STAND-IN: the record's own target is not written here). Not noted: the AI's own commands (source 2: the idle's
	11, the stance's 5, the computer player's), a module's order, an ability's button (96's entry writes its own target:
	ABILITY_REACQUIRE), a command kept and not run (77 / 93 / frozen / disabled) and a repeated one dropped (6EFC50): they return
	before this. STAND-INS: the timer standing still under an attack command is counted here only (ra3ScanMayRun leaves 7FE520's
	ordered-victim test out: the real timer runs on), and only for a PreFire at that command's object; the notes are not saved; a
	command given after its AI update of the frame is judged by the next frame's step (E221-IDA-4 answered: the E221-PA-TARGET
	STAND-IN "an order clearing the target is not followed" gone with this switch's new way) */
//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::ra3NoteOrder( const AICommandParms *parms )
{
	if ( parms == nullptr || parms->m_cmdSource == CMD_FROM_AI || !Weapon::ra3PreFireCmdClearOn() || RA3Orders::givingModuleOrder() ||
		 !RA3StateMachine::usedFor( getObject() ) )
		return;
	if ( parms->m_cmd == AICMD_COMMANDBUTTON || parms->m_cmd == AICMD_COMMANDBUTTON_POS || parms->m_cmd == AICMD_COMMANDBUTTON_OBJ )
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	const Bool atObject = ( parms->m_cmd == AICMD_ATTACK_OBJECT || parms->m_cmd == AICMD_FORCE_ATTACK_OBJECT ) && parms->m_obj != nullptr;
	RA3OrderClear &oc = m_ra3Oc;
	oc.clearAt = now;
	oc.attack = atObject || parms->m_cmd == AICMD_ATTACK_OBJECT || parms->m_cmd == AICMD_FORCE_ATTACK_OBJECT ||
		parms->m_cmd == AICMD_ATTACK_POSITION || parms->m_cmd == AICMD_ATTACK_TEAM || parms->m_cmd == AICMD_ATTACK_AREA;
	oc.object = atObject ? parms->m_obj->getID() : INVALID_ID;
	oc.timer = ra3ScanTimerOn();
	oc.setUp = m_ra3IdleFrames != ~0u;
	oc.moodWas = m_nextMoodCheckTime;
	oc.frozenWas = m_ra3FrozenSince;
	oc.prevAttackAt = oc.attackAt;
	oc.prevAttackObject = oc.attackObject;
	oc.scansWas = oc.scans;
	oc.dryAt = 0;
	oc.dryGot = INVALID_ID;
	oc.kept = INVALID_ID;
	oc.keptBegun = 0;
	if ( !atObject )
	{
		oc.attackAt = 0;
		oc.attackObject = INVALID_ID;
	}
	else if ( oc.attackAt == 0 || oc.attackObject != oc.object )
	{
		oc.attackAt = now;
		oc.attackObject = oc.object;
	}
}

void AIUpdateInterface::ra3NoteSpecialPowerOrder( Object *assignedGoal, CommandSourceType cmdSource )
{
	if ( cmdSource == CMD_FROM_AI || !Weapon::ra3PreFireCmdClearOn() || !Weapon::ra3AbilityPostTargetExactOn() ||
		 !RA3StateMachine::usedFor( getObject() ) )
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	const Bool atObject = assignedGoal != nullptr;
	RA3OrderClear &oc = m_ra3Oc;
	oc.clearAt = now;
	oc.attack = atObject;
	oc.object = atObject ? assignedGoal->getID() : INVALID_ID;
	oc.timer = ra3ScanTimerOn();
	oc.setUp = m_ra3IdleFrames != ~0u;
	oc.moodWas = m_nextMoodCheckTime;
	oc.frozenWas = m_ra3FrozenSince;
	oc.prevAttackAt = oc.attackAt;
	oc.prevAttackObject = oc.attackObject;
	oc.scansWas = oc.scans;
	oc.dryAt = 0;
	oc.dryGot = INVALID_ID;
	oc.kept = INVALID_ID;
	oc.keptBegun = 0;
	if ( !atObject )
	{
		oc.attackAt = 0;
		oc.attackObject = INVALID_ID;
	}
	else if ( oc.attackAt == 0 || oc.attackObject != oc.object )
	{
		oc.attackAt = now;
		oc.attackObject = oc.object;
	}
}

Int AIUpdateInterface::ra3OrderClearedFor( ObjectID aimed, UnsignedInt begun, UnsignedInt *note )
{
	RA3OrderClear &oc = m_ra3Oc;
	// (the log's: how it was judged (1 an attack command, 2 a scan since, 3 the scan tried, 4 the timer not due, 5 no scan allowed),
	// the command's frame, the scan's due frame then, the frames the timer had stood still)
	UnsignedInt how = 0, stoodFor = 0;
	struct Tell { UnsignedInt *n; const RA3OrderClear &o; const UnsignedInt &h, &s; ~Tell() { if ( n ) { n[0] = h; n[1] = o.clearAt; n[2] = o.moodWas; n[3] = s; } } } tell = { note, oc, how, stoodFor };
	if ( oc.clearAt == 0 || oc.clearAt <= begun || aimed == INVALID_ID )
		return 0;
	// (75A070) an attack command: the same object assigned again -> no change for the weapon; another object, or a point: the request
	// of its own state ends the PreFire (Weapon::ra3PreFireRetarget, E221: the latch cleared, the new PreFire not before the next
	// frame; e268xk1: ended here the new one began a frame early): not judged here
	if ( oc.attack )
	{
		how = 1;
		return oc.object == aimed ? 2 : 0;
	}
	if ( !oc.timer )
		return 0;	// (no chooser's timer: not judged, as before)
	ObjectID got = INVALID_ID;
	if ( oc.scans != oc.scansWas )
	{
		// a look of the command's state has scanned since (lookRound: what it found is the victim now)
		how = 2;
		const Object *v = getCurrentVictim();
		if ( v != nullptr && !v->isEffectivelyDead() )
			got = v->getID();
	}
	else if ( ra3ScanMayRun() )
	{
		if ( !oc.setUp )
		{
			ra3SetUpScan();
			oc.moodWas = m_nextMoodCheckTime;
			oc.setUp = TRUE;
		}
		// (837E90: +0x18 neither added to nor scanned while 7FE520 is false) the frames the timer had stood still by the command's frame
		UnsignedInt stood = ( oc.frozenWas != ~0u && oc.clearAt > oc.frozenWas ) ? oc.clearAt - oc.frozenWas : 0;
		if ( oc.prevAttackAt != 0 && oc.prevAttackObject == aimed && oc.clearAt > oc.prevAttackAt && oc.clearAt - oc.prevAttackAt > stood )
			stood = oc.clearAt - oc.prevAttackAt;
		stoodFor = stood;
		how = 4;
		if ( oc.clearAt >= oc.moodWas + stood )
		{
			how = 3;
			const UnsignedInt now = TheGameLogic->getFrame();
			if ( oc.dryAt != now )
			{
				// 8378F0 tried: the chooser's own look, the timer's fields put back after it (the states' looks keep their frames)
				const UnsignedInt mood = m_nextMoodCheckTime, reacq = m_ra3ReacqDue, frozen = m_ra3FrozenSince, scans = oc.scans;
				const Bool friendly = m_ra3SympathyTarget, offset = m_randomlyOffsetMoodCheck;
				m_nextMoodCheckTime = now;
				m_ra3FrozenSince = ~0u;
				const Object *found = getNextMoodTarget( TRUE, FALSE, 0.0f );
				m_nextMoodCheckTime = mood;
				m_ra3ReacqDue = reacq;
				m_ra3FrozenSince = frozen;
				m_ra3SympathyTarget = friendly;
				m_randomlyOffsetMoodCheck = offset;
				oc.scans = scans;
				oc.dryAt = now;
				oc.dryGot = found != nullptr ? found->getID() : INVALID_ID;
			}
			got = oc.dryGot;
		}
	}
	else
		how = 5;
	if ( got != aimed )
		return 1;
	oc.kept = aimed;
	oc.keptBegun = begun;
	return 2;
}

Bool AIUpdateInterface::ra3OrderKeeps( ObjectID aimed, UnsignedInt begun )
{
	RA3OrderClear &oc = m_ra3Oc;
	if ( aimed == INVALID_ID || oc.kept != aimed || oc.keptBegun != begun )
		return FALSE;
	// (837E90 -> 831810: the record's own target tested again each frame, dropped when it no longer passes: t52a 35801 / 35814, the
	// unit walking away) STAND-IN: alive and POSSIBLE by our attack test (in range from where it is now)
	const Object *target = TheGameLogic->findObjectByID( aimed );
	if ( target == nullptr || target->isEffectivelyDead() ||
		 getObject()->getAbleToAttackSpecificObject( ATTACK_NEW_TARGET, target, CMD_FROM_AI ) != ATTACKRESULT_POSSIBLE )
	{
		oc.kept = INVALID_ID;
		oc.keptBegun = 0;
		return FALSE;
	}
	return TRUE;
}

void AIUpdateInterface::ra3WakeNow()
{
	setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
}

Bool AIUpdateInterface::ra3AssistDropped( const Object *victim ) const
{
	return victim != nullptr && m_ra3AssistDropped != INVALID_ID && victim->getID() == m_ra3AssistDropped;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E192 12-07, FIRE_ROUND: claude_docs/pkg_fireround_1207.md) see AIUpdate.h */
//-------------------------------------------------------------------------------------------------
namespace RA3FireRound { void fireNow( Object *obj, Object *victim, const Coord3D *pos ); }	// (RA3FsmTable.cpp: weaponSetFire's half)

Bool AIUpdateInterface::ra3FireRoundOn( const Object *obj )
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_FIRE_ROUND_OLD");
	return obj != nullptr && !(v != nullptr && v[0] == '1') && Pathfinder::ra3Rules4Game() && TheGlobalData->m_ra3Only &&
		TheGameLogic->ra3FireRoundRuns();
}

void AIUpdateInterface::ra3FireRoundClear()
{
	m_ra3FireTurrets = FALSE;
	m_ra3FireSet = FALSE;
	m_ra3FireIndependent = FALSE;
	m_ra3ClipCheckDue = FALSE;
	m_ra3Firing14Due = FALSE;
	m_ra3FireHasPos = FALSE;
	m_ra3FireVictimID = INVALID_ID;
}

void AIUpdateInterface::ra3FireRoundEnqueue()
{
	if (m_ra3FireTurrets || m_ra3FireSet || m_ra3FireIndependent || m_ra3ClipCheckDue || m_ra3Firing14Due)
		TheGameLogic->ra3FireQueuePush(getObject()->getID());
}

Bool AIUpdateInterface::ra3QueueWeaponSetFire( Object *victim, const Coord3D *pos )
{
	if (!m_isInUpdate || !ra3FireRoundOn(getObject()))
		return FALSE;
	m_ra3FireSet = TRUE;
	m_ra3FireVictimID = victim != nullptr ? victim->getID() : INVALID_ID;
	m_ra3FireHasPos = victim == nullptr && pos != nullptr;
	if (m_ra3FireHasPos)
		m_ra3FirePos = *pos;
	return TRUE;
}

void AIUpdateInterface::ra3RunFireRound()
{
	Object *obj = getObject();
	const Bool turrets = m_ra3FireTurrets, set = m_ra3FireSet, indep = m_ra3FireIndependent, clip = m_ra3ClipCheckDue;
	const Bool f14 = m_ra3Firing14Due, hasPos = m_ra3FireHasPos;
	const ObjectID victimID = m_ra3FireVictimID;
	const Coord3D firePos = m_ra3FirePos;
	ra3FireRoundClear();
	const UnsignedInt now = TheGameLogic->getFrame();
	// (4-4; R48A-16, E2: 6F7B30's mask 0x8; R48T-13, E3: no weapon set update while disabled) dead, or disabled by anything but HELD:
	// the whole round skipped this frame (not asleep: it comes again with its next AI update)
	const Bool mayRun = ra3WeaponSetAllowsDisabled();
	static const Bool s_log = getenv("GGC_RA3_FIRE_ROUND_LOG") != nullptr && getenv("GGC_RA3_FIRE_ROUND_LOG")[0] == '1';
	if (s_log)
		fprintf(stderr, "[fireround] f%u %u %s turrets %d set %d indep %d clip %d f14 %d from %.4f %.4f %.4f%s\n", now,
			(unsigned)obj->getID(), obj->getTemplate()->getName().str(), (int)turrets, (int)set, (int)indep, (int)clip, (int)f14,
			obj->getPosition()->x, obj->getPosition()->y, obj->getPosition()->z,
			obj->isEffectivelyDead() ? " (dead: skipped)" : mayRun ? "" : " (disabled: skipped)");
	if (obj->isEffectivelyDead() || !mayRun)
		return;
	Bool ra3Off14 = FALSE;	// (rules 4, E219 12-08 / 12-11, 10'-d MONITOR_SAME_FRAME) 14 taken off at step 1
	// 1 (742510: 14 off once its FiringDuration is over, before the next shot's Fire) as update() did after its machine
	if (f14 && m_ra3Firing14Until != 0 && now >= m_ra3Firing14Until)
	{
		if (m_ra3Firing14Owns)
			obj->clearStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_IS_FIRING_WEAPON));
		if (getenv("GGC_RA3_FIRING_LOG") && getenv("GGC_RA3_FIRING_LOG")[0] == '1')
			fprintf(stderr, "[ra3firing] f%u %u %s: IS_FIRING_WEAPON off%s (the fire round)\n", now, (unsigned)obj->getID(),
				obj->getTemplate()->getName().str(), m_ra3Firing14Owns ? "" : " (not ours: left on)");
		m_ra3Firing14Until = 0;
		m_ra3Firing14Owns = FALSE;
		ra3Off14 = TRUE;	// (rules 4, E219 12-08 / 12-11, 10'-d MONITOR_SAME_FRAME: its monitor after the round's shots, below)
	}
	// (E203, 8c WEAPON_DRAW_ENTER: 742510 and the next state's entry, 7136A0 / 7BDF60's draws) the weapons whose shot's Fire is over, before
	// this round's shots (Weapon::ra3EnterStep)
	if (m_ra3EnterDueNow)
	{
		m_ra3EnterDueNow = FALSE;
		Weapon::ra3EnterStep(obj);
	}
	// OpenCNC (rules 4, E240 12-12, the third cycle's group 2 no. 13 L8 INTERLEAVE_PICK: R49-15 (1), 78B5F0, E1 + E2; 7AD200 calls it per slot
	// before 759DF0's request, R49B-11) an interleaved slot's weapon to ask this round, after the Fire ends' entries (the states as they are
	// now): the current weapon for the PreFire step (its due shot is the current weapon's), the base slot's and the turrets' steps below, the
	// AI's own put back after them (WeaponSet::ra3InterleavePick / ra3InterleaveRestore). STAND-IN: before the PreFire step, not after the
	// machines' push (a PreFire ended this frame reads 1, not 0). Only here (the fire round: GGC_RA3_FIRE_ROUND_OLD=1, none).
	// GGC_RA3_INTERLEAVE_PICK_OLD=1: nothing, as before
	obj->ra3InterleavePick();
	// OpenCNC (rules 4, E221 12-12, the third cycle's 10'-a PREFIRE_ABORT / LOS-10-1 (b): 7AD200 pushes the weapons' machines (6F9100, the
	// PreFire's update) before 759DF0's request, E1 + E2; R50TA-2, E3: a PreFire due as the unit starts to move fires after its step) the
	// weapon step, before this round's requests and shots (Weapon::ra3PreFireStep). Both switches =1: nothing
	Weapon::ra3PreFireStep(obj);
	// OpenCNC (rules 4, E253 12-14, the fourth cycle's no. 3 INTERLEAVE_PICK_AFTER: R51-82 = R51E-13, 7AD200: every weapon's machine pushed
	// (7AD291-7AD2CB), then 78B5F0 (7AD2DA), then 759DF0 (7AD2F6), nothing between, E2) the interleaved slot's pick made again from the states
	// the PreFire step left (a PreFire ended this frame reads 0: the STAND-IN above gone); the first pick stays, putting the weapon whose
	// PreFire is due current for the step (ours fires through the current weapon). GGC_RA3_INTERLEAVE_PICK_AFTER_OLD=1: the first only, as
	// before (WeaponSet::ra3InterleaveRepick)
	obj->ra3InterleaveRepick();
	// 2 the base slot: 759DF0's request and its weapon's own machine (weaponSetFire's half, unchanged), at the victim (by its id: gone,
	// no shot) or the point noted; then the slots firing at the same time (fireIndependentWeapons) at the victim it has now
	if (set)
	{
		Object *victim = victimID != INVALID_ID ? TheGameLogic->findObjectByID(victimID) : nullptr;
		if (victim != nullptr || (victimID == INVALID_ID && hasPos))
			RA3FireRound::fireNow(obj, victim, victim != nullptr ? nullptr : &firePos);
	}
	if (indep && !obj->isEffectivelyDead() && obj->getIndependentWeaponSlots() != 0 && obj->testStatus(OBJECT_STATUS_IS_ATTACKING))
	{
		const char *multi2Old = GGC_LOGIC_ENV("GGC_RA3_MULTITURRET_2PLUS_OLD");
		const Bool atGroundPos = TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() &&
			!(multi2Old != nullptr && multi2Old[0] == '1') && getStateMachine() != nullptr &&
			getStateMachine()->getGoalObject() == nullptr && getAIStateType() == AI_ATTACK_POSITION;
		if (atGroundPos)
		{
			if (hasPos)
				obj->fireIndependentWeapons(&firePos);
			else if (const Coord3D *vPos = getCurrentVictimPos())
				obj->fireIndependentWeapons(vPos);
		}
		else if (Object *victim = getCurrentVictim())
			obj->fireIndependentWeapons(victim);
		else if (hasPos)
			obj->fireIndependentWeapons(&firePos);
		else if (const Coord3D *vPos = getCurrentVictimPos())
			obj->fireIndependentWeapons(vPos);
	}
	// OpenCNC (rules 4, E267 12-16, the fifth cycle's no. 3 "the slot turrets": SCAN, R52A-22) the slot turrets' own targets
	// (ra3FireSlotTurretsOwn; GGC_RA3_SLOT_TURRET_SCAN_OLD=1: nothing)
	if (indep && !obj->isEffectivelyDead())
		ra3FireSlotTurretsOwn();
	// 3 the turrets (SM-15: 7AD3C0 runs the turret's AI 838150, then the slot's 7AD200): they turn and fire from here; their sleep kept
	// for the AI's (update(): at most this), and the AI woken sooner when they ask
	if (turrets && !obj->isEffectivelyDead())
	{
		UpdateSleepTime ts = UPDATE_SLEEP_FOREVER;
		for (int t = 0; t < MAX_TURRETS; ++t)
		{
			if (m_turretAI[t])
			{
				const UpdateSleepTime tmp = m_turretAI[t]->updateTurretAI();
				if (tmp < ts)
					ts = tmp;
			}
		}
		m_ra3TurretSleepLast = ts;
		if (ts < getWakeFrame())
			setWakeFrame(obj, ts);
	}
	// (rules 4, E240 12-12, L8 INTERLEAVE_PICK) the AI's own current weapon back (the original's +20 the pick does not change)
	obj->ra3InterleaveRestore();
	// (rules 4, E219 12-08 / 12-11, 10'-d MONITOR_SAME_FRAME) 14 taken off at step 1 and not put on again by this round's shots: its
	// monitor looks now, after the weapon's update (7AB730; not at step 1: the next shot's Fire puts 14 on again in this round)
	if (ra3Off14 && !obj->testStatus(OBJECT_STATUS_IS_FIRING_WEAPON))
		RA3WeaponStatuses::ra3MonitorFiringOff(obj);
	// 4 AP2-4's check after the shots (update() did it after its machine): no shot moved the deadline on -> its busy time over now.
	// The command kept meanwhile: at the next AI update (GGC_RA3_FIRE_ROUND_CLIPBACK_OLD=1: given here, as before after the machine)
	if (clip && m_ra3BusyClipUntil != 0 && m_ra3BusyClipUntil == m_ra3BusyUntil && now >= m_ra3BusyUntil)
	{
		m_ra3BusyUntil = 0;
		m_ra3BusyClipUntil = 0;
		m_ra3BusyOwnsIgnore = FALSE;
		RA3SpecialAbilityUpdate::setNamedStatus(obj, "IGNORE_AI_COMMAND", FALSE);
		if (ra3StoredLog())
			fprintf(stderr, "[ra3stored] frame %u object %u: busy time over after the fire round (a shot's deadline, no shot)\n", now,
				(unsigned)obj->getID());
		if (m_ra3FreezeUntil == 0)
		{
			const char *cb = GGC_LOGIC_ENV("GGC_RA3_FIRE_ROUND_CLIPBACK_OLD");
			if (cb != nullptr && cb[0] == '1')
				ra3GiveKeptCommand();
			else
				m_ra3GiveKeptNextUpdate = TRUE;
		}
		setWakeFrame(obj, UPDATE_SLEEP_NONE);
	}
}

void AIUpdateInterface::ra3FireRoundNeutralNote( const Object *obj, const char *where )
{
	static const Bool s_log = getenv("GGC_RA3_FIRE_ROUND_LOG") != nullptr && getenv("GGC_RA3_FIRE_ROUND_LOG")[0] == '1';
	if (s_log && ra3FireRoundOn(obj))
		fprintf(stderr, "[fireround] f%u %u %s: a Generals neutral attack state fires in the AI update (%s)\n", TheGameLogic->getFrame(),
			(unsigned)obj->getID(), obj->getTemplate()->getName().str(), where);
}

//-------------------------------------------------------------------------------------------------
/** (the BUSY package, B2) see AIUpdate.h */
//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::ra3StartFreeze( UnsignedInt until )
{
	// (S-A1 v3, B2; R34-04, E1+E2: 7AE860 writes the deadline over, not the later one, and does nothing when it is not ahead;
	// Q5: each call moves the unit's goal claim to where it stands)
	if (until <= TheGameLogic->getFrame())
		return;
	m_ra3FreezeUntil = until;
	if (TheAI != nullptr && TheAI->pathfinder() != nullptr)
		TheAI->pathfinder()->updateGoal(getObject(), getObject()->getPosition(), getObject()->getLayer());
	setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
	if (ra3StoredLog())
		fprintf(stderr, "[ra3stored] frame %u object %u: frozen till %u\n", TheGameLogic->getFrame(), (unsigned)getObject()->getID(),
			m_ra3FreezeUntil);
}

//-------------------------------------------------------------------------------------------------
/** (rules 4, result-A package 2 A) see AIUpdate.h */
//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::ra3StartFreezeFrom( UnsignedInt from, UnsignedInt until )
{
	const UnsignedInt now = TheGameLogic->getFrame();
	if (until <= now || until <= from)
		return;
	if (from > now)
	{
		m_ra3FreezeAtFrom = from;
		m_ra3FreezeAtUntil = until;
		setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
		if (ra3StoredLog())
			fprintf(stderr, "[ra3stored] frame %u object %u: frozen from %u till %u (a HoldDuringReload weapon's reload)\n", now,
				(unsigned)getObject()->getID(), from, until);
		return;
	}
	ra3StartFreeze(until);
	RA3WeaponStatuses::set(getObject(), "IS_RELOADING_WEAPON", TRUE);
	m_ra3Reloading15Until = until;
}

//-------------------------------------------------------------------------------------------------
Bool AIUpdateInterface::ra3FrozenNow() const
{
	// (rules 4, result-A package 2 A) a reload's frozen time from its start, before update() has begun it
	if (m_ra3FreezeAtFrom != 0 && TheGameLogic->getFrame() >= m_ra3FreezeAtFrom && TheGameLogic->getFrame() < m_ra3FreezeAtUntil)
		return TRUE;
	return m_ra3FreezeUntil != 0 && TheGameLogic->getFrame() < m_ra3FreezeUntil;
}

//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::ra3ClearFreeze()
{
	m_ra3FreezeUntil = 0;
	m_ra3FreezeAtFrom = 0;
	m_ra3FreezeAtUntil = 0;
}

//-------------------------------------------------------------------------------------------------
/** (the BUSY package, B3) see AIUpdate.h */
//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::ra3GiveKeptCommand()
{
	if (!m_ra3KeptWhileIgnoring)
		return;
	m_ra3KeptWhileIgnoring = FALSE;
	// (S-A2, K) a power's order kept (ra3KeepPowerOrder): through its module (gone with its module or its target)
	if (m_ra3KeptPower != nullptr)
	{
		const SpecialPowerTemplate *power = m_ra3KeptPower;
		m_ra3KeptPower = nullptr;
		Object *me = getObject();
		SpecialPowerModuleInterface *spm = me->getSpecialPowerModule(power);
		Object *target = m_ra3KeptPowerTarget != INVALID_ID ? TheGameLogic->findObjectByID(m_ra3KeptPowerTarget) : nullptr;
		const Bool gone = spm == nullptr || (m_ra3KeptPowerTarget != INVALID_ID && (target == nullptr || target->isEffectivelyDead()));
		if (ra3StoredLog())
			fprintf(stderr, "[ra3stored] frame %u object %u: the power %s kept meanwhile %s\n", TheGameLogic->getFrame(),
				(unsigned)me->getID(), power->getName().str(), gone ? "dropped (its module or target gone)" : "given");
		if (gone)
			return;
		ra3DupForget();	// (S-B; r34 A (c), E1: 7D9F10)
		// OpenCNC (rules 4, S-A1b; t35a, E3: 1021's kamikaze re-sent at 2260 unpacks from 2261, triggers 2268 = the re-send
		// + 1 + its UnpackTime) the power given back starts its steps the next frame. GGC_RA3_REEXEC_DELAY_OLD=1: this frame,
		// as before. STAND-IN scope: one sample of the original (1021); only this path (a kept power), not a first order
		const Bool ra3Delay = Pathfinder::ra3Rules4Game() &&
			!( GGC_LOGIC_ENV("GGC_RA3_REEXEC_DELAY_OLD") && GGC_LOGIC_ENV("GGC_RA3_REEXEC_DELAY_OLD")[0] == '1' );
		RA3SpecialAbilityUpdate::setReexecDelay(ra3Delay);
		if (target != nullptr)
			spm->doSpecialPowerAtObject(target, m_ra3KeptPowerOptions);
		else if (m_ra3KeptPowerAtPos)
			spm->doSpecialPowerAtLocation(&m_ra3KeptPowerPos, m_ra3KeptPowerAngle, m_ra3KeptPowerOptions);
		else
			spm->doSpecialPower(m_ra3KeptPowerOptions);
		RA3SpecialAbilityUpdate::setReexecDelay(FALSE);
		return;
	}
	// (rules 4, F-21c) with the one slot a kept command is there already, given back by update() once the gate lets it
	if (ra3OneSlotOn())
		return;
	if (!m_ra3HasCurrent || m_ra3Current.getCommandType() == AICMD_NO_COMMAND)
		return;
	m_ra3Stored = m_ra3Current;
	m_ra3HasStored = TRUE;
	if (ra3StoredLog())
		fprintf(stderr, "[ra3stored] frame %u object %u: the command kept while ignoring given\n", TheGameLogic->getFrame(),
			(unsigned)getObject()->getID());
	ra3RestoreStoredCommand();
}

//-------------------------------------------------------------------------------------------------
/** (S-A2, K) see AIUpdate.h */
//-------------------------------------------------------------------------------------------------
Bool AIUpdateInterface::ra3KeepPowerOrder( const SpecialPowerTemplate *power, const Object *target, const Coord3D *pos, Real angle,
	UnsignedInt options )
{
	if (power == nullptr || !ra3StoredCommandsOn() || !RA3StateMachine::usedFor(getObject()) || RA3Orders::givingModuleOrder())
		return FALSE;
	if (GGC_LOGIC_ENV("GGC_RA3_DIG_KEEP_ORDER_OLD") && GGC_LOGIC_ENV("GGC_RA3_DIG_KEEP_ORDER_OLD")[0] == '1')
		return FALSE;
	static const Int ignoreAI = RA3WeaponStatuses::statusIndex("IGNORE_AI_COMMAND");
	static const Int leaving = RA3WeaponStatuses::statusIndex("IS_LEAVING_FACTORY");
	const Bool ignoring = (ignoreAI >= 0 && RA3WeaponStatuses::isOn(getObject(), ignoreAI)) ||
		(leaving >= 0 && RA3WeaponStatuses::isOn(getObject(), leaving));
	// OpenCNC (rules 4, E256 12-14, the fourth cycle's no. 6 SP_DISABLED_GATE; R51-16 = R51B-52 / -54, r51_result_B-cont 16-1 / 16-4: 81D5E0
	// returns before the gate with 77 / 93 on (kept, as below), else 7176C0 -> 70AB10 refuses a unit with TEMPORARILY_BUSY (type 8; no power
	// ignores it: the import drops it), E2 gate + E1 path) in the frozen time (ra3FrozenNow, our stand-in for that disabled type) without 77 /
	// 93 a power's order or a toggle's press is dropped: not kept, not switched, not run, the slot as it was (the HEAD kept it and pressed it
	// again at the thaw: off the original). GGC_RA3_SP_DISABLED_GATE_OLD=1: kept, as before
	if (ra3FrozenNow())
	{
		const char *compatOld = GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD");
		const char *grinderOld = GGC_LOGIC_ENV("GGC_RAU_GRINDER_COLLIDE_OLD");
		if (!(compatOld && compatOld[0] == '1') && !(grinderOld && grinderOld[0] == '1'))
			if (SpecialPowerModuleInterface *spm = getObject()->getSpecialPowerModule(power))
				if (spm->ra3IgnoresTemporarilyBusy())
					return FALSE;
	}
	if (!ignoring && ra3FrozenNow() && SpecialPowerModule::ra3DisabledGateOn())
	{
		if (ra3StoredLog())
			fprintf(stderr, "[ra3stored] frame %u object %u: power %s dropped (frozen: the gate, 70AB10)\n", TheGameLogic->getFrame(),
				(unsigned)getObject()->getID(), power->getName().str());
		return TRUE;
	}
	if (!((ignoring && m_ra3BusyUntil != 0) || ra3FrozenNow()))
		return FALSE;
	m_ra3KeptPower = power;
	m_ra3KeptPowerTarget = target != nullptr ? target->getID() : INVALID_ID;
	m_ra3KeptPowerAtPos = target == nullptr && pos != nullptr;
	if (m_ra3KeptPowerAtPos)
		m_ra3KeptPowerPos = *pos;
	m_ra3KeptPowerAngle = angle;
	m_ra3KeptPowerOptions = options;
	// (the one slot: over the command kept before; rules 4, F-21c: that is m_ra3Stored, m_ra3Current is the last command run,
	// AI+0x370, which a kept order does not touch)
	if (!ra3OneSlotOn())
		m_ra3HasCurrent = FALSE;
	m_ra3HasStored = FALSE;
	m_ra3RestorePending = FALSE;
	m_ra3KeptWhileIgnoring = TRUE;
	if (ra3StoredLog())
		fprintf(stderr, "[ra3stored] frame %u object %u: power %s at %s kept, not run (busy / frozen)\n", TheGameLogic->getFrame(),
			(unsigned)getObject()->getID(), power->getName().str(), target != nullptr ? "an object" : pos != nullptr ? "a place" : "none");
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** (rules 4, G-17) see AIUpdate.h */
//-------------------------------------------------------------------------------------------------
Bool AIUpdateInterface::ra3Leaving93On()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_LEAVING93_OLD");
	return Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E265 12-16, the fifth cycle's no. 1: EXIT_LEG1) see AIUpdate.h */
//-------------------------------------------------------------------------------------------------
Bool AIUpdateInterface::ra3ExitLeg1On()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_EXIT_LEG1_OLD");
	return ra3Leaving93On() && !(v != nullptr && v[0] == '1');
}

void AIUpdateInterface::ra3ExitLegEnded()
{
	if (!ra3ExitLeg1On())
		return;
	static const Int leaving = RA3WeaponStatuses::statusIndex("IS_LEAVING_FACTORY");
	if (!(leaving >= 0 && RA3WeaponStatuses::isOn(getObject(), leaving)))
		return;	// (the second leg's end: 746B00 finds nothing on)
	RA3WeaponStatuses::set(getObject(), "IS_LEAVING_FACTORY", FALSE);
	setCanPathThroughUnits(FALSE);	// (AI+0x43C = 0)
	if (ra3StoredLog())
		fprintf(stderr, "[ra3stored] frame %u object %u: the exit path's first leg ended: 93 off (EXIT_LEG1)\n", TheGameLogic->getFrame(),
			(unsigned)getObject()->getID());
	ra3LeftFactory();
}
Bool AIUpdateInterface::ra3HoldWhileLeaving( const SpecialPowerTemplate *power, const Object *target, const Coord3D *pos, Real angle,
	UnsignedInt options )
{
	if (power == nullptr || !ra3Leaving93On() || !ra3StoredCommandsOn() || !RA3StateMachine::usedFor(getObject()) ||
	    RA3Orders::givingModuleOrder() || getObject()->isEffectivelyDead())
		return FALSE;
	if (GGC_LOGIC_ENV("GGC_RA3_DIG_KEEP_ORDER_OLD") && GGC_LOGIC_ENV("GGC_RA3_DIG_KEEP_ORDER_OLD")[0] == '1')
		return FALSE;
	static const Int leaving = RA3WeaponStatuses::statusIndex("IS_LEAVING_FACTORY");
	if (!(leaving >= 0 && RA3WeaponStatuses::isOn(getObject(), leaving)))
		return FALSE;
	// (as ra3KeepPowerOrder's slot: over the command kept before; a command after it drops it, aiDoCommand's gate)
	m_ra3KeptPower = power;
	m_ra3KeptPowerTarget = target != nullptr ? target->getID() : INVALID_ID;
	m_ra3KeptPowerAtPos = target == nullptr && pos != nullptr;
	if (m_ra3KeptPowerAtPos)
		m_ra3KeptPowerPos = *pos;
	m_ra3KeptPowerAngle = angle;
	m_ra3KeptPowerOptions = options;
	if (!ra3OneSlotOn())	// (rules 4, F-21c: AI+0x370, the last command run, not touched by a kept order)
		m_ra3HasCurrent = FALSE;
	m_ra3HasStored = FALSE;
	m_ra3RestorePending = FALSE;
	m_ra3KeptWhileIgnoring = TRUE;
	if (ra3StoredLog())
		fprintf(stderr, "[ra3stored] frame %u object %u: power %s at %s kept, not run (IS_LEAVING_FACTORY)\n", TheGameLogic->getFrame(),
			(unsigned)getObject()->getID(), power->getName().str(), target != nullptr ? "an object" : pos != nullptr ? "a place" : "none");
	return TRUE;
}

void AIUpdateInterface::ra3LeftFactory()
{
	if (!m_ra3KeptWhileIgnoring || getObject()->isEffectivelyDead())
		return;
	m_ra3GiveKeptAfterExit = TRUE;
	wakeUpNow();
	if (ra3StoredLog())
		fprintf(stderr, "[ra3stored] frame %u object %u: out of its factory (7 ended): the kept one at the next AI update\n",
			TheGameLogic->getFrame(), (unsigned)getObject()->getID());
}

//-------------------------------------------------------------------------------------------------
/** (rules 4, T38-1) see AIUpdate.h */
//-------------------------------------------------------------------------------------------------
Bool AIUpdateInterface::ra3Ai1084() const
{
	if (m_ra3Push.yieldRefused)
		return TRUE;
	const char *v = GGC_LOGIC_ENV("GGC_RA3_EXIT_1084_OLD");
	if (!Pathfinder::ra3Rules4Game() || (v != nullptr && v[0] == '1') || getStateMachine() == nullptr)
		return FALSE;
	// OpenCNC (rules 4, E265 12-16, EXIT_LEG1; R52TA-4: 746B00 clears AI+1084's source with 93 at the first leg's end, E2; t39x, E3) the
	// root in 7 and 93 still on: the first leg only (the second leg's line queries 0x3E, a standing friend blocks them).
	// GGC_RA3_EXIT_LEG1_OLD=1: all of 7, as before (below)
	if (ra3ExitLeg1On())
	{
		static const Int leaving = RA3WeaponStatuses::statusIndex("IS_LEAVING_FACTORY");
		return getCurrentStateID() == AI_FOLLOW_EXITPRODUCTION_PATH && leaving >= 0 && RA3WeaponStatuses::isOn(getObject(), leaving);
	}
	return getCurrentStateID() == AI_FOLLOW_EXITPRODUCTION_PATH;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E199 12-07, the 12-07 order's 8d, DISABLED_CMD_KEEP; GGC_RA3_DISABLED_CMD_KEEP_OLD) TRUE: aiDoCommand keeps this
	command in the one slot, not run (787500 -> 6EFEA0: the object has a disabled type its AI module does not process, 6DEDC0's subset
	test against the module's mask, vt+8; R48-A2 / R48A-16, E2: 0x8 HELD for the AI family; ours getDisabledTypesToProcess). Not with
	GGC_RA3_STORED_ONESLOT_OLD=1 (no slot of the original's), not for one dead, nor a command with a path object (the slot keeps none:
	STAND-IN, run as before), nor an ability's approach (the original's ability machine, no command), nor a module's command with
	GGC_RA3_MODULE_CMD_STORE_OLD=1 (as the 77 / 93 slot) */
// (rules 4, E226 12-11, the third cycle's L2; R49-24 (b), r49_result_C 1 (b): 787500's entry vt+0x29C = 755AF0 refuses a dying object
// (+0x471 bit 0) before the slot, 787527 -> 787D42; one kept is refused again when 7DA034 gives it, the slot -1, E1 + E2) "not for one dead"
// here and update()'s pending branch's "not given to one dead" are the original's: no longer a STAND-IN (the comment only)
static Bool ra3DisabledKeeps( const Object *obj, const DisabledMaskType &aiMask, const AICommandParms *parms )
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_DISABLED_CMD_KEEP_OLD");
	if (!Pathfinder::ra3Rules4Game() || (v != nullptr && v[0] == '1') || !AIUpdateInterface::ra3OneSlotOn())
		return FALSE;
	if (obj == nullptr || obj->isEffectivelyDead() || parms->m_path != nullptr)
		return FALSE;
	DisabledMaskType dis = obj->getDisabledFlags();
	// STAND-IN (E199 phase B: e199dg1 / dg2, debris_t22g2 and ai_combat_assign) our knock-down's lying (ShockEffect: PARALYZED till it
	// stands up, setRA3KnockdownUntil) is not a disabled type of the original's: 778D00 / 757950 (round 27 sm27, round 32 ms32, E1)
	// call no 7AE860, and t39b (E3: debris_t22g2's split lines) has the Peacekeepers' moves run then; so a PARALYZED that ends no
	// later than the knock-down under way keeps nothing (R48A-23 3, which paralysis the original's knock-down puts if any: E0)
	// (E252 12-14, R51A-21: t39b, t22g-2's debris trace, has no knock-down in it: the E3 above is E0; R51A-17 / -18, E2: the original's
	// knock-down holds the fire request and its AI's machine, no disable: KNOCK_NOFIRE / KNOCK_AI_FREEZE. This STAND-IN stays the
	// GGC_RA3_KNOCKDOWN_NODISABLE_OLD=1 way's; the comment only)
	const UnsignedInt knock = obj->getRA3KnockdownUntil();
	// (rules 4, E226 12-11, KNOCKDOWN_NODISABLE: the knock-down puts no PARALYZED now, R49-10; a PARALYZED then is another source's: kept)
	if (!Object::ra3KnockNoDisableOn() && dis.test(DISABLED_PARALYZED) && knock != 0 && TheGameLogic->getFrame() < knock &&
		obj->getDisabledUntil(DISABLED_PARALYZED) <= knock)
		dis.set(DISABLED_PARALYZED, 0);
	if (!dis.any() || aiMask.testForAll(dis))
		return FALSE;
	if (RA3Orders::givingModuleOrder())
	{
		if (RA3Orders::givingAbilityApproach())
			return FALSE;
		const char *m = GGC_LOGIC_ENV("GGC_RA3_MODULE_CMD_STORE_OLD");
		if (m != nullptr && m[0] == '1')
			return FALSE;
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E226 12-11, the third cycle's L2: DISABLED_TOGGLE_KEEP) see AIUpdate.h. The original's quirk kept (DEVLOG's own
	section; R49-24, r49_result_C-cont 7-1: 787500 -> 6EFEA0 -> 787D36, 830220's one slot): a press kept so is dropped by any command after
	it (the toggle not switched: aiDoCommand's gates drop m_ra3KeptPower), and it drops a command kept before it. STAND-IN: statuses
	25 / 153 and the ability machine's 99 that 73F6E0 puts on at the press not done (TOGGLE_FLOW's STAND-IN); 77 without a busy time
	(the spider hole's) as before: switched at once (ra3KeepPowerOrder's own STAND-IN) */
// (rules 4, E256 12-14, R51-16 = R51B-52, r51_result_B-cont 16-4: 81D5E0 -> 7176C0 -> 70AB10, E2 gate + E1 path) its disabled branch (below:
// ra3DisabledKeeps) is out of reach in the original too, but for HELD with another type (one bit in common lets a press through the gate,
// the original's quirk): a press with a disabled bit its power does not ignore is refused at the gate (SpecialPowerModule::ra3GateBlocks)
// and makes no 85; kept as it is (dead code there, no CRC). Its frozen branch (ra3KeepPowerOrder): with SP_DISABLED_GATE on, dropped
//-------------------------------------------------------------------------------------------------
Bool AIUpdateInterface::ra3KeepToggleOrder( const SpecialPowerTemplate *power, UnsignedInt options )
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_DISABLED_TOGGLE_KEEP_OLD");
	if (power == nullptr || !Pathfinder::ra3Rules4Game() || (v != nullptr && v[0] == '1') || getObject()->isEffectivelyDead())
		return FALSE;
	// 77 with a busy time, the frozen time: as an ability's order (S-A2), given at their end
	if (ra3KeepPowerOrder(power, nullptr, nullptr, INVALID_ANGLE, options))
		return TRUE;
	// a disabled type its AI does not process: aiDoCommand's ra3DisabledKeeps, as for a command with no path
	if (!ra3StoredCommandsOn() || !RA3StateMachine::usedFor(getObject()) || RA3Orders::givingModuleOrder())
		return FALSE;
	AICommandParms none(AICMD_NO_COMMAND, CMD_FROM_AI);
	if (!ra3DisabledKeeps(getObject(), getDisabledTypesToProcess(), &none))
		return FALSE;
	m_ra3KeptPower = power;
	m_ra3KeptPowerTarget = INVALID_ID;
	m_ra3KeptPowerAtPos = FALSE;
	m_ra3KeptPowerAngle = INVALID_ANGLE;
	m_ra3KeptPowerOptions = options;
	if (!ra3OneSlotOn())
		m_ra3HasCurrent = FALSE;
	m_ra3HasStored = FALSE;
	m_ra3RestorePending = FALSE;
	m_ra3KeptWhileIgnoring = TRUE;
	m_ra3GiveKeptNextUpdate = TRUE;	// (7DA034: the first AI update after the disable; it does not run before)
	wakeUpNow();
	if (ra3StoredLog())
		fprintf(stderr, "[ra3stored] frame %u object %u: toggle %s kept, not switched (disabled)\n", TheGameLogic->getFrame(),
			(unsigned)getObject()->getID(), power->getName().str());
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::aiDoCommand(const AICommandParms* parms)
{
	if (parms->m_cmdSource == CMD_FROM_PLAYER && RA3WeaponStatuses::ra3IsEmotionPreventingPlayerCommands(getObject()))
		return;
	m_ra3AssistDropped = INVALID_ID;	// (rules 4, E202 12-07, 8b-3 ASSIST_EXACT: a new command; only ever set with the switch on)
	if (parms->m_cmdSource == CMD_FROM_AI)
		PerfStats::count(PerfStats::CNT_AI_COMMANDS);	// (e12_ai) -perfReport (reads only)
	// TheSuperHackers @info The AiCommandParms for m_obj, m_otherObj and m_team should be null tested before use.
	// These variables could relate to a deleted object when a pending command is reconstituted.

	// OpenCNC (IDA round 17, E1: 787500, the AI's command entry; test11b T3): while its object has Red Alert 3's status
	// IGNORE_AI_COMMAND (77: Object+136 0x2000, counted from Object+128 bit 0; ours: RA3SpiderHoleUpdate's, a Tank Bounty
	// Hunter in its hole with a vehicle on top of it) or IS_LEAVING_FACTORY (93: Object+136 0x20000000; nothing of ours
	// sets it), a command is not run: it only becomes its current one (AI+784; the last one wins), given back by a toggle
	// with RECONSTITUTE_STORED_COMMAND (RA3ToggleAbilityUpdate: out of the hole). Not here: the original's exception
	// (its command 45 with +68 above 0: which of ours is not known; our abilities' buttons are let through), nor its
	// disabled bits (ours refuse a command, isAllowedToRespondToAiCommands). GGC_RA3_DIG_KEEP_ORDER_OLD=1: run, as before
	// (rules 4, E199 12-07, 8d: those disabled bits are kept now, below the 77 / 93 slot: ra3DisabledKeeps; ours never refused them,
	// isAllowedToRespondToAiCommands does not look. GGC_RA3_DISABLED_CMD_KEEP_OLD=1: run, as before)
	// OpenCNC (rules 4, the BUSY package B1 / B2; the coordinator 11-18; I34's capstone reading, E2: STAND-IN till IDA R34-01
	// (c) / R34-03 / R34-04) the same for an ability's busy time (its IGNORE_AI_COMMAND: ra3StartBusy) and frozen time (the
	// original's DISABLED TEMPORARILY_BUSY, a disabled unit's command kept too: ra3StartFreeze, ra3FrozenNow); the kept one
	// runs at the end (update: ra3GiveKeptCommand). GGC_RA3_ABILITY_BUSY_OLD=1 / GGC_RA3_ABILITY_FREEZE_OLD=1: neither starts
	// (S-A1 v3, the store slot; R34-01 (c), E1+E2: 787500 keeps every command, any source, in one slot (AI+784, the last one
	// wins), but command 45 with frames; t33cE (E3): the Yari's second kamikaze kept over five moves, the ability started
	// again at the end) an ability's command too, given back at the end (ra3GiveKeptCommand: through the ability's module).
	// Rules 4; GGC_RA3_ABILITY_STORESLOT_OLD=1: an ability's command passes, as before
	const Bool ra3StoreSlotOn = Pathfinder::ra3Rules4Game() &&
		!(GGC_LOGIC_ENV("GGC_RA3_ABILITY_STORESLOT_OLD") && GGC_LOGIC_ENV("GGC_RA3_ABILITY_STORESLOT_OLD")[0] == '1');
	if (ra3StoredCommandsOn() && RA3StateMachine::usedFor(getObject()) && (ra3StoreSlotOn || (parms->m_cmd != AICMD_COMMANDBUTTON &&
	    parms->m_cmd != AICMD_COMMANDBUTTON_POS && parms->m_cmd != AICMD_COMMANDBUTTON_OBJ)))
	{
		const Bool keepOld = GGC_LOGIC_ENV("GGC_RA3_DIG_KEEP_ORDER_OLD") && GGC_LOGIC_ENV("GGC_RA3_DIG_KEEP_ORDER_OLD")[0] == '1';
		static const Int ignoreAI = RA3WeaponStatuses::statusIndex("IGNORE_AI_COMMAND");
		static const Int leaving = RA3WeaponStatuses::statusIndex("IS_LEAVING_FACTORY");
		if (!keepOld && ((ignoreAI >= 0 && RA3WeaponStatuses::isOn(getObject(), ignoreAI)) ||
		                 (leaving >= 0 && RA3WeaponStatuses::isOn(getObject(), leaving)) || ra3FrozenNow()))
		{
			// OpenCNC (rules 4, F-21c; 787500 cmdb35.c 84-86, E1: 830220 writes the command over AI+0x310, the last one wins;
			// AI+0x370 / 0x3D0 not touched) into the one slot, given back by update() once the gate lets it (7D9F10 489-505)
			// OpenCNC (rules 4, R40D-9 / EX2-4; r40 D-cont 7.1, E1: 54B0A0 (cmd 5), 71B640 (cmd 45), 73B320 build their record and
			// call [AI+0x24]'s slot 0 = 787500) a module's command goes in through the same entry: kept in the one slot too (the last
			// one wins), not dropped. Not an ability's approach (RA3Orders::givingAbilityApproach: the original's ability machine, no
			// command). The original's exception, cmd 45 with frames (run all the same), has no command of ours (as before).
			// GGC_RA3_MODULE_CMD_STORE_OLD=1: dropped, as before
			const Bool ra3ModuleKept = RA3Orders::givingModuleOrder() && !RA3Orders::givingAbilityApproach() &&
			  Pathfinder::ra3Rules4Game() &&
			  !(GGC_LOGIC_ENV("GGC_RA3_MODULE_CMD_STORE_OLD") && GGC_LOGIC_ENV("GGC_RA3_MODULE_CMD_STORE_OLD")[0] == '1');
			if ((!RA3Orders::givingModuleOrder() || ra3ModuleKept) && ra3OneSlotOn())
			{
				m_ra3HasStored = parms->m_path == nullptr;	// (a path object is not kept: none then)
				if (m_ra3HasStored)
					m_ra3Stored.store(*parms);
				m_ra3RestorePending = m_ra3HasStored;
				m_ra3KeptWhileIgnoring = FALSE;
				m_ra3KeptPower = nullptr;
				wakeUpNow();
			}
			else if (!RA3Orders::givingModuleOrder())
			{
				m_ra3HasCurrent = parms->m_path == nullptr;
				if (m_ra3HasCurrent)
					m_ra3Current.store(*parms);
				m_ra3CurrentPending = m_ra3HasCurrent;	// (rules 4, S-A4b) not run yet
				m_ra3HasStored = FALSE;
				m_ra3RestorePending = FALSE;
				m_ra3KeptWhileIgnoring = TRUE;	// (the BUSY package, B3: ra3GiveKeptCommand)
				m_ra3KeptPower = nullptr;	// (S-A2, K: the last one wins)
			}
			if (ra3StoredLog())
				fprintf(stderr, "[ra3stored] frame %u object %u: command %d kept, not run (IGNORE_AI_COMMAND / IS_LEAVING_FACTORY)\n",
					TheGameLogic->getFrame(), (unsigned)getObject()->getID(), (int)parms->m_cmd);
			return;
		}
		// OpenCNC (rules 4, E199 12-07, the 12-07 order's 8d, DISABLED_CMD_KEEP; R47T-8 / R48-A3 / R48T-12 / R48A-17: 787500 -> 6EFEA0 ->
		// 787D36 -> 830220, E1 + E2; E3 t48t: the coil 996's idle kept on each of its 31 underpowered frames, given 3 / 3 by the first AI
		// update after the lift, 7DA034 -> 830320 -> 787500 caller 7DA0D9) a disabled type the AI does not process (ra3DisabledKeeps):
		// the command into the one slot (AI+0x310, the last one wins), not run; update()'s pending branch gives it back at its first AI
		// update, which does not run while so disabled (GameLogic::ra3UpdatePhases' gate = 4F81F0's: F + 1 after a lift in frame F).
		// GGC_RA3_DISABLED_CMD_KEEP_OLD=1: run, as before
		if (ra3DisabledKeeps(getObject(), getDisabledTypesToProcess(), parms))
		{
			m_ra3HasStored = TRUE;
			m_ra3Stored.store(*parms);
			m_ra3RestorePending = TRUE;
			m_ra3KeptWhileIgnoring = FALSE;
			m_ra3KeptPower = nullptr;
			wakeUpNow();
			if (ra3StoredLog())
				fprintf(stderr, "[ra3stored] frame %u object %u: command %d (source %d) kept, not run (disabled %s)\n",
					TheGameLogic->getFrame(), (unsigned)getObject()->getID(), (int)parms->m_cmd, (int)parms->m_cmdSource,
					getObject()->isDisabledByType(DISABLED_EMP) ? "EMP" : getObject()->isDisabledByType(DISABLED_UNDERPOWERED) ?
					"UNDERPOWERED" : "another type");
			return;
		}
	}
	if (!isAllowedToRespondToAiCommands(parms))
		return;
	// OpenCNC (rules 4, S-B = SM-04 W-3a; r34 A (c), E1: 787500 keeps a command in its slot first, then 6EFC50, then runs it)
	// a repeated command dropped: not run, nothing changed (ra3DupDrops)
	if (ra3DupDrops(parms))
		return;
	// OpenCNC (rules 4, E268 12-16, the fifth cycle's no. 4 PREFIRE_CMD_CLEAR: R52TB-14, 787613-787618 after 6EFC50, E3 + E1) the command
	// is run: noted for the weapon step (ra3NoteOrder; nothing else changes here). GGC_RA3_PREFIRE_CMD_CLEAR_OLD=1: nothing
	ra3NoteOrder(parms);
	// OpenCNC (rules 4, SM-18; r34 R34-45, E1: cmdsrc34.c + gs27 787500) the original's 787500 has two branches by the
	// command's source here, after 6EFC50 and before its switch: (1) AI+0x40 set and the source not 2 (the computer):
	// 6D9920 puts the pending root machine AI+0x40 in AI+0x3C (the old one deleted unless AI+0x50C) and calls vt+0x1AC
	// (its other callers: 7C2C60, a team change / defect; 7D0A00, TEMPORARILY_DEFECTED cleared); (2) the source 0 (a
	// player) and AI+0x510 set: 7562A0 first detaches a combined child from its parent (the parent's id table +0x514,
	// statuses 131 / 132 COMBINED_PARENT / COMBINED_CHILD cleared with their messages). Neither is here: our root machine
	// is built once from AIUpdateModuleData::m_ra3MachineMode and never swapped, and 81 UnitAICombinedUnitState is not
	// built (SM-01: missing), so both would do nothing for us: no code. Not known: who writes AI+0x40 (a scan found only
	// the constructor 7B71A0 and 6D9920 itself, both 0). When 81 is built: a player's command to a combined child detaches
	// it first (7562A0's four steps); if a root machine swap is ever made: at the next command not from the computer, or
	// at the team change (6D9920)
	// OpenCNC (Red Alert 3, R11.3): a new command ends a reverse move (its order sets it again after the move), and
	// (S3) the turn to a facing once there
	m_ra3ReverseMove = FALSE;
	m_ra3HasFinalFacing = FALSE;
	// OpenCNC (rules 4, M3 commit D; IDA round 20 A 20.1.4, E1: 755E20, 755F10, 6D9630, 6D97D0, 6F0110-6F0290, the AI's
	// order functions, all write -1 to 784 / 880 / 976) a new command drops a stored or pending one. Every command here
	// did already (below) but an ability's button, which now does too, before the ability keeps the current one
	// (RA3SpecialAbilityUpdate / RA3ToggleAbilityUpdate store as the button runs: after this). Not a module's own order
	// (an ability's approach: the original's ability machine, no order function). From rules 3 on (RA3Push::rules3Up, the
	// user's decision of 2026-11-05; rules 2 as before). GGC_RA3_NEWCMD_CLEAR_OLD=1: as before
	const Bool newCmdClearOld = GGC_LOGIC_ENV("GGC_RA3_NEWCMD_CLEAR_OLD") && GGC_LOGIC_ENV("GGC_RA3_NEWCMD_CLEAR_OLD")[0] == '1';
	if (!newCmdClearOld && (m_ra3HasStored || m_ra3RestorePending) && ra3StoredCommandsOn() &&
		RA3StateMachine::usedFor(getObject()) && !RA3Orders::givingModuleOrder() && RA3Push::rules3Up(getObject()) &&
		(parms->m_cmd == AICMD_COMMANDBUTTON || parms->m_cmd == AICMD_COMMANDBUTTON_POS || parms->m_cmd == AICMD_COMMANDBUTTON_OBJ))
	{
		if (ra3StoredLog())
			fprintf(stderr, "[ra3stored] frame %u object %u: stored command dropped by a new command (button, %d)\n",
				TheGameLogic->getFrame(), (unsigned)getObject()->getID(), (int)parms->m_cmd);
		m_ra3HasStored = FALSE;
		m_ra3RestorePending = FALSE;
	}
	// (IDA round 13, 13.5) its current command (see ra3StoreCommand); one of its own drops a stored one (the ability it
	// was for is called off: the original's abort, which does not give it back)
	// (rules 4, S-B3 B3-4 = SM-04 W-3a step 3; r35 R35-01 (c), E1: cmdb35.c 525-539) only a command whose +88 byte is set
	// writes 787500's two slots as it runs (the stored one AI+0x310 = -1, the last command AI+0x370 = this one): one not
	// remembered (ra3DupRemembers: 48, the detach) leaves ours (m_ra3Current, m_ra3HasStored and the fields kept with them)
	// as they were. The exits (ra3DupExitType; E11's review A) are not left alone: their run functions (755E20 / 755F10,
	// r20 A 20.1.4, E1) write -1 to all three slots themselves: the stored one dropped as before, and no last command (after
	// it, below). 48's run function 755CD0 (gs27.c 29444, E1) writes none of the three in its own body (its vt+0x3E0 callee
	// not read); 0x59's 6F0050 not exported: r36 13. STAND-INs: 0x370's "10 copied as 9" not done; a module's order (ours:
	// RA3Orders::givingModuleOrder) writes no slot (round 13 13.5), the original's through 787500 with b = 1 does (E11's
	// review L). GGC_RA3_DUPCMD_LASTSLOT_OLD=1: as before
	const Int ra3SlotType = s_ra3DupAs != 0 ? s_ra3DupAs : (Int)parms->m_cmd;
	const Bool ra3SlotKept = ra3DupOn() && !ra3DupLastSlotOld() && !ra3DupRemembers( ra3SlotType ) && !ra3DupExitType( ra3SlotType );
	if (ra3StoredCommandsOn() && RA3StateMachine::usedFor(getObject()) && !RA3Orders::givingModuleOrder() &&
	    parms->m_cmd != AICMD_COMMANDBUTTON && parms->m_cmd != AICMD_COMMANDBUTTON_POS && parms->m_cmd != AICMD_COMMANDBUTTON_OBJ && !ra3SlotKept)
	{
		m_ra3HasCurrent = parms->m_path == nullptr;	// (a path object is not kept: it may be gone by then)
		if (m_ra3HasCurrent)
			m_ra3Current.store(*parms);
		// OpenCNC (rules 4, F-21c corrected; GB-5; R39-03 (a), E3: t22d-2 / t22c, every working miner's last = 9, dupt 10, from its
		// birth, given back with no point and no target) 787500 keeps an exit path (10) in AI+0x370 as a plain path (9), with no
		// point, path or target. GGC_RA3_STORED_ONESLOT_OLD=1: as it came, as before
		if (m_ra3HasCurrent && ra3OneSlotOn() && parms->m_cmd == AICMD_FOLLOW_EXITPRODUCTION_PATH)
		{
			AICommandParms ra3As9 = *parms;
			ra3As9.m_cmd = AICMD_FOLLOW_PATH;
			ra3As9.m_coords.clear();
			ra3As9.m_pos.zero();
			ra3As9.m_obj = nullptr;
			ra3As9.m_otherObj = nullptr;
			m_ra3Current.store(ra3As9);
		}
		m_ra3CurrentPending = m_ra3HasCurrent;	// (rules 4, S-A4b) its state noted once it has run (the end of this function)
		// OpenCNC (rules 4, F-21c; 787500 cmdb35.c 525-539, E1) with the one slot only a command given through one of 787500's
		// entries clears the stored slot as it runs: a Ra3DupOrderScope's (the give-back's too), the AI player's, the drones', and
		// any the player's or a script's (their messages and actions are entries; the scope's allow-list is only the filter's,
		// DEFERRED 250: stop, guard, waypoints are entries too); an exit's run function clears all three slots itself (755E20 /
		// 755F10); a call of ours outside them (the original's own calls without 787500, DEFERRED 250) leaves it.
		// GGC_RA3_STORED_ONESLOT_OLD=1: any command here clears it, as before
		const Bool ra3SlotStays = ra3OneSlotOn() && !ra3DupExitType( ra3SlotType ) && s_ra3DupOrders <= 0 &&
			!RA3Orders::givingAIPlayerOrder() && !RA3Orders::givingSlaveOrder() && parms->m_cmdSource != CMD_FROM_PLAYER &&
			parms->m_cmdSource != CMD_FROM_SCRIPT;
		if (ra3OneSlotOn() && ra3DupExitType( ra3SlotType ))
			m_ra3Has976 = FALSE;
		if (!ra3SlotStays)
		{
			// (STAND-IN, F-21c corrected: the original's command calls a running ability off, 773E10's abort, no 76D5D0; ours lets a
			// toggle's pack / unpack time run on, so the command run meanwhile drops 976 too: it is not given back over it, as before)
			if (ra3OneSlotOn())
				m_ra3Has976 = FALSE;
			m_ra3HasStored = FALSE;
			m_ra3RestorePending = FALSE;
			m_ra3KeptWhileIgnoring = FALSE;	// (the BUSY package, B3: it runs)
			m_ra3KeptPower = nullptr;	// (S-A2, K)
		}
		// (S-B3 B3-4; E11's review A) an exit: no last command (its run function's 880 = -1)
		if (ra3DupOn() && !ra3DupLastSlotOld() && ra3DupExitType( ra3SlotType ))
			m_ra3HasCurrent = FALSE;
	}
	// (S3-3, IDA round 11 11.6) a command of the player's or a script's (not its own modules', not an ability's button) while
	// an ability goes on: the original's main machine leaves state 96 and calls the ability off when it may be, without
	// packing first (RA3SpecialAbilityUpdate::onCommand). The skirmish AI's own commands do not (our guess: the original
	// checks who a command is from)
	// OpenCNC (rules 4, E256 12-14, the fourth cycle's no. 6 CANCEL_ABILITY_CMD; R51-18 = R51B-63 / -65, 787D27: status 73 and the command's
	// source (+4, AI+0x50) not 2, the computer's (8051A0's unit-list branch writes 2), E2 + E1 for the name) a command of any source but the
	// computer's: the dozer's (3) and the weapon switch's (4) too. STAND-INs as before: called off before the command runs (787D27 after
	// it, its CRC effect E0), each module's own stage for 73. GGC_RA3_CANCEL_ABILITY_CMD_OLD=1: the player's and a script's only, as before
	if (RA3StateMachine::usedFor(getObject()) && !RA3Orders::givingModuleOrder() &&
	    (RA3SpecialAbilityUpdate::ra3CancelCmdOn() ? parms->m_cmdSource != CMD_FROM_AI :
	     (parms->m_cmdSource == CMD_FROM_PLAYER || parms->m_cmdSource == CMD_FROM_SCRIPT)) &&
	    parms->m_cmd != AICMD_COMMANDBUTTON && parms->m_cmd != AICMD_COMMANDBUTTON_POS && parms->m_cmd != AICMD_COMMANDBUTTON_OBJ)
		RA3SpecialAbilityUpdate::onCommand(getObject());
	// (S3-4, IDA round 11 11.8) the GUARD stance's guard point: the original's guard machine goes back to the point it
	// saved (MoveToGuardGoal), not to wherever its last fight began. Ours: where it stood when it first took a target
	// of its own after its last command (AIIdleState's mood targeting, or a friend hurt: ActiveBody); later fights come
	// back there too, even if it was pushed or thrown meanwhile. Any other command forgets it
	const Coord3D *guardAt = &parms->m_pos;
	if (ra3StancesApply())
	{
		if (parms->m_cmd != AICMD_GUARD_RETALIATE)
			m_ra3HasGuardPoint = FALSE;
		else
		{
			if (!m_ra3HasGuardPoint)
			{
				m_ra3GuardPoint = parms->m_pos;
				m_ra3HasGuardPoint = TRUE;
			}
			guardAt = &m_ra3GuardPoint;
		}
	}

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
			if (RA3StrafeAreaUpdate::ra3IgnoresIdle(getObject()))
				break;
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
			privateGuardRetaliate( parms->m_obj, guardAt, parms->m_intValue, parms->m_cmdSource );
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
	// OpenCNC (rules 4, S-A4b) the root's state the command kept in m_ra3Current put the unit in (ra3StoreCommand)
	if ( m_ra3CurrentPending && getStateMachine() != nullptr )
	{
		m_ra3CurrentPending = FALSE;
		m_ra3CurrentState = getMachineStateID();
		if (ra3StoredLog())
			fprintf(stderr, "[ra3stored] frame %u object %u: command %d run, state %d (AI type %d) noted\n", TheGameLogic->getFrame(),
				(unsigned)getObject()->getID(), (int)parms->m_cmd, (int)m_ra3CurrentState, (int)getAIStateType());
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
			ra3SetSlotTurretTargets(nullptr, FALSE);
			ra3SetSlotTurretTargetPositions(nullptr);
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
	if (ra3AttackSetAimOn())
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
static const char *const s_ra3StanceNames[AIUpdateInterface::RA3_STANCE_COUNT] =
{
	"GUARD", "AGGRESSIVE", "HOLD_POSITION", "HOLD_FIRE"
};

Int AIUpdateInterface::ra3StanceByName(const char *name)
{
	if (name)
		for (Int i = 0; i < RA3_STANCE_COUNT; ++i)
			if (!stricmp(name, s_ra3StanceNames[i]))
				return i;
	return -1;
}

const char *AIUpdateInterface::ra3StanceName(Int stance)
{
	return stance >= 0 && stance < RA3_STANCE_COUNT ? s_ra3StanceNames[stance] : "";
}

Bool AIUpdateInterface::setRA3Stance(const char *stance)
{
	const Int s = ra3StanceByName(stance);
	if (s < 0)
		return FALSE;
	setRA3Stance(s);
	return TRUE;
}

void AIUpdateInterface::setRA3Stance(Int stance)
{
	if (stance < 0 || stance >= RA3_STANCE_COUNT)
		return;
	m_ra3Stance = stance;
	switch (stance)
	{
		case RA3_STANCE_AGGRESSIVE:
			setAttitude(ATTITUDE_AGGRESSIVE);
			setAllowedToChase(TRUE);
			break;
		case RA3_STANCE_HOLD_FIRE:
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
/** OpenCNC (IDA round 14, 14.3): GGC_RA3_TOSS14_OLD=1, a thrown unit's AI as before (its machine runs in the air, its
	stored command stays stored) */
static Bool ra3Toss14On()
{
	const Bool old = GGC_LOGIC_ENV("GGC_RA3_TOSS14_OLD") && GGC_LOGIC_ENV("GGC_RA3_TOSS14_OLD")[0] == '1';
	return !old;
}

Bool AIUpdateInterface::ra3InFlightNow() const
{
	const Object *obj = getObject();
	return ra3Toss14On() && RA3StateMachine::usedFor(obj) && obj->getPhysics() && obj->getPhysics()->ra3InFlight() &&
		!obj->isEffectivelyDead();
}

//----------------------------------------------------------------------------------------
/** OpenCNC (IDA round 14, 14.3.1: 771420, 6D9380, 76D5D0) thrown with a velocity: unless its state is a panic, its stored
	command becomes the pending one (none stored: none pending), the current one stays; given back at its next update
	(it runs in the air too), and carried out once it has landed. (The original's one-step Busy on top, internal command
	45, is not done: the flight hides it.) */
// (E252 12-14, R51-17 = R51B-60, r51_result_B-cont 13 (d): 787C38 -> 6F0310, the 45's busy of one frame, E2) still not done: hidden by the
// flight (the comment only)
// OpenCNC (rules 4, E252 12-14, the fourth cycle's no. 2 THROWN_SLOT_DROP: R51-17 = R51B-59..61, r51_result_B-cont 13: 771420 -> 76D5D0 copies
// the 976 back to the slot (AI+0x310) and clears it, then 71B640(AI+0x24, 1, 2) gives itself command 45 (+88 = 1, source 2), whose run ends
// at 787CC1 with the slot -1 and at 787D05 with AI+0x370 = that 45 (the slot's way: the 45 written over it, then run the same), E2 + E1) a Red
// Alert 3 game of rules 4 with GGC_RA3_THROWN_SLOT_DROP_OLD not 1: thrown (not in a panic), the command kept for an ability (976) and the
// one kept in the slot both go, nothing given back once it lands; the last command run (m_ra3Current, AI+0x370) none. STAND-IN for the
// 45 itself: an ability started later keeps no command to give back (the original's the 45: a busy frame, nothing seen, E1); the Sea-wing's
// hand over meets none (the original's 45 is handed over: a busy frame, then idle as ours). =1: given back once it has landed, as before
static Bool ra3ThrownSlotDropOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_THROWN_SLOT_DROP_OLD");
	return Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

void AIUpdateInterface::ra3OnThrown()
{
	if (!ra3Toss14On() || !ra3StoredCommandsOn() || !RA3StateMachine::usedFor(getObject()) || getObject()->isEffectivelyDead())
		return;
	if (getCurrentStateID() == AI_PANIC)
		return;
	// OpenCNC (rules 4, E274 12-18, THROWN_KEEP: R52C-32 = R52-71, 771420 -> 6D9380 current state vt+0x38, E2) all 8 states whose
	// vt+0x38 returns true (AIPanic, AIWander, AIFollowWaypointPath / Exact / AsTeam, AIAttackFollowWaypointPath, AIAttackMoveTo on
	// mode 0 AIStateMachine -- NOT UnitAI/JetAI's 33 UnitAIAttackMoveToGoalState / JetAIAttackMoveToGoalState -- and AIAttackArea)
	// preserve stored commands when thrown. GGC_RA3_THROWN_KEEP_OLD=1: only AI_PANIC, as before
	const char *thrownKeepOld = GGC_LOGIC_ENV("GGC_RA3_THROWN_KEEP_OLD");
	if (TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !(thrownKeepOld != nullptr && thrownKeepOld[0] == '1'))
	{
		const StateID ms = getMachineStateID();
		const SageMachine *sm = dynamic_cast<const SageMachine *>(ra3RootMachine());
		const Int mode = sm != nullptr ? sm->getMode() : -1;
		if (ms == RA3States::PANIC || ms == RA3States::WANDER ||
			ms == RA3States::FOLLOW_WAYPOINT_PATH || ms == RA3States::FOLLOW_WAYPOINT_PATH_AS_TEAM ||
			ms == RA3States::FOLLOW_WAYPOINT_PATH_EXACT || ms == RA3States::FOLLOW_WAYPOINT_PATH_AS_TEAM_EXACT ||
			ms == RA3States::FOLLOW_PATH_AS_TEAM ||
			ms == RA3States::ATTACKFOLLOW_WAYPOINT_PATH || ms == RA3States::ATTACKFOLLOW_WAYPOINT_PATH_AS_TEAM ||
			ms == RA3States::ATTACK_AREA ||
			(ms == RA3States::ATTACK_MOVE_TO && mode == 0))
			return;
	}
	// OpenCNC (rules 4, E252 12-14, THROWN_SLOT_DROP: R51-17, 76D5D0 then the 45's 787CC1 / 787D05, E2 + E1) both kept commands go, none
	// given back, the last command run none (ra3ThrownSlotDropOn). =1: below, as before
	if (ra3ThrownSlotDropOn())
	{
		const Bool hadKept = m_ra3Has976 || m_ra3HasStored;
		m_ra3Has976 = FALSE;
		m_ra3HasStored = FALSE;
		m_ra3RestorePending = FALSE;
		m_ra3KeptWhileIgnoring = FALSE;
		m_ra3KeptPower = nullptr;
		m_ra3HasCurrent = FALSE;
		m_ra3CurrentPending = FALSE;
		if (ra3StoredLog())
			fprintf(stderr, "[ra3stored] frame %u object %u: thrown, the slot and 976 dropped (%s), nothing to give back (THROWN_SLOT_DROP)\n",
				TheGameLogic->getFrame(), (unsigned)getObject()->getID(), hadKept ? "a command" : "none");
		return;
	}
	// (rules 4, F-21c; 76D5D0) the command kept to give back over the one slot (none kept: the slot as it is)
	if (ra3OneSlotOn() && m_ra3Has976)
	{
		m_ra3Stored = m_ra3Kept976;
		m_ra3Has976 = FALSE;
		m_ra3HasStored = TRUE;
		m_ra3KeptWhileIgnoring = FALSE;
		m_ra3KeptPower = nullptr;
	}
	m_ra3RestorePending = m_ra3HasStored;
	if (ra3StoredLog())
		fprintf(stderr, "[ra3stored] frame %u object %u: thrown, stored -> pending (%s)\n", TheGameLogic->getFrame(),
			(unsigned)getObject()->getID(), m_ra3HasStored ? "a command" : "none");
	if (m_ra3RestorePending)
		wakeUpNow();
}

//----------------------------------------------------------------------------------------
void AIUpdateInterface::ra3NoAutoAcquireFor(UnsignedInt frames)
{
	const UnsignedInt until = TheGameLogic->getFrame() + frames;
	if (until > m_ra3NoAutoAcquireUntil)
		m_ra3NoAutoAcquireUntil = until;
}

//----------------------------------------------------------------------------------------
/** OpenCNC (S3-4, IDA round 11 11.8): GGC_RA3_STANCE_OLD=1: the stances as before (no guard point kept, a stance change
	only changes how the unit picks targets from then on) */
Bool AIUpdateInterface::ra3StancesOn()
{
	const Bool old = GGC_LOGIC_ENV("GGC_RA3_STANCE_OLD") && GGC_LOGIC_ENV("GGC_RA3_STANCE_OLD")[0] == '1';
	return !old;
}

Bool AIUpdateInterface::ra3StancesApply() const
{
	return ra3StancesOn() && RA3StateMachine::usedFor(getObject());
}

/** OpenCNC (rules 4, F8): on AGGRESSIVE / HOLD_POSITION / HOLD_FIRE, the root of the unit's stance (93 / 94 / 95) is a
	native row of its SageMachine. Not GUARD: with 16 native (F5) a turreted unit's idle look still sends it after its
	target as Generals' guard-retaliate, which test9.1 (E3: out about 210 and back) matches, while 16's own child leashes
	it after about 80 (836700 and 7FDB60 without their gaps: F5's, DEFERRED.md); so on GUARD fix 1 and the turret's look
	stay as F5 left them. GGC_RA3_STANCE_ROOTS_OLD=1: FALSE (as before F8) */
Bool AIUpdateInterface::ra3StanceRootNative() const
{
	const Bool old = GGC_LOGIC_ENV("GGC_RA3_STANCE_ROOTS_OLD") && GGC_LOGIC_ENV("GGC_RA3_STANCE_ROOTS_OLD")[0] == '1';
	// (round 24 B 24.3: 16's leash completed) GUARD's root 16 counts too: the turret's idle look and fix 1 stand aside on
	// GUARD as on the other stances; GGC_RA3_GUARD_LEASH_WEAPON_OLD=1: not on GUARD, as after F8
	const Bool leashOld = GGC_LOGIC_ENV("GGC_RA3_GUARD_LEASH_WEAPON_OLD") && GGC_LOGIC_ENV("GGC_RA3_GUARD_LEASH_WEAPON_OLD")[0] == '1';
	const Int lowest = leashOld ? RA3_STANCE_GUARD + 1 : RA3_STANCE_GUARD;
	if (old || !ra3StancesApply() || m_ra3Stance < lowest || m_ra3Stance >= RA3_STANCE_COUNT)
		return FALSE;
	static const StateID roots[RA3_STANCE_COUNT] =
		{ RA3States::GUARD, RA3States::AGGRESSIVE, RA3States::HOLD_GROUND, RA3States::HOLD_FIRE };
	return SageFsm::nativeRow(getObject(), roots[m_ra3Stance]);
}

//----------------------------------------------------------------------------------------
/** OpenCNC (S3-4, IDA round 11 11.8): a stance set by the player or a script. In the original a unit's stance has its
	own machine in the main one (GUARD 16 GuardPosition, AGGRESSIVE 93, HOLD_POSITION 94, HOLD_FIRE 95); a change
	resets the unit only when it is in its idle, guard or stance state, so an explicit move or attack carries on. Ours:
	a unit going after a target it took by itself (guard-retaliate, or an attack from CMD_FROM_AI) goes idle, and picks
	targets by the new stance from there; an idle one does so at its next look round. Either way its guard point is
	forgotten (the next one is where it then stands) */
void AIUpdateInterface::ra3OrderStance(Int stance)
{
	const Int was = m_ra3Stance;
	setRA3Stance(stance);
	if (!ra3StancesApply() || was == m_ra3Stance)
		return;
	m_ra3HasGuardPoint = FALSE;
	if (getObject()->isEffectivelyDead())
		return;
	// (rules 4, S-B3 B3-1; r35 R35-02 (1), E1: 7640F0 -> 54B0A0 cmd 5, source 2) the stance's idle goes through 787500.
	// STAND-IN: when ours sends it (idle, guard, a target of its own, a stance root) for the original's (the new stance 3
	// with vt[131], AI+0x40 = 0 and !Owner_gate620; the state 0 / 16 / 93 / 94 / 95)
	Ra3DupOrderScope ra3Entry( ra3DupModuleOn( "GGC_RA3_DUPCMD_MOD_STANCE_OLD" ) );
	const StateID now = getCurrentStateID();
	// OpenCNC (rules 4, F5 seam, 2026-11-07): an idle unit given the GUARD stance leaves its idle for 16 at once in the
	// original (0's 7F23C0 asked every frame); ours sleeps in Generals' idle until its next look round: reset it too
	// (the rule above: "in its idle, guard or stance state"), once 16 is native
	// (F8) the same for AGGRESSIVE / HOLD_POSITION / HOLD_FIRE once their roots 93 / 94 / 95 are native
	static const StateID stanceRoots[RA3_STANCE_COUNT] =
		{ RA3States::GUARD, RA3States::AGGRESSIVE, RA3States::HOLD_GROUND, RA3States::HOLD_FIRE };
	if (now == AI_IDLE && m_ra3Stance >= 0 && m_ra3Stance < RA3_STANCE_COUNT &&
			SageFsm::nativeRow(getObject(), stanceRoots[m_ra3Stance]))
	{
		aiIdle(CMD_FROM_AI);
		return;
	}
	// OpenCNC (rules 4, F5): with the GUARD stance's root 16 native (its guard state), a unit in it is reset too; (F8) and
	// one in a native 93 / 94 / 95 (Red Alert 3's own states: RA3_ONLY_BASE + the number as an AIStateType)
	Bool inStanceRoot = FALSE;
	for (Int s = RA3_STANCE_AGGRESSIVE; s < RA3_STANCE_COUNT; ++s)
		if (now == (StateID)(RA3States::RA3_ONLY_BASE + stanceRoots[s]) && SageFsm::nativeRow(getObject(), stanceRoots[s]))
			inStanceRoot = TRUE;
	if (now == AI_GUARD_RETALIATE || (now == AI_ATTACK_OBJECT && getLastCommandSource() == CMD_FROM_AI) ||
			(now == AI_GUARD && SageFsm::nativeRow(getObject(), RA3States::GUARD)) || inStanceRoot)
		aiIdle(CMD_FROM_AI);
}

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
	if (ra3YieldOn())
		return ra3GivingWayTo(obj->getID());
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
	if (ra3YieldOn())
	{
		const ObjectID askerId = unit->getID();
		if (ra3GivingWayTo(askerId))
			return;
		if (getObject()->getFormationID() != NO_FORMATION_ID && m_stateMachine->aiStateTypeOf(m_stateMachine->getCurrentStateID()) == AI_IDLE)
		{
			if (unit->getAI())
				unit->getAI()->getRA3PushState().yieldRefused = TRUE;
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
		if (!SageFsm::nativeRow(getObject(), RA3States::MOVE_OUT_OF_THE_WAY) && !ra3FindMoveAwayPath())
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
Bool AIUpdateInterface::ra3YieldOn() const
{
	const Bool old = GGC_LOGIC_ENV("GGC_RA3_YIELD_OLD") && GGC_LOGIC_ENV("GGC_RA3_YIELD_OLD")[0] == '1';
	return !old && (RA3Push::active(getObject()) || SageFsm::nativeRow(getObject(), RA3States::MOVE_OUT_OF_THE_WAY));
}

//----------------------------------------------------------------------------------------
Bool AIUpdateInterface::ra3FootprintYieldOn()
{
	// (push E change 1, round 24 A section 7.3) item 7 always (from rules 3 on: the callers ask RA3Push::rules3Up too);
	// GGC_RA3_PUSH_E1_OLD=1: as before (off unless GGC_RA3_FOOTPRINT_YIELD_ON=1)
	if (!Pathfinder::ra3PushE1Old())
		return TRUE;
	const Bool on = GGC_LOGIC_ENV("GGC_RA3_FOOTPRINT_YIELD_ON") && GGC_LOGIC_ENV("GGC_RA3_FOOTPRINT_YIELD_ON")[0] == '1';
	return on;
}

//----------------------------------------------------------------------------------------
Bool AIUpdateInterface::ra3GivingWayTo( ObjectID id ) const
{
	const Bool root = m_stateMachine->aiStateTypeOf(m_stateMachine->getCurrentStateID()) == AI_MOVE_OUT_OF_THE_WAY;
	const Bool temp = m_stateMachine->aiStateTypeOf(m_stateMachine->getTemporaryState()) == AI_MOVE_OUT_OF_THE_WAY;
	return (root || temp) && id != INVALID_ID && (m_moveOutOfWay1 == id || m_moveOutOfWay2 == id);
}

//----------------------------------------------------------------------------------------
/** 68BCB0 (IDA round 17, our check 5), this unit the one asked: not the asker; an AI; not moving (755BD0, taken as
	isMoving); friendly (relationship 2, its own player's too); not the asker's target nor its goal object; not in the
	asker's group (6DD310 / AI+468, taken as the AIGroup); not both PATH_THROUGH_EACH_OTHER; not MOVE_FOR_NOONE; on the
	same layer; no path (AI+336); idle (the AI's virtual +520; the caller's flag is not used here); not using an ability
	(status 73: IS_USING_ABILITY). Not mapped: AI+1072 (M3 commit D2: m_waitingForPath, below), 6D9590, 6DDA90 (a category: the locomotor template's +8 bit
	0x8 alike on both sides, round 17 fresh check E2). No infantry / vehicle test (E2): test11's standing Hammer that
	Conscripts went round (E3) is the planner's (a way round: computePath, ra3PathOverStandingAllies); test12 B (E3), none:
	the parked Hammers gave way to Conscripts. (Before: an infantry asker did not ask a unit not infantry) */
Bool AIUpdateInterface::ra3YieldCandidate( const Object *requester ) const
{
	const Object *me = getObject();
	if (requester == nullptr || me == requester || isAiInDeadState())
		return FALSE;
	if (RA3Push::stillMoving(me))	// (M3 commit D: 755BD0, RA3Push::stillMoving; rules 2: isMoving())
		return FALSE;
	if (requester->getRelationship(me) != ALLIES)
		return FALSE;
	const AIUpdateInterface *rai = requester->getAI();
	if (rai != nullptr)
	{
		if (rai->getCurrentVictim() == me)
			return FALSE;
		if (const_cast<AIUpdateInterface *>(rai)->getGoalObject() == me)
			return FALSE;
		AIGroup *g = const_cast<Object *>(requester)->getGroup();
		if (g != nullptr && g == const_cast<Object *>(me)->getGroup())
			return FALSE;
	}
	const ThingTemplate *mt = me->getTemplate(), *rt = requester->getTemplate();
	if (mt->hasRA3KindOfExtra(ThingTemplate::RA3_KIND_PATH_THROUGH_EACH_OTHER) && rt->hasRA3KindOfExtra(ThingTemplate::RA3_KIND_PATH_THROUGH_EACH_OTHER))
		return FALSE;
	if (mt->hasRA3KindOfExtra(ThingTemplate::RA3_KIND_MOVE_FOR_NOONE))
		return FALSE;
	// (push E change 1, round 24 A 24.1.4.1, E1: 68BCB0 in full) not the asker's spawner (AI+1296), not one the asker is
	// giving way to (6D9590), not the asker's ignored obstacle; both SUBMERGED or neither (6FC5D0); no layer test (the
	// locomotors' category bit, 6DDA90: not mapped). GGC_RA3_PUSH_E1_OLD=1: the same layer, as before
	const Bool e1 = !Pathfinder::ra3PushE1Old() && RA3Push::rules3Up(me);
	if (e1)
	{
		if (requester->getProducerID() == me->getID())
			return FALSE;
		if (rai != nullptr && (rai->ra3GivingWayTo(me->getID()) || rai->getIgnoredObstacleID() == me->getID()))
			return FALSE;
		static const Int s_submerged = RA3WeaponStatuses::statusIndex("SUBMERGED");
		if (s_submerged >= 0 && RA3WeaponStatuses::isOn(me, s_submerged) != RA3WeaponStatuses::isOn(requester, s_submerged))
			return FALSE;
	}
	else if (me->getLayer() != requester->getLayer())
		return FALSE;
	if (getPath() != nullptr)
		return FALSE;
	// (M3 commit D2, round 20 A item 7: 68BCB0 crush20.c 1879-1914, E1) nor a path asked for and not there yet (AI+1072),
	// nor in the asker's formation (AI+468). only with item 7 (GGC_RA3_FOOTPRINT_YIELD_ON=1, from rules 3 on;
	// E1 mechanism, but something else in the original produces test11 S2: asked in IDA round 22)
	if (ra3FootprintYieldOn() && RA3Push::rules3Up(me))
	{
		if (m_waitingForPath)
			return FALSE;
		if (me->getFormationID() != NO_FORMATION_ID && me->getFormationID() == requester->getFormationID())
			return FALSE;
	}
	if (!isIdle())
		return FALSE;
	if (me->testStatus(OBJECT_STATUS_IS_USING_ABILITY))
		return FALSE;
	return TRUE;
}

//----------------------------------------------------------------------------------------
/** 85's search (7EECB0 -> 73B350 -> 6B4CF0, type 7; 17.1.3.4): off the way of the last asker's path and the one before
	it (AI+488 / 492) -- Generals' getMoveAwayFromPath with the original's rejections; its search order and budget are
	Generals' (round 18, 6B4CF0: the first acceptable 20-unit cell in a fixed neighbour order, up to 500 cells, the
	box half width 10 x (my cells + the asker's) - 5; ours R + R' + a cell: not changed yet); none: once more through units (Generals' too). The new path: the path scan
	runs on it (a third unit may be asked: 17.1.3.8). (M3 commit D, round 20 A item 12, record: command 48's machine,
	MoveOutOfTheWay 803120, is 37 RotateToPath -> 86 MoveOnPath -> done: it turns to its path first and has no last turn;
	only a move with a facing ends with 87 RotateToAngle) */
Bool AIUpdateInterface::ra3FindMoveAwayPath()
{
	Object *unit = TheGameLogic->findObjectByID(m_moveOutOfWay1);
	if (unit == nullptr || unit->getAI() == nullptr || unit->getAI()->getPath() == nullptr)
		return FALSE;
	Object *obj2 = TheGameLogic->findObjectByID(m_moveOutOfWay2);
	Path *path2 = (obj2 && obj2->getAI()) ? obj2->getAI()->getPath() : nullptr;
	Path *unitPath = unit->getAI()->getPath();
	Path *newPath = TheAI->pathfinder()->getMoveAwayFromPath(getObject(), unit, unitPath, obj2, path2, TRUE);
	if (newPath == nullptr && !canPathThroughUnits())
	{
		setCanPathThroughUnits(TRUE);
		newPath = TheAI->pathfinder()->getMoveAwayFromPath(getObject(), unit, unitPath, obj2, path2, TRUE);
		// (push E, round 26 B 8.1; r25 A 25.2.1) rules 4: AI+1084 back to 0 after the second search;
		// GGC_RA3_MOVEAWAY_SEARCH_OLD=1: left on, as before
		if (Pathfinder::ra3E1R4(getObject()) && !Pathfinder::ra3MoveAwaySearchOld())
			setCanPathThroughUnits(FALSE);
	}
	if (newPath == nullptr)
		return FALSE;
	destroyPath();
	m_path = newPath;
	// OpenCNC (push E rewrite 3, e4_grid20; IDA round 27 B 8.5: 70D310 -> 6B3100 -> 6B1B40) rules 4: the way off's end is
	// claimed as my goal at once, so that those who search after me in this frame see it (ra3GoalFits); the over-budget
	// retry (8) is not mapped: our search has no frame budget to run out of (STAND-IN). GGC_RA3_MOVEAWAY_CLAIM_OLD=1: the
	// claim when the move begins, as before
	if (Pathfinder::ra3E1R4(getObject()) && m_path->getLastNode() != nullptr
		&& !(GGC_LOGIC_ENV("GGC_RA3_MOVEAWAY_CLAIM_OLD") && GGC_LOGIC_ENV("GGC_RA3_MOVEAWAY_CLAIM_OLD")[0] == '1'))
		TheAI->pathfinder()->updateGoal(getObject(), m_path->getLastNode()->getPosition(), m_path->getLastNode()->getLayer());
	wakeUpNow();
	if (!getObject()->isKindOf(KINDOF_NO_COLLIDE))
		TheAI->pathfinder()->moveAllies(getObject(), m_path);
	return TRUE;
}

//----------------------------------------------------------------------------------------
void AIUpdateInterface::ra3EndMoveOutOfTheWay()
{
	destroyPath();
	setCanPathThroughUnits(false);
	clearMoveOutOfWay();
	m_ra3Push.yieldRefused = FALSE;
}

//----------------------------------------------------------------------------------------
/** OpenCNC (rules 4, M3): a stand-in. E1 (round 18): 77C090 is the gate (GateOpenAndCloseBehavior), not a unit query.
	The real source of test11's late make-way (S2: the second Conscript on the Hammer's way stepped aside with the tank's
	front 15-20 from it, before they touched) and of test12's dead-ahead dodge (G c0) is unknown (the crush
	notification module, NotifyTargetsOfImminentProbableCrushingUpdate, is unused in Red Alert 3's data); this is an
	E3-shaped stand-in: each update of a moving crusher on the ground, the area ahead (its centre forward x 0.66 x its
	radius, of 1.1 x its radius): each idle friend there it could crush (its CrusherLevel above the friend's
	CrushableLevel, the relationship not asked) that passes the gate (ra3YieldCandidate) is asked to give way, unless it
	gives way to this one already. GGC_RA3_CRUSHNOTE_OLD=1: any idle friend there (M3 item 3's reading of 77C090) */
void AIUpdateInterface::ra3ForwardYield()
{
	const Bool old = GGC_LOGIC_ENV("GGC_RA3_CRUSHNOTE_OLD") && GGC_LOGIC_ENV("GGC_RA3_CRUSHNOTE_OLD")[0] == '1';
	Object *obj = getObject();
	const UnsignedByte crusher = obj->getCrusherLevel();
	if (!old && crusher == 0)
		return;
	const Real r = obj->getGeometryInfo().getBoundingCircleRadius();
	const Coord3D *dir = obj->getUnitDirectionVector2D();
	Coord3D c = *obj->getPosition();
	c.x += dir->x * 0.66f * r;
	c.y += dir->y * 0.66f * r;
	SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(&c, 1.1f * r, FROM_CENTER_2D);
	MemoryPoolObjectHolder hold(iter);
	for (Object *o = iter->first(); o != nullptr; o = iter->next())
	{
		AIUpdateInterface *oai = o->getAI();

		if (o == obj || oai == nullptr || !oai->ra3YieldCandidate(obj) || oai->ra3GivingWayTo(obj->getID()))
			continue;
		if (!old && !(crusher > o->getCrushableLevel()))
			continue;
		oai->aiMoveAwayFromUnit(obj, CMD_FROM_AI);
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
			Ra3DupOrderScope ra3Entry( Pathfinder::ra3Rules4Game() && ra3DupModuleOn( "GGC_RA3_DUPCMD_MOD_ATKPOS_OLD" ) );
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
		if (m_ra3Stance == RA3_STANCE_HOLD_FIRE)
			return MAA_Action_Ok | MAA_Affect_Range_IgnoreAll;
		if (m_ra3Stance == RA3_STANCE_AGGRESSIVE)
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
	if (ra3ScanTimerOn())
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
	if (ra3ScanTimerOn())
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

/// (S-C3) 8264F0's test from an accumulated time a, frame by frame as 837E90 adds the float 1/15 (CDBC94): how many
/// frames' adds before it scans (idle: a >= limit; with a target, strict: a > limit)
static UnsignedInt ra3ScanAdds( Real a, Real limit, Bool strict )
{
	const Real dt = 1.0f / 15.0f;
	UnsignedInt k = 0;
	while ( strict ? !( a > limit ) : ( limit > a ) )
	{
		a = a + dt;
		if ( ++k >= 1000000u )
			break;
	}
	return k;
}

/// (S-C3) the original's logic frames as ours (15 a second: the same)
static UnsignedInt ra3ScanScale()
{
	return LOGICFRAMES_PER_SECOND > 15 ? (UnsignedInt)( LOGICFRAMES_PER_SECOND / 15 ) : 1u;
}

//-------------------------------------------------------------------------------------------------
Bool AIUpdateInterface::ra3ChooserData() const
{
	return getAIUpdateModuleData()->m_ra3IdleScanDelay >= 0.0f;
}

//-------------------------------------------------------------------------------------------------
Bool AIUpdateInterface::ra3ScanTimerOn() const
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_TURRET_TIMER_OLD");
	return Pathfinder::ra3Rules4Game() && !( v != nullptr && v[0] == '1' ) && ra3ChooserData();
}

//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::ra3SetUpScan()
{
	if ( m_ra3IdleFrames != ~0u )
		return;
	const AIUpdateModuleData *d = getAIUpdateModuleData();
	const UnsignedInt scale = ra3ScanScale();
	m_ra3IdleFrames = ( ra3ScanAdds( 0.0f, d->m_ra3IdleScanDelay, FALSE ) + 1 ) * scale;
	m_ra3ReacqFrames = ( ra3ScanAdds( 0.0f, d->m_ra3ReacquireDelay, TRUE ) + 1 ) * scale;
	// (80E310) the first: -StartupDelay, else the ID's phase
	Real first = 0.0f;
	if ( d->m_ra3StartupDelay > 0.0f )
		first = -d->m_ra3StartupDelay;
	else
	{
		const Int p = (Int)( 15.0 * (double)d->m_ra3IdleScanDelay );
		if ( p > 0 )
			first = (Real)( (UnsignedInt)getObject()->getID() % (UnsignedInt)p ) * ( 1.0f / 15.0f );
	}
	m_nextMoodCheckTime = m_ra3ScanBase + ra3ScanAdds( first, d->m_ra3IdleScanDelay, FALSE ) * scale;
	m_ra3ReacqDue = m_ra3ScanBase + ra3ScanAdds( first, d->m_ra3ReacquireDelay, TRUE ) * scale;
	m_randomlyOffsetMoodCheck = FALSE;
}

//-------------------------------------------------------------------------------------------------
Bool AIUpdateInterface::ra3ReacquireDue()
{
	ra3SetUpScan();
	return TheGameLogic->getFrame() >= m_ra3ReacqDue;
}

//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::ra3NoteScan()
{
	ra3SetUpScan();
	const UnsignedInt now = TheGameLogic->getFrame();
	m_nextMoodCheckTime = now + m_ra3IdleFrames;
	m_ra3ReacqDue = now + m_ra3ReacqFrames;
	m_ra3SympathyTarget = FALSE;	// (8378F0: +156 off at each scan)
	++m_ra3Oc.scans;	// (rules 4, E268 12-16, PREFIRE_CMD_CLEAR: a scan made, for ra3OrderClearedFor; not saved, not in the CRC)
}

//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::ra3ScanDueNow()
{
	ra3SetUpScan();
	m_nextMoodCheckTime = TheGameLogic->getFrame();
}

//-------------------------------------------------------------------------------------------------
/** (rules 4, S-C3; R35-12 (a), scan35 7FE520, E1) whether the target chooser's timer may run now: A = the record's +0x9E
	(off on HOLD_FIRE: the stance module 7640F0 / the hold-fire states 7EED50 / 7FF3B0 through 836840) or +0x9F (on on
	HOLD_FIRE) with the owner attack-moving (model condition 153 ATTACK_MOVING; ours AI_ATTACK_MOVE_TO); then 7FE4C0
	(ra3MayPickDynamic), not dead, not status 5 NO_ATTACK, and (its record's target +0x24, ours the current victim, or
	not status 25 NO_AUTO_ACQUIRE: RA3WeaponStatuses). Not 7FE520 but the same here: the owner's model condition 16
	FREEFALL (7D9F10, forget35 481-485, E1: the AI update does not run 837E90 then: no add, no scan; ours the drawable's
	flags, as DockUpdate reads them). The rest of 7FE520 left out (STAND-INS, see above) */
Bool AIUpdateInterface::ra3ScanMayRun() const
{
	// OpenCNC (rules 4, result-A package 1; R40B-18 / R41A-4: 7FE520 reads the owner's model condition 153, E1 + E2) attack-
	// moving is the drawable's ATTACK_MOVING (the attack-moves' enter / exit: ra3AttackMoveMc153On), not the AI state type (the
	// STAND-IN before). GGC_RA3_ATTACKMOVE_MC153_OLD=1: AI_ATTACK_MOVE_TO, as before
	if ( ra3StancesApply() && m_ra3Stance == RA3_STANCE_HOLD_FIRE && !( ra3AttackMoveMc153On()
	     ? ( getObject()->getDrawable() != nullptr && getObject()->getDrawable()->getModelConditionFlags().test( MODELCONDITION_ATTACK_MOVING ) )
	     : getAIStateType() == AI_ATTACK_MOVE_TO ) )
		return FALSE;
	if ( !ra3MayPickDynamic() )
		return FALSE;
	const Object *obj = getObject();
	if ( obj->isEffectivelyDead() || obj->testStatus( OBJECT_STATUS_NO_ATTACK ) )
		return FALSE;
	if ( getCurrentVictim() == nullptr && RA3WeaponStatuses::isOn( obj, "NO_AUTO_ACQUIRE" ) )
		return FALSE;
	const Drawable *draw = obj->getDrawable();
	if ( draw != nullptr && draw->getModelConditionFlags().test( MODELCONDITION_FREEFALL ) )
		return FALSE;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** (rules 4, S-C3; R35-12 (a), 837E90, E1) the timer stands still while ra3ScanMayRun is false: the first look that finds
	it false notes the frame, the first that finds it true again moves both dues on by the frames between. TRUE: frozen
	now (no scan). GGC_RA3_SCAN_FREEZE_OLD=1: never (the timer runs on, as before R35) */
Bool AIUpdateInterface::ra3ScanFrozen()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_SCAN_FREEZE_OLD");
	if ( v != nullptr && v[0] == '1' )
		return FALSE;
	ra3SetUpScan();
	const UnsignedInt now = TheGameLogic->getFrame();
	if ( !ra3ScanMayRun() )
	{
		if ( m_ra3FrozenSince == ~0u )
			m_ra3FrozenSince = now;
		return TRUE;
	}
	if ( m_ra3FrozenSince != ~0u )
	{
		const UnsignedInt stood = now > m_ra3FrozenSince ? now - m_ra3FrozenSince : 0;
		m_nextMoodCheckTime += stood;
		m_ra3ReacqDue += stood;
		m_ra3FrozenSince = ~0u;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/** (rules 4, E103 11-30, AP1-7) see AIUpdate.h */
void AIUpdateInterface::ra3ScanFreezeEdge()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_SCAN_FREEZE_EDGE_OLD");
	if ( ra3ScanTimerOn() && !( v != nullptr && v[0] == '1' ) )
		ra3ScanFrozen();
}

//-------------------------------------------------------------------------------------------------
Bool AIUpdateInterface::ra3CanChaseAttack() const
{
	return getAIUpdateModuleData()->m_ra3CanChaseAttack;
}

//-------------------------------------------------------------------------------------------------
Real AIUpdateInterface::ra3VisionMultiplierFor( const Object *candidate ) const
{
	const AIUpdateModuleData *d = getAIUpdateModuleData();
	if ( d == nullptr || candidate == nullptr || d->m_ra3VisionRules.empty() )
		return 1.0f;
	for ( const AIUpdateModuleData::RA3VisionRangeRule &r : d->m_ra3VisionRules )
		if ( !r.filter.isSet() || r.filter.matches( candidate, getObject() ) )
			return r.mult;
	return 1.0f;
}

//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::ra3ClearMovingModelCondition()
{
	Object *obj = getObject();
	if ( obj == nullptr )
		return;
	const char *aiFsmOld = GGC_LOGIC_ENV("GGC_RAU_AI_FSM_OLD");
	if ( !( aiFsmOld != nullptr && aiFsmOld[0] == '1' ) && Pathfinder::ra3Rules4Game() )
	{
		const Int persist15 = RA3Game::attackMovementPersistFrames();
		const Bool attacking = obj->testStatus( OBJECT_STATUS_IS_ATTACKING ) ||
			( obj->getDrawable() != nullptr && obj->getDrawable()->getModelConditionFlags().test( MODELCONDITION_ATTACKING ) );
		if ( persist15 > 0 && attacking && obj->getDrawable() != nullptr &&
			obj->getDrawable()->getModelConditionFlags().test( MODELCONDITION_MOVING ) )
		{
			const UnsignedInt scale = LOGICFRAMES_PER_SECOND > 15 ? (UnsignedInt)( LOGICFRAMES_PER_SECOND / 15 ) : 1u;
			const UnsignedInt until = TheGameLogic->getFrame() + (UnsignedInt)persist15 * scale;
			if ( m_ra3MovingPersistUntil == 0 )
				m_ra3MovingPersistUntil = until;
			return;
		}
	}
	m_ra3MovingPersistUntil = 0;
	obj->clearModelConditionState( MODELCONDITION_MOVING );
}

//-------------------------------------------------------------------------------------------------
/** (rules 4, S-C3; R34-07, E1: 7FE4C0) whether the owner may pick targets itself: CanPickDynamicTargetType's bit 0x2
	(ATTACK_MOVE) while it moves attacking (the owner's +0xB0 bit 25: STAND-IN, our attack move AI_ATTACK_MOVE_TO; r36),
	its bit 0x4 (AGGRESSIVE_STANCE) on that stance, else CanPickDynamicTargets. Only for an object without a turret: one
	with turrets lets them pick (the original's Alt_or892 takes the turret record's target; ours: one look for the object
	and its turrets, STAND-IN). GGC_RA3_DYNPICK_OLD=1: always */
Bool AIUpdateInterface::ra3MayPickDynamic() const
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_DYNPICK_OLD");
	if ( !Pathfinder::ra3Rules4Game() || ( v != nullptr && v[0] == '1' ) || !ra3ChooserData() )
		return TRUE;
	const AIUpdateModuleData *d = getAIUpdateModuleData();
	if ( d->m_ra3CanPickDynamicTargets )
		return TRUE;
	for ( Int i = 0; i < MAX_TURRETS; ++i )
		if ( m_turretAI[i] != nullptr && !( TurretAI::ra3AbilityActiveOn() && m_turretAI[i]->isRA3ActiveInAbility() ) )
			return TRUE;
	// OpenCNC (rules 4, result-A package 1, AP1-2b; R34-07 / r36: 7FE4C0 reads the owner's +0xB0 bit 25, the model condition 153,
	// E1 + E2) attack-moving is the drawable's ATTACK_MOVING, not the AI state type (the STAND-IN before).
	// GGC_RA3_ATTACKMOVE_MC153_OLD=1: AI_ATTACK_MOVE_TO, as before
	if ( ( d->m_ra3CanPickDynamicTargetType & 0x2 ) != 0 && ( ra3AttackMoveMc153On()
	     ? ( getObject()->getDrawable() != nullptr && getObject()->getDrawable()->getModelConditionFlags().test( MODELCONDITION_ATTACK_MOVING ) )
	     : getAIStateType() == AI_ATTACK_MOVE_TO ) )
		return TRUE;
	if ( ( d->m_ra3CanPickDynamicTargetType & 0x4 ) != 0 && ra3StancesApply() && m_ra3Stance == RA3_STANCE_AGGRESSIVE )
		return TRUE;
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
Real AIUpdateInterface::getRA3SympathyRange() const
{
	return getAIUpdateModuleData()->m_ra3SympathyRange;
}




Bool AIUpdateInterface::canAutoAcquireWhileStealthed() const
{
  if ( getObject() && getObject()->getStealth() && getObject()->getStealth()->isGrantedBySpecialPower() )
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
		const AIUpdateInterface *ai = m_owner->getAI();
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
			const AIUpdateInterface *ai = m_owner->getAI();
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

	// if we're dead, we can't attack
	if (obj->isEffectivelyDead())
		return nullptr;

	if (obj->testStatus(OBJECT_STATUS_IS_USING_ABILITY) && !m_ra3ActiveTurretAllowInAbility) {
		return nullptr;  // we are doing a special ability.  Shouldn't auto-acquire a target at this time.  jba.
	}

	// OpenCNC (IDA round 14, 14.2.1): Red Alert 3's timed NO_AUTO_ACQUIRE (ra3NoAutoAcquireFor)
	if (TheGameLogic->getFrame() < m_ra3NoAutoAcquireUntil)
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
	const Bool ra3Timer = calledByAI && ra3ScanTimerOn();
	if (ra3Timer && ra3ScanFrozen())
		return nullptr;
	if (calledByAI && !ra3MayPickDynamic())
		return nullptr;
	if (ra3Timer)
	{
		ra3SetUpScan();
		if (now < m_nextMoodCheckTime)
			return nullptr;
		ra3NoteScan();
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
	if( d->m_ra3CanAutoAcquireNonAutoAcquirable && PartitionFilterRA3AutoAcquire::appliesTo( obj ) )
		flags |= AI::ATTACK_BUILDINGS;

	// if we're called by AI, and are human controlled, then our AI will not
	// allow us to pursue the target. therefore, we should ensure that we only
	// look for targets that are already within attack range (as opposed to vision range).
	// (OpenCNC, Red Alert 3: by the stance, for every player's units: only HOLD_POSITION stays within its range;
	// GUARD and AGGRESSIVE go after what they see: setRA3Stance)
	// (OpenCNC, rules 4, r27 D D4-1 (b): not with the second scan's radius: 80E700 tests no weapon range)
	if (TheGlobalData->m_ra3Only ? (calledByAI && m_ra3Stance == RA3_STANCE_HOLD_POSITION && ra3ScanRadius <= 0.0f && !(rauChooserNew && d->m_ra3CheckVisionRange))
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
	if (ra3Filter == nullptr && calledByAI && !d->m_ra3CanPickDynamicTargets && Pathfinder::ra3Rules4Game() &&
		!(GGC_LOGIC_ENV("GGC_RA3_TURRET_ARC_PICK_OLD") != nullptr && GGC_LOGIC_ENV("GGC_RA3_TURRET_ARC_PICK_OLD")[0] == '1'))
	{
		Bool arcs = FALSE;
		for (int t = 0; t < MAX_TURRETS; ++t)
			arcs = arcs || (m_turretAI[t] != nullptr && m_turretAI[t]->ra3PicksInArc());
		if (arcs)
			ra3Filter = &ra3ArcAny;
	}
	const Bool useVisionRules = rauChooserNew && m_ra3ActiveScanTurret == nullptr && !d->m_ra3VisionRules.empty() &&
		(ra3ScanRadius > 0.0f || tplMult > 1.0f);
	const Bool frontOnly = rauChooserNew && m_ra3ActiveScanTurret == nullptr && d->m_ra3CanOnlyAttackTargetsInFront;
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
	// OpenCNC (rules 4, M3): 6 = 5 and Red Alert 3's disturbance queue at the end (AI+340: the count, then each entry's
	// X, Y, source ID and life, as the original's save 77A290; only its objects have entries). Not in the CRC: the CRC's
	// stream keeps the version it had and leaves the queue out (the original's CRC of it is not checked: round 17,
	// 17.1.1.6), so no CRC changes
	// 7 = 6 and Red Alert 3's response state (M3 item 2: RA3PushState), the same way
	// 8 = 7 and the ignore entries' flags (6F04D0) and RA3PushState::stalledOn (M3, the stand-in), the same way
	// 9 = 8 and the ignore entries' X, Y (76F100: where the other was; 7560C0 culls by it: M3 commit C), the same way
	// 10 = 9 and AI+1081 (RA3PushState::onPathFlag) and AI+324 (formationPrio) (M3 commit D), the same way
	if (xfer->getXferMode() != XFER_CRC)
		currentVersion = 10;
	// 11 = 10 and the repeated-command filter's memory (S-B = SM-04 W-3a: AI+1188 / +1196 / +1208 / +1284), written only in a
	// rules-4 game with the filter on (GGC_RA3_DUPCMD_OLD unset; as Path's version 2, PF-04): the others write 10
	if (xfer->getXferMode() != XFER_CRC && ra3DupOn())
		currentVersion = 11;
	// 12 = 11 and the target chooser's scan timer (S-C3: the dues, the frames, the base, +156, the freeze), written only in a
	// rules-4 game with the timer on (GGC_RA3_TURRET_TIMER_OLD unset) and Red Alert 3's chooser data; the CRC's stream
	// keeps its version (m_nextMoodCheckTime is in it already)
	if (xfer->getXferMode() != XFER_CRC && ra3ScanTimerOn())
		currentVersion = 12;
	// 13 = 12 and ENGAGED's timer (rules 4, E201 12-07, 8b-2 ENGAGED_MC), written only in a rules-4 game with it on (GGC_RA3_ENGAGED_MC_OLD
	// unset); the CRC's stream keeps its version
	if (xfer->getXferMode() != XFER_CRC && ra3EngagedMcOn())
		currentVersion = 13;
	// 14 = 13 and ASSIST_EXACT's dropped goal (rules 4, E202 12-07, 8b-3), written only in a rules-4 game with it on
	// (GGC_RA3_ASSIST_EXACT_OLD unset); the CRC's stream keeps its version
	if (xfer->getXferMode() != XFER_CRC && RA3WeaponStatuses::ra3AssistExactOn())
		currentVersion = 14;
	// 15 = 14 and the slot turrets in the turrets' loop (rules 4, E254 12-14, SLOT_TURRET_AIM: AltTurret / RA3Turret3 with RA3SlotTurret), written
	// only in a rules-4 game with it on (GGC_RA3_SLOT_TURRET_AIM_OLD unset); the CRC's stream keeps its version (TurretAI's CRC is empty)
	if (xfer->getXferMode() != XFER_CRC && TurretAI::ra3SlotTurretsOn())
		currentVersion = 15;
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
		if (m_turretAI[i] && (version >= 15 || !m_turretAI[i]->isRA3SlotTurret())) {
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

	if (version >= 6)
	{
		UnsignedInt count = (UnsignedInt)m_ra3Disturbances.count();
		xfer->xferUnsignedInt(&count);
		if (xfer->getXferMode() == XFER_LOAD)
			m_ra3Disturbances.clear();
		for (UnsignedInt i = 0; i < count; ++i)
		{
			RA3DisturbanceEntry e;
			if (xfer->getXferMode() != XFER_LOAD)
				e = m_ra3Disturbances.entry(i);
			UnsignedInt source = e.sourceID;
			UnsignedByte life = e.life;
			xfer->xferReal(&e.x);
			xfer->xferReal(&e.y);
			xfer->xferUnsignedInt(&source);
			xfer->xferUnsignedByte(&life);
			if (xfer->getXferMode() == XFER_LOAD)
			{
				e.sourceID = source;
				e.life = life;
				m_ra3Disturbances.push(e);
			}
		}
	}

	if (version >= 7)
	{
		RA3PushState &st = m_ra3Push;
		Int blockCount = st.blockCount, pauseFrames = st.pauseFrames;
		Bool mark = st.blockedMark, gaveUp = st.gaveUp, pausing = st.pausing;
		UnsignedByte capReason = st.capReason;
		UnsignedInt obstacle = st.obstacle, lastRepath = st.lastRepathFrame;
		xfer->xferInt(&blockCount);
		xfer->xferBool(&mark);
		xfer->xferBool(&gaveUp);
		xfer->xferUnsignedByte(&capReason);
		xfer->xferUnsignedInt(&obstacle);
		xfer->xferUnsignedInt(&lastRepath);
		xfer->xferInt(&pauseFrames);
		xfer->xferBool(&pausing);
		UnsignedInt n = (UnsignedInt)st.ignore.size();
		xfer->xferUnsignedInt(&n);
		if (xfer->getXferMode() == XFER_LOAD)
			st.ignore.clear();
		for (UnsignedInt i = 0; i < n; ++i)
		{
			RA3PushState::Ignore e = { 0, 0 };
			if (xfer->getXferMode() != XFER_LOAD)
				e = st.ignore[i];
			UnsignedInt id = e.id, until = e.until;
			xfer->xferUnsignedInt(&id);
			xfer->xferUnsignedInt(&until);
			if (xfer->getXferMode() == XFER_LOAD)
			{
				e.id = id;
				e.until = until;
				st.ignore.push_back(e);
			}
		}
		if (xfer->getXferMode() == XFER_LOAD)
		{
			st.blockCount = blockCount;
			st.blockedMark = mark;
			st.gaveUp = gaveUp;
			st.capReason = capReason;
			st.obstacle = obstacle;
			st.lastRepathFrame = lastRepath;
			st.pauseFrames = pauseFrames;
			st.pausing = pausing;
		}
	}
	if (version >= 8)
	{
		RA3PushState &st = m_ra3Push;
		UnsignedInt stalled = st.stalledOn;
		xfer->xferUnsignedInt(&stalled);
		UnsignedInt n = (UnsignedInt)st.ignore.size();
		xfer->xferUnsignedInt(&n);
		for (UnsignedInt i = 0; i < n; ++i)
		{
			Bool f = i < st.ignore.size() ? st.ignore[i].flagged : FALSE;
			xfer->xferBool(&f);
			if (xfer->getXferMode() == XFER_LOAD && i < st.ignore.size())
				st.ignore[i].flagged = f;
		}
		if (xfer->getXferMode() == XFER_LOAD)
			st.stalledOn = stalled;
	}
	if (version >= 9)
	{
		RA3PushState &st = m_ra3Push;
		UnsignedInt n = (UnsignedInt)st.ignore.size();
		xfer->xferUnsignedInt(&n);
		for (UnsignedInt i = 0; i < n; ++i)
		{
			Real x = i < st.ignore.size() ? st.ignore[i].x : 0.0f;
			Real y = i < st.ignore.size() ? st.ignore[i].y : 0.0f;
			xfer->xferReal(&x);
			xfer->xferReal(&y);
			if (xfer->getXferMode() == XFER_LOAD && i < st.ignore.size())
			{
				st.ignore[i].x = x;
				st.ignore[i].y = y;
			}
		}
	}
	if (version >= 10)
	{
		RA3PushState &st = m_ra3Push;
		Bool onPath = st.onPathFlag;
		Int formationPrio = st.formationPrio;
		xfer->xferBool(&onPath);
		xfer->xferInt(&formationPrio);
		if (xfer->getXferMode() == XFER_LOAD)
		{
			st.onPathFlag = onPath;
			st.formationPrio = formationPrio;
		}
	}
	if (version >= 11)
	{
		// (S-B) the repeated-command filter's memory
		xfer->xferInt(&m_ra3DupType);
		xfer->xferCoord3D(&m_ra3DupPos);
		xfer->xferObjectID(&m_ra3DupTarget);
		xfer->xferUnsignedInt(&m_ra3DupFrame);
	}
	if (version >= 12)
	{
		// (S-C3) the target chooser's scan timer
		xfer->xferUnsignedInt(&m_ra3ReacqDue);
		xfer->xferUnsignedInt(&m_ra3IdleFrames);
		xfer->xferUnsignedInt(&m_ra3ReacqFrames);
		xfer->xferUnsignedInt(&m_ra3ScanBase);
		xfer->xferBool(&m_ra3SympathyTarget);
		xfer->xferUnsignedInt(&m_ra3FrozenSince);
	}
	if (version >= 13)
	{
		// (E201, 8b-2 ENGAGED_MC) ENGAGED's timer
		xfer->xferUnsignedInt(&m_ra3EngagedUntil);
	}
	if (version >= 14)
	{
		// (E202, 8b-3 ASSIST_EXACT) the dropped goal
		xfer->xferObjectID(&m_ra3AssistDropped);
	}
	else
		m_ra3AssistDropped = INVALID_ID;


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

	// OpenCNC (rules 4, E266 12-16, the fifth cycle's no. 2: AIR_GOAL_SPREAD) the cells' claims are made again below, and the air
	// goal's size is not saved: a HOVER flier in the air (RA3Mover::hoverFlyOn, the units ra3AirGoalSpread serves) gets its claim in
	// that shape again (Pathfinder::updateAircraftGoal by ra3AirClaimN). GGC_RA3_AIR_GOAL_SPREAD_OLD=1: not, as before
	if (m_ra3AirClaimN == 0 && Pathfinder::ra3AirGoalSpreadOn() && RA3Mover::hoverFlyOn( getObject(), m_curLocomotor ))
		m_ra3AirClaimN = (UnsignedByte)Pathfinder::ra3FootprintN( getObject() );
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

// ------------------------------------------------------------------------------------------------
Real AIUpdateInterface::ra3LocomotorSetCirclingRadius(LocomotorSetType set) const
{
	const AIUpdateModuleData *d = getAIUpdateModuleData();
	if (d == nullptr)
		return 0.0f;
	const LocomotorTemplateVector *vec = d->findLocomotorTemplateVector(set);
	if (vec != nullptr && !vec->empty() && (*vec)[0] != nullptr)
		return (*vec)[0]->getCirclingRadius();
	return 0.0f;
}

// ------------------------------------------------------------------------------------------------
