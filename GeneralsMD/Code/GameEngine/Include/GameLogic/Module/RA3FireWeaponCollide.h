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
// RA3FireWeaponCollide.h -- CustomSageEngine (Red Alert 3, R5.10): Red Alert 3's FireWeaponCollide (a torpedo of the Naginata's
// spread, the Akula's super torpedoes): when the object runs into another (not into the ground, nor into a projectile;
// with NotProducer not into what launched it), Weapon goes off: at that object (Where = OBJECT), where it is (POSITION)
// or where this one is (SELF); its source is what launched this one, if it is still there. FireOnce: only the first
// time; DestroySelf: this one goes then. Not while it lacks one of RequiredStatus or has one of ForbiddenStatus (Red
// Alert 3's statuses).
//
//   Behavior = RA3FireWeaponCollide ModuleTag_RA3FireWeaponCollide
//     Weapon = RA3_JapanAntiVehicleShipTorpedoSpreadWarhead
//     Where = POSITION
//     FireOnce = Yes
//     DestroySelf = Yes
//     NotProducer = Yes
//   End
//
// CustomSageEngine (rules 4, E213 12-08, the 12-07 order's 9-4: R48B-9 blb48; 7A3350, E1) RA3Own (the importer's object way, the balloon bomb's;
// CSE_RA3_BALLOON_COLLIDE_OLD): an object's own, as the original's: only with an object, RA3MustBeMoving (TARGET_MUST_BE_MOVING: the
// other faster than 0.1), NotProducer, RequiredStatus / ForbiddenStatus, FireOnce; then the weapon fired as this object (Where), at
// once; DestroySelf: killed (NORMAL). Nothing under rules 3 or with the switch =1 at play.
// ---------------------------------------------------------------------------

#pragma once

#include "Common/AsciiString.h"
#include "GameLogic/Module/CollideModule.h"
#include "GameLogic/WeaponEffect.h"

#include <vector>

class WeaponTemplate;

//-------------------------------------------------------------------------------------------------
class RA3FireWeaponCollideModuleData : public CollideModuleData
{
public:
	enum Where { AT_OBJECT, AT_POSITION, AT_SELF };

	const WeaponTemplate *m_weapon = nullptr;
	Int m_where = AT_OBJECT;
	Bool m_fireOnce = FALSE;
	Bool m_destroySelf = FALSE;
	Bool m_notProducer = FALSE;
	std::vector<AsciiString> m_requiredStatus;
	std::vector<AsciiString> m_forbiddenStatus;
	Bool m_ra3Own = FALSE;           ///< CustomSageEngine (rules 4, E213 12-08, 9-4 BALLOON_COLLIDE) RA3Own: an object's own (7A3350's way)
	Bool m_ra3MustBeMoving = FALSE;  ///< (E213) RA3MustBeMoving: TARGET_MUST_BE_MOVING
	// Uprising FireWeaponCollide extensions (0x7E8F60)
	Bool m_onlyWhileMoving = FALSE;  ///< ONLY_WHILE_MOVING (& 0x2): me must be moving
	Bool m_whenBeingCrushed = FALSE; ///< WHEN_BEING_CRUSHED (& 0x20): other can crush me
	Bool m_onlyFrontCollides = FALSE; ///< ONLY_FRONT_COLLIDES (& 0x40): dot(forward, other - me) >= 0
	Bool m_disableWhileFiring = FALSE; ///< DISABLE_WHILE_FIRING (& 0x80): apply DisableType for DisableDuration on fire
	Bool m_notWhileAttacking = FALSE; ///< NOT_WHILE_ATTACKING (& 0x100): not while IS_ATTACKING / IS_FIRING_WEAPON / IS_RELOADING_WEAPON
	Bool m_checkAimDelta = FALSE;    ///< CHECK_WEAPON_AIM_DELTA (& 0x200): within AcceptableAimDelta of AimDirection
	Bool m_enemiesOnly = FALSE;      ///< Uprising !COLLIDE_WITH_FRIENDS (0x7E92A2): enemy targets only
	Bool m_stanceOnlyWhileStationary = FALSE; ///< STANCE_ONLY_FORBIDDEN_WHILE_STATIONARY (& 0x400)
	AsciiString m_forbiddenStance;   ///< ForbiddenStance (e.g. HOLD_FIRE)
	UnsignedInt m_firingInterval = 0; ///< logic frames between shots
	UnsignedInt m_firingIntervalR4 = 0; ///< Uprising 0x007E8F60: trunc(FiringInterval * 15) frames
	Int m_disableType = -1;          ///< DisabledType, -2 = TEMPORARILY_BUSY, -1 = none
	UnsignedInt m_disableDuration = 0; ///< DisableDuration frames
	Real m_aimDirection = 0.0f;      ///< radians
	Real m_acceptableAimDelta = 3.14159265f; ///< radians
	WeaponObjectFilter m_targetFilter;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3FireWeaponCollide : public CollideModule
{
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3FireWeaponCollide, RA3FireWeaponCollideModuleData );
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3FireWeaponCollide, "RA3FireWeaponCollide" )

public:
	RA3FireWeaponCollide( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	/// Called from Object::onDie on DEATH_CRUSHED so WHEN_BEING_CRUSHED triggers reliably even if SquishCollide ran first
	static void onCrushed( Object *victim, Object *crusher );

protected:
	virtual void onCollide( Object *other, const Coord3D *loc, const Coord3D *normal ) override;
	/// CustomSageEngine (rules 4, E213 12-08, 9-4 BALLOON_COLLIDE) a Red Alert 3 game of rules 4 with CSE_RA3_BALLOON_COLLIDE_OLD not 1
	static Bool ra3OwnOn();
	/// CustomSageEngine (Uprising RU1-12): CSE_RAU_COMPAT_OLD / CSE_RAU_GRINDER_COLLIDE_OLD gate
	static Bool rauGrinderCollideOn();
	/// (E213) RA3Own's way (7A3350 / Uprising 7E8F60)
	void ra3OwnCollide( Object *other );

private:
	Bool m_fired;
	UnsignedInt m_nextFireFrame = 0;
};
