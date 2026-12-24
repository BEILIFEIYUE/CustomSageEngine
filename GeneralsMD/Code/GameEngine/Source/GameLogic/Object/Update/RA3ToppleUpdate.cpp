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
// RA3ToppleUpdate.cpp -- 1:1 Red Alert 3 module for ToppleUpdate.xsd
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/RandomValue.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameClient/RA3FXList/SageFXList.h"
#include "GameClient/Module/SwayClientUpdate.h"
#include "GameLogic/AI.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/Damage.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/RA3ToppleUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/ScriptEngine.h"
#include "WWMath/DetMath.h"

namespace
{
const Real ANGULAR_LIMIT = PI / 2 - PI / 64;

Real angleClosestTo(Real a1, Real a2, Real desired)
{
	a1 = normalizeAngle(a1);
	a2 = normalizeAngle(a2);
	return (fabs(stdAngleDiff(desired, a1)) < fabs(stdAngleDiff(desired, a2))) ? a1 : a2;
}

Bool ra3ToppleParityOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_TOPPLE_UPDATE_PARITY_OLD");
	return TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(old && old[0] == '1');
}

void deathByToppling(Object *obj)
{
	DamageInfo damageInfo;
	damageInfo.in.m_damageType = DAMAGE_UNRESISTABLE;
	damageInfo.in.m_deathType = DEATH_TOPPLED;
	damageInfo.in.m_sourceID = INVALID_ID;
	damageInfo.in.m_amount = HUGE_DAMAGE_AMOUNT;
	obj->attemptDamage(&damageInfo);
}
} // namespace

//-------------------------------------------------------------------------------------------------
RA3ToppleUpdateModuleData::RA3ToppleUpdateModuleData()
{
	const Real START_VELOCITY_PERCENT = 0.2f;
	const Real START_ACCEL_PERCENT = 0.01f;
	const Real VELOCITY_BOUNCE_PERCENT = 0.3f;
	m_toppleFX = nullptr;
	m_bounceFX = nullptr;
	m_stumpName.clear();
	m_killWhenToppled = true;
	m_killWhenStartToppled = false;
	m_killStumpWhenToppled = false;
	m_toppleLeftOrRightOnly = false;
	m_reorientToppledRubble = false;
	m_initialVelocityPercent = START_VELOCITY_PERCENT;
	m_initialAccelPercent = START_ACCEL_PERCENT;
	m_bounceVelocityPercent = VELOCITY_BOUNCE_PERCENT;
}

