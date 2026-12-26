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

#include "GameLogic/Module/RA3ParabolicCurveUpdate.h"
#include "Common/LogicSwitch.h"
#include "Common/NameKeyGenerator.h"
#include "Common/SageGame.h"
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
#include "GameLogic/RA3Weapon/RA3Weapon.h"
#include "GameLogic/RA3Weapon/RA3WeaponSet.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"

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
} // namespace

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
	return TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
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
	(-200, -200, 0), not hidden; HELD is ours: our jet AI would fly it, the original's has no orders) */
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
	return RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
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
	if (RA3WeaponTemplate::of(w->getTemplate()).isRA3UseCenterForRangeCheck())
		distSqr = dx * dx + dy * dy;
	else
	{
		const Real d = *flat - obj->getGeometryInfo().getBoundingCircleRadius();
		distSqr = d < 0.0f ? 0.0f : d * d;
	}
	const Real reach = RA3Weapon::orNone(w).getRA3Reach(obj, at.z - p->z) - 5.0f;
	const Real least = RA3WeaponTemplate::of(w->getTemplate()).getRA3MinimumAttackRange();
	if (least * least - 1.0f > distSqr)
		return FALSE;
	return reach * reach >= distSqr;
}
} // namespace

/// GGC_RA3_CURVE_HANDSHOT_OLD=1: it fires its weapon itself, in its second update after the hand, as before
static Bool ra3CurveHandShotOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_CURVE_HANDSHOT_OLD");
	return ra3CurveHandReachOn() && !Sage::tiberiumGame() && !(old != nullptr && old[0] == '1');
}

/** 7576E0 (E1): the target (the followed object, else T) in its weapon's reach: handed to the weapon, once, which fires by itself then
	(RA3WeaponSet::ra3HandShot). Given up: taken back */
void RA3ParabolicCurveUpdate::ra3HandWeapon(Bool giveUp)
{
	Object *obj = getObject();
	Weapon *w = obj->getWeaponInWeaponSlot(PRIMARY_WEAPON);
	if (w == nullptr)
		return;
	if (ra3CurveHandShotOn())
	{
		Real flat = 0.0f;
		// (7576E0, E1) a weapon at work is not given the target: later, when it is at rest; and given up before that, the unit has nothing to attack any more
		// (717480). GGC_RA3_CURVE_HAND_IDLE_OLD=1: given whatever it does, and its unit's target stays
		if (!m_ra3Handed && RA3ObjectExtension::isNew(GGC_LOGIC_ENV("GGC_RA3_CURVE_HAND_IDLE_OLD")))
		{
			AIUpdateInterface *ai = giveUp ? obj->getAI() : nullptr;
			if (ai != nullptr && ai->getCurrentVictim() != nullptr)
				ai->setCurrentVictim(nullptr);
			const RA3Weapon *own = RA3Weapon::of(w);
			if (giveUp || (own != nullptr && own->ra3MachineStateNow() != RA3Weapon::STATE_READY))
				return;
		}
		if (giveUp && m_ra3Handed)
		{
			RA3WeaponSet::of(obj).ra3TakeShotBack();
			m_ra3Handed = FALSE;
		}
		else if (!giveUp && !m_ra3Handed && ra3CurveInReach(w, obj, m_ra3T, &flat))
		{
			RA3WeaponSet::of(obj).ra3HandShot(obj, PRIMARY_WEAPON, m_ra3Target, m_ra3T);
			m_ra3Handed = TRUE;
			m_ra3HandAge = 2;		// (a save read with the switch on: nothing left to do here)
			if (ra3CurveHandLog())
				fprintf(stderr, "[curvehand] frame %u bomber %u: target handed to its weapon, %.2f off in XY\n", TheGameLogic->getFrame(),
					(unsigned)obj->getID(), flat);
		}
		return;
	}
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
		// in XY, centre to centre (GGC_RA3_PP_CURVE_HAND_REACH_OLD=1's way; else 725950's reach, below); handed, not fired in this update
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
						obj->getGeometryInfo().getBoundingCircleRadius(), RA3Weapon::orNone(w).getRA3Reach(obj, m_ra3T.z - obj->getPosition()->z) - 5.0f);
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
	after (s its part of the rest); its roll (1 - s) ApproachRoll, s LeaveRoll; facing from where it was to where it is (yaw, pitch:
	999A80's axes, E1), rolled */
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
	const XferVersion currentVersion = (XferVersion)((xfer->getXferMode() == XFER_LOAD || RA3Pathfinder::ra3Rules4Game()) ? 3 : 2);	// (rules 4, E146 12-04: 2; E259 12-14: 3)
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

