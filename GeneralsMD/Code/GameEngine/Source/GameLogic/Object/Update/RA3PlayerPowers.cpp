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

// RA3PlayerPowers.cpp -- what the secret protocols' powers put on the map (RA3PlayerPowers.h, R6.7 (3))

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/LogicSwitch.h"


#define DEFINE_DEATH_NAMES

#include "Common/NameKeyGenerator.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameClient/FXList.h"
#include "GameLogic/Damage.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/LogicRandomValue.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/RA3PlayerPowers.h"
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
#include "GameLogic/AIPathfind.h"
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
	if (!TheGlobalData->m_ra3Only || !Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_HEIGHT_DIE_AFTER_STEP_OLD");
	return !(old != nullptr && old[0] == '1');
}

/// OpenCNC (rules 4, E236 12-12, L5 9-4 HEIGHT_DIE_TOP: R50-20 (1) = R50D-45, 985C70 E1) rules 4 and GGC_RA3_HEIGHT_DIE_TOP_OLD not 1 (asked
/// only under HEIGHT_DIE)
Bool ra3HdTopOn()
{
	if (!TheGlobalData->m_ra3Only || !Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_HEIGHT_DIE_TOP_OLD");
	return !(old != nullptr && old[0] == '1');
}

/// OpenCNC (rules 4, E236 12-12, L5 9-4 HEIGHT_DIE_CIRCLE: R50-20 (1) = R50D-45, E2) rules 4 and GGC_RA3_HEIGHT_DIE_CIRCLE_OLD not 1 (asked
/// only under HEIGHT_DIE)
Bool ra3HdCircleOn()
{
	if (!TheGlobalData->m_ra3Only || !Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_HEIGHT_DIE_CIRCLE_OLD");
	return !(old != nullptr && old[0] == '1');
}
} // namespace

// ================================================================================================
// RA3FlungUpdate
// ================================================================================================

//-------------------------------------------------------------------------------------------------
/// OpenCNC (rules 4, E213 12-08, 9-4 OCP1-2) RA3FallStepSpeed: the speed, and that the step is given
static void parseRA3FallStep(INI *ini, void *instance, void *store, const void *)
{
	*static_cast<Real *>(store) = INI::scanReal(ini->getNextToken());
	static_cast<RA3FlungUpdateModuleData *>(instance)->m_ra3FallStep = TRUE;
}

//-------------------------------------------------------------------------------------------------
/// OpenCNC (rules 4, E213 12-08, 9-4 HEIGHT_DIE) RA3HeightDie = <TargetHeight> <InitialDelay frames> <IncludesStructures 0/1>
/// <OnlyWhenMovingDown 0/1> <SnapToGroundOnDeath 0/1>
static void parseRA3HeightDie(INI *ini, void *instance, void *, const void *)
{
	RA3FlungUpdateModuleData *d = static_cast<RA3FlungUpdateModuleData *>(instance);
	d->m_ra3HdTarget = INI::scanReal(ini->getNextToken());
	d->m_ra3HdDelay = (UnsignedInt)INI::scanInt(ini->getNextToken());
	d->m_ra3HdStructures = INI::scanInt(ini->getNextToken()) != 0;
	d->m_ra3HdMovingDown = INI::scanInt(ini->getNextToken()) != 0;
	d->m_ra3HdSnap = INI::scanInt(ini->getNextToken()) != 0;
	d->m_ra3HeightDie = TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3FlungUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "OrientToFlight", INI::parseBool, nullptr, offsetof(RA3FlungUpdateModuleData, m_orientToFlight) },
		// OpenCNC (rules 4, E213 12-08, 9-4 OCP1-2) its locomotor's z step (the importer's, with GGC_RA3_HEIGHT_DIE_OLD unset)
		{ "RA3FallStepSpeed", parseRA3FallStep, nullptr, offsetof(RA3FlungUpdateModuleData, m_ra3FallSpeed) },
		{ "RA3FallStepDelta", INI::parseReal, nullptr, offsetof(RA3FlungUpdateModuleData, m_ra3FallDelta) },
		{ "RA3FallStepTime", INI::parseReal, nullptr, offsetof(RA3FlungUpdateModuleData, m_ra3FallTime) },
		{ "RA3FallStepEasing", INI::parseReal, nullptr, offsetof(RA3FlungUpdateModuleData, m_ra3FallEasing) },
		{ "RA3FallStepHeight", INI::parseReal, nullptr, offsetof(RA3FlungUpdateModuleData, m_ra3FallHeight) },
		{ "RA3FallStepDamping", INI::parseReal, nullptr, offsetof(RA3FlungUpdateModuleData, m_ra3FallDamping) },
		// (E213, 9-4 HEIGHT_DIE) its HeightDieUpdate's data (the importer's, with GGC_RA3_HEIGHT_DIE_OLD unset)
		{ "RA3HeightDie", parseRA3HeightDie, nullptr, 0 },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3FlungUpdate::RA3FlungUpdate( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData ),
	m_speed(0), m_flying(FALSE)
{
	m_to.zero();
	setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
}

//-------------------------------------------------------------------------------------------------
RA3FlungUpdate::~RA3FlungUpdate()
{
}

//-------------------------------------------------------------------------------------------------
RA3FlungUpdate *RA3FlungUpdate::of(const Object *obj)
{
	static const NameKeyType key = NAMEKEY("RA3FlungUpdate");
	return obj ? static_cast<RA3FlungUpdate *>(obj->findUpdateModule(key)) : nullptr;
}

//-------------------------------------------------------------------------------------------------
void RA3FlungUpdate::launch(const Coord3D &to, Real speed, UnsignedInt delayFrames)
{
	m_to = to;
	m_speed = speed > 0.1f ? speed : 0.1f;
	m_flying = TRUE;
	// (V3 of the comparison with the original) a FlingObject's InitialDelay: it waits, not drawn, then flies (the Proton
	// Collider's five beams: one a second; all five came down at once). GGC_RA3_FLINGDELAY_OLD=1: no wait (as before)
	const Bool delayOld = GGC_LOGIC_ENV("GGC_RA3_FLINGDELAY_OLD") && GGC_LOGIC_ENV("GGC_RA3_FLINGDELAY_OLD")[0] == '1';
	m_waitUntil = delayFrames > 0 && !delayOld ? TheGameLogic->getFrame() + delayFrames : 0;
	// (P2) its physics flies it, along Red Alert 3's curve (75D740 -> 757840)
	m_curve = PhysicsBehavior::ra3Ballistic(getObject()) && getObject()->getPhysics() != nullptr;
	if (m_waitUntil != 0)
	{
		if (Drawable *draw = getObject()->getDrawable())
			draw->setDrawableHidden(true);
		// (held still meanwhile: its physics would let it fall)
		if (m_curve)
			getObject()->setDisabled(DISABLED_HELD);
		setWakeFrame(getObject(), UPDATE_SLEEP(delayFrames));
		return;
	}
	if (m_curve)
		startCurve();
	setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
}

//-------------------------------------------------------------------------------------------------
/** (P2) along its physics' curve: apex 0.5 (the nugget's Height, 0 in the data), its speed a sample */
//-------------------------------------------------------------------------------------------------
void RA3FlungUpdate::startCurve()
{
	Object *obj = getObject();
	PhysicsBehavior *physics = obj->getPhysics();
	if (!physics)
		return;
	obj->clearDisabled(DISABLED_HELD);
	if (getRA3FlungUpdateModuleData()->m_orientToFlight)
		physics->ra3SetOrientToFlight(TRUE);
	physics->ra3LaunchCurve(m_to, 0.0f, m_speed, nullptr, nullptr);
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3FlungUpdate::update()
{
	Object *obj = getObject();
	if (!m_flying || obj->isEffectivelyDead())
		return UPDATE_SLEEP_FOREVER;
	// OpenCNC (rules 4, E213 12-08, 9-4 HEIGHT_DIE) its HeightDieUpdate's look (ra3HeightDie: 7AAAE0), before its move this frame
	// (the place of the original's bucket-2 look against its locomotor's step: E0, STAND-IN); OCP1-2: by its locomotor's step
	// OpenCNC (rules 4, E236 12-12, the third cycle's L5 9-4 HEIGHT_DIE_AFTER_STEP: t50e G / BB, E3: R50T-8 / R50T-9 / R50T-10) a descent
	// (the balloon bomb, the rising balloon): its step first, then the look at the z it has now, as the original's 7AAAE0 sees it (its
	// birth's frame its birth's z, then -2.000 a frame: killed in the frame its z goes under its threshold, birth + 175 on flat ground
	// from 350 up; the look before the step saw the last frame's z less our physics' pull, 0.2844, after this module). With the roof's
	// height as 985C70's (HEIGHT_DIE_TOP), a balloon above a roof is killed by the look before our collisions (end of the frame) find it
	// in the roof: 7A3350 never called on a roof (13 / 13). STAND-IN: our physics still pulls a live one 0.2844 under its step before our
	// collisions (a roof met only when its step ends within 0.2844 over the roof). GGC_RA3_HEIGHT_DIE_AFTER_STEP_OLD=1: the look first
	if (m_ra3Descend && ra3HdAfterStepOn())
	{
		const UpdateSleepTime ra3Next = ra3DescendStep();
		return ra3HeightDie() ? UPDATE_SLEEP_FOREVER : ra3Next;
	}
	if (ra3HeightDie())
		return UPDATE_SLEEP_FOREVER;
	if (m_ra3Descend)
		return ra3DescendStep();
	if (m_waitUntil != 0)
	{
		const UnsignedInt now = TheGameLogic->getFrame();
		if (now < m_waitUntil)
			return UPDATE_SLEEP(m_waitUntil - now);
		m_waitUntil = 0;
		if (Drawable *draw = obj->getDrawable())
			draw->setDrawableHidden(false);
		if (m_curve)
		{
			startCurve();
			return UPDATE_SLEEP_NONE;
		}
	}
	// (P2) along its physics' curve: dies where it lands (if KillWhenRestingOnGround has not done it)
	if (m_curve)
	{
		PhysicsBehavior *physics = obj->getPhysics();
		if (physics && physics->ra3InFlight())
			return UPDATE_SLEEP_NONE;
		m_flying = FALSE;
		if (!obj->isEffectivelyDead())
			obj->kill();
		return UPDATE_SLEEP_FOREVER;
	}
	const Coord3D &at = *obj->getPosition();
	const Real dx = m_to.x - at.x, dy = m_to.y - at.y, dz = m_to.z - at.z;
	const Real dist = sqrtf(dx * dx + dy * dy + dz * dz);
	if (dist <= m_speed)
	{
		obj->setPosition(&m_to);
		m_flying = FALSE;
		obj->kill();
		return UPDATE_SLEEP_FOREVER;
	}
	Coord3D next;
	next.x = at.x + dx / dist * m_speed;
	next.y = at.y + dy / dist * m_speed;
	next.z = at.z + dz / dist * m_speed;
	obj->setPosition(&next);
	if (getRA3FlungUpdateModuleData()->m_orientToFlight)
	{
		// (2026-10-29) along its way: its x on the direction (the Proton Collider's beams come down upright)
		Matrix3D m;
		m.buildTransformMatrix(Vector3(next.x, next.y, next.z), Vector3(dx / dist, dy / dist, dz / dist));
		obj->setTransformMatrix(&m);
	}
	else if (dx * dx + dy * dy > 1e-6f)
		obj->setOrientation(DETMATH_atan2f(dy, dx));
	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E213 12-08, the 12-07 order's 9-4: OCP1-2; ease36.c 6FAF10, E1, R36-09 / R32-22 / R42C-8) 6FAF10's step for d =
	goal - z: v = TakeOffAndLandingSpeed (/ the game speed: 1); with EasingTakeOffAndLanding v = min(v, clamp(EasingPercentage, 0, 1) x
	|d|); v 0 or |d| within TakeOffAndLandingSlowDownDelta: d / ceil(SlowDownTime x 15) (at least 1), else v toward the goal (signed:
	a v below 0, the rising balloon's -1, goes away from it; not bounded by the goal: the original's) */
//-------------------------------------------------------------------------------------------------
static Real ra3Step6FAF10(Real d, Real speed, Real delta, Real time, Real easing)
{
	const Real left = fabs(d);
	Real v = speed;
	if (easing >= 0.0f)
	{
		const Real most = (easing < 1.0f ? easing : 1.0f) * left;
		if (most < v)
			v = most;
	}
	if (v == 0.0f || left <= delta)
	{
		Real frames = ceilf(time * 15.0f);
		if (frames <= 0.0001f)
			frames = 1.0f;
		return d / frames;
	}
	return d < 0.0f ? -v : v;
}

//-------------------------------------------------------------------------------------------------
Bool RA3FlungUpdate::ra3CanDescend() const
{
	return getRA3FlungUpdateModuleData()->m_ra3FallStep && ra3HeightDieOn();
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E213 12-08, the 12-07 order's 9-4: OCP1-2; 7CFE10's command 0 to its own x, y on the ground, E1; the locomotor's
	z 744BA0 / 6FAF10, E1 r42_result_C Q7) FALL_TO_GROUND's way: from its next update its z goes by its locomotor's step (ra3DescendStep),
	at goal's x, y; no kill here (its RA3HeightDie: ra3HeightDie). STAND-IN: the frame it begins (its next update; E0, as
	the place of the original's locomotor step in the frame: a recording of a balloon from 350 up), x, y held (the move's goal is its
	own place), its z kept by itself (our physics' pull and lift scrubbed each frame) */
//-------------------------------------------------------------------------------------------------
void RA3FlungUpdate::ra3Descend(const Coord3D &goal)
{
	m_to = goal;
	m_speed = 0.0f;
	m_flying = TRUE;
	m_waitUntil = 0;
	m_curve = FALSE;
	m_ra3Descend = TRUE;
	m_ra3Z = getObject()->getPosition()->z;
	setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E213 12-08, 9-4 OCP1-2; 744BA0, E1) a frame of it: the base the ground at its x, y or the water's surface over it
	(6FAE90: SURFACE_RELATIVE_HEIGHT); the goal z + (base + PreferredHeight - z) x PreferredHeightDamping (744170's height: the look-ahead
	climb 7449C0 not made, LookAheadMult's ground the same on flat ground: STAND-IN); z += 6FAF10(goal - z). AbsoluteMinHeightWorldSpace
	(the data's -1000) and the dead one's sink (it dies at once: DestroyDie) not made */
//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3FlungUpdate::ra3DescendStep()
{
	Object *obj = getObject();
	const RA3FlungUpdateModuleData *d = getRA3FlungUpdateModuleData();
	Real base = TheTerrainLogic->getGroundHeight(m_to.x, m_to.y);
	Real water = 0.0f;
	if (TheTerrainLogic->isUnderwater(m_to.x, m_to.y, &water) && water > base)
		base = water;
	const Real z = m_ra3Z;
	const Real goal = z + (base + d->m_ra3FallHeight - z) * d->m_ra3FallDamping;
	const Real step = ra3Step6FAF10(goal - z, d->m_ra3FallSpeed, d->m_ra3FallDelta, d->m_ra3FallTime, d->m_ra3FallEasing);
	m_ra3Z = z + step;
	Coord3D at;
	at.x = m_to.x;
	at.y = m_to.y;
	at.z = m_ra3Z;
	obj->setPosition(&at);
	if (PhysicsBehavior *physics = obj->getPhysics())
	{
		physics->scrubVelocity2D(0.0f);
		physics->scrubVelocityZ(0.0f);
	}
	// (GGC_RA3_BALLOON_LOG=1, prints only: diag/e213/tools/chkballoon.py)
	static const Bool log = getenv("GGC_RA3_BALLOON_LOG") && getenv("GGC_RA3_BALLOON_LOG")[0] == '1';
	if (log)
		fprintf(stderr, "[ra3balloon] f%u %s %u descend z %.4f goal %.4f step %.4f base %.4f data %g %g %g %g %g %g\n", TheGameLogic->getFrame(),
			obj->getTemplate()->getName().str(), (unsigned)obj->getID(), (double)m_ra3Z, (double)goal, (double)step, (double)base,
			(double)d->m_ra3FallSpeed, (double)d->m_ra3FallDelta, (double)d->m_ra3FallTime, (double)d->m_ra3FallEasing,
			(double)d->m_ra3FallHeight, (double)d->m_ra3FallDamping);
	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3FlungUpdate::ra3HeightDieOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_HEIGHT_DIE_OLD");
	return TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E213 12-08, the 12-07 order's 9-4: R48B-9 blb48 / MCA-7 / PPW-16; 7AAAE0, E1; the data E2) its HeightDieUpdate's
	look, each update of this module (RA3HeightDie given, ra3HeightDieOn): its first look sets the start frame (now + InitialDelay); before
	it, contained (744E70) or its object killed already (+20): only its z kept. Else (OnlyWhenMovingDown: only with z below the last
	look's) the ground = the terrain's height at its x, y, the water's surface there when it is over water (85A780), with
	IncludesStructures a bridge's layer above it; the height = TargetHeight over the ground, with IncludesStructures the tallest other
	STRUCTURE (KindOf 9) within its bounding sphere (FROM_BOUNDINGSPHERE_3D: STAND-IN for its +288 radius' query, distance type 3) when
	that is above TargetHeight: that height over the ground (985C70: its geometry's highest point); below it: on the ground with
	SnapToGroundOnDeath or when under the ground, kill(NORMAL), +20. STAND-IN: part of this module (the original's own module in bucket
	2; ours here: an update module more would change the update heap's shape, rules 3's CRC), looked at before the move of the frame;
	its place among the other updates and the collisions E0. TRUE: killed now */
//-------------------------------------------------------------------------------------------------
Bool RA3FlungUpdate::ra3HeightDie()
{
	const RA3FlungUpdateModuleData *d = getRA3FlungUpdateModuleData();
	if (!d->m_ra3HeightDie || !ra3HeightDieOn())
		return FALSE;
	Object *obj = getObject();
	const Coord3D pos = *obj->getPosition();
	const UnsignedInt now = TheGameLogic->getFrame();
	if (!m_ra3HdStarted)
	{
		m_ra3HdStarted = TRUE;
		m_ra3HdStart = now + d->m_ra3HdDelay;
	}
	if (now < m_ra3HdStart || obj->isContained() || m_ra3HdDied || obj->isEffectivelyDead())
	{
		m_ra3HdLastZ = pos.z;
		return FALSE;
	}
	const Bool directionOK = !d->m_ra3HdMovingDown || pos.z < m_ra3HdLastZ;
	Real ground = TheTerrainLogic->getGroundHeight(pos.x, pos.y);
	Real water = 0.0f;
	if (TheTerrainLogic->isUnderwater(pos.x, pos.y, &water))
		ground = water;
	if (d->m_ra3HdStructures)
	{
		const PathfindLayerEnum layer = TheTerrainLogic->getHighestLayerForDestination(&pos);
		if (layer != LAYER_GROUND)
		{
			const Real layerHeight = TheTerrainLogic->getLayerHeight(pos.x, pos.y, layer);
			if (layerHeight > ground)
				ground = layerHeight;
		}
	}
	Real threshold = ground + d->m_ra3HdTarget;
	Real tallest = 0.0f;
	if (d->m_ra3HdStructures)
	{
		PartitionFilterAcceptByKindOf structures(MAKE_KINDOF_MASK(KINDOF_STRUCTURE), KINDOFMASK_NONE);
		PartitionFilter *filters[] = { &structures, nullptr };
		// OpenCNC (rules 4, E236 12-12, the third cycle's L5 9-4 HEIGHT_DIE_CIRCLE: R50-20 (1) = R50D-45; 7AAC42 fld [+120h] = the geometry's
		// +16 (994770 reads +14h / 9946B0 +10h at run time: +16 the circle, +20 the sphere), 7AAC73 push 3, E2) the structures within its
		// bounding CIRCLE's radius (the balloon's 6) of its position, a point, to their 3D bounding spheres' surfaces (distance kind 3;
		// our FROM_BOUNDINGSPHERE_3D from a place: the other's centre over its position, less its radius). =1: from it as an object,
		// within its bounding sphere's radius (both radii taken off), as before
		const Bool ra3Circle = ra3HdCircleOn();
		SimpleObjectIterator *iter = ra3Circle ? ThePartitionManager->iterateObjectsInRange(&pos, obj->getGeometryInfo().getBoundingCircleRadius(),
			FROM_BOUNDINGSPHERE_3D, filters) : ThePartitionManager->iterateObjectsInRange(obj, obj->getGeometryInfo().getBoundingSphereRadius(),
			FROM_BOUNDINGSPHERE_3D, filters);
		MemoryPoolObjectHolder hold(iter);
		for (Object *other = iter->first(); other; other = iter->next())
		{
			if (other == obj)
				continue;
			// OpenCNC (rules 4, E236 12-12, the third cycle's L5 9-4 HEIGHT_DIE_TOP: R50-20 (1) = R50D-45; 985C70 (Float_max40), E1) the
			// structure's height: the highest top of its shapes (a sphere its centre's z plus its radius, a box or cylinder its offset's z
			// plus its height), over its position (RA3ShapeTest::placeShape: all its Red Alert 3 shapes; STAND-IN: their scale not read);
			// our GeometryInfo's height is its first shape's (the Allied power plant's 5 high base, its tower 25.65): the look let a
			// balloon down into the tower, our collision killed it there. GGC_RA3_HEIGHT_DIE_TOP_OLD=1: GeometryInfo's, as before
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
		if (tallest > d->m_ra3HdTarget)
			threshold = tallest + ground;
	}
	m_ra3HdLastZ = pos.z;
	if (!(threshold > pos.z && directionOK))
		return FALSE;
	if (d->m_ra3HdSnap || ground > pos.z)
	{
		Coord3D at = pos;
		at.z = ground;
		obj->setPosition(&at);
	}
	// (GGC_RA3_BALLOON_LOG=1, prints only: diag/e213/tools/chkballoon.py)
	static const Bool log = getenv("GGC_RA3_BALLOON_LOG") && getenv("GGC_RA3_BALLOON_LOG")[0] == '1';
	if (log)
		fprintf(stderr, "[ra3balloon] f%u %s %u heightdie z %.4f ground %.4f threshold %.4f tallest %.4f kill\n", now,
			obj->getTemplate()->getName().str(), (unsigned)obj->getID(), (double)pos.z, (double)ground, (double)threshold, (double)tallest);
	m_ra3HdDied = TRUE;
	m_flying = FALSE;
	obj->kill();
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3FlungUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version
	* 2: (V3) when it starts flying
	* 3: (P2) along its physics' curve
	* 4: (rules 4, E213 12-08, 9-4) ra3Descend's way, its z; its RA3HeightDie's state */
//-------------------------------------------------------------------------------------------------
void RA3FlungUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 4;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	xfer->xferCoord3D( &m_to );
	xfer->xferReal( &m_speed );
	xfer->xferBool( &m_flying );
	// (2: V3) when it starts flying
	if (version >= 2)
		xfer->xferUnsignedInt( &m_waitUntil );
	if (version >= 3)
		xfer->xferBool( &m_curve );
	// (4: rules 4, E213 12-08) ra3Descend's way; its RA3HeightDie's state
	if (version >= 4)
	{
		xfer->xferBool( &m_ra3Descend );
		xfer->xferReal( &m_ra3Z );
		xfer->xferBool( &m_ra3HdStarted );
		xfer->xferUnsignedInt( &m_ra3HdStart );
		xfer->xferBool( &m_ra3HdDied );
		xfer->xferReal( &m_ra3HdLastZ );
	}
}

//-------------------------------------------------------------------------------------------------
void RA3FlungUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}

// ================================================================================================
// RA3BombardAreaUpdate
// ================================================================================================

//-------------------------------------------------------------------------------------------------
void RA3BombardAreaUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "Weapon", INI::parseAsciiString, nullptr, offsetof(RA3BombardAreaUpdateModuleData, m_weaponName) },
		{ "MaxShots", INI::parseInt, nullptr, offsetof(RA3BombardAreaUpdateModuleData, m_maxShots) },
		{ "DelayMin", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3BombardAreaUpdateModuleData, m_delayMin) },
		{ "DelayMax", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3BombardAreaUpdateModuleData, m_delayMax) },
		{ "SpreadMin", INI::parseReal, nullptr, offsetof(RA3BombardAreaUpdateModuleData, m_spreadMin) },
		{ "SpreadMax", INI::parseReal, nullptr, offsetof(RA3BombardAreaUpdateModuleData, m_spreadMax) },
		{ "RA3DelayFramesMin", INI::parseInt, nullptr, offsetof(RA3BombardAreaUpdateModuleData, m_ra3DelayLo) },	// OpenCNC (E203 12-07, 8c BOMBARD_DRAW)
		{ "RA3DelayFramesMax", INI::parseInt, nullptr, offsetof(RA3BombardAreaUpdateModuleData, m_ra3DelayHi) },
		{ "RA3UsePlayerStore", INI::parseBool, nullptr, offsetof(RA3BombardAreaUpdateModuleData, m_ra3UsePlayerStore) },	// OpenCNC (E241 12-13)
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3BombardAreaUpdate::RA3BombardAreaUpdate( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData ),
	m_shots(0), m_nextFrame(0)
{
	// OpenCNC (rules 4, E228 12-11, the third cycle's L3 BOMBARD_OFFSETS: R49-25 (5), r49_result_C 2 (5); 76FAF0 76FB73 / 76FBA4, E1 + E2)
	// before its first wait, MaxShots offsets: x then y, each one logic draw in [-trunc(SpreadMax), trunc(SpreadMax)] (600A80: lo >= hi
	// gives lo, no draw: the Orbital Refuse's 0..0 draws none). The original's quirks kept: SpreadMin (RadiusSpreadRange Low) not used;
	// a square, its corners sqrt(2) x SpreadMax away. GGC_RA3_BOMBARD_OFFSETS_OLD=1: none (each shot draws its own, as before)
	if (ra3BombardOffsetsOn())
	{
		for (Int k = 0; k < getRA3BombardAreaUpdateModuleData()->m_maxShots; ++k)
			m_ra3Offsets.push_back(ra3DrawOffset());
		if (getenv("GGC_RA3_DRAW_ENTER_LOG") != nullptr && getenv("GGC_RA3_DRAW_ENTER_LOG")[0] == '1')
			for (size_t k = 0; k < m_ra3Offsets.size(); ++k)
				fprintf(stderr, "[drawenter] f%u %u %s: bombard offset %u: %d %d\n", TheGameLogic->getFrame(), (unsigned)getObject()->getID(),
					getObject()->getTemplate()->getName().str(), (unsigned)k, (int)m_ra3Offsets[k].x, (int)m_ra3Offsets[k].y);
	}
	// OpenCNC (rules 4, E203 12-07, 8c BOMBARD_DRAW) the first wait in the original's frames, one draw (STAND-IN: that the original waits
	// one before its first shot, E0). GGC_RA3_BOMBARD_DRAW_OLD=1 (or no RA3DelayFramesMin): as before
	// (E228 12-11, the third cycle's L3: R49-25 (5), r49_result_C 2 (5); 76FAF0 draws the wait as it is made, 76FBF7, and wakes it at now +
	// the wait, 76FC0D, E1 + E2) the first wait is the original's: no longer a STAND-IN (the comment only)
	if (ra3BombardDrawOn() && getRA3BombardAreaUpdateModuleData()->m_ra3DelayLo >= 0)
		m_nextFrame = TheGameLogic->getFrame() + ra3NextDelay();
	else
	m_nextFrame = TheGameLogic->getFrame() + nextDelay();
	setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
}

//-------------------------------------------------------------------------------------------------
RA3BombardAreaUpdate::~RA3BombardAreaUpdate()
{
}

//-------------------------------------------------------------------------------------------------
UnsignedInt RA3BombardAreaUpdate::nextDelay() const
{
	const RA3BombardAreaUpdateModuleData *d = getRA3BombardAreaUpdateModuleData();
	if (d->m_delayMax <= d->m_delayMin)
		return d->m_delayMin;
	return (UnsignedInt)GameLogicRandomValue((Int)d->m_delayMin, (Int)d->m_delayMax);
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E203 12-07, 8c BOMBARD_DRAW: R48C-23 / MCB1-4; 722A60 -> 6F0C80 -> 600A80, E1 + E2) see RA3PlayerPowers.h */
//-------------------------------------------------------------------------------------------------
Bool RA3BombardAreaUpdate::ra3BombardDrawOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_BOMBARD_DRAW_OLD");
	return TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

/** OpenCNC (rules 4, E228 12-11, the third cycle's L3 BOMBARD_OFFSETS: R49-25 (5); 76FAF0 / 7AA030, E1 + E2) see RA3PlayerPowers.h */
Bool RA3BombardAreaUpdate::ra3BombardOffsetsOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_BOMBARD_OFFSETS_OLD");
	return TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

/** OpenCNC (rules 4, E241 12-13, the third cycle's group 2 no. 15 BOMBARD_PLAYER_STORE: R50-39 = R50B-28 .. R50B-30; 759260 the writer,
	722A60 the reader, E2) GGC_RA3_BOMBARD_PLAYER_STORE_OLD: the players' stores (Player::ra3StorePush): what the magnetic satellite lifts
	to DeathHeight is pushed, a BombardArea with RA3UsePlayerStore fires only while its player's store has any. =1: the HEAD's (no store
	written, UsePlayerStore not read) */
static Bool ra3PlayerStoreOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_BOMBARD_PLAYER_STORE_OLD");
	return TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

/// (E241, BOMBARD_PLAYER_STORE: 6E48D0 / 6F7450, E2) the player whose store an object's module uses: its player (+0x418) when his spell
/// book object (845C50) is there and its template has a StoreTemplateIDBehavior (ThingTemplate::hasRA3StoreTemplateID, the importer's
/// RA3StoreTemplateID: Red Alert 3's PlayerSpellBook); else none (the original: no such interface)
static Player *ra3StoreOwner(const Object *obj)
{
	Player *p = obj->getControllingPlayer();
	const Object *book = p != nullptr && p->getRA3SpellBook() != INVALID_ID ? TheGameLogic->findObjectByID(p->getRA3SpellBook()) : nullptr;
	return book != nullptr && book->getTemplate()->hasRA3StoreTemplateID() ? p : nullptr;
}

/// (E241, BOMBARD_PLAYER_STORE: 759260, E2) the sucked object's template into the store of the satellite's player, before it dies there;
/// a player without a store: nothing
static void ra3StoreSucked(const Object *satellite, const Object *victim)
{
	Player *p = ra3PlayerStoreOn() ? ra3StoreOwner(satellite) : nullptr;
	if (p == nullptr)
		return;
	p->ra3StorePush(victim->getTemplate()->getName());
	if (getenv("GGC_RA3_DRAW_ENTER_LOG") != nullptr && getenv("GGC_RA3_DRAW_ENTER_LOG")[0] == '1')
		fprintf(stderr, "[drawenter] f%u %u %s: store of player %d takes %s (%u now)\n", TheGameLogic->getFrame(), (unsigned)satellite->getID(),
			satellite->getTemplate()->getName().str(), (int)p->getPlayerIndex(), victim->getTemplate()->getName().str(), p->ra3StoreCount());
}

/// OpenCNC (rules 4, E257 12-14, the fourth cycle's no. 7 SUCK_DESTROY: R51-83 = R51E-70, 759260 75931F..75934A call 4EE150, E2 + E1;
/// DEFERRED E241-D5) a Red Alert 3 game of rules 4 with GGC_RA3_SUCK_DESTROY_OLD not 1: what the magnetic satellite lifts to DeathHeight is
/// destroyed (ra3SuckDone), not killed. =1: kill(), as before
static Bool ra3SuckDestroyOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_SUCK_DESTROY_OLD");
	return TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

/// (E257, SUCK_DESTROY) 759260 after the store's push (ra3StoreSucked): each object of its +0x4B8 list destroyed (4EE150), then the object
/// itself (4EE150), never 79EA50: no damage, no death (its die modules: no husk, no death FX / OCL / weapon, no EVA; no score, no
/// experience to anyone), only its modules' deletion (our destroyObject: a container's riders go with it, OpenContain::onDelete; E274 12-18,
/// R52-20, 767AD0 across 9 container vtables, E2: riders ejected and destroyed via 4EE150 in the same frame, and +0x4B8 confirmed as the
/// single-level attached list -- E257-D3 promoted final). =1: o->kill(), as before
static void ra3SuckDone(Object *o)
{
	if (!ra3SuckDestroyOn())
	{
		o->kill();
		return;
	}
	std::vector<Object *> attached;
	for (Object *a = TheGameLogic->getFirstObject(); a != nullptr; a = a->getNextObject())
		if (const RA3AttachUpdate *at = RA3AttachUpdate::of(a))
			if (a != o && at->getParentID() == o->getID())
				attached.push_back(a);
	if (getenv("GGC_RA3_DRAW_ENTER_LOG") != nullptr && getenv("GGC_RA3_DRAW_ENTER_LOG")[0] == '1')
		fprintf(stderr, "[drawenter] f%u %u %s: lifted to its death height: destroyed (759260), %u attached with it\n", TheGameLogic->getFrame(),
			(unsigned)o->getID(), o->getTemplate()->getName().str(), (unsigned)attached.size());
	for (Object *a : attached)
		TheGameLogic->destroyObject(a);
	TheGameLogic->destroyObject(o);
}

/// OpenCNC (rules 4, E257 12-14, the fourth cycle's no. 7 STORE_CONSUME: R51-62 = R51E-57 / -58; 77C770 77C787 movzx [esi+8] (ConsumeItem)
/// -> 6E5630(&n, it): its second argument not 0 pops (add [ecx+8], -4), E2; DEFERRED E241-D4) GGC_RA3_STORE_CONSUME_OLD not 1, under
/// BOMBARD_PLAYER_STORE (ra3PlayerStoreOn)
static Bool ra3StoreConsumeOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_STORE_CONSUME_OLD");
	return !(v != nullptr && v[0] == '1');
}

/** OpenCNC (rules 4, E257 12-14, STORE_CONSUME) see RA3PlayerPowers.h. The store's owner as 6E48D0 has it (ra3StoreOwner: its player with a
	spell book that has the store; else none, nothing taken). The one taken: the last (6E5630: n = the last, then popped). STAND-IN: its
	RandomDraw drawn as that template (77C770's draw part) not done: our debris draws its own FX. Not while a save is loaded (its player's
	store comes from the save). [drawenter] (GGC_RA3_DRAW_ENTER_LOG=1): "store of player .. gives .." */
void RA3BombardAreaUpdate::ra3StoreConsumeOnBirth(Object *obj)
{
	if (obj == nullptr || !obj->getTemplate()->hasRA3ConsumeStoreItem() || !ra3PlayerStoreOn() || !ra3StoreConsumeOn() ||
		(TheGameState != nullptr && TheGameState->isInLoadGame()))
		return;
	Player *p = ra3StoreOwner(obj);
	if (p == nullptr || p->ra3StoreCount() == 0)
		return;
	const AsciiString name = p->ra3StorePop();
	const char *orbOld = GGC_LOGIC_ENV("GGC_RA3_ORBITAL_STORE_MODEL_OLD");
	if (name.isNotEmpty() && TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() &&
	    !(orbOld != nullptr && orbOld[0] == '1'))
	{
		if (Drawable *dr = obj->getDrawable())
			dr->setRA3StoreReplacementTemplate(name);
	}
	if (getenv("GGC_RA3_DRAW_ENTER_LOG") != nullptr && getenv("GGC_RA3_DRAW_ENTER_LOG")[0] == '1')
		fprintf(stderr, "[drawenter] f%u %u %s: born, store of player %d gives %s (%u left)\n", TheGameLogic->getFrame(), (unsigned)obj->getID(),
			obj->getTemplate()->getName().str(), (int)p->getPlayerIndex(), name.str(), p->ra3StoreCount());
}

/// (E228, BOMBARD_OFFSETS) 76FB73 / 76FBA4 -> 600A80(-trunc(High), trunc(High)): x first, then y; lo >= hi: lo, no draw
ICoord2D RA3BombardAreaUpdate::ra3DrawOffset() const
{
	const Int hi = (Int)getRA3BombardAreaUpdateModuleData()->m_spreadMax, lo = -hi;
	ICoord2D o;
	o.x = hi <= lo ? lo : GameLogicRandomValue(lo, hi);
	o.y = hi <= lo ? lo : GameLogicRandomValue(lo, hi);
	return o;
}

UnsignedInt RA3BombardAreaUpdate::ra3NextDelay() const
{
	const RA3BombardAreaUpdateModuleData *d = getRA3BombardAreaUpdateModuleData();
	const Int r = d->m_ra3DelayHi <= d->m_ra3DelayLo ? d->m_ra3DelayLo : GameLogicRandomValue(d->m_ra3DelayLo, d->m_ra3DelayHi);
	const Int step = LOGICFRAMES_PER_SECOND >= 30 ? LOGICFRAMES_PER_SECOND / 15 : 1;
	if (getenv("GGC_RA3_DRAW_ENTER_LOG") != nullptr && getenv("GGC_RA3_DRAW_ENTER_LOG")[0] == '1')
		fprintf(stderr, "[drawenter] f%u %u %s: bombard wait %d (of %d..%d)\n", TheGameLogic->getFrame(), (unsigned)getObject()->getID(),
			getObject()->getTemplate()->getName().str(), (int)r, (int)d->m_ra3DelayLo, (int)d->m_ra3DelayHi);
	return r > 0 ? (UnsignedInt)(r * step) : 0;
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3BombardAreaUpdate::update()
{
	const RA3BombardAreaUpdateModuleData *d = getRA3BombardAreaUpdateModuleData();
	Object *obj = getObject();
	if (obj->isEffectivelyDead() || m_shots >= d->m_maxShots)
		return UPDATE_SLEEP_FOREVER;
	const UnsignedInt now = TheGameLogic->getFrame();
	if (now < m_nextFrame)
		return UPDATE_SLEEP(m_nextFrame - now);
	// OpenCNC (rules 4, E241 12-13, group 2 no. 15 BOMBARD_PLAYER_STORE: R50-39; 722A7B-722AB1, E2) UsePlayerStore: before each shot its
	// player's store is looked at (peeked, nothing taken); empty: asleep for good (0x3FFFFFFF), no shot, no draw; a player without a store
	// (no spell book with a StoreTemplateIDBehavior: 722A81's 0) fires as before. GGC_RA3_BOMBARD_PLAYER_STORE_OLD=1: not read
	if (d->m_ra3UsePlayerStore && ra3PlayerStoreOn())
		if (const Player *p = ra3StoreOwner(obj))
			if (p->ra3StoreCount() == 0)
			{
				if (getenv("GGC_RA3_DRAW_ENTER_LOG") != nullptr && getenv("GGC_RA3_DRAW_ENTER_LOG")[0] == '1')
					fprintf(stderr, "[drawenter] f%u %u %s: bombard shot %d: player %d's store empty, asleep\n", now, (unsigned)obj->getID(),
						obj->getTemplate()->getName().str(), (int)m_shots, (int)p->getPlayerIndex());
				return UPDATE_SLEEP_FOREVER;
			}
	const WeaponTemplate *w = TheWeaponStore ? TheWeaponStore->findWeaponTemplate(d->m_weaponName) : nullptr;
	// OpenCNC (rules 4, E228 12-11, L3 BOMBARD_OFFSETS: 7AA030, E2) the shot at its position plus the offset of this shot drawn as it was
	// made (the table used up -- a save of version 1 -- two draws now, as 7AA030), its own z, nothing drawn. GGC_RA3_BOMBARD_OFFSETS_OLD=1:
	// below, as before
	if (w && ra3BombardOffsetsOn())
	{
		const ICoord2D off = m_shots < (Int)m_ra3Offsets.size() ? m_ra3Offsets[m_shots] : ra3DrawOffset();
		Coord3D at = *obj->getPosition();
		at.x += (Real)off.x;
		at.y += (Real)off.y;
		if (getenv("GGC_RA3_DRAW_ENTER_LOG") != nullptr && getenv("GGC_RA3_DRAW_ENTER_LOG")[0] == '1')
			fprintf(stderr, "[drawenter] f%u %u %s: bombard shot %d at %.2f %.2f %.2f (offset %d %d)\n", now, (unsigned)obj->getID(),
				obj->getTemplate()->getName().str(), (int)m_shots, at.x, at.y, at.z, (int)off.x, (int)off.y);
		TheWeaponStore->createAndFireTempWeapon(w, obj, &at);
	}
	else
	if (w)
	{
		const Real angle = GameLogicRandomValueReal(0.0f, 2.0f * PI);
		const Real dist = d->m_spreadMax > d->m_spreadMin ? GameLogicRandomValueReal(d->m_spreadMin, d->m_spreadMax) : d->m_spreadMin;
		Coord3D at = *obj->getPosition();
		at.x += DETMATH_cosf(angle) * dist;
		at.y += DETMATH_sinf(angle) * dist;
		at.z = groundUnder(at);
		TheWeaponStore->createAndFireTempWeapon(w, obj, &at);
	}
	++m_shots;
	// OpenCNC (rules 4, E203 12-07, 8c BOMBARD_DRAW: R48C-23 / MCB1-4, 722A60 -> 6F0C80 -> 600A80, E1 + E2) the next shot: one logic draw
	// in [trunc(15 x Low), trunc(15 x High)] (lo >= hi: lo, no draw); 0: the next frame. GGC_RA3_BOMBARD_DRAW_OLD=1 (or no
	// RA3DelayFramesMin): two draws, the second's, in ceil'd milliseconds, as before. (UsePlayerStore implemented above under E241.)
	if (ra3BombardDrawOn() && d->m_ra3DelayLo >= 0)
	{
		const UnsignedInt ra3Wait = ra3NextDelay();
		m_nextFrame = now + (ra3Wait ? ra3Wait : 1);
	}
	else
	m_nextFrame = now + (nextDelay() ? nextDelay() : 1);
	return m_shots >= d->m_maxShots ? UPDATE_SLEEP_FOREVER : UPDATE_SLEEP(m_nextFrame - now);
}

//-------------------------------------------------------------------------------------------------
void RA3BombardAreaUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
//-------------------------------------------------------------------------------------------------
void RA3BombardAreaUpdate::xfer( Xfer *xfer )
{
	// OpenCNC (rules 4, E228 12-11, L3 BOMBARD_OFFSETS) 2: the offsets drawn as it was made (below)
	XferVersion currentVersion = 2;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	xfer->xferInt( &m_shots );
	xfer->xferUnsignedInt( &m_nextFrame );
	// OpenCNC (rules 4, E228 12-11, L3 BOMBARD_OFFSETS) version 2: the offsets drawn as it was made (empty under =1 and rules 3)
	if (version >= 2)
	{
		UnsignedShort n = (UnsignedShort)m_ra3Offsets.size();
		xfer->xferUnsignedShort( &n );
		if (xfer->getXferMode() == XFER_LOAD)
			m_ra3Offsets.resize(n);
		for (ICoord2D &o : m_ra3Offsets)
		{
			xfer->xferInt( &o.x );
			xfer->xferInt( &o.y );
		}
	}
}

//-------------------------------------------------------------------------------------------------
void RA3BombardAreaUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}

// ================================================================================================
// RA3SuckUpObjectsUpdate
// ================================================================================================

//-------------------------------------------------------------------------------------------------
void RA3SuckUpObjectsUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "InitialDelay", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3SuckUpObjectsUpdateModuleData, m_initialDelay) },
		{ "Duration", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3SuckUpObjectsUpdateModuleData, m_duration) },
		{ "Radius", INI::parseReal, nullptr, offsetof(RA3SuckUpObjectsUpdateModuleData, m_radius) },
		{ "DeathHeight", INI::parseReal, nullptr, offsetof(RA3SuckUpObjectsUpdateModuleData, m_deathHeight) },
		{ "LiftVelocity", INI::parseReal, nullptr, offsetof(RA3SuckUpObjectsUpdateModuleData, m_liftVelocity) },
		{ "Filter", parseFilter, nullptr, offsetof(RA3SuckUpObjectsUpdateModuleData, m_filter) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3SuckUpObjectsUpdate::RA3SuckUpObjectsUpdate( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData )
{
	const RA3SuckUpObjectsUpdateModuleData *d = getRA3SuckUpObjectsUpdateModuleData();
	m_start = TheGameLogic->getFrame() + d->m_initialDelay;
	m_end = m_start + d->m_duration;
	setWakeFrame(getObject(), d->m_initialDelay ? UPDATE_SLEEP(d->m_initialDelay) : UPDATE_SLEEP_NONE);
}

//-------------------------------------------------------------------------------------------------
RA3SuckUpObjectsUpdate::~RA3SuckUpObjectsUpdate()
{
}

//-------------------------------------------------------------------------------------------------
void RA3SuckUpObjectsUpdate::release()
{
	for (ObjectID id : m_held)
		if (Object *o = TheGameLogic->findObjectByID(id))
		{
			// (P2) on along its curve; let go where it lands
			PhysicsBehavior *physics = o->getPhysics();
			if (physics && physics->ra3InFlight() && !o->isEffectivelyDead())
			{
				physics->ra3SetReleaseHeldOnLand();
				continue;
			}
			o->clearDisabled(DISABLED_HELD);
			RA3WeaponStatuses::set(o, "LIFTED_INTO_AIR", FALSE);
			if (!o->isEffectivelyDead())
			{
				Coord3D pos = *o->getPosition();
				pos.z = groundUnder(pos);
				o->setPosition(&pos);
			}
		}
	m_held.clear();
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3SuckUpObjectsUpdate::update()
{
	const RA3SuckUpObjectsUpdateModuleData *d = getRA3SuckUpObjectsUpdateModuleData();
	Object *obj = getObject();
	const UnsignedInt now = TheGameLogic->getFrame();
	if (now < m_start)
		return UPDATE_SLEEP(m_start - now);
	if (obj->isEffectivelyDead() || now >= m_end)
	{
		release();
		return UPDATE_SLEEP_FOREVER;
	}
	// what comes within its reach is taken
	SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(obj, d->m_radius, FROM_BOUNDINGSPHERE_2D);
	MemoryPoolObjectHolder hold(iter);
	for (Object *o = iter->first(); o; o = iter->next())
	{
		if (o == obj || o->isEffectivelyDead() || hasHeld(m_held, o->getID()) || !d->m_filter.matches(o, obj))
			continue;
		m_held.push_back(o->getID());
		o->setDisabled(DISABLED_HELD);
		RA3WeaponStatuses::set(o, "LIFTED_INTO_AIR", TRUE);
		if (AIUpdateInterface *ai = o->getAI())
			RA3Orders::aiIdle(ai, RA3Orders::ORIGIN_POWER, CMD_FROM_AI);
		// (P2, 759360) along a curve to where the satellite is, tumbling: the apex the ground there (asked from above)
		// plus 1.25 DeathHeight (the ground's height taken as a height, as the original), LiftVelocity a sample
		PhysicsBehavior *physics = o->getPhysics();
		if (physics && PhysicsBehavior::ra3Ballistic(o))
		{
			const Coord3D at = *obj->getPosition();
			Coord3D above = at;
			above.z = 10000.0f;
			const Real ground = TheTerrainLogic->getLayerHeight(at.x, at.y, TheTerrainLogic->getHighestLayerForDestination(&above),
				nullptr, true);
			physics->ra3SetTumble(TRUE);
			physics->ra3LaunchCurve(at, ground + 1.25f * d->m_deathHeight, d->m_liftVelocity, nullptr, nullptr);
		}
	}
	// up, so as to be at DeathHeight when it ends; there it dies
	const UnsignedInt left = m_end > now ? m_end - now : 1;
	for (size_t i = 0; i < m_held.size();)
	{
		Object *o = TheGameLogic->findObjectByID(m_held[i]);
		if (!o || o->isEffectivelyDead())
		{
			if (o)
			{
				o->clearDisabled(DISABLED_HELD);
				RA3WeaponStatuses::set(o, "LIFTED_INTO_AIR", FALSE);
			}
			m_held.erase(m_held.begin() + i);
			continue;
		}
		Coord3D pos = *o->getPosition();
		const Real top = groundUnder(pos) + d->m_deathHeight;
		PhysicsBehavior *physics = o->getPhysics();
		if (physics && PhysicsBehavior::ra3Ballistic(o))
		{
			// (P2) its physics flies it; at DeathHeight it dies. Landed (the satellite's place reached): let go
			if (pos.z >= top)
			{
				ra3StoreSucked(obj, o);	// OpenCNC (rules 4, E241 12-13, BOMBARD_PLAYER_STORE: 759260, E2) into its player's store
				ra3SuckDone(o);	// OpenCNC (rules 4, E257 12-14, SUCK_DESTROY: 759260, E2) destroyed, not killed; =1: o->kill()
				m_held.erase(m_held.begin() + i);
				continue;
			}
			if (!physics->ra3InFlight())
			{
				o->clearDisabled(DISABLED_HELD);
				RA3WeaponStatuses::set(o, "LIFTED_INTO_AIR", FALSE);
				m_held.erase(m_held.begin() + i);
				continue;
			}
			++i;
			continue;
		}
		pos.z += (top - pos.z) / (Real)left;
		o->setPosition(&pos);
		if (pos.z >= top - 1.0f)
		{
			ra3StoreSucked(obj, o);	// OpenCNC (rules 4, E241 12-13, BOMBARD_PLAYER_STORE: 759260, E2) into its player's store
			ra3SuckDone(o);	// OpenCNC (rules 4, E257 12-14, SUCK_DESTROY: 759260, E2) destroyed, not killed; =1: o->kill()
			m_held.erase(m_held.begin() + i);
			continue;
		}
		++i;
	}
	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
void RA3SuckUpObjectsUpdate::onDelete()
{
	release();
	UpdateModule::onDelete();
}

//-------------------------------------------------------------------------------------------------
void RA3SuckUpObjectsUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
//-------------------------------------------------------------------------------------------------
void RA3SuckUpObjectsUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	xfer->xferUnsignedInt( &m_start );
	xfer->xferUnsignedInt( &m_end );
	UnsignedShort n = (UnsignedShort)m_held.size();
	xfer->xferUnsignedShort( &n );
	if (xfer->getXferMode() == XFER_LOAD)
		m_held.resize(n);
	for (ObjectID &id : m_held)
		xfer->xferObjectID( &id );
}

//-------------------------------------------------------------------------------------------------
void RA3SuckUpObjectsUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}

// ================================================================================================
// RA3SqueezeFlingUpdate
// ================================================================================================

//-------------------------------------------------------------------------------------------------
static void parseSqueezeParticleBone(INI *ini, void *instance, void *, const void *)
{
	RA3SqueezeFlingUpdateModuleData *d = static_cast<RA3SqueezeFlingUpdateModuleData *>(instance);
	const char *sb = ini->getNextTokenOrNull();
	const char *db = ini->getNextTokenOrNull();
	const char *ps = ini->getNextTokenOrNull();
	if (sb && db && ps)
	{
		RA3SqueezeFlingUpdateModuleData::RA3ParticleBonePair p;
		p.srcBone = sb;
		p.dstBone = db;
		p.particleSys = ps;
		d->m_ra3Particles.push_back(std::move(p));
	}
}

void RA3SqueezeFlingUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "DelayBetweenVictims", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3SqueezeFlingUpdateModuleData, m_delayBetweenVictims) },
		{ "EffectDistance", INI::parseReal, nullptr, offsetof(RA3SqueezeFlingUpdateModuleData, m_effectDistance) },
		{ "GatherAcceleration", INI::parseReal, nullptr, offsetof(RA3SqueezeFlingUpdateModuleData, m_gatherAcceleration) },
		{ "HeightOffGround", INI::parseReal, nullptr, offsetof(RA3SqueezeFlingUpdateModuleData, m_heightOffGround) },
		{ "Filter", parseFilter, nullptr, offsetof(RA3SqueezeFlingUpdateModuleData, m_filter) },
		// OpenCNC (rules 4, E224 12-11, L1 SQUEEZE_KILL) the importer's keys, read under rules 4 only (ra3SqueezeOn)
		{ "RA3ScanTime", INI::parseReal, nullptr, offsetof(RA3SqueezeFlingUpdateModuleData, m_ra3ScanTime) },
		{ "RA3DelayTime", INI::parseReal, nullptr, offsetof(RA3SqueezeFlingUpdateModuleData, m_ra3DelayTime) },
		{ "RA3KillFilter", parseFilter, nullptr, offsetof(RA3SqueezeFlingUpdateModuleData, m_ra3KillFilter) },
		{ "RA3ArmTemplate", INI::parseAsciiString, nullptr, offsetof(RA3SqueezeFlingUpdateModuleData, m_ra3ArmTemplate) },
		{ "RA3ModelLength", INI::parseReal, nullptr, offsetof(RA3SqueezeFlingUpdateModuleData, m_ra3ModelLength) },
		{ "RA3VictimShader", INI::parseAsciiString, nullptr, offsetof(RA3SqueezeFlingUpdateModuleData, m_ra3VictimShader) },
		{ "RA3ParticleBone", parseSqueezeParticleBone, nullptr, 0 },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3SqueezeFlingUpdate::RA3SqueezeFlingUpdate( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData ),
	m_nextVictim(0)
{
	setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
}

//-------------------------------------------------------------------------------------------------
RA3SqueezeFlingUpdate::~RA3SqueezeFlingUpdate()
{
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3SqueezeFlingUpdate::update()
{
	// OpenCNC (rules 4, E224 12-11, L1 SQUEEZE_KILL: R49-08) the original's way (ra3Update, below); =1 and rules 3: as before
	if (ra3SqueezeOn())
		return ra3Update();
	const RA3SqueezeFlingUpdateModuleData *d = getRA3SqueezeFlingUpdateModuleData();
	Object *obj = getObject();
	const UnsignedInt now = TheGameLogic->getFrame();
	if (obj->isEffectivelyDead())
	{
		onDelete();
		return UPDATE_SLEEP_FOREVER;
	}
	// the next one: the nearest it takes that it has not got (a structure stays where it is)
	if (now >= m_nextVictim)
	{
		SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(obj, d->m_effectDistance, FROM_BOUNDINGSPHERE_2D,
		                                                                       nullptr, ITER_SORTED_NEAR_TO_FAR);
		MemoryPoolObjectHolder hold(iter);
		for (Object *o = iter->first(); o; o = iter->next())
		{
			if (o == obj || o->isEffectivelyDead() || o->isKindOf(KINDOF_STRUCTURE) || !d->m_filter.matches(o, obj))
				continue;
			Bool have = FALSE;
			for (const Victim &v : m_victims)
				have |= v.id == o->getID();
			if (have)
				continue;
			Victim v;
			v.id = o->getID();
			m_victims.push_back(v);
			o->setDisabled(DISABLED_HELD);
			if (AIUpdateInterface *ai = o->getAI())
				RA3Orders::aiIdle(ai, RA3Orders::ORIGIN_POWER, CMD_FROM_AI);
			m_nextVictim = now + (d->m_delayBetweenVictims ? d->m_delayBetweenVictims : 1);
			break;
		}
	}
	// drawn in, faster and faster, to the middle, where it is crushed
	Coord3D middle = *obj->getPosition();
	middle.z = groundUnder(middle) + d->m_heightOffGround;
	for (size_t i = 0; i < m_victims.size();)
	{
		Victim &v = m_victims[i];
		Object *o = TheGameLogic->findObjectByID(v.id);
		if (!o || o->isEffectivelyDead())
		{
			if (o)
				o->clearDisabled(DISABLED_HELD);
			m_victims.erase(m_victims.begin() + i);
			continue;
		}
		v.speed += d->m_gatherAcceleration;
		Coord3D pos = *o->getPosition();
		const Real dx = middle.x - pos.x, dy = middle.y - pos.y, dz = middle.z - pos.z;
		const Real dist = sqrtf(dx * dx + dy * dy + dz * dz);
		if (dist <= v.speed)
		{
			// crushed in the middle; what is left of it (a slow death) lies on the ground under it
			const ObjectID victimID = v.id;
			o->setPosition(&middle);
			o->clearDisabled(DISABLED_HELD);
			o->kill();
			if (!o->isDestroyed())
			{
				Coord3D down = middle;
				down.z = groundUnder(middle);
				o->setPosition(&down);
			}
			// (Q1) the death can come back here: when it kills this object too, onDelete empties m_victims (the 12
			// computers' baseline game crashed in erase at frame 20038). So the victim is taken out by its ID, if still
			// there; the same as before when nothing came back
			for (size_t k = 0; k < m_victims.size(); ++k)
			{
				if (m_victims[k].id == victimID)
				{
					m_victims.erase(m_victims.begin() + k);
					break;
				}
			}
			continue;
		}
		pos.x += dx / dist * v.speed;
		pos.y += dy / dist * v.speed;
		pos.z += dz / dist * v.speed;
		o->setPosition(&pos);
		++i;
	}
	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
void RA3SqueezeFlingUpdate::onDelete()
{
	// OpenCNC (rules 4, E224 12-11, L1 SQUEEZE_KILL: R49-08, R49A-31; 7DDDE0 -> 7BC460 -> 758E60, E2) the effect gone: each record let go
	if (ra3SqueezeOn())
	{
		ra3ReleaseAll();
		UpdateModule::onDelete();
		return;
	}
	// what it held when it went away falls
	for (const Victim &v : m_victims)
		if (Object *o = TheGameLogic->findObjectByID(v.id))
		{
			o->clearDisabled(DISABLED_HELD);
			if (!o->isEffectivelyDead())
			{
				Coord3D pos = *o->getPosition();
				pos.z = groundUnder(pos);
				o->setPosition(&pos);
			}
		}
	m_victims.clear();
	UpdateModule::onDelete();
}

//-------------------------------------------------------------------------------------------------
void RA3SqueezeFlingUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
//-------------------------------------------------------------------------------------------------
void RA3SqueezeFlingUpdate::xfer( Xfer *xfer )
{
	// OpenCNC (rules 4, E224 12-11, L1 SQUEEZE_KILL) 2: the original's records, its waiting list, interval and next scan (below)
	XferVersion currentVersion = 2;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	xfer->xferUnsignedInt( &m_nextVictim );
	UnsignedShort n = (UnsignedShort)m_victims.size();
	xfer->xferUnsignedShort( &n );
	if (xfer->getXferMode() == XFER_LOAD)
		m_victims.resize(n);
	for (Victim &v : m_victims)
	{
		xfer->xferObjectID( &v.id );
		xfer->xferReal( &v.speed );
	}
	// OpenCNC (rules 4, E224 12-11, L1 SQUEEZE_KILL) version 2: the rules-4 way's state (empty under =1 and rules 3)
	if (version >= 2)
	{
		xfer->xferInt( &m_ra3Interval );
		xfer->xferUnsignedInt( &m_ra3NextScan );
		UnsignedShort np = (UnsignedShort)m_ra3Pending.size();
		xfer->xferUnsignedShort( &np );
		if (xfer->getXferMode() == XFER_LOAD)
			m_ra3Pending.resize(np);
		for (ObjectID &id : m_ra3Pending)
			xfer->xferObjectID( &id );
		UnsignedShort nr = (UnsignedShort)m_ra3Records.size();
		xfer->xferUnsignedShort( &nr );
		if (xfer->getXferMode() == XFER_LOAD)
			m_ra3Records.resize(nr);
		for (Ra3Record &r : m_ra3Records)
		{
			xfer->xferObjectID( &r.victim );
			xfer->xferObjectID( &r.arm );
			xfer->xferInt( &r.mode );
			xfer->xferInt( &r.count );
			xfer->xferReal( &r.speed );
			xfer->xferCoord3D( &r.pos );
		}
	}
}

//-------------------------------------------------------------------------------------------------
void RA3SqueezeFlingUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E224 12-11, the third cycle's L1 SQUEEZE_KILL = the 12-07 order's 9-7: R49-08, claude_docs/r49_result_A-cont 7-2 /
	7-5, DEFERRED R49A-26..33) the magnetic singularity as the original's SqueezeFlingUpdate. Rules 4, a Red Alert 3 game;
	GGC_RA3_SQUEEZE_KILL_OLD=1: the HEAD's (update / onDelete above). Prints (GGC_RA3_SQUEEZE_LOG=1): [ra3squeeze] */
//-------------------------------------------------------------------------------------------------
Bool RA3SqueezeFlingUpdate::ra3SqueezeOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_SQUEEZE_KILL_OLD");
	return TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

static Bool ra3SqueezeLog()
{
	static const Bool on = getenv("GGC_RA3_SQUEEZE_LOG") != nullptr && getenv("GGC_RA3_SQUEEZE_LOG")[0] == '1';
	return on;
}

/// (E224) trunc(15 x seconds) as the original's (the float times 15 cut, not rounded: 0.2 s 3 frames, 0.3 s 4)
static Int ra3Frames15(Real seconds)
{
	const Int n = (Int)((double)seconds * 15.0);
	return n > 0 ? n : 0;
}

/// OpenCNC (rules 4, E238 12-12, the third cycle's group 2 no. 11 L5b SQUEEZE_SCAN: t50a s2 = r50_t50a_result_C 5-3 / 5-4 (R50TC-13), E3:
/// each of 14 dead infantrymen let go in the next frame, frames 50319 / 50320 / 50321 in a row; E2: 7DAA2E-7DAAB6, fld ScanTime, fistp
/// (truncating), imul [CAF9D0] = 15, x G, fistp, + now -> +0x48) the next scan = now + trunc(trunc(ScanTime) x 15 x G): the seconds cut
/// FIRST, so the singularity's 0.2 s gives 0, a scan every frame (the original's quirk, rule 10: kept; r49's "every 3 frames" a misreading).
/// Asked only under SQUEEZE_KILL's way (ra3Update). GGC_RA3_SQUEEZE_SCAN_OLD=1: trunc(15 x ScanTime) (3 frames), as before
static Bool ra3SqueezeScanOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_SQUEEZE_SCAN_OLD");
	return !(v != nullptr && v[0] == '1');
}

/// OpenCNC (rules 4, E257 12-14, the fourth cycle's no. 7: R51-13 / -14 / -15 / -44, E2) the four parts of SQUEEZE_KILL's way the 51st round
/// settled, each a switch of its own, asked under SQUEEZE_KILL's way only (ra3Update / ra3ReleaseAll: rules 4); =1: E224's stand-in, as before.
/// SQUEEZE_RELEASE_RESET (R51-13 = R51B-44 / -45: 758E60 resets the machine of any victim found, 823630 then 6EF560): ra3Release
static Bool ra3SqueezeReleaseResetOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_SQUEEZE_RELEASE_RESET_OLD");
	return !(v != nullptr && v[0] == '1');
}

