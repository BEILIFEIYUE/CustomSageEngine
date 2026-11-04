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

// RA3FsmTable.cpp -- OpenCNC (rules 4, F0): Red Alert 3's and Uprising's table for SageFsm (GameLogic/SageFsm.h).
//
// F0: the neutral table. Its rows are RA3StateMachine's registrations of today (S3-0): Generals' classes under Red Alert
// 3's numbers, in AIStateMachine's order, with the same success / failure and the same translation to and from Generals'
// AIStateType; so a SageMachine built from it plays exactly as an RA3StateMachine (the F0 check: GGC_RULES_ON=fsm
// GGC_FSM_CRC_OFF=1 on the rules 3 baseline replay, 0 checkpoints different). RA3StateMachine itself stays as it is (the
// rules 2 / 3 machine): the translation below is a copy, compared with it when the table is registered.
//
// Like RA3StateMachine, the machine is built at plain units' AI module (SITE_UNIT) whatever the mode; jets and miners keep
// their own machines (F10 / F11). Each mode has its root (all the neutral one in F0), so the next steps change one mode
// at a time; their native rows take the original's machines from RA3FsmTable.inl (tools/ra3/gen_fsm_table.py: the IDA
// round 15 b2 state tables, and the machines round 17 b1 adds: 803CB0 MoveToGoalStateMachine ...), which also names the
// states in logs and -dumpFsmTables.
//
// F1 (design 4.1 step 1, 3.6): the root states 0 Idle, 42 Busy and 13 Dead are native rows (UnitAIIdleState,
// UnitAIBusyState, UnitAIDeadState of IDA round 15 b2: state_defs_active / state_callbacks, mode 7), with the original's
// success / failure and conditions; and the command table (the stances' idle roots, special power, garrison,
// parachute: the roots those start, still neutral or missing until F5 / F7 / F8 / F9). Where the original's callback is
// not known, or rests on states not native yet, the native class keeps Generals' behaviour inside (the gaps, below at
// each class). GGC_FSM_ONLY=<n>,...: only those root states native, the others neutral.
//
// M3 item 3 (rules 4, IDA round 17 17.1.3, test11): 26 UnitAIMoveOutOfTheWayState native, with its child 803120
// MoveOutOfTheWayStateMachine (8 TimedIdle, 85 GetMoveAwayFromPath, 83 StartMove, 37 RotateToPath, 86 MoveOnPath);
// entered directly by command 48 (AIUpdateInterface::privateMoveAwayFromUnit). GGC_RA3_YIELD_OLD=1: 26 neutral.
//
// F2 part 1 (rules 4, design 4.1 step 2; IDA round 17 17.2.1 / 17.1.3.9, round 18 18.5.3): in mode 7 (UnitAIStateMachine)
// 1 UnitAIMoveToGoalState native, with its child 803CB0 MoveToGoalStateMachine (104 AttemptSkipMove, 83 StartMove, 85
// CreatePath, 37 RotateToPath, 86 MoveOnPath, 87 RotateToAngle; 37 and 86 back to 83 when there is no path or 76F200
// found no way round, status 201). The other modes keep 1 neutral (their original's 1 is another class, or part 2).
// GGC_FSM_ONLY without 1 (and with 803120's 8,85,83,37,86): 1 neutral, as before.
//
// F2 part 2 (round 18 fsm_child.c 8136B0 / 813800 / 7F6940 / 802FD0, E1): 803CB0's 86 is the original's (no Generals move
// inside: it watches the AI's move, never asks for a path itself; no path or not able to move: it goes on, 7FDA00 takes
// it back to 83); 85 moves the claimed destination to the path's end; 803120's 86 runs its update once on entering.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameLogic/SageFsm.h"

#include "Common/RA3Game.h"
#include "Common/Xfer.h"
#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/AIStateMachine.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/RA3StateMachine.h"	// (only to check the copy of its translation)
#include "GameLogic/RA3PushGame.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "Common/AudioEventRTS.h"
#include "Common/GameAudio.h"
#include "GameClient/Module/RA3SoundClientUpdate.h"

#include <stdio.h>

#include "RA3FsmTable.inl"

