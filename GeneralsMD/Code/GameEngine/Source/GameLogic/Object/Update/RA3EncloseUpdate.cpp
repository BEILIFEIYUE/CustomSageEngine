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

#include "GameLogic/Module/RA3EncloseUpdate.h"
#include "Common/SageGame.h"
#include <vector>
#include "Common/GlobalData.h"	// (rules 4, E101 11-30, the garrison aura package)
#include "Common/LogicSwitch.h"
#include "Common/RA3GlobalSettings1C.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/AI.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/RA3AttachUpdate.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Xfer.h"
#include "GameLogic/Damage.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/SageAttributeModifierPool.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameClient/RA3FXList/SageFXList.h"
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
		{ "HitFX", SageFXListStore::parseRA3FXList, nullptr, offsetof(RA3EncloseUpdateModuleData, m_hitFX) },
		{ "Filter", parseFilter, nullptr, offsetof(RA3EncloseUpdateModuleData, m_filter) },
		{ "RA3RingInnerRadius", INI::parseReal, nullptr, offsetof(RA3EncloseUpdateModuleData, m_ra3RingInnerRadius) },	// (rules 4, E133 12-01)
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
namespace
{
std::map<ObjectID, ObjectID> s_zones;		///< object -> the dome whose zone it is in

Bool ra3EncloseZonesOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_ENCLOSE_ZONE_OLD");
	return TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !(old != nullptr && old[0] == '1');
}
} // namespace

//-------------------------------------------------------------------------------------------------
void RA3EncloseUpdate::letZoneGo()
{
	for (const ObjectID id : m_zone)
		s_zones.erase(id);		// (7D8C40: to no zone, whichever dome had it last)
	m_zone.clear();
}

//-------------------------------------------------------------------------------------------------
/** (7D8EA0) every frame while it lives: those of the last look go, then all within its radius (3D, centre to centre) that its filter takes
	are in its zone; the later dome has one that is in two. NOT DONE: shots (7A0900: one whose firer is not in this zone is destroyed;
	7D8C40: so is one let go that comes to another zone), our projectiles meet the domes in their own updates */
