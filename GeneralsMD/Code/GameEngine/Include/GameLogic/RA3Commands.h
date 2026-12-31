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
// RA3Commands.h -- CustomSageEngine (Red Alert 3, R7.5): a player's commands in Red Alert 3 mode, as GameMessages.
//
// What a player does goes to the logic as a GameMessage (as Generals' control bar sends them): the interface posts it
// on the message stream, the logic carries it out a frame later (in a network game when every player has it), and
// replays keep it. Red Alert 3's own commands are new messages, added after Generals' (MessageStream.h:
// MSG_RA3_CONSTRUCT ... MSG_RA3_RALLY): the construction yard's queue (build, cancel, put down, walls, hold), a
// factory's units (make, cancel), research, sell, the repair switch, stances, powers (a unit's ability, a building's,
// the player's spell book: Generals' MSG_DO_SPECIAL_POWER* take only Generals' kinds of powers), rally points
// (Generals' MSG_SET_RALLY_POINT checks the way with a locomotor Red Alert 3 has not got). Each names the object it is
// for, and is refused unless the sender controls it. The rest are Generals' own messages, which work as they are:
// selecting (MSG_CREATE_SELECTED_GROUP) and the orders to what is selected (move, attack-move, attack, stop, evacuate,
// enter), protocols (MSG_PURCHASE_SCIENCE).
//
// post* make those messages for the local player (the interface, the scenarios' message mode); not while a replay is
// played back (it brings them). execute() carries out the new ones (GameLogic::logicMessageDispatcher); why one was
// refused goes to the debug log and to setLog's function.
// ---------------------------------------------------------------------------

#pragma once

#include "Common/GameType.h"
#include "Lib/BaseType.h"

#include <vector>

class GameMessage;
class Object;
class Player;
class RA3PlayerTech;
class RA3SpecialPowerTemplate;
class RA3UpgradeTemplate;
class ThingTemplate;

