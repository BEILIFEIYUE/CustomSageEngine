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

// RA3LiftObjectUpdate.cpp -- Yuriko's psychic crush (RA3LiftObjectUpdate.h, R5.10)

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine


#include "Common/NameKeyGenerator.h"
#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3LiftObjectUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/RA3Orders.h"	// (S2) commands to units go through here

namespace
{
const Real MAX_HEIGHT = 25.0f;   ///< (an air target above 30)

Real groundUnder(const Object *o)
{
	return TheTerrainLogic->getGroundHeight(o->getPosition()->x, o->getPosition()->y);
}

/// (2026-10-30, test5) as the original: up to MaxElevationFromGround while she holds it (the warrior she held from f3746
/// was about 45 up by f3770), marked LIFTED_INTO_AIR (an air target then, but one her crush still takes and her
/// AirborneKiller does not: ANTI_LIFTED_GROUND_UNIT); let go, it falls (the warrior: down in about 10 frames from there,
/// 225 units/s^2). GGC_RA3_LIFT_OLD=1: as before (25 up at most, lowered as fast as it rose)
bool liftOld()
{
	static const bool old = getenv("GGC_RA3_LIFT_OLD") && getenv("GGC_RA3_LIFT_OLD")[0] == '1';
	return old;
}

void setLifted(Object *o, Bool on)
{
	if (o && !liftOld())
		RA3WeaponStatuses::set(o, "LIFTED_INTO_AIR", on);
}
} // namespace

//-------------------------------------------------------------------------------------------------
void RA3LiftObjectUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "LiftVelocity", INI::parseReal, nullptr, offsetof(RA3LiftObjectUpdateModuleData, m_liftVelocity) },
		{ "MaxElevation", INI::parseReal, nullptr, offsetof(RA3LiftObjectUpdateModuleData, m_maxElevation) },
		{ "MaxTimeLifted", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3LiftObjectUpdateModuleData, m_maxTimeLifted) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3LiftObjectUpdate::RA3LiftObjectUpdate( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData ),
	m_victim(INVALID_ID), m_until(0), m_started(0), m_lowering(INVALID_ID), m_fallSpeed(0)
{
	setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
}

//-------------------------------------------------------------------------------------------------
RA3LiftObjectUpdate::~RA3LiftObjectUpdate()
{
}

//-------------------------------------------------------------------------------------------------
RA3LiftObjectUpdate *RA3LiftObjectUpdate::of(const Object *obj)
{
	static const NameKeyType key = NAMEKEY("RA3LiftObjectUpdate");
	return obj ? static_cast<RA3LiftObjectUpdate *>(obj->findUpdateModule(key)) : nullptr;
}

//-------------------------------------------------------------------------------------------------
void RA3LiftObjectUpdate::lift( Object *victim, UnsignedInt lifetime )
{
	if (!victim || victim->isEffectivelyDead() || victim->isKindOf(KINDOF_STRUCTURE) || victim->isAirborneTarget())
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	if (m_victim != victim->getID())
	{
		if (Object *old = TheGameLogic->findObjectByID(m_victim))
			letGo(old);
		m_victim = victim->getID();
		m_started = now;
		victim->setDisabled(DISABLED_HELD);
		setLifted(victim, TRUE);
		if (AIUpdateInterface *ai = victim->getAI())
			RA3Orders::aiIdle(ai, RA3Orders::ORIGIN_EFFECT, CMD_FROM_AI);
	}
	m_until = now + lifetime;
	setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
}

//-------------------------------------------------------------------------------------------------
/** Let go: it comes down (lowering) */
//-------------------------------------------------------------------------------------------------
void RA3LiftObjectUpdate::letGo( Object *victim )
{
	m_victim = INVALID_ID;
	if (!victim)
		return;
	// (the one still coming down from before: on the ground now)
	if (Object *before = TheGameLogic->findObjectByID(m_lowering))
	{
		Coord3D pos = *before->getPosition();
		pos.z = groundUnder(before);
		before->setPosition(&pos);
		before->clearDisabled(DISABLED_HELD);
		setLifted(before, FALSE);
	}
	m_lowering = victim->getID();
	m_fallSpeed = 0;
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3LiftObjectUpdate::update()
{
	const RA3LiftObjectUpdateModuleData *d = getRA3LiftObjectUpdateModuleData();
	Object *obj = getObject();
	const UnsignedInt now = TheGameLogic->getFrame();
	const Real step = d->m_liftVelocity * 0.5f;
	const Real top = liftOld() ? (d->m_maxElevation < MAX_HEIGHT ? d->m_maxElevation : MAX_HEIGHT) : d->m_maxElevation;
	// coming down, held till it is on the ground
	if (Object *down = TheGameLogic->findObjectByID(m_lowering))
	{
		Coord3D pos = *down->getPosition();
		const Real ground = groundUnder(down);
		Real drop = step;
		if (!liftOld())
		{
			const Real fps = (Real)LOGICFRAMES_PER_SECOND;
			m_fallSpeed += 225.0f / (fps * fps);
			drop = m_fallSpeed;
		}
		pos.z = pos.z - drop > ground ? pos.z - drop : ground;
		down->setPosition(&pos);
		if (pos.z <= ground)
		{
			down->clearDisabled(DISABLED_HELD);
			setLifted(down, FALSE);
			m_lowering = INVALID_ID;
			m_fallSpeed = 0;
		}
	}
	else
		m_lowering = INVALID_ID;
	Object *victim = TheGameLogic->findObjectByID(m_victim);
	if (victim && (victim->isEffectivelyDead() || obj->isEffectivelyDead() || now > m_until ||
	               now > m_started + d->m_maxTimeLifted))
	{
		if (victim->isEffectivelyDead())
		{
			victim->clearDisabled(DISABLED_HELD);
			setLifted(victim, FALSE);
			m_victim = INVALID_ID;
		}
		else
			letGo(victim);
		victim = nullptr;
	}
	if (victim)
	{
		Coord3D pos = *victim->getPosition();
		const Real ground = groundUnder(victim);
		if (pos.z < ground + top)
		{
			pos.z = pos.z + step < ground + top ? pos.z + step : ground + top;
			victim->setPosition(&pos);
		}
	}
	else
		m_victim = INVALID_ID;
	return (m_victim == INVALID_ID && m_lowering == INVALID_ID) ? UPDATE_SLEEP_FOREVER : UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
void RA3LiftObjectUpdate::onDelete()
{
	for (ObjectID id : { m_victim, m_lowering })
		if (Object *o = TheGameLogic->findObjectByID(id))
		{
			Coord3D pos = *o->getPosition();
			pos.z = groundUnder(o);
			o->setPosition(&pos);
			o->clearDisabled(DISABLED_HELD);
			setLifted(o, FALSE);
		}
	m_victim = m_lowering = INVALID_ID;
	UpdateModule::onDelete();
}

//-------------------------------------------------------------------------------------------------
void RA3LiftObjectUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
	xfer->xferObjectID( &m_victim );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version: the one it holds, till when, since when, the one coming down
	* 2: (2026-10-30) how fast that one falls */
//-------------------------------------------------------------------------------------------------
void RA3LiftObjectUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 2;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	xfer->xferObjectID( &m_victim );
	xfer->xferUnsignedInt( &m_until );
	xfer->xferUnsignedInt( &m_started );
	xfer->xferObjectID( &m_lowering );
	if (version >= 2)
		xfer->xferReal( &m_fallSpeed );
}

//-------------------------------------------------------------------------------------------------
void RA3LiftObjectUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
