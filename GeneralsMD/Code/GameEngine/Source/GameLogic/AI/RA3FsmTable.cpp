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
// round 15 b2 state tables), which also names the states in logs and -dumpFsmTables.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameLogic/SageFsm.h"

#include "Common/RA3Game.h"
#include "GameLogic/RA3StateMachine.h"	// (only to check the copy of its translation)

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

/// a neutral row: Generals' state of that AIStateType, under Red Alert 3's number, its success and failure as Generals'
#define NEUTRAL( state, success, failure ) \
	{ ra3Of( state ), nullptr, &SageFsm::makeGenerals, (Int)( state ), ra3Of( success ), ra3Of( failure ), nullptr, 0, nullptr, 0 }

/// AIStateMachine's constructor (AIStates.cpp), row for row: the first is the default state
const SageFsm::StateDef NEUTRAL_ROWS[] =
{
	NEUTRAL( AI_IDLE,                                      AI_IDLE,                     AI_IDLE ),
	NEUTRAL( AI_MOVE_TO,                                   AI_IDLE,                     AI_IDLE ),
	NEUTRAL( AI_MOVE_OUT_OF_THE_WAY,                       AI_IDLE,                     AI_IDLE ),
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
	NEUTRAL( AI_DEAD,                                      AI_IDLE,                     AI_IDLE ),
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
	NEUTRAL( AI_BUSY,                                      AI_IDLE,                     AI_IDLE ),
};
#undef NEUTRAL

const SageFsm::MachineDef NEUTRAL_ROOT =
{
	"RA3Neutral", 0, NEUTRAL_ROWS, (UnsignedShort)( sizeof(NEUTRAL_ROWS) / sizeof(NEUTRAL_ROWS[0]) )
};

const SageFsm::GameTable s_ra3Table =
{
	OpenCNCRules::RULESET_RA3,
	SageFsm::VARIANT_ANY,								// Red Alert 3 and Uprising
	"Red Alert 3 / Uprising (F0: neutral)",
	{
		&NEUTRAL_ROOT, &NEUTRAL_ROOT, &NEUTRAL_ROOT, &NEUTRAL_ROOT, &NEUTRAL_ROOT, &NEUTRAL_ROOT, &NEUTRAL_ROOT, &NEUTRAL_ROOT,
		&NEUTRAL_ROOT, &NEUTRAL_ROOT, &NEUTRAL_ROOT, &NEUTRAL_ROOT, &NEUTRAL_ROOT, &NEUTRAL_ROOT, &NEUTRAL_ROOT, &NEUTRAL_ROOT,
	},
	&NEUTRAL_ROOT,											// (no StateMachine given: RA3StateMachine all the same)
	1u << SageFsm::SITE_UNIT,						// (jets: F10; miners: F11)
	&fromGenerals,
	&toGenerals,
	{ INVALID_STATE_ID, INVALID_STATE_ID, INVALID_STATE_ID, INVALID_STATE_ID },	// (stances: the engine's, as before)
	nullptr, 0,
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
	for ( const SageFsm::StateDef &row : NEUTRAL_ROWS )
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
	registerGame( &s_ra3Table );
}
