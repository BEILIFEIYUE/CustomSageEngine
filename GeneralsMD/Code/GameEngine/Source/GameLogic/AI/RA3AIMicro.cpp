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

// RA3AIMicro.cpp -- OpenCNC (R8.6): Red Alert 3's skirmish AI, its micromanagers (AIMicroManagerData): how a team's
// units are handled while it fights. Every second, for each operation's team (our own rules, from the data's
// parameters):
//   - Retreat: an attack whose team is weaker than RetreatPowerAdvantage against the enemies round it (its units and
//     theirs within RETREAT_RADIUS: their worth), farther than RetreatMinDistanceFromBase from home, goes home. Home again it
//     ends if DisbandAfterRetreatTeamSize or fewer are left, else it gets together again (as a new one: MinUnits,
//     MinPowerAdvantage). FearlessMicroManager (0) never retreats. A team that came by transport gets back in and goes
//     home by transport (RA3AIStrategy.cpp: retreatLift).
//   - PullbackInjured: a unit hurt below PullbackInjuredHealthPct leaves the team and goes home; such a team takes no
//     unit hurt below twice that.
//   - The abilities (UseSpecialPowers): those of its command set whose LogicCommand has AISpecialPowerInfo for the
//     micromanager (RA3AI::abilitiesOf):
//       AOE_ATTACK (its SpecialPowerWeapon: where the most of the enemies' worth is within its damage radius, above
//         TotalValueGreaterThan; without a target: round itself), INSTAKILL, DUMB_FIRE, ATTACHED_BOMB, DOMINATE,
//         TIME_WARP, DISCHARGE: the enemy worth most within reach (Distance, its weapon's range; TargetObjectInclude,
//         TargetObjectExclude, Location);
//       RUSH_ATTACK: an enemy near; SPEED_BOOST: on its way to a target far off; INVULNERABILITY: hit lately and hurt;
//       TOGGLE: the state its states' SkirmishAiInfo asks for: ALWAYS; ONE_PER_TARGET (on while it attacks something
//         fewer than NumOtherAttackersOnTarget others mark); WEAPON, SHORT_RANGE_WEAPON, AOE_ATTACK, HARPOON (on while
//         an enemy its StateWeapon can hit is in that weapon's range, ToggleRangeHysteresis); DEFENSE_SELF_ONLY,
//         DEFENSE_PROTECT_OTHERS, SHIELD (on while hit lately or enemies close); LEECH_HEALTH_AND_WEAPON (on above
//         LeechHealthActivatePowerAdvantage, off below ...Deactivate...); TRANSFORM (the other state when no enemy near
//         can be attacked as it is); IMMOBILIZE, LOCKDOWN (on with enemies close); STEALTH_OTHERS (on with none near).
//     UseOnlyWhenPowerAdvantageIsAbove, NeverUseWhileRetreating; a toggle switches at most every TOGGLE_FRAMES.
//   - Crush (CrushPreference): a crusher runs over the infantry within CRUSH_RANGE (times that) it can crush.
//   - EnterGarrisons: infantry with an enemy that can attack within FIGHT_RANGE get into a building within
//     EnterGarrisonableStructureDistance they may (no one's, its, its allies'); out again when no enemy is that near it
//     (at once when the team goes home or ends). ClearGarrisons: the enemies' garrisons within a unit's range and
//     CLEAR_RANGE are attacked by those that harm them.
//   - The stuck (an attack on its way): a unit that has moved less than MaxUnitIdleDistanceChange in MaxUnitIdleTime,
//     not fighting, not at the target. FractionBlockedToDestroyWalls of the team stuck: they break the enemies' walls
//     within WALL_REACH; else they are sent again.
//   - DodgeThreats (every DODGE_FRAMES): the enemies' shots that come down at a known place (a dumb projectile's flight
//     end, a missile's at a place: ProjectileUpdateInterface::projectileGetImpactPosition), DODGE_SOON to DODGE_LATE
//     from it at their speed: its teams' units within DODGE_RADIUS of it get out of the way (DodgeThreatsReactionTime
//     after the shot was first seen).
//     (R8.8) And where an enemy's player power that harms comes down (RA3AI::noticePower: RA3AIPowers.cpp): all its units
//     within its reach get out of it, held out (no orders from their operations) while it lasts.
//   The units in a transport are left to it (no orders, no abilities). What is seen (the enemies, their units that can
//   attack, its own units) is listed once a frame (RA3AIPlayer::look: m_foes, m_threats, m_friends, m_mine); a team's
//   units look at the enemies near the team only.
// ---------------------------------------------------------------------------

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine


#include "GameLogic/RA3AIPlayer.h"

#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/SpecialPower.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/AI.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/WeaponSet.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/RA3Construction.h"
#include "GameLogic/Module/RA3ToggleAbilityUpdate.h"
#include "GameLogic/Module/SpecialPowerModule.h"
#include "GameLogic/Module/UpdateModule.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include "GameLogic/RA3Orders.h"	// (S2) commands to units go through here
#include "Common/LogicSwitch.h"	// (c50) GGC_LOGIC_ENV
#include "Common/OpenCNCRules.h"	// (c50) rules 4
#include "GameLogic/AIPathfind.h"	// (S-A2) Pathfinder::ra3Rules4Game
#include "GameLogic/Module/SupplyTruckAIUpdate.h"	// (c50) the miners' forced wanting

using RA3AI::reportFrames;
using RA3AI::say;
using RA3AI::distance2;
using RA3AI::radiusOf;
using RA3AI::worthOf;

