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

// RA3AIStrategy.cpp -- OpenCNC (R8.5): Red Alert 3's skirmish AI, its strategy: the strategic states' operations, their
// teams and tactics.
//
//   - An operation: a strategic state that is on, against a target its target heuristics find (AITargetingHeuristic;
//     the higher Priority first), with its tactic (the first for the difficulty) and the tactic's teams. A state has at
//     most MaxTargets of them at once; a targetless one (or one without target heuristics) one, at home.
//   - Every second: the operations whose state turned off (EndIfStateTurnsOff) end; those whose target is gone go on
//     against another (EndBehavior RAMPAGE, PICK_NEW_TARGET) or end (DISBAND; RETURN_HOME_AND_DISBAND: its units sent
//     home first); new ones begin.
//   - The teams recruit (AITeamTemplate): its units that the template takes (IncludeKindOf, ExcludeKindOf, its
//     ObjectFilter, the kinds of movement it allows, RequireCanAttackTarget), free or from a team of a lower priority
//     that releases them (ReleaseType: RELEASE_TO_PRIORITY to a higher one, ALWAYS_RELEASE to any, NEVER_RELEASE
//     not), not in combat unless AllowRecruitUnitsInCombat; the nearest first (SortByDistance: to the target, or home);
//     up to MaxUnits. Once its teams have MinUnits each and are strong enough (MinPowerAdvantage: their worth against the
//     enemies' near the target) the operation starts; until then they wait between the base and the target. A started
//     operation's teams take more only with AlwaysRecruit.
//   - The tactics: the attacks (SimpleAttack, DefenseAvoidanceAttack, FlankAttack, SimpleSiege) move to the target
//     fighting what they meet, then attack it; the defenses (StaticDefense, SimpleDefense) guard the target (a building
//     of its own: Distance); ReactiveDefense, RoamingDefense go for the enemies near its buildings; Hunt hunts; NullTactic
//     only keeps its units (the harvesters'). Engineer, the expansions, GarrisonBuilding: R8.7.
//   - The targets: the enemies' (or its own, its allies') structures or units with a vital kind or no forbidden one
//     (VitalKindOf, ForbiddenKindOf; the statuses likewise), on land or on the water (Location), not one another
//     operation has (RequireUniqueTarget: of any state; else of the same); UnderAttackBy: enemies near its buildings
//     (ReactiveDefenseRadius). Sorted (SortType) by the distance from its base, the threat round them (ThreatToGround,
//     ...: the enemies that can attack within ThreatFinderRange: the safest first), at random, or (its own) the nearest
//     to the enemy. HighestPriorityEnemyPlayersOnly: only the enemies it goes for first (EnemySorting<difficulty>: the
//     nearest, all alike, or the strongest; again every EnemyResortingTime), else the others too when they have none.
// ---------------------------------------------------------------------------

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameLogic/RA3AIPlayer.h"

#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/AI.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/LogicRandomValue.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3Construction.h"

#include <algorithm>
#include <cmath>
#include <map>

using RA3AI::reportFrames;
using RA3AI::say;
using RA3AI::distance2;
using RA3AI::radiusOf;
using RA3AI::worthOf;

