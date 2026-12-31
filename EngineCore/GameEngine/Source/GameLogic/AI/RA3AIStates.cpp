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

// FILE: RA3AIStates.cpp
// Desc: the moves of Red Alert 3 1.12's mode 0 machine (AIStateMachine, 816990: its civilians, civilian cars, time bombs and tech buildings), and of
//       the aircraft's own states built on them. The classes are SageAIStates.h's, which Command & Conquer 3's games run by SageAIStates.cpp;
//       each function here is 1.12's (its address beside it, E1), and theirs comes here by plainStates112. A state's +32 is its goal, +52 the
//       goal of the path it has (+64: it has one), +68 its sound, +72 the frame of that path, +76 whether its goal may be moved, +77 waiting for a
//       path, +79 / +44 turning at the end and to where

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/LogicSwitch.h"

#include "Common/AudioEventRTS.h"
#include "Common/ActionManager.h"
#include "Common/AudioHandleSpecialValues.h"
#include "Common/GameAudio.h"
#include "Common/Player.h"
#include "Common/RandomValue.h"
#include "Common/Team.h"
#include "Common/ThingTemplate.h"
#include "GameClient/Module/RA3SoundSelectorClientUpdate.h"
#include "GameLogic/AI.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3GroupOrders.h"
#include "GameLogic/RA3Locomotor.h"
#include "GameLogic/RA3Mover.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/RA3PushGame.h"
#include "GameClient/RA3DrawableExtension.h"
#include "GameLogic/RA3StateMachine.h"
#include "GameLogic/SageAIStates.h"
#include "GameLogic/SageFsm.h"
#include "GameLogic/TerrainLogic.h"

#include <float.h>
#include "GameLogic/Module/SlavedUpdate.h"
#include "Common/SageGame.h"

//-------------------------------------------------------------------------------------------------
Bool plainEnter112()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_PLAIN_ENTER_OLD");
	return plainStates112() && !( old != nullptr && old[0] == '1' );
}

Bool plainStates112()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_PLAIN_STATES_OLD");
	return sageAIStates112() && !(old != nullptr && old[0] == '1');
}

namespace
{
const Real CELL = 20.0f;		///< the pathfinder's

Bool hasStatus( const Object *obj, const char *name )
{
	const Int index = RA3WeaponStatuses::statusIndex( name );
	return index >= 0 && RA3WeaponStatuses::isOn( obj, index );
}

/// (the object's +132, bits 19 and 20) IMMOBILE, IMMOBILE_ALLOW_ROTATE
Bool mayNotMove( const Object *obj )
{
	return obj->testStatus( OBJECT_STATUS_IMMOBILE ) || hasStatus( obj, "IMMOBILE" ) || hasStatus( obj, "IMMOBILE_ALLOW_ROTATE" );
}

/// 70D500 (E1): how far the locomotor's goal is; 200 while it is to follow a path it does not have yet, 0 without a goal.
/// CSE_RA3_WAY_LEFT_OLD=1: 200 without a path, whatever its goal is
Real wayLeft( AIUpdateInterface *ai )
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_WAY_LEFT_OLD");
	const Bool byGoal = !(old != nullptr && old[0] == '1') && RA3AIUpdateInterface::rollsOnWaiting();
	return ai->getPath() != nullptr || byGoal ? ai->getLocomotorDistanceToGoal() : 200.0f;
}

/// 6DCFF0: the locomotor's speed (+56)
Real speedNow( const Object *obj, RA3AIUpdateInterface *ai )
{
	if (ai->getRA3Mover() != nullptr && RA3Mover::handles( obj, ai->getRA3CurLocomotor() ))
		return ai->getRA3Mover()->getLoco().speed;
	const PhysicsBehavior *physics = obj->getPhysics();
	if (physics == nullptr)
		return 0.0f;
	return ai->isDoingGroundMovement() ? physics->getForwardSpeed2D() : physics->getVelocityMagnitude();
}

/// 600A80: a number from lo to hi of the logic's; none is drawn when there is only one
Int pick( Int lo, Int hi )
{
	return lo >= hi ? lo : GameLogicRandomValue( lo, hi );
}

/// (81AF70, 81B0A0 and their updates) so many cells either way. 1.12 makes the product unsigned: one to the left or down is 4294967296 more, a goal far
/// off the map. No locomotor of its data has a WanderWidthFactor or a WanderAboutPointRadius
Real cellsEitherWay( Int most )
{
	return (Real)(UnsignedInt)( 20 * pick( -most, most ) );
}

/// (81AF70, 80C6B0, 81B300, 80C8F0) the locomotor's WanderWidthFactor (+224), at least 1 when there is any
Bool wanderOffset( AIUpdateInterface *ai, Coord2D &offset )
{
	const Real width = ai->hasCurLocomotor() ? ai->getCurLocomotorWanderWidthFactor() : 0.0f;
	if (width <= 0.0f)
		return FALSE;
	const Int cells = max( 1, (Int)( width + 0.5f ) );
	offset.x = cellsEitherWay( cells );
	offset.y = cellsEitherWay( cells );
	return TRUE;
}

/// (17, 18 and 41) one that CAN_BE_REPULSED looks for a repulsor in its sight each so many updates
Bool repulsorNear( Object *obj, Int &count, Int every )
{
	if (!obj->isKindOf( KINDOF_CAN_BE_REPULSED ) || --count >= 0)
		return FALSE;
	count = every;
	return TheAI->findClosestRepulsor( obj, obj->getVisionRange() ) != nullptr;
}

/// (83C8D0: +908, E1) one that has a master is none of its team's group. CSE_RA3_TEAM_MIDDLE_SLAVES_OLD=1: it is
static Bool hasMaster( const Object *member )
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_TEAM_MIDDLE_SLAVES_OLD");
	if (!RA3Pathfinder::ra3Rules4Game() || Sage::tiberiumGame() || (old != nullptr && old[0] == '1'))
		return FALSE;
	for (BehaviorModule **m = const_cast<Object *>(member)->getBehaviorModules(); *m; ++m)
		if (const SlavedUpdateInterface *slaved = (*m)->getSlavedUpdateInterface())
			return slaved->getSlaverID() != INVALID_ID;
	return FALSE;
}

/// 804A00: the middle of a team's units that can move and are not HELD, or, with none of those, of all that are not HELD
Bool middleOf( const Team *team, Coord3D &middle, Int &count )
{
	Coord3D others;
	Int moving = 0, still = 0;
	middle.zero();
	others.zero();
	count = 0;
	for (DLINK_ITERATOR<Object> it = team->iterate_TeamMemberList(); !it.done(); it.advance())
	{
		Object *member = it.cur();
		if (member->testStatus( OBJECT_STATUS_UNDER_CONSTRUCTION ) || hasMaster( member ))	// (83C8D0)
			continue;
		++count;
		if (member->isDisabledByType( DISABLED_HELD ))
			continue;
		others.add( *member->getPosition() );
		++still;
		if (member->isMobile() && member->getAI() != nullptr)
		{
			middle.add( *member->getPosition() );
			++moving;
		}
	}
	if (moving == 0)
	{
		middle = others;
		moving = still;
	}
	if (moving == 0)
		return FALSE;
	middle.scale( 1.0f / (Real)moving );
	return TRUE;
}

/// 805040: an offset turned to the way from a to b (as it is when they are at one place)
void turnTo( const Coord3D &a, const Coord3D &b, Coord2D &offset )
{
	Real x = b.x - a.x, y = b.y - a.y;
	const Real length2 = x * x + y * y;
	if (length2 <= 0.0001f)
		return;
	const Real k = 1.0f / sqrtf( length2 );
	x *= k;
	y *= k;
	const Coord2D from = offset;
	offset.x = from.x * x - from.y * y;
	offset.y = from.x * y + from.y * x;
}
}

//-------------------------------------------------------------------------------------------------
// AIInternalMoveToState (vtable C53BC0)
//-------------------------------------------------------------------------------------------------
/// 80D950: the unit's sound for a move's start (7FD8F0), a REALLYDAMAGED one's own if it has one, and the loop of the move;
/// CSE_RA3_MOVE_LOOP_OLD=1: the first ends with the move, the loop goes by the model's MOVING
void SageAIInternalMoveToState::startMoveSound112()
{
	const Object *obj = getMachineOwner();
	const Bool loops = RA3DrawableExtension::moveLoopOn();
	if (loops)
		RA3DrawableExtension::startMoveLoop( obj );
	const BodyModuleInterface *body = obj->getBodyModule();
	const AudioEventRTS *sound = nullptr;
	if (body != nullptr && body->getDamageState() > BODY_DAMAGED)
		sound = RA3SoundSelectorClientUpdate::find( obj, "SoundMoveStartDamaged" );
	if (sound == nullptr)
		sound = RA3SoundSelectorClientUpdate::find( obj, "SoundMoveStart" );
	if (sound == nullptr)
		return;
	AudioEventRTS event( *sound );
	event.setObjectID( obj->getID() );
	if (loops)
	{
		TheAudio->addAudioEvent( &event );
		return;
	}
	stopMoveSound112();
	m_ambientPlayingHandle = TheAudio->addAudioEvent( &event );
}

void SageAIInternalMoveToState::stopMoveSound112()
{
	if (RA3DrawableExtension::moveLoopOn())
		RA3DrawableExtension::stopMoveLoop( getMachineOwner() );
	if (m_ambientPlayingHandle >= AHSV_FirstHandle)
		TheAudio->removeAudioEvent( m_ambientPlayingHandle );
	m_ambientPlayingHandle = AHSV_Error;
}