namespace
{

#define MICRO_FRAMES ((UnsignedInt)(LOGICFRAMES_PER_SECOND))		///< how often the micromanagers look
#define TOGGLE_FRAMES ((UnsignedInt)(LOGICFRAMES_PER_SECOND * 3))	///< a toggle switches at most this often
const Real RETREAT_RADIUS = 600.0f;		///< the strength round a team: its units and the enemies this near its middle
const Real HOME_RADIUS = 600.0f;		///< a retreating team is home this near its base
const Real CLOSE = 300.0f;				///< enemies this near are close
const Real ABILITY_REACH = 1500.0f;		///< the enemies a team's units look at for their abilities: this far beyond the team
const Real CRUSH_RANGE = 200.0f;		///< a crusher runs over infantry this near (times CrushPreference)
const Real FIGHT_RANGE = 400.0f;		///< infantry with an enemy this near get into a building; out with none this near it
const Real CLEAR_RANGE = 300.0f;		///< the enemies' garrisons this far beyond a unit's range are cleared
const Real WALL_REACH = 400.0f;			///< a stuck unit breaks an enemy's wall this near
#define DODGE_FRAMES ((UnsignedInt)(LOGICFRAMES_PER_SECOND / 6))	///< how often the shots are looked at
#define DODGE_HOLD ((UnsignedInt)(LOGICFRAMES_PER_SECOND * 3 / 2))	///< a unit out of the way stays so this long
const Real DODGE_RADIUS = 60.0f;		///< what a shot hits round where it comes down
const Real DODGE_SOON = 6.0f;			///< (frames) a shot this near its end is too late to get out of the way of
const Real DODGE_LATE = 90.0f;			///< (frames) one farther is not looked at yet

Bool isAttackTactic(Int kind)
{
	return kind == RA3AI::TK_SIMPLE_ATTACK || kind == RA3AI::TK_FLANK_ATTACK || kind == RA3AI::TK_DEFENSE_AVOIDANCE_ATTACK ||
	       kind == RA3AI::TK_SIMPLE_SIEGE;
}

Real healthOf(const Object *o)
{
	const BodyModuleInterface *body = o->getBodyModule();
	return body && body->getMaxHealth() > 0.0f ? body->getHealth() / body->getMaxHealth() : 1.0f;
}

/// (S-A2, SM-03; t33cE, E3: the Imperial computer's three kamikazes were all message 513, a power at an object; that the
/// original goes by the power's TargetType is inferred) an ability is used at an object when its command's Options say so,
/// or (rules 4) when its power's TargetType is OBJECT or OBJECT_OR_LOCATION: the stock commands with empty Options
/// Command_ToggleKamikazeAttackSpecialPower, _ActivatePilotSnipeSpecialPower, _ActivateEMPCruiseMissleSpecialPower,
/// _TriggerRushAttackSpecialPower, _RammingSpeed, _TriggerEmperorRushAttackSpecialPower (before: at none; the Yari flew to
/// its own feet, 266 times in ai6v6, e6y0). Only the micromanager's (the player's powers, RA3AIPowers: as they were).
/// GGC_RA3_AI_POWER_TARGETTYPE_OLD=1: the Options only, as before
Bool atObjectOf(const RA3AI::AbilityDef &a)
{
	if (a.atObject)
		return TRUE;
	if (a.targetType != 2 && a.targetType != 3)
		return FALSE;
	return Pathfinder::ra3Rules4Game() &&
	       !(GGC_LOGIC_ENV("GGC_RA3_AI_POWER_TARGETTYPE_OLD") && GGC_LOGIC_ENV("GGC_RA3_AI_POWER_TARGETTYPE_OLD")[0] == '1');
}

/// hit within that many frames
Bool hitLately(const Object *o, UnsignedInt frames)
{
	const BodyModuleInterface *body = o->getBodyModule();
	const UnsignedInt *last = body ? body->getLastDamageTimestamp() : nullptr;
	const UnsignedInt now = TheGameLogic->getFrame();
	return last && *last > 0 && now <= *last + frames;
}

/// what a weapon must be able to hit to hit it (WeaponSet.cpp's victim masks, Red Alert 3's classes; R11.2 (3): a
/// building on land or the water as well, infantry and vehicles in the air as well, unless GGC_RA3_ANTI_OLD=1)
Int victimMaskOf(const Object *o)
{
	const Bool old = WeaponSet::ra3AntiOld();
	if (o->isAirborneTarget())
	{
		Int air = o->isKindOf(KINDOF_INFANTRY) ? WEAPON_ANTI_AIRBORNE_INFANTRY : WEAPON_ANTI_AIRBORNE_VEHICLE;
		if (!old && o->isKindOf(KINDOF_INFANTRY))
			air |= WEAPON_ANTI_INFANTRY;
		if (!old && o->isKindOf(KINDOF_VEHICLE))
			air |= WEAPON_ANTI_VEHICLE;
		return air;
	}
	Int mask = WEAPON_ANTI_GROUND;
	const Coord3D *at = o->getPosition();
	const Bool water = TheTerrainLogic && TheTerrainLogic->isUnderwater(at->x, at->y);
	if (o->isKindOf(KINDOF_STRUCTURE))
	{
		mask |= WEAPON_ANTI_STRUCTURE;
		if (!old)
			mask |= water ? WEAPON_ANTI_WATER : WEAPON_ANTI_LAND;
	}
	else
		mask |= water ? WEAPON_ANTI_WATER : WEAPON_ANTI_LAND;
	if (o->isKindOf(KINDOF_INFANTRY))
		mask |= WEAPON_ANTI_INFANTRY;
	if (o->isKindOf(KINDOF_VEHICLE))
		mask |= WEAPON_ANTI_VEHICLE;
	return mask;
}

Bool onWater(const Object *o)
{
	const Coord3D *at = o->getPosition();
	return TheTerrainLogic && TheTerrainLogic->isUnderwater(at->x, at->y);
}

/// its longest weapon's range (its weapon set now)
/// one of its weapons does it harm (as the weapons choose: armor, bonuses; not the range)
Bool canHarm(const Object *o, const Object *target)
{
	for (Int s = 0; s < WEAPONSLOT_COUNT; ++s)
		if (Weapon *w = o->getWeaponInWeaponSlot(static_cast<WeaponSlotType>(s)))
			if (w->estimateWeaponDamage(o, target) > 0.0f)
				return TRUE;
	return FALSE;
}

Real rangeOf(const Object *o)
{
	Real best = 0.0f;
	for (Int s = 0; s < WEAPONSLOT_COUNT; ++s)
		if (const Weapon *w = o->getWeaponInWeaponSlot(static_cast<WeaponSlotType>(s)))
			best = std::max(best, w->getAttackRange(o));
	return best;
}

} // namespace

//-------------------------------------------------------------------------------------------------
void RA3AIPlayer::strengthAt( const Coord3D &at, Real radius, Real &mine, Real &theirs ) const
{
	mine = theirs = 0.0f;
	const Real r2 = radius * radius;
	for (const Seen *s : m_threats)
		if (distance2(*s->obj->getPosition(), at) <= r2)
			theirs += worthOf(s->obj);
	for (const Seen *s : m_friends)
		if (distance2(*s->obj->getPosition(), at) <= r2)
			mine += worthOf(s->obj);
}

