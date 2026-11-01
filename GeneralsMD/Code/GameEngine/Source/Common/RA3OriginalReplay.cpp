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

// RA3OriginalReplay.cpp -- OpenCNC (Red Alert 3, V1): an original replay's orders played in our engine
// (Common/RA3OriginalReplay.h; the orders file: tools/ra3/ra3orig.py)

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/RA3OriginalReplay.h"
#include "Common/Science.h"

#include "Common/MessageStream.h"
#include "Common/Money.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/SageGame.h"
#include "Common/SpecialPower.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Upgrade.h"
#include "GameClient/Display.h"
#include "GameClient/Drawable.h"
#include "GameClient/View.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Commands.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Weapon.h"

#include <cstring>
#include <algorithm>
#include <cctype>
#include <cstdarg>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>
#include "WWMath/DetMath.h"	// OpenCNC (M1): the logic's transcendental functions

namespace RA3OriginalReplay
{
namespace
{

/// what an original id is
struct IdDef
{
	enum Kind { MADE, MAP } kind = MADE;
	std::string what;     // the GameObject
	Int n = 1;            // MADE: the n-th of them made for the player
	Real x = 0, y = 0;    // MAP: near there
};

struct Order
{
	UnsignedInt frame = 0;            // the original's logic frame (15 a second)
	std::vector<std::string> words;   // the verb and its arguments
	Int line = 0;
};

struct State
{
	Bool loaded = FALSE;
	void (*log)(const char *text) = nullptr;
	std::map<UnsignedInt, IdDef> ids;
	std::map<UnsignedInt, ObjectID> bound;         // an original id, once found: our object
	std::map<std::string, std::vector<ObjectID> > made;   // the local player's objects of each kind, as they came
	ObjectID lastSeen = INVALID_ID;
	std::vector<Order> orders;
	size_t next = 0;                  // the first order not carried out yet
	std::vector<UnsignedInt> selection;   // the original's selection (its ids)
	std::map<std::string, Int> done, missed;   // by verb
	std::map<UnsignedInt, Int> unknown;        // ids never found: how many orders named them
	struct Camera
	{
		UnsignedInt frame;
		Coord3D eye;
		Real pitch;       // below the horizon (radians)
	};
	std::vector<Camera> cameras;               // (V2) the player's camera, by the original's frame
	UnsignedInt shotsEvery = 0;                // (V2) GGC_RA3_ORIG_SHOTS: a picture every that many logic frames
	UnsignedInt shotsFrom = 0, shotsTo = ~0u;  // (2026-10-28) GGC_RA3_ORIG_SHOTS=<n>,<from>,<to>: only those frames
	struct ShotRange { UnsignedInt every, from, to; };
	std::vector<ShotRange> shotRanges;         // (test8) several: <n>,<from>,<to>;<n>,<from>,<to>;...
	Bool followCamera = TRUE;                  // (V2) GGC_RA3_ORIG_CAMERA=0: the camera is left alone
	Bool camLog = FALSE;                       // (V2) GGC_RA3_ORIG_CAMLOG=1: both cameras every 10 s
	Coord3D pivotOffset = {0, 0, 0};           // our view's pivot from the middle of the screen on the ground
	Coord3D lookedAtStore = {0, 0, 0};
	const Coord3D *lookedAt = nullptr;         // where the pivot was put last frame
	std::vector<UnsignedInt> watch;            // (2026-10-29) GGC_RA3_ORIG_WATCH=<id>,<id>...[:<n>]: where these are
	UnsignedInt watchEvery = 15;               //   every n logic frames (the original's ids)
	// (2026-10-31, test8) the orders given in planning mode (command 2F [2,0], IDA round 11 11.4): kept with the
	// selection of then, carried out together when the mode is left ("release"). A planning-mode stand-in in the replay
	// only: our logic has no planning mode yet (S3-1 brings it into the logic)
	struct Planned
	{
		std::vector<UnsignedInt> selection;
		Order order;
	};
	std::vector<Planned> planned;
};
State s;

void say(const char *fmt, ...)
{
	char text[1024];
	va_list args;
	va_start(args, fmt);
	vsnprintf(text, sizeof(text), fmt, args);
	va_end(args);
	if (s.log)
		s.log(text);
	else
		fprintf(stderr, "[ra3original] %s\n", text);
}

std::vector<std::string> splitWords(const std::string &line)
{
	std::vector<std::string> w;
	size_t i = 0;
	while (i < line.size())
	{
		while (i < line.size() && (line[i] == ' ' || line[i] == '\t' || line[i] == '\r' || line[i] == '\n'))
			++i;
		size_t j = i;
		while (j < line.size() && line[j] != ' ' && line[j] != '\t' && line[j] != '\r' && line[j] != '\n')
			++j;
		if (j > i)
			w.push_back(line.substr(i, j - i));
		i = j;
	}
	return w;
}

const ThingTemplate *findThing(const std::string &name)
{
	if (!TheThingFactory)
		return nullptr;
	if (const ThingTemplate *tt = TheThingFactory->findTemplate(AsciiString(name.c_str()), FALSE))
		return tt;
	return TheThingFactory->findTemplate(AsciiString(Sage::objectName(name).c_str()), FALSE);
}

const SpecialPowerTemplate *findPower(const std::string &name)
{
	if (!TheSpecialPowerStore)
		return nullptr;
	if (const SpecialPowerTemplate *sp = TheSpecialPowerStore->findSpecialPowerTemplate(AsciiString((Sage::definitionPrefix() + name).c_str())))
		return sp;
	return TheSpecialPowerStore->findSpecialPowerTemplate(AsciiString(name.c_str()));
}

const UpgradeTemplate *findUpgrade(const std::string &name)
{
	if (!TheUpgradeCenter)
		return nullptr;
	if (const UpgradeTemplate *u = TheUpgradeCenter->findUpgrade(AsciiString((Sage::definitionPrefix() + name).c_str())))
		return u;
	return TheUpgradeCenter->findUpgrade(AsciiString(name.c_str()));
}

/// the local player's objects made since the last look, in the order they came (their ids)
void lookForNew()
{
	Player *me = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
	if (!me || !TheGameLogic)
		return;
	std::vector<Object *> fresh;
	ObjectID highest = s.lastSeen;
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		if (o->getID() <= s.lastSeen)
			continue;
		if (o->getID() > highest)
			highest = o->getID();
		if (o->getControllingPlayer() == me)
			fresh.push_back(o);
	}
	std::sort(fresh.begin(), fresh.end(), [](const Object *a, const Object *b) { return a->getID() < b->getID(); });
	for (Object *o : fresh)
		s.made[o->getTemplate()->getName().str()].push_back(o->getID());
	s.lastSeen = highest;
}

/// our object for an original id (nullptr: not known, not made yet, or dead)
Object *resolve(UnsignedInt id)
{
	if (id == 0)
		return nullptr;
	std::map<UnsignedInt, ObjectID>::const_iterator b = s.bound.find(id);
	if (b != s.bound.end())
		return TheGameLogic->findObjectByID(b->second);
	std::map<UnsignedInt, IdDef>::const_iterator d = s.ids.find(id);
	if (d == s.ids.end())
	{
		++s.unknown[id];
		return nullptr;
	}
	const IdDef &def = d->second;
	if (def.kind == IdDef::MADE)
	{
		const ThingTemplate *tt = findThing(def.what);
		const std::string engineName = tt ? tt->getName().str() : def.what;
		std::map<std::string, std::vector<ObjectID> >::const_iterator m = s.made.find(engineName);
		if (m == s.made.end() || (Int)m->second.size() < def.n)
			return nullptr;   // (not made yet)
		s.bound[id] = m->second[def.n - 1];
		say("id %u: our %s #%d (object %u)", id, engineName.c_str(), def.n, (unsigned)m->second[def.n - 1]);
		return TheGameLogic->findObjectByID(m->second[def.n - 1]);
	}
	// a map object: the nearest of that kind (else the nearest object at all, within 60) to the place
	const ThingTemplate *tt = findThing(def.what);
	Object *best = nullptr, *bestAny = nullptr;
	Real bestD = 1e30f, bestAnyD = 60.0f * 60.0f;
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		const Real dx = o->getPosition()->x - def.x, dy = o->getPosition()->y - def.y;
		const Real dist = dx * dx + dy * dy;
		if (tt && o->getTemplate()->isEquivalentTo(tt) && dist < bestD)
		{
			bestD = dist;
			best = o;
		}
		if (dist < bestAnyD && !o->isKindOf(KINDOF_PROJECTILE))
		{
			bestAnyD = dist;
			bestAny = o;
		}
	}
	Object *o = best ? best : bestAny;
	if (!o)
	{
		++s.unknown[id];
		return nullptr;
	}
	s.bound[id] = o->getID();
	say("id %u: the map's %s at %.0f %.0f (object %u, %.0f away)", id, o->getTemplate()->getName().str(), o->getPosition()->x,
	    o->getPosition()->y, (unsigned)o->getID(), sqrtf(best ? bestD : bestAnyD));
	return o;
}

