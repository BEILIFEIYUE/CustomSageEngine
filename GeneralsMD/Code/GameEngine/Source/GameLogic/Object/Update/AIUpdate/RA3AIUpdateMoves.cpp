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
#include "Common/SageGame.h"
#include "Common/ThingTemplate.h"
#include "Common/UnitTrace.h"
#include "GameLogic/AI.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/Pathfinder/RA3Path.h"
#include "GameLogic/RA3Mover.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/SageStateMachine.h"
#include "GameLogic/TerrainLogic.h"

// (SAGE 2.0, 12-24: the AI's movement cut from Zero Hour's; claude_docs 04_ai_moves.md) TRUE: this switch says as before
static Bool isOld( const char *value )
{
	return value != nullptr && value[0] == '1';
}

Bool RA3AIUpdateInterface::s_ra3SamePathKept = FALSE;

/// Ours, no function of the original's: a switch at 1, and Command & Conquer 3's games, take the old way
Bool RA3AIUpdateInterface::ra3PathRuleOn( const char *old )
{
	return RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !isOld( old );
}

/// (Locomotor+0x54, E1: 6D9430 and 70CBA0 add it to +0x44) what its height still has to go after a change of locomotor (73ABC0 starts it,
/// 715ED0 / 778AA0 wear it down). GGC_RA3_LOCO_BLEND_OLD=1: not counted, as before
static Real heightStillToGo( const RA3Locomotor *loco )
{
	return loco != nullptr && RA3AIUpdateInterface::ra3PathRuleOn( GGC_LOGIC_ENV("GGC_RA3_LOCO_BLEND_OLD") ) ? loco->ra3HeightBlend() : 0.0f;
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
/** +628, 6EFC10 (E1): does it go on the ground: its set's surfaces (AI+528) are not the air's alone; it has a locomotor (AI+540); that one's
	(template +8) are not the air's; it is not HELD. Nothing about falling: what is thrown has no path (7A9870), and its step waits (7D7BA0).
	(canMoveWhileHeld: a new unit's JustBuiltTime is HELD here, not there) GGC_RA3_GROUNDMOVE_OLD=1: a helicopter without its pilot goes on
	the ground, one that falls does not */
Bool RA3AIUpdateInterface::isDoingGroundMovement() const
{
	const Object *obj = getObject();
	const Bool old = isOld( GGC_LOGIC_ENV("GGC_RA3_GROUNDMOVE_OLD") );
	if (old && obj->isDisabledByType( DISABLED_UNMANNED ) && obj->isKindOf( KINDOF_PRODUCED_AT_HELIPAD ))
		return TRUE;
	const Bool goes = getLocomotorSetValidSurfaces() != LOCOMOTORSURFACE_AIR && hasCurLocomotor() &&
		(getCurLocomotorLegalSurfaces() & LOCOMOTORSURFACE_AIR) == 0 &&
		(!obj->isDisabledByType( DISABLED_HELD ) || canMoveWhileHeld());
	if (!goes || !old)
		return goes;
	const PhysicsBehavior *physics = obj->getPhysics();
	return !(obj->isAboveTerrain() && physics != nullptr && physics->getAllowToFall());
}

//-------------------------------------------------------------------------------------------------
/** (6D9430, E1: the goal's claim 6B1B40, the goal's test 6A6E40, the attack's place 786C80 / 813540) its goal is kept clear of the
	other aircraft's alone: WINGS, or a HOVER / HOVER_TANK with a height to keep (heightStillToGo with it); not a SHIP, nor one that hovers
	on the ground.
	GGC_RA3_AIR_ADJUST_OLD=1: by Zero Hour's kinds (HOVER, HOVER_TANK and SHIP alike), as before */
Bool RA3AIUpdateInterface::isAircraftThatAdjustsDestination() const
{
	if (!hasCurLocomotor())
		return FALSE;
	const Int kind = getRA3CurLocomotor()->getLocomotorTemplate()->getRA3Appearance();
	if (kind >= 0 && !isOld( GGC_LOGIC_ENV("GGC_RA3_AIR_ADJUST_OLD") ))
		return kind == RA3_APP_WINGS || ( ( kind == RA3_APP_HOVER || kind == RA3_APP_HOVER_TANK )
			&& heightStillToGo( getRA3CurLocomotor() ) + getCurLocomotorPreferredHeight() > 0.0f );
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
		const Coord3D *dest = last != nullptr ? last->getPosition() : SageStateKernel::point( *getStateMachine() );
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
	else if (!old && RA3Pathfinder::ra3Search23( GGC_LOGIC_ENV("GGC_RA3_GOAL_DIST10_OLD") ))
	{
		// (691D70: its speed ahead first) GGC_RA3_GOAL_DIST10_OLD=1: Path's own measure, as before
		const Real ahead = m_ra3Mover != nullptr ? m_ra3Mover->getLoco().speed : 0.0f;
		const Real left = ra3ChainLeft( m_path, *pos ) - ahead;
		dist = left > 0.0f ? left : 0.0f;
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
			fudge = max( fudge, heightStillToGo( getRA3CurLocomotor() ) + getCurLocomotorPreferredHeight() );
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
/// 6D9340 (E1): the root's goal object (its vt+60) though it is locked: +120 off, and on again if it was
void RA3AIUpdateInterface::friend_setGoalObject( Object *obj )
{
	AIStateMachine *root = getStateMachine();
	const Bool wasLocked = root->isLocked();
	if (wasLocked)
		root->unlock();
	root->setGoalObject( obj );
	if (wasLocked)
		root->lock( "Friend_setGlobalObject re-locking" );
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

/// (6F0360, E1) that one, or the one it is letting go of (ra3IgnoreToo)
RA3AIUpdateInterface::RA3AsAsked::RA3AsAsked( RA3AIUpdateInterface &ai, Bool longer ) : m_ai( nullptr )
{
	if (ai.m_ra3Asking || !(longer || ai.m_ra3FromRequest) || !ra3PathRuleOn( GGC_LOGIC_ENV("GGC_RA3_REQUEST_IGNORE_OLD") ))
		return;
	m_ai = &ai;
	ai.m_ra3AskedIgnored = longer ? ai.m_ra3PathIgnored : ai.m_ra3RequestedIgnored;
	ai.m_ra3Asking = TRUE;
}

void RA3AIUpdateInterface::RA3AsAsked::end()
{
	if (m_ai != nullptr)
		m_ai->m_ra3Asking = FALSE;
	m_ai = nullptr;
}

void RA3AIUpdateInterface::ra3NotePathRequest()
{
	m_ra3PathIgnored = m_ra3FromRequest ? m_ra3RequestedIgnored : getIgnoredObstacleID();
	m_ra3PathWeapon = m_ra3FromRequest ? m_ra3RequestedWeapon : nullptr;
}

Bool RA3AIUpdateInterface::ra3AsksRoom() const
{
	return !getObject()->isKindOf( KINDOF_NO_COLLIDE )
		|| (RA3Pathfinder::ra3E1R4( getObject() ) && ra3PathRuleOn( GGC_LOGIC_ENV("GGC_RA3_NOCOLLIDE_SCAN_OLD") ));
}

const Weapon *RA3AIUpdateInterface::ra3AttackWeapon() const
{
	const Object *obj = getObject();
	const Weapon *weapon = obj->getCurrentWeapon();
	return weapon != nullptr || !ra3PathRuleOn( GGC_LOGIC_ENV("GGC_RA3_REQUEST_WEAPON_OLD") ) ? weapon : obj->getWeaponInWeaponSlot( PRIMARY_WEAPON );
}

ObjectID RA3AIUpdateInterface::getIgnoredObstacleID() const
{
	if (m_ra3Asking)
		return m_ra3AskedIgnored;
	return m_ignoreObstacleID != INVALID_ID ? m_ignoreObstacleID : m_ra3IgnoredToo;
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
	const UnsignedInt now = TheGameLogic->getFrame();
	// at least a frame, sooner than it wakes, and not in its own update (AI+1091): awake then
	if (frames >= 1 && !m_isInUpdate && (Int)getWakeFrame() > frames)
		setWakeFrame( getObject(), UPDATE_SLEEP( frames ) );
	m_queueForPathFrame = frames != 0 ? now + frames : 0;
}

//-------------------------------------------------------------------------------------------------
// Asking for a path (requestPath: RA3AIUpdateOrders.cpp)
//-------------------------------------------------------------------------------------------------

/// now FALSE: what is searched next does not begin where something was asked for
void RA3AIUpdateInterface::ra3NoteRequest( Bool now )
{
	m_ra3LineRefused = FALSE;
	m_ra3FromRequest = now && ra3PathRuleOn( GGC_LOGIC_ENV("GGC_RA3_REQUEST_FROM_OLD") );
	if (m_ra3FromRequest)
	{
		m_ra3RequestedFrom = *getObject()->getPosition();
		m_ra3RequestedHeldUp = m_ra3Push.blockCount > 0;
		m_ra3RequestedOnPath = m_path != nullptr;
		if (m_isSafePath)
			ra3AwayFrom( m_ra3RequestedAway, m_ra3RequestedRadius );
		m_ra3RequestedKind = m_isSafePath ? RA3_ASKS_AWAY : m_isAttackPath ? RA3_ASKS_ATTACK : m_isApproachPath ? RA3_ASKS_APPROACH : RA3_ASKS_WAY;
		m_ra3RequestedIgnored = getIgnoredObstacleID();
		const Weapon *weapon = m_isAttackPath ? ra3AttackWeapon() : nullptr;
		m_ra3RequestedWeapon = weapon != nullptr ? weapon->getTemplate() : nullptr;
		if (m_isAttackPath)
			m_ra3RequestedPlace = ra3AttackPlace( m_requestedVictimID != INVALID_ID ? TheGameLogic->findObjectByID( m_requestedVictimID ) : nullptr,
				m_requestedDestination );
	}
}

void RA3AIUpdateInterface::ra3CursorToPlace()
{
	const Coord3D *at = getObject()->getPosition();
	const PathNode *first = m_path != nullptr ? m_path->getFirstNode() : nullptr;
	if (first == nullptr || (first->getPosition()->x == at->x && first->getPosition()->y == at->y) || !ra3PathRuleOn( GGC_LOGIC_ENV("GGC_RA3_REQUEST_FROM_OLD") ))
		return;
	RA3Path::of( m_path )->ra3UpdateCursor( *at, TRUE );
	if (m_ra3Mover != nullptr)
		m_ra3Mover->ra3TakeCursor( m_path );
}

Bool RA3AIUpdateInterface::ra3RequestStepsOn()
{
	return ra3PathRuleOn( GGC_LOGIC_ENV("GGC_RA3_REQUEST_STEPS_OLD") );
}

/// (73A920, E1) the places of the one it runs from and of the one before (none: far off the map; one alone: his for both), and how far: what it sees and
/// RepulsedDistance
void RA3AIUpdateInterface::ra3AwayFrom( Coord3D away[2], Real &radius ) const
{
	away[0].set( -1000.0f, -1000.0f, 0.0f );
	if (const Object *repulsor = TheGameLogic->findObjectByID( m_repulsor1 ))
		away[0] = *repulsor->getPosition();
	away[1] = away[0];
	if (const Object *before = TheGameLogic->findObjectByID( m_repulsor2 ))
		away[1] = *before->getPosition();
	radius = getObject()->getVisionRange() + TheAI->getAiData()->m_repulsedDistance + (Real)ra3FleeDistance();
}

/** (7A9510's case 1 -> 73A920 -> 6B3470 -> 70D310, E1) from where it was as it asked, away from where they were then; handed over as any path: rounded,
	those in its way asked to make room (70CD00), its end claimed; none found: the path in hand stays. GGC_RA3_SAFE_DELIVER_OLD=1: the path in hand
	dropped first, and the new one only put in its place, as before */
void RA3AIUpdateInterface::ra3ComputeSafePath( PathfindServicesInterface *pathServices )
{
	Object *obj = getObject();
	Coord3D away[2] = { m_ra3RequestedAway[0], m_ra3RequestedAway[1] };
	Real radius = m_ra3RequestedRadius;
	if (!m_ra3FromRequest || radius <= 0.0f)
		ra3AwayFrom( away, radius );
	RA3AsAsked asAsked( *this, FALSE );
	Path *found = pathServices->findSafePath( obj, getPathfindLocoProps(), ra3PathFrom(), &away[0], &away[1], radius );
	asAsked.end();
	if (found != nullptr && found->getFirstNode() == nullptr)
	{
		deleteInstance( found );
		found = nullptr;
	}
	m_blockedFrames = 0;
	if (found != nullptr)
	{
		destroyPath();
		m_path = found;
		m_ra3ExtendNow = FALSE;
		ra3NotePathRequest();
		if (RA3Pathfinder::ra3Search23( GGC_LOGIC_ENV("GGC_RA3_SAFE_ROUTE_OLD") ))
			ra3NoteSafePath( away, radius );
		if (m_ra3CurLocomotor != nullptr)
			m_ra3CurLocomotor->ra3NewPath( obj, m_path );
		// (70D310, E1) an ultra accurate one's path ends at AI+0x168 whatever it is for: here where it was as it asked (7A96B0). The original's own mistake, kept
		if (ra3ExactEndLate())
			ra3ExactEnd();
		setLocomotorGoalPositionOnPath();
		if (ra3AsksRoom())
			TheAI->pathfinder()->moveAllies( obj, m_path );
		if (m_path->getLastNode() != nullptr)
			RA3Pathfinder::get()->updateGoalOfOrder( obj, m_path->getLastNode()->getPosition(), m_path->getLastNode()->getLayer() );
	}
	m_ra3Push.blockCount = 0;
	m_ra3Push.blockedMark = FALSE;
}

Bool RA3AIUpdateInterface::ra3ExactEndLate()
{
	return ra3PathRuleOn( GGC_LOGIC_ENV("GGC_RA3_EXACT_END_OLD") ) && RA3Pathfinder::ra3Ring2CurveOn();
}

void RA3AIUpdateInterface::ra3ExactEnd()
{
	if (m_path == nullptr || m_ra3CurLocomotor == nullptr || !m_ra3CurLocomotor->isUltraAccurate())
		return;
	m_path->updateLastNode( &m_requestedDestination );
	if (m_ra3Mover != nullptr && m_ra3Mover->ra3Source() == m_path && m_ra3Mover->ra3TakesAsIs( m_path ))
		m_ra3Mover->ra3Resync( m_path );
}

void RA3AIUpdateInterface::ra3StampPath( Bool straight )
{
	m_ra3PathStraight = straight;
	if (straight || !ra3PathRuleOn( GGC_LOGIC_ENV("GGC_RA3_PATH_STAMP_OLD") ))
		m_pathTimestamp = TheGameLogic->getFrame();
}

/// GGC_RA3_PATH_REQUEST_WAIT_OLD=1: a path asked for within 3 frames of the last one waits two seconds, whatever it is, as before
static Bool requestWaitOld()
{
	return isOld( GGC_LOGIC_ENV("GGC_RA3_PATH_REQUEST_WAIT_OLD") );
}

/** 7A9510 (E1): what each of these ends in: AI+1076 says what is asked (1 away from another, 2 to attack, 3 as near as it gets), and it is
	looked for. An approach by one that does not go on the ground (6EFC10) is an ordinary path: doPathfind, when the pathfinder's
	queue comes to it */
void RA3AIUpdateInterface::lookForPath( Int kind, const char *note, const Coord3D *to )
{
	enum { AWAY = 1, ATTACK = 2, APPROACH = 3 };
	DEBUG_ASSERTCRASH( getLocomotorSetValidSurfaces() != 0, ("Attempting to path immobile unit.") );
	m_isSafePath = kind == AWAY;
	m_isAttackPath = kind == ATTACK;
	m_isApproachPath = kind == APPROACH;
	m_waitingForPath = TRUE;
	m_ra3AttackAsked = FALSE;
	// GGC_RA3_PATH_REQUEST_WAIT_OLD=1: one asked for within 3 frames of the last waits two seconds, whatever it is
	const UnsignedInt now = TheGameLogic->getFrame();
	const Bool tooSoon = requestWaitOld() ? m_pathTimestamp > now - 3 : kind == AWAY && m_pathTimestamp > now - 2;
	ra3NoteRequest( !tooSoon );
	if (tooSoon)
	{
		setQueueForPathTime( 2 * LOGICFRAMES_PER_SECOND );
		if (kind == ATTACK)
			setLocomotorGoalNone();
		// (7A96B0 ends in 6EFA70, E1: AI+1072 off too) it waits for no path: the state that asked fails at its next step (8084B0, 7F0860).
		// The path is asked for once more all the same (7A9870: update). GGC_RA3_SAFE_WAIT_OLD=1: it stands the two seconds
		else if (ra3PathRuleOn( GGC_LOGIC_ENV("GGC_RA3_SAFE_WAIT_OLD") ))
			destroyPath();
		return;
	}
	UnitTrace::pathRequest( getObject(), note, to );
	// (7A9510 -> 796500 -> 786C80, E1) an attack's answer comes in the call unless it takes a search
	if (kind == ATTACK && ra3AttackAnsweredNow() && RA3Pathfinder::get()->ra3ServeNow( getObject()->getID() ))
		return;
	const Weapon *weapon = kind == ATTACK ? ra3AttackWeapon() : nullptr;
	m_ra3AttackAsked = weapon != nullptr && !weapon->isContactWeapon() && ra3PathRuleOn( GGC_LOGIC_ENV("GGC_RA3_ATTACK_NOW_OLD") );
	TheAI->pathfinder()->queueForPath( getObject()->getID() );
}

/// 7A95F0 (E1), kind 2: the place to AI+360, the target to AI+356; at once, however short a time after the last one. (How far the place is
/// from the target's own, AI+372, is its search's: computeAttackPath)
void RA3AIUpdateInterface::requestAttackPath( ObjectID victimID, const Coord3D *victimPos )
{
	m_requestedDestination = *victimPos;
	m_requestedVictimID = victimID;
	lookForPath( 2, "attack", victimPos );
}

/// 7A9650 (E1), kind 3: the place, no target; at once
void RA3AIUpdateInterface::requestApproachPath( Coord3D *destination )
{
	// (7A9510, E1) one that does not go on the ground: as any other way (786940), and in the call too. GGC_RA3_ATTACK_NOW_OLD=1: in the queue, as before
	if (!isDoingGroundMovement() && ra3PathRuleOn( GGC_LOGIC_ENV("GGC_RA3_ATTACK_NOW_OLD") ))
	{
		requestPath( destination, FALSE );
		return;
	}
	m_requestedDestination = *destination;
	m_requestedVictimID = INVALID_ID;
	m_isFinalGoal = TRUE;
	lookForPath( 3, "approach", destination );
}

/** 7A96B0 (E1 + E2), kind 1: away from that one (AI+476), and from the one it ran from before (AI+480: only another one moves it there); no
	target. Its last path (AI+380) of this frame or the one before: two seconds' wait (6EF4F0), and it stands meanwhile (6EFA70: its path
	goes). Else from where it is, at once */
void RA3AIUpdateInterface::requestSafePath( ObjectID repulsor )
{
	if (m_repulsor1 != repulsor)
		m_repulsor2 = m_repulsor1;
	m_repulsor1 = repulsor;
	m_requestedVictimID = INVALID_ID;
	m_isFinalGoal = FALSE;
	if (!requestWaitOld())
	{
		if (m_pathTimestamp > TheGameLogic->getFrame() - 2)
			destroyPath();
		else
			m_requestedDestination = *getObject()->getPosition();
	}
	lookForPath( 1, "safe", nullptr );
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
/// (7866A0's head, E1) the path ends there already: within 0.5, in 3-D
Bool RA3AIUpdateInterface::ra3LeadsTo( Path *path, const Coord3D *destination ) const
{
	const PathNode *last = path != nullptr ? path->getLastNode() : nullptr;
	if (last == nullptr || last->getNextOptimized() != nullptr)
		return FALSE;
	const Real dx = destination->x - last->getPosition()->x;
	const Real dy = destination->y - last->getPosition()->y;
	const Real dz = destination->z - last->getPosition()->z;
	return dx * dx + dy * dy + dz * dz < 0.25f;
}

/** (7866A0, E1) straight there; an aircraft (6A56E0) round what stands in its way. One that already leads there (within 0.5) is kept.
	Then as 7866A0 and 70D310 hand it over: flagged as going through friends with AI+0x43C (path +0x1F), its curve laid into it at once
	(6AD3A0), followed, those in its way asked to make room (70CD00); ring 2 leaves it alone (6B1F50: its request has no object).
	GGC_RA3_QUICKPATH_CURVE_OLD=1: only made, its curve at its first step, as before.
	An aircraft whose curve could not be made (path +0x20), with BrakeBeforeReorienting (its template +0x187) and more than 10 to brake
	(777C80): made again (6A56E0 with 1) with a first point 0.9 of that way ahead of its nose, kept as it is (no curve), to brake on and
	ask again from there (path +0x21: 777DC0, 8084B0). No locomotor of Red Alert 3's has that flag.
	GGC_RA3_BRAKE_FIRST_OLD=1: not, as before */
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
	ra3StampPath( TRUE );
	m_blockedFrames = 0;
	m_isBlockedAndStuck = FALSE;
	if (m_path == nullptr || !ra3PathRuleOn( GGC_LOGIC_ENV("GGC_RA3_QUICKPATH_CURVE_OLD") ))
		return TRUE;
	RA3Locomotor *loco = m_ra3CurLocomotor;
	if (loco != nullptr)
		loco->ra3NewPath( obj, m_path );
	if (loco != nullptr && m_ra3Mover != nullptr && obj->isKindOf( KINDOF_AIRCRAFT ) && !obj->isKindOf( KINDOF_PROJECTILE )
		&& loco->getLocomotorTemplate()->getRA3BrakeBeforeReorienting() && ra3PathRuleOn( GGC_LOGIC_ENV("GGC_RA3_BRAKE_FIRST_OLD") ))
	{
		const Real speed = m_ra3Mover->getLoco().speed;
		const Real toBrake = speed != 0.0f && m_ra3Mover->getPath().reorientPending() ? loco->ra3BrakeDistance( obj, speed ) : 0.0f;
		if (toBrake > 10.0f)
		{
			destroyPath();
			m_path = RA3Pathfinder::get()->ra3AircraftPath( obj, destination, toBrake * 0.9f );
			RA3Path::of( m_path )->ra3KeepAsIs();
			RA3Path::of( m_path )->ra3SetBrakesFirst();
			loco->ra3NewPath( obj, m_path );
		}
	}
	if (ra3ExactEndLate())
		ra3ExactEnd();
	m_path->setBlockedByAlly( ra3Ai1084() );
	RA3Path::of( m_path )->ra3SetRing2Done();
	// (70D310)
	ra3IgnoreToo( INVALID_ID );
	setLocomotorGoalPositionOnPath();
	m_ra3Push.blockCount = 0;
	m_ra3Push.blockedMark = FALSE;
	if (ra3AsksRoom())
		TheAI->pathfinder()->moveAllies( obj, m_path );
	// (70D310 -> 6988B0, 6B3100) and its end is claimed, as any path's that gets there. GGC_RA3_QUICKPATH_CLAIM_OLD=1: not, as before
	const PathNode *end = m_path->getLastNode();
	if (end != nullptr && ra3PathRuleOn( GGC_LOGIC_ENV("GGC_RA3_QUICKPATH_CLAIM_OLD") ))
		RA3Pathfinder::get()->updateGoalOfOrder( obj, end->getPosition(), end->getLayer() );
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** (796500, 786C80 -> 6B3580 -> 70D310, E1) its attack path comes from the ATTACK search (findAttackPath: ra3AttackSearchOn, a unit the 20-unit
	search serves) and nothing after it: none found, the path in hand stays, no move to the target instead.
	GGC_RA3_ATTACKFAIL_OLD=1: dropped first, and that move, as before */
Bool RA3AIUpdateInterface::ra3AttackSearchAlone() const
{
	return ra3PathRuleOn( GGC_LOGIC_ENV("GGC_RA3_ATTACKFAIL_OLD") ) && RA3Pathfinder::ra3AttackSearchOn()
		&& RA3Pathfinder::get()->ra3Grid20On( getObject(), getLocomotorSetValidSurfaces(), TRUE );
}

//-------------------------------------------------------------------------------------------------
/** (7A9510's case 3 -> 6B3250, E1) as near as it gets: no line query, no navmesh, the same search as a move's (its request differs only in
	req+0x3C, how much the way's length counts against the distance left at the best cell: 0.05, a move's 0; GGC_RA3_APPROACH_COST_OLD=1: 0)
	and its best cell's path when it does not get there, taken as any (70D310): none found, the path in hand stays */
void RA3AIUpdateInterface::ra3ComputeApproachPath( PathfindServicesInterface *pathServices )
{
	Object *obj = getObject();
	RA3Pathfinder *pf = RA3Pathfinder::get();
	pf->ra3TakeG20NoProgress();
	pf->ra3TakeG20NoBest();
	const ObjectID wasMoving = pf->ra3LineMovingId();
	pf->ra3SetLineMoving( ra3AskedHeldUp() ? obj->getID() : INVALID_ID );	// (req+56: AI+400 > 0)
	RA3AsAsked asAsked( *this, FALSE );
	pf->setIgnoreObstacleID( getIgnoredObstacleID() );
	pf->ra3SetAllyCostMode( TRUE );
	pf->ra3SetWantPartial( TRUE );
	pf->ra3SetBestFactor( RA3Pathfinder::ra3Search23( GGC_LOGIC_ENV("GGC_RA3_APPROACH_COST_OLD") ) ? 0.05f : 0.0f );
	Path *found = pathServices->findPath( obj, m_ra3LocomotorSet, ra3PathFrom(), &m_requestedDestination );
	pf->ra3SetBestFactor( 0.0f );
	pf->ra3SetWantPartial( FALSE );
	pf->ra3SetAllyCostMode( FALSE );
	const Bool partial = pf->ra3TakePartial();
	const Bool cut = pf->ra3TakeHierCut( obj->getID() );
	pf->setIgnoreObstacleID( INVALID_ID );
	asAsked.end();
	pf->ra3SetLineMoving( wasMoving );
	if (found != nullptr && found->getFirstNode() == nullptr)
	{
		deleteInstance( found );
		found = nullptr;
	}
	ra3StampPath( FALSE );
	m_blockedFrames = 0;
	if (found == nullptr)
	{
		m_ra3Push.blockCount = 0;
		m_ra3Push.blockedMark = FALSE;
		return;
	}
	destroyPath();
	m_path = found;
	ra3NotePathRequest();
	m_ra3PathPartial = partial;
	m_ra3PathFromSearch = partial;
	m_ra3ExtendNow = partial && cut;
	m_ra3ExtendGoal = m_requestedDestination;
	// (70D310, E2: the locomotor's flag 0x40) whatever path was asked for, its end is the very place asked for if the locomotor is to be exact; before the
	// curve and the claim. GGC_RA3_APPROACH_EXACT_OLD=1: the end of the search's, as before
	const Bool exact = !Sage::tiberiumGame() && ra3PathRuleOn( GGC_LOGIC_ENV("GGC_RA3_APPROACH_EXACT_OLD") );
	if (m_ra3CurLocomotor != nullptr && m_ra3CurLocomotor->isUltraAccurate() && exact && !ra3ExactEndLate())
		m_path->updateLastNode( &m_requestedDestination );
	if (cut && RA3Pathfinder::ra3Ring1On())
	{
		m_ra3ExtendNow = TRUE;
		m_ra3PathFromSearch = TRUE;
		pf->ra3PushRing1( obj->getID() );
	}
	if (m_ra3CurLocomotor != nullptr)
		m_ra3CurLocomotor->ra3NewPath( obj, m_path );
	if (exact && ra3ExactEndLate())
		ra3ExactEnd();
	setLocomotorGoalPositionOnPath();
	if (ra3AsksRoom())
		pf->moveAllies( obj, m_path );
	if (!partial && m_path->getLastNode() != nullptr)
		pf->updateGoalOfOrder( obj, m_path->getLastNode()->getPosition(), m_path->getLastNode()->getLayer() );
}

//-------------------------------------------------------------------------------------------------
/** (70D440, E1) a path made by another (the aircraft's states); one through friends has them give way (70CD00), as any new path.
	GGC_RA3_SETPATH_OLD=1: not, as before */
void RA3AIUpdateInterface::friend_setPath( Path *path )
{
	destroyPath();
	m_path = path;
	if (m_path != nullptr && ra3AsksRoom() && !isOld( GGC_LOGIC_ENV("GGC_RA3_SETPATH_OLD") ))
		TheAI->pathfinder()->moveAllies( getObject(), m_path );
}

//-------------------------------------------------------------------------------------------------
enum { WAYPOINT_PATH_LIMIT = 1024 };

/** (70CDE0 -> 6A1B90, E1; 7F5250, UnitAICreatePathExactState) its path straight along the waypoints, each with its offset, the last on a
	cell; the first link of each only. Up on a bridge or down from it a node at its door, each node its layer (ra3WaypointPath); its corners
	are not rounded (6AD3A0 is not called for it, E2) nor is it straightened (6B1F50). GGC_RA3_WAYPOINT_LAYER_OLD=1: on the ground all the
	way, its corners rounded, as before */
void RA3AIUpdateInterface::setPathFromWaypoint( const Waypoint *way, const Coord2D *offset )
{
	if (ra3PathRuleOn( GGC_LOGIC_ENV("GGC_RA3_WAYPOINT_LAYER_OLD") ))
	{
		Path *made = RA3Pathfinder::get()->ra3WaypointPath( getObject(), way, *offset );
		destroyPath();
		m_path = made;
		m_waitingForPath = FALSE;
		TheAI->pathfinder()->setDebugPath( m_path );
		wakeUpNow();
		return;
	}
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
		{
			if (RA3Pathfinder::ra3WayPathSnapOn())
				RA3Pathfinder::get()->ra3SnapToCell( getObject(), &at );	// (691500)
			else
				TheAI->pathfinder()->snapPosition( getObject(), &at );
		}
		m_path->appendNode( &at, LAYER_GROUND );
		way = way->getLink( 0 );
	}
	m_waitingForPath = FALSE;
	TheAI->pathfinder()->setDebugPath( m_path );
	wakeUpNow();
}
