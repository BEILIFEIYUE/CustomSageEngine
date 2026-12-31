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
// RA3AIMicro.cpp -- the skirmish computer's teams while they are out: what they ask of the fight in common.
//   How a team thinks and what it tells its members: RA3AITeamMicro.cpp; out of the way, back, the hurt, garrisons: RA3AITeamMoves.cpp; abilities:
//   RA3AIToggles.cpp, RA3AIAbilityUses.cpp.
// RA3AIMicroOld.inl: how it was before, for the switches (CSE_RA3_AI_TEAM_MICRO_OLD, ..._TEAM_MOVES_OLD, ..._TOGGLES_OLD, ..._ABILITY_USES_OLD,
// ..._MINERS_OLD, ..._MICRO_*_OLD).
// CSE_DIAG_HARVEST=n prints each of its miners that stood idle for n frames (1: 300).
// ---------------------------------------------------------------------------

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/SageGame.h"

#include "Common/LogicSwitch.h"
#include "Common/SageSettings/SageAIDataSettings.h"
#include "GameLogic/Module/RA3ActiveBody.h"
#include "GameLogic/RA3ArmorTemplateSet.h"

#include <unordered_map>

#include "RA3AIMicroOld.inl"

namespace
{

/// (86EDC0, seconds) as good as never
const Real NOT_IN_TIME = 10000.0f;

/// (prints only) its miners that have nothing to do
void reportIdleMiners( const std::vector<Object *> &units, const char *player )
{
	static const char *const asked = getenv("CSE_DIAG_HARVEST");
	if (asked == nullptr)
		return;
	static const UnsignedInt spell = atoi(asked) > 1 ? static_cast<UnsignedInt>(atoi(asked)) : 300;
	static std::map<ObjectID, UnsignedInt> s_idleSince;
	const UnsignedInt now = TheGameLogic->getFrame();
	for (const Object *unit : units)
	{
		const AIUpdateInterface *ai = unit->getAI();
		if (ai == nullptr || ai->getSupplyTruckAIInterface() == nullptr)
			continue;
		if (unit->isEffectivelyDead() || unit->getContainedBy() != nullptr || RA3AI::usingPower(unit) || !ai->isIdle())
		{
			s_idleSince.erase(unit->getID());
			continue;
		}
		const UnsignedInt since = s_idleSince.insert({unit->getID(), now}).first->second;
		if (now - since == spell)
			fprintf(stderr, "[harvest] f%u %s: %u %s idle %u frames\n", now, player, static_cast<UnsignedInt>(unit->getID()),
				unit->getTemplate()->getName().str(), spell);
	}
}

} // namespace

//-------------------------------------------------------------------------------------------------
/// (852FD0) each of its teams, one after the other
void RA3AIPlayer::updateMicro()
{
	if (!teamMicroAsOriginal())
	{
		updateMicroOld();
		return;
	}
	for (size_t i = 0; i < m_ops.size(); ++i)
		for (Team &team : m_ops[i].teams)
			thinkTeam(i, team);
	if (m_seenFrame == TheGameLogic->getFrame())
		reportIdleMiners(m_mine, TheNameKeyGenerator->keyToName(m_player->getPlayerNameKey()).str());
}

//-------------------------------------------------------------------------------------------------
//--- how fast they destroy something
//-------------------------------------------------------------------------------------------------

/// (86F030) the seconds the units take to destroy the targets one after the other, as they are now; none that they ever do: no end
Real RA3AIPlayer::timeToDestroy( const std::vector<Object *> &units, const std::vector<Object *> &targets )
{
	Real sum = 0.0f;
	Bool ever = targets.empty();
	for (Object *target : targets)
	{
		if (target == nullptr || target->isEffectivelyDead())
		{
			ever = TRUE;
			continue;
		}
		Real rate = 0.0f;
		for (Object *unit : units)
			rate += damageRate(unit, target);
		const Real seconds = rate > 0.0f ? std::min(healthNow(target) / rate, NOT_IN_TIME) : NOT_IN_TIME;
		sum += seconds;
		ever = ever || seconds < NOT_IN_TIME;
	}
	return ever ? sum : FLT_MAX;
}