/// (7F8FB0 at each place) the goal moved to where the unit may stand, if it may be moved: 690F20, else 6ACF10 when any place will do. FALSE: none
Bool SageAIInternalMoveToState::moveGoal112( Bool anyPlace )
{
	Object *obj = getMachineOwner();
	RA3Pathfinder *pathfinder = RA3Pathfinder::get();
	if (pathfinder->adjustGoalNearestRA3( obj, obj->getAI()->getPathfindLocoProps(), &m_goalPosition ))
		return TRUE;
	if (anyPlace)
		pathfinder->adjustGoalRA3v23( obj, &m_goalPosition );
	return anyPlace;
}

/// 817C90 (75D650, out of its cover: Red Alert 3's data has none)
StateReturnType SageAIInternalMoveToState::enter112()
{
	stopMoveSound112();
	Object *obj = getMachineOwner();
	RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( obj );
	m_waitingForPath = ai->isWaitingForPath();
	if (mayNotMove( obj ))
		return STATE_FAILURE;
	const Real left = SageFsm::restOf112() ? ai->getLocomotorDistanceToGoal() : wayLeft( ai );		// (70D500 as it stands: none without a goal)
	RA3Locomotor *loco = ai->getRA3CurLocomotor();
	if (loco != nullptr)
	{
		loco->startMove();
		RA3Mover::ra3StartMove( obj );
		const Bool backwards = hasStatus( obj, "NEXT_MOVE_IS_REVERSE" );
		if (backwards)
			RA3WeaponStatuses::set( obj, "NEXT_MOVE_IS_REVERSE", FALSE );
		ai->setRA3ReverseMove( backwards );
	}
	m_tryOneMoreRepath = true;
	ai->friend_startingMove();
	if (getAdjustsDestination())
	{
		moveGoal112( TRUE );
		TheAI->pathfinder()->updateGoal( obj, &m_goalPosition, TheTerrainLogic->getLayerForDestination( &m_goalPosition ) );
	}

	const Coord3D *at = obj->getPosition();
	const Real dx = at->x - m_goalPosition.x, dy = at->y - m_goalPosition.y, dz = at->z - m_goalPosition.z;
	const Bool goes = dz * dz + dy * dy + dx * dx > 25.0f;
	if (goes)
	{
		if (loco != nullptr && speedNow( obj, ai ) > RA3Push::arrivalSpeed( obj ) * 0.25f && (m_waitingForPath || left > loco->getCloseEnoughDist()))
			obj->setModelConditionState( RA3Pathfinder::get()->ra3OnCliff( obj ) ? MODELCONDITION_CLIMBING : MODELCONDITION_MOVING );
		else if (obj->isKindOf( KINDOF_DOZER ) && obj->isKindOf( KINDOF_HARVESTER ))
			obj->setModelConditionState( MODELCONDITION_MOVING );
	}
	if (!computePath())
	{
		ai->friend_endingMove();
		return STATE_FAILURE;
	}
	if (ai->getPath() != nullptr || (m_waitingForPath && RA3AIUpdateInterface::rollsOnWaiting()))
		ai->setLocomotorGoalPositionOnPath();
	ai->setPathExtraDistance( 0.0f );
	ai->setDesiredSpeed( FAST_AS_POSSIBLE );
	if (goes)
		startMoveSound112();
	return STATE_CONTINUE;
}

/// 7F0460
Bool SageAIInternalMoveToState::computePath112()
{
	AIUpdateInterface *ai = getMachineOwner()->getAI();
	ai->requestPath( &m_goalPosition, getAdjustsDestination() );
	m_waitingForPath = ai->isWaitingForPath();
	if (!m_waitingForPath)
	{
		m_pathTimestamp = TheGameLogic->getFrame();
		m_pathGoalPosition = m_goalPosition;
		m_hasPathGoal = TRUE;
	}
	ai->friend_startingMove();
	return true;
}

/// 8084B0
StateReturnType SageAIInternalMoveToState::update112()
{
	Object *obj = getMachineOwner();
	RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( obj );
	if (m_turning)
	{
		Real left = m_turnAngle - obj->getOrientation();
		while (left > PI)
			left -= 2.0f * PI;
		while (left <= -PI)
			left += 2.0f * PI;
		if (fabs( left ) >= PI / 10.0f)
		{
			ai->setLocomotorGoalOrientation( m_turnAngle );
			return STATE_CONTINUE;
		}
		obj->setOrientation( m_turnAngle );
		return STATE_SUCCESS;
	}
	if (mayNotMove( obj ))
		return STATE_FAILURE;

	const UnsignedInt now = TheGameLogic->getFrame();
	Path *path = ai->getPath();
	if (m_waitingForPath)
	{
		m_pathTimestamp = now;
		if (ai->isWaitingForPath())
			return STATE_CONTINUE;
		if (path == nullptr)
			return STATE_FAILURE;
		m_pathGoalPosition = m_goalPosition;
		m_waitingForPath = false;
		m_hasPathGoal = TRUE;
		if (getAdjustsDestination())
			TheAI->pathfinder()->updateGoal( obj, path->getLastNode()->getPosition(), path->getLastNode()->getLayer() );
		else
			TheAI->pathfinder()->removeGoal( obj );
		if (!ai->getRetryPath())
			m_tryOneMoreRepath = false;
	}

	Bool again = path == nullptr;
	RA3Locomotor *loco = ai->getRA3CurLocomotor();
	if (loco != nullptr && path != nullptr && ai->getRA3Mover() != nullptr)
	{
		// (the path's +33, once: +34) braking has to begin now, and it is past the path's first point: asked for again from a stand
		RA3MoverPath &way = ai->getRA3Mover()->getPath();
		if (way.specialEnd() && !way.specialEndRepathed() && way.cursor() >= 0 && loco->ra3BrakePerStep( obj ) >= speedNow( obj, ai ) && way.cursor() != way.head())
		{
			again = TRUE;
			if (ai->getRA3Mover()->getLoco().speed > 0.0f)
				ai->getRA3Mover()->getLoco().speed = 0.0f;
			way.setSpecialEndRepathed( true );
		}
	}
	if (ai->canComputeQuickPath() && obj->isKindOf( KINDOF_PROJECTILE ))	// (6D92F0: through the air alone)
	{
		m_pathTimestamp = 0;
		again = TRUE;
	}
	if (path != nullptr)
		ai->setLocomotorGoalPositionOnPath();

	// the looks: none of a move once it is there; while it is blocked, as they are
	if (loco != nullptr && wayLeft( ai ) < loco->getCloseEnoughDist())
		obj->clearModelConditionState( MODELCONDITION_MOVING );
	else if (ai->getNumFramesBlocked() <= 0)
	{
		if (loco != nullptr && !loco->getLocomotorTemplate()->getRA3ScalesWalls())
		{
			obj->clearModelConditionState( MODELCONDITION_CLIMBING );
			obj->clearModelConditionState( MODELCONDITION_RAPPELLING );
		}
		if (loco != nullptr && RA3Push::arrivalSpeed( obj ) == 0.0f)
			obj->clearModelConditionState( MODELCONDITION_MOVING );
		else
			obj->setModelConditionState( MODELCONDITION_MOVING );
	}

	// its goal has moved by more than a tenth of the way to it (7F8960), looked at a second after the last path; ten in 69 AIMoveForBoarding, and then
	// only from more than 200 away
	const Bool boarding = ai->getCurrentStateID() == (StateID)( RA3States::RA3_ONLY_BASE + 69 );
	const UnsignedInt wait = boarding ? 10 * LOGICFRAMES_PER_SECOND : LOGICFRAMES_PER_SECOND;
	if (!again && now - m_pathTimestamp > wait)
	{
		const Real mx = m_goalPosition.x - m_pathGoalPosition.x, my = m_goalPosition.y - m_pathGoalPosition.y;
		const Real ox = m_goalPosition.x - obj->getPosition()->x, oy = m_goalPosition.y - obj->getPosition()->y;
		again = !m_hasPathGoal || mx * mx + my * my > ( ox * ox + oy * oy ) * 0.01f;
	}
	if (again && boarding)
	{
		Coord3D off = *obj->getPosition();
		off.sub( m_goalPosition );
		again = off.length() > 200.0f;
	}
	if (again)
	{
		if (!computePath())
			return STATE_FAILURE;
		if (ai->getPath() != nullptr || (m_waitingForPath && RA3AIUpdateInterface::rollsOnWaiting()))
			ai->setLocomotorGoalPositionOnPath();
	}
	return arrival112();
}

/// 7F8FF0
StateReturnType SageAIInternalMoveToState::arrival112()
{
	Object *obj = getMachineOwner();
	RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( obj );
	const RA3Locomotor *loco = ai->getRA3CurLocomotor();
	if (loco == nullptr)
		return STATE_CONTINUE;
	const Real left = wayLeft( ai );
	const Real speed = speedNow( obj, ai );
	const Bool slidesIn = ai->getPathExtraDistance() > speed && speed + speed > left;
	if (!slidesIn && loco->getCloseEnoughDist() <= left)
		return STATE_CONTINUE;
	Path *path = ai->getPath();
	if (path != nullptr && ai->isDoingGroundMovement())
	{
		const Coord3D *end = path->getLastNode() != nullptr ? path->getLastNode()->getPosition() : &m_goalPosition;
		const Real dx = obj->getPosition()->x - end->x, dy = obj->getPosition()->y - end->y;
		if (sqrtf( dy * dy + dx * dx ) > 80.0f)
			return STATE_CONTINUE;
	}
	if (ai->ra3PathPartial())
		ai->ra3DropExtend();		// (our path is made in pieces)
	if (getAdjustsDestination())
		ai->setLocomotorGoalNone();
	if (SageFsm::restOf112())
		ai->friend_forgetPathTime();		// (AI+380, whether it may move the locomotor's goal or not) the next way is not asked for too soon
	Real facing;
	if (ai->getRA3FinalFacing( &facing ))		// (the machine's +84)
	{
		m_turnAngle = facing;
		m_turning = TRUE;
		ai->setLocomotorGoalOrientation( facing );
		return STATE_CONTINUE;
	}
	return STATE_SUCCESS;
}

