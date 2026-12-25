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

// RA3AIUpdateBase.cpp -- two orders the original has no slot for, or another state (03_ai_orders: still open), and the part of the
// save that is laid out as Zero Hour's AI's.

#include "PreRTS.h"

#include "Common/GameState.h"
#include "Common/LogicSwitch.h"
#include "Common/SageGame.h"
#include "Common/Xfer.h"
#include "GameLogic/AIStateMachine.h"
#include "GameLogic/LocomotorSet.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/RA3AIPlayer.h"
#include "GameLogic/SageAIStates.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/Object.h"
#include "GameLogic/PolygonTrigger.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/RA3StateMachine.h"
#include "GameLogic/SageFsm.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/TurretAI.h"

//-------------------------------------------------------------------------------------------------
/// (787500 has no such order; RA3AIPowers.cpp and RA3AIStrategy.cpp still give it) AIHuntTactic's (8C8E60, E1): it attacks the nearest of what its computer
/// player's enemies have (89BF30); nothing for one no computer has. GGC_RA3_HUNT_STATE_OLD=1: Zero Hour's AIHuntState, as before
void RA3AIUpdateInterface::privateHunt( CommandSourceType cmdSource )
{
	if (!getObject()->isMobile() || getObject()->isKindOf( KINDOF_PROJECTILE ))
		return;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_HUNT_STATE_OLD");
	if (sageAIStates112() && !( old != nullptr && old[0] == '1' ))
	{
		const RA3AIPlayer *computer = RA3AIPlayer::of( getObject()->getControllingPlayer() );
		if (Object *target = computer != nullptr ? computer->nearestHunted( getObject() ) : nullptr)
			privateAttackObject( target, NO_MAX_SHOTS_LIMIT, cmdSource );
		return;
	}
	getStateMachine()->clear();
	setLastCommandSource( cmdSource );
	getStateMachine()->setState( AI_HUNT );
}

/** command 0x1E: +328, 7222D0 (E1): may it be sent, and not a projectile; an object is guarded: the second kind (AI+92) while that is NONE, else
	the first (AI+88); how (AI+84); whom (AI+108); the root cleared; AI+80; state 80. Only the machine of mode 0 has an 80 (816990), and Uprising's:
	with none the root is left without a state (609B20): it stands, and is idle (76C560).
	GGC_RA3_GUARD_OBJECT80_OLD=1: state 16 with the object, as before */
void RA3AIUpdateInterface::privateGuardObject( Object *objectToGuard, GuardMode guardMode, CommandSourceType cmdSource )
{
	if (objectToGuard == nullptr || !mayBePosted())
		return;
	m_guardTargetType[m_guardTargetType[1] == GUARDTARGET_NONE ? 1 : 0] = GUARDTARGET_OBJECT;
	m_guardMode = guardMode;
	m_objectToGuard = objectToGuard->getID();
	getStateMachine()->clear();
	const char *old = GGC_LOGIC_ENV("GGC_RA3_GUARD_OBJECT80_OLD");
	if (!RA3Pathfinder::ra3Rules4Game() || Sage::tiberiumGame() || (old != nullptr && old[0] == '1'))
	{
		startRoot( AI_GUARD, cmdSource );
		return;
	}
	setLastCommandSource( cmdSource );
	SageMachine *root = dynamic_cast<SageMachine *>( getStateMachine() );
	if (root != nullptr && root->isNative( RA3States::GUARD_OBJECT ))
		root->enterGameState( RA3States::GUARD_OBJECT );
}

//-------------------------------------------------------------------------------------------------
/** what the shared base holds, byte for byte as Zero Hour's AI saves it (its version 4), so that saves and CRCs stay as they were. What
	Red Alert 3's has no use for is written empty: these can go when the save's version next changes */
