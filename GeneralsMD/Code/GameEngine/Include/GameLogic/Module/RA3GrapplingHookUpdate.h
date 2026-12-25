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
// RA3GrapplingHookUpdate.h -- OpenCNC (Red Alert 3, R5.10): Red Alert 3's GrapplingHookUpdate (the Apocalypse tank's
// harpoon). Its harpoon's GrapplingHook effect (GrapplingHookNugget) hooks the vehicle it hits, while the tank has one of
// RequiredStatus (its harpoon toggle's GENERIC_TOGGLE_STATE): the vehicle is held and pulled to it at PullRate a second;
// once there it fires SingleFireWeapon at it (the crush) and ContinuousFireWeapon every ContinuousFireWeaponDelay (the
// grinder) until it is dead. It lets go when the tank dies or no longer has the status. One at a time.
//
//   Behavior = RA3GrapplingHookUpdate ModuleTag_RA3GrapplingHook
//     PullRate = 40
//     SingleFireWeapon = RA3_SovietHarpoonCrushWeapon
//     ContinuousFireWeapon = RA3_SovietHarpoonGrindWeapon
//     ContinuousFireWeaponDelay = 250
//     RequiredStatus = GENERIC_TOGGLE_STATE
//   End
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/WeaponEffect.h"

#include <vector>

class WeaponTemplate;

//-------------------------------------------------------------------------------------------------
class RA3GrapplingHookUpdateModuleData : public UpdateModuleData
{
public:
	Real m_pullRate = 40.0f;                    ///< a second
	const WeaponTemplate *m_singleFire = nullptr;
	const WeaponTemplate *m_continuousFire = nullptr;
	UnsignedInt m_continuousDelay = 15;         ///< frames
	std::vector<AsciiString> m_requiredStatus;  ///< Red Alert 3's (RA3WeaponStatuses)
	WeaponObjectFilter m_keepAliveFilter;       ///< KeepAliveObjectFilter (0x76F7F0)
	Real m_minBounceDelay = 0.0f;               ///< MinBounceDelay, seconds (0-CRC visual bounce)
	Real m_maxBounceDelay = 0.0f;               ///< MaxBounceDelay, seconds (0-CRC visual bounce)
	Real m_bouncePercentage = 0.0f;             ///< BouncePercentage, fraction (0-CRC visual bounce)

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3GrapplingHookUpdate : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3GrapplingHookUpdate, "RA3GrapplingHookUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3GrapplingHookUpdate, RA3GrapplingHookUpdateModuleData )

public:
	RA3GrapplingHookUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	/// the object's grappling hook, if it has one
	static RA3GrapplingHookUpdate *of(const Object *obj);

	/// hooks it (the GrapplingHook effect), if it may
	void hook(Object *victim);
	ObjectID getHooked() const { return m_victim; }

	virtual UpdateSleepTime update() override;
	virtual void onDelete() override;
	virtual DisabledMaskType getDisabledTypesToProcess() const override;

private:
	Bool allowed() const;
	void release(Object *victim);

	ObjectID m_victim;
	Bool m_arrived;             ///< pulled in: the crush fired / front-hull contact active
	UnsignedInt m_nextGrind;
	UnsignedInt m_nextVisualBounce = 0; ///< 0-CRC client visual bounce timer (not in crc/xfer)
};
