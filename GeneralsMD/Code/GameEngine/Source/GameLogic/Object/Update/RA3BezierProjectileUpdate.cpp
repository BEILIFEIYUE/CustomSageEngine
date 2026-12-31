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
#include "Common/MapObject.h"
#include "Common/NameKeyGenerator.h"
#include "Common/CustomSageRules.h"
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
#include "GameLogic/Module/RA3AttachUpdate.h"
#include "GameLogic/Module/RA3EncloseUpdate.h"
#include "GameLogic/Module/RA3FXListBehavior.h"
#include "GameLogic/Module/RA3PhysicsBehavior.h"
#include "GameLogic/Module/RA3BezierProjectileUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/RA3MagneticEffectUpdate.h"
#include "GameLogic/Module/RA3ShieldSphereUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3Invisibility.h"
#include "GameLogic/RA3Orders.h"
#include "GameLogic/RA3ShapeTest.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/WeaponEffect.h"
#include "WWMath/DetMath.h"
#include "GameLogic/RA3Weapon/RA3Weapon.h"
#include "GameLogic/RA3Weapon/RA3WeaponSet.h"
#include "GameLogic/RA3Weapon/RA3WeaponTemplate.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3GeometryInfo.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

#define DEFAULT_BEZIER_MAX_LIFESPAN ((UnsignedInt)(10 * LOGICFRAMES_PER_SECOND))

namespace
{
/// (6E0E00's two heights) the water's, or the ground's where there is none
Real surfaceAt(Real x, Real y)
{
	Real water;
	return TheTerrainLogic->isUnderwater(x, y, &water) ? water : TheTerrainLogic->getGroundHeight(x, y);
}

bool logSelfFlight()
{
	static const bool on = getenv("CSE_RA3_ABILITY") && getenv("CSE_RA3_ABILITY")[0] == '1';
	return on;
}

Bool logDetonations()
{
	return RA3ProjectileEnd::logOn();
}

void logDetonation(const Object *projectile, const char *why, const Object *other)
{
	RA3ProjectileEnd::log(projectile, why, other);
}

/// (7B0420, 4EE150, E1 + E2: one that is only destroyed does not die, and its FXListBehavior, C21714, has no part in that: no FX of its death.
/// CSE_RA3_SHOT_GONE_FX_OLD=1, and the other games: as for a death by DETONATED)
Bool showsDeathWhenGone()
{
	return Sage::currentGame() != Sage::Game::RedAlert3 || !RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_SHOT_GONE_FX_OLD"));
}

void tellFXOfDeath(Object *obj)
{
	DamageInfo death;
	death.in.m_damageType = DAMAGE_UNRESISTABLE;
	death.in.m_deathType = DEATH_DETONATED;
	death.in.m_sourceID = INVALID_ID;
	for (BehaviorModule **module = obj->getBehaviorModules(); *module != nullptr; ++module)
		if (RA3FXListBehavior *effects = dynamic_cast<RA3FXListBehavior *>(*module))
			effects->onDie(&death);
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
		{ "RA3PreLandingSeconds", INI::parseReal, nullptr, offsetof(RA3BezierProjectileUpdateModuleData, m_preLandingSeconds) },
		{ "FinalStuckTime", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3BezierProjectileUpdateModuleData, m_finalStuckTime) },
		{ "PreLandingStateTime", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3BezierProjectileUpdateModuleData, m_preLandingStateTime) },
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
	// (74B390, E1) nothing flown yet, asleep till its launch
	m_flightPathStart.zero();
	m_flightPathEnd.zero();
	m_ra3LaunchFrom.zero();
	m_ra3LocalAim.zero();
	m_ra3TargetVecLocal.zero();
	m_ra3Step.zero();
	m_nextPlace.zero();
	m_curveDrift[0].zero();
	m_curveDrift[1].zero();
	if (ownFlight() || !getObject()->isKindOf(KINDOF_PROJECTILE))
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
	if (ownFlight())
		// (C376A8: 6EAA50, E2) under none; HELD is ours, a unit in flight has it (takeOff). CSE_RA3_SHOT_MASKS_OLD=1: under all
		return !Sage::isUprisingData() && RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_SHOT_MASKS_OLD")) ? MAKE_DISABLED_MASK(DISABLED_HELD) : DISABLEDMASK_ALL;
	return getObject()->isKindOf(KINDOF_PROJECTILE) ? DISABLEDMASK_NONE : MAKE_DISABLED_MASK(DISABLED_HELD);
}

//-------------------------------------------------------------------------------------------------
Bool RA3BezierProjectileUpdate::ra3BiteSplitOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_BITE_SPLIT_OLD");
	return TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
Bool RA3BezierProjectileUpdate::ra3SelfWarheadNowOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_SELF_WARHEAD_NOW_OLD");
	return TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
Bool RA3BezierProjectileUpdate::ra3FlightAxis(const Object *obj, Coord3D &axis)
{
	const RA3BezierProjectileUpdate *self = of(obj);
	if (self == nullptr || !self->getRA3BezierProjectileUpdateModuleData()->m_orientToFlightPath)
		return FALSE;
	// SHOCK_NOSE: placeAlongWay (7B08D0, E1) has turned it, a frame behind its step: its matrix is its nose. Before (=1): the last step
	const char *old = CSE_LOGIC_ENV("CSE_RA3_SHOCK_NOSE_OLD");
	if (self->ownFlight() && !(old != nullptr && old[0] == '1'))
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

//=================================================================================================
// Red Alert 3's flight (1.12): a projectile and a unit that is its own projectile fly the same way
//=================================================================================================

//-------------------------------------------------------------------------------------------------
Bool RA3BezierProjectileUpdate::ownFlight() const
{
	if (!Sage::isRedAlert3Family())
		return FALSE;
	const char *old = getObject()->isKindOf(KINDOF_PROJECTILE) ? CSE_LOGIC_ENV("CSE_RA3_BEZIER_FLIGHT_OLD") : CSE_LOGIC_ENV("CSE_RA3_SELF_FLIGHT_OLD");
	return !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/** 7B0040 (E1): who fired it and at what, where it starts, the place it goes to, then off (flyTo). A shot by a projectile (a dying MIRV
	* rocket's) is its producer's. At an object the place is, in this order: where it would stick on it (USE_ATTACHPOS_ON_VICTIM, 70D990),
	* TargetVectorOffset from it on the way back (TARGET_OFFSET_ALONG_TARGET_VECTOR), the point the weapon has chosen on it (6FEDD0, unless
	* IGNORE_CONTACT_POINTS), its position; kept in its frame, for followTarget. toThePlace: the place, though it has a victim (Uprising's
	* ProjectileSelfUsesPathfinder, which 1.12 does not have) */
//-------------------------------------------------------------------------------------------------
void RA3BezierProjectileUpdate::takeOff(const Object *victim, const Coord3D *place, const Object *launcher, const WeaponTemplate *weapon, Bool toThePlace)
{
	const RA3BezierProjectileUpdateModuleData *d = getRA3BezierProjectileUpdateModuleData();
	Object *obj = getObject();
	m_launcherID = launcher == nullptr ? INVALID_ID : launcher->isKindOf(KINDOF_PROJECTILE) ? launcher->getProducerID() : launcher->getID();
	m_victimID = victim != nullptr ? victim->getID() : INVALID_ID;
	m_detonationWeaponTmpl = weapon;
	m_extraBonusFlags = launcher != nullptr ? launcher->getWeaponBonusCondition() : 0;
	m_bounceCount = 0;
	m_ra3LaunchFrom = launcher != nullptr ? *launcher->getPosition() : *obj->getPosition();
	m_ra3BirthFrame = TheGameLogic->getFrame();
	m_state = STATE_FLYING;

	Coord3D to;
	to.zero();
	if (victim != nullptr)
	{
		const Coord3D &there = *victim->getPosition();
		const Weapon *firing = RA3Weapon::ra3FiringNow();
		Coord3D local;
		Bool fixed = FALSE;
		to = there;
		const RA3AttachUpdate *attach = d->m_useAttachPosOnVictim ? RA3AttachUpdate::of(obj) : nullptr;
		if (toThePlace && place != nullptr)
			to = *place;
		else if (attach != nullptr)
			attach->stickPlace(victim, to);
		else if (!d->m_useAttachPosOnVictim && d->m_targetOffsetAlongVec)
		{
			Coord3D back = *obj->getPosition();
			back.sub(there);
			to = *obj->getPosition();
			if (back.lengthSqr() > 0.0001f)
			{
				back.normalize();
				to.x = there.x + back.x * d->m_targetVectorOffset;
				to.y = there.y + back.y * d->m_targetVectorOffset;
				to.z = there.z + back.z * d->m_targetVectorOffset;
			}
		}
		else if (!d->m_useAttachPosOnVictim && !d->m_ignoreContactPoints && firing != nullptr && RA3Weapon::orNone(firing).ra3TakeAim(victim, local, fixed))
			ra3ContactLocalToWorld(victim, local, to);
		Vector3 kept;
		Matrix3D::Inverse_Transform_Vector(*victim->getTransformMatrix(), Vector3(to.x, to.y, to.z), &kept);
		m_ra3LocalAim.set(kept.X, kept.Y, kept.Z);
	}
	else if (place != nullptr)
		to = *place;

	flyTo(to);

	obj->setModelConditionState(MODELCONDITION_THROWN_PROJECTILE);
	if (!d->m_dontSetNoAttackStatus)
		obj->setStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_NO_ATTACK));
	RA3WeaponStatuses::set(obj, "IMMOBILE", TRUE);

	// (776A20) known to the shields from now on
	if (RA3ShieldSphereUpdate::ra3SweepOn() && !m_hasDetonated && !m_flightPath.empty())
		m_ra3Registered = RA3ShieldSphereUpdate::ra3RegisterShot(obj);
}

