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
// RA3CrushDie.h -- 1:1 module for CrushDie.xsd (independent of ZH CrushDie)
// ---------------------------------------------------------------------------

#pragma once

#include "Common/AudioEventRTS.h"
#include "Common/INI.h"
#include "GameLogic/Module/CrushDie.h"
#include "GameLogic/Module/RA3DieModule.h"

class Thing;

//-------------------------------------------------------------------------------------------------
class RA3CrushDieModuleData : public RA3DieModuleData
{
public:
	AudioEventRTS m_crushSounds[CRUSH_COUNT];
	Int m_crushSoundPercent[CRUSH_COUNT];

	RA3CrushDieModuleData()
	{
		for (int i = 0; i < CRUSH_COUNT; ++i)
			m_crushSoundPercent[i] = 100;
	}

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3CrushDie : public RA3DieModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3CrushDie, "RA3CrushDie")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3CrushDie, RA3CrushDieModuleData)

public:
	RA3CrushDie(Thing *thing, const ModuleData *moduleData);
	// virtual destructor prototype provided by memory pool declaration

	virtual void onDie(const DamageInfo *damageInfo) override;
};
