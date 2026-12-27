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

//-------------------------------------------------------------------------------------------------
// RA3ReplaceSelfSpecialAbility -- 1:1 module for ReplaceSelfSpecialAbility.xsd
//-------------------------------------------------------------------------------------------------
class RA3ReplaceSelfSpecialAbilityModuleData : public RA3SpecialAbilityUpdateModuleData
{
public:
	static void buildFieldParse(MultiIniFieldParse &p);
};

class RA3ReplaceSelfSpecialAbility : public RA3SpecialAbilityUpdate
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3ReplaceSelfSpecialAbility, "RA3ReplaceSelfSpecialAbility" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3ReplaceSelfSpecialAbility, RA3ReplaceSelfSpecialAbilityModuleData )

public:
	RA3ReplaceSelfSpecialAbility( Thing *thing, const ModuleData *moduleData );

	virtual void trigger() override;

protected:
	virtual Bool step() override;
	virtual void end( Bool over, Bool aborted ) override;

	void noRoom();
	Bool replaceStep();
};
