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

// FILE: RA3Weapon.h ///////////////////////////////////////////////////////////////////////////////
// Desc:   a SAGE 2 weapon on an object: pre-fire, fire, cool down, reload
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#include "GameLogic/RA3Weapon/RA3WeaponTemplate.h"

Bool ra3TempDrawsLog();	///< the temporary weapons' draws logged

//-------------------------------------------------------------------------------------------------
/** A weapon of a RA3WeaponTemplate */
//-------------------------------------------------------------------------------------------------
class RA3Weapon : public Weapon
{
	friend class RA3WeaponTemplate;
	friend class RA3WeaponTemplateStore;
	friend struct Ra3PreFirePointScope;
	friend class RA3WeaponSet;

	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3Weapon, "RA3Weapon" )

private:

	RA3Weapon(const RA3Weapon &);						// not made
	RA3Weapon &operator=(const RA3Weapon &);	// not made

protected:

	RA3Weapon(const RA3WeaponTemplate *tmpl, WeaponSlotType wslot);

	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override {}	///< no projectile stream to look for (the import gives no ProjectileStreamName)

public:

	/// the SAGE 2 weapon a weapon is; nullptr: it is Zero Hour's
	static RA3Weapon *of(Weapon *w)
	{
		return w != nullptr && RA3WeaponTemplate::cast(w->getTemplate()) != nullptr ? static_cast<RA3Weapon *>(w) : nullptr;
	}
	static const RA3Weapon *of(const Weapon *w) { return of(const_cast<Weapon *>(w)); }
	Int getForbiddenAntiMask() const { return ra3Template()->getForbiddenAntiMask(); }
	/// the same; for one of Zero Hour's a weapon with nothing set, for asking it (nothing noted on it is kept)
	static RA3Weapon &orNone(Weapon *w)
	{
		RA3Weapon *own = of(w);
		return own != nullptr ? *own : none();
	}
	static const RA3Weapon &orNone(const Weapon *w) { return orNone(const_cast<Weapon *>(w)); }
	static RA3Weapon &none();

	const RA3WeaponTemplate *ra3Template() const { return static_cast<const RA3WeaponTemplate *>(m_template); }

	const RA3WeaponTemplate *getTemplate() const { return ra3Template(); }	///< Weapon's, as its own class

	using Weapon::estimateWeaponDamage;
	Real estimateWeaponDamage(const Object *source, const Object *target, Bool isForced)
	{
		return estimateWeaponDamage(source, target, nullptr, isForced);
	}

	virtual void preFireWeapon( const Object *source, const Object *victim ) override;
	virtual void onWeaponBonusChange(const Object *source) override;
	virtual Bool isWithinAttackRange(const Object *source, const Object *target) const override;
	virtual Bool isWithinAttackRange(const Object *source, const Coord3D* pos) const override;
	virtual Bool isTooClose(const Object *source, const Object *target) const override;
	virtual Bool isTooClose(const Object *source, const Coord3D *pos) const override;
	virtual Bool isGoalPosWithinAttackRange(const Object *source, const Coord3D* goalPos, const Object *target, const Coord3D* targetPos) const override;
	virtual Bool isSourceObjectWithGoalPositionWithinAttackRange(const Object *source, const Coord3D *goalPos, const Object *target, const Coord3D *targetPos) const override;
	virtual Real getAttackDistance(const Object *source, const Object *victim, const Coord3D* victimPos) const override;
	/// (725950, E1 + E2) whether its owner, standing at from, has the target (or, without one, the place at) within its range, the least
	/// range asked too (747220 / 7471E0 pass 1). A bridge: not here (its two attack points)
	Bool ra3ReachesFrom(const Object *source, const Coord3D &from, const Object *target, const Coord3D *at, Bool least = TRUE, const Coord3D *asIfAt = nullptr, Real apart = 0.0f) const;	///< asIfAt: the target taken as if there
	static Bool ra3GoalRangeOn();	///< a SAGE 2 game with its own ranges unless CSE_RA3_GOAL_RANGE_OLD=1
	static Bool ra3ReachOn();		///< ra3ReachesFrom is asked everywhere (the attack machine's ranges too) unless CSE_RA3_WEAPON_REACH_OLD=1
	virtual WeaponStatus getStatus() const override;
	virtual Real getPercentReadyToFire() const override;
	virtual Bool isDamageWeapon() const override;
	virtual Bool isWithinTargetPitch(const Object *source, const Object *victim) const override;
	virtual Bool isClearGoalFiringLineOfSightTerrain(const Object* source, const Coord3D& goalPos, const Object* victim) const override;
	virtual Bool isClearGoalFiringLineOfSightTerrain(const Object* source, const Coord3D& goalPos, const Coord3D& victimPos) const override;
	virtual Bool computeApproachTarget(const Object *source, const Object *target, const Coord3D *pos, Real angleOffset, Coord3D& approachTargetPos) const override;
	virtual void transferNextShotStatsFrom( const Weapon &weapon ) override;
	virtual Real getAttackRange(const Object *source) const override;
	virtual Int getPreAttackDelay( const Object *source, const Object *victim ) const override;
	virtual void setClipPercentFull(Real percent, Bool allowReduction) override;
	static Bool ra3PadRoundsOn();
	void ra3LoadTo( Real share );	///< the rounds that share of its load comes to, when that is more than it has

	/// Weapon's, with a launcher's own turret bones
	static void calcProjectileLaunchPosition(
		const Object* launcher,
		WeaponSlotType wslot,
		Int specificBarrelToUse,
		Matrix3D& worldTransform,
		Coord3D& worldPos
	);
	static void positionProjectileForLaunch(
		Object* projectile,
		const Object *launcher,
		WeaponSlotType wslot,
		Int specificBarrelToUse
	);

	/// CustomSageEngine (rules 4, E178 12-06, MCB1-5: 757060's slot target) fireWeapon whatever the ranges: a shot a black hole armor turned on
	/// its owner (Object::fireCurrentWeapon; the range tests were the unit's own target's, as the original's slot fires at +60)
	Bool ra3FireWeaponTurned( const Object *source, Object *target ) { return privateFireWeapon( source, target, nullptr, false, true, 0, nullptr, TRUE ); }
	/// CustomSageEngine (rules 4, E232 12-12, the third cycle's L6 BLINDFIRE_NORANGE: r27 D S-5b (b), E1: 7AD5F0 -> 79BDE0 asks no range; R49T-1 /
	/// R50A-18, E3: the Kirov's first bomb at 99 / 98.7 of its target's middle) fireWeapon whatever the ranges: TurretAI's BlindFire shot
	/// (Object::fireCurrentWeapon's ra3NoRange)
	/// (E251 12-14, SHOT_NORANGE: R51-06, E2) in a rules-4 game every shot asks no range now (privateFireWeapon): this the same
	Bool ra3FireWeaponNoRange( const Object *source, Object *target ) { return privateFireWeapon( source, target, nullptr, false, true, 0, nullptr, TRUE ); }
	Bool ra3FireWeaponNoRange( const Object *source, const Coord3D *pos ) { return privateFireWeapon( source, nullptr, pos, false, true, 0, nullptr, TRUE ); }
	/// CustomSageEngine (rules 4, E258 12-14, the fourth cycle's no. 8 RAM_COLLIDE_FIRE: R51-68, 790F30 -> 790D80, E2) this weapon's effects on the
	/// victim now, a straight shot with its owner's bonus: no clip, no range, no delay (RA3MovementAbilityUpdate's
	/// ram at its first contact; the IDs and the place handed in: Object is not complete here)
	void ra3FireStraight( const Object *source, ObjectID sourceID, ObjectID victimID, const Coord3D *victimPos ) const;
	/// CustomSageEngine (rules 4, f3d; IDA round 23 B 23.3.3): Red Alert 3's reach 713770 against a target dz above the shooter
	Real getRA3Reach(const Object *source, Real dz) const;
	/// (7142D0) what a shot of it does to that one, whatever it is at: 0 when all of its effects refuse it
	Real ra3ShotAt(const Object *source, const Object *target) const;
	Real getReachOfOwner(const Object *source) const;		///< (725490) as RA3ObjectExtension::longestReach asks it
	/// CustomSageEngine (rules 4, E145 12-04, the weapon package one: WPN-3; claude_docs/wpnpkg_1204.md; Weapon_ctor 6FE7D0 (its clip 0),
	/// WeaponInitState 742470, 725830, E1 + E2; t44w 57 / 57, test26 W-12 E3: a new Guardian's first shot 29 frames after it is
	/// made) a weapon its unit's weapon set makes new (a Red Alert 3 object's): with InstantLoadClipOnActivate or without a clip
	/// (ClipSize 0) loaded at once (loadAmmoNow); else empty, reloading from this frame (reloadAmmo: its reload's frames as ever).
	/// CSE_RA3_INSTANT_CLIP_OLD=1 (and other games, other rules): loadAmmoNow
	void ra3StartNew(const Object *source);
	/// CustomSageEngine (rules 4, E145 12-04, the weapon package one: BHR-1; 7A8420 / 725830 / 6DC0A0 / 609B20, E1 + E2; test26 W / J E3)
	/// its unit's toggle switched (RA3ToggleAbilityUpdate::ra3ReloadAll): InstantLoadClipOnActivate: its clip full, its reload (if
	/// any) left as it is; a clip (ClipSize > 0): empty and reloading from this frame, also when it was reloading or loaded (the
	/// original's bug B-1: 609B20 enters the reload again, no same-state test), its aiming cut short; no clip: nothing
	void ra3ToggleReload(const Object *source);
	static Bool ra3InstantClipOn();	///< (E145 12-04) rules 4 unless CSE_RA3_INSTANT_CLIP_OLD=1
	/// CustomSageEngine (rules 4, E253 12-14, the fourth cycle's no. 3 BIRTH_RELOAD_ALL: R51-02 = R51A-8, 742470 -> 725830 (ClipSize > 0, the clip not
	/// full -> state 5; AutoReloadsClip not read, the aircraft not apart) -> 7BDF60 (7BE04E-7BE074: the clip full as the Reload starts, ready
	/// R frames later), E2, checked again by the analysis session; t51b: a new plane's 1014 0 frames long, its clip full the next frame, E3)
	/// ra3InstantClipOn and CSE_RA3_BIRTH_RELOAD_ALL_OLD not 1: a new weapon of a RETURN_TO_BASE / NONE template and an aircraft's reload at
	/// their making as the others' (born full, ready a reload later: WP17's substitute gone); the aircraft's tests of a weapon's rounds (7251E0,
	/// 80DDD0, 713020 / 1014, 7A1EF0) read the clip's rounds as the original's +0x1C (ra3ReadsClipRounds)
	static Bool ra3BirthReloadAllOn();
	/// (E253, BIRTH_RELOAD_ALL) a new weapon of t, obj's, enters its Reload as it is made (ra3StartNew; RA3ToggleAbilityUpdate's birth draws of
	/// the entries not made): not with "loadclips", ra3InstantClipOn off, another rule set, InstantLoadClipOnActivate or no clip; with
	/// BIRTH_RELOAD_ALL off also not a RETURN_TO_BASE / NONE one nor an aircraft's (the HEAD's)
	static Bool ra3BirthReloads(const RA3WeaponTemplate *t, const Object *obj);
	/// (E253, BIRTH_RELOAD_ALL) owner's aircraft tests read ra3ClipRounds, not getRemainingAmmo: ra3BirthReloadAllOn, a Red Alert 3 object
	static Bool ra3ReadsClipRounds(const Object *owner);
	/// (E253, BIRTH_RELOAD_ALL) the rounds in its clip as the original keeps them (+0x1C): full while it reloads (7BDF60 fills it as the Reload
	/// starts; getRemainingAmmo says 0 then, Generals' way)
	UnsignedInt ra3ClipRounds() const { return m_ammoInClip; }
	/// CustomSageEngine (rules 4, E253 12-14, SYNC_AMMO: R51-82 = R51E-14, 75A210, E2) a game of rules 4, CSE_RA3_SYNC_AMMO_OLD not 1
	/// (WeaponSet::updateWeaponSet)
	static Bool ra3SyncAmmoOn();
	/// (E253, SYNC_AMMO) this weapon, its template SYNC_AMMO_ON_ACTIVATE, put in its slot for before: its rounds = trunc(clip x clamp(before's
	/// rounds / clip, 0, 1)) = min(before's rounds, its clip) (single precision, every count: E2), whatever it had (more: 6FE8E0's sound only)
	void ra3SyncAmmoFrom(const Object *owner, const RA3Weapon &before);
	/// CustomSageEngine (rules 4, E253 12-14, the fourth cycle's no. 3 WEAPON_CACHE: R47B-14 / R51C-72-2 / R51-82, E1 + E2) a game of rules 4,
	/// CSE_RA3_WEAPON_CACHE_OLD not 1; ra3WeaponCacheFor: and obj a Red Alert 3 object (WeaponSet::updateWeaponSet)
	static Bool ra3WeaponCacheOn();
	static Bool ra3WeaponCacheFor(const Object *obj);
	/// CustomSageEngine (rules 4, E268 12-16, the fifth cycle's no. 4 PARKED_STEP: R52TB-28, 7AD200 pushes every weapon of the slots each frame,
	/// 7AD288-7AD2CB, E2; t52f 999 / t52b 1109, E3) rules 4 with WEAPON_CACHE's new way, unless CSE_RA3_PARKED_STEP_OLD=1: the parked
	/// weapons (WeaponSet::m_ra3Cache) take the bonus changes, the reloads of all weapons and a toggle's, enter the state after their Fire
	/// when it is due, and let their mark go at their Ready entry. Stepped only: none made that was not (E253-D3 / D6;
	/// "made when first needed" stays one)
	static Bool ra3ParkedStepOn();
	/// CustomSageEngine (rules 4, Route 1 R1-4 12-19: ABILITY_POST_TARGET_EXACT; E268-D5 / D9 / D10 / D12, 787500 + 830470 + 7AD200 + 75A460, E2)
	/// CSE_RA3_ABILITY_POST_TARGET_EXACT_OLD=1: HEAD
	static Bool ra3AbilityPostTargetExactOn();
	/// (Route 1 R1-4, 7AD200 + 75A460) frame when a marked parked weapon enters Ready so AIUpdate wakes on that exact frame (0: none)
	UnsignedInt ra3ParkedReadyDueFrame() const;
	/// (E268, PARKED_STEP) the frame its shot's Fire ends, its next state not entered yet (0: none)
	UnsignedInt ra3EnterDueFrame() const { return m_ra3EnterDue; }
	/// (E268, PARKED_STEP) a parked weapon's ra3EnterAfterFire: no fire request is held for it (759DF0 asks the chosen weapon only)
	static void ra3ParkedEnter(RA3Weapon *w, const Object *owner);
	/// (E268, PARKED_STEP; 75A460, E2) a parked weapon with a mark, its Ready entered since the mark (its CoolDown / Reload over by now,
	/// no Fire's end pending, no PreFire): the mark let go unless its owner is MAGNETIZED. Only with RA3MagneticEffectUpdate::ra3AskedWhenReady off;
	/// else its weapon set's update asks all of 75A460 of each weapon that is Ready (the target's IN_SHIELD_SPHERE too)
	void ra3ParkedReadyMark(const Object *owner);
	/// (E253, WEAPON_CACHE) its engine slot now (a kept weapon taken back into another slot of its set: WeaponSet::ra3Reuse)
	void ra3SetSlot(WeaponSlotType wslot) { m_wslot = wslot; }
	/// CustomSageEngine (rules 4, E253 12-14, the fourth cycle's no. 3 MAGNET_MARK_WEAPON: R51-72 = R51C-72-1..3, E2; E242-D1) RA3MagneticEffectUpdate::
	/// ra3StickyOn and CSE_RA3_MAGNET_MARK_WEAPON_OLD not 1: the black hole armor's mark is the weapon's own
	static Bool ra3MagnetMarkWeaponOn();
	/// (E253, MAGNET_MARK_WEAPON) the mark (+0x3C, an object id: the armor's owner this weapon is turned on; 6FE819 clears it as the weapon is
	/// made) and the frame it was set: 757060 writes the current weapon's, 75A460 lets go the one entering Ready, 75A5D0 reads the firing one,
	/// 7AB430 -> 78B9B0 clears every weapon's of its slots naming the armor (WeaponSet::ra3ClearMarks)
	ObjectID ra3MarkTo(UnsignedInt *frame) const { if (frame) *frame = m_ra3MarkFrame; return m_ra3MarkTo; }
	void ra3MarkSet(ObjectID armor, UnsignedInt frame) { m_ra3MarkTo = armor; m_ra3MarkFrame = frame; }
	/// (E253, MAGNET_MARK_WEAPON) the mark saved and loaded (7911D0 saves +0x3C with 545BE0, E2): by WeaponSet::xfer's version 4
	void ra3XferMark(Xfer *xfer);
	/// CustomSageEngine (rules 4, E253 12-14, the fourth cycle's no. 3 INTERLEAVE_PICK_AFTER: R51-82 = R51E-13, 7AD200's order, E2) ra3InterleavePickOn
	/// and CSE_RA3_INTERLEAVE_PICK_AFTER_OLD not 1 (WeaponSet::ra3InterleaveRepick)
	static Bool ra3InterleavePickAfterOn();
	static Bool ra3ToggleReloadOn();	///< (E145 12-04) rules 4 unless CSE_RA3_TOGGLE_RELOAD_OLD=1 (BHR-1)
	/// CustomSageEngine (E145 12-04; TEST-ONLY: the scenario runner's "loadclips" command, RA3Game.cpp, its only caller; never a replay's, a
	/// game's, an AI's or a network game's) on: ra3StartNew loads at once (as before WPN-3) every weapon made from now on
	static void ra3SetScenarioLoadedClips(Bool on);
	/// CustomSageEngine (rules 4, E145 12-04, the weapon package two: WPN-1; 759DF0 E1 + E2, R44C-18: each frame) TRUE when this weapon gets no
	/// fire request now: a Red Alert 3 object's, its template without CanFireWhileMoving and MeleeWeapon, the unit moving
	/// (RA3Push::stillMoving with lv1: only turning is not moving). CSE_RA3_FIREMOVE_OLD=1: never
	Bool ra3MoveGateBlocks(const Object *owner) const;
	static Bool ra3FireMoveOn();	///< (E145 12-04) rules 4 unless CSE_RA3_FIREMOVE_OLD=1 (WPN-1)
	/// CustomSageEngine (rules 4, E201 12-07, 8b-2 INTERLEAVE_NEXTFRAME: R48A-20 78B5F0, E1; R48T-16, E3) TRUE when no fire request is noted for
	/// this weapon now: its owner's own, in a weapon set with AllowInterleavedFiring, Red Alert 3's times, reloading (after its shot's
	/// Fire): 78B5F0 does not pick a weapon in its Reload, so 759DF0 is not asked. CSE_RA3_INTERLEAVE_NEXTFRAME_OLD=1: never
	Bool ra3InterleaveHolds(const Object *owner) const;
	/// (E201, INTERLEAVE_NEXTFRAME) TRUE when such a weapon, ready, has a request new this frame (none the frame before): its Ready sees
	/// it the next frame (7AD200 sets the request after the machines), so no shot now. Call after ra3NoteRequest
	Bool ra3InterleaveFresh(const Object *owner) const;
	/// CustomSageEngine (rules 4, E201 12-07, 8b-2 FIRE_MC_AFTER: R48A-21 79BDE0, E1) TRUE: the firing model condition after the shot (the
	/// shot's launch bones in the state before it). A Red Alert 3 object of rules 4, CSE_RA3_FIRE_MC_AFTER_OLD not 1
	static Bool ra3FireMcAfter(const Object *owner);
	/// (E201, WEAPON_STATE_MC) the frame its last shot's FiringDuration ends (its Fire state: now before it)
	UnsignedInt ra3FireUntil() const { return m_ra3FireUntil; }
	/// CustomSageEngine (rules 4, E240 12-12, the third cycle's group 2 no. 13 L8: 6DED70, atk20.c E1: the weapon's machine state) the original's
	/// machine state of this weapon now: 2 its Fire, 1 its PreFire (its aiming over, its shot not fired yet: still 1, the original goes
	/// 1 -> 2), 3 CoolDown, 5 Reload, 4 out of ammo for good (ra3RestsOutOfAmmo), else 0 Ready. Read without getStatus()'s write of m_status
	/// (Weapon::crc reads it)
	Int ra3MachineStateNow() const;
	/// WEAPON_MACHINE (6DED70, E1): each weapon keeps the state it is in and the frame it is over; what changes its times enters the next one,
	/// its weapon set's update leaves those that are over (7AD200; a weapon in no weapon set that runs: the frame's end), and getStatus only reads. Red Alert 3's; CSE_RA3_WEAPON_MACHINE_OLD=1: worked
	/// out of the frames at each question, as before
	enum MachineState { STATE_READY = 0, STATE_PREFIRE, STATE_FIRE, STATE_COOLDOWN, STATE_OUT_OF_AMMO, STATE_RELOAD };
	static Bool ra3MachineOn();
	static void ra3StepMachines( UnsignedInt now );	///< the frame now begins: every weapon no weapon set steps and whose state is over goes on
	/// (E240, WEAPON_STATE_OOA: R50-38 = R50A-24, 75A5AE, E2) 75A540 leaves it in 4 (713310(4)): a clip, no round left, AutoReloadsClip not
	/// AUTO (the template's +0xB8 not 0: NONE, RETURN_TO_BASE); an AUTO one goes on to its Reload at once
	Bool ra3RestsOutOfAmmo() const { return ra3Template()->getClipSize() > 0 && m_ammoInClip == 0 && !ra3Template()->getAutoReloadsClip(); }
	/// (E240, AMMO_PICK: R49A-24, 79B8D0 79BA6E-79BA93, E2) the weapon choice leaves it out: out of ammo, not AUTO, its last shot's Fire over
	/// (getStatus() read as before)
	Bool ra3PickSkipsEmpty() const;
	static Bool ra3WeaponStateOoaOn();	///< (E240) rules 4 unless CSE_RA3_WEAPON_STATE_OOA_OLD=1 (Object.cpp ra3WeaponStateOf)
	static Bool ra3AmmoPickOn();	///< (E240) rules 4 unless CSE_RA3_AMMO_PICK_OLD=1 (WeaponSet::ra3ChooseInGroup)
	/// (E240) a Red Alert 3 game of rules 4, CSE_RA3_INTERLEAVE_PICK_OLD and CSE_RA3_INTERLEAVE_NEXTFRAME_OLD not 1 (WeaponSet::ra3InterleavePick)
	static Bool ra3InterleavePickOn();
	/// CustomSageEngine (rules 4, E145 12-04, the weapon package two: WPN-2; 747810, E1) the contact point on victim chosen now (a logic
	/// random number for a structure / IMMOBILE / one with points: ra3PickContactPoint) and kept for it; called at the times its
	/// ReAcquireDetailType says (and on another target, all of them). CSE_RA3_REACQUIRE_OLD=1: nothing (the projectile chooses)
	void ra3Reacquire(const Object *source, const Object *victim);
	/// the kept point for victim (FALSE: none kept for it: the projectile chooses as before)
	Bool ra3TakeAim(const Object *victim, Coord3D &local, Bool &fixed) const;
	/// the weapon whose shot is being fired now (its projectile takes its kept point), else null
	static const RA3Weapon *ra3FiringNow();
	static Bool ra3ReacquireOn();	///< (E145 12-04) rules 4 unless CSE_RA3_REACQUIRE_OLD=1 (WPN-2)
	/// CustomSageEngine (rules 4, E222 12-12, the 10' leftovers 10'-b E203-TW1: r47_result_A-cont 5-1 / 5-3 (c), E1 + E2) a temporary weapon (made
	/// and fired once, then deleted: WeaponStore::createAndFireTempWeapon / createAndForceFireTempWeapon, FireWeaponWhenDead's own one) and
	/// a projectile's detonation have no state machine in the original (only Weapon_alloc 6FE970's weapons have one: the weapon set's
	/// slots and StrafeAreaUpdate's), so they draw no FiringDuration / CoolDown / Reload (6F8FE0 is the four states' enters'). A Red
	/// Alert 3 game of rules 4 unless CSE_RA3_TEMP_WEAPON_DRAWS_OLD=1
	static Bool ra3TempDrawsOn();
	/// (E222, TW1) marks this weapon temporary (its maker deletes it after its shot); read only with ra3TempDrawsOn / ra3ReacquireTempOn
	void ra3SetTemp() { m_ra3Temp = TRUE; }
	/// (E222, R50-28 (1)) marks this temporary weapon an ability's (7CBA60's: its one contact point at its victim); read only with
	/// ra3ReacquireTempOn
	void ra3SetAbility() { m_ra3Ability = TRUE; }
	/// (E222, TW1) this shot (a temporary weapon's or a detonation's, Red Alert 3's times, a Red Alert 3 source) draws nothing
	Bool ra3TempNoDraws( const Object *source, Bool detonation ) const;
	/// CustomSageEngine (rules 4, E222 12-12, 10'-b R47B-17: r47_result_B Q6, 75A070 / 75A4C0 / 75A540, E1; R50-28 (2), E1 + E2) a Red Alert 3 game
	/// with ra3ReacquireOn unless CSE_RA3_REACQUIRE_ORDER_OLD=1
	static Bool ra3ReacquireOrderOn();
	/// CustomSageEngine (rules 4, E222 12-12, 10'-b R47B-17's temporary half; R50-28 (1): 747810's 9 callers are the states' and the abilities'
	/// 7CBA60 / 7A7690, E2) a Red Alert 3 game with ra3ReacquireOn unless CSE_RA3_REACQUIRE_TEMP_OLD=1: a temporary weapon chooses no
	/// contact point, but an ability's its one at its victim
	static Bool ra3ReacquireTempOn();
	/// CustomSageEngine (rules 4, E251 12-14, the fourth cycle's no. 1 TEMP_AIM_BASE: R51-12 = R51B-40 / -41) a temporary weapon (not an ability's)
	/// with ra3ReacquireTempOn, CSE_RA3_TEMP_AIM_BASE_OLD not 1: its projectile at an object aims at the victim's position (its base point),
	/// no contact point drawn (DumbProjectileBehavior::projectileFireAtObjectOrPosition)
	Bool ra3AimsAtBase() const;
	/// CustomSageEngine (rules 4, E251 12-14, the fourth cycle's no. 1 SHOT_NORANGE: R51-06 = R51B-9 / -10 / -13) a Red Alert 3 game of rules 4,
	/// CSE_RA3_SHOT_NORANGE_OLD not 1: no shot asks the range (privateFireWeapon)
	static Bool ra3ShotNoRangeOn();
	static void ra3KeepRange( Int delta );	///< (E251, SHOT_NORANGE) RA3KeepRangeScope's count
	/// (E251, SHOT_NORANGE) while one made with TRUE lives, a shot asks the range as the HEAD's did: a special case's own switch =1
	/// (CSE_RA3_BLINDFIRE_NORANGE_OLD: TurretAI's BlindFire shot; CSE_RA3_STRAFE_FIRE_FRAME_OLD: StrafeAreaUpdate's shot)
	class RA3KeepRangeScope
	{
	public:
		explicit RA3KeepRangeScope( Bool on ) : m_on( on ) { if ( m_on ) ra3KeepRange( 1 ); }
		~RA3KeepRangeScope() { if ( m_on ) ra3KeepRange( -1 ); }
	private:
		Bool m_on;
	};
	/// (E222, R47B-17) 75A070's part, first in its slot's step (RA3AIUpdateInterface::ra3StepSlot, in 7AD200's order):
	/// its target (its turret's record's, else its unit's) not the one the cache holds -> an object: each weapon's contact point chosen
	/// again (ra3Reacquire), none / a point: the kept point dropped. Not while disabled by more than HELD
	static void ra3ReacquireStep( Object *owner );
	Object *ra3SlotVictim() const;		///< the object its slot is at now, as ra3ReacquireStep left it
	void clipFull();						///< its Reload is left: the scripts of the one it reloaded for hear of it
	ObjectID m_ra3ReloadsFor = INVALID_ID;	///< whose Reload it is in (not saved: only the scripts are told)
	/// (E222, R47B-17) at its Fire's end (ra3EnterAfterFire, before the next state's draw): POST_FIRE (75A4C0), PER_CLIP with no rounds
	/// (75A540), at the shot's victim still there and not lost
	void ra3ReacquireAtFireEnd( const Object *owner );
	/// (E222, R50-28 (2): the cache is the slot's, its weapons kept across the weapon sets) the cache read / put: WeaponSet::updateWeaponSet
	/// carries it to the new weapons
	void ra3GetSetCache( Int &kind, ObjectID &id, Coord3D &pos ) const { kind = m_ra3SetKind; id = m_ra3SetID; pos = m_ra3SetPos; }
	Bool ra3HadTarget() const { return m_ra3SetKind != 0; }	///< (+0x5C, 75A070) at its weapon set's last update
	static Bool ra3EachSlotNoted();													///< that is kept for every slot
	void ra3PutSetCache( Int kind, ObjectID id, const Coord3D &pos ) { m_ra3SetKind = kind; m_ra3SetID = id; if (kind == 2) m_ra3SetPos = pos; }
	/// (+64: 6FE7D0, 6E0280; E1) the last place it was given to shoot at; -1 -1 -1: never one
	const Coord3D &ra3LastPlace() const { return m_ra3SetPos; }
	/// CustomSageEngine (rules 4, E145 12-04, the weapon package two: BHR-2; R45C-4 / R45C-5) the damage multiplier of the shot being fired
	/// now (1 but in privateFireWeapon: a premature discharge's PreFire progress, an overcharge's charge); DamageEffect::deal
	static Real ra3FireScalarNow();
	/// a premature discharge's PreFire progress (RA3PrematureDischargeUpdate, then PREEMPT_PRE_ATTACK on its owner)
	void ra3SetPreProgress(Real progress) { m_ra3PreProgress = progress; }
	/// (6F9100) its owner has PREEMPT_PRE_ATTACK: its PreFire is over now, its shot worth as much as it had charged. FALSE: none under way
	Bool ra3LetGo();
	static Bool ra3ChargeOn();	///< (E145 12-04) rules 4 unless CSE_RA3_CHARGE_WEAPON_OLD=1 (BHR-2)
	static Bool ra3ChargeScalarOn();	///< (E145 12-04) rules 4 unless CSE_RA3_CHARGE_SCALAR_OLD=1 (BHR-2)
	/// CustomSageEngine (rules 4, E202 12-07, 8b-3 WEAPON_TARGETSYNC: R47A-1..5, 7C475D / 75A070 / 759DFA / 6F9110, E1 + E2; R47T-5..7, R48T-13 /
	/// R48T-14, E3) the coil's misfire, second half: rules 4 unless CSE_RA3_WEAPON_TARGETSYNC_OLD=1
	static Bool ra3TargetSyncOn();
	/// (E202) the notify tail's write (7C475D: +0x5C = -1): this weapon has lost its target. Its slot's target then (75A070 keeps it by the slot and
	/// writes it to each weapon of it, so it may be kept with the weapon) taken unless lost already (its weapon set has not run since). =1: nothing
	void ra3MarkTargetLost(const Object *owner);
	/// (E202) TRUE: lost (759DFA: no fire request, so no PreFire and no shot); only ever TRUE with the switch on
	Bool ra3TargetLost() const { return m_ra3TargetLost; }
	void ra3ClearTargetLost() { m_ra3TargetLost = FALSE; }
	/// (E202) 75A070 + 6F9110 for the owner's lost weapons, first in their slot's step (RA3AIUpdateInterface::ra3StepSlot),
	/// not while it is disabled by more than HELD (the weapon set's mask 0x8): its target not the cache's -> found again;
	/// the same -> a PreFire under way ends (ra3CancelPreFire). TRUE: one still lost (its AI kept awake)
	static Bool ra3TargetSyncStep(Object *owner);
	/// (E202) 75A070 at a fire request's own target (weaponSetFireNow: the victim, else the point): not the cache's -> found again
	void ra3SyncAt(const Object *owner, const Object *victim, const Coord3D *pos);
	/// (E202) 6F9100's -2: the PreFire over now, back to Ready, to aim again; its IS_FIRING_WEAPON off with PREFIRE_STATUS
	void ra3CancelPreFire(const Object *owner);
	/// CustomSageEngine (rules 4, E202 12-07, 8b-3 PREFIRE_STATUS: R47A-15 7424D0, E1) a PreFire cut short: the owner's IS_FIRING_WEAPON that it
	/// put on off now (AIUpdateInterface::ra3EndPreFireFiring); nothing with CSE_RA3_PREFIRE_STATUS_OLD=1 or CSE_RA3_FIRING_STATUS_OLD=1
	void ra3PreFireCut(const Object *owner);
	/// CustomSageEngine (rules 4, E221 12-12, the third cycle's 10'-a COIL-PT-1: DEFERRED 3992, R48T-14 t48t coil 996 f9818 -> 9857, R50TA-18 t-2 / t-3,
	/// E3) rules 4 unless CSE_RA3_POINT_PREFIRE_OLD=1: the weapon set's request at a point begins a PreFire as at an object (weaponSetFireNow)
	static Bool ra3PointPreFireOn();
	/// RAU 1.0 E2 (0x007BE5C0 -> 0x007B5FA0): Uprising ground-position PreFire + PreAttackWeapon (gated off by CSE_RAU_COMPAT_OLD / CSE_RAU_WEAPON_MISC_OLD)
	Bool rauPointPreFireOn() const;
	/// CustomSageEngine (rules 4, E275 12-18, PREATTACK_WEAPON: WPN-8 / WC16-9, 7AD3E0 -> 79FAC0, E1 + E2) Uprising's above, or Red Alert 3 rules 4 with CSE_RA3_PREATTACK_WEAPON_OLD not 1
	Bool ra3PreAttackWeaponOn() const;
	/// (E221, COIL-PT-1) ra3WantsPreFire for a point (no victim): PER_SHOT / PER_CLIP as at an object; PER_TARGET: another point = another
	/// target (ra3AimedAtPoint, an exact compare: R50D-59, 6F8A80, E2); PER_POSITION none
	Bool ra3WantsPreFireAt( const Coord3D *pos, const Object *source = nullptr ) const;
	/// (E221, COIL-PT-1) ra3PreFireRequestMatured for a point (the request the frame before)
	Bool ra3PreFireRequestMaturedAt( const Object *source, const Coord3D *pos );
	/// (E221, COIL-PT-1) preFireWeapon for a point: its PreAttackDelay drawn as at an object, the point aimed at kept (ra3AimAtPoint)
	void preFireWeaponAt( const Object *source, const Coord3D *pos );
	/// (E221, COIL-PT-1) the point it aimed at last (preFireWeaponAt) is this one (no shot at an object since; clearRA3Aim clears it)
	Bool ra3AimedAtPoint( const Coord3D *pos ) const;
	/// (E221, COIL-PT-1) aimed at this point: another than the last, none at it yet (m_ra3ShotsAtAimed 0); no object aimed at
	void ra3AimAtPoint( const Coord3D &pos );
	/// CustomSageEngine (rules 4, E221 12-12, 10'-a LOS-10-1 (b): R49-19 (b) / R49-15 (4), E1 + E2; R50T-22 t50e R-c, E3) rules 4 unless
	/// CSE_RA3_LOS_PREFIRE_CANCEL_OLD=1
	static Bool ra3LosPreFireCancelOn();
	/// (E221, LOS-10-1 (b)) the view refused this frame's request (losShotBlocks) while its PreFire is under way: marked for the next weapon
	/// step (ra3PreFireStep); its owner's AI woken
	void ra3NoteLosRefused( const Object *owner ) const;
	/// CustomSageEngine (rules 4, E221 12-12, 10'-a PREFIRE_ABORT: R49B-11 / R49-15 (4) 6F9100, E1 + E2; R50TA-2 t50a f-4, R50T-22 t50e R-c, E3) rules
	/// 4 unless CSE_RA3_PREFIRE_ABORT_OLD=1
	static Bool ra3PreFireAbortOn();
	/// CustomSageEngine (rules 4, E268 12-16, the fifth cycle's no. 4 PREFIRE_CMD_CLEAR: R52TB-14 / -15, E3 + E1) rules 4 with PREFIRE_ABORT's new
	/// way, unless CSE_RA3_PREFIRE_CMD_CLEAR_OLD=1: a command that clears the AI's target ends the weapon set's own PreFire at an object
	/// in its frame, unless the chooser's scan gives the same object back (AIUpdateInterface::ra3OrderClearedFor; ra3PreFireStep)
	static Bool ra3PreFireCmdClearOn();
	/// (E221, PREFIRE_ABORT) a request noted (ra3NoteRequest) in frame f (the last two kept: m_ra3RequestFrame, m_ra3RequestBefore)
	Bool ra3RequestedAt( UnsignedInt f ) const;
	/// (E221, PREFIRE_ABORT) a PreFire of more than 0 frames begun and neither fired nor ended (Red Alert 3's times)
	Bool ra3PreFireUnderWay() const;
	/// (E221, PREFIRE_ABORT) its PreFire due now with the request of the frame the weapon set last ran: the turret's / a neutral attack's FIRE
	/// fires it past its move gate (R50TA-2, f-4)
	Bool ra3PreFireDueNow( const Object *owner ) const;
	/// (E221, PREFIRE_ABORT) its PreFire was begun by the weapon set's request (weaponSetFireNow): the weapon step fires it when due
	void ra3MarkPreFireBySet() { m_ra3PreFireBySet = TRUE; }
	/// (E221, PREFIRE_ABORT / LOS_PREFIRE_CANCEL) the PreFire's own update (6F9100) for the owner's weapons, once a frame: from the fire round's
	/// start, each slot's after its other machines (RA3AIUpdateInterface::ra3StepSlot, in 7AD200's order). Not while the owner is disabled
	/// by more than HELD (the weapon set's mask 0x8: kept for when it runs). ABORT: no request in the frame the weapon set last ran or its
	/// target gone -> the PreFire ends; due with both -> the weapon set's own PreFire fires now (f-4). LOS only: one marked in an earlier
	/// frame with no request since ends
	/// (E260 12-14, the 51st round's: R51-38 = R51D-1, 6F9100 tests the latch (+0x60, +0x5C) before the due frame; R51-39 = R51D-3, the
	/// latch's writers counted and 7AE860 (a disable) not one of them, E2: "due with its request: fired" E1 -> E2, and the latch kept
	/// through a disable (E221-PA-LATCH) E2, both as ours: made final)
	static void ra3PreFireStep( Object *owner );
	/// SHOT_GOES (7AD200, 75A460, 6DC1F0; E1): +96, the shot asked for, and at what; its owner's next step sees it and lets it go again, its shot gone or not
	void ra3Ask( const Object *victim, const Coord3D *pos );
	void ra3AskOff() { m_ra3Asked = FALSE; }
	void ra3DropRequest() { m_ra3Asked = FALSE; m_ra3RequestFrame = m_ra3RequestBefore = 0; }		///< (7C4400: +96 = 0)
	Bool ra3IsAsked() const { return m_ra3Asked; }
	Int m_ra3Shown = -1;		///< MC_BY_WEAPON: the state its drawing was last told of; -1: none (not saved: told again)
	Int m_ra3ParkedOf = 0;		///< PARKED_IN_SLOT: the slot (its ID) a parked one is of; 0: to be looked up (not saved)
	static void ra3ReadyStep( Object *owner );
	/// (7AD200: +96) asked in the update before this one too
	Bool ra3AskedBefore() const;
	/// (E221) one of the owner's weapons has a PreFire under way (ABORT) or is marked (LOS): its AI kept awake, queued for the round
	static Bool ra3PreFirePending( const Object *owner );
	/// (E221, PREFIRE_ABORT) the target its PreFire is for: 0 none (the object gone), 1 the object, 2 the point (*pos), 3 a PreFire the
	/// turret's / a neutral FIRE began (its own state's)
	Int ra3AimedTargetFor( Object *owner, Object *&victim, Coord3D &pos ) const;
	/// (E221, PREFIRE_ABORT; R49B-11: 75A070 clears every weapon's request latch when the target changes, E1 + E2) the weapon set's request
	/// at another target than its PreFire's (weaponSetFireNow): that PreFire ends now
	void ra3PreFireRetarget( const Object *owner, const Object *victim, const Coord3D *pos );
	static Bool ra3PrefireStatusOn();	///< (E202, PREFIRE_STATUS: R47A-15) rules 4, FIRING_STATUS on, unless CSE_RA3_PREFIRE_STATUS_OLD=1
	static Bool ra3PreAttackRofOn();	///< (E202, PREATTACK_ROF: R47A-14) rules 4 unless CSE_RA3_PREATTACK_ROF_OLD=1
	/// CustomSageEngine (rules 4, E203 12-07, 8c WEAPON_DRAW_ENTER: R47A-18, r47_result_A-cont 5-1 / 5-6 W-c; 79BDE0 draws the FiringDuration
	/// (6F8FE0) before its shot, 742510 leaves the Fire at its start + FiringDuration, 7136A0 / 7BDF60 draw the CoolDown / Reload as they
	/// are entered then, E1 + E2; R47T3-11: the Reload's time set at the shot + FiringDuration, E3) rules 4 unless
	/// CSE_RA3_WEAPON_DRAW_ENTER_OLD=1
	static Bool ra3DrawEnterOn();
	/// (E203, 8c RELOAD_STOPS: WPN-11 / R44C-18, 742510, E1) rules 4, WEAPON_DRAW_ENTER on, unless CSE_RA3_RELOAD_STOPS_OLD=1
	static Bool ra3ReloadStopsOn();
	/// (E203, 8c TOGGLE_FIRE_CUT: R47T-19, E3 + E1) rules 4 unless CSE_RA3_TOGGLE_FIRE_CUT_OLD=1
	static Bool ra3ToggleFireCutOn();
	/// (E203, WEAPON_DRAW_ENTER) the first frame one of the owner's own weapons' shot's Fire ends, its next state not entered yet (0:
	/// none); only ever not 0 with the switch on
	static UnsignedInt ra3EnterPending(const Object *owner);
	/// (E203, WEAPON_DRAW_ENTER) the owner's own weapons whose shot's Fire is over now enter their next state (ra3EnterAfterFire), in
	/// slot order: from the fire round's first step (AIUpdateInterface::ra3RunFireRound; without the round, its AI update before the
	/// machine)
	static void ra3EnterStep(Object *owner);
	/// (E203, WEAPON_DRAW_ENTER) 742510's exit: no rounds left -> OutOfAmmo (75A540), with AutoReloadsClip the Reload (7BDF60: its draw
	/// now); rounds left -> the CoolDown (7136A0: its draw now); with RELOAD_STOPS and no fire request (ra3RequestHeld) the Reload when
	/// RELOAD_WHEN_ATTACK_STOPS (a clip), else Ready (no draw)
	void ra3EnterAfterFire(const Object *owner);
	/// (E203, RELOAD_STOPS) 742510's +0x60, the fire request of the frame before: ra3NoteRequest then. With CSE_RA3_REQUEST_ONLY_OLD=1 also a turret's
	/// weapon whose turret still has a living target object, and a weapon not the current one while its owner attacks
	Bool ra3RequestHeld(const Object *owner) const;
	/// (E203, TOGGLE_BIRTH_RELOAD) the scenario runner's "loadclips" (TEST-ONLY) is on
	static Bool ra3ScenarioLoadedClipsOn();

	/// CustomSageEngine (rules 4, E242 12-13, L8 MAGNET_STICKY) its last PreFire's whole length (m_ra3PreAttackTotal; 0: none): where that PreFire
	/// began (RA3MagneticEffectUpdate::ra3StickyReadyCheck)
	Int ra3PreAttackTotalNow() const { return m_ra3PreAttackTotal; }
	/// CustomSageEngine (E192 12-07, FIRE_ROUND test aid; RA3Game.cpp's measure reads it) where its owner was at its last shot (privateFireWeapon)
	const Coord3D &ra3LastShotFrom() const { return m_ra3ShotFrom; }
	/// CustomSageEngine (Red Alert 3): this weapon has aimed (preFireWeapon) or fired at that object since it last aimed at or
	/// fired at another
	Bool hasRA3AimedAt( const Object *victim ) const;
	/// (weapon +40, 790D80, E1) the barrel its next shot goes out of
	Int ra3NextBarrel() const { return m_curBarrel; }
	ObjectID ra3AimedTargetID() const { return m_ra3TargetLost ? INVALID_ID : m_ra3AimedAt; }
	Bool ra3AimedTargetPoint( Coord3D &outPos ) const { if ( !m_ra3AimedPointOn || m_ra3TargetLost ) return FALSE; outPos = m_ra3AimedPoint; return TRUE; }
	/// its aiming was cut short: it aims again (CustomSageEngine (rules 4, E221 12-12, 10'-a COIL-PT-1): at a point too, m_ra3AimedPointOn)
	void clearRA3Aim() { m_ra3AimedAt = INVALID_ID; m_ra3PreFired = FALSE; m_ra3AimedPointOn = FALSE; }
	Bool isRA3PreFired() const { return m_ra3PreFired; }	///< (S3-2) aimed, not fired yet (Red Alert 3's times only)
	/// does the next shot at this victim aim first? (6F8D80's table: Ready goes to PreFire always; 6DC1F0: a CoolDown that is over to PreFire when PER_SHOT,
	/// PER_TARGET or PER_POSITION, straight to Fire when PER_CLIP or PER_BURST; 7AD3E0: PER_TARGET takes no time once its unit's weapons have shot at
	/// that target, PER_POSITION never any; E1.) Once for each shot. Without Red Alert 3's times: the first shot at another target
	Bool ra3WantsPreFire( const Object *victim, const Object *source = nullptr ) const;
	static Bool ra3PreFirePerTargetSetOn();
	Int ra3ShotsAtTarget( const Object *victim, const Coord3D *pos ) const;
	/// CustomSageEngine (rules 4, round 24 D 24.7 (a) change 1, fa24 E1: 7AD200 gives a weapon's request (+96) after every weapon
	/// state machine of the slot has run, so Ready (75A460 / 6DC190) sees it, and goes to PreFire, the next frame): from
	/// READY, a shot that aims (ra3WantsPreFire) may begin its PreFire only when the request was there the frame before
	/// (ra3NoteRequest: each frame the aim / range test holds, whatever the weapon's state); so a request new this frame
	/// waits a frame, and a weapon back to Ready from its CoolDown / Reload with the request there all along (75A460:
	/// -(+96 != 0)) goes at once. TRUE always with CSE_RA3_PREFIRE_LATENCY_OLD=1, outside rules 4 or without Red Alert 3's
	/// times
	Bool ra3PreFireRequestMatured( const Object *source, const Object *victim );
	/// (rules 4, round 24 D (a)) 759DF0 held this frame (the request, +96): ra3PreFireRequestMatured's
	void ra3NoteRequest() const;
	/// CustomSageEngine (rules 4, E148 12-05, 4C AttackAssist: 7C4400 reads the weapon's request byte +0x60) the last frame of ra3NoteRequest
	UnsignedInt ra3RequestFrame() const { return m_ra3RequestFrame; }
	MachineState ra3MachineState() const { return m_ra3State; }		///< (with ra3MachineOn)
	/// CustomSageEngine (IDA round 14, 14.2.1: 6FED50): a FinishAttackOnceStarted weapon finishing what it began: aiming (PreFire),
	/// aimed and not fired yet, or still in Fire (its FiringDuration after the shot). The unit's attack then stays at it
	/// though the target goes out of range, and waits for it when the target dies (AIStates)
	Bool ra3Finishing() const;
	/// CustomSageEngine (IDA round 14, 14.2.4: 7EE5B0): the unit left its aiming (to move, or its attack ended): its shots at the
	/// target so far no longer spare a PER_TARGET weapon's aiming
	void ra3LeftAim() { m_ra3ShotsAtAimed = 0; }
	/// CustomSageEngine (S3-2): the aiming's whole length (RA3PrematureDischargeUpdate): the one drawn with Red Alert 3's times
	Int getRA3PreAttackTotal( const Object *source, const Object *victim ) const;
	/// CustomSageEngine (E193 12-07, the interface package: the HUD's ammo rows / panel) getRemainingAmmo() as of frame `now`, without
	/// getStatus()'s write of m_status (a mutable member Weapon::crc reads): the client never changes the logic's state. Same answer:
	/// before the pre-attack's end or from the next shot's frame on, getStatus() is never RELOADING_CLIP; between, it is m_status
	UnsignedInt ra3ShownAmmo(UnsignedInt now) const
	{
		if (now < m_whenPreAttackFinished || now >= m_whenWeCanFireAgain)
			return m_ammoInClip;
		return m_status == RELOADING_CLIP ? 0 : m_ammoInClip;
	}
	/// CustomSageEngine (Red Alert 3, R5.12): its last shot was the first of a clip (FireSoundPerClip)
	Bool wasRA3FirstShotOfClip() const { return m_ra3FirstShotOfClip; }