namespace
{

const StateID GENERALS_ONLY_BASE = RA3States::GENERALS_ONLY_BASE;	///< + AIStateType: a Generals state Red Alert 3 has not
const StateID RA3_ONLY_BASE = RA3States::RA3_ONLY_BASE;						///< + the number: a Red Alert 3 state as an AIStateType
const StateID GENERALS_STATES = (StateID)AI_GUARD_RETALIATE + 1;

/// Generals' AIStateType -> Red Alert 3's number (the copy of RA3StateMachine.cpp's FROM_GENERALS)
struct GeneralsToRA3 { Int generals; StateID ra3; };
constexpr GeneralsToRA3 PAIRS[] =
{
	{ AI_IDLE,                                      RA3States::IDLE },
	{ AI_MOVE_TO,                                   RA3States::MOVE_TO },
	{ AI_FOLLOW_WAYPOINT_PATH_AS_TEAM,              RA3States::FOLLOW_WAYPOINT_PATH_AS_TEAM },
	{ AI_FOLLOW_WAYPOINT_PATH_AS_INDIVIDUALS,       RA3States::FOLLOW_WAYPOINT_PATH },
	{ AI_FOLLOW_WAYPOINT_PATH_AS_TEAM_EXACT,        RA3States::FOLLOW_WAYPOINT_PATH_AS_TEAM_EXACT },
	{ AI_FOLLOW_WAYPOINT_PATH_AS_INDIVIDUALS_EXACT, RA3States::FOLLOW_WAYPOINT_PATH_EXACT },
	{ AI_FOLLOW_PATH,                               RA3States::FOLLOW_PATH },
	{ AI_FOLLOW_EXITPRODUCTION_PATH,                RA3States::FOLLOW_EXITPRODUCTION_PATH },
	{ AI_WAIT,                                      RA3States::WAIT },
	{ AI_ATTACK_POSITION,                           RA3States::ATTACK_POSITION },
	{ AI_ATTACK_OBJECT,                             RA3States::ATTACK_OBJECT },
	{ AI_FORCE_ATTACK_OBJECT,                       RA3States::FORCE_ATTACK_OBJECT },
	{ AI_ATTACK_AND_FOLLOW_OBJECT,                  RA3States::ATTACK_AND_FOLLOW_OBJECT },
	{ AI_DEAD,                                      RA3States::DEAD },
	{ AI_DOCK,                                      RA3States::DOCK },
	{ AI_ENTER,                                     RA3States::ENTER },
	{ AI_GUARD,                                     RA3States::GUARD },
	{ AI_HUNT,                                      GENERALS_ONLY_BASE + AI_HUNT },
	{ AI_WANDER,                                    RA3States::WANDER },
	{ AI_PANIC,                                     RA3States::PANIC },
	{ AI_ATTACK_SQUAD,                              RA3States::ATTACK_SQUAD },
	{ AI_GUARD_TUNNEL_NETWORK,                      RA3States::GUARD_TUNNEL_NETWORK },
	{ AI_GET_REPAIRED,                              GENERALS_ONLY_BASE + AI_GET_REPAIRED },
	{ AI_MOVE_OUT_OF_THE_WAY,                       RA3States::MOVE_OUT_OF_THE_WAY },
	{ AI_MOVE_AND_TIGHTEN,                          RA3States::MOVE_AND_TIGHTEN },
	{ AI_MOVE_AND_EVACUATE,                         RA3States::MOVE_AND_EVACUATE },
	{ AI_MOVE_AND_EVACUATE_AND_EXIT,                RA3States::MOVE_AND_EVACUATE_AND_EXIT },
	{ AI_MOVE_AND_DELETE,                           RA3States::MOVE_AND_DELETE },
	{ AI_ATTACK_AREA,                               RA3States::ATTACK_AREA },
	{ AI_HACK_INTERNET,                             GENERALS_ONLY_BASE + AI_HACK_INTERNET },
	{ AI_ATTACK_MOVE_TO,                            RA3States::ATTACK_MOVE_TO },
	{ AI_ATTACKFOLLOW_WAYPOINT_PATH_AS_INDIVIDUALS, RA3States::ATTACKFOLLOW_WAYPOINT_PATH },
	{ AI_ATTACKFOLLOW_WAYPOINT_PATH_AS_TEAM,        RA3States::ATTACKFOLLOW_WAYPOINT_PATH_AS_TEAM },
	{ AI_FACE_OBJECT,                               RA3States::FACE_OBJECT },
	{ AI_FACE_POSITION,                             RA3States::FACE_POSITION },
	{ AI_RAPPEL_INTO,                               GENERALS_ONLY_BASE + AI_RAPPEL_INTO },
	{ AI_COMBATDROP,                                GENERALS_ONLY_BASE + AI_COMBATDROP },
	{ AI_EXIT,                                      RA3States::EXIT },
	{ AI_PICK_UP_CRATE,                             RA3States::PICK_UP_CRATE },
	{ AI_MOVE_AWAY_FROM_REPULSORS,                  RA3States::MOVE_AWAY_FROM_REPULSORS },
	{ AI_WANDER_IN_PLACE,                           RA3States::WANDER_IN_PLACE },
	{ AI_BUSY,                                      RA3States::BUSY },
	{ AI_EXIT_INSTANTLY,                            GENERALS_ONLY_BASE + AI_EXIT_INSTANTLY },
	{ AI_GUARD_RETALIATE,                           RA3States::GUARD_RETALIATE },
};

struct FromGenerals { StateID ra3[GENERALS_STATES]; Int count[GENERALS_STATES]; };
constexpr FromGenerals buildFromGenerals()
{
	FromGenerals t = {};
	for ( const GeneralsToRA3 &p : PAIRS )
	{
		t.ra3[p.generals] = p.ra3;
		++t.count[p.generals];
	}
	return t;
}
constexpr FromGenerals FROM = buildFromGenerals();
constexpr bool eachOnce()
{
	for ( StateID g = 0; g < GENERALS_STATES; ++g )
		if ( FROM.count[g] != 1 )
			return false;
	return true;
}
static_assert( sizeof(PAIRS) / sizeof(PAIRS[0]) == GENERALS_STATES && eachOnce(), "one Red Alert 3 number for each AIStateType" );

/// Red Alert 3's number for one of Generals' states
constexpr StateID ra3Of( Int aiStateType ) { return FROM.ra3[aiStateType]; }

const char *ra3Name( Int mode, StateID id );	// (below the table: the original's class of a number)

StateID fromGenerals( Int mode, StateID aiStateType )
{
	if ( aiStateType < GENERALS_STATES )
		return FROM.ra3[aiStateType];
	// (11-02 audit) an RA3-only state as an AIStateType (RA3_ONLY_BASE + n): back to n (joinTeam reads and sets again)
	if ( aiStateType >= RA3_ONLY_BASE && aiStateType < RA3_ONLY_BASE + GENERALS_ONLY_BASE )
		return aiStateType - RA3_ONLY_BASE;
	// the machine's own ids (EXIT_MACHINE_WITH_SUCCESS / FAILURE, MACHINE_DONE_STATE_ID, INVALID_STATE_ID) and anything
	// else as they are
	return aiStateType;
}

StateID toGenerals( Int mode, StateID ra3State )
{
	if ( ra3State >= GENERALS_ONLY_BASE && ra3State < GENERALS_ONLY_BASE + GENERALS_STATES )
		return ra3State - GENERALS_ONLY_BASE;
	if ( ra3State >= (StateID)EXIT_MACHINE_WITH_SUCCESS )
		return ra3State;
	for ( StateID g = 0; g < GENERALS_STATES; ++g )
		if ( FROM.ra3[g] == ra3State )
			return g;
	// a Red Alert 3 state Generals does not have: no Generals value (no comparison of the shared code holds)
	if ( RA3Game::gapLogging() )
	{
		static bool written[RA3_ONLY_BASE];
		if ( ra3State < RA3_ONLY_BASE && !written[ra3State] )
		{
			written[ra3State] = true;
			char what[128];
			snprintf( what, sizeof(what), "AI state %u (%s) asked for as a Generals AIStateType", (unsigned)ra3State,
				ra3Name( mode, ra3State ) );
			RA3Game::gapNote( "rule", what, "SageMachine" );
		}
	}
	return RA3_ONLY_BASE + ra3State;
}

//-------------------------------------------------------------------------------------------------
// the native states (F1)
//-------------------------------------------------------------------------------------------------

/// 0 UnitAIIdleState (IDA round 15 b2, mode 7: enter 7EEE50, update 8805C0, exit 5FF8A0, xfer 7EDCC0; four conditions
/// 7F23C0). The original's enter keeps the object's place in the pathfinding grid (6FB400: the partition cell at its
/// position), its update does nothing and returns 0, its exit nothing: an object with a stance leaves it at once for that
/// stance's idle root (16 / 93 / 94 / 95), which looks for targets. Gaps: those roots are not native yet (F5), so the
/// conditions do not fire and the state looks for targets as Generals' idle state does (inside; it also keeps its place:
/// AIIdleState::doInitIdleState); an object without stances never leaves it in the original and does not search there
class RA3UnitIdleState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3UnitIdleState, "RA3UnitIdleState" )
public:
	RA3UnitIdleState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def )
	{
		m_idle = newInstance(AIIdleState)( machine, AIIdleState::LOOK_FOR_TARGETS );
	}
	virtual StateReturnType onEnter() override { return m_idle->onEnter(); }
	virtual StateReturnType update() override { return m_idle->update(); }
	virtual void onExit( StateExitType status ) override { m_idle->onExit( status ); }
protected:
	virtual void crc( Xfer *xfer ) override { }
	virtual void xfer( Xfer *xfer ) override
	{
		XferVersion currentVersion = 1;
		XferVersion version = currentVersion;
		xfer->xferVersion( &version, currentVersion );
		xfer->xferSnapshot( m_idle );
	}
	virtual void loadPostProcess() override { }
private:
	AIIdleState *m_idle;
};
RA3UnitIdleState::~RA3UnitIdleState() { deleteInstance( m_idle ); }

/// 42 UnitAIBusyState (enter 8805C0, update 8805C0, exit 5FF8A0, xfer 7EDCC0): nothing at all, until something else changes
/// the state; busy (State::isBusy: its row's SF_BUSY). As Generals' AIBusyState: no gap
class RA3UnitBusyState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3UnitBusyState, "RA3UnitBusyState" )
public:
	RA3UnitBusyState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ) { }
	virtual StateReturnType onEnter() override { return STATE_CONTINUE; }
	virtual StateReturnType update() override { return STATE_CONTINUE; }
	virtual void onExit( StateExitType status ) override { }
protected:
	virtual void crc( Xfer *xfer ) override { }
	virtual void xfer( Xfer *xfer ) override
	{
		XferVersion currentVersion = 1;
		XferVersion version = currentVersion;
		xfer->xferVersion( &version, currentVersion );
	}
	virtual void loadPostProcess() override { }
};
RA3UnitBusyState::~RA3UnitBusyState() { }

/// 13 UnitAIDeadState (enter 801FF0, update 7EE860, exit 5FF8A0, xfer 7EDCC0). The original's enter clears the six weapon
/// slots' model conditions, MOVING and ENGAGED and sets DYING (as Generals': three slots, no ENGAGED), then tells
/// GameLogic (as the script engine's notice?) and, for a template with the flag 0x400 at +192, a list of its; the update
/// calls a module's +624 (the object's +884) and marks the object effectively dead (727890; Generals: setEffectivelyDead,
/// with the locomotor's goal cleared and infantry slowed down); the exit does nothing (Generals' clears DYING). Gaps: all
/// of those differences; it runs Generals' dead state (inside)
class RA3UnitDeadState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3UnitDeadState, "RA3UnitDeadState" )
public:
	RA3UnitDeadState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def )
	{
		m_dead = newInstance(AIDeadState)( machine );
	}
	virtual StateReturnType onEnter() override { return m_dead->onEnter(); }
	virtual StateReturnType update() override { return m_dead->update(); }
	virtual void onExit( StateExitType status ) override { m_dead->onExit( status ); }
