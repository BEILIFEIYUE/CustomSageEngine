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
// RA3Superweapons.h -- OpenCNC (Red Alert 3, R6.8): what the superweapons put on the map.
//
// RA3AttributeModifierAuraUpdate (Red Alert 3's AttributeModifierAuraUpdate: the Iron Curtain's effect): every
// RefreshDelay, the AttributeModifier on what Filter takes within Range of it (not itself, but with AllowSelf), its
// RA3AttributeModifierPool keeping it for the modifier's Duration from then.
//
// OpenCNC (rules 4, E101 11-30, the garrison aura package: r42 result B part 2 six-2; 756520 / 722860 / 6D9C10, E1 + E2;
// claude_docs/aurapkg_1130.md) in a Red Alert 3 game of rules 4, as the original: with ContainedOnly (AffectContainedOnly)
// the riders of its own container, whatever their distance (the garrisons: AttributeModifier_Garrisoned on the men inside);
// with AttacheeOnly the parent it is attached to (RA3AttachUpdate: the burst drone's slowing); with HordeMembersOnly none
// (STAND-IN: no skirmish data); with RequiredStatus (RequiredObjectStatusFlags) only while one of those Red Alert 3 statuses
// is on (the Tesla trooper's short circuit); dying, on only with RunWhileDead; never on one whose Red Alert 3 KindOf has
// IGNORED_IN_GUI, nor above MaxActiveRank; AntiCategory: the target pool's categories held till the modifier would end
// (RA3AttributeModifierPool::holdCategories); again after trunc(15 x RefreshSeconds) + (its id mod 7) frames. Each part has its
// _OLD switch (=1: as before): GGC_RA3_AURA_CONTAINED_OLD (the targets), GGC_RA3_AURA_COND_OLD (the conditions),
// GGC_RA3_AURA_STAGGER_OLD (the refresh).
//
//     RA3ContainedOnly = Yes          RA3AttacheeOnly = Yes          RA3HordeMembersOnly = Yes
//     RA3RequiredStatus = GENERIC_TOGGLE_STATE                        RA3RunWhileDead = Yes
//     RA3MaxActiveRank = 0            RA3AntiCategory = 0            RA3RefreshSeconds = 0.5
//
//   Behavior = RA3AttributeModifierAuraUpdate ModuleTag_RA3Aura
//     Modifier = AttributeModifier_IronCurtain
//     RefreshDelay = 100
//     Range = 100
//     Filter = ANY +STRUCTURE +VEHICLE
//   End
//
// RA3GatherEjectUpdate (Red Alert 3's GatherEjectUpdate: the Vacuum Imploder's effect): for Lifetime, every ScanTime
// it takes the nearest that Filter takes within EffectDistance (held) while it has room (a group of Slots x Slots x Slots
// cells, UnitSpacing apart, round the point HeightOffGround above its middle, turning by RotationSpeed radians a frame
// about each axis; the nearest cells first) and draws them in, faster and faster (GatherAcceleration a frame): along the
// ground till they are within LiftOffGroundDistance of its middle, then up into their cell (LIFTED_INTO_AIR), where they
// stay. When its time is up the group is crushed (what was lifted into it dies, and falls), the others are let go, and
// it is gone.
//
//   Behavior = RA3GatherEjectUpdate ModuleTag_RA3GatherEject
//     Lifetime = 8000
//     Slots = 5
//     ScanTime = 200
//     HeightOffGround = 75
//     EffectDistance = 200
//     LiftOffGroundDistance = 75
//     GatherAcceleration = 0.01
//     RotationSpeed = X:0.05 Y:0 Z:0.1
//     UnitSpacing = X:20 Y:20 Z:20
//     Filter = ANY +INFANTRY +AIRCRAFT +VEHICLE
//   End
//
// RA3EncloseUpdate (Red Alert 3's EncloseBehavior: the Nanoswarm Hive's dome): while it is there, nothing gets through
// the sphere of Radius round it: the damage to what Filter takes, from a source on the other side (inside to out, or
// out to in), is not done (Object::attemptDamage); HitFX (R6.8 (3)) where it stops, on the dome towards the outer one.
//
//   Behavior = RA3EncloseUpdate ModuleTag_RA3Enclose
//     Radius = 300
//     HitFX = FX_NanoSwarmHit
//     Filter = ANY +STRUCTURE +INFANTRY +PROJECTILE +VEHICLE
//   End
//
// RA3MonitorSpecialPowerTimerUpdate (Red Alert 3's MonitorSpecialPowerTimerUpdate, R6.8 (2): a superweapon's look when
// it is ready): ReadyCondition on its model while its power is ready (charged, not paused by low power), off while not.
//
//   Behavior = RA3MonitorSpecialPowerTimerUpdate ModuleTag_RA3MonitorTimer
//     SpecialPowerTemplate = RA3_SpecialPowerIronCurtain
//     ReadyCondition = SPECIALPOWER1_READY
//   End
// ---------------------------------------------------------------------------