//-------------------------------------------------------------------------------------------------
void RA3AIPlayer::useAbilities( Object *unit, size_t op, Real advantage, const std::vector<const Seen *> &foes )
{
	AIUpdateInterface *ai = unit->getAI();
	if (!ai || unit->isDisabled())
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	const Operation &o = m_ops[op];
	const std::vector<RA3AI::AbilityDef> &abilities = RA3AI::abilitiesOf(unit->getTemplate());
	if (abilities.empty())
		return;
	// the enemies round it (the nearest first)
	struct Near
	{
		Object *obj;
		Real d2;
	};
	std::vector<Near> enemies;
	const Real look = std::max(rangeOf(unit), 300.0f) + 200.0f;
	for (const Seen *s : foes)
		if (!s->obj->isEffectivelyDead())
		{
			const Real d2 = distance2(*s->obj->getPosition(), *unit->getPosition());
			if (d2 <= look * look)
				enemies.push_back({s->obj, d2});
		}
	std::stable_sort(enemies.begin(), enemies.end(), [](const Near &a, const Near &b) { return a.d2 < b.d2; });
	auto worthAround = [&](const Coord3D &at, Real radius)
	{
		Real sum = 0.0f;
		for (const Seen *s : foes)
			if (distance2(*s->obj->getPosition(), at) <= radius * radius)
				sum += worthOf(s->obj);
		return sum;
	};
	const char *me = TheNameKeyGenerator->keyToName(m_player->getPlayerNameKey()).str();
	for (const RA3AI::AbilityDef &a : abilities)
	{
		if (a.manager != RA3AI::PM_MICRO_MANAGER)
			continue;
		SpecialPowerModuleInterface *spm = unit->getSpecialPowerModule(a.power);
		if (!spm)
			continue;
		if ((a.powerAdvantageAbove >= 0.0f && advantage < a.powerAdvantageAbove) || (a.notWhileRetreating && o.retreating))
			continue;
		auto it = m_powerUsed.find(unit->getID());
		const UnsignedInt last = it != m_powerUsed.end() ? it->second : 0;
		if (a.use == RA3AI::PU_TOGGLE)
		{
			const Int state = RA3ToggleAbilityUpdate::stateOf(unit, a.power);
			if (state < 0 || a.states.size() < 2 || !spm->isReady() || (last && now < last + TOGGLE_FRAMES))
				continue;
			const RA3AI::ToggleStateDef &on = a.states[1];
			if (on.location != (RA3AI::LOCATION_WATER | RA3AI::LOCATION_LAND) &&
			    !(on.location & (onWater(unit) ? RA3AI::LOCATION_WATER : RA3AI::LOCATION_LAND)))
				continue;
			Int want = state;
			Object *victim = ai->getCurrentVictim();
			switch (on.hint)
			{
				case RA3AI::TH_ALWAYS:
					want = 1;
					break;
				case RA3AI::TH_ONE_PER_TARGET:
				{
					// (on while it attacks something not enough others mark)
					Int others = 0;
					if (victim)
						for (Object *m : m_mine)
							if (m != unit && m->getAI()->getCurrentVictim() == victim && RA3ToggleAbilityUpdate::stateOf(m, a.power) == 1)
								++others;
					want = victim && others < on.otherAttackers ? 1 : 0;
					break;
				}
				case RA3AI::TH_WEAPON:
				case RA3AI::TH_SHORT_RANGE_WEAPON:
				case RA3AI::TH_AOE_ATTACK:
				case RA3AI::TH_HARPOON:
				{
					// (on while an enemy that weapon can hit is in its range)
					const WeaponTemplate *w = on.weapon;
					if (!w)
						break;
					const Real range = w->getUnmodifiedAttackRange() + (state == 1 ? on.hysteresis : -on.hysteresis);
					Bool any = FALSE;
					for (const Near &n : enemies)
						if (n.d2 <= range * range && WeaponSet::antiAllows(w->getAntiMask(), w->getForbiddenAntiMask(), victimMaskOf(n.obj)))
						{
							any = on.hint != RA3AI::TH_AOE_ATTACK || on.totalValue <= 0 ||
							      worthAround(*n.obj->getPosition(), std::max(w->getPrimaryDamageRadius(WeaponBonus()), 50.0f)) > on.totalValue;
							if (any)
								break;
						}
					want = any ? 1 : 0;
					break;
				}
				case RA3AI::TH_DEFENSE_SELF_ONLY:
				case RA3AI::TH_DEFENSE_PROTECT_OTHERS:
				case RA3AI::TH_SHIELD:
				{
					const Bool close = !enemies.empty() && enemies.front().d2 <= CLOSE * CLOSE;
					want = hitLately(unit, 2 * LOGICFRAMES_PER_SECOND) || close ? 1 : 0;
					if (want && on.dontUseIfInRange && victim &&
					    distance2(*victim->getPosition(), *unit->getPosition()) <= rangeOf(unit) * rangeOf(unit))
						want = 0;
					break;
				}
				case RA3AI::TH_LEECH_HEALTH_AND_WEAPON:
					want = state == 0 ? (advantage >= on.leechOn && victim ? 1 : 0) : (advantage < on.leechOff || !victim ? 0 : 1);
					break;
				case RA3AI::TH_TRANSFORM:
				{
					// (the other form when nothing near can be attacked as it is)
					Bool enemy = FALSE, attackable = FALSE;
					for (const Near &n : enemies)
					{
						if (n.d2 > 500.0f * 500.0f)
							break;
						enemy = TRUE;
						if (unit->getAbleToAttackSpecificObject(ATTACK_NEW_TARGET, n.obj, CMD_FROM_AI) != ATTACKRESULT_NOT_POSSIBLE)
						{
							attackable = TRUE;
							break;
						}
					}
					if (enemy && !attackable)
						want = 1 - state;
					break;
				}
				case RA3AI::TH_IMMOBILIZE:
				case RA3AI::TH_LOCKDOWN:
				{
					const Bool close = !enemies.empty() && enemies.front().d2 <= CLOSE * CLOSE;
					const Bool none = enemies.empty() || enemies.front().d2 > 500.0f * 500.0f;
					want = close ? 1 : none ? 0 : state;
					break;
				}
				case RA3AI::TH_STEALTH_OTHERS:
					want = enemies.empty() || enemies.front().d2 > 400.0f * 400.0f ? 1 : 0;
					break;
				default:
					break;
			}
			if (on.onlyWithTarget && !victim)
				want = 0;
			if (want != state)
			{
				RA3Orders::aiPlayerPower(unit, spm, 0);
				m_powerUsed[unit->getID()] = now;
				if (reportFrames() && getenv("RA3_AI_POWERS"))
					say("%s: %s %s: %s (%s)", me, unit->getTemplate()->getName().str(), a.command, want ? "on" : "off",
					    RA3AI::toggleHintName(on.hint));
			}
			continue;
		}
		if (!spm->isReady())
			continue;
		Bool used = FALSE;
		switch (a.use)
		{
			case RA3AI::PU_AOE_ATTACK:
			case RA3AI::PU_INSTAKILL:
			case RA3AI::PU_DUMB_FIRE:
			case RA3AI::PU_ATTACHED_BOMB:
			case RA3AI::PU_DOMINATE:
			case RA3AI::PU_TIME_WARP:
			case RA3AI::PU_DISCHARGE:
			{
				const Real radius = a.weapon ? std::max(a.weapon->getPrimaryDamageRadius(WeaponBonus()), 25.0f) : a.distance;
				if (!atObjectOf(a) && !a.atPosition)	// (S-A2, SM-03)
				{
					// round itself
					const Real worth = worthAround(*unit->getPosition(), radius);
					if (worth > 0.0f && worth > a.totalValue)
					{
						RA3Orders::aiPlayerPower(unit, spm, 0);
						used = TRUE;
					}
					break;
				}
				// at the best enemy within reach
				const Real reach = std::max(std::max(a.distance, rangeOf(unit)), a.weapon ? a.weapon->getUnmodifiedAttackRange() : 0.0f);
				Object *best = nullptr;
				Real bestValue = 0.0f;
				for (const Near &n : enemies)
				{
					if (n.d2 > reach * reach)
						break;
					Object *t = n.obj;
					// (rules 4, KO-1) by Red Alert 3's bits (a template with RA3KindOf); else the engine's, as before
					const Bool ra3Kinds = RA3AI::ra3KindsFor(t->getTemplate());
					if (ra3Kinds && ((a.includeRA3.any() && !a.includeRA3.anyOf(t->getTemplate())) || a.excludeRA3.anyOf(t->getTemplate())))
						continue;
					if (!ra3Kinds && ((a.include.any() && !t->isAnyKindOf(a.include)) || (a.exclude.any() && t->isAnyKindOf(a.exclude))))
						continue;
					if (!(a.location & (onWater(t) ? RA3AI::LOCATION_WATER : RA3AI::LOCATION_LAND)))
						continue;
					if (a.healthFraction > 0.0f && healthOf(t) < a.healthFraction)
						continue;
					if (a.weapon && !WeaponSet::antiAllows(a.weapon->getAntiMask(), a.weapon->getForbiddenAntiMask(), victimMaskOf(t)))
						continue;
					const Real value = a.use == RA3AI::PU_AOE_ATTACK ? worthAround(*t->getPosition(), radius) : worthOf(t);
					if (value > bestValue)
					{
						best = t;
						bestValue = value;
					}
				}
				if (best && bestValue > a.totalValue)
				{
					if (atObjectOf(a))	// (S-A2, SM-03)
						RA3Orders::aiPlayerPowerAtObject(unit, spm, best, 0);
					else
					{
						Coord3D at = *best->getPosition();
						RA3Orders::aiPlayerPowerAtLocation(unit, spm, &at, INVALID_ANGLE, 0);
					}
					used = TRUE;
				}
				break;
			}
			case RA3AI::PU_RUSH_ATTACK:
				if (!enemies.empty() && enemies.front().d2 <= 350.0f * 350.0f)
				{
					if (atObjectOf(a))	// (S-A2, SM-03)
						RA3Orders::aiPlayerPowerAtObject(unit, spm, enemies.front().obj, 0);
					else if (a.atPosition)
					{
						Coord3D at = *enemies.front().obj->getPosition();
						RA3Orders::aiPlayerPowerAtLocation(unit, spm, &at, INVALID_ANGLE, 0);
					}
					else
						RA3Orders::aiPlayerPower(unit, spm, 0);
					used = TRUE;
				}
				break;
			case RA3AI::PU_SPEED_BOOST:
				// (on its way to a target far off; not the aircraft's way back to their airfield)
				if (!atObjectOf(a) && !a.atPosition && !strstr(a.command, "ReturnToAirfield") && ai->isMoving() &&
				    distance2(*unit->getPosition(), o.at) > 600.0f * 600.0f && enemies.empty())
				{
					RA3Orders::aiPlayerPower(unit, spm, 0);
					used = TRUE;
				}
				break;
			case RA3AI::PU_INVULNERABILITY:
				if (!atObjectOf(a) && !a.atPosition && hitLately(unit, LOGICFRAMES_PER_SECOND) && healthOf(unit) < 0.7f)
				{
					RA3Orders::aiPlayerPower(unit, spm, 0);
					used = TRUE;
				}
				break;
			default:
				break;
		}
		if (used)
		{
			m_powerUsed[unit->getID()] = now;
			if (reportFrames() && getenv("RA3_AI_POWERS"))
				say("%s: %s uses %s (%s)", me, unit->getTemplate()->getName().str(), a.command, RA3AI::powerUseName(a.use));
		}
	}
}