//-------------------------------------------------------------------------------------------------
/** the speed 77B6C0 takes from the weapon (E1 + E2): ScaleWeaponSpeed: from MinWeaponSpeed on by how far it is, at most MaxWeaponSpeed (the
	* original's bug, kept: the way is squared, the ranges are not; no weapon in the data has it); a WeaponSpeed of 0: a whole number
	* between the other two, drawn; else WeaponSpeed */
//-------------------------------------------------------------------------------------------------
Real RA3BezierProjectileUpdate::speedTo(const Coord3D &to) const
{
	if (m_detonationWeaponTmpl == nullptr)
		return 0.0f;
	const RA3WeaponTemplate &weapon = RA3WeaponTemplate::of(m_detonationWeaponTmpl);
	const Real low = weapon.getRA3SpeedLow(), high = weapon.getRA3SpeedHigh();
	if (weapon.isScaleWeaponSpeed())
	{
		const Coord3D &at = *getObject()->getPosition();
		const Real dx = at.x - to.x, dy = at.y - to.y;
		const Real least = weapon.getMinimumAttackRange();	// (its range less 5, at least 0)
		const Real full = max(weapon.getWeaponSpeed(), low);
		return min((dx * dx + dy * dy - least) / (weapon.getUnmodifiedAttackRange() - least) * (full - low) + low, high);
	}
	return weapon.isRA3SpeedDrawn() ? (Real)GameLogicRandomValue((Int)low, (Int)high) : weapon.getWeaponSpeed();
}

//-------------------------------------------------------------------------------------------------
/** 77B6C0 (E1, E2): from where it is to that place; it goes two steps at once. (Not here: an object of the KindOf THROWN_OBJECT is turned
	* upright first, no template has it; a projectile that comes out of the shroud fades in, drawing only) */
//-------------------------------------------------------------------------------------------------
void RA3BezierProjectileUpdate::flyTo(const Coord3D &to)
{
	const RA3BezierProjectileUpdateModuleData *d = getRA3BezierProjectileUpdateModuleData();
	Object *obj = getObject();
	setWakeFrame(obj, UPDATE_SLEEP_NONE);
	m_flightPathEnd = to;
	if (d->m_crushStyle && TheTerrainLogic->getLayerForDestination(&to) == LAYER_GROUND)
		m_flightPathEnd.z = TheTerrainLogic->getGroundHeight(to.x, to.y);
	m_flightPathSpeed = speedTo(m_flightPathEnd);
	m_ra3Speed = d->m_acceleration == 0.0f ? m_flightPathSpeed : 0.0f;
	m_flightPathStart = *obj->getPosition();
	buildPath(TRUE);
	m_currentFlightPathStep = 0;
	flightUpdate();
	RA3ObjectExtension::savePose(obj, TheGameLogic->getFrame());
	flightUpdate();
}

//-------------------------------------------------------------------------------------------------
/** W3DTerrainLogic +76 (5BA680 -> 8E7400, E1): the highest corner of the height map's cells along the way, at least 0; the last cell is not
	* looked at, and nothing after one off the map */
//-------------------------------------------------------------------------------------------------
Real RA3BezierProjectileUpdate::highestOnTheWay(const Coord3D &from, const Coord3D &to)
{
	const Real CELL = MAP_XY_FACTOR;
	Region3D map;
	TheTerrainLogic->getExtentIncludingBorder(&map);
	auto corner = [CELL](Int x, Int y) { return TheTerrainLogic->getGroundHeight(x * CELL, y * CELL); };

	Int x = (Int)(from.x * 0.1f), y = (Int)(from.y * 0.1f);
	const Int alongX = (Int)(to.x * 0.1f) - x, alongY = (Int)(to.y * 0.1f) - y;
	const Int wayX = alongX < 0 ? -1 : 1, wayY = alongY < 0 ? -1 : 1;
	const Bool byX = abs(alongX) >= abs(alongY);
	const Int cells = byX ? abs(alongX) : abs(alongY), across = byX ? abs(alongY) : abs(alongX);
	if (cells == 0)
		return corner(x, y);

	Real highest = 0.0f;
	Int sum = cells / 2;
	for (Int i = 0; i < cells; ++i)
	{
		if (x * CELL < map.lo.x || y * CELL < map.lo.y || x * CELL >= map.hi.x - CELL || y * CELL >= map.hi.y - CELL)
			break;
		highest = max(highest, max(max(corner(x, y), corner(x + 1, y)), max(corner(x, y + 1), corner(x + 1, y + 1))));
		sum += across;
		if (sum >= cells)
		{
			sum -= cells;
			if (byX)
				y += wayY;
			else
				x += wayX;
		}
		if (byX)
			x += wayX;
		else
			y += wayY;
	}
	return highest;
}

/// the point that far on from one to the other
static Coord3D between(const Coord3D &from, const Coord3D &to, Real part)
{
	Coord3D p;
	p.x = (to.x - from.x) * part + from.x;
	p.y = (to.y - from.y) * part + from.y;
	p.z = (to.z - from.z) * part + from.z;
	return p;
}

