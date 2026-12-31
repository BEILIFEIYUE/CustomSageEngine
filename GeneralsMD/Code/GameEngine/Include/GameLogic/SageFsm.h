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

// SageFsm.h -- CustomSageEngine (rules 4, F0): table-driven AI state machines for the SAGE games (the rules 4 design, a project
// doc, section 8, F0).
//
// With fsm on (CustomSageRules::fsmTable) an AI module's machine is built from its game's table instead of in code. The
// engine has only this frame; each game brings its own table (GameTable): its state numbers, child machines, commands,
// chosen by rule set and variant. Red Alert 3 and Uprising share one (GameLogic/AI/RA3FsmTable.cpp); C&C 3 and Kane's
// Wrath are to register one each (registerCC3Tables / registerKWTables); C&C 4 has none and keeps AIStateMachine.
//
// The kernel is Generals' StateMachine as it is (Common/StateMachine.h): -1 success, -2 failure, > 0 sleep; 9998 / 9999
// leave the machine with success / failure; 999998 no state, 999999 the default state; conditions are tested in order,
// after STATE_CONTINUE and while asleep, not after success / failure (IDA round 17, 17.2.6: the original's too);
// transitions nest at most 20 deep. State numbers are local to a machine: a state is "a machine definition + its
// number". The original's 999997 (17.2.4: 6015C0 calls the machine's own reset, vtable +28: the current state leaves,
// the context is cleared, the default state is entered; the AI's root machine, 823630, first ends a temporary state) is
// SageFsm::RESET_MACHINE: a machine with a row going there gets a SageResetState under that number, which resets the
// machine (resetToDefaultState) as it is entered. One difference: the state left gets EXIT_NORMAL, then the reset
// state EXIT_RESET (the original's gets the reset's); the kernel is not changed for it. (F2 part 3) A child machine's row
// going to a number none of its rows is (IDA round 19 19.6.3.1: 609B20 lets the state leave and leaves the machine with
// none, the frame goes on, and the machine's next update fails, 6039A0) gets a SageEmptyState under that number.
// (F3) A child machine has the original's goal type (+108) and relationship (+128): its goal object (goalObject, 6112F0)
// is the owner's current target with goal type 0, else the object set (setGoalObject, vt+60); a state may build its
// child from another definition than its row's (childDef: the attack roots take theirs from the main machine's factories).
//
//   SageMachine        the root machine. An AIStateMachine (the shared code and Generals' states use its goal path,
//                      waypoint, squad and temporary state) that defines its states from the table's rows, and turns
//                      Generals' AIStateType into its own numbers and back by the table (machineStateFor / aiStateTypeOf).
//   SageChildMachine   a machine a state owns: built when the state is entered, run in its update, released when it is
//                      left.
//   SageState          the base of the table-driven states, with the optional child machine.
// A row is neutral (Generals' class: makeGenerals, param = its AIStateType; those belong in the root machine only, as
// they take their machine for an AIStateMachine) or a gap (makeGap: behaves as the idle state, "[ra3gap]" once); the
// native rows (the original's classes) come with the next steps.
//
// Saves: SageMachine writes its version, rule set and mode (checked on loading), then AIStateMachine's; a SageState
// whether it has a child machine, then the child. The logic CRC gets, with fsm on, each SageMachine's object and state
// path (xferCRC; nothing when there are none, so other games' CRC stays as it was).
//
// Debug:
//   CSE_FSM_LOG=1            every change of a SageMachine's path: frame, object, template, old and new path, reason
//                            (success / failure / done / the condition's name / command <AIStateType> / reset ...)
//   CSE_FSM_CRC_OFF=1        (one machine only) the paths are not added to the logic CRC, so an older replay can check
//                            that the machine alone changes nothing
//   CSE_FSM_ONLY=<n>,<n>...  (one machine only) the root states to take from the native rows, the rest neutral (F0: read
//                            and reported; there are no native rows yet)
//   -dumpFsmTables <file>    writes the tables built in and quits (tools/ra3/fsmtable_check.py compares with IDA's)
//   UnitTrace's "fsm" layer  the path of each traced object
// A path is "<mode>:<root state>[><child state>...]", e.g. "7:1>86".