//-------------------------------------------------------------------------------------------------
void RA3AIPlayer::updateMicro()
{
	const UnsignedInt now = TheGameLogic->getFrame();
	updateDodge();
	updateHarvesters();	// (c50)
	if (now < m_nextMicro)
		return;
	m_nextMicro = now + MICRO_FRAMES;
	look();
	Coord3D home;
	if (!baseCenter(home))
		return;
	const RA3AI::Personality &p = *m_personality;
	const char *me = TheNameKeyGenerator->keyToName(m_player->getPlayerNameKey()).str();
	// (the units that are gone: forgotten)
	for (auto it = m_powerUsed.begin(); it != m_powerUsed.end();)
		it = TheGameLogic->findObjectByID(it->first) ? std::next(it) : m_powerUsed.erase(it);
	for (auto it = m_still.begin(); it != m_still.end();)
		it = TheGameLogic->findObjectByID(it->first) ? std::next(it) : m_still.erase(it);
	for (size_t i = m_ops.size(); i-- > 0;)
	{
		Operation &op = m_ops[i];
		const RA3AI::TacticDef &tac = p.strategicStates[op.state]->tactics[op.tactic];
		if (tac.kind == RA3AI::TK_NULL)
			continue;
		// its units, its middle
		std::vector<Object *> members;
		Coord3D center = {0.0f, 0.0f, 0.0f};
		for (const Team &t : op.teams)
			for (ObjectID id : t.members)
				if (Object *o = TheGameLogic->findObjectByID(id))
				{
					members.push_back(o);
					center.x += o->getPosition()->x;
					center.y += o->getPosition()->y;
				}
		if (members.empty())
			continue;
		center.x /= members.size();
		center.y /= members.size();
		const RA3AI::MicroDef *micro = op.teams.empty() ? nullptr : tac.teams[op.teams.front().def].micro;
		Real mine = 0.0f, theirs = 0.0f;
		strengthAt(center, RETREAT_RADIUS, mine, theirs);
		const Real advantage = theirs > 0.0f ? mine / theirs : 99.0f;
		// retreat (an attack under way), and what then
		if (isAttackTactic(tac.kind) && op.started)
		{
			if (!op.retreating && micro && micro->retreatPowerAdvantage > 0.0f && theirs > 0.0f &&
			    advantage < micro->retreatPowerAdvantage && distance2(center, home) > micro->retreatMinDistanceFromBase * micro->retreatMinDistanceFromBase)
			{
				op.retreating = TRUE;
				// (landed by transport: back in, home by transport; the others on foot)
				const Bool byTransport = retreatLift(i, home, TRUE);
				for (Object *o : members)
					if (o->getAI() && !o->getContainedBy() &&
					    !(byTransport && std::find(op.lifted.begin(), op.lifted.end(), o->getID()) != op.lifted.end()))
						RA3Orders::aiMoveToPosition(o->getAI(), RA3Orders::ORIGIN_AI_PLAYER, &home, CMD_FROM_AI);
				if (reportFrames())
					say("%s: %s retreats (%d units, worth %.0f against %.0f)", me, p.strategicStates[op.state]->name,
					    static_cast<Int>(members.size()), mine, theirs);
				continue;
			}
			if (op.retreating)
			{
				if (retreatLift(i, home, FALSE))
					continue;
				if (distance2(center, home) <= HOME_RADIUS * HOME_RADIUS)
				{
					if (static_cast<Int>(members.size()) <= tac.disbandAfterRetreat)
					{
						endOperation(i, FALSE);
						continue;
					}
					// (together again: as a new one)
					op.retreating = FALSE;
					op.started = FALSE;
					op.lift = 0;
					if (reportFrames())
						say("%s: %s is home (%d units): gets together again", me, p.strategicStates[op.state]->name,
						    static_cast<Int>(members.size()));
				}
				else
					for (Object *o : members)
						if (o->getAI() && o->getAI()->isIdle() && !o->getContainedBy() &&
						    !(isTransport(o) && o->getContain()->getContainCount() > 0))
							RA3Orders::aiMoveToPosition(o->getAI(), RA3Orders::ORIGIN_AI_PLAYER, &home, CMD_FROM_AI);
				continue;
			}
		}
		// the hurt go home
		if (op.started && micro && micro->pullbackInjured)
			for (Team &t : op.teams)
				for (size_t k = t.members.size(); k-- > 0;)
				{
					Object *o = TheGameLogic->findObjectByID(t.members[k]);
					if (!o || healthOf(o) >= micro->pullbackHealth || !o->getAI() || o->getContainedBy())
						continue;
					t.members.erase(t.members.begin() + k);
					RA3Orders::aiMoveToPosition(o->getAI(), RA3Orders::ORIGIN_AI_PLAYER, &home, CMD_FROM_AI);
				}
		// (those still its: not the hurt sent home)
		members.clear();
		for (const Team &t : op.teams)
			for (ObjectID id : t.members)
				if (Object *o = TheGameLogic->findObjectByID(id))
					members.push_back(o);
		// the enemies near the team (once for all its units)
		Real spread = 0.0f;
		for (Object *o : members)
			spread = std::max(spread, distance2(*o->getPosition(), center));
		const Real reach = sqrtf(spread) + ABILITY_REACH;
		std::vector<const Seen *> foes;
		for (const Seen *s : m_foes)
			if (distance2(*s->obj->getPosition(), center) <= reach * reach)
				foes.push_back(s);
		// crush, garrisons, the stuck
		if (micro)
			handleUnits(i, *micro, members, foes);
		// the abilities
		if (micro && !micro->useSpecialPowers)
			continue;
		for (Object *o : members)
			if (!o->isEffectivelyDead() && !o->getContainedBy())
				useAbilities(o, i, advantage, foes);
	}
}

