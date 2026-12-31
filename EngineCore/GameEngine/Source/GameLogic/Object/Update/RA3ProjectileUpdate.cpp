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

// FILE: RA3ProjectileUpdate.cpp
// Standalone Red Alert 3 / Uprising ProjectileUpdate module (ProjectileUpdate.xsd).

#include "PreRTS.h"

#include "Common/BezierSegment.h"
#include "Common/GameCommon.h"
#include "Common/GameState.h"
#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "Common/CustomSageRules.h"
#include "Common/Player.h"
#include "Common/RandomValue.h"
#include "Common/SageAssetManager.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameClient/RA3FXList/SageFXList.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/RA3EncloseUpdate.h"
#include "GameLogic/Module/RA3FXListBehavior.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/RA3MagneticEffectUpdate.h"
#include "GameLogic/Module/RA3ProjectileUpdate.h"
#include "Common/SageGame.h"
#include "GameLogic/RA3ContactManager.h"
#include "GameLogic/Module/RA3ShieldSphereUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/WeaponEffect.h"
#include "WWMath/DetMath.h"
#include "GameLogic/RA3Weapon/RA3Weapon.h"
#include "GameLogic/RA3Weapon/RA3WeaponSet.h"
#include "GameLogic/RA3Weapon/RA3WeaponTemplate.h"
#include "GameLogic/RA3Object/RA3GeometryInfo.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"

#define DEFAULT_RA3_PROJ_MAX_LIFESPAN ((Int)(10 * LOGICFRAMES_PER_SECOND))

//-------------------------------------------------------------------------------------------------
RA3ProjectileUpdateModuleData::RA3ProjectileUpdateModuleData()
{
	m_maxLifespan = DEFAULT_RA3_PROJ_MAX_LIFESPAN;
	m_flightPathAdjustDistPerFrame = 1000.0f * SECONDS_PER_LOGICFRAME_REAL;
}

//-------------------------------------------------------------------------------------------------
void RA3ProjectileUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);

	static const FieldParse dataFieldParse[] =
	{
		{ "StateMachine", INI::parseInt, nullptr, offsetof( RA3ProjectileUpdateModuleData, m_stateMachine ) },
		{ "MinDetonationHeight", INI::parseReal, nullptr, offsetof( RA3ProjectileUpdateModuleData, m_minDetonationHeight ) },
		{ "MinTargetDistance", INI::parseReal, nullptr, offsetof( RA3ProjectileUpdateModuleData, m_minTargetDistance ) },
		{ "LaunchAtTargetPos", INI::parseBool, nullptr, offsetof( RA3ProjectileUpdateModuleData, m_launchAtTargetPos ) },

		{ "BombFall", INI::parseBool, nullptr, offsetof( RA3ProjectileUpdateModuleData, m_bombFall ) },
		{ "BombInitialSpeed", INI::parseReal, nullptr, offsetof( RA3ProjectileUpdateModuleData, m_bombInitialSpeed ) },
		{ "BombAccel", INI::parseReal, nullptr, offsetof( RA3ProjectileUpdateModuleData, m_bombAccel ) },
		{ "BombTerminal", INI::parseReal, nullptr, offsetof( RA3ProjectileUpdateModuleData, m_bombTerminal ) },
		{ "BombForwardDamping", INI::parseReal, nullptr, offsetof( RA3ProjectileUpdateModuleData, m_bombForwardDamping ) },
		{ "BombRotSpeed", INI::parseReal, nullptr, offsetof( RA3ProjectileUpdateModuleData, m_bombRotSpeed ) },
		{ "BombTerminalRot", INI::parseReal, nullptr, offsetof( RA3ProjectileUpdateModuleData, m_bombTerminalRot ) },

		{ "StraightLine", INI::parseBool, nullptr, offsetof( RA3ProjectileUpdateModuleData, m_straightLine ) },
		{ "LineMuzzle", INI::parseReal, nullptr, offsetof( RA3ProjectileUpdateModuleData, m_lineMuzzle ) },
		{ "LineAccel", INI::parseReal, nullptr, offsetof( RA3ProjectileUpdateModuleData, m_lineAccel ) },
		{ "LineTerminal", INI::parseReal, nullptr, offsetof( RA3ProjectileUpdateModuleData, m_lineTerminal ) },

		{ "ProjectilePath", INI::parseAsciiString, nullptr, offsetof( RA3ProjectileUpdateModuleData, m_projectilePath ) },
		{ "SplineVelocity", INI::parseReal, nullptr, offsetof( RA3ProjectileUpdateModuleData, m_splineVelocity ) },
		{ "SplineRange", INI::parseReal, nullptr, offsetof( RA3ProjectileUpdateModuleData, m_splineRange ) },
		{ "SplineGravity", INI::parseReal, nullptr, offsetof( RA3ProjectileUpdateModuleData, m_splineGravity ) },

		{ "MaxLifespan", INI::parseDurationUnsignedInt, nullptr, offsetof( RA3ProjectileUpdateModuleData, m_maxLifespan ) },
		{ "TumbleRandomly", INI::parseBool, nullptr, offsetof( RA3ProjectileUpdateModuleData, m_tumbleRandomly ) },
		{ "OrientToFlightPath", INI::parseBool, nullptr, offsetof( RA3ProjectileUpdateModuleData, m_orientToFlightPath ) },
		{ "DetonateCallsKill", INI::parseBool, nullptr, offsetof( RA3ProjectileUpdateModuleData, m_detonateCallsKill ) },
		{ "FirstHeight", INI::parseReal, nullptr, offsetof( RA3ProjectileUpdateModuleData, m_firstHeight ) },
		{ "SecondHeight", INI::parseReal, nullptr, offsetof( RA3ProjectileUpdateModuleData, m_secondHeight ) },
		{ "FirstPercentIndent", INI::parsePercentToReal, nullptr, offsetof( RA3ProjectileUpdateModuleData, m_firstPercentIndent ) },
		{ "SecondPercentIndent", INI::parsePercentToReal, nullptr, offsetof( RA3ProjectileUpdateModuleData, m_secondPercentIndent ) },
		{ "FlightPathAdjustDistPerSecond", INI::parseVelocityReal, nullptr, offsetof( RA3ProjectileUpdateModuleData, m_flightPathAdjustDistPerFrame ) },

		{ nullptr, nullptr, nullptr, 0 }
	};

	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3ProjectileUpdate::RA3ProjectileUpdate(Thing *thing, const ModuleData *moduleData) : UpdateModule(thing, moduleData)
{
	// (7DFCC0, E1) nothing flown yet, asleep till its launch
	if (ownStates())
		setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
	m_localAim.zero();
	m_flightPathStart.zero();
	m_flightPathEnd.zero();
	m_bombPos.zero();
	m_bombTarget.zero();
	m_bombPrev.zero();
	m_launchFrom.zero();
	m_linePrev.zero();
	m_lineNow.zero();
	m_lineStep.zero();
	m_lineGoal.zero();
}

