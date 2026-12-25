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

#include "Common/OpenCNCRules.h"
#include "Common/RA3Game.h"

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
		{ 16, "GuardPosition" }, { 17, "Wander" }, { 18, "Panic" }, { 22, "AttackSquad" }, { 24, "TunnelNetworkGuard" },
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
	return OpenCNCRules::ruleSetOf( obj ) == OpenCNCRules::RULESET_RA3;
}
