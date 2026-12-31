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

// RA3OrderChain.h -- CustomSageEngine: Red Alert 3's order chain (the four-line plan, S3-1; IDA round 11, 11.4).
//
// The original keeps a chain of orders for each object. A player's order mode (message 559 in the original; our
// MSG_RA3_ORDER_MODE) says what a new order does:
//   0 normal:   replaces the chain and is carried out at once (as always);
//   1 queue:    goes into the chain before the planning boundary; carried out at once when the chain is empty;
//   2 planning: goes to the end of the chain (after the boundary) and is not carried out.
// The order a unit carries out is the head of its chain (4E3BD0): a chain with one order is an ordinary unit's. (4F23E0, E1) Not every message
// makes an order: firing at the ground, docking, waypoints, guarding, scattering and letting out go to the units straight away in every
// mode; a stance is one only while planning. An ability waits as the head until it can be used (81D5E0); behind one with
// WaypointModeTerminal nothing is planned (4E00A0). CSE_RA3_ORDER_HEAD_OLD=1: a chain has only what was put behind something, and docking
// and firing at the ground are orders, a stance is none, as before.
// Leaving planning mode releases every boundary in the same message: the chains whose head was the boundary start
// their first planned order at once. An object's head order is done (IDA round 13, 13.4: asked once a frame, each
// object on its own) when: a position order, the object near where it was sent or its AI done twice in a row; the move
// dragged to face, every participant near its place or done (a threshold for the group); the others, its AI idle again.
// Then the next one starts. An order is the player's message, kept with its participants: when it starts, it is carried
// out as the player's message for the participants whose head it is then (as a group, so a group move keeps its
// formation). CSE_RA3_ORDERDONE_OLD=1: every order done when the AI is idle (as before round 13).
//
// Only objects of the Red Alert 3 rule set (RA3StateMachine::usedFor) have chains. Orders are the unit orders of the
// message stream (moves, attack moves, force moves, reverse moves, attacks, force attacks, enter); a stop
// clears the chains. CSE_RA3_ORDERCHAIN_OLD=1: no chains (the order mode is ignored), as before.
//
// (S3-1, 11-01) A unit's ability (MSG_RA3_POWER of a unit) goes into its unit's chain too; the interface's planning mode
// button and waypoint (queue) mode send the order mode (GameClient/RA3Plan); the chains are in the CRC (nothing is added
// when there are none). Order mode 3 (ours, not the original's): the planned orders dropped, the mode normal.
// Not as the original yet: "its AI done" is our isIdle (the original asks the AI's slot +520); the chains are not in the save game; a planned
// move back onto the unit's place or an earlier order does not close the plan into a round (4ECBE0, 4E5940, 4E3E50, the order C58EB0).
// CSE_RA3_ORDERCHAIN_LOG=1 prints what happens to the chains.

#pragma once

#include "Lib/BaseType.h"
#include "Common/GameType.h"

#include <cfloat>
#include <map>
#include <vector>

class AIGroup;
class AIUpdateInterface;
class GameMessage;
class Object;
class Player;
class RA3SpecialPowerModule;
class Xfer;
namespace RA3OrderFeedback { struct OrderLineSegment; struct OrderNodeDecal; }

namespace RA3OrderChain
{

/// GameLogic::logicMessageDispatcher, before carrying a message out: the order mode message, and a unit order of a
/// player in queue or planning mode, are taken here (TRUE: not to be carried out now). selection: the player's
Bool takeMessage(GameMessage *msg, Player *player, const std::vector<ObjectID> &selection);

/// while a kept order is being carried out, the objects it is for (the dispatcher's group); null otherwise
const std::vector<ObjectID> *carrying();
/// the dispatcher's group for a kept order: those of carrying() that are there
void fillGroup(AIGroup *group);
std::vector<ObjectID> keptUnits();		///< the same without a group
/// (IDA round 14, 14.6.1) while a kept order is being carried out: all its participants (not only those it is carried
/// out for now) and its places for them (a plain move's auto formation, laid out once, when it is first carried out:
/// the original keeps it on the order, 82B410), laidOut once that was tried. FALSE when no kept order is
Bool carryingOrder(const std::vector<ObjectID> *&participants, std::map<ObjectID, Coord3D> *&places, Bool *&laidOut);
/// (rules 4, M3 commit D; IDA round 21 B 21.5.4) while a kept order is being carried out: each participant's formation
/// slot priority (AI+324, rows + 1 - r), laid out with its places; null when no kept order is
std::map<ObjectID, Int> *carryingFormationPriorities();
/// (RA3GroupOrders) what an order to several units keeps with its places: its number (+20; 0 none yet), and the way its formation faces
/// (+56; FLT_MAX none). null when no kept order is being carried out
struct GroupOrder
{
	UnsignedInt id = 0;
	Real facing = FLT_MAX;
};
GroupOrder *carryingGroupOrder();

/// AIUpdateInterface::update, before and after the state machine: a head order done (the AI idle) gives way to the
/// next. TRUE (after): the object has a chain, so its AI should not sleep
Bool beforeAIUpdate(Object *obj, AIUpdateInterface *ai);
Bool afterAIUpdate(Object *obj, AIUpdateInterface *ai);

/// (7D9F10: 7DA0FF, E2) the chain is looked at twice in each update, both times before the machine runs: again once the command that waited has been given
void secondLook(Object *obj, AIUpdateInterface *ai);

/// (81D400, 832480, 8272B0, E1) where the units of the order now carried out (a kept one, else the first one's head) were sent: their places in the
/// formation, not the ones they pick when they are taken
void noteSlots(ObjectID first, const std::map<ObjectID, Coord3D> &places);

/// (81D5E0) whether its unit may be told to use it now, or the order waits: it is charged, so is the one chained to it, and the unit takes orders
Bool abilityMayBegin(const Object *unit, const RA3SpecialPowerModule *ability);

/// (4E8AA0 with 3, E1) the object's kept orders are dropped, the planned ones too
void drop(ObjectID id);

/// a player's order mode now (0 normal, 1 queue, 2 planning)
Int orderMode(Int playerIndex);

/// how many orders this object's chain has (the head included) and how many of them are planned
void chainOf(ObjectID id, Int &orders, Int &planned);

/// (S3-1) a player's chains, for the interface (its lines, the planning mode's counts): each object's orders, how many of
/// them are planned (the last ones) and how many before the boundary, the places they go
struct ChainView
{
	ObjectID id = INVALID_ID;
	Int orders = 0;
	Int planned = 0;
	Int active = 0;
	std::vector<Coord3D> places;
	std::vector<Bool> placePlanned;
};
void chainsOf(Int playerIndex, std::vector<ChainView> &out);

/// Read-only client visual hooks for OrdersManager (0x005F0C80, 0x005FC330, 0-CRC)
Bool hasPendingOrderFeedback();
void flushOrderFeedback();
void buildVisualChainForObject(const Object *obj,
                               std::vector<RA3OrderFeedback::OrderLineSegment> &outLines,
                               std::vector<RA3OrderFeedback::OrderNodeDecal> &outDecals);
void collectChainedObjectIDs(Int playerIndex, std::vector<ObjectID> &out);

/// (S3-1) GameLogic::getCRC: the chains and the order modes (nothing when there are none)
void xferCRC(Xfer *xfer);

/// GameLogic::reset: no chains, every player in normal mode
void reset();

}
