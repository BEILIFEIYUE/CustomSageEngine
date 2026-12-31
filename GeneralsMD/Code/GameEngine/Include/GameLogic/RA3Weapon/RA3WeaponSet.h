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

// FILE: RA3WeaponSet.h ////////////////////////////////////////////////////////////////////////////
// Desc:   the weapon set of an object with SAGE 2 weapons: up to twelve slots, their groups and choice
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#include "GameLogic/WeaponSet.h"
#include "GameLogic/RA3Weapon/RA3Weapon.h"
#include "GameLogic/RA3Weapon/RA3WeaponSlots.h"

//-------------------------------------------------------------------------------------------------
/// CustomSageEngine (R11.2 (5)): Red Alert 3's WeaponChoiceCriteria, in its order
enum RA3WeaponChoiceCriteria CPP_11(: Int)
{
	RA3_PREFER_MOST_DAMAGE,
	RA3_PREFER_LONGEST_RANGE,
	RA3_PREFER_GRAB_OVER_DAMAGE,
	RA3_PREFER_LEAST_MOVEMENT,
	RA3_SELECT_AT_RANDOM,
	RA3_USE_WEAPONSET_DEFAULT_CRITERIA,
	RA3_WEAPON_CHOICE_COUNT
};

//-------------------------------------------------------------------------------------------------
/** A set of weapon templates with SAGE 2's slots */
//-------------------------------------------------------------------------------------------------
class RA3WeaponTemplateSet : public WeaponTemplateSet
{
	friend class SageBinaryBinder;
private:
	const WeaponTemplate*		m_template[RA3_WEAPONSLOT_COUNT];
	UnsignedInt							m_autoChooseMask[RA3_WEAPONSLOT_COUNT];
	KindOfMaskType					m_preferredAgainst[RA3_WEAPONSLOT_COUNT];
	UnsignedInt							m_independentSlots;	///< CustomSageEngine: slots (bits) that fire besides the current weapon (Red Alert 3's weapon slots)
	Bool										m_noInterleavedFiring;	///< CustomSageEngine: a weapon that is reloading is not swapped for another one that is ready (Red Alert 3)
	/// CustomSageEngine (R11.2 (5)): Red Alert 3's weapon slots: the slot (group, 0 the first) each engine slot's weapon is in, and that
	/// slot's WeaponChoiceCriteria (RA3SlotGroups, RA3SlotCriteria; WeaponSet::ra3ChooseInGroup)
	Int											m_ra3Group[RA3_WEAPONSLOT_COUNT];
	Int											m_ra3Criteria[RA3_WEAPONSLOT_COUNT];
	Bool										m_ra3Grouped;
	/// CustomSageEngine (rules 4 in use, E254 12-14, the fourth cycle's no. 4 SLOT_TURRET_AIM) "RA3SlotOf = <engine slot> <ID> TURRET|HARDPOINT" (the
	/// importer's, a line for each weapon laid): the Red Alert 3 slot ID of each engine slot (0: none) and the hardpoint slots (no turret)
	Int											m_ra3SlotId[RA3_WEAPONSLOT_COUNT];
	UnsignedInt							m_ra3HardpointSlots;

public:
	enum { SET_CLASS = 1 };

	RA3WeaponTemplateSet() { clear(); }
	/// a set of three slots (the common template's INI ones) as one of these: no groups, no independent slots
	explicit RA3WeaponTemplateSet(const WeaponTemplateSet &zh);

	virtual Int getSetClass() const override { return SET_CLASS; }
	static const RA3WeaponTemplateSet *cast(const WeaponTemplateSet *s)
	{
		return s != nullptr && s->getSetClass() == SET_CLASS ? static_cast<const RA3WeaponTemplateSet *>(s) : nullptr;
	}

