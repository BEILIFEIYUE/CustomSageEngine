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

// RA3BezierProjectileUpdate.cpp -- unified Red Alert 3 / SAGE BezierProjectileBehavior
// (IDA RA3 1.12: 0x00488FE0, 0x0074B390, 0x007B0040, 0x0077B6C0, 0x00760FB0, 0x007D8670,
// 0x006E0FB0, 0x006E0E70, 0x006E1190, 0x006E1290, 0x007C3640, 0x007B0420, 0x007A02F0, 0x007B0F10)

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/LogicSwitch.h"

#include "Common/BezierSegment.h"
#include "Common/GameCommon.h"
#include "Common/GameState.h"
#include "Common/NameKeyGenerator.h"
#include "Common/OpenCNCRules.h"
#include "Common/Player.h"
#include "Common/RandomValue.h"
#include "Common/SageAssetManager.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameClient/RA3FXList/SageFXList.h"
#include "GameLogic/AI.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/RA3FXListBehavior.h"
#include "GameLogic/Module/RA3PhysicsBehavior.h"
#include "GameLogic/Module/RA3BezierProjectileUpdate.h"
#include "GameLogic/Module/RA3MagneticEffectUpdate.h"
#include "GameLogic/Module/RA3ShieldSphereUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3Orders.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/WeaponEffect.h"
#include "WWMath/DetMath.h"
#include "GameLogic/RA3Weapon/RA3Weapon.h"
#include "GameLogic/RA3Weapon/RA3WeaponSet.h"
#include "GameLogic/RA3Weapon/RA3WeaponTemplate.h"
#include "GameLogic/RA3Object/RA3GeometryInfo.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

#define DEFAULT_BEZIER_MAX_LIFESPAN ((UnsignedInt)(10 * LOGICFRAMES_PER_SECOND))

namespace
{
Real surfaceAt(Real x, Real y)
{
	Real z = TheTerrainLogic->getGroundHeight(x, y);
	Real waterZ = 0.0f;
	if (TheTerrainLogic->isUnderwater(x, y, &waterZ) && waterZ > z)
		z = waterZ;
	return z;
}

Real circle2D(const Object *o)
{
	return o->getGeometryInfo().getBoundingCircleRadius();
}

bool logSelfFlight()
{
	static const bool on = getenv("GGC_RA3_ABILITY") && getenv("GGC_RA3_ABILITY")[0] == '1';
	return on;
}

Bool logDetonations()
{
	static const Bool on = getenv("GGC_RA3_EFFECTS") && getenv("GGC_RA3_EFFECTS")[0] == '2';
	return on;
}

void logDetonation(const Object *projectile, const char *why, const Object *other)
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

bool thrownOld()
{
	const bool old = GGC_LOGIC_ENV("GGC_RA3_THROWN_OLD") && GGC_LOGIC_ENV("GGC_RA3_THROWN_OLD")[0] == '1';
	return old;
}

bool bezierOld()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_BEZIER_OLD");
	return old != nullptr && old[0] == '1';
}

Bool ra3BezierTargetOffsetOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_BEZIER_TARGET_OFFSET_OLD");
	return TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(old && old[0] == '1');
}

Bool ra3DetonateKillFlag()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_PROJ_BODY_OLD");
	return TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

Bool ra3MaxDistOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_PROJ_MAXDIST_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