#pragma once

#include "Common/CustomSageRules.h"
#include "Common/StateMachine.h"
#include "GameLogic/AIStateMachine.h"
#include "GameLogic/SageAIStates.h"

#include <vector>

class Object;
class Xfer;
class SageMachine;
class SageChildMachine;
class SageState;

namespace SageFsm
{

/// (IDA round 17, 17.2.4) a row's destination: reset the machine the row belongs to (SageResetState)
enum { RESET_MACHINE = 999997 };

struct MachineDef;
struct StateDef;

/// a transition condition: true -> the row's CondDef::to (EXIT_MACHINE_WITH_SUCCESS / FAILURE: leave the machine)
typedef Bool (*CondFn)( State *state, Int arg );
struct CondDef
{
	CondFn test;
	StateID to;
	Int arg;
	const char *name;					///< (logs)
};

/// makes the state of a row, for the machine it is defined in
typedef State *(*Factory)( StateMachine *machine, const StateDef &def );

/// what the shared code asks a state (State::isIdle ...): a SageState answers from these
enum StateFlags
{
	SF_IDLE = 1,
	SF_ATTACK = 2,
	SF_GUARD_IDLE = 4,
	SF_BUSY = 8,
	SF_WAS_GENERALS_4 = 64,		///< the same of version 4
	SF_WAS_GENERALS = 128,		///< a row that was Generals' state in saves of SageMachine's version 3 and before
};

struct StateDef
{
	StateID id;								///< its number in its machine (the game's own)
	const char *origClass;		///< the original's class (nullptr: the original's class of this number in the object's mode)
	Factory make;
	Int param;								///< for make (makeGenerals: Generals' AIStateType)
	StateID onSuccess;				///< EXIT_MACHINE_WITH_SUCCESS / FAILURE: leave this machine
	StateID onFailure;
	const CondDef *conds;
	UnsignedByte numConds;
	const MachineDef *child;	///< the machine its state builds on entering (nullptr: none)
	UnsignedByte flags;				///< StateFlags (SageState)
};

struct MachineDef
{
	const char *name;
	UnsignedInt origCtor;			///< the original's constructor (0: none, a machine of the engine's)
	const StateDef *rows;			///< in order: the first is the default state
	UnsignedShort count;
};

enum
{
	MODE_COUNT = 17,					///< the original's main machine kinds (Red Alert 3 + Uprising 16 GunshipJetAIStateMachine: RA3MachineMode)
	VARIANT_ANY = -1,					///< a table for every variant of its rule set
	MAX_PATH_DEPTH = 8,
};

/// where an engine AI module makes its machine (AIUpdateInterface::makeStateMachine and the overrides that ask)
enum Site
{
	SITE_UNIT = 0,						///< AIUpdateInterface itself
	SITE_JET,									///< JetAIUpdate (F10)
	SITE_SUPPLY_TRUCK,				///< SupplyTruckAIUpdate (F11)
	SITE_COUNT
};

/// the game commands a table can start a root state for (CommandDef::command; SageMachine::enterGameState)
enum Command
{
	CMD_NONE = 0,
	CMD_SPECIAL_POWER,				///< a special power or ability
	CMD_GARRISON,						///< into a building, a transport that fires from inside
	CMD_PARACHUTE,						///< dropped from the air
};

/// a command and the root state it starts
struct CommandDef
{
	Int command;							///< Command
	StateID root;
};

/// the original's machines as the reverse engineering found them (generated: tools/ra3/gen_fsm_table.py)
struct OrigCond
{
	UnsignedInt fn;						///< the condition's function in the original
	StateID to;
	Int arg;
	UnsignedInt word3;
};
struct OrigRow
{
	StateID id;
	const char *cls;
	StateID onSuccess;
	StateID onFailure;
	UnsignedShort firstCond;	///< in OrigTable::conds
	UnsignedByte numConds;
	UnsignedInt childCtor;		///< the machine its class builds (0: none known)
};
struct OrigMachine
{
	const char *name;
	const char *context;			///< the export's name for it
	UnsignedInt ctor;
	UnsignedInt baseCtor;			///< a composed machine: its initializer's rows with ctor's on top (0: not composed)
	UnsignedShort firstRow;		///< in OrigTable::rows
	UnsignedShort numRows;
};
struct OrigTable
{
	const char *source;
	const OrigMachine *machines;
	Int numMachines;
	const OrigRow *rows;
	Int numRows;
	const OrigCond *conds;
	Int numConds;
	Short modeMachine[MODE_COUNT];		///< each mode's main machine (an index in machines; -1: none)
	const char *modeName[MODE_COUNT];
};

/// one game's table (rule set + variant)
struct GameTable
{
	CustomSageRules::RuleSet ruleSet;
	Int variant;							///< (Int)Sage::Game, or VARIANT_ANY
	const char *name;
	const MachineDef *root[MODE_COUNT];	///< each mode's root machine (nullptr: the module's own machine, as before)
	const MachineDef *rootOtherMode;		///< a mode outside 0..MODE_COUNT-1 (-1: the data gives none)
	UnsignedInt sites;				///< the sites it builds machines at (1 << Site); the others keep their own
	StateID (*fromGenerals)( Int mode, StateID aiStateType );		///< the machine's number for one of Generals'
	StateID (*toGenerals)( Int mode, StateID machineState );		///< and back
	StateID stanceIdle[4];		///< each stance's idle root state (INVALID_STATE_ID: the engine's stances, as before)
	const CommandDef *commands;
	Int numCommands;
	const OrigTable *orig;		///< (nullptr: none)
};

void registerGame( const GameTable *table );
/// the table of this rule set and variant (one for the exact variant first, then one for VARIANT_ANY); nullptr: none
const GameTable *tableFor( CustomSageRules::RuleSet ruleSet, Int variant );

/// CustomSageRules::startGame: reads the test switches (CSE_FSM_CRC_OFF and CSE_FSM_ONLY are ignored in a network game)
void startGame( Bool networkGame );

/// the machine for an AI module at this site (mode: the module's RA3MachineMode); nullptr: the table builds none there
AIStateMachine *makeMachine( const GameTable *table, Site site, Object *owner, Int mode, AsciiString name );

/// GameLogic::getCRC: with fsm on, each SageMachine's object and state path (CSE_FSM_CRC_OFF: nothing)
void xferCRC( Xfer *xfer );

/// the state path of this object's SageMachine ("7:1>86"); false: it has none
Bool describeObject( const Object *obj, char *buf, Int size );

/// the original's class of a number in a mode's main machine ("" when not known)
const char *origName( const GameTable *table, Int mode, StateID id );

/// CSE_FSM_ONLY: does this root state come from the native rows (true when the list is empty)
Bool onlyNative( StateID root );

/// (F1) is this row native: a class of the game's own (not makeGenerals' nor makeGap's)
Bool rowNative( const StateDef &row );
/// (F1) does this object's SageMachine run its root state of that number from a native row (CSE_FSM_ONLY counted).
/// The guard of an old patch for a state a native row now has: it is per state, not per object
Bool nativeRow( const Object *obj, StateID id );
/// small things of 1.12's machines that ours left out, each at its place. CSE_RA3_FSM_REST_OLD=1, and Command & Conquer 3's games: as before
Bool restOf112();
/// (787500, E1) the AI's root machine is in its own update: an order that comes now waits
Bool rootIsRunning( const AIUpdateInterface *ai );
/// CustomSageEngine (rules 4, E168 12-06, FIRSTMODULE) the object's AI module changed (AIUpdateInterface::ra3BecomeObjectsAI): its machine (a
/// SageMachine; else nothing) is the object's machine here from now (xferCRC, describeObject, nativeRow). One AI module: never called
void ra3SetObjectMachine( const Object *obj, AIStateMachine *machine );
/// (rules 4, F7) the argument of the game command being started (SageMachine::enterGameState; the original's machine+112,
/// 6018B0: 96's power id), set just before it and taken (once, then 0) by the root state it enters
void setCommandArg( Int arg );
Int takeCommandArg();
/// the machine of owner's special ability of that power
SageChildMachine *makeAbilityMachine( Object *owner, UnsignedInt power );
/// its unit's machine is in 96 for that power
Bool waitsForPower( const AIUpdateInterface *ai, UnsignedInt power );
/// an ability is over: its unit's machine back to its default state
void endWaitForPower( AIUpdateInterface *ai );

/// -dumpFsmTables: the tables built in, to a file (nullptr / "": stdout)
void dumpTables( const char *path );

/// the neutral row: the plain state of AIStateType def.param (SageAIStates.h), or Generals' where that has none yet
State *makeGenerals( StateMachine *machine, const StateDef &def );
/// the row a root had in saves before version 6 of SageMachine's and has no more; nullptr: it never had one of that number
const StateDef *droppedRow( const MachineDef *root, StateID id );
Bool rowsAreDropped();
/// the gap row: behaves as the idle state; written to the gap log ("[ra3gap]") the first time it is entered
State *makeGap( StateMachine *machine, const StateDef &def );
/// the name of Generals' class makeGenerals makes for an AIStateType ("" when none)
const char *generalsClassName( Int aiStateType );

// the games' tables built into the engine (each defined in its table's file; registered when first asked for)
void registerRA3Tables();		///< RA3FsmTable.cpp: Red Alert 3 and Uprising
// (C&C 3, Kane's Wrath: registerCC3Tables / registerKWTables, one table each, when they come; C&C 4: none)

}