//-------------------------------------------------------------------------------------------------
void RA3AIPlayer::handleUnits( size_t i, const RA3AI::MicroDef &micro, const std::vector<Object *> &members,
                               const std::vector<const Seen *> &foes )
{
	Operation &op = m_ops[i];
	const RA3AI::TacticDef &tac = m_personality->strategicStates[op.state]->tactics[op.tactic];
	const UnsignedInt now = TheGameLogic->getFrame();
	const char *me = TheNameKeyGenerator->keyToName(m_player->getPlayerNameKey()).str();
	static const Bool tell = getenv("RA3_AI_POWERS") != nullptr;
	// (the transports and passengers on their way: updateLift's)
	const Bool lifting = op.lift == 1 || op.lift == 2 || op.lift == 4 || op.lift == 5;
	auto lifted = [&](const Object *o)
	{
		return lifting && std::find(op.lifted.begin(), op.lifted.end(), o->getID()) != op.lifted.end();
	};
	// the enemies' garrisons near the team (to clear)
	std::vector<Object *> garrisoned;
	if (micro.clearGarrisons)
		for (const Seen *s : foes)
			if (s->obj->isKindOf(KINDOF_STRUCTURE) && s->obj->getContain() && s->obj->getContain()->isGarrisonable() &&
			    s->obj->getContain()->getContainCount() > 0)
				garrisoned.push_back(s->obj);
	for (Object *u : members)
	{
		AIUpdateInterface *ai = u->getAI();
		if (!ai || u->isDisabled() || u->isEffectivelyDead() || lifted(u))
			continue;
		if (Object *in = u->getContainedBy())
		{
			// in a building: out again when no enemy is near it (not while the team goes home: then out at once)
			if (!isTransport(in) && in->getContain() && in->getContain()->isGarrisonable())
			{
				Bool enemy = FALSE;
				for (size_t k = 0; k < foes.size() && !enemy && !op.retreating; ++k)
					enemy = foes[k]->obj->isKindOf(KINDOF_CAN_ATTACK) &&
					        distance2(*foes[k]->obj->getPosition(), *in->getPosition()) <= FIGHT_RANGE * FIGHT_RANGE;
				if (!enemy)
					RA3Orders::aiExit(ai, RA3Orders::ORIGIN_AI_PLAYER, in, CMD_FROM_AI);
			}
			continue;
		}
		if (u->isKindOf(KINDOF_AIRCRAFT) || op.retreating)
			continue;
		const Coord3D &at = *u->getPosition();
		// the enemies' garrisons within its range: attacked (by those that harm them)
		Object *clear = nullptr;
		Real clearD = 0.0f;
		const Real range = rangeOf(u) + CLEAR_RANGE;
		for (size_t k = 0; k < garrisoned.size() && !isTransport(u); ++k)
		{
			Object *g = garrisoned[k];
			const Real d = distance2(*g->getPosition(), at);
			if (d <= range * range && (!clear || d < clearD) && canHarm(u, g) &&
			    u->getAbleToAttackSpecificObject(ATTACK_NEW_TARGET, g, CMD_FROM_AI) != ATTACKRESULT_NOT_POSSIBLE)
			{
				clear = g;
				clearD = d;
			}
		}
		if (clear)
		{
			// (not one already fighting a garrison)
			const Object *victim = ai->getCurrentVictim();
			if (victim != clear && !(victim && victim->getContain() && victim->getContain()->isGarrisonable()))
			{
				RA3Orders::aiAttackObject(ai, RA3Orders::ORIGIN_AI_PLAYER, clear, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
				if (tell && reportFrames())
					say("%s: %s clears %s", me, u->getTemplate()->getName().str(), clear->getTemplate()->getName().str());
			}
			continue;
		}
		// a crusher: over the infantry near
		if (micro.crush && micro.crushPreference > 0.0f && u->getCrusherLevel() > 0 && !u->isKindOf(KINDOF_DONT_AUTO_CRUSH_INFANTRY))
		{
			Object *victim = nullptr;
			Real best = CRUSH_RANGE * micro.crushPreference;
			best *= best;
			for (const Seen *s : foes)
			{
				Object *o = s->obj;
				if (!o->isKindOf(KINDOF_INFANTRY) || o->isEffectivelyDead() || o->getContainedBy())
					continue;
				const Real d = distance2(*o->getPosition(), at);
				if (d < best && u->canCrushOrSquish(o, TEST_CRUSH_ONLY))
				{
					victim = o;
					best = d;
				}
			}
			if (victim)
			{
				Coord3D go = *victim->getPosition();
				RA3Orders::aiMoveToPosition(ai, RA3Orders::ORIGIN_AI_PLAYER, &go, CMD_FROM_AI);
				continue;
			}
		}
		// infantry in a fight: into a building near
		if (micro.enterGarrisons && u->isKindOf(KINDOF_INFANTRY) && !m_garrisons.empty())
		{
			Bool enemy = FALSE;
			for (size_t k = 0; k < foes.size() && !enemy; ++k)
				enemy = foes[k]->obj->isKindOf(KINDOF_CAN_ATTACK) && !foes[k]->obj->isKindOf(KINDOF_AIRCRAFT) &&
				        distance2(*foes[k]->obj->getPosition(), at) <= FIGHT_RANGE * FIGHT_RANGE;
			if (enemy)
			{
				Object *best = nullptr;
				Real bestD = 0.0f;
				for (Object *g : m_garrisons)
				{
					const Real reach = micro.garrisonDistance + radiusOf(g);
					const Real d = distance2(*g->getPosition(), at);
					if (d <= reach * reach && (!best || d < bestD) && g->getContain()->isValidContainerFor(u, TRUE))
					{
						best = g;
						bestD = d;
					}
				}
				// (rules 4, e21_amove) not again to a unit already entering it (alreadyEntering)
				if (best && !alreadyEntering(u, best))
				{
					RA3Orders::aiEnter(ai, RA3Orders::ORIGIN_AI_PLAYER, best, CMD_FROM_AI);
					if (tell && reportFrames())
						say("%s: %s gets into %s", me, u->getTemplate()->getName().str(), best->getTemplate()->getName().str());
				}
			}
		}
	}

	// the stuck (an attack on its way): that many of them, the enemies' walls near them are broken; else they go again
	if (!isAttackTactic(tac.kind) || !op.started || op.retreating || lifting)
		return;
	const Object *target = op.target != INVALID_ID ? TheGameLogic->findObjectByID(op.target) : nullptr;
	const Coord3D &goal = target ? *target->getPosition() : op.at;
	const Real arrived = 300.0f + (target ? radiusOf(target) : 0.0f);
	const UnsignedInt idle = static_cast<UnsignedInt>(micro.unitIdleTime * LOGICFRAMES_PER_SECOND);
	Int counted = 0;
	std::vector<Object *> stuck;
	for (Object *u : members)
	{
		AIUpdateInterface *ai = u->getAI();
		if (!ai || u->getContainedBy() || u->isKindOf(KINDOF_AIRCRAFT) || u->isDisabled())
			continue;
		++counted;
		auto it = m_still.find(u->getID());
		if (it == m_still.end() || distance2(it->second.pos, *u->getPosition()) > micro.unitIdleDistance * micro.unitIdleDistance)
		{
			m_still[u->getID()] = {*u->getPosition(), now};
			continue;
		}
		if (now >= it->second.frame + idle && !ai->isAttacking() && distance2(*u->getPosition(), goal) > arrived * arrived)
			stuck.push_back(u);
	}
	if (stuck.empty())
		return;
	const Bool walls = static_cast<Real>(stuck.size()) >= micro.blockedToDestroyWalls * static_cast<Real>(counted);
	for (Object *u : stuck)
	{
		Object *wall = nullptr;
		Real wallD = WALL_REACH * WALL_REACH;
		for (size_t k = 0; k < foes.size() && walls; ++k)
		{
			Object *o = foes[k]->obj;
			const Real d = distance2(*o->getPosition(), *u->getPosition());
			if (d < wallD && RA3WallPiece::of(o) && u->getAbleToAttackSpecificObject(ATTACK_NEW_TARGET, o, CMD_FROM_AI) != ATTACKRESULT_NOT_POSSIBLE)
			{
				wall = o;
				wallD = d;
			}
		}
		m_still[u->getID()] = {*u->getPosition(), now};
		if (wall)
		{
			RA3Orders::aiAttackObject(u->getAI(), RA3Orders::ORIGIN_AI_PLAYER, wall, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
			if (reportFrames())
				say("%s: %s is stuck: %s breaks a wall (%s)", me, m_personality->strategicStates[op.state]->name,
				    u->getTemplate()->getName().str(), wall->getTemplate()->getName().str());
		}
		else
			orderMember(u, i, TRUE);
	}
}

//-------------------------------------------------------------------------------------------------
// (rules 4, c50 AI_HARVESTER; the coordinator 11-15) the harvester manager (AIMicroManagerData IsHarvesterManager: in the data
// only HarvesterMicroManager, the micromanager of HarvesterController's one team, which takes every HARVESTER): a miner of such
// a team idle (its state 0) for HARVEST_IDLE frames and not getting out of the way (m_dodging) is sent back to work, the forced
// wanting (setForceWantingState: SupplyTruckAIUpdate::update puts its loop in 2000 LocateNode); one that is idle as its dodge
// ends goes at once. Before, an AI miner moved off by its dodge (a power coming down, a shot) stood idle for good (ai2 to
// 12000: both Soviet miners from ~5550 / ~7950, ore left, income 0). Its own miners only; the dodge as before; the player's
// miners as before (the original's move 1 -> 0, idle). Not one a status keeps from work (isAvailableForSupplying), nor one
// using an ability, nor one inside something. STAND-IN: what the original's harvester manager does is not known (round 32),
// nor whether its dodge takes miners; the 30 frames are ours. Every DODGE_FRAMES (in a frame with the lists made). GGC_RA3_AI_HARVESTER_OLD=1, or not rules 4:
// none of it. GGC_DIAG_HARVEST (prints only): each order, and each of its miners' idle spells of HARVEST_LONG frames or more
#define HARVEST_IDLE ((UnsignedInt)30)
#define HARVEST_LONG ((UnsignedInt)300)

Bool RA3AIPlayer::harvesterNew()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_AI_HARVESTER_OLD");
	const Bool old = v != nullptr && v[0] == '1';
	const Bool rules4 = OpenCNCRules::has(OpenCNCRules::FEATURE_NEW_PHYSICS) || OpenCNCRules::has(OpenCNCRules::FEATURE_RA3_STATE_MACHINE);
	return !old && rules4;
}

void RA3AIPlayer::updateHarvesters()
{
	const UnsignedInt now = TheGameLogic->getFrame();
	// (in a frame whose lists are made, m_seenFrame: updateDodge's look; no look of its own, so as not to make them at other
	// times than before)
	if (now < m_nextHarvest || m_seenFrame != now)
		return;
	m_nextHarvest = now + DODGE_FRAMES;
	static const Bool diag = getenv("GGC_DIAG_HARVEST") != nullptr;	// (prints only)
	auto idleMiner = [](Object *u) -> SupplyTruckAIInterface *
	{
		AIUpdateInterface *ai = u != nullptr ? u->getAI() : nullptr;
		SupplyTruckAIInterface *st = ai != nullptr ? ai->getSupplyTruckAIInterface() : nullptr;
		if (st == nullptr || u->isEffectivelyDead() || u->getContainedBy() != nullptr || !st->isAvailableForSupplying() ||
		    RA3AI::usingPower(u) || ai->getCurrentStateID() != AI_IDLE)
			return nullptr;
		return st;
	};
	if (diag)
	{
		// (prints only) its miners' idle spells of HARVEST_LONG frames or more, whoever manages them (the old way too); on the
		// lists updateDodge made this frame (no look of its own)
		static std::map<ObjectID, UnsignedInt> s_idle;
		for (Object *u : m_mine)
		{
			if (u->getAI() == nullptr || u->getAI()->getSupplyTruckAIInterface() == nullptr)
				continue;
			const ObjectID id = u->getID();
			if (idleMiner(u) == nullptr)
			{
				s_idle.erase(id);
				continue;
			}
			auto it = s_idle.find(id);
			if (it == s_idle.end())
				s_idle[id] = now;
			else if (it->second != 0 && now - it->second >= HARVEST_LONG)
			{
				// (which operation's team has it, its micromanager a harvester manager or not, getting out of the way or not)
				const char *opName = "-";
				Int managed = -1;
				for (const Operation &op : m_ops)
					for (const Team &t : op.teams)
						if (std::find(t.members.begin(), t.members.end(), id) != t.members.end())
						{
							opName = m_personality->strategicStates[op.state]->name;
							const RA3AI::MicroDef *mi = m_personality->strategicStates[op.state]->tactics[op.tactic].teams[t.def].micro;
							managed = mi != nullptr && mi->harvesterManager ? 1 : 0;
						}
				fprintf(stderr, "[harvest] f%u %u %s: idle %u frames (since f%u) op %s managed %d dodging %d\n", now, (unsigned)id,
					u->getTemplate()->getName().str(), now - it->second, it->second, opName, managed, (int)m_dodging.count(id));
				it->second = 0;	// (once a spell)
			}
		}
	}
	if (!harvesterNew())
		return;
	// the miners it manages: a harvester manager's team's, and (STAND-IN) its miners in no operation's team at all: HarvesterController's
	// team takes no AlliedMiner, which unpacks into an outpost (teamTakes leaves an unpacker to a team that names it), so the Allies'
	// miners were never managed (ai6v6: all 7 idle spells of 300 frames left were theirs); what the original's team does with it:
	// round 32
	std::vector<ObjectID> managed, inTeams;
	for (const Operation &op : m_ops)
	{
		const RA3AI::TacticDef &tac = m_personality->strategicStates[op.state]->tactics[op.tactic];
		for (const Team &t : op.teams)
		{
			const RA3AI::MicroDef *micro = tac.teams[t.def].micro;
			inTeams.insert(inTeams.end(), t.members.begin(), t.members.end());
			if (micro != nullptr && micro->harvesterManager)
				managed.insert(managed.end(), t.members.begin(), t.members.end());
		}
	}
	std::sort(inTeams.begin(), inTeams.end());
	for (Object *u : m_mine)
		if (u->isKindOf(KINDOF_HARVESTER) && u->getAI() != nullptr && u->getAI()->getSupplyTruckAIInterface() != nullptr &&
		    !std::binary_search(inTeams.begin(), inTeams.end(), u->getID()))
			managed.push_back(u->getID());
	std::map<ObjectID, UnsignedInt> idleSince, dodged;
	for (ObjectID id : managed)
	{
		Object *u = TheGameLogic->findObjectByID(id);
		if (u == nullptr)
			continue;
		if (m_dodging.count(id))
		{
			dodged[id] = now;
			continue;
		}
		SupplyTruckAIInterface *st = idleMiner(u);
		if (st == nullptr)
			continue;
		const Bool dodgeEnded = m_minerDodged.count(id) != 0;
		auto was = m_minerIdleSince.find(id);
		const UnsignedInt since = was != m_minerIdleSince.end() ? was->second : now;
		if (!dodgeEnded && now - since < HARVEST_IDLE)
		{
			idleSince[id] = since;
			continue;
		}
		st->setForceWantingState(TRUE);
		if (diag)
			fprintf(stderr, "[harvest] f%u %u %s: back to work (%s)\n", now, (unsigned)id, u->getTemplate()->getName().str(),
				dodgeEnded ? "its dodge over" : "idle");
	}
	// (the miners no longer idle, gone, or out of such a team: forgotten)
	m_minerIdleSince.swap(idleSince);
	m_minerDodged.swap(dodged);
}

//-------------------------------------------------------------------------------------------------
void RA3AIPlayer::updateDodge()
{
	const UnsignedInt now = TheGameLogic->getFrame();
	if (now < m_nextDodge)
		return;
	m_nextDodge = now + DODGE_FRAMES;
	look();
	// its teams' units that get out of the way (DodgeThreats), after how long
	std::map<ObjectID, UnsignedInt> dodgers;
	for (const Operation &op : m_ops)
	{
		if (op.retreating || op.lift == 1 || op.lift == 2)
			continue;
		const RA3AI::TacticDef &tac = m_personality->strategicStates[op.state]->tactics[op.tactic];
		for (const Team &t : op.teams)
		{
			const RA3AI::MicroDef *micro = tac.teams[t.def].micro;
			if (micro && micro->dodgeThreats)
				for (ObjectID id : t.members)
					dodgers[id] = static_cast<UnsignedInt>(micro->dodgeReaction * LOGICFRAMES_PER_SECOND);
		}
	}
	for (auto it = m_dodging.begin(); it != m_dodging.end();)
		it = now < it->second ? std::next(it) : m_dodging.erase(it);
	static const Bool tell = getenv("RA3_AI_POWERS") != nullptr;
	// (R8.8) where the enemies' powers come down (RA3AI::noticePower): all its units out of it, held out till then
	for (size_t i = m_strikes.size(); i-- > 0;)
		if (now >= m_strikes[i].until)
			m_strikes.erase(m_strikes.begin() + i);
	for (const Strike &st : m_strikes)
		for (Object *u : m_mine)
		{
			AIUpdateInterface *ai = u->getAI();
			if (!ai || u->getContainedBy() || u->isKindOf(KINDOF_AIRCRAFT) || u->isKindOf(KINDOF_IMMOBILE) || u->isDisabled() ||
			    RA3AI::usingPower(u) || m_dodging.count(u->getID()))
				continue;
			const Real r = st.radius + radiusOf(u);
			Real ux = u->getPosition()->x - st.at.x, uy = u->getPosition()->y - st.at.y;
			const Real d2 = ux * ux + uy * uy;
			if (d2 > r * r)
				continue;
			Real len = sqrtf(d2);
			if (len < 1.0f)
			{
				ux = 1.0f;
				uy = 0.0f;
				len = 1.0f;
			}
			Coord3D go = st.at;
			go.x += ux / len * (r + 40.0f);
			go.y += uy / len * (r + 40.0f);
			Region3D extent;
			TheTerrainLogic->getExtent(&extent);
			go.x = std::min(std::max(go.x, extent.lo.x + 20.0f), extent.hi.x - 20.0f);
			go.y = std::min(std::max(go.y, extent.lo.y + 20.0f), extent.hi.y - 20.0f);
			go.z = TheTerrainLogic->getGroundHeight(go.x, go.y);
			RA3Orders::aiMoveToPosition(ai, RA3Orders::ORIGIN_AI_PLAYER, &go, CMD_FROM_AI);
			m_dodging[u->getID()] = st.until;
			if (tell && reportFrames())
				say("%s: %s gets out of the way of a power at %.0f %.0f", TheNameKeyGenerator->keyToName(m_player->getPlayerNameKey()).str(),
				    u->getTemplate()->getName().str(), st.at.x, st.at.y);
		}
	if (dodgers.empty() || m_shots.empty())
	{
		m_shotSeen.clear();
		return;
	}
	std::map<ObjectID, Shot> seen;
	for (Object *shot : m_shots)
	{
		ProjectileUpdateInterface *pui = shot->getProjectileUpdateInterface();
		Coord3D impact;
		if (!pui || !pui->projectileGetImpactPosition(&impact))
			continue;
		const Coord3D &pos = *shot->getPosition();
		auto was = m_shotSeen.find(shot->getID());
		if (was == m_shotSeen.end())
		{
			// (first seen: its speed next time)
			seen[shot->getID()] = {pos, now, now};
			continue;
		}
		const Shot before = was->second;
		seen[shot->getID()] = {pos, now, before.first};
		// how soon it comes down (at the speed it has had since)
		const Real dx = pos.x - before.pos.x, dy = pos.y - before.pos.y;
		const Real speed = sqrtf(dx * dx + dy * dy) / static_cast<Real>(std::max(now - before.last, 1u));
		if (speed < 0.1f)
			continue;
		const Real ix = impact.x - pos.x, iy = impact.y - pos.y;
		const Real soon = sqrtf(ix * ix + iy * iy) / speed;
		if (soon < DODGE_SOON || soon > DODGE_LATE)
			continue;
		for (Object *u : m_mine)
		{
			auto d = dodgers.find(u->getID());
			if (d == dodgers.end() || now < before.first + d->second || u->getContainedBy() || u->isKindOf(KINDOF_AIRCRAFT) ||
			    u->isDisabled() || m_dodging.count(u->getID()))
				continue;
			const Real r = DODGE_RADIUS + radiusOf(u);
			const Real ux = u->getPosition()->x - impact.x, uy = u->getPosition()->y - impact.y;
			const Real d2 = ux * ux + uy * uy;
			if (d2 > r * r)
				continue;
			// away from where it comes down (across its way when right there)
			Real ax = ux, ay = uy;
			Real len = sqrtf(d2);
			if (len < 1.0f)
			{
				ax = -dy;
				ay = dx;
				len = sqrtf(ax * ax + ay * ay);
			}
			if (len < 0.001f)
				continue;
			Coord3D go = impact;
			go.x += ax / len * (r + 40.0f);
			go.y += ay / len * (r + 40.0f);
			go.z = TheTerrainLogic->getGroundHeight(go.x, go.y);
			RA3Orders::aiMoveToPosition(u->getAI(), RA3Orders::ORIGIN_AI_PLAYER, &go, CMD_FROM_AI);
			m_dodging[u->getID()] = now + DODGE_HOLD;
			if (tell && reportFrames())
				say("%s: %s gets out of the way of %s", TheNameKeyGenerator->keyToName(m_player->getPlayerNameKey()).str(),
				    u->getTemplate()->getName().str(), shot->getTemplate()->getName().str());
		}
	}
	m_shotSeen.swap(seen);
}
