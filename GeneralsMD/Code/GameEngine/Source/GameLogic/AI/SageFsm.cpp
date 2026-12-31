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

// SageFsm.cpp -- see SageFsm.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/LogicSwitch.h"

#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/SageFsm.h"

#include "Common/GameState.h"
#include "Common/CustomSageRules.h"
#include "Common/RA3Game.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/Module/RA3EmotionTrackerUpdate.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/Squad.h"

#include <float.h>
#include <map>
#include <set>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace
{

std::vector<const SageFsm::GameTable *> s_tables;
Bool s_registered = false;

/// the live root machines by their object (xferCRC goes through the objects in the logic's order and asks this)
std::map<const Object *, SageMachine *> s_machines;

const Bool s_log = getenv( "CSE_FSM_LOG" ) != nullptr && getenv( "CSE_FSM_LOG" )[0] == '1';
Bool s_crcOff = false;
std::set<StateID> s_only;

/// (CSE_FSM_LOG) the table condition that fired last
const SageFsm::CondDef *s_condFired = nullptr;

void ensureRegistered()
{
	if ( s_registered )
		return;
	s_registered = true;
	SageFsm::registerRA3Tables();
	// (C&C 3 / Kane's Wrath: their registerCC3Tables / registerKWTables here when they come)
}

void addMachine( const Object *owner, SageMachine *machine )
{
	if ( owner )
		s_machines[owner] = machine;
}

void removeMachine( const Object *owner, SageMachine *machine )
{
	std::map<const Object *, SageMachine *>::iterator it = s_machines.find( owner );
	if ( it != s_machines.end() && it->second == machine )
		s_machines.erase( it );
}

/// the StateMachine condition calling a table's: userData is the CondDef
Bool condTrampoline( State *state, void *userData )
{
	const SageFsm::CondDef *cond = static_cast<const SageFsm::CondDef *>( userData );
	const Bool yes = cond->test( state, cond->arg );
	if ( yes )
		s_condFired = cond;
	return yes;
}

/// a row's state and its conditions (terminated as StateMachine::defineState wants them); nullptr: none made.
/// (F1) CSE_FSM_ONLY: a native row of a root state not listed is built as the neutral one (Generals' class of its param,
/// without its conditions; in a child machine: a gap)
State *makeRow( StateMachine *machine, const SageFsm::MachineDef *def, const SageFsm::StateDef &row,
	std::vector<StateConditionInfo> &conds, Bool root )
{
	if ( SageFsm::rowNative( row ) && !SageFsm::onlyNative( row.id ) )
	{
		State *neutral = root ? SageFsm::makeGenerals( machine, row ) : SageFsm::makeGap( machine, row );
		if ( neutral )
			return neutral;
	}
	State *state = row.make ? row.make( machine, row ) : nullptr;
	if ( state == nullptr )
	{
		DEBUG_CRASH( ( "SageFsm: machine %s, state %u: its factory made no state", def->name, (unsigned)row.id ) );
		fprintf( stderr, "[fsm] machine %s, state %u: no state made (the row is left out)\n", def->name, (unsigned)row.id );
		return nullptr;
	}
	for ( UnsignedByte i = 0; i < row.numConds; ++i )
		conds.push_back( StateConditionInfo( &condTrampoline, row.conds[i].to, const_cast<SageFsm::CondDef *>( &row.conds[i] ) ) );
	if ( !conds.empty() )
		conds.push_back( StateConditionInfo( nullptr, 0, nullptr ) );
	return state;
}

/// (SageMachine) the root machine by 1.12's AIStateMachine. CSE_RA3_ROOT_MACHINE_OLD=1, and Command & Conquer 3's games: SageAIStateMachine's
Bool runsAs112()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_ROOT_MACHINE_OLD");
	return Sage::isRedAlert3Family() && RA3Pathfinder::ra3Rules4Game() && !( old != nullptr && old[0] == '1' );
}

/// the state of the row with this number (nullptr: none)
State *stateOf( const SageFsm::MachineDef *def, const std::vector<State *> &states, StateID id )
{
	if ( def == nullptr || id == INVALID_STATE_ID )
		return nullptr;
	for ( UnsignedShort i = 0; i < def->count && i < states.size(); ++i )
		if ( def->rows[i].id == id )
			return states[i];
	return nullptr;
}

const SageFsm::StateDef *rowOf( const SageFsm::MachineDef *def, StateID id )
{
	if ( def == nullptr )
		return nullptr;
	for ( UnsignedShort i = 0; i < def->count; ++i )
		if ( def->rows[i].id == id )
			return &def->rows[i];
	return nullptr;
}

/// (F2 part 3, IDA round 19 19.6.3.1) a number a row goes to that is none of the machine's rows, nor a machine exit,
/// the reset, 999998 or 999999 (609B20: 999998 is not looked up, 999999 is the default state, any other is looked up
/// in the machine's own table)
Bool undefinedTarget( const SageFsm::MachineDef *def, StateID id )
{
	return id != EXIT_MACHINE_WITH_SUCCESS && id != EXIT_MACHINE_WITH_FAILURE && id != SageFsm::RESET_MACHINE &&
		id != MACHINE_DONE_STATE_ID && id != INVALID_STATE_ID && rowOf( def, id ) == nullptr;
}

/// (F2 part 3) CSE_RA3_UNDEFINED_STATE_OLD=1: such a number is the machine's end with success (as F2 part 2 took
/// 802830 Exact's 84)
Bool undefinedOld()
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_UNDEFINED_STATE_OLD") && CSE_LOGIC_ENV("CSE_RA3_UNDEFINED_STATE_OLD")[0] == '1';
	return old;
}

/// a row of the machine goes to SageFsm::RESET_MACHINE (its success, failure or a condition)
Bool goesToReset( const SageFsm::MachineDef *def )
{
	for ( UnsignedShort i = 0; def && i < def->count; ++i )
	{
		const SageFsm::StateDef &row = def->rows[i];
		if ( row.onSuccess == SageFsm::RESET_MACHINE || row.onFailure == SageFsm::RESET_MACHINE )
			return true;
		for ( UnsignedByte c = 0; c < row.numConds; ++c )
			if ( row.conds[c].to == SageFsm::RESET_MACHINE )
				return true;
	}
	return false;
}

/// the gap log, once for each machine and number
void noteGap( const SageFsm::StateDef &def, StateMachine *machine )
{
	static std::set<std::pair<const SageFsm::StateDef *, StateID> > s_written;
	if ( !RA3Game::gapLogging() || !s_written.insert( std::make_pair( &def, def.id ) ).second )
		return;
	char what[128];
	snprintf( what, sizeof(what), "state %u (%s) has no class yet: idle instead", (unsigned)def.id,
		def.origClass ? def.origClass : "?" );
	const Object *obj = machine ? machine->getOwner() : nullptr;
	RA3Game::gapNote( "rule", what, obj ? obj->getTemplate()->getName().str() : "SageFsm" );
}

}

//-------------------------------------------------------------------------------------------------
// the tables
//-------------------------------------------------------------------------------------------------
void SageFsm::registerGame( const GameTable *table )
{
	if ( table == nullptr )
		return;
	for ( size_t i = 0; i < s_tables.size(); ++i )
		if ( s_tables[i] == table )
			return;
	s_tables.push_back( table );
}

