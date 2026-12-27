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

#include "Common/AudioAffect.h"
#include "Common/AudioEventRTS.h"
#include "Common/DisabledTypes.h"
#include "Common/GameAudio.h"
#include "GameLogic/Damage.h"
#include "GameLogic/Module/CollideModule.h"
#include "GameLogic/Module/CreateModule.h"
#include "GameLogic/Module/CrateCollide.h"
#include "GameLogic/Module/DamageModule.h"
class Waypoint;
#include "GameLogic/Module/RA3SpecialPowerModule.h"
#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/WeaponEffect.h"

#include <utility>
#include <vector>

class RA3ObjectCreationList;
class Team;


// =================================================================================================
// 4. RA3AddToLureSpecialPower (AddObjectsToLureUpdateSpecialPower, RAU 0x007FA760)
// =================================================================================================
class RA3AddToLureSpecialPowerModuleData : public RA3SpecialPowerModuleData
{
public:
	Int m_lureLinkId = 0;
	Real m_radius = 100.0f;
	WeaponObjectFilter m_filter;
	const RA3ObjectCreationList *m_ocl = nullptr;

	static void buildFieldParse(MultiIniFieldParse &p);
};

class RA3AddToLureSpecialPower : public RA3SpecialPowerModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3AddToLureSpecialPower, "RA3AddToLureSpecialPower")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3AddToLureSpecialPower, RA3AddToLureSpecialPowerModuleData)

public:
	RA3AddToLureSpecialPower(Thing *thing, const ModuleData *moduleData);

	/// (7F4630)
	void giveUp();

	virtual void doSpecialPower(UnsignedInt commandOptions) override;
	virtual void doSpecialPowerAtObject(Object *obj, UnsignedInt commandOptions) override;
	virtual void doSpecialPowerAtLocation(const Coord3D *loc, Real angle, UnsignedInt commandOptions) override;

private:
	void executeAt(const Coord3D &center, Object *explicitTarget);
	void take(Object *obj);
};

