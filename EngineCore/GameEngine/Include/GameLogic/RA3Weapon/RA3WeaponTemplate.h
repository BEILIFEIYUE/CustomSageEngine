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

// FILE: RA3WeaponTemplate.h ///////////////////////////////////////////////////////////////////////
// Desc:   a SAGE 2 weapon template (Red Alert 3, Uprising, C&C3) and the store that makes them
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#include "GameLogic/Weapon.h"
#include "GameLogic/RA3Weapon/RA3WeaponEffectNugget.h"
#include <functional>

class SageFXList;
class RA3Weapon;
class RA3WeaponTemplate;
class WeaponObjectFilter;
namespace Sage { struct BinaryWeaponItem; }

/// what a SAGE 2 weapon can be aimed at besides WeaponAntiMaskType's (its RequiredAntiMask / ForbiddenAntiMask), for what is not
/// in the air: it has these instead of WEAPON_ANTI_GROUND (RA3WeaponSet's victimAntiMask adds them)
enum RA3WeaponAntiMask CPP_11(: Int)
{
	WEAPON_ANTI_LAND							= 0x100,	// units on land (Red Alert 3's ANTI_GROUND)
	WEAPON_ANTI_WATER							= 0x200,	// units on the water
	WEAPON_ANTI_SUBMERGED					= 0x400,	// units below the water
	WEAPON_ANTI_STRUCTURE					= 0x800,	// buildings
	WEAPON_ANTI_LIFTED_GROUND_UNIT	= 0x1000,	// ground units lifted into the air
	WEAPON_ANTI_INFANTRY					= 0x2000,
	WEAPON_ANTI_VEHICLE						= 0x4000,
	WEAPON_ANTI_RA3_SURFACE				= WEAPON_ANTI_LAND | WEAPON_ANTI_WATER | WEAPON_ANTI_SUBMERGED | WEAPON_ANTI_STRUCTURE |
	                                WEAPON_ANTI_LIFTED_GROUND_UNIT | WEAPON_ANTI_INFANTRY | WEAPON_ANTI_VEHICLE,
};

/// CustomSageEngine (rules 4; round 24 D 24.8 (b) change 1; test16-8 case D, E3): the point a projectile fired at an object with
/// Red Alert 3 shapes goes to (the shape's centre; only the old flights ask: ra3PickContactPoint); FALSE: aim as Generals
/// does. CSE_RA3_V4AIM_OLD=1: always FALSE (Weapon.cpp)
Bool ra3AimAtGeometry( const Object *victim, Coord3D &out );
/// CustomSageEngine (rules 4; round 24 D 24.8 (b) change 2): CSE_RA3_V4AIM_OLD=1 off; Red Alert 3's game in rules 4
Bool ra3V4AimOn();
/// CustomSageEngine (rules 4, round 25 D section 8 (b) step 1): the point on the victim a projectile from `from` goes to, in the
/// victim's frame (FALSE: not this way: the shape's centre or Generals' as before); fixed: a structure's or IMMOBILE's
/// (not followed)
Bool ra3PickContactPoint( const Coord3D *from, const Object *victim, const RA3WeaponTemplate *weapon, Bool projectileIgnores,
	Coord3D &local, Bool &fixed );
/// a point in the victim's frame where it is now
void ra3ContactLocalToWorld( const Object *victim, const Coord3D &local, Coord3D &world );
/// CustomSageEngine (rules 4, E145 12-04, WPN-2) the original's ReAcquireDetailType (WeaponTemplate::getRA3ReAcquire)
enum { RA3_REACQUIRE_PRE_SHOT = 0, RA3_REACQUIRE_PER_SHOT = 1, RA3_REACQUIRE_PER_CLIP = 2, RA3_REACQUIRE_PER_ATTACK = 3,
	RA3_REACQUIRE_PRE_FIRE = 4, RA3_REACQUIRE_POST_FIRE = 5 };


/// SAGE 2's ranges (an attack range less 5, no fudge) for this game's weapons
Bool ra3RangeRules();

//-------------------------------------------------------------------------------------------------
/** A SAGE 2 weapon: Zero Hour's template with its own nuggets, times, flags and range rules */
//-------------------------------------------------------------------------------------------------
class RA3WeaponTemplate : public WeaponTemplate
{
	friend class RA3WeaponTemplateStore;

	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3WeaponTemplate, "RA3WeaponTemplate" )