UnsignedInt idOf(const std::string &w)
{
	return (UnsignedInt)strtoul(w.c_str(), nullptr, 10);
}

Bool readPos(const std::vector<std::string> &w, size_t at, Coord3D &p)
{
	if (w.size() < at + 3)
		return FALSE;
	p.x = (Real)atof(w[at].c_str());
	p.y = (Real)atof(w[at + 1].c_str());
	p.z = (Real)atof(w[at + 2].c_str());
	return TRUE;
}

/// the selection now (what of it is there)
std::vector<const Object *> selected()
{
	std::vector<const Object *> objs;
	for (UnsignedInt id : s.selection)
		if (const Object *o = resolve(id))
			if (!o->isEffectivelyDead())
				objs.push_back(o);
	return objs;
}

/// carries out one order; FALSE: left out (why: in note)
Bool carryOut(const Order &order, std::string &note)
{
	const std::vector<std::string> &w = order.words;
	const std::string &v = w[0];
	Coord3D p;
	if (v == "select")
	{
		s.selection.clear();
		for (size_t i = 1; i < w.size(); ++i)
			s.selection.push_back(idOf(w[i]));
		const std::vector<const Object *> objs = selected();
		RA3Commands::postSelect(objs);
		if (objs.size() < s.selection.size())
			note = "some not there";
		return TRUE;
	}
	// (test8) added to the selection; all his units (the ids file's units that are there)
	if (v == "addselect" || v == "selectall")
	{
		if (v == "selectall")
		{
			s.selection.clear();
			for (std::map<UnsignedInt, IdDef>::const_iterator d = s.ids.begin(); d != s.ids.end(); ++d)
				if (const Object *o = resolve(d->first))
					if (!o->isEffectivelyDead() && !o->isKindOf(KINDOF_STRUCTURE) && o->getAI() != nullptr)
						s.selection.push_back(d->first);
		}
		for (size_t i = 1; i < w.size(); ++i)
			if (std::find(s.selection.begin(), s.selection.end(), idOf(w[i])) == s.selection.end())
				s.selection.push_back(idOf(w[i]));
		const std::vector<const Object *> objs = selected();
		RA3Commands::postSelect(objs);
		if (objs.size() < s.selection.size())
			note = "some not there";
		return TRUE;
	}
	if (v == "protocol" && w.size() >= 2)
	{
		std::string name = w[1];
		const std::string prefix = Sage::definitionPrefix();
		if (name.compare(0, prefix.size(), prefix) != 0)
			name = prefix + name;
		Bool known = FALSE;
		if (TheScienceStore)
			for (const AsciiString &n : TheScienceStore->friend_getScienceNames())
				if (n.compareNoCase(name.c_str()) == 0)
					known = TRUE;
		if (!known)
		{
			note = "no such protocol";
			return FALSE;
		}
		RA3Commands::postPurchaseProtocol(static_cast<Int>(TheScienceStore->getScienceFromInternalName(AsciiString(name.c_str()))));
		return TRUE;
	}
	if (v == "unselect" && w.size() >= 2)
	{
		// (2026-10-31, test8) all the ids named (f8488: the Apocalypses and the Conscripts out of the select-all)
		for (size_t i = 1; i < w.size(); ++i)
			s.selection.erase(std::remove(s.selection.begin(), s.selection.end(), idOf(w[i])), s.selection.end());
		RA3Commands::postSelect(selected());
		return TRUE;
	}
	if (v == "end")
		return TRUE;
	// (S3-1) the order mode (command 2F, the original's message 559): the logic keeps the orders (RA3OrderChain)
	if (v == "ordermode" && w.size() >= 2)
	{
		RA3Commands::postOrderMode(atoi(w[1].c_str()));
		return TRUE;
	}
	// (test8) planning mode, kept here (the orders files of before S3-1; ra3orig.py --stand-in): kept for now, with the
	// selection
	if (v == "plan" && w.size() >= 2)
	{
		State::Planned plan;
		plan.selection = s.selection;
		plan.order = order;
		plan.order.words.erase(plan.order.words.begin());
		s.planned.push_back(plan);
		char buf[64];
		snprintf(buf, sizeof(buf), "kept (%u planned), %u selected", (unsigned)s.planned.size(), (unsigned)plan.selection.size());
		note = buf;
		return TRUE;
	}
	// (test8) planning mode left: the planned orders, in their order; a unit's second planned move goes after its first
	// (the plan is a queue for each unit). The selection is put back after
	if (v == "release")
	{
		const std::vector<UnsignedInt> was = s.selection;
		std::vector<UnsignedInt> planned;   // the units that have a planned order already
		Int ok = 0, all = 0;
		for (State::Planned &plan : s.planned)
		{
			std::vector<UnsignedInt> first, again;
			for (UnsignedInt id : plan.selection)
				(std::find(planned.begin(), planned.end(), id) == planned.end() ? first : again).push_back(id);
			const std::string verb = plan.order.words[0];
			for (Int part = 0; part < 2; ++part)
			{
				s.selection = part == 0 ? first : again;
				if (s.selection.empty())
					continue;
				Order o = plan.order;
				if (part == 1 && verb == "move")
					o.words[0] = "waypoint";
				std::string why;
				++all;
				if (carryOut(o, why))
					++ok;
				else
					say("release: %s left out: %s", verb.c_str(), why.c_str());
			}
			planned.insert(planned.end(), first.begin(), first.end());
		}
		s.planned.clear();
		s.selection = was;
		RA3Commands::postSelect(selected());
		char buf[64];
		snprintf(buf, sizeof(buf), "%d of %d planned orders", ok, all);
		note = buf;
		return all == 0 || ok > 0;
	}

	// the orders for what is selected
	if (v == "move" || v == "attack" || v == "forceattack" || v == "forceground" || v == "enter" || v == "dock" ||
	    v == "stop" || v == "waypoint")
	{
		const std::vector<const Object *> objs = selected();
		if (objs.empty())
		{
			note = "nothing selected there";
			return FALSE;
		}
		const Object *target = nullptr;
		if (v == "attack" || v == "forceattack" || v == "enter" || v == "dock")
		{
			target = w.size() >= 2 ? resolve(idOf(w[1])) : nullptr;
			if (!target)
			{
				note = "no target";
				return FALSE;
			}
		}
		if ((v == "move" || v == "forceground" || v == "waypoint") && !readPos(w, 1, p))
		{
			note = "no place";
			return FALSE;
		}
		RA3Commands::postSelect(objs);
		// (2026-10-30, test5) where the target is from the first of them (when an attack does not happen)
		if (target && (v == "attack" || v == "forceattack"))
		{
			char buf[160];
			const Coord3D *a = objs[0]->getPosition(), *b = target->getPosition();
			snprintf(buf, sizeof(buf), "%s %u at %.0f %.0f, %.0f from %s %u", target->getTemplate()->getName().str(),
				(unsigned)target->getID(), b->x, b->y, sqrtf((a->x - b->x) * (a->x - b->x) + (a->y - b->y) * (a->y - b->y)),
				objs[0]->getTemplate()->getName().str(), (unsigned)objs[0]->getID());
			note = buf;
		}
		// (S3) a move dragged to face (command 2C): the units turn to it once there. GGC_RA3_ORIG_FACING_OLD=1: a plain
		// move, as before
		static const Bool facingOld = getenv("GGC_RA3_ORIG_FACING_OLD") && getenv("GGC_RA3_ORIG_FACING_OLD")[0] == '1';
		// (IDA round 13) "move x y z facing a [template k] [reverse]": the formation template's index; the original's
		// flagB set (it drives backwards there)
		if (v == "move" && w.size() >= 6 && w[4] == "facing" && !facingOld)
		{
			Bool reverse = FALSE;
			Int formation = -1;
			for (size_t i = 6; i < w.size(); ++i)
				if (w[i] == "reverse")
					reverse = TRUE;
				else if (w[i] == "template" && i + 1 < w.size())
					formation = atoi(w[++i].c_str());
			RA3Commands::postMoveFacing(p, (Real)atof(w[5].c_str()), reverse, formation);
		}
		else if (v == "move")
			RA3Commands::postMoveTo(p);
		else if (v == "waypoint")
			RA3Commands::postAddWaypoint(p);	// (test8) the waypoint key: after the others
		else if (v == "attack")
			RA3Commands::postAttack(target);
		else if (v == "forceattack")
			RA3Commands::postForceAttack(target);
		else if (v == "forceground")
			RA3Commands::postForceAttackGround(p);
		else if (v == "enter")
			RA3Commands::postEnter(target);
		else if (v == "dock")
		{
			GameMessage *msg = TheMessageStream->appendMessage(GameMessage::MSG_DOCK);
			msg->appendObjectIDArgument(target->getID());
		}
		else
			RA3Commands::postStop();
		return TRUE;
	}

	// the orders for one object (the first argument)
	if (w.size() < 2)
	{
		note = "no object";
		return FALSE;
	}
	// (test8) a player's power (a protocol: the original names object 1, or 0): the object of his that has it
	const Bool playerPower = v == "power" && idOf(w[1]) <= 1;
	const Object *o = playerPower ? nullptr : resolve(idOf(w[1]));
	if (!o && playerPower && w.size() >= 3)
		if (const SpecialPowerTemplate *sp = findPower(w[2]))
			if (Player *me = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr)
				for (Object *x = TheGameLogic->getFirstObject(); x && !o; x = x->getNextObject())
					if (x->getControllingPlayer() == me && !x->isEffectivelyDead() && x->getSpecialPowerModule(sp))
						o = x;
	if (!o || o->isEffectivelyDead())
	{
		note = "its object is not there";
		return FALSE;
	}
	if (v == "evacuate")
	{
		std::vector<const Object *> one(1, o);
		RA3Commands::postSelect(one);
		RA3Commands::postEvacuate();
		return TRUE;
	}
	if (v == "sell")
	{
		RA3Commands::postSell(o);
		return TRUE;
	}
	if (v == "repair")
	{
		RA3Commands::postRepair(o);	// (test8) on or off, as the original's button
		return TRUE;
	}
	if (v == "rally" && readPos(w, 2, p))
	{
		RA3Commands::postRallyPoint(o, p);
		return TRUE;
	}
	if (v == "produce" || v == "cancelproduce" || v == "construct" || v == "cancelconstruct" || v == "place")
	{
		const ThingTemplate *tt = w.size() >= 3 ? findThing(w[2]) : nullptr;
		if (!tt)
		{
			note = "no such object";
			return FALSE;
		}
		if (v == "produce")
			RA3Commands::postProduce(o, tt, w.size() >= 4 ? std::max(1, atoi(w[3].c_str())) : 1);	// (test8) a batch of five
		// (2026-10-30, test5: the original's command 06) one of them taken off the queue
		else if (v == "cancelproduce")
			RA3Commands::postCancelProduce(o, tt);
		else if (v == "construct")
			RA3Commands::postConstruct(o, tt);
		else if (v == "cancelconstruct")
			RA3Commands::postCancelConstruct(o, tt);
		else if (readPos(w, 3, p) && w.size() >= 7)
			RA3Commands::postPlace(o, tt, p, (Real)atof(w[6].c_str()));
		else
		{
			note = "no place";
			return FALSE;
		}
		return TRUE;
	}
	if (v == "research" || v == "cancelresearch")
	{
		const UpgradeTemplate *u = w.size() >= 3 ? findUpgrade(w[2]) : nullptr;
		if (!u)
		{
			note = "no such upgrade";
			return FALSE;
		}
		if (v == "research")
			RA3Commands::postResearch(o, u);
		else
			RA3Commands::postCancelResearch(o, u);
		return TRUE;
	}
	if (v == "power")
	{
		const SpecialPowerTemplate *sp = w.size() >= 3 ? findPower(w[2]) : nullptr;
		if (!sp)
		{
			note = "no such power";
			return FALSE;
		}
		Coord3D at;
		Bool hasAt = FALSE;
		const Object *target = nullptr;
		Real angle = INVALID_ANGLE;
		for (size_t i = 3; i < w.size(); ++i)
		{
			if (w[i] == "at" && readPos(w, i + 1, at))
			{
				hasAt = TRUE;
				i += 3;
			}
			else if (w[i] == "target" && i + 1 < w.size())
			{
				target = resolve(idOf(w[++i]));
				if (!target)
				{
					note = "no target";
					return FALSE;
				}
			}
			else if (w[i] == "angle" && i + 1 < w.size())
				angle = (Real)atof(w[++i].c_str());
		}
		// (the interface: everything selected of its kind uses it, the one named among them)
		std::vector<const Object *> users;
		const std::vector<const Object *> objs = selected();
		if (std::find(objs.begin(), objs.end(), o) != objs.end())
		{
			for (const Object *x : objs)
				if (x->getTemplate()->isEquivalentTo(o->getTemplate()))
					users.push_back(x);
		}
		else
			users.push_back(o);
		for (const Object *x : users)
			RA3Commands::postPower(x, sp, hasAt ? &at : nullptr, target, angle);
		if (users.size() > 1)
			note = std::to_string(users.size()) + " of them";
		return TRUE;
	}
	note = "not known";
	return FALSE;
}

