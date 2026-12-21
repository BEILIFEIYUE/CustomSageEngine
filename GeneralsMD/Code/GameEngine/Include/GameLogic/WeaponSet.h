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

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// WeaponSet.h

#pragma once

#include "Lib/BaseType.h"
#include "Common/GameType.h"
#include "Common/KindOf.h"
#include "Common/ModelState.h"
#include "Common/SparseMatchFinder.h"
#include "Common/Snapshot.h"
#include "GameLogic/Damage.h"

//-------------------------------------------------------------------------------------------------
class INI;
class Object;
class Weapon;
class WeaponTemplate;

enum CommandSourceType CPP_11(: Int);
enum DamageType CPP_11(: Int);

// for WeaponSetType. Part of detangling.
#include "GameLogic/WeaponSetType.h"

//-------------------------------------------------------------------------------------------------
// for WeaponSetFlags. Part of detangling.
#include "GameLogic/WeaponSetFlags.h"

#ifdef DEFINE_WEAPONSLOTTYPE_NAMES
static const char *const TheWeaponSlotTypeNames[] =
{
	"PRIMARY",
	"SECONDARY",
	"TERTIARY",
	"RA3_SLOT4",
	"RA3_SLOT5",
	"RA3_SLOT6",
	"RA3_SLOT7",
	"RA3_SLOT8",
	"RA3_SLOT9",
	"RA3_SLOT10",
	"RA3_SLOT11",
	"RA3_SLOT12",

	nullptr
};
static_assert(ARRAY_SIZE(TheWeaponSlotTypeNames) == WEAPONSLOT_COUNT + 1, "Incorrect array size");

static const LookupListRec TheWeaponSlotTypeNamesLookupList[] =
{
	{ "PRIMARY",		PRIMARY_WEAPON },
	{ "SECONDARY",	SECONDARY_WEAPON },
	{ "TERTIARY",		TERTIARY_WEAPON },
	{ "RA3_SLOT4",	RA3_WEAPON_4 },
	{ "RA3_SLOT5",	RA3_WEAPON_5 },
	{ "RA3_SLOT6",	RA3_WEAPON_6 },
	{ "RA3_SLOT7",	RA3_WEAPON_7 },
	{ "RA3_SLOT8",	RA3_WEAPON_8 },
	{ "RA3_SLOT9",	RA3_WEAPON_9 },
	{ "RA3_SLOT10",	RA3_WEAPON_10 },
	{ "RA3_SLOT11",	RA3_WEAPON_11 },
	{ "RA3_SLOT12",	RA3_WEAPON_12 },

	{ nullptr, 0	}
};
static_assert(ARRAY_SIZE(TheWeaponSlotTypeNamesLookupList) == WEAPONSLOT_COUNT + 1, "Incorrect array size");

#endif

//-------------------------------------------------------------------------------------------------
#ifdef DEFINE_WEAPONCONDITIONMAP

//Kris: I did not write this code, but I am adding comments to clarify it.
//When I ran into this, I discovered that it was grossly out of date. It wasn't
//clearly identified as a "lookup table", but hopefully now it makes sense. I've
//updated it as of May 2003 when I added RIDER1-8 conditions.

