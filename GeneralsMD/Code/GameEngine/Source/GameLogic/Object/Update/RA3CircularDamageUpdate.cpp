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

#include "GameLogic/Module/RA3CircularDamageUpdate.h"
#include "Common/SageAssetManager.h"
#include "Common/LogicSwitch.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Xfer.h"
#include "GameClient/RA3FXList/SageFXList.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Module/SageAttributeModifierPool.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "Common/SageGame.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/WeaponSet.h"
#include "WWMath/DetMath.h"
#include "GameLogic/RA3Weapon/RA3Weapon.h"
#include "GameLogic/RA3Weapon/RA3WeaponSet.h"

#include <algorithm>
#include <cmath>

namespace
{
void parseCircFilter(INI *ini, void *, void *store, const void *)
{
	static_cast<WeaponObjectFilter *>(store)->parse(ini);
}
}

//-------------------------------------------------------------------------------------------------
void RA3CircularDamageUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "MaxRadius", INI::parseReal, nullptr, offsetof(RA3CircularDamageUpdateModuleData, m_maxRadius) },
		{ "ArcDistance", INI::parseReal, nullptr, offsetof(RA3CircularDamageUpdateModuleData, m_arcDistance) },
		{ "FXTimeout", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3CircularDamageUpdateModuleData, m_fxTimeout) },
		{ "OnlyOnWater", INI::parseBool, nullptr, offsetof(RA3CircularDamageUpdateModuleData, m_onlyOnWater) },
		{ "SweepWeapon", INI::parseWeaponTemplate, nullptr, offsetof(RA3CircularDamageUpdateModuleData, m_sweepWeapon) },
		{ "SweepFX", SageFXListStore::parseRA3FXList, nullptr, offsetof(RA3CircularDamageUpdateModuleData, m_sweepFX) },
		{ "Filter", parseCircFilter, nullptr, offsetof(RA3CircularDamageUpdateModuleData, m_filter) },
		{ "RequiredStatus", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3CircularDamageUpdateModuleData, m_requiredStatus) },
		{ "ForbiddenStatus", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3CircularDamageUpdateModuleData, m_forbiddenStatus) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3CircularDamageUpdate::RA3CircularDamageUpdate( Thing *thing, const ModuleData *moduleData )
	: UpdateModule( thing, moduleData )
{
	m_origin.zero();
	setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
}

//-------------------------------------------------------------------------------------------------
RA3CircularDamageUpdate::~RA3CircularDamageUpdate()
{
}

//-------------------------------------------------------------------------------------------------
/// (C33420: 7062C0, E2) under all: once begun it goes on whatever its ship has. GGC_RA3_SHOT_MASKS_OLD=1: under none
DisabledMaskType RA3CircularDamageUpdate::getDisabledTypesToProcess() const
{
	return !Sage::isUprisingData() && RA3ObjectExtension::isNew(GGC_LOGIC_ENV("GGC_RA3_SHOT_MASKS_OLD")) ? DISABLEDMASK_ALL : UpdateModule::getDisabledTypesToProcess();
}

//-------------------------------------------------------------------------------------------------
Bool RA3CircularDamageUpdate::statusesFit() const
{
	const RA3CircularDamageUpdateModuleData *d = getRA3CircularDamageUpdateModuleData();
	for (const AsciiString &st : d->m_requiredStatus)
		if (!RA3WeaponStatuses::isOn(getObject(), st.str()))
			return FALSE;
	for (const AsciiString &st : d->m_forbiddenStatus)
		if (RA3WeaponStatuses::isOn(getObject(), st.str()))
			return FALSE;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3CircularDamageUpdate::hasOwnRings()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_SWEEP_RING_OLD");
	return Sage::isRedAlert3Family() && !(old != nullptr && old[0] == '1');
}

