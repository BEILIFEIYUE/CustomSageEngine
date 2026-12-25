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

// RA3AITeamMoves.cpp -- what a team of the skirmish computer does besides fighting, as Red Alert 3 1.12 has it (AIMicroManager, E1): out of the
// way of what comes down, into buildings, the hurt to be repaired, and back when it would lose. Each time the micromanager thinks (8D98D0,
// updateTeamMicro): in every state but ALPHA_STRIKE before the state's own orders. A unit sent like this is not one of the team's free members
// until that is over (8D2E80). GGC_RA3_AI_TEAM_MOVES_OLD=1: updateMicro's own rules.
// ---------------------------------------------------------------------------

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameLogic/RA3AIPlayer.h"
#include "GameLogic/RA3AIBuild.h"

#include "Common/ActionManager.h"
#include "Common/LogicSwitch.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/RA3GlobalSettings1C.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/LogicRandomValue.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3ConquerMetrics.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Orders.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/RA3Weapon/RA3Weapon.h"
#include "WWMath/DetMath.h"	// the logic's transcendental functions

#include <algorithm>
#include <cfloat>
#include <cmath>

using namespace RA3GlobalSettings1C;

namespace
{

/// what a member was sent for (the micromanager's table of its members, +96)
enum Errand { ERRAND_CLEAR = 3, ERRAND_REPAIR = 4, ERRAND_DODGE = 9 };

Bool hasKind( const Object *o, Int bit )
{
	return RA3GameObjectTemplate::of(o->getTemplate()).hasKindOfBit(bit);
}

Real healthPart( const Object *o )
{
	const BodyModuleInterface *body = o->getBodyModule();
	return body && body->getMaxHealth() > 0.0f ? body->getHealth() / body->getMaxHealth() : 1.0f;
}

Bool returnsToReload( const Object *o )
{
	const Weapon *w = o->getCurrentWeapon();
	return w != nullptr && w->getReloadType() == RETURN_TO_BASE_TO_RELOAD;
}

Real square( Real x )
{
	return x * x;
}

} // namespace

/// out of the free ones, its target forgotten
void RA3AIPlayer::sendOff( TeamMicro &ms, ObjectID id, Int errand )
{
	ms.errands[id] = errand;
	ms.assigned.erase(id);
	ms.idle.erase(std::remove(ms.idle.begin(), ms.idle.end(), id), ms.idle.end());
}

//-------------------------------------------------------------------------------------------------
Bool RA3AIPlayer::teamMovesAsOriginal()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_AI_TEAM_MOVES_OLD");
	return tacticsAsOriginal() && microStateNew() && microAdvantageNew() && powerDriverNew() && !(old != nullptr && old[0] == '1');
}

/// (8D2E80's table) what it was sent for is over: what it cleared is no enemy's any more; it is whole again, or was neither hit nor
/// repaired for 20 seconds (87FB50); it stands
Bool RA3AIPlayer::errandOver( const Player *player, TeamMicro &ms, const Object *unit )
{
	const auto it = ms.errands.find(unit->getID());
	if (it == ms.errands.end())
		return TRUE;
	Bool over = TRUE;
	switch (it->second)
	{
		case ERRAND_CLEAR:
		{
			const Object *victim = unit->getAI() ? unit->getAI()->getCurrentVictim() : nullptr;
			over = victim == nullptr || victim->getTeam() == nullptr || player->getRelationship(victim->getTeam()) != ENEMIES;
			break;
		}
		case ERRAND_REPAIR:
		{
			const BodyModuleInterface *body = unit->getBodyModule();
			const UnsignedInt now = TheGameLogic->getFrame(), wait = 20 * LOGICFRAMES_PER_SECOND;
			const UnsignedInt *hit = body ? body->getLastDamageTimestamp() : nullptr, *healed = body ? body->getLastHealingTimestamp() : nullptr;
			const auto longAgo = [now, wait](const UnsignedInt *at) { return at == nullptr || *at == 0xffffffff || now > *at + wait; };
			over = healthPart(unit) >= 1.0f || (longAgo(hit) && longAgo(healed));
			break;
		}
		default:
			over = unit->getAI() == nullptr || unit->getAI()->isIdle();
			break;
	}
	if (over)
		ms.errands.erase(it);
	return over;
}

/** (8B8040) with DodgeThreats: a free member within the DodgeSafetyDistance of a threat (SKIRMISH_AI_THREATS_TO_DODGE) that has to do with it goes to
	* that distance, straight away from the nearest one, DodgeThreatsReactionTimeMin to Max after the first was seen; the team has one such time */
