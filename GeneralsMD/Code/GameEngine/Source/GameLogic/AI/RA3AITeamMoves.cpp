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

#include "Common/SageGame.h"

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
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/RA3OreMinerBehavior.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3ConquerMetrics.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/RA3Locomotor.h"
#include "GameLogic/RA3Orders.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/RA3PushGame.h"
#include "GameLogic/RA3TargetRecord.h"
#include "GameLogic/RA3Weapon/RA3Weapon.h"
#include "GameLogic/SageFsm.h"
#include "WWMath/DetMath.h"	// the logic's transcendental functions

#include <algorithm>
#include <cfloat>
#include <cmath>

using namespace RA3GlobalSettings1C;

namespace
{

/// what a member was sent for (the micromanager's table of its members, +96)
enum Errand { ERRAND_CLEAR = 3, ERRAND_REPAIR = 4, ERRAND_BACK_OFF = 5, ERRAND_LET_OUT = 8, ERRAND_DODGE = 9 };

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
/// repaired for 20 seconds (87FB50; one that never was: from 20 seconds into the game on, its frame is -1, 7934C0.
/// GGC_RA3_AI_NEVER_HIT_OLD=1: at once); who backs off or dodges does not move any more (5 and 9: 755BD0 with 0); who lets his passengers
/// out (8) is in none of the states 28, 29, 108 (6D9AE0)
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
			const char *old = GGC_LOGIC_ENV("GGC_RA3_AI_NEVER_HIT_OLD");
			const Bool atOnce = !Sage::isRedAlert3Family() || (old != nullptr && old[0] == '1');
			const auto longAgo = [now, wait, atOnce](const UnsignedInt *at)
			{
				const UnsignedInt frame = at != nullptr ? *at : 0xffffffff;
				return (atOnce && frame == 0xffffffff) || now > frame + wait;
			};
			over = healthPart(unit) >= 1.0f || (longAgo(hit) && longAgo(healed));
			break;
		}
		case ERRAND_LET_OUT:
			if (const AIUpdateInterface *ai = asksRootState() ? unit->getAI() : nullptr)
			{
				const StateID state = ai->getMachineStateID();
				over = state != 28 && state != 29 && state != 108;
				break;
			}
			[[fallthrough]];
		default:
			over = unit->getAI() == nullptr || (asksRootState() ? !unit->getAI()->isMoving() : unit->getAI()->isIdle());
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

//-------------------------------------------------------------------------------------------------
Bool RA3AIPlayer::minersAsOriginal()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_AI_MINERS_OLD");
	return teamMovesAsOriginal() && !(old != nullptr && old[0] == '1');
}

/** (8D3300's own: 8C5F30, 8ACB40) with enemies about, a free miner that has no refinery within 350 is stopped; one within 175 of it, or any while the
	* player has none, goes for the nearest of them in its sight that it can run over or shoot at. Then those that stand are sent to ore or home with it */
void RA3AIPlayer::minersWork( Team &team, const RA3AI::MicroDef &micro, const std::vector<Object *> &hostiles )
{
	static const Int parked = RA3WeaponStatuses::statusIndex("PARKED_AT_AIRFIELD");
	TeamMicro &ms = team.micro;
	if (ms.hostiles)
	{
		const Bool hasRefinery = !playerObjectSet(m_player->getPlayerIndex(), SET_ORE_COLLECTORS).empty();
		std::vector<ObjectID> running;
		for (ObjectID id : ms.idle)
		{
			Object *m = TheGameLogic->findObjectByID(id);
			if (m == nullptr)
				continue;
			const Coord3D at = *m->getPosition();
			if (hasRefinery)
			{
				const Object *refinery = nullptr;
				Real nearest = 350.0f;
				for (const Seen &s : m_seen)
				{
					if ((s.relation != 8 && s.relation != 1) || m_army == nullptr || s.obj->getTemplate() != m_army->primaryCollector)
						continue;
					const Coord3D &there = *s.obj->getPosition();
					const Real edge = std::sqrt(square(there.x - at.x) + square(there.y - at.y)) - s.obj->getGeometryInfo().getBoundingCircleRadius();
					if (edge > nearest || (refinery != nullptr && edge == nearest))
						continue;
					refinery = s.obj;
					nearest = edge;
				}
				if (refinery == nullptr)
				{
					RA3Orders::aiGroupStop(std::vector<ObjectID>(1, id), m_player);
					continue;
				}
				if (square(refinery->getPosition()->x - at.x) + square(refinery->getPosition()->y - at.y) > square(175.0f))
					continue;
			}
			Object *prey = nullptr;
			Real least = FLT_MAX;
			for (Object *h : hostiles)
			{
				const Real away = square(h->getPosition()->x - at.x) + square(h->getPosition()->y - at.y);
				if (away >= least || square(m->getVisionRange() * micro.searchMultiplier) <= away)
					continue;
				if (!RA3Push::crushes(m, h, TRUE))
				{
					const CanAttackResult can = m->isAbleToAttack() ? m->getAbleToAttackSpecificObject(ATTACK_NEW_TARGET, h, CMD_FROM_PLAYER) : ATTACKRESULT_NOT_POSSIBLE;
					if (can != ATTACKRESULT_POSSIBLE && can != ATTACKRESULT_POSSIBLE_AFTER_MOVING)
						continue;
				}
				prey = h;
				least = away;
			}
			if (prey != nullptr && microOrder(team, micro, m, prey, 0) == 2)
				running.push_back(id);
		}
		for (ObjectID id : running)
			ms.idle.erase(std::remove(ms.idle.begin(), ms.idle.end(), id), ms.idle.end());
	}
	const UnsignedInt now = TheGameLogic->getFrame(), still = static_cast<UnsignedInt>(static_cast<Int>(micro.unitIdleTime * LOGICFRAMES_PER_SECOND));
	const std::vector<ObjectID> free = ms.idle;
	for (ObjectID id : free)
	{
		const Object *m = TheGameLogic->findObjectByID(id);
		if (m == nullptr || ms.errands.count(id))
			continue;
		const auto since = ms.still.find(id);
		if (teamMicroAsOriginal())
		{
			if (hasNothingToDo(ms, micro, m))
				sendToOre(ms, m);
			continue;
		}
		const AIUpdateInterface *ai = m->getAI();
		if (ai == nullptr || ai->isIdle() || ai->isAttacking() || RA3WeaponStatuses::isOn(m, parked) || (since != ms.still.end() && now > since->second.since + still))
			sendToOre(ms, m);
	}
}

