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
// WeaponEffect.h -- what a weapon does where it hits, as a list of effects.
//
// Firing (range, aim, turret, delays, clips, projectile flight) is the same for
// every weapon. When the shot lands -- at once, after a delay, or when its
// projectile detonates -- the weapon runs its list of effects:
//
//   Standard      the engine weapon's own fields: PrimaryDamage/Radius,
//                 SecondaryDamage/Radius, DamageType, DeathType, shock wave, ...
//                 (a weapon without Effect blocks runs exactly this, as before)
//   Damage        Red Alert 3 DamageNugget: Amount, Radius, MinRadius, TaperOff (the damage at the edge of
//                 Radius, falling linearly from Amount at MinRadius; < 0: none), Arc (degrees about the
//                 shooter's facing; ArcInverted), DamageType, DeathType, Filter (who it hurts), Scalar
//                 (DamageScalarDetails: "Scalar = 50% <filter>", as many as there are); times the shooter's
//                 damage bonus (a projectile's: its launcher's DAMAGE_MULT modifiers)
//   LineDamage    Red Alert 3 LineDamageNugget: Damage (no radius, no taper) on everything within Width / 2
//                 of a line from the shooter towards the target: Dynamic (as long as the distance to the
//                 target, and OverShoot beyond) or Radius long; OffsetAngle (degrees), LeadIn, LeadOut
//   Shock         Red Alert 3 MetaImpactNugget: infantry within Radius thrown away from the hit (Amount: the
//                 speed a second at the centre, TaperOff: the fraction left at the edge, ZMult: upwards), Arc,
//                 ArcInverted, Filter; down (DISABLED_PARALYZED) for the flight, StunTime and StandTime
//                 (1 s, 1.5 s); SkipStunned: not those already down
//   Paralyze      Red Alert 3 ParalyzeNugget: disabled (Type = EMP | PARALYZED | UNMANNED | HELD) for
//                 Duration ms, or no longer (Remove = type); Radius, Arc, Filter, FX (on each one)
//   AttributeModifier  Red Alert 3 AttributeModifierNugget: a modifier (Modifier = name of the AttributeModifier
//                 asset) on each object within Radius (or the target) that Arc and Filter take, OwnerModifier on
//                 the shooter when it reached one (SageAttributeModifierPool)
//   OCL           Red Alert 3 WeaponOCLNugget: an ObjectCreationList (OCL = name) at the shooter, or AtTarget
//                 (the target's middle); what it makes gives its experience to the shooter, a Prism node
//                 (RA3ScatterUpdate) does not fire again at the target
//   Delayed       Red Alert 3 nuggets with DelayTimeSeconds: another weapon's effects (Weapon = name) at
//                 the same place Delay ms later (through the WeaponStore's delayed damage)
//   Upgraded      Red Alert 3 nuggets with a RequiredUpgrade: another weapon's effects (Weapon = name) at the same
//                 place, if the shooter (or its player) has one of the upgrades (Upgrade = names), R6.7 (6)
//   Warhead       Red Alert 3 ProjectileNugget's warhead: runs another weapon's effects
//                 at the same place (Weapon = name); Filter: only against a targeted object it takes
//   Suppression   Command & Conquer 3 SuppressionNugget: Amount for Duration seconds to the CC3SuppressionUpdate of each
//                 object within Radius (or the target) that Filter takes (multi-game 1.3.14)
//   SpecialPower  Command & Conquer 3 SpecialPowerNugget: the shooter uses its power (Power = name) at the unit it hits,
//                 which Filter takes, when the power is ready (the Mastermind's mind control; multi-game 1.3.17b)
//   FX            an FXList where the shot lands (Red Alert 3: the warhead's FireFX, the impact);
//                 for the eye only (FXList = name)
//   Laser         Red Alert 3 ActivateLaserNugget: the shooter's beam of that id (LaserState and
//                 LaserDraw) to the target for a while; for the eye only (LaserId, Lifetime, OverShoot)
//   DamageContained  Red Alert 3 DamageContainedNugget: Amount to at most MaxUnits of those inside (Inside: which) of
//                 what it hits within Radius (Filter: which containers), R5.10
// Red Alert 3's weapons do not use these: their nuggets are GameLogic/RA3Weapon's.
// (Damage's MaxHealthPercent: a part of the victim's full health instead of Amount, StripMaxHealthPercentNugget)
//
// In INI, inside a Weapon block:
//   Effect = Damage
//     Amount = 60
//     Radius = 0
//     DamageType = CANNON
//     DeathType = EXPLODED
//   End
// ---------------------------------------------------------------------------