namespace
{
/// (86DD80's record: CB1E84) how one shoots, when that was asked last and since when it is so
struct ShootsAs
{
	UnsignedInt asked, since;
	Bool may;
	Real damage, faster;
	std::vector<const WeaponTemplate *> weapons;
	std::unordered_map<ObjectID, Real> rates;		///< (CB1EE4) to each target
};
/// (86C4F0's record: CB1EA4) how one is hit
struct HitAs
{
	UnsignedInt asked, since;
	Bool attackable;
	Real armor;
	const RA3ArmorTemplate *wears;
	Int classes;
};
std::unordered_map<ObjectID, ShootsAs> g_shoots;
std::unordered_map<ObjectID, HitAs> g_hit;

UnsignedInt metricsHold()
{
	return static_cast<UnsignedInt>(SageAIDataSettings::get().m_timeToKeepMetrics * LOGICFRAMES_PER_SECOND);
}

Real poolFactor( const Object *o, Int attribute )
{
	const SageAttributeModifierPool *pool = SageAttributeModifierPool::of(o);
	return pool != nullptr ? pool->multiplier(attribute) : 1.0f;
}

/// (86DD80, E1) once a frame: it does not shoot as it did, or the time is over. s.weapons: those whose statuses allow them (6FEB30)
Bool shootsOtherwise( const Object *unit, ShootsAs &s, Bool isNew )
{
	const UnsignedInt now = TheGameLogic->getFrame();
	if (!isNew && s.asked == now)
		return FALSE;
	s.asked = now;
	Bool other = isNew;
	const auto note = [&other]( auto &was, const auto &is ) { if (!(was == is)) { was = is; other = TRUE; } };
	note(s.may, unit->isAbleToAttack());
	note(s.faster, poolFactor(unit, SageAttributeModifierPool::RATE_OF_FIRE));
	note(s.damage, poolFactor(unit, SageAttributeModifierPool::DAMAGE_MULT));
	std::vector<const WeaponTemplate *> weapons;
	for (Int slot = 0; slot < unit->getWeaponSlotCount(); ++slot)
	{
		const Weapon *weapon = unit->getWeaponInWeaponSlot(static_cast<WeaponSlotType>(slot));
		if (weapon == nullptr || !RA3WeaponTemplate::of(weapon->getTemplate()).ra3FiringStatusAllows(unit))
			continue;
		weapons.push_back(weapon->getTemplate());
		other = other || RA3ConquerMetrics::locksOnLong(weapon->getTemplate());		// (its rate goes by the target's health: never kept)
	}
	// (one that was not there, or another number of them)
	if (weapons.size() != s.weapons.size() || std::any_of(weapons.begin(), weapons.end(), [&s]( const WeaponTemplate *w ) {
			return std::find(s.weapons.begin(), s.weapons.end(), w) == s.weapons.end(); }))
	{
		s.weapons = weapons;
		other = TRUE;
	}
	if (!other && now <= s.since + metricsHold())
		return FALSE;
	s.since = now;
	return TRUE;
}

/// (86C4F0, E1) once a frame: it is not hit as it was, or the time is over
Bool hitOtherwise( const Object *target, HitAs &h, Bool isNew )
{
	static const Int unattackable = RA3WeaponStatuses::statusIndex("UNATTACKABLE");
	const UnsignedInt now = TheGameLogic->getFrame();
	if (!isNew && h.asked == now)
		return FALSE;
	h.asked = now;
	Bool other = isNew;
	const auto note = [&other]( auto &was, const auto &is ) { if (!(was == is)) { was = is; other = TRUE; } };
	note(h.armor, poolFactor(target, SageAttributeModifierPool::ARMOR));
	note(h.attackable, static_cast<Bool>(!RA3WeaponStatuses::isOn(target, unattackable)));
	const RA3ActiveBody *body = RA3ActiveBody::ra3Of(target);
	note(h.wears, body != nullptr ? body->getRA3ArmorNow() : nullptr);
	note(h.classes, RA3WeaponSet::victimAntiMask(target, TRUE));
	if (!other && now <= h.since + metricsHold())
		return FALSE;
	h.since = now;
	return TRUE;
}

/// those that are no more (the original looks once a frame; nobody asks for them again)
void dropGoneRates()
{
	static UnsignedInt s_looked = 0;
	const UnsignedInt now = TheGameLogic->getFrame();
	if (now >= s_looked && now - s_looked < 15)
		return;
	s_looked = now;
	for (auto it = g_shoots.begin(); it != g_shoots.end();)
		it = TheGameLogic->findObjectByID(it->first) == nullptr ? g_shoots.erase(it) : std::next(it);
	for (auto it = g_hit.begin(); it != g_hit.end();)
		it = TheGameLogic->findObjectByID(it->first) == nullptr ? g_hit.erase(it) : std::next(it);
}

} // namespace

