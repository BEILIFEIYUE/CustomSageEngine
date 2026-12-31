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
#include "Common/SageGame.h"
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
	const char *old = CSE_LOGIC_ENV("CSE_RA3_SWITCHLOCO_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/// 70B170 (E1): the module a toggle's state names (none named: each of these) is woken, or put to sleep
void RA3SwitchLocomotorUpdate::ra3ListWake( Object *obj, const AsciiString &moduleId, Bool on, Bool stateSetsLocomotor )
{
	if (obj == nullptr || !ra3SwitchLocoOn())
		return;
	static const NameKeyType kind = NAMEKEY("RA3SwitchLocomotorUpdate");
	for (BehaviorModule **module = obj->getBehaviorModules(); *module != nullptr; ++module)
	{
		RA3SwitchLocomotorUpdate *its = (*module)->getModuleNameKey() == kind ? static_cast<RA3SwitchLocomotorUpdate *>(*module) : nullptr;
		if (its != nullptr && (moduleId.isEmpty() || moduleId.compareNoCase(its->getRA3SwitchLocomotorUpdateModuleData()->m_moduleId) == 0))
			its->activateSwitch(on, stateSetsLocomotor);
	}
}

//-------------------------------------------------------------------------------------------------
/// CSE_RA3_SWITCHLOCO_ORDER_OLD=1, and Command & Conquer 3's games: its statuses on with the switch itself
static Bool ra3SwitchOrderOld()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_SWITCHLOCO_ORDER_OLD");
	return Sage::tiberiumGame() || (old != nullptr && old[0] == '1');
}

/// 7412B0 (on), 741320 (off): ObjectStatusWhileActive and ModelConditionWhileActive
void RA3SwitchLocomotorUpdate::show( Bool on )
{
	const RA3SwitchLocomotorUpdateModuleData *d = getRA3SwitchLocomotorUpdateModuleData();
	Object *me = getObject();
	for (const AsciiString &status : d->m_objectStatusWhileActive)
		RA3WeaponStatuses::set( me, status.str(), on );
	if (!d->m_modelConditionWhileActive.any())
		return;
	if (on)
		me->setModelConditionFlags( d->m_modelConditionWhileActive );
	else
		me->clearModelConditionFlags( d->m_modelConditionWhileActive );
}

/// (7A9750) the set, its AI awake with it
void RA3SwitchLocomotorUpdate::take( LocomotorSetType set )
{
	if (AIUpdateInterface *ai = getObject()->getAI())
	{
		ai->chooseLocomotorSet( set );
		ai->wakeAIUpNow();
	}
}

/** 7AC2B0 (E1), as a toggle's state wakes it or lets it sleep: woken, its LocomotorSet; what it shows comes with its update. Put to sleep: set 0
	again, and nothing shown any more. stateSetsLocomotor: the state itself has given a set */
void RA3SwitchLocomotorUpdate::activateSwitch( Bool on, Bool stateSetsLocomotor )
{
	const Int set = getRA3SwitchLocomotorUpdateModuleData()->m_locomotorSet;
	if (set < 0 || !ra3SwitchLocoOn())
		return;
	if (!stateSetsLocomotor)
		take( on ? (LocomotorSetType)set : LOCOMOTORSET_NORMAL );
	const Bool old = ra3SwitchOrderOld();
	if (on ? old : !old || m_active)
		show( on );
	m_active = on;
	setWakeFrame( getObject(), on ? UPDATE_SLEEP(1) : UPDATE_SLEEP_FOREVER );
}

//-------------------------------------------------------------------------------------------------
/** 7BC7D0 (E1), each UpdatePeriod: its health (a part of the most) at MinimumHealth or under: set 0, nothing shown, and it sleeps; else it shows
	what it shows. (RevealShroudToAllPlayersRadius: 0 in all the data, not here) */
UpdateSleepTime RA3SwitchLocomotorUpdate::update()
{
	Object *me = getObject();
	const RA3SwitchLocomotorUpdateModuleData *d = getRA3SwitchLocomotorUpdateModuleData();
	// (7BC7D0, E1: it does not ask whether it is dead) one shot down has no health left: set 0 and nothing shown, as with too little of it.
	// CSE_RA3_SWITCHLOCO_DEAD_OLD=1, and Command & Conquer 3's games: it keeps both
	const char *deadOld = CSE_LOGIC_ENV("CSE_RA3_SWITCHLOCO_DEAD_OLD");
	const Bool keepsDead = Sage::tiberiumGame() || (deadOld != nullptr && deadOld[0] == '1');
	if (!m_active || d->m_locomotorSet < 0 || (keepsDead && me->isEffectivelyDead()))
	{
		m_active = FALSE;
		return UPDATE_SLEEP_FOREVER;
	}
	const BodyModuleInterface *body = me->getBodyModule();
	const Real most = body != nullptr ? body->getMaxHealth() : 0.0f;
	const Real left = most > 0.0f ? body->getHealth() / most : 0.0f;
	if (left > d->m_minimumHealth)
	{
		if (!ra3SwitchOrderOld())
			show( TRUE );
		return UPDATE_SLEEP( d->m_updatePeriodFrames > 0 ? d->m_updatePeriodFrames : 1u );
	}
	take( LOCOMOTORSET_NORMAL );
	show( FALSE );
	m_active = FALSE;
	static const Bool log = getenv("CSE_RA3_ABILITY_LOG") && getenv("CSE_RA3_ABILITY_LOG")[0] == '1';
	if (log)
		fprintf(stderr, "[ra3ability] frame %u %s %u: switch locomotor: health %.4f <= %.4f, NORMAL\n", TheGameLogic->getFrame(),
			me->getTemplate()->getName().str(), (unsigned)me->getID(), (double)left, (double)d->m_minimumHealth);
	return UPDATE_SLEEP_FOREVER;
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
