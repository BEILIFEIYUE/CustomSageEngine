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
//
// OpenCNC (rules 4, E212 12-08, the 12-07 order's 9-5 SCATTER_PICK: R48B-5 sct48, 7BCD70 / 741450 / 78A7C0, E1; GGC_RA3_SCATTER_PICK_OLD)
// under rules 4 as the original's WeaponScatterEffectUpdate: its main target (the shot's victim) gone: nothing; put on it; a
// structure: nothing; within the weapon's reach of it (SPHERE) first the enemies, then the neutrals, in the query's order, up to
// Amount, none it was told were fired at there already; the rest at random ground points about it (RA3Scatter3D: in a sphere).
// A node made while this one fires takes its picks as its own "fired at" table.
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/WeaponEffect.h"

#include <vector>	// OpenCNC (rules 4, E212 12-08, 9-5 SCATTER_PICK)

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
	Bool m_ra3Scatter3D = FALSE;   ///< OpenCNC (rules 4, E212 12-08) RA3Scatter3D: RandomScatter3D (+132), the random points in a sphere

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

	/// OpenCNC (rules 4, E212 12-08, 9-5) a Red Alert 3 game of rules 4 and GGC_RA3_SCATTER_PICK_OLD not 1
	static Bool ra3PickOn();

private:
	void scatter();
	/// OpenCNC (rules 4, E212 12-08, 9-5 SCATTER_PICK) 7BCD70's way
	void ra3Scatter();
	struct RA3Pick { ObjectID id; Coord3D pos; };
	/// (E212) one pass of 7BCD70 (rel: ENEMIES / NEUTRAL); the picks it adds
	void ra3Collect(Object *mainTarget, const Coord3D &c, Real r, UnsignedInt amount, Int rel);
	/// (E212) 741450: a random point about c within r, not behind any of `around`
	Coord3D ra3Point(const Coord3D &c, Real r, const std::vector<Object *> &around, Int *tries);

	ObjectID m_excluded;
	UnsignedInt m_endFrame;      ///< 0 until it has scattered
	std::vector<RA3Pick> m_ra3Picks;   ///< (rules 4, E212 12-08) +44: what it fires at, in order (a point: id INVALID_ID)
	std::vector<RA3Pick> m_ra3Taken;   ///< (E212) +60: its maker node's picks (not fired at again at the same place)
	ObjectID m_ra3FiringID = INVALID_ID;   ///< (E212) +76: the one it fires at now
	static RA3ScatterUpdate *s_ra3Firing;  ///< (E212) [CE58A0]: the node firing now
};
