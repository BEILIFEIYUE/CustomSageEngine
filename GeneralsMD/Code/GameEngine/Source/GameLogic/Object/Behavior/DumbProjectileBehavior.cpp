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

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// FILE: DumbProjectileBehavior.cpp
// Author: Steven Johnson, July 2002
// Desc:

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/LogicSwitch.h"
#include "GameLogic/AIPathfind.h"	// OpenCNC (rules 4, E138 12-01) Pathfinder::ra3Rules4Game

#include "Common/BezierSegment.h"
#include "Common/GameCommon.h"
#include "Common/GameState.h"
#include "Common/Player.h"
#include "Common/ThingTemplate.h"
#include "Common/RandomValue.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameClient/FXList.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Module/DumbProjectileBehavior.h"
#include "GameLogic/Module/RA3BezierProjectileUpdate.h"
#include "GameLogic/Module/FXListDie.h"
#include "GameLogic/TerrainLogic.h"
#include "Common/OpenCNCRules.h"
#include "Common/SageAssetManager.h"
#include "GameLogic/Module/MissileAIUpdate.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/RA3ShieldSphereUpdate.h"	// OpenCNC (rules 4, E169 12-06, bomb47) the shields' sweep of a falling bomb
#include "GameLogic/Module/RA3MagneticEffectUpdate.h"	// OpenCNC (rules 4, E178 12-06) the black hole armors' pull
#include "GameLogic/Weapon.h"
#include "GameLogic/WeaponEffect.h"
#include "WWMath/DetMath.h"	// OpenCNC (M1): the logic's transcendental functions


//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------

//-----------------------------------------------------------------------------
#define DEFAULT_MAX_LIFESPAN ((Int)(10 * LOGICFRAMES_PER_SECOND))

//-----------------------------------------------------------------------------
DumbProjectileBehaviorModuleData::DumbProjectileBehaviorModuleData() :
	m_maxLifespan(DEFAULT_MAX_LIFESPAN),
	m_detonateCallsKill(FALSE),
	m_orientToFlightPath(TRUE),
	m_tumbleRandomly(FALSE),
	m_firstHeight(0.0f),
	m_secondHeight(0.0f),
	m_firstPercentIndent(0.0f),
	m_secondPercentIndent(0.0f),
	m_ra3FirstPercentIndentRaw(-1.0f),
	m_ra3SecondPercentIndentRaw(-1.0f),
	m_garrisonHitKillCount(0),
	m_garrisonHitKillFX(nullptr),
	m_flightPathAdjustDistPerFrame(0.0f),
	m_firstHeightMax(-1e30f),
	m_secondHeightMax(-1e30f),
	m_sidewaysDrift(0.0f),
	m_pingPongSidewaysDrift(FALSE)
{
}