void RA3AIUpdateInterface::xferShared( Xfer *xfer )
{
	XferVersion currentVersion = 4;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	UpdateModule::xfer( xfer );

	xfer->xferUnsignedInt( &m_priorWaypointID );
	xfer->xferUnsignedInt( &m_currentWaypointID );
	xfer->xferSnapshot( m_stateMachine );
	xfer->xferBool( &m_isAiDead );
	xfer->xferBool( &m_isRecruitable );

	UnsignedInt nextEnemyScanTime = 0;
	xfer->xferUnsignedInt( &nextEnemyScanTime );
	xfer->xferObjectID( &m_currentVictimID );
	xfer->xferReal( &m_desiredSpeed );
	xfer->xferUser( &m_lastCommandSource, sizeof(m_lastCommandSource) );

	// (three writes for the two types, the last from the place to guard: the format's)
	static_assert(sizeof(m_locationToGuard) >= sizeof(m_guardTargetType[0]), "Xfer size must not exceed variable size");
	xfer->xferUser( &m_guardTargetType[0], sizeof(m_guardTargetType) );
	xfer->xferUser( &m_guardTargetType[1], sizeof(m_guardTargetType[1]) );
	xfer->xferUser( &m_locationToGuard, sizeof(m_guardTargetType[0]) );
	xfer->xferCoord3D( &m_locationToGuard );
	xfer->xferObjectID( &m_objectToGuard );

	const Bool loads = xfer->getXferMode() == XFER_LOAD;
	AsciiString name;
	if (m_areaToGuard)
		name = m_areaToGuard->getTriggerName();
	xfer->xferAsciiString( &name );
	if (loads && name.isNotEmpty())
		m_areaToGuard = TheTerrainLogic->getTriggerAreaByName( name );

	AsciiString attackName;
	if (m_attackInfo)
		attackName = m_attackInfo->getName();
	xfer->xferAsciiString( &attackName );
	if (loads && attackName.isNotEmpty())
		m_attackInfo = TheScriptEngine->getAttackInfo( attackName );

	xfer->xferInt( &m_waypointCount );
	if (m_waypointCount < 0 || m_waypointCount > MAX_WAYPOINTS)
	{
		DEBUG_CRASH(("Invalid waypoint count %d, max = %d", m_waypointCount, MAX_WAYPOINTS));
		throw SC_INVALID_DATA;
	}
	for (Int i = 0; i < m_waypointCount; ++i)
		xfer->xferCoord3D( &m_waypointQueue[i] );
	xfer->xferInt( &m_waypointIndex );
	xfer->xferBool( &m_executingWaypointQueue );

	UnsignedInt id = m_completedWaypoint ? m_completedWaypoint->getID() : INVALID_WAYPOINT_ID;
	xfer->xferUnsignedInt( &id );
	if (loads)
		m_completedWaypoint = TheTerrainLogic->getWaypointByID( id );

	xfer->xferBool( &m_waitingForPath );
	Bool gotPath = m_path != nullptr;
	xfer->xferBool( &gotPath );
	if (loads && gotPath)
		m_path = Path::create();
	if (gotPath)
		xfer->xferSnapshot( m_path );
	xfer->xferObjectID( &m_requestedVictimID );
	xfer->xferCoord3D( &m_requestedDestination );
	Coord3D requestedDestination2;
	requestedDestination2.zero();
	xfer->xferCoord3D( &requestedDestination2 );

	xfer->xferObjectID( &m_ignoreObstacleID );
	xfer->xferReal( &m_pathExtraDistance );
	if (loads)
	{
		xfer->xferICoord2D( &m_pathfindGoalCell );
		xfer->xferICoord2D( &m_pathfindCurCell );
	}
	else	// (its claims are written as cells of 10, and made again from them: loadPostProcess)
	{
		ICoord2D at, to;
		RA3PathGrid::cellsOfTen( getObject(), at, to );
		xfer->xferICoord2D( &to );
		xfer->xferICoord2D( &at );
	}

	xfer->xferUnsignedInt( &m_ignoreCollisionsUntil );
	xfer->xferUnsignedInt( &m_queueForPathFrame );
	xfer->xferCoord3D( &m_finalPosition );
	xfer->xferBool( &m_doFinalPosition );
	xfer->xferBool( &m_isAttackPath );
	xfer->xferBool( &m_isFinalGoal );
	xfer->xferBool( &m_isApproachPath );
	xfer->xferBool( &m_isSafePath );
	xfer->xferBool( &m_movementComplete );
	xfer->xferBool( &m_isSafePath );
	xfer->xferBool( &m_upgradedLocomotors );
	xfer->xferBool( &m_canPathThroughUnits );
	xfer->xferBool( &m_randomlyOffsetMoodCheck );
	xfer->xferObjectID( &m_repulsor1 );
	xfer->xferObjectID( &m_repulsor2 );
	xfer->xferObjectID( &m_moveOutOfWay1 );
	xfer->xferObjectID( &m_moveOutOfWay2 );

	LocomotorSet noLocomotors;	// (its own: m_ra3LocomotorSet)
	Locomotor *noLocomotor = nullptr;
	// (gone when this returns: a load must not note it for its post process)
	const Bool notes = !BitIsSet( xfer->getOptions(), XO_NO_POST_PROCESSING );
	if (notes)
		xfer->setOptions( XO_NO_POST_PROCESSING );
	noLocomotors.xferSelfAndCurLocoPtr( xfer, &noLocomotor );
	if (notes)
		xfer->clearOptions( XO_NO_POST_PROCESSING );
	xfer->xferUser( &m_curLocomotorSet, sizeof(m_curLocomotorSet) );
	xfer->xferUser( &m_locomotorGoalType, sizeof(m_locomotorGoalType) );
	xfer->xferCoord3D( &m_locomotorGoalData );

	for (Int t = 0; t < MAX_TURRETS; ++t)
		if (m_turretAI[t] && m_turretAI[t]->isSavedWithAI())
			xfer->xferSnapshot( m_turretAI[t] );
	xfer->xferUser( &m_turretSyncFlag, sizeof(m_turretSyncFlag) );
	xfer->xferUser( &m_attitude, sizeof(m_attitude) );
	xfer->xferUnsignedInt( &m_nextMoodCheckTime );
	xfer->xferObjectID( &m_crateCreated );
}
