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

// RA3AITactics.cpp -- the skirmish computer's strategy as Red Alert 3 1.12 has it: the places it may go for, which of its strategic states goes
// for each, the tactics that do it and the teams these get together (AIStrategyManager 8D1020, AITargetManager 8C9F80, AITacticManager 8D6DD0,
// AITeamMaker 8DB240, E1). For Red Alert 3 and Uprising; GGC_RA3_AI_TACTICS_OLD=1 and the other games: RA3AIStrategy.cpp's operations.
//
//   - It has MaxStrategicTargets target slots. A slot goes stale SecondsTillTargetsExpire after it was filled unless a tactic at work holds it, and
//     at once when its object goes out of sight. A stale one is given to a strategic state, drawn by the states' scores among those that have fewer
//     than MaxTargets, and the state's target heuristics fill it, the highest Priority first (refreshTargets).
//   - Each frame the first filled slot nobody holds gets a tactic, drawn from its state's (pickTactic).
//   - A tactic's teams take nobody until enough units for MinUnits, strong enough for MinPowerAdvantage, can come at once (recruit). When all its
//     teams are complete the tactic begins: they go to the target together, an ordinary move; what they meet is their micromanagers' matter.
//   - When its target is gone its EndBehavior says what it does (finishTactic).
//
// A tactic is an Operation (m_ops), as before. Not here yet, by RA3AIStrategy.cpp's rules: who gets into transports, the expansions, the reactive
// defense, whether an attacker can reach its target (6B2D40), and which units go well together (8D9E20).
// ---------------------------------------------------------------------------

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameLogic/RA3AIPlayer.h"
#include "GameLogic/RA3AIBuild.h"

#include "Common/LogicSwitch.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/RA3GlobalSettings1C.h"
#include "Common/SageGame.h"
#include "Common/SageSettings/SageAIDataSettings.h"
#include "Common/Team.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/LogicRandomValue.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/RA3OpenContain.h"
#include "GameLogic/Module/RA3OreMinerBehavior.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3ConquerMetrics.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectResourceInfo.h"
#include "GameLogic/RA3BridgeView.h"
#include "GameLogic/RA3Orders.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/RA3Scripts.h"
#include "GameLogic/RA3Visibility.h"
#include "GameLogic/SageFsm.h"
#include "GameLogic/RA3Weapon/RA3Weapon.h"
#include "GameLogic/RA3Weapon/RA3WeaponTemplate.h"
#include "GameLogic/TerrainLogic.h"
#include "WWMath/DetMath.h"	// the logic's transcendental functions

#include <algorithm>
#include <cfloat>
#include <climits>
#include <cmath>

using RA3AI::distance2;
using RA3AI::reportFrames;
using RA3AI::say;
using namespace RA3GlobalSettings1C;

namespace
{

/// what a slot's target is to the computer (AITarget +40)
enum Whose { WHOSE_OWN = 1, WHOSE_ALLY = 2, WHOSE_FRIEND = 3, WHOSE_ENEMY = 4, WHOSE_NEUTRAL = 8, WHOSE_ANYONE = 15 };

const Int SET_SKIRMISH_AI_DEFENSE_TARGETS = 49;	// (RegisteredObjectSetId)
const Int SET_BASE_DEFENSES_AND_GARRISONS = 16;
const Real PI_AS_THERE = 3.1415927f, WHOLE_TURN = 6.2831855f;

UnsignedInt framesOf( Real seconds )
{
	return static_cast<UnsignedInt>(seconds * LOGICFRAMES_PER_SECOND);
}

Object *objectOf( ObjectID id )
{
	Object *o = id != INVALID_ID ? TheGameLogic->findObjectByID(id) : nullptr;
	return o != nullptr && !o->isEffectivelyDead() ? o : nullptr;
}

Real flat2( const Coord3D &a, const Coord3D &b )
{
	return (a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y);
}

Real space2( const Coord3D &a, const Coord3D &b )
{
	return flat2(a, b) + (a.z - b.z) * (a.z - b.z);
}

Bool hasKind( const Object *o, Int bit )
{
	return RA3GameObjectTemplate::of(o->getTemplate()).hasKindOfBit(bit);
}

/// (884F00) on land or on the water, as the data's Location allows
Bool locationTakes( const RA3AI::TargetDef &def, const Coord3D &at )
{
	const Bool water = TheTerrainLogic->isUnderwater(at.x, at.y);
	return (def.location & (water ? RA3AI::LOCATION_WATER : RA3AI::LOCATION_LAND)) != 0;
}

/// (the kinds of 88A500, 88A6D0: vt+12, 7DF6C0) every vital kind and no forbidden one; on the map, at a place its Location allows
Bool kindTakes( const RA3AI::TargetDef &def, const Object *o )
{
	return o != nullptr && !o->isDestroyed() && !o->isEffectivelyDead() && !def.vitalRA3.unknown && def.vitalRA3.allOf(o->getTemplate()) &&
		!def.forbiddenRA3.anyOf(o->getTemplate()) && !o->isOffMap() && locationTakes(def, *o->getPosition());
}

/// (7188A0) it was hit in the last whole seconds; by whom
Bool hitLately( const Object *o, Int seconds, ObjectID *by = nullptr )
{
	const BodyModuleInterface *body = o->getBodyModule();
	const UnsignedInt *hit = body ? body->getLastDamageTimestamp() : nullptr;
	if (hit == nullptr || *hit == 0 || *hit == 0xffffffff || *hit + static_cast<UnsignedInt>(seconds * LOGICFRAMES_PER_SECOND) < TheGameLogic->getFrame())
		return FALSE;
	if (by != nullptr)
		*by = body->getLastDamageInfo() ? body->getLastDamageInfo()->in.m_sourceID : INVALID_ID;
	return TRUE;
}

/// (68BE30) a cell the other way, water by land or land by water, that near
Bool nearShore( const Coord3D &at, Real distance )
{
	const RA3Pathfinder *grid = RA3Pathfinder::get();
	if (grid == nullptr)
		return FALSE;
	const Bool water = TheTerrainLogic->isUnderwater(at.x, at.y);
	const Int cells = static_cast<Int>(distance * 0.05f + 0.5f);
	Region3D map;
	TheTerrainLogic->getExtent(&map);
	for (Int i = -cells; i <= cells; ++i)
		for (Int j = -cells; j <= cells; ++j)
		{
			const Coord3D p = {at.x + i * 20.0f, at.y + j * 20.0f, at.z};
			if (i * i + j * j > cells * cells || p.x < map.lo.x || p.y < map.lo.y || p.x > map.hi.x || p.y > map.hi.y)
				continue;
			const RA3Pathfinder::RA3Cell *cell = grid->ra3NearestCell(p);
			if (cell != nullptr && (cell->type == 7 || cell->type == 1) != water)
				return TRUE;
		}
	return FALSE;
}

/// of any other than him who is not his ally
Bool isEnemyOf( const Player *me, const Object *o )
{
	return o->getTeam() != nullptr && me->getRelationship(o->getTeam()) == ENEMIES;
}

/// (54D210 and the like) the middle of those of a team that are not inside something; FALSE: none
Bool middleOf( const std::vector<Object *> &units, Coord3D &middle )
{
	middle.x = middle.y = middle.z = 0.0f;
	Int n = 0;
	for (const Object *o : units)
		if (o->getContainedBy() == nullptr)
		{
			middle.x += o->getPosition()->x;
			middle.y += o->getPosition()->y;
			middle.z += o->getPosition()->z;
			++n;
		}
	if (n == 0)
		return FALSE;
	middle.x /= n;
	middle.y /= n;
	middle.z /= n;
	return TRUE;
}

/// how the tactics it does are given their orders here; the others go by orderMember, updateExpansion
Bool isGroundAttack( Int kind )
{
	return kind == RA3AI::TK_SIMPLE_ATTACK || kind == RA3AI::TK_FLANK_ATTACK || kind == RA3AI::TK_DEFENSE_AVOIDANCE_ATTACK;
}

Bool isExpansion( Int kind )
{
	return kind == RA3AI::TK_SIMPLE_EXPANSION || kind == RA3AI::TK_EXACT_EXPANSION;
}

Bool stepsByOldRules( Int kind )
{
	return isExpansion(kind) || kind == RA3AI::TK_REACTIVE_DEFENSE || kind == RA3AI::TK_ROAMING_DEFENSE || kind == RA3AI::TK_SIMPLE_SIEGE;
}

} // namespace

//-------------------------------------------------------------------------------------------------
Bool RA3AIPlayer::tacticsAsOriginal()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_AI_TACTICS_OLD");
	return Sage::isRedAlert3Family() && RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

/// GGC_RA3_AI_RECRUIT_OLD=1: a team takes whoever teamTakes allows, the nearest first, one by one
static Bool recruitsAsOriginal()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_AI_RECRUIT_OLD");
	return !(old != nullptr && old[0] == '1');
}

/// GGC_RA3_AI_TACTIC_MOVE_OLD=1: each member is told by itself to attack-move there (orderMember)
static Bool movesAsOriginal()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_AI_TACTIC_MOVE_OLD");
	return !(old != nullptr && old[0] == '1');
}

const RA3AI::StateDef &RA3AIPlayer::stateOf( const Operation &op ) const
{
	return *m_personality->strategicStates[op.state];
}

const RA3AI::TacticDef &RA3AIPlayer::tacticOf( const Operation &op ) const
{
	return stateOf(op).tactics[op.tactic];
}

RA3AIPlayer::TargetSlot *RA3AIPlayer::slotOfTactic( const Operation &op )
{
	return op.slot >= 0 && op.slot < static_cast<Int>(m_slots.size()) ? &m_slots[op.slot] : nullptr;
}

RA3AIPlayer::Operation *RA3AIPlayer::tacticNumber( UnsignedInt id )
{
	for (Operation &op : m_ops)
		if (id != 0 && op.id == id)
			return &op;
	return nullptr;
}

/// the members that live
std::vector<Object *> RA3AIPlayer::livingOf( const Team &team ) const
{
	std::vector<Object *> out;
	for (ObjectID id : team.members)
		if (Object *o = objectOf(id))
			out.push_back(o);
	return out;
}

/// (88A790, 88A830) the enemies it goes for, those alike together, the first ones first
std::vector<std::vector<Int> > RA3AIPlayer::enemyGroups() const
{
	std::vector<std::vector<Int> > out;
	for (size_t i = m_ra3EnemyTable.size(); i-- > 0;)
	{
		if (out.empty() || m_ra3EnemyTable[i].score != m_ra3EnemyTable[i + 1].score)
			out.push_back(std::vector<Int>());
		out.back().push_back(m_ra3EnemyTable[i].player);
	}
	return out;
}

//-------------------------------------------------------------------------------------------------
//--- the targets (AITargetManager)
//-------------------------------------------------------------------------------------------------

/// (885350) the slot holds that
void RA3AIPlayer::aimSlot( TargetSlot &slot, const Object *object, const Coord3D &at, Int whose, Real radius )
{
	slot.object = object != nullptr ? object->getID() : INVALID_ID;
	slot.at = at;
	slot.firstAt = at;
	slot.whose = whose;
	slot.radius = radius;
	slot.valid = TRUE;
	slot.expired = FALSE;
	slot.filledAt = TheGameLogic->getFrame();
	slot.threats.clear();
	slot.threatsAt = 0;
}

/// (89D1C0) what it held is no more, or it holds nothing
Bool RA3AIPlayer::slotLost( const TargetSlot &slot ) const
{
	return slot.object != INVALID_ID ? objectOf(slot.object) == nullptr : !slot.valid;
}

Coord3D RA3AIPlayer::slotPlace( const TargetSlot &slot ) const
{
	const Object *o = objectOf(slot.object);
	return o != nullptr ? *o->getPosition() : slot.at;
}

/// (8A87D0) an enemy's thing (and what it is inside) that it does not see any more, or whose statuses are not the heuristic's any more, is no target
Bool RA3AIPlayer::slotHolds( const TargetSlot &slot ) const
{
	const Object *o = slot.object != INVALID_ID ? TheGameLogic->findObjectByID(slot.object) : nullptr;
	if (o == nullptr)
		return TRUE;		// (slotLost's matter)
	if (isEnemyOf(m_player, o) && RA3Visibility::hiddenFrom(o, m_player))
		return FALSE;
	const Object *in = o->getContainedBy();
	if (in != nullptr && isEnemyOf(m_player, in) && RA3Visibility::hiddenFrom(in, m_player))
		return FALSE;
	const RA3AI::StateDef *state = slot.state >= 0 ? m_personality->strategicStates[slot.state] : nullptr;
	return !slot.byStatuses || state == nullptr || slot.heuristic >= static_cast<Int>(state->targets.size()) ||
		RA3AI::targetStatusesTake(*state->targets[slot.heuristic].def, o);
}

