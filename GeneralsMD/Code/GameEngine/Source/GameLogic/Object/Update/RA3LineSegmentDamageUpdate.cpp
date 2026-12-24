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

#define DEFINE_DAMAGE_NAMES
#define DEFINE_DEATH_NAMES

#include "GameLogic/Module/RA3LineSegmentDamageUpdate.h"
#include "Common/LogicSwitch.h"
#include "Common/NameKeyGenerator.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameClient/RA3FXList/SageFXList.h"
#include "GameLogic/Damage.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/LogicRandomValue.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/RA3BezierProjectileUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"
#include <cmath>
#include <cstdio>	// OpenCNC (rules 4, E203 12-07, 8c BOMBARD_DRAW) its [drawenter] log
#include <set>
#include "WWMath/DetMath.h"	// OpenCNC (M1): the logic's transcendental functions
#include "GameLogic/RA3Orders.h"	// (S2) commands to units go through here
#include "Common/GlobalData.h"	// OpenCNC (rules 4, E146 12-04) the curve's switch
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/RA3ShapeTest.h"	// OpenCNC (rules 4, E212 12-08, 9-5) the chooser's SPHERE
#include "Common/StateMachine.h"	// OpenCNC (rules 4, E224 12-11, L1 SQUEEZE_KILL) the victim's machine reset when it is let go
#include "Common/ThingFactory.h"	// (E224) the arm objects
#include "GameLogic/Locomotor.h"	// (E224) the pull's speed factor
#include <algorithm>	// (E224) the waiting list's sort
#include "Common/Player.h"	// OpenCNC (rules 4, E241 12-13, BOMBARD_PLAYER_STORE) the player's store
#include "Common/GameState.h"	// OpenCNC (rules 4, E257 12-14, STORE_CONSUME) no store taken while a save is loaded
#include "GameLogic/Module/RA3AttachUpdate.h"	// (E257, SUCK_DESTROY) what is attached to a lifted object goes with it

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

