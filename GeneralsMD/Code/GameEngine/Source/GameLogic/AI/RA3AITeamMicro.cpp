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

// ---------------------------------------------------------------------------
// RA3AITeamMicro.cpp -- how a team of the skirmish computer fights, as Red Alert 3 1.12 has it (AIMicroManager, 8D98D0, E1). Each UpdateTime:
//
//   1. Every member looks round (lookRound, 8C6780): the enemies it sees within its vision times EnemySearchDistanceVisionMultiplier are the hostile
//      ones, the passive ones (harvesters, engineers, buildings that are neither garrisons nor base defenses) or walls. The team's target is the
//      operation's when a member sees it, else the nearest passive one (8CDA90).
//   2. How it stands against the hostile ones (weighTeam), who is free (findFree, 8D2E80), and by that its state (chooseState, 8A4A20).
//   3. In every state out of the way, abilities, the hurt to be repaired (RA3AITeamMoves.cpp, RA3AIToggles.cpp); then the state's own orders.
//
// Its orders are messages, as a player's: by RA3Orders the next frame. CSE_RA3_AI_TEAM_MICRO_OLD=1: updateTeamMicro's old way (RA3AIMicro.cpp).
// ---------------------------------------------------------------------------

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/SageGame.h"

#include "GameLogic/RA3AIPlayer.h"
#include "GameLogic/RA3AIBuild.h"

#include "Common/ActionManager.h"
#include "Common/LogicSwitch.h"
#include "Common/Player.h"
#include "Common/RA3GlobalSettings1C.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/LogicRandomValue.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/RA3ActiveBody.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/RA3AttachUpdate.h"
#include "GameLogic/Module/RA3SecondaryDamageTracker.h"
#include "GameLogic/RA3Mover.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Module/SlavedUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3ConquerMetrics.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Orders.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/RA3PushGame.h"
#include "GameLogic/RA3TargetRecord.h"
#include "GameLogic/RA3Visibility.h"
#include "GameLogic/RA3Weapon/RA3Weapon.h"
#include "GameLogic/RA3Weapon/RA3WeaponTemplate.h"
#include "GameLogic/TerrainLogic.h"
#include "GameNetwork/GameInfo.h"
#include "WWMath/DetMath.h"	// the logic's transcendental functions

#include <algorithm>
#include <cfloat>
#include <cmath>

using namespace RA3GlobalSettings1C;

namespace RA3WeaponReach { Bool ofAny( const Object *obj, const Object *target, Bool riders ); }	// RA3FsmTable.cpp

namespace
{

Bool microStep112( const char *old ) { return Sage::isRedAlert3Family() && !(old != nullptr && old[0] == '1'); }

/// (8A4A20) a team's states
enum { ALPHA_STRIKE, RETREAT, COMBAT, CLEANUP, SIEGE, GATHER, OPEN_TARGET, HARVEST, IDLE, DEMOLISH_WALL };
/// (8D2E80's table) what a member is about when it is not free
enum { CRUSHING = 1, GARRISONING = 2, REPAIRING = 4, DEPLOYING = 8 };

Bool hasKind( const Object *o, Int bit )
{
	return RA3GameObjectTemplate::of(o->getTemplate()).hasKindOfBit(bit);
}

Real square( Real x ) { return x * x; }

Real flat2( const Coord3D &a, const Coord3D &b )
{
	return square(a.x - b.x) + square(a.y - b.y);
}

Real space2( const Coord3D &a, const Coord3D &b )
{
	return flat2(a, b) + square(a.z - b.z);
}

UnsignedInt framesOf( Real seconds )
{
	return static_cast<UnsignedInt>(static_cast<Int>(seconds * LOGICFRAMES_PER_SECOND));
}

Real healthOf( const Object *o )
{
	const BodyModuleInterface *body = o->getBodyModule();
	return body ? body->getHealth() : 0.0f;
}

Real speedOf( const Object *o )
{
	return o->getAI() ? o->getAI()->getCurLocomotorSpeed() : 0.0f;
}

Real rangeOf( const Object *o )
{
	const Weapon *w = o->getCurrentWeapon();
	if (w == nullptr)
		return 0.0f;
	return microStep112(CSE_LOGIC_ENV("CSE_RA3_AI_OWNER_REACH_OLD")) ? RA3Weapon::orNone(w).getReachOfOwner(o) : w->getAttackRange(o);
}

Bool canAttack( const Object *o, Object *target, Bool standing )
{
	const CanAttackResult can = o->getAbleToAttackSpecificObject(ATTACK_NEW_TARGET, target, CMD_FROM_PLAYER);
	return can == ATTACKRESULT_POSSIBLE || (!standing && can == ATTACKRESULT_POSSIBLE_AFTER_MOVING);
}

/// (6DAD00 -> 6D5BF0) how much of its base max health the secondary damage in it comes to
Real secondaryPart( const Object *o )
{
	const RA3SecondaryDamageTracker *tracker = RA3SecondaryDamageTracker::of(o);
	const BodyModuleInterface *body = o->getBodyModule();
	if (tracker == nullptr || body == nullptr)
		return 0.0f;
	const RA3ActiveBody *ra3Body = microStep112(CSE_LOGIC_ENV("CSE_RA3_AI_SECONDARY_RAW_MAX_OLD")) ? RA3ActiveBody::ra3Of(o) : nullptr;
	const Real maxHealth = ra3Body != nullptr ? ra3Body->getDataMaxHealth() : body->getMaxHealth();
	return maxHealth > 0.0f ? tracker->getAmount() / maxHealth : 0.0f;
}

/// (8CDF20, 8CE480) it fires, or aims, at something with a weapon that takes long to lock on: let be
Bool lockedOn( const Object *o )
{
	const RA3Weapon *w = RA3Weapon::of(o->getCurrentWeapon());
	return o->getAI() != nullptr && o->getAI()->getCurrentVictim() != nullptr && w != nullptr && RA3ConquerMetrics::locksOnLong(w->getTemplate()) &&
		w->ra3MachineStateNow() != RA3Weapon::STATE_READY;
}

/// (888850 -> 6F7E20) one of its own weapons reaches one of them (legal target too)
Bool reachesOneOf( const Object *o, const std::vector<Object *> &units )
{
	if (microStep112(CSE_LOGIC_ENV("CSE_RA3_AI_REACH_LEGAL_OLD")))
	{
		for (const Object *unit : units)
			if (RA3WeaponReach::ofAny(o, unit, FALSE))
				return TRUE;
		return FALSE;
	}
	for (Int slot = 0; slot < o->getWeaponSlotCount(); ++slot)
		if (const Weapon *w = o->getWeaponInWeaponSlot(static_cast<WeaponSlotType>(slot)))
			for (const Object *unit : units)
				if (w->isWithinAttackRange(o, unit))
					return TRUE;
	return FALSE;
}

Bool isSlaved( const Object *o )
{
	for (BehaviorModule **m = o->getBehaviorModules(); m != nullptr && *m != nullptr; ++m)
		if (const SlavedUpdateInterface *slaved = (*m)->getSlavedUpdateInterface())
			return slaved->getSlaverID() != INVALID_ID;
	return FALSE;
}

} // namespace

