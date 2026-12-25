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
#include "Common/OpenCNCRules.h"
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
#include "GameLogic/Module/RA3FXListBehavior.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/RA3MagneticEffectUpdate.h"
#include "GameLogic/Module/RA3ProjectileUpdate.h"
#include "Common/LogicSwitch.h"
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
void RA3ProjectileUpdate::ra3LaunchFlung(const Coord3D &to, Real speed, UnsignedInt delayFrames)
{
	Object *obj = getObject();
	m_flightPathEnd = to;
	m_flungSpeed = speed > 0.1f ? speed : 0.1f;
	m_flungActive = TRUE;
	const Bool flungTurnOld = GGC_LOGIC_ENV("GGC_RA3_FLUNG_TURN_OLD") && GGC_LOGIC_ENV("GGC_RA3_FLUNG_TURN_OLD")[0] == '1';
	m_flungOrient = !flungTurnOld;
	const Bool delayOld = GGC_LOGIC_ENV("GGC_RA3_FLINGDELAY_OLD") && GGC_LOGIC_ENV("GGC_RA3_FLINGDELAY_OLD")[0] == '1';
	m_flungWaitUntil = (delayFrames > 0 && !delayOld) ? (TheGameLogic->getFrame() + delayFrames) : 0;
	m_flungLaunchFrame = TheGameLogic->getFrame();
	if (m_flungWaitUntil != 0)
	{
		if (Drawable *draw = obj->getDrawable())
			draw->setDrawableHidden(true);
		setWakeFrame(obj, UPDATE_SLEEP(delayFrames));
		return;
	}
	setWakeFrame(obj, UPDATE_SLEEP_NONE);
}

