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

class Team;


// =================================================================================================
// 2. RA3FlingStoredSpecialPower (FlingStoredObjectsSpecialPower, RAU 0x007F3F60)
// =================================================================================================
class RA3FlingStoredSpecialPowerModuleData : public RA3SpecialPowerModuleData
{
public:
	Int m_liftLinkId = 0;
	Int m_storeLinkId = 0;
	Real m_minVelocity = 100.0f;
	Real m_maxVelocity = 300.0f;
	std::vector<std::pair<AsciiString, AsciiString> > m_objectMap;

	static void buildFieldParse(MultiIniFieldParse &p);
	static void parseObjectMap(INI *ini, void *instance, void *store, const void *userData);
};

class RA3FlingStoredSpecialPower : public RA3SpecialPowerModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3FlingStoredSpecialPower, "RA3FlingStoredSpecialPower")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3FlingStoredSpecialPower, RA3FlingStoredSpecialPowerModuleData)

public:
	RA3FlingStoredSpecialPower(Thing *thing, const ModuleData *moduleData);

	/// (7F8880 -> 7F89B0 with no place) the power goes off, and all fall where they are
	void letFall();

	Int getLiftLinkId() const { return getRA3FlingStoredSpecialPowerModuleData()->m_liftLinkId; }
	Int getStoreLinkId() const { return getRA3FlingStoredSpecialPowerModuleData()->m_storeLinkId; }

	virtual void doSpecialPowerAtObject(Object *obj, UnsignedInt commandOptions) override;
	virtual void doSpecialPowerAtLocation(const Coord3D *loc, Real angle, UnsignedInt commandOptions) override;

private:
	class RA3AddToLiftSpecialPower *storePower() const;
	void flingAllTo(const Coord3D &targetPos);
	void dropAll();
};

