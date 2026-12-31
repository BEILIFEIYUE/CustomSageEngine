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

#include "GameLogic/Module/RA3SweepingLaserStateModule.h"
#include "Common/LogicSwitch.h"
#include "Common/SageGame.h"
#include "Common/Xfer.h"
#include "GameClient/RA3FXList/SageFXList.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"
#include "WWMath/DetMath.h"

#include <algorithm>
#include <cmath>

namespace
{
Bool rauSweepLaserOn()
{
	const char *compatOld = CSE_LOGIC_ENV("CSE_RAU_COMPAT_OLD");
	const char *sweepOld = CSE_LOGIC_ENV("CSE_RAU_SWEEP_LASER_OLD");
	return !(compatOld && compatOld[0] == '1') && !(sweepOld && sweepOld[0] == '1');
}

/// (7C3E80, E1) Red Alert 3 draws a side for every sweep, asked for or not
Bool drawsASide()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_SWEEP_DRAW_OLD");
	return Sage::isRedAlert3Family() && !Sage::isUprisingData() && RA3Pathfinder::ra3Rules4Game() && !(old && old[0] == '1');
}

/// (Uprising's 6F3880, 86A090, E2) the beam's end is on the ground or on the water, whichever is higher: it hurts what floats. CSE_RAU_SWEEP_SURFACE_OLD=1:
/// on the bed of the sea
Bool endsOnWater()
{
	const char *old = CSE_LOGIC_ENV("CSE_RAU_SWEEP_SURFACE_OLD");
	return rauSweepLaserOn() && Sage::isUprisingData() && !(old && old[0] == '1');
}

/// SWEEP_SPARK (display only). CSE_RA3_SWEEP_SPARK_OLD=1: no SweepFXList is shown
Bool showsSparks()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_SWEEP_SPARK_OLD");
	return drawsASide() && !(old && old[0] == '1');
}
}

