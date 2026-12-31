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
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/RA3BezierProjectileUpdate.h"
#include "GameLogic/Module/RA3ProjectileUpdate.h"
#include "GameLogic/Module/RA3PropBody.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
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
#include "GameLogic/RA3PartitionManager.h"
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
	const char *old = CSE_LOGIC_ENV("CSE_RA3_ENCLOSE_ZONE_OLD");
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
Bool RA3EncloseUpdate::zonesOn()
{
	return ra3EncloseZonesOn();
}

//-------------------------------------------------------------------------------------------------
const RA3EncloseUpdate *RA3EncloseUpdate::of(const Object *dome)
{
	static const NameKeyType key = NAMEKEY("RA3EncloseUpdate");
	return dome != nullptr ? static_cast<const RA3EncloseUpdate *>(dome->findUpdateModule(key)) : nullptr;
}

//-------------------------------------------------------------------------------------------------
/// not its EnclosureRadius: nothing here reads that. (A dome that is no ring: that)
//-------------------------------------------------------------------------------------------------
Real RA3EncloseUpdate::reach() const
{
	const RA3EncloseUpdateModuleData *d = getRA3EncloseUpdateModuleData();
	return d->m_ra3RingInnerRadius > 0.0f ? d->m_ra3RingInnerRadius : d->m_radius;
}

//-------------------------------------------------------------------------------------------------
void RA3EncloseUpdate::shotStops(const Object *dome, const Coord3D &at, const Coord3D &turned)
{
	const RA3EncloseUpdate *its = of(dome);
	if (its == nullptr || its->getRA3EncloseUpdateModuleData()->m_hitFX == nullptr)
		return;
	Vector3 way(turned.x, turned.y, turned.z);
	way.Normalize();
	Matrix3D facing;
	facing.buildTransformMatrix(Vector3(at.x, at.y, at.z), way);
	SageFXList::doFXPos(its->getRA3EncloseUpdateModuleData()->m_hitFX, &at, &facing);
}

//-------------------------------------------------------------------------------------------------
/// (79EA50: 6 UNRESISTABLE, 1 NORMAL) a dome's end of a shot: it dies, it does not go off
static void endShot(Object *shot, ObjectID dome)
{
	DamageInfo end;
	end.in.m_damageType = DAMAGE_UNRESISTABLE;
	end.in.m_deathType = DEATH_NORMAL;
	end.in.m_sourceID = dome;
	end.in.m_amount = shot->getBodyModule()->getMaxHealth();
	end.in.m_kill = TRUE;
	shot->attemptDamage(&end);
}

//-------------------------------------------------------------------------------------------------
/** 7D8C40 (E1): those of the last look go. A shot among them, 10 further on the way of its last step (its interface's slot 5), must
	* still be in its own zone: one that leaves the dome it was fired in ends there */
//-------------------------------------------------------------------------------------------------
void RA3EncloseUpdate::leaveZone()
{
	for (const ObjectID id : m_zone)
	{
		Object *shot = TheGameLogic->findObjectByID(id);
		if (shot == nullptr || shot->isEffectivelyDead() || !shot->isKindOf(KINDOF_PROJECTILE))
			continue;
		Coord3D from, to;
		const RA3BezierProjectileUpdate *curve = RA3BezierProjectileUpdate::of(shot);
		const RA3ProjectileUpdate *shell = RA3ProjectileUpdate::of(shot);
		if (curve != nullptr ? !curve->ra3SweepSegment(from, to) : shell == nullptr || !shell->ra3SweepSegment(from, to))
			continue;
		Coord3D way = to;
		way.sub(from);
		way.normalize();
		way.scale(10.0f);
		to.add(way);
		if (placeInOtherZone(shot, to))
			endShot(shot, getObject()->getID());
	}
	letZoneGo();
}

