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
// RA3SelfProjectileUpdate.h -- OpenCNC (Red Alert 3, R5.13): a unit that flies itself as a projectile. Red Alert 3's
// BezierProjectile on a unit, launched by an ability's weapon with ProjectileSelf (RA3SpecialAbilityUpdate): the Sickle's
// leap, the Dolphin's jump, the Yari mini-sub's last dive. It flies a Bezier curve from where it is to the place or the
// unit (as the engine's DumbProjectileBehavior: its two inner points FirstPercentIndent and SecondPercentIndent of the
// way along, FirstHeight and SecondHeight above the higher end, each flight a height between the minimum and the
// maximum; it follows a target that moves by up to FlightPathAdjustDistPerSecond) at the weapon's speed, held meanwhile
// (no orders, no other movement). Running into its target, it goes off: the weapon's effects there (its warhead), and
// it is killed (DetonateCallsKill: a death of DETONATED, its death weapon for that: the Yari's warhead). NoDetonate: it never goes off (the leap, the
// jump); OnlyOnCollision: only by running into its target (else it lands). Landing (on the ground, or the sea where
// there is water): GroundHitWeapon (the Sickle's landing, which crushes), GroundHitFX, then held FinalStuckTime.
//
//   Behavior = RA3SelfProjectileUpdate ModuleTag_RA3SelfProjectile
//     FirstHeight = 150
//     FirstHeightMax = 160
//     SecondHeight = 100
//     SecondHeightMax = 110
//     FirstPercentIndent = 40%
//     SecondPercentIndent = 60%
//     FlightPathAdjustDistPerSecond = 0
//     NoDetonate = Yes
//     DetonateCallsKill = No
//     OnlyOnCollision = No
//     GroundHitWeapon = RA3_SovietAntiInfantryVehicleLandWeapon
//     GroundHitFX = RA3FX_FX_SOV_Sickle_MoveLand
//     FinalStuckTime = 1000
//   End
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/UpdateModule.h"

class FXList;
class WeaponTemplate;

//-------------------------------------------------------------------------------------------------
class RA3SelfProjectileUpdateModuleData : public UpdateModuleData
{
public:
	Real m_firstHeight = 0.0f;
	Real m_firstHeightMax = -1.0f;      ///< < m_firstHeight: none
	Real m_secondHeight = 0.0f;
	Real m_secondHeightMax = -1.0f;
	Real m_firstPercentIndent = 0.33f;
	Real m_secondPercentIndent = 0.66f;
	Real m_ra3FirstPercentIndentRaw = -1.0f;	///< OpenCNC (rules 4, E153 12-05, package 9B: ARP-8 / R42B-26) RA3FirstPercentIndentRaw, below 0 none
	Real m_ra3SecondPercentIndentRaw = -1.0f;	///< (rules 4, E153 12-05, ARP-8) RA3SecondPercentIndentRaw, below 0 none
	Real m_adjustPerFrame = 0.0f;       ///< FlightPathAdjustDistPerSecond, a frame's
	Bool m_noDetonate = FALSE;
	Bool m_detonateCallsKill = FALSE;
	Bool m_onlyOnCollision = FALSE;
	const WeaponTemplate *m_groundHitWeapon = nullptr;
	const FXList *m_groundHitFX = nullptr;
	UnsignedInt m_finalStuckTime = 0;   ///< frames

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3SelfProjectileUpdate : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3SelfProjectileUpdate, "RA3SelfProjectileUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3SelfProjectileUpdate, RA3SelfProjectileUpdateModuleData )

public:
	RA3SelfProjectileUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	/// the object's module, if it has one
	static RA3SelfProjectileUpdate *of(const Object *obj);

	/// off it goes, at the weapon's speed, to the unit (if any) or the place; FALSE if it cannot (already flying)
	/// (idle: its AI told to idle first; not from inside its attack, whose state machine that would delete)
	Bool launch(const WeaponTemplate *weapon, const Object *target, const Coord3D &pos, Bool idle = TRUE);
	/// flying, or stuck after landing
	Bool isBusy() const { return m_state != STATE_IDLE; }
	/// (2026-10-31) its weapon going off where it lands (detonate): that shot is not another leap (Weapon's plain attack)
	static Bool isDetonating() { return s_detonating; }

	virtual UpdateSleepTime update() override;
	/// (it holds itself in place while it flies)
	virtual DisabledMaskType getDisabledTypesToProcess() const override { return MAKE_DISABLED_MASK( DISABLED_HELD ); }
	virtual void onDelete() override;

private:
	enum State { STATE_IDLE, STATE_FLYING, STATE_STUCK };
	static Bool s_detonating;

	void controlPoints(Coord3D p[4]) const;
	void detonate();
	void land();
	void release();

	Int m_state;
	const WeaponTemplate *m_weapon;
	ObjectID m_target;
	Coord3D m_from;
	Coord3D m_to;
	Real m_firstHeight;         ///< this flight's
	Real m_secondHeight;
	Real m_done;                ///< 0..1 of the way
	UnsignedInt m_stuckUntil;
};
