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
// RA3ScatterUpdate.h -- Red Alert 3's WeaponScatterEffectUpdate with its LaserScatterUpdate (R5.4): the node
// a Prism shot leaves where it hits (its WeaponOCLNugget) fires again, Delay later, at up to Amount other
// enemies near it (within the weapon's range, nearest first, those the filter takes; not the one the shot
// hit) and lights a beam to each (its LaserDraw: RA3LaserDraw) for LaserLifetime; then it goes.
//
//   Behavior = RA3ScatterUpdate ModuleTag_RA3Scatter
//     Weapon = RA3_AlliedAntiVehicleVehicleTech3CannonNode   ; without one it only lives LaserLifetime
//     Amount = 5
//     Delay = 0                 ; ms after it is made
//     Filter = ALL -AIRCRAFT    ; WeaponObjectFilter (GameLogic/WeaponEffect.h)
//     LaserLifetime = 500       ; ms: the beams, then the node is destroyed
//   End
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/WeaponEffect.h"

class WeaponTemplate;

//-------------------------------------------------------------------------------------------------
class RA3ScatterUpdateModuleData : public UpdateModuleData
{
public:
	AsciiString m_weaponName;
	Int m_amount;
	UnsignedInt m_delay;           ///< logic frames
	UnsignedInt m_laserLifetime;   ///< logic frames
	WeaponObjectFilter m_filter;

	RA3ScatterUpdateModuleData() : m_amount(0), m_delay(0), m_laserLifetime(LOGICFRAMES_PER_SECOND) {}

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3ScatterUpdate : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3ScatterUpdate, "RA3ScatterUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3ScatterUpdate, RA3ScatterUpdateModuleData )

public:
	RA3ScatterUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	/// what the shot that made this node hit: not fired at again
	void setExcluded(ObjectID id) { m_excluded = id; }

	virtual UpdateSleepTime update() override;

private:
	void scatter();

	ObjectID m_excluded;
	UnsignedInt m_endFrame;      ///< 0 until it has scattered
};