/// (89D4D0) it is to be filled anew. Not while a tactic at work, or one with units being made for it, holds it; a lost one after a second, another
/// after SecondsTillTargetsExpire
Bool RA3AIPlayer::slotStale( const TargetSlot &slot )
{
	if (slot.expired)
		return TRUE;
	const Operation *op = tacticNumber(slot.tactic);
	if (op != nullptr && (op->started || op->unitsComing))
		return FALSE;
	const UnsignedInt now = TheGameLogic->getFrame();
	if (slotLost(slot))
		return now - slot.triedAt >= 15;
	return now - slot.filledAt >= framesOf(m_personality->secondsTillTargetsExpire);
}

/// one of the slots holds that object already (8A... Id_at716)
Bool RA3AIPlayer::isTargeted( const Object *object ) const
{
	for (const TargetSlot &s : m_slots)
		if (s.valid && s.object == object->getID())
			return TRUE;
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/** (884F60: a class for each kind) the heuristic fills the slot, or leaves it as it is */
//-------------------------------------------------------------------------------------------------
void RA3AIPlayer::fillSlot( TargetSlot &slot, const RA3AI::TargetDef &def, Bool expansion )
{
	const Real radius = def.threatRange;		// ThreatFinderRange, else DefaultThreatFindRadius
	const Int me = m_player->getPlayerIndex();
	Coord3D home = {0.0f, 0.0f, 0.0f};
	baseCenter(home);
	switch (def.kind)
	{
		// (8A7620; the ones by the shore 8A7EF0) what the enemies have; those it goes for first, then the next, unless HighestPriorityEnemyPlayersOnly
		case RA3AI::T_ENEMY_STRUCTURE:
		case RA3AI::T_ENEMY_UNIT:
		case RA3AI::T_ENEMY_STRUCTURE_SHORE:
		case RA3AI::T_ENEMY_UNIT_SHORE:
		{
			const Bool shore = def.kind == RA3AI::T_ENEMY_STRUCTURE_SHORE || def.kind == RA3AI::T_ENEMY_UNIT_SHORE;
			const Int set = def.kind == RA3AI::T_ENEMY_STRUCTURE || def.kind == RA3AI::T_ENEMY_STRUCTURE_SHORE ? SET_STRUCTURES : SET_UNITS;
			const Bool byThreat = def.sort == RA3AI::SORT_THREAT_TO_GROUND || def.sort == RA3AI::SORT_THREAT_TO_AIR || def.sort == RA3AI::SORT_THREAT_TO_WATER;
			if (def.sort != RA3AI::SORT_DISTANCE && !byThreat)
				return;		// (8A7620 knows no other)
			for (const std::vector<Int> &group : enemyGroups())
			{
				Object *best = nullptr;
				Real least = byThreat ? 9999999.0f : -1.0f;
				std::map<ObjectID, Int> votes;
				for (Int player : group)
				{
					for (ObjectID id : playerObjectSet(player, set))
					{
						// (8A7DF0)
						Object *o = objectOf(id);
						if (o == nullptr || (def.unique && isTargeted(o)) || !RA3AI::targetStatusesTake(def, o) || RA3Visibility::hiddenFrom(o, m_player) ||
						    !kindTakes(def, o) || (shore && !nearShore(*o->getPosition(), def.maxDistanceToShore)))
							continue;
						const Real key = byThreat ? threatAt(*o->getPosition(), def.sort) : flat2(*o->getPosition(), home);
						if (byThreat ? least > key : least < 0.0f || least > key)
						{
							least = key;
							best = o;
						}
					}
					// (by the distance each player of the group has a vote for the best so far, his own or one of those before him)
					if (best != nullptr && !byThreat)
						++votes[best->getID()];
				}
				if (!byThreat)
				{
					Int most = 0;
					for (const std::pair<const ObjectID, Int> &v : votes)
						if (v.second > most)
						{
							most = v.second;
							best = objectOf(v.first);
						}
				}
				if (best != nullptr)
				{
					slot.byStatuses = TRUE;
					aimSlot(slot, best, *best->getPosition(), WHOSE_ENEMY, radius);
					return;
				}
				if (def.primaryEnemiesOnly)
					return;
			}
			return;
		}
		// (8AE960) one of its own buildings: the one an enemy is nearest to (ClosestToEnemy), else any
		case RA3AI::T_FRIENDLY_STRUCTURE:
		{
			std::vector<Object *> all;
			Object *best = nullptr;
			Real least = FLT_MAX;
			for (ObjectID id : playerObjectSet(me, SET_STRUCTURES))
			{
				Object *o = objectOf(id);
				if (o == nullptr || (def.underAttack && !hitLately(o, 5)) || !kindTakes(def, o))
					continue;
				if (def.sort != RA3AI::SORT_CLOSEST_TO_ENEMY)
				{
					all.push_back(o);
					continue;
				}
				const Object *enemy = nearestEnemy(*o->getPosition(), 99999.0f, o);
				if (enemy != nullptr && flat2(*o->getPosition(), *enemy->getPosition()) < least)
				{
					least = flat2(*o->getPosition(), *enemy->getPosition());
					best = o;
				}
			}
			if (best == nullptr && !all.empty())
				best = all[GameLogicRandomValue(0, static_cast<Int>(all.size()) - 1)];
			if (best != nullptr)
				aimSlot(slot, best, *best->getPosition(), WHOSE_FRIEND, radius);
			return;
		}
		// (8AED10) a unit of its own, of its allies or of both that no slot holds: the nearest, or any
		case RA3AI::T_FRIENDLY_UNIT:
		{
			const Bool own = def.relationships == 0 || (def.relationships & 8) != 0;
			const Bool allies = def.relationships == 0 || ((def.relationships & 8) == 0 && (def.relationships & 1) != 0);
			std::vector<Object *> all;
			Object *best = nullptr;
			Real least = FLT_MAX;
			for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
			{
				const Player *p = ThePlayerList->getNthPlayer(i);
				if (p == nullptr || !(p == m_player ? own : allies && m_player->getRelationship(p->getDefaultTeam()) == ALLIES))
					continue;
				for (ObjectID id : playerObjectSet(i, SET_UNITS))
				{
					Object *o = objectOf(id);
					if (o == nullptr || isTargeted(o) || (def.underAttack && !hitLately(o, 5)) || !kindTakes(def, o))
						continue;
					all.push_back(o);
					if (best == nullptr || least > space2(*o->getPosition(), home))
					{
						least = space2(*o->getPosition(), home);
						best = o;
					}
				}
			}
			if (all.empty())
				return;
			if (def.sort != RA3AI::SORT_DISTANCE)
				best = all[GameLogicRandomValue(0, static_cast<Int>(all.size()) - 1)];
			aimSlot(slot, best, *best->getPosition(), WHOSE_FRIEND, radius);
			return;
		}
		// (89CE70) who hit one of its SKIRMISH_AI_DEFENSE_TARGETS in the last five seconds, or the vehicle he comes from; the nearest of them
		case RA3AI::T_UNDER_ATTACK_BY:
		{
			static const Int vehicle = RA3GameObjectTemplate::kindOfBit("VEHICLE");
			Object *best = nullptr;
			Real least = FLT_MAX;
			for (ObjectID id : playerObjectSet(me, SET_SKIRMISH_AI_DEFENSE_TARGETS))
			{
				const Object *mine = objectOf(id);
				ObjectID by = INVALID_ID;
				if (mine == nullptr || !hitLately(mine, 5, &by))
					continue;
				Object *who = TheGameLogic->findObjectByID(by);
				if (who != nullptr)
					if (Object *from = TheGameLogic->findObjectByID(who->getProducerID()))
						if (hasKind(from, vehicle))
							who = from;
				if (kindTakes(def, who) && flat2(*who->getPosition(), home) < least)
				{
					least = flat2(*who->getPosition(), home);
					best = who;
				}
			}
			if (best != nullptr)
				aimSlot(slot, best, *best->getPosition(), WHOSE_ENEMY, radius);
			return;
		}
		// (8A7240) an enemy's garrison with someone in it that no slot holds: the nearest to its base
		case RA3AI::T_ENEMY_GARRISON:
			if (m_build && !m_build->baseBy(def, home))
				return;
			for (const std::vector<Int> &group : enemyGroups())
			{
				static const Int garrison = RA3GameObjectTemplate::kindOfBit("GARRISON");
				Object *best = nullptr;
				Real least = 0.0f;
				for (const Seen &s : m_seen)
				{
					Object *o = s.obj;
					const Player *owner = o->getControllingPlayer();
					if (owner == nullptr || !hasKind(o, garrison) || std::find(group.begin(), group.end(), owner->getPlayerIndex()) == group.end() ||
					    isTargeted(o) || !kindTakes(def, o) || o->getContain() == nullptr || o->getContain()->getContainCount() == 0)
						continue;
					if (best == nullptr || least > flat2(*o->getPosition(), home))
					{
						least = flat2(*o->getPosition(), home);
						best = o;
					}
				}
				if (best != nullptr)
				{
					aimSlot(slot, best, *best->getPosition(), WHOSE_ENEMY, radius);
					return;
				}
				if (def.primaryEnemiesOnly)
					return;
			}
			return;
		// (8A7F40, 88A590) a neutral one with nobody in it that no slot holds, likewise
		case RA3AI::T_NEUTRAL_GARRISON:
		{
			static const Int garrison = RA3GameObjectTemplate::kindOfBit("GARRISON");
			if (m_build && !m_build->baseBy(def, home))
				return;
			Object *best = nullptr;
			Real least = 0.0f;
			for (const Seen &s : m_seen)
			{
				Object *o = s.obj;
				if (s.relation != 4 || !hasKind(o, garrison) || o->getContain() == nullptr || o->getContain()->getContainCount() != 0 || isTargeted(o) || !kindTakes(def, o) ||
				    (best != nullptr && least <= flat2(*o->getPosition(), home)))
					continue;
				least = flat2(*o->getPosition(), home);
				best = o;
			}
			if (best != nullptr)
				aimSlot(slot, best, *best->getPosition(), WHOSE_OWN | WHOSE_NEUTRAL, radius);
			return;
		}
		// (89CAA0, 8A80F0) a vehicle its crew has left (UNMANNED, the neutral player's) that it sees: the nearest to its base
		case RA3AI::T_HUSK:
		{
			const Int SET_VEHICLES = 24;	// (RegisteredObjectSetId)
			Object *best = nullptr;
			Real least = FLT_MAX;
			for (ObjectID id : playerObjectSet(ThePlayerList->getNeutralPlayer()->getPlayerIndex(), SET_VEHICLES))
			{
				Object *o = objectOf(id);
				if (o == nullptr || !o->isDisabledByType(DISABLED_UNMANNED) || (def.unique && isTargeted(o)) || RA3Visibility::hiddenFrom(o, m_player) || !kindTakes(def, o) ||
				    least <= flat2(*o->getPosition(), home))
					continue;
				least = flat2(*o->getPosition(), home);
				best = o;
			}
			if (best != nullptr)
				aimSlot(slot, best, *best->getPosition(), WHOSE_NEUTRAL, radius);
			return;
		}
		// (88F960) a neutral crate, the nearest to its main building
		case RA3AI::T_CRATE:
		{
			static const Int crate = RA3GameObjectTemplate::kindOfBit("CRATE");
			const Object *from = mainBuildingOf(me);
			Object *best = nullptr;
			Real least = FLT_MAX;
			if (from == nullptr)
				return;
			for (const Seen &s : m_seen)
			{
				if (s.relation != 4 || !hasKind(s.obj, crate) || !kindTakes(def, s.obj) || least <= flat2(*s.obj->getPosition(), *from->getPosition()))
					continue;
				least = flat2(*s.obj->getPosition(), *from->getPosition());
				best = s.obj;
			}
			if (best != nullptr)
				aimSlot(slot, best, *best->getPosition(), WHOSE_ANYONE, radius);
			return;
		}
		// (8A8190) the object of that name, whether it lives or not, of one the data's relations take
		case RA3AI::T_NAMED_OBJECT:
		{
			Object *o = def.targetName.isEmpty() ? nullptr : RA3Scripts::findNamedObject(def.targetName.str());
			if (o == nullptr || o->isOffMap() || !locationTakes(def, *o->getPosition()) || (def.unique && isTargeted(o)))
				return;
			enum { ALLIES_BIT = 1, ENEMIES_BIT = 2, NEUTRAL_BIT = 4 };
			Int whose = WHOSE_ANYONE;
			if (def.relationships != 0)
			{
				const Relationship his = o->getTeam() ? m_player->getRelationship(o->getTeam()) : NEUTRAL;
				if ((def.relationships & (his == ALLIES ? ALLIES_BIT : his == ENEMIES ? ENEMIES_BIT : NEUTRAL_BIT)) == 0)
					return;
				whose = ((def.relationships & ALLIES_BIT) ? WHOSE_ALLY : 0) | ((def.relationships & ENEMIES_BIT) ? WHOSE_ENEMY : 0) |
					((def.relationships & NEUTRAL_BIT) ? WHOSE_NEUTRAL : 0);
			}
			aimSlot(slot, o, *o->getPosition(), whose, radius);
			return;
		}
		// (8A8620)
		case RA3AI::T_WAYPOINT:
			if (const Waypoint *way = def.targetName.isEmpty() ? nullptr : TheTerrainLogic->getWaypointByName(def.targetName))
				if (!def.unique || !slotAt(*way->getLocation()))
					aimSlot(slot, nullptr, *way->getLocation(), 0, radius);
			return;
		// (88FAB0) the first of the team of that name that is on the map where Location allows
		case RA3AI::T_TEAM:
		{
			std::vector<Object *> members;
			if (::Team *team = def.targetName.isEmpty() || TheTeamFactory == nullptr ? nullptr : TheTeamFactory->findTeam(def.targetName))
				for (DLINK_ITERATOR<Object> it = team->iterate_TeamMemberList(); !it.done(); it.advance())
					members.push_back(it.cur());
			if (members.empty() && !def.targetName.isEmpty())
				collectAITeamMembers(def.targetName.str(), members);
			for (Object *o : members)
				if (o != nullptr && !o->isEffectivelyDead() && !o->isOffMap() && locationTakes(def, *o->getPosition()))
				{
					aimSlot(slot, o, *o->getPosition(), WHOSE_ANYONE, radius);
					return;
				}
			return;
		}
		// (89C530) the beacon a human ally has put down for it, of that type
		case RA3AI::T_BEACON:
		{
			ObjectID id = INVALID_ID;
			Coord3D at = {0.0f, 0.0f, 0.0f};
			if (!getBeaconTarget(def.beaconType, id, at) || !locationTakes(def, at))
				return;
			const Object *o = objectOf(id);
			if (id == INVALID_ID || o != nullptr)
				aimSlot(slot, o, o ? *o->getPosition() : at, WHOSE_ALLY, radius);
			return;
		}
		// (8AF0A0)
		case RA3AI::T_HELP:
			if (Object *o = whoNeedsHelp())
				aimSlot(slot, o, *o->getPosition(), WHOSE_ALLY, radius);
			return;
		// (89C6A0)
		case RA3AI::T_BRIDGE:
			if (Object *o = bridgeToMend())
				aimSlot(slot, o, *o->getPosition(), WHOSE_ANYONE, radius);
			return;
		// (8A82D0) a tech building (NEUTRAL_TECH) that is not an ally's, stands, has no enemy within MinDistanceFromEnemy and that no slot holds: the
		// nearest within SearchRange
		case RA3AI::T_TECH_BUILDING:
		{
			Object *best = nullptr;
			Real least = 0.0f;
			for (ObjectID id : globalObjectSet(SET_NEUTRAL_TECH))
			{
				Object *o = objectOf(id);
				if (o == nullptr || o->getControllingPlayer() == m_player || (o->getTeam() && m_player->getRelationship(o->getTeam()) == ALLIES) ||
				    !kindTakes(def, o) || o->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) || isTargeted(o))
					continue;
				const Real distance = flat2(*o->getPosition(), home);
				if ((best != nullptr && least <= distance) || distance > def.searchRange * def.searchRange ||
				    (def.minDistanceFromEnemy > 0.0f && nearestEnemy(*o->getPosition(), def.minDistanceFromEnemy, nullptr, TRUE) != nullptr))
					continue;
				least = distance;
				best = o;
			}
			if (best != nullptr)
				aimSlot(slot, best, *best->getPosition(), WHOSE_NEUTRAL | WHOSE_ENEMY, radius);
			return;
		}
		// (8AF430) a place round its main base (its data ask for the oldest one), at most SearchRange away: of ten drawn, in forty tries at most, that
		// are on the map and where Location allows, the nearest to it, or the one least threatened
		case RA3AI::T_POINT:
		{
			const Bool byThreat = def.sort == RA3AI::SORT_THREAT_TO_GROUND || def.sort == RA3AI::SORT_THREAT_TO_AIR || def.sort == RA3AI::SORT_THREAT_TO_WATER;
			if (!baseCenter(home))
				return;
			Region3D map;
			TheTerrainLogic->getExtent(&map);
			std::vector<Coord3D> points;
			for (Int n = 0; n < 40 && points.size() < 10; ++n)
			{
				const Real angle = GameLogicRandomValueReal(0.0f, WHOLE_TURN);
				const Real away = std::sqrt(GameLogicRandomValueReal(0.0f, 1.0f)) * def.searchRange;	// (600CF0, its fifth: evenly over the circle)
				const Coord3D p = {home.x + DETMATH_cosf(angle) * away, home.y + DETMATH_sinf(angle) * away, 0.0f};
				// (its x is held against the map's upper y, not its y: 8AF5A4; an original bug, kept)
				if (p.x >= map.lo.x && map.hi.x >= p.x && p.y >= map.lo.y && map.hi.y >= p.x && locationTakes(def, p))
					points.push_back(p);
			}
			if (points.empty() || (!byThreat && def.sort != RA3AI::SORT_DISTANCE))
				return;
			const Coord3D *best = nullptr;
			Real least = FLT_MAX;
			for (const Coord3D &p : points)
			{
				const Real key = byThreat ? threatAt(p, def.sort) : flat2(p, home);
				if (least > key)
				{
					least = key;
					best = &p;
				}
			}
			if (best == nullptr)
				return;
			const Coord3D at = {best->x, best->y, TheTerrainLogic->getGroundHeight(best->x, best->y)};
			aimSlot(slot, nullptr, at, 0, radius);
			return;
		}
		// (89C9A0) Expansion; an expansion's UnpackBuildingPlacement as before (8D0590: RA3AIBuild)
		default:
		{
			if (m_build && def.kind == RA3AI::T_EXPANSION)
			{
				if (Object *node = m_build->nodeToExpandTo(def))
					aimSlot(slot, node, *node->getPosition(), WHOSE_ANYONE, radius);
				return;
			}
			std::vector<ObjectID> used;
			if (def.unique)
				for (const TargetSlot &s : m_slots)
					if (s.valid && s.object != INVALID_ID)
						used.push_back(s.object);
			std::vector<Object *> found;
			findTargets(def, found, 1, used, expansion);
			if (!found.empty())
				aimSlot(slot, found.front(), *found.front()->getPosition(), WHOSE_ANYONE, radius);
			return;
		}
	}
}

