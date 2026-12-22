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

// RA3AIBase.cpp -- OpenCNC (R8.3): Red Alert 3's skirmish AI, its base: the opening, the buildings its build states
// ask for, where they go.
//
//   - The opening (SkirmishOpeningMove): its orders one after the other; an order waits for its time (since the AI
//     began), then builds (waits until something can build it, paid from all accounts) and puts money into an account
//     (from the slush fund). An order that cannot be carried out for a minute is passed over. After the last the
//     opening is done (OpeningMoveHeuristic).
//   - Then the build manager, every second: of the entries of the build states that are on, the ones for the base
//     (POWER, REFINERY, HARVESTER, FACTORY, TECH, UNIQUE, UPGRADE, UPGRADE_TECH) say how much they want their thing (0:
//     not now); the one that wants it most (times its state's score) is begun when something can build it and the
//     money is there. MinTime: not before; ForceTime: from then on whatever the heuristic says. The units' entries come
//     in R8.4.
//   - Where: a building built at a construction yard (Allies, Soviets; the crane too), once built, is put down on rings
//     round the base's middle, the first place the yard allows (its build radius, free ground) that keeps clear of the
//     other buildings (a gap: BaseCompactness) and of the doors of the yards and factories; starting towards the map's
//     middle. A refinery: by the nearest ore mine no one has a refinery at (RefineryPlacement*). A nanocore (and an
//     MCV, a Sputnik: what unpacks into a building) is told to unpack at such a place (where its building may stand);
//     told again when it stands idle, not unpacked.
//   - (R8.7) Its bases: its construction yards (the oldest the main base: its middle), its outposts, its cranes. The ore
//     mines near any of them (an expansion's too) are the refineries' (an oil derrick is a tech building, not one).
// ---------------------------------------------------------------------------

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameLogic/RA3AIPlayer.h"

#include "Common/BuildAssistant.h"
#include "Common/Energy.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/SpecialPower.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Upgrade.h"
#include "GameClient/ControlBar.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/ProductionUpdate.h"
#include "GameLogic/Module/RA3Construction.h"
#include "GameLogic/Module/RA3SpecialAbilityUpdate.h"
#include "GameLogic/RA3Orders.h"	// (the AI timing continuation, item 2b) its powers through the list
#include "Common/LogicSwitch.h"	// (e19_exp) GGC_LOGIC_ENV
#include "Common/OpenCNCRules.h"	// (e19_exp) rules 4
#include "GameLogic/Module/SpecialPowerModule.h"
#include "GameLogic/Module/SpecialPowerUpdateModule.h"
#include "GameLogic/Module/SupplyWarehouseDockUpdate.h"
#include "GameLogic/AIPathfind.h"	// (rules 4, BASE1-4) Pathfinder::ra3Rules4Game
#include "GameLogic/PartitionManager.h"	// (rules 4, R41B-11) a refinery place's footprint
#include "GameLogic/Module/RA3WeaponStatuses.h"	// (rules 4, E104 R42A-13) SKIRMISH_AI_DO_NOT_TAKE

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include "WWMath/DetMath.h"	// OpenCNC (M1): the logic's transcendental functions
#include "GameLogic/LogicRandomValue.h"	// (E149 12-05) spec F's draws

using RA3AI::reportFrames;
using RA3AI::say;

namespace
{

#define BUILD_FRAMES ((UnsignedInt)(LOGICFRAMES_PER_SECOND))			///< how often the build manager looks
#define ORDER_PATIENCE ((UnsignedInt)(LOGICFRAMES_PER_SECOND * 60))		///< an opening order waits this long at most
#define PLACE_PATIENCE ((UnsignedInt)(LOGICFRAMES_PER_SECOND * 20))		///< a built building that finds no place: cancelled
#define EGG_RETRY ((UnsignedInt)(LOGICFRAMES_PER_SECOND * 3))			///< a nanocore idle that long after its order: again

/// it has a button for the upgrade (its command set: Object::canProduceUpgrade, without one it would fail)
Bool canResearch(Object *o, const UpgradeTemplate *u)
{
	if (!o->getProductionUpdateInterface() || !TheControlBar || !TheControlBar->findCommandSet(o->getCommandSetString()))
		return FALSE;
	return o->canProduceUpgrade(u);
}

} // namespace

//-------------------------------------------------------------------------------------------------
// (shared with RA3AIUnits.cpp: RA3AIPlayer.h)
namespace RA3AI
{

const Unpacks &unpacksOf(const ThingTemplate *t)
{
	static std::map<const ThingTemplate *, Unpacks> cache;
	static UnsignedInt generation = ~0u;
	static const Unpacks none;
	if (generation != dataGeneration())
	{
		// (a new game: the templates may not be the same)
		cache.clear();
		generation = dataGeneration();
	}
	if (!t)
		return none;
	auto it = cache.find(t);
	if (it != cache.end())
		return it->second;
	Unpacks u;
	if (!t->isKindOf(KINDOF_STRUCTURE))
	{
		const ModuleInfo &mi = t->getBehaviorModuleInfo();
		for (Int i = 0; i < mi.getCount() && !u.building; ++i)
		{
			const RA3SpecialAbilityUpdateModuleData *d = dynamic_cast<const RA3SpecialAbilityUpdateModuleData *>(mi.getNthData(i));
			if (d && !d->m_replaceWith.empty() && d->m_specialPowerTemplate)
			{
				const ThingTemplate *b = TheThingFactory->findTemplate(d->m_replaceWith.front(), FALSE);
				if (b && b->isKindOf(KINDOF_STRUCTURE))
				{
					u.building = b;
					u.power = d->m_specialPowerTemplate;
				}
			}
		}
	}
	return cache[t] = u;
}

Real radiusOf(const ThingTemplate *t)
{
	const GeometryInfo &g = t->getTemplateGeometryInfo();
	return g.getMajorRadius() > g.getMinorRadius() ? g.getMajorRadius() : g.getMinorRadius();
}

Real radiusOf(const Object *o)
{
	return radiusOf(o->getTemplate());
}

Real distance2(const Coord3D &a, const Coord3D &b)
{
	const Real dx = a.x - b.x, dy = a.y - b.y;
	return dx * dx + dy * dy;
}

/// its command set has a button that makes it (a factory's unit, a construction yard's building or nanocore)
Bool hasButtonFor(const Object *o, const ThingTemplate *t)
{
	return hasButtonIn(commandSetOf(o), t);
}

const CommandSet *commandSetOf(const Object *o)
{
	return TheControlBar ? TheControlBar->findCommandSet(o->getCommandSetString()) : nullptr;
}

Bool hasButtonIn(const CommandSet *set, const ThingTemplate *t)
{
	if (!set)
		return FALSE;
	for (Int i = 0; i < MAX_COMMANDS_PER_SET; ++i)
	{
		const CommandButton *b = set->getCommandButton(i);
		if (b && (b->getCommandType() == GUI_COMMAND_UNIT_BUILD || b->getCommandType() == GUI_COMMAND_DOZER_CONSTRUCT) &&
		    b->getThingTemplate() && b->getThingTemplate()->isEquivalentTo(t))
			return TRUE;
	}
	return FALSE;
}

/// the things the base's buildings are of (a thing and the one it is the same as count as one)
Bool usingPower(const Object *o)
{
	for (BehaviorModule **m = o->getBehaviorModules(); *m; ++m)
		if (SpecialPowerUpdateInterface *sp = (*m)->getSpecialPowerUpdateInterface())
			if (sp->isActive())
				return TRUE;
	return FALSE;
}

Bool isOreNode(const Object *o)
{
	return o->isKindOf(KINDOF_SUPPLY_SOURCE) && !o->isKindOf(KINDOF_TECH_BUILDING);
}

Int oreLeft(const Object *node)
{
	// (the live module's trips; what a trip brings: its template's module data)
	const SupplyWarehouseDockUpdate *sw = nullptr;
	for (BehaviorModule **m = node->getBehaviorModules(); *m && !sw; ++m)
		sw = dynamic_cast<const SupplyWarehouseDockUpdate *>(*m);
	if (!sw)
		return 0x7FFFFFFF;
	const ModuleInfo &mi = node->getTemplate()->getBehaviorModuleInfo();
	for (Int i = 0; i < mi.getCount(); ++i)
		if (const SupplyWarehouseDockUpdateModuleData *d = dynamic_cast<const SupplyWarehouseDockUpdateModuleData *>(mi.getNthData(i)))
			return d->m_ra3DeliveryAmount > 0 ? sw->getBoxesStored() * d->m_ra3DeliveryAmount : 0x7FFFFFFF;
	return 0x7FFFFFFF;
}

Bool same(const ThingTemplate *a, const ThingTemplate *b)
{
	return a && b && (a == b || a->isEquivalentTo(b) || b->isEquivalentTo(a));
}

} // namespace RA3AI

using RA3AI::Unpacks;
using RA3AI::unpacksOf;
using RA3AI::usingPower;
using RA3AI::radiusOf;
using RA3AI::distance2;
using RA3AI::hasButtonFor;
using RA3AI::same;

//-------------------------------------------------------------------------------------------------
Real RA3AIPlayer::aiSeconds() const
{
	const UnsignedInt now = TheGameLogic->getFrame();
	return now > m_startFrame ? static_cast<Real>(now - m_startFrame) / LOGICFRAMES_PER_SECOND : 0.0f;
}

