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
// RA3KeepObjectDie.h -- Red Alert 3 1.12 KeepObjectDie (0x6E9D60 ctor,
// 0x7523E0 onDie; CC3 1.9 0x5D39CE ctor, 0x609D71 onDie).
// ---------------------------------------------------------------------------

#pragma once

#include "Common/INI.h"
#include "GameLogic/Module/RA3DieModule.h"

class DamageInfo;
class Object;
class Thing;

//-------------------------------------------------------------------------------------------------
class RA3KeepObjectDieModuleData : public RA3DieModuleData
{
public:
	Real m_collapsingTimeSeconds = 0.0f;
	Bool m_stayOnRadar = FALSE;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3KeepObjectDie : public RA3DieModule
{
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3KeepObjectDie, RA3KeepObjectDieModuleData)
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3KeepObjectDie, "RA3KeepObjectDie")

public:
	RA3KeepObjectDie(Thing *thing, const ModuleData *moduleData);
	// virtual destructor prototype provided by memory pool declaration

	virtual void onDie(const DamageInfo *damageInfo) override;

	/// True when an applicable KeepObjectDie on obj requests StayOnRadar.
	static Bool keepsOnRadar(const Object *obj, const DamageInfo *damageInfo);
};