/// (E257) SQUEEZE_BASESPEED (R51-14 = R51B-46 / -47: 758AE0's v = the current locomotor's +8 = the LocomotorSet's Speed, a second): ra3Pull
static Bool ra3SqueezeBaseSpeedOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_SQUEEZE_BASESPEED_OLD");
	return !(v != nullptr && v[0] == '1');
}

/// (E257) SQUEEZE_STEP_TEST (R51-15 = R51B-49 / -50: 740A10 = 690C20 and 6A7380): ra3Pull (Pathfinder::ra3SqueezeStepFits)
static Bool ra3SqueezeStepTestOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_SQUEEZE_STEP_TEST_OLD");
	return !(v != nullptr && v[0] == '1');
}

/// (E257) SQUEEZE_QUERY (R51-44 = R51D-12: 7DAA10's Query_arg0 kind 0, Span_sort28's 7408E0: the plane distance of the centres): ra3Scan
static Bool ra3SqueezeQueryOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_SQUEEZE_QUERY_OLD");
	return !(v != nullptr && v[0] == '1');
}

/// (E224) as the original's 79EA50(o, type, death, 0): damage of its whole health that kills (the kill flag), from no one
static void ra3SqueezeKill(Object *o, DamageType type, DeathType death)
{
	BodyModuleInterface *body = o != nullptr ? o->getBodyModule() : nullptr;
	if (body == nullptr || o->isEffectivelyDead())
		return;
	DamageInfo di;
	di.in.m_damageType = type;
	di.in.m_deathType = death;
	di.in.m_sourceID = INVALID_ID;
	di.in.m_amount = body->getMaxHealth();
	di.in.m_kill = TRUE;
	o->attemptDamage(&di);
}