//-------------------------------------------------------------------------------------------------
Bool RA3AIPlayer::baseCenter( Coord3D &pos, const Object **yard ) const
{
	// (R8.7) the main base: its oldest construction yard (else its oldest base, else scripted base, else its oldest structure)
	const std::vector<Object *> &b = bases();
	if (!b.empty())
	{
		pos = *b.front()->getPosition();
		if (yard)
			*yard = RA3ConstructionQueue::of(b.front()) ? b.front() : nullptr;
		return TRUE;
	}
	if (yard)
		*yard = nullptr;
	if (RA3AI::campaignSkirmishAINew() && !m_scriptedBases.empty())
	{
		pos = m_scriptedBases.back();
		return TRUE;
	}
	const Object *first = nullptr;
	for (const Seen &s : m_seen)
		if (s.relation == 8 && s.obj->isKindOf(KINDOF_STRUCTURE) && (!first || s.obj->getID() < first->getID()))
			first = s.obj;
	if (first)
	{
		pos = *first->getPosition();
		return TRUE;
	}
	if (m_campaignMode && RA3AI::campaignSkirmishAINew() && !m_mine.empty())
	{
		pos = *m_mine.front()->getPosition();
		return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
const std::vector<Object *> &RA3AIPlayer::bases() const
{
	// (from what it saw last: m_seen)
	if (m_basesFrame == m_seenFrame)
		return m_bases;
	m_basesFrame = m_seenFrame;
	m_bases.clear();
	const ThingTemplate *yard = m_army ? unpacksOf(m_army->mcv).building : nullptr;
	const ThingTemplate *outpost = m_army ? unpacksOf(m_army->expander).building : nullptr;
	for (const Seen &s : m_seen)
	{
		Object *o = s.obj;
		if (s.relation != 8 || !o->isKindOf(KINDOF_STRUCTURE) || o->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))
			continue;
		if (RA3ConstructionQueue::of(o) || same(o->getTemplate(), yard) ||
		    (outpost && !outpost->isKindOf(KINDOF_CASH_GENERATOR) && same(o->getTemplate(), outpost)))
			m_bases.push_back(o);
	}
	std::sort(m_bases.begin(), m_bases.end(), [yard](const Object *a, const Object *b) {
		const Bool ya = same(a->getTemplate(), yard), yb = same(b->getTemplate(), yard);
		return ya != yb ? ya : a->getID() < b->getID();
	});
	return m_bases;
}

//-------------------------------------------------------------------------------------------------
void RA3AIPlayer::openNodes( std::vector<const Object *> &out, const Object *base, const Object *exceptEgg ) const
{
	out.clear();
	const Real radius = m_personality->view.real("ResourceNodeSearchRadius", 500.0f) + 500.0f;
	const std::vector<Object *> &all = bases();
	Coord3D from;
	if (base)
		from = *base->getPosition();
	else if (!baseCenter(from))
		return;
	for (const Object *n : m_nodes)
	{
		Bool close = FALSE;
		if (base || all.empty())
			close = distance2(*n->getPosition(), from) <= radius * radius;
		else
			for (size_t k = 0; k < all.size() && !close; ++k)
				close = distance2(*n->getPosition(), *all[k]->getPosition()) <= radius * radius;
		// (R8.9) not an empty one (it brings a little still: not worth a refinery)
		if (close && !nodeTaken(n, exceptEgg) && RA3AI::oreLeft(n) > 0)
			out.push_back(n);
	}
	std::sort(out.begin(), out.end(), [&from](const Object *a, const Object *b) {
		const Real da = distance2(*a->getPosition(), from), db = distance2(*b->getPosition(), from);
		return da != db ? da < db : a->getID() < b->getID();
	});
}

//-------------------------------------------------------------------------------------------------
Real RA3AIPlayer::affordable( Int account, Bool any ) const
{
	if (any)
	{
		Real sum = 0.0f;
		for (Int a = 0; a < RA3AI::ACCOUNT_COUNT; ++a)
			sum += m_account[a];
		return sum;
	}
	Real sum = m_account[RA3AI::ACCOUNT_SLUSH_FUND];
	if (account >= 0 && account < RA3AI::ACCOUNT_COUNT && account != RA3AI::ACCOUNT_SLUSH_FUND)
		sum += m_account[account];
	return sum;
}

//-------------------------------------------------------------------------------------------------
static void addOwed(Object *o, void *userData)
{
	ProductionUpdateInterface *pu = o->getProductionUpdateInterface();
	if (!pu)
		return;
	for (const ProductionEntry *e = pu->firstProduction(); e; e = pu->nextProduction(e))
		*static_cast<Int *>(userData) += e->getRA3Unpaid();
}

Real RA3AIPlayer::cash() const
{
	Int owed = 0;
	m_player->iterateObjects(addOwed, &owed);
	return static_cast<Real>(m_player->getMoney()->countMoney()) - static_cast<Real>(owed);
}

//-------------------------------------------------------------------------------------------------
void RA3AIPlayer::spend( Real cost, Int account, Bool any )
{
	// from its own account, then the slush fund, then (any) the others in their order
	auto take = [&](Int a)
	{
		const Real t = cost < m_account[a] ? cost : m_account[a];
		m_account[a] -= t;
		cost -= t;
	};
	if (account >= 0 && account < RA3AI::ACCOUNT_COUNT)
		take(account);
	if (cost > 0.0f)
		take(RA3AI::ACCOUNT_SLUSH_FUND);
	for (Int a = 0; any && cost > 0.0f && a < RA3AI::ACCOUNT_COUNT; ++a)
		take(a);
}

//-------------------------------------------------------------------------------------------------
Int RA3AIPlayer::countHave( const ThingTemplate *t ) const
{
	// (a nanocore: what it becomes counts too, and the other way round)
	const ThingTemplate *building = unpacksOf(t).building ? unpacksOf(t).building : t;
	Int n = 0;
	for (const Seen &s : m_seen)
	{
		if (s.relation != 8)
			continue;
		const ThingTemplate *ot = s.obj->getTemplate();
		if (same(ot, t) || same(ot, building) || same(unpacksOf(ot).building, building))
			++n;
		if (const RA3ConstructionQueue *cq = RA3ConstructionQueue::of(s.obj))
			for (Int q = 0; q < cq->queueCount(); ++q)
				if (same(cq->queueWhat(q), t) || same(cq->queueWhat(q), building))
					++n;
		for (Int k = 0; const ThingTemplate *w = RA3Orders::aiPendingThingAt(s.obj, k); ++k)	// (S-C2) waiting in the list: on the way
			if (same(w, t) || same(w, building))
				++n;
		if (ProductionUpdateInterface *pu = s.obj->getProductionUpdateInterface())
			if (!RA3ConstructionQueue::of(s.obj) || unpacksOf(t).building || !t->isKindOf(KINDOF_STRUCTURE))
				n += static_cast<Int>(pu->countUnitTypeInQueue(t));
	}
	return n;
}

//-------------------------------------------------------------------------------------------------
Bool RA3AIPlayer::startBuild( const ThingTemplate *t, Int account, Bool any )
{
	m_why.clear();
	if (!t)
		return FALSE;
	const Real cost = static_cast<Real>(t->calcCostToBuild(m_player));
	if (cost > affordable(account, any) + 0.5f || cost > cash())
	{
		m_why.format("costs %.0f, %.0f to spend", cost, affordable(account, any));
		return FALSE;
	}
	// (the report: why each one that could build it does not)
	auto note = [this](const Object *o, const char *why)
	{
		if (m_why.getLength() > 240)
			return;
		AsciiString line;
		line.format("%s%s: %s", m_why.isEmpty() ? "" : "; ", o->getTemplate()->getName().str(), why);
		m_why.concat(line);
	};
	// a building a construction yard (or crane) builds, then puts down: only there (its button, a DOZER_CONSTRUCT, is one
	// the yard's ProductionUpdate would take for a unit's)
	if (RA3Buildability::dataOf(t))
	{
		std::vector<const Object *> nodes;
		for (const Seen &s : m_seen)
		{
			if (s.relation != 8)
				continue;
			RA3ConstructionQueue *cq = RA3ConstructionQueue::of(s.obj);
			if (!cq || s.obj->isEffectivelyDead() || s.obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))
				continue;
			// (R8.7) a refinery: only with an ore mine near a base of its (an outpost's too: any yard puts it down
			// where the player may build)
			if (t->isKindOf(KINDOF_CASH_GENERATOR))
			{
				openNodes(nodes, nullptr, nullptr);
				if (nodes.empty())
				{
					note(s.obj, "no ore mine near");
					continue;
				}
			}
			if (const char *why = cq->whyNot(t))
			{
				note(s.obj, why);
				continue;
			}
			if (const char *why = RA3Orders::aiYardStart(s.obj, t))	// (S-C2) or kept in the list
			{
				note(s.obj, why);
				continue;
			}
			spend(cost, account, any);
			return TRUE;
		}
		if (m_why.isEmpty())
			m_why = "no construction yard";
		return FALSE;
	}
	// a unit (a nanocore too): a factory with its button, an idle one
	static const char *const CAN[] = {"ok", "no command or prerequisite", "no money", "factory disabled", "queue full",
	                                  "no parking place", "as many as allowed"};
	Object *best = nullptr;
	UnsignedInt bestQueue = 0;
	for (const Seen &s : m_seen)
	{
		if (s.relation != 8)
			continue;
		ProductionUpdateInterface *pu = s.obj->getProductionUpdateInterface();
		if (!pu || s.obj->isEffectivelyDead() || s.obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) || !hasButtonFor(s.obj, t))
			continue;
		const CanMakeType can = TheBuildAssistant->canMakeUnit(s.obj, t);
		if (can != CANMAKE_OK)
		{
			note(s.obj, static_cast<unsigned>(can) < 7 ? CAN[can] : "it cannot");
			continue;
		}
		const UnsignedInt queued = pu->getProductionCount() + (UnsignedInt)RA3Orders::aiPendingQueued(s.obj);	// (S-C2) and waiting
		if (!best || queued < bestQueue)
		{
			best = s.obj;
			bestQueue = queued;
		}
	}
	if (!best)
	{
		if (m_why.isEmpty())
			m_why = "nothing makes it";
		return FALSE;
	}
	if (bestQueue > 0)
	{
		note(best, "busy");
		return FALSE;
	}
	if (!RA3Orders::aiQueueUnit(best, t))	// (S-C2) or kept in the list
	{
		note(best, "would not queue it");
		return FALSE;
	}
	spend(cost, account, any);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3AIPlayer::startResearch( const UpgradeTemplate *u, Int account, Bool any )
{
	m_why.clear();
	if (!u)
		return FALSE;
	const Real cost = static_cast<Real>(u->calcCostToBuild(m_player));
	if (cost > affordable(account, any) + 0.5f || cost > cash())
	{
		m_why.format("costs %.0f, %.0f to spend", cost, affordable(account, any));
		return FALSE;
	}
	m_why = "nothing free researches it";
	for (const Seen &s : m_seen)
	{
		if (s.relation != 8)
			continue;
		Object *o = s.obj;
		ProductionUpdateInterface *pu = o->getProductionUpdateInterface();
		if (!pu || o->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) || !canResearch(o, u))
			continue;
		if (u->getUpgradeType() != UPGRADE_TYPE_PLAYER && o->hasUpgrade(u))
			continue;
		const RA3ConstructionQueue *cq = RA3ConstructionQueue::of(o);
		if ((cq && cq->mainBusy()) || pu->getProductionCount() > 0 || RA3Orders::aiPendingQueued(o) > 0)	// (S-C2) and waiting
			continue;
		if (!RA3Orders::aiQueueUpgrade(o, u))	// (S-C2) or kept in the list
			continue;
		spend(cost, account, any);
		return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
void RA3AIPlayer::updateOpening()
{
	const RA3AI::Opening &op = m_personality->openings[m_opening];
	const UnsignedInt now = TheGameLogic->getFrame();
	while (!m_openingDone && m_openingStep < static_cast<Int>(op.orders.size()))
	{
		const RA3AI::OpeningOrder &o = op.orders[m_openingStep];
		if (aiSeconds() < o.time)
			return;
		if (!m_openingWait)
			m_openingWait = now;
		Bool done = TRUE;
		if (o.upgrade)
		{
			done = startResearch(o.upgrade, RA3AI::ACCOUNT_SLUSH_FUND, TRUE);
			if (done && reportFrames())
				say("%s: opening: researches %s", TheNameKeyGenerator->keyToName(m_player->getPlayerNameKey()).str(),
				    o.buildName.str());
		}
		else if (!o.buildName.isEmpty())
		{
			if (!o.build)
				say("%s: opening %s: %s is not in the game", TheNameKeyGenerator->keyToName(m_player->getPlayerNameKey()).str(),
				    op.name, o.buildName.str());
			else
			{
				done = startBuild(o.build, RA3AI::ACCOUNT_SLUSH_FUND, TRUE);
				if (done && reportFrames())
					say("%s: opening: builds %s", TheNameKeyGenerator->keyToName(m_player->getPlayerNameKey()).str(),
					    o.buildName.str());
			}
		}
		if (!done)
		{
			if (now < m_openingWait + ORDER_PATIENCE)
				return;
			if (reportFrames())
				say("%s: opening %s: %s passed over (nothing could build it for a minute: %s)",
				    TheNameKeyGenerator->keyToName(m_player->getPlayerNameKey()).str(), op.name, o.buildName.str(), m_why.str());
		}
		if (o.deposit > 0 && o.account >= 0 && o.account < RA3AI::ACCOUNT_COUNT)
		{
			Real d = static_cast<Real>(o.deposit);
			if (d > m_account[RA3AI::ACCOUNT_SLUSH_FUND])
				d = m_account[RA3AI::ACCOUNT_SLUSH_FUND];
			m_account[RA3AI::ACCOUNT_SLUSH_FUND] -= d;
			m_account[o.account] += d;
		}
		++m_openingStep;
		m_openingWait = 0;
	}
	if (m_openingStep >= static_cast<Int>(op.orders.size()) && !m_openingDone)
	{
		m_openingDone = TRUE;
		if (reportFrames())
			say("%s: opening %s done", TheNameKeyGenerator->keyToName(m_player->getPlayerNameKey()).str(), op.name);
	}
}

//-------------------------------------------------------------------------------------------------
Real RA3AIPlayer::structureNeed( const RA3AI::BuildEntry &e, Real seconds )
{
	(void)seconds;
	if (m_campaignMode && RA3AI::campaignSkirmishAINew())
	{
		switch (e.heuristic)
		{
			case RA3AI::B_REFINERY:
			case RA3AI::B_HARVESTER:
				if (!m_mgrEnabled[MGR_ECONOMY_BUILDER])
					return 0.0f;
				break;
			case RA3AI::B_POWER:
			case RA3AI::B_FACTORY:
			case RA3AI::B_TECH:
			case RA3AI::B_UNIQUE:
				if (!m_mgrEnabled[MGR_BASE_BUILDER])
					return 0.0f;
				break;
			case RA3AI::B_UPGRADE:
				if (!m_mgrEnabled[MGR_UNIT_UPGRADER])
					return 0.0f;
				break;
			case RA3AI::B_UPGRADE_TECH:
				if (!m_mgrEnabled[MGR_SCIENCE_UPGRADER])
					return 0.0f;
				break;
			default:
				break;
		}
	}
	const ThingTemplate *t = e.build;
	switch (e.heuristic)
	{
		case RA3AI::B_POWER:
		{
			// short of power (the excess below DesiredExcessPowerBuffer), counting what is on its way (a power plant being
			// built, a nanocore for one; EnergyProduction: above 0 produces)
			const ThingTemplate *plant = unpacksOf(t).building ? unpacksOf(t).building : t;
			if (!plant || plant->getEnergyProduction() <= 0)
				return 0.0f;
			const Energy *en = m_player->getEnergy();
			const Int excess = en->getProduction() - en->getConsumption();
			const Int buffer = m_personality->view.integer("DesiredExcessPowerBuffer");
			if (excess >= buffer)
				return 0.0f;
			Int coming = 0;
			for (const Seen &s : m_seen)
			{
				if (s.relation != 8)
					continue;
				const ThingTemplate *b = unpacksOf(s.obj->getTemplate()).building;
				if (b && b->getEnergyProduction() > 0)
					coming += b->getEnergyProduction();
				if (s.obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) && s.obj->getTemplate()->getEnergyProduction() > 0)
					coming += s.obj->getTemplate()->getEnergyProduction();
				if (const RA3ConstructionQueue *cq = RA3ConstructionQueue::of(s.obj))
					for (Int q = 0; q < cq->queueCount(); ++q)
						if (cq->queueWhat(q) && cq->queueWhat(q)->getEnergyProduction() > 0)
							coming += cq->queueWhat(q)->getEnergyProduction();
				for (Int k = 0; const ThingTemplate *w = RA3Orders::aiPendingThingAt(s.obj, k); ++k)	// (S-C2) waiting in the list
					coming += w->getEnergyProduction() > 0 ? w->getEnergyProduction() : same(w, t) ? plant->getEnergyProduction() : 0;
				if (ProductionUpdateInterface *pu = s.obj->getProductionUpdateInterface())
					coming += static_cast<Int>(pu->countUnitTypeInQueue(t)) * plant->getEnergyProduction();
			}
			if (excess + coming >= buffer)
				return 0.0f;
			return 10.0f;
		}
		case RA3AI::B_REFINERY:
		{
			// an ore mine near a base of its (R8.7: an outpost's too) that no one has a refinery at
			if (!t)
				return 0.0f;
			std::vector<const Object *> nodes;
			openNodes(nodes, nullptr, nullptr);
			const Int open = static_cast<Int>(nodes.size());
			// (those being built or on their way)
			Int pending = 0;
			for (const Seen &s : m_seen)
			{
				if (s.relation != 8)
					continue;
				const ThingTemplate *b = unpacksOf(s.obj->getTemplate()).building;
				if (b && b->isKindOf(KINDOF_CASH_GENERATOR))
					++pending;
				if (const RA3ConstructionQueue *cq = RA3ConstructionQueue::of(s.obj))
					for (Int q = 0; q < cq->queueCount(); ++q)
						pending += cq->queueWhat(q) && cq->queueWhat(q)->isKindOf(KINDOF_CASH_GENERATOR) ? 1 : 0;
				for (Int k = 0; const ThingTemplate *w = RA3Orders::aiPendingThingAt(s.obj, k); ++k)	// (S-C2) waiting in the list
					pending += w->isKindOf(KINDOF_CASH_GENERATOR) || same(w, t) ? 1 : 0;
				if (ProductionUpdateInterface *pu = s.obj->getProductionUpdateInterface())
					pending += static_cast<Int>(pu->countUnitTypeInQueue(t));
			}
			return open > pending ? 8.0f : 0.0f;
		}
		case RA3AI::B_HARVESTER:
		{
			// one for each refinery (and MinHarvesters)
			Int refineries = 0, harvesters = 0;
			for (const Seen &s : m_seen)
			{
				if (s.relation != 8)
					continue;
				if (s.obj->isKindOf(KINDOF_CASH_GENERATOR) && !s.obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))
					++refineries;
				if (s.obj->isKindOf(KINDOF_HARVESTER))
					++harvesters;
			}
			const Int least = m_personality->view.integer("MinHarvesters");
			const Int want = refineries > least ? refineries : least;
			Int queued = 0;
			for (const Seen &s : m_seen)
				if (s.relation == 8)
					if (ProductionUpdateInterface *pu = s.obj->getProductionUpdateInterface())
						queued += static_cast<Int>(pu->countUnitTypeInQueue(t));
			return t && harvesters + queued < want ? 7.0f : 0.0f;
		}
		case RA3AI::B_FACTORY:
			return t && countHave(t) == 0 ? 6.0f : 0.0f;
		case RA3AI::B_TECH:
			return t && countHave(t) == 0 ? 4.0f : 0.0f;
		case RA3AI::B_UNIQUE:
			return t && countHave(t) == 0 ? 3.0f : 0.0f;
		case RA3AI::B_UPGRADE:
		case RA3AI::B_UPGRADE_TECH:
		{
			// not had, not being researched, something that can research it
			const UpgradeTemplate *u = e.upgrade;
			if (!u)
				return 0.0f;
			if (u->getUpgradeType() == UPGRADE_TYPE_PLAYER && m_player->hasUpgradeComplete(u))
				return 0.0f;
			Bool can = FALSE;
			for (const Seen &s : m_seen)
			{
				if (s.relation != 8 || !canResearch(s.obj, u))
					continue;
				ProductionUpdateInterface *pu = s.obj->getProductionUpdateInterface();
				if ((u->getUpgradeType() != UPGRADE_TYPE_PLAYER && s.obj->hasUpgrade(u)) || (pu && pu->isUpgradeInQueue(u)))
					return 0.0f;
				can = TRUE;
			}
			return can ? (e.heuristic == RA3AI::B_UPGRADE_TECH ? 3.0f : 2.0f) : 0.0f;
		}
		default:
			return 0.0f;
	}
}