private:
	ObjectID									m_ra3AimedAt;								///< CustomSageEngine (Red Alert 3): what this weapon last fired at; aiming once an attack (PER_ATTACK) is once for this weapon, not for the object's other weapons' shots at the same target
	Bool											m_ra3FirstShotOfClip;				///< CustomSageEngine (Red Alert 3, R5.12): the last shot was the first of a clip (sounds only: not saved)
	Bool											m_ra3PreFired = FALSE;			///< CustomSageEngine (S3-2): aimed for the next shot (ra3WantsPreFire; not saved: Red Alert 3 mode has no saved games yet)
	Int												m_ra3PreAttackTotal = 0;		///< CustomSageEngine (S3-2): getRA3PreAttackTotal
	mutable UnsignedInt				m_ra3RequestFrame = 0;			///< CustomSageEngine (rules 4, round 24 D (a)): the last frame of ra3NoteRequest (not saved)
	Bool m_ra3TargetLost = FALSE;	///< CustomSageEngine (rules 4, E202 12-07, 8b-3 WEAPON_TARGETSYNC) +0x5C = -1: ra3TargetLost (saved: Weapon 5)
	Int m_ra3SyncKind = 0;	///< (E202) its slot's cache while lost: 0 no target, 1 an object (m_ra3SyncID), 2 a point (m_ra3SyncPos)
	ObjectID m_ra3SyncID = INVALID_ID;	///< (E202) the cache's object
	Coord3D m_ra3SyncPos = { 0.0f, 0.0f, 0.0f };	///< (E202) the cache's point
	void ra3RoundsNow( UnsignedInt rounds );
	void ra3Enter();						///< the state its times and its rounds now give
	void ra3EnterFire( UnsignedInt until );	///< its shot's Fire, when it lasts; else as ra3Enter
	void ra3Hold( MachineState state, UnsignedInt until );
	void ra3StepMachine( UnsignedInt now );
	MachineState m_ra3State = STATE_READY;	///< (entered again from its times when loaded)
	UnsignedInt m_ra3StateUntil = 0;		///< the frame it is over; NEVER: only something new ends it
	Bool m_ra3SetSteps = FALSE;				///< its weapon set steps it (RA3WeaponSet::ra3RunWeapons)
	Int m_ra3Waiting = -1;					///< its place among the weapons whose state will be over
	static constexpr UnsignedInt NEVER = 0x7fffffff;
	UnsignedInt m_ra3EnterDue = 0;	///< CustomSageEngine (rules 4, E203 12-07, 8c WEAPON_DRAW_ENTER) its shot's Fire ends then: ra3EnterStep (saved: Weapon 6)
	ObjectID m_ra3MarkTo = INVALID_ID;    ///< CustomSageEngine (rules 4, E253 12-14, MAGNET_MARK_WEAPON) ra3MarkTo (saved: WeaponSet 4; not in the CRC)
	UnsignedInt m_ra3MarkFrame = 0;    ///< (E253) the frame it was set
	Coord3D m_ra3AimLocal;	///< (E145 12-04, WPN-2) ra3Reacquire's point in the victim's frame (valid with m_ra3AimValid; not saved)
	ObjectID m_ra3AimVictim = INVALID_ID;	///< (E145 12-04, WPN-2) whom it was chosen on (another: a new target)
	Bool m_ra3AimFixed = FALSE;	///< (E145 12-04, WPN-2) a structure's / IMMOBILE's (not followed)
	/// (747810) the miss settled with the aim point, at a place of the map; FALSE from ra3KeptMiss: the shot is not settled here. (not saved, as
	/// the point: chosen again)
