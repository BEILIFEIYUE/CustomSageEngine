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
// RA3MagneticEffectUpdate.h -- OpenCNC (Red Alert 3, R5.10): Red Alert 3's MagneticEffectUpdate (the Assault destroyer's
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

//-------------------------------------------------------------------------------------------------
class RA3MagneticEffectUpdateModuleData : public UpdateModuleData
{
public:
	Real m_radius = 250.0f;
	std::vector<AsciiString> m_requiredStatus;
	WeaponObjectFilter m_filter;
	AsciiString m_victimStatus;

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

private:
	void release(Bool all);

	std::vector<ObjectID> m_drawn;      ///< the ones it has drawn (VictimStatus on them)
};
