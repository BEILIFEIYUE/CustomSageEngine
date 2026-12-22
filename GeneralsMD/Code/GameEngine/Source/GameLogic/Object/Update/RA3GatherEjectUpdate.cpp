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

#include "PreRTS.h"

#include "GameLogic/Module/RA3GatherEjectUpdate.h"
#include "Common/GlobalData.h"	// (rules 4, E101 11-30, the garrison aura package)
#include "Common/LogicSwitch.h"
#include "Common/RA3GlobalSettings1C.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/RA3AttachUpdate.h"
#include "Common/NameKeyGenerator.h"
#include "Common/SpecialPower.h"
#include "Common/Xfer.h"
#include "GameLogic/Damage.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3AttributeModifierPool.h"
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
				if (Pathfinder::ra3LandingSurfaceKillOn())
				{
					Real waterZ = 0.0f;
					if (TheTerrainLogic->isUnderwater(pos.x, pos.y, &waterZ) && waterZ > pos.z)
						pos.z = waterZ;
				}
				o->setPosition(&pos);
				// OpenCNC (rules 4, IDA displacement package 1: 0x7700B0 / 0x7B8C30 -> 0x757840 -> 0x7BA340 -> 0x70CEB0, E1 + E2)
				if (TheAI && !o->isEffectivelyDead())
					TheAI->pathfinder()->ra3CheckLandingSurfaceOrKill(o, getObject()->getID(), TRUE);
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
