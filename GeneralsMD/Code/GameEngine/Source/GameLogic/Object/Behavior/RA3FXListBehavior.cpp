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

// RA3FXListBehavior.cpp -- Red Alert 3's FXListBehavior (1:1 module).

#include "PreRTS.h"

#include "GameLogic/Module/RA3FXListBehavior.h"

#include "Common/GlobalData.h"
#include "Common/INI.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Xfer.h"
#include "GameClient/RA3FXList/SageFXList.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"

#include <cstdlib>

namespace
{
// Event = <Index> <FXName> <OrientYesNo> [<MinThreshold> <MaxThreshold> <Direction>]
void parseEvent(INI *ini, void *, void *store, const void *)
{
	std::vector<RA3FXListBehaviorModuleData::Event> &list =
		*static_cast<std::vector<RA3FXListBehaviorModuleData::Event> *>(store);
	RA3FXListBehaviorModuleData::Event ev;
	ev.index = INI::scanInt(ini->getNextToken());
	const char *fxName = ini->getNextToken();
	if (TheSageFXListStore != nullptr && fxName != nullptr)
		ev.fx = TheSageFXListStore->findFXList(fxName);
	ev.orientToObject = INI::scanBool(ini->getNextToken());
	if (const char *minTok = INI::getNextTokenOrNull())
	{
		ev.minThreshold = INI::scanReal(minTok);
		if (const char *maxTok = INI::getNextTokenOrNull())
		{
			ev.maxThreshold = INI::scanReal(maxTok);
			if (const char *dirTok = INI::getNextTokenOrNull())
				ev.direction = INI::scanInt(dirTok);
		}
	}
	list.push_back(ev);
}
} // namespace

//-------------------------------------------------------------------------------------------------
void RA3FXListBehaviorModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	RA3DieModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "Event", parseEvent, nullptr, offsetof(RA3FXListBehaviorModuleData, m_events) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3FXListBehavior::RA3FXListBehavior( Thing *thing, const ModuleData *moduleData )
	: RA3DieModule( thing, moduleData )
{
}

//-------------------------------------------------------------------------------------------------
RA3FXListBehavior::~RA3FXListBehavior()
{
}

//-------------------------------------------------------------------------------------------------
void RA3FXListBehavior::onDie( const DamageInfo *damageInfo )
{
	const RA3FXListBehaviorModuleData *d = getRA3FXListBehaviorModuleData();
	if (d->m_hasDieMux && !isDieApplicable(damageInfo))
		return;
	Object *obj = getObject();
	Object *damageDealer = damageInfo ? TheGameLogic->findObjectByID(damageInfo->in.m_sourceID) : nullptr;
	for (const RA3FXListBehaviorModuleData::Event &ev : d->m_events)
	{
		if (ev.index != RA3FXListBehaviorModuleData::EVENT_ON_DEATH || ev.fx == nullptr)
			continue;
		if (ev.orientToObject)
			SageFXList::doFXObj(ev.fx, obj, damageDealer);
		else
			SageFXList::doFXPos(ev.fx, obj->getPosition());
	}
}

//-------------------------------------------------------------------------------------------------
void RA3FXListBehavior::onDamage( DamageInfo *damageInfo )
{
	if (damageInfo == nullptr || damageInfo->out.m_actualDamageDealt <= 0.0f)
		return;
	const RA3FXListBehaviorModuleData *d = getRA3FXListBehaviorModuleData();
	Object *obj = getObject();
	const Real dealt = damageInfo->out.m_actualDamageDealt;
	Object *damageDealer = TheGameLogic->findObjectByID(damageInfo->in.m_sourceID);
	for (const RA3FXListBehaviorModuleData::Event &ev : d->m_events)
	{
		if (ev.index != RA3FXListBehaviorModuleData::EVENT_ON_DAMAGED || ev.fx == nullptr)
			continue;
		if (dealt < ev.minThreshold)
			continue;
		if (ev.maxThreshold > 0.0f && dealt > ev.maxThreshold)
			continue;
		if (ev.orientToObject)
			SageFXList::doFXObj(ev.fx, obj, damageDealer);
		else
			SageFXList::doFXPos(ev.fx, obj->getPosition());
	}
}

//-------------------------------------------------------------------------------------------------
Int RA3FXListBehavior::playCreateFX( const Object *obj )
{
	static const Bool s_old = getenv("GGC_RA3_CREATE_FX_OLD") != nullptr && getenv("GGC_RA3_CREATE_FX_OLD")[0] == '1';
	if (s_old || obj == nullptr || !TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return 1;
	static const NameKeyType key = NAMEKEY("RA3FXListBehavior");
	Int played = 1;
	for (BehaviorModule **m = obj->getBehaviorModules(); m && *m; ++m)
	{
		if ((*m)->getModuleNameKey() != key)
			continue;
		const RA3FXListBehavior *fxb = static_cast<const RA3FXListBehavior *>(*m);
		const RA3FXListBehaviorModuleData *d = fxb->getRA3FXListBehaviorModuleData();
		for (const RA3FXListBehaviorModuleData::Event &ev : d->m_events)
		{
			if (ev.index != RA3FXListBehaviorModuleData::EVENT_ON_CREATE || ev.fx == nullptr)
				continue;
			if (ev.orientToObject)
				SageFXList::doFXObj(ev.fx, obj);
			else
				SageFXList::doFXPos(ev.fx, obj->getPosition());
			played = 2;
		}
	}
	return played;
}

//-------------------------------------------------------------------------------------------------
void RA3FXListBehavior::playEventFX( const Object *obj, Int index )
{
	static const NameKeyType keys[] = { NAMEKEY("RA3FXListBehavior"), NAMEKEY("CC3FXListBehavior") };
	for (BehaviorModule **m = obj ? obj->getBehaviorModules() : nullptr; m && *m; ++m)
	{
		if ((*m)->getModuleNameKey() != keys[0] && (*m)->getModuleNameKey() != keys[1])
			continue;
		for (const RA3FXListBehaviorModuleData::Event &ev : static_cast<const RA3FXListBehavior *>(*m)->getRA3FXListBehaviorModuleData()->m_events)
		{
			if (ev.index != index || ev.fx == nullptr)
				continue;
			if (ev.orientToObject)
				SageFXList::doFXObj(ev.fx, obj);
			else
				SageFXList::doFXPos(ev.fx, obj->getPosition());
		}
	}
}

//-------------------------------------------------------------------------------------------------
void RA3FXListBehavior::crc( Xfer *xfer )
{
	RA3DieModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3FXListBehavior::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	RA3DieModule::xfer( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3FXListBehavior::loadPostProcess()
{
	RA3DieModule::loadPostProcess();
}
