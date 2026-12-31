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


// RA3WeaponHitContext.h -- one landing shot of a Red Alert 3 weapon, and the scopes about it: the projectile going off
// (RA3ProjectileEnd), a straight shot at an object (RA3StraightShot), the weapon whose damage is dealt (RA3DamageWeaponScope).

#pragma once

#include "Common/GameType.h"
#include "Common/KindOf.h"
#include "Common/ObjectStatusTypes.h"
#include "GameLogic/Damage.h"
#include "GameLogic/RA3ObjectFilter.h"

class Object;
class WeaponTemplate;
class RA3WeaponTemplate;
class WeaponBonus;

struct RA3WeaponHitContext
{
	const RA3WeaponTemplate *weapon = nullptr;	///< whose nuggets run (a warhead's, for a ProjectileNugget)
	/// (the request's +14: 75A5D0 fills it when it is 0, 7B0420 and 7ADB90 hand it on, E1) the weapon that was fired; nullptr: weapon itself
	const RA3WeaponTemplate *firedWeapon = nullptr;
	const RA3WeaponTemplate *fired() const { return firedWeapon != nullptr ? firedWeapon : weapon; }
	ObjectID sourceID = INVALID_ID;
	ObjectID primaryVictimID = INVALID_ID;	///< the targeted object, or INVALID_ID for a position
	/// (test9) the object the weapon was fired at, also when its damage is centred on the shooter (DamageDealtAtSelfPosition:
	/// primaryVictimID is then none): RadiusDamageAffects always lets it be reached, as the targeted object (test9.3)
	ObjectID intendedVictimID = INVALID_ID;
	/// (75A5D0's request +1C; 7BE8D0 writes it at 7BEDC6 and nothing puts it back, E1 + E2) who the request names while a weapon's nuggets run: whoever
	/// it was fired at, whether the weapon affects it or not, then the last one a damage nugget's blast came to. nullptr: primaryVictimID
	ObjectID *victimWord = nullptr;
	ObjectID namedVictimID() const { return victimWord != nullptr ? *victimWord : primaryVictimID; }
	/// (IDA round 15, 15.6.3) fired in a forced attack: RadiusDamageAffects' relationships do not hold anyone back (the
	/// shooter itself still needs SELF)
	Bool isForcedAttack = FALSE;
	const Coord3D *impactPos = nullptr;
	const WeaponBonus *bonus = nullptr;
	Bool isProjectileDetonation = FALSE;
	Int warheadDepth = 0;
};

/** (CustomSageEngine, Red Alert 3, R11.2 (8); IDA round 6, 6.2: the original's 0x7B0420, 0x75A5D0) a projectile's end, while a
	* projectile (one launched: DumbProjectileBehavior; or its shooter itself: RA3SelfProjectileUpdate) goes off. The
	* warheads of the weapon it carries (its Warhead effects) land by Red Alert 3's rule: one with HitStoredTarget (when
	* its HitStoredObjectFilter, if it has one, takes it) on the object the shot was fired at, still there (the dog's
	* bite, the molotov on a building, the depth charge on a submarine); the others where the projectile is, on no object
	* (the original keeps the target there when it is a bridge: not yet, there are no bridges). Red Alert 3 and Uprising;
	* CSE_RA3_HITSTORED_OLD=1: as before (a launched projectile's where it is, its shooter's on its target). */
class RA3ProjectileEnd
{
public:
	RA3ProjectileEnd( ObjectID storedTarget, const Coord3D *at, Bool direct ) : m_storedTarget( storedTarget ), m_at( at ),
		m_direct( direct ), m_outer( s_current ) { s_current = this; }
	~RA3ProjectileEnd() { s_current = m_outer; }
	/// the one going off (the innermost), or nullptr
	static const RA3ProjectileEnd *current() { return s_current; }
	/// CustomSageEngine (rules 4, E269 12-16, the fifth cycle's no. 5: BRIDGE_PART_VICTIM; R52A-1 / -4: 7192F0 = the template's KindOf one of 23
	/// BRIDGE, 219 BRIDGE_SEGMENT, 256 BRIDGE_ENDCAP, 257 BRIDGE_GATEHOUSE, E2) victim is a bridge's part and the switch's new way holds
	/// (a Red Alert 3 game of rules 4, CSE_RA3_BRIDGE_PART_VICTIM_OLD not 1): the projectile's end takes it as its warheads' direct
	/// victim (7ABDAD-7ABDB8, 7B0809-7B0814), and a shot fired at it is direct however scattered (75A7B2-75A7D9)
	static Bool ra3BridgePartDirect( const Object *victim );
	/// CSE_RA3_EFFECTS=2: each projectile that goes off, why and on what
	static Bool logOn();
	static void log( const Object *projectile, const char *why, const Object *other );
	ObjectID m_storedTarget;	///< what the shot was fired at, or INVALID_ID
	const Coord3D *m_at;		///< where the projectile is
	/// (rules 4, round 24 D 24.10 (d)) fired at an object and not scattered (the original's request at an object, +28):
	/// only then a bridge's part counts the stored target as a direct hit (RA3BridgeBuilderBehavior::splashSpares).
	/// (Round 26 D 26.6.3) test16-8 A-C's 0: the mother rocket's FocusFireKindOfFlag is empty, so its rockets go to the
	/// point with no victim (7A0C90), and their warheads' RadiusAffectsBridges is false, so the radius damage spares the
	/// bridge's parts (483DC0 +151). DamageInfo: +28 DamageType, +32 DamageFXType, +52 DeathType; +12..+24 not named
	Bool m_direct;
	/// CustomSageEngine (rules 4, E178 12-06, R44C-7: 75B330 writes the damage's +12 (the projectile going off) and +132 (it has HIT_SHIELD_SPHERE,
	/// 175: a shield caught it), E1) for 73EAE0 (RA3ShieldSphereUpdate::ra3Protect); set by DumbProjectileBehavior::detonate
	ObjectID m_ra3Shot = INVALID_ID;
	Bool m_ra3ShotHitShield = FALSE;
	void ra3SetShot( ObjectID shot, Bool hitShield, ObjectID shieldOwner = INVALID_ID )
	{ m_ra3Shot = shot; m_ra3ShotHitShield = hitShield; m_shieldOwner = shieldOwner; }
	ObjectID m_shieldOwner = INVALID_ID;	///< (the request's fifth word) whose shield it is
	/// (75B330's +133) while one lives: the blast does not reach the shield's owner, so what the shield cannot take is lost (73EAE0)
	struct KeepsRest
	{
		explicit KeepsRest( Bool on ) : m_was( s_restLost ) { s_restLost = on; }
		~KeepsRest() { s_restLost = m_was; }
		const Bool m_was;
	};
	static Bool isRestLost() { return s_restLost; }
private:
	const RA3ProjectileEnd *m_outer;
	static const RA3ProjectileEnd *s_current;
	static Bool s_restLost;
};