//-----------------------------------------------------------------------------------------------------------
/// the root machine of an AI module, from its game's table
class SageMachine : public SageAIStateMachine, public SageOwnPoint
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( SageMachine, "SageMachine" );

public:
	virtual State *internalGetState( StateID id ) override;
	SageMachine( Object *owner, const SageFsm::GameTable *table, Int mode, const SageFsm::MachineDef *root, AsciiString name );

	virtual StateID machineStateFor( StateID aiStateType ) const override;
	virtual StateID aiStateTypeOf( StateID machineState ) const override;

	virtual StateReturnType updateStateMachine() override;
	virtual StateReturnType setState( StateID newStateID ) override;
	virtual StateReturnType resetToDefaultState() override;
	virtual StateReturnType initDefaultState() override;
	/// its object is where its maker put it: the conditions of its first state, which wait while it is made (RA3AIUpdateInterface::ra3MachineCreating)
	void goOnFromBirth();
	virtual StateReturnType setTemporaryState( StateID newStateID, Int frameLimit ) override;
	virtual void clear() override;
	virtual void halt() override;
	/// its object goes: the state it is in is left (601870), once no call of the machine's is under way
	void leaveForGood();

	const SageFsm::GameTable *getTable() const { return m_table; }
	Int getMode() const { return m_mode; }
	const SageFsm::MachineDef *getRootDef() const { return m_root; }

	/// the current state path, its numbers from the root down (how many; at most max)
	Int getPath( StateID *ids, Int max ) const;
	/// the path as text: "7:1>86" (mode : root state > child state ...); "7:-" with no state
	void describePath( char *buf, Int size ) const;

	/// (F1) the root state of this number: the row it was built from (nullptr: the machine has none)
	const SageFsm::StateDef *rowFor( StateID id ) const;
	/// (F1) does the root state of this number come from a native row (CSE_FSM_ONLY counted)
	Bool isNative( StateID id ) const;
	/// (F1) the root state a game command starts (SageFsm::Command) / a stance's idle root, when this machine has it;
	/// INVALID_STATE_ID otherwise
	StateID rootForCommand( Int command ) const;
	StateID rootForStance( Int stance ) const;
	/// (F1) goes to one of its root states by its own number (not translated, unlike setState); STATE_FAILURE when it has
	/// none of that number
	StateReturnType enterGameState( StateID machineState );

	/// (rules 4, the dock package W1) the ore node the miner was last loaded at (7EDEC0: miner+924+52; read by 81F0F0's
	/// refinery branch); INVALID_ID: none. Saved with the machine (version 2), not in the CRC; only Red Alert 3's machines
	/// have it (rules 2 / 3 and Generals have no SageMachine)
	ObjectID getRA3OreNode() const { return m_ra3OreNode; }
	void setRA3OreNode( ObjectID id ) { m_ra3OreNode = id; }
	/// (rules 4, the dock package) the last point 83 or 85 picked a place for, and the place: only CSE_RA3_PICK_ALWAYS_OLD=1 reads it; saved with the machine
	/// (version 2), not in the CRC
	void setRA3LastAdjust( const Coord3D &from, const Coord3D &to ) { m_ra3AdjustFrom = from; m_ra3AdjustTo = to; m_ra3HasAdjust = TRUE; }
	/// (the same) FALSE: none for this very point
	Bool getRA3LastAdjust( const Coord3D &from, Coord3D &to ) const;

