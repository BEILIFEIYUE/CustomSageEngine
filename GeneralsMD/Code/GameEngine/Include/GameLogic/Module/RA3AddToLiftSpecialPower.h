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
// 1. RA3AddToLiftSpecialPower (AddObjectsToLiftUpdateSpecialPower, RAU 0x007D9010)
// =================================================================================================
class RA3AddToLiftSpecialPowerModuleData : public RA3SpecialPowerModuleData
{
public:
	Int m_liftLinkId = 0;
	Int m_storeLinkId = 0;
	Real m_radius = 100.0f;
	WeaponObjectFilter m_filter;
	const RA3ObjectCreationList *m_ocl = nullptr;

	static void buildFieldParse(MultiIniFieldParse &p);
};

class RA3AddToLiftSpecialPower : public RA3SpecialPowerModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3AddToLiftSpecialPower, "RA3AddToLiftSpecialPower")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3AddToLiftSpecialPower, RA3AddToLiftSpecialPowerModuleData)

public:
	RA3AddToLiftSpecialPower(Thing *thing, const ModuleData *moduleData);

	virtual void doSpecialPower(UnsignedInt commandOptions) override;
	virtual void doSpecialPowerAtObject(Object *obj, UnsignedInt commandOptions) override;
	virtual void doSpecialPowerAtLocation(const Coord3D *loc, Real angle, UnsignedInt commandOptions) override;

	/// CSE_RAU_YURIKO_STORE_OLD not 1: she stores as RA3StoreObjectsSpecialPower does
	static Bool ownSteps();
	/// (7F8880) not thrown after all: they fall, and it is ready again
	void giveUp();

	Int getStoreLinkId() const { return getRA3AddToLiftSpecialPowerModuleData()->m_storeLinkId; }
	/// what it lifted and has not been thrown yet, in order (0x7ABCE0: +0x60); taken: the list is empty after
	void takeStored(std::vector<ObjectID> &out) { out.swap(m_stored); m_stored.clear(); }

private:
	std::vector<ObjectID> m_stored;
	void executeAt(const Coord3D &center);
	void take(Object *obj);
};