protected:
	virtual void crc( Xfer *xfer ) override { }
	virtual void xfer( Xfer *xfer ) override
	{
		XferVersion currentVersion = 1;
		XferVersion version = currentVersion;
		xfer->xferVersion( &version, currentVersion );
		xfer->xferSnapshot( m_dead );
	}
	virtual void loadPostProcess() override { }
private:
	AIDeadState *m_dead;
};
RA3UnitDeadState::~RA3UnitDeadState() { deleteInstance( m_dead ); }

State *makeIdle( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3UnitIdleState)( machine, def ); }
State *makeBusy( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3UnitBusyState)( machine, def ); }
State *makeDead( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3UnitDeadState)( machine, def ); }

//-------------------------------------------------------------------------------------------------
// (rules 4, M3 item 3) giving way: 26 UnitAIMoveOutOfTheWayState and its child, 803120 MoveOutOfTheWayStateMachine (IDA
// round 17 b1 state_defs.tsv, E2; 17.1.3.3 / .5 / .6; test11 S2, E3)
//-------------------------------------------------------------------------------------------------

/// 26 UnitAIMoveOutOfTheWayState (mode 7 (810BD0) and 81DEE0: enter 803300, update 7F49B0, exit 7EF320, cleanup 803370).
/// Entered directly by command 48 (AIUpdateInterface::privateMoveAwayFromUnit: the askers in AI+488 / 492), it builds
/// 803120 and runs it; success or failure, idle (0), the old order gone. Its cleanup: the path dropped, the askers and
/// AI+1084 cleared (AIUpdateInterface::ra3EndMoveOutOfTheWay). Gap: 803300's object bit (Object+176 0x400000, 6FB4E0
/// with 150: a model condition, not known which) is not set
class RA3UnitMoveOutOfTheWayState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3UnitMoveOutOfTheWayState, "RA3UnitMoveOutOfTheWayState" )
public:
	RA3UnitMoveOutOfTheWayState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ) { }
	virtual StateReturnType onEnter() override { return enterChild(); }
	virtual StateReturnType update() override { return updateChild(); }
	virtual void onExit( StateExitType status ) override
	{
		releaseChild();
		AIUpdateInterface *ai = getMachineOwner()->getAI();
		if ( ai )
			ai->ra3EndMoveOutOfTheWay();
	}
};
RA3UnitMoveOutOfTheWayState::~RA3UnitMoveOutOfTheWayState() { }

/// 8 UnitAITimedIdleState (enter 7EF3B0: the count from its parameter; update 7EF3C0: one less each update, at 0
/// success; 17.1.3.5): 803120 gives it 1, so one empty update first. As the original: no gap
class RA3TimedIdleState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3TimedIdleState, "RA3TimedIdleState" )
public:
	RA3TimedIdleState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ), m_count( 0 ) { }
	virtual StateReturnType onEnter() override { m_count = getDef().param; return STATE_CONTINUE; }
	virtual StateReturnType update() override { return --m_count <= 0 ? STATE_SUCCESS : STATE_CONTINUE; }
	virtual void onExit( StateExitType status ) override { }
protected:
	virtual void crc( Xfer *xfer ) override { }
	virtual void xfer( Xfer *xfer ) override
	{
		XferVersion currentVersion = 1;
		XferVersion version = currentVersion;
		xfer->xferVersion( &version, currentVersion );
		xfer->xferInt( &m_count );
	}
	virtual void loadPostProcess() override { }
private:
	Int m_count;
};
RA3TimedIdleState::~RA3TimedIdleState() { }

/// 85 UnitAIGetMoveAwayFromPathState (enter 7EECB0 -> 73B350 -> 6B4CF0 type 7, update 8805C0; 17.1.3.4): a spot off the
/// way of the last two askers' paths, and the goal; none: failure, to 8 when the search ran out of its budget, else 9999.
/// Ours: AIUpdateInterface::ra3FindMoveAwayPath (Generals' search with the original's rejections; its order and budget
/// are Generals': not closed), the path set; none: 9999 (no budget)
class RA3GetMoveAwayFromPathState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3GetMoveAwayFromPathState, "RA3GetMoveAwayFromPathState" )
public:
	RA3GetMoveAwayFromPathState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ) { }
	virtual StateReturnType onEnter() override
	{
		AIUpdateInterface *ai = getMachineOwner()->getAI();
		return ( ai && ai->ra3FindMoveAwayPath() ) ? STATE_SUCCESS : STATE_FAILURE;
	}
	virtual StateReturnType update() override { return STATE_SUCCESS; }
	virtual void onExit( StateExitType status ) override { }
protected:
	virtual void crc( Xfer *xfer ) override { }
	virtual void xfer( Xfer *xfer ) override
	{
		XferVersion currentVersion = 1;
		XferVersion version = currentVersion;
		xfer->xferVersion( &version, currentVersion );
	}
	virtual void loadPostProcess() override { }
};
RA3GetMoveAwayFromPathState::~RA3GetMoveAwayFromPathState() { }

/// 83 UnitAIStartMoveState (enter 820DB0, round 18 fsm_child.c 3976-4020, E1: the goal (6114D0: the goal object's
/// position, else the machine's point) into the machine's point (+44); with the object's status 50 NEXT_MOVE_IS_REVERSE
/// that is cleared and the locomotor's +164 (backwards) set, else +164 cleared; success. Update 7EF2A0: success). Ours
/// (F2): the goal object's position into the machine's goal position (803120: nobody reads it after). Gap: the reverse
/// flag (not ours), 6114D0's other cases (see 104)
class RA3StartMoveState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3StartMoveState, "RA3StartMoveState" )
public:
	RA3StartMoveState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ) { }
	virtual StateReturnType onEnter() override
	{
		if ( const Object *goalObj = getMachineGoalObject() )
			getMachine()->setGoalPosition( goalObj->getPosition() );
		return STATE_SUCCESS;
	}
	virtual StateReturnType update() override { return STATE_SUCCESS; }
	virtual void onExit( StateExitType status ) override { }
protected:
	virtual void crc( Xfer *xfer ) override { }
	virtual void xfer( Xfer *xfer ) override
	{
		XferVersion currentVersion = 1;
		XferVersion version = currentVersion;
		xfer->xferVersion( &version, currentVersion );
	}
	virtual void loadPostProcess() override { }
};
RA3StartMoveState::~RA3StartMoveState() { }

/// 37 UnitAIRotateToPathState (enter 7F7530, update 7EF130, cleanup 7EF190: turns to the path before it moves; success and
/// failure both 86; its condition 7FDA00: no path, 9999). Gap: success at once (the mover's own turn at its start, 79C870)
class RA3RotateToPathState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3RotateToPathState, "RA3RotateToPathState" )
public:
	RA3RotateToPathState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ) { }
	virtual StateReturnType onEnter() override { return STATE_SUCCESS; }
	virtual StateReturnType update() override { return STATE_SUCCESS; }
	virtual void onExit( StateExitType status ) override { }
protected:
	virtual void crc( Xfer *xfer ) override { }
	virtual void xfer( Xfer *xfer ) override
	{
		XferVersion currentVersion = 1;
		XferVersion version = currentVersion;
		xfer->xferVersion( &version, currentVersion );
	}
	virtual void loadPostProcess() override { }
};
RA3RotateToPathState::~RA3RotateToPathState() { }

/// 86 UnitAIMoveOnPathState (enter 8136B0, update 813800, cleanup 802FD0: Loc36 back to -1; its condition 7FDA00). Ours:
/// Generals' AIMoveOutOfTheWayState inside, on the root machine (the move along the AI's path to its end), its update
/// run once in the enter (F2 part 2: 8136B0 ends with 7F6940, the update's arrival check, so the move starts on the frame
/// 86 is entered, as in 803CB0); its exit also lets the speed cap go (RA3Push::onMoveStateExit, M3 item 2)
class RA3MoveOnPathState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3MoveOnPathState, "RA3MoveOnPathState" )
public:
	RA3MoveOnPathState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def )
	{
		AIUpdateInterface *ai = machine->getOwner()->getAI();
		m_move = newInstance(AIMoveOutOfTheWayState)( ai ? ai->ra3RootMachine() : machine );
	}
	virtual StateReturnType onEnter() override
	{
		StateReturnType ret = m_move->onEnter();
		if ( ret == STATE_CONTINUE )
			ret = m_move->update();
		return ret;
	}
	virtual StateReturnType update() override { return m_move->update(); }
	virtual void onExit( StateExitType status ) override { m_move->onExit( status ); }
