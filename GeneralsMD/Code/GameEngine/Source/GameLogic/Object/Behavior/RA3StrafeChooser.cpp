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

#include "GameLogic/Module/RA3StrafeChooser.h"
#include "GameLogic/Module/RA3ShieldSphereUpdate.h"
#include "GameLogic/Module/RA3BridgeBuilderBehavior.h"
#include "Common/LogicSwitch.h"
#include "Common/NameKeyGenerator.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameLogic/Damage.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/LogicRandomValue.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/RA3BezierProjectileUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"
#include <cmath>
#include <cstdio>	// OpenCNC (rules 4, E203 12-07, 8c BOMBARD_DRAW) its [drawenter] log
#include <set>
#include "WWMath/DetMath.h"	// OpenCNC (M1): the logic's transcendental functions
#include "GameLogic/RA3Orders.h"	// (S2) commands to units go through here
#include "Common/GlobalData.h"	// OpenCNC (rules 4, E146 12-04) the curve's switch
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/RA3ShapeTest.h"	// OpenCNC (rules 4, E212 12-08, 9-5) the chooser's SPHERE
#include "Common/StateMachine.h"	// OpenCNC (rules 4, E224 12-11, L1 SQUEEZE_KILL) the victim's machine reset when it is let go
#include "Common/ThingFactory.h"	// (E224) the arm objects
#include "GameLogic/Locomotor.h"	// (E224) the pull's speed factor
#include <algorithm>	// (E224) the waiting list's sort
#include "Common/Player.h"	// OpenCNC (rules 4, E241 12-13, BOMBARD_PLAYER_STORE) the player's store
#include "Common/GameState.h"	// OpenCNC (rules 4, E257 12-14, STORE_CONSUME) no store taken while a save is loaded
#include "GameLogic/Module/RA3AttachUpdate.h"	// (E257, SUCK_DESTROY) what is attached to a lifted object goes with it