namespace RA3Commands
{

/// (the logic) carries out a MSG_RA3_* message from a player; FALSE if it was refused
Bool execute(GameMessage *msg, Player *player);
/// where refusals are told too (the scenarios' log); nullptr: the debug log only
void setLog(void (*log)(const char *text));
/// how many were refused so far (the order chain asks whether the one it just sent was)
UnsignedInt refusals();
/// (test9) the player the post* functions below speak for: his player index (-1, the default: the local player). Only
/// the original replays (Common/RA3OriginalReplay.h) set it, for the other human of a two-player replay
void setSender(Int playerIndex);

// --- Red Alert 3's commands (the local player's) ---
void postConstruct(const Object *yard, const ThingTemplate *what);
void postCancelConstruct(const Object *yard, const ThingTemplate *what);
void postPlace(const Object *yard, const ThingTemplate *what, const Coord3D &where, Real angle);
void postPlaceLine(const Object *yard, const ThingTemplate *what, const Coord3D &from, const Coord3D &to);
/// building it (a construction yard) or making it (a factory: a unit or an upgrade) on hold, or going on
void postHold(const Object *o, const ThingTemplate *what, const RA3UpgradeTemplate *upgrade, Bool onHold);
void postProduce(const Object *factory, const ThingTemplate *what, Int count);
void postCancelProduce(const Object *factory, const ThingTemplate *what, Int count = 1);
void postResearch(const Object *building, const RA3UpgradeTemplate *upgrade);
void postCancelResearch(const Object *building, const RA3UpgradeTemplate *upgrade);
void postSell(const Object *building);
void postRepair(const Object *building);
Bool repairsAllies();
/// AIUpdateInterface::RA3Stance
void postStance(const std::vector<const Object *> &objects, Int stance);

/// a power (a unit's ability, a building's, the spell book's) from that object: at a place, at an object, or neither;
/// angle: the way it goes (INVALID_ANGLE: none)
/// CustomSageEngine (E121 11-30, the interface package BTN-2; r43_result_A-cont 8-3, R43A-14 / T24-9: one 562 with every point, E1 + E3)
/// more: the places picked after the first (the Surveillance Sweep's second), appended after a 7th argument 0 as their count and
/// themselves (extraPoints); none: the message as before
void postPower(const Object *source, const RA3SpecialPowerTemplate *power, const Coord3D *at, const Object *target, Real angle,
			   const std::vector<Coord3D> *more = nullptr);
/// Cancel/refund a 2-stage Chrono store selection when the player aborts stage-2 aiming (0x007B6240 / 0x004F23E0 case 595)
void postCancelPower(const Object *source, const RA3SpecialPowerTemplate *power);
/// (rules 4, E114 11-30, round 2) the same from the scenario tool: a 7th argument 1, so that a TargetType that does not fit is
/// refused (SpecialPowerModule::ra3TargetValid); (E121 11-30, STP-20) the interface's too now (BTN-3): the 7th argument not read
/// (E133 12-01) more: the places after the first (the scenario tool's "then"), after the 7th argument as postPower's
void postScenarioPower(const Object *source, const RA3SpecialPowerTemplate *power, const Coord3D *at, const Object *target, Real angle,
					   const std::vector<Coord3D> *more = nullptr);
/// CustomSageEngine (E121 11-30, BTN-2) a MSG_RA3_POWER's places after its first (postPower's `more`: after a 7th argument, their count, then
/// the places); none for the messages before (6 or 7 arguments: the replays read as they were)
void extraPoints(const GameMessage *msg, std::vector<Coord3D> &out);
/// under: what is at the place, if anything (514's second argument): on the building itself it has no rally point any more
/// all (its fourth): every building of the player's that can have one
void postRallyPoint(const Object *building, const Coord3D &where, const Object *under = nullptr, Bool all = FALSE);

// --- Generals' messages, as the control bar sends them ---
/// what the following orders are for (a new selection)
void postSelect(const std::vector<const Object *> &objects);
void postMoveTo(const Coord3D &where);
void postAttackMoveTo(const Coord3D &where);
void postAttack(const Object *target);
/// (test scenarios) the attack, or with enters the going in, of one he only remembers in the fog, there or gone; at: where it stood
void postSeenOrder(ObjectID target, const Coord3D &at, Bool enters);
/// (R11.3) the orders of the selection panel's buttons and their keys: force attack (an object, the ground), force move,
/// a waypoint (Generals' messages), reverse move (MSG_RA3_REVERSE_MOVE)
void postForceAttack(const Object *target);
void postForceAttackGround(const Coord3D &where);
void postForceMoveTo(const Coord3D &where);
void postAddWaypoint(const Coord3D &where);
void postReverseMoveTo(const Coord3D &where);
/// (the logic, after the selection was sent where the reverse move order says) the ones whose locomotor can drive backwards
/// do so (AIUpdateInterface::setRA3ReverseMove)
void startReverseMoves(const std::vector<ObjectID> &ids);
void postStop();
/// (S3) a move dragged to face: there, the units turn to the angle (radians; MSG_RA3_MOVE_FACING)
/// attack: they fight on the way (the original's 556, its fourth argument: dragged in the attack move mode, 0xA94520)
void postMoveFacing(const Coord3D &where, Real angle, Bool reverse = FALSE, Int formation = -1, Bool attack = FALSE);
/// (S3-1) the order mode: 0 normal, 1 queue, 2 planning (MSG_RA3_ORDER_MODE; GameLogic/RA3OrderChain.h)
void postOrderMode(Int mode);
/// Uprising's red alert in a Commander's Challenge, with the money it brings (MSG_RA3_RED_ALERT)
void postRedAlert(UnsignedInt money);
void postEvacuate();
void postExit(ObjectID passengerID, ObjectID containerID = INVALID_ID);
void postEnter(const Object *into);
void postPurchaseProtocol(const RA3PlayerTech *tech);

} // namespace RA3Commands
