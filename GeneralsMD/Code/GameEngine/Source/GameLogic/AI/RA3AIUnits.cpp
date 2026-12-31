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

// RA3AIUnits.cpp -- CustomSageEngine (R8.4): Red Alert 3's skirmish AI, its unit builder: the units (and base defenses) the
// build states ask for.
//
//   - Every second, once the opening is done: it chooses what to make next, a unit and a base defense (a construction
//     yard's; the Japanese yard's nanocore of one), then saves for each (the production account, the defense account
//     and the slush fund; what the build manager saves for a building is left to it); bought, the next is chosen
//     (a few a second, each at a factory that is idle). A choice not bought in a minute is made again.
//   - The candidates: the entries of the build states that are on, of the kinds that make units (BEST_UNIT_*,
//     FEWEST_UNIT, RANDOM_UNIT, WORST_UNIT, CONSTANT; NEEDED_UNIT: for the teams, makeFor) whose thing an idle
//     factory makes (its button, the prerequisites; the money may be missing), past their MinTime, under the caps
//     (UnitCap: the units it has; SpecificUnitCap: of that kind, the ones being made too; a thing and its "_Ground" /
//     "_Naval" twin count as one), not blocked by an enemy near the factory (BlockIfThingNearFactory).
//   - Each state picks one of its entries (its heuristic: the best or worst score, the fewest it has (CountModifier),
//     the one the dice fall on (PercentLow .. PercentHigh), Score); then one of the states', at random weighted by the
//     state's score.
//   - The score (our own reckoning, from the templates): against a mix of enemies (a thing and its worth),
//       offense: how much of the mix one of it destroys a second (its best weapon that can hit each: damage after the
//                armour, by the time between shots and reloads, against the health), the part of the enemy its army
//                already deals with (in HORIZON seconds) counting less;
//       durability: how long one of it lasts against the mix;
//       score = (offense * OffensiveModifier)^OffensivePreference * (durability * DefensiveModifier)^DefensivePreference
//               / price^(CostEffectivenessWeight * (OffensivePreference + DefensivePreference)),
//       price = cost^MoneyVersusTime * (build seconds * 100)^(1 - MoneyVersusTime).
//     The mixes: the actual one, the enemies' units and defenses (EnemyTowerWeight; EnemyNearbyMultiplier times those
//     within EnemyNearbyDistance of its buildings), by their cost; the expected one, what the enemies' factories can make
//     now, each enemy alike. BEST_UNIT_EXPECTED: the expected mix; _ACTUAL: the actual one (none seen: the expected);
//     _WEIGHTED: both, the actual weighing ActualEfficiencyWeight in full once SampleSizeForFullWeight of it is seen.
//   - The factories' rally point: in front of the base, towards the map's middle (the teams take the units from
//     there: R8.5). Not for the ones on the water, nor the airfields.
// ---------------------------------------------------------------------------

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3AIPlayer.h"

#include "Common/BuildAssistant.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/RA3LocomotorTemplate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/LogicRandomValue.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3ArmorTemplate.h"
#include "GameLogic/RA3ArmorTemplateSet.h"
#include "GameLogic/RA3LogicCommandSet.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/WeaponSet.h"
#include "GameLogic/Module/ActiveBody.h"
#include "GameLogic/Module/RA3ActiveBody.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/ProductionUpdate.h"
#include "GameLogic/RA3Object/RA3ProjectedBuildabilityInfo.h"
#include "GameLogic/Module/RA3ConstructionQueue.h"
#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/RA3Orders.h"	// (S-C2) its production through the list

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include "WWMath/DetMath.h"	// CustomSageEngine (M1): the logic's transcendental functions
#include "GameLogic/RA3Weapon/RA3WeaponSlots.h"
#include "GameLogic/RA3Weapon/RA3Weapon.h"
#include "GameLogic/RA3Weapon/RA3WeaponSet.h"
#include "GameLogic/RA3Weapon/RA3WeaponTemplate.h"

using RA3AI::reportFrames;
using RA3AI::say;
using RA3AI::unpacksOf;
using RA3AI::radiusOf;
using RA3AI::distance2;
using RA3AI::hasButtonFor;
using RA3AI::same;