	void clear();
	void buildFromRA3LiveSlots(
		const ThingTemplate *tt,
		const WeaponTemplate *const templates[RA3_WEAPONSLOT_COUNT],
		const Int groups[RA3_WEAPONSLOT_COUNT],
		const Int criteria[RA3_WEAPONSLOT_COUNT],
		const Int slotIds[RA3_WEAPONSLOT_COUNT],
		UnsignedInt hardpointMask,
		UnsignedInt independentMask,
		Bool grouped,
		Bool noInterleaved );
	Bool matchesRA3Layout( const RA3WeaponTemplateSet &other ) const;
	UnsignedInt getIndependentSlots() const { return m_independentSlots; }
	Bool isNoInterleavedFiring() const { return m_noInterleavedFiring; }
	/// (R11.2 (5)) Red Alert 3's slots: whether the set has them; an engine slot's group (-1: no weapon) and criteria
	Bool hasRA3Groups() const { return m_ra3Grouped; }
	Int getRA3Group(WeaponSlotType n) const { return m_ra3Group[n]; }
	Int getRA3Criteria(WeaponSlotType n) const { return m_ra3Criteria[n]; }
	/// (rules 4 in use, E254 12-14, SLOT_TURRET_AIM) an engine slot's Red Alert 3 slot ID (0: none given) and whether that slot is a hardpoint
	Int getRA3SlotId(WeaponSlotType n) const { return m_ra3SlotId[n]; }
	Bool isRA3HardpointSlot(WeaponSlotType n) const { return (m_ra3HardpointSlots & (1u << n)) != 0; }

	virtual Bool hasAnyWeapons() const override;
	virtual const WeaponTemplate* getNth(WeaponSlotType n) const override { return m_template[n]; }
	virtual UnsignedInt getNthCommandSourceMask(WeaponSlotType n) const override { return m_autoChooseMask[n]; }
	virtual const KindOfMaskType& getNthPreferredAgainstMask(WeaponSlotType n) const override { return m_preferredAgainst[n]; }
};

//-------------------------------------------------------------------------------------------------
/** An object's weapons in SAGE 2's slots */
//-------------------------------------------------------------------------------------------------
class RA3WeaponSet : public WeaponSet
{
private:
	const RA3WeaponTemplateSet*	m_curWeaponTemplateSet;
	RA3Weapon*										m_weapons[RA3_WEAPONSLOT_COUNT];
	WeaponSlotType						m_curWeapon;
	WeaponLockType						m_curWeaponLockedStatus;
	UnsignedInt								m_filledWeaponSlotMask;
	Int												m_totalAntiMask;						///< anti mask of all current weapons
	DamageTypeFlags						m_totalDamageTypeMask;			///< damagetype mask of all current weapons
	Bool											m_hasPitchLimit;
	Bool											m_hasDamageWeapon;
	// CustomSageEngine (rules 4, E240 12-12, L8 INTERLEAVE_PICK) 78B5F0's remembered weapon (the slot's +24: -1 = its 5, none), the AI's current weapon
	// to put back after the fire round and the one picked for it (-1: none). Not in the CRC. (E253 12-14, E240-D5) the remembered one saved by
	// version 4 and up: every saved game
	Int m_ra3IlMem = -1;
	Int m_ra3IlRestore = -1;
	Int m_ra3IlPicked = -1;
	// (rules 4, E253 12-14, INTERLEAVE_PICK_AFTER) the remembered one as the fire round's first pick found it (-2: that pick did not run): the
	// pick again after the PreFire step starts from it (ra3InterleaveRepick); not saved (within a round)
	Int m_ra3IlBefore = -2;
	// (rules 4, E253 12-14, WEAPON_CACHE: R47B-14, 78B830 / 6F8B20, E1 + E2) the weapons made for its slots and not in them now: a weapon set
	// change parks them, kept with their state (rounds, timers, reload, mark), taken back by (slot, template) when a set has them again
	// (ra3Reuse); deleted with the weapon set. Saved by version 4; not in the CRC
	std::vector<RA3Weapon *> m_ra3Cache;
	void ra3MakeAll( const Object *owner, const RA3WeaponTemplateSet &first );	///< BIRTH_WEAPONS: all it will ever have, parked
	/// (7AD200) what the slots' weapons were last chosen for, and in which set: not chosen again till one of them changes. (not saved: chosen anew)
	static Bool ra3ChoiceOnceOn();
	Bool ra3FireHanded( Object *owner );	///< TRUE: over
	Bool m_ra3Handed = FALSE;
	Int m_ra3HandedSlot = 0;
	ObjectID m_ra3HandedAt = INVALID_ID;
	Coord3D m_ra3HandedPlace = { 0.0f, 0.0f, 0.0f };
	UnsignedInt m_ra3HandedSeen = 0;		///< the updates since
	Bool m_ra3Runs = FALSE;					///< ra3RunWeapons runs it
	const RA3Weapon *m_ra3InUse[RA3_WEAPONSLOT_COUNT] = {};		///< each slot's at its last step (+20; only compared; not saved)
	ObjectID m_ra3ChosenFor = INVALID_ID;
	const RA3WeaponTemplateSet *m_ra3ChosenIn = nullptr;
	Bool m_ra3ChosenFound = FALSE;
	RA3Weapon *ra3Reuse(RA3Weapon *old, const WeaponTemplate *t, WeaponSlotType wslot);
	RA3WeaponTemplateSet m_ra3LiveSets[2];
	Byte m_ra3LiveSetIdx = 0;
	Bool m_usingRA3LiveSet = FALSE;
	/// Zero Hour's sets in use, as RA3WeaponTemplateSet (a template without SAGE 2 weapon sets), and the set each was made of
	RA3WeaponTemplateSet m_zhSets[2];
	const WeaponTemplateSet *m_zhFrom[2] = { nullptr, nullptr };
	const RA3WeaponTemplateSet *takeSet(const WeaponTemplateSet *set);
	static void evaluateRA3LiveSlots(const Object *obj, RA3WeaponTemplateSet &outSet);

