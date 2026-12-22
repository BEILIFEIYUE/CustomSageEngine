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
// RA3AttributeCrateCollide.h -- Red Alert 3's AttributeCrateCollide (1:1 per
// XML <AttributeCrateCollide>, matching retail 0x0079FCC0).
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/RA3CrateCollide.h"

//-------------------------------------------------------------------------------------------------
class RA3AttributeCrateCollideModuleData : public RA3CrateCollideModuleData
{
public:
	AsciiString m_attributeModifier;
	Bool m_applyToSelf = FALSE;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3AttributeCrateCollide : public RA3CrateCollide
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3AttributeCrateCollide, "RA3AttributeCrateCollide")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3AttributeCrateCollide, RA3AttributeCrateCollideModuleData)

public:
	RA3AttributeCrateCollide(Thing *thing, const ModuleData *moduleData);

protected:
	virtual Bool executeCrateBehavior(Object *other) override;
};
