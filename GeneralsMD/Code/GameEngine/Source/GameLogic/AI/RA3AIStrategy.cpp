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
//     home first); new ones begin. (R8.9) A RAMPAGE attack goes on at the enemy nearest its units first (within
//     RAMPAGE_RADIUS, a building or one that can attack, that one of them can attack); none: by its heuristics.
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
//     only keeps its units (the harvesters'). (R8.7) Engineer: its engineers get into the target (a tech building: taken),
//     the others guard it; SimpleExpansion, ExactExpansion: its expander (a Sputnik, a Prospector, a refinery's
//     nanocore) is told to unpack by the target ore mine (an outpost within Distance of it, a refinery as one is put by a
//     mine), the others guard it; GarrisonBuilding: its infantry get into the target. Each is over when that is done
//     (or cannot be): the building taken, the expander unpacked (TimeSinceLastExpansion from then) or lost, all in.
//   - (R8.6) CreateUnits: a team's units of those kinds, counted in its MinUnits and MaxUnits (room is kept for those it
//     lacks); it takes them whatever its template says, and has them made (one at a time of each, at a factory that can)
//     when it lacks them; a free one of a kind a team lacks is that team's. It does without those no factory of its could
//     make.
//   - (R8.6) Transports (UseTransports): an attack whose team has transports and units that can get in, made to have
//     them (CreateUnits) or with no way on land to the enemy (an island map): the transports come to the passengers (on
//     land), they get in (at most BOARD_FRAMES), the transports take them to the target and let them out there (at most
//     CARRY_FRAMES), then the tactic as for the others.
//   - The targets: the enemies' (or its own, its allies') structures or units with a vital kind or no forbidden one
//     (VitalKindOf, ForbiddenKindOf; the statuses likewise), on land or on the water (Location), not one another
//     operation has (RequireUniqueTarget: of any state; else of the same); UnderAttackBy: enemies near its buildings
//     (ReactiveDefenseRadius). Sorted (SortType) by the distance from its base, the threat round them (ThreatToGround,
//     ...: the enemies that can attack within ThreatFinderRange: the safest first), at random, or (its own) the nearest
//     to the enemy. HighestPriorityEnemyPlayersOnly: only the enemies it goes for first (EnemySorting<difficulty>: the
//     nearest, all alike, or the strongest; again every EnemyResortingTime), else the others too when they have none.
//     (R8.7) TechBuilding: no one's tech buildings; Expansion (and an expansion's UnpackBuildingPlacement): ore mines no one
//     has a refinery at, with no building of its or its allies' within ResourceNodeSearchRadius; NeutralGarrison,
//     EnemyGarrison, Husk; within SearchRange of home, MinDistanceFromEnemy from the enemies. Not walls. MaxRunningCopies.
// ---------------------------------------------------------------------------

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/PerfStats.h"


#include "GameLogic/RA3CollectState.h"
#include "GameLogic/RA3AIPlayer.h"
#include "GameLogic/RA3AIBuild.h"

#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/Team.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/AI.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/RA3LocomotorTemplate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/LogicRandomValue.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Scripts.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/RA3OpenContain.h"
#include "GameLogic/Module/RA3ConstructionQueue.h"
#include "GameLogic/Module/RA3WallPiece.h"
#include "GameLogic/Module/RA3SpecialPowerModule.h"
#include "GameLogic/Module/RA3SpecialAbilityUpdate.h"	// (e19_exp) lastFailedAt

#include <algorithm>
#include <cmath>
#include <map>
#include "GameLogic/RA3Orders.h"	// (S2) commands to units go through here
#include "Common/OpenCNCRules.h"	// (e16_ai) rules 4
#include "Common/LogicSwitch.h"	// (e16_ai) GGC_LOGIC_ENV
#include "Common/SageGame.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"	// (e16_ai) IMMOBILE / IMMOBILE_ALLOW_ROTATE
#include "GameLogic/RA3Pathfinder.h"	// (rules 4, E148 12-04: RA3Pathfinder::ra3Rules4Game)
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"

using RA3AI::reportFrames;
using RA3AI::say;
using RA3AI::distance2;
using RA3AI::radiusOf;
using RA3AI::worthOf;

