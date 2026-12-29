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

// RA3OrderChain.cpp -- see RA3OrderChain.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/LogicSwitch.h"

#include "GameLogic/RA3OrderChain.h"

#include "Common/MessageStream.h"
#include "Common/Player.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameClient/RA3OrderFeedback.h"
#include "GameLogic/AI.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/RA3EmotionTrackerUpdate.h"
#include "GameLogic/Module/RA3SpecialAbilityUpdate.h"
#include "GameLogic/Module/RA3SpecialPowerModule.h"
#include "GameLogic/Module/RA3StancesBehavior.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/RA3CollectState.h"
#include "GameLogic/RA3Commands.h"
#include "GameLogic/RA3GameLogic.h"
#include "GameLogic/RA3GroupOrders.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/RA3Scripts.h"
#include "GameLogic/RA3SpecialPowerTemplate.h"
#include "GameLogic/RA3StateMachine.h"

#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <algorithm>
#include <cmath>
#include <map>

namespace
{

/// an order: the player's message, kept, with the objects it was given to
struct Order
{
	GameMessage *msg = nullptr;
	std::vector<ObjectID> participants;
	Int refs = 0;	///< the chains that have it
	// (IDA round 13, 13.4.1) when it is done
	std::map<ObjectID, Coord3D> slots;	///< (a position order, its +68) where each participant was sent (noteSlots; without it its goal at its first check)
	UnsignedInt successes = 0;	///< (81D400's counter, shared by the participants) checks in a row that found an AI done
	Bool allThere = FALSE;	///< (556, 832480) every participant was there once: done for all of them
	// (IDA round 14, 14.6.1) a plain move's auto formation: each participant's place, laid out when first carried out
	std::map<ObjectID, Coord3D> formation;
	Bool formationLaidOut = FALSE;
	std::map<ObjectID, Int> formationPrio;	///< (rules 4, M3 commit D) each participant's slot priority (AI+324), with formation
	Bool sent = FALSE;		///< (81D5E0, the order's +38) an ability's: its unit was told to use it
	mutable Coord3D lastPlace = {0.0f, 0.0f, 0.0f};	///< (81CD20, 81D020) where its target was when somebody last asked; for the interface only
	mutable Bool placeKnown = FALSE;
	Bool patrol = FALSE;	///< (7ED800, a move's +64) it is walked again and again: who is not to hold his fire attacks on the way
	UnsignedInt again = 0;	///< (4E58A0, its +24) the copy of it that everybody gets behind the rest of his chain
	Bool gathers = FALSE;	///< (C58EB0) the end of a round: no order, but everybody waits here for the others
	Bool gathered = FALSE;	///< (its +64) they were all there
	std::vector<ObjectID> awaited;	///< (its +36) who has not come yet
	RA3OrderChain::GroupOrder group;
};

/// an object's chain: orders (0: what it was doing when an order was queued behind it), the last "planned" of them
/// after the planning boundary
struct Chain
{
	std::vector<UnsignedInt> orders;
	Int planned = 0;
	Bool headStarted = FALSE;
	Bool kept = FALSE;		///< an order was put behind another, or planned, since the chain began: what the interface shows
	UnsignedInt loop = 0;			///< (its +32) the order a round begins with that goes on for good; 0: none
	UnsignedInt loopPlanned = 0;	///< (its +36) the same of what is planned
	Coord3D from = {0.0f, 0.0f, 0.0f};	///< (its +4) where its first order began, then where the last one ended
	UnsignedInt checkedFrame = 0;	///< (IDA round 13) the frame + 1 its head order was last checked (once a frame)
	Int active() const { return (Int)orders.size() - planned; }
};

std::map<UnsignedInt, Order> s_orders;
std::map<ObjectID, Chain> s_chains;
std::map<Int, Int> s_modes;
UnsignedInt s_nextOrder = 1;
const std::vector<ObjectID> *s_carrying = nullptr;
UnsignedInt s_carryingOrder = 0;	///< (IDA round 14) the order s_carrying is for
UnsignedInt s_pendingFeedbackOrder = 0;
std::vector<ObjectID> s_pendingFeedbackUnits;

Bool oldWay()
{
	const Bool old = GGC_LOGIC_ENV("GGC_RA3_ORDERCHAIN_OLD") && GGC_LOGIC_ENV("GGC_RA3_ORDERCHAIN_OLD")[0] == '1';
	return old;
}

void say(const char *fmt, ...)
{
	static const Bool on = getenv("GGC_RA3_ORDERCHAIN_LOG") != nullptr;
	if (!on)
		return;
	char text[512];
	va_list args;
	va_start(args, fmt);
	vsnprintf(text, sizeof(text), fmt, args);
	va_end(args);
	fprintf(stderr, "[orders] frame %u %s\n", TheGameLogic ? TheGameLogic->getFrame() : 0u, text);
}

/// GGC_RA3_ORDERDONE_OLD=1: an order is done when the object's AI is idle (as from S3-1 to IDA round 13)
Bool doneOld()
{
	const Bool old = GGC_LOGIC_ENV("GGC_RA3_ORDERDONE_OLD") && GGC_LOGIC_ENV("GGC_RA3_ORDERDONE_OLD")[0] == '1';
	return old;
}

/** GGC_RA3_ORDER_HEAD_OLD=1: a chain has only what was put behind something; what a unit does without one, or its AI not being idle, stands
	for the order it carries out (as from S3-1 on), and which messages make an order is as then */
Bool headKept()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_ORDER_HEAD_OLD");
	return Sage::isRedAlert3Family() && !(old != nullptr && old[0] == '1');
}

/** GGC_RA3_ORDER_LOOKS_OLD=1: a chain is looked at once in a frame, and what an ability's order was told as it began does not count as a look */
Bool looksTwice()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_ORDER_LOOKS_OLD");
	return headKept() && !doneOld() && !(old != nullptr && old[0] == '1');
}

/// GGC_RA3_ORDER_SLOT_OLD=1: a move is over near the place its unit picked, the dragged one without those who have left it
Bool slotsKept()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_ORDER_SLOT_OLD");
	return headKept() && !(old != nullptr && old[0] == '1');
}

/** 4F23E0: which messages give their order to the order manager (CD8CC0): moves (532, 533, 534, 566: 4F1220), the drag (556: 4F1190), attacks
	(525, 526: 4EC7D0), going in (528: 4EC830), abilities (510 .. 513), and a stance (558: 4EC8F0) while planning only: its order is one that
	is carried out at once, whatever comes before it, in any other mode. Firing at the ground (527), docking (530), waypoints, guarding,
	scattering and letting out are told the units straight away in every mode, and leave the chain alone */
Bool isOrder(GameMessage::Type type, Int mode)
{
	switch (type)
	{
		case GameMessage::MSG_DO_MOVETO:
		case GameMessage::MSG_DO_ATTACKMOVETO:
		case GameMessage::MSG_DO_FORCEMOVETO:
		case GameMessage::MSG_RA3_REVERSE_MOVE:
		case GameMessage::MSG_RA3_MOVE_FACING:
		case GameMessage::MSG_DO_ATTACK_OBJECT:
		case GameMessage::MSG_DO_FORCE_ATTACK_OBJECT:
		case GameMessage::MSG_ENTER:
		case GameMessage::MSG_RA3_POWER:
			return TRUE;
		case GameMessage::MSG_DO_SALVAGE:		// (529: 4EC890) with or without the state 55: keptCopyOf
			return TRUE;
		case GameMessage::MSG_RA3_STANCE:
			return mode == 2;
		default:
			return FALSE;
	}
}

/// GGC_RA3_PLAN_LOOP_OLD=1: a move back to where the plan came by is a move like another, no round
Bool loopsOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_PLAN_LOOP_OLD");
	return headKept() && !(old != nullptr && old[0] == '1');
}

/// the messages 4F1220 (the moves) and 4F1190 (the drag) are sent for: only they close a round, and only their places are places on one (7F2FB0, 7F2F20)
Bool isMove(GameMessage::Type type)
{
	return type == GameMessage::MSG_DO_MOVETO || type == GameMessage::MSG_DO_ATTACKMOVETO || type == GameMessage::MSG_DO_FORCEMOVETO
		|| type == GameMessage::MSG_RA3_REVERSE_MOVE || type == GameMessage::MSG_RA3_MOVE_FACING;
}

/// the crate a MSG_DO_SALVAGE sends for, while it is there (82A8F0: gone or dead is none)
Object *crateOf(const GameMessage *msg)
{
	Object *crate = msg->getArgumentCount() > 1 ? TheGameLogic->findObjectByID(msg->getArgument(1)->objectID) : nullptr;
	return crate != nullptr && !crate->isEffectivelyDead() ? crate : nullptr;
}