//-------------------------------------------------------------------------------------------------
Bool RA3ProjectileUpdate::ra3FlungTo(Coord3D &out) const
{
	if (!m_flungActive)
		return FALSE;
	out = m_flightPathEnd;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3ProjectileUpdate::flungUpdate()
{
	Object *obj = getObject();
	if (!m_flungActive || obj->isEffectivelyDead())
		return UPDATE_SLEEP_FOREVER;

	const UnsignedInt now = TheGameLogic->getFrame();
	if (m_flungWaitUntil != 0)
	{
		if (now < m_flungWaitUntil)
			return UPDATE_SLEEP(m_flungWaitUntil - now);
		m_flungWaitUntil = 0;
		if (Drawable *draw = obj->getDrawable())
			draw->setDrawableHidden(false);
	}
	else if (now == m_flungLaunchFrame)
	{
		return UPDATE_SLEEP_NONE;
	}

	const Coord3D &at = *obj->getPosition();
	const Real dx = m_flightPathEnd.x - at.x;
	const Real dy = m_flightPathEnd.y - at.y;
	const Real dz = m_flightPathEnd.z - at.z;
	const Real dist = sqrtf(dx * dx + dy * dy + dz * dz);
	if (dist <= m_flungSpeed)
	{
		obj->setPosition(&m_flightPathEnd);
		m_flungActive = FALSE;
		obj->kill();
		return UPDATE_SLEEP_FOREVER;
	}

	Coord3D next;
	next.x = at.x + dx / dist * m_flungSpeed;
	next.y = at.y + dy / dist * m_flungSpeed;
	next.z = at.z + dz / dist * m_flungSpeed;
	obj->setPosition(&next);
	if (m_flungOrient)
	{
		Matrix3D m;
		m.buildTransformMatrix(Vector3(next.x, next.y, next.z), Vector3(dx / dist, dy / dist, dz / dist));
		obj->setTransformMatrix(&m);
	}
	else if (dx * dx + dy * dy > 1e-6f)
	{
		obj->setOrientation(DETMATH_atan2f(dy, dx));
	}
	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
RA3ProjectileUpdate *RA3ProjectileUpdate::of(const Object *obj)
{
	if (!obj)
		return nullptr;
	static const NameKeyType key = NAMEKEY("RA3ProjectileUpdate");
	return static_cast<RA3ProjectileUpdate *>(const_cast<Object *>(obj)->findUpdateModule(key));
}

//-------------------------------------------------------------------------------------------------
static Bool logDetonations()
{
	static const Bool on = getenv("GGC_RA3_EFFECTS") && getenv("GGC_RA3_EFFECTS")[0] == '2';
	return on;
}

static void logDetonation(const Object *projectile, const char *why, const Object *other)
{
	if (!logDetonations() || !projectile)
		return;
	const Coord3D *p = projectile->getPosition();
	fprintf(stderr, "[ra3projectile] frame %u %s %u goes off (%s%s%s) at %.1f %.1f %.1f\n", TheGameLogic->getFrame(),
	        projectile->getTemplate()->getName().str(), (unsigned)projectile->getID(), why, other ? ": " : "",
	        other ? other->getTemplate()->getName().str() : "", p->x, p->y, p->z);
	if (other)
		fprintf(stderr, "[ra3projectile]   %s %u at %.1f %.1f %.1f\n", other->getTemplate()->getName().str(), (unsigned)other->getID(),
		        other->getPosition()->x, other->getPosition()->y, other->getPosition()->z);
}

static Bool ra3DetonateKillFlag()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_PROJ_BODY_OLD");
	return TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

static Bool ra3LineBoneAxisOld()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_LINE_BONE_AXIS_OLD");
	return old != nullptr && old[0] == '1';
}

static Bool ra3StraightProjOn()
{
	if (!TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_STRAIGHT_PROJ_OLD");
	return !(old != nullptr && old[0] == '1');
}

static Bool ra3LineLog()
{
	static const Bool on = getenv("GGC_RA3_LINE_LOG") != nullptr && getenv("GGC_RA3_LINE_LOG")[0] == '1';
	return on;
}

static Bool ra3ContactEndOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_CONTACT_END_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
void RA3ProjectileUpdate::projectileLaunchAtObjectOrPosition(
	const Object *victim,
	const Coord3D *victimPos,
	const Object *launcher,
	WeaponSlotType wslot,
	Int specificBarrelToUse,
	const WeaponTemplate *detWeap,
	const ParticleSystemTemplate *exhaustSysOverride
)
{
	const RA3ProjectileUpdateModuleData *d = getRA3ProjectileUpdateModuleData();

	DEBUG_ASSERTCRASH(specificBarrelToUse >= 0, ("specificBarrelToUse must now be explicit"));

	m_launcherID = launcher ? launcher->getID() : INVALID_ID;
	m_extraBonusFlags = launcher ? launcher->getWeaponBonusCondition() : 0;
	m_victimID = victim ? victim->getID() : INVALID_ID;
	m_detonationWeaponTmpl = detWeap;
	m_lifespanFrame = TheGameLogic->getFrame() + d->m_maxLifespan;

	Object *projectile = getObject();

	RA3Weapon::positionProjectileForLaunch(projectile, launcher, wslot, specificBarrelToUse);

	projectileFireAtObjectOrPosition(victim, victimPos, detWeap, exhaustSysOverride);

	if (RA3ShieldSphereUpdate::ra3SweepOn() || RA3MagneticEffectUpdate::ra3PullOn())
	{
		m_birthFrame = TheGameLogic->getFrame();
		m_launchFrom = launcher != nullptr ? *launcher->getPosition() : *projectile->getPosition();
		if (RA3ShieldSphereUpdate::ra3SweepOn() && !m_hasDetonated)
			m_registered = RA3ShieldSphereUpdate::ra3RegisterShot(projectile);
	}
}

//-------------------------------------------------------------------------------------------------
void RA3ProjectileUpdate::projectileFireAtObjectOrPosition(
	const Object *victim,
	const Coord3D *victimPos,
	const WeaponTemplate *detWeap,
	const ParticleSystemTemplate * /*exhaustSysOverride*/
)
{
	const RA3ProjectileUpdateModuleData *d = getRA3ProjectileUpdateModuleData();
	Object *projectile = getObject();
	Real weaponSpeed = detWeap ? detWeap->getWeaponSpeed() : 0.0f;
	Real minWeaponSpeed = detWeap ? detWeap->getMinWeaponSpeed() : 0.0f;

	Coord3D victimPosToUse;
	if (victim)
	{
		victim->getGeometryInfo().getCenterPosition(*victim->getPosition(), victimPosToUse);
		Coord3D ra3Aim;
		if (ra3AimAtGeometry(victim, ra3Aim))
			victimPosToUse = ra3Aim;
		const Weapon *ra3Firing = RA3Weapon::ra3FiringNow();
		if (ra3Firing != nullptr && RA3Weapon::orNone(ra3Firing).ra3AimsAtBase())
		{
			victimPosToUse = *victim->getPosition();
			m_hasLocalAim = TRUE;
			m_aimFixed = FALSE;
			m_localAim.zero();
		}
		else
			ra3PickAim(victim, detWeap, victimPosToUse);
	}
	else
	{
		victimPosToUse = *victimPos;
		m_hasLocalAim = FALSE;
	}

	if (detWeap && detWeap->isScaleWeaponSpeed())
	{
		Real minRange = detWeap->getMinimumAttackRange();
		Real maxRange = detWeap->getUnmodifiedAttackRange();
		Real range = sqrt(ThePartitionManager->getDistanceSquared(projectile, &victimPosToUse, FROM_CENTER_2D));
		Real rangeRatio = (range - minRange) / (maxRange - minRange);
		m_flightPathSpeed = (rangeRatio * (weaponSpeed - minWeaponSpeed)) + minWeaponSpeed;
	}
	else
	{
		m_flightPathSpeed = weaponSpeed;
	}

	const Bool ra3Line = lineFlightOn();
	if (d->m_stateMachine == RA3ProjectileUpdateModuleData::SM_STRAIGHT_LINE_PROJECTILE &&
	    (RA3ShieldSphereUpdate::ra3SweepOn() || ra3Line))
		lineLaunch(victimPosToUse);
	if (bombFallOn())
	{
		bombLaunch(victimPosToUse);
		return;
	}
	if (ra3Line)
	{
		lineFly(victimPosToUse);
		return;
	}

	m_flightPathStart = *getObject()->getPosition();
	m_flightPathEnd = victimPosToUse;
	if (!calcFlightPath(true))
	{
		TheGameLogic->destroyObject(projectile);
		return;
	}
	m_currentFlightPathStep = 0;
}

//-------------------------------------------------------------------------------------------------
void RA3ProjectileUpdate::ra3Redirect(const Object *victim)
{
	if (m_bombFalling && m_bombDue != 0)
		return;
	if (m_bombFalling && victim != nullptr)
	{
		m_bombFalling = FALSE;
		getObject()->setPosition(&m_bombPos);
		m_victimID = INVALID_ID;
		m_flightPath.clear();
		m_flightPath.push_back(m_bombPos);
	}
	if (m_lineFlying && m_lineDone)
		return;
	if (m_lineFlying && victim != nullptr)
	{
		m_lineFlying = FALSE;
		m_victimID = INVALID_ID;
		m_flightPath.clear();
		m_flightPath.push_back(*getObject()->getPosition());
	}
	if (!victim || m_victimID == victim->getID() || m_flightPath.empty())
		return;
	m_victimID = victim->getID();
	m_flightPathStart = *getObject()->getPosition();
	victim->getGeometryInfo().getCenterPosition(*victim->getPosition(), m_flightPathEnd);
	Coord3D ra3Aim;
	if (ra3AimAtGeometry(victim, ra3Aim))
		m_flightPathEnd = ra3Aim;
	ra3PickAim(victim, m_detonationWeaponTmpl, m_flightPathEnd);
	if (calcFlightPath(true))
		m_currentFlightPathStep = 0;
}

//-------------------------------------------------------------------------------------------------
void RA3ProjectileUpdate::ra3PickAim(const Object *victim, const WeaponTemplate *weapon, Coord3D &aim)
{
	m_hasLocalAim = FALSE;
	m_aimFixed = FALSE;
	const Object *launcher = TheGameLogic->findObjectByID(m_launcherID);
	const Coord3D *from = launcher != nullptr ? launcher->getPosition() : getObject()->getPosition();
	Coord3D local;
	Bool fixed = FALSE;
	const Weapon *ra3Firing = RA3Weapon::ra3FiringNow();
	const Bool ra3Took = ra3Firing != nullptr && RA3Weapon::orNone(ra3Firing).ra3TakeAim(victim, local, fixed);
	if (!ra3Took && !ra3PickContactPoint(from, victim, &RA3WeaponTemplate::of(weapon), FALSE, local, fixed))
		return;
	m_hasLocalAim = TRUE;
	m_aimFixed = fixed;
	m_localAim = local;
	ra3ContactLocalToWorld(victim, local, aim);
	if (getenv("GGC_RA3_CONTACT_LOG") != nullptr)
		fprintf(stderr, "[contact] f%u %s %u -> %s %u (%zu points%s): from %.1f %.1f %.1f, local %.1f %.1f %.1f, at %.1f %.1f %.1f (victim at %.1f %.1f %.1f)\n",
			TheGameLogic->getFrame(), getObject()->getTemplate()->getName().str(), (unsigned)getObject()->getID(),
			victim->getTemplate()->getName().str(), (unsigned)victim->getID(), RA3GeometryInfo::of(victim->getTemplate()).getContactPoints().size(),
			fixed ? ", fixed" : "", from->x, from->y, from->z, local.x, local.y, local.z, aim.x, aim.y, aim.z,
			victim->getPosition()->x, victim->getPosition()->y, victim->getPosition()->z);
}

//-------------------------------------------------------------------------------------------------
Bool RA3ProjectileUpdate::calcFlightPath(Bool recalcNumSegments)
{
	const RA3ProjectileUpdateModuleData *d = getRA3ProjectileUpdateModuleData();

	Coord3D controlPoints[4];
	controlPoints[0] = m_flightPathStart;
	controlPoints[3] = m_flightPathEnd;

	Real highestInterveningTerrain;
	Bool onMap = ThePartitionManager->estimateTerrainExtremesAlongLine(controlPoints[0], controlPoints[3], nullptr, &highestInterveningTerrain, nullptr, nullptr);
	if (!onMap)
		return false;

	Vector3 targetVector;
	targetVector.X = controlPoints[3].x - controlPoints[0].x;
	targetVector.Y = controlPoints[3].y - controlPoints[0].y;
	targetVector.Z = controlPoints[3].z - controlPoints[0].z;

	Real targetDistance = targetVector.Length();
	targetVector.Normalize();
	Vector3 firstPointAlongLine = targetVector * (targetDistance * d->m_firstPercentIndent);
	Vector3 secondPointAlongLine = targetVector * (targetDistance * d->m_secondPercentIndent);

	controlPoints[1].x = firstPointAlongLine.X + controlPoints[0].x;
	controlPoints[1].y = firstPointAlongLine.Y + controlPoints[0].y;
	controlPoints[2].x = secondPointAlongLine.X + controlPoints[0].x;
	controlPoints[2].y = secondPointAlongLine.Y + controlPoints[0].y;

	highestInterveningTerrain = max(highestInterveningTerrain, controlPoints[0].z);
	highestInterveningTerrain = max(highestInterveningTerrain, controlPoints[3].z);
	controlPoints[1].z = highestInterveningTerrain + d->m_firstHeight;
	controlPoints[2].z = highestInterveningTerrain + d->m_secondHeight;

	BezierSegment flightCurve(controlPoints);
	if (recalcNumSegments)
	{
		Real flightDistance = flightCurve.getApproximateLength();
		m_flightPathSegments = m_flightPathSpeed > 0.0f ? (Int)ceil(flightDistance / m_flightPathSpeed) : 1;
		const Bool straightOld = GGC_LOGIC_ENV("GGC_RA3_STRAIGHT_OLD") && GGC_LOGIC_ENV("GGC_RA3_STRAIGHT_OLD")[0] == '1';
		if (d->m_straightLine && !straightOld && TheGlobalData->m_ra3Only && m_flightPathSpeed > 0.0f)
		{
			const Int per = LOGICFRAMES_PER_SECOND / 15 > 1 ? LOGICFRAMES_PER_SECOND / 15 : 1;
			Int frames = (Int)floorf(flightDistance / (m_flightPathSpeed * per));
			if (frames < 1)
				frames = 1;
			m_flightPathSegments = frames * per;
		}
	}

	flightCurve.getSegmentPoints(m_flightPathSegments, &m_flightPath);
	DEBUG_ASSERTCRASH(m_flightPathSegments == (Int)m_flightPath.size(), ("m_flightPathSegments mismatch"));
	return true;
}

//-------------------------------------------------------------------------------------------------
Bool RA3ProjectileUpdate::projectileHandleCollision(Object *other)
{
	if (other == nullptr && m_captured && m_magnetized && RA3MagneticEffectUpdate::ra3PullOn())
		return true;

	if (m_bombFalling)
	{
		if (other != nullptr && m_victimID != INVALID_ID && other->getID() == m_victimID)
			m_bombTouched = TRUE;
		return true;
	}

	if (m_lineFlying && !m_captured)
		return true;

	if (other != nullptr)
	{
		Object *projectileLauncher = TheGameLogic->findObjectByID(projectileGetLauncherID());
		if (m_detonationWeaponTmpl && !m_detonationWeaponTmpl->shouldProjectileCollideWith(projectileLauncher, getObject(), other, m_victimID))
			return true;
	}

	logDetonation(getObject(), other ? (other->getID() == m_victimID ? "ran into its target" : "ran into something") : "ran into the ground", other);
	detonate();
	getObject()->setStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_NO_COLLISIONS));
	return true;
}

