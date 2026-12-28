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

// ---------------------------------------------------------------------------
// RA3GatherSlavesUpdate.cpp -- Red Alert 3 1.12 GatherSlavesUpdate (0x7E1CE0 ctor,
// 0x798830 update; CC3 1.9 0x67186F ctor, 0x6342EC update).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "Common/Player.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameLogic/Module/RA3CompositeStructureInfoModule.h"
#include "GameLogic/Module/RA3GatherSlavesUpdate.h"
#include "GameLogic/Module/RA3SlavedUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"

//-------------------------------------------------------------------------------------------------
void RA3GatherSlavesUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "SlaveTemplate", INI::parseAsciiString, nullptr, offsetof(RA3GatherSlavesUpdateModuleData, m_slaveTemplate) },
		{ "Radius", INI::parseReal, nullptr, offsetof(RA3GatherSlavesUpdateModuleData, m_radius) },
		{ "Amount", INI::parseUnsignedInt, nullptr, offsetof(RA3GatherSlavesUpdateModuleData, m_amount) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3GatherSlavesUpdate::RA3GatherSlavesUpdate(Thing *thing, const ModuleData *moduleData)
	: UpdateModule(thing, moduleData)
{
	setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
}

//-------------------------------------------------------------------------------------------------
RA3GatherSlavesUpdate::~RA3GatherSlavesUpdate()
{
}

//-------------------------------------------------------------------------------------------------
/// 0x798830 (RA3 E2) / 0x6342EC (CC3 E2): scans alive, same-player objects matching SlaveTemplate
/// within Radius (FROM_CENTER_2D, sorted nearest-first), enslaving up to Amount unslaved objects
/// and registering matching ones with CompositeStructureInfoModule, then sleeps forever.
UpdateSleepTime RA3GatherSlavesUpdate::update()
{
	Object *me = getObject();
	const RA3GatherSlavesUpdateModuleData *d = getRA3GatherSlavesUpdateModuleData();
	if (me == nullptr || d->m_amount == 0 || d->m_radius <= 0.0f || d->m_slaveTemplate.isEmpty() || TheThingFactory == nullptr)
		return UPDATE_SLEEP_FOREVER;

	const ThingTemplate *slaveTmpl = TheThingFactory->findTemplate(d->m_slaveTemplate);
	const Player *owner = me->getControllingPlayer();
	if (slaveTmpl == nullptr || owner == nullptr || ThePartitionManager == nullptr)
		return UPDATE_SLEEP_FOREVER;

	RA3CompositeStructureInfoModule *comp = RA3CompositeStructureInfoModule::of(me);

	PartitionFilterSamePlayer filterPlayer(owner);
	PartitionFilterAlive filterAlive;
	PartitionFilter *filters[] = { &filterPlayer, &filterAlive, nullptr };

	SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(
		me->getPosition(), d->m_radius, FROM_CENTER_2D, filters, ITER_SORTED_NEAR_TO_FAR);
	MemoryPoolObjectHolder hold(iter);

	UnsignedInt gathered = 0;
	for (Object *cand = iter ? iter->first() : nullptr; cand != nullptr; cand = iter->next())
	{
		if (cand == me || cand->getTemplate() == nullptr || !cand->getTemplate()->isEquivalentTo(slaveTmpl))
			continue;
		RA3SlavedUpdate *slaved = RA3SlavedUpdate::of(cand);
		if (slaved == nullptr || slaved->getSlaverID() != INVALID_ID)
			continue;

		slaved->onEnslave(me);
		if (comp != nullptr && comp->matchesTemplate(cand->getTemplate()))
			comp->addChild(cand->getID());

		if (++gathered >= d->m_amount)
			break;
	}

	return UPDATE_SLEEP_FOREVER;
}

//-------------------------------------------------------------------------------------------------
void RA3GatherSlavesUpdate::crc(Xfer *xfer)
{
	UpdateModule::crc(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3GatherSlavesUpdate::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	UpdateModule::xfer(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3GatherSlavesUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
