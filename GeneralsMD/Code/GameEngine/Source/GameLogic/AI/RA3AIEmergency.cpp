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

// RA3AIEmergency.cpp -- CustomSageEngine (R8.8): Red Alert 3's skirmish AI, its emergency manager (AIEmergencyManager) and its
// MCVs. Once the opening is done, every second (our own rules, from the data's parameters; not in its red alert):
//   - Its MCVs (what unpacks into a construction yard): one that no operation has taken for MCV_WAIT (the RetreatMCVToLand,
//     RetreatMCVToWater states send one to a safe ore mine to unpack by) unpacks by its base when no enemy that can attack
//     is within SAFE_RADIUS of it, else by the safest building of its or its allies' (else where it is).
//   - No construction yard (EmergencyManagerHandleNoConyardAtDifficulty), and no MCV: it makes one (at a factory that
//     can: the war factory's, the naval yard's "..._Naval"); till then it saves for it (the unit builder makes nothing).
//   - The construction yard in danger and Under attack: packYardInDanger, callOffUnderAttack (each frame). CSE_RA3_AI_EMERGENCY_OLD=1, as follows:
//   - The construction yard in danger (EmergencyManagerHandleConyardInDangerAtDifficulty): under attack within
//     ConyardInDangerEmergencyUnderAttackTime and below ConyardInDangerEmergencyHealthPercent of its health, or an enemy
//     engineer that could capture it within ConyardInDangerEmergencyEngineerDistance: it is packed up (its MCV then goes
//     where the states above send it); not again within PACK_AGAIN.
//   - No income (EmergencyManagerHandleNoIncomeAtDifficulty): no refinery (while there is an ore mine near a base of its
//     that no one has one at), or no miner: it builds only what Red Alert 3 marks SKIRMISH_AI_CAN_BUILD_DURING_EMERGENCY_
//     NO_INCOME (power plants, refineries and their nanocores, miners, the MCV: buildsWithoutIncome), the unit builder
//     nothing; a refinery is begun (PrimaryResourceThingToBuild), a miner made.
//   - Under attack (EmergencyManagerHandleUnderAttackAtDifficulty): a building of its hit within
//     BaseBuilderKeepUnderAttackFlagOnTime with an enemy that can attack near it: its idle units within
//     ReactiveDefenseRadius of it (not in an operation, not miners, MCVs, nanocores) go there (every DEFEND_FRAMES).
//   EmergencyManagerHandleNoPowerAtDifficulty is set for none of the game's personalities: not done.
//   And (RepairBuildingsAtDifficulty) its buildings below REPAIR_BELOW of their health are repaired (their repair switch),
//   not while it has no income.
//   (R8.9: CleanupRefineries) Its refineries at empty ore mines are sold (every CLEANUP_FRAMES); no refinery is built at
//   one (RA3AIBase.cpp: openNodes), no expansion goes to one with less than ResourceNodeValueRemainingForExpansion left.
// ---------------------------------------------------------------------------

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine


#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3AIPlayer.h"
#include "GameLogic/RA3AIBuild.h"

#include "Common/BuildAssistant.h"
#include "Common/Money.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/RA3Player.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/RA3OpenContain.h"
#include "GameLogic/Module/ProductionUpdate.h"
#include "GameLogic/Module/RA3ConstructionQueue.h"
#include "GameLogic/Module/RA3StructureSellUpdate.h"
#include "GameLogic/Module/RA3RepairUpdate.h"
#include "GameLogic/Module/RA3WallPiece.h"
#include "GameLogic/Module/RA3ProductionUpdate.h"
#include "Common/LogicSwitch.h"
#include "Common/RA3GlobalSettings1C.h"
#include "Common/SageGame.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/Module/RA3SpecialAbilityUpdate.h"
#include "GameLogic/Module/RA3SpecialPowerModule.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <map>
#include "GameLogic/RA3Orders.h"	// (S2) commands to units go through here
#include "GameLogic/RA3Object/RA3ObjectExtension.h"

using RA3AI::reportFrames;
using RA3AI::say;
using RA3AI::distance2;
using RA3AI::worthOf;
using RA3AI::unpacksOf;
using RA3AI::packsOf;
using RA3AI::same;
using RA3AI::usingPower;

