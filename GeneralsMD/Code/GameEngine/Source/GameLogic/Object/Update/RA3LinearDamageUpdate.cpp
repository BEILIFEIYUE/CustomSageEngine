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

#include "GameLogic/Module/RA3LinearDamageUpdate.h"
#include "Common/SageAssetManager.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "Common/NameKeyGenerator.h"
#include "Common/SageGame.h"
#include "Common/Xfer.h"
#include "GameClient/RA3FXList/SageFXList.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/SageAttributeModifierPool.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/WeaponSet.h"
#include "WWMath/DetMath.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/RA3Weapon/RA3Weapon.h"
#include "GameLogic/RA3Weapon/RA3WeaponSet.h"

#include <algorithm>
#include <cmath>

namespace
{
void parseLinFilter(INI *ini, void *, void *store, const void *)
{
	static_cast<WeaponObjectFilter *>(store)->parse(ini);
}

Real rauBlockerRayDist(const Coord3D &origin, const Coord3D &dir, Real maxLen, Real sweepRadius, const Object *bo)
{
	const GeometryInfo &gi = bo->getGeometryInfo();
	const Real bx = bo->getPosition()->x, by = bo->getPosition()->y;
	if (gi.getGeomType() == GEOMETRY_BOX)
	{
		const Real maj = std::max(1.0f, gi.getMajorRadius());
		const Real minr = std::max(1.0f, gi.getMinorRadius());
		const Real ang = bo->getOrientation();
		const Real ca = DETMATH_cosf(ang), sa = DETMATH_sinf(ang);
		for (Real t = 0.0f; t <= maxLen; t += 2.0f)
		{
			const Real rx = (origin.x + dir.x * t) - bx;
			const Real ry = (origin.y + dir.y * t) - by;
			const Real lx = fabsf(rx * ca + ry * sa);
			const Real ly = fabsf(-rx * sa + ry * ca);
			if (lx <= maj && ly <= minr + sweepRadius * 0.5f)
				return std::max(0.01f, t);
		}
		return maxLen + 1.0f;
	}
	const Real r = gi.getBoundingCircleRadius();
	const Real ox = bx - origin.x, oy = by - origin.y;
	const Real along = ox * dir.x + oy * dir.y;
	const Real across = fabsf(ox * dir.y - oy * dir.x);
	if (along + r < 0.0f || along - r > maxLen || across > sweepRadius + r)
		return maxLen + 1.0f;
	return std::max(0.01f, along - r);
}

Bool ra3WaterSweepShoreStopOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_WATER_ANTIMASK_SWEEP_OLD");
	return (TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
	        !(v != nullptr && v[0] == '1')) ? TRUE : FALSE;
}

/// GGC_RA3_SWEEP_STEPS_OLD=1: a band that grows along the line, as before. Red Alert 3 alone (Uprising's own fields need the band)
Bool ra3SweepStepsOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_SWEEP_STEPS_OLD");
	return TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() &&
		Sage::currentGame() != Sage::Game::Uprising && !(old != nullptr && old[0] == '1');
}

/// (6F3570, E1 + E2) the time takes Speed as the data hold it, a Velocity's fifth of a second's part, for a frame's. GGC_RA3_SONAR_SPAN_OLD=1: a frame's
Real spanSpeed(Real aFrame)
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_SONAR_SPAN_OLD");
	return !Sage::isRedAlert3Family() || (old != nullptr && old[0] == '1') ? aFrame : aFrame * (Real)LOGICFRAMES_PER_SECOND / 5.0f;
}

/// (7B9A90, 70EA00, 6F3570 E1) how many whole steps cover the length, and how long they take: the lifetime, or less when it is faster
struct SweepPlan
{
	Real step;
	Int steps;
	UnsignedInt span;

	SweepPlan(const RA3LinearDamageUpdateModuleData *d, UnsignedInt lifetime) :
		step(d->m_radius * 2.0f), steps((Int)ceilf(d->m_length / step)), span(lifetime)
	{
		if (d->m_speed > 0.0f)
			span = std::min(span, (UnsignedInt)ceilf(((Real)steps * step + 1.0f) / spanSpeed(d->m_speed)));
	}
};

