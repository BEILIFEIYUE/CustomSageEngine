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
#include "GameLogic/RA3Mover.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/TerrainLogic.h"

// (SAGE 2.0, 12-24: the AI's movement cut from Zero Hour's; claude_docs 04_ai_moves.md) TRUE: this switch says as before
static Bool isOld( const char *value )
{
	return value != nullptr && value[0] == '1';
}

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
/** (6EFC10, E1) it can go on the ground now: its set not the air's alone, a locomotor that does not fly, not HELD. Nothing about a
	helicopter without its pilot, nor about falling: what is thrown has no path (7A9870), and its step waits (7D7BA0).
	GGC_RA3_GROUNDMOVE_OLD=1: both looked at, as before */
Bool RA3AIUpdateInterface::isDoingGroundMovement() const
{
	const Object *obj = getObject();
	const Bool old = isOld( GGC_LOGIC_ENV("GGC_RA3_GROUNDMOVE_OLD") );
	if (old && obj->isDisabledByType( DISABLED_UNMANNED ) && obj->isKindOf( KINDOF_PRODUCED_AT_HELIPAD ))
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
	if (old && obj->isAboveTerrain() && physics != nullptr && physics->getAllowToFall())
		return FALSE;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** (6D9430, E1: the goal's claim 6B1B40, the goal's test 6A6E40, the attack's place 786C80 / 813540) its goal is kept clear of the
	other aircraft's alone: WINGS, or a HOVER / HOVER_TANK with a height to keep; not a SHIP, nor one that hovers on the ground.
	(Locomotor+0x54, the way the height still has to go after a change, is added there: ours has none.)
	GGC_RA3_AIR_ADJUST_OLD=1: by Zero Hour's kinds (HOVER, HOVER_TANK and SHIP alike), as before */
Bool RA3AIUpdateInterface::isAircraftThatAdjustsDestination() const
{
	if (!hasCurLocomotor())
		return FALSE;
	const Int kind = getRA3CurLocomotor()->getLocomotorTemplate()->getRA3Appearance();
	if (kind >= 0 && !isOld( GGC_LOGIC_ENV("GGC_RA3_AIR_ADJUST_OLD") ))
		return kind == RA3_APP_WINGS || ( ( kind == RA3_APP_HOVER || kind == RA3_APP_HOVER_TANK ) && getCurLocomotorPreferredHeight() > 0.0f );
	const LocomotorAppearance app = getCurLocomotorAppearance();
	return app == LOCO_HOVER || app == LOCO_WINGS;
}

//-------------------------------------------------------------------------------------------------
/** (6D9470, E1) its way left is measured as an aircraft's: in the air, or its way goes on past this path (more than 1), or a HOVER (not a
	HOVER_TANK nor a SHIP). GGC_RA3_GOAL_DIST_OLD=1: those two too, as before */
Bool RA3AIUpdateInterface::getTreatAsAircraftForLocoDistToGoal() const
{
	if (!isDoingGroundMovement() || getPathExtraDistance() > PATHFIND_CLOSE_ENOUGH)
		return TRUE;
	if (!hasCurLocomotor())
		return FALSE;
	const Int kind = getRA3CurLocomotor()->getLocomotorTemplate()->getRA3Appearance();
	if (kind >= 0 && !isOld( GGC_LOGIC_ENV("GGC_RA3_GOAL_DIST_OLD") ))
		return kind == RA3_APP_HOVER;
	return getCurLocomotorAppearance() == LOCO_HOVER;
}

//-------------------------------------------------------------------------------------------------
/** (755BD0 with 0, E1; 76E200, adding to the path it follows, asks it where Zero Hour asks isMoving) inside another it is the other's
	(not a HORDE's); never an IMMOBILE one, nor one with a disabled type its AI does not go on with; else a move goes on (AI+0x439), its
	locomotor circles (CirclingRadius), or it is not idle and its locomotor has a goal, an angle too.
	(RA3Push::stillMoving is the same test for the push, FALSE too while a path is asked for.) GGC_RA3_ISMOVING_OLD=1: not idle with a
	goal or a move, as before */
Bool RA3AIUpdateInterface::isMoving() const
{
	if (!isOld( GGC_LOGIC_ENV("GGC_RA3_ISMOVING_OLD") ))
	{
		const RA3AIUpdateInterface *ai = this;
		const Object *obj = getObject();
		for (;;)
		{
			if (obj->isKindOf( KINDOF_IMMOBILE ))
				return FALSE;
			const Object *in = obj->getContainedBy();
			const RA3AIUpdateInterface *inAI = of( in );
			if (inAI == nullptr || RA3GameObjectTemplate::of( in->getTemplate() ).hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_HORDE ))
				break;
			ai = inAI;
			obj = in;
		}
		if (obj->isDisabled() && !ai->getDisabledTypesToProcess().testForAll( obj->getDisabledFlags() ))
			return FALSE;
		if (ai->m_isMoving)
			return TRUE;
		if (ai->m_ra3CurLocomotor != nullptr && ai->m_ra3CurLocomotor->getLocomotorTemplate()->getRA3CirclingRadius() > 0.0f)
			return TRUE;
		return !ai->isIdle() && ai->m_locomotorGoalType != NONE;
	}
	if (isIdle())
		return FALSE;
	return m_locomotorGoalType != NONE || m_isMoving;
}

//-------------------------------------------------------------------------------------------------
/** (70D500, E1) how far it has yet to go: to the place it is sent straight to, in 3-D; 200 when it follows a path it has not got; along
	its path from the point its speed ahead on it (691D70, 68C720), but straight to the end when that is within 20 or is the longer.
	(Our mover's path; one it has not begun, or that it does not move: Path's own measure, as before.)
	GGC_RA3_GOAL_DIST_OLD=1: 0, 0 and Path's measure from where it is with 10, as before */
Real RA3AIUpdateInterface::getLocomotorDistanceToGoal()
{
	const Object *obj = getObject();
	const Bool old = isOld( GGC_LOGIC_ENV("GGC_RA3_GOAL_DIST_OLD") );
	if (!old && m_locomotorGoalType == POSITION_EXPLICIT)
	{
		const Coord3D *at = obj->getPosition();
		const Real dx = m_locomotorGoalData.x - at->x;
		const Real dy = m_locomotorGoalData.y - at->y;
		const Real dz = m_locomotorGoalData.z - at->z;
		return sqrtf( dx * dx + dy * dy + dz * dz );
	}
	if (!old && m_locomotorGoalType == POSITION_ON_PATH && m_path == nullptr)
		return 200.0f;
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
	else if (!old && m_ra3Mover != nullptr && RA3Mover::handles( obj, m_ra3CurLocomotor ) && m_ra3Mover->madeFrom( m_path )
		&& m_ra3Mover->getPath().head() >= 0)
	{
		RA3MoverGameEnv env;
		const RA3PathSample ahead = m_ra3Mover->getPath().sampleAhead( m_ra3Mover->getLoco().speed, env );
		goalPos.set( ahead.pos.x, ahead.pos.y, ahead.pos.z );
		dist = RA3MoverStep::lenWalk( m_ra3Mover->getPath(), ahead );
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
	return ( dist < ( old ? PATHFIND_CELL_SIZE_F : 20.0f ) || sqr( dist ) < distSqr ) ? sqrtf( distSqr ) : dist;
}

//-------------------------------------------------------------------------------------------------
/** (70CBA0, E1) the state machine's goal; a player's not right at the edge of the map: half a partition cell from it, an aircraft that is
	an AIRBORNE_TARGET its height. (It takes the facing to end with too: ours is setRA3FinalFacing.)
	GGC_RA3_GOAL_CLIP_OLD=1: an aircraft well above the ground, as before */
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
		const Bool aloft = isOld( GGC_LOGIC_ENV("GGC_RA3_GOAL_CLIP_OLD") ) ? obj->isSignificantlyAboveTerrain()
			: obj->testStatus( OBJECT_STATUS_AIRBORNE_TARGET );
		if (obj->isKindOf( KINDOF_AIRCRAFT ) && aloft && hasCurLocomotor())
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

/// GGC_RA3_PATH_REQUEST_WAIT_OLD=1: a path asked for within 3 frames of the last one waits two seconds, whatever it is, as before
static Bool requestWaitOld()
{
	return isOld( GGC_LOGIC_ENV("GGC_RA3_PATH_REQUEST_WAIT_OLD") );
}

/// (7A95F0 -> 7A9510, kind 2, E1) asked for at once, however short a time after the last one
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
	if (requestWaitOld() && m_pathTimestamp > TheGameLogic->getFrame() - 3)
	{
		setQueueForPathTime( 2 * LOGICFRAMES_PER_SECOND );
		setLocomotorGoalNone();
		return;
	}
	UnitTrace::pathRequest( getObject(), "attack", victimPos );
	TheAI->pathfinder()->queueForPath( getObject()->getID() );
}

/// (7A9650 -> 7A9510, kind 3, E1) as near as it can get; at once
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
	if (requestWaitOld() && m_pathTimestamp > TheGameLogic->getFrame() - 3)
	{
		setQueueForPathTime( 2 * LOGICFRAMES_PER_SECOND );
		return;
	}
	UnitTrace::pathRequest( getObject(), "approach", destination );
	TheAI->pathfinder()->queueForPath( getObject()->getID() );
}