protected:
	virtual void crc( Xfer *xfer ) override { }
	virtual void xfer( Xfer *xfer ) override
	{
		XferVersion currentVersion = 1;
		XferVersion version = currentVersion;
		xfer->xferVersion( &version, currentVersion );
		xfer->xferSnapshot( m_move );
	}
	virtual void loadPostProcess() override { }
private:
	AIMoveOutOfTheWayState *m_move;
};
RA3MoveOnPathState::~RA3MoveOnPathState() { deleteInstance( m_move ); }

State *makeMoveOutOfTheWay( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3UnitMoveOutOfTheWayState)( machine, def ); }
State *makeTimedIdle( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3TimedIdleState)( machine, def ); }
State *makeGetMoveAway( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3GetMoveAwayFromPathState)( machine, def ); }
State *makeStartMove( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3StartMoveState)( machine, def ); }
State *makeRotateToPath( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3RotateToPathState)( machine, def ); }
State *makeMoveOnPath( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3MoveOnPathState)( machine, def ); }

/// 7FDA00: the machine's owner has no path (AI+336)
Bool noPath( State *state, Int arg )
{
	const AIUpdateInterface *ai = state->getMachineOwner() ? state->getMachineOwner()->getAI() : nullptr;
	return ai != nullptr && ai->getPath() == nullptr;
}
const SageFsm::CondDef NO_PATH_CONDS[] = { { &noPath, (StateID)EXIT_MACHINE_WITH_FAILURE, 0, "no path" } };

/// 803120 MoveOutOfTheWayStateMachine (state_defs.tsv b1, the original's order: 8 the default)
const SageFsm::StateDef MOVE_OUT_OF_THE_WAY_ROWS[] =
{
	{ 8,  "UnitAITimedIdleState",           &makeTimedIdle,    1, 85, EXIT_MACHINE_WITH_FAILURE, nullptr, 0, nullptr, 0 },
	{ 85, "UnitAIGetMoveAwayFromPathState", &makeGetMoveAway,  0, 83, EXIT_MACHINE_WITH_FAILURE, nullptr, 0, nullptr, 0 },
	{ 83, "UnitAIStartMoveState",           &makeStartMove,    0, 37, EXIT_MACHINE_WITH_FAILURE, nullptr, 0, nullptr, 0 },
	{ 37, "UnitAIRotateToPathState",        &makeRotateToPath, 0, 86, 86, NO_PATH_CONDS, 1, nullptr, 0 },
	{ 86, "UnitAIMoveOnPathState",          &makeMoveOnPath,   0, EXIT_MACHINE_WITH_SUCCESS, EXIT_MACHINE_WITH_FAILURE, NO_PATH_CONDS, 1, nullptr, 0 },
};
const SageFsm::MachineDef MOVE_OUT_OF_THE_WAY_MACHINE =
{
	"MoveOutOfTheWayStateMachine", 0x803120, MOVE_OUT_OF_THE_WAY_ROWS,
	(UnsignedShort)( sizeof(MOVE_OUT_OF_THE_WAY_ROWS) / sizeof(MOVE_OUT_OF_THE_WAY_ROWS[0]) )
};

//-------------------------------------------------------------------------------------------------
// (rules 4, F2 part 1) the move: 1 UnitAIMoveToGoalState and its child, 803CB0 MoveToGoalStateMachine (IDA round 17 b1
// state_defs.tsv and 17.2.1, E2; the callbacks: round 17 fresh run b123 yield.c and round 18 b1234 fsm_child.c, E1).
// Mode 7 only (UNIT_ROOT)
//-------------------------------------------------------------------------------------------------

/// 1 UnitAIMoveToGoalState (mode 7, 810BD0: success and failure 0; enter 7F6D00, update 7F49B0, cleanup 7F6D30). The
/// enter (fsm_child.c 936-990, E1) builds 803CB0 (the factory 803E90), gives it the root's goal (609A70: the point +44,
/// a second point +72 with its flag +68, the angle +84, +124) and starts it at its first state (104); the update runs it.
/// The cleanup (998-1027, E1) drops the child, then with the object's status 157 (BACKING_UP) only clears that, else
/// sets the AI's path to none (70D440 with the empty reference) and calls 6D9320 (not known). Ours: the goal object and
/// position (SageState::prepareChild); AI392 set to 0 first (a stand-in); the path dropped (destroyPath, which also
/// clears the locomotor's goal). Gaps: the
/// second point, the angle and +124 (we carry none), status 157 (not ours), 6D9320
class RA3UnitMoveToGoalState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3UnitMoveToGoalState, "RA3UnitMoveToGoalState" )
public:
	RA3UnitMoveToGoalState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ) { }
	virtual StateReturnType onEnter() override
	{
		// (F2 part 2, a stand-in) AI392 (the way on past the path's end, 7F6940) 0: nobody in 803CB0 writes it, the
		// original's writers (8026D0's 83 ...) clear it in their cleanup (7F5C30); Generals' neutral states do not
		if ( AIUpdateInterface *ai = getMachineOwner()->getAI() )
			ai->setPathExtraDistance( 0 );
		return enterChild();
	}
	virtual StateReturnType update() override { return updateChild(); }
	virtual void onExit( StateExitType status ) override
	{
		releaseChild();
		AIUpdateInterface *ai = getMachineOwner()->getAI();
		if ( ai )
			ai->destroyPath();
	}
};
RA3UnitMoveToGoalState::~RA3UnitMoveToGoalState() { }

/// 104 UnitAIAttemptSkipMoveState (enter 7F4C20, round 17 fresh run b123 yield.c 1124-1150, E1; update 7EF2A0: success;
/// 17.1.3.9): the goal (6114D0: the goal object's position, else the machine's point) nearer in XY than the AI settings'
/// SkipMoveMinDistance (CE9808 +128: UnitAISettings, SDK default 10; strictly nearer) clears the object's status 50
/// (NEXT_MOVE_IS_REVERSE) and succeeds (to 87: no move), else fails (to 83). Gaps: 6114D0's other cases (the goal
/// object's point only when its +220 matches the AI's, a flag of 71B740 may move the point), status 50 (not ours)
class RA3AttemptSkipMoveState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3AttemptSkipMoveState, "RA3AttemptSkipMoveState" )
public:
	RA3AttemptSkipMoveState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ) { }
	virtual StateReturnType onEnter() override
	{
		const Object *obj = getMachineOwner();
		const Object *goalObj = getMachineGoalObject();
		const Coord3D *goal = goalObj ? goalObj->getPosition() : getMachineGoalPosition();
		const Real dy = goal->y - obj->getPosition()->y;
		const Real dx = goal->x - obj->getPosition()->x;
		const Real skip = RA3Game::skipMoveMinDistance();
		return ( skip * skip <= dy * dy + dx * dx ) ? STATE_FAILURE : STATE_SUCCESS;
	}
	virtual StateReturnType update() override { return STATE_SUCCESS; }
	virtual void onExit( StateExitType status ) override { }
protected:
	virtual void crc( Xfer *xfer ) override { }
	virtual void xfer( Xfer *xfer ) override
	{
		XferVersion currentVersion = 1;
		XferVersion version = currentVersion;
		xfer->xferVersion( &version, currentVersion );
	}
	virtual void loadPostProcess() override { }
};
RA3AttemptSkipMoveState::~RA3AttemptSkipMoveState() { }

