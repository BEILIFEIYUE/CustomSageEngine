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

#include "PreRTS.h"

#include "GameLogic/Module/RA3ActivatePowerOnCreate.h"
#include "Common/Energy.h"
#include "Common/GameAudio.h"
#include "Common/GlobalData.h"
#include "Common/INI.h"
#include "Common/LogicSwitch.h"
#include "Common/SageGame.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/RandomValue.h"
#include "Common/Team.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/SageAttributeModifierPool.h"
#include "GameLogic/Module/RA3LiftObjectUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Module/ToppleUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/Module/RA3SpecialPowerModule.h"
#include "GameLogic/RA3SpecialPowerTemplate.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3Orders.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/TerrainLogic.h"
#include <algorithm>
#include <cmath>
#include "WWMath/DetMath.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"

// =================================================================================================
// 15. RA3ActivatePowerOnCreate (ActivateSpecialPowerOnCreate, RAU 0x007200D0)
// =================================================================================================
static void parsePowers(INI *ini, void * /*instance*/, void *store, const void * /*userData*/)
{
	std::vector<const RA3SpecialPowerTemplate *> *powers = static_cast<std::vector<const RA3SpecialPowerTemplate *> *>(store);
	for (const char *token = ini->getNextTokenOrNull(); token != nullptr; token = ini->getNextTokenOrNull())
		if (const RA3SpecialPowerTemplate *power = TheRA3SpecialPowerStore != nullptr ? TheRA3SpecialPowerStore->findSpecialPowerTemplate(token) : nullptr)
			powers->push_back(power);
}

void RA3ActivatePowerOnCreateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "SpecialPowerTemplate", parsePowers, nullptr, offsetof(RA3ActivatePowerOnCreateModuleData, m_specialPowerTemplates) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

RA3ActivatePowerOnCreate::RA3ActivatePowerOnCreate(Thing *thing, const ModuleData *moduleData)
	: UpdateModule(thing, moduleData)
{
	setWakeFrame(getObject(), ownStepsOn() ? UPDATE_SLEEP_NONE : UPDATE_SLEEP_FOREVER);
}

RA3ActivatePowerOnCreate::~RA3ActivatePowerOnCreate() {}

Bool RA3ActivatePowerOnCreate::ownStepsOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_CREATE_POWER_OLD");
	return !(old != nullptr && old[0] == '1') && RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame();
}

/// 734920: not while it is under construction; then each of its powers, once (71F910 -> 7176C0, not asking whether it is ready): at what it
/// attacks, if anything. What it attacks a place with is not looked at here: one that has just been made does not
UpdateSleepTime RA3ActivatePowerOnCreate::update()
{
	Object *obj = getObject();
	if (!ownStepsOn())
		return UPDATE_SLEEP_FOREVER;
	if (obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))
		return UPDATE_SLEEP_NONE;
	for (const RA3SpecialPowerTemplate *power : getRA3ActivatePowerOnCreateModuleData()->m_specialPowerTemplates)
	{
		RA3SpecialPowerModule *module = RA3ObjectExtension::specialPowerModule(obj, power);
		if (module == nullptr)
			continue;
		Object *victim = !obj->isEffectivelyDead() && obj->getAI() != nullptr ? obj->getAI()->getCurrentVictim() : nullptr;
		if (victim != nullptr)
			module->doSpecialPowerAtObject(victim, 0);
		else
			module->doSpecialPower(0);
	}
	return UPDATE_SLEEP_FOREVER;
}

void RA3ActivatePowerOnCreate::onBuildComplete()
{
	if (ownStepsOn() || !m_needToRunOnBuildComplete)
		return;
	m_needToRunOnBuildComplete = FALSE;
	const std::vector<const RA3SpecialPowerTemplate *> &powers = getRA3ActivatePowerOnCreateModuleData()->m_specialPowerTemplates;
	if (!powers.empty())
		if (RA3SpecialPowerModule *module = RA3ObjectExtension::specialPowerModule(getObject(), powers.back()))
			module->doSpecialPower(0);
}

void RA3ActivatePowerOnCreate::crc(Xfer *xfer) { UpdateModule::crc(xfer); }

/// 2: an UpdateModule's; 1: a CreateModule's
void RA3ActivatePowerOnCreate::xfer(Xfer *xfer)
{
	const XferVersion currentVersion = 2;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	if (version >= 2)
		UpdateModule::xfer(xfer);
	else
	{
		XferVersion createVersion = 1;
		xfer->xferVersion(&createVersion, 1);
		BehaviorModule::xfer(xfer);
	}
	xfer->xferBool(&m_needToRunOnBuildComplete);
}

void RA3ActivatePowerOnCreate::loadPostProcess() { UpdateModule::loadPostProcess(); }
