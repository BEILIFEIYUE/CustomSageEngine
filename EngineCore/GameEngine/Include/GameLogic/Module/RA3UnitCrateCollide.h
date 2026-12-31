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
// RA3UnitCrateCollide.h -- 1:1 Red Alert 3 module for UnitCrateCollide.xsd
// (completely decoupled from Zero Hour UnitCrateCollide).
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/RA3CrateCollide.h"

class Thing;

//-------------------------------------------------------------------------------------------------
class RA3UnitCrateCollideModuleData : public RA3CrateCollideModuleData
{
public:
	UnsignedInt m_unitCount = 0;
	AsciiString m_unitType;

	RA3UnitCrateCollideModuleData() {}

	static void buildFieldParse(MultiIniFieldParse &p)
	{
		RA3CrateCollideModuleData::buildFieldParse(p);
		static const FieldParse dataFieldParse[] =
		{
			{ "UnitCount", INI::parseUnsignedInt, nullptr, offsetof(RA3UnitCrateCollideModuleData, m_unitCount) },
			{ "UnitName", INI::parseAsciiString, nullptr, offsetof(RA3UnitCrateCollideModuleData, m_unitType) },
			{ nullptr, nullptr, nullptr, 0 }
		};
		p.add(dataFieldParse);
	}
};

//-------------------------------------------------------------------------------------------------
class RA3UnitCrateCollide : public RA3CrateCollide
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3UnitCrateCollide, "RA3UnitCrateCollide")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3UnitCrateCollide, RA3UnitCrateCollideModuleData)

public:
	RA3UnitCrateCollide(Thing *thing, const ModuleData *moduleData);
	// virtual destructor prototype provided by memory pool declaration

	virtual Bool executeCrateBehavior(Object *other) override;

private:
	Bool executeCrateBehaviorOld(Object *other);
};
