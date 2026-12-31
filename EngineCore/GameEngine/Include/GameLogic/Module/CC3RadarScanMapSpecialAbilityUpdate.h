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

// CC3RadarScanMapSpecialAbilityUpdate.h -- Command & Conquer 3's RadarScanMapSpecialAbilityUpdate (1.9: 631303, 619840, 631414):
// the Scrin's Tiberium vibration scan. As Red Alert 3's, and what it has found is TIBERIUM_VIBRATING, which who has scanned
// sees through the fog (5DF0FE: RA3ObjectExtension::seenThroughFog)

#pragma once

#include "GameLogic/Module/RA3RadarScanMapSpecialAbilityUpdate.h"
#include "GameLogic/RA3ObjectStatuses.h"

//-------------------------------------------------------------------------------------------------
class CC3RadarScanMapSpecialAbilityUpdate : public RA3RadarScanMapSpecialAbilityUpdate
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3RadarScanMapSpecialAbilityUpdate, "CC3RadarScanMapSpecialAbilityUpdate" )
	MAKE_CC3_MODULE_MACRO( CC3RadarScanMapSpecialAbilityUpdate )

public:
	CC3RadarScanMapSpecialAbilityUpdate( Thing *thing, const ModuleData *moduleData ) : RA3RadarScanMapSpecialAbilityUpdate( thing, moduleData ) { }
	// virtual destructor prototype provided by memory pool declaration

protected:
	virtual void mark( Object *obj, Bool on ) override { RA3WeaponStatuses::set( obj, "TIBERIUM_VIBRATING", on ); }
};
inline CC3RadarScanMapSpecialAbilityUpdate::~CC3RadarScanMapSpecialAbilityUpdate() { }
