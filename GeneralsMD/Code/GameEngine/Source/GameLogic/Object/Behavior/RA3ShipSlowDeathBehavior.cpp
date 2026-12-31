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

// RA3ShipSlowDeathBehavior.cpp -- 1:1 module for ShipSlowDeathBehavior.xsd

#include "PreRTS.h"

#include "Common/INI.h"
#include "Common/LogicSwitch.h"
#include "Common/RandomValue.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3PhysicsBehavior.h"
#include "GameLogic/Module/RA3ShipSlowDeathBehavior.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/TerrainLogic.h"
#include "WWMath/DetMath.h"

#include <cstdio>
#include <cstdlib>

namespace
{
Bool ra3WreckDetonateOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_WRECK_DETONATE_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

Bool ra3WreckLog()
{
	static const Bool on = getenv("CSE_RA3_ABILITY") != nullptr && getenv("CSE_RA3_ABILITY")[0] == '1';
	return on;
}

Bool ra3WreckRedrawOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_WRECK_REDRAW_OLD");
	return ra3WreckDetonateOn() && !(old != nullptr && old[0] == '1');
}

Bool ra3WreckFallOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_WRECK_FALL_OLD");
	return ra3WreckDetonateOn() && !(old != nullptr && old[0] == '1');
}

/// (709610, E1) how far it is above what its layer is: the ground (water over it: ours), or a bridge
Real ra3WreckHeight(const Object *obj)
{
	const Coord3D *p = obj->getPosition();
	const PathfindLayerEnum layer = obj->getLayer();
	Real floorZ = TheTerrainLogic->getLayerHeight(p->x, p->y, layer);
	Real waterZ;
	if (layer == LAYER_GROUND && TheTerrainLogic->isUnderwater(p->x, p->y, &waterZ) && waterZ > floorZ)
		floorZ = waterZ;
	return p->z - floorZ;
}
}