/** (7A96B0, kind 1, E1 + E2) a path away from that one, and from the one it ran from before. This one alone waits two seconds, when its
	last path is of this frame or the one before, and it stands meanwhile (6EFA70: its path goes) */
void RA3AIUpdateInterface::requestSafePath( ObjectID repulsor )
{
	const Bool waitOld = requestWaitOld();
	const Bool waits = m_pathTimestamp > TheGameLogic->getFrame() - ( waitOld ? 3 : 2 );
	if (!waitOld && waits)
		destroyPath();
	else if (!waitOld)
		m_requestedDestination = *getObject()->getPosition();
	if (repulsor != m_repulsor1)
		m_repulsor2 = m_repulsor1;
	m_repulsor1 = repulsor;
	m_isFinalGoal = FALSE;
	m_isAttackPath = FALSE;
	m_requestedVictimID = INVALID_ID;
	m_isApproachPath = FALSE;
	m_isSafePath = TRUE;
	m_waitingForPath = TRUE;
	if (waits)
	{
		setQueueForPathTime( 2 * LOGICFRAMES_PER_SECOND );
		return;
	}
	UnitTrace::pathRequest( getObject(), "safe", nullptr );
	TheAI->pathfinder()->queueForPath( getObject()->getID() );
}

//-------------------------------------------------------------------------------------------------
/** (6D93C0 -> 6AF940, E1; 5535F0, the computer player's place for a building, asks it) by the zones, the structures in them; there is no
	other one without them for the interface. GGC_RA3_GZ_QUICK2_OLD=1: Zero Hour's zones without the structures, as before */
Bool RA3AIUpdateInterface::isQuickPathAvailable( const Coord3D *destination ) const
{
	if (destination == nullptr)
		return FALSE;
	if (RA3Pathfinder::ra3GZQuick2New())
		return RA3Pathfinder::get()->ra3QuickReach( "isQuickPathAvailable", getObject(), getPathfindLocoProps(), getObject()->getPosition(), destination );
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
/** (70D440, E1) a path made by another (the aircraft's states); one through friends has them give way (70CD00), as any new path.
	GGC_RA3_SETPATH_OLD=1: not, as before */
void RA3AIUpdateInterface::friend_setPath( Path *path )
{
	destroyPath();
	m_path = path;
	if (m_path != nullptr && !getObject()->isKindOf( KINDOF_NO_COLLIDE ) && !isOld( GGC_LOGIC_ENV("GGC_RA3_SETPATH_OLD") ))
		TheAI->pathfinder()->moveAllies( getObject(), m_path );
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
