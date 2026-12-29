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
#include "GameLogic/Module/CollideModule.h"
#include "GameLogic/WeaponEffect.h"

//-------------------------------------------------------------------------------------------------
// RA3DamageDynamicsCollide -- 1:1 module for DamageDynamicsCollide.xsd (IDA 0x007E8CB0)
//-------------------------------------------------------------------------------------------------
class RA3DamageDynamicsCollideModuleData : public CollideModuleData
{
public:
	Real m_maxMagnitude = 200.0f;
	Real m_damageAmount = 0.0f;
	Real m_damageRadius = 0.0f;
	DamageType m_damageType = DAMAGE_CRUSH;
	DeathType m_deathType = DEATH_CRUSHED;
	Bool m_killSelfOnImpact = FALSE;
	WeaponObjectFilter m_damageFilter;

	static void buildFieldParse(MultiIniFieldParse &p);
};

class RA3DamageDynamicsCollide : public CollideModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3DamageDynamicsCollide, "RA3DamageDynamicsCollide")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3DamageDynamicsCollide, RA3DamageDynamicsCollideModuleData)

public:
	RA3DamageDynamicsCollide(Thing *thing, const ModuleData *moduleData);

	virtual void onCollide(Object *other, const Coord3D *loc, const Coord3D *normal) override;

private:
	void hitWith(const RA3DamageDynamicsCollideModuleData &nugget, Object *other);
	void hurts(const RA3DamageDynamicsCollideModuleData &nugget, Object *other);

	UnsignedInt m_lastImpactFrame = 0;
};