/// 85 UnitAICreatePathState (803CB0's; enter 801F90, update 801FE0 -> 7F51E0, cleanup 7EE810; round 18 fsm_child.c
/// 4847-4995, E1). The enter puts the machine's point through 6DD230 (the object's +268, with 6DD310's value: not known)
/// and asks the AI for a path there (7A9580: the point into AI+360, its offset from the second point (or from itself)
/// into AI+372, AI+356 and AI+1076 cleared, then 7A9510), then answers as the update, 7F51E0: while the AI waits for its
/// path (AI+1072) 0, no path (AI+336, or no first node) failure, else success (the path's start moved to the object
/// when it is not there). The cleanup sets AI+396 to 1.0 (not known). Ours: Generals' way of asking as the stand-in for
/// 6DD230 / 7A9580 (AIMoveToState / AIInternalMoveToState::onEnter: the destination moved to a free spot and claimed
/// when it may be, then AIUpdateInterface::requestPath and friend_startingMove, as AIInternalMoveToState::computePath:
/// its blocked counts cleared, for 7A9580's AI+356 / AI+1076; without it a unit blocked head-on asked its path as
/// "blocked and stuck" and got none, t12_head); the waiting and the answer as 7F51E0 (our paths start at the object).
/// (F2 part 2) With the path there, the claimed destination moves to its end (or, not adjusted, goes): Generals' move did
/// that in its first update, 86 has none now. Gap: 7EE810
class RA3CreatePathState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3CreatePathState, "RA3CreatePathState" )
public:
	RA3CreatePathState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ), m_adjust( FALSE ) { }
	virtual StateReturnType onEnter() override
	{
		Object *obj = getMachineOwner();
		AIUpdateInterface *ai = obj->getAI();
		if ( ai == nullptr )
			return STATE_FAILURE;
		Coord3D goal = *getMachineGoalPosition();
		Bool adjust = !obj->testStatus( OBJECT_STATUS_PARACHUTING ) && ai->isAllowedToAdjustDestination();
		const Object *goalObj = getMachineGoalObject();
		if ( goalObj && goalObj->getID() == ai->getIgnoredObstacleID() )
			adjust = FALSE;
		if ( ai->getCurLocomotor() && ai->getCurLocomotor()->isUltraAccurate() )
			adjust = FALSE;
		if ( adjust && !obj->testStatus( OBJECT_STATUS_RIDER8 ) )
		{
			if ( !TheAI->pathfinder()->adjustDestination( obj, ai->getLocomotorSet(), &goal ) )
				TheAI->pathfinder()->snapClosestGoalPosition( obj, &goal );
			TheAI->pathfinder()->updateGoal( obj, &goal, TheTerrainLogic->getLayerForDestination( &goal ) );
		}
		ai->requestPath( &goal, adjust );
		ai->friend_startingMove();
		m_adjust = adjust;
		return answer();
	}
	virtual StateReturnType update() override { return answer(); }
	virtual void onExit( StateExitType status ) override { }
protected:
	virtual void crc( Xfer *xfer ) override { }
	virtual void xfer( Xfer *xfer ) override
	{
		// 2: (F2 part 2) whether the destination was adjusted
		XferVersion currentVersion = 2;
		XferVersion version = currentVersion;
		xfer->xferVersion( &version, currentVersion );
		if ( version >= 2 )
			xfer->xferBool( &m_adjust );
	}
	virtual void loadPostProcess() override { }
private:
	/// 7F51E0
	StateReturnType answer()
	{
		Object *obj = getMachineOwner();
		AIUpdateInterface *ai = obj->getAI();
		if ( ai == nullptr )
			return STATE_FAILURE;
		if ( ai->isWaitingForPath() )
			return STATE_CONTINUE;
		Path *path = ai->getPath();
		if ( path == nullptr )
			return STATE_FAILURE;
		if ( m_adjust && path->getLastNode() )
			TheAI->pathfinder()->updateGoal( obj, path->getLastNode()->getPosition(), path->getLastNode()->getLayer() );
		else
			TheAI->pathfinder()->removeGoal( obj );
		return STATE_SUCCESS;
	}
	Bool m_adjust;		///< the destination was adjusted (and claimed)
};
RA3CreatePathState::~RA3CreatePathState() { }

/// (8136B0 / 813800: the bits 0x80000 / 0x100000 of the object's +132) the object may not move: Red Alert 3's statuses
/// IMMOBILE (51) and IMMOBILE_ALLOW_ROTATE (52) (as AIInternalMoveToState's ra3MoveBlocked), or the engine's IMMOBILE
Bool ra3Immobile( const Object *obj )
{
	if ( obj->testStatus( OBJECT_STATUS_IMMOBILE ) )
		return TRUE;
	static const Int immobile = RA3WeaponStatuses::statusIndex( "IMMOBILE" );
	static const Int allowRotate = RA3WeaponStatuses::statusIndex( "IMMOBILE_ALLOW_ROTATE" );
	return ( immobile >= 0 && RA3WeaponStatuses::isOn( obj, immobile ) )
		|| ( allowRotate >= 0 && RA3WeaponStatuses::isOn( obj, allowRotate ) );
}

/// 86 UnitAIMoveOnPathState in 803CB0 (enter 8136B0, update 813800, cleanup 802FD0; round 18 fsm_child.c 4149-4207,
/// 4568-4690, 4690-4760, E1; its conditions 7FDA00 and 7FDEB0(201), both to 83). The move is the AI's (its virtual +604
/// each frame: AIUpdateInterface::setLocomotorGoalPositionOnPath; the locomotor runs in the AI's update); the state
/// watches it:
/// - enter (8136B0): failure while the object may not move (ra3Immobile); the locomotor's start (6FAA30: Loc64 0x2000
///   and +192 cleared; Generals' Locomotor::startMove), the AI's move started (76D470: friend_startingMove), the moving
///   look (model condition 143, MOVING) when further than 5 from the goal and already faster than a quarter of its top
///   speed (78D170), else off (802EE0); the speed (6D9290: the machine's virtual +64 into AI+76; Generals' FAST_AS_POSSIBLE
///   or the formation's), the move sound (80D950), then the arrival check (7F6940): it moves on the frame 86 is entered;
/// - update (813800): with no path, or while it may not move, only goes on (0; with no path 7FDA00 takes it back to 83);
///   else the move, the moving look (off when close enough, stopped (6FB3D0: may not move or blocked frames, AI+400) or
///   with no top speed (777A40)) and 7F6940. It never asks for a path itself: no repath when blocked or when the goal
///   object moved (Generals' AIMoveToState did; the original goes back to 83 by its conditions only);
/// - 7F6940: there when less than the locomotor's close-enough distance is left, or when the path goes on (AI392) further
///   than its speed (Loc+56) and less than two frames are left; a ground mover also within 80 of the path's end
///   (AI virtual +628 taken as isDoingGroundMovement, Generals' place of that check); then the locomotor's goal goes
///   (6FBFD0 -> AI virtual +624: setLocomotorGoalNone; 6FBFD0 not exported, taken as always);
/// - cleanup (802FD0): the moving look off, the path dropped and the move ended (70D440 with no path, 6D9320), the
///   speed cap let go (Loc36 = -1: RA3Push::onMoveStateExit). Ours: the move ended (friend_endingMove) but the path
///   kept: our mover cannot brake without one, dropping it here stopped a unit dead on the frame 7FDEB0 took it back to
///   83 (t12_head: the Hammers 38 apart, not 28; the original brakes 14-15 frames); 85's request replaces it, the
///   root's cleanup (7F6D30) drops it.
/// Stand-ins / gaps: the sound as Generals' Red Alert 3 one; 78D170 /
/// 777A40 without the speed cap (Loc36); 6FB3D0's status 53; Flag_or140 (8136B0, not known); 802FD0's exceptions
/// (status 157 RESET_GOAL_POSITION, 78: not ours), its model conditions 157-159 (BACKING_UP ...), Loc+164 (reverse:
/// not ours) and AI+380
class RA3MoveToGoalOnPathState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3MoveToGoalOnPathState, "RA3MoveToGoalOnPathState" )
public:
	RA3MoveToGoalOnPathState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ) { }
	virtual StateReturnType onEnter() override
	{
		Object *obj = getMachineOwner();
		AIUpdateInterface *ai = obj->getAI();
		if ( ai == nullptr || ra3Immobile( obj ) )
			return STATE_FAILURE;
		Locomotor *loco = ai->getCurLocomotor();
		if ( loco )
			loco->startMove();
		ai->friend_startingMove();
		if ( ai->getPath() )
			ai->setLocomotorGoalPositionOnPath();
		const Coord3D *pos = obj->getPosition();
		const Coord3D *goal = getMachineGoalPosition();
		const Real dz = pos->z - goal->z;
		const Real dy = pos->y - goal->y;
		const Real dx = pos->x - goal->x;
		if ( dz * dz + dy * dy + dx * dx > 25.0f )
		{
			const Real left = leftToGo( ai );
			if ( !stopped( obj, ai ) && loco && currentSpeed( obj ) > ai->getCurLocomotorSpeed() * 0.25f
				&& left > loco->getCloseEnoughDist() )
				obj->setModelConditionState( MODELCONDITION_MOVING );
			else
				obj->clearModelConditionState( MODELCONDITION_MOVING );
		}
		ai->setDesiredSpeed( FAST_AS_POSSIBLE );
		if ( obj->getFormationID() != NO_FORMATION_ID && ai->getGroup() )
			ai->setDesiredSpeed( ai->getGroup()->getSpeed() );
		moveSound( obj );
		return arrival();
	}
	virtual StateReturnType update() override
	{
		Object *obj = getMachineOwner();
		AIUpdateInterface *ai = obj->getAI();
		if ( ai == nullptr || ra3Immobile( obj ) || ai->getPath() == nullptr )
			return STATE_CONTINUE;
		ai->setLocomotorGoalPositionOnPath();
		const Locomotor *loco = ai->getCurLocomotor();
		if ( loco == nullptr || leftToGo( ai ) < loco->getCloseEnoughDist() || stopped( obj, ai )
			|| ai->getCurLocomotorSpeed() == 0.0f )
			obj->clearModelConditionState( MODELCONDITION_MOVING );
		else
			obj->setModelConditionState( MODELCONDITION_MOVING );
		return arrival();
	}
	virtual void onExit( StateExitType status ) override
	{
		Object *obj = getMachineOwner();
		obj->clearModelConditionState( MODELCONDITION_MOVING );
		AIUpdateInterface *ai = obj->getAI();
		if ( ai )
			ai->friend_endingMove();
		RA3Push::onMoveStateExit( obj );
	}
