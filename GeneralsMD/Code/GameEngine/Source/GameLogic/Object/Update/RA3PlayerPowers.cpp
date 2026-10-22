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

// RA3PlayerPowers.cpp -- what the secret protocols' powers put on the map (RA3PlayerPowers.h, R6.7 (3))

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/NameKeyGenerator.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/LogicRandomValue.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3PlayerPowers.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"

#include <cmath>

namespace
{
void parseFilter(INI *ini, void *, void *store, const void *)
{
	static_cast<WeaponObjectFilter *>(store)->parse(ini);
}

Real groundUnder(const Coord3D &p)
{
	return TheTerrainLogic->getGroundHeight(p.x, p.y);
}

Bool hasHeld(const std::vector<ObjectID> &v, ObjectID id)
{
	for (ObjectID h : v)
		if (h == id)
			return TRUE;
	return FALSE;
}
} // namespace

// ================================================================================================
// RA3FlungUpdate
// ================================================================================================

//-------------------------------------------------------------------------------------------------
RA3FlungUpdate::RA3FlungUpdate( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData ),
	m_speed(0), m_flying(FALSE)
{
	m_to.zero();
	setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
}

//-------------------------------------------------------------------------------------------------
RA3FlungUpdate::~RA3FlungUpdate()
{
}

//-------------------------------------------------------------------------------------------------
RA3FlungUpdate *RA3FlungUpdate::of(const Object *obj)
{
	static const NameKeyType key = NAMEKEY("RA3FlungUpdate");
	return obj ? static_cast<RA3FlungUpdate *>(obj->findUpdateModule(key)) : nullptr;
}

//-------------------------------------------------------------------------------------------------
void RA3FlungUpdate::launch(const Coord3D &to, Real speed)
{
	m_to = to;
	m_speed = speed > 0.1f ? speed : 0.1f;
	m_flying = TRUE;
	setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3FlungUpdate::update()
{
	Object *obj = getObject();
	if (!m_flying || obj->isEffectivelyDead())
		return UPDATE_SLEEP_FOREVER;
	const Coord3D &at = *obj->getPosition();
	const Real dx = m_to.x - at.x, dy = m_to.y - at.y, dz = m_to.z - at.z;
	const Real dist = sqrtf(dx * dx + dy * dy + dz * dz);
	if (dist <= m_speed)
	{
		obj->setPosition(&m_to);
		m_flying = FALSE;
		obj->kill();
		return UPDATE_SLEEP_FOREVER;
	}
	Coord3D next;
	next.x = at.x + dx / dist * m_speed;
	next.y = at.y + dy / dist * m_speed;
	next.z = at.z + dz / dist * m_speed;
	obj->setPosition(&next);
	obj->setOrientation(atan2f(dy, dx));
	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
void RA3FlungUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
//-------------------------------------------------------------------------------------------------
void RA3FlungUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	xfer->xferCoord3D( &m_to );
	xfer->xferReal( &m_speed );
	xfer->xferBool( &m_flying );
}

//-------------------------------------------------------------------------------------------------
void RA3FlungUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}

// ================================================================================================
// RA3BombardAreaUpdate
// ================================================================================================

