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
// RA3RestrictSpecialPowerBehavior.h -- Red Alert 3 1.12
// AreaRestrictSpecialPowerBehavior (0x704B60) & RestrictSpecialPowerBehavior
// (0x704F60) + global SpecialPowerRestriction registry (0x7204C0 / 0x8479E0).
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/BehaviorModule.h"

#include <vector>

class RA3SpecialPowerTemplate;

//-------------------------------------------------------------------------------------------------
class RA3SpecialPowerRestrictionInterface
{
public:
	virtual ~RA3SpecialPowerRestrictionInterface() {}
	virtual Bool isSpecialPowerLocationRestricted(const RA3SpecialPowerTemplate *sp, const Coord3D &at) const = 0;

	static Bool anyRestrictsLocation(const RA3SpecialPowerTemplate *sp, const Coord3D &at);

protected:
	static void registerRestriction(RA3SpecialPowerRestrictionInterface *r);
	static void unregisterRestriction(RA3SpecialPowerRestrictionInterface *r);
};

//-------------------------------------------------------------------------------------------------
class RA3AreaRestrictSpecialPowerBehaviorModuleData : public BehaviorModuleData
{
public:
	Int m_restrictionType = 0;
	AsciiString m_areaName;

	RA3AreaRestrictSpecialPowerBehaviorModuleData() = default;
	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3AreaRestrictSpecialPowerBehavior : public BehaviorModule,
                                            public RA3SpecialPowerRestrictionInterface
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3AreaRestrictSpecialPowerBehavior, "RA3AreaRestrictSpecialPowerBehavior")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3AreaRestrictSpecialPowerBehavior, RA3AreaRestrictSpecialPowerBehaviorModuleData)

public:
	RA3AreaRestrictSpecialPowerBehavior(Thing *thing, const ModuleData *moduleData);

	virtual void onDelete() override;
	virtual Bool isSpecialPowerLocationRestricted(const RA3SpecialPowerTemplate *sp, const Coord3D &at) const override;
};

//-------------------------------------------------------------------------------------------------
class RA3RestrictSpecialPowerBehaviorModuleData : public BehaviorModuleData
{
public:
	Int m_restrictionType = 0;
	AsciiString m_dependentObjectName;
	std::vector<Real> m_dependentObjectRadii;
	Bool m_considerSpecialPowerRadius = FALSE;

	RA3RestrictSpecialPowerBehaviorModuleData() = default;
	static void buildFieldParse(MultiIniFieldParse &p);
	static void parseRealAppend(INI *ini, void *instance, void *store, const void *userData);
};

//-------------------------------------------------------------------------------------------------
class RA3RestrictSpecialPowerBehavior : public BehaviorModule,
                                        public RA3SpecialPowerRestrictionInterface
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3RestrictSpecialPowerBehavior, "RA3RestrictSpecialPowerBehavior")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3RestrictSpecialPowerBehavior, RA3RestrictSpecialPowerBehaviorModuleData)

public:
	RA3RestrictSpecialPowerBehavior(Thing *thing, const ModuleData *moduleData);

	virtual void onDelete() override;
	virtual Bool isSpecialPowerLocationRestricted(const RA3SpecialPowerTemplate *sp, const Coord3D &at) const override;

	Real currentRestrictedRadius() const;
};