/** (8A4EF0) less than half full: to the nearest ore mine that no other harvester, whoever's, goes to or comes from; else to its refinery, or the nearest
	* free one, its own from then on */
void RA3AIPlayer::sendToOre( TeamMicro &ms, const Object *miner )
{
	const RA3OreMinerBehavior *load = RA3OreMinerBehavior::of(miner);
	if (load == nullptr)
		return;
	const Coord3D at = *miner->getPosition();
	const auto away = [&at](const Object *o) { return square(o->getPosition()->x - at.x) + square(o->getPosition()->y - at.y) + square(o->getPosition()->z - at.z); };
	const Object *to = nullptr;
	Real nearest = FLT_MAX;
	if (load->getDeliveryCapacity() > 0 && static_cast<Real>(load->getLoad()) / static_cast<Real>(load->getDeliveryCapacity()) < 0.5f)
	{
		std::set<ObjectID> taken;
		for (ObjectID id : globalObjectSet(SET_GLOBAL_HARVESTERS))
		{
			Object *o = id != miner->getID() ? TheGameLogic->findObjectByID(id) : nullptr;
			AIUpdateInterface *ai = o ? o->getAI() : nullptr;
			if (ai == nullptr)
				continue;
			if (const SageMachine *root = dynamic_cast<const SageMachine *>(ai->getRootStateMachine()))
				taken.insert(root->getRA3OreNode());
			if (const RA3OreMinerBehavior *other = RA3OreMinerBehavior::of(o))		// (+32)
				taken.insert(other->getLastDock());
		}
		for (ObjectID id : globalObjectSet(SET_ORE_MINES))
		{
			const Object *mine = TheGameLogic->findObjectByID(id);
			if (mine == nullptr || taken.count(id) || away(mine) >= nearest)
				continue;
			to = mine;
			nearest = away(mine);
		}
	}
	else
	{
		const auto home = m_minerHome.find(miner->getID());
		to = home != m_minerHome.end() ? TheGameLogic->findObjectByID(home->second) : nullptr;
		if (to == nullptr)
		{
			for (ObjectID id : m_freeRefineries)
			{
				const Object *refinery = TheGameLogic->findObjectByID(id);
				if (refinery == nullptr || away(refinery) >= nearest)
					continue;
				to = refinery;
				nearest = away(refinery);
			}
			if (to != nullptr)
				giveRefinery(miner->getID(), to->getID());
		}
	}
	if (to == nullptr)
		return;
	const std::vector<ObjectID> one(1, miner->getID());
	if (TheActionManager->canTransferSuppliesAt(miner, to))
		RA3Orders::aiGroupDock(one, to, m_player);
	else
		RA3Orders::aiGroupMove(one, *to->getPosition(), m_player);
	ms.assigned.erase(miner->getID());
}

/// (GGC_RA3_AI_MINERS_OLD=1) the miners dodge at their UpdateTime; updateHarvesters sends them back to work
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

/** (8B7DD0, the last of COMBAT and SIEGE) with ReverseMove: a free member that can drive backwards and is nearer to what it fights than its weapon's range
	* less 10 backs off to that far, but while a weapon with UseLongLockOnTimeCode takes aim. What it fights is its own target (6DDC10), not one that only a
	* turret of its has picked. GGC_RA3_AI_KEEPDIST_OWN_OLD=1: that one too */