/// (8A0460) a slot aims at that very place
Bool RA3AIPlayer::slotAt( const Coord3D &place ) const
{
	return std::any_of(m_slots.begin(), m_slots.end(), [&](const TargetSlot &s) {
		const Coord3D at = slotPlace(s);
		return s.valid && at.x == place.x && at.y == place.y && at.z == place.z;
	});
}

const Player *RA3AIPlayer::humanAlly() const
{
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
	{
		const Player *p = ThePlayerList->getNthPlayer(i);
		if (p != nullptr && p != m_player && p->getPlayerType() == PLAYER_HUMAN && m_player->getRelationship(p->getDefaultTeam()) == ALLIES)
			return p;
	}
	return nullptr;
}

/** (8AF0A0) whom its human ally wants helped. Told to help (8B2710): the nearest to its base of his VICTORY_STRUCTURES, else of his units, hit in the
	* last four seconds. Else the one of his units with the most round it, 300 far, of what is theirs, by what it cost; without units his main building */
Object *RA3AIPlayer::whoNeedsHelp() const
{
	const Int SET_VICTORY_STRUCTURES_THERE = 32;	// (RegisteredObjectSetId)
	const Player *ally = humanAlly();
	if (ally == nullptr)
		return nullptr;
	const Int his = ally->getPlayerIndex();
	if (m_strategicDirective == DIR_HELP)
	{
		Coord3D home = {0.0f, 0.0f, 0.0f};
		baseCenter(home);
		for (const Int set : {SET_VICTORY_STRUCTURES_THERE, static_cast<Int>(SET_UNITS)})
		{
			Object *best = nullptr;
			Real least = 0.0f;
			for (ObjectID id : playerObjectSet(his, set))
			{
				Object *o = objectOf(id);
				if (o == nullptr || !hitLately(o, 4) || (best != nullptr && least <= space2(*o->getPosition(), home)))
					continue;
				least = space2(*o->getPosition(), home);
				best = o;
			}
			if (best != nullptr)
				return best;
		}
	}
	Object *best = nullptr;
	Int most = 0;
	for (ObjectID id : playerObjectSet(his, SET_UNITS))
	{
		Object *o = objectOf(id);
		if (o == nullptr)
			continue;
		Int worth = 0;
		for (const Seen &s : m_seen)
		{
			const Real reach = 300.0f + s.obj->getGeometryInfo().getBoundingCircleRadius();
			if ((s.relation == 8 || s.relation == 1) && flat2(*s.obj->getPosition(), *o->getPosition()) <= reach * reach)
				worth += RA3ObjectResourceInfo::of(s.obj->getTemplate()).getBuildCost();
		}
		if (worth > most)
		{
			most = worth;
			best = o;
		}
	}
	return best ? best : const_cast<Object *>(mainBuildingOf(his));
}

/// (89C6A0) of a bridge with a part gone the first of its two gatehouses that the first of its units on the ground gets to
Object *RA3AIPlayer::bridgeToMend() const
{
	static const Int bridge = RA3GameObjectTemplate::kindOfBit("BRIDGE"), immobile = RA3GameObjectTemplate::kindOfBit("IMMOBILE"),
		aircraft = RA3GameObjectTemplate::kindOfBit("AIRCRAFT");
	const RA3Pathfinder *paths = RA3Pathfinder::get();
	const Object *goer = nullptr;
	for (ObjectID id : playerObjectSet(m_player->getPlayerIndex(), SET_UNITS))
	{
		const Object *o = objectOf(id);
		if (goer == nullptr && o != nullptr && !hasKind(o, immobile) && !hasKind(o, aircraft))
			goer = o;
	}
	const RA3AIUpdateInterface *ai = goer ? RA3AIUpdateInterface::fromAI(goer->getAI()) : nullptr;
	if (ai == nullptr || paths == nullptr)
		return nullptr;
	for (const Seen &s : m_seen)
	{
		if (!hasKind(s.obj, bridge))
			continue;
		const RA3BridgeView *view = nullptr;
		for (BehaviorModule **m = s.obj->getBehaviorModules(); *m && view == nullptr; ++m)
			view = dynamic_cast<const RA3BridgeView *>(*m);
		Bool whole = TRUE;
		for (Int i = 0; view && i < view->getPartCount(); ++i)
			whole = whole && objectOf(view->getPartID(i)) != nullptr;
		if (view == nullptr || whole)
			continue;
		for (Int i = 0; i < 2; ++i)
			if (Object *house = objectOf(view->getPartID(i)))
				if (paths->ra3SurfacesReach(ai->getRA3LocomotorSet().getValidRA3Surfaces(), *goer->getPosition(), *house->getPosition(), house->getID()))
					return house;
	}
	return nullptr;
}

/// (89CC40, 88FBA0) what the enemies within 400 of a place could do there: to anything (ThreatToGround: 86E410 with no victim); to an aircraft of
/// its own, to its ships: still by their worth
Real RA3AIPlayer::threatAt( const Coord3D &at, Int sort ) const
{
	Real threat = 0.0f;
	for (const Seen *s : m_threats)
		if (flat2(*s->obj->getPosition(), at) <= 400.0f * 400.0f)
			threat += sort == RA3AI::SORT_THREAT_TO_GROUND ? RA3ConquerMetrics::dps(s->obj->getTemplate(), nullptr) : RA3AI::worthOf(s->obj);
	return threat;
}

/// (9942C0 with the filters of 8AE960 and 8BA820) the nearest enemy thing that is on the map and that the viewer sees (nullptr: the computer does).
/// noWalls: 8A82D0's, without the kinds of walls
Object *RA3AIPlayer::nearestEnemy( const Coord3D &at, Real within, const Object *viewer, Bool noWalls ) const
{
	static const Int wall[] = {RA3GameObjectTemplate::kindOfBit("WALL_SEGMENT"), RA3GameObjectTemplate::kindOfBit("WALL_HUB"), RA3GameObjectTemplate::kindOfBit("WALL_PIECE")};
	Object *best = nullptr;
	Real least = 0.0f;
	for (const Seen *s : m_foes)
	{
		Object *o = s->obj;
		if (o->isEffectivelyDead() || o->isOffMap() || (viewer ? RA3Visibility::hiddenInScan(o, viewer) : RA3Visibility::hiddenFrom(o, m_player)) ||
		    (noWalls && (hasKind(o, wall[0]) || hasKind(o, wall[1]) || hasKind(o, wall[2]))))
			continue;
		const Real distance = flat2(*o->getPosition(), at), reach = within + o->getGeometryInfo().getBoundingCircleRadius();
		if (distance <= reach * reach && (best == nullptr || distance < least))
		{
			best = o;
			least = distance;
		}
	}
	return best;
}

