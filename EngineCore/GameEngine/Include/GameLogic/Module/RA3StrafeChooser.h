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

#pragma once

#include "GameLogic/Damage.h"
#include "GameLogic/Module/BehaviorModule.h"
#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/WeaponEffect.h"

#include <vector>

class WeaponTemplate;
class ThingTemplate;

//-------------------------------------------------------------------------------------------------
/// CustomSageEngine (rules 4, E212 12-08, 9-5 STRAFE_CHOOSER: R48B-4 fsq48; 471D40's offsets E2) StrafeAreaTargetChooser's data: Radius
/// (+8), MaxAttacksPerTarget (+12, -1: none), OverflowOptions bit 0 CHOOSE_RANDOM_POSITION (+16), ObjectFilter (+20)
class RA3StrafeChooserModuleData : public BehaviorModuleData
{
public:
	Real m_radius = 0.0f;
	Int m_maxAttacks = -1;
	Bool m_overflowRandom = FALSE;
	WeaponObjectFilter m_filter;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
/// CustomSageEngine (rules 4, E212 12-08, 9-5 STRAFE_CHOOSER) Red Alert 3's StrafeAreaTargetChooser (vtable C30280): asked by a plane at its
/// Preattack frame (RA3StrafeAreaUpdate::ra3SeedChoice); no update
class RA3StrafeChooser : public BehaviorModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3StrafeChooser, "RA3StrafeChooser" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3StrafeChooser, RA3StrafeChooserModuleData )

public:
	RA3StrafeChooser( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	/// the object's, if it has one
	static RA3StrafeChooser *of(const Object *obj);
	/// 77D440: a target for `plane` (TRUE: `at` its place now, `victim` it; or a random point, `victim` none); FALSE: none (`at`
	/// unchanged)
	Bool pick(const Object *plane, Coord3D &at, Object *&victim);

private:
	void build();          ///< 764350: the list, once
	ObjectID take();       ///< 6E5670: the next one handed out (none: INVALID_ID)
	struct Entry { ObjectID id; UnsignedByte count; };
	std::vector<Entry> m_table;    ///< +20..+28: {id, count} (the count a byte)
	Bool m_built;                  ///< +36
};

