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

#include "GameLogic/Module/RA3StoreCurrentStateUpdate.h"
#include "Common/LogicSwitch.h"
#include "Common/SageGame.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Xfer.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"

namespace
{
Bool ra3StoreStateTruncOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_TIMEBELT_TRUNC_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}
} // namespace

void RA3StoreCurrentStateUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "SourceId", INI::parseAsciiString, nullptr, offsetof(RA3StoreCurrentStateUpdateModuleData, m_sourceId) },
		{ "SnapshotInterval", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3StoreCurrentStateUpdateModuleData, m_interval) },
		{ "SnapshotIntervalR4", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3StoreCurrentStateUpdateModuleData, m_intervalR4) },
		{ "MaxTime", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3StoreCurrentStateUpdateModuleData, m_maxTime) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

RA3StoreCurrentStateUpdate::RA3StoreCurrentStateUpdate( Thing *thing, const ModuleData *moduleData )
	: UpdateModule( thing, moduleData )
{
	if (!RA3ObjectExtension::looksWhenMade())		// (710C80, E2: no frame)
		setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
}

RA3StoreCurrentStateUpdate::~RA3StoreCurrentStateUpdate() {}

RA3StoreCurrentStateUpdate *RA3StoreCurrentStateUpdate::of( const Object *obj, const AsciiString &moduleId )
{
	if (!obj)
		return nullptr;
	static const NameKeyType key = NAMEKEY("RA3StoreCurrentStateUpdate");
	RA3StoreCurrentStateUpdate *first = nullptr;
	for (BehaviorModule **m = obj->getBehaviorModules(); m && *m; ++m)
	{
		if ((*m)->getModuleNameKey() == key)
		{
			RA3StoreCurrentStateUpdate *u = static_cast<RA3StoreCurrentStateUpdate *>(*m);
			if (moduleId.isNotEmpty() && u->getRA3StoreCurrentStateUpdateModuleData()->m_sourceId == moduleId)
				return u;
			if (!first)
				first = u;
		}
	}
	return first;
}

void RA3StoreCurrentStateUpdate::onObjectCreated()
{
	m_snapshots.clear();
	m_next = 0;
}

Bool RA3StoreCurrentStateUpdate::ringOn() const
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_TIMEBELT_RING_OLD");
	return getRA3StoreCurrentStateUpdateModuleData()->m_sleepSeconds > 0.0f && RA3Pathfinder::ra3Rules4Game() &&
		!Sage::tiberiumGame() && !(old != nullptr && old[0] == '1');
}

/** (710D90 E2) the original's bug, kept: the frames asked for are divided by the sleep in SECONDS, so ten seconds back at 0.25 s is 600
	places, not 50; a place before the ring's start is taken as unsigned and folded into the ring. From there on to the first that
	holds a live object's state: in a ring of 75, one every 3 frames, the 29th back (84 to 86 frames, 5.7 s); with fewer than 29 the oldest */
const RA3StoreCurrentStateUpdate::Snapshot *RA3StoreCurrentStateUpdate::ringBack( UnsignedInt framesBack ) const
{
	const UnsignedInt places = (UnsignedInt)m_snapshots.size();
	if (places == 0)
		return nullptr;
	const Real steps = (Real)(Int)framesBack / getRA3StoreCurrentStateUpdateModuleData()->m_sleepSeconds;
	UnsignedInt place = (UnsignedInt)(Int)((Real)(Int)m_next - steps);
	for (UnsignedInt looked = 0; place != m_next && looked <= places; ++looked, ++place)
	{
		place %= places;
		if (m_snapshots[place].health > 0.0f)
			break;
	}
	return &m_snapshots[place % places];
}

const RA3StoreCurrentStateUpdate::Snapshot *RA3StoreCurrentStateUpdate::findSnapshotStepsBack( UnsignedInt stepsBack ) const
{
	if (ringOn())
		return ringBack(stepsBack);
	if (m_snapshots.empty())
		return nullptr;
	const UnsignedInt now = TheGameLogic->getFrame();
	for (const Snapshot &s : m_snapshots)
		if (s.frame + stepsBack >= now)
			return &s;
	return &m_snapshots.back();
}

