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

// RA3StateMachine.h -- OpenCNC: the AI state machine of Red Alert 3 / Uprising units (the four-line plan, S).
//
// Generals' AIStateMachine and all its states stay as they are. Red Alert 3's units get their own machine, built from
// AIUpdateInterface::makeStateMachine for objects of the Red Alert 3 rule set (OpenCNCRules::ruleSetOf). It derives from
// AIStateMachine because AIUpdateInterface and the states use its goal object / position / path; the RA3 states,
// transitions and command layer (S3: a command state machine per kind of order, a weapon state machine per weapon slot,
// abilities' fixed state sequences, passive states, stances; IDA round 11, batch 1) are defined here and only here.
//
// S2 (first half, now): the machine is built, with exactly AIStateMachine's states, so the game is unchanged bit for bit
// (same states, same save data: StateMachine::xfer does not record the machine's type). The modules that command units
// directly go through RA3Orders. Not yet here: the Red Alert 3 patches inside AIStates.cpp / AIUpdate.cpp (S2, second
// half), and the AI modules with machines of their own (JetAIUpdate, TransportAIUpdate ...: they keep theirs).
// GGC_RA3_FSM_LOG=1 prints, for every AI object created, which machine it got.

#pragma once

#include "GameLogic/AIStateMachine.h"

class RA3StateMachine : public AIStateMachine
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3StateMachine, "RA3StateMachine" );

public:
	RA3StateMachine( Object *owner, AsciiString name );

	/// does this object's AI get an RA3StateMachine (when its AI module has no machine of its own)
	static Bool usedFor( const Object *obj );
};
