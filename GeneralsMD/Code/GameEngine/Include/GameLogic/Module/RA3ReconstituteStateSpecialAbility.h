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

#include "GameLogic/Module/RA3SpecialAbilityUpdate.h"

class SageFXList;
class RA3SpecialPowerTemplate;

//-------------------------------------------------------------------------------------------------
// RA3ReconstituteStateSpecialAbility -- 1:1 module for ReconstituteStateSpecialAbility.xsd (IDA 0x007E19A0 / 0x0076B110)
//-------------------------------------------------------------------------------------------------
class RA3ReconstituteStateSpecialAbilityModuleData : public RA3SpecialAbilityUpdateModuleData
{
public:
	AsciiString m_updateModuleId;
	UnsignedInt m_stepsBack = 300;
	const SageFXList *m_leaveFX = nullptr;
	const SageFXList *m_returnFX = nullptr;
	AsciiString m_modifier;

	static void buildFieldParse(MultiIniFieldParse &p);
};

class RA3ReconstituteStateSpecialAbility : public RA3SpecialAbilityUpdate
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3ReconstituteStateSpecialAbility, "RA3ReconstituteStateSpecialAbility" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3ReconstituteStateSpecialAbility, RA3ReconstituteStateSpecialAbilityModuleData )

public:
	RA3ReconstituteStateSpecialAbility( Thing *thing, const ModuleData *moduleData );

	virtual Bool initiateIntentToDoSpecialPower( const RA3SpecialPowerTemplate *specialPowerTemplate, const Object *targetObj,
		const Coord3D *targetPos, const Waypoint *way, UnsignedInt commandOptions ) override;
	virtual Bool isActive() const override { return ownMachine() && RA3SpecialAbilityUpdate::isActive(); }
	virtual void trigger() override;
	UnsignedInt stepsBack() const { return getRA3ReconstituteStateSpecialAbilityModuleData()->m_stepsBack; }
	virtual UpdateSleepTime update() override { return ownMachine() ? RA3SpecialAbilityUpdate::update() : UPDATE_SLEEP_FOREVER; }

protected:
	virtual Bool ownMachine() const override { return kindsOn(); }
	virtual Bool countsAsAbility() const override { return ownMachine(); }

private:
	Bool goBackOld( const RA3SpecialPowerTemplate *power );
};