//-------------------------------------------------------------------------------------------------
void RA3ProjectileUpdate::detonate()
{
	if (m_hasDetonated)
		return;

	Object *obj = getObject();
	const char *hitLifeOldEnv = GGC_LOGIC_ENV("GGC_RA3_HIT_PARTICLE_LIFE_OLD");
	const Bool ra3HitLifeNew = TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
		!(hitLifeOldEnv != nullptr && hitLifeOldEnv[0] == '1');

	if (m_detonationWeaponTmpl)
	{
		RA3ProjectileEnd end(m_storedTargetID, obj->getPosition(), m_direct);
		end.ra3SetShot(obj->getID(), m_hitShieldFlag);
		TheWeaponStore->handleProjectileDetonation(m_detonationWeaponTmpl, obj, obj->getPosition(), m_extraBonusFlags);

		if (getRA3ProjectileUpdateModuleData()->m_detonateCallsKill)
		{
			DamageInfo damageInfo;
			damageInfo.in.m_damageType = DAMAGE_UNRESISTABLE;
			damageInfo.in.m_deathType = DEATH_DETONATED;
			damageInfo.in.m_sourceID = INVALID_ID;
			damageInfo.in.m_amount = obj->getBodyModule()->getMaxHealth();
			damageInfo.in.m_kill = ra3DetonateKillFlag();
			obj->attemptDamage(&damageInfo);
		}
		else
		{
			if (ra3HitLifeNew)
			{
				DamageInfo fxDmg;
				fxDmg.in.m_damageType = DAMAGE_UNRESISTABLE;
				fxDmg.in.m_deathType = DEATH_DETONATED;
				fxDmg.in.m_sourceID = INVALID_ID;
				for (BehaviorModule **bmi = obj->getBehaviorModules(); bmi && *bmi; ++bmi)
					if (RA3FXListBehavior *fxd = dynamic_cast<RA3FXListBehavior *>(*bmi))
						fxd->onDie(&fxDmg);
			}
			TheGameLogic->destroyObject(obj);
		}
	}
	else
	{
		DamageInfo damageInfo;
		damageInfo.in.m_damageType = DAMAGE_UNRESISTABLE;
		damageInfo.in.m_deathType = DEATH_DETONATED;
		damageInfo.in.m_sourceID = INVALID_ID;
		damageInfo.in.m_amount = obj->getBodyModule()->getMaxHealth();
		damageInfo.in.m_kill = ra3DetonateKillFlag();
		obj->attemptDamage(&damageInfo);
	}

	if (obj->getDrawable())
		obj->getDrawable()->setDrawableHidden(true);

	m_hasDetonated = TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3ProjectileUpdate::lineLaunch(const Coord3D &aim)
{
	const RA3ProjectileUpdateModuleData *d = getRA3ProjectileUpdateModuleData();
	const Coord3D *p = getObject()->getPosition();
	m_lineOn = TRUE;
	m_lineDone = FALSE;
	m_lineSteps = 0;
	m_lineGoal = aim;
	m_lineNow = *p;
	m_linePrev = *p;
	const Real gx = aim.x - p->x, gy = aim.y - p->y, gz = aim.z - p->z;
	const Real dist = (Real)sqrt((double)gz * gz + (double)gy * gy + (double)gx * gx);
	Real speed = dist;
	if (d->m_lineMuzzle > 0.0f)
	{
		const double n = floor(dist / d->m_lineMuzzle);
		if (n != 0.0)
			speed = dist / (Real)n;
	}
	m_lineSpeed = speed;
	m_lineStep.x = dist > 0.0f ? gx / dist * speed : 0.0f;
	m_lineStep.y = dist > 0.0f ? gy / dist * speed : 0.0f;
	m_lineStep.z = dist > 0.0f ? gz / dist * speed : 0.0f;
	if (!d->m_launchAtTargetPos && lineFlightOn() && !ra3LineBoneAxisOld())
	{
		const char *akulaOld = GGC_LOGIC_ENV("GGC_RA3_AKULA_SUPERTORPEDO_OLD");
		Real waterZ = 0.0f;
		if (!(akulaOld != nullptr && akulaOld[0] == '1') && TheTerrainLogic != nullptr &&
		    TheTerrainLogic->isUnderwater(p->x, p->y, &waterZ) &&
		    (waterZ - p->z) > 12.0f && aim.z >= waterZ - 2.0f)
		{
			m_lineNow.z = waterZ;
			m_linePrev.z = waterZ;
			getObject()->setPosition(&m_lineNow);
		}
		const Vector3 axis = getObject()->getTransformMatrix()->Get_X_Vector();
		const Real len2 = (axis.Z * axis.Z + axis.Y * axis.Y) + axis.X * axis.X;
		if (len2 > 0.0f)
		{
			const Real inv = 1.0f / (Real)sqrt((double)len2);
			m_lineStep.x = axis.X * inv * speed;
			m_lineStep.y = axis.Y * inv * speed;
			m_lineStep.z = axis.Z * inv * speed;
		}
	}
}

//-------------------------------------------------------------------------------------------------
void RA3ProjectileUpdate::lineAdvance()
{
	if (!m_lineOn || m_lineDone || TheGameLogic->getFrame() <= m_birthFrame)
		return;
	const RA3ProjectileUpdateModuleData *d = getRA3ProjectileUpdateModuleData();
	const Real gz = m_lineGoal.z - m_lineNow.z, gy = m_lineGoal.y - m_lineNow.y, gx = m_lineGoal.x - m_lineNow.x;
	if (d->m_minTargetDistance * d->m_minTargetDistance >= (gz * gz + gy * gy) + gx * gx)
	{
		m_linePrev = m_lineNow;
		m_lineDone = TRUE;
		return;
	}
	if (d->m_lineAccel != 0.0f && m_lineSpeed != 0.0f)
	{
		const Real old = m_lineSpeed, sum = old + d->m_lineAccel, top = d->m_lineTerminal;
		const Bool slowing = top < d->m_lineMuzzle;
		m_lineSpeed = (slowing ? top <= sum : sum <= top) ? sum : top;
		const Real k = m_lineSpeed / old;
		m_lineStep.x *= k;
		m_lineStep.y *= k;
		m_lineStep.z *= k;
	}
	m_linePrev = m_lineNow;
	m_lineNow.x += m_lineStep.x;
	m_lineNow.y += m_lineStep.y;
	m_lineNow.z += m_lineStep.z;
	++m_lineSteps;
}

//-------------------------------------------------------------------------------------------------
Bool RA3ProjectileUpdate::lineFlightOn() const
{
	const RA3ProjectileUpdateModuleData *d = getRA3ProjectileUpdateModuleData();
	return d->m_stateMachine == RA3ProjectileUpdateModuleData::SM_STRAIGHT_LINE_PROJECTILE &&
		d->m_lineMuzzle > 0.0f && ra3StraightProjOn();
}

//-------------------------------------------------------------------------------------------------
void RA3ProjectileUpdate::lineFly(const Coord3D &aim)
{
	const RA3ProjectileUpdateModuleData *d = getRA3ProjectileUpdateModuleData();
	Object *obj = getObject();
	m_lineFlying = TRUE;
	m_birthFrame = TheGameLogic->getFrame();
	m_flightPath.clear();
	m_flightPathSegments = 0;
	m_currentFlightPathStep = 0;
	m_flightPathStart = m_lineNow;
	m_flightPathEnd = aim;
	if (m_lineStep.x * m_lineStep.x + m_lineStep.y * m_lineStep.y + m_lineStep.z * m_lineStep.z > 0.0f)
	{
		Vector3 dir(m_lineStep.x, m_lineStep.y, m_lineStep.z);
		dir.Normalize();
		Matrix3D mtx;
		mtx.buildTransformMatrix(Vector3(m_lineNow.x, m_lineNow.y, m_lineNow.z), dir);
		obj->setTransformMatrix(&mtx);
	}
	obj->setLayer(TheTerrainLogic->getHighestLayerForDestination(&m_lineNow));
	if (PhysicsBehavior *physics = obj->getPhysics())
	{
		physics->scrubVelocity2D(0.0f);
		physics->scrubVelocityZ(0.0f);
	}
	if (logDetonations())
		fprintf(stderr, "[ra3projectile] frame %u %s %u flies straight from %.1f %.1f %.1f to %.1f %.1f %.1f, %.2f a frame\n",
			TheGameLogic->getFrame(), obj->getTemplate()->getName().str(), (unsigned)obj->getID(), m_lineNow.x, m_lineNow.y,
			m_lineNow.z, aim.x, aim.y, aim.z, m_lineSpeed);
	if (ra3LineLog())
		fprintf(stderr, "[ra3line] frame %u %s %u launch at %.4f %.4f %.4f goal %.4f %.4f %.4f step %.6f %.6f %.6f speed %.6f muzzle %.4f accel %.4f terminal %.4f min %.4f victim %u\n",
			TheGameLogic->getFrame(), obj->getTemplate()->getName().str(), (unsigned)obj->getID(), m_lineNow.x, m_lineNow.y,
			m_lineNow.z, aim.x, aim.y, aim.z, m_lineStep.x, m_lineStep.y, m_lineStep.z, m_lineSpeed, d->m_lineMuzzle,
			d->m_lineAccel, d->m_lineTerminal, d->m_minTargetDistance, (unsigned)m_victimID);
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3ProjectileUpdate::lineUpdate()
{
	Object *obj = getObject();
	const UnsignedInt now = TheGameLogic->getFrame();
	if (m_hasDetonated || now <= m_birthFrame)
		return UPDATE_SLEEP_NONE;
	if (m_lineDone)
	{
		goOff7ABC50(*obj->getPosition(), "DetonateState: its flight done", nullptr);
		if (ra3LineLog())
		{
			const Object *victim = TheGameLogic->findObjectByID(m_victimID);
			fprintf(stderr, "[ra3line] frame %u %s %u off at %.4f %.4f %.4f goal %.4f %.4f %.4f victim %u at %.4f %.4f %.4f\n", now,
				obj->getTemplate()->getName().str(), (unsigned)obj->getID(), obj->getPosition()->x, obj->getPosition()->y,
				obj->getPosition()->z, m_lineGoal.x, m_lineGoal.y, m_lineGoal.z, (unsigned)m_victimID,
				victim ? victim->getPosition()->x : 0.0f, victim ? victim->getPosition()->y : 0.0f, victim ? victim->getPosition()->z : 0.0f);
		}
		return UPDATE_SLEEP_NONE;
	}
	lineAdvance();
	const char *due = nullptr;
	if (m_lineDone)
		due = "within its MinTargetDistance";
	else
	{
		obj->setPosition(&m_lineNow);
		obj->setLayer(TheTerrainLogic->getHighestLayerForDestination(&m_lineNow));
		if (PhysicsBehavior *physics = obj->getPhysics())
		{
			physics->scrubVelocity2D(0.0f);
			physics->scrubVelocityZ(0.0f);
		}
		const Real ahead = ((m_lineGoal.x - m_lineNow.x) * m_lineStep.x + (m_lineGoal.y - m_lineNow.y) * m_lineStep.y) +
			(m_lineGoal.z - m_lineNow.z) * m_lineStep.z;
		if (ra3LineLog())
			fprintf(stderr, "[ra3line] frame %u %s %u step %u at %.4f %.4f %.4f speed %.6f ahead %.6f\n", now, obj->getTemplate()->getName().str(),
				(unsigned)obj->getID(), m_lineSteps, m_lineNow.x, m_lineNow.y, m_lineNow.z, m_lineSpeed, ahead);
		if (ahead < 0.0f)
		{
			m_lineDone = TRUE;
			due = "past its target point";
		}
	}
	if (due != nullptr)
	{
		if (logDetonations())
			fprintf(stderr, "[ra3projectile] frame %u %s %u %s: due at its next update\n", now, obj->getTemplate()->getName().str(),
				(unsigned)obj->getID(), due);
		if (ra3LineLog())
			fprintf(stderr, "[ra3line] frame %u %s %u due (%s) at %.4f %.4f %.4f\n", now, obj->getTemplate()->getName().str(),
				(unsigned)obj->getID(), due, m_lineNow.x, m_lineNow.y, m_lineNow.z);
	}
	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3ProjectileUpdate::ra3SweepSegment(Coord3D &from, Coord3D &to) const
{
	if (m_hasDetonated)
		return FALSE;
	const RA3ProjectileUpdateModuleData *d = getRA3ProjectileUpdateModuleData();
	if (d->m_stateMachine < 0)
	{
		const Int n = (Int)m_flightPath.size();
		if (n == 0)
			return FALSE;
		Int i = m_currentFlightPathStep;
		if (i >= n)
			i = n - 1;
		const Int j = i <= 0 ? 0 : i - 1;
		from = m_flightPath[j];
		to = m_flightPath[i];
		return TRUE;
	}
	if (d->m_stateMachine == RA3ProjectileUpdateModuleData::SM_STRAIGHT_LINE_PROJECTILE && m_lineOn && !m_captured)
	{
		from = m_linePrev;
		to = m_lineNow;
		return TRUE;
	}
	from = RA3ObjectExtension::poseLast(getObject());
	to = *getObject()->getPosition();
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3ProjectileUpdate::moveTo(const Coord3D &at)
{
	if (m_bombFalling)
		m_bombPos = at;
	getObject()->setPosition(&at);
}

//-------------------------------------------------------------------------------------------------
void RA3ProjectileUpdate::goOff7ABC50(const Coord3D &at, const char *why, const Object *by)
{
	if (m_hasDetonated)
		return;
	const RA3ProjectileUpdateModuleData *d = getRA3ProjectileUpdateModuleData();
	Object *obj = getObject();
	m_captured = TRUE;
	Coord3D where = at;
	if (d->m_stateMachine == RA3ProjectileUpdateModuleData::SM_STRAIGHT_LINE_PROJECTILE && !m_magnetized)
	{
		where = m_lineOn ? m_lineGoal : m_flightPathEnd;
		const Object *victim = TheGameLogic->findObjectByID(m_victimID);
		const char *riftColOld = GGC_LOGIC_ENV("GGC_RA3_CHRONO_RIFT_PHASE_COLLIDE_OLD");
		if (victim != nullptr && TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
		    !(riftColOld != nullptr && riftColOld[0] == '1') && RA3WeaponStatuses::isOn(victim, "NOT_IN_WORLD"))
			victim = nullptr;
		if (victim != nullptr)
		{
			Bool apart = TRUE;
			if (ra3StraightProjOn())
			{
				obj->setPosition(&where);
				apart = !ThePartitionManager->geomCollidesWithGeom(obj->getPosition(), obj->getGeometryInfo(), obj->getOrientation(),
					victim->getPosition(), victim->getGeometryInfo(), victim->getOrientation());
			}
			if (apart)
				where = *victim->getPosition();
		}
	}
	if (m_bombFalling)
	{
		m_bombPos = where;
		bombGoOff(why);
	}
	else
	{
		obj->setPosition(&where);
		logDetonation(obj, why, by);
		detonate();
	}
	obj->setStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_NO_COLLISIONS));
}

//-------------------------------------------------------------------------------------------------
void RA3ProjectileUpdate::ra3ShieldGoOff(const Coord3D &at, ObjectID shieldOwner)
{
	if (m_hasDetonated)
		return;
	moveTo(at);
	m_hitShieldFlag = TRUE;
	goOff7ABC50(at, "ran into a shield's sphere", TheGameLogic->findObjectByID(shieldOwner));
}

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
	RA3ObjectExtension::poseVelocity(obj, v, m_stepFrame == now);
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
	m_victimID = armor->getID();
	goOff7ABC50(*a, "pulled onto a black hole armor", armor);
	return 2;
}

//-------------------------------------------------------------------------------------------------
void RA3ProjectileUpdate::ra3MagnetRelease()
{
	m_magnetized = FALSE;
	if (m_hasDetonated)
		return;
	goOff7ABC50(*getObject()->getPosition(), "let go by a black hole armor", nullptr);
}

//-------------------------------------------------------------------------------------------------
Bool RA3ProjectileUpdate::bombFallOn() const
{
	if (!getRA3ProjectileUpdateModuleData()->m_bombFall || !TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_BOMB_FALL_OLD");
	return !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
void RA3ProjectileUpdate::bombLaunch(const Coord3D &aim)
{
	const RA3ProjectileUpdateModuleData *d = getRA3ProjectileUpdateModuleData();
	Object *obj = getObject();
	m_bombFalling = TRUE;
	m_bombTouched = FALSE;
	m_bombDue = 0;
	m_bombLaunchFrame = TheGameLogic->getFrame();
	m_bombSpeed = d->m_bombInitialSpeed;
	m_bombTurned = 0.0f;
	m_bombPos = *obj->getPosition();
	m_bombTarget = m_bombPos;
	m_bombTarget.z = TheTerrainLogic->getGroundHeight(m_bombPos.x, m_bombPos.y);
	if (d->m_launchAtTargetPos)
	{
		Vector3 dir(aim.x - m_bombPos.x, aim.y - m_bombPos.y, aim.z - m_bombPos.z);
		if (dir.Length2() > 0.0001f)
		{
			dir.Normalize();
			Matrix3D mtx;
			mtx.buildTransformMatrix(Vector3(m_bombPos.x, m_bombPos.y, m_bombPos.z), dir);
			obj->setTransformMatrix(&mtx);
		}
	}
	obj->setLayer(TheTerrainLogic->getHighestLayerForDestination(&m_bombPos));
	m_flightPath.clear();
	m_flightPathSegments = 0;
	m_currentFlightPathStep = 0;
	m_flightPathStart = m_bombPos;
	m_flightPathEnd = m_bombTarget;
	if (PhysicsBehavior *physics = obj->getPhysics())
	{
		physics->scrubVelocity2D(0.0f);
		physics->scrubVelocityZ(0.0f);
	}
	if (logDetonations())
	{
		fprintf(stderr, "[ra3projectile] frame %u %s %u falls from %.1f %.1f %.1f (height %.1f), its target point %.1f %.1f %.1f\n",
			TheGameLogic->getFrame(), obj->getTemplate()->getName().str(), (unsigned)obj->getID(), m_bombPos.x, m_bombPos.y,
			m_bombPos.z, bombHeight(), m_bombTarget.x, m_bombTarget.y, m_bombTarget.z);
		const Object *by = TheGameLogic->findObjectByID(m_launcherID);
		if (by != nullptr)
		{
			const Coord3D *at = by->getPosition();
			const Real cs = DETMATH_cosf(by->getOrientation()), sn = DETMATH_sinf(by->getOrientation());
			const Real ex = m_bombPos.x - at->x, ey = m_bombPos.y - at->y;
			fprintf(stderr, "[ra3projectile] frame %u %s %u dropped by %s %u at %.2f %.2f %.2f facing %.4f: %.3f ahead of it, %.3f aside, %.3f under it\n",
				TheGameLogic->getFrame(), obj->getTemplate()->getName().str(), (unsigned)obj->getID(), by->getTemplate()->getName().str(),
				(unsigned)by->getID(), at->x, at->y, at->z, by->getOrientation(), ex * cs + ey * sn, ey * cs - ex * sn, at->z - m_bombPos.z);
		}
	}
}

//-------------------------------------------------------------------------------------------------
Real RA3ProjectileUpdate::bombHeight() const
{
	const PathfindLayerEnum layer = getObject()->getLayer();
	Real floorZ = TheTerrainLogic->getLayerHeight(m_bombPos.x, m_bombPos.y, layer);
	Real waterZ;
	if (layer == LAYER_GROUND && TheTerrainLogic->isUnderwater(m_bombPos.x, m_bombPos.y, &waterZ) && waterZ > floorZ)
		floorZ = waterZ;
	return m_bombPos.z - floorZ;
}

//-------------------------------------------------------------------------------------------------
void RA3ProjectileUpdate::bombGoOff(const char *why)
{
	Object *obj = getObject();
	obj->setPosition(&m_bombPos);
	logDetonation(obj, why, nullptr);
	detonate();
}

static const char *bombDueWhy(Int why)
{
	switch (why)
	{
		case 1: return "fell to its MinDetonationHeight";
		case 2: return "ran into its target";
		default: return "at its target point";
	}
}

//-------------------------------------------------------------------------------------------------
void RA3ProjectileUpdate::bombDueNow(Int why)
{
	m_bombDue = why;
	m_bombPrev = m_bombPos;
	if (logDetonations())
		fprintf(stderr, "[ra3projectile] frame %u %s %u %s: due at its next update\n", TheGameLogic->getFrame(),
			getObject()->getTemplate()->getName().str(), (unsigned)getObject()->getID(), bombDueWhy(why));
}

//-------------------------------------------------------------------------------------------------
Bool RA3ProjectileUpdate::asksItself() const
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_BOMB_TOUCH_OLD");
	return Sage::isRedAlert3Family() && !(old != nullptr && old[0] == '1') &&
		getRA3ProjectileUpdateModuleData()->m_stateMachine != RA3ProjectileUpdateModuleData::SM_NONE;
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3ProjectileUpdate::bombUpdate()
{
	const RA3ProjectileUpdateModuleData *d = getRA3ProjectileUpdateModuleData();
	Object *obj = getObject();
	if (m_hasDetonated || TheGameLogic->getFrame() <= m_bombLaunchFrame)
		return UPDATE_SLEEP_NONE;
	Coord3D atShield;
	if (m_bombStepped && RA3ShieldSphereUpdate::ra3SweepHit(obj, m_bombPrev, m_bombPos, atShield))
	{
		m_bombPos = atShield;
		bombGoOff("ran into a shield's sphere");
		return UPDATE_SLEEP_NONE;
	}
	if (m_bombDue != 0)
	{
		bombGoOff(bombDueWhy(m_bombDue));
		return UPDATE_SLEEP_NONE;
	}
	if (bombHeight() <= d->m_minDetonationHeight)
	{
		bombDueNow(1);
		return UPDATE_SLEEP_NONE;
	}
	const Object *bombTarget = TheGameLogic->findObjectByID(m_victimID);
	if (bombTarget != nullptr && (asksItself() ? RA3ContactManager::meet(obj, bombTarget, 0) : m_bombTouched))
	{
		bombDueNow(2);
		return UPDATE_SLEEP_NONE;
	}
	const Real dx = m_bombTarget.x - m_bombPos.x, dy = m_bombTarget.y - m_bombPos.y, dz = m_bombTarget.z - m_bombPos.z;
	if (dx * dx + dy * dy + dz * dz <= d->m_minTargetDistance * d->m_minTargetDistance)
	{
		bombDueNow(3);
		return UPDATE_SLEEP_NONE;
	}
	m_bombSpeed = m_bombSpeed + d->m_bombAccel;
	if (m_bombSpeed > d->m_bombTerminal)
		m_bombSpeed = d->m_bombTerminal;
	m_bombPrev = m_bombPos;
	m_bombStepped = TRUE;
	m_bombPos.z -= m_bombSpeed;
	Matrix3D mtx = *obj->getTransformMatrix();
	if (d->m_bombRotSpeed != 0.0f && m_bombTurned < d->m_bombTerminalRot)
	{
		const Real step = d->m_bombRotSpeed * (1.0f / 15.0f);
		m_bombTurned += step;
		mtx.Rotate_Y(DETMATH_sinf(step), DETMATH_cosf(step));
	}
	mtx.Set_Translation(Vector3(m_bombPos.x, m_bombPos.y, m_bombPos.z));
	obj->setTransformMatrix(&mtx);
	obj->setLayer(TheTerrainLogic->getHighestLayerForDestination(&m_bombPos));
	if (PhysicsBehavior *physics = obj->getPhysics())
	{
		physics->scrubVelocity2D(0.0f);
		physics->scrubVelocityZ(0.0f);
	}
	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3ProjectileUpdate::update()
{
	const RA3ProjectileUpdateModuleData *d = getRA3ProjectileUpdateModuleData();

	if (m_flungActive)
		return flungUpdate();
	if (m_launcherID == INVALID_ID && !m_bombFalling && !m_lineFlying && m_flightPath.empty())
		return UPDATE_SLEEP_FOREVER;
	if (m_captured)
		return UPDATE_SLEEP_NONE;
	m_stepFrame = TheGameLogic->getFrame();
	if (!m_lineFlying)
		lineAdvance();

	if (m_lifespanFrame != 0 && TheGameLogic->getFrame() >= m_lifespanFrame)
	{
		logDetonation(getObject(), "its lifetime ran out", nullptr);
		detonate();
		return UPDATE_SLEEP_NONE;
	}

	if (m_bombFalling)
		return bombUpdate();
	if (m_lineFlying)
		return lineUpdate();

	if (m_currentFlightPathStep >= (Int)m_flightPath.size())
	{
		if (m_hasLocalAim)
		{
			Coord3D at = m_flightPathEnd;
			if (!ra3ContactEndOn() && !m_aimFixed)
				if (const Object *victim = TheGameLogic->findObjectByID(m_victimID))
					ra3ContactLocalToWorld(victim, m_localAim, at);
			getObject()->setPosition(&at);
		}
		logDetonation(getObject(), "at the end of its flight", nullptr);
		detonate();
		return UPDATE_SLEEP_NONE;
	}

	if (m_victimID != INVALID_ID && d->m_flightPathAdjustDistPerFrame > 0.0f)
	{
		Object *victim = TheGameLogic->findObjectByID(m_victimID);
		if (victim && !(m_hasLocalAim && m_aimFixed))
		{
			Coord3D newVictimPos;
			victim->getGeometryInfo().getCenterPosition(*victim->getPosition(), newVictimPos);
			Coord3D ra3Aim;
			if (m_hasLocalAim)
				ra3ContactLocalToWorld(victim, m_localAim, newVictimPos);
			else if (ra3AimAtGeometry(victim, ra3Aim))
				newVictimPos = ra3Aim;
			Coord3D delta;
			delta.x = newVictimPos.x - m_flightPathEnd.x;
			delta.y = newVictimPos.y - m_flightPathEnd.y;
			delta.z = newVictimPos.z - m_flightPathEnd.z;
			Real distVictimMovedSqr = sqr(delta.x) + sqr(delta.y) + sqr(delta.z);
			if (distVictimMovedSqr > 0.1f)
			{
				Real distVictimMoved = sqrtf(distVictimMovedSqr);
				if (distVictimMoved > d->m_flightPathAdjustDistPerFrame)
					distVictimMoved = d->m_flightPathAdjustDistPerFrame;
				delta.normalize();
				m_flightPathEnd.x += distVictimMoved * delta.x;
				m_flightPathEnd.y += distVictimMoved * delta.y;
				m_flightPathEnd.z += distVictimMoved * delta.z;
				if (!calcFlightPath(false))
				{
					detonate();
					return UPDATE_SLEEP_NONE;
				}
			}
		}
	}

	Coord3D flightStep = m_flightPath[m_currentFlightPathStep];
	Real seaZ;
	if (TheGlobalData->m_ra3Only && m_victimID == INVALID_ID && TheTerrainLogic->isUnderwater(flightStep.x, flightStep.y, &seaZ) &&
	    flightStep.z < seaZ)
		flightStep.z = seaZ;
	if (TheGlobalData->m_ra3Only)
		if (PhysicsBehavior *physics = getObject()->getPhysics())
			physics->scrubVelocityZ(0.0f);

	if (d->m_orientToFlightPath && !d->m_tumbleRandomly)
	{
		if (m_currentFlightPathStep > 0)
		{
			Coord3D prevPos = m_flightPath[m_currentFlightPathStep - 1];
			Vector3 curDir(flightStep.x - prevPos.x, flightStep.y - prevPos.y, flightStep.z - prevPos.z);
			curDir.Normalize();
			Matrix3D orientMtx;
			orientMtx.buildTransformMatrix(Vector3(flightStep.x, flightStep.y, flightStep.z), curDir);
			getObject()->setTransformMatrix(&orientMtx);
		}
		else
		{
			Coord3D prevPos;
			Coord3D curPos;
			if (m_flightPath.size() >= 2)
			{
				prevPos = m_flightPath[0];
				curPos = m_flightPath[1];
			}
			else
			{
				prevPos = m_flightPathStart;
				curPos = m_flightPathEnd;
				flightStep = m_flightPathEnd;
			}
			Vector3 curDir(curPos.x - prevPos.x, curPos.y - prevPos.y, curPos.z - prevPos.z);
			curDir.Normalize();
			Matrix3D orientMtx;
			orientMtx.buildTransformMatrix(Vector3(flightStep.x, flightStep.y, flightStep.z), curDir);
			getObject()->setTransformMatrix(&orientMtx);
		}
	}
	else
	{
		getObject()->setPosition(&flightStep);
	}

	PathfindLayerEnum oldLayer = getObject()->getLayer();
	PathfindLayerEnum newLayer = TheTerrainLogic->getHighestLayerForDestination(getObject()->getPosition());
	getObject()->setLayer(newLayer);

	if (oldLayer != LAYER_GROUND && newLayer == LAYER_GROUND && !ra3V4AimOn())
	{
		Coord3D tmp = *getObject()->getPosition();
		tmp.z = 9999.0f;
		PathfindLayerEnum testLayer = TheTerrainLogic->getHighestLayerForDestination(&tmp);
		if (testLayer == oldLayer)
		{
			const Real FUDGE = 2.0f;
			tmp.z = TheTerrainLogic->getLayerHeight(tmp.x, tmp.y, testLayer) + FUDGE;
			getObject()->setPosition(&tmp);
			detonate();
			return UPDATE_SLEEP_NONE;
		}
	}

	++m_currentFlightPathStep;
	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
void RA3ProjectileUpdate::crc(Xfer *xfer)
{
	UpdateModule::crc(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3ProjectileUpdate::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 1;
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
}

//-------------------------------------------------------------------------------------------------
void RA3ProjectileUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();

	if (m_flightPathSegments > 0)
		calcFlightPath(false);
	if (m_registered)
		RA3ShieldSphereUpdate::ra3RegisterShot(getObject());
}