//-------------------------------------------------------------------------------------------------
const SageFsm::GameTable *SageFsm::tableFor( CustomSageRules::RuleSet ruleSet, Int variant )
{
	ensureRegistered();
	for ( size_t i = 0; i < s_tables.size(); ++i )
		if ( s_tables[i]->ruleSet == ruleSet && s_tables[i]->variant == variant )
			return s_tables[i];
	for ( size_t i = 0; i < s_tables.size(); ++i )
		if ( s_tables[i]->ruleSet == ruleSet && s_tables[i]->variant == VARIANT_ANY )
			return s_tables[i];
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
void SageFsm::startGame( Bool networkGame )
{
	s_crcOff = false;
	s_only.clear();
	const char *crcOff = getenv( "CSE_FSM_CRC_OFF" );
	const char *only = getenv( "CSE_FSM_ONLY" );
	if ( networkGame )
	{
		if ( ( crcOff && crcOff[0] ) || ( only && only[0] ) )
			fprintf( stderr, "[fsm] CSE_FSM_CRC_OFF / CSE_FSM_ONLY ignored in a network game\n" );
	}
	else
	{
		s_crcOff = crcOff != nullptr && crcOff[0] == '1';
		if ( only && only[0] )
		{
			char buf[512];
			strncpy( buf, only, sizeof(buf) - 1 );
			buf[sizeof(buf) - 1] = 0;
			for ( char *tok = strtok( buf, ", ;" ); tok; tok = strtok( nullptr, ", ;" ) )
				s_only.insert( (StateID)strtoul( tok, nullptr, 10 ) );
		}
	}
	if ( CustomSageRules::has( CustomSageRules::FEATURE_RA3_STATE_MACHINE ) )
	{
		const GameTable *t = CustomSageRules::fsmTable( nullptr );
		fprintf( stderr, "[fsm] on: table %s%s%s%s\n", t ? t->name : "none (the engine's machines)",
			s_crcOff ? "; the state paths are not in the CRC (CSE_FSM_CRC_OFF)" : "",
			s_only.empty() ? "" : "; CSE_FSM_ONLY given (F0: no native rows yet, all neutral)",
			s_log ? "; CSE_FSM_LOG" : "" );
	}
}

//-------------------------------------------------------------------------------------------------
AIStateMachine *SageFsm::makeMachine( const GameTable *table, Site site, Object *owner, Int mode, AsciiString name )
{
	if ( table == nullptr || owner == nullptr || site < 0 || site >= SITE_COUNT || ( table->sites & ( 1u << site ) ) == 0 )
		return nullptr;
	const MachineDef *root = ( mode >= 0 && mode < MODE_COUNT ) ? table->root[mode] : table->rootOtherMode;
	if ( root == nullptr || root->count == 0 )
		return nullptr;
	return newInstance( SageMachine )( owner, table, mode, root, name );
}

//-------------------------------------------------------------------------------------------------
void SageFsm::xferCRC( Xfer *xfer )
{
	// (nothing when fsm is off or there is no SageMachine: every other game's CRC stays as it was)
	if ( !CustomSageRules::has( CustomSageRules::FEATURE_RA3_STATE_MACHINE ) || s_crcOff || s_machines.empty() || TheGameLogic == nullptr )
		return;
	AsciiString marker = "MARKER:SageFsm";
	xfer->xferAsciiString( &marker );
	for ( Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject() )
	{
		std::map<const Object *, SageMachine *>::const_iterator it = s_machines.find( obj );
		if ( it == s_machines.end() )
			continue;
		StateID ids[MAX_PATH_DEPTH];
		const Int n = it->second->getPath( ids, MAX_PATH_DEPTH );
		ObjectID id = obj->getID();
		xfer->xferObjectID( &id );
		UnsignedByte depth = (UnsignedByte)n;
		xfer->xferUnsignedByte( &depth );
		for ( Int i = 0; i < n; ++i )
			xfer->xferUnsignedInt( &ids[i] );
	}
}

//-------------------------------------------------------------------------------------------------
Bool SageFsm::describeObject( const Object *obj, char *buf, Int size )
{
	std::map<const Object *, SageMachine *>::const_iterator it = s_machines.find( obj );
	if ( it == s_machines.end() || buf == nullptr || size <= 0 )
		return false;
	it->second->describePath( buf, size );
	return true;
}

//-------------------------------------------------------------------------------------------------
const char *SageFsm::origName( const GameTable *table, Int mode, StateID id )
{
	if ( table == nullptr || table->orig == nullptr || mode < 0 || mode >= MODE_COUNT )
		return "";
	const OrigTable &o = *table->orig;
	const Int m = o.modeMachine[mode];
	if ( m < 0 || m >= o.numMachines )
		return "";
	const OrigMachine &om = o.machines[m];
	for ( Int i = 0; i < om.numRows; ++i )
		if ( o.rows[om.firstRow + i].id == id )
			return o.rows[om.firstRow + i].cls;
	return "";
}

//-------------------------------------------------------------------------------------------------
Bool SageFsm::onlyNative( StateID root )
{
	// (rules 4, M3 item 3) CSE_RA3_YIELD_OLD=1 (one machine only): Red Alert 3's root state 26 (UnitAIMoveOutOfTheWayState)
	// as Generals' (its temporary state, back to the old state after)
	const Bool yieldOld = CSE_LOGIC_ENV("CSE_RA3_YIELD_OLD") && CSE_LOGIC_ENV("CSE_RA3_YIELD_OLD")[0] == '1';
	if ( yieldOld && root == 26 )
		return false;
	return s_only.empty() || s_only.count( root ) != 0;
}

//-------------------------------------------------------------------------------------------------
Bool SageFsm::rowNative( const StateDef &row )
{
	return row.make != nullptr && row.make != &makeGenerals && row.make != &makeGap;
}

//-------------------------------------------------------------------------------------------------
static Int s_commandArg = 0;	///< (F7) setCommandArg: read at once by the state entered (not saved)

void SageFsm::setCommandArg( Int arg ) { s_commandArg = arg; }

Int SageFsm::takeCommandArg()
{
	const Int arg = s_commandArg;
	s_commandArg = 0;
	return arg;
}

//-------------------------------------------------------------------------------------------------
Bool SageFsm::nativeRow( const Object *obj, StateID id )
{
	std::map<const Object *, SageMachine *>::const_iterator it = s_machines.find( obj );
	return it != s_machines.end() && it->second->isNative( id );
}

//-------------------------------------------------------------------------------------------------
Bool SageFsm::restOf112()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_FSM_REST_OLD");
	return runsAs112() && !( old != nullptr && old[0] == '1' );
}

//-------------------------------------------------------------------------------------------------
Bool SageFsm::rootIsRunning( const AIUpdateInterface *ai )
{
	const SageAIStateMachine *root = ai != nullptr ? dynamic_cast<const SageAIStateMachine *>( ai->getRootStateMachine() ) : nullptr;
	return root != nullptr && root->isRunning();
}

//-------------------------------------------------------------------------------------------------
void SageFsm::ra3SetObjectMachine( const Object *obj, AIStateMachine *machine )
{
	if ( SageMachine *m = dynamic_cast<SageMachine *>( machine ) )
		addMachine( obj, m );
}


//-------------------------------------------------------------------------------------------------
// -dumpFsmTables
//-------------------------------------------------------------------------------------------------
namespace
{

void dumpMachine( FILE *f, const SageFsm::MachineDef *def, std::set<const SageFsm::MachineDef *> &done )
{
	if ( def == nullptr || !done.insert( def ).second )
		return;
	fprintf( f, "machine\t%s\torig=%06X\tstates=%u\n", def->name, def->origCtor, (unsigned)def->count );
	for ( UnsignedShort i = 0; i < def->count; ++i )
	{
		const SageFsm::StateDef &r = def->rows[i];
		char make[96];
		if ( r.make == &SageFsm::makeGenerals )
			snprintf( make, sizeof(make), "generals:%s", SageFsm::generalsClassName( r.param ) );
		else if ( r.make == &SageFsm::makeGap )
			snprintf( make, sizeof(make), "gap" );
		else
			snprintf( make, sizeof(make), "native:%s", r.origClass ? r.origClass : "?" );
		fprintf( f, "state\t%s\t%u\tsuccess=%u\tfailure=%u\tclass=%s\tmake=%s\tchild=%s\tflags=%u\n", def->name,
			(unsigned)r.id, (unsigned)r.onSuccess, (unsigned)r.onFailure, r.origClass ? r.origClass : "-", make,
			r.child ? r.child->name : "-", (unsigned)r.flags );
		for ( UnsignedByte c = 0; c < r.numConds; ++c )
			fprintf( f, "cond\t%s\t%u\tto=%u\targ=%d\tname=%s\n", def->name, (unsigned)r.id, (unsigned)r.conds[c].to,
				r.conds[c].arg, r.conds[c].name ? r.conds[c].name : "-" );
	}
	for ( UnsignedShort i = 0; i < def->count; ++i )
		dumpMachine( f, def->rows[i].child, done );
}

void dumpOrig( FILE *f, const SageFsm::OrigTable &o )
{
	fprintf( f, "orig\t%s\tmachines=%d\tstates=%d\tconds=%d\n", o.source, o.numMachines, o.numRows, o.numConds );
	for ( Int m = 0; m < SageFsm::MODE_COUNT; ++m )
		fprintf( f, "omode\t%d\t%s\t%s\n", m, o.modeName[m] ? o.modeName[m] : "",
			o.modeMachine[m] >= 0 ? o.machines[o.modeMachine[m]].name : "-" );
	for ( Int m = 0; m < o.numMachines; ++m )
	{
		const SageFsm::OrigMachine &om = o.machines[m];
		fprintf( f, "omachine\t%s\tcontext=%s\tctor=%06X\tbase=%06X\tstates=%u\n", om.name, om.context, om.ctor, om.baseCtor,
			(unsigned)om.numRows );
		for ( Int i = 0; i < om.numRows; ++i )
		{
			const SageFsm::OrigRow &r = o.rows[om.firstRow + i];
			fprintf( f, "ostate\t%s\t%u\tsuccess=%u\tfailure=%u\tclass=%s\tchild=%06X\n", om.name, (unsigned)r.id,
				(unsigned)r.onSuccess, (unsigned)r.onFailure, r.cls, r.childCtor );
			for ( Int c = 0; c < r.numConds; ++c )
			{
				const SageFsm::OrigCond &oc = o.conds[r.firstCond + c];
				fprintf( f, "ocond\t%s\t%u\tto=%u\targ=%d\tfn=%06X\tword3=%08X\n", om.name, (unsigned)r.id, (unsigned)oc.to,
					oc.arg, oc.fn, oc.word3 );
			}
		}
	}
}

}