/// the same with GGC_RA3_ORDER_HEAD_OLD=1
Bool isOrderOld(GameMessage::Type type)
{
	switch (type)
	{
		case GameMessage::MSG_DO_MOVETO:
		case GameMessage::MSG_RA3_MOVE_FACING:
		case GameMessage::MSG_DO_ATTACKMOVETO:
		case GameMessage::MSG_DO_FORCEMOVETO:
		case GameMessage::MSG_RA3_REVERSE_MOVE:
		case GameMessage::MSG_DO_ATTACK_OBJECT:
		case GameMessage::MSG_DO_FORCE_ATTACK_OBJECT:
		case GameMessage::MSG_DO_FORCE_ATTACK_GROUND:
		case GameMessage::MSG_ENTER:
		case GameMessage::MSG_DO_SALVAGE:
		case GameMessage::MSG_DOCK:
		case GameMessage::MSG_RA3_POWER:	// (S3-1) a unit's ability (IDA round 11, 11.4: some abilities go into the chain)
			return TRUE;
		default:
			return FALSE;
	}
}

/** (each kind of order's +32: a move its place, 7ED7F0; an attack and going in where the target is now, 81CD20, 81D020; an ability its place,
	else its target, 81DA50; a stance none, 7ED790) where an order goes, for the interface's lines. A target that is gone: where it was */
Bool placeOf(const Order &o, Coord3D &at)
{
	const GameMessage *m = o.msg;
	const auto place = [m, &at](Int i) -> Bool
	{
		if (i >= m->getArgumentCount() || m->getArgumentDataType(i) != ARGUMENTDATATYPE_LOCATION)
			return FALSE;
		at = m->getArgument(i)->location;
		return TRUE;
	};
	const auto target = [m, &o, &at](Int i) -> Bool
	{
		if (i >= m->getArgumentCount() || m->getArgumentDataType(i) != ARGUMENTDATATYPE_OBJECTID)
			return FALSE;
		if (const Object *t = TheGameLogic->findObjectByID(m->getArgument(i)->objectID))
		{
			o.lastPlace = *t->getPosition();
			o.placeKnown = TRUE;
		}
		at = o.lastPlace;
		return o.placeKnown;
	};
	switch (m->getType())
	{
		case GameMessage::MSG_RA3_POWER:
		{
			const Int how = m->getArgumentCount() > 2 ? m->getArgument(2)->integer : 0;		// (1 at a place, 2 at an object)
			return how == 1 ? place(3) : how == 2 && target(4);
		}
		case GameMessage::MSG_DO_ATTACK_OBJECT:
		case GameMessage::MSG_DO_FORCE_ATTACK_OBJECT:
		case GameMessage::MSG_DOCK:
			return target(0);
		case GameMessage::MSG_ENTER:
			return target(1);
		case GameMessage::MSG_DO_SALVAGE:		// (81D020)
			return target(1) || place(0);
		case GameMessage::MSG_RA3_STANCE:
			return FALSE;
		default:
			return place(0);
	}
}

/// who can have a chain: it is there, alive, and has an AI (81D400, 81D5E0, 831E90: without them an order is over)
Object *chained(ObjectID id)
{
	Object *unit = TheGameLogic->findObjectByID(id);
	if (unit == nullptr || unit->isEffectivelyDead() || unit->getAI() == nullptr)
		return nullptr;
	return unit;
}

/// the ability an order is for, of its unit; nullptr: no ability's, or the unit has it no more
RA3SpecialPowerModule *abilityOf(const Order &order, Object *unit)
{
	const GameMessage *m = order.msg;
	if (m->getType() != GameMessage::MSG_RA3_POWER || m->getArgumentCount() < 2 || TheRA3SpecialPowerStore == nullptr)
		return nullptr;
	const RA3SpecialPowerTemplate *power = TheRA3SpecialPowerStore->findSpecialPowerTemplateByID(static_cast<UnsignedInt>(m->getArgument(1)->integer));
	return power != nullptr ? RA3ObjectExtension::specialPowerModule(unit, power) : nullptr;
}

/// (81D5E0, 4D7190) the ability that is used right after this one (its data's +212, ChainedButton), of the same unit; nullptr: none.
/// GGC_RA3_ORDER_CHAINED_OLD=1: nobody asks for it
const RA3SpecialPowerModule *chainedWith(const Object *unit, const RA3SpecialPowerModule *ability)
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_ORDER_CHAINED_OLD");
	const RA3SpecialPowerTemplate *power = ability->getSpecialPowerTemplate();
	if (power == nullptr || (old != nullptr && old[0] == '1'))
		return nullptr;
	for (BehaviorModule **m = unit->getBehaviorModules(); *m != nullptr; ++m)
	{
		const RA3SpecialAbilityUpdate *use = dynamic_cast<const RA3SpecialAbilityUpdate *>(*m);
		if (use == nullptr || !use->ra3IsForPower(power))
			continue;
		const RA3SpecialPowerTemplate *next = use->ra3ChainedPower();
		return next != nullptr ? RA3ObjectExtension::specialPowerModule(unit, next) : nullptr;
	}
	return nullptr;
}

/// (81D5E0) its turn comes: it is charged, so is the one chained to it, and its unit takes commands (77 IGNORE_AI_COMMAND,
/// 93 IS_LEAVING_FACTORY, and the AI's +1094, an emotion's PREVENT_PLAYER_COMMANDS). Charged is a percentage of 1 (81D694, 81D6E5, E2: +12, not +8): one
/// that was full when its unit was stunned is, though it is not ready: its order does not wait till the unit comes round, it is refused and over
Bool abilityMayStart(const Object *unit, const RA3SpecialPowerModule *ability)
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_ORDER_CHAINED_OLD");
	if (!(old != nullptr && old[0] == '1') && RA3EmotionTrackerUpdate::ra3IsEmotionPreventingPlayerCommands(unit))
		return FALSE;
	const RA3SpecialPowerModule *chained = chainedWith(unit, ability);
	if (chained != nullptr && chained->getPercentReady() < 1.0f)
		return FALSE;
	static const Int s_ignores = RA3WeaponStatuses::statusIndex("IGNORE_AI_COMMAND");
	static const Int s_leaves = RA3WeaponStatuses::statusIndex("IS_LEAVING_FACTORY");
	return ability->getPercentReady() >= 1.0f && !(s_ignores >= 0 && RA3WeaponStatuses::isOn(unit, s_ignores)) && !(s_leaves >= 0 && RA3WeaponStatuses::isOn(unit, s_leaves));
}

GameMessage *copyOf(const GameMessage *m)
{
	GameMessage *c = newInstance(GameMessage)(m->getType());
	c->friend_setPlayerIndex(m->getPlayerIndex());
	for (Int i = 0; i < m->getArgumentCount(); ++i)
	{
		const GameMessageArgumentType *a = m->getArgument(i);
		switch (m->getArgumentDataType(i))
		{
			case ARGUMENTDATATYPE_INTEGER: c->appendIntegerArgument(a->integer); break;
			case ARGUMENTDATATYPE_REAL: c->appendRealArgument(a->real); break;
			case ARGUMENTDATATYPE_BOOLEAN: c->appendBooleanArgument(a->boolean); break;
			case ARGUMENTDATATYPE_OBJECTID: c->appendObjectIDArgument(a->objectID); break;
			case ARGUMENTDATATYPE_DRAWABLEID: c->appendDrawableIDArgument(a->drawableID); break;
			case ARGUMENTDATATYPE_TEAMID: c->appendTeamIDArgument(a->teamID); break;
			case ARGUMENTDATATYPE_LOCATION: c->appendLocationArgument(a->location); break;
			case ARGUMENTDATATYPE_PIXEL: c->appendPixelArgument(a->pixel); break;
			case ARGUMENTDATATYPE_PIXELREGION: c->appendPixelRegionArgument(a->pixelRegion); break;
			case ARGUMENTDATATYPE_TIMESTAMP: c->appendTimestampArgument(a->timestamp); break;
			case ARGUMENTDATATYPE_WIDECHAR: c->appendWideCharArgument(a->wChar); break;
			default: break;
		}
	}
	return c;
}

/** (4F23E0's 525, 526, 528 and 529, E1: 4D5A10, then the order of 532) what the order is for is gone, or was only remembered: a move from the start, which
	* is over when they are there. GGC_RA3_ORDER_GONE_OLD=1: an order of its own kind, over at once; also for what nobody saw */
Bool goneIsNoOrder()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_ORDER_GONE_OLD");
	return !(old != nullptr && old[0] == '1');
}

