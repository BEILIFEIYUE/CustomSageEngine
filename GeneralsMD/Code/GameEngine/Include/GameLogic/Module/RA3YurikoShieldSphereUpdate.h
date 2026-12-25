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

#include "GameLogic/Module/RA3ShieldSphereUpdate.h"

class SageFXList;
class WeaponTemplate;

//-------------------------------------------------------------------------------------------------
// RA3YurikoShieldSphereUpdate -- 1:1 module for YurikoShieldSphereUpdate.xsd (RAU 0x007CAC80)
//-------------------------------------------------------------------------------------------------
class RA3YurikoShieldSphereUpdateModuleData : public RA3ShieldSphereUpdateModuleData
{
public:
	const SageFXList *m_majorShieldHitFX = nullptr;
	const SageFXList *m_minorShieldHitFX = nullptr;
	std::vector<AsciiString> m_minorShieldDamageTypes;

	static void buildFieldParse(MultiIniFieldParse &p);
};

class RA3YurikoShieldSphereUpdate : public RA3ShieldSphereUpdate
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3YurikoShieldSphereUpdate, "RA3YurikoShieldSphereUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3YurikoShieldSphereUpdate, RA3YurikoShieldSphereUpdateModuleData )

public:
	RA3YurikoShieldSphereUpdate( Thing *thing, const ModuleData *moduleData );

protected:
	virtual Bool isYurikoReflectShield() const override { return TRUE; }
	virtual void onShieldAbsorbedDamage(Object *source, const DamageInfo &damage) const override;
	virtual Bool onShieldCaughtShot(Object *shot, const Coord3D &hitPos) const override;

private:
	void fireBack(Object *at, const Coord3D &hit, const WeaponTemplate *weapon, const DamageInfo *damage) const;
};