public:
	Bool ra3KeptMiss( const Object *victim, Bool &missed, Coord3D &lands ) const;
private:
	Bool m_ra3AimMissed = FALSE;
	Coord3D m_ra3AimLands = { 0.0f, 0.0f, 0.0f };
	Bool m_ra3AimValid = FALSE;	///< (E145 12-04, WPN-2) a point kept
	Bool m_ra3Asked = FALSE;	///< SHOT_GOES (not saved, as m_ra3RequestFrame: loaded, it is asked again in the next update)
	UnsignedInt m_ra3AskedOn = 0;
	ObjectID m_ra3AskedAt = INVALID_ID;	///< INVALID_ID: at the place
	Coord3D m_ra3AskedPlace = { 0.0f, 0.0f, 0.0f };
	void xferMachine( Xfer *xfer );		///< (saved: Weapon 8) what it asks for, aims at and is about
	Int m_ra3LetGoOf = 0;		///< (ra3LetGo) how long its PreFire was to be
	Bool m_ra3LetGo = FALSE;	///< (ra3LetGo) its next step fires it, a turret's too (not saved: that step is this frame's or the next)
public:
	/// CLIP_STRAIGHT (6016A0): the states still to enter before its next shot goes, where its last step had to stop; asked in the update after. (not saved)
	Int ra3StraightFrom( UnsignedInt now ) const { return m_ra3StraightAt != 0 && m_ra3StraightAt + 1 == now ? m_ra3StraightFrom : 0; }
	void ra3StraightStops( UnsignedInt now, Int from ) { m_ra3StraightAt = now; m_ra3StraightFrom = from; }