//-------------------------------------------------------------------------------------------------
void RA3ToppleUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);

	static const FieldParse dataFieldParse[] =
	{
		{ "ToppleFX", SageFXListStore::parseRA3FXList, nullptr, offsetof(RA3ToppleUpdateModuleData, m_toppleFX) },
		{ "BounceFX", SageFXListStore::parseRA3FXList, nullptr, offsetof(RA3ToppleUpdateModuleData, m_bounceFX) },
		{ "StumpName", INI::parseAsciiString, nullptr, offsetof(RA3ToppleUpdateModuleData, m_stumpName) },
		{ "KillWhenStartToppling", INI::parseBool, nullptr, offsetof(RA3ToppleUpdateModuleData, m_killWhenStartToppled) },
		{ "KillWhenFinishedToppling", INI::parseBool, nullptr, offsetof(RA3ToppleUpdateModuleData, m_killWhenToppled) },
		{ "KillStumpWhenToppled", INI::parseBool, nullptr, offsetof(RA3ToppleUpdateModuleData, m_killStumpWhenToppled) },
		{ "ToppleLeftOrRightOnly", INI::parseBool, nullptr, offsetof(RA3ToppleUpdateModuleData, m_toppleLeftOrRightOnly) },
		{ "ReorientToppledRubble", INI::parseBool, nullptr, offsetof(RA3ToppleUpdateModuleData, m_reorientToppledRubble) },
		{ "InitialVelocityPercent", INI::parsePercentToReal, nullptr, offsetof(RA3ToppleUpdateModuleData, m_initialVelocityPercent) },
		{ "InitialAccelPercent", INI::parsePercentToReal, nullptr, offsetof(RA3ToppleUpdateModuleData, m_initialAccelPercent) },
		{ "BounceVelocityPercent", INI::parsePercentToReal, nullptr, offsetof(RA3ToppleUpdateModuleData, m_bounceVelocityPercent) },
		{ "KillWhenStartToppled", INI::parseBool, nullptr, offsetof(RA3ToppleUpdateModuleData, m_killWhenStartToppled) },
		{ "KillWhenToppled", INI::parseBool, nullptr, offsetof(RA3ToppleUpdateModuleData, m_killWhenToppled) },
		{ "RA3MinimumToppleSpeed", INI::parseReal, nullptr, offsetof(RA3ToppleUpdateModuleData, m_minimumToppleSpeed) },
		{ "RA3CrushEqualLevelProps", INI::parseBool, nullptr, offsetof(RA3ToppleUpdateModuleData, m_crushEqualLevelProps) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3ToppleUpdate *RA3ToppleUpdate::of(Object *obj)
{
	static const NameKeyType key = NAMEKEY("RA3ToppleUpdate");
	return obj ? static_cast<RA3ToppleUpdate *>(obj->findUpdateModule(key)) : nullptr;
}

//-------------------------------------------------------------------------------------------------
RA3ToppleUpdate::RA3ToppleUpdate(Thing *thing, const ModuleData *moduleData) : UpdateModule(thing, moduleData)
{
	m_angleDeltaX = 0.0f;
	m_doBounceFX = FALSE;
	m_numAngleDeltaX = 0;
	m_angularVelocity = 0;
	m_angularAccumulation = 0;
	m_angularAcceleration = 0;
	m_toppleDirection.x = 0;
	m_toppleDirection.y = 0;
	m_toppleDirection.z = 0;
	m_toppleState = TOPPLE_UPRIGHT;
	m_options = TOPPLE_OPTIONS_NONE;
	m_stumpID = INVALID_ID;
	setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
}

//-------------------------------------------------------------------------------------------------
RA3ToppleUpdate::~RA3ToppleUpdate()
{
}

//-------------------------------------------------------------------------------------------------
void RA3ToppleUpdate::applyTopplingForce(const Coord3D *toppleDirection, Real toppleSpeed, UnsignedInt options)
{
	if (getObject()->isEffectivelyDead())
		return;

	setWakeFrame(getObject(), UPDATE_SLEEP_NONE);

	const RA3ToppleUpdateModuleData *d = getRA3ToppleUpdateModuleData();

	if (d->m_killWhenStartToppled)
	{
		setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
		getObject()->kill();
		return;
	}

	if (ra3ToppleParityOn())
	{
		m_bounceReduction = 0.0f;
		if (toppleSpeed < d->m_minimumToppleSpeed)
			toppleSpeed = d->m_minimumToppleSpeed;
		if (!d->m_toppleLeftOrRightOnly && !getObject()->isKindOf(KINDOF_PROP) && TheAI && TheAI->pathfinder())
			TheAI->pathfinder()->removeObjectFromPathfindMap(getObject());
	}

	m_toppleDirection = *toppleDirection;
	m_toppleDirection.normalize();
	TheScriptEngine->adjustToppleDirection(getObject(), &m_toppleDirection);

	m_angularVelocity = toppleSpeed * d->m_initialVelocityPercent;
	m_angularAcceleration = toppleSpeed * d->m_initialAccelPercent;
	m_toppleState = TOPPLE_FALLING;
	m_options = options;

	Drawable *draw = getObject()->getDrawable();
	static NameKeyType nameKeySwayUpdate = NAMEKEY("SwayClientUpdate");
	if (draw)
	{
		ClientUpdateModule **clientModules = draw->getClientUpdateModules();
		if (clientModules)
		{
			while (*clientModules)
			{
				if ((*clientModules)->getModuleNameKey() == nameKeySwayUpdate)
					(*reinterpret_cast<SwayClientUpdate **>(clientModules))->stopSway();
				++clientModules;
			}
		}
	}

	Real curAngleX = normalizeAngle(getObject()->getOrientation());
	Real toppleAngle = normalizeAngle(DETMATH_atan2(m_toppleDirection.y, m_toppleDirection.x));
	if (d->m_toppleLeftOrRightOnly)
	{
		toppleAngle = angleClosestTo(curAngleX + PI / 2, curAngleX - PI / 2, toppleAngle);
		m_toppleDirection.x = Cos(toppleAngle);
		m_toppleDirection.y = Sin(toppleAngle);
		TheAI->pathfinder()->removeObjectFromPathfindMap(getObject());
	}
	Real desiredAngleX = angleClosestTo(toppleAngle + PI / 2, toppleAngle - PI / 2, curAngleX);
	m_numAngleDeltaX = REAL_TO_INT_FLOOR(ANGULAR_LIMIT / (m_angularVelocity * 2));
	if (m_numAngleDeltaX < 1)
		m_numAngleDeltaX = 1;
	m_angleDeltaX = (desiredAngleX - curAngleX) / m_numAngleDeltaX;

	if (draw)
		draw->setModelConditionState(MODELCONDITION_TOPPLED);
	SageFXList::doFXObj(d->m_toppleFX, getObject());

	if (!d->m_stumpName.isEmpty())
	{
		const ThingTemplate *ttn = TheThingFactory->findTemplate(d->m_stumpName);
		Object *stump = TheThingFactory->newObject(ttn, nullptr);
		if (stump)
		{
			stump->setPosition(getObject()->getPosition());
			stump->setOrientation(getObject()->getOrientation());
			m_stumpID = stump->getID();

			if (draw && draw->getModelConditionFlags().test(MODELCONDITION_BURNED) == TRUE)
			{
				Drawable *stumpDraw = stump->getDrawable();
				if (stumpDraw)
					stumpDraw->setModelConditionState(MODELCONDITION_BURNED);
			}
		}
	}
}

//-------------------------------------------------------------------------------------------------
Bool RA3ToppleUpdate::isAbleToBeToppled() const
{
	return m_toppleState == TOPPLE_UPRIGHT;
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3ToppleUpdate::update()
{
	DEBUG_ASSERTCRASH(m_toppleState != TOPPLE_UPRIGHT, ("hmm, we should be sleeping here"));
	if ((m_toppleState == TOPPLE_UPRIGHT) || (m_toppleState == TOPPLE_DOWN))
		return UPDATE_SLEEP_FOREVER;

	const RA3ToppleUpdateModuleData *d = getRA3ToppleUpdateModuleData();
	const Real VELOCITY_BOUNCE_LIMIT = 0.01f;
	const Real VELOCITY_BOUNCE_SOUND_LIMIT = 0.03f;

	Object *obj = getObject();
	if (m_numAngleDeltaX)
	{
		Matrix3D xfrm = *obj->getTransformMatrix();
		xfrm.In_Place_Pre_Rotate_Z(m_angleDeltaX);
		obj->setTransformMatrix(&xfrm);
		--m_numAngleDeltaX;
	}

	Real curVelToUse = m_angularVelocity;
	if (m_angularAccumulation + curVelToUse > ANGULAR_LIMIT)
		curVelToUse = ANGULAR_LIMIT - m_angularAccumulation;

	Matrix3D xfrm = *obj->getTransformMatrix();
	xfrm.In_Place_Pre_Rotate_X(-curVelToUse * m_toppleDirection.y);
	xfrm.In_Place_Pre_Rotate_Y(curVelToUse * m_toppleDirection.x);
	obj->setTransformMatrix(&xfrm);

	m_angularAccumulation += curVelToUse;
	if ((m_angularAccumulation >= ANGULAR_LIMIT) && (m_angularVelocity > 0))
	{
		if (ra3ToppleParityOn())
		{
			Real bouncePct = d->m_bounceVelocityPercent - m_bounceReduction;
			if (bouncePct < 0.05f)
				bouncePct = 0.05f;
			m_bounceReduction += 0.025f;
			m_angularVelocity *= -bouncePct;
		}
		else
		{
			m_angularVelocity *= -d->m_bounceVelocityPercent;
		}

		if (BitIsSet(m_options, TOPPLE_OPTIONS_NO_BOUNCE) == TRUE ||
			fabs(m_angularVelocity) < VELOCITY_BOUNCE_LIMIT)
		{
			m_angularVelocity = 0;
			m_toppleState = TOPPLE_DOWN;

			if (d->m_killWhenToppled)
			{
				deathByToppling(obj);
				if (d->m_reorientToppledRubble)
				{
					Vector3 pos;
					pos.X = 0;
					pos.Y = 0;
					pos.Z = obj->getGeometryInfo().getMaxHeightAbovePosition();
					Matrix3D::Transform_Vector(*obj->getTransformMatrix(), pos, &pos);

					Coord3D tmp;
					tmp.x = pos.X;
					tmp.y = pos.Y;
					tmp.z = pos.Z;
					obj->setPosition(&tmp);
					obj->setOrientation(obj->getOrientation());
				}
			}

			if (d->m_killStumpWhenToppled)
			{
				Object *stump = TheGameLogic->findObjectByID(m_stumpID);
				if (stump)
					deathByToppling(stump);
			}
		}
		else if (fabs(m_angularVelocity) >= VELOCITY_BOUNCE_SOUND_LIMIT)
		{
			if (BitIsSet(m_options, TOPPLE_OPTIONS_NO_FX) == FALSE)
				SageFXList::doFXObj(d->m_bounceFX, obj);
		}
	}
	else
	{
		m_angularVelocity += m_angularAcceleration;
	}

	Drawable *draw = obj->getDrawable();
	if (draw)
		draw->setShadowsEnabled(false);

	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
void RA3ToppleUpdate::onCollide(Object *other, const Coord3D * /*loc*/, const Coord3D * /*normal*/)
{
	if (other == nullptr)
		return;

	const RA3ToppleUpdateModuleData *d = getRA3ToppleUpdateModuleData();
	Bool canCrush = (other->getCrusherLevel() > 1);
	if (ra3ToppleParityOn())
	{
		const Int cl = other->getCrusherLevel();
		const Int myCl = getObject()->getCrushableLevel();
		canCrush = (cl > myCl) || (d->m_crushEqualLevelProps && cl > 0 && cl == myCl);
	}
	if (canCrush)
	{
		Coord3D toppleVector = *getObject()->getPosition();
		toppleVector.x -= other->getPosition()->x;
		toppleVector.y -= other->getPosition()->y;
		toppleVector.z = 0;

		Coord3D vel;
		PhysicsBehavior *phys = other->getPhysics();
		if (phys)
			vel = *phys->getVelocity();
		else
			vel.zero();
		getObject()->topple(&toppleVector, vel.length(), TOPPLE_OPTIONS_NONE);
	}
}

//-------------------------------------------------------------------------------------------------
void RA3ToppleUpdate::crc(Xfer *xfer)
{
	UpdateModule::crc(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3ToppleUpdate::xfer(Xfer *xfer)
{
	XferVersion currentVersion = static_cast<XferVersion>((xfer->getXferMode() == XFER_LOAD || ra3ToppleParityOn()) ? 2 : 1);
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);

	UpdateModule::xfer(xfer);
	xfer->xferReal(&m_angularVelocity);
	xfer->xferReal(&m_angularAcceleration);
	xfer->xferCoord3D(&m_toppleDirection);
	xfer->xferUser(&m_toppleState, sizeof(ToppleState));
	xfer->xferReal(&m_angularAccumulation);
	xfer->xferReal(&m_angleDeltaX);
	xfer->xferInt(&m_numAngleDeltaX);
	xfer->xferBool(&m_doBounceFX);
	xfer->xferUnsignedInt(&m_options);
	xfer->xferObjectID(&m_stumpID);

	if (version >= 2)
		xfer->xferReal(&m_bounceReduction);
}

//-------------------------------------------------------------------------------------------------
void RA3ToppleUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
