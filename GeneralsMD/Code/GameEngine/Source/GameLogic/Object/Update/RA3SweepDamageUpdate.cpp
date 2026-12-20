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


// RA3SweepDamageUpdate.cpp -- the Dolphin's sonar, the Stingray's Tesla nova (RA3SweepDamageUpdate.h, R5.10)

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/LogicSwitch.h"

#include "Common/GlobalData.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Xfer.h"
#include "GameClient/FXList.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3AttributeModifierPool.h"
#include "GameLogic/Module/RA3SweepDamageUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/WeaponSet.h"

#include <algorithm>
#include <cmath>
#include "WWMath/DetMath.h"	// OpenCNC (M1): the logic's transcendental functions

//-------------------------------------------------------------------------------------------------
static void parseFilter(INI *ini, void *, void *store, const void *)
{
	static_cast<WeaponObjectFilter *>(store)->parse(ini);
}

//-------------------------------------------------------------------------------------------------
static void parseShape(INI *ini, void *instance, void *, const void *)
{
	RA3SweepDamageUpdateModuleData *self = static_cast<RA3SweepDamageUpdateModuleData *>(instance);
	const char *tok = ini->getNextToken();
	self->m_circle = stricmp(tok, "CIRCLE") == 0;
	self->m_laserSweep = stricmp(tok, "LASER_SWEEP") == 0;
	self->m_sphere = stricmp(tok, "SPHERE") == 0;
}

//-------------------------------------------------------------------------------------------------
void RA3SweepDamageUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "Shape", parseShape, nullptr, 0 },
		{ "LaserId", INI::parseInt, nullptr, offsetof(RA3SweepDamageUpdateModuleData, m_laserId) },
		{ "SweepOptions", INI::parseUnsignedInt, nullptr, offsetof(RA3SweepDamageUpdateModuleData, m_sweepOptions) },
		{ "SweepAngle", INI::parseAngleReal, nullptr, offsetof(RA3SweepDamageUpdateModuleData, m_sweepAngle) },
		{ "RawSpeed", INI::parseReal, nullptr, offsetof(RA3SweepDamageUpdateModuleData, m_rawSpeed) },
		{ "StartOffset", INI::parseReal, nullptr, offsetof(RA3SweepDamageUpdateModuleData, m_startOffset) },
		{ "Radius", INI::parseReal, nullptr, offsetof(RA3SweepDamageUpdateModuleData, m_radius) },
		{ "Length", INI::parseReal, nullptr, offsetof(RA3SweepDamageUpdateModuleData, m_length) },
		{ "Speed", INI::parseVelocityReal, nullptr, offsetof(RA3SweepDamageUpdateModuleData, m_speed) },
		{ "MaxRadius", INI::parseReal, nullptr, offsetof(RA3SweepDamageUpdateModuleData, m_maxRadius) },
		{ "ArcDistance", INI::parseReal, nullptr, offsetof(RA3SweepDamageUpdateModuleData, m_arcDistance) },
		{ "FXTimeout", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3SweepDamageUpdateModuleData, m_fxTimeout) },
		{ "SphereUnpackTime", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3SweepDamageUpdateModuleData, m_sphereUnpackTime) },
		{ "SphereDuration", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3SweepDamageUpdateModuleData, m_sphereDuration) },
		{ "SphereScanInterval", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3SweepDamageUpdateModuleData, m_sphereScanInterval) },
		{ "SphereExpansionPerSecond", INI::parseReal, nullptr, offsetof(RA3SweepDamageUpdateModuleData, m_sphereExpansionPerSec) },
		{ "SphereUnpackConditions", ModelConditionFlags::parseFromINI, nullptr, offsetof(RA3SweepDamageUpdateModuleData, m_sphereUnpackConditions) },
		{ "SphereActiveConditions", ModelConditionFlags::parseFromINI, nullptr, offsetof(RA3SweepDamageUpdateModuleData, m_sphereActiveConditions) },
		{ "SphereUnpackStatus", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3SweepDamageUpdateModuleData, m_sphereUnpackStatus) },
		{ "SphereActiveStatus", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3SweepDamageUpdateModuleData, m_sphereActiveStatus) },
		{ "OnlyOnWater", INI::parseBool, nullptr, offsetof(RA3SweepDamageUpdateModuleData, m_onlyOnWater) },
		{ "FollowTerrain", INI::parseBool, nullptr, offsetof(RA3SweepDamageUpdateModuleData, m_followTerrain) },
		{ "SweepWeapon", INI::parseWeaponTemplate, nullptr, offsetof(RA3SweepDamageUpdateModuleData, m_sweepWeapon) },
		{ "SweepFX", INI::parseFXList, nullptr, offsetof(RA3SweepDamageUpdateModuleData, m_sweepFX) },
		{ "Filter", parseFilter, nullptr, offsetof(RA3SweepDamageUpdateModuleData, m_filter) },
		{ "BlockingFilter", parseFilter, nullptr, offsetof(RA3SweepDamageUpdateModuleData, m_blockingFilter) },
		{ "SweepLocomotorNoWater", INI::parseBool, nullptr, offsetof(RA3SweepDamageUpdateModuleData, m_locomotorNoWater) },
		{ "RequiredStatus", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3SweepDamageUpdateModuleData, m_requiredStatus) },
		{ "ForbiddenStatus", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3SweepDamageUpdateModuleData, m_forbiddenStatus) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3SweepDamageUpdate::RA3SweepDamageUpdate( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData ),
	m_active(FALSE), m_startFrame(0), m_endFrame(0), m_done(0.0f)
{
	m_origin.zero();
	m_dir.zero();
	setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
}

