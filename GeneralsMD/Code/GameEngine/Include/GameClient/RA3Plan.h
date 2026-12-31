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

// ---------------------------------------------------------------------------
// RA3Plan.h -- CustomSageEngine (Red Alert 3, R11.3): Red Alert 3's planning mode (its PlanningMode button and key, CTRL+Z).
//
// Its description (DESC:PlanningMode): "give coordinated commands to multiple units ... Left-click icon then issue a
// sequence of commands as needed. Left-click icon again to make units execute the plan." Done here so:
//   - while the mode is on, the orders the player gives (to move, attack, attack move, force move or attack, move
//     backwards, enter, guard, a unit's ability; the right click's and the interface's alike) are not given: each is
//     the next step of every unit it is for (the ones selected; an ability: its unit), a line on the ground from the
//     unit through its steps' places (W3DWaypointBuffer), the sound MiscAudio's PlanningModeOrderGiven;
//   - the mode off: the plan is carried out, step by step: every unit's first step at once, the next when all the units
//     of this one have done theirs (idle again, or dead; a guard order once given; an order not seen to make its unit
//     busy within 2 seconds: done); the orders given as the player's own (a selection of the step's units, the order,
//     the player's selection again), so they are recorded and sent as his;
//   - the mode on again while a plan is carried out: the new steps come after the one being carried out;
//   - an order the player gives himself to a unit of the plan takes it out of the plan.
// That the units wait for each other at each step is how the planning mode of Command & Conquer 3 and Red Alert 3 is
// described; how the original decides that a step is done has not been checked.
// Only the interface uses it; the logic sees the orders it gives (the replays have them, not the plan).
//
// (S3-1, 11-01: so above only with CSE_RA3_PLAN_UI_OLD=1, or CSE_RA3_ORDERCHAIN_OLD=1) As the original (IDA round 11,
// 11.4; round 13, 13.4): the button and its key send the order mode (MSG_RA3_ORDER_MODE 2 on, 0 off), and the waypoint
// mode (its button, ALT held) is the queue mode (1); the logic keeps the orders in each unit's chain
// (GameLogic/RA3OrderChain) and, the planning mode off, starts every unit's planned orders at once, each unit going on
// to its next when it has done one (no unit waits for another: the original has no such step). The plan's counts and
// lines are the local player's chains.
// ---------------------------------------------------------------------------

#pragma once

#include "Common/GameType.h"
#include "Lib/BaseType.h"

#include <vector>

namespace RA3Plan
{

/// the planning mode is on (the player's orders are kept as the plan)
Bool planning();
/// on: the mode on (a plan carried out goes on); off: the plan kept is carried out
void setPlanning(Bool on);
/// the plan dropped (and the mode off)
void cancel();
/// (S3-1) the waypoint mode as the original's queue mode: on (its button, ALT held) or off. FALSE: not so here (the old
/// way: Generals' waypoint mode does it)
Bool setQueue(Bool on);
/// (S3-1) the queue mode is on
Bool queueing();
/// (S3-1) the orders go into the logic's chains (Red Alert 3, not the old way)
Bool chainMode();
/// a plan being carried out
Bool executing();
/// the steps kept, the step being carried out (from 1; 0: none), the units in the plan
Int stepCount();
Int currentStep();
Int unitCount();
/// each unit's line of the plan: its position, then its steps' places still to come
void lines(std::vector<std::vector<Coord3D> > &out);
/// each client frame (the message stream's translator is attached the first time)
void update();
/// the game ended: nothing kept
void reset();

} // namespace RA3Plan