std::vector<AsciiString> RA3SqueezeFlingUpdate::armObjectsOf(const ThingTemplate *t)
{
	std::vector<AsciiString> out;
	if (!t)
		return out;
	const ModuleInfo &mi = t->getBehaviorModuleInfo();
	for (Int i = 0; i < mi.getCount(); ++i)
		if (const RA3SqueezeFlingUpdateModuleData *d = dynamic_cast<const RA3SqueezeFlingUpdateModuleData *>(mi.getNthData(i)))
			if (d->m_ra3ArmTemplate.isNotEmpty())
				out.push_back(d->m_ra3ArmTemplate);
	return out;
}

/// (E224) 7DE9F0 (sm27, E1; returns 1: every frame): the effect at HeightOffGround over the ground (7E3D00), the scan when due (7DAA10),
/// the interval (7DE8E0, E2: its counter at +68 taken down when not 0; at 0 the waiting list's head gets a record (7DDB60) when its object
/// is found, the head dropped either way, then Rand(1, trunc(15 x DelayBetweenVictimsTime)) drawn (600A80, the list empty or not: the
/// original's quirk, kept), then each record (7CF270; a new one in its own frame: its count 14 there, 0 at k + 14)
UpdateSleepTime RA3SqueezeFlingUpdate::ra3Update()
{
	const RA3SqueezeFlingUpdateModuleData *d = getRA3SqueezeFlingUpdateModuleData();
	Object *obj = getObject();
	if (obj->isEffectivelyDead())
	{
		ra3ReleaseAll();
		return UPDATE_SLEEP_FOREVER;
	}
	Coord3D at = *obj->getPosition();
	at.z = groundUnder(at) + d->m_heightOffGround;
	obj->setPosition(&at);
	const UnsignedInt now = TheGameLogic->getFrame();
	if (now >= m_ra3NextScan)
		ra3Scan(d, now);
	if (m_ra3Interval > 0)
		--m_ra3Interval;
	if (m_ra3Interval == 0)
	{
		const size_t waiting = m_ra3Pending.size();
		if (!m_ra3Pending.empty())
		{
			const ObjectID id = m_ra3Pending.front();
			m_ra3Pending.erase(m_ra3Pending.begin());
			if (Object *o = id != INVALID_ID ? TheGameLogic->findObjectByID(id) : nullptr)
				ra3MakeRecord(d, o);
		}
		m_ra3Interval = GameLogicRandomValue(1, ra3Frames15(d->m_ra3DelayTime));
		if (ra3SqueezeLog())
			fprintf(stderr, "[ra3squeeze] f%u fx %u: next in %d (%u were waiting)\n", now, (unsigned)obj->getID(), (int)m_ra3Interval,
				(unsigned)waiting);
	}
	for (size_t i = 0; i < m_ra3Records.size(); ++i)
		ra3Dispatch(d, i);
	return UPDATE_SLEEP_NONE;
}