/// (8AF9E0) the state the next slot is for, drawn by their scores: those on, not out (stateOut), with a target heuristic, that hold fewer slots than
/// MaxTargets; -1: none
Int RA3AIPlayer::drawState()
{
	const RA3AI::Personality &p = *m_personality;
	std::vector<std::pair<Int, Real> > all;
	Real sum = 0.0f;
	for (size_t i = 0; i < p.strategicStates.size(); ++i)
	{
		const RA3AI::StateDef &state = *p.strategicStates[i];
		if (!m_strategicOn[i] || stateOut(static_cast<Int>(i)) || state.targets.empty())
			continue;
		Int held = 0;
		for (const TargetSlot &s : m_slots)
			held += s.state == static_cast<Int>(i) ? 1 : 0;
		if (held >= state.maxTargets)
			continue;
		// (the score it had when the states were scored last, not a new one)
		all.push_back({static_cast<Int>(i), i < m_strategicScore.size() ? m_strategicScore[i] : stateScore(state)});
		sum += all.back().second;
	}
	if (all.empty())
		return -1;
	Real drawn = GameLogicRandomValueReal(0.0f, sum);
	for (const std::pair<Int, Real> &s : all)
	{
		drawn -= s.second;
		if (drawn < 0.0f)
			return s.first;
	}
	return -1;
}

/// (8BE050) the state's target heuristics are tried until one fills the slot: the highest Priority first, one of those alike drawn
void RA3AIPlayer::giveSlot( TargetSlot &slot, Int stateIndex )
{
	const RA3AI::StateDef &state = *m_personality->strategicStates[stateIndex];
	Bool expansion = FALSE;
	for (const RA3AI::TacticDef &tactic : state.tactics)
		if ((tactic.difficulties & (1 << m_level)) && isExpansion(tactic.kind))
		{
			for (const RA3AI::TeamDef &team : tactic.teams)
				expansion = expansion || !team.create.empty();
			break;
		}
	slot.state = stateIndex;
	std::vector<Bool> tried(state.targets.size(), FALSE);
	for (size_t n = 0; n < tried.size() && !slot.valid; ++n)
	{
		std::vector<Int> best;
		Int highest = INT_MIN;
		for (size_t i = 0; i < tried.size(); ++i)
		{
			if (tried[i] || state.targets[i].priority < highest)
				continue;
			if (state.targets[i].priority > highest)
				best.clear();
			highest = state.targets[i].priority;
			best.push_back(static_cast<Int>(i));
		}
		const Int i = best[GameLogicRandomValue(0, static_cast<Int>(best.size()) - 1)];
		tried[i] = TRUE;
		slot.heuristic = i;
		slot.byStatuses = FALSE;
		fillSlot(slot, *state.targets[i].def, expansion);
	}
	slot.triedAt = TheGameLogic->getFrame();
}

/// (8BE3F0; 8BDCC0) every slot looked at: a stale one's tactic ends, and it is given to a state again
void RA3AIPlayer::refreshTargets()
{
	m_slots.resize(std::max(m_personality->maxStrategicTargets, 0));
	for (size_t i = 0; i < m_slots.size(); ++i)
	{
		if (!slotHolds(m_slots[i]))
			m_slots[i].expired = TRUE;
		if (!slotStale(m_slots[i]))
			continue;
		const UnsignedInt holder = m_slots[i].tactic, tried = m_slots[i].triedAt;
		m_slots[i] = TargetSlot();
		m_slots[i].triedAt = tried;
		for (size_t k = 0; k < m_ops.size(); ++k)
			if (holder != 0 && m_ops[k].id == holder)
			{
				endTactic(k);
				break;
			}
		const Int state = drawState();
		if (state >= 0)
			giveSlot(m_slots[i], state);
	}
}

//-------------------------------------------------------------------------------------------------
//--- the tactics (AITacticManager)
//-------------------------------------------------------------------------------------------------

/// (8BC010: +8 of the states' list) a state one of whose tactics ended is out until the states are scored again
Bool RA3AIPlayer::stateOut( Int state ) const
{
	return state < static_cast<Int>(m_stateOutUntil.size()) && TheGameLogic->getFrame() < m_stateOutUntil[state];
}

/// (8BC010) the tactic is over: its units are free where they are, with the orders they have; the slot is stale
void RA3AIPlayer::endTactic( size_t i )
{
	const Operation op = m_ops[i];
	if (reportFrames())
		say("%s: %s ends", TheNameKeyGenerator->keyToName(m_player->getPlayerNameKey()).str(), stateOf(op).name);
	m_ops.erase(m_ops.begin() + i);
	m_stateOutUntil.resize(m_personality->strategicStates.size(), 0);
	m_stateOutUntil[op.state] = m_nextStates;
	if (op.slot >= 0 && op.slot < static_cast<Int>(m_slots.size()) && m_slots[op.slot].tactic == op.id)
	{
		m_slots[op.slot].tactic = 0;
		m_slots[op.slot].expired = TRUE;
	}
}

/// (8D3540, 8C9140) a tactic of that state, with a team for each of its templates, holding that slot (-1: none)
void RA3AIPlayer::startTactic( Int state, Int tactic, Int slot )
{
	Operation op;
	op.state = state;
	op.tactic = tactic;
	op.slot = slot;
	op.target = INVALID_ID;
	if (!baseCenter(op.at))
		op.at.zero();
	op.started = FALSE;
	op.retreating = FALSE;
	op.lift = 0;
	op.liftSince = 0;
	op.since = op.next = TheGameLogic->getFrame();
	op.id = ++m_tacticNumber;
	const RA3AI::StateDef &def = *m_personality->strategicStates[state];
	if (slot >= 0)
	{
		TargetSlot &s = m_slots[slot];
		s.tactic = op.id;
		op.target = s.object;
		op.at = slotPlace(s);
		op.targetKind = def.targets[s.heuristic].def->kind;
		op.beaconKind = def.targets[s.heuristic].def->beaconType;
	}
	for (size_t k = 0; k < def.tactics[tactic].teams.size(); ++k)
	{
		Team team;
		team.def = static_cast<Int>(k);
		op.teams.push_back(team);
	}
	op.aim = op.at;
	m_ops.push_back(op);
	if (reportFrames() && def.tactics[tactic].kind != RA3AI::TK_NULL)
	{
		const Object *t = objectOf(op.target);
		say("%s: %s (%s) against %s", TheNameKeyGenerator->keyToName(m_player->getPlayerNameKey()).str(), def.name, def.tactics[tactic].name,
		    t ? t->getTemplate()->getName().str() : "-");
	}
}

/// (vt+20: 880560, 8A70C0, 6D6530, 8D3A80, 8D3C60) it may begin now, with that slot or none
Bool RA3AIPlayer::mayStart( const RA3AI::TacticDef &tactic, Bool hasSlot )
{
	switch (tactic.kind)
	{
		case RA3AI::TK_SIMPLE_ATTACK:
		case RA3AI::TK_FLANK_ATTACK:
		case RA3AI::TK_DEFENSE_AVOIDANCE_ATTACK:
		case RA3AI::TK_STATIC_DEFENSE:
			return hasSlot;
		// a siege weapon of its own that is free
		case RA3AI::TK_SIMPLE_SIEGE:
		{
			static const Int siege = RA3GameObjectTemplate::kindOfBit("SIEGE_WEAPON");
			if (hasSlot)
				for (ObjectID id : playerObjectSet(m_player->getPlayerIndex(), SET_UNITS))
					if (const Object *o = objectOf(id))
						if (hasKind(o, siege) && !inOperation(id))
							return TRUE;
			return FALSE;
		}
		// one of them at a time
		case RA3AI::TK_REACTIVE_DEFENSE:
		case RA3AI::TK_HUNT:
			for (const Operation &op : m_ops)
				if (tacticOf(op).kind == tactic.kind)
					return FALSE;
			return TRUE;
		default:
			return TRUE;
	}
}

/// (884DE0, 884E30) its state has MaxRunningCopies of its tactics, or MaxInactiveCopies that are not at work
Bool RA3AIPlayer::copiesFull( Int state, Bool inactiveToo ) const
{
	const RA3AI::StateDef &def = *m_personality->strategicStates[state];
	Int all = 0, inactive = 0;
	for (const Operation &op : m_ops)
		if (op.state == state)
		{
			++all;
			inactive += op.started ? 0 : 1;
		}
	return (def.maxCopies >= 0 && all >= def.maxCopies) || (inactiveToo && def.maxInactiveCopies >= 0 && inactive >= def.maxInactiveCopies);
}

/// (89D720, 8D0300) the first filled slot that waits for a tactic gets one of its state's, drawn. When its state has enough of them, or that one may
/// not begin, nothing else is tried this time
void RA3AIPlayer::pickTactic()
{
	for (size_t i = 0; i < m_slots.size(); ++i)
	{
		const TargetSlot &slot = m_slots[i];
		if (slot.tactic != 0 || slotLost(slot) || !slot.valid || slot.expired)
			continue;
		const RA3AI::StateDef &state = *m_personality->strategicStates[slot.state];
		std::vector<Int> all;
		for (size_t k = 0; k < state.tactics.size(); ++k)
			if (state.tactics[k].difficulties & (1 << m_level))
				all.push_back(static_cast<Int>(k));
		if (all.empty() || copiesFull(slot.state, FALSE))
			return;
		const Int tactic = all[GameLogicRandomValue(0, static_cast<Int>(all.size()) - 1)];
		if (mayStart(state.tactics[tactic], TRUE))
			startTactic(slot.state, tactic, static_cast<Int>(i));
		return;
	}
}

/// (8D0390) a Targetless tactic of a state that is on needs no slot: the first that may begin does, one at a time
void RA3AIPlayer::startTargetless()
{
	for (size_t i = 0; i < m_personality->strategicStates.size(); ++i)
	{
		if (!m_strategicOn[i])
			continue;
		const RA3AI::StateDef &state = *m_personality->strategicStates[i];
		for (size_t k = 0; k < state.tactics.size(); ++k)
			if ((state.tactics[k].difficulties & (1 << m_level)) && state.tactics[k].targetless && !copiesFull(static_cast<Int>(i), TRUE) &&
			    mayStart(state.tactics[k], FALSE))
			{
				startTactic(static_cast<Int>(i), static_cast<Int>(k), -1);
				return;
			}
	}
}

/// (8D3D50) the dead are off its lists, and a team at work without anyone; TRUE: it goes on
Bool RA3AIPlayer::tacticGoesOn( size_t i )
{
	Operation &op = m_ops[i];
	const RA3AI::TacticDef &tactic = tacticOf(op);
	Bool making = FALSE;
	Int active = 0;
	for (size_t t = op.teams.size(); t-- > 0;)
	{
		Team &team = op.teams[t];
		team.members.erase(std::remove_if(team.members.begin(), team.members.end(), [this](ObjectID id) {
			const Object *o = objectOf(id);
			return o == nullptr || o->getControllingPlayer() != m_player;
		}), team.members.end());
		if (!team.active)
			continue;
		making = making || team.waiting;
		if (team.members.empty())
			op.teams.erase(op.teams.begin() + t);
		else
			++active;
	}
	if (!making || active == 0)
	{
		const TargetSlot *slot = slotOfTactic(op);
		if (op.started ? !tactic.teams.empty() && active == 0 : !op.unitsComing && slot != nullptr && slot->expired)
			return FALSE;
	}
	// home again after a retreat with DisbandAfterRetreatTeamSize or fewer
	for (const Team &team : op.teams)
		if (team.active)
		{
			if (team.micro.prevState == 1 && team.micro.state == 8 && static_cast<Int>(team.members.size()) <= tactic.disbandAfterRetreat)
				return FALSE;
			break;
		}
	return !tactic.endIfStateTurnsOff || m_strategicOn[op.state];
}

/// (8C95A0) its teams complete, it begins at its next look; then its orders; now and then whether it still makes sense (checkTactic)
void RA3AIPlayer::runTactic( size_t i )
{
	Operation &op = m_ops[i];
	const RA3AI::TacticDef &tactic = tacticOf(op);
	const UnsignedInt now = TheGameLogic->getFrame();
	if (!op.complete)
	{
		for (const Team &team : op.teams)
			if (!team.active)
				return;
		op.complete = !op.teams.empty();
		if (!op.complete)
			return;
	}
	const Real kick = SageAIDataSettings::get().m_tacticsEmergencyKickPeriod;
	if (!op.started)
	{
		if (op.completeSince == 0)
		{
			op.completeSince = now;
			return;
		}
		const TargetSlot *slot = slotOfTactic(op);
		if (!tactic.targetless && (slot == nullptr || !slot->valid))
			return;
		op.started = TRUE;
		const Int period = static_cast<Int>(std::ceil(kick * LOGICFRAMES_PER_SECOND));
		if (reportFrames())
			say("%s: %s goes", TheNameKeyGenerator->keyToName(m_player->getPlayerNameKey()).str(), stateOf(op).name);
		const UnsignedInt id = op.id;
		beginTactic(i);
		if (Operation *still = tacticNumber(id))
			still->checkAt = now + GameLogicRandomValue(period >> 1, (3 * period) >> 1);
		return;
	}
	const UnsignedInt id = op.id;
	stepTactic(i);
	if (i < m_ops.size() && m_ops[i].id == id && m_ops[i].checkAt <= now)
		checkTactic(i);
}