namespace
{

#define UNIT_FRAMES ((UnsignedInt)(LOGICFRAMES_PER_SECOND))				///< how often the unit builder looks
#define PLAN_PATIENCE ((UnsignedInt)(LOGICFRAMES_PER_SECOND * 60))		///< what it chose to make is chosen again after that long
const Real HORIZON = 30.0f;		///< (seconds) the enemy its army is reckoned to deal with: what it destroys in that time
const Real SURVIVAL_CAP = 0.005f;	///< (per second) what the enemy destroys of a unit at least, so that one nothing can hit is not infinitely good
const Real SECOND_PRICE = 100.0f;	///< a second of building is worth that much money (the price)

/// what the score needs of a thing (from its template; a nanocore: its building's)
struct Fighter
{
	Bool valid = FALSE;
	Real health = 0.0f;
	const RA3ArmorTemplate *armor = nullptr;
	Int victimMask = 0;					///< what a weapon must be able to hit to hit it (WeaponSet.cpp's victim masks)
	const WeaponTemplate *weapons[RA3_WEAPONSLOT_COUNT] = {};
	Real cost = 0.0f;
};

const ThingTemplate *fighterTemplate(const ThingTemplate *t)
{
	const ThingTemplate *b = unpacksOf(t).building;
	return b ? b : t;
}

/// where a thing is, as the weapons see it (WeaponSet.cpp's getVictimAntiMask, for a template: aircraft in the air,
/// ships on the water)
Int victimMaskOf(const ThingTemplate *t)
{
	// (R11.2 (3)) a building on land as well, infantry and vehicles in the air as well, unless CSE_RA3_ANTI_OLD=1
	const Bool old = RA3WeaponSet::ra3AntiOld();
	if (t->isKindOf(KINDOF_AIRCRAFT))
	{
		Int air = t->isKindOf(KINDOF_INFANTRY) ? WEAPON_ANTI_AIRBORNE_INFANTRY : WEAPON_ANTI_AIRBORNE_VEHICLE;
		if (!old && t->isKindOf(KINDOF_INFANTRY))
			air |= WEAPON_ANTI_INFANTRY;
		if (!old && t->isKindOf(KINDOF_VEHICLE))
			air |= WEAPON_ANTI_VEHICLE;
		return air;
	}
	Int mask = WEAPON_ANTI_GROUND;
	if (t->isKindOf(KINDOF_STRUCTURE))
	{
		mask |= WEAPON_ANTI_STRUCTURE;
		if (!old)
			mask |= WEAPON_ANTI_LAND;
	}
	else
	{
		// on the water: what moves only there (its normal locomotors)
		Bool land = FALSE, water = FALSE;
		AIUpdateModuleData *ai = const_cast<ThingTemplate *>(t)->friend_getAIModuleInfo();
		const RA3AIUpdateModuleData *ra3Ai = dynamic_cast<const RA3AIUpdateModuleData *>(ai);
		if (const RA3LocomotorSetTemplateVector *ra3Locos = ra3Ai ? ra3Ai->findRA3LocomotorSetVector(LOCOMOTORSET_NORMAL) : nullptr)
		{
			for (const RA3LocomotorSetTemplateEntry &e : *ra3Locos)
				if (e.m_template)
				{
					land = land || (e.m_template->getSurfaceMask() & LOCOMOTORSURFACE_GROUND) != 0;
					water = water || (e.m_template->getSurfaceMask() & LOCOMOTORSURFACE_WATER) != 0;
				}
		}
		else if (const LocomotorTemplateVector *locos = ai ? ai->findLocomotorTemplateVector(LOCOMOTORSET_NORMAL) : nullptr)
		{
			for (const LocomotorTemplate *l : *locos)
			{
				land = land || (l->getSurfaceMask() & LOCOMOTORSURFACE_GROUND) != 0;
				water = water || (l->getSurfaceMask() & LOCOMOTORSURFACE_WATER) != 0;
			}
		}
		mask |= water && !land ? WEAPON_ANTI_WATER : WEAPON_ANTI_LAND;
	}
	if (t->isKindOf(KINDOF_INFANTRY))
		mask |= WEAPON_ANTI_INFANTRY;
	if (t->isKindOf(KINDOF_VEHICLE))
		mask |= WEAPON_ANTI_VEHICLE;
	return mask;
}

/// (T5, the four-line plan) templates ordered by their id, not by address: a map whose order the AI iterates (the
/// mixes below are summed in that order) must iterate the same on every machine; addresses can differ
struct ByTemplateID
{
	bool operator()(const ThingTemplate *a, const ThingTemplate *b) const { return a->getTemplateID() < b->getTemplateID(); }
};

/// the caches: by the templates of a game (RA3AI::dataGeneration)
struct Caches
{
	UnsignedInt generation = ~0u;
	std::map<const ThingTemplate *, Fighter> fighters;
	std::map<std::pair<const ThingTemplate *, const ThingTemplate *>, Real> kills;
};

Caches &caches()
{
	static Caches c;
	if (c.generation != RA3AI::dataGeneration())
	{
		c.fighters.clear();
		c.kills.clear();
		c.generation = RA3AI::dataGeneration();
	}
	return c;
}

const Fighter &fighterOf(const ThingTemplate *t)
{
	Caches &c = caches();
	auto it = c.fighters.find(t);
	if (it != c.fighters.end())
		return it->second;
	Fighter f;
	const ThingTemplate *ft = fighterTemplate(t);
	f.cost = static_cast<Real>(RA3ObjectResourceInfo::of(t).getBuildCost());
	const ModuleInfo &mi = ft->getBehaviorModuleInfo();
	for (Int i = 0; i < mi.getCount(); ++i)
	{
		if (const RA3ActiveBodyModuleData *ra3Body = dynamic_cast<const RA3ActiveBodyModuleData *>(mi.getNthData(i)))
			f.health = ra3Body->m_maxHealth;
		else if (const ActiveBodyModuleData *body = dynamic_cast<const ActiveBodyModuleData *>(mi.getNthData(i)))
			f.health = body->m_maxHealth;
	}
	if (TheRA3ArmorTemplateStore)
		if (const RA3ArmorTemplateSet *as = TheRA3ArmorTemplateStore->findArmorTemplateSet(ft, RA3ArmorSetFlags()))
			f.armor = as->getArmorTemplate();
	if (const WeaponTemplateSet *ws = ft->findWeaponTemplateSet(WeaponSetFlags()))
		for (Int s = 0; s < RA3_WEAPONSLOT_COUNT; ++s)
			f.weapons[s] = ws->getNth(static_cast<WeaponSlotType>(s));
	f.victimMask = victimMaskOf(ft);
	f.valid = f.health > 0.0f;
	return c.fighters[t] = f;
}

/// how much of one v one a destroys a second (its best weapon that can hit v; 0: none can)
Real killRate(const ThingTemplate *a, const ThingTemplate *v)
{
	Caches &c = caches();
	const auto key = std::make_pair(a, v);
	auto it = c.kills.find(key);
	if (it != c.kills.end())
		return it->second;
	const Fighter &fa = fighterOf(a);
	const Fighter &fv = fighterOf(v);
	Real best = 0.0f;
	if (fa.valid && fv.valid)
	{
		const WeaponBonus none;
		for (const WeaponTemplate *w : fa.weapons)
		{
			if (!w || !RA3WeaponSet::antiAllows(w->getAntiMask(), RA3WeaponTemplate::of(w).getForbiddenAntiMask(), fv.victimMask))
				continue;
			Real damage = w->getPrimaryDamage(none);
			if (fv.armor)
				damage = fv.armor->adjustDamage(w->getDamageType(), damage);
			if (damage <= 0.0f)
				continue;
			// (frames) a shot's share of a clip and its reload
			Real perShot = RA3WeaponTemplate::of(w).getAverageDelayBetweenShots();
			if (w->getClipSize() > 0)
				perShot = (perShot * (w->getClipSize() - 1) + RA3WeaponTemplate::of(w).getAverageClipReloadTime()) / w->getClipSize();
			if (perShot < 1.0f)
				perShot = 1.0f;
			const Real dps = damage * LOGICFRAMES_PER_SECOND / perShot;
			best = std::max(best, dps / fv.health);
		}
	}
	return c.kills[key] = best;
}

/// a thing and its twin made elsewhere ("AlliedAntiInfantryVehicle_Ground", the war factory's Riptide; "_Naval") are one
std::string kindName(const ThingTemplate *t)
{
	std::string n = t->getName().str();
	for (const char *suffix : {"_Ground", "_Naval"})
	{
		const size_t l = strlen(suffix);
		if (n.size() > l && n.compare(n.size() - l, l, suffix) == 0)
			n.erase(n.size() - l);
	}
	return n;
}

/// (2026-11-02) a name's length without those suffixes, as kindName strips them (no string made: sameKind is asked for
/// each of the computer's objects, several times a unit check, and the strings made cost it up to 15 ms a frame)
static size_t kindLength(const char *n)
{
	size_t len = strlen(n);
	for (const char *suffix : {"_Ground", "_Naval"})
	{
		const size_t l = strlen(suffix);
		if (len > l && memcmp(n + len - l, suffix, l) == 0)
			len -= l;
	}
	return len;
}

Bool sameKind(const ThingTemplate *a, const ThingTemplate *b)
{
	if (same(a, b))
		return TRUE;
	if (!a || !b)
		return FALSE;
	const char *x = a->getName().str(), *y = b->getName().str();
	const size_t lx = kindLength(x), ly = kindLength(y);
	return lx == ly && memcmp(x, y, lx) == 0;
}

/// a unit for the unit cap (not a building, a nanocore, a harvester)
Bool countsAsUnit(const Object *o)
{
	return !o->isKindOf(KINDOF_STRUCTURE) && !o->isKindOf(KINDOF_PROJECTILE) && !o->isKindOf(KINDOF_HARVESTER) &&
	       o->isKindOf(KINDOF_CAN_ATTACK) && !unpacksOf(o->getTemplate()).building;
}

Bool isUnitHeuristic(Int h)
{
	return h == RA3AI::B_CONSTANT || h == RA3AI::B_BEST_UNIT_EXPECTED || h == RA3AI::B_BEST_UNIT_ACTUAL ||
	       h == RA3AI::B_BEST_UNIT_WEIGHTED || h == RA3AI::B_FEWEST_UNIT || h == RA3AI::B_RANDOM_UNIT ||
	       h == RA3AI::B_WORST_UNIT || h == RA3AI::B_NEEDED_UNIT;
}

} // namespace