/// 808370
void SageAIInternalMoveToState::exit112()
{
	Object *obj = getMachineOwner();
	if (!hasStatus( obj, "RUNNING_DOWN_FROM_BEHIND" ))
		obj->clearModelConditionState( MODELCONDITION_MOVING );
	obj->clearModelConditionState( MODELCONDITION_BACKING_UP );
	obj->clearModelConditionState( MODELCONDITION_CLIMBING );
	obj->clearModelConditionState( MODELCONDITION_RAPPELLING );
	stopMoveSound112();
	if (RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( obj ))
	{
		ai->friend_endingMove();
		ai->ra3SetMoveEndKeep( TRUE );		// (no path is dropped here)
		if (m_turning)
		{
			if (ai->isLocomotorGoalAngle())
				ai->setLocomotorGoalNone();
			ai->clearRA3FinalFacing();
		}
		ai->setRA3ReverseMove( FALSE );
	}
	m_turning = FALSE;
}

//-------------------------------------------------------------------------------------------------
// 1 AIMoveToState (vtable C55A10)
//-------------------------------------------------------------------------------------------------
/// 817EC0: to the goal object, right up to it when it is what the AI ignores as an obstacle (+384, +388); a projectile to its middle, and as much again
/// above when that is above it
StateReturnType SageAIMoveToState::enterMove112()
{
	setAdjustsDestination( true );
	Object *obj = getMachineOwner();
	const Object *goal = getMachineGoalObject();
	const AIUpdateInterface *ai = obj->getAI();
	if (goal != nullptr && ai != nullptr && goal->getID() == ai->getIgnoredObstacleID())
		setAdjustsDestination( false );
	if (goal == nullptr)
		m_goalPosition = *SageStateKernel::point( *getMachine() );
	else
	{
		m_goalPosition = *goal->getPosition();
		if (obj->isKindOf( KINDOF_PROJECTILE ))
		{
			const Real half = goal->getGeometryInfo().getMaxHeightAbovePosition() * 0.5f;
			m_goalPosition.z += half;
			if (m_goalPosition.z > goal->getPosition()->z)
				m_goalPosition.z += half;
		}
	}
	return enter112();
}

/// 8089F0: its goal object's place each frame. A projectile's goal: as far above it again as it is above the projectile; and ahead of an object that is not
/// IMMOBILE, half the way it goes until the projectile (at 5 a frame at least) is there
StateReturnType SageAIMoveToState::updateMove112()
{
	Object *obj = getMachineOwner();
	const Object *goal = getMachineGoalObject();
	const Bool projectile = obj->isKindOf( KINDOF_PROJECTILE );
	if (goal != nullptr)
		m_goalPosition = *goal->getPosition();
	else if (projectile)
		m_goalPosition = *SageStateKernel::point( *getMachine() );
	if (projectile)
	{
		if (goal != nullptr)
			m_goalPosition.z += goal->getGeometryInfo().getMaxHeightAbovePosition() * 0.5f;
		const Real above = m_goalPosition.z - obj->getPosition()->z;
		if (above > 0.0f)
			m_goalPosition.z += above;
	}
	if (projectile && goal != nullptr && !goal->isKindOf( KINDOF_IMMOBILE ))
	{
		Coord3D off = m_goalPosition;
		off.sub( *obj->getPosition() );
		RA3AIUpdateInterface *mine = RA3AIUpdateInterface::of( obj );
		RA3AIUpdateInterface *its = RA3AIUpdateInterface::of( const_cast<Object *>( goal ) );
		const Real fast = max( mine->getRA3CurLocomotor() != nullptr ? speedNow( obj, mine ) : 0.0f, 5.0f );
		const Real itsSpeed = its != nullptr && its->getRA3CurLocomotor() != nullptr ? max( speedNow( goal, its ), 0.0f ) : 0.0f;
		const Real ahead = itsSpeed * ( off.length() * 0.5f / fast );
		Coord3D way;
		goal->getUnitDirectionVector3D( way );
		way.scale( ahead );
		m_goalPosition.add( way );
	}
	return update112();
}

/// 8089B0
void SageAIMoveToState::exitMove112()
{
	exit112();
	if (AIUpdateInterface *ai = getMachineOwner()->getAI())
		ai->destroyPath();		// (70D440, no path)
}

//-------------------------------------------------------------------------------------------------
// 26 AIMoveOutOfTheWayState (vtable C55AE0)
//-------------------------------------------------------------------------------------------------
/// 818070
StateReturnType SageAIMoveOutOfTheWayState::enterAside112()
{
	setAdjustsDestination( true );
	getMachineOwner()->setModelConditionState( MODELCONDITION_MOVING_OUT_OF_THE_WAY );
	Path *path = getMachineOwner()->getAI()->getPath();
	if (path == nullptr)
		return STATE_FAILURE;
	m_goalPosition = *path->getLastNode()->getPosition();
	return enter112();
}

/// 808CE0
void SageAIMoveOutOfTheWayState::exitAside112()
{
	exit112();
	if (AIUpdateInterface *ai = getMachineOwner()->getAI())
	{
		ai->destroyPath();		// (Path_drop336)
		ai->setCanPathThroughUnits( FALSE );
		ai->clearMoveOutOfWay();
	}
	getMachineOwner()->clearModelConditionState( MODELCONDITION_MOVING_OUT_OF_THE_WAY );
}

//-------------------------------------------------------------------------------------------------
// 27 AIMoveAndTightenState (vtable C55B50), 40 AIMoveAwayFromRepulsorsState (vtable C55C30)
//-------------------------------------------------------------------------------------------------
/// 8180F0 (7A9650: a path close to the point)
StateReturnType SageAIMoveAndTightenState::enterTighten112()
{
	setAdjustsDestination( false );
	m_okToRepathTimes = 1;
	m_checkForPath = true;
	TheAI->pathfinder()->removeGoal( getMachineOwner() );
	m_goalPosition = *SageStateKernel::point( *getMachine() );
	getMachineOwner()->getAI()->requestApproachPath( &m_goalPosition );
	return enter112();
}

/// 808D60
StateReturnType SageAIMoveAndTightenState::updateTighten112()
{
	const AIUpdateInterface *ai = getMachineOwner()->getAI();
	if (m_checkForPath && ai->getPath() != nullptr && !ai->isWaitingForPath())
	{
		setAdjustsDestination( true );
		m_checkForPath = false;
	}
	return update112();
}

/// 8181E0 (7A96B0: a path away from it)
StateReturnType SageAIMoveAwayFromRepulsorsState::enterAway112()
{
	setAdjustsDestination( false );
	Object *obj = getMachineOwner();
	const Object *repulsor = TheAI->findClosestRepulsor( obj, obj->getVisionRange() );
	AIUpdateInterface *ai = obj->getAI();
	if (repulsor == nullptr || ai == nullptr)
		return STATE_FAILURE;
	ai->chooseLocomotorSet( LOCOMOTORSET_PANIC );
	obj->setModelConditionState( MODELCONDITION_PANICKING );
	m_okToRepathTimes = 1;
	m_checkForPath = true;
	TheAI->pathfinder()->removeGoal( obj );
	ai->requestSafePath( repulsor->getID() );
	return enter112();
}

/// 808E00
StateReturnType SageAIMoveAwayFromRepulsorsState::updateAway112()
{
	AIUpdateInterface *ai = getMachineOwner()->getAI();
	if (m_checkForPath && ai->getPath() != nullptr && !ai->isWaitingForPath())
	{
		m_goalPosition = *ai->getPath()->getLastNode()->getPosition();
		setAdjustsDestination( false );
		m_checkForPath = false;
	}
	return update112();
}

/// 808E50
void SageAIMoveAwayFromRepulsorsState::exitAway112()
{
	exit112();
	getMachineOwner()->clearModelConditionState( MODELCONDITION_PANICKING );
}

//-------------------------------------------------------------------------------------------------
// 19 AIMoveAwayPanicState (vtable C55BC0), 20 AIFearState (vtable C55CA8)
//-------------------------------------------------------------------------------------------------
/// 818160
StateReturnType SageAIMoveAwayPanicState::onEnter()
{
	setAdjustsDestination( false );
	Object *obj = getMachineOwner();
	const Object *from = getMachineGoalObject();
	AIUpdateInterface *ai = obj->getAI();
	if (from == nullptr || ai == nullptr)
		return STATE_FAILURE;
	ai->chooseLocomotorSet( LOCOMOTORSET_PANIC );
	obj->setModelConditionState( MODELCONDITION_PANICKING );
	m_okToRepathTimes = 1;
	m_checkForPath = true;
	TheAI->pathfinder()->removeGoal( obj );
	ai->requestSafePath( from->getID() );
	return enter112();
}

/// 808DA0
void SageAIMoveAwayPanicState::onExit( StateExitType status )
{
	exitAway112();
	if (AIUpdateInterface *ai = getMachineOwner()->getAI())
		ai->chooseLocomotorSet( LOCOMOTORSET_NORMAL );
}