/** CustomSageEngine (rules 4, E269 12-16, the fifth cycle's no. 5: SHOCK_TARGET_GATE; R52TC-4: 714170 asks each effect whether it takes the
	* request's direct target first (7141CC) and skips the whole effect when it does not (7141D0), E2; t52d 1330 / 1629 / 1857: the King
	* Oni's ram at a Hammer, an Apocalypse and another vehicle ran 790D80 and never 7BEEF0, E3) while one lives, a straight shot at an
	* object runs its effects (RA3Weapon::ra3FireStraight from the ram's first contact: 790F30 -> 790D80): RA3WeaponTemplate::applyEffects
	* does not run a nugget of that weapon (depth 0) whose sayAbout refuses the target. Only this path: whether 714170 serves every
	* request with a victim is not read (E269-D7). CSE_RA3_SHOCK_TARGET_GATE_OLD=1, or not rules 4: every effect runs, as before */
class RA3StraightShot
{
public:
	explicit RA3StraightShot( ObjectID target ) : m_outer( s_target ) { s_target = target; }
	~RA3StraightShot() { s_target = m_outer; }
	static ObjectID target() { return s_target; }
	static Bool gateOn();
private:
	ObjectID m_outer;
	static ObjectID s_target;
};
/** DRAWN_HITS (742640 on the weapon's +60, E1 + E2): while one lives, that weapon template's shot is of a weapon a black hole armor draws: its effects do not ask
	* what class of target it is (AntiMask), so the flak guns that fire at a plane beside an Assault Destroyer hit the ship. A warhead is a new
	* weapon (79F930), which no armor draws: it asks. CSE_RA3_DRAWN_HITS_OLD=1: all ask, so such a shot did nothing */
class RA3DrawnShot
{
public:
	explicit RA3DrawnShot( const RA3WeaponTemplate *weapon ) : m_outer( s_weapon ) { s_weapon = weapon; }
	~RA3DrawnShot() { s_weapon = m_outer; }
	static Bool isOf( const RA3WeaponTemplate *weapon );
	/// DRAWN_WARHEAD (79C3D0, E1 + E2) while such a weapon asks whom it may fire at, its warhead's AntiMask is not asked either.
	/// CSE_RA3_DRAWN_WARHEAD_OLD=1: it is, so a missile for planes alone never left for the armor that drew it
	class Asks
	{
	public:
		explicit Asks( Bool drawn ) : m_was( s_asks ) { s_asks = drawn; }
		~Asks() { s_asks = m_was; }
		static Bool now();
	private:
		const Bool m_was;
		static Bool s_asks;
	};
private:
	const RA3WeaponTemplate *m_outer;
	static const RA3WeaponTemplate *s_weapon;
};
/// CustomSageEngine (rules 4, E272 12-18, DEATH_EVA: R52-39 = R52B-6, 79ECB0 record +0x10 -> +0x147 ShouldPlayTargetDeadEvaEvent, E2) the weapon
/// template dealing the current attemptDamage call, so Object::onDie can suppress "Unit lost" for weapons with RA3PlayTargetDeadEva = No
class RA3DamageWeaponScope
{
public:
	/// fired: the weapon whose shot it is (a warhead's: the one that launched it); of: the damage that is dealt
	explicit RA3DamageWeaponScope(const class WeaponTemplate *w, const class WeaponTemplate *fired = nullptr, const DamageInfo *of = nullptr)
		: m_prev(s_current), m_firedBefore(s_fired), m_ofBefore(s_of) { s_current = w; s_fired = fired; s_of = of; }
	~RA3DamageWeaponScope() { s_current = m_prev; s_fired = m_firedBefore; s_of = m_ofBefore; }
	static const class WeaponTemplate *current() { return s_current; }
	/// (the damage's +14, 75B330) nullptr: no weapon's nugget deals this one
	static const class WeaponTemplate *firedOf(const DamageInfo *damage) { return damage != nullptr && damage == s_of ? s_fired : nullptr; }
	/// (768FF0, E1) no weapon's, or the fired weapon's own: not a warhead's
	static Bool isInstant(const DamageInfo *damage) { return firedOf(damage) == nullptr || firedOf(damage) == s_current; }
private:
	const class WeaponTemplate *m_prev, *m_firedBefore;
	const DamageInfo *m_ofBefore;
	static const class WeaponTemplate *s_current, *s_fired;
	static const DamageInfo *s_of;
};
