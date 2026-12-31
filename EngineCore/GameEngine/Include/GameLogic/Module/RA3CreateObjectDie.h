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
// RA3CreateObjectDie.h -- 1:1 module for CreateObjectDie.xsd
// ---------------------------------------------------------------------------

#pragma once

#include "Common/INI.h"
#include "GameLogic/Module/RA3DieModule.h"

class Thing;
class RA3ObjectCreationList;

//-------------------------------------------------------------------------------------------------
class RA3CreateObjectDieModuleData : public RA3DieModuleData
{
public:
	const RA3ObjectCreationList *m_ocl = nullptr;
	Bool m_transferPreviousHealth = FALSE;
	Bool m_transferSelection = FALSE;

	RA3CreateObjectDieModuleData() {}
	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3CreateObjectDie : public RA3DieModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3CreateObjectDie, "RA3CreateObjectDie")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3CreateObjectDie, RA3CreateObjectDieModuleData)

public:
	RA3CreateObjectDie(Thing *thing, const ModuleData *moduleData);
	// virtual destructor prototype provided by memory pool declaration

	virtual void onDie(const DamageInfo *damageInfo) override;
};
