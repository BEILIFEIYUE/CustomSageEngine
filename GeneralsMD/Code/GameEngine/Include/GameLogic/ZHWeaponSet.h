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

// ZHWeaponSet.h
// Zero Hour's weapon set (WeaponSet.h is the interface)

#pragma once

#include "GameLogic/WeaponSet.h"

//-------------------------------------------------------------------------------------------------
/** One of an INI object's weapon sets, Zero Hour's three slots */
class ZHWeaponTemplateSet : public WeaponTemplateSet
{
private:
	const WeaponTemplate*		m_template[WEAPONSLOT_COUNT];
	UnsignedInt							m_autoChooseMask[WEAPONSLOT_COUNT];
	KindOfMaskType					m_preferredAgainst[WEAPONSLOT_COUNT];

	static void parseWeapon(INI* ini, void *instance, void *store, const void* userData);
	static void parseAutoChoose(INI* ini, void *instance, void *store, const void* userData);
	static void parsePreferredAgainst(INI* ini, void *instance, void *store, const void* userData);

public:
	inline ZHWeaponTemplateSet()
	{
		clear();
	}

	void clear();
	void parseWeaponTemplateSet( INI* ini, const ThingTemplate* tt );

	virtual Bool hasAnyWeapons() const override;
	virtual const WeaponTemplate* getNth(WeaponSlotType n) const override { return n < WEAPONSLOT_COUNT ? m_template[n] : nullptr; }
	virtual UnsignedInt getNthCommandSourceMask(WeaponSlotType n) const override { return m_autoChooseMask[n]; }
	virtual const KindOfMaskType& getNthPreferredAgainstMask(WeaponSlotType n) const override { return m_preferredAgainst[n]; }
	virtual Int getSetClass() const override { return 0; }
};

//-------------------------------------------------------------------------------------------------
typedef std::vector<ZHWeaponTemplateSet> WeaponTemplateSetVector;

//-------------------------------------------------------------------------------------------------
class ZHWeaponSet : public WeaponSet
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

	Bool isAnyWithinTargetPitch(const Object* obj, const Object* victim) const;

protected:
	// snapshot methods
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;

public:

	ZHWeaponSet();
	virtual ~ZHWeaponSet() override;

	virtual Int getSetClass() const override { return 0; }
	virtual Int getSlotCount() const override { return WEAPONSLOT_COUNT; }
	virtual void updateWeaponSet(const Object* obj) override;
	virtual void reloadAllAmmo(const Object *obj, Bool now) override;
	virtual Bool isOutOfAmmo() const override;
	virtual Bool hasAnyWeapon() const override { return m_filledWeaponSlotMask != 0; }
	virtual Bool hasAnyDamageWeapon() const override { return m_hasDamageWeapon; }
	virtual Bool hasWeaponToDealDamageType(DamageType typeToDeal) const override { return m_totalDamageTypeMask.test(typeToDeal); }
	virtual Bool hasSingleDamageType(DamageType typeToDeal) const override { return (m_totalDamageTypeMask.test(typeToDeal) && (m_totalDamageTypeMask.count() == 1) ); }
	virtual Bool isCurWeaponLocked() const override { return m_curWeaponLockedStatus != NOT_LOCKED; }
	virtual Weapon* getCurWeapon() override { return m_weapons[m_curWeapon]; }
	virtual const Weapon* getCurWeapon() const override { return m_weapons[m_curWeapon]; }
	virtual WeaponSlotType getCurWeaponSlot() const override { return m_curWeapon; }
	virtual Weapon* findWaypointFollowingCapableWeapon() override;
	virtual const Weapon* findAmmoPipShowingWeapon() const override;
	virtual void weaponSetOnWeaponBonusChange(const Object *source) override;
	virtual UnsignedInt getMostPercentReadyToFireAnyWeapon() const override;
	virtual UnsignedInt getNthCommandSourceMask( WeaponSlotType n ) const override { return m_curWeaponTemplateSet ? m_curWeaponTemplateSet->getNthCommandSourceMask( n ) : 0; }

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

	virtual Weapon* getWeaponInWeaponSlot(WeaponSlotType wslot) const override;

	virtual ModelConditionFlags getModelConditionForWeaponSlot(WeaponSlotType wslot, WeaponSetConditionType a) const override;
};