void RA3AIPlayer::dodgeThreats( TeamMicro &ms, const RA3AI::MicroDef &micro )
{
	static const Int immobile = RA3GameObjectTemplate::kindOfBit("IMMOBILE");
	static const Int held = RA3WeaponStatuses::statusIndex("IMMOBILE");
	if (!micro.dodgeThreats)
	{
		ms.dodgeAt = 0;
		return;
	}
	const UnsignedInt now = TheGameLogic->getFrame();
	Bool any = FALSE;
	const std::vector<ObjectID> free = ms.idle;
	for (ObjectID id : free)
	{
		const Object *m = TheGameLogic->findObjectByID(id);
		if (m == nullptr || hasKind(m, immobile) || RA3WeaponStatuses::isOn(m, held))
			continue;
		const Coord3D at = *m->getPosition();
		const Object *threat = nullptr;
		Real nearest = FLT_MAX, safe = 0.0f;
		for (ObjectID t : globalObjectSet(SET_SKIRMISH_AI_THREATS_TO_DODGE))
		{
			const Object *o = TheGameLogic->findObjectByID(t);
			if (o == nullptr)
				continue;
			const RA3AI::SkAIInfo &info = RA3AI::skaiOf(o->getTemplate());
			if (info.dodgeWithUnits.isSet() && !info.dodgeWithUnits.matches(m, m_player))
				continue;
			const Real distance = square(at.x - o->getPosition()->x) + square(at.y - o->getPosition()->y);
			if (square(info.dodgeSafetyDistance) > distance && nearest > distance)
			{
				threat = o;
				nearest = distance;
				safe = info.dodgeSafetyDistance;
			}
		}
		if (threat == nullptr)
			continue;
		any = TRUE;
		if (ms.dodgeAt == 0)
			ms.dodgeAt = now + GameLogicRandomValue(static_cast<Int>(micro.dodgeReactionMin * LOGICFRAMES_PER_SECOND),
				static_cast<Int>(micro.dodgeReactionMax * LOGICFRAMES_PER_SECOND));
		if (now < ms.dodgeAt)
			return;
		const Coord3D from = *threat->getPosition();
		const Real x = at.x - from.x, y = at.y - from.y, z = at.z - from.z, length = std::sqrt(x * x + y * y + z * z);
		Coord3D to = at;
		if (length <= 0.0001f)
		{
			to.x += DETMATH_cosf(m->getOrientation()) * safe;
			to.y += DETMATH_sinf(m->getOrientation()) * safe;
		}
		else
		{
			to.x += x * safe / length;
			to.y += y * safe / length;
			to.z += z * safe / length;
		}
		RA3Orders::aiGroupMove(std::vector<ObjectID>(1, id), to, m_player);
		sendOff(ms, id, ERRAND_DODGE);
	}
	if (!any)
		ms.dodgeAt = 0;
}

/// (8D3300's first) the miners too, at their UpdateTime; updateHarvesters sends them back to work
void RA3AIPlayer::dodgeWithMiners( Team &team, const RA3AI::MicroDef &micro )
{
	TeamMicro &ms = team.micro;
	ms.acc += 1.0f / 15.0f;
	if (!(micro.updateTime <= ms.acc))
		return;
	ms.acc = 0.0f;
	ms.idle.clear();
	for (ObjectID id : team.members)
		if (const Object *o = TheGameLogic->findObjectByID(id))
			if (!o->isEffectivelyDead() && o->getContainedBy() == nullptr && errandOver(m_player, ms, o))
				ms.idle.push_back(id);
	dodgeThreats(ms, micro);
}

/// (8C5DD0) with ClearGarrisons, in a fight: at each garrison among the hostile targets the first free member that clears them
void RA3AIPlayer::clearGarrisons( Team &team, const RA3AI::MicroDef &micro, const std::vector<Object *> &hostiles )
{
	static const Int garrison = RA3GameObjectTemplate::kindOfBit("GARRISON"), clears = RA3GameObjectTemplate::kindOfBit("ANTI_GARRISON");
	if (!micro.clearGarrisons)
		return;
	for (Object *h : hostiles)
	{
		if (!hasKind(h, garrison))
			continue;
		for (ObjectID id : team.micro.idle)
		{
			Object *m = TheGameLogic->findObjectByID(id);
			if (m == nullptr || !hasKind(m, clears))
				continue;
			microOrder(team, micro, m, h, 0);
			team.micro.errands[id] = ERRAND_CLEAR;
			team.micro.idle.erase(std::remove(team.micro.idle.begin(), team.micro.idle.end(), id), team.micro.idle.end());
			break;
		}
	}
}