/// (V2) the view where the original's player had it at the logic frame t (between two of its places, on the way from one
/// to the next; a jump of more than 250: at the next one); then a picture of it, if asked for (GGC_RA3_ORIG_SHOTS)
void followTheCamera(UnsignedInt t)
{
	if (!TheTacticalView || !TheTerrainLogic)
		return;
	if (s.followCamera && !s.cameras.empty())
	{
		const Real f = t * 15.0f / (Real)LOGICFRAMES_PER_SECOND;
		size_t k = 0;
		while (k + 1 < s.cameras.size() && s.cameras[k + 1].frame <= f)
			++k;
		State::Camera c = s.cameras[k];
		if (k + 1 < s.cameras.size() && s.cameras[k].frame <= f)
		{
			const State::Camera &a = s.cameras[k], &b = s.cameras[k + 1];
			const Real dx = b.eye.x - a.eye.x, dy = b.eye.y - a.eye.y;
			if (dx * dx + dy * dy < 250.0f * 250.0f && b.frame > a.frame)
			{
				const Real u = (f - a.frame) / (Real)(b.frame - a.frame);
				c.eye.x = a.eye.x + u * dx;
				c.eye.y = a.eye.y + u * dy;
				c.eye.z = a.eye.z + u * (b.eye.z - a.eye.z);
				c.pitch = a.pitch + u * (b.pitch - a.pitch);
			}
		}
		// where its view meets the ground: ahead of it (the original's yaw is 0: north, +y), its height over the ground
		// / tan(pitch); twice, the ground's height there
		const Real tanPitch = DETMATH_tanf(c.pitch > 0.1f ? c.pitch : 0.1f);
		auto surface = [](Real x, Real y)   // (the ground, or the sea's surface over it)
		{
			Real ground = TheTerrainLogic->getGroundHeight(x, y), water = 0.0f;
			if (TheTerrainLogic->isUnderwater(x, y, &water) && water > ground)
				ground = water;
			return ground;
		};
		Coord3D target = c.eye;
		Real ground = surface(c.eye.x, c.eye.y);
		for (Int i = 0; i < 2; ++i)
		{
			target.y = c.eye.y + (c.eye.z - ground) / tanPitch;
			ground = surface(target.x, target.y);
		}
		target.z = ground;
		// our camera's pivot is not the screen's centre: the centre where the original's was, from the last frame's camera
		// (where our view's middle met the ground then, against where we put the pivot)
		const Coord3D eye = TheTacticalView->get3DCameraPosition(), dir = TheTacticalView->get3DCameraDirection();
		if (s.lookedAt && dir.z < -0.05f)
		{
			const Real k = (eye.z - s.lookedAt->z) / -dir.z;
			s.pivotOffset.x = s.lookedAt->x - (eye.x + dir.x * k);
			s.pivotOffset.y = s.lookedAt->y - (eye.y + dir.y * k);
			if (s.camLog && t % 150 == 0)
				say("camera t=%u: the original's eye %.0f %.0f %.0f pitch %.1f, centre %.0f %.0f; ours eye %.0f %.0f %.0f pitch %.1f, "
				    "%.0f to the ground (the original's %.0f), pivot offset %.0f %.0f, zoom %.3f height %.0f", t, c.eye.x, c.eye.y,
				    c.eye.z, c.pitch * 180 / PI, target.x, target.y, eye.x, eye.y, eye.z, DETMATH_asinf(-dir.z) * 180 / PI, k,
				    (c.eye.z - ground) / DETMATH_sinf(c.pitch), s.pivotOffset.x, s.pivotOffset.y, TheTacticalView->getZoom(),
				    TheTacticalView->getHeightAboveGround());
		}
		Coord3D at = target;
		at.x += s.pivotOffset.x;
		at.y += s.pivotOffset.y;
		TheTacticalView->lookAt(&at);
		s.lookedAtStore = at;
		s.lookedAt = &s.lookedAtStore;
	}
	Bool shoot = s.shotsEvery && t % s.shotsEvery == 0 && t >= s.shotsFrom && t <= s.shotsTo;
	for (const State::ShotRange &r : s.shotRanges)
		if (r.every && t % r.every == 0 && t >= r.from && t <= r.to)
			shoot = TRUE;
	if (shoot && TheDisplay)
	{
		char name[32];
		snprintf(name, sizeof(name), "o%05u.jpg", t);
		TheDisplay->dumpNextFrame(name);
	}
}

