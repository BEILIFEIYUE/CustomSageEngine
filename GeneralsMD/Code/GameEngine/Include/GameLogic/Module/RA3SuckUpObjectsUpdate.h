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

#include "GameLogic/Damage.h"
#include "GameLogic/Module/BehaviorModule.h"
#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/WeaponEffect.h"

#include <vector>

class WeaponTemplate;
class ThingTemplate;

//-------------------------------------------------------------------------------------------------
class RA3SuckUpObjectsUpdateModuleData : public UpdateModuleData
{
public:
	UnsignedInt m_initialDelay = 0;   ///< frames
	UnsignedInt m_duration = 0;
	Real m_radius = 10.0f;
	Real m_deathHeight = 420.0f;
	Real m_liftVelocity = 1.0f;       ///< (P2) the curve's speed (a sample's arc)
	WeaponObjectFilter m_filter;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3SuckUpObjectsUpdate : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3SuckUpObjectsUpdate, "RA3SuckUpObjectsUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3SuckUpObjectsUpdate, RA3SuckUpObjectsUpdateModuleData )

public:
	RA3SuckUpObjectsUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual UpdateSleepTime update() override;
	virtual void onDelete() override;

private:
	void release();   ///< what it holds falls
	void take(Object *victim);
	UpdateSleepTime liftStep();

	UnsignedInt m_start;
	UnsignedInt m_end;
	std::vector<ObjectID> m_held;
};

