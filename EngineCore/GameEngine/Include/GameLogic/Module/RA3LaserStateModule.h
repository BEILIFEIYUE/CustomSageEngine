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
#include "GameLogic/Module/UpdateModule.h"

#include <vector>

//-------------------------------------------------------------------------------------------------
// RA3LaserStateModule -- 1:1 module for LaserStateModule.xsd (retail 0x00761D30)
// Base class for RA3SweepingLaserStateModule and RA3ConvergingLaserStateModule.
//-------------------------------------------------------------------------------------------------
class RA3LaserStateModuleData : public UpdateModuleData
{
public:
	Int m_laserId = 0;
	AsciiString m_originBoneName;
	Coord3D m_endOffset = { 0.0f, 0.0f, 0.0f };
	Bool m_hasEndOffset = FALSE;
	std::vector<AsciiString> m_requiredStatus;
	std::vector<AsciiString> m_forbiddenStatus;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3LaserStateModule : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3LaserStateModule, "RA3LaserStateModule" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3LaserStateModule, RA3LaserStateModuleData )

public:
	RA3LaserStateModule( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	static void activateLaser(Object *shooter, Int laserId, const Coord3D &target, UnsignedInt lifetime, Bool onlyIfInactive = FALSE);

	/// (6E35E0) it has a laser of that number, whatever its statuses
	static Bool has(const Object *obj, Int laserId);

	virtual Bool isLaserStateFamily() const { return TRUE; }
	virtual void onActivateLaser(const Coord3D &target, UnsignedInt lifetime, Bool onlyIfInactive);
	virtual UpdateSleepTime update() override;

	Int getLaserId() const { return getRA3LaserStateModuleData()->m_laserId; }
	Bool statusesFit() const;

protected:
	Bool m_active = FALSE;
	Coord3D m_origin;
	Coord3D m_targetPos;
	UnsignedInt m_startFrame = 0;
	UnsignedInt m_endFrame = 0;
};
