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
// RA3MagneticEffectUpdate.h -- CustomSageEngine (Red Alert 3, R5.10): Red Alert 3's MagneticEffectUpdate (the Assault destroyer's
// black hole armor). While the object has all of RequiredStatus (its toggle's GENERIC_TOGGLE_STATE), every few frames
// the ones within Radius that Filter takes are drawn to it: a projectile turns to it (DumbProjectileBehavior), a unit
// that can attack it is made to (its AI); they get VictimStatus (Red Alert 3's MAGNETIZED) while within Radius.
//
//   Behavior = RA3MagneticEffectUpdate ModuleTag_RA3MagneticEffect
//     Radius = 200
//     RequiredStatus = GENERIC_TOGGLE_STATE
//     Filter = ANY +PROJECTILE +SMALL_MISSILE +INFANTRY +VEHICLE ENEMIES -STATUS:MAGNETIZED
//     VictimStatus = MAGNETIZED
//   End
// ---------------------------------------------------------------------------

#pragma once

#include "Common/AsciiString.h"
#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/WeaponEffect.h"

#include <vector>
#include <map>	// CustomSageEngine (rules 4, E178 12-06) the protected ones

class DamageInfo;
class RA3ProjectileUpdate;
class RA3BezierProjectileUpdate;

//-------------------------------------------------------------------------------------------------
class RA3MagneticEffectUpdateModuleData : public UpdateModuleData
{
public:
	Real m_radius = 250.0f;
	std::vector<AsciiString> m_requiredStatus;
	WeaponObjectFilter m_filter;
	AsciiString m_victimStatus;
	// CustomSageEngine (rules 4, E178 12-06, NBM-11: the data's +28 MinimumPullVelocity / +24 MaximumPullVelocity, 723A10; the importer's
	// ra3MagneticEffectLines: a Red Alert 3 logic frame's distances)
	Real m_ra3MinPull = 4.0f;	///< RA3MinPull
	Real m_ra3MaxPull = 20.0f;	///< RA3MaxPull
	AsciiString m_ra3ScalableDrawModuleId;	///< (E273 12-18, BLACKHOLE_SCALE: R52-40, 45B642 +8 ScalableDrawModuleId)
	AsciiString m_ra3ScaledBoneName;		///< (E273 12-18, BLACKHOLE_SCALE: R52-40, 45B6F0 +0xC ScaledBoneName)

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3MagneticEffectUpdate : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3MagneticEffectUpdate, "RA3MagneticEffectUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3MagneticEffectUpdate, RA3MagneticEffectUpdateModuleData )

public:
	RA3MagneticEffectUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual UpdateSleepTime update() override;
	virtual void onDelete() override;