namespace
{

const UnsignedInt STRATEGY_FRAMES = LOGICFRAMES_PER_SECOND;	///< how often the strategy is looked at
const Real GATHER_DISTANCE = 450.0f;		///< a team gets together this far from its base, towards the target
const Real ARRIVED = 250.0f;				///< an attack is at its target this near (and the target's size)
const Real THREAT_RANGE = 800.0f;			///< the enemies a team's strength is held against: this near the target

/// how a unit moves (AITeamTemplate's AllowedLocomotorTypes): in the air, on land and water, on the water, on land
Int movesOf(const Object *o)
{
	if (o->isKindOf(KINDOF_AIRCRAFT))
		return RA3AI::MOVES_AIR;
	Bool land = FALSE, water = FALSE;
	AIUpdateModuleData *ai = const_cast<ThingTemplate *>(o->getTemplate())->friend_getAIModuleInfo();
	const LocomotorTemplateVector *locos = ai ? ai->findLocomotorTemplateVector(LOCOMOTORSET_NORMAL) : nullptr;
	if (locos)
		for (const LocomotorTemplate *l : *locos)
		{
			land = land || (l->getSurfaceMask() & LOCOMOTORSURFACE_GROUND) != 0;
			water = water || (l->getSurfaceMask() & LOCOMOTORSURFACE_WATER) != 0;
		}
	return land && water ? RA3AI::MOVES_AMPHIBIOUS : water ? RA3AI::MOVES_WATER : RA3AI::MOVES_LAND;
}

/// a side's MCV (or expander: a Sputnik, an outpost, a refinery's nanocore), as the ArmyDefinitions say
Bool isArmyThing(const ThingTemplate *t, Bool mcv)
{
	for (const char *side : {"Allies", "Soviet", "Japan"})
		if (const RA3AI::Army *a = RA3AI::army(side))
			if (RA3AI::same(t, mcv ? a->mcv : a->expander))
				return TRUE;
	return FALSE;
}

Bool onWater(const Coord3D &at)
{
	return TheTerrainLogic && TheTerrainLogic->isUnderwater(at.x, at.y);
}

Bool isAttack(Int kind)
{
	return kind == RA3AI::TK_SIMPLE_ATTACK || kind == RA3AI::TK_FLANK_ATTACK || kind == RA3AI::TK_DEFENSE_AVOIDANCE_ATTACK ||
	       kind == RA3AI::TK_SIMPLE_SIEGE;
}

/// a tactic carried out here (the others: R8.7)
Bool isDone(Int kind)
{
	return isAttack(kind) || kind == RA3AI::TK_STATIC_DEFENSE || kind == RA3AI::TK_SIMPLE_DEFENSE ||
	       kind == RA3AI::TK_REACTIVE_DEFENSE || kind == RA3AI::TK_ROAMING_DEFENSE || kind == RA3AI::TK_HUNT ||
	       kind == RA3AI::TK_NULL;
}

} // namespace