/// (756990, E1) a ring round the place, from nothing to MaxRadius (with the RANGE modifiers of whose it is) in that many frames; from the next frame on
void RA3CircularDamageUpdate::startRings(const Coord3D &at, UnsignedInt lifetime)
{
	m_origin = at;
	m_done = 0.0f;
	m_reach = getRA3CircularDamageUpdateModuleData()->m_maxRadius;
	if (const SageAttributeModifierPool *pool = SageAttributeModifierPool::of(getObject()))
		m_reach *= pool->multiplier(SageAttributeModifierPool::RANGE);
	m_reach = std::max(m_reach, 0.0f);
	m_step = m_reach / (Real)std::max<UnsignedInt>(lifetime, 1u);		// (without a lifetime the original's never grows; no data has it)
	m_nextFX = 0;
	m_hit.clear();
	m_active = TRUE;
	m_startFrame = TheGameLogic->getFrame();
	m_endFrame = m_startFrame + lifetime;
	setWakeFrame(getObject(), UPDATE_SLEEP(1));
}

/** (7AA1A0, E1) every frame: whom the ring has reached (their bounding circle too), alive, not itself, on the map as it is, of the ObjectFilter, not
	* airborne, not hit yet and, with ONLY_ON_WATER, over water: each is shot once with the SweepWeapon. Then the ring grows, and its FX. The first
	* ring has no width, the last is the first one wider than the reach, which hits nobody. (It goes on when its ship is dead, as the original's) */
UpdateSleepTime RA3CircularDamageUpdate::nextRing()
{
	const RA3CircularDamageUpdateModuleData *d = getRA3CircularDamageUpdateModuleData();
	Object *obj = getObject();
	PartitionFilterAlive alive;
	PartitionFilterSameMapStatus sameMap(obj);
	PartitionFilter *filters[] = { &alive, &sameMap, nullptr };
	SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(&m_origin, m_done, FROM_BOUNDINGSPHERE_2D, filters);
	MemoryPoolObjectHolder hold(iter);
	std::vector<Object *> reached;
	for (Object *o = iter->first(); o; o = iter->next())
		if (o != obj && (!d->m_filter.isSet() || d->m_filter.matches(o, obj)) && !RA3ObjectExtension::isAirborne(o)
			&& std::find(m_hit.begin(), m_hit.end(), o->getID()) == m_hit.end()
			&& (!d->m_onlyOnWater || TheTerrainLogic->isUnderwater(o->getPosition()->x, o->getPosition()->y)))
			reached.push_back(o);
	for (Object *o : reached)
		hit(o);
	m_done += m_step;
	playRingFX();
	if (m_done <= m_reach)
		return UPDATE_SLEEP_NONE;
	m_active = FALSE;
	return UPDATE_SLEEP_FOREVER;
}

/// (722BA0, E1) at once and then every FXTimeout: the SweepFX every ArcDistance along the ring, turned outwards; with ONLY_ON_WATER only where there is some
void RA3CircularDamageUpdate::playRingFX()
{
	const RA3CircularDamageUpdateModuleData *d = getRA3CircularDamageUpdateModuleData();
	const UnsignedInt now = TheGameLogic->getFrame();
	if (now < m_nextFX)
		return;
	m_nextFX = now + d->m_fxTimeout;
	if (d->m_sweepFX == nullptr || sweepFXOld() || d->m_arcDistance <= 0.0f)
		return;
	const Real round = 2.0f * m_done * PI;
	Real angle = 0.0f;
	for (Real along = 0.0f; along < round; along += d->m_arcDistance, angle += 2.0f * PI / (round / d->m_arcDistance))
	{
		Coord3D at = m_origin;
		at.x += m_done * DETMATH_cosf(angle);
		at.y += m_done * DETMATH_sinf(angle);
		if (d->m_onlyOnWater && !TheTerrainLogic->isUnderwater(at.x, at.y))
			continue;
		Matrix3D mtx(1);
		mtx.Rotate_Z(angle);
		mtx.Set_Translation(Vector3(at.x, at.y, at.z));
		SageFXList::doFXPos(d->m_sweepFX, &at, &mtx);
	}
}