//-------------------------------------------------------------------------------------------------
Bool RA3AIPlayer::isDefense( const ThingTemplate *t )
{
	if (!t)
		return FALSE;
	const ThingTemplate *b = fighterTemplate(t);
	return b->isKindOf(KINDOF_STRUCTURE) && (b->isKindOf(KINDOF_CAN_ATTACK) || b->isKindOf(KINDOF_FS_BASE_DEFENSE));
}

//-------------------------------------------------------------------------------------------------
void RA3AIPlayer::enemyMixes( Mix &actual, Mix &expected )
{
	const RA3AI::Personality &p = *m_personality;
	std::map<const ThingTemplate *, Real, ByTemplateID> seen;	// (T5) by template id: the same order on every machine
	std::vector<const Player *> enemies;
	for (const Seen &s : m_seen)
	{
		if (s.relation != 2)
			continue;
		const Object *o = s.obj;
		const Player *owner = o->getControllingPlayer();
		if (RA3AI::campaignSkirmishAINew() && !considersEnemyWhenBuilding(owner))
			continue;
		if (owner && std::find(enemies.begin(), enemies.end(), owner) == enemies.end())
			enemies.push_back(owner);
		if (!o->isKindOf(KINDOF_CAN_ATTACK) || o->isKindOf(KINDOF_PROJECTILE))
			continue;
		Real w = static_cast<Real>(RA3ObjectResourceInfo::of(o->getTemplate()).getBuildCost());
		if (o->isKindOf(KINDOF_STRUCTURE))
			w *= p.towerWeight;
		if (s.nearBase < p.enemyNearbyDistance)
			w *= p.enemyNearbyMultiplier;
		if (w > 0.0f)
			seen[o->getTemplate()] += w;
	}
	actual.things.assign(seen.begin(), seen.end());
	actual.total = 0.0f;
	for (const auto &e : actual.things)
		actual.total += e.second;
	// what each enemy's factories can make now, each enemy alike
	std::map<const ThingTemplate *, Real, ByTemplateID> can;
	// (the command sets by name, found once: a scan of all of them by name each)
	std::vector<std::pair<AsciiString, const RA3LogicCommandSet *>> sets;
	for (const Player *enemy : enemies)
	{
		std::vector<const ThingTemplate *> kinds;
		for (const Seen &s : m_seen)
		{
			if (s.relation != 2 || s.obj->getControllingPlayer() != enemy || !s.obj->getProductionUpdateInterface())
				continue;
			const AsciiString &name = s.obj->getCommandSetString();
			const RA3LogicCommandSet *set = nullptr;
			Bool known = FALSE;
			for (const auto &n : sets)
				if (n.first == name)
				{
					set = n.second;
					known = TRUE;
					break;
				}
			if (!known)
			{
				set = RA3AI::commandSetOf(s.obj);
				sets.push_back({name, set});
			}
			for (Int i = 0; set && i < set->getCommandCount(); ++i)
			{
				const RA3LogicCommand *b = set->getCommand(i);
				const ThingTemplate *t = (b && b->getCommandType() == RA3_LOGIC_COMMAND_UNIT_BUILD) ? b->getThingTemplate() : nullptr;
				if (!t || !t->isKindOf(KINDOF_CAN_ATTACK) || t->isKindOf(KINDOF_HARVESTER) || unpacksOf(t).building ||
				    std::find(kinds.begin(), kinds.end(), t) != kinds.end() || !enemy->canBuild(t))
					continue;
				kinds.push_back(t);
			}
		}
		for (const ThingTemplate *t : kinds)
			can[t] += 1.0f / kinds.size();
	}
	expected.things.assign(can.begin(), can.end());
	expected.total = 0.0f;
	for (const auto &e : expected.things)
		expected.total += e.second;
}

