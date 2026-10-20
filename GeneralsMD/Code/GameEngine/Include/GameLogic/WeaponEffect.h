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
//   Damage        Red Alert 3 DamageNugget: Amount, Radius, TaperOff, DamageType, DeathType
//   Warhead       Red Alert 3 ProjectileNugget's warhead: runs another weapon's effects
//                 at the same place (Weapon = name)
//   Suppression   Red Alert 3 SuppressionNugget (read; the engine has no suppression yet)
//   InformTarget  Red Alert 3 InformTargetNugget (read; nothing uses it yet)
//   FX            an FXList where the shot lands (Red Alert 3: the warhead's FireFX, the impact);
//                 for the eye only (FXList = name)
//   Laser         Red Alert 3 ActivateLaserNugget: the shooter's beam of that id (LaserState and
//                 LaserDraw) to the target for a while; for the eye only (LaserId, Lifetime, OverShoot)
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
#include "GameLogic/Damage.h"

class INI;
class Object;
class WeaponTemplate;
class WeaponBonus;
struct Coord3D;

/// one landing shot
struct WeaponHit
{
	const WeaponTemplate *weapon;   ///< whose effects run (a warhead's, for a Warhead effect)
	ObjectID sourceID;
	ObjectID victimID;              ///< the targeted object, or INVALID_ID for a position
	const Coord3D *pos;
	const WeaponBonus *bonus;
	Bool isProjectileDetonation;
	Int depth;                      ///< warhead nesting
};

class WeaponEffect
{
public:
	virtual ~WeaponEffect() {}
	virtual void apply(const WeaponHit &hit) const = 0;
	virtual const char *getTypeName() const = 0;

	/// parses "Effect = <type>" ... "End"; the new effect is kept until deleteAll()
	static WeaponEffect *parse(INI *ini);
	/// the effect every weapon without Effect blocks runs (its standard fields)
	static const WeaponEffect *standard();
	/// frees every parsed effect (WeaponStore teardown)
	static void deleteAll();
};