protected:
	virtual void crc( Xfer *xfer ) override { }
	virtual void xfer( Xfer *xfer ) override
	{
		// 2: (F2 part 2) no Generals move inside
		XferVersion currentVersion = 2;
		XferVersion version = currentVersion;
		xfer->xferVersion( &version, currentVersion );
	}
	virtual void loadPostProcess() override { }
private:
	/// 70D500: the way left on the path (Generals' getLocomotorDistanceToGoal); 200 with no path
	static Real leftToGo( AIUpdateInterface *ai )
	{
		return ai->getPath() ? ai->getLocomotorDistanceToGoal() : 200.0f;
	}
	/// Loc+56: the speed it goes now (per frame)
	static Real currentSpeed( const Object *obj )
	{
		return obj->getPhysics() ? obj->getPhysics()->getForwardSpeed2D() : 0.0f;
	}
	/// 6FB3D0: it may not move, or it was blocked (AI+400: the blocked frames)
	static Bool stopped( const Object *obj, const AIUpdateInterface *ai )
	{
		return ra3Immobile( obj ) || ai->getNumFramesBlocked() > 0;
	}
	/// 80D950: the move's start sound (as AIInternalMoveToState::startMoveSound for Red Alert 3)
	static void moveSound( const Object *obj )
	{
		const BodyModuleInterface *body = obj->getBodyModule();
		const AudioEventRTS *start = nullptr;
		if ( body && IS_CONDITION_WORSE( body->getDamageState(), BODY_DAMAGED ) )
			start = RA3SoundSelectorClientUpdate::find( obj, "SoundMoveStartDamaged" );
		if ( start == nullptr )
			start = RA3SoundSelectorClientUpdate::find( obj, "SoundMoveStart" );
		if ( start )
		{
			AudioEventRTS sound( *start );
			sound.setObjectID( obj->getID() );
			TheAudio->addAudioEvent( &sound );
		}
	}
	/// 7F6940
	StateReturnType arrival()
	{
		Object *obj = getMachineOwner();
		AIUpdateInterface *ai = obj->getAI();
		const Locomotor *loco = ai->getCurLocomotor();
		if ( loco == nullptr )
			return STATE_CONTINUE;
		const Real left = leftToGo( ai );
		if ( loco->getCloseEnoughDist() <= left )
		{
			const Real speed = currentSpeed( obj );
			if ( ai->getPathExtraDistance() <= speed || speed + speed <= left )
				return STATE_CONTINUE;
		}
		Path *path = ai->getPath();
		if ( path && ai->isDoingGroundMovement() )
		{
			const Coord3D *end = path->getLastNode() ? path->getLastNode()->getPosition() : getMachineGoalPosition();
			const Real dy = obj->getPosition()->y - end->y;
			const Real dx = obj->getPosition()->x - end->x;
			if ( dy * dy + dx * dx > 6400.0f )
				return STATE_CONTINUE;
		}
		ai->setLocomotorGoalNone();
		return STATE_SUCCESS;
	}
};
RA3MoveToGoalOnPathState::~RA3MoveToGoalOnPathState() { }

/// 87 UnitAIRotateToAngleState (enter 7F73E0, update 7EF130, cleanup 7EF140: none of them in the exports). 7EF130 jumps
/// to 7EF080 (round 17 fresh run b123 yield.c 1961-2000, E1, "UnitAIRotateToAngleState +20"): toward the machine's angle
/// (+84) the AI turns (its virtual +620) while it is more than pi/20 off (0), else the object is set to it (success).
/// The angle is the root's (609A70); 601890 writes it (orders with a facing: AIUpdateInterface_order37*), else it is
/// FLT_MAX. Stand-in: we carry no angle, so success at once (what 7F73E0 is taken to do with FLT_MAX: not seen)
class RA3RotateToAngleState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3RotateToAngleState, "RA3RotateToAngleState" )
public:
	RA3RotateToAngleState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ) { }
	virtual StateReturnType onEnter() override { return STATE_SUCCESS; }
	virtual StateReturnType update() override { return STATE_SUCCESS; }
	virtual void onExit( StateExitType status ) override { }
protected:
	virtual void crc( Xfer *xfer ) override { }
	virtual void xfer( Xfer *xfer ) override
	{
		XferVersion currentVersion = 1;
		XferVersion version = currentVersion;
		xfer->xferVersion( &version, currentVersion );
	}
	virtual void loadPostProcess() override { }
};
RA3RotateToAngleState::~RA3RotateToAngleState() { }

State *makeMoveToGoal( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3UnitMoveToGoalState)( machine, def ); }
State *makeAttemptSkipMove( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3AttemptSkipMoveState)( machine, def ); }
State *makeCreatePath( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3CreatePathState)( machine, def ); }
State *makeMoveToGoalOnPath( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3MoveToGoalOnPathState)( machine, def ); }
State *makeRotateToAngle( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3RotateToAngleState)( machine, def ); }

/// 7FDEB0 with the argument 201 (803CB0's 37 and 86, to 83: the path made again): the object's status 201, which 76F200
/// sets when it finds no way round (its result 2; round 17 fresh check, E1 fsm_frame.c 3997-4119; the condition's own
/// body is not exported: read from the table row and its argument, E2). Ours: RA3PushState::rebuildPath (RA3Push's
/// repath, rules 4 physics), taken here (it lasts to the end of this machine update anyway)
Bool noWayRound( State *state, Int arg )
{
	AIUpdateInterface *ai = state->getMachineOwner() ? state->getMachineOwner()->getAI() : nullptr;
	return ai != nullptr && ai->ra3TakePathRebuild();
}

/// 803CB0's conditions of 37 and 86, in the original's order (C580EC: 7FDA00 -> 83, 7FDEB0(201) -> 83)
const SageFsm::CondDef MOVE_TO_GOAL_CONDS[] =
{
	{ &noPath,     83, 0,   "no path" },
	{ &noWayRound, 83, 201, "no way round (status 201)" },
};