//-------------------------------------------------------------------------------------------------
/** 760FB0 (E1 + E2): the points it goes through, one a frame. The two inner points of the curve are so far along the way, and as high above
	* the highest ground on it (or its ends) as the data say: a whole number between the two heights, drawn, less for a target nearer than
	* CurveFlattenMinDist (IGNORE_TERRAIN_HEIGHT: between the ends' heights); SidewaysDrift moves each aside, by whole numbers drawn too,
	* both to one side unless PING_PONG_SIDEWAYS_DRIFT. What is drawn stays when only its end has moved (fresh FALSE), and so does the
	* number of points: 2 to 42. Without heights (their upper ones 0) and drift it goes straight.
	* FIRE_STRAIGHT_THEN_CURVE does nothing: it asks a flag (+208) that is only ever cleared (74B390; its one other writer, 761196, asks it
	* first), the original's bug, kept */
//-------------------------------------------------------------------------------------------------
void RA3BezierProjectileUpdate::buildPath(Bool fresh, Bool straight)
{
	m_domeStep = -1;
	const RA3BezierProjectileUpdateModuleData *d = getRA3BezierProjectileUpdateModuleData();
	const Bool bounced = m_bounceCount != 0;
	const Coord3D from = m_flightPathStart, to = m_flightPathEnd;
	const Real firstTop = d->m_firstHeightMax > -1e29f ? d->m_firstHeightMax : d->m_firstHeight;
	const Real secondTop = d->m_secondHeightMax > -1e29f ? d->m_secondHeightMax : d->m_secondHeight;

	Coord3D first = between(from, to, bounced ? d->m_bounceFirstPercentIndent : d->m_ra3FirstPercentIndentRaw);
	Coord3D second = between(from, to, bounced ? d->m_bounceSecondPercentIndent : d->m_ra3SecondPercentIndentRaw);
	if (d->m_ignoreTerrainHeight)
	{
		if (fresh)
			m_curveScale = 1.0f;
		first.z = between(from, to, d->m_firstPercentHeight).z;
		second.z = between(from, to, d->m_secondPercentHeight).z;
	}
	else
	{
		if (fresh)
		{
			const Real ground = highestOnTheWay(from, to);
			if (bounced)
			{
				m_curveHeight[0] = d->m_bounceFirstHeight;
				m_curveHeight[1] = d->m_bounceSecondHeight;
			}
			else
			{
				m_curveHeight[0] = firstTop == 0.0f ? d->m_firstHeight : (Real)GameLogicRandomValue((Int)d->m_firstHeight, (Int)firstTop);
				m_curveHeight[1] = secondTop == 0.0f ? d->m_secondHeight : (Real)GameLogicRandomValue((Int)d->m_secondHeight, (Int)secondTop);
			}
			m_curveScale = 1.0f;
			if (d->m_curveFlattenMinDist > 0.0f)
			{
				const Real way = sqrtf(sqr(to.z - from.z) + sqr(to.y - from.y) + sqr(to.x - from.x));
				if (way < d->m_curveFlattenMinDist)
					m_curveScale = way / d->m_curveFlattenMinDist;
			}
			const Real base = max(max(ground, from.z), to.z);
			m_curveHeight[0] = m_curveHeight[0] * m_curveScale + base;
			m_curveHeight[1] = m_curveHeight[1] * m_curveScale + base;
		}
		first.z = m_curveHeight[0];
		second.z = m_curveHeight[1];
	}

	if (d->m_sidewaysDrift != 0.0f && !straight)
	{
		if (fresh)
		{
			Coord3D way = to;
			way.sub(from);
			way.normalize();
			const Int most = (Int)d->m_sidewaysDrift;
			const Real one = (Real)GameLogicRandomValue(-most, most) * m_curveScale;
			Real two = (Real)GameLogicRandomValue(-most, most) * m_curveScale;
			if (!d->m_pingPongSidewaysDrift && ((one < 0.0f && two > 0.0f) || (one > 0.0f && two < 0.0f)))
				two = -two;
			m_curveDrift[0].set(way.y * one, -way.x * one, 0.0f);
			m_curveDrift[1].set(way.y * two, -way.x * two, 0.0f);
		}
		first.add(m_curveDrift[0]);
		second.add(m_curveDrift[1]);
	}

	const BezierSegment curve(from, first, second, to);
	if (fresh)
	{
		const Int MOST_POINTS = 42;
		const Real speed = bounced ? m_flightPathSpeed * 0.5f : m_flightPathSpeed;
		const Real points = speed > 0.0f ? ceilf(curve.getApproximateLength(1.0f) / speed) : (Real)MOST_POINTS;
		m_flightPathSegments = points > (Real)MOST_POINTS ? MOST_POINTS : (Int)points;
	}
	if (m_flightPathSegments < 2)
		m_flightPathSegments = 2;

	if (straight || (d->m_sidewaysDrift == 0.0f && firstTop == 0.0f && secondTop == 0.0f))
	{
		const Real part = 1.0f / (Real)(m_flightPathSegments - 1);
		const Coord3D step = { part * (to.x - from.x), (to.y - from.y) * part, (to.z - from.z) * part };
		Coord3D at = from;
		m_flightPath.assign(m_flightPathSegments, from);
		for (Coord3D &point : m_flightPath)
		{
			point = at;
			at.add(step);
		}
	}
	else
		curve.getSegmentPoints(m_flightPathSegments, &m_flightPath);
}

//-------------------------------------------------------------------------------------------------
/** 761920 (E1): from where it is it goes straight to that place, its way begun anew. Who asks: 7CABF0, for a shot that comes back out of time */
//-------------------------------------------------------------------------------------------------
void RA3BezierProjectileUpdate::ra3ComesDown(const Coord3D &at)
{
	if (!ownFlight() || m_state != STATE_FLYING)
		return;
	m_flightPathEnd = at;
	m_flightPathStart = *getObject()->getPosition();
	m_currentFlightPathStep = 0;
	buildPath(TRUE, TRUE);
}

//-------------------------------------------------------------------------------------------------
// CC3 1.9 0x6475D7: retarget an in-flight BezierProjectile to scattered endpoint `at` and rebuild curve.
void RA3BezierProjectileUpdate::cc3ScatterDestination(const Coord3D &at)
{
	Object *obj = getObject();
	if (obj == nullptr || m_state != STATE_FLYING)
		return;
	m_victimID = INVALID_ID;
	m_flightPathEnd = at;
	m_flightPathStart = *obj->getPosition();
	m_currentFlightPathStep = 0;
	if (ownFlight())
		buildPath(TRUE, FALSE);
	else
		calcFlightPathOld(TRUE);
}

//-------------------------------------------------------------------------------------------------
/** 7D8670's second part (E1): its end moves after a target one can see and that is no building or IMMOBILE, by
	* FlightPathAdjustDistPerSecond's part of a frame at most (ADJUST_STRAIGHT_ONLY: along its way only). DONT_TRACK_TARGET: once. (Not
	* here: a target with DEFLECT_INCOMING_FIRE throws it off, 702AD0; nothing in the data gives that status) */