GameMessage *keptCopyOf(GameMessage *m, const Player *player)
{
	const Coord3D *to = !goneIsNoOrder() ? nullptr : RA3GameLogic::goesThereInstead(m, player);
	if (m->getType() == GameMessage::MSG_DO_SALVAGE && !RA3Collect::on())
		to = &m->getArgument(0)->location;		// (sent for a crate is a walk to it without the state 55, and waits its turn as one)
	if (to == nullptr)
		return copyOf(m);
	GameMessage *move = newInstance(GameMessage)(GameMessage::MSG_DO_MOVETO);
	move->friend_setPlayerIndex(m->getPlayerIndex());
	move->appendLocationArgument(*to);
	return move;
}

void release(UnsignedInt orderId)
{
	if (orderId == 0)
		return;
	std::map<UnsignedInt, Order>::iterator o = s_orders.find(orderId);
	if (o != s_orders.end() && --o->second.refs <= 0)
	{
		deleteInstance(o->second.msg);
		s_orders.erase(o);
	}
}

void clearChain(ObjectID id)
{
	std::map<ObjectID, Chain>::iterator c = s_chains.find(id);
	if (c == s_chains.end())
		return;
	for (UnsignedInt orderId : c->second.orders)
		release(orderId);
	s_chains.erase(c);
	say("object %u: chain cleared", (unsigned)id);
}

/// (82B180, 82AD10) the message a move of a round is carried out with by those who attack on their way; nullptr: as it is
GameMessage *patrolMessage(const Order &order)
{
	const GameMessage *m = order.msg;
	if (!order.patrol || m->getType() == GameMessage::MSG_DO_ATTACKMOVETO)
		return nullptr;
	if (m->getType() == GameMessage::MSG_RA3_MOVE_FACING)
	{
		if (m->getArgumentCount() != 4)
			return nullptr;		// (it is one already)
		GameMessage *copy = copyOf(m);
		copy->appendBooleanArgument(TRUE);
		return copy;
	}
	GameMessage *copy = newInstance(GameMessage)(GameMessage::MSG_DO_ATTACKMOVETO);
	copy->friend_setPlayerIndex(m->getPlayerIndex());
	copy->appendLocationArgument(m->getArgument(0)->location);
	return copy;
}

/// sends a message to the logic as an order of the chains for these objects
void dispatchFor(GameMessage *msg, UnsignedInt orderId, const std::vector<ObjectID> &ids)
{
	const std::vector<ObjectID> *was = s_carrying;
	const UnsignedInt wasOrder = s_carryingOrder;
	s_carrying = &ids;
	s_carryingOrder = orderId;
	TheGameLogic->logicMessageDispatcher(msg, nullptr);
	s_carrying = was;
	s_carryingOrder = wasOrder;
}

/// carries a kept order out for these objects (the player's message, these as the selection)
void carryOut(UnsignedInt orderId, const std::vector<ObjectID> &ids)
{
	std::map<UnsignedInt, Order>::iterator o = s_orders.find(orderId);
	if (o == s_orders.end() || ids.empty())
		return;
	GameMessage *msg = o->second.msg;
	if (o->second.gathers)
	{
		// (8273F0) the first to come waits for all, each one who comes for one less
		Order &end = o->second;
		if (!end.gathered && end.awaited.empty())
			end.awaited = end.participants;
		for (const ObjectID id : ids)
			end.awaited.erase(std::remove(end.awaited.begin(), end.awaited.end(), id), end.awaited.end());
		return;
	}
	if (GameMessage *patrol = patrolMessage(o->second))
	{
		// (82B180) a move: but for those whose stance is HOLD_FIRE; the drag: everybody (82AD10)
		const Bool dragged = msg->getType() == GameMessage::MSG_RA3_MOVE_FACING;
		std::vector<ObjectID> fighting, holding;
		for (const ObjectID id : ids)
		{
			const Object *unit = chained(id);
			const RA3StancesBehavior *stances = unit != nullptr ? RA3StancesBehavior::of(unit) : nullptr;
			const Bool holds = !dragged && stances != nullptr && stances->currentStance() == RA3AIUpdateInterface::RA3_STANCE_HOLD_FIRE;
			(holds ? holding : fighting).push_back(id);
		}
		if (!fighting.empty())
			dispatchFor(patrol, orderId, fighting);
		if (!holding.empty())
			dispatchFor(msg, orderId, holding);
		deleteInstance(patrol);
		return;
	}
	if (headKept())
	{
		// (81D5E0) an ability waits in the chain until it can be used; its order is looked at in every frame (headDone)
		if (msg->getType() == GameMessage::MSG_RA3_POWER && !o->second.sent)
		{
			const Object *unit = chained(ids[0]);
			const RA3SpecialPowerModule *ability = unit != nullptr ? abilityOf(o->second, chained(ids[0])) : nullptr;
			if (ability != nullptr && !abilityMayStart(unit, ability))
				return;
			o->second.sent = TRUE;
		}
		if (msg->getType() == GameMessage::MSG_DO_SALVAGE && crateOf(msg) == nullptr)
			return;		// (82A800: its turn comes when the crate is gone: nobody goes)
		if (msg->getType() == GameMessage::MSG_RA3_STANCE)
		{
			// (81CFA0) each as its turn comes, the others not yet
			msg = newInstance(GameMessage)(GameMessage::MSG_RA3_STANCE);
			msg->friend_setPlayerIndex(o->second.msg->getPlayerIndex());
			msg->appendIntegerArgument(o->second.msg->getArgument(0)->integer);
			for (ObjectID id : ids)
				msg->appendObjectIDArgument(id);
		}
	}
	say("order %u (%s) carried out for %u objects", (unsigned)orderId, msg->getCommandAsString(), (unsigned)ids.size());
	const std::vector<ObjectID> *was = s_carrying;
	const UnsignedInt wasOrder = s_carryingOrder;
	s_carrying = &ids;
	s_carryingOrder = orderId;
	GameMessage *const own = o->second.msg;
	TheGameLogic->logicMessageDispatcher(msg, nullptr);
	if (msg != own)
		deleteInstance(msg);
	s_carrying = was;
	s_carryingOrder = wasOrder;
	if (RA3OrderFeedback::orderFeedbackOn())
	{
		s_pendingFeedbackOrder = orderId;
		s_pendingFeedbackUnits = ids;
		RA3OrderChain::flushOrderFeedback();
	}
}

/// (81D5E0's end, E1) an ability's order whose unit was told to use it: over when it is not at it any more, nor at the one chained to it, and its AI was
/// found idle twice in a row. One with WaypointModeTerminal is never done
Bool abilityOver(Order &order, Object *obj, const RA3SpecialPowerModule *ability)
{
	const RA3SpecialPowerTemplate *power = ability->getSpecialPowerTemplate();
	if ((power != nullptr && power->getWaypointModeTerminal()) || RA3SpecialAbilityUpdate::activeFor(obj, power != nullptr ? power->getID() : 0))
		return FALSE;
	const RA3SpecialPowerModule *chained = chainedWith(obj, ability);
	if (chained != nullptr && RA3SpecialAbilityUpdate::activeFor(obj, chained->getSpecialPowerTemplate()->getID()))
		return FALSE;
	if (!obj->getAI()->isIdle())
	{
		order.successes = 0;
		return FALSE;
	}
	return ++order.successes > 1;
}

/// (7ED850, E2: an ability's order begins with 81D5E0 itself) that look counts, its answer does not
void firstLook(UnsignedInt orderId, const std::vector<ObjectID> &ids)
{
	const std::map<UnsignedInt, Order>::iterator o = s_orders.find(orderId);
	if (!looksTwice() || o == s_orders.end() || o->second.msg->getType() != GameMessage::MSG_RA3_POWER || !o->second.sent || ids.empty())
		return;
	Object *unit = chained(ids[0]);
	const RA3SpecialPowerModule *ability = unit != nullptr ? abilityOf(o->second, unit) : nullptr;
	if (ability != nullptr)
		abilityOver(o->second, unit, ability);
}

/// the head of this object's chain starts (4E73C0: the order's +16), with the other participants whose head it is now and have not started it
void startHead(ObjectID id)
{
	std::map<ObjectID, Chain>::iterator c = s_chains.find(id);
	if (c == s_chains.end() || c->second.headStarted || c->second.active() <= 0)
		return;
	const UnsignedInt orderId = c->second.orders[0];
	if (orderId == 0)
	{
		c->second.headStarted = TRUE;
		return;
	}
	std::map<UnsignedInt, Order>::iterator o = s_orders.find(orderId);
	if (o == s_orders.end())
		return;
	std::vector<ObjectID> ids;
	for (ObjectID p : o->second.participants)
	{
		std::map<ObjectID, Chain>::iterator pc = s_chains.find(p);
		if (pc != s_chains.end() && !pc->second.headStarted && pc->second.active() > 0 && pc->second.orders[0] == orderId &&
		    chained(p))
		{
			pc->second.headStarted = TRUE;
			ids.push_back(p);
		}
	}
	carryOut(orderId, ids);
	firstLook(orderId, ids);
}

