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

// RA3WeaponFireAbilityUpdate.cpp -- Red Alert 3's WeaponFireSpecialAbilityUpdate (RA3WeaponFireAbilityUpdate.h, R5.9)

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/AudioEventRTS.h"
#include "Common/BitFlagsIO.h"
#include "Common/GameAudio.h"
#include "Common/SpecialPower.h"
#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3WeaponFireAbilityUpdate.h"
#include "GameLogic/Module/SpecialPowerModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"

#include <cmath>

//-------------------------------------------------------------------------------------------------
void RA3WeaponFireAbilityUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "SpecialPowerTemplate", INI::parseSpecialPowerTemplate, nullptr, offsetof(RA3WeaponFireAbilityUpdateModuleData, m_specialPowerTemplate) },
		{ "Weapon", INI::parseWeaponTemplate, nullptr, offsetof(RA3WeaponFireAbilityUpdateModuleData, m_weapon) },
		{ "StartAbilityRange", INI::parseReal, nullptr, offsetof(RA3WeaponFireAbilityUpdateModuleData, m_startAbilityRange) },
		{ "UnpackTime", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3WeaponFireAbilityUpdateModuleData, m_unpackTime) },
		{ "PackTime", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3WeaponFireAbilityUpdateModuleData, m_packTime) },
		{ "BusyTime", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3WeaponFireAbilityUpdateModuleData, m_busyTime) },
		{ "UnpackConditions", ModelConditionFlags::parseFromINI, nullptr, offsetof(RA3WeaponFireAbilityUpdateModuleData, m_unpackConditions) },
		{ "TriggerSound", INI::parseAsciiString, nullptr, offsetof(RA3WeaponFireAbilityUpdateModuleData, m_triggerSound) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3WeaponFireAbilityUpdate::RA3WeaponFireAbilityUpdate( Thing *thing, const ModuleData *moduleData )
	: SpecialPowerUpdateModule( thing, moduleData ), m_state(STATE_IDLE), m_target(INVALID_ID), m_atPos(FALSE),
	  m_moving(FALSE), m_stateEnd(0)
{
	m_targetPos.zero();
	setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
}

//-------------------------------------------------------------------------------------------------
RA3WeaponFireAbilityUpdate::~RA3WeaponFireAbilityUpdate()
{
}

//-------------------------------------------------------------------------------------------------
/** Its special power: at a unit, a place, or none (around itself). Not while it is still at the last one. */
//-------------------------------------------------------------------------------------------------
Bool RA3WeaponFireAbilityUpdate::initiateIntentToDoSpecialPower( const SpecialPowerTemplate *specialPowerTemplate,
	const Object *targetObj, const Coord3D *targetPos, const Waypoint *, UnsignedInt )
{
	const RA3WeaponFireAbilityUpdateModuleData *d = getRA3WeaponFireAbilityUpdateModuleData();
	if (!specialPowerTemplate || specialPowerTemplate != d->m_specialPowerTemplate || !d->m_weapon || m_state != STATE_IDLE)
		return FALSE;
	m_target = targetObj ? targetObj->getID() : INVALID_ID;
	m_atPos = targetPos != nullptr && !targetObj;
	if (m_atPos)
		m_targetPos = *targetPos;
	m_moving = FALSE;
	m_state = STATE_APPROACH;
	setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3WeaponFireAbilityUpdate::aimPoint( Coord3D &out ) const
{
	if (m_atPos)
	{
		out = m_targetPos;
		return TRUE;
	}
	if (m_target != INVALID_ID)
	{
		const Object *t = TheGameLogic->findObjectByID(m_target);
		if (!t || t->isEffectivelyDead())
			return FALSE;
		out = *t->getPosition();
		return TRUE;
	}
	out = *getObject()->getPosition();
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3WeaponFireAbilityUpdate::finish()
{
	getObject()->clearModelConditionFlags(getRA3WeaponFireAbilityUpdateModuleData()->m_unpackConditions);
	m_state = STATE_IDLE;
	m_target = INVALID_ID;
	m_moving = FALSE;
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3WeaponFireAbilityUpdate::update()
{
	const RA3WeaponFireAbilityUpdateModuleData *d = getRA3WeaponFireAbilityUpdateModuleData();
	Object *obj = getObject();
	const UnsignedInt now = TheGameLogic->getFrame();
	if (m_state == STATE_IDLE)
		return UPDATE_SLEEP_FOREVER;
	if (obj->isEffectivelyDead())
	{
		finish();
		return UPDATE_SLEEP_FOREVER;
	}
	Coord3D aim;
	if (m_state == STATE_APPROACH)
	{
		if (!aimPoint(aim))
		{
			// the target is gone: nothing to do
			if (m_moving && obj->getAI())
				obj->getAI()->aiIdle(CMD_FROM_AI);
			finish();
			return UPDATE_SLEEP_FOREVER;
		}
		const Real dx = aim.x - obj->getPosition()->x, dy = aim.y - obj->getPosition()->y;
		if (dx * dx + dy * dy > d->m_startAbilityRange * d->m_startAbilityRange)
		{
			// into range first
			AIUpdateInterface *ai = obj->getAI();
			if (!ai)
			{
				finish();
				return UPDATE_SLEEP_FOREVER;
			}
			// (again if it stopped short: not more often than once a second)
			if (!m_moving || (!ai->isMoving() && now >= m_stateEnd))
			{
				aim.z = TheTerrainLogic->getGroundHeight(aim.x, aim.y);
				ai->aiMoveToPosition(&aim, CMD_FROM_AI);
				m_moving = TRUE;
				m_stateEnd = now + LOGICFRAMES_PER_SECOND;
			}
			return UPDATE_SLEEP_NONE;
		}
		if (m_moving && obj->getAI())
			obj->getAI()->aiIdle(CMD_FROM_AI);
		m_moving = FALSE;
		obj->setModelConditionFlags(d->m_unpackConditions);
		m_state = STATE_UNPACK;
		m_stateEnd = now + d->m_unpackTime;
	}
	if (m_state == STATE_UNPACK)
	{
		if (now < m_stateEnd)
			return UPDATE_SLEEP_NONE;
		// fire: at the target, the place, or where it stands; the power reloads from now
		Object *target = m_target != INVALID_ID ? TheGameLogic->findObjectByID(m_target) : nullptr;
		if (m_target != INVALID_ID && (!target || target->isEffectivelyDead()))
		{
			finish();
			return UPDATE_SLEEP_FOREVER;
		}
		if (target)
			TheWeaponStore->createAndFireTempWeapon(d->m_weapon, obj, target);
		else
		{
			aimPoint(aim);
			TheWeaponStore->createAndFireTempWeapon(d->m_weapon, obj, &aim);
		}
		aimPoint(aim);
		if (SpecialPowerModuleInterface *spm = obj->getSpecialPowerModule(d->m_specialPowerTemplate))
			spm->markSpecialPowerTriggered(&aim);
		if (d->m_triggerSound.isNotEmpty() && TheAudio)
		{
			AudioEventRTS ev(d->m_triggerSound);
			ev.setObjectID(obj->getID());
			TheAudio->addAudioEvent(&ev);
		}
		m_state = STATE_PACK;
		m_stateEnd = now + (d->m_packTime > d->m_busyTime ? d->m_packTime : d->m_busyTime);
	}
	if (m_state == STATE_PACK)
	{
		if (now < m_stateEnd)
			return UPDATE_SLEEP_NONE;
		finish();
	}
	return UPDATE_SLEEP_FOREVER;
}

//-------------------------------------------------------------------------------------------------
void RA3WeaponFireAbilityUpdate::crc( Xfer *xfer )
{
	SpecialPowerUpdateModule::crc( xfer );
	xfer->xferInt( &m_state );
	xfer->xferObjectID( &m_target );
	xfer->xferUnsignedInt( &m_stateEnd );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version: the state, the target, the end of the unpacking or packing */
//-------------------------------------------------------------------------------------------------
void RA3WeaponFireAbilityUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	SpecialPowerUpdateModule::xfer( xfer );
	xfer->xferInt( &m_state );
	xfer->xferObjectID( &m_target );
	xfer->xferCoord3D( &m_targetPos );
	xfer->xferBool( &m_atPos );
	xfer->xferBool( &m_moving );
	xfer->xferUnsignedInt( &m_stateEnd );
}

//-------------------------------------------------------------------------------------------------
void RA3WeaponFireAbilityUpdate::loadPostProcess()
{
	SpecialPowerUpdateModule::loadPostProcess();
}