//-------------------------------------------------------------------------------------------------
void RA3AIPlayer::prepareMix( Mix &mix, const std::vector<std::pair<const ThingTemplate *, Int>> &army ) const
{
	mix.ready = FALSE;
	mix.parts.clear();
	if (mix.total <= 0.0f)
		return;
	// the mix's average thing's cost (a mix by worth: so many of each)
	Real count = 0.0f;
	for (const auto &e : mix.things)
	{
		const Real c = std::max(fighterOf(e.first).cost, 1.0f);
		count += e.second / c;
	}
	if (count <= 0.0f)
		return;
	mix.average = mix.total / count;
	// (the enemy as large as its army, at least as 2000 is: for the part its army deals with)
	Real armyWorth = 0.0f;
	for (const auto &a : army)
		armyWorth += fighterOf(a.first).cost * a.second;
	const Real enemyWorth = std::max(armyWorth, 2000.0f);
	mix.parts.reserve(mix.things.size());
	for (const auto &e : mix.things)
	{
		const ThingTemplate *v = e.first;
		const Real share = e.second / mix.total;
		const Real cost = std::max(fighterOf(v).cost, 1.0f);
		// the part its army already deals with counts less
		Real killed = 0.0f;
		for (const auto &a : army)
			killed += killRate(a.first, v) * a.second;
		const Real enemies = std::max(share * enemyWorth / cost, 0.1f);
		const Real need = share / (1.0f + killed * HORIZON / enemies);
		mix.parts.push_back({share, cost, need});
	}
	mix.ready = TRUE;
}

//-------------------------------------------------------------------------------------------------
Real RA3AIPlayer::unitScore( const ThingTemplate *t, const Mix &mix,
                             const std::vector<std::pair<const ThingTemplate *, Int>> &army ) const
{
	// (the mix prepared with this army: prepareMix)
	(void)army;
	const RA3AI::Personality &p = *m_personality;
	const Fighter &me = fighterOf(t);
	if (!me.valid || !mix.ready)
		return 0.0f;
	const Real average = mix.average;
	Real offense = 0.0f, incoming = 0.0f;
	for (size_t i = 0; i < mix.things.size(); ++i)
	{
		const ThingTemplate *v = mix.things[i].first;
		const Mix::Part &q = mix.parts[i];
		offense += q.need * killRate(t, v) * q.cost / average;
		incoming += q.share * killRate(v, t) * average / q.cost;
	}
	if (offense <= 0.0f)
		return 0.0f;
	const Real durability = 1.0f / std::max(incoming, SURVIVAL_CAP);
	Real offMod = 1.0f, defMod = 1.0f;
	for (const RA3AI::Personality::UnitModifier &m : p.unitModifiers)
		if (sameKind(m.thing, t))
		{
			offMod = m.offense;
			defMod = m.defense;
		}
	const Real seconds = static_cast<Real>(RA3ObjectResourceInfo::of(t).calcSeconds(m_player, RA3ObjectResourceInfo::NO_PRODUCER));
	const Real price = DETMATH_powf(std::max(me.cost, 1.0f), p.moneyVersusTime) *
	                   DETMATH_powf(std::max(seconds * SECOND_PRICE, 1.0f), 1.0f - p.moneyVersusTime);
	return DETMATH_powf(offense * offMod, p.offensivePreference) * DETMATH_powf(durability * defMod, p.defensivePreference) /
	       DETMATH_powf(price, p.costWeight * (p.offensivePreference + p.defensivePreference));
}