protected:
	// snapshot interface (crc: AIStateMachine's, nothing)
	virtual void xfer( Xfer *xfer ) override;

private:
	void noteChange( const char *reason );

	// what 1.12's AIStateMachine (vtable C528E0) does, for Red Alert 3 and Uprising (runsAs112)
	StateReturnType updateOfRoot();
	StateReturnType setStateOfRoot( StateID machineState );
	StateReturnType resetOfRoot();
	Bool endTemporaryState();
	void giveGoalBack();

	/// one of the machine's own calls is under way: it stays till that is over, and so does a state that is to be left for good
	class Call
	{
	public:
		explicit Call( SageMachine &machine ) : m_hold( &machine ), m_machine( machine ) { ++machine.m_calls; }
		~Call()
		{
			if ( --m_machine.m_calls != 0 || !m_machine.m_leaving )
				return;
			m_machine.m_leaving = FALSE;
			m_machine.leaveForGood();
		}
	private:
		RefCountPtr<StateMachine> m_hold;
		SageMachine &m_machine;
	};
	friend class Call;

	const SageFsm::GameTable *m_table;
	const SageFsm::MachineDef *m_root;
	Int m_mode;
	std::vector<State *> m_states;	///< the state of each row of m_root (nullptr: its factory made none)
	Bool m_halted;
	char m_logged[64];							///< (CSE_FSM_LOG) the path last written
	ObjectID m_ra3OreNode;					///< (the dock package W1, see getRA3OreNode)
	Bool m_ra3HasAdjust;						///< (the dock package: 104, see setRA3LastAdjust)
	Coord3D m_ra3AdjustFrom;
	Coord3D m_ra3AdjustTo;
	std::vector<State *> m_oldRows;		///< while an old save is read: the states it is in that this root has no more
	Bool m_readsOldRows = FALSE;
	Bool m_readsRowsOf4 = FALSE;
	Bool m_readsRowsOf5 = FALSE;
	ObjectID m_keptGoalObject;			///< (+144, +148) the goal as a temporary state began, given back as it ends
	Coord3D m_keptGoalPosition;
	SageOwnPoint m_keptOwn;					///< (+148) its own point then
	Int m_calls = 0;								///< (Call) how deep in its own calls it is
	Bool m_leaving = FALSE;					///< (leaveForGood) asked for in one of them
};

