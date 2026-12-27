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
#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/WeaponEffect.h"

#include <utility>
#include <vector>

class RA3SpecialPowerTemplate;
class Team;


// =================================================================================================
// RA3ActivatePowerOnCreate -- ActivateSpecialPowerOnCreate (update 734920, E1): what is made uses its powers of itself, once it is built
// =================================================================================================
class RA3ActivatePowerOnCreateModuleData : public UpdateModuleData
{
public:
	std::vector<const RA3SpecialPowerTemplate *> m_specialPowerTemplates;

	static void buildFieldParse(MultiIniFieldParse &p);
};

class RA3ActivatePowerOnCreate : public UpdateModule, public CreateModuleInterface
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3ActivatePowerOnCreate, "RA3ActivatePowerOnCreate")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3ActivatePowerOnCreate, RA3ActivatePowerOnCreateModuleData)

public:
	RA3ActivatePowerOnCreate(Thing *thing, const ModuleData *moduleData);

	static Int getInterfaceMask() { return MODULEINTERFACE_UPDATE | MODULEINTERFACE_CREATE; }
	virtual CreateModuleInterface *getCreate() override { return this; }

	virtual UpdateSleepTime update() override;

	virtual void onCreate() override {}
	virtual void onBuildComplete() override;
	virtual Bool shouldDoOnBuildComplete() const override { return m_needToRunOnBuildComplete; }

private:
	static Bool ownStepsOn();		///< GGC_RA3_CREATE_POWER_OLD=1: the first power alone, as it is finished

	Bool m_needToRunOnBuildComplete = TRUE;		///< (the old way's)
};