Bool ra3BezierAdjustOn(const RA3BezierProjectileUpdateModuleData *d)
{
	if (d->m_ra3FlightPathAdjustRaw < 0.0f || !RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_BEZIER_ADJUST_OLD");
	return !(old != nullptr && old[0] == '1');
}

Bool ra3SelfAdjustOn(const RA3BezierProjectileUpdateModuleData *d)
{
	if (d->m_ra3FlightPathAdjustRaw < 0.0f || !TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_SELF_ADJUST_OLD");
	return !(old != nullptr && old[0] == '1');
}

Bool ra3ContactEndOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_CONTACT_END_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

Bool ra3BezierAdjustLog()
{
	static const Bool on = getenv("GGC_RA3_BEZIER_ADJUST_LOG") && getenv("GGC_RA3_BEZIER_ADJUST_LOG")[0] == '1';
	return on;
}

bool ra3BiteSplitLog()
{
	static const bool on = getenv("GGC_RA3_BITE_SPLIT_LOG") && getenv("GGC_RA3_BITE_SPLIT_LOG")[0] == '1';
	return on;
}

/** Deterministic per-projectile [0, 1) fraction for standalone shots so FlightPathAdjust / save-load
	* path rebuilds keep identical heights & sideways drift without consuming GameLogic RNG draws. */
Real shotFraction(ObjectID id, UnsignedInt salt)
{
	UnsignedInt h = (UnsignedInt)id * 0x9E3779B1u + salt * 0x85EBCA77u;
	h ^= h >> 15;
	h *= 0x2C1B3C6Du;
	h ^= h >> 12;
	h *= 0x297A2D39u;
	h ^= h >> 15;
	return (Real)(h & 0xFFFFFFu) / (Real)0x1000000u;
}

/** IDA 0x006E0E00: height above water (if underwater) or ground <= 20.0f */
Bool isNearSurface20(const Object *obj)
{
	if (!obj || !TheTerrainLogic)
		return TRUE;
	const Coord3D *p = obj->getPosition();
	const Real surfZ = surfaceAt(p->x, p->y);
	return (p->z - surfZ) <= 20.0f;
}
} // namespace

//-------------------------------------------------------------------------------------------------
RA3BezierProjectileUpdateModuleData::RA3BezierProjectileUpdateModuleData()
	: m_maxLifespan(DEFAULT_BEZIER_MAX_LIFESPAN)
{
}

//-------------------------------------------------------------------------------------------------
void RA3BezierProjectileUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "MaxLifespan", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3BezierProjectileUpdateModuleData, m_maxLifespan) },
		{ "FirstHeight", INI::parseReal, nullptr, offsetof(RA3BezierProjectileUpdateModuleData, m_firstHeight) },
		{ "FirstHeightMax", INI::parseReal, nullptr, offsetof(RA3BezierProjectileUpdateModuleData, m_firstHeightMax) },
		{ "SecondHeight", INI::parseReal, nullptr, offsetof(RA3BezierProjectileUpdateModuleData, m_secondHeight) },
		{ "SecondHeightMax", INI::parseReal, nullptr, offsetof(RA3BezierProjectileUpdateModuleData, m_secondHeightMax) },
		{ "FirstPercentIndent", INI::parsePercentToReal, nullptr, offsetof(RA3BezierProjectileUpdateModuleData, m_firstPercentIndent) },
		{ "SecondPercentIndent", INI::parsePercentToReal, nullptr, offsetof(RA3BezierProjectileUpdateModuleData, m_secondPercentIndent) },
		{ "RA3FirstPercentIndentRaw", INI::parseReal, nullptr, offsetof(RA3BezierProjectileUpdateModuleData, m_ra3FirstPercentIndentRaw) },
		{ "RA3SecondPercentIndentRaw", INI::parseReal, nullptr, offsetof(RA3BezierProjectileUpdateModuleData, m_ra3SecondPercentIndentRaw) },
		{ "IgnoreTerrainHeight", INI::parseBool, nullptr, offsetof(RA3BezierProjectileUpdateModuleData, m_ignoreTerrainHeight) },
		{ "FirstPercentHeight", INI::parseReal, nullptr, offsetof(RA3BezierProjectileUpdateModuleData, m_firstPercentHeight) },
		{ "SecondPercentHeight", INI::parseReal, nullptr, offsetof(RA3BezierProjectileUpdateModuleData, m_secondPercentHeight) },
		{ "CurveFlattenMinDist", INI::parseReal, nullptr, offsetof(RA3BezierProjectileUpdateModuleData, m_curveFlattenMinDist) },
		{ "RA3CurveFlattenMinDist", INI::parseReal, nullptr, offsetof(RA3BezierProjectileUpdateModuleData, m_curveFlattenMinDist) },
		{ "SidewaysDrift", INI::parseReal, nullptr, offsetof(RA3BezierProjectileUpdateModuleData, m_sidewaysDrift) },
		{ "PingPongSidewaysDrift", INI::parseBool, nullptr, offsetof(RA3BezierProjectileUpdateModuleData, m_pingPongSidewaysDrift) },
		{ "MaxPathPoints", INI::parseInt, nullptr, offsetof(RA3BezierProjectileUpdateModuleData, m_maxPathPoints) },
		{ "RA3MaxPathPoints", INI::parseInt, nullptr, offsetof(RA3BezierProjectileUpdateModuleData, m_maxPathPoints) },
		{ "Acceleration", INI::parseAccelerationReal, nullptr, offsetof(RA3BezierProjectileUpdateModuleData, m_acceleration) },
		{ "RA3Acceleration", INI::parseAccelerationReal, nullptr, offsetof(RA3BezierProjectileUpdateModuleData, m_acceleration) },
		{ "FireStraightThenCurve", INI::parseBool, nullptr, offsetof(RA3BezierProjectileUpdateModuleData, m_fireStraightThenCurve) },
		{ "StraightDistance", INI::parseReal, nullptr, offsetof(RA3BezierProjectileUpdateModuleData, m_straightDistance) },
		{ "FlightPathAdjustDistPerSecond", INI::parseVelocityReal, nullptr, offsetof(RA3BezierProjectileUpdateModuleData, m_flightPathAdjustDistPerFrame) },
		{ "RA3FlightPathAdjustRaw", INI::parseReal, nullptr, offsetof(RA3BezierProjectileUpdateModuleData, m_ra3FlightPathAdjustRaw) },
		{ "DontTrackTarget", INI::parseBool, nullptr, offsetof(RA3BezierProjectileUpdateModuleData, m_dontTrackTarget) },
		{ "AdjustStraightOnly", INI::parseBool, nullptr, offsetof(RA3BezierProjectileUpdateModuleData, m_adjustStraightOnly) },
		{ "IgnoreContactPoints", INI::parseBool, nullptr, offsetof(RA3BezierProjectileUpdateModuleData, m_ignoreContactPoints) },
		{ "RA3IgnoreContactPoints", INI::parseBool, nullptr, offsetof(RA3BezierProjectileUpdateModuleData, m_ignoreContactPoints) },
		{ "UseAttachPosOnVictim", INI::parseBool, nullptr, offsetof(RA3BezierProjectileUpdateModuleData, m_useAttachPosOnVictim) },
		{ "TargetVectorOffset", INI::parseReal, nullptr, offsetof(RA3BezierProjectileUpdateModuleData, m_targetVectorOffset) },
		{ "RA3TargetVectorOffset", INI::parseReal, nullptr, offsetof(RA3BezierProjectileUpdateModuleData, m_targetVectorOffset) },
		{ "TargetOffsetAlongVec", INI::parseBool, nullptr, offsetof(RA3BezierProjectileUpdateModuleData, m_targetOffsetAlongVec) },
		{ "RA3TargetOffsetAlongVec", INI::parseBool, nullptr, offsetof(RA3BezierProjectileUpdateModuleData, m_targetOffsetAlongVec) },
		{ "Torpedo", INI::parseBool, nullptr, offsetof(RA3BezierProjectileUpdateModuleData, m_torpedo) },
		{ "RA3Torpedo", INI::parseBool, nullptr, offsetof(RA3BezierProjectileUpdateModuleData, m_torpedo) },
		{ "OrientToFlightPath", INI::parseBool, nullptr, offsetof(RA3BezierProjectileUpdateModuleData, m_orientToFlightPath) },
		{ "RA3OrientToFlightPath", INI::parseBool, nullptr, offsetof(RA3BezierProjectileUpdateModuleData, m_orientToFlightPath) },
		{ "TumbleRandomly", INI::parseBool, nullptr, offsetof(RA3BezierProjectileUpdateModuleData, m_tumbleRandomly) },
		{ "CrushStyle", INI::parseBool, nullptr, offsetof(RA3BezierProjectileUpdateModuleData, m_crushStyle) },
		{ "DontSetNoAttackStatus", INI::parseBool, nullptr, offsetof(RA3BezierProjectileUpdateModuleData, m_dontSetNoAttackStatus) },
		{ "DetonateCallsKill", INI::parseBool, nullptr, offsetof(RA3BezierProjectileUpdateModuleData, m_detonateCallsKill) },
		{ "NoDetonate", INI::parseBool, nullptr, offsetof(RA3BezierProjectileUpdateModuleData, m_noDetonate) },
		{ "DieOnImpact", INI::parseBool, nullptr, offsetof(RA3BezierProjectileUpdateModuleData, m_dieOnImpact) },
		{ "DontDieOnDetonate", INI::parseBool, nullptr, offsetof(RA3BezierProjectileUpdateModuleData, m_dontDieOnDetonate) },
		{ "DetonateOnApex", INI::parseBool, nullptr, offsetof(RA3BezierProjectileUpdateModuleData, m_detonateOnApex) },
		{ "RA3DetonateOnApex", INI::parseBool, nullptr, offsetof(RA3BezierProjectileUpdateModuleData, m_detonateOnApex) },
		{ "OnlyOnCollision", INI::parseBool, nullptr, offsetof(RA3BezierProjectileUpdateModuleData, m_onlyOnCollision) },
		{ "MaxDistanceToTravel", INI::parseReal, nullptr, offsetof(RA3BezierProjectileUpdateModuleData, m_maxDistanceToTravel) },
		{ "RA3MaxDistanceToTravel", INI::parseReal, nullptr, offsetof(RA3BezierProjectileUpdateModuleData, m_maxDistanceToTravel) },
		{ "MaxDistanceReachedFX", SageFXListStore::parseRA3FXList, nullptr, offsetof(RA3BezierProjectileUpdateModuleData, m_maxDistanceReachedFX) },
		{ "RA3MaxDistanceReachedFX", SageFXListStore::parseRA3FXList, nullptr, offsetof(RA3BezierProjectileUpdateModuleData, m_maxDistanceReachedFX) },
		{ "GroundHitFX", SageFXListStore::parseRA3FXList, nullptr, offsetof(RA3BezierProjectileUpdateModuleData, m_groundHitFX) },
		{ "RA3GroundHitFX", SageFXListStore::parseRA3FXList, nullptr, offsetof(RA3BezierProjectileUpdateModuleData, m_groundHitFX) },
		{ "GroundHitWeapon", INI::parseWeaponTemplate, nullptr, offsetof(RA3BezierProjectileUpdateModuleData, m_groundHitWeapon) },
		{ "BounceCount", INI::parseInt, nullptr, offsetof(RA3BezierProjectileUpdateModuleData, m_bounceCount) },
		{ "BounceDistance", INI::parseReal, nullptr, offsetof(RA3BezierProjectileUpdateModuleData, m_bounceDistance) },
		{ "BounceFirstHeight", INI::parseReal, nullptr, offsetof(RA3BezierProjectileUpdateModuleData, m_bounceFirstHeight) },
		{ "BounceSecondHeight", INI::parseReal, nullptr, offsetof(RA3BezierProjectileUpdateModuleData, m_bounceSecondHeight) },
		{ "BounceFirstPercentIndent", INI::parseReal, nullptr, offsetof(RA3BezierProjectileUpdateModuleData, m_bounceFirstPercentIndent) },
		{ "BounceSecondPercentIndent", INI::parseReal, nullptr, offsetof(RA3BezierProjectileUpdateModuleData, m_bounceSecondPercentIndent) },
		{ "GroundBounceFX", SageFXListStore::parseRA3FXList, nullptr, offsetof(RA3BezierProjectileUpdateModuleData, m_groundBounceFX) },
		{ "GroundBounceWeapon", INI::parseWeaponTemplate, nullptr, offsetof(RA3BezierProjectileUpdateModuleData, m_groundBounceWeapon) },
		{ "FinalStuckTime", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3BezierProjectileUpdateModuleData, m_finalStuckTime) },
		{ "PreLandingStateTime", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3BezierProjectileUpdateModuleData, m_preLandingStateTime) },
		{ "GarrisonHitKillRequiredKindOf", KindOfMaskType::parseFromINI, nullptr, offsetof(RA3BezierProjectileUpdateModuleData, m_garrisonHitKillKindof) },
		{ "GarrisonHitKillForbiddenKindOf", KindOfMaskType::parseFromINI, nullptr, offsetof(RA3BezierProjectileUpdateModuleData, m_garrisonHitKillKindofNot) },
		{ "GarrisonHitKillCount", INI::parseUnsignedInt, nullptr, offsetof(RA3BezierProjectileUpdateModuleData, m_garrisonHitKillCount) },
		{ "GarrisonHitKillFX", SageFXListStore::parseRA3FXList, nullptr, offsetof(RA3BezierProjectileUpdateModuleData, m_garrisonHitKillFX) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
Bool RA3BezierProjectileUpdate::s_detonating = FALSE;
Int RA3BezierProjectileUpdate::s_ra3SplitPhase = 0;
const WeaponTemplate *RA3BezierProjectileUpdate::s_ra3SplitWeapon = nullptr;
Bool RA3BezierProjectileUpdate::s_ra3LandNow = FALSE;

//-------------------------------------------------------------------------------------------------
RA3BezierProjectileUpdate::RA3BezierProjectileUpdate( Thing *thing, const ModuleData *moduleData )
	: UpdateModule( thing, moduleData )
{
	m_ra3LocalAim.zero();
	m_ra3TargetVecLocal.zero();
	m_flightPathStart.zero();
	m_flightPathEnd.zero();
	m_ra3LaunchFrom.zero();
	m_ra3Step.zero();
	// IDA 0x0074B390: units carrying BezierProjectileBehavior start asleep until launched;
	// standalone KINDOF_PROJECTILE objects are launched immediately on creation and keep
	// standard frame-wake parity with DumbProjectileBehavior.
	if (!getObject()->isKindOf(KINDOF_PROJECTILE))
		setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
}

//-------------------------------------------------------------------------------------------------
RA3BezierProjectileUpdate::~RA3BezierProjectileUpdate()
{
}

//-------------------------------------------------------------------------------------------------
RA3BezierProjectileUpdate *RA3BezierProjectileUpdate::of(const Object *obj)
{
	static const NameKeyType key = NAMEKEY("RA3BezierProjectileUpdate");
	return obj ? static_cast<RA3BezierProjectileUpdate *>(const_cast<Object *>(obj)->findUpdateModule(key)) : nullptr;
}

//-------------------------------------------------------------------------------------------------
ProjectileUpdateInterface *RA3BezierProjectileUpdate::getProjectileUpdateInterface()
{
	return getObject()->isKindOf(KINDOF_PROJECTILE) ? this : nullptr;
}

//-------------------------------------------------------------------------------------------------
DisabledMaskType RA3BezierProjectileUpdate::getDisabledTypesToProcess() const
{
	return getObject()->isKindOf(KINDOF_PROJECTILE) ? DISABLEDMASK_NONE : MAKE_DISABLED_MASK(DISABLED_HELD);
}

//-------------------------------------------------------------------------------------------------
Bool RA3BezierProjectileUpdate::ra3BiteSplitOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_BITE_SPLIT_OLD");
	return TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
Bool RA3BezierProjectileUpdate::ra3SelfWarheadNowOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_SELF_WARHEAD_NOW_OLD");
	return TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
Bool RA3BezierProjectileUpdate::ra3FlightAxis(const Object *obj, Coord3D &axis)
{
	const RA3BezierProjectileUpdate *self = of(obj);
	if (self == nullptr || !self->getRA3BezierProjectileUpdateModuleData()->m_orientToFlightPath)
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
void RA3BezierProjectileUpdate::ra3FireHalf(const WeaponTemplate *w, const Object *source, const Object *victim,
	const Coord3D &at, const WeaponBonus &bonus)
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
	RA3WeaponTemplate::of(w).ra3DealNow(source->getID(), victim ? victim->getID() : INVALID_ID, victim ? victim->getPosition() : &at, bonus);
	s_ra3SplitPhase = 0;
	s_ra3SplitWeapon = nullptr;
}

//=================================================================================================
// Standalone KINDOF_PROJECTILE Bezier flight (IDA 0x007B0040 / 0x0077B6C0 / 0x00760FB0 / 0x007D8670)
//=================================================================================================

//-------------------------------------------------------------------------------------------------
void RA3BezierProjectileUpdate::projectileLaunchAtObjectOrPosition(
	const Object *victim,
	const Coord3D *victimPos,
	const Object *launcher,
	WeaponSlotType wslot,
	Int specificBarrelToUse,
	const WeaponTemplate *detWeap,
	const ParticleSystemTemplate *exhaustSysOverride)
{
	const RA3BezierProjectileUpdateModuleData *d = getRA3BezierProjectileUpdateModuleData();

	DEBUG_ASSERTCRASH(specificBarrelToUse >= 0, ("specificBarrelToUse must now be explicit"));

	m_isSelfFlight = FALSE;
	m_state = STATE_FLYING;
	m_hasDetonated = FALSE;
	m_bounceCount = 0;
	m_hitTargets.clear();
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
		m_ra3BirthFrame = TheGameLogic->getFrame();
		m_ra3LaunchFrom = launcher != nullptr ? *launcher->getPosition() : *projectile->getPosition();
		if (RA3ShieldSphereUpdate::ra3SweepOn() && !m_hasDetonated)
			m_ra3Registered = RA3ShieldSphereUpdate::ra3RegisterShot(projectile);
	}
}