void SageFsm::dumpTables( const char *path )
{
	ensureRegistered();
	FILE *f = ( path && path[0] ) ? fopen( path, "w" ) : stdout;
	if ( f == nullptr )
	{
		fprintf( stderr, "[fsm] -dumpFsmTables: cannot write %s\n", path );
		return;
	}
	fprintf( f, "# CustomSageEngine SageFsm tables (-dumpFsmTables, format 1): %d table(s); tools/ra3/fsmtable_check.py\n", (Int)s_tables.size() );
	for ( size_t t = 0; t < s_tables.size(); ++t )
	{
		const GameTable &g = *s_tables[t];
		fprintf( f, "table\t%s\truleset=%d:%s\tvariant=%d\tsites=%u\tcommands=%d\n", g.name, (Int)g.ruleSet,
			CustomSageRules::ruleSetName( g.ruleSet ), g.variant, g.sites, g.numCommands );
		for ( Int m = 0; m < MODE_COUNT; ++m )
		{
			const Int om = g.orig ? g.orig->modeMachine[m] : -1;
			fprintf( f, "mode\t%d\t%s\torig=%s\n", m, g.root[m] ? g.root[m]->name : "-",
				om >= 0 ? g.orig->machines[om].name : "-" );
		}
		fprintf( f, "mode\tother\t%s\torig=-\n", g.rootOtherMode ? g.rootOtherMode->name : "-" );
		fprintf( f, "stance\t%u\t%u\t%u\t%u\n", (unsigned)g.stanceIdle[0], (unsigned)g.stanceIdle[1], (unsigned)g.stanceIdle[2],
			(unsigned)g.stanceIdle[3] );
		for ( Int c = 0; c < g.numCommands; ++c )
			fprintf( f, "command\t%d\t%u\n", g.commands[c].command, (unsigned)g.commands[c].root );
		// the translation, for each mode with a root (Generals' AIStateType -> the machine's number -> back)
		for ( Int m = 0; m < MODE_COUNT; ++m )
		{
			if ( g.root[m] == nullptr || g.fromGenerals == nullptr )
				continue;
			fprintf( f, "xlat\t%d", m );
			for ( StateID a = 0; a <= (StateID)AI_GUARD_RETALIATE; ++a )
			{
				const StateID s = g.fromGenerals( m, a );
				fprintf( f, "\t%u=%u", (unsigned)a, (unsigned)s );
			}
			fprintf( f, "\n" );
		}
		std::set<const MachineDef *> done;
		for ( Int m = 0; m < MODE_COUNT; ++m )
			dumpMachine( f, g.root[m], done );
		dumpMachine( f, g.rootOtherMode, done );
		if ( g.orig )
			dumpOrig( f, *g.orig );
	}
	fprintf( f, "end\n" );
	if ( f != stdout )
		fclose( f );
	else
		fflush( f );
}