//-------------------------------------------------------------------------------------------------
void RA3ShipSlowDeathBehaviorModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	RA3SlowDeathBehaviorModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "RA3ShipSlowDeath",     INI::parseReal, nullptr, offsetof(RA3ShipSlowDeathBehaviorModuleData, m_shipSeconds) },
		{ "RA3WreckDetonate",     INI::parseReal, nullptr, offsetof(RA3ShipSlowDeathBehaviorModuleData, m_wreckDetonate) },
		{ "RA3WreckFallAccel",    INI::parseReal, nullptr, offsetof(RA3ShipSlowDeathBehaviorModuleData, m_wreckFallAccel) },
		{ "RA3WreckFallTerminal", INI::parseReal, nullptr, offsetof(RA3ShipSlowDeathBehaviorModuleData, m_wreckFallTerminal) },
		{ "RA3WreckFallDamping",  INI::parseReal, nullptr, offsetof(RA3ShipSlowDeathBehaviorModuleData, m_wreckFallDamping) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3ShipSlowDeathBehavior::RA3ShipSlowDeathBehavior(Thing *thing, const ModuleData *moduleData)
	: RA3SlowDeathBehavior(thing, moduleData)
{
	if (ra3ShipOn())
	{
		m_shipPending = TRUE;
		setWakeFrame(getObject(), UPDATE_SLEEP(1));
	}
}

//-------------------------------------------------------------------------------------------------
RA3ShipSlowDeathBehavior::~RA3ShipSlowDeathBehavior()
{
}

//-------------------------------------------------------------------------------------------------
Bool RA3ShipSlowDeathBehavior::ra3ShipOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_SHIP_SLOWDEATH_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/** (7D1DE0, E1) a slow death that turns over: a quarter turn about two axes in its time (a second without one), each way by
	* chance, the first axis first. Begun again: the two chances are taken again (CSE_RA3_WRECK_REDRAW_OLD=1: not) */
void RA3ShipSlowDeathBehavior::beginSlowDeath(const DamageInfo *damageInfo)
{
	const Bool again = isSlowDeathActivated();
	if (!again)
		RA3SlowDeathBehavior::beginSlowDeath(damageInfo);
	if (!isSlowDeathActivated() || !ra3ShipOn() || (again && !ra3WreckRedrawOn()))
		return;
	const Real seconds = getRA3ShipSlowDeathBehaviorModuleData()->m_shipSeconds;
	const Real frames = (Real)(15.0 * (double)(seconds > 0.0f ? seconds : 1.0f));
	const Real rate = (Real)(3.1415927 / (double)frames) * 0.5f;
	for (Real &axis : m_shipRate)
		axis = GameLogicRandomValue(0, 1) == 1 ? -0.0f - rate : rate;
	if (!again)
		setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
	else if (ra3WreckLog())
		fprintf(stderr, "[ra3ability] frame %u %s %u: begun again: its two turn signs drawn again (WRECK_REDRAW)\n",
			TheGameLogic->getFrame(), getObject()->getTemplate()->getName().str(), (unsigned)getObject()->getID());
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3ShipSlowDeathBehavior::update()
{
	const RA3ShipSlowDeathBehaviorModuleData *d = getRA3ShipSlowDeathBehaviorModuleData();
	if (m_wreckDue)
	{
		m_wreckDue = FALSE;
		Object *wreck = getObject();
		if (ra3WreckDetonateOn() && !wreck->isEffectivelyDead())
		{
			if (ra3WreckLog())
				fprintf(stderr, "[ra3ability] frame %u %s %u: the wreck goes off (WRECK_DETONATE), %.2f above the ground\n",
					TheGameLogic->getFrame(), wreck->getTemplate()->getName().str(), (unsigned)wreck->getID(), ra3WreckHeight(wreck));
			wreck->kill(DAMAGE_UNRESISTABLE, DEATH_DETONATED);
		}
	}
	if (m_shipPending)
	{
		m_shipPending = FALSE;
		if (!ra3ShipOn())
			return UPDATE_SLEEP_FOREVER;
		DamageInfo damage;
		damage.in.m_damageType = DAMAGE_UNRESISTABLE;
		damage.in.m_deathType = DEATH_NORMAL;
		damage.in.m_sourceID = INVALID_ID;
		damage.in.m_kill = TRUE;
		onDie(&damage);
	}
	if (!m_wreckDue && d->m_wreckDetonate >= 0.0f && !getObject()->isEffectivelyDead() &&
	    ra3WreckDetonateOn() && ra3WreckHeight(getObject()) <= d->m_wreckDetonate)
		m_wreckDue = TRUE;
	if (m_fallArmed && !m_wreckDue && !getObject()->isEffectivelyDead() && ra3WreckFallOn())
		wreckFallStep();
	if (!isSlowDeathActivated())
		return UPDATE_SLEEP_FOREVER;
	// (7D1EB0, E1) the slow death's own step first. CSE_RA3_SHIP_TURN_LAST_OLD=1: after the turn
	if (!RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_SHIP_TURN_LAST_OLD")))
	{
		shipTurn();
		return RA3SlowDeathBehavior::update();
	}
	const UpdateSleepTime next = RA3SlowDeathBehavior::update();
	shipTurn();
	return next;
}

//-------------------------------------------------------------------------------------------------
void RA3ShipSlowDeathBehavior::shipTurn()
{
	Object *obj = getObject();
	Matrix3D mx = *obj->getTransformMatrix();
	const Real c1 = DETMATH_cosf(m_shipRate[0]), s1 = DETMATH_sinf(m_shipRate[0]);
	for (Int k = 0; k < 3; ++k)
	{
		const Real r1 = mx[1][k], r2 = mx[2][k];
		mx[1][k] = r1 * c1 - r2 * s1;
		mx[2][k] = r2 * c1 + s1 * r1;
	}
	const Real c2 = DETMATH_cosf(m_shipRate[1]), s2 = DETMATH_sinf(m_shipRate[1]);
	for (Int k = 0; k < 3; ++k)
	{
		const Real r0 = mx[0][k], r1 = mx[1][k];
		mx[0][k] = c2 * r0 - r1 * s2;
		mx[1][k] = r1 * c2 + s2 * r0;
	}
	obj->setTransformMatrix(&mx);
}

//-------------------------------------------------------------------------------------------------
/** (6EA600, E1: MoveToGroundMovement's step) faster by Acceleration up to TerminalVelocity; a frame of what it was thrown with,
	* which then loses ForwardVelocityDamping and ends under 0.01; down by its speed */
void RA3ShipSlowDeathBehavior::wreckFallStep()
{
	const RA3ShipSlowDeathBehaviorModuleData *d = getRA3ShipSlowDeathBehaviorModuleData();
	if (d->m_wreckFallAccel < 0.0f || d->m_wreckFallTerminal < 0.0f)
		return;
	const Real least = 0.0001f;	// (squared)
	const auto still = [this, least]() { return m_fallVelX * m_fallVelX + m_fallVelY * m_fallVelY < least; };
	const Bool ends = RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_WRECK_STOP_OLD"));
	Object *obj = getObject();
	Coord3D to = *obj->getPosition();
	m_fallSpeed = min(m_fallSpeed + d->m_wreckFallAccel, d->m_wreckFallTerminal);
	if (!ends || !still())
	{
		to.x += m_fallVelX;
		to.y += m_fallVelY;
		if (d->m_wreckFallDamping > 0.0f)
		{
			m_fallVelX *= 1.0f - d->m_wreckFallDamping;
			m_fallVelY *= 1.0f - d->m_wreckFallDamping;
		}
		if (ends && still())
			m_fallVelX = m_fallVelY = 0.0f;
	}
	to.z -= m_fallSpeed;
	obj->setPosition(&to);
	if (ra3WreckLog())
		fprintf(stderr, "[ra3ability] frame %u %s %u: falls %.3f to %.2f %.2f %.2f, sideways %.3f %.3f (WRECK_FALL)\n",
			TheGameLogic->getFrame(), obj->getTemplate()->getName().str(), (unsigned)obj->getID(),
			m_fallSpeed, to.x, to.y, to.z, m_fallVelX, m_fallVelY);
}

//-------------------------------------------------------------------------------------------------
void RA3ShipSlowDeathBehavior::ra3WreckInherit(Object *wreck, const Object *source, Real velocityScale)
{
	if (wreck == nullptr || source == nullptr || !ra3WreckFallOn())
		return;
	static const NameKeyType key = NAMEKEY("RA3ShipSlowDeathBehavior");
	RA3ShipSlowDeathBehavior *sd = static_cast<RA3ShipSlowDeathBehavior *>(wreck->findUpdateModule(key));
	if (sd == nullptr)
		return;
	const RA3ShipSlowDeathBehaviorModuleData *d = sd->getRA3ShipSlowDeathBehaviorModuleData();
	if (d->m_wreckDetonate < 0.0f || d->m_wreckFallAccel < 0.0f)
		return;
	// (7BF320, 777400, 7BB7D0, E1) VelocityScale times the speed its maker goes at (its locomotor's +56), 0.1 when that is nothing, along its
	// front. (Its part up or down is not kept: a Kirov flies level.) CSE_RA3_WRECK_SPEED_OLD=1: the speed its maker could go at
	const Bool goesAt = RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_WRECK_SPEED_OLD"));
	Real speed = 0.0f;
	if (goesAt)
		speed = velocityScale * RA3PhysicsBehavior::ra3CarrierSpeed(source);
	else if (const AIUpdateInterface *ai = source->getAIUpdateInterface())
		speed = ai->getCurLocomotorSpeed();
	if (speed == 0.0f)
		speed = 0.1f;
	const Coord3D front = goesAt ? RA3PhysicsBehavior::ra3Facing(source) : *source->getUnitDirectionVector2D();
	const Coord3D *dir = &front;
	sd->m_fallArmed = TRUE;
	sd->m_fallSpeed = 0.0f;
	sd->m_fallVelX = dir->x * speed;
	sd->m_fallVelY = dir->y * speed;
	if (ra3WreckLog())
		fprintf(stderr, "[ra3ability] frame %u %s %u: handed its maker %u's speed %.3f: sideways %.3f %.3f (WRECK_FALL)\n",
			TheGameLogic->getFrame(), wreck->getTemplate()->getName().str(), (unsigned)wreck->getID(),
			(unsigned)source->getID(), speed, sd->m_fallVelX, sd->m_fallVelY);
}

//-------------------------------------------------------------------------------------------------
void RA3ShipSlowDeathBehavior::crc(Xfer *xfer)
{
	RA3SlowDeathBehavior::crc(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3ShipSlowDeathBehavior::xfer(Xfer *xfer)
{
	XferVersion currentVersion = (XferVersion)((xfer->getXferMode() == XFER_LOAD || ra3WreckFallOn()) ? 3 :
	                                           (ra3WreckDetonateOn() ? 2 : 1));
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	RA3SlowDeathBehavior::xfer(xfer);
	xfer->xferBool(&m_shipPending);
	xfer->xferReal(&m_shipRate[0]);
	xfer->xferReal(&m_shipRate[1]);
	if (version >= 2)
		xfer->xferBool(&m_wreckDue);
	if (version >= 3)
	{
		xfer->xferBool(&m_fallArmed);
		xfer->xferReal(&m_fallSpeed);
		xfer->xferReal(&m_fallVelX);
		xfer->xferReal(&m_fallVelY);
	}
}

//-------------------------------------------------------------------------------------------------
void RA3ShipSlowDeathBehavior::loadPostProcess()
{
	RA3SlowDeathBehavior::loadPostProcess();
}
