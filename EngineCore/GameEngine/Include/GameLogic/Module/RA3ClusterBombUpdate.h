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
// RA3ClusterBombUpdate.h -- Red Alert 3 1.12 ClusterBombUpdate (0x798680) /
// SAGE 2.0 base module for ClusterBombUpdate.xsd.
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/UpdateModule.h"

#include <vector>

class SageFXList;
class WeaponTemplate;

//-------------------------------------------------------------------------------------------------
class RA3ClusterBombUpdateModuleData : public UpdateModuleData
{
public:
	const WeaponTemplate *m_weapon = nullptr;
	const WeaponTemplate *m_initialWeapon = nullptr;
	Real m_radius = 0.0f;
	Int m_numBomblets = 0;
	Real m_minDelaySeconds = 0.0f;
	Real m_maxDelaySeconds = 0.0f;
	const SageFXList *m_bombletFX = nullptr;

	RA3ClusterBombUpdateModuleData() = default;
	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3ClusterBombUpdate : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3ClusterBombUpdate, "RA3ClusterBombUpdate")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3ClusterBombUpdate, RA3ClusterBombUpdateModuleData)

public:
	RA3ClusterBombUpdate(Thing *thing, const ModuleData *moduleData);

	virtual void onObjectCreated() override;
	virtual UpdateSleepTime update() override;

protected:
	void initBomblets();
	void fireBomblet();

	std::vector<UnsignedInt> m_bombletFrames;
	Bool m_initialized = FALSE;
	Bool m_initialWeaponFired = FALSE;
};