#pragma once

#include "Common/GameType.h"
#include "Common/KindOf.h"
#include "Common/ObjectStatusTypes.h"
#include "GameLogic/Damage.h"

#include <utility>
#include <vector>

class INI;
class Object;
class WeaponTemplate;
class WeaponBonus;
struct Coord3D;
namespace Sage { struct BinaryWeaponEffectSpec; }

/// one landing shot
struct WeaponHit
{
	const WeaponTemplate *weapon;   ///< whose effects run (a warhead's, for a Warhead effect)
	ObjectID sourceID;
	ObjectID victimID;              ///< the targeted object, or INVALID_ID for a position
	/// (test9) the object the weapon was fired at, also when its damage is centred on the shooter
	/// (DamageDealtAtSelfPosition: victimID is then none): RadiusDamageAffects always lets it be reached, as the
	/// targeted object (test9.3: a Peacekeeper force-firing at its own Peacekeeper hurts and throws it)
	ObjectID intendedID = INVALID_ID;
	/// (IDA round 15, 15.6.3) fired in a forced attack: RadiusDamageAffects' relationships do not hold anyone back (the
	/// shooter itself still needs SELF)
	Bool forced = FALSE;
	const Coord3D *pos;
	const WeaponBonus *bonus;
	Bool isProjectileDetonation;
	Int depth;                      ///< warhead nesting
};

#include "GameLogic/RA3ObjectFilter.h"
#include "GameLogic/RA3Weapon/RA3WeaponHitContext.h"

/** the object a weapon centred on its shooter (DamageDealtAtSelfPosition) was fired at, while its damage is dealt: that
	damage has no victim of its own */
class WeaponAimScope
{
public:
	WeaponAimScope(const WeaponTemplate *weapon, ObjectID source, ObjectID aimed);
	~WeaponAimScope();
	/// for that weapon and shooter; INVALID_ID for any other
	static ObjectID aimedFor(const WeaponTemplate *weapon, ObjectID source);

private:
	const WeaponTemplate *m_prevWeapon;
	ObjectID m_prevSource;
	ObjectID m_prevAimed;
};

class WeaponObjectFilter : public RA3ObjectFilter
{
public:
	using RA3ObjectFilter::RA3ObjectFilter;
};

class WeaponEffect
{
public:
	virtual ~WeaponEffect() {}
	virtual void apply(const WeaponHit &hit) const = 0;
	virtual const char *getTypeName() const = 0;

	/// parses "Effect = <type>" ... "End"; the new effect is kept until deleteAll()
	static WeaponEffect *parse(INI *ini);
	/// builds an effect directly from a SAGE 2.0 binary descriptor; kept until deleteAll()
	static WeaponEffect *createFromSageBinary(const Sage::BinaryWeaponEffectSpec &spec);
	/// the effect every weapon without Effect blocks runs (its standard fields)
	static const WeaponEffect *standard();
	/// parses a filter from the rest of the INI line (kept, like the effects, until deleteAll())
	static const WeaponObjectFilter *parseFilter(INI *ini);
	/// builds a filter from a space-separated string (kept until deleteAll())
	static const WeaponObjectFilter *createFilterFromSageString(const char *text);
	/// effect is kept until deleteAll()
	static void keep(WeaponEffect *effect);
	/// frees every parsed effect and filter (WeaponStore teardown)
	static void deleteAll();
};