/// (8B7AF0) every free infantryman gets into the first of these with room that is nearer than EnterGarrisonableStructureDistance; he is the team's no
/// longer
void RA3AIPlayer::enterBuildings( Team &team, const RA3AI::MicroDef &micro, const std::set<ObjectID> &buildings )
{
	static const Int infantry = RA3GameObjectTemplate::kindOfBit("INFANTRY"), stays = RA3GameObjectTemplate::kindOfBit("SKIRMISH_AI_DONT_GARRISON");
	const std::vector<ObjectID> free = team.micro.idle;
	for (ObjectID id : free)
	{
		const Object *m = TheGameLogic->findObjectByID(id);
		if (m == nullptr || !hasKind(m, infantry) || hasKind(m, stays))
			continue;
		for (ObjectID b : buildings)
		{
			Object *building = TheGameLogic->findObjectByID(b);
			const ContainModuleInterface *in = building ? building->getContainFor(m, TRUE) : nullptr;
			if (in == nullptr || !in->isGarrisonable() || !TheActionManager->canEnterObject(m, building, CMD_FROM_PLAYER, CHECK_CAPACITY) || square(micro.garrisonDistance) <=
				square(building->getPosition()->x - m->getPosition()->x) + square(building->getPosition()->y - m->getPosition()->y))
				continue;
			RA3Orders::aiGroupEnter(std::vector<ObjectID>(1, id), building, m_player);
			team.micro.idle.erase(std::remove(team.micro.idle.begin(), team.micro.idle.end(), id), team.micro.idle.end());
			team.micro.assigned.erase(id);
			team.members.erase(std::remove(team.members.begin(), team.members.end(), id), team.members.end());
			break;
		}
	}
}

/** (8B85C0) with PullbackInjured: a free vehicle, ship or aircraft (not SKIRMISH_AI_DONT_REPAIR) that is below PullbackInjuredHealthPct or booby
	* trapped goes to the nearest building of its or an ally's that repairs its kind (the army's VehicleRepairFacility, NavalRepairFacility,
	* AircraftRepairFacility): in where it can get in, else beside it. None: it fights on */
void RA3AIPlayer::sendInjured( TeamMicro &ms, const RA3AI::MicroDef &micro )
{
	static const Int kinds[] = {RA3GameObjectTemplate::kindOfBit("AIRCRAFT"), RA3GameObjectTemplate::kindOfBit("HUGE_VEHICLE"),
		RA3GameObjectTemplate::kindOfBit("VEHICLE")};
	static const Int never = RA3GameObjectTemplate::kindOfBit("SKIRMISH_AI_DONT_REPAIR"), trapped = RA3WeaponStatuses::statusIndex("BOOBY_TRAPPED");
	enum { LAND = 1, WATER = 0x82, AIR = 8 };
	if (!micro.pullbackInjured || m_army == nullptr)
		return;
	const std::vector<ObjectID> free = ms.idle;
	for (ObjectID id : free)
	{
		const Object *m = TheGameLogic->findObjectByID(id);
		if (m == nullptr || !(hasKind(m, kinds[0]) || hasKind(m, kinds[1]) || hasKind(m, kinds[2])) || hasKind(m, never) ||
		    (!RA3WeaponStatuses::isOn(m, trapped) && micro.pullbackHealth <= healthPart(m)))
			continue;
		const UnsignedInt surfaces = RA3ConquerMetrics::locomotorSurfaces(m->getTemplate());
		const auto mayEnter = [m](const Object *b) { return TheActionManager->canEnterObject(m, b, CMD_FROM_PLAYER, CHECK_CAPACITY); };
		const Object *best = nullptr;
		Real nearest = FLT_MAX;
		for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
		{
			const Player *p = ThePlayerList->getNthPlayer(i);
			if (p == nullptr || (p != m_player && m_player->getRelationship(p->getDefaultTeam()) != ALLIES))
				continue;
			for (ObjectID b : playerObjectSet(i, SET_STRUCTURES))
			{
				const Object *o = TheGameLogic->findObjectByID(b);
				if (o == nullptr || o->isEffectivelyDead())
					continue;
				const auto is = [o](const ThingTemplate *t) { return t != nullptr && RA3AI::same(o->getTemplate(), t); };
				Bool suits;
				if (returnsToReload(m))
					suits = is(m_army->aircraftRepair) && mayEnter(o);
				else
					suits = ((((surfaces & (LAND | AIR)) != 0 && is(m_army->vehicleRepair)) || ((surfaces & (WATER | AIR)) != 0 && is(m_army->navalRepair))) &&
						((surfaces & AIR) != 0 || RA3Pathfinder::get() == nullptr ||
						 RA3Pathfinder::get()->ra3SurfacesReach(surfaces, *m->getPosition(), *o->getPosition(), o->getID())));
				const Coord3D *x = m->getPosition(), *y = o->getPosition();
				const Real distance = square(x->x - y->x) + square(x->y - y->y) + square(x->z - y->z);
				if (suits && nearest > distance)
				{
					nearest = distance;
					best = o;
				}
			}
		}
		if (best == nullptr)
			continue;
		if (mayEnter(best))
			RA3Orders::aiGroupEnter(std::vector<ObjectID>(1, id), best, m_player);
		else
			RA3Orders::aiGroupMove(std::vector<ObjectID>(1, id), *best->getPosition(), m_player);
		sendOff(ms, id, ERRAND_REPAIR);
	}
}