public:

	enum { TEMPLATE_CLASS = 1 };

	RA3WeaponTemplate();

	virtual Int getTemplateClass() const override { return TEMPLATE_CLASS; }
	virtual void reset() override {}	///< nothing kept from game to game (no historic damage in SAGE 2's WeaponTemplate)
	virtual void postProcessLoad() override;
	virtual Weapon *createWeapon(WeaponSlotType wslot) const override;
	virtual WeaponTemplate *createCopy() const override;

	/// the SAGE 2 template a weapon template is; nullptr: it is Zero Hour's
	static const RA3WeaponTemplate *cast(const WeaponTemplate *t)
	{
		return t != nullptr && t->getTemplateClass() == TEMPLATE_CLASS ? static_cast<const RA3WeaponTemplate *>(t) : nullptr;
	}
	/// the same, for asking its flags: a template with none of them set for one of Zero Hour's
	static const RA3WeaponTemplate &of(const WeaponTemplate *t);

	virtual UnsignedInt fireWeaponTemplate
	(
		const Object *sourceObj,
		WeaponSlotType wslot,
		Int specificBarrelToUse,
		Object *victimObj,
		const Coord3D* victimPos,
		const WeaponBonus& bonus,
		Bool isProjectileDetonation,
		Bool ignoreRanges,
		Weapon *firingWeapon,
		ObjectID* projectileID,
		Bool inflictDamage
	) const override;
	virtual Real getAttackRange(const WeaponBonus& bonus) const override;
	virtual Real getMinimumAttackRange() const override;
	virtual Int getDelayBetweenShots(const WeaponBonus& bonus) const override;
	virtual Int getClipReloadTime(const WeaponBonus& bonus) const override;
	virtual Int getPreAttackDelay(const WeaponBonus& bonus) const override;
	/// (725950, 6FEBE0, the template's +324, E1) its ContactWeapon. CSE_RA3_CONTACT_FLAG_OLD=1: a range less than a cell
	virtual Bool isContactWeapon() const override;
	/// the damage expected on a target (0: none), from the summary of its nuggets the import made (its direct damage)
	virtual Real estimateWeaponTemplateDamage(
		const Object *sourceObj,
		const Object *victimObj,
		const Coord3D* victimPos,
		const WeaponBonus& bonus
	) const override;
	/// the Effect blocks (SageWeaponEffects.cpp) of a weapon without RA3 nuggets; none: its standard damage
	virtual void applyEffects(const struct WeaponHit &hit) const override {}		///< none: its nuggets (applyNuggets) are all it does
	/// WeaponCollideType's bits
	enum RA3CollideBits CPP_11(: Int)
	{
		RA3_COLLIDE_ALLIES = 1 << 0,
		RA3_COLLIDE_ENEMIES = 1 << 1,
		RA3_COLLIDE_NEUTRAL = 1 << 2,
		RA3_COLLIDE_STRUCTURES = 1 << 3,							///< not the projectile's own player's
		RA3_COLLIDE_SHRUBBERY = 1 << 4,
		RA3_COLLIDE_PROJECTILES = 1 << 5,
		RA3_COLLIDE_WALLS = 1 << 6,
		RA3_COLLIDE_SMALL_MISSILES = 1 << 7,
		RA3_COLLIDE_BALLISTIC_MISSILES = 1 << 8,
		RA3_COLLIDE_CONTROLLED_STRUCTURES = 1 << 9,		///< its own player's
		RA3_COLLIDE_MONSTERS = 1 << 10,
	};
	Int collideBitsOf( const Object *projectile, const Object *other ) const;		///< all that other counts as for it
	virtual Bool shouldProjectileCollideWith(
		const Object* projectileLauncher,
		const Object* projectile,
		const Object* thingWeCollidedWith,
		ObjectID intendedVictimID	// could be INVALID_ID for a position-shot
	) const override;
	virtual void dealStandardDamage(ObjectID sourceID, ObjectID victimID, const Coord3D *pos, const WeaponBonus& bonus, Bool isProjectileDetonation) const override {}	///< none (75A5D0)
	void standardDamageOld(ObjectID sourceID, ObjectID victimID, const Coord3D *pos, const WeaponBonus& bonus, Bool isProjectileDetonation) const;	///< (RA3WeaponTemplateOld.inl)

	/// CustomSageEngine: the time a reload takes this time: random between the shortest and the longest (ClipReloadTime =
	/// Min:<ms> Max:<ms>, Red Alert 3's weapons); logic only (it draws a random number when they differ)
	Int getClipReloadTimeForReload(const WeaponBonus& bonus) const;
	/// CustomSageEngine (R8.4): the time between shots and a reload, on average (frames), drawing no random number (the
	/// skirmish AI's estimates)
	Real getAverageDelayBetweenShots() const { return 0.5f * (m_minDelayBetweenShots + m_maxDelayBetweenShots); }
	Real getAverageClipReloadTime() const
	{
		return m_clipReloadTimeMax > m_clipReloadTime ? 0.5f * (m_clipReloadTime + m_clipReloadTimeMax) : static_cast<Real>(m_clipReloadTime);
	}
	const SageFXList* getRA3FireFX() const { return m_ra3FireFX; }
	// CustomSageEngine (Red Alert 3, R5.12)
	const AudioEventRTS& getRA3FireSoundPerClip() const { return m_ra3FireSoundPerClip; }
	/// CustomSageEngine (Red Alert 3, 2026-10-29): its FiringDuration (the middle of its range, logic frames): how long a shot is
	/// still firing (the drawing only: the Athena's converging lasers stay lit on the target meanwhile)
	UnsignedInt getRA3FiringDuration() const { return m_ra3FiringDuration; }
	/// CustomSageEngine (S3-2, IDA round 11 11.5): Red Alert 3's times, each its own as the original's weapon states have them:
	/// FiringDuration (Fire: after the shot), CoolDownDelayBetweenShots (CoolDown: before the next of the clip),
	/// ClipReloadTime (Reload), PreAttackDelay (PreFire); each Min, Max in the original's frames (15 a second, rounded up
	/// on its own), a random whole number of them in between drawn each time (none drawn when they are the same), divided
	/// by the rate of fire and truncated, then made the engine's frames (getRA3Frames; shortest: Min, nothing drawn)
	enum RA3Time { RA3_TIME_FIRING, RA3_TIME_COOLDOWN, RA3_TIME_RELOAD, RA3_TIME_PREATTACK, RA3_TIME_COUNT };
	Bool hasRA3Times() const { return m_ra3TimesGiven; }
	/// CustomSageEngine (IDA round 14, 14.2.4): Red Alert 3's PreAttackType PER_TARGET (3) or PER_POSITION (4), which the engine's
	/// PER_ATTACK stands for (0: neither)
	Int getRA3PreAttackPer() const { return m_ra3PreAttackPer; }
	const AsciiString& getRA3PreAttackWeaponName() const { return m_ra3PreAttackWeaponName; }
	const SageFXList* getRA3PreAttackFX() const { return m_ra3PreAttackFX; }
	const AsciiString& getRA3PreferredTargetBone() const { return m_ra3PreferredTargetBone; }
	Bool isRA3IgnoreTargetAsObstacle() const { return m_ra3IgnoreTargetAsObstacle; }
	Bool ra3FiringStatusAllows( const Object *source ) const;
	/// (Command & Conquer 3 60E44B, Red Alert 3 7421B0) for its choice and its reach they count only with CheckStatusFlagsInRangeChecks;
	/// the shot itself asks them all the same. (The Juggernaut's alone has it off, in both games.) CSE_CC3_DEPLOYSTYLE_OLD=1: they count
	Bool ra3ChoiceStatusAllows( const Object *source ) const;
	static Bool ra3FireStatusOn();
	static Bool ra3TargetBoneOn();
	static Bool ra3TargetObstacleOn();
	/// CustomSageEngine (IDA round 14, 14.2.1): FinishAttackOnceStarted (Weapon::ra3Finishing)
	Bool isRA3FinishAttackOnceStarted() const { return m_ra3FinishAttack; }
	/// (+134 / Red Alert 3 +10C) CombinedAttackObjectFilter: what a unit that is one with another leaves it for (nullptr: nothing)
	const RA3ObjectFilter *getCombinedAttackFilter() const { return m_combinedAttackFilter; }
	/// CustomSageEngine (F3-3, IDA round 22 A 22.1.5): Flags ATTACK_NEEDS_LINE_OF_SIGHT (the template's +172 bit 4): the attack
	/// view test of Red Alert 3's attack states (RA3FsmTable.cpp, 69FED0)
	Bool isRA3AttackNeedsLineOfSight() const { return m_ra3NeedsLineOfSight; }
	/// CustomSageEngine (rules 4, E89 11-29; CSE_RA3_WEAPON_LOS_FLAG_OLD) the same flag read by its bit (the import: RA3LineOfSightFlag);
	/// only the skirmish AI micromanager's view test reads it (RA3FsmTable.cpp)
	Bool isRA3LineOfSightFlag() const { return m_ra3LineOfSightFlag; }
	/// CustomSageEngine (rules 4, E101 11-30, the garrison aura package: AM-3; 6F9260 / 4D7410, E1) IncompatibleAttributeModifier (the
	/// template's +0x11C): the AttributeModifiers whose Category its RANGE fold leaves out (Weapon::computeBonus; the importer's
	/// RA3IncompatibleModifier; CSE_RA3_WEAPON_INCOMPAT_MOD_OLD)
	const std::vector<AsciiString> &getRA3IncompatibleModifiers() const { return m_ra3IncompatibleModifiers; }
	/// CustomSageEngine (rules 4, r28 B 8.10): Flags IGNORE_WALL_RELATIONSHIP (the template's +172 bit 10): 713950 item 4 lets a wall
	/// victim through whatever the relationship (RA3CrushRules.cpp, ra3WeaponAffectsVictim)
	Bool isRA3IgnoreWallRelationship() const { return m_ra3IgnoreWallRelationship; }
	/// Flags IGNORE_ENCLOSURE_CHECK (the template's +172 bit 11; 7D7B30 E1): its shots at a place pass the domes
	Bool isRA3IgnoreEnclosure() const { return m_ra3IgnoreEnclosure; }
	/// (7142D0, E1) what its nuggets would do to that object now, each by its own filters, added up; RA3WeaponEffectNugget::estimateAll
	void ra3ExpectNuggets(const RA3WeaponHitContext &hit, const Object *victim, ObjectID shot) const;	///< (7147A0) each of its effects is on its way
	Real ra3EstimateNuggets(const Object *source, const Object *victim, const WeaponBonus &bonus) const;
	/// CustomSageEngine (rules 4, result-A package 2 A; R40A-2 / R41B-1, E1 + E2): HoldDuringReload (the template's +297): its unit
	/// frozen while it reloads (7BDF60; Weapon::reloadWithBonus, AIUpdateInterface::ra3StartFreezeFrom)
	Bool isRA3HoldDuringReload() const { return m_ra3HoldDuringReload; }
	/// CustomSageEngine (rules 4, result-A package 2 B; R40A-4 / R41B-2, E1 + E2): Flags FORCE_EMPTY_ENTIRE_CLIP (the template's +172
	/// bit 9): its unit takes no command during each shot's Fire (7AD5F0 / 742510; Weapon::privateFireWeapon, ra3StartBusy)
	Bool isRA3ForceEmptyEntireClip() const { return m_ra3ForceEmptyClip; }
	/// CustomSageEngine (rules 4, E203 12-07, 8c RELOAD_STOPS: WPN-11 / R44C-18; 742510's Bit_at172(+0x60, 5), E1): Flags RELOAD_WHEN_ATTACK_STOPS
	/// (the template's +172 bit 5): its Fire ending with rounds left and no fire request enters the Reload (Weapon::ra3EnterAfterFire)
	Bool isRA3ReloadWhenAttackStops() const { return m_ra3ReloadWhenStops; }
	/// CustomSageEngine (rules 4, E178 12-06, WPN-19 / MCB1-5: Flags bit 7 NOT_ATTRACTED_BY_MAGNETS, the template's +172 & 0x80, 757060 E1): a black
	/// hole armor does not turn the unit firing it on itself (RA3MagneticEffectUpdate, CSE_RA3_MAGNET_PULL_OLD)
	Bool isRA3NotAttractedByMagnets() const { return m_ra3NotAttracted; }
	/// CapableOfFollowingWaypoints (+307); read only with the old switches of the chase, which now asks isRA3ChaseWeapon
	Bool isRA3CapableOfFollowingWaypoints() const { return m_ra3FollowsWaypoints; }
	Int getRA3IdleAfterFiring() const { return m_ra3IdleAfterFiring; }		///< (6DC930) below 0: none
	Bool isRA3BombardType() const { return m_ra3BombardType; }		///< (79B8D0) never chosen for a target, only as its slot's first
	/// ChaseWeapon (+304): 836700 asks it: only such a weapon's chase is leashed by its path
	Bool isRA3ChaseWeapon() const { return m_ra3ChaseWeapon; }
	/// CustomSageEngine (rules 4, E145 12-04, the weapon package one: WPN-3; 742470 E1): InstantLoadClipOnActivate (the template's +319): a
	/// new weapon of it (Weapon::ra3StartNew), or one its unit's toggle reloads (Weapon::ra3ToggleReload), is full at once
	Bool isRA3InstantLoadClip() const { return m_ra3InstantLoadClip; }
	/// CustomSageEngine (rules 4 in use, E253 12-14, the fourth cycle's no. 3 SYNC_AMMO: R51-82 = R51E-14 / -15, 75A210 75A2D3 reads the new weapon's
	/// template +0xAC (Flags) bit 1, E2) Flags SYNC_AMMO_ON_ACTIVATE (the importer's RA3SyncAmmoOnActivate; the data's two: the Century
	/// bomber's and the Vindicator's Air Power weapons): put in its slot at a weapon set change it takes the rounds of the one before, at most
	/// its clip (Weapon::ra3SyncAmmoFrom)
	Bool isRA3SyncAmmoOnActivate() const { return m_ra3SyncAmmo; }
	/// CustomSageEngine (rules 4, f3d; IDA round 23 B 23.3.3): 725950 / 713770's fields (the importer's RA3* lines): the height bonus
	/// (RangeBonusMinHeight +12, RangeBonus +16, RangeBonusPerFoot +20), RestrictedHeightRange (+168),
	/// UseCenterForRangeCheck (+325), ContactWeapon (+324): Weapon::getRA3Reach, RA3FsmTable.cpp's objectInRange
	Real getRA3RangeBonusMinHeight() const { return m_ra3RangeBonusMinHeight; }
	Real getRA3RangeBonus() const { return m_ra3RangeBonus; }
	Real getRA3RangeBonusPerFoot() const { return m_ra3RangeBonusPerFoot; }
	Real getRA3RestrictedHeightRange() const { return m_ra3RestrictedHeightRange; }
	Bool isRA3UseCenterForRangeCheck() const { return m_ra3UseCenterForRange; }
	/// CustomSageEngine (Red Alert 3, rules 4, round 25 D section 8 (b) step 1): aimed at the victim's position (IgnoresContactPoints)
	Bool isRA3IgnoresContactPoints() const { return m_ra3IgnoresContactPoints; }
	/// CustomSageEngine (rules 4, E272 12-18, DEATH_EVA: R52-39 = R52B-6, 79ECB0 +0x147, E2) ShouldPlayTargetDeadEvaEvent
	Bool isRA3PlayTargetDeadEva() const { return m_ra3PlayTargetDeadEva; }
	Bool isRA3RevealShroudOnFire() const { return m_ra3RevealShroudOnFire; }
	Int getRA3VirtualDamage() const { return m_ra3VirtualDamage; }
	Bool isRA3ContactWeapon() const { return m_ra3ContactWeapon; }
	Bool isRA3CheckStatusFlagsInRangeChecks() const { return m_ra3CheckStatusFlagsInRangeChecks; }
	Real getRA3AimAside() const { return m_ra3AimAside; }	///< AimDirection: how far round from its front it aims (712EE0)
	Bool hasRA3AimDirection() const { return m_ra3HasAimDirection; }
	const Coord3D& getRA3AimDirection() const { return m_ra3AimDirection; }
	/// IDA round 14 switch: CSE_RA3_WEAPON14_OLD=1, PER_TARGET / PER_POSITION and FinishAttackOnceStarted as before
	static Bool ra3Round14On();
	Int getRA3Frames(RA3Time which, Real rateOfFire, Bool shortest = FALSE) const;
	Int getRA3PreAttackFrames(Real preAttackBonus) const;
	/// CustomSageEngine (rules 4, f3d; IDA round 23 B 23.3.5): one of Red Alert 3's times' Min / Max in the original's frames (15 a
	/// second), nothing drawn (RA3FsmTable.cpp's 7F6760: the means of PreAttackDelay and FiringDuration)
	UnsignedInt getRA3TimeMin(RA3Time which) const { return m_ra3Times[which][0]; }
	UnsignedInt getRA3TimeMax(RA3Time which) const { return m_ra3Times[which][1]; }
	const AudioEventRTS& getRA3FiringLoopSound() const { return m_ra3FiringLoopSound; }
	Bool getRA3FiringLoopSoundStopsOnReload() const { return m_ra3FiringLoopSoundStopsOnReload; }
	Bool isRA3ProjectileSelf() const { return m_ra3ProjectileSelf; }
	Bool isRA3ScatterAlways() const { return m_ra3ScatterAlways; }
	Bool isRA3ProjectileSelfUsesPathfinder() const { return m_ra3ProjectileSelfUsesPathfinder; }
	Bool isRA3UpdateBarrelConditions() const { return m_ra3UpdateBarrelConditions; }
	Bool isRA3FromUprising() const { return m_ra3FromUprising; }
	/// CustomSageEngine (Red Alert 3, R11.2 (8)): a warhead's HitStoredTarget: at a projectile's end it lands on the target the shot
	/// was fired at (when its HitStoredObjectFilter, if it has one, takes it: getRA3HitStoredFilter), not where the
	/// projectile is (RA3ProjectileEnd, WeaponEffect.h)
	Bool isRA3HitStoredTarget() const { return m_ra3HitStoredTarget; }
	/// CustomSageEngine (Red Alert 3, R11.5): ScaleAttackRangeByAmmoRemaining (Weapon::getAttackRange)
	Bool isRA3ScaleRangeByAmmo() const { return m_ra3ScaleRangeByAmmo; }
	const class WeaponObjectFilter *getRA3HitStoredFilter() const { return m_ra3HitStoredFilter; }
	/// CustomSageEngine (R11.2 (3)): Red Alert 3's ForbiddenAntiMask: a target with any of these classes is not for it
	Int getForbiddenAntiMask() const { return m_forbiddenAntiMask; }
	/// CustomSageEngine (R11.2 (3)): Red Alert 3's weapons: whether every effect that says (a filter, the warhead's) refuses the
	/// targeted object (a dog's bite at a tank: each of its nuggets excludes VEHICLE); then it cannot target it
	Bool ra3EffectsRefuse(const Object *victim, const Object *source, Int depth = 0, Bool isForced = FALSE) const;
	/// CustomSageEngine (R11.2 (4)): Red Alert 3's weapons: whether one of its nuggets is legal against the object and counts as an
	/// attack (WeaponNuggetCheck; one without nuggets: always)
	Bool ra3NuggetsAllow(const Object *victim, const Object *source, Int depth = 0, Bool isForced = FALSE) const;
	/// (725BA0, E1) as the computer's units ask it: whoever's the target is, the weapon takes its class and does something to it
	Bool ra3WouldDo(const Object *victim, const Object *source) const;
	/// its nuggets in the data's order (not owned)
	const std::vector<const class RA3WeaponEffectNugget*> &getNuggets() const { return m_nuggets; }
	/// whether the importer gave its nuggets (RA3Nuggets = Yes, then an RA3Nugget block for each)
	Bool hasRA3Nuggets() const { return m_ra3NuggetsGiven; }
	/// CustomSageEngine (R11.2 (5)): Red Alert 3's minimum range as its slots choose by it (MinimumAttackRange - 5, at least 0)
	Real getRA3MinimumAttackRange() const { return m_minimumAttackRange > 5.0f ? m_minimumAttackRange - 5.0f : 0.0f; }
	/// CustomSageEngine (R11.2 (5), (7)): Red Alert 3's MeleeWeapon (PREFER_LEAST_MOVEMENT counts the whole distance)
	/// CustomSageEngine (rules 4, E145 12-04, the weapon package two: WPN-1) CanFireWhileMoving (+298)
	Bool isRA3CanFireWhileMoving() const { return m_ra3CanFireWhileMoving; }
	/// CustomSageEngine (rules 4, E145 12-04, the weapon package two: WPN-2) ReAcquireDetailType (+180): RA3_REACQUIRE_*
	Int getRA3ReAcquire() const { return m_ra3ReAcquire; }
	Bool isRA3MeleeWeapon() const { return m_ra3MeleeWeapon; }
	/// a Red Alert 3 weapon's nuggets where its shot lands; none that acts: its standard damage
	void applyNuggets(const RA3WeaponHitContext &hit) const;
	/// CustomSageEngine (rules 4, E204 12-08, the damage leftovers 8f-1: NUGGET_FRAMES) its effects now, as WeaponStore::update runs a delayed one (a
	/// Delayed effect of 0 frames: 75B78B, none later)
	void ra3DealNow(ObjectID sourceID, ObjectID victimID, const Coord3D *pos, const WeaponBonus &bonus, Bool forced = FALSE) const { dealDamageInternal(sourceID, victimID, pos, bonus, FALSE, INVALID_ID, forced); }
	/// CustomSageEngine (rules 4, E248 12-13, BITE_SPLIT) no projectile object, a Warhead effect and another that acts where it hits (not Warhead, not
	/// InformTarget): a ProjectileSelf weapon whose nuggets RA3SelfProjectileUpdate splits (the others at the fire, the warheads at the landing)
	Bool ra3HasSplitEffects() const;
	/// the warhead its projectile carries (its first ProjectileNugget's WarheadTemplate; the original launches one for each); nullptr: none
	const RA3WeaponTemplate *ra3Warhead() const;
	/// (77B6C0) MinWeaponSpeed and MaxWeaponSpeed, a frame's; a projectile's speed is drawn between them when WeaponSpeed is 0
	Real getRA3SpeedLow() const { return m_ra3SpeedLow; }
	Real getRA3SpeedHigh() const { return m_ra3SpeedHigh; }
	/// WeaponSpeed as the data has it, a frame's (getWeaponSpeed: its projectile's own)
	Real getRA3SpeedAsWritten() const { return m_ra3SpeedAsWritten; }
	Bool isRA3SpeedDrawn() const { return m_ra3SpeedDrawn; }
	/// (8f-1: VET_PROJECTILE) the projectile its shot `index` (0: ProjectileObject's) makes from that shooter: a veteran one or `normal`
	const ThingTemplate *ra3VetProjectile(const Object *sourceObj, Int index, const ThingTemplate *normal) const;
	/// (8f-1: VET_PROJECTILE) every RA3VetProjectile object named (RA3Game::prepareMap imports those the engine has not got, last)
	static const std::vector<AsciiString> &ra3VetProjectileNames();