/// what the local player has now, by kind ("census": compared with the original's at the same time)
void census(UnsignedInt t)
{
	Player *me = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
	if (!me || !TheGameLogic)
		return;
	std::map<std::string, Int> count;
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
		if (o->getControllingPlayer() == me && !o->isEffectivelyDead() && !o->isKindOf(KINDOF_PROJECTILE))
			++count[o->getTemplate()->getName().str()];
	std::string text;
	for (const auto &kv : count)
		text += " " + kv.first + (kv.second > 1 ? " x" + std::to_string(kv.second) : std::string());
	say("t=%u (%.0f s) money %u, has:%s", t, t / (Real)LOGICFRAMES_PER_SECOND, me->getMoney()->countMoney(), text.c_str());
}

} // namespace

Bool load(const char *path, void (*log)(const char *text))
{
	s = State();
	s.log = log;
	FILE *f = fopen(path, "rb");
	if (!f)
	{
		say("cannot read %s", path);
		return FALSE;
	}
	std::string line;
	Int lineNo = 0;
	char buf[2048];
	while (fgets(buf, sizeof(buf), f))
	{
		++lineNo;
		line = buf;
		const size_t hash = line.find('#');
		if (hash != std::string::npos)
			line.erase(hash);
		const std::vector<std::string> w = splitWords(line);
		if (w.empty())
			continue;
		if (w[0] == "map")
			continue;
		if (w[0] == "id" && w.size() >= 4)
		{
			IdDef d;
			d.what = w[3];
			if (w[2] == "made" || w[2] == "start")
			{
				d.kind = IdDef::MADE;
				d.n = w.size() >= 5 ? atoi(w[4].c_str()) : 1;
				if (d.n < 1)
					d.n = 1;
			}
			else if (w[2] == "map" && w.size() >= 6)
			{
				d.kind = IdDef::MAP;
				d.x = (Real)atof(w[4].c_str());
				d.y = (Real)atof(w[5].c_str());
			}
			else
				continue;
			s.ids[idOf(w[1])] = d;
			continue;
		}
		if (w.size() >= 9 && w[1] == "camera" && isdigit((unsigned char)w[0][0]))
		{
			State::Camera c;
			c.frame = idOf(w[0]);
			c.eye.x = (Real)atof(w[2].c_str());
			c.eye.y = (Real)atof(w[3].c_str());
			c.eye.z = (Real)atof(w[4].c_str());
			// (its turn about x from straight down: 37.5 degrees, so 52.5 down from the horizon)
			c.pitch = PI / 2.0f - 2.0f * DETMATH_atan2f((Real)atof(w[5].c_str()), (Real)atof(w[8].c_str()));
			s.cameras.push_back(c);
			continue;
		}
		if (w.size() >= 2 && isdigit((unsigned char)w[0][0]))
		{
			Order o;
			o.frame = idOf(w[0]);
			o.words.assign(w.begin() + 1, w.end());
			o.line = lineNo;
			s.orders.push_back(o);
		}
	}
	fclose(f);
	std::stable_sort(s.orders.begin(), s.orders.end(), [](const Order &a, const Order &b) { return a.frame < b.frame; });
	std::stable_sort(s.cameras.begin(), s.cameras.end(), [](const State::Camera &a, const State::Camera &b) { return a.frame < b.frame; });
	if (const char *e = getenv("GGC_RA3_ORIG_SHOTS"))
	{
		unsigned every = 0, from = 0, to = ~0u;
		sscanf(e, "%u,%u,%u", &every, &from, &to);
		s.shotsEvery = every;
		s.shotsFrom = from;
		s.shotsTo = to;
		for (const char *semi = strchr(e, ';'); semi; semi = strchr(semi + 1, ';'))
		{
			unsigned n = 0, a = 0, b = ~0u;
			if (sscanf(semi + 1, "%u,%u,%u", &n, &a, &b) >= 1)
				s.shotRanges.push_back({n, a, b});
		}
	}
	if (const char *e = getenv("GGC_RA3_ORIG_CAMERA"))
		s.followCamera = e[0] != '0';
	s.camLog = getenv("GGC_RA3_ORIG_CAMLOG") != nullptr;
	if (const char *e = getenv("GGC_RA3_ORIG_WATCH"))
	{
		for (const char *c = e; *c && *c != ':';)
		{
			char *end = nullptr;
			const unsigned long id = strtoul(c, &end, 10);
			if (end == c)
				break;
			s.watch.push_back((UnsignedInt)id);
			c = *end == ',' ? end + 1 : end;
		}
		if (const char *colon = strchr(e, ':'))
			s.watchEvery = std::max(1u, (UnsignedInt)atoi(colon + 1));
	}
	s.loaded = TRUE;
	say("%s: %u ids, %u orders (to frame %u), %u camera places%s", path, (unsigned)s.ids.size(), (unsigned)s.orders.size(),
	    s.orders.empty() ? 0u : s.orders.back().frame, (unsigned)s.cameras.size(), s.shotsEvery || !s.shotRanges.empty() ? ", pictures" : "");
	return TRUE;
}