/// 834C30: not from one that it stands high above
StateReturnType SageAIFearState::onEnter()
{
	setAdjustsDestination( false );
	Object *obj = getMachineOwner();
	const Object *from = getMachineGoalObject();
	AIUpdateInterface *ai = obj->getAI();
	if (from == nullptr || ai == nullptr)
		return STATE_FAILURE;
	Coord3D to = *obj->getPosition(), way = to;
	way.sub( *from->getPosition() );
	if (way.z > from->getGeometryInfo().getMaxHeightAbovePosition())
		return STATE_FAILURE;
	ai->chooseLocomotorSet( LOCOMOTORSET_PANIC );
	obj->setModelConditionState( MODELCONDITION_EMOTION_AFRAID );
	m_okToRepathTimes = 1;
	m_checkForPath = true;
	m_stands = FALSE;
	TheAI->pathfinder()->removeGoal( obj );
	way.normalize();
	way.scale( CELL );
	to.add( way );
	ai->requestPath( &to, FALSE );
	return enter112();
}

/** 808EA0. There (or it cannot get there) it stands till a time between MinCowerTime and MaxCowerTime has gone: Red Alert 3's data have neither, both are 0,
	so till the next frame */
StateReturnType SageAIFearState::update()
{
	Object *obj = getMachineOwner();
	AIUpdateInterface *ai = obj->getAI();
	if (ai == nullptr)
		return STATE_FAILURE;
	if (!m_stands)
	{
		if (updateAway112() == STATE_CONTINUE)
			return STATE_CONTINUE;
		m_stands = TRUE;
		ai->setLocomotorGoalNone();
		ai->friend_endingMove();		// (6D9320)
		m_until = TheGameLogic->getFrame();
		return STATE_CONTINUE;
	}
	const Object *from = getMachineGoalObject();
	if (from == nullptr || from->isEffectivelyDead() || TheGameLogic->getFrame() > m_until)
		return STATE_SUCCESS;
	ai->setLocomotorGoalNone();
	obj->clearModelConditionState( MODELCONDITION_MOVING );
	obj->setOrientation( DETMATH_atan2f( from->getPosition()->y - obj->getPosition()->y, from->getPosition()->x - obj->getPosition()->x ) );
	return STATE_CONTINUE;
}

/// 809020
void SageAIFearState::onExit( StateExitType status )
{
	exit112();
	getMachineOwner()->clearModelConditionState( MODELCONDITION_EMOTION_AFRAID );
	if (AIUpdateInterface *ai = getMachineOwner()->getAI())
		ai->chooseLocomotorSet( LOCOMOTORSET_NORMAL );
}

void SageAIFearState::xfer( Xfer *xfer )
{
	XferVersion version = 1;
	xfer->xferVersion( &version, 1 );
	SageAIMoveAwayFromRepulsorsState::xfer( xfer );
	xfer->xferBool( &m_stands );
	xfer->xferUnsignedInt( &m_until );
}

//-------------------------------------------------------------------------------------------------
// 2 and 3 AIFollowWaypointPathState (vtable C563A0)
//-------------------------------------------------------------------------------------------------
/// 7F0A40: one of its links at random (none past the eighth); the machine's point where it is now
const Waypoint *SageAIFollowWaypointPathState::nextWaypoint112()
{
	const Int which = pick( 0, m_currentWaypoint->getNumLinks() - 1 );
	const Waypoint *next = which < 0 || which > 7 ? nullptr : m_currentWaypoint->getLink( which );
	m_priorWaypoint = m_currentWaypoint;
	getMachine()->setGoalPosition( m_currentWaypoint->getLocation() );
	return next;
}

/// 7FB340: 2 and the way along the first link of each of the next five
Real SageAIFollowWaypointPathState::wayOn112() const
{
	Real way = 2.0f;
	const Waypoint *at = m_currentWaypoint;
	for (Int i = 0; i < 5 && at != nullptr && at->getNumLinks() > 0; ++i)
	{
		const Waypoint *next = at->getLink( 0 );
		const Real dx = next->getLocation()->x - at->getLocation()->x, dy = next->getLocation()->y - at->getLocation()->y;
		way += sqrtf( dx * dx + dy * dy );
		at = next;
	}
	return way;
}

/// 80C280: the waypoint and the offset (turned to the way there for a unit in a formation: from the waypoint before, else to the next in the map's list, else as
/// going east), on the ground; one off the map is not moved, the locomotor may go there, and it is put at the path's end
void SageAIFollowWaypointPathState::goalAtWaypoint112()
{
	if (m_currentWaypoint == nullptr)
		return;
	Object *obj = getMachineOwner();
	AIUpdateInterface *ai = obj->getAI();
	const Coord3D at = *m_currentWaypoint->getLocation();
	m_goalLayer = LAYER_GROUND;
	ai->setPathExtraDistance( wayOn112() );
	const Bool last = m_currentWaypoint->getNumLinks() <= 0;
	setAdjustsDestination( last );
	if (last && obj->isKindOf( KINDOF_PROJECTILE ))
		ai->setCurLocomotorUsePreciseZPos( true );
	Coord2D offset = m_groupOffset;
	if (obj->getFormationID() != NO_FORMATION_ID)
	{
		Coord3D from = at, to = at;
		if (m_priorWaypoint != nullptr)
			from = *m_priorWaypoint->getLocation();
		else if (m_currentWaypoint->getNext() != nullptr)
			to = *m_currentWaypoint->getNext()->getLocation();
		else
			from.x -= 1.0f;
		turnTo( from, to, offset );
	}
	m_goalPosition = at;
	m_goalPosition.x += offset.x;
	m_goalPosition.y += offset.y;
	m_goalPosition.z = TheTerrainLogic->getGroundHeight( m_goalPosition.x, m_goalPosition.y );
	Region3D map;
	TheTerrainLogic->getMaximumPathfindExtent( &map );
	if (m_goalPosition.x <= map.lo.x || map.hi.x <= m_goalPosition.x || m_goalPosition.y <= map.lo.y || map.hi.y <= m_goalPosition.y)
	{
		setAdjustsDestination( false );
		ai->setCurLocomotorAllowInvalidPosition( true );
		m_appendGoalPosition = true;
	}
}

/// (823F20, twice) to the waypoint it has now: its goal, a path there, the goal claimed. FALSE: a unit on the ground finds no place at it
Bool SageAIFollowWaypointPathState::goToWaypoint112()
{
	Object *obj = getMachineOwner();
	AIUpdateInterface *ai = obj->getAI();
	goalAtWaypoint112();
	if (getAdjustsDestination() && ai->isDoingGroundMovement() && !moveGoal112( FALSE ))
		return FALSE;
	ai->friend_startingMove();
	computePath();
	if (getAdjustsDestination())
		TheAI->pathfinder()->updateGoal( obj, &m_goalPosition, m_goalLayer );
	return TRUE;
}

/// 81AB30. As a team: its place in its formation, or as far from its group's middle as it is now, no more than 300; and the group's speed
StateReturnType SageAIFollowWaypointPathState::enterWay112()
{
	Object *obj = getMachineOwner();
	AIUpdateInterface *ai = obj->getAI();
	m_appendGoalPosition = false;
	m_priorWaypoint = nullptr;
	m_currentWaypoint = static_cast<AIStateMachine *>( getMachine() )->getGoalWaypoint();
	if (m_currentWaypoint == nullptr && !m_moveAsGroup)
		return STATE_FAILURE;
	if (m_currentWaypoint != nullptr)
		getMachine()->setGoalPosition( m_currentWaypoint->getLocation() );
	m_groupOffset.x = m_groupOffset.y = 0.0f;
	m_framesSleeping = 0;
	Real speed = FAST_AS_POSSIBLE;
	if (m_moveAsGroup && m_currentWaypoint != nullptr)
	{
		obj->getTeam()->setCurrentWaypoint( m_currentWaypoint );
		if (obj->getFormationID() != NO_FORMATION_ID)
			obj->getFormationOffset( &m_groupOffset );
		else if (RA3GroupOrders::withoutGroups())
		{
			// (as they stood when they were told to go; the slowest one's speed is the group's)
			RA3GroupOrders::teamPlaceOf( obj, m_groupOffset );
			const Real away = m_groupOffset.length();
			if (away > 300.0f && RA3GroupOrders::teamPlacesOn())
			{
				m_groupOffset.x *= 300.0f / away;
				m_groupOffset.y *= 300.0f / away;
			}
			speed = RA3GroupOrders::teamSpeedOf( obj );
		}
		else if (AIGroup *group = ai->getGroup())
		{
			Coord3D middle;
			speed = group->getSpeed();
			group->getCenter( &middle );
			m_groupOffset.x = obj->getPosition()->x - middle.x;
			m_groupOffset.y = obj->getPosition()->y - middle.y;
			const Real length = m_groupOffset.length();
			if (length > 300.0f)
			{
				m_groupOffset.x *= 300.0f / length;
				m_groupOffset.y *= 300.0f / length;
			}
		}
	}
	if (m_currentWaypoint == nullptr)
		m_currentWaypoint = obj->getTeam()->getCurrentWaypoint();
	if (m_currentWaypoint == nullptr)
		return STATE_FAILURE;		// (1.12 reads past it: a team without a waypoint is not sent)
	goalAtWaypoint112();
	const StateReturnType entered = enter112();
	ai->setDesiredSpeed( speed );
	ai->setPathExtraDistance( wayOn112() );
	if (m_currentWaypoint->getNumLinks() > 0)
	{
		setAdjustsDestination( false );
		return entered;
	}
	setAdjustsDestination( ai->isDoingGroundMovement() );
	if (getAdjustsDestination())
	{
		if (!moveGoal112( FALSE ))
			return STATE_FAILURE;
		TheAI->pathfinder()->updateGoal( obj, &m_goalPosition, m_goalLayer );
	}
	if (obj->isKindOf( KINDOF_PROJECTILE ))
		ai->setCurLocomotorUsePreciseZPos( true );
	return entered;
}