void RA3StoreCurrentStateUpdate::resetSnapshotsAndWake()
{
	m_snapshots.clear();
	setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
}

/// (C1F404: 70A190, HELD, PARALYZED, EMP, UNMANNED, E1 + E2) it remembers where a transport took her too. GGC_RA3_TIMEBELT_DISABLED_OLD=1: not while
/// she is disabled by any of them
DisabledMaskType RA3StoreCurrentStateUpdate::getDisabledTypesToProcess() const
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_TIMEBELT_DISABLED_OLD");
	if (!Sage::isRedAlert3Family() || !RA3Pathfinder::ra3Rules4Game() || (old != nullptr && old[0] == '1'))
		return UpdateModule::getDisabledTypesToProcess();
	return MAKE_DISABLED_MASK4(DISABLED_HELD, DISABLED_PARALYZED, DISABLED_EMP, DISABLED_UNMANNED);
}

UpdateSleepTime RA3StoreCurrentStateUpdate::update()
{
	const RA3StoreCurrentStateUpdateModuleData *d = getRA3StoreCurrentStateUpdateModuleData();
	Object *obj = getObject();
	const Bool ring = ringOn();
	if (!ring && obj->isEffectivelyDead())
		return UPDATE_SLEEP_FOREVER;
	const UnsignedInt now = TheGameLogic->getFrame();
	Snapshot s;
	s.frame = now;
	s.pos = *obj->getPosition();
	s.health = obj->getBodyModule() ? obj->getBodyModule()->getHealth() : 0.0f;
	s.facing = obj->getOrientation();
	s.layer = (Int)obj->getLayer();
	if (ring)
	{
		// (710C80 E1) a place for each frame of MaxTime's whole seconds, though one is only filled every SleepTime
		const UnsignedInt second = (UnsignedInt)LOGICFRAMES_PER_SECOND;
		const UnsignedInt places = d->m_maxTime / second * second;
		if (m_snapshots.size() != places)
		{
			Snapshot none = {};
			m_snapshots.assign(places, none);
			m_next = 0;
		}
		if (places > 0)
		{
			m_snapshots[m_next] = s;
			m_next = (m_next + 1) % places;
		}
	}
	else
		m_snapshots.push_back(s);
	while (!ring && !m_snapshots.empty() && m_snapshots.front().frame + d->m_maxTime < now)
		m_snapshots.erase(m_snapshots.begin());
	const UnsignedInt interval = d->m_intervalR4 != UINT_MAX && ra3StoreStateTruncOn() ? d->m_intervalR4 : d->m_interval;
	return UPDATE_SLEEP(interval > 0 ? interval : 1);
}

void RA3StoreCurrentStateUpdate::crc( Xfer *xfer ) { UpdateModule::crc( xfer ); }

void RA3StoreCurrentStateUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = ringOn() || xfer->getXferMode() == XFER_LOAD ? 3 : 1;	// 2: the facings and the ring's next place; 3: the layers
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	if (version >= 2)
		xfer->xferUnsignedInt( &m_next );
	UnsignedShort count = (UnsignedShort)m_snapshots.size();
	xfer->xferUnsignedShort( &count );
	if (xfer->getXferMode() == XFER_LOAD)
		m_snapshots.resize(count);
	for (Snapshot &s : m_snapshots)
	{
		xfer->xferUnsignedInt( &s.frame );
		xfer->xferCoord3D( &s.pos );
		xfer->xferReal( &s.health );
		if (version >= 2)
			xfer->xferReal( &s.facing );
		if (version >= 3)
			xfer->xferInt( &s.layer );
	}
}

void RA3StoreCurrentStateUpdate::loadPostProcess() { UpdateModule::loadPostProcess(); }
