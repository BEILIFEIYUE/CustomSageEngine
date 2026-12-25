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
// OpenCNC (rules 4, E89 11-29, R42A-2; GGC_RA3_AI_MICRO_STATE_OLD) And each team's micromanager as the original's (updateTeamMicro:
// claude_docs/r42_result_A.md 2.8, aimicro_1129.md): every UpdateTime it sorts the enemies round its members into walls,
// passive and hostile targets, picks its target and its state; OPEN_TARGET: its free members attack the target, DEMOLISH_WALL:
// the wall that blocks their view of it. The stuck units' walls above are not looked at then (the state instead).
// ---------------------------------------------------------------------------

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine


#include "GameLogic/RA3AIPlayer.h"

#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/AI.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3SpecialPowerTemplate.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/WeaponSet.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/RA3WallPiece.h"
#include "GameLogic/Module/RA3ToggleAbilityUpdate.h"
#include "GameLogic/Module/RA3SpecialPowerModule.h"
#include "GameLogic/Module/UpdateModule.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include "GameLogic/RA3Orders.h"	// (S2) commands to units go through here
#include "Common/LogicSwitch.h"	// (c50) GGC_LOGIC_ENV
#include "Common/OpenCNCRules.h"	// (c50) rules 4
#include "GameLogic/RA3Pathfinder.h"	// (S-A2) RA3Pathfinder::ra3Rules4Game
#include "GameLogic/Module/SupplyTruckAIUpdate.h"	// (c50) the miners' forced wanting
#include "GameLogic/Module/RA3WeaponStatuses.h"	// (E89) the micromanager's statuses
#include "GameLogic/LogicRandomValue.h"	// (E89) TimeToKeepTarget
#include "GameLogic/WeaponEffect.h"    // (E132 12-01) a power's ObjectFilter
#include "WWMath/DetMath.h"    // (E132 12-01) the logic's cos, sin
#include "GameLogic/Module/SageAttributeModifierPool.h"    // (E152 12-05) the damage rate's RATE_OF_FIRE (86E5F0's modifier 22)
#include "GameLogic/RA3Weapon/RA3WeaponSlots.h"
#include "GameLogic/RA3Weapon/RA3Weapon.h"
#include "GameLogic/RA3Weapon/RA3WeaponSet.h"
#include "GameLogic/RA3Weapon/RA3WeaponTemplate.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/RA3ConquerMetrics.h"
#include "Common/RA3GlobalSettings1C.h"
#include "Common/SageGame.h"
#include <cfloat>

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
	return RA3Pathfinder::ra3Rules4Game() &&
	       !(GGC_LOGIC_ENV("GGC_RA3_AI_POWER_TARGETTYPE_OLD") && GGC_LOGIC_ENV("GGC_RA3_AI_POWER_TARGETTYPE_OLD")[0] == '1');
}

/// OpenCNC (rules 4, E114 11-30, the special-power target validity package round 2; claude_docs/sptpkg_1130.md STP-18) an ability is
/// used at a place when its command's Options say so (NEED_TARGET_POS), or when its power's TargetType is LOCATION or
/// LOCATION_AND_ANGLE: the stock Command_ActivateLeapSpecialPower (the Sickle's leap: AOE_ATTACK with an
/// AoeAttackPowerLocationPreference, empty Options). The original's computer sends a power at a place as 501 + 511 (8A5670: only
/// with its point; 510 is 882BC0's), and its per-unit check refuses a 510 for a power whose TargetType is not NONE (7D9DB0), E1;
/// the data's AOE_ATTACK commands with a place's power (the leap, the EMP missile) are the ones with
/// AoeAttackPowerLocationPreference, E2; which record picks the point and how: E0 (LCM-Q7). STAND-IN: the AOE place is the best
/// enemy's within reach, not the centre of the enemies. Before: at none (refused under rules 4 since the package's L0).
/// GGC_RA3_SP_OBJFILTER_OLD=1: the Options only, as before
Bool atPositionOf(const RA3AI::AbilityDef &a)
{
	if (a.atPosition)
		return TRUE;
	if (a.targetType != 0 && a.targetType != 1)
		return FALSE;
	return RA3Pathfinder::ra3Rules4Game() &&
		   !(GGC_LOGIC_ENV("GGC_RA3_SP_OBJFILTER_OLD") && GGC_LOGIC_ENV("GGC_RA3_SP_OBJFILTER_OLD")[0] == '1');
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
	const Bool old = RA3WeaponSet::ra3AntiOld();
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
	for (Int s = 0; s < RA3_WEAPONSLOT_COUNT; ++s)
		if (Weapon *w = o->getWeaponInWeaponSlot(static_cast<WeaponSlotType>(s)))
			if (w->estimateWeaponDamage(o, target) > 0.0f)
				return TRUE;
	return FALSE;
}

Real rangeOf(const Object *o)
{
	Real best = 0.0f;
	for (Int s = 0; s < RA3_WEAPONSLOT_COUNT; ++s)
		if (const Weapon *w = o->getWeaponInWeaponSlot(static_cast<WeaponSlotType>(s)))
			best = std::max(best, w->getAttackRange(o));
	return best;
}

/// OpenCNC (rules 4, E89 11-29, R42A-2) the team micromanager's states (8A4A20's answers), by the original's names
const char *microStateName(Int s)
{
	static const char *const names[] = {"ALPHA_STRIKE", "RETREAT", "COMBAT", "CLEANUP", "SIEGE", "GATHER", "OPEN_TARGET",
	                                    "HARVEST", "IDLE", "DEMOLISH_WALL"};
	return s >= 0 && s < 10 ? names[s] : "?";
}

/// (E89) a Red Alert 3 KindOf by its name: by the template's RA3KindOf (the game's bit) when it has them, else the engine's
/// KindOf of that name (none of that name: not one)
struct KindNamed
{
	Int ra3, engine;
	explicit KindNamed(const char *name) : ra3(RA3GameObjectTemplate::kindOfBit(name)), engine(KindOfMaskType::getSingleBitFromName(name)) {}
	Bool of(const Object *o) const
	{
		const ThingTemplate *t = o->getTemplate();
		if (RA3GameObjectTemplate::of(t).hasKindOf())
			return RA3GameObjectTemplate::of(t).hasKindOfBit(ra3);
		return engine >= 0 && t->isKindOf(static_cast<KindOfType>(engine));
	}
};

/// OpenCNC (rules 4, E132 12-01, the computer's powers package: claude_docs/aipwrpkg_1201.md) the package's switches (each unset =
/// the original's way, under rules 4 only): the switch's value read
Bool r4On(const char *v)
{
	return RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}
/// (R44B-2 / R44B-10, STP-18: 8970C0 / 8B8FC0 / 8C7240) sent as the power's TargetType says; AOE_ATTACK as the original's
Bool aoeSpotNew() { return r4On(GGC_LOGIC_ENV("GGC_RA3_AI_AOE_SPOT_OLD")); }
/// (R35-10 / R44B-9: 8992C0) RUSH_ATTACK's gate
Bool rushGateNew() { return r4On(GGC_LOGIC_ENV("GGC_RA3_AI_RUSH_GATE_OLD")); }
/// (LCM-2 / R44B-6: 8839D0) SPEED_BOOST
Bool speedBoostNew() { return r4On(GGC_LOGIC_ENV("GGC_RA3_AI_SPEEDBOOST_OLD")); }
/// (LCM-1 / R44B-5: 897E90) INVULNERABILITY
Bool invulnNew() { return r4On(GGC_LOGIC_ENV("GGC_RA3_AI_INVULN_OLD")); }
/// (LCM-3, R44B-1's table) TIME_WARP, DOMINATE, DISCHARGE, INSTAKILL, ATTACHED_BOMB, DUMB_FIRE
Bool microPowersNew() { return r4On(GGC_LOGIC_ENV("GGC_RA3_AI_MICRO_POWERS_OLD")); }
/// (AIK-4) a toggle state's NeverUseWhenTargetIsAnyKindOf
Bool neverKindNew() { return r4On(GGC_LOGIC_ENV("GGC_RA3_AI_TOGGLE_NEVERKIND_OLD")); }

/// (R8.6) an enemy round a unit, how far (squared)
struct Near
{
	Object *obj;
	Real d2;
};

/// (E132 12-01) a weapon's damage radius (STAND-IN for the original's largest of its nuggets' radii, 7141F0 / 78CCA0: its primary and
/// secondary radii); none: 0
Real weaponRadius(const WeaponTemplate *w)
{
	return w != nullptr ? std::max(w->getPrimaryDamageRadius(WeaponBonus()), w->getSecondaryDamageRadius(WeaponBonus())) : 0.0f;
}

/// (E132 12-01) 3D distance squared
Real dist3(const Coord3D &a, const Coord3D &b)
{
	const Real dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
	return dx * dx + dy * dy + dz * dz;
}

/// (E132 12-01) the template's kinds pass the ability's TargetObjectInclude (one of them, none named: all) and TargetObjectExclude
/// (none of them), as the micromanager's old rule reads them (KO-1: by Red Alert 3's bits for a template with RA3KindOf)
Bool kindsPass(const RA3AI::AbilityDef &a, const Object *t)
{
	if (RA3AI::ra3KindsFor(t->getTemplate()))
		return !((a.includeRA3.any() && !a.includeRA3.anyOf(t->getTemplate())) || a.excludeRA3.anyOf(t->getTemplate()));
	return !((a.include.any() && !t->isAnyKindOf(a.include)) || (a.exclude.any() && t->isAnyKindOf(a.exclude)));
}

/// (rules 4, E132 12-01, AIK-4) the target is one of a toggle state's NeverUseWhenTargetIsAnyKindOf (by Red Alert 3's bits for a
/// template with RA3KindOf, else the engine's)
Bool neverKind(const RA3AI::ToggleStateDef &on, const Object *victim)
{
	const ThingTemplate *t = victim->getTemplate();
	if (RA3AI::ra3KindsFor(t))
		return on.neverRA3.anyOf(t);
	return on.never.any() && t->isAnyKindOf(on.never);
}

/// (R8.6) the state a toggle is wanted in now, by its "on" state's hint (E132 12-01: moved out of useAbilities as it was, the new
/// driver asks it too); (rules 4, AIK-4; GGC_RA3_AI_TOGGLE_NEVERKIND_OLD) not on while its target is one of the "on" state's
/// NeverUseWhenTargetIsAnyKindOf (STAND-IN: the original's reading of it E0, the XSD's note)
template <class Worth>
Int toggleWant(Object *unit, const RA3AI::AbilityDef &a, Int state, Real advantage, const std::vector<Near> &enemies,
			   const Worth &worthAround, const std::vector<Object *> &mine)
{
	AIUpdateInterface *ai = unit->getAI();
	const RA3AI::ToggleStateDef &on = a.states[1];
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
				for (Object *m : mine)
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
				if (n.d2 <= range * range && RA3WeaponSet::antiAllows(w->getAntiMask(), RA3WeaponTemplate::of(w).getForbiddenAntiMask(), victimMaskOf(n.obj)))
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
	if (want == 1 && on.hasNever && neverKindNew() && victim != nullptr && neverKind(on, victim))
		want = 0;
	return want;
}

/// OpenCNC (rules 4, E152 12-05, package 8B: claude_docs/aicombat_los_1205.md; r43_result_C 2-(d), R43C-7, E1 + E2) 6F9680: a weapon's
/// shots a second. m(x) = (Min + Max + 1) >> 1 of its time (the original's frames, 15 a second; G 1); no clip (ClipSize <= 0): 15 /
/// ([+0xB0 0: m(PreAttackDelay)] + m(FiringDuration) + m(+0xF4)); a clip of n: n x 15 / ([+0xB0 1: m(Pre)] + [+0xB0 0: n m(Pre)] +
/// n m(Fire) + (n - 1) m(+0xF4) + [+0xB8 0: m(ClipReloadTime)]); a period of 0: 1. STAND-IN (the fields' names E0): +0xB0 its
/// PreAttackType (0 PER_SHOT, 1 PER_CLIP by the XSD's order), +0xF4 its CoolDownDelayBetweenShots, +0xB8 its AutoReloadsClip (0 AUTO);
/// a template without Red Alert 3's times: the engine's frames a second over its DelayBetweenShots' mean
Real shotsPerSecond(const WeaponTemplate *w)
{
	if (!RA3WeaponTemplate::of(w).hasRA3Times())
	{
		const Real d = RA3WeaponTemplate::of(w).getAverageDelayBetweenShots();
		return d > 0.0f ? static_cast<Real>(LOGICFRAMES_PER_SECOND) / d : 1.0f;
	}
	auto m = [w](RA3WeaponTemplate::RA3Time k) -> Int
	{
		return static_cast<Int>((RA3WeaponTemplate::of(w).getRA3TimeMin(k) + RA3WeaponTemplate::of(w).getRA3TimeMax(k) + 1) >> 1);
	};
	const Int pre = m(RA3WeaponTemplate::RA3_TIME_PREATTACK), fire = m(RA3WeaponTemplate::RA3_TIME_FIRING),
			  cool = m(RA3WeaponTemplate::RA3_TIME_COOLDOWN), reload = m(RA3WeaponTemplate::RA3_TIME_RELOAD);
	// (+0xB0 by the XSD's WeaponPrefireType order: PER_SHOT 0, PER_CLIP 1, PER_BURST 2, PER_TARGET 3, PER_POSITION 4; the import makes
	// PER_CLIP and PER_BURST the engine's PER_CLIP: STAND-IN both 1)
	const WeaponPrefireType pt = w->getPrefireType();
	const Int per = RA3WeaponTemplate::of(w).getRA3PreAttackPer() != 0 ? RA3WeaponTemplate::of(w).getRA3PreAttackPer() : pt == PREFIRE_PER_SHOT ? 0 : pt == PREFIRE_PER_CLIP ? 1 : 5;
	const Int n = w->getClipSize();
	Int period = 0;
	Real shots = 1.0f;
	if (n <= 0)
		period = (per == 0 ? pre : 0) + fire + cool;
	else
	{
		period = (per == 1 ? pre : 0) + (per == 0 ? n * pre : 0) + n * fire + (n - 1) * cool + (w->getAutoReloadsClip() ? reload : 0);
		shots = static_cast<Real>(n);
	}
	if (period <= 0)
		return 1.0f;
	return shots * 15.0f / static_cast<Real>(period);
}

/// (E152, 86C830) its health now (none: 0)
Real healthNow(const Object *o)
{
	const BodyModuleInterface *b = o->getBodyModule();
	return b != nullptr ? b->getHealth() : 0.0f;
}

/// GGC_RA3_AI_MICRO_TARGET_OLD: a team's target is one its members do damage to (8886D0: 86E880 > 0), and that rate asks as for a
/// player's order (86E5F0: 7AE610's last argument 0), which looks at the relation (7AC770): none at an ally it only follows
static Bool microTargetNew() { return r4On(GGC_LOGIC_ENV("GGC_RA3_AI_MICRO_TARGET_OLD")); }

