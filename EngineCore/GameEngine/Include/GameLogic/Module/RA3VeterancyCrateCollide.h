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
// RA3VeterancyCrateCollide.h -- 1:1 Red Alert 3 module for
// VeterancyCrateCollide.xsd (completely decoupled from Zero Hour
// VeterancyCrateCollide).
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/RA3CrateCollide.h"

class Thing;

//-------------------------------------------------------------------------------------------------
class RA3VeterancyCrateCollideModuleData : public RA3CrateCollideModuleData
{
public:
	UnsignedInt m_rangeOfEffect = 0;
	Bool m_addsOwnerVeterancy = FALSE;
	Bool m_isPilot = FALSE;
	Int m_affectsUpToLevel = 9;

	RA3VeterancyCrateCollideModuleData() {}

	static void buildFieldParse(MultiIniFieldParse &p)
	{
		RA3CrateCollideModuleData::buildFieldParse(p);
		static const FieldParse dataFieldParse[] =
		{
			{ "EffectRange", INI::parseUnsignedInt, nullptr, offsetof(RA3VeterancyCrateCollideModuleData, m_rangeOfEffect) },
			{ "AddsOwnerVeterancy", INI::parseBool, nullptr, offsetof(RA3VeterancyCrateCollideModuleData, m_addsOwnerVeterancy) },
			{ "IsPilot", INI::parseBool, nullptr, offsetof(RA3VeterancyCrateCollideModuleData, m_isPilot) },
			{ "AffectsUpToLevel", INI::parseInt, nullptr, offsetof(RA3VeterancyCrateCollideModuleData, m_affectsUpToLevel) },
			{ nullptr, nullptr, nullptr, 0 }
		};
		p.add(dataFieldParse);
	}
};

//-------------------------------------------------------------------------------------------------
class RA3VeterancyCrateCollide : public RA3CrateCollide
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3VeterancyCrateCollide, "RA3VeterancyCrateCollide")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3VeterancyCrateCollide, RA3VeterancyCrateCollideModuleData)

public:
	RA3VeterancyCrateCollide(Thing *thing, const ModuleData *moduleData);
	// virtual destructor prototype provided by memory pool declaration

protected:
	virtual Bool isValidToExecute(const Object *other) const override;
	virtual Bool executeCrateBehavior(Object *other) override;
	Int getLevelsToGain() const;

private:
	void raise(Object *obj) const;		///< (75C200)
	Int getLevelsToGainOld() const;
	Bool isValidToExecuteOld(const Object *other) const;
	Bool executeCrateBehaviorOld(Object *other);
};