UpdateSleepTime RA3EncloseUpdate::update()
{
	Object *dome = getObject();
	const ObjectID id = dome->getID();
	if (std::find(s_domes.begin(), s_domes.end(), id) == s_domes.end())
		s_domes.push_back(id);
	if (!ra3EncloseZonesOn())
		return UPDATE_SLEEP_FOREVER;
	if (dome->isEffectivelyDead())
		return UPDATE_SLEEP_FOREVER;	// (what it had stays its: 7D8EA0 does nothing then)

	letZoneGo();
	const RA3EncloseUpdateModuleData *d = getRA3EncloseUpdateModuleData();
	SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(dome, d->m_radius, FROM_CENTER_3D);
	MemoryPoolObjectHolder hold(iter);
	for (Object *in = iter->first(); in != nullptr; in = iter->next())
	{
		if (in == dome || in->isKindOf(KINDOF_PROJECTILE) || !d->m_filter.matches(in, dome))
			continue;
		s_zones[in->getID()] = id;
		m_zone.push_back(in->getID());
	}
	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
ObjectID RA3EncloseUpdate::zoneOf(const Object *obj)
{
	const std::map<ObjectID, ObjectID>::const_iterator it = obj != nullptr ? s_zones.find(obj->getID()) : s_zones.end();
	return it != s_zones.end() ? it->second : INVALID_ID;
}

//-------------------------------------------------------------------------------------------------
Bool RA3EncloseUpdate::endsShot(const Object *shot, const Object *firer, const Coord3D &next, ObjectID *dome)
{
	if (shot == nullptr || !ra3EncloseZonesOn())
		return FALSE;
	static const NameKeyType key = NAMEKEY("RA3EncloseUpdate");
	const ObjectID home = zoneOf(firer);
	const Coord3D &at = *shot->getPosition();
	for (const ObjectID id : s_domes)
	{
		const Object *over = TheGameLogic->findObjectByID(id);
		const RA3EncloseUpdate *module = over != nullptr && !over->isEffectivelyDead() ?
			static_cast<const RA3EncloseUpdate *>(over->findUpdateModule(key)) : nullptr;
		if (module == nullptr)
			continue;
		const RA3EncloseUpdateModuleData *d = module->getRA3EncloseUpdateModuleData();
		const Coord3D &middle = *over->getPosition();
		const Real dx = at.x - middle.x, dy = at.y - middle.y, dz = at.z - middle.z;
		if (dx * dx + dy * dy + dz * dz > d->m_radius * d->m_radius || !d->m_filter.matches(shot, over))
			continue;
		const Object *there = home == id ? domeAt(next) : nullptr;
		if (home == id && there == over)
			continue;
		if (dome != nullptr)
			*dome = id;
		return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3EncloseUpdate::placeInOtherZone(const Object *obj, const Coord3D &place, ObjectID *dome)
{
	const Object *there = domeAt(place);		// (none with no dome up)
	const ObjectID zone = there != nullptr ? there->getID() : INVALID_ID;
	if (zoneOf(obj) == zone)
		return FALSE;
	if (dome != nullptr)
		*dome = zone;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3EncloseUpdate::onDelete()
{
	const ObjectID id = getObject()->getID();
	s_domes.erase(std::remove(s_domes.begin(), s_domes.end(), id), s_domes.end());
	letZoneGo();
	UpdateModule::onDelete();
}

//-------------------------------------------------------------------------------------------------
Bool RA3EncloseUpdate::encloses(const Object *obj)
{
	if (!obj)
		return FALSE;
	static const NameKeyType key = NAMEKEY("RA3EncloseUpdate");
	if (RA3GlobalSettings1C::registeredObjSetOn())
	{
		const std::set<ObjectID> &enclosures = RA3GlobalSettings1C::globalObjectSet(RA3GlobalSettings1C::SET_ENCLOSURES);
		for (ObjectID id : enclosures)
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
	if (s_domes.empty())
		return FALSE;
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

/// OpenCNC (rules 4, E133 12-01, SPT-2 / R44A-20) domeAt by the RING's inner radius: a Red Alert 3 game of rules 4 and
/// GGC_RA3_SP_DOME_RING_OLD not 1
static Bool ra3DomeRingOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_SP_DOME_RING_OLD");
	return TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
const Object *RA3EncloseUpdate::domeAt(const Coord3D &p)
{
	static const NameKeyType key = NAMEKEY("RA3EncloseUpdate");
	const Bool useRegSet = RA3GlobalSettings1C::registeredObjSetOn();
	if (!useRegSet && s_domes.empty())
		return nullptr;
	// OpenCNC (rules 4, E133 12-01, SPT-2 / R44A-20: r44_result_A-cont 6-(a); 6A8EB0 -> 687C50, E1 + E2; GGC_RA3_SP_DOME_RING_OLD;
	// Phase 1C REGISTERED_OBJSET: 7C3880 -> 72BB90 2D squared distance over RegisteredObjectSet 52 ENCLOSURES, E1 + E2)
	// the original's ground cells with 0x20000: set when a STRUCTURE with KindOf ENCLOSURE goes into the pathfinding map, those
	// whose centre is within its RING shape's inner radius (MinorRadius x its scale); taken off when it goes. Ours: worked out
	// now (a dome does not move): the place's 20-unit cell (trunc(x * 0.05f), as 6940E0), its centre half a cell in, within
	// m_ra3RingInnerRadius of the dome (2D, <=); a dome without one none; of those that take it the nearest to the place by 2D
	// squared distance (ties broken by ascending ObjectID in set 52). STAND-IN: the scale 1, the shape at the dome's position, every
	// place as on the ground layer
	if (ra3DomeRingOn())
	{
		const Int cx = (Int)(p.x * 0.05f), cy = (Int)(p.y * 0.05f);
		Coord3D centre;
		centre.set((cx + 0.5f) * 20.0f, (cy + 0.5f) * 20.0f, 0.0f);
		const Object *ring = nullptr;
		Real ringDistSq = 0.0f;
		if (useRegSet)
		{
			const std::set<ObjectID> &enclosures = RA3GlobalSettings1C::globalObjectSet(RA3GlobalSettings1C::SET_ENCLOSURES);
			for (ObjectID id : enclosures)
			{
				const Object *dome = TheGameLogic->findObjectByID(id);
				const RA3EncloseUpdate *e = dome && !dome->isEffectivelyDead() ? static_cast<const RA3EncloseUpdate *>(dome->findUpdateModule(key)) : nullptr;
				const Real inner = e ? e->getRA3EncloseUpdateModuleData()->m_ra3RingInnerRadius : 0.0f;
				if (inner <= 0.0f || distance2D(centre, *dome->getPosition()) > inner)
					continue;
				const Real dx = p.x - dome->getPosition()->x, dy = p.y - dome->getPosition()->y;
				const Real dSq = dx * dx + dy * dy;
				if (!ring || dSq < ringDistSq)
				{
					ring = dome;
					ringDistSq = dSq;
				}
			}
			return ring;
		}
		Real ringDistance = 0.0f;
		for (ObjectID id : s_domes)
		{
			const Object *dome = TheGameLogic->findObjectByID(id);
			const RA3EncloseUpdate *e = dome && !dome->isEffectivelyDead() ? static_cast<const RA3EncloseUpdate *>(dome->findUpdateModule(key)) : nullptr;
			const Real inner = e ? e->getRA3EncloseUpdateModuleData()->m_ra3RingInnerRadius : 0.0f;
			if (inner <= 0.0f || distance2D(centre, *dome->getPosition()) > inner)
				continue;
			const Real d = distance2D(p, *dome->getPosition());
			if (!ring || d < ringDistance)
			{
				ring = dome;
				ringDistance = d;
			}
		}
		return ring;
	}
	const Object *best = nullptr;
	Real bestDistance = 0.0f;
	if (useRegSet)
	{
		const std::set<ObjectID> &enclosures = RA3GlobalSettings1C::globalObjectSet(RA3GlobalSettings1C::SET_ENCLOSURES);
		for (ObjectID id : enclosures)
		{
			const Object *dome = TheGameLogic->findObjectByID(id);
			const RA3EncloseUpdate *e = dome && !dome->isEffectivelyDead() ? static_cast<const RA3EncloseUpdate *>(dome->findUpdateModule(key)) : nullptr;
			if (!e)
				continue;
			const Real r = e->getRA3EncloseUpdateModuleData()->m_radius;
			const Real dx = p.x - dome->getPosition()->x, dy = p.y - dome->getPosition()->y;
			const Real dSq = dx * dx + dy * dy;
			if (dSq <= r * r && (!best || dSq < bestDistance))
			{
				best = dome;
				bestDistance = dSq;
			}
		}
		return best;
	}
	for (ObjectID id : s_domes)
	{
		const Object *dome = TheGameLogic->findObjectByID(id);
		const RA3EncloseUpdate *e = dome && !dome->isEffectivelyDead() ? static_cast<const RA3EncloseUpdate *>(dome->findUpdateModule(key)) : nullptr;
		if (!e)
			continue;
		const Real d = distance2D(p, *dome->getPosition());
		if (d <= e->getRA3EncloseUpdateModuleData()->m_radius && (!best || d < bestDistance))
		{
			best = dome;
			bestDistance = d;
		}
	}
	return best;
}

//-------------------------------------------------------------------------------------------------
Bool RA3EncloseUpdate::blocks(const Object *victim, const DamageInfo *damage)
{
	const Bool useRegSet = RA3GlobalSettings1C::registeredObjSetOn();
	if ((!useRegSet && s_domes.empty()) || !victim || !damage || damage->in.m_amount <= 0.0f)
		return FALSE;
	const Object *source = TheGameLogic->findObjectByID(damage->in.m_sourceID);
	if (!source || source == victim)
		return FALSE;
	static const NameKeyType key = NAMEKEY("RA3EncloseUpdate");
	auto checkDome = [&](ObjectID id) -> Bool
	{
		const Object *dome = TheGameLogic->findObjectByID(id);
		const RA3EncloseUpdate *e = dome && !dome->isEffectivelyDead() ? static_cast<const RA3EncloseUpdate *>(dome->findUpdateModule(key)) : nullptr;
		if (!e)
			return FALSE;
		const RA3EncloseUpdateModuleData *d = e->getRA3EncloseUpdateModuleData();
		if (d->m_filter.isSet() && !d->m_filter.matches(victim, dome))
			return FALSE;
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
				SageFXList::doFXPos(d->m_hitFX, &at);
			}
			return TRUE;
		}
		return FALSE;
	};
	if (useRegSet)
	{
		for (ObjectID id : RA3GlobalSettings1C::globalObjectSet(RA3GlobalSettings1C::SET_ENCLOSURES))
			if (checkDome(id))
				return TRUE;
		return FALSE;
	}
	for (ObjectID id : s_domes)
		if (checkDome(id))
			return TRUE;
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
