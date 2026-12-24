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

#include "GameLogic/Module/RA3SpecialPowerModule.h"
#include "GameLogic/Module/UpdateModule.h"

class SageFXList;
class RA3SpecialPowerTemplate;

//-------------------------------------------------------------------------------------------------
// RA3ReconstituteStateSpecialAbility -- 1:1 module for ReconstituteStateSpecialAbility.xsd (IDA 0x007E19A0 / 0x0076B110)
//-------------------------------------------------------------------------------------------------
class RA3ReconstituteStateSpecialAbilityModuleData : public UpdateModuleData
{
public:
	const RA3SpecialPowerTemplate *m_specialPowerTemplate = nullptr;
	AsciiString m_updateModuleId;
	UnsignedInt m_stepsBack = 300;
	const SageFXList *m_leaveFX = nullptr;
	const SageFXList *m_returnFX = nullptr;
	AsciiString m_modifier;
	UnsignedInt m_abilityOptions[2] = { 0, 0 };

	static void buildFieldParse(MultiIniFieldParse &p);
};

class RA3ReconstituteStateSpecialAbility : public UpdateModule,
                                           public RA3SpecialPowerUpdateInterface
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3ReconstituteStateSpecialAbility, "RA3ReconstituteStateSpecialAbility" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3ReconstituteStateSpecialAbility, RA3ReconstituteStateSpecialAbilityModuleData )

public:
	RA3ReconstituteStateSpecialAbility( Thing *thing, const ModuleData *moduleData );

	virtual Bool initiateIntentToDoSpecialPower( const RA3SpecialPowerTemplate *specialPowerTemplate, const Object *targetObj,
		const Coord3D *targetPos, const Waypoint *way, UnsignedInt commandOptions ) override;
	virtual Bool isSpecialAbility() const override { return TRUE; }
	virtual Bool isSpecialPower() const override { return TRUE; }
	virtual Bool isActive() const override { return FALSE; }
	virtual Bool isPowerCurrentlyInUse() const override { return FALSE; }
	Bool ra3IsForPower( const RA3SpecialPowerTemplate *sp ) const { return sp != nullptr && getRA3ReconstituteStateSpecialAbilityModuleData()->m_specialPowerTemplate == sp; }

	virtual UpdateSleepTime update() override { return UPDATE_SLEEP_FOREVER; }
};