//-------------------------------------------------------------------------------------------------
void RA3BezierProjectileUpdate::projectileFireAtObjectOrPosition(
	const Object *victim,
	const Coord3D *victimPos,
	const WeaponTemplate *detWeap,
	const ParticleSystemTemplate *exhaustSysOverride)
{
	(void)exhaustSysOverride;
	const RA3BezierProjectileUpdateModuleData *d = getRA3BezierProjectileUpdateModuleData();
	Object *projectile = getObject();
	const Real weaponSpeed = detWeap ? detWeap->getWeaponSpeed() : 0.0f;
	const Real minWeaponSpeed = detWeap ? detWeap->getMinWeaponSpeed() : 0.0f;

	m_isSelfFlight = FALSE;
	m_state = STATE_FLYING;
	m_ra3HasTargetVecOffset = FALSE;
	m_ra3TargetVecLocal.zero();

	Coord3D victimPosToUse;
	if (victim)
	{
		if (ra3BezierTargetOffsetOn() && d->m_targetOffsetAlongVec)
		{
			const Coord3D *pp = projectile->getPosition();
			const Coord3D *tp = victim->getPosition();
			const Real vx = pp->x - tp->x, vy = pp->y - tp->y, vz = pp->z - tp->z;
			const Real vlenSq = vx * vx + vy * vy + vz * vz;
			victimPosToUse = *pp;
			if (vlenSq > 0.0001f)
			{
				const Real inv = 1.0f / sqrtf(vlenSq);
				victimPosToUse.x = tp->x + vx * inv * d->m_targetVectorOffset;
				victimPosToUse.y = tp->y + vy * inv * d->m_targetVectorOffset;
				victimPosToUse.z = tp->z + vz * inv * d->m_targetVectorOffset;
			}
			const Real ang = victim->getOrientation();
			const Real c = Cos(ang), sn = Sin(ang);
			const Real ldx = victimPosToUse.x - tp->x, ldy = victimPosToUse.y - tp->y;
			m_ra3TargetVecLocal.x = ldx * c + ldy * sn;
			m_ra3TargetVecLocal.y = -ldx * sn + ldy * c;
			m_ra3TargetVecLocal.z = victimPosToUse.z - tp->z;
			m_ra3HasTargetVecOffset = TRUE;
			m_ra3HasLocalAim = TRUE;
			m_ra3AimFixed = victim->isKindOf(KINDOF_STRUCTURE) || victim->isKindOf(KINDOF_IMMOBILE);
			m_ra3LocalAim = m_ra3TargetVecLocal;
		}
		else
		{
			victim->getGeometryInfo().getCenterPosition(*victim->getPosition(), victimPosToUse);
			Coord3D ra3Aim;
			if (ra3AimAtGeometry(victim, ra3Aim))
				victimPosToUse = ra3Aim;
			const Weapon *ra3Firing = RA3Weapon::ra3FiringNow();
			if (ra3Firing != nullptr && RA3Weapon::orNone(ra3Firing).ra3AimsAtBase())
			{
				victimPosToUse = *victim->getPosition();
				m_ra3HasLocalAim = TRUE;
				m_ra3AimFixed = FALSE;
				m_ra3LocalAim.zero();
			}
			else
			{
				ra3PickAim(victim, detWeap, victimPosToUse);
			}
		}
	}
	else
	{
		victimPosToUse = victimPos ? *victimPos : *projectile->getPosition();
		m_ra3HasLocalAim = FALSE;
	}

	// IDA 0x0077B6C0: CRUSH_STYLE (0x8) snaps ground height on land
	if (d->m_crushStyle && !victim && TheTerrainLogic && RA3Pathfinder::ra3Rules4Game() && !bezierOld() &&
		!TheTerrainLogic->isUnderwater(victimPosToUse.x, victimPosToUse.y))
	{
		victimPosToUse.z = TheTerrainLogic->getGroundHeight(victimPosToUse.x, victimPosToUse.y);
	}

	if (detWeap && detWeap->isScaleWeaponSpeed())
	{
		const Real minRange = detWeap->getMinimumAttackRange();
		const Real maxRange = detWeap->getUnmodifiedAttackRange();
		const Real range = (Real)sqrt(ThePartitionManager->getDistanceSquared(projectile, &victimPosToUse, FROM_CENTER_2D));
		const Real rangeRatio = (maxRange > minRange) ? ((range - minRange) / (maxRange - minRange)) : 1.0f;
		m_flightPathSpeed = (rangeRatio * (weaponSpeed - minWeaponSpeed)) + minWeaponSpeed;
	}
	else
	{
		m_flightPathSpeed = weaponSpeed;
	}

	PhysicsBehavior *physics = projectile->getPhysics();
	// (7D8670) TUMBLE_RANDOMLY only keeps it from turning along its path: nothing turns it, nothing is drawn
	if (d->m_tumbleRandomly && physics && !RA3PhysicsBehavior::ra3NewUpdate())
	{
		physics->setPitchRate(GameLogicRandomValueReal(-1.0f / PI, 1.0f / PI));
		physics->setYawRate(GameLogicRandomValueReal(-1.0f / PI, 1.0f / PI));
		physics->setRollRate(GameLogicRandomValueReal(-1.0f / PI, 1.0f / PI));
	}

	m_flightPathStart = *projectile->getPosition();
	m_flightPathEnd = victimPosToUse;
	m_fireStraightActive = d->m_fireStraightThenCurve;
	if (!calcFlightPath(true))
	{
		m_state = STATE_IDLE;
		TheGameLogic->destroyObject(projectile);
		return;
	}
	m_currentFlightPathStep = 0;
	m_ra3Speed = 0.0f;
	m_ra3Gone = 0.0f;
	m_ra3Travelled = 0.0f;
	m_ra3AtSpeed = d->m_acceleration <= 0.0f;
	m_ra3Step.zero();
}

//-------------------------------------------------------------------------------------------------
void RA3BezierProjectileUpdate::ra3PickAim(const Object *victim, const WeaponTemplate *weapon, Coord3D &aim)
{
	m_ra3HasLocalAim = FALSE;
	m_ra3AimFixed = FALSE;
	const Object *launcher = TheGameLogic->findObjectByID(m_launcherID);
	const Coord3D *from = launcher != nullptr ? launcher->getPosition() : getObject()->getPosition();
	Coord3D local;
	Bool fixed = FALSE;
	const Weapon *ra3Firing = RA3Weapon::ra3FiringNow();
	const Bool ra3Took = ra3Firing != nullptr && RA3Weapon::orNone(ra3Firing).ra3TakeAim(victim, local, fixed);
	if (!ra3Took && !ra3PickContactPoint(from, victim, &RA3WeaponTemplate::of(weapon), getRA3BezierProjectileUpdateModuleData()->m_ignoreContactPoints, local, fixed))
		return;
	m_ra3HasLocalAim = TRUE;
	m_ra3AimFixed = fixed;
	m_ra3LocalAim = local;
	ra3ContactLocalToWorld(victim, local, aim);
	if (getenv("GGC_RA3_CONTACT_LOG") != nullptr)
		fprintf(stderr, "[contact] f%u %s %u -> %s %u (%zu points%s): from %.1f %.1f %.1f, local %.1f %.1f %.1f, at %.1f %.1f %.1f (victim at %.1f %.1f %.1f)\n",
			TheGameLogic->getFrame(), getObject()->getTemplate()->getName().str(), (unsigned)getObject()->getID(),
			victim->getTemplate()->getName().str(), (unsigned)victim->getID(), RA3GeometryInfo::of(victim->getTemplate()).getContactPoints().size(),
			fixed ? ", fixed" : "", from->x, from->y, from->z, local.x, local.y, local.z, aim.x, aim.y, aim.z,
			victim->getPosition()->x, victim->getPosition()->y, victim->getPosition()->z);
}

//-------------------------------------------------------------------------------------------------
void RA3BezierProjectileUpdate::ra3Redirect(const Object *victim)
{
	if (m_isSelfFlight || !victim || m_victimID == victim->getID() || m_flightPath.empty())
		return;
	m_victimID = victim->getID();
	m_flightPathStart = *getObject()->getPosition();
	victim->getGeometryInfo().getCenterPosition(*victim->getPosition(), m_flightPathEnd);
	Coord3D ra3Aim;
	if (ra3AimAtGeometry(victim, ra3Aim))
		m_flightPathEnd = ra3Aim;
	ra3PickAim(victim, m_detonationWeaponTmpl, m_flightPathEnd);
	if (calcFlightPath(true))
	{
		m_currentFlightPathStep = 0;
		m_ra3Gone = 0.0f;
	}
}