//-------------------------------------------------------------------------------------------------
// the rows' factories
//-------------------------------------------------------------------------------------------------
State *SageFsm::makeGenerals( StateMachine *m, const StateDef &def )
{
	// SageAIStates.h's classes; Generals' where it has none yet
	switch ( def.param )
	{
	case AI_IDLE:																			return newInstance(SageAIIdleState)( m, SageAIIdleState::LOOK_FOR_TARGETS );
	case AI_MOVE_TO:																	return newInstance(SageAIMoveToState)( m );
	case AI_MOVE_OUT_OF_THE_WAY:											return newInstance(SageAIMoveOutOfTheWayState)( m );
	case AI_MOVE_AND_TIGHTEN:													return newInstance(SageAIMoveAndTightenState)( m );
	case AI_MOVE_AWAY_FROM_REPULSORS:									return newInstance(SageAIMoveAwayFromRepulsorsState)( m );
	case AI_WANDER_IN_PLACE:													return newInstance(SageAIWanderInPlaceState)( m );
	case AI_ATTACK_MOVE_TO:														return newInstance(SageAIAttackMoveToState)( m );
	case AI_ATTACKFOLLOW_WAYPOINT_PATH_AS_TEAM:				return newInstance(SageAIAttackFollowWaypointPathState)( m, true );
	case AI_ATTACKFOLLOW_WAYPOINT_PATH_AS_INDIVIDUALS:	return newInstance(SageAIAttackFollowWaypointPathState)( m, false );
	case AI_FOLLOW_WAYPOINT_PATH_AS_TEAM:							return newInstance(SageAIFollowWaypointPathState)( m, true );
	case AI_FOLLOW_WAYPOINT_PATH_AS_INDIVIDUALS:			return newInstance(SageAIFollowWaypointPathState)( m, false );
	case AI_FOLLOW_WAYPOINT_PATH_AS_TEAM_EXACT:				return newInstance(SageAIFollowWaypointPathExactState)( m, true );
	case AI_FOLLOW_WAYPOINT_PATH_AS_INDIVIDUALS_EXACT:	return newInstance(SageAIFollowWaypointPathExactState)( m, false );
	case AI_FOLLOW_PATH:															return newInstance(SageAIFollowPathState)( m );
	case AI_FOLLOW_EXITPRODUCTION_PATH:								return newInstance(SageAIFollowPathState)( m );
	case AI_MOVE_AND_EVACUATE:												return newInstance(SageAIMoveAndEvacuateState)( m );
	case AI_MOVE_AND_EVACUATE_AND_EXIT:								return newInstance(SageAIMoveAndEvacuateState)( m );
	case AI_MOVE_AND_DELETE:													return newInstance(SageAIMoveAndDeleteState)( m );
	case AI_WAIT:																			return newInstance(SageAIWaitState)( m );
	case AI_ATTACK_POSITION:													return newInstance(SageAIAttackState)( m, false, false, false, nullptr );
	case AI_ATTACK_OBJECT:														return newInstance(SageAIAttackState)( m, false, true, false, nullptr );
	case AI_FORCE_ATTACK_OBJECT:											return newInstance(SageAIAttackState)( m, false, true, true, nullptr );
	case AI_ATTACK_AND_FOLLOW_OBJECT:									return newInstance(SageAIAttackState)( m, true, true, false, nullptr );
	case AI_ATTACK_SQUAD:															return newInstance(SageAIAttackSquadState)( m, nullptr );
	case AI_WANDER:																		return newInstance(SageAIWanderState)( m );
	case AI_PANIC:																		return newInstance(SageAIPanicState)( m );
	case AI_DEAD:																			return newInstance(SageAIDeadState)( m );
	case AI_DOCK:																			return newInstance(SageAIDockState)( m );
	case AI_ENTER:																		return newInstance(SageAIEnterState)( m );
	case AI_EXIT:																			return newInstance(SageAIExitState)( m );
	case AI_EXIT_INSTANTLY:														return newInstance(SageAIExitInstantlyState)( m );
	case AI_GUARD:																		return newInstance(SageAIGuardState)( m );
	case AI_GUARD_TUNNEL_NETWORK:											return newInstance(SageAITunnelNetworkGuardState)( m );
	case AI_GUARD_RETALIATE:													return newInstance(SageAIGuardRetaliateState)( m );
	case AI_HUNT:																			return newInstance(SageAIHuntState)( m );
	case AI_ATTACK_AREA:															return newInstance(SageAIAttackAreaState)( m );
	case AI_FACE_OBJECT:															return newInstance(SageAIFaceState)( m, true );
	case AI_FACE_POSITION:														return newInstance(SageAIFaceState)( m, false );
	case AI_PICK_UP_CRATE:														return newInstance(SageAIPickUpCrateState)( m );
	case AI_RAPPEL_INTO:															return newInstance(SageAIRappelState)( m );
	case AI_BUSY:																			return newInstance(SageAIBusyState)( m );
	}
	// (AI_GET_REPAIRED, AI_HACK_INTERNET, AI_COMBATDROP: not states of AIStateMachine, but of other modules' machines)
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
const char *SageFsm::generalsClassName( Int aiStateType )
{
	switch ( aiStateType )
	{
	case AI_IDLE: return "AIIdleState";
	case AI_MOVE_TO: return "AIMoveToState";
	case AI_MOVE_OUT_OF_THE_WAY: return "AIMoveOutOfTheWayState";
	case AI_MOVE_AND_TIGHTEN: return "AIMoveAndTightenState";
	case AI_MOVE_AWAY_FROM_REPULSORS: return "AIMoveAwayFromRepulsorsState";
	case AI_WANDER_IN_PLACE: return "AIWanderInPlaceState";
	case AI_ATTACK_MOVE_TO: return "AIAttackMoveToState";
	case AI_ATTACKFOLLOW_WAYPOINT_PATH_AS_TEAM: return "AIAttackFollowWaypointPathState(team)";
	case AI_ATTACKFOLLOW_WAYPOINT_PATH_AS_INDIVIDUALS: return "AIAttackFollowWaypointPathState";
	case AI_FOLLOW_WAYPOINT_PATH_AS_TEAM: return "AIFollowWaypointPathState(team)";
	case AI_FOLLOW_WAYPOINT_PATH_AS_INDIVIDUALS: return "AIFollowWaypointPathState";
	case AI_FOLLOW_WAYPOINT_PATH_AS_TEAM_EXACT: return "AIFollowWaypointPathExactState(team)";
	case AI_FOLLOW_WAYPOINT_PATH_AS_INDIVIDUALS_EXACT: return "AIFollowWaypointPathExactState";
	case AI_FOLLOW_PATH: return "AIFollowPathState";
	case AI_FOLLOW_EXITPRODUCTION_PATH: return "AIFollowPathState(exit production)";
	case AI_MOVE_AND_EVACUATE: return "AIMoveAndEvacuateState";
	case AI_MOVE_AND_EVACUATE_AND_EXIT: return "AIMoveAndEvacuateState(and exit)";
	case AI_MOVE_AND_DELETE: return "AIMoveAndDeleteState";
	case AI_WAIT: return "AIWaitState";
	case AI_ATTACK_POSITION: return "AIAttackState(position)";
	case AI_ATTACK_OBJECT: return "AIAttackState(object)";
	case AI_FORCE_ATTACK_OBJECT: return "AIAttackState(force)";
	case AI_ATTACK_AND_FOLLOW_OBJECT: return "AIAttackState(follow)";
	case AI_ATTACK_SQUAD: return "AIAttackSquadState";
	case AI_WANDER: return "AIWanderState";
	case AI_PANIC: return "AIPanicState";
	case AI_DEAD: return "AIDeadState";
	case AI_DOCK: return "AIDockState";
	case AI_ENTER: return "AIEnterState";
	case AI_EXIT: return "AIExitState";
	case AI_EXIT_INSTANTLY: return "AIExitInstantlyState";
	case AI_GUARD: return "AIGuardState";
	case AI_GUARD_TUNNEL_NETWORK: return "AITunnelNetworkGuardState";
	case AI_GUARD_RETALIATE: return "AIGuardRetaliateState";
	case AI_HUNT: return "AIHuntState";
	case AI_ATTACK_AREA: return "AIAttackAreaState";
	case AI_FACE_OBJECT: return "AIFaceState(object)";
	case AI_FACE_POSITION: return "AIFaceState(position)";
	case AI_PICK_UP_CRATE: return "AIPickUpCrateState";
	case AI_RAPPEL_INTO: return "AIRappelState";
	case AI_BUSY: return "AIBusyState";
	}
	return "";
}

//-------------------------------------------------------------------------------------------------
State *SageFsm::makeGap( StateMachine *machine, const StateDef &def )
{
	return newInstance(SageGapState)( machine, def );
}

//-------------------------------------------------------------------------------------------------
// SageMachine
//-------------------------------------------------------------------------------------------------
SageMachine::SageMachine( Object *owner, const SageFsm::GameTable *table, Int mode, const SageFsm::MachineDef *root,
	AsciiString name ) : SageAIStateMachine( owner, name )
{
	m_table = table;
	m_root = root;
	m_mode = mode;
	m_halted = false;
	m_logged[0] = 0;
	m_ra3OreNode = INVALID_ID;
	m_ra3HasAdjust = FALSE;
	m_ra3AdjustFrom.zero();
	m_ra3AdjustTo.zero();
	m_keptGoalObject = INVALID_ID;
	m_keptGoalPosition.zero();

	// in the table's order: the first is the default state
	m_states.reserve( root->count );
	for ( UnsignedShort i = 0; i < root->count; ++i )
	{
		const SageFsm::StateDef &row = root->rows[i];
		std::vector<StateConditionInfo> conds;
		State *state = makeRow( this, root, row, conds, true );
		m_states.push_back( state );
		if ( state )
			defineState( row.id, state, row.onSuccess, row.onFailure, conds.empty() ? nullptr : &conds[0] );
	}
	if ( goesToReset( root ) )
		defineState( SageFsm::RESET_MACHINE, newInstance(SageResetState)( this ), INVALID_STATE_ID, INVALID_STATE_ID );
	addMachine( owner, this );
}

//-------------------------------------------------------------------------------------------------
SageMachine::~SageMachine()
{
	removeMachine( getOwner(), this );
}

//-------------------------------------------------------------------------------------------------
StateID SageMachine::machineStateFor( StateID aiStateType ) const
{
	return m_table->fromGenerals ? m_table->fromGenerals( m_mode, aiStateType ) : aiStateType;
}

//-------------------------------------------------------------------------------------------------
StateID SageMachine::aiStateTypeOf( StateID machineState ) const
{
	return m_table->toGenerals ? m_table->toGenerals( m_mode, machineState ) : machineState;
}

//-------------------------------------------------------------------------------------------------
Int SageMachine::getPath( StateID *ids, Int max ) const
{
	if ( ids == nullptr || max <= 0 )
		return 0;
	const StateID rootId = getCurrentStateID();
	if ( rootId == INVALID_STATE_ID )
		return 0;
	Int n = 0;
	ids[n++] = rootId;
	State *state = stateOf( m_root, m_states, rootId );
	while ( n < max )
	{
		SageState *sage = dynamic_cast<SageState *>( state );
		SageChildMachine *child = sage ? sage->getChild() : nullptr;
		if ( child == nullptr )
			break;
		const StateID id = child->getCurrentStateID();
		if ( id == INVALID_STATE_ID )
			break;
		ids[n++] = id;
		state = child->getCurrent();
	}
	return n;
}

//-------------------------------------------------------------------------------------------------
/** Only CSE_RA3_PICK_ALWAYS_OLD=1's, and Command & Conquer 3's games: the place picked last, if it was for this very point (1.12 picks anew: pickPlace) */
Bool SageMachine::getRA3LastAdjust( const Coord3D &from, Coord3D &to ) const
{
	const Real dx = from.x - m_ra3AdjustFrom.x;
	const Real dy = from.y - m_ra3AdjustFrom.y;
	if ( !m_ra3HasAdjust || dx > 0.01f || dx < -0.01f || dy > 0.01f || dy < -0.01f )
		return FALSE;
	to = m_ra3AdjustTo;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void SageMachine::describePath( char *buf, Int size ) const
{
	if ( buf == nullptr || size <= 0 )
		return;
	StateID ids[SageFsm::MAX_PATH_DEPTH];
	const Int n = getPath( ids, SageFsm::MAX_PATH_DEPTH );
	Int len = snprintf( buf, size, "%d:", m_mode );
	if ( n == 0 && len >= 0 && len < size )
		len += snprintf( buf + len, size - len, "-" );
	for ( Int i = 0; i < n && len >= 0 && len < size; ++i )
		len += snprintf( buf + len, size - len, i == 0 ? "%u" : ">%u", (unsigned)ids[i] );
}

//-------------------------------------------------------------------------------------------------
const SageFsm::StateDef *SageMachine::rowFor( StateID id ) const
{
	return stateOf( m_root, m_states, id ) ? rowOf( m_root, id ) : nullptr;
}

//-------------------------------------------------------------------------------------------------
Bool SageMachine::isNative( StateID id ) const
{
	const SageFsm::StateDef *row = rowFor( id );
	return row && SageFsm::rowNative( *row ) && SageFsm::onlyNative( id );
}

//-------------------------------------------------------------------------------------------------
StateID SageMachine::rootForCommand( Int command ) const
{
	for ( Int i = 0; i < m_table->numCommands; ++i )
		if ( m_table->commands[i].command == command && rowFor( m_table->commands[i].root ) )
			return m_table->commands[i].root;
	return INVALID_STATE_ID;
}

//-------------------------------------------------------------------------------------------------
StateID SageMachine::rootForStance( Int stance ) const
{
	if ( stance < 0 || stance >= 4 || m_table->stanceIdle[stance] == INVALID_STATE_ID || !rowFor( m_table->stanceIdle[stance] ) )
		return INVALID_STATE_ID;
	return m_table->stanceIdle[stance];
}

//-------------------------------------------------------------------------------------------------
StateReturnType SageMachine::enterGameState( StateID machineState )
{
	const Call call( *this );
	if ( m_halted || machineState == INVALID_STATE_ID || !rowFor( machineState ) )
		return STATE_FAILURE;
	RefCountPtr<StateMachine> hold( this );
	const StateID oldID = getCurrentStateID();
	StateReturnType status;
	if ( runsAs112() )
		status = setStateOfRoot( machineState );
	else
	{
		// (as AIStateMachine::setState, without its translation from Generals' numbers)
		status = SageStateKernel::setState( *this, machineState );
		if ( m_halted )
			return status;
		AIUpdateInterface *ai = getOwner()->getAI();
		if ( ai && oldID != machineState )
			ai->friend_notifyStateMachineChanged();
	}
	if ( m_halted )
		return status;
	if ( s_log )
		noteChange( "game state" );
	return status;
}

//-------------------------------------------------------------------------------------------------
/// (CSE_FSM_LOG) the path has changed since it was last written: write it
void SageMachine::noteChange( const char *reason )
{
	char now[sizeof(m_logged)];
	describePath( now, sizeof(now) );
	if ( strcmp( now, m_logged ) == 0 )
		return;
	const Object *obj = getOwner();
	fprintf( stderr, "[fsm] %u %u %s %s -> %s %s\n", TheGameLogic ? (unsigned)TheGameLogic->getFrame() : 0u,
		obj ? (unsigned)obj->getID() : 0u, obj ? obj->getTemplate()->getName().str() : "?", m_logged[0] ? m_logged : "-",
		now, reason );
	strncpy( m_logged, now, sizeof(m_logged) - 1 );
	m_logged[sizeof(m_logged) - 1] = 0;
}

//-------------------------------------------------------------------------------------------------
// 1.12's root machine (AIStateMachine, vtable C528E0; E1 all). A temporary state runs in place of the current one, which stays entered; the goal it
// began with is kept and given back. +140 is the last frame it may run: TEMPORARY_FOREVER, it goes only by its own end, and no order
// moves the machine; TEMPORARY_TILL_ORDER, any order ends it
//-------------------------------------------------------------------------------------------------
namespace
{
const UnsignedInt TEMPORARY_FOREVER = 0xFFFFFFFF;				// (-1)
const UnsignedInt TEMPORARY_TILL_ORDER = 0xFFFFFFFE;		// (-2)
}

/// (8233E0, 8234F0) the kept goal object and point the machine's again, the kept object none; no angle with them (603A70's FLT_MAX), so a move that asks for
/// the machine's as it ends (808370's) does not turn any more. A move of 803CB0's has its own since it began (609A70); ours is told it a little later, so
/// here at the latest. CSE_RA3_TEMPORARY_FACING_OLD=1: the angle stays
void SageMachine::giveGoalBack()
{
	const char *facingOld = CSE_LOGIC_ENV("CSE_RA3_TEMPORARY_FACING_OLD");
	RA3AIUpdateInterface *ai = Sage::isRedAlert3Family() && !( facingOld != nullptr && facingOld[0] == '1' ) ? RA3AIUpdateInterface::of( getOwner() ) : nullptr;
	Real facing = FLT_MAX;
	if ( ai != nullptr && ai->getRA3FinalFacing( &facing ) )
	{
		const SageState *under = dynamic_cast<const SageState *>( stateOf( m_root, m_states, getCurrentStateID() ) );
		SageChildMachine *move = under != nullptr && under->getDef().id == AI_MOVE_TO ? under->getChild() : nullptr;
		if ( move != nullptr && move->getAngle() == FLT_MAX )
			move->setAngle( facing );
		ai->clearRA3FinalFacing();
	}
	setGoalObject( m_keptGoalObject != INVALID_ID ? TheGameLogic->findObjectByID( m_keptGoalObject ) : nullptr );
	setGoalPosition( &m_keptGoalPosition );
	if ( !isLocked() )
		m_ownPoint = m_keptOwn.m_ownPoint;
	m_keptGoalObject = INVALID_ID;
}

/// 8233E0. The temporary state is updated alone; one past its last frame that would go on has succeeded. Done, it leaves, the goal comes back, and
/// the state under it goes on in the same frame
StateReturnType SageMachine::updateOfRoot()
{
	if ( m_temporaryState == nullptr )
		return runUpdate();
	RefCountPtr<StateMachine> hold( this );
	StateReturnType result = m_temporaryState->update();
	if ( m_temporaryStateFramEnd < TheGameLogic->getFrame() && result == STATE_CONTINUE )
		result = STATE_SUCCESS;
	if ( result != STATE_SUCCESS && result != STATE_FAILURE )
		return result;
	if ( m_temporaryState == nullptr )
		return result;		// (its own update has ended it)
	m_temporaryState->onExit( EXIT_NORMAL );
	giveGoalBack();
	m_temporaryState = nullptr;
	if ( SageAIInternalMoveToState *under = dynamic_cast<SageAIInternalMoveToState *>( stateOf( m_root, m_states, getCurrentStateID() ) ) )
		under->temporaryStateOver();
	return runUpdate();
}

/// (8234F0, before each order) the temporary state left with a reset and the goal given back. FALSE: it is one that no order moves. Not here: the
/// owner's module at +804, whose record of it (+156) goes too (no such module in Red Alert 3's data)
Bool SageMachine::endTemporaryState()
{
	if ( m_temporaryState == nullptr )
		return TRUE;
	if ( m_temporaryStateFramEnd == TEMPORARY_FOREVER )
		return FALSE;
	m_temporaryState->onExit( EXIT_RESET );
	giveGoalBack();
	m_temporaryState = nullptr;
	RA3EmotionTrackerUpdate::ra3TemporaryStateCut( getOwner() );
	return TRUE;
}

/// 823680, by the machine's own number: the AI is told when it is another state than the one it was in
StateReturnType SageMachine::setStateOfRoot( StateID machineState )
{
	if ( !endTemporaryState() )
		return STATE_CONTINUE;
	const StateID before = getCurrentStateID();
	const StateReturnType result = SageStateKernel::setState( *this, machineState );
	if ( !m_halted && getOwner()->getAI() != nullptr && before != machineState )
		getOwner()->getAI()->friend_notifyStateMachineChanged();
	return result;
}

/// 823630 -> 6149D0: the state left with a reset, the goal and the goal path empty, the default state entered; the AI told
StateReturnType SageMachine::resetOfRoot()
{
	if ( !endTemporaryState() )
		return STATE_CONTINUE;
	StateReturnType result = STATE_FAILURE;
	if ( !isLocked() && SageStateKernel::isStarted( *this ) )
	{
		SageStateKernel::clear( *this );
		m_goalPath.clear();
		result = SageStateKernel::enter( *this, INVALID_STATE_ID );
	}
	if ( !m_halted && getOwner()->getAI() != nullptr )
		getOwner()->getAI()->friend_notifyStateMachineChanged();
	return result;
}

/// 7F0140, after the goal is kept (7F0100: all its callers, 6D9630, 6D9810, 6F0310). None longer than a minute; a negative time is one of the two above
StateReturnType SageMachine::setTemporaryState( StateID newStateID, Int frameLimit )
{
	const Call call( *this );
	if ( !runsAs112() )
		return SageAIStateMachine::setTemporaryState( newStateID, frameLimit );
	const StateID machineState = machineStateFor( newStateID );
	// (ours alone: the original gives no temporary state of the number the machine is in; the same state twice would lose its child)
	const char *droneIdleOld = CSE_LOGIC_ENV("CSE_RA3_DRONE_DETACH_IDLE_OLD");
	if ( !( droneIdleOld != nullptr && droneIdleOld[0] == '1' ) && machineState == getCurrentStateID() )
	{
		if ( m_temporaryState != nullptr )
			m_temporaryState->onExit( EXIT_RESET );
		m_temporaryState = nullptr;
		return setState( newStateID );
	}
	const Object *goal = getGoalObject();
	m_keptGoalObject = goal != nullptr ? goal->getID() : INVALID_ID;
	m_keptGoalPosition = *getGoalPosition();
	m_keptOwn.m_ownPoint = m_ownPoint;
	State *state = stateOf( m_root, m_states, machineState );
	if ( m_temporaryState != nullptr )
		m_temporaryState->onExit( EXIT_RESET );
	m_temporaryState = nullptr;
	if ( state == nullptr )
		return STATE_FAILURE;
	if ( AIUpdateInterface *ai = getOwner()->getAI() )
		ai->setLocomotorGoalNone();
	m_temporaryState = state;
	const StateReturnType entered = state->onEnter();
	if ( entered != STATE_CONTINUE )
	{
		m_temporaryState->onExit( EXIT_NORMAL );
		m_temporaryState = nullptr;
		return entered;
	}
	const Int longest = 60 * LOGICFRAMES_PER_SECOND;
	const Int frames = frameLimit < longest ? frameLimit : longest;
	m_temporaryStateFramEnd = frames == (Int)TEMPORARY_TILL_ORDER ? TEMPORARY_TILL_ORDER : frames < 0 ? TEMPORARY_FOREVER : TheGameLogic->getFrame() + frames;
	return STATE_CONTINUE;
}

//-------------------------------------------------------------------------------------------------
StateReturnType SageMachine::updateStateMachine()
{
	const Call call( *this );
	if ( runsAs112() && ( !s_log || m_halted ) )
		return updateOfRoot();
	if ( !s_log || m_halted )
		return SageAIStateMachine::updateStateMachine();

	// (the update may release this machine: AIStateMachine::updateStateMachine's own hold ends before ours)
	RefCountPtr<StateMachine> hold( this );
	const StateID before = getCurrentStateID();
	const SageFsm::StateDef *row = rowOf( m_root, before );
	s_condFired = nullptr;
	const StateReturnType status = runsAs112() ? updateOfRoot() : SageAIStateMachine::updateStateMachine();
	if ( !m_halted )
	{
		const StateID after = getCurrentStateID();
		const char *reason = "update";
		if ( s_condFired )
			reason = s_condFired->name ? s_condFired->name : "condition";
		else if ( after == before )
			reason = "child";
		else if ( after == INVALID_STATE_ID )
			reason = "exit";
		else if ( row && after == row->onSuccess && after == row->onFailure )
			reason = "done";
		else if ( row && after == row->onSuccess )
			reason = "success";
		else if ( row && after == row->onFailure )
			reason = "failure";
		noteChange( reason );
	}
	return status;
}

//-------------------------------------------------------------------------------------------------
StateReturnType SageMachine::setState( StateID newStateID )
{
	const Call call( *this );
	if ( runsAs112() && ( !s_log || m_halted ) )
		return setStateOfRoot( machineStateFor( newStateID ) );
	if ( !s_log || m_halted )
		return SageAIStateMachine::setState( newStateID );

	RefCountPtr<StateMachine> hold( this );
	const StateReturnType status = runsAs112() ? setStateOfRoot( machineStateFor( newStateID ) ) : SageAIStateMachine::setState( newStateID );
	if ( !m_halted )
	{
		char reason[32];
		snprintf( reason, sizeof(reason), "command %u", (unsigned)newStateID );
		noteChange( reason );
	}
	return status;
}

//-------------------------------------------------------------------------------------------------
StateReturnType SageMachine::resetToDefaultState()
{
	const Call call( *this );
	if ( runsAs112() && ( !s_log || m_halted ) )
		return resetOfRoot();
	if ( !s_log || m_halted )
		return SageAIStateMachine::resetToDefaultState();

	RefCountPtr<StateMachine> hold( this );
	const StateReturnType status = runsAs112() ? resetOfRoot() : SageAIStateMachine::resetToDefaultState();
	if ( !m_halted )
		noteChange( "reset" );
	return status;
}

//-------------------------------------------------------------------------------------------------
StateReturnType SageMachine::initDefaultState()
{
	const Call call( *this );
	if ( !s_log || m_halted )
		return SageAIStateMachine::initDefaultState();

	RefCountPtr<StateMachine> hold( this );
	const StateReturnType status = SageAIStateMachine::initDefaultState();
	if ( !m_halted )
		noteChange( "init" );
	return status;
}

//-------------------------------------------------------------------------------------------------
void SageMachine::goOnFromBirth()
{
	const Call call( *this );
	if ( !runsAs112() || m_halted || m_temporaryState != nullptr )
		return;
	SageStateKernel::goOnFromStart( *this );
	if ( s_log && !m_halted )
		noteChange( "birth" );
}

//-------------------------------------------------------------------------------------------------
void SageMachine::clear()
{
	const Call call( *this );
	if ( !runsAs112() )
		SageAIStateMachine::clear();
	else if ( endTemporaryState() )
	{
		// (8235C0 -> 614950: locked, the state, the goal and the goal path stay; the waypoint and the squad go all the same)
		if ( !isLocked() )
		{
			SageStateKernel::clear( *this );
			m_goalPath.clear();
		}
		m_goalWaypoint = nullptr;
		if ( m_goalSquad != nullptr )
			deleteInstance( m_goalSquad );
		m_goalSquad = nullptr;
		if ( getOwner()->getAI() != nullptr )
			getOwner()->getAI()->friend_notifyStateMachineChanged();
	}
	if ( s_log && !m_halted )
		noteChange( "clear" );
}

//-------------------------------------------------------------------------------------------------
/** 601870 (vtable +52; the AI module's destructor, 796580, calls it before the machine is deleted): unlocked, cleared (8235C0 -> 614950: the state is
	* left by a reset, 7F3DC0 for a miner at a mine: its place there is free again), locked. Ours comes with the object's onDelete: in our destructor of the
	* object its AI and its physics are gone already.
	* CSE_RA3_MACHINE_HALT_OLD=1: the state of an object that goes before its AI was in the dead state is never left */
void SageMachine::leaveForGood()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_MACHINE_HALT_OLD");
	if ( m_halted || !runsAs112() || ( old != nullptr && old[0] == '1' ) )
		return;
	if ( m_calls > 0 )
	{
		m_leaving = TRUE;
		return;
	}
	unlock();
	clear();
	lock( "SageMachine::leaveForGood" );
}

//-------------------------------------------------------------------------------------------------
void SageMachine::halt()
{
	m_halted = true;
	removeMachine( getOwner(), this );
	SageAIStateMachine::halt();
}

//-------------------------------------------------------------------------------------------------
/** Xfer Method
	* Version Info
	* 1: Initial version: the rule set and mode (checked on loading), then AIStateMachine's
	*/
/** Xfer Method
	* Version Info
	* 1: Initial version
	* 2: (the dock package W1) the remembered ore node (an old save: none); 85's last adjust (104's skip test)
	* 3: the goal kept while a temporary state runs
	* 7: (609B20) whether it is in no state at all
	* 8: (603A40, 603A70) its own point, and the one kept while a temporary state runs. Before: where its goal was as it was told
	*/
State *SageMachine::internalGetState( StateID id )
{
	const SageFsm::StateDef *dropped = m_readsRowsOf5 && rowFor( id ) == nullptr ? SageFsm::droppedRow( m_root, id ) : nullptr;
	if ( dropped != nullptr )
		if ( State *old = dropped->make( this, *dropped ) )
		{
			m_oldRows.push_back( old );
			return old;
		}
	if ( m_readsOldRows || m_readsRowsOf4 )
	{
		const SageFsm::StateDef *row = rowFor( id );
		if ( ( m_readsOldRows && ( row == nullptr || ( row->flags & SageFsm::SF_WAS_GENERALS ) != 0 ) ) ||
			( row != nullptr && ( row->flags & SageFsm::SF_WAS_GENERALS_4 ) != 0 ) )
		{
			const SageFsm::StateDef was = { id, nullptr, &SageFsm::makeGenerals, (Int)m_table->toGenerals( m_mode, id ), id, id, nullptr, 0, nullptr, 0 };
			if ( State *old = SageFsm::makeGenerals( this, was ) )
			{
				m_oldRows.push_back( old );
				return old;
			}
		}
	}
	return SageAIStateMachine::internalGetState( id );
}

void SageMachine::xfer( Xfer *xfer )
{
	XferVersion currentVersion = xfer->getXferMode() != XFER_LOAD && !runsAs112() ? 2 : !SageFsm::rowsAreDropped() ? 5 :	// 6: rows dropped (droppedRow)
		xfer->getXferMode() == XFER_LOAD || SageStateKernel::hasOwnPoints() ? 8 : 7;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	Int ruleSet = (Int)m_table->ruleSet;
	Int mode = m_mode;
	xfer->xferInt( &ruleSet );
	xfer->xferInt( &mode );
	if ( xfer->getXferMode() == XFER_LOAD && ( ruleSet != (Int)m_table->ruleSet || mode != m_mode ) )
	{
		DEBUG_CRASH( ( "SageMachine::xfer: saved for rule set %d mode %d, built for rule set %d mode %d", ruleSet, mode,
			(Int)m_table->ruleSet, m_mode ) );
		throw SC_INVALID_DATA;
	}
	if ( version >= 2 )
	{
		xfer->xferObjectID( &m_ra3OreNode );
		xfer->xferBool( &m_ra3HasAdjust );
		xfer->xferReal( &m_ra3AdjustFrom.x );
		xfer->xferReal( &m_ra3AdjustFrom.y );
		xfer->xferReal( &m_ra3AdjustFrom.z );
		xfer->xferReal( &m_ra3AdjustTo.x );
		xfer->xferReal( &m_ra3AdjustTo.y );
		xfer->xferReal( &m_ra3AdjustTo.z );
	}
	else
	{
		m_ra3OreNode = INVALID_ID;
		m_ra3HasAdjust = FALSE;
	}
	if ( version >= 3 )
	{
		xfer->xferObjectID( &m_keptGoalObject );
		xfer->xferReal( &m_keptGoalPosition.x );
		xfer->xferReal( &m_keptGoalPosition.y );
		xfer->xferReal( &m_keptGoalPosition.z );
	}

	// (before 4: Generals' states in rows this root has no more, or has as its own)
	m_readsOldRows = xfer->getXferMode() == XFER_LOAD && version < 4;
	m_readsRowsOf4 = xfer->getXferMode() == XFER_LOAD && version < 5;
	m_readsRowsOf5 = xfer->getXferMode() == XFER_LOAD && version < 6;
	// (an order for a state it has none of leaves it in none till the next, 609B20: a save must not put it in its first one, StateMachine::xfer's way out)
	Bool inNone = version >= 7 && getCurrentStateID() == INVALID_STATE_ID;
	if ( version >= 7 )
		xfer->xferBool( &inNone );
	if ( inNone && xfer->getXferMode() != XFER_LOAD )
		SageStateKernel::standInFirst( *this );
	SageAIStateMachine::xfer( xfer );
	if ( inNone )
		SageStateKernel::beInNone( *this );
	m_readsOldRows = FALSE;
	m_readsRowsOf4 = FALSE;
	m_readsRowsOf5 = FALSE;
	for ( State *old : m_oldRows )
	{
		SageStateKernel::putInDefaultFor( *this, old );
		if ( m_temporaryState == old )
			m_temporaryState = nullptr;
		deleteInstance( old );
	}
	m_oldRows.clear();
	if ( version < 3 && m_temporaryState != nullptr )
	{
		m_keptGoalObject = getGoalObject() != nullptr ? getGoalObject()->getID() : INVALID_ID;
		m_keptGoalPosition = *getGoalPosition();
	}
	if ( version >= 8 )
	{
		xfer->xferCoord3D( &m_ownPoint );
		xfer->xferCoord3D( &m_keptOwn.m_ownPoint );
	}
	else if ( xfer->getXferMode() == XFER_LOAD )
	{
		m_ownPoint = *getGoalPosition();
		m_keptOwn.m_ownPoint = m_keptGoalPosition;
	}
}

//-------------------------------------------------------------------------------------------------
// SageChildMachine
//-------------------------------------------------------------------------------------------------
SageChildMachine::SageChildMachine( Object *owner, const SageFsm::MachineDef *def ) :
	SageStateMachine( owner, def ? def->name : "SageChildMachine" )
{
	m_def = def;
	m_cursor = 0;
	m_offset.x = m_offset.y = 0.0f;
	m_flags = 0;
	m_angle = FLT_MAX;
	m_goalType = 1;
	m_relationship = 0;
	if ( def == nullptr )
		return;
	m_states.reserve( def->count );
	const Bool old = undefinedOld();
	for ( UnsignedShort i = 0; i < def->count; ++i )
	{
		const SageFsm::StateDef &row = def->rows[i];
		std::vector<StateConditionInfo> conds;
		State *state = makeRow( this, def, row, conds, false );
		m_states.push_back( state );
		if ( state == nullptr )
			continue;
		// (F2 part 3) CSE_RA3_UNDEFINED_STATE_OLD=1: a number none of the rows is, the machine's end with success
		const StateID onSuccess = old && undefinedTarget( def, row.onSuccess ) ? (StateID)EXIT_MACHINE_WITH_SUCCESS : row.onSuccess;
		const StateID onFailure = old && undefinedTarget( def, row.onFailure ) ? (StateID)EXIT_MACHINE_WITH_SUCCESS : row.onFailure;
		defineState( row.id, state, onSuccess, onFailure, conds.empty() ? nullptr : &conds[0] );
	}
	if ( goesToReset( def ) )
		defineState( SageFsm::RESET_MACHINE, newInstance(SageResetState)( this ), INVALID_STATE_ID, INVALID_STATE_ID );
	// (F2 part 3, IDA round 19 19.6.3.1) each number the rows go to (success, failure, conditions) that none of them is:
	// an empty state under it (SageEmptyState: entered, the frame goes on; its update fails, and so the machine)
	if ( old )
		return;
	std::set<StateID> undefinedIds;
	for ( UnsignedShort i = 0; i < def->count; ++i )
	{
		const SageFsm::StateDef &row = def->rows[i];
		if ( undefinedTarget( def, row.onSuccess ) )
			undefinedIds.insert( row.onSuccess );
		if ( undefinedTarget( def, row.onFailure ) )
			undefinedIds.insert( row.onFailure );
		for ( UnsignedByte c = 0; c < row.numConds; ++c )
			if ( undefinedTarget( def, row.conds[c].to ) )
				undefinedIds.insert( row.conds[c].to );
	}
	for ( std::set<StateID>::const_iterator it = undefinedIds.begin(); it != undefinedIds.end(); ++it )
		defineState( *it, newInstance(SageEmptyState)( this ), EXIT_MACHINE_WITH_FAILURE, EXIT_MACHINE_WITH_FAILURE );
}

//-------------------------------------------------------------------------------------------------
SageChildMachine::~SageChildMachine()
{
}

//-------------------------------------------------------------------------------------------------
State *SageChildMachine::getCurrent() const
{
	return stateOf( m_def, m_states, getCurrentStateID() );
}

//-------------------------------------------------------------------------------------------------
Object *SageChildMachine::goalObject()
{
	if ( m_goalType == 0 )
	{
		Object *owner = getOwner();
		AIUpdateInterface *ai = owner ? owner->getAI() : nullptr;
		return ai ? ai->getCurrentVictim() : nullptr;
	}
	return getGoalObject();
}

//-------------------------------------------------------------------------------------------------
void SageChildMachine::crc( Xfer *xfer )
{
}

//-------------------------------------------------------------------------------------------------
/** Xfer Method
	* Version Info
	* 1: Initial version
	* 2: (F2 part 2) the cursor, the offset and the flags
	* 3: (F2 part 3) the angle (+84)
	* 4: (F3) the goal type (+108) and the relationship (+128)
	* 5: (603A40, 603A70) its own point. Before: where its goal was as it was told
	*/
void SageChildMachine::xfer( Xfer *xfer )
{
	XferVersion currentVersion = xfer->getXferMode() == XFER_LOAD || SageStateKernel::hasOwnPoints() ? 5 : 4;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	StateMachine::xfer( xfer );
	if ( version >= 2 )
	{
		xfer->xferInt( &m_cursor );
		xfer->xferReal( &m_offset.x );
		xfer->xferReal( &m_offset.y );
		xfer->xferUnsignedInt( &m_flags );
	}
	if ( version >= 3 )
		xfer->xferReal( &m_angle );
	if ( version >= 4 )
	{
		xfer->xferInt( &m_goalType );
		xfer->xferInt( &m_relationship );
	}
	if ( version >= 5 )
		xfer->xferCoord3D( &m_ownPoint );
	else if ( xfer->getXferMode() == XFER_LOAD )
		m_ownPoint = *getGoalPosition();
}

//-------------------------------------------------------------------------------------------------
void SageChildMachine::loadPostProcess()
{
	StateMachine::loadPostProcess();
}

//-------------------------------------------------------------------------------------------------
// SageState
//-------------------------------------------------------------------------------------------------
SageState::SageState( StateMachine *machine, const SageFsm::StateDef &def ) :
	State( machine, def.origClass ? def.origClass : "SageState" )
{
	m_def = &def;
	m_child = nullptr;
}

//-------------------------------------------------------------------------------------------------
SageState::~SageState()
{
	// (the machine is being destroyed: no state of the child leaves, as the machine's own do not)
	if ( m_child )
	{
		m_child->halt();
		deleteInstance( m_child );
		m_child = nullptr;
	}
}

//-------------------------------------------------------------------------------------------------
StateReturnType SageState::onEnter()
{
	return enterChild();
}

//-------------------------------------------------------------------------------------------------
StateReturnType SageState::update()
{
	return updateChild();
}

//-------------------------------------------------------------------------------------------------
void SageState::onExit( StateExitType status )
{
	releaseChild();
}

//-------------------------------------------------------------------------------------------------
StateReturnType SageState::enterChild()
{
	releaseChild();
	const SageFsm::MachineDef *def = childDef();
	if ( def == nullptr )
		return STATE_CONTINUE;
	m_child = newInstance(SageChildMachine)( getMachineOwner(), def );
	prepareChild( m_child );
	return CONVERT_SLEEP_TO_CONTINUE( m_child->initDefaultState() );
}

//-------------------------------------------------------------------------------------------------
StateReturnType SageState::updateChild()
{
	// (the child's update may make this state leave, which releases the child: m_child is not used after it)
	SageChildMachine *child = m_child;
	if ( child == nullptr )
		return STATE_CONTINUE;
	return CONVERT_SLEEP_TO_CONTINUE( child->updateStateMachine() );
}

//-------------------------------------------------------------------------------------------------
void SageState::releaseChild()
{
	if ( m_child == nullptr )
		return;
	SageChildMachine *child = m_child;
	m_child = nullptr;
	deleteInstance( child );		// (its current state leaves with EXIT_RESET)
}

//-------------------------------------------------------------------------------------------------
void SageState::prepareChild( SageChildMachine *child )
{
	child->setGoalObject( getMachineGoalObject() );
	child->setGoalPosition( getMachineGoalPosition() );
}

//-------------------------------------------------------------------------------------------------
void SageState::crc( Xfer *xfer )
{
}

//-------------------------------------------------------------------------------------------------
/** Xfer Method
	* Version Info
	* 1: Initial version: whether it has a child machine, then the child
	*/
void SageState::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	Bool hasChild = m_child != nullptr;
	xfer->xferBool( &hasChild );
	if ( xfer->getXferMode() == XFER_LOAD )
	{
		if ( hasChild && childDef() == nullptr )
		{
			DEBUG_CRASH( ( "SageState::xfer: state %u was saved with a child machine its row has not", (unsigned)m_def->id ) );
			throw SC_INVALID_DATA;
		}
		if ( hasChild && m_child == nullptr )
			m_child = newInstance(SageChildMachine)( getMachineOwner(), childDef() );	// (its state comes from the save)
		else if ( !hasChild && m_child != nullptr )
		{
			m_child->halt();
			deleteInstance( m_child );
			m_child = nullptr;
		}
	}
	if ( hasChild )
		xfer->xferSnapshot( m_child );
}

