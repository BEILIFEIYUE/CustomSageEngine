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

// RA3Plan.cpp -- OpenCNC (Red Alert 3, R11.3): see RA3Plan.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "GameClient/RA3Plan.h"

#include "Common/AudioEventRTS.h"
#include "Common/GameAudio.h"
#include "Common/GlobalData.h"
#include "Common/MessageStream.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/SageAssetManager.h"
#include "Common/SageXmlView.h"
#include "GameClient/Drawable.h"
#include "GameClient/InGameUI.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/RA3OrderChain.h"

#include <algorithm>
#include <cstdio>
#include <map>
#include <set>

namespace
{

struct Arg
{
	GameMessageArgumentDataType type;
	GameMessageArgumentType value;
};

/// an order kept: the message as it was, and the place it is for (drawn)
struct Order
{
	GameMessage::Type type = GameMessage::MSG_INVALID;
	std::vector<Arg> args;
	Coord3D where;
	ObjectID target = INVALID_ID;	///< (the place is this object's, where it is now)
	Bool hasPlace = FALSE;
};

/// a unit carrying out its step
struct Running
{
	ObjectID id;
	Bool seenBusy;
	UnsignedInt since;
	Bool endless;	///< an order it carries out until another (guarding): done once given
};

std::vector<Order> g_orders;
std::map<ObjectID, std::vector<Int> > g_plan;	// a unit's steps: the orders, in order (-1: none at that step)
Bool g_planning = FALSE;
Bool g_executing = FALSE;
Int g_step = 0;
std::vector<Running> g_running;
std::set<const GameMessage *> g_mine;			// the orders this module gave (this frame's)
Bool g_attached = FALSE;
Bool g_queue = FALSE;		///< (S3-1) the queue mode (the waypoint mode) is on
Int g_sentMode = 0;			///< (S3-1) the order mode last sent
AsciiString g_orderSound;
Bool g_soundLooked = FALSE;

#define NO_EFFECT_FRAMES ((UnsignedInt)(2 * LOGICFRAMES_PER_SECOND))	// an order never seen to make its unit busy: done

void say(const char *fmt, const char *arg, Int n)
{
	static const Bool log = getenv("GGC_RA3_PLAN_LOG") != nullptr;
	if (!log)
		return;
	fprintf(stderr, "[ra3plan] ");
	fprintf(stderr, fmt, arg, n);
	fprintf(stderr, "\n");
	fflush(stderr);
}

/// the orders a plan keeps (a unit's, given to what is selected or by its ability)
bool isOrder(GameMessage::Type t)
{
	switch (t)
	{
		case GameMessage::MSG_DO_MOVETO:
		case GameMessage::MSG_DO_ATTACKMOVETO:
		case GameMessage::MSG_DO_FORCEMOVETO:
		case GameMessage::MSG_ADD_WAYPOINT:
		case GameMessage::MSG_RA3_REVERSE_MOVE:
		case GameMessage::MSG_DO_ATTACK_OBJECT:
		case GameMessage::MSG_DO_FORCE_ATTACK_OBJECT:
		case GameMessage::MSG_DO_FORCE_ATTACK_GROUND:
		case GameMessage::MSG_ENTER:
		case GameMessage::MSG_DOCK:
		case GameMessage::MSG_GET_REPAIRED:
		case GameMessage::MSG_GET_HEALED:
		case GameMessage::MSG_DO_GUARD_POSITION:
		case GameMessage::MSG_DO_GUARD_OBJECT:
		case GameMessage::MSG_EVACUATE:
		case GameMessage::MSG_RA3_POWER:
			return true;
		default:
			return false;
	}
}

/// the local player's units the order is for: an ability's its unit, the rest the ones selected
std::vector<ObjectID> unitsOf(const GameMessage *msg)
{
	std::vector<ObjectID> out;
	Player *me = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
	if (!me)
		return out;
	if (msg->getType() == GameMessage::MSG_RA3_POWER)
	{
		const Object *o = msg->getArgumentCount() > 0 && msg->getArgumentDataType(0) == ARGUMENTDATATYPE_OBJECTID
		                  ? TheGameLogic->findObjectByID(msg->getArgument(0)->objectID) : nullptr;
		if (o && o->getControllingPlayer() == me && !o->isKindOf(KINDOF_STRUCTURE))
			out.push_back(o->getID());
		return out;
	}
	if (!TheInGameUI)
		return out;
	for (const Drawable *d : *TheInGameUI->getAllSelectedDrawables())
	{
		const Object *o = d ? d->getObject() : nullptr;
		if (o && o->getControllingPlayer() == me && o->getAI() && !o->isKindOf(KINDOF_STRUCTURE))
			out.push_back(o->getID());
	}
	return out;
}

const AsciiString &orderSound()
{
	if (g_soundLooked)
		return g_orderSound;
	g_soundLooked = TRUE;
	// (MiscAudio's PlanningModeOrderGiven: an AudioEvent by its name)
	const Sage::XmlLayout *layout = Sage::structLayout();
	if (!TheSageAssetManager || !layout)
		return g_orderSound;
	for (const Sage::Asset *listed : TheSageAssetManager->database().all(Sage::hash("MiscAudio")))
	{
		const Sage::Asset *a = TheSageAssetManager->database().find(listed->typeId, listed->instanceId);
		if (!a || !TheSageAssetManager->database().ensureData(a))
			continue;
		const Sage::XmlView v = Sage::XmlView::of(a, *layout);
		const Sage::Asset *sound = v.valid() ? v.ref("PlanningModeOrderGiven") : nullptr;
		if (sound)
		{
			g_orderSound = sound->instanceName();
			break;
		}
	}
	return g_orderSound;
}

void keep(const GameMessage *msg, const std::vector<ObjectID> &units)
{
	Order o;
	o.type = msg->getType();
	for (Int i = 0; i < msg->getArgumentCount(); ++i)
	{
		Arg a;
		a.type = msg->getArgumentDataType(i);
		a.value = *msg->getArgument(i);
		o.args.push_back(a);
	}
	// the place: an ability's (at a place, at an object), else the first place, else the first object not its own
	if (o.type == GameMessage::MSG_RA3_POWER)
	{
		const Int mode = o.args.size() > 2 ? o.args[2].value.integer : 0;
		if (mode == 1 && o.args.size() > 3)
		{
			o.where = o.args[3].value.location;
			o.hasPlace = TRUE;
		}
		else if (mode == 2 && o.args.size() > 4)
			o.target = o.args[4].value.objectID;
	}
	else
	{
		for (const Arg &a : o.args)
			if (!o.hasPlace && a.type == ARGUMENTDATATYPE_LOCATION)
			{
				o.where = a.value.location;
				o.hasPlace = TRUE;
			}
		if (!o.hasPlace)
			for (const Arg &a : o.args)
				if (o.target == INVALID_ID && a.type == ARGUMENTDATATYPE_OBJECTID &&
				    std::find(units.begin(), units.end(), a.value.objectID) == units.end())
					o.target = a.value.objectID;
	}
	const Int index = static_cast<Int>(g_orders.size());
	g_orders.push_back(o);
	for (ObjectID id : units)
	{
		// (a plan being carried out: a unit's new step comes after the step being carried out)
		std::vector<Int> &steps = g_plan[id];
		while (g_executing && static_cast<Int>(steps.size()) < g_step)
			steps.push_back(-1);
		steps.push_back(index);
	}
	say("%s: step kept for %d units", GameMessage::getCommandTypeAsString(o.type), static_cast<Int>(units.size()));
	if (TheAudio && !orderSound().isEmpty())
	{
		AudioEventRTS sound(orderSound());
		TheAudio->addAudioEvent(&sound);
	}
}

/// (S3-1) the local player's chains (the logic's)
void localChains(std::vector<RA3OrderChain::ChainView> &out)
{
	out.clear();
	Player *me = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
	if (me && TheGameLogic)
		RA3OrderChain::chainsOf(me->getPlayerIndex(), out);
}

/// (S3-1) the order mode the interface is in sent to the logic (when it changed): planning 2, queue 1, else 0; 3: the
/// plan dropped
void sendMode(Int mode)
{
	if (!TheMessageStream || !TheGameLogic || !TheGameLogic->isInGame() || TheGameLogic->isInReplayGame())
		return;
	if (mode == g_sentMode && mode != 3)
		return;
	GameMessage *m = TheMessageStream->appendMessage(GameMessage::MSG_RA3_ORDER_MODE);
	m->appendIntegerArgument(mode);
	g_sentMode = mode == 3 ? 0 : mode;
	say("%sorder mode %d sent", "", mode);
}

void sendCurrentMode()
{
	sendMode(g_planning ? 2 : g_queue ? 1 : 0);
}

class PlanTranslator : public GameMessageTranslator
{
public:
	virtual GameMessageDisposition translateGameMessage(const GameMessage *msg) override
	{
		if (!TheGlobalData || !TheGlobalData->m_ra3Only || RA3Plan::chainMode())
			return KEEP_MESSAGE;
		if (g_mine.erase(msg))
			return KEEP_MESSAGE;
		if (!isOrder(msg->getType()))
			return KEEP_MESSAGE;
		const std::vector<ObjectID> units = unitsOf(msg);
		if (g_planning)
		{
			if (units.empty())
				return KEEP_MESSAGE;
			keep(msg, units);
			return DESTROY_MESSAGE;
		}
		// (an order of the player's own: its units are out of the plan)
		for (ObjectID id : units)
		{
			g_plan.erase(id);
			for (size_t i = 0; i < g_running.size(); ++i)
				if (g_running[i].id == id)
				{
					g_running.erase(g_running.begin() + i);
					break;
				}
		}
		return KEEP_MESSAGE;
	}
};

GameMessage *post(GameMessage::Type type)
{
	GameMessage *m = TheMessageStream->appendMessage(type);
	g_mine.insert(m);
	return m;
}

void copyArgs(GameMessage *m, const Order &o)
{
	for (const Arg &a : o.args)
		switch (a.type)
		{
			case ARGUMENTDATATYPE_INTEGER: m->appendIntegerArgument(a.value.integer); break;
			case ARGUMENTDATATYPE_REAL: m->appendRealArgument(a.value.real); break;
			case ARGUMENTDATATYPE_BOOLEAN: m->appendBooleanArgument(a.value.boolean); break;
			case ARGUMENTDATATYPE_OBJECTID: m->appendObjectIDArgument(a.value.objectID); break;
			case ARGUMENTDATATYPE_DRAWABLEID: m->appendDrawableIDArgument(a.value.drawableID); break;
			case ARGUMENTDATATYPE_TEAMID: m->appendTeamIDArgument(a.value.teamID); break;
			case ARGUMENTDATATYPE_LOCATION: m->appendLocationArgument(a.value.location); break;
			case ARGUMENTDATATYPE_PIXEL: m->appendPixelArgument(a.value.pixel); break;
			case ARGUMENTDATATYPE_PIXELREGION: m->appendPixelRegionArgument(a.value.pixelRegion); break;
			case ARGUMENTDATATYPE_TIMESTAMP: m->appendTimestampArgument(a.value.timestamp); break;
			case ARGUMENTDATATYPE_WIDECHAR: m->appendWideCharArgument(a.value.wChar); break;
			default: break;
		}
}

/// the logic's selection: these units (none: nothing)
void selectForLogic(const std::vector<ObjectID> &ids)
{
	if (ids.empty())
	{
		post(GameMessage::MSG_DESTROY_SELECTED_GROUP);
		return;
	}
	GameMessage *m = post(GameMessage::MSG_CREATE_SELECTED_GROUP);
	m->appendBooleanArgument(TRUE);
	for (ObjectID id : ids)
		m->appendObjectIDArgument(id);
}

/// the step's orders given: each to its units (an ability: its unit's own); the player's selection again
bool startStep(Int step)
{
	std::map<Int, std::vector<ObjectID> > byOrder;
	bool any = false;
	for (const auto &p : g_plan)
		if (static_cast<Int>(p.second.size()) >= step)
		{
			const Object *o = TheGameLogic->findObjectByID(p.first);
			if (!o || o->isEffectivelyDead())
				continue;
			any = true;
			if (p.second[step - 1] >= 0)
				byOrder[p.second[step - 1]].push_back(p.first);
		}
	if (!any)
		return false;
	const UnsignedInt now = TheGameLogic->getFrame();
	bool selected = false;
	for (const auto &b : byOrder)
	{
		const Order &o = g_orders[b.first];
		if (o.type != GameMessage::MSG_RA3_POWER)
		{
			selectForLogic(b.second);
			selected = true;
		}
		GameMessage *m = post(o.type);
		copyArgs(m, o);
		const Bool endless = o.type == GameMessage::MSG_DO_GUARD_POSITION || o.type == GameMessage::MSG_DO_GUARD_OBJECT;
		for (ObjectID id : b.second)
			g_running.push_back(Running{id, FALSE, now, endless});
	}
	if (selected)
	{
		std::vector<ObjectID> mine;
		if (TheInGameUI)
			for (const Drawable *d : *TheInGameUI->getAllSelectedDrawables())
				if (d && d->getObject())
					mine.push_back(d->getObject()->getID());
		selectForLogic(mine);
	}
	say("step %s%d started", "", step);
	return true;
}

void finish()
{
	say("%splan done at step %d", "", g_step);
	g_executing = FALSE;
	g_step = 0;
	g_running.clear();
	g_plan.clear();
	g_orders.clear();
}

} // namespace