/// GGC_RA3_SONAR_SHORE_OLD=1: the stepped sweep stops at the shore, when GGC_RA3_WATER_ANTIMASK_SWEEP_OLD does not say otherwise, as before.
/// 1.12 has no such stop anywhere on its way (7B9A90, 70EA00, 7AB180, 7B98E0, 79F9F0, 790D80, 75A5D0 and the damage nugget, E1)
Bool ra3StepsStopAtShore()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_SONAR_SHORE_OLD");
	return old != nullptr && old[0] == '1' && ra3WaterSweepShoreStopOn();
}

/** How far ahead of a swimmer the water ends, 0 when it does not or it can leave the water (ra3StepsStopAtShore) */
Real shoreAhead(const Object *caster, const Coord3D &from, const Coord3D &dir, Real length)
{
	const AIUpdateInterface *ai = caster->getAI();
	const LocomotorSurfaceTypeMask can = ai != nullptr ? ai->getCurLocomotorLegalSurfaces() : 0;
	if ((can & LOCOMOTORSURFACE_WATER) == 0 || (can & (LOCOMOTORSURFACE_GROUND | LOCOMOTORSURFACE_AIR)) != 0)
		return 0.0f;
	const Real pace = 5.0f;
	for (Int i = 1; (Real)i * pace <= length; ++i)
		if (!TheTerrainLogic->isUnderwater(from.x + dir.x * pace * (Real)i, from.y + dir.y * pace * (Real)i))
			return pace * (Real)i;
	return 0.0f;
}

Bool rauLinearFilterOn()
{
	const char *compatOld = GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD");
	const char *linOld = GGC_LOGIC_ENV("GGC_RAU_LINEAR_FILTER_OLD");
	return !(compatOld && compatOld[0] == '1') && !(linOld && linOld[0] == '1');
}
} // namespace

//-------------------------------------------------------------------------------------------------
void RA3LinearDamageUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "RawSpeed", INI::parseReal, nullptr, offsetof(RA3LinearDamageUpdateModuleData, m_rawSpeed) },
		{ "StartOffset", INI::parseReal, nullptr, offsetof(RA3LinearDamageUpdateModuleData, m_startOffset) },
		{ "Radius", INI::parseReal, nullptr, offsetof(RA3LinearDamageUpdateModuleData, m_radius) },
		{ "Length", INI::parseReal, nullptr, offsetof(RA3LinearDamageUpdateModuleData, m_length) },
		{ "Speed", INI::parseVelocityReal, nullptr, offsetof(RA3LinearDamageUpdateModuleData, m_speed) },
		{ "FollowTerrain", INI::parseBool, nullptr, offsetof(RA3LinearDamageUpdateModuleData, m_followTerrain) },
		{ "SweepWeapon", INI::parseWeaponTemplate, nullptr, offsetof(RA3LinearDamageUpdateModuleData, m_sweepWeapon) },
		{ "SweepFX", SageFXListStore::parseRA3FXList, nullptr, offsetof(RA3LinearDamageUpdateModuleData, m_sweepFX) },
		{ "Filter", parseLinFilter, nullptr, offsetof(RA3LinearDamageUpdateModuleData, m_filter) },
		{ "BlockingFilter", parseLinFilter, nullptr, offsetof(RA3LinearDamageUpdateModuleData, m_blockingFilter) },
		{ "SweepLocomotorNoWater", INI::parseBool, nullptr, offsetof(RA3LinearDamageUpdateModuleData, m_locomotorNoWater) },
		{ "RequiredStatus", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3LinearDamageUpdateModuleData, m_requiredStatus) },
		{ "ForbiddenStatus", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3LinearDamageUpdateModuleData, m_forbiddenStatus) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3LinearDamageUpdate::RA3LinearDamageUpdate( Thing *thing, const ModuleData *moduleData )
	: UpdateModule( thing, moduleData )
{
	m_origin.zero();
	m_dir.zero();
	setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
}

//-------------------------------------------------------------------------------------------------
RA3LinearDamageUpdate::~RA3LinearDamageUpdate()
{
}