//-------------------------------------------------------------------------------------------------
Real RA3CircularDamageUpdate::reachOf(const Object *obj)
{
	static const NameKeyType key = NAMEKEY("RA3CircularDamageUpdate");
	const RA3CircularDamageUpdate *own = obj != nullptr ? static_cast<const RA3CircularDamageUpdate *>(const_cast<Object *>(obj)->findUpdateModule(key)) : nullptr;
	if (own == nullptr)
		return -1.0f;
	const SageAttributeModifierPool *pool = SageAttributeModifierPool::of(obj);
	const Real reach = own->getRA3CircularDamageUpdateModuleData()->m_maxRadius * (pool != nullptr ? pool->multiplier(SageAttributeModifierPool::RANGE) : 1.0f);
	return reach > 0.0f ? reach : 0.0f;
}

//-------------------------------------------------------------------------------------------------
void RA3CircularDamageUpdate::activate(Object *shooter, const Coord3D *at, UnsignedInt lifetime)
{
	static const NameKeyType key = NAMEKEY("RA3CircularDamageUpdate");
	if (hasOwnRings())		// (75ABE0, E1: its first one, whatever its state)
	{
		RA3CircularDamageUpdate *own = shooter ? static_cast<RA3CircularDamageUpdate *>(shooter->findUpdateModule(key)) : nullptr;
		if (own != nullptr && at != nullptr)
			own->startRings(*at, lifetime);
		return;
	}
	if (!shooter || shooter->isEffectivelyDead())
		return;
	for (BehaviorModule **m = shooter->getBehaviorModules(); m && *m; ++m)
	{
		if ((*m)->getModuleNameKey() != key)
			continue;
		RA3CircularDamageUpdate *sweep = static_cast<RA3CircularDamageUpdate *>(*m);
		if (sweep->statusesFit())
		{
			sweep->start(lifetime);
			return;
		}
	}
}

//-------------------------------------------------------------------------------------------------
void RA3CircularDamageUpdate::start(UnsignedInt lifetime)
{
	const RA3CircularDamageUpdateModuleData *d = getRA3CircularDamageUpdateModuleData();
	Object *obj = getObject();
	const Coord3D *pos = obj->getPosition();
	if (d->m_onlyOnWater && !TheTerrainLogic->isUnderwater(pos->x, pos->y))
		return;
	m_origin = *pos;
	m_active = TRUE;
	m_startFrame = TheGameLogic->getFrame();
	m_endFrame = m_startFrame + std::max<UnsignedInt>(lifetime, 1u);
	m_done = 0.0f;
	m_hit.clear();
	if (d->m_sweepFX)
		SageFXList::doFXPos(d->m_sweepFX, &m_origin);
	setWakeFrame(obj, UPDATE_SLEEP_NONE);
}

//-------------------------------------------------------------------------------------------------
Bool RA3CircularDamageUpdate::sweepFXOld()
{
	return GGC_LOGIC_ENV("GGC_RA3_SWEEP_FX_OLD") && GGC_LOGIC_ENV("GGC_RA3_SWEEP_FX_OLD")[0] == '1';
}

//-------------------------------------------------------------------------------------------------
void RA3CircularDamageUpdate::playRing(Real radius) const
{
	const RA3CircularDamageUpdateModuleData *d = getRA3CircularDamageUpdateModuleData();
	const Real arc = std::max(d->m_arcDistance, 1.0f);
	const Int count = std::min(64, std::max(1, (Int)(2.0f * PI * std::max(radius, d->m_maxRadius) / arc)));
	for (Int k = 0; k < count; ++k)
	{
		const Real angle = 2.0f * PI * (Real)k / (Real)count;
		Coord3D at = m_origin;
		at.x += radius * DETMATH_cosf(angle);
		at.y += radius * DETMATH_sinf(angle);
		Matrix3D mtx(1);
		mtx.Rotate_Z(angle);
		mtx.Set_Translation(Vector3(at.x, at.y, at.z));
		SageFXList::doFXPos(d->m_sweepFX, &at, &mtx);
	}
}

