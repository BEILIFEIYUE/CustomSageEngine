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

// RA3StateMachine.h -- CustomSageEngine: the AI state machine of Red Alert 3 / Uprising units (the four-line plan, S).
//
// Generals' AIStateMachine and all its states stay as they are. Red Alert 3's units get their own machine, built from
// AIUpdateInterface::makeStateMachine for objects of the Red Alert 3 rule set (CustomSageRules::ruleSetOf). It derives from
// AIStateMachine because AIUpdateInterface and the states use its goal object / position / path; the RA3 states,
// transitions and command layer (S3: a command state machine per kind of order, a weapon state machine per weapon slot,
// abilities' fixed state sequences, passive states, stances; IDA round 11, batch 1) are defined here and only here.
//
// S2 (first half): the machine was built with exactly AIStateMachine's states. The modules that command units directly
// go through RA3Orders. Not yet here: the Red Alert 3 patches inside AIStates.cpp / AIUpdate.cpp (S2, second half),
// and the AI modules with machines of their own (JetAIUpdate, TransportAIUpdate ...: they keep theirs).
//
// S3-0 (now, claude/RA3 state machine design S1, section 2.1; the audit claude/S3-0 state number translation audit): the states have Red
// Alert 3's own numbers (its AIStateType: the IDA round 11 table, factory_effective_states.tsv, mode 0; the mode 7
// UnitAIStateMachine uses the same numbers). They are still Generals' state classes, so the game is the same as before.
// The engine's shared code keeps asking in Generals' numbers: AIStateMachine::setState / setTemporaryState take an
// AIStateType and this machine turns it into its own number (machineStateFor); AIUpdateInterface::getAIStateType,
// getCurrentStateID and the other readers turn the machine's number back (aiStateTypeOf). The machine itself (its
// transitions, StateMachine::xfer, AIStateMachine::setState's "has it changed") works on its own numbers.
//   - Generals' states that Red Alert 3 does not have (Hunt, Rappel, ExitInstantly, GetRepaired, HackInternet,
//     CombatDrop) get GENERALS_ONLY_BASE + their AIStateType;
//   - Red Alert 3's states that Generals does not have (96 DoSpecialPower, 95 HoldFire, 93 Aggressive, 77 Garrisoned,
//     107 ParachuteToGround ...) answer RA3_ONLY_BASE + their number to a reader of AIStateType: no Generals value, so no
//     comparison holds (the user's caution, 10-31: never a "nearly the same" Generals state). Each such answer is
//     written to the gap log once ("[ra3gap]", CSE_RA3_GAP=1). None of them is defined yet (S3-1 on).
// CSE_RA3_FSM_LOG=1 prints, for every AI object created, which machine it got.

#pragma once

#include "GameLogic/SageAIStates.h"

/// Red Alert 3's state numbers (its AIStateType) and the translation to and from Generals' AIStateType
namespace RA3States
{
	enum : StateID
	{
		IDLE = 0, MOVE_TO = 1, FOLLOW_WAYPOINT_PATH_AS_TEAM = 2, FOLLOW_WAYPOINT_PATH = 3,
		FOLLOW_WAYPOINT_PATH_AS_TEAM_EXACT = 4, FOLLOW_WAYPOINT_PATH_EXACT = 5, FOLLOW_PATH = 6,
		FOLLOW_EXITPRODUCTION_PATH = 7, WAIT = 8, ATTACK_POSITION = 9, ATTACK_OBJECT = 10, FORCE_ATTACK_OBJECT = 11,
		ATTACK_AND_FOLLOW_OBJECT = 12, DEAD = 13, DOCK = 14, ENTER = 15, GUARD = 16, WANDER = 17, PANIC = 18,
		MOVE_AWAY_PANIC = 19, FEAR = 20,
		ATTACK_SQUAD = 22, GUARD_TUNNEL_NETWORK = 24, MOVE_OUT_OF_THE_WAY = 26, MOVE_AND_TIGHTEN = 27,
		MOVE_AND_EVACUATE = 28, MOVE_AND_EVACUATE_AND_EXIT = 29, MOVE_AND_DELETE = 30, ATTACK_AREA = 31,
		ATTACK_MOVE_TO = 33, ATTACKFOLLOW_WAYPOINT_PATH = 34, ATTACKFOLLOW_WAYPOINT_PATH_AS_TEAM = 35,
		FACE_OBJECT = 36, FACE_POSITION = 37, EXIT = 38, PICK_UP_CRATE = 39, MOVE_AWAY_FROM_REPULSORS = 40,
		WANDER_IN_PLACE = 41, BUSY = 42, GUARD_RETALIATE = 60,
		// Red Alert 3's own (mode 7, UnitAIStateMachine), not defined yet
		FOLLOW_PATH_AS_TEAM = 52, MOVE_TO_GOAL_AND_ENTER = 54, MOVE_TO_AND_COLLECT = 55,
		ATTACKMOVE_FOLLOW_PATH_AS_TEAM = 59, PREPARE_FOR_BOARDING = 68, GARRISONED = 77, MOVE_TO_COVER = 78,
		GUARD_AREA = 79, GUARD_OBJECT = 80, COMBINED_UNIT = 81, UNDEPLOY = 82, FIND_COVER = 88, IN_COVER = 90, AGGRESSIVE = 93,
		HOLD_GROUND = 94, HOLD_FIRE = 95, DO_SPECIAL_POWER = 96, PARACHUTE_TO_GROUND = 107,
		// numbers outside both games' states
		GENERALS_ONLY_BASE = 2000,	///< + AIStateType: a Generals state Red Alert 3 does not have, in this machine
		RA3_ONLY_BASE = 10000,			///< + the number: what an RA3-only state answers as an AIStateType
	};

	/// this machine's number for a Generals AIStateType (the machine's own ids, 9998 / 9999 and above, as they are)
	StateID fromGenerals( StateID aiStateType );
	/// the AIStateType a state of this machine answers to (RA3_ONLY_BASE + n when Generals has none)
	StateID toGenerals( StateID ra3State );
	/// the original's name of a state number ("" when not known)
	const char *name( StateID ra3State );
}

class RA3StateMachine : public SageAIStateMachine
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3StateMachine, "RA3StateMachine" );

public:
	RA3StateMachine( Object *owner, AsciiString name );

	/// does this object's AI get an RA3StateMachine (when its AI module has no machine of its own)
	static Bool usedFor( const Object *obj );

	virtual StateID machineStateFor( StateID aiStateType ) const override { return RA3States::fromGenerals( aiStateType ); }
	virtual StateID aiStateTypeOf( StateID machineState ) const override { return RA3States::toGenerals( machineState ); }
};

/// CustomSageEngine (S3-2): Red Alert 3's "allowed to fire a frame ahead" (firesOnEntry) for this object (its rule set);
/// CSE_RA3_FSM_PERMIT_OLD=1: as Generals (the aim and the fire states take turns while the weapon reloads, so a shot
/// waits for every other frame)
Bool ra3WeaponPermit(const Object *obj);
/// (S3-2) an aim's check passed this frame: FALSE while the weapon is between shots or reloading (it keeps aiming);
/// fireOnEntry: whether it passed the frame before too (permitFrame: the last frame it passed)
Bool ra3AimPermits(const Weapon *weapon, UnsignedInt &permitFrame, Bool &fireOnEntry);
/// (S3-2, IDA round 13 sec. 13.6.1) Red Alert 3's attack turns the body towards the target while the turret aims;
/// CSE_RA3_FSM_BODYAIM_OLD=1: not (Generals)
Bool ra3BodyAims(const Object *obj);