/// GGC_RA3_AI_MICRO_DPS_OLD=1, and the other games: one that cannot attack now counts too, the data's own rate is good against everything, and
/// the first shot's wait counts for the weapons with a clip
static Bool microDpsNew() { return Sage::isRedAlert3Family() && r4On(GGC_LOGIC_ENV("GGC_RA3_AI_MICRO_DPS_OLD")); }

/// (868DF0, E1) the seconds until its first shot at t: nothing while it fires at it already or waits between two shots, what is left of its
/// aiming, else the mean of its PreAttackDelay
static Real firstShotWait( const Object *a, const Weapon *w, const Object *t )
{
	const RA3WeaponTemplate &wt = RA3WeaponTemplate::of(w->getTemplate());
	const Object *now = a->getAI() != nullptr ? a->getAI()->getCurrentVictim() : nullptr;
	const RA3Weapon *weapon = dynamic_cast<const RA3Weapon *>(w);
	if (now == t && weapon != nullptr)
	{
		const UnsignedInt frame = TheGameLogic->getFrame();
		switch (weapon->ra3MachineStateNow())
		{
			case RA3Weapon::STATE_PREFIRE:
				return weapon->getPreAttackFinishedFrame() > frame ?
					static_cast<Real>(weapon->getPreAttackFinishedFrame() - frame) / LOGICFRAMES_PER_SECOND : 0.0f;
			case RA3Weapon::STATE_FIRE:
			case RA3Weapon::STATE_COOLDOWN:
				return 0.0f;
			default:
				break;
		}
	}
	return static_cast<Real>((wt.getRA3TimeMin(RA3WeaponTemplate::RA3_TIME_PREATTACK) + wt.getRA3TimeMax(RA3WeaponTemplate::RA3_TIME_PREATTACK) + 1) >> 1) / 15.0f;
}

/// (E152, R43C-7: 86E880 / 86E5F0 / 86EDC0 / 86F030, E1 + E2) the micromanager's damage rates and times to kill, the rates kept for one
/// think (86E880's cache is a frame's)
class MicroDps
{
public:
	/// 86E880 / 86E5F0: a's damage a second at t. t gone or dead: 0; a GARRISON with someone in it: theirs summed; else only when a can
	/// attack it (7AE610(a, 32, t) 2 / 3: STAND-IN getAbleToAttackSpecificObject POSSIBLE / POSSIBLE_AFTER_MOVING): its
	/// SkirmishAIInformation's ConquerMetricsOverrideDPS (86E410: RA3ConquerMetrics::dps), else over its weapon set's weapons (all of
	/// them, not only the current one): a shot's damage (7142D0: STAND-IN Weapon::estimateWeaponDamage) x its shots a second (6F9680) x
	/// its RATE_OF_FIRE modifier (6DE100(a, 22), R44A-23; <= 0: 1); a weapon with UseLongLockOnTimeCode with the first shot's wait put in:
	/// hp / (firstShotWait + hp / rate). One that cannot attack (746380) does none
	Real dps(Object *a, Object *t)
	{
		if (a == nullptr || t == nullptr || t->isEffectivelyDead())
			return 0.0f;
		const std::pair<ObjectID, ObjectID> key(a->getID(), t->getID());
		auto it = m_cache.find(key);
		if (it != m_cache.end())
			return it->second;
		static const KindNamed garrison("GARRISON");
		Real d = 0.0f;
		ContainModuleInterface *c = a->getContain();
		const Bool asOriginal = microDpsNew();
		if (asOriginal && !a->isAbleToAttack())
			;
		else if (garrison.of(a) && c != nullptr && (asOriginal || c->getContainCount() > 0))		// (nobody in it: none)
		{
			if (const ContainedItemsList *items = c->getContainedItemsList())
				for (Object *p : *items)
					d += dps(p, t);
		}
		else
		{
			const CanAttackResult can = a->getAbleToAttackSpecificObject(ATTACK_NEW_TARGET, t, microTargetNew() ? CMD_FROM_PLAYER : CMD_FROM_AI);
			if (can == ATTACKRESULT_POSSIBLE || can == ATTACKRESULT_POSSIBLE_AFTER_MOVING)
			{
				const RA3AI::SkAIInfo &sk = RA3AI::skaiOf(a->getTemplate());
				if (sk.hasOverrideDps)
					d = asOriginal ? RA3ConquerMetrics::dps(a->getTemplate(), t->getTemplate()) : sk.overrideDps;
				else
				{
					Real k = 1.0f;
					if (const SageAttributeModifierPool *pool = SageAttributeModifierPool::of(a))
						k = pool->multiplier(SageAttributeModifierPool::RATE_OF_FIRE);
					if (k <= 0.0f)
						k = 1.0f;
					const Real hp = healthNow(t);
					const Object *now = a->getAI() != nullptr ? a->getAI()->getCurrentVictim() : nullptr;
					for (Int s = 0; s < RA3_WEAPONSLOT_COUNT; ++s)
					{
						Weapon *w = a->getWeaponInWeaponSlot(static_cast<WeaponSlotType>(s));
						if (w == nullptr)
							continue;
						const WeaponTemplate *wt = w->getTemplate();
						Real dw = w->estimateWeaponDamage(a, t) * (asOriginal ? RA3ConquerMetrics::shotsPerSecond(wt) : shotsPerSecond(wt)) * k;
						if (asOriginal)
						{
							if (dw > 0.0f && hp > 0.0f && RA3ConquerMetrics::locksOnLong(wt))
								dw = hp / (firstShotWait(a, w, t) + hp / dw);
						}
						else if (dw > 0.0f && wt->getClipSize() > 1)
						{
							const Real wait = now == t ? 0.0f
								: static_cast<Real>(static_cast<Int>((RA3WeaponTemplate::of(wt).getRA3TimeMin(RA3WeaponTemplate::RA3_TIME_PREATTACK) +
								  RA3WeaponTemplate::of(wt).getRA3TimeMax(RA3WeaponTemplate::RA3_TIME_PREATTACK) + 1) >> 1)) / 15.0f;
							dw = hp / (wait + hp / dw);
						}
						d += dw;
					}
				}
			}
		}
		m_cache[key] = d;
		return d;
	}
	/// 86EDC0: the army's time to kill t (seconds): t gone or dead: 0; no damage: 10000; else min(its health / the rates' sum, 10000)
	Real timeToKill(const std::vector<Object *> &army, Object *t)
	{
		if (t == nullptr || t->isEffectivelyDead())
			return 0.0f;
		Real sum = 0.0f;
		for (Object *x : army)
			sum += dps(x, t);
		if (sum <= 0.0f)
			return 10000.0f;
		const Real v = healthNow(t) / sum;
		return v < 10000.0f ? v : 10000.0f;
	}
	/// 86F030: the army's time to kill all the targets: none: 0; the sum of timeToKill, FLT_MAX when none is below 10000
	Real timeToKillAll(const std::vector<Object *> &army, const std::vector<Object *> &targets)
	{
		if (targets.empty())
			return 0.0f;
		Real sum = 0.0f;
		Bool any = FALSE;
		for (Object *y : targets)
		{
			const Real v = timeToKill(army, y);
			sum += v;
			any = any || v < 10000.0f;
		}
		return any ? sum : FLT_MAX;
	}
private:
	std::map<std::pair<ObjectID, ObjectID>, Real> m_cache;
};

/// (E152) its slaver (SlavedUpdate's; none: INVALID_ID): STAND-IN for the original's +0x38C module (888930, R43C-8)
ObjectID slaverOf(const Object *o)
{
	for (BehaviorModule **u = o->getBehaviorModules(); *u; ++u)
		if (SlavedUpdateInterface *s = (*u)->getSlavedUpdateInterface())
			return s->getSlaverID();
	return INVALID_ID;
}

/// (E152, R43C-6: the hostiles left out of +0x23C's map, STAND-IN for "in the air and cannot attack the ground") one of its weapons is
/// against something on the ground (the engine's ANTI_GROUND, Red Alert 3's land, water, structure classes)
Bool hitsGround(const Object *o)
{
	for (Int s = 0; s < RA3_WEAPONSLOT_COUNT; ++s)
		if (const Weapon *w = o->getWeaponInWeaponSlot(static_cast<WeaponSlotType>(s)))
			if ((w->getAntiMask() & (WEAPON_ANTI_GROUND | WEAPON_ANTI_LAND | WEAPON_ANTI_WATER | WEAPON_ANTI_STRUCTURE)) != 0)
				return TRUE;
	return FALSE;
}

} // namespace