//-----------------------------------------------------------------------------
void DumbProjectileBehaviorModuleData::buildFieldParse(MultiIniFieldParse& p)
{
  UpdateModuleData::buildFieldParse(p);

	static const FieldParse dataFieldParse[] =
	{
		{ "MaxLifespan", INI::parseDurationUnsignedInt, nullptr, offsetof( DumbProjectileBehaviorModuleData, m_maxLifespan ) },
		{ "TumbleRandomly", INI::parseBool, nullptr, offsetof( DumbProjectileBehaviorModuleData, m_tumbleRandomly ) },
		{ "DetonateCallsKill", INI::parseBool, nullptr, offsetof( DumbProjectileBehaviorModuleData, m_detonateCallsKill ) },
		{ "RA3DetonateOnApex", INI::parseBool, nullptr, offsetof( DumbProjectileBehaviorModuleData, m_ra3DetonateOnApex ) },
		{ "RA3IgnoreContactPoints", INI::parseBool, nullptr, offsetof( DumbProjectileBehaviorModuleData, m_ra3IgnoreContactPoints ) },
		{ "RA3MaxDistanceToTravel", INI::parseReal, nullptr, offsetof( DumbProjectileBehaviorModuleData, m_ra3MaxDistance ) },	// (E179 12-06, NBM-16)
		{ "RA3MaxDistanceReachedFX", INI::parseFXList, nullptr, offsetof( DumbProjectileBehaviorModuleData, m_ra3MaxDistanceFX ) },	// (NBM-16)
		{ "RA3GroundHitFX", INI::parseFXList, nullptr, offsetof( DumbProjectileBehaviorModuleData, m_ra3GroundHitFX ) },	// (RAU 1.0 E2: 0x007F7F90 +172)
		{ "RA3Torpedo", INI::parseBool, nullptr, offsetof( DumbProjectileBehaviorModuleData, m_ra3Torpedo ) },
		{ "RA3StraightLine", INI::parseBool, nullptr, offsetof( DumbProjectileBehaviorModuleData, m_ra3StraightLine ) },
		// OpenCNC (rules 4, E169 12-06, bomb47) a bomb's fall (SageObjectImport's ra3BombFallLines)
		{ "RA3BombFall", INI::parseBool, nullptr, offsetof( DumbProjectileBehaviorModuleData, m_ra3BombFall ) },
		{ "RA3BombInitialSpeed", INI::parseReal, nullptr, offsetof( DumbProjectileBehaviorModuleData, m_ra3BombInitialSpeed ) },
		{ "RA3BombAccel", INI::parseReal, nullptr, offsetof( DumbProjectileBehaviorModuleData, m_ra3BombAccel ) },
		{ "RA3BombTerminal", INI::parseReal, nullptr, offsetof( DumbProjectileBehaviorModuleData, m_ra3BombTerminal ) },
		{ "RA3BombForwardDamping", INI::parseReal, nullptr, offsetof( DumbProjectileBehaviorModuleData, m_ra3BombForwardDamping ) },
		{ "RA3BombRotSpeed", INI::parseReal, nullptr, offsetof( DumbProjectileBehaviorModuleData, m_ra3BombRotSpeed ) },
		{ "RA3BombTerminalRot", INI::parseReal, nullptr, offsetof( DumbProjectileBehaviorModuleData, m_ra3BombTerminalRot ) },
		{ "RA3MinDetonationHeight", INI::parseReal, nullptr, offsetof( DumbProjectileBehaviorModuleData, m_ra3MinDetonationHeight ) },
		{ "RA3MinTargetDistance", INI::parseReal, nullptr, offsetof( DumbProjectileBehaviorModuleData, m_ra3MinTargetDistance ) },
		{ "RA3LaunchAtTargetPos", INI::parseBool, nullptr, offsetof( DumbProjectileBehaviorModuleData, m_ra3LaunchAtTargetPos ) },
		// OpenCNC (rules 4, E178 12-06, BOMB-9 / CONST-3: the importer's ra3ShotSweepLines)
		{ "RA3ProjectileUpdateSM", INI::parseInt, nullptr, offsetof( DumbProjectileBehaviorModuleData, m_ra3UpdateSM ) },
		{ "RA3LineMuzzle", INI::parseReal, nullptr, offsetof( DumbProjectileBehaviorModuleData, m_ra3LineMuzzle ) },
		{ "RA3LineAccel", INI::parseReal, nullptr, offsetof( DumbProjectileBehaviorModuleData, m_ra3LineAccel ) },
		{ "RA3LineTerminal", INI::parseReal, nullptr, offsetof( DumbProjectileBehaviorModuleData, m_ra3LineTerminal ) },
		{ "RA3LineMinTargetDistance", INI::parseReal, nullptr, offsetof( DumbProjectileBehaviorModuleData, m_ra3LineMinTarget ) },
		{ "RA3LineLaunchAtTargetPos", INI::parseBool, nullptr, offsetof( DumbProjectileBehaviorModuleData, m_ra3LineAtTarget ) },
		{ "OrientToFlightPath", INI::parseBool, nullptr, offsetof( DumbProjectileBehaviorModuleData, m_orientToFlightPath ) },

		{ "FirstHeight",					INI::parseReal,						nullptr, offsetof( DumbProjectileBehaviorModuleData, m_firstHeight ) },
		{ "SecondHeight",					INI::parseReal,						nullptr, offsetof( DumbProjectileBehaviorModuleData, m_secondHeight ) },
		{ "FirstPercentIndent",		INI::parsePercentToReal,	nullptr, offsetof( DumbProjectileBehaviorModuleData, m_firstPercentIndent ) },
		{ "SecondPercentIndent",	INI::parsePercentToReal,	nullptr, offsetof( DumbProjectileBehaviorModuleData, m_secondPercentIndent ) },
		{ "RA3FirstPercentIndentRaw",	INI::parseReal,	nullptr, offsetof( DumbProjectileBehaviorModuleData, m_ra3FirstPercentIndentRaw ) },	// (E153 12-05, ARP-8)
		{ "RA3SecondPercentIndentRaw",	INI::parseReal,	nullptr, offsetof( DumbProjectileBehaviorModuleData, m_ra3SecondPercentIndentRaw ) },	// (E153 12-05, ARP-8)

		{ "GarrisonHitKillRequiredKindOf", KindOfMaskType::parseFromINI, nullptr, offsetof( DumbProjectileBehaviorModuleData, m_garrisonHitKillKindof ) },
		{ "GarrisonHitKillForbiddenKindOf", KindOfMaskType::parseFromINI, nullptr, offsetof( DumbProjectileBehaviorModuleData, m_garrisonHitKillKindofNot ) },
		{ "GarrisonHitKillCount", INI::parseUnsignedInt, nullptr, offsetof( DumbProjectileBehaviorModuleData, m_garrisonHitKillCount ) },
		{ "GarrisonHitKillFX", INI::parseFXList, nullptr, offsetof( DumbProjectileBehaviorModuleData, m_garrisonHitKillFX ) },

		{ "FlightPathAdjustDistPerSecond", INI::parseVelocityReal, nullptr, offsetof( DumbProjectileBehaviorModuleData, m_flightPathAdjustDistPerFrame ) },

		// Red Alert 3's BezierProjectile (SageObjectImport)
		{ "FirstHeightMax",				INI::parseReal,						nullptr, offsetof( DumbProjectileBehaviorModuleData, m_firstHeightMax ) },
		{ "SecondHeightMax",			INI::parseReal,						nullptr, offsetof( DumbProjectileBehaviorModuleData, m_secondHeightMax ) },
		{ "SidewaysDrift",				INI::parseReal,						nullptr, offsetof( DumbProjectileBehaviorModuleData, m_sidewaysDrift ) },
		{ "PingPongSidewaysDrift",	INI::parseBool,						nullptr, offsetof( DumbProjectileBehaviorModuleData, m_pingPongSidewaysDrift ) },
		{ "RA3Acceleration",			INI::parseAccelerationReal,						nullptr, offsetof( DumbProjectileBehaviorModuleData, m_ra3Acceleration ) },
		{ "RA3MaxPathPoints",			INI::parseInt,						nullptr, offsetof( DumbProjectileBehaviorModuleData, m_ra3MaxPathPoints ) },
		{ "RA3CurveFlattenMinDist",	INI::parseReal,						nullptr, offsetof( DumbProjectileBehaviorModuleData, m_ra3CurveFlattenMinDist ) },
		{ "RA3FlightPathAdjustRaw",	INI::parseReal,	nullptr, offsetof( DumbProjectileBehaviorModuleData, m_ra3FlightPathAdjustRaw ) },	// (E247 12-13, BEZIER_ADJUST)
		{ "RA3TargetVectorOffset",	INI::parseReal,	nullptr, offsetof( DumbProjectileBehaviorModuleData, m_ra3TargetVectorOffset ) },
		{ "RA3TargetOffsetAlongVec", INI::parseBool, nullptr, offsetof( DumbProjectileBehaviorModuleData, m_ra3TargetOffsetAlongVec ) },
		{ "RA3ProjectilePath", INI::parseAsciiString, nullptr, offsetof( DumbProjectileBehaviorModuleData, m_ra3ProjectilePath ) },


		{ nullptr, nullptr, nullptr, 0 }
	};

  p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------

//-------------------------------------------------------------------------------------------------
DumbProjectileBehavior::DumbProjectileBehavior( Thing *thing, const ModuleData* moduleData ) : UpdateModule( thing, moduleData )
{
	m_launcherID = INVALID_ID;
	m_victimID = INVALID_ID;
	m_ra3StoredTargetID = INVALID_ID;
	m_ra3Direct = FALSE;
	m_ra3HasLocalAim = FALSE;
	m_ra3AimFixed = FALSE;
	m_ra3LocalAim.zero();
	m_ra3HasTargetVecOffset = FALSE;
	m_ra3TargetVecLocal.zero();
	m_detonationWeaponTmpl = nullptr;
	m_lifespanFrame = 0;
	m_flightPath.clear();
	m_flightPathSegments = 0;
	m_flightPathSpeed = 0;
	m_flightPathStart.zero();
	m_flightPathEnd.zero();
	m_currentFlightPathStep = 0;
	m_extraBonusFlags = 0;
	m_ra3BombPos.zero();	// OpenCNC (rules 4, E169 12-06, bomb47)
	m_ra3BombTarget.zero();
	m_ra3BombPrev.zero();
	m_ra3LaunchFrom.zero();	// OpenCNC (rules 4, E178 12-06)
	m_ra3LinePrev.zero();
	m_ra3LineNow.zero();
	m_ra3LineStep.zero();
	m_ra3LineGoal.zero();

  m_hasDetonated = FALSE;
}

//-------------------------------------------------------------------------------------------------
DumbProjectileBehavior::~DumbProjectileBehavior()
{
}

//-------------------------------------------------------------------------------------------------
inline Bool within(Real min, Real val, Real max)
{
	return min <= val && val <= max;
}

//-------------------------------------------------------------------------------------------------
inline Bool notWithin(Real min, Real val, Real max)
{
	return val < min || val > max;
}

#ifdef NOT_IN_USE

#define NO_ONLY_RETURN_CLIPPED_PITCHES

//-------------------------------------------------------------------------------------------------
static Bool calcTrajectory(
	const Coord3D& start,		// in: where the projectile starts
	const Coord3D& end,			// in: where the projectile wants to end up
	Real velocity,					// in: the initial speed of the projectile
	Real minPitch,					// in: min pitch (-PI/2)
	Real maxPitch,					// in: max pitch (-PI/2)
	Bool preferShortPitch,	// in: prefer the shorter or longer path?
	Real& angle,						// out: the angle to aim
	Real& pitch							// out: the pitch to aim for
)
{
	Bool exactTarget = false;

	angle = 0.0f;
	pitch = 0.0f;

	if (velocity <= 0.0f)
	{
		DEBUG_CRASH(("cant get there from here (1)"));
		return false;
	}

	Real dx = end.x - start.x;
	Real dy = end.y - start.y;
	Real dz = end.z - start.z;

	// calculating the angle is trivial.
	angle = DETMATH_atan2(dy, dx);

	// calculating the pitch requires a bit more effort.
	Real horizDistSqr = sqr(dx) + sqr(dy);
	Real horizDist = sqrt(horizDistSqr);

	// calc the two possible pitches that will cover the given horizontal range.
	// (this is actually only true if dz==0, but is a good first guess)
	Real gravity = fabs(TheGlobalData->m_gravity);
	Real gravityTwoDZ = gravity * 2.0f * dz;

	// let's start by aiming directly for it. we know this isn't right (unless gravity
	// is zero, which it's not) but is a good starting point...
	Real theta = DETMATH_atan2(dz, horizDist);
	// if the angle isn't pretty shallow, we can get a better initial guess by using
	// the code below...
	const Real SHALLOW_ANGLE = 0.5f * PI / 180.0f;
	if (fabs(theta) > SHALLOW_ANGLE)
	{
		Real t = horizDist / velocity;
		Real vz = (dz/t + 0.5f*gravity*t);
		Real sineOfAngle = clamp(-1.0f, vz / velocity, 1.0f);
		theta = ASin(sineOfAngle)*0.5f;
	}

/*
	this is, in theory, the "right" formula for dz==0, but I
	get better results with the stuff above:

	Real sineOfAngle = (gravity * horizDist) / sqr(velocity);
	if (sineOfAngle > 1.0f)
	{
		return false;
	}
	Real theta = ASin(sineOfAngle)*0.5f;
*/

	Real pitches[2];
	Real cosPitches[2];
	Real sinPitches[2];
	Real theta_min = max(minPitch, -PI/2);
	Real theta_max = min(maxPitch, PI/2);
	const Real MIN_ANGLE_DIFF = (PI/(180.0f*16.0f));	// 1/16th of a degree. yes, we need that accuracy.
//Int numLoops = 0;
	while (theta_max > theta_min + MIN_ANGLE_DIFF)
	{
//++numLoops;
		pitches[0] = theta;	// shallower angle
		pitches[1] = (theta >= 0.0) ? (PI/2 - theta) : (-PI/2 - theta);	// steeper angle

		DEBUG_ASSERTCRASH(pitches[0]<=PI/2&&pitches[0]>=-PI/2,("bad pitches[0] %f",rad2deg(pitches[0])));
		DEBUG_ASSERTCRASH(pitches[1]<=PI/2&&pitches[1]>=-PI/2,("bad pitches[1] %f",rad2deg(pitches[1])));

		// calc the horiz-speed & time for each.
		// note that time can only be negative for 90<angle<270, and since we
		// ruled those out above, we're gold.
		sinPitches[0] = Sin(pitches[0]);
		sinPitches[1] = Sin(pitches[1]);
		cosPitches[0] = Cos(pitches[0]);
		cosPitches[1] = Cos(pitches[1]);
		Real t0 = (horizDist / (velocity * cosPitches[0]));
		Real t1 = (horizDist / (velocity * cosPitches[1]));

		t0 = MAX(0,t0);
		t1 = MAX(0,t1);


		DEBUG_ASSERTCRASH(t0>=0&&t1>=0,("neg time"));

		Int preferred = ((t0 < t1) == (preferShortPitch)) ? 0 : 1;

		// ok, NOW... since dz is virtually NEVER zero, do a little approximation
		// to get a better guess. (solving the equations directly are hard and
		// it's simpler to approximate)
		Bool tooClose = false;
		Real vx, vz, root;

		vz = velocity*sinPitches[preferred];

		root = sqr(vz) - gravityTwoDZ;
		if (root < 0.0f)
		{
			// oops, no solution for our preferred pitch. try the other one.
			if (preferred == 0)
				tooClose = true;	// if this fails for the shallow case, it's 'cuz the result is too close
			preferred = 1 - preferred;
			vz = velocity*sinPitches[preferred];
			root = sqr(vz) - gravityTwoDZ;
			if (root < 0.0f)
			{
				DEBUG_CRASH(("cant get there from here (2)"));
				return false;
			}
		}

#ifdef ONLY_RETURN_CLIPPED_PITCHES
		// if we get this far, we have some plausible solution...
		// it actually may be off, but let's go ahead and set the result
		// (along with the "exact" flag) so that the caller will want to
		// try to use the result. (we'll probably iterate and overwrite
		// this result with a more precise one.)
		if (within(minPitch, pitches[preferred], maxPitch))
		{
			pitch = pitches[preferred];
			exactTarget = true;
		}
#else
		// if we get this far, we have some plausible solution...
		// it actually may be off, but let's go ahead and set the result
		// (along with the "exact" flag) so that the caller will want to
		// try to use the result. (we'll probably iterate and overwrite
		// this result with a more precise one.) NOTE however that we
		// don't validate it's within the proper range... caller must do that!
		pitch = pitches[preferred];
		exactTarget = true;
#endif

		vx = velocity*cosPitches[preferred];
		Real actualRange = (vx*(vz + sqrt(root)))/gravity;
		const Real CLOSE_ENOUGH_RANGE = 5.0f;
		if (tooClose || (actualRange < horizDist - CLOSE_ENOUGH_RANGE))
		{
			theta_min = theta;
			theta = (theta + theta_max) * 0.5f;
		}
		else if (actualRange > horizDist + CLOSE_ENOUGH_RANGE)
		{
			theta_max = theta;
			theta = (theta + theta_min) * 0.5f;
		}
		else
		{
			break;
		}
	}

//DEBUG_LOG(("took %d loops to find a match",numLoops));
	if (exactTarget)
		return true;

	return false;
}

#endif // NOT_IN_USE

//-------------------------------------------------------------------------------------------------
// Prepares the missile for launch via proper weapon-system channels.
//-------------------------------------------------------------------------------------------------
void DumbProjectileBehavior::projectileLaunchAtObjectOrPosition(
	const Object* victim,
	const Coord3D* victimPos,
	const Object* launcher,
	WeaponSlotType wslot,
	Int specificBarrelToUse,
	const WeaponTemplate* detWeap,
	const ParticleSystemTemplate* exhaustSysOverride
)
{
	const DumbProjectileBehaviorModuleData* d = getDumbProjectileBehaviorModuleData();

	DEBUG_ASSERTCRASH(specificBarrelToUse>=0, ("specificBarrelToUse must now be explicit"));

	m_launcherID = launcher ? launcher->getID() : INVALID_ID;
	m_extraBonusFlags = launcher ? launcher->getWeaponBonusCondition() : 0;
	m_victimID = victim ? victim->getID() : INVALID_ID;
	m_detonationWeaponTmpl = detWeap;
	m_lifespanFrame = TheGameLogic->getFrame() + d->m_maxLifespan;

	Object* projectile = getObject();

	Weapon::positionProjectileForLaunch(projectile, launcher, wslot, specificBarrelToUse);

	projectileFireAtObjectOrPosition( victim, victimPos, detWeap, exhaustSysOverride );

	// OpenCNC (rules 4, E178 12-06, BOMB-9 / NBM-11: 776A20, E1) a projectile a weapon launched goes in TheShieldSphereManager's table (up
	// to 400); its launcher's position kept (7BB870 +4 / 7B0040 +12: 723A10's interface slot 9) and its launch's frame (723A10's +2)
	if( RA3ShieldSphereUpdate::ra3SweepOn() || RA3MagneticEffectUpdate::ra3PullOn() )
	{
		m_ra3BirthFrame = TheGameLogic->getFrame();
		m_ra3LaunchFrom = launcher != nullptr ? *launcher->getPosition() : *projectile->getPosition();
		if( RA3ShieldSphereUpdate::ra3SweepOn() && !m_hasDetonated )
			m_ra3Registered = RA3ShieldSphereUpdate::ra3RegisterShot( projectile );
	}
}

//-------------------------------------------------------------------------------------------------
// The actual firing of the missile once setup. Uses a Bezier curve with points parameterized in ini
//-------------------------------------------------------------------------------------------------
void DumbProjectileBehavior::projectileFireAtObjectOrPosition( const Object *victim, const Coord3D *victimPos, const WeaponTemplate *detWeap, const ParticleSystemTemplate* exhaustSysOverride )
{
	const DumbProjectileBehaviorModuleData* d = getDumbProjectileBehaviorModuleData();
	Object* projectile = getObject();
	Real weaponSpeed = detWeap ? detWeap->getWeaponSpeed() : 0.0f;
	Real minWeaponSpeed = detWeap ? detWeap->getMinWeaponSpeed() : 0.0f;

	// if an object, aim at the center, not the ground part
	const char *ra3TargetVecOld = GGC_LOGIC_ENV("GGC_RA3_BEZIER_TARGET_OFFSET_OLD");
	const Bool ra3TargetVecOn = TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() &&
		!(ra3TargetVecOld && ra3TargetVecOld[0] == '1');
	m_ra3HasTargetVecOffset = FALSE;
	m_ra3TargetVecLocal.zero();
	Coord3D victimPosToUse;
	if (victim)
	{
		if (ra3TargetVecOn && d->m_ra3TargetOffsetAlongVec)
		{
			const Coord3D *pp = projectile->getPosition();
			const Coord3D *tp = victim->getPosition();
			const Real vx = pp->x - tp->x, vy = pp->y - tp->y, vz = pp->z - tp->z;
			const Real vlenSq = vx * vx + vy * vy + vz * vz;
			victimPosToUse = *pp;
			if (vlenSq > 0.0001f)
			{
				const Real inv = 1.0f / sqrtf(vlenSq);
				victimPosToUse.x = tp->x + vx * inv * d->m_ra3TargetVectorOffset;
				victimPosToUse.y = tp->y + vy * inv * d->m_ra3TargetVectorOffset;
				victimPosToUse.z = tp->z + vz * inv * d->m_ra3TargetVectorOffset;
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
			// OpenCNC (rules 4; round 24 D 24.8 (b) change 1) to its Red Alert 3 shape (the gatehouse's kiosk: ra3AimAtGeometry)
			Coord3D ra3Aim;
			if (ra3AimAtGeometry(victim, ra3Aim))
				victimPosToUse = ra3Aim;
			// OpenCNC (rules 4, round 25 D section 8 (b) step 1) to a contact point, when the rule gives one (ra3PickAim)
			// OpenCNC (rules 4, E251 12-14, the fourth cycle's no. 1 TEMP_AIM_BASE: R51-12, Weapon::ra3AimsAtBase) a temporary weapon's (not an
			// ability's): at the victim's position and following it there (local (0, 0, 0), not fixed), no contact point drawn
			const Weapon *ra3Firing = Weapon::ra3FiringNow();
			if (ra3Firing != nullptr && ra3Firing->ra3AimsAtBase())
			{
				victimPosToUse = *victim->getPosition();
				m_ra3HasLocalAim = TRUE;
				m_ra3AimFixed = FALSE;
				m_ra3LocalAim.zero();
			}
			else
				ra3PickAim(victim, detWeap, victimPosToUse);
		}
	}
	else
	{
		victimPosToUse = *victimPos;
		m_ra3HasLocalAim = FALSE;
	}

	if( detWeap  &&  detWeap->isScaleWeaponSpeed() )
	{
		// Some weapons want to scale their start speed to the range
		Real minRange = detWeap->getMinimumAttackRange();
		Real maxRange = detWeap->getUnmodifiedAttackRange();
		Real range = sqrt(ThePartitionManager->getDistanceSquared( projectile, &victimPosToUse, FROM_CENTER_2D ) );
		Real rangeRatio = (range - minRange) / (maxRange - minRange);
		m_flightPathSpeed = (rangeRatio * (weaponSpeed - minWeaponSpeed)) + minWeaponSpeed;
	}
	else
	{
		m_flightPathSpeed = weaponSpeed;
	}

 	PhysicsBehavior* physics = projectile->getPhysics();
 	if ( d->m_tumbleRandomly && physics)
	{
		physics->setPitchRate( GameLogicRandomValueReal( -1.0f/PI, 1.0f/PI ) );
		physics->setYawRate( GameLogicRandomValueReal( -1.0f/PI, 1.0f/PI ) );
		physics->setRollRate( GameLogicRandomValueReal( -1.0f/PI, 1.0f/PI ) );
	}

	// OpenCNC (rules 4, E169 12-06, bomb47) a BombProjectile with MoveToGround falls from where it is (ra3BombLaunch), no curve to its
	// target; GGC_RA3_BOMB_FALL_OLD=1: the curve, as before
	// OpenCNC (rules 4, E178 12-06, CONST-3: 709680 / 6EA4A0, E1) a StraightLineProjectile: the original's straight flight kept beside
	// ours, for the shields' sweep (ra3SweepSegment); ours flies on as before
	// OpenCNC (rules 4, E211 12-08, 9-1 STRAIGHT_PROJ) with GGC_RA3_STRAIGHT_PROJ_OLD unset that line is its own flight (ra3LineFly below)
	const Bool ra3Line = ra3LineFlightOn();
	if( d->m_ra3UpdateSM == 1 && ( RA3ShieldSphereUpdate::ra3SweepOn() || ra3Line ) )
		ra3LineLaunch( victimPosToUse );
	if( ra3BombFallOn() )
	{
		ra3BombLaunch( victimPosToUse );
		return;
	}
	// OpenCNC (rules 4, E211 12-08, 9-1 STRAIGHT_PROJ: R48C-4, E1 + E2) a StraightLineProjectile flies that line (ra3LineFly): no curve, not
	// after its victim. GGC_RA3_STRAIGHT_PROJ_OLD=1: the curve (round 9's whole frames in it, GGC_RA3_STRAIGHT_OLD) and the line beside it
	// for the shields' sweep only, as before
	if( ra3Line )
	{
		ra3LineFly( victimPosToUse );
		return;
	}

	m_flightPathStart = *getObject()->getPosition();
	m_flightPathEnd = victimPosToUse;
	if (!calcFlightPath(true))
	{
		//Can only fail if wildly incorrect points
		TheGameLogic->destroyObject( projectile );
		return;
	}
	m_currentFlightPathStep = 0;// We are at the first point, because the launching put us there
	// OpenCNC (Red Alert 3): with an Acceleration it sets off standing (BezierProjectileBehavior 0x77B6C0)
	m_ra3Speed = 0.0f;
	m_ra3Gone = 0.0f;
	m_ra3Travelled = 0.0f;	// OpenCNC (rules 4, E179 12-06, NBM-16) its way from here
	m_ra3AtSpeed = d->m_ra3Acceleration <= 0.0f;
}

//-------------------------------------------------------------------------------------------------
/** A number in [0, 1) that belongs to this projectile. Red Alert 3's BezierProjectile picks each shot's heights
	* and sideways bend at random; here they come from the projectile's ID, so that they stay the same each time
	* the path is worked out again (FlightPathAdjustDistPerSecond, a loaded game) and need neither the logic's
	* random numbers nor anything saved. */
//-------------------------------------------------------------------------------------------------
static Real shotFraction( ObjectID id, UnsignedInt salt )
{
	UnsignedInt h = (UnsignedInt)id * 0x9E3779B1u + salt * 0x85EBCA77u;
	h ^= h >> 15;
	h *= 0x2C1B3C6Du;
	h ^= h >> 12;
	h *= 0x297A2D39u;
	h ^= h >> 15;
	return (Real)(h & 0xFFFFFFu) / (Real)0x1000000u;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void DumbProjectileBehavior::ra3Redirect( const Object *victim )
{
	// OpenCNC (rules 4, E169 12-06, bomb47 + the black hole armor: 7B9C60 / 7AB520 / 723A10, E1; pkg_bomb_1206.md 9) a falling bomb
	// drawn by an Assault destroyer's armor (RA3MagneticEffectUpdate): the original pulls it to the destroyer (723A10: moved toward
	// it each update, MinimumPullVelocity .. MaximumPullVelocity; on it, it goes off). STAND-IN: it leaves its fall and flies the
	// curve to the destroyer below, as every bomb did before (GGC_RA3_BOMB_FALL_OLD=1)
	// (BOMB-13) a falling bomb whose test has passed goes off at its next update, where it is: not drawn away
	if( m_ra3BombFalling && m_ra3BombDue != 0 )
		return;
	if( m_ra3BombFalling && victim != nullptr )
	{
		m_ra3BombFalling = FALSE;
		getObject()->setPosition( &m_ra3BombPos );
		m_victimID = INVALID_ID;
		m_flightPath.clear();
		m_flightPath.push_back( m_ra3BombPos );
	}
	// OpenCNC (rules 4, E211 12-08, 9-1) a straight shot flying its line, turned by an armor the HEAD's way (only with
	// GGC_RA3_MAGNET_PULL_OLD=1: the original has no turn, 723A10 pulls it): as a falling bomb, it leaves its line for the curve to the
	// armor (STAND-IN, a mixed setting); one due to go off (DetonateState) is not drawn away
	if( m_ra3LineFlying && m_ra3LineDone )
		return;
	if( m_ra3LineFlying && victim != nullptr )
	{
		m_ra3LineFlying = FALSE;
		m_victimID = INVALID_ID;
		m_flightPath.clear();
		m_flightPath.push_back( *getObject()->getPosition() );
	}
	if( !victim || m_victimID == victim->getID() || m_flightPath.empty() )
		return;
	m_victimID = victim->getID();
	m_flightPathStart = *getObject()->getPosition();
	victim->getGeometryInfo().getCenterPosition( *victim->getPosition(), m_flightPathEnd );
	Coord3D ra3Aim;	// (rules 4, round 24 D 24.8 (b): its Red Alert 3 shape, ra3AimAtGeometry)
	if( ra3AimAtGeometry( victim, ra3Aim ) )
		m_flightPathEnd = ra3Aim;
	ra3PickAim( victim, m_detonationWeaponTmpl, m_flightPathEnd );	// (r25 D 8 (b) step 1) a contact point on the new one
	if( calcFlightPath( true ) )
	{
		m_currentFlightPathStep = 0;
		m_ra3Gone = 0.0f;
	}
}

//-------------------------------------------------------------------------------------------------
/// OpenCNC (rules 4, E145 12-04, the weapon package two: WPN-2) Weapon.h
Bool ra3ProjectileIgnoresContactPoints( const ThingTemplate *projectile )
{
	if( projectile == nullptr )
		return FALSE;
	const ModuleInfo &mi = projectile->getBehaviorModuleInfo();
	for( Int i = 0; i < mi.getCount(); ++i )
	{
		if( const RA3BezierProjectileUpdateModuleData *bp = dynamic_cast<const RA3BezierProjectileUpdateModuleData *>( mi.getNthData( i ) ) )
			return bp->m_ignoreContactPoints;
		if( const DumbProjectileBehaviorModuleData *d = dynamic_cast<const DumbProjectileBehaviorModuleData *>( mi.getNthData( i ) ) )
			return d->m_ra3IgnoreContactPoints;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
void DumbProjectileBehavior::ra3PickAim( const Object *victim, const WeaponTemplate *weapon, Coord3D &aim )
{
	m_ra3HasLocalAim = FALSE;
	m_ra3AimFixed = FALSE;
	const Object *launcher = TheGameLogic->findObjectByID( m_launcherID );
	const Coord3D *from = launcher != nullptr ? launcher->getPosition() : getObject()->getPosition();
	Coord3D local;
	Bool fixed = FALSE;
	// OpenCNC (rules 4, E145 12-04, the weapon package two: WPN-2) launched by a weapon firing now: the point it keeps (chosen at its
	// ReAcquireDetailType's time, Weapon::ra3Reacquire), no draw here; else (redirected, GGC_RA3_REACQUIRE_OLD=1) as before
	const Weapon *ra3Firing = Weapon::ra3FiringNow();
	const Bool ra3Took = ra3Firing != nullptr && ra3Firing->ra3TakeAim( victim, local, fixed );
	if( !ra3Took && !ra3PickContactPoint( from, victim, weapon, getDumbProjectileBehaviorModuleData()->m_ra3IgnoreContactPoints, local, fixed ) )
		return;
	m_ra3HasLocalAim = TRUE;
	m_ra3AimFixed = fixed;
	m_ra3LocalAim = local;
	ra3ContactLocalToWorld( victim, local, aim );
	// (diagnosis, reads only) GGC_RA3_CONTACT_LOG=1: each contact point chosen
	if( getenv( "GGC_RA3_CONTACT_LOG" ) != nullptr )
		fprintf( stderr, "[contact] f%u %s %u -> %s %u (%zu points%s): from %.1f %.1f %.1f, local %.1f %.1f %.1f, at %.1f %.1f %.1f (victim at %.1f %.1f %.1f)\n",
			TheGameLogic->getFrame(), getObject()->getTemplate()->getName().str(), (unsigned)getObject()->getID(),
			victim->getTemplate()->getName().str(), (unsigned)victim->getID(), victim->getTemplate()->getRA3ContactPoints().size(),
			fixed ? ", fixed" : "", from->x, from->y, from->z, local.x, local.y, local.z, aim.x, aim.y, aim.z,
			victim->getPosition()->x, victim->getPosition()->y, victim->getPosition()->z );
}

//-------------------------------------------------------------------------------------------------
Bool DumbProjectileBehavior::calcFlightPath(Bool recalcNumSegments)
{
	const DumbProjectileBehaviorModuleData* d = getDumbProjectileBehaviorModuleData();

	Coord3D controlPoints[4];
	//First point is us, last point is them
	controlPoints[0] = m_flightPathStart;
	controlPoints[3] = m_flightPathEnd;

	Real highestInterveningTerrain;
	Bool onMap = ThePartitionManager->estimateTerrainExtremesAlongLine( controlPoints[0], controlPoints[3], nullptr, &highestInterveningTerrain, nullptr, nullptr );
	if( !onMap )
	{
		return false;
	}

	// X and Y for inner points are along the line between us, so normalize and scale a vector between us, but
	// only use the x and y of the result
	Vector3 targetVector;// 0 origin vector between me and him
	targetVector.X = controlPoints[3].x - controlPoints[0].x;
	targetVector.Y = controlPoints[3].y - controlPoints[0].y;
	targetVector.Z = controlPoints[3].z - controlPoints[0].z;

	Real targetDistance = targetVector.Length();
	targetVector.Normalize();
	// OpenCNC (rules 4, E153 12-05, package 9B: ARP-8 / R42B-26) the indents as the data holds them (the compiled n x 0.01f: 33 -> 0x3EA8F5C2);
	// GGC_RA3_RAWPCT_INDENT_OLD=1: the percents read back, as before
	const Bool rawIndent = d->m_ra3FirstPercentIndentRaw >= 0.0f && d->m_ra3SecondPercentIndentRaw >= 0.0f &&
		Pathfinder::ra3Rules4Game() && !(GGC_LOGIC_ENV("GGC_RA3_RAWPCT_INDENT_OLD") && GGC_LOGIC_ENV("GGC_RA3_RAWPCT_INDENT_OLD")[0] == '1');
	Vector3 firstPointAlongLine = targetVector * (targetDistance * (rawIndent ? d->m_ra3FirstPercentIndentRaw : d->m_firstPercentIndent) );
	Vector3 secondPointAlongLine = targetVector * (targetDistance * (rawIndent ? d->m_ra3SecondPercentIndentRaw : d->m_secondPercentIndent) );

	controlPoints[1].x = firstPointAlongLine.X + controlPoints[0].x;// add world start to offset along the origin based vector
	controlPoints[1].y = firstPointAlongLine.Y + controlPoints[0].y;
	controlPoints[2].x = secondPointAlongLine.X + controlPoints[0].x;
	controlPoints[2].y = secondPointAlongLine.Y + controlPoints[0].y;

	// Z's are determined using the highest intervening height so they won't hit hills, low end bounded by current Zs
	highestInterveningTerrain = max( highestInterveningTerrain, controlPoints[0].z );
	highestInterveningTerrain = max( highestInterveningTerrain, controlPoints[3].z );
	Real firstHeight = d->m_firstHeight;
	Real secondHeight = d->m_secondHeight;
	// Red Alert 3: this shot's heights between the minimum and the maximum, and its sideways bend
	const ObjectID shot = getObject()->getID();
	if( d->m_firstHeightMax > d->m_firstHeight )
		firstHeight += shotFraction( shot, 1 ) * (d->m_firstHeightMax - d->m_firstHeight);
	if( d->m_secondHeightMax > d->m_secondHeight )
		secondHeight += shotFraction( shot, 2 ) * (d->m_secondHeightMax - d->m_secondHeight);
	// OpenCNC (Red Alert 3, CurveFlattenMinDist): a shot nearer than that has its heights and its bend cut to its share of it
	// (BezierProjectileBehavior 0x760FB0: the distance in three dimensions)
	Real flatten = 1.0f;
	if( d->m_ra3CurveFlattenMinDist > 0.0f && targetDistance < d->m_ra3CurveFlattenMinDist )
		flatten = targetDistance / d->m_ra3CurveFlattenMinDist;
	firstHeight *= flatten;
	secondHeight *= flatten;
	if( d->m_sidewaysDrift != 0.0f )
	{
		const Real across = sqrt( targetVector.X * targetVector.X + targetVector.Y * targetVector.Y );
		if( across > 0.0f )
		{
			Real drift = d->m_sidewaysDrift * (0.5f + 0.5f * shotFraction( shot, 3 )) * flatten;
			const Bool left = d->m_pingPongSidewaysDrift ? ((UnsignedInt)shot & 1u) != 0 : shotFraction( shot, 4 ) < 0.5f;
			if( !left )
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

	// With four control points, we have a curve.  We will decide how many frames we want to take to get to the target,
	// and fill our vector with those curve points.
	BezierSegment flightCurve( controlPoints );
	if (recalcNumSegments)
	{
		Real flightDistance = flightCurve.getApproximateLength();
		m_flightPathSegments = ceil( flightDistance / m_flightPathSpeed );
		// OpenCNC (Red Alert 3, IDA round 9, 9.1.1: 0x6EA4A0) a straight shell (ProjectileUpdate's MoveInStraightLine, no
		// Acceleration) gets there in a whole number of Red Alert 3 frames, floor(distance / MuzzleVelocity) (at least one):
		// its speed is made up to fit (100 at 40 a frame: two frames at 50, not three). GGC_RA3_STRAIGHT_OLD=1: as before
		// (E211 12-08, 9-1) GGC_RA3_STRAIGHT_PROJ_OLD unset (rules 4): a StraightLineProjectile flies the original's line (ra3LineFly) and
		// has no curve, so this approximation of that line is not reached (but by a shot turned by an armor the HEAD's way,
		// GGC_RA3_MAGNET_PULL_OLD=1); GGC_RA3_STRAIGHT_PROJ_OLD=1 or rules 3: the curve with it, as before
		const Bool straightOld = GGC_LOGIC_ENV("GGC_RA3_STRAIGHT_OLD") && GGC_LOGIC_ENV("GGC_RA3_STRAIGHT_OLD")[0] == '1';
		if( d->m_ra3StraightLine && !straightOld && TheGlobalData->m_ra3Only && m_flightPathSpeed > 0.0f )
		{
			const Int per = LOGICFRAMES_PER_SECOND / 15 > 1 ? LOGICFRAMES_PER_SECOND / 15 : 1;
			Int frames = (Int)floorf( flightDistance / (m_flightPathSpeed * per) );
			if( frames < 1 )
				frames = 1;
			m_flightPathSegments = frames * per;
		}
		// OpenCNC (Red Alert 3): at most so many points (42: a long, slow flight goes faster than its speed), at least two
		if( d->m_ra3MaxPathPoints > 0 )
		{
			if( m_flightPathSegments > d->m_ra3MaxPathPoints )
				m_flightPathSegments = d->m_ra3MaxPathPoints;
			if( m_flightPathSegments < 2 )
				m_flightPathSegments = 2;
		}
	}

	// TheSuperHackers @info The way flight paths are used requires at least two curve points.
	// DumbProjectileBehavior::update has been modified to handle cases where the flight path consists of one or zero curve points.
	flightCurve.getSegmentPoints(m_flightPathSegments, &m_flightPath);
	DEBUG_ASSERTCRASH(m_flightPathSegments == m_flightPath.size(), ("m_flightPathSegments mismatch"));

#if defined(RTS_DEBUG)
	if( TheGlobalData->m_debugProjectilePath )
		displayFlightPath();
#endif

	return true;
}

//-------------------------------------------------------------------------------------------------
/// GGC_RA3_EFFECTS=2: why each projectile went off, and where (with WeaponEffect.cpp's victims)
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

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
Bool DumbProjectileBehavior::projectileHandleCollision( Object *other )
{
	const DumbProjectileBehaviorModuleData* d = getDumbProjectileBehaviorModuleData();

	// OpenCNC (rules 4, E178 12-07, SHD-21 / R48-02 mag48: 723A10's interface slot 8 puts the shot's own update to sleep for good, E1) a
	// shot a black hole armor pulls goes off only on the armor's owner or when let go: the ground (our stand-in physics) lets it through;
	// objects as before (TheCollisionManager's, E0). GGC_RA3_MAGNET_PULL_OLD=1: as before
	// (E249 12-13, the third cycle's group 2 no. 20 L9: R50-07 = r50_result_B R50B-8, 6FC92C-6FC973, E2; BaseProjectile.xml's KindOf
	// NO_COLLIDE, every projectile's, E2) the original's collision manager pairs no projectile, drawn or not; ours neither
	// (PartitionData::collidesWith skips NO_COLLIDE): "objects as before" brings none, the original's (the comment only)
	if( other == nullptr && m_ra3Captured && m_ra3Magnetized && RA3MagneticEffectUpdate::ra3PullOn() )
		return true;

	// OpenCNC (rules 4, E169 12-06, bomb47: 7D3BE0) a falling bomb goes off by its own tests only: its victim's geometry is its second
	// (at its next update: the original tests before its step); the ground and everything else let it through (t24 f6344: the Kirov's
	// bomb 11.7 from the power plant's middle fell through its 50-high cylinder to 10 above the ground, 22 frames, E3)
	if( m_ra3BombFalling )
	{
		if( other != nullptr && m_victimID != INVALID_ID && other->getID() == m_victimID )
			m_ra3BombTouched = TRUE;
		return true;
	}

	// OpenCNC (rules 4, E211 12-08, 9-1: R48C-4, E1 negative: MoveInStraightLineState's 7096D0 has no ground or object test, unlike
	// MoveToGround's 7D3BE0; ProjectileUpdate goes off by its machine only, as a falling bomb's, t24 E3) a straight shot flying its line:
	// the ground and everything else let it through. STAND-IN (the coordinator 12-08, E211-MAGCOL: E0) one a black hole armor pulls
	// (m_ra3Captured) collides as before (the HEAD's: the ground let through above, objects set it off)
	// (E249 12-13, the third cycle's group 2 no. 20 L9: R50-07 = R50B-8, E2: a NO_COLLIDE projectile, drawn or not, is paired with
	// nothing) a drawn one hits nothing here either: no object reaches it (PartitionData::collidesWith), the ground let through above:
	// the original's, no longer a STAND-IN (the comment only)
	if( m_ra3LineFlying && !m_ra3Captured )
		return true;

	// OpenCNC (rules 4, Route 1 R1-2 BEZIER_GROUND_IMPACT: 0x7D8670 -> 0x6E0E70 Height_dispatchChain, E1 + E2):
	// Type == 0 (MISSILE, !m_ra3Torpedo) BezierProjectileBehavior never checks terrain or water height mid-curve;
	// Type == 1 (TORPEDO, m_ra3Torpedo) only checks !isUnderwater (detonating if it exits water, passing while underwater).
	const char *bezierGroundOld = GGC_LOGIC_ENV("GGC_RA3_BEZIER_GROUND_IMPACT_OLD");
	const Bool ra3BezierGroundNew = TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() &&
		!(bezierGroundOld != nullptr && bezierGroundOld[0] == '1');
	if (other == nullptr && ra3BezierGroundNew && d->m_ra3FlightPathAdjustRaw >= 0.0f && !m_flightPath.empty())
	{
		if (!d->m_ra3Torpedo)
			return true;
		const Coord3D *p = getObject()->getPosition();
		if (TheTerrainLogic->isUnderwater(p->x, p->y))
			return true;
	}

	// OpenCNC (Red Alert 3, R11.2 (6)): to a torpedo the sea's surface is no ground (Object's height is above the water);
	// under it, it goes on to its target (a submerged submarine: the Riptide ACV's at the Akula). The sea's floor still
	// is. GGC_RA3_TORPEDO_OLD=1: it goes off at the surface, as before
	const Bool torpedoOld = GGC_LOGIC_ENV("GGC_RA3_TORPEDO_OLD") && GGC_LOGIC_ENV("GGC_RA3_TORPEDO_OLD")[0] == '1';
	if (other == nullptr && d->m_ra3Torpedo && !torpedoOld && TheGlobalData->m_ra3Only)
	{
		const Coord3D *p = getObject()->getPosition();
		Real waterZ, groundZ;
		if (TheTerrainLogic->isUnderwater(p->x, p->y, &waterZ, &groundZ) && p->z > groundZ)
			return true;
	}

	if (other != nullptr)
	{
		Object *projectileLauncher = TheGameLogic->findObjectByID( projectileGetLauncherID() );

			// if it's not the specific thing we were targeting, see if we should incidentally collide...
		if (!m_detonationWeaponTmpl->shouldProjectileCollideWith(projectileLauncher, getObject(), other, m_victimID))
		{
			//DEBUG_LOG(("ignoring projectile collision with %s at frame %d",other->getTemplate()->getName().str(),TheGameLogic->getFrame()));
			return true;
		}

		if (d->m_garrisonHitKillCount > 0)
		{
			ContainModuleInterface* contain = other->getContain();
			if( contain && contain->getContainCount() > 0 && contain->isGarrisonable() && !contain->isImmuneToClearBuildingAttacks() )
			{
				Int numKilled = 0;

				// garrisonable buildings subvert the normal process here.
				const ContainedItemsList* items = contain->getContainedItemsList();
				if (items)
				{
					for (ContainedItemsList::const_iterator it = items->begin(); it != items->end() && numKilled < d->m_garrisonHitKillCount; )
					{
						Object* thingToKill = *it++;
						if (!thingToKill->isEffectivelyDead() && thingToKill->isKindOfMulti(d->m_garrisonHitKillKindof, d->m_garrisonHitKillKindofNot))
						{
							//DEBUG_LOG(("Killed a garrisoned unit (%08lx %s) via Flash-Bang!",thingToKill,thingToKill->getTemplate()->getName().str()));
							if (projectileLauncher)
								projectileLauncher->scoreTheKill( thingToKill );
							thingToKill->kill();
							++numKilled;
						}
					}
				}

				if (numKilled > 0)
				{
					// note, fx is played at center of building, not at grenade's location
					FXList::doFXObj(d->m_garrisonHitKillFX, other, nullptr);

					getObject()->getControllingPlayer()->getAcademyStats()->recordClearedGarrisonedBuilding();

					// don't do the normal explosion; just destroy ourselves & return
					TheGameLogic->destroyObject(getObject());

					return true;
				}
			}
		}

	}

	// collided with something... blow'd up!
	logDetonation(getObject(), other ? (other->getID() == m_victimID ? "ran into its target" : "ran into something") : "ran into the ground", other);
	detonate();

	// mark ourself as "no collisions" (since we might still exist in slow death mode)
	getObject()->setStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_NO_COLLISIONS ) );
	return true;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E138 12-01, NBM-2 (b): BezierProjectile's DETONATE_CALLS_KILL = Object kill 79EA50, the kill flag +0x81, E1 + E2;
	claude_docs/dmgpkg1_1201.md) a projectile's detonation that kills it carries the kill flag, so a PropBody projectile (the shells,
	bombs, torpedoes: 7A32D0 takes only that) dies too. GGC_RA3_PROJ_BODY_OLD=1: without it, as before */
static Bool ra3DetonateKillFlag()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_PROJ_BODY_OLD");
	return TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
void DumbProjectileBehavior::detonate()
{
  if ( m_hasDetonated )
    return;

	Object* obj = getObject();
	const char *hitLifeOldEnv = GGC_LOGIC_ENV("GGC_RA3_HIT_PARTICLE_LIFE_OLD");
	const Bool ra3HitLifeNew = TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() &&
		!(hitLifeOldEnv != nullptr && hitLifeOldEnv[0] == '1');
	// RA3 1.12 (0x7C3640 +164 -> 0x006E0E00 <= 20.0f above surface, FXList::doFXObj) & RAU 1.0 (0x007F2AC0 -> 0x007F7F90 +172):
	// BezierProjectileBehavior::handleImpact plays GroundHitFX with the projectile's orientation when detonating near ground/water.
	if (const FXList *groundFX = getDumbProjectileBehaviorModuleData()->m_ra3GroundHitFX)
	{
		Bool nearSurface = TRUE;
		if (ra3HitLifeNew && TheTerrainLogic)
		{
			const Coord3D *p = obj->getPosition();
			Real surfZ = TheTerrainLogic->getGroundHeight(p->x, p->y);
			Real waterZ = 0.0f;
			if (TheTerrainLogic->isUnderwater(p->x, p->y, &waterZ) && waterZ > surfZ)
				surfZ = waterZ;
			nearSurface = (p->z - surfZ) <= 20.0f;
		}
		if (nearSurface)
		{
			const Bool isRauObj = SageAssetManager::gameForEngineName(obj->getTemplate()->getName().str()) == Sage::Game::Uprising;
			if (isRauObj)
			{
				const char *rauCompatOld = GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD");
				if (!(rauCompatOld != nullptr && rauCompatOld[0] == '1'))
					ra3HitLifeNew ? FXList::doFXObj(groundFX, obj) : FXList::doFXPos(groundFX, obj->getPosition());
			}
			else
			{
				const char *bezierGroundOld = GGC_LOGIC_ENV("GGC_RA3_BEZIER_GROUND_IMPACT_OLD");
				if (TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !(bezierGroundOld != nullptr && bezierGroundOld[0] == '1'))
					ra3HitLifeNew ? FXList::doFXObj(groundFX, obj) : FXList::doFXPos(groundFX, obj->getPosition());
			}
		}
	}
	if (m_detonationWeaponTmpl)
	{
		// (OpenCNC, R11.2 (8)) its warheads land by Red Alert 3's rule (RA3ProjectileEnd)
		RA3ProjectileEnd end( m_ra3StoredTargetID, obj->getPosition(), m_ra3Direct );
		end.ra3SetShot( obj->getID(), m_ra3HitShieldFlag );	// OpenCNC (rules 4, E178 12-06, R44C-7: 75B330's +12 / +132)
		TheWeaponStore->handleProjectileDetonation(m_detonationWeaponTmpl, obj, obj->getPosition(), m_extraBonusFlags);

		if ( getDumbProjectileBehaviorModuleData()->m_detonateCallsKill )
		{
			// don't call kill(); do it manually, so we can specify DEATH_DETONATED
			DamageInfo damageInfo;
			damageInfo.in.m_damageType = DAMAGE_UNRESISTABLE;
			damageInfo.in.m_deathType = DEATH_DETONATED;
			damageInfo.in.m_sourceID = INVALID_ID;
			damageInfo.in.m_amount = obj->getBodyModule()->getMaxHealth();
			damageInfo.in.m_kill = ra3DetonateKillFlag();	// OpenCNC (rules 4, E138 12-01, NBM-2 (b))
			obj->attemptDamage( &damageInfo );
		}
		else
		{
			// Retail RA3 1.12 FXListBehavior (0x007B0420): BezierProjectiles with DetonateCallsKill=false
			// (AlliedCommandoSatchelChargeProjectile, SovietBombingRunBombProjectile, JapanMechaKingRocketProjectile,
			// JapanFinalSquadronAircraft) still fire their onDeath client FXList before destruction (0 GameLogic CRC impact).
			if (ra3HitLifeNew)
			{
				DamageInfo fxDmg;
				fxDmg.in.m_damageType = DAMAGE_UNRESISTABLE;
				fxDmg.in.m_deathType = DEATH_DETONATED;
				fxDmg.in.m_sourceID = INVALID_ID;
				for (BehaviorModule **bmi = obj->getBehaviorModules(); bmi && *bmi; ++bmi)
					if (FXListDie *fxd = dynamic_cast<FXListDie *>(*bmi))
						fxd->onDie(&fxDmg);
			}
			TheGameLogic->destroyObject( obj );
		}

	}
	else
	{
		// don't call kill(); do it manually, so we can specify DEATH_DETONATED
		DamageInfo damageInfo;
		damageInfo.in.m_damageType = DAMAGE_UNRESISTABLE;
		damageInfo.in.m_deathType = DEATH_DETONATED;
		damageInfo.in.m_sourceID = INVALID_ID;
		damageInfo.in.m_amount = obj->getBodyModule()->getMaxHealth();
		damageInfo.in.m_kill = ra3DetonateKillFlag();	// OpenCNC (rules 4, E138 12-01, NBM-2 (b))
		obj->attemptDamage( &damageInfo );
	}

	if (obj->getDrawable())
		obj->getDrawable()->setDrawableHidden(true);

  m_hasDetonated = TRUE;

}

//-------------------------------------------------------------------------------------------------
/// OpenCNC (rules 4, E236 12-12, the third cycle's L5 9-1 LINE_BONE_AXIS: R50-01 / R50-17) GGC_RA3_LINE_BONE_AXIS_OLD=1: a straight shot's
/// line toward its target point (E211's STAND-IN), as before
static Bool ra3LineBoneAxisOld()
{
	const char *old = GGC_LOGIC_ENV( "GGC_RA3_LINE_BONE_AXIS_OLD" );
	return old != nullptr && old[0] == '1';
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E178 12-06, CONST-3: MoveInStraightLineState 709680 / 6EA4A0, E1) a StraightLineProjectile's flight as the original's,
	kept beside ours for the shields' sweep: from where it is launched, toward its target point, d / floor(d / MuzzleVelocity) a frame
	(d when that is 0). STAND-IN: the original's direction is its X axis as launched (its launch bone's; toward the point with
	LAUNCH_AT_TARGET_POS); ours toward the point (our launch bones' axes not checked against the original's) */
//-------------------------------------------------------------------------------------------------
void DumbProjectileBehavior::ra3LineLaunch( const Coord3D &aim )
{
	const DumbProjectileBehaviorModuleData* d = getDumbProjectileBehaviorModuleData();
	const Coord3D *p = getObject()->getPosition();
	m_ra3LineOn = TRUE;
	m_ra3LineDone = FALSE;
	m_ra3LineSteps = 0;
	m_ra3LineGoal = aim;
	m_ra3LineNow = *p;
	m_ra3LinePrev = *p;
	const Real gx = aim.x - p->x, gy = aim.y - p->y, gz = aim.z - p->z;
	const Real dist = (Real)sqrt( (double)gz * gz + (double)gy * gy + (double)gx * gx );
	Real speed = dist;
	if( d->m_ra3LineMuzzle > 0.0f )
	{
		const double n = floor( dist / d->m_ra3LineMuzzle );
		if( n != 0.0 )
			speed = dist / (Real)n;
	}
	m_ra3LineSpeed = speed;
	m_ra3LineStep.x = dist > 0.0f ? gx / dist * speed : 0.0f;
	m_ra3LineStep.y = dist > 0.0f ? gy / dist * speed : 0.0f;
	m_ra3LineStep.z = dist > 0.0f ? gz / dist * speed : 0.0f;
	// OpenCNC (rules 4, E236 12-12, the third cycle's L5 9-1 LINE_BONE_AXIS: R50-01 = r50_result_A 1 (R50A-1 / R50A-4), R50-17 = R50D-35;
	// 7BB870 without LAUNCH_AT_TARGET_POS -> 7AF7F0 / 747570: the shot's whole matrix = its launch bone's, E1; 709680 -> 7E30A0: its
	// column 0 (+8 / +0x18 / +0x28) normalised, times d / floor(d / MuzzleVelocity), E2; 7FDD60's strict < 0, E2) the line its flight
	// (STRAIGHT_PROJ, ra3LineFlightOn) and no RA3LineLaunchAtTargetPos (the data: only the Japanese torpedo spread): its X axis as
	// launched, the matrix Weapon::positionProjectileForLaunch gave it (calcProjectileLaunchPosition's bone: the same bone and turn as
	// 747570's, R50D-35); its test past the point (ra3LineUpdate's ahead) along it, so a shot off a level barrel at a point below it is
	// past it after its last step (the Hammer's 79 off: ahead -0.56, off at L+2: fire_round_turret 38). The speed and the target point as
	// before (7ABC50 puts it on its point / victim). STAND-IN: our bones' axes against the original's (recording SL). A zero axis: as
	// before. GGC_RA3_LINE_BONE_AXIS_OLD=1, the shields' sweep line only (GGC_RA3_STRAIGHT_PROJ_OLD=1) or rules 2 / 3: as before
	if( !d->m_ra3LineAtTarget && ra3LineFlightOn() && !ra3LineBoneAxisOld() )
	{
		// TODO(S7 - AUDIT MARK ONLY, DO NOT MODIFY): Previous fd37d6b13 hack snaps underwater StraightLineProjectile Z to waterZ
		// when (waterZ - p->z) > 12 && aim.z >= waterZ - 2.0f. In retail RA3 1.12, SovietAntiNavyShipTech2SuperTorpedoProjectile
		// stays submerged at its torpedo-tube launch depth and collides with both submarines and surface ships via KindOf="-NO_COLLIDE",
		// FireWeaponCollide (ALLIES ENEMIES NEUTRAL STRUCTURES WALLS), and a tall vertical BOX (20x20x100, Offset z=-50), fired as a
		// parallel pair (AttackOffset x=5000, y=+-150, ClipSize=2) and stopping on terrain/shoreline collision.
		const char *akulaOld = GGC_LOGIC_ENV( "GGC_RA3_AKULA_SUPERTORPEDO_OLD" );
		Real waterZ = 0.0f;
		if( !( akulaOld != nullptr && akulaOld[0] == '1' ) && TheTerrainLogic != nullptr &&
		    TheTerrainLogic->isUnderwater( p->x, p->y, &waterZ ) &&
		    ( waterZ - p->z ) > 12.0f && aim.z >= waterZ - 2.0f )
		{
			m_ra3LineNow.z = waterZ;
			m_ra3LinePrev.z = waterZ;
			getObject()->setPosition( &m_ra3LineNow );
		}
		const Vector3 axis = getObject()->getTransformMatrix()->Get_X_Vector();
		const Real len2 = ( axis.Z * axis.Z + axis.Y * axis.Y ) + axis.X * axis.X;
		if( len2 > 0.0f )
		{
			const Real inv = 1.0f / (Real)sqrt( (double)len2 );
			m_ra3LineStep.x = axis.X * inv * speed;
			m_ra3LineStep.y = axis.Y * inv * speed;
			m_ra3LineStep.z = axis.Z * inv * speed;
		}
	}
}

//-------------------------------------------------------------------------------------------------
/** (CONST-3: 7096D0, E1) a frame of it (not in its launch's frame: 7BB870 wakes it the next): within MinTargetDistance of its target
	point -> done (the original goes off there; ours flies its own way on: the sweep has no more steps); Acceleration to TerminalVelocity
	(from either side), the step scaled; a step */
//-------------------------------------------------------------------------------------------------
void DumbProjectileBehavior::ra3LineAdvance()
{
	if( !m_ra3LineOn || m_ra3LineDone || TheGameLogic->getFrame() <= m_ra3BirthFrame )
		return;
	const DumbProjectileBehaviorModuleData* d = getDumbProjectileBehaviorModuleData();
	const Real gz = m_ra3LineGoal.z - m_ra3LineNow.z, gy = m_ra3LineGoal.y - m_ra3LineNow.y, gx = m_ra3LineGoal.x - m_ra3LineNow.x;
	if( d->m_ra3LineMinTarget * d->m_ra3LineMinTarget >= ( gz * gz + gy * gy ) + gx * gx )
	{
		m_ra3LinePrev = m_ra3LineNow;
		m_ra3LineDone = TRUE;
		return;
	}
	if( d->m_ra3LineAccel != 0.0f && m_ra3LineSpeed != 0.0f )
	{
		const Real old = m_ra3LineSpeed, sum = old + d->m_ra3LineAccel, top = d->m_ra3LineTerminal;
		const Bool slowing = top < d->m_ra3LineMuzzle;
		m_ra3LineSpeed = ( slowing ? top <= sum : sum <= top ) ? sum : top;
		const Real k = m_ra3LineSpeed / old;
		m_ra3LineStep.x *= k;
		m_ra3LineStep.y *= k;
		m_ra3LineStep.z *= k;
	}
	m_ra3LinePrev = m_ra3LineNow;
	m_ra3LineNow.x += m_ra3LineStep.x;
	m_ra3LineNow.y += m_ra3LineStep.y;
	m_ra3LineNow.z += m_ra3LineStep.z;
	++m_ra3LineSteps;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E211 12-08, the 12-07 order's 9-1 STRAIGHT_PROJ; claude_docs/r48_result_C.md 2, R48C-4 (MCB1-12 / CONST-3): 6EA810's
	machine, MoveInStraightLineState C272D8 (enter 709680, update 7096D0), its transition 7FDD60, DetonateState C1DFA0 -> 6EA390 -> 7ABC50,
	E1 + E2) GGC_RA3_STRAIGHT_PROJ_OLD unset, a Red Alert 3 game of rules 4: a StraightLineProjectile flies the original's line
	(ra3LineLaunch / ra3LineAdvance, E178's, till now beside our curve for the shields' sweep only) as its own flight; =1: the curve, as
	before. Not GGC_RA3_STRAIGHT_OLD (round 9's "whole frames" inside our curve, calcFlightPath): under this one it is not reached */
//-------------------------------------------------------------------------------------------------
static Bool ra3StraightProjOn()
{
	if( !TheGlobalData->m_ra3Only || !Pathfinder::ra3Rules4Game() )
		return FALSE;
	const char *old = GGC_LOGIC_ENV( "GGC_RA3_STRAIGHT_PROJ_OLD" );
	return !( old != nullptr && old[0] == '1' );
}

/// (E211) GGC_RA3_LINE_LOG=1: a straight shot's launch, steps, test passed and going off ([ra3line]; diag/e211/tools/chkline.py)
static Bool ra3LineLog()
{
	static const Bool on = getenv( "GGC_RA3_LINE_LOG" ) != nullptr && getenv( "GGC_RA3_LINE_LOG" )[0] == '1';
	return on;
}

//-------------------------------------------------------------------------------------------------
/** (E211) a StraightLineProjectile (StateMachine 1) with MuzzleVelocity, under ra3StraightProjOn */
//-------------------------------------------------------------------------------------------------
Bool DumbProjectileBehavior::ra3LineFlightOn() const
{
	const DumbProjectileBehaviorModuleData* d = getDumbProjectileBehaviorModuleData();
	return d->m_ra3UpdateSM == 1 && d->m_ra3LineMuzzle > 0.0f && ra3StraightProjOn();
}

//-------------------------------------------------------------------------------------------------
/** (E211, 9-1: 7BB870 -> 709680, E1) its start, after ra3LineLaunch (its line from where the launch put it, d / floor(d / MuzzleVelocity)
	a frame toward its target point, fixed now: 603A70's point, never renewed): no curve (its flight's end is the target point:
	projectileGetImpactPosition, getRA3Destination); stepped from the next frame on (7BB870 wakes it at now + 1). Its nose along its line
	(the original's direction is its X axis; STAND-IN: ours toward the target point, see ra3LineLaunch) */
/// (E236, 9-1 LINE_BONE_AXIS) with GGC_RA3_LINE_BONE_AXIS_OLD unset its line is its launch bone's X axis (ra3LineLaunch): its nose rebuilt
/// below along that axis, the bone's roll not kept (STAND-IN: the roll is only seen)
//-------------------------------------------------------------------------------------------------
void DumbProjectileBehavior::ra3LineFly( const Coord3D &aim )
{
	const DumbProjectileBehaviorModuleData* d = getDumbProjectileBehaviorModuleData();
	Object *obj = getObject();
	m_ra3LineFlying = TRUE;
	m_ra3BirthFrame = TheGameLogic->getFrame();
	m_flightPath.clear();
	m_flightPathSegments = 0;
	m_currentFlightPathStep = 0;
	m_flightPathStart = m_ra3LineNow;
	m_flightPathEnd = aim;
	m_ra3Speed = 0.0f;
	m_ra3Gone = 0.0f;
	m_ra3Travelled = 0.0f;
	m_ra3AtSpeed = TRUE;
	if( m_ra3LineStep.x * m_ra3LineStep.x + m_ra3LineStep.y * m_ra3LineStep.y + m_ra3LineStep.z * m_ra3LineStep.z > 0.0f )
	{
		Vector3 dir( m_ra3LineStep.x, m_ra3LineStep.y, m_ra3LineStep.z );
		dir.Normalize();
		Matrix3D mtx;
		mtx.buildTransformMatrix( Vector3( m_ra3LineNow.x, m_ra3LineNow.y, m_ra3LineNow.z ), dir );
		obj->setTransformMatrix( &mtx );
	}
	obj->setLayer( TheTerrainLogic->getHighestLayerForDestination( &m_ra3LineNow ) );
	if( PhysicsBehavior *physics = obj->getPhysics() )
	{
		physics->scrubVelocity2D( 0.0f );
		physics->scrubVelocityZ( 0.0f );
	}
	if( logDetonations() )
		fprintf( stderr, "[ra3projectile] frame %u %s %u flies straight from %.1f %.1f %.1f to %.1f %.1f %.1f, %.2f a frame\n",
			TheGameLogic->getFrame(), obj->getTemplate()->getName().str(), (unsigned)obj->getID(), m_ra3LineNow.x, m_ra3LineNow.y,
			m_ra3LineNow.z, aim.x, aim.y, aim.z, m_ra3LineSpeed );
	if( ra3LineLog() )
		fprintf( stderr, "[ra3line] frame %u %s %u launch at %.4f %.4f %.4f goal %.4f %.4f %.4f step %.6f %.6f %.6f speed %.6f muzzle %.4f accel %.4f terminal %.4f min %.4f victim %u\n",
			TheGameLogic->getFrame(), obj->getTemplate()->getName().str(), (unsigned)obj->getID(), m_ra3LineNow.x, m_ra3LineNow.y,
			m_ra3LineNow.z, aim.x, aim.y, aim.z, m_ra3LineStep.x, m_ra3LineStep.y, m_ra3LineStep.z, m_ra3LineSpeed, d->m_ra3LineMuzzle,
			d->m_ra3LineAccel, d->m_ra3LineTerminal, d->m_ra3LineMinTarget, (unsigned)m_victimID );
}

//-------------------------------------------------------------------------------------------------
/** (E211, 9-1: R48C-4 / R48C-28, E1 + E2) a frame of its line: none in its launch's frame. Its test passed at its last update
	(DetonateState entered then, 8805C0: nothing that frame) -> its interface's 7ABC50 now (6EA390: ra3GoOff7ABC50, its target point,
	its victim's place when apart). Else 7096D0 (ra3LineAdvance: within MinTargetDistance of its target point -> passed, no step;
	Acceleration; a step), put where the step ends; then the transition 7FDD60: its direction . (target point - where it is) < 0 (past the
	plane of its point) -> passed. THE ORIGINAL'S BUG KEPT (B48C-2 / R48C-28, E1): past its point it goes off only at its next update,
	up to a step beyond (put back on its point by 7ABC50); a last step that ends on its point (d / n: not past it) waits one frame more
	(MinTargetDistance's test at the next update, then DetonateState's). No test of the ground or of objects (projectileHandleCollision
	lets them through); not after its victim */
//-------------------------------------------------------------------------------------------------
UpdateSleepTime DumbProjectileBehavior::ra3LineUpdate()
{
	Object *obj = getObject();
	const UnsignedInt now = TheGameLogic->getFrame();
	if( m_hasDetonated || now <= m_ra3BirthFrame )
		return UPDATE_SLEEP_NONE;
	if( m_ra3LineDone )
	{
		ra3GoOff7ABC50( *obj->getPosition(), "DetonateState: its flight done", nullptr );
		if( ra3LineLog() )
		{
			const Object *victim = TheGameLogic->findObjectByID( m_victimID );
			fprintf( stderr, "[ra3line] frame %u %s %u off at %.4f %.4f %.4f goal %.4f %.4f %.4f victim %u at %.4f %.4f %.4f\n", now,
				obj->getTemplate()->getName().str(), (unsigned)obj->getID(), obj->getPosition()->x, obj->getPosition()->y,
				obj->getPosition()->z, m_ra3LineGoal.x, m_ra3LineGoal.y, m_ra3LineGoal.z, (unsigned)m_victimID,
				victim ? victim->getPosition()->x : 0.0f, victim ? victim->getPosition()->y : 0.0f, victim ? victim->getPosition()->z : 0.0f );
		}
		return UPDATE_SLEEP_NONE;
	}
	ra3LineAdvance();
	const char *due = nullptr;
	if( m_ra3LineDone )
		due = "within its MinTargetDistance";
	else
	{
		obj->setPosition( &m_ra3LineNow );
		obj->setLayer( TheTerrainLogic->getHighestLayerForDestination( &m_ra3LineNow ) );
		if( PhysicsBehavior *physics = obj->getPhysics() )
		{
			physics->scrubVelocity2D( 0.0f );
			physics->scrubVelocityZ( 0.0f );
		}
		const Real ahead = ( ( m_ra3LineGoal.x - m_ra3LineNow.x ) * m_ra3LineStep.x + ( m_ra3LineGoal.y - m_ra3LineNow.y ) * m_ra3LineStep.y ) +
			( m_ra3LineGoal.z - m_ra3LineNow.z ) * m_ra3LineStep.z;
		if( ra3LineLog() )
			fprintf( stderr, "[ra3line] frame %u %s %u step %u at %.4f %.4f %.4f speed %.6f ahead %.6f\n", now, obj->getTemplate()->getName().str(),
				(unsigned)obj->getID(), m_ra3LineSteps, m_ra3LineNow.x, m_ra3LineNow.y, m_ra3LineNow.z, m_ra3LineSpeed, ahead );
		if( ahead < 0.0f )
		{
			m_ra3LineDone = TRUE;
			due = "past its target point";
		}
	}
	if( due != nullptr )
	{
		if( logDetonations() )
			fprintf( stderr, "[ra3projectile] frame %u %s %u %s: due at its next update\n", now, obj->getTemplate()->getName().str(),
				(unsigned)obj->getID(), due );
		if( ra3LineLog() )
			fprintf( stderr, "[ra3line] frame %u %s %u due (%s) at %.4f %.4f %.4f\n", now, obj->getTemplate()->getName().str(),
				(unsigned)obj->getID(), due, m_ra3LineNow.x, m_ra3LineNow.y, m_ra3LineNow.z );
	}
	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
/** (BOMB-9: 772C40's step, E1 + E2) a BezierProjectile's (6E1290): its path's points [i - 1, i], i its step (at most the last; i - 1 at
	least 0); a StraightLineProjectile's: its last step on the original's flight (CONST-3; once pulled: as the next); another
	ProjectileUpdate's (6DAB30, a falling bomb's too): from its pose saved the frame before (+0x21C) to where it is. None once gone off
	or without a path */
//-------------------------------------------------------------------------------------------------
Bool DumbProjectileBehavior::ra3SweepSegment( Coord3D &from, Coord3D &to ) const
{
	if( m_hasDetonated )
		return FALSE;
	const DumbProjectileBehaviorModuleData* d = getDumbProjectileBehaviorModuleData();
	if( d->m_ra3UpdateSM < 0 )
	{
		const Int n = (Int)m_flightPath.size();
		if( n == 0 )
			return FALSE;
		Int i = m_currentFlightPathStep;
		if( i >= n )
			i = n - 1;
		const Int j = i <= 0 ? 0 : i - 1;
		from = m_flightPath[j];
		to = m_flightPath[i];
		return TRUE;
	}
	if( d->m_ra3UpdateSM == 1 && m_ra3LineOn && !m_ra3Captured )
	{
		from = m_ra3LinePrev;
		to = m_ra3LineNow;
		return TRUE;
	}
	from = getObject()->ra3PoseLast();
	to = *getObject()->getPosition();
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** (E178) where it is; a falling bomb's own position too */
//-------------------------------------------------------------------------------------------------
void DumbProjectileBehavior::ra3MoveTo( const Coord3D &at )
{
	if( m_ra3BombFalling )
		m_ra3BombPos = at;
	getObject()->setPosition( &at );
}

//-------------------------------------------------------------------------------------------------
/** (7ABC50, E1: r47_result_C part 2 (d)) its interface's going off: a StraightLineProjectile not MAGNETIZED first put on its target point,
	then on its victim when there (the original's 7192F0 / Angle_dispatchChain exception E0: STAND-IN none); then off where it is (a
	falling bomb by its own way) */
//-------------------------------------------------------------------------------------------------
void DumbProjectileBehavior::ra3GoOff7ABC50( const Coord3D &at, const char *why, const Object *by )
{
	if( m_hasDetonated )
		return;
	const DumbProjectileBehaviorModuleData* d = getDumbProjectileBehaviorModuleData();
	Object *obj = getObject();
	m_ra3Captured = TRUE;	// (its own update this frame, if still to come, does nothing)
	Coord3D where = at;
	if( d->m_ra3UpdateSM == 1 && !m_ra3Magnetized )
	{
		where = m_ra3LineOn ? m_ra3LineGoal : m_flightPathEnd;
		const Object *victim = TheGameLogic->findObjectByID( m_victimID );
		const char *riftColOld = GGC_LOGIC_ENV("GGC_RA3_CHRONO_RIFT_PHASE_COLLIDE_OLD");
		if (victim != nullptr && TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() &&
		    !(riftColOld != nullptr && riftColOld[0] == '1') && RA3WeaponStatuses::isOn(victim, "NOT_IN_WORLD"))
			victim = nullptr;
		if( victim != nullptr )
		{
			// OpenCNC (rules 4, E211 12-08, 9-1: R48C-5, 7ABC50 E1 mx27) put on its target point first, on its victim only when their
			// geometries do not meet there (6FBE70; STAND-IN: as they are now, the original's look-ahead frames E0); GGC_RA3_STRAIGHT_PROJ_OLD=1:
			// on its victim always, as before. A bridge's part as its victim is its direct victim (7192F0) as before: RA3ProjectileEnd's
			// stored target with m_ra3Direct (a victim given = not scattered), RA3BridgeBuilderBehavior::splashSpares
			Bool apart = TRUE;
			if( ra3StraightProjOn() )
			{
				obj->setPosition( &where );
				apart = !ThePartitionManager->geomCollidesWithGeom( obj->getPosition(), obj->getGeometryInfo(), obj->getOrientation(),
					victim->getPosition(), victim->getGeometryInfo(), victim->getOrientation() );
			}
			if( apart )
				where = *victim->getPosition();
		}
	}
	if( m_ra3BombFalling )
	{
		m_ra3BombPos = where;
		ra3BombGoOff( why );
	}
	else
	{
		obj->setPosition( &where );
		logDetonation( obj, why, by );
		detonate();
	}
	obj->setStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_NO_COLLISIONS ) );
}

//-------------------------------------------------------------------------------------------------
/** (BOMB-9: 772C40, E1 + E2) a shield caught it: put where it met the sphere, HIT_SHIELD_SPHERE (175: its damage taken by the shields
	whatever the source, 75B330 / 73EAE0), its interface's 7ABC50 */
//-------------------------------------------------------------------------------------------------
void DumbProjectileBehavior::ra3ShieldGoOff( const Coord3D &at, ObjectID shieldOwner )
{
	if( m_hasDetonated )
		return;
	ra3MoveTo( at );
	m_ra3HitShieldFlag = TRUE;
	ra3GoOff7ABC50( at, "ran into a shield's sphere", TheGameLogic->findObjectByID( shieldOwner ) );
}

//-------------------------------------------------------------------------------------------------
/** (NBM-11: 723A10 / 719F50 / 6FD340, E1 + E2) a black hole armor pulls it: not before 2 frames after its birth (+1224; ours its launch);
	its own update stops (interface slot 8); its speed v from its pose history (6FD340); ratio = its distance to the armor's owner /
	its launcher's (at its launch) to it, at most 0.9 (0.9 when that is under 0.0001); pull = (0.9 - ratio) x 10 + |v| within
	Minimum..MaximumPullVelocity; the pull short of the owner: moved by it along the slerp from toward the owner to v's way by ratio
	(cos 5 degrees and more: a normalized lerp); else put on the owner and off (interface slot 3: 6DAB90 / 7C3640). Not stepped by its
	own fall then (a falling bomb's tests not run: its machine asleep, E1) */
// (E249 12-13, the third cycle's group 2 no. 20 L9: t50a b-3 = r50_t50a_result_B R50TB-6, E3 + E2 723A18-723A2D: six Kirov bombs born
// at b, swept at b + 1 and not pulled (birth + 2 > now), each fell its own step, pulled at b + 2) birth + 2 the original's (ours: the
// launch, its birth): E1 -> E3 (the comment only). The frame's order (the black hole before the shell's own update): ours not checked
//-------------------------------------------------------------------------------------------------
Int DumbProjectileBehavior::ra3MagnetPull( const Object *armor, Real minPull, Real maxPull )
{
	Object *obj = getObject();
	const UnsignedInt now = TheGameLogic->getFrame();
	if( m_hasDetonated || armor == nullptr || m_ra3BirthFrame + 2 > now )
		return 0;
	const Coord3D *a = armor->getPosition();
	const double lx = m_ra3LaunchFrom.x - a->x, ly = m_ra3LaunchFrom.y - a->y, lz = m_ra3LaunchFrom.z - a->z;
	const Real ref = (Real)sqrt( lx * lx + ly * ly + lz * lz );
	m_ra3Captured = TRUE;
	Coord3D v;
	obj->ra3PoseVelocity( v, m_ra3StepFrame == now );
	const Real vv = ( v.y * v.y + v.z * v.z ) + v.x * v.x;
	const Real speed = (Real)sqrt( (double)vv );
	Coord3D dv;
	Real spd = 0.0f;
	if( speed <= 0.0001f )
	{
		dv.x = 1.0f; dv.y = 0.0f; dv.z = 0.0f;
	}
	else
	{
		const Real inv = vv == 0.0f ? 0.0f : (Real)( 1.0 / sqrt( (double)vv ) );
		dv.x = inv * v.x; dv.y = v.y * inv; dv.z = v.z * inv;
		spd = speed;
	}
	const Coord3D p = *obj->getPosition();
	const Real tx = a->x - p.x, ty = a->y - p.y, tz = a->z - p.z;
	const Real tt = ( tz * tz + ty * ty ) + tx * tx;
	const Real dist = (Real)sqrt( (double)tt );
	Coord3D dd;
	Real reach = 0.0f;
	if( dist <= 0.0001f )
	{
		dd.x = 1.0f; dd.y = 0.0f; dd.z = 0.0f;
	}
	else
	{
		const Real inv = tt != 0.0f ? (Real)( 1.0 / sqrt( (double)tt ) ) : 0.0f;
		dd.x = inv * tx; dd.y = ty * inv; dd.z = tz * inv;
		reach = dist;
	}
	Real ratio;
	if( ref < 0.0001f || ( ratio = reach / ref ) >= 0.9f )
		ratio = 0.9f;
	Real pull = ( 0.9f - ratio ) * 10.0f + spd;
	if( minPull <= pull )
	{
		if( pull > maxPull )
			pull = maxPull;
	}
	else
		pull = minPull;
	if( pull <= reach )
	{
		// 719F50: from dd toward dv by ratio
		Coord3D w;
		const Real dot = ( dv.x * dd.x + dv.y * dd.y ) + dv.z * dd.z;
		if( dot <= 0.99619469809174555 )
		{
			const double th = DETMATH_acos( (double)dot );
			const double s = 1.0 / DETMATH_sin( th );
			const Real ka = (Real)( DETMATH_sin( ( 1.0 - ratio ) * th ) * s ), kb = (Real)( s * DETMATH_sin( th * ratio ) );
			w.x = dv.x * kb + dd.x * ka;
			w.z = dv.z * kb + dd.z * ka;
			w.y = dv.y * kb + dd.y * ka;
		}
		else
		{
			const Real wy = dd.y + ( dv.y - dd.y ) * ratio, wx = dd.x + ( dv.x - dd.x ) * ratio, wz = dd.z + ( dv.z - dd.z ) * ratio;
			const Real ww = ( wz * wz + wy * wy ) + wx * wx;
			const Real k = ww != 0.0f ? (Real)( 1.0 / sqrt( (double)ww ) ) : 0.0f;
			w.x = wx * k; w.z = wz * k; w.y = wy * k;
		}
		Coord3D np;
		np.y = p.y + w.y * pull;
		np.x = p.x + w.x * pull;
		np.z = p.z + w.z * pull;
		ra3MoveTo( np );
		if( logDetonations() )
			fprintf( stderr, "[ra3projectile] frame %u %s %u pulled toward %s %u to %.1f %.1f %.1f (pull %.2f, ratio %.3f, its speed %.2f, %.1f off it)\n",
				now, obj->getTemplate()->getName().str(), (unsigned)obj->getID(), armor->getTemplate()->getName().str(), (unsigned)armor->getID(),
				np.x, np.y, np.z, pull, ratio, spd, reach - pull );
		return 1;
	}
	ra3MoveTo( *a );
	m_victimID = armor->getID();	// STAND-IN: the interface's slot 3 with the owner (7C3640's 6E0C70 for a BezierProjectile)
	ra3GoOff7ABC50( *a, "pulled onto a black hole armor", armor );
	return 2;
}

//-------------------------------------------------------------------------------------------------
/** (7AB430, E1) let go by a black hole armor (MAGNETIZED off first): its interface's 7ABC50, where it is */
//-------------------------------------------------------------------------------------------------
void DumbProjectileBehavior::ra3MagnetRelease()
{
	m_ra3Magnetized = FALSE;
	if( m_hasDetonated )
		return;
	ra3GoOff7ABC50( *getObject()->getPosition(), "let go by a black hole armor", nullptr );
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E169 12-06, bomb47 / PT6-B2: claude_docs/pkg_bomb_1206.md; r47_result_C part 2, section 2: 7BB870 / 6EA550 / 7D3BE0 / 6EA600 /
	7B56C0 / 7ABC50, E1 + E2; t24 f6297-6366, E3) a BombProjectile with MoveToGround (the Century bomber's and the Kirov's bombs) falls
	straight down from where it was launched, not after its target. GGC_RA3_BOMB_FALL_OLD=1: the homing curve, as before */
//-------------------------------------------------------------------------------------------------
Bool DumbProjectileBehavior::ra3BombFallOn() const
{
	if( !getDumbProjectileBehaviorModuleData()->m_ra3BombFall || !TheGlobalData->m_ra3Only || !Pathfinder::ra3Rules4Game() )
		return FALSE;
	const char *old = GGC_LOGIC_ENV( "GGC_RA3_BOMB_FALL_OLD" );
	return !( old != nullptr && old[0] == '1' );
}

//-------------------------------------------------------------------------------------------------
/** (bomb47 (a)) its start: at the launch bone (positionProjectileForLaunch); with LAUNCH_AT_TARGET_POS its nose to the point fired at,
	not moved (747570); MoveToGround's entry (6EA550): its speed InitialSpeed, its target point the ground under it (85FE30: the point
	fired at is not kept); no sideways speed (7244C0 makes it 0, 7BB870 does not set it, E2: the launcher's speed not taken); stepped
	from the next frame on (the launch only enters the state) */
//-------------------------------------------------------------------------------------------------
void DumbProjectileBehavior::ra3BombLaunch( const Coord3D &aim )
{
	const DumbProjectileBehaviorModuleData* d = getDumbProjectileBehaviorModuleData();
	Object *obj = getObject();
	m_ra3BombFalling = TRUE;
	m_ra3BombTouched = FALSE;
	m_ra3BombDue = 0;
	m_ra3BombLaunchFrame = TheGameLogic->getFrame();
	m_ra3BombSpeed = d->m_ra3BombInitialSpeed;
	m_ra3BombTurned = 0.0f;
	m_ra3BombPos = *obj->getPosition();
	m_ra3BombTarget = m_ra3BombPos;
	m_ra3BombTarget.z = TheTerrainLogic->getGroundHeight( m_ra3BombPos.x, m_ra3BombPos.y );
	if( d->m_ra3LaunchAtTargetPos )
	{
		Vector3 dir( aim.x - m_ra3BombPos.x, aim.y - m_ra3BombPos.y, aim.z - m_ra3BombPos.z );
		if( dir.Length2() > 0.0001f )
		{
			dir.Normalize();
			Matrix3D mtx;
			mtx.buildTransformMatrix( Vector3( m_ra3BombPos.x, m_ra3BombPos.y, m_ra3BombPos.z ), dir );
			obj->setTransformMatrix( &mtx );
		}
	}
	obj->setLayer( TheTerrainLogic->getHighestLayerForDestination( &m_ra3BombPos ) );
	// no curve: where it lands is its flight's end (projectileGetImpactPosition, getRA3Destination)
	m_flightPath.clear();
	m_flightPathSegments = 0;
	m_currentFlightPathStep = 0;
	m_flightPathStart = m_ra3BombPos;
	m_flightPathEnd = m_ra3BombTarget;
	if( PhysicsBehavior *physics = obj->getPhysics() )
	{
		physics->scrubVelocity2D( 0.0f );
		physics->scrubVelocityZ( 0.0f );
	}
	if( logDetonations() )
		fprintf( stderr, "[ra3projectile] frame %u %s %u falls from %.1f %.1f %.1f (height %.1f), its target point %.1f %.1f %.1f\n",
			TheGameLogic->getFrame(), obj->getTemplate()->getName().str(), (unsigned)obj->getID(), m_ra3BombPos.x, m_ra3BombPos.y,
			m_ra3BombPos.z, ra3BombHeight(), m_ra3BombTarget.x, m_ra3BombTarget.y, m_ra3BombTarget.z );
	// (bomb47 item 2, the coordinator 12-06: t47q-b's drop 0.443 ahead of, 10.17 under the Kirov after its move in the frame, E3)
	// where its launcher is as it is launched (reads only)
	if( logDetonations() )
	{
		const Object *by = TheGameLogic->findObjectByID( m_launcherID );
		if( by != nullptr )
		{
			const Coord3D *at = by->getPosition();
			const Real cs = DETMATH_cosf( by->getOrientation() ), sn = DETMATH_sinf( by->getOrientation() );
			const Real ex = m_ra3BombPos.x - at->x, ey = m_ra3BombPos.y - at->y;
			fprintf( stderr, "[ra3projectile] frame %u %s %u dropped by %s %u at %.2f %.2f %.2f facing %.4f: %.3f ahead of it, %.3f aside, %.3f under it\n",
				TheGameLogic->getFrame(), obj->getTemplate()->getName().str(), (unsigned)obj->getID(), by->getTemplate()->getName().str(),
				(unsigned)by->getID(), at->x, at->y, at->z, by->getOrientation(), ex * cs + ey * sn, ey * cs - ex * sn, at->z - m_ra3BombPos.z );
		}
	}
}

//-------------------------------------------------------------------------------------------------
/** (bomb47 (b), 709610 -> 7E2A90, E1: r23 / r26) its height above the sea's surface where there is water, else the ground; on a
	bridge's layer above its deck */
//-------------------------------------------------------------------------------------------------
Real DumbProjectileBehavior::ra3BombHeight() const
{
	const PathfindLayerEnum layer = getObject()->getLayer();
	Real floorZ = TheTerrainLogic->getLayerHeight( m_ra3BombPos.x, m_ra3BombPos.y, layer );
	Real waterZ;
	if( layer == LAYER_GROUND && TheTerrainLogic->isUnderwater( m_ra3BombPos.x, m_ra3BombPos.y, &waterZ ) && waterZ > floorZ )
		floorZ = waterZ;
	return m_ra3BombPos.z - floorZ;
}

//-------------------------------------------------------------------------------------------------
/** (bomb47 (d), 7ABC50) a BombProjectile goes off where it is (only a StraightLineProjectile is put on its target); its victim, if
	any, as before (detonate) */
//-------------------------------------------------------------------------------------------------
void DumbProjectileBehavior::ra3BombGoOff( const char *why )
{
	Object *obj = getObject();
	obj->setPosition( &m_ra3BombPos );
	logDetonation( obj, why, nullptr );
	detonate();
}

//-------------------------------------------------------------------------------------------------
/** (BOMB-13) what its passed test was, for the log */
//-------------------------------------------------------------------------------------------------
static const char *ra3BombDueWhy( Int why )
{
	switch( why )
	{
		case 1: return "fell to its MinDetonationHeight";
		case 2: return "ran into its target";
		default: return "at its target point";
	}
}

//-------------------------------------------------------------------------------------------------
/** (BOMB-13: r47 trace t47q-b, E3; 7D3BE0 -> DetonateState, 6EA390 -> 7ABC50, E1) a test passed: the original enters DetonateState
	and goes off at its next update, where it is; till then no step and no turn (its last step is behind it: the shields' sweep
	sees none, m_ra3BombPrev = m_ra3BombPos) */
//-------------------------------------------------------------------------------------------------
void DumbProjectileBehavior::ra3BombDueNow( Int why )
{
	m_ra3BombDue = why;
	m_ra3BombPrev = m_ra3BombPos;
	if( logDetonations() )
		fprintf( stderr, "[ra3projectile] frame %u %s %u %s: due at its next update\n", TheGameLogic->getFrame(),
			getObject()->getTemplate()->getName().str(), (unsigned)getObject()->getID(), ra3BombDueWhy( why ) );
}

//-------------------------------------------------------------------------------------------------
/** (bomb47 (b)) a frame of its fall: 7D3BE0's tests before the step (each to "go off": 7ABC50), then 6EA600's step and 7B56C0's turn */
//-------------------------------------------------------------------------------------------------
UpdateSleepTime DumbProjectileBehavior::ra3BombUpdate()
{
	const DumbProjectileBehaviorModuleData* d = getDumbProjectileBehaviorModuleData();
	Object *obj = getObject();
	if( m_hasDetonated || TheGameLogic->getFrame() <= m_ra3BombLaunchFrame )
		return UPDATE_SLEEP_NONE;
	// 0 (772EB0 / 772C40, E1 + E2: TheShieldSphereManager in the frame's collision part, before the projectiles' updates; every
	// projectile a weapon launched is in its list, 776A20 / 73E950): its last step through an active shield's sphere from outside, not
	// let through: it goes off where it went in (the original: put there, HIT_SHIELD_SPHERE, its interface's 7ABC50).
	// RA3ShieldSphereUpdate::ra3SweepHit, STAND-IN in its details
	Coord3D atShield;
	if( m_ra3BombStepped && RA3ShieldSphereUpdate::ra3SweepHit( obj, m_ra3BombPrev, m_ra3BombPos, atShield ) )
	{
		m_ra3BombPos = atShield;
		ra3BombGoOff( "ran into a shield's sphere" );
		return UPDATE_SLEEP_NONE;
	}
	// (BOMB-13: r47 trace t47q-b, E3: t24's plants died, their debris came, 22 frames after the drop; 6EA390 -> 7ABC50, E1) a test
	// passed at its last update (ra3BombDueNow): DetonateState's update sets it off now, where it is
	if( m_ra3BombDue != 0 )
	{
		ra3BombGoOff( ra3BombDueWhy( m_ra3BombDue ) );
		return UPDATE_SLEEP_NONE;
	}
	// 1 (709610): at MinDetonationHeight above the sea, the ground or a bridge's deck
	if( ra3BombHeight() <= d->m_ra3MinDetonationHeight )
	{
		ra3BombDueNow( 1 );
		return UPDATE_SLEEP_NONE;
	}
	// 2 (6FBE70): it ran into its victim (projectileHandleCollision, last frame)
	if( m_ra3BombTouched && TheGameLogic->findObjectByID( m_victimID ) != nullptr )
	{
		ra3BombDueNow( 2 );
		return UPDATE_SLEEP_NONE;
	}
	// 3 (6EA3E0): within MinTargetDistance of its target point
	const Real dx = m_ra3BombTarget.x - m_ra3BombPos.x, dy = m_ra3BombTarget.y - m_ra3BombPos.y, dz = m_ra3BombTarget.z - m_ra3BombPos.z;
	if( dx * dx + dy * dy + dz * dz <= d->m_ra3MinTargetDistance * d->m_ra3MinTargetDistance )
	{
		ra3BombDueNow( 3 );
		return UPDATE_SLEEP_NONE;
	}
	// 4 (7D3B60: off the bridge it is over) STAND-IN: not tested (a bomb on a bridge is rare)
	// 6EA600: its speed up by Acceleration to TerminalVelocity, down by it (no sideways speed: nothing to damp)
	m_ra3BombSpeed = m_ra3BombSpeed + d->m_ra3BombAccel;
	if( m_ra3BombSpeed > d->m_ra3BombTerminal )
		m_ra3BombSpeed = d->m_ra3BombTerminal;
	m_ra3BombPrev = m_ra3BombPos;
	m_ra3BombStepped = TRUE;
	m_ra3BombPos.z -= m_ra3BombSpeed;
	Matrix3D mtx = *obj->getTransformMatrix();
	// 7B56C0: its nose down about its own Y axis by RotationSpeedPerSecond / 15 a frame, till TerminalRotation
	if( d->m_ra3BombRotSpeed != 0.0f && m_ra3BombTurned < d->m_ra3BombTerminalRot )
	{
		const Real step = d->m_ra3BombRotSpeed * ( 1.0f / 15.0f );
		m_ra3BombTurned += step;
		mtx.Rotate_Y( DETMATH_sinf( step ), DETMATH_cosf( step ) );
	}
	mtx.Set_Translation( Vector3( m_ra3BombPos.x, m_ra3BombPos.y, m_ra3BombPos.z ) );
	obj->setTransformMatrix( &mtx );
	obj->setLayer( TheTerrainLogic->getHighestLayerForDestination( &m_ra3BombPos ) );
	if( PhysicsBehavior *physics = obj->getPhysics() )
	{
		physics->scrubVelocity2D( 0.0f );
		physics->scrubVelocityZ( 0.0f );
	}
	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E179 12-06, the small-items package: NBM-16 / R34-20; claude_docs/pkg_misc4_1206.md) GGC_RA3_PROJ_MAXDIST_OLD unset */
//-------------------------------------------------------------------------------------------------
static Bool ra3MaxDistOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_PROJ_MAXDIST_OLD");
	return Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E247 12-13, the third cycle's group 2 no. 18 (one) BEZIER_ADJUST: R50-55 (r50_result_C 5), E2: 488FE0 stores
	FlightPathAdjustDistPerSecond at +0xB8 as parsed (4897B8-4897C3), 7D8670 takes it as a frame's cap of the end's follow (7D89F9); ours
	was the data's x 5 / 15: the drone missile's end followed 0.33 a frame, the original's 1.0 (E246 D1 2 measured 0.33)) a Red Alert 3
	BezierProjectile (the importer's RA3FlightPathAdjustRaw) in a game of rules 4, GGC_RA3_BEZIER_ADJUST_OLD unset */
//-------------------------------------------------------------------------------------------------
static Bool ra3BezierAdjustOn(const DumbProjectileBehaviorModuleData *d)
{
	if (d->m_ra3FlightPathAdjustRaw < 0.0f || !Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_BEZIER_ADJUST_OLD");
	return !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E247 12-13, the third cycle's group 2 no. 18 (one) CONTACT_END: r27_results_C 27.3.2, E1 (cp27.c): 7D8670 goes
	off at its last path point (33569-33798; r28_results_C 28.4.3: 6E0FB0 E1), 7C3640 with no object places its effects and fires at the
	shot's own place (25421-25530), 7B0420 fires the detonation weapon at the shot's place (6D3BE0, 25638-25856); no step moves it onto
	its victim's contact point now) a game of rules 4, GGC_RA3_CONTACT_END_OLD unset. (E251 12-14: R51-26 = R51B-94 / -95, E2: 7B0420 ->
	6D3BE0 -> 79F930, the detonation's weapon new from Weapon_ctor, +0x3C 0 (6FE819), so at the shot's own place: the original's, no
	longer a STAND-IN; E247-D3 closed) */
//-------------------------------------------------------------------------------------------------
static Bool ra3ContactEndOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_CONTACT_END_OLD");
	return Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

/// OpenCNC (rules 4, E247 12-13) GGC_RA3_BEZIER_ADJUST_LOG=1: [bezieradjust] a frame the new cap lets the end go further than the old
/// one; [contactend] a contact-point shot gone off at its curve's end, and how far the old STAND-IN would have moved it (prints only)
static Bool ra3BezierAdjustLog()
{
	static const Bool on = getenv("GGC_RA3_BEZIER_ADJUST_LOG") && getenv("GGC_RA3_BEZIER_ADJUST_LOG")[0] == '1';
	return on;
}

//-------------------------------------------------------------------------------------------------
/**
 * Simulate one frame of a missile's behavior
 */
UpdateSleepTime DumbProjectileBehavior::update()
{
	const DumbProjectileBehaviorModuleData* d = getDumbProjectileBehaviorModuleData();

	// OpenCNC (rules 4, E178 12-06, BOMB-9 / NBM-11) pulled by a black hole armor (723A10's interface slot 8, 6F4D90 / 6E0C20: its own
	// update stops), or gone off by a shield's catch or an armor (ra3GoOff7ABC50: before its update this frame): nothing of its own; else
	// the original's straight flight a step (CONST-3)
	if( m_ra3Captured )
		return UPDATE_SLEEP_NONE;
	m_ra3StepFrame = TheGameLogic->getFrame();
	// OpenCNC (rules 4, E211 12-08, 9-1) one flying its line steps it in ra3LineUpdate below (after its lifetime's test, as a falling bomb)
	if( !m_ra3LineFlying )
		ra3LineAdvance();

	if (m_lifespanFrame != 0 && TheGameLogic->getFrame() >= m_lifespanFrame)
	{
		// lifetime demands detonation
		logDetonation(getObject(), "its lifetime ran out", nullptr);
		detonate();
		return UPDATE_SLEEP_NONE;
	}

	// OpenCNC (rules 4, E169 12-06, bomb47) a falling bomb's own frame (ra3BombUpdate)
	if( m_ra3BombFalling )
		return ra3BombUpdate();
	// OpenCNC (rules 4, E211 12-08, 9-1 STRAIGHT_PROJ) a straight shot's frame on its line (ra3LineUpdate)
	if( m_ra3LineFlying )
		return ra3LineUpdate();

	// TheSuperHackers @info This check also covers the case where the flight path consists of zero curve points.
	if( m_currentFlightPathStep >= m_flightPath.size() )
	{
		// No more steps to use. Would go out of bounds on vector, so have to do something.
		// We could allow physics to take over and make us fall, but the point of this whole task
		// is to guarantee where the shell explodes.  This way, it _will_ explode at the target point.
		// OpenCNC (rules 4, round 25 D section 8 (b) step 1) STAND-IN: a shot with a contact point goes off at that point
		// (ours, stepping by its speed, ends up to a step off its curve's end: the drone missiles 14.5 short of the war
		// factory's face). Where the original's contact-point shot goes off is not exported (r27 ask)
		if (m_ra3HasLocalAim)
		{
			Coord3D at = m_flightPathEnd;
			// OpenCNC (rules 4, E247 12-13, CONTACT_END: r27_results_C 27.3.2, E1) at the end of its curve (its end followed by up to its cap
			// a frame), not its victim's contact point now (the STAND-IN above, GGC_RA3_CONTACT_END_OLD=1)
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
			else
			if (!m_ra3AimFixed)
				if (const Object *victim = TheGameLogic->findObjectByID(m_victimID))
					ra3ContactLocalToWorld(victim, m_ra3LocalAim, at);
			getObject()->setPosition(&at);
		}
		logDetonation(getObject(), "at the end of its flight", nullptr);
		detonate();
		return UPDATE_SLEEP_NONE;
	}

	if (m_victimID != INVALID_ID && d->m_flightPathAdjustDistPerFrame > 0.0f)
	{
		Object* victim = TheGameLogic->findObjectByID(m_victimID);
		// OpenCNC (rules 4, round 25 D section 8 (b) step 1, E1: 7D8670) a contact point on a STRUCTURE or IMMOBILE: the end
		// stays where it was set (not followed)
		if (victim && !(m_ra3HasLocalAim && m_ra3AimFixed))
		{
			Coord3D newVictimPos;
			victim->getGeometryInfo().getCenterPosition(*victim->getPosition(), newVictimPos);
			// OpenCNC (rules 4, round 24 D 24.8 (b) change 1: "the follow too") the point it follows is the one it was
			// fired at (ra3AimAtGeometry), not the object's centre: the V4 at the gatehouse came 49 back toward the axis;
			// (r25 D 8 (b) step 1) its contact point where the victim is now
			Coord3D ra3Aim;
			if (m_ra3HasLocalAim)
				ra3ContactLocalToWorld(victim, m_ra3LocalAim, newVictimPos);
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
				// OpenCNC (rules 4, E247 12-13, BEZIER_ADJUST: 7D8670 / 7D89F9, E2) the data's value as it is (ra3BezierAdjustOn)
				if (ra3BezierAdjustOn(d))
				{
					if (ra3BezierAdjustLog() && distVictimMoved > d->m_flightPathAdjustDistPerFrame)
						fprintf(stderr, "[bezieradjust] frame %u shot %u %s end moves %.3f (cap %.3f, the old cap %.3f)\n", TheGameLogic->getFrame(),
							(unsigned)getObject()->getID(), getObject()->getTemplate()->getName().str(),
							distVictimMoved > d->m_ra3FlightPathAdjustRaw ? d->m_ra3FlightPathAdjustRaw : distVictimMoved,
							d->m_ra3FlightPathAdjustRaw, d->m_flightPathAdjustDistPerFrame);
					if (distVictimMoved > d->m_ra3FlightPathAdjustRaw)
						distVictimMoved = d->m_ra3FlightPathAdjustRaw;
				}
				else
				if (distVictimMoved > d->m_flightPathAdjustDistPerFrame)
					distVictimMoved = d->m_flightPathAdjustDistPerFrame;
				delta.normalize();
				m_flightPathEnd.x += distVictimMoved * delta.x;
				m_flightPathEnd.y += distVictimMoved * delta.y;
				m_flightPathEnd.z += distVictimMoved * delta.z;
				if (!calcFlightPath(false))
				{
					DEBUG_CRASH(("Hmm, recalc of flight path returned false... should this happen?"));
					detonate();
					return UPDATE_SLEEP_NONE;
				}
			}
		}
	}

	const Coord3D ra3Before = *getObject()->getPosition();	// OpenCNC (rules 4, E179 12-06, NBM-16) where it was before this frame's step
	//Otherwise, continue to force the flight path
	Coord3D flightStep = m_flightPath[m_currentFlightPathStep];
	// OpenCNC (Red Alert 3, Acceleration: BezierProjectileBehavior 0x6E0FB0): till it is up to speed it goes the way its speed
	// adds up to along the curve, its speed growing by the acceleration each frame; up to speed (its speed as long as a piece
	// of the curve it has come along) it goes a point a frame from there, as a shot without one does
	Bool ra3Between = FALSE;
	Coord3D ra3PieceFrom, ra3PieceTo;
	if( !m_ra3AtSpeed && m_flightPath.size() >= 2 )
	{
		m_ra3Gone += m_ra3Speed;
		m_ra3Speed += d->m_ra3Acceleration;
		Real before = 0.0f;
		size_t i = 0;
		for( ; i + 1 < m_flightPath.size(); ++i )
		{
			const Coord3D &a = m_flightPath[i];
			const Coord3D &b = m_flightPath[i + 1];
			const Real piece = sqrtf( sqr(b.x - a.x) + sqr(b.y - a.y) + sqr(b.z - a.z) );
			if( m_ra3Speed >= piece )
				m_ra3AtSpeed = TRUE;
			if( before + piece > m_ra3Gone )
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
		if( !ra3Between )
			flightStep = m_flightPath[m_currentFlightPathStep];
		else
			m_currentFlightPathStep = (Int)i;
	}
	// OpenCNC (Red Alert 3, R5.13): one sent at a place over the sea runs along its surface, not under it (the Akula's
	// ultra torpedoes from under the surface: they hit the ships on their way)
	Real seaZ;
	if (TheGlobalData->m_ra3Only && m_victimID == INVALID_ID && TheTerrainLogic->isUnderwater(flightStep.x, flightStep.y, &seaZ) &&
	    flightStep.z < seaZ)
		flightStep.z = seaZ;
	// (R11.5 (6)) put on its way each frame: its physics' fall is not kept -- the gravity it gathers each frame would take
	// it, before it is put back, under the sea's surface or into the ground near the end of its way, sooner at 15 frames a
	// second (the Naginata's spread of torpedoes went off 20 short of the Stingray they were sent at)
	if (TheGlobalData->m_ra3Only)
		if (PhysicsBehavior *physics = getObject()->getPhysics())
			physics->scrubVelocityZ(0.0f);

	if (d->m_orientToFlightPath && (!d->m_tumbleRandomly) )
  {
    if ( m_currentFlightPathStep > 0)
	  {
	  // this seems reasonable; however, if this object has a PhysicsBehavior on it, this calc will be wrong,
	  // since Physics is applying gravity, which we duly ignore, but the prevPos won't be what we expect.
	  // get it from the flight path instead. (srj)
	  //Coord3D prevPos = *getObject()->getPosition();

		  Coord3D prevPos = m_flightPath[m_currentFlightPathStep - 1];

		  Vector3 curDir(flightStep.x - prevPos.x, flightStep.y - prevPos.y, flightStep.z - prevPos.z);
		  // (OpenCNC, Red Alert 3: between two points while it gathers speed: along that piece of the curve)
		  if( ra3Between )
			  curDir.Set(ra3PieceTo.x - ra3PieceFrom.x, ra3PieceTo.y - ra3PieceFrom.y, ra3PieceTo.z - ra3PieceFrom.z);
		  curDir.Normalize();	// buildTransformMatrix wants it this way
      Matrix3D orientMtx;
		  orientMtx.buildTransformMatrix(Vector3(flightStep.x, flightStep.y, flightStep.z), curDir);
		  getObject()->setTransformMatrix(&orientMtx);
    }
    else // oops! how do we orient the projectile on the zeroeth frame? This didn't matter until we started using the
      //long, blurry projectile graphics which look badly oriented on step 0 of the flight path
      // so lets orient it the same as if it were on frame 1!
    {
			// TheSuperHackers @bugfix Caball009 10/01/2026 Check vector size before accessing the second element to prevent out of bounds access.
			// The non-deterministic behavior for retail clients cannot be fixed, so this will remain a source of potential mismatches in retail compatibility mode.
			// Use the flight path start and end coordinates if needed, so that the behavior is deterministic for patched clients.
			Coord3D prevPos;
			Coord3D curPos;

			if (m_flightPath.size() >= 2)
			{
				prevPos = m_flightPath[0];
				curPos = m_flightPath[1];
			}
			else
			{
#if RETAIL_COMPATIBLE_CRC
				DEBUG_CRASH(("A mismatch is likely to happen if this code path is used in a match with unpatched clients."
					" Vector is expected to contain two or more elements; check the weapon speed value."));
#endif

				prevPos = m_flightPathStart;
				curPos = m_flightPathEnd;
				flightStep = m_flightPathEnd;
			}

		  Vector3 curDir(curPos.x - prevPos.x, curPos.y - prevPos.y, curPos.z - prevPos.z);
		  curDir.Normalize();	// buildTransformMatrix wants it this way
      Matrix3D orientMtx;
		  orientMtx.buildTransformMatrix(Vector3(flightStep.x, flightStep.y, flightStep.z), curDir);
		  getObject()->setTransformMatrix(&orientMtx);
    }

	}
	else
	{
		getObject()->setPosition(&flightStep);
	}

	// note that we want to use getHighestLayerForDestination() here, so that anything even slightly
	// below the bridge translates into GROUND. (getLayerForDestination just does a "closest" check)
	PathfindLayerEnum oldLayer = getObject()->getLayer();
	PathfindLayerEnum newLayer = TheTerrainLogic->getHighestLayerForDestination(getObject()->getPosition());
	getObject()->setLayer(newLayer);

	// OpenCNC (rules 4; round 24 D 24.8 (b) change 2, data E2): a Red Alert 3 bridge's deck is NO_COLLIDE objects, not a
	// terrain layer: the original's projectile goes off at its flight's end, on something it collides with or on the
	// ground, never on falling through a bridge's layer (the V4 at the gatehouse went off on the deck 30 short of the
	// kiosk). GGC_RA3_V4AIM_OLD=1: as Generals
	if (oldLayer != LAYER_GROUND && newLayer == LAYER_GROUND && !ra3V4AimOn())
	{
		// see if we' still in the bridge's xy area
		Coord3D tmp = *getObject()->getPosition();
		tmp.z = 9999.0f;
		PathfindLayerEnum testLayer = TheTerrainLogic->getHighestLayerForDestination(&tmp);
		if (testLayer == oldLayer)
		{
			// ensure we are slightly above the bridge, to account for fudge & sloppy art
			const Real FUDGE = 2.0f;
			tmp.z = TheTerrainLogic->getLayerHeight(tmp.x, tmp.y, testLayer) + FUDGE;
			getObject()->setPosition(&tmp);
			// blow'd up!
			detonate();
			return UPDATE_SLEEP_NONE;
		}
	}

	// OpenCNC (rules 4, E179 12-06, the small-items package: NBM-16 / R34-20; 6E1190 / 7D8670, E1: r34_results_C_p2) MaxDistanceToTravel: each
	// frame's step added to the way it has come (+0xC0); past the data's (the anti-air missiles' 600, the shuriken's 200) it goes off where it
	// is (its warhead there: 7D8670's detonation; DONT_DETONATE_WITHOUT_COLLISION's quiet end: no projectile of the data has it), its
	// MaxDistanceReachedFX there (STAND-IN: 7D8670's +0x89 taken as 0). STAND-IN: the step is its place now against before this update (the
	// original's "new piece of its path"). GGC_RA3_PROJ_MAXDIST_OLD=1: no limit, as before
	if (d->m_ra3MaxDistance > 0.0f && ra3MaxDistOn())
	{
		const Coord3D at = *getObject()->getPosition();
		m_ra3Travelled += sqrtf( sqr(at.x - ra3Before.x) + sqr(at.y - ra3Before.y) + sqr(at.z - ra3Before.z) );
		if (m_ra3Travelled > d->m_ra3MaxDistance)
		{
			if (d->m_ra3MaxDistanceFX)
				FXList::doFXPos( d->m_ra3MaxDistanceFX, &at );
			logDetonation(getObject(), "past its MaxDistanceToTravel", nullptr);
			detonate();
			return UPDATE_SLEEP_NONE;
		}
	}

	// OpenCNC (Red Alert 3, R5.11): at the top of its flight (the next step lower), it goes off (DETONATE_ON_APEX)
	if (d->m_ra3DetonateOnApex && m_currentFlightPathStep > 0 && m_currentFlightPathStep + 1 < m_flightPath.size() &&
	    m_flightPath[m_currentFlightPathStep + 1].z < m_flightPath[m_currentFlightPathStep].z)
	{
		detonate();
		return UPDATE_SLEEP_NONE;
	}

	++m_currentFlightPathStep;

	return UPDATE_SLEEP_NONE;//This no longer flys with physics, so it needs to not sleep
}

// ------------------------------------------------------------------------------------------------
/** displayFlightPath for debugging */
// ------------------------------------------------------------------------------------------------
#if defined(RTS_DEBUG)
void DumbProjectileBehavior::displayFlightPath()
{
	extern void addIcon(const Coord3D *pos, Real width, Int numFramesDuration, RGBColor color);
	for( size_t pointIndex = 0; pointIndex < m_flightPath.size(); ++pointIndex )
	{
		addIcon(&m_flightPath[pointIndex], TheGlobalData->m_debugProjectileTileWidth,
										TheGlobalData->m_debugProjectileTileDuration,
										TheGlobalData->m_debugProjectileTileColor);
	}
}
#endif

// ------------------------------------------------------------------------------------------------
/** CRC */
// ------------------------------------------------------------------------------------------------
void DumbProjectileBehavior::crc( Xfer *xfer )
{

	// extend base class
	UpdateModule::crc( xfer );

}

// ------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version
	* 2: TheSuperHackers @bugfix Added m_currentFlightPathStep for mid-flight save/load.
	*/
// ------------------------------------------------------------------------------------------------
void DumbProjectileBehavior::xfer( Xfer *xfer )
{

	// version
#if RETAIL_COMPATIBLE_XFER_SAVE
	XferVersion currentVersion = 1;
#else
	// 3: (OpenCNC, R11.2 (8)) the object the shot was fired at (setRA3StoredTarget)
	// 4: (OpenCNC, Red Alert 3's Acceleration) its speed, how far it has gone, whether it is up to speed
	// 5: (OpenCNC, rules 4, round 24 D (d)) fired at an object, not scattered (setRA3DirectShot)
	// 6: (OpenCNC, rules 4, round 25 D section 8 (b) step 1) its contact point in the victim's frame
	// 7: (OpenCNC, rules 4, E169 12-06, bomb47) a falling bomb's state (ra3BombLaunch / ra3BombUpdate)
	// 8: (OpenCNC, rules 4, E169 12-06, bomb47 BOMB-13) a falling bomb's test passed, off at its next update (ra3BombDueNow)
	// 9: (OpenCNC, rules 4, E178 12-06) the shields' sweep and the black hole armors' pull
	// 10: (OpenCNC, rules 4, E179 12-06, NBM-16) the way it has come (MaxDistanceToTravel)
	// 11: (OpenCNC, rules 4, E211 12-08, 9-1 STRAIGHT_PROJ) a straight shot flying its line (ra3LineFly)
	// 12: (OpenCNC, rules 4, Phase 1B-2) TARGET_OFFSET_ALONG_TARGET_VECTOR state
	const char *ra3TargetVecOld = GGC_LOGIC_ENV("GGC_RA3_BEZIER_TARGET_OFFSET_OLD");
	const Bool ra3TargetVecOn = TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() &&
		!(ra3TargetVecOld && ra3TargetVecOld[0] == '1');
	XferVersion currentVersion = (XferVersion)((xfer->getXferMode() == XFER_LOAD || ra3TargetVecOn) ? 12 : 11);
#endif
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	// extend base class
	UpdateModule::xfer( xfer );

	// launcher
	xfer->xferObjectID( &m_launcherID );

	// victim ID
	xfer->xferObjectID( &m_victimID );

	xfer->xferInt( &m_flightPathSegments );
	xfer->xferReal( &m_flightPathSpeed );
	xfer->xferCoord3D( &m_flightPathStart );
	xfer->xferCoord3D( &m_flightPathEnd );

	// weapon template
	AsciiString weaponTemplateName = AsciiString::TheEmptyString;
	if( m_detonationWeaponTmpl )
		weaponTemplateName = m_detonationWeaponTmpl->getName();
	xfer->xferAsciiString( &weaponTemplateName );
	if( xfer->getXferMode() == XFER_LOAD )
	{

		if( weaponTemplateName == AsciiString::TheEmptyString )
			m_detonationWeaponTmpl = nullptr;
		else
		{

			// find template
			m_detonationWeaponTmpl = TheWeaponStore->findWeaponTemplate( weaponTemplateName );

			// sanity
			if( m_detonationWeaponTmpl == nullptr )
			{

				DEBUG_CRASH(( "DumbProjectileBehavior::xfer - Unknown weapon template '%s'",
											weaponTemplateName.str() ));
				throw SC_INVALID_DATA;

			}

		}

	}

	// lifespan frame
	xfer->xferUnsignedInt( &m_lifespanFrame );

	if( version >= 2 )
	{
		xfer->xferInt( &m_currentFlightPathStep );
	}
	if( version >= 3 )
		xfer->xferObjectID( &m_ra3StoredTargetID );
	if( version >= 4 )
	{
		xfer->xferReal( &m_ra3Speed );
		xfer->xferReal( &m_ra3Gone );
		xfer->xferBool( &m_ra3AtSpeed );
	}
	if( version >= 5 )
		xfer->xferBool( &m_ra3Direct );
	if( version >= 6 )
	{
		xfer->xferBool( &m_ra3HasLocalAim );
		xfer->xferBool( &m_ra3AimFixed );
		xfer->xferCoord3D( &m_ra3LocalAim );
	}
	if( version >= 7 )
	{
		xfer->xferBool( &m_ra3BombFalling );
		xfer->xferBool( &m_ra3BombTouched );
		xfer->xferUnsignedInt( &m_ra3BombLaunchFrame );
		xfer->xferReal( &m_ra3BombSpeed );
		xfer->xferReal( &m_ra3BombTurned );
		xfer->xferCoord3D( &m_ra3BombPos );
		xfer->xferCoord3D( &m_ra3BombTarget );
		xfer->xferCoord3D( &m_ra3BombPrev );
		xfer->xferBool( &m_ra3BombStepped );
	}
	if( version >= 8 )
		xfer->xferInt( &m_ra3BombDue );
	if( version >= 9 )
	{
		xfer->xferBool( &m_ra3Registered );
		xfer->xferBool( &m_ra3HitShieldFlag );
		xfer->xferBool( &m_ra3Magnetized );
		xfer->xferBool( &m_ra3Captured );
		xfer->xferUnsignedInt( &m_ra3BirthFrame );
		xfer->xferCoord3D( &m_ra3LaunchFrom );
		xfer->xferUnsignedInt( &m_ra3StepFrame );
		xfer->xferBool( &m_ra3LineOn );
		xfer->xferBool( &m_ra3LineDone );
		xfer->xferUnsignedInt( &m_ra3LineSteps );
		xfer->xferReal( &m_ra3LineSpeed );
		xfer->xferCoord3D( &m_ra3LinePrev );
		xfer->xferCoord3D( &m_ra3LineNow );
		xfer->xferCoord3D( &m_ra3LineStep );
		xfer->xferCoord3D( &m_ra3LineGoal );
	}
	if( version >= 10 )
		xfer->xferReal( &m_ra3Travelled );	// (E179 12-06, NBM-16)
	if( version >= 11 )
		xfer->xferBool( &m_ra3LineFlying );	// (E211 12-08, 9-1)
	if( version >= 12 )
	{
		xfer->xferBool( &m_ra3HasTargetVecOffset );
		xfer->xferCoord3D( &m_ra3TargetVecLocal );
	}

}

// ------------------------------------------------------------------------------------------------
/** Load post process */
// ------------------------------------------------------------------------------------------------
void DumbProjectileBehavior::loadPostProcess()
{

	// extend base class
	UpdateModule::loadPostProcess();

	if( m_flightPathSegments > 0 )
	{
		calcFlightPath( false );
	}
	// OpenCNC (rules 4, E178 12-06, BOMB-9) back in TheShieldSphereManager's table (STAND-IN: the table's order is the load's)
	if( m_ra3Registered )
		RA3ShieldSphereUpdate::ra3RegisterShot( getObject() );

}