namespace
{

#define EMERGENCY_FRAMES ((UnsignedInt)(LOGICFRAMES_PER_SECOND))		///< how often the emergencies are looked at
#define MCV_WAIT ((UnsignedInt)(LOGICFRAMES_PER_SECOND * 5))			///< an MCV no operation has taken this long: unpacked
#define MCV_RETRY ((UnsignedInt)(LOGICFRAMES_PER_SECOND * 5))			///< one told before and idle that long after: again
#define PACK_AGAIN ((UnsignedInt)(LOGICFRAMES_PER_SECOND * 120))		///< a construction yard is packed up at most this often
#define DEFEND_FRAMES ((UnsignedInt)(LOGICFRAMES_PER_SECOND * 5))		///< idle units are sent to a building under attack this often
const Real SAFE_RADIUS = 800.0f;		///< an MCV unpacks where no enemy that can attack is this near
const Real ATTACKER_RADIUS = 500.0f;	///< a building under attack: an enemy that can attack this near it
const Real REPAIR_BELOW = 0.9f;			///< a building of its below this much of its health is repaired
#define CLEANUP_FRAMES ((UnsignedInt)(LOGICFRAMES_PER_SECOND * 10))	///< (R8.9) how often its refineries at empty ore mines are looked for

const char *nameOf(const Player *p)
{
	return TheNameKeyGenerator->keyToName(p->getPlayerNameKey()).str();
}

Bool hitWithin(const Object *o, Real seconds)
{
	const BodyModuleInterface *body = o->getBodyModule();
	const UnsignedInt *last = body ? body->getLastDamageTimestamp() : nullptr;
	const UnsignedInt now = TheGameLogic->getFrame();
	const char *old = CSE_LOGIC_ENV("CSE_RA3_AI_HIT_WITHIN_OLD");
	if (Sage::isRedAlert3Family() && !(old != nullptr && old[0] == '1'))
		return last && *last != 0xffffffffu && now <= *last + static_cast<UnsignedInt>(seconds * LOGICFRAMES_PER_SECOND);	// (7188A0, E1)
	return last && *last > 0 && now <= *last + static_cast<UnsignedInt>(seconds * LOGICFRAMES_PER_SECOND);
}

Real healthOf(const Object *o)
{
	const BodyModuleInterface *body = o->getBodyModule();
	return body && body->getMaxHealth() > 0.0f ? body->getHealth() / body->getMaxHealth() : 1.0f;
}

/// an engineer that could capture that building (RA3EngineerContain)
Bool capturesIt(const Object *unit, const Object *target)
{
	const ContainModuleInterface *c = target ? target->getContainFor(unit, TRUE) : nullptr;
	return c && RA3OpenContain::isEngineerContain(c) && c->isValidContainerFor(unit, TRUE);
}

} // namespace

namespace RA3AI
{

const Unpacks &packsOf(const ThingTemplate *t)
{
	static std::map<const ThingTemplate *, Unpacks> cache;
	static UnsignedInt generation = ~0u;
	static const Unpacks none;
	if (generation != dataGeneration())
	{
		cache.clear();
		generation = dataGeneration();
	}
	if (!t)
		return none;
	auto it = cache.find(t);
	if (it != cache.end())
		return it->second;
	// (a building whose RA3SpecialAbilityUpdate replaces it with a unit: a construction yard packing up)
	Unpacks u;
	if (t->isKindOf(KINDOF_STRUCTURE))
	{
		const ModuleInfo &mi = t->getBehaviorModuleInfo();
		for (Int i = 0; i < mi.getCount() && !u.building; ++i)
		{
			const RA3SpecialAbilityUpdateModuleData *d = dynamic_cast<const RA3SpecialAbilityUpdateModuleData *>(mi.getNthData(i));
			if (d && !d->m_replaceWith.empty() && d->m_specialPowerTemplate)
			{
				const ThingTemplate *b = TheThingFactory->findTemplate(d->m_replaceWith.front(), FALSE);
				if (b && !b->isKindOf(KINDOF_STRUCTURE))
				{
					u.building = b;
					u.power = d->m_specialPowerTemplate;
				}
			}
		}
	}
	return cache[t] = u;
}

} // namespace RA3AI

//-------------------------------------------------------------------------------------------------
Bool RA3AIPlayer::isYard( const Object *o ) const
{
	if (!o->isKindOf(KINDOF_STRUCTURE))
		return FALSE;
	const ThingTemplate *yard = m_army ? unpacksOf(m_army->mcv).building : nullptr;
	return yard ? same(o->getTemplate(), yard) : (RA3ConstructionQueue::of(o) && packsOf(o->getTemplate()).building);
}