//Purpose: Whenever you change a weaponset, the model condition state associated with it
//will be properly set exclusively.
static const ModelConditionFlagType TheWeaponSetTypeToModelConditionTypeMap[WEAPONSET_COUNT] =
{
	/*WEAPONSET_VETERAN*/								MODELCONDITION_WEAPONSET_VETERAN,
	/*WEAPONSET_ELITE*/									MODELCONDITION_WEAPONSET_ELITE,
	/*WEAPONSET_HERO*/									MODELCONDITION_WEAPONSET_HERO,
	/*WEAPONSET_PLAYER_UPGRADE*/				MODELCONDITION_WEAPONSET_PLAYER_UPGRADE,
	/*WEAPONSET_CRATEUPGRADE_ONE*/			MODELCONDITION_WEAPONSET_CRATEUPGRADE_ONE,
	/*WEAPONSET_CRATEUPGRADE_TWO*/			MODELCONDITION_WEAPONSET_CRATEUPGRADE_TWO,
	/*WEAPONSET_VEHICLE_HIJACK*/				MODELCONDITION_INVALID,
	/*WEAPONSET_CARBOMB*/								MODELCONDITION_INVALID,
	/*WEAPONSET_MINE_CLEARING_DETAIL*/	MODELCONDITION_INVALID,
	/*WEAPONSET_RIDER1*/								MODELCONDITION_RIDER1,	//Added these for different riders, but feel free to use these for anything.
	/*WEAPONSET_RIDER2*/								MODELCONDITION_RIDER2,
	/*WEAPONSET_RIDER3*/								MODELCONDITION_RIDER3,
	/*WEAPONSET_RIDER4*/								MODELCONDITION_RIDER4,
	/*WEAPONSET_RIDER5*/								MODELCONDITION_RIDER5,
	/*WEAPONSET_RIDER6*/								MODELCONDITION_RIDER6,
	/*WEAPONSET_RIDER7*/								MODELCONDITION_RIDER7,
	/*WEAPONSET_RIDER8*/								MODELCONDITION_RIDER8,
	/*WEAPONSET_RA3_STATUS_1*/	MODELCONDITION_INVALID,
	/*WEAPONSET_RA3_STATUS_2*/	MODELCONDITION_INVALID,
	/*WEAPONSET_RA3_STATUS_3*/	MODELCONDITION_INVALID,
	/*WEAPONSET_RA3_STATUS_4*/	MODELCONDITION_INVALID,
	/*WEAPONSET_RA3_STATUS_5*/	MODELCONDITION_INVALID,
	/*WEAPONSET_RA3_STATUS_6*/	MODELCONDITION_INVALID,
	/*WEAPONSET_RA3_STATUS_7*/	MODELCONDITION_INVALID,
	/*WEAPONSET_RA3_STATUS_8*/	MODELCONDITION_INVALID,
	/*WEAPONSET_RA3_UPGRADE_BIT0*/	MODELCONDITION_INVALID,
	/*WEAPONSET_RA3_UPGRADE_BIT1*/	MODELCONDITION_INVALID,
	/*WEAPONSET_RA3_UPGRADE_BIT2*/	MODELCONDITION_INVALID,
	/*WEAPONSET_RA3_UPGRADE_BIT3*/	MODELCONDITION_INVALID,
	/*WEAPONSET_RA3_UPGRADE_BIT4*/	MODELCONDITION_INVALID,
};
#endif

//-------------------------------------------------------------------------------------------------
enum WeaponSetConditionType CPP_11(: Int)
{
	WSF_INVALID = -1,

	WSF_NONE = 0,
	WSF_FIRING,
	WSF_BETWEEN,
	WSF_RELOADING,
	WSF_PREATTACK,

	WSF_COUNT
};

//-------------------------------------------------------------------------------------------------
class WeaponTemplateSet
{
	friend class SageBinaryBinder;
private:
	const ThingTemplate*		m_thingTemplate;	// needed for save/load
	WeaponSetFlags					m_types;
	const WeaponTemplate*		m_template[WEAPONSLOT_COUNT];
	UnsignedInt							m_autoChooseMask[WEAPONSLOT_COUNT];
	KindOfMaskType					m_preferredAgainst[WEAPONSLOT_COUNT];
	Bool										m_isReloadTimeShared;
	Bool										m_isWeaponLockSharedAcrossSets; ///< A weapon set so similar that it is safe to hold locks across
	UnsignedInt							m_independentSlots;	///< OpenCNC: slots (bits) that fire besides the current weapon (Red Alert 3's weapon slots)
	Bool										m_noInterleavedFiring;	///< OpenCNC: a weapon that is reloading is not swapped for another one that is ready (Red Alert 3)
	/// OpenCNC (R11.2 (5)): Red Alert 3's weapon slots: the slot (group, 0 the first) each engine slot's weapon is in, and that
	/// slot's WeaponChoiceCriteria (RA3SlotGroups, RA3SlotCriteria; WeaponSet::ra3ChooseInGroup)
	Int											m_ra3Group[WEAPONSLOT_COUNT];
	Int											m_ra3Criteria[WEAPONSLOT_COUNT];
	Bool										m_ra3Grouped;
	/// OpenCNC (rules 4 in use, E254 12-14, the fourth cycle's no. 4 SLOT_TURRET_AIM) "RA3SlotOf = <engine slot> <ID> TURRET|HARDPOINT" (the
	/// importer's, a line for each weapon laid): the Red Alert 3 slot ID of each engine slot (0: none) and the hardpoint slots (no turret)
	Int											m_ra3SlotId[WEAPONSLOT_COUNT];
	UnsignedInt							m_ra3HardpointSlots;