//-------------------------------------------------------------------------------------------------
/// (C33C90: 7062C0, E2) under all: once begun it goes on whatever its ship has. GGC_RA3_SHOT_MASKS_OLD=1: under none
DisabledMaskType RA3LinearDamageUpdate::getDisabledTypesToProcess() const
{
	return !Sage::isUprisingData() && RA3ObjectExtension::isNew(GGC_LOGIC_ENV("GGC_RA3_SHOT_MASKS_OLD")) ? DISABLEDMASK_ALL : UpdateModule::getDisabledTypesToProcess();
}

//-------------------------------------------------------------------------------------------------
Bool RA3LinearDamageUpdate::statusesFit() const
{
	const RA3LinearDamageUpdateModuleData *d = getRA3LinearDamageUpdateModuleData();
	for (const AsciiString &st : d->m_requiredStatus)
		if (!RA3WeaponStatuses::isOn(getObject(), st.str()))
			return FALSE;
	for (const AsciiString &st : d->m_forbiddenStatus)
		if (RA3WeaponStatuses::isOn(getObject(), st.str()))
			return FALSE;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3LinearDamageUpdate::activate(Object *shooter, const Coord3D *at, UnsignedInt lifetime, const RA3WeaponTemplate *weapon)
{
	const Bool steps = ra3SweepStepsOn();
	if (!shooter || (!steps && shooter->isEffectivelyDead()))
		return;
	static const NameKeyType key = NAMEKEY("RA3LinearDamageUpdate");
	for (BehaviorModule **m = shooter->getBehaviorModules(); m && *m; ++m)
	{
		if ((*m)->getModuleNameKey() != key)
			continue;
		RA3LinearDamageUpdate *sweep = static_cast<RA3LinearDamageUpdate *>(*m);
		if (steps)
		{
			if (sweep->statusesFit() && at != nullptr)
				sweep->startSteps(*at, lifetime, weapon);
		}
		else if (sweep->statusesFit())
		{
			sweep->start(at, lifetime);
			return;
		}
	}
}

//-------------------------------------------------------------------------------------------------
/** (7B9A90 E1) flat towards the target from its own height; the first point at once, at the offset, the others from the next frame on */
void RA3LinearDamageUpdate::startSteps(const Coord3D &at, UnsignedInt lifetime, const RA3WeaponTemplate *weapon)
{
	const RA3LinearDamageUpdateModuleData *d = getRA3LinearDamageUpdateModuleData();
	const Coord3D *own = getObject()->getPosition();
	const Real dx = at.x - own->x, dy = at.y - own->y, len = sqrtf(dx * dx + dy * dy);
	if (d->m_radius <= 0.0f || d->m_length <= 0.0f || len <= 0.0f)
		return;
	m_dir.set(dx / len, dy / len, 0.0f);
	m_origin.set(own->x + m_dir.x * d->m_startOffset, own->y + m_dir.y * d->m_startOffset, own->z);
	m_active = TRUE;
	m_startFrame = TheGameLogic->getFrame();
	m_endFrame = m_startFrame + SweepPlan(d, lifetime).span;
	m_done = 0.0f;
	m_maxBlockDist = ra3StepsStopAtShore() ? shoreAhead(getObject(), m_origin, m_dir, d->m_length) : 0.0f;
	m_hit.clear();
	m_weaponSlot = -1;
	for (Int slot = 0; weapon != nullptr && slot < WEAPONSLOT_COUNT && m_weaponSlot < 0; ++slot)
	{
		const Weapon *w = getObject()->getWeaponInWeaponSlot((WeaponSlotType)slot);
		if (w != nullptr && RA3WeaponTemplate::cast(w->getTemplate()) == weapon)
			m_weaponSlot = slot;
	}
	strikePoint(0.0f);
	setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
}

/** (7AB180 E1) one point of it: its effect, then its weapon on everyone there it has not struck yet. There: the shape touches the ball of
	its radius; alive, not itself, as much on the map as it is, and infantry, a vehicle or a structure */
void RA3LinearDamageUpdate::strikePoint(Real along)
{
	const RA3LinearDamageUpdateModuleData *d = getRA3LinearDamageUpdateModuleData();
	Object *obj = getObject();
	playFront(along);
	if (d->m_sweepWeapon == nullptr)
		return;
	Coord3D at = m_origin;
	at.x += m_dir.x * along;
	at.y += m_dir.y * along;
	const GeometryInfo ball(GEOMETRY_SPHERE, TRUE, d->m_radius, d->m_radius, d->m_radius);
	SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(&at, d->m_radius, FROM_BOUNDINGSPHERE_3D, nullptr);
	MemoryPoolObjectHolder hold(iter);
	for (Object *o = iter->first(); o != nullptr; o = iter->next())
	{
		const Bool kind = o->isKindOf(KINDOF_STRUCTURE) || o->isKindOf(KINDOF_INFANTRY) || o->isKindOf(KINDOF_VEHICLE) ||
			o->isKindOf(KINDOF_HUGE_VEHICLE);
		if (!kind || o == obj || o->isEffectivelyDead() || o->isOffMap() != obj->isOffMap() ||
			std::find(m_hit.begin(), m_hit.end(), o->getID()) != m_hit.end())
			continue;
		if (ThePartitionManager->geomCollidesWithGeom(&at, ball, 0.0f, o->getPosition(), o->getGeometryInfo(), o->getOrientation()))
			hit(o);
	}
}

/** (7B98E0 E1) as many points as the time gone by is worth, the last one at the end of the span */
UpdateSleepTime RA3LinearDamageUpdate::updateSteps()
{
	// (711730, E2) no weapon any more where the one was that fired it. GGC_RA3_SONAR_WEAPON_OLD=1: it goes on
	const char *old = GGC_LOGIC_ENV("GGC_RA3_SONAR_WEAPON_OLD");
	if (Sage::isRedAlert3Family() && m_weaponSlot >= 0 && getObject()->getWeaponInWeaponSlot((WeaponSlotType)m_weaponSlot) == nullptr && !(old != nullptr && old[0] == '1'))
	{
		m_active = FALSE;
		return UPDATE_SLEEP_FOREVER;
	}
	const SweepPlan plan(getRA3LinearDamageUpdateModuleData(), m_endFrame - m_startFrame);
	const UnsignedInt gone = TheGameLogic->getFrame() - m_startFrame, span = m_endFrame - m_startFrame;
	const Real part = gone >= span ? 1.0f : (Real)gone / (Real)span;
	const Int due = (Int)(((Real)plan.steps * plan.step + 1.0f) * part / plan.step);
	for (Int k = (Int)(m_done / plan.step + 0.5f); k < due; ++k)
	{
		m_done = (Real)(k + 1) * plan.step;
		if (m_maxBlockDist > 0.0f && m_done > m_maxBlockDist)
		{
			m_active = FALSE;
			return UPDATE_SLEEP_FOREVER;
		}
		strikePoint(m_done);
	}
	m_active = gone < span;
	return m_active ? UPDATE_SLEEP_NONE : UPDATE_SLEEP_FOREVER;
}

//-------------------------------------------------------------------------------------------------
void RA3LinearDamageUpdate::start(const Coord3D *at, UnsignedInt lifetime)
{
	const RA3LinearDamageUpdateModuleData *d = getRA3LinearDamageUpdateModuleData();
	Object *obj = getObject();
	const Coord3D *pos = obj->getPosition();
	Real dx = at ? at->x - pos->x : 0.0f, dy = at ? at->y - pos->y : 0.0f;
	Real len = sqrtf(dx * dx + dy * dy);
	if (len < 0.1f)
	{
		dx = DETMATH_cosf(obj->getOrientation());
		dy = DETMATH_sinf(obj->getOrientation());
		len = 1.0f;
	}
	m_dir.set(dx / len, dy / len, 0.0f);
	m_origin = *pos;
	m_origin.x += m_dir.x * d->m_startOffset;
	m_origin.y += m_dir.y * d->m_startOffset;
	m_active = TRUE;
	m_startFrame = TheGameLogic->getFrame();
	const Bool rauLin = rauLinearFilterOn();
	Real rangeMult = 1.0f;
	if (rauLin)
		if (const SageAttributeModifierPool *pool = SageAttributeModifierPool::of(obj))
		{
			Real fold = 1.0f;
			if (pool->fold(SageAttributeModifierPool::RANGE, fold) && fold > 0.01f)
				rangeMult = fold;
		}
	const Real effLength = d->m_length * rangeMult;
	const Real effRadius = d->m_radius * rangeMult;
	UnsignedInt span = std::max<UnsignedInt>(lifetime, 1u);
	if (rauLin && d->m_rawSpeed > 0.0f && d->m_length > 0.0f)
	{
		const UnsignedInt perOrig = LOGICFRAMES_PER_SECOND / 15 > 1 ? (UnsignedInt)(LOGICFRAMES_PER_SECOND / 15) : 1u;
		const Real effRawSpeed = d->m_rawSpeed / rangeMult;
		const UnsignedInt speedFrames = effRawSpeed > 1e-4f ? (UnsignedInt)ceilf(d->m_length / effRawSpeed) * perOrig : 0u;
		if (speedFrames > 0 && speedFrames < span)
			span = speedFrames;
	}
	m_endFrame = m_startFrame + span;
	m_done = 0.0f;
	m_maxBlockDist = 0.0f;
	const Bool waterShoreStop = ra3WaterSweepShoreStopOn();
	if ((rauLin || waterShoreStop) && effLength > 0.0f)
	{
		Real bestBlock = effLength + 1.0f;
		if (waterShoreStop && TheTerrainLogic)
		{
			const AIUpdateInterface *ai = obj->getAI();
			const LocomotorSurfaceTypeMask surf = ai ? ai->getCurLocomotorLegalSurfaces() : 0;
			const Bool waterOnlyCaster = (surf & LOCOMOTORSURFACE_WATER) != 0 &&
			                             (surf & (LOCOMOTORSURFACE_GROUND | LOCOMOTORSURFACE_AIR)) == 0;
			if (waterOnlyCaster)
			{
				for (Real t = 5.0f; t <= effLength; t += 5.0f)
				{
					const Real px = m_origin.x + m_dir.x * t, py = m_origin.y + m_dir.y * t;
					Real waterZ = 0.0f;
					if (!TheTerrainLogic->isUnderwater(px, py, &waterZ) || waterZ <= TheTerrainLogic->getGroundHeight(px, py))
					{
						bestBlock = std::min(bestBlock, std::max(0.01f, t));
						break;
					}
				}
			}
		}
		if (rauLin && d->m_locomotorNoWater && TheTerrainLogic)
		{
			for (Real t = 0.0f; t <= effLength; t += 5.0f)
			{
				const Real px = m_origin.x + m_dir.x * t, py = m_origin.y + m_dir.y * t;
				Real waterZ = 0.0f;
				if (TheTerrainLogic->isUnderwater(px, py, &waterZ) && waterZ > TheTerrainLogic->getGroundHeight(px, py))
				{
					bestBlock = std::min(bestBlock, std::max(0.01f, t));
					break;
				}
			}
		}
		if (rauLin && d->m_blockingFilter.isSet() && ThePartitionManager)
		{
			Coord3D midPt;
			midPt.set(m_origin.x + m_dir.x * (effLength * 0.5f), m_origin.y + m_dir.y * (effLength * 0.5f), m_origin.z);
			SimpleObjectIterator *bIter = ThePartitionManager->iterateObjectsInRange(&midPt, effLength * 0.5f + effRadius + 80.0f, FROM_CENTER_2D, nullptr);
			MemoryPoolObjectHolder bHold(bIter);
			for (Object *bo = bIter->first(); bo; bo = bIter->next())
			{
				if (bo == obj || bo->isEffectivelyDead() || !d->m_blockingFilter.matches(bo, obj))
					continue;
				const Real hitT = rauBlockerRayDist(m_origin, m_dir, effLength, effRadius, bo);
				if (hitT <= effLength)
					bestBlock = std::min(bestBlock, hitT);
			}
		}
		if (bestBlock <= effLength)
			m_maxBlockDist = bestBlock;
	}
	m_hit.clear();
	if (d->m_sweepFX)
	{
		if (!sweepFXOld())
		{
			Matrix3D mtx(1);
			mtx.Rotate_Z(DETMATH_atan2f(m_dir.y, m_dir.x));
			mtx.Set_Translation(Vector3(m_origin.x, m_origin.y, m_origin.z));
			SageFXList::doFXPos(d->m_sweepFX, &m_origin, &mtx);
		}
		else
			SageFXList::doFXPos(d->m_sweepFX, &m_origin);
	}
	setWakeFrame(obj, UPDATE_SLEEP_NONE);
}

//-------------------------------------------------------------------------------------------------
void RA3LinearDamageUpdate::playFront(Real reach) const
{
	const RA3LinearDamageUpdateModuleData *d = getRA3LinearDamageUpdateModuleData();
	const Bool old = GGC_LOGIC_ENV("GGC_RA3_LINE_FX_OLD") && GGC_LOGIC_ENV("GGC_RA3_LINE_FX_OLD")[0] == '1';
	if (!d->m_sweepFX || old || sweepFXOld())
		return;
	Coord3D at = m_origin;
	at.x += m_dir.x * reach;
	at.y += m_dir.y * reach;
	if (d->m_followTerrain && TheTerrainLogic)
	{
		Real sea;
		at.z = TheTerrainLogic->getGroundHeight(at.x, at.y);
		if (TheTerrainLogic->isUnderwater(at.x, at.y, &sea) && sea > at.z)
			at.z = sea;
	}
	Matrix3D mtx(1);
	mtx.Rotate_Z(DETMATH_atan2f(m_dir.y, m_dir.x));
	mtx.Set_Translation(Vector3(at.x, at.y, at.z));
	SageFXList::doFXPos(d->m_sweepFX, &at, &mtx);
}

//-------------------------------------------------------------------------------------------------
Bool RA3LinearDamageUpdate::sweepFXOld()
{
	return GGC_LOGIC_ENV("GGC_RA3_SWEEP_FX_OLD") && GGC_LOGIC_ENV("GGC_RA3_SWEEP_FX_OLD")[0] == '1';
}

//-------------------------------------------------------------------------------------------------
void RA3LinearDamageUpdate::hit(Object *victim)
{
	const RA3LinearDamageUpdateModuleData *d = getRA3LinearDamageUpdateModuleData();
	m_hit.push_back(victim->getID());
	// (7AB180 -> 79F9F0, 790D80, 75A5D0, 713950, E1) RequiredAntiMask is not asked: whoever the line touches is struck.
	// GGC_RA3_SWEEP_ANTI_OLD=1: it is
	const Bool asks = Sage::isUprisingData() || !RA3ObjectExtension::isNew(GGC_LOGIC_ENV("GGC_RA3_SWEEP_ANTI_OLD"));
	if (d->m_sweepWeapon && (!asks || RA3WeaponSet::antiMaskTakes(d->m_sweepWeapon->getAntiMask(), victim, RA3WeaponTemplate::of(d->m_sweepWeapon).getForbiddenAntiMask())))
		TheRA3WeaponStore->createAndForceFireTempWeapon(d->m_sweepWeapon, getObject(), victim);
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3LinearDamageUpdate::update()
{
	const RA3LinearDamageUpdateModuleData *d = getRA3LinearDamageUpdateModuleData();
	Object *obj = getObject();
	if (m_active && ra3SweepStepsOn())
		return updateSteps();
	if (!m_active || obj->isEffectivelyDead())
	{
		m_active = FALSE;
		return UPDATE_SLEEP_FOREVER;
	}
	const UnsignedInt now = TheGameLogic->getFrame();
	const Real elapsed = (Real)(now - m_startFrame + 1);
	const Bool rauLin = rauLinearFilterOn();
	const Bool shoreBlock = ra3WaterSweepShoreStopOn();
	Real rangeMult = 1.0f;
	if (rauLin)
		if (const SageAttributeModifierPool *pool = SageAttributeModifierPool::of(obj))
		{
			Real fold = 1.0f;
			if (pool->fold(SageAttributeModifierPool::RANGE, fold) && fold > 0.01f)
				rangeMult = fold;
		}
	const Real effLength = d->m_length * rangeMult;
	const Real effRadius = d->m_radius * rangeMult;
	Real reach;
	if (rauLin && d->m_rawSpeed > 0.0f)
		reach = std::min(effLength, effLength * elapsed / (Real)std::max<UnsignedInt>(1u, m_endFrame - m_startFrame));
	else
		reach = std::min(effLength, d->m_speed * elapsed);
	const UnsignedInt perOriginal = LOGICFRAMES_PER_SECOND / 15 > 1 ? (UnsignedInt)(LOGICFRAMES_PER_SECOND / 15) : 1u;
	const Real fxCap = ((rauLin || shoreBlock) && m_maxBlockDist > 0.0f && reach > m_maxBlockDist) ? m_maxBlockDist : reach;
	if (fxCap > m_done && (now - m_startFrame) % perOriginal == 0)
		playFront(fxCap);
	const Real mid = (m_done + fxCap) * 0.5f;
	Coord3D center;
	center.set(m_origin.x + m_dir.x * mid, m_origin.y + m_dir.y * mid, m_origin.z);
	const Real scan = (fxCap - m_done) * 0.5f + effRadius;

	SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(&center, scan + 50.0f, FROM_CENTER_2D, nullptr);
	MemoryPoolObjectHolder hold(iter);
	Bool blocked = FALSE;
	if ((rauLin || shoreBlock) && m_maxBlockDist > 0.0f && reach >= m_maxBlockDist)
	{
		reach = m_maxBlockDist;
		blocked = TRUE;
	}
	if (rauLin && d->m_blockingFilter.isSet())
	{
		Real blockAlong = reach;
		for (Object *o = iter->first(); o; o = iter->next())
		{
			if (o == obj || o->isEffectivelyDead())
				continue;
			if (!d->m_blockingFilter.matches(o, obj))
				continue;
			const Real hitT = rauBlockerRayDist(m_origin, m_dir, reach, effRadius, o);
			if (hitT <= reach)
			{
				blocked = TRUE;
				const Real stopAt = std::max(m_done, hitT);
				if (stopAt < blockAlong)
					blockAlong = stopAt;
			}
		}
		if (blocked)
			reach = blockAlong;
	}
	for (Object *o = iter->first(); o; o = iter->next())
	{
		if (o == obj || o->isEffectivelyDead() || std::find(m_hit.begin(), m_hit.end(), o->getID()) != m_hit.end())
			continue;
		const Real r = o->getGeometryInfo().getBoundingCircleRadius();
		const Real ox = o->getPosition()->x - m_origin.x, oy = o->getPosition()->y - m_origin.y;
		const Real along = ox * m_dir.x + oy * m_dir.y;
		const Real across = fabsf(ox * m_dir.y - oy * m_dir.x);
		const Real maxAlong = blocked ? reach : reach + r;
		if (along < m_done - r || along > maxAlong || across > effRadius + r)
			continue;
		if (obj->getRelationship(o) == ALLIES)
			continue;
		if (d->m_filter.isSet() && !d->m_filter.matches(o, obj))
			continue;
		hit(o);
		if (obj->isEffectivelyDead())
			break;
	}
	m_done = reach;
	if (blocked || reach >= effLength || now + 1 >= m_endFrame)
	{
		m_active = FALSE;
		return UPDATE_SLEEP_FOREVER;
	}
	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
void RA3LinearDamageUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3LinearDamageUpdate::xfer( Xfer *xfer )
{
	// 2: the slot of the weapon that fired it
	XferVersion currentVersion = 2;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	xfer->xferBool( &m_active );
	xfer->xferCoord3D( &m_origin );
	xfer->xferCoord3D( &m_dir );
	xfer->xferUnsignedInt( &m_startFrame );
	xfer->xferUnsignedInt( &m_endFrame );
	xfer->xferReal( &m_done );
	xfer->xferReal( &m_maxBlockDist );
	UnsignedShort n = (UnsignedShort)m_hit.size();
	xfer->xferUnsignedShort( &n );
	if ( xfer->getXferMode() == XFER_LOAD )
		m_hit.resize( n );
	for ( UnsignedShort i = 0; i < n; ++i )
		xfer->xferObjectID( &m_hit[i] );
	if ( version >= 2 )
		xfer->xferInt( &m_weaponSlot );
}

//-------------------------------------------------------------------------------------------------
void RA3LinearDamageUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