//-------------------------------------------------------------------------------------------------
RA3SweepDamageUpdate::~RA3SweepDamageUpdate()
{
}

//-------------------------------------------------------------------------------------------------
void RA3SweepDamageUpdate::onObjectCreated()
{
	const RA3SweepDamageUpdateModuleData *d = getRA3SweepDamageUpdateModuleData();
	if (!d->m_sphere)
		return;
	Object *obj = getObject();
	m_active = TRUE;
	m_done = d->m_radius;
	m_startFrame = TheGameLogic ? TheGameLogic->getFrame() : 0u;
	if (d->m_sphereUnpackTime > 0)
	{
		m_sphereUnpacked = FALSE;
		if (d->m_sphereUnpackConditions.any())
			obj->setModelConditionFlags(d->m_sphereUnpackConditions);
		for (const AsciiString &st : d->m_sphereUnpackStatus)
			RA3WeaponStatuses::set(obj, st.str(), TRUE);
		if (d->m_sphereActiveConditions.any())
			obj->clearModelConditionFlags(d->m_sphereActiveConditions);
		for (const AsciiString &st : d->m_sphereActiveStatus)
			RA3WeaponStatuses::set(obj, st.str(), FALSE);
		setWakeFrame(obj, UPDATE_SLEEP(d->m_sphereUnpackTime));
	}
	else
	{
		m_sphereUnpacked = TRUE;
		if (d->m_sphereActiveConditions.any())
			obj->setModelConditionFlags(d->m_sphereActiveConditions);
		for (const AsciiString &st : d->m_sphereActiveStatus)
			RA3WeaponStatuses::set(obj, st.str(), TRUE);
		m_endFrame = d->m_sphereDuration > 0 ? m_startFrame + d->m_sphereDuration : ~0u;
		m_lastLaserFireFrame = m_startFrame;
		setWakeFrame(obj, UPDATE_SLEEP_NONE);
	}
}

