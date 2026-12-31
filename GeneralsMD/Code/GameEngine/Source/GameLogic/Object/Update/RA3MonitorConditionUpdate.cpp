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

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameLogic/Module/RA3MonitorConditionUpdate.h"

#include "Common/INI.h"
#include "Common/LogicSwitch.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/SupplyTruckAIUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3OCL/RA3ObjectCreationList.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"

//-------------------------------------------------------------------------------------------------
void RA3MonitorConditionUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "ModelConditionFlags", ModelConditionFlags::parseFromINI, nullptr, offsetof(RA3MonitorConditionUpdateModuleData, m_conditions) },
		{ "PreDelay", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3MonitorConditionUpdateModuleData, m_preDelay) },
		{ "PostDelay", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3MonitorConditionUpdateModuleData, m_postDelay) },
		{ "DumpOre", INI::parseBool, nullptr, offsetof(RA3MonitorConditionUpdateModuleData, m_dumpOre) },
		{ "OCL", RA3ObjectCreationListStore::parseRA3ObjectCreationList, nullptr, offsetof(RA3MonitorConditionUpdateModuleData, m_ocl) },
		{ "LaterObject", RA3MonitorConditionUpdateModuleData::parseNames, nullptr, offsetof(RA3MonitorConditionUpdateModuleData, m_laterObjects) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

/// the rest of the line's names, added to the list
/*static*/ void RA3MonitorConditionUpdateModuleData::parseNames(INI *ini, void * /*instance*/, void *store, const void * /*userData*/)
{
	std::vector<AsciiString> *names = static_cast<std::vector<AsciiString> *>(store);
	for (const char *token = ini->getNextTokenOrNull(); token; token = ini->getNextTokenOrNull())
		names->push_back(AsciiString(token));
}

//-------------------------------------------------------------------------------------------------
RA3MonitorConditionUpdate::RA3MonitorConditionUpdate( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData ),
	m_off(FALSE), m_triggered(FALSE)
{
	// (6F3AC0, E1) no time set: in the frame it is made in. CSE_RA3_FIRST_UPDATE_OLD=1: the next
	if (!RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_FIRST_UPDATE_OLD")))
		setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
}

RA3MonitorConditionUpdate::~RA3MonitorConditionUpdate()
{
}

/*static*/ std::vector<AsciiString> RA3MonitorConditionUpdate::laterObjectsOf( const ThingTemplate *t )
{
	std::vector<AsciiString> out;
	if (!t)
		return out;
	const ModuleInfo &mi = t->getBehaviorModuleInfo();
	for (Int i = 0; i < mi.getCount(); ++i)
		if (const RA3MonitorConditionUpdateModuleData *d = dynamic_cast<const RA3MonitorConditionUpdateModuleData *>(mi.getNthData(i)))
			out.insert(out.end(), d->m_laterObjects.begin(), d->m_laterObjects.end());
	return out;
}

/// (after every module is made, before GameLogic::registerObject asks for the update, which its removal asks again): not rules
/// 4 (or CSE_RA3_DUMP_ORE_OLD=1): no update at all, so that the update heap / arrays are as they were without it
void RA3MonitorConditionUpdate::onObjectCreated()
{
	UpdateModule::onObjectCreated();
	const char *v = CSE_LOGIC_ENV("CSE_RA3_DUMP_ORE_OLD");
	m_off = !RA3Pathfinder::ra3Rules4Game() || (v != nullptr && v[0] == '1');
}

/// (51CC70) all of its conditions on: CARRYING by its load (boxes > 0, as the look shows it), the others on its drawable
Bool RA3MonitorConditionUpdate::conditionsOn()
{
	Object *obj = getObject();
	ModelConditionFlags have;
	if (const Drawable *draw = obj->getDrawable())
		have = draw->getModelConditionFlags();
	AIUpdateInterface *ai = obj->getAIUpdateInterface();
	const SupplyTruckAIInterface *truck = ai ? ai->getSupplyTruckAIInterface() : nullptr;
	have.set(MODELCONDITION_CARRYING, truck != nullptr && truck->getNumberBoxes() > 0 ? 1 : 0);
	return have.testForAll(getRA3MonitorConditionUpdateModuleData()->m_conditions);
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3MonitorConditionUpdate::update()
{
	const RA3MonitorConditionUpdateModuleData *d = getRA3MonitorConditionUpdateModuleData();
	Object *obj = getObject();
	static const Bool s_log = getenv("CSE_RA3_DUMP_ORE_LOG") != nullptr;	// (reads only)
	if (!m_triggered)
	{
		// (757220) not triggered: its conditions all on -> triggered, asleep PreDelay; else the next frame
		if (!conditionsOn())
			return UPDATE_SLEEP_NONE;
		m_triggered = TRUE;
		if (s_log)
			fprintf(stderr, "[ra3dump] f%u %u %s: triggered, asleep %u\n", TheGameLogic->getFrame(), (unsigned)obj->getID(),
			        obj->getTemplate()->getName().str(), (unsigned)d->m_preDelay);
		return d->m_preDelay > 0 ? UPDATE_SLEEP(d->m_preDelay) : UPDATE_SLEEP_NONE;
	}
	// woken triggered: its actions (the conditions not looked at again), then asleep PostDelay
	m_triggered = FALSE;
	if (d->m_dumpOre)
	{
		// (723E30) its OCL at the object; its last load thrown away, its look with it (loseOneBox: CSE_RA3_QUEUE_DOCK_OLD=1's box)
		RA3ObjectCreationList::create(d->m_ocl, obj, nullptr);
		AIUpdateInterface *ai = obj->getAIUpdateInterface();
		if (SupplyTruckAIInterface *truck = ai ? ai->getSupplyTruckAIInterface() : nullptr)
		{
			truck->takeCargoValue();
			while (truck->loseOneBox())
				;
		}
		if (s_log)
			fprintf(stderr, "[ra3dump] f%u %u %s: ore dumped, asleep %u\n", TheGameLogic->getFrame(), (unsigned)obj->getID(),
			        obj->getTemplate()->getName().str(), (unsigned)d->m_postDelay);
	}
	return d->m_postDelay > 0 ? UPDATE_SLEEP(d->m_postDelay) : UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
void RA3MonitorConditionUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
	xfer->xferBool( &m_triggered );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version: whether it is triggered */
//-------------------------------------------------------------------------------------------------
void RA3MonitorConditionUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	xfer->xferBool( &m_triggered );
}

//-------------------------------------------------------------------------------------------------
void RA3MonitorConditionUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
