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
// RA3ObjectCreationUpgrade.h -- 1:1 Red Alert 3 module for
// ObjectCreationUpgrade.xsd (completely decoupled from Zero Hour
// ObjectCreationUpgrade).
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/RA3UpgradeModule.h"

class Thing;
class RA3ObjectCreationList;

//-------------------------------------------------------------------------------------------------
class RA3ObjectCreationUpgradeModuleData : public RA3UpgradeModuleData
{
public:
	const RA3ObjectCreationList *m_ocl = nullptr;
	UnsignedInt m_delay = 0;
	AsciiString m_removeUpgrade;
	AsciiString m_grantUpgrade;
	AsciiString m_thingToSpawn;
	Coord3D m_offset;
	Real m_angle = 0.0f;
	Bool m_destroyWhenSold = FALSE;
	UnsignedInt m_fadeInTime = 0;
	Bool m_useBuildingProduction = FALSE;

	RA3ObjectCreationUpgradeModuleData()
	{
		m_offset.zero();
	}

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3ObjectCreationUpgrade : public RA3UpgradeModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3ObjectCreationUpgrade, "RA3ObjectCreationUpgrade")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3ObjectCreationUpgrade, RA3ObjectCreationUpgradeModuleData)

public:
	RA3ObjectCreationUpgrade(Thing *thing, const ModuleData *moduleData);
	// virtual destructor prototype defined by MemoryPoolObject

	virtual void onDelete() override;

protected:
	virtual void upgradeImplementation() override;
	virtual Bool isSubObjectsUpgrade() override { return FALSE; }
};