/// what a team has to do with while it thinks
struct RA3AIPlayer::MicroLook
{
	size_t op;
	Team &team;
	const RA3AI::MicroDef &micro;
	std::vector<Object *> members, hostiles, passives;
	Coord3D middle = {0.0f, 0.0f, 0.0f};		///< (+420) the members'
	Real speeds = 0.0f;							///< (+664) of the hostile ones, all together
};

//-------------------------------------------------------------------------------------------------
Bool RA3AIPlayer::teamMicroAsOriginal()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_AI_TEAM_MICRO_OLD");
	return togglesAsOriginal() && minersAsOriginal() && !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
//--- what it sees
//-------------------------------------------------------------------------------------------------

/// (888930, 8888D0) one it deals with: to be attacked at all, outside, nobody's slave, a garrison with somebody in it; once it has a target no base
/// defense that is disabled
Bool RA3AIPlayer::dealsWith( const TeamMicro &ms, const Object *o ) const
{
	static const Int garrison = RA3GameObjectTemplate::kindOfBit("GARRISON"), defense = RA3GameObjectTemplate::kindOfBit("FS_BASE_DEFENSE");
	static const Int left[] = {RA3GameObjectTemplate::kindOfBit("UNATTACKABLE"), RA3GameObjectTemplate::kindOfBit("SKIRMISH_AI_DONT_CONSIDER_THREAT"),
		RA3GameObjectTemplate::kindOfBit("PROJECTILE"), RA3GameObjectTemplate::kindOfBit("INERT"), RA3GameObjectTemplate::kindOfBit("DEBRIS"),
		RA3GameObjectTemplate::kindOfBit("INERT_SHROUD_REVEALER"), RA3GameObjectTemplate::kindOfBit("HUSK"), RA3GameObjectTemplate::kindOfBit("WALL_HUB"),
		RA3GameObjectTemplate::kindOfBit("WALL_SEGMENT"), RA3GameObjectTemplate::kindOfBit("WALL_PIECE")};
	static const Int unattackable = RA3WeaponStatuses::statusIndex("UNATTACKABLE"), enclosed = RA3WeaponStatuses::statusIndex("ENCLOSED");
	if (RA3WeaponStatuses::isOn(o, unattackable) || RA3WeaponStatuses::isOn(o, enclosed) || o->getContainedBy() != nullptr || isSlaved(o) ||
	    std::any_of(std::begin(left), std::end(left), [o](Int kind) { return hasKind(o, kind); }))
		return FALSE;
	if (hasKind(o, garrison))
		return o->getContain() != nullptr && o->getContain()->getContainCount() > 0;
	return ms.target == INVALID_ID || !hasKind(o, defense) || !o->isDisabled();
}

/// (6DDA90, E1) active locomotor has LOCOMOTORSURFACE_AIR (bit 8)
static Bool hasAirLocomotorNow( const Object *o )
{
	const RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(o);
	const RA3Locomotor *loco = ai ? ai->getRA3CurLocomotor() : nullptr;
	return loco != nullptr && (loco->getLegalSurfaces() & LOCOMOTORSURFACE_AIR) != 0;
}

/// (8826E0) one more than 35 above a member that does not fire up cliffs: only with a way there
static Bool canGoFor( Object *member, const Object *o )
{
	const Bool go112 = microStep112(CSE_LOGIC_ENV("CSE_RA3_AI_CAN_GO_FOR_OLD"));
	const RA3AI::SkAIInfo &info = RA3AI::skaiOf(member->getTemplate());
	if (!info.present || info.canFireUpCliffs ||
	    (go112 ? (hasAirLocomotorNow(member) || hasAirLocomotorNow(o)) : (member->isAirborneTarget() || o->isAirborneTarget())) ||
	    o->getPosition()->z - member->getPosition()->z <= 35.0f)
		return TRUE;
	if (member->getAI() == nullptr)
		return go112 ? FALSE : TRUE;
	RA3Pathfinder *paths = RA3Pathfinder::get();
	return paths == nullptr || paths->ra3QuickReach("aimicro", member, member->getAI()->getPathfindLocoProps(), member->getPosition(), o->getPosition(),
		go112 ? o->getID() : INVALID_ID);
}

/// (8886D0) a member may pick it up, get into it or do something to it
Bool RA3AIPlayer::canDealWith( const std::vector<Object *> &members, Object *o ) const
{
	static const Int spared = RA3WeaponStatuses::statusIndex("SKIRMISH_AI_DO_NOT_ATTACK"), crate = RA3GameObjectTemplate::kindOfBit("CRATE");
	const Bool go112 = microStep112(CSE_LOGIC_ENV("CSE_RA3_AI_CAN_GO_FOR_OLD"));
	return !RA3WeaponStatuses::isOn(o, spared) && std::any_of(members.begin(), members.end(), [&](Object *m) {
		return (hasKind(o, crate) && !(go112 ? hasAirLocomotorNow(m) : m->isAirborneTarget())) ||
			TheActionManager->canEnterObject(m, o, CMD_FROM_PLAYER, CHECK_CAPACITY) || damageRate(m, o) > 0.0f;
	});
}

/// (8CDA90, 8965F0, 8A4DB0) IgnoreTargets: not one of those, but near the base RetreatBaseCriteria take
Bool RA3AIPlayer::passesOver( const MicroLook &look, const Object *o ) const
{
	Coord3D base;
	return look.micro.ignoreTargets.isSet() && look.micro.ignoreTargets.matches(o, m_player) &&
		!(fallbackBase(look.micro, look.middle, base) && space2(base, *o->getPosition()) <= square(look.micro.ignoreBaseDistance));
}

/// (8B8BB0) once
static void addTo( std::vector<Object *> &all, Object *o )
{
	if (std::find(all.begin(), all.end(), o) == all.end())
		all.push_back(o);
}

/** (8C6780) each member: who hit it in the last five seconds, if it is an enemy; all it sees; whether the operation's target is there. Those who see somebody,
	* and those near the team's middle, are its army */
