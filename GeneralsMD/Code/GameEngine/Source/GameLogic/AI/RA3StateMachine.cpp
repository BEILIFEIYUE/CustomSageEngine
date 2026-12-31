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

// RA3StateMachine.cpp -- see RA3StateMachine.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameLogic/RA3StateMachine.h"

#include "Common/CustomSageRules.h"
#include "Common/LogicSwitch.h"
#include "Common/RA3Game.h"
#include "Common/SageGame.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/SageFsm.h"
#include "GameLogic/SageStateMachine.h"

namespace
{
	/// Generals' AIStateType goes from 0 to AI_GUARD_RETALIATE
	const StateID GENERALS_STATES = (StateID)AI_GUARD_RETALIATE + 1;

	/// (S3-0) Generals' AIStateType (the index) to Red Alert 3's number (its AIStateType: IDA round 11,
	/// factory_effective_states.tsv, mode 0 AIStateMachine). GENERALS_ONLY_BASE + n: Red Alert 3 has no such state.
	/// 34 / 35: both are AIAttackFollowWaypointPathState in the original; which one is "as a team" is a guess (as
	/// Generals' order). Checked against the enum's size below.
	const StateID FROM_GENERALS[] =
	{
		RA3States::IDLE,                              // AI_IDLE
		RA3States::MOVE_TO,                           // AI_MOVE_TO
		RA3States::FOLLOW_WAYPOINT_PATH_AS_TEAM,      // AI_FOLLOW_WAYPOINT_PATH_AS_TEAM
		RA3States::FOLLOW_WAYPOINT_PATH,              // AI_FOLLOW_WAYPOINT_PATH_AS_INDIVIDUALS
		RA3States::FOLLOW_WAYPOINT_PATH_AS_TEAM_EXACT, // AI_FOLLOW_WAYPOINT_PATH_AS_TEAM_EXACT
		RA3States::FOLLOW_WAYPOINT_PATH_EXACT,        // AI_FOLLOW_WAYPOINT_PATH_AS_INDIVIDUALS_EXACT
		RA3States::FOLLOW_PATH,                       // AI_FOLLOW_PATH
		RA3States::FOLLOW_EXITPRODUCTION_PATH,        // AI_FOLLOW_EXITPRODUCTION_PATH
		RA3States::WAIT,                              // AI_WAIT
		RA3States::ATTACK_POSITION,                   // AI_ATTACK_POSITION
		RA3States::ATTACK_OBJECT,                     // AI_ATTACK_OBJECT
		RA3States::FORCE_ATTACK_OBJECT,               // AI_FORCE_ATTACK_OBJECT
		RA3States::ATTACK_AND_FOLLOW_OBJECT,          // AI_ATTACK_AND_FOLLOW_OBJECT
		RA3States::DEAD,                              // AI_DEAD
		RA3States::DOCK,                              // AI_DOCK
		RA3States::ENTER,                             // AI_ENTER
		RA3States::GUARD,                             // AI_GUARD
		RA3States::GENERALS_ONLY_BASE + AI_HUNT,      // AI_HUNT: not in Red Alert 3
		RA3States::WANDER,                            // AI_WANDER
		RA3States::PANIC,                             // AI_PANIC
		RA3States::ATTACK_SQUAD,                      // AI_ATTACK_SQUAD
		RA3States::GUARD_TUNNEL_NETWORK,              // AI_GUARD_TUNNEL_NETWORK
		RA3States::GENERALS_ONLY_BASE + AI_GET_REPAIRED, // AI_GET_REPAIRED
		RA3States::MOVE_OUT_OF_THE_WAY,               // AI_MOVE_OUT_OF_THE_WAY
		RA3States::MOVE_AND_TIGHTEN,                  // AI_MOVE_AND_TIGHTEN
		RA3States::MOVE_AND_EVACUATE,                 // AI_MOVE_AND_EVACUATE
		RA3States::MOVE_AND_EVACUATE_AND_EXIT,        // AI_MOVE_AND_EVACUATE_AND_EXIT
		RA3States::MOVE_AND_DELETE,                   // AI_MOVE_AND_DELETE
		RA3States::ATTACK_AREA,                       // AI_ATTACK_AREA
		RA3States::GENERALS_ONLY_BASE + AI_HACK_INTERNET, // AI_HACK_INTERNET
		RA3States::ATTACK_MOVE_TO,                    // AI_ATTACK_MOVE_TO
		RA3States::ATTACKFOLLOW_WAYPOINT_PATH,        // AI_ATTACKFOLLOW_WAYPOINT_PATH_AS_INDIVIDUALS
		RA3States::ATTACKFOLLOW_WAYPOINT_PATH_AS_TEAM, // AI_ATTACKFOLLOW_WAYPOINT_PATH_AS_TEAM
		RA3States::FACE_OBJECT,                       // AI_FACE_OBJECT
		RA3States::FACE_POSITION,                     // AI_FACE_POSITION
		RA3States::GENERALS_ONLY_BASE + AI_RAPPEL_INTO, // AI_RAPPEL_INTO
		RA3States::GENERALS_ONLY_BASE + AI_COMBATDROP, // AI_COMBATDROP
		RA3States::EXIT,                              // AI_EXIT
		RA3States::PICK_UP_CRATE,                     // AI_PICK_UP_CRATE
		RA3States::MOVE_AWAY_FROM_REPULSORS,          // AI_MOVE_AWAY_FROM_REPULSORS
		RA3States::WANDER_IN_PLACE,                   // AI_WANDER_IN_PLACE
		RA3States::BUSY,                              // AI_BUSY
		RA3States::GENERALS_ONLY_BASE + AI_EXIT_INSTANTLY, // AI_EXIT_INSTANTLY
		RA3States::GUARD_RETALIATE,                   // AI_GUARD_RETALIATE
	};
	static_assert( sizeof(FROM_GENERALS) / sizeof(FROM_GENERALS[0]) == GENERALS_STATES, "one Red Alert 3 number for each AIStateType" );