/// (4E58A0; each kind's +68: 837DC0, 832330, 833470) an order once more, the same new one for all who had it
UnsignedInt onceMore(UnsignedInt orderId)
{
	const std::map<UnsignedInt, Order>::iterator found = s_orders.find(orderId);
	if (found == s_orders.end())
		return 0;
	Order &order = found->second;
	if (order.again != 0 && s_orders.count(order.again) != 0)
		return order.again;
	order.again = s_nextOrder++;
	Order &copy = s_orders[order.again];
	copy.msg = copyOf(order.msg);
	copy.participants = order.participants;
	copy.gathers = order.gathers;
	copy.patrol = order.patrol || order.msg->getType() == GameMessage::MSG_RA3_MOVE_FACING;
	copy.group = order.group;
	return order.again;
}

/// this object's head order is done: the next one starts (4E73C0, 4E0100)
void popHead(ObjectID id)
{
	std::map<ObjectID, Chain>::iterator c = s_chains.find(id);
	if (c == s_chains.end() || c->second.orders.empty())
		return;
	const UnsignedInt done = c->second.orders[0];
	const std::map<UnsignedInt, Order>::const_iterator ended = s_orders.find(done);
	if (ended != s_orders.end())
		placeOf(ended->second, c->second.from);
	// (4E73C0) the order the round begins with: once more behind the rest, and the round begins with the next one
	const UnsignedInt again = c->second.loop != 0 && c->second.loop == done ? onceMore(done) : 0;
	if (again != 0)
	{
		c->second.orders.insert(c->second.orders.begin() + c->second.active(), again);
		++s_orders[again].refs;
	}
	c->second.orders.erase(c->second.orders.begin());
	c->second.headStarted = FALSE;
	c->second.loop = again != 0 ? c->second.orders[0] : 0;
	release(done);
	say("object %u: order %u done, %d left (%d planned)", (unsigned)id, (unsigned)done, (Int)c->second.orders.size(),
	    c->second.planned);
	if (c->second.orders.empty())
	{
		s_chains.erase(c);
		return;
	}
	if (c->second.active() > 0)
		startHead(id);
}

/// leaving planning mode: every boundary of the player's objects goes, the chains with nothing before it start
void releasePlans(Int playerIndex)
{
	std::map<UnsignedInt, std::vector<ObjectID> > toStart;
	for (std::map<ObjectID, Chain>::iterator c = s_chains.begin(); c != s_chains.end(); ++c)
	{
		Object *obj = chained(c->first);
		if (!obj || !obj->getControllingPlayer() || obj->getControllingPlayer()->getPlayerIndex() != playerIndex)
			continue;
		// (4E3D50) a round that goes on ends with the order it is to begin with next: the rest of it goes, then comes the plan, with its own round
		Chain &chain = c->second;
		if (chain.planned > 0)
		{
			const std::vector<UnsignedInt>::iterator boundary = chain.orders.begin() + chain.active();
			const std::vector<UnsignedInt>::iterator begins = chain.loop != 0 ? std::find(chain.orders.begin(), boundary, chain.loop) : boundary;
			if (begins != boundary)
			{
				const std::vector<UnsignedInt> gone(begins + 1, boundary);
				chain.orders.erase(begins + 1, boundary);
				for (const UnsignedInt order : gone)
					release(order);
			}
			chain.loop = chain.loopPlanned;
			chain.loopPlanned = 0;
		}
		const Bool nothingBefore = c->second.active() <= 0;
		c->second.planned = 0;
		if (nothingBefore && !c->second.orders.empty() && !c->second.headStarted)
		{
			if (c->second.orders[0] == 0)
				c->second.headStarted = TRUE;
			else
			{
				c->second.headStarted = TRUE;
				toStart[c->second.orders[0]].push_back(c->first);
			}
		}
	}
	say("player %d: planning released, %u orders start", playerIndex, (unsigned)toStart.size());
	for (std::map<UnsignedInt, std::vector<ObjectID> >::const_iterator s = toStart.begin(); s != toStart.end(); ++s)
	{
		carryOut(s->first, s->second);
		firstLook(s->first, s->second);
	}
}

/// (S3-1) the plan dropped (the interface's planning("cancel"); our order mode 3, not the original's): the planned
/// orders of the player's objects go, nothing is carried out
void dropPlans(Int playerIndex)
{
	std::vector<ObjectID> empty;
	for (std::map<ObjectID, Chain>::iterator c = s_chains.begin(); c != s_chains.end(); ++c)
	{
		Object *obj = TheGameLogic->findObjectByID(c->first);
		if (!obj || !obj->getControllingPlayer() || obj->getControllingPlayer()->getPlayerIndex() != playerIndex)
			continue;
		while (c->second.planned > 0 && !c->second.orders.empty())
		{
			release(c->second.orders.back());
			c->second.orders.pop_back();
			--c->second.planned;
		}
		c->second.planned = 0;
		c->second.loopPlanned = 0;
		if (c->second.orders.empty() || (c->second.orders.size() == 1 && c->second.orders[0] == 0))
			empty.push_back(c->first);
	}
	for (ObjectID id : empty)
		clearChain(id);
	say("player %d: plan dropped", playerIndex);
}

/// (IDA round 13, 13.4.1) is this object's head order done? A position order (81D400): the object near where it was
/// sent (its distance to there less its radius, squared, under 20: 7F2F70, 558D20, E1; +288 is its bounding circle's, as in
/// 719040) ends it; else its AI idle (the AI's slot +520, 76C560: its machine none, or in a state that is idle) at two
/// checks in a row (the counter is the order's, shared by its participants), or not. The move dragged to face (556,
/// 832480): every participant still doing it near its place (centre within 20) or done, or dead: then it is done for
/// all of them. The others (attacks, enter, dock): the AI idle, as before
Bool headDone(UnsignedInt orderId, Object *obj, AIUpdateInterface *ai)
{
	std::map<UnsignedInt, Order>::iterator o = s_orders.find(orderId);
	if (o == s_orders.end())
		return TRUE;
	Order &order = o->second;
	const GameMessage::Type type = order.msg->getType();
	if (order.gathers)
	{
		// (7F3030; 80ED60: who does not have the order any more is not waited for)
		const auto comes = [orderId](ObjectID id) -> bool
		{
			const std::map<ObjectID, Chain>::const_iterator c = s_chains.find(id);
			return chained(id) != nullptr && c != s_chains.end()
				&& std::find(c->second.orders.begin(), c->second.orders.end(), orderId) != c->second.orders.end();
		};
		order.gathered = order.gathered || std::none_of(order.awaited.begin(), order.awaited.end(), comes);
		return order.gathered;
	}
	if (type == GameMessage::MSG_RA3_MOVE_FACING)
	{
		if (order.allThere)
			return TRUE;
		if (slotsKept() && !order.slots.empty())
		{
			// (832480, E1) whoever got a place in it is waited for till he is there or idle, one who has other orders by now too (8277E0 does not take his
			// place away: the original's own mistake, kept); who got none is done
			if (order.slots.find(obj->getID()) == order.slots.end())
				return TRUE;
			for (const std::pair<const ObjectID, Coord3D> &slot : order.slots)
			{
				const Object *his = chained(slot.first);
				if (his == nullptr)
					continue;
				const Real dx = slot.second.x - his->getPosition()->x, dy = slot.second.y - his->getPosition()->y;
				if (dx * dx + dy * dy >= 400.0f && !his->getAI()->isIdle())
					return FALSE;
			}
			order.allThere = TRUE;
			say("order %u: every participant there", (unsigned)orderId);
			return TRUE;
		}
		for (ObjectID p : order.participants)
		{
			Object *po = TheGameLogic->findObjectByID(p);
			AIUpdateInterface *pai = po && !po->isEffectivelyDead() ? po->getAI() : nullptr;
			if (!pai)
				continue;
			std::map<ObjectID, Chain>::const_iterator pc = s_chains.find(p);
			if (pc == s_chains.end())
				continue;	// no longer one of its participants (a new order took its chain)
			const std::vector<UnsignedInt> &orders = pc->second.orders;
			const Bool has = std::find(orders.begin(), orders.end(), orderId) != orders.end();
			if (!has)
				continue;
			if (orders[0] != orderId || !pc->second.headStarted)
				return FALSE;	// not there yet: still doing what came before
			const Coord3D *goal = pai->getGoalPosition();
			const Real dx = goal->x - po->getPosition()->x, dy = goal->y - po->getPosition()->y;
			if (dx * dx + dy * dy >= 400.0f && !pai->isIdle())
				return FALSE;
		}
		order.allThere = TRUE;
		say("order %u: every participant there", (unsigned)orderId);
		return TRUE;
	}
	if (type == GameMessage::MSG_RA3_STANCE && headKept())
		return TRUE;		// (6D6530)
	if (type == GameMessage::MSG_DO_SALVAGE && headKept())
	{
		// (82A8F0) over when the crate is gone, whoever took it; who has stopped before that is sent again
		Object *crate = crateOf(order.msg);
		if (crate == nullptr)
			return TRUE;
		if (ai->isIdle())
			RA3Collect::send(obj, crate, CMD_FROM_PLAYER);
		return FALSE;
	}
	if (type == GameMessage::MSG_RA3_POWER && headKept())
	{
		// (81D5E0, E1) told to use it once it can; done when it is not at it any more and its AI was found idle twice. One with
		// WaypointModeTerminal is never done
		const RA3SpecialPowerModule *ability = abilityOf(order, obj);
		if (ability == nullptr)
			return TRUE;
		if (!order.sent)
		{
			const std::vector<ObjectID> one(1, obj->getID());
			const UnsignedInt refused = RA3Commands::refusals();
			carryOut(orderId, one);
			const std::map<UnsignedInt, Order>::iterator told = s_orders.find(orderId);
			if (!looksTwice() || told == s_orders.end() || !told->second.sent)
				return FALSE;
			return RA3Commands::refusals() != refused || abilityOver(told->second, obj, ability);	// (838460, 838500, 838540: not to be used so: over)
		}
		return abilityOver(order, obj, ability);
	}
	if (type == GameMessage::MSG_RA3_POWER)
	{
		// (S3-1) a unit's ability: done when its ability no longer goes on (the original's state 96 asks it each frame); one
		// that does not go on (a toggle, one not ready): at once
		for (BehaviorModule **m = obj->getBehaviorModules(); *m; ++m)
			if (const RA3SpecialAbilityUpdate *a = RA3SpecialAbilityUpdate::of(*m))
				if (a->isActive())
					return FALSE;
		return TRUE;
	}
	const Bool position = type == GameMessage::MSG_DO_MOVETO || type == GameMessage::MSG_DO_ATTACKMOVETO ||
	                      type == GameMessage::MSG_DO_FORCEMOVETO || type == GameMessage::MSG_RA3_REVERSE_MOVE;
	if (!position)
		return RA3GroupOrders::endsByItself(type) ? !RA3GroupOrders::underWay(obj) : ai->isIdle();
	std::map<ObjectID, Coord3D>::iterator slot = order.slots.find(obj->getID());
	if (slot == order.slots.end())
		slot = order.slots.insert(std::make_pair(obj->getID(), *ai->getGoalPosition())).first;
	const Real dx = slot->second.x - obj->getPosition()->x, dy = slot->second.y - obj->getPosition()->y;
	Real d = sqrtf(dx * dx + dy * dy) - obj->getGeometryInfo().getBoundingCircleRadius();
	if (d < 0.0f)
		d = 0.0f;
	if (d * d < 20.0f)
	{
		order.successes = 0;
		return TRUE;
	}
	if (!ai->isIdle())
	{
		order.successes = 0;
		return FALSE;
	}
	return ++order.successes > 1;
}