void RA3AIPlayer::lookRound( MicroLook &look )
{
	static const Int wall[] = {RA3GameObjectTemplate::kindOfBit("WALL_PIECE"), RA3GameObjectTemplate::kindOfBit("WALL_HUB"), RA3GameObjectTemplate::kindOfBit("WALL_SEGMENT")};
	static const Int harvester = RA3GameObjectTemplate::kindOfBit("HARVESTER"), engineer = RA3GameObjectTemplate::kindOfBit("ENGINEER"),
		structure = RA3GameObjectTemplate::kindOfBit("STRUCTURE"), garrison = RA3GameObjectTemplate::kindOfBit("GARRISON"),
		defense = RA3GameObjectTemplate::kindOfBit("FS_BASE_DEFENSE");
	const Operation &op = m_ops[look.op];
	const RA3AI::MicroDef &micro = look.micro;
	TeamMicro &ms = look.team.micro;
	const UnsignedInt now = TheGameLogic->getFrame();
	ms.target = INVALID_ID;
	ms.tacticalInRange = ms.wallsSeen = FALSE;
	ms.army.clear();
	Object *tactical = op.target != INVALID_ID ? TheGameLogic->findObjectByID(op.target) : nullptr;
	const Bool atObject = tactical != nullptr;
	if (const RA3AttachUpdate *sits = tactical ? RA3AttachUpdate::of(tactical) : nullptr)
		if (sits->getParentID() != INVALID_ID)
			tactical = TheGameLogic->findObjectByID(sits->getParentID());
	for (Object *m : look.members)
	{
		if (now > ms.bonusFrame + framesOf(micro.tempBonusTime))
			ms.bonus = 1.0f;
		const Real bonus = ms.state == RETREAT ? micro.retreatBonus : ms.state == GATHER ? micro.gatherBonus : 0.0f;
		if (bonus > ms.bonus)
		{
			ms.bonus = bonus;
			ms.bonusFrame = now;
		}
		const Coord3D &at = *m->getPosition();
		const Real sight = m->getVisionRange() * micro.searchMultiplier * ms.bonus;
		Bool sees = FALSE;
		const BodyModuleInterface *body = m->getBodyModule();
		const UnsignedInt *hitAt = body ? body->getLastDamageTimestamp() : nullptr;
		if (hitAt != nullptr && *hitAt != 0 && *hitAt != 0xffffffff && *hitAt + 5 * LOGICFRAMES_PER_SECOND >= now && body->getLastDamageInfo() != nullptr)
			if (Object *by = TheGameLogic->findObjectByID(body->getLastDamageInfo()->in.m_sourceID))
				if (!by->isEffectivelyDead() && by->getTeam() != nullptr && by->getTeam()->getRelationship(m_player->getDefaultTeam()) == ENEMIES && dealsWith(ms, by) && canGoFor(m, by))
					addTo(look.hostiles, by);
		for (const Seen *s : m_foes)
		{
			Object *o = s->obj;
			const Real reach = sight + o->getGeometryInfo().getBoundingCircleRadius();
			if (o->isEffectivelyDead() || o->isOffMap() || flat2(*o->getPosition(), at) > reach * reach || RA3Visibility::hiddenInScan(o, look.members.front()))
				continue;
			if (hasKind(o, wall[0]) || hasKind(o, wall[1]) || hasKind(o, wall[2]))
			{
				ms.wallsSeen = TRUE;
				continue;
			}
			if (!dealsWith(ms, o) || !canGoFor(m, o))
				continue;
			sees = TRUE;
			const Bool passive = hasKind(o, harvester) || hasKind(o, engineer) || (hasKind(o, structure) && !hasKind(o, garrison) && !hasKind(o, defense));
			addTo(passive ? look.passives : look.hostiles, o);
		}
		if (!ms.tacticalInRange && (op.slot >= 0 || op.target != INVALID_ID))
		{
			if (atObject ? tactical != nullptr && flat2(at, *tactical->getPosition()) < sight * sight : space2(at, op.at) < sight * sight)
			{
				ms.tacticalInRange = TRUE;
				if (tactical != nullptr && micro.engageTactical && canDealWith(look.members, tactical))
				{
					sees = TRUE;
					ms.target = tactical->getID();
				}
			}
		}
		if (sees || space2(at, look.middle) < square(micro.armyDistance))
			ms.army.push_back(m->getID());
	}
	ms.hostiles = !look.hostiles.empty();
	ms.hostileIds.clear();
	ms.hostileCenter.zero();
	ms.maxHostileRange = 0.0f;
	for (const Object *h : look.hostiles)
	{
		ms.hostileIds.push_back(h->getID());
		ms.hostileCenter.x += h->getPosition()->x;
		ms.hostileCenter.y += h->getPosition()->y;
		ms.hostileCenter.z += h->getPosition()->z;
		ms.maxHostileRange = std::max(ms.maxHostileRange, rangeOf(h));
	}
	if (!look.hostiles.empty())
	{
		const Real part = 1.0f / static_cast<Real>(look.hostiles.size());
		ms.hostileCenter.x *= part;
		ms.hostileCenter.y *= part;
		ms.hostileCenter.z *= part;
	}
	// (8CDA90) without the operation's: the nearest passive one
	if (ms.target != INVALID_ID || !micro.engagePassive)
		return;
	Real nearest = FLT_MAX;
	for (Object *o : look.passives)
		if (nearest > space2(*o->getPosition(), look.middle) && !passesOver(look, o) && canDealWith(look.members, o))
		{
			ms.target = o->getID();
			nearest = space2(*o->getPosition(), look.middle);
		}
}

/// (8A4CB0) with walls about: more than FractionBlockedToDestroyWalls of those who were free have no way to the target, and an enemy's wall in their view
void RA3AIPlayer::testWalls( MicroLook &look )
{
	TeamMicro &ms = look.team.micro;
	if (!ms.wallsSeen)
		return;
	Object *target = TheGameLogic->findObjectByID(ms.target != INVALID_ID ? ms.target : m_ops[look.op].target);
	ms.wallTest = target ? target->getID() : INVALID_ID;
	ms.wallObstacle = FALSE;
	if (target == nullptr)
		return;
	if (ms.idle.empty())
	{
		ms.wallTest = INVALID_ID;
		return;
	}
	Int blocked = 0;
	for (ObjectID id : ms.idle)
	{
		Object *m = TheGameLogic->findObjectByID(id), *by = nullptr;
		if (m != nullptr && RA3Pathfinder::get()->ra3FindChainCode(m, *m->getPosition(), *target->getPosition()) == 1 && viewBlockedByWall(m, target, &by))
			++blocked;
	}
	ms.wallObstacle = static_cast<Real>(blocked) > static_cast<Real>(ms.idle.size()) * look.micro.blockedToDestroyWalls;
}

