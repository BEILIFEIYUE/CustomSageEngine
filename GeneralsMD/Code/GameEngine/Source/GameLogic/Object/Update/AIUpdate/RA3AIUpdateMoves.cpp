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

// FILE: RA3AIUpdateMoves.cpp
// Desc: Red Alert 3's movement and path requests: the locomotor's goal, asking for a path, the straight path, the way left.
//       The addresses are Red Alert 3 1.12's; its ten AI classes share all of the virtual ones (the tables from C48670 on).
//       An object of its AI: +0x150 the path, +0x17C its frame, +0x180 the obstacle to ignore, +0x190 the frames blocked,
//       +0x1D8 when to ask again, +0x210 the set's surfaces, +0x21C the locomotor, +0x224 the goal's type, +0x228 the goal,
//       +0x430 waiting for a path, +0x434 the kind of path, +0x439 moving, +0x43B upgraded.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "Common/ThingTemplate.h"
#include "Common/UnitTrace.h"
#include "GameLogic/AI.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/TerrainLogic.h"

//-------------------------------------------------------------------------------------------------
// The locomotor's goal (AI+0x224: 0 none, 1 on the path, 2 a place, 3 an angle; AI+0x228: the place or the angle)
//-------------------------------------------------------------------------------------------------

/// (6EFB60, E1)
void RA3AIUpdateInterface::setLocomotorGoalPositionOnPath()
{
	m_locomotorGoalType = POSITION_ON_PATH;
	m_locomotorGoalData.zero();
}

/// (6D93F0, E1)
void RA3AIUpdateInterface::setLocomotorGoalPositionExplicit( const Coord3D &newPos )
{
	m_locomotorGoalType = POSITION_EXPLICIT;
	m_locomotorGoalData = newPos;
}

/// (6EFBF0, E1) only the type and the angle
void RA3AIUpdateInterface::setLocomotorGoalOrientation( Real angle )
{
	m_locomotorGoalType = ANGLE;
	m_locomotorGoalData.x = angle;
}

