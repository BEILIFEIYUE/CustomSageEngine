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

#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/WeaponEffect.h"

class RA3AIUpdateInterface;

//-------------------------------------------------------------------------------------------------
class RA3SetLocomotorSpeedUpdateModuleData : public UpdateModuleData
{
public:
	Int m_type = 0;
	Real m_speedToSet = 0.0f;
	Real m_deltaPerUpdate = 0.0f;
	Real m_otherScaredScanRangeMultiplier = 0.0f;
	Real m_range = 0.0f;
	UnsignedInt m_updatePeriod = 15;
	Real m_visionArc = PI;
	WeaponObjectFilter m_filter;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3SetLocomotorSpeedUpdate : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3SetLocomotorSpeedUpdate, "RA3SetLocomotorSpeedUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3SetLocomotorSpeedUpdate, RA3SetLocomotorSpeedUpdateModuleData )

public:
	RA3SetLocomotorSpeedUpdate( Thing *thing, const ModuleData *moduleData );

	virtual UpdateSleepTime update() override;

private:
	Bool seesDanger() const;
	void showScared( Bool on );
	void slowOrLetGo( RA3AIUpdateInterface *ai, Bool danger );
	UpdateSleepTime ra3OldUpdate();

	Real m_curSpeedCap = -1.0f;		///< (the old update's)
	Bool m_scared = FALSE;			///< (+36)
};
