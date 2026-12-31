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

#include "GameLogic/Module/RA3DamageSphereUpdate.h"
#include "Common/LogicSwitch.h"
#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/WeaponSet.h"
#include "GameLogic/RA3Weapon/RA3Weapon.h"
#include "GameLogic/RA3Weapon/RA3WeaponSet.h"

#include <algorithm>

namespace
{
void parseSphereFilter(INI *ini, void *, void *store, const void *)
{
	static_cast<WeaponObjectFilter *>(store)->parse(ini);
}

Bool rauBeamSphereOn()
{
	const char *compatOld = CSE_LOGIC_ENV("CSE_RAU_COMPAT_OLD");
	const char *beamOld = CSE_LOGIC_ENV("CSE_RAU_BEAM_ABILITY_OLD");
	return !(compatOld && compatOld[0] == '1') && !(beamOld && beamOld[0] == '1');
}
}

//-------------------------------------------------------------------------------------------------
void RA3DamageSphereUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "Radius", INI::parseReal, nullptr, offsetof(RA3DamageSphereUpdateModuleData, m_radius) },
		{ "MaxRadius", INI::parseReal, nullptr, offsetof(RA3DamageSphereUpdateModuleData, m_maxRadius) },
		{ "SphereUnpackTime", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3DamageSphereUpdateModuleData, m_sphereUnpackTime) },
		{ "SphereDuration", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3DamageSphereUpdateModuleData, m_sphereDuration) },
		{ "SphereScanInterval", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3DamageSphereUpdateModuleData, m_sphereScanInterval) },
		{ "SphereExpansionPerSecond", INI::parseReal, nullptr, offsetof(RA3DamageSphereUpdateModuleData, m_sphereExpansionPerSec) },
		{ "SphereUnpackConditions", ModelConditionFlags::parseFromINI, nullptr, offsetof(RA3DamageSphereUpdateModuleData, m_sphereUnpackConditions) },
		{ "SphereActiveConditions", ModelConditionFlags::parseFromINI, nullptr, offsetof(RA3DamageSphereUpdateModuleData, m_sphereActiveConditions) },
		{ "SphereUnpackStatus", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3DamageSphereUpdateModuleData, m_sphereUnpackStatus) },
		{ "SphereActiveStatus", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3DamageSphereUpdateModuleData, m_sphereActiveStatus) },
		{ "SweepWeapon", INI::parseWeaponTemplate, nullptr, offsetof(RA3DamageSphereUpdateModuleData, m_sweepWeapon) },
		{ "Filter", parseSphereFilter, nullptr, offsetof(RA3DamageSphereUpdateModuleData, m_filter) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3DamageSphereUpdate::RA3DamageSphereUpdate( Thing *thing, const ModuleData *moduleData )
	: UpdateModule( thing, moduleData )
{
	setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
}

//-------------------------------------------------------------------------------------------------
RA3DamageSphereUpdate::~RA3DamageSphereUpdate()
{
}

//-------------------------------------------------------------------------------------------------
void RA3DamageSphereUpdate::onObjectCreated()
{
	const RA3DamageSphereUpdateModuleData *d = getRA3DamageSphereUpdateModuleData();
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
		m_lastFireFrame = m_startFrame;
		setWakeFrame(obj, UPDATE_SLEEP_NONE);
	}
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3DamageSphereUpdate::update()
{
	const RA3DamageSphereUpdateModuleData *d = getRA3DamageSphereUpdateModuleData();
	Object *obj = getObject();
	if (!m_active || obj->isEffectivelyDead())
	{
		m_active = FALSE;
		return UPDATE_SLEEP_FOREVER;
	}
	const UnsignedInt now = TheGameLogic->getFrame();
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
		m_lastFireFrame = now;
	}
	if (rauBeamSphereOn())
	{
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
		if (now >= m_lastFireFrame)
		{
			m_lastFireFrame = now + perOrig;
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
					if (!RA3WeaponSet::antiMaskTakes(d->m_sweepWeapon->getAntiMask(), o, RA3WeaponTemplate::of(d->m_sweepWeapon).getForbiddenAntiMask()))
						continue;
					targets.push_back(o);
				}
				for (Object *o : targets)
				{
					if (!o->isEffectivelyDead())
						TheRA3WeaponStore->createAndForceFireTempWeapon(d->m_sweepWeapon, obj, o);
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
	if (d->m_sweepWeapon && now >= m_lastFireFrame)
	{
		m_lastFireFrame = now + std::max<UnsignedInt>(1u, d->m_sphereScanInterval);
		SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(obj->getPosition(), m_done, FROM_BOUNDINGSPHERE_3D, nullptr);
		MemoryPoolObjectHolder hold(iter);
		std::vector<Object *> targets;
		for (Object *o = iter->first(); o; o = iter->next())
		{
			if (o == obj || o->isEffectivelyDead())
				continue;
			if (d->m_filter.isSet() && !d->m_filter.matches(o, obj))
				continue;
			if (!RA3WeaponSet::antiMaskTakes(d->m_sweepWeapon->getAntiMask(), o, RA3WeaponTemplate::of(d->m_sweepWeapon).getForbiddenAntiMask()))
				continue;
			targets.push_back(o);
		}
		for (Object *o : targets)
		{
			if (!o->isEffectivelyDead())
				TheRA3WeaponStore->createAndForceFireTempWeapon(d->m_sweepWeapon, obj, o);
			if (obj->isEffectivelyDead())
				break;
		}
	}
	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
void RA3DamageSphereUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3DamageSphereUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	xfer->xferBool( &m_active );
	xfer->xferBool( &m_sphereUnpacked );
	xfer->xferUnsignedInt( &m_startFrame );
	xfer->xferUnsignedInt( &m_endFrame );
	xfer->xferUnsignedInt( &m_lastFireFrame );
	xfer->xferReal( &m_done );
}

//-------------------------------------------------------------------------------------------------
void RA3DamageSphereUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