private:
	const SageFXList* m_ra3FireVeteranFX = nullptr;	///< (+100) in place of m_ra3FireFX from a HEROIC shooter
	const SageFXList* m_ra3PreAttackFX = nullptr;		///< (+108) as its PreFire begins (79FAC0)
	AsciiString m_ra3CountsAsName;	///< (+252 -> +4) UseAsWarheadForDamageCalculations: its damage is counted with this one's (7142D0)
	const SageFXList* m_ra3FireFX = nullptr;														///< Red Alert 3 / Uprising standalone FireFX (Stage 8 -> RA3WeaponTemplate)
	Int m_clipReloadTimeMax;								///< CustomSageEngine: the longest reload (frames); the same as m_clipReloadTime but for Red Alert 3's weapons
	Int m_forbiddenAntiMask;								///< CustomSageEngine (R11.2 (3)): Red Alert 3's ForbiddenAntiMask
	/// Red Alert 3's nuggets in the data's order (not owned; RA3Weapon/RA3WeaponEffectNugget.h), and a warhead's FX where it hits
	std::vector<const class RA3WeaponEffectNugget*> m_nuggets;
	const class SageFXList *m_ra3ImpactFX = nullptr;
	Bool m_ra3NuggetsGiven;
	Bool m_ra3MeleeWeapon;
	/// CustomSageEngine: Red Alert 3's ScatterRadiusVsType: the scatter radius against the objects a filter takes, instead of
	/// ScatterRadius (the first that matches; filters not owned, see WeaponEffect.h)
	std::vector<std::pair<Real, const class WeaponObjectFilter*> > m_scatterVsType;
	/// CustomSageEngine (Red Alert 3, R5.10): a weapon of several projectiles (its ProjectileNuggets, the Naginata's torpedo spread):
	/// "RA3Projectile = <object> <x> <y>", one each, the first being ProjectileObject's; each is launched at a place that
	/// far from the shooter (AttackOffset: x towards where it fires, y to its left)
	struct RA3Projectile
	{
		AsciiString m_name;
		Real m_x;
		Real m_y;
		Int m_barrelOverride = -1;
	};
	std::vector<RA3Projectile> m_ra3Projectiles;
	/// CustomSageEngine (rules 4, E204 12-08, the damage leftovers 8f-1: VET_PROJECTILE) "RA3VetProjectile = <index> <level> <object>" (ra3VetProjectile)
	struct RA3VetProjectile
	{
		Int m_index;
		Int m_level;
		AsciiString m_name;
	};
	std::vector<RA3VetProjectile> m_ra3VetProjectiles;
	/// CustomSageEngine (Red Alert 3, R5.11): one without an AttackOffset goes where the weapon aims (the V4's MIRV: ten rockets onto
	/// the target), each but the first with a scatter of its own (ScatterIndependently)
	Bool m_ra3ScatterIndependently;
	Bool m_ra3ScatterAlways = FALSE;                ///< Uprising ScatterAlways (RU1-16: 0x786C90 +301)
	Bool m_ra3ProjectileSelfUsesPathfinder = FALSE; ///< Uprising ProjectileSelfUsesPathfinder (RU1-16: 0x786C90 +336)
	Bool m_ra3UpdateBarrelConditions = FALSE;       ///< Uprising UpdateBarrelModelConditions (RU1-16: 0x786C90 +320)
	Bool m_ra3FromUprising = FALSE;                 ///< Uprising WeaponTemplate source tag for ScatterAlways gate
	AsciiString m_ra3PreAttackWeaponName;           ///< RAU 1.0 / E275 PREATTACK_WEAPON (7AD3E0 -> 79FAC0): PreAttackWeapon
	AsciiString m_ra3PreferredTargetBone;           ///< (E275, TARGET_BONE: 747810 -> 725D90) PreferredTargetBone
	std::vector<AsciiString> m_ra3RequiredFiringStatuses;  ///< (E275, FIRE_STATUS: 6FEB30) RequiredFiringObjectStatus
	std::vector<AsciiString> m_ra3ForbiddenFiringStatuses; ///< (E275, FIRE_STATUS: 6FEB30) ForbiddenFiringObjectStatus
	Bool m_ra3IgnoreTargetAsObstacle = FALSE;       ///< (E275, TARGET_OBSTACLE: Flags bit 6, 7F6B40 / 82B930)
	/// CustomSageEngine (Red Alert 3, IDA round 15, 15.1.2-3): HitPercentage (below 1: a roll a shot, unless it scatters; RA3HitPercentage)
	Real m_ra3HitPercentage = 1.0f;
	/// CustomSageEngine (Red Alert 3, rules 4, round 25 D section 8 (b) step 1): IgnoresContactPoints (isRA3IgnoresContactPoints)
	Bool m_ra3IgnoresContactPoints = FALSE;
	Bool m_ra3PlayTargetDeadEva = TRUE;	///< (E272, DEATH_EVA) ShouldPlayTargetDeadEvaEvent (RA3PlayTargetDeadEva)
	Bool m_ra3CheckStatusFlagsInRangeChecks = TRUE;
	Real m_ra3AimAside = 0.0f;
	Bool m_ra3HasAimDirection = FALSE;
	Coord3D m_ra3AimDirection = {0.0f, 0.0f, 0.0f};
	Bool m_ra3RevealShroudOnFire = FALSE;	///< RevealShroudOnFire (0x75A5D0 -> 0x6FBA90 -> 0x992EC0)
	Real m_ra3SpeedLow = 0.0f;		///< MinWeaponSpeed
	Real m_ra3SpeedHigh = 0.0f;		///< MaxWeaponSpeed
	Real m_ra3SpeedAsWritten = 0.0f;	///< WeaponSpeed
	Bool m_ra3SpeedDrawn = FALSE;	///< WeaponSpeed is 0
	Int m_ra3CollidesWith = -1;	///< ProjectileCollidesWith, a RA3CollideBits; -1: by m_collideMask
	Int m_ra3VirtualDamage = 0;	///< VirtualDamage (0=NONE, 1=SOLO, 2=SHARE)
	/// CustomSageEngine (Red Alert 3, R5.13): the shooter itself is the projectile (ProjectileSelf: the Sickle's leap; its
	/// RA3SelfProjectileUpdate flies it, RA3SpecialAbilityUpdate)
	Bool m_ra3ProjectileSelf;
	/// CustomSageEngine (Red Alert 3, R11.2 (8)): isRA3HitStoredTarget, getRA3HitStoredFilter (the filter not owned, WeaponEffect.h)
	Bool m_ra3HitStoredTarget;
	Bool m_ra3ScaleRangeByAmmo;
	const class WeaponObjectFilter *m_ra3HitStoredFilter;
	/// CustomSageEngine (Red Alert 3, R5.12): its sound once a clip (the first shot of it: FireSoundPerClip, the conscript's
	/// burst), and while it fires (FiringLoopSound, on during its reloads unless RA3FiringLoopSoundStopsOnReload)
	AudioEventRTS m_ra3FireSoundPerClip;
	UnsignedInt m_ra3FiringDuration = 0;
	UnsignedInt m_ra3Times[RA3_TIME_COUNT][2] = {};	///< (S3-2) frames: hasRA3Times
	struct Shot;		///< (fireWeaponTemplate) one shot and its steps