//-------------------------------------------------------------------------------------------------
//--- who is free, and the state
//-------------------------------------------------------------------------------------------------

/// CSE_RA3_AI_ROOT_STATE_OLD=1: whether it is idle is asked instead, as before
Bool RA3AIPlayer::asksRootState()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_AI_ROOT_STATE_OLD");
	return Sage::isRedAlert3Family() && !(old != nullptr && old[0] == '1');
}

/** (8ACB40 -> 6D9AE0, E1) the number of its root's state, 0, not what the state says of itself: one without a state, one that waits in the air for its
	* landing (54) and one that holds its ground (94) are idle to the orders' chain and to the scripts, not to the computer player */
Bool RA3AIPlayer::standsIdle( const Object *unit )
{
	const AIUpdateInterface *ai = unit->getAI();
	return asksRootState() ? ai->getMachineStateID() == 0 : ai->isIdle();
}

/// (8ACB40) one of them has nothing to do: it stands, attacks (16), is garrisoned (77) or parked (1011), or has not got anywhere for MaxUnitIdleTime
Bool RA3AIPlayer::hasNothingToDo( const TeamMicro &ms, const RA3AI::MicroDef &micro, const Object *unit )
{
	static const Int parked = RA3WeaponStatuses::statusIndex("PARKED_AT_AIRFIELD");
	if (ms.errands.count(unit->getID()))
		return FALSE;
	const AIUpdateInterface *ai = unit->getAI();
	if (RA3WeaponStatuses::isOn(unit, parked) || ai == nullptr)
		return TRUE;
	const StateID state = ai->getMachineStateID();
	if (standsIdle(unit) || state == 16 || state == 77 || state == 1011)
		return TRUE;
	const auto still = ms.still.find(unit->getID());
	const Real moved2 = microStep112(CSE_LOGIC_ENV("CSE_RA3_AI_STILL_FLAT_OLD"))
		? flat2(still != ms.still.end() ? still->second.pos : *unit->getPosition(), *unit->getPosition())
		: space2(still != ms.still.end() ? still->second.pos : *unit->getPosition(), *unit->getPosition());
	return (ms.state == GATHER || ms.state == HARVEST || ms.state == IDLE) && still != ms.still.end() && still->second.stood > micro.unitIdleTime &&
		moved2 <= square(micro.unitIdleDistance);
}

/// (8B77F0) how long each has not got farther than MaxUnitIdleDistanceChange, while it gathers, harvests or has nothing to do
void RA3AIPlayer::timeStanding( MicroLook &look, Real passed )
{
	TeamMicro &ms = look.team.micro;
	const auto waits = [](Int state) { return state == GATHER || state == HARVEST || state == IDLE; };
	for (auto it = ms.still.begin(); it != ms.still.end();)
	{
		const Object *o = std::find(look.team.members.begin(), look.team.members.end(), it->first) != look.team.members.end() ?
			TheGameLogic->findObjectByID(it->first) : nullptr;
		if (o == nullptr || o->isEffectivelyDead())
		{
			it = ms.still.erase(it);
			continue;
		}
		if (flat2(*o->getPosition(), it->second.pos) > square(look.micro.unitIdleDistance))
			it->second = {*o->getPosition(), TheGameLogic->getFrame(), 0.0f};
		else if (waits(ms.prevState) && waits(ms.state))
			it->second.stood += passed;
		++it;
	}
	for (const Object *m : look.members)
		ms.still.insert({m->getID(), {*m->getPosition(), TheGameLogic->getFrame(), 0.0f}});
}

/// CSE_RA3_AI_MINER_BACK_OLD=1: a miner that is done with something else waits till it counts as idle, as before
static Bool minersGoBackAtOnce()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_AI_MINER_BACK_OLD");
	return Sage::isRedAlert3Family() && !(old != nullptr && old[0] == '1');
}

/** (8D2E80) its free members, and their longest range: none that crushes something, gets into something, deploys, uses a power, or is about anything
	* RA3AITeamMoves.cpp sent it for; a miner that is done with such a thing goes back to its ore at once. (Not yet: one its player tells what to do) */
void RA3AIPlayer::findFree( MicroLook &look )
{
	static const Int entering = RA3WeaponStatuses::statusIndex("DELAYED_ENTER_STRUCTURE");
	TeamMicro &ms = look.team.micro;
	ms.idle.clear();
	ms.maxIdleRange = 0.0f;
	for (auto it = ms.assigned.begin(); it != ms.assigned.end();)
		it = std::find(look.team.members.begin(), look.team.members.end(), it->first) == look.team.members.end() ? ms.assigned.erase(it) : std::next(it);
	for (Object *m : look.members)
	{
		const ObjectID id = m->getID();
		const auto errand = ms.errands.find(id);
		Bool over = TRUE;
		if (errand != ms.errands.end())
			switch (errand->second)
			{
				case CRUSHING:		// (8A49D0) it is run over, or he does not move
				{
					const Object *target = targetIn(ms, m);
					const RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(m);
					over = target == nullptr || target->isEffectivelyDead() || ai == nullptr || ai->getRA3Mover() == nullptr || ai->getRA3Mover()->getLoco().speed <= 0.1f;
					const auto runs = ms.assigned.find(id);
					if (over && runs != ms.assigned.end())
						runs->second.crushing = FALSE;		// (71A1E0) the others may shoot at it again
					break;
				}
				case GARRISONING:
					over = m->getContainedBy() != nullptr;
					break;
				case DEPLOYING:
				{
					const StateID state = m->getAI() ? m->getAI()->getMachineStateID() : 0;
					over = state != 28 && state != 29 && state != 108;
					break;
				}
				default:
					over = powerLetsGo(look.op, look.team, look.micro, look.members, look.hostiles, look.middle, m) && errandOver(m_player, ms, m);
					break;
			}
		if (!over || RA3WeaponStatuses::isOn(m, entering))
			continue;
		if (errand != ms.errands.end())
		{
			ms.errands.erase(id);
			if (look.micro.harvesterManager && minersGoBackAtOnce())
				sendToOre(ms, m);
		}
		ms.idle.push_back(id);
		const RA3Weapon *w = RA3Weapon::of(m->getCurrentWeapon());
		if (w != nullptr && !w->getTemplate()->isRA3ProjectileSelf())
			ms.maxIdleRange = std::max(ms.maxIdleRange,
				microStep112(CSE_LOGIC_ENV("CSE_RA3_AI_OWNER_REACH_OLD")) ? w->getReachOfOwner(m) : w->getAttackRange(m));
	}
}