//-------------------------------------------------------------------------------------------------
void RA3BezierProjectileUpdate::followTarget()
{
	const RA3BezierProjectileUpdateModuleData *d = getRA3BezierProjectileUpdateModuleData();
	const Real most = d->m_ra3FlightPathAdjustRaw;
	if (m_victimID == INVALID_ID || most <= 0.0f)
		return;
	const Object *victim = TheGameLogic->findObjectByID(m_victimID);
	if (victim == nullptr || RA3InvisibilityManager::isInvisible(victim) || victim->isKindOf(KINDOF_STRUCTURE) || victim->isKindOf(KINDOF_IMMOBILE))
		return;
	Vector3 now;
	Matrix3D::Transform_Vector(*victim->getTransformMatrix(), Vector3(m_ra3LocalAim.x, m_ra3LocalAim.y, m_ra3LocalAim.z), &now);
	if (d->m_dontTrackTarget)
		m_victimID = INVALID_ID;
	Coord3D by = { now.X - m_flightPathEnd.x, now.Y - m_flightPathEnd.y, now.Z - m_flightPathEnd.z };
	const Real movedSqr = by.lengthSqr();
	if (movedSqr <= 0.1f)
		return;
	if (d->m_adjustStraightOnly)
	{
		Coord3D way = m_flightPathEnd;
		way.sub(m_flightPathStart);
		const Real dot = way.x * by.x + way.z * by.z + way.y * by.y;
		by.set(way.x * dot, way.y * dot, way.z * dot);
	}
	by.normalize();
	const Real length = min(sqrtf(movedSqr), most);
	m_flightPathEnd.x += by.x * length;
	m_flightPathEnd.y += by.y * length;
	m_flightPathEnd.z += by.z * length;
	buildPath(FALSE);
}

//-------------------------------------------------------------------------------------------------
/** 6E0FB0 (E1): where it is this frame, and at which point. At its full speed: at its next point. Until then its way so far and its speed
	* grow (Acceleration), and it is as far along the points; at its full speed once that is no less than the way between two of them */
//-------------------------------------------------------------------------------------------------
Int RA3BezierProjectileUpdate::advance(Coord3D &at)
{
	at = m_flightPath[m_currentFlightPathStep];
	if (m_ra3Speed == m_flightPathSpeed)
		return m_currentFlightPathStep;
	m_ra3Gone += m_ra3Speed;
	m_ra3Speed += getRA3BezierProjectileUpdateModuleData()->m_acceleration;
	const Int last = (Int)m_flightPath.size() - 1;
	Real before = 0.0f;
	for (Int i = 0; i < last; ++i)
	{
		const Coord3D &a = m_flightPath[i], &b = m_flightPath[i + 1];
		const Real piece = sqrtf(sqr(b.z - a.z) + sqr(b.y - a.y) + sqr(b.x - a.x));
		if (m_ra3Speed >= piece)
			m_ra3Speed = m_flightPathSpeed;
		if (before + piece > m_ra3Gone)
		{
			at = between(a, b, piece > 0.0001f ? (m_ra3Gone - before) / piece : 1.0f);
			return i;
		}
		before += piece;
	}
	return last;
}

//-------------------------------------------------------------------------------------------------
/** 7B08D0 (E1): there, turned the way it came the frame before; the way its points go when it has not moved yet. Without a way it stays
	* where it is, as the original does */
//-------------------------------------------------------------------------------------------------
void RA3BezierProjectileUpdate::placeAlongWay(const Coord3D &at)
{
	Object *obj = getObject();
	Coord3D from = RA3ObjectExtension::poseLast(obj), to = *obj->getPosition();
	const Int i = m_currentFlightPathStep, points = (Int)m_flightPath.size();
	if (i == 0 || (to.x == from.x && to.y == from.y && to.z == from.z))
	{
		const Int a = i + 1 < points ? i : i - 1;
		from = m_flightPath[a];
		to = m_flightPath[a + 1];
	}
	Vector3 way(to.x - from.x, to.y - from.y, to.z - from.z);
	if (way.Length2() <= 0.0001f)
		return;
	way.Normalize();
	Matrix3D there;
	there.buildTransformMatrix(Vector3(at.x, at.y, at.z), way);
	obj->setTransformMatrix(&there);
}

//-------------------------------------------------------------------------------------------------
/** 6E0E70 (E1): FALSE: it has gone off, since it fell through a bridge that is whole (on its deck, 2 above), or is a TORPEDO out of the
	* water. A MISSILE never asks the ground */