/// 823F20. A skirmish AI's team is there when its middle is within its number times SkirmishGroupFudgeDistance of the goal
StateReturnType SageAIFollowWaypointPathState::updateWay112()
{
	if (m_framesSleeping > 0)
	{
		--m_framesSleeping;
		return STATE_CONTINUE;
	}
	Object *obj = getMachineOwner();
	AIUpdateInterface *ai = obj->getAI();
	getMachine()->setGoalPosition( m_currentWaypoint->getLocation() );
	if (m_appendGoalPosition && !ai->isWaitingForPath() && ai->getPath() != nullptr)
	{
		ai->getPath()->appendNode( &m_goalPosition, LAYER_GROUND );
		m_appendGoalPosition = false;
	}
	if (m_moveAsGroup && m_currentWaypoint != obj->getTeam()->getCurrentWaypoint())
	{
		m_priorWaypoint = m_currentWaypoint;
		m_currentWaypoint = obj->getTeam()->getCurrentWaypoint();
		if (m_currentWaypoint == nullptr)
			return STATE_SUCCESS;
		if (!goToWaypoint112())
			return STATE_FAILURE;
	}
	Bool there = update112() != STATE_CONTINUE;
	if (m_moveAsGroup && obj->getControllingPlayer()->isSkirmishAIPlayer())
	{
		Coord3D middle;
		Int count = 0;
		if (middleOf( obj->getTeam(), middle, count ))
		{
			const Real dx = middle.x - m_goalPosition.x, dy = middle.y - m_goalPosition.y;
			if ((Real)count * TheAI->getAiData()->m_skirmishGroupFudgeValue >= sqrtf( dy * dy + dx * dx ))
				there = TRUE;
		}
	}
	if (!there)
		return STATE_CONTINUE;
	m_currentWaypoint = nextWaypoint112();
	if (m_priorWaypoint != nullptr)
		ai->setPriorWaypointID( m_priorWaypoint->getID() );
	if (m_currentWaypoint == nullptr)
	{
		ai->setCompletedWaypoint( m_priorWaypoint );		// (70D230)
		return STATE_SUCCESS;
	}
	ai->setCurrentWaypointID( m_currentWaypoint->getID() );
	if (m_moveAsGroup)
		obj->getTeam()->setCurrentWaypoint( m_currentWaypoint );
	return goToWaypoint112() ? STATE_CONTINUE : STATE_FAILURE;
}

/// 80C4A0
void SageAIFollowWaypointPathState::exitWay112()
{
	exit112();
	if (AIUpdateInterface *ai = getMachineOwner()->getAI())
		ai->setCurLocomotorUsePreciseZPos( false );
}

//-------------------------------------------------------------------------------------------------
// 4 and 5 AIFollowWaypointPathExactState (vtable C56410)
//-------------------------------------------------------------------------------------------------
/// 81ADD0: the path is the waypoints themselves (70CDE0); the state's goal is its last point
StateReturnType SageAIFollowWaypointPathExactState::enterExact112()
{
	const Waypoint *way = static_cast<AIStateMachine *>( getMachine() )->getGoalWaypoint();
	Object *obj = getMachineOwner();
	AIUpdateInterface *ai = obj->getAI();
	if (way == nullptr || !ai->hasCurLocomotor())
		return STATE_FAILURE;
	getMachine()->setGoalPosition( way->getLocation() );
	Coord2D offset;
	offset.x = offset.y = 0.0f;
	Real speed = FAST_AS_POSSIBLE;
	if (m_moveAsGroup && RA3GroupOrders::withoutGroups())
	{
		RA3GroupOrders::teamPlaceOf( obj, offset );
		speed = RA3GroupOrders::teamSpeedOf( obj );
	}
	else if (AIGroup *group = m_moveAsGroup ? ai->getGroup() : nullptr)
	{
		Coord3D middle;
		speed = group->getSpeed();
		group->getCenter( &middle );
		offset.x = obj->getPosition()->x - middle.x;
		offset.y = obj->getPosition()->y - middle.y;
	}
	ai->setCanPathThroughUnits( TRUE );
	setAdjustsDestination( false );
	m_goalPosition = *way->getLocation();
	const StateReturnType entered = enter112();
	ai->setPathFromWaypoint( way, &offset );
	if (ai->getPath() != nullptr && ai->getPath()->getLastNode() != nullptr)
		m_goalPosition = *ai->getPath()->getLastNode()->getPosition();
	m_lastWaypoint = way;
	ai->setCurLocomotorAllowInvalidPosition( true );
	ai->setDesiredSpeed( speed );
	return entered;
}

/// 80C570
StateReturnType SageAIFollowWaypointPathExactState::updateExact112()
{
	if (AIUpdateInterface *ai = getMachineOwner()->getAI())
		ai->setCanPathThroughUnits( TRUE );
	return update112();
}

/// 80C520: nothing of its own without a locomotor
void SageAIFollowWaypointPathExactState::exitExact112()
{
	exit112();
	AIUpdateInterface *ai = getMachineOwner()->getAI();
	if (ai == nullptr || !ai->hasCurLocomotor())
		return;
	ai->setCompletedWaypoint( m_lastWaypoint );
	ai->setCanPathThroughUnits( FALSE );
	ai->setCurLocomotorAllowInvalidPosition( false );
}

//-------------------------------------------------------------------------------------------------
// 17 AIWanderState (vtable C58B60), 18 AIPanicState (vtable C58BC8), 41 AIWanderInPlaceState (vtable C56488)
//-------------------------------------------------------------------------------------------------
/// 81AF70
StateReturnType SageAIWanderState::enterWander112()
{
	m_currentWaypoint = static_cast<AIStateMachine *>( getMachine() )->getGoalWaypoint();
	Object *obj = getMachineOwner();
	AIUpdateInterface *ai = obj->getAI();
	m_priorWaypoint = nullptr;
	if (m_currentWaypoint == nullptr || ai == nullptr)
		return STATE_FAILURE;
	m_groupOffset.x = m_groupOffset.y = 0.0f;
	wanderOffset( ai, m_groupOffset );
	m_timer = 0;
	m_waitFrames = ( obj->getID() & 7 ) + 10;
	goalAtWaypoint112();
	const StateReturnType entered = enter112();
	ai->setPathExtraDistance( wayOn112() );
	return entered;
}

/// 80C6B0
StateReturnType SageAIWanderState::updateWander112()
{
	Object *obj = getMachineOwner();
	AIUpdateInterface *ai = obj->getAI();
	obj->setModelConditionState( MODELCONDITION_WANDER );
	const StateReturnType moved = update112();
	if (repulsorNear( obj, m_timer, m_waitFrames ))
		return STATE_FAILURE;
	if (moved == STATE_CONTINUE)
		return STATE_CONTINUE;
	m_currentWaypoint = nextWaypoint112();
	if (m_currentWaypoint == nullptr)
	{
		ai->setCompletedWaypoint( m_priorWaypoint );
		return STATE_SUCCESS;
	}
	wanderOffset( ai, m_groupOffset );
	goalAtWaypoint112();
	computePath();
	return STATE_CONTINUE;
}

/// 80C830
void SageAIWanderState::exitWander112()
{
	exitWay112();
	getMachineOwner()->clearModelConditionState( MODELCONDITION_WANDER );
	if (AIUpdateInterface *ai = getMachineOwner()->getAI())
		ai->chooseLocomotorSet( LOCOMOTORSET_NORMAL );
}

/// 81B300 (the waypoint before and the offset are not set anew)
StateReturnType SageAIPanicState::enterPanic112()
{
	m_currentWaypoint = static_cast<AIStateMachine *>( getMachine() )->getGoalWaypoint();
	Object *obj = getMachineOwner();
	AIUpdateInterface *ai = obj->getAI();
	if (m_currentWaypoint == nullptr)
		return STATE_FAILURE;
	wanderOffset( ai, m_groupOffset );
	goalAtWaypoint112();
	const StateReturnType entered = enter112();
	m_timer = 0;
	m_waitFrames = ( obj->getID() & 7 ) + 10;
	ai->setPathExtraDistance( wayOn112() );
	obj->setModelConditionState( MODELCONDITION_PANICKING );
	return entered;
}

/// 80C8F0: a move that has failed is only tried again
StateReturnType SageAIPanicState::updatePanic112()
{
	Object *obj = getMachineOwner();
	AIUpdateInterface *ai = obj->getAI();
	const StateReturnType moved = update112();
	if (repulsorNear( obj, m_timer, m_waitFrames ))
		return STATE_FAILURE;
	if (moved != STATE_SUCCESS)
		return STATE_CONTINUE;
	m_currentWaypoint = nextWaypoint112();
	if (m_currentWaypoint == nullptr)
	{
		ai->setCompletedWaypoint( m_priorWaypoint );
		return STATE_SUCCESS;
	}
	wanderOffset( ai, m_groupOffset );
	goalAtWaypoint112();
	computePath();
	return STATE_CONTINUE;
}

/// 80CA30
void SageAIPanicState::exitPanic112()
{
	getMachineOwner()->clearModelConditionState( MODELCONDITION_PANICKING );
	exit112();
}