/// 803CB0 MoveToGoalStateMachine (state_defs.tsv b1, the original's order: 104 the default)
const SageFsm::StateDef MOVE_TO_GOAL_ROWS[] =
{
	{ 104, "UnitAIAttemptSkipMoveState", &makeAttemptSkipMove,  0, 87, 83, nullptr, 0, nullptr, 0 },
	{ 83,  "UnitAIStartMoveState",       &makeStartMove,        0, 85, EXIT_MACHINE_WITH_FAILURE, nullptr, 0, nullptr, 0 },
	{ 85,  "UnitAICreatePathState",      &makeCreatePath,       0, 37, EXIT_MACHINE_WITH_FAILURE, nullptr, 0, nullptr, 0 },
	{ 37,  "UnitAIRotateToPathState",    &makeRotateToPath,     0, 86, 86, MOVE_TO_GOAL_CONDS, 2, nullptr, 0 },
	{ 86,  "UnitAIMoveOnPathState",      &makeMoveToGoalOnPath, 0, 87, EXIT_MACHINE_WITH_FAILURE, MOVE_TO_GOAL_CONDS, 2, nullptr, 0 },
	{ 87,  "UnitAIRotateToAngleState",   &makeRotateToAngle,    0, EXIT_MACHINE_WITH_SUCCESS, EXIT_MACHINE_WITH_FAILURE, nullptr, 0, nullptr, 0 },
};
const SageFsm::MachineDef MOVE_TO_GOAL_MACHINE =
{
	"MoveToGoalStateMachine", 0x803CB0, MOVE_TO_GOAL_ROWS,
	(UnsignedShort)( sizeof(MOVE_TO_GOAL_ROWS) / sizeof(MOVE_TO_GOAL_ROWS[0]) )
};

/// (7F23C0) the object's stance is this one (AIUpdateInterface::RA3Stance: the argument). (F1) Only once that stance's
/// idle root is a native state of the machine (F5); until then Idle stays (see RA3UnitIdleState). The rows with it are
/// root rows: the machine is a SageMachine
Bool stanceIs( State *state, Int stance )
{
	const SageMachine *machine = static_cast<const SageMachine *>( state->getMachine() );
	const StateID root = machine->rootForStance( stance );
	if ( root == INVALID_STATE_ID || !machine->isNative( root ) )
		return false;
	const AIUpdateInterface *ai = state->getMachineOwner()->getAI();
	return ai && ai->ra3StancesApply() && ai->getRA3Stance() == stance;
}

/// Idle's conditions, in the original's order (mode 7, 810BD0: the stance of argument 1 first)
const SageFsm::CondDef IDLE_CONDS[] =
{
	{ &stanceIs, RA3States::AGGRESSIVE,  AIUpdateInterface::RA3_STANCE_AGGRESSIVE,    "stance AGGRESSIVE" },
	{ &stanceIs, RA3States::GUARD,       AIUpdateInterface::RA3_STANCE_GUARD,         "stance GUARD" },
	{ &stanceIs, RA3States::HOLD_GROUND, AIUpdateInterface::RA3_STANCE_HOLD_POSITION, "stance HOLD_POSITION" },
	{ &stanceIs, RA3States::HOLD_FIRE,   AIUpdateInterface::RA3_STANCE_HOLD_FIRE,     "stance HOLD_FIRE" },
};

/// what game commands start (SageMachine::enterGameState): their roots are not states of the machine yet (F7 / F8 / F9)
const SageFsm::CommandDef COMMANDS[] =
{
	{ SageFsm::CMD_SPECIAL_POWER, RA3States::DO_SPECIAL_POWER },
	{ SageFsm::CMD_GARRISON,      RA3States::GARRISONED },
	{ SageFsm::CMD_PARACHUTE,     RA3States::PARACHUTE_TO_GROUND },
};

/// a native row: the original's class for that number (param: the Generals AIStateType it stands for, the translation's)
#define NATIVE( state, origClass, make, conds, numConds, flags ) \
	{ ra3Of( state ), origClass, make, (Int)( state ), ra3Of( AI_IDLE ), ra3Of( AI_IDLE ), conds, numConds, nullptr, flags }

/// a native row with a child machine (success and failure the idle state, as NATIVE)
#define NATIVE_CHILD( state, origClass, make, child ) \
	{ ra3Of( state ), origClass, make, (Int)( state ), ra3Of( AI_IDLE ), ra3Of( AI_IDLE ), nullptr, 0, child, 0 }

/// a neutral row: Generals' state of that AIStateType, under Red Alert 3's number, its success and failure as Generals'
#define NEUTRAL( state, success, failure ) \
	{ ra3Of( state ), nullptr, &SageFsm::makeGenerals, (Int)( state ), ra3Of( success ), ra3Of( failure ), nullptr, 0, nullptr, 0 }

/// AIStateMachine's constructor (AIStates.cpp), row for row (the first is the default state); F1: 0, 13, 42 native
/// (their success and failure the original's, mode 7: 0 and 0, as Generals')
const SageFsm::StateDef ROOT_ROWS[] =
{
	NATIVE( AI_IDLE, "UnitAIIdleState", &makeIdle, IDLE_CONDS, 4, SageFsm::SF_IDLE ),
	NEUTRAL( AI_MOVE_TO,                                   AI_IDLE,                     AI_IDLE ),
	// (M3 item 3) 26 native: 803120's child (giving way); its success and failure the original's, 0 and 0
	NATIVE_CHILD( AI_MOVE_OUT_OF_THE_WAY, "UnitAIMoveOutOfTheWayState", &makeMoveOutOfTheWay, &MOVE_OUT_OF_THE_WAY_MACHINE ),
	NEUTRAL( AI_MOVE_AND_TIGHTEN,                          AI_IDLE,                     AI_IDLE ),
	NEUTRAL( AI_MOVE_AWAY_FROM_REPULSORS,                  AI_WANDER_IN_PLACE,          AI_WANDER_IN_PLACE ),
	NEUTRAL( AI_WANDER_IN_PLACE,                           AI_MOVE_AWAY_FROM_REPULSORS, AI_MOVE_AWAY_FROM_REPULSORS ),
	NEUTRAL( AI_ATTACK_MOVE_TO,                            AI_IDLE,                     AI_IDLE ),
	NEUTRAL( AI_ATTACKFOLLOW_WAYPOINT_PATH_AS_TEAM,        AI_IDLE,                     AI_IDLE ),
	NEUTRAL( AI_ATTACKFOLLOW_WAYPOINT_PATH_AS_INDIVIDUALS, AI_IDLE,                     AI_IDLE ),

	NEUTRAL( AI_FOLLOW_WAYPOINT_PATH_AS_TEAM,              AI_IDLE,                     AI_IDLE ),
	NEUTRAL( AI_FOLLOW_WAYPOINT_PATH_AS_INDIVIDUALS,       AI_IDLE,                     AI_IDLE ),
	NEUTRAL( AI_FOLLOW_WAYPOINT_PATH_AS_TEAM_EXACT,        AI_IDLE,                     AI_IDLE ),
	NEUTRAL( AI_FOLLOW_WAYPOINT_PATH_AS_INDIVIDUALS_EXACT, AI_IDLE,                     AI_IDLE ),
	NEUTRAL( AI_FOLLOW_PATH,                               AI_IDLE,                     AI_IDLE ),
	NEUTRAL( AI_FOLLOW_EXITPRODUCTION_PATH,                AI_IDLE,                     AI_IDLE ),
	NEUTRAL( AI_MOVE_AND_EVACUATE,                         AI_IDLE,                     AI_IDLE ),
	NEUTRAL( AI_MOVE_AND_EVACUATE_AND_EXIT,                AI_MOVE_AND_DELETE,          AI_MOVE_AND_DELETE ),
	NEUTRAL( AI_MOVE_AND_DELETE,                           AI_IDLE,                     AI_IDLE ),
	NEUTRAL( AI_WAIT,                                      AI_IDLE,                     AI_IDLE ),
	NEUTRAL( AI_ATTACK_POSITION,                           AI_IDLE,                     AI_IDLE ),
	NEUTRAL( AI_ATTACK_OBJECT,                             AI_IDLE,                     AI_IDLE ),
	NEUTRAL( AI_FORCE_ATTACK_OBJECT,                       AI_IDLE,                     AI_IDLE ),

	NEUTRAL( AI_ATTACK_AND_FOLLOW_OBJECT,                  AI_IDLE,                     AI_IDLE ),
	NEUTRAL( AI_ATTACK_SQUAD,                              AI_IDLE,                     AI_IDLE ),
	NEUTRAL( AI_WANDER,                                    AI_IDLE,                     AI_MOVE_AWAY_FROM_REPULSORS ),
	NEUTRAL( AI_PANIC,                                     AI_IDLE,                     AI_MOVE_AWAY_FROM_REPULSORS ),
	NATIVE( AI_DEAD, "UnitAIDeadState", &makeDead, nullptr, 0, 0 ),
	NEUTRAL( AI_DOCK,                                      AI_IDLE,                     AI_IDLE ),
	NEUTRAL( AI_ENTER,                                     AI_IDLE,                     AI_IDLE ),
	NEUTRAL( AI_EXIT,                                      AI_IDLE,                     AI_IDLE ),
	NEUTRAL( AI_EXIT_INSTANTLY,                            AI_IDLE,                     AI_IDLE ),
	NEUTRAL( AI_GUARD,                                     AI_IDLE,                     AI_IDLE ),
	NEUTRAL( AI_GUARD_TUNNEL_NETWORK,                      AI_IDLE,                     AI_IDLE ),
	NEUTRAL( AI_GUARD_RETALIATE,                           AI_IDLE,                     AI_IDLE ),
	NEUTRAL( AI_HUNT,                                      AI_IDLE,                     AI_IDLE ),
	NEUTRAL( AI_ATTACK_AREA,                               AI_IDLE,                     AI_IDLE ),
	NEUTRAL( AI_FACE_OBJECT,                               AI_IDLE,                     AI_IDLE ),
	NEUTRAL( AI_FACE_POSITION,                             AI_IDLE,                     AI_IDLE ),
	NEUTRAL( AI_PICK_UP_CRATE,                             AI_IDLE,                     AI_IDLE ),

	NEUTRAL( AI_RAPPEL_INTO,                               AI_IDLE,                     AI_IDLE ),
	NATIVE( AI_BUSY, "UnitAIBusyState", &makeBusy, nullptr, 0, SageFsm::SF_BUSY ),
};