/// (E224) 7DAA10 (sm27, E1 + E2): next = now + trunc(trunc(15 x ScanTime) x G) (CAF9D0 = 15; G = 1 here); Query_arg0 within EffectDistance,
/// sorted, with Filter (relationships from the effect's player) and BE8FDC (6DE850: the same +0x471 bit 3 as the effect, its OFF_MAP:
/// STAND-IN name, r38), BE8FCC (6DE800: not dying), BE8FEC (6DEB20: not itself); 774A80: the found ones neither recorded nor waiting to the
/// end of the waiting list; 7DA8B0: a record whose victim is not found let go (7BC460) and dropped, a waiting one not found dropped;
/// Span_sort28: the list by the distance from the effect's place. STAND-IN: the query's distance FROM_BOUNDINGSPHERE_2D (kind 0, E0), the
/// sort's the 3-D distance of the positions (its metric E0)
/// (E257 12-14, SQUEEZE_QUERY: R51-44 = R51D-9 / -10 / -12, E2) the original's: kind 0 = 994690, the plane distance of the centres, within
/// EffectDistance; Span_sort28 = std::sort with 7408E0, the plane distance of the centres from the effect's place. STAND-IN kept: the tie
/// order (std::sort is not stable, the query's own order a quadtree's; ours stable on the partition's order). GGC_RA3_SQUEEZE_QUERY_OLD=1:
/// the stand-in above
void RA3SqueezeFlingUpdate::ra3Scan(const RA3SqueezeFlingUpdateModuleData *d, UnsignedInt now)
{
	Object *obj = getObject();
	m_ra3NextScan = now + (UnsignedInt)ra3Frames15(d->m_ra3ScanTime);
	// OpenCNC (rules 4, E238 12-12, L5b SQUEEZE_SCAN: R50TC-13) the seconds cut first (0.2 s: the next scan this frame's next)
	if (ra3SqueezeScanOn())
		m_ra3NextScan = now + (UnsignedInt)ra3Frames15((Real)(Int)d->m_ra3ScanTime);
	std::vector<ObjectID> found;
	{
		// OpenCNC (rules 4, E257 12-14, SQUEEZE_QUERY: 7DAA10's Query_arg0(.., kind 0, .., sorted 1), E2) by the centre's plane distance;
		// GGC_RA3_SQUEEZE_QUERY_OLD=1: the bounding circles (E224's)
		const DistanceCalculationType ra3Kind = ra3SqueezeQueryOn() ? FROM_CENTER_2D : FROM_BOUNDINGSPHERE_2D;
		SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(obj, d->m_effectDistance, ra3Kind,
																			   nullptr, ITER_SORTED_NEAR_TO_FAR);
		MemoryPoolObjectHolder hold(iter);
		for (Object *o = iter->first(); o; o = iter->next())
			if (o != obj && !o->isEffectivelyDead() && o->isOffMap() == obj->isOffMap() && d->m_filter.matches(o, obj))
				found.push_back(o->getID());
	}
	auto has = [](const std::vector<ObjectID> &v, ObjectID id) { return std::find(v.begin(), v.end(), id) != v.end(); };
	for (ObjectID id : found)
	{
		Bool recorded = FALSE;
		for (const Ra3Record &r : m_ra3Records)
			recorded |= r.victim == id;
		if (!recorded && !has(m_ra3Pending, id))
			m_ra3Pending.push_back(id);
	}
	for (size_t i = 0; i < m_ra3Records.size();)
	{
		if (has(found, m_ra3Records[i].victim))
		{
			++i;
			continue;
		}
		const Ra3Record r = m_ra3Records[i];
		m_ra3Records.erase(m_ra3Records.begin() + i);
		ra3Release(r);
	}
	for (size_t i = 0; i < m_ra3Pending.size();)
	{
		if (has(found, m_ra3Pending[i]))
			++i;
		else
			m_ra3Pending.erase(m_ra3Pending.begin() + i);
	}
	if (m_ra3Pending.size() > 1)
	{
		const Coord3D at = *obj->getPosition();
		std::vector<std::pair<Real, ObjectID>> keyed;
		for (ObjectID id : m_ra3Pending)
		{
			const Object *o = TheGameLogic->findObjectByID(id);
			Real dd = 0;
			if (o)
			{
				const Real dx = o->getPosition()->x - at.x, dy = o->getPosition()->y - at.y, dz = o->getPosition()->z - at.z;
				dd = ra3SqueezeQueryOn() ? dx * dx + dy * dy : dx * dx + dy * dy + dz * dz;	// (E257, SQUEEZE_QUERY: 7408E0, the plane)
			}
			keyed.push_back(std::make_pair(dd, id));
		}
		std::stable_sort(keyed.begin(), keyed.end(),
						 [](const std::pair<Real, ObjectID> &a, const std::pair<Real, ObjectID> &b) { return a.first < b.first; });
		for (size_t k = 0; k < keyed.size(); ++k)
			m_ra3Pending[k] = keyed[k].second;
	}
}

/// (E224) 7DDB60 (E1 + E2): the record (its count 15: CB1580, E2; mode 0, the pull's speed 0, the victim's place) and, with ArmTemplate, its arm:
/// a real object (Object_create: object ids, the CRC) at the effect's place, facing the victim, the effect's team. Its drawn scale (+604) not set
void RA3SqueezeFlingUpdate::ra3MakeRecord(const RA3SqueezeFlingUpdateModuleData *d, Object *victim)
{
	Object *obj = getObject();
	Ra3Record r;
	r.victim = victim->getID();
	r.pos = *victim->getPosition();
	const Coord3D at = *obj->getPosition();
	if (d->m_ra3ArmTemplate.isNotEmpty())
		if (const ThingTemplate *tt = TheThingFactory->findTemplate(d->m_ra3ArmTemplate, FALSE))
			if (Object *arm = TheThingFactory->newObject(tt, obj->getTeam()))
			{
				arm->setPosition(&at);
				arm->setOrientation(DETMATH_atan2f(r.pos.y - at.y, r.pos.x - at.x));
				r.arm = arm->getID();
			}
	m_ra3Records.push_back(r);
	if (ra3SqueezeLog())
		fprintf(stderr, "[ra3squeeze] f%u fx %u: record %u (%s) at %.1f %.1f, arm %u, %u records\n", TheGameLogic->getFrame(),
			(unsigned)obj->getID(), (unsigned)r.victim, victim->getTemplate()->getName().str(), r.pos.x, r.pos.y, (unsigned)r.arm,
			(unsigned)m_ra3Records.size());
}

/// (E224) 7CF270 (E1): its victim by id; mode 1: 7AC130 (its count down, at 0 its arm killed); found, mode 0: 7CF1B0 (E2: the place, the
/// count down; at 0: KillFilter takes it (4E39C0 with the effect's player) -> 79EA50(it, 35 TESLA, 11 ELECTROCUTED, 0), mode 2, its id
/// cleared; else mode 2, its AI's command 45 (71B640(AI+0x24, 0, 2): frame 0 -> 6F0310: the machine reset, the source AI, state 42 for
/// good: our AICMD_BUSY through RA3Orders, the command entry 787500 as any module's) THEN 7AE860(it, 2 EMP, 0x3FFFFFFF); the shader not
/// done); found, mode 2: 758B60 (ra3Pull); not found: mode 1, the count 15; then 7BC230 (the arm). A kill may come back to this module
/// (onDelete: the records emptied, the HEAD's Q1): nothing of the record used after it but through its index
void RA3SqueezeFlingUpdate::ra3Dispatch(const RA3SqueezeFlingUpdateModuleData *d, size_t i)
{
	Object *obj = getObject();
	Ra3Record &r = m_ra3Records[i];
	Object *v = r.victim != INVALID_ID ? TheGameLogic->findObjectByID(r.victim) : nullptr;
	if (r.mode == 1)
	{
		if (r.count > 0 && --r.count == 0 && r.arm != INVALID_ID)
		{
			Object *arm = TheGameLogic->findObjectByID(r.arm);
			r.arm = INVALID_ID;
			ra3SqueezeKill(arm, DAMAGE_UNRESISTABLE, DEATH_NORMAL);
		}
	}
	else if (v != nullptr && r.mode == 0)
	{
		r.pos = *v->getPosition();
		if (r.count > 0 && --r.count == 0)
		{
			r.mode = 2;
			const ObjectID vid = r.victim;
			if (d->m_ra3KillFilter.isSet() && d->m_ra3KillFilter.matches(v, obj))
			{
				r.victim = INVALID_ID;
				if (ra3SqueezeLog())
					fprintf(stderr, "[ra3squeeze] f%u fx %u: %u (%s) electrocuted (TESLA, ELECTROCUTED) at %.1f %.1f\n", TheGameLogic->getFrame(),
						(unsigned)obj->getID(), (unsigned)vid, v->getTemplate()->getName().str(), v->getPosition()->x, v->getPosition()->y);
				ra3SqueezeKill(v, DAMAGE_RA3_TESLA, DEATH_ELECTROCUTED);
			}
			else
			{
				if (AIUpdateInterface *ai = v->getAI())
					RA3Orders::aiBusy(ai, RA3Orders::ORIGIN_POWER, CMD_FROM_AI);
				v->setDisabled(DISABLED_EMP);	// FOREVER = 0x3FFFFFFF, as 7AE860's
				if (ra3SqueezeLog())
					fprintf(stderr, "[ra3squeeze] f%u fx %u: %u (%s) EMPed for good, busy (AI state %d)\n", TheGameLogic->getFrame(),
						(unsigned)obj->getID(), (unsigned)vid, v->getTemplate()->getName().str(), v->getAI() ? (int)v->getAI()->getAIStateType() : -1);
			}
			if (i >= m_ra3Records.size())
				return;
		}
	}
	else if (v != nullptr && r.mode == 2)
		ra3Pull(d, r, v);
	else if (v == nullptr)
	{
		r.mode = 1;
		r.count = 15;
	}
	ra3ArmStep(i);
}

/// (E224) 758B60 (E1; the data's fields E2): the victim's place; not IMMOBILE (template +192 0x10): d = the centre (the effect's place, its z the
/// ground + HeightOffGround) - the place, 3-D unit; speed += GatherAcceleration; k = clamp(v x 0.01, 0.1, 1.0) (758AE0); p = the place +
/// d x speed x k; (centre - p) . d <= 0 (past the centre): not moved; else p if it may step there (740A10), else the side step place + (d.y,
/// -d.x, 0) (one unit, not times the speed), else the speed 0. Put there on the ground (its z the ground's). STAND-IN: v = the current
/// locomotor's top speed a second (758AE0's +8 / the group's 7435B0 E0); "may step there" = Pathfinder::validMovementPosition (the cell's
/// surfaces; 740A10's second half E0). No damage, no death, nothing outward, no draw
/// (E257 12-14, the 51st round, E2) v (R51-14 = R51B-46 / -47): 758AE0's +8 is the current locomotor's LocomotorSet Speed a second (715100's
/// second argument, 78DB10's entry), undamaged, no modifier, no cap (Loc36): SQUEEZE_BASESPEED takes our current locomotor's template's
/// getActualMaxSpeed x 15 (the importer's Speed / 15 back; a float's last bit aside); =1 the damaged / modified / capped one. The group's
/// 7435B0 (way 3) is no stand-in (R51B-48, E1 + E2 data): only an aircraft that circles (CirclingRadius > 0) is in such a group and the
/// singularity's Filter leaves the airborne out, so "not done" is the original's. "May it step there" (R51-15 = R51B-49 / -50, E2 + E1):
/// SQUEEZE_STEP_TEST asks Pathfinder::ra3SqueezeStepFits (690C20's footprint test and 6A7380's 0x3E line query; 740A10's second half returns 0
/// both ways: never "yes", not done), and after the step its goal claim follows (6B1B40, R49-08 E1; its place's claims are setPosition's);
/// =1 validMovementPosition, as before
void RA3SqueezeFlingUpdate::ra3Pull(const RA3SqueezeFlingUpdateModuleData *d, Ra3Record &r, Object *victim)
{
	r.pos = *victim->getPosition();
	if (victim->isKindOf(KINDOF_IMMOBILE))
		return;
	const Coord3D c = *getObject()->getPosition();
	Coord3D dir;
	dir.x = c.x - r.pos.x;
	dir.y = c.y - r.pos.y;
	dir.z = c.z - r.pos.z;
	const Real len = sqrtf(dir.x * dir.x + dir.y * dir.y + dir.z * dir.z);
	if (len > 0)
	{
		dir.x /= len;
		dir.y /= len;
		dir.z /= len;
	}
	r.speed += d->m_gatherAcceleration;
	Real v = 0;
	AIUpdateInterface *ai = victim->getAI();
	if (ai != nullptr && ai->getCurLocomotor() != nullptr)
		v = ai->getCurLocomotor()->getMaxSpeedForCondition(victim->getBodyModule() ? victim->getBodyModule()->getDamageState() : BODY_PRISTINE) *
			LOGICFRAMES_PER_SECOND;
	// OpenCNC (rules 4, E257 12-14, SQUEEZE_BASESPEED: 758AE0's +8, R51-14, E2) the template's undamaged Speed a second (no modifier, no cap)
	if (ra3SqueezeBaseSpeedOn() && ai != nullptr && ai->getCurLocomotor() != nullptr)
		v = ai->getCurLocomotor()->ra3BaseSpeed() * LOGICFRAMES_PER_SECOND;
	Real k = v * 0.01f;
	if (k < 0.1f)
		k = 0.1f;
	if (k > 1.0f)
		k = 1.0f;
	Coord3D p = r.pos;
	p.x += dir.x * r.speed * k;
	p.y += dir.y * r.speed * k;
	p.z += dir.z * r.speed * k;
	if ((c.x - p.x) * dir.x + (c.y - p.y) * dir.y + (c.z - p.z) * dir.z <= 0)
		return;
	auto mayStep = [&](const Coord3D &at) -> Bool
	{
		if (ai == nullptr || TheAI == nullptr || TheAI->pathfinder() == nullptr)
			return TRUE;
		// OpenCNC (rules 4, E257 12-14, SQUEEZE_STEP_TEST: 740A10 = 690C20 && 6A7380(0x3E), R51-15, E2 + E1) the footprint and the line
		if (ra3SqueezeStepTestOn())
			return TheAI->pathfinder()->ra3SqueezeStepFits(victim, at);
		return TheAI->pathfinder()->validMovementPosition(victim->getCrusherLevel() > 0, victim->getLayer(), ai->getLocomotorSet(), &at);
	};
	Coord3D side = r.pos;
	side.x += dir.y;
	side.y -= dir.x;
	const Coord3D *to = mayStep(p) ? &p : mayStep(side) ? &side : nullptr;
	if (to == nullptr)
	{
		if (ra3SqueezeLog())
			fprintf(stderr, "[ra3squeeze] f%u fx %u: %u (%s) no step (740A10: %s), its speed 0\n", TheGameLogic->getFrame(), (unsigned)getObject()->getID(),
				(unsigned)victim->getID(), victim->getTemplate()->getName().str(), ra3SqueezeStepTestOn() ? "690C20 / 6A7380" : "the cell");
		r.speed = 0;
		return;
	}
	Coord3D put = *to;
	put.z = groundUnder(put);
	victim->setPosition(&put);
	// OpenCNC (rules 4, E257 12-14, SQUEEZE_STEP_TEST: 6B1B40 after 758B60's step, R49-08 E1) its goal claim where it is now, so that the next
	// one's footprint test meets it (its place's claim: setPosition's Pathfinder::updatePos)
	if (ra3SqueezeStepTestOn() && TheAI != nullptr && TheAI->pathfinder() != nullptr)
		TheAI->pathfinder()->updateGoal(victim, &put, victim->getLayer());
}

/// (E224) 7BC230 (E1): the arm at the effect's place, facing its victim's last place (its drawn scale, distance / ModelLength, and the
/// particles between its bones not done: drawn only)
void RA3SqueezeFlingUpdate::ra3ArmStep(size_t i)
{
	const Ra3Record &r = m_ra3Records[i];
	Object *arm = r.arm != INVALID_ID ? TheGameLogic->findObjectByID(r.arm) : nullptr;
	if (arm == nullptr || arm->isEffectivelyDead())
		return;
	const Coord3D at = *getObject()->getPosition();
	arm->setPosition(&at);
	arm->setOrientation(DETMATH_atan2f(r.pos.y - at.y, r.pos.x - at.x));
	const char *visOld = GGC_LOGIC_ENV("GGC_RA3_CLIENT_VISUAL_1B2_OLD");
	if (TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !(visOld && visOld[0] == '1'))
	{
		const RA3SqueezeFlingUpdateModuleData *d = getRA3SqueezeFlingUpdateModuleData();
		if (Drawable *armDraw = arm->getDrawable())
		{
			if (d->m_ra3ModelLength > 0.01f)
			{
				const Real dx = r.pos.x - at.x, dy = r.pos.y - at.y, dz = r.pos.z - at.z;
				const Real dist = sqrtf(dx * dx + dy * dy + dz * dz);
				armDraw->setInstanceScale(std::max(0.01f, dist / d->m_ra3ModelLength));
			}
		}
	}
}

/// (E224) 7BC460 -> 758E60 (E2): its victim still there: 745A50(it, 2) (EMP cleared, whatever its mode), the shader off (not done), its
/// machine's vt+0x1C (STAND-IN: a mode-2 victim's machine, in AI_BUSY, reset to its default state: not a command, so a command kept while
/// it was EMPed is given back as after any EMP); its arm killed (79EA50(arm, 6 UNRESISTABLE, 1 NORMAL)); the particles let go (not done)
/// (E257 12-14, the 51st round: R51-13 = R51B-43 / -44, E2) the EMP cleared whatever its mode is the original's, not a reading (758E65 push 2,
/// call 745A50 with no read of the mode; 7DA8B0 / 7BC460 read none either: E224-EMP-MODE0). The machine: 758EA3 calls vt+0x1C = 823630,
/// resetToDefaultState (an unending temporary state kept, a locked machine not reset; the AI woken for the next frame, 6EF560), for every
/// victim found, whatever its mode or AI state: SQUEEZE_RELEASE_RESET (so one that left the squeeze's reach in its 15 frames stops, its
/// command gone: the original's quirk, kept). STAND-IN: one effectively dead not reset (a dying machine's lock E0); no unending temporary
/// state of ours. =1: a mode-2 victim in AI_BUSY only, as before
void RA3SqueezeFlingUpdate::ra3Release(const Ra3Record &r)
{
	if (Object *v = r.victim != INVALID_ID ? TheGameLogic->findObjectByID(r.victim) : nullptr)
	{
		v->clearDisabled(DISABLED_EMP);
		// OpenCNC (rules 4, E257 12-14, SQUEEZE_RELEASE_RESET: 758E60 -> 823630 -> 6EF560, R51-13, E2) any victim found
		if (ra3SqueezeReleaseResetOn())
		{
			if (!v->isEffectivelyDead())
				if (AIUpdateInterface *ai = v->getAI())
					if (ai->ra3RootMachine() != nullptr)
					{
						ai->ra3RootMachine()->resetToDefaultState();
						ai->ra3WakeUpNow();
						if (ra3SqueezeLog())
							fprintf(stderr, "[ra3squeeze] f%u fx %u: %u (%s) its machine reset (758E60 vt+0x1C, mode %d)\n", TheGameLogic->getFrame(),
								(unsigned)getObject()->getID(), (unsigned)r.victim, v->getTemplate()->getName().str(), (int)r.mode);
					}
		}
		else
		if (r.mode == 2 && !v->isEffectivelyDead())
			if (AIUpdateInterface *ai = v->getAI())
				if (ai->getAIStateType() == AI_BUSY && ai->ra3RootMachine() != nullptr)
					ai->ra3RootMachine()->resetToDefaultState();
		if (ra3SqueezeLog())
			fprintf(stderr, "[ra3squeeze] f%u fx %u: %u (%s) let go (mode %d), EMP cleared\n", TheGameLogic->getFrame(),
				(unsigned)getObject()->getID(), (unsigned)r.victim, v->getTemplate()->getName().str(), (int)r.mode);
	}
	if (r.arm != INVALID_ID)
		ra3SqueezeKill(TheGameLogic->findObjectByID(r.arm), DAMAGE_UNRESISTABLE, DEATH_NORMAL);
}