//-------------------------------------------------------------------------------------------------
Bool RA3AIPlayer::produceAt( Object *factory, const ThingTemplate *t, Int account, Bool forTeam )
{
	// (what the build manager saves for a building is left; R8.7: and what is kept for the teams, but by them)
	const Real cost = static_cast<Real>(RA3ObjectResourceInfo::of(t).calcCost(m_player, RA3ObjectResourceInfo::NO_PRODUCER));
	const Real kept = forTeam ? 0.0f : m_teamReserve;
	if (cost > affordable(account, FALSE) - kept + 0.5f || cost > cash() - m_reserve)
		return FALSE;
	if (RA3ProjectedBuildabilityInfo::of(t))
	{
		RA3ConstructionQueue *cq = RA3ConstructionQueue::of(factory);
		if (!cq || RA3Orders::aiYardStart(factory, t))	// (S-C2) or kept in the list
			return FALSE;
	}
	else
	{
		ProductionUpdateInterface *pu = factory->getProductionUpdateInterface();
		if (!pu || !RA3Orders::aiQueueUnit(factory, t))	// (S-C2) or kept in the list
			return FALSE;
	}
	spend(cost, account, FALSE);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3AIPlayer::needed( const ThingTemplate *t ) const
{
	// (R8.7) a NEEDED_UNIT entry of a build state that is on names it (past its MinTime)
	const RA3AI::Personality &p = *m_personality;
	const Real seconds = aiSeconds();
	for (size_t i = 0; i < p.buildStates.size() && i < m_buildOn.size(); ++i)
		if (m_buildOn[i])
			for (const RA3AI::BuildEntry &e : p.buildStates[i]->entries)
				if (e.heuristic == RA3AI::B_NEEDED_UNIT && e.build && sameKind(e.build, t) && seconds >= e.minTime)
					return TRUE;
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
Int RA3AIPlayer::makeFor( const ThingTemplate *t )
{
	// (paid from the production, as the units its NEEDED_UNIT build entries name; R8.7: only those)
	const Int account = RA3AI::ACCOUNT_PRODUCTION;
	if (!needed(t))
		return 0;
	Bool could = FALSE;
	for (const Seen &s : m_seen)
	{
		Object *f = s.obj;
		if (s.relation != 8 || !f->isKindOf(KINDOF_STRUCTURE) || f->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) ||
		    f->isDisabled() || !hasButtonFor(f, t))
			continue;
		// (a team's: before the next of what the factory makes, not behind a long queue)
		ProductionUpdateInterface *pu = f->getProductionUpdateInterface();
		const CanMakeType can = TheBuildAssistant->canMakeUnit(f, t);
		if (!pu || pu->getProductionCount() > 1 || (can != CANMAKE_OK && can != CANMAKE_NO_MONEY))
			continue;
		could = TRUE;
		if (can == CANMAKE_OK && produceAt(f, t, account, TRUE))
		{
			if (reportFrames())
				say("%s: makes %s at %s (for a team)", TheNameKeyGenerator->keyToName(m_player->getPlayerNameKey()).str(),
				    t->getName().str(), f->getTemplate()->getName().str());
			return 1;
		}
	}
	return could ? -1 : 0;
}

//-------------------------------------------------------------------------------------------------
Bool RA3AIPlayer::canMake( const ThingTemplate *t ) const
{
	if (!needed(t))
		return FALSE;
	for (const Seen &s : m_seen)
	{
		Object *f = s.obj;
		if (s.relation != 8 || !f->isKindOf(KINDOF_STRUCTURE) || f->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) ||
		    !f->getProductionUpdateInterface() || !hasButtonFor(f, t))
			continue;
		const CanMakeType can = TheBuildAssistant->canMakeUnit(f, t);
		if (can == CANMAKE_OK || can == CANMAKE_NO_MONEY || can == CANMAKE_QUEUE_FULL || can == CANMAKE_FACTORY_IS_DISABLED)
			return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
Int RA3AIPlayer::making( const ThingTemplate *t ) const
{
	Int n = 0;
	for (const Seen &s : m_seen)
		if (s.relation == 8 && s.obj->isKindOf(KINDOF_STRUCTURE))
			if (ProductionUpdateInterface *pu = s.obj->getProductionUpdateInterface())
				for (const ProductionEntry *e = pu->firstProduction(); e; e = pu->nextProduction(e))
					if (e->getProductionType() == PRODUCTION_UNIT && sameKind(e->getProductionObject(), t))
						++n;
	return n;
}

//-------------------------------------------------------------------------------------------------
void RA3AIPlayer::setRallyPoints()
{
	Coord3D center;
	if (!baseCenter(center))
		return;
	Region3D extent;
	TheTerrainLogic->getExtent(&extent);
	const Real a = DETMATH_atan2f((extent.lo.y + extent.hi.y) * 0.5f - center.y, (extent.lo.x + extent.hi.x) * 0.5f - center.x);
	for (const Seen &s : m_seen)
	{
		if (s.relation != 8 || !s.obj->isKindOf(KINDOF_STRUCTURE) || !s.obj->getProductionUpdateInterface() ||
		    RA3ConstructionQueue::of(s.obj) || s.obj->isKindOf(KINDOF_FS_AIRFIELD))
			continue;
		ExitInterface *exit = s.obj->getObjectExitInterface();
		const Coord3D *at = s.obj->getPosition();
		if (!exit || exit->getRallyPoint() || TheTerrainLogic->isUnderwater(at->x, at->y))
			continue;
		Coord3D rally = center;
		const Real r = 300.0f + radiusOf(s.obj);
		rally.x += r * DETMATH_cosf(a);
		rally.y += r * DETMATH_sinf(a);
		rally.z = TheTerrainLogic->getGroundHeight(rally.x, rally.y);
		if (TheTerrainLogic->isUnderwater(rally.x, rally.y))
			continue;
		exit->setRallyPoint(&rally);
	}
}

//-------------------------------------------------------------------------------------------------
void RA3AIPlayer::updateUnits()
{
	const UnsignedInt now = TheGameLogic->getFrame();
	if (!m_openingDone || now < m_nextUnits)
		return;
	m_nextUnits = nextTick(now, UNIT_FRAMES);	// (rules 4, e12_ai) staggered by the player: nextTick
	// (R8.8) no income, or saving for an MCV (no construction yard): no units, no defenses (RA3AIEmergency.cpp)
	if (m_emergency & (EM_NO_INCOME | EM_NO_YARD))
		return;
	look();
	setRallyPoints();
	const RA3AI::Personality &p = *m_personality;
	const Real seconds = aiSeconds();

	// what it has (by kind), its units for the cap
	std::vector<std::pair<const ThingTemplate *, Int>> army;
	Int units = 0;
	for (const Seen &s : m_seen)
	{
		if (s.relation != 8 || !countsAsUnit(s.obj))
			continue;
		++units;
		Bool found = FALSE;
		for (auto &a : army)
			if (a.first == s.obj->getTemplate())
			{
				++a.second;
				found = TRUE;
			}
		if (!found)
			army.push_back({s.obj->getTemplate(), 1});
	}
	auto haveOf = [&](const ThingTemplate *t)
	{
		// (made, being made)
		Int n = 0;
		for (const Seen &s : m_seen)
		{
			if (s.relation != 8)
				continue;
			if (sameKind(s.obj->getTemplate(), t))
				++n;
			if (ProductionUpdateInterface *pu = s.obj->getProductionUpdateInterface())
				for (const ProductionEntry *e = pu->firstProduction(); e; e = pu->nextProduction(e))
					if (e->getProductionType() == PRODUCTION_UNIT && sameKind(e->getProductionObject(), t))
						++n;
			if (const RA3ConstructionQueue *cq = RA3ConstructionQueue::of(s.obj))
				for (Int q = 0; q < cq->queueCount(); ++q)
					if (sameKind(cq->queueWhat(q), t))
						++n;
			for (Int k = 0; const ThingTemplate *w = RA3Orders::aiPendingThingAt(s.obj, k); ++k)	// (S-C2) waiting in the list
				if (sameKind(w, t))
					++n;
		}
		return n;
	};
	// (what it has of a kind, for the caps: nothing is made while the options are gathered, so each kind is counted once)
	std::vector<std::pair<const ThingTemplate *, Int>> counted;
	auto haveOfNow = [&](const ThingTemplate *t)
	{
		for (const auto &c : counted)
			if (c.first == t)
				return c.second;
		const Int n = haveOf(t);
		counted.push_back({t, n});
		return n;
	};
	// (the least of the caps of its kind, INT_MAX: none; found once per kind, as the caps go by the kind's name)
	std::vector<std::pair<const ThingTemplate *, Int>> capped;
	auto capOf = [&](const ThingTemplate *t)
	{
		for (const auto &c : capped)
			if (c.first == t)
				return c.second;
		Int least = INT_MAX;
		for (const RA3AI::Personality::UnitCap &c : p.specificUnitCaps)
			if (sameKind(c.thing, t))
				least = std::min(least, c.cap);
		capped.push_back({t, least});
		return least;
	};
	// the factory can make it now (and it may: the caps, no enemy near the factory that blocks it); why not. (Its command
	// set: found once for all the entries)
	auto whyNotAt = [&](Object *factory, const RA3LogicCommandSet *set, const RA3AI::BuildEntry &e) -> const char *
	{
		const ThingTemplate *t = e.build;
		if (!t || factory->isEffectivelyDead() || factory->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) || factory->isDisabled() ||
		    !RA3AI::hasButtonIn(set, t))
			return "no button";
		ProductionUpdateInterface *pu = factory->getProductionUpdateInterface();
		RA3ConstructionQueue *cq = RA3ConstructionQueue::of(factory);
		if ((pu && pu->getProductionCount() > 0) || RA3Orders::aiPendingQueued(factory) > 0)	// (S-C2) and waiting
			return "busy";
		// (a building at a yard; a unit, a nanocore at a factory; short of money now: it is saved for)
		if (RA3ProjectedBuildabilityInfo::of(t))
		{
			const char *why = cq ? cq->whyNot(t) : "no yard";
			if (why && strcmp(why, "not enough money") != 0)
				return why;
		}
		else
		{
			static const char *const CAN[] = {"ok", "no command or prerequisite", "no money", "factory disabled", "queue full",
			                                  "no parking place", "as many as allowed"};
			const CanMakeType can = TheBuildAssistant->canMakeUnit(factory, t);
			if (can != CANMAKE_OK && can != CANMAKE_NO_MONEY)
				return static_cast<unsigned>(can) < 7 ? CAN[can] : "it cannot";
		}
		if (!isDefense(t) && p.unitCap >= 0 && units >= p.unitCap)
			return "unit cap";
		const Int cap = capOf(t);
		if (cap != INT_MAX && haveOfNow(t) >= cap)
			return "its cap";
		if (e.blockNear.isSet())
			for (const Seen &s : m_seen)
				if (s.relation == 2 && distance2(*s.obj->getPosition(), *factory->getPosition()) < e.blockDistance * e.blockDistance &&
				    e.blockNear.matches(s.obj, m_player))
					return "blocked near the factory";
		return nullptr;
	};

	static const Bool showScores = getenv("RA3_AI_SCORES") != nullptr;
	// the options: an entry of a state that is on, at a factory that can make it now
	struct Option
	{
		const RA3AI::BuildEntry *entry;
		Int state;
		Object *factory;
	};
	std::vector<Option> options;
	std::vector<Real> stateScores(p.buildStates.size(), 0.0f);
	for (size_t i = 0; i < p.buildStates.size(); ++i)
		if (m_buildOn[i])
			stateScores[i] = score(p.buildStates[i]->heuristics);
	for (const Seen &f : m_seen)
	{
		if (f.relation != 8 || !f.obj->isKindOf(KINDOF_STRUCTURE) ||
		    (!f.obj->getProductionUpdateInterface() && !RA3ConstructionQueue::of(f.obj)))
			continue;
		const RA3LogicCommandSet *set = RA3AI::commandSetOf(f.obj);
		for (size_t i = 0; i < p.buildStates.size(); ++i)
		{
			if (stateScores[i] <= 0.0f)
				continue;
			for (const RA3AI::BuildEntry &e : p.buildStates[i]->entries)
			{
				if (e.upgrade || !isUnitHeuristic(e.heuristic) || seconds < e.minTime)
					continue;
				const char *why = whyNotAt(f.obj, set, e);
				if (!why)
					options.push_back({&e, static_cast<Int>(i), f.obj});
				// (RA3_AI_SCORES=1: why not, in the report)
				else if (showScores && reportFrames() && strcmp(why, "no button") != 0 && strcmp(why, "busy") != 0)
					say("%s: %s: not %s at %s: %s", TheNameKeyGenerator->keyToName(m_player->getPlayerNameKey()).str(),
					    p.buildStates[i]->name, e.build->getName().str(), f.obj->getTemplate()->getName().str(), why);
			}
		}
	}
	if (options.empty())
		return;
	Mix actual, expected;
	enemyMixes(actual, expected);
	prepareMix(actual, army);
	prepareMix(expected, army);
	std::map<const ThingTemplate *, std::pair<Real, Real>> scores;	// (expected, actual)
	auto scoresOf = [&](const ThingTemplate *t) -> const std::pair<Real, Real> &
	{
		auto it = scores.find(t);
		if (it != scores.end())
			return it->second;
		const Real se = unitScore(t, expected, army);
		const Real sa = actual.total > 0.0f ? unitScore(t, actual, army) : se;
		return scores[t] = std::make_pair(se, sa);
	};

	// two purchases at a time: a unit (from the production account) and a defense (from the defense account); each is
	// chosen, then saved for
	std::vector<ObjectID> used;		///< (the factories given something this time)
	for (Int lane = 0; lane < 2; ++lane)
	{
		const Bool defenses = lane == 1;
		const Int account = defenses ? RA3AI::ACCOUNT_DEFENSE : RA3AI::ACCOUNT_PRODUCTION;
		Plan &plan = m_plans[lane];
		for (Int bought = 0; bought < 4; ++bought)
		{
			// the plan: still to be made there (else chosen again: also after a while)
			Object *factory = plan.what ? TheGameLogic->findObjectByID(plan.factory) : nullptr;
			if (plan.what)
			{
				Bool ok = factory && now < plan.since + PLAN_PATIENCE;
				if (ok)
				{
					ok = FALSE;
					for (const Option &o : options)
						if (o.factory == factory && o.entry->build == plan.what)
							ok = TRUE;
				}
				if (!ok)
				{
					plan.what = nullptr;
					factory = nullptr;
				}
			}
			if (!plan.what)
			{
				// each state's choice among its options of this lane, then one of the states' at random by their score
				struct Choice
				{
					const Option *option;
					Real weight;
				};
				std::vector<Choice> choices;
				for (size_t i = 0; i < p.buildStates.size(); ++i)
				{
					std::vector<const Option *> mine;
					for (const Option &o : options)
						if (o.state == static_cast<Int>(i) && isDefense(o.entry->build) == defenses &&
						    std::find(used.begin(), used.end(), o.factory->getID()) == used.end())
							mine.push_back(&o);
					if (mine.empty())
						continue;
					Real top[2] = {0.0f, 0.0f};
					for (const Option *o : mine)
					{
						const Int h = o->entry->heuristic;
						if (h == RA3AI::B_BEST_UNIT_EXPECTED || h == RA3AI::B_BEST_UNIT_ACTUAL || h == RA3AI::B_BEST_UNIT_WEIGHTED ||
						    h == RA3AI::B_WORST_UNIT)
						{
							top[0] = std::max(top[0], scoresOf(o->entry->build).first);
							top[1] = std::max(top[1], scoresOf(o->entry->build).second);
						}
					}
					Bool rolled = FALSE;
					Real roll = 0.0f;
					const Option *pick = nullptr;
					Real pickValue = 0.0f;
					for (const Option *o : mine)
					{
						const RA3AI::BuildEntry &e = *o->entry;
						Real v = 0.0f;
						switch (e.heuristic)
						{
							case RA3AI::B_BEST_UNIT_EXPECTED:
								v = top[0] > 0.0f ? scoresOf(e.build).first / top[0] : 0.0f;
								break;
							case RA3AI::B_BEST_UNIT_ACTUAL:
								v = top[1] > 0.0f ? scoresOf(e.build).second / top[1] : 0.0f;
								break;
							case RA3AI::B_BEST_UNIT_WEIGHTED:
							{
								const Real we = e.expectedWeight;
								const Real wa = e.actualWeight * std::min(1.0f, actual.total / std::max(static_cast<Real>(e.sampleSize), 1.0f));
								const Real ve = top[0] > 0.0f ? scoresOf(e.build).first / top[0] : 0.0f;
								const Real va = top[1] > 0.0f ? scoresOf(e.build).second / top[1] : 0.0f;
								v = we + wa > 0.0f ? (we * ve + wa * va) / (we + wa) : ve;
								break;
							}
							case RA3AI::B_WORST_UNIT:
								v = scoresOf(e.build).first > 0.0f ? top[0] / scoresOf(e.build).first : 0.0f;
								break;
							case RA3AI::B_FEWEST_UNIT:
								v = 1.0f / (1.0f + haveOf(e.build) / std::max(e.countModifier, 0.01f));
								break;
							case RA3AI::B_RANDOM_UNIT:
							{
								if (!rolled)
								{
									roll = GameLogicRandomValueReal(0.0f, 1.0f);
									rolled = TRUE;
								}
								// (percentages written "25%" are 0.25; some are written "25")
								const Real lo = e.percentLow > 1.0f ? e.percentLow / 100.0f : e.percentLow;
								const Real hi = e.percentHigh > 1.0f ? e.percentHigh / 100.0f : e.percentHigh;
								v = roll >= lo && roll < hi ? 1.0f : 0.0f;
								break;
							}
							case RA3AI::B_CONSTANT:
								v = e.score;
								break;
							default:
								// (NEEDED_UNIT: what the teams ask for, made for them: makeFor)
								break;
						}
						// (ForceTime: from then on it is made if there is none)
						if (v <= 0.0f && seconds >= e.forceTime && haveOf(e.build) == 0)
							v = 1.0f;
						if (v > pickValue)
						{
							pick = o;
							pickValue = v;
						}
					}
					if (pick)
						choices.push_back({pick, stateScores[i] * (pick->entry->heuristic == RA3AI::B_CONSTANT ? pickValue : 1.0f)});
					// (RA3_AI_SCORES=1: the scores of the state's options, in the report)
					if (showScores && reportFrames())
					{
						AsciiString line;
						for (const Option *o : mine)
						{
							AsciiString one;
							one.format(" %s=%.3g/%.3g", o->entry->build->getName().str(), scoresOf(o->entry->build).first,
							           scoresOf(o->entry->build).second);
							line.concat(one);
						}
						say("%s: %s scores%s", TheNameKeyGenerator->keyToName(m_player->getPlayerNameKey()).str(),
						    p.buildStates[i]->name, line.str());
					}
				}
				if (choices.empty())
					break;
				Real total = 0.0f;
				for (const Choice &c : choices)
					total += c.weight;
				const Choice *chosen = &choices.front();
				if (choices.size() > 1 && total > 0.0f)
				{
					Real r = GameLogicRandomValueReal(0.0f, total);
					for (const Choice &c : choices)
					{
						chosen = &c;
						r -= c.weight;
						if (r <= 0.0f)
							break;
					}
				}
				plan.what = chosen->option->entry->build;
				plan.factory = chosen->option->factory->getID();
				plan.since = now;
				plan.state = p.buildStates[chosen->option->state]->name;
				plan.heuristic = chosen->option->entry->heuristic;
				factory = chosen->option->factory;
			}
			// bought when the money is there
			if (!factory || !produceAt(factory, plan.what, account))
				break;
			used.push_back(factory->getID());
			if (!defenses)
				++units;
			if (reportFrames())
				say("%s: makes %s at %s (%s, %s)", TheNameKeyGenerator->keyToName(m_player->getPlayerNameKey()).str(),
				    plan.what->getName().str(), factory->getTemplate()->getName().str(), plan.state,
				    RA3AI::buildHeuristicName(plan.heuristic));
			plan.what = nullptr;
		}
	}
}