Bool active()
{
	return s.loaded;
}

void step(UnsignedInt t)
{
	if (!s.loaded || !TheGameLogic)
		return;
	lookForNew();
	if (t % (100 * (UnsignedInt)LOGICFRAMES_PER_SECOND) == 0)
		census(t);
	followTheCamera(t);
	// (the original's frames are 15 a second: at another rate, those up to this frame)
	const UnsignedInt fps = (UnsignedInt)LOGICFRAMES_PER_SECOND;
	// (2026-10-29, test4) a frame early: an order goes as a message, which the logic carries out the frame after; the
	// original's frame is the one it is carried out in (the Sickle turned at once at f4378 for its leap, ours from f4379).
	// GGC_RA3_ORIG_LATE_OLD=1: in its frame, as before (carried out a frame late)
	static const Bool lateOld = getenv("GGC_RA3_ORIG_LATE_OLD") && getenv("GGC_RA3_ORIG_LATE_OLD")[0] == '1';
	const UnsignedInt lead = lateOld ? 0 : 1;
	while (s.next < s.orders.size() && (unsigned long long)s.orders[s.next].frame * fps <= (unsigned long long)(t + lead) * 15)
	{
		const Order &o = s.orders[s.next++];
		std::string note;
		const Bool ok = carryOut(o, note);
		++(ok ? s.done : s.missed)[o.words[0]];
		std::string text;
		for (const std::string &x : o.words)
			text += (text.empty() ? "" : " ") + x;
		say("frame %u (%u): %s: %s%s%s", o.frame, t, text.c_str(), ok ? "done" : "left out", note.empty() ? "" : ", ",
		    note.c_str());
	}
	// (the watched objects: where they are, which way they face, what their AI does; (S3-0) the AI state in its
	// machine's own numbers: Red Alert 3's, as the original's, for an RA3StateMachine)
	if (!s.watch.empty() && t % s.watchEvery == 0)
		for (UnsignedInt id : s.watch)
		{
			if (s.bound.find(id) == s.bound.end() && s.ids.find(id) == s.ids.end())
				continue;
			const Object *o = resolve(id);
			if (!o)
				continue;
			const Coord3D *p = o->getPosition();
			const AIUpdateInterface *ai = o->getAI();
			const Coord3D *goal = ai ? ai->getGoalPosition() : nullptr;
			const Weapon *weapon = o->getCurrentWeapon();
			// (2026-10-30) also its weapon, its target, its health and how high it is, whether it is held
			const Object *victim = ai ? ai->getCurrentVictim() : nullptr;
			const BodyModuleInterface *body = o->getBodyModule();
			// (2026-10-31) and its model conditions (the Striker-VX's ATTACKING: the original stands up to aim at the air)
			AsciiString conditions;
			if (const Drawable *draw = o->getDrawable())
			{
				const ModelConditionFlags &f = draw->getModelConditionFlags();
				for (Int i = 0; i < f.size(); ++i)
					if (const char *name = f.getBitNameIfSet(i))
					{
						conditions.concat(name);
						conditions.concat(" ");
					}
			}
			// (S3-2 preparation, the S1 design: before the weapon state machine) the turret's heading in the world, the
			// victim's bearing, the frames until the weapon may fire again
			Real turretRot = 0, turretPitch = 0;
			const Bool hasTurret = ai && ai->getTurretRotAndPitch(TURRET_MAIN, &turretRot, &turretPitch);
			char aim[96] = "";
			if (hasTurret)
				snprintf(aim, sizeof(aim), ", turret %.1f", (o->getOrientation() + turretRot) * 180.0f / PI);
			if (victim)
				snprintf(aim + strlen(aim), sizeof(aim) - strlen(aim), ", victim at %.1f",
				         atan2f(victim->getPosition()->y - p->y, victim->getPosition()->x - p->x) * 180.0f / PI);
			if (weapon)
			{
				const Int wait = (Int)weapon->getPossibleNextShotFrame() - (Int)TheGameLogic->getFrame();
				snprintf(aim + strlen(aim), sizeof(aim) - strlen(aim), ", next shot %d", wait > 0 ? wait : 0);
			}
			say("watch %u (%u) %s %u: at %.1f %.1f %.1f (%.1f up) facing %.1f, AI state %d%s, goal %.1f %.1f, weapon %s status %d ammo %u, "
			    "victim %u%s, health %.0f%s, conditions %s", id, t, o->getTemplate()->getName().str(), (unsigned)o->getID(), p->x, p->y, p->z,
			    o->getHeightAboveTerrain(), o->getOrientation() * 180.0f / PI, ai ? (Int)ai->getMachineStateID() : -1,
			    ai && ai->isMoving() ? " moving" : "", goal ? goal->x : 0.0f, goal ? goal->y : 0.0f,
			    weapon ? weapon->getName().str() : "-", weapon ? (Int)weapon->getStatus() : -1, weapon ? weapon->getRemainingAmmo() : 0u,
			    victim ? (unsigned)victim->getID() : 0u, aim, body ? body->getHealth() : 0.0f, o->isDisabled() ? " disabled" : "",
			    conditions.str());
		}
}

void report()
{
	if (!s.loaded)
		return;
	std::string done, missed, unknown;
	for (const auto &kv : s.done)
		done += " " + kv.first + " " + std::to_string(kv.second);
	for (const auto &kv : s.missed)
		missed += " " + kv.first + " " + std::to_string(kv.second);
	for (const auto &kv : s.unknown)
		unknown += " " + std::to_string(kv.first);
	say("orders carried out:%s; left out:%s; %u of %u reached", done.c_str(), missed.empty() ? " none" : missed.c_str(),
	    (unsigned)s.next, (unsigned)s.orders.size());
	if (!unknown.empty())
		say("ids not found:%s", unknown.c_str());
	census(TheGameLogic ? TheGameLogic->getFrame() : 0);
}

} // namespace RA3OriginalReplay
