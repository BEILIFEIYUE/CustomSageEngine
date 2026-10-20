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

// RA3DisguiseUpdate.cpp -- when a Red Alert 3 object disguises itself (RA3DisguiseUpdate.h, R5.10)

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/SpecialPower.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/RA3DisguiseUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/WeaponSetType.h"
#include "GameLogic/Module/StealthUpdate.h"
#include "GameLogic/Object.h"

#include <cstdlib>

//-------------------------------------------------------------------------------------------------
void RA3DisguiseUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "SpecialPowerTemplate", INI::parseSpecialPowerTemplate, nullptr, offsetof(RA3DisguiseUpdateModuleData, m_specialPowerTemplate) },
		{ "UnpackTime", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3DisguiseUpdateModuleData, m_unpackTime) },
		{ "PropDisguise", INI::parseAsciiString, nullptr, offsetof(RA3DisguiseUpdateModuleData, m_propDisguise) },
		{ "AutoDelay", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3DisguiseUpdateModuleData, m_autoDelay) },
		{ "PreventStatus", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3DisguiseUpdateModuleData, m_preventStatus) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3DisguiseUpdate::RA3DisguiseUpdate( Thing *thing, const ModuleData *moduleData )
	: SpecialPowerUpdateModule( thing, moduleData )
{
	// (only one that disguises by itself needs to look around)
	setWakeFrame(getObject(), getRA3DisguiseUpdateModuleData()->m_propDisguise.isEmpty() ? UPDATE_SLEEP_FOREVER : UPDATE_SLEEP_NONE);
}

//-------------------------------------------------------------------------------------------------
RA3DisguiseUpdate::~RA3DisguiseUpdate()
{
}

//-------------------------------------------------------------------------------------------------
/** Whether one of PreventStatus is on: Red Alert 3's statuses (RA3WeaponStatuses), the engine's of that name,
	* REALLYDAMAGED (its body) or INVISIBLE_DETECTED (the engine's DETECTED) */
//-------------------------------------------------------------------------------------------------
Bool RA3DisguiseUpdate::prevented() const
{
	const Object *obj = getObject();
	for (const AsciiString &st : getRA3DisguiseUpdateModuleData()->m_preventStatus)
	{
		if (st == "REALLYDAMAGED")
		{
			const BodyModuleInterface *body = obj->getBodyModule();
			if (body && body->getDamageState() >= BODY_REALLYDAMAGED)
				return TRUE;
			continue;
		}
		if (st == "INVISIBLE_DETECTED")
		{
			if (obj->testStatus(OBJECT_STATUS_DETECTED))
				return TRUE;
			continue;
		}
		if (RA3WeaponStatuses::isOn(obj, st.str()))
			return TRUE;
		const Int bit = ObjectStatusMaskType::getSingleBitFromName(st.str());
		if (bit >= 0 && obj->getStatusBits().test((ObjectStatusTypes)bit))
			return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/** (PropDisguise) whether it is moving or attacking: what ends the disguise as a prop */
//-------------------------------------------------------------------------------------------------
Bool RA3DisguiseUpdate::busy() const
{
	const Object *obj = getObject();
	if (obj->testStatus(OBJECT_STATUS_IS_FIRING_WEAPON) || obj->testStatus(OBJECT_STATUS_IS_ATTACKING))
		return TRUE;
	const AIUpdateInterface *ai = obj->getAI();
	return ai && ai->isMoving();
}

//-------------------------------------------------------------------------------------------------
/** Disguised as PropDisguise, the neutral player's */
//-------------------------------------------------------------------------------------------------
void RA3DisguiseUpdate::disguiseAsProp()
{
	StealthUpdate *stealth = getObject()->getStealth();
	const ThingTemplate *prop = TheThingFactory->findTemplate(getRA3DisguiseUpdateModuleData()->m_propDisguise, FALSE);
	Player *neutral = ThePlayerList->getNeutralPlayer();
	if (stealth && prop && neutral)
		stealth->disguiseAsTemplate(prop, neutral->getPlayerIndex());
}

//-------------------------------------------------------------------------------------------------
/** Its special power: at an object, disguised as that one once unpacked; without one, as the prop now */
//-------------------------------------------------------------------------------------------------
Bool RA3DisguiseUpdate::initiateIntentToDoSpecialPower( const SpecialPowerTemplate *specialPowerTemplate, const Object *targetObj,
	const Coord3D *, const Waypoint *, UnsignedInt )
{
	const RA3DisguiseUpdateModuleData *d = getRA3DisguiseUpdateModuleData();
	Object *obj = getObject();
	if (!specialPowerTemplate || specialPowerTemplate != d->m_specialPowerTemplate || obj->isEffectivelyDead() ||
	    !obj->getStealth() || prevented())
		return FALSE;
	if (!targetObj)
	{
		if (d->m_propDisguise.isEmpty())
			return FALSE;
		disguiseAsProp();
		return TRUE;
	}
	if (targetObj == obj || targetObj->isEffectivelyDead())
		return FALSE;
	m_target = targetObj->getID();
	m_triggerFrame = TheGameLogic->getFrame() + d->m_unpackTime;
	// (it stands while it unpacks)
	if (d->m_unpackTime > 0)
		if (AIUpdateInterface *ai = obj->getAI())
			ai->aiIdle(CMD_FROM_AI);
	setWakeFrame(obj, d->m_unpackTime > 0 ? UPDATE_SLEEP(d->m_unpackTime) : UPDATE_SLEEP_NONE);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3DisguiseUpdate::update()
{
	const RA3DisguiseUpdateModuleData *d = getRA3DisguiseUpdateModuleData();
	Object *obj = getObject();
	if (obj->isEffectivelyDead())
		return UPDATE_SLEEP_FOREVER;
	StealthUpdate *stealth = obj->getStealth();
	const UnsignedInt now = TheGameLogic->getFrame();

	// at an object: once unpacked
	if (m_target != INVALID_ID)
	{
		if (now < m_triggerFrame)
			return UPDATE_SLEEP(m_triggerFrame - now);
		const Object *target = TheGameLogic->findObjectByID(m_target);
		m_target = INVALID_ID;
		if (stealth && target && !target->isEffectivelyDead() && !prevented())
			stealth->disguiseAsObject(target);
	}
	if (d->m_propDisguise.isEmpty() || !stealth)
		return UPDATE_SLEEP_FOREVER;

	// by itself: after standing still for AutoDelay; moving, attacking or a PreventStatus ends it
	const Bool stop = busy() || prevented();
	if (stop)
	{
		m_stillSince = 0;
		if (stealth->isDisguised())
			stealth->disguiseAsObject(nullptr);
	}
	else if (!stealth->isDisguised())
	{
		if (m_stillSince == 0)
			m_stillSince = now;
		else if (now - m_stillSince >= d->m_autoDelay)
		{
			disguiseAsProp();
			m_stillSince = 0;
		}
	}
	return UPDATE_SLEEP(3);
}

//-------------------------------------------------------------------------------------------------
void RA3DisguiseUpdate::crc( Xfer *xfer )
{
	SpecialPowerUpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version: the target, when, since when it stands still */
//-------------------------------------------------------------------------------------------------
void RA3DisguiseUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	SpecialPowerUpdateModule::xfer( xfer );
	xfer->xferObjectID( &m_target );
	xfer->xferUnsignedInt( &m_triggerFrame );
	xfer->xferUnsignedInt( &m_stillSince );
}

//-------------------------------------------------------------------------------------------------
void RA3DisguiseUpdate::loadPostProcess()
{
	SpecialPowerUpdateModule::loadPostProcess();
}