	/// the original's names (IDA round 11, factory_effective_states.tsv: mode 7's classes, else mode 0's)
	struct Named { StateID id; const char *name; };
	const Named NAMES[] =
	{
		{ 0, "Idle" }, { 1, "MoveToGoal" }, { 2, "FollowWaypointPathAsTeam" }, { 3, "FollowWaypointPath" },
		{ 4, "FollowWaypointPathAsTeamExact" }, { 5, "FollowWaypointPathExact" }, { 6, "FollowPath" },
		{ 7, "FollowExitProductionPath" }, { 8, "Wait" }, { 9, "AttackPosition" }, { 10, "AttackObject" },
		{ 11, "ForceAttackObject" }, { 12, "AttackAndFollowObject" }, { 13, "Dead" }, { 14, "Dock" }, { 15, "EnterGoal" },
		{ 16, "GuardPosition" }, { 17, "Wander" }, { 18, "Panic" }, { 19, "MoveAwayPanic" }, { 20, "Fear" }, { 22, "AttackSquad" }, { 24, "TunnelNetworkGuard" },
		{ 26, "MoveOutOfTheWay" }, { 27, "MoveAndTighten" }, { 28, "MoveToAndEvacuate" }, { 29, "MoveAndEvacuateAndExit" },
		{ 30, "MoveToAndDelete" }, { 31, "AttackArea" }, { 33, "AttackMoveToGoal" }, { 34, "AttackMoveFollowWaypointPath" },
		{ 35, "AttackMoveFollowWaypointPathAsTeam" }, { 36, "FaceObject" }, { 37, "RotateToAngle" }, { 38, "ExitGoal" },
		{ 39, "PickUpCrate" }, { 40, "MoveAwayFromRepulsors" }, { 41, "WanderInPlace" }, { 42, "Busy" },
		{ 52, "FollowPathAsTeam" }, { 54, "MoveToGoalAndEnter" }, { 55, "MoveToAndCollect" },
		{ 59, "AttackMoveFollowPathAsTeam" }, { 60, "GuardRetaliate" }, { 68, "PrepareForBoarding" }, { 77, "Garrisoned" },
		{ 78, "MoveToCover" }, { 79, "GuardArea" }, { 80, "GuardObject" }, { 81, "CombinedUnit" }, { 88, "FindCover" },
		{ 90, "InCover" }, { 93, "Aggressive" }, { 94, "HoldGround" }, { 95, "HoldFire" }, { 96, "DoSpecialPower" },
		{ 107, "ParachuteToGround" },
	};
}

//-------------------------------------------------------------------------------------------------
StateID RA3States::fromGenerals( StateID aiStateType )
{
	if ( aiStateType < GENERALS_STATES )
		return FROM_GENERALS[aiStateType];
	// (11-02 audit) an RA3-only state as an AIStateType (toGenerals' RA3_ONLY_BASE + n): back to n, so that reading a
	// state and setting it again (joinTeam) comes back to the same one
	if ( aiStateType >= RA3_ONLY_BASE && aiStateType < RA3_ONLY_BASE + GENERALS_ONLY_BASE )
		return aiStateType - RA3_ONLY_BASE;
	// the machine's own ids (EXIT_MACHINE_WITH_SUCCESS / FAILURE, MACHINE_DONE_STATE_ID, INVALID_STATE_ID) and
	// anything else (a number of a module's own machine) as they are
	return aiStateType;
}