//-------------------------------------------------------------------------------------------------
Bool RA3SweepDamageUpdate::statusesFit() const
{
	const RA3SweepDamageUpdateModuleData *d = getRA3SweepDamageUpdateModuleData();
	for (const AsciiString &st : d->m_requiredStatus)
		if (!RA3WeaponStatuses::isOn(getObject(), st.str()))
			return FALSE;
	for (const AsciiString &st : d->m_forbiddenStatus)
		if (RA3WeaponStatuses::isOn(getObject(), st.str()))
			return FALSE;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3SweepDamageUpdate::activate(Object *shooter, Bool circle, const Coord3D *at, UnsignedInt lifetime)
{
	if (!shooter || shooter->isEffectivelyDead())
		return;
	static const NameKeyType key = NAMEKEY("RA3SweepDamageUpdate");
	for (BehaviorModule **m = shooter->getBehaviorModules(); m && *m; ++m)
	{
		if ((*m)->getModuleNameKey() != key)
			continue;
		RA3SweepDamageUpdate *sweep = static_cast<RA3SweepDamageUpdate *>(*m);
		const RA3SweepDamageUpdateModuleData *sd = sweep->getRA3SweepDamageUpdateModuleData();
		if (!sd->m_laserSweep && !sd->m_sphere && sd->m_circle == circle && sweep->statusesFit())
		{
			sweep->start(at, lifetime);
			return;
		}
	}
}

static Bool rauSweepLaserOn()
{
	const char *compatOld = GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD");
	const char *sweepOld = GGC_LOGIC_ENV("GGC_RAU_SWEEP_LASER_OLD");
	return !(compatOld && compatOld[0] == '1') && !(sweepOld && sweepOld[0] == '1');
}

static Real rauBlockerRayDist(const Coord3D &origin, const Coord3D &dir, Real maxLen, Real sweepRadius, const Object *bo)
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

static Bool ra3WaterSweepShoreStopOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_WATER_ANTIMASK_SWEEP_OLD");
	return (TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() &&
	        !(v != nullptr && v[0] == '1')) ? TRUE : FALSE;
}

static Bool rauLinearFilterOn()
{
	const char *compatOld = GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD");
	const char *linOld = GGC_LOGIC_ENV("GGC_RAU_LINEAR_FILTER_OLD");
	return !(compatOld && compatOld[0] == '1') && !(linOld && linOld[0] == '1');
}

static Bool rauBeamSphereOn()
{
	const char *compatOld = GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD");
	const char *beamOld = GGC_LOGIC_ENV("GGC_RAU_BEAM_ABILITY_OLD");
	return !(compatOld && compatOld[0] == '1') && !(beamOld && beamOld[0] == '1');
}

//-------------------------------------------------------------------------------------------------
void RA3SweepDamageUpdate::activateLaser(Object *shooter, Int laserId, const Coord3D &target, UnsignedInt lifetime, Bool onlyIfInactive)
{
	if (!shooter || shooter->isEffectivelyDead())
		return;
	static const NameKeyType key = NAMEKEY("RA3SweepDamageUpdate");
	const UnsignedInt now = TheGameLogic ? TheGameLogic->getFrame() : 0u;
	for (BehaviorModule **m = shooter->getBehaviorModules(); m && *m; ++m)
	{
		if ((*m)->getModuleNameKey() != key)
			continue;
		RA3SweepDamageUpdate *sweep = static_cast<RA3SweepDamageUpdate *>(*m);
		const RA3SweepDamageUpdateModuleData *sd = sweep->getRA3SweepDamageUpdateModuleData();
		if (sd->m_laserSweep && sd->m_laserId == laserId && sweep->statusesFit())
		{
			if (onlyIfInactive && rauSweepLaserOn() && sweep->m_active && now < sweep->m_endFrame)
				continue;
			sweep->startLaser(target, lifetime);
		}
	}
}