/// (81B0A0, 81B1C0) somewhere round where it began, by the locomotor's WanderAboutPointRadius (+232); three cells without a locomotor
void SageAIWanderInPlaceState::pickPlace112()
{
	const AIUpdateInterface *ai = getMachineOwner()->getAI();
	const Int cells = ai->hasCurLocomotor() ? (Int)( ai->getCurLocomotorWanderAboutPointRadius() * 0.05f + 0.5f ) : 3;
	const Real x = cellsEitherWay( cells );
	const Real y = cellsEitherWay( cells );
	m_goalPosition = m_origin;
	m_goalPosition.x += x;
	m_goalPosition.y += y;
}

/// 81B0A0
StateReturnType SageAIWanderInPlaceState::enterPlace112()
{
	Object *obj = getMachineOwner();
	m_origin = *obj->getPosition();
	obj->getAI()->chooseLocomotorSet( LOCOMOTORSET_WANDER );
	pickPlace112();
	m_timer = 0;
	m_waitFrames = ( obj->getID() & 7 ) + 10;
	return enter112();
}

/// 81B1C0
StateReturnType SageAIWanderInPlaceState::updatePlace112()
{
	const StateReturnType moved = update112();
	Object *obj = getMachineOwner();
	if (obj->getAI() == nullptr || repulsorNear( obj, m_timer, m_waitFrames ))
		return STATE_FAILURE;
	if (moved != STATE_CONTINUE)
	{
		pickPlace112();
		enter112();
	}
	return STATE_CONTINUE;
}

/// 80C8B0
void SageAIWanderInPlaceState::exitPlace112()
{
	exit112();
	if (AIUpdateInterface *ai = getMachineOwner()->getAI())
		ai->chooseLocomotorSet( LOCOMOTORSET_NORMAL );
}

//-------------------------------------------------------------------------------------------------
// 6 and 7 AIFollowPathState (vtable C561E8)
//-------------------------------------------------------------------------------------------------
/// (81A090, 80BB10) how far the path goes on past this point: to the next one, and 80 more when it does not end there
static Real wayToNext( const AIUpdateInterface *ai, Int index )
{
	const Coord3D *at = ai->friend_getGoalPathPosition( index ), *next = ai->friend_getGoalPathPosition( index + 1 );
	const Real dx = next->x - at->x, dy = next->y - at->y;
	const Real way = sqrtf( dx * dx + dy * dy );
	return ai->friend_getGoalPathPosition( index + 2 ) != nullptr ? way + 4.0f * CELL : way;
}

/// 81A090
StateReturnType SageAIFollowPathState::enterPath112()
{
	Object *obj = getMachineOwner();
	AIUpdateInterface *ai = obj->getAI();
	m_index = 0;
	const Coord3D *at = ai->friend_getGoalPathPosition( 0 );
	if (at == nullptr)
		return STATE_FAILURE;
	m_goalPosition = *at;
	const Bool goesOn = ai->friend_getGoalPathPosition( 1 ) != nullptr;
	m_adjustFinal = true;
	ai->friend_setCurrentGoalPathIndex( 0 );
	if (getID() == RA3States::FOLLOW_EXITPRODUCTION_PATH)
	{
		ai->setCanPathThroughUnits( TRUE );
		setAdjustsDestination( false );
	}
	const StateReturnType entered = enter112();
	if (goesOn)
	{
		ai->setPathExtraDistance( wayToNext( ai, 0 ) );
		setAdjustsDestination( false );
		return entered;
	}
	setAdjustsDestination( m_adjustFinal );
	ai->setPathExtraDistance( 0.0f );
	if (obj->isKindOf( KINDOF_PROJECTILE ))
		ai->setCurLocomotorUsePreciseZPos( true );
	return entered;
}

/// 80BB10: ten failures are tried again from where it is (+88), the rest are taken as being there; then on past the points less than a cell away
StateReturnType SageAIFollowPathState::updatePath112()
{
	getMachine()->setGoalPosition( &m_goalPosition );
	const StateReturnType moved = update112();
	if (moved != STATE_SUCCESS && moved != STATE_FAILURE)
		return moved;
	Object *obj = getMachineOwner();
	AIUpdateInterface *ai = obj->getAI();
	if (moved == STATE_FAILURE && m_retryCount > 0)
		--m_retryCount;
	else
		++m_index;
	const Coord3D *at = ai->friend_getGoalPathPosition( m_index );
	while (at != nullptr)
	{
		const Real dx = at->x - obj->getPosition()->x, dy = at->y - obj->getPosition()->y;
		if (dy * dy + dx * dx >= CELL * CELL)
			break;
		at = ai->friend_getGoalPathPosition( ++m_index );
	}
	ai->friend_setCurrentGoalPathIndex( m_index );
	if (at == nullptr)
		return STATE_SUCCESS;
	ai->friend_startingMove();
	m_goalPosition = *at;
	if (ai->friend_getGoalPathPosition( m_index + 1 ) != nullptr)
	{
		ai->setPathExtraDistance( wayToNext( ai, m_index ) );
		setAdjustsDestination( false );
		computePath();
		return STATE_CONTINUE;
	}
	setAdjustsDestination( m_adjustFinal && ( m_adjustFinalOverride || ai->isDoingGroundMovement() ) );
	if (getAdjustsDestination())
	{
		if (!moveGoal112( FALSE ))
			return STATE_FAILURE;
		TheAI->pathfinder()->updateGoal( obj, &m_goalPosition, TheTerrainLogic->getLayerForDestination( &m_goalPosition ) );
	}
	if (obj->isKindOf( KINDOF_PROJECTILE ))
		ai->setCurLocomotorUsePreciseZPos( true );
	computePath();
	return STATE_CONTINUE;
}

/// 80BA70
void SageAIFollowPathState::exitPath112()
{
	exit112();
	Object *obj = getMachineOwner();
	AIUpdateInterface *ai = obj->getAI();
	if (ai == nullptr)
		return;
	ai->setCanPathThroughUnits( FALSE );
	ai->ignoreObstacleID( INVALID_ID );		// (6D96F0: +384)
	ai->setCurLocomotorUsePreciseZPos( false );
	ai->friend_setCurrentGoalPathIndex( -1 );
	if (!RA3GameObjectTemplate::of( obj->getTemplate() ).hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_HORDE ))
		RA3WeaponStatuses::set( obj, "IS_MOVING_TO_RALLY_POINT", FALSE );
	RA3Push::onMoveStateExit( obj );		// (6FAA50, the speed's cap -1)
}

//-------------------------------------------------------------------------------------------------
// 28 and 29 AIMoveAndEvacuateState (vtable C562C0), 30 AIMoveAndDeleteState (vtable C56330)
//-------------------------------------------------------------------------------------------------
/// 81A910
StateReturnType SageAIMoveAndEvacuateState::enterEvacuate112()
{
	m_origin = *getMachineOwner()->getPosition();
	setAdjustsDestination( true );
	const Object *goal = getMachineGoalObject();
	m_goalPosition = goal != nullptr ? *goal->getPosition() : *SageStateKernel::point( *getMachine() );
	return enter112();
}

/// 830680: they get out whenever the move is over, there or not
StateReturnType SageAIMoveAndEvacuateState::updateEvacuate112()
{
	Object *obj = getMachineOwner();
	if (obj->isEffectivelyDead())
		return STATE_FAILURE;
	const StateReturnType moved = update112();
	if (moved == STATE_CONTINUE)
		return STATE_CONTINUE;
	if (obj->isEffectivelyDead())
		return STATE_FAILURE;
	obj->getAI()->aiEvacuate( FALSE, CMD_FROM_AI );
	obj->getTeam()->setActive();
	return moved;
}

/// 80C080: the machine's point is where it came from
void SageAIMoveAndEvacuateState::exitEvacuate112()
{
	getMachine()->unlock();
	getMachine()->setGoalPosition( &m_origin );
	exit112();
}

/// 81AA70: no order moves it any more
StateReturnType SageAIMoveAndDeleteState::enterDelete112()
{
	setAdjustsDestination( false );
	getMachine()->lock( "AIMoveAndDeleteState::onEnter" );
	const Object *goal = getMachineGoalObject();
	m_goalPosition = goal != nullptr ? *goal->getPosition() : *SageStateKernel::point( *getMachine() );
	m_appendGoalPosition = true;
	getMachineOwner()->setModelConditionState( MODELCONDITION_MOVING );
	getMachineOwner()->setModelConditionState( MODELCONDITION_RUNNING_OFF_MAP );
	return enter112();
}

/// 823E70
StateReturnType SageAIMoveAndDeleteState::updateDelete112()
{
	Object *obj = getMachineOwner();
	if (obj->isEffectivelyDead())
		return STATE_FAILURE;
	AIUpdateInterface *ai = obj->getAI();
	ai->setCurLocomotorAllowInvalidPosition( true );
	if (m_appendGoalPosition && !ai->isWaitingForPath() && ai->getPath() != nullptr)
	{
		m_goalPosition.z = TheTerrainLogic->getGroundHeight( m_goalPosition.x, m_goalPosition.y );
		ai->getPath()->appendNode( &m_goalPosition, LAYER_GROUND );
		m_appendGoalPosition = false;
	}
	const StateReturnType moved = update112();
	if (moved != STATE_CONTINUE)
		TheGameLogic->destroyObject( obj );
	return moved;
}

/// 80D4D0
void SageAIMoveAndDeleteState::exitDelete112()
{
	getMachine()->unlock();
	exit112();
}

