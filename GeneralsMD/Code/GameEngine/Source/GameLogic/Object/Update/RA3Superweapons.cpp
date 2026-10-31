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

// RA3Superweapons.cpp -- what the superweapons put on the map (RA3Superweapons.h, R6.8)

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine


#include "Common/NameKeyGenerator.h"
#include "Common/SpecialPower.h"
#include "Common/Xfer.h"
#include "GameLogic/Damage.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3AttributeModifierPool.h"
#include "GameLogic/Module/RA3Superweapons.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Module/SpecialPowerModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameClient/FXList.h"
#include "GameLogic/TerrainLogic.h"

#include <algorithm>
#include <cmath>
#include <map>
#include "GameLogic/RA3Orders.h"	// (S2) commands to units go through here

namespace
{
void parseFilter(INI *ini, void *, void *store, const void *)
{
	static_cast<WeaponObjectFilter *>(store)->parse(ini);
}

Real distance2D(const Coord3D &a, const Coord3D &b)
{
	const Real dx = a.x - b.x, dy = a.y - b.y;
	return sqrtf(dx * dx + dy * dy);
}

/// the domes up now (RA3EncloseUpdate), in the order they came
std::vector<ObjectID> s_domes;

/// (R6.8 (3)) the cells of a group of slots x slots x slots (RA3GatherEjectUpdate), in cell units from its middle, the
/// nearest first (in order, the same each time)
const std::vector<Coord3D> &groupCells(Int slots)
{
	static std::map<Int, std::vector<Coord3D> > cache;
	std::vector<Coord3D> &cells = cache[slots];
	if (cells.empty())
	{
		const Real half = (slots - 1) * 0.5f;
		for (Int z = 0; z < slots; ++z)
			for (Int y = 0; y < slots; ++y)
				for (Int x = 0; x < slots; ++x)
				{
					Coord3D c;
					c.x = x - half;
					c.y = y - half;
					c.z = z - half;
					cells.push_back(c);
				}
		std::stable_sort(cells.begin(), cells.end(), [](const Coord3D &a, const Coord3D &b)
		{
			return a.x * a.x + a.y * a.y + a.z * a.z < b.x * b.x + b.y * b.y + b.z * b.z;
		});
	}
	return cells;
}
} // namespace

// ================================================================================================
// RA3AttributeModifierAuraUpdate
// ================================================================================================

