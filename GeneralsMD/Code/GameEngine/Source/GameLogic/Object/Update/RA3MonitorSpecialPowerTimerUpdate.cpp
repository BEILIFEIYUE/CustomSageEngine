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
#include "Common/SageGame.h"
#include "GameLogic/RA3Pathfinder.h"

#include "GameLogic/Module/RA3MonitorSpecialPowerTimerUpdate.h"
#include "Common/GlobalData.h"	// (rules 4, E101 11-30, the garrison aura package)
#include "Common/LogicSwitch.h"
#include "Common/RA3GlobalSettings1C.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/RA3AttachUpdate.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Xfer.h"
#include "GameLogic/Damage.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/SageAttributeModifierPool.h"
#include "GameLogic/Module/RA3SpecialPowerModule.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3SpecialPowerTemplate.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/TerrainLogic.h"
#include <algorithm>
#include <cmath>
#include <map>
#include "GameLogic/RA3Orders.h"	// (S2) commands to units go through here
#include "GameLogic/RA3Object/RA3ObjectExtension.h"

// ================================================================================================
// RA3MonitorSpecialPowerTimerUpdate
// ================================================================================================

//-------------------------------------------------------------------------------------------------
void RA3MonitorSpecialPowerTimerUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "SpecialPowerTemplate", RA3SpecialPowerStore::parseRA3SpecialPowerTemplateINI, nullptr, offsetof(RA3MonitorSpecialPowerTimerUpdateModuleData, m_specialPower) },
		{ "ReadyCondition", ModelConditionFlags::parseFromINI, nullptr, offsetof(RA3MonitorSpecialPowerTimerUpdateModuleData, m_readyCondition) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3MonitorSpecialPowerTimerUpdate::RA3MonitorSpecialPowerTimerUpdate( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData ),
	m_ready(FALSE)
{
	if (!RA3ObjectExtension::looksWhenMade())		// (6F3BA0, E2: no frame)
		setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
}

//-------------------------------------------------------------------------------------------------
RA3MonitorSpecialPowerTimerUpdate::~RA3MonitorSpecialPowerTimerUpdate()
{
}

//-------------------------------------------------------------------------------------------------
/// CSE_RA3_READY_CONDITION_OLD=1, and Command & Conquer 3's games: every third frame, when it is ready to be used and its object is built
static Bool ownSteps()
{
	const char *old = CSE_LOGIC_ENV( "CSE_RA3_READY_CONDITION_OLD" );
	return TheGlobalData->m_ra3Only && !Sage::tiberiumGame() && RA3Pathfinder::ra3Rules4Game() && !( old != nullptr && old[0] == '1' );
}

/// (70EBF0) every frame: ReadyCondition is on its object while the power is charged, whole, whether it may be used or not
UpdateSleepTime RA3MonitorSpecialPowerTimerUpdate::update()
{
	if (ownSteps())
	{
		const RA3MonitorSpecialPowerTimerUpdateModuleData *own = getRA3MonitorSpecialPowerTimerUpdateModuleData();
		const RA3SpecialPowerModule *power = own->m_specialPower != nullptr ? RA3ObjectExtension::specialPowerModule(getObject(), own->m_specialPower) : nullptr;
		if (power == nullptr)
			return UPDATE_SLEEP_NONE;
		m_ready = power->getPercentReady() == 1.0f;
		if (m_ready)
			getObject()->setModelConditionFlags(own->m_readyCondition);
		else
			getObject()->clearModelConditionFlags(own->m_readyCondition);
		return UPDATE_SLEEP_NONE;
	}
	const RA3MonitorSpecialPowerTimerUpdateModuleData *d = getRA3MonitorSpecialPowerTimerUpdateModuleData();
	Object *obj = getObject();
	if (obj->isEffectivelyDead() || !d->m_specialPower)
		return UPDATE_SLEEP_FOREVER;
	const RA3SpecialPowerModule *sp = RA3ObjectExtension::specialPowerModule(obj, d->m_specialPower);
	const Bool ready = sp && sp->isReady() && !obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION);
	if (ready != m_ready)
	{
		m_ready = ready;
		if (ready)
			obj->setModelConditionFlags(d->m_readyCondition);
		else
			obj->clearModelConditionFlags(d->m_readyCondition);
	}
	return UPDATE_SLEEP(3);
}

//-------------------------------------------------------------------------------------------------
void RA3MonitorSpecialPowerTimerUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
//-------------------------------------------------------------------------------------------------
void RA3MonitorSpecialPowerTimerUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	xfer->xferBool( &m_ready );
}

//-------------------------------------------------------------------------------------------------
void RA3MonitorSpecialPowerTimerUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
