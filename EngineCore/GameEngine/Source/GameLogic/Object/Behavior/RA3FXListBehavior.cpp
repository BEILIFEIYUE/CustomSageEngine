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
#include "GameLogic/Module/RA3WeaponStatuses.h"

#include "Common/GlobalData.h"
#include "Common/INI.h"
#include "Common/LogicSwitch.h"
#include "Common/SageGame.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Xfer.h"
#include "GameClient/RA3FXList/SageFXList.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"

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
			{
				ev.direction = INI::scanInt(dirTok);
				if (const char *forceTok = INI::getNextTokenOrNull())
					ev.forceObject = INI::scanBool(forceTok);
			}
		}
	}
	list.push_back(ev);
}

/// (6E2AA0 E1) an event's effect is played on the object when the data forces it, or when it is oriented and there is an object it came
/// from; else at the object's place, turned as it is. CSE_RA3_FXEVENT_PLACE_OLD=1: on the object whenever oriented, as before
void playEvent(const RA3FXListBehaviorModuleData::Event &ev, const Object *obj, const Object *from)
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_FXEVENT_PLACE_OLD");
	const Bool original = TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !(old != nullptr && old[0] == '1');
	if (original ? ev.forceObject || (ev.orientToObject && from != nullptr) : ev.orientToObject)
		SageFXList::doFXObj(ev.fx, obj, from);
	else
		SageFXList::doFXPos(ev.fx, obj->getPosition(), original ? obj->getTransformMatrix() : nullptr);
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
		// (74BAF0 E1) every death event in the data's order. (Its Direction: in no Red Alert 3 data, not looked at)
		if (ev.index == RA3FXListBehaviorModuleData::EVENT_ON_DEATH && ev.fx != nullptr)
			playEvent(ev, obj, damageDealer);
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
/// (6E2B50, 6E2B10, E1) worse off than before: the first event for the state it is in now. CSE_RA3_STATE_FX_OLD=1: nothing to see
void RA3FXListBehavior::onBodyDamageStateChange( const DamageInfo *, BodyDamageType oldState, BodyDamageType newState )
{
	if (newState <= oldState || !RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_STATE_FX_OLD")))
		return;
	const Int index = RA3FXListBehaviorModuleData::EVENT_ON_TRANSITION_TO_DAMAGED + (newState - BODY_DAMAGED);
	for (const RA3FXListBehaviorModuleData::Event &ev : getRA3FXListBehaviorModuleData()->m_events)
	{
		if (ev.index != index)
			continue;
		if (ev.fx != nullptr)
			playEvent(ev, getObject(), nullptr);
		return;
	}
}

//-------------------------------------------------------------------------------------------------
Int RA3FXListBehavior::playCreateFX( const Object *obj )
{
	static const Bool s_old = getenv("CSE_RA3_CREATE_FX_OLD") != nullptr && getenv("CSE_RA3_CREATE_FX_OLD")[0] == '1';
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
			// (6E2BA0 E1) the module's first one for the birth, as any other without an object it came from
			if (ev.index != RA3FXListBehaviorModuleData::EVENT_ON_CREATE || ev.fx == nullptr)
				continue;
			playEvent(ev, obj, nullptr);
			played = 2;
			break;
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

//-------------------------------------------------------------------------------------------------
/// the first of an object's events of that kind is played where it is; whether it has one
Bool RA3FXListBehavior::playFirst( const Object *obj, Int index )
{
	static const NameKeyType key = NAMEKEY("RA3FXListBehavior");
	BehaviorModule **m = obj != nullptr ? obj->getBehaviorModules() : nullptr;
	while (m != nullptr && *m != nullptr && (*m)->getModuleNameKey() != key)
		++m;
	if (m == nullptr || *m == nullptr)
		return FALSE;
	for (const RA3FXListBehaviorModuleData::Event &ev : static_cast<const RA3FXListBehavior *>(*m)->getRA3FXListBehaviorModuleData()->m_events)
		if (ev.index == index)
		{
			if (ev.fx != nullptr)
				playEvent( ev, obj, nullptr );
			return TRUE;
		}
	return FALSE;
}

void RA3FXListBehavior::playImpactFX( const Object *shot )
{
	playFirst( shot, RA3FXListBehaviorModuleData::EVENT_ON_TERRAIN_COLLISION );
}

void RA3FXListBehavior::playSeaFX( const Object *obj, Bool under )
{
	static const Bool s_old = getenv("CSE_RA3_SEA_FX_OLD") != nullptr && getenv("CSE_RA3_SEA_FX_OLD")[0] == '1';
	static const Int s_submerged = RA3WeaponStatuses::statusIndex( "SUBMERGED" ), s_surfaced = RA3WeaponStatuses::statusIndex( "SURFACED" );
	const Int status = under ? s_submerged : s_surfaced;
	if (!s_old && Sage::isRedAlert3Family() && status >= 0 && !RA3WeaponStatuses::isOn( obj, status ))
		playFirst( obj, under ? RA3FXListBehaviorModuleData::EVENT_ON_SUBMERGING : RA3FXListBehaviorModuleData::EVENT_ON_SURFACING );
}

void RA3FXListBehavior::playShieldFX( const Object *shot )
{
	if (!playFirst( shot, RA3FXListBehaviorModuleData::EVENT_ON_SHIELD_SPHERE_COLLISION ) &&
			!playFirst( shot, RA3FXListBehaviorModuleData::EVENT_ON_DAMAGED ))
		playFirst( shot, RA3FXListBehaviorModuleData::EVENT_ON_DEATH );
}