void RA3SqueezeFlingUpdate::ra3ReleaseAll()
{
	std::vector<Ra3Record> all;
	all.swap(m_ra3Records);
	m_ra3Pending.clear();
	for (const Ra3Record &r : all)
		ra3Release(r);
}

// ================================================================================================
// RA3DestroyObjectsUpdate
// ================================================================================================

//-------------------------------------------------------------------------------------------------
void RA3DestroyObjectsUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "Radius", INI::parseReal, nullptr, offsetof(RA3DestroyObjectsUpdateModuleData, m_radius) },
		{ "Filter", parseFilter, nullptr, offsetof(RA3DestroyObjectsUpdateModuleData, m_filter) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3DestroyObjectsUpdate::RA3DestroyObjectsUpdate( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData )
{
	setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
}

//-------------------------------------------------------------------------------------------------
RA3DestroyObjectsUpdate::~RA3DestroyObjectsUpdate()
{
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3DestroyObjectsUpdate::update()
{
	const RA3DestroyObjectsUpdateModuleData *d = getRA3DestroyObjectsUpdateModuleData();
	Object *obj = getObject();
	SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(obj, d->m_radius, FROM_BOUNDINGSPHERE_2D);
	MemoryPoolObjectHolder hold(iter);
	for (Object *o = iter->first(); o; o = iter->next())
		if (o != obj && !o->isDestroyed() && d->m_filter.matches(o, obj))
			TheGameLogic->destroyObject(o);
	return UPDATE_SLEEP_FOREVER;
}

//-------------------------------------------------------------------------------------------------
void RA3DestroyObjectsUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
//-------------------------------------------------------------------------------------------------
void RA3DestroyObjectsUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3DestroyObjectsUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}

// ================================================================================================
// RA3ParabolicCurveUpdate
// ================================================================================================

ObjectID RA3ParabolicCurveUpdate::s_powerTarget = INVALID_ID;

//-------------------------------------------------------------------------------------------------
RA3ParabolicCurveUpdate::RA3ParabolicCurveUpdate( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData ),
	m_phase(DONE), m_startFrame(0), m_speed(1), m_progress(0), m_groundZ(0), m_awayFrames(0)
{
	m_flight.target.zero();
	m_flight.offset.zero();
	// OpenCNC (rules 4, E146 12-04, spec A)
	m_ra3On = FALSE;
	m_ra3T.zero();
	m_ra3P.zero();
	m_ra3V.zero();
	m_ra3Q.zero();
	m_ra3Total = m_ra3Turn = m_ra3Dist = m_ra3Step = 0.0f;
	m_ra3Cruise = m_ra3Attack = m_ra3ApproachRoll = m_ra3LeaveRoll = 0.0f;
	m_ra3Target = INVALID_ID;
	m_ra3Handed = FALSE;
	setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
}

//-------------------------------------------------------------------------------------------------
RA3ParabolicCurveUpdate::~RA3ParabolicCurveUpdate()
{
}

//-------------------------------------------------------------------------------------------------
RA3ParabolicCurveUpdate *RA3ParabolicCurveUpdate::of(const Object *obj)
{
	static const NameKeyType key = NAMEKEY("RA3ParabolicCurveUpdate");
	return obj ? static_cast<RA3ParabolicCurveUpdate *>(obj->findUpdateModule(key)) : nullptr;
}

//-------------------------------------------------------------------------------------------------
/** Out of play while it waits to come in: hidden, not to be targeted or chosen, nor bumped into */
//-------------------------------------------------------------------------------------------------
void RA3ParabolicCurveUpdate::setOutOfPlay(Bool on)
{
	Object *obj = getObject();
	obj->setStatus(MAKE_OBJECT_STATUS_MASK3(OBJECT_STATUS_MASKED, OBJECT_STATUS_UNSELECTABLE, OBJECT_STATUS_NO_COLLISIONS), on);
	if (on)
		TheGameLogic->deselectObject(obj, PLAYERMASK_ALL, TRUE);
	if (Drawable *draw = obj->getDrawable())
		draw->setDrawableHidden(on);
}

//-------------------------------------------------------------------------------------------------
void RA3ParabolicCurveUpdate::launch(const Flight &f)
{
	Object *obj = getObject();
	m_flight = f;
	const Real len = sqrtf(f.dirX * f.dirX + f.dirY * f.dirY);
	m_flight.dirX = len > 0.001f ? f.dirX / len : 1.0f;
	m_flight.dirY = len > 0.001f ? f.dirY / len : 0.0f;
	m_flight.approach = f.approach ? f.approach : 1;
	m_speed = f.startDistance > 0 ? f.startDistance / (Real)m_flight.approach : (f.endDistance > 0 ? f.endDistance / (Real)m_flight.approach : 1.0f);
	if (m_speed < 0.1f)
		m_speed = 0.1f;
	m_groundZ = groundUnder(f.target);
	m_progress = 0;
	m_awayFrames = 0;
	m_phase = WAITING;
	m_startFrame = TheGameLogic->getFrame() + f.delay;
	// at the start of its curve, facing the way it flies; held (its AI does not fly it)
	Coord3D start;
	start.x = f.target.x - m_flight.dirX * f.startDistance;
	start.y = f.target.y - m_flight.dirY * f.startDistance;
	start.z = m_groundZ + f.cruiseHeight;
	obj->setPosition(&start);
	obj->setOrientation(DETMATH_atan2f(m_flight.dirY, m_flight.dirX));
	obj->setDisabled(DISABLED_HELD);
	setOutOfPlay(TRUE);
	setWakeFrame(obj, UPDATE_SLEEP_NONE);
}

//-------------------------------------------------------------------------------------------------
/** Its height above the target's ground now: down from the cruise to the attack height as it comes, up again after */
//-------------------------------------------------------------------------------------------------
Real RA3ParabolicCurveUpdate::heightAt(Real groundZ) const
{
	const Real drop = m_flight.cruiseHeight - m_flight.attackHeight;
	if (m_phase == APPROACHING)
	{
		Real p = m_flight.startDistance > 0 ? m_progress / m_flight.startDistance : 1.0f;
		p = p < 0 ? 0 : (p > 1 ? 1 : p);
		return groundZ + m_flight.attackHeight + drop * (1.0f - DETMATH_sinf(p * PI * 0.5f));
	}
	if (m_phase == LEAVING)
	{
		Real q = m_flight.endDistance > 0 ? m_progress / m_flight.endDistance : 1.0f;
		q = q < 0 ? 0 : (q > 1 ? 1 : q);
		return groundZ + m_flight.attackHeight + drop * (1.0f - DETMATH_cosf(q * PI * 0.5f));
	}
	return groundZ + m_flight.cruiseHeight;
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3ParabolicCurveUpdate::update()
{
	Object *obj = getObject();
	// OpenCNC (rules 4, E146 12-04, spec A) the original's curve (ra3Launch made it)
	if (m_ra3On)
		return ra3Update();
	if (m_phase == DONE || obj->isEffectivelyDead())
		return UPDATE_SLEEP_FOREVER;
	const UnsignedInt now = TheGameLogic->getFrame();
	if (m_phase == WAITING)
	{
		if (now < m_startFrame)
			return UPDATE_SLEEP(m_startFrame - now);
		setOutOfPlay(FALSE);
		m_phase = APPROACHING;
	}
	// the object it goes for, while it lives: the target goes with it
	Object *victim = m_flight.targetID != INVALID_ID ? TheGameLogic->findObjectByID(m_flight.targetID) : nullptr;
	if (victim && victim->isEffectivelyDead())
		victim = nullptr;
	Coord3D pos = *obj->getPosition();
	if (m_phase == APPROACHING)
	{
		if (victim)
		{
			const Coord3D &at = *victim->getPosition();
			m_flight.target.x = at.x + m_flight.offset.x * m_flight.dirX - m_flight.offset.y * m_flight.dirY;
			m_flight.target.y = at.y + m_flight.offset.x * m_flight.dirY + m_flight.offset.y * m_flight.dirX;
			m_groundZ = groundUnder(m_flight.target);
		}
		const Real dx = m_flight.target.x - pos.x, dy = m_flight.target.y - pos.y;
		const Real dist = sqrtf(dx * dx + dy * dy);
		if (victim && dist > 0.01f)
		{
			m_flight.dirX = dx / dist;
			m_flight.dirY = dy / dist;
		}
		if (dist <= m_speed)
		{
			// over the target: the way out
			pos.x = m_flight.target.x;
			pos.y = m_flight.target.y;
			m_phase = LEAVING;
			m_progress = 0;
		}
		else
		{
			pos.x += m_flight.dirX * m_speed;
			pos.y += m_flight.dirY * m_speed;
			m_progress = m_flight.startDistance - (dist - m_speed);
		}
	}
	else
	{
		pos.x += m_flight.dirX * m_speed;
		pos.y += m_flight.dirY * m_speed;
		if (m_phase == LEAVING)
		{
			m_progress += m_speed;
			if (m_progress >= m_flight.endDistance)
				m_phase = AWAY;
		}
		else
			++m_awayFrames;
	}
	pos.z = heightAt(m_groundZ);
	obj->setPosition(&pos);
	obj->setOrientation(DETMATH_atan2f(m_flight.dirY, m_flight.dirX));

	// its bombs, on the target, when it is in range and they are ready
	if (m_phase == APPROACHING || m_phase == LEAVING)
	{
		Weapon *w = obj->getWeaponInWeaponSlot(PRIMARY_WEAPON);
		if (w && w->getStatus() == READY_TO_FIRE)
		{
			if (victim)
			{
				if (w->isWithinAttackRange(obj, victim))
					w->fireWeapon(obj, victim);
			}
			else
			{
				Coord3D aim = m_flight.target;
				aim.z = m_groundZ;
				if (w->isWithinAttackRange(obj, &aim))
					w->fireWeapon(obj, &aim);
			}
		}
	}

	// away: off the map, it is gone
	if (m_phase == AWAY)
	{
		Region3D ext;
		TheTerrainLogic->getExtent(&ext);
		const Bool off = pos.x < ext.lo.x || pos.y < ext.lo.y || pos.x > ext.hi.x || pos.y > ext.hi.y;
		if (off || m_awayFrames > 60 * LOGICFRAMES_PER_SECOND)
		{
			m_phase = DONE;
			TheGameLogic->destroyObject(obj);
			return UPDATE_SLEEP_FOREVER;
		}
	}
	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E146 12-04, spec A: r46_result_A 2-(a); claude_docs/chronopkg_1204.md) the original's ParabolicCurveUpdate */
//-------------------------------------------------------------------------------------------------
Bool RA3ParabolicCurveUpdate::ra3CurveOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_PP_CURVE_OLD");
	return TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

namespace
{
/// (6F3F00) the water's top there, else the ground
Real ra3CurveSurfaceZ(const Coord3D &p)
{
	Real water = 0.0f, ground = 0.0f;
	if (TheTerrainLogic->isUnderwater(p.x, p.y, &water, &ground))
		return water;
	return TheTerrainLogic->getGroundHeight(p.x, p.y);
}

Real ra3Len3(Real x, Real y, Real z)
{
	return sqrtf(x * x + y * y + z * z);
}
} // namespace

/** 73D8E0 (E1, single precision): T the target (the followed object's place when it is there); n = (T - S) / |T - S| ((1, 1, 0) when
	they are one); P0 = T - StartDistance n, P1 = T + EndDistance n; an Offset turned by n's yaw added to P0, P1, T; the total |P1 - P0|,
	the turn |T - P0| / the total, the step |T - P0| / (15 x ApproachTime); then T's z the water's or the ground's; its step along P1 -
	P0; where it is P0, where it was P0 less a step; its first wake trunc(15 x InitialDelay) from now (till then where it was made: 746C60's
	(-200, -200, 0), not hidden; HELD: STAND-IN, so that our jet AI does not fly it, the original's has no orders) */
void RA3ParabolicCurveUpdate::ra3Launch(const RA3Curve &c)
{
	Object *obj = getObject();
	m_ra3On = TRUE;
	m_ra3Target = c.targetID;
	Coord3D t = c.target;
	if (m_ra3Target != INVALID_ID)
		if (const Object *victim = TheGameLogic->findObjectByID(m_ra3Target))
			t = *victim->getPosition();
	Real dx = t.x - c.source.x, dy = t.y - c.source.y, dz = t.z - c.source.z;
	if (dx == 0.0f && dy == 0.0f && dz == 0.0f)
	{
		dx = 1.0f;
		dy = 1.0f;
	}
	const Real inv = 1.0f / sqrtf(dx * dx + dy * dy + dz * dz);
	const Real nx = dx * inv, ny = dy * inv, nz = dz * inv;
	Coord3D p0, p1;
	p0.x = t.x - c.startDistance * nx;
	p0.y = t.y - c.startDistance * ny;
	p0.z = t.z - c.startDistance * nz;
	p1.x = t.x + c.endDistance * nx;
	p1.y = t.y + c.endDistance * ny;
	p1.z = t.z + c.endDistance * nz;
	const Real eps = 1.1920929e-07f;
	if (fabsf(c.offset.x) > eps || fabsf(c.offset.y) > eps || fabsf(c.offset.z) > eps)
	{
		const Real yaw = DETMATH_atan2f(ny, nx);
		const Real cy = DETMATH_cosf(yaw), sy = DETMATH_sinf(yaw);
		const Real ox = c.offset.x * cy - c.offset.y * sy, oy = c.offset.x * sy + c.offset.y * cy, oz = c.offset.z;
		p0.x += ox; p0.y += oy; p0.z += oz;
		p1.x += ox; p1.y += oy; p1.z += oz;
		t.x += ox; t.y += oy; t.z += oz;
	}
	m_ra3Total = ra3Len3(p1.x - p0.x, p1.y - p0.y, p1.z - p0.z);
	const Real toTarget = ra3Len3(t.x - p0.x, t.y - p0.y, t.z - p0.z);
	m_ra3Turn = m_ra3Total > 0.0f ? toTarget / m_ra3Total : 1.0f;
	m_ra3Step = toTarget / (15.0f * c.approachTime);
	t.z = ra3CurveSurfaceZ(t);
	m_ra3T = t;
	const Real len = m_ra3Total > 0.0f ? m_ra3Total : 1.0f;
	const Real invLen = 1.0f / len;
	m_ra3V.x = (p1.x - p0.x) * invLen * m_ra3Step;
	m_ra3V.y = (p1.y - p0.y) * invLen * m_ra3Step;
	m_ra3V.z = (p1.z - p0.z) * invLen * m_ra3Step;
	m_ra3P = p0;
	m_ra3Q.x = p0.x - m_ra3V.x;
	m_ra3Q.y = p0.y - m_ra3V.y;
	m_ra3Q.z = p0.z - m_ra3V.z;
	m_ra3Dist = 0.0f;
	m_ra3Cruise = c.cruiseHeight;
	m_ra3Attack = c.attackHeight;
	m_ra3ApproachRoll = c.approachRoll;
	m_ra3LeaveRoll = c.leaveRoll;
	m_ra3Handed = FALSE;
	m_phase = DONE;
	obj->setDisabled(DISABLED_HELD);
	const Int wait = (Int)(15.0f * c.initialDelay);
	setWakeFrame(obj, wait > 0 ? UPDATE_SLEEP((UnsignedInt)wait) : UPDATE_SLEEP_NONE);
}

/** 73DF00: given up: released by its monitor (OCLMONITOR_MONITOR_RELEASED), or its followed object gone or dead */
Bool RA3ParabolicCurveUpdate::ra3GiveUp() const
{
	if (RA3WeaponStatuses::isOn(getObject(), "OCLMONITOR_MONITOR_RELEASED"))
		return TRUE;
	if (m_ra3Target == INVALID_ID)
		return FALSE;
	const Object *victim = TheGameLogic->findObjectByID(m_ra3Target);
	return victim == nullptr || victim->isEffectivelyDead();
}

namespace
{
/** OpenCNC (rules 4, E247 12-13, the third cycle's group 2 no. 18 (one) PP_CURVE_HAND: R50-02 (r50_result_A 2), E3: the original's
	bomber drops +78 / +79 after it was made, one let go at +75 drops none; 7576E0 only hands the target, its weapon fires it, E1; ours
	(E246 D1 3, E3): +74, handed in reach by the plane less both bounding radii and fired in the same update) a game of rules 4 with
	GGC_RA3_PP_CURVE_HAND_OLD unset (under GGC_RA3_PP_CURVE_OLD unset: ra3CurveOn) */
/// (E259 12-14, round 51 corrects the note above, comment only: R51-04 = R51B-4, t51n E3: r47's "+78 / +79" was the frame 7AB730 first read
/// status 14, a frame after the shot (79BDE0): the bombs go out +78 (1038) / +77 (1046); the range's form settled: PP_CURVE_HAND_REACH below)
Bool ra3CurveHandOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_PP_CURVE_HAND_OLD");
	return Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

/// OpenCNC (rules 4, E247 12-13) GGC_RA3_PP_CURVE_HAND_LOG=1: [curvehand] its hand and the updates it may fire in (prints only)
Bool ra3CurveHandLog()
{
	static const Bool on = getenv("GGC_RA3_PP_CURVE_HAND_LOG") && getenv("GGC_RA3_PP_CURVE_HAND_LOG")[0] == '1';
	return on;
}

/** OpenCNC (rules 4, E259 12-14, the fourth cycle's no. 9 PP_CURVE_HAND_REACH under PP_CURVE_HAND: R51-04 = R51B-1 / -2 / -3 / -7, E2 + E3:
	7576E0 hands the target when 7471E0(its weapon, the bomber, &T, 0.0, 1) -> 725950's point branch passes (757752-757760, 725A64-725B2F):
	the distance in XY less the bomber's bounding radius (558CC0, +0x120; at least 0) within its reach less 5 (713770: the AttackRange less
	5 with the height term, BE6684 = 5.0: the AttackRange less 10; UseCenterForRangeCheck: centre to centre); t51n 1038 / 1046 handed at
	+76 (100.496 within 101.18, not at +75's 113.932); the weapon fires at its second slot update after the hand (1038 +78, 1046 +77 by
	the two modules' order in the frame; E274 12-18, R52-29, E3 + E2: both orders occur in retail depending on template module order, ours
	matches 1038 -- E259-D3 promoted final), both at 77.05 from T, the shot asking no range (R51-06)) a game of
	rules 4 with GGC_RA3_PP_CURVE_HAND_OLD and GGC_RA3_PP_CURVE_HAND_REACH_OLD unset. The Precision Strike (150: within 151.18) and the
	Desolator bomb (300: 301.18) the same way (R51B-7: 7576E0 has no argument by the OCL) */
Bool ra3CurveHandReachOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_PP_CURVE_HAND_REACH_OLD");
	return ra3CurveHandOn() && !(old != nullptr && old[0] == '1');
}

/// (E259, PP_CURVE_HAND_REACH) 725950's point branch for T from where the bomber is now (a copy of RA3FsmTable.cpp's pointInRange, F3-3b,
/// with its UseCenterForRangeCheck and its minimum range; the reach Weapon::getRA3Reach's, with the height term)
Bool ra3CurveInReach(const Weapon *w, const Object *obj, const Coord3D &at, Real *flat)
{
	const Coord3D *p = obj->getPosition();
	const Real dx = p->x - at.x, dy = p->y - at.y;
	Real distSqr;
	*flat = sqrtf(dx * dx + dy * dy);
	if (w->getTemplate()->isRA3UseCenterForRangeCheck())
		distSqr = dx * dx + dy * dy;
	else
	{
		const Real d = *flat - obj->getGeometryInfo().getBoundingCircleRadius();
		distSqr = d < 0.0f ? 0.0f : d * d;
	}
	const Real reach = w->getRA3Reach(obj, at.z - p->z) - 5.0f;
	const Real least = w->getTemplate()->getRA3MinimumAttackRange();
	if (least * least - 1.0f > distSqr)
		return FALSE;
	return reach * reach >= distSqr;
}
} // namespace

/** 7576E0: not handed yet, the target (T, or the followed object) within its weapon's reach: handed (once); given up: no more.
	STAND-IN: the original's weapon / AI then fires as at any target; ours fires here, when it is ready and the target in reach */
void RA3ParabolicCurveUpdate::ra3HandWeapon(Bool giveUp)
{
	Object *obj = getObject();
	Weapon *w = obj->getWeaponInWeaponSlot(PRIMARY_WEAPON);
	if (w == nullptr)
		return;
	if (giveUp)
	{
		m_ra3Handed = FALSE;
		return;
	}
	Object *victim = m_ra3Target != INVALID_ID ? TheGameLogic->findObjectByID(m_ra3Target) : nullptr;
	Coord3D aim = m_ra3T;
	if (!m_ra3Handed)
	{
		// OpenCNC (rules 4, E247 12-13, PP_CURVE_HAND) T (the followed object's place now, or the point) within its weapon's AttackRange
		// in XY, centre to centre (STAND-IN: the range's form E0, R51-04: the original's +78 / +79 so); handed, not fired in this update
		// (its weapon fires from the next: 7576E0 only hands it, E1)
		if (ra3CurveHandOn())
		{
			// OpenCNC (rules 4, E259 12-14, PP_CURVE_HAND_REACH: R51-04, E2 + E3) the original's reach (725950's point branch: XY less its
			// bounding radius within the AttackRange less 10): Natasha's bomber at +76 (100.50 <= 101.18), its shot at the second update
			// after (below); GGC_RA3_PP_CURVE_HAND_REACH_OLD=1: E247's (centre to centre within the AttackRange less 5, the shot at the next)
			if (ra3CurveHandReachOn())
			{
				Real flat = 0.0f;
				if (!ra3CurveInReach(w, obj, m_ra3T, &flat))
					return;
				m_ra3Handed = TRUE;
				m_ra3HandAge = 0;
				if (ra3CurveHandLog())
					fprintf(stderr, "[curvehand] frame %u bomber %u handed (725950): T %.2f %.2f in XY %.2f less %.2f, reach %.2f\n",
						TheGameLogic->getFrame(), (unsigned)obj->getID(), m_ra3T.x, m_ra3T.y, flat,
						obj->getGeometryInfo().getBoundingCircleRadius(), w->getRA3Reach(obj, m_ra3T.z - obj->getPosition()->z) - 5.0f);
				return;
			}
			const Real dx = m_ra3T.x - obj->getPosition()->x, dy = m_ra3T.y - obj->getPosition()->y;
			const Real range = w->getAttackRange(obj);
			if (dx * dx + dy * dy > range * range)
				return;
			m_ra3Handed = TRUE;
			if (ra3CurveHandLog())
				fprintf(stderr, "[curvehand] frame %u bomber %u handed: T %.2f %.2f in XY %.2f of %.2f\n", TheGameLogic->getFrame(),
					(unsigned)obj->getID(), m_ra3T.x, m_ra3T.y, sqrtf(dx * dx + dy * dy), range);
			return;
		}
		const Bool inReach = victim ? w->isWithinAttackRange(obj, victim) : w->isWithinAttackRange(obj, &aim);
		if (!inReach)
			return;
		m_ra3Handed = TRUE;
	}
	// OpenCNC (rules 4, E259 12-14, PP_CURVE_HAND_REACH: R51B-3, E3) handed: the shot at the second update after the hand, before it moves,
	// asking no range (R51-06; 1038's +78 at 77.05 from T); not ready then: from the next on as E247's (ready and in reach)
	if (m_ra3HandAge < 2 && ra3CurveHandReachOn())
	{
		if (++m_ra3HandAge < 2)
			return;
		if (w->getStatus() == READY_TO_FIRE)
		{
			if (ra3CurveHandLog())
				fprintf(stderr, "[curvehand] frame %u bomber %u fires (the second update after the hand)\n", TheGameLogic->getFrame(),
					(unsigned)obj->getID());
			if (victim)
				w->fireWeapon(obj, victim);
			else
				w->fireWeapon(obj, &aim);
			return;
		}
	}
	if (w->getStatus() != READY_TO_FIRE)
		return;
	if (ra3CurveHandLog() && ra3CurveHandOn())
		fprintf(stderr, "[curvehand] frame %u bomber %u ready, in reach %d\n", TheGameLogic->getFrame(), (unsigned)obj->getID(),
			(int)(victim ? w->isWithinAttackRange(obj, victim) : w->isWithinAttackRange(obj, &aim)));
	if (victim)
	{
		if (w->isWithinAttackRange(obj, victim))
			w->fireWeapon(obj, victim);
	}
	else if (w->isWithinAttackRange(obj, &aim))
		w->fireWeapon(obj, &aim);
}

/** 7B9F60 (E1 + E2), each frame from its first wake: given up before it came (its distance 0): at the end at once; its distance on by
	its step, at the end of the curve (distance / total >= 1) it dies FADED (79EA50(it, 6 UNRESISTABLE, 17 FADED, 0): the support bomber's
	death OCL makes its dying one); after its followed object while its id is found (its 3D place, the step towards it); on; its height
	(Cruise - Attack) x h + T's z + Attack, h = 1 - sin(s pi/2) before the turn (s its part of the way to it), 1 - sin(s pi/2 + pi/2)
	after (s its part of the rest); its roll (1 - s) ApproachRoll, s LeaveRoll; facing from where it was to where it is (yaw, pitch;
	STAND-IN for 999A80's axes), rolled */
UpdateSleepTime RA3ParabolicCurveUpdate::ra3Update()
{
	Object *obj = getObject();
	if (obj->isEffectivelyDead())
		return UPDATE_SLEEP_FOREVER;
	const Bool giveUp = ra3GiveUp();
	if (giveUp && m_ra3Dist == 0.0f)
		m_ra3Dist = m_ra3Total + 1.0f;
	m_ra3Dist += m_ra3Step;
	const Real part = m_ra3Total > 0.0f ? m_ra3Dist / m_ra3Total : 1.0f;
	if (part >= 1.0f)
	{
		m_ra3On = FALSE;
		obj->kill(DAMAGE_UNRESISTABLE, DEATH_FADED);
		return UPDATE_SLEEP_FOREVER;
	}
	if (m_ra3Target != INVALID_ID)
		if (const Object *victim = TheGameLogic->findObjectByID(m_ra3Target))
		{
			m_ra3T = *victim->getPosition();
			const Real dx = m_ra3T.x - m_ra3P.x, dy = m_ra3T.y - m_ra3P.y, dz = m_ra3T.z - m_ra3P.z;
			const Real len = ra3Len3(dx, dy, dz);
			if (len > 0.0f)
			{
				const Real inv = 1.0f / len;
				m_ra3V.x = dx * inv * m_ra3Step;
				m_ra3V.y = dy * inv * m_ra3Step;
				m_ra3V.z = dz * inv * m_ra3Step;
			}
		}
	m_ra3P.x += m_ra3V.x;
	m_ra3P.y += m_ra3V.y;
	m_ra3P.z += m_ra3V.z;
	const Real halfPi = 1.5707964f;
	Real s, h, roll;
	if (part < m_ra3Turn)
	{
		s = part / m_ra3Turn;
		h = 1.0f - DETMATH_sinf(s * halfPi);
		roll = m_ra3ApproachRoll != 0.0f ? (1.0f - s) * m_ra3ApproachRoll : 0.0f;
	}
	else
	{
		s = (part - m_ra3Turn) / (1.0f - m_ra3Turn);
		h = 1.0f - DETMATH_sinf(s * halfPi + halfPi);
		roll = m_ra3LeaveRoll != 0.0f ? s * m_ra3LeaveRoll : 0.0f;
	}
	ra3HandWeapon(giveUp);
	m_ra3P.z = (m_ra3Cruise - m_ra3Attack) * h + m_ra3T.z + m_ra3Attack;
	const Real fx = m_ra3P.x - m_ra3Q.x, fy = m_ra3P.y - m_ra3Q.y, fz = m_ra3P.z - m_ra3Q.z;
	const Real yaw = DETMATH_atan2f(fy, fx);
	const Real pitch = DETMATH_atan2f(fz, sqrtf(fx * fx + fy * fy));
	Matrix3D mtx(1);
	mtx.Set_Translation(Vector3(m_ra3P.x, m_ra3P.y, m_ra3P.z));
	mtx.Rotate_Z(DETMATH_sinf(yaw), DETMATH_cosf(yaw));
	mtx.Rotate_Y(DETMATH_sinf(-pitch), DETMATH_cosf(-pitch));
	if (roll != 0.0f)
		mtx.Rotate_X(DETMATH_sinf(roll), DETMATH_cosf(roll));
	obj->setTransformMatrix(&mtx);
	m_ra3Q = m_ra3P;
	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
void RA3ParabolicCurveUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version
	* 2: (rules 4, E146 12-04) the original's curve
	* 3: (rules 4 games only, E259 12-14, PP_CURVE_HAND_REACH) m_ra3HandAge; 2 elsewhere */
//-------------------------------------------------------------------------------------------------
void RA3ParabolicCurveUpdate::xfer( Xfer *xfer )
{
	const XferVersion currentVersion = (XferVersion)((xfer->getXferMode() == XFER_LOAD || Pathfinder::ra3Rules4Game()) ? 3 : 2);	// (rules 4, E146 12-04: 2; E259 12-14: 3)
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	xfer->xferCoord3D( &m_flight.target );
	xfer->xferObjectID( &m_flight.targetID );
	xfer->xferCoord3D( &m_flight.offset );
	xfer->xferReal( &m_flight.dirX );
	xfer->xferReal( &m_flight.dirY );
	xfer->xferUnsignedInt( &m_flight.delay );
	xfer->xferUnsignedInt( &m_flight.approach );
	xfer->xferReal( &m_flight.startDistance );
	xfer->xferReal( &m_flight.endDistance );
	xfer->xferReal( &m_flight.cruiseHeight );
	xfer->xferReal( &m_flight.attackHeight );
	xfer->xferInt( &m_phase );
	xfer->xferUnsignedInt( &m_startFrame );
	xfer->xferReal( &m_speed );
	xfer->xferReal( &m_progress );
	xfer->xferReal( &m_groundZ );
	xfer->xferUnsignedInt( &m_awayFrames );
	// (rules 4, E146 12-04, spec A) the original's curve
	if (version >= 2)
	{
		xfer->xferBool( &m_ra3On );
		xfer->xferCoord3D( &m_ra3T );
		xfer->xferCoord3D( &m_ra3P );
		xfer->xferCoord3D( &m_ra3V );
		xfer->xferCoord3D( &m_ra3Q );
		xfer->xferReal( &m_ra3Total );
		xfer->xferReal( &m_ra3Turn );
		xfer->xferReal( &m_ra3Dist );
		xfer->xferReal( &m_ra3Step );
		xfer->xferReal( &m_ra3Cruise );
		xfer->xferReal( &m_ra3Attack );
		xfer->xferReal( &m_ra3ApproachRoll );
		xfer->xferReal( &m_ra3LeaveRoll );
		xfer->xferObjectID( &m_ra3Target );
		xfer->xferBool( &m_ra3Handed );
	}
	// (rules 4, E259 12-14, PP_CURVE_HAND_REACH) its updates since the hand
	if (version >= 3)
		xfer->xferUnsignedByte( &m_ra3HandAge );
}

//-------------------------------------------------------------------------------------------------
void RA3ParabolicCurveUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}

// ================================================================================================
// RA3StrafeAreaUpdate
// ================================================================================================

//-------------------------------------------------------------------------------------------------
void RA3StrafeAreaUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "Weapon", INI::parseAsciiString, nullptr, offsetof(RA3StrafeAreaUpdateModuleData, m_weaponName) },
		{ "Radius", INI::parseReal, nullptr, offsetof(RA3StrafeAreaUpdateModuleData, m_radius) },
		{ "PreattackDistance", INI::parseReal, nullptr, offsetof(RA3StrafeAreaUpdateModuleData, m_preattackDistance) },
		{ "UseTargetChooser", INI::parseBool, nullptr, offsetof(RA3StrafeAreaUpdateModuleData, m_useTargetChooser) },
		{ "ChooserFilter", parseFilter, nullptr, offsetof(RA3StrafeAreaUpdateModuleData, m_chooserFilter) },
		{ "RandomPositionOnOverflow", INI::parseBool, nullptr, offsetof(RA3StrafeAreaUpdateModuleData, m_randomPositionOnOverflow) },
		{ "RA3FleeStraightAhead", INI::parseBool, nullptr, offsetof(RA3StrafeAreaUpdateModuleData, m_ra3FleeStraightAhead) },	// (rules 4, E133 12-01)
		// OpenCNC (rules 4, E212 12-08, 9-5 STRAFE_DIVE) MinRadius, DivingFloor, TargetJitterOffset (the importer's)
		{ "RA3MinRadius", INI::parseReal, nullptr, offsetof(RA3StrafeAreaUpdateModuleData, m_ra3MinRadius) },
		{ "RA3DivingFloor", INI::parseReal, nullptr, offsetof(RA3StrafeAreaUpdateModuleData, m_ra3DivingFloor) },
		{ "RA3JitterOffset", INI::parseReal, nullptr, offsetof(RA3StrafeAreaUpdateModuleData, m_ra3JitterOffset) },
		// OpenCNC (rules 4, E236 12-12, L5 9-5 STRAFE_NOIDLE) Options' CANNOT_IDLE (the importer's)
		{ "RA3CannotIdle", INI::parseBool, nullptr, offsetof(RA3StrafeAreaUpdateModuleData, m_ra3CannotIdle) },
		{ "RA3ShotsPerFrame", INI::parseInt, nullptr, offsetof(RA3StrafeAreaUpdateModuleData, m_ra3ShotsPerFrame) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3StrafeAreaUpdate::RA3StrafeAreaUpdate( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData ),
	m_phase(IDLE), m_dirX(1), m_dirY(0), m_height(0), m_speed(1), m_index(0), m_fleeFrames(0)
{
	m_center.zero();
	m_ra3Flee = FALSE;	// (rules 4, E133 12-01)
	m_ra3FleeAt.zero();
	m_aim.zero();
	m_ra3Start.zero();	// (rules 4, E212 12-08)
	m_ra3PullStart.zero();
	m_ra3Height = 0.0f;
	m_ra3Fired = FALSE;
	m_ra3FirePending = FALSE;	// (rules 4, E247 12-13)
	setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
}

//-------------------------------------------------------------------------------------------------
RA3StrafeAreaUpdate::~RA3StrafeAreaUpdate()
{
}

//-------------------------------------------------------------------------------------------------
RA3StrafeAreaUpdate *RA3StrafeAreaUpdate::of(const Object *obj)
{
	static const NameKeyType key = NAMEKEY("RA3StrafeAreaUpdate");
	return obj ? static_cast<RA3StrafeAreaUpdate *>(obj->findUpdateModule(key)) : nullptr;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E133 12-01, BTN-2's logic half: r44_result_A-cont 8.4) see RA3PlayerPowers.h: 85BC70 as read (E2): b
	strictly inside; d = b - a; |dx| >= 1e-4 and |dy| > 1e-4: r = dx / dy, q = dy / dx, dy > 0 the top (x = (hi.y - b.y) r + b.x
	within [lo.x, hi.x]), dx > 0 the right, dy < 0 the bottom, dx < 0 the left, none: FALSE; |dy| <= 1e-4: |dx| > 1e-4 -> (dx <= 0 ?
	lo.x : hi.x, a.y), else FALSE; |dx| < 1e-4: |dy| >= 1e-4 -> (a.x, dy <= 0 ? lo.y : hi.y), else FALSE */
//-------------------------------------------------------------------------------------------------
Bool RA3StrafeAreaUpdate::ra3ClipRayToPlayable(Coord3D *out, const Coord3D &a, const Coord3D &b)
{
	if (out == nullptr || TheTerrainLogic == nullptr)
		return FALSE;
	Region3D ext;
	TheTerrainLogic->getExtent(&ext);
	const Real lox = ext.lo.x, loy = ext.lo.y, hix = ext.hi.x, hiy = ext.hi.y;
	auto hit = [out](Real x, Real y) -> Bool
	{
		out->set(x, y, TheTerrainLogic->getGroundHeight(x, y));
		return TRUE;
	};
	if (!(b.x > lox && hix > b.x && b.y > loy && hiy > b.y))
		return FALSE;
	const Real dx = b.x - a.x, dy = b.y - a.y;
	if (fabsf(dx) >= 1e-4f)
	{
		if (fabsf(dy) > 1e-4f)
		{
			const Real r = dx / dy, q = dy / dx;
			if (dy > 0.0f)
			{
				const Real x = (hiy - b.y) * r + b.x;
				if (x >= lox && hix >= x)
					return hit(x, hiy);
			}
			if (dx > 0.0f)
			{
				const Real y = (hix - b.x) * q + b.y;
				if (y >= loy && hiy >= y)
					return hit(hix, y);
			}
			if (dy < 0.0f)
			{
				const Real x = (loy - b.y) * r + b.x;
				if (x >= lox && hix >= x)
					return hit(x, loy);
			}
			if (dx < 0.0f)
			{
				const Real y = (lox - b.x) * q + b.y;
				if (y >= loy && hiy >= y)
					return hit(lox, y);
			}
			return FALSE;
		}
		if (fabsf(dx) > 1e-4f)
			return hit(dx <= 0.0f ? lox : hix, a.y);
		return FALSE;
	}
	if (fabsf(dy) >= 1e-4f)
		return hit(a.x, dy <= 0.0f ? loy : hiy);
	return FALSE;
}

Bool RA3StrafeAreaUpdate::s_ra3PathLineMade = FALSE;	// (rules 4, E133 12-01)

//-------------------------------------------------------------------------------------------------
Bool RA3StrafeAreaUpdate::ra3DiveOn()
{
	// OpenCNC (rules 4, E212 12-08, the 12-07 order's 9-5: R48B-4 fsq48 4-6, E1)
	const char *v = GGC_LOGIC_ENV("GGC_RA3_STRAFE_DIVE_OLD");
	return TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

//-------------------------------------------------------------------------------------------------
Bool RA3StrafeAreaUpdate::ra3ChooserOn()
{
	// OpenCNC (rules 4, E212 12-08, the 12-07 order's 9-5: R48B-4 fsq48 3, E1)
	const char *v = GGC_LOGIC_ENV("GGC_RA3_STRAFE_CHOOSER_OLD");
	return TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

//-------------------------------------------------------------------------------------------------
Bool RA3StrafeAreaUpdate::ra3SquadOn()
{
	// OpenCNC (rules 4, E259 12-14, the fourth cycle's no. 9 STRAFE_SQUAD: R51-74 = R51TE-1..-3, E3)
	const char *v = GGC_LOGIC_ENV("GGC_RA3_STRAFE_SQUAD_OLD");
	return TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

//-------------------------------------------------------------------------------------------------
// OpenCNC (rules 4, E270 12-16, the fifth cycle's no. 6: R52-26 = R52B-2 / -3 / -4) see the header; each under STRAFE_SQUAD's new way
Bool RA3StrafeAreaUpdate::s_ra3SecondaryMade = FALSE;

Bool RA3StrafeAreaUpdate::ra3SquadWorldOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_STRAFE_INTER_WORLD_OLD");
	return ra3SquadOn() && !(v != nullptr && v[0] == '1');
}

Bool RA3StrafeAreaUpdate::ra3SquadClaimOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_STRAFE_CLAIM_OLD");
	return ra3SquadOn() && !(v != nullptr && v[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E247 12-13, the third cycle's group 2 no. 18 (one) STRAFE_FIRE_FRAME, under STRAFE_DIVE: t50e FS (r50_trace_result-cont
	9, E3): C the plane asks its chooser, C+1 it enters state 2, C+2 790D80 fires (via 79BDE0, before the plane's state update), 10 / 10,
	also when its state 2 was over at C+1 (1673, 1675); ours (E246 D1 6, E3): fired in state 2's first update (C+1), 10 / 10) a game of
	rules 4 with GGC_RA3_STRAFE_DIVE_OLD and GGC_RA3_STRAFE_FIRE_FRAME_OLD unset. (E251 12-14: R51-06 = R51B-12, E1 + E2: the shot of C+2 goes
	79BDE0 -> 790D80, neither asks the range: handed at C (the range asked there), fired at C+2 without one, the original's; E247-D7 closed;
	its shot asks no range by SHOT_NORANGE's rule, Weapon::ra3ShotNoRangeOn) */
//-------------------------------------------------------------------------------------------------
/// (E259 12-14, round 51 made its frame the original's, comment only: R51-74 = R51TE-5, r51_trace_e 1-6, E3 10 / 10 + E2 799D0B-799D31: C
/// asks the chooser; C+1 state 2, its gate (w64b) reads 0: 799E90 hands the shot to the weapon's own machine once (6E0280); C+2 that machine
/// pre-fires (7AD3E0) and fires (7AD5F0 -> 79BDE0 -> 790D80) in one frame, before the plane's 799CC0: our hand at C+1 and shot at the start
/// of C+2 are that frame and that order; r50 D-cont's "the first frame barred by the gate" void. STAND-IN still: the temporary weapon
/// fires it, not the module's own weapon (+0x24))
static Bool ra3StrafeFireFrameOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_STRAFE_FIRE_FRAME_OLD");
	return RA3StrafeAreaUpdate::ra3DiveOn() && !(old != nullptr && old[0] == '1');
}

/// OpenCNC (rules 4, Route 1 R1-1 STRAFE_DIVE_FLIGHT: 0x6F6830 / 0x6F68D0 / 0x744BA0 / 0x6FAF10 + 0x799CC0+127 ShotsToFirePerFrame, E1 + E2)
static Bool ra3StrafeDiveFlightOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_STRAFE_DIVE_FLIGHT_OLD");
	return TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && RA3StrafeAreaUpdate::ra3DiveOn() && !(old != nullptr && old[0] == '1');
}

namespace
{
/// OpenCNC (rules 4, E212 12-08, 9-5) GGC_RA3_STRAFE_LOG=1: [ra3strafe] (prints only; diag/e212/tools/chkstrafe.py)
Bool ra3StrafeLog()
{
	static const Bool on = getenv("GGC_RA3_STRAFE_LOG") && getenv("GGC_RA3_STRAFE_LOG")[0] == '1';
	return on;
}

/// OpenCNC (rules 4, E212 12-08, 9-5) 713770 / 6DC2A0's reach of a weapon's template against a point dz above the shooter: AttackRange
/// less 5; when the shooter is at least RangeBonusMinHeight above it, plus RangeBonus and RangeBonusPerFoot for each foot beyond; 0
/// beyond RestrictedHeightRange or below 0 (Weapon::getRA3Reach's, without the owner's weapon bonus: a temporary weapon, STAND-IN)
Real ra3TemplateReach(const WeaponTemplate *w, Real dz)
{
	const Real minHeight = w->getRA3RangeBonusMinHeight();
	Real reach = w->getUnmodifiedAttackRange() - 5.0f;
	if (-dz >= minHeight)
		reach += w->getRA3RangeBonus() + (-dz - minHeight) * w->getRA3RangeBonusPerFoot();
	const Real restricted = w->getRA3RestrictedHeightRange();
	if ((restricted > 0.0f && fabsf(dz) > restricted) || reach < 0.0f)
		reach = 0.0f;
	return reach;
}
} // namespace

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E236 12-12, the third cycle's L5 9-5 STRAFE_NOIDLE: R50-18 = R50D-36; 721AD0 = the AI's command 5 "stop" (its vt+140):
	* 721B15 finds the module by the name "StrafeAreaUpdate" (6DD950), 721B3A `mov ecx,[eax+34h]; shr ecx,3; not cl; test cl,1`: with
	* Options bit 3 CANNOT_IDLE it returns at once, no idle, no command bits cleared; the bit's only reader (a scan of the .text), E2) the
	* Final Squadron's planes (JapanFinalSquadronAircraft: CANNOT_IDLE, selectable) fly on when told to stop. A Red Alert 3 game of rules 4,
	* GGC_RA3_STRAFE_NOIDLE_OLD not 1. (E260 12-14, the 51st round's: R51-59 = R51E-95, every stop (command 5: 54B0A0's 57 callers, the
	* scripts' 590E11 and the dash's 7C8B60 among them, and 7AF220) goes through 787500 -> the AI's vt+140 = 721AD0, E2 + E1: our one gate at
	* AICMD_IDLE (AIUpdate.cpp) takes every source, made final) */
//-------------------------------------------------------------------------------------------------
Bool RA3StrafeAreaUpdate::ra3IgnoresIdle(const Object *obj)
{
	if (!TheGlobalData->m_ra3Only || !Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_STRAFE_NOIDLE_OLD");
	if (old != nullptr && old[0] == '1')
		return FALSE;
	const RA3StrafeAreaUpdate *u = of(obj);
	if (u == nullptr || !u->getRA3StrafeAreaUpdateModuleData()->m_ra3CannotIdle)
		return FALSE;
	if (ra3StrafeLog())
		fprintf(stderr, "[ra3strafe] frame %u plane %u stop not taken (CANNOT_IDLE)\n", TheGameLogic->getFrame(), (unsigned)obj->getID());
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3StrafeAreaUpdate::strafe(const Coord3D &center, const Coord3D &aim, Real dirX, Real dirY, Real height, Int index, const Coord3D *from)
{
	Object *obj = getObject();
	m_center = center;
	m_aim = aim;
	const Real len = sqrtf(dirX * dirX + dirY * dirY);
	m_dirX = len > 0.001f ? dirX / len : 1.0f;
	m_dirY = len > 0.001f ? dirY / len : 0.0f;
	m_height = height;
	m_index = index;
	m_fleeFrames = 0;
	// its locomotor's speed (a frame)
	m_speed = 0;
	if (AIUpdateInterface *ai = obj->getAI())
	{
		if (!ai->getCurLocomotor())
			ai->chooseLocomotorSet(LOCOMOTORSET_NORMAL);
		m_speed = ai->getCurLocomotorSpeed();
	}
	if (m_speed <= 0.01f)
		m_speed = 5.0f;
	if (ra3StrafeDiveFlightOn() && getRA3StrafeAreaUpdateModuleData()->m_ra3DivingFloor > 0.0001f && m_height <= 0.0f)
	{
		Locomotor *loco = obj->getAI() ? obj->getAI()->getCurLocomotor() : nullptr;
		if (loco != nullptr && loco->getPreferredHeight() > 0.0f)
			m_height = loco->getPreferredHeight();
	}
	m_ra3Height = m_height;
	// OpenCNC (rules 4, E133 12-01, BTN-2's logic half: r44_result_A-cont 8.6; 740DF0 / 6F69C0, E1; GGC_RA3_SWEEP_PATHLINE_OLD) made
	// at `from` and sent at its point with FLEE_STRAIGHT_AHEAD: its way out's end where the line from there through its point
	// leaves the playable area (the original's 85BC70(+72, a = the start, b = P2)); without the bit the original's terrain +0x3C
	// (E0): as before
	// (E133 12-01, SWP12) only for the two-place path line's (s_ra3PathLineMade: rules 4, the switch not 1); the AI's one place
	// made as before goes as before
	m_ra3Flee = FALSE;
	if (from != nullptr && s_ra3PathLineMade && getRA3StrafeAreaUpdateModuleData()->m_ra3FleeStraightAhead)
		m_ra3Flee = ra3ClipRayToPlayable(&m_ra3FleeAt, *from, aim);
	m_phase = APPROACHING;
	obj->setOrientation(DETMATH_atan2f(m_dirY, m_dirX));
	setWakeFrame(obj, UPDATE_SLEEP_NONE);
}

//-------------------------------------------------------------------------------------------------
/** Its attack: its weapon at a target within Radius of the place (the chooser's, spread over the squad), or a random
	* point there; the weapon may be the plane itself (its dive) */
//-------------------------------------------------------------------------------------------------
void RA3StrafeAreaUpdate::attack()
{
	// OpenCNC (rules 4, E222 12-12, the 10' leftovers 10'-b TW1: r44_result_A (b) / r47_result_A-cont 5-3 (c), E1) its weapon is a state
	// weapon (6FE970 makes StrafeAreaUpdate's): the temporary one fired for it here draws as before (WeaponStore::RA3StateWeaponScope)
	const WeaponStore::RA3StateWeaponScope ra3StateWeapon;
	const RA3StrafeAreaUpdateModuleData *d = getRA3StrafeAreaUpdateModuleData();
	Object *obj = getObject();
	const WeaponTemplate *w = TheWeaponStore && !d->m_weaponName.isEmpty() ? TheWeaponStore->findWeaponTemplate(d->m_weaponName) : nullptr;
	// OpenCNC (rules 4, E212 12-08, 9-5 STRAFE_DIVE: 799BD0 -> 799CC0, E1) the dive way: its target now, its weapon from its next update
	if (ra3DiveOn())
	{
		ra3Attack(w);
		return;
	}
	if (!w)
	{
		m_phase = FLEEING;
		return;
	}
	// OpenCNC (rules 4, E212 12-08, 9-5 STRAFE_CHOOSER with GGC_RA3_STRAFE_DIVE_OLD=1) the seed's choice, fired at once as the HEAD's
	if (ra3ChooserOn())
	{
		Object *chosen = nullptr;
		Coord3D to = m_aim;
		ra3SeedChoice(to, chosen);
		to.z = groundUnder(to);
		RA3BezierProjectileUpdate *selfFly = w->isRA3ProjectileSelf() ? RA3BezierProjectileUpdate::of(obj) : nullptr;
		if (selfFly)
		{
			if (selfFly->launch(w, chosen, to))
			{
				m_phase = ATTACKED;
				return;
			}
		}
		else
			TheWeaponStore->createAndFireTempWeapon(w, obj, &to);
		m_phase = FLEEING;
		return;
	}
	// the targets: what the chooser takes (else the enemies) within Radius, nearest to the place first
	std::vector<Object *> targets;
	SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(&m_center, d->m_radius, FROM_CENTER_2D, nullptr, ITER_SORTED_NEAR_TO_FAR);
	MemoryPoolObjectHolder hold(iter);
	for (Object *o = iter->first(); o; o = iter->next())
	{
		if (o == obj || o->isEffectivelyDead() || o->isKindOf(KINDOF_UNATTACKABLE) || o->testStatus(OBJECT_STATUS_MASKED))
			continue;
		const Bool takes = d->m_useTargetChooser && d->m_chooserFilter.isSet() ? d->m_chooserFilter.matches(o, obj)
		                                                                       : obj->getRelationship(o) == ENEMIES;
		if (takes)
			targets.push_back(o);
	}
	Object *victim = targets.empty() ? nullptr : targets[(size_t)(m_index < 0 ? 0 : m_index) % targets.size()];
	Coord3D at = m_aim;
	if (victim)
		at = *victim->getPosition();
	else if (d->m_randomPositionOnOverflow)
	{
		const Real a = GameLogicRandomValueReal(0.0f, 2.0f * PI);
		const Real r = GameLogicRandomValueReal(0.0f, d->m_radius);
		at = m_center;
		at.x += DETMATH_cosf(a) * r;
		at.y += DETMATH_sinf(a) * r;
	}
	at.z = groundUnder(at);
	// the plane itself (a kamikaze dive): its RA3BezierProjectileUpdate flies it there
	RA3BezierProjectileUpdate *self = w->isRA3ProjectileSelf() ? RA3BezierProjectileUpdate::of(obj) : nullptr;
	if (self)
	{
		if (self->launch(w, victim, at))
		{
			m_phase = ATTACKED;
			return;
		}
	}
	else
	{
		const Int shots = ra3StrafeDiveFlightOn() && d->m_ra3ShotsPerFrame > 1 ? d->m_ra3ShotsPerFrame : 1;
		for (Int s = 0; s < shots; ++s)
			TheWeaponStore->createAndFireTempWeapon(w, obj, &at);
	}
	m_phase = FLEEING;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E212 12-08, 9-5 STRAFE_DIVE: 799BD0, E1) its Preattack frame the dive way: state 2 begins (where: m_ra3Start),
	* its target chosen (the seed's, GGC_RA3_STRAFE_CHOOSER_OLD unset; else the HEAD's, only with a weapon as the HEAD's) into its point
	* m_aim; it fires from its next update (ra3StrafeFrame) */
//-------------------------------------------------------------------------------------------------
void RA3StrafeAreaUpdate::ra3Attack(const WeaponTemplate *w)
{
	Object *obj = getObject();
	m_ra3Start = *obj->getPosition();
	m_ra3Fired = FALSE;
	m_ra3FirePending = FALSE;	// (rules 4, E247 12-13)
	m_ra3Height = m_height;
	Object *victim = nullptr;
	if (ra3ChooserOn())
		ra3SeedChoice(m_aim, victim);
	else if (w)
		ra3HeadChoice(m_aim, victim);
	m_phase = RA3_STRAFING;
	if (ra3StrafeLog())
	{
		const RA3StrafeAreaUpdateModuleData *d = getRA3StrafeAreaUpdateModuleData();
		fprintf(stderr, "[ra3strafe] frame %u plane %u preattack at %.3f %.3f aim %.3f %.3f %.3f victim %u height %.3f pre %.3f radius %.3f"
				" min %.3f floor %.3f jitter %.3f\n", TheGameLogic->getFrame(), (unsigned)obj->getID(), m_ra3Start.x, m_ra3Start.y, m_aim.x,
				m_aim.y, m_aim.z, victim ? (unsigned)victim->getID() : 0u, m_height, d->m_preattackDistance, d->m_radius, d->m_ra3MinRadius,
				d->m_ra3DivingFloor, d->m_ra3JitterOffset);
	}
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E212 12-08, 9-5 STRAFE_CHOOSER: R48B-4 3; 799BD0 / 78A630, E1) its target at its Preattack frame: with
	* UseTargetChooser (Options bit 1) the first object within 1.0 of the place (+120: m_center; CIRCLE: its bounding circle in XY), not
	* itself, that has a chooser (RA3StrafeChooser) that gives one: that one's place now (`victim` it) or a point; none gives: `at`
	* unchanged. Without the option: `at` unchanged. STAND-IN: the query's order (the partition's) */
// (E249 12-13, the third cycle's group 2 no. 20 L9: t50e fs = r50_trace_result-cont R50T-23, E3: 3 vehicles and 2 infantry: a table of
// 3 (no infantry), given 1 / 2 / 3 / 1 / 2 in the order the planes come; one vehicle: the first two at it (its place then), the last
// three random points within 50) the chooser's way (R48B-4, E1) E3 (the comment only); the query's order above still a STAND-IN
//-------------------------------------------------------------------------------------------------
void RA3StrafeAreaUpdate::ra3SeedChoice(Coord3D &at, Object *&victim)
{
	const RA3StrafeAreaUpdateModuleData *d = getRA3StrafeAreaUpdateModuleData();
	Object *obj = getObject();
	victim = nullptr;
	if (!d->m_useTargetChooser)
		return;
	SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(&m_center, 1.0f + 100.0f, FROM_BOUNDINGSPHERE_2D, nullptr, ITER_FASTEST);
	MemoryPoolObjectHolder hold(iter);
	for (Object *o = iter->first(); o; o = iter->next())
	{
		if (o == obj)
			continue;
		const Real dx = o->getPosition()->x - m_center.x, dy = o->getPosition()->y - m_center.y;
		const Real reach = 1.0f + o->getGeometryInfo().getBoundingCircleRadius();
		if (dx * dx + dy * dy > reach * reach)
			continue;
		RA3StrafeChooser *c = RA3StrafeChooser::of(o);
		if (c != nullptr && c->pick(obj, at, victim))
		{
			if (ra3StrafeLog())
				fprintf(stderr, "[ra3strafe] frame %u plane %u chooser %u gives %u at %.2f %.2f %.2f\n", TheGameLogic->getFrame(),
						(unsigned)obj->getID(), (unsigned)o->getID(), victim ? (unsigned)victim->getID() : 0u, at.x, at.y, at.z);
			return;
		}
	}
	if (ra3StrafeLog())
		fprintf(stderr, "[ra3strafe] frame %u plane %u chooser none\n", TheGameLogic->getFrame(), (unsigned)obj->getID());
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E212 12-08, 9-5) the HEAD's choice (attack()'s, the same draws), for the dive way with
	* GGC_RA3_STRAFE_CHOOSER_OLD=1 */
//-------------------------------------------------------------------------------------------------
void RA3StrafeAreaUpdate::ra3HeadChoice(Coord3D &at, Object *&victim)
{
	const RA3StrafeAreaUpdateModuleData *d = getRA3StrafeAreaUpdateModuleData();
	Object *obj = getObject();
	std::vector<Object *> targets;
	SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(&m_center, d->m_radius, FROM_CENTER_2D, nullptr, ITER_SORTED_NEAR_TO_FAR);
	MemoryPoolObjectHolder hold(iter);
	for (Object *o = iter->first(); o; o = iter->next())
	{
		if (o == obj || o->isEffectivelyDead() || o->isKindOf(KINDOF_UNATTACKABLE) || o->testStatus(OBJECT_STATUS_MASKED))
			continue;
		const Bool takes = d->m_useTargetChooser && d->m_chooserFilter.isSet() ? d->m_chooserFilter.matches(o, obj)
																			   : obj->getRelationship(o) == ENEMIES;
		if (takes)
			targets.push_back(o);
	}
	victim = targets.empty() ? nullptr : targets[(size_t)(m_index < 0 ? 0 : m_index) % targets.size()];
	if (victim)
		at = *victim->getPosition();
	else if (d->m_randomPositionOnOverflow)
	{
		const Real a = GameLogicRandomValueReal(0.0f, 2.0f * PI);
		const Real r = GameLogicRandomValueReal(0.0f, d->m_radius);
		at = m_center;
		at.x += DETMATH_cosf(a) * r;
		at.y += DETMATH_sinf(a) * r;
	}
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E212 12-08, 9-5 STRAFE_DIVE: R48B-4 4; 799CC0, E1) state 2, a frame:
	*  - DivingFloor above 0.0001 (6F6830): the preferred height cos(d pi / (Preattack - Radius)) h + h + Floor, h = (its height -
	*    Floor) / 2, d its way in XY from where state 2 began. STAND-IN: logged, not flown (our plane keeps m_height; the original's
	*    locomotor going to its preferred height: E0); its height ours (m_height for the locomotor's +84 and its template's +72);
	*  - its weapon (STAND-IN: one shot, a temporary weapon: the data's planes have one, the kamikaze's clip of 1; ShotsToFirePerFrame
	*    not read) when its distance to its point is within (MinimumAttackRange - 5)^2 - 1 (0 when AIRBORNE_TARGET) .. (713770's reach
	*    - 5)^2 (in XY with UseCenterForRangeCheck, else in 3D: 558CC0, STAND-IN the positions'): at its point (not at a victim),
	*    TargetJitterOffset J above 0.0001 adding Random(0, J) - J / 2 to x, then to y (6F6780: two draws), z the water's or the
	*    ground's there; the plane itself (ProjectileSelf) is launched there (state ATTACKED);
	*  - its end: Radius beyond its distance to its point in XY, or (with its way out's end m_ra3FleeAt, the original's +72) nearer that
	*    than its point and past its point (its facing . (it - point) >= 0); STAND-IN: without that end only the first -> state 3 */
//-------------------------------------------------------------------------------------------------
void RA3StrafeAreaUpdate::ra3StrafeFrame(const Coord3D &pos)
{
	// OpenCNC (rules 4, E222 12-12, the 10' leftovers 10'-b TW1: r44_result_A (b) / r47_result_A-cont 5-3 (c), E1) its weapon is a state
	// weapon (6FE970 makes StrafeAreaUpdate's): the temporary one fired for it here draws as before (WeaponStore::RA3StateWeaponScope)
	const WeaponStore::RA3StateWeaponScope ra3StateWeapon;
	const RA3StrafeAreaUpdateModuleData *d = getRA3StrafeAreaUpdateModuleData();
	Object *obj = getObject();
	const WeaponTemplate *w = TheWeaponStore && !d->m_weaponName.isEmpty() ? TheWeaponStore->findWeaponTemplate(d->m_weaponName) : nullptr;
	const Real dx = m_aim.x - pos.x, dy = m_aim.y - pos.y;
	const Real dist = sqrtf(dx * dx + dy * dy);
	if (d->m_ra3DivingFloor > 0.0001f)
	{
		const Real sx = pos.x - m_ra3Start.x, sy = pos.y - m_ra3Start.y;
		const Real h = (m_height - d->m_ra3DivingFloor) * 0.5f;
		m_ra3Height = DETMATH_cosf(sqrtf(sx * sx + sy * sy) * 3.1415927f / (d->m_preattackDistance - d->m_radius)) * h + h + d->m_ra3DivingFloor;
		if (ra3StrafeLog())
			fprintf(stderr, "[ra3strafe] frame %u plane %u dive %.3f at %.3f %.3f\n", TheGameLogic->getFrame(), (unsigned)obj->getID(), m_ra3Height,
					pos.x, pos.y);
	}
	if (w && !m_ra3Fired)
	{
		const Real dz = m_aim.z - pos.z;
		const Real reach = ra3TemplateReach(w, dz) - 5.0f;
		Real lo = w->getMinimumAttackRange() - 5.0f;
		if (lo < 0.0f)
			lo = 0.0f;
		lo = obj->testStatus(OBJECT_STATUS_AIRBORNE_TARGET) ? 0.0f : lo * lo;
		const Real d2 = w->isRA3UseCenterForRangeCheck() ? dx * dx + dy * dy : dx * dx + dy * dy + dz * dz;
		if (lo - 1.0f <= d2 && reach * reach >= d2)
		{
			// OpenCNC (rules 4, E247 12-13, STRAFE_FIRE_FRAME: t50e FS, E3) handed now, fired at the start of its next update (update:
			// m_ra3FirePending); GGC_RA3_STRAFE_FIRE_FRAME_OLD=1: fired now (E212's)
			if (ra3StrafeFireFrameOn())
			{
				m_ra3Fired = TRUE;
				m_ra3FirePending = TRUE;
				if (ra3StrafeLog())
					fprintf(stderr, "[ra3strafe] frame %u plane %u hands %s at %.2f %.2f (fired from its next update)\n", TheGameLogic->getFrame(),
						(unsigned)obj->getID(), w->getName().str(), m_aim.x, m_aim.y);
			}
			else
			{
				// (E251 12-14, SHOT_NORANGE) GGC_RA3_STRAFE_FIRE_FRAME_OLD=1: this shot tests the range as the HEAD's (Weapon::RA3KeepRangeScope)
				const Weapon::RA3KeepRangeScope ra3KeepRange(TRUE);
				if (ra3StrafeShot(w))
					return;
			}
		}
	}
	Bool leave = d->m_radius > dist;
	if (!leave && m_ra3Flee)
	{
		const Real fx = pos.x - m_ra3FleeAt.x, fy = pos.y - m_ra3FleeAt.y;
		leave = dist * dist > fx * fx + fy * fy && m_dirX * (pos.x - m_aim.x) + m_dirY * (pos.y - m_aim.y) >= 0.0f;
	}
	if (leave)
	{
		m_ra3PullStart = pos;
		m_phase = RA3_PULLING_UP;
		if (ra3StrafeLog())
			fprintf(stderr, "[ra3strafe] frame %u plane %u state 3 at %.2f %.2f dist %.3f\n", TheGameLogic->getFrame(), (unsigned)obj->getID(),
					pos.x, pos.y, dist);
	}
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E247 12-13, STRAFE_FIRE_FRAME) E212's shot out of ra3StrafeFrame (its lines as they were, a return there TRUE here):
	at its point m_aim, TargetJitterOffset J above 0.0001 adding Random(0, J) - J / 2 to x, then to y (6F6780: two draws), z the water's
	or the ground's there; the plane itself (ProjectileSelf) launched there: TRUE (state ATTACKED); else a temporary weapon. The caller
	holds WeaponStore::RA3StateWeaponScope */
//-------------------------------------------------------------------------------------------------
Bool RA3StrafeAreaUpdate::ra3StrafeShot(const WeaponTemplate *w)
{
	const RA3StrafeAreaUpdateModuleData *d = getRA3StrafeAreaUpdateModuleData();
	Object *obj = getObject();
	Coord3D at = m_aim;
	Real jx = 0.0f, jy = 0.0f;
	if (d->m_ra3JitterOffset > 0.0001f)
	{
		const Real j = d->m_ra3JitterOffset;
		jx = GameLogicRandomValueReal(0.0f, j) - j * 0.5f;
		jy = GameLogicRandomValueReal(0.0f, j) - j * 0.5f;
		at.x += jx;
		at.y += jy;
	}
	Real water = 0.0f;
	at.z = TheTerrainLogic->isUnderwater(at.x, at.y, &water) ? water : groundUnder(at);
	m_ra3Fired = TRUE;
	if (ra3StrafeLog())
		fprintf(stderr, "[ra3strafe] frame %u plane %u fires %s at %.2f %.2f %.2f jitter %.3f %.3f\n", TheGameLogic->getFrame(),
				(unsigned)obj->getID(), w->getName().str(), at.x, at.y, at.z, jx, jy);
	RA3BezierProjectileUpdate *selfFly = w->isRA3ProjectileSelf() ? RA3BezierProjectileUpdate::of(obj) : nullptr;
	if (selfFly)
	{
		if (selfFly->launch(w, nullptr, at))
		{
			m_phase = ATTACKED;
			return TRUE;
		}
	}
	else
	{
		const Int shots = ra3StrafeDiveFlightOn() && d->m_ra3ShotsPerFrame > 1 ? d->m_ra3ShotsPerFrame : 1;
		for (Int s = 0; s < shots; ++s)
			TheWeaponStore->createAndFireTempWeapon(w, obj, &at);
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E212 12-08, 9-5 STRAFE_DIVE: R48B-4 5; 710E30 / 6F68D0, E1) state 3, a frame: H its height (ours m_height), F its
	* DivingFloor (none: H), d its way in XY from where state 3 began, L = Radius - MinRadius: F + (H - F) / 2 + cos((d / L + 1) pi)
	* (H - F) / 2; within 1 of H, or d beyond L: state 4; else that is its preferred height (logged only, STAND-IN as state 2's). Also
	* state 4 when it is more than PreattackDistance from its point (3D), within Radius of its way out's end (m_ra3FleeAt; STAND-IN:
	* without one not asked) or its locomotor's speed 0.1 or less (ours: never). State 4 (710F00) restores its height at its next
	* update (RA3_PULLED), then it flies on as before (FLEEING) */
//-------------------------------------------------------------------------------------------------
void RA3StrafeAreaUpdate::ra3PullFrame(const Coord3D &pos)
{
	const RA3StrafeAreaUpdateModuleData *d = getRA3StrafeAreaUpdateModuleData();
	Object *obj = getObject();
	const Real top = m_height;
	const Real low = d->m_ra3DivingFloor > 0.0001f ? d->m_ra3DivingFloor : top;
	const Real sx = pos.x - m_ra3PullStart.x, sy = pos.y - m_ra3PullStart.y;
	const Real way = sqrtf(sx * sx + sy * sy);
	const Real span = d->m_radius - d->m_ra3MinRadius;
	Bool done = span <= 0.0f;
	if (!done)
	{
		const Real h = low + (top - low) * 0.5f + DETMATH_cosf((way / span + 1.0f) * 3.1415927f) * ((top - low) * 0.5f);
		done = fabsf(top - h) < 1.0f || way > span;
		if (!done)
			m_ra3Height = h;
	}
	const Real ax = pos.x - m_aim.x, ay = pos.y - m_aim.y, az = pos.z - m_aim.z;
	if (ax * ax + ay * ay + az * az > d->m_preattackDistance * d->m_preattackDistance)
		done = TRUE;
	if (m_ra3Flee)
	{
		const Real fx = m_ra3FleeAt.x - pos.x, fy = m_ra3FleeAt.y - pos.y;
		if (d->m_radius > sqrtf(fx * fx + fy * fy))
			done = TRUE;
	}
	if (ra3StrafeLog())
		fprintf(stderr, "[ra3strafe] frame %u plane %u pull %.3f way %.3f%s\n", TheGameLogic->getFrame(), (unsigned)obj->getID(), m_ra3Height,
				way, done ? " state 4" : "");
	if (done)
		m_phase = RA3_PULLED;
}
//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3StrafeAreaUpdate::update()
{
	const RA3StrafeAreaUpdateModuleData *d = getRA3StrafeAreaUpdateModuleData();
	Object *obj = getObject();
	if (m_phase == IDLE || m_phase == ATTACKED || m_phase == DONE || obj->isEffectivelyDead())
		return UPDATE_SLEEP_FOREVER;
	Coord3D pos = *obj->getPosition();
	const Int ra3PhaseNow = m_phase;	// OpenCNC (rules 4, E212 12-08, 9-5 STRAFE_DIVE) state 2 from the update after the Preattack frame
	// OpenCNC (rules 4, E259 12-14, STRAFE_SQUAD: R51TE-3, E3) a squad's plane (ra3SquadStart): this update's step min(n / 8, 1) of its
	// speed, n its steps with this one (13.333: 1.667, 3.333 ... from the eighth 13.333); else (and =1) its speed, as before
	Real speed = m_speed;
	if (m_ra3Steps < 8)
	{
		++m_ra3Steps;
		speed = m_speed * (Real)m_ra3Steps / 8.0f;
		if (ra3StrafeLog())
			fprintf(stderr, "[ra3strafe] frame %u plane %u squad step %d: %.3f at %.2f %.2f\n", TheGameLogic->getFrame(), (unsigned)obj->getID(),
				m_ra3Steps, speed, pos.x, pos.y);
	}
	// OpenCNC (rules 4, E247 12-13, STRAFE_FIRE_FRAME: t50e FS, E3: 790D80 at C+2 before the plane's state update, also with its state 2
	// over) the shot handed in its last update
	if (m_ra3FirePending)
	{
		m_ra3FirePending = FALSE;
		const WeaponStore::RA3StateWeaponScope ra3StateWeapon;
		const WeaponTemplate *w = TheWeaponStore && !d->m_weaponName.isEmpty() ? TheWeaponStore->findWeaponTemplate(d->m_weaponName) : nullptr;
		if (w && ra3StrafeShot(w))
			return UPDATE_SLEEP_FOREVER;
	}
	if (m_phase == APPROACHING)
	{
		const Real dx = m_aim.x - pos.x, dy = m_aim.y - pos.y;
		const Real dist = sqrtf(dx * dx + dy * dy);
		if (dist <= d->m_preattackDistance || dist <= speed)
		{
			attack();
			if (m_phase == ATTACKED)
				return UPDATE_SLEEP_FOREVER;
		}
	}
	// OpenCNC (rules 4, E212 12-08, 9-5 STRAFE_DIVE) the original's states 2, 3 and 4 (entered only the dive way)
	if (ra3PhaseNow == RA3_STRAFING)
	{
		ra3StrafeFrame(pos);
		if (m_phase == ATTACKED)
			return UPDATE_SLEEP_FOREVER;
	}
	else if (ra3PhaseNow == RA3_PULLING_UP)
		ra3PullFrame(pos);
	else if (ra3PhaseNow == RA3_PULLED)
	{
		m_ra3Height = m_height;
		m_phase = FLEEING;
		if (ra3StrafeLog())
			fprintf(stderr, "[ra3strafe] frame %u plane %u state 4 height %.3f\n", TheGameLogic->getFrame(), (unsigned)obj->getID(), m_ra3Height);
	}
	// OpenCNC (rules 4, E133 12-01, BTN-2's logic half) on its way out with its end (strafe's m_ra3Flee): there this frame (its
	// step reaches it) -> put there and taken away (STAND-IN: the original's after it reaches its flee point E0)
	if (m_phase == FLEEING && m_ra3Flee)
	{
		const Real ahead = (m_ra3FleeAt.x - pos.x) * m_dirX + (m_ra3FleeAt.y - pos.y) * m_dirY;
		if (ahead <= speed)
		{
			pos.x = m_ra3FleeAt.x;
			pos.y = m_ra3FleeAt.y;
			pos.z = groundUnder(pos) + m_height;
			obj->setPosition(&pos);
			m_phase = DONE;
			TheGameLogic->destroyObject(obj);
			return UPDATE_SLEEP_FOREVER;
		}
	}
	// straight on (at its point, then past it)
	pos.x += m_dirX * speed;
	pos.y += m_dirY * speed;
	if (ra3StrafeDiveFlightOn() && d->m_ra3DivingFloor > 0.0001f)
	{
		// OpenCNC (rules 4, Route 1 R1-1 STRAFE_DIVE_FLIGHT: 0x6F6830 / 0x6F68D0 -> 0x744BA0 -> 0x6FAF10, E1 + E2):
		// base is surface-relative (ground or water surface above it, 0x6FAE90); goal damped by PreferredHeightDamping,
		// then stepped via 0x6FAF10 (AlliedSatelliteSweepShroudRevealer DivingFloor=50, PreferredHeight=200, Damping=0.1).
		Real base = groundUnder(pos);
		Real water = 0.0f;
		if (TheTerrainLogic->isUnderwater(pos.x, pos.y, &water) && water > base)
			base = water;
		const Real desiredH = (m_phase == RA3_STRAFING || m_phase == RA3_PULLING_UP) ? m_ra3Height : m_height;
		Locomotor *loco = obj->getAI() ? obj->getAI()->getCurLocomotor() : nullptr;
		const Real damping = (loco != nullptr && obj->testStatus(OBJECT_STATUS_AIRBORNE_TARGET) &&
			loco->getLocomotorTemplate() != nullptr && loco->getLocomotorTemplate()->getRA3LookAheadMult() != 0.0f)
			? loco->getPreferredHeightDamping() : 1.0f;
		const Real goal = pos.z + (base + desiredH - pos.z) * damping;
		const Real step = loco ? ra3Step6FAF10(goal - pos.z, loco->getRA3TakeOffAndLandingSpeed(),
			loco->getRA3TakeOffAndLandingSlowDownDelta(), loco->getRA3TakeOffAndLandingSlowDownTime(),
			loco->getRA3TakeOffAndLandingEasing()) : (goal - pos.z);
		pos.z += step;
		if (PhysicsBehavior *physics = obj->getPhysics())
		{
			physics->scrubVelocity2D(0.0f);
			physics->scrubVelocityZ(0.0f);
		}
	}
	else
	{
		pos.z = groundUnder(pos) + m_height;
	}
	obj->setPosition(&pos);
	obj->setOrientation(DETMATH_atan2f(m_dirY, m_dirX));
	// OpenCNC (rules 4, E212 12-08, 9-5 STRAFE_DIVE) off the map in states 2 / 3: taken away as when it flees (STAND-IN: the original's
	// goes on by its AI's move to its way out's end)
	if (m_phase >= RA3_STRAFING)
	{
		Region3D ext;
		TheTerrainLogic->getExtent(&ext);
		if (pos.x < ext.lo.x || pos.y < ext.lo.y || pos.x > ext.hi.x || pos.y > ext.hi.y)
		{
			m_phase = DONE;
			TheGameLogic->destroyObject(obj);
			return UPDATE_SLEEP_FOREVER;
		}
	}
	if (m_phase == FLEEING)
	{
		Region3D ext;
		TheTerrainLogic->getExtent(&ext);
		const Bool off = pos.x < ext.lo.x || pos.y < ext.lo.y || pos.x > ext.hi.x || pos.y > ext.hi.y;
		if (off || ++m_fleeFrames > 60 * LOGICFRAMES_PER_SECOND)
		{
			m_phase = DONE;
			TheGameLogic->destroyObject(obj);
			return UPDATE_SLEEP_FOREVER;
		}
	}
	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
void RA3StrafeAreaUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version
	* 2: (rules 4, E133 12-01) m_ra3Flee, m_ra3FleeAt
	* 3: (rules 4, E212 12-08, 9-5 STRAFE_DIVE) m_ra3Start, m_ra3PullStart, m_ra3Height, m_ra3Fired */
// (4: rules 4 games only, E247 12-13, STRAFE_FIRE_FRAME: m_ra3FirePending; 3 elsewhere, as RA3SecondaryDamageTracker's)
// (5: rules 4 games only, E259 12-14, STRAFE_SQUAD: m_ra3Steps; 3 elsewhere)
//-------------------------------------------------------------------------------------------------
void RA3StrafeAreaUpdate::xfer( Xfer *xfer )
{
	const XferVersion currentVersion = (XferVersion)((xfer->getXferMode() == XFER_LOAD || Pathfinder::ra3Rules4Game()) ? 5 : 3);	// (E247 12-13; E259 12-14: 5)
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	xfer->xferInt( &m_phase );
	xfer->xferCoord3D( &m_center );
	xfer->xferCoord3D( &m_aim );
	xfer->xferReal( &m_dirX );
	xfer->xferReal( &m_dirY );
	xfer->xferReal( &m_height );
	xfer->xferReal( &m_speed );
	xfer->xferInt( &m_index );
	xfer->xferUnsignedInt( &m_fleeFrames );
	if( version >= 2 )
	{
		xfer->xferBool( &m_ra3Flee );
		xfer->xferCoord3D( &m_ra3FleeAt );
	}
	if( version >= 3 )
	{
		xfer->xferCoord3D( &m_ra3Start );
		xfer->xferCoord3D( &m_ra3PullStart );
		xfer->xferReal( &m_ra3Height );
		xfer->xferBool( &m_ra3Fired );
	}
	if( version >= 4 )
		xfer->xferBool( &m_ra3FirePending );	// (rules 4, E247 12-13)
	if( version >= 5 )
		xfer->xferInt( &m_ra3Steps );	// (rules 4, E259 12-14, STRAFE_SQUAD)
}

//-------------------------------------------------------------------------------------------------
void RA3StrafeAreaUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}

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
	* on the map (BEC210: +1137 bit 3, STAND-IN Generals' OFF_MAP), that the filter takes from the seed's player; each {id, 0}, in the
	* query's order (Query_arg0 = (out, place, radius, distance kind, filters, sort), (E236 12-12, R49B-32 / R50D-42, E2) 764350: the
	* distance kind 3 (3D, to the bounding spheres' surfaces), the sort 0: unsorted; STAND-IN ours the partition's) */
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

// ================================================================================================
// RA3LineSegmentDamageUpdate (R6.10 (2))
// ================================================================================================

namespace
{
void parseDamageTypeName(INI *ini, void *, void *store, const void *)
{
	const Int bit = DamageTypeFlags::getSingleBitFromName(ini->getNextToken());
	if (bit >= 0)
		*static_cast<DamageType *>(store) = (DamageType)bit;
}

/// the distance (2D) from p to the segment a-b
Real distanceToSegment(const Coord3D &p, const Coord3D &a, const Coord3D &b)
{
	const Real abx = b.x - a.x, aby = b.y - a.y;
	const Real len2 = abx * abx + aby * aby;
	Real t = len2 > 0 ? ((p.x - a.x) * abx + (p.y - a.y) * aby) / len2 : 0.0f;
	t = t < 0 ? 0 : t > 1 ? 1 : t;
	const Real dx = a.x + abx * t - p.x, dy = a.y + aby * t - p.y;
	return sqrtf(dx * dx + dy * dy);
}
} // namespace

//-------------------------------------------------------------------------------------------------
void RA3LineSegmentDamageUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "NodeLifetime", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3LineSegmentDamageUpdateModuleData, m_nodeLifetime) },
		{ "DamageInterval", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3LineSegmentDamageUpdateModuleData, m_damageInterval) },
		{ "Distance", INI::parseReal, nullptr, offsetof(RA3LineSegmentDamageUpdateModuleData, m_distance) },
		{ "Damage", INI::parseReal, nullptr, offsetof(RA3LineSegmentDamageUpdateModuleData, m_damage) },
		{ "DamageType", parseDamageTypeName, nullptr, offsetof(RA3LineSegmentDamageUpdateModuleData, m_damageType) },
		{ "DeathType", INI::parseIndexList, TheDeathNames, offsetof(RA3LineSegmentDamageUpdateModuleData, m_deathType) },
		{ "Tolerance", INI::parseReal, nullptr, offsetof(RA3LineSegmentDamageUpdateModuleData, m_tolerance) },
		{ "MaxHeight", INI::parseReal, nullptr, offsetof(RA3LineSegmentDamageUpdateModuleData, m_maxHeight) },
		{ "ForbiddenDamageStatus", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3LineSegmentDamageUpdateModuleData, m_forbiddenDamageStatus) },
		{ "RequiredStatus", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3LineSegmentDamageUpdateModuleData, m_requiredStatus) },
		{ "Filter", parseFilter, nullptr, offsetof(RA3LineSegmentDamageUpdateModuleData, m_filter) },
		{ "NodeFX", INI::parseFXList, nullptr, offsetof(RA3LineSegmentDamageUpdateModuleData, m_nodeFX) },
		{ "Weapon", INI::parseWeaponTemplate, nullptr, offsetof(RA3LineSegmentDamageUpdateModuleData, m_weapon) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3LineSegmentDamageUpdate::RA3LineSegmentDamageUpdate( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData ),
	m_nextDamage(0)
{
	setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
}

//-------------------------------------------------------------------------------------------------
RA3LineSegmentDamageUpdate::~RA3LineSegmentDamageUpdate()
{
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3LineSegmentDamageUpdate::update()
{
	const RA3LineSegmentDamageUpdateModuleData *d = getRA3LineSegmentDamageUpdateModuleData();
	Object *obj = getObject();
	const UnsignedInt now = TheGameLogic->getFrame();
	// a new node: while it may leave them (its statuses, on the ground), every Distance
	Bool may = !obj->isEffectivelyDead();
	for (const AsciiString &st : d->m_requiredStatus)
		if (!RA3WeaponStatuses::isOn(obj, st.str()))
			may = FALSE;
	const Coord3D *pos = obj->getPosition();
	if (may && pos->z - groundUnder(*pos) <= d->m_maxHeight + 0.01f)
	{
		const Coord3D *last = m_nodes.empty() ? nullptr : &m_nodes.back().pos;
		const Real dx = last ? pos->x - last->x : 0.0f, dy = last ? pos->y - last->y : 0.0f;
		if (!last || dx * dx + dy * dy >= d->m_distance * d->m_distance)
		{
			Node n;
			n.pos = *pos;
			n.until = now + d->m_nodeLifetime;
			m_nodes.push_back(n);
			FXList::doFXPos(d->m_nodeFX, pos);
		}
	}
	// the old ones go
	size_t gone = 0;
	while (gone < m_nodes.size() && m_nodes[gone].until <= now)
		++gone;
	if (gone > 0)
		m_nodes.erase(m_nodes.begin(), m_nodes.begin() + gone);
	if (!m_nodes.empty() && now >= m_nextDamage)
	{
		hurt();
		m_nextDamage = now + (d->m_damageInterval > 0 ? d->m_damageInterval : 1);
	}
	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
void RA3LineSegmentDamageUpdate::hurt()
{
	const RA3LineSegmentDamageUpdateModuleData *d = getRA3LineSegmentDamageUpdateModuleData();
	Object *obj = getObject();
	const Bool weaponOld = GGC_LOGIC_ENV("GGC_RAU_LINESEG_WEAPON_OLD") != nullptr && GGC_LOGIC_ENV("GGC_RAU_LINESEG_WEAPON_OLD")[0] == '1';
	const WeaponTemplate *wt = !weaponOld ? d->m_weapon : nullptr;
	if (wt == nullptr && d->m_damage <= 0)
		return;
	// who is on the line (each once), in the order the partition gives them, segment by segment
	std::set<ObjectID> done;
	std::vector<Object *> victims;
	const size_t segments = m_nodes.size() > 1 ? m_nodes.size() - 1 : 1;
	for (size_t i = 0; i < segments; ++i)
	{
		const Coord3D &a = m_nodes[i].pos;
		const Coord3D &b = m_nodes.size() > 1 ? m_nodes[i + 1].pos : m_nodes[i].pos;
		Coord3D mid;
		mid.x = (a.x + b.x) * 0.5f;
		mid.y = (a.y + b.y) * 0.5f;
		mid.z = (a.z + b.z) * 0.5f;
		const Real half = sqrtf((b.x - a.x) * (b.x - a.x) + (b.y - a.y) * (b.y - a.y)) * 0.5f;
		SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(&mid, half + d->m_tolerance + 50.0f, FROM_CENTER_2D,
		                                                                          nullptr, ITER_FASTEST);
		MemoryPoolObjectHolder hold(iter);
		for (Object *o = iter->first(); o; o = iter->next())
		{
			if (o == obj || o->isEffectivelyDead() || done.count(o->getID()))
				continue;
			if (distanceToSegment(*o->getPosition(), a, b) > d->m_tolerance + o->getGeometryInfo().getBoundingCircleRadius())
				continue;
			if (d->m_filter.isSet() && !d->m_filter.matches(o, obj))
				continue;
			Bool forbidden = FALSE;
			for (const AsciiString &st : d->m_forbiddenDamageStatus)
				if (RA3WeaponStatuses::isOn(o, st.str()))
					forbidden = TRUE;
			if (forbidden)
				continue;
			done.insert(o->getID());
			victims.push_back(o);
		}
	}
	for (Object *o : victims)
	{
		if (wt != nullptr)
		{
			TheWeaponStore->createAndFireTempWeapon(wt, obj, o);
			continue;
		}
		DamageInfo di;
		di.in.m_damageType = d->m_damageType;
		di.in.m_deathType = d->m_deathType;
		di.in.m_sourceID = obj->getID();
		di.in.m_amount = d->m_damage;
		o->attemptDamage(&di);
	}
}

//-------------------------------------------------------------------------------------------------
void RA3LineSegmentDamageUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
//-------------------------------------------------------------------------------------------------
void RA3LineSegmentDamageUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	UnsignedShort count = (UnsignedShort)m_nodes.size();
	xfer->xferUnsignedShort(&count);
	if (xfer->getXferMode() == XFER_LOAD)
		m_nodes.resize(count);
	for (Node &n : m_nodes)
	{
		xfer->xferCoord3D(&n.pos);
		xfer->xferUnsignedInt(&n.until);
	}
	xfer->xferUnsignedInt(&m_nextDamage);
}

//-------------------------------------------------------------------------------------------------
void RA3LineSegmentDamageUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