//-------------------------------------------------------------------------------------------------
void RA3CircularDamageUpdate::hit(Object *victim)
{
	const RA3CircularDamageUpdateModuleData *d = getRA3CircularDamageUpdateModuleData();
	m_hit.push_back(victim->getID());
	// (7AA1A0 -> 79F9F0, 790D80, 75A5D0, 713950, E1) RequiredAntiMask is not asked: only one who looks for a target does (7138F0).
	// GGC_RA3_SWEEP_ANTI_OLD=1: it is
	const Bool asks = Sage::isUprisingData() || !RA3ObjectExtension::isNew(GGC_LOGIC_ENV("GGC_RA3_SWEEP_ANTI_OLD"));
	if (d->m_sweepWeapon && (!asks || RA3WeaponSet::antiMaskTakes(d->m_sweepWeapon->getAntiMask(), victim, RA3WeaponTemplate::of(d->m_sweepWeapon).getForbiddenAntiMask())))
		TheRA3WeaponStore->createAndForceFireTempWeapon(d->m_sweepWeapon, getObject(), victim);
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3CircularDamageUpdate::update()
{
	if (m_active && m_step > 0.0f)
		return nextRing();
	const RA3CircularDamageUpdateModuleData *d = getRA3CircularDamageUpdateModuleData();
	Object *obj = getObject();
	if (!m_active || obj->isEffectivelyDead())
	{
		m_active = FALSE;
		return UPDATE_SLEEP_FOREVER;
	}
	const UnsignedInt now = TheGameLogic->getFrame();
	const Real elapsed = (Real)(now - m_startFrame + 1);
	const Real reach = std::min(d->m_maxRadius, d->m_maxRadius * elapsed / (Real)std::max<UnsignedInt>(1u, m_endFrame - m_startFrame));
	Coord3D center = *obj->getPosition();
	m_origin = center;
	if (d->m_sweepFX && d->m_fxTimeout > 0 && !sweepFXOld() && (now - m_startFrame) % d->m_fxTimeout == 0)
		playRing(reach);

	SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(&center, reach + 50.0f, FROM_CENTER_2D, nullptr);
	MemoryPoolObjectHolder hold(iter);
	for (Object *o = iter->first(); o; o = iter->next())
	{
		if (o == obj || o->isEffectivelyDead() || std::find(m_hit.begin(), m_hit.end(), o->getID()) != m_hit.end())
			continue;
		const Real r = o->getGeometryInfo().getBoundingCircleRadius();
		const Real ox = o->getPosition()->x - m_origin.x, oy = o->getPosition()->y - m_origin.y;
		if (sqrtf(ox * ox + oy * oy) - r > reach)
			continue;
		if (d->m_filter.isSet() && !d->m_filter.matches(o, obj))
			continue;
		hit(o);
		if (obj->isEffectivelyDead())
			break;
	}
	m_done = reach;
	if (reach >= d->m_maxRadius || now + 1 >= m_endFrame)
	{
		m_active = FALSE;
		return UPDATE_SLEEP_FOREVER;
	}
	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
void RA3CircularDamageUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3CircularDamageUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 2;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	xfer->xferBool( &m_active );
	xfer->xferCoord3D( &m_origin );
	xfer->xferUnsignedInt( &m_startFrame );
	xfer->xferUnsignedInt( &m_endFrame );
	xfer->xferReal( &m_done );
	UnsignedShort n = (UnsignedShort)m_hit.size();
	xfer->xferUnsignedShort( &n );
	if ( xfer->getXferMode() == XFER_LOAD )
		m_hit.resize( n );
	for ( UnsignedShort i = 0; i < n; ++i )
		xfer->xferObjectID( &m_hit[i] );
	if ( version < 2 )
		return;		// (one under way goes on as it began)
	xfer->xferReal( &m_step );
	xfer->xferReal( &m_reach );
	xfer->xferUnsignedInt( &m_nextFX );
}

//-------------------------------------------------------------------------------------------------
void RA3CircularDamageUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