//-----------------------------------------------------------------------------------------------------------
/// a machine owned by a SageState
class SageChildMachine : public SageStateMachine, public SageOwnPoint
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( SageChildMachine, "SageChildMachine" );

public:
	SageChildMachine( Object *owner, const SageFsm::MachineDef *def );

	const SageFsm::MachineDef *getDef() const { return m_def; }
	/// the current state (nullptr: none)
	State *getCurrent() const;
	/// (609B20) it has gone to a number that is none of its rows and is in no state, till its next update fails (SageEmptyState)
	Bool isBetweenStates() const { return getCurrentStateID() != INVALID_STATE_ID && getCurrent() == nullptr; }

	/// (F2 part 2) the original's own fields of its path machines (8026D0 FollowPathStateMachine, 802830
	/// FollowWaypointPathStateMachine): +128 the point's index or the waypoint (here its ID, -1: none), +136 / +140 the
	/// offset from it (a team member's), and what the machine is (its virtual +80: as a team, leaving the factory; Exact)
	/// (rules 4, the dock package W2) CHILD_NO_ADJUST: the original's +124 cleared (6FBFD0 false, r24 pe24.c, E1): the move
	/// keeps its point (85 adjusts and claims nothing: 6114D0's pick not made) and 86's arrival leaves the locomotor its goal
	/// (7F6940: no vt+624); set by SetDestinationBone for bones 1 / 2 (7F3F00), copied into the dock move's child
	enum { CHILD_AS_TEAM = 1, CHILD_EXIT_PRODUCTION = 2, CHILD_EXACT = 4, CHILD_NO_ADJUST = 8 };
	Int getCursor() const { return m_cursor; }
	void setCursor( Int cursor ) { m_cursor = cursor; }
	const Coord2D &getOffset() const { return m_offset; }
	void setOffset( const Coord2D &offset ) { m_offset = offset; }
	UnsignedInt getFlags() const { return m_flags; }
	void setFlags( UnsignedInt flags ) { m_flags = flags; }

	/// (F2 part 3) the original's +84: the machine's angle (60D7C0: FLT_MAX, none). 803CB0's root state 1 copies the
	/// root's in (609A70), 37 borrows it while it turns to its path (7F7530 / 7EF190), 87 turns to it (7F73E0, 7EF080).
	/// setAngle is 601890: not while the machine is locked (+120)
	Real getAngle() const { return m_angle; }
	void setAngle( Real angle ) { if ( !isLocked() ) m_angle = angle; }

	/// (F3, IDA round 20 20.5.1 / 20.5.3) the original's +108, the goal type (StateMachine_ctor's / init_StateMachine's
	/// argument): 1 (the default) the goal object set (setGoalObject, its vt+60: the id at +40), 0 the owner's current
	/// target (Alt_or892: the AI's target, AI+1156, else its weapon set's; ours AIUpdateInterface::getCurrentVictim)
	Int getGoalType() const { return m_goalType; }
	void setGoalType( Int goalType ) { m_goalType = goalType; }
	/// (F3) 6112F0: the goal object by the goal type
	Object *goalObject();
	/// (F3) the original's +128: the relationship to the target as the attack began (81FCC0's argument; 7F2610 tests it)
	Int getRelationship() const { return m_relationship; }
	void setRelationship( Int relationship ) { m_relationship = relationship; }
	/// (F3) Goal_setPoint: the goal position (+44) and the angle (+84; setAngle: not while locked)
	void setGoalPoint( const Coord3D *pos, Real angle ) { setGoalPosition( pos ); setAngle( angle ); }