//-------------------------------------------------------------------------------------------------
void RA3AIPlayer::updateBuilding()
{
	const UnsignedInt now = TheGameLogic->getFrame();
	if (now < m_nextBuild)
		return;
	m_nextBuild = nextTick(now, BUILD_FRAMES);	// (rules 4, e12_ai) staggered by the player: nextTick
	look();
	if (!m_openingDone)
	{
		if (m_campaignMode && RA3AI::campaignSkirmishAINew() && !m_mgrEnabled[MGR_OPENING_MOVER])
			m_openingDone = TRUE;
		else
		{
			updateOpening();
			return;
		}
	}
	// (Phase 2: 0x008A9210 / Action 460 SKIRMISH_AI_USE_REBUILD_SYSTEM) Rebuild lost pre-placed/scanned structures
	if (RA3AI::campaignSkirmishAINew() && m_useRebuildSystem && m_mgrEnabled[MGR_BASE_BUILDER])
	{
		const UnsignedInt rebuildDelay = 10 * LOGICFRAMES_PER_SECOND;
		for (RebuildSlot &slot : m_rebuildSlots)
		{
			if (!slot.tmpl)
				continue;
			if (slot.liveId != INVALID_ID)
			{
				const Object *live = TheGameLogic->findObjectByID(slot.liveId);
				if (!live || live->isEffectivelyDead() || live->getControllingPlayer() != m_player)
				{
					slot.liveId = INVALID_ID;
					slot.lostFrame = now ? now : 1u;
				}
			}
			if (slot.liveId != INVALID_ID || (slot.lostFrame > 0 && now < slot.lostFrame + rebuildDelay))
				continue;
			// Skip if already being rebuilt in a Construction Yard or nanocore
			Bool inProgress = FALSE;
			for (const Seen &s : m_seen)
			{
				if (s.relation != 8)
					continue;
				if (same(s.obj->getTemplate(), slot.tmpl) && distance2(*s.obj->getPosition(), slot.pos) <= 80.0f * 80.0f)
				{
					slot.liveId = s.obj->getID();
					slot.lostFrame = 0;
					inProgress = TRUE;
					break;
				}
				if (const RA3ConstructionQueue *cq = RA3ConstructionQueue::of(s.obj))
					for (Int q = 0; q < cq->queueCount(); ++q)
						if (same(cq->queueWhat(q), slot.tmpl))
							inProgress = TRUE;
				for (Int k = 0; const ThingTemplate *w = RA3Orders::aiPendingThingAt(s.obj, k); ++k)
					if (same(w, slot.tmpl))
						inProgress = TRUE;
			}
			if (inProgress)
				continue;
			if (startBuild(slot.tmpl, RA3AI::ACCOUNT_SLUSH_FUND, TRUE))
			{
				m_lastStructure = now;
				return;
			}
		}
	}
	// BuildDelay: between two buildings
	const Real seconds = aiSeconds();
	if (m_lastStructure && static_cast<Real>(now - m_lastStructure) / LOGICFRAMES_PER_SECOND < m_personality->buildDelay)
		return;
	const RA3AI::Personality &p = *m_personality;
	const RA3AI::BuildEntry *best = nullptr;
	Real bestScore = 0.0f;
	for (size_t i = 0; i < p.buildStates.size(); ++i)
	{
		if (!m_buildOn[i])
			continue;
		const Real stateScore = score(p.buildStates[i]->heuristics);
		if (stateScore <= 0.0f)
			continue;
		for (const RA3AI::BuildEntry &e : p.buildStates[i]->entries)
		{
			if (seconds < e.minTime)
				continue;
			// (R8.8) no income: only what it builds then (power, refineries, miners, the MCV)
			if ((m_emergency & EM_NO_INCOME) && (!e.build || !buildsWithoutIncome(e.build)))
				continue;
			Real need = structureNeed(e, seconds);
			// (ForceTime: from then on it is built if it is not there)
			if (need <= 0.0f && seconds >= e.forceTime && e.build && countHave(e.build) == 0)
				need = 1.0f;
			if (need * stateScore > bestScore)
			{
				best = &e;
				bestScore = need * stateScore;
			}
		}
	}
	if (!best)
	{
		m_reserve = 0.0f;
		return;
	}
	const Bool started = best->upgrade ? startResearch(best->upgrade, RA3AI::ACCOUNT_TECHNOLOGY, TRUE)
	                                   : startBuild(best->build, best->heuristic == RA3AI::B_HARVESTER ? RA3AI::ACCOUNT_INVESTMENT
	                                                                                                   : RA3AI::ACCOUNT_SLUSH_FUND, TRUE);
	// (R8.4) short of the money for it: saving for it, the unit builder leaves that much
	if (!started && m_why.startsWith("costs"))
		m_reserve = best->upgrade ? static_cast<Real>(best->upgrade->calcCostToBuild(m_player))
		                          : static_cast<Real>(best->build->calcCostToBuild(m_player));
	else
		m_reserve = 0.0f;
	if (started)
	{
		m_lastStructure = now;
		if (reportFrames())
			say("%s: builds %s (%s)", TheNameKeyGenerator->keyToName(m_player->getPlayerNameKey()).str(),
			    best->upgrade ? best->upgrade->getUpgradeName().str() : best->build->getName().str(),
			    RA3AI::buildHeuristicName(best->heuristic));
	}
}