/// (6D9420, E1) only the type
void RA3AIUpdateInterface::setLocomotorGoalNone()
{
	m_locomotorGoalType = NONE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3AIUpdateInterface::isDoingGroundMovement() const
{
	const Object *obj = getObject();
	if (obj->isDisabledByType( DISABLED_UNMANNED ) && obj->isKindOf( KINDOF_PRODUCED_AT_HELIPAD ))
		return TRUE;
	if (getLocomotorSetValidSurfaces() == LOCOMOTORSURFACE_AIR)
		return FALSE;
	if (!hasCurLocomotor())
		return FALSE;
	if (getCurLocomotorLegalSurfaces() & LOCOMOTORSURFACE_AIR)
		return FALSE;
	if (obj->isDisabledByType( DISABLED_HELD ) && !canMoveWhileHeld())
		return FALSE;
	const PhysicsBehavior *physics = obj->getPhysics();
	if (obj->isAboveTerrain() && physics != nullptr && physics->getAllowToFall())
		return FALSE;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3AIUpdateInterface::isAircraftThatAdjustsDestination() const
{
	if (!hasCurLocomotor())
		return FALSE;
	const LocomotorAppearance app = getCurLocomotorAppearance();
	return app == LOCO_HOVER || app == LOCO_WINGS;
}

//-------------------------------------------------------------------------------------------------
/// its way left is measured as an aircraft's: in the air, or its way goes on past this path (more than 1), or it hovers
Bool RA3AIUpdateInterface::getTreatAsAircraftForLocoDistToGoal() const
{
	if (!isDoingGroundMovement() || getPathExtraDistance() > PATHFIND_CLOSE_ENOUGH)
		return TRUE;
	return hasCurLocomotor() && getCurLocomotorAppearance() == LOCO_HOVER;
}

//-------------------------------------------------------------------------------------------------
Bool RA3AIUpdateInterface::isMoving() const
{
	if (isIdle())
		return FALSE;
	return m_locomotorGoalType != NONE || m_isMoving;
}

//-------------------------------------------------------------------------------------------------
/// how far it has yet to go
Real RA3AIUpdateInterface::getLocomotorDistanceToGoal()
{
	const Object *obj = getObject();
	if (m_locomotorGoalType != POSITION_ON_PATH || m_path == nullptr || !hasCurLocomotor())
		return 0.0f;

	const Coord3D *pos = obj->getPosition();
	const PathNode *last = m_path->getLastNode();
	if (isCurLocomotorCloseEnoughDist3D() || obj->isKindOf( KINDOF_PROJECTILE ))
	{
		const Coord3D *dest = last != nullptr ? last->getPosition() : getGoalPosition();
		return sqrt( ThePartitionManager->getDistanceSquared( obj, dest, FROM_CENTER_3D ) );
	}

	Coord3D goalPos;
	Real dist;
	const Bool asAircraft = getTreatAsAircraftForLocoDistToGoal();
	if (asAircraft)
	{
		dist = m_path->computeFlightDistToGoal( pos, goalPos );
	}
	else
	{
		ClosestPointOnPathInfo info;
		m_path->computePointOnPath( getObject(), getPathfindLocoProps(), *pos, info );
		goalPos = info.posOnPath;
		dist = info.distAlongPath;
	}
	if (last != nullptr)
		goalPos = *last->getPosition();
	const Real dx = goalPos.x - pos->x;
	const Real dy = goalPos.y - pos->y;
	const Real distSqr = dx * dx + dy * dy;
	if (asAircraft)
		return sqr( dist ) > distSqr ? (Real)sqrt( distSqr ) : dist;
	return ( dist < PATHFIND_CELL_SIZE_F || sqr( dist ) < distSqr ) ? sqrtf( distSqr ) : dist;
}

//-------------------------------------------------------------------------------------------------
/// the state machine's goal; a player's not right at the edge of the map
void RA3AIUpdateInterface::setGoalPositionClipped( const Coord3D *in, CommandSourceType cmdSource )
{
	if (in == nullptr)
	{
		getStateMachine()->setGoalPosition( nullptr );
		return;
	}
	Coord3D to = *in;
	if (cmdSource == CMD_FROM_PLAYER)
	{
		const Object *obj = getObject();
		Real fudge = TheGlobalData->m_partitionCellSize * 0.5f;
		if (obj->isKindOf( KINDOF_AIRCRAFT ) && obj->isSignificantlyAboveTerrain() && hasCurLocomotor())
			fudge = max( fudge, getCurLocomotorPreferredHeight() );
		Region3D area;
		TheTerrainLogic->getExtent( &area );
		if (to.x < area.lo.x + fudge)
			to.x = area.lo.x + fudge;
		if (to.x > area.hi.x - fudge)
			to.x = area.hi.x - fudge;
		if (to.y < area.lo.y + fudge)
			to.y = area.lo.y + fudge;
		if (to.y > area.hi.y - fudge)
			to.y = area.hi.y - fudge;
	}
	getStateMachine()->setGoalPosition( &to );
}

//-------------------------------------------------------------------------------------------------
/// (6D9340, E1) the machine's goal object, its lock or not
void RA3AIUpdateInterface::friend_setGoalObject( Object *obj )
{
	const Bool locked = getStateMachine()->isLocked();
	getStateMachine()->unlock();
	getStateMachine()->setGoalObject( obj );
	if (locked)
		getStateMachine()->lock( "Friend_setGlobalObject re-locking" );
}

//-------------------------------------------------------------------------------------------------
/// (73B320, E1)
void RA3AIUpdateInterface::ignoreObstacle( const Object *obj )
{
	m_ignoreObstacleID = obj ? obj->getID() : INVALID_ID;
}

/// (6D96F0, E1)
void RA3AIUpdateInterface::ignoreObstacleID( ObjectID id )
{
	m_ignoreObstacleID = id;
}

//-------------------------------------------------------------------------------------------------
/** (E2) Red Alert 3 still saves this queue (AI+0x7C, +0x13C, +0x140, +0x440: 796FD0) and empties it (6D92D0), but none of its
	code found adds to it or runs it: the orders planned ahead are the unit's order chain (RA3OrderChain) */
Bool RA3AIUpdateInterface::queueWaypoint( const Coord3D *pos )
{
	return FALSE;
}

void RA3AIUpdateInterface::executeWaypointQueue()
{
}

/// (6D92D0, E1)
void RA3AIUpdateInterface::clearWaypointQueue()
{
	m_waypointCount = 0;
	m_executingWaypointQueue = FALSE;
}

//-------------------------------------------------------------------------------------------------
/// (7BD5E0 set, 7BD620 taken away: LocomotorSetUpgrade's; 7A9750, E1 + E2) the upgraded locomotors, at once if it uses its usual ones
void RA3AIUpdateInterface::setLocomotorUpgrade( Bool set )
{
	m_upgradedLocomotors = set;
	if (m_curLocomotorSet == LOCOMOTORSET_NORMAL || m_curLocomotorSet == LOCOMOTORSET_NORMAL_UPGRADED)
		chooseLocomotorSet( LOCOMOTORSET_NORMAL );
}

//-------------------------------------------------------------------------------------------------
// Waking, and asking again later
//-------------------------------------------------------------------------------------------------

/// (6EF560, E1) its next update is the next frame's, unless this is its update (which says at its end when it is next)
void RA3AIUpdateInterface::wakeUpNow()
{
	if (getWakeFrame() > UPDATE_SLEEP_NONE && !m_isInUpdate)
		setWakeFrame( getObject(), UPDATE_SLEEP_NONE );
}

/// (6EF4F0, E1) the path is asked for that many frames from now (0: not), awake by then
void RA3AIUpdateInterface::setQueueForPathTime( Int frames )
{
	if (frames >= UPDATE_SLEEP_NONE && getWakeFrame() > UPDATE_SLEEP( frames ) && !m_isInUpdate)
		setWakeFrame( getObject(), UPDATE_SLEEP( frames ) );
	m_queueForPathFrame = frames ? ( TheGameLogic->getFrame() + frames ) : 0;
}

//-------------------------------------------------------------------------------------------------
// Asking for a path (requestPath: RA3AIUpdateOrders.cpp)
//-------------------------------------------------------------------------------------------------

void RA3AIUpdateInterface::requestAttackPath( ObjectID victimID, const Coord3D *victimPos )
{
	if (getLocomotorSetValidSurfaces() == 0)
	{
		DEBUG_CRASH(( "Attempting to path immobile unit." ));
	}
	m_requestedDestination = *victimPos;
	m_requestedVictimID = victimID;
	m_isAttackPath = TRUE;
	m_isApproachPath = FALSE;
	m_isSafePath = FALSE;
	m_waitingForPath = TRUE;
	if (m_pathTimestamp > TheGameLogic->getFrame() - 3)
	{
		setQueueForPathTime( 2 * LOGICFRAMES_PER_SECOND );
		setLocomotorGoalNone();
		return;
	}
	UnitTrace::pathRequest( getObject(), "attack", victimPos );
	TheAI->pathfinder()->queueForPath( getObject()->getID() );
}

void RA3AIUpdateInterface::requestApproachPath( Coord3D *destination )
{
	if (getLocomotorSetValidSurfaces() == 0)
	{
		DEBUG_CRASH(( "Attempting to path immobile unit." ));
	}
	m_requestedDestination = *destination;
	m_isFinalGoal = TRUE;
	m_isAttackPath = FALSE;
	m_requestedVictimID = INVALID_ID;
	m_isApproachPath = TRUE;
	m_isSafePath = FALSE;
	m_waitingForPath = TRUE;
	if (m_pathTimestamp > TheGameLogic->getFrame() - 3)
	{
		setQueueForPathTime( 2 * LOGICFRAMES_PER_SECOND );
		return;
	}
	UnitTrace::pathRequest( getObject(), "approach", destination );
	TheAI->pathfinder()->queueForPath( getObject()->getID() );
}

/// a path away from that one, and from the one it ran from before
void RA3AIUpdateInterface::requestSafePath( ObjectID repulsor )
{
	if (repulsor != m_repulsor1)
		m_repulsor2 = m_repulsor1;
	m_repulsor1 = repulsor;
	m_isFinalGoal = FALSE;
	m_isAttackPath = FALSE;
	m_requestedVictimID = INVALID_ID;
	m_isApproachPath = FALSE;
	m_isSafePath = TRUE;
	m_waitingForPath = TRUE;
	if (m_pathTimestamp > TheGameLogic->getFrame() - 3)
	{
		setQueueForPathTime( 2 * LOGICFRAMES_PER_SECOND );
		return;
	}
	UnitTrace::pathRequest( getObject(), "safe", nullptr );
	TheAI->pathfinder()->queueForPath( getObject()->getID() );
}

//-------------------------------------------------------------------------------------------------
Bool RA3AIUpdateInterface::isQuickPathAvailable( const Coord3D *destination ) const
{
	if (destination == nullptr)
		return FALSE;
	Pathfinder::GZTag gzTag( Pathfinder::GZT_ISQUICKPATH );	// (GZ5 gzreads)
	TheAI->pathfinder()->gzNoted( "AIUpdateInterface::isQuickPathAvailable" );	// (GZ2)
	return TheAI->pathfinder()->clientSafeQuickDoesPathExistForUI( getPathfindLocoProps(), getObject()->getPosition(), destination );
}

//-------------------------------------------------------------------------------------------------
/// (6D92F0, and 786940's own test, E1) one of its locomotors flies and it does not go on the ground now
Bool RA3AIUpdateInterface::canComputeQuickPath()
{
	return ( getLocomotorSetValidSurfaces() & LOCOMOTORSURFACE_AIR ) != 0 && !isDoingGroundMovement();
}

//-------------------------------------------------------------------------------------------------
/** (7866A0, E1) straight there; an aircraft (6A56E0) round what stands in its way. One that already leads there (within 0.5) is kept.
	Not here: the curve laid into it (6AD3A0), its way through friends (path +0x1F: AI+0x43C), and an aircraft too fast for the
	start of its path having it made again (777C80 over 10) */
Bool RA3AIUpdateInterface::computeQuickPath( const Coord3D *destination )
{
	if (m_path != nullptr)
	{
		const PathNode *last = m_path->getLastNode();
		if (last != nullptr && last->getNextOptimized() == nullptr)
		{
			const Real dx = destination->x - last->getPosition()->x;
			const Real dy = destination->y - last->getPosition()->y;
			const Real dz = destination->z - last->getPosition()->z;
			if (dx * dx + dy * dy + dz * dz < 0.25f)
				return TRUE;
		}
	}
	destroyPath();
	Object *obj = getObject();
	if (obj->isKindOf( KINDOF_AIRCRAFT ) && !obj->isKindOf( KINDOF_PROJECTILE ))
	{
		m_path = TheAI->pathfinder()->getAircraftPath( obj, destination );
	}
	else
	{
		m_path = Path::create();
		m_path->prependNode( destination, LAYER_GROUND );
		Coord3D from = *obj->getPosition();
		from.z = destination->z;
		m_path->prependNode( &from, obj->getLayer() );
		m_path->getFirstNode()->setNextOptimized( m_path->getFirstNode()->getNext() );
		if (TheGlobalData->m_debugAI == AI_DEBUG_PATHS)
			TheAI->pathfinder()->setDebugPath( m_path );
	}
	m_pathTimestamp = TheGameLogic->getFrame();
	m_blockedFrames = 0;
	m_isBlockedAndStuck = FALSE;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/// a path made by another (the aircraft's states)
void RA3AIUpdateInterface::friend_setPath( Path *path )
{
	destroyPath();
	m_path = path;
}

//-------------------------------------------------------------------------------------------------
enum { WAYPOINT_PATH_LIMIT = 1024 };

/** (70CDE0 -> 6A1B90, E1; 7F5250, UnitAICreatePathExactState) its path straight along the waypoints, each with its offset, the last on a
	cell; the first link of each only. Not here: a leg that goes up on a bridge or down from it (the nodes 6A1B90 adds there, and
	each node's layer) */
void RA3AIUpdateInterface::setPathFromWaypoint( const Waypoint *way, const Coord2D *offset )
{
	destroyPath();
	m_path = Path::create();
	m_path->prependNode( getObject()->getPosition(), LAYER_GROUND );
	m_path->markOptimized();
	for (Int count = 0; way != nullptr && count <= WAYPOINT_PATH_LIMIT; ++count)
	{
		Coord3D at = *way->getLocation();
		at.x += offset->x;
		at.y += offset->y;
		if (way->getLink( 0 ) == nullptr)
			TheAI->pathfinder()->snapPosition( getObject(), &at );
		m_path->appendNode( &at, LAYER_GROUND );
		way = way->getLink( 0 );
	}
	m_waitingForPath = FALSE;
	TheAI->pathfinder()->setDebugPath( m_path );
	wakeUpNow();
}
