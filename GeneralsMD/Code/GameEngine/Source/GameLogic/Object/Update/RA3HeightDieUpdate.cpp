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
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/RA3HeightDieUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3ShapeTest.h"
#include "GameLogic/TerrainLogic.h"

#include <cstdio>
#include <cstdlib>

namespace
{
Bool ra3HdTopOn()
{
	if (!TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_HEIGHT_DIE_TOP_OLD");
	return !(old != nullptr && old[0] == '1');
}

Bool ra3HdCircleOn()
{
	if (!TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_HEIGHT_DIE_CIRCLE_OLD");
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
	const char *v = GGC_LOGIC_ENV("GGC_RA3_HEIGHT_DIE_OLD");
	return TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

//-------------------------------------------------------------------------------------------------
void RA3HeightDieUpdate::onObjectCreated()
{
	if (m_drivenByFaller)
	{
		setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
	}
	else if (ra3HeightDieOn())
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
Bool RA3HeightDieUpdate::evaluateHeightDie()
{
	if (!ra3HeightDieOn())
		return FALSE;
	const RA3HeightDieUpdateModuleData *d = getRA3HeightDieUpdateModuleData();
	Object *obj = getObject();
	const Coord3D pos = *obj->getPosition();
	const UnsignedInt now = TheGameLogic->getFrame();
	if (!m_started)
	{
		m_started = TRUE;
		m_startFrame = now + d->m_initialDelayFrames;
	}
	if (now < m_startFrame || obj->isContained() || m_died || obj->isEffectivelyDead())
	{
		m_lastZ = pos.z;
		return FALSE;
	}
	const Bool directionOK = !d->m_onlyWhenMovingDown || pos.z < m_lastZ;
	Real ground = TheTerrainLogic->getGroundHeight(pos.x, pos.y);
	Real water = 0.0f;
	if (TheTerrainLogic->isUnderwater(pos.x, pos.y, &water))
		ground = water;
	if (d->m_targetHeightIncludesStructures)
	{
		const PathfindLayerEnum layer = TheTerrainLogic->getHighestLayerForDestination(&pos);
		if (layer != LAYER_GROUND)
		{
			const Real layerHeight = TheTerrainLogic->getLayerHeight(pos.x, pos.y, layer);
			if (layerHeight > ground)
				ground = layerHeight;
		}
	}
	Real threshold = ground + d->m_targetHeight;
	Real tallest = 0.0f;
	if (d->m_targetHeightIncludesStructures)
	{
		PartitionFilterAcceptByKindOf structures(MAKE_KINDOF_MASK(KINDOF_STRUCTURE), KINDOFMASK_NONE);
		PartitionFilter *filters[] = { &structures, nullptr };
		const Bool ra3Circle = ra3HdCircleOn();
		SimpleObjectIterator *iter = ra3Circle
			? ThePartitionManager->iterateObjectsInRange(&pos, obj->getGeometryInfo().getBoundingCircleRadius(), FROM_BOUNDINGSPHERE_3D, filters)
			: ThePartitionManager->iterateObjectsInRange(obj, obj->getGeometryInfo().getBoundingSphereRadius(), FROM_BOUNDINGSPHERE_3D, filters);
		MemoryPoolObjectHolder hold(iter);
		for (Object *other = iter->first(); other; other = iter->next())
		{
			if (other == obj)
				continue;
			Real h = other->getGeometryInfo().getMaxHeightAbovePosition();
			if (ra3HdTopOn())
			{
				h = 0.0f;
				for (Int k = 0, n = RA3ShapeTest::shapeCount(other); k < n; ++k)
				{
					RA3ShapeTest::Placed s;
					RA3ShapeTest::placeShape(other, k, s);
					if (s.zHi - other->getPosition()->z > h)
						h = s.zHi - other->getPosition()->z;
				}
			}
			if (h > tallest)
				tallest = h;
		}
		if (tallest > d->m_targetHeight)
			threshold = tallest + ground;
	}
	m_lastZ = pos.z;
	if (!(threshold > pos.z && directionOK))
		return FALSE;
	if (d->m_snapToGroundOnDeath || ground > pos.z)
	{
		Coord3D at = pos;
		at.z = ground;
		obj->setPosition(&at);
	}
	static const Bool log = getenv("GGC_RA3_BALLOON_LOG") && getenv("GGC_RA3_BALLOON_LOG")[0] == '1';
	if (log)
		fprintf(stderr, "[ra3balloon] f%u %s %u heightdie z %.4f ground %.4f threshold %.4f tallest %.4f kill\n", now,
			obj->getTemplate()->getName().str(), (unsigned)obj->getID(), (double)pos.z, (double)ground, (double)threshold, (double)tallest);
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