	static void parseWeapon(INI* ini, void *instance, void *store, const void* userData);
	static void parseRA3SlotGroups(INI* ini, void *instance, void *store, const void* userData);
	static void parseRA3SlotCriteria(INI* ini, void *instance, void *store, const void* userData);
	static void parseRA3SlotOf(INI* ini, void *instance, void *store, const void* userData);	// (E254)
	static void parseAutoChoose(INI* ini, void *instance, void *store, const void* userData);
	static void parsePreferredAgainst(INI* ini, void *instance, void *store, const void* userData);

public:
	inline WeaponTemplateSet()
	{
		clear();
	}

	const ThingTemplate* friend_getThingTemplate() const { return m_thingTemplate; }	// only for WeaponSet::xfer
	const WeaponSetFlags& friend_getWeaponSetFlags() const { return m_types; }	// only for WeaponSet::xfer

	void clear();
	void parseWeaponTemplateSet( INI* ini, const ThingTemplate* tt );
	void buildFromRA3LiveSlots(
		const ThingTemplate *tt,
		const WeaponTemplate *const templates[WEAPONSLOT_COUNT],
		const Int groups[WEAPONSLOT_COUNT],
		const Int criteria[WEAPONSLOT_COUNT],
		const Int slotIds[WEAPONSLOT_COUNT],
		UnsignedInt hardpointMask,
		UnsignedInt independentMask,
		Bool grouped,
		Bool noInterleaved );
	Bool matchesRA3Layout( const WeaponTemplateSet &other ) const;
	Bool testWeaponSetFlag( WeaponSetType wst ) const;
	Bool isSharedReloadTime() const { return m_isReloadTimeShared; }
	Bool isWeaponLockSharedAcrossSets() const {return m_isWeaponLockSharedAcrossSets; }
	UnsignedInt getIndependentSlots() const { return m_independentSlots; }
	Bool isNoInterleavedFiring() const { return m_noInterleavedFiring; }
	/// (R11.2 (5)) Red Alert 3's slots: whether the set has them; an engine slot's group (-1: no weapon) and criteria
	Bool hasRA3Groups() const { return m_ra3Grouped; }
	Int getRA3Group(WeaponSlotType n) const { return m_ra3Group[n]; }
	Int getRA3Criteria(WeaponSlotType n) const { return m_ra3Criteria[n]; }
	/// (rules 4 in use, E254 12-14, SLOT_TURRET_AIM) an engine slot's Red Alert 3 slot ID (0: none given) and whether that slot is a hardpoint
	Int getRA3SlotId(WeaponSlotType n) const { return m_ra3SlotId[n]; }
	Bool isRA3HardpointSlot(WeaponSlotType n) const { return (m_ra3HardpointSlots & (1u << n)) != 0; }

	Bool hasAnyWeapons() const;
	inline const WeaponTemplate* getNth(WeaponSlotType n) const { return m_template[n]; }
	inline UnsignedInt getNthCommandSourceMask(WeaponSlotType n) const { return m_autoChooseMask[n]; }
	inline const KindOfMaskType& getNthPreferredAgainstMask(WeaponSlotType n) const { return m_preferredAgainst[n]; }

	inline Int getConditionsYesCount() const { return 1; }
	inline const WeaponSetFlags& getNthConditionsYes(Int i) const { return m_types; }
#if defined(RTS_DEBUG)
	inline AsciiString getDescription() const { return "ArmorTemplateSet"; }
#endif
};

//-------------------------------------------------------------------------------------------------
typedef std::vector<WeaponTemplateSet> WeaponTemplateSetVector;

//-------------------------------------------------------------------------------------------------
enum WeaponChoiceCriteria CPP_11(: Int)
{
	PREFER_MOST_DAMAGE,		///< choose the weapon that will do the most damage
	PREFER_LONGEST_RANGE	///< choose the weapon with the longest range (that will do nonzero damage)
};

//-------------------------------------------------------------------------------------------------
/// OpenCNC (R11.2 (5)): Red Alert 3's WeaponChoiceCriteria, in its order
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
enum WeaponLockType CPP_11(: Int)
{
	NOT_LOCKED,							///< Weapon is not locked
	LOCKED_TEMPORARILY,			///< Weapon is locked until clip is empty, or current "attack" state exits
	LOCKED_PERMANENTLY			///< Weapon is locked until explicitly unlocked or lock is changed to another weapon
};