//-------------------------------------------------------------------------------------------------
/// 7D8EE0 (E1): as each frame begins (leaveZone): a shot that is on its way out of it ends with it, the others are in no zone
//-------------------------------------------------------------------------------------------------
void RA3EncloseUpdate::domeDied(const Object *dome)
{
	RA3EncloseUpdate *its = zonesOn() ? const_cast<RA3EncloseUpdate *>(of(dome)) : nullptr;
	if (its != nullptr)
		its->leaveZone();
}

//-------------------------------------------------------------------------------------------------
/** 7D8EA0 (E1 + E2): every frame while it lives. Those of the last look go (leaveZone); then all within its reach that its filter takes are
	* in its zone, by their places in 3D, the nearest first, not the dead (7A0900); the later dome has one that is in two. The shots after all the others: one whose firer is
	* in the same zone is in it too, any other ends */
//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3EncloseUpdate::update()
{
	Object *dome = getObject();
	const ObjectID id = dome->getID();
	if (std::find(s_domes.begin(), s_domes.end(), id) == s_domes.end())
		s_domes.push_back(id);
	if (!ra3EncloseZonesOn())
		return UPDATE_SLEEP_FOREVER;
	if (dome->isEffectivelyDead())
		return UPDATE_SLEEP_FOREVER;	// (domeDied has let all go)

	leaveZone();
	const RA3EncloseUpdateModuleData *d = getRA3EncloseUpdateModuleData();
	auto takeIn = [&](const Object *in)
	{
		s_zones[in->getID()] = id;
		m_zone.push_back(in->getID());
	};
	std::vector<Object *> shots;
	PartitionFilterRA3Props all;
	PartitionFilter *filters[] = { &all, nullptr };
	SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(dome, reach(), FROM_CENTER_3D, filters, ITER_SORTED_NEAR_TO_FAR);
	MemoryPoolObjectHolder hold(iter);
	for (Object *in = iter->first(); in != nullptr; in = iter->next())
	{
		if (in == dome || in->isEffectivelyDead() || in->isOffMap() != dome->isOffMap() || !d->m_filter.matches(in, dome))
			continue;
		if (in->isKindOf(KINDOF_PROJECTILE))
			shots.push_back(in);
		else
			takeIn(in);
	}
	for (Object *shot : shots)
	{
		if (zoneOf(TheGameLogic->findObjectByID(shot->getProducerID())) == id)
			takeIn(shot);
		else if (!shot->isEffectivelyDead())
			endShot(shot, id);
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
void RA3EncloseUpdate::isPut(const Object *obj)
{
	if (!zonesOn())
		return;
	if (const Object *dome = domeAt(*obj->getPosition()))
		s_zones[obj->getID()] = dome->getID();
	else
		s_zones.erase(obj->getID());
}

//-------------------------------------------------------------------------------------------------
Bool RA3EncloseUpdate::standsApart(const Object *obj)
{
	return RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_PROP_DOME_OLD")) && obj != nullptr &&
		dynamic_cast<const RA3PropBody *>(obj->getBodyModule()) != nullptr;
}

//-------------------------------------------------------------------------------------------------
/// (7D1670, 7D3B60, E1) no place is another zone's to one with the number 999999
//-------------------------------------------------------------------------------------------------
Bool RA3EncloseUpdate::placeInOtherZone(const Object *obj, const Coord3D &place, ObjectID *dome)
{
	if (goesByZone() && (RA3GlobalSettings1C::registeredObjSetOn() ? RA3GlobalSettings1C::globalObjectSet(RA3GlobalSettings1C::SET_ENCLOSURES).empty() :
			s_domes.empty()))
		return FALSE;		// (7D1670's first question: any dome at all; one put into a zone that was gone before it was looked at keeps its number)
	const Object *there = domeAt(place);		// (none with no dome up)
	const ObjectID zone = there != nullptr ? there->getID() : INVALID_ID;
	if (zoneOf(obj) == zone || standsApart(obj))
		return FALSE;
	if (dome != nullptr)
		*dome = zone;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3EncloseUpdate::goesByZone()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_HIVE_ZONE_OLD");
	return zonesOn() && !(old != nullptr && old[0] == '1');
}

/// CSE_RA3_HIVE_ZONE_OLD=1: the one at its place, if it is in any
static const Object *hiveByPlace(const Object *obj)
{
	return RA3EncloseUpdate::encloses(obj) ? RA3EncloseUpdate::domeAt(*obj->getPosition()) : nullptr;
}

/// (6E24C0, E1) what stands apart is in another zone than any that does not. CSE_RA3_PROP_NEVER_HIT_OLD=1: by where it is, as before
Bool RA3EncloseUpdate::inOtherZone(const Object *a, const Object *b)
{
	if (!goesByZone())
		return hiveByPlace(a) != hiveByPlace(b);
	if (standsApart(a))
		return FALSE;
	return zoneOf(a) != zoneOf(b) || (standsApart(b) && RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_PROP_NEVER_HIT_OLD")));
}

Bool RA3EncloseUpdate::isPlaceBarred(const Object *obj, const Coord3D &place)
{
	return goesByZone() ? placeInOtherZone(obj, place) : hiveByPlace(obj) != domeAt(place);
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
	// (72F390, status 212, E1) it is in one when it is in a zone. CSE_RA3_DOME_INSIDE_OLD=1: when it is near enough in 2D, however high
	const char *insideOld = CSE_LOGIC_ENV("CSE_RA3_DOME_INSIDE_OLD");
	if (zonesOn() && !(insideOld != nullptr && insideOld[0] == '1'))
		return zoneOf(obj) != INVALID_ID;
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

/// CustomSageEngine (rules 4, E133 12-01, SPT-2 / R44A-20) domeAt by the RING's inner radius: a Red Alert 3 game of rules 4 and
/// CSE_RA3_SP_DOME_RING_OLD not 1
static Bool ra3DomeRingOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_SP_DOME_RING_OLD");
	return TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
const Object *RA3EncloseUpdate::domeAt(const Coord3D &p)
{
	static const NameKeyType key = NAMEKEY("RA3EncloseUpdate");
	const Bool useRegSet = RA3GlobalSettings1C::registeredObjSetOn();
	if (!useRegSet && s_domes.empty())
		return nullptr;
	// CustomSageEngine (rules 4, E133 12-01, SPT-2 / R44A-20: r44_result_A-cont 6-(a); 6A8EB0 -> 687C50, E1 + E2; CSE_RA3_SP_DOME_RING_OLD;
	// Phase 1C REGISTERED_OBJSET: 7C3880 -> 72BB90 2D squared distance over RegisteredObjectSet 52 ENCLOSURES, E1 + E2)
	// the original's ground cells with 0x20000: set when a STRUCTURE with KindOf ENCLOSURE goes into the pathfinding map, those
	// whose centre is within its RING shape's inner radius (MinorRadius x its scale); taken off when it goes. Ours: worked out
	// now (a dome does not move): the place's 20-unit cell (trunc(x * 0.05f), as 6940E0), its centre half a cell in, within
	// m_ra3RingInnerRadius of the dome (2D, <=); a dome without one none; of those that take it the nearest to the place by 2D
	// squared distance (ties broken by ascending ObjectID in set 52). (7C3880 E1 takes the nearest
	// of all the domes, whichever flagged the cell: the same, for the one kind there is, NanoSwarmHiveEffect.) Every place as on the
	// ground layer: 690500's callers give it 1, the ground, whatever the object is on; so do those of 7D1670, whom the orders and a shot at a
	// place ask (E2)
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
	// (7D2310, E1 + E2) a hit does not ask about domes: whom a weapon can reach is settled by the zones before (6E24C0, 7D7B30), what hurts without
	// a weapon hurts across. CSE_RA3_DOME_BLOCKS_OLD=1: no damage from the one side to the other, as before
	const char *blocksOld = CSE_LOGIC_ENV("CSE_RA3_DOME_BLOCKS_OLD");
	if (zonesOn() && !(blocksOld != nullptr && blocksOld[0] == '1'))
		return FALSE;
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