//-------------------------------------------------------------------------------------------------
Bool RA3AIPlayer::buildsWithoutIncome( const ThingTemplate *t ) const
{
	if (!t || !m_army)
		return FALSE;
	const ThingTemplate *made[] = {m_army->energyProducer, m_army->primaryCollector, m_army->primaryThingToBuild, m_army->gatherer,
	                               m_army->mcv};
	for (const ThingTemplate *m : made)
		if (m && same(t, m))
			return TRUE;
	// (a nanocore of one of those; an MCV, the naval one too)
	const ThingTemplate *b = unpacksOf(t).building;
	if (b)
		for (const ThingTemplate *m : made)
			if (m && same(b, m))
				return TRUE;
	const ThingTemplate *yard = unpacksOf(m_army->mcv).building;
	return b && yard && same(b, yard);
}

//-------------------------------------------------------------------------------------------------
void RA3AIPlayer::deployMCV( Object *mcv )
{
	AIUpdateInterface *ai = mcv->getAI();
	if (!ai || mcv->isDisabled() || usingPower(mcv) || mcv->getContainedBy())
		return;
	const RA3AI::Unpacks &u = unpacksOf(mcv->getTemplate());
	RA3SpecialPowerModule *spm = u.building ? RA3ObjectExtension::specialPowerModule(mcv, u.power) : nullptr;
	if (!spm || !spm->isReady())
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	EggOrder *order = nullptr;
	for (EggOrder &e : m_eggs)
		if (e.egg == mcv->getID())
			order = &e;
	if (order && (now < order->frame + MCV_RETRY || !ai->isIdle()))
		return;
	// where: by its base when no enemy that can attack is near it; else by its or its allies' safest building (the nearest
	// of those as safe); else where it is
	auto danger = [&](const Coord3D &c)
	{
		Real w = 0.0f;
		for (const Seen *t : m_threats)
			if (distance2(*t->obj->getPosition(), c) <= SAFE_RADIUS * SAFE_RADIUS)
				w += worthOf(t->obj);
		return w;
	};
	Coord3D center = *mcv->getPosition();
	Coord3D home;
	if (baseCenter(home) && danger(home) <= 0.0f)
		center = home;
	else if (danger(center) > 0.0f)
	{
		Real best = -1.0f, bestD = 0.0f;
		for (const Seen &s : m_seen)
		{
			if ((s.relation != 8 && s.relation != 1) || !s.obj->isKindOf(KINDOF_STRUCTURE) || RA3WallPiece::of(s.obj))
				continue;
			const Real w = danger(*s.obj->getPosition());
			const Real d = distance2(*s.obj->getPosition(), *mcv->getPosition());
			if (best < 0.0f || w < best || (w == best && d < bestD))
			{
				best = w;
				bestD = d;
				center = *s.obj->getPosition();
			}
		}
	}
	Coord3D pos;
	Real angle = 0.0f;
	for (Int c = 0; c < 8; ++c)
		m_placeCodes[c] = 0;
	if (!findPlace(u.building, mcv, FALSE, pos, angle, order ? &order->at : nullptr, &center))
	{
		if (reportFrames() && now % 300 < 30)
			say("%s: no place for %s near %.0f %.0f", nameOf(m_player), u.building->getName().str(), center.x, center.y);
		return;
	}
	// CustomSageEngine (rules 4, E132 12-01, R43A-18; CSE_RA3_AI_UNPACK_SPOT_OLD) where and turned how as the original's 8893F0
	Real unpackAngle = INVALID_ANGLE;
	unpackSpot(mcv, u.power, u.building, pos, unpackAngle);
	RA3Orders::aiPlayerPowerAtLocation(mcv, spm, &pos, unpackAngle, 0);
	if (order)
	{
		order->at = pos;
		order->frame = now;
	}
	else
		m_eggs.push_back({mcv->getID(), pos, now});
	if (reportFrames())
		say("%s: %s to unpack at %.0f %.0f", nameOf(m_player), mcv->getTemplate()->getName().str(), pos.x, pos.y);
}

/// CSE_RA3_AI_EMERGENCY_OLD=1, and the other games: a yard hit in the last ten seconds and hurt is packed up, once in two minutes; idle units go to a
/// building under attack
static Bool emergenciesAsOriginal()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_AI_EMERGENCY_OLD");
	return Sage::isRedAlert3Family() && RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

/** (8B11E0, E1) a construction yard that can pack up does when an enemy engineer is within ConyardInDangerEmergencyEngineerDistance, or when the yards
	* have been attacked for longer than ConyardInDangerEmergencyUnderAttackTime (a hit every three seconds; the vacuum imploder's pull is none) and
	* it is below ConyardInDangerEmergencyHealthPercent. m_packedFrame (+36): since when they are attacked, 0: they are not */