//-------------------------------------------------------------------------------------------------
Bool RA3AIPlayer::placeAllowed( const ThingTemplate *t, const Object *builder, Bool atYard, const Coord3D &pos,
                                Real angle ) const
{
	if (atYard)
	{
		const RA3ConstructionQueue *cq = RA3ConstructionQueue::of(builder);
		return cq && cq->whyNotHere(t, pos, angle) == nullptr;
	}
	// (a nanocore unpacks where it stops, facing the way it came: its building turned any way must fit)
	(void)angle;
	Coord3D at = pos;
	at.z = TheTerrainLogic->getGroundHeight(at.x, at.y);
	for (Int k = 0; k < 4; ++k)
	{
		const LegalBuildCode code = TheBuildAssistant->isLocationLegalToBuild(&at, t, k * PI / 4,
			BuildAssistant::TERRAIN_RESTRICTIONS | BuildAssistant::NO_OBJECT_OVERLAP | BuildAssistant::IGNORE_BUILDER, builder, m_player);
		if (code != LBC_OK)
		{
			++m_placeCodes[static_cast<unsigned>(code) < 8 ? code : 7];
			return FALSE;
		}
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E82 11-29, BASE1-4 / R41B-10 / R41B-11; GGC_RA3_AI_REFINERY_SPOT_OLD; claude_docs/oredump_1129.md) the
	* original's refinery place (8C2370, E1: place37.c; 8A95E0, E1: ref41.c), for the three refineries' SkirmishAIInformation
	* (BaseBuildingLocation NEAR_RESOURCE_NODE, ORE). Over the ore mines (STAND-IN: openNodes' nearest five, in its order; the
	* original's key 8A9780 not read) a first pass: each mine's suggested place (a refinery with AssistedPlacementBehavior: the
	* mine's transform x its AssistedPlacementInfoBehavior's SuggestedOffset, 180 ahead of it), facing the mine (PlacementHint
	* FACING_TOWARDS), snapped (544E30 / 544E40; STAND-IN our centre snap, as the rings) and legal without nudges (8C2290). Then
	* the rings, k = 0 .. N - 1 (RefineryPlacementNumberOfIncreaseTicksBeforeGivingUp; the old way went to N), at the radius as
	* before (the mine's radius + the refinery's + RefineryPlacementStartDistanceDelta + k x RefineryPlacementIncreaseTickAmount),
	* at the mine's own facing -/+ i pi / 16 (i = 0 .. 3, each first -, then +: 7 angles, 0 tried twice), facing the nearest ore
	* mine from there (8A95E0, NEAR_RESOURCE_NODE; pi without one; its AdditionalRotation not imported: none in the data),
	* snapped as before. STAND-IN: every mine's first pass before any ring (the original puts a mine whose suggested place fails
	* back into its sorted tree for its second pass; where it sorts, E0); no nudges (8C2140, BaseBuildingMaxNudges). Its other
	* buildings (not refineries) keep off the refinery places (88BD30: ra3OnRefinerySpot). GGC_RA3_AI_REFINERY_SPOT_OLD=1, or not
	* rules 4: as before (16 directions round from the base's way, facing it, one ring more; nothing kept off the places) */
static Bool ra3RefinerySpotOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_AI_REFINERY_SPOT_OLD");
	return Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

Bool RA3AIPlayer::ra3SuggestedSpot( const ThingTemplate *t, const Object *node, Coord3D &at, Real &angle ) const
{
	const DockUpdateModuleData *nd = DockUpdate::ra3PlacementDataOf(node->getTemplate());
	const DockUpdateModuleData *rd = DockUpdate::ra3PlacementDataOf(t);
	if (!nd || !nd->m_ra3PlacementInfo || !rd || !rd->m_ra3AssistedPlacement)
		return FALSE;
	// the mine's transform x its SuggestedOffset
	const Vector3 in(nd->m_ra3PlacementOffset.x, nd->m_ra3PlacementOffset.y, nd->m_ra3PlacementOffset.z);
	Vector3 v;
	Matrix3D::Transform_Vector(*node->getTransformMatrix(), in, &v);
	at.set(v.X, v.Y, v.Z);
	// the template's angle (its PlacementViewAngle), facing the mine (FACING_TOWARDS, bit 1) or minus that (FACING_AWAY, bit 2: as
	// the original) when the place is not the mine's own
	angle = t->getPlacementViewAngle();
	const Coord3D &np = *node->getPosition();
	const Real dx = np.x - at.x, dy = np.y - at.y, dz = np.z - at.z;
	if (dx * dx + dy * dy + dz * dz > 0.0001f)
	{
		if (rd->m_ra3PlacementHintFlags & 2)
			angle = DETMATH_atan2f(dy, dx);
		else if (rd->m_ra3PlacementHintFlags & 4)
			angle = -DETMATH_atan2f(dy, dx);
	}
	return TRUE;
}

Bool RA3AIPlayer::ra3RefinerySpot( const ThingTemplate *t, const Object *builder, Bool atYard, const std::vector<const Object *> &nodes,
                                  Coord3D &pos, Real &angle, const Coord3D *avoid, Int pass )
{
	const RA3AI::Personality &p = *m_personality;
	const Real startDelta = p.view.real("RefineryPlacementStartDistanceDelta");
	const Real tick = p.view.real("RefineryPlacementIncreaseTickAmount", 60.0f);
	const Int ticks = p.view.integer("RefineryPlacementNumberOfIncreaseTicksBeforeGivingUp", 3);
	const Real mine = radiusOf(t);
	// a place tried: snapped from a yard (IDA round 12: the original's grid, 45 + 90 n degrees), on the ground, not where a
	// nanocore could not unpack, where it may stand
	auto take = [&](Coord3D c, Real turned, const Object *node, const char *how) -> Bool
	{
		if (atYard)
			RA3Buildability::snapToGrid(c, turned);
		c.z = TheTerrainLogic->getGroundHeight(c.x, c.y);
		if (avoid && distance2(c, *avoid) < mine * mine)
			return FALSE;
		if (!placeAllowed(t, builder, atYard, c, turned))
			return FALSE;
		pos = c;
		angle = turned;
		if (reportFrames())
			say("%s: a refinery place by ore mine %u (%s) at %.0f %.0f facing %.0f", TheNameKeyGenerator->keyToName(m_player->getPlayerNameKey()).str(),
			    (unsigned)node->getID(), how, pos.x, pos.y, angle * 180.0f / PI);
		return TRUE;
	};
	// the first pass: each mine's suggested place
	for (const Object *node : nodes)
	{
		// (rules 4, E104 R42A-13: ra3RefineryOrdered) only the rings
		if (pass == 2)
			break;
		Coord3D c;
		Real turned = 0.0f;
		if (ra3SuggestedSpot(t, node, c, turned) && take(c, turned, node, "its suggested place"))
			return TRUE;
	}
	// the second pass: the rings at each mine's facing
	for (const Object *node : nodes)
	{
		// (rules 4, E104 R42A-13: ra3RefineryOrdered) only the suggested place
		if (pass == 1)
			break;
		const Coord3D &np = *node->getPosition();
		const Real facing = node->getOrientation();
		for (Int k = 0; k < ticks; ++k)
		{
			const Real d = radiusOf(node) + mine + startDelta + k * tick;
			for (Int i = 0; i < 4; ++i)
				for (Int s = -1; s <= 1; s += 2)
				{
					const Real a = (Real)s * (PI / 16) * (Real)i + facing;
					Coord3D c = np;
					c.x += d * DETMATH_cosf(a);
					c.y += d * DETMATH_sinf(a);
					c.z = TheTerrainLogic->getGroundHeight(c.x, c.y);
					// facing the nearest ore mine from there (8A95E0; pi without one)
					Real turned = PI;
					const Object *best = nullptr;
					Real bestD = 0.0f;
					for (const Object *n : m_nodes)
					{
						const Real dn = distance2(*n->getPosition(), c);
						if (!best || dn < bestD)
						{
							best = n;
							bestD = dn;
						}
					}
					if (best)
					{
						const Real dx = best->getPosition()->x - c.x, dy = best->getPosition()->y - c.y, dz = best->getPosition()->z - c.z;
						if (dx * dx + dy * dy + dz * dz > 0.0001f)
							turned = DETMATH_atan2f(dy, dx);
					}
					if (take(c, turned, node, "a ring"))
						return TRUE;
				}
		}
	}
	return FALSE;
}

/** OpenCNC (rules 4, E104 11-30, R42A-13; GGC_RA3_AI_REFINERY_ORDER_OLD; claude_docs/undoref_1130.md; corrects OD-6 (1)(2) of
	* the refinery-spot package) the original's candidates (8C2370 -> 882550 over the AI's ore mines (+1796) with 8A9780, E1):
	* every ore mine of its (m_nodes; not the nearest five), less those with SKIRMISH_AI_DO_NOT_TAKE (194) and those with
	* anything within the request's +68 (R1, its name E0; STAND-IN: our nodeTaken (a refinery / a nanocore's place there) and
	* not empty (R8.9), as before); sorted (8915F0's compare, 89FED0's head, E1): within the base radius first
	* ([[player+0x8B0][0]+76]: the AI personality's +76 = ResourceNodeSearchRadius by the compiled layout, its +0xE4 =
	* SkirmishTimeTillGreeting the period 8CC130 reads, E2; the base: 893320 with the refinery's
	* ResourceNodeBaseClosenessTestSelectionCriteria (PREFER_CLOSEST, not CAPTURED): STAND-IN its nearest of bases()) ->
	* the first pass before the second -> none of its own list-42 objects within 200 (CB26EC = 40000.0, E2; STAND-IN its own
	* refineries) -> the nearer a base (distance squared; no base: last). Each time the head: its first pass (the suggested
	* place); failing, it goes back in for its second pass (8A0F30: b13 = 1), so a mine in the base radius rings before a mine
	* out of it is tried at all. Equal keys: the older mine first (E0). GGC_RA3_AI_REFINERY_ORDER_OLD=1: the refinery-spot
	* package's way (openNodes' nearest five, every first pass before any second) */
static Bool ra3RefineryOrderOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_AI_REFINERY_ORDER_OLD");
	return Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

Bool RA3AIPlayer::ra3RefineryOrdered( const ThingTemplate *t, const Object *builder, Bool atYard, Coord3D &pos, Real &angle,
                                     const Coord3D *avoid )
{
	const std::vector<Object *> &all = bases();
	const Real baseRadius = m_personality->view.real("ResourceNodeSearchRadius", 500.0f);
	struct Candidate
	{
		const Object *node;
		Bool inBase;    // b14
		Bool second;    // b13
		Bool nearOwn;   // b12
		Real d;         // to its nearest base, squared
	};
	std::vector<Candidate> list;
	for (const Object *n : m_nodes)
	{
		if (RA3WeaponStatuses::isOn(n, "SKIRMISH_AI_DO_NOT_TAKE"))
			continue;
		if (nodeTaken(n, atYard ? nullptr : builder) || RA3AI::oreLeft(n) <= 0)
			continue;
		Candidate c;
		c.node = n;
		c.second = FALSE;
		Real best = -1.0f;
		for (const Object *b : all)
		{
			const Real d = distance2(*b->getPosition(), *n->getPosition());
			if (best < 0.0f || d < best)
				best = d;
		}
		c.inBase = best >= 0.0f && best < baseRadius * baseRadius;
		c.d = best >= 0.0f ? best : 1.0e30f;
		c.nearOwn = FALSE;
		for (const Object *r : m_refineries)
			if (r->getControllingPlayer() == m_player && distance2(*r->getPosition(), *n->getPosition()) < 200.0f * 200.0f)
			{
				c.nearOwn = TRUE;
				break;
			}
		list.push_back(c);
	}
	auto first = [](const Candidate &a, const Candidate &b) -> Bool
	{
		if (a.inBase != b.inBase)
			return a.inBase;
		if (a.second != b.second)
			return !a.second;
		if (a.nearOwn != b.nearOwn)
			return !a.nearOwn;
		if (a.d != b.d)
			return a.d < b.d;
		return a.node->getID() < b.node->getID();
	};
	while (!list.empty())
	{
		size_t head = 0;
		for (size_t i = 1; i < list.size(); ++i)
			if (first(list[i], list[head]))
				head = i;
		Candidate c = list[head];
		list.erase(list.begin() + head);
		const std::vector<const Object *> one(1, c.node);
		if (ra3RefinerySpot(t, builder, atYard, one, pos, angle, avoid, c.second ? 2 : 1))
			return TRUE;
		if (!c.second)
		{
			c.second = TRUE;
			list.push_back(c);
		}
	}
	return FALSE;
}

const ThingTemplate *RA3AIPlayer::ra3RefinerySpots( std::vector<RefinerySpot> &out ) const
{
	out.clear();
	if (!ra3RefinerySpotOn())
		return nullptr;
	// a refinery of its own (STAND-IN for 8B71D0's table: filled with a refinery template when it is first used)
	const ThingTemplate *refinery = nullptr;
	for (const Object *r : m_refineries)
		if (r->getControllingPlayer() == m_player)
		{
			refinery = r->getTemplate();
			break;
		}
	if (!refinery)
		return nullptr;
	// (8B2330) every ore mine's suggested place for it, snapped (544E30 / 544E40: STAND-IN our centre snap), on the ground
	for (const Object *node : m_nodes)
	{
		RefinerySpot s;
		if (!ra3SuggestedSpot(refinery, node, s.at, s.angle))
			continue;
		RA3Buildability::snapToGrid(s.at, s.angle);
		s.at.z = TheTerrainLogic->getGroundHeight(s.at.x, s.at.y);
		out.push_back(s);
	}
	return out.empty() ? nullptr : refinery;
}

Bool RA3AIPlayer::ra3OnRefinerySpot( const ThingTemplate *refinery, const std::vector<RefinerySpot> &spots, const ThingTemplate *t,
                                    const Coord3D &at, Real angle ) const
{
	// (88BD30, E1) for each place: nearer than the two radii (the templates' +60: their bounding circles) and the two
	// footprints meet (9881D0; STAND-IN the partition manager's geometry test); or within R of the point (the refinery's radius
	// + 20) ahead of the place, towards its mine. R: 150 (300 under a condition read from the player's AI, [[[this+48]+144]+1512],
	// E0: STAND-IN always 150)
	const GeometryInfo &rg = refinery->getTemplateGeometryInfo();
	const GeometryInfo &tg = t->getTemplateGeometryInfo();
	const Real rr = rg.getBoundingCircleRadius();
	const Real touch = tg.getBoundingCircleRadius() + rr;
	for (const RefinerySpot &s : spots)
	{
		if (distance2(at, s.at) < touch * touch && ThePartitionManager->geomCollidesWithGeom(&s.at, rg, s.angle, &at, tg, angle))
			return TRUE;
		Coord3D ahead = s.at;
		ahead.x += DETMATH_cosf(s.angle) * (rr + 20.0f);
		ahead.y += DETMATH_sinf(s.angle) * (rr + 20.0f);
		if (distance2(at, ahead) < 150.0f * 150.0f)
			return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E149 12-05, the computer package: claude_docs/aipkg_1205.md, spec F / AP17 / R46A-19; the original's 8A5DB0 (the
	* DEPLOY record's vt+4, C65094), 883650, 838460: E1, the recovered pseudocode; the distances its power's MaxCastRange (+228) and
	* MinCastRange (+232): E2, the layout; GGC_RA3_AI_DEPLOY_SPOT_OLD) where the computer sends a DEPLOY power:
	*   0 NumTargets not 1: none (FALSE); no power: the unit's place;
	*   1 R: its team's place (team +1097 / +516: STAND-IN not made, E0 which of ours) else the end of its AI's path (+0x374 -> +0x150
	*     -> +20: STAND-IN the path's last node, E0 whether the original's is its head); none of them: 4;
	*   2 d = R - the unit (3D), L = |d|: Mn <= L <= Mx: R itself ("path"); else L > 1e-4: along d at (L <= Mx ? Mn : Mx) ("along");
	*   3 m = min(Mx, L), s = m x 0.16666667: down from m - s by s while not below Mn ("down"); then up from (L <= Mn ? Mn : L) + s by s
	*     while not above Mx, at most 6 ("up"); each along d (883650: the unit + d x (r / L), z the ground's);
	*   4 at most 5 tries: r = Random(Mn, max(min(Mx, 300), Mn)), a = Random(0, 2 pi) (the logic stream, two draws a try; lo >= hi:
	*     none, E131), the unit + (cos a, sin a) x r, z the ground's ("random"); none passes: the unit's place ("self").
	* A place passes (838460: the power module's vt+0x6C there) by the per-unit check, SpecialPowerModule::ra3TargetValid (STAND-IN, as
	* E132's AOE candidates); not finite (L 0): fails. Original bug: the down sweep never ends when s is 0 and Mn <= 0 (L 0); no DEPLOY
	* power of the data has Mn 0 (the Bullfrog's eject: 15); ours skips it then. Not used by our computer (the TACTIC manager's half,
	* when to deploy, E0): the scenario verb "aideploy" only */
//-------------------------------------------------------------------------------------------------
Bool RA3AI::deploySpotOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_AI_DEPLOY_SPOT_OLD");
	return Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

Bool RA3AI::deployPoint( Object *unit, const AbilityDef &a, Coord3D &out, const char **how )
{
	const char *said = "none";
	if (how != nullptr)
		*how = said;
	if (unit == nullptr || a.numTargets != 1)
		return FALSE;
	const Coord3D me = *unit->getPosition();
	auto give = [&](const Coord3D &p, const char *branch) -> Bool
	{
		out = p;
		if (how != nullptr)
			*how = branch;
		return TRUE;
	};
	if (a.power == nullptr)
		return give(me, "self");
	const Real mx = a.maxCastRange, mn = a.minCastRange;
	static const Bool tell = getenv("GGC_RA3_ORDERS_LOG") != nullptr && getenv("GGC_RA3_ORDERS_LOG")[0] == '1';    // (prints only)
	auto passes = [&](const Coord3D &p) -> Bool
	{
		if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z))
			return FALSE;
		const char *why = nullptr;
		const Bool ok = SpecialPowerModule::ra3TargetValid(unit, a.power, &p, nullptr, &why);
		if (tell && !ok)
			fprintf(stderr, "[aideploy] f%u %u %s: %.2f %.2f %.2f refused: %s\n", TheGameLogic->getFrame(), (UnsignedInt)unit->getID(),
					unit->getTemplate()->getName().str(), p.x, p.y, p.z, why != nullptr ? why : "?");
		return ok;
	};
	// 1 R: the end of its AI's path
	AIUpdateInterface *ai = unit->getAI();
	Path *path = ai != nullptr ? ai->getPath() : nullptr;
	PathNode *end = path != nullptr ? path->getLastNode() : nullptr;
	if (end != nullptr)
	{
		const Coord3D r = *end->getPosition();
		Coord3D d;
		d.x = r.x - me.x;
		d.y = r.y - me.y;
		d.z = r.z - me.z;
		const double ld = sqrt((double)d.x * d.x + (double)d.y * d.y + (double)d.z * d.z);
		const Real l = static_cast<Real>(ld);
		// 883650: the unit + d x (r / L), on the ground
		auto along = [&](Real dist, Coord3D &p) -> Bool
		{
			const Real f = dist / l;
			p.x = me.x + d.x * f;
			p.y = me.y + d.y * f;
			p.z = me.z + d.z * f;
			if (std::isfinite(p.x) && std::isfinite(p.y))
				p.z = TheTerrainLogic->getGroundHeight(p.x, p.y);
			return passes(p);
		};
		Coord3D p;
		// 2 in range: R itself; else along d at Mn (nearer) or Mx (farther)
		if ((double)mx < ld || l < mn)
		{
			if (l > 0.000099999997f && along(l <= mx ? mn : mx, p))
				return give(p, "along");
		}
		else if (passes(r))
			return give(r, "path");
		// 3 the sweeps down and up
		const Real m = mx > l ? l : mx;
		const Real s = m * 0.16666667f;
		Real down = m - s;
		while (s > 0.0f && down >= mn)
		{
			if (along(down, p))
				return give(p, "down");
			down = down - s;
		}
		Real up = (l <= mn ? mn : l) + s;
		for (Int k = 0; mx >= up && k < 6; ++k)
		{
			if (along(up, p))
				return give(p, "up");
			up = s + up;
		}
	}
	// 4 at most 5 random places round it (two draws each), then its own
	const Real cap = mx <= 300.0f ? mx : 300.0f;
	const Real hi = cap <= mn ? mn : cap;
	for (Int k = 0; k < 5; ++k)
	{
		const Real dist = GameLogicRandomValueReal(mn, hi);
		const Real angle = GameLogicRandomValueReal(0.0f, 6.2831855f);
		Coord3D p;
		p.x = DETMATH_cosf(angle) * dist + me.x;
		p.y = DETMATH_sinf(angle) * dist + me.y;
		p.z = TheTerrainLogic->getGroundHeight(p.x, p.y);
		if (passes(p))
			return give(p, "random");
	}
	return give(me, "self");
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E132 12-01, R43A-18 / LCM-3a: r43_result_A-cont 7-(d), E1: 8893F0; GGC_RA3_AI_UNPACK_SPOT_OLD) where and turned
	* how a unit unpacks into a building, as the original's computer chooses (its UNPACK record's vt+8):
	*   1 the angle: the unit's facing; the building an FS_FACTORY: towards the nearest within 9999 that the filters take (BEC210 +
	*     relationship mode 1; STAND-IN: its own structures, not walls nor under construction);
	*   2 snapped to 45 + 90 k degrees (544E30);
	*   3 the nearest within 400 (3D) that the filters take (BEE678 + BEC210 + mode 2; STAND-IN: likewise) P: the two places P + (P's
	*     radius (+288; STAND-IN: its geometry's bounding circle) + 15) x (cos, sin)(P's facing -+ pi/2) ([CB2614]: STAND-IN pi/2),
	*     each snapped to the grid (544E40: RA3Buildability::snapToGrid, its angle kept) and checked (83FA00; STAND-IN: the power
	*     store's canUseSpecialPower and the ability's canReplaceAt there, turned so);
	*   4 both pass: the nearer to the unit (3D; equal: the second); one: that; none, or no P: the unit's place;
	*   5 sent with that angle (501 + 512).
	* STAND-IN: the unit stands at the place our planner chose (pos in; the managers' half that brings it there: E0). FALSE, nothing
	* changed: GGC_RA3_AI_UNPACK_SPOT_OLD=1 or not rules 4 */
//-------------------------------------------------------------------------------------------------
Bool RA3AIPlayer::unpackSpot( Object *user, const SpecialPowerTemplate *power, const ThingTemplate *building, Coord3D &pos,
							  Real &angle )
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_AI_UNPACK_SPOT_OLD");
	if (!Pathfinder::ra3Rules4Game() || (v != nullptr && v[0] == '1') || user == nullptr || building == nullptr)
		return FALSE;
	look();
	const Coord3D from = pos;
	auto dist3 = [](const Coord3D &a, const Coord3D &b)
	{
		const Real dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
		return dx * dx + dy * dy + dz * dz;
	};
	// (the filters, STAND-IN) its own structures, not walls nor under construction
	auto takes = [user](const Object *o)
	{
		return o != user && o->isKindOf(KINDOF_STRUCTURE) && !o->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) &&
			   RA3WallPiece::of(o) == nullptr && !o->isEffectivelyDead();
	};
	// 1
	Real a = user->getOrientation();
	static const Int factoryBit = ThingTemplate::ra3KindOfBit("FS_FACTORY");
	const Bool factory = building->hasRA3KindOf() ? building->hasRA3KindOfBit(factoryBit) : building->isKindOf(KINDOF_FS_FACTORY);
	if (factory)
	{
		const Object *nearest = nullptr;
		Real nd = 0.0f;
		for (const Seen &s : m_seen)
			if (s.relation == 8 && takes(s.obj))
			{
				const Real d = dist3(*s.obj->getPosition(), from);
				if (d <= 9999.0f * 9999.0f && (nearest == nullptr || d < nd))
				{
					nearest = s.obj;
					nd = d;
				}
			}
		if (nearest != nullptr)
			a = DETMATH_atan2f(nearest->getPosition()->y - from.y, nearest->getPosition()->x - from.x);
	}
	// 2
	const Real quarter = PI / 2.0f;
	a = PI / 4.0f + quarter * floorf((a - PI / 4.0f) / quarter + 0.5f);
	// 3
	const Object *p = nullptr;
	Real pd = 0.0f;
	for (const Seen &s : m_seen)
		if (s.relation == 8 && takes(s.obj))
		{
			const Real d = dist3(*s.obj->getPosition(), from);
			if (d <= 400.0f * 400.0f && (p == nullptr || d < pd))
			{
				p = s.obj;
				pd = d;
			}
		}
	Coord3D chosen = from;
	if (p != nullptr)
	{
		const RA3SpecialAbilityUpdate *ability = RA3SpecialAbilityUpdate::replacingInto(user, building);
		const Real reach = p->getGeometryInfo().getBoundingCircleRadius() + 15.0f;
		Coord3D cand[2];
		Bool ok[2];
		for (Int k = 0; k < 2; ++k)
		{
			const Real side = p->getOrientation() + (k == 0 ? -quarter : quarter);
			cand[k] = *p->getPosition();
			cand[k].x += reach * DETMATH_cosf(side);
			cand[k].y += reach * DETMATH_sinf(side);
			Real snapped = a;
			RA3Buildability::snapToGrid(cand[k], snapped);
			cand[k].z = TheTerrainLogic->getGroundHeight(cand[k].x, cand[k].y);
			ok[k] = TheSpecialPowerStore->canUseSpecialPower(user, power) && ability != nullptr && ability->canReplaceAt(cand[k], a);
		}
		// 4
		if (ok[0] && ok[1])
			chosen = dist3(cand[0], from) < dist3(cand[1], from) ? cand[0] : cand[1];
		else if (ok[0] || ok[1])
			chosen = ok[0] ? cand[0] : cand[1];
	}
	if (reportFrames() && getenv("RA3_AI_POWERS") != nullptr)
		say("%s: %s unpacks at %.0f %.0f (planned %.0f %.0f; beside %s), turned %.0f", TheNameKeyGenerator->keyToName(m_player->getPlayerNameKey()).str(),
			user->getTemplate()->getName().str(), chosen.x, chosen.y, from.x, from.y,
			p != nullptr ? p->getTemplate()->getName().str() : "nothing", a * 180.0f / PI);
	pos = chosen;
	angle = a;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3AIPlayer::findPlace( const ThingTemplate *t, const Object *builder, Bool atYard, Coord3D &pos, Real &angle,
                             const Coord3D *avoid, const Coord3D *around )
{
	// (2026-11-02) nothing changes while it looks: the player's areas that take it gathered once (the same answers; a
	// search that finds nothing tries a few hundred places, and it is tried again and again)
	RA3Buildability::Search search;
	// (a refinery: by an ore mine, else not at all)
	if (t->isKindOf(KINDOF_CASH_GENERATOR))
		return findRefineryPlace(t, builder, atYard, pos, angle, avoid);
	Coord3D center;
	const Object *yard = nullptr;
	if (around)
		center = *around;
	else if (!baseCenter(center, &yard))
		return FALSE;
	angle = yard ? yard->getOrientation() : 0.0f;
	// keep clear of the other buildings (and the places nanocores were sent to) and of the doors of what makes things
	const Real gap = 20.0f + 60.0f * (1.0f - m_personality->view.real("BaseCompactness", 0.5f));
	struct Keep
	{
		Coord3D at;
		Real radius;
	};
	std::vector<Keep> keep;
	for (const Seen &s : m_seen)
	{
		if (!s.obj->isKindOf(KINDOF_STRUCTURE) || s.obj == builder)
			continue;
		const Real r = radiusOf(s.obj);
		keep.push_back({*s.obj->getPosition(), r + gap});
		if (s.relation == 8 && s.obj->getProductionUpdateInterface())
		{
			Coord3D door = *s.obj->getPosition();
			door.x += DETMATH_cosf(s.obj->getOrientation()) * (r + 80.0f);
			door.y += DETMATH_sinf(s.obj->getOrientation()) * (r + 80.0f);
			keep.push_back({door, 100.0f});
		}
	}
	for (const EggOrder &e : m_eggs)
	{
		const Object *egg = TheGameLogic->findObjectByID(e.egg);
		const ThingTemplate *b = egg ? unpacksOf(egg->getTemplate()).building : nullptr;
		if (b && egg != builder)
			keep.push_back({e.at, radiusOf(b) + gap});
	}
	if (avoid)
		keep.push_back({*avoid, gap});
	Region3D extent;
	TheTerrainLogic->getExtent(&extent);
	Real toMiddle = DETMATH_atan2f((extent.lo.y + extent.hi.y) * 0.5f - center.y, (extent.lo.x + extent.hi.x) * 0.5f - center.x);
	Real r0 = radiusOf(t) + (yard ? radiusOf(yard) : 0.0f) + gap;
	// (R8.4) a base defense: out from the buildings, towards the nearest enemy's
	if (isDefense(t))
	{
		Real best = -1.0f;
		for (const Seen &s : m_seen)
			if (s.relation == 2 && s.obj->isKindOf(KINDOF_STRUCTURE))
			{
				const Real d = distance2(*s.obj->getPosition(), center);
				if (best < 0.0f || d < best)
				{
					best = d;
					toMiddle = DETMATH_atan2f(s.obj->getPosition()->y - center.y, s.obj->getPosition()->x - center.x);
				}
			}
		r0 += 120.0f;
	}
	const Real mine = radiusOf(t);
	// OpenCNC (rules 4, E82 11-29, R41B-11: 88BD30) off the refinery places (ra3OnRefinerySpot); none under
	// GGC_RA3_AI_REFINERY_SPOT_OLD=1 (or not rules 4)
	std::vector<RefinerySpot> spots;
	const ThingTemplate *spotRefinery = ra3RefinerySpots(spots);
	for (Real r = r0; r <= r0 + 900.0f; r += 40.0f)
	{
		const Int steps = 24;
		for (Int i = 0; i < steps; ++i)
		{
			// (from the map's middle's way, both ways round)
			const Int k = (i + 1) / 2;
			const Real a = toMiddle + (i % 2 ? 1.0f : -1.0f) * (2.0f * PI * k) / steps;
			Coord3D c = center;
			c.x += r * DETMATH_cosf(a);
			c.y += r * DETMATH_sinf(a);
			if (c.x < extent.lo.x + mine || c.y < extent.lo.y + mine || c.x > extent.hi.x - mine || c.y > extent.hi.y - mine)
				continue;
			// (IDA round 12) put down from a yard: on the original's grid, turned to 45 + 90 n degrees
			Real turned = angle;
			if (atYard)
				RA3Buildability::snapToGrid(c, turned);
			c.z = TheTerrainLogic->getGroundHeight(c.x, c.y);
			Bool clear = TRUE;
			for (const Keep &kp : keep)
				if (distance2(kp.at, c) < (kp.radius + mine) * (kp.radius + mine))
				{
					clear = FALSE;
					break;
				}
			if (clear && spotRefinery && ra3OnRefinerySpot(spotRefinery, spots, t, c, turned))
				continue;
			if (!clear || !placeAllowed(t, builder, atYard, c, turned))
				continue;
			pos = c;
			angle = turned;
			return TRUE;
		}
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
const Object *RA3AIPlayer::nodeOf( const Object *refinery ) const
{
	// (as nodeTaken: the nearest ore mine, within reach)
	const RA3AI::Personality &p = *m_personality;
	const Real slack = std::max(p.view.real("RefineryPlacementStartDistanceDelta"), 0.0f) +
	                   p.view.integer("RefineryPlacementNumberOfIncreaseTicksBeforeGivingUp", 3) *
	                   p.view.real("RefineryPlacementIncreaseTickAmount", 60.0f) + 60.0f;
	const Object *best = nullptr;
	Real bestD = 0.0f;
	for (const Object *n : m_nodes)
	{
		const Real d = distance2(*refinery->getPosition(), *n->getPosition());
		if (!best || d < bestD)
		{
			best = n;
			bestD = d;
		}
	}
	if (!best)
		return nullptr;
	const Real reach = radiusOf(best) + radiusOf(refinery) + slack;
	return bestD <= reach * reach ? best : nullptr;
}

//-------------------------------------------------------------------------------------------------
Bool RA3AIPlayer::nodeTaken( const Object *node, const Object *exceptEgg ) const
{
	// a refinery (anyone's) whose nearest ore mine it is, as near as one is put for it (RefineryPlacement*); a nanocore
	// told to unpack one there
	const RA3AI::Personality &p = *m_personality;
	const Real startDelta = std::max(p.view.real("RefineryPlacementStartDistanceDelta"), 0.0f);
	const Real tick = p.view.real("RefineryPlacementIncreaseTickAmount", 60.0f);
	const Int ticks = p.view.integer("RefineryPlacementNumberOfIncreaseTicksBeforeGivingUp", 3);
	const Real slack = startDelta + ticks * tick + 60.0f;
	const Coord3D &at = *node->getPosition();
	for (const Object *r : m_refineries)
	{
		const Real reach = radiusOf(node) + radiusOf(r) + slack;
		const Real d = distance2(*r->getPosition(), at);
		if (d > reach * reach)
			continue;
		Bool nearest = TRUE;
		for (const Object *n : m_nodes)
			if (n != node && distance2(*r->getPosition(), *n->getPosition()) < d)
			{
				nearest = FALSE;
				break;
			}
		if (nearest)
			return TRUE;
	}
	for (const EggOrder &e : m_eggs)
	{
		const Object *egg = TheGameLogic->findObjectByID(e.egg);
		const ThingTemplate *b = egg && egg != exceptEgg ? unpacksOf(egg->getTemplate()).building : nullptr;
		if (!b || !b->isKindOf(KINDOF_CASH_GENERATOR))
			continue;
		const Real reach = radiusOf(node) + radiusOf(b) + slack;
		if (distance2(e.at, at) <= reach * reach)
			return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
/** (rules 4, e19_exp; the coordinator 11-14) the AI sent an unpacking unit (a Sputnik's outpost, an MCV's yard) to the
	* same place again every period although its unpack failed there each time (a Sputnik 248 times in an ai6v6 game: "no
	* room for SovietOutpost here", legal build code 1). The cause: ordered without an angle, the ability checks the building
	* where the unit stopped (replacePlace takes the ordered place only when an angle was given), and a unit stopping a few
	* cells off the AI's place met a cliff. What fixes the loop: the ability reports its own failure (lastFailedAt: no room
	* there, or it got no nearer) and the AI keeps that place off for 60 s. A place must also pass the ability's check at the
	* place (RA3SpecialAbilityUpdate::canReplaceAt: the same angle, place and options as canReplaceHere) besides the AI's own
	* test: a safeguard only; in ai2 / aiemergency / ai6v6 (e19d) it never kept off a place the AI's test passed. The AI's
	* test stays (the coordinator 11-14, e19c): with the ability's check alone the AI took a place the old test passed over (a
	* step nearer the mine), the game forked and ai2 / aiemergency lost their expansions (bombers, a long way round).
	* STAND-IN: the AI's test is our own; how the original's AI picks the place, whether it keeps failed places off and where
	* it checks an unpack ordered without an angle (the ordered place or where the unit stands) are not known (round 32, with
	* its scheduling and orders again). GGC_RA3_AI_EXPAND_PLACE_OLD=1, or not rules 4: as before */
//-------------------------------------------------------------------------------------------------
Bool RA3AIPlayer::expandPlaceNew()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_AI_EXPAND_PLACE_OLD");
	const Bool old = v != nullptr && v[0] == '1';
	const Bool rules4 = OpenCNCRules::has(OpenCNCRules::FEATURE_NEW_PHYSICS) || OpenCNCRules::has(OpenCNCRules::FEATURE_RA3_STATE_MACHINE);
	return !old && rules4;
}

Bool RA3AIPlayer::expandFailedNear( const Coord3D &c ) const
{
	const UnsignedInt now = TheGameLogic->getFrame();
	for (const ExpandFailed &f : m_expandFailed)
		if (now < f.until && distance2(f.pos, c) <= 40.0f * 40.0f)
			return TRUE;
	return FALSE;
}

Bool RA3AIPlayer::findExpansionPlace( const ThingTemplate *building, const Object *egg, const Object *node, Real reach,
                                      Coord3D &pos )
{
	Coord3D center;
	if (!building || !baseCenter(center))
		return FALSE;
	const Coord3D &np = *node->getPosition();
	// (from the side towards home, both ways round; nearer first)
	const Real toBase = DETMATH_atan2f(center.y - np.y, center.x - np.x);
	const Real first = radiusOf(node) + radiusOf(building) + 10.0f;
	const Real last = radiusOf(node) + radiusOf(building) + std::max(reach, 10.0f);
	// (rules 4, e19_exp) the unit's ability (its check at the place, its failures); a unit without that ability: as before
	const RA3SpecialAbilityUpdate *ability = expandPlaceNew() ? RA3SpecialAbilityUpdate::replacingInto(egg, building) : nullptr;
	const Bool expandNew = ability != nullptr;
	for (Real d = first; d <= last + 0.5f; d += 30.0f)
		for (Int i = 0; i < 16; ++i)
		{
			const Int j = (i + 1) / 2;
			const Real a = toBase + (i % 2 ? 1.0f : -1.0f) * (2.0f * PI * j) / 16;
			Coord3D c = np;
			c.x += d * DETMATH_cosf(a);
			c.y += d * DETMATH_sinf(a);
			c.z = TheTerrainLogic->getGroundHeight(c.x, c.y);
			// (rules 4: the AI's test, the ability's check at the place (a safeguard) and not a place kept off; see above)
			if (expandNew ? (placeAllowed(building, egg, FALSE, c, 0.0f) && !expandFailedNear(c) && ability->canReplaceAt(c, INVALID_ANGLE))
			              : placeAllowed(building, egg, FALSE, c, 0.0f))
			{
				pos = c;
				return TRUE;
			}
		}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3AIPlayer::findRefineryPlace( const ThingTemplate *t, const Object *builder, Bool atYard, Coord3D &pos, Real &angle,
                                     const Coord3D *avoid )
{
	// by the nearest ore mine no one has a refinery at (nor is sending a nanocore to)
	Coord3D center;
	if (!baseCenter(center))
		return FALSE;
	const RA3AI::Personality &p = *m_personality;
	const Real startDelta = p.view.real("RefineryPlacementStartDistanceDelta");
	const Real tick = p.view.real("RefineryPlacementIncreaseTickAmount", 60.0f);
	const Int ticks = p.view.integer("RefineryPlacementNumberOfIncreaseTicksBeforeGivingUp", 3);
	// (those near its bases, as the build manager looks for them: the nearest few)
	std::vector<const Object *> nodes;
	openNodes(nodes, nullptr, atYard ? nullptr : builder);
	if (nodes.size() > 5)
		nodes.resize(5);
	const Real mine = radiusOf(t);
	// OpenCNC (rules 4, E82 11-29, BASE1-4 / R41B-10) the original's way (ra3RefinerySpot); GGC_RA3_AI_REFINERY_SPOT_OLD=1 (or not
	// rules 4): the rings below, as before
	// OpenCNC (rules 4, E104 11-30, R42A-13) the original's candidates and order (ra3RefineryOrdered); with the refinery-spot
	// way only. GGC_RA3_AI_REFINERY_ORDER_OLD=1: the nearest five above, as the refinery-spot package
	if (ra3RefinerySpotOn() && ra3RefineryOrderOn())
		return ra3RefineryOrdered(t, builder, atYard, pos, angle, avoid);
	if (ra3RefinerySpotOn())
		return ra3RefinerySpot(t, builder, atYard, nodes, pos, angle, avoid);
	for (const Object *node : nodes)
	{
		const Coord3D &np = *node->getPosition();
		const Real toBase = DETMATH_atan2f(center.y - np.y, center.x - np.x);
		angle = toBase;
		for (Int k = 0; k <= ticks; ++k)
		{
			const Real d = radiusOf(node) + mine + startDelta + k * tick;
			for (Int i = 0; i < 16; ++i)
			{
				const Int j = (i + 1) / 2;
				const Real a = toBase + (i % 2 ? 1.0f : -1.0f) * (2.0f * PI * j) / 16;
				Coord3D c = np;
				c.x += d * DETMATH_cosf(a);
				c.y += d * DETMATH_sinf(a);
				// (IDA round 12) put down from a yard: on the original's grid, turned to 45 + 90 n degrees
				Real turned = toBase;
				if (atYard)
					RA3Buildability::snapToGrid(c, turned);
				c.z = TheTerrainLogic->getGroundHeight(c.x, c.y);
				if (avoid && distance2(c, *avoid) < mine * mine)
					continue;
				if (placeAllowed(t, builder, atYard, c, turned))
				{
					pos = c;
					angle = turned;
					return TRUE;
				}
			}
		}
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
void RA3AIPlayer::updatePlacement()
{
	const UnsignedInt now = TheGameLogic->getFrame();
	look();
	// buildings built at a yard: put down
	for (const Seen &s : m_seen)
	{
		if (s.relation != 8)
			continue;
		RA3ConstructionQueue *cq = RA3ConstructionQueue::of(s.obj);
		if (!cq)
			continue;
		for (Int q = 0; q < cq->queueCount(); ++q)
		{
			const ThingTemplate *what = cq->queueWhat(q);
			if (!what || cq->stateOf(what) != RA3ConstructionQueue::READY)
				continue;
			if (RA3Orders::aiPendingAt(s.obj, what) > 0)
				continue;	// (S-C2) put down or cancelled in the list already
			Coord3D pos;
			Real angle = 0.0f;
			Bool hasRebuildPlace = FALSE;
			if (RA3AI::campaignSkirmishAINew() && m_useRebuildSystem)
			{
				for (const RebuildSlot &slot : m_rebuildSlots)
					if (slot.liveId == INVALID_ID && same(slot.tmpl, what) &&
					    placeAllowed(what, s.obj, TRUE, slot.pos, slot.angle))
					{
						pos = slot.pos;
						angle = slot.angle;
						hasRebuildPlace = TRUE;
						break;
					}
			}
			// (S-C2) put down, or kept in the list
			if ((hasRebuildPlace || findPlace(what, s.obj, TRUE, pos, angle)) && RA3Orders::aiYardPlace(s.obj, what, pos, angle) == nullptr)
			{
				for (size_t w = 0; w < m_waiting.size(); ++w)
					if (m_waiting[w].what == what)
					{
						m_waiting.erase(m_waiting.begin() + w);
						break;
					}
				if (reportFrames())
					say("%s: puts down %s at %.0f %.0f", TheNameKeyGenerator->keyToName(m_player->getPlayerNameKey()).str(),
					    what->getName().str(), pos.x, pos.y);
				continue;
			}
			// (no place for a long time: given up, its money back)
			Bool known = FALSE;
			for (size_t w = 0; w < m_waiting.size(); ++w)
			{
				if (m_waiting[w].what != what)
					continue;
				known = TRUE;
				if (now > m_waiting[w].since + PLACE_PATIENCE)
				{
					RA3Orders::aiYardCancel(s.obj, what);	// (S-C2) or kept in the list
					m_waiting.erase(m_waiting.begin() + w);
					say("%s: no place for %s: cancelled", TheNameKeyGenerator->keyToName(m_player->getPlayerNameKey()).str(),
					    what->getName().str());
				}
				break;
			}
			if (!known)
			{
				m_waiting.push_back({what, now});
				if (reportFrames())
					say("%s: no place yet for %s", TheNameKeyGenerator->keyToName(m_player->getPlayerNameKey()).str(),
					    what->getName().str());
			}
		}
	}
	// nanocores (what unpacks into a building): told where
	for (size_t i = 0; i < m_eggs.size();)
	{
		const Object *egg = TheGameLogic->findObjectByID(m_eggs[i].egg);
		if (!egg || egg->isEffectivelyDead())
			m_eggs.erase(m_eggs.begin() + i);
		else
			++i;
	}
	for (const Seen &s : m_seen)
	{
		if (s.relation != 8)
			continue;
		Object *egg = s.obj;
		const Unpacks &u = unpacksOf(egg->getTemplate());
		// (an MCV, an expander (a Sputnik: an outpost) are told by the expansion and the emergency managers: R8.7, R8.8;
		// the Japanese expander is the refinery's nanocore, the base's refinery's too)
		if (!u.building || egg->isKindOf(KINDOF_STRUCTURE) || RA3ConstructionQueue::of(egg) ||
		    (m_army && (same(egg->getTemplate(), m_army->mcv) ||
		                (same(egg->getTemplate(), m_army->expander) && !u.building->isKindOf(KINDOF_CASH_GENERATOR)))))
			continue;
		// (R8.7) one an operation has (an expansion's): the operation says where
		if (inOperation(egg->getID()))
			continue;
		EggOrder *order = nullptr;
		for (EggOrder &e : m_eggs)
			if (e.egg == egg->getID())
				order = &e;
		AIUpdateInterface *ai = egg->getAI();
		if (order && (now < order->frame + EGG_RETRY || (ai && !ai->isIdle()) || usingPower(egg)))
			continue;
		SpecialPowerModuleInterface *spm = egg->getSpecialPowerModule(u.power);
		if (!spm || !spm->isReady())
			continue;
		Coord3D pos;
		Real angle = 0.0f;
		// (told before and idle, not unpacked: it could not there; somewhere else)
		for (Int c = 0; c < 8; ++c)
			m_placeCodes[c] = 0;
		if (!findPlace(u.building, egg, FALSE, pos, angle, order ? &order->at : nullptr))
		{
			if (reportFrames() && now % 300 < 10)
				say("%s: no place for %s (terrain %d, not flat %d, objects %d, shroud %d, supplies %d, other %d)",
				    TheNameKeyGenerator->keyToName(m_player->getPlayerNameKey()).str(), u.building->getName().str(),
				    m_placeCodes[LBC_RESTRICTED_TERRAIN], m_placeCodes[LBC_NOT_FLAT_ENOUGH], m_placeCodes[LBC_OBJECTS_IN_THE_WAY],
				    m_placeCodes[LBC_SHROUD], m_placeCodes[LBC_TOO_CLOSE_TO_SUPPLIES],
				    m_placeCodes[LBC_NO_CLEAR_PATH] + m_placeCodes[LBC_GENERIC_FAILURE]);
			continue;
		}
		// OpenCNC (rules 4, E132 12-01, R43A-18; GGC_RA3_AI_UNPACK_SPOT_OLD) where and turned how as the original's 8893F0
		Real unpackAngle = INVALID_ANGLE;
		unpackSpot(egg, u.power, u.building, pos, unpackAngle);
		RA3Orders::aiPlayerPowerAtLocation(egg, spm, &pos, unpackAngle, 0);
		if (order)
		{
			order->at = pos;
			order->frame = now;
		}
		else
			m_eggs.push_back({egg->getID(), pos, now});
		if (reportFrames())
			say("%s: %s to unpack at %.0f %.0f", TheNameKeyGenerator->keyToName(m_player->getPlayerNameKey()).str(),
			    egg->getTemplate()->getName().str(), pos.x, pos.y);
	}
}