	Bool isAnyWithinTargetPitch(const Object* obj, const Object* victim) const;
	CanAttackResult ableAgainstOld( AbleToAttackType attackType, const Object *source, const Object *victim, const Coord3D *pos, CommandSourceType commandSource, WeaponSlotType specificSlot ) const;	///< (RA3WeaponSetOld.inl, as the two below)
	Bool lockWeaponOld( WeaponSlotType weaponSlot, WeaponLockType lockType );
	Bool chooseBestOld( const Object *obj, const Object *victim, WeaponChoiceCriteria criteria, CommandSourceType cmdSource );
	CanAttackResult ra3AbleAgainst( AbleToAttackType attackType, const Object *source, const Object *victim, const Coord3D *pos, CommandSourceType commandSource, WeaponSlotType specificSlot ) const;	///< (79A620) the best any of its weapons, or its riders, can do

protected:
	// snapshot methods
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;

public:

	RA3WeaponSet();
	virtual ~RA3WeaponSet() override;

	/// WeaponSet::create's: a RA3WeaponSet for a template with SAGE 2 weapon sets, or for every object of a game without Zero Hour's data;
	/// nullptr: not SAGE 2's object
	static WeaponSet *create(const ThingTemplate *tt);
	/// the RA3WeaponSet a weapon set is; nullptr: it is Zero Hour's
	static RA3WeaponSet *cast(WeaponSet *s);
	/// an object's, for asking and stepping it: one without weapons for an object with Zero Hour's weapon set
	static RA3WeaponSet &of(const Object *obj);
	/// 7AD200's machines, from its module's update (RA3WeaponSetUpdate), before the frame's requests and shots: every weapon it has, the parked
	/// ones too; then the shot handed to it
	void ra3RunWeapons( Object *owner );
	/** (7576E0, E1) one shot of that slot's weapon handed to it, at an object, else (INVALID_ID) at a place: it fires by itself at its weapon
		set's second update from then on (the first leaves Ready), so a frame sooner when the set stands behind the module that hands it (test27:
		1046, 1038), once it is ready, asking neither range nor aim, whether its owner has an AI or not. An object that is gone: no shot.
		Handed again before it fired: at the new one. ra3TakeShotBack: not any more */
	void ra3HandShot( const Object *owner, WeaponSlotType slot, ObjectID victim, const Coord3D &place );
	void ra3TakeShotBack();
	Bool ra3HasShotHanded() const { return m_ra3Handed; }
	/// SHOT_GOES: the shot handed to it asked for once its slot's weapons have stepped, till that shot is gone; a shot asked for of any weapon
	void ra3HandedAsks( Object *owner );
	Bool ra3AnyAsked() const;
	/// (7AD200, E1) a slot that takes another weapon in use: the one before is no more asked for
	void ra3NoteInUse( Int group );
	/// CHOICE_FIRST (7AD200: 79B8D0 after 75A070, before the machines; E1): what the slot takes for the target it has now, the slot in hand too
	void ra3ChooseFirst( const Object *owner, Int group );
	/// (RA3AIUpdateInterface::chooseWeaponForPosition) it was told to attack a place: the slot in hand is chosen as the weapon set runs next
	void ra3ChooseForPlaceLater() { m_ra3PlaceDue = TRUE; }
	Bool ra3TakePlaceDue() { const Bool due = m_ra3PlaceDue; m_ra3PlaceDue = FALSE; return due; }
	/// CHOICE_NONE (712FE0): each slot (or that one) that has just been left without a target; TURRET_RETARGET (6DC060): one that has another object now, its turret
	/// is told. After its weapons have looked (ra3ReacquireStep)
	void ra3ChoiceWithout( const Object *owner, Int onlyGroup = -1 );
	/// PARKED_IN_SLOT (7AD200, E1): a parked weapon steps with the others of its slot
	Bool ra3StepTakesParked( const Object *owner, RA3Weapon *weapon ) const;
	WeaponLockType ra3LockNow() const { return m_curWeaponLockedStatus; }
	void ra3LockAs( WeaponLockType lock ) { m_curWeaponLockedStatus = lock; }
	static void ra3RunHandedShots();	///< each frame, after the objects' updates
	static void ra3ListHandedShots( Object *first );	///< the list anew, of the objects from that one on (nullptr: empty)
	static const RA3WeaponSet *cast(const WeaponSet *s) { return cast(const_cast<WeaponSet *>(s)); }