void RA3AIPlayer::packYardInDanger()
{
	static const Int engineer = RA3GameObjectTemplate::kindOfBit("ENGINEER");
	static const NameKeyType pull = NAMEKEY("GatherEjectUpdate");
	const RA3AI::Personality &p = *m_personality;
	const UnsignedInt now = TheGameLogic->getFrame();
	const Real near_ = p.view.real("ConyardInDangerEmergencyEngineerDistance", 200.0f);
	Bool attacked = FALSE;
	for (const ObjectID id : RA3GlobalSettings1C::playerObjectSet(m_player->getPlayerIndex(), RA3GlobalSettings1C::SET_CONYARDS))
	{
		Object *yard = TheGameLogic->findObjectByID(id);
		const RA3AI::Unpacks &pk = packsOf(yard ? yard->getTemplate() : nullptr);
		RA3SpecialPowerModule *spm = pk.building ? RA3ObjectExtension::specialPowerModule(yard, pk.power) : nullptr;
		if (!spm || !spm->isReady() || usingPower(yard) || yard->isDisabled())
			continue;
		Bool danger = FALSE;
		for (const Seen *f : m_foes)
		{
			const Real reach = near_ + f->obj->getGeometryInfo().getBoundingCircleRadius();
			danger = danger || (RA3GameObjectTemplate::of(f->obj->getTemplate()).hasKindOfBit(engineer) && !f->obj->isEffectivelyDead() && RA3AI::isAbout(f->obj) &&
				!f->obj->isOffMap() && distance2(*f->obj->getPosition(), *yard->getPosition()) <= reach * reach);
		}
		if (!danger && hitWithin(yard, 3.0f))
		{
			const Object *by = TheGameLogic->findObjectByID(yard->getBodyModule()->getLastDamageInfo()->in.m_sourceID);
			if (by == nullptr || by->findUpdateModule(pull) == nullptr)
			{
				attacked = TRUE;
				if (m_packedFrame == 0)
					m_packedFrame = now;
				danger = p.view.real("ConyardInDangerEmergencyHealthPercent", 0.5f) > healthOf(yard) &&
					now > m_packedFrame + static_cast<UnsignedInt>(p.view.real("ConyardInDangerEmergencyUnderAttackTime", 10.0f) * LOGICFRAMES_PER_SECOND);
			}
		}
		if (!danger)
			continue;
		RA3Orders::aiPlayerPower(yard, spm, 0);
		if (m_build)
			m_build->abortOpening();	// (8A5470)
		if (reportFrames())
			say("%s: its construction yard in danger: packs it up", nameOf(m_player));
		return;
	}
	if (!attacked)
		m_packedFrame = 0;
}

/** (8C1BC0, 885B10, E1) while the first of its buildings, or of its harvesters, that was hit in the last four seconds was hit by one who is there: the upgrades it researches are called off, and what
	* its yards build but for base defenses, power plants, factories and, while it has no income, refineries. Its units are given no order for it */
void RA3AIPlayer::callOffUnderAttack()
{
	using namespace RA3GlobalSettings1C;
	static const Int kept[] = {RA3GameObjectTemplate::kindOfBit("FS_BASE_DEFENSE"), RA3GameObjectTemplate::kindOfBit("FS_POWER"),
		RA3GameObjectTemplate::kindOfBit("FS_FACTORY")};
	static const Int refinery = RA3GameObjectTemplate::kindOfBit("REFINERY");
	const Int me = m_player->getPlayerIndex();
	Bool attacked = FALSE;
	for (const Int set : {SET_FACTION_STRUCTURES, SET_HARVESTERS})
		for (const ObjectID id : playerObjectSet(me, set))
		{
			const Object *o = TheGameLogic->findObjectByID(id);
			if (o == nullptr || !hitWithin(o, 4.0f))
				continue;
			const DamageInfo *by = o->getBodyModule()->getLastDamageInfo();
			attacked = attacked || (by != nullptr && TheGameLogic->findObjectByID(by->in.m_sourceID) != nullptr);
			break;
		}
	if (!attacked)
		return;
	for (const ObjectID id : playerObjectSet(me, SET_STRUCTURES))
	{
		Object *o = TheGameLogic->findObjectByID(id);
		if (o == nullptr)
			continue;
		if (RA3ProductionUpdate *pu = RA3ProductionUpdate::of(o))
			if (const ProductionEntry *first = pu->firstProduction())
				if (const RA3UpgradeTemplate *upgrade = RA3ProductionUpdate::getEntryRA3Upgrade(first))
					pu->cancelRA3Upgrade(upgrade);
		std::vector<const ThingTemplate *> off;
		if (const RA3ConstructionQueue *yard = RA3ConstructionQueue::of(o))
			for (Int q = 0; q < yard->queueCount(); ++q)
				if (const ThingTemplate *what = yard->queueWhat(q, nullptr, nullptr, TRUE))
				{
					// (the first of each of its queues)
					Bool first = TRUE;
					for (Int before = 0; before < q && first; ++before)
						first = !(yard->queueName(before) == yard->queueName(q) && yard->queueWhat(before, nullptr, nullptr, TRUE) != nullptr);
					if (!first)
						continue;
					const RA3GameObjectTemplate &kind = RA3GameObjectTemplate::of(what);
					if (!kind.hasKindOfBit(kept[0]) && !kind.hasKindOfBit(kept[1]) && !kind.hasKindOfBit(kept[2]) &&
						!(kind.hasKindOfBit(refinery) && (m_build ? m_build->noIncome() : (m_emergency & EM_NO_INCOME) != 0)))
						off.push_back(what);
				}
		for (const ThingTemplate *what : off)
			RA3Orders::aiYardCancel(o, what);
	}
}