//-------------------------------------------------------------------------------------------------
// 33 AIAttackMoveToState (vtable C58A80), 34 and 35 AIAttackFollowWaypointPathState (vtable C58AE8). Each has a machine inside (8088E0: 0, 39, 10) that attacks
// while the move waits; mode 0's objects have no weapon (Red Alert 3's data), so in them it never leaves 0
//-------------------------------------------------------------------------------------------------
/// 81A990
StateReturnType SageAIAttackMoveToState::enterAttackMove112()
{
	Object *obj = getMachineOwner();
	m_attackMoveMachine->clear();
	m_attackMoveMachine->setState( AI_IDLE );
	m_commandSrc = obj->getAI()->getLastCommandSource();
	m_retryCount = ATTACK_RETRY_COUNT;
	m_frameToSleepUntil = 0;
	obj->setModelConditionState( MODELCONDITION_ATTACK_MOVING );
	const StateReturnType entered = enterMove112();
	const Object *goal = getMachineGoalObject();
	m_orderedObject = goal != nullptr ? goal->getID() : INVALID_ID;
	if (goal == nullptr)
		m_orderedPosition = *SageStateKernel::point( *getMachine() );
	if (hasStatus( obj, "NEXT_MOVE_IS_FORCE_ATTACK_MOVE" ))
	{
		RA3WeaponStatuses::set( obj, "NEXT_MOVE_IS_FORCE_ATTACK_MOVE", FALSE );
		RA3WeaponStatuses::set( obj, "FORCE_ATTACK_MOVING", TRUE );
	}
	return entered;
}

/// 823B90. The goal it was ordered to (a dead one's: done) becomes the machine's again when it has moved by more than a tenth of the way to it, and after each
/// fight; then a new path. A move that ends 160 or more from its goal is tried five times more, three seconds apart
StateReturnType SageAIAttackMoveToState::updateAttackMove112()
{
	Object *obj = getMachineOwner();
	AIUpdateInterface *ai = obj->getAI();
	const UnsignedInt now = TheGameLogic->getFrame();
	Bool goOn = FALSE;
	if (!m_attackMoveMachine->isInIdleState())
	{
		m_attackMoveMachine->updateStateMachine();
		if (!m_attackMoveMachine->isInIdleState())
			return STATE_CONTINUE;
		goOn = TRUE;
		ai->friend_setLastCommandSource( m_commandSrc );
	}
	(void)ai->checkForCrateToPickup();		// (73ACA0: never one)
	if (Object *target = ai->getCurrentVictim())
	{
		ai->friend_endingMove();
		m_attackMoveMachine->setGoalObject( target );
		m_attackMoveMachine->setState( AI_ATTACK_OBJECT );
		return STATE_CONTINUE;
	}

	const Object *goal = m_orderedObject != INVALID_ID ? TheGameLogic->findObjectByID( m_orderedObject ) : nullptr;
	if (goal == nullptr && m_orderedObject != INVALID_ID)
		return STATE_SUCCESS;
	const Coord3D to = goal != nullptr ? *goal->getPosition() : m_orderedPosition;
	if (!goOn)
	{
		const Coord3D *was = SageStateKernel::point( *getMachine() ), *at = obj->getPosition();
		const Real mx = to.x - was->x, my = to.y - was->y, dx = to.x - at->x, dy = to.y - at->y;
		if (my * my + mx * mx > ( dy * dy + dx * dx ) * 0.01f)
		{
			if (goal != nullptr)
				getMachine()->setGoalObject( goal );
			else
				getMachine()->setGoalPosition( &m_orderedPosition );
			goOn = TRUE;
		}
	}
	if (m_frameToSleepUntil > now)
		return STATE_CONTINUE;
	if (m_frameToSleepUntil == now || goOn)
	{
		enterMove112();
		// (7F04D0) a path as soon as it may be
		m_hasPathGoal = FALSE;
		forgetPathTime112();
	}
	const StateReturnType moved = updateMove112();
	if (moved == STATE_CONTINUE || m_retryCount < 1)
		return moved;
	const Coord3D &end = m_hasPathGoal ? m_pathGoalPosition : m_goalPosition;
	const Real dx = obj->getPosition()->x - end.x, dy = obj->getPosition()->y - end.y;
	if (dy * dy + dx * dx < 25600.0f)
		return moved;
	--m_retryCount;
	m_frameToSleepUntil = now + 3 * LOGICFRAMES_PER_SECOND;
	return STATE_CONTINUE;
}

/// 80C1E0
void SageAIAttackMoveToState::exitAttackMove112()
{
	Object *obj = getMachineOwner();
	obj->clearModelConditionState( MODELCONDITION_ATTACK_MOVING );
	m_attackMoveMachine->setState( AI_IDLE );
	exitMove112();
	if (hasStatus( obj, "FORCE_ATTACK_MOVING" ))
		RA3WeaponStatuses::set( obj, "FORCE_ATTACK_MOVING", FALSE );
}

/// 81AF40
StateReturnType SageAIAttackFollowWaypointPathState::enterAttackWay112()
{
	m_attackFollowMachine->clear();
	m_attackFollowMachine->setState( AI_IDLE );
	return enterWay112();
}

/// 8241F0
StateReturnType SageAIAttackFollowWaypointPathState::updateAttackWay112()
{
	Object *obj = getMachineOwner();
	AIUpdateInterface *ai = obj->getAI();
	Bool fought = FALSE;
	if (!m_attackFollowMachine->isInIdleState())
	{
		ai->setLocomotorGoalNone();
		obj->clearModelConditionState( MODELCONDITION_MOVING );
		obj->clearModelConditionState( MODELCONDITION_BACKING_UP );
		m_attackFollowMachine->updateStateMachine();
		if (!m_attackFollowMachine->isInIdleState())
			return STATE_CONTINUE;
		fought = TRUE;
	}
	(void)ai->checkForCrateToPickup();		// (73ACA0: never one)
	if (Object *target = ai->getCurrentVictim())
	{
		ai->friend_endingMove();
		m_attackFollowMachine->setGoalObject( target );
		m_attackFollowMachine->setState( AI_ATTACK_OBJECT );
		return STATE_CONTINUE;
	}
	if (fought)
	{
		goalAtWaypoint112();
		computePath();
	}
	return updateWay112();
}

/// 80C660
void SageAIAttackFollowWaypointPathState::exitAttackWay112()
{
	m_attackFollowMachine->setState( AI_IDLE );
	exitWay112();
}

//-------------------------------------------------------------------------------------------------
// 36 and 37 AIFaceState (vtable C53E50), 38 AIExitState (vtable C53410)
//-------------------------------------------------------------------------------------------------
/// 7F1D40: it turns on the spot when its locomotor has no MinSpeed (75CC10 is 0)
StateReturnType SageAIFaceState::enterFace112()
{
	const AIUpdateInterface *ai = getMachineOwner()->getAI();
	m_canTurnInPlace = ai->hasCurLocomotor() && ai->getCurLocomotorMinSpeed() == 0.0f;
	return m_obj && getMachineGoalObject() == nullptr ? STATE_FAILURE : STATE_CONTINUE;
}

/// 830B40
StateReturnType SageAIFaceState::updateFace112()
{
	Object *obj = getMachineOwner();
	AIUpdateInterface *ai = obj->getAI();
	const Coord3D *at = SageStateKernel::point( *getMachine() );
	if (m_obj)
	{
		const Object *goal = getMachineGoalObject();
		if (goal == nullptr)
			return STATE_FAILURE;
		at = goal->getPosition();
	}
	const Real off = ThePartitionManager->getRelativeAngle2D( obj, at );		// (6FD230)
	if (fabs( off ) < 0.035f)
		return STATE_SUCCESS;
	if (m_canTurnInPlace)
		ai->setLocomotorGoalOrientation( off + obj->getOrientation() );
	else
		ai->setLocomotorGoalPositionExplicit( *at );
	return STATE_CONTINUE;
}

/// 7F1580
StateReturnType SageAIExitState::enterExit112()
{
	Object *obj = getMachineOwner();
	Object *from = getMachineGoalObject();
	m_entryToClear = INVALID_ID;
	if (from == nullptr)
		return STATE_FAILURE;
	if (ContainModuleInterface *contain = from->findContainingModule( obj ))
	{
		contain->onObjectWantsToEnterOrExit( obj, WANTS_TO_EXIT );
		m_entryToClear = from->getID();
	}
	return STATE_CONTINUE;
}

/// 7F15D0: it waits while what holds it says so (AI vt+504) or its door is busy; getting out may give it another state, and then it is not done here
StateReturnType SageAIExitState::updateExit112()
{
	Object *obj = getMachineOwner();
	Object *from = getMachineGoalObject();
	if (from == nullptr)
		return STATE_FAILURE;
	if (from->getAI() != nullptr && from->getAI()->getAiFreeToExit( obj ) == WAIT_TO_EXIT)
		return STATE_CONTINUE;
	ContainModuleInterface *contain = from->findContainingModule( obj );
	ExitInterface *door = contain != nullptr ? contain->getContainExitInterface() : nullptr;
	if (door == nullptr)
		return STATE_FAILURE;
	if (door->isExitBusy())
		return STATE_CONTINUE;
	const ExitDoorType which = door->reserveDoorForExit( obj->getTemplate(), obj );
	if (which == DOOR_NONE_AVAILABLE)
		return STATE_FAILURE;
	door->exitObjectViaDoor( obj, which );
	return getMachine()->getCurrentStateID() == getID() ? STATE_SUCCESS : STATE_CONTINUE;
}

