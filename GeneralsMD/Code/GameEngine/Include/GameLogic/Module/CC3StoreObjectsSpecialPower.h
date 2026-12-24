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

// CC3StoreObjectsSpecialPower.h -- Command & Conquer 3: a power that remembers what is at a place, for the next one
// (StoreObjectsSpecialPowerUpdate; 1.9: 631AB1): once triggered, all within Radius of the place that the power's template
// takes (its ObjectFilter, its target statuses and model states), a squad once, nearest first. What it had before is gone.

#pragma once

#include "GameLogic/Module/RA3SpecialAbilityUpdate.h"

#include <vector>

//-------------------------------------------------------------------------------------------------
class CC3StoreObjectsSpecialPowerModuleData : public RA3SpecialAbilityUpdateModuleData
{
public:
	Real m_radius = 0.0f;

	static void buildFieldParse( MultiIniFieldParse &p );
};

//-------------------------------------------------------------------------------------------------
class CC3StoreObjectsSpecialPower : public RA3SpecialAbilityUpdate
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3StoreObjectsSpecialPower, "CC3StoreObjectsSpecialPower" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( CC3StoreObjectsSpecialPower, CC3StoreObjectsSpecialPowerModuleData )

public:
	CC3StoreObjectsSpecialPower( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	/// (5D5D8C) the first of the object's that has something stored (nullptr: none)
	static CC3StoreObjectsSpecialPower *withStored( const Object *obj );
	const std::vector<ObjectID> &stored() const { return m_stored; }
	/// (60A4A1)
	void clearStored() { m_stored.clear(); }

protected:
	virtual void onTriggered( Object *target, const Coord3D &at ) override;

private:
	std::vector<ObjectID> m_stored;	///< (+A8)
};
