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

#include "Common/ModelState.h"
#include "GameLogic/Module/RA3LaserStateModule.h"

class SageFXList;
class WeaponTemplate;

//-------------------------------------------------------------------------------------------------
// RA3ConvergingLaserStateModule -- 1:1 module for ConvergingLaserStateModule.xsd (retail 0x007C40A0)
//-------------------------------------------------------------------------------------------------
class RA3ConvergingLaserStateModuleData : public RA3LaserStateModuleData
{
public:
	Real m_convergingAngle = 0.0f;
	Real m_angleRotation = 0.0f;
	Real m_radius = 10.0f;
	const SageFXList *m_sweepFX = nullptr;
	const SageFXList *m_veteranSweepFX = nullptr;
	UnsignedInt m_sweepFXTimeout = 0;
	const WeaponTemplate *m_sweepWeapon = nullptr;
	ModelConditionFlags m_modelConditions;
	UnsignedInt m_lifetime = LOGICFRAMES_PER_SECOND;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3ConvergingLaserStateModule : public RA3LaserStateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3ConvergingLaserStateModule, "RA3ConvergingLaserStateModule" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3ConvergingLaserStateModule, RA3ConvergingLaserStateModuleData )

public:
	RA3ConvergingLaserStateModule( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration
};
