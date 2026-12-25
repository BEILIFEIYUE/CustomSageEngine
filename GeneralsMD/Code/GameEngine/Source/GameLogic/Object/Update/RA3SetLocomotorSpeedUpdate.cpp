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
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "Common/LogicSwitch.h"	// (rules 4, E47: initialStance)
#include "Common/SageGame.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/Damage.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/LogicRandomValue.h"
#include "GameLogic/RA3Locomotor.h"
#include "GameLogic/RA3Mover.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/TerrainLogic.h"
#include "WWMath/DetMath.h"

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

//=================================================================================================
// SetLocomotorSpeedUpdate (1.12: 6F5660 made, 7ABED0 its update): a civilian's car slows before what it sees ahead
//=================================================================================================
/// GGC_RA3_SCARED_CAR_OLD=1: whatever is in its sight slows it to a speed and back by steps, as before
static Bool scaredCarOld()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_SCARED_CAR_OLD"), *fsmOld = GGC_LOGIC_ENV("GGC_RAU_AI_FSM_OLD");
	return !RA3Pathfinder::ra3Rules4Game() || Sage::tiberiumGame() || (old != nullptr && old[0] == '1') || (fsmOld != nullptr && fsmOld[0] == '1');
}

/// (7199A0, E1) ahead of it, within half its VisionArc. The original's sum is kept as it is: the squares of the way and of the facing
/// (1) are added where they should be multiplied, so what is very near counts as further aside
static Bool aheadInArc( const Object *obj, const Object *other, Real cosHalfArcSquared )
{
	const Real dx = other->getPosition()->x - obj->getPosition()->x, dy = other->getPosition()->y - obj->getPosition()->y;
	const Vector3 face = obj->getTransformMatrix()->Get_X_Vector();
	const Real along = dy * face.Y + dx * face.X;
	return along >= 0.0f && along * along >= (dy * dy + dx * dx + face.Y * face.Y + face.X * face.X) * cosHalfArcSquared;
}

//-------------------------------------------------------------------------------------------------
RA3SetLocomotorSpeedUpdate::RA3SetLocomotorSpeedUpdate( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData )
{
	const RA3SetLocomotorSpeedUpdateModuleData *d = getRA3SetLocomotorSpeedUpdateModuleData();
	if (scaredCarOld())
	{
		const Bool active = (d->m_type == 1 && d->m_range > 0.0f);
		setWakeFrame(getObject(), active ? UPDATE_SLEEP(std::max<UnsignedInt>(1u, d->m_updatePeriod)) : UPDATE_SLEEP_FOREVER);
		return;
	}
	// (6F5660) first at a frame of its first period, drawn
	setWakeFrame(getObject(), UPDATE_SLEEP(std::max(1, GameLogicRandomValue(0, (Int)d->m_updatePeriod))));
}

RA3SetLocomotorSpeedUpdate::~RA3SetLocomotorSpeedUpdate()
{
}

//-------------------------------------------------------------------------------------------------
/** (6DAEF0, 6F5790, E1) something ahead scares it: another car that is scared itself (status 144), alike on or off the map, within
	OtherScaredScanRangeMultiplier times its own radius; or, with an ObjectFilter, one alive that the filter takes within ObjectFilterRange */
