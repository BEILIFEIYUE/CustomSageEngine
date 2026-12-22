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

#include "GameLogic/Module/RA3FlungUpdate.h"
#include "GameLogic/Module/RA3HeightDieUpdate.h"
#include "Common/LogicSwitch.h"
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
#include "GameLogic/Module/RA3PhysicsBehavior.h"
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
	m_curve = RA3PhysicsBehavior::ra3Ballistic(getObject()) && RA3PhysicsBehavior::of(getObject()) != nullptr;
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
	RA3PhysicsBehavior *physics = RA3PhysicsBehavior::of(obj);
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
	RA3HeightDieUpdate *hd = RA3HeightDieUpdate::of(obj);
	if (m_ra3Descend && ra3HdAfterStepOn())
	{
		const UpdateSleepTime ra3Next = ra3DescendStep();
		if (hd != nullptr && hd->evaluateHeightDie())
		{
			m_flying = FALSE;
			return UPDATE_SLEEP_FOREVER;
		}
		return ra3Next;
	}
	if (hd != nullptr && hd->evaluateHeightDie())
	{
		m_flying = FALSE;
		return UPDATE_SLEEP_FOREVER;
	}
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
		RA3PhysicsBehavior *physics = RA3PhysicsBehavior::of(obj);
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
	return RA3HeightDieUpdate::ra3HeightDieOn();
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
	}
}

//-------------------------------------------------------------------------------------------------
void RA3FlungUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}