//-------------------------------------------------------------------------------------------------
StateID RA3States::toGenerals( StateID ra3State )
{
	if ( ra3State >= GENERALS_ONLY_BASE && ra3State < GENERALS_ONLY_BASE + GENERALS_STATES )
		return ra3State - GENERALS_ONLY_BASE;
	if ( ra3State >= (StateID)EXIT_MACHINE_WITH_SUCCESS )
		return ra3State;
	for ( StateID g = 0; g < GENERALS_STATES; ++g )
		if ( FROM_GENERALS[g] == ra3State )
			return g;
	// a Red Alert 3 state Generals does not have: no Generals value (no comparison of the shared code holds)
	if ( RA3Game::gapLogging() )
	{
		static bool written[RA3_ONLY_BASE];
		if ( ra3State < (StateID)RA3_ONLY_BASE && !written[ra3State] )
		{
			written[ra3State] = true;
			char what[96];
			snprintf( what, sizeof(what), "AI state %u (%s) asked for as a Generals AIStateType", (unsigned)ra3State, name( ra3State ) );
			RA3Game::gapNote( "rule", what, "RA3StateMachine" );
		}
	}
	return RA3_ONLY_BASE + ra3State;
}

//-------------------------------------------------------------------------------------------------
const char *RA3States::name( StateID ra3State )
{
	for ( const Named &n : NAMES )
		if ( n.id == ra3State )
			return n.name;
	return "";
}

//-------------------------------------------------------------------------------------------------
// SageStateKernel
//-------------------------------------------------------------------------------------------------
void SageStateKernel::define( StateMachine &machine, StateID id, State *state, StateID successID, StateID failureID, const StateConditionInfo *conditions )
{
	machine.m_stateMap.insert( std::make_pair( id, state ) );
	state->m_ID = id;
	state->m_successStateID = successID;
	state->m_failureStateID = failureID;
	for ( ; conditions != nullptr && conditions->test != nullptr; ++conditions )
		state->m_transitions.push_back( State::TransitionInfo( conditions->test, conditions->toStateID, conditions->userData, nullptr ) );
	if ( machine.m_defaultStateID == INVALID_STATE_ID )
		machine.m_defaultStateID = id;
}

/// (609B20) one of Red Alert 3's numbers that the machine has none of; the ones we made up are above them
static Bool staysWithoutState( StateMachine &machine, StateID id )
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_NO_STATE_OLD");
	if ( id >= RA3States::GENERALS_ONLY_BASE || !Sage::isRedAlert3Family() || ( old != nullptr && old[0] == '1' ) )
		return FALSE;
	static const Bool s_log = getenv( "CSE_FSM_LOG" ) != nullptr && getenv( "CSE_FSM_LOG" )[0] == '1';
	if ( s_log )
	{
		const Object *owner = machine.getOwner();
		fprintf( stderr, "[fsm] %u %u %s: its machine has no state %u (%s)\n", TheGameLogic->getFrame(), owner != nullptr ? (unsigned)owner->getID() : 0u,
			owner != nullptr ? owner->getTemplate()->getName().str() : "?", (unsigned)id, RA3States::name( id ) );
	}
	return TRUE;
}

State *SageStateKernel::find( StateMachine &machine, StateID id )
{
	std::map<StateID, State *>::const_iterator it = machine.m_stateMap.find( id );
	if ( it == machine.m_stateMap.end() )
	{
		if ( staysWithoutState( machine, id ) )
			return nullptr;
		DEBUG_CRASH( ("SageStateKernel: no state %u, the default one instead", (unsigned)id) );
		it = machine.m_stateMap.find( machine.m_defaultStateID );
		if ( it == machine.m_stateMap.end() )
			throw ERROR_BAD_ARG;
	}
	return it->second;
}

//-------------------------------------------------------------------------------------------------
StateReturnType SageStateKernel::start( StateMachine &machine )
{
	if ( machine.m_defaultStateInited )
	{
		DEBUG_CRASH( ("SageStateKernel: started twice") );
		return STATE_FAILURE;
	}
	machine.m_defaultStateInited = true;
	return enter( machine, machine.m_defaultStateID );
}

void SageStateKernel::goOnFromStart( StateMachine &machine )
{
	State *state = machine.m_currentState;
	if ( machine.m_defaultStateInited && state != nullptr && state == find( machine, machine.m_defaultStateID ) )
		settle( machine, state, machine.m_sleepTill > TheGameLogic->getFrame() ? STATE_SLEEP( machine.m_sleepTill - TheGameLogic->getFrame() ) : STATE_CONTINUE );
}

