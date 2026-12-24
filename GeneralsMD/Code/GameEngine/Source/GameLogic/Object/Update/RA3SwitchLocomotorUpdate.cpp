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
// RA3SwitchLocomotorUpdate.cpp -- 1:1 module for SwitchLocomotorUpdate.xsd
// (retail SwitchLocomotorUpdate ctor 0x006F7630, update 0x007BC7D0, hash 0x4EDFB24B).
// ---------------------------------------------------------------------------

#include "PreRTS.h"
#include "Common/LogicSwitch.h"

#define DEFINE_LOCOMOTORSET_NAMES

#include "Common/INI.h"
#include "Common/NameKeyGenerator.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/RA3SwitchLocomotorUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"

#include <cstdio>
#include <cstdlib>

//-------------------------------------------------------------------------------------------------
void RA3SwitchLocomotorUpdateModuleData::parseLocomotorSet(INI *ini, void * /*instance*/, void *store, const void * /*userData*/)
{
	const char *tok = ini->getNextToken();
	AsciiString set(strnicmp(tok, "SET_", 4) == 0 ? "" : "SET_");
	set.concat(tok);
	for (Int i = 0; TheLocomotorSetNames[i]; ++i)
	{
		if (set.compareNoCase(TheLocomotorSetNames[i]) == 0)
		{
			*static_cast<Int *>(store) = i;
			return;
		}
	}
	*static_cast<Int *>(store) = -1;
}

//-------------------------------------------------------------------------------------------------
void RA3SwitchLocomotorUpdateModuleData::parseStatusList(INI *ini, void * /*instance*/, void *store, const void * /*userData*/)
{
	std::vector<AsciiString> *list = static_cast<std::vector<AsciiString> *>(store);
	for (const char *tok = ini->getNextTokenOrNull(); tok != nullptr; tok = ini->getNextTokenOrNull())
		list->push_back(AsciiString(tok));
}