//-------------------------------------------------------------------------------------------------
void RA3SweepDamageUpdate::startLaser(const Coord3D &target, UnsignedInt lifetime)
{
	const RA3SweepDamageUpdateModuleData *d = getRA3SweepDamageUpdateModuleData();
	Object *obj = getObject();
	const Coord3D *pos = obj->getPosition();
	const Bool rauSweep = rauSweepLaserOn();
	if ((d->m_sweepOptions & 8u) != 0)
	{
		// RAU 1.0 E2: SweepingLaserStateModule::activate (0x007A7BC0) calls Object::getUnitDirectionVector2D
		// (0x006D79F0: cos/sin of owner orientation, never target - source), scales by Radius (+48), and rotates
		// in 2D by Angle (+52) from m_sourcePos (owner->m_position, set in 0x007A7A00).
		const Real base = obj->getOrientation();
		const Real a = base + d->m_sweepAngle;
		m_origin = *pos;
		m_dir.set(pos->x + DETMATH_cosf(a) * d->m_radius, pos->y + DETMATH_sinf(a) * d->m_radius, pos->z);
	}
	else
	{
		const Real dx = target.x - pos->x, dy = target.y - pos->y, dz = target.z - pos->z;
		const Real len = sqrtf(dx * dx + dy * dy + dz * dz);
		const Real ux = len > 1e-4f ? dx / len : DETMATH_cosf(obj->getOrientation());
		const Real uy = len > 1e-4f ? dy / len : DETMATH_sinf(obj->getOrientation());
		if ((d->m_sweepOptions & 2u) != 0)
		{
			// Uprising SWEEP_VERTICAL (0x7A7D14): target - dir2D * Radius -> target + dir2D * Radius
			m_origin.set(target.x - ux * d->m_radius, target.y - uy * d->m_radius, target.z);
			m_dir.set(target.x + ux * d->m_radius, target.y + uy * d->m_radius, target.z);
		}
		else
		{
			// SWEEP_HORIZONTAL (0x7A7DF6): target - perp * Radius -> target + perp * Radius
			m_origin.set(target.x - uy * d->m_radius, target.y + ux * d->m_radius, target.z);
			m_dir.set(target.x + uy * d->m_radius, target.y - ux * d->m_radius, target.z);
		}
	}
	if (rauSweep && (d->m_sweepOptions & 4u) != 0 && GameLogicRandomValueReal(0.0f, 1.0f) < 0.5f)
		std::swap(m_origin, m_dir);
	m_active = TRUE;
	m_startFrame = TheGameLogic->getFrame();
	m_endFrame = m_startFrame + std::max<UnsignedInt>(lifetime, 1u);
	m_lastLaserFireFrame = ~0u;
	m_done = 0.0f;
	m_hit.clear();
	setWakeFrame(obj, UPDATE_SLEEP_NONE);
}