protected:
	// snapshot interface
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;

private:
	const SageFsm::MachineDef *m_def;
	std::vector<State *> m_states;	///< the state of each row of m_def
	Int m_cursor;										///< (F2 part 2, see getCursor)
	Coord2D m_offset;
	UnsignedInt m_flags;
	Real m_angle;	///< (F2 part 3, see getAngle)
	Int m_goalType;	///< (F3, see getGoalType)
	Int m_relationship;	///< (F3, see getRelationship)
};

//-----------------------------------------------------------------------------------------------------------
/// the base of the table-driven states: by default it only runs its row's child machine (if any)
class SageState : public State
{
	MEMORY_POOL_GLUE_ABC( SageState )

public:
	SageState( StateMachine *machine, const SageFsm::StateDef &def );

	virtual StateReturnType onEnter() override;				///< builds and enters the child machine
	virtual StateReturnType update() override;				///< runs the child machine
	virtual void onExit( StateExitType status ) override;	///< releases the child machine

	/// 7F10A0 (E1): as its child machine's state is (16 in 0 GuardIdle), and idle when that is in none
	virtual Bool isIdle() const override
	{
		if ( ( m_def->flags & SageFsm::SF_IDLE ) != 0 )
			return true;
		if ( m_child == nullptr )
			return false;
		const State *state = m_child->getCurrent();
		return state != nullptr ? state->isIdle() : m_child->isBetweenStates() && SageFsm::restOf112();
	}
	/// (F4) also while its child machine's current state is one (attack-move's / guard's 10: as Generals'
	/// AIAttackMoveToState, whose isAttack is its attack machine's)
	virtual Bool isAttack() const override
	{
		return ( m_def->flags & SageFsm::SF_ATTACK ) != 0 || ( m_child && m_child->getCurrent() && m_child->getCurrent()->isAttack() );
	}
	/// (F5) also its child machine's current state's (as Generals' AIGuardState::isGuardIdle)
	virtual Bool isGuardIdle() const override
	{
		return ( m_def->flags & SageFsm::SF_GUARD_IDLE ) != 0 || ( m_child && m_child->getCurrent() && m_child->getCurrent()->isGuardIdle() );
	}
	virtual Bool isBusy() const override { return ( m_def->flags & SageFsm::SF_BUSY ) != 0; }