namespace
{
void parseFilter(INI *ini, void *, void *store, const void *)
{
	static_cast<WeaponObjectFilter *>(store)->parse(ini);
}

Real groundUnder(const Coord3D &p)
{
	return TheTerrainLogic->getGroundHeight(p.x, p.y);
}

Bool hasHeld(const std::vector<ObjectID> &v, ObjectID id)
{
	for (ObjectID h : v)
		if (h == id)
			return TRUE;
	return FALSE;
}

/// OpenCNC (rules 4, E236 12-12, the third cycle's L5 9-4 HEIGHT_DIE_AFTER_STEP: t50e G / BB = R50T-8 / R50T-9, E3) rules 4 and
/// GGC_RA3_HEIGHT_DIE_AFTER_STEP_OLD not 1 (asked only under HEIGHT_DIE's descent)
Bool ra3HdAfterStepOn()
{
	if (!TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_HEIGHT_DIE_AFTER_STEP_OLD");
	return !(old != nullptr && old[0] == '1');
}

/// OpenCNC (rules 4, E236 12-12, L5 9-4 HEIGHT_DIE_TOP: R50-20 (1) = R50D-45, 985C70 E1) rules 4 and GGC_RA3_HEIGHT_DIE_TOP_OLD not 1 (asked
/// only under HEIGHT_DIE)
Bool ra3HdTopOn()
{
	if (!TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_HEIGHT_DIE_TOP_OLD");
	return !(old != nullptr && old[0] == '1');
}

/// OpenCNC (rules 4, E236 12-12, L5 9-4 HEIGHT_DIE_CIRCLE: R50-20 (1) = R50D-45, E2) rules 4 and GGC_RA3_HEIGHT_DIE_CIRCLE_OLD not 1 (asked
/// only under HEIGHT_DIE)
Bool ra3HdCircleOn()
{
	if (!TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_HEIGHT_DIE_CIRCLE_OLD");
	return !(old != nullptr && old[0] == '1');
}

Bool ra3StrafeLog()
{
	static const Bool on = getenv("GGC_RA3_STRAFE_LOG") && getenv("GGC_RA3_STRAFE_LOG")[0] == '1';
	return on;
}
} // namespace

// ================================================================================================
// RA3StrafeChooser (rules 4, E212 12-08, the 12-07 order's 9-5 STRAFE_CHOOSER: R48B-4 fsq48 3, E1)
// ================================================================================================

//-------------------------------------------------------------------------------------------------
void RA3StrafeChooserModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	BehaviorModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "Radius", INI::parseReal, nullptr, offsetof(RA3StrafeChooserModuleData, m_radius) },
		{ "MaxAttacksPerTarget", INI::parseInt, nullptr, offsetof(RA3StrafeChooserModuleData, m_maxAttacks) },
		{ "RandomPositionOnOverflow", INI::parseBool, nullptr, offsetof(RA3StrafeChooserModuleData, m_overflowRandom) },
		{ "Filter", parseFilter, nullptr, offsetof(RA3StrafeChooserModuleData, m_filter) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3StrafeChooser::RA3StrafeChooser( Thing *thing, const ModuleData *moduleData ) : BehaviorModule( thing, moduleData ), m_built(FALSE)
{
}

//-------------------------------------------------------------------------------------------------
RA3StrafeChooser::~RA3StrafeChooser()
{
}

//-------------------------------------------------------------------------------------------------
RA3StrafeChooser *RA3StrafeChooser::of(const Object *obj)
{
	// (a behavior module, not an update: found among its behaviors, as RA3BridgeBuilderBehavior::of)
	if (obj == nullptr)
		return nullptr;
	for (BehaviorModule **m = obj->getBehaviorModules(); *m; ++m)
		if (RA3StrafeChooser *c = dynamic_cast<RA3StrafeChooser *>(*m))
			return c;
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
/** 77D440 (E1): a plane without its AI (+884) gets none; the list made the first time (764350); the next one handed out (6E5670)
	* alive (not +1137 bit 0): its place now; else (dead, or none) with RandomPositionOnOverflow (OverflowOptions bit 0) a point
	* (705660); else none */
//-------------------------------------------------------------------------------------------------
Bool RA3StrafeChooser::pick(const Object *plane, Coord3D &at, Object *&victim)
{
	const RA3StrafeChooserModuleData *d = getRA3StrafeChooserModuleData();
	Object *seed = getObject();
	victim = nullptr;
	if (plane == nullptr || plane->getAI() == nullptr)
		return FALSE;
	if (!m_built)
	{
		build();
		m_built = TRUE;
	}
	const ObjectID id = take();
	if (ra3StrafeLog())
	{
		fprintf(stderr, "[ra3strafe] frame %u seed %u gives %u counts", TheGameLogic->getFrame(), (unsigned)seed->getID(), (unsigned)id);
		for (const Entry &e : m_table)
			fprintf(stderr, " %u:%u", (unsigned)e.id, (unsigned)e.count);
		fprintf(stderr, "\n");
	}
	Object *o = id != INVALID_ID ? TheGameLogic->findObjectByID(id) : nullptr;
	if (o != nullptr && !o->isEffectivelyDead())
	{
		at = *o->getPosition();
		victim = o;
		return TRUE;
	}
	if (!d->m_overflowRandom)
		return FALSE;
	// 705660: x, y each Random(-R, R) (x first), pulled in to the circle of R when beyond it, z 0; about the seed's place
	const Real r = d->m_radius;
	Real x = GameLogicRandomValueReal(-r, r);
	Real y = GameLogicRandomValueReal(-r, r);
	Real z = 0.0f;
	const Real l2 = x * x + y * y;
	if (l2 > r * r)
	{
		const Real inv = l2 == 0.0f ? 0.0f : 1.0f / sqrtf(l2);
		x = r * (inv * x);
		y = r * (inv * y);
		z = r * (inv * 0.0f);
	}
	at.x = seed->getPosition()->x + x;
	at.y = seed->getPosition()->y + y;
	at.z = seed->getPosition()->z + z;
	if (ra3StrafeLog())
		fprintf(stderr, "[ra3strafe] frame %u seed %u random %.3f %.3f %.3f radius %.3f seed at %.3f %.3f\n", TheGameLogic->getFrame(),
				(unsigned)seed->getID(), at.x, at.y, at.z, r, seed->getPosition()->x, seed->getPosition()->y);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** 764350 (E1): with an ObjectFilter (data +20) the objects within Radius of the seed (SPHERE: 994770), not the seed, alive (BE8FCC),
	* on the map (BEC210: +1137 bit 3, 6FC1A0: outside the playable ground, isOffMap), that the filter takes from the seed's player; each {id, 0}, in the
	* query's order (Query_arg0 = (out, place, radius, distance kind, filters, sort), (E236 12-12, R49B-32 / R50D-42, E2) 764350: the
	* distance kind 3 (3D, to the bounding spheres' surfaces), the sort 0: as its tree has them, 9970F0: RA3PartitionManager::findInRange) */
//-------------------------------------------------------------------------------------------------
void RA3StrafeChooser::build()
{
	const RA3StrafeChooserModuleData *d = getRA3StrafeChooserModuleData();
	Object *seed = getObject();
	if (!d->m_filter.isSet())
		return;
	const Coord3D c = *seed->getPosition();
	SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(&c, d->m_radius + 100.0f, FROM_BOUNDINGSPHERE_2D, nullptr, ITER_FASTEST);
	MemoryPoolObjectHolder hold(iter);
	for (Object *o = iter->first(); o; o = iter->next())
		if (o != seed && !o->isEffectivelyDead() && !o->isOffMap() && RA3ShapeTest::sphereTest(o, c, d->m_radius) && d->m_filter.matches(o, seed))
		{
			Entry e;
			e.id = o->getID();
			e.count = 0;
			m_table.push_back(e);
		}
	if (ra3StrafeLog())
	{
		fprintf(stderr, "[ra3strafe] frame %u seed %u table radius %.3f max %d random %d:", TheGameLogic->getFrame(), (unsigned)seed->getID(),
				d->m_radius, d->m_maxAttacks, d->m_overflowRandom ? 1 : 0);
		for (const Entry &e : m_table)
			fprintf(stderr, " %u", (unsigned)e.id);
		fprintf(stderr, "\n");
	}
}

//-------------------------------------------------------------------------------------------------
/** 6E5670 (E1): none listed: none; c0 the first one's count, the bar max(c0, 1): the first with a count below the bar gets one more
	* and is handed out; none below it: the first again (one more) while c0 is below MaxAttacksPerTarget (an unsigned compare: -1
	* never stops it), else none. The counts are bytes */
//-------------------------------------------------------------------------------------------------
ObjectID RA3StrafeChooser::take()
{
	const RA3StrafeChooserModuleData *d = getRA3StrafeChooserModuleData();
	if (m_table.empty())
		return INVALID_ID;
	const UnsignedByte c0 = m_table[0].count;
	const UnsignedInt bar = c0 ? c0 : 1;
	for (Entry &e : m_table)
		if ((UnsignedInt)e.count < bar)
		{
			++e.count;
			return e.id;
		}
	if ((UnsignedInt)c0 >= (UnsignedInt)d->m_maxAttacks)
		return INVALID_ID;
	++m_table[0].count;
	return m_table[0].id;
}

//-------------------------------------------------------------------------------------------------
void RA3StrafeChooser::crc( Xfer *xfer )
{
	BehaviorModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method (77D510: the list {id, count} and the flag)
	* Version Info:
	* 1: Initial version (rules 4, E212 12-08) */
//-------------------------------------------------------------------------------------------------
void RA3StrafeChooser::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	BehaviorModule::xfer( xfer );
	xfer->xferBool( &m_built );
	UnsignedShort n = (UnsignedShort)m_table.size();
	xfer->xferUnsignedShort( &n );
	if( xfer->getXferMode() == XFER_LOAD )
		m_table.resize( n );
	for( UnsignedShort k = 0; k < n; ++k )
	{
		xfer->xferObjectID( &m_table[k].id );
		xfer->xferUnsignedByte( &m_table[k].count );
	}
}

//-------------------------------------------------------------------------------------------------
void RA3StrafeChooser::loadPostProcess()
{
	BehaviorModule::loadPostProcess();
}

