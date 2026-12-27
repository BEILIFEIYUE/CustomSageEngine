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

#include "GameLogic/Module/CollideModule.h"

//-------------------------------------------------------------------------------------------------
// RA3EnableDynamicsCollide -- 1:1 module for EnableDynamicsCollide.xsd (77E4C0; made by 7E1F20)
//-------------------------------------------------------------------------------------------------
class RA3EnableDynamicsCollideModuleData : public CollideModuleData
{
public:
	Real m_weight = 0.1f;

	static void buildFieldParse(MultiIniFieldParse &p);
};

class RA3EnableDynamicsCollide : public CollideModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3EnableDynamicsCollide, "RA3EnableDynamicsCollide")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3EnableDynamicsCollide, RA3EnableDynamicsCollideModuleData)

public:
	RA3EnableDynamicsCollide(Thing *thing, const ModuleData *moduleData);

	virtual void onCollide(Object *other, const Coord3D *loc, const Coord3D *normal) override;
	void knockOff(Object *other);								///< (77E4C0)

private:
	UnsignedInt m_lastImpactFrame = 0;
};
