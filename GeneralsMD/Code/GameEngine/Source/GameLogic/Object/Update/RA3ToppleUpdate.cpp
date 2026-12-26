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
#include "GameLogic/AI.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/Damage.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/RA3PhysicsBehavior.h"
#include "GameLogic/RA3CrushRules.h"
#include "GameLogic/Module/RA3ToppleUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3PartitionManager.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/RA3Object/RA3ProjectedBuildabilityInfo.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/RA3Scripts.h"
#include "WWMath/DetMath.h"

namespace
{
const Real ANGULAR_LIMIT = PI / 2 - PI / 64;

/// (6DB3F0, E1) of two angles the one nearer to a third; the second when both are as near
Real nearerAngle(Real one, Real two, Real to)
{
	one = normalizeAngle(one);
	two = normalizeAngle(two);
	const Real offOne = fabs(stdAngleDiff(to, one)), offTwo = fabs(stdAngleDiff(to, two));
	return offOne < offTwo ? one : two;
}

Bool ra3ToppleParityOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_TOPPLE_UPDATE_PARITY_OLD");
	return TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(old && old[0] == '1');
}

/// (7AC690, E1) dead by the fall: a TOPPLED death that nothing resists and nobody made
void toppledDeath(Object *obj)
{
	DamageInfo fall;
	fall.in.m_sourceID = INVALID_ID;
	fall.in.m_damageType = DAMAGE_UNRESISTABLE;
	fall.in.m_deathType = DEATH_TOPPLED;
	fall.in.m_amount = HUGE_DAMAGE_AMOUNT;
	fall.in.m_kill = RA3ObjectExtension::isNew(GGC_LOGIC_ENV("GGC_RA3_TOPPLE_KILL_OLD"));	// (+129 of the record, E2)
	obj->attemptDamage(&fall);
}