#pragma once

#include "Common/ModelState.h"
#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/WeaponEffect.h"

#include <vector>

class DamageInfo;
class FXList;
class SpecialPowerTemplate;

//-------------------------------------------------------------------------------------------------
class RA3AttributeModifierAuraUpdateModuleData : public UpdateModuleData
{
public:
	AsciiString m_modifier;
	UnsignedInt m_refreshDelay = 3;   ///< frames
	Real m_range = 0.0f;
	WeaponObjectFilter m_filter;
	Bool m_allowSelf = FALSE;
	Bool m_allowPowerWhenAttacking = TRUE;	///< OpenCNC (RAU 0x00756520, +104 AllowPowerWhenAttacking)
	// OpenCNC (rules 4, E101 11-30, the garrison aura package) the original's other fields (read only under rules 4)
	Bool m_ra3ContainedOnly = FALSE;      ///< AffectContainedOnly (GGC_RA3_AURA_CONTAINED_OLD)
	Bool m_ra3AttacheeOnly = FALSE;       ///< AffectAttacheeOnly (GGC_RA3_AURA_CONTAINED_OLD)
	Bool m_ra3HordeMembersOnly = FALSE;   ///< AffectHordeMembersOnly (GGC_RA3_AURA_CONTAINED_OLD)
	std::vector<AsciiString> m_ra3RequiredStatus;   ///< RequiredObjectStatusFlags, Red Alert 3's names (GGC_RA3_AURA_COND_OLD)
	Bool m_ra3RunWhileDead = FALSE;       ///< RunWhileDead (GGC_RA3_AURA_COND_OLD)
	Int m_ra3MaxActiveRank = 0;           ///< MaxActiveRank, 0: none (GGC_RA3_AURA_COND_OLD)
	UnsignedInt m_ra3AntiCategory = 0;    ///< AntiCategory, bit c: category c (GGC_RA3_AURA_COND_OLD)
	Real m_ra3RefreshSeconds = -1.0f;     ///< RefreshDelay in seconds as the data holds it, -1: not given (GGC_RA3_AURA_STAGGER_OLD)
	Bool m_ra3ShowDebugCircle = FALSE;    ///< ShowDebugCircle

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3AttributeModifierAuraUpdate : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3AttributeModifierAuraUpdate, "RA3AttributeModifierAuraUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3AttributeModifierAuraUpdate, RA3AttributeModifierAuraUpdateModuleData )

public:
	RA3AttributeModifierAuraUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual UpdateSleepTime update() override;

	/// (rules 4, E101 11-30, the garrison aura package) its parts: the new way in a Red Alert 3 game of rules 4 unless their
	/// _OLD switch is 1
	static Bool containedOn();   ///< GGC_RA3_AURA_CONTAINED_OLD
	static Bool condOn();        ///< GGC_RA3_AURA_COND_OLD
	static Bool staggerOn();     ///< GGC_RA3_AURA_STAGGER_OLD

private:
	/// (rules 4, E101 11-30: 722860) its modifier on one target, when its filter takes it (and, the conditions on, 722860's)
	void ra3Affect(Object *target);
	static void ra3AffectRider(Object *rider, void *aura);   ///< (CONTAINED) ra3Affect for each rider
	/// (rules 4, E101 11-30: 6D9C10) the sleep till the next refresh
	UpdateSleepTime ra3AuraSleep() const;
};