public:
	/// its shots at a place stray by the weapon's own memory (RA3Weapon::ra3StrayFor), not in fireWeaponTemplate: a Red Alert 3 weapon, not
	/// Uprising's (its executable not read for this), unless CSE_RA3_SCATTER_PLACE_OLD=1
	Bool ra3PlaceStrays() const;
	/// (713BD0 with no object) a place within ScatterRadius of it, all round, as high as it: the way drawn when there is a radius, the angle always
	Coord3D ra3StrayedFrom( const Coord3D &place ) const;
	/// its misses at an object are settled when the weapon chooses its aim point (RA3Weapon::ra3Reacquire), not as it fires: MISS_KEPT, a
	/// Red Alert 3 weapon, not Uprising's; CSE_RA3_MISS_KEPT_OLD=1: as it fires
	Bool ra3KeepsMisses() const;
	/// (6F9550, 713BD0) a miss of that object now, and where it lands: at a scatter radius against it always, else by HitPercentage
	Bool ra3RollMiss( const Object *source, const Object *victim, Coord3D &lands ) const;
	/// (6F9460) the radius it scatters in against that object
	Real ra3ScatterAt( const Object *source, const Object *victim ) const;
private:
	Real aimShot( Shot &shot ) const;
	Bool shotReaches( const Shot &shot, Real distSqr, Bool ignoreRanges ) const;
	void drawShot( const Shot &shot, const Weapon *weapon ) const;
	void strayShot( Shot &shot ) const;
	void logMiss( const Shot &shot, Real dx, Real dy ) const;
	UnsignedInt strikeShot( const Shot &shot, Bool inflictDamage ) const;
	void launchShot( const Shot &shot, ObjectID *projectileID ) const;
	void fireNuggets( const Shot &shot, ObjectID *projectileID ) const;
	Object *launchNugget( const Shot &shot, size_t which, Object *victim, const Coord3D &place ) const;
	Bool hasAttackOffset( size_t which ) const;	///< (6F9C30) that ProjectileNugget has an AttackOffset
	Bool ra3ShotNuggetsOn() const;
	Bool ra3HitsWithFlame( const Object *holder, Int depth = 0 ) const;	///< (78C800, 4)
	void ra3NoteOnItsWay( const Shot &shot, size_t which, ObjectID projectile ) const;	///< (776A20) which: of its ProjectileNuggets
	Bool m_ra3TimesGiven = FALSE;
	Int m_ra3PreAttackPer = 0;				///< (IDA round 14) getRA3PreAttackPer
	const RA3ObjectFilter *m_combinedAttackFilter = nullptr;	///< getCombinedAttackFilter
	Bool m_ra3FinishAttack = FALSE;		///< (IDA round 14) isRA3FinishAttackOnceStarted
	Bool m_ra3NeedsLineOfSight = FALSE;	///< (F3-3) isRA3AttackNeedsLineOfSight
	Bool m_ra3LineOfSightFlag = FALSE;	///< (E89) isRA3LineOfSightFlag
	std::vector<AsciiString> m_ra3IncompatibleModifiers;	///< (E101) getRA3IncompatibleModifiers
	Bool m_ra3IgnoreEnclosure = FALSE;		///< isRA3IgnoreEnclosure
	Bool m_ra3IgnoreWallRelationship = FALSE;	///< (r28 B 8.10) isRA3IgnoreWallRelationship
	Bool m_ra3HoldDuringReload = FALSE;	///< (result-A package 2 A) isRA3HoldDuringReload
	Bool m_ra3ForceEmptyClip = FALSE;	///< (result-A package 2 B) isRA3ForceEmptyEntireClip
	Bool m_ra3ReloadWhenStops = FALSE;	///< (E203 12-07, 8c RELOAD_STOPS) isRA3ReloadWhenAttackStops
	Bool m_ra3NotAttracted = FALSE;	///< (E178 12-06, WPN-19) isRA3NotAttractedByMagnets
	Bool m_ra3BombardType = FALSE;		///< (+321)
	Int m_ra3IdleAfterFiring = -1;		///< (+56) IdleAfterFiringDelaySeconds, in frames
	Bool m_ra3FollowsWaypoints = FALSE;	///< (round 24 B) isRA3CapableOfFollowingWaypoints
	Bool m_ra3ChaseWeapon = FALSE;		///< (round 25 B) isRA3ChaseWeapon
	Bool m_ra3InstantLoadClip = FALSE;	///< (E145 12-04, WPN-3) isRA3InstantLoadClip
	Bool m_ra3SyncAmmo = FALSE;    ///< (E253 12-14, SYNC_AMMO) isRA3SyncAmmoOnActivate
	Bool m_ra3CanFireWhileMoving = FALSE;	///< (E145 12-04, the weapon package two: WPN-1) isRA3CanFireWhileMoving
	Int m_ra3ReAcquire = RA3_REACQUIRE_PER_SHOT;	///< (E145 12-04, the weapon package two: WPN-2) getRA3ReAcquire
	Real m_ra3RangeBonusMinHeight = 0.0f;	///< (f3d) getRA3RangeBonusMinHeight
	Real m_ra3RangeBonus = 0.0f;			///< (f3d) getRA3RangeBonus
	Real m_ra3RangeBonusPerFoot = 0.0f;		///< (f3d) getRA3RangeBonusPerFoot
	Real m_ra3RestrictedHeightRange = 0.0f;	///< (f3d) getRA3RestrictedHeightRange
	Bool m_ra3UseCenterForRange = FALSE;	///< (f3d) isRA3UseCenterForRangeCheck
	Bool m_ra3ContactWeapon = FALSE;		///< (f3d) isRA3ContactWeapon
	AudioEventRTS m_ra3FiringLoopSound;
	Bool m_ra3FiringLoopSoundStopsOnReload;
	void launchRA3Projectiles( const Shot &shot, const Object *sourceObj, Object *mainProjectile, const Coord3D *towards, const Coord3D *aim,
		WeaponSlotType wslot, Int specificBarrelToUse, const Object *victimObj ) const;