//-------------------------------------------------------------------------------------------------
enum CanAttackResult CPP_11(: Int)
{
	//Worst scenario to best scenario -- These must be done this way now!
	ATTACKRESULT_NOT_POSSIBLE,					//Can't possibly attack target.
	ATTACKRESULT_INVALID_SHOT,					//Not a clear shot
	ATTACKRESULT_POSSIBLE_AFTER_MOVING, //I can attack, but after moving closer.
	ATTACKRESULT_POSSIBLE,							//I can attack now.
};

//-------------------------------------------------------------------------------------------------
class WeaponSet : public Snapshot
{
private:
	const WeaponTemplateSet*	m_curWeaponTemplateSet;
	Weapon*										m_weapons[WEAPONSLOT_COUNT];
	WeaponSlotType						m_curWeapon;
	WeaponLockType						m_curWeaponLockedStatus;
	UnsignedInt								m_filledWeaponSlotMask;
	Int												m_totalAntiMask;						///< anti mask of all current weapons
	DamageTypeFlags						m_totalDamageTypeMask;			///< damagetype mask of all current weapons
	Bool											m_hasPitchLimit;
	Bool											m_hasDamageWeapon;
	// OpenCNC (rules 4, E240 12-12, L8 INTERLEAVE_PICK) 78B5F0's remembered weapon (the slot's +24: -1 = its 5, none), the AI's current weapon
	// to put back after the fire round and the one picked for it (-1: none). Not in the CRC. (E253 12-14, E240-D5) the remembered one saved by
	// version 4 (a rules-4 game with WEAPON_CACHE or MAGNET_MARK_WEAPON on; else not saved, the HEAD's STAND-IN)
	Int m_ra3IlMem = -1;
	Int m_ra3IlRestore = -1;
	Int m_ra3IlPicked = -1;
	// (rules 4, E253 12-14, INTERLEAVE_PICK_AFTER) the remembered one as the fire round's first pick found it (-2: that pick did not run): the
	// pick again after the PreFire step starts from it (ra3InterleaveRepick); not saved (within a round)
	Int m_ra3IlBefore = -2;
	// (rules 4, E253 12-14, WEAPON_CACHE: R47B-14, 78B830 / 6F8B20, E1 + E2) the weapons made for its slots and not in them now: a weapon set
	// change parks them, kept with their state (rounds, timers, reload, mark), taken back by (slot, template) when a set has them again
	// (ra3Reuse); deleted with the weapon set. Saved by version 4; not in the CRC
	std::vector<Weapon *> m_ra3Cache;
	Weapon *ra3Reuse(Weapon *old, const WeaponTemplate *t, WeaponSlotType wslot);
	WeaponTemplateSet m_ra3LiveSets[2];
	Byte m_ra3LiveSetIdx = 0;
	Bool m_usingRA3LiveSet = FALSE;
	static void evaluateRA3LiveSlots(const Object *obj, WeaponTemplateSet &outSet);

	Bool isAnyWithinTargetPitch(const Object* obj, const Object* victim) const;

protected:
	// snapshot methods
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;

public:

	WeaponSet();
	~WeaponSet();

