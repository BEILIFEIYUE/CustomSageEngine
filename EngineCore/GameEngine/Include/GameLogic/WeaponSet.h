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
//
// What every engine's weapon set is to Object: WeaponSet (an object's weapons) and WeaponTemplateSet (their templates), no behavior in
// either. Zero Hour's are ZHWeaponSet (ZHWeaponSet.h), three slots; SAGE 2's are RA3WeaponSet (RA3Weapon/RA3WeaponSet.h).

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

	nullptr
};
static_assert(ARRAY_SIZE(TheWeaponSlotTypeNames) == WEAPONSLOT_COUNT + 1, "Incorrect array size");

static const LookupListRec TheWeaponSlotTypeNamesLookupList[] =
{
	{ "PRIMARY",		PRIMARY_WEAPON },
	{ "SECONDARY",	SECONDARY_WEAPON },
	{ "TERTIARY",		TERTIARY_WEAPON },

	{ nullptr, 0	}
};
static_assert(ARRAY_SIZE(TheWeaponSlotTypeNamesLookupList) == WEAPONSLOT_COUNT + 1, "Incorrect array size");

static const LookupListRec TheExtendedWeaponSlotTypeNamesLookupList[] =
{
	{ "PRIMARY",		PRIMARY_WEAPON },
	{ "SECONDARY",	SECONDARY_WEAPON },
	{ "TERTIARY",		TERTIARY_WEAPON },
	SAGE_WEAPONSLOTS(SAGE_WEAPONSLOT_LOOKUP_ENTRY)

	{ nullptr, 0	}
};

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
	SAGE_WEAPONSETS(SAGE_WEAPONSET_CONDITION)	// the later engine's own have none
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
/** The weapon templates of a template under some conditions: what every engine has of them */
class WeaponTemplateSet
{
protected:
	const ThingTemplate*		m_thingTemplate = nullptr;	// needed for save/load
	WeaponSetFlags					m_types;
	Bool										m_isReloadTimeShared = FALSE;
	Bool										m_isWeaponLockSharedAcrossSets = FALSE; ///< A weapon set so similar that it is safe to hold locks across

	WeaponTemplateSet() { m_types.clear(); }

public:
	const ThingTemplate* friend_getThingTemplate() const { return m_thingTemplate; }	// only for a weapon set's xfer
	const WeaponSetFlags& friend_getWeaponSetFlags() const { return m_types; }	// only for a weapon set's xfer

	Bool testWeaponSetFlag( WeaponSetType wst ) const { return m_types.test( wst ); }
	Bool isSharedReloadTime() const { return m_isReloadTimeShared; }
	Bool isWeaponLockSharedAcrossSets() const {return m_isWeaponLockSharedAcrossSets; }

	virtual Bool hasAnyWeapons() const = 0;
	virtual const WeaponTemplate* getNth(WeaponSlotType n) const = 0;		///< nullptr too for a slot this set's class has not
	virtual UnsignedInt getNthCommandSourceMask(WeaponSlotType n) const = 0;
	virtual const KindOfMaskType& getNthPreferredAgainstMask(WeaponSlotType n) const = 0;
	/// this set's class (0: Zero Hour's), for a cast without RTTI
	virtual Int getSetClass() const = 0;

	inline Int getConditionsYesCount() const { return 1; }
	inline const WeaponSetFlags& getNthConditionsYes(Int i) const { return m_types; }
#if defined(RTS_DEBUG)
	inline AsciiString getDescription() const { return "ArmorTemplateSet"; }
#endif
};

//-------------------------------------------------------------------------------------------------
enum WeaponChoiceCriteria CPP_11(: Int)
{
	PREFER_MOST_DAMAGE,		///< choose the weapon that will do the most damage
	PREFER_LONGEST_RANGE	///< choose the weapon with the longest range (that will do nonzero damage)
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
/** An object's weapons, whichever engine's */
class WeaponSet : public Snapshot
{
public:

	WeaponSet() { }
	virtual ~WeaponSet() { }

	/// the weapon set of a new object of that template: what a later engine's creator makes (nullptr: not its object), else Zero Hour's
	static WeaponSet *create(const ThingTemplate *tt);
	typedef WeaponSet *(*Creator)(const ThingTemplate *tt);
	static void setCreator(Creator creator) { s_creator = creator; }

	/// this weapon set's class (0: Zero Hour's), for a cast without RTTI
	virtual Int getSetClass() const = 0;
	virtual Int getSlotCount() const = 0;
	virtual void updateWeaponSet(const Object* obj) = 0;
	virtual void reloadAllAmmo(const Object *obj, Bool now) = 0;
	virtual Bool isOutOfAmmo() const = 0;
	virtual Bool hasAnyWeapon() const = 0;
	virtual Bool hasAnyDamageWeapon() const = 0;
	virtual Bool hasWeaponToDealDamageType(DamageType typeToDeal) const = 0;
	virtual Bool hasSingleDamageType(DamageType typeToDeal) const = 0;
	virtual Bool isCurWeaponLocked() const = 0;
	virtual Weapon* getCurWeapon() = 0;
	virtual const Weapon* getCurWeapon() const = 0;
	virtual WeaponSlotType getCurWeaponSlot() const = 0;
	virtual Weapon* findWaypointFollowingCapableWeapon() = 0;
	virtual const Weapon* findAmmoPipShowingWeapon() const = 0;
	virtual void weaponSetOnWeaponBonusChange(const Object *source) = 0;
	virtual UnsignedInt getMostPercentReadyToFireAnyWeapon() const = 0;
	virtual UnsignedInt getNthCommandSourceMask( WeaponSlotType n ) const = 0;

	virtual Bool setWeaponLock( WeaponSlotType weaponSlot, WeaponLockType lockType ) = 0;
	virtual void releaseWeaponLock(WeaponLockType lockType) = 0;
	virtual Bool isSharedReloadTime() const = 0;

	//When an AIAttackState is over, it needs to clean up any weapons that might be in leech range mode
	//or else those weapons will have unlimited range!
	virtual void clearLeechRangeModeForAllWeapons() = 0;

	/**
		Determines if the unit has any weapon that could conceivably
		harm the victim. this does not take range, ammo, etc. into
		account, but immutable weapon properties, such as "can you
		target airborne victims".
	*/
	virtual CanAttackResult getAbleToAttackSpecificObject( AbleToAttackType t, const Object* obj, const Object* victim, CommandSourceType commandSource, WeaponSlotType specificSlot = (WeaponSlotType)-1 ) const = 0;

	//When calling this function, all conditions must be validated to the point where we have decided that we wish to attack the object (faction checks, etc).
	//Now, we are determining if the attack itself is able to be performed!
	virtual CanAttackResult getAbleToUseWeaponAgainstTarget( AbleToAttackType attackType, const Object *source, const Object *victim, const Coord3D *pos, CommandSourceType commandSource, WeaponSlotType specificSlot = (WeaponSlotType)-1 ) const = 0;

	/**
		Selects the best weapon for the given target, and sets it as the current weapon.
		If there is no weapon that can damage the target, false is returned (and the current-weapon is unchanged).
		Note that this DOES take weapon attack range into account.
	*/
	virtual Bool chooseBestWeaponForTarget(const Object* obj, const Object* victim, WeaponChoiceCriteria criteria, CommandSourceType cmdSource) = 0;

	virtual Weapon* getWeaponInWeaponSlot(WeaponSlotType wslot) const = 0;

	virtual ModelConditionFlags getModelConditionForWeaponSlot(WeaponSlotType wslot, WeaponSetConditionType a) const = 0;

private:

	static Creator s_creator;
};