//-------------------------------------------------------------------------------------------------
void RA3AttributeModifierAuraUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "Modifier", INI::parseAsciiString, nullptr, offsetof(RA3AttributeModifierAuraUpdateModuleData, m_modifier) },
		{ "RefreshDelay", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3AttributeModifierAuraUpdateModuleData, m_refreshDelay) },
		{ "Range", INI::parseReal, nullptr, offsetof(RA3AttributeModifierAuraUpdateModuleData, m_range) },
		{ "Filter", parseFilter, nullptr, offsetof(RA3AttributeModifierAuraUpdateModuleData, m_filter) },
		{ "AllowSelf", INI::parseBool, nullptr, offsetof(RA3AttributeModifierAuraUpdateModuleData, m_allowSelf) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3AttributeModifierAuraUpdate::RA3AttributeModifierAuraUpdate( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData )
{
	setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
}

//-------------------------------------------------------------------------------------------------
RA3AttributeModifierAuraUpdate::~RA3AttributeModifierAuraUpdate()
{
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3AttributeModifierAuraUpdate::update()
{
	const RA3AttributeModifierAuraUpdateModuleData *d = getRA3AttributeModifierAuraUpdateModuleData();
	Object *obj = getObject();
	if (obj->isEffectivelyDead())
		return UPDATE_SLEEP_FOREVER;
	SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(obj, d->m_range, FROM_CENTER_2D);
	MemoryPoolObjectHolder hold(iter);
	for (Object *o = iter->first(); o; o = iter->next())
	{
		if ((o == obj && !d->m_allowSelf) || o->isEffectivelyDead())
			continue;
		if (d->m_filter.isSet() && !d->m_filter.matches(o, obj))
			continue;
		if (RA3AttributeModifierPool *pool = RA3AttributeModifierPool::of(o))
			pool->add(d->m_modifier);
	}
	return UPDATE_SLEEP(d->m_refreshDelay ? d->m_refreshDelay : 1);
}

//-------------------------------------------------------------------------------------------------
void RA3AttributeModifierAuraUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
//-------------------------------------------------------------------------------------------------
void RA3AttributeModifierAuraUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3AttributeModifierAuraUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}

// ================================================================================================
// RA3GatherEjectUpdate
// ================================================================================================

//-------------------------------------------------------------------------------------------------
void RA3GatherEjectUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "Lifetime", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3GatherEjectUpdateModuleData, m_lifetime) },
		{ "Slots", INI::parseInt, nullptr, offsetof(RA3GatherEjectUpdateModuleData, m_slots) },
		{ "ScanTime", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3GatherEjectUpdateModuleData, m_scanTime) },
		{ "HeightOffGround", INI::parseReal, nullptr, offsetof(RA3GatherEjectUpdateModuleData, m_heightOffGround) },
		{ "EffectDistance", INI::parseReal, nullptr, offsetof(RA3GatherEjectUpdateModuleData, m_effectDistance) },
		{ "LiftOffGroundDistance", INI::parseReal, nullptr, offsetof(RA3GatherEjectUpdateModuleData, m_liftOffGroundDistance) },
		{ "GatherAcceleration", INI::parseReal, nullptr, offsetof(RA3GatherEjectUpdateModuleData, m_gatherAcceleration) },
		{ "RotationSpeed", INI::parseCoord3D, nullptr, offsetof(RA3GatherEjectUpdateModuleData, m_rotationSpeed) },
		{ "UnitSpacing", INI::parseCoord3D, nullptr, offsetof(RA3GatherEjectUpdateModuleData, m_unitSpacing) },
		{ "Filter", parseFilter, nullptr, offsetof(RA3GatherEjectUpdateModuleData, m_filter) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3GatherEjectUpdate::RA3GatherEjectUpdate( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData ),
	m_end(0), m_nextScan(0)
{
	const RA3GatherEjectUpdateModuleData *d = getRA3GatherEjectUpdateModuleData();
	m_end = TheGameLogic->getFrame() + (d->m_lifetime ? d->m_lifetime : 1);
	setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
}

//-------------------------------------------------------------------------------------------------
RA3GatherEjectUpdate::~RA3GatherEjectUpdate()
{
}

//-------------------------------------------------------------------------------------------------
/** The group crushed (crush: what was lifted into it dies), the others let go; what is left drops where it is */
//-------------------------------------------------------------------------------------------------
void RA3GatherEjectUpdate::release(Bool crush)
{
	const std::vector<Held> held = m_held;
	m_held.clear();
	for (const Held &h : held)
		if (Object *o = TheGameLogic->findObjectByID(h.id))
		{
			o->clearDisabled(DISABLED_HELD);
			RA3WeaponStatuses::set(o, "LIFTED_INTO_AIR", FALSE);
			if (crush && h.lifted && !o->isEffectivelyDead())
				o->kill();
			if (!o->isDestroyed())
			{
				Coord3D pos = *o->getPosition();
				pos.z = TheTerrainLogic->getGroundHeight(pos.x, pos.y);
				o->setPosition(&pos);
			}
		}
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3GatherEjectUpdate::update()
{
	const RA3GatherEjectUpdateModuleData *d = getRA3GatherEjectUpdateModuleData();
	Object *obj = getObject();
	const UnsignedInt now = TheGameLogic->getFrame();
	if (now >= m_end || obj->isEffectivelyDead())
	{
		// its time is up: the group crushed, the others let go, it goes
		release(TRUE);
		if (!obj->isEffectivelyDead())
			TheGameLogic->destroyObject(obj);
		return UPDATE_SLEEP_FOREVER;
	}
	const std::vector<Coord3D> &cells = groupCells(std::max(1, std::min(d->m_slots, 10)));
	// the next ones, while it has room for them
	if (now >= m_nextScan)
	{
		m_nextScan = now + (d->m_scanTime ? d->m_scanTime : 1);
		if (m_held.size() < cells.size())
		{
			SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(obj, d->m_effectDistance, FROM_CENTER_2D,
			                                                                       nullptr, ITER_SORTED_NEAR_TO_FAR);
			MemoryPoolObjectHolder hold(iter);
			for (Object *o = iter->first(); o && m_held.size() < cells.size(); o = iter->next())
			{
				if (o == obj || o->isEffectivelyDead() || o->isKindOf(KINDOF_STRUCTURE) || o->testStatus(OBJECT_STATUS_MASKED))
					continue;
				if (d->m_filter.isSet() && !d->m_filter.matches(o, obj))
					continue;
				if (RA3WeaponStatuses::isOn(o, "LIFTED_INTO_AIR") || o->isDisabledByType(DISABLED_HELD))
					continue;
				// the nearest free cell
				Int cell = 0;
				for (; cell < (Int)cells.size(); ++cell)
				{
					Bool taken = FALSE;
					for (const Held &other : m_held)
						if (other.cell == cell)
							taken = TRUE;
					if (!taken)
						break;
				}
				Held h;
				h.id = o->getID();
				h.cell = cell;
				m_held.push_back(h);
				o->setDisabled(DISABLED_HELD);
				if (AIUpdateInterface *ai = o->getAI())
					RA3Orders::aiIdle(ai, RA3Orders::ORIGIN_POWER, CMD_FROM_AI);
			}
		}
	}
	// the group's middle, and how far it has turned
	Coord3D middle = *obj->getPosition();
	middle.z = TheTerrainLogic->getGroundHeight(middle.x, middle.y) + d->m_heightOffGround;
	const Real t = (Real)(now + (d->m_lifetime ? d->m_lifetime : 1) - m_end);
	const Real ax = d->m_rotationSpeed.x * t, ay = d->m_rotationSpeed.y * t, az = d->m_rotationSpeed.z * t;
	const Real cx = Cos(ax), sx = Sin(ax), cy = Cos(ay), sy = Sin(ay), cz = Cos(az), sz = Sin(az);
	for (size_t i = 0; i < m_held.size();)
	{
		Held &h = m_held[i];
		Object *o = TheGameLogic->findObjectByID(h.id);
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
		h.speed += d->m_gatherAcceleration;
		Coord3D pos = *o->getPosition();
		const Real gx = middle.x - pos.x, gy = middle.y - pos.y;
		const Real ground = sqrtf(gx * gx + gy * gy);
		if (!h.lifted && ground > d->m_liftOffGroundDistance)
		{
			// dragged along the ground
			const Real step = std::min(h.speed, ground - d->m_liftOffGroundDistance + 0.01f);
			pos.x += gx / ground * step;
			pos.y += gy / ground * step;
			pos.z = TheTerrainLogic->getGroundHeight(pos.x, pos.y);
			o->setPosition(&pos);
			++i;
			continue;
		}
		if (!h.lifted)
		{
			h.lifted = TRUE;
			RA3WeaponStatuses::set(o, "LIFTED_INTO_AIR", TRUE);
		}
		// up into its cell, turning with the group (about x, then y, then z)
		const Coord3D &c = cells[h.cell < (Int)cells.size() ? h.cell : 0];
		const Real ox = c.x * d->m_unitSpacing.x, oy0 = c.y * d->m_unitSpacing.y, oz0 = c.z * d->m_unitSpacing.z;
		const Real oy = oy0 * cx - oz0 * sx, oz1 = oy0 * sx + oz0 * cx;
		const Real ox1 = ox * cy + oz1 * sy, oz = -ox * sy + oz1 * cy;
		Coord3D target;
		target.x = middle.x + ox1 * cz - oy * sz;
		target.y = middle.y + ox1 * sz + oy * cz;
		target.z = middle.z + oz;
		const Real dx = target.x - pos.x, dy = target.y - pos.y, dz = target.z - pos.z;
		const Real dist = sqrtf(dx * dx + dy * dy + dz * dz);
		if (dist <= h.speed)
			pos = target;
		else
		{
			pos.x += dx / dist * h.speed;
			pos.y += dy / dist * h.speed;
			pos.z += dz / dist * h.speed;
		}
		o->setPosition(&pos);
		++i;
	}
	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
void RA3GatherEjectUpdate::onDelete()
{
	release(FALSE);
	UpdateModule::onDelete();
}

//-------------------------------------------------------------------------------------------------
void RA3GatherEjectUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version
	* 2: (R6.8 (3)) each one's cell, and whether it is lifted */
//-------------------------------------------------------------------------------------------------
void RA3GatherEjectUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 2;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	xfer->xferUnsignedInt( &m_end );
	xfer->xferUnsignedInt( &m_nextScan );
	UnsignedShort n = (UnsignedShort)m_held.size();
	xfer->xferUnsignedShort( &n );
	if (xfer->getXferMode() == XFER_LOAD)
		m_held.resize(n);
	for (Held &h : m_held)
	{
		xfer->xferObjectID( &h.id );
		xfer->xferReal( &h.speed );
		if (version >= 2)
		{
			xfer->xferInt( &h.cell );
			xfer->xferBool( &h.lifted );
		}
	}
}

//-------------------------------------------------------------------------------------------------
void RA3GatherEjectUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}

// ================================================================================================
// RA3EncloseUpdate
// ================================================================================================

//-------------------------------------------------------------------------------------------------
void RA3EncloseUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "Radius", INI::parseReal, nullptr, offsetof(RA3EncloseUpdateModuleData, m_radius) },
		{ "HitFX", INI::parseFXList, nullptr, offsetof(RA3EncloseUpdateModuleData, m_hitFX) },
		{ "Filter", parseFilter, nullptr, offsetof(RA3EncloseUpdateModuleData, m_filter) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3EncloseUpdate::RA3EncloseUpdate( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData )
{
	// (it counts itself in on its first update: its object has its id by then)
	setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
}

//-------------------------------------------------------------------------------------------------
RA3EncloseUpdate::~RA3EncloseUpdate()
{
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3EncloseUpdate::update()
{
	const ObjectID id = getObject()->getID();
	if (std::find(s_domes.begin(), s_domes.end(), id) == s_domes.end())
		s_domes.push_back(id);
	return UPDATE_SLEEP_FOREVER;
}

//-------------------------------------------------------------------------------------------------
void RA3EncloseUpdate::onDelete()
{
	const ObjectID id = getObject()->getID();
	s_domes.erase(std::remove(s_domes.begin(), s_domes.end(), id), s_domes.end());
	UpdateModule::onDelete();
}

//-------------------------------------------------------------------------------------------------
Bool RA3EncloseUpdate::encloses(const Object *obj)
{
	if (s_domes.empty() || !obj)
		return FALSE;
	static const NameKeyType key = NAMEKEY("RA3EncloseUpdate");
	for (ObjectID id : s_domes)
	{
		const Object *dome = TheGameLogic->findObjectByID(id);
		const RA3EncloseUpdate *e = dome && dome != obj && !dome->isEffectivelyDead() ? static_cast<const RA3EncloseUpdate *>(dome->findUpdateModule(key)) : nullptr;
		if (!e)
			continue;
		const RA3EncloseUpdateModuleData *d = e->getRA3EncloseUpdateModuleData();
		if (d->m_filter.isSet() && !d->m_filter.matches(obj, dome))
			continue;
		if (distance2D(*obj->getPosition(), *dome->getPosition()) <= d->m_radius)
			return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3EncloseUpdate::blocks(const Object *victim, const DamageInfo *damage)
{
	if (s_domes.empty() || !victim || !damage || damage->in.m_amount <= 0.0f)
		return FALSE;
	const Object *source = TheGameLogic->findObjectByID(damage->in.m_sourceID);
	if (!source || source == victim)
		return FALSE;
	static const NameKeyType key = NAMEKEY("RA3EncloseUpdate");
	for (ObjectID id : s_domes)
	{
		const Object *dome = TheGameLogic->findObjectByID(id);
		const RA3EncloseUpdate *e = dome && !dome->isEffectivelyDead() ? static_cast<const RA3EncloseUpdate *>(dome->findUpdateModule(key)) : nullptr;
		if (!e)
			continue;
		const RA3EncloseUpdateModuleData *d = e->getRA3EncloseUpdateModuleData();
		if (d->m_filter.isSet() && !d->m_filter.matches(victim, dome))
			continue;
		const Bool victimIn = distance2D(*victim->getPosition(), *dome->getPosition()) <= d->m_radius;
		const Bool sourceIn = distance2D(*source->getPosition(), *dome->getPosition()) <= d->m_radius;
		if (victimIn != sourceIn)
		{
			// (R6.8 (3)) where it stops: on the dome, towards the one outside
			if (d->m_hitFX)
			{
				const Coord3D &out = victimIn ? *source->getPosition() : *victim->getPosition();
				const Coord3D &mid = *dome->getPosition();
				const Real len = distance2D(out, mid);
				Coord3D at = mid;
				if (len > 0.1f)
				{
					at.x += (out.x - mid.x) / len * d->m_radius;
					at.y += (out.y - mid.y) / len * d->m_radius;
				}
				at.z = TheTerrainLogic->getGroundHeight(at.x, at.y);
				FXList::doFXPos(d->m_hitFX, &at);
			}
			return TRUE;
		}
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
void RA3EncloseUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
//-------------------------------------------------------------------------------------------------
void RA3EncloseUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3EncloseUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
	const ObjectID id = getObject()->getID();
	if (std::find(s_domes.begin(), s_domes.end(), id) == s_domes.end())
		s_domes.push_back(id);
}

// ================================================================================================
// RA3MonitorSpecialPowerTimerUpdate
// ================================================================================================

//-------------------------------------------------------------------------------------------------
void RA3MonitorSpecialPowerTimerUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "SpecialPowerTemplate", INI::parseSpecialPowerTemplate, nullptr, offsetof(RA3MonitorSpecialPowerTimerUpdateModuleData, m_specialPower) },
		{ "ReadyCondition", ModelConditionFlags::parseFromINI, nullptr, offsetof(RA3MonitorSpecialPowerTimerUpdateModuleData, m_readyCondition) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3MonitorSpecialPowerTimerUpdate::RA3MonitorSpecialPowerTimerUpdate( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData ),
	m_ready(FALSE)
{
	setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
}

//-------------------------------------------------------------------------------------------------
RA3MonitorSpecialPowerTimerUpdate::~RA3MonitorSpecialPowerTimerUpdate()
{
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3MonitorSpecialPowerTimerUpdate::update()
{
	const RA3MonitorSpecialPowerTimerUpdateModuleData *d = getRA3MonitorSpecialPowerTimerUpdateModuleData();
	Object *obj = getObject();
	if (obj->isEffectivelyDead() || !d->m_specialPower)
		return UPDATE_SLEEP_FOREVER;
	const SpecialPowerModuleInterface *sp = obj->getSpecialPowerModule(d->m_specialPower);
	const Bool ready = sp && sp->isReady() && !obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION);
	if (ready != m_ready)
	{
		m_ready = ready;
		if (ready)
			obj->setModelConditionFlags(d->m_readyCondition);
		else
			obj->clearModelConditionFlags(d->m_readyCondition);
	}
	return UPDATE_SLEEP(3);
}

//-------------------------------------------------------------------------------------------------
void RA3MonitorSpecialPowerTimerUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
//-------------------------------------------------------------------------------------------------
void RA3MonitorSpecialPowerTimerUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	xfer->xferBool( &m_ready );
}

//-------------------------------------------------------------------------------------------------
void RA3MonitorSpecialPowerTimerUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
