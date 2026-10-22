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
//   Behavior = RA3AttributeModifierAuraUpdate ModuleTag_RA3Aura
//     Modifier = AttributeModifier_IronCurtain
//     RefreshDelay = 100
//     Range = 100
//     Filter = ANY +STRUCTURE +VEHICLE
//   End
//
// RA3GatherEjectUpdate (Red Alert 3's GatherEjectUpdate: the Vacuum Imploder's effect): for Lifetime, every ScanTime
// it takes the nearest that Filter takes within EffectDistance while it holds fewer than Slots, and draws them in,
// faster and faster (GatherAcceleration a frame), to HeightOffGround above its middle (held, LIFTED_INTO_AIR), where they
// are crushed (they die); when its time is up it lets the others go (they drop where they are) and is gone.
//
//   Behavior = RA3GatherEjectUpdate ModuleTag_RA3GatherEject
//     Lifetime = 8000
//     Slots = 5
//     ScanTime = 200
//     HeightOffGround = 75
//     EffectDistance = 200
//     GatherAcceleration = 0.01
//     Filter = ANY +INFANTRY +AIRCRAFT +VEHICLE
//   End
//
// RA3EncloseUpdate (Red Alert 3's EncloseBehavior: the Nanoswarm Hive's dome): while it is there, nothing gets through
// the sphere of Radius round it: the damage to what Filter takes, from a source on the other side (inside to out, or
// out to in), is not done (Object::attemptDamage).
//
//   Behavior = RA3EncloseUpdate ModuleTag_RA3Enclose
//     Radius = 300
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
	Real m_gatherAcceleration = 0.01f;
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
	void release();

	struct Held
	{
		ObjectID id = INVALID_ID;
		Real speed = 0;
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
	WeaponObjectFilter m_filter;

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