protected:

	virtual void dealDamageInternal(ObjectID sourceID, ObjectID victimID, const Coord3D *pos, const WeaponBonus& bonus, Bool isProjectileDetonation) const override
	{
		dealDamageInternal(sourceID, victimID, pos, bonus, isProjectileDetonation, INVALID_ID, FALSE);
	}
	/// intendedID: whom the shot was meant for; forced: a force attack
	void dealDamageInternal(ObjectID sourceID, ObjectID victimID, const Coord3D *pos, const WeaponBonus& bonus, Bool isProjectileDetonation,
		ObjectID intendedID, Bool forced) const;
};

//-------------------------------------------------------------------------------------------------
/** The store of every weapon template: Zero Hour's (from INI) and SAGE 2's (from the game's binary assets), with the delayed
	damage of both. TheWeaponStore is this same object */
//-------------------------------------------------------------------------------------------------
class RA3WeaponTemplateStore : public WeaponStore
{
	friend class RA3WeaponTemplate;

public:
	/// CustomSageEngine (Red Alert 3, R5.9): the same whatever the ranges (Weapon::forceFireWeaponAt / forceFireWeapon)
	void createAndForceFireTempWeapon(const WeaponTemplate* w, const Object *source, Object *target);
	void createAndForceFireTempWeapon(const WeaponTemplate* w, const Object *source, const Coord3D* pos);
	void bindFromSageBinary(const Sage::BinaryWeaponItem &item);
	/// the veteran projectiles named so far (ra3VetProjectileNames) are forgotten: the weapons are read anew
	static void forgetVetProjectileNames();

