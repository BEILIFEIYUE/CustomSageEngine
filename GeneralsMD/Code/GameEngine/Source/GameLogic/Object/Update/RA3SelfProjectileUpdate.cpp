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

// RA3SelfProjectileUpdate.cpp -- a unit that flies itself as a projectile (RA3SelfProjectileUpdate.h, R5.13)

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/LogicSwitch.h"


#include "Common/NameKeyGenerator.h"
#include "Common/RandomValue.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/FXList.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3SelfProjectileUpdate.h"
#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"	// (rules 4, E153 12-05, package 9B: ARP-8) Pathfinder::ra3Rules4Game
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/WeaponEffect.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include "WWMath/DetMath.h"	// OpenCNC (M1): the logic's transcendental functions
#include "GameLogic/RA3Orders.h"	// (S2) commands to units go through here

namespace
{
/// the ground there, or the sea's surface where there is water
Real surfaceAt(Real x, Real y)
{
	Real z = TheTerrainLogic->getGroundHeight(x, y);
	Real waterZ;
	if (TheTerrainLogic->isUnderwater(x, y, &waterZ) && waterZ > z)
		z = waterZ;
	return z;
}

Real circle2D(const Object *o)
{
	return o->getGeometryInfo().getBoundingCircleRadius();
}

/// GGC_RA3_ABILITY=1: the flights in the log
bool logFlight()
{
	static const bool on = getenv("GGC_RA3_ABILITY") && getenv("GGC_RA3_ABILITY")[0] == '1';
	return on;
}

/// (2026-10-29, test4) THROWN_PROJECTILE while it flies (the Sickle's jumping animation, STATE_Jumping, and its voice; the
/// Dolphin's jump and its mist); before, the engine had no such condition and the Sickle flew in its walking pose.
/// GGC_RA3_THROWN_OLD=1: as before
bool thrownOld()
{
	const bool old = GGC_LOGIC_ENV("GGC_RA3_THROWN_OLD") && GGC_LOGIC_ENV("GGC_RA3_THROWN_OLD")[0] == '1';
	return old;
}

Bool ra3BezierTargetOffsetOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_BEZIER_TARGET_OFFSET_OLD");
	return TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !(old && old[0] == '1');
}
} // namespace

//-------------------------------------------------------------------------------------------------
void RA3SelfProjectileUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "FirstHeight", INI::parseReal, nullptr, offsetof(RA3SelfProjectileUpdateModuleData, m_firstHeight) },
		{ "FirstHeightMax", INI::parseReal, nullptr, offsetof(RA3SelfProjectileUpdateModuleData, m_firstHeightMax) },
		{ "SecondHeight", INI::parseReal, nullptr, offsetof(RA3SelfProjectileUpdateModuleData, m_secondHeight) },
		{ "SecondHeightMax", INI::parseReal, nullptr, offsetof(RA3SelfProjectileUpdateModuleData, m_secondHeightMax) },
		{ "FirstPercentIndent", INI::parsePercentToReal, nullptr, offsetof(RA3SelfProjectileUpdateModuleData, m_firstPercentIndent) },
		{ "SecondPercentIndent", INI::parsePercentToReal, nullptr, offsetof(RA3SelfProjectileUpdateModuleData, m_secondPercentIndent) },
		{ "RA3FirstPercentIndentRaw", INI::parseReal, nullptr, offsetof(RA3SelfProjectileUpdateModuleData, m_ra3FirstPercentIndentRaw) },	// (E153 12-05, ARP-8)
		{ "RA3SecondPercentIndentRaw", INI::parseReal, nullptr, offsetof(RA3SelfProjectileUpdateModuleData, m_ra3SecondPercentIndentRaw) },	// (E153 12-05, ARP-8)
		{ "FlightPathAdjustDistPerSecond", INI::parseVelocityReal, nullptr, offsetof(RA3SelfProjectileUpdateModuleData, m_adjustPerFrame) },
		{ "RA3FlightPathAdjustRaw", INI::parseReal, nullptr, offsetof(RA3SelfProjectileUpdateModuleData, m_ra3AdjustRaw) },	// (E258 12-14, SELF_ADJUST)
		{ "RA3OrientToFlightPath", INI::parseBool, nullptr, offsetof(RA3SelfProjectileUpdateModuleData, m_ra3OrientToPath) },	// (E258, under SHOCK_ARC)
		{ "RA3TargetVectorOffset", INI::parseReal, nullptr, offsetof(RA3SelfProjectileUpdateModuleData, m_ra3TargetVectorOffset) },
		{ "RA3TargetOffsetAlongVec", INI::parseBool, nullptr, offsetof(RA3SelfProjectileUpdateModuleData, m_ra3TargetOffsetAlongVec) },
		{ "NoDetonate", INI::parseBool, nullptr, offsetof(RA3SelfProjectileUpdateModuleData, m_noDetonate) },
		{ "DetonateCallsKill", INI::parseBool, nullptr, offsetof(RA3SelfProjectileUpdateModuleData, m_detonateCallsKill) },
		{ "OnlyOnCollision", INI::parseBool, nullptr, offsetof(RA3SelfProjectileUpdateModuleData, m_onlyOnCollision) },
		{ "GroundHitWeapon", INI::parseWeaponTemplate, nullptr, offsetof(RA3SelfProjectileUpdateModuleData, m_groundHitWeapon) },
		{ "GroundHitFX", INI::parseFXList, nullptr, offsetof(RA3SelfProjectileUpdateModuleData, m_groundHitFX) },
		{ "FinalStuckTime", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3SelfProjectileUpdateModuleData, m_finalStuckTime) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3SelfProjectileUpdate::RA3SelfProjectileUpdate( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData ),
	m_state(STATE_IDLE), m_weapon(nullptr), m_target(INVALID_ID), m_firstHeight(0), m_secondHeight(0), m_done(0), m_stuckUntil(0)
{
	m_from.zero();
	m_to.zero();
	m_ra3Step.zero();	// (rules 4, E258 12-14, under SHOCK_ARC)
	m_ra3TargetVecLocal.zero();
	setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
}