/// (6039A0) asleep: only the conditions are asked
StateReturnType SageStateKernel::update( StateMachine &machine )
{
	const UnsignedInt now = TheGameLogic->getFrame();
	State *state = machine.m_currentState;
	if ( machine.m_sleepTill > now )
		return state != nullptr ? askConditions( *state, STATE_SLEEP( machine.m_sleepTill - now ) ) : STATE_FAILURE;
	machine.m_sleepTill = 0;
	if ( state == nullptr )
		return STATE_FAILURE;
	RefCountPtr<StateMachine> hold( &machine );		// (the update may kill the owner, and the machine with it)
	return settle( machine, state, state->update() );
}

/// (609B20) the old state is left, then the new one entered
StateReturnType SageStateKernel::enter( StateMachine &machine, StateID id )
{
	State *next = nullptr;
	machine.m_sleepTill = 0;
	if ( id != MACHINE_DONE_STATE_ID )
	{
		if ( id == INVALID_STATE_ID )
			id = machine.m_defaultStateID;
		if ( id == INVALID_STATE_ID )
		{
			DEBUG_CRASH( ("SageStateKernel: a machine without states") );
			return STATE_FAILURE;
		}
		next = find( machine, id );
	}
	if ( machine.m_currentState != nullptr )
		machine.m_currentState->onExit( EXIT_NORMAL );
	machine.m_currentState = next;
	return next != nullptr ? settle( machine, next, next->onEnter() ) : STATE_CONTINUE;
}

/// what before's enter or update gave. If it changed the state, that counts for nothing: the new one goes on
StateReturnType SageStateKernel::settle( StateMachine &machine, State *before, StateReturnType status )
{
	State *state = machine.m_currentState;
	if ( state == nullptr )
		return STATE_FAILURE;
	if ( state != before )
		status = STATE_CONTINUE;
	if ( !IS_STATE_SLEEP( status ) )
		return finish( *state, status );
	machine.m_sleepTill = TheGameLogic->getFrame() + GET_STATE_SLEEP_FRAMES( status );
	return askConditions( *state, status );
}

/// (6016A0) done, one way or the other: on to where its row says; else its conditions
StateReturnType SageStateKernel::finish( State &state, StateReturnType status )
{
	static Int s_nested = 0;
	StateReturnType result = STATE_FAILURE;
	if ( ++s_nested < MOST_NESTED )
	{
		if ( status == STATE_SUCCESS )
			result = leave( state, state.m_successStateID );
		else if ( status == STATE_FAILURE )
			result = leave( state, state.m_failureStateID );
		else
		{
			result = STATE_CONTINUE;
			for ( const State::TransitionInfo &row : state.m_transitions )
			{
				if ( !row.test( &state, row.userData ) )
					continue;
				result = row.toStateID == EXIT_MACHINE_WITH_SUCCESS ? STATE_SUCCESS : row.toStateID == EXIT_MACHINE_WITH_FAILURE ? STATE_FAILURE :
					enter( *state.getMachine(), row.toStateID );
				break;
			}
		}
	}
	--s_nested;
	return result;
}

/// (6015C0) the numbers that end the machine leave it without a state
StateReturnType SageStateKernel::leave( State &state, StateID to )
{
	StateMachine &machine = *state.getMachine();
	if ( to == SageFsm::RESET_MACHINE && Sage::isRedAlert3Family() )
	{
		const char *old = CSE_LOGIC_ENV("CSE_RA3_FSM_RESET_OLD");
		if ( !(old != nullptr && old[0] == '1') )
			return machine.resetToDefaultState();
	}
	if ( to != EXIT_MACHINE_WITH_SUCCESS && to != EXIT_MACHINE_WITH_FAILURE )
		return enter( machine, to );
	enter( machine, MACHINE_DONE_STATE_ID );
	return to == EXIT_MACHINE_WITH_SUCCESS ? STATE_SUCCESS : STATE_FAILURE;
}

/// (601720) of a state asleep. The first condition that holds decides; none: otherwise
StateReturnType SageStateKernel::askConditions( State &state, StateReturnType otherwise )
{
	static Int s_nested = 0;
	StateReturnType result = STATE_FAILURE;
	if ( ++s_nested < MOST_NESTED )
	{
		result = otherwise;
		for ( const State::TransitionInfo &row : state.m_transitions )
		{
			if ( !row.test( &state, row.userData ) )
				continue;
			result = row.toStateID == EXIT_MACHINE_WITH_SUCCESS ? STATE_SUCCESS : row.toStateID == EXIT_MACHINE_WITH_FAILURE ? STATE_FAILURE :
				enter( *state.getMachine(), row.toStateID );
			break;
		}
	}
	--s_nested;
	return result;
}