/// (8A4A20) in this order
Int RA3AIPlayer::chooseState( const MicroLook &look ) const
{
	static const Int engineer = RA3GameObjectTemplate::kindOfBit("ENGINEER"), structure = RA3GameObjectTemplate::kindOfBit("STRUCTURE"),
		defense = RA3GameObjectTemplate::kindOfBit("FS_BASE_DEFENSE"), civilian = RA3GameObjectTemplate::kindOfBit("CIVILIAN_BUILDING");
	const RA3AI::MicroDef &micro = look.micro;
	const TeamMicro &ms = look.team.micro;
	if (micro.harvesterManager)
		return HARVEST;
	Object *target = ms.target != INVALID_ID ? TheGameLogic->findObjectByID(ms.target) : nullptr;
	if (target != nullptr)
	{
		// an engineer by one of its side's buildings; one that is soon destroyed, with somebody there
		if (hasKind(target, engineer) && std::any_of(m_seen.begin(), m_seen.end(), [&](const Seen &s) {
			const Real reach = micro.alphaEngineerDistance + s.obj->getGeometryInfo().getBoundingCircleRadius();
			return (s.relation == 8 || s.relation == 1) && hasKind(s.obj, structure) && !hasKind(s.obj, defense) && !hasKind(s.obj, civilian) &&
				flat2(*s.obj->getPosition(), *target->getPosition()) <= reach * reach;
		}))
			return ALPHA_STRIKE;
		const BodyModuleInterface *body = target->getBodyModule();
		const Real part = body && body->getMaxHealth() > 0.0f ? body->getHealth() / body->getMaxHealth() : 1.0f;
		std::vector<Object *> army;
		for (ObjectID id : ms.army)
			if (Object *o = TheGameLogic->findObjectByID(id))
				army.push_back(o);
		if (part <= micro.alphaHealth && part * timeToDestroy(army, std::vector<Object *>(1, target)) < micro.alphaTimeToKill &&
		    std::any_of(look.members.begin(), look.members.end(), [target](const Object *m) {		// (851670)
				const Weapon *w = m->getCurrentWeapon();
				return (w != nullptr && w->isWithinAttackRange(m, target)) || flat2(*m->getPosition(), *target->getPosition()) < 10000.0f;
			}))
			return ALPHA_STRIKE;
	}
	if (fallsBack(ms, micro, look.hostiles, look.middle, ms.powerAdvantage))
		return RETREAT;
	// (88E9D0) a hostile one has a member in reach
	const Bool attacked = std::any_of(look.hostiles.begin(), look.hostiles.end(), [&](const Object *h) { return reachesOneOf(h, look.members); });
	if (!attacked && ms.wallObstacle)
		return DEMOLISH_WALL;
	if (!attacked && target != nullptr)
		return OPEN_TARGET;
	// (8965F0) a member does something to one of them
	const Bool able = micro.engageHostile && std::any_of(look.hostiles.begin(), look.hostiles.end(), [&](Object *h) {
		return !passesOver(look, h) && std::any_of(look.members.begin(), look.members.end(), [h](Object *m) { return damageRate(m, h) > 0.0f; });
	});
	if (!able)
		return target != nullptr ? OPEN_TARGET : IDLE;
	if (micro.canSiege && !attacked && micro.siegeBuffer * ms.maxHostileRange < ms.maxIdleRange)
		return SIEGE;
	if (target != nullptr && ms.powerAdvantage > micro.cleanupAdvantage)
		return CLEANUP;
	return micro.useGather && !attacked ? GATHER : COMBAT;
}

//-------------------------------------------------------------------------------------------------
//--- the orders
//-------------------------------------------------------------------------------------------------

/// (888560) he can run over that one (75CD30: he may, and is on his way or can get there), and that takes less time than CrushPreference times shooting it
static Bool wouldCrush( Object *unit, const Object *target, Real rate, Real preference )
{
	static const Int enclosed = RA3WeaponStatuses::statusIndex("ENCLOSED"), inside = RA3WeaponStatuses::statusIndex("INSIDE_GARRISON");
	const AIUpdateInterface *ai = unit->getAI();
	if (ai == nullptr || RA3WeaponStatuses::isOn(target, enclosed) || RA3WeaponStatuses::isOn(target, inside) || !RA3Push::crushes(unit, target, TRUE))
		return FALSE;
	RA3Pathfinder *paths = RA3Pathfinder::get();
	if (!(RA3Push::stillMoving(unit) && ai->getPath() != nullptr) && paths != nullptr &&
	    !paths->ra3QuickReach("aicrush", unit, ai->getPathfindLocoProps(), unit->getPosition(), target->getPosition()))
		return FALSE;
	const RA3AI::SkAIInfo &info = RA3AI::skaiOf(unit->getTemplate());
	const Real speed = speedOf(unit) + (info.present ? info.crushSpeedBonus / LOGICFRAMES_PER_SECOND : 0.0f);
	const Real frames = speed > 0.0f ? std::floor(std::sqrt(flat2(*unit->getPosition(), *target->getPosition())) / speed) : FLT_MAX;
	const Real shooting = rate > 0.0f ? healthOf(target) / rate : FLT_MAX;
	return preference * shooting > frames / LOGICFRAMES_PER_SECOND;
}

/** (8C5850) one of them at one target: over it when that is quicker (mayCrush), into it, to pick it up, or attack it; nothing more when it is at it already.
	* SKIRMISH_AI_DONT_MULTI_TARGET: only one like that at each. TRUE in crushes: it runs over it, and is not free. FALSE: there was nothing to tell it */