	const SageFsm::StateDef &getDef() const { return *m_def; }
	SageChildMachine *getChild() const { return m_child; }
	/// (+44) the point its machine was given, in place of State's: a goal object's place is asked of the object
	const Coord3D *getMachineGoalPosition() const { return SageStateKernel::point( *const_cast<SageState *>( this )->getMachine() ); }
	/// (F3) the definition of the child machine this state builds: its row's, unless the class picks another (the
	/// original's factory slot of the state, vt+80: the attack roots ask the main machine's +0x50 / +0x54 / +0x58)
	virtual const SageFsm::MachineDef *childDef() { return m_def->child; }

protected:
	StateReturnType enterChild();						///< (re)builds the row's child machine and enters its default state
	StateReturnType updateChild();					///< one step of the child machine (STATE_CONTINUE without one)
	void releaseChild();										///< the child's state leaves (EXIT_RESET) and the child goes
	/// a new child machine, before it enters its default state: by default it gets this machine's goal object and position
	virtual void prepareChild( SageChildMachine *child );

	// snapshot interface
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;

	const SageFsm::StateDef *m_def;
	SageChildMachine *m_child;
};

//-----------------------------------------------------------------------------------------------------------
/// SageFsm::RESET_MACHINE (999997): entered, it resets its machine (resetToDefaultState: on a SageMachine, a temporary
/// state ends first, AIStateMachine's); if the machine is locked it stays and tries again at each update
class SageResetState : public State
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( SageResetState, "SageResetState" )

public:
	SageResetState( StateMachine *machine );

	virtual StateReturnType onEnter() override;
	virtual StateReturnType update() override;

protected:
	// snapshot interface
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;
};

//-----------------------------------------------------------------------------------------------------------
/// (F2 part 3, IDA round 19 19.6.3.1, E1) a number a child machine's rows go to that none of its rows is (802830
/// Exact's 84): 609B20 (fsm19.c 144-203) lets the current state leave, leaves the machine with none and goes on (0);
/// the machine's update with no state fails (6039A0, round 11 fsm_core.c 254-315: -2). Ours: this state under that
/// number: entered, it goes on; its update fails, and so does the machine (its success and failure:
/// EXIT_MACHINE_WITH_FAILURE). CSE_RA3_UNDEFINED_STATE_OLD=1: none made, the number the machine's end with success
class SageEmptyState : public State
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( SageEmptyState, "SageEmptyState" )

public:
	SageEmptyState( StateMachine *machine );

	virtual StateReturnType onEnter() override;
	virtual StateReturnType update() override;

protected:
	// snapshot interface
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;
};

//-----------------------------------------------------------------------------------------------------------
/// a gap row: a state the engine does not have yet; it is idle and does nothing
class SageGapState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( SageGapState, "SageGapState" )

public:
	SageGapState( StateMachine *machine, const SageFsm::StateDef &def );

	virtual StateReturnType onEnter() override;
	virtual StateReturnType update() override;
	virtual void onExit( StateExitType status ) override;
	virtual Bool isIdle() const override { return true; }

protected:
	// snapshot interface
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;

};