Bool checkHead(Object *obj, AIUpdateInterface *ai)
{
	if (s_chains.empty() || !ai || !obj)
		return FALSE;
	const ObjectID id = obj->getID();
	if (s_chains.find(id) == s_chains.end())
		return FALSE;
	if (obj->isEffectivelyDead())
	{
		clearChain(id);
		return FALSE;
	}
	for (Int guard = 0; guard < 8; ++guard)
	{
		std::map<ObjectID, Chain>::iterator c = s_chains.find(id);
		if (c == s_chains.end())
			return FALSE;
		if (!c->second.headStarted || c->second.active() <= 0)
			break;
		const UnsignedInt head = c->second.orders[0];
		Bool done = FALSE;
		if (head == 0 || doneOld())
			done = ai->isIdle();
		else
		{
			// (IDA round 13) a kept order is asked once a frame (the original's 4E73C0, each object's queue)
			const UnsignedInt now = TheGameLogic->getFrame() + 1;
			if (c->second.checkedFrame == now)
				break;
			c->second.checkedFrame = now;
			done = headDone(head, obj, ai);
		}
		if (!done)
			break;
		popHead(id);
	}
	return s_chains.find(id) != s_chains.end();
}

/// 4E73C0 (E1): is its head done: the next one begins. TRUE: it has a chain
Bool lookOnce(Object *obj, AIUpdateInterface *ai)
{
	if (s_chains.empty() || !ai || !obj)
		return FALSE;
	const ObjectID id = obj->getID();
	const std::map<ObjectID, Chain>::iterator c = s_chains.find(id);
	if (c == s_chains.end())
		return FALSE;
	if (obj->isEffectivelyDead())
	{
		clearChain(id);
		return FALSE;
	}
	if (c->second.headStarted && c->second.active() > 0)
	{
		const UnsignedInt head = c->second.orders[0];
		if (head == 0 ? ai->isIdle() : headDone(head, obj, ai))
			popHead(id);
	}
	return s_chains.find(id) != s_chains.end();
}

/// (7F7DF0) an order is one of all of these
Bool isOneOf(UnsignedInt orderId, const std::vector<ObjectID> &ids)
{
	const std::map<UnsignedInt, Order>::const_iterator o = s_orders.find(orderId);
	if (o == s_orders.end())
		return FALSE;
	const std::vector<ObjectID> &theirs = o->second.participants;
	return std::all_of(ids.begin(), ids.end(), [&theirs](ObjectID id) { return std::find(theirs.begin(), theirs.end(), id) != theirs.end(); });
}

/** 4E5940, 4E3E50: the order a move just added leads back to, 0: to none. A move onto the place of one of its units (a good 14 apart at most), or to
	* where the first one's chain began: to the beginning; onto the place of a move of the first one's chain: to what comes after that one. Only when
	* that order is one of all of them */
UnsignedInt leadsBackTo(UnsignedInt added, const std::vector<ObjectID> &ids, const Coord3D &to)
{
	const auto isClose = [&to](const Coord3D &at) -> Bool
	{
		return (at.x - to.x) * (at.x - to.x) + (at.y - to.y) * (at.y - to.y) < 200.0f;
	};
	for (const ObjectID id : ids)
	{
		const Object *unit = TheGameLogic->findObjectByID(id);
		const std::map<ObjectID, Chain>::const_iterator c = s_chains.find(id);
		if (unit != nullptr && isClose(*unit->getPosition()) && c != s_chains.end() && !c->second.orders.empty() && isOneOf(c->second.orders[0], ids))
			return c->second.orders[0];
	}
	const std::map<ObjectID, Chain>::const_iterator c = s_chains.find(ids[0]);
	if (c == s_chains.end())
		return 0;
	const std::vector<UnsignedInt> &orders = c->second.orders;
	if (orders.size() > 1 && isClose(c->second.from) && isOneOf(orders[0], ids))
		return orders[0];
	for (size_t i = 0; i + 1 < orders.size() && orders[i] != added; ++i)
	{
		const std::map<UnsignedInt, Order>::const_iterator o = s_orders.find(orders[i]);
		if (o != s_orders.end() && isMove(o->second.msg->getType()) && isClose(o->second.msg->getArgument(0)->location) && isOneOf(orders[i + 1], ids))
			return orders[i + 1];
	}
	return 0;
}

/** 4ECBE0, 4E2760, 4E0170: a move that leads back closes a round: at its end everybody waits for the others (C58EB0), its moves are attack moves from
	* now on, and it goes on for good */
void closeRound(UnsignedInt added, Int mode)
{
	const std::vector<ObjectID> ids = s_orders[added].participants;
	const UnsignedInt first = leadsBackTo(added, ids, s_orders[added].msg->getArgument(0)->location);
	if (first == 0)
		return;
	const UnsignedInt number = s_nextOrder++;
	Order &end = s_orders[number];
	end.msg = newInstance(GameMessage)(GameMessage::MSG_RA3_ORDER_MODE);		// (it is never sent)
	end.msg->friend_setPlayerIndex(s_orders[added].msg->getPlayerIndex());
	end.gathers = TRUE;
	end.participants = ids;
	for (const ObjectID id : ids)
	{
		Chain &chain = s_chains[id];
		++end.refs;
		if (mode == 2)
		{
			chain.orders.push_back(number);
			++chain.planned;
			chain.loopPlanned = first;
		}
		else
		{
			chain.orders.insert(chain.orders.begin() + chain.active(), number);
			chain.loop = first;
		}
		for (std::vector<UnsignedInt>::const_iterator o = std::find(chain.orders.begin(), chain.orders.end(), first); o != chain.orders.end(); ++o)
			if (*o != 0 && isMove(s_orders[*o].msg->getType()))
				s_orders[*o].patrol = TRUE;
	}
	say("order %u leads back to %u: a round, its end %u", (unsigned)added, (unsigned)first, (unsigned)number);
}