Bool RA3SetLocomotorSpeedUpdate::seesDanger() const
{
	const Object *obj = getObject();
	const RA3SetLocomotorSpeedUpdateModuleData *d = getRA3SetLocomotorSpeedUpdateModuleData();
	const Real half = DETMATH_cosf(d->m_visionArc * 0.5f);
	const Real cosSquared = half * half;
	static const Int scared = RA3WeaponStatuses::statusIndex("SCARED_CIVILIAN_CAR");
	for (Int look = 0; look < 2; ++look)
	{
		if (look == 1 && !d->m_filter.isSet())
			break;
		const Real reach = look == 0 ? obj->getGeometryInfo().getBoundingCircleRadius() * d->m_otherScaredScanRangeMultiplier : d->m_range;
		SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(obj->getPosition(), reach, FROM_CENTER_2D);
		MemoryPoolObjectHolder hold(iter);
		for (Object *other = iter->first(); other != nullptr; other = iter->next())
		{
			const Bool takes = look == 0
				? scared >= 0 && RA3WeaponStatuses::isOn(other, scared) && other->isOffMap() == obj->isOffMap()
				: !other->isEffectivelyDead() && d->m_filter.matches(other, obj);
			if (takes && other != obj && aheadInArc(obj, other, cosSquared))
				return TRUE;
		}
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
void RA3SetLocomotorSpeedUpdate::showScared( Bool on )
{
	static const Int look = ModelConditionFlags::getSingleBitFromName("LOCOMOTOR_SCARED");
	RA3WeaponStatuses::set(getObject(), "SCARED_CIVILIAN_CAR", on);
	if (look >= 0 && on)
		getObject()->setModelConditionState((ModelConditionFlagType)look);
	else if (look >= 0)
		getObject()->clearModelConditionState((ModelConditionFlagType)look);
	m_scared = on;
}

//-------------------------------------------------------------------------------------------------
/** 799500 (E1), scared: its speed, a second's, less LocomotorDeltaPerUpdate (none: nothing is done), not below LocomotorSpeedToSet but for the
	first time; that is the locomotor's most (+32: the original compares it with a frame's way, so it holds only near 0) and its speed now
	(78D0E0). 758190, not any more: the most is its set's speed again */
void RA3SetLocomotorSpeedUpdate::slowOrLetGo( RA3AIUpdateInterface *ai, Bool danger )
{
	RA3Locomotor *loco = ai != nullptr ? ai->getRA3CurLocomotor() : nullptr;
	RA3Mover *mover = loco != nullptr ? ai->getRA3Mover() : nullptr;
	const RA3SetLocomotorSpeedUpdateModuleData *d = getRA3SetLocomotorSpeedUpdateModuleData();
	if (loco == nullptr)
		return;
	if (!danger)
	{
		if (!m_scared)
			return;
		loco->setMaxSpeed(loco->getSetSpeed());
		showScared(FALSE);
		return;
	}
	if (d->m_deltaPerUpdate <= 0.0f)
		return;
	const Real second = (Real)LOGICFRAMES_PER_SECOND;
	const Real now = (mover != nullptr ? mover->getLoco().speed : 0.0f) * second;
	if (m_scared && now <= d->m_speedToSet)
		return;
	Real slower = now - d->m_deltaPerUpdate;
	if (m_scared && slower <= d->m_speedToSet)
		slower = d->m_speedToSet;
	loco->setMaxSpeed(slower);
	if (mover != nullptr)
		mover->getLoco().speed = std::max(0.0f, slower / second);
	if (!m_scared)
		showScared(TRUE);
}

//-------------------------------------------------------------------------------------------------
/// 7ABED0 (E1): of the type IN_RANGE_OBJECT_FILTER, slowed while it sees danger, else let go; again after UpdatePeriod
UpdateSleepTime RA3SetLocomotorSpeedUpdate::update()
{
	if (scaredCarOld())
		return ra3OldUpdate();
	const RA3SetLocomotorSpeedUpdateModuleData *d = getRA3SetLocomotorSpeedUpdateModuleData();
	slowOrLetGo(RA3AIUpdateInterface::of(getObject()), d->m_type == 1 && seesDanger());
	return UPDATE_SLEEP(std::max<UnsignedInt>(1u, d->m_updatePeriod));
}

#include "RA3SetLocomotorSpeedUpdateOld.inl"	// (GGC_RA3_SCARED_CAR_OLD=1)

void RA3SetLocomotorSpeedUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

void RA3SetLocomotorSpeedUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 2;	// 2: (+36) scared
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	xfer->xferReal(&m_curSpeedCap);
	if (version >= 2)
		xfer->xferBool(&m_scared);
}

void RA3SetLocomotorSpeedUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