/// OpenCNC (rules 4, E236 12-12, the third cycle's L5 9-4 HEIGHT_DIE_AFTER_STEP: t50e G / BB = R50T-8 / R50T-9, E3) rules 4 and
/// GGC_RA3_HEIGHT_DIE_AFTER_STEP_OLD not 1 (asked only under HEIGHT_DIE's descent)
Bool ra3HdAfterStepOn()
{
	if (!TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_HEIGHT_DIE_AFTER_STEP_OLD");
	return !(old != nullptr && old[0] == '1');
}

/// OpenCNC (rules 4, E236 12-12, L5 9-4 HEIGHT_DIE_TOP: R50-20 (1) = R50D-45, 985C70 E1) rules 4 and GGC_RA3_HEIGHT_DIE_TOP_OLD not 1 (asked
/// only under HEIGHT_DIE)
Bool ra3HdTopOn()
{
	if (!TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_HEIGHT_DIE_TOP_OLD");
	return !(old != nullptr && old[0] == '1');
}

/// OpenCNC (rules 4, E236 12-12, L5 9-4 HEIGHT_DIE_CIRCLE: R50-20 (1) = R50D-45, E2) rules 4 and GGC_RA3_HEIGHT_DIE_CIRCLE_OLD not 1 (asked
/// only under HEIGHT_DIE)
Bool ra3HdCircleOn()
{
	if (!TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_HEIGHT_DIE_CIRCLE_OLD");
	return !(old != nullptr && old[0] == '1');
}
} // namespace

// ================================================================================================
// RA3LineSegmentDamageUpdate (R6.10 (2))
// ================================================================================================

namespace
{
void parseDamageTypeName(INI *ini, void *, void *store, const void *)
{
	const Int bit = DamageTypeFlags::getSingleBitFromName(ini->getNextToken());
	if (bit >= 0)
		*static_cast<DamageType *>(store) = (DamageType)bit;
}

/// the distance (2D) from p to the segment a-b
Real distanceToSegment(const Coord3D &p, const Coord3D &a, const Coord3D &b)
{
	const Real abx = b.x - a.x, aby = b.y - a.y;
	const Real len2 = abx * abx + aby * aby;
	Real t = len2 > 0 ? ((p.x - a.x) * abx + (p.y - a.y) * aby) / len2 : 0.0f;
	t = t < 0 ? 0 : t > 1 ? 1 : t;
	const Real dx = a.x + abx * t - p.x, dy = a.y + aby * t - p.y;
	return sqrtf(dx * dx + dy * dy);
}
} // namespace

//-------------------------------------------------------------------------------------------------
void RA3LineSegmentDamageUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "NodeLifetime", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3LineSegmentDamageUpdateModuleData, m_nodeLifetime) },
		{ "DamageInterval", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3LineSegmentDamageUpdateModuleData, m_damageInterval) },
		{ "Distance", INI::parseReal, nullptr, offsetof(RA3LineSegmentDamageUpdateModuleData, m_distance) },
		{ "Damage", INI::parseReal, nullptr, offsetof(RA3LineSegmentDamageUpdateModuleData, m_damage) },
		{ "DamageType", parseDamageTypeName, nullptr, offsetof(RA3LineSegmentDamageUpdateModuleData, m_damageType) },
		{ "DeathType", INI::parseIndexList, TheDeathNames, offsetof(RA3LineSegmentDamageUpdateModuleData, m_deathType) },
		{ "Tolerance", INI::parseReal, nullptr, offsetof(RA3LineSegmentDamageUpdateModuleData, m_tolerance) },
		{ "MaxHeight", INI::parseReal, nullptr, offsetof(RA3LineSegmentDamageUpdateModuleData, m_maxHeight) },
		{ "ForbiddenDamageStatus", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3LineSegmentDamageUpdateModuleData, m_forbiddenDamageStatus) },
		{ "RequiredStatus", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3LineSegmentDamageUpdateModuleData, m_requiredStatus) },
		{ "Filter", parseFilter, nullptr, offsetof(RA3LineSegmentDamageUpdateModuleData, m_filter) },
		{ "NodeFX", SageFXListStore::parseRA3FXList, nullptr, offsetof(RA3LineSegmentDamageUpdateModuleData, m_nodeFX) },
		{ "Weapon", INI::parseWeaponTemplate, nullptr, offsetof(RA3LineSegmentDamageUpdateModuleData, m_weapon) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3LineSegmentDamageUpdate::RA3LineSegmentDamageUpdate( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData ),
	m_nextDamage(0)
{
	setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
}

//-------------------------------------------------------------------------------------------------
RA3LineSegmentDamageUpdate::~RA3LineSegmentDamageUpdate()
{
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3LineSegmentDamageUpdate::update()
{
	const RA3LineSegmentDamageUpdateModuleData *d = getRA3LineSegmentDamageUpdateModuleData();
	Object *obj = getObject();
	const UnsignedInt now = TheGameLogic->getFrame();
	// a new node: while it may leave them (its statuses, on the ground), every Distance
	Bool may = !obj->isEffectivelyDead();
	for (const AsciiString &st : d->m_requiredStatus)
		if (!RA3WeaponStatuses::isOn(obj, st.str()))
			may = FALSE;
	const Coord3D *pos = obj->getPosition();
	if (may && pos->z - groundUnder(*pos) <= d->m_maxHeight + 0.01f)
	{
		const Coord3D *last = m_nodes.empty() ? nullptr : &m_nodes.back().pos;
		const Real dx = last ? pos->x - last->x : 0.0f, dy = last ? pos->y - last->y : 0.0f;
		if (!last || dx * dx + dy * dy >= d->m_distance * d->m_distance)
		{
			Node n;
			n.pos = *pos;
			n.until = now + d->m_nodeLifetime;
			m_nodes.push_back(n);
			SageFXList::doFXPos(d->m_nodeFX, pos);
		}
	}
	// the old ones go
	size_t gone = 0;
	while (gone < m_nodes.size() && m_nodes[gone].until <= now)
		++gone;
	if (gone > 0)
		m_nodes.erase(m_nodes.begin(), m_nodes.begin() + gone);
	if (!m_nodes.empty() && now >= m_nextDamage)
	{
		hurt();
		m_nextDamage = now + (d->m_damageInterval > 0 ? d->m_damageInterval : 1);
	}
	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
void RA3LineSegmentDamageUpdate::hurt()
{
	const RA3LineSegmentDamageUpdateModuleData *d = getRA3LineSegmentDamageUpdateModuleData();
	Object *obj = getObject();
	const Bool weaponOld = GGC_LOGIC_ENV("GGC_RAU_LINESEG_WEAPON_OLD") != nullptr && GGC_LOGIC_ENV("GGC_RAU_LINESEG_WEAPON_OLD")[0] == '1';
	const WeaponTemplate *wt = !weaponOld ? d->m_weapon : nullptr;
	if (wt == nullptr && d->m_damage <= 0)
		return;
	// who is on the line (each once), in the order the partition gives them, segment by segment
	std::set<ObjectID> done;
	std::vector<Object *> victims;
	const size_t segments = m_nodes.size() > 1 ? m_nodes.size() - 1 : 1;
	for (size_t i = 0; i < segments; ++i)
	{
		const Coord3D &a = m_nodes[i].pos;
		const Coord3D &b = m_nodes.size() > 1 ? m_nodes[i + 1].pos : m_nodes[i].pos;
		Coord3D mid;
		mid.x = (a.x + b.x) * 0.5f;
		mid.y = (a.y + b.y) * 0.5f;
		mid.z = (a.z + b.z) * 0.5f;
		const Real half = sqrtf((b.x - a.x) * (b.x - a.x) + (b.y - a.y) * (b.y - a.y)) * 0.5f;
		SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(&mid, half + d->m_tolerance + 50.0f, FROM_CENTER_2D,
		                                                                          nullptr, ITER_FASTEST);
		MemoryPoolObjectHolder hold(iter);
		for (Object *o = iter->first(); o; o = iter->next())
		{
			if (o == obj || o->isEffectivelyDead() || done.count(o->getID()))
				continue;
			if (distanceToSegment(*o->getPosition(), a, b) > d->m_tolerance + o->getGeometryInfo().getBoundingCircleRadius())
				continue;
			if (d->m_filter.isSet() && !d->m_filter.matches(o, obj))
				continue;
			Bool forbidden = FALSE;
			for (const AsciiString &st : d->m_forbiddenDamageStatus)
				if (RA3WeaponStatuses::isOn(o, st.str()))
					forbidden = TRUE;
			if (forbidden)
				continue;
			done.insert(o->getID());
			victims.push_back(o);
		}
	}
	for (Object *o : victims)
	{
		if (wt != nullptr)
		{
			TheWeaponStore->createAndFireTempWeapon(wt, obj, o);
			continue;
		}
		DamageInfo di;
		di.in.m_damageType = d->m_damageType;
		di.in.m_deathType = d->m_deathType;
		di.in.m_sourceID = obj->getID();
		di.in.m_amount = d->m_damage;
		o->attemptDamage(&di);
	}
}

//-------------------------------------------------------------------------------------------------
void RA3LineSegmentDamageUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
//-------------------------------------------------------------------------------------------------
void RA3LineSegmentDamageUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	UnsignedShort count = (UnsignedShort)m_nodes.size();
	xfer->xferUnsignedShort(&count);
	if (xfer->getXferMode() == XFER_LOAD)
		m_nodes.resize(count);
	for (Node &n : m_nodes)
	{
		xfer->xferCoord3D(&n.pos);
		xfer->xferUnsignedInt(&n.until);
	}
	xfer->xferUnsignedInt(&m_nextDamage);
}

//-------------------------------------------------------------------------------------------------
void RA3LineSegmentDamageUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