Bool RA3AIPlayer::sendAt( Team &team, const RA3AI::MicroDef &micro, Object *unit, Object *target, Bool mayCrush, Bool &crushes )
{
	static const Int spared = RA3WeaponStatuses::statusIndex("SKIRMISH_AI_DO_NOT_ATTACK");
	static const Int alone = RA3GameObjectTemplate::kindOfBit("SKIRMISH_AI_DONT_MULTI_TARGET"), crate = RA3GameObjectTemplate::kindOfBit("CRATE");
	TeamMicro &ms = team.micro;
	const ObjectID id = unit->getID();
	crushes = FALSE;
	if (target == nullptr || unit->getAI() == nullptr || RA3WeaponStatuses::isOn(target, spared))
		return FALSE;
	if (hasKind(unit, alone))
		for (const auto &other : ms.assigned)
		{
			const Object *o = other.first != id && other.second.target == target->getID() ? TheGameLogic->findObjectByID(other.first) : nullptr;
			if (o != nullptr && hasKind(o, alone))
				return FALSE;
		}
	const UnsignedInt keep = framesOf(GameLogicRandomValueReal(micro.keepTargetMin, micro.keepTargetMax));
	ms.assigned[id] = {target->getID(), TheGameLogic->getFrame() + keep, FALSE};
	const Object *at = nullptr;
	if (microStep112(CSE_LOGIC_ENV("CSE_RA3_AI_SEND_AT_GIVEN_OLD")))
	{
		// (8C5850 -> 6DDC10 -> 8266D0(..., 1), E1) only an explicitly commanded target counts as already at it
		const RA3AIUpdateInterface *ra3Ai = RA3AIUpdateInterface::of(unit);
		at = (ra3Ai != nullptr && ra3Ai->ra3TargetRecord() != nullptr) ? ra3Ai->ra3TargetRecord()->given(TRUE) : unit->getAI()->getGoalObject();
	}
	else
		at = unit->getAI()->getGoalObject() ? unit->getAI()->getGoalObject() : unit->getAI()->getCurrentVictim();
	const std::vector<ObjectID> one(1, id);
	if (micro.crush && mayCrush && wouldCrush(unit, target, damageRate(unit, target), micro.crushPreference))
	{
		if (RA3AI::skaiOf(unit->getTemplate()).targetDuringCrush && canAttack(unit, target, FALSE))
		{
			if (at != target)
				RA3Orders::aiGroupAttack(one, target, m_player);
		}
		else
			RA3Orders::aiGroupMove(one, *target->getPosition(), m_player);
		ms.errands[id] = CRUSHING;
		ms.assigned[id] = {target->getID(), 0, TRUE};
		crushes = TRUE;
		return TRUE;
	}
	if (at == target)
		return FALSE;
	if (TheActionManager->canEnterObject(unit, target, CMD_FROM_PLAYER, CHECK_CAPACITY))
		RA3Orders::aiGroupEnter(one, target, m_player);
	else if (hasKind(target, crate))
		RA3Orders::aiGroupCollect(one, target, m_player);
	else if (canAttack(unit, target, FALSE))
		RA3Orders::aiGroupAttack(one, target, m_player);
	return TRUE;
}

/// (8A4DB0, 8968D0) one to be shot at: not one a living member runs over, not one it passes over
Bool RA3AIPlayer::worthShooting( const MicroLook &look, const Object *o ) const
{
	for (const auto &a : look.team.micro.assigned)
		if (a.second.crushing && a.second.target == o->getID())
			if (const Object *by = TheGameLogic->findObjectByID(a.first))
				if (!by->isEffectivelyDead())
					return FALSE;
	return !passesOver(look, o);
}

static std::vector<Object *> objectsOf( const std::vector<ObjectID> &ids )
{
	std::vector<Object *> all;
	for (ObjectID id : ids)
		if (Object *o = TheGameLogic->findObjectByID(id))
			all.push_back(o);
	return all;
}

/// (8A4E80) those are not free any more
static void notFree( std::vector<ObjectID> &idle, const std::vector<ObjectID> &busy )
{
	idle.erase(std::remove_if(idle.begin(), idle.end(), [&busy](ObjectID id) { return std::find(busy.begin(), busy.end(), id) != busy.end(); }), idle.end());
}

/// (8C5D20) ALPHA_STRIKE, OPEN_TARGET: all of them at the target
void RA3AIPlayer::allAt( MicroLook &look, Object *target, Bool mayCrush )
{
	std::vector<ObjectID> busy;
	for (Object *m : objectsOf(look.team.micro.idle))
	{
		Bool crushes;
		sendAt(look.team, look.micro, m, target, mayCrush, crushes);
		if (crushes)
			busy.push_back(m->getID());
	}
	notFree(look.team.micro.idle, busy);
}

/** (8D5D90) COMBAT: each that has kept its target long enough at the one it is best sent at: the seconds it needs to destroy it by the seconds that one needs
	* for the army; more when it is out of range (OutOfRangePenalty), less when enough secondary damage is in it already, a little by chance. The nearest to
	* the team of those alike */
void RA3AIPlayer::fight( MicroLook &look )
{
	static const Int alone = RA3GameObjectTemplate::kindOfBit("SKIRMISH_AI_DONT_MULTI_TARGET"), garrison = RA3GameObjectTemplate::kindOfBit("GARRISON"),
		immobile = RA3GameObjectTemplate::kindOfBit("IMMOBILE");
	enum { FREE, TAKEN, UNKNOWN };		// (by another one that wants its target for itself)
	struct Choice
	{
		Object *target;
		Real threat;
		Int taken;
	};
	const TeamMicro &ms = look.team.micro;
	const RA3AI::MicroDef &micro = look.micro;
	const UnsignedInt now = TheGameLogic->getFrame();
	const std::vector<Object *> army = objectsOf(ms.army);
	std::vector<Choice> all;
	for (Object *h : look.hostiles)
		if (worthShooting(look, h))
			all.push_back({h, timeToDestroy(std::vector<Object *>(1, h), army), UNKNOWN});
	if (all.empty())
		return;
	std::vector<ObjectID> busy;
	for (Object *m : objectsOf(ms.idle))
	{
		const auto kept = ms.assigned.find(m->getID());
		const Object *keeps = kept != ms.assigned.end() ? TheGameLogic->findObjectByID(kept->second.target) : nullptr;
		if (keeps != nullptr && !keeps->isEffectivelyDead() && now < kept->second.until)
			continue;
		const RA3AI::SkAIInfo &info = RA3AI::skaiOf(m->getTemplate());
		const Object *has = targetIn(ms, m);
		const Real range = rangeOf(m);
		Choice *best = nullptr;
		Real least = FLT_MAX, nearest = FLT_MAX;
		for (Choice &c : all)
		{
			if (hasKind(m, garrison) && m->getContain() != nullptr)
			{
				const ContainedItemsList *inside = m->getContain()->getContainedItemsList();
				if (inside == nullptr || std::none_of(inside->begin(), inside->end(), [&c](const Object *o) { return canAttack(o, c.target, TRUE); }))
					continue;
			}
			else if (hasKind(m, immobile))
			{
				if (!canAttack(m, c.target, TRUE))
					continue;
			}
			else if (hasKind(m, alone) && has != c.target)
			{
				if (c.taken == UNKNOWN)
					c.taken = std::any_of(ms.assigned.begin(), ms.assigned.end(), [&](const std::pair<const ObjectID, TeamMicro::Assigned> &a) {
						const Object *o = a.second.target == c.target->getID() && a.first != m->getID() ? TheGameLogic->findObjectByID(a.first) : nullptr;
						return o != nullptr && hasKind(o, alone);
					}) ? TAKEN : FREE;
				if (c.taken == TAKEN)
					continue;
			}
			Real score = timeToDestroy(std::vector<Object *>(1, m), std::vector<Object *>(1, c.target)) * c.threat;
			if (info.present && m->getCurrentWeapon() != nullptr && space2(*m->getPosition(), *c.target->getPosition()) > range * range)
				score *= info.outOfRangePenalty;
			if (info.doesSecondaryDamage && secondaryPart(c.target) > micro.maxSecondaryDamageFraction)
				score *= secondaryPart(c.target);
			if (micro.randomScore > 0.0f)
				score *= GameLogicRandomValueReal(1.0f / (micro.randomScore + 1.0f), micro.randomScore + 1.0f);
			const Real away = flat2(*c.target->getPosition(), look.middle);
			if (best != nullptr && least <= score && (score != least || nearest <= away))
				continue;
			best = &c;
			least = score;
			nearest = away;
		}
		if (best == nullptr)
			continue;
		Bool crushes;
		const Bool sent = sendAt(look.team, look.micro, m, best->target, TRUE, crushes);
		if (crushes)
			busy.push_back(m->getID());
		if (sent && hasKind(m, alone))
			best->taken = TAKEN;
	}
	notFree(look.team.micro.idle, busy);
}