void RA3AIPlayer::forgetRates()
{
	g_shoots.clear();
	g_hit.clear();
}

/// (86E880, E1) kept for each two until one of them is another (shootsOtherwise, hitOtherwise). CSE_RA3_AI_RATE_KEPT_OLD=1: reckoned each time
Real RA3AIPlayer::damageRate( Object *unit, Object *target )
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_AI_RATE_KEPT_OLD");
	if (unit == nullptr || target == nullptr || target->isEffectivelyDead() || !Sage::isRedAlert3Family() || (old != nullptr && old[0] == '1') ||
		!microDpsNew() || !microTargetNew())
		return damageRateNow(unit, target);
	dropGoneRates();
	const ObjectID his = unit->getID(), its = target->getID();
	{
		const auto shoots = g_shoots.try_emplace(his);
		if (shootsOtherwise(unit, shoots.first->second, shoots.second))
			shoots.first->second.rates.clear();
		const auto hit = g_hit.try_emplace(its);
		if (hitOtherwise(target, hit.first->second, hit.second))
			for (auto &one : g_shoots)
				one.second.rates.erase(its);
		const auto kept = shoots.first->second.rates.find(its);
		if (kept != shoots.first->second.rates.end())
			return kept->second;
	}
	const Real rate = damageRateNow(unit, target);		// (a garrison asks for those in it: the tables may have grown)
	g_shoots[his].rates[its] = rate;
	return rate;
}

/** (86E5F0) the damage a second it does to that one: a garrison's is that of those in it; else, when it can attack it at all, what its data say
	* (ConquerMetricsOverrideDPS), or that of all its weapons together */
Real RA3AIPlayer::damageRateNow( Object *unit, Object *target )
{
	if (!microDpsNew() || !microTargetNew())
		return MicroDps().dps(unit, target);
	static const Int garrison = RA3GameObjectTemplate::kindOfBit("GARRISON");
	if (unit == nullptr || target == nullptr || target->isEffectivelyDead() || !unit->isAbleToAttack())
		return 0.0f;
	Real rate = 0.0f;
	if (unit->getContain() != nullptr && RA3GameObjectTemplate::of(unit->getTemplate()).hasKindOfBit(garrison))
	{
		if (const ContainedItemsList *inside = unit->getContain()->getContainedItemsList())
			for (Object *man : *inside)
				rate += damageRate(man, target);
		return rate;
	}
	// (7AE610 with 20h) one that is IMMOBILE wherever that one is, seen or not
	const char *reachOld = CSE_LOGIC_ENV("CSE_RA3_AI_IMMOBILE_RATE_OLD");
	const Bool anywhere = Sage::isRedAlert3Family() && unit->isKindOf(KINDOF_IMMOBILE) && !(reachOld != nullptr && reachOld[0] == '1');
	const CanAttackResult can = unit->getAbleToAttackSpecificObject(anywhere ? ATTACK_TUNNEL_NETWORK_GUARD : ATTACK_NEW_TARGET, target, CMD_FROM_PLAYER);
	if (can != ATTACKRESULT_POSSIBLE && can != ATTACKRESULT_POSSIBLE_AFTER_MOVING)
		return 0.0f;
	if (RA3AI::skaiOf(unit->getTemplate()).hasOverrideDps)
		return RA3ConquerMetrics::dps(unit->getTemplate(), target->getTemplate());
	for (Int slot = 0; slot < unit->getWeaponSlotCount(); ++slot)
		rate += weaponRate(unit, RA3Weapon::of(unit->getWeaponInWeaponSlot(static_cast<WeaponSlotType>(slot))), target);
	return rate;
}

/// (86E410) one weapon's: a shot's damage by its shots a second; with one that takes long to lock on the time till the first shot counts
Real RA3AIPlayer::weaponRate( const Object *unit, const RA3Weapon *weapon, const Object *target )
{
	if (unit == nullptr || weapon == nullptr || target == nullptr || target->isEffectivelyDead())
		return 0.0f;
	const SageAttributeModifierPool *pool = SageAttributeModifierPool::of(unit);
	const Real faster = pool ? pool->multiplier(SageAttributeModifierPool::RATE_OF_FIRE) : 1.0f, health = healthNow(target);
	const Real rate = weapon->ra3ShotAt(unit, target) * RA3ConquerMetrics::shotsPerSecond(weapon->getTemplate()) * (faster > 0.0f ? faster : 1.0f);
	if (rate <= 0.0f || health <= 0.0f || !RA3ConquerMetrics::locksOnLong(weapon->getTemplate()))
		return rate;
	return health / (firstShotWait(unit, weapon, target) + health / rate);
}