//-------------------------------------------------------------------------------------------------
void RA3SwitchLocomotorUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "ModuleId",                       INI::parseAsciiString,                              nullptr, offsetof(RA3SwitchLocomotorUpdateModuleData, m_moduleId) },
		{ "LocomotorSet",                   RA3SwitchLocomotorUpdateModuleData::parseLocomotorSet, nullptr, offsetof(RA3SwitchLocomotorUpdateModuleData, m_locomotorSet) },
		{ "UpdatePeriodFrames",             INI::parseUnsignedInt,                              nullptr, offsetof(RA3SwitchLocomotorUpdateModuleData, m_updatePeriodFrames) },
		{ "RevealShroudToAllPlayersRadius", INI::parseReal,                                     nullptr, offsetof(RA3SwitchLocomotorUpdateModuleData, m_revealShroudRadius) },
		{ "MinimumHealth",                  INI::parseReal,                                     nullptr, offsetof(RA3SwitchLocomotorUpdateModuleData, m_minimumHealth) },
		{ "ObjectStatusWhileActive",        RA3SwitchLocomotorUpdateModuleData::parseStatusList, nullptr, offsetof(RA3SwitchLocomotorUpdateModuleData, m_objectStatusWhileActive) },
		{ "ModelConditionWhileActive",      ModelConditionFlags::parseFromINI,                  nullptr, offsetof(RA3SwitchLocomotorUpdateModuleData, m_modelConditionWhileActive) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3SwitchLocomotorUpdate::RA3SwitchLocomotorUpdate( Thing *thing, const ModuleData *moduleData )
	: UpdateModule( thing, moduleData )
{
	setWakeFrame( getObject(), UPDATE_SLEEP_FOREVER );
}

//-------------------------------------------------------------------------------------------------
RA3SwitchLocomotorUpdate::~RA3SwitchLocomotorUpdate()
{
}

//-------------------------------------------------------------------------------------------------
Bool RA3SwitchLocomotorUpdate::ra3SwitchLocoOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_SWITCHLOCO_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
void RA3SwitchLocomotorUpdate::ra3ListWake( Object *obj, const AsciiString &moduleId, Bool on, Bool stateSetsLocomotor )
{
	if (obj == nullptr || !ra3SwitchLocoOn())
		return;
	static const NameKeyType key = NAMEKEY("RA3SwitchLocomotorUpdate");
	for (BehaviorModule **m = obj->getBehaviorModules(); *m; ++m)
	{
		if ((*m)->getModuleNameKey() != key)
			continue;
		RA3SwitchLocomotorUpdate *sw = static_cast<RA3SwitchLocomotorUpdate *>(*m);
		if (moduleId.isEmpty() || sw->getRA3SwitchLocomotorUpdateModuleData()->m_moduleId.compareNoCase(moduleId) == 0)
			sw->activateSwitch(on, stateSetsLocomotor);
	}
}

//-------------------------------------------------------------------------------------------------
void RA3SwitchLocomotorUpdate::activateSwitch( Bool on, Bool stateSetsLocomotor )
{
	const RA3SwitchLocomotorUpdateModuleData *d = getRA3SwitchLocomotorUpdateModuleData();
	if (d->m_locomotorSet < 0 || !ra3SwitchLocoOn())
		return;
	Object *obj = getObject();
	AIUpdateInterface *ai = obj->getAI();
	if (on)
	{
		if (ai != nullptr && !stateSetsLocomotor)
		{
			ai->chooseLocomotorSet((LocomotorSetType)d->m_locomotorSet);
			ai->wakeAIUpNow();
		}
		for (const AsciiString &st : d->m_objectStatusWhileActive)
			RA3WeaponStatuses::set(obj, st.str(), TRUE);
		if (d->m_modelConditionWhileActive.any())
			obj->setModelConditionFlags(d->m_modelConditionWhileActive);
		m_active = TRUE;
		setWakeFrame(obj, UPDATE_SLEEP(1));
	}
	else
	{
		if (ai != nullptr && !stateSetsLocomotor)
		{
			ai->chooseLocomotorSet(LOCOMOTORSET_NORMAL);
			ai->wakeAIUpNow();
		}
		if (m_active)
		{
			for (const AsciiString &st : d->m_objectStatusWhileActive)
				RA3WeaponStatuses::set(obj, st.str(), FALSE);
			if (d->m_modelConditionWhileActive.any())
				obj->clearModelConditionFlags(d->m_modelConditionWhileActive);
		}
		m_active = FALSE;
		setWakeFrame(obj, UPDATE_SLEEP_FOREVER);
	}
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3SwitchLocomotorUpdate::update()
{
	Object *obj = getObject();
	const RA3SwitchLocomotorUpdateModuleData *d = getRA3SwitchLocomotorUpdateModuleData();
	if (!m_active || d->m_locomotorSet < 0 || obj->isEffectivelyDead())
	{
		m_active = FALSE;
		return UPDATE_SLEEP_FOREVER;
	}
	const BodyModuleInterface *body = obj->getBodyModule();
	const Real maxHealth = body != nullptr ? body->getMaxHealth() : 0.0f;
	const Real ratio = maxHealth > 0.0f ? body->getHealth() / maxHealth : 0.0f;
	if (d->m_minimumHealth >= ratio)
	{
		if (AIUpdateInterface *ai = obj->getAI())
		{
			ai->chooseLocomotorSet(LOCOMOTORSET_NORMAL);
			ai->wakeAIUpNow();
		}
		for (const AsciiString &st : d->m_objectStatusWhileActive)
			RA3WeaponStatuses::set(obj, st.str(), FALSE);
		if (d->m_modelConditionWhileActive.any())
			obj->clearModelConditionFlags(d->m_modelConditionWhileActive);
		m_active = FALSE;
		static const Bool log = getenv("GGC_RA3_ABILITY_LOG") && getenv("GGC_RA3_ABILITY_LOG")[0] == '1';
		if (log)
			fprintf(stderr, "[ra3ability] frame %u %s %u: switch locomotor: health %.4f <= %.4f, NORMAL\n",
				TheGameLogic->getFrame(), obj->getTemplate()->getName().str(), (unsigned)obj->getID(),
				(double)ratio, (double)d->m_minimumHealth);
		return UPDATE_SLEEP_FOREVER;
	}
	const UnsignedInt period = d->m_updatePeriodFrames > 0 ? d->m_updatePeriodFrames : 1u;
	return UPDATE_SLEEP(period);
}

//-------------------------------------------------------------------------------------------------
void RA3SwitchLocomotorUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3SwitchLocomotorUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	xfer->xferBool( &m_active );
}

//-------------------------------------------------------------------------------------------------
void RA3SwitchLocomotorUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