//-------------------------------------------------------------------------------------------------
Bool RA3AIPlayer::baseOf( const Player *p, Coord3D &pos ) const
{
	const Object *first = nullptr;
	for (const Seen &s : m_seen)
	{
		if (s.obj->getControllingPlayer() != p || !s.obj->isKindOf(KINDOF_STRUCTURE))
			continue;
		if (RA3ConstructionQueue::of(s.obj))
		{
			pos = *s.obj->getPosition();
			return TRUE;
		}
		if (!first)
			first = s.obj;
	}
	if (!first)
		return FALSE;
	pos = *first->getPosition();
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3AIPlayer::sortEnemies()
{
	// the enemy players that have something; by the personality's sorting for the difficulty
	Coord3D home;
	const Bool haveHome = baseCenter(home);
	struct Enemy
	{
		Int index;
		Real distance;
		Real strength;
	};
	std::vector<Enemy> enemies;
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
	{
		Player *p = ThePlayerList->getNthPlayer(i);
		if (!p || p == m_player || !p->isPlayerActive() || m_player->getRelationship(p->getDefaultTeam()) != ENEMIES)
			continue;
		Coord3D base;
		if (!baseOf(p, base))
			continue;
		Real strength = 0.0f;
		for (const Seen &s : m_seen)
			if (s.obj->getControllingPlayer() == p && s.obj->isKindOf(KINDOF_CAN_ATTACK))
				strength += worthOf(s.obj);
		enemies.push_back({p->getPlayerIndex(), haveHome ? sqrtf(distance2(base, home)) : 0.0f, strength});
	}
	static const char *const FIELDS[] = {"EnemySortingEasyDifficulty", "EnemySortingMediumDifficulty",
	                                     "EnemySortingHardDifficulty", "EnemySortingBrutalDifficulty"};
	const char *how = m_level >= 0 && m_level < 4 ? m_personality->view.enumName(FIELDS[m_level]) : "";
	const Bool strongest = strstr(how, "Strongest") != nullptr;
	const Bool flat = strcmp(how, "Flat") == 0;
	const Bool ties = strstr(how, "AllowTies") != nullptr;
	std::stable_sort(enemies.begin(), enemies.end(), [strongest](const Enemy &a, const Enemy &b) {
		if (strongest)
			return a.strength != b.strength ? a.strength > b.strength : a.index < b.index;
		return a.distance != b.distance ? a.distance < b.distance : a.index < b.index;
	});
	m_enemies.clear();
	for (const Enemy &e : enemies)
		m_enemies.push_back(e.index);
	// the first: all (Flat), the first alone (..._BreakTies), the first and those as near / as strong (..._AllowTies)
	m_primaryEnemies = flat ? static_cast<Int>(enemies.size()) : enemies.empty() ? 0 : 1;
	if (ties && !flat)
		while (m_primaryEnemies < static_cast<Int>(enemies.size()) &&
		       (strongest ? enemies[m_primaryEnemies].strength == enemies[0].strength
		                  : enemies[m_primaryEnemies].distance == enemies[0].distance))
			++m_primaryEnemies;
}

//-------------------------------------------------------------------------------------------------
void RA3AIPlayer::findTargets( const RA3AI::TargetDef &def, std::vector<Object *> &out, size_t want,
                               const std::vector<ObjectID> &used )
{
	out.clear();
	Coord3D home;
	if (def.impossible || !baseCenter(home))
		return;
	const Bool enemy = def.kind == RA3AI::T_ENEMY_STRUCTURE || def.kind == RA3AI::T_ENEMY_UNIT || def.kind == RA3AI::T_UNDER_ATTACK_BY ||
	                   def.kind == RA3AI::T_ENEMY_UNIT_SHORE || def.kind == RA3AI::T_ENEMY_STRUCTURE_SHORE;
	const Bool friendly = def.kind == RA3AI::T_FRIENDLY_STRUCTURE || def.kind == RA3AI::T_FRIENDLY_UNIT;
	if (!enemy && !friendly)
		return;		// (the others: R8.7, or none in a skirmish)
	const Bool structures = def.kind == RA3AI::T_ENEMY_STRUCTURE || def.kind == RA3AI::T_FRIENDLY_STRUCTURE ||
	                        def.kind == RA3AI::T_ENEMY_STRUCTURE_SHORE;
	const Bool units = def.kind == RA3AI::T_ENEMY_UNIT || def.kind == RA3AI::T_FRIENDLY_UNIT || def.kind == RA3AI::T_ENEMY_UNIT_SHORE;
	const Int relationships = def.relationships ? def.relationships : friendly ? 8 : 2;
	const Real reactive = m_personality->view.real("ReactiveDefenseRadius", 1200.0f);
	struct Found
	{
		Object *obj;
		Real key;
		Real distance;
	};
	auto search = [&](Bool primaryOnly, std::vector<Found> &found)
	{
		for (const Seen &s : m_seen)
		{
			if (!(s.relation & relationships))
				continue;
			Object *o = s.obj;
			if (o->isEffectivelyDead() || o->isKindOf(KINDOF_PROJECTILE) || !o->isKindOf(KINDOF_SELECTABLE))
				continue;
			if ((structures && !o->isKindOf(KINDOF_STRUCTURE)) || (units && o->isKindOf(KINDOF_STRUCTURE)))
				continue;
			// all the vital kinds, none of the forbidden ones (likewise the statuses)
			if (!o->getTemplate()->isKindOfMulti(def.vital, def.forbidden))
				continue;
			if ((def.vitalStatus.any() && !o->getStatusBits().testForAll(def.vitalStatus)) ||
			    (def.forbiddenStatus.any() && o->getStatusBits().testForAny(def.forbiddenStatus)))
				continue;
			if ((def.vitalMCV && !isArmyThing(o->getTemplate(), TRUE)) || (def.vitalExpander && !isArmyThing(o->getTemplate(), FALSE)))
				continue;
			if ((def.location & (onWater(*o->getPosition()) ? RA3AI::LOCATION_WATER : RA3AI::LOCATION_LAND)) == 0)
				continue;
			if (def.kind == RA3AI::T_UNDER_ATTACK_BY && (!o->isKindOf(KINDOF_CAN_ATTACK) || s.nearBase > reactive))
				continue;
			if (std::find(used.begin(), used.end(), o->getID()) != used.end())
				continue;
			if (primaryOnly && s.relation == 2)
			{
				const Player *owner = o->getControllingPlayer();
				Bool first = FALSE;
				for (Int k = 0; owner && k < m_primaryEnemies && k < static_cast<Int>(m_enemies.size()); ++k)
					first = first || m_enemies[k] == owner->getPlayerIndex();
				if (!first)
					continue;
			}
			found.push_back({o, 0.0f, distance2(*o->getPosition(), home)});
		}
	};
	std::vector<Found> found;
	search(enemy && def.primaryEnemiesOnly && m_primaryEnemies > 0, found);
	if (found.empty() && enemy && !def.primaryEnemiesOnly && m_primaryEnemies > 0)
		search(FALSE, found);
	if (found.empty())
		return;
	// the sort
	switch (def.sort)
	{
		case RA3AI::SORT_THREAT_TO_GROUND:
		case RA3AI::SORT_THREAT_TO_AIR:
		case RA3AI::SORT_THREAT_TO_WATER:
		{
			// the worth of what can attack (for the target's side) round it: the safest first
			const Real r2 = def.threatRange * def.threatRange;
			for (Found &f : found)
				for (const Seen &s : m_seen)
					if (s.relation == (enemy ? 2 : 8) && s.obj->isKindOf(KINDOF_CAN_ATTACK) && distance2(*s.obj->getPosition(), *f.obj->getPosition()) <= r2)
					{
						const Bool air = s.obj->isKindOf(KINDOF_AIRCRAFT);
						if (def.sort == RA3AI::SORT_THREAT_TO_AIR || !air || def.sort == RA3AI::SORT_THREAT_TO_GROUND)
							f.key += worthOf(s.obj);
					}
			break;
		}
		case RA3AI::SORT_RANDOM:
			for (Found &f : found)
				f.key = GameLogicRandomValueReal(0.0f, 1.0f);
			break;
		case RA3AI::SORT_CLOSEST_TO_ENEMY:
		{
			for (Found &f : found)
			{
				Real best = -1.0f;
				for (const Seen &s : m_seen)
					if (s.relation == 2 && (s.obj->isKindOf(KINDOF_STRUCTURE) || s.obj->isKindOf(KINDOF_CAN_ATTACK)))
					{
						const Real d = distance2(*s.obj->getPosition(), *f.obj->getPosition());
						if (best < 0.0f || d < best)
							best = d;
					}
				f.key = best < 0.0f ? f.distance : best;
			}
			break;
		}
		default:
			for (Found &f : found)
				f.key = f.distance;
			break;
	}
	std::stable_sort(found.begin(), found.end(), [](const Found &a, const Found &b) {
		if (a.key != b.key)
			return a.key < b.key;
		if (a.distance != b.distance)
			return a.distance < b.distance;
		return a.obj->getID() < b.obj->getID();
	});
	for (size_t k = 0; k < found.size() && out.size() < want; ++k)
		out.push_back(found[k].obj);
}

//-------------------------------------------------------------------------------------------------
Bool RA3AIPlayer::teamTakes( const RA3AI::TeamDef &team, const Object *unit, const Object *target ) const
{
	if (unit->isEffectivelyDead() || unit->isKindOf(KINDOF_STRUCTURE) || unit->isKindOf(KINDOF_PROJECTILE) || !unit->getAI() ||
	    unit->getControllingPlayer() != m_player || unit->isDisabled())
		return FALSE;
	if (team.include.any() && !unit->isAnyKindOf(team.include))
		return FALSE;
	if (team.exclude.any() && unit->isAnyKindOf(team.exclude))
		return FALSE;
	// (an MCV, a nanocore, a contained unit: not a team's)
	if (RA3AI::unpacksOf(unit->getTemplate()).building || unit->getContainedBy())
		return FALSE;
	if (team.filter.isSet() && !team.filter.matches(unit, m_player))
		return FALSE;
	if (!(team.moves & movesOf(unit)))
		return FALSE;
	if (team.requireCanAttack && target &&
	    unit->getAbleToAttackSpecificObject(ATTACK_NEW_TARGET, target, CMD_FROM_AI) == ATTACKRESULT_NOT_POSSIBLE)
		return FALSE;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3AIPlayer::endOperation( size_t i, Bool home )
{
	Operation &op = m_ops[i];
	Coord3D base;
	const Bool haveBase = baseCenter(base);
	for (Team &t : op.teams)
		for (ObjectID id : t.members)
		{
			Object *o = TheGameLogic->findObjectByID(id);
			AIUpdateInterface *ai = o ? o->getAI() : nullptr;
			if (!ai)
				continue;
			if (home && haveBase)
				ai->aiMoveToPosition(&base, CMD_FROM_AI);
		}
	if (reportFrames())
		say("%s: %s ends", TheNameKeyGenerator->keyToName(m_player->getPlayerNameKey()).str(),
		    m_personality->strategicStates[op.state]->name);
	m_ops.erase(m_ops.begin() + i);
}

//-------------------------------------------------------------------------------------------------
void RA3AIPlayer::orderMember( Object *unit, size_t i, Bool started )
{
	const Operation &op = m_ops[i];
	const RA3AI::TacticDef &tac = m_personality->strategicStates[op.state]->tactics[op.tactic];
	AIUpdateInterface *ai = unit->getAI();
	if (!ai || tac.kind == RA3AI::TK_NULL)
		return;
	Coord3D home;
	if (!baseCenter(home))
		home = *unit->getPosition();
	Object *target = op.target != INVALID_ID ? TheGameLogic->findObjectByID(op.target) : nullptr;
	const Coord3D &at = target ? *target->getPosition() : op.at;
	if (isAttack(tac.kind))
	{
		if (!started)
		{
			// (waiting for the team: between the base and the target)
			Coord3D gather = home;
			const Real dx = at.x - home.x, dy = at.y - home.y, d = sqrtf(dx * dx + dy * dy);
			if (d > GATHER_DISTANCE)
			{
				gather.x += dx / d * GATHER_DISTANCE;
				gather.y += dy / d * GATHER_DISTANCE;
			}
			gather.z = TheTerrainLogic->getGroundHeight(gather.x, gather.y);
			if (distance2(*unit->getPosition(), gather) > 150.0f * 150.0f)
				ai->aiMoveToPosition(&gather, CMD_FROM_AI);
			return;
		}
		// there: the target itself (the units do not go for a building that does not fight back by themselves)
		const Real reach = ARRIVED + (target ? radiusOf(target) : 0.0f);
		if (target && distance2(*unit->getPosition(), at) <= reach * reach &&
		    unit->getAbleToAttackSpecificObject(ATTACK_NEW_TARGET, target, CMD_FROM_AI) != ATTACKRESULT_NOT_POSSIBLE)
			ai->aiAttackObject(target, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
		else
		{
			Coord3D go = at;
			go.z = TheTerrainLogic->getGroundHeight(go.x, go.y);
			ai->aiAttackMoveToPosition(&go, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
		}
		return;
	}
	switch (tac.kind)
	{
		case RA3AI::TK_STATIC_DEFENSE:
		case RA3AI::TK_SIMPLE_DEFENSE:
		{
			// near the target (its own building, unit): within Distance of it
			Coord3D guard = at;
			if (distance2(*unit->getPosition(), guard) > tac.distance * tac.distance)
			{
				guard.z = TheTerrainLogic->getGroundHeight(guard.x, guard.y);
				ai->aiAttackMoveToPosition(&guard, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
			}
			else
				ai->aiGuardPosition(&guard, GUARDMODE_NORMAL, CMD_FROM_AI);
			break;
		}
		case RA3AI::TK_REACTIVE_DEFENSE:
		case RA3AI::TK_ROAMING_DEFENSE:
		{
			// the nearest enemy that can attack near its buildings; none: home
			const Real reactive = m_personality->view.real("ReactiveDefenseRadius", 1200.0f);
			const Object *best = nullptr;
			Real bestD = 0.0f;
			for (const Seen &s : m_seen)
				if (s.relation == 2 && s.obj->isKindOf(KINDOF_CAN_ATTACK) && s.nearBase <= reactive)
				{
					const Real d = distance2(*s.obj->getPosition(), *unit->getPosition());
					if (!best || d < bestD)
					{
						best = s.obj;
						bestD = d;
					}
				}
			Coord3D go = best ? *best->getPosition() : home;
			go.z = TheTerrainLogic->getGroundHeight(go.x, go.y);
			ai->aiAttackMoveToPosition(&go, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
			break;
		}
		case RA3AI::TK_HUNT:
			ai->aiHunt(CMD_FROM_AI);
			break;
		default:
			break;
	}
}

//-------------------------------------------------------------------------------------------------
void RA3AIPlayer::updateStrategy()
{
	const UnsignedInt now = TheGameLogic->getFrame();
	if (now < m_nextStrategy)
		return;
	m_nextStrategy = now + STRATEGY_FRAMES;
	look();
	const RA3AI::Personality &p = *m_personality;
	if (now >= m_nextEnemySort)
	{
		sortEnemies();
		m_nextEnemySort = now + static_cast<UnsignedInt>(p.view.real("EnemyResortingTime", 15.0f) * LOGICFRAMES_PER_SECOND);
	}
	Coord3D home;
	if (!baseCenter(home))
		return;
	const char *me = TheNameKeyGenerator->keyToName(m_player->getPlayerNameKey()).str();

	// the operations that end, or go on against another target
	auto targetsUsed = [&](Int state, Bool unique)
	{
		std::vector<ObjectID> used;
		for (const Operation &op : m_ops)
			if ((unique || op.state == state) && op.target != INVALID_ID)
				used.push_back(op.target);
		return used;
	};
	auto newTarget = [&](Int state) -> Object *
	{
		const RA3AI::StateDef &st = *p.strategicStates[state];
		std::vector<Object *> found;
		for (const RA3AI::StateDef::Target &t : st.targets)
		{
			findTargets(*t.def, found, 1, targetsUsed(state, t.def->unique));
			if (!found.empty())
				return found.front();
		}
		return nullptr;
	};
	for (size_t i = m_ops.size(); i-- > 0;)
	{
		Operation &op = m_ops[i];
		if (op.state < 0 || op.state >= static_cast<Int>(p.strategicStates.size()) ||
		    op.tactic >= static_cast<Int>(p.strategicStates[op.state]->tactics.size()))
		{
			m_ops.erase(m_ops.begin() + i);
			continue;
		}
		const RA3AI::TacticDef &tac = p.strategicStates[op.state]->tactics[op.tactic];
		if (!m_strategicOn[op.state] && tac.endIfStateTurnsOff)
		{
			endOperation(i, FALSE);
			continue;
		}
		// (its units: still there, still its)
		for (Team &t : op.teams)
			for (size_t k = t.members.size(); k-- > 0;)
			{
				const Object *o = TheGameLogic->findObjectByID(t.members[k]);
				if (!o || o->isEffectivelyDead() || o->getControllingPlayer() != m_player)
					t.members.erase(t.members.begin() + k);
			}
		if (op.target == INVALID_ID)
			continue;
		const Object *target = TheGameLogic->findObjectByID(op.target);
		Bool gone = !target || target->isEffectivelyDead();
		if (!gone && !tac.targetless)
		{
			// (an enemy's that is not an enemy's any more: a building captured, sold)
			const RA3AI::StateDef &st = *p.strategicStates[op.state];
			const Bool enemyTarget = !st.targets.empty() && st.targets.front().def->kind != RA3AI::T_FRIENDLY_STRUCTURE &&
			                         st.targets.front().def->kind != RA3AI::T_FRIENDLY_UNIT;
			const Bool isEnemy = target->getTeam() && m_player->getRelationship(target->getTeam()) == ENEMIES;
			gone = enemyTarget ? !isEnemy : target->getControllingPlayer() != m_player && !(target->getTeam() &&
			       m_player->getRelationship(target->getTeam()) == ALLIES);
		}
		if (!gone)
			continue;
		if (tac.end == RA3AI::TE_RAMPAGE || tac.end == RA3AI::TE_PICK_NEW_TARGET)
		{
			op.target = INVALID_ID;
			if (Object *next = newTarget(op.state))
			{
				op.target = next->getID();
				op.at = *next->getPosition();
				op.next = now;
				for (const Team &t : op.teams)
					for (ObjectID id : t.members)
						if (Object *o = TheGameLogic->findObjectByID(id))
							orderMember(o, i, op.started);
				continue;
			}
		}
		endOperation(i, tac.end == RA3AI::TE_RETURN_HOME_AND_DISBAND);
	}

	// new operations
	for (size_t i = 0; i < p.strategicStates.size(); ++i)
	{
		if (!m_strategicOn[i])
			continue;
		const RA3AI::StateDef &st = *p.strategicStates[i];
		Int tactic = -1;
		for (size_t k = 0; k < st.tactics.size() && tactic < 0; ++k)
			if (st.tactics[k].difficulties & (1 << m_level))
				tactic = static_cast<Int>(k);
		if (tactic < 0 || !isDone(st.tactics[tactic].kind))
			continue;
		const RA3AI::TacticDef &tac = st.tactics[tactic];
		Int count = 0;
		for (const Operation &op : m_ops)
			count += op.state == static_cast<Int>(i) ? 1 : 0;
		const Bool targetless = tac.targetless || st.targets.empty();
		const Int most = targetless ? 1 : std::max(st.maxTargets, 1);
		while (count < most)
		{
			Operation op;
			op.state = static_cast<Int>(i);
			op.tactic = tactic;
			op.target = INVALID_ID;
			op.at = home;
			op.started = FALSE;
			op.since = now;
			op.next = now;
			if (!targetless)
			{
				Object *t = newTarget(static_cast<Int>(i));
				if (!t)
					break;
				op.target = t->getID();
				op.at = *t->getPosition();
			}
			for (size_t k = 0; k < tac.teams.size(); ++k)
				if (!tac.teams[k].baseDefenseTeam)
					op.teams.push_back({static_cast<Int>(k), {}});
			if (op.teams.empty())
				break;
			m_ops.push_back(op);
			++count;
			if (reportFrames() && tac.kind != RA3AI::TK_NULL)
			{
				const Object *t = TheGameLogic->findObjectByID(op.target);
				say("%s: %s (%s) against %s", me, st.name, tac.name, t ? t->getTemplate()->getName().str() : "-");
			}
		}
	}

	// the teams take their units: the higher priority first, then the older
	struct Member
	{
		Int op;
		Int team;
	};
	std::map<ObjectID, Member> membership;
	for (size_t i = 0; i < m_ops.size(); ++i)
		for (size_t t = 0; t < m_ops[i].teams.size(); ++t)
			for (ObjectID id : m_ops[i].teams[t].members)
				membership[id] = {static_cast<Int>(i), static_cast<Int>(t)};
	auto teamDef = [&](Int op, Int team) -> const RA3AI::TeamDef &
	{
		const Operation &o = m_ops[op];
		return p.strategicStates[o.state]->tactics[o.tactic].teams[o.teams[team].def];
	};
	std::vector<std::pair<Int, Int>> order;	// (op, team)
	for (size_t i = 0; i < m_ops.size(); ++i)
		for (size_t t = 0; t < m_ops[i].teams.size(); ++t)
			order.push_back({static_cast<Int>(i), static_cast<Int>(t)});
	std::stable_sort(order.begin(), order.end(), [&](const std::pair<Int, Int> &a, const std::pair<Int, Int> &b) {
		const Int pa = teamDef(a.first, a.second).priority, pb = teamDef(b.first, b.second).priority;
		if (pa != pb)
			return pa > pb;
		return m_ops[a.first].since < m_ops[b.first].since;
	});
	std::vector<Object *> units;
	for (const Seen &s : m_seen)
		if (s.relation == 8 && !s.obj->isKindOf(KINDOF_STRUCTURE) && s.obj->getAI() && !s.obj->isKindOf(KINDOF_PROJECTILE))
			units.push_back(s.obj);
	for (const std::pair<Int, Int> &ot : order)
	{
		Operation &op = m_ops[ot.first];
		Team &team = op.teams[ot.second];
		const RA3AI::TeamDef &def = teamDef(ot.first, ot.second);
		if (op.started && !def.alwaysRecruit)
			continue;
		const Int room = def.maxUnits < 0 ? 9999 : def.maxUnits - static_cast<Int>(team.members.size());
		if (room <= 0)
			continue;
		Object *target = op.target != INVALID_ID ? TheGameLogic->findObjectByID(op.target) : nullptr;
		const Coord3D &from = def.sortFromHome ? home : op.at;
		std::vector<std::pair<Real, Object *>> candidates;
		for (Object *u : units)
		{
			auto m = membership.find(u->getID());
			if (m != membership.end())
			{
				// in a team: of a lower priority that lets it go (ReleaseType), not its own operation's
				if (m->second.op == ot.first)
					continue;
				const RA3AI::TeamDef &other = teamDef(m->second.op, m->second.team);
				if (other.release == RA3AI::TR_NEVER || (other.release == RA3AI::TR_TO_PRIORITY && other.priority >= def.priority) ||
				    (other.release == RA3AI::TR_ALWAYS && other.priority > def.priority))
					continue;
			}
			// (fighting: only for a team that takes those)
			if (!def.recruitInCombat && u->getAI()->isAttacking())
				continue;
			if (!teamTakes(def, u, target))
				continue;
			candidates.push_back({def.sortByDistance ? distance2(*u->getPosition(), from) : 0.0f, u});
		}
		std::stable_sort(candidates.begin(), candidates.end(), [](const std::pair<Real, Object *> &a, const std::pair<Real, Object *> &b) {
			return a.first != b.first ? a.first < b.first : a.second->getID() < b.second->getID();
		});
		for (Int k = 0; k < room && k < static_cast<Int>(candidates.size()); ++k)
		{
			Object *u = candidates[k].second;
			auto m = membership.find(u->getID());
			if (m != membership.end())
			{
				std::vector<ObjectID> &was = m_ops[m->second.op].teams[m->second.team].members;
				was.erase(std::remove(was.begin(), was.end(), u->getID()), was.end());
			}
			team.members.push_back(u->getID());
			membership[u->getID()] = {ot.first, ot.second};
			// (its orders: at once)
			orderMember(u, static_cast<size_t>(ot.first), op.started);
		}
	}

	// the tactics
	for (size_t i = 0; i < m_ops.size(); ++i)
	{
		Operation &op = m_ops[i];
		const RA3AI::TacticDef &tac = p.strategicStates[op.state]->tactics[op.tactic];
		if (tac.kind == RA3AI::TK_NULL || now < op.next)
			continue;
		op.next = now + std::max(static_cast<UnsignedInt>(tac.updateTime * LOGICFRAMES_PER_SECOND), STRATEGY_FRAMES);
		if (!op.started)
		{
			// together: each team MinUnits, strong enough against the enemies near the target
			Bool ready = TRUE;
			Real mine = 0.0f;
			Real least = -1.0f;
			for (const Team &t : op.teams)
			{
				const RA3AI::TeamDef &def = tac.teams[t.def];
				ready = ready && static_cast<Int>(t.members.size()) >= def.minUnits;
				for (ObjectID id : t.members)
					if (const Object *o = TheGameLogic->findObjectByID(id))
						mine += worthOf(o);
				if (def.minPowerAdvantage >= 0.0f)
					least = std::max(least, def.minPowerAdvantage);
			}
			if (ready && least >= 0.0f)
			{
				Real theirs = 0.0f;
				for (const Seen &s : m_seen)
					if (s.relation == 2 && s.obj->isKindOf(KINDOF_CAN_ATTACK) && distance2(*s.obj->getPosition(), op.at) <= THREAT_RANGE * THREAT_RANGE)
						theirs += worthOf(s.obj);
				ready = theirs <= 0.0f || mine / theirs >= least;
			}
			if (ready)
			{
				op.started = TRUE;
				if (reportFrames())
				{
					Int n = 0;
					for (const Team &t : op.teams)
						n += static_cast<Int>(t.members.size());
					const Object *t = TheGameLogic->findObjectByID(op.target);
					say("%s: %s goes (%d units, worth %.0f) against %s", me, p.strategicStates[op.state]->name, n, mine,
					    t ? t->getTemplate()->getName().str() : "-");
				}
			}
		}
		// the orders: to those that are idle (the others are doing them)
		for (const Team &t : op.teams)
			for (ObjectID id : t.members)
			{
				Object *o = TheGameLogic->findObjectByID(id);
				if (o && o->getAI() && o->getAI()->isIdle())
					orderMember(o, i, op.started);
			}
	}
}