	static Bool ra3NativeWeaponSlotsOn();
	Bool hasRA3InitializedSet() const { return m_curWeaponTemplateSet != nullptr; }
	void updateWeaponSet(const Object* obj);
	void reloadAllAmmo(const Object *obj, Bool now);
	Bool isOutOfAmmo() const;
	Bool hasAnyWeapon() const { return m_filledWeaponSlotMask != 0; }
	Bool hasAnyDamageWeapon() const { return m_hasDamageWeapon; }
	Bool hasWeaponToDealDamageType(DamageType typeToDeal) const { return m_totalDamageTypeMask.test(typeToDeal); }
	Bool hasSingleDamageType(DamageType typeToDeal) const { return (m_totalDamageTypeMask.test(typeToDeal) && (m_totalDamageTypeMask.count() == 1) ); }
	Bool isCurWeaponLocked() const { return m_curWeaponLockedStatus != NOT_LOCKED; }
	Weapon* getCurWeapon() { return m_weapons[m_curWeapon]; }
	const Weapon* getCurWeapon() const { return m_weapons[m_curWeapon]; }
	WeaponSlotType getCurWeaponSlot() const { return m_curWeapon; }
	Weapon* findWaypointFollowingCapableWeapon();
	const Weapon* findAmmoPipShowingWeapon() const;
	void weaponSetOnWeaponBonusChange(const Object *source);
	/// OpenCNC: the slots that fire besides the current weapon (the weapon set's IndependentSlots: Red Alert 3's
	/// weapon slots fire at the same time); each one that is ready and can reach the victim fires at it
	UnsignedInt getIndependentSlots() const;
	/// OpenCNC (rules 4 in use, E254 12-14, SLOT_TURRET_AIM) the current weapon set's Red Alert 3 slot ID of an engine slot (0: none)
	Int getRA3SlotIdOf(WeaponSlotType wslot) const { return m_curWeaponTemplateSet ? m_curWeaponTemplateSet->getRA3SlotId(wslot) : 0; }
	Bool isRA3HardpointSlotOf(WeaponSlotType wslot) const { return m_curWeaponTemplateSet && m_curWeaponTemplateSet->isRA3HardpointSlot(wslot); }
	/// OpenCNC (rules 4, E201 12-07, 8b-2 INTERLEAVE_NEXTFRAME) its template set has AllowInterleavedFiring (NoInterleavedFiring not set)
	Bool isRA3InterleavedFiring() const { return m_curWeaponTemplateSet != nullptr && !m_curWeaponTemplateSet->isNoInterleavedFiring(); }
	/// OpenCNC (rules 4, E240 12-12, L8 INTERLEAVE_PICK: R49-15 (1) = R49B-7, 78B5F0 bz32.c, E1; 78B651-78B65C, E2) the weapon its interleaved
	/// slot asks this fire round, made the current weapon till ra3InterleaveRestore: the remembered one while not in its Reload and the
	/// current one or not Ready; else the current one when Ready; else the slot's first Ready one; none: the current one (no request: its
	/// hold, Weapon::ra3InterleaveHolds). Weapon::ra3InterleavePickOn; not with a locked weapon
	void ra3InterleavePick(const Object *obj);
	/// (E240) the AI's current weapon back after the fire round (unless something chose another meanwhile)
	void ra3InterleaveRestore();
	/// OpenCNC (rules 4, E253 12-14, INTERLEAVE_PICK_AFTER: R51-82 = R51E-13, 7AD200 calls 78B5F0 after every weapon's machine has stepped, E2)
	/// the pick made again after the PreFire step (Weapon::ra3PreFireStep) from the remembered weapon the round's first pick started from
	/// (the first only puts the weapon whose PreFire is due current for that step: ours fires through the current weapon, the original's
	/// machine fires its own). Weapon::ra3InterleavePickAfterOn
	void ra3InterleaveRepick(const Object *obj);
	/// OpenCNC (rules 4, E253 12-14, MAGNET_MARK_WEAPON: 7AB430 -> 78B9B0 (79A980), R51C-72-3, E2 + E1) every weapon of its slots, the parked
	/// ones too, whose mark names armor (its owner's id): the mark cleared
	void ra3ClearMarks(ObjectID armor);
	/// OpenCNC (rules 4, E268 12-16, the fifth cycle's no. 4 PARKED_STEP: R52TB-28, E2 + E3; Weapon::ra3ParkedStepOn) the parked weapons'
	/// step: those whose shot's Fire is over enter their next state, each lets its mark go at its Ready entry (ra3ParkedStep); the
	/// first frame one's Fire ends (ra3ParkedEnterPending; 0: none); the parked weapon named, not one of taken (then added to it), for
	/// a toggle's reload of every entry (ra3ParkedTake; nullptr: none)
	void ra3ParkedStep(const Object *obj);
	UnsignedInt ra3ParkedEnterPending() const;
	Weapon *ra3ParkedTake(const AsciiString &name, std::vector<Weapon *> &taken);
	/// OpenCNC (rules 4, Route 1 R1-2 PREFIRE_PERTARGET_SET: 0x7AD3E0 -> 0x711A80 -> 0x6F8A80 & 0x7EE5B0, E1 + E2)
	Int ra3ShotsFiredAtTarget(const Object *victim, const Coord3D *pos) const;
	void ra3LeftAimAll();
	void fireIndependentWeapons(Object *source, Object *victim);
	void fireIndependentWeapons(Object *source, const Coord3D *pos);
	/// OpenCNC (Red Alert 3, R5.10): whether a weapon of these anti-masks may hit the victim (a sweep's weapon)
	static Bool antiMaskTakes(Int antiMask, const Object *victim, Int forbiddenMask = 0);
	/// (R11.2 (3)) one of the wanted classes and none of the forbidden ones (Red Alert 3's RequiredAntiMask and
	/// ForbiddenAntiMask); GGC_RA3_ANTI_OLD=1: the forbidden ones are not looked at
	static Bool antiAllows(Int antiMask, Int forbiddenMask, Int victimMask);
	/// GGC_RA3_ANTI_OLD=1 (the target classes and ForbiddenAntiMask as before R11.2 (3)), GGC_RA3_REACH_OLD=1 (the effects'
	/// filters not looked at when choosing a target)
	static Bool ra3AntiOld();
	static Bool ra3ReachOld();
	/// (R11.2 (5)) GGC_RA3_CHOICE_OLD=1: Red Alert 3's weapon sets choose as Zero Hour's (chooseBestWeaponForTarget)
	static Bool ra3ChoiceOld();
	/// OpenCNC (rules 4, E272 12-18, FRIEND_WEAPON_TARGET: R52-79 = R52C-16 / -17 / -18, rcu52 E2 + test29-1-p40 E3) a Red Alert 3 game of
	/// rules 4 with GGC_RA3_FRIEND_WEAPON_TARGET_OLD not 1: player non-force attack asks each weapon's RadiusDamageAffects (ALLIES / ENEMIES)
	/// and nuggets rather than rejecting non-enemies upfront, and returns NOT_POSSIBLE on non-force failure (plain arrow, not cant-attack)
	static Bool ra3FriendWeaponTargetOn();
	/// OpenCNC (rules 4, Allies Playtest #4, GGC_RA3_FORCE_ATTACK_FRIEND_OLD: 0x713950 -> 0x6F9410, 0x790D80 -> 0x6FB7D0, 0x78CDE0, E2)
	static Bool ra3ForceAttackFriendOn();
	static Bool ra3ForceAttackHoverClickOn();
	static Bool ra3IsSourceForceAttacking(const Object *source, Bool explicitForced = FALSE);
	static Bool ra3IsTargetForceAttacked(const Object *source, const Object *victim);
	/// (R11.2 (5)) Red Alert 3: the weapon one of its slots (a group of engine slots) chooses against the victim, by the
	/// slot's WeaponChoiceCriteria (the original's 0x79B8D0); -1 when the group has no weapon. `found`: one that can
	/// target it (else the group's first, the original's 0x712FE0)
	Int ra3ChooseInGroup(Int group, const Object *obj, const Object *victim, CommandSourceType cmdSource, Bool &found) const;
	/// (R11.2) what a weapon must be able to target to target the victim (ra3: with Red Alert 3's classes)
	static Int victimAntiMask(const Object *victim, Bool ra3);
	UnsignedInt getMostPercentReadyToFireAnyWeapon() const;
	inline UnsignedInt getNthCommandSourceMask( WeaponSlotType n ) const { return m_curWeaponTemplateSet ? m_curWeaponTemplateSet->getNthCommandSourceMask( n ) : 0; }