/// (7AC320 sets it, 7BC990 takes it off, E1)
void showToppling(Object *obj, Bool on)
{
	if (RA3ObjectExtension::isNew(GGC_LOGIC_ENV("GGC_RA3_TOPPLING_OLD")))
		RA3WeaponStatuses::set(obj, "TOPPLING", on);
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
/** (7AE580, 7AC320, E1) it begins to fall: off the path grid; dead at once with KillWhenStartToppled; else how fast and which
	* way, how it turns to lie across that way while it falls, its look, its effect and its stump */
void RA3ToppleUpdate::applyTopplingForce(const Coord3D *toppleDirection, Real toppleSpeed, UnsignedInt options)
{
	Object *obj = getObject();
	const RA3ToppleUpdateModuleData *d = getRA3ToppleUpdateModuleData();
	const Bool parity = ra3ToppleParityOn();
	const Bool gridFirst = RA3ObjectExtension::isNew(GGC_LOGIC_ENV("GGC_RA3_TOPPLE_GRID_OLD"));
	Pathfinder *grid = TheAI ? TheAI->pathfinder() : nullptr;
	if (gridFirst && grid && !RA3BuildabilityGrid::keepsClassifiedWhenDead(obj))
		grid->removeObjectFromPathfindMap(obj);
	if (obj->isEffectivelyDead())		// (7AC320; off the grid it is by then, 7AE580)
		return;
	if (d->m_killWhenStartToppled)
	{
		setWakeFrame(obj, UPDATE_SLEEP_FOREVER);
		obj->kill();
		return;
	}
	setWakeFrame(obj, UPDATE_SLEEP_NONE);
	if (parity)
	{
		m_bounceReduction = 0.0f;
		toppleSpeed = max(toppleSpeed, d->m_minimumToppleSpeed);
		if (!gridFirst && grid && !d->m_toppleLeftOrRightOnly && !obj->isKindOf(KINDOF_PROP))
			grid->removeObjectFromPathfindMap(obj);
	}

	m_options = options;
	m_toppleState = TOPPLE_FALLING;
	m_angularVelocity = d->m_initialVelocityPercent * toppleSpeed;
	m_angularAcceleration = d->m_initialAccelPercent * toppleSpeed;
	m_toppleDirection = *toppleDirection;
	m_toppleDirection.normalize();
	if (RA3Scripts::ownsTeamScripts())
		RA3Scripts::turnToppling(*obj, m_toppleDirection);
	else
		TheScriptEngine->adjustToppleDirection(obj, &m_toppleDirection);

	const Real facing = normalizeAngle(obj->getOrientation());
	Real way = normalizeAngle(DETMATH_atan2(m_toppleDirection.y, m_toppleDirection.x));
	if (d->m_toppleLeftOrRightOnly)
	{
		way = nearerAngle(facing + PI / 2, facing - PI / 2, way);
		m_toppleDirection.x = Cos(way);
		m_toppleDirection.y = Sin(way);
		if (grid)
			grid->removeObjectFromPathfindMap(obj);
	}
	const Real across = nearerAngle(way + PI / 2, way - PI / 2, facing);
	m_numAngleDeltaX = max(1, (Int)REAL_TO_INT_FLOOR(ANGULAR_LIMIT / (m_angularVelocity * 2)));
	m_angleDeltaX = (across - facing) / m_numAngleDeltaX;

	if (RA3PartitionManager *partition = RA3PartitionManager::get())
		partition->touchesNothing(obj);		// (7AC320 -> 998670)
	Drawable *draw = obj->getDrawable();
	if (draw)
		draw->setModelConditionState(MODELCONDITION_TOPPLED);
	showToppling(obj, TRUE);
	SageFXList::doFXObj(d->m_toppleFX, obj);

	Object *stump = d->m_stumpName.isEmpty() ? nullptr : TheThingFactory->newObject(TheThingFactory->findTemplate(d->m_stumpName), nullptr);
	if (!stump)
		return;
	m_stumpID = stump->getID();
	stump->setPosition(obj->getPosition());
	stump->setOrientation(obj->getOrientation());
	Drawable *left = stump->getDrawable();
	if (left && draw && draw->getModelConditionFlags().test(MODELCONDITION_BURNED))
		left->setModelConditionState(MODELCONDITION_BURNED);
}

//-------------------------------------------------------------------------------------------------
/** (7BC990, E1) it lies: dead with KillWhenToppled, its place then where its top is with ReorientToppledRubble; its stump dead
	* with KillStumpWhenToppled */
void RA3ToppleUpdate::layDown()
{
	const RA3ToppleUpdateModuleData *d = getRA3ToppleUpdateModuleData();
	Object *obj = getObject();
	m_angularVelocity = 0;
	m_toppleState = TOPPLE_DOWN;
	showToppling(obj, FALSE);
	if (d->m_killWhenToppled)
	{
		toppledDeath(obj);
		if (d->m_reorientToppledRubble)
		{
			Vector3 top(0, 0, obj->getGeometryInfo().getMaxHeightAbovePosition());
			Matrix3D::Transform_Vector(*obj->getTransformMatrix(), top, &top);
			Coord3D there;
			there.set(top.X, top.Y, top.Z);
			obj->setPosition(&there);
			obj->setOrientation(obj->getOrientation());
		}
	}
	Object *stump = d->m_killStumpWhenToppled ? TheGameLogic->findObjectByID(m_stumpID) : nullptr;
	if (stump)
		toppledDeath(stump);
}

//-------------------------------------------------------------------------------------------------
/** (7BC990, E1) at the ground: back up by BounceVelocityPercent, 2.5% less at each bounce and 5% at least; it lies when that is
	* slower than 0.01 or it may not bounce, and sounds when it is 0.03 or more */
void RA3ToppleUpdate::hitGround()
{
	const RA3ToppleUpdateModuleData *d = getRA3ToppleUpdateModuleData();
	Real back = d->m_bounceVelocityPercent;
	if (ra3ToppleParityOn())
	{
		back = max(back - m_bounceReduction, 0.05f);
		m_bounceReduction += 0.025f;
	}
	m_angularVelocity *= -back;
	const Real speed = fabs(m_angularVelocity);
	if (speed < 0.01f || BitIsSet(m_options, TOPPLE_OPTIONS_NO_BOUNCE))
		layDown();
	else if (speed >= 0.03f && !BitIsSet(m_options, TOPPLE_OPTIONS_NO_FX))
		SageFXList::doFXObj(d->m_bounceFX, getObject());
}

//-------------------------------------------------------------------------------------------------
Bool RA3ToppleUpdate::isAbleToBeToppled() const
{
	return m_toppleState == TOPPLE_UPRIGHT;
}

//-------------------------------------------------------------------------------------------------
/** (7BC990, E1) a frame of its fall: a step of its turn, a step of its lean, never past the ground; faster, or the bounce */
UpdateSleepTime RA3ToppleUpdate::update()
{
	if (m_toppleState != TOPPLE_FALLING)
		return UPDATE_SLEEP_FOREVER;
	Object *obj = getObject();
	if (m_numAngleDeltaX)
	{
		Matrix3D turned = *obj->getTransformMatrix();
		turned.In_Place_Pre_Rotate_Z(m_angleDeltaX);
		obj->setTransformMatrix(&turned);
		--m_numAngleDeltaX;
	}
	Real step = m_angularVelocity;
	if (m_angularAccumulation + step > ANGULAR_LIMIT)
		step = ANGULAR_LIMIT - m_angularAccumulation;
	Matrix3D leant = *obj->getTransformMatrix();
	leant.In_Place_Pre_Rotate_X(-step * m_toppleDirection.y);
	leant.In_Place_Pre_Rotate_Y(step * m_toppleDirection.x);
	obj->setTransformMatrix(&leant);
	m_angularAccumulation += step;

	if (m_angularVelocity > 0 && m_angularAccumulation >= ANGULAR_LIMIT)
		hitGround();
	else
		m_angularVelocity += m_angularAcceleration;
	if (Drawable *draw = obj->getDrawable())
		draw->setShadowsEnabled(false);
	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
/// (7BCC70, 6FB430, E1) whether what runs into it topples it: a crusher of a higher level; one of its own level too, unless it
/// is a CRUSHABLE_OBSTACLE. That one, a SIMPLE_OBJECT_PROP, needs the crusher's CrushEqualLevelProps, and, where the crusher has
/// an AI, a locomotor set that goes over CRUSHABLE_OBSTACLE (its surfaces, AI+528, bit 9)
static Bool topples(const Object *other, const Object *me, const RA3ToppleUpdateModuleData *d)
{
	const Int level = other->getCrusherLevel(), mine = me->getCrushableLevel();
	if (!ra3ToppleParityOn())
		return level > 1;
	if (level != mine)
		return level > mine;
	if (RA3ObjectExtension::isNew(GGC_LOGIC_ENV("GGC_RA3_TOPPLE_LEVEL_OLD")) &&
	    !RA3GameObjectTemplate::of(me->getTemplate()).hasKindOfExtra(RA3GameObjectTemplate::RA3_KIND_CRUSHABLE_OBSTACLE))
		return TRUE;
	if (!RA3ObjectExtension::isNew(GGC_LOGIC_ENV("GGC_RA3_TOPPLE_OBSTACLE_OLD")))
		return d->m_crushEqualLevelProps && level > 0;
	if (!RA3Crush::crushesEqualLevelProps(other) ||
	    !RA3GameObjectTemplate::of(me->getTemplate()).hasKindOfExtra(RA3GameObjectTemplate::RA3_KIND_SIMPLE_OBJECT_PROP))
		return FALSE;
	const RA3AIUpdateInterface *ai = other->getAI() ? RA3AIUpdateInterface::fromAI(other->getAI()) : nullptr;
	return !ai || (ai->getRA3LocomotorSet().getValidRA3Surfaces() & (1u << 9)) != 0;
}

//-------------------------------------------------------------------------------------------------
/** (7BCC70, E1) away from what runs into it, as fast as that one's locomotor goes, or the one's that carries it */
void RA3ToppleUpdate::onCollide(Object *other, const Coord3D * /*loc*/, const Coord3D * /*normal*/)
{
	Object *me = getObject();
	if (!other || !topples(other, me, getRA3ToppleUpdateModuleData()))
		return;
	const Coord3D *at = me->getPosition(), *from = other->getPosition();
	Coord3D away;
	away.set(at->x - from->x, at->y - from->y, 0);
	Real speed = 0.0f;
	if (RA3ObjectExtension::isNew(GGC_LOGIC_ENV("GGC_RA3_TOPPLE_SPEED_OLD")))
	{
		speed = RA3PhysicsBehavior::ra3CarrierSpeed(other);
		if (speed <= 0.0f)
			speed = RA3PhysicsBehavior::ra3CarrierSpeed(other->getContainedBy());
	}
	else if (PhysicsBehavior *physics = other->getPhysics())
		speed = physics->getVelocity()->length();
	me->topple(&away, speed, TOPPLE_OPTIONS_NONE);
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