/// (8AE8F0, 8AE860) every team is where it was sent: for longer than MaxTeamIdleTime (87FA70), or idle, all of its members there (8ACB40)
Bool RA3AIPlayer::teamsReady( const Operation &op ) const
{
	static const Int parked = RA3WeaponStatuses::statusIndex("PARKED_AT_AIRFIELD");
	const UnsignedInt now = TheGameLogic->getFrame();
	for (const Team &team : op.teams)
	{
		const RA3AI::MicroDef *micro = tacticOf(op).teams[team.def].micro;
		if (now > team.micro.stateSince + framesOf(micro ? micro->maxTeamIdleTime : 30.0f))
			continue;
		if (team.micro.state != 8)
			return FALSE;
		for (const Object *o : livingOf(team))
		{
			const AIUpdateInterface *ai = o->getAI();
			if (ai == nullptr || ai->isIdle() || RA3WeaponStatuses::isOn(o, parked))
				continue;
			const auto still = team.micro.still.find(o->getID());
			if (micro == nullptr || still == team.micro.still.end() || now <= still->second.since + framesOf(micro->unitIdleTime))
				return FALSE;
		}
	}
	return TRUE;
}

/// (88F730: 532; 8BA820: 556) a team sent there together: with UseAestheticsManager in a formation that faces the enemy nearest there
void RA3AIPlayer::sendTeam( Operation &op, Team &team, const Coord3D &to )
{
	const std::vector<Object *> units = livingOf(team);
	std::vector<ObjectID> ids;
	for (const Object *o : units)
		if (o->getContainedBy() == nullptr)
			ids.push_back(o->getID());
	team.micro.still.clear();
	if (ids.empty())
		return;
	if (!movesAsOriginal())
	{
		Coord3D place = to;
		for (Object *o : units)
			if (o->getAI() && o->getContainedBy() == nullptr)
				RA3Orders::aiAttackMoveToPosition(o->getAI(), RA3Orders::ORIGIN_AI_PLAYER, &place, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
		return;
	}
	if (!tacticOf(op).useAesthetics)
	{
		RA3Orders::aiGroupMove(ids, to, m_player);
		return;
	}
	const Object *enemy = nearestEnemy(to, FLT_MAX / 4.0f, units.front());
	const Real facing = enemy ? DETMATH_atan2f(enemy->getPosition()->y - to.y, enemy->getPosition()->x - to.x) : 0.0f;
	// (54EB60: the way drawn chooses the formation by its length; ours is always the one for so many)
	GameLogicRandomValueReal(0.0f, ids.size() < 4 ? 160.0f : 400.0f);
	RA3Orders::aiGroupForm(ids, to, facing, m_player);
}

/// (8BD1B0)
void RA3AIPlayer::sendTeams( Operation &op, const Coord3D &to )
{
	for (Team &team : op.teams)
		sendTeam(op, team, to);
}

/// (8C8C60) an attack first gets together: at GatherWaypoint; in formation 900 from the target the way it comes, or where it is when it is nearer
void RA3AIPlayer::gatherTactic( Operation &op )
{
	const RA3AI::TacticDef &tactic = tacticOf(op);
	const TargetSlot *slot = slotOfTactic(op);
	op.aim = slot ? slotPlace(*slot) : op.at;
	op.gathering = TRUE;
	if (!tactic.gatherWaypoint.isEmpty())
		if (const Waypoint *way = TheTerrainLogic->getWaypointByName(tactic.gatherWaypoint))
		{
			sendTeams(op, *way->getLocation());
			return;
		}
	Coord3D from;
	if (!tactic.useAesthetics || op.teams.empty() || !middleOf(livingOf(op.teams.front()), from))
	{
		sendTeams(op, op.aim);
		return;
	}
	const Real distance = std::sqrt(space2(from, op.aim));
	if (distance >= 900.0f)
	{
		const Real part = 900.0f / distance;
		from.x = op.aim.x + (from.x - op.aim.x) * part;
		from.y = op.aim.y + (from.y - op.aim.y) * part;
		from.z = op.aim.z + (from.z - op.aim.z) * part;
	}
	sendTeams(op, from);
}

/// (vt+40) it begins
void RA3AIPlayer::beginTactic( size_t i )
{
	Operation &op = m_ops[i];
	const RA3AI::TacticDef &tactic = tacticOf(op);
	const TargetSlot *slot = slotOfTactic(op);
	switch (tactic.kind)
	{
		case RA3AI::TK_SIMPLE_ATTACK:		// (8CFE50)
		case RA3AI::TK_FLANK_ATTACK:		// (8C8A50)
		case RA3AI::TK_DEFENSE_AVOIDANCE_ATTACK:
			if (op.teams.empty() || slot == nullptr)
			{
				endTactic(i);
				return;
			}
			if (tactic.kind != RA3AI::TK_SIMPLE_ATTACK)
				layRoute(op, *slot);
			updateLift(i);		// (8BC2C0's place: who gets into transports)
			if (m_ops[i].lift == 3 && tactic.kind == RA3AI::TK_SIMPLE_ATTACK)
				gatherTactic(m_ops[i]);
			return;
		case RA3AI::TK_STATIC_DEFENSE:		// (8C83E0)
		case RA3AI::TK_SIMPLE_DEFENSE:		// (8C8370)
			if (slot == nullptr)
			{
				if (tactic.kind == RA3AI::TK_STATIC_DEFENSE)
					endTactic(i);
				return;
			}
			op.aim = slotPlace(*slot);
			sendTeams(op, op.aim);
			return;
		case RA3AI::TK_GARRISON_BUILDING:	// (8CFD40)
			op.countdown = 4 * 15;
			return;
		default:
			return;
	}
}

/// (889D90) aircraft that came back with rounds missing go to an airfield first (their AI takes them there); TRUE: one does, the tactic waits
Bool RA3AIPlayer::planesReload( const Operation &op ) const
{
	static const Int aircraft = RA3GameObjectTemplate::kindOfBit("AIRCRAFT");
	for (const Team &team : op.teams)
	{
		if (team.micro.state != 8)
			return FALSE;
		for (const Object *o : livingOf(team))
		{
			const Weapon *w = hasKind(o, aircraft) && o->getAI() ? o->getCurrentWeapon() : nullptr;
			if (w != nullptr && w->getReloadType() == RETURN_TO_BASE_TO_RELOAD && w->getClipSize() > 0 &&
			    static_cast<Int>(w->getRemainingAmmo()) < w->getClipSize())
				return TRUE;
		}
	}
	return FALSE;
}

/// (vt+44) its orders
void RA3AIPlayer::stepTactic( size_t i )
{
	Operation &op = m_ops[i];
	const RA3AI::TacticDef &tactic = tacticOf(op);
	TargetSlot *slot = slotOfTactic(op);
	const UnsignedInt now = TheGameLogic->getFrame();
	static const Int immobile = RA3GameObjectTemplate::kindOfBit("IMMOBILE");
	if (op.retreating)
		return;		// (the micromanagers')
	if (slot != nullptr)
	{
		op.target = slot->object;
		op.at = slotPlace(*slot);
	}
	if (stepsByOldRules(tactic.kind))
	{
		if (isExpansion(tactic.kind))
		{
			if (expansionOver(i))
			{
				endTactic(i);
				return;
			}
			updateExpansion(i);
		}
		if (now < m_ops[i].next)
			return;
		m_ops[i].next = now + std::max<UnsignedInt>(framesOf(tactic.updateTime), LOGICFRAMES_PER_SECOND);
		for (size_t t = 0; t < m_ops[i].teams.size(); ++t)
			for (Object *o : livingOf(m_ops[i].teams[t]))
				if (o->getAI() && o->getAI()->isIdle())
					orderMember(o, i, TRUE);
		return;
	}
	switch (tactic.kind)
	{
		// (8CFEA0, 8CFB60) complete and there: on to the target, or the next point of the way round (layRoute). An object that went more than 100 away
		// from where they were sent: after it
		case RA3AI::TK_SIMPLE_ATTACK:
		case RA3AI::TK_FLANK_ATTACK:
		case RA3AI::TK_DEFENSE_AVOIDANCE_ATTACK:
		{
			if (planesReload(op))
				return;
			if (op.lift == 1 || op.lift == 2)
			{
				updateLift(i);
				return;
			}
			if (slot == nullptr || slotLost(*slot))
			{
				finishTactic(i);
				return;
			}
			const Bool ready = teamsReady(op);
			const Bool idle = std::all_of(op.teams.begin(), op.teams.end(), [](const Team &t) { return t.micro.state == 8; });
			const Object *object = objectOf(slot->object);
			const Bool moved = object != nullptr && !hasKind(object, immobile) && idle;
			if (tactic.kind == RA3AI::TK_SIMPLE_ATTACK)
			{
				if (!op.gathering && !op.teams.empty() && op.teams.front().micro.state == 8)
					gatherTactic(op);
				else if (ready)
				{
					op.aim = slotPlace(*slot);
					sendTeams(op, op.aim);
				}
				if (op.gathering && moved && flat2(*object->getPosition(), op.aim) > 10000.0f)
				{
					op.aim = *object->getPosition();
					sendTeams(op, op.aim);
				}
				return;
			}
			if (ready)
			{
				if (op.routeStep < static_cast<Int>(op.route.size()))
					sendTeams(op, op.route[op.routeStep++]);
				else
					sendTeams(op, slotPlace(*slot));
			}
			if (moved && !op.route.empty() && flat2(*object->getPosition(), op.route.back()) > 10000.0f)
				op.route.back() = *object->getPosition();
			return;
		}
		// (8CF2F0) every UpdateTime: within Distance of it (once there CombatLeashSlack times that, but for an idle team) its micromanager is on its own,
		// farther away it is off and the team is sent back
		case RA3AI::TK_STATIC_DEFENSE:
		{
			if (now < op.next)
				return;
			op.next = now + framesOf(tactic.updateTime);
			if (op.teams.empty())
				return;
			Team &team = op.teams.front();
			if (slot == nullptr || slotLost(*slot))
			{
				team.fights = TRUE;
				finishTactic(i);
				return;
			}
			Coord3D middle;
			if (!middleOf(livingOf(team), middle))
				return;
			op.aim = slotPlace(*slot);
			const Real away = flat2(middle, op.aim);
			const Real reach = tactic.distance * (team.fights && team.micro.state != 8 ? tactic.leashSlack : 1.0f);
			team.fights = away <= reach * reach;
			if (!team.fights)
				sendTeams(op, op.aim);
			else if (tactic.useAesthetics)
				patrol(op, team, op.aim, tactic.distance, tactic.distance * 1.5f);
			else if (teamsReady(op) && away > 10000.0f)
				sendTeams(op, op.aim);
			return;
		}
		case RA3AI::TK_SIMPLE_DEFENSE:		// (8C83A0)
			if (slot != nullptr && (teamsReady(op) || slotLost(*slot)))
				endTactic(i);
			return;
		case RA3AI::TK_ENGINEER:
			stepEngineer(i);
			return;
		// (8C8B00) to the building; within 150 of it, when they may, in; four seconds later it is over
		case RA3AI::TK_GARRISON_BUILDING:
		{
			if (op.step == 2)
			{
				if (--op.countdown < 0)
					endTactic(i);
				return;
			}
			if (slot == nullptr)
				return;
			if (op.step == 0)
			{
				sendTeams(op, slotPlace(*slot));
				op.step = 1;
				return;
			}
			if (!teamsReady(op))
				return;
			const std::vector<Object *> units = op.teams.empty() ? std::vector<Object *>() : livingOf(op.teams.front());
			Object *building = objectOf(slot->object);
			if (units.empty() || building == nullptr || building->getContain() == nullptr || !building->getContain()->isValidContainerFor(units.front(), TRUE))
			{
				endTactic(i);
				return;
			}
			if (flat2(*units.front()->getPosition(), slotPlace(*slot)) > 22500.0f)
			{
				sendTeams(op, slotPlace(*slot));
				return;
			}
			std::vector<ObjectID> ids;
			for (const Object *o : units)
				ids.push_back(o->getID());
			RA3Orders::aiGroupEnter(ids, building, m_player);
			op.step = 2;
			return;
		}
		case RA3AI::TK_HUNT:				// (8C8E60)
			if (op.teams.empty())
				endTactic(i);
			else
				for (Object *o : livingOf(op.teams.front()))
					if (o->getAI() && o->getAI()->isIdle())
						orderMember(o, i, TRUE);
			return;
		case RA3AI::TK_SCRIPTED:			// (8D0280)
			if (slot != nullptr && slotLost(*slot))
				finishTactic(i);
			return;
		default:
			return;
	}
}

/// (8CF750) the one of its first team that can take the building: with the team to it, and within 150 of it alone in; over without him or the building
void RA3AIPlayer::stepEngineer( size_t i )
{
	Operation &op = m_ops[i];
	const TargetSlot *slot = slotOfTactic(op);
	Object *building = slot ? objectOf(slot->object) : nullptr;
	const std::vector<Object *> units = op.teams.empty() ? std::vector<Object *>() : livingOf(op.teams.front());
	Object *engineer = nullptr;
	if (building != nullptr)
		for (Object *o : units)
		{
			const ContainModuleInterface *in = building->getContainFor(o, TRUE);
			if (in != nullptr && RA3OpenContain::isEngineerContain(in) && in->isValidContainerFor(o, TRUE))
			{
				engineer = o;
				break;
			}
		}
	if (engineer == nullptr)
	{
		endTactic(i);
		return;
	}
	if (op.step == 0)
	{
		sendTeams(op, slotPlace(*slot));
		op.step = 1;
	}
	else if (op.step == 1)
	{
		if (flat2(*units.front()->getPosition(), slotPlace(*slot)) < 22500.0f)
			op.step = 2;
		else if (teamsReady(op))
			sendTeams(op, slotPlace(*slot));
	}
	else if (engineer->getAI() && engineer->getAI()->isIdle() && !engineer->isDisabled())
		RA3Orders::aiEnter(engineer->getAI(), RA3Orders::ORIGIN_AI_PLAYER, building, CMD_FROM_AI);
}

/// (8BA130) a team that keeps a place: in formation before an enemy near it that it can hurt; with none, now and then to another point round it
void RA3AIPlayer::patrol( Operation &op, Team &team, const Coord3D &place, Real distance, Real sight )
{
	static const Int harvester = RA3GameObjectTemplate::kindOfBit("HARVESTER");
	static const Int left[] = {RA3GameObjectTemplate::kindOfBit("UNATTACKABLE"), RA3GameObjectTemplate::kindOfBit("SKIRMISH_AI_DONT_CONSIDER_THREAT"),
		RA3GameObjectTemplate::kindOfBit("PROJECTILE"), RA3GameObjectTemplate::kindOfBit("INERT"), RA3GameObjectTemplate::kindOfBit("DEBRIS"),
		RA3GameObjectTemplate::kindOfBit("INERT_SHROUD_REVEALER"), RA3GameObjectTemplate::kindOfBit("HUSK"), RA3GameObjectTemplate::kindOfBit("WALL_HUB"),
		RA3GameObjectTemplate::kindOfBit("WALL_SEGMENT"), RA3GameObjectTemplate::kindOfBit("WALL_PIECE")};	// (8888D0)
	const UnsignedInt now = TheGameLogic->getFrame();
	const std::vector<Object *> units = livingOf(team);
	if (units.empty())
		return;
	const Object *enemy = nullptr;
	for (const Seen *s : m_foes)
	{
		const Object *o = s->obj;
		const Real reach = sight + o->getGeometryInfo().getBoundingCircleRadius();
		if (o->isEffectivelyDead() || o->isOffMap() || RA3Visibility::hiddenInScan(o, units.front()) || flat2(*o->getPosition(), place) > reach * reach ||
		    std::any_of(std::begin(left), std::end(left), [o](Int kind) { return hasKind(o, kind); }))
			continue;
		if (enemy == nullptr || flat2(*o->getPosition(), place) < flat2(*enemy->getPosition(), place))
			enemy = o;
	}
	if (enemy != nullptr && !teamHurts(units, enemy))
		enemy = nullptr;
	Real out = distance, angle = 0.0f, facing = 0.0f;
	if (enemy != nullptr)
	{
		if (op.faced && !teamsReady(op))
			return;
		op.faced = TRUE;
		angle = facing = DETMATH_atan2f(enemy->getPosition()->y - place.y, enemy->getPosition()->x - place.x);
	}
	else
	{
		op.faced = FALSE;
		if (!teamsReady(op))
		{
			op.idleSince = 0;
			return;
		}
		if (op.idleSince == 0)
			op.idleSince = now;
		if (now < op.idleSince + framesOf(tacticOf(op).patrolIdleTime))
			return;
		out = static_cast<Real>(GameLogicRandomValue(0, static_cast<Int>(distance)));
		angle = static_cast<Real>(GameLogicRandomValue(0, 360));		// (a whole number of degrees taken for radians, as there)
		facing = GameLogicRandomValueReal(0.0f, WHOLE_TURN);
	}
	const Coord3D to = {place.x + DETMATH_cosf(angle) * out, place.y + DETMATH_sinf(angle) * out, place.z};
	Coord3D middle;
	if (!middleOf(units, middle) || space2(to, middle) < 10000.0f)
		return;
	// not where a harvester of its or an ally's is (AestheticsManagerMinDistanceFromHarvester)
	for (const Seen &s : m_seen)
	{
		const Real reach = tacticOf(op).harvesterDistance + s.obj->getGeometryInfo().getBoundingCircleRadius();
		if ((s.relation == 8 || s.relation == 1) && hasKind(s.obj, harvester) && !s.obj->isOffMap() && flat2(*s.obj->getPosition(), to) <= reach * reach)
			return;
	}
	std::vector<ObjectID> ids;
	for (const Object *o : units)
	{
		// (7AE610: 2 or 3)
		const CanAttackResult can = enemy ? o->getAbleToAttackSpecificObject(ATTACK_NEW_TARGET, enemy, CMD_FROM_PLAYER) : ATTACKRESULT_POSSIBLE;
		if (can == ATTACKRESULT_POSSIBLE || can == ATTACKRESULT_POSSIBLE_AFTER_MOVING)
			ids.push_back(o->getID());
	}
	GameLogicRandomValueReal(0.0f, ids.size() < 4 ? 160.0f : 400.0f);
	team.micro.still.clear();
	if (!ids.empty())
		RA3Orders::aiGroupForm(ids, to, facing, m_player);
}

/// (884C00) one of them does harm to such a thing, by their data
Bool RA3AIPlayer::teamHurts( const std::vector<Object *> &units, const Object *target ) const
{
	for (const Object *o : units)
		if (RA3ConquerMetrics::dps(o->getTemplate(), target->getTemplate()) > 0.0f)
			return TRUE;
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/** (8693D0) how far a defense counts from the way between two points: beyond the ends its distance; between them, as there, what comes out of the
	* projection alone, not the distance to the way (an original bug: kept) */
//-------------------------------------------------------------------------------------------------
static Real wayDistance2( const Coord3D &at, const Coord3D &from, const Coord3D &to )
{
	const Real wx = to.x - from.x, wy = to.y - from.y, x = at.x - from.x, y = at.y - from.y;
	const Real part = (x * wx + y * wy) / (wx * wx + wy * wy);
	if (part <= 0.0f)
		return x * x + y * y;
	if (part < 1.0f)
		return wx * part * x + part * wy * y;
	return flat2(at, to);
}

/// (8BAB40) the side it comes from, of eight round the target, that its enemies' base defenses make least of: each way in is worth how long those that
/// reach it need for the team over how long the team needs for them; one of the best, those within a quarter of a standard deviation, is drawn
Real RA3AIPlayer::safestSide( const Team &team, const Coord3D &to, Real dx, Real dy ) const
{
	RA3ConquerMetrics::Army mine;
	for (const Object *o : livingOf(team))
		mine.add(o->getTemplate());
	const Real away = static_cast<Real>(static_cast<Int>(GameLogicRandomValueReal(0.0f, 400.0f) + 600.0f));
	struct Side { Real angle, worth; };
	std::vector<Side> sides;
	Real sum = 0.0f;
	for (Int k = 0; k < 8; ++k)
	{
		const Real angle = k * WHOLE_TURN * 0.125f - PI_AS_THERE;
		const Real c = DETMATH_cosf(angle), s = DETMATH_sinf(angle);
		const Coord3D from = {to.x - (c * dx - dy * s) * away, to.y - (dy * c + s * dx) * away, to.z};
		RA3ConquerMetrics::Army defenses;
		for (ObjectID id : playerObjectSet(m_player->getPlayerIndex(), SET_ENEMY_BASE_DEFENSES))		// (86C940)
		{
			const Object *o = objectOf(id);
			const Weapon *w = o && o->isAbleToAttack() ? o->getCurrentWeapon() : nullptr;
			if (w == nullptr)
				continue;
			const Real range = w->getTemplate()->getUnmodifiedAttackRange();
			if (wayDistance2(*o->getPosition(), from, to) <= range * range)
				defenses.add(o->getTemplate());
		}
		const Real winning = RA3ConquerMetrics::timeToKillAll(mine, defenses);
		sides.push_back({angle, winning > 0.0f ? RA3ConquerMetrics::timeToKillAll(defenses, mine) / winning : 10000.0f});
		sum += sides.back().worth;
	}
	const Real mean = sum * 0.125f;
	Real variance = 0.0f;
	for (const Side &s : sides)
		variance += (s.worth - mean) * (s.worth - mean);
	const Real deviation = std::sqrt(variance * 0.125f);
	for (Side &s : sides)
		s.worth = deviation > 0.0f ? (s.worth - mean) / deviation : 0.0f;
	std::stable_sort(sides.begin(), sides.end(), [](const Side &a, const Side &b) { return a.worth > b.worth; });
	Int best = 1;
	while (best < 8 && sides[best].worth + 0.25f >= sides[0].worth)
		++best;
	return sides[best <= 1 ? 0 : GameLogicRandomValue(0, best - 1)].angle;
}

/// (8BB2B0) the way of the two attacks that do not go straight in: from where the team is, round by a point 1.618 times as far out, to one 600 to 1000
/// from the target on the side chosen (FlankAttack: behind it), then in
void RA3AIPlayer::layRoute( Operation &op, const TargetSlot &slot )
{
	op.route.clear();
	op.routeStep = 0;
	Coord3D from;
	if (op.teams.empty() || !middleOf(livingOf(op.teams.front()), from))
		return;
	const Coord3D to = slotPlace(slot);
	const Real away = static_cast<Real>(static_cast<Int>(GameLogicRandomValueReal(0.0f, 400.0f) + 600.0f));
	const Real length = std::sqrt(space2(to, from)), dx = length > 0.0f ? (to.x - from.x) / length : 0.0f, dy = length > 0.0f ? (to.y - from.y) / length : 0.0f;
	const Real side = tacticOf(op).kind == RA3AI::TK_DEFENSE_AVOIDANCE_ATTACK ? safestSide(op.teams.front(), to, dx, dy) :
		GameLogicRandomValue(0, 1) == 1 ? PI_AS_THERE : -PI_AS_THERE;
	const Real c = DETMATH_cosf(side), s = DETMATH_sinf(side), hc = DETMATH_cosf(side * 0.5f), hs = DETMATH_sinf(side * 0.5f);
	const Real out = away * -1.618f;
	// (8A7020) round where the target was when it was chosen, unless that is within 400 of where it is
	const Coord3D &centre = flat2(slot.firstAt, to) < 160000.0f ? to : slot.firstAt;
	op.route.push_back(from);
	op.route.push_back({centre.x + (hc * dx - dy * hs) * out, centre.y + (dy * hc + hs * dx) * out, centre.z});
	op.route.push_back({to.x - (c * dx - dy * s) * away, to.y - (dy * c + s * dx) * away, to.z});
	op.route.push_back(to);
}

//-------------------------------------------------------------------------------------------------
/** (8C8F90) its target is gone: what its EndBehavior says. PICK_NEW_TARGET: nothing, there */
//-------------------------------------------------------------------------------------------------
void RA3AIPlayer::finishTactic( size_t i )
{
	switch (tacticOf(m_ops[i]).end)
	{
		case RA3AI::TE_RAMPAGE:
			if (!rampage(m_ops[i]))
				endTactic(i);
			return;
		case RA3AI::TE_DISBAND:
			endTactic(i);
			return;
		case RA3AI::TE_RETURN_HOME_AND_DISBAND:
			if (homeAgain(m_ops[i]))
				endTactic(i);
			return;
		default:
			return;
	}
}

/// (8BBCF0) on to the enemy's building nearest the team, but for garrisons and walls, that one of its units can hurt; FALSE: none
Bool RA3AIPlayer::rampage( Operation &op )
{
	static const Int left[] = {RA3GameObjectTemplate::kindOfBit("GARRISON"), RA3GameObjectTemplate::kindOfBit("WALL_SEGMENT"),
		RA3GameObjectTemplate::kindOfBit("WALL_HUB"), RA3GameObjectTemplate::kindOfBit("WALL_PIECE")};
	static const Int structure = RA3GameObjectTemplate::kindOfBit("STRUCTURE");
	TargetSlot *slot = slotOfTactic(op);
	const std::vector<Object *> units = op.teams.empty() ? std::vector<Object *>() : livingOf(op.teams.front());
	Coord3D middle;
	if (slot == nullptr || units.empty() || !middleOf(units, middle))
		return FALSE;
	Object *best = nullptr;
	for (const Seen *s : m_foes)
	{
		Object *o = s->obj;
		if (o->isEffectivelyDead() || o->isOffMap() || !hasKind(o, structure) || hasKind(o, left[0]) || hasKind(o, left[1]) || hasKind(o, left[2]) ||
		    hasKind(o, left[3]) || RA3Visibility::hiddenInScan(o, units.front()) ||
		    (best != nullptr && flat2(*o->getPosition(), middle) >= flat2(*best->getPosition(), middle)))
			continue;
		if (std::any_of(op.teams.begin(), op.teams.end(), [&](const Team &t) { return teamHurts(livingOf(t), o); }))
			best = o;
	}
	if (best == nullptr)
		return FALSE;
	slot->byStatuses = FALSE;
	aimSlot(*slot, best, *best->getPosition(), WHOSE_ENEMY, 400.0f);
	op.target = best->getID();
	op.at = *best->getPosition();
	std::vector<ObjectID> ids;
	for (const Object *o : units)
		ids.push_back(o->getID());
	op.teams.front().micro.still.clear();
	RA3Orders::aiGroupMove(ids, op.at, m_player);
	op.rampages = TRUE;
	return TRUE;
}

/// (8AE690) within 600 of its base; else sent there, once one of them has nothing to do
Bool RA3AIPlayer::homeAgain( Operation &op )
{
	Coord3D home, middle;
	const std::vector<Object *> units = op.teams.empty() ? std::vector<Object *>() : livingOf(op.teams.front());
	if (!baseCenter(home) || !middleOf(units, middle) || space2(middle, home) < 360000.0f)
		return TRUE;
	Team &team = op.teams.front();
	if (team.micro.state != 8 || std::none_of(units.begin(), units.end(), [](const Object *o) { return o->getAI() == nullptr || o->getAI()->isIdle(); }))
		return FALSE;
	std::vector<ObjectID> ids;
	for (const Object *o : units)
		ids.push_back(o->getID());
	team.micro.still.clear();
	RA3Orders::aiGroupMove(ids, home, m_player);
	return FALSE;
}

/// (8C9290) every Optimization_TacticsEmergencyKickPeriod, while its teams are idle or gather: the members that cannot get there are free; over without
/// any; when nobody left can hurt the target, CannotAttackTargetReaction (by itself the attacks take it for done, the others do not mind)
void RA3AIPlayer::checkTactic( size_t i )
{
	Operation &op = m_ops[i];
	const RA3AI::StateDef &state = stateOf(op);
	op.checkAt = TheGameLogic->getFrame() + framesOf(SageAIDataSettings::get().m_tacticsEmergencyKickPeriod);
	TargetSlot *slot = slotOfTactic(op);
	if (slot == nullptr || op.lift == 1 || op.lift == 2 || op.retreating || stepsByOldRules(tacticOf(op).kind))
		return;
	for (const Team &team : op.teams)
		if (team.micro.state != 8 && team.micro.state != 5)
			return;
	const Coord3D to = slotPlace(*slot);
	Object *target = objectOf(slot->object);
	Bool any = FALSE;
	for (Team &team : op.teams)
	{
		team.members.erase(std::remove_if(team.members.begin(), team.members.end(), [&](ObjectID id) {
			const Object *o = objectOf(id);
			return o != nullptr && !canReach(op, o, to, target);
		}), team.members.end());
		any = any || !team.members.empty();
	}
	if (!any)
	{
		endTactic(i);
		return;
	}
	if (target == nullptr)
		return;
	enum { TREAT_LIKE_SUCCESS = 0, JUST_DISBAND, GO_HOME, IGNORE_IT };
	const Int reaction = op.rampages ? TREAT_LIKE_SUCCESS : state.view.has("CannotAttackTargetReaction") ? state.cannotAttackTargetReaction :
		isGroundAttack(tacticOf(op).kind) ? TREAT_LIKE_SUCCESS : IGNORE_IT;
	if (reaction == IGNORE_IT)
		return;
	for (const Team &team : op.teams)
		if (teamHurts(livingOf(team), target))
			return;
	if (reaction != JUST_DISBAND)
	{
		slot->valid = FALSE;
		slot->object = INVALID_ID;
		slot->filledAt = TheGameLogic->getFrame();
		slot->expired = FALSE;
	}
	if (reaction == TREAT_LIKE_SUCCESS)
		finishTactic(i);
	else if (reaction == JUST_DISBAND || homeAgain(op))
		endTactic(i);
}

/// (8BB860) with QuickDoesPathExist, what a defense, an engineer's and a garrison's tactic use by themselves (889F90): a way there for its locomotors.
/// The attacks use QuickDoesAttackPathExist (6B2D40, not read: everyone passes), the others None
Bool RA3AIPlayer::canReach( const Operation &op, const Object *unit, const Coord3D &to, const Object *target ) const
{
	enum { QUICK_PATH = 0, QUICK_ATTACK_PATH, NO_CHECK };
	Int check = NO_CHECK;
	const RA3AI::StateDef &state = stateOf(op);
	switch (tacticOf(op).kind)
	{
		case RA3AI::TK_SIMPLE_ATTACK:
		case RA3AI::TK_FLANK_ATTACK:
		case RA3AI::TK_DEFENSE_AVOIDANCE_ATTACK:
		case RA3AI::TK_SIMPLE_SIEGE:
			check = QUICK_ATTACK_PATH;
			break;
		case RA3AI::TK_REACTIVE_DEFENSE:
		case RA3AI::TK_HUNT:
		case RA3AI::TK_NULL:
		case RA3AI::TK_SCRIPTED:
			break;
		default:
			check = QUICK_PATH;
			break;
	}
	if (state.view.has("PathfindingCheckType"))
		check = state.view.integer("PathfindingCheckType");
	const RA3AIUpdateInterface *ai = RA3AIUpdateInterface::fromAI(unit->getAI());
	if (check != QUICK_PATH || ai == nullptr || RA3Pathfinder::get() == nullptr || unit->getContainedBy() != nullptr)
		return TRUE;
	const UnsignedInt surfaces = ai->getRA3LocomotorSet().getValidRA3Surfaces();
	return (surfaces & 8u) != 0 || surfaces == 0 ||
		RA3Pathfinder::get()->ra3SurfacesReach(surfaces, *unit->getPosition(), to, target ? target->getID() : INVALID_ID);
}

/// (8D6DD0)
void RA3AIPlayer::updateTacticManager()
{
	std::vector<UnsignedInt> ids;
	for (const Operation &op : m_ops)
		ids.push_back(op.id);
	for (UnsignedInt id : ids)
		for (size_t i = 0; i < m_ops.size(); ++i)
			if (m_ops[i].id == id)
			{
				if (tacticGoesOn(i))
					runTactic(i);
				else
					endTactic(i);
				break;
			}
	startTargetless();
}

//-------------------------------------------------------------------------------------------------
//--- the teams (AITeamMaker)
//-------------------------------------------------------------------------------------------------

/// (839D30, 83C9C0) how many of each of its CreateUnits it still needs, or may still have
std::vector<Int> RA3AIPlayer::missingOf( const RA3AI::TeamDef &def, const Team &team, Bool most ) const
{
	std::vector<Int> out;
	for (const RA3AI::TeamDef::Create &c : def.create)
		out.push_back(most ? c.maxUnits : c.minUnits);
	for (const Object *o : livingOf(team))
	{
		const Int k = createdAs(def, o);
		if (k >= 0)
			--out[k];
	}
	for (Int &n : out)
		n = std::max(n, 0);
	return out;
}

/// (880910) the team the unit is in lets this one have it: ALWAYS_RELEASE to anyone, RELEASE_TO_PRIORITY to a higher Priority
Bool RA3AIPlayer::teamGives( ObjectID unit, const Team &taker, const RA3AI::TeamDef &def ) const
{
	for (const Operation &op : m_ops)
		for (const Team &team : op.teams)
		{
			if (std::find(team.members.begin(), team.members.end(), unit) == team.members.end())
				continue;
			const RA3AI::TeamDef &his = tacticOf(op).teams[team.def];
			return &team != &taker && his.release != RA3AI::TR_NEVER && (his.release == RA3AI::TR_ALWAYS || his.priority < def.priority);
		}
	return TRUE;
}

/// (8B0550) the unit may come into a team of that template, for that target
Bool RA3AIPlayer::mayRecruit( const Object *unit, const Operation &op, const Team &team, const RA3AI::TeamDef &def, const Object *target ) const
{
	static const Int summoned = RA3GameObjectTemplate::kindOfBit("SUMMONED");
	static const Int leaving = RA3WeaponStatuses::statusIndex("IS_LEAVING_FACTORY"), parked = RA3WeaponStatuses::statusIndex("PARKED_AT_AIRFIELD");
	if (unit == nullptr || unit->isEffectivelyDead() || hasKind(unit, summoned) || RA3WeaponStatuses::isOn(unit, leaving) || !isUnitRecruitable(unit) ||
	    !teamGives(unit->getID(), team, def) || unit->getContainedBy() != nullptr)
		return FALSE;
	if (def.filter.isSet() && !def.filter.matches(unit, m_player))
		return FALSE;
	// (vt+12: every one of them; 7DF6C0: any)
	if ((def.includeRA3.any() && !def.includeRA3.allOf(unit->getTemplate())) || def.excludeRA3.anyOf(unit->getTemplate()))
		return FALSE;
	const Weapon *weapon = unit->getCurrentWeapon();
	if (weapon != nullptr && weapon->getReloadType() == RETURN_TO_BASE_TO_RELOAD && RA3WeaponStatuses::isOn(unit, parked) &&
	    static_cast<Int>(weapon->getRemainingAmmo()) < weapon->getClipSize())
		return FALSE;
	for (BehaviorModule **m = unit->getBehaviorModules(); *m; ++m)
		if (const SlavedUpdateInterface *slave = (*m)->getSlavedUpdateInterface())
			if (slave->getSlaverID() != INVALID_ID)
				return FALSE;
	// (8854D0) AllowedLocomotorTypes, by all its locomotors
	enum { ALL_MOVES = RA3AI::MOVES_LAND | RA3AI::MOVES_WATER | RA3AI::MOVES_AMPHIBIOUS | RA3AI::MOVES_AIR };
	if ((def.moves & ALL_MOVES) != ALL_MOVES)
	{
		const UnsignedInt surfaces = RA3ConquerMetrics::locomotorSurfaces(unit->getTemplate());
		const Bool land = (surfaces & 1u) != 0, water = (surfaces & 0x82u) != 0;
		const Int moves = (surfaces & 8u) != 0 ? RA3AI::MOVES_AIR : land && water ? RA3AI::MOVES_AMPHIBIOUS : land ? RA3AI::MOVES_LAND : water ? RA3AI::MOVES_WATER : 0;
		if ((def.moves & moves) == 0)
			return FALSE;
	}
	// (8B0440) one of a kind another team waits for, that this team has not looked at
	for (const Operation &other : m_ops)
		for (const Team &t : other.teams)
			if (&t != &team && t.waiting && createdAs(tacticOf(other).teams[t.def], unit) >= 0 &&
			    std::find(t.lookedAt.begin(), t.lookedAt.end(), unit->getID()) == t.lookedAt.end())
				return FALSE;
	if (def.requireCanAttack && target != nullptr)
	{
		const CanAttackResult can = unit->getAbleToAttackSpecificObject(ATTACK_NEW_TARGET, target, CMD_FROM_PLAYER);
		if (can != ATTACKRESULT_POSSIBLE && can != ATTACKRESULT_POSSIBLE_AFTER_MOVING)
			return FALSE;
	}
	if (!def.recruitInCombat)
	{
		const Object *victim = unit->getAI() ? unit->getAI()->getCurrentVictim() : nullptr;
		if (victim != nullptr && !victim->isEffectivelyDead() && weapon != nullptr && weapon->isWithinAttackRange(unit, victim))
			return FALSE;
	}
	return TRUE;
}

/// the unit leaves the team it is in, and the operation's transports
void RA3AIPlayer::joinTeam( Object *unit, Team &team )
{
	dropFromOperations(unit->getID());
	team.members.push_back(unit->getID());
}

/// (8CA1D0) the team with those who would come is strong enough for MinPowerAdvantage against the enemies round its target
Bool RA3AIPlayer::strongEnough( Operation &op, const Team &team, const RA3AI::TeamDef &def, const std::vector<Object *> &coming )
{
	TargetSlot *slot = slotOfTactic(op);
	if (def.minPowerAdvantage < 0.0f || slot == nullptr)
		return TRUE;
	std::vector<Object *> mine = livingOf(team);
	mine.insert(mine.end(), coming.begin(), coming.end());
	// (8BE4D0, 8901C0) what can attack within the slot's radius of where its target was chosen, looked up again after 5 seconds
	const UnsignedInt now = TheGameLogic->getFrame();
	if (slot->threatsAt == 0 || now - slot->threatsAt >= 5 * LOGICFRAMES_PER_SECOND)
	{
		slot->threatsAt = now;
		slot->threats.clear();
		for (const Seen &s : m_seen)
			if (s.obj->isKindOf(KINDOF_CAN_ATTACK) && flat2(*s.obj->getPosition(), slot->firstAt) <= slot->radius * slot->radius)
				slot->threats.push_back(s.obj->getID());
	}
	std::vector<Object *> theirs;
	for (ObjectID id : slot->threats)
		if (Object *o = objectOf(id))
			if (isEnemyOf(m_player, o))
				theirs.push_back(o);
	const Real winning = timeToDestroy(mine, theirs);
	return winning <= 0.0f || timeToDestroy(theirs, mine) / winning >= def.minPowerAdvantage;
}

/// (8BEAE0) his of a registered set, in the order they are looked at: with SortByDistance the nearest to the target, or to its base, first; else, and
/// alike, by their numbers
std::vector<Object *> RA3AIPlayer::choiceFor( const Operation &op, const RA3AI::TeamDef &def, Int set )
{
	std::vector<std::pair<Real, Object *> > all;
	Coord3D point = {0.0f, 0.0f, 0.0f};
	const TargetSlot *slot = slotOfTactic(op);
	const Bool byDistance = def.sortByDistance && !def.baseDefenseTeam && (def.sortFromHome ? baseCenter(point) : slot != nullptr);
	if (byDistance && !def.sortFromHome)
		point = slotPlace(*slot);
	for (ObjectID id : playerObjectSet(m_player->getPlayerIndex(), set))
		if (Object *o = objectOf(id))
			all.push_back({byDistance ? space2(*o->getPosition(), point) : 0.0f, o});
	std::stable_sort(all.begin(), all.end(), [](const std::pair<Real, Object *> &a, const std::pair<Real, Object *> &b) { return a.first < b.first; });
	std::vector<Object *> out;
	for (const std::pair<Real, Object *> &one : all)
		out.push_back(one.second);
	return out;
}

/// (8DA720) its CreateUnits: those of them it can have it takes at once. mustMake: what is missing then is made for it, and it waits. TRUE: it still
/// lacks some
Bool RA3AIPlayer::takeCreated( Operation &op, Team &team, const RA3AI::TeamDef &def, Bool mustMake )
{
	std::vector<Int> need = missingOf(def, team, FALSE), may = missingOf(def, team, TRUE);
	for (Object *o : choiceFor(op, def, SET_UNITS))
	{
		const ObjectID id = o->getID();
		if (std::find(team.lookedAt.begin(), team.lookedAt.end(), id) == team.lookedAt.end())
			team.lookedAt.push_back(id);
		const Int k = createdAs(def, o);
		// (not a miner that has been at a mine: +924 -> +52)
		const SageMachine *machine = o->getAI() ? dynamic_cast<const SageMachine *>(o->getAI()->getRootStateMachine()) : nullptr;
		if (k < 0 || may[k] <= 0 || (RA3OreMinerBehavior::of(o) && machine && machine->getRA3OreNode() != INVALID_ID) ||
		    std::find(team.members.begin(), team.members.end(), id) != team.members.end() || !teamGives(id, team, def))
			continue;
		joinTeam(o, team);
		--may[k];
		--need[k];
	}
	const Bool lacks = std::any_of(need.begin(), need.end(), [](Int n) { return n > 0; });
	if (!lacks)
		return FALSE;
	if (mustMake || team.waiting)
	{
		team.waiting = TRUE;
		op.unitsComing = TRUE;
		const Bool canBuild = !(m_campaignMode && RA3AI::campaignSkirmishAINew()) || (m_buildStarted && m_mgrEnabled[MGR_TEAM_BUILDER] && m_mgrEnabled[MGR_UNIT_BUILDER]);
		// (asked for once, all of it: a NEEDED_UNIT entry has it made; GGC_RA3_AI_BUILD_OLD=1: made here, as before)
		for (size_t k = 0; canBuild && k < need.size(); ++k)
			if (m_build == nullptr)
			{
				if (need[k] > 0 && making(def.create[k].thing) < need[k])
					makeFor(def.create[k].thing);
			}
			else if (!team.asked)
				for (Int n = 0; n < need[k]; ++n)
					m_build->need(def.create[k].thing);
		team.asked = team.asked || (canBuild && m_build != nullptr);
	}
	return TRUE;
}

/// (8DB140, 8DAD70, 8BED40, 8D9510) one team looks for its units. Nobody comes until there are enough for it to be complete
void RA3AIPlayer::recruit( Operation &op, Team &team )
{
	const RA3AI::TeamDef &def = tacticOf(op).teams[team.def];
	const Int most = def.maxUnits < 0 ? INT_MAX : def.maxUnits;
	Bool strong = def.minPowerAdvantage < 0.0f;
	const TargetSlot *slot = slotOfTactic(op);
	const Object *target = slot ? objectOf(slot->object) : nullptr;
	const Int have = static_cast<Int>(livingOf(team).size());
	if (!def.baseDefenseTeam)
	{
		const std::vector<Int> need = missingOf(def, team, FALSE), may = missingOf(def, team, TRUE);
		const auto some = [](const std::vector<Int> &v) { return std::any_of(v.begin(), v.end(), [](Int n) { return n > 0; }); };
		if (team.active)
		{
			if (have >= most)
				return;
			if (some(may))
				takeCreated(op, team, def, FALSE);
		}
		else if (some(need) ? takeCreated(op, team, def, TRUE) : some(may) && takeCreated(op, team, def, FALSE))
			return;
	}
	Int count = static_cast<Int>(livingOf(team).size());
	if (count >= most)
		strong = strongEnough(op, team, def, std::vector<Object *>());
	else
	{
		std::vector<const ThingTemplate *> kinds;
		std::vector<Object *> coming, there = livingOf(team);
		for (const Object *o : there)
			if (std::find(kinds.begin(), kinds.end(), o->getTemplate()) == kinds.end())
				kinds.push_back(o->getTemplate());
		for (Object *o : choiceFor(op, def, def.baseDefenseTeam ? SET_BASE_DEFENSES_AND_GARRISONS : def.registeredObjectSet))
		{
			if (std::find(team.members.begin(), team.members.end(), o->getID()) != team.members.end() ||
			    !(recruitsAsOriginal() ? mayRecruit(o, op, team, def, target) : teamTakes(def, o, target) && teamGives(o->getID(), team, def)))
				continue;
			// (BaseDefenseMaxDistance: of each other)
			if (def.baseDefenseTeam && def.baseDefenseMaxDistance >= 0.0f)
			{
				const Real reach2 = def.baseDefenseMaxDistance * def.baseDefenseMaxDistance;
				const auto tooFar = [o, reach2](const Object *x) { return flat2(*x->getPosition(), *o->getPosition()) > reach2; };
				if (std::any_of(there.begin(), there.end(), tooFar) || std::any_of(coming.begin(), coming.end(), tooFar))
					continue;
			}
			const Bool known = std::find(kinds.begin(), kinds.end(), o->getTemplate()) != kinds.end();
			if (def.maxTypes >= 0 && !known && static_cast<Int>(kinds.size()) >= def.maxTypes)
				continue;
			if (!known)
				kinds.push_back(o->getTemplate());
			coming.push_back(o);
			if (++count == most)
				break;
		}
		if (!team.active)
		{
			const std::vector<Int> need = missingOf(def, team, FALSE);
			if (count < def.minUnits || std::any_of(need.begin(), need.end(), [](Int n) { return n > 0; }))
				return;
			strong = def.baseDefenseTeam || strongEnough(op, team, def, coming);
			if (!strong)
				return;
		}
		for (Object *o : coming)
			joinTeam(o, team);
	}
	if (!team.active && strong && static_cast<Int>(livingOf(team).size()) >= def.minUnits)
	{
		team.active = TRUE;
		team.waiting = FALSE;
	}
}

/// (8DB240) up to Optimization_NumTeamsToRecruit teams a time, in turn: those not complete yet, and those with AlwaysRecruit
void RA3AIPlayer::updateTeamMaker()
{
	std::vector<std::pair<UnsignedInt, Int> > waiting;
	size_t next = 0;
	for (const Operation &op : m_ops)
		for (const Team &team : op.teams)
			if (!team.active || tacticOf(op).teams[team.def].alwaysRecruit)
			{
				const std::pair<UnsignedInt, Int> name(op.id, team.def);
				if (name <= m_lastTeam)
					next = waiting.size() + 1;
				waiting.push_back(name);
			}
	const Int limit = SageAIDataSettings::get().m_numTeamsToRecruit > 0 ? SageAIDataSettings::get().m_numTeamsToRecruit : 10;
	const size_t turns = std::min<size_t>(limit, waiting.size());
	for (size_t n = 0; n < turns; ++n)
	{
		m_lastTeam = waiting[(next + n) % waiting.size()];
		if (Operation *op = tacticNumber(m_lastTeam.first))
			for (Team &team : op->teams)
				if (team.def == m_lastTeam.second)
				{
					recruit(*op, team);
					break;
				}
	}
	// (GGC_RA3_AI_BUILD_OLD=1) the production money for what they wait for is left alone, as before
	m_teamReserve = 0.0f;
	if (m_build != nullptr)
		return;
	for (const Operation &op : m_ops)
		for (const Team &team : op.teams)
		{
			if (!team.waiting)
				continue;
			const RA3AI::TeamDef &def = tacticOf(op).teams[team.def];
			const std::vector<Int> need = missingOf(def, team, FALSE);
			for (size_t k = 0; k < need.size(); ++k)
				if (need[k] > making(def.create[k].thing) && canMake(def.create[k].thing))
					m_teamReserve += static_cast<Real>(RA3ObjectResourceInfo::of(def.create[k].thing).calcCost(m_player, RA3ObjectResourceInfo::NO_PRODUCER));
		}
}

//-------------------------------------------------------------------------------------------------
/** (8D1020, 8CC130) each part at its own time, each computer's first look its index later: the targets every 0.2 seconds, then the tactics, every 0.2,
	* the teams every 0.3, and each frame a slot gets its tactic (whole frames: 3, 3, 4, 1) */
//-------------------------------------------------------------------------------------------------
void RA3AIPlayer::updateTactics()
{
	const UnsignedInt now = TheGameLogic->getFrame();
	static const UnsignedInt PERIODS[TACTIC_PARTS] = {3, 3, 4};
	if (m_partsAt[0] == 0)
		for (UnsignedInt &at : m_partsAt)
			at = now + m_player->getPlayerIndex();
	look();
	if (now >= m_nextEnemySort)		// (what else asks for m_enemies)
	{
		sortEnemies();
		m_nextEnemySort = now + framesOf(m_personality->view.real("EnemyResortingTime", 15.0f));
	}
	for (Int part = 0; part < TACTIC_PARTS; ++part)
	{
		if (now < m_partsAt[part])
			continue;
		m_partsAt[part] = now + PERIODS[part];
		if (part == 0)
			refreshTargets();
		else if (part == 1)
			updateTacticManager();
		else
			updateTeamMaker();
	}
	pickTactic();
}

/// (SAVE, version 14)
void RA3AIPlayer::xferTactics( Xfer *xfer )
{
	const Bool loading = xfer->getXferMode() == XFER_LOAD;
	const auto ids = [xfer, loading](std::vector<ObjectID> &v)
	{
		UnsignedShort n = static_cast<UnsignedShort>(v.size());
		xfer->xferUnsignedShort(&n);
		if (loading)
			v.assign(n, INVALID_ID);
		for (ObjectID &id : v)
			xfer->xferObjectID(&id);
	};
	UnsignedShort slots = static_cast<UnsignedShort>(m_slots.size());
	xfer->xferUnsignedShort(&slots);
	if (loading)
		m_slots.assign(slots, TargetSlot());
	for (TargetSlot &s : m_slots)
	{
		xfer->xferInt(&s.state);
		xfer->xferInt(&s.heuristic);
		xfer->xferObjectID(&s.object);
		xfer->xferCoord3D(&s.at);
		xfer->xferCoord3D(&s.firstAt);
		xfer->xferReal(&s.radius);
		xfer->xferInt(&s.whose);
		xfer->xferBool(&s.valid);
		xfer->xferBool(&s.expired);
		xfer->xferBool(&s.byStatuses);
		xfer->xferUnsignedInt(&s.filledAt);
		xfer->xferUnsignedInt(&s.triedAt);
		xfer->xferUnsignedInt(&s.tactic);
		xfer->xferUnsignedInt(&s.threatsAt);
		ids(s.threats);
	}
	for (UnsignedInt &at : m_partsAt)
		xfer->xferUnsignedInt(&at);
	xfer->xferUnsignedInt(&m_tacticNumber);
	xfer->xferUnsignedInt(&m_lastTeam.first);
	xfer->xferInt(&m_lastTeam.second);
	UnsignedShort states = static_cast<UnsignedShort>(m_stateOutUntil.size());
	xfer->xferUnsignedShort(&states);
	m_stateOutUntil.resize(states, 0);
	for (UnsignedInt &until : m_stateOutUntil)
		xfer->xferUnsignedInt(&until);
	for (Operation &op : m_ops)
	{
		xfer->xferUnsignedInt(&op.id);
		xfer->xferInt(&op.slot);
		xfer->xferInt(&op.targetKind);
		xfer->xferInt(&op.beaconKind);
		xfer->xferBool(&op.complete);
		xfer->xferBool(&op.unitsComing);
		xfer->xferBool(&op.gathering);
		xfer->xferBool(&op.rampages);
		xfer->xferBool(&op.faced);
		xfer->xferUnsignedInt(&op.completeSince);
		xfer->xferUnsignedInt(&op.checkAt);
		xfer->xferUnsignedInt(&op.idleSince);
		xfer->xferInt(&op.step);
		xfer->xferInt(&op.countdown);
		xfer->xferCoord3D(&op.aim);
		UnsignedShort points = static_cast<UnsignedShort>(op.route.size());
		xfer->xferUnsignedShort(&points);
		op.route.resize(points);
		for (Coord3D &p : op.route)
			xfer->xferCoord3D(&p);
		xfer->xferInt(&op.routeStep);
		for (Team &team : op.teams)
		{
			xfer->xferBool(&team.active);
			xfer->xferBool(&team.waiting);
			xfer->xferBool(&team.fights);
			ids(team.lookedAt);
		}
	}
}