void RA3AIPlayer::keepDistance( TeamMicro &ms )
{
	const Bool ownOnly = RA3ObjectExtension::isNew( GGC_LOGIC_ENV("GGC_RA3_AI_KEEPDIST_OWN_OLD") );
	const Bool lock112 = RA3ObjectExtension::isNew( GGC_LOGIC_ENV("GGC_RA3_AI_KEEPDIST_LOCK_OLD") );
	const Bool reach112 = RA3ObjectExtension::isNew( GGC_LOGIC_ENV("GGC_RA3_AI_OWNER_REACH_OLD") );
	const std::vector<ObjectID> free = ms.idle;
	for (ObjectID id : free)
	{
		const Object *m = TheGameLogic->findObjectByID(id);
		const RA3AIUpdateInterface *ai = m ? RA3AIUpdateInterface::fromAI(m->getAI()) : nullptr;
		const RA3Locomotor *loco = ai ? ai->getRA3CurLocomotor() : nullptr;
		const RA3TargetRecord *own = ownOnly && ai ? ai->ra3TargetRecord() : nullptr;
		const Object *victim = own != nullptr ? own->current() : ai ? m->getAI()->getCurrentVictim() : nullptr;
		const RA3Weapon *w = m ? dynamic_cast<const RA3Weapon *>(m->getCurrentWeapon()) : nullptr;
		if (loco == nullptr || !loco->ra3CanReverseMove() || victim == nullptr || w == nullptr ||
		    (RA3ConquerMetrics::locksOnLong(w->getTemplate()) &&
		     (lock112 ? w->ra3MachineStateNow() != RA3Weapon::STATE_READY : w->ra3MachineStateNow() == RA3Weapon::STATE_PREFIRE)))
			continue;
		const Coord3D at = *m->getPosition(), his = *victim->getPosition();
		const Real x = at.x - his.x, y = at.y - his.y, z = at.z - his.z, away = std::sqrt(x * x + y * y + z * z);
		const Real range = (reach112 ? w->getReachOfOwner(m) : w->getAttackRange(m)) - 10.0f;
		if (range <= away || away <= 0.0f)
			continue;
		const Coord3D to = {his.x + x * range / away, his.y + y * range / away, his.z + z * range / away};
		RA3Orders::aiGroupReverse(std::vector<ObjectID>(1, id), to, m_player);
		sendOff(ms, id, ERRAND_BACK_OFF);
	}
}

/// GGC_RA3_AI_REPAIR_PLACE_OLD=1: an airfield only with room for it, the way by every surface it ever goes on, as before
static Bool repairPlaceAsOriginal()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_AI_REPAIR_PLACE_OLD");
	return RA3Pathfinder::ra3ObjectReachOn() && !(old != nullptr && old[0] == '1');
}

/** (8B85C0) with PullbackInjured: a free vehicle, ship or aircraft (not SKIRMISH_AI_DONT_REPAIR) that is below PullbackInjuredHealthPct or booby
	* trapped goes to the nearest building of its or an ally's that repairs its kind (the army's VehicleRepairFacility, NavalRepairFacility,
	* AircraftRepairFacility): in where it can get in, else beside it (the nearest airfield may be full: room is asked for only then).
	* None: it fights on */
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
		const Bool original = repairPlaceAsOriginal() && RA3Pathfinder::get() != nullptr;
		const auto comesTo = [m, surfaces, original](const Object *b)		// (6AFFC0)
		{
			if (original)
				return RA3Pathfinder::get()->ra3ObjectReach(m, b) != FALSE;
			return (surfaces & AIR) != 0 || RA3Pathfinder::get() == nullptr ||
				RA3Pathfinder::get()->ra3SurfacesReach(surfaces, *m->getPosition(), *b->getPosition(), b->getID());
		};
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
					suits = is(m_army->aircraftRepair) && (original ? TheActionManager->canEnterObject(m, o, CMD_FROM_PLAYER, DONT_CHECK_CAPACITY) : mayEnter(o));
				else
					suits = ((((surfaces & (LAND | AIR)) != 0 && is(m_army->vehicleRepair)) || ((surfaces & (WATER | AIR)) != 0 && is(m_army->navalRepair))) && comesTo(o));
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

/// (896980) all of it to that base; again each time one of them does not move (755BD0 with 0)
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
		idle = idle || (o->getAI() != nullptr && (asksRootState() ? !o->getAI()->isMoving() : o->getAI()->isIdle()));
	}
	Coord3D base;
	if (!idle || !fallbackBase(micro, middle, base))
		return;
	RA3Orders::aiGroupMove(ids, base, m_player);
	ms.assigned.clear();
}