namespace
{

#define STRATEGY_FRAMES ((UnsignedInt)(LOGICFRAMES_PER_SECOND))	///< how often the strategy is looked at
const Real GATHER_DISTANCE = 450.0f;		///< a team gets together this far from its base, towards the target
const Real ARRIVED = 250.0f;				///< an attack is at its target this near (and the target's size)
const Real THREAT_RANGE = 800.0f;			///< the enemies a team's strength is held against: this near the target
#define BOARD_FRAMES ((UnsignedInt)(LOGICFRAMES_PER_SECOND * 30))	///< (R8.6) the passengers get in for at most this long
#define CARRY_FRAMES ((UnsignedInt)(LOGICFRAMES_PER_SECOND * 150))	///< (R8.6) the transports let them out by this time at the latest
const Real RAMPAGE_RADIUS = 800.0f;			///< (R8.9) a rampage goes on at the enemy this near its units

/// how a unit moves (AITeamTemplate's AllowedLocomotorTypes): in the air, on land and water, on the water, on land
Int movesOf(const Object *o)
{
	if (o->isKindOf(KINDOF_AIRCRAFT))
		return RA3AI::MOVES_AIR;
	Bool land = FALSE, water = FALSE;
	AIUpdateModuleData *ai = const_cast<ThingTemplate *>(o->getTemplate())->friend_getAIModuleInfo();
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
Bool isExpansion(Int kind)
{
	return kind == RA3AI::TK_SIMPLE_EXPANSION || kind == RA3AI::TK_EXACT_EXPANSION;
}

Bool isDone(Int kind)
{
	return isAttack(kind) || kind == RA3AI::TK_STATIC_DEFENSE || kind == RA3AI::TK_SIMPLE_DEFENSE ||
	       kind == RA3AI::TK_REACTIVE_DEFENSE || kind == RA3AI::TK_ROAMING_DEFENSE || kind == RA3AI::TK_HUNT ||
	       kind == RA3AI::TK_NULL || kind == RA3AI::TK_ENGINEER || isExpansion(kind) || kind == RA3AI::TK_GARRISON_BUILDING ||
	       (RA3AI::campaignSkirmishAINew() && kind == RA3AI::TK_SCRIPTED);
}

/// (R8.7) a target no one has (a tech building, a building no one is in, a husk: neutral)
Bool neutralKind(Int kind)
{
	return kind == RA3AI::T_TECH_BUILDING || kind == RA3AI::T_NEUTRAL_GARRISON || kind == RA3AI::T_HUSK;
}

/// (R8.7) an engineer for that building: one it takes to capture it (RA3EngineerContain)
Bool capturesIt(const Object *unit, const Object *target)
{
	const ContainModuleInterface *c = target ? target->getContainFor(unit, TRUE) : nullptr;
	return c && RA3OpenContain::isEngineerContain(c) && c->isValidContainerFor(unit, TRUE);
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
	if (RA3AI::enemyPrioNew() && m_ra3ScriptedEnemyOverride)
	{
		ra3EnemyTable(FALSE);
		ra3SyncScriptedPriorities();
		return;
	}
	if (RA3AI::campaignSkirmishAINew() && m_ra3ScriptedEnemyOverride)
	{
		// Preserve scripted priorities (SKIRMISH_AI_SET_ENEMY_PLAYER_PRIORITY / SET_FAVORED_ENEMY), pruning only dead/inactive players
		struct Entry { Int player; Int prio; };
		std::vector<Entry> active;
		for (const auto &kv : m_scriptedEnemyPriorities)
		{
			if (kv.second <= 0)
				continue;
			Player *p = ThePlayerList ? ThePlayerList->getNthPlayer(kv.first) : nullptr;
			if (!p || p == m_player || !p->isPlayerActive() || p->isPlayerDead() || p == ThePlayerList->getNeutralPlayer())
				continue;
			active.push_back({kv.first, kv.second});
		}
		std::stable_sort(active.begin(), active.end(), [](const Entry &a, const Entry &b) {
			return a.prio != b.prio ? a.prio > b.prio : a.player < b.player;
		});
		m_enemies.clear();
		for (const Entry &e : active)
			m_enemies.push_back(e.player);
		m_primaryEnemies = 0;
		if (!active.empty())
		{
			const Int top = active.front().prio;
			while (m_primaryEnemies < static_cast<Int>(active.size()) && active[m_primaryEnemies].prio == top)
				++m_primaryEnemies;
		}
		return;
	}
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
	static const char *const MODES[] = {"NearestFirst_AllowTies", "NearestFirst_BreakTies", "Flat", "StrongestFirst_AllowTies",
	                                    "StrongestFirst_BreakTies"};
	if (RA3AI::enemyPrioNew() && m_campaignMode)	// (one mode for both tables)
		how = MODES[m_ra3EnemyMode >= 0 && m_ra3EnemyMode < 5 ? m_ra3EnemyMode : 2];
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
Bool RA3AIPlayer::findTargetSpot( const RA3AI::TargetDef &def, Coord3D &outPos, Object *&outObj,
                                  const std::vector<ObjectID> &used )
{
	outObj = nullptr;
	if (!RA3AI::campaignSkirmishAINew())
		return FALSE;
	Coord3D home;
	const Bool haveHome = baseCenter(home);
	auto isUsed = [&used](ObjectID id) {
		return id != INVALID_ID && std::find(used.begin(), used.end(), id) != used.end();
	};
	switch (def.kind)
	{
		case RA3AI::T_BEACON:
		{
			ObjectID tid = INVALID_ID;
			Coord3D pos = {0.0f, 0.0f, 0.0f};
			Bool ok = getBeaconTarget(def.beaconType, tid, pos);
			if (!ok)
			{
				for (const RA3AIPlayer *ally : livePlayers())
				{
					if (!ally || ally == this || !ally->m_player || !ally->m_player->getDefaultTeam())
						continue;
					if (m_player->getRelationship(ally->m_player->getDefaultTeam()) != ALLIES)
						continue;
					if (ally->getBeaconTarget(def.beaconType, tid, pos))
					{
						ok = TRUE;
						break;
					}
				}
			}
			if (!ok)
				return FALSE;
			if (tid != INVALID_ID)
			{
				Object *t = TheGameLogic ? TheGameLogic->findObjectByID(tid) : nullptr;
				if (!t || t->isEffectivelyDead() || isUsed(tid))
					return FALSE;
				outObj = t;
				outPos = *t->getPosition();
				return TRUE;
			}
			outPos = pos;
			return TRUE;
		}
		case RA3AI::T_WAYPOINT:
		{
			if (def.targetName.isEmpty() || !TheTerrainLogic)
				return FALSE;
			Waypoint *wp = TheTerrainLogic->getWaypointByName(def.targetName);
			if (!wp)
				return FALSE;
			outPos = *wp->getLocation();
			return TRUE;
		}
		case RA3AI::T_POINT:
		{
			if (!haveHome)
				return FALSE;
			outPos = home;
			return TRUE;
		}
		case RA3AI::T_NAMED_OBJECT:
		{
			if (def.targetName.isEmpty())
				return FALSE;
			Object *o = RA3Scripts::findNamedObject(def.targetName.str());
			if (!o || o->isEffectivelyDead() || isUsed(o->getID()))
				return FALSE;
			outObj = o;
			outPos = *o->getPosition();
			return TRUE;
		}
		case RA3AI::T_TEAM:
		{
			if (def.targetName.isEmpty())
				return FALSE;
			if (TheTeamFactory)
			{
				if (::Team *tm = TheTeamFactory->findTeam(def.targetName))
				{
					for (DLINK_ITERATOR<Object> it = tm->iterate_TeamMemberList(); !it.done(); it.advance())
					{
						Object *o = it.cur();
						if (o && !o->isEffectivelyDead() && !isUsed(o->getID()))
						{
							outObj = o;
							outPos = *o->getPosition();
							return TRUE;
						}
					}
				}
			}
			std::vector<Object *> members;
			if (collectAITeamMembers(def.targetName.str(), members))
			{
				for (Object *o : members)
					if (o && !o->isEffectivelyDead() && !isUsed(o->getID()))
					{
						outObj = o;
						outPos = *o->getPosition();
						return TRUE;
					}
			}
			return FALSE;
		}
		case RA3AI::T_BRIDGE:
		{
			for (const Seen &s : m_seen)
			{
				Object *o = s.obj;
				if (!o || !o->isKindOf(KINDOF_BRIDGE) || isUsed(o->getID()))
					continue;
				const BodyModuleInterface *body = o->getBodyModule();
				const Bool broken = !body || body->getHealth() <= 0.0f || o->isEffectivelyDead();
				if (broken != def.destroyed)
					continue;
				outObj = o;
				outPos = *o->getPosition();
				return TRUE;
			}
			return FALSE;
		}
		case RA3AI::T_CRATE:
		{
			static const Int ra3CrateBit = RA3GameObjectTemplate::kindOfBit("CRATE");
			Object *best = nullptr;
			Real bestD = 0.0f;
			for (const Seen &s : m_seen)
			{
				Object *o = s.obj;
				if (!o || o->isEffectivelyDead() || isUsed(o->getID()))
					continue;
				const Bool isCrate = o->isKindOf(KINDOF_CRATE) ||
					(ra3CrateBit >= 0 && o->getTemplate() && RA3GameObjectTemplate::of(o->getTemplate()).hasKindOfBit(ra3CrateBit));
				if (!isCrate)
					continue;
				const Real d = haveHome ? distance2(*o->getPosition(), home) : 0.0f;
				if (haveHome && d > def.searchRange * def.searchRange)
					continue;
				if (!best || d < bestD)
				{
					best = o;
					bestD = d;
				}
			}
			if (!best)
				return FALSE;
			outObj = best;
			outPos = *best->getPosition();
			return TRUE;
		}
		case RA3AI::T_HELP:
		{
			const UnsignedInt now = TheGameLogic ? TheGameLogic->getFrame() : 0u;
			const UnsignedInt window = 10 * LOGICFRAMES_PER_SECOND;
			Object *best = nullptr;
			Real bestD = 0.0f;
			for (const Seen &s : m_seen)
			{
				Object *o = s.obj;
				if (s.relation != 1 || !o || o->isEffectivelyDead() || !o->isKindOf(KINDOF_STRUCTURE) || isUsed(o->getID()))
					continue;
				const BodyModuleInterface *body = o->getBodyModule();
				const UnsignedInt *hit = body ? body->getLastDamageTimestamp() : nullptr;
				if (!hit || *hit == 0 || now > *hit + window)
					continue;
				const Real d = haveHome ? distance2(*o->getPosition(), home) : 0.0f;
				if (!best || d < bestD)
				{
					best = o;
					bestD = d;
				}
			}
			if (!best)
				return FALSE;
			outObj = best;
			outPos = *best->getPosition();
			return TRUE;
		}
		default:
			return FALSE;
	}
}

//-------------------------------------------------------------------------------------------------
void RA3AIPlayer::findTargets( const RA3AI::TargetDef &def, std::vector<Object *> &out, size_t want,
                               const std::vector<ObjectID> &used, Bool expansion )
{
	// (R8.7) an expansion's UnpackBuildingPlacement (the Japanese refinery's nanocore: RefineryPlacementHeuristic): an
	// ore mine to expand to (the base's nanocores are told where by the build manager: RA3AIBase.cpp)
	const Int kind = def.kind == RA3AI::T_UNPACK_PLACEMENT && expansion ? static_cast<Int>(RA3AI::T_EXPANSION) : def.kind;
	out.clear();
	if (RA3AI::campaignSkirmishAINew() &&
	    (kind == RA3AI::T_BEACON || kind == RA3AI::T_NAMED_OBJECT || kind == RA3AI::T_TEAM ||
	     kind == RA3AI::T_BRIDGE || kind == RA3AI::T_CRATE || kind == RA3AI::T_HELP))
	{
		Coord3D spot;
		Object *obj = nullptr;
		if (findTargetSpot(def, spot, obj, used) && obj != nullptr)
			out.push_back(obj);
		return;
	}
	Coord3D home;
	// (rules 4, KO-1) the kinds by Red Alert 3's bits: a vital kind the game's table has not got, nothing is one (a
	// template without RA3KindOf: as before, each below)
	const Bool ra3New = RA3AI::aiKindOfNew();
	if ((ra3New ? def.vitalRA3.unknown : def.impossible) || !baseCenter(home))
		return;
	const Bool enemy = def.kind == RA3AI::T_ENEMY_STRUCTURE || def.kind == RA3AI::T_ENEMY_UNIT || def.kind == RA3AI::T_UNDER_ATTACK_BY ||
	                   def.kind == RA3AI::T_ENEMY_UNIT_SHORE || def.kind == RA3AI::T_ENEMY_STRUCTURE_SHORE;
	const Bool friendly = def.kind == RA3AI::T_FRIENDLY_STRUCTURE || def.kind == RA3AI::T_FRIENDLY_UNIT;
	// (R8.7) tech buildings, ore mines to expand to, garrisons, husks
	const Bool special = neutralKind(kind) || kind == RA3AI::T_EXPANSION || kind == RA3AI::T_ENEMY_GARRISON;
	if (!enemy && !friendly && !special)
		return;		// (the others: none in a skirmish, or no such things in the game: crates)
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
		// enemies only (the usual case): just the enemy list
		const Bool foesOnly = relationships == 2;
		const size_t count = foesOnly ? m_foes.size() : m_seen.size();
		for (size_t i = 0; i < count; ++i)
		{
			const Seen &s = foesOnly ? *m_foes[i] : m_seen[i];
			if (!(s.relation & relationships))
				continue;
			Object *o = s.obj;
			if (o->isEffectivelyDead() || o->isKindOf(KINDOF_PROJECTILE) || !o->isKindOf(KINDOF_SELECTABLE))
				continue;
			// (R8.6) not a wall (Red Alert 3's WALL_PIECE, NOT_AUTOACQUIRABLE: the engine has no such kinds): those are
			// broken only when they are in the way (the micromanagers)
			if (RA3WallPiece::of(o))
				continue;
			if ((structures && !o->isKindOf(KINDOF_STRUCTURE)) || (units && o->isKindOf(KINDOF_STRUCTURE)))
				continue;
			// all the vital kinds, none of the forbidden ones (likewise the statuses)
			// (rules 4, KO-1) by Red Alert 3's bits (a template with RA3KindOf: MCV, EXPANSION_UNIT among them); else the
			// engine's and the army's MCV / expander, as before
			const Bool ra3Kinds = RA3AI::ra3KindsFor(o->getTemplate());
			if (ra3Kinds ? !def.vitalRA3.allOf(o->getTemplate()) || def.forbiddenRA3.anyOf(o->getTemplate())
			             : (ra3New && def.impossible) || !o->getTemplate()->isKindOfMulti(def.vital, def.forbidden))
				continue;
			// (rules 4, E132 12-01, AIK-3; GGC_RA3_AI_STATUSNAMES_OLD) by Red Alert 3's numbers for an object with Red Alert 3's statuses
			// (UNATTACKABLE, UNDER_IRON_CURTAIN, SUBMERGED, ATTACHED among the data's); else the engine's, as before (RA3AIData.cpp)
			if (!RA3AI::targetStatusesTake(def, o))
				continue;
			if (!ra3Kinds && ((def.vitalMCV && !isArmyThing(o->getTemplate(), TRUE)) || (def.vitalExpander && !isArmyThing(o->getTemplate(), FALSE))))
				continue;
			if ((def.location & (onWater(*o->getPosition()) ? RA3AI::LOCATION_WATER : RA3AI::LOCATION_LAND)) == 0)
				continue;
			if (def.kind == RA3AI::T_UNDER_ATTACK_BY && (!o->isKindOf(KINDOF_CAN_ATTACK) || s.nearBase > reactive))
				continue;
			if (std::find(used.begin(), used.end(), o->getID()) != used.end())
				continue;
			if (s.relation == 2 && RA3AI::campaignSkirmishAINew() && m_ra3ScriptedEnemyOverride)
			{
				// Scripted enemy priority table: 0-priority / cleared players are never targeted
				const Player *owner = o->getControllingPlayer();
				if (!owner || std::find(m_enemies.begin(), m_enemies.end(), owner->getPlayerIndex()) == m_enemies.end())
					continue;
			}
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
	// (R8.7) the special ones: within SearchRange of home, MinDistanceFromEnemy from the enemies (their structures and
	// what can attack)
	auto searchSpecial = [&](std::vector<Found> &found)
	{
		const Real nodeRadius = m_personality->view.real("ResourceNodeSearchRadius", 500.0f);
		const Int valueLeft = m_personality->view.integer("ResourceNodeValueRemainingForExpansion", 3000);
		std::vector<Coord3D> ours;		// (its and its allies' structures)
		if (kind == RA3AI::T_EXPANSION)
			for (const Seen &s : m_seen)
				if ((s.relation == 8 || s.relation == 1) && s.obj->isKindOf(KINDOF_STRUCTURE))
					ours.push_back(*s.obj->getPosition());
		for (const Seen &s : m_seen)
		{
			Object *o = s.obj;
			if (o->isEffectivelyDead() || o->isKindOf(KINDOF_PROJECTILE))
				continue;
			const ContainModuleInterface *c = o->getContain();
			switch (kind)
			{
				case RA3AI::T_TECH_BUILDING:
					if (s.relation != 4 || !o->isKindOf(KINDOF_TECH_BUILDING) || !o->isKindOf(KINDOF_STRUCTURE))
						continue;
					break;
				case RA3AI::T_NEUTRAL_GARRISON:
					if (s.relation != 4 || !o->isKindOf(KINDOF_STRUCTURE) || !c || !c->isGarrisonable() ||
					    static_cast<Int>(c->getContainCount()) >= c->getContainMax())
						continue;
					break;
				case RA3AI::T_ENEMY_GARRISON:
					if (s.relation != 2 || !o->isKindOf(KINDOF_STRUCTURE) || !c || !c->isGarrisonable() || c->getContainCount() == 0)
						continue;
					break;
				case RA3AI::T_HUSK:
					if (s.relation != 4 || !o->isKindOf(KINDOF_HULK) || !c)
						continue;
					break;
				case RA3AI::T_EXPANSION:
				{
					// an ore mine no one has a refinery at (nor a nanocore on its way to), no building of its or its
					// allies near (ResourceNodeSearchRadius: a base's, an outpost's, being built too)
					// (R8.9) with ResourceNodeValueRemainingForExpansion of ore left at least
					if (!RA3AI::isOreNode(o) || nodeTaken(o, nullptr) || RA3AI::oreLeft(o) < valueLeft)
						continue;
					Bool byBase = FALSE;
					for (size_t k = 0; k < ours.size() && !byBase; ++k)
						byBase = distance2(ours[k], *o->getPosition()) <= nodeRadius * nodeRadius;
					if (byBase)
						continue;
					break;
				}
				default:
					continue;
			}
			// (rules 4, KO-1) by Red Alert 3's bits (a template with RA3KindOf); else the engine's, as before
			if (RA3AI::ra3KindsFor(o->getTemplate()) ? !def.vitalRA3.allOf(o->getTemplate()) || def.forbiddenRA3.anyOf(o->getTemplate())
			                                         : (ra3New && def.impossible) || !o->getTemplate()->isKindOfMulti(def.vital, def.forbidden))
				continue;
			if ((def.location & (onWater(*o->getPosition()) ? RA3AI::LOCATION_WATER : RA3AI::LOCATION_LAND)) == 0)
				continue;
			const Real d = distance2(*o->getPosition(), home);
			if (d > def.searchRange * def.searchRange || std::find(used.begin(), used.end(), o->getID()) != used.end())
				continue;
			Bool enemyNear = FALSE;
			const Real keep = def.minDistanceFromEnemy;
			for (size_t k = 0; k < m_foes.size() && keep > 0.0f && !enemyNear; ++k)
			{
				const Object *e = m_foes[k]->obj;
				enemyNear = e != o && (e->isKindOf(KINDOF_STRUCTURE) || e->isKindOf(KINDOF_CAN_ATTACK)) && !RA3WallPiece::of(e) &&
				            distance2(*e->getPosition(), *o->getPosition()) < keep * keep;
			}
			if (!enemyNear)
				found.push_back({o, 0.0f, d});
		}
	};
	std::vector<Found> found;
	if (special)
		searchSpecial(found);
	else if (RA3AI::campaignSkirmishAINew() && m_ra3ScriptedEnemyOverride && enemy && m_enemies.empty())
		return;	// all enemy priorities cleared to 0
	else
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
			// (the enemies' threat to it; a target of its own: its own units' strength there)
			const Bool theirs = enemy || special;
			auto add = [&](Found &f, const Seen &s)
			{
				if (s.relation == (theirs ? 2 : 8) && s.obj->isKindOf(KINDOF_CAN_ATTACK) && distance2(*s.obj->getPosition(), *f.obj->getPosition()) <= r2)
				{
					const Bool air = s.obj->isKindOf(KINDOF_AIRCRAFT);
					if (def.sort == RA3AI::SORT_THREAT_TO_AIR || !air || def.sort == RA3AI::SORT_THREAT_TO_GROUND)
						f.key += worthOf(s.obj);
				}
			};
			for (Found &f : found)
			{
				if (theirs)
					for (const Seen *t : m_threats)
						add(f, *t);
				else
					for (const Seen &t : m_seen)
						add(f, t);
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
				for (const Seen *t : m_foes)
				{
					const Seen &s = *t;
					if (s.obj->isKindOf(KINDOF_STRUCTURE) || s.obj->isKindOf(KINDOF_CAN_ATTACK))
					{
						const Real d = distance2(*s.obj->getPosition(), *f.obj->getPosition());
						if (best < 0.0f || d < best)
							best = d;
					}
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
	    unit->getControllingPlayer() != m_player || unit->isDisabled() || !isUnitRecruitable(unit))
		return FALSE;
	// (rules 4, KO-1) IncludeKindOf / ExcludeKindOf by Red Alert 3's bits (the names the engine has not got: FIGHTER_AIRCRAFT,
	// SIEGE_WEAPON, MCV, ...); a unit without RA3KindOf: the engine's, as before
	const Bool ra3Kinds = RA3AI::ra3KindsFor(unit->getTemplate());
	if (ra3Kinds && ((team.includeRA3.any() && !team.includeRA3.anyOf(unit->getTemplate())) || team.excludeRA3.anyOf(unit->getTemplate())))
		return FALSE;
	if (!ra3Kinds && team.include.any() && !unit->isAnyKindOf(team.include))
		return FALSE;
	if (!ra3Kinds && team.exclude.any() && unit->isAnyKindOf(team.exclude))
		return FALSE;
	// (an MCV, a nanocore, a contained unit: not a team's; R8.8: but an MCV a team names, RetreatMCVToLand's ..., when it is
	// not on its way to unpack)
	if (unit->getContainedBy())
		return FALSE;
	if (RA3AI::unpacksOf(unit->getTemplate()).building)
	{
		Bool named = FALSE;
		if (team.filter.isSet())
			for (const ThingTemplate *t : team.filter.includeThings())
				named = named || RA3AI::same(unit->getTemplate(), t);
		if (!named || RA3AI::usingPower(unit))
			return FALSE;
	}
	if (team.filter.isSet() && !team.filter.matches(unit, m_player))
		return FALSE;
	if (!(team.moves & movesOf(unit)))
		return FALSE;
	// (R8.6) a team that sends its hurt home takes none hurt below twice that
	if (team.micro && team.micro->pullbackInjured)
	{
		const BodyModuleInterface *body = unit->getBodyModule();
		if (body && body->getMaxHealth() > 0.0f && body->getHealth() < 2.0f * team.micro->pullbackHealth * body->getMaxHealth())
			return FALSE;
	}
	if (team.requireCanAttack && target &&
	    unit->getAbleToAttackSpecificObject(ATTACK_NEW_TARGET, target, CMD_FROM_AI) == ATTACKRESULT_NOT_POSSIBLE)
		return FALSE;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Int RA3AIPlayer::createdAs( const RA3AI::TeamDef &team, const Object *unit )
{
	for (size_t e = 0; e < team.create.size(); ++e)
		if (RA3AI::same(unit->getTemplate(), team.create[e].thing))
			return static_cast<Int>(e);
	return -1;
}

//-------------------------------------------------------------------------------------------------
void RA3AIPlayer::endOperation( size_t i, Bool home )
{
	if (tacticsAsOriginal())
	{
		endTactic(i);
		return;
	}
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
			// (R8.6) in a building: out (free again); in a transport: its
			if (Object *in = o->getContainedBy())
			{
				if (!isTransport(in) && in->getContain() && in->getContain()->isGarrisonable())
					RA3Orders::aiExit(ai, RA3Orders::ORIGIN_AI_PLAYER, in, CMD_FROM_AI);
				continue;
			}
			// (R8.6) a transport with passengers: lets them out at home
			if (isTransport(o) && o->getContain()->getContainCount() > 0 && haveBase)
				RA3Orders::aiMoveToAndEvacuate(ai, RA3Orders::ORIGIN_AI_PLAYER, &base, CMD_FROM_AI);
			else if (home && haveBase)
				RA3Orders::aiMoveToPosition(ai, RA3Orders::ORIGIN_AI_PLAYER, &base, CMD_FROM_AI);
		}
	if (reportFrames())
		say("%s: %s ends", TheNameKeyGenerator->keyToName(m_player->getPlayerNameKey()).str(),
		    m_personality->strategicStates[op.state]->name);
	m_ops.erase(m_ops.begin() + i);
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
/** (rules 4, e16_ai; the coordinator 11-14) STAND-IN: how the original's AI keeps from ordering a unit again is not known
	* (round 32, with the AI players' scheduling). Ours ordered each idle member every period (15 frames) whatever it was
	* doing (a unit on GUARD is idle): the same guard to a ship guarding its place every second, the same attack move to a
	* Tank Bounty Hunter that could not move (a path asked for each time), Micro's stuck units ordered again in the frame
	* the strategy did. Now an order does not go when: the same order (type, object, point within 1) went to the unit this
	* frame already; it is the same guard to a unit guarding (AI_GUARD); the same order went within 4 periods of one after
	* which the unit did not move (20) (it waits 4 periods, then is ordered again); it is a move of any kind (move, attack
	* move, guard a place, enter, hunt) to a unit that cannot move (IMMOBILE; Red Alert 3's IMMOBILE /
	* IMMOBILE_ALLOW_ROTATE: a Tank Bounty Hunter in its hole). GGC_RA3_AI_REISSUE_OLD=1, or not rules 4: as before */
//-------------------------------------------------------------------------------------------------
Bool RA3AIPlayer::mayOrder( const Object *unit, Int cmd, const Object *obj, const Coord3D *pos )
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_AI_REISSUE_OLD");
	const Bool old = v != nullptr && v[0] == '1';
	const Bool rules4 = OpenCNCRules::has(OpenCNCRules::FEATURE_NEW_PHYSICS) || OpenCNCRules::has(OpenCNCRules::FEATURE_RA3_STATE_MACHINE);
	if (old || !rules4 || unit == nullptr)
		return TRUE;
	const UnsignedInt now = TheGameLogic->getFrame();
	const Bool moves = cmd == AICMD_MOVE_TO_POSITION || cmd == AICMD_ATTACKMOVE_TO_POSITION || cmd == AICMD_GUARD_POSITION ||
	                   cmd == AICMD_ENTER || cmd == AICMD_HUNT || cmd == AICMD_MOVE_TO_POSITION_AND_EVACUATE;
	if (moves)
	{
		static const Int immobile = RA3WeaponStatuses::statusIndex("IMMOBILE");
		static const Int allowRotate = RA3WeaponStatuses::statusIndex("IMMOBILE_ALLOW_ROTATE");
		if (unit->testStatus(OBJECT_STATUS_IMMOBILE) || (immobile >= 0 && RA3WeaponStatuses::isOn(unit, immobile)) ||
		    (allowRotate >= 0 && RA3WeaponStatuses::isOn(unit, allowRotate)))
		{
			PerfStats::count(PerfStats::CNT_AI_SKIP_IMMOBILE);
			return FALSE;
		}
	}
	const Coord3D at = pos ? *pos : (obj ? *obj->getPosition() : *unit->getPosition());
	const ObjectID objID = obj ? obj->getID() : INVALID_ID;
	auto it = m_lastOrder.find(unit->getID());
	if (it != m_lastOrder.end())
	{
		LastOrder &l = it->second;
		const Real dx = l.pos.x - at.x, dy = l.pos.y - at.y;
		if (l.cmd == cmd && l.obj == objID && dx * dx + dy * dy <= 1.0f)
		{
			if (l.frame == now)
			{
				PerfStats::count(PerfStats::CNT_AI_SKIP_SAME_FRAME);
				return FALSE;
			}
			const AIUpdateInterface *ai = unit->getAI();
			if (cmd == AICMD_GUARD_POSITION && ai && ai->getCurrentStateID() == AI_GUARD)
			{
				PerfStats::count(PerfStats::CNT_AI_SKIP_GUARD);
				return FALSE;
			}
			if (now < l.quietUntil)
			{
				PerfStats::count(PerfStats::CNT_AI_SKIP_BACKOFF);
				return FALSE;
			}
			const Real ux = unit->getPosition()->x - l.unitPos.x, uy = unit->getPosition()->y - l.unitPos.y;
			if (l.quietUntil <= l.frame && ux * ux + uy * uy < 20.0f * 20.0f)
			{
				l.quietUntil = now + 4 * LOGICFRAMES_PER_SECOND;
				PerfStats::count(PerfStats::CNT_AI_SKIP_BACKOFF);
				return FALSE;
			}
		}
	}
	LastOrder n;
	n.cmd = cmd;
	n.obj = objID;
	n.pos = at;
	n.frame = now;
	n.unitPos = *unit->getPosition();
	n.quietUntil = 0;
	m_lastOrder[unit->getID()] = n;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** (rules 4, e21_amove; the coordinator 11-14, round 31 T4 W3 (a)) the micro sends infantry in a fight into a building
	* near every 15 frames (aiEnter) until it is in, also to a unit already entering that building (15 AI_ENTER, the same
	* goal): a new path request each time (e20a, ai6v6 N0: an engineer and a conscript three times each); mayOrder's
	* criterion (the same order to a unit already doing it: as its guard rule) now keeps that enter back (MoveToGoalAndEnter,
	* 54, once built: the same). STAND-IN as mayOrder: how the original's AI keeps from ordering a unit again is not known
	* (round 32). GGC_RA3_AI_REENTER_OLD=1, or not rules 4: as before */
//-------------------------------------------------------------------------------------------------
Bool RA3AIPlayer::alreadyEntering( const Object *unit, const Object *target ) const
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_AI_REENTER_OLD");
	const Bool old = v != nullptr && v[0] == '1';
	const Bool rules4 = OpenCNCRules::has(OpenCNCRules::FEATURE_NEW_PHYSICS) || OpenCNCRules::has(OpenCNCRules::FEATURE_RA3_STATE_MACHINE);
	if (old || !rules4 || unit == nullptr || target == nullptr)
		return FALSE;
	AIUpdateInterface *ai = const_cast<Object *>(unit)->getAI();
	if (ai == nullptr || ai->getCurrentStateID() != AI_ENTER || ai->getGoalObject() != target)
		return FALSE;
	PerfStats::count(PerfStats::CNT_AI_SKIP_REENTER);
	return TRUE;
}

/// GGC_RA3_AI_HUNT_OLD=1, and the other games: a unit is told to hunt, a command 1.12 has not got; a team of the scripts', to attack
Bool RA3AIPlayer::huntsAsOriginal()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_AI_HUNT_OLD");
	return Sage::isRedAlert3Family() && RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

#include "RA3AIStrategyOld.inl"

void RA3AIPlayer::orderMember( Object *unit, size_t i, Bool started )
{
	const Operation &op = m_ops[i];
	const RA3AI::TacticDef &tac = m_personality->strategicStates[op.state]->tactics[op.tactic];
	AIUpdateInterface *ai = unit->getAI();
	if (!ai || tac.kind == RA3AI::TK_NULL || (RA3AI::campaignSkirmishAINew() && tac.kind == RA3AI::TK_SCRIPTED) || unit->getContainedBy())
		return;
	// (R8.8) out of the way of a shot, of an enemy's power, for now
	if (m_dodging.count(unit->getID()))
		return;
	// (R8.6) the transports and passengers on their way: updateLift's
	if ((op.lift == 1 || op.lift == 2) && std::find(op.lifted.begin(), op.lifted.end(), unit->getID()) != op.lifted.end())
		return;
	// OpenCNC (rules 4, E89 11-29, R42A-2; GGC_RA3_AI_MICRO_STATE_OLD) its team's micromanager orders it in its states 0 / 3 / 6 / 9
	// (ALPHA_STRIKE, CLEANUP, OPEN_TARGET, DEMOLISH_WALL: RA3AIMicro.cpp updateTeamMicro); the tactic leaves it alone then (the
	// original's tactics move a team only when its micromanager is at the goal or idle: 8AE8F0, E1)
	if (microStateNew())
	{
		const Int micro = teamMicroState(i, unit->getID());
		// OpenCNC (rules 4, E152 12-05, package 8B) and in COMBAT / SIEGE / GATHER once those give their orders (8AE8F0: the tactic
		// moves a team only when its micromanager is at the goal or idle)
		if (micro == 0 || micro == 3 || micro == 6 || micro == 9 || (micro == 2 && microCombatNew()) ||
			(micro == 4 && microSiegeNew()) || (micro == 5 && microGatherNew()))
			return;
	}
	// OpenCNC (rules 4, E132 12-01; GGC_RA3_AI_POWER_DRAWS_OLD) one carrying out a power its micromanager gave is left alone (STAND-IN for
	// the task table's 6 / 7: the micromanager's, not the tactic's)
	if (powerDriverNew() && RA3AI::usingPower(unit))
		return;
	Coord3D home;
	if (!baseCenter(home))
		home = *unit->getPosition();
	Object *target = op.target != INVALID_ID ? TheGameLogic->findObjectByID(op.target) : nullptr;
	const Coord3D &at = target ? *target->getPosition() : op.at;
	// (waiting for the team: between the base and the target, or at GatherWaypoint when specified)
	auto gather = [&]()
	{
		Coord3D place = home;
		Bool hasWp = FALSE;
		if (RA3AI::campaignSkirmishAINew() && !tac.gatherWaypoint.isEmpty() && TheTerrainLogic)
		{
			if (Waypoint *wp = TheTerrainLogic->getWaypointByName(tac.gatherWaypoint))
			{
				place = *wp->getLocation();
				hasWp = TRUE;
			}
		}
		if (!hasWp)
		{
			const Real dx = at.x - home.x, dy = at.y - home.y, d = sqrtf(dx * dx + dy * dy);
			if (d > GATHER_DISTANCE)
			{
				place.x += dx / d * GATHER_DISTANCE;
				place.y += dy / d * GATHER_DISTANCE;
			}
		}
		place.z = TheTerrainLogic->getGroundHeight(place.x, place.y);
		if (distance2(*unit->getPosition(), place) > 150.0f * 150.0f && mayOrder(unit, AICMD_MOVE_TO_POSITION, nullptr, &place))
			RA3Orders::aiMoveToPosition(ai, RA3Orders::ORIGIN_AI_PLAYER, &place, CMD_FROM_AI);
	};
	// (near the target, fighting what comes: within Distance of it)
	auto guard = [&]()
	{
		Coord3D place = at;
		place.z = TheTerrainLogic->getGroundHeight(place.x, place.y);
		if (RA3Collect::on() && RA3Collect::isCrate(target))	// (8C5850, E1) a crate it fetches
		{
			if (mayOrder(unit, AICMD_MOVE_TO_POSITION, nullptr, &place) && RA3Collect::send(unit, target, CMD_FROM_AI))
				return;
		}
		if (distance2(*unit->getPosition(), place) > tac.distance * tac.distance)
		{
			if (mayOrder(unit, AICMD_ATTACKMOVE_TO_POSITION, nullptr, &place))
				RA3Orders::aiAttackMoveToPosition(ai, RA3Orders::ORIGIN_AI_PLAYER, &place, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
		}
		else if (mayOrder(unit, AICMD_GUARD_POSITION, nullptr, &place))
			RA3Orders::aiGuardPosition(ai, RA3Orders::ORIGIN_AI_PLAYER, &place, GUARDMODE_NORMAL, CMD_FROM_AI);
	};
	// (R8.7) an engineer's team, an expansion's, a garrison's: together first, then the engineers capture the target, the
	// expander goes there (updateExpansion: it unpacks by it), the infantry get in; the others guard it
	if (tac.kind == RA3AI::TK_ENGINEER || isExpansion(tac.kind) || tac.kind == RA3AI::TK_GARRISON_BUILDING)
	{
		if (!started)
			gather();
		else if (tac.kind == RA3AI::TK_ENGINEER && capturesIt(unit, target))
		{
			if (mayOrder(unit, AICMD_ENTER, target, nullptr))
				RA3Orders::aiEnter(ai, RA3Orders::ORIGIN_AI_PLAYER, target, CMD_FROM_AI);
		}
		else if (tac.kind == RA3AI::TK_GARRISON_BUILDING && target && target->getContain() &&
		         target->getContain()->isValidContainerFor(unit, TRUE))
		{
			if (mayOrder(unit, AICMD_ENTER, target, nullptr))
				RA3Orders::aiEnter(ai, RA3Orders::ORIGIN_AI_PLAYER, target, CMD_FROM_AI);
		}
		else if (isExpansion(tac.kind) && RA3AI::unpacksOf(unit->getTemplate()).building)
			;	// (updateExpansion's: its ability takes it there)
		else
			guard();
		return;
	}
	if (isAttack(tac.kind))
	{
		if (!started)
		{
			gather();
			return;
		}
		// there: the target itself (the units do not go for a building that does not fight back by themselves)
		const Real reach = ARRIVED + (target ? radiusOf(target) : 0.0f);
		// (rules 4, E89 11-29, R42A-2) GGC_RA3_AI_MICRO_STATE_OLD unset: not this; the team's micromanager's OPEN_TARGET attacks the
		// target once it is in a member's circle (its vision times EnemySearchDistanceVisionMultiplier: updateTeamMicro)
		if (!microStateNew() && target && distance2(*unit->getPosition(), at) <= reach * reach &&
		    unit->getAbleToAttackSpecificObject(ATTACK_NEW_TARGET, target, CMD_FROM_AI) != ATTACKRESULT_NOT_POSSIBLE)
		{
			if (mayOrder(unit, AICMD_ATTACK_OBJECT, target, nullptr))
				RA3Orders::aiAttackObject(ai, RA3Orders::ORIGIN_AI_PLAYER, target, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
		}
		else
		{
			Coord3D go = at;
			go.z = TheTerrainLogic->getGroundHeight(go.x, go.y);
			if (mayOrder(unit, AICMD_ATTACKMOVE_TO_POSITION, nullptr, &go))
				RA3Orders::aiAttackMoveToPosition(ai, RA3Orders::ORIGIN_AI_PLAYER, &go, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
		}
		return;
	}
	switch (tac.kind)
	{
		case RA3AI::TK_STATIC_DEFENSE:
		case RA3AI::TK_SIMPLE_DEFENSE:
			// near the target (its own building, unit): within Distance of it
			guard();
			break;
		case RA3AI::TK_REACTIVE_DEFENSE:
		case RA3AI::TK_ROAMING_DEFENSE:
		{
			// the nearest enemy that can attack near its buildings; none: home
			const Real reactive = m_personality->view.real("ReactiveDefenseRadius", 1200.0f);
			const Object *best = nullptr;
			Real bestD = 0.0f;
			for (const Seen *t : m_threats)
			{
				const Seen &s = *t;
				if (s.nearBase <= reactive)
				{
					const Real d = distance2(*s.obj->getPosition(), *unit->getPosition());
					if (!best || d < bestD)
					{
						best = s.obj;
						bestD = d;
					}
				}
			}
			Coord3D go = best ? *best->getPosition() : home;
			go.z = TheTerrainLogic->getGroundHeight(go.x, go.y);
			if (mayOrder(unit, AICMD_ATTACKMOVE_TO_POSITION, nullptr, &go))
				RA3Orders::aiAttackMoveToPosition(ai, RA3Orders::ORIGIN_AI_PLAYER, &go, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
			break;
		}
		case RA3AI::TK_HUNT:
			if (huntsAsOriginal())
				goHunting(unit);
			else
				oldHuntOrder(unit, ai);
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
	m_nextStrategy = nextTick(now, STRATEGY_FRAMES);	// (rules 4, e12_ai) staggered by the player: nextTick
	PerfStats::count(PerfStats::CNT_AI_STRATEGY);	// (e12_ai) -perfReport (reads only)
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
	auto pickTarget = [&](Int state, Object *&outObj, Coord3D &outPos, Int &outKind, Int &outBeacon) -> Bool
	{
		outObj = nullptr;
		outKind = -1;
		outBeacon = -1;
		const RA3AI::StateDef &st = *p.strategicStates[state];
		Bool expansion = FALSE;
		for (const RA3AI::TacticDef &tac : st.tactics)
			if ((tac.difficulties & (1 << m_level)) && isExpansion(tac.kind))
			{
				for (const RA3AI::TeamDef &team : tac.teams)
					expansion = expansion || !team.create.empty();
				break;
			}
		std::vector<Object *> found;
		for (const RA3AI::StateDef::Target &t : st.targets)
		{
			const std::vector<ObjectID> used = targetsUsed(state, t.def->unique);
			if (RA3AI::campaignSkirmishAINew() &&
			    (t.def->kind == RA3AI::T_BEACON || t.def->kind == RA3AI::T_WAYPOINT || t.def->kind == RA3AI::T_POINT))
			{
				if (findTargetSpot(*t.def, outPos, outObj, used))
				{
					outKind = t.def->kind;
					outBeacon = t.def->beaconType;
					return TRUE;
				}
				continue;
			}
			findTargets(*t.def, found, 1, used, expansion);
			if (!found.empty())
			{
				outObj = found.front();
				outPos = *outObj->getPosition();
				outKind = t.def->kind;
				outBeacon = t.def->beaconType;
				return TRUE;
			}
		}
		return FALSE;
	};
	auto newTarget = [&](Int state) -> Object *
	{
		Object *obj = nullptr;
		Coord3D pos;
		Int kind = -1, beacon = -1;
		return pickTarget(state, obj, pos, kind, beacon) ? obj : nullptr;
	};
	// (R8.9) a rampage's next target: the enemy (a building, not a wall; or one that can attack) nearest the middle of its
	// units, within RAMPAGE_RADIUS, that one of them can attack
	auto rampageTarget = [&](const Operation &op) -> Object *
	{
		std::vector<Object *> units;
		Coord3D mid = {0.0f, 0.0f, 0.0f};
		for (const Team &t : op.teams)
			for (ObjectID id : t.members)
				if (Object *o = TheGameLogic->findObjectByID(id))
					if (!o->isEffectivelyDead())
					{
						units.push_back(o);
						mid.x += o->getPosition()->x;
						mid.y += o->getPosition()->y;
					}
		if (units.empty())
			return nullptr;
		mid.x /= static_cast<Real>(units.size());
		mid.y /= static_cast<Real>(units.size());
		std::vector<std::pair<Real, Object *>> around;
		for (const Seen *f : m_foes)
		{
			Object *e = f->obj;
			if (e->isEffectivelyDead() || !e->isKindOf(KINDOF_SELECTABLE) || RA3WallPiece::of(e) ||
			    (!e->isKindOf(KINDOF_STRUCTURE) && !e->isKindOf(KINDOF_CAN_ATTACK)))
				continue;
			const Real d2 = distance2(*e->getPosition(), mid);
			if (d2 <= RAMPAGE_RADIUS * RAMPAGE_RADIUS)
				around.push_back({d2, e});
		}
		std::stable_sort(around.begin(), around.end(), [](const std::pair<Real, Object *> &a, const std::pair<Real, Object *> &b) {
			return a.first != b.first ? a.first < b.first : a.second->getID() < b.second->getID();
		});
		for (size_t k = 0; k < around.size() && k < 12; ++k)
			for (Object *u : units)
				if (u->getAbleToAttackSpecificObject(ATTACK_NEW_TARGET, around[k].second, CMD_FROM_AI) != ATTACKRESULT_NOT_POSSIBLE)
					return around[k].second;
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
		{
			// (Phase 2) A location-only beacon operation ends once the beacon/directive clears
			if (RA3AI::campaignSkirmishAINew() && op.targetKind == RA3AI::T_BEACON && !hasBeacon(op.beaconKind))
				endOperation(i, tac.end == RA3AI::TE_RETURN_HOME_AND_DISBAND);
			continue;
		}
		const Object *target = TheGameLogic->findObjectByID(op.target);
		Bool gone = !target || target->isEffectivelyDead();
		const RA3AI::StateDef &st = *p.strategicStates[op.state];
		const Int kind = op.targetKind >= 0 ? op.targetKind : (st.targets.empty() ? RA3AI::T_COUNT : st.targets.front().def->kind);
		if (!gone && RA3AI::campaignSkirmishAINew() && kind == RA3AI::T_BEACON && !hasBeacon(op.beaconKind))
			gone = TRUE;
		if (!gone && !tac.targetless &&
		    !(RA3AI::campaignSkirmishAINew() && (kind == RA3AI::T_BEACON || kind == RA3AI::T_NAMED_OBJECT ||
		                                         kind == RA3AI::T_TEAM || kind == RA3AI::T_BRIDGE ||
		                                         kind == RA3AI::T_CRATE || kind == RA3AI::T_HELP)))
		{
			// (an enemy's that is not an enemy's any more: a building captured, sold; R8.7: no one's that is someone's,
			// an ore mine someone has a refinery at)
			const Relationship r = target->getTeam() ? m_player->getRelationship(target->getTeam()) : NEUTRAL;
			if (isExpansion(tac.kind))
				gone = op.started ? expansionOver(i) : nodeTaken(target, nullptr);
			else if (neutralKind(kind))
				gone = r != NEUTRAL || target->getControllingPlayer() == m_player;
			else if (kind == RA3AI::T_EXPANSION)
				gone = nodeTaken(target, nullptr);
			else if (kind != RA3AI::T_FRIENDLY_STRUCTURE && kind != RA3AI::T_FRIENDLY_UNIT)
				gone = r != ENEMIES;
			else
				gone = target->getControllingPlayer() != m_player && r != ALLIES;
		}
		// (R8.7) an engineers' team without an engineer for it, a garrison's all in (or none can get in): over
		if (!gone && op.started && (tac.kind == RA3AI::TK_ENGINEER || tac.kind == RA3AI::TK_GARRISON_BUILDING))
		{
			Bool waiting = FALSE;
			for (const Team &t : op.teams)
				for (ObjectID id : t.members)
					if (const Object *o = TheGameLogic->findObjectByID(id))
						waiting = waiting || (tac.kind == RA3AI::TK_ENGINEER ? capturesIt(o, target)
						                      : o->getContainedBy() != target && target->getContain() &&
						                        target->getContain()->isValidContainerFor(o, TRUE));
			gone = !waiting;
		}
		if (!gone)
			continue;
		// (R8.7) the ones that do one thing: over when it is done (or cannot be)
		if (tac.kind == RA3AI::TK_ENGINEER || isExpansion(tac.kind) || tac.kind == RA3AI::TK_GARRISON_BUILDING)
		{
			if (target && target->getControllingPlayer() == m_player && reportFrames())
				say("%s: %s has %s", me, st.name, target->getTemplate()->getName().str());
			endOperation(i, FALSE);
			continue;
		}
		if (tac.end == RA3AI::TE_RAMPAGE || tac.end == RA3AI::TE_PICK_NEW_TARGET)
		{
			op.target = INVALID_ID;
			// (R8.9) a rampage: an attack that has destroyed its target goes on at the enemy nearest round there; else (as
			// PICK_NEW_TARGET) a new target by its target heuristics
			Object *next = tac.end == RA3AI::TE_RAMPAGE && op.started && isAttack(tac.kind) ? rampageTarget(op) : nullptr;
			if (!next)
				next = newTarget(op.state);
			if (next)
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
		Int count = 0, inactiveCount = 0;
		for (const Operation &op : m_ops)
			if (op.state == static_cast<Int>(i))
			{
				++count;
				if (!op.started)
					++inactiveCount;
			}
		const Bool targetless = tac.targetless || st.targets.empty();
		Int most = targetless ? 1 : std::max(st.maxTargets, 1);
		if (st.maxCopies >= 0)
			most = std::min(most, st.maxCopies);
		while (count < most)
		{
			if (RA3AI::campaignSkirmishAINew() && st.maxInactiveCopies >= 0 && inactiveCount >= st.maxInactiveCopies)
				break;
			Operation op;
			op.state = static_cast<Int>(i);
			op.tactic = tactic;
			op.target = INVALID_ID;
			op.at = home;
			op.started = FALSE;
			op.retreating = FALSE;
			op.lift = 0;
			op.liftSince = 0;
			op.since = now;
			op.next = now;
			if (!targetless)
			{
				Object *t = nullptr;
				Coord3D tPos = home;
				Int tKind = -1, tBeacon = -1;
				if (!pickTarget(static_cast<Int>(i), t, tPos, tKind, tBeacon))
					break;
				op.target = t ? t->getID() : INVALID_ID;
				op.at = tPos;
				op.targetKind = tKind;
				op.beaconKind = tBeacon;
			}
			for (size_t k = 0; k < tac.teams.size(); ++k)
				if (!tac.teams[k].baseDefenseTeam)
					op.teams.push_back({static_cast<Int>(k), {}});
			if (op.teams.empty())
				break;
			m_ops.push_back(op);
			++count;
			++inactiveCount;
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
	const std::vector<Object *> &units = m_mine;
	// (R8.6) its CreateUnits: so many of those (counted in its MinUnits, MaxUnits; the room for those it lacks kept for
	// them); a free one of a kind a team lacks is that team's
	auto createdOf = [&](const RA3AI::TeamDef &def, const Team &team)
	{
		std::vector<Int> created(def.create.size(), 0);
		for (ObjectID id : team.members)
			if (const Object *o = TheGameLogic->findObjectByID(id))
			{
				const Int e = createdAs(def, o);
				if (e >= 0)
					++created[e];
			}
		return created;
	};
	auto owedOf = [](const RA3AI::TeamDef &def, const std::vector<Int> &created)
	{
		Int owed = 0;
		for (size_t e = 0; e < def.create.size(); ++e)
			owed += std::max(def.create[e].minUnits - created[e], 0);
		return owed;
	};
	std::vector<const ThingTemplate *> lacked;
	Real teamReserve = 0.0f;
	for (const std::pair<Int, Int> &ot : order)
	{
		const Operation &op = m_ops[ot.first];
		const RA3AI::TeamDef &def = teamDef(ot.first, ot.second);
		if (def.create.empty() || (op.started && !def.alwaysRecruit) || op.retreating)
			continue;
		const std::vector<Int> created = createdOf(def, op.teams[ot.second]);
		for (size_t e = 0; e < def.create.size(); ++e)
			if (created[e] < def.create[e].minUnits)
				lacked.push_back(def.create[e].thing);
	}
	for (const std::pair<Int, Int> &ot : order)
	{
		Operation &op = m_ops[ot.first];
		Team &team = op.teams[ot.second];
		const RA3AI::TeamDef &def = teamDef(ot.first, ot.second);
		if ((op.started && !def.alwaysRecruit) || op.retreating)
			continue;
		std::vector<Int> created = createdOf(def, team);
		Int room = (def.maxUnits < 0 ? 9999 : def.maxUnits) - static_cast<Int>(team.members.size());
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
			// (rules 4, E148 12-04, GOA-1 release list: 7F8470 / 83D870 / 83FE10 take no HELD unit) not one just out of its factory
			// (JustBuiltTime). GGC_RA3_JUSTBUILT_HELD_OLD=1: as before
			if (u->isDisabledByType(DISABLED_HELD) && RA3Pathfinder::ra3Rules4Game() &&
				!(GGC_LOGIC_ENV("GGC_RA3_JUSTBUILT_HELD_OLD") && GGC_LOGIC_ENV("GGC_RA3_JUSTBUILT_HELD_OLD")[0] == '1'))
				continue;
			const Int e = createdAs(def, u);
			if (e >= 0)
			{
				// (one of its CreateUnits: as many as it may have, whatever the template takes)
				if (created[e] >= def.create[e].maxUnits || u->isEffectivelyDead() || u->isDisabled() || u->getContainedBy() ||
				    !isUnitRecruitable(u))
					continue;
			}
			else
			{
				if (room <= owedOf(def, created) || !teamTakes(def, u, target))
					continue;
				// (a free one of a kind another team lacks: that team's)
				if (m == membership.end())
				{
					Bool other = FALSE;
					for (const ThingTemplate *t : lacked)
						other = other || RA3AI::same(u->getTemplate(), t);
					if (other)
						continue;
				}
			}
			candidates.push_back({def.sortByDistance ? distance2(*u->getPosition(), from) : 0.0f, u});
		}
		std::stable_sort(candidates.begin(), candidates.end(), [](const std::pair<Real, Object *> &a, const std::pair<Real, Object *> &b) {
			return a.first != b.first ? a.first < b.first : a.second->getID() < b.second->getID();
		});
		for (const std::pair<Real, Object *> &c : candidates)
		{
			Object *u = c.second;
			const Int e = createdAs(def, u);
			if (room <= 0 || (e >= 0 ? created[e] >= def.create[e].maxUnits : room <= owedOf(def, created)))
				continue;
			if (e >= 0)
				++created[e];
			--room;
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
		// (R8.6) what it lacks of its CreateUnits: made for it (one at a time of each, not more than it lacks); R8.7: short
		// of money, kept for it from the production
		const Bool canTeamBuild = !(m_campaignMode && RA3AI::campaignSkirmishAINew()) ||
		                          (m_buildStarted && m_mgrEnabled[MGR_TEAM_BUILDER] && m_mgrEnabled[MGR_UNIT_BUILDER]);
		if (m_build)
		{
			// (8DA720) asked for once, all of it: a NEEDED_UNIT entry has it made
			if (!op.started && canTeamBuild && !team.asked)
				for (size_t e = 0; e < def.create.size(); ++e)
					for (Int n = created[e]; n < def.create[e].minUnits; ++n)
					{
						m_build->need(def.create[e].thing);
						team.asked = TRUE;
					}
		}
		else if (!op.started && canTeamBuild)
			for (size_t e = 0; e < def.create.size(); ++e)
				if (created[e] < def.create[e].minUnits && created[e] + making(def.create[e].thing) < def.create[e].minUnits &&
				    makeFor(def.create[e].thing) < 0)
					teamReserve += static_cast<Real>(RA3ObjectResourceInfo::of(def.create[e].thing).calcCost(m_player, RA3ObjectResourceInfo::NO_PRODUCER));
	}
	m_teamReserve = teamReserve;

	// the tactics
	for (size_t i = 0; i < m_ops.size(); ++i)
	{
		Operation &op = m_ops[i];
		const RA3AI::TacticDef &tac = p.strategicStates[op.state]->tactics[op.tactic];
		if (tac.kind == RA3AI::TK_NULL || now < op.next || op.retreating)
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
				// MinUnits, and its CreateUnits' (those it could make: else it does without them)
				std::vector<Int> created(def.create.size(), 0);
				for (ObjectID id : t.members)
					if (const Object *o = TheGameLogic->findObjectByID(id))
					{
						mine += worthOf(o);
						const Int e = createdAs(def, o);
						if (e >= 0)
							++created[e];
					}
				ready = ready && static_cast<Int>(t.members.size()) >= def.minUnits;
				// (R8.7) an expansion: not without an expander
				if (isExpansion(tac.kind))
				{
					Bool expander = FALSE;
					for (ObjectID id : t.members)
						if (const Object *o = TheGameLogic->findObjectByID(id))
							expander = expander || RA3AI::unpacksOf(o->getTemplate()).building != nullptr;
					ready = ready && expander;
				}
				for (size_t e = 0; e < def.create.size() && ready; ++e)
					ready = created[e] >= def.create[e].minUnits || !canMake(def.create[e].thing);
				if (def.minPowerAdvantage >= 0.0f)
					least = std::max(least, def.minPowerAdvantage);
			}
			if (ready && least >= 0.0f)
			{
				Real theirs = 0.0f;
				for (const Seen *t : m_threats)
					if (distance2(*t->obj->getPosition(), op.at) <= THREAT_RANGE * THREAT_RANGE)
						theirs += worthOf(t->obj);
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
		// (R8.6) by transport
		updateLift(i);
		// (R8.7) the expander: where it unpacks
		if (op.started && isExpansion(tac.kind))
			updateExpansion(i);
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

//-------------------------------------------------------------------------------------------------
Bool RA3AIPlayer::inOperation( ObjectID id ) const
{
	for (const Operation &op : m_ops)
		for (const Team &t : op.teams)
			if (std::find(t.members.begin(), t.members.end(), id) != t.members.end())
				return TRUE;
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3AIPlayer::isTransport( const Object *o )
{
	const ContainModuleInterface *c = o->getContain();
	return c && !o->isKindOf(KINDOF_STRUCTURE) && !c->isGarrisonable() && c->getContainMax() > 0;
}

//-------------------------------------------------------------------------------------------------
void RA3AIPlayer::liftedOf( const Operation &op, std::vector<Object *> &transports, std::vector<Object *> &passengers ) const
{
	transports.clear();
	passengers.clear();
	for (const Team &t : op.teams)
		for (ObjectID id : t.members)
			if (std::find(op.lifted.begin(), op.lifted.end(), id) != op.lifted.end())
				if (Object *o = TheGameLogic->findObjectByID(id))
					(isTransport(o) && !o->getContainedBy() ? transports : passengers).push_back(o);
}

//-------------------------------------------------------------------------------------------------
Bool RA3AIPlayer::boardLifted( Operation &op )
{
	// each into one with room (again when it stands about); the transports come to them on land (the passengers'
	// middle: they cannot get in on the water)
	const UnsignedInt now = TheGameLogic->getFrame();
	std::vector<Object *> transports, passengers;
	liftedOf(op, transports, passengers);
	Coord3D spot = {0.0f, 0.0f, 0.0f};
	Int outside = 0;
	for (Object *p : passengers)
	{
		if (p->getContainedBy() || !p->getAI())
			continue;
		Object *room = nullptr;
		for (size_t k = 0; k < transports.size() && !room; ++k)
			if (transports[k]->getContain()->isValidContainerFor(p, TRUE))
				room = transports[k];
		if (!room)
			continue;
		spot.x += p->getPosition()->x;
		spot.y += p->getPosition()->y;
		++outside;
		if (now == op.liftSince || p->getAI()->isIdle())
		{
			// (rules 4, the AI timing package) the boarding through the list as every AI order (the AI timing continuation,
			// t33c-new: the original's loading is 501 + 528 -> cmd 61 in the next frame); GGC_RA3_AI_BOARDNOW_OLD=1: at once,
			// as 3515d0a7c (for R33-12 3-2-4's exception, AIHuntTactic 8C8E60 -> 571F60 cmd 69, which the trace never shows)
			const RA3Orders::AIOrderNow boardNow(RA3Orders::aiBoardNowOld());
			RA3Orders::aiEnter(p->getAI(), RA3Orders::ORIGIN_AI_PLAYER, room, CMD_FROM_AI);
		}
	}
	if (outside == 0)
		return FALSE;
	spot.x /= outside;
	spot.y /= outside;
	if (onWater(spot))
		for (Object *p : passengers)
			if (!p->getContainedBy() && !onWater(*p->getPosition()))
			{
				spot = *p->getPosition();
				break;
			}
	spot.z = TheTerrainLogic->getGroundHeight(spot.x, spot.y);
	for (Object *t : transports)
		if (t->getContain()->getContainCount() < static_cast<UnsignedInt>(std::max(t->getContain()->getContainMax(), 0)) &&
		    (now == op.liftSince || t->getAI()->isIdle()) && distance2(*t->getPosition(), spot) > 100.0f * 100.0f)
			RA3Orders::aiMoveToPosition(t->getAI(), RA3Orders::ORIGIN_AI_PLAYER, &spot, CMD_FROM_AI);
	return now < op.liftSince + BOARD_FRAMES;
}

//-------------------------------------------------------------------------------------------------
Bool RA3AIPlayer::retreatLift( size_t i, const Coord3D &home, Bool begin )
{
	Operation &op = m_ops[i];
	const UnsignedInt now = TheGameLogic->getFrame();
	std::vector<Object *> transports, passengers;
	liftedOf(op, transports, passengers);
	if (begin)
	{
		// (landed: back in, home by transport)
		if (op.lift != 3 || transports.empty() || passengers.empty())
			return FALSE;
		op.lift = 4;
		op.liftSince = now;
		boardLifted(op);
		return TRUE;
	}
	if (op.lift == 4)
	{
		if (boardLifted(op))
			return TRUE;
		op.lift = 5;
		for (Object *t : transports)
			if (t->getContain()->getContainCount() > 0)
				RA3Orders::aiMoveToAndEvacuate(t->getAI(), RA3Orders::ORIGIN_AI_PLAYER, &home, CMD_FROM_AI);
			else
				RA3Orders::aiMoveToPosition(t->getAI(), RA3Orders::ORIGIN_AI_PLAYER, &home, CMD_FROM_AI);
		for (Object *p : passengers)
			if (!p->getContainedBy() && p->getAI())
				RA3Orders::aiMoveToPosition(p->getAI(), RA3Orders::ORIGIN_AI_PLAYER, &home, CMD_FROM_AI);
		if (reportFrames())
			say("%s: %s goes home by transport", TheNameKeyGenerator->keyToName(m_player->getPlayerNameKey()).str(),
			    m_personality->strategicStates[op.state]->name);
		return TRUE;
	}
	if (op.lift == 5)
		for (Object *t : transports)
			if (t->getContain()->getContainCount() > 0 && t->getAI()->isIdle())
				RA3Orders::aiMoveToAndEvacuate(t->getAI(), RA3Orders::ORIGIN_AI_PLAYER, &home, CMD_FROM_AI);
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
void RA3AIPlayer::updateLift( size_t i )
{
	Operation &op = m_ops[i];
	const RA3AI::TacticDef &tac = m_personality->strategicStates[op.state]->tactics[op.tactic];
	if (!op.started || op.lift >= 3 || !isAttack(tac.kind))
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	const char *me = TheNameKeyGenerator->keyToName(m_player->getPlayerNameKey()).str();
	const char *name = m_personality->strategicStates[op.state]->name;
	std::vector<Object *> members;
	for (const Team &t : op.teams)
		for (ObjectID id : t.members)
			if (Object *o = TheGameLogic->findObjectByID(id))
				members.push_back(o);
	if (op.lift == 0)
	{
		// by transport (UseTransports): a team with transports and units that can get in, made to have them (its
		// CreateUnits) or with no way on land to the enemy
		op.lift = 3;
		op.lifted.clear();
		if (!tac.useTransports)
			return;
		std::vector<Object *> transports, passengers;
		Bool made = FALSE;
		for (const Team &t : op.teams)
			for (ObjectID id : t.members)
				if (Object *o = TheGameLogic->findObjectByID(id))
					if (isTransport(o) && !o->getContainedBy())
					{
						transports.push_back(o);
						made = made || createdAs(tac.teams[t.def], o) >= 0;
					}
		if (transports.empty())
			return;
		for (Object *o : members)
		{
			if (std::find(transports.begin(), transports.end(), o) != transports.end())
				continue;
			Bool fits = o->getContainedBy() && std::find(transports.begin(), transports.end(), o->getContainedBy()) != transports.end();
			for (size_t k = 0; k < transports.size() && !fits; ++k)
				fits = transports[k]->getContain()->isValidContainerFor(o, FALSE);
			if (fits)
				passengers.push_back(o);
		}
		if (passengers.empty() || (!made && pathExists(passengers.front()->getTemplate(), FALSE)))
			return;
		op.lift = 1;
		op.liftSince = now;
		for (Object *o : transports)
			op.lifted.push_back(o->getID());
		for (Object *o : passengers)
			op.lifted.push_back(o->getID());
		if (reportFrames())
			say("%s: %s gets in (%d units, %d transports)", me, name, static_cast<Int>(passengers.size()),
			    static_cast<Int>(transports.size()));
	}
	std::vector<Object *> transports, passengers;
	liftedOf(op, transports, passengers);
	const Object *target = op.target != INVALID_ID ? TheGameLogic->findObjectByID(op.target) : nullptr;
	Coord3D at = target ? *target->getPosition() : op.at;
	at.z = TheTerrainLogic->getGroundHeight(at.x, at.y);
	if (transports.empty())
		op.lift = 3;
	else if (op.lift == 1)
	{
		if (boardLifted(op))
			return;
		// in (or as many as could): to the target, out there; none: on foot
		Int inside = 0;
		for (Object *t : transports)
			inside += static_cast<Int>(t->getContain()->getContainCount());
		if (inside > 0)
		{
			op.lift = 2;
			op.liftSince = now;
			for (Object *t : transports)
			{
				if (t->getContain()->getContainCount() > 0)
					RA3Orders::aiMoveToAndEvacuate(t->getAI(), RA3Orders::ORIGIN_AI_PLAYER, &at, CMD_FROM_AI);
				else
					RA3Orders::aiAttackMoveToPosition(t->getAI(), RA3Orders::ORIGIN_AI_PLAYER, &at, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
			}
			if (reportFrames())
				say("%s: %s goes by transport (%d inside)", me, name, inside);
			return;
		}
		op.lift = 3;
		if (reportFrames())
			say("%s: %s: none got in", me, name);
	}
	else if (op.lift == 2)
	{
		// on the way: until they are all out (at the latest: let out where they are)
		Bool loaded = FALSE;
		for (Object *t : transports)
		{
			if (t->getContain()->getContainCount() == 0)
				continue;
			loaded = TRUE;
			if (now >= op.liftSince + CARRY_FRAMES)
				RA3Orders::aiEvacuate(t->getAI(), RA3Orders::ORIGIN_AI_PLAYER, FALSE, CMD_FROM_AI);
			else if (t->getAI()->isIdle())
				RA3Orders::aiMoveToAndEvacuate(t->getAI(), RA3Orders::ORIGIN_AI_PLAYER, &at, CMD_FROM_AI);
		}
		if (loaded && now < op.liftSince + CARRY_FRAMES)
			return;
		op.lift = 3;
		if (reportFrames())
			say("%s: %s is out of its transports", me, name);
	}
	// there: the tactic as for the others (not a transport still letting them out)
	for (Object *o : members)
		if (!isTransport(o) || o->getContain()->getContainCount() == 0)
			orderMember(o, i, TRUE);
}

//-------------------------------------------------------------------------------------------------
void RA3AIPlayer::updateExpansion( size_t i )
{
	Operation &op = m_ops[i];
	const RA3AI::TacticDef &tac = m_personality->strategicStates[op.state]->tactics[op.tactic];
	const Object *node = op.target != INVALID_ID ? TheGameLogic->findObjectByID(op.target) : nullptr;
	if (!node)
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	// (8C8790: each time the manager calls, every third frame, on whichever frames that is; ExactExpansion once a second)
	const Bool byTactics = tacticsAsOriginal();
	if (m_build && !(byTactics && tac.kind == RA3AI::TK_SIMPLE_EXPANSION) && now % LOGICFRAMES_PER_SECOND >= (byTactics ? 3u : 1u))
		return;
	const RA3AI::Personality &p = *m_personality;
	for (const Team &t : op.teams)
		for (ObjectID id : t.members)
		{
			Object *u = TheGameLogic->findObjectByID(id);
			if (!u)
				continue;
			const RA3AI::Unpacks &un = RA3AI::unpacksOf(u->getTemplate());
			if (!un.building || u->isDisabled() || RA3AI::usingPower(u) || !u->getAI())
				continue;
			RA3SpecialPowerModule *spm = RA3ObjectExtension::specialPowerModule(u, un.power);
			if (!spm || !spm->isReady())
				continue;
			// (rules 4, e19_exp) its ability's last failure at a place (no room there, or it got no nearer: lastFailedAt), not
			// seen yet: that place is not chosen for 60 s (STAND-IN, see findExpansionPlace)
			if (expandPlaceNew())
				if (const RA3SpecialAbilityUpdate *ab = RA3SpecialAbilityUpdate::replacingInto(u, un.building))
				{
					Coord3D failedAt;
					UnsignedInt failedFrame = 0;
					Int why = 0;
					UnsignedInt &seen = m_expandFailSeen[u->getID()];
					if (ab->lastFailedAt(failedAt, failedFrame, &why) && failedFrame > seen)
					{
						seen = failedFrame;
						if (reportFrames())
							say("%s: %s: an unpack failed at %.0f %.0f (%s): that place kept off 60 s",
							    TheNameKeyGenerator->keyToName(m_player->getPlayerNameKey()).str(), u->getTemplate()->getName().str(),
							    failedAt.x, failedAt.y, why ? "it got no nearer" : "no room");
						m_expandFailed.erase(std::remove_if(m_expandFailed.begin(), m_expandFailed.end(),
							[now](const ExpandFailed &f) { return now >= f.until; }), m_expandFailed.end());
						m_expandFailed.push_back({ failedAt, now + 60 * LOGICFRAMES_PER_SECOND });
					}
				}
			if (m_build)
			{
				Coord3D at;
				Real turned = 0.0f;
				if (tac.kind == RA3AI::TK_EXACT_EXPANSION)
				{
					// (8D0590, 8C84E0) the state's own heuristic says where, and by which mine
					const std::vector<RA3AI::StateDef::Target> &targets = p.strategicStates[op.state]->targets;
					if (targets.empty() || !m_build->placeToUnpack(u, un.building, *targets.front().def, at, turned))
						continue;
					for (const Object *n : m_nodes)
						if (distance2(*n->getPosition(), at) < distance2(*node->getPosition(), at))
							node = n;
					op.target = node->getID();
					if (TargetSlot *slot = slotOfTactic(op))
						slot->object = op.target;
				}
				else
				{
					// (8C8790) it goes to the mine, and unpacks once it is within Distance of it and not much higher or lower
					const Coord3D &to = *node->getPosition();
					if (distance2(*u->getPosition(), to) >= tac.distance * tac.distance || fabsf(u->getPosition()->z - to.z) >= 35.0f)
					{
						if (u->getAI()->isIdle())
							RA3Orders::aiMoveToPosition(u->getAI(), RA3Orders::ORIGIN_AI_PLAYER, &to, CMD_FROM_AI);
						continue;
					}
					m_build->whereToUnpack(u, un.power, un.building, at, turned);
				}
				RA3Orders::aiPlayerPowerAtLocation(u, spm, &at, turned, 0);
				m_build->noteExpander(u);
				continue;
			}
			// by the mine (told from where it is: its ability takes it there; a miner off work meanwhile): an outpost within Distance of it (the mine in its build radius); a refinery (ExactExpansion,
			// a nanocore) as one is put by a mine
			const Real reach = tac.kind == RA3AI::TK_EXACT_EXPANSION || un.building->isKindOf(KINDOF_CASH_GENERATOR)
			                   ? std::max(p.view.real("RefineryPlacementStartDistanceDelta"), 0.0f) +
			                     p.view.integer("RefineryPlacementNumberOfIncreaseTicksBeforeGivingUp", 3) *
			                     p.view.real("RefineryPlacementIncreaseTickAmount", 60.0f)
			                   : tac.distance;
			Coord3D pos;
			if (!findExpansionPlace(un.building, u, node, reach, pos))
			{
				if (reportFrames() && now % 300 < 30)
					say("%s: %s: no place for %s by the ore mine at %.0f %.0f",
					    TheNameKeyGenerator->keyToName(m_player->getPlayerNameKey()).str(), p.strategicStates[op.state]->name,
					    un.building->getName().str(), node->getPosition()->x, node->getPosition()->y);
				continue;
			}
			// OpenCNC (rules 4, E132 12-01, R43A-18; GGC_RA3_AI_UNPACK_SPOT_OLD) where and turned how as the original's 8893F0
			Real unpackAngle = INVALID_ANGLE;
			unpackSpot(u, un.power, un.building, pos, unpackAngle);
			RA3Orders::aiPlayerPowerAtLocation(u, spm, &pos, unpackAngle, 0);
			if (reportFrames())
				say("%s: %s: %s to unpack at %.0f %.0f", TheNameKeyGenerator->keyToName(m_player->getPlayerNameKey()).str(),
				    p.strategicStates[op.state]->name, u->getTemplate()->getName().str(), pos.x, pos.y);
		}
}

//-------------------------------------------------------------------------------------------------
Bool RA3AIPlayer::expansionOver( size_t i )
{
	Operation &op = m_ops[i];
	const Object *node = op.target != INVALID_ID ? TheGameLogic->findObjectByID(op.target) : nullptr;
	const Coord3D &at = node ? *node->getPosition() : op.at;
	Bool expander = FALSE;
	for (const Team &t : op.teams)
		for (ObjectID id : t.members)
			if (const Object *o = TheGameLogic->findObjectByID(id))
				if (RA3AI::unpacksOf(o->getTemplate()).building)
				{
					// (unpacking, or just now its building: not yet; what it saw has not got the building yet)
					if (RA3AI::usingPower(o) || o->isDestroyed() || o->isEffectivelyDead())
						return FALSE;
					expander = TRUE;
				}
	const char *me = TheNameKeyGenerator->keyToName(m_player->getPlayerNameKey()).str();
	const char *name = m_personality->strategicStates[op.state]->name;
	if (expander)
	{
		if (m_build || !node || !nodeTaken(node, nullptr))		// (8C84E0, 8C8790: it goes on while it has its unit)
			return FALSE;
		if (reportFrames())
			say("%s: %s: the ore mine at %.0f %.0f is someone else's", me, name, at.x, at.y);
		return TRUE;
	}
	// done: a building of its by the mine (there was none when it was chosen: ResourceNodeSearchRadius)
	const Real radius = m_personality->view.real("ResourceNodeSearchRadius", 500.0f);
	Bool done = FALSE;
	for (size_t k = 0; k < m_structures.size() && !done; ++k)
		done = distance2(m_structures[k], at) <= radius * radius;
	if (done)
		m_lastExpansionFrame = TheGameLogic->getFrame();
	if (reportFrames())
	{
		AsciiString members;
		for (const Team &t : op.teams)
			for (ObjectID id : t.members)
				if (const Object *o = TheGameLogic->findObjectByID(id))
				{
					members.concat(" ");
					members.concat(o->getTemplate()->getName());
				}
		say(done ? "%s: %s: expanded at %.0f %.0f" : "%s: %s: lost its expander (at %.0f %.0f; left:%s)", me, name, at.x, at.y,
		    members.str());
	}
	return TRUE;
}