private:
	UnsignedInt m_ra3StraightAt = 0;
	Int m_ra3StraightFrom = 0;
	Real m_ra3PreProgress = 1.0f;	///< (E145 12-04, BHR-2) ra3SetPreProgress (not saved)
	mutable UnsignedInt				m_ra3RequestBefore = 0;			///< CustomSageEngine (rules 4, round 24 D (a)): the one before it (not saved)
	Int												m_ra3FiringBeforeReload = 0;	///< CustomSageEngine (S3-2): the last shot's FiringDuration while privateFireWeapon reloads
	void ra3RecordShot( const Object *victim, const Coord3D *pos );
	Bool ra3ShotAtLast( const Object *victim, const Coord3D *pos ) const;	///< SHOT_RECORD: its last shot was at that one, or at that very place
	ObjectID m_ra3ShotOf = INVALID_ID;	///< (741F10: the record's +16, +20, +32; not saved, as the count)
	Coord3D m_ra3ShotPlace = { 0.0f, 0.0f, 0.0f };
	Bool m_ra3ShotAtPlace = FALSE;
	Int												m_ra3ShotsAtAimed = 0;			///< CustomSageEngine (IDA round 14): shots at m_ra3AimedAt since the unit began aiming (ra3LeftAim; not saved)
	UnsignedInt								m_ra3FireUntil = 0;					///< CustomSageEngine (IDA round 14): the frame its last shot's FiringDuration ends (ra3Finishing; not saved)
	Coord3D m_ra3ShotFrom = { 0.0f, 0.0f, 0.0f };	///< CustomSageEngine (E192 12-07, FIRE_ROUND test aid) ra3LastShotFrom (not saved, not in the CRC)
	Bool m_ra3Temp = FALSE;	///< CustomSageEngine (rules 4, E222 12-12, 10'-b TW1) a temporary weapon: ra3SetTemp (never saved: deleted after its shot)
	Bool m_ra3Ability = FALSE;	///< (E222, R50-28 (1)) an ability's temporary weapon: ra3SetAbility (never saved)
	Int m_ra3SetKind = 0;	///< (E222, R47B-17) the owner's target the cache holds: 0 none, 1 an object, 2 a point (not saved, as m_ra3Aim*)
	ObjectID m_ra3SetID = INVALID_ID;	///< (E222, R47B-17) that object
	Coord3D m_ra3SetPos = { -1.0f, -1.0f, -1.0f };	///< (E222, R47B-17) that point; it stays when the target is none any more (ra3LastPlace)
	/// (719E80, called by 79BDE0) where its next shot at m_ra3StrayOf goes; forgotten at another target (75A070). (saved: Weapon 7)
	void ra3StrayFor( const Coord3D &place );
	Bool m_ra3StrayOn = FALSE;
	Coord3D m_ra3StrayOf = { 0.0f, 0.0f, 0.0f };
	Coord3D m_ra3StrayTo = { 0.0f, 0.0f, 0.0f };
	Bool m_ra3AimedPointOn = FALSE;	///< CustomSageEngine (rules 4, E221 12-12, 10'-a COIL-PT-1) it aimed at a point last: ra3AimedAtPoint (not saved)
	Coord3D m_ra3AimedPoint = { 0.0f, 0.0f, 0.0f };	///< (E221, COIL-PT-1) that point (not saved)
	mutable UnsignedInt m_ra3LosRefusedAt = 0;	///< CustomSageEngine (rules 4, E221 12-12, 10'-a LOS-10-1 (b)) ra3NoteLosRefused's frame, 0 none (not saved)
	Bool m_ra3PreFireBySet = FALSE;	///< CustomSageEngine (rules 4, E221 12-12, 10'-a PREFIRE_ABORT) ra3MarkPreFireBySet (not saved)
	UnsignedInt m_ra3PreFireStepAt = 0;	///< (E221, PREFIRE_ABORT) the last frame ra3PreFireStep looked at its PreFire (not saved)
	UnsignedInt m_ra3PreFireLatch = 0;	///< (E221, PREFIRE_ABORT) the frame whose request that step read (not saved)

protected:

	virtual Bool privateFireWeapon(
		const Object *sourceObj,
		Object *victimObj,
		const Coord3D* victimPos,
		Bool isProjectileDetonation,
		Bool ignoreRanges,
		WeaponBonusConditionFlags extraBonusFlags,
		ObjectID* projectileID,
		Bool inflictDamage
	) override;
	virtual Real estimateWeaponDamage(const Object *sourceObj, const Object *victimObj, const Coord3D* victimPos) override
	{
		return estimateWeaponDamage(sourceObj, victimObj, victimPos, FALSE);
	}
	Real estimateWeaponDamage(const Object *sourceObj, const Object *victimObj, const Coord3D* victimPos, Bool isForced);
	virtual void reloadWithBonus(const Object *source, const WeaponBonus& bonus, Bool loadInstantly) override;
	virtual void computeBonus(const Object *source, WeaponBonusConditionFlags extraBonusFlags, WeaponBonus& bonus) const override;
};
