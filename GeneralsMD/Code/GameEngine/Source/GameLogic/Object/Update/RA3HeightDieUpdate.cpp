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

// ---------------------------------------------------------------------------
// RA3HeightDieUpdate.cpp -- 1:1 module for HeightDieUpdate.xsd
// (retail HeightDieUpdate ctor 0x006F2090, update 0x007AAAE0, hash 0x7517FE52).
// ---------------------------------------------------------------------------

#include "PreRTS.h"
#include "Common/LogicSwitch.h"

#include "Common/GlobalData.h"
#include "Common/INI.h"
#include "Common/NameKeyGenerator.h"
#include "Common/SageGame.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/RA3HeightDieUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3ShapeTest.h"
#include "GameLogic/TerrainLogic.h"

#include <cstdio>
#include <cstdlib>

#include <algorithm>

namespace
{
Bool ra3HdTopOn()
{
	if (!TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = CSE_LOGIC_ENV("CSE_RA3_HEIGHT_DIE_TOP_OLD");
	return !(old != nullptr && old[0] == '1');
}

Bool ra3HdCircleOn()
{
	if (!TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = CSE_LOGIC_ENV("CSE_RA3_HEIGHT_DIE_CIRCLE_OLD");
	return !(old != nullptr && old[0] == '1');
}
}

//-------------------------------------------------------------------------------------------------
void RA3HeightDieUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "TargetHeight",                   INI::parseReal,                nullptr, offsetof(RA3HeightDieUpdateModuleData, m_targetHeight) },
		{ "InitialDelay",                   INI::parseDurationUnsignedInt, nullptr, offsetof(RA3HeightDieUpdateModuleData, m_initialDelayFrames) },
		{ "InitialDelayFrames",             INI::parseUnsignedInt,         nullptr, offsetof(RA3HeightDieUpdateModuleData, m_initialDelayFrames) },
		{ "TargetHeightIncludesStructures", INI::parseBool,                nullptr, offsetof(RA3HeightDieUpdateModuleData, m_targetHeightIncludesStructures) },
		{ "OnlyWhenMovingDown",             INI::parseBool,                nullptr, offsetof(RA3HeightDieUpdateModuleData, m_onlyWhenMovingDown) },
		{ "SnapToGroundOnDeath",            INI::parseBool,                nullptr, offsetof(RA3HeightDieUpdateModuleData, m_snapToGroundOnDeath) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3HeightDieUpdate::RA3HeightDieUpdate( Thing *thing, const ModuleData *moduleData )
	: UpdateModule( thing, moduleData )
{
	if (!ra3HeightDieOn() || !RA3ObjectExtension::looksWhenMade())		// (6F2090, E2: no frame)
		setWakeFrame( getObject(), UPDATE_SLEEP_FOREVER );
}

//-------------------------------------------------------------------------------------------------
RA3HeightDieUpdate::~RA3HeightDieUpdate()
{
}

//-------------------------------------------------------------------------------------------------
RA3HeightDieUpdate *RA3HeightDieUpdate::of( const Object *obj )
{
	static const NameKeyType key = NAMEKEY("RA3HeightDieUpdate");
	return obj ? static_cast<RA3HeightDieUpdate *>(obj->findUpdateModule(key)) : nullptr;
}

//-------------------------------------------------------------------------------------------------
Bool RA3HeightDieUpdate::ra3HeightDieOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_HEIGHT_DIE_OLD");
	return TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

//-------------------------------------------------------------------------------------------------
Bool RA3HeightDieUpdate::fallsByMover()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_BALLOON_MOVER_OLD");
	return ra3HeightDieOn() && !Sage::tiberiumGame() && !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/// (7AAAE0 answers 1: each frame)
void RA3HeightDieUpdate::onObjectCreated()
{
	if (m_drivenByFaller)
	{
		setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
	}
	else if (ra3HeightDieOn() && !RA3ObjectExtension::looksWhenMade())
	{
		setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
	}
}

//-------------------------------------------------------------------------------------------------
void RA3HeightDieUpdate::setDrivenByDescent(Bool driven)
{
	m_drivenByFaller = driven;
	if (driven)
		setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
	else if (ra3HeightDieOn())
		setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
}

//-------------------------------------------------------------------------------------------------
/// (7AAAE0, E1) what it could come down on at that place: the ground, or water over it, or a bridge above both
static Real floorBelow(const Coord3D &pos, Bool bridges)
{
	Real floor = TheTerrainLogic->getGroundHeight(pos.x, pos.y);
	Real water = 0.0f;
	if (TheTerrainLogic->isUnderwater(pos.x, pos.y, &water))
		floor = water;
	const PathfindLayerEnum layer = bridges ? TheTerrainLogic->getHighestLayerForDestination(&pos) : LAYER_GROUND;
	if (layer != LAYER_GROUND)
		floor = std::max(floor, TheTerrainLogic->getLayerHeight(pos.x, pos.y, layer));
	return floor;
}

//-------------------------------------------------------------------------------------------------
/// (7AAAE0, E1) the height of the tallest building that touches its bounding circle; 0: none
static Real tallestAround(const Object *obj, const Coord3D &pos)
{
	const GeometryInfo &shape = obj->getGeometryInfo();
	PartitionFilterAcceptByKindOf structures(MAKE_KINDOF_MASK(KINDOF_STRUCTURE), KINDOFMASK_NONE);
	PartitionFilter *filters[] = { &structures, nullptr };
	SimpleObjectIterator *iter = ra3HdCircleOn()
		? ThePartitionManager->iterateObjectsInRange(&pos, shape.getBoundingCircleRadius(), FROM_BOUNDINGSPHERE_3D, filters)
		: ThePartitionManager->iterateObjectsInRange(obj, shape.getBoundingSphereRadius(), FROM_BOUNDINGSPHERE_3D, filters);
	MemoryPoolObjectHolder hold(iter);
	Real tallest = 0.0f;
	for (Object *other = iter->first(); other; other = iter->next())
	{
		if (other == obj)
			continue;
		if (!ra3HdTopOn())
		{
			tallest = std::max(tallest, other->getGeometryInfo().getMaxHeightAbovePosition());
			continue;
		}
		for (Int k = 0, n = RA3ShapeTest::shapeCount(other); k < n; ++k)
		{
			RA3ShapeTest::Placed part;
			RA3ShapeTest::placeShape(other, k, part);
			tallest = std::max(tallest, part.zHi - other->getPosition()->z);
		}
	}
	return tallest;
}

//-------------------------------------------------------------------------------------------------
/** (7AAAE0, E1) from InitialDelay after its first look on, unless something carries it: below TargetHeight over the floor (the ground, the water, with
	* TargetHeightIncludesStructures a bridge), or below the top of the tallest building that touches it when that is over TargetHeight, it dies, set down
	* on the floor when it is under it or SnapToGroundOnDeath. OnlyWhenMovingDown (no data): only when it is lower than at its last look; one it has not
	* looked at yet was at -1 (CSE_RA3_HEIGHT_DIE_LAST_OLD=1: looked at while InitialDelay runs too). TRUE: it died */
Bool RA3HeightDieUpdate::evaluateHeightDie()
{
	if (!ra3HeightDieOn())
		return FALSE;
	const RA3HeightDieUpdateModuleData *d = getRA3HeightDieUpdateModuleData();
	Object *obj = getObject();
	const UnsignedInt now = TheGameLogic->getFrame();
	const Coord3D pos = *obj->getPosition();
	const char *lastOld = CSE_LOGIC_ENV("CSE_RA3_HEIGHT_DIE_LAST_OLD");
	const Bool looksEarly = lastOld != nullptr && lastOld[0] == '1';
	if (!m_started)
	{
		m_started = TRUE;
		m_startFrame = now + d->m_initialDelayFrames;
		if (!looksEarly)
			m_lastZ = -1.0f;
	}
	if (now < m_startFrame && !looksEarly)
		return FALSE;
	const Real before = m_lastZ;
	m_lastZ = pos.z;
	if (now < m_startFrame)
		return FALSE;
	if (obj->isContained() || m_died || obj->isEffectivelyDead())
		return FALSE;

	const Real floor = floorBelow(pos, d->m_targetHeightIncludesStructures);
	const Real tallest = d->m_targetHeightIncludesStructures ? tallestAround(obj, pos) : 0.0f;
	const Real least = tallest > d->m_targetHeight ? tallest + floor : floor + d->m_targetHeight;
	if (pos.z >= least || (d->m_onlyWhenMovingDown && pos.z >= before))
		return FALSE;

	if (d->m_snapToGroundOnDeath || pos.z < floor)
	{
		Coord3D down = pos;
		down.z = floor;
		obj->setPosition(&down);
	}
	static const Bool log = getenv("CSE_RA3_BALLOON_LOG") && getenv("CSE_RA3_BALLOON_LOG")[0] == '1';
	if (log)
		fprintf(stderr, "[ra3balloon] f%u %s %u heightdie z %.4f ground %.4f threshold %.4f tallest %.4f kill\n", now,
			obj->getTemplate()->getName().str(), (unsigned)obj->getID(), (double)pos.z, (double)floor, (double)least, (double)tallest);
	m_died = TRUE;
	obj->kill();
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3HeightDieUpdate::update()
{
	if (m_drivenByFaller || m_died || getObject()->isEffectivelyDead())
		return UPDATE_SLEEP_FOREVER;
	return evaluateHeightDie() ? UPDATE_SLEEP_FOREVER : UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
void RA3HeightDieUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3HeightDieUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	xfer->xferBool( &m_started );
	xfer->xferUnsignedInt( &m_startFrame );
	xfer->xferBool( &m_died );
	xfer->xferReal( &m_lastZ );
	xfer->xferBool( &m_drivenByFaller );
}

//-------------------------------------------------------------------------------------------------
void RA3HeightDieUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
