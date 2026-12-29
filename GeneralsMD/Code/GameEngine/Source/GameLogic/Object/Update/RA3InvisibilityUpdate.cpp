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

// RA3InvisibilityUpdate.cpp -- Red Alert 3 1.12 InvisibilityUpdate (0x6F2850, 0x6F2A90, 0x7114B0)

#include "PreRTS.h"

#include <cmath>

#include "Common/Xfer.h"
#include "GameLogic/Module/RA3InvisibilityUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3Invisibility.h"

//-------------------------------------------------------------------------------------------------
static void parseFilter(INI *ini, void *, void *store, const void *)
{
	static_cast<WeaponObjectFilter *>(store)->parse(ini);
}

//-------------------------------------------------------------------------------------------------
void RA3InvisibilityUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "InvisibilityTemplate", INI::parseAsciiString, nullptr, offsetof(RA3InvisibilityUpdateModuleData, m_invisibilityTemplate) },
		{ "UpdatePeriodSeconds", INI::parseReal, nullptr, offsetof(RA3InvisibilityUpdateModuleData, m_updatePeriodSeconds) },
		{ "InverseRange", INI::parseReal, nullptr, offsetof(RA3InvisibilityUpdateModuleData, m_inverseRange) },
		{ "Filter", parseFilter, nullptr, offsetof(RA3InvisibilityUpdateModuleData, m_filter) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3InvisibilityUpdate::RA3InvisibilityUpdate(Thing *thing, const ModuleData *moduleData, Bool /*skipInitialWake*/)
	: UpdateModule(thing, moduleData)
{
}

//-------------------------------------------------------------------------------------------------
/// 6F2850 (E2): wakes after UpdatePeriod if InvisibilityTemplate is set and InverseRange > 0, else sleeps forever
RA3InvisibilityUpdate::RA3InvisibilityUpdate(Thing *thing, const ModuleData *moduleData)
	: UpdateModule(thing, moduleData)
{
	const RA3InvisibilityUpdateModuleData *d = getRA3InvisibilityUpdateModuleData();
	if (!d->m_invisibilityTemplate.isEmpty() && d->m_inverseRange > 0.0f)
	{
		const Int ticks = (Int)((Real)LOGICFRAMES_PER_SECOND * d->m_updatePeriodSeconds);
		setWakeFrame(getObject(), ticks > 0 ? UPDATE_SLEEP((UnsignedInt)ticks) : UPDATE_SLEEP_NONE);
	}
	else
	{
		setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
	}
}

//-------------------------------------------------------------------------------------------------
RA3InvisibilityUpdate::~RA3InvisibilityUpdate()
{
}

//-------------------------------------------------------------------------------------------------
/// 6F2A90 (E2): every ceil(fps * UpdatePeriod), grants InvisibilityTemplate for that period if any object in InverseRange matches ObjectFilter
UpdateSleepTime RA3InvisibilityUpdate::update()
{
	const RA3InvisibilityUpdateModuleData *d = getRA3InvisibilityUpdateModuleData();
	const Int rawTicks = (Int)ceilf((Real)LOGICFRAMES_PER_SECOND * d->m_updatePeriodSeconds);
	const UnsignedInt period = rawTicks > 1 ? (UnsignedInt)rawTicks : 1u;
	Object *obj = getObject();
	if (obj == nullptr || obj->isEffectivelyDead() || !RA3InvisibilityManager::on())
		return UPDATE_SLEEP(period);

	PartitionFilterAlive alive;
	PartitionFilter *filters[] = { &alive, nullptr };
	SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(obj, d->m_inverseRange, FROM_CENTER_2D, filters);
	MemoryPoolObjectHolder hold(iter);
	for (Object *o = iter->first(); o != nullptr; o = iter->next())
	{
		if (!d->m_filter.isSet() || d->m_filter.matches(o, obj))
		{
			RA3InvisibilityManager::add(obj, RA3InvisibilityManager::find(d->m_invisibilityTemplate), period);
			break;
		}
	}
	return UPDATE_SLEEP(period);
}

//-------------------------------------------------------------------------------------------------
void RA3InvisibilityUpdate::crc(Xfer *xfer)
{
	UpdateModule::crc(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3InvisibilityUpdate::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	UpdateModule::xfer(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3InvisibilityUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