//-------------------------------------------------------------------------------------------------
Bool RA3BezierProjectileUpdate::staysInTheAir()
{
	Object *obj = getObject();
	const Coord3D at = *obj->getPosition();
	const PathfindLayerEnum before = obj->getLayer(), now = TheTerrainLogic->getHighestLayerForDestination(&at, TRUE);
	if (now != before)
		obj->setLayer(now);
	if (now != LAYER_GROUND)
		return TRUE;
	if (before != LAYER_GROUND)
	{
		Coord3D deck = at;
		deck.z = 9999.0f;
		if (TheTerrainLogic->getHighestLayerForDestination(&deck, TRUE) == before)
		{
			deck.z = TheTerrainLogic->getLayerHeight(deck.x, deck.y, before) + 2.0f;
			obj->setPosition(&deck);
			logDetonation(obj, "onto the bridge it fell through", nullptr);
			hit(nullptr);
			return FALSE;
		}
	}
	if (getRA3BezierProjectileUpdateModuleData()->m_torpedo && !TheTerrainLogic->isUnderwater(at.x, at.y))
	{
		logDetonation(obj, "a torpedo out of the water", nullptr);
		hit(nullptr);
		return FALSE;
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** 6E1190 (E1): DETONATE_ON_APEX at the middle one of its points, or further than MaxDistanceToTravel (0: the data's default, none) */
//-------------------------------------------------------------------------------------------------
Bool RA3BezierProjectileUpdate::wentFarEnough()
{
	const RA3BezierProjectileUpdateModuleData *d = getRA3BezierProjectileUpdateModuleData();
	const Int i = m_currentFlightPathStep, points = (Int)m_flightPath.size();
	if (i >= points)
		return FALSE;
	if (i > 0)
	{
		if (d->m_detonateOnApex && i == points / 2)
			return TRUE;
		Coord3D way = m_flightPath[i];
		way.sub(m_flightPath[i - 1]);
		m_ra3Travelled += way.length();
	}
	return d->m_maxDistanceToTravel > 0.0f && m_ra3Travelled > d->m_maxDistanceToTravel;
}

//-------------------------------------------------------------------------------------------------
/** 7D0C10 (E1): a dome (EncloseBehavior: the Nanoswarm Hive) where its way ends, itself in none and its producer not in that one: at the
	* first point of the rest of its way in the dome's reach it shows EnclosureHitFX, turned back from where it was going, and goes off */
//-------------------------------------------------------------------------------------------------
void RA3BezierProjectileUpdate::meetDome()
{
	if (!RA3EncloseUpdate::zonesOn())
		return;
	const Object *obj = getObject();
	const Object *dome = nullptr;
	if (m_domeStep < 0)
	{
		// (its number must be 0: a PropBody's never is)
		dome = RA3EncloseUpdate::zoneOf(obj) == INVALID_ID && !RA3EncloseUpdate::standsApart(obj) ? RA3EncloseUpdate::domeAt(m_flightPathEnd) : nullptr;
		const RA3EncloseUpdate *its = RA3EncloseUpdate::of(dome);
		if (its == nullptr || RA3EncloseUpdate::zoneOf(TheGameLogic->findObjectByID(obj->getProducerID())) == dome->getID())
			return;
		for (Int i = m_currentFlightPathStep + 1; i < (Int)m_flightPath.size() && m_domeStep < 0; ++i)
		{
			Coord3D off = m_flightPath[i];
			off.sub(*dome->getPosition());
			if (off.length() < its->reach())
				m_domeStep = i;
		}
	}
	if (m_domeStep < 0 || m_currentFlightPathStep != m_domeStep)
		return;
	if (dome == nullptr)
		dome = RA3EncloseUpdate::domeAt(m_flightPathEnd);
	if (dome == nullptr)
	{
		m_domeStep = -1;	// (gone meanwhile)
		return;
	}
	Coord3D back = *obj->getPosition();
	back.sub(m_flightPathEnd);
	RA3EncloseUpdate::shotStops(dome, *obj->getPosition(), back);
	logDetonation(obj, "at a dome", dome);
	goOff();
}

//-------------------------------------------------------------------------------------------------
/** 7D8670 (E1): a frame of its flight. ABOUT_TO_HIT comes on PreLandingStateTime before its last point; it is at that point for two more
	* frames before it goes off (7C3640), or with DONT_DETONATE_WITHOUT_COLLISION just ends its flight. (Not here: PreLandingEmotion,
	* 74B530, not in the data) */
//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3BezierProjectileUpdate::flightUpdate()
{
	const RA3BezierProjectileUpdateModuleData *d = getRA3BezierProjectileUpdateModuleData();
	Object *obj = getObject();
	const Int points = (Int)m_flightPath.size();
	if (points == 0)
		return stuckUpdate();
	if (m_ra3Captured)	// (6E0C20: a black hole armor has it)
		return UPDATE_SLEEP_FOREVER;

	if (d->m_preLandingSeconds != 0.0f && m_currentFlightPathStep == points - (Int)(LOGICFRAMES_PER_SECONDS_REAL * d->m_preLandingSeconds))
		obj->setModelConditionState(MODELCONDITION_ABOUT_TO_HIT);
	followTarget();

	const Int past = m_currentFlightPathStep >= points ? m_currentFlightPathStep : -1;
	if (past >= 0)
		m_currentFlightPathStep = points - 1;
	const Coord3D before = *obj->getPosition();
	Coord3D at;
	m_currentFlightPathStep = advance(at);
	if (d->m_orientToFlightPath && !d->m_tumbleRandomly)
		placeAlongWay(at);
	else
		obj->setPosition(&at);
	m_ra3Step.set(at.x - before.x, at.y - before.y, at.z - before.z);
	// where it will be next, for its speed (6FD340)
	const Coord3D &here = *obj->getPosition();
	if (m_currentFlightPathStep >= points - 1)
		m_nextPlace.set(at.x * 2.0f - here.x, at.y * 2.0f - here.y, at.z * 2.0f - here.z);
	else
		m_nextPlace = m_flightPath[m_currentFlightPathStep + 1];
	RA3ObjectExtension::setNextPlace(obj, m_nextPlace);
	m_ra3StepFrame = TheGameLogic->getFrame();

	if (staysInTheAir())
	{
		if (past >= 0)
			m_currentFlightPathStep = past;
		if (wentFarEnough() || m_currentFlightPathStep > points)
		{
			if (d->m_onlyOnCollision)
				finishFlight();
			else
			{
				logDetonation(obj, "at the end of its flight", nullptr);
				hit(nullptr);
				if (!m_ra3HitShieldFlag)
					SageFXList::doFXPos(d->m_maxDistanceReachedFX, obj->getPosition());
			}
		}
		++m_currentFlightPathStep;
		meetDome();
	}
	return m_flightPath.empty() ? stuckUpdate() : UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
/// held for FinalStuckTime: only with CSE_RA3_SELF_STUCK_OLD=1 (finishFlight), and Uprising's
//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3BezierProjectileUpdate::stuckUpdate()
{
	if (m_state == STATE_STUCK && TheGameLogic->getFrame() < m_stuckUntil)
		return UPDATE_SLEEP_NONE;
	if (m_state == STATE_STUCK)
		letGo();
	m_state = STATE_IDLE;
	return UPDATE_SLEEP_FOREVER;
}

//-------------------------------------------------------------------------------------------------
/// a unit in flight is held (ours: its own mover and orders wait)
void RA3BezierProjectileUpdate::letGo()
{
	Object *obj = getObject();
	if (!obj->isKindOf(KINDOF_PROJECTILE))
		obj->clearDisabled(DISABLED_HELD);
}

//-------------------------------------------------------------------------------------------------
/// (791FD0: B52EA0, E2) the dome its launcher belongs to
static Bool isOwnHive(const Object *launcher, const Object *other)
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_OWN_HIVE_SHOT_OLD");
	return launcher != nullptr && RA3EncloseUpdate::zoneOf(launcher) == other->getID() && !(old != nullptr && old[0] == '1');
}

/** 791FD0 (E1): whether it runs into that object: only while it flies with a warhead; no HORDE, nothing dead, nothing stuck on it (+1208);
	* the one it was fired at, and what the warhead collides with (78C900). The mask is the warhead's (+68), not the firing weapon's: in the data it is on the
	* warheads. CSE_RA3_WARHEAD_COLLIDES_OLD=1: the firing weapon's, as before */
//-------------------------------------------------------------------------------------------------
Bool RA3BezierProjectileUpdate::runsInto(const Object *other) const
{
	if (m_flightPath.empty() || m_detonationWeaponTmpl == nullptr)
		return FALSE;
	if (RA3GameObjectTemplate::of(other->getTemplate()).hasKindOfExtra(RA3GameObjectTemplate::RA3_KIND_HORDE) || other->isEffectivelyDead())
		return FALSE;
	// (one fired in a dome does not run into that dome)
	if (RA3EncloseUpdate::zonesOn() && RA3EncloseUpdate::zoneOf(TheGameLogic->findObjectByID(m_launcherID)) == other->getID())
		return FALSE;
	const RA3AttachUpdate *stuck = RA3AttachUpdate::of(other);
	if (stuck != nullptr && stuck->getParentID() == getObject()->getID())
		return FALSE;
	if (isOwnHive(TheGameLogic->findObjectByID(m_launcherID), other))
		return FALSE;
	const char *old = CSE_LOGIC_ENV("CSE_RA3_WARHEAD_COLLIDES_OLD");
	const RA3WeaponTemplate &weapon = RA3WeaponTemplate::of(m_detonationWeaponTmpl);
	const RA3WeaponTemplate *asks = old != nullptr && old[0] == '1' ? &weapon : weapon.ra3Warhead();
	return asks != nullptr && asks->shouldProjectileCollideWith(TheGameLogic->findObjectByID(m_launcherID), getObject(), other, m_victimID);
}

//-------------------------------------------------------------------------------------------------
/** 6E0C70 (E1): back along its way, by tenths of the way to its point before, at most 13, to the last place where it still touches it */
//-------------------------------------------------------------------------------------------------
void RA3BezierProjectileUpdate::backOutOf(const Object *other)
{
	Object *obj = getObject();
	const Int at = min(max((Int)m_flightPath.size() - 1, 0), m_currentFlightPathStep);
	const Coord3D &back = m_flightPath[max(at - 1, 0)];
	Coord3D p = *obj->getPosition();
	const Coord3D step = { (back.x - p.x) * 0.1f, (back.y - p.y) * 0.1f, (back.z - p.z) * 0.1f };
	for (Int i = 0; i <= 12; ++i)
	{
		p.add(step);
		if (!RA3ShapeTest::geometriesTouch(obj->getGeometryInfo(), p, obj->getOrientation(), other->getGeometryInfo(), *other->getPosition(), other->getOrientation()))
			break;
	}
	p.sub(step);
	obj->setPosition(&p);
}

//-------------------------------------------------------------------------------------------------
/// 6E0E00 (E1): no more than 20 above the water, or the ground or the bridge under it
static Bool isNearTheGround(const Coord3D &at)
{
	Real under;
	if (!TheTerrainLogic->isUnderwater(at.x, at.y, &under))
		under = TheTerrainLogic->getLayerHeight(at.x, at.y, TheTerrainLogic->getHighestLayerForDestination(&at, TRUE));
	return at.z - under <= 20.0f;
}

//-------------------------------------------------------------------------------------------------
/** 7C3640 (E1): it ran into that object, or its flight is over (nullptr). An object: at its side it goes off; with NO_DETONATE it hurts each
	* one once and flies on. Its flight over: it bounces while BounceCount lasts, ends its flight (NO_DETONATE) or goes off; then, near the
	* ground, GroundHitFX and GroundHitWeapon, or those of a bounce. FALSE: it does not fly */
//-------------------------------------------------------------------------------------------------
Bool RA3BezierProjectileUpdate::hit(Object *other)
{
	if (m_flightPath.empty())
		return FALSE;
	const RA3BezierProjectileUpdateModuleData *d = getRA3BezierProjectileUpdateModuleData();
	Object *obj = getObject();
	if (other != nullptr)
	{
		backOutOf(other);
		if (!d->m_noDetonate)
			goOff();
		else if (std::find(m_hitTargets.begin(), m_hitTargets.end(), other->getID()) == m_hitTargets.end())
		{
			// (702F50, 7A0220) its warhead at the other's place, with no victim
			deal(nullptr, *other->getPosition());
			m_hitTargets.push_back(other->getID());
		}
		return TRUE;
	}

	const Coord3D at = *obj->getPosition();
	if (m_bounceCount < d->m_bounceCount)
		bounce();
	else if (d->m_noDetonate)
		finishFlight();
	else
		goOff();
	if (isNearTheGround(*obj->getPosition()))
	{
		const Bool bounced = m_bounceCount != 0;
		if (!m_ra3HitShieldFlag)
		{
			if (bounced)
				SageFXList::doFXPos(d->m_groundBounceFX, &at);
			else
				SageFXList::doFXObj(d->m_groundHitFX, obj, TheGameLogic->findObjectByID(obj->getProducerID()));
		}
		if (const WeaponTemplate *weapon = bounced ? d->m_groundBounceWeapon : d->m_groundHitWeapon)
			TheWeaponStore->createAndFireTempWeapon(weapon, obj, &at);
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** 7B0F10 (E1): on from where it is, BounceDistance the way its last two points went, to the ground (or the bridge) there. Without two
	* points its flight ends */
//-------------------------------------------------------------------------------------------------
void RA3BezierProjectileUpdate::bounce()
{
	const RA3BezierProjectileUpdateModuleData *d = getRA3BezierProjectileUpdateModuleData();
	if (!d->m_dieOnImpact)
		setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
	++m_bounceCount;
	const size_t points = m_flightPath.size();
	if (points < 2)
	{
		finishFlight();
		return;
	}
	const Coord3D &last = m_flightPath[points - 1], &before = m_flightPath[points - 2];
	Coord2D way = { last.x - before.x, last.y - before.y };
	way.normalize();
	Coord3D to = *getObject()->getPosition();
	to.x += d->m_bounceDistance * way.x;
	to.y += d->m_bounceDistance * way.y;
	to.z = TheTerrainLogic->getLayerHeight(to.x, to.y, TheTerrainLogic->getHighestLayerForDestination(&to, TRUE));
	flyTo(to);
}

//-------------------------------------------------------------------------------------------------
/** 7A02F0 (E1): its flight ends and it stays: all of it forgotten, dead with DIE_ON_IMPACT, else free to move and attack; told to wait
	* for FinalStuckTime */
//-------------------------------------------------------------------------------------------------
void RA3BezierProjectileUpdate::finishFlight()
{
	const RA3BezierProjectileUpdateModuleData *d = getRA3BezierProjectileUpdateModuleData();
	Object *obj = getObject();
	obj->clearModelConditionState(MODELCONDITION_THROWN_PROJECTILE);
	obj->clearModelConditionState(MODELCONDITION_ABOUT_TO_HIT);
	m_flightPath.clear();
	m_flightPathSegments = 0;
	m_currentFlightPathStep = 0;
	m_bounceCount = 0;
	m_launcherID = INVALID_ID;
	m_hitTargets.clear();
	m_ra3Registered = FALSE;
	if (logSelfFlight())
		fprintf(stderr, "[ra3ability] frame %u %s lands at %.1f %.1f\n", TheGameLogic->getFrame(), obj->getTemplate()->getName().str(),
			obj->getPosition()->x, obj->getPosition()->y);
	if (d->m_dieOnImpact)
	{
		obj->setModelConditionState(MODELCONDITION_SPLATTED);
		killSelf(DEATH_NORMAL, INVALID_ID);
	}
	obj->clearStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_NO_ATTACK));
	RA3WeaponStatuses::set(obj, "IMMOBILE", FALSE);
	m_state = STATE_IDLE;
	letGo();
	if (obj->getAI() == nullptr)
		return;
	obj->setOrientation(obj->getOrientation());	// (level again: the original's mover sets it each frame)
	// (7A02F0 -> 71B640, E1: a command 45, busy for FinalStuckTime, from itself: it still turns its turrets and shoots, and the next order ends it.)
	// CSE_RA3_SELF_STUCK_OLD=1: held for that long
	RA3AIUpdateInterface *ai = Sage::isUprisingData() ? nullptr : RA3AIUpdateInterface::of(obj);
	if (ai != nullptr && RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_SELF_STUCK_OLD")))
		ai->ra3BusyFor(d->m_finalStuckTime);
	else if (d->m_finalStuckTime > 0)
	{
		m_state = STATE_STUCK;
		m_stuckUntil = TheGameLogic->getFrame() + d->m_finalStuckTime;
		obj->setDisabled(DISABLED_HELD);
	}
}

//-------------------------------------------------------------------------------------------------
/// 79EA50 (E1): UNRESISTABLE damage of all its health, a kill
void RA3BezierProjectileUpdate::killSelf(DeathType death, ObjectID by)
{
	DamageInfo damage;
	damage.in.m_damageType = DAMAGE_UNRESISTABLE;
	damage.in.m_deathType = death;
	damage.in.m_sourceID = by;
	damage.in.m_amount = getObject()->getBodyModule()->getMaxHealth();
	damage.in.m_kill = TRUE;
	getObject()->attemptDamage(&damage);
}

//-------------------------------------------------------------------------------------------------
/** its warhead there (the requests of 7B0420 and 7A0220): on the victim if the warhead has HitStoredTarget or it is a bridge's part, which
	* RA3ProjectileNugget asks; else about the place. A unit fires the weapon it flies with again, for its warheads alone */
//-------------------------------------------------------------------------------------------------
void RA3BezierProjectileUpdate::deal(Object *victim, const Coord3D &at)
{
	if (m_detonationWeaponTmpl == nullptr)
		return;
	Object *obj = getObject();
	RA3ProjectileEnd end(victim != nullptr ? victim->getID() : INVALID_ID, &at, victim != nullptr);
	end.ra3SetShot(obj->getID(), m_ra3HitShieldFlag, m_shieldOwner);
	if (obj->isKindOf(KINDOF_PROJECTILE))
	{
		TheWeaponStore->handleProjectileDetonation(m_detonationWeaponTmpl, obj, &at, m_extraBonusFlags);
		return;
	}
	s_detonating = TRUE;
	if (m_ra3Split)
	{
		s_ra3SplitWeapon = m_detonationWeaponTmpl;
		s_ra3SplitPhase = 2;
	}
	s_ra3LandNow = m_ra3Split || (ra3SelfWarheadNowOn() && !RA3WeaponTemplate::of(m_detonationWeaponTmpl).ra3HasSplitEffects());
	if (victim != nullptr && !victim->isEffectivelyDead())
		TheRA3WeaponStore->createAndForceFireTempWeapon(m_detonationWeaponTmpl, obj, victim);
	else
		TheWeaponStore->createAndFireTempWeapon(m_detonationWeaponTmpl, obj, &at);
	s_ra3SplitPhase = 0;
	s_ra3SplitWeapon = nullptr;
	s_ra3LandNow = FALSE;
	s_detonating = FALSE;
}

//-------------------------------------------------------------------------------------------------
/** 7B0420 (E1): it goes off, once, not with NO_DETONATE: its warhead; then DONT_DIE_ON_DETONATE ends its flight, DETONATE_CALLS_KILL kills
	* it (DETONATED, by its producer), else it is destroyed; hidden and touching nothing from then on. (Not here: PostLandingEmotion, not in
	* the data) */
//-------------------------------------------------------------------------------------------------
void RA3BezierProjectileUpdate::goOff()
{
	const RA3BezierProjectileUpdateModuleData *d = getRA3BezierProjectileUpdateModuleData();
	Object *obj = getObject();
	if (m_hasDetonated || d->m_noDetonate)
		return;
	letGo();
	// (75A7B2) a shot at a bridge's part that missed keeps it as its victim
	const ObjectID victim = m_victimID == INVALID_ID && m_ra3Direct ? m_ra3StoredTargetID : m_victimID;
	deal(TheGameLogic->findObjectByID(victim), *obj->getPosition());
	if (d->m_dontDieOnDetonate)
	{
		finishFlight();
		return;
	}
	if (d->m_detonateCallsKill)
		killSelf(DEATH_DETONATED, obj->getProducerID());
	else
	{
		if (showsDeathWhenGone())
			tellFXOfDeath(obj);
		TheGameLogic->destroyObject(obj);
	}
	if (obj->getDrawable())
		obj->getDrawable()->setDrawableHidden(true);
	obj->setStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_NO_COLLISIONS));
	m_hasDetonated = TRUE;
}

//=================================================================================================
// Its interfaces
//=================================================================================================

//-------------------------------------------------------------------------------------------------
void RA3BezierProjectileUpdate::projectileLaunchAtObjectOrPosition(const Object *victim, const Coord3D *victimPos, const Object *launcher,
	WeaponSlotType wslot, Int specificBarrelToUse, const WeaponTemplate *detWeap, const ParticleSystemTemplate *exhaustSysOverride)
{
	if (!ownFlight())
	{
		projectileLaunchAtObjectOrPositionOld(victim, victimPos, launcher, wslot, specificBarrelToUse, detWeap, exhaustSysOverride);
		return;
	}
	RA3Weapon::positionProjectileForLaunch(getObject(), launcher, wslot, specificBarrelToUse);	// (7AF7F0)
	if (launcher != nullptr)
		takeOff(victim, victimPos, launcher, detWeap);
}

//-------------------------------------------------------------------------------------------------
void RA3BezierProjectileUpdate::projectileFireAtObjectOrPosition(const Object *victim, const Coord3D *victimPos, const WeaponTemplate *detWeap,
	const ParticleSystemTemplate *exhaustSysOverride)
{
	if (ownFlight())
		takeOff(victim, victimPos, TheGameLogic->findObjectByID(m_launcherID), detWeap);
	else
		projectileFireAtObjectOrPositionOld(victim, victimPos, detWeap, exhaustSysOverride);
}

//-------------------------------------------------------------------------------------------------
/// 6D40E0 (E1): what it would run into it hits. The ground (nullptr) is not told to it
Bool RA3BezierProjectileUpdate::projectileHandleCollision(Object *other)
{
	if (!ownFlight())
		return projectileHandleCollisionOld(other);
	if (other != nullptr && runsInto(other))
	{
		logDetonation(getObject(), other->getID() == m_victimID ? "ran into its target" : "ran into something", other);
		hit(other);
	}
	return true;
}

//-------------------------------------------------------------------------------------------------
CollideModuleInterface *RA3BezierProjectileUpdate::getCollide()
{
	if (ownFlight() && !getObject()->isKindOf(KINDOF_PROJECTILE))
		return m_flightPath.empty() ? nullptr : this;
	return getObject()->getPhysics() == nullptr && getProjectileUpdateInterface() != nullptr ? this : nullptr;
}

//-------------------------------------------------------------------------------------------------
/// CSE_RAU_COMPAT_OLD=1, CSE_RAU_WEAPON_MISC_OLD=1: without what only Uprising's weapons have
static Bool uprisingMiscOn()
{
	const char *compat = CSE_LOGIC_ENV("CSE_RAU_COMPAT_OLD"), *misc = CSE_LOGIC_ENV("CSE_RAU_WEAPON_MISC_OLD");
	return !(compat != nullptr && compat[0] == '1') && !(misc != nullptr && misc[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/// (776C30, 776FCB on) a weapon that throws its shooter to a place throws it to the nearest one where it may stand (690F20), and that is claimed for
/// it. CSE_RA3_SELF_LAND_OLD=1: to the place itself. Uprising (787A3A, E2: +138 ProjectileSelfUsesPathfinder): the nearest one only for a weapon that
/// says so (the Reaper's leap does not: it comes down on who stands there), claimed all the same
static Bool landsWhereItMayStand()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_SELF_LAND_OLD");
	return !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/** a weapon whose projectile is its shooter (776A20, E1): one stuck on another that a move order frees lets go first, but not to fly to a place (776C30, E2);
	* from where it stands. idle: an ability's, its unit's orders end */
//-------------------------------------------------------------------------------------------------
Bool RA3BezierProjectileUpdate::launch(const WeaponTemplate *weapon, const Object *target, const Coord3D &pos, Bool idle)
{
	if (!ownFlight())
		return launchOld(weapon, target, pos, idle);
	Object *obj = getObject();
	if (isBusy() || weapon == nullptr || obj->isEffectivelyDead())
		return FALSE;
	if (RA3AttachUpdate *attach = target != nullptr ? RA3AttachUpdate::of(obj) : nullptr)
		attach->letGoToFly();
	m_isSelfFlight = TRUE;
	m_hasDetonated = FALSE;
	m_ra3HitShieldFlag = FALSE;
	m_ra3Split = FALSE;
	m_ra3StoredTargetID = target != nullptr ? target->getID() : INVALID_ID;
	m_ra3Direct = target != nullptr;
	if (AIUpdateInterface *ai = idle ? obj->getAI() : nullptr)
		RA3Orders::aiIdle(ai, RA3Orders::ORIGIN_ABILITY, CMD_FROM_AI);
	obj->setDisabled(DISABLED_HELD);
	Coord3D place = pos;
	const Bool lands = target == nullptr && obj->getAI() != nullptr && landsWhereItMayStand();
	const RA3WeaponTemplate &its = RA3WeaponTemplate::of(weapon);
	if (lands && (!its.isRA3FromUprising() || its.isRA3ProjectileSelfUsesPathfinder()))	// (776C30: 691120)
		RA3Pathfinder::get()->adjustGoalNearestRA3(obj, obj->getAI()->getPathfindLocoProps(), &place, FALSE);
	// (7874A3 to 7875D7, E2) at an object nobody asks for a place: +138 is read at 787A3A alone, and +150, once taken for it, is RevealShroudOnFire
	// (786D72). CSE_RAU_SELF_VICTIM_OLD=1: to a place beside a vehicle or a building
	const char *victimOld = CSE_LOGIC_ENV("CSE_RAU_SELF_VICTIM_OLD");
	const Bool finds = victimOld != nullptr && victimOld[0] == '1' && target != nullptr && its.isRA3ProjectileSelfUsesPathfinder() && !target->isKindOf(KINDOF_INFANTRY) &&
		!target->isAirborneTarget() && obj->getAI() != nullptr && uprisingMiscOn();
	if (finds)
		RA3Pathfinder::get()->adjustGoalNearestRA3(obj, obj->getAI()->getPathfindLocoProps(), &place, FALSE);
	place.z = surfaceAt(place.x, place.y);	// (ours: the callers' places have no height of their own)
	if (lands)
	{
		static const Int submerged = RA3WeaponStatuses::statusIndex("SUBMERGED");
		if (submerged >= 0 && RA3WeaponStatuses::isOn(obj, submerged))
			place.z = obj->getPosition()->z;
		RA3Pathfinder::get()->updateGoalOfOrder(obj, &place, TheTerrainLogic->getLayerForDestination(&place));	// (6B30A0)
	}
	takeOff(target, &place, obj, weapon, finds);
	if (logSelfFlight())
		fprintf(stderr, "[ra3ability] frame %u %s flies itself from %.1f %.1f %.1f to %.1f %.1f %.1f in %d points\n", TheGameLogic->getFrame(),
			obj->getTemplate()->getName().str(), m_flightPathStart.x, m_flightPathStart.y, m_flightPathStart.z, m_flightPathEnd.x,
			m_flightPathEnd.y, m_flightPathEnd.z, m_flightPathSegments);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** (75A5D0, 776A20, E1) every nugget of a weapon runs as it is fired, but a ProjectileNugget only launches: for a weapon that flies its
	* shooter all but its warheads now, those where it goes off (deal) */
//-------------------------------------------------------------------------------------------------
void RA3BezierProjectileUpdate::ra3FireHalf(const WeaponTemplate *weapon, const Object *source, const Object *victim, const Coord3D &at,
	const WeaponBonus &bonus)
{
	if (weapon == nullptr || source == nullptr)
		return;
	m_ra3Split = TRUE;
	s_ra3SplitWeapon = weapon;
	s_ra3SplitPhase = 1;
	const RA3WeaponTemplate &its = RA3WeaponTemplate::of(weapon);
	if (victim != nullptr)
		its.ra3DealNow(source->getID(), victim->getID(), victim->getPosition(), bonus);
	else
		its.ra3DealNow(source->getID(), INVALID_ID, &at, bonus);
	s_ra3SplitWeapon = nullptr;
	s_ra3SplitPhase = 0;
}

//-------------------------------------------------------------------------------------------------
/** 6E1290 (E1): its step for the shields: from its point before to its next one */
//-------------------------------------------------------------------------------------------------
Bool RA3BezierProjectileUpdate::ra3SweepSegment(Coord3D &from, Coord3D &to) const
{
	if (m_hasDetonated || (m_isSelfFlight && !ownFlight()))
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
/// (772C40, 7AB430: the interface's slot 6, 7B0420, E1) there, and off
//-------------------------------------------------------------------------------------------------
void RA3BezierProjectileUpdate::ra3GoOffAt(const Coord3D &at, const char *why, const Object *by)
{
	if (!ownFlight())
	{
		ra3GoOffAtOld(at, why, by);
		return;
	}
	getObject()->setPosition(&at);
	logDetonation(getObject(), why, by);
	goOff();
}

//-------------------------------------------------------------------------------------------------
void RA3BezierProjectileUpdate::ra3ShieldGoOff(const Coord3D &at, ObjectID shieldOwner)
{
	if (m_hasDetonated)
		return;
	getObject()->setPosition(&at);
	m_ra3HitShieldFlag = TRUE;
	m_shieldOwner = shieldOwner;
	ra3GoOffAt(at, "ran into a shield's sphere", TheGameLogic->findObjectByID(shieldOwner));
}

//-------------------------------------------------------------------------------------------------
/** 723A10 (E1): a black hole armor draws it: towards the armor, turning from its way (719F50), the faster the nearer; there it hits it */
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
	if (ownFlight())
	{
		// (6E0C20 with 0: it sleeps and forgets its target; 6FD340: its next place, once it has gone there this frame)
		m_victimID = INVALID_ID;
		if (RA3ObjectExtension::speedToNext(obj, v))
			;
		else if (m_ra3StepFrame == now)
			v.set(m_nextPlace.x - obj->getPosition()->x, m_nextPlace.y - obj->getPosition()->y, m_nextPlace.z - obj->getPosition()->z);
		else
			RA3ObjectExtension::poseVelocity(obj, v, FALSE);
	}
	else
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
	if (ownFlight())
	{
		hit(const_cast<Object *>(armor));	// (723D5B: the interface's slot 3, 7C3640)
		return 2;
	}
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
/// only with CSE_RA3_MAGNET_PULL_OLD=1 (RA3MagneticEffectUpdate)
//-------------------------------------------------------------------------------------------------
void RA3BezierProjectileUpdate::ra3Redirect(const Object *victim)
{
	ra3RedirectOld(victim);
}

//=================================================================================================
// Dispatch, Lifecycle & Serialization
//=================================================================================================

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3BezierProjectileUpdate::update()
{
	if (ownFlight())
		return flightUpdate();
	if (m_isSelfFlight || !getObject()->isKindOf(KINDOF_PROJECTILE))
		return updateSelfFlightOld();
	return m_state == STATE_IDLE ? UPDATE_SLEEP_NONE : updateProjectileFlightOld();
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
	if (getObject()->isKindOf(KINDOF_PROJECTILE))
		return;
	xfer->xferInt( &m_state );
	xfer->xferObjectID( &m_victimID );
	if (ownFlight())
		xfer->xferInt( &m_currentFlightPathStep );
	else
		xfer->xferReal( &m_selfDone );
}

//-------------------------------------------------------------------------------------------------
void RA3BezierProjectileUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 2;	// 2: the points themselves and what was drawn for them (77BCF0)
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

	if (version >= 2)
	{
		Int points = (Int)m_flightPath.size();
		xfer->xferInt( &points );
		m_flightPath.resize(points);
		for (Coord3D &point : m_flightPath)
			xfer->xferCoord3D( &point );
		xfer->xferReal( &m_curveScale );
		for (Int i = 0; i < 2; ++i)
		{
			xfer->xferReal( &m_curveHeight[i] );
			xfer->xferCoord3D( &m_curveDrift[i] );
		}
		xfer->xferCoord3D( &m_nextPlace );
	}
	else
		m_flightPath.clear();
}

//-------------------------------------------------------------------------------------------------
void RA3BezierProjectileUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
	if (m_flightPath.empty() && m_flightPathSegments > 0 && !m_isSelfFlight)	// (saved without its points)
	{
		calcFlightPathOld(FALSE);
		const Real top = max(m_flightPathStart.z, m_flightPathEnd.z);
		const RA3BezierProjectileUpdateModuleData *d = getRA3BezierProjectileUpdateModuleData();
		m_curveHeight[0] = top + d->m_firstHeight;
		m_curveHeight[1] = top + d->m_secondHeight;
	}
	if (m_ra3Registered)
		RA3ShieldSphereUpdate::ra3RegisterShot(getObject());
}

#include "RA3BezierProjectileUpdateOld.inl"