//-------------------------------------------------------------------------------------------------
//--- orders
//-------------------------------------------------------------------------------------------------

/// (8C5850) one at a target (flag 1: not over it); 2: it runs over it
Int RA3AIPlayer::microOrder( Team &team, const RA3AI::MicroDef &micro, Object *unit, Object *target, Int flag )
{
	if (!teamMicroAsOriginal())
		return microOrderOld(team, micro, unit, target, flag);
	Bool crushes;
	const Bool sent = sendAt(team, micro, unit, target, flag != 1, crushes);
	return crushes ? 2 : sent ? 1 : 0;
}

/** (8970C0) a power goes as its TargetType says: at a place (511), at one with an angle (512: any, by chance), at an object (513, NumTargets 1), at the place
	* or else the object, or by itself (510). FALSE: what it needs is missing, nothing went */
Bool RA3AIPlayer::sendPower( Object *unit, const RA3AI::AbilityDef &use, const PowerAim &aim )
{
	enum { LOCATION, LOCATION_AND_ANGLE, OBJECT, OBJECT_OR_LOCATION };
	if (!aoeSpotNew())
		return sendPowerOld(unit, use, aim);
	RA3SpecialPowerModule *module = RA3ObjectExtension::specialPowerModule(unit, use.power);
	if (module == nullptr)
		return FALSE;
	const Bool takesPlace = use.targetType == LOCATION || use.targetType == LOCATION_AND_ANGLE || use.targetType == OBJECT_OR_LOCATION;
	const Bool takesObject = (use.targetType == OBJECT || use.targetType == OBJECT_OR_LOCATION) && use.numTargets == 1;
	if (takesPlace && aim.hasAt)
	{
		Coord3D at = aim.at;
		const Real angle = use.targetType == LOCATION_AND_ANGLE ? GameLogicRandomValueReal(0.0f, 2.0f * PI) : INVALID_ANGLE;
		RA3Orders::aiPlayerPowerAtLocation(unit, module, &at, angle, 0);
	}
	else if (takesObject && aim.target != nullptr)
		RA3Orders::aiPlayerPowerAtObject(unit, module, aim.target, 0);
	else if (use.targetType < LOCATION || use.targetType > OBJECT_OR_LOCATION)
		RA3Orders::aiPlayerPower(unit, module, 0);
	else
		return FALSE;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
//--- what others ask
//-------------------------------------------------------------------------------------------------

/// (8963A0) something stands in its view of the target, and it is an enemy's wall. blocker: what it is, in any case
Bool RA3AIPlayer::viewBlockedByWall( Object *unit, Object *target, Object **blocker ) const
{
	static const Int wall = RA3GameObjectTemplate::kindOfBit("WALL_PIECE");
	ObjectID id = INVALID_ID;
	if (!RA3AI::attackViewBlocked(unit, *unit->getPosition(), target, *target->getPosition(), &id) || id == INVALID_ID)
		return FALSE;
	*blocker = TheGameLogic->findObjectByID(id);
	return *blocker != nullptr && RA3GameObjectTemplate::of((*blocker)->getTemplate()).hasKindOfBit(wall) && (*blocker)->getTeam() != nullptr &&
		m_player->getRelationship((*blocker)->getTeam()) == ENEMIES;
}

/// its team's state (-1: it is in none), for the scenarios
Int RA3AIPlayer::teamStateOf( ObjectID id, UnsignedInt *seen ) const
{
	for (const Operation &op : m_ops)
		for (const Team &team : op.teams)
			if (std::find(team.members.begin(), team.members.end(), id) != team.members.end())
			{
				if (seen != nullptr)
					*seen = team.micro.seenStates;
				return team.micro.state;
			}
	return -1;
}

const char *RA3AI::teamMicroStateOf( const Object *unit, UnsignedInt *seen )
{
	if (seen != nullptr)
		*seen = 0;
	if (unit != nullptr)
		for (RA3AIPlayer *player : RA3AIPlayer::livePlayers())
			if (player->teamStateOf(unit->getID(), seen) >= 0)
				return microStateName(player->teamStateOf(unit->getID(), seen));
	return "";
}

const char *RA3AI::microStateNameOf( Int state )
{
	return microStateName(state);
}