//-------------------------------------------------------------------------------------------------
void RA3AIPlayer::updateEmergencies()
{
	const UnsignedInt now = TheGameLogic->getFrame();
	const Bool asOriginal = emergenciesAsOriginal();
	// (8D17F0, 8CC130, E1: each frame; the yard also while the opening goes on)
	if (asOriginal && (!(m_campaignMode && RA3AI::campaignSkirmishAINew()) || m_buildStarted))
	{
		look();
		if (m_personality->view.flag("EmergencyManagerHandleConyardInDangerAtDifficulty", m_level))
			packYardInDanger();
		if (m_openingDone && m_personality->view.flag("EmergencyManagerHandleUnderAttackAtDifficulty", m_level))
			callOffUnderAttack();
	}
	if (now < m_nextEmergencies)
		return;
	m_nextEmergencies = now + EMERGENCY_FRAMES;
	const Int was = m_emergency;
	m_emergency = 0;
	const Bool campNew = m_campaignMode && RA3AI::campaignSkirmishAINew();
	if (!m_army || (!m_openingDone && !campNew) || RA3Player::of(m_player)->isRA3RedAlert())
		return;
	look();
	const RA3AI::Personality &p = *m_personality;
	const RA3AI::Unpacks &mcvOf = unpacksOf(m_army->mcv);
	// what it has
	Int yards = 0, pendingYards = 0, refineries = 0, pendingRefineries = 0, miners = 0;
	std::vector<Object *> mcvs, yardObjs;
	std::vector<const ThingTemplate *> mcvKinds;
	if (m_army->mcv)
		mcvKinds.push_back(m_army->mcv);
	AsciiString naval;
	naval.format("%s_Naval", m_army->mcv ? m_army->mcv->getName().str() : "");
	if (const ThingTemplate *n = m_army->mcv ? TheThingFactory->findTemplate(naval, FALSE) : nullptr)
		mcvKinds.push_back(n);
	Bool makingMCV = FALSE;
	for (const Seen &s : m_seen)
	{
		if (s.relation != 8)
			continue;
		Object *o = s.obj;
		const Bool building = o->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION);
		if (isYard(o))
		{
			// (one unpacking: there soon)
			if (building)
				++pendingYards;
			else
			{
				++yards;
				yardObjs.push_back(o);
			}
		}
		else if (!o->isKindOf(KINDOF_STRUCTURE) && mcvOf.building && unpacksOf(o->getTemplate()).building &&
		         same(unpacksOf(o->getTemplate()).building, mcvOf.building))
			mcvs.push_back(o);
		if (o->isKindOf(KINDOF_CASH_GENERATOR) && o->isKindOf(KINDOF_STRUCTURE) && !o->isKindOf(KINDOF_TECH_BUILDING))
			(building ? pendingRefineries : refineries) += 1;
		if (const ThingTemplate *b = unpacksOf(o->getTemplate()).building)
			if (!o->isKindOf(KINDOF_STRUCTURE) && b->isKindOf(KINDOF_CASH_GENERATOR))
				++pendingRefineries;
		if (o->isKindOf(KINDOF_HARVESTER))
			++miners;
		if (const RA3ConstructionQueue *cq = RA3ConstructionQueue::of(o))
			for (Int q = 0; q < cq->queueCount(); ++q)
				if (const ThingTemplate *w = cq->queueWhat(q))
					if (w->isKindOf(KINDOF_CASH_GENERATOR) || (unpacksOf(w).building && unpacksOf(w).building->isKindOf(KINDOF_CASH_GENERATOR)))
						++pendingRefineries;
		for (Int k = 0; const ThingTemplate *w = RA3Orders::aiPendingThingAt(o, k, TRUE); ++k)	// (S-C2) waiting in the list
			if (w->isKindOf(KINDOF_CASH_GENERATOR) || (unpacksOf(w).building && unpacksOf(w).building->isKindOf(KINDOF_CASH_GENERATOR)))
				++pendingRefineries;
		if (ProductionUpdateInterface *pu = o->getProductionUpdateInterface())
			for (const ThingTemplate *k : mcvKinds)
				makingMCV = makingMCV || pu->countUnitTypeInQueue(k) > 0;
		for (const ThingTemplate *k : mcvKinds)	// (S-C2) waiting in the list
			makingMCV = makingMCV || RA3Orders::aiPendingAt(o, k) > 0;
	}
	for (auto it = m_mcvSeen.begin(); it != m_mcvSeen.end();)
	{
		Bool there = FALSE;
		for (const Object *m : mcvs)
			there = there || m->getID() == it->first;
		it = there ? std::next(it) : m_mcvSeen.erase(it);
	}

	// its MCVs: unpacked, once no operation has taken them for a while (RA3AIBuild::unpackCores)
	if (!m_build && (!campNew || (m_buildStarted && m_mgrEnabled[MGR_BASE_BUILDER])))
		for (Object *mcv : mcvs)
		{
			if (!isUnitRecruitable(mcv))
				continue;
			auto it = m_mcvSeen.find(mcv->getID());
			if (it == m_mcvSeen.end())
			{
				m_mcvSeen[mcv->getID()] = now;
				continue;
			}
			if (now >= it->second + MCV_WAIT && !inOperation(mcv->getID()))
				deployMCV(mcv);
		}

	// no construction yard, no MCV: one made (saving for it meanwhile). RA3AIBuild sees to it, to the income and to the repairs itself
	if (m_build)
		m_emergency |= (m_build->noYard() ? EM_NO_YARD : 0) | (m_build->noIncome() ? EM_NO_INCOME : 0);
	else if ((!campNew || (m_buildStarted && m_mgrEnabled[MGR_BASE_BUILDER] && m_mgrEnabled[MGR_UNIT_BUILDER])) &&
	    p.view.flag("EmergencyManagerHandleNoConyardAtDifficulty", m_level) && yards == 0 && pendingYards == 0 && mcvs.empty() &&
	    !makingMCV)
	{
		Bool could = FALSE;
		for (const Seen &s : m_seen)
		{
			Object *f = s.obj;
			if (s.relation != 8 || !f->isKindOf(KINDOF_STRUCTURE) || f->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) || f->isDisabled())
				continue;
			ProductionUpdateInterface *pu = f->getProductionUpdateInterface();
			if (!pu)
				continue;
			for (const ThingTemplate *k : mcvKinds)
			{
				if (!RA3AI::hasButtonFor(f, k))
					continue;
				const CanMakeType can = TheBuildAssistant->canMakeUnit(f, k);
				if (can != CANMAKE_OK && can != CANMAKE_NO_MONEY)
					continue;
				could = TRUE;
				const Real cost = static_cast<Real>(RA3ObjectResourceInfo::of(k).calcCost(m_player, RA3ObjectResourceInfo::NO_PRODUCER));
				if (can == CANMAKE_OK && cost <= cash() &&
				    RA3Orders::aiQueueUnit(f, k))	// (S-C2) or kept in the list
				{
					spend(cost, RA3AI::ACCOUNT_SLUSH_FUND, TRUE);
					makingMCV = TRUE;
					if (reportFrames())
						say("%s: no construction yard: makes %s at %s", nameOf(m_player), k->getName().str(), f->getTemplate()->getName().str());
					break;
				}
			}
			if (makingMCV)
				break;
		}
		if (could && !makingMCV)
			m_emergency |= EM_NO_YARD;
	}

	// the construction yard in danger: packed up
	if ((!campNew || (m_buildStarted && m_mgrEnabled[MGR_BASE_BUILDER])) &&
	    !asOriginal && p.view.flag("EmergencyManagerHandleConyardInDangerAtDifficulty", m_level) && (m_packedFrame == 0 || now >= m_packedFrame + PACK_AGAIN))
	{
		const Real attackTime = p.view.real("ConyardInDangerEmergencyUnderAttackTime", 10.0f);
		const Real health = p.view.real("ConyardInDangerEmergencyHealthPercent", 0.5f);
		const Real engineerNear = p.view.real("ConyardInDangerEmergencyEngineerDistance", 200.0f);
		for (Object *yard : yardObjs)
		{
			const RA3AI::Unpacks &pk = packsOf(yard->getTemplate());
			RA3SpecialPowerModule *spm = pk.building ? RA3ObjectExtension::specialPowerModule(yard, pk.power) : nullptr;
			if (!spm || !spm->isReady() || usingPower(yard) || yard->isDisabled())
				continue;
			const Bool hurt = hitWithin(yard, attackTime) && healthOf(yard) < health;
			const Object *engineer = nullptr;
			for (const Seen *f : m_foes)
				if (distance2(*f->obj->getPosition(), *yard->getPosition()) <= engineerNear * engineerNear && capturesIt(f->obj, yard))
				{
					engineer = f->obj;
					break;
				}
			if (!hurt && !engineer)
				continue;
			RA3Orders::aiPlayerPower(yard, spm, 0);
			m_packedFrame = now;
			if (m_build)
				m_build->abortOpening();	// (8A5470)
			m_emergency |= EM_YARD_IN_DANGER;
			if (reportFrames())
				say("%s: its construction yard in danger (%s): packs it up", nameOf(m_player),
				    engineer ? engineer->getTemplate()->getName().str() : "under attack, hurt");
			break;
		}
	}

	// no income: a refinery begun (while there is a place for one), a miner made; the rest waits
	if (!m_build && (!campNew || (m_buildStarted && m_mgrEnabled[MGR_ECONOMY_BUILDER])) &&
	    p.view.flag("EmergencyManagerHandleNoIncomeAtDifficulty", m_level) && (refineries == 0 || miners == 0))
	{
		std::vector<const Object *> nodes;
		if (refineries == 0)
			openNodes(nodes, nullptr, nullptr);
		const Bool can = refineries > 0 || pendingRefineries > 0 || (!nodes.empty() && !bases().empty());
		if (can)
		{
			m_emergency |= EM_NO_INCOME;
			if (refineries == 0 && pendingRefineries == 0 && m_army->primaryThingToBuild &&
			    startBuild(m_army->primaryThingToBuild, RA3AI::ACCOUNT_INVESTMENT, TRUE) && reportFrames())
				say("%s: no income: builds %s", nameOf(m_player), m_army->primaryThingToBuild->getName().str());
			if (refineries > 0 && miners == 0 && m_army->gatherer)
			{
				Bool making = FALSE;
				for (const Seen &s : m_seen)
					if (s.relation == 8)
						if (ProductionUpdateInterface *pu = s.obj->getProductionUpdateInterface())
							making = making || pu->countUnitTypeInQueue(m_army->gatherer) > 0;
				for (const Seen &s : m_seen)	// (S-C2) waiting in the list
					making = making || (s.relation == 8 && RA3Orders::aiPendingAt(s.obj, m_army->gatherer) > 0);
				for (const Seen &s : m_seen)
				{
					Object *f = s.obj;
					if (making || s.relation != 8 || !f->isKindOf(KINDOF_STRUCTURE) || f->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) ||
					    f->isDisabled() || !RA3AI::hasButtonFor(f, m_army->gatherer) ||
					    TheBuildAssistant->canMakeUnit(f, m_army->gatherer) != CANMAKE_OK)
						continue;
					ProductionUpdateInterface *pu = f->getProductionUpdateInterface();
					const Real cost = static_cast<Real>(RA3ObjectResourceInfo::of(m_army->gatherer).calcCost(m_player, RA3ObjectResourceInfo::NO_PRODUCER));
					if (pu && RA3Orders::aiQueueUnit(f, m_army->gatherer))	// (S-C2) or kept in the list
					{
						spend(cost, RA3AI::ACCOUNT_INVESTMENT, TRUE);
						making = TRUE;
						if (reportFrames())
							say("%s: no income: makes %s at %s", nameOf(m_player), m_army->gatherer->getName().str(),
							    f->getTemplate()->getName().str());
					}
				}
			}
		}
	}

	// under attack: the idle units near go there
	if (!asOriginal && p.view.flag("EmergencyManagerHandleUnderAttackAtDifficulty", m_level) && now >= m_nextDefend)
	{
		const Real keepOn = p.view.real("BaseBuilderKeepUnderAttackFlagOnTime", 4.0f);
		const Real radius = p.view.real("ReactiveDefenseRadius", 1200.0f);
		const Object *attacked = nullptr;
		Real most = 0.0f;
		for (const Seen &s : m_seen)
		{
			if (s.relation != 8 || !s.obj->isKindOf(KINDOF_STRUCTURE) || !hitWithin(s.obj, keepOn))
				continue;
			Real w = 0.0f;
			for (const Seen *t : m_threats)
				if (distance2(*t->obj->getPosition(), *s.obj->getPosition()) <= ATTACKER_RADIUS * ATTACKER_RADIUS)
					w += worthOf(t->obj);
			if (w > most)
			{
				most = w;
				attacked = s.obj;
			}
		}
		if (attacked)
		{
			m_emergency |= EM_UNDER_ATTACK;
			m_nextDefend = now + DEFEND_FRAMES;
			Coord3D at = *attacked->getPosition();
			at.z = TheTerrainLogic->getGroundHeight(at.x, at.y);
			Int sent = 0;
			for (Object *u : m_mine)
			{
				AIUpdateInterface *ai = u->getAI();
				if (!ai || !isUnitRecruitable(u) || !u->isKindOf(KINDOF_CAN_ATTACK) || u->isKindOf(KINDOF_HARVESTER) || unpacksOf(u->getTemplate()).building ||
				    u->getContainedBy() || u->isDisabled() || !ai->isIdle() || inOperation(u->getID()) || m_dodging.count(u->getID()) ||
				    distance2(*u->getPosition(), at) > radius * radius)
					continue;
				RA3Orders::aiAttackMoveToPosition(ai, RA3Orders::ORIGIN_AI_PLAYER, &at, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
				++sent;
			}
			if (sent && reportFrames())
				say("%s: %s under attack: %d idle units go there", nameOf(m_player), attacked->getTemplate()->getName().str(), sent);
		}
	}

	// (R8.9: CleanupRefineries) its refineries at empty ore mines sold (another refinery is not built there: openNodes)
	if (!m_build && p.view.boolean("CleanupRefineries") && now % CLEANUP_FRAMES < EMERGENCY_FRAMES)
	{
		for (const Seen &s : m_seen)
		{
			Object *o = s.obj;
			if (s.relation != 8 || !o->isKindOf(KINDOF_CASH_GENERATOR) || !o->isKindOf(KINDOF_STRUCTURE) ||
			    o->isKindOf(KINDOF_TECH_BUILDING) || o->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) || o->testStatus(OBJECT_STATUS_SOLD))
				continue;
			const Object *node = nodeOf(o);
			if (!node || RA3AI::oreLeft(node) > 0)
				continue;
			RA3StructureSellUpdate *su = RA3StructureSellUpdate::of(o);
			if (su && !su->isSelling() && TheBuildAssistant)
			{
				TheBuildAssistant->sellObject(o);
				if (reportFrames())
					say("%s: sells %s (its ore mine is empty)", nameOf(m_player), o->getTemplate()->getName().str());
			}
		}
	}

	// (RepairBuildingsAtDifficulty / SKIRMISH_AI_USE_REPAIRS) its damaged buildings repaired (the repair switch: it costs), not while it has no income
	const Bool allowRepairs = campNew ? m_useRepairs : (p.repairBuildings && (!RA3AI::campaignSkirmishAINew() || m_useRepairs));
	if (!m_build && allowRepairs && !(m_emergency & EM_NO_INCOME))
	{
		Int started = 0;
		for (const Seen &s : m_seen)
		{
			Object *o = s.obj;
			if (s.relation != 8 || !o->isKindOf(KINDOF_STRUCTURE) || o->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) ||
			    healthOf(o) >= REPAIR_BELOW || usingPower(o))
				continue;
			RA3RepairUpdate *ru = RA3RepairUpdate::of(o);
			if (ru && !ru->isRepairing() && ru->toggle() == nullptr)
				++started;
		}
		if (started && reportFrames() && getenv("RA3_AI_POWERS"))
			say("%s: repairs %d buildings", nameOf(m_player), started);
	}

	// (the report: what began, what is over)
	if (reportFrames())
	{
		static const struct { Int bit; const char *what; } KINDS[] = {{EM_NO_YARD, "no construction yard"}, {EM_NO_INCOME, "no income"}};
		for (const auto &k : KINDS)
			if ((m_emergency & k.bit) != (was & k.bit))
				say("%s: emergency: %s%s", nameOf(m_player), k.what, (m_emergency & k.bit) ? "" : ": over");
	}
}
