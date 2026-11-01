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

#include "GameLogic/RA3OrderChain.h"

#include "Common/MessageStream.h"
#include "Common/Player.h"
#include "GameLogic/AI.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/Module/AIUpdate.h"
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
	std::map<ObjectID, Coord3D> slots;	///< (a position order) where each participant was sent: its goal at its first check
	UnsignedInt successes = 0;	///< (81D400's counter, shared by the participants) checks in a row that found an AI done
	Bool allThere = FALSE;	///< (556, 832480) every participant was there once: done for all of them
};

/// an object's chain: orders (0: what it was doing when an order was queued behind it), the last "planned" of them
/// after the planning boundary
struct Chain
{
	std::vector<UnsignedInt> orders;
	Int planned = 0;
	Bool headStarted = FALSE;
	UnsignedInt checkedFrame = 0;	///< (IDA round 13) the frame + 1 its head order was last checked (once a frame)
	Int active() const { return (Int)orders.size() - planned; }
};

std::map<UnsignedInt, Order> s_orders;
std::map<ObjectID, Chain> s_chains;
std::map<Int, Int> s_modes;
UnsignedInt s_nextOrder = 1;
const std::vector<ObjectID> *s_carrying = nullptr;

Bool oldWay()
{
	static const Bool old = getenv("GGC_RA3_ORDERCHAIN_OLD") && getenv("GGC_RA3_ORDERCHAIN_OLD")[0] == '1';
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
	static const Bool old = getenv("GGC_RA3_ORDERDONE_OLD") && getenv("GGC_RA3_ORDERDONE_OLD")[0] == '1';
	return old;
}

/// the unit orders of the message stream that go into the chains (IDA round 11 11.4: moves, attacks, force attacks,
/// enter ...; stances do not)
Bool isOrder(GameMessage::Type type)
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
		case GameMessage::MSG_DOCK:
			return TRUE;
		default:
			return FALSE;
	}
}

Object *chained(ObjectID id)
{
	Object *obj = TheGameLogic->findObjectByID(id);
	return obj && !obj->isEffectivelyDead() && obj->getAI() ? obj : nullptr;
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

/// carries a kept order out for these objects (the player's message, these as the selection)
void carryOut(UnsignedInt orderId, const std::vector<ObjectID> &ids)
{
	std::map<UnsignedInt, Order>::iterator o = s_orders.find(orderId);
	if (o == s_orders.end() || ids.empty())
		return;
	say("order %u (%s) carried out for %u objects", (unsigned)orderId, o->second.msg->getCommandAsString(), (unsigned)ids.size());
	const std::vector<ObjectID> *was = s_carrying;
	s_carrying = &ids;
	TheGameLogic->logicMessageDispatcher(o->second.msg, nullptr);
	s_carrying = was;
}

/// the head of this object's chain starts, with the other participants whose head it is now and have not started it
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
}

/// this object's head order is done: the next one starts
void popHead(ObjectID id)
{
	std::map<ObjectID, Chain>::iterator c = s_chains.find(id);
	if (c == s_chains.end() || c->second.orders.empty())
		return;
	const UnsignedInt done = c->second.orders[0];
	c->second.orders.erase(c->second.orders.begin());
	c->second.headStarted = FALSE;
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
		carryOut(s->first, s->second);
}

/// (IDA round 13, 13.4.1) is this object's head order done? A position order (81D400): the object near where it was
/// sent (its distance to there less its radius, squared, under 20: the original's 7F2F70 / 558D20; the radius taken as
/// the bounding circle's, our guess) ends it; else its AI done (our isIdle; the original asks the AI's slot +520) at two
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
	if (type == GameMessage::MSG_RA3_MOVE_FACING)
	{
		if (order.allThere)
			return TRUE;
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
	const Bool position = type == GameMessage::MSG_DO_MOVETO || type == GameMessage::MSG_DO_ATTACKMOVETO ||
	                      type == GameMessage::MSG_DO_FORCEMOVETO || type == GameMessage::MSG_RA3_REVERSE_MOVE;
	if (!position)
		return ai->isIdle();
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

}

//-------------------------------------------------------------------------------------------------
Bool RA3OrderChain::takeMessage(GameMessage *msg, Player *player, AIGroup *group)
{
	if (oldWay() || !player)
		return FALSE;
	const GameMessage::Type type = msg->getType();
	const Int playerIndex = player->getPlayerIndex();
	if (type == GameMessage::MSG_RA3_ORDER_MODE)
	{
		Int mode = msg->getArgumentCount() > 0 ? msg->getArgument(0)->integer : 0;
		if (mode < 0 || mode > 2)
			mode = 0;
		const Int old = orderMode(playerIndex);
		s_modes[playerIndex] = mode;
		say("player %d: order mode %d (was %d)", playerIndex, mode, old);
		if (old == 2 && mode != 2)
			releasePlans(playerIndex);
		return TRUE;
	}
	if (!group || group->isEmpty())
		return FALSE;
	// the Red Alert 3 objects of the selection
	std::vector<ObjectID> ids;
	const VecObjectID &all = group->getAllIDs();
	for (VecObjectID::const_iterator it = all.begin(); it != all.end(); ++it)
		if (Object *obj = chained(*it))
			if (RA3StateMachine::usedFor(obj))
				ids.push_back(*it);
	if (type == GameMessage::MSG_DO_STOP)
	{
		for (ObjectID id : ids)
			clearChain(id);
		return FALSE;
	}
	if (!isOrder(type) || ids.empty())
		return FALSE;
	const Int mode = orderMode(playerIndex);
	if (mode == 0)
	{
		// normal: replaces the chain (carried out at once, as always)
		for (ObjectID id : ids)
			clearChain(id);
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
	if (startNow.size() == all.size())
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
	return checkHead(obj, ai);
}

//-------------------------------------------------------------------------------------------------
Bool RA3OrderChain::afterAIUpdate(Object *obj, AIUpdateInterface *ai)
{
	return checkHead(obj, ai);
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
void RA3OrderChain::reset()
{
	for (std::map<UnsignedInt, Order>::iterator o = s_orders.begin(); o != s_orders.end(); ++o)
		deleteInstance(o->second.msg);
	s_orders.clear();
	s_chains.clear();
	s_modes.clear();
	s_nextOrder = 1;
	s_carrying = nullptr;
}