//-------------------------------------------------------------------------------------------------
Bool RA3BezierProjectileUpdate::calcFlightPath(Bool recalcNumSegments)
{
	const RA3BezierProjectileUpdateModuleData *d = getRA3BezierProjectileUpdateModuleData();

	Coord3D controlPoints[4];
	controlPoints[0] = m_flightPathStart;
	controlPoints[3] = m_flightPathEnd;

	Real highestInterveningTerrain = 0.0f;
	const Bool onMap = ThePartitionManager->estimateTerrainExtremesAlongLine(
		controlPoints[0], controlPoints[3], nullptr, &highestInterveningTerrain, nullptr, nullptr);
	if (!onMap)
		return FALSE;

	Vector3 targetVector(
		controlPoints[3].x - controlPoints[0].x,
		controlPoints[3].y - controlPoints[0].y,
		controlPoints[3].z - controlPoints[0].z);
	const Real targetDistance = targetVector.Length();
	targetVector.Normalize();

	Real firstIndent = 0.0f;
	Real secondIndent = 0.0f;
	if (m_bounceCount > 0)
	{
		firstIndent = d->m_bounceFirstPercentIndent;
		secondIndent = d->m_bounceSecondPercentIndent;
	}
	else
	{
		const Bool rawIndent = d->m_ra3FirstPercentIndentRaw >= 0.0f && d->m_ra3SecondPercentIndentRaw >= 0.0f &&
			RA3Pathfinder::ra3Rules4Game() && !(GGC_LOGIC_ENV("GGC_RA3_RAWPCT_INDENT_OLD") && GGC_LOGIC_ENV("GGC_RA3_RAWPCT_INDENT_OLD")[0] == '1');
		firstIndent = rawIndent ? d->m_ra3FirstPercentIndentRaw : d->m_firstPercentIndent;
		secondIndent = rawIndent ? d->m_ra3SecondPercentIndentRaw : d->m_secondPercentIndent;
	}

	// IDA 0x00760FB0: FIRE_STRAIGHT_THEN_CURVE (0x10000) projects P1 along launcher heading
	if (recalcNumSegments && m_bounceCount == 0 && d->m_fireStraightThenCurve && m_fireStraightActive &&
		RA3Pathfinder::ra3Rules4Game() && !bezierOld())
	{
		const Object *dirObj = TheGameLogic->findObjectByID(m_launcherID);
		if (!dirObj)
			dirObj = getObject();
		const Real ang = dirObj->getOrientation();
		const Real c = Cos(ang), sn = Sin(ang);
		controlPoints[1].x = controlPoints[0].x + c * (targetDistance * firstIndent);
		controlPoints[1].y = controlPoints[0].y + sn * (targetDistance * firstIndent);
	}
	else
	{
		const Vector3 firstPointAlongLine = targetVector * (targetDistance * firstIndent);
		controlPoints[1].x = firstPointAlongLine.X + controlPoints[0].x;
		controlPoints[1].y = firstPointAlongLine.Y + controlPoints[0].y;
	}
	const Vector3 secondPointAlongLine = targetVector * (targetDistance * secondIndent);
	controlPoints[2].x = secondPointAlongLine.X + controlPoints[0].x;
	controlPoints[2].y = secondPointAlongLine.Y + controlPoints[0].y;

	// IDA 0x00760FB0: IGNORE_TERRAIN_HEIGHT (0x40) interpolates Z via FirstPercentHeight / SecondPercentHeight
	if (d->m_ignoreTerrainHeight && RA3Pathfinder::ra3Rules4Game() && !bezierOld())
	{
		const Real dz = controlPoints[3].z - controlPoints[0].z;
		controlPoints[1].z = controlPoints[0].z + dz * d->m_firstPercentHeight;
		controlPoints[2].z = controlPoints[0].z + dz * d->m_secondPercentHeight;
	}
	else
	{
		highestInterveningTerrain = max(highestInterveningTerrain, controlPoints[0].z);
		highestInterveningTerrain = max(highestInterveningTerrain, controlPoints[3].z);

		Real firstHeight = 0.0f;
		Real secondHeight = 0.0f;
		const ObjectID shot = getObject()->getID();
		if (m_bounceCount > 0)
		{
			firstHeight = d->m_bounceFirstHeight;
			secondHeight = d->m_bounceSecondHeight;
		}
		else
		{
			firstHeight = d->m_firstHeight;
			secondHeight = d->m_secondHeight;
			if (d->m_firstHeightMax > d->m_firstHeight)
				firstHeight += shotFraction(shot, 1) * (d->m_firstHeightMax - d->m_firstHeight);
			if (d->m_secondHeightMax > d->m_secondHeight)
				secondHeight += shotFraction(shot, 2) * (d->m_secondHeightMax - d->m_secondHeight);
		}

		Real flatten = 1.0f;
		if (d->m_curveFlattenMinDist > 0.0f && targetDistance < d->m_curveFlattenMinDist)
			flatten = targetDistance / d->m_curveFlattenMinDist;
		firstHeight *= flatten;
		secondHeight *= flatten;

		if (m_bounceCount == 0 && d->m_sidewaysDrift != 0.0f)
		{
			const Real across = (Real)sqrt(targetVector.X * targetVector.X + targetVector.Y * targetVector.Y);
			if (across > 0.0f)
			{
				Real drift = d->m_sidewaysDrift * (0.5f + 0.5f * shotFraction(shot, 3)) * flatten;
				const Bool left = d->m_pingPongSidewaysDrift ? (((UnsignedInt)shot & 1u) != 0) : (shotFraction(shot, 4) < 0.5f);
				if (!left)
					drift = -drift;
				const Real dx = -targetVector.Y / across * drift;
				const Real dy = targetVector.X / across * drift;
				controlPoints[1].x += dx;
				controlPoints[1].y += dy;
				controlPoints[2].x += dx;
				controlPoints[2].y += dy;
			}
		}

		controlPoints[1].z = highestInterveningTerrain + firstHeight;
		controlPoints[2].z = highestInterveningTerrain + secondHeight;
	}

	BezierSegment flightCurve(controlPoints);
	if (recalcNumSegments)
	{
		const Real flightDistance = flightCurve.getApproximateLength();
		const Real effSpeed = (m_bounceCount > 0 ? 0.5f * m_flightPathSpeed : m_flightPathSpeed);
		m_flightPathSegments = effSpeed > 0.0f ? (Int)ceil(flightDistance / effSpeed) : 2;
		if (d->m_maxPathPoints > 0)
		{
			if (m_flightPathSegments > d->m_maxPathPoints)
				m_flightPathSegments = d->m_maxPathPoints;
			if (m_flightPathSegments < 2)
				m_flightPathSegments = 2;
		}
	}

	flightCurve.getSegmentPoints(m_flightPathSegments, &m_flightPath);
	DEBUG_ASSERTCRASH(m_flightPathSegments == (Int)m_flightPath.size(), ("m_flightPathSegments mismatch"));

#if defined(RTS_DEBUG)
	if (TheGlobalData->m_debugProjectilePath)
		displayFlightPath();
#endif

	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3BezierProjectileUpdate::recordUniqueHitTarget(ObjectID id)
{
	if (id == INVALID_ID)
		return FALSE;
	if (std::find(m_hitTargets.begin(), m_hitTargets.end(), id) != m_hitTargets.end())
		return FALSE;
	m_hitTargets.push_back(id);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3BezierProjectileUpdate::projectileHandleCollision(Object *other)
{
	const RA3BezierProjectileUpdateModuleData *d = getRA3BezierProjectileUpdateModuleData();

	// Black hole armor captured projectile lets ground pass through (IDA 0x00723A10)
	if (other == nullptr && m_ra3Captured && m_ra3Magnetized && RA3MagneticEffectUpdate::ra3PullOn())
		return true;

	// IDA 0x007D8670 -> 0x006E0E70: Type == MISSILE (!m_torpedo) ignores terrain/water mid-curve;
	// Type == TORPEDO only detonates if !isUnderwater.
	const char *bezierGroundOld = GGC_LOGIC_ENV("GGC_RA3_BEZIER_GROUND_IMPACT_OLD");
	const Bool ra3BezierGroundNew = TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
		!(bezierGroundOld != nullptr && bezierGroundOld[0] == '1');
	if (other == nullptr && ra3BezierGroundNew && d->m_ra3FlightPathAdjustRaw >= 0.0f && !m_flightPath.empty())
	{
		if (!d->m_torpedo)
			return true;
		const Coord3D *p = getObject()->getPosition();
		if (TheTerrainLogic->isUnderwater(p->x, p->y))
			return true;
	}

	const Bool torpedoOld = GGC_LOGIC_ENV("GGC_RA3_TORPEDO_OLD") && GGC_LOGIC_ENV("GGC_RA3_TORPEDO_OLD")[0] == '1';
	if (other == nullptr && d->m_torpedo && !torpedoOld && TheGlobalData->m_ra3Only)
	{
		const Coord3D *p = getObject()->getPosition();
		Real waterZ = 0.0f, groundZ = 0.0f;
		if (TheTerrainLogic->isUnderwater(p->x, p->y, &waterZ, &groundZ) && p->z > groundZ)
			return true;
	}

	if (other != nullptr)
	{
		Object *projectileLauncher = TheGameLogic->findObjectByID(projectileGetLauncherID());
		if (!m_detonationWeaponTmpl || !m_detonationWeaponTmpl->shouldProjectileCollideWith(projectileLauncher, getObject(), other, m_victimID))
			return true;

		if (d->m_garrisonHitKillCount > 0)
		{
			ContainModuleInterface *contain = other->getContain();
			if (contain && contain->getContainCount() > 0 && contain->isGarrisonable() && !contain->isImmuneToClearBuildingAttacks())
			{
				Int numKilled = 0;
				const ContainedItemsList *items = contain->getContainedItemsList();
				if (items)
				{
					for (ContainedItemsList::const_iterator it = items->begin(); it != items->end() && numKilled < d->m_garrisonHitKillCount; )
					{
						Object *thingToKill = *it++;
						if (!thingToKill->isEffectivelyDead() && thingToKill->isKindOfMulti(d->m_garrisonHitKillKindof, d->m_garrisonHitKillKindofNot))
						{
							if (projectileLauncher)
								projectileLauncher->scoreTheKill(thingToKill);
							thingToKill->kill();
							++numKilled;
						}
					}
				}
				if (numKilled > 0)
				{
					SageFXList::doFXObj(d->m_garrisonHitKillFX, other, nullptr);
					getObject()->getControllingPlayer()->getAcademyStats()->recordClearedGarrisonedBuilding();
					TheGameLogic->destroyObject(getObject());
					return true;
				}
			}
		}

		// IDA 0x007C3640 -> 0x00702F50 / 0x007A0220: NO_DETONATE deals once-per-target weapon hit without destroying projectile
		if (d->m_noDetonate)
		{
			if (recordUniqueHitTarget(other->getID()) && m_detonationWeaponTmpl)
			{
				RA3ProjectileEnd end(other->getID(), other->getPosition(), TRUE);
				end.ra3SetShot(getObject()->getID(), m_ra3HitShieldFlag);
				TheWeaponStore->handleProjectileDetonation(m_detonationWeaponTmpl, getObject(), other->getPosition(), m_extraBonusFlags);
			}
			return true;
		}
	}
	else
	{
		// Ground impact: bounce if bounces remain (IDA 0x007C3640 -> 0x007B0F10)
		if (m_bounceCount < d->m_bounceCount && bounceProjectile())
			return true;
		if (d->m_noDetonate)
		{
			finishProjectileNoDetonate();
			return true;
		}
	}

	logDetonation(getObject(), other ? (other->getID() == m_victimID ? "ran into its target" : "ran into something") : "ran into the ground", other);
	detonateProjectile();
	getObject()->setStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_NO_COLLISIONS));
	return true;
}