	Bool setWeaponLock( WeaponSlotType weaponSlot, WeaponLockType lockType );
	void releaseWeaponLock(WeaponLockType lockType);
	Bool isSharedReloadTime() const;

	//When an AIAttackState is over, it needs to clean up any weapons that might be in leech range mode
	//or else those weapons will have unlimited range!
	void clearLeechRangeModeForAllWeapons();

	/**
		Determines if the unit has any weapon that could conceivably
		harm the victim. this does not take range, ammo, etc. into
		account, but immutable weapon properties, such as "can you
		target airborne victims".
	*/
	CanAttackResult getAbleToAttackSpecificObject( AbleToAttackType t, const Object* obj, const Object* victim, CommandSourceType commandSource, WeaponSlotType specificSlot = (WeaponSlotType)-1 ) const;

	//When calling this function, all conditions must be validated to the point where we have decided that we wish to attack the object (faction checks, etc).
	//Now, we are determining if the attack itself is able to be performed!
	CanAttackResult getAbleToUseWeaponAgainstTarget( AbleToAttackType attackType, const Object *source, const Object *victim, const Coord3D *pos, CommandSourceType commandSource, WeaponSlotType specificSlot = (WeaponSlotType)-1 ) const;

	/**
		Selects the best weapon for the given target, and sets it as the current weapon.
		If there is no weapon that can damage the target, false is returned (and the current-weapon is unchanged).
		Note that this DOES take weapon attack range into account.
	*/
	Bool chooseBestWeaponForTarget(const Object* obj, const Object* victim, WeaponChoiceCriteria criteria, CommandSourceType cmdSource);

	Weapon* getWeaponInWeaponSlot(WeaponSlotType wslot) const;

	static ModelConditionFlags getModelConditionForWeaponSlot(WeaponSlotType wslot, WeaponSetConditionType a);
};