//-------------------------------------------------------------------------------------------------
void RA3SweepingLaserStateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	RA3LaserStateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "Radius", INI::parseReal, nullptr, offsetof(RA3SweepingLaserStateModuleData, m_radius) },
		{ "SweepAngle", INI::parseAngleReal, nullptr, offsetof(RA3SweepingLaserStateModuleData, m_sweepAngle) },
		{ "SweepOptions", INI::parseUnsignedInt, nullptr, offsetof(RA3SweepingLaserStateModuleData, m_sweepOptions) },
		{ "FollowTerrain", INI::parseBool, nullptr, offsetof(RA3SweepingLaserStateModuleData, m_followTerrain) },
		{ "SweepFX", SageFXListStore::parseRA3FXList, nullptr, offsetof(RA3SweepingLaserStateModuleData, m_sweepFX) },
		{ "VeteranSweepFX", SageFXListStore::parseRA3FXList, nullptr, offsetof(RA3SweepingLaserStateModuleData, m_veteranSweepFX) },
		{ "FXTimeout", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3SweepingLaserStateModuleData, m_sweepFXTimeout) },
		{ "SweepWeapon", INI::parseWeaponTemplate, nullptr, offsetof(RA3SweepingLaserStateModuleData, m_sweepWeapon) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3SweepingLaserStateModule::RA3SweepingLaserStateModule( Thing *thing, const ModuleData *moduleData )
	: RA3LaserStateModule( thing, moduleData )
{
}

//-------------------------------------------------------------------------------------------------
RA3SweepingLaserStateModule::~RA3SweepingLaserStateModule()
{
}

//-------------------------------------------------------------------------------------------------
void RA3SweepingLaserStateModule::onActivateLaser(const Coord3D &target, UnsignedInt lifetime, Bool onlyIfInactive)
{
	const RA3SweepingLaserStateModuleData *d = getRA3SweepingLaserStateModuleData();
	const UnsignedInt now = TheGameLogic ? TheGameLogic->getFrame() : 0u;
	const Bool rauSweep = rauSweepLaserOn();
	if (onlyIfInactive && rauSweep && m_active && now < m_endFrame)
		return;
	if (drawsASide())
		m_fromLeft = GameLogicRandomValueReal(0.0f, 1.0f) < 0.5f;
	if (!d->m_sweepWeapon)
	{
		// (the Terror Drone's, all there is in Red Alert 3) it hurts nobody: seen only
		m_origin = *getObject()->getPosition();
		m_targetPos = target;
		m_active = TRUE;
		m_startFrame = now;
		m_endFrame = now + std::max<UnsignedInt>(lifetime, 1u);
		if (showsSparks() && (d->m_sweepFX != nullptr || d->m_veteranSweepFX != nullptr))
			setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
		return;
	}
	Object *obj = getObject();
	const Coord3D *pos = obj->getPosition();
	if ((d->m_sweepOptions & 8u) != 0)
	{
		const Real base = obj->getOrientation();
		const Real a = base + d->m_sweepAngle;
		m_origin = *pos;
		m_targetPos.set(pos->x + DETMATH_cosf(a) * d->m_radius, pos->y + DETMATH_sinf(a) * d->m_radius, pos->z);
	}
	else
	{
		const Real dx = target.x - pos->x, dy = target.y - pos->y, dz = target.z - pos->z;
		const Real len = sqrtf(dx * dx + dy * dy + dz * dz);
		const Real ux = len > 1e-4f ? dx / len : DETMATH_cosf(obj->getOrientation());
		const Real uy = len > 1e-4f ? dy / len : DETMATH_sinf(obj->getOrientation());
		if ((d->m_sweepOptions & 2u) != 0)
		{
			m_origin.set(target.x - ux * d->m_radius, target.y - uy * d->m_radius, target.z);
			m_targetPos.set(target.x + ux * d->m_radius, target.y + uy * d->m_radius, target.z);
		}
		else
		{
			m_origin.set(target.x - uy * d->m_radius, target.y + ux * d->m_radius, target.z);
			m_targetPos.set(target.x + uy * d->m_radius, target.y - ux * d->m_radius, target.z);
		}
	}
	if (rauSweep && (d->m_sweepOptions & 4u) != 0 && GameLogicRandomValueReal(0.0f, 1.0f) < 0.5f)
		std::swap(m_origin, m_targetPos);
	m_active = TRUE;
	m_startFrame = now;
	m_endFrame = m_startFrame + std::max<UnsignedInt>(lifetime, 1u);
	m_lastLaserFireFrame = ~0u;
	setWakeFrame(obj, UPDATE_SLEEP_NONE);
}

//-------------------------------------------------------------------------------------------------
/** 7C3E80, 6E3710, 703F40 (E1): the beam's end goes from one side of the target, Radius off square to the way there, to the other in its Lifetime; there, and
	* again SweepFXTimeout after, its SweepFXList is shown, turned the way the beam goes; a HEROIC's its VeteranSweepFXList when there is one. It stops as its
	* statuses no longer fit (7C3B30). (Not here: 7C3B30 also stops it when its weapon is at another target) */
Bool RA3SweepingLaserStateModule::sparks()
{
	const RA3SweepingLaserStateModuleData *d = getRA3SweepingLaserStateModuleData();
	const Object *obj = getObject();
	const UnsignedInt now = TheGameLogic->getFrame();
	if (now > m_endFrame || obj->isEffectivelyDead() || !statusesFit())
		return FALSE;
	const SageFXList *fx = d->m_veteranSweepFX != nullptr && obj->getVeterancyLevel() == LEVEL_HEROIC ? d->m_veteranSweepFX : d->m_sweepFX;
	if (fx == nullptr)
		return TRUE;
	if (m_sparkWait > 0)
	{
		--m_sparkWait;
		return TRUE;
	}
	m_sparkWait = (Int)((Real)d->m_sweepFXTimeoutMs * 0.001f * LOGICFRAMES_PER_SECONDS_REAL);
	const Real wx = m_targetPos.x - m_origin.x, wy = m_targetPos.y - m_origin.y, wz = m_targetPos.z - m_origin.z;
	const Real sqr = (wz * wz + wy * wy) + wx * wx, inv = sqr > 0.0001f ? 1.0f / sqrtf(sqr) : 0.0f;
	const Real ux = sqr > 0.0001f ? wx * inv : 1.0f, uy = wy * inv;
	const Real left = (Real)(m_endFrame - now) / (Real)(m_endFrame - m_startFrame), part = m_fromLeft ? 1.0f - left : left;
	const Real off = d->m_radius * (2.0f * part - 1.0f);
	const Coord3D at = { m_targetPos.x + uy * off, m_targetPos.y - ux * off, m_targetPos.z };
	Vector3 way(at.x - m_origin.x, at.y - m_origin.y, at.z - m_origin.z);
	if (way.Length2() <= 0.0001f)
		way.Set(1.0f, 0.0f, 0.0f);
	way.Normalize();
	Matrix3D turned;
	turned.buildTransformMatrix(Vector3(at.x, at.y, at.z), way);
	SageFXList::doFXPos(fx, &at, &turned);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3SweepingLaserStateModule::update()
{
	const RA3SweepingLaserStateModuleData *d = getRA3SweepingLaserStateModuleData();
	Object *obj = getObject();
	if (m_active && d->m_sweepWeapon == nullptr && showsSparks())
	{
		m_active = sparks();
		return m_active ? UPDATE_SLEEP_NONE : UPDATE_SLEEP_FOREVER;
	}
	if (!m_active || obj->isEffectivelyDead())
	{
		m_active = FALSE;
		return UPDATE_SLEEP_FOREVER;
	}
	const UnsignedInt now = TheGameLogic->getFrame();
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
		pt.x = m_origin.x + (m_targetPos.x - m_origin.x) * frac;
		pt.y = m_origin.y + (m_targetPos.y - m_origin.y) * frac;
		pt.z = m_origin.z + (m_targetPos.z - m_origin.z) * frac;
		if ((d->m_followTerrain || rauSweepLaserOn()) && TheTerrainLogic)
		{
			Real sea = 0.0f;
			pt.z = TheTerrainLogic->getGroundHeight(pt.x, pt.y);
			if ((d->m_followTerrain || endsOnWater()) && TheTerrainLogic->isUnderwater(pt.x, pt.y, &sea) && sea > pt.z)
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

//-------------------------------------------------------------------------------------------------
void RA3SweepingLaserStateModule::crc( Xfer *xfer )
{
	RA3LaserStateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3SweepingLaserStateModule::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	RA3LaserStateModule::xfer( xfer );
	xfer->xferUnsignedInt( &m_lastLaserFireFrame );
}

//-------------------------------------------------------------------------------------------------
void RA3SweepingLaserStateModule::loadPostProcess()
{
	RA3LaserStateModule::loadPostProcess();
}