//-------------------------------------------------------------------------------------------------
void RA3SweepDamageUpdate::start(const Coord3D *at, UnsignedInt lifetime)
{
	const RA3SweepDamageUpdateModuleData *d = getRA3SweepDamageUpdateModuleData();
	Object *obj = getObject();
	const Coord3D *pos = obj->getPosition();
	if (d->m_onlyOnWater && !TheTerrainLogic->isUnderwater(pos->x, pos->y))
		return;
	// (a line: towards where it fired, else ahead)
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
	if (!d->m_circle)
	{
		m_origin.x += m_dir.x * d->m_startOffset;
		m_origin.y += m_dir.y * d->m_startOffset;
	}
	m_active = TRUE;
	m_startFrame = TheGameLogic->getFrame();
	const Bool rauLin = !d->m_circle && rauLinearFilterOn();
	Real rangeMult = 1.0f;
	if (rauLin)
		if (const RA3AttributeModifierPool *pool = RA3AttributeModifierPool::of(obj))
		{
			Real fold = 1.0f;
			if (pool->fold(RA3AttributeModifierPool::RANGE, fold) && fold > 0.01f)
				rangeMult = fold;
		}
	const Real effLength = d->m_length * rangeMult;
	const Real effRadius = d->m_radius * rangeMult;
	// Uprising / RA3 0x7053F0: durationFrames = min(lifetimeFrames, ceil(Length / (rawSpeed / rangeMult)) * perOriginal)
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
	const Bool waterShoreStop = !d->m_circle && ra3WaterSweepShoreStopOn();
	if ((rauLin || waterShoreStop) && effLength > 0.0f)
	{
		Real bestBlock = effLength + 1.0f;
		if (waterShoreStop && TheTerrainLogic)
		{
			const AIUpdateInterface *ai = obj->getAI();
			const Locomotor *loco = ai ? ai->getCurLocomotor() : nullptr;
			const LocomotorSurfaceTypeMask surf = loco ? loco->getLegalSurfaces() : 0;
			const Bool waterOnlyCaster = (surf & LOCOMOTORSURFACE_WATER) != 0 &&
			                             (surf & (LOCOMOTORSURFACE_GROUND | LOCOMOTORSURFACE_AIR)) == 0;
			if (waterOnlyCaster)
			{
				// IDA 0x007B9A90: linear sweep stops when caster's locomotor cannot traverse the terrain (shoreline).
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
	// (2026-10-29, test4) a line's SweepFX turned its way (the Dolphin's sonar wave); GGC_RA3_SWEEP_FX_OLD=1: unturned
	if (d->m_sweepFX)
	{
		if (!sweepFXOld() && !d->m_circle)
		{
			Matrix3D mtx(1);
			mtx.Rotate_Z(DETMATH_atan2f(m_dir.y, m_dir.x));
			mtx.Set_Translation(Vector3(m_origin.x, m_origin.y, m_origin.z));
			FXList::doFXPos(d->m_sweepFX, &m_origin, &mtx);
		}
		else
			FXList::doFXPos(d->m_sweepFX, &m_origin);
	}
	setWakeFrame(obj, UPDATE_SLEEP_NONE);
}

//-------------------------------------------------------------------------------------------------
/** (2026-10-29, test4) a circle's SweepFX round its ring now, every ArcDistance, each turned outwards (the Stingray's
	Tesla nova: FX_TeslaNovaDeath, its systems OrientToObject; every FXTimeout, 0.25 s, while the ring grows to its
	MaxRadius 175: some 22 of them a ring at the end). Draw only */
//-------------------------------------------------------------------------------------------------
void RA3SweepDamageUpdate::playRing(Real radius) const
{
	const RA3SweepDamageUpdateModuleData *d = getRA3SweepDamageUpdateModuleData();
	const Real arc = std::max(d->m_arcDistance, 1.0f);
	// (as many round each ring as round the last one: the original's first rings, small, are a dense bright knot round
	// the ship, test4 f8093)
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
		FXList::doFXPos(d->m_sweepFX, &at, &mtx);
	}
}

//-------------------------------------------------------------------------------------------------
/** (2026-10-29, the user's issue) a line's SweepFX where its front is now, turned its way, each frame it goes on: the
	Dolphin's sonar wave (FX_DolphinSonarWave: a ring of FXNukeRing01 and a ripple each time) goes out from it to the end of
	its Length, the stretch it hurts shown. Before, only once at its start: a ring at the Dolphin's nose, the rest unseen.
	FollowTerrain: on the ground (the sea's surface over it); else at the start's height. Draw only.
	GGC_RA3_LINE_FX_OLD=1: only at the start, as before */
//-------------------------------------------------------------------------------------------------
void RA3SweepDamageUpdate::playFront(Real reach) const
{
	const RA3SweepDamageUpdateModuleData *d = getRA3SweepDamageUpdateModuleData();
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
	FXList::doFXPos(d->m_sweepFX, &at, &mtx);
}

//-------------------------------------------------------------------------------------------------
Bool RA3SweepDamageUpdate::sweepFXOld()
{
	const Bool old = GGC_LOGIC_ENV("GGC_RA3_SWEEP_FX_OLD") && GGC_LOGIC_ENV("GGC_RA3_SWEEP_FX_OLD")[0] == '1';
	return old;
}

//-------------------------------------------------------------------------------------------------
void RA3SweepDamageUpdate::hit(Object *victim)
{
	const RA3SweepDamageUpdateModuleData *d = getRA3SweepDamageUpdateModuleData();
	m_hit.push_back(victim->getID());
	if (d->m_sweepWeapon && WeaponSet::antiMaskTakes(d->m_sweepWeapon->getAntiMask(), victim, d->m_sweepWeapon->getForbiddenAntiMask()))
		TheWeaponStore->createAndForceFireTempWeapon(d->m_sweepWeapon, getObject(), victim);
}

//-------------------------------------------------------------------------------------------------
/** The front (the ring) moves on; what it has passed since last frame is hit */
//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3SweepDamageUpdate::update()
{
	const RA3SweepDamageUpdateModuleData *d = getRA3SweepDamageUpdateModuleData();
	Object *obj = getObject();
	if (!m_active || obj->isEffectivelyDead())
	{
		m_active = FALSE;
		return UPDATE_SLEEP_FOREVER;
	}
	const UnsignedInt now = TheGameLogic->getFrame();
	if (d->m_sphere)
	{
		if (!m_sphereUnpacked)
		{
			if (now < m_startFrame + d->m_sphereUnpackTime)
				return UPDATE_SLEEP(m_startFrame + d->m_sphereUnpackTime - now);
			m_sphereUnpacked = TRUE;
			m_done = d->m_radius;
			if (d->m_sphereUnpackConditions.any())
				obj->clearModelConditionFlags(d->m_sphereUnpackConditions);
			for (const AsciiString &st : d->m_sphereUnpackStatus)
				RA3WeaponStatuses::set(obj, st.str(), FALSE);
			if (d->m_sphereActiveConditions.any())
				obj->setModelConditionFlags(d->m_sphereActiveConditions);
			for (const AsciiString &st : d->m_sphereActiveStatus)
				RA3WeaponStatuses::set(obj, st.str(), TRUE);
			m_startFrame = now;
			m_endFrame = d->m_sphereDuration > 0 ? now + d->m_sphereDuration : ~0u;
			m_lastLaserFireFrame = now;
		}
		if (rauBeamSphereOn())
		{
			// RAU 1.0 E2 DamageSphereUpdate::update (0x007BC320 -> 0x0079EC10 -> Ifc11::slot[11] 0x006E9590):
			// fires Weapon at all valid targets within current radius m_done every 15-Hz tick (ScanFrequency is only
			// SphereModuleUpdate's registration scan 0x00785420), then increments m_done += ExpansionPerSecond / 15
			// and terminates immediately as soon as m_done >= RadiusMax (0x006E9590 returns 1 -> 0x0076CB60 + sleep forever).
			if (now >= m_endFrame)
			{
				if (d->m_sphereActiveConditions.any())
					obj->clearModelConditionFlags(d->m_sphereActiveConditions);
				for (const AsciiString &st : d->m_sphereActiveStatus)
					RA3WeaponStatuses::set(obj, st.str(), FALSE);
				m_active = FALSE;
				return UPDATE_SLEEP_FOREVER;
			}
			const UnsignedInt perOrig = LOGICFRAMES_PER_SECOND / 15 > 1 ? (UnsignedInt)(LOGICFRAMES_PER_SECOND / 15) : 1u;
			if (now >= m_lastLaserFireFrame)
			{
				m_lastLaserFireFrame = now + perOrig;
				if (d->m_sweepWeapon)
				{
					SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(obj->getPosition(), m_done, FROM_BOUNDINGSPHERE_3D, nullptr);
					MemoryPoolObjectHolder hold(iter);
					std::vector<Object *> targets;
					for (Object *o = iter->first(); o; o = iter->next())
					{
						if (o == obj || o->isEffectivelyDead())
							continue;
						if (d->m_filter.isSet() && !d->m_filter.matches(o, obj))
							continue;
						if (!WeaponSet::antiMaskTakes(d->m_sweepWeapon->getAntiMask(), o, d->m_sweepWeapon->getForbiddenAntiMask()))
							continue;
						targets.push_back(o);
					}
					for (Object *o : targets)
					{
						if (!o->isEffectivelyDead())
							TheWeaponStore->createAndForceFireTempWeapon(d->m_sweepWeapon, obj, o);
						if (obj->isEffectivelyDead())
							return UPDATE_SLEEP_FOREVER;
					}
				}
				if (d->m_sphereExpansionPerSec > 0.0f)
				{
					m_done += d->m_sphereExpansionPerSec / 15.0f;
					if (m_done >= d->m_maxRadius)
					{
						m_done = d->m_maxRadius;
						if (d->m_sphereActiveConditions.any())
							obj->clearModelConditionFlags(d->m_sphereActiveConditions);
						for (const AsciiString &st : d->m_sphereActiveStatus)
							RA3WeaponStatuses::set(obj, st.str(), FALSE);
						m_active = FALSE;
						return UPDATE_SLEEP_FOREVER;
					}
				}
			}
			return UPDATE_SLEEP_NONE;
		}
		if (now >= m_endFrame)
		{
			if (d->m_sphereActiveConditions.any())
				obj->clearModelConditionFlags(d->m_sphereActiveConditions);
			for (const AsciiString &st : d->m_sphereActiveStatus)
				RA3WeaponStatuses::set(obj, st.str(), FALSE);
			m_active = FALSE;
			return UPDATE_SLEEP_FOREVER;
		}
		if (d->m_sphereExpansionPerSec > 0.0f)
			m_done = std::min(d->m_maxRadius, m_done + d->m_sphereExpansionPerSec / (Real)LOGICFRAMES_PER_SECOND);
		if (d->m_sweepWeapon && now >= m_lastLaserFireFrame)
		{
			m_lastLaserFireFrame = now + std::max<UnsignedInt>(1u, d->m_sphereScanInterval);
			SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(obj->getPosition(), m_done, FROM_BOUNDINGSPHERE_3D, nullptr);
			MemoryPoolObjectHolder hold(iter);
			std::vector<Object *> targets;
			for (Object *o = iter->first(); o; o = iter->next())
			{
				if (o == obj || o->isEffectivelyDead())
					continue;
				if (d->m_filter.isSet() && !d->m_filter.matches(o, obj))
					continue;
				if (!WeaponSet::antiMaskTakes(d->m_sweepWeapon->getAntiMask(), o, d->m_sweepWeapon->getForbiddenAntiMask()))
					continue;
				targets.push_back(o);
			}
			for (Object *o : targets)
			{
				if (!o->isEffectivelyDead())
					TheWeaponStore->createAndForceFireTempWeapon(d->m_sweepWeapon, obj, o);
				if (obj->isEffectivelyDead())
					break;
			}
		}
		return UPDATE_SLEEP_NONE;
	}
	if (d->m_laserSweep)
	{
		// RAU 1.0 E2: LaserStateModule::update (0x007CE360 -> 0x006FA8B0) deactivates when ObjectStatusValidation fails.
		if (now >= m_endFrame || (rauSweepLaserOn() && !statusesFit()))
		{
			m_active = FALSE;
			return UPDATE_SLEEP_FOREVER;
		}
		const UnsignedInt perOriginal = LOGICFRAMES_PER_SECOND / 15 > 1 ? (UnsignedInt)(LOGICFRAMES_PER_SECOND / 15) : 1u;
		if (d->m_sweepWeapon && (m_lastLaserFireFrame == ~0u || now >= m_lastLaserFireFrame + perOriginal))
		{
			m_lastLaserFireFrame = now;
			const Real span = (Real)std::max<UnsignedInt>(1u, m_endFrame - m_startFrame);
			const Real frac = std::min(1.0f, std::max(0.0f, (Real)(now - m_startFrame) / span));
			Coord3D pt;
			pt.x = m_origin.x + (m_dir.x - m_origin.x) * frac;
			pt.y = m_origin.y + (m_dir.y - m_origin.y) * frac;
			pt.z = m_origin.z + (m_dir.z - m_origin.z) * frac;
			if ((d->m_followTerrain || rauSweepLaserOn()) && TheTerrainLogic)
			{
				Real sea = 0.0f;
				pt.z = TheTerrainLogic->getGroundHeight(pt.x, pt.y);
				if (d->m_followTerrain && TheTerrainLogic->isUnderwater(pt.x, pt.y, &sea) && sea > pt.z)
					pt.z = sea;
			}
			TheWeaponStore->handleProjectileDetonation(d->m_sweepWeapon, obj, &pt, WeaponBonusConditionFlags());
		}
		if (now + 1 >= m_endFrame)
		{
			m_active = FALSE;
			return UPDATE_SLEEP_FOREVER;
		}
		return UPDATE_SLEEP_NONE;
	}
	const Real elapsed = (Real)(now - m_startFrame + 1);
	Real reach, scan;
	Coord3D center;
	if (d->m_circle)
	{
		reach = std::min(d->m_maxRadius, d->m_maxRadius * elapsed / (Real)(m_endFrame - m_startFrame));
		center = *obj->getPosition();
		m_origin = center;
		scan = reach;
		if (d->m_sweepFX && d->m_fxTimeout > 0 && !sweepFXOld() && (now - m_startFrame) % d->m_fxTimeout == 0)
			playRing(reach);
	}
	else
	{
		const Bool rauLin = rauLinearFilterOn();
		Real rangeMult = 1.0f;
		if (rauLin)
			if (const RA3AttributeModifierPool *pool = RA3AttributeModifierPool::of(obj))
			{
				Real fold = 1.0f;
				if (pool->fold(RA3AttributeModifierPool::RANGE, fold) && fold > 0.01f)
					rangeMult = fold;
			}
		const Real effLength = d->m_length * rangeMult;
		const Real effRadius = d->m_radius * rangeMult;
		// 0x7C7DF6: when RawSpeed is present, m_endFrame - m_startFrame is 0x7053F0's min(lifetime, ceil(Length/rawSpeed)),
		// so reach = effLength * elapsed / span travels the full Length over lifetime even when Speed is small (Steel Ronin)
		if (rauLin && d->m_rawSpeed > 0.0f)
			reach = std::min(effLength, effLength * elapsed / (Real)std::max<UnsignedInt>(1u, m_endFrame - m_startFrame));
		else
			reach = std::min(effLength, d->m_speed * elapsed);
		// (once a Red Alert 3 frame: as many rings as the original whatever the logic's rate; Red Alert 3 mode runs at its
		// 15 a second, every frame)
		const UnsignedInt perOriginal = LOGICFRAMES_PER_SECOND / 15 > 1 ? (UnsignedInt)(LOGICFRAMES_PER_SECOND / 15) : 1u;
		const Bool shoreBlock = ra3WaterSweepShoreStopOn();
		const Real fxCap = ((rauLin || shoreBlock) && m_maxBlockDist > 0.0f && reach > m_maxBlockDist) ? m_maxBlockDist : reach;
		if (fxCap > m_done && (now - m_startFrame) % perOriginal == 0)
			playFront(fxCap);
		const Real mid = (m_done + fxCap) * 0.5f;
		center.set(m_origin.x + m_dir.x * mid, m_origin.y + m_dir.y * mid, m_origin.z);
		scan = (fxCap - m_done) * 0.5f + effRadius;
	}
	const Bool rauLin = !d->m_circle && rauLinearFilterOn();
	const Bool shoreBlock = !d->m_circle && ra3WaterSweepShoreStopOn();
	Real lineRangeMult = 1.0f;
	if (rauLin)
		if (const RA3AttributeModifierPool *pool = RA3AttributeModifierPool::of(obj))
		{
			Real fold = 1.0f;
			if (pool->fold(RA3AttributeModifierPool::RANGE, fold) && fold > 0.01f)
				lineRangeMult = fold;
		}
	const Real effLineLength = d->m_length * lineRangeMult;
	const Real effLineRadius = d->m_radius * lineRangeMult;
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
			const Real hitT = rauBlockerRayDist(m_origin, m_dir, reach, effLineRadius, o);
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
		if (d->m_circle)
		{
			if (sqrtf(ox * ox + oy * oy) - r > reach)
				continue;
			if (d->m_filter.isSet() && !d->m_filter.matches(o, obj))
				continue;
		}
		else
		{
			// within Radius of the part of the line the front went over (do not extend past reach by +r if blocked at an obstacle)
			const Real along = ox * m_dir.x + oy * m_dir.y;
			const Real across = fabsf(ox * m_dir.y - oy * m_dir.x);
			const Real maxAlong = blocked ? reach : reach + r;
			if (along < m_done - r || along > maxAlong || across > effLineRadius + r)
				continue;
			if (obj->getRelationship(o) == ALLIES)
				continue;
			if (d->m_filter.isSet() && !d->m_filter.matches(o, obj))
				continue;
		}
		hit(o);
		if (obj->isEffectivelyDead())
			break;
	}
	m_done = reach;
	if (blocked || (d->m_circle ? reach >= d->m_maxRadius : reach >= effLineLength) || now + 1 >= m_endFrame)
	{
		m_active = FALSE;
		return UPDATE_SLEEP_FOREVER;
	}
	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
void RA3SweepDamageUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version: the sweep going on */
//-------------------------------------------------------------------------------------------------
void RA3SweepDamageUpdate::xfer( Xfer *xfer )
{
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
	UnsignedShort count = (UnsignedShort)m_hit.size();
	xfer->xferUnsignedShort( &count );
	if (xfer->getXferMode() == XFER_LOAD)
		m_hit.resize(count);
	for (ObjectID &id : m_hit)
		xfer->xferObjectID( &id );
	if (version >= 2)
		xfer->xferReal( &m_maxBlockDist );
}

//-------------------------------------------------------------------------------------------------
void RA3SweepDamageUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