//-------------------------------------------------------------------------------------------------
StateReturnType SageStateKernel::setState( StateMachine &machine, StateID id )
{
	return machine.m_locked ? STATE_CONTINUE : enter( machine, id );
}

/// (6149D0) the state is left by a reset, the goal forgotten, then the default state entered
StateReturnType SageStateKernel::reset( StateMachine &machine )
{
	if ( machine.m_locked || !machine.m_defaultStateInited )
		return STATE_FAILURE;
	if ( machine.m_currentState != nullptr )
		machine.m_currentState->onExit( EXIT_RESET );
	machine.m_currentState = nullptr;
	forgetGoal( machine );
	return enter( machine, machine.m_defaultStateID );
}

void SageStateKernel::clear( StateMachine &machine )
{
	if ( machine.m_locked )
		return;
	if ( machine.m_currentState != nullptr )
		machine.m_currentState->onExit( EXIT_RESET );
	machine.m_currentState = nullptr;
	forgetGoal( machine );
}

/// before the machine goes: its state is not left
void SageStateKernel::halt( StateMachine &machine )
{
	machine.m_locked = true;
	machine.m_currentState = nullptr;
}

//-------------------------------------------------------------------------------------------------
void SageStateKernel::forgetGoal( StateMachine &machine )
{
	machine.m_goalObjectID = INVALID_ID;
	machine.m_goalPosition.zero();
	if ( SageOwnPoint *own = dynamic_cast<SageOwnPoint *>( &machine ) )
		own->m_ownPoint.zero();
}

Bool SageStateKernel::hasOwnPoints()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_OWN_POINT_OLD");
	return Sage::isRedAlert3Family() && RA3Pathfinder::ra3Rules4Game() && !( old != nullptr && old[0] == '1' );
}

const Coord3D *SageStateKernel::point( const StateMachine &machine )
{
	const SageOwnPoint *own = hasOwnPoints() ? dynamic_cast<const SageOwnPoint *>( &machine ) : nullptr;
	return own != nullptr ? &own->m_ownPoint : &machine.m_goalPosition;
}

void SageStateKernel::forgetPoint( StateMachine &machine )
{
	SageOwnPoint *own = machine.m_locked ? nullptr : dynamic_cast<SageOwnPoint *>( &machine );
	if ( own != nullptr )
		own->m_ownPoint.zero();
}

/// (603A40: the number alone. StateMachine's point goes there too, for the readers of the other games; Red Alert 3's ask point())
void SageStateKernel::setGoalObject( StateMachine &machine, const Object *object )
{
	if ( machine.m_locked )
		return;
	machine.m_goalObjectID = object != nullptr ? object->getID() : INVALID_ID;
	if ( object != nullptr )
		machine.m_goalPosition = *object->getPosition();
}

/// (603A70) a goal object stays (a building being built has both)
void SageStateKernel::setGoalPosition( StateMachine &machine, const Coord3D *at )
{
	if ( machine.m_locked || at == nullptr )
		return;
	const Coord3D to = *at;
	machine.m_goalPosition = to;
	if ( SageOwnPoint *own = dynamic_cast<SageOwnPoint *>( &machine ) )
		own->m_ownPoint = to;
}

Object *SageStateKernel::goalObject( const StateMachine &machine )
{
	return TheGameLogic->findObjectByID( machine.m_goalObjectID );
}

Bool SageStateKernel::isGoalObjectGone( const StateMachine &machine )
{
	return machine.m_goalObjectID != INVALID_ID && goalObject( machine ) == nullptr;
}

//-------------------------------------------------------------------------------------------------
RA3StateMachine::RA3StateMachine( Object *owner, AsciiString name ) : SageAIStateMachine( owner, name, &RA3States::fromGenerals )
{
	// S3-0: AIStateMachine's states (Generals' classes, so the game is unchanged), under Red Alert 3's numbers. S3-1 on
	// replaces them here, one small window at a time.
}

//-------------------------------------------------------------------------------------------------
RA3StateMachine::~RA3StateMachine()
{
}

//-------------------------------------------------------------------------------------------------
Bool RA3StateMachine::usedFor( const Object *obj )
{
	return CustomSageRules::ruleSetOf( obj ) == CustomSageRules::RULESET_RA3;
}