//-------------------------------------------------------------------------------------------------
/// (86F030) the seconds the units take to destroy the targets as they are now
Real RA3AIPlayer::timeToDestroy( const std::vector<Object *> &units, const std::vector<Object *> &targets )
{
	return MicroDps().timeToKillAll(units, targets);
}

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
	// (struct Near: the namespace's, E132 12-01)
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
		RA3SpecialPowerModule *spm = RA3ObjectExtension::specialPowerModule(unit, a.power);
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
			// (E132 12-01: the rule moved out as it was, toggleWant, for the new driver too)
			const Int want = toggleWant(unit, a, state, advantage, enemies, worthAround, m_mine);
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
				if (!atObjectOf(a) && !atPositionOf(a))	// (S-A2, SM-03; E114: atPositionOf)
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
					if (a.weapon && !RA3WeaponSet::antiAllows(a.weapon->getAntiMask(), RA3WeaponTemplate::of(a.weapon).getForbiddenAntiMask(), victimMaskOf(t)))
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
					else if (atPositionOf(a))	// (E114)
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
				if (!atObjectOf(a) && !atPositionOf(a) && !strstr(a.command, "ReturnToAirfield") && ai->isMoving() &&	// (E114: atPositionOf)
				    distance2(*unit->getPosition(), o.at) > 600.0f * 600.0f && enemies.empty())
				{
					RA3Orders::aiPlayerPower(unit, spm, 0);
					used = TRUE;
				}
				break;
			case RA3AI::PU_INVULNERABILITY:
				if (!atObjectOf(a) && !atPositionOf(a) && hitLately(unit, LOGICFRAMES_PER_SECOND) && healthOf(unit) < 0.7f)	// (E114)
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
	if (!teamMovesAsOriginal())
		updateDodge();
	updateHarvesters();	// (c50)
	// OpenCNC (rules 4, E89 11-29, R42A-2; GGC_RA3_AI_MICRO_STATE_OLD) each team's micromanager: its time every frame, it thinks
	// every UpdateTime (updateTeamMicro)
	if (microStateNew())
		for (size_t i = 0; i < m_ops.size(); ++i)
			for (Team &t : m_ops[i].teams)
				updateTeamMicro(i, t);
	if (now < m_nextMicro || teamMovesAsOriginal())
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
		// the hurt go home (except AIScriptedTactic teams, whose membership scripts track explicitly)
		if (op.started && micro && micro->pullbackInjured &&
		    !(RA3AI::campaignSkirmishAINew() && tac.kind == RA3AI::TK_SCRIPTED))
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
		// OpenCNC (rules 4, E132 12-01; GGC_RA3_AI_POWER_DRAWS_OLD) the team micromanagers' powers instead (microPowers)
		if (powerDriverNew())
			continue;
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

	// OpenCNC (rules 4, E89 11-29, R42A-2; GGC_RA3_AI_MICRO_STATE_OLD) not these: the team micromanager's DEMOLISH_WALL instead
	// (updateTeamMicro; the original has no such stuck rule, r42_result_A.md 2.7)
	if (microStateNew())
		return;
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
	// OpenCNC (GameObject XSD SkirmishAIInformation, 0x008C2750): map hazard objects with SKIRMISH_AI_ATTEMPT_TO_DODGE,
	// honoring DodgeSafetyDistance, DodgingRequiredObjectStatus, and DodgeWithUnits (gated behind GGC_RA3_GAMEOBJECT_XSD_OLD / GGC_RAU_COMPAT_OLD)
	{
		const char *xsdOld1 = GGC_LOGIC_ENV("GGC_RA3_GAMEOBJECT_XSD_OLD");
		const char *xsdOld2 = GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD");
		if (!dodgers.empty() && RA3Pathfinder::ra3Rules4Game() && !(xsdOld1 && xsdOld1[0] == '1') && !(xsdOld2 && xsdOld2[0] == '1'))
		{
			static const Int s_dodgeBit = RA3GameObjectTemplate::kindOfBit("SKIRMISH_AI_ATTEMPT_TO_DODGE");
			if (s_dodgeBit >= 0)
			{
				for (const Seen &s : m_seen)
				{
					const Object *hz = s.obj;
					if (!hz || hz->isEffectivelyDead())
						continue;
					const ThingTemplate *ht = hz->getTemplate();
					if (!ht || !RA3GameObjectTemplate::of(ht).hasKindOf() || !RA3GameObjectTemplate::of(ht).hasKindOfBit(s_dodgeBit))
						continue;
					const RA3AI::SkAIInfo &sk = RA3AI::skaiOf(ht);
					if (!sk.present || sk.dodgeSafetyDistance <= 0.0f)
						continue;
					if (RA3AI::ra3StatusesFor(hz))
					{
						if ((sk.dodgingReqStatus.any() || sk.dodgingReqStatus.unknown) && !sk.dodgingReqStatus.anyOn(hz))
							continue;
					}
					else if (sk.dodgingReqEngineStatus.any() && !hz->getStatusBits().testForAny(sk.dodgingReqEngineStatus))
					{
						continue;
					}
					const Coord3D *hpos = hz->getPosition();
					if (!hpos)
						continue;
					for (Object *u : m_mine)
					{
						if (dodgers.find(u->getID()) == dodgers.end())
							continue;
						AIUpdateInterface *ai = u->getAI();
						if (!ai || u->getContainedBy() || u->isKindOf(KINDOF_AIRCRAFT) || u->isKindOf(KINDOF_IMMOBILE) || u->isDisabled() ||
						    RA3AI::usingPower(u) || m_dodging.count(u->getID()))
							continue;
						if (sk.dodgeWithUnits.isSet() && !sk.dodgeWithUnits.matches(u, hz->getControllingPlayer()))
							continue;
						const Real r = sk.dodgeSafetyDistance + radiusOf(u);
						Real ux = u->getPosition()->x - hpos->x, uy = u->getPosition()->y - hpos->y;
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
						Coord3D go = *hpos;
						go.x += ux / len * (r + 40.0f);
						go.y += uy / len * (r + 40.0f);
						Region3D extent;
						TheTerrainLogic->getExtent(&extent);
						go.x = std::min(std::max(go.x, extent.lo.x + 20.0f), extent.hi.x - 20.0f);
						go.y = std::min(std::max(go.y, extent.lo.y + 20.0f), extent.hi.y - 20.0f);
						go.z = TheTerrainLogic->getGroundHeight(go.x, go.y);
						RA3Orders::aiMoveToPosition(ai, RA3Orders::ORIGIN_AI_PLAYER, &go, CMD_FROM_AI);
						m_dodging[u->getID()] = now + DODGE_HOLD;
						if (tell && reportFrames())
							say("%s: %s dodges hazard %s at %.0f %.0f", TheNameKeyGenerator->keyToName(m_player->getPlayerNameKey()).str(),
							    u->getTemplate()->getName().str(), ht->getName().str(), hpos->x, hpos->y);
					}
				}
			}
		}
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

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E89 11-29, R42A-1 / R42A-2 / R42A-6; claude_docs/r42_result_A.md 2.2-2.5 and 2.8, aimicro_1129.md;
	* GGC_RA3_AI_MICRO_STATE_OLD) each team's micromanager, as the original's AIMicroManager (8D98D0, E1): every frame it adds the
	* frame's seconds (1 / 15: STAND-IN for 6D3D30, the game's speed 1) and thinks when they reach its UpdateTime (then 0: 0.5 s
	* every 8 frames, 2 s every 30, 3 s every 46); not a team without members or micromanager, nor the harvester manager's (its
	* state 7: updateHarvesters). When it thinks:
	*   - its targets (8C6780, E1; the kinds 8C6B1E-8C6C5B, E2): round each of its members (alive, not inside something, in
	*     t.members' order) within its vision x EnemySearchDistanceVisionMultiplier x the temporary bonus (RetreatTempVision-
	*     RangeBonus after RETREAT, GatherTempVisionRangeBonus after GATHER, for MinTimeToKeepTempVisionRangeBonus), the enemies
	*     (m_foes: STAND-IN for its query's filters; the flat distance: STAND-IN): a wall (WALL_PIECE, WALL_HUB, WALL_SEGMENT)
	*     only marks the walls seen; one that 888930 and 8826E0 let through is a passive target (HARVESTER, ENGINEER, a
	*     STRUCTURE that is not a GARRISON nor an FS_BASE_DEFENSE) or a hostile one; the enemy that hit the member in the last
	*     5 s (its body's last damage: STAND-IN) is hostile wherever it is. The operation's target in a member's circle (flat;
	*     a place: 3D) is the target when EngageTacticalTarget and a member can attack it, get in, or pick it up (8886D0);
	*   - 8CDA90: no target yet and EngagePassiveTargets: the passive target nearest the team's middle (3D) that 8886D0 lets
	*     through (IgnoreTargets: only within MinDistanceFromBaseToIgnoreTargets of its base; baseCenter, STAND-IN for its
	*     RetreatBaseCriteria). Walls seen: the walls' test against the target (else the operation's target object): more than
	*     FractionBlockedToDestroyWalls of its free members of the last time have no way to it (6AF910 = 1) and their view of it
	*     blocked by an enemy's WALL_PIECE (8A4CB0, 8963A0); no walls seen: the last result kept (R42A-6, as the original);
	*   - its free members (8D2E80, STAND-IN: not getting out of the way, not on their way by transport, not crushing);
	*   - its state (8A4A20, E2): 0 ALPHA_STRIKE (the target an ENGINEER within AlphaStrikeEngineerDistanceFromStructure of a
	*     structure of its or its allies' (E0) not FS_BASE_DEFENSE nor CIVILIAN_BUILDING; the health / time-to-kill rule:
	*     STAND-IN, not made); 1 RETREAT (op.retreating: STAND-IN, ours); with no hostile attacking a member (its AI's victim
	*     or goal: 88E9D0) 9 DEMOLISH_WALL by the walls' test, else 6 OPEN_TARGET with a target; hostiles that a member can
	*     attack (EngageHostileTargets; 8965F0: getAbleToAttackSpecificObject, STAND-IN for its damage estimate): 4 SIEGE
	*     (STAND-IN: never), 3 CLEANUP (a target, the worth round the middle (strengthAt, STAND-IN) above
	*     CleanupPowerAdvantage), 5 GATHER (UseGatherState, none attacking), else 2 COMBAT; otherwise 6 with a target, 8 IDLE;
	*   - its orders (microOrder = 8C5850): 0 / 6 every free member at the target (those that go to crush it are not free
	*     then); 9 every free member at the wall that blocks the first free member's view (8D33B0; no such member: what
	*     blocked the last one's, as the original's out-parameter); 3 the free members not attacking at the target (STAND-IN);
	*     2 / 5 / 8 none (STAND-IN: the attack move and the units' own targets, as before).
	* orderMember leaves a member of a team in 0 / 3 / 6 / 9 alone; the ARRIVED attack and handleUnits' stuck units are not
	* (this instead). The commands go at once (the original's next frame). RA3_AI_REPORT: each change of state. GGC_DIAG_AIMICRO
	* (prints only): each time it thinks. GGC_RA3_AI_MICRO_STATE_OLD=1, or not rules 4: none of it (not its time either) */
//-------------------------------------------------------------------------------------------------
Bool RA3AIPlayer::microStateNew()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_AI_MICRO_STATE_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

/// OpenCNC (rules 4, E152 12-05, package 8B: claude_docs/aicombat_los_1205.md) the combat states' switches (each unset: the original's
/// way; only while the team micromanagers run, microStateNew)
Bool RA3AIPlayer::microCombatNew() { return r4On(GGC_LOGIC_ENV("GGC_RA3_AI_MICRO_COMBAT_OLD")); }
Bool RA3AIPlayer::microCleanupNew() { return r4On(GGC_LOGIC_ENV("GGC_RA3_AI_MICRO_CLEANUP_OLD")); }
Bool RA3AIPlayer::microSiegeNew() { return r4On(GGC_LOGIC_ENV("GGC_RA3_AI_MICRO_SIEGE_OLD")); }
Bool RA3AIPlayer::microGatherNew() { return r4On(GGC_LOGIC_ENV("GGC_RA3_AI_MICRO_GATHER_OLD")); }
Bool RA3AIPlayer::microAlphaNew() { return r4On(GGC_LOGIC_ENV("GGC_RA3_AI_MICRO_ALPHA_OLD")); }
Bool RA3AIPlayer::microAdvantageNew() { return r4On(GGC_LOGIC_ENV("GGC_RA3_AI_MICRO_ADVANTAGE_OLD")); }
Bool RA3AIPlayer::microQueryNew() { return r4On(GGC_LOGIC_ENV("GGC_RA3_AI_MICRO_QUERY_OLD")); }

Int RA3AIPlayer::teamStateOf( ObjectID id, UnsignedInt *seen ) const
{
	for (const Operation &op : m_ops)
		for (const Team &t : op.teams)
			if (std::find(t.members.begin(), t.members.end(), id) != t.members.end())
			{
				if (seen != nullptr)
					*seen = t.micro.seenStates;
				return t.micro.state;
			}
	return -1;
}

const char *RA3AI::teamMicroStateOf(const Object *unit, UnsignedInt *seen)
{
	if (seen != nullptr)
		*seen = 0;
	if (unit == nullptr)
		return "";
	for (RA3AIPlayer *p : RA3AIPlayer::livePlayers())
	{
		const Int s = p->teamStateOf(unit->getID(), seen);
		if (s >= 0)
			return microStateName(s);
	}
	return "";
}

const char *RA3AI::microStateNameOf(Int state)
{
	return microStateName(state);
}

Int RA3AIPlayer::teamMicroState( size_t i, ObjectID id ) const
{
	if (i >= m_ops.size())
		return -1;
	for (const Team &t : m_ops[i].teams)
		if (std::find(t.members.begin(), t.members.end(), id) != t.members.end())
			return t.micro.state;
	return -1;
}

Bool RA3AIPlayer::viewBlockedByWall( Object *m, Object *x, Object **blocker ) const
{
	static const KindNamed wallPiece("WALL_PIECE");
	// 8963A0: 6A01A0 (from its position to x's); the blocker, whatever it is, written out; TRUE: an enemy's WALL_PIECE
	ObjectID id = INVALID_ID;
	if (!RA3AI::attackViewBlocked(m, *m->getPosition(), x, *x->getPosition(), &id) || id == INVALID_ID)
		return FALSE;
	Object *w = TheGameLogic->findObjectByID(id);
	*blocker = w;
	return w != nullptr && wallPiece.of(w) && w->getTeam() != nullptr && m_player->getRelationship(w->getTeam()) == ENEMIES;
}

Int RA3AIPlayer::microOrder( Team &t, const RA3AI::MicroDef &micro, Object *m, Object *target, Int flag )
{
	static const Int doNotAttack = RA3WeaponStatuses::statusIndex("SKIRMISH_AI_DO_NOT_ATTACK");
	static const KindNamed dontMulti("SKIRMISH_AI_DONT_MULTI_TARGET"), crate("CRATE");
	AIUpdateInterface *ai = m->getAI();
	if (target == nullptr || ai == nullptr || RA3WeaponStatuses::isOn(target, doNotAttack))
		return FALSE;
	TeamMicro &ms = t.micro;
	// (SKIRMISH_AI_DONT_MULTI_TARGET: not when another such member has it)
	if (dontMulti.of(m))
		for (const std::pair<const ObjectID, TeamMicro::Assigned> &a : ms.assigned)
			if (a.first != m->getID() && a.second.target == target->getID())
				if (const Object *o = TheGameLogic->findObjectByID(a.first))
					if (dontMulti.of(o))
						return FALSE;
	// its target, until when (TimeToKeepTarget: no random number when the two are the same; STAND-IN: the logic's)
	const UnsignedInt now = TheGameLogic->getFrame();
	const Real keep = micro.keepTargetMin == micro.keepTargetMax ? micro.keepTargetMax
	                  : GameLogicRandomValueReal(micro.keepTargetMin, micro.keepTargetMax);
	ms.assigned[m->getID()] = {target->getID(), now + static_cast<UnsignedInt>(static_cast<Int>(keep * 15.0f)), FALSE};
	Object *cur = ai->getGoalObject();
	if (cur == nullptr)
		cur = ai->getCurrentVictim();
	// (the same order this frame already: not again; recorded for mayOrder)
	auto send = [&](Int cmd) -> Bool
	{
		auto it = m_lastOrder.find(m->getID());
		if (it != m_lastOrder.end() && it->second.cmd == cmd && it->second.obj == target->getID() && it->second.frame == now)
			return FALSE;
		LastOrder n;
		n.cmd = cmd;
		n.obj = target->getID();
		n.pos = *target->getPosition();
		n.frame = now;
		n.unitPos = *m->getPosition();
		n.quietUntil = 0;
		m_lastOrder[m->getID()] = n;
		return TRUE;
	};
	// Crush, it can crush it (888560), not flag 1: there (532; TargetDuringCrush not imported: never the attack), crushing
	if (micro.crush && flag != 1 && m->canCrushOrSquish(target, TEST_CRUSH_ONLY))
	{
		Coord3D go = *target->getPosition();
		if (send(AICMD_MOVE_TO_POSITION))
			RA3Orders::aiMoveToPosition(ai, RA3Orders::ORIGIN_AI_PLAYER, &go, CMD_FROM_AI);
		ms.assigned[m->getID()] = {target->getID(), 0, TRUE};
		return 2;    // (E152 12-05, R43C-10) 8C5850's 2: it goes to crush it
	}
	if (cur == target)
		return FALSE;
	ContainModuleInterface *c = target->getContain();
	if (c != nullptr && c->isValidContainerFor(m, TRUE))
	{
		// 528: get in (an engineer's capture, a garrison)
		if (send(AICMD_ENTER))
			RA3Orders::aiEnter(ai, RA3Orders::ORIGIN_AI_PLAYER, target, CMD_FROM_AI);
	}
	else if (crate.of(target))
	{
		// 529: pick it up (STAND-IN: a move there)
		Coord3D go = *target->getPosition();
		if (send(AICMD_MOVE_TO_POSITION))
			RA3Orders::aiMoveToPosition(ai, RA3Orders::ORIGIN_AI_PLAYER, &go, CMD_FROM_AI);
	}
	else if (m->getAbleToAttackSpecificObject(ATTACK_NEW_TARGET, target, CMD_FROM_AI) != ATTACKRESULT_NOT_POSSIBLE)
	{
		// 525: attack it (not forced; Gate_or3 2 / 3: STAND-IN getAbleToAttackSpecificObject)
		if (send(AICMD_ATTACK_OBJECT))
			RA3Orders::aiAttackObject(ai, RA3Orders::ORIGIN_AI_PLAYER, target, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
	}
	// OpenCNC (rules 4, E152 12-05, package 8B; R43C-10, E2 ms32.asm) 8C5850's answer: 3 it gets in (528), 5 it picks it up (529), 1 the
	// attack branch (sent or not)
	return (c != nullptr && c->isValidContainerFor(m, TRUE)) ? 3 : crate.of(target) ? 5 : 1;
}

void RA3AIPlayer::updateTeamMicro( size_t i, Team &t )
{
	Operation &op = m_ops[i];
	const RA3AI::StateDef &st = *m_personality->strategicStates[op.state];
	const RA3AI::TacticDef &tac = st.tactics[op.tactic];
	if (tac.kind == RA3AI::TK_NULL || t.def < 0 || t.def >= static_cast<Int>(tac.teams.size()) || !t.fights)
		return;
	const RA3AI::MicroDef *micro = tac.teams[t.def].micro;
	if (micro != nullptr && micro->harvesterManager && teamMovesAsOriginal())
		dodgeWithMiners(t, *micro);
	if (micro == nullptr || micro->harvesterManager || t.members.empty())
		return;
	TeamMicro &ms = t.micro;
	// 8D98D0: the time (STAND-IN: 1 / 15 s a frame, the game's speed 1)
	ms.acc += 1.0f / 15.0f;
	if (!(micro->updateTime <= ms.acc))
		return;
	ms.acc = 0.0f;
	const UnsignedInt now = TheGameLogic->getFrame();
	static const Bool diag = getenv("GGC_DIAG_AIMICRO") != nullptr;	// (prints only)
	static const KindNamed wallPiece("WALL_PIECE"), wallHub("WALL_HUB"), wallSegment("WALL_SEGMENT"), harvester("HARVESTER"),
	                       engineer("ENGINEER"), structure("STRUCTURE"), garrison("GARRISON"), baseDefense("FS_BASE_DEFENSE"),
	                       crate("CRATE"), civilian("CIVILIAN_BUILDING");
	// (888930's kinds: 8888D0's table)
	static const KindNamed rejected[] = {KindNamed("UNATTACKABLE"), KindNamed("SKIRMISH_AI_DONT_CONSIDER_THREAT"),
	                                     KindNamed("PROJECTILE"), KindNamed("INERT"), KindNamed("DEBRIS"),
	                                     KindNamed("INERT_SHROUD_REVEALER"), KindNamed("HUSK"), KindNamed("WALL_HUB"),
	                                     KindNamed("WALL_SEGMENT"), KindNamed("WALL_PIECE")};
	static const Int unattackable = RA3WeaponStatuses::statusIndex("UNATTACKABLE");
	static const Int enclosed = RA3WeaponStatuses::statusIndex("ENCLOSED");
	static const Int doNotAttack = RA3WeaponStatuses::statusIndex("SKIRMISH_AI_DO_NOT_ATTACK");
	const char *me = TheNameKeyGenerator->keyToName(m_player->getPlayerNameKey()).str();
	// its members (alive, not inside something; t.members' order)
	std::vector<Object *> members;
	for (ObjectID id : t.members)
		if (Object *o = TheGameLogic->findObjectByID(id))
			if (!o->isEffectivelyDead() && o->getContainedBy() == nullptr && o->getAI() != nullptr)
				members.push_back(o);
	// the operation's target (+0x14): the object (what it is inside), else the place
	Object *tacticalRaw = op.target != INVALID_ID ? TheGameLogic->findObjectByID(op.target) : nullptr;
	Object *tactical = tacticalRaw;
	if (tactical != nullptr && tactical->getContainedBy() != nullptr)
		tactical = tactical->getContainedBy();
	// OpenCNC (rules 4, E152 12-05, package 8B: claude_docs/aicombat_los_1205.md; r43_result_C 2-(a)..(h), r43_result_C-cont 7) the
	// combat states' switches; the army (+0x1EC) when one of them reads it
	const Bool query = microQueryNew(), combat = microCombatNew(), cleanup = microCleanupNew(), siege = microSiegeNew(),
			   gather = microGatherNew(), alphaNew = microAlphaNew(), advNew = microAdvantageNew();
	const Bool armyOn = combat || alphaNew || advNew;
	// 888930: a target it may consider
	auto considered = [&](Object *o) -> Bool
	{
		if (RA3WeaponStatuses::isOn(o, unattackable) || RA3WeaponStatuses::isOn(o, enclosed) || o->getContainedBy() != nullptr)
			return FALSE;
		for (const KindNamed &k : rejected)
			if (k.of(o))
				return FALSE;
		// (a GARRISON without anyone in it: not; an FS_BASE_DEFENSE once there is a target and Sched_anyPending: STAND-IN, let
		// through)
		// OpenCNC (rules 4, E152 12-05, package 8B; R43C-8, E1 + E2; GGC_RA3_AI_MICRO_QUERY_OLD) a slaved one (+0x38C: STAND-IN its
		// SlavedUpdate's slaver) not; an FS_BASE_DEFENSE once there is a target and it is disabled at all (Sched_anyPending, 4D7100: the
		// disabled mask's first word) not
		if (query && (slaverOf(o) != INVALID_ID || (ms.target != INVALID_ID && baseDefense.of(o) && o->isDisabled())))
			return FALSE;
		if (garrison.of(o))
			return o->getContain() != nullptr && o->getContain()->getContainCount() > 0;
		return TRUE;
	};
	// 8826E0: one more than 35 above it (neither in the air): a way there (6AF940)
	auto reachable = [&](Object *m, Object *o) -> Bool
	{
		if (o->getPosition()->z - m->getPosition()->z <= 35.0f || m->isAirborneTarget() || o->isAirborneTarget())
			return TRUE;
		RA3Pathfinder *pf = RA3Pathfinder::get();
		return pf == nullptr || pf->ra3QuickReach("aimicro", m, m->getAI()->getPathfindLocoProps(), m->getPosition(), o->getPosition());
	};
	MicroDps conquer;
	// 8886D0: a member does damage to it (86E880 > 0), can get in, or pick it up
	auto canEnter = [](Object *m, Object *o) -> Bool
	{
		ContainModuleInterface *c = o->getContain();
		return c != nullptr && c->isValidContainerFor(m, TRUE);
	};
	auto attackable = [&](Object *o) -> Bool
	{
		if (RA3WeaponStatuses::isOn(o, doNotAttack))
			return FALSE;
		for (Object *m : members)
			if ((crate.of(o) && !m->isAirborneTarget()) || canEnter(m, o) ||
			    (microTargetNew() ? conquer.dps(m, o) > 0.0f
			                      : m->getAbleToAttackSpecificObject(ATTACK_NEW_TARGET, o, CMD_FROM_AI) != ATTACKRESULT_NOT_POSSIBLE))
				return TRUE;
		return FALSE;
	};
	auto addOnce = [](std::vector<Object *> &list, Object *o)
	{
		if (std::find(list.begin(), list.end(), o) == list.end())
			list.push_back(o);
	};
	// 8C6780: round each member
	std::vector<Object *> hostiles, passives;
	ms.wallsSeen = FALSE;
	ms.tacticalInRange = FALSE;
	ms.target = INVALID_ID;
	const UnsignedInt bonusFrames = static_cast<UnsignedInt>(static_cast<Int>(micro->tempBonusTime * 15.0f));
	// (E152) the team's middle for the army (STAND-IN: this time's, made here as 8CDA90 makes it below)
	Coord3D middle = {0.0f, 0.0f, 0.0f};
	if (armyOn && !members.empty())
	{
		for (Object *m : members)
		{
			middle.x += m->getPosition()->x;
			middle.y += m->getPosition()->y;
			middle.z += m->getPosition()->z;
		}
		middle.x /= static_cast<Real>(members.size());
		middle.y /= static_cast<Real>(members.size());
		middle.z /= static_cast<Real>(members.size());
	}
	ms.army.clear();
	for (Object *m : members)
	{
		if (now > ms.bonusFrame + bonusFrames)
			ms.bonus = 1.0f;
		if (ms.state == 1 && micro->retreatBonus > ms.bonus)
		{
			ms.bonus = micro->retreatBonus;
			ms.bonusFrame = now;
		}
		else if (ms.state == 5 && micro->gatherBonus > ms.bonus)
		{
			ms.bonus = micro->gatherBonus;
			ms.bonusFrame = now;
		}
		const Real r = m->getVisionRange() * micro->searchMultiplier * ms.bonus;
		Bool sawEnemy = FALSE;    // (E152) its query found an enemy (the army)
		const Coord3D &at = *m->getPosition();
		// the enemy that hit it in the last 5 s, wherever it is (7188A0; STAND-IN: its body's last damage)
		const BodyModuleInterface *body = m->getBodyModule();
		const UnsignedInt *hitAt = body != nullptr ? body->getLastDamageTimestamp() : nullptr;
		const DamageInfo *hit = body != nullptr ? body->getLastDamageInfo() : nullptr;
		if (hitAt != nullptr && hit != nullptr && *hitAt > 0 && *hitAt + 75 >= now)
			if (Object *by = TheGameLogic->findObjectByID(hit->in.m_sourceID))
				if (!by->isEffectivelyDead() && by->getTeam() != nullptr && m_player->getRelationship(by->getTeam()) == ENEMIES &&
				    considered(by) && reachable(m, by))
					addOnce(hostiles, by);
		for (const Seen *s : m_foes)
		{
			Object *o = s->obj;
			if (o->isEffectivelyDead())
				continue;
			const Real dx = o->getPosition()->x - at.x, dy = o->getPosition()->y - at.y;
			// OpenCNC (rules 4, E152 12-05, package 8B; R43C-8, E2; GGC_RA3_AI_MICRO_QUERY_OLD) 8C6780's query: the flat distance with the
			// enemy's bounding circle (9970F0's kind 1: 9946B0), only what its player sees (C202E4, script condition 95's filter: STAND-IN
			// its shroud status for the player)
			const Real rq = query ? r + o->getGeometryInfo().getBoundingCircleRadius() : r;
			if (dx * dx + dy * dy > rq * rq)
				continue;
			if (query && o->getShroudedStatus(m_player->getPlayerIndex()) != OBJECTSHROUD_CLEAR)
				continue;
			sawEnemy = TRUE;
			if (wallPiece.of(o) || wallHub.of(o) || wallSegment.of(o))
			{
				ms.wallsSeen = TRUE;
				continue;
			}
			if (!considered(o) || !reachable(m, o))
				continue;
			if (harvester.of(o) || engineer.of(o) || (structure.of(o) && !garrison.of(o) && !baseDefense.of(o)))
				addOnce(passives, o);
			else
				addOnce(hostiles, o);
		}
		// the operation's target in its circle (only until one member has it)
		if (!ms.tacticalInRange)
		{
			if (tactical != nullptr)
			{
				const Real dx = tactical->getPosition()->x - at.x, dy = tactical->getPosition()->y - at.y;
				if (dx * dx + dy * dy < r * r)
				{
					if (micro->engageTactical && attackable(tactical))
						ms.target = tactical->getID();
					ms.tacticalInRange = TRUE;
				}
			}
			else
			{
				const Real dx = op.at.x - at.x, dy = op.at.y - at.y, dz = op.at.z - at.z;
				if (dx * dx + dy * dy + dz * dz < r * r)
					ms.tacticalInRange = TRUE;
			}
		}
		// (E152, 8C6DBB-8C6E29, E2) the army: a member whose query found an enemy, or within MaxDistanceFromTeamToIncludeInArmy (3D) of
		// the team's middle
		if (armyOn && (sawEnemy || dist3(*m->getPosition(), middle) <= micro->armyDistance * micro->armyDistance))
			ms.army.push_back(m->getID());
	}
	// 8CDA90: the team's middle; the passive target nearest it
	Coord3D center = {0.0f, 0.0f, 0.0f};
	for (Object *m : members)
	{
		center.x += m->getPosition()->x;
		center.y += m->getPosition()->y;
		center.z += m->getPosition()->z;
	}
	if (!members.empty())
	{
		center.x /= static_cast<Real>(members.size());
		center.y /= static_cast<Real>(members.size());
		center.z /= static_cast<Real>(members.size());
	}
	Coord3D home;
	const Bool haveHome = baseCenter(home);
	auto ignored = [&](const Object *o) -> Bool
	{
		if (!micro->ignoreTargets.isSet() || !micro->ignoreTargets.matches(o, m_player))
			return FALSE;
		return !(haveHome && distance2(home, *o->getPosition()) <= micro->ignoreBaseDistance * micro->ignoreBaseDistance);
	};
	if (ms.target == INVALID_ID && micro->engagePassive)
	{
		Object *best = nullptr;
		Real bestD = 0.0f;
		for (Object *o : passives)
		{
			const Real dx = o->getPosition()->x - center.x, dy = o->getPosition()->y - center.y, dz = o->getPosition()->z - center.z;
			const Real d = dx * dx + dy * dy + dz * dz;
			if ((best == nullptr || d < bestD) && attackable(o) && !ignored(o))
			{
				best = o;
				bestD = d;
			}
		}
		if (best != nullptr)
			ms.target = best->getID();
	}
	ms.hostiles = !hostiles.empty();
	// (E152, 8C6EB3-8C6EFD / 8B8C4B-8B8C74, E2) the hostile targets' mean place (+0x1B0) and longest current weapon range (+0x258)
	ms.hostileCenter.x = ms.hostileCenter.y = ms.hostileCenter.z = 0.0f;
	ms.maxHostileRange = 0.0f;
	if (siege || gather)
	{
		for (Object *h : hostiles)
		{
			ms.hostileCenter.x += h->getPosition()->x;
			ms.hostileCenter.y += h->getPosition()->y;
			ms.hostileCenter.z += h->getPosition()->z;
			if (const Weapon *w = h->getCurrentWeapon())
				ms.maxHostileRange = std::max(ms.maxHostileRange, w->getAttackRange(h));
		}
		if (!hostiles.empty())
		{
			ms.hostileCenter.x /= static_cast<Real>(hostiles.size());
			ms.hostileCenter.y /= static_cast<Real>(hostiles.size());
			ms.hostileCenter.z /= static_cast<Real>(hostiles.size());
		}
	}
	// the walls' test (8A4CB0: the free members of the last time; only with walls seen, else the last result kept)
	RA3Pathfinder *pf = RA3Pathfinder::get();
	if (ms.wallsSeen)
	{
		Object *x = ms.target != INVALID_ID ? TheGameLogic->findObjectByID(ms.target) : tacticalRaw;
		ms.wallTest = x != nullptr ? x->getID() : INVALID_ID;
		ms.wallObstacle = FALSE;
		if (x != nullptr)
		{
			std::vector<Object *> freeMembers;
			for (ObjectID id : ms.idle)
				if (Object *m = TheGameLogic->findObjectByID(id))
					if (!m->isEffectivelyDead())
						freeMembers.push_back(m);
			if (freeMembers.empty())
				ms.wallTest = INVALID_ID;
			else
			{
				UnsignedInt blocked = 0;
				for (Object *m : freeMembers)
				{
					Object *w = nullptr;
					const Int code = pf != nullptr ? pf->ra3FindChainCode(m, *m->getPosition(), *x->getPosition()) : -1;
					if (code == 1 && viewBlockedByWall(m, x, &w))
						++blocked;
					if (diag)
					{
						// (prints only) each free member's test: 6AF910's code, the view (6A01A0 again), its current weapon
						ObjectID by = INVALID_ID;
						const Bool view = RA3AI::attackViewBlocked(m, *m->getPosition(), x, *x->getPosition(), &by);
						const Object *b = by != INVALID_ID ? TheGameLogic->findObjectByID(by) : nullptr;
						const Weapon *wp = m->getCurrentWeapon();
						fprintf(stderr, "[aimicro]   f%u %u at %.0f %.0f code %d view %d by %u %s weapon %s los %d\n", now, (unsigned)m->getID(),
						    m->getPosition()->x, m->getPosition()->y, code, (int)view, (unsigned)by, b != nullptr ? b->getTemplate()->getName().str() : "-",
						    wp != nullptr ? wp->getName().str() : "-", wp != nullptr ? (int)RA3WeaponTemplate::of(wp->getTemplate()).isRA3AttackNeedsLineOfSight() : -1);
					}
				}
				ms.wallObstacle = static_cast<double>(blocked) > static_cast<double>(freeMembers.size()) * static_cast<double>(micro->blockedToDestroyWalls);
			}
		}
	}
	// 8D2E80: its free members (STAND-IN: not getting out of the way, not on their way by transport, not crushing: a crusher is
	// done once it is idle or its target gone)
	const Bool lifting = op.lift == 1 || op.lift == 2 || op.lift == 4 || op.lift == 5;
	for (auto it = ms.assigned.begin(); it != ms.assigned.end();)
	{
		Object *m = TheGameLogic->findObjectByID(it->first);
		if (m == nullptr || std::find(t.members.begin(), t.members.end(), it->first) == t.members.end())
		{
			it = ms.assigned.erase(it);
			continue;
		}
		if (it->second.crushing)
		{
			const Object *v = TheGameLogic->findObjectByID(it->second.target);
			if (v == nullptr || v->isEffectivelyDead() || m->getAI() == nullptr || m->getAI()->isIdle())
				it->second.crushing = FALSE;
		}
		++it;
	}
	ms.idle.clear();
	const Bool teamMoves = teamMovesAsOriginal();
	for (Object *m : members)
	{
		if (m_dodging.count(m->getID()) || (lifting && std::find(op.lifted.begin(), op.lifted.end(), m->getID()) != op.lifted.end()))
			continue;
		auto a = ms.assigned.find(m->getID());
		if (a != ms.assigned.end() && a->second.crushing)
			continue;
		// OpenCNC (rules 4, E132 12-01; GGC_RA3_AI_POWER_DRAWS_OLD) not while it carries out a power (STAND-IN for the task table's 6 / 7:
		// when the original frees it E0)
		if (powerDriverNew() && RA3AI::usingPower(m))
			continue;
		// (8D2E80: nor one that waits to get into a building)
		static const Int entering = RA3WeaponStatuses::statusIndex("DELAYED_ENTER_STRUCTURE");
		if (teamMoves && (!errandOver(m_player, ms, m) || RA3WeaponStatuses::isOn(m, entering)))
			continue;
		ms.idle.push_back(m->getID());
	}
	// OpenCNC (rules 4, E152 12-05, package 8B) what the combat states read: the free members' longest current weapon range (+0x254,
	// 8D2E80; the weapon template's +0x12E: E0, not left out); where each member was since when (GATHER's "there": STAND-IN for
	// 8ACB40's record); the army as objects; the damage rates and times to kill (one think's cache)
	ms.maxIdleRange = 0.0f;
	if (siege)
		for (ObjectID id : ms.idle)
			if (Object *m = TheGameLogic->findObjectByID(id))
				if (const Weapon *w = m->getCurrentWeapon())
					ms.maxIdleRange = std::max(ms.maxIdleRange, w->getAttackRange(m));
	if (gather)
	{
		for (auto it = ms.still.begin(); it != ms.still.end();)
			it = std::find(t.members.begin(), t.members.end(), it->first) == t.members.end() ? ms.still.erase(it) : std::next(it);
		for (Object *m : members)
		{
			auto it = ms.still.find(m->getID());
			if (it == ms.still.end() || distance2(it->second.pos, *m->getPosition()) > micro->unitIdleDistance * micro->unitIdleDistance)
				ms.still[m->getID()] = {*m->getPosition(), now};
		}
	}
	std::vector<Object *> armyObjs;
	for (ObjectID id : ms.army)
		if (Object *o = TheGameLogic->findObjectByID(id))
			armyObjs.push_back(o);
	// (8A4DB0's first half, 8968D0) a living crusher of the team has it
	auto crushedBy = [&](const Object *h) -> Bool
	{
		for (const std::pair<const ObjectID, TeamMicro::Assigned> &a : ms.assigned)
			if (a.second.crushing && a.second.target == h->getID())
				if (const Object *c = TheGameLogic->findObjectByID(a.first))
					if (!c->isEffectivelyDead())
						return TRUE;
		return FALSE;
	};
	// (8CDF20's B(m), E0: STAND-IN it attacks something and its current weapon's clip is not empty, ClipSize > 1)
	auto clipBusy = [&](Object *m) -> Bool
	{
		const Weapon *w = m->getCurrentWeapon();
		return m->getAI() != nullptr && m->getAI()->getCurrentVictim() != nullptr && w != nullptr && w->getClipSize() > 1 &&
			   w->getRemainingAmmo() > 0;
	};
	// 8A4A20: its state
	Object *target = ms.target != INVALID_ID ? TheGameLogic->findObjectByID(ms.target) : nullptr;
	Bool attacked = FALSE;	// (88E9D0: a hostile's AI has one of its members for its victim or goal)
	for (size_t k = 0; k < hostiles.size() && !attacked; ++k)
	{
		AIUpdateInterface *hai = hostiles[k]->getAI();
		if (hai == nullptr)
			continue;
		const Object *victim = hai->getCurrentVictim();
		const Object *goal = hai->getGoalObject();
		for (Object *m : members)
			attacked = attacked || m == victim || m == goal;
	}
	Bool alpha = FALSE;
	if (target != nullptr && engineer.of(target))
		for (const Seen &s : m_seen)
			if ((s.relation == 8 || s.relation == 1) && structure.of(s.obj) && !baseDefense.of(s.obj) && !civilian.of(s.obj) &&
				distance2(*s.obj->getPosition(), *target->getPosition()) <=
					(micro->alphaEngineerDistance + (alphaNew ? s.obj->getGeometryInfo().getBoundingCircleRadius() : 0.0f)) *
					(micro->alphaEngineerDistance + (alphaNew ? s.obj->getGeometryInfo().getBoundingCircleRadius() : 0.0f)))
			{
				alpha = TRUE;
				break;
			}
	// OpenCNC (rules 4, E152 12-05, package 8B; R43C-5, E2 8A4A42-8A4B80 + E1; GGC_RA3_AI_MICRO_ALPHA_OLD) the engineer rule above with
	// the structure's bounding circle (the query's kind 1); the health rule: the target's health ratio <= AlphaStrikeTargetHealthPct,
	// that ratio x the army's time to kill it (86EDC0) < AlphaStrikeTargetTimeToKill, and a member within its current weapon's range
	// of it (Call_or292: STAND-IN Weapon::isWithinAttackRange) or flat nearer than 100 (851670); both before RETREAT and the attacked
	// test (it strikes while hit)
	if (alphaNew && !alpha && target != nullptr)
	{
		const BodyModuleInterface *tb = target->getBodyModule();
		const Real ratio = tb != nullptr && tb->getMaxHealth() > 0.0f ? tb->getHealth() / tb->getMaxHealth() : 1.0f;
		if (ratio <= micro->alphaHealth && ratio * conquer.timeToKill(armyObjs, target) < micro->alphaTimeToKill)
			for (Object *m : members)
			{
				const Weapon *w = m->getCurrentWeapon();
				if ((w != nullptr && w->isWithinAttackRange(m, target)) ||
					distance2(*m->getPosition(), *target->getPosition()) < 100.0f * 100.0f)
				{
					alpha = TRUE;
					break;
				}
			}
	}
	// (+0x23C, 8CDDAF: the hostiles' time to destroy the army over the army's to destroy them)
	const auto strengthNow = [&]() -> Real
	{
		std::vector<Object *> foes;
		for (Object *h : hostiles)
			if (!(h->isAirborneTarget() && !hitsGround(h)))
				foes.push_back(h);
		const Real down = conquer.timeToKillAll(armyObjs, foes);
		return down > 0.0f ? conquer.timeToKillAll(foes, armyObjs) / down : FLT_MAX;
	};
	Int state = 8;
	if (alpha)
		state = 0;
	else if (teamMoves ? fallsBack(ms, *micro, hostiles, center, strengthNow()) : op.retreating)
		state = 1;
	else if (!attacked && ms.wallObstacle)
		state = 9;
	else if (!attacked && target != nullptr)
		state = 6;
	else if (ms.hostiles)
	{
		Bool able = FALSE;	// (8965F0)
		for (size_t k = 0; k < hostiles.size() && micro->engageHostile && !able; ++k)
			if (!ignored(hostiles[k]))
				for (Object *m : members)
					// (E152, R43C-1; GGC_RA3_AI_MICRO_COMBAT_OLD) 8965F0 by the damage rate (86E880 > 0)
					if (combat ? conquer.dps(m, hostiles[k]) > 0.0f
							   : m->getAbleToAttackSpecificObject(ATTACK_NEW_TARGET, hostiles[k], CMD_FROM_AI) != ATTACKRESULT_NOT_POSSIBLE)
					{
						able = TRUE;
						break;
					}
		if (able)
		{
			Real mine = 0.0f, theirs = 0.0f;
			strengthAt(center, RETREAT_RADIUS, mine, theirs);
			const Real advantage = theirs > 0.0f ? mine / theirs : FLT_MAX;
			// OpenCNC (rules 4, E152 12-05, package 8B; R43C-6, E2 8CDDAF-8CDE7B; GGC_RA3_AI_MICRO_ADVANTAGE_OLD) +0x23C: the hostiles' time
			// to kill the army over the army's to kill them (86F030; the hostiles in the air that cannot attack the ground left out:
			// STAND-IN none of their weapons against the ground; a divisor <= 0: no end). (R43C-3, E1 + E2 8A4C03-8A4C2E;
			// GGC_RA3_AI_MICRO_SIEGE_OLD) SIEGE before CLEANUP: CanUseSiegeState, no hostile attacking a member, SiegeWeaponBuffer x the
			// hostiles' longest range < the free members' longest
			Real strength = advantage;
			if (advNew)
			{
				std::vector<Object *> foes;
				for (Object *h : hostiles)
					if (!(h->isAirborneTarget() && !hitsGround(h)))
						foes.push_back(h);
				const Real down = conquer.timeToKillAll(armyObjs, foes);
				strength = down > 0.0f ? conquer.timeToKillAll(foes, armyObjs) / down : FLT_MAX;
			}
			static const Bool diag8b = getenv("GGC_DIAG_AIMICRO") != nullptr;	// (prints only)
			if (diag8b)
				fprintf(stderr, "[aimicro8b] f%u %s %s strength %.2f worth %.2f idle range %.0f hostile range %.0f army %d attacked %d target %d\n",
						now, me, st.name, strength, advantage, ms.maxIdleRange, ms.maxHostileRange, (int)armyObjs.size(), (int)attacked,
						(int)(target != nullptr));
			if (siege && micro->canSiege && !attacked && micro->siegeBuffer * ms.maxHostileRange < ms.maxIdleRange)
				state = 4;
			else if (target != nullptr && strength > micro->cleanupAdvantage)
				state = 3;
			else if (micro->useGather && !attacked)
				state = 5;
			else
				state = 2;
		}
		else
			state = target != nullptr ? 6 : 8;
	}
	// (E152) when it went into its state (87FA70's +0x288), the states it has been in (scenarios' teamseen)
	if (state != ms.state)
		ms.stateSince = now;
	ms.seenStates |= 1u << state;
	ms.prevState = ms.state;
	ms.state = state;
	// OpenCNC (rules 4, E132 12-01, the computer's powers package; GGC_RA3_AI_POWER_DRAWS_OLD) its hostile targets kept (the powers,
	// the player's powers read them); its powers (8CE590: every state's handler runs it before its orders, r43_result_C (a))
	ms.hostileIds.clear();
	for (Object *h : hostiles)
		ms.hostileIds.push_back(h->getID());
	if (teamMoves && state != 0)
		dodgeThreats(ms, *micro);
	if (powerDriverNew() && micro->useSpecialPowers)
		microPowers(i, t, *micro, members, hostiles, center);
	// (8D8990, 8D31B0, 8D31E0, 8D3250, 8D3330, 8D32C0, 8D32E0, 8D33B0: each state's, before its own orders)
	if (teamMoves && state != 0)
	{
		using namespace RA3GlobalSettings1C;
		if (state == 1)
			fallBack(t, *micro, center);
		if (state == 2 || state == 3)
			clearGarrisons(t, *micro, hostiles);
		if (micro->enterBaseDefenses && (state == 2 || state == 4 || state == 5 || (state == 8 && micro->enterBaseDefensesWhenIdle)))
			enterBuildings(t, *micro, playerObjectSet(m_player->getPlayerIndex(), SET_BASE_DEFENSES));
		if (micro->enterGarrisons && (state == 2 || state == 4 || state == 5))
			enterBuildings(t, *micro, globalObjectSet(SET_GARRISONS));
		sendInjured(ms, *micro);
	}
	// OpenCNC (rules 4, E152 12-05, package 8B: claude_docs/aicombat_los_1205.md; r43_result_C 2-(a), E1 + E2) the combat states' orders
	// (each its switch; our dodging, garrisons, the injured and the rest run in handleUnits on their own beat as before: STAND-IN)
	static const KindNamed dontMultiK("SKIRMISH_AI_DONT_MULTI_TARGET"), immobileK("IMMOBILE");
	auto dropCrushers = [&](const std::vector<ObjectID> &crushers)    // (8A4E80)
	{
		for (ObjectID id : crushers)
			ms.idle.erase(std::remove(ms.idle.begin(), ms.idle.end(), id), ms.idle.end());
	};
	// (8D5D90, R43C-1; GGC_RA3_AI_MICRO_COMBAT_OLD) the entries: the hostile targets no living crusher has and not ignored, each with its
	// time to kill the army (86F030({h}, army)); each free member (+0x1BC order) whose kept target (TimeToKeepTarget) is gone, dead or
	// due: over the entries it may attack (a GARRISON with a primary: one inside POSSIBLE at it; an IMMOBILE one: POSSIBLE itself;
	// SKIRMISH_AI_DONT_MULTI_TARGET: an entry another such member has is passed, the entry's flag), the score = its time to kill h x h's
	// threat, x OutOfRangePenalty when it has SkirmishAIInformation and a weapon and h is beyond its current weapon's range (3D), x a
	// draw in 1 / (1 + x) .. 1 + x (RandomTargetScoreModifier x > 0, 600B10: the logic's), DoesSecondaryDamage's factor not made (E0);
	// the least, a tie to the one flat nearer the team's middle, the first taken anyway; 8C5850 at it (2: a crusher, out of the free)
	auto combatOrders = [&]()
	{
		struct Entry
		{
			Object *h;
			Real threat;
			Int flag;
		};
		std::vector<Entry> entries;
		for (Object *h : hostiles)
			if (!crushedBy(h) && !ignored(h))
				entries.push_back({h, conquer.timeToKillAll(std::vector<Object *>(1, h), armyObjs), 2});
		if (entries.empty())
			return;
		std::vector<ObjectID> crushers;
		const std::vector<ObjectID> idle = ms.idle;
		for (ObjectID id : idle)
		{
			Object *m = TheGameLogic->findObjectByID(id);
			if (m == nullptr || m->getAI() == nullptr)
				continue;
			auto kept = ms.assigned.find(id);
			if (kept != ms.assigned.end())
			{
				const Object *v = TheGameLogic->findObjectByID(kept->second.target);
				if (v != nullptr && !v->isEffectivelyDead() && now < kept->second.until)
					continue;
			}
			const RA3AI::SkAIInfo &sk = RA3AI::skaiOf(m->getTemplate());
			const Weapon *mw = m->getCurrentWeapon();
			const Real range = mw != nullptr ? mw->getAttackRange(m) : 0.0f;
			const Object *cur = m->getAI()->getCurrentVictim();
			if (cur == nullptr && kept != ms.assigned.end())
				cur = TheGameLogic->findObjectByID(kept->second.target);
			ContainModuleInterface *mc = m->getContain();
			Int best = -1;
			Real bestS = 0.0f, bestD = 0.0f;
			for (size_t k = 0; k < entries.size(); ++k)
			{
				Entry &en = entries[k];
				if (garrison.of(m) && mc != nullptr)
				{
					Bool any = FALSE;
					if (const ContainedItemsList *items = mc->getContainedItemsList())
						for (Object *p : *items)
							any = any || p->getAbleToAttackSpecificObject(ATTACK_NEW_TARGET, en.h, CMD_FROM_AI) == ATTACKRESULT_POSSIBLE;
					if (!any)
						continue;
				}
				else if (immobileK.of(m) && m->getAbleToAttackSpecificObject(ATTACK_NEW_TARGET, en.h, CMD_FROM_AI) != ATTACKRESULT_POSSIBLE)
					continue;
				if (dontMultiK.of(m) && cur != en.h)
				{
					if (en.flag == 1)
						continue;
					if (en.flag == 2)
					{
						en.flag = 0;
						for (const std::pair<const ObjectID, TeamMicro::Assigned> &a : ms.assigned)
							if (a.first != id && a.second.target == en.h->getID())
								if (const Object *o = TheGameLogic->findObjectByID(a.first))
									if (!o->isEffectivelyDead() && dontMultiK.of(o))
										en.flag = 1;
						if (en.flag == 1)
							continue;
					}
				}
				Real sc = conquer.timeToKillAll(std::vector<Object *>(1, m), std::vector<Object *>(1, en.h)) * en.threat;
				if (sk.present && mw != nullptr && dist3(*m->getPosition(), *en.h->getPosition()) > range * range)
					sc *= sk.outOfRangePenalty;
				if (micro->randomScore > 0.0f)
					sc *= GameLogicRandomValueReal(1.0f / (1.0f + micro->randomScore), 1.0f + micro->randomScore);
				const Real dh = distance2(*en.h->getPosition(), center);
				if (best < 0 || sc < bestS || (sc == bestS && dh < bestD))
				{
					best = static_cast<Int>(k);
					bestS = sc;
					bestD = dh;
				}
			}
			if (best < 0)
				continue;
			const Int r = microOrder(t, *micro, m, entries[best].h, 0);
			if (r == 2)
				crushers.push_back(id);
			if (dontMultiK.of(m) && r != 0)
				entries[best].flag = 1;
		}
		dropCrushers(crushers);
	};
	// (8CDF20, R43C-2; GGC_RA3_AI_MICRO_CLEANUP_OLD) each hostile target (no living crusher on it, not ignored), in the list's order:
	// the free members at it with B(m) are its group; while the group's time to kill it is not below its time to kill the group (896470),
	// the free member not sent yet, not B(m), able to attack it (POSSIBLE / POSSIBLE_AFTER_MOVING) with the highest damage rate goes
	// (8C5850); none such: no more orders this time (the original returns at once: the rest of the targets and members, and 8A4E80,
	// left). All done: the free members not sent and not B(m) at the target (+0x238)
	auto cleanupOrders = [&]()
	{
		std::vector<Object *> idleObjs;
		for (ObjectID id : ms.idle)
			if (Object *m = TheGameLogic->findObjectByID(id))
				if (m->getAI() != nullptr)
					idleObjs.push_back(m);
		std::vector<Object *> sent;
		std::vector<ObjectID> crushers;
		for (Object *h : hostiles)
		{
			if (crushedBy(h) || ignored(h))
				continue;
			std::vector<Object *> group;
			for (Object *m : idleObjs)
				if (m->getAI()->getCurrentVictim() == h && clipBusy(m))
					group.push_back(m);
			const std::vector<Object *> one(1, h);
			while (!(conquer.timeToKillAll(group, one) < conquer.timeToKillAll(one, group)))
			{
				Object *pick = nullptr;
				Real most = 0.0f;
				for (Object *m : idleObjs)
				{
					if (std::find(sent.begin(), sent.end(), m) != sent.end() || clipBusy(m))
						continue;
					const CanAttackResult can = m->getAbleToAttackSpecificObject(ATTACK_NEW_TARGET, h, CMD_FROM_AI);
					if (can != ATTACKRESULT_POSSIBLE && can != ATTACKRESULT_POSSIBLE_AFTER_MOVING)
						continue;
					const Real d = conquer.dps(m, h);
					if (pick == nullptr || d > most)
					{
						pick = m;
						most = d;
					}
				}
				if (pick == nullptr)
					return;
				if (microOrder(t, *micro, pick, h, 0) == 2)
					crushers.push_back(pick->getID());
				group.push_back(pick);
				sent.push_back(pick);
			}
		}
		for (Object *m : idleObjs)
			if (std::find(sent.begin(), sent.end(), m) == sent.end() && !clipBusy(m))
				if (microOrder(t, *micro, m, target, 0) == 2)
					crushers.push_back(m->getID());
		dropCrushers(crushers);
	};
	// (8CE480, R43C-3; GGC_RA3_AI_MICRO_SIEGE_OLD) the hostile target flat nearest the team's middle; each free member not B(m) whose
	// current weapon's range is above SiegeWeaponBuffer x the hostiles' longest at it (8C5850 flag 1: not to crush it)
	auto siegeOrders = [&]()
	{
		Object *n = nullptr;
		Real nd = 0.0f;
		for (Object *h : hostiles)
		{
			const Real d = distance2(*h->getPosition(), center);
			if (n == nullptr || d < nd)
			{
				n = h;
				nd = d;
			}
		}
		if (n == nullptr)
			return;
		for (ObjectID id : ms.idle)
			if (Object *m = TheGameLogic->findObjectByID(id))
				if (m->getAI() != nullptr && !clipBusy(m))
					if (const Weapon *w = m->getCurrentWeapon())
						if (w->getAttackRange(m) > micro->siegeBuffer * ms.maxHostileRange)
							microOrder(t, *micro, m, n, 1);
	};
	// (8ACCD0, R43C-4; GGC_RA3_AI_MICRO_GATHER_OLD) no free member: nothing; just come into GATHER: the free members to 20 % of the way
	// from the team's middle to the hostiles' (the original sends 556 without a 501 first: the computer's last selection moves, a
	// bug, claude_docs/aicombat_los_1205.md; STAND-IN the free members); later, MaxTeamIdleTime since it came in (87FA70) or every free
	// member there (8ACB40: STAND-IN idle, attacking, PARKED_AT_AIRFIELD, or still (within MaxUnitIdleDistanceChange) for more than
	// MaxUnitIdleTime): to the hostiles' middle; the kept targets dropped. The formation move (556, 549DF0's formation): STAND-IN each to
	// the point plus its offset from the team's middle, an ordinary move
	auto gatherOrders = [&]()
	{
		if (ms.idle.empty())
			return;
		static const Int parked = RA3WeaponStatuses::statusIndex("PARKED_AT_AIRFIELD");
		auto moveAll = [&](const Coord3D &to)
		{
			for (ObjectID id : ms.idle)
				if (Object *m = TheGameLogic->findObjectByID(id))
					if (AIUpdateInterface *ai = m->getAI())
					{
						Coord3D go = {to.x + (m->getPosition()->x - center.x), to.y + (m->getPosition()->y - center.y), 0.0f};
						go.z = TheTerrainLogic->getGroundHeight(go.x, go.y);
						RA3Orders::aiMoveToPosition(ai, RA3Orders::ORIGIN_AI_PLAYER, &go, CMD_FROM_AI);
					}
		};
		if (ms.prevState != 5)
		{
			const Coord3D p20 = {center.x + 0.2f * (ms.hostileCenter.x - center.x), center.y + 0.2f * (ms.hostileCenter.y - center.y),
								 center.z + 0.2f * (ms.hostileCenter.z - center.z)};
			moveAll(p20);
		}
		else
		{
			Bool go = now > ms.stateSince + static_cast<UnsignedInt>(static_cast<Int>(micro->maxTeamIdleTime * 15.0f));
			if (!go)
			{
				go = TRUE;
				const UnsignedInt idleFrames = static_cast<UnsignedInt>(static_cast<Int>(micro->unitIdleTime * 15.0f));
				for (ObjectID id : ms.idle)
					if (Object *m = TheGameLogic->findObjectByID(id))
					{
						AIUpdateInterface *ai = m->getAI();
						const auto s = ms.still.find(id);
						const Bool there = ai == nullptr || ai->isIdle() || ai->isAttacking() || RA3WeaponStatuses::isOn(m, parked) ||
										   (s != ms.still.end() && now > s->second.since + idleFrames);
						if (!there)
						{
							go = FALSE;
							break;
						}
					}
			}
			if (go)
				moveAll(ms.hostileCenter);
		}
		ms.assigned.clear();
	};
	// its orders
	Object *wall = nullptr;
	switch (state)
	{
		case 0:
		case 6:
			// 8C5D20: every free member at the target (those that go to crush it: not free any more)
			for (size_t k = 0; k < ms.idle.size();)
			{
				Object *m = TheGameLogic->findObjectByID(ms.idle[k]);
				if (m != nullptr && microOrder(t, *micro, m, target, 0) == 2)
					ms.idle.erase(ms.idle.begin() + k);
				else
					++k;
			}
			break;
		case 9:
		{
			// 8D33B0: the first free member whose view of it an enemy's wall blocks: every free member at that wall
			Object *x = ms.wallTest != INVALID_ID ? TheGameLogic->findObjectByID(ms.wallTest) : nullptr;
			if (x == nullptr)
				break;
			for (ObjectID id : ms.idle)
				if (Object *m = TheGameLogic->findObjectByID(id))
					if (viewBlockedByWall(m, x, &wall))
						break;
			if (wall != nullptr)
				for (ObjectID id : ms.idle)
					if (Object *m = TheGameLogic->findObjectByID(id))
						microOrder(t, *micro, m, wall, 1);
			break;
		}
		case 2:
			// (E152, R43C-1; GGC_RA3_AI_MICRO_COMBAT_OLD) 8D5D90
			if (combat)
				combatOrders();
			break;
		case 4:
			// (E152, R43C-3; GGC_RA3_AI_MICRO_SIEGE_OLD) 8CE480
			if (siege)
				siegeOrders();
			break;
		case 5:
			// (E152, R43C-4; GGC_RA3_AI_MICRO_GATHER_OLD) 8ACCD0
			if (gather)
				gatherOrders();
			break;
		case 3:
			// (E152, R43C-2; GGC_RA3_AI_MICRO_CLEANUP_OLD) 8CDF20
			if (cleanup)
			{
				cleanupOrders();
				break;
			}
			// (8CDF20, STAND-IN: the free members not attacking anything at the target)
			for (ObjectID id : ms.idle)
				if (Object *m = TheGameLogic->findObjectByID(id))
					if (m->getAI()->getCurrentVictim() == nullptr)
						microOrder(t, *micro, m, target, 0);
			break;
		default:
			break;
	}
	const Int teamIndex = static_cast<Int>(&t - &op.teams[0]);
	if (reportFrames() && state != ms.prevState)
	{
		if (state == 9 && wall != nullptr)
			say("%s: %s team %d -> %s (%s %u)", me, st.name, teamIndex, microStateName(state), wall->getTemplate()->getName().str(),
			    (unsigned)wall->getID());
		else
			say("%s: %s team %d -> %s (%s)", me, st.name, teamIndex, microStateName(state),
			    target != nullptr ? target->getTemplate()->getName().str() : "-");
	}
	if (diag)
	{
		Real nearest = -1.0f;
		if (tactical != nullptr)
			for (Object *m : members)
			{
				const Real d = sqrtf(distance2(*m->getPosition(), *tactical->getPosition()));
				nearest = nearest < 0.0f || d < nearest ? d : nearest;
			}
		fprintf(stderr, "[aimicro] f%u %s %s team %d %s target %s %u walls %d obstacle %d test %u wall %u idle %d hostiles %d passives %d attacked %d nearest %.0f\n",
		    now, me, st.name, teamIndex, microStateName(state), target != nullptr ? target->getTemplate()->getName().str() : "-",
		    (unsigned)ms.target, (int)ms.wallsSeen, (int)ms.wallObstacle, (unsigned)ms.wallTest, wall != nullptr ? (unsigned)wall->getID() : 0u,
		    (int)ms.idle.size(), (int)hostiles.size(), (int)passives.size(), (int)attacked, nearest);
	}
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E132 12-01, the computer's powers package: claude_docs/r44_result_B.md 2-(b)..(h), r44_result_B-cont 8-1,
	* aipwrpkg_1201.md; GGC_RA3_AI_POWER_DRAWS_OLD) the team micromanager's powers, as the original's 8CE590 -> 8C6440 (E1), each
	* time it thinks (every state, before its orders; RETREAT's handler was not read: STAND-IN) when its micromanager uses powers:
	*   - its global delay (+0xF0) not over: nothing;
	*   - each free member (+0x1BC order): its records in its command set's order (8A5CF0; the same key's order E0) not marked
	*     used, ready, past the three gates (NeverUseWhileRetreating and the team in RETREAT; NeverUseWhilePullingBack and its task
	*     REPAIRING: never ours, the injured leave the team; UseOnlyWhenPowerAdvantageIsAbove, it attacks and the threshold >= the
	*     team's strength ratio, strengthAt round its middle: STAND-IN for +572): the first whose use object says so (vt+0x40,
	*     powerSays);
	*   - that use's delay (a TOGGLE's by its "on" state's hint, STAND-IN) not over: nothing;
	*   - 1: it, and its team's records of that use marked used (STAND-IN: till the user's power is ready again; who clears the
	*     original's +0x14 E0); 2: it; 3: every member of the team with that use (alive, its power ready: STAND-IN), each by its
	*     power's TargetType (sendPower);
	*   - then the global delay ceil(15 x Random(SpecialPowerDelayMinimum, Maximum)) original frames (ours the same: 15 a second) and that use's
	*     ceil(15 x Random(min, max)) (SpecificSpecialPowerDelay; none: (0, 0), no draw): two draws of the logic's random numbers
	*     (GameLogicRandomValueReal), whether anything was sent or not;
	*   - a member that used one is not free this time (STAND-IN for the original's task 6 / 7, E0).
	* RA3_AI_POWERS=1 (with RA3_AI_REPORT): each use. GGC_RA3_AI_POWER_DRAWS_OLD=1, or the team micromanagers off: useAbilities every
	* MICRO_FRAMES, as before */
//-------------------------------------------------------------------------------------------------
Bool RA3AIPlayer::powerDriverNew()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_AI_POWER_DRAWS_OLD");
	return microStateNew() && !(v != nullptr && v[0] == '1');
}

void RA3AIPlayer::microPowers( size_t i, Team &t, const RA3AI::MicroDef &micro, const std::vector<Object *> &members,
							   const std::vector<Object *> &hostiles, const Coord3D &center )
{
	TeamMicro &ms = t.micro;
	const UnsignedInt now = TheGameLogic->getFrame();
	static const Bool tell = getenv("RA3_AI_POWERS") != nullptr;	// (prints only)
	// OpenCNC (rules 4, E148 12-04, AP3 / R45B-11: 8D98D0 -> 8891C0 at 8D9A6E, E1 + E2) the original clears every "used" mark of the
	// team's records each time it thinks, before its state's handler (8CE590). GGC_RA3_AI_USED_CLEAR_OLD=1: the STAND-IN below
	{
		const char *usedOld = GGC_LOGIC_ENV("GGC_RA3_AI_USED_CLEAR_OLD");
		if (RA3Pathfinder::ra3Rules4Game() && !(usedOld != nullptr && usedOld[0] == '1'))
			ms.used.clear();
	}
	// (STAND-IN) a use's mark off once its user's power is ready again (or the user gone); the blocks past their time dropped
	for (auto it = ms.used.begin(); it != ms.used.end();)
	{
		Object *by = TheGameLogic->findObjectByID(it->second.unit);
		RA3SpecialPowerModule *spm = by != nullptr ? RA3ObjectExtension::specialPowerModule(by, it->second.power) : nullptr;
		if (spm == nullptr || spm->isReady())
			it = ms.used.erase(it);
		else
			++it;
	}
	ms.blocks.erase(std::remove_if(ms.blocks.begin(), ms.blocks.end(), [now](const TeamMicro::Block &b) { return b.until <= now; }),
					ms.blocks.end());
	if (now < ms.powerNext)
		return;
	Real mine = 0.0f, theirs = 0.0f;
	strengthAt(center, RETREAT_RADIUS, mine, theirs);
	const Real advantage = theirs > 0.0f ? mine / theirs : FLT_MAX;
	std::vector<ObjectID> busy;
	for (ObjectID id : ms.idle)
	{
		if (now < ms.powerNext)
			break;
		Object *u = TheGameLogic->findObjectByID(id);
		if (u == nullptr || u->isEffectivelyDead() || u->getContainedBy() != nullptr || u->getAI() == nullptr)
			continue;
		// (STAND-IN for 4D8C80 "may be used" and the task table: not while it carries out a power)
		if (RA3AI::usingPower(u))
			continue;
		// 8A5CF0: its records in its command set's order, the first whose use object says so
		const RA3AI::AbilityDef *chosen = nullptr;
		Int says = 0;
		PowerAim aim;
		for (const RA3AI::AbilityDef &a : RA3AI::abilitiesOf(u->getTemplate()))
		{
			if (a.manager != RA3AI::PM_MICRO_MANAGER || a.use < 0 || a.use >= RA3AI::PU_COUNT || ms.used.count(a.use) != 0)
				continue;
			RA3SpecialPowerModule *spm = RA3ObjectExtension::specialPowerModule(u, a.power);
			if (spm == nullptr || !spm->isReady())
				continue;
			if (a.notWhileRetreating && ms.state == 1)
				continue;
			if (a.powerAdvantageAbove >= 0.0f && u->getAI()->isAttacking() && a.powerAdvantageAbove >= advantage)
				continue;
			aim = PowerAim();
			says = powerSays(i, t, u, a, members, hostiles, center, advantage, aim);
			if (says != 0)
			{
				chosen = &a;
				break;
			}
		}
		if (chosen == nullptr)
			continue;
		// its use's delay (a TOGGLE's by its "on" state's hint)
		const Int hint = chosen->use == RA3AI::PU_TOGGLE && chosen->states.size() >= 2 ? chosen->states[1].hint : -1;
		if (hint >= RA3AI::TH_COUNT || now < (hint >= 0 ? ms.toggleNext[hint] : ms.useNext[chosen->use]))
			continue;
		// 8974F0 (1, 2) / 897420 (3)
		Int sent = 0;
		if (says == 3)
		{
			for (Object *m : members)
				for (const RA3AI::AbilityDef &b : RA3AI::abilitiesOf(m->getTemplate()))
					if (b.manager == RA3AI::PM_MICRO_MANAGER && b.use == chosen->use)
					{
						RA3SpecialPowerModule *spm = RA3ObjectExtension::specialPowerModule(m, b.power);
						if (spm != nullptr && spm->isReady() && !m->isEffectivelyDead())
							sent += sendPower(m, b, m == u ? aim : PowerAim()) ? 1 : 0;
						break;
					}
		}
		else
			sent = sendPower(u, *chosen, aim) ? 1 : 0;
		// 8C6F50: where an AOE went is kept off for its BlockAreaTime
		if (aim.blockRadius >= 0.0f && aim.hasAt)
			ms.blocks.push_back({aim.at, aim.blockRadius, now + aim.blockFrames});
		if (says == 1)
			ms.used[chosen->use] = {u->getID(), chosen->power};
		// the two draws
		const Real g = GameLogicRandomValueReal(micro.powerDelayMin, micro.powerDelayMax);
		ms.powerNext = now + static_cast<UnsignedInt>(static_cast<Int>(ceilf(g * 15.0f)));
		Real lo = 0.0f, hi = 0.0f;
		for (const RA3AI::MicroDef::PowerDelay &d : micro.powerDelays)
			if (d.use == chosen->use && (hint < 0 || d.hint == hint))
			{
				lo = d.min;
				hi = d.max;
				break;
			}
		const Real w = GameLogicRandomValueReal(lo, hi);
		const UnsignedInt next = now + static_cast<UnsignedInt>(static_cast<Int>(ceilf(w * 15.0f)));
		if (hint >= 0)
			ms.toggleNext[hint] = next;
		else
			ms.useNext[chosen->use] = next;
		busy.push_back(id);
		if (tell && reportFrames())
			say("%s: %s team %d: %s %u uses %s (%s, %d)%s; next power %u, this use %u",
				TheNameKeyGenerator->keyToName(m_player->getPlayerNameKey()).str(),
				m_personality->strategicStates[m_ops[i].state]->name, static_cast<Int>(&t - &m_ops[i].teams[0]),
				u->getTemplate()->getName().str(), (unsigned)u->getID(), chosen->command, RA3AI::powerUseName(chosen->use), says,
				sent ? "" : " (nothing sent)", ms.powerNext, next);
	}
	for (ObjectID id : busy)
		ms.idle.erase(std::remove(ms.idle.begin(), ms.idle.end(), id), ms.idle.end());
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E132 12-01) a use object's say for the member (vt+0x40) and its aim (vt+4 / vt+0xC; r44_result_B 2-(c), E1).
	* A use's switch set (=1): the old rule here (useAbilities' own, the nearest enemies from all it knows). The others' vt+0x40
	* (87FD80) say 0. STAND-INs are named where they stand */
//-------------------------------------------------------------------------------------------------
Int RA3AIPlayer::powerSays( size_t i, Team &t, Object *u, const RA3AI::AbilityDef &a, const std::vector<Object *> &members,
							const std::vector<Object *> &hostiles, const Coord3D &center, Real advantage, PowerAim &aim )
{
	TeamMicro &ms = t.micro;
	AIUpdateInterface *ai = u->getAI();
	const Coord3D up = *u->getPosition();
	auto nearEnemies = [&]() -> std::vector<Near>
	{
		std::vector<Near> out;
		const Real look = std::max(rangeOf(u), 300.0f) + 200.0f;
		for (const Seen *s : m_foes)
			if (!s->obj->isEffectivelyDead())
			{
				const Real d2 = distance2(*s->obj->getPosition(), up);
				if (d2 <= look * look)
					out.push_back({s->obj, d2});
			}
		std::stable_sort(out.begin(), out.end(), [](const Near &x, const Near &y) { return x.d2 < y.d2; });
		return out;
	};
	auto worthAround = [&](const Coord3D &at, Real radius)
	{
		Real sum = 0.0f;
		for (const Seen *s : m_foes)
			if (distance2(*s->obj->getPosition(), at) <= radius * radius)
				sum += worthOf(s->obj);
		return sum;
	};
	auto cost = [](const Object *o) { return static_cast<Real>(RA3ObjectResourceInfo::of(o->getTemplate()).getBuildCost()); };
	// the old rules (as useAbilities judged them)
	auto oldSays = [&]() -> Int
	{
		const std::vector<Near> enemies = nearEnemies();
		if (a.use == RA3AI::PU_RUSH_ATTACK)
		{
			if (enemies.empty() || enemies.front().d2 > 350.0f * 350.0f)
				return 0;
			aim.target = enemies.front().obj;
			aim.at = *aim.target->getPosition();
			aim.hasAt = TRUE;
			return 2;
		}
		if (a.use == RA3AI::PU_SPEED_BOOST)
			return !atObjectOf(a) && !atPositionOf(a) && !strstr(a.command, "ReturnToAirfield") && ai->isMoving() &&
				   distance2(up, m_ops[i].at) > 600.0f * 600.0f && enemies.empty() ? 2 : 0;
		if (a.use == RA3AI::PU_INVULNERABILITY)
			return !atObjectOf(a) && !atPositionOf(a) && hitLately(u, LOGICFRAMES_PER_SECOND) && healthOf(u) < 0.7f ? 2 : 0;
		const Real radius = a.weapon ? std::max(a.weapon->getPrimaryDamageRadius(WeaponBonus()), 25.0f) : a.distance;
		if (!atObjectOf(a) && !atPositionOf(a))
		{
			const Real worth = worthAround(up, radius);
			return worth > 0.0f && worth > a.totalValue ? 2 : 0;
		}
		const Real reach = std::max(std::max(a.distance, rangeOf(u)), a.weapon ? a.weapon->getUnmodifiedAttackRange() : 0.0f);
		Object *best = nullptr;
		Real bestValue = 0.0f;
		for (const Near &n : enemies)
		{
			if (n.d2 > reach * reach)
				break;
			Object *x = n.obj;
			if (!kindsPass(a, x) || !(a.location & (onWater(x) ? RA3AI::LOCATION_WATER : RA3AI::LOCATION_LAND)))
				continue;
			if (a.healthFraction > 0.0f && healthOf(x) < a.healthFraction)
				continue;
			if (a.weapon && !RA3WeaponSet::antiAllows(a.weapon->getAntiMask(), RA3WeaponTemplate::of(a.weapon).getForbiddenAntiMask(), victimMaskOf(x)))
				continue;
			const Real value = a.use == RA3AI::PU_AOE_ATTACK ? worthAround(*x->getPosition(), radius) : worthOf(x);
			if (value > bestValue)
			{
				best = x;
				bestValue = value;
			}
		}
		if (best == nullptr || bestValue <= a.totalValue)
			return 0;
		aim.target = best;
		aim.at = *best->getPosition();
		aim.hasAt = TRUE;
		return 2;
	};
	switch (a.use)
	{
		case RA3AI::PU_TOGGLE:
		{
			// (8CEB60's 15 branches not read: STAND-IN our hints' rule, toggleWant)
			const Int state = RA3ToggleAbilityUpdate::stateOf(u, a.power);
			if (state < 0 || a.states.size() < 2)
				return 0;
			const RA3AI::ToggleStateDef &on = a.states[1];
			if (on.location != (RA3AI::LOCATION_WATER | RA3AI::LOCATION_LAND) &&
				!(on.location & (onWater(u) ? RA3AI::LOCATION_WATER : RA3AI::LOCATION_LAND)))
				return 0;
			const std::vector<Near> enemies = nearEnemies();
			return toggleWant(u, a, state, advantage, enemies, worthAround, m_mine) != state ? 2 : 0;
		}
		case RA3AI::PU_AOE_ATTACK:
		{
			if (!aoeSpotNew())
				return oldSays();
			// 8C7660 -> 8B8FC0. R: the update module's SpecialWeapon's and the SpecialPowerWeapon's radii, the larger; r: its
			// StartAbilityRange (none for a power without a target: 0)
			static const KindNamed wallSegment("WALL_SEGMENT");	// (KindOf 179, the original's word +212 bit 0x80000)
			const Real R = std::max(weaponRadius(a.specialWeapon), weaponRadius(a.weapon));
			const Real r = a.targetType == 4 ? 0.0f : a.startRange;
			const WeaponTemplate *fw = a.weapon != nullptr ? a.weapon : a.specialWeapon;
			auto worth = [&](const Object *o) { return a.disabling ? cost(o) : 1.0f; };
			// 88EBD0: the team's hostile targets alive within R that its weapon may hit (STAND-IN: the weapon's anti mask for
			// List_firstAllow), each 1 (IsDisablingAttack: its cost, not one disabled already nor a WALL_SEGMENT); less its own and
			// its allies' (AffectsFriendlies), itself (AffectsSelf)
			auto value = [&](const Coord3D &p) -> Real
			{
				Real v = 0.0f;
				for (Object *h : hostiles)
				{
					if (h->isEffectivelyDead() || dist3(*h->getPosition(), p) > R * R)
						continue;
					if (a.disabling && (h->isDisabled() || wallSegment.of(h)))
						continue;
					if (fw != nullptr && !RA3WeaponSet::antiAllows(fw->getAntiMask(), RA3WeaponTemplate::of(fw).getForbiddenAntiMask(), victimMaskOf(h)))
						continue;
					v += worth(h);
				}
				if (a.affectsFriendlies)
					for (const Seen &s : m_seen)
						if ((s.relation == 8 || s.relation == 1) && s.obj != u && !s.obj->isKindOf(KINDOF_PROJECTILE) &&
							!s.obj->isEffectivelyDead() && dist3(*s.obj->getPosition(), p) <= R * R)
							v -= worth(s.obj);
				if (a.affectsSelf && dist3(up, p) <= R * R)
					v -= worth(u);
				return v;
			};
			if (a.targetType == 4)
			{
				// round itself (EMANATE_FROM_SELF) or its target (EMANATE_FROM_TARGET; none: not)
				Coord3D c = up;
				if (a.emanation == 1)
				{
					const Object *v = ai->getCurrentVictim();
					if (v == nullptr)
						return 0;
					c = *v->getPosition();
				}
				if (value(c) > static_cast<Real>(a.totalValue))
					return 1;
			}
			// 8ADB70: the candidates, the team's hostile targets' places not in its blocks, within r of it (3D), that the power's
			// own check takes (STAND-IN: the per-unit check, SpecialPowerModule::ra3TargetValid, at the ground under it)
			std::vector<Coord3D> cands;
			for (Object *h : hostiles)
			{
				const Coord3D p = *h->getPosition();
				Bool blocked = FALSE;
				for (const TeamMicro::Block &b : ms.blocks)
					blocked = blocked || dist3(p, b.at) < b.radius * b.radius;
				if (blocked || dist3(up, p) > r * r)
					continue;
				if (a.targetType != 4)
				{
					Coord3D g = p;
					g.z = TheTerrainLogic != nullptr ? TheTerrainLogic->getGroundHeight(g.x, g.y) : g.z;
					const char *why = nullptr;
					if (!RA3SpecialPowerModule::ra3TargetValid(u, a.power, &g, nullptr, &why))
						continue;
				}
				cands.push_back(p);
			}
			Bool any = FALSE;
			for (size_t k = 0; k < cands.size() && !any; ++k)
				any = value(cands[k]) > static_cast<Real>(a.totalValue);
			if (!any)
				return 0;
			// 8C7240: CENTER_OF_ENEMIES: the one nearest the mean of all the team's hostile targets; NEAREST: nearest itself;
			// MAXIMUM_DAMAGE: the most; the first on a tie. Its block {there, R, trunc(15 x BlockAreaTime) original frames}
			Coord3D c = up;
			if (a.locPref == 1 && !hostiles.empty())
			{
				c.x = c.y = c.z = 0.0f;
				for (Object *h : hostiles)
				{
					c.x += h->getPosition()->x;
					c.y += h->getPosition()->y;
					c.z += h->getPosition()->z;
				}
				c.x /= static_cast<Real>(hostiles.size());
				c.y /= static_cast<Real>(hostiles.size());
				c.z /= static_cast<Real>(hostiles.size());
			}
			size_t best = 0;
			Real bestScore = 0.0f;
			for (size_t k = 0; k < cands.size(); ++k)
			{
				const Real score = a.locPref == 2 ? value(cands[k]) : -dist3(cands[k], c);
				if (k == 0 || score > bestScore)
				{
					best = k;
					bestScore = score;
				}
			}
			aim.at = cands[best];
			aim.hasAt = TRUE;
			aim.blockRadius = R;
			aim.blockFrames = static_cast<UnsignedInt>(static_cast<Int>(15.0f * a.blockTime));
			return 2;
		}
		case RA3AI::PU_RUSH_ATTACK:
		{
			if (!rushGateNew())
				return oldSays();
			// 8992C0: its attack target, else the one the team gave it; (a GARRISON (KindOf 116) and UseToCounterGarrison) or
			// (TargetObjectInclude / Exclude take it and ((hit in the last 75 original frames (STAND-IN: its body's last damage)
			// and HealthFraction > its health) or (the target has a weapon, it within that weapon's range (flat) and nearer than
			// Distance)))
			static const KindNamed garrison("GARRISON");
			Object *tgt = ai->getCurrentVictim();
			if (tgt == nullptr)
			{
				auto as = ms.assigned.find(u->getID());
				if (as != ms.assigned.end())
					tgt = TheGameLogic->findObjectByID(as->second.target);
			}
			if (tgt == nullptr || tgt->isEffectivelyDead())
				return 0;
			Bool use = garrison.of(tgt) && a.counterGarrison;
			if (!use && kindsPass(a, tgt))
			{
				if (hitLately(u, 75) && a.healthFraction > healthOf(u))
					use = TRUE;
				else if (const Weapon *w = tgt->getCurrentWeapon())
				{
					const Real dx = tgt->getPosition()->x - up.x, dy = tgt->getPosition()->y - up.y;
					const Real d2 = dx * dx + dy * dy;
					const Real range = w->getAttackRange(tgt);
					use = d2 <= range * range && a.distance * a.distance > d2;
				}
			}
			if (!use)
				return 0;
			// 8991F0: that target (the power's ObjectFilter, NEEDS_OBJECT_FILTER, takes it)
			const RA3ObjectFilter *f = a.power->getRA3ObjectFilter();
			if (f == nullptr || f->matches(tgt, u))
				aim.target = tgt;
			return 2;
		}
		case RA3AI::PU_SPEED_BOOST:
		{
			if (!speedBoostNew())
				return oldSays();
			// 8839D0: UseInMicroManagerState has the team's state: all (3); UseNearTacticalTarget and the team near its target
			// (STAND-IN: its middle within our arrival radius of the operation's target): all; UseWhenOutOfAmmo and its weapon one
			// that goes home to reload, empty: it (2)
			if (ms.state >= 0 && ms.state < 32 && ((a.useInStates >> ms.state) & 1u) != 0)
				return 3;
			if (a.useNearTactical)
			{
				const Operation &op = m_ops[i];
				const Object *goal = op.target != INVALID_ID ? TheGameLogic->findObjectByID(op.target) : nullptr;
				const Coord3D &g = goal != nullptr ? *goal->getPosition() : op.at;
				const Real arrived = 300.0f + (goal != nullptr ? radiusOf(goal) : 0.0f);
				if (distance2(center, g) <= arrived * arrived)
					return 3;
			}
			if (a.useWhenOutOfAmmo)
				if (const Weapon *w = u->getCurrentWeapon())
					if (w->getReloadType() == RETURN_TO_BASE_TO_RELOAD && w->getStatus() == OUT_OF_AMMO)
						return 2;
			return 0;
		}
		case RA3AI::PU_INVULNERABILITY:
		{
			if (!invulnNew())
				return oldSays();
			// 897E90: the damage coming within ceil(15 x LookAhead) original frames and taken within ceil(15 x LookBehind)
			// (RA3AI's tracking: GGC_RA3_INFORM_TARGET_OLD=1 keeps none), over its health now
			const RA3AI::DamageTracking &tr = RA3AI::damageTrackingOf(u->getTemplate());
			auto frames = [](Real s) { return s > 0.0f ? static_cast<UnsignedInt>(static_cast<Int>(ceilf(s * 15.0f))) : 0u; };
			Real dmg = 0.0f;
			if (tr.incoming)
				dmg += RA3AI::incomingDamage(u, frames(a.invLookAhead));
			if (tr.taken)
				dmg += RA3AI::takenDamage(u, frames(a.invLookBehind));
			const BodyModuleInterface *body = u->getBodyModule();
			const Real health = body != nullptr ? body->getHealth() : 0.0f;
			if (health <= 0.0f)
				return 0;
			const Real f = dmg / health;
			const Real lo = std::min(a.invOut, a.invIn), hi = std::max(a.invOut, a.invIn);
			if (f < lo)
				return 0;
			if (f >= hi)
				return 2;
			Object *v = ai->getCurrentVictim();
			if (a.invAngle < 2.0f * PI - 1.0e-4f)
			{
				// (towards its next path node, else its target; STAND-IN: its goal for the node)
				const Coord3D *to = ai->isMoving() ? ai->getGoalPosition() : nullptr;
				if (to == nullptr && v != nullptr)
					to = v->getPosition();
				if (to == nullptr)
					return 2;
				const Real dx = to->x - up.x, dy = to->y - up.y;
				const Real len = sqrtf(dx * dx + dy * dy);
				const Real fa = u->getOrientation();
				if (len > 0.0f && (dx * DETMATH_cosf(fa) + dy * DETMATH_sinf(fa)) / len < DETMATH_cosf(a.invAngle))
					return 0;
			}
			if (v != nullptr && v->getTeam() != nullptr && m_player->getRelationship(v->getTeam()) != ALLIES)
			{
				const Weapon *w = u->getCurrentWeapon();
				const Real coef = w != nullptr && w->isWithinAttackRange(u, v) ? a.invIn : a.invOut;
				if (coef > f)
					return 0;
			}
			return 2;
		}
		case RA3AI::PU_TIME_WARP:
		case RA3AI::PU_DOMINATE:
		case RA3AI::PU_DISCHARGE:
		case RA3AI::PU_INSTAKILL:
		case RA3AI::PU_ATTACHED_BOMB:
		case RA3AI::PU_DUMB_FIRE:
		{
			if (!microPowersNew())
				return oldSays();
			if (a.use == RA3AI::PU_TIME_WARP)
			{
				// 8993D0: attacking with less than a tenth of its health; a hostile target's victim, nearer than 50 (flat); (its
				// module's vt+128 > 0.33: E0, not made)
				if (ai->isAttacking() && healthOf(u) < 0.1f)
					return 2;
				for (Object *h : hostiles)
				{
					AIUpdateInterface *hai = h->getAI();
					if (hai != nullptr && hai->getCurrentVictim() == u && distance2(*h->getPosition(), up) < 50.0f * 50.0f)
						return 2;
				}
				return 0;
			}
			if (a.use == RA3AI::PU_DOMINATE)
			{
				// 8892C0: the cost of the team's hostile targets nearer (flat) than its module's range (STAND-IN: StartAbilityRange)
				// that the power's ObjectFilter takes, more than half what the power costs
				const RA3ObjectFilter *f = a.power->getRA3ObjectFilter();
				Real sum = 0.0f;
				for (Object *h : hostiles)
					if (!h->isEffectivelyDead() && distance2(*h->getPosition(), up) < a.startRange * a.startRange &&
						(f == nullptr || f->matches(h, u)))
						sum += cost(h);
				return sum > -static_cast<Real>(a.power->getRA3Money()) * 0.5f ? 2 : 0;
			}
			if (a.use == RA3AI::PU_DISCHARGE)
			{
				// 897C70: its kind's members attacking its target would do more than that target's health (STAND-IN: each one's
				// damage estimate for the rate); or hit within 2 original frames and HealthFraction above its health
				if (Object *v = ai->getCurrentVictim())
				{
					Real rate = 0.0f;
					for (Object *m : members)
						if (m->getTemplate() == u->getTemplate() && m->getAI() != nullptr && m->getAI()->getCurrentVictim() == v)
							if (Weapon *w = m->getCurrentWeapon())
								rate += w->estimateWeaponDamage(m, v);
					const BodyModuleInterface *vb = v->getBodyModule();
					if (vb != nullptr && rate > vb->getHealth())
						return 2;
				}
				return hitLately(u, 2) && a.healthFraction > healthOf(u) ? 2 : 0;
			}
			if (a.use == RA3AI::PU_INSTAKILL)
			{
				// 883860 / 883770: a team hostile target its power may be used at (STAND-IN for its module's vt+0x74: the per-unit
				// check), the one whose cost x health is the most
				Object *best = nullptr;
				Real bestV = 0.0f;
				for (Object *h : hostiles)
				{
					const char *why = nullptr;
					if (h->isEffectivelyDead() || !RA3SpecialPowerModule::ra3TargetValid(u, a.power, nullptr, h, &why))
						continue;
					const BodyModuleInterface *hb = h->getBodyModule();
					const Real v = cost(h) * (hb != nullptr ? hb->getHealth() : 0.0f);
					if (best == nullptr || v > bestV)
					{
						best = h;
						bestV = v;
					}
				}
				if (best == nullptr)
					return 0;
				aim.target = best;
				return 2;
			}
			if (a.use == RA3AI::PU_ATTACHED_BOMB)
			{
				// 8976E0 (STAND-IN for "its host's list has it": its status ATTACHED): in a team of more than one; hurt below a
				// half and hit within 5 original frames; (its module's vt+136 against the host's health: E0, not made)
				static const Int attached = RA3WeaponStatuses::statusIndex("ATTACHED");
				if (attached < 0 || !RA3WeaponStatuses::isOn(u, attached))
					return 0;
				if (members.size() > 1)
					return 2;
				return healthOf(u) < 0.5f && hitLately(u, 5) ? 2 : 0;
			}
			// DUMB_FIRE 88EE60: round the place Distance / 2 ahead of it, within Distance / 2, what TargetObjectInclude / Exclude
			// take, in the cone of 0.8 rad ahead: the nearest one an enemy (882FA0: E0, not made)
			const Real half = a.distance * 0.5f;
			const Real fa = u->getOrientation();
			const Real fx = DETMATH_cosf(fa), fy = DETMATH_sinf(fa);
			Coord3D c = up;
			c.x += fx * half;
			c.y += fy * half;
			const Real cone = DETMATH_cosf(0.8f);
			const Seen *best = nullptr;
			Real bestD = 0.0f;
			for (const Seen &s : m_seen)
			{
				const Object *o = s.obj;
				if (o == u || o->isEffectivelyDead() || o->isKindOf(KINDOF_PROJECTILE) || dist3(*o->getPosition(), c) > half * half ||
					!kindsPass(a, o))
					continue;
				const Real dx = o->getPosition()->x - up.x, dy = o->getPosition()->y - up.y;
				const Real len = sqrtf(dx * dx + dy * dy);
				if (len > 0.0f && (dx * fx + dy * fy) / len < cone)
					continue;
				const Real d = dx * dx + dy * dy;
				if (best == nullptr || d < bestD)
				{
					best = &s;
					bestD = d;
				}
			}
			return best != nullptr && best->relation == 2 ? 2 : 0;
		}
		default:
			return 0;
	}
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E132 12-01, R44B-2: 8970C0, E1; GGC_RA3_AI_AOE_SPOT_OLD) a power sent as its TargetType says: LOCATION 501 +
	* 511 with its point (8A5670: none without one); LOCATION_AND_ANGLE 512, the angle drawn (87FD20: GameLogicRandomValueReal(0,
	* 2 pi)); OBJECT 513 with NumTargets 1 and its object; OBJECT_OR_LOCATION the point first, else the object; NONE 510. =1: as the
	* Options say (atObjectOf / atPositionOf), as useAbilities sends them */
//-------------------------------------------------------------------------------------------------
Bool RA3AIPlayer::sendPower( Object *u, const RA3AI::AbilityDef &a, const PowerAim &aim )
{
	RA3SpecialPowerModule *spm = RA3ObjectExtension::specialPowerModule(u, a.power);
	if (spm == nullptr)
		return FALSE;
	Coord3D at = aim.at;
	if (!aoeSpotNew())
	{
		if (atObjectOf(a))
		{
			if (aim.target == nullptr)
				return FALSE;
			RA3Orders::aiPlayerPowerAtObject(u, spm, aim.target, 0);
		}
		else if (atPositionOf(a))
		{
			if (!aim.hasAt)
				return FALSE;
			RA3Orders::aiPlayerPowerAtLocation(u, spm, &at, INVALID_ANGLE, 0);
		}
		else
			RA3Orders::aiPlayerPower(u, spm, 0);
		return TRUE;
	}
	switch (a.targetType)
	{
		case 0:
			if (!aim.hasAt)
				return FALSE;
			RA3Orders::aiPlayerPowerAtLocation(u, spm, &at, INVALID_ANGLE, 0);
			return TRUE;
		case 1:
		{
			if (!aim.hasAt)
				return FALSE;
			const Real angle = GameLogicRandomValueReal(0.0f, 2.0f * PI);
			RA3Orders::aiPlayerPowerAtLocation(u, spm, &at, angle, 0);
			return TRUE;
		}
		case 2:
			if (a.numTargets != 1 || aim.target == nullptr)
				return FALSE;
			RA3Orders::aiPlayerPowerAtObject(u, spm, aim.target, 0);
			return TRUE;
		case 3:
			if (aim.hasAt)
			{
				RA3Orders::aiPlayerPowerAtLocation(u, spm, &at, INVALID_ANGLE, 0);
				return TRUE;
			}
			if (a.numTargets != 1 || aim.target == nullptr)
				return FALSE;
			RA3Orders::aiPlayerPowerAtObject(u, spm, aim.target, 0);
			return TRUE;
		default:
			RA3Orders::aiPlayerPower(u, spm, 0);
			return TRUE;
	}
}