//-------------------------------------------------------------------------------------------------
void RA3BombardAreaUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "Weapon", INI::parseAsciiString, nullptr, offsetof(RA3BombardAreaUpdateModuleData, m_weaponName) },
		{ "MaxShots", INI::parseInt, nullptr, offsetof(RA3BombardAreaUpdateModuleData, m_maxShots) },
		{ "DelayMin", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3BombardAreaUpdateModuleData, m_delayMin) },
		{ "DelayMax", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3BombardAreaUpdateModuleData, m_delayMax) },
		{ "SpreadMin", INI::parseReal, nullptr, offsetof(RA3BombardAreaUpdateModuleData, m_spreadMin) },
		{ "SpreadMax", INI::parseReal, nullptr, offsetof(RA3BombardAreaUpdateModuleData, m_spreadMax) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3BombardAreaUpdate::RA3BombardAreaUpdate( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData ),
	m_shots(0), m_nextFrame(0)
{
	m_nextFrame = TheGameLogic->getFrame() + nextDelay();
	setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
}

//-------------------------------------------------------------------------------------------------
RA3BombardAreaUpdate::~RA3BombardAreaUpdate()
{
}

//-------------------------------------------------------------------------------------------------
UnsignedInt RA3BombardAreaUpdate::nextDelay() const
{
	const RA3BombardAreaUpdateModuleData *d = getRA3BombardAreaUpdateModuleData();
	if (d->m_delayMax <= d->m_delayMin)
		return d->m_delayMin;
	return (UnsignedInt)GameLogicRandomValue((Int)d->m_delayMin, (Int)d->m_delayMax);
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3BombardAreaUpdate::update()
{
	const RA3BombardAreaUpdateModuleData *d = getRA3BombardAreaUpdateModuleData();
	Object *obj = getObject();
	if (obj->isEffectivelyDead() || m_shots >= d->m_maxShots)
		return UPDATE_SLEEP_FOREVER;
	const UnsignedInt now = TheGameLogic->getFrame();
	if (now < m_nextFrame)
		return UPDATE_SLEEP(m_nextFrame - now);
	const WeaponTemplate *w = TheWeaponStore ? TheWeaponStore->findWeaponTemplate(d->m_weaponName) : nullptr;
	if (w)
	{
		const Real angle = GameLogicRandomValueReal(0.0f, 2.0f * PI);
		const Real dist = d->m_spreadMax > d->m_spreadMin ? GameLogicRandomValueReal(d->m_spreadMin, d->m_spreadMax) : d->m_spreadMin;
		Coord3D at = *obj->getPosition();
		at.x += cosf(angle) * dist;
		at.y += sinf(angle) * dist;
		at.z = groundUnder(at);
		TheWeaponStore->createAndFireTempWeapon(w, obj, &at);
	}
	++m_shots;
	m_nextFrame = now + (nextDelay() ? nextDelay() : 1);
	return m_shots >= d->m_maxShots ? UPDATE_SLEEP_FOREVER : UPDATE_SLEEP(m_nextFrame - now);
}

//-------------------------------------------------------------------------------------------------
void RA3BombardAreaUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
//-------------------------------------------------------------------------------------------------
void RA3BombardAreaUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	xfer->xferInt( &m_shots );
	xfer->xferUnsignedInt( &m_nextFrame );
}

//-------------------------------------------------------------------------------------------------
void RA3BombardAreaUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}

// ================================================================================================
// RA3SuckUpObjectsUpdate
// ================================================================================================

