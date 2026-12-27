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
// RA3HealCrateCollide.h -- 1:1 Red Alert 3 module for HealCrateCollide.xsd
// (completely decoupled from Zero Hour HealCrateCollide).
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/RA3CrateCollide.h"
#include "GameLogic/WeaponEffect.h"

class Thing;

//-------------------------------------------------------------------------------------------------
class RA3HealCrateCollideModuleData : public RA3CrateCollideModuleData
{
public:
	Real m_range = 0.0f; ///< == 0: heal collider only; > 0: heal units in Range matching m_filter
	WeaponObjectFilter m_filter;

	RA3HealCrateCollideModuleData() {}
	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3HealCrateCollide : public RA3CrateCollide
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3HealCrateCollide, "RA3HealCrateCollide")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3HealCrateCollide, RA3HealCrateCollideModuleData)

public:
	RA3HealCrateCollide(Thing *thing, const ModuleData *moduleData);
	// virtual destructor prototype provided by memory pool declaration

protected:
	virtual Bool executeCrateBehavior(Object *other) override;

private:
	Bool executeCrateBehaviorOld(Object *other);
};
