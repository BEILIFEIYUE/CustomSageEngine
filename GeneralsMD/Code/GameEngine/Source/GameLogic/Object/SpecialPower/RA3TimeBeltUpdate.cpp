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

// RA3TimeBeltUpdate.cpp -- Tanya's time belt (RA3TimeBeltUpdate.h, R5.9)

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine


#include "Common/SpecialPower.h"
#include "Common/Xfer.h"
#include "GameClient/FXList.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/RA3AttributeModifierPool.h"
#include "GameLogic/Module/RA3TimeBeltUpdate.h"
#include "GameLogic/Module/RA3SpecialAbilityUpdate.h"	// (the BUSY package, B4) parseAbilityOptions, optParseOn
#include "GameLogic/Object.h"
#include "GameLogic/RA3Orders.h"	// (S2) commands to units go through here

//-------------------------------------------------------------------------------------------------
void RA3TimeBeltUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "SpecialPowerTemplate", INI::parseSpecialPowerTemplate, nullptr, offsetof(RA3TimeBeltUpdateModuleData, m_specialPowerTemplate) },
		{ "SnapshotInterval", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3TimeBeltUpdateModuleData, m_interval) },
		{ "MaxTime", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3TimeBeltUpdateModuleData, m_maxTime) },
		{ "TimeStepsBack", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3TimeBeltUpdateModuleData, m_stepsBack) },
		{ "LeaveFX", INI::parseFXList, nullptr, offsetof(RA3TimeBeltUpdateModuleData, m_leaveFX) },
		{ "ReturnFX", INI::parseFXList, nullptr, offsetof(RA3TimeBeltUpdateModuleData, m_returnFX) },
		{ "Modifier", INI::parseAsciiString, nullptr, offsetof(RA3TimeBeltUpdateModuleData, m_modifier) },
		{ "AbilityOptions", RA3SpecialAbilityUpdateModuleData::parseAbilityOptions, nullptr, offsetof(RA3TimeBeltUpdateModuleData, m_abilityOptions) },	// (the BUSY package, B4)
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3TimeBeltUpdate::RA3TimeBeltUpdate( Thing *thing, const ModuleData *moduleData )
	: SpecialPowerUpdateModule( thing, moduleData )
{
	setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
}

//-------------------------------------------------------------------------------------------------
RA3TimeBeltUpdate::~RA3TimeBeltUpdate()
{
}

//-------------------------------------------------------------------------------------------------
void RA3TimeBeltUpdate::onObjectCreated()
{
	m_snapshots.clear();
}

//-------------------------------------------------------------------------------------------------
/** A note of where it is and its health, every SnapshotInterval; the ones older than MaxTime go */
//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3TimeBeltUpdate::update()
{
	const RA3TimeBeltUpdateModuleData *d = getRA3TimeBeltUpdateModuleData();
	Object *obj = getObject();
	if (obj->isEffectivelyDead())
		return UPDATE_SLEEP_FOREVER;
	const UnsignedInt now = TheGameLogic->getFrame();
	Snapshot s;
	s.frame = now;
	s.pos = *obj->getPosition();
	s.health = obj->getBodyModule() ? obj->getBodyModule()->getHealth() : 0.0f;
	m_snapshots.push_back(s);
	while (!m_snapshots.empty() && m_snapshots.front().frame + d->m_maxTime < now)
		m_snapshots.erase(m_snapshots.begin());
	return UPDATE_SLEEP(d->m_interval > 0 ? d->m_interval : 1);
}

//-------------------------------------------------------------------------------------------------
/** Its special power: back as it was TimeStepsBack ago (the oldest note within that) */
//-------------------------------------------------------------------------------------------------
Bool RA3TimeBeltUpdate::initiateIntentToDoSpecialPower( const SpecialPowerTemplate *specialPowerTemplate, const Object *,
	const Coord3D *, const Waypoint *, UnsignedInt )
{
	const RA3TimeBeltUpdateModuleData *d = getRA3TimeBeltUpdateModuleData();
	Object *obj = getObject();
	if (!specialPowerTemplate || specialPowerTemplate != d->m_specialPowerTemplate || m_snapshots.empty() || obj->isEffectivelyDead())
		return FALSE;
	const UnsignedInt now = TheGameLogic->getFrame();
	const Snapshot *back = nullptr;
	for (const Snapshot &s : m_snapshots)
		if (s.frame + d->m_stepsBack >= now)
		{
			back = &s;
			break;
		}
	if (!back)
		back = &m_snapshots.back();
	if (d->m_leaveFX)
		FXList::doFXObj(d->m_leaveFX, obj);
	obj->setPosition(&back->pos);
	if (BodyModuleInterface *body = obj->getBodyModule())
		if (back->health > 0.0f && back->health != body->getHealth())
			body->internalChangeHealth(back->health - body->getHealth());
	if (AIUpdateInterface *ai = obj->getAI())
		RA3Orders::aiIdle(ai, RA3Orders::ORIGIN_ABILITY, CMD_FROM_AI);
	if (d->m_returnFX)
		FXList::doFXObj(d->m_returnFX, obj);
	if (d->m_modifier.isNotEmpty())
		if (RA3AttributeModifierPool *pool = RA3AttributeModifierPool::of(obj))
			pool->add(d->m_modifier);
	// (what it went back to is no more: the notes start again from here)
	m_snapshots.clear();
	setWakeFrame(obj, UPDATE_SLEEP_NONE);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3TimeBeltUpdate::crc( Xfer *xfer )
{
	SpecialPowerUpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version: the notes */
//-------------------------------------------------------------------------------------------------
void RA3TimeBeltUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	SpecialPowerUpdateModule::xfer( xfer );
	UnsignedShort count = (UnsignedShort)m_snapshots.size();
	xfer->xferUnsignedShort( &count );
	if (xfer->getXferMode() == XFER_LOAD)
		m_snapshots.resize(count);
	for (Snapshot &s : m_snapshots)
	{
		xfer->xferUnsignedInt( &s.frame );
		xfer->xferCoord3D( &s.pos );
		xfer->xferReal( &s.health );
	}
}

//-------------------------------------------------------------------------------------------------
void RA3TimeBeltUpdate::loadPostProcess()
{
	SpecialPowerUpdateModule::loadPostProcess();
}
