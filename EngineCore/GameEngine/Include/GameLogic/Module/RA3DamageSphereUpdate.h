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

#include "Common/AsciiString.h"
#include "Common/ModelState.h"
#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/WeaponEffect.h"

#include <vector>

class WeaponTemplate;

//-------------------------------------------------------------------------------------------------
// RA3DamageSphereUpdate -- 1:1 module for DamageSphereUpdate.xsd (Uprising 0x007819E0)
//-------------------------------------------------------------------------------------------------
class RA3DamageSphereUpdateModuleData : public UpdateModuleData
{
public:
	Real m_radius = 10.0f;
	Real m_maxRadius = 100.0f;
	UnsignedInt m_sphereUnpackTime = 0;
	UnsignedInt m_sphereDuration = 0;
	UnsignedInt m_sphereScanInterval = 15;
	Real m_sphereExpansionPerSec = 0.0f;
	ModelConditionFlags m_sphereUnpackConditions;
	ModelConditionFlags m_sphereActiveConditions;
	std::vector<AsciiString> m_sphereUnpackStatus;
	std::vector<AsciiString> m_sphereActiveStatus;
	const WeaponTemplate *m_sweepWeapon = nullptr;
	WeaponObjectFilter m_filter;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3DamageSphereUpdate : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3DamageSphereUpdate, "RA3DamageSphereUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3DamageSphereUpdate, RA3DamageSphereUpdateModuleData )

public:
	RA3DamageSphereUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual void onObjectCreated() override;
	virtual UpdateSleepTime update() override;

private:
	Bool m_active = FALSE;
	Bool m_sphereUnpacked = FALSE;
	UnsignedInt m_startFrame = 0;
	UnsignedInt m_endFrame = 0;
	UnsignedInt m_lastFireFrame = ~0u;
	Real m_done = 0.0f;
};
