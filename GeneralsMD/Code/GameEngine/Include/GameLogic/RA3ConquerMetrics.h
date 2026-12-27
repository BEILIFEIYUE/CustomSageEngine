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

// RA3ConquerMetrics.h -- Red Alert 3's estimate of a fight (TheConquerMetricsSystem, 1.12's CE9064): how much damage a second one kind of
// unit does to another by their data alone, and from it how long one side takes to destroy the other. The skirmish computer weighs
// armies with it (89AE70 PowerAdvantage, 887F70, the unit builder).
//
//   dps            86E410 -> 869010   one kind against another, worked out once and kept
//   timeToKill     86EC40             an army against one of a kind
//   timeToKillAll  86F330 -> 86EEF0   an army against an army
//   advantage      89AE70's end       the two times against each other
// ---------------------------------------------------------------------------

#pragma once

#include "Lib/BaseType.h"

#include <map>
#include <utility>

class ThingTemplate;
class RA3ArmorTemplate;
class RA3WeaponTemplate;
class WeaponTemplate;

class RA3ConquerMetrics
{
public:
	/// so many of each kind (86D5E0; walked in the order of the kinds' numbers, as the original's tree)
	class Army
	{
	public:
		void add(const ThingTemplate *kind, Int count = 1);
		Bool isEmpty() const { return m_kinds.empty(); }
		void clear() { m_kinds.clear(); }
	private:
		friend class RA3ConquerMetrics;
		typedef std::pair<UnsignedInt, Int> Key;	///< the name's hash; the template's number for two games' kinds of one name
		std::map<Key, std::pair<const ThingTemplate *, Int> > m_kinds;
	};

	/// (86E410 -> 869010) the damage a second of one `attacker` to a `victim` (nullptr: to anything)
	static Real dps(const ThingTemplate *attacker, const ThingTemplate *victim);
	/// (86EC40) the seconds the army takes to destroy one `victim`; CANNOT_KILL at most, and when it does it no harm; 0 for one with no
	/// health in its data
	static Real timeToKill(const Army &army, const ThingTemplate *victim);
	/// (86F330 -> 86EEF0) the seconds it takes to destroy all of `victims`, one after another; FLT_MAX when it can destroy none of them,
	/// also when there are none
	static Real timeToKillAll(const Army &army, const Army &victims);
	/// (86EEF0) the same for an army with more in it that counts `weight` times, against victims of which the further ones have `health` times theirs
	static Real timeToKillAll(const Army &army, const Army &more, Real weight, const Army &victims, const Army &further, Real health);
	/// (89AE70 from 89B2DE) whether `mine` against `theirs` is above (or, not `above`, at most) `value`: the time they take to destroy mine
	/// over the time mine take to destroy them. They cannot harm mine: above; mine cannot harm them: below
	static Bool advantage(const Army &mine, const Army &theirs, Real value, Bool above);

	/// the hash of its name in the data, by which the original orders the kinds
	static UnsignedInt numberOf(const ThingTemplate *kind);
	/// (7E3720) the surfaces of all the locomotors of all its locomotor sets
	static UnsignedInt locomotorSurfaces(const ThingTemplate *kind);
	/// (6F9680) a weapon's shots a second, by the means of its times
	static Real shotsPerSecond(const WeaponTemplate *weapon);
	/// (WeaponAiHintInfo, +252 -> +9) UseLongLockOnTimeCode: the wait before its first shot at a target counts (86E5F0)
	static Bool locksOnLong(const WeaponTemplate *weapon);
	struct Hints
	{
		Bool antiGarrison = FALSE;			///< (+8) IsAntiGarrisonWeapon
		Bool hasMaxSpeed = FALSE;
		Real maxSpeed = 0.0f;				///< (+0) MaxSpeedOfTarget, a second
	};
	static const Hints &hintsOf(const WeaponTemplate *weapon);
	/// (714250) what a shot does to one of that kind in that armour: its nuggets' and those of the weapon it is told to count as its warhead
	static Real shotDamage(const RA3WeaponTemplate *weapon, const RA3ArmorTemplate *armor, const ThingTemplate *victim);

	static const Real CANNOT_KILL;	///< (C5CAF0) 10000

private:
	static Real timeToKill(const Army &army, const Army *more, Real weight, const ThingTemplate *victim, Real health);
	struct WeaponData;
	struct KindData;
	struct Tables;
	static Tables &tables();
	static const WeaponData &weaponData(const WeaponTemplate *weapon);
	static const KindData &kindData(const ThingTemplate *kind);
	static Real reckonDps(const KindData &attacker, const KindData *victim);
};