	/// the delayed damage just set is one nugget's alone (its DelayTimeSeconds); fired: RA3WeaponHitContext::firedWeapon
	void ra3SetLastDelayedNugget(const RA3WeaponEffectNugget *nugget, const RA3WeaponTemplate *fired)
	{
		if (m_delayed.empty())
			return;
		m_delayed.back().m_ra3Nugget = nugget;
		m_delayed.back().m_ra3Fired = fired;
	}
	/// CustomSageEngine (rules 4, E205 12-08, the damage leftovers 8f-2: DELAY_VICTIMS) the delayed damage just set, its victims fixed (the Delayed effect)
	void ra3FixLastDelayed(const std::vector<RA3FixedVictim> &fixed)
	{
		if (!m_delayed.empty())
		{
			m_delayed.back().m_ra3Fixed = fixed;
			m_delayed.back().m_ra3HasFixed = TRUE;
		}
	}
	/// CustomSageEngine (rules 4, E222 12-12, 10'-b DELAY_RECORD_PHASE) the delayed damage just set has its records whole (the Delayed effect):
	/// delivered at F+T+1's segment 1 by ra3DeliverRecords, not by update
	void ra3MarkLastRecord();
	/// the last record as one for each number of frames its victims have it later
	void ra3SpreadLastRecord(const std::function<UnsignedInt(const RA3FixedVictim &)> &later);
	/// (E222, DELAY_RECORD: R49-14, 78E560 Object_onFrame at segment 1's end, E1 + E2; t50e LD, E3) the records due (their frame passed:
	/// F+T+1) delivered: GameLogic::update before the objects' frame start, in the records' order: 78E360 gives each object its own
	/// (ra3TakeDueRecords, ra3DeliverRecordsTo), this only with that one's old switch
	void ra3DeliverRecords( UnsignedInt now );
	/// (78E360, E1: each object has its own records) the ones due are set aside, then each object gets its own in the order they were made, last
	/// those of the kinds that fix no victims. All inside one step of a frame: nothing of it is saved
	void ra3TakeDueRecords( UnsignedInt now );
	/// those made after the `after`th thing kept (0: from the first) and up to the `upTo`th
	void ra3DeliverRecordsTo( const Object *victim, UnsignedInt after = 0, UnsignedInt upTo = 0xFFFFFFFF );
	/// the number of the next thing kept for an object: a record's, or a kill's (RA3ObjectExtension::killNow)
	UnsignedInt ra3TakeOrder() { return ++m_ra3LastOrder; }
	void ra3DeliverOtherRecords();
	/// CustomSageEngine (rules 4, E222 12-12, the 10' leftovers 10'-b TW1) while one is alive the next weapon createAndFireTempWeapon /
	/// createAndForceFireTempWeapon makes is a state weapon (StrafeAreaUpdate's: 6FE970 makes it in the original, it draws), that one only
	struct RA3StateWeaponScope
	{
		RA3StateWeaponScope();
		~RA3StateWeaponScope();
	};
	/// CustomSageEngine (rules 4, E222 12-12, 10'-b R50-28 (1)) while one is alive the next temporary weapon made is an ability's (7CBA60's: its one
	/// contact point at its victim), that one only
	struct RA3AbilityWeaponScope
	{
		RA3AbilityWeaponScope();
		~RA3AbilityWeaponScope();
	};
	/// CustomSageEngine (rules 4, E222 12-12, the 10' leftovers 10'-b E205-DDI; R50-36) a Red Alert 3 game of rules 4 unless CSE_RA3_DDI_SAVE_OLD=1:
	/// GameLogic's save version 12 with the delayed damage
	static Bool ra3DdiSaveOn();
	/// (E222, DDI) GameLogic::xfer's version: 12 when saving with ra3DdiSaveOn, when loading in a Red Alert 3 game; else base (10 / 11)
	static Int ra3GameLogicVersion( Xfer *xfer, Int base );
	/// (E222, DDI) the delayed damage (m_weaponDDI, its records) saved / loaded (appended), its own version 1
	void ra3XferDelayed( Xfer *xfer );
	/// (E222, DDI; TEST-ONLY: the scenario runner's "ddisave") the delayed damage written as ra3XferDelayed writes it and read back in
	/// place; TRUE: what was read writes the same bytes and the whole was read
	Bool ra3SaveRoundTrip( Int &before, Int &after );
	/// (E222, DDI) the delayed damage records now
	Int ra3DelayedCount() const { return (Int)m_delayed.size(); }

