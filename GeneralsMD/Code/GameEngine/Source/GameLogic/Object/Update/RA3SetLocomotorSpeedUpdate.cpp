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

#include "GameLogic/Module/RA3SetLocomotorSpeedUpdate.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Xfer.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Object.h"
#include "Common/LogicSwitch.h"	// (rules 4, E47: initialStance)
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/Damage.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/RA3Locomotor.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/TerrainLogic.h"
#include "WWMath/DetMath.h"

//=================================================================================================
// RA3SetLocomotorSpeedUpdate (IDA 0x007ABED0)
//=================================================================================================
static void parseSetLocoSpeedFilter( INI *ini, void *, void *store, const void * )
{
	static_cast<WeaponObjectFilter *>( store )->parse( ini );
}

void RA3SetLocomotorSpeedUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "Type",                           INI::parseInt,                 nullptr, offsetof(RA3SetLocomotorSpeedUpdateModuleData, m_type) },
		{ "LocomotorSpeedToSet",            INI::parseReal,                nullptr, offsetof(RA3SetLocomotorSpeedUpdateModuleData, m_speedToSet) },
		{ "LocomotorDeltaPerUpdate",        INI::parseReal,                nullptr, offsetof(RA3SetLocomotorSpeedUpdateModuleData, m_deltaPerUpdate) },
		{ "OtherScaredScanRangeMultiplier", INI::parseReal,                nullptr, offsetof(RA3SetLocomotorSpeedUpdateModuleData, m_otherScaredScanRangeMultiplier) },
		{ "ObjectFilterRange",              INI::parseReal,                nullptr, offsetof(RA3SetLocomotorSpeedUpdateModuleData, m_range) },
		{ "UpdatePeriod",                   INI::parseDurationUnsignedInt, nullptr, offsetof(RA3SetLocomotorSpeedUpdateModuleData, m_updatePeriod) },
		{ "VisionArc",                      INI::parseAngleReal,           nullptr, offsetof(RA3SetLocomotorSpeedUpdateModuleData, m_visionArc) },
		{ "Filter",                         parseSetLocoSpeedFilter,       nullptr, offsetof(RA3SetLocomotorSpeedUpdateModuleData, m_filter) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

RA3SetLocomotorSpeedUpdate::RA3SetLocomotorSpeedUpdate( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData )
{
	const RA3SetLocomotorSpeedUpdateModuleData *d = getRA3SetLocomotorSpeedUpdateModuleData();
	const Bool active = (d->m_type == 1 && d->m_range > 0.0f);
	setWakeFrame(getObject(), active ? UPDATE_SLEEP(std::max<UnsignedInt>(1u, d->m_updatePeriod)) : UPDATE_SLEEP_FOREVER);
}

RA3SetLocomotorSpeedUpdate::~RA3SetLocomotorSpeedUpdate()
{
}

UpdateSleepTime RA3SetLocomotorSpeedUpdate::update()
{
	Object *obj = getObject();
	const RA3SetLocomotorSpeedUpdateModuleData *d = getRA3SetLocomotorSpeedUpdateModuleData();
	if (obj == nullptr || obj->isEffectivelyDead() || d->m_type != 1 || d->m_range <= 0.0f)
		return UPDATE_SLEEP_FOREVER;
	if (!RA3Pathfinder::ra3Rules4Game() || (GGC_LOGIC_ENV("GGC_RAU_AI_FSM_OLD") && GGC_LOGIC_ENV("GGC_RAU_AI_FSM_OLD")[0] == '1'))
		return UPDATE_SLEEP_FOREVER;

	RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(obj);
	RA3Locomotor *loco = ai ? ai->getRA3CurLocomotor() : nullptr;
	if (loco != nullptr)
	{
		const Real topSpeed = loco->getRA3TopSpeed(obj->getBodyModule() ? obj->getBodyModule()->getDamageState() : BODY_PRISTINE);
		const Coord3D *myPos = obj->getPosition();
		const Real myOrient = obj->getOrientation();
		const Real halfArc = 0.5f * d->m_visionArc;
		Bool matched = FALSE;
		SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(myPos, d->m_range, FROM_CENTER_2D);
		MemoryPoolObjectHolder hold(iter);
		for (Object *other = iter->first(); other != nullptr; other = iter->next())
		{
			if (other == obj || other->isEffectivelyDead())
				continue;
			if (d->m_filter.isSet() && !d->m_filter.matches(other, obj))
				continue;
			if (d->m_visionArc < TWO_PI - 1e-3f)
			{
				const Real ang = DETMATH_atan2(other->getPosition()->y - myPos->y, other->getPosition()->x - myPos->x);
				Real diff = stdAngleDiff(ang, myOrient);
				if ((Real)fabs(diff) > halfArc)
					continue;
			}
			matched = TRUE;
			break;
		}

		const Real cur = (m_curSpeedCap >= 0.0f) ? m_curSpeedCap : topSpeed;
		const Real target = matched ? std::max(0.1f, d->m_speedToSet) : topSpeed;
		const Real step = d->m_deltaPerUpdate > 0.0f ? d->m_deltaPerUpdate : (Real)fabs(target - cur);
		Real nextSpeed = target;
		if ((Real)fabs(target - cur) > step)
			nextSpeed = cur + (target > cur ? step : -step);
		if (!matched && nextSpeed >= topSpeed - 1e-3f)
		{
			m_curSpeedCap = -1.0f;
			loco->setRA3SpeedCap(-1.0f);
		}
		else
		{
			m_curSpeedCap = std::max(0.1f, nextSpeed);
			loco->setRA3SpeedCap(m_curSpeedCap);
		}
	}
	return UPDATE_SLEEP(std::max<UnsignedInt>(1u, d->m_updatePeriod));
}

void RA3SetLocomotorSpeedUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

void RA3SetLocomotorSpeedUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	xfer->xferReal(&m_curSpeedCap);
}

void RA3SetLocomotorSpeedUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