//-------------------------------------------------------------------------------------------------
class RA3GatherEjectUpdateModuleData : public UpdateModuleData
{
public:
	UnsignedInt m_lifetime = 0;       ///< frames
	Int m_slots = 1;
	UnsignedInt m_scanTime = 6;
	Real m_heightOffGround = 0.0f;
	Real m_effectDistance = 0.0f;
	Real m_liftOffGroundDistance = 75.0f;
	Real m_gatherAcceleration = 0.01f;
	Coord3D m_rotationSpeed = {0.0f, 0.0f, 0.0f};
	Coord3D m_unitSpacing = {20.0f, 20.0f, 20.0f};
	WeaponObjectFilter m_filter;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3GatherEjectUpdate : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3GatherEjectUpdate, "RA3GatherEjectUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3GatherEjectUpdate, RA3GatherEjectUpdateModuleData )

public:
	RA3GatherEjectUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual DisabledMaskType getDisabledTypesToProcess() const override { return DISABLEDMASK_ALL; }
	virtual UpdateSleepTime update() override;
	virtual void onDelete() override;

private:
	/// the group crushed (crush: what was lifted into it dies), the others let go
	void release(Bool crush);

	struct Held
	{
		ObjectID id = INVALID_ID;
		Real speed = 0;
		Int cell = 0;            ///< its place in the group (the nearest cells first)
		Bool lifted = FALSE;     ///< in the air (not dragged along the ground any more)
	};
	std::vector<Held> m_held;
	UnsignedInt m_end;
	UnsignedInt m_nextScan;
};

//-------------------------------------------------------------------------------------------------
class RA3EncloseUpdateModuleData : public UpdateModuleData
{
public:
	Real m_radius = 0.0f;
	const FXList *m_hitFX = nullptr;
	WeaponObjectFilter m_filter;
	/// OpenCNC (rules 4, E133 12-01, SPT-2 / R44A-20: 6A8EB0, E1) a STRUCTURE with KindOf ENCLOSURE: its RING shape's inner radius
	/// (MinorRadius; the importer's RA3RingInnerRadius); 0: none (domeAt, GGC_RA3_SP_DOME_RING_OLD)
	Real m_ra3RingInnerRadius = 0.0f;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3EncloseUpdate : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3EncloseUpdate, "RA3EncloseUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3EncloseUpdate, RA3EncloseUpdateModuleData )

public:
	RA3EncloseUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	/// whether a dome keeps this damage off the victim (Object::attemptDamage): then it is not done
	static Bool blocks(const Object *victim, const DamageInfo *damage);
	/// (R11.1 (2)) whether the object is inside a dome that takes it (Red Alert 3's IN_NANOHIVE)
	static Bool encloses(const Object *obj);
	/// OpenCNC (rules 4, E114 11-30, SPT-2 / R43A-3) the dome a place is in: of the domes up, the nearest whose radius takes it in
	/// in 2D (the radius blocks() uses); none: null. STAND-IN: the original's is its pathfinding cell's flag 0x20000 and its
	/// registry 52's dome sorted by the point (690500 / 7C3880), their writers E0
	/// (rules 4, E133 12-01, SPT-2 / R44A-20: r44_result_A-cont 6-(a); 6A8EB0 -> 687C50 E1 + E2; GGC_RA3_SP_DOME_RING_OLD) the
	/// original's flag: the place's 20-unit cell's centre within a dome's RING inner radius (m_ra3RingInnerRadius); =1: by the
	/// radius (E114's STAND-IN)
	static const Object *domeAt(const Coord3D &p);

	virtual UpdateSleepTime update() override;
	virtual void onDelete() override;
};

//-------------------------------------------------------------------------------------------------
class RA3MonitorSpecialPowerTimerUpdateModuleData : public UpdateModuleData
{
public:
	const SpecialPowerTemplate *m_specialPower = nullptr;
	ModelConditionFlags m_readyCondition;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3MonitorSpecialPowerTimerUpdate : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3MonitorSpecialPowerTimerUpdate, "RA3MonitorSpecialPowerTimerUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3MonitorSpecialPowerTimerUpdate, RA3MonitorSpecialPowerTimerUpdateModuleData )

public:
	RA3MonitorSpecialPowerTimerUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual DisabledMaskType getDisabledTypesToProcess() const override { return DISABLEDMASK_ALL; }
	virtual UpdateSleepTime update() override;

private:
	Bool m_ready;
};