	/// (rules 4, E252 12-14, KNOCK_NOFIRE: R51-05, 759DF0 asked for each slot, E2) an object's independent weapons fired; none while it is
	/// thrown or lies (ra3KnockHoldsFire)
	static void fireIndependent(Object *source, Object *victim);
	static void fireIndependent(Object *source, const Coord3D *pos);
	static Bool ra3NativeWeaponSlotsOn();
	Bool hasRA3InitializedSet() const { return m_curWeaponTemplateSet != nullptr; }
	virtual Int getSetClass() const override { return RA3WeaponTemplateSet::SET_CLASS; }
	virtual Int getSlotCount() const override { return RA3_WEAPONSLOT_COUNT; }
	virtual void updateWeaponSet(const Object* obj) override;
	virtual void reloadAllAmmo(const Object *obj, Bool now) override;
	virtual Bool isOutOfAmmo() const override;
	virtual Bool hasAnyWeapon() const override { return m_filledWeaponSlotMask != 0; }
	virtual Bool hasAnyDamageWeapon() const override { return m_hasDamageWeapon; }
	const std::vector<RA3Weapon *> &ra3Parked() const { return m_ra3Cache; }	///< those of its slots that are not in use now
	virtual Bool hasWeaponToDealDamageType(DamageType typeToDeal) const override { return m_totalDamageTypeMask.test(typeToDeal); }
	virtual Bool hasSingleDamageType(DamageType typeToDeal) const override { return (m_totalDamageTypeMask.test(typeToDeal) && (m_totalDamageTypeMask.count() == 1) ); }
	virtual Bool isCurWeaponLocked() const override { return ra3HasLocks() && m_curWeaponLockedStatus != NOT_LOCKED; }
	/// WEAPON_LOCK: Red Alert 3 has none; CSE_RA3_WEAPON_LOCK_OLD=1 and Command & Conquer 3's games do. Who would lock a weapon or free it asks this first
	static Bool ra3HasLocks();
	virtual RA3Weapon* getCurWeapon() override { return m_weapons[m_curWeapon]; }
	virtual const RA3Weapon* getCurWeapon() const override { return m_weapons[m_curWeapon]; }
	virtual WeaponSlotType getCurWeaponSlot() const override { return m_curWeapon; }
	virtual RA3Weapon* findWaypointFollowingCapableWeapon() override;
	virtual const RA3Weapon* findAmmoPipShowingWeapon() const override;
	virtual void weaponSetOnWeaponBonusChange(const Object *source) override;
	/// CustomSageEngine: the slots that fire besides the current weapon (the weapon set's IndependentSlots: Red Alert 3's
	/// weapon slots fire at the same time); each one that is ready and can reach the victim fires at it
	UnsignedInt getIndependentSlots() const;
	/// CustomSageEngine (rules 4 in use, E254 12-14, SLOT_TURRET_AIM) the current weapon set's Red Alert 3 slot ID of an engine slot (0: none)
	Int getRA3SlotIdOf(WeaponSlotType wslot) const { return m_curWeaponTemplateSet ? m_curWeaponTemplateSet->getRA3SlotId(wslot) : 0; }
	Bool isRA3HardpointSlotOf(WeaponSlotType wslot) const { return m_curWeaponTemplateSet && m_curWeaponTemplateSet->isRA3HardpointSlot(wslot); }
	/// CustomSageEngine (rules 4, E201 12-07, 8b-2 INTERLEAVE_NEXTFRAME) its template set has AllowInterleavedFiring (NoInterleavedFiring not set)
	Bool isRA3InterleavedFiring() const { return m_curWeaponTemplateSet != nullptr && !m_curWeaponTemplateSet->isNoInterleavedFiring(); }
	/// CustomSageEngine (rules 4, E240 12-12, L8 INTERLEAVE_PICK: R49-15 (1) = R49B-7, 78B5F0 bz32.c, E1; 78B651-78B65C, E2) the weapon its interleaved
	/// slot asks this fire round, made the current weapon till ra3InterleaveRestore: the remembered one while not in its Reload and the
	/// current one or not Ready; else the current one when Ready; else the slot's first Ready one; none: the current one (no request: its
	/// hold, Weapon::ra3InterleaveHolds). Weapon::ra3InterleavePickOn; not with a locked weapon
	void ra3InterleavePick(const Object *obj);
	/// (E240) the AI's current weapon back after the fire round (unless something chose another meanwhile)
	void ra3InterleaveRestore();
	/// CustomSageEngine (rules 4, E253 12-14, INTERLEAVE_PICK_AFTER: R51-82 = R51E-13, 7AD200 calls 78B5F0 after every weapon's machine has stepped, E2)
	/// the pick made again after the PreFire step (Weapon::ra3PreFireStep) from the remembered weapon the round's first pick started from
	/// (the first only puts the weapon whose PreFire is due current for that step: ours fires through the current weapon, the original's
	/// machine fires its own). Weapon::ra3InterleavePickAfterOn
	void ra3InterleaveRepick(const Object *obj);
	/// CustomSageEngine (rules 4, E253 12-14, MAGNET_MARK_WEAPON: 7AB430 -> 78B9B0 (79A980), R51C-72-3, E2 + E1) every weapon of its slots, the parked
	/// ones too, whose mark names armor (its owner's id): the mark cleared
	void ra3ClearMarks(ObjectID armor);
	/// CustomSageEngine (rules 4, E268 12-16, the fifth cycle's no. 4 PARKED_STEP: R52TB-28, E2 + E3; Weapon::ra3ParkedStepOn) the parked weapons'
	/// step: those whose shot's Fire is over enter their next state, each lets its mark go at its Ready entry (ra3ParkedStep); the
	/// first frame one's Fire ends (ra3ParkedEnterPending; 0: none); the parked weapon named, not one of taken (then added to it), for
	/// a toggle's reload of every entry (ra3ParkedTake; nullptr: none)
	void ra3ParkedStep(const Object *obj);
	UnsignedInt ra3ParkedEnterPending() const;
	RA3Weapon *ra3ParkedTake(const AsciiString &name, std::vector<RA3Weapon *> &taken);
	/// CustomSageEngine (rules 4, Route 1 R1-2 PREFIRE_PERTARGET_SET: 0x7AD3E0 -> 0x711A80 -> 0x6F8A80 & 0x7EE5B0, E1 + E2)
	Int ra3ShotsFiredAtTarget(const Object *victim, const Coord3D *pos) const;
	void ra3LeftAimAll();
	void fireIndependentWeapons(Object *source, Object *victim);
	void fireIndependentWeapons(Object *source, const Coord3D *pos);
	/// SLOT_ORDER: the slots can be run one by one; the group that is in hand; the slot number a group has (0: none)
	Bool ra3RunsByNumber() const;
	Int ra3GroupInHand() const;
	Int ra3SlotIdOfGroup(Int group) const;
	static Int s_ra3OnlyGroup;		///< fireIndependentWeapons: that group alone (-1: all but the one in hand)
	/// SLOT_BY_SLOT (7AD200, E1): the group whose weapons the steps before a shot are for. ALL: every weapon's; REST: those of no group, the parked ones
	/// and what is done once
	enum { STEP_ALL = -1, STEP_REST = RA3_WEAPONSLOT_COUNT };
	static Int s_ra3StepGroup;
	Bool ra3StepTakes(Int slot) const;
	static Bool ra3StepEnds() { return s_ra3StepGroup == STEP_ALL || s_ra3StepGroup == STEP_REST; }
	Bool ra3HasGroup(Int group) const;
private:
	Bool ra3AskHanded( Object *owner, Object *victim );
	/// (7AD200, E1) every slot but the one in hand, or the one slot of s_ra3OnlySlotTurret: at the object, or at the place
	void ra3FireOtherSlots(Object *source, Object *victim, const Coord3D *pos);
	Int ra3SlotsChoice(Int group, const Object *source, const Object *victim, const Coord3D *pos);
	/// what each slot chose and for which target (+28, +32, +36 of a slot; not saved, as m_ra3ChosenFor: chosen anew after a load)
	struct SlotChoice
	{
		const RA3WeaponTemplateSet *in = nullptr;
		ObjectID target = INVALID_ID;
		Coord3D place = { 0.0f, 0.0f, 0.0f };
		Int slot = -1;
		UnsignedInt at = ~0u;		///< the update ra3ChooseFirst asked in: one draw in it
	};
	SlotChoice m_ra3SlotChoice[RA3_WEAPONSLOT_COUNT];
	Bool m_ra3PlaceDue = FALSE;		///< (not saved: over within the frame; ra3ChooseFirst chooses for that place all the same)
	UnsignedInt m_ra3HadTarget = 0;		///< the slots (a bit each) with a target at their last look (version 9)
	ObjectID m_ra3LookedAt[RA3_WEAPONSLOT_COUNT] = {};		///< the object each had then (INVALID_ID: none or a place; version 9)
	void ra3TellTurret( const Object *owner, Int group ) const;
	void fireOthersOld( Object *source, Object *victim );				///< (RA3WeaponSetOld.inl)
	void fireOthersOld( Object *source, const Coord3D *pos );
public:
	static Bool ra3EverySlotOn();
	Bool ra3OnlyEmpty( AbleToAttackType attackType, const Object *source, const Object *victim ) const;	///< (759420's 1) of an INVALID_SHOT: it could, were a clip not empty just now
	Bool ra3SlotsAsk() const;		///< every slot of it has its weapon note its request (759DF0), each update it has one
	/// that slot's weapon the current one; the slot that was
	Int ra3TakeInHand(Int slot);
	/// CustomSageEngine (Red Alert 3, R5.10): whether a weapon of these anti-masks may hit the victim (a sweep's weapon)
	static Bool antiMaskTakes(Int antiMask, const Object *victim, Int forbiddenMask = 0);
	/// (R11.2 (3)) one of the wanted classes and none of the forbidden ones (Red Alert 3's RequiredAntiMask and
	/// ForbiddenAntiMask); CSE_RA3_ANTI_OLD=1: the forbidden ones are not looked at
	static Bool antiAllows(Int antiMask, Int forbiddenMask, Int victimMask);
	/// CSE_RA3_ANTI_OLD=1 (the target classes and ForbiddenAntiMask as before R11.2 (3)), CSE_RA3_REACH_OLD=1 (the effects'
	/// filters not looked at when choosing a target)
	static Bool ra3AntiOld();
	static Bool ra3ReachOld();
	/// (747260, E1) the weapon can do something to that one: one of its classes, and an effect that takes it. Nothing of its state or its range
	/// forcedToo: 713950 is told when the source attacks that one by force (then whose it is does not matter)
	static Bool ra3CanHit( const RA3Weapon *weapon, const Object *source, const Object *victim, Bool forcedToo = TRUE );
	/// CARRIED_REACH (759420, E1): one inside something can attack what is out of its reach "after moving", as any that is not IMMOBILE itself.
	/// Whoever would move it asks whether it may go (7454F0). CSE_RA3_CARRIED_REACH_OLD=1: it cannot
	static Bool ra3CarriedReachOn();
	/// ABLE_SET_GATE (79A620, 83AEE0; E1): those inside are asked before the thing itself, and by its weapons only when these take that class of
	/// target. CSE_RA3_ABLE_SET_GATE_OLD=1: by its weapons, always
	static Bool ra3AbleSetGateOn();
	/// (R11.2 (5)) CSE_RA3_CHOICE_OLD=1: Red Alert 3's weapon sets choose as Zero Hour's (chooseBestWeaponForTarget)
	static Bool ra3ChoiceOld();
	/// CustomSageEngine (rules 4, E272 12-18, FRIEND_WEAPON_TARGET: R52-79 = R52C-16 / -17 / -18, rcu52 E2 + test29-1-p40 E3) a Red Alert 3 game of
	/// rules 4 with CSE_RA3_FRIEND_WEAPON_TARGET_OLD not 1: player non-force attack asks each weapon's RadiusDamageAffects (ALLIES / ENEMIES)
	/// and nuggets rather than rejecting non-enemies upfront, and returns NOT_POSSIBLE on non-force failure (plain arrow, not cant-attack)
	static Bool ra3FriendWeaponTargetOn();
	/// CustomSageEngine (rules 4, Allies Playtest #4, CSE_RA3_FORCE_ATTACK_FRIEND_OLD: 0x713950 -> 0x6F9410, 0x790D80 -> 0x6FB7D0, 0x78CDE0, E2)
	static Bool ra3ForceAttackFriendOn();
	static Bool ra3ForceAttackHoverClickOn();
	static Bool ra3IsSourceForceAttacking(const Object *source, Bool explicitForced = FALSE);
	static Bool ra3IsTargetForceAttacked(const Object *source, const Object *victim);
	/// (R11.2 (5)) Red Alert 3: the weapon one of its slots (a group of engine slots) chooses against the victim, by the
	/// slot's WeaponChoiceCriteria (the original's 0x79B8D0); -1 when the group has no weapon. `found`: one that can
	/// target it (else the group's first, the original's 0x712FE0)
	Int ra3ChooseForPlace(Int group, const Object *obj, const Coord3D *place) const;
	const RA3Weapon *ra3WeaponInUseOf(Int slotId, const Object *owner, const Object *victim) const;
	Int ra3ChooseInGroup(Int group, const Object *obj, const Object *victim, CommandSourceType cmdSource, Bool &found) const;
	/// (R11.2) what a weapon must be able to target to target the victim (ra3: with Red Alert 3's classes)
	static Int victimAntiMask(const Object *victim, Bool ra3);
	virtual UnsignedInt getMostPercentReadyToFireAnyWeapon() const override;
	virtual UnsignedInt getNthCommandSourceMask( WeaponSlotType n ) const override { return m_curWeaponTemplateSet ? m_curWeaponTemplateSet->getNthCommandSourceMask( n ) : 0; }