/// 824F20: the machine has no goal object after it
void SageAIExitState::exitExit112()
{
	Object *obj = getMachineOwner();
	if (m_entryToClear != INVALID_ID)
		if (Object *from = TheGameLogic->findObjectByID( m_entryToClear ))
			if (ContainModuleInterface *contain = from->findContainingModule( obj ))
				contain->onObjectWantsToEnterOrExit( obj, WANTS_NEITHER );
	getMachine()->setGoalObject( nullptr );
}

//-------------------------------------------------------------------------------------------------
// 0 of the machine inside 33, 34 and 35 (8088E0)
//-------------------------------------------------------------------------------------------------
/** Xfer Method
	* Version Info
	* 1: SageAIIdleState's in this place, its three fields
	* 2: nothing
	*/
void RA3AttackMoveRestState::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 2;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	if (version < 2)
	{
		UnsignedShort offset = 0;
		Bool looks = FALSE, inited = FALSE;
		xfer->xferUnsignedShort( &offset );
		xfer->xferBool( &looks );
		xfer->xferBool( &inited );
	}
}

//-------------------------------------------------------------------------------------------------
// 15 AIEnterState (E1: enter 81B9B0, update 830760, exit 824D40)
//-------------------------------------------------------------------------------------------------
/// where the door is (a contain's vt+324: 6E88A0): the container's place. (A SHIP's is the shore nearest to it: no SHIP of Red Alert 3's takes others than
/// its own drones)
static const Coord3D &doorOf( const Object *goal )
{
	return *goal->getPosition();
}

/// 81B9B0
StateReturnType SageAIEnterState::enterEnter112()
{
	m_entryToClear = INVALID_ID;
	m_letsGoAt = TheGameLogic->getFrame() + 5 * LOGICFRAMES_PER_SECOND / 15;		// (605980: 5 of its frames, E2)
	Object *obj = getMachineOwner();
	Object *goal = getMachineGoalObject();
	AIUpdateInterface *ai = obj->getAI();
	if (goal == nullptr || !TheActionManager->canEnterObject( obj, goal, ai->getLastCommandSource(), CHECK_CAPACITY ))
		return STATE_FAILURE;
	m_goalPosition = doorOf( goal );
	if (ContainModuleInterface *contain = goal->getContainFor( obj, TRUE ))
	{
		contain->onObjectWantsToEnterOrExit( obj, WANTS_TO_ENTER );
		m_entryToClear = goal->getID();
	}
	ai->ignoreObstacle( goal );
	ai->setCurLocomotorAllowInvalidPosition( true );
	setAdjustsDestination( false );
	return enter112();
}

/// 830760
StateReturnType SageAIEnterState::updateEnter112()
{
	Object *obj = getMachineOwner();
	Object *goal = getMachineGoalObject();
	// what it was sent to has been taken up into the air by another
	if (goal == nullptr || ( goal->getContainedBy() != nullptr && goal->getHeightAboveTerrain() > 0.0001f && obj->getHeightAboveTerrain() <= 0.0001f ))
		return STATE_FAILURE;
	AIUpdateInterface *ai = obj->getAI();
	m_goalPosition = doorOf( goal );
	ai->friend_setGoalObject( goal );
	if (obj->isDisabledByType( DISABLED_HELD ))		// (it is inside)
	{
		ai->setLocomotorGoalNone();
		return STATE_SUCCESS;
	}
	if (!TheActionManager->canEnterObject( obj, goal, ai->getLastCommandSource(), CHECK_CAPACITY ))
	{
		// an enemy's now: it is attacked
		if (obj->getRelationship( goal ) == ENEMIES)
		{
			const CanAttackResult can = obj->getAbleToAttackSpecificObject( ATTACK_NEW_TARGET, goal, ai->getLastCommandSource() );
			if (can == ATTACKRESULT_POSSIBLE || can == ATTACKRESULT_POSSIBLE_AFTER_MOVING)
			{
				ai->aiAttackObject( goal, NO_MAX_SHOTS_LIMIT, ai->getLastCommandSource() );
				return STATE_CONTINUE;
			}
		}
		return STATE_FAILURE;
	}
	const StateReturnType moved = update112();
	if (moved == STATE_CONTINUE)
		return moved;
	// its way has ended, there or not: near the door, or five frames after it set out, it goes in
	if (ContainModuleInterface *contain = goal->getContainFor( obj, TRUE ))
	{
		const Coord3D &door = doorOf( goal );
		const Real dx = obj->getPosition()->x - door.x, dy = obj->getPosition()->y - door.y;
		if (sqr( goal->getGeometryInfo().getBoundingCircleRadius() ) > dy * dy + dx * dx || TheGameLogic->getFrame() > m_letsGoAt)
		{
			contain->addToContain( obj );
			return STATE_SUCCESS;
		}
	}
	return moved;
}

//-------------------------------------------------------------------------------------------------
// 54 AIMoveToPositionAndEnterState
//-------------------------------------------------------------------------------------------------
/** 81C020 (E1): the door's place its goal, taken as it is; the goal no obstacle; one of a formation as fast as that; the goal's container told. (A
	SHIP goes in at the shore: no SHIP of Red Alert 3's takes others) */
StateReturnType SageAIMoveToAndEnterState::onEnter()
{
	m_entryToClear = INVALID_ID;
	Object *obj = getMachineOwner();
	Object *goal = getMachineGoalObject();
	AIUpdateInterface *ai = obj->getAI();
	if (goal == nullptr || ai == nullptr)
		return STATE_FAILURE;
	setAdjustsDestination( false );
	m_goalPosition = doorOf( goal );
	ai->ignoreObstacle( goal );
	const StateReturnType entered = enter112();
	if (obj->getFormationID() != NO_FORMATION_ID && ai->getGroup() != nullptr)
		ai->setDesiredSpeed( ai->getGroup()->getSpeed() );
	if (ContainModuleInterface *contain = goal->getContainFor( obj, TRUE ))
	{
		contain->onObjectWantsToEnterOrExit( obj, WANTS_TO_ENTER );
		m_entryToClear = goal->getID();
	}
	return entered;
}

/** 830BE0 (E1): it goes where the goal is, as long as that may take it; into a TRANSPORT turned as that is. There, it picks no fight of its own for
	10 frames (76CC20) and is told to go in (command 0x16: 15), which the row's success does. Another player's goal with somebody inside (its contain's
	vt+268, 708350, asked before the step) it only waits at, its way over or not. CSE_RA3_ENTER54_WAIT_OLD=1: it goes in, as before. Not here: that
	player's men are sent out when the container says so (its vt+32): all seven kinds of Red Alert 3's containers answer no (76C230, E2); a HORDE; a SHIP */
StateReturnType SageAIMoveToAndEnterState::update()
{
	Object *obj = getMachineOwner();
	Object *goal = getMachineGoalObject();
	RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( obj );
	if (goal == nullptr || ai == nullptr || !TheActionManager->canEnterObject( obj, goal, ai->getLastCommandSource(), CHECK_CAPACITY ))
		return STATE_FAILURE;
	const ContainModuleInterface *contain = goal->getContain();
	const char *waitOld = CSE_LOGIC_ENV("CSE_RA3_ENTER54_WAIT_OLD");
	const Bool taken = contain != nullptr && contain->getContainCount() > 0 && goal->getControllingPlayer() != obj->getControllingPlayer() &&
		!( waitOld != nullptr && waitOld[0] == '1' );
	if (goal->isKindOf( KINDOF_TRANSPORT ))
		ai->setRA3FinalFacing( goal->getOrientation() );
	m_goalPosition = *goal->getPosition();		// (8089F0)
	const StateReturnType moved = update112();
	if (taken)
		return STATE_CONTINUE;
	if (moved == STATE_SUCCESS)
		ai->ra3StatusFor( "NO_ATTACK", 10 * LOGICFRAMES_PER_SECOND / 15 );
	return moved;
}

/// 825120 (E1)
void SageAIMoveToAndEnterState::onExit( StateExitType status )
{
	Object *obj = getMachineOwner();
	if (RA3WeaponStatuses::isOn( obj, "MARCH_OF_DEATH" ))
	{
		RA3WeaponStatuses::set( obj, "MARCH_OF_DEATH", FALSE );
		RA3WeaponStatuses::set( obj, "UNSELECTABLE", FALSE );
	}
	RA3WeaponStatuses::set( obj, "CAN_ENTER_ANYTHING", FALSE );
	AIUpdateInterface *ai = obj->getAI();
	if (ai != nullptr)
		ai->ignoreObstacle( nullptr );
	if (Object *goal = m_entryToClear != INVALID_ID ? TheGameLogic->findObjectByID( m_entryToClear ) : nullptr)
		if (ContainModuleInterface *contain = goal->getContain())
			contain->onObjectWantsToEnterOrExit( obj, WANTS_NEITHER );
	exit112();
	if (ai != nullptr)
		ai->destroyPath();		// (70D440)
}

void SageAIMoveToAndEnterState::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	SageAIInternalMoveToState::xfer( xfer );
	xfer->xferObjectID( &m_entryToClear );
}

/// 824D40
void SageAIEnterState::exitEnter112()
{
	Object *obj = getMachineOwner();
	exit112();
	if (AIUpdateInterface *ai = obj->getAI())
	{
		ai->ignoreObstacle( nullptr );
		ai->setCurLocomotorAllowInvalidPosition( false );
	}
	const Object *goal = m_entryToClear != INVALID_ID ? TheGameLogic->findObjectByID( m_entryToClear ) : nullptr;
	if (goal != nullptr && goal->getContain() != nullptr)
		goal->getContain()->onObjectWantsToEnterOrExit( obj, WANTS_NEITHER );
}