namespace RA3Plan
{

Bool planning()
{
	return g_planning;
}

Bool chainMode()
{
	static const Bool old = (getenv("GGC_RA3_PLAN_UI_OLD") && getenv("GGC_RA3_PLAN_UI_OLD")[0] == '1') ||
	                        (getenv("GGC_RA3_ORDERCHAIN_OLD") && getenv("GGC_RA3_ORDERCHAIN_OLD")[0] == '1');
	return TheGlobalData && TheGlobalData->m_ra3Only && !old;
}

Bool setQueue(Bool on)
{
	if (!chainMode())
		return FALSE;
	g_queue = on;
	sendCurrentMode();
	return TRUE;
}

Bool queueing()
{
	return chainMode() && g_queue;
}

void setPlanning(Bool on)
{
	if (on == g_planning)
		return;
	g_planning = on;
	if (chainMode())
	{
		say("%splanning mode %d", "", on ? 1 : 0);
		sendCurrentMode();
		return;
	}
	if (on)
	{
		// (a plan being carried out: the new steps come after it; its units' kept steps stay)
		say("%splanning mode on, %d units in a plan", "", static_cast<Int>(g_plan.size()));
		return;
	}
	if (g_plan.empty())
		return;
	if (!g_executing)
	{
		g_executing = TRUE;
		g_step = 0;
		g_running.clear();
	}
	say("%splanning mode off: the plan carried out, %d units", "", static_cast<Int>(g_plan.size()));
}

void cancel()
{
	if (chainMode())
	{
		g_planning = FALSE;
		sendMode(3);
		sendCurrentMode();
		return;
	}
	g_planning = FALSE;
	finish();
}

Bool executing()
{
	if (chainMode())
	{
		std::vector<RA3OrderChain::ChainView> chains;
		localChains(chains);
		for (const RA3OrderChain::ChainView &c : chains)
			if (c.active > 0)
				return TRUE;
		return FALSE;
	}
	return g_executing;
}

Int stepCount()
{
	size_t n = 0;
	if (chainMode())
	{
		std::vector<RA3OrderChain::ChainView> chains;
		localChains(chains);
		for (const RA3OrderChain::ChainView &c : chains)
			n = (size_t)c.orders > n ? (size_t)c.orders : n;
		return static_cast<Int>(n);
	}
	for (const auto &p : g_plan)
		n = p.second.size() > n ? p.second.size() : n;
	return static_cast<Int>(n);
}

Int currentStep()
{
	if (chainMode())
		return 0;	// (no step common to the units: each goes on by itself)
	return g_executing ? g_step : 0;
}

Int unitCount()
{
	if (chainMode())
	{
		std::vector<RA3OrderChain::ChainView> chains;
		localChains(chains);
		return static_cast<Int>(chains.size());
	}
	return static_cast<Int>(g_plan.size());
}

void lines(std::vector<std::vector<Coord3D> > &out)
{
	out.clear();
	if (!TheGameLogic)
		return;
	if (chainMode())
	{
		// (S3-1) each unit with orders kept: from it through their places
		std::vector<RA3OrderChain::ChainView> chains;
		localChains(chains);
		for (const RA3OrderChain::ChainView &c : chains)
		{
			const Object *u = TheGameLogic->findObjectByID(c.id);
			if (!u || c.places.empty())
				continue;
			std::vector<Coord3D> line;
			line.push_back(*u->getPosition());
			line.insert(line.end(), c.places.begin(), c.places.end());
			out.push_back(line);
		}
		return;
	}
	const Int from = g_executing ? (g_step > 0 ? g_step : 1) : 1;
	for (const auto &p : g_plan)
	{
		const Object *u = TheGameLogic->findObjectByID(p.first);
		if (!u || u->isEffectivelyDead())
			continue;
		std::vector<Coord3D> line;
		line.push_back(*u->getPosition());
		for (size_t k = static_cast<size_t>(from - 1); k < p.second.size(); ++k)
		{
			if (p.second[k] < 0)
				continue;
			const Order &o = g_orders[p.second[k]];
			if (o.hasPlace)
				line.push_back(o.where);
			else if (const Object *t = o.target != INVALID_ID ? TheGameLogic->findObjectByID(o.target) : nullptr)
				line.push_back(*t->getPosition());
		}
		if (line.size() > 1)
			out.push_back(line);
	}
}

void update()
{
	g_mine.clear();
	if (!TheGlobalData || !TheGlobalData->m_ra3Only || !TheMessageStream || !TheGameLogic)
		return;
	if (!g_attached)
	{
		// (after the command translator, 70: the orders it makes from the right click)
		TheMessageStream->attachTranslator(new PlanTranslator, 75);
		g_attached = TRUE;
	}
	if (!g_executing || !TheGameLogic->isInGame() || TheGameLogic->isInReplayGame())
		return;
	// the step being carried out: done when every one of its units is idle again (or gone)
	const UnsignedInt now = TheGameLogic->getFrame();
	bool done = true;
	for (Running &r : g_running)
	{
		const Object *o = TheGameLogic->findObjectByID(r.id);
		const AIUpdateInterface *ai = o && !o->isEffectivelyDead() ? o->getAI() : nullptr;
		if (!ai || r.endless)
			continue;
		const Bool idle = ai->isIdle();
		if (!idle)
			r.seenBusy = TRUE;
		if (!(idle && (r.seenBusy || now - r.since > NO_EFFECT_FRAMES)))
			done = false;
	}
	if (!done)
		return;
	g_running.clear();
	if (!startStep(++g_step))
		finish();
}

void reset()
{
	g_planning = FALSE;
	g_queue = FALSE;
	g_sentMode = 0;
	finish();
	g_mine.clear();
}

} // namespace RA3Plan