//-------------------------------------------------------------------------------------------------
void RA3SuckUpObjectsUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "InitialDelay", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3SuckUpObjectsUpdateModuleData, m_initialDelay) },
		{ "Duration", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3SuckUpObjectsUpdateModuleData, m_duration) },
		{ "Radius", INI::parseReal, nullptr, offsetof(RA3SuckUpObjectsUpdateModuleData, m_radius) },
		{ "DeathHeight", INI::parseReal, nullptr, offsetof(RA3SuckUpObjectsUpdateModuleData, m_deathHeight) },
		{ "Filter", parseFilter, nullptr, offsetof(RA3SuckUpObjectsUpdateModuleData, m_filter) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3SuckUpObjectsUpdate::RA3SuckUpObjectsUpdate( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData )
{
	const RA3SuckUpObjectsUpdateModuleData *d = getRA3SuckUpObjectsUpdateModuleData();
	m_start = TheGameLogic->getFrame() + d->m_initialDelay;
	m_end = m_start + d->m_duration;
	setWakeFrame(getObject(), d->m_initialDelay ? UPDATE_SLEEP(d->m_initialDelay) : UPDATE_SLEEP_NONE);
}

//-------------------------------------------------------------------------------------------------
RA3SuckUpObjectsUpdate::~RA3SuckUpObjectsUpdate()
{
}

//-------------------------------------------------------------------------------------------------
void RA3SuckUpObjectsUpdate::release()
{
	for (ObjectID id : m_held)
		if (Object *o = TheGameLogic->findObjectByID(id))
		{
			o->clearDisabled(DISABLED_HELD);
			RA3WeaponStatuses::set(o, "LIFTED_INTO_AIR", FALSE);
			if (!o->isEffectivelyDead())
			{
				Coord3D pos = *o->getPosition();
				pos.z = groundUnder(pos);
				o->setPosition(&pos);
			}
		}
	m_held.clear();
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3SuckUpObjectsUpdate::update()
{
	const RA3SuckUpObjectsUpdateModuleData *d = getRA3SuckUpObjectsUpdateModuleData();
	Object *obj = getObject();
	const UnsignedInt now = TheGameLogic->getFrame();
	if (now < m_start)
		return UPDATE_SLEEP(m_start - now);
	if (obj->isEffectivelyDead() || now >= m_end)
	{
		release();
		return UPDATE_SLEEP_FOREVER;
	}
	// what comes within its reach is taken
	SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(obj, d->m_radius, FROM_BOUNDINGSPHERE_2D);
	MemoryPoolObjectHolder hold(iter);
	for (Object *o = iter->first(); o; o = iter->next())
	{
		if (o == obj || o->isEffectivelyDead() || hasHeld(m_held, o->getID()) || !d->m_filter.matches(o, obj))
			continue;
		m_held.push_back(o->getID());
		o->setDisabled(DISABLED_HELD);
		RA3WeaponStatuses::set(o, "LIFTED_INTO_AIR", TRUE);
		if (AIUpdateInterface *ai = o->getAI())
			ai->aiIdle(CMD_FROM_AI);
	}
	// up, so as to be at DeathHeight when it ends; there it dies
	const UnsignedInt left = m_end > now ? m_end - now : 1;
	for (size_t i = 0; i < m_held.size();)
	{
		Object *o = TheGameLogic->findObjectByID(m_held[i]);
		if (!o || o->isEffectivelyDead())
		{
			if (o)
			{
				o->clearDisabled(DISABLED_HELD);
				RA3WeaponStatuses::set(o, "LIFTED_INTO_AIR", FALSE);
			}
			m_held.erase(m_held.begin() + i);
			continue;
		}
		Coord3D pos = *o->getPosition();
		const Real top = groundUnder(pos) + d->m_deathHeight;
		pos.z += (top - pos.z) / (Real)left;
		o->setPosition(&pos);
		if (pos.z >= top - 1.0f)
		{
			o->kill();
			m_held.erase(m_held.begin() + i);
			continue;
		}
		++i;
	}
	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
void RA3SuckUpObjectsUpdate::onDelete()
{
	release();
	UpdateModule::onDelete();
}

//-------------------------------------------------------------------------------------------------
void RA3SuckUpObjectsUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
//-------------------------------------------------------------------------------------------------
void RA3SuckUpObjectsUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	xfer->xferUnsignedInt( &m_start );
	xfer->xferUnsignedInt( &m_end );
	UnsignedShort n = (UnsignedShort)m_held.size();
	xfer->xferUnsignedShort( &n );
	if (xfer->getXferMode() == XFER_LOAD)
		m_held.resize(n);
	for (ObjectID &id : m_held)
		xfer->xferObjectID( &id );
}

//-------------------------------------------------------------------------------------------------
void RA3SuckUpObjectsUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}

// ================================================================================================
// RA3SqueezeFlingUpdate
// ================================================================================================

//-------------------------------------------------------------------------------------------------
void RA3SqueezeFlingUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "DelayBetweenVictims", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3SqueezeFlingUpdateModuleData, m_delayBetweenVictims) },
		{ "EffectDistance", INI::parseReal, nullptr, offsetof(RA3SqueezeFlingUpdateModuleData, m_effectDistance) },
		{ "GatherAcceleration", INI::parseReal, nullptr, offsetof(RA3SqueezeFlingUpdateModuleData, m_gatherAcceleration) },
		{ "HeightOffGround", INI::parseReal, nullptr, offsetof(RA3SqueezeFlingUpdateModuleData, m_heightOffGround) },
		{ "Filter", parseFilter, nullptr, offsetof(RA3SqueezeFlingUpdateModuleData, m_filter) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3SqueezeFlingUpdate::RA3SqueezeFlingUpdate( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData ),
	m_nextVictim(0)
{
	setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
}

//-------------------------------------------------------------------------------------------------
RA3SqueezeFlingUpdate::~RA3SqueezeFlingUpdate()
{
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3SqueezeFlingUpdate::update()
{
	const RA3SqueezeFlingUpdateModuleData *d = getRA3SqueezeFlingUpdateModuleData();
	Object *obj = getObject();
	const UnsignedInt now = TheGameLogic->getFrame();
	if (obj->isEffectivelyDead())
	{
		onDelete();
		return UPDATE_SLEEP_FOREVER;
	}
	// the next one: the nearest it takes that it has not got (a structure stays where it is)
	if (now >= m_nextVictim)
	{
		SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(obj, d->m_effectDistance, FROM_BOUNDINGSPHERE_2D,
		                                                                       nullptr, ITER_SORTED_NEAR_TO_FAR);
		MemoryPoolObjectHolder hold(iter);
		for (Object *o = iter->first(); o; o = iter->next())
		{
			if (o == obj || o->isEffectivelyDead() || o->isKindOf(KINDOF_STRUCTURE) || !d->m_filter.matches(o, obj))
				continue;
			Bool have = FALSE;
			for (const Victim &v : m_victims)
				have |= v.id == o->getID();
			if (have)
				continue;
			Victim v;
			v.id = o->getID();
			m_victims.push_back(v);
			o->setDisabled(DISABLED_HELD);
			if (AIUpdateInterface *ai = o->getAI())
				ai->aiIdle(CMD_FROM_AI);
			m_nextVictim = now + (d->m_delayBetweenVictims ? d->m_delayBetweenVictims : 1);
			break;
		}
	}
	// drawn in, faster and faster, to the middle, where it is crushed
	Coord3D middle = *obj->getPosition();
	middle.z = groundUnder(middle) + d->m_heightOffGround;
	for (size_t i = 0; i < m_victims.size();)
	{
		Victim &v = m_victims[i];
		Object *o = TheGameLogic->findObjectByID(v.id);
		if (!o || o->isEffectivelyDead())
		{
			if (o)
				o->clearDisabled(DISABLED_HELD);
			m_victims.erase(m_victims.begin() + i);
			continue;
		}
		v.speed += d->m_gatherAcceleration;
		Coord3D pos = *o->getPosition();
		const Real dx = middle.x - pos.x, dy = middle.y - pos.y, dz = middle.z - pos.z;
		const Real dist = sqrtf(dx * dx + dy * dy + dz * dz);
		if (dist <= v.speed)
		{
			// crushed in the middle; what is left of it (a slow death) lies on the ground under it
			o->setPosition(&middle);
			o->clearDisabled(DISABLED_HELD);
			o->kill();
			if (!o->isDestroyed())
			{
				Coord3D down = middle;
				down.z = groundUnder(middle);
				o->setPosition(&down);
			}
			m_victims.erase(m_victims.begin() + i);
			continue;
		}
		pos.x += dx / dist * v.speed;
		pos.y += dy / dist * v.speed;
		pos.z += dz / dist * v.speed;
		o->setPosition(&pos);
		++i;
	}
	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
void RA3SqueezeFlingUpdate::onDelete()
{
	// what it held when it went away falls
	for (const Victim &v : m_victims)
		if (Object *o = TheGameLogic->findObjectByID(v.id))
		{
			o->clearDisabled(DISABLED_HELD);
			if (!o->isEffectivelyDead())
			{
				Coord3D pos = *o->getPosition();
				pos.z = groundUnder(pos);
				o->setPosition(&pos);
			}
		}
	m_victims.clear();
	UpdateModule::onDelete();
}

//-------------------------------------------------------------------------------------------------
void RA3SqueezeFlingUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
//-------------------------------------------------------------------------------------------------
void RA3SqueezeFlingUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	xfer->xferUnsignedInt( &m_nextVictim );
	UnsignedShort n = (UnsignedShort)m_victims.size();
	xfer->xferUnsignedShort( &n );
	if (xfer->getXferMode() == XFER_LOAD)
		m_victims.resize(n);
	for (Victim &v : m_victims)
	{
		xfer->xferObjectID( &v.id );
		xfer->xferReal( &v.speed );
	}
}

//-------------------------------------------------------------------------------------------------
void RA3SqueezeFlingUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}

// ================================================================================================
// RA3DestroyObjectsUpdate
// ================================================================================================

//-------------------------------------------------------------------------------------------------
void RA3DestroyObjectsUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "Radius", INI::parseReal, nullptr, offsetof(RA3DestroyObjectsUpdateModuleData, m_radius) },
		{ "Filter", parseFilter, nullptr, offsetof(RA3DestroyObjectsUpdateModuleData, m_filter) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3DestroyObjectsUpdate::RA3DestroyObjectsUpdate( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData )
{
	setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
}

//-------------------------------------------------------------------------------------------------
RA3DestroyObjectsUpdate::~RA3DestroyObjectsUpdate()
{
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3DestroyObjectsUpdate::update()
{
	const RA3DestroyObjectsUpdateModuleData *d = getRA3DestroyObjectsUpdateModuleData();
	Object *obj = getObject();
	SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(obj, d->m_radius, FROM_BOUNDINGSPHERE_2D);
	MemoryPoolObjectHolder hold(iter);
	for (Object *o = iter->first(); o; o = iter->next())
		if (o != obj && !o->isDestroyed() && d->m_filter.matches(o, obj))
			TheGameLogic->destroyObject(o);
	return UPDATE_SLEEP_FOREVER;
}

//-------------------------------------------------------------------------------------------------
void RA3DestroyObjectsUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
//-------------------------------------------------------------------------------------------------
void RA3DestroyObjectsUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3DestroyObjectsUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