//-------------------------------------------------------------------------------------------------
RA3ProjectileUpdate::~RA3ProjectileUpdate()
{
}

//-------------------------------------------------------------------------------------------------
static Bool logDetonations()
{
	return RA3ProjectileEnd::logOn();
}

static void logDetonation(const Object *projectile, const char *why, const Object *other)
{
	RA3ProjectileEnd::log(projectile, why, other);
}

static Bool ra3LineLog()
{
	static const Bool on = getenv("CSE_RA3_LINE_LOG") != nullptr && getenv("CSE_RA3_LINE_LOG")[0] == '1';
	return on;
}

//-------------------------------------------------------------------------------------------------
RA3ProjectileUpdate *RA3ProjectileUpdate::of(const Object *obj)
{
	if (!obj)
		return nullptr;
	static const NameKeyType key = NAMEKEY("RA3ProjectileUpdate");
	return static_cast<RA3ProjectileUpdate *>(const_cast<Object *>(obj)->findUpdateModule(key));
}

//=================================================================================================
// Red Alert 3's flight (1.12): a state machine, 6EA790 (bombs) or 6EA810 (shells): moving (1), then going off (2)
//=================================================================================================

//-------------------------------------------------------------------------------------------------
Bool RA3ProjectileUpdate::ownStates() const
{
	const Int machine = getRA3ProjectileUpdateModuleData()->m_stateMachine;
	if (!Sage::isRedAlert3Family() || (machine != RA3ProjectileUpdateModuleData::SM_BOMB_PROJECTILE && machine != RA3ProjectileUpdateModuleData::SM_STRAIGHT_LINE_PROJECTILE))
		return FALSE;
	const char *old = CSE_LOGIC_ENV("CSE_RA3_PROJECTILE_STATES_OLD");
	return !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/** 7BB870 (E1): who fired it and at what; at the shooter's bone, LAUNCH_AT_TARGET_POS turned to the place it goes to; its goal that place,
	* else the point the weapon has chosen on its target (6FEDD0), else the target's position: it follows nothing. Its machine starts at
	* once, its first step is the next frame's. (Not here: 73E4D0, it fades in or out of the shroud, drawing only) */
//-------------------------------------------------------------------------------------------------
void RA3ProjectileUpdate::takeOff(const Object *victim, const Coord3D *place, const Object *launcher, WeaponSlotType wslot, Int barrel, const WeaponTemplate *weapon)
{
	Object *obj = getObject();
	m_launcherID = launcher != nullptr ? launcher->getID() : INVALID_ID;
	m_victimID = victim != nullptr ? victim->getID() : INVALID_ID;
	m_detonationWeaponTmpl = weapon;
	m_extraBonusFlags = launcher != nullptr ? launcher->getWeaponBonusCondition() : 0;
	RA3Weapon::positionProjectileForLaunch(obj, launcher, wslot, barrel);	// (7AF7F0)
	if (launcher == nullptr)
		return;
	if (getRA3ProjectileUpdateModuleData()->m_launchAtTargetPos && place != nullptr)
		turnTo(*place);

	Coord3D goal;
	if (victim != nullptr)
	{
		const Weapon *firing = RA3Weapon::ra3FiringNow();
		Coord3D local;
		Bool fixed = FALSE;
		goal = *victim->getPosition();
		if (firing != nullptr && RA3Weapon::orNone(firing).ra3TakeAim(victim, local, fixed))
			ra3ContactLocalToWorld(victim, local, goal);
	}
	else
		goal = place != nullptr ? *place : *obj->getPosition();
	start(goal, *launcher->getPosition());
	if (RA3ShieldSphereUpdate::ra3SweepOn())	// (776A20)
		m_registered = RA3ShieldSphereUpdate::ra3RegisterShot(obj);
}

//-------------------------------------------------------------------------------------------------
/// (999A80) its nose to that place, where it is
//-------------------------------------------------------------------------------------------------
void RA3ProjectileUpdate::turnTo(const Coord3D &place)
{
	Object *obj = getObject();
	const Coord3D &at = *obj->getPosition();
	Vector3 way(place.x - at.x, place.y - at.y, place.z - at.z);
	way.Normalize();
	Matrix3D turned;
	turned.buildTransformMatrix(Vector3(at.x, at.y, at.z), way);
	obj->setTransformMatrix(&turned);
}

//-------------------------------------------------------------------------------------------------
/** its machine enters state 1. A bomb (6EA550, E1) has its InitialSpeed, and when a bridge is over or under it its goal is the deck there
	* (85FE30: the first of them. What it asks after them, 692290, is empty in 1.12: its lists have no writer, E2). A shell (709680, 6EA4A0, E1 + E2) goes the way its nose points, not to its goal, in a whole number of
	* steps for that way, none shorter than MuzzleVelocity */
//-------------------------------------------------------------------------------------------------
void RA3ProjectileUpdate::start(const Coord3D &goal, const Coord3D &from)
{
	const RA3ProjectileUpdateModuleData *d = getRA3ProjectileUpdateModuleData();
	Object *obj = getObject();
	const Coord3D &at = *obj->getPosition();
	m_flightPathStart = at;
	m_flightPathEnd = goal;
	m_launchFrom = from;
	m_birthFrame = TheGameLogic->getFrame();
	m_stage = STAGE_MOVING;
	setWakeFrame(obj, UPDATE_SLEEP_NONE);
	if (d->m_stateMachine == RA3ProjectileUpdateModuleData::SM_BOMB_PROJECTILE)
	{
		m_bombSpeed = d->m_bombInitialSpeed;
		m_bombTurned = 0.0f;
		for (Bridge *bridge = TheTerrainLogic->getFirstBridge(); bridge != nullptr; bridge = bridge->getNext())
		{
			if (!bridge->isPointOnBridge(&at))
				continue;
			m_flightPathEnd.set(at.x, at.y, bridge->getBridgeHeight(&at, nullptr));
			break;
		}
		return;
	}
	Coord3D way = goal;
	way.sub(at);
	const Real length = way.length(), steps = d->m_lineMuzzle != 0.0f ? floorf(length / d->m_lineMuzzle) : 0.0f;
	m_lineSpeed = steps != 0.0f ? length / steps : length;
	Vector3 nose = obj->getTransformMatrix()->Get_X_Vector();
	nose.Normalize();
	m_lineStep.set(nose.X * m_lineSpeed, nose.Y * m_lineSpeed, nose.Z * m_lineSpeed);
}

//-------------------------------------------------------------------------------------------------
/// 6EA3E0 (E1): no further than MinTargetDistance from its goal
//-------------------------------------------------------------------------------------------------
Bool RA3ProjectileUpdate::isAtItsGoal() const
{
	Coord3D way = m_flightPathEnd;
	way.sub(*getObject()->getPosition());
	const Real enough = getRA3ProjectileUpdateModuleData()->m_minTargetDistance;
	return way.lengthSqr() <= enough * enough;
}

//-------------------------------------------------------------------------------------------------
/** 7D3BE0 (E1, E2): a frame of a bomb's fall; TRUE: that was it. It asks before it moves: as low as MinDetonationHeight (709610: over the
	* water, the ground, or its bridge), touching its target (6FBE70), at its goal. Then faster by Acceleration up to TerminalVelocity,
	* straight down (6EA600: what one of the OCL's wrecks has sideways is RA3ShipSlowDeathBehavior's), and its nose down by
	* RotationSpeedPerSecond until TerminalRotation (7B56C0). It ends
	* the frame after it came into a dome it was not dropped in, or out of the one it was (7D3B60: by where it was a frame ago) */
//-------------------------------------------------------------------------------------------------
Bool RA3ProjectileUpdate::fall()
{
	const RA3ProjectileUpdateModuleData *d = getRA3ProjectileUpdateModuleData();
	Object *obj = getObject();
	Coord3D at = *obj->getPosition();
	Real under;
	if (obj->getLayer() > LAYER_GROUND)
		under = TheTerrainLogic->getLayerHeight(at.x, at.y, obj->getLayer());
	else if (!TheTerrainLogic->isUnderwater(at.x, at.y, &under))
		under = TheTerrainLogic->getGroundHeight(at.x, at.y);
	if (d->m_minDetonationHeight >= at.z - under)
		return TRUE;
	const Object *target = TheGameLogic->findObjectByID(m_victimID);
	if ((target != nullptr && RA3ContactManager::meet(target, obj, 0)) || isAtItsGoal() ||
			(RA3EncloseUpdate::zonesOn() && RA3EncloseUpdate::placeInOtherZone(obj, RA3ObjectExtension::poseLast(obj))))
		return TRUE;

	m_bombSpeed = min(m_bombSpeed + d->m_bombAccel, d->m_bombTerminal);
	at.z -= m_bombSpeed;
	Matrix3D turned = *obj->getTransformMatrix();
	if (d->m_bombRotSpeed != 0.0f && m_bombTurned < d->m_bombTerminalRot)
	{
		const Real by = d->m_bombRotSpeed / LOGICFRAMES_PER_SECONDS_REAL;
		m_bombTurned += by;
		turned.Rotate_Y(DETMATH_sinf(by), DETMATH_cosf(by));
	}
	turned.Set_Translation(Vector3(at.x, at.y, at.z));
	obj->setTransformMatrix(&turned);
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/** 7096D0, then its way out of the state 7FDD60 (E1): a frame of a shell's flight; TRUE: that was it. Not before its delay is over
	* (6DAAA0). At its goal it stays; else faster (or slower) by Acceleration up (down) to TerminalVelocity, a step on, and past its goal
	* (behind its nose) that was the last one. It asks neither the ground nor what it flies into */
//-------------------------------------------------------------------------------------------------
Bool RA3ProjectileUpdate::flyOn()
{
	const RA3ProjectileUpdateModuleData *d = getRA3ProjectileUpdateModuleData();
	Object *obj = getObject();
	if (TheGameLogic->getFrame() >= m_holdUntil)
	{
		if (isAtItsGoal())
			return TRUE;
		if (d->m_lineAccel != 0.0f)
		{
			const Real before = m_lineSpeed, faster = before + d->m_lineAccel;
			m_lineSpeed = d->m_lineTerminal < d->m_lineMuzzle ? max(faster, d->m_lineTerminal) : min(faster, d->m_lineTerminal);
			m_lineStep.scale(m_lineSpeed / before);
		}
		Coord3D at = *obj->getPosition();
		at.add(m_lineStep);
		obj->setPosition(&at);
		++m_lineSteps;
		if (ra3LineLog())
			fprintf(stderr, "[ra3line] frame %u %s %u step %u at %.4f %.4f %.4f speed %.6f\n", TheGameLogic->getFrame(),
				obj->getTemplate()->getName().str(), (unsigned)obj->getID(), m_lineSteps, at.x, at.y, at.z, m_lineSpeed);
	}
	const Coord3D &at = *obj->getPosition();
	const Vector3 nose = obj->getTransformMatrix()->Get_X_Vector();
	return nose.Z * (m_flightPathEnd.z - at.z) + nose.Y * (m_flightPathEnd.y - at.y) + nose.X * (m_flightPathEnd.x - at.x) < 0.0f;
}

//-------------------------------------------------------------------------------------------------
/** 6DAB20 (E1): its machine, a frame. It goes off the frame after its flight is over (6EA390) */
//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3ProjectileUpdate::statesUpdate()
{
	if (m_stage == STAGE_NONE || m_captured)	// (6F4D90: a black hole armor has it)
		return UPDATE_SLEEP_FOREVER;
	if (m_stage == STAGE_OVER)
		goOff("its flight over", nullptr);
	else if (getRA3ProjectileUpdateModuleData()->m_stateMachine == RA3ProjectileUpdateModuleData::SM_BOMB_PROJECTILE ? fall() : flyOn())
		m_stage = STAGE_OVER;
	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
/** 7ABC50 (E1): it goes off. A shell without MAGNETIZED is put at its goal first, and on its target when it does not touch that there. Its
	* warhead about the place; its target is hit itself only when it is a bridge's part (7192F0). Then it dies, by a death only a DeathTypes
	* of ALL takes (33; DETONATED here: every one in the data that dies so has ALL) */
//-------------------------------------------------------------------------------------------------
void RA3ProjectileUpdate::goOff(const char *why, const Object *by)
{
	Object *obj = getObject();
	if (m_hasDetonated)
		return;
	m_hasDetonated = TRUE;
	m_stage = STAGE_NONE;
	const Object *target = TheGameLogic->findObjectByID(m_victimID);
	if (m_detonationWeaponTmpl != nullptr)
	{
		if (getRA3ProjectileUpdateModuleData()->m_stateMachine == RA3ProjectileUpdateModuleData::SM_STRAIGHT_LINE_PROJECTILE && !m_magnetized)
		{
			obj->setPosition(&m_flightPathEnd);
			if (target != nullptr && !RA3ContactManager::meet(target, obj, 0))
				obj->setPosition(target->getPosition());
		}
		if (target == nullptr && m_direct)	// (75A7B2: a shot at a bridge's part that missed keeps it as its victim)
			target = TheGameLogic->findObjectByID(m_storedTargetID);
		const Bool onIt = RA3ProjectileEnd::ra3BridgePartDirect(target);
		RA3ProjectileEnd::log(obj, why, by);
		RA3ProjectileEnd end(onIt ? target->getID() : INVALID_ID, obj->getPosition(), onIt);
		end.ra3SetShot(obj->getID(), m_hitShieldFlag, m_shieldOwner);
		TheWeaponStore->handleProjectileDetonation(m_detonationWeaponTmpl, obj, obj->getPosition(), m_extraBonusFlags);
	}
	DamageInfo death;
	death.in.m_damageType = DAMAGE_UNRESISTABLE;
	death.in.m_deathType = DEATH_DETONATED;
	death.in.m_sourceID = INVALID_ID;
	death.in.m_amount = obj->getBodyModule()->getMaxHealth();
	death.in.m_kill = TRUE;
	obj->attemptDamage(&death);
}

//-------------------------------------------------------------------------------------------------
/** what a FlingObject throws (75D740, E1): its delay (6DAAA0), its nose to where it goes, and off with itself as the shooter and without a
	* weapon: it flies as its own MoveInStraightLine says, not at the nugget's Speed. CSE_RA3_PROJECTILE_STATES_OLD=1: at that speed */
//-------------------------------------------------------------------------------------------------
void RA3ProjectileUpdate::ra3LaunchFlung(const Coord3D &to, Real speed, UnsignedInt delayFrames)
{
	if (!ownStates())
	{
		ra3LaunchFlungOld(to, speed, delayFrames);
		return;
	}
	const Object *obj = getObject();
	m_holdUntil = TheGameLogic->getFrame() + delayFrames;
	m_launcherID = obj->getID();
	m_flungActive = TRUE;
	turnTo(to);
	start(to, *obj->getPosition());
}

//-------------------------------------------------------------------------------------------------
Bool RA3ProjectileUpdate::ra3FlungTo(Coord3D &out) const
{
	if (m_flungActive)
		out = m_flightPathEnd;
	return m_flungActive;
}

//=================================================================================================
// Its interfaces
//=================================================================================================

//-------------------------------------------------------------------------------------------------
void RA3ProjectileUpdate::projectileLaunchAtObjectOrPosition(const Object *victim, const Coord3D *victimPos, const Object *launcher,
	WeaponSlotType wslot, Int specificBarrelToUse, const WeaponTemplate *detWeap, const ParticleSystemTemplate *exhaustSysOverride)
{
	if (ownStates())
		takeOff(victim, victimPos, launcher, wslot, specificBarrelToUse, detWeap);
	else
		projectileLaunchAtObjectOrPositionOld(victim, victimPos, launcher, wslot, specificBarrelToUse, detWeap, exhaustSysOverride);
}

//-------------------------------------------------------------------------------------------------
void RA3ProjectileUpdate::projectileFireAtObjectOrPosition(const Object *victim, const Coord3D *victimPos, const WeaponTemplate *detWeap,
	const ParticleSystemTemplate *exhaustSysOverride)
{
	if (!ownStates())
		projectileFireAtObjectOrPositionOld(victim, victimPos, detWeap, exhaustSysOverride);
}

//-------------------------------------------------------------------------------------------------
/// (C1F1D0, E2) it has no collide interface: only its own fall looks for its target
Bool RA3ProjectileUpdate::projectileHandleCollision(Object *other)
{
	return ownStates() ? TRUE : projectileHandleCollisionOld(other);
}

//-------------------------------------------------------------------------------------------------
/// 7D3BE0 (E1): it looks for what it hits in its own update: one with a state machine. CSE_RA3_BOMB_TOUCH_OLD=1: it is told
Bool RA3ProjectileUpdate::asksItself() const
{
	if (ownStates())
		return TRUE;
	const char *old = CSE_LOGIC_ENV("CSE_RA3_BOMB_TOUCH_OLD");
	return Sage::isRedAlert3Family() && !(old != nullptr && old[0] == '1') && !m_flungActive &&
		getRA3ProjectileUpdateModuleData()->m_stateMachine != RA3ProjectileUpdateModuleData::SM_NONE;
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3ProjectileUpdate::update()
{
	return ownStates() ? statesUpdate() : updateOld();
}

//-------------------------------------------------------------------------------------------------
/** 6DAB30 (E1): its step for the shields: from where it was at the start of the frame before (+0x21C) to where it is */
//-------------------------------------------------------------------------------------------------
Bool RA3ProjectileUpdate::ra3SweepSegment(Coord3D &from, Coord3D &to) const
{
	if (!ownStates())
		return ra3SweepSegmentOld(from, to);
	from = RA3ObjectExtension::poseLast(getObject());
	to = *getObject()->getPosition();
	return !m_hasDetonated;
}

//-------------------------------------------------------------------------------------------------
/// (772C40, E1) a shield has it: there, HIT_SHIELD_SPHERE, and off
//-------------------------------------------------------------------------------------------------
void RA3ProjectileUpdate::ra3ShieldGoOff(const Coord3D &at, ObjectID shieldOwner)
{
	if (m_hasDetonated)
		return;
	const Object *owner = TheGameLogic->findObjectByID(shieldOwner);
	m_hitShieldFlag = TRUE;
	m_shieldOwner = shieldOwner;
	moveTo(at);
	if (ownStates())
		goOff("ran into a shield's sphere", owner);
	else
		goOff7ABC50Old(at, "ran into a shield's sphere", owner);
}

//-------------------------------------------------------------------------------------------------
/// (7AB430, E1) a black hole armor lets it go: MAGNETIZED is off already, so a shell goes off at its goal
//-------------------------------------------------------------------------------------------------
void RA3ProjectileUpdate::ra3MagnetRelease()
{
	m_magnetized = FALSE;
	if (ownStates())
		goOff("let go by a black hole armor", nullptr);
	else if (!m_hasDetonated)
		goOff7ABC50Old(*getObject()->getPosition(), "let go by a black hole armor", nullptr);
}

//-------------------------------------------------------------------------------------------------
/// only with CSE_RA3_MAGNET_PULL_OLD=1 (RA3MagneticEffectUpdate)
void RA3ProjectileUpdate::ra3Redirect(const Object *victim)
{
	if (!ownStates())
		ra3RedirectOld(victim);
}

//-------------------------------------------------------------------------------------------------
void RA3ProjectileUpdate::moveTo(const Coord3D &at)
{
	if (m_bombFalling)
		m_bombPos = at;
	getObject()->setPosition(&at);
}

//-------------------------------------------------------------------------------------------------
/** 723A10 (E1): a black hole armor draws it: towards the armor, turning from its way (719F50), the faster the nearer; there it goes off */
//-------------------------------------------------------------------------------------------------
Int RA3ProjectileUpdate::ra3MagnetPull(const Object *armor, Real minPull, Real maxPull)
{
	Object *obj = getObject();
	const UnsignedInt now = TheGameLogic->getFrame();
	if (m_hasDetonated || armor == nullptr || m_birthFrame + 2 > now)
		return 0;
	const Coord3D *a = armor->getPosition();
	const double lx = m_launchFrom.x - a->x, ly = m_launchFrom.y - a->y, lz = m_launchFrom.z - a->z;
	const Real ref = (Real)sqrt(lx * lx + ly * ly + lz * lz);
	m_captured = TRUE;
	Coord3D v;
	if (!RA3ObjectExtension::speedToNext(obj, v))	// (6FD340: it says nowhere where it will be next)
		RA3ObjectExtension::poseVelocity(obj, v, m_stepFrame == now && !ownStates());
	const Real vv = (v.y * v.y + v.z * v.z) + v.x * v.x;
	const Real speed = (Real)sqrt((double)vv);
	Coord3D dv;
	Real spd = 0.0f;
	if (speed <= 0.0001f)
	{
		dv.x = 1.0f; dv.y = 0.0f; dv.z = 0.0f;
	}
	else
	{
		const Real inv = vv == 0.0f ? 0.0f : (Real)(1.0 / sqrt((double)vv));
		dv.x = inv * v.x; dv.y = v.y * inv; dv.z = v.z * inv;
		spd = speed;
	}
	const Coord3D p = *obj->getPosition();
	const Real tx = a->x - p.x, ty = a->y - p.y, tz = a->z - p.z;
	const Real tt = (tz * tz + ty * ty) + tx * tx;
	const Real dist = (Real)sqrt((double)tt);
	Coord3D dd;
	Real reach = 0.0f;
	if (dist <= 0.0001f)
	{
		dd.x = 1.0f; dd.y = 0.0f; dd.z = 0.0f;
	}
	else
	{
		const Real inv = tt != 0.0f ? (Real)(1.0 / sqrt((double)tt)) : 0.0f;
		dd.x = inv * tx; dd.y = ty * inv; dd.z = tz * inv;
		reach = dist;
	}
	Real ratio;
	if (ref < 0.0001f || (ratio = reach / ref) >= 0.9f)
		ratio = 0.9f;
	Real pull = (0.9f - ratio) * 10.0f + spd;
	if (minPull <= pull)
	{
		if (pull > maxPull)
			pull = maxPull;
	}
	else
		pull = minPull;
	if (pull <= reach)
	{
		Coord3D w;
		const Real dot = (dv.x * dd.x + dv.y * dd.y) + dv.z * dd.z;
		if (dot <= 0.99619469809174555)
		{
			const double th = DETMATH_acos((double)dot);
			const double s = 1.0 / DETMATH_sin(th);
			const Real ka = (Real)(DETMATH_sin((1.0 - ratio) * th) * s), kb = (Real)(s * DETMATH_sin(th * ratio));
			w.x = dv.x * kb + dd.x * ka;
			w.z = dv.z * kb + dd.z * ka;
			w.y = dv.y * kb + dd.y * ka;
		}
		else
		{
			const Real wy = dd.y + (dv.y - dd.y) * ratio, wx = dd.x + (dv.x - dd.x) * ratio, wz = dd.z + (dv.z - dd.z) * ratio;
			const Real ww = (wz * wz + wy * wy) + wx * wx;
			const Real k = ww != 0.0f ? (Real)(1.0 / sqrt((double)ww)) : 0.0f;
			w.x = wx * k; w.z = wz * k; w.y = wy * k;
		}
		Coord3D np;
		np.y = p.y + w.y * pull;
		np.x = p.x + w.x * pull;
		np.z = p.z + w.z * pull;
		moveTo(np);
		if (logDetonations())
			fprintf(stderr, "[ra3projectile] frame %u %s %u pulled toward %s %u to %.1f %.1f %.1f (pull %.2f, ratio %.3f, its speed %.2f, %.1f off it)\n",
				now, obj->getTemplate()->getName().str(), (unsigned)obj->getID(), armor->getTemplate()->getName().str(), (unsigned)armor->getID(),
				np.x, np.y, np.z, pull, ratio, spd, reach - pull);
		return 1;
	}
	moveTo(*a);
	if (ownStates())
	{
		goOff("pulled onto a black hole armor", armor);	// (723D5B: the interface's slot 3, 6DAB90)
		return 2;
	}
	m_victimID = armor->getID();
	goOff7ABC50Old(*a, "pulled onto a black hole armor", armor);
	return 2;
}

//-------------------------------------------------------------------------------------------------
void RA3ProjectileUpdate::crc(Xfer *xfer)
{
	UpdateModule::crc(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3ProjectileUpdate::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 2;	// 2: its stage and its delay
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);

	UpdateModule::xfer(xfer);

	xfer->xferObjectID(&m_launcherID);
	xfer->xferObjectID(&m_victimID);
	xfer->xferInt(&m_flightPathSegments);
	xfer->xferReal(&m_flightPathSpeed);
	xfer->xferCoord3D(&m_flightPathStart);
	xfer->xferCoord3D(&m_flightPathEnd);

	AsciiString weaponTemplateName = AsciiString::TheEmptyString;
	if (m_detonationWeaponTmpl)
		weaponTemplateName = m_detonationWeaponTmpl->getName();
	xfer->xferAsciiString(&weaponTemplateName);
	if (xfer->getXferMode() == XFER_LOAD)
	{
		if (weaponTemplateName == AsciiString::TheEmptyString)
			m_detonationWeaponTmpl = nullptr;
		else
		{
			m_detonationWeaponTmpl = TheWeaponStore->findWeaponTemplate(weaponTemplateName);
			if (m_detonationWeaponTmpl == nullptr)
			{
				DEBUG_CRASH(("RA3ProjectileUpdate::xfer - Unknown weapon template '%s'", weaponTemplateName.str()));
				throw SC_INVALID_DATA;
			}
		}
	}

	xfer->xferUnsignedInt(&m_lifespanFrame);
	xfer->xferInt(&m_currentFlightPathStep);
	xfer->xferObjectID(&m_storedTargetID);
	xfer->xferBool(&m_direct);
	xfer->xferBool(&m_hasLocalAim);
	xfer->xferBool(&m_aimFixed);
	xfer->xferCoord3D(&m_localAim);

	xfer->xferBool(&m_bombFalling);
	xfer->xferBool(&m_bombTouched);
	xfer->xferUnsignedInt(&m_bombLaunchFrame);
	xfer->xferReal(&m_bombSpeed);
	xfer->xferReal(&m_bombTurned);
	xfer->xferCoord3D(&m_bombPos);
	xfer->xferCoord3D(&m_bombTarget);
	xfer->xferCoord3D(&m_bombPrev);
	xfer->xferBool(&m_bombStepped);
	xfer->xferInt(&m_bombDue);

	xfer->xferBool(&m_registered);
	xfer->xferBool(&m_hitShieldFlag);
	xfer->xferBool(&m_magnetized);
	xfer->xferBool(&m_captured);
	xfer->xferUnsignedInt(&m_birthFrame);
	xfer->xferCoord3D(&m_launchFrom);
	xfer->xferUnsignedInt(&m_stepFrame);

	xfer->xferBool(&m_lineOn);
	xfer->xferBool(&m_lineDone);
	xfer->xferUnsignedInt(&m_lineSteps);
	xfer->xferReal(&m_lineSpeed);
	xfer->xferCoord3D(&m_linePrev);
	xfer->xferCoord3D(&m_lineNow);
	xfer->xferCoord3D(&m_lineStep);
	xfer->xferCoord3D(&m_lineGoal);
	xfer->xferBool(&m_lineFlying);
	xfer->xferBool(&m_hasDetonated);
	xfer->xferBool(&m_flungActive);
	xfer->xferBool(&m_flungOrient);
	xfer->xferReal(&m_flungSpeed);
	xfer->xferUnsignedInt(&m_flungWaitUntil);
	xfer->xferUnsignedInt(&m_flungLaunchFrame);

	if (version >= 2)
	{
		xfer->xferInt(&m_stage);
		xfer->xferUnsignedInt(&m_holdUntil);
	}
	else if (m_hasDetonated || !(m_bombFalling || m_lineFlying))
		m_stage = STAGE_NONE;
	else
	{
		// (saved in the flight before: its goal is where that one's was)
		m_stage = m_bombDue != 0 || m_lineDone ? STAGE_OVER : STAGE_MOVING;
		if (m_lineFlying)
			m_flightPathEnd = m_lineGoal;
	}
}

//-------------------------------------------------------------------------------------------------
void RA3ProjectileUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();

	if (m_flightPathSegments > 0)
		calcFlightPathOld(false);
	if (m_registered)
		RA3ShieldSphereUpdate::ra3RegisterShot(getObject());
}

#include "RA3ProjectileUpdateOld.inl"
