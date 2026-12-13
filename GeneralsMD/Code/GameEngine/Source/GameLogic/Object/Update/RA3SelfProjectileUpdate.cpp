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
/** OpenCNC (rules 4, E248 12-13, BITE_SPLIT; t50a e-2: 31257 the dog's fire frame, the Conscript's HIT (72C4F0), its command 5 and its
	turn's goal in that frame; 31260 the second HIT (the warhead), 31261 dead; E3) its nuggets but the warheads, now: the original's weapon
	runs each nugget in its fire frame (the DamageNugget 75B330 not after the distance / WeaponSpeed, R11.2 (4)), the ProjectileNugget's
	warhead where its projectile (here: the shooter itself) goes off. Ours, before: the whole weapon where it landed. Run as a weapon with no
	projectile runs its effects (WeaponTemplate::ra3DealNow: at the victim, its position, the shot's bonus), its Warhead effects left out
	(WeaponTemplate::applyEffects, ra3TakeSplitPhase 1); the flight marked: its landing runs them alone */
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
	m_to.z = surfaceAt(m_to.x, m_to.y);
	m_firstHeight = d->m_firstHeightMax > d->m_firstHeight ? GameLogicRandomValueReal(d->m_firstHeight, d->m_firstHeightMax) : d->m_firstHeight;
	m_secondHeight = d->m_secondHeightMax > d->m_secondHeight ? GameLogicRandomValueReal(d->m_secondHeight, d->m_secondHeightMax) : d->m_secondHeight;
	m_done = 0;
	m_ra3Split = FALSE;	// (rules 4, E248 12-13, BITE_SPLIT: ra3FireHalf marks it)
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
void RA3SelfProjectileUpdate::land()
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
	if (target && !target->isEffectivelyDead() && d->m_adjustPerFrame > 0.0f)
	{
		const Real dx = target->getPosition()->x - m_to.x, dy = target->getPosition()->y - m_to.y;
		const Real moved = sqrtf(dx * dx + dy * dy);
		if (moved > 0.01f)
		{
			const Real f = moved > d->m_adjustPerFrame ? d->m_adjustPerFrame / moved : 1.0f;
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
	m_done = length > 0.001f ? m_done + speed / length : 1.0f;
	if (m_done > 1.0f)
		m_done = 1.0f;
	const Real t = m_done, u = 1 - t;
	Coord3D pos;
	pos.x = u * u * u * p[0].x + 3 * u * u * t * p[1].x + 3 * u * t * t * p[2].x + t * t * t * p[3].x;
	pos.y = u * u * u * p[0].y + 3 * u * u * t * p[1].y + 3 * u * t * t * p[2].y + t * t * t * p[3].y;
	pos.z = u * u * u * p[0].z + 3 * u * u * t * p[1].z + 3 * u * t * t * p[2].z + t * t * t * p[3].z;
	// facing the way it flies
	const Real fx = pos.x - obj->getPosition()->x, fy = pos.y - obj->getPosition()->y;
	if (fx * fx + fy * fy > 0.0001f)
		obj->setOrientation(DETMATH_atan2f(fy, fx));
	obj->setPosition(&pos);
	// running into its target
	if (target && !target->isEffectivelyDead() && !d->m_noDetonate)
	{
		const Real dx = target->getPosition()->x - pos.x, dy = target->getPosition()->y - pos.y;
		const Real reach = circle2D(obj) + circle2D(target);
		if (dx * dx + dy * dy <= reach * reach)
		{
			detonate();
			return UPDATE_SLEEP_FOREVER;
		}
	}
	if (m_done < 1.0f)
		return UPDATE_SLEEP_NONE;
	// at the end: down, and off if it goes off there
	const Bool goesOff = !d->m_noDetonate && !d->m_onlyOnCollision;
	land();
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
	XferVersion currentVersion = (XferVersion)((xfer->getXferMode() == XFER_LOAD || Pathfinder::ra3Rules4Game()) ? 2 : 1);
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
}

//-------------------------------------------------------------------------------------------------
void RA3SelfProjectileUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