/** (8CDF20) CLEANUP: at each hostile one as many as it takes to destroy it before it destroys them (896470), those first that do the most to it, and those that
	* have locked on to it already; the others at the target. (When one has not enough nobody more is sent this time) */
void RA3AIPlayer::cleanUp( MicroLook &look )
{
	const std::vector<Object *> idle = objectsOf(look.team.micro.idle);
	std::vector<Object *> sent;
	std::vector<ObjectID> busy;
	const auto isSent = [&sent](const Object *o) { return std::find(sent.begin(), sent.end(), o) != sent.end(); };
	for (Object *h : look.hostiles)
	{
		if (!worthShooting(look, h))
			continue;
		std::vector<Object *> group;
		for (Object *m : idle)
			if (m->getAI() != nullptr && m->getAI()->getCurrentVictim() == h && lockedOn(m))
			{
				group.push_back(m);
				sent.push_back(m);
			}
		const std::vector<Object *> it(1, h);
		while (timeToDestroy(it, group) <= timeToDestroy(group, it))
		{
			Object *best = nullptr;
			Real most = 0.0f;
			for (Object *m : idle)
			{
				if (isSent(m) || lockedOn(m))
					continue;
				Real rate = damageRate(m, h);
				if (RA3AI::skaiOf(m->getTemplate()).doesSecondaryDamage && secondaryPart(h) > look.micro.maxSecondaryDamageFraction)
					rate /= secondaryPart(h);
				if (rate <= most || !canAttack(m, h, FALSE))
					continue;
				best = m;
				most = rate;
			}
			if (best == nullptr)
				return;
			Bool crushes;
			sendAt(look.team, look.micro, best, h, TRUE, crushes);
			if (crushes)
				busy.push_back(best->getID());
			sent.push_back(best);
			group.push_back(best);
		}
	}
	Object *target = TheGameLogic->findObjectByID(look.team.micro.target);
	for (Object *m : idle)
	{
		Bool crushes = FALSE;
		if (!isSent(m) && !lockedOn(m))
			sendAt(look.team, look.micro, m, target, TRUE, crushes);
		if (crushes)
			busy.push_back(m->getID());
	}
	notFree(look.team.micro.idle, busy);
}

/// (8CE480) SIEGE: those with a range of more than SiegeWeaponBuffer times any of theirs at the hostile one nearest to the team
void RA3AIPlayer::besiege( MicroLook &look )
{
	const TeamMicro &ms = look.team.micro;
	Object *target = nullptr;
	Real nearest = FLT_MAX;
	for (Object *h : look.hostiles)
		if (nearest > flat2(*h->getPosition(), look.middle))
		{
			target = h;
			nearest = flat2(*h->getPosition(), look.middle);
		}
	for (Object *m : objectsOf(ms.idle))
	{
		Bool crushes;
		if (!lockedOn(m) && m->getCurrentWeapon() != nullptr && rangeOf(m) > look.micro.siegeBuffer * ms.maxHostileRange)
			sendAt(look.team, look.micro, m, target, FALSE, crushes);
	}
}

/** (8ACCD0) GATHER: coming into it, in formation a fifth of the way to the hostile ones; once they all have nothing to do, or MaxTeamIdleTime went by, there,
	* attacking. (Only for the latter with all of them there the original selects them first: otherwise those move that were selected last, whoever they are) */
void RA3AIPlayer::gather( MicroLook &look )
{
	TeamMicro &ms = look.team.micro;
	if (ms.idle.empty())
		return;
	Coord3D to = ms.hostileCenter;
	Bool attack = TRUE;
	std::vector<ObjectID> who;
	if (ms.prevState != GATHER)
	{
		to.x = look.middle.x + (to.x - look.middle.x) * 0.2f;
		to.y = look.middle.y + (to.y - look.middle.y) * 0.2f;
		to.z = look.middle.z + (to.z - look.middle.z) * 0.2f;
		attack = FALSE;
	}
	else if (TheGameLogic->getFrame() <= ms.stateSince + framesOf(look.micro.maxTeamIdleTime))
	{
		for (Object *m : objectsOf(ms.idle))
		{
			if (!hasNothingToDo(ms, look.micro, m))
			{
				if (!who.empty())
					RA3Orders::aiSelected(who, m_player);
				return;
			}
			who.push_back(m->getID());
		}
	}
	const Real facing = DETMATH_atan2f(ms.hostileCenter.y - look.middle.y, ms.hostileCenter.x - look.middle.x);
	RA3Orders::aiGroupForm(who, to, facing, m_player, attack);
	ms.assigned.clear();
}

/// (8D33B0) DEMOLISH_WALL: all at the first enemy's wall in the view of one of them
void RA3AIPlayer::breakWall( MicroLook &look )
{
	Object *target = TheGameLogic->findObjectByID(look.team.micro.wallTest), *wall = nullptr;
	if (target == nullptr)
		return;
	const std::vector<Object *> idle = objectsOf(look.team.micro.idle);
	for (Object *m : idle)
		if (viewBlockedByWall(m, target, &wall))
			break;
	for (Object *m : idle)
	{
		Bool crushes;
		if (wall != nullptr)
			sendAt(look.team, look.micro, m, wall, FALSE, crushes);
	}
}