//-------------------------------------------------------------------------------------------------
void SageState::loadPostProcess()
{
}

//-------------------------------------------------------------------------------------------------
// SageResetState
//-------------------------------------------------------------------------------------------------
SageResetState::SageResetState( StateMachine *machine ) : State( machine, "SageResetState" )
{
}

//-------------------------------------------------------------------------------------------------
SageResetState::~SageResetState()
{
}

//-------------------------------------------------------------------------------------------------
StateReturnType SageResetState::onEnter()
{
	// (the kernel then finds another current state and goes on with it: StateMachine::internalSetState)
	return getMachine()->resetToDefaultState();
}

//-------------------------------------------------------------------------------------------------
StateReturnType SageResetState::update()
{
	// (only while the machine was locked as it entered)
	getMachine()->resetToDefaultState();
	return STATE_CONTINUE;
}

//-------------------------------------------------------------------------------------------------
void SageResetState::crc( Xfer *xfer )
{
}

//-------------------------------------------------------------------------------------------------
/** Xfer Method
	* Version Info
	* 1: Initial version
	*/
void SageResetState::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
}

//-------------------------------------------------------------------------------------------------
void SageResetState::loadPostProcess()
{
}

//-------------------------------------------------------------------------------------------------
// SageEmptyState
//-------------------------------------------------------------------------------------------------
SageEmptyState::SageEmptyState( StateMachine *machine ) : State( machine, "SageEmptyState" )
{
}

