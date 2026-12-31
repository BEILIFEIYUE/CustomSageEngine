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
// RA3BeamTargetBehavior.h -- Red Alert 3 1.12 BeamTargetModule (0x7A6CB0,
// 0x760F20) / SAGE 2.0 base module for BeamTargetModule.xsd.
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/BehaviorModule.h"

#include <vector>

//-------------------------------------------------------------------------------------------------
class RA3BeamTargetBehaviorModuleData : public BehaviorModuleData
{
public:
	RA3BeamTargetBehaviorModuleData() = default;
	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3BeamTargetBehavior : public BehaviorModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3BeamTargetBehavior, "RA3BeamTargetBehavior")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3BeamTargetBehavior, RA3BeamTargetBehaviorModuleData)

public:
	RA3BeamTargetBehavior(Thing *thing, const ModuleData *moduleData);

	static RA3BeamTargetBehavior *of(const Object *obj);

	Coord3D getBeamTargetPosition() const;
	void addBeamCaster(ObjectID casterID);
	void removeBeamCaster(ObjectID casterID);
	const std::vector<ObjectID> &getBeamCasters() const { return m_beamCasters; }

protected:
	std::vector<ObjectID> m_beamCasters;
	ObjectID m_targetObjectID = INVALID_ID;
	ObjectID m_reflectorObjectID = INVALID_ID;
	Bool m_usingTargetObject = FALSE;
	ObjectID m_primaryCasterID = INVALID_ID;
};