/// (893320 with RetreatBaseCriteria) the base a team falls back to; FALSE: it has none. (GGC_RA3_AI_BUILD_OLD=1, no bases kept: the nearest, not a
/// captured one if there is another)
Bool RA3AIPlayer::fallbackBase( const RA3AI::MicroDef &micro, const Coord3D &from, Coord3D &at ) const
{
	if (m_build)
		return m_build->baseBy(micro.view.child("RetreatBaseCriteria"), from, at);
	const Object *best = nullptr;
	Bool taken = TRUE;
	Real nearest = FLT_MAX;
	for (const Object *base : bases())
	{
		const Bool captured = m_captured.count(base->getID()) != 0;
		const Real distance = square(base->getPosition()->x - from.x) + square(base->getPosition()->y - from.y);
		if (best == nullptr || (taken && !captured) || (captured == taken && distance < nearest))
		{
			best = base;
			taken = captured;
			nearest = distance;
		}
	}
	if (best == nullptr)
		return FALSE;
	at = *best->getPosition();
	return TRUE;
}

/** (896270) the team falls back: it does already and is not yet RetreatMinDistanceToFallback from where that began; or there are hostile targets, not
	* only aircraft that must go home to reload, it is not slower than RetreatSpeedBuffer times them (both on average), it is
	* RetreatMinDistanceFromBase from its base at least, and its strength (86F030 both ways, the last time it thought) is below RetreatPowerAdvantage */
Bool RA3AIPlayer::fallsBack( const TeamMicro &ms, const RA3AI::MicroDef &micro, const std::vector<Object *> &hostiles, const Coord3D &middle, Real strength ) const
{
	if (ms.state == 1 && square(micro.retreatMinDistanceToFallback) >
		square(middle.x - ms.fellBackFrom.x) + square(middle.y - ms.fellBackFrom.y) + square(middle.z - ms.fellBackFrom.z))
		return TRUE;
	if (hostiles.empty() || std::all_of(hostiles.begin(), hostiles.end(), returnsToReload))
		return FALSE;
	const auto speed = [](const Object *o) { return o->getAI() ? o->getAI()->getCurLocomotorSpeed() : 0.0f; };
	Real theirs = 0.0f, mine = 0.0f;
	for (const Object *o : hostiles)
		theirs += speed(o);
	theirs /= static_cast<Real>(hostiles.size());
	for (ObjectID id : ms.idle)
		if (const Object *o = TheGameLogic->findObjectByID(id))
			mine += speed(o);
	mine = ms.idle.empty() ? 0.0f : mine / static_cast<Real>(ms.idle.size());
	if (micro.retreatSpeedBuffer * theirs > mine)
		return FALSE;
	Coord3D base;
	const Real away = fallbackBase(micro, middle, base) ? square(middle.x - base.x) + square(middle.y - base.y) + square(middle.z - base.z) : FLT_MAX;
	return square(micro.retreatMinDistanceFromBase) <= away && micro.retreatPowerAdvantage > strength;
}

/// (896980) all of it to that base; again each time one of them has nothing to do
void RA3AIPlayer::fallBack( Team &team, const RA3AI::MicroDef &micro, const Coord3D &middle )
{
	TeamMicro &ms = team.micro;
	const Bool first = ms.prevState != 1;
	if (first)
		ms.fellBackFrom = middle;
	std::vector<ObjectID> ids;
	Bool idle = first;
	for (ObjectID id : team.members)
	{
		const Object *o = TheGameLogic->findObjectByID(id);
		if (o == nullptr || o->isEffectivelyDead() || o->getContainedBy() != nullptr)
			continue;
		ids.push_back(id);
		idle = idle || (o->getAI() != nullptr && o->getAI()->isIdle());
	}
	Coord3D base;
	if (!idle || !fallbackBase(micro, middle, base))
		return;
	RA3Orders::aiGroupMove(ids, base, m_player);
	ms.assigned.clear();
}
