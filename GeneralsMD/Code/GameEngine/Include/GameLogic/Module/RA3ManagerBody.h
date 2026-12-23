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

// FILE: RA3ManagerBody.h /////////////////////////////////////////////////////////////////////////
// Standalone Red Alert 3 / Uprising ManagerBody module (ManagerBody.xsd, bridge shell 0x72F980 / 0x72FBC0).
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#include "GameLogic/Module/RA3ImmortalBody.h"

//-------------------------------------------------------------------------------------------------
class RA3ManagerBodyModuleData : public RA3ImmortalBodyModuleData
{
public:
	RA3ManagerBodyModuleData() = default;

	static void buildFieldParse(MultiIniFieldParse &p)
	{
		RA3ImmortalBodyModuleData::buildFieldParse(p);
	}
};

//-------------------------------------------------------------------------------------------------
class RA3ManagerBody : public RA3ImmortalBody
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3ManagerBody, "RA3ManagerBody" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3ManagerBody, RA3ManagerBodyModuleData )

public:
	RA3ManagerBody( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual Real getHealth() const override;
	virtual Real getMaxHealth() const override;
};