//-------------------------------------------------------------------------------------------------
SageEmptyState::~SageEmptyState()
{
}

//-------------------------------------------------------------------------------------------------
StateReturnType SageEmptyState::onEnter()
{
	// (609B20: the state before has left, the machine has none now; it returns 0: the frame goes on)
	return STATE_CONTINUE;
}

//-------------------------------------------------------------------------------------------------
StateReturnType SageEmptyState::update()
{
	// (6039A0: a machine with no current state fails; this row's failure leaves the machine with failure)
	return STATE_FAILURE;
}

//-------------------------------------------------------------------------------------------------
void SageEmptyState::crc( Xfer *xfer )
{
}

//-------------------------------------------------------------------------------------------------
/** Xfer Method
	* Version Info
	* 1: Initial version
	*/
void SageEmptyState::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
}

//-------------------------------------------------------------------------------------------------
void SageEmptyState::loadPostProcess()
{
}

//-------------------------------------------------------------------------------------------------
// SageGapState
//-------------------------------------------------------------------------------------------------
SageGapState::SageGapState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def )
{
}

//-------------------------------------------------------------------------------------------------
SageGapState::~SageGapState()
{
}

//-------------------------------------------------------------------------------------------------
StateReturnType SageGapState::onEnter()
{
	noteGap( *m_def, getMachine() );
	return STATE_CONTINUE;
}

//-------------------------------------------------------------------------------------------------
StateReturnType SageGapState::update()
{
	return STATE_CONTINUE;
}

//-------------------------------------------------------------------------------------------------
void SageGapState::onExit( StateExitType status )
{
}

//-------------------------------------------------------------------------------------------------
void SageGapState::crc( Xfer *xfer )
{
}

//-------------------------------------------------------------------------------------------------
/** Xfer Method
	* Version Info
	* 1: Initial version: SageState's, then the idle state inside
	* 2: no idle state inside
	*/
void SageGapState::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 2;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	SageState::xfer( xfer );
	if ( version < 2 )
	{
		SageAIIdleState *old = newInstance(SageAIIdleState)( getMachine(), SageAIIdleState::DO_NOT_LOOK_FOR_TARGETS );
		xfer->xferSnapshot( old );
		deleteInstance( old );
	}
}

//-------------------------------------------------------------------------------------------------
void SageGapState::loadPostProcess()
{
}