	/// Red Alert 3 has no weapon lock (RA3WeaponSet.cpp, WEAPON_LOCK): the first says whether there is a weapon there, the second does nothing
	virtual Bool setWeaponLock( WeaponSlotType weaponSlot, WeaponLockType lockType ) override;
	virtual void releaseWeaponLock(WeaponLockType lockType) override;
	virtual Bool isSharedReloadTime() const override;

	//When an AIAttackState is over, it needs to clean up any weapons that might be in leech range mode
	//or else those weapons will have unlimited range!
	virtual void clearLeechRangeModeForAllWeapons() override;

	/**
		Determines if the unit has any weapon that could conceivably
		harm the victim. this does not take range, ammo, etc. into
		account, but immutable weapon properties, such as "can you
		target airborne victims".
	*/
	virtual CanAttackResult getAbleToAttackSpecificObject( AbleToAttackType t, const Object* obj, const Object* victim, CommandSourceType commandSource, WeaponSlotType specificSlot = (WeaponSlotType)-1 ) const override;

	//When calling this function, all conditions must be validated to the point where we have decided that we wish to attack the object (faction checks, etc).
	//Now, we are determining if the attack itself is able to be performed!
	virtual CanAttackResult getAbleToUseWeaponAgainstTarget( AbleToAttackType attackType, const Object *source, const Object *victim, const Coord3D *pos, CommandSourceType commandSource, WeaponSlotType specificSlot = (WeaponSlotType)-1 ) const override;

	/**
		Selects the best weapon for the given target, and sets it as the current weapon.
		If there is no weapon that can damage the target, false is returned (and the current-weapon is unchanged).
		Note that this DOES take weapon attack range into account.
	*/
	virtual Bool chooseBestWeaponForTarget(const Object* obj, const Object* victim, WeaponChoiceCriteria criteria, CommandSourceType cmdSource) override;

	virtual RA3Weapon* getWeaponInWeaponSlot(WeaponSlotType wslot) const override;

	virtual ModelConditionFlags getModelConditionForWeaponSlot(WeaponSlotType wslot, WeaponSetConditionType a) const override;
};