//-------------------------------------------------------------------------------------------------
RA3SelfProjectileUpdate::~RA3SelfProjectileUpdate()
{
}

//-------------------------------------------------------------------------------------------------
Bool RA3SelfProjectileUpdate::s_detonating = FALSE;
Int RA3SelfProjectileUpdate::s_ra3SplitPhase = 0;	// (rules 4, E248 12-13, BITE_SPLIT)
const WeaponTemplate *RA3SelfProjectileUpdate::s_ra3SplitWeapon = nullptr;
Bool RA3SelfProjectileUpdate::s_ra3LandNow = FALSE;

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E248 12-13, the third cycle's group 2 no. 18: BITE_SPLIT): see the header */
Bool RA3SelfProjectileUpdate::ra3BiteSplitOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_BITE_SPLIT_OLD");
	return TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

/// (E248) GGC_RA3_BITE_SPLIT_LOG=1: the fire half and the landing in the log (stderr); it does not change the game
static bool ra3BiteSplitLog()
{
	static const bool on = getenv("GGC_RA3_BITE_SPLIT_LOG") && getenv("GGC_RA3_BITE_SPLIT_LOG")[0] == '1';
	return on;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E258 12-14, the fourth cycle's no. 8 SELF_WARHEAD_NOW): see the header */
Bool RA3SelfProjectileUpdate::ra3SelfWarheadNowOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_SELF_WARHEAD_NOW_OLD");
	return TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

/// OpenCNC (rules 4, E258 12-14, the fourth cycle's no. 8 SELF_ADJUST: E247-D2; R51-84 = R51E-19, 74B390 sets the unit's BezierProjectile's
/// update C376A0 (its slot 0 = 7D8670, the shells' own), which caps a frame's follow by +0xB8 = FlightPathAdjustDistPerSecond as parsed, E2)
/// the data's value as it is (RA3FlightPathAdjustRaw) in a Red Alert 3 game of rules 4, GGC_RA3_SELF_ADJUST_OLD not 1; else ours of
/// before (x 5 / 15)
static Bool ra3SelfAdjustOn(const RA3SelfProjectileUpdateModuleData *d)
{
	if (d->m_ra3AdjustRaw < 0.0f || !TheGlobalData->m_ra3Only || !Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_SELF_ADJUST_OLD");
	return !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E258 12-14, under SHOCK_ARC): see the header. STAND-IN: its last flight's last step, kept after it went off (the
	original's matrix along its curve) */
Bool RA3SelfProjectileUpdate::ra3FlightAxis(const Object *obj, Coord3D &axis)
{
	const RA3SelfProjectileUpdate *self = of(obj);
	if (self == nullptr || !self->getRA3SelfProjectileUpdateModuleData()->m_ra3OrientToPath)
		return FALSE;
	const Coord3D &s = self->m_ra3Step;
	const Real l2 = s.x * s.x + s.y * s.y + s.z * s.z;
	if (l2 <= 1e-8f)
		return FALSE;
	const Real l = sqrtf(l2);
	axis.x = s.x / l;
	axis.y = s.y / l;
	axis.z = s.z / l;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E248 12-13, BITE_SPLIT; t50a e-2: 31257 the dog's fire frame, the Conscript's HIT (72C4F0), its command 5 and its
	turn's goal in that frame; 31260 the second HIT (the warhead), 31261 dead; E3) its nuggets but the warheads, now: the original's weapon
	runs each nugget in its fire frame (the DamageNugget 75B330 not after the distance / WeaponSpeed, R11.2 (4)), the ProjectileNugget's
	warhead where its projectile (here: the shooter itself) goes off. Ours, before: the whole weapon where it landed. Run as a weapon with no
	projectile runs its effects (WeaponTemplate::ra3DealNow: at the victim, its position, the shot's bonus), its Warhead effects left out
	(WeaponTemplate::applyEffects, ra3TakeSplitPhase 1); the flight marked: its landing runs them alone */
// (E258 12-14: R51-85 = R51E-20, 75A5D0 runs the nuggets one by one, the ProjectileNugget's 776A20 launches the shooter itself (+0x12E
// ProjectileSelf), no branch holds the others back, E1 + E2: the fire half above made final, the comment only; the order of the three and
// the launch, R51E-21, still ours)
void RA3SelfProjectileUpdate::ra3FireHalf(const WeaponTemplate *w, const Object *source, const Object *victim, const Coord3D &at,
	const WeaponBonus &bonus)
{
	if (w == nullptr || source == nullptr)
		return;
	m_ra3Split = TRUE;
	if (ra3BiteSplitLog())
		fprintf(stderr, "[bitesplit] f%u %u %s: %s fires at %u: its nuggets but the warheads now, the warheads where it lands\n",
			TheGameLogic->getFrame(), (unsigned)source->getID(), source->getTemplate()->getName().str(), w->getName().str(),
			victim ? (unsigned)victim->getID() : 0u);
	s_ra3SplitWeapon = w;
	s_ra3SplitPhase = 1;
	w->ra3DealNow(source->getID(), victim ? victim->getID() : INVALID_ID, victim ? victim->getPosition() : &at, bonus);
	s_ra3SplitPhase = 0;
	s_ra3SplitWeapon = nullptr;
}

//-------------------------------------------------------------------------------------------------
RA3SelfProjectileUpdate *RA3SelfProjectileUpdate::of(const Object *obj)
{
	static const NameKeyType key = NAMEKEY("RA3SelfProjectileUpdate");
	return obj ? static_cast<RA3SelfProjectileUpdate *>(obj->findUpdateModule(key)) : nullptr;
}

//-------------------------------------------------------------------------------------------------
Bool RA3SelfProjectileUpdate::launch(const WeaponTemplate *weapon, const Object *target, const Coord3D &pos, Bool idle)
{
	const RA3SelfProjectileUpdateModuleData *d = getRA3SelfProjectileUpdateModuleData();
	Object *obj = getObject();
	if (m_state != STATE_IDLE || !weapon || obj->isEffectivelyDead())
		return FALSE;
	m_weapon = weapon;
	m_target = target ? target->getID() : INVALID_ID;
	m_from = *obj->getPosition();
	m_to = target ? *target->getPosition() : pos;
	m_ra3HasTargetVecOffset = FALSE;
	m_ra3TargetVecLocal.zero();
	// OpenCNC (rules 4, Phase 1B-2: BezierProjectileBehavior TARGET_OFFSET_ALONG_TARGET_VECTOR 0x7D83F0, E1/E2)
	if (target && ra3BezierTargetOffsetOn() && d->m_ra3TargetOffsetAlongVec && d->m_ra3TargetVectorOffset != 0.0f)
	{
		const Coord3D *tp = target->getPosition();
		const Real vx = m_from.x - tp->x, vy = m_from.y - tp->y, vz = m_from.z - tp->z;
		const Real vlenSq = vx * vx + vy * vy + vz * vz;
		Coord3D worldAim = m_from;
		if (vlenSq > 0.0001f)
		{
			const Real inv = 1.0f / sqrtf(vlenSq);
			worldAim.x = tp->x + vx * inv * d->m_ra3TargetVectorOffset;
			worldAim.y = tp->y + vy * inv * d->m_ra3TargetVectorOffset;
			worldAim.z = tp->z + vz * inv * d->m_ra3TargetVectorOffset;
		}
		m_to = worldAim;
		const Real ang = target->getOrientation();
		const Real c = Cos(ang), sn = Sin(ang);
		const Real ldx = worldAim.x - tp->x, ldy = worldAim.y - tp->y;
		m_ra3TargetVecLocal.x = ldx * c + ldy * sn;
		m_ra3TargetVecLocal.y = -ldx * sn + ldy * c;
		m_ra3TargetVecLocal.z = worldAim.z - tp->z;
		m_ra3HasTargetVecOffset = TRUE;
	}
	if (target && weapon->isRA3ProjectileSelfUsesPathfinder() && Pathfinder::ra3Rules4Game() &&
		!target->isKindOf(KINDOF_INFANTRY) && !target->isAirborneTarget() && TheAI && TheAI->pathfinder() && obj->getAI())
	{
		const char *rauCompatOld = GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD");
		const char *rauWpnOld = GGC_LOGIC_ENV("GGC_RAU_WEAPON_MISC_OLD");
		if (!(rauCompatOld && rauCompatOld[0] == '1') && !(rauWpnOld && rauWpnOld[0] == '1'))
			TheAI->pathfinder()->adjustGoalNearestRA3(obj, obj->getAI()->getLocomotorSet(), &m_to, FALSE);
	}
	m_to.z = surfaceAt(m_to.x, m_to.y);
	m_firstHeight = d->m_firstHeightMax > d->m_firstHeight ? GameLogicRandomValueReal(d->m_firstHeight, d->m_firstHeightMax) : d->m_firstHeight;
	m_secondHeight = d->m_secondHeightMax > d->m_secondHeight ? GameLogicRandomValueReal(d->m_secondHeight, d->m_secondHeightMax) : d->m_secondHeight;
	m_done = 0;
	if (m_ra3HasTargetVecOffset)
	{
		// OpenCNC (rules 4, Phase 1B-2: 0x77B6C0 lines 678 & 687 advance the first flight step on launch frame F, E1/E2)
		Coord3D lp[4];
		controlPoints(lp);
		Real length = 0.0f;
		Coord3D last = lp[0];
		for (int i = 1; i <= 16; ++i)
		{
			const Real t = i / 16.0f, u = 1.0f - t;
			Coord3D q;
			q.x = u * u * u * lp[0].x + 3.0f * u * u * t * lp[1].x + 3.0f * u * t * t * lp[2].x + t * t * t * lp[3].x;
			q.y = u * u * u * lp[0].y + 3.0f * u * u * t * lp[1].y + 3.0f * u * t * t * lp[2].y + t * t * t * lp[3].y;
			q.z = u * u * u * lp[0].z + 3.0f * u * u * t * lp[1].z + 3.0f * u * t * t * lp[2].z + t * t * t * lp[3].z;
			length += sqrtf((q.x - last.x) * (q.x - last.x) + (q.y - last.y) * (q.y - last.y) + (q.z - last.z) * (q.z - last.z));
			last = q;
		}
		const Real speed = m_weapon && m_weapon->getWeaponSpeed() > 0.0f ? m_weapon->getWeaponSpeed() : 10.0f;
		if (length > 0.001f)
		{
			Int nPts = (Int)ceilf(length / speed);
			if (nPts < 2)
				nPts = 2;
			else if (nPts > 42)
				nPts = 42;
			if (nPts > 2)
				m_done = 1.0f / (Real)(nPts - 1);
		}
	}
	m_ra3Split = FALSE;	// (rules 4, E248 12-13, BITE_SPLIT: ra3FireHalf marks it)
	m_ra3Step.zero();	// (rules 4, E258 12-14, under SHOCK_ARC: no step yet)
	m_state = STATE_FLYING;
	if (!thrownOld())
		obj->setModelConditionState(MODELCONDITION_THROWN_PROJECTILE);
	// held: no orders, no other movement till it is down
	if (AIUpdateInterface *ai = idle ? obj->getAI() : nullptr)
		RA3Orders::aiIdle(ai, RA3Orders::ORIGIN_ABILITY, CMD_FROM_AI);
	obj->setDisabled(DISABLED_HELD);
	if (logFlight())
		fprintf(stderr, "[ra3ability] frame %u %s flies itself from %.1f %.1f to %.1f %.1f (heights %.1f %.1f)\n", TheGameLogic->getFrame(),
			obj->getTemplate()->getName().str(), m_from.x, m_from.y, m_to.x, m_to.y, m_firstHeight, m_secondHeight);
	setWakeFrame(obj, UPDATE_SLEEP_NONE);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** The curve from where it set off to where it is going now (DumbProjectileBehavior's) */
//-------------------------------------------------------------------------------------------------
void RA3SelfProjectileUpdate::controlPoints(Coord3D p[4]) const
{
	const RA3SelfProjectileUpdateModuleData *d = getRA3SelfProjectileUpdateModuleData();
	p[0] = m_from;
	p[3] = m_to;
	const Real top = m_from.z > m_to.z ? m_from.z : m_to.z;
	// OpenCNC (rules 4, E153 12-05, package 9B: ARP-8 / R42B-26) the indents as the data holds them; GGC_RA3_RAWPCT_INDENT_OLD=1: the
	// percents read back, as before
	const Bool rawIndent = d->m_ra3FirstPercentIndentRaw >= 0.0f && d->m_ra3SecondPercentIndentRaw >= 0.0f &&
		Pathfinder::ra3Rules4Game() && !(GGC_LOGIC_ENV("GGC_RA3_RAWPCT_INDENT_OLD") && GGC_LOGIC_ENV("GGC_RA3_RAWPCT_INDENT_OLD")[0] == '1');
	const Real first = rawIndent ? d->m_ra3FirstPercentIndentRaw : d->m_firstPercentIndent;
	const Real second = rawIndent ? d->m_ra3SecondPercentIndentRaw : d->m_secondPercentIndent;
	p[1].x = m_from.x + (m_to.x - m_from.x) * first;
	p[1].y = m_from.y + (m_to.y - m_from.y) * first;
	p[1].z = top + m_firstHeight;
	p[2].x = m_from.x + (m_to.x - m_from.x) * second;
	p[2].y = m_from.y + (m_to.y - m_from.y) * second;
	p[2].z = top + m_secondHeight;
}

//-------------------------------------------------------------------------------------------------
/** Down where it came: on the ground (or the sea), its landing weapon and effect; then stuck a while */
//-------------------------------------------------------------------------------------------------
void RA3SelfProjectileUpdate::land(Bool releaseNow)
{
	const RA3SelfProjectileUpdateModuleData *d = getRA3SelfProjectileUpdateModuleData();
	Object *obj = getObject();
	Coord3D pos = *obj->getPosition();
	pos.z = surfaceAt(pos.x, pos.y);
	obj->setPosition(&pos);
	obj->clearModelConditionState(MODELCONDITION_THROWN_PROJECTILE);
	if (d->m_groundHitWeapon)
		TheWeaponStore->createAndFireTempWeapon(d->m_groundHitWeapon, obj, &pos);
	if (d->m_groundHitFX)
		FXList::doFXPos(d->m_groundHitFX, &pos);
	if (logFlight())
		fprintf(stderr, "[ra3ability] frame %u %s lands at %.1f %.1f\n", TheGameLogic->getFrame(), obj->getTemplate()->getName().str(), pos.x, pos.y);
	if (!releaseNow)
		return;
	if (d->m_finalStuckTime > 0)
	{
		m_state = STATE_STUCK;
		m_stuckUntil = TheGameLogic->getFrame() + d->m_finalStuckTime;
	}
	else
		release();
}

//-------------------------------------------------------------------------------------------------
/** It goes off: its weapon's effects where it is (at its target), and killed if it should be (its death weapon) */
//-------------------------------------------------------------------------------------------------
void RA3SelfProjectileUpdate::detonate()
{
	const RA3SelfProjectileUpdateModuleData *d = getRA3SelfProjectileUpdateModuleData();
	Object *obj = getObject();
	Object *target = m_target != INVALID_ID ? TheGameLogic->findObjectByID(m_target) : nullptr;
	if (logFlight())
		fprintf(stderr, "[ra3ability] frame %u %s goes off%s\n", TheGameLogic->getFrame(), obj->getTemplate()->getName().str(),
			target ? " on its target" : "");
	const Bool ra3Split = m_ra3Split;	// (rules 4, E248 12-13, BITE_SPLIT) its fire half done (release clears it)
	release();
	if (m_weapon)
	{
		// (R11.2 (8)) its warheads land by Red Alert 3's rule: with HitStoredTarget on its target, else where it is
		// (RA3ProjectileEnd)
		RA3ProjectileEnd end(target ? target->getID() : INVALID_ID, obj->getPosition(), target != nullptr);	// (round 24 D (d): it flew at it)
		s_detonating = TRUE;
		// OpenCNC (rules 4, E248 12-13, BITE_SPLIT; t50a e-2: the warhead's hit at F+3, our landing frame; D1 bite_d: the HEAD's whole weapon
		// 3 frames after the landing, 11.4 / (125 / 30)) a split flight: its Warhead effects alone (WeaponTemplate::applyEffects), at once
		// (WeaponTemplate::fireWeaponTemplate: no distance / WeaponSpeed wait)
		if (ra3Split)
		{
			s_ra3SplitWeapon = m_weapon;
			s_ra3SplitPhase = 2;
			s_ra3LandNow = TRUE;
			if (ra3BiteSplitLog())
				fprintf(stderr, "[bitesplit] f%u %u %s: %s lands%s: its warheads alone, now\n", TheGameLogic->getFrame(), (unsigned)obj->getID(),
					obj->getTemplate()->getName().str(), m_weapon->getName().str(), target ? " on its target" : "");
		}
		// OpenCNC (rules 4, E258 12-14, the fourth cycle's no. 8 SELF_WARHEAD_NOW: E248-D2; R51-69 = R51C-69-1, 7C3640 -> 7A0220 (a victim) /
		// 7B0420 (its point) -> 79F930: a ProjectileSelf flyer's warhead goes off where it hits, as a shell's (7ABC50, the same 79F930), each
		// victim once, E1; the dog's F + 3, t50a e-2, E3) the other five's too (the plan's "the other five": the weapons not split, a warhead
		// alone, WeaponTemplate::ra3HasSplitEffects false: the Yari, the Final Squadron, the attaching drone; the dog's and the Terror Drone's
		// stay BITE_SPLIT's alone): their weapon at once (WeaponTemplate::fireWeaponTemplate: no distance / WeaponSpeed wait). STAND-IN: "hits"
		// = ours (running into its target, or its curve's end), 7C3640's victim and its distance E0. GGC_RA3_SELF_WARHEAD_NOW_OLD=1: after the
		// distance / WeaponSpeed, as before
		else if (ra3SelfWarheadNowOn() && !m_weapon->ra3HasSplitEffects())
		{
			s_ra3LandNow = TRUE;
			if (logFlight())
				fprintf(stderr, "[ra3ability] frame %u %s %u: %s goes off at once (SELF_WARHEAD_NOW)\n", TheGameLogic->getFrame(),
					obj->getTemplate()->getName().str(), (unsigned)obj->getID(), m_weapon->getName().str());
		}
		if (target && !target->isEffectivelyDead())
			TheWeaponStore->createAndForceFireTempWeapon(m_weapon, obj, target);
		else
		{
			const Coord3D pos = *obj->getPosition();
			TheWeaponStore->createAndFireTempWeapon(m_weapon, obj, &pos);
		}
		s_ra3SplitPhase = 0;	// (E248, BITE_SPLIT)
		s_ra3SplitWeapon = nullptr;
		s_ra3LandNow = FALSE;
		s_detonating = FALSE;
	}
	// (a death of DETONATED: the Yari's death weapon goes off for that one)
	if (d->m_detonateCallsKill)
		obj->kill(DAMAGE_UNRESISTABLE, DEATH_DETONATED);
}

//-------------------------------------------------------------------------------------------------
void RA3SelfProjectileUpdate::release()
{
	m_state = STATE_IDLE;
	m_target = INVALID_ID;
	m_ra3Split = FALSE;	// (rules 4, E248 12-13, BITE_SPLIT)
	getObject()->clearDisabled(DISABLED_HELD);
	getObject()->clearModelConditionState(MODELCONDITION_THROWN_PROJECTILE);
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3SelfProjectileUpdate::update()
{
	const RA3SelfProjectileUpdateModuleData *d = getRA3SelfProjectileUpdateModuleData();
	Object *obj = getObject();
	if (m_state == STATE_IDLE)
		return UPDATE_SLEEP_FOREVER;
	if (obj->isEffectivelyDead())
	{
		release();
		return UPDATE_SLEEP_FOREVER;
	}
	if (m_state == STATE_STUCK)
	{
		if (TheGameLogic->getFrame() < m_stuckUntil)
			return UPDATE_SLEEP_NONE;
		release();
		return UPDATE_SLEEP_FOREVER;
	}
	// following its target, by up to FlightPathAdjustDistPerSecond
	Object *target = m_target != INVALID_ID ? TheGameLogic->findObjectByID(m_target) : nullptr;
	// OpenCNC (rules 4, E258 12-14, SELF_ADJUST: R51-84 = R51E-19, 7D8670 / +0xB8, E2) the cap the data's value as it is (ra3SelfAdjustOn), not
	// x 5 / 15. GGC_RA3_SELF_ADJUST_OLD=1: ours of before
	const Real ra3Cap = ra3SelfAdjustOn(d) ? d->m_ra3AdjustRaw : d->m_adjustPerFrame;
	if (target && !target->isEffectivelyDead() && ra3Cap > 0.0f)
	{
		Coord3D goalPos = *target->getPosition();
		if (m_ra3HasTargetVecOffset && ra3BezierTargetOffsetOn())
			ra3ContactLocalToWorld(target, m_ra3TargetVecLocal, goalPos);
		const Real dx = goalPos.x - m_to.x, dy = goalPos.y - m_to.y;
		const Real moved = sqrtf(dx * dx + dy * dy);
		if (moved > 0.01f)
		{
			const Real f = moved > ra3Cap ? ra3Cap / moved : 1.0f;	// (E258, SELF_ADJUST)
			if (logFlight() && ra3Cap != d->m_adjustPerFrame && moved > (ra3Cap < d->m_adjustPerFrame ? ra3Cap : d->m_adjustPerFrame))
				fprintf(stderr, "[ra3ability] frame %u %s %u: its end follows %.2f (the cap %.2f, ours before %.2f: SELF_ADJUST)\n",
					TheGameLogic->getFrame(), obj->getTemplate()->getName().str(), (unsigned)obj->getID(), moved * f, ra3Cap, d->m_adjustPerFrame);
			m_to.x += dx * f;
			m_to.y += dy * f;
			m_to.z = surfaceAt(m_to.x, m_to.y);
		}
	}
	Coord3D p[4];
	controlPoints(p);
	// (the curve's length: along 16 pieces)
	Real length = 0;
	Coord3D last = p[0];
	for (int i = 1; i <= 16; ++i)
	{
		const Real t = i / 16.0f, u = 1 - t;
		Coord3D q;
		q.x = u * u * u * p[0].x + 3 * u * u * t * p[1].x + 3 * u * t * t * p[2].x + t * t * t * p[3].x;
		q.y = u * u * u * p[0].y + 3 * u * u * t * p[1].y + 3 * u * t * t * p[2].y + t * t * t * p[3].y;
		q.z = u * u * u * p[0].z + 3 * u * u * t * p[1].z + 3 * u * t * t * p[2].z + t * t * t * p[3].z;
		length += sqrtf((q.x - last.x) * (q.x - last.x) + (q.y - last.y) * (q.y - last.y) + (q.z - last.z) * (q.z - last.z));
		last = q;
	}
	const Real speed = m_weapon && m_weapon->getWeaponSpeed() > 0.0f ? m_weapon->getWeaponSpeed() : 10.0f;
	if (m_ra3HasTargetVecOffset && ra3BezierTargetOffsetOn() && length > 0.001f)
	{
		Int nPts = (Int)ceilf(length / speed);
		if (nPts < 2)
			nPts = 2;
		else if (nPts > 42)
			nPts = 42;
		m_done += 1.0f / (Real)(nPts - 1);
		if (m_done > 0.9999f)
			m_done = 1.0f;
	}
	else
	{
		m_done = length > 0.001f ? m_done + speed / length : 1.0f;
	}
	if (m_done > 1.0f)
		m_done = 1.0f;
	const Real t = m_done, u = 1 - t;
	Coord3D pos;
	pos.x = u * u * u * p[0].x + 3 * u * u * t * p[1].x + 3 * u * t * t * p[2].x + t * t * t * p[3].x;
	pos.y = u * u * u * p[0].y + 3 * u * u * t * p[1].y + 3 * u * t * t * p[2].y + t * t * t * p[3].y;
	pos.z = u * u * u * p[0].z + 3 * u * u * t * p[1].z + 3 * u * t * t * p[2].z + t * t * t * p[3].z;
	// OpenCNC (rules 4, E258 12-14, under SHOCK_ARC) this frame's step: its nose for ra3FlightAxis
	m_ra3Step.x = pos.x - obj->getPosition()->x;
	m_ra3Step.y = pos.y - obj->getPosition()->y;
	m_ra3Step.z = pos.z - obj->getPosition()->z;
	// facing the way it flies
	const Real fx = pos.x - obj->getPosition()->x, fy = pos.y - obj->getPosition()->y;
	if (fx * fx + fy * fy > 0.0001f)
		obj->setOrientation(DETMATH_atan2f(fy, fx));
	obj->setPosition(&pos);
	// running into its target (Phase 1B-2: 0x7D0C10 tests path point 3D distance against victim bounding sphere, not shooter+victim 2D circles)
	if (target && !target->isEffectivelyDead() && !d->m_noDetonate)
	{
		if (m_ra3HasTargetVecOffset && ra3BezierTargetOffsetOn())
		{
			const Real dx = target->getPosition()->x - pos.x;
			const Real dy = target->getPosition()->y - pos.y;
			const Real dz = target->getPosition()->z - pos.z;
			const Real reach = target->getGeometryInfo().getBoundingSphereRadius();
			if (dx * dx + dy * dy + dz * dz <= reach * reach)
			{
				detonate();
				return UPDATE_SLEEP_FOREVER;
			}
		}
		else
		{
			const Real dx = target->getPosition()->x - pos.x, dy = target->getPosition()->y - pos.y;
			const Real reach = circle2D(obj) + circle2D(target);
			if (dx * dx + dy * dy <= reach * reach)
			{
				detonate();
				return UPDATE_SLEEP_FOREVER;
			}
		}
	}
	if (m_done < 1.0f)
		return UPDATE_SLEEP_NONE;
	// at the end: down, and off if it goes off there (keep m_target/m_ra3Split alive until detonate() fires per 0x7B0420)
	const Bool goesOff = !d->m_noDetonate && !d->m_onlyOnCollision;
	land(!goesOff || !ra3BezierTargetOffsetOn());
	if (goesOff)
	{
		detonate();
		return UPDATE_SLEEP_FOREVER;
	}
	return m_state == STATE_IDLE ? UPDATE_SLEEP_FOREVER : UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
void RA3SelfProjectileUpdate::onDelete()
{
	m_state = STATE_IDLE;
	UpdateModule::onDelete();
}

//-------------------------------------------------------------------------------------------------
void RA3SelfProjectileUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
	xfer->xferInt( &m_state );
	xfer->xferObjectID( &m_target );
	xfer->xferReal( &m_done );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version: the state, the weapon (by name), the target, the ends, the heights, how far, stuck till when
	* 2: (rules 4, E248 12-13, BITE_SPLIT) its split flag (m_ra3Split), in a rules-4 game's save only (elsewhere 1: the HEAD's) */
//-------------------------------------------------------------------------------------------------
void RA3SelfProjectileUpdate::xfer( Xfer *xfer )
{
	// (E248, BITE_SPLIT) version 2 saved in a rules-4 game only, read back from any; the HEAD's 1 saved elsewhere
	// Version 3: m_ra3HasTargetVecOffset + m_ra3TargetVecLocal when GGC_RA3_BEZIER_TARGET_OFFSET_OLD is unset in rules 4
	XferVersion currentVersion = (XferVersion)(xfer->getXferMode() == XFER_LOAD ? 3 : ra3BezierTargetOffsetOn() ? 3 : Pathfinder::ra3Rules4Game() ? 2 : 1);
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	xfer->xferInt( &m_state );
	AsciiString weapon = m_weapon ? m_weapon->getName() : AsciiString::TheEmptyString;
	xfer->xferAsciiString( &weapon );
	if (xfer->getXferMode() == XFER_LOAD)
		m_weapon = weapon.isEmpty() ? nullptr : TheWeaponStore->findWeaponTemplate(weapon);
	xfer->xferObjectID( &m_target );
	xfer->xferCoord3D( &m_from );
	xfer->xferCoord3D( &m_to );
	xfer->xferReal( &m_firstHeight );
	xfer->xferReal( &m_secondHeight );
	xfer->xferReal( &m_done );
	xfer->xferUnsignedInt( &m_stuckUntil );
	if (version >= 2)
		xfer->xferBool( &m_ra3Split );	// (E248, BITE_SPLIT)
	if (version >= 3)
	{
		xfer->xferBool( &m_ra3HasTargetVecOffset );
		xfer->xferCoord3D( &m_ra3TargetVecLocal );
	}
}

//-------------------------------------------------------------------------------------------------
void RA3SelfProjectileUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