/// (F2) mode 7's row 1: UnitAIMoveToGoalState native with its child 803CB0 (its success and failure the original's, 0 and 0)
const SageFsm::StateDef MOVE_TO_GOAL_ROOT_ROW =
	NATIVE_CHILD( AI_MOVE_TO, "UnitAIMoveToGoalState", &makeMoveToGoal, &MOVE_TO_GOAL_MACHINE );
#undef NEUTRAL
#undef NATIVE_CHILD
#undef NATIVE

const SageFsm::MachineDef ROOT =
{
	"RA3Root", 0, ROOT_ROWS, (UnsignedShort)( sizeof(ROOT_ROWS) / sizeof(ROOT_ROWS[0]) )
};

const UnsignedShort ROOT_COUNT = (UnsignedShort)( sizeof(ROOT_ROWS) / sizeof(ROOT_ROWS[0]) );

/// (F2) mode 7 (UnitAIStateMachine, 810BD0): ROOT's rows with 1 native (MOVE_TO_GOAL_ROOT_ROW; filled when the table is
/// registered, buildUnitRoot). The other modes keep 1 neutral: the original's 1 there is another class (mode 0
/// AIStateMachine: AIMoveToState, success and failure 76; the helicopters' and jets' modes: JetAIMoveToGoalState with
/// 812610) or, in 3 (Horde) and the miners' 9 / 10, this same 803CB0 (F2 part 2)
SageFsm::StateDef s_unitRootRows[ sizeof(ROOT_ROWS) / sizeof(ROOT_ROWS[0]) ];
const SageFsm::MachineDef UNIT_ROOT = { "RA3UnitRoot", 0, s_unitRootRows, ROOT_COUNT };

void buildUnitRoot()
{
	for ( UnsignedShort i = 0; i < ROOT_COUNT; ++i )
		s_unitRootRows[i] = ROOT_ROWS[i].id == MOVE_TO_GOAL_ROOT_ROW.id ? MOVE_TO_GOAL_ROOT_ROW : ROOT_ROWS[i];
}

const SageFsm::GameTable s_ra3Table =
{
	OpenCNCRules::RULESET_RA3,
	SageFsm::VARIANT_ANY,								// Red Alert 3 and Uprising
	"Red Alert 3 / Uprising (F1: Idle, Busy, Dead native; M3: MoveOutOfTheWay native; F2: MoveToGoal native in mode 7)",
	{
		&ROOT, &ROOT, &ROOT, &ROOT, &ROOT, &ROOT, &ROOT, &UNIT_ROOT,
		&ROOT, &ROOT, &ROOT, &ROOT, &ROOT, &ROOT, &ROOT, &ROOT,
	},
	&ROOT,															// (no StateMachine given: RA3StateMachine all the same)
	1u << SageFsm::SITE_UNIT,						// (jets: F10; miners: F11)
	&fromGenerals,
	&toGenerals,
	// each stance's idle root (AIUpdateInterface::RA3Stance's order: GUARD, AGGRESSIVE, HOLD_POSITION, HOLD_FIRE)
	{ RA3States::GUARD, RA3States::AGGRESSIVE, RA3States::HOLD_GROUND, RA3States::HOLD_FIRE },
	COMMANDS, (Int)( sizeof(COMMANDS) / sizeof(COMMANDS[0]) ),
	&RA3FsmOrig::s_table,
};

const char *ra3Name( Int mode, StateID id )
{
	return SageFsm::origName( &s_ra3Table, mode, id );
}

/// the copy above against RA3StateMachine's (once, when the table is registered); the number of differences
Int checkNeutral()
{
	Int bad = 0;
	for ( StateID g = 0; g < GENERALS_STATES; ++g )
	{
		const StateID n = fromGenerals( 0, g );
		// (only numbers that map back: RA3States::toGenerals would write a gap note for others)
		if ( n != RA3States::fromGenerals( g ) || toGenerals( 0, n ) != g || RA3States::toGenerals( n ) != g )
		{
			fprintf( stderr, "[fsm] Red Alert 3 neutral table: AIStateType %u -> %u, RA3StateMachine %u\n", (unsigned)g,
				(unsigned)n, (unsigned)RA3States::fromGenerals( g ) );
			++bad;
		}
	}
	const StateID own[] = { EXIT_MACHINE_WITH_SUCCESS, EXIT_MACHINE_WITH_FAILURE, MACHINE_DONE_STATE_ID, INVALID_STATE_ID };
	for ( StateID s : own )
	{
		if ( fromGenerals( 0, s ) != RA3States::fromGenerals( s ) || toGenerals( 0, s ) != RA3States::toGenerals( s ) )
		{
			fprintf( stderr, "[fsm] Red Alert 3 neutral table: machine id %u translated differently\n", (unsigned)s );
			++bad;
		}
	}
	for ( const SageFsm::StateDef &row : ROOT_ROWS )
	{
		if ( row.id != RA3States::fromGenerals( (StateID)row.param ) )
		{
			fprintf( stderr, "[fsm] Red Alert 3 neutral table: row %u is not RA3StateMachine's number for AIStateType %d\n",
				(unsigned)row.id, row.param );
			++bad;
		}
	}
	if ( bad )
		DEBUG_CRASH( ( "the Red Alert 3 neutral table differs from RA3StateMachine in %d places", bad ) );
	return bad;
}

}

//-------------------------------------------------------------------------------------------------
void SageFsm::registerRA3Tables()
{
	checkNeutral();
	buildUnitRoot();
	registerGame( &s_ra3Table );
}