	RA3WeaponTemplateStore();
	virtual ~RA3WeaponTemplateStore() override;

	virtual void update() override;

	virtual void createAndFireTempWeapon(const WeaponTemplate* w, const Object *source, const Coord3D* pos) override;
	virtual void createAndFireTempWeapon(const WeaponTemplate* w, const Object *source, Object *target) override;
	virtual void handleProjectileDetonation( const WeaponTemplate* w, const Object *source, const Coord3D* pos, WeaponBonusConditionFlags extraBonusFlags, Bool inflictDamage = TRUE ) override;
	virtual void setDelayedDamage(const WeaponTemplate *weapon, const Coord3D* pos, UnsignedInt whichFrame, ObjectID sourceID, ObjectID victimID, const WeaponBonus& bonus) override;

	/// the SAGE 2 template of that name; nullptr: none, or it is Zero Hour's
	const RA3WeaponTemplate *findRA3WeaponTemplate(const AsciiString &name) const { return RA3WeaponTemplate::cast(findWeaponTemplate(name)); }

protected:

	virtual WeaponTemplate *createTemplate() const override;
	virtual void deleteAllDelayedDamage() override;
	RA3WeaponTemplate *newRA3WeaponTemplate(const AsciiString &name);

private:

	/// damage due on a later frame: a weapon's, or one nugget's
	struct DelayedDamage
	{
		const WeaponTemplate *m_delayedWeapon;			///< if delayed damage is pending, the weapon to deal the damage
		Coord3D m_delayDamagePos;										///< where to do the delay damage when it's time
		UnsignedInt m_delayDamageFrame;							///< frames we do the damage
		ObjectID m_delaySourceID;										///< who dealt the damage (by ID since it might be dead due to delay)
		ObjectID m_delayIntendedVictimID;						///< who the damage was intended for (or zero if no specific target)
		WeaponBonus m_bonus;												///< the weapon bonus to use
		/// CustomSageEngine (Red Alert 3, R11.2 (8)): fired at a projectile's end (RA3ProjectileEnd, WeaponEffect.h): its stored
		/// target and where it was, for the warheads when it lands
		Bool m_ra3End;
		ObjectID m_ra3StoredTarget;
		Coord3D m_ra3EndAt;
		Bool m_ra3Direct;		///< (rules 4, round 24 D (d)) RA3ProjectileEnd::m_direct
		std::vector<RA3FixedVictim> m_ra3Fixed;	///< CustomSageEngine (rules 4, E205 12-08, 8f-2: DELAY_VICTIMS) its victims, fixed at the hit
		Bool m_ra3HasFixed = FALSE;
		Bool m_ra3Record = FALSE;	///< CustomSageEngine (rules 4, E222 12-12, 10'-b DELAY_RECORD_PHASE) delivered by ra3DeliverRecords (F+T+1)
		const RA3WeaponEffectNugget *m_ra3Nugget = nullptr;	///< that nugget's alone (not owned), else the weapon's whole damage
		const RA3WeaponTemplate *m_ra3Fired = nullptr;	///< (the record keeps it, 75B330) RA3WeaponHitContext::firedWeapon
		UnsignedInt m_ra3HitFrame = 0;	///< (E222, DELAY_RECORD) the hit's frame F
		UnsignedInt m_ra3Order = 0;		///< ra3TakeOrder; 0: from a save without them, before all others
		Bool m_ra3Forced = FALSE;	///< (rules 4, CSE_RA3_FORCE_ATTACK_FRIEND_OLD: 0x790D80 -> 0x6FB7D0) force-attack flag at shot/detonation
	};

	static void ra3DealDelayed(const DelayedDamage &d);
	void dealUnrecorded( UnsignedInt now );		///< (RA3WeaponTemplateOld.inl)

	std::list<DelayedDamage> m_delayed;
	std::list<DelayedDamage> m_due;		///< ra3TakeDueRecords'
	UnsignedInt m_ra3LastOrder = 0;
};

extern RA3WeaponTemplateStore *TheRA3WeaponStore;