/// (4E00A0, 7F3000) the last order of its chain is an ability with WaypointModeTerminal: nothing is planned behind it
Bool endsWithTerminal(ObjectID id)
{
	const std::map<ObjectID, Chain>::const_iterator c = s_chains.find(id);
	Object *unit = chained(id);
	if (c == s_chains.end() || c->second.orders.empty() || unit == nullptr)
		return FALSE;
	const std::map<UnsignedInt, Order>::const_iterator last = s_orders.find(c->second.orders.back());
	const RA3SpecialPowerModule *ability = last != s_orders.end() ? abilityOf(last->second, unit) : nullptr;
	return ability != nullptr && ability->getSpecialPowerTemplate() != nullptr && ability->getSpecialPowerTemplate()->getWaypointModeTerminal();
}

}

//-------------------------------------------------------------------------------------------------
Bool RA3OrderChain::takeMessage(GameMessage *msg, Player *player, const std::vector<ObjectID> &selection)
{
	if (oldWay() || !player)
		return FALSE;
	const GameMessage::Type type = msg->getType();
	const Int playerIndex = player->getPlayerIndex();
	if (type == GameMessage::MSG_RA3_ORDER_MODE)
	{
		Int mode = msg->getArgumentCount() > 0 ? msg->getArgument(0)->integer : 0;
		if (mode < 0 || mode > 3)
			mode = 0;
		const Int old = orderMode(playerIndex);
		if (mode == 3)
		{
			// (S3-1) the plan dropped, the mode normal
			dropPlans(playerIndex);
			s_modes[playerIndex] = 0;
			return TRUE;
		}
		s_modes[playerIndex] = mode;
		say("player %d: order mode %d (was %d)", playerIndex, mode, old);
		if (old == 2 && mode != 2)
			releasePlans(playerIndex);
		return TRUE;
	}
	std::vector<ObjectID> ids;
	size_t selected = 0;
	if (type == GameMessage::MSG_RA3_STANCE)
	{
		// (558) the units it names, not the selection
		for (Int i = 1; i < msg->getArgumentCount(); ++i)
			if (Object *unit = chained(msg->getArgument(i)->objectID))
				if (RA3StateMachine::usedFor(unit) && unit->getControllingPlayer() == player)
					ids.push_back(unit->getID());
		selected = ids.size();
	}
	else if (type == GameMessage::MSG_RA3_POWER)
	{
		// (S3-1) a unit's ability: for its unit (a Red Alert 3 unit of the player's, not a building nor the player's own
		// powers' holder)
		Object *src = msg->getArgumentCount() > 0 && msg->getArgumentDataType(0) == ARGUMENTDATATYPE_OBJECTID
		              ? chained(msg->getArgument(0)->objectID) : nullptr;
		if (!src || !RA3StateMachine::usedFor(src) || src->isKindOf(KINDOF_STRUCTURE) || src->getControllingPlayer() != player)
			return FALSE;
		ids.push_back(src->getID());
		selected = 1;
	}
	else
	{
		// the Red Alert 3 objects of the selection
		selected = selection.size();
		for (ObjectID id : selection)
			if (Object *obj = chained(id))
				if (RA3StateMachine::usedFor(obj))
					ids.push_back(id);
	}
	if (type == GameMessage::MSG_DO_STOP)
	{
		for (ObjectID id : ids)
		{
			clearChain(id);
			RA3GroupOrders::leave(id);
		}
		return FALSE;
	}
	const Int mode = orderMode(playerIndex);
	if (!(headKept() ? isOrder(type, mode) : isOrderOld(type)) || ids.empty())
		return FALSE;
	if (headKept() && goneIsNoOrder() && RA3GameLogic::meansNothing(msg, player))
		return FALSE;
	if (headKept())
	{
		// (4EC460) normal: in the place of what was there; queueing: behind it (4E3BD0 with 1), planning: behind all of it and not before the mode
		// is left (with 2), but for a unit whose last order has WaypointModeTerminal (4E00A0)
		if (mode == 2)
			ids.erase(std::remove_if(ids.begin(), ids.end(), endsWithTerminal), ids.end());
		if (ids.empty())
			return TRUE;
		if (mode == 1)
			RA3Scripts::noteWaypointOrder(player);
		const UnsignedInt number = s_nextOrder++;
		Order &made = s_orders[number];
		made.msg = keptCopyOf(msg, player);
		made.participants = ids;
		std::vector<ObjectID> first;
		for (ObjectID id : ids)
		{
			if (mode == 0)
			{
				clearChain(id);
				RA3GroupOrders::leave(id);
			}
			Chain &chain = s_chains[id];
			++made.refs;
			chain.kept = chain.kept || mode == 2 || !chain.orders.empty();
			(mode == 2 ? chain.loopPlanned : chain.loop) = 0;		// (4E3BD0: something behind a round ends it)
			if (chain.orders.empty())
				chain.from = *TheGameLogic->findObjectByID(id)->getPosition();
			if (mode == 2)
			{
				chain.orders.push_back(number);
				++chain.planned;
				continue;
			}
			const Bool head = chain.active() == 0;
			chain.orders.insert(chain.orders.begin() + chain.active(), number);
			if (head)
			{
				chain.headStarted = TRUE;
				first.push_back(id);
			}
		}
		if (mode != 0 && loopsOn() && isMove(type))
			closeRound(number, mode);
		say("order %u (%s) in mode %d for %u objects, %u at once", (unsigned)number, msg->getCommandAsString(), mode, (unsigned)ids.size(),
		    (unsigned)first.size());
		if (first.empty())
			return TRUE;
		if (type != GameMessage::MSG_RA3_POWER && (mode == 0 || first.size() == selected))
		{
			if (RA3OrderFeedback::orderFeedbackOn())
			{
				s_pendingFeedbackOrder = number;
				s_pendingFeedbackUnits = first;
			}
			return FALSE;		// all that is selected: carried out as the message itself
		}
		carryOut(number, first);
		firstLook(number, first);
		return TRUE;
	}
	if (mode == 0)
	{
		// normal: replaces the chain (carried out at once, as always)
		for (ObjectID id : ids)
		{
			clearChain(id);
			RA3GroupOrders::leave(id);
		}
		return FALSE;
	}
	const UnsignedInt orderId = s_nextOrder++;
	Order &order = s_orders[orderId];
	order.msg = copyOf(msg);
	order.participants = ids;
	std::vector<ObjectID> startNow;
	for (ObjectID id : ids)
	{
		Chain &c = s_chains[id];
		const AIUpdateInterface *ai = TheGameLogic->findObjectByID(id)->getAI();
		if (mode == 2)
		{
			// planning: after the boundary, not carried out. Behind what the object is doing, when it has no chain
			if (c.orders.empty() && !ai->isIdle())
			{
				c.orders.push_back(0);
				c.headStarted = TRUE;
			}
			c.orders.push_back(orderId);
			++c.planned;
		}
		else if (c.active() > 0)
			c.orders.insert(c.orders.begin() + c.active(), orderId);	// queue: before the boundary
		else if (ai->isIdle())
		{
			c.orders.insert(c.orders.begin(), orderId);	// an empty chain: at once
			c.headStarted = TRUE;
			startNow.push_back(id);
		}
		else
		{
			c.orders.insert(c.orders.begin(), orderId);	// behind what it is doing
			c.orders.insert(c.orders.begin(), 0);
			c.headStarted = TRUE;
		}
		++order.refs;
	}
	say("order %u (%s) %s for %u objects, %u at once", (unsigned)orderId, msg->getCommandAsString(),
	    mode == 2 ? "planned" : "queued", (unsigned)ids.size(), (unsigned)startNow.size());
	// all of the selection at once: carried out as the message itself
	if (startNow.size() == selected)
		return FALSE;
	carryOut(orderId, startNow);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
const std::vector<ObjectID> *RA3OrderChain::carrying()
{
	return s_carrying;
}

//-------------------------------------------------------------------------------------------------
Bool RA3OrderChain::carryingOrder(const std::vector<ObjectID> *&participants, std::map<ObjectID, Coord3D> *&places,
	Bool *&laidOut)
{
	if (!s_carrying || s_carryingOrder == 0)
		return FALSE;
	std::map<UnsignedInt, Order>::iterator o = s_orders.find(s_carryingOrder);
	if (o == s_orders.end())
		return FALSE;
	participants = &o->second.participants;
	places = &o->second.formation;
	laidOut = &o->second.formationLaidOut;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
std::map<ObjectID, Int> *RA3OrderChain::carryingFormationPriorities()
{
	if (!s_carrying || s_carryingOrder == 0)
		return nullptr;
	std::map<UnsignedInt, Order>::iterator o = s_orders.find(s_carryingOrder);
	return o == s_orders.end() ? nullptr : &o->second.formationPrio;
}

//-------------------------------------------------------------------------------------------------
RA3OrderChain::GroupOrder *RA3OrderChain::carryingGroupOrder()
{
	if (!s_carrying || s_carryingOrder == 0)
		return nullptr;
	std::map<UnsignedInt, Order>::iterator o = s_orders.find(s_carryingOrder);
	return o == s_orders.end() ? nullptr : &o->second.group;
}

//-------------------------------------------------------------------------------------------------
std::vector<ObjectID> RA3OrderChain::keptUnits()
{
	std::vector<ObjectID> ids;
	if (s_carrying)
		for (ObjectID id : *s_carrying)
			if (chained(id))
				ids.push_back(id);
	return ids;
}

//-------------------------------------------------------------------------------------------------
Bool RA3OrderChain::abilityMayBegin(const Object *unit, const RA3SpecialPowerModule *ability)
{
	return abilityMayStart(unit, ability);
}

//-------------------------------------------------------------------------------------------------
void RA3OrderChain::drop(ObjectID id)
{
	clearChain(id);
}

void RA3OrderChain::fillGroup(AIGroup *group)
{
	if (!s_carrying || !group)
		return;
	for (ObjectID id : *s_carrying)
		if (Object *obj = chained(id))
			group->add(obj);
}

//-------------------------------------------------------------------------------------------------
Bool RA3OrderChain::beforeAIUpdate(Object *obj, AIUpdateInterface *ai)
{
	RA3GroupOrders::beforeAIUpdate(obj);
	return looksTwice() ? lookOnce(obj, ai) : checkHead(obj, ai);
}

void RA3OrderChain::secondLook(Object *obj, AIUpdateInterface *ai)
{
	if (looksTwice())
		lookOnce(obj, ai);
}

void RA3OrderChain::noteSlots(ObjectID first, const std::map<ObjectID, Coord3D> &places)
{
	if (!slotsKept())
		return;
	UnsignedInt number = s_carrying != nullptr ? s_carryingOrder : 0;
	const std::map<ObjectID, Chain>::const_iterator c = s_chains.find(first);
	if (number == 0 && c != s_chains.end() && !c->second.orders.empty())
		number = c->second.orders[0];
	const std::map<UnsignedInt, Order>::iterator o = s_orders.find(number);
	if (o != s_orders.end() && isMove(o->second.msg->getType()))
		o->second.slots.insert(places.begin(), places.end());
}

//-------------------------------------------------------------------------------------------------
Bool RA3OrderChain::afterAIUpdate(Object *obj, AIUpdateInterface *ai)
{
	const Bool chained = looksTwice() ? obj != nullptr && s_chains.find(obj->getID()) != s_chains.end() : checkHead(obj, ai);
	return chained || RA3GroupOrders::needsUpdates(obj);
}

//-------------------------------------------------------------------------------------------------
Int RA3OrderChain::orderMode(Int playerIndex)
{
	std::map<Int, Int>::const_iterator m = s_modes.find(playerIndex);
	return m == s_modes.end() ? 0 : m->second;
}

//-------------------------------------------------------------------------------------------------
void RA3OrderChain::chainOf(ObjectID id, Int &orders, Int &planned)
{
	std::map<ObjectID, Chain>::const_iterator c = s_chains.find(id);
	orders = c == s_chains.end() ? 0 : (Int)c->second.orders.size();
	planned = c == s_chains.end() ? 0 : c->second.planned;
}

//-------------------------------------------------------------------------------------------------
void RA3OrderChain::chainsOf(Int playerIndex, std::vector<ChainView> &out)
{
	out.clear();
	for (std::map<ObjectID, Chain>::const_iterator c = s_chains.begin(); c != s_chains.end(); ++c)
	{
		if (headKept() && !c->second.kept)
			continue;		// (one order, carried out: nothing was put behind it)
		const Object *obj = TheGameLogic->findObjectByID(c->first);
		if (!obj || obj->isEffectivelyDead() || !obj->getControllingPlayer() ||
		    obj->getControllingPlayer()->getPlayerIndex() != playerIndex)
			continue;
		ChainView v;
		v.id = c->first;
		v.orders = (Int)c->second.orders.size();
		v.planned = c->second.planned;
		v.active = c->second.active();
		for (size_t k = 0; k < c->second.orders.size(); ++k)
		{
			std::map<UnsignedInt, Order>::const_iterator o = s_orders.find(c->second.orders[k]);
			Coord3D at;
			if (o != s_orders.end() && placeOf(o->second, at))
			{
				v.places.push_back(at);
				v.placePlanned.push_back((Int)k >= v.active ? TRUE : FALSE);
			}
		}
		out.push_back(v);
	}
}

//-------------------------------------------------------------------------------------------------
void RA3OrderChain::xferCRC(Xfer *xfer)
{
	// (nothing at all when no chain nor mode: the CRC of a game that never queues stays as it was)
	Bool anyMode = FALSE;
	for (std::map<Int, Int>::const_iterator m = s_modes.begin(); m != s_modes.end(); ++m)
		if (m->second != 0)
			anyMode = TRUE;
	if (s_chains.empty() && !anyMode)
		return;
	AsciiString marker = "MARKER:RA3OrderChain";
	xfer->xferAsciiString(&marker);
	for (std::map<Int, Int>::const_iterator m = s_modes.begin(); m != s_modes.end(); ++m)
		if (m->second != 0)
		{
			Int p = m->first, v = m->second;
			xfer->xferInt(&p);
			xfer->xferInt(&v);
		}
	for (std::map<ObjectID, Chain>::const_iterator c = s_chains.begin(); c != s_chains.end(); ++c)
	{
		ObjectID id = c->first;
		xfer->xferObjectID(&id);
		Int planned = c->second.planned;
		Bool started = c->second.headStarted;
		xfer->xferInt(&planned);
		xfer->xferBool(&started);
		for (UnsignedInt orderId : c->second.orders)
		{
			UnsignedInt o = orderId;
			xfer->xferUnsignedInt(&o);
		}
		if (c->second.loop != 0 || c->second.loopPlanned != 0)
		{
			UnsignedInt loop = c->second.loop, planned = c->second.loopPlanned;
			xfer->xferUnsignedInt(&loop);
			xfer->xferUnsignedInt(&planned);
		}
	}
	for (std::map<UnsignedInt, Order>::const_iterator o = s_orders.begin(); o != s_orders.end(); ++o)
	{
		UnsignedInt id = o->first, successes = o->second.successes;
		Int type = (Int)o->second.msg->getType(), n = (Int)o->second.participants.size();
		Bool there = o->second.allThere, sent = o->second.sent;
		xfer->xferUnsignedInt(&id);
		xfer->xferInt(&type);
		xfer->xferInt(&n);
		xfer->xferUnsignedInt(&successes);
		xfer->xferBool(&there);
		if (headKept())
			xfer->xferBool(&sent);
	}
}

//-------------------------------------------------------------------------------------------------
namespace
{

Bool isNearZeroPoint(const Coord3D &p)
{
	return fabsf(p.x) <= 1.1920929e-7f && fabsf(p.y) <= 1.1920929e-7f && fabsf(p.z) <= 1.1920929e-7f;
}

Coord3D surfaceClampedIfFlat(const Coord3D &in)
{
	Coord3D out = in;
	if (TheTerrainLogic && fabsf(out.z) <= 1.1920929e-7f)
	{
		Real wz = TheTerrainLogic->getGroundHeight(out.x, out.y);
		Real seaZ = 0.0f;
		if (TheTerrainLogic->isUnderwater(out.x, out.y, &seaZ) && seaZ > wz)
			wz = seaZ;
		out.z = wz;
	}
	return out;
}

Bool orderUsesSlotTarget(GameMessage::Type t)
{
	// 0x005F0C80 vtbl+0x34 (E1): true for Move, MoveWithOrientation, Enter, SpecialPower
	switch (t)
	{
		case GameMessage::MSG_DO_MOVETO:
		case GameMessage::MSG_DO_ATTACKMOVETO:
		case GameMessage::MSG_DO_FORCEMOVETO:
		case GameMessage::MSG_RA3_REVERSE_MOVE:
		case GameMessage::MSG_RA3_MOVE_FACING:
		case GameMessage::MSG_ENTER:
		case GameMessage::MSG_RA3_POWER:
			return TRUE;
		default:
			return FALSE;
	}
}

Bool orderIsAttackLine(const Order &ord)
{
	// 0x005F0C80 vtbl+0x2C || vtbl+0x30 (E1): TargetAttackLine (5) for AttackObject, AttackMove, attack-drag
	const GameMessage *m = ord.msg;
	if (!m)
		return FALSE;
	const GameMessage::Type t = m->getType();
	if (t == GameMessage::MSG_DO_ATTACK_OBJECT || t == GameMessage::MSG_DO_FORCE_ATTACK_OBJECT ||
	    t == GameMessage::MSG_DO_ATTACKMOVETO)
		return TRUE;
	if (t == GameMessage::MSG_RA3_MOVE_FACING &&
	    m->getArgumentCount() > 4 && m->getArgumentDataType(4) == ARGUMENTDATATYPE_BOOLEAN &&
	    m->getArgument(4)->boolean)
		return TRUE;
	return FALSE;
}

Coord3D resolveOrderTargetForUnit(const Order &ord, ObjectID uid, const Coord3D &baseTarget)
{
	Coord3D tgt = baseTarget;
	if (ord.msg && orderUsesSlotTarget(ord.msg->getType()))
	{
		std::map<ObjectID, Coord3D>::const_iterator sit = ord.slots.find(uid);
		if (sit != ord.slots.end())
			tgt = sit->second;
		else
		{
			std::map<ObjectID, Coord3D>::const_iterator fit = ord.formation.find(uid);
			if (fit != ord.formation.end())
				tgt = fit->second;
		}
	}
	return surfaceClampedIfFlat(tgt);
}

} // namespace

Bool RA3OrderChain::hasPendingOrderFeedback()
{
	return s_pendingFeedbackOrder != 0 && RA3OrderFeedback::orderFeedbackOn();
}

void RA3OrderChain::flushOrderFeedback()
{
	const UnsignedInt orderId = s_pendingFeedbackOrder;
	std::vector<ObjectID> startedIds;
	startedIds.swap(s_pendingFeedbackUnits);
	s_pendingFeedbackOrder = 0;
	if (orderId == 0 || !RA3OrderFeedback::orderFeedbackOn() || !TheGameLogic)
		return;
	const std::map<UnsignedInt, Order>::const_iterator o = s_orders.find(orderId);
	if (o == s_orders.end() || o->second.gathers || !o->second.msg)
		return;
	Coord3D baseTarget = {0.0f, 0.0f, 0.0f};
	if (!placeOf(o->second, baseTarget) || isNearZeroPoint(baseTarget))
		return;

	const Int lineType = orderIsAttackLine(o->second)
		? RA3OrderFeedback::LINE_TARGET_ATTACK
		: RA3OrderFeedback::LINE_EXECUTING;
	const std::vector<ObjectID> &units = startedIds.empty() ? o->second.participants : startedIds;
	std::vector<RA3OrderFeedback::OrderLineSegment> segs;
	for (ObjectID uid : units)
	{
		// 0x005F0C80 (E1): Id_isLocal && hasDrawable && !KINDOF_IMMOBILE (+192 & 0x10 == 0)
		const Object *obj = TheGameLogic->findObjectByID(uid);
		if (!obj || obj->isEffectivelyDead() || !obj->isLocallyControlled() ||
		    obj->getDrawable() == nullptr || obj->isKindOf(KINDOF_IMMOBILE))
			continue;
		const Coord3D unitTarget = resolveOrderTargetForUnit(o->second, uid, baseTarget);
		Coord3D startPos;
		const std::map<ObjectID, Chain>::const_iterator c = s_chains.find(uid);
		if (c != s_chains.end() && !isNearZeroPoint(c->second.from))
			startPos = surfaceClampedIfFlat(c->second.from);
		else
			startPos = *obj->getDrawable()->getPosition();
		RA3OrderFeedback::OrderLineSegment seg;
		seg.lineType = lineType;
		seg.alpha = 1.0f;
		seg.target = unitTarget;
		seg.start = startPos;
		segs.push_back(seg);
	}
	if (!segs.empty())
		RA3OrderFeedback::emitOrderLines(segs);
}

void RA3OrderChain::buildVisualChainForObject(const Object *obj,
                                              std::vector<RA3OrderFeedback::OrderLineSegment> &outLines,
                                              std::vector<RA3OrderFeedback::OrderNodeDecal> &outDecals)
{
	// 0x005FC330 (E1): construct active chain streak segments and node decals for Queue / Planning mode
	if (!obj || !TheGameLogic)
		return;
	const std::map<ObjectID, Chain>::const_iterator c = s_chains.find(obj->getID());
	if (c == s_chains.end() || c->second.orders.empty())
		return;

	const Bool fromZero = isNearZeroPoint(c->second.from);
	Coord3D cur = !fromZero
		? surfaceClampedIfFlat(c->second.from)
		: (obj->getDrawable() ? *obj->getDrawable()->getPosition() : *obj->getPosition());
	Bool skipDecal = fromZero;
	Int lineType = RA3OrderFeedback::LINE_EXECUTING;
	const UnsignedInt loopStart = c->second.loop;
	const UnsignedInt loopPlanned = c->second.loopPlanned;
	UnsignedInt activeLoopId = 0;
	const Int activeCount = c->second.active();
	Int stepIndex = 0;

	for (size_t idx = 0; idx < c->second.orders.size(); ++idx, ++stepIndex)
	{
		if ((Int)idx == activeCount)
		{
			activeLoopId = 0;
			lineType = RA3OrderFeedback::LINE_PENDING;
		}
		const UnsignedInt ordId = c->second.orders[idx];
		if (ordId == 0)
			continue;
		if (ordId == loopStart && loopStart != 0)
		{
			lineType = RA3OrderFeedback::LINE_PATROL;
			activeLoopId = loopStart;
		}
		else if (ordId == loopPlanned && loopPlanned != 0)
		{
			lineType = RA3OrderFeedback::LINE_PATROL_PENDING;
			activeLoopId = loopPlanned;
		}

		const std::map<UnsignedInt, Order>::const_iterator o = s_orders.find(ordId);
		if (o == s_orders.end())
			continue;
		Coord3D nextPos = {0.0f, 0.0f, 0.0f};
		if (o->second.gathers)
		{
			if (activeLoopId == 0)
				continue;
			const std::map<UnsignedInt, Order>::const_iterator lo = s_orders.find(activeLoopId);
			if (lo == s_orders.end() || !placeOf(lo->second, nextPos))
				continue;
			nextPos = resolveOrderTargetForUnit(lo->second, obj->getID(), nextPos);
		}
		else
		{
			if (!placeOf(o->second, nextPos))
				continue;
			nextPos = resolveOrderTargetForUnit(o->second, obj->getID(), nextPos);
		}

		if (fabsf(nextPos.x - cur.x) > 1e-4f || fabsf(nextPos.y - cur.y) > 1e-4f || fabsf(nextPos.z - cur.z) > 1e-4f)
		{
			RA3OrderFeedback::OrderLineSegment seg;
			seg.lineType = lineType;
			seg.alpha = 1.0f;
			seg.target = nextPos;
			seg.start = cur;
			outLines.push_back(seg);
			if (!skipDecal)
			{
				RA3OrderFeedback::OrderNodeDecal dec;
				dec.pos = cur;
				dec.decalType = (lineType != 0 || stepIndex != 0)
					? (lineType == RA3OrderFeedback::LINE_PATROL ? RA3OrderFeedback::NODE_PATROL_NODE : RA3OrderFeedback::NODE_PENDING_NODE)
					: RA3OrderFeedback::NODE_PENDING_START;
				dec.alpha = 1.0f;
				outDecals.push_back(dec);
			}
			skipDecal = FALSE;
			cur = nextPos;
		}
	}
}

void RA3OrderChain::collectChainedObjectIDs(Int playerIndex, std::vector<ObjectID> &out)
{
	out.clear();
	if (!TheGameLogic)
		return;
	for (std::map<ObjectID, Chain>::const_iterator c = s_chains.begin(); c != s_chains.end(); ++c)
	{
		if (c->second.orders.empty())
			continue;
		const Object *obj = TheGameLogic->findObjectByID(c->first);
		if (obj && !obj->isEffectivelyDead() && obj->getControllingPlayer() &&
		    obj->getControllingPlayer()->getPlayerIndex() == playerIndex)
			out.push_back(c->first);
	}
}

//-------------------------------------------------------------------------------------------------
void RA3OrderChain::reset()
{
	for (std::map<UnsignedInt, Order>::iterator o = s_orders.begin(); o != s_orders.end(); ++o)
		deleteInstance(o->second.msg);
	s_orders.clear();
	s_chains.clear();
	s_modes.clear();
	s_nextOrder = 1;
	s_carrying = nullptr;
	s_carryingOrder = 0;
	s_pendingFeedbackOrder = 0;
	s_pendingFeedbackUnits.clear();
	RA3GroupOrders::reset();
}
