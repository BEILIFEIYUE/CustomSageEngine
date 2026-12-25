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
// RA3RandomCrateCollide.h -- Red Alert 3's RandomCrateCollide (1:1 per XML
// <RandomCrateCollide>, matching retail 0x007B20C0).
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/RA3CrateCollide.h"

#include <vector>

//-------------------------------------------------------------------------------------------------
class RA3RandomCrateCollideModuleData : public RA3CrateCollideModuleData
{
public:
	Bool m_allowAIPickup = TRUE;
	Real m_attrChance = 0.0f;
	Real m_unitChance = 0.0f;
	Real m_bombChance = 0.0f;
	Real m_healChance = 0.0f;
	Real m_moneyChance = 0.0f;
	Real m_shroudChance = 0.0f;
	Real m_vetChance = 0.0f;
	std::vector<AsciiString> m_randomTemplates; ///< 7 crate template names in order

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3RandomCrateCollide : public RA3CrateCollide
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3RandomCrateCollide, "RA3RandomCrateCollide")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3RandomCrateCollide, RA3RandomCrateCollideModuleData)

public:
	RA3RandomCrateCollide(Thing *thing, const ModuleData *moduleData);

protected:
	virtual Bool isValidToExecute(const Object *other) const override;
	virtual Bool executeCrateBehavior(Object *other) override;

private:
	Int chooseKind() const;		///< (6D5D80) which of m_randomTemplates
	Bool isValidToExecuteOld(const Object *other) const;
	Bool executeCrateBehaviorOld(Object *other);
};