/** (88EA90, 888AE0, 8889F0, 882870, E1) IDLE, CanCollectCratesWhenIdle: the first free member that goes on the ground and has a neutral crate in its vision,
	* the nearest by its edge, which lies on the ground, not in the shallows, and can be got to: all the free ones that go on the ground fetch that one. Not in
	* a mission, nor in a game set up without crates */
void RA3AIPlayer::fetchCrate( MicroLook &look )
{
	static const Int crate = RA3GameObjectTemplate::kindOfBit("CRATE");
	RA3Pathfinder *paths = RA3Pathfinder::get();
	if (!look.micro.canCollectCratesWhenIdle || paths == nullptr || TheGameLogic->isInSinglePlayerGame() ||
	    (TheGameInfo != nullptr && !TheGameInfo->hasRandomCrates()))
		return;
	std::vector<Object *> walkers;
	std::vector<ObjectID> ids;
	for (Object *m : objectsOf(look.team.micro.idle))
	{
		const RA3AIUpdateInterface *ai = !m->isEffectivelyDead() ? RA3AIUpdateInterface::of(m) : nullptr;
		const RA3Locomotor *loco = ai != nullptr ? ai->getRA3CurLocomotor() : nullptr;		// (AI+540; 6DDB00)
		if (loco == nullptr || (loco->getLegalSurfaces() & LOCOMOTORSURFACE_GROUND) == 0)
			continue;
		walkers.push_back(m);
		ids.push_back(m->getID());
	}
	for (const Object *m : walkers)
	{
		Object *found = nullptr;
		Real nearest = m->getVisionRange();
		for (const Seen &s : m_seen)
		{
			if (s.relation != 4 || !hasKind(s.obj, crate) || s.obj->isEffectivelyDead() || s.obj->isOffMap())
				continue;
			const Real away = std::sqrt(flat2(*m->getPosition(), *s.obj->getPosition())) - s.obj->getGeometryInfo().getBoundingCircleRadius();
			if (away > nearest || (found != nullptr && away == nearest))
				continue;
			found = s.obj;
			nearest = away;
		}
		if (found == nullptr || TheTerrainLogic->getLayerForDestination(found->getPosition()) != LAYER_GROUND ||
		    paths->ra3TypeAt(1, *found->getPosition()) == RA3PathGrid::RA3_TYPE_SHALLOW ||
		    !paths->ra3QuickReach("aicrate", m, m->getAI()->getPathfindLocoProps(), m->getPosition(), found->getPosition()))
			continue;
		RA3Orders::aiGroupCollect(ids, found, m_player);
		return;
	}
}

//-------------------------------------------------------------------------------------------------
/** (8D98D0, 8CDA90) a frame's time; at UpdateTime all of it. Where its middle has been for how long (+0x288): since it got farther than
	* MaxTeamIdleDistanceChange, was in a fight or had somebody repaired */
void RA3AIPlayer::thinkTeam( size_t i, Team &team )
{
	const RA3AI::TacticDef &tactic = tacticOf(m_ops[i]);
	const RA3AI::MicroDef *micro = team.def >= 0 && team.def < static_cast<Int>(tactic.teams.size()) ? tactic.teams[team.def].micro : nullptr;
	if (micro == nullptr || !team.active || !team.fights)
		return;
	MicroLook look = {i, team, *micro};
	look.members = livingOf(team);
	TeamMicro &ms = team.micro;
	if (look.members.empty())
		return;
	ms.acc += 1.0f / LOGICFRAMES_PER_SECOND;
	if (micro->updateTime > ms.acc)
		return;
	const Real passed = ms.acc;
	ms.acc = 0.0f;
	for (const Object *m : look.members)
	{
		look.middle.x += m->getPosition()->x / static_cast<Real>(look.members.size());
		look.middle.y += m->getPosition()->y / static_cast<Real>(look.members.size());
		look.middle.z += m->getPosition()->z / static_cast<Real>(look.members.size());
	}
	const Bool repairs = std::any_of(ms.errands.begin(), ms.errands.end(), [](const std::pair<const ObjectID, Int> &e) { return e.second == REPAIRING; });
	if (ms.stateSince == 0 || ms.state == COMBAT || ms.state == CLEANUP || ms.state == OPEN_TARGET || ms.state == ALPHA_STRIKE || repairs ||
	    space2(ms.stoodAt, look.middle) > square(micro->maxTeamIdleDistanceChange))
	{
		ms.stoodAt = look.middle;
		ms.stateSince = TheGameLogic->getFrame();
	}
	lookRound(look);
	testWalls(look);
	weighTeam(m_ops[i], ms, *micro, look.members, look.hostiles);
	findFree(look);
	ms.prevState = ms.state;
	ms.state = chooseState(look);
	ms.seenStates |= 1u << ms.state;
	timeStanding(look, passed);

	const std::set<ObjectID> &defenses = playerObjectSet(m_player->getPlayerIndex(), SET_BASE_DEFENSES);
	const Bool shelters = ms.state == COMBAT || ms.state == SIEGE || ms.state == GATHER;
	if (ms.state == IDLE)
		for (auto &a : ms.assigned)
			a.second.crushing = FALSE;
	if (ms.state != ALPHA_STRIKE)
		dodgeThreats(ms, *micro);
	if (micro->useSpecialPowers)
		tryPowers(i, team, *micro, look.members, look.hostiles, look.middle);
	if (ms.state == RETREAT)
		fallBack(team, *micro, look.middle);
	if (ms.state == COMBAT || ms.state == CLEANUP)
		clearGarrisons(team, *micro, look.hostiles);
	if (micro->enterBaseDefenses && (shelters || (ms.state == IDLE && micro->enterBaseDefensesWhenIdle)))
		enterBuildings(team, *micro, defenses);
	if (micro->enterGarrisons && shelters)
		enterBuildings(team, *micro, globalObjectSet(SET_GARRISONS));
	if (ms.state != ALPHA_STRIKE)
		sendInjured(ms, *micro);
	switch (ms.state)
	{
		case ALPHA_STRIKE:
		case OPEN_TARGET:
			allAt(look, TheGameLogic->findObjectByID(ms.target), TRUE);
			break;
		case COMBAT:
			fight(look);
			break;
		case CLEANUP:
			cleanUp(look);
			break;
		case SIEGE:
			besiege(look);
			break;
		case GATHER:
			gather(look);
			break;
		case HARVEST:
			minersWork(team, *micro, look.hostiles);
			break;
		case DEMOLISH_WALL:
			breakWall(look);
			break;
		case IDLE:
			fetchCrate(look);
			break;
		default:
			break;
	}
	if (micro->reverseMove && (ms.state == COMBAT || ms.state == SIEGE))
		keepDistance(ms);
}