//-------------------------------------------------------------------------------------------------
Bool RA3BezierProjectileUpdate::bounceProjectile()
{
	const RA3BezierProjectileUpdateModuleData *d = getRA3BezierProjectileUpdateModuleData();
	const Int n = (Int)m_flightPath.size();
	if (n < 2)
		return FALSE;

	Object *obj = getObject();
	const Coord3D curPos = *obj->getPosition();
	if (isNearSurface20(obj))
	{
		if (d->m_groundBounceFX)
			SageFXList::doFXPos(d->m_groundBounceFX, &curPos);
		if (d->m_groundBounceWeapon)
			TheWeaponStore->createAndFireTempWeapon(d->m_groundBounceWeapon, obj, &curPos);
	}

	++m_bounceCount;
	const Real dx = m_flightPath[n - 1].x - m_flightPath[n - 2].x;
	const Real dy = m_flightPath[n - 1].y - m_flightPath[n - 2].y;
	const Real len2 = dx * dx + dy * dy;
	const Real inv = len2 > 0.0f ? (1.0f / sqrtf(len2)) : 0.0f;

	Coord3D nextEnd = curPos;
	nextEnd.x += d->m_bounceDistance * (dx * inv);
	nextEnd.y += d->m_bounceDistance * (dy * inv);
	nextEnd.z = TheTerrainLogic ? TheTerrainLogic->getGroundHeight(nextEnd.x, nextEnd.y) : curPos.z;

	m_victimID = INVALID_ID;
	m_ra3HasLocalAim = FALSE;
	m_fireStraightActive = FALSE;
	m_flightPathStart = curPos;
	m_flightPathEnd = nextEnd;
	if (!calcFlightPath(true))
		return FALSE;
	m_currentFlightPathStep = 0;
	m_ra3Gone = 0.0f;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3BezierProjectileUpdate::finishProjectileNoDetonate()
{
	const RA3BezierProjectileUpdateModuleData *d = getRA3BezierProjectileUpdateModuleData();
	Object *obj = getObject();
	if (isNearSurface20(obj))
	{
		if (d->m_groundHitFX)
			SageFXList::doFXObj(d->m_groundHitFX, obj);
		if (d->m_groundHitWeapon)
			TheWeaponStore->createAndFireTempWeapon(d->m_groundHitWeapon, obj, obj->getPosition());
	}
	m_flightPath.clear();
	m_flightPathSegments = 0;
	m_currentFlightPathStep = 0;
	m_victimID = INVALID_ID;
	if (d->m_dieOnImpact)
	{
		obj->kill(DAMAGE_UNRESISTABLE, DEATH_NORMAL);
		m_state = STATE_IDLE;
		m_hasDetonated = TRUE;
	}
	else if (d->m_finalStuckTime > 0)
	{
		m_state = STATE_STUCK;
		m_stuckUntil = TheGameLogic->getFrame() + d->m_finalStuckTime;
	}
	else
	{
		TheGameLogic->destroyObject(obj);
		m_state = STATE_IDLE;
		m_hasDetonated = TRUE;
	}
}

//-------------------------------------------------------------------------------------------------
void RA3BezierProjectileUpdate::detonateProjectile()
{
	if (m_hasDetonated)
		return;

	const RA3BezierProjectileUpdateModuleData *d = getRA3BezierProjectileUpdateModuleData();
	Object *obj = getObject();
	const char *hitLifeOldEnv = GGC_LOGIC_ENV("GGC_RA3_HIT_PARTICLE_LIFE_OLD");
	const Bool ra3HitLifeNew = TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
		!(hitLifeOldEnv != nullptr && hitLifeOldEnv[0] == '1');

	const Bool nearSurface = !ra3HitLifeNew || isNearSurface20(obj);
	if (nearSurface)
	{
		if (const SageFXList *groundFX = d->m_groundHitFX)
		{
			const Bool isRauObj = SageAssetManager::gameForEngineName(obj->getTemplate()->getName().str()) == Sage::Game::Uprising;
			if (isRauObj)
			{
				const char *rauCompatOld = GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD");
				if (!(rauCompatOld != nullptr && rauCompatOld[0] == '1'))
					ra3HitLifeNew ? SageFXList::doFXObj(groundFX, obj) : SageFXList::doFXPos(groundFX, obj->getPosition());
			}
			else
			{
				const char *bezierGroundOld = GGC_LOGIC_ENV("GGC_RA3_BEZIER_GROUND_IMPACT_OLD");
				if (TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(bezierGroundOld != nullptr && bezierGroundOld[0] == '1'))
					ra3HitLifeNew ? SageFXList::doFXObj(groundFX, obj) : SageFXList::doFXPos(groundFX, obj->getPosition());
			}
		}
		if (d->m_groundHitWeapon)
			TheWeaponStore->createAndFireTempWeapon(d->m_groundHitWeapon, obj, obj->getPosition());
	}

	if (d->m_noDetonate)
	{
		finishProjectileNoDetonate();
		return;
	}

	if (m_detonationWeaponTmpl)
	{
		RA3ProjectileEnd end(m_ra3StoredTargetID, obj->getPosition(), m_ra3Direct);
		end.ra3SetShot(obj->getID(), m_ra3HitShieldFlag);
		TheWeaponStore->handleProjectileDetonation(m_detonationWeaponTmpl, obj, obj->getPosition(), m_extraBonusFlags);

		if (d->m_dontDieOnDetonate)
		{
			m_flightPath.clear();
			m_flightPathSegments = 0;
			m_currentFlightPathStep = 0;
			m_state = STATE_IDLE;
			m_hasDetonated = TRUE;
			return;
		}
		if (d->m_detonateCallsKill)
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
	else if (!d->m_dontDieOnDetonate)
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
	m_state = STATE_IDLE;
}

//-------------------------------------------------------------------------------------------------
/** IDA 0x006E1290: BezierProjectile sweep segment is path points [max(0, i - 1), min(i, n - 1)] */
Bool RA3BezierProjectileUpdate::ra3SweepSegment(Coord3D &from, Coord3D &to) const
{
	if (m_hasDetonated || m_isSelfFlight)
		return FALSE;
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

//-------------------------------------------------------------------------------------------------
void RA3BezierProjectileUpdate::ra3GoOffAt(const Coord3D &at, const char *why, const Object *by)
{
	if (m_hasDetonated)
		return;
	Object *obj = getObject();
	m_ra3Captured = TRUE;
	obj->setPosition(&at);
	logDetonation(obj, why, by);
	detonateProjectile();
	obj->setStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_NO_COLLISIONS));
}

//-------------------------------------------------------------------------------------------------
void RA3BezierProjectileUpdate::ra3ShieldGoOff(const Coord3D &at, ObjectID shieldOwner)
{
	if (m_hasDetonated)
		return;
	getObject()->setPosition(&at);
	m_ra3HitShieldFlag = TRUE;
	ra3GoOffAt(at, "ran into a shield's sphere", TheGameLogic->findObjectByID(shieldOwner));
}

//-------------------------------------------------------------------------------------------------
Int RA3BezierProjectileUpdate::ra3MagnetPull(const Object *armor, Real minPull, Real maxPull)
{
	Object *obj = getObject();
	const UnsignedInt now = TheGameLogic->getFrame();
	if (m_hasDetonated || m_isSelfFlight || armor == nullptr || m_ra3BirthFrame + 2 > now)
		return 0;
	const Coord3D *a = armor->getPosition();
	const double lx = m_ra3LaunchFrom.x - a->x, ly = m_ra3LaunchFrom.y - a->y, lz = m_ra3LaunchFrom.z - a->z;
	const Real ref = (Real)sqrt(lx * lx + ly * ly + lz * lz);
	m_ra3Captured = TRUE;
	Coord3D v;
	RA3ObjectExtension::poseVelocity(obj, v, m_ra3StepFrame == now);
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
	{
		pull = minPull;
	}
	if (pull <= reach)
	{
		Coord3D w;
		const Real dot = (dv.x * dd.x + dv.y * dd.y) + dv.z * dd.z;
		if (dot <= 0.99619469809174555)
		{
			const double th = DETMATH_acos((double)dot);
			const double s = 1.0 / DETMATH_sin(th);
			const Real ka = (Real)(DETMATH_sin((1.0 - ratio) * th) * s);
			const Real kb = (Real)(s * DETMATH_sin(th * ratio));
			w.x = dv.x * kb + dd.x * ka;
			w.z = dv.z * kb + dd.z * ka;
			w.y = dv.y * kb + dd.y * ka;
		}
		else
		{
			const Real wy = dd.y + (dv.y - dd.y) * ratio;
			const Real wx = dd.x + (dv.x - dd.x) * ratio;
			const Real wz = dd.z + (dv.z - dd.z) * ratio;
			const Real ww = (wz * wz + wy * wy) + wx * wx;
			const Real k = ww != 0.0f ? (Real)(1.0 / sqrt((double)ww)) : 0.0f;
			w.x = wx * k; w.z = wz * k; w.y = wy * k;
		}
		Coord3D np;
		np.y = p.y + w.y * pull;
		np.x = p.x + w.x * pull;
		np.z = p.z + w.z * pull;
		obj->setPosition(&np);
		if (logDetonations())
			fprintf(stderr, "[ra3projectile] frame %u %s %u pulled toward %s %u to %.1f %.1f %.1f (pull %.2f, ratio %.3f, its speed %.2f, %.1f off it)\n",
				now, obj->getTemplate()->getName().str(), (unsigned)obj->getID(), armor->getTemplate()->getName().str(), (unsigned)armor->getID(),
				np.x, np.y, np.z, pull, ratio, spd, reach - pull);
		return 1;
	}
	obj->setPosition(a);
	m_victimID = armor->getID();
	ra3GoOffAt(*a, "pulled onto a black hole armor", armor);
	return 2;
}

//-------------------------------------------------------------------------------------------------
void RA3BezierProjectileUpdate::ra3MagnetRelease()
{
	m_ra3Magnetized = FALSE;
	if (m_hasDetonated || m_isSelfFlight)
		return;
	ra3GoOffAt(*getObject()->getPosition(), "let go by a black hole armor", nullptr);
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3BezierProjectileUpdate::updateProjectileFlight()
{
	const RA3BezierProjectileUpdateModuleData *d = getRA3BezierProjectileUpdateModuleData();

	if (m_state == STATE_STUCK)
	{
		if (TheGameLogic->getFrame() < m_stuckUntil)
			return UPDATE_SLEEP_NONE;
		TheGameLogic->destroyObject(getObject());
		m_state = STATE_IDLE;
		m_hasDetonated = TRUE;
		return UPDATE_SLEEP_FOREVER;
	}

	if (m_ra3Captured)
		return UPDATE_SLEEP_NONE;
	m_ra3StepFrame = TheGameLogic->getFrame();

	if (m_lifespanFrame != 0 && TheGameLogic->getFrame() >= m_lifespanFrame)
	{
		logDetonation(getObject(), "its lifetime ran out", nullptr);
		detonateProjectile();
		return UPDATE_SLEEP_NONE;
	}

	if (m_currentFlightPathStep >= (Int)m_flightPath.size())
	{
		if (m_ra3HasLocalAim)
		{
			Coord3D at = m_flightPathEnd;
			if (ra3ContactEndOn())
			{
				if (ra3BezierAdjustLog() && !m_ra3AimFixed)
					if (const Object *victim = TheGameLogic->findObjectByID(m_victimID))
					{
						Coord3D was = at;
						ra3ContactLocalToWorld(victim, m_ra3LocalAim, was);
						fprintf(stderr, "[contactend] frame %u shot %u %s victim %u at %.2f %.2f %.2f (the old way %.2f %.2f %.2f, %.2f off)\n",
							TheGameLogic->getFrame(), (unsigned)getObject()->getID(), getObject()->getTemplate()->getName().str(),
							(unsigned)victim->getID(), at.x, at.y, at.z, was.x, was.y, was.z,
							sqrtf(sqr(was.x - at.x) + sqr(was.y - at.y) + sqr(was.z - at.z)));
					}
			}
			else if (!m_ra3AimFixed)
			{
				if (const Object *victim = TheGameLogic->findObjectByID(m_victimID))
					ra3ContactLocalToWorld(victim, m_ra3LocalAim, at);
			}
			getObject()->setPosition(&at);
		}
		if (m_bounceCount < d->m_bounceCount && bounceProjectile())
			return UPDATE_SLEEP_NONE;
		if (d->m_onlyOnCollision || d->m_noDetonate)
		{
			finishProjectileNoDetonate();
			return m_state == STATE_STUCK ? UPDATE_SLEEP_NONE : UPDATE_SLEEP_FOREVER;
		}
		logDetonation(getObject(), "at the end of its flight", nullptr);
		detonateProjectile();
		return UPDATE_SLEEP_NONE;
	}

	// IDA 0x007D8670: target tracking & FlightPathAdjustDistPerSecond
	if (m_victimID != INVALID_ID && d->m_dontTrackTarget)
		m_victimID = INVALID_ID;

	const Bool useRawCap = ra3BezierAdjustOn(d);
	const Real adjustCap = useRawCap ? d->m_ra3FlightPathAdjustRaw : d->m_flightPathAdjustDistPerFrame;
	if (m_victimID != INVALID_ID && adjustCap > 0.0f)
	{
		Object *victim = TheGameLogic->findObjectByID(m_victimID);
		if (victim && !(m_ra3HasLocalAim && m_ra3AimFixed))
		{
			Coord3D newVictimPos;
			victim->getGeometryInfo().getCenterPosition(*victim->getPosition(), newVictimPos);
			Coord3D ra3Aim;
			if (m_ra3HasLocalAim)
				ra3ContactLocalToWorld(victim, m_ra3LocalAim, newVictimPos);
			else if (ra3AimAtGeometry(victim, ra3Aim))
				newVictimPos = ra3Aim;

			Coord3D delta;
			delta.x = newVictimPos.x - m_flightPathEnd.x;
			delta.y = newVictimPos.y - m_flightPathEnd.y;
			delta.z = newVictimPos.z - m_flightPathEnd.z;
			const Real distVictimMovedSqr = sqr(delta.x) + sqr(delta.y) + sqr(delta.z);
			if (distVictimMovedSqr > 0.1f)
			{
				// IDA 0x007D8670: ADJUST_STRAIGHT_ONLY (0x100) projects delta onto (P3 - P0)
				if (d->m_adjustStraightOnly && RA3Pathfinder::ra3Rules4Game() && !bezierOld())
				{
					const Real sx = m_flightPathEnd.x - m_flightPathStart.x;
					const Real sy = m_flightPathEnd.y - m_flightPathStart.y;
					const Real sz = m_flightPathEnd.z - m_flightPathStart.z;
					const Real dot = sx * delta.x + sy * delta.y + sz * delta.z;
					delta.x = sx * dot;
					delta.y = sy * dot;
					delta.z = sz * dot;
				}
				Real distVictimMoved = sqrtf(distVictimMovedSqr);
				if (useRawCap)
				{
					if (ra3BezierAdjustLog() && distVictimMoved > d->m_flightPathAdjustDistPerFrame)
						fprintf(stderr, "[bezieradjust] frame %u shot %u %s end moves %.3f (cap %.3f, the old cap %.3f)\n",
							TheGameLogic->getFrame(), (unsigned)getObject()->getID(), getObject()->getTemplate()->getName().str(),
							distVictimMoved > d->m_ra3FlightPathAdjustRaw ? d->m_ra3FlightPathAdjustRaw : distVictimMoved,
							d->m_ra3FlightPathAdjustRaw, d->m_flightPathAdjustDistPerFrame);
					if (distVictimMoved > d->m_ra3FlightPathAdjustRaw)
						distVictimMoved = d->m_ra3FlightPathAdjustRaw;
				}
				else if (distVictimMoved > d->m_flightPathAdjustDistPerFrame)
				{
					distVictimMoved = d->m_flightPathAdjustDistPerFrame;
				}
				delta.normalize();
				m_flightPathEnd.x += distVictimMoved * delta.x;
				m_flightPathEnd.y += distVictimMoved * delta.y;
				m_flightPathEnd.z += distVictimMoved * delta.z;
				if (!calcFlightPath(false))
				{
					detonateProjectile();
					return UPDATE_SLEEP_NONE;
				}
			}
		}
	}

	const Coord3D ra3Before = *getObject()->getPosition();
	Coord3D flightStep = m_flightPath[m_currentFlightPathStep];

	// IDA 0x006E0FB0: Acceleration along piecewise curve segments
	Bool ra3Between = FALSE;
	Coord3D ra3PieceFrom, ra3PieceTo;
	if (!m_ra3AtSpeed && m_flightPath.size() >= 2)
	{
		m_ra3Gone += m_ra3Speed;
		m_ra3Speed += d->m_acceleration;
		Real before = 0.0f;
		size_t i = 0;
		for (; i + 1 < m_flightPath.size(); ++i)
		{
			const Coord3D &a = m_flightPath[i];
			const Coord3D &b = m_flightPath[i + 1];
			const Real piece = sqrtf(sqr(b.x - a.x) + sqr(b.y - a.y) + sqr(b.z - a.z));
			if (m_ra3Speed >= piece)
				m_ra3AtSpeed = TRUE;
			if (before + piece > m_ra3Gone)
			{
				const Real f = piece > 0.0001f ? (m_ra3Gone - before) / piece : 1.0f;
				flightStep.x = a.x + (b.x - a.x) * f;
				flightStep.y = a.y + (b.y - a.y) * f;
				flightStep.z = a.z + (b.z - a.z) * f;
				ra3PieceFrom = a;
				ra3PieceTo = b;
				ra3Between = TRUE;
				break;
			}
			before += piece;
		}
		if (!ra3Between)
			flightStep = m_flightPath[m_currentFlightPathStep];
		else
			m_currentFlightPathStep = (Int)i;
	}

	Real seaZ = 0.0f;
	if (TheGlobalData->m_ra3Only && m_victimID == INVALID_ID &&
		TheTerrainLogic->isUnderwater(flightStep.x, flightStep.y, &seaZ) && flightStep.z < seaZ)
	{
		flightStep.z = seaZ;
	}
	if (TheGlobalData->m_ra3Only)
		if (PhysicsBehavior *physics = getObject()->getPhysics())
			physics->scrubVelocityZ(0.0f);

	m_ra3Step.x = flightStep.x - ra3Before.x;
	m_ra3Step.y = flightStep.y - ra3Before.y;
	m_ra3Step.z = flightStep.z - ra3Before.z;

	if (d->m_orientToFlightPath && !d->m_tumbleRandomly)
	{
		if (m_currentFlightPathStep > 0)
		{
			const Coord3D prevPos = m_flightPath[m_currentFlightPathStep - 1];
			Vector3 curDir(flightStep.x - prevPos.x, flightStep.y - prevPos.y, flightStep.z - prevPos.z);
			if (ra3Between)
				curDir.Set(ra3PieceTo.x - ra3PieceFrom.x, ra3PieceTo.y - ra3PieceFrom.y, ra3PieceTo.z - ra3PieceFrom.z);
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

	const PathfindLayerEnum oldLayer = getObject()->getLayer();
	const PathfindLayerEnum newLayer = TheTerrainLogic->getHighestLayerForDestination(getObject()->getPosition());
	getObject()->setLayer(newLayer);

	if (oldLayer != LAYER_GROUND && newLayer == LAYER_GROUND && !ra3V4AimOn())
	{
		Coord3D tmp = *getObject()->getPosition();
		tmp.z = 9999.0f;
		const PathfindLayerEnum testLayer = TheTerrainLogic->getHighestLayerForDestination(&tmp);
		if (testLayer == oldLayer)
		{
			const Real FUDGE = 2.0f;
			tmp.z = TheTerrainLogic->getLayerHeight(tmp.x, tmp.y, testLayer) + FUDGE;
			getObject()->setPosition(&tmp);
			detonateProjectile();
			return UPDATE_SLEEP_NONE;
		}
	}

	// IDA 0x006E0E70: a TORPEDO over no water goes off there, as one at its path's end. A MISSILE never asks the ground
	if (d->m_torpedo && RA3PhysicsBehavior::ra3NewUpdate() &&
		!TheTerrainLogic->isUnderwater(getObject()->getPosition()->x, getObject()->getPosition()->y))
	{
		projectileHandleCollision(nullptr);
		return UPDATE_SLEEP_NONE;
	}

	// IDA 0x006E1190: MaxDistanceToTravel & MaxDistanceReachedFX
	if (d->m_maxDistanceToTravel > 0.0f && ra3MaxDistOn())
	{
		const Coord3D at = *getObject()->getPosition();
		m_ra3Travelled += sqrtf(sqr(at.x - ra3Before.x) + sqr(at.y - ra3Before.y) + sqr(at.z - ra3Before.z));
		if (m_ra3Travelled > d->m_maxDistanceToTravel)
		{
			if (d->m_maxDistanceReachedFX)
				SageFXList::doFXPos(d->m_maxDistanceReachedFX, &at);
			if (d->m_onlyOnCollision || d->m_noDetonate)
			{
				finishProjectileNoDetonate();
				return m_state == STATE_STUCK ? UPDATE_SLEEP_NONE : UPDATE_SLEEP_FOREVER;
			}
			logDetonation(getObject(), "past its MaxDistanceToTravel", nullptr);
			detonateProjectile();
			return UPDATE_SLEEP_NONE;
		}
	}

	// DETONATE_ON_APEX (V4 MIRV)
	if (d->m_detonateOnApex && m_currentFlightPathStep > 0 && m_currentFlightPathStep + 1 < (Int)m_flightPath.size() &&
		m_flightPath[m_currentFlightPathStep + 1].z < m_flightPath[m_currentFlightPathStep].z)
	{
		detonateProjectile();
		return UPDATE_SLEEP_NONE;
	}

	++m_currentFlightPathStep;
	return UPDATE_SLEEP_NONE;
}

#if defined(RTS_DEBUG)
void RA3BezierProjectileUpdate::displayFlightPath()
{
	extern void addIcon(const Coord3D *pos, Real width, Int numFramesDuration, RGBColor color);
	for (size_t pointIndex = 0; pointIndex < m_flightPath.size(); ++pointIndex)
	{
		addIcon(&m_flightPath[pointIndex], TheGlobalData->m_debugProjectileTileWidth,
			TheGlobalData->m_debugProjectileTileDuration,
			TheGlobalData->m_debugProjectileTileColor);
	}
}
#endif

//=================================================================================================
// Self-Projectile (ProjectileSelf) Unit Flight
//=================================================================================================

//-------------------------------------------------------------------------------------------------
Bool RA3BezierProjectileUpdate::launch(const WeaponTemplate *weapon, const Object *target, const Coord3D &pos, Bool idle)
{
	const RA3BezierProjectileUpdateModuleData *d = getRA3BezierProjectileUpdateModuleData();
	Object *obj = getObject();
	if (m_state != STATE_IDLE || !weapon || obj->isEffectivelyDead())
		return FALSE;

	m_isSelfFlight = TRUE;
	m_hasDetonated = FALSE;
	m_bounceCount = 0;
	m_hitTargets.clear();
	m_detonationWeaponTmpl = weapon;
	m_launcherID = obj->getID();
	m_victimID = target ? target->getID() : INVALID_ID;
	m_ra3StoredTargetID = m_victimID;
	m_flightPathStart = *obj->getPosition();
	m_flightPathEnd = target ? *target->getPosition() : pos;
	m_ra3HasTargetVecOffset = FALSE;
	m_ra3TargetVecLocal.zero();

	if (target && ra3BezierTargetOffsetOn() && d->m_targetOffsetAlongVec && d->m_targetVectorOffset != 0.0f)
	{
		const Coord3D *tp = target->getPosition();
		const Real vx = m_flightPathStart.x - tp->x;
		const Real vy = m_flightPathStart.y - tp->y;
		const Real vz = m_flightPathStart.z - tp->z;
		const Real vlenSq = vx * vx + vy * vy + vz * vz;
		Coord3D worldAim = m_flightPathStart;
		if (vlenSq > 0.0001f)
		{
			const Real inv = 1.0f / sqrtf(vlenSq);
			worldAim.x = tp->x + vx * inv * d->m_targetVectorOffset;
			worldAim.y = tp->y + vy * inv * d->m_targetVectorOffset;
			worldAim.z = tp->z + vz * inv * d->m_targetVectorOffset;
		}
		m_flightPathEnd = worldAim;
		const Real ang = target->getOrientation();
		const Real c = Cos(ang), sn = Sin(ang);
		const Real ldx = worldAim.x - tp->x, ldy = worldAim.y - tp->y;
		m_ra3TargetVecLocal.x = ldx * c + ldy * sn;
		m_ra3TargetVecLocal.y = -ldx * sn + ldy * c;
		m_ra3TargetVecLocal.z = worldAim.z - tp->z;
		m_ra3HasTargetVecOffset = TRUE;
	}

	if (target && RA3WeaponTemplate::of(weapon).isRA3ProjectileSelfUsesPathfinder() && RA3Pathfinder::ra3Rules4Game() &&
		!target->isKindOf(KINDOF_INFANTRY) && !target->isAirborneTarget() && TheAI && TheAI->pathfinder() && obj->getAI())
	{
		const char *rauCompatOld = GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD");
		const char *rauWpnOld = GGC_LOGIC_ENV("GGC_RAU_WEAPON_MISC_OLD");
		if (!(rauCompatOld && rauCompatOld[0] == '1') && !(rauWpnOld && rauWpnOld[0] == '1'))
			RA3Pathfinder::get()->adjustGoalNearestRA3(obj, obj->getAI()->getPathfindLocoProps(), &m_flightPathEnd, FALSE);
	}

	m_flightPathEnd.z = surfaceAt(m_flightPathEnd.x, m_flightPathEnd.y);
	m_selfFirstHeight = d->m_firstHeightMax > d->m_firstHeight ? GameLogicRandomValueReal(d->m_firstHeight, d->m_firstHeightMax) : d->m_firstHeight;
	m_selfSecondHeight = d->m_secondHeightMax > d->m_secondHeight ? GameLogicRandomValueReal(d->m_secondHeight, d->m_secondHeightMax) : d->m_secondHeight;
	m_selfDone = 0.0f;
	m_flightPathSpeed = weapon->getWeaponSpeed() > 0.0f ? weapon->getWeaponSpeed() : 10.0f;

	if (m_ra3HasTargetVecOffset)
	{
		Coord3D lp[4];
		selfControlPoints(lp);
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
		if (length > 0.001f)
		{
			Int nPts = (Int)ceilf(length / m_flightPathSpeed);
			if (nPts < 2)
				nPts = 2;
			else if (nPts > 42)
				nPts = 42;
			if (nPts > 2)
				m_selfDone = 1.0f / (Real)(nPts - 1);
		}
	}

	m_ra3Split = FALSE;
	m_ra3Step.zero();
	m_state = STATE_FLYING;
	if (!thrownOld())
		obj->setModelConditionState(MODELCONDITION_THROWN_PROJECTILE);
	if (AIUpdateInterface *ai = idle ? obj->getAI() : nullptr)
		RA3Orders::aiIdle(ai, RA3Orders::ORIGIN_ABILITY, CMD_FROM_AI);
	obj->setDisabled(DISABLED_HELD);
	if (logSelfFlight())
		fprintf(stderr, "[ra3ability] frame %u %s flies itself from %.1f %.1f to %.1f %.1f (heights %.1f %.1f)\n",
			TheGameLogic->getFrame(), obj->getTemplate()->getName().str(),
			m_flightPathStart.x, m_flightPathStart.y, m_flightPathEnd.x, m_flightPathEnd.y,
			m_selfFirstHeight, m_selfSecondHeight);
	setWakeFrame(obj, UPDATE_SLEEP_NONE);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3BezierProjectileUpdate::selfControlPoints(Coord3D p[4]) const
{
	const RA3BezierProjectileUpdateModuleData *d = getRA3BezierProjectileUpdateModuleData();
	p[0] = m_flightPathStart;
	p[3] = m_flightPathEnd;

	Real first = 0.0f;
	Real second = 0.0f;
	if (m_bounceCount > 0)
	{
		first = d->m_bounceFirstPercentIndent;
		second = d->m_bounceSecondPercentIndent;
	}
	else
	{
		const Bool rawIndent = d->m_ra3FirstPercentIndentRaw >= 0.0f && d->m_ra3SecondPercentIndentRaw >= 0.0f &&
			RA3Pathfinder::ra3Rules4Game() && !(GGC_LOGIC_ENV("GGC_RA3_RAWPCT_INDENT_OLD") && GGC_LOGIC_ENV("GGC_RA3_RAWPCT_INDENT_OLD")[0] == '1');
		first = rawIndent ? d->m_ra3FirstPercentIndentRaw : d->m_firstPercentIndent;
		second = rawIndent ? d->m_ra3SecondPercentIndentRaw : d->m_secondPercentIndent;
	}

	p[1].x = m_flightPathStart.x + (m_flightPathEnd.x - m_flightPathStart.x) * first;
	p[1].y = m_flightPathStart.y + (m_flightPathEnd.y - m_flightPathStart.y) * first;
	p[2].x = m_flightPathStart.x + (m_flightPathEnd.x - m_flightPathStart.x) * second;
	p[2].y = m_flightPathStart.y + (m_flightPathEnd.y - m_flightPathStart.y) * second;

	if (d->m_ignoreTerrainHeight && RA3Pathfinder::ra3Rules4Game() && !bezierOld())
	{
		const Real dz = m_flightPathEnd.z - m_flightPathStart.z;
		p[1].z = m_flightPathStart.z + dz * d->m_firstPercentHeight;
		p[2].z = m_flightPathStart.z + dz * d->m_secondPercentHeight;
	}
	else
	{
		const Real top = m_flightPathStart.z > m_flightPathEnd.z ? m_flightPathStart.z : m_flightPathEnd.z;
		Real flatten = 1.0f;
		if (d->m_curveFlattenMinDist > 0.0f && RA3Pathfinder::ra3Rules4Game() && !bezierOld())
		{
			const Real dx = m_flightPathEnd.x - m_flightPathStart.x;
			const Real dy = m_flightPathEnd.y - m_flightPathStart.y;
			const Real dz = m_flightPathEnd.z - m_flightPathStart.z;
			const Real dist = sqrtf(dx * dx + dy * dy + dz * dz);
			if (dist < d->m_curveFlattenMinDist)
				flatten = dist / d->m_curveFlattenMinDist;
		}
		p[1].z = top + m_selfFirstHeight * flatten;
		p[2].z = top + m_selfSecondHeight * flatten;
	}
}

//-------------------------------------------------------------------------------------------------
Bool RA3BezierProjectileUpdate::bounceSelf()
{
	const RA3BezierProjectileUpdateModuleData *d = getRA3BezierProjectileUpdateModuleData();
	if (d->m_bounceDistance <= 0.0f)
		return FALSE;
	Object *obj = getObject();
	Coord3D curPos = *obj->getPosition();
	curPos.z = surfaceAt(curPos.x, curPos.y);
	obj->setPosition(&curPos);

	if (d->m_groundBounceFX)
		SageFXList::doFXPos(d->m_groundBounceFX, &curPos);
	if (d->m_groundBounceWeapon)
		TheWeaponStore->createAndFireTempWeapon(d->m_groundBounceWeapon, obj, &curPos);

	++m_bounceCount;
	const Real dx = m_flightPathEnd.x - m_flightPathStart.x;
	const Real dy = m_flightPathEnd.y - m_flightPathStart.y;
	const Real len2 = dx * dx + dy * dy;
	const Real inv = len2 > 0.0001f ? (1.0f / sqrtf(len2)) : 0.0f;

	m_victimID = INVALID_ID;
	m_flightPathStart = curPos;
	m_flightPathEnd.x = curPos.x + d->m_bounceDistance * (dx * inv);
	m_flightPathEnd.y = curPos.y + d->m_bounceDistance * (dy * inv);
	m_flightPathEnd.z = surfaceAt(m_flightPathEnd.x, m_flightPathEnd.y);
	m_selfFirstHeight = d->m_bounceFirstHeight;
	m_selfSecondHeight = d->m_bounceSecondHeight;
	m_selfDone = 0.0f;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3BezierProjectileUpdate::landSelf(Bool releaseNow)
{
	const RA3BezierProjectileUpdateModuleData *d = getRA3BezierProjectileUpdateModuleData();
	Object *obj = getObject();
	Coord3D pos = *obj->getPosition();
	pos.z = surfaceAt(pos.x, pos.y);
	obj->setPosition(&pos);
	obj->clearModelConditionState(MODELCONDITION_THROWN_PROJECTILE);
	if (d->m_groundHitWeapon)
		TheWeaponStore->createAndFireTempWeapon(d->m_groundHitWeapon, obj, &pos);
	if (d->m_groundHitFX)
		SageFXList::doFXPos(d->m_groundHitFX, &pos);
	if (logSelfFlight())
		fprintf(stderr, "[ra3ability] frame %u %s lands at %.1f %.1f\n", TheGameLogic->getFrame(), obj->getTemplate()->getName().str(), pos.x, pos.y);
	if (d->m_dieOnImpact)
	{
		releaseSelf();
		obj->kill(DAMAGE_UNRESISTABLE, DEATH_NORMAL);
		return;
	}
	if (!releaseNow)
		return;
	if (d->m_finalStuckTime > 0)
	{
		m_state = STATE_STUCK;
		m_stuckUntil = TheGameLogic->getFrame() + d->m_finalStuckTime;
	}
	else
	{
		releaseSelf();
	}
}

//-------------------------------------------------------------------------------------------------
void RA3BezierProjectileUpdate::detonateSelf()
{
	const RA3BezierProjectileUpdateModuleData *d = getRA3BezierProjectileUpdateModuleData();
	Object *obj = getObject();
	Object *target = m_victimID != INVALID_ID ? TheGameLogic->findObjectByID(m_victimID) : nullptr;
	if (logSelfFlight())
		fprintf(stderr, "[ra3ability] frame %u %s goes off%s\n", TheGameLogic->getFrame(), obj->getTemplate()->getName().str(),
			target ? " on its target" : "");
	const Bool ra3Split = m_ra3Split;
	releaseSelf();
	if (m_detonationWeaponTmpl)
	{
		RA3ProjectileEnd end(target ? target->getID() : INVALID_ID, obj->getPosition(), target != nullptr);
		s_detonating = TRUE;
		if (ra3Split)
		{
			s_ra3SplitWeapon = m_detonationWeaponTmpl;
			s_ra3SplitPhase = 2;
			s_ra3LandNow = TRUE;
			if (ra3BiteSplitLog())
				fprintf(stderr, "[bitesplit] f%u %u %s: %s lands%s: its warheads alone, now\n", TheGameLogic->getFrame(), (unsigned)obj->getID(),
					obj->getTemplate()->getName().str(), m_detonationWeaponTmpl->getName().str(), target ? " on its target" : "");
		}
		else if (ra3SelfWarheadNowOn() && !RA3WeaponTemplate::of(m_detonationWeaponTmpl).ra3HasSplitEffects())
		{
			s_ra3LandNow = TRUE;
			if (logSelfFlight())
				fprintf(stderr, "[ra3ability] frame %u %s %u: %s goes off at once (SELF_WARHEAD_NOW)\n", TheGameLogic->getFrame(),
					obj->getTemplate()->getName().str(), (unsigned)obj->getID(), m_detonationWeaponTmpl->getName().str());
		}
		if (target && !target->isEffectivelyDead())
			TheRA3WeaponStore->createAndForceFireTempWeapon(m_detonationWeaponTmpl, obj, target);
		else
		{
			const Coord3D pos = *obj->getPosition();
			TheWeaponStore->createAndFireTempWeapon(m_detonationWeaponTmpl, obj, &pos);
		}
		s_ra3SplitPhase = 0;
		s_ra3SplitWeapon = nullptr;
		s_ra3LandNow = FALSE;
		s_detonating = FALSE;
	}
	if (d->m_detonateCallsKill && !d->m_dontDieOnDetonate)
		obj->kill(DAMAGE_UNRESISTABLE, DEATH_DETONATED);
}

//-------------------------------------------------------------------------------------------------
void RA3BezierProjectileUpdate::releaseSelf()
{
	m_state = STATE_IDLE;
	m_victimID = INVALID_ID;
	m_ra3Split = FALSE;
	getObject()->clearDisabled(DISABLED_HELD);
	getObject()->clearModelConditionState(MODELCONDITION_THROWN_PROJECTILE);
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3BezierProjectileUpdate::updateSelfFlight()
{
	const RA3BezierProjectileUpdateModuleData *d = getRA3BezierProjectileUpdateModuleData();
	Object *obj = getObject();
	if (m_state == STATE_IDLE)
		return UPDATE_SLEEP_FOREVER;
	if (obj->isEffectivelyDead())
	{
		releaseSelf();
		return UPDATE_SLEEP_FOREVER;
	}
	if (m_state == STATE_STUCK)
	{
		if (TheGameLogic->getFrame() < m_stuckUntil)
			return UPDATE_SLEEP_NONE;
		releaseSelf();
		return UPDATE_SLEEP_FOREVER;
	}

	if (m_victimID != INVALID_ID && d->m_dontTrackTarget)
		m_victimID = INVALID_ID;

	Object *target = m_victimID != INVALID_ID ? TheGameLogic->findObjectByID(m_victimID) : nullptr;
	const Real ra3Cap = ra3SelfAdjustOn(d) ? d->m_ra3FlightPathAdjustRaw : d->m_flightPathAdjustDistPerFrame;
	if (target && !target->isEffectivelyDead() && ra3Cap > 0.0f)
	{
		Coord3D goalPos = *target->getPosition();
		if (m_ra3HasTargetVecOffset && ra3BezierTargetOffsetOn())
			ra3ContactLocalToWorld(target, m_ra3TargetVecLocal, goalPos);
		Real dx = goalPos.x - m_flightPathEnd.x;
		Real dy = goalPos.y - m_flightPathEnd.y;
		const Real moved = sqrtf(dx * dx + dy * dy);
		if (moved > 0.01f)
		{
			if (d->m_adjustStraightOnly && RA3Pathfinder::ra3Rules4Game() && !bezierOld())
			{
				const Real sx = m_flightPathEnd.x - m_flightPathStart.x;
				const Real sy = m_flightPathEnd.y - m_flightPathStart.y;
				const Real slen2 = sx * sx + sy * sy;
				if (slen2 > 0.0001f)
				{
					const Real proj = (dx * sx + dy * sy) / slen2;
					dx = sx * proj;
					dy = sy * proj;
				}
			}
			const Real effMoved = sqrtf(dx * dx + dy * dy);
			if (effMoved > 0.01f)
			{
				const Real f = effMoved > ra3Cap ? ra3Cap / effMoved : 1.0f;
				if (logSelfFlight() && ra3Cap != d->m_flightPathAdjustDistPerFrame &&
					effMoved > (ra3Cap < d->m_flightPathAdjustDistPerFrame ? ra3Cap : d->m_flightPathAdjustDistPerFrame))
				{
					fprintf(stderr, "[ra3ability] frame %u %s %u: its end follows %.2f (the cap %.2f, ours before %.2f: SELF_ADJUST)\n",
						TheGameLogic->getFrame(), obj->getTemplate()->getName().str(), (unsigned)obj->getID(), effMoved * f, ra3Cap, d->m_flightPathAdjustDistPerFrame);
				}
				m_flightPathEnd.x += dx * f;
				m_flightPathEnd.y += dy * f;
				m_flightPathEnd.z = surfaceAt(m_flightPathEnd.x, m_flightPathEnd.y);
			}
		}
	}

	Coord3D p[4];
	selfControlPoints(p);
	Real length = 0.0f;
	Coord3D last = p[0];
	for (int i = 1; i <= 16; ++i)
	{
		const Real t = i / 16.0f, u = 1.0f - t;
		Coord3D q;
		q.x = u * u * u * p[0].x + 3.0f * u * u * t * p[1].x + 3.0f * u * t * t * p[2].x + t * t * t * p[3].x;
		q.y = u * u * u * p[0].y + 3.0f * u * u * t * p[1].y + 3.0f * u * t * t * p[2].y + t * t * t * p[3].y;
		q.z = u * u * u * p[0].z + 3.0f * u * u * t * p[1].z + 3.0f * u * t * t * p[2].z + t * t * t * p[3].z;
		length += sqrtf((q.x - last.x) * (q.x - last.x) + (q.y - last.y) * (q.y - last.y) + (q.z - last.z) * (q.z - last.z));
		last = q;
	}

	const Real baseSpeed = m_detonationWeaponTmpl && m_detonationWeaponTmpl->getWeaponSpeed() > 0.0f
		? m_detonationWeaponTmpl->getWeaponSpeed() : 10.0f;
	const Real speed = m_bounceCount > 0 ? (0.5f * baseSpeed) : baseSpeed;
	if (m_ra3HasTargetVecOffset && ra3BezierTargetOffsetOn() && length > 0.001f)
	{
		Int nPts = (Int)ceilf(length / speed);
		if (nPts < 2)
			nPts = 2;
		else if (nPts > 42)
			nPts = 42;
		m_selfDone += 1.0f / (Real)(nPts - 1);
		if (m_selfDone > 0.9999f)
			m_selfDone = 1.0f;
	}
	else
	{
		m_selfDone = length > 0.001f ? m_selfDone + speed / length : 1.0f;
	}
	if (m_selfDone > 1.0f)
		m_selfDone = 1.0f;

	const Real t = m_selfDone, u = 1.0f - t;
	Coord3D pos;
	pos.x = u * u * u * p[0].x + 3.0f * u * u * t * p[1].x + 3.0f * u * t * t * p[2].x + t * t * t * p[3].x;
	pos.y = u * u * u * p[0].y + 3.0f * u * u * t * p[1].y + 3.0f * u * t * t * p[2].y + t * t * t * p[3].y;
	pos.z = u * u * u * p[0].z + 3.0f * u * u * t * p[1].z + 3.0f * u * t * t * p[2].z + t * t * t * p[3].z;

	m_ra3Step.x = pos.x - obj->getPosition()->x;
	m_ra3Step.y = pos.y - obj->getPosition()->y;
	m_ra3Step.z = pos.z - obj->getPosition()->z;

	const Real fx = pos.x - obj->getPosition()->x;
	const Real fy = pos.y - obj->getPosition()->y;
	if (fx * fx + fy * fy > 0.0001f)
		obj->setOrientation(DETMATH_atan2f(fy, fx));
	obj->setPosition(&pos);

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
				detonateSelf();
				return UPDATE_SLEEP_FOREVER;
			}
		}
		else
		{
			const Real dx = target->getPosition()->x - pos.x;
			const Real dy = target->getPosition()->y - pos.y;
			const Real reach = circle2D(obj) + circle2D(target);
			if (dx * dx + dy * dy <= reach * reach)
			{
				detonateSelf();
				return UPDATE_SLEEP_FOREVER;
			}
		}
	}

	if (m_selfDone < 1.0f)
		return UPDATE_SLEEP_NONE;

	if (m_bounceCount < d->m_bounceCount && bounceSelf())
		return UPDATE_SLEEP_NONE;

	const Bool goesOff = !d->m_noDetonate && !d->m_onlyOnCollision;
	landSelf(!goesOff || !ra3BezierTargetOffsetOn());
	if (goesOff)
	{
		detonateSelf();
		return UPDATE_SLEEP_FOREVER;
	}
	return m_state == STATE_IDLE ? UPDATE_SLEEP_FOREVER : UPDATE_SLEEP_NONE;
}

//=================================================================================================
// Dispatch, Lifecycle & Serialization
//=================================================================================================

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3BezierProjectileUpdate::update()
{
	if (m_isSelfFlight || !getObject()->isKindOf(KINDOF_PROJECTILE))
		return updateSelfFlight();
	if (m_state == STATE_IDLE)
		return UPDATE_SLEEP_NONE;
	return updateProjectileFlight();
}

//-------------------------------------------------------------------------------------------------
void RA3BezierProjectileUpdate::onDelete()
{
	m_state = STATE_IDLE;
	UpdateModule::onDelete();
}

//-------------------------------------------------------------------------------------------------
void RA3BezierProjectileUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
	if (!getObject()->isKindOf(KINDOF_PROJECTILE))
	{
		xfer->xferInt( &m_state );
		xfer->xferObjectID( &m_victimID );
		xfer->xferReal( &m_selfDone );
	}
}

//-------------------------------------------------------------------------------------------------
void RA3BezierProjectileUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	UpdateModule::xfer( xfer );

	xfer->xferInt( &m_state );
	xfer->xferBool( &m_isSelfFlight );
	xfer->xferObjectID( &m_launcherID );
	xfer->xferObjectID( &m_victimID );
	xfer->xferObjectID( &m_ra3StoredTargetID );
	xfer->xferBool( &m_ra3Direct );
	xfer->xferBool( &m_ra3HasLocalAim );
	xfer->xferBool( &m_ra3AimFixed );
	xfer->xferCoord3D( &m_ra3LocalAim );
	xfer->xferBool( &m_ra3HasTargetVecOffset );
	xfer->xferCoord3D( &m_ra3TargetVecLocal );

	AsciiString weaponTemplateName = m_detonationWeaponTmpl ? m_detonationWeaponTmpl->getName() : AsciiString::TheEmptyString;
	xfer->xferAsciiString( &weaponTemplateName );
	if (xfer->getXferMode() == XFER_LOAD)
	{
		m_detonationWeaponTmpl = weaponTemplateName.isEmpty() ? nullptr : TheWeaponStore->findWeaponTemplate(weaponTemplateName);
	}

	xfer->xferUnsignedInt( &m_lifespanFrame );
	xfer->xferCoord3D( &m_flightPathStart );
	xfer->xferCoord3D( &m_flightPathEnd );
	xfer->xferReal( &m_flightPathSpeed );
	xfer->xferInt( &m_flightPathSegments );
	xfer->xferInt( &m_currentFlightPathStep );
	xfer->xferReal( &m_ra3Speed );
	xfer->xferReal( &m_ra3Gone );
	xfer->xferBool( &m_ra3AtSpeed );
	xfer->xferReal( &m_ra3Travelled );
	xfer->xferBool( &m_fireStraightActive );
	xfer->xferInt( &m_bounceCount );

	UnsignedShort hitCount = (UnsignedShort)m_hitTargets.size();
	xfer->xferUnsignedShort( &hitCount );
	if (xfer->getXferMode() == XFER_LOAD)
	{
		m_hitTargets.clear();
		m_hitTargets.reserve(hitCount);
		for (UnsignedShort i = 0; i < hitCount; ++i)
		{
			ObjectID id = INVALID_ID;
			xfer->xferObjectID( &id );
			m_hitTargets.push_back(id);
		}
	}
	else
	{
		for (UnsignedShort i = 0; i < hitCount; ++i)
		{
			ObjectID id = m_hitTargets[i];
			xfer->xferObjectID( &id );
		}
	}

	xfer->xferBool( &m_ra3Registered );
	xfer->xferBool( &m_ra3HitShieldFlag );
	xfer->xferBool( &m_ra3Magnetized );
	xfer->xferBool( &m_ra3Captured );
	xfer->xferUnsignedInt( &m_ra3BirthFrame );
	xfer->xferCoord3D( &m_ra3LaunchFrom );
	xfer->xferUnsignedInt( &m_ra3StepFrame );
	xfer->xferBool( &m_hasDetonated );

	xfer->xferReal( &m_selfFirstHeight );
	xfer->xferReal( &m_selfSecondHeight );
	xfer->xferReal( &m_selfDone );
	xfer->xferUnsignedInt( &m_stuckUntil );
	xfer->xferBool( &m_ra3Split );
}

//-------------------------------------------------------------------------------------------------
void RA3BezierProjectileUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
	if (!m_isSelfFlight && m_flightPathSegments > 0)
		calcFlightPath(false);
	if (m_ra3Registered)
		RA3ShieldSphereUpdate::ra3RegisterShot(getObject());
}

//-------------------------------------------------------------------------------------------------
Bool ra3ProjectileIgnoresContactPoints(const ThingTemplate *projectile)
{
	if (projectile == nullptr)
		return FALSE;
	const ModuleInfo &mi = projectile->getBehaviorModuleInfo();
	for (Int i = 0; i < mi.getCount(); ++i)
	{
		if (const RA3BezierProjectileUpdateModuleData *bp = dynamic_cast<const RA3BezierProjectileUpdateModuleData *>(mi.getNthData(i)))
			return bp->m_ignoreContactPoints;
	}
	return FALSE;
}