	/// CustomSageEngine (rules 4, E178 12-06: claude_docs/pkg_shield_1206.md) rules 4 and CSE_RA3_MAGNET_PULL_OLD not 1 (NBM-11 / MCB1-5 / WPN-19)
	static Bool isOnAt(const Object *obj);	///< (747D80) it has a black hole armor and that is on
	static void ra3NoteDisabled(Object *obj, DisabledType type);	///< (7570F0) obj is disabled by that from now on
	static Bool ra3PullOn();
	/// (NBM-11 / SHD-18, E178 12-07: round 48 mag48, 73D490's mask 0x26 = USER_PARALYZED / EMP / UNMANNED, E2) the update runs while the
	/// owner is disabled by these alone (the frame skipped by any other: HELD, UNDERPOWERED ... a pulled shot then hangs where it is, the
	/// original's way, r48_result_A-cont 7-3). USER_PARALYZED is RA3ObjectExtension::userParalyzed()'s slot; CSE_RA3_PARALYZED_SPLIT_OLD=1: one slot
	/// for it and PARALYZED (4). When ra3PullOn; else none, as before
	virtual DisabledMaskType getDisabledTypesToProcess() const override;
	/// 770CC0 (E1): a damage to one it protects, by an attacker not MELEE, whose weapon's target it turns on itself (757060): not done
	Bool ra3Negate(Object *victim, const DamageInfo *damage);
	/// (test aids, read only, not saved) its pulls, the shots pulled onto it, the damage it negated
	UnsignedInt ra3Pulls() const { return m_ra3Pulls; }
	UnsignedInt ra3Reached() const { return m_ra3Reached; }
	UnsignedInt ra3Negated() const { return m_ra3Negated; }
	/// (E273 12-18, BLACKHOLE_SCALE: R52-40, 798CE0 / 757010 -> 527650, E2) client bone scaling: active -> Radius, inactive -> 0
	Bool ra3ScaledBone(AsciiString &drawModuleId, AsciiString &boneName, Real &amount) const;
	/// (MCB1-5: 757060's slot target) the owner of the armor that turned the unit's weapon on itself this frame or the last, while it is
	/// on; else none (Object::fireCurrentWeapon fires at it)
	/// (rules 4, E242 12-13, the third cycle's group 2 no. 14 L8 MAGNET_STICKY: R50-33 / R50-35, 757060 / 75A460 / 75A5D0 E2; t50a b E3)
	/// with ra3StickyOn: the owner of the armor its mark names while that object is there (dead or alive), the armor on or off (the mark held
	/// till its weapon's next Ready entry: ra3StickyReadyCheck)
	static Object *ra3TurnedTo(const Object *unit);
	/// CustomSageEngine (rules 4, E242 12-13, L8 MAGNET_STICKY) ra3PullOn and CSE_RA3_MAGNET_STICKY_OLD not 1
	static Bool ra3StickyOn();
	/// (E242, MAGNET_STICKY: 75A460, R50-33 (d), E2) at a shot of unit's current weapon at target (Object::fireCurrentWeapon, before
	/// ra3TurnedTo): its mark let go when the weapon has entered its Ready since the mark (CSE_RA3_MAGNET_READY_OLD=1: found at the shot) and the unit is not
	/// MAGNETIZED and target not IN_SHIELD_SPHERE. Nothing without ra3StickyOn
	static void ra3StickyReadyCheck(Object *unit, const Object *target);
	/// (75A460) a weapon of unit's is Ready at this update of its set: RA3WeaponSet::ra3RunWeapons, when ra3AskedWhenReady
	static void ra3WeaponIsReady(const Object *unit, class RA3Weapon *weapon);
	static Bool ra3AskedWhenReady();

private:
	void release(Bool all);
	// CustomSageEngine (rules 4, E178 12-06: claude_docs/pkg_shield_1206.md)
	UpdateSleepTime ra3Update();	///< 7B9C60
	Bool ra3Retarget(Object *unit);	///< 757060
	void ra3Release(Object *o);		///< 7AB430
	void ra3ReleaseAll();			///< 7B9B70
	void ra3Scan();					///< 770D60: the allies it protects
	void ra3DropProtected();		///< 73D4A0
	Bool ra3IsDrawn(const Object *o) const;	///< VictimStatus on it (a projectile's: its own flag)
	void ra3SetDrawn(Object *o, Bool on);
	RA3ProjectileUpdate *ra3Pullable(Object *o) const;	///< not INFANTRY / VEHICLE, with RA3ProjectileUpdate
	RA3BezierProjectileUpdate *ra3PullableBezier(Object *o) const;	///< not INFANTRY / VEHICLE, KINDOF_PROJECTILE with RA3BezierProjectileUpdate

	std::vector<ObjectID> m_drawn;      ///< the ones it has drawn (VictimStatus on them)
	Bool m_ra3Active = FALSE;	///< (rules 4, E178) on (798CE0 / 757010's +109; saved, version 2)
	std::map<ObjectID, UnsignedInt> m_ra3Protected;	///< (rules 4, E178) the allies it protects, the frame each was last seen (saved, version 2)
	UnsignedInt m_ra3Pulls = 0;		///< (E178, a test aid) not saved
	UnsignedInt m_ra3Reached = 0;	///< (E178, a test aid) not saved
	UnsignedInt m_ra3Negated = 0;	///< (E178, a test aid) not saved
};
