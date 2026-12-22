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

// FILE: Locomotor.cpp ///////////////////////////////////////////////////////////////////////////////
// Author: Steven Johnson, Feb 2002
// Desc:   Locomotor descriptions
///////////////////////////////////////////////////////////////////////////////////////////////////


// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/LogicSwitch.h"

#define DEFINE_SURFACECATEGORY_NAMES
#define DEFINE_LOCO_Z_NAMES
#define DEFINE_LOCO_APPEARANCE_NAMES

#include "Common/INI.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/RA3Mover.h"	// OpenCNC (rules 4, M2)
#include "GameLogic/Module/RA3JetAIUpdate.h"	// (S-E2b W-3d: the hover)
#include "GameLogic/LogicPhysics.h"
#include "GameLogic/Object.h"
#include "Common/ThingTemplate.h"	// (OpenCNC, round 17: the WINGS log's names)
#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/RA3PhysicsBehavior.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Module/RA3AttributeModifierPool.h"	// (rules 4, E92 11-30, AM-5: the SPEED fold read when asked)
#include "GameLogic/SageFsm.h"	// (F10 third, D-3: the native aircraft path)
#include "Common/UnitTrace.h"
#include "Common/SageAssetManager.h"
#include "Common/TerrainTypes.h"
#include "GameClient/TerrainVisual.h"
#include "GameLogic/TerrainLogic.h"
#include "GameClient/FXList.h"
#include "WWMath/DetMath.h"	// OpenCNC (M1): the logic's transcendental functions
#include <algorithm>	// OpenCNC (rules 4, T22A-4): the hold tables


static const Real DONUT_TIME_DELAY_SECONDS=2.5f;
static const Real DONUT_DISTANCE=4.0*PATHFIND_CELL_SIZE_F;


#define MAX_BRAKING_FACTOR 5.0f
///////////////////////////////////////////////////////////////////////////////////////////////////
// PUBLIC DATA ////////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////
LocomotorStore *TheLocomotorStore = nullptr;					///< the Locomotor store definition

const Real BIGNUM = 99999.0f;

static const char *const TheLocomotorPriorityNames[] =
{
	"MOVES_BACK",
	"MOVES_MIDDLE",
	"MOVES_FRONT",

	nullptr
};
static_assert(ARRAY_SIZE(TheLocomotorPriorityNames) == LOCOMOTOR_PRIORITY_COUNT + 1, "Array size");

/// OpenCNC (rules 4, M0): Red Alert 3's Appearance, in its schema's order (AssetTypeLocomotorTemplate.xsd), for RA3Appearance
static const char *const TheRA3LocomotorAppearanceNames[] =
{
	"TWO_LEGS", "FOUR_WHEELS", "HOVER", "HOVER_TANK", "WINGS", "HORDE", "HUGE_TWO_LEGS", "TREADS", "SHIP", "OTHER",
	nullptr
};

/// OpenCNC (rules 4, M2): Red Alert 3's BehaviorZ (LocoZ), in its schema's order, for RA3BehaviorZ
static const char *const TheRA3LocoZNames[] =
{
	"NO_MOTIVE_FORCE", "SEA_LEVEL", "SURFACE_RELATIVE_HEIGHT_ALLOW_ZERO_HEIGHT", "SURFACE_RELATIVE_HEIGHT", "ABSOLUTE_HEIGHT",
	"FIXED_SURFACE_RELATIVE_HEIGHT", "FIXED_ABSOLUTE_HEIGHT", "RELATIVE_TO_GROUND_AND_BUILDINGS", "SMOOTH_RELATIVE_TO_HIGHEST_LAYER",
	"FLOATING_Z", "SCALING_WALLS", "DO_NOT_MODIFY_HEIGHT", "SEA_LEVEL_SMOOTH_Z",
	nullptr
};

///////////////////////////////////////////////////////////////////////////////////////////////////
// PRIVATE DATA ///////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////

///////////////////////////////////////////////////////////////////////////////////////////////////
// PRIVATE FUNCTIONS //////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////

#if USE_RETAIL_PHYSICS_FORWARD_SPEED_AVERAGE()

// TheSuperHackers @bugfix xezon 30/07/2026 The compensation that equalizes straight and diagonal
// movement speeds at their harmonic mean.
//
// Retail measured forward speed as sqrt(sum of (vi * di)^2) rather than the true projection of the
// velocity onto the heading, sum of (vi * di). For a unit heading d that understates the speed by
// sqrt(sum of di^4), which is 1 on an axis aligned heading and falls to 1/sqrt(2) on a 2d diagonal
// and 1/sqrt(3) on a 3d body diagonal. The 2d movers compare that measurement directly against
// their goal speed, so they kept accelerating until the real speed was between 1x and sqrt(2)x the
// authored speed, decided by nothing but which way the object happened to face.
//
// getForwardSpeed2D and getForwardSpeed3D now report the true projection, so the real speed equals
// the commanded speed on every heading. The speeds commanded by the 2d movers are scaled by a single
// constant, which picks where inside the old range that now uniform speed sits.
//
// The constant is the harmonic mean of the two ends of the old range, 1 and sqrt(2). Axis aligned
// headings become exactly as much faster as diagonal headings become slower, 17.16% each, so no
// heading changes its speed by more than that, whatever mix of headings a map produces.
//
// Averaging the old factor over all headings instead would preserve the average pace of the game,
// but only for an even mix of headings, and the result depends on whether that mix is even over
// distance travelled (harmonic mean, 1.1630) or over time spent (arithmetic mean, 1.1803). The
// constant sits between the two, within 0.75% of both. The midpoint of the old range, 1.2071, lies
// above all of them and would quietly speed the whole game up.
//
// THRUST, the only mover that measures itself with getForwardSpeed3D, is deliberately not scaled.
// Its thrust is damped by the velocity times acceleration over max speed, which cancels the thrust
// at exactly the max speed on every heading, so the understated measurement never raised its speed.
// Scaling it would make missiles faster than retail.

constexpr const Real DiagonalCompensation2D = 1.17157288f; // 2*sqrt(2) / (1 + sqrt(2)) = 4 - 2*sqrt(2)

#endif

//-------------------------------------------------------------------------------------------------
static Real calcSlowDownDist(Real curSpeed, Real desiredSpeed, Real maxBraking)
{
	Real delta = curSpeed - desiredSpeed;
	if (delta <= 0)
		return 0.0f;

	Real dist = (sqr(delta) / fabs(maxBraking)) * 0.5f;

	// use a little fudge so that things can stop "on a dime" more easily...
	const Real FUDGE = 1.05f;
	return dist * FUDGE;
}

//-----------------------------------------------------------------------------
inline Bool isNearlyZero(Real a)
{
	const Real TINY_EPSILON = 0.001f;
	return fabs(a) < TINY_EPSILON;
}

//-----------------------------------------------------------------------------
inline Bool isNearly(Real a, Real val)
{
	const Real TINY_EPSILON = 0.001f;
	return fabs(a - val) < TINY_EPSILON;
}

//-----------------------------------------------------------------------------
// return the angle delta (in 3-space) we turned.
static Real tryToRotateVector3D(
	Real maxAngle,						// if negative, it's a percent (0...1) of the dist to rotate 'em
	const Vector3& inCurDir,
	const Vector3& inGoalDir,
	Vector3& actualDir
)
{
	if (isNearlyZero(maxAngle))
	{
		actualDir = inCurDir;
		return 0.0f;
	}

	Vector3 curDir = inCurDir;
	curDir.Normalize();

	Vector3 goalDir = inGoalDir;
	goalDir.Normalize();

	// dot of two unit vectors is cos of angle between them.
	Real cosine = Vector3::Dot_Product(curDir, goalDir);
	// bound it in case of numerical error
	Real angleBetween = (Real)ACos(clamp(-1.0f, cosine, 1.0f));

	if (maxAngle < 0)
	{
		maxAngle = -maxAngle * angleBetween;
		if (isNearlyZero(maxAngle))
		{
			actualDir = inCurDir;
			return 0.0f;
		}
	}

	if (fabs(angleBetween) <= maxAngle)
	{
		// close enough
		actualDir = goalDir;
	}
	else
	{
		// nah, try as much as we can in the right dir.
		// we need to rotate around the axis perpendicular to these two vecs.
		// but: cross of two vectors is the perpendicular axis!
#ifdef ALLOW_TEMPORARIES
		Vector3 objCrossGoal = Vector3::Cross_Product(curDir, goalDir);
		objCrossGoal.Normalize();
#else
		Vector3 objCrossGoal;
		Vector3::Normalized_Cross_Product(curDir, goalDir, &objCrossGoal);
#endif

		angleBetween = maxAngle;
		Matrix3D rotMtx(objCrossGoal, angleBetween);
		actualDir = rotMtx.Rotate_Vector(curDir);
	}

	return angleBetween;
}

//-------------------------------------------------------------------------------------------------
static Real tryToOrientInThisDirection3D(Object* obj, Real maxTurnRate, const Vector3& desiredDir)
{
	Vector3 actualDir;
	Real relAngle = tryToRotateVector3D(maxTurnRate, obj->getTransformMatrix()->Get_X_Vector(), desiredDir, actualDir);
	if (relAngle != 0.0f)
	{
		Vector3 objPos(obj->getPosition()->x, obj->getPosition()->y, obj->getPosition()->z);

		Matrix3D newXform;
		newXform.buildTransformMatrix( objPos, actualDir );

		obj->setTransformMatrix( &newXform );
	}
	return relAngle;
}

//-------------------------------------------------------------------------------------------------
inline Real tryToOrientInThisDirection3D(Object* obj, Real maxTurnRate, const Coord3D* dir)
{
	return tryToOrientInThisDirection3D(obj, maxTurnRate, Vector3(dir->x, dir->y, dir->z));
}

//-----------------------------------------------------------------------------
static void calcDirectionToApplyThrust(
	const Object* obj,
	const PhysicsBehavior* physics,
	const Coord3D& ingoalPos,
	Real maxAccel,
	Vector3& goalDir
)
{
	/*
		our meta-goal here is to calculate the direction we should apply our motive force
		in order to minimize the angle between (our velocity) and (direction towards goalpos).

		this is complicated by the fact that we generally have an intrinsic velocity already,
		that must be accounted for, and by the fact that we can only apply force in our
		forward-x-direction (with a thrust-angle-range), and (due to limited range) might not
		be able to apply the force in the optimal direction!
	*/

	// convert to Vector3, to use all its handy stuff
	Vector3 objPos(obj->getPosition()->x, obj->getPosition()->y, obj->getPosition()->z);
	Vector3 goalPos(ingoalPos.x, ingoalPos.y, ingoalPos.z);

	Vector3 vecToGoal = goalPos - objPos;
	if (isNearlyZero(vecToGoal.Length2()))
	{
		// goal pos is essentially same as current pos, so just stay the same & return
		goalDir = obj->getTransformMatrix()->Get_X_Vector();
		return;
	}

	/*
		get our cur vel into a useful Vector3 form
	*/
	Vector3 curVel(physics->getVelocity()->x, physics->getVelocity()->y, physics->getVelocity()->z);

	// add gravity to our vel so that we account for it in our calcs
	curVel.Z += TheGlobalData->m_gravity;

	Bool foundSolution = false;
	Real distToGoalSqr = vecToGoal.Length2();
	Real distToGoal = sqrt(distToGoalSqr);
	Real curVelMagSqr = curVel.Length2();
	Real curVelMag = sqrt(curVelMagSqr);
	Real maxAccelSqr = sqr(maxAccel);

	Real denom = curVelMagSqr - maxAccelSqr;
	if (!isNearlyZero(denom))
	{
		// solve the (greatly simplified) quadratic...
		Real t = (distToGoal * (curVelMag + maxAccel)) / denom;
		Real t2 = (distToGoal * (curVelMag - maxAccel)) / denom;
		if (t >= 0 || t2 >= 0)
		{
			// choose the smallest positive t.
			if (t < 0 || (t2 >= 0 && t2 < t))
				t = t2;

			// plug it in.
			if (!isNearlyZero(t))
			{
				goalDir.X = (vecToGoal.X / t) - curVel.X;
				goalDir.Y = (vecToGoal.Y / t) - curVel.Y;
				goalDir.Z = (vecToGoal.Z / t) - curVel.Z;
				goalDir.Normalize();
				foundSolution = true;
			}
		}
	}
	if (!foundSolution)
	{
		// Doh... no (useful) solution. revert to dumb.
		goalDir = vecToGoal;
		goalDir.Normalize();
	}

}

///////////////////////////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTIONS ///////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////

//-------------------------------------------------------------------------------------------------
LocomotorTemplate::LocomotorTemplate()
{
	// these values mean "make the same as undamaged if not explicitly specified"
	m_maxSpeedDamaged = -1.0f;
	m_maxTurnRateDamaged = -1.0f;
	m_accelerationDamaged = -1.0f;
	m_liftDamaged = -1.0f;

	m_surfaces = 0;
	m_maxSpeed = 0.0f;
	m_maxTurnRate = 0.0f;
	m_acceleration = 0.0f;
	m_lift = 0.0f;
	m_braking = BIGNUM;
	m_minSpeed = 0.0f;
	m_minTurnSpeed = BIGNUM;
#if USE_RETAIL_PHYSICS_FORWARD_SPEED_AVERAGE()
	m_speedScale = DiagonalCompensation2D;
#endif
	m_behaviorZ = Z_NO_Z_MOTIVE_FORCE;
	m_appearance = LOCO_OTHER;
	m_movePriority = LOCO_MOVES_MIDDLE;
	m_preferredHeight = 0;
	m_preferredHeightDamping = 1.0f;
	m_circlingRadius = 0;

	m_maxThrustAngle = 0;
	m_speedLimitZ = 999999.0f;
	m_extra2DFriction = 0.0f;

	m_accelPitchLimit = 0;
	m_decelPitchLimit = 0;
	m_bounceKick = 0;

//	m_pitchStiffness = 0;
//	m_rollStiffness = 0;
//	m_pitchDamping = 0;
//	m_rollDamping = 0;
// it's highly unlikely you want zero for the defaults for stiffness and damping... (srj)
// for stiffness: stiffness of the "springs" in the suspension 0 = no stiffness, 1 = totally stiff (huh huh, he said "stiff")
// for damping: 0=perfect spring, bounces forever.  1=glued to terrain.
	m_pitchStiffness = 0.1f;
	m_rollStiffness = 0.1f;
	m_pitchDamping = 0.9f;
	m_rollDamping = 0.9f;
	m_forwardVelCoef = 0;
	m_pitchByZVelCoef = 0;
	m_thrustRoll = 0.0f;
	m_wobbleRate = 0.0f;
	m_minWobble = 0.0f;
	m_maxWobble = 0.0f;
	m_lateralVelCoef = 0;
	m_forwardAccelCoef = 0;
	m_lateralAccelCoef = 0;
	m_uniformAxialDamping = 1.0f;
	m_turnPivotOffset = 0;
	m_apply2DFrictionWhenAirborne = false;
	m_downhillOnly = false;
	m_allowMotiveForceWhileAirborne = false;
	m_locomotorWorksWhenDead = false;
	m_airborneTargetingHeight = INT_MAX;
	m_stickToGround = false;
	m_canMoveBackward = false;
	m_ra3CanReverseMove = false;
	m_ra3ReverseMoveSpeed = 0.75f;
	m_ra3TurnSlowdown = false;
	m_ra3WaterTransitionFX = nullptr;
	m_ra3ClampToPathTangent = false;
	m_ra3ReorientAtStart = false;
	m_hasSuspension = false;
	m_wheelTurnAngle = 0;
	m_maximumWheelExtension = 0;
	m_maximumWheelCompression = 0;
	m_closeEnoughDist = 1.0f;
	m_isCloseEnoughDist3D = FALSE;
	m_ultraAccurateSlideIntoPlaceFactor = 0.0f;
	m_seaLevelZSpeed = 0.0f;
	m_resubmergeDelay = 0;
	m_ra3WaterSurfaceOffset = 0.0f;
	m_ra3StandsOnWater = FALSE;
	m_ra3SmoothZ = FALSE;
	m_ra3ActiveOverWater = FALSE;
	m_ra3AirborneTargetingHeight = INT_MIN;	// (rules 4, LC-1: not given)
	m_ra3ResubmergeDelaySeconds = -1.0f;	// (rules 4, R42C-3: not given)
	m_takeOffAndLandingSpeed = 0.0f;
	m_takeOffAndLandingEasing = 0.0f;

	m_wanderWidthFactor = 0.0f;
	m_wanderLengthFactor = 1.0f;
	m_wanderAboutPointRadius = 0.0f;

	m_rudderCorrectionDegree    = 0.0f;
	m_rudderCorrectionRate      = 0.0f;
	m_elevatorCorrectionDegree  = 0.0f;
	m_elevatorCorrectionRate    = 0.0f;

}

//-------------------------------------------------------------------------------------------------
LocomotorTemplate::~LocomotorTemplate()
{

}

//-------------------------------------------------------------------------------------------------
void LocomotorTemplate::validate()
{
	// this is ok; parachutes need it!
	//DEBUG_ASSERTCRASH(m_lift == 0.0f || m_lift > fabs(TheGlobalData->m_gravity), ("Lift is too low to counteract gravity!"));
	//DEBUG_ASSERTCRASH(m_liftDamaged == 0.0f || m_liftDamaged > fabs(TheGlobalData->m_gravity), ("LiftDamaged is too low to counteract gravity!"));
	//DEBUG_ASSERTCRASH(m_preferredHeight == 0.0f || (m_behaviorZ == Z_SURFACE_RELATIVE_HEIGHT || m_behaviorZ == Z_ABSOLUTE_HEIGHT || m_appearance == LOCO_THRUST),
	//	("You must use Z_SURFACE_RELATIVE_HEIGHT or Z_ABSOLUTE_HEIGHT (or THRUST) to use preferredHeight"));

	// for 'damaged' stuff that was omitted, set 'em to be the same as 'undamaged'...
	if (m_maxSpeedDamaged < 0.0f)
		m_maxSpeedDamaged = m_maxSpeed;

	if (m_maxTurnRateDamaged < 0.0f)
		m_maxTurnRateDamaged = m_maxTurnRate;

	if (m_accelerationDamaged < 0.0f)
		m_accelerationDamaged = m_acceleration;

	if (m_liftDamaged < 0.0f)
		m_liftDamaged = m_lift;

	if (m_appearance == LOCO_WINGS)
	{
		if (m_minSpeed <= 0.0f)
		{
			DEBUG_CRASH(("WINGS should always have positive minSpeeds (otherwise, they hover)"));
			m_minSpeed = 0.01f;
		}
		if (m_minTurnSpeed <= 0.0f)
		{
			DEBUG_CRASH(("WINGS should always have positive minTurnSpeed"));
			m_minTurnSpeed = 0.01f;
		}
	}

	if (m_appearance == LOCO_THRUST)
	{
		if (m_behaviorZ != Z_NO_Z_MOTIVE_FORCE ||
				m_lift != 0.0f ||
				m_liftDamaged != 0.0f)
		{
			DEBUG_CRASH(("THRUST locos may not use ZAxisBehavior or lift!"));
			throw INI_INVALID_DATA;
		}
		if (m_maxSpeed <= 0.0f)
		{
			// if one of these was omitted, it defaults to zero... just quietly heal it here, rather than crashing
			DEBUG_LOG(("THRUST locos may not have zero m_maxSpeed; healing..."));
			m_maxSpeed = 0.01f;
		}
		if (m_maxSpeedDamaged <= 0.0f)
		{
			// if one of these was omitted, it defaults to zero... just quietly heal it here, rather than crashing
			DEBUG_LOG(("THRUST locos may not have zero m_maxSpeedDamaged; healing..."));
			m_maxSpeedDamaged = 0.01f;
		}
		if (m_minSpeed <= 0.0f)
		{
			// if one of these was omitted, it defaults to zero... just quietly heal it here, rather than crashing
			DEBUG_LOG(("THRUST locos may not have zero m_minSpeed; healing..."));
			m_minSpeed = 0.01f;
		}
	}

#if RTS_GENERALS
	// TheSuperHackers @info DecelerationPitchLimit was just added in Zero Hour and is therefore defaulted to
	// AccelerationPitchLimit when zero to preserve the original behavior of Generals.
	if (m_decelPitchLimit == 0.0f)
		m_decelPitchLimit = m_accelPitchLimit;
#endif

#if USE_RETAIL_PHYSICS_FORWARD_SPEED_AVERAGE()
	// TheSuperHackers @info THRUST is not scaled, see DiagonalCompensation2D.
	m_speedScale = (m_appearance == LOCO_THRUST) ? 1.0f : DiagonalCompensation2D;
#endif
}

//-------------------------------------------------------------------------------------------------
Real LocomotorTemplate::getActualMaxSpeed() const
{
	return scaleSpeed(m_maxSpeed);
}

//-------------------------------------------------------------------------------------------------
Real LocomotorTemplate::getActualMaxSpeedDamaged() const
{
	return scaleSpeed(m_maxSpeedDamaged);
}

//-------------------------------------------------------------------------------------------------
Real LocomotorTemplate::getActualMinSpeed() const
{
	return scaleSpeed(m_minSpeed);
}

//-------------------------------------------------------------------------------------------------
Real LocomotorTemplate::getActualMinTurnSpeed() const
{
	return scaleSpeed(m_minTurnSpeed);
}

//-------------------------------------------------------------------------------------------------
Real LocomotorTemplate::scaleSpeed(Real speed) const
{
#if USE_RETAIL_PHYSICS_FORWARD_SPEED_AVERAGE()
	if (!PhysicsBehavior::useLegacyForwardSpeed())
		return speed * m_speedScale;
#endif
	return speed;
}

//-------------------------------------------------------------------------------------------------
static void parseFrictionPerSec( INI* ini, void * /*instance*/, void *store, const void* /*userData*/ )
{
	Real fricPerSec = INI::scanReal(ini->getNextToken());
	Real fricPerFrame = fricPerSec * SECONDS_PER_LOGICFRAME_REAL;
	*(Real *)store = fricPerFrame;
}

//-------------------------------------------------------------------------------------------------
const FieldParse* LocomotorTemplate::getFieldParse() const
{
	static const FieldParse TheFieldParse[] =
	{
		{ "Surfaces", INI::parseBitString32, TheLocomotorSurfaceTypeNames, offsetof(LocomotorTemplate, m_surfaces) },
		{ "Speed", INI::parseVelocityReal, nullptr, offsetof(LocomotorTemplate, m_maxSpeed) },
		{ "SpeedDamaged", INI::parseVelocityReal, nullptr, offsetof( LocomotorTemplate, m_maxSpeedDamaged ) },
		{ "TurnRate", INI::parseAngularVelocityReal, nullptr, offsetof(LocomotorTemplate, m_maxTurnRate) },
		{ "TurnRateDamaged", INI::parseAngularVelocityReal, nullptr, offsetof( LocomotorTemplate, m_maxTurnRateDamaged ) },
		{ "Acceleration", INI::parseAccelerationReal, nullptr, offsetof(LocomotorTemplate, m_acceleration) },
		{ "AccelerationDamaged", INI::parseAccelerationReal, nullptr, offsetof( LocomotorTemplate, m_accelerationDamaged ) },
		{ "Lift", INI::parseAccelerationReal, nullptr, offsetof(LocomotorTemplate, m_lift) },
		{ "LiftDamaged", INI::parseAccelerationReal, nullptr, offsetof( LocomotorTemplate, m_liftDamaged ) },
		{ "Braking", INI::parseAccelerationReal, nullptr, offsetof(LocomotorTemplate, m_braking) },
		{ "MinSpeed", INI::parseVelocityReal, nullptr, offsetof(LocomotorTemplate, m_minSpeed) },
		{ "MinTurnSpeed", INI::parseVelocityReal, nullptr, offsetof(LocomotorTemplate, m_minTurnSpeed) },
		{ "PreferredHeight", INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_preferredHeight) },
		{ "PreferredHeightDamping", INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_preferredHeightDamping) },
		{ "CirclingRadius", INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_circlingRadius) },
		{ "RA3CirclingSpeed", INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_ra3CirclingSpeed) },	// OpenCNC (Red Alert 3, test10)
		{ "RA3AttackPathTrailDistance", INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_ra3AttackPathTrailDistance) },	// OpenCNC (rules 4, F10 S5)
		{ "RA3AttackPathTrailDistanceMinScale", INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_ra3AttackPathTrailMinScale) },	// OpenCNC (S-E3 W-7)
		{ "RA3AttackPathTrailDistanceMaxScale", INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_ra3AttackPathTrailMaxScale) },	// OpenCNC (S-E3 W-7)
		{ "RA3TakeOffAndLandingSpeed", INI::parseVelocityReal, nullptr, offsetof(LocomotorTemplate, m_ra3TakeOffAndLandingSpeed) },	// OpenCNC (rules 4, F10, test16)
		{ "RA3TakeOffAndLandingSlowDownDelta", INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_ra3TakeOffAndLandingSlowDownDelta) },	// OpenCNC (rules 4, F10, test16)
		{ "RA3TakeOffAndLandingSlowDownTime", INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_ra3TakeOffAndLandingSlowDownTime) },	// OpenCNC (rules 4, T38-11 / W-05): seconds
		{ "RA3TakeOffAndLandingEasing", INI::parsePercentToReal, nullptr, offsetof(LocomotorTemplate, m_ra3TakeOffAndLandingEasing) },	// OpenCNC (rules 4, T38-11)
		{ "RA3EasingRaw", INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_ra3EasingRaw) },	// (E153 12-05, ARP-8 / LC-11)
		{ "Extra2DFriction", parseFrictionPerSec, nullptr, offsetof(LocomotorTemplate, m_extra2DFriction) },
		{ "SpeedLimitZ", INI::parseVelocityReal, nullptr, offsetof(LocomotorTemplate, m_speedLimitZ) },
		{ "MaxThrustAngle", INI::parseAngleReal, nullptr, offsetof(LocomotorTemplate, m_maxThrustAngle) },		// yes, angle, not angular-vel
		{ "ZAxisBehavior", INI::parseIndexList, TheLocomotorBehaviorZNames, offsetof(LocomotorTemplate, m_behaviorZ) },
		{ "Appearance", INI::parseIndexList, TheLocomotorAppearanceNames, offsetof(LocomotorTemplate, m_appearance) },		\
		{ "GroupMovementPriority", INI::parseIndexList, TheLocomotorPriorityNames, offsetof(LocomotorTemplate, m_movePriority) },		\

		{ "AccelerationPitchLimit", INI::parseAngleReal, nullptr, offsetof(LocomotorTemplate, m_accelPitchLimit) },
		{ "DecelerationPitchLimit", INI::parseAngleReal, nullptr, offsetof(LocomotorTemplate, m_decelPitchLimit) }, // Added in Zero Hour
		{ "BounceAmount", INI::parseAngularVelocityReal, nullptr, offsetof(LocomotorTemplate, m_bounceKick) },
		{ "PitchStiffness", INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_pitchStiffness) },
		{ "RollStiffness", INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_rollStiffness) },
		{ "PitchDamping", INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_pitchDamping) },
		{ "RollDamping", INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_rollDamping) },
		{ "ThrustRoll", INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_thrustRoll) },
		{ "ThrustWobbleRate",	INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_wobbleRate) },
		{ "ThrustMinWobble",	INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_minWobble) },
		{ "ThrustMaxWobble",	INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_maxWobble) },
		{ "PitchInDirectionOfZVelFactor", INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_pitchByZVelCoef) },
		{ "ForwardVelocityPitchFactor", INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_forwardVelCoef) },
		{ "LateralVelocityRollFactor", INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_lateralVelCoef) },
		{ "ForwardAccelerationPitchFactor", INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_forwardAccelCoef) },
		{ "LateralAccelerationRollFactor", INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_lateralAccelCoef) },
		{ "UniformAxialDamping", INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_uniformAxialDamping) },
		{ "TurnPivotOffset", INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_turnPivotOffset) },
		{ "Apply2DFrictionWhenAirborne", INI::parseBool, nullptr, offsetof(LocomotorTemplate, m_apply2DFrictionWhenAirborne) },
		{ "DownhillOnly", INI::parseBool, nullptr, offsetof(LocomotorTemplate, m_downhillOnly) },
		{ "AllowAirborneMotiveForce", INI::parseBool, nullptr, offsetof(LocomotorTemplate, m_allowMotiveForceWhileAirborne) },
		{ "LocomotorWorksWhenDead", INI::parseBool, nullptr, offsetof(LocomotorTemplate, m_locomotorWorksWhenDead) },
		{ "RA3LocomotorWorksWhenDead", INI::parseBool, nullptr, offsetof(LocomotorTemplate, m_ra3LocomotorWorksWhenDead) },	// (E153 12-05, LC-5)
		{ "AirborneTargetingHeight", INI::parseInt, nullptr, offsetof( LocomotorTemplate, m_airborneTargetingHeight ) },
		{ "StickToGround",				INI::parseBool,			nullptr,	offsetof(LocomotorTemplate, m_stickToGround) },
		{ "CanMoveBackwards",				INI::parseBool,			nullptr,	offsetof(LocomotorTemplate, m_canMoveBackward) },
		{ "RA3CanReverseMove",			INI::parseBool,			nullptr,	offsetof(LocomotorTemplate, m_ra3CanReverseMove) },
		{ "RA3ReverseMoveSpeed",		INI::parsePercentToReal,	nullptr,	offsetof(LocomotorTemplate, m_ra3ReverseMoveSpeed) },
		{ "RA3TurnSlowdown",				INI::parseBool,			nullptr,	offsetof(LocomotorTemplate, m_ra3TurnSlowdown) },
		{ "RA3WaterTransitionFX",		INI::parseFXList,		nullptr,	offsetof(LocomotorTemplate, m_ra3WaterTransitionFX) },
		{ "RA3ClampToPathTangent",	INI::parseBool,			nullptr,	offsetof(LocomotorTemplate, m_ra3ClampToPathTangent) },
		{ "RA3ReorientAtStart",			INI::parseBool,			nullptr,	offsetof(LocomotorTemplate, m_ra3ReorientAtStart) },
		{ "RA3FastTurnRadius",			INI::parseReal,			nullptr,	offsetof(LocomotorTemplate, m_ra3FastTurnRadius) },
		{ "RA3Surfaces",				INI::parseUnsignedInt,	nullptr,	offsetof(LocomotorTemplate, m_ra3Surfaces) },	// (e7_surf)
		// OpenCNC (rules 4, M0): Red Alert 3's own values for the new mover (read by nothing yet)
		{ "RA3SlowTurnRadius",			INI::parseReal,			nullptr,	offsetof(LocomotorTemplate, m_ra3SlowTurnRadius) },
		{ "RA3MinRandomTurnRadiusScale",	INI::parseReal,	nullptr,	offsetof(LocomotorTemplate, m_ra3MinRandomTurnRadiusScale) },
		{ "RA3MaxRandomTurnRadiusScale",	INI::parseReal,	nullptr,	offsetof(LocomotorTemplate, m_ra3MaxRandomTurnRadiusScale) },
		{ "RA3MaxTurnWithoutReform",	INI::parseReal,			nullptr,	offsetof(LocomotorTemplate, m_ra3MaxTurnWithoutReform) },
		{ "RA3TurnThresholdHS",			INI::parseReal,			nullptr,	offsetof(LocomotorTemplate, m_ra3TurnThresholdHS) },
		{ "RA3MinSpeed",						INI::parseReal,			nullptr,	offsetof(LocomotorTemplate, m_ra3MinSpeed) },
		{ "RA3AccelerationSeconds",	INI::parseReal,			nullptr,	offsetof(LocomotorTemplate, m_ra3AccelerationSeconds) },
		{ "RA3BrakingSeconds",			INI::parseReal,			nullptr,	offsetof(LocomotorTemplate, m_ra3BrakingSeconds) },
		{ "RA3TurnWhileMoving",			INI::parseBool,			nullptr,	offsetof(LocomotorTemplate, m_ra3TurnWhileMoving) },
		{ "RA3Appearance",					INI::parseIndexList,	TheRA3LocomotorAppearanceNames,	offsetof(LocomotorTemplate, m_ra3Appearance) },
		{ "RA3AttackPathStartRunDistance",	INI::parseReal,	nullptr,	offsetof(LocomotorTemplate, m_ra3AttackPathStartRunDistance) },
		// OpenCNC (rules 4, M2): the rest of Red Alert 3's own values for the new mover (RA3Mover)
		{ "RA3BehaviorZ",						INI::parseIndexList,	TheRA3LocoZNames,	offsetof(LocomotorTemplate, m_ra3BehaviorZ) },
		{ "RA3CanMoveBackward",			INI::parseBool,			nullptr,	offsetof(LocomotorTemplate, m_ra3CanMoveBackward) },
		{ "RA3ReorientIfTurnTooSharp",	INI::parseBool,		nullptr,	offsetof(LocomotorTemplate, m_ra3ReorientIfTurnTooSharp) },
		{ "RA3ClampOrientationToPathTangent",	INI::parseBool,	nullptr,	offsetof(LocomotorTemplate, m_ra3ClampOrientationToPathTangent) },
		{ "RA3TurnTimeSeconds",			INI::parseReal,			nullptr,	offsetof(LocomotorTemplate, m_ra3TurnTimeSeconds) },
		{ "RA3TurnTimeDamagedSeconds",	INI::parseReal,		nullptr,	offsetof(LocomotorTemplate, m_ra3TurnTimeDamagedSeconds) },
		{ "RA3TurnThreshold",				INI::parseReal,			nullptr,	offsetof(LocomotorTemplate, m_ra3TurnThreshold) },
		{ "RA3TurnPivotOffset",			INI::parseReal,			nullptr,	offsetof(LocomotorTemplate, m_ra3TurnPivotOffset) },
		{ "RA3BackingUpSpeed",			INI::parseReal,			nullptr,	offsetof(LocomotorTemplate, m_ra3BackingUpSpeed) },
		{ "RA3BackingUpStopWhenTurning",	INI::parseBool,	nullptr,	offsetof(LocomotorTemplate, m_ra3BackingUpStopWhenTurning) },
		{ "RA3BackingUpDistanceMin",	INI::parseReal,			nullptr,	offsetof(LocomotorTemplate, m_ra3BackingUpDistanceMin) },
		{ "RA3BackingUpDistanceMax",	INI::parseReal,			nullptr,	offsetof(LocomotorTemplate, m_ra3BackingUpDistanceMax) },
		{ "RA3BackingUpAngle",			INI::parseReal,			nullptr,	offsetof(LocomotorTemplate, m_ra3BackingUpAngle) },
		{ "RA3AccDecTrigger",				INI::parseReal,			nullptr,	offsetof(LocomotorTemplate, m_ra3AccDecTrigger) },
		// (E181 12-06, the aircraft move package: GGC_RA3_AIR_BANK_OLD, the client's roll)
		{ "RA3LateralRollFactor",			INI::parseReal,			nullptr,	offsetof(LocomotorTemplate, m_ra3LateralRollFactor) },
		{ "RA3UniformAxialDamping",		INI::parseReal,			nullptr,	offsetof(LocomotorTemplate, m_ra3UniformAxialDamping) },
		// (E194 12-07, the playtest package: PT7-1, GGC_RA3_WATER_WHEELS_OLD, the client's pose)
		{ "RA3UseTerrainSmoothing",		INI::parseBool,			nullptr,	offsetof(LocomotorTemplate, m_ra3UseTerrainSmoothing) },
		{ "RA3WalkDistance",				INI::parseReal,			nullptr,	offsetof(LocomotorTemplate, m_ra3WalkDistance) },
		{ "RA3CirclingRadius",			INI::parseReal,			nullptr,	offsetof(LocomotorTemplate, m_ra3CirclingRadius) },
		{ "HasSuspension",				INI::parseBool,			nullptr,	offsetof(LocomotorTemplate, m_hasSuspension) },
		{ "FrontWheelTurnAngle", INI::parseAngleReal, nullptr, offsetof(LocomotorTemplate, m_wheelTurnAngle) },
		{ "MaximumWheelExtension", INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_maximumWheelExtension) },
		{ "MaximumWheelCompression", INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_maximumWheelCompression) },
		{ "CloseEnoughDist",				 INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_closeEnoughDist) },
		{ "CloseEnoughDist3D",			 INI::parseBool, nullptr, offsetof(LocomotorTemplate, m_isCloseEnoughDist3D) },
		{ "SlideIntoPlaceTime",		INI::parseDurationReal, nullptr, offsetof(LocomotorTemplate, m_ultraAccurateSlideIntoPlaceFactor) },
		// OpenCNC (Red Alert 3)
		{ "SeaLevelZSpeed",		INI::parseVelocityReal, nullptr, offsetof(LocomotorTemplate, m_seaLevelZSpeed) },
		{ "ResubmergeDelay",		INI::parseDurationUnsignedInt, nullptr, offsetof(LocomotorTemplate, m_resubmergeDelay) },
		{ "RA3WaterSurfaceOffset",		INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_ra3WaterSurfaceOffset) },
		{ "RA3SmoothZ",		INI::parseBool, nullptr, offsetof(LocomotorTemplate, m_ra3SmoothZ) },
		{ "RA3StandsOnWater",		INI::parseBool, nullptr, offsetof(LocomotorTemplate, m_ra3StandsOnWater) },
		{ "TakeOffAndLandingSpeed",		INI::parseVelocityReal, nullptr, offsetof(LocomotorTemplate, m_takeOffAndLandingSpeed) },
		{ "TakeOffAndLandingEasing",		INI::parsePercentToReal, nullptr, offsetof(LocomotorTemplate, m_takeOffAndLandingEasing) },
		{ "RA3ActiveStatus",		INI::parseAsciiStringVector, nullptr, offsetof(LocomotorTemplate, m_ra3ActiveStatus) },
		{ "RA3ActiveModelConditions",		ModelConditionFlags::parseFromINI, nullptr, offsetof(LocomotorTemplate, m_ra3ActiveModelConditions) },
		{ "RA3ActiveOverWater",		INI::parseBool, nullptr, offsetof(LocomotorTemplate, m_ra3ActiveOverWater) },	// (rules 4, MC-1 L3)
		// OpenCNC (rules 4, the locomotor package: LC-1 / LC-2 / R42C-3)
		{ "RA3AirborneTargetingHeight",		INI::parseInt, nullptr, offsetof(LocomotorTemplate, m_ra3AirborneTargetingHeight) },
		{ "RA3LocoForbiddenStatus",		INI::parseAsciiStringVector, nullptr, offsetof(LocomotorTemplate, m_ra3LocoForbiddenStatus) },
		{ "RA3ResubmergeDelaySeconds",		INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_ra3ResubmergeDelaySeconds) },
		// OpenCNC (rules 4, E210 12-08, SEA_Z744: Locomotor::ra3SeaStep) a SEA_LEVEL_SMOOTH_Z locomotor's own step (the import's ra3SeaStepLines)
		{ "RA3SeaStepSpeed",		INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_ra3SeaStepSpeed) },
		{ "RA3SeaStepSlowDownDelta",		INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_ra3SeaStepDelta) },
		{ "RA3SeaStepSlowDownTime",		INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_ra3SeaStepTime) },
		{ "RA3SeaStepEasing",		INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_ra3SeaStepEasing) },
		{ "RA3SeaHeightDamping",		INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_ra3SeaDamping) },
		{ "RA3SeaMinZ",		INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_ra3SeaMinZ) },

		{ "WanderWidthFactor", INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_wanderWidthFactor) },
		{ "WanderLengthFactor",				 INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_wanderLengthFactor) },
		{ "WanderAboutPointRadius",				 INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_wanderAboutPointRadius) },

		{ "RudderCorrectionDegree",		 INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_rudderCorrectionDegree) }, // Added in Zero Hour
		{ "RudderCorrectionRate",			 INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_rudderCorrectionRate) }, // Added in Zero Hour
		{ "ElevatorCorrectionDegree",	 INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_elevatorCorrectionDegree) }, // Added in Zero Hour
		{ "ElevatorCorrectionRate",		 INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_elevatorCorrectionRate) }, // Added in Zero Hour
		{ "RA3AeleronCorrectionDegree",	INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_ra3AeleronCorrectionDegree) },
		{ "RA3AeleronCorrectionRate",	INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_ra3AeleronCorrectionRate) },
		{ "RA3DontNegateDecelPitch",	INI::parseBool, nullptr, offsetof(LocomotorTemplate, m_ra3DontNegateDecelPitch) },
		{ "RA3BounceKickTerrainMap",	LocomotorTemplate::parseRA3BounceKickTerrainMap, nullptr, 0 },
		{ "RA3LookAheadMult",			INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_ra3LookAheadMult) },
		{ "RA3AbsoluteMinHeightWorldSpace",	INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_ra3AbsoluteMinHeightWorldSpace) },
		{ "RA3SpeedBasedHeightOffset",	INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_ra3SpeedBasedHeightOffset) },
		{ "RA3PreferredAttackHeight",	INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_ra3PreferredAttackHeight) },
		{ "RA3PreferredHeightPitchingEpsilon",	INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_ra3PreferredHeightPitchingEpsilon) },
		{ "RA3BrakeBeforeReorienting",	INI::parseBool, nullptr, offsetof(LocomotorTemplate, m_ra3BrakeBeforeReorienting) },
		{ "RA3IgnoreLowSpeedAngleMultiplier",	INI::parseBool, nullptr, offsetof(LocomotorTemplate, m_ra3IgnoreLowSpeedAngleMultiplier) },
		{ "RA3JetNoCircleWhileUsingSpecialPower",	INI::parseBool, nullptr, offsetof(LocomotorTemplate, m_ra3JetNoCircleWhileUsingSpecialPower) },
		{ "RA3AttackPathClimbDistance",	INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_ra3AttackPathClimbDistance) },
		{ "RA3AttackPathDiveDistanceStart",	INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_ra3AttackPathDiveDistanceStart) },
		{ "RA3AttackPathDiveDistanceEnd",	INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_ra3AttackPathDiveDistanceEnd) },
		{ nullptr, nullptr, nullptr, 0 }

	};
	return TheFieldParse;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
LocomotorStore::LocomotorStore()
{
}

//-------------------------------------------------------------------------------------------------
LocomotorStore::~LocomotorStore()
{
	// delete all the templates, then clear out the table.
	LocomotorTemplateMap::iterator it;
	for (it = m_locomotorTemplates.begin(); it != m_locomotorTemplates.end(); ++it) {
		deleteInstance(it->second);
	}

	m_locomotorTemplates.clear();
}

//-------------------------------------------------------------------------------------------------
LocomotorTemplate* LocomotorStore::findLocomotorTemplate(NameKeyType namekey)
{
	if (namekey == NAMEKEY_INVALID)
		return nullptr;

  LocomotorTemplateMap::iterator it = m_locomotorTemplates.find(namekey);
  if (it == m_locomotorTemplates.end())
		return nullptr;
	else
		return (*it).second;
}

//-------------------------------------------------------------------------------------------------
const LocomotorTemplate* LocomotorStore::findLocomotorTemplate(NameKeyType namekey) const
{
	if (namekey == NAMEKEY_INVALID)
		return nullptr;

  LocomotorTemplateMap::const_iterator it = m_locomotorTemplates.find(namekey);
  if (it == m_locomotorTemplates.end())
	{
		return nullptr;
	}
	else
	{
		return (*it).second;
	}
}

//-------------------------------------------------------------------------------------------------
void LocomotorStore::update()
{
}

//-------------------------------------------------------------------------------------------------
void LocomotorStore::reset()
{
	// cleanup overrides.
	LocomotorTemplateMap::iterator it;
	for (it = m_locomotorTemplates.begin(); it != m_locomotorTemplates.end(); ) {
		Overridable *locoTemp = it->second->deleteOverrides();
		if (!locoTemp)
		{
			m_locomotorTemplates.erase(it);
		}
		else
		{
			++it;
		}
	}
}

//-------------------------------------------------------------------------------------------------
LocomotorTemplate *LocomotorStore::newOverride( LocomotorTemplate *locoTemplate )
{
	if (locoTemplate == nullptr)
		return nullptr;

	// allocate new template
	LocomotorTemplate *newTemplate = newInstance(LocomotorTemplate);

	// copy data from final override to 'newTemplate' as a set of initial default values
	*newTemplate = *locoTemplate;
	locoTemplate->setNextOverride(newTemplate);

	newTemplate->markAsOverride();

	// return the newly created override for us to set values with etc
	return newTemplate;

}

//-------------------------------------------------------------------------------------------------
/*static*/ void LocomotorStore::parseLocomotorTemplateDefinition(INI* ini)
{
	if (!TheLocomotorStore)
		throw INI_INVALID_DATA;

	Bool isOverride = false;
	// read the Locomotor name
	const char* token = ini->getNextToken();
	NameKeyType namekey = NAMEKEY(token);

	LocomotorTemplate *loco = TheLocomotorStore->findLocomotorTemplate(namekey);
	if (loco) {
		if (ini->getLoadType() == INI_LOAD_CREATE_OVERRIDES) {
			loco = TheLocomotorStore->newOverride((LocomotorTemplate*) loco->friend_getFinalOverride());
		}
		isOverride = true;
	} else {
		loco = newInstance(LocomotorTemplate);
		if (ini->getLoadType() == INI_LOAD_CREATE_OVERRIDES) {
			loco->markAsOverride();
		}
	}

	loco->friend_setName(token);
	ini->initFromINI(loco, loco->getFieldParse());
	loco->validate();

	// if this is an override, then we want the pointer on the existing named locomotor to point us
	// to the override, so don't add it to the map.
	if (!isOverride)
		TheLocomotorStore->m_locomotorTemplates[namekey] = loco;
}

//-------------------------------------------------------------------------------------------------
/*static*/ void INI::parseLocomotorTemplateDefinition( INI* ini )
{
	LocomotorStore::parseLocomotorTemplateDefinition(ini);
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------

//-------------------------------------------------------------------------------------------------

//-------------------------------------------------------------------------------------------------
/// OpenCNC (rules 4, E131 2026-12-01, SP8 / R44A-5 of claude_docs/r44_result_A.md 2 (d)): Red Alert 3's locomotors draw nothing
/// when made (t44s E3: t22d-2's two power plant cores, made at f87 / f249, draw their objects' only till they unfold; ours
/// drew three a locomotor, six a core). GGC_RA3_LOCO_DRAWS_OLD=1: the three draws as before
static Bool ra3LocoNoDraws()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_LOCO_DRAWS_OLD");
	return Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
Locomotor::Locomotor(const LocomotorTemplate* tmpl)
{
	m_template = tmpl;
	m_brakingFactor = 1.0f;
	m_maxLift = BIGNUM;
	m_maxSpeed = BIGNUM;
	m_speedMultiplier = 1.0f;
	m_ra3SpeedCap = -1.0f;
	m_maxAccel = BIGNUM;
	m_maxBraking = BIGNUM;
	m_maxTurnRate = BIGNUM;
	m_flags = 0;
	m_closeEnoughDist = m_template->m_closeEnoughDist;
	setFlag(IS_CLOSE_ENOUGH_DIST_3D, m_template->m_isCloseEnoughDist3D);
#ifdef CIRCLE_FOR_LANDING
	m_circleThresh = 0.0f;
#endif
	m_preferredHeight = m_template->m_preferredHeight;
	m_preferredHeightDamping = m_template->m_preferredHeightDamping;

	// OpenCNC (rules 4, E131 12-01, SP8): no draws (ra3LocoNoDraws above): no wander offset, the step at its mean, not
	// increasing (STAND-IN: the values only steer Generals' wander)
	if (ra3LocoNoDraws())
	{
		m_angleOffset = 0.0f;
		m_offsetIncrement = (PI/40) * (1.0f/m_template->m_wanderLengthFactor);
	}
	else
	{
		m_angleOffset = GameLogicRandomValueReal(-PI/6, PI/6);
		m_offsetIncrement = (PI/40) * (GameLogicRandomValueReal(0.8f, 1.2f)/m_template->m_wanderLengthFactor);
		setFlag(OFFSET_INCREASING, GameLogicRandomValue(0,1));
	}
	m_donutTimer = TheGameLogic->getFrame()+DONUT_TIME_DELAY_SECONDS*LOGICFRAMES_PER_SECOND;
	m_ra3WaterSide = -1;
}

//-------------------------------------------------------------------------------------------------
Locomotor::Locomotor(const Locomotor& that)
{
	m_angleOffset = 0.0f;
	m_maintainPos.zero();
	m_template = that.m_template;
	m_brakingFactor = that.m_brakingFactor;
	m_maxLift = that.m_maxLift;
	m_maxSpeed = that.m_maxSpeed;
	m_speedMultiplier = that.m_speedMultiplier;
	m_ra3SpeedCap = that.m_ra3SpeedCap;
	m_ra3SpeedFrom = that.m_ra3SpeedFrom;
	m_maxAccel = that.m_maxAccel;
	m_maxBraking = that.m_maxBraking;
	m_maxTurnRate = that.m_maxTurnRate;
	m_flags = that.m_flags;
	m_closeEnoughDist = that.m_closeEnoughDist;
#ifdef CIRCLE_FOR_LANDING
	m_circleThresh = that.m_circleThresh;
#endif
	m_preferredHeight = that.m_preferredHeight;
	m_preferredHeightDamping = that.m_preferredHeightDamping;
	m_angleOffset = that.m_angleOffset;
	m_offsetIncrement = that.m_offsetIncrement;
	m_ra3WaterSide = that.m_ra3WaterSide;
	m_ra3ResubmergeUntil = that.m_ra3ResubmergeUntil;	// (rules 4, R42C-3)
}

//-------------------------------------------------------------------------------------------------
Locomotor& Locomotor::operator=(const Locomotor& that)
{
	if (this != &that)
	{
		m_template = that.m_template;
		m_brakingFactor = that.m_brakingFactor;
		m_maxLift = that.m_maxLift;
		m_maxSpeed = that.m_maxSpeed;
		m_speedMultiplier = that.m_speedMultiplier;
		m_ra3SpeedCap = that.m_ra3SpeedCap;
		m_ra3SpeedFrom = that.m_ra3SpeedFrom;
		m_maxAccel = that.m_maxAccel;
		m_maxBraking = that.m_maxBraking;
		m_maxTurnRate = that.m_maxTurnRate;
		m_flags = that.m_flags;
		m_closeEnoughDist = that.m_closeEnoughDist;
#ifdef CIRCLE_FOR_LANDING
		m_circleThresh = that.m_circleThresh;
#endif
		m_preferredHeight = that.m_preferredHeight;
		m_preferredHeightDamping = that.m_preferredHeightDamping;
		m_ra3WaterSide = that.m_ra3WaterSide;
		m_ra3ResubmergeUntil = that.m_ra3ResubmergeUntil;	// (rules 4, R42C-3)
		m_ra3SpeedHeightOffset = that.m_ra3SpeedHeightOffset;
		m_ra3AttackHeightState = that.m_ra3AttackHeightState;
	}
	return *this;
}

/*static*/ void LocomotorTemplate::parseRA3BounceKickTerrainMap(INI* ini, void *instance, void * /*store*/, const void* /*userData*/)
{
	LocomotorTemplate *self = static_cast<LocomotorTemplate *>(instance);
	self->m_ra3BounceKickTerrainMap.clear();
	for (const char *tok = ini->getNextTokenOrNull(); tok != nullptr; tok = ini->getNextTokenOrNull())
	{
		const char *colon = strchr(tok, ':');
		if (colon == nullptr)
			continue;
		RA3BounceKickTerrainEntry e;
		e.terrainClass = atoi(tok);
		e.multiplier = (Real)atof(colon + 1);
		self->m_ra3BounceKickTerrainMap.push_back(e);
	}
}

Real LocomotorTemplate::getRA3BounceKickTerrainMult(Int terrainClass) const
{
	for (size_t i = 0; i < m_ra3BounceKickTerrainMap.size(); ++i)
		if (m_ra3BounceKickTerrainMap[i].terrainClass == terrainClass)
			return m_ra3BounceKickTerrainMap[i].multiplier;
	return 1.0f;
}

Bool Locomotor::ra3LocoXsdOn(const Object *obj)
{
	if (!Pathfinder::ra3Rules4Game())
		return FALSE;
	if (GGC_LOGIC_ENV("GGC_RA3_LOCO_XSD_OLD") && GGC_LOGIC_ENV("GGC_RA3_LOCO_XSD_OLD")[0] == '1')
		return FALSE;
	const Bool isRau = (obj != nullptr && obj->getTemplate() != nullptr)
		? (SageAssetManager::gameForEngineName(obj->getTemplate()->getName().str()) == Sage::Game::Uprising)
		: Sage::isUprisingData();
	if (isRau &&
		((GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD") && GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD")[0] == '1') ||
		 (GGC_LOGIC_ENV("GGC_RAU_LOCOMOTOR_OLD") && GGC_LOGIC_ENV("GGC_RAU_LOCOMOTOR_OLD")[0] == '1')))
		return FALSE;
	return TRUE;
}

Real Locomotor::getRA3BounceKickTerrainMult(const Coord3D *pos) const
{
	if (pos == nullptr || m_template->m_ra3BounceKickTerrainMap.empty() || TheTerrainVisual == nullptr)
		return 1.0f;
	TerrainType *tile = TheTerrainVisual->getTerrainTile(pos->x, pos->y);
	if (tile == nullptr)
		return 1.0f;
	Int ra3Cls = 0;
	switch (tile->getClass())
	{
	case TERRAIN_DIRT: ra3Cls = 2; break;
	case TERRAIN_CLIFF: ra3Cls = 3; break;
	case TERRAIN_GRASS:
	case TERRAIN_COBBLESTONE_GRASS:
	case TERRAIN_ACCENT_GRASS:
	case TERRAIN_FIELD: ra3Cls = 4; break;
	case TERRAIN_ROCK:
	case TERRAIN_ACCENT_ROCK:
	case TERRAIN_RUGGED_MOUNTAIN: ra3Cls = 5; break;
	case TERRAIN_ASPHALT:
	case TERRAIN_CONCRETE:
	case TERRAIN_RESIDENTIAL:
	case TERRAIN_URBAN: ra3Cls = 6; break;
	case TERRAIN_SAND:
	case TERRAIN_ACCENT_SAND:
	case TERRAIN_LIVE_DESERT:
	case TERRAIN_DRY_DESERT:
	case TERRAIN_TROPICAL_BEACH:
	case TERRAIN_BEACH_PARK:
	case TERRAIN_DESERT_1:
	case TERRAIN_DESERT_2:
	case TERRAIN_DESERT_3: ra3Cls = 8; break;
	case TERRAIN_SNOW_1:
	case TERRAIN_SNOW_2:
	case TERRAIN_SNOW_3:
	case TERRAIN_RUGGED_SNOW:
	case TERRAIN_FLAT_SNOW: ra3Cls = 10; break;
	default: ra3Cls = 1; break;
	}
	return m_template->getRA3BounceKickTerrainMult(ra3Cls);
}

//-------------------------------------------------------------------------------------------------
Locomotor::~Locomotor()
{
	ra3HoldLeave();	// OpenCNC (rules 4, T22A-4: 787F60 / 787FB0 -> 75BEF0) out of its hold table
}

// ------------------------------------------------------------------------------------------------
/** CRC */
// ------------------------------------------------------------------------------------------------
void Locomotor::crc( Xfer *xfer )
{

}

// ------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
// ------------------------------------------------------------------------------------------------
void Locomotor::xfer( Xfer *xfer )
{
	// version
	// 3: (rules 4, R42C-3) the ResubmergeDelay lock (m_ra3ResubmergeUntil); the CRC has none of this (crc: nothing)
	const XferVersion currentVersion = 3;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	if (version>=2) {
		xfer->xferUnsignedInt(&m_donutTimer);
	}

	xfer->xferCoord3D(&m_maintainPos);
	xfer->xferReal(&m_brakingFactor);
	xfer->xferReal(&m_maxLift);
	xfer->xferReal(&m_maxSpeed);
	xfer->xferReal(&m_maxAccel);
	xfer->xferReal(&m_maxBraking);
	xfer->xferReal(&m_maxTurnRate);
	xfer->xferReal(&m_closeEnoughDist);
#ifdef CIRCLE_FOR_LANDING
	DEBUG_CRASH(("not supported, must fix me"));
#endif
	xfer->xferUnsignedInt(&m_flags);
	xfer->xferReal(&m_preferredHeight);
	xfer->xferReal(&m_preferredHeightDamping);
	xfer->xferReal(&m_angleOffset);
	xfer->xferReal(&m_offsetIncrement);
	if (version >= 3)
		xfer->xferUnsignedInt(&m_ra3ResubmergeUntil);

}

// ------------------------------------------------------------------------------------------------
/** Load post process */
// ------------------------------------------------------------------------------------------------
void Locomotor::loadPostProcess()
{

}

//-------------------------------------------------------------------------------------------------
void Locomotor::startMove()
{
	// Reset the donut timer.
	m_donutTimer = TheGameLogic->getFrame()+DONUT_TIME_DELAY_SECONDS*LOGICFRAMES_PER_SECOND;
	// OpenCNC (S3-3): Red Alert 3's move machine turns to its path before it moves on it (RotateToPath)
	if (m_template->m_ra3ReorientAtStart)
		m_ra3StartTurn = TRUE;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (S3-3, IDA round 13 13.2.1): Red Alert 3's RotateToPath, as a move starts (StartMove, its path, then this,
	then MoveOnPath), for a locomotor with ReorientIfTurnTooSharp and SlowTurnRadius 0 that does not fly
	(RA3ReorientAtStart): within 9 degrees of its path it takes the heading at once and moves on this frame; else it
	turns on the spot at its turn rate (braking meanwhile) until it faces it, and moves from the next frame. TRUE: it
	turned on the spot this frame (nothing else moves it). skip: not now (backing up, in the air): no turn at all. */
Bool Locomotor::ra3StartTurn(Object* obj, PhysicsBehavior *physics, const Coord3D& goalPos, Bool skip)
{
	const Real dx = goalPos.x - obj->getPosition()->x;
	const Real dy = goalPos.y - obj->getPosition()->y;
	if (skip || (fabs(dx) < 0.1f && fabs(dy) < 0.1f))
	{
		m_ra3StartTurn = FALSE;
		return FALSE;
	}
	const Real rel = stdAngleDiff(DETMATH_atan2(dy, dx), obj->getOrientation());
	if (fabs(rel) < PI / 20.0f)
	{
		obj->setOrientation(normalizeAngle(obj->getOrientation() + rel));
		m_ra3StartTurn = FALSE;
		return FALSE;
	}
	const Real speed = physics->getForwardSpeed2D();
	const Real braking = getBraking();
	physics->scrubVelocity2D(speed > braking ? speed - braking : 0.0f);
	const PhysicsTurningType turning = rotateTowardsPosition(obj, goalPos);
	physics->setTurning(turning);
	if (turning == TURN_NONE)
		m_ra3StartTurn = FALSE;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (IDA round 17, 17.3.2.1, E1: 7D7BA0 -> 7D02A0 -> 79C870, 777DC0, 78D6C0; round 15, 15.4.1; test10, test11b D1):
	a Red Alert 3 winged locomotor moves on a curve of its turning radius (6AD3A0), picked when the path is built (each new
	path, each path again): FastTurnRadius when its speed then is above a quarter of its top speed (with the Loc36 cap;
	strictly), else SlowTurnRadius (a path from standing keeps it all along), times a scale drawn then from the logic's
	random numbers (MinRandomTurnRadiusScale to MaxRandomTurnRadiusScale; none drawn, the Max, when Max <= Min). Its heading
	follows the curve, at most at its TurnRate (6FAA90: 2 pi / ceil(15 TurnTimeSeconds) a frame, TurnTimeDamaged when
	damaged). So its turn rate here is its speed over the radius, at most its TurnRate: the Vampire tank's drone (radius
	75, 150 a second) turned at about 100 degrees a second (test11b: 14 of its 20 attack turns 68-82 across, the rest
	46-60, both ways), not at its TurnRate's 180 (a radius of 48). The original also multiplies both radii by the attribute
	modifier 33 (COLLISION_GEOMETRY_SIZE_MULT) and divides TurnTime by it: we have no such modifier, left out. MinSpeed only
	counts for its braking there (no speed floor), MinTurnSpeed is not read: neither is used here. Not its circling with
	nothing to do (maintainCurrentPositionWings: CirclingRadius, at CirclingSpeed). GGC_RA3_WINGS_RADIUS_OLD=1: its
	TurnRate, as before */
//-------------------------------------------------------------------------------------------------
static Bool ra3WingsRadiusOn(const Locomotor *loco)
{
	const Bool old = GGC_LOGIC_ENV("GGC_RA3_WINGS_RADIUS_OLD") && GGC_LOGIC_ENV("GGC_RA3_WINGS_RADIUS_OLD")[0] == '1';
	return !old && TheGlobalData->m_ra3Only && loco->getAppearance() == LOCO_WINGS &&
	       loco->getLocomotorTemplate()->getRA3FastTurnRadius() > 0.0f;
}

//-------------------------------------------------------------------------------------------------
Real Locomotor::ra3WingsTurnRadius(const Object* obj, Real speed) const
{
	if (!ra3WingsRadiusOn(this) || obj == nullptr || speed <= 0.01f)
		return 0.0f;
	if (m_ra3WingsRadius >= 0.0f)
		return m_ra3WingsRadius;
	const Real top = getMaxSpeedForCondition(obj->getBodyModule() ? obj->getBodyModule()->getDamageState() : BODY_PRISTINE);
	Real base = speed > 0.25f * top ? m_template->m_ra3FastTurnRadius : m_template->m_ra3SlowTurnRadius;
	if (ra3LocoXsdOn(obj))
	{
		Real sizeScale = 1.0f;
		if (const RA3AttributeModifierPool *pool = obj->getRA3AttributeModifierPool())
			pool->fold(RA3AttributeModifierPool::COLLISION_GEOMETRY_SIZE_MULT, sizeScale);
		base *= sizeScale;
	}
	return base;
}

//-------------------------------------------------------------------------------------------------
void Locomotor::ra3NewPath(Object* obj, Path* path)
{
	// OpenCNC (round 17, E1: 6AD3A0) a winged one's turning radius, picked with its scale as its path is built (each new
	// path and each path again): Fast above a quarter of its top speed now (strictly), else Slow; the scale one draw (as
	// RA3MoverGameEnv::randomTurnRadiusScale: none, the Max, when Max <= Min: the Vampire tank's drone's 1 and 1)
	if (obj && ra3WingsRadiusOn(this))
	{
		const Real speed = obj->getPhysics() ? obj->getPhysics()->getForwardSpeed2D() : 0.0f;
		const Real top = getMaxSpeedForCondition(obj->getBodyModule() ? obj->getBodyModule()->getDamageState() : BODY_PRISTINE);
		Real base = speed > 0.25f * top ? m_template->m_ra3FastTurnRadius : m_template->m_ra3SlowTurnRadius;
		if (ra3LocoXsdOn(obj))
		{
			Real sizeScale = 1.0f;
			if (const RA3AttributeModifierPool *pool = obj->getRA3AttributeModifierPool())
				pool->fold(RA3AttributeModifierPool::COLLISION_GEOMETRY_SIZE_MULT, sizeScale);
			base *= sizeScale;
		}
		const Real scale = GameLogicRandomValueReal(m_template->m_ra3MinRandomTurnRadiusScale, m_template->m_ra3MaxRandomTurnRadiusScale);
		m_ra3WingsRadius = base * scale;
		static const Int wingsLog = getenv("GGC_RA3_WINGS_LOG") ? atoi(getenv("GGC_RA3_WINGS_LOG")) : 0;
		if (wingsLog && (wingsLog == 1 || wingsLog == (Int)obj->getID()))
			fprintf(stderr, "[ra3wings] frame %u id %u %s new path: speed %.1f of %.1f, %s radius %.1f, scale %.3f (%.2f-%.2f)\n",
				TheGameLogic->getFrame(), (unsigned)obj->getID(), obj->getTemplate()->getName().str(), speed * LOGICFRAMES_PER_SECOND,
				top * LOGICFRAMES_PER_SECOND, speed > 0.25f * top ? "fast" : "slow", m_ra3WingsRadius, scale,
				m_template->m_ra3MinRandomTurnRadiusScale, m_template->m_ra3MaxRandomTurnRadiusScale);
	}
	// OpenCNC (rules 4, M2): Red Alert 3's new mover (RA3Mover::handles) makes the path its curve (6AD3A0); the stop below
	// (MOVE14) is the old mover's
	if (RA3Mover::handles(obj, this))
	{
		if (RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(obj))
			ai->ra3MoverNewPath(path);
		return;
	}
	const Bool old = GGC_LOGIC_ENV("GGC_RA3_MOVE14_OLD") && GGC_LOGIC_ENV("GGC_RA3_MOVE14_OLD")[0] == '1';
	if (old || !m_template->m_ra3ReorientAtStart || !path || !obj || !obj->getPhysics() || !path->getFirstNode())
		return;
	PhysicsBehavior *physics = obj->getPhysics();
	const Real speed = physics->getForwardSpeed2D();
	if (speed <= 0.0f)
		return;	// (standing: nothing to stop)
	const Real top = getMaxSpeedForCondition(obj->getBodyModule() ? obj->getBodyModule()->getDamageState() : BODY_PRISTINE);
	if (speed > 0.25f * top && m_template->m_ra3FastTurnRadius > 0.0f)
		return;	// a curve of FastTurnRadius
	// the path a step ahead: along its first leg (it starts where the object is)
	PathNode *first = path->getFirstNode();
	const PathNode *next = first->getNextOptimized();
	if (!next)
		return;
	const Real dx = next->getPosition()->x - obj->getPosition()->x;
	const Real dy = next->getPosition()->y - obj->getPosition()->y;
	if (dx * dx + dy * dy < 0.01f)
		return;
	const Real off = stdAngleDiff(DETMATH_atan2(dy, dx), obj->getOrientation());
	if (fabs(off) > PI / 4.0f)
		physics->scrubVelocity2D(0.0f);
}

//-------------------------------------------------------------------------------------------------
Real Locomotor::getMaxSpeedForCondition(BodyDamageType condition) const
{
	// (OpenCNC, rules 4 M3) 777A40: within the speed cap Red Alert 3's pushing set (Loc36)
	Real speed = getRA3TopSpeed(condition);
	if (m_ra3SpeedCap != -1.0f && speed > m_ra3SpeedCap)
		speed = m_ra3SpeedCap;
	return speed;
}

//-------------------------------------------------------------------------------------------------
Real Locomotor::getRA3TopSpeed(BodyDamageType condition) const
{
	Real speed;

	if( IS_CONDITION_BETTER( condition, TheGlobalData->m_movementPenaltyDamageState ) )
		speed = m_template->getActualMaxSpeed();
	else
		speed = m_template->getActualMaxSpeedDamaged();

	// OpenCNC (rules 4, E92 11-30, AM-5; R42B-4: 75C8C0, E1) the original's order: within the override first, then times the
	// object's SPEED fold read now (RA3AttributeModifierPool::fold; no least speed: 0 stands). STAND-IN: the old mover's steps
	// divide by no top speed (the thrust's own 0.01 floor), the new mover's (RA3MoverPath) do as the original's.
	// GGC_RA3_ATTRMOD_ZERO_OLD=1: the multiplier the pool pushed (no less than 1 %), then the override, as before
	if (RA3AttributeModifierPool::zeroOn())
	{
		const Real cap = getMaxSpeedOverride();
		if (speed > cap)
			speed = cap;
		if (m_ra3SpeedFrom != INVALID_ID)
			if (const RA3AttributeModifierPool *pool = RA3AttributeModifierPool::of(TheGameLogic->findObjectByID(m_ra3SpeedFrom)))
			{
				Real fold = 1.0f;
				if (pool->fold(RA3AttributeModifierPool::SPEED, fold))
					speed = fold * speed;
			}
		return speed;
	}

	// (OpenCNC) a Red Alert 3 object's SPEED attribute modifiers
	if (m_speedMultiplier != 1.0f)
		speed *= m_speedMultiplier;

	Real maxSpeed = getMaxSpeedOverride();
	if (speed > maxSpeed)
		speed = maxSpeed;

	return speed;
}

//-------------------------------------------------------------------------------------------------
Real Locomotor::getMaxSpeedOverride() const
{
	return m_template->scaleSpeed(m_maxSpeed);
}

//-------------------------------------------------------------------------------------------------
Real Locomotor::getMinSpeed() const
{
	// OpenCNC (Red Alert 3, R6.6): no least speed while it goes up or down on its pad
	if (isRA3Vertical())
		return 0.0f;
	return m_template->getActualMinSpeed();
}

//-------------------------------------------------------------------------------------------------
Bool Locomotor::isRA3Vertical() const
{
	return LogicPhysics::wingsGoVerticalOnPad(nullptr) && m_template->m_appearance == LOCO_WINGS && getFlag(ULTRA_ACCURATE);
}

//-------------------------------------------------------------------------------------------------
Real Locomotor::getMinTurnSpeed() const
{
	return m_template->getActualMinTurnSpeed();
}

//-------------------------------------------------------------------------------------------------
Real Locomotor::getMaxTurnRate(BodyDamageType condition) const
{
	Real turn;

	if( IS_CONDITION_BETTER( condition, TheGlobalData->m_movementPenaltyDamageState ) )
		turn = m_template->m_maxTurnRate;
	else
		turn = m_template->m_maxTurnRateDamaged;

	if (turn > m_maxTurnRate)
		turn = m_maxTurnRate;

	const Real TURN_FACTOR = 2;
	if (getFlag(ULTRA_ACCURATE))
		turn *= TURN_FACTOR;	// monster turning ability

	return turn;
}

//-------------------------------------------------------------------------------------------------
Real Locomotor::getMaxAcceleration(BodyDamageType condition) const
{
	Real accel;

	if( IS_CONDITION_BETTER( condition, TheGlobalData->m_movementPenaltyDamageState ) )
		accel = m_template->m_acceleration;
	else
		accel = m_template->m_accelerationDamaged;

	if (accel > m_maxAccel)
		accel = m_maxAccel;

	return accel;
}

//-------------------------------------------------------------------------------------------------
Real Locomotor::getBraking() const
{
	Real braking = m_template->m_braking;

	if (braking > m_maxBraking)
		braking = m_maxBraking;

	return braking;
}

//-------------------------------------------------------------------------------------------------
static Bool ra3KirovKinematicZOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_KIROV_KINEMATIC_Z_OLD");
	return (TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() &&
	        !(v != nullptr && v[0] == '1')) ? TRUE : FALSE;
}

Real Locomotor::getMaxLift(BodyDamageType condition) const
{
	Real lift;

	if( IS_CONDITION_BETTER( condition, TheGlobalData->m_movementPenaltyDamageState ) ||
	    (ra3KirovKinematicZOn() && (m_template->m_surfaces & LOCOMOTORSURFACE_AIR) != 0 && m_template->m_liftDamaged < m_template->m_lift) )
		lift = m_template->m_lift;
	else
		lift = m_template->m_liftDamaged;

	if (lift > m_maxLift)
		lift = m_maxLift;

	return lift;
}

//-------------------------------------------------------------------------------------------------
void Locomotor::locoUpdate_moveTowardsAngle(Object* obj, Real goalAngle)
{
	setFlag(MAINTAIN_POS_IS_VALID, false);

	if (obj == nullptr || m_template == nullptr)
		return;

	PhysicsBehavior *physics = obj->getPhysics();
	if (physics == nullptr)
	{
		if (ra3NoPhysicsMoverOn())
		{
			Coord3D desiredPos = *obj->getPosition();
			desiredPos.x += Cos(goalAngle) * 1000.0f;
			desiredPos.y += Sin(goalAngle) * 1000.0f;
			rotateTowardsPosition(obj, desiredPos);
			return;
		}
		DEBUG_CRASH(("you can only apply Locomotors to objects with Physics"));
		return;
	}

	// Skip moveTowardsAngle if physics say you're stunned
	if(physics->getIsStunned())
	{
		return;
	}

#ifdef DEBUG_OBJECT_ID_EXISTS
//	DEBUG_ASSERTLOG(obj->getID() != TheObjectIDToDebug, ("locoUpdate_moveTowardsAngle %f (%f deg), spd %f (%f)",goalAngle,goalAngle*180/PI,physics->getSpeed(),physics->getForwardSpeed2D()));
#endif

	Real minSpeed = getMinSpeed();
	if (minSpeed > 0)
	{
		// can't stay in one place; move in the desired direction at min speed.
		Coord3D desiredPos = *obj->getPosition();
		desiredPos.x += Cos(goalAngle) * minSpeed * 2;
		desiredPos.y += Sin(goalAngle) * minSpeed * 2;
		// pass a huge num for "dist to goal", so that we don't think we're nearing
		// our destination and thus slow down...
		const Real onPathDistToGoal = 99999.0f;
		Bool blocked = false;
		locoUpdate_moveTowardsPosition(obj, desiredPos, onPathDistToGoal, minSpeed, &blocked);

		// don't need to call handleBehaviorZ() here, since locoUpdate_moveTowardsPosition() will do so
		return;
	}
	else
	{
		DEBUG_ASSERTCRASH(m_template->m_appearance != LOCO_THRUST, ("THRUST should always have minspeeds!"));
		Coord3D desiredPos = *obj->getPosition();
		desiredPos.x += Cos(goalAngle) * 1000.0f;
		desiredPos.y += Sin(goalAngle) * 1000.0f;
		PhysicsTurningType rotating = rotateTowardsPosition(obj, desiredPos);
		physics->setTurning(rotating);
		handleBehaviorZ(obj, physics, *obj->getPosition());
	}

}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E247 12-13, the third cycle's group 2 no. 18 (one) TAKEOFF_FACE: R50-53 (r50_result_C 3): 1002's enter 8006A0 and
	update 8007F0 -> 7F3980 give the locomotor its points (the pad, then straight above it) and set no facing, E1; the recordings
	test16-5 / 6: the aircraft climb on their pads' facing and turn to the rally point up high; ours (E246 D1 1, E3): a MiG, an Apollo, a
	Twinblade climbing turned to 0 deg (rotateTowardsPosition toward a goal over itself: atan2(0, 0)), the Vindicator did not) TRUE: a
	game of rules 4 with GGC_RA3_TAKEOFF_FACE_OLD unset, obj in its take-off (JetAIUpdate's TAKEOFF_IN_PROGRESS) and goalPos within 1.0
	of it in XY. (E260 12-14, the 51st round's: R51-84 = R51E-17, 79CFA0 (HOVER) and 78D1D0 (the others, about its turn pivot) keep the
	facing for a goal within a 0.1 box (|dx|, |dy| <= 0.1, BE6670), E2: a goal straight over its pad is in both, the take-off's way made
	final. The 1.0 kept: the same for it; the pivot (TurnPivotOffset) not taken; the box for every move is TURN_DEADBOX's, not done.)
	GGC_RA3_TAKEOFF_FACE_LOG=1: [takeoffface] each frame it keeps a facing (prints only) */
//-------------------------------------------------------------------------------------------------
static Bool ra3TakeoffKeepsFacing(Object* obj, const Coord3D& goalPos)
{
	if (!Pathfinder::ra3Rules4Game())
		return FALSE;
	const RA3JetAIUpdate *jet = RA3JetAIUpdate::of(obj);
	if (jet == nullptr || !jet->friend_ra3TakingOff())
		return FALSE;
	const Real dx = goalPos.x - obj->getPosition()->x, dy = goalPos.y - obj->getPosition()->y;
	if (dx * dx + dy * dy > 1.0f)
		return FALSE;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_TAKEOFF_FACE_OLD");
	if (old != nullptr && old[0] == '1')
		return FALSE;
	static const Bool log = getenv("GGC_RA3_TAKEOFF_FACE_LOG") && getenv("GGC_RA3_TAKEOFF_FACE_LOG")[0] == '1';
	if (log)
		fprintf(stderr, "[takeoffface] frame %u id %u %s facing %.4f kept at z %.2f (goal %.2f %.2f %.2f)\n", TheGameLogic->getFrame(),
			(unsigned)obj->getID(), obj->getTemplate()->getName().str(), obj->getOrientation(), obj->getPosition()->z, goalPos.x, goalPos.y,
			goalPos.z);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
PhysicsTurningType Locomotor::rotateTowardsPosition(Object* obj, const Coord3D& goalPos, Real *relAngle)
{
	// OpenCNC (rules 4, E247 12-13, TAKEOFF_FACE) in its take-off, a goal straight above it does not turn it (ra3TakeoffKeepsFacing)
	if (ra3TakeoffKeepsFacing(obj, goalPos))
	{
		if (relAngle)
			*relAngle = 0.0f;
		return TURN_NONE;
	}
	BodyDamageType bdt = obj->getBodyModule()->getDamageState();
	Real turnRate = getMaxTurnRate(bdt);
	// OpenCNC (round 17, 17.3.2.1): a Red Alert 3 winged one on the move turns by its turning radius (ra3WingsTurnRadius),
	// at most at its TurnRate. Its speed over the ground, not only the forward part of it: it slides out of its turns (its
	// velocity some 25 degrees off its heading), and by its forward speed alone its path's radius came out 88, not 75
	if (m_ra3WingsMove && obj->getPhysics())
	{
		const Coord3D *vel = obj->getPhysics()->getVelocity();
		const Real speed = sqrtf(vel->x * vel->x + vel->y * vel->y);
		const Real radius = ra3WingsTurnRadius(obj, speed);
		if (radius > 0.0f && speed / radius < turnRate)
			turnRate = speed / radius;
		static const Int wingsLog = getenv("GGC_RA3_WINGS_LOG") ? atoi(getenv("GGC_RA3_WINGS_LOG")) : 0;
		if (wingsLog && (wingsLog == 1 || wingsLog == (Int)obj->getID()))
			fprintf(stderr, "[ra3wings] frame %u id %u %s at %.1f %.1f facing %.4f speed %.1f radius %.1f rate %.1f deg/s (TurnRate %.1f)\n",
				TheGameLogic->getFrame(), (unsigned)obj->getID(), obj->getTemplate()->getName().str(), obj->getPosition()->x,
				obj->getPosition()->y, obj->getOrientation(),
				speed * LOGICFRAMES_PER_SECOND, radius, turnRate * LOGICFRAMES_PER_SECOND * 180.0f / PI,
				getMaxTurnRate(bdt) * LOGICFRAMES_PER_SECOND * 180.0f / PI);
	}

	PhysicsTurningType rotating = rotateObjAroundLocoPivot(obj, goalPos, turnRate, relAngle);
	return rotating;
}

//-------------------------------------------------------------------------------------------------
void Locomotor::setPhysicsOptions(Object* obj)
{
	PhysicsBehavior *physics = obj->getPhysics();
	if (physics == nullptr)
	{
		if (ra3NoPhysicsMoveOn())
			return;
		DEBUG_CRASH(("you can only apply Locomotors to objects with Physics"));
		return;
	}

	// crank up the friction in ultra-accurate mode to increase movement precision.
	const Real EXTRA_FRIC = 0.5f;
	Real extraExtraFriction = getFlag(ULTRA_ACCURATE) ? EXTRA_FRIC : 0.0f;
	physics->setExtraFriction(m_template->m_extra2DFriction + extraExtraFriction);
	physics->setAllowAirborneFriction(getApply2DFrictionWhenAirborne());	// you'd think we wouldn't want friction in the air, but it's needed for realistic behavior.
	physics->setStickToGround(getStickToGround()); // walking guys aren't allowed to catch huge (or even small) air.
}

//-------------------------------------------------------------------------------------------------
void Locomotor::locoUpdate_moveTowardsPosition(Object* obj, const Coord3D& goalPos,
																							 Real onPathDistToGoal, Real desiredSpeed, Bool *blocked)
{
	setFlag(MAINTAIN_POS_IS_VALID, false);
	ra3HoldLeave();	// OpenCNC (rules 4, T22A-4: its next path, 7D7BA0 -> 75BEF0) out of its hold table
	if (UnitTrace::g_enabled)
		UnitTrace::locoMove(obj, goalPos, onPathDistToGoal, desiredSpeed);	// OpenCNC (T1)

	BodyDamageType bdt = obj->getBodyModule()->getDamageState();
	Real maxSpeed = getMaxSpeedForCondition(bdt);

	// sanity, we cannot use desired speed that is greater than our max speed we are capable of moving at
	if( desiredSpeed > maxSpeed )
		desiredSpeed = maxSpeed;

	Real distToStopAtMaxSpeed = (maxSpeed/getBraking()) * (maxSpeed)/2.0f;
	if (onPathDistToGoal>PATHFIND_CELL_SIZE_F && onPathDistToGoal > distToStopAtMaxSpeed)
	{
		setFlag(IS_BRAKING, false);
		m_brakingFactor = 1.0f;
	}
	PhysicsBehavior *physics = obj->getPhysics();
	if (physics == nullptr)
	{
		// OpenCNC (rules 4, E257 12-14, NOPHYS_LOCO: R51-30, the beam moves as any unit, E2 + E1; E230-BEAM-STILL) moved all the same
		if (ra3NoPhysicsMoveOn())
		{
			ra3StepWithoutPhysics(obj, goalPos, desiredSpeed);
			return;
		}
		DEBUG_CRASH(("you can only apply Locomotors to objects with Physics"));
		return;
	}

	// Skip moveTowardsPosition if physics say you're stunned
	if(physics->getIsStunned())
	{
		return;
	}

#ifdef DEBUG_OBJECT_ID_EXISTS
//	DEBUG_ASSERTLOG(obj->getID() != TheObjectIDToDebug, ("locoUpdate_moveTowardsPosition %f %f %f (dtg %f, spd %f), speed %f (%f)",goalPos.x,goalPos.y,goalPos.z,onPathDistToGoal,desiredSpeed,physics->getSpeed(),physics->getForwardSpeed2D()));
#endif

	//
	// do not allow for invalid positions that the pathfinder cannot handle ... for airborne
	// objects we don't need the pathfinder so we'll ignore this
	//
	if( BitIsSet( m_template->m_surfaces, LOCOMOTORSURFACE_AIR ) == false &&
			!TheAI->pathfinder()->validMovementTerrain(obj->getLayer(), this, obj->getPosition()) &&
			!getFlag(ALLOW_INVALID_POSITION))
	{
		// Somehow, we have gotten to an invalid location.
		if (fixInvalidPosition(obj, physics))
		{
			// the we adjusted us toward a legal position, so just return.
			return;
		}
	}

	// If the actual distance is farther, then use the actual distance so we get there.
	Real dx = goalPos.x - obj->getPosition()->x;
	Real dy = goalPos.y - obj->getPosition()->y;
	Real dz = goalPos.z - obj->getPosition()->z;
	Real dist = sqrt(dx*dx+dy*dy);
	if (dist>onPathDistToGoal)
	{
		if (!obj->isKindOf(KINDOF_PROJECTILE) && dist>2*onPathDistToGoal)
		{
			setFlag(IS_BRAKING, true);
		}
		onPathDistToGoal = dist;
	}

	Coord3D nullAccel;

	Bool treatAsAirborne = false;
	Coord3D pos = *obj->getPosition();
	Real heightAboveSurface = pos.z - TheTerrainLogic->getLayerHeight(pos.x, pos.y, obj->getLayer());
	// OpenCNC (Red Alert 3): on the sea, the height above the water: the ships float, they do not fly
	Real seaZ;
	if (getSeaLevelZ(pos.x, pos.y, &seaZ) && obj->getLayer() == LAYER_GROUND)
	{
		const Bool subMoveOld = (GGC_LOGIC_ENV("GGC_RA3_SUBMERGE_MOVE_OLD") && GGC_LOGIC_ENV("GGC_RA3_SUBMERGE_MOVE_OLD")[0] == '1') ||
			(GGC_LOGIC_ENV("GGC_RA3_SUBMARINE_MOVE_PATH_OLD") && GGC_LOGIC_ENV("GGC_RA3_SUBMARINE_MOVE_PATH_OLD")[0] == '1');
		Real waterZ = seaZ;
		if (!subMoveOld && Pathfinder::ra3Rules4Game() && TheTerrainLogic->isUnderwater(pos.x, pos.y, &waterZ) && waterZ > seaZ)
			seaZ = waterZ;
		heightAboveSurface = pos.z - (seaZ + (ra3LocoXsdOn(obj) ? m_ra3SpeedHeightOffset : 0.0f));
	}
	// (2026-11-01, the new pathfinding survey) the Mecha Tengu on water (JapanAntiInfantryVehicle_WaterLocomotor:
	// SURFACE_RELATIVE_HEIGHT 0.1 over WATER, no AIR: RA3StandsOnWater) stands on the water: measured from the sea's
	// floor it was "airborne", got no motive force and drifted (the survey's map_mp_2_feasel1: 30 seconds of drift, then
	// for good where it stopped). GGC_RA3_SURFACEREL_OLD=1: from the floor, as before
	else if (m_template->m_ra3StandsOnWater && LogicPhysics::surfaceRelativeOverWater(obj) && obj->getLayer() == LAYER_GROUND)
	{
		const Bool surfaceRelOld = GGC_LOGIC_ENV("GGC_RA3_SURFACEREL_OLD") && GGC_LOGIC_ENV("GGC_RA3_SURFACEREL_OLD")[0] == '1';
		Real waterZ, floorZ;
		if (!surfaceRelOld && TheTerrainLogic->isUnderwater(pos.x, pos.y, &waterZ, &floorZ))
			heightAboveSurface = pos.z - waterZ;
	}

	if( obj->getStatusBits().test( OBJECT_STATUS_DECK_HEIGHT_OFFSET ) )
	{
		heightAboveSurface -= obj->getCarrierDeckHeight();
	}

	if (heightAboveSurface > -(3*3)*TheGlobalData->m_gravity)
	{
		// If we get high enough to stay up for 3 frames, then we left the ground.
		treatAsAirborne = true;
	}
	// We apply a zero acceleration to all units, as the call to
	// applyMotiveForce flags an object as being "driven" by a locomotor, rather
	// than being pushed around by objects bumping it.
	nullAccel.x = nullAccel.y = nullAccel.z = 0;
	physics->applyMotiveForce(&nullAccel);

	if (*blocked)
	{
		if (desiredSpeed > physics->getVelocityMagnitude())
		{
			*blocked = false;
		}
		if (treatAsAirborne && BitIsSet( m_template->m_surfaces, LOCOMOTORSURFACE_AIR ) )
		{
			// Airborne flying objects don't collide for now.  jba.
			*blocked = false;
		}
	}

	if (*blocked)
	{
		physics->scrubVelocity2D(desiredSpeed); // stop if we are about to run into the blocking object.
		Real turnRate = getMaxTurnRate(obj->getBodyModule()->getDamageState());
		if (m_template->m_wanderWidthFactor == 0.0f)
		{
			*blocked = (TURN_NONE != rotateObjAroundLocoPivot(obj, goalPos, turnRate));
		}

		// it is very important to be sure to call this in all situations, even if not moving in 2d space.
		handleBehaviorZ(obj, physics, goalPos);
		return;
	}

	if (
// srj sez: I don't know why we didn't want HOVERs to allow to "brake".
// we actually really want them to, because it allows much more precise destination positioning.
//			m_template->m_appearance == LOCO_HOVER ||
				(m_template->m_appearance == LOCO_WINGS && !isRA3Vertical()))
	{
		setFlag(IS_BRAKING, false);
	}

	Bool wasBraking = obj->getStatusBits().test( OBJECT_STATUS_BRAKING );
	// (R11.5 (6), a test aid) GGC_RA3_LOCOLOG=<object id>: where it is and how fast each frame (reads only)
	static const Int locoLog = getenv("GGC_RA3_LOCOLOG") ? atoi(getenv("GGC_RA3_LOCOLOG")) : 0;
	if (locoLog && (Int)obj->getID() == locoLog)
		fprintf(stderr, "[ra3loco] frame %u at %.2f %.2f facing %.4f vel %.3f %.3f fwd %.3f want %.3f dist %.1f braking %d/%d air %d h %.2f start %d\n",
			TheGameLogic->getFrame(), obj->getPosition()->x, obj->getPosition()->y, obj->getOrientation(),
			physics->getVelocity()->x, physics->getVelocity()->y, physics->getForwardSpeed2D(), desiredSpeed, onPathDistToGoal,
			(int)wasBraking, (int)getFlag(IS_BRAKING), (int)treatAsAirborne, heightAboveSurface, (int)m_ra3StartTurn);

	physics->setTurning(TURN_NONE);
	// OpenCNC (Red Alert 3, R11.3): sent by the reverse move order (AIUpdateInterface::isRA3ReverseMove), one that can
	// drives backwards all the way, at its ReverseMoveSpeed (not what flies on wings or thrust)
	const RA3AIUpdateInterface *reverseAI = m_template->m_ra3CanReverseMove ? RA3AIUpdateInterface::of(obj) : nullptr;
	const Bool reverse = reverseAI && reverseAI->isRA3ReverseMove() && m_template->m_appearance != LOCO_WINGS &&
	                     m_template->m_appearance != LOCO_THRUST;
	// OpenCNC (S3-3): a Red Alert 3 move that has just started turns to its path first (ra3StartTurn)
	// (rules 4, M2: not with the new mover, RA3Mover::handles: its own turn at the start, 79C870)
	const Bool turningOnSpot = m_ra3StartTurn && !RA3Mover::handles(obj, this) &&
		ra3StartTurn(obj, physics, goalPos, reverse || treatAsAirborne);
	if (!turningOnSpot && reverse && (getAllowMotiveForceWhileAirborne() || !treatAsAirborne))
		moveTowardsPositionReverse(obj, physics, goalPos, onPathDistToGoal, desiredSpeed * m_template->m_ra3ReverseMoveSpeed);
	if (!turningOnSpot && !reverse && (getAllowMotiveForceWhileAirborne() || !treatAsAirborne))
	{
		switch (m_template->m_appearance)
		{
			case LOCO_LEGS_TWO:
					moveTowardsPositionLegs(obj, physics, goalPos, onPathDistToGoal, desiredSpeed);
					break;
			case LOCO_CLIMBER:
					moveTowardsPositionClimb(obj, physics, goalPos, onPathDistToGoal, desiredSpeed);
					break;
			case LOCO_WHEELS_FOUR:
			case LOCO_MOTORCYCLE:
					moveTowardsPositionWheels(obj, physics, goalPos, onPathDistToGoal, desiredSpeed);
					break;
			case LOCO_TREADS:
					moveTowardsPositionTreads(obj, physics, goalPos, onPathDistToGoal, desiredSpeed);
					break;
			case LOCO_HOVER:
					moveTowardsPositionHover(obj, physics, goalPos, onPathDistToGoal, desiredSpeed);
					break;
			case LOCO_WINGS:
					// OpenCNC (Red Alert 3, R6.6): up or down on its pad as a hovering one
					if (isRA3Vertical())
						moveTowardsPositionHover(obj, physics, goalPos, onPathDistToGoal, desiredSpeed);
					else
					{
						// (round 17, 17.3.2.1: by its turning radius while it moves, rotateTowardsPosition)
						m_ra3WingsMove = TRUE;
						moveTowardsPositionWings(obj, physics, goalPos, onPathDistToGoal, desiredSpeed);
						m_ra3WingsMove = FALSE;
					}
					break;
			case LOCO_THRUST:
					moveTowardsPositionThrust(obj, physics, goalPos, onPathDistToGoal, desiredSpeed);
					break;
			case LOCO_OTHER:
			default:
					moveTowardsPositionOther(obj, physics, goalPos, onPathDistToGoal, desiredSpeed);
					break;
		}
	}
	if (getAllowMotiveForceWhileAirborne() || !treatAsAirborne)
	{
		// OpenCNC (Red Alert 3, R5.12): a unit that goes on water (an amphibious one, a ship) shows whether it is over
		// it (OVER_WATER: its looks, sounds, crush levels), as the engine's hover locomotors do. (R10.14, the user's
		// issue 17) One that has a locomotor of its own for the water (the attack dog: AlliedScoutInfantryLocomotorWater)
		// goes on land with another that has none: on land, with that one, it is not over the water any more (it swam on)
		// OpenCNC (rules 4, MC-1 L3) the original's 744000 (ra3OverWater744); the hover ones as before (moveTowardsPositionHover's
		// flag). GGC_RA3_OVER_WATER_744_OLD=1: as before (below)
		if (ra3OverWater744On() && LogicPhysics::showsOverWater(obj) && m_template->m_appearance != LOCO_HOVER)
			ra3OverWater744(obj);
		else
		if (LogicPhysics::showsOverWater(obj) && m_template->m_appearance != LOCO_HOVER)
		{
			const Coord3D *at = obj->getPosition();
			const Bool underwater = TheTerrainLogic->isUnderwater(at->x, at->y);
			if ((m_template->m_surfaces & LOCOMOTORSURFACE_WATER) != 0)
			{
				if (underwater)
					obj->setModelConditionState(MODELCONDITION_OVER_WATER);
				else
					obj->clearModelConditionState(MODELCONDITION_OVER_WATER);
			}
			else if (!underwater)
				obj->clearModelConditionState(MODELCONDITION_OVER_WATER);	// (nothing when it is not set)
		}
	}

	handleBehaviorZ(obj, physics, goalPos);
	// Objects that are braking don't follow the normal physics, so they end up at their destination exactly.
	obj->setStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_BRAKING ), getFlag(IS_BRAKING) );

	if (wasBraking)
	{
	#define MIN_VEL (PATHFIND_CELL_SIZE_F/(LOGICFRAMES_PER_SECOND))

		Coord3D pos = *obj->getPosition();
		if (obj->isKindOf(KINDOF_PROJECTILE))
		{
			// Projectiles never stop braking once they start.  jba.
			obj->setStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_BRAKING ) );
			// Projectiles cheat in 3 dimensions.
			dist = sqrt(dx*dx+dy*dy+dz*dz);
			Real vel = physics->getVelocityMagnitude();
			if (vel < MIN_VEL)
				vel = MIN_VEL;
			if (vel > dist)
				vel = dist;	// do not overcompensate!
			// Normalize.
			if (dist > 0.001f)
			{
				dist = 1.0f / dist;
				dx *= dist;
				dy *= dist;
				dz *= dist;
				pos.x += dx * vel;
				pos.y += dy * vel;
				pos.z += dz * vel;
			}
		}
		else
		{
			// not projectiles only cheat in x & y.
			// Normalize.
			if (dist > 0.001f)
			{
				Real vel = fabs(physics->getForwardSpeed2D());
				if (vel < MIN_VEL)
					vel = MIN_VEL;
				// OpenCNC (2026-10-29, test4): a Red Alert 3 unit that can stop at once (its braking a frame at least its
				// speed: BrakingSeconds 0.01, most of them) goes on at its speed to the very spot and stops there, as the
				// original's do, instead of crawling the last cell at a third of it (the miner lost some 8 frames at
				// each of the four stops of each leg). GGC_RA3_BRAKE_CRAWL_OLD=1: as before
				const Bool crawlOld = GGC_LOGIC_ENV("GGC_RA3_BRAKE_CRAWL_OLD") && GGC_LOGIC_ENV("GGC_RA3_BRAKE_CRAWL_OLD")[0] == '1';
				// (rules 4, M2: not with the new mover, RA3Mover::handles: 777DC0's braking)
				if (LogicPhysics::brakesWithoutCrawl(obj) && !crawlOld && !RA3Mover::handles(obj, this) && getBraking() >= maxSpeed &&
				    vel < maxSpeed)
					vel = maxSpeed;
				if (vel > dist)
					vel = dist;	// do not overcompensate!
				dist = 1.0f / dist;
				dx *= dist;
				dy *= dist;
				pos.x += dx * vel;
				pos.y += dy * vel;
			}
		}
		obj->setPosition(&pos);
	}

}

//-------------------------------------------------------------------------------------------------
/// OpenCNC (rules 4, F3; IDA round 21 A item 5: 75C8C0, E1): with status 115 (MATCH_TARGETS_SPEED: the attack's state 1
/// sets it while a target that runs away is in reach), alive and a target (AI+1156 or the weapon set's: ours the AI's
/// current victim), the top speed is at most the target's locomotor speed (+56: ours its Red Alert 3 mover's step).
/// Where 75C8C0 takes it against the reverse speed: not known (ours after). GGC_RA3_ATTACK_FIREMOVE_OFF=1: not capped
static Bool ra3LocoStopSpeedZeroOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_LOCO_STOP_SPEED_ZERO_OLD");
	return TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

static Real ra3MatchTargetsSpeed(const Object *obj, Real top)
{
	const Bool off = GGC_LOGIC_ENV("GGC_RA3_ATTACK_FIREMOVE_OFF") && GGC_LOGIC_ENV("GGC_RA3_ATTACK_FIREMOVE_OFF")[0] == '1';
	static const Int matchSpeed = RA3WeaponStatuses::statusIndex("MATCH_TARGETS_SPEED");
	if (off || matchSpeed < 0 || !RA3WeaponStatuses::isOn(obj, matchSpeed) || obj->isEffectivelyDead())
		return top;
	const AIUpdateInterface *ai = obj->getAI();
	const Object *target = ai ? ai->getCurrentVictim() : nullptr;
	const RA3AIUpdateInterface *targetAI = RA3AIUpdateInterface::of(target);
	const RA3Mover *targetMover = targetAI ? targetAI->getRA3Mover() : nullptr;
	if (targetMover == nullptr)
		return top;
	const Real tgtSpeed = (ra3LocoStopSpeedZeroOn() && !targetAI->isMoving()) ? 0.0f : targetMover->getLoco().speed;
	if (tgtSpeed >= top)
		return top;
	return tgtSpeed;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E257 12-14, the fourth cycle's no. 7 NOPHYS_LOCO: R51-30 = R51C-30-1, Soviet/Props/MagneticSatelliteEffect.xml E2, a
	player's drag = 532, the units' move, E1; DEFERRED E230-BEAM-STILL, E3 ours) see Locomotor.h. Red Alert 3's data has a LocomotorSet
	without Physics on the magnetic satellite's beam (MagneticSatelliteEffectLvl1..3: Speed 50, SovietMagneticSatelliteEffectLocomotor AIR /
	HOVER / SURFACE_RELATIVE_HEIGHT 0.1, AccelerationSeconds 0, BrakingSeconds 0; SELECTABLE: a player drags it as a unit), on the
	satellite's spawner and the time bombs (Speed 0: never moved); the original moves the beam as any unit. Our importer writes physics
	only where the data has it, and our locomotor stopped at once without (E230: MOVING set, 130 frames still). =1: as before */
Bool Locomotor::ra3NoPhysicsMoveOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_NOPHYS_LOCO_OLD");
	return TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

Bool Locomotor::ra3NoPhysicsMoverOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_NOPHYS_MOVER_OLD");
	return ra3NoPhysicsMoveOn() && !(old != nullptr && old[0] == '1');
}

/** (E257, NOPHYS_LOCO) STAND-IN for the original's physics part of such an object (E0): a straight step on the plane toward the path's point,
	the speed asked (its top speed at most: locoUpdate_moveTowardsPosition's clamp; the data's AccelerationSeconds / BrakingSeconds 0: no
	ramp), no farther than the point; it faces its way (TurnTimeSeconds not used: the beam's draw does not turn, NoRotate); its height its
	BehaviorZ's: PreferredHeight over the surface (SURFACE_RELATIVE_HEIGHT and the FIXED_ one), PreferredHeight (ABSOLUTE_HEIGHT and the
	FIXED_ one), else as it was. Not a pathfinder unit (AIR: no cells claimed) */
void Locomotor::ra3StepWithoutPhysics(Object* obj, const Coord3D& goalPos, Real desiredSpeed)
{
	Coord3D to = *obj->getPosition();
	const Real dx = goalPos.x - to.x, dy = goalPos.y - to.y;
	const Real dist = sqrtf(dx * dx + dy * dy);
	if (dist > 0.0f && desiredSpeed > 0.0f)
	{
		const Real step = desiredSpeed < dist ? desiredSpeed : dist;
		to.x += dx / dist * step;
		to.y += dy / dist * step;
		obj->setOrientation(DETMATH_atan2(dy, dx));
	}
	switch (m_template->m_behaviorZ)
	{
		case Z_SURFACE_RELATIVE_HEIGHT:
		case Z_FIXED_SURFACE_RELATIVE_HEIGHT:
			to.z = getSurfaceHtAtPt(to.x, to.y) + m_template->m_preferredHeight;
			break;
		case Z_ABSOLUTE_HEIGHT:
		case Z_FIXED_ABSOLUTE_HEIGHT:
			to.z = m_template->m_preferredHeight;
			break;
		default:
			break;
	}
	obj->setPosition(&to);
}

/// OpenCNC (rules 4, e14_s56: S6; IDA round 27 777B80, w27.c 4506-4535, E1) the braking in a step: the top speed (75C8C0:
/// getMaxSpeedForCondition with Loc36, the reverse order's share, status 115's cap) over BrakingSeconds' steps
/// (ceil(15 x the time scale x the seconds); ours has no time scale), at most Loc44 (m_maxBraking): locoUpdate_ra3Mover's
/// values, RA3MoverStep::brakePerStep. Read by AIInternalMoveToState::update's Path33 once (8084B0)
Real Locomotor::ra3BrakePerStep(const Object *obj) const
{
	const BodyModuleInterface *body = obj->getBodyModule();
	const BodyDamageType bdt = body ? body->getDamageState() : BODY_PRISTINE;
	const RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(obj);
	RA3StepParams p;
	p.maxSpeed = getMaxSpeedForCondition(bdt);
	if (m_template->m_ra3CanReverseMove && ai && ai->isRA3ReverseMove())
		p.maxSpeed *= m_template->m_ra3ReverseMoveSpeed;
	p.maxSpeed = ra3MatchTargetsSpeed(obj, p.maxSpeed);
	p.brakeSeconds = m_template->m_ra3BrakingSeconds;
	p.brakeCap = m_maxBraking;
	p.stepsPerSecond = (Real)LOGICFRAMES_PER_SECOND;
	return RA3MoverStep::brakePerStep(p);
}

//-------------------------------------------------------------------------------------------------
void Locomotor::locoUpdate_ra3Mover(Object* obj, RA3Mover* mover, Real desiredSpeed, Real extraDistance, Bool blocked)
{
	setFlag(MAINTAIN_POS_IS_VALID, false);
	ra3HoldLeave();	// OpenCNC (rules 4, T22A-4: its next path, 7D7BA0 -> 75BEF0) out of its hold table
	PhysicsBehavior *physics = obj->getPhysics();
	const Bool noPhysMover = physics == nullptr && ra3NoPhysicsMoverOn();
	if ((physics == nullptr && !noPhysMover) || mover == nullptr)
		return;
	if (physics != nullptr && physics->getIsStunned())
		return;

	// as locoUpdate_moveTowardsPosition: high enough over its surface to stay up 3 frames, it gets no motive (on the sea:
	// over the water; RA3StandsOnWater: from the water's surface, SURFACEREL). (E274 NOPHYS_MOVER, R52-21: a no-physics
	// object has no gravity curve and is never airborne)
	Bool treatAsAirborne = false;
	const Coord3D pos = *obj->getPosition();
	if (!noPhysMover)
	{
		Real heightAboveSurface = pos.z - TheTerrainLogic->getLayerHeight(pos.x, pos.y, obj->getLayer());
		Real seaZ;
		RA3Mover::countShared(RA3Mover::SHARED_SEA_LEVEL);
		if (getSeaLevelZ(pos.x, pos.y, &seaZ) && obj->getLayer() == LAYER_GROUND)
		{
			const Bool subMoveOld = (GGC_LOGIC_ENV("GGC_RA3_SUBMERGE_MOVE_OLD") && GGC_LOGIC_ENV("GGC_RA3_SUBMERGE_MOVE_OLD")[0] == '1') ||
				(GGC_LOGIC_ENV("GGC_RA3_SUBMARINE_MOVE_PATH_OLD") && GGC_LOGIC_ENV("GGC_RA3_SUBMARINE_MOVE_PATH_OLD")[0] == '1');
			Real waterZ = seaZ;
			if (!subMoveOld && Pathfinder::ra3Rules4Game() && TheTerrainLogic->isUnderwater(pos.x, pos.y, &waterZ) && waterZ > seaZ)
				seaZ = waterZ;
			heightAboveSurface = pos.z - (seaZ + (ra3LocoXsdOn(obj) ? m_ra3SpeedHeightOffset : 0.0f));
		}
		else if (m_template->m_ra3StandsOnWater && LogicPhysics::surfaceRelativeOverWater(obj) && obj->getLayer() == LAYER_GROUND)
		{
			RA3Mover::countShared(RA3Mover::SHARED_SURFACE_REL);
			const Bool surfaceRelOld = GGC_LOGIC_ENV("GGC_RA3_SURFACEREL_OLD") && GGC_LOGIC_ENV("GGC_RA3_SURFACEREL_OLD")[0] == '1';
			Real waterZ, floorZ;
			if (!surfaceRelOld && TheTerrainLogic->isUnderwater(pos.x, pos.y, &waterZ, &floorZ))
				heightAboveSurface = pos.z - waterZ;
		}
		if( obj->getStatusBits().test( OBJECT_STATUS_DECK_HEIGHT_OFFSET ) )
			heightAboveSurface -= obj->getCarrierDeckHeight();
		if (heightAboveSurface > -(3*3)*TheGlobalData->m_gravity)
			treatAsAirborne = true;
	}

	// driven by a locomotor (not pushed about)
	Coord3D nullAccel;
	nullAccel.zero();
	if (physics != nullptr)
		physics->applyMotiveForce(&nullAccel);
	// (6FAD50's TURN_LEFT / TURN_RIGHT: the engine's turning flag of the frame before)
	const Bool turning = physics != nullptr ? (physics->getTurning() != TURN_NONE) : (mover->getLoco().turnDir != 0);
	if (physics != nullptr)
		physics->setTurning(TURN_NONE);

	Coord3D goalPos = pos;
	if (getAllowMotiveForceWhileAirborne() || !treatAsAirborne)
	{
		// the step's values: the template's own (RA3*), the run-time caps (Loc36: the speed override, in
		// getMaxSpeedForCondition; Loc40 / Loc44: the acceleration and braking overrides), a Red Alert 3 frame's units
		const BodyModuleInterface *body = obj->getBodyModule();
		const BodyDamageType bdt = body ? body->getDamageState() : BODY_PRISTINE;
		const Bool damaged = !IS_CONDITION_BETTER( bdt, TheGlobalData->m_movementPenaltyDamageState );
		const RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(obj);
		RA3MoverLoco &loco = mover->getLoco();
		loco.reverse = m_template->m_ra3CanReverseMove && ai && ai->isRA3ReverseMove();
		RA3StepParams p;
		p.appearance = m_template->m_ra3Appearance;
		p.maxSpeed = getMaxSpeedForCondition(bdt);
		if (loco.reverse)
			p.maxSpeed *= m_template->m_ra3ReverseMoveSpeed;
		p.maxSpeed = ra3MatchTargetsSpeed(obj, p.maxSpeed);	// OpenCNC (rules 4, F3): 75C8C0's status 115 cap
		p.accelSeconds = m_template->m_ra3AccelerationSeconds;
		p.brakeSeconds = m_template->m_ra3BrakingSeconds;
		p.accelCap = m_maxAccel;
		p.brakeCap = m_maxBraking;
		p.turnSeconds = damaged ? m_template->m_ra3TurnTimeDamagedSeconds : m_template->m_ra3TurnTimeSeconds;
		p.turnCap = m_maxTurnRate;
		p.minSpeed = m_template->m_ra3MinSpeed;
		p.accDecTrigger = m_template->m_ra3AccDecTrigger;
		p.walkDistance = m_template->m_ra3WalkDistance;
		p.circlingRadius = m_template->m_ra3CirclingRadius;
		p.clamp = m_template->m_ra3ClampOrientationToPathTangent;
		p.turnThreshold = m_template->m_ra3TurnThreshold;
		p.pivot = obj->getGeometryInfo().getBoundingCircleRadius() * m_template->m_ra3TurnPivotOffset;
		p.backingUpStopWhenTurning = m_template->m_ra3BackingUpStopWhenTurning;
		p.stepsPerSecond = (Real)LOGICFRAMES_PER_SECOND;
		p.segmentTangent = RA3Mover::segmentTangent();
		if (ra3LocoXsdOn(obj))
		{
			Real sizeScale = 1.0f;
			if (const RA3AttributeModifierPool *pool = obj->getRA3AttributeModifierPool())
				pool->fold(RA3AttributeModifierPool::COLLISION_GEOMETRY_SIZE_MULT, sizeScale);
			p.turnSizeScale = sizeScale;
			p.ignoreLowSpeedAngleMultiplier = m_template->m_ra3IgnoreLowSpeedAngleMultiplier != FALSE;
			p.brakeBeforeReorienting = m_template->m_ra3BrakeBeforeReorienting != FALSE;
		}
		mover->step(obj, p, desiredSpeed, extraDistance, blocked, turning);
		goalPos = mover->getGoal();
		if (physics != nullptr)
		{
			if (RA3PhysicsBehavior *ra3Phys = dynamic_cast<RA3PhysicsBehavior *>(physics))
				ra3Phys->ra3WakeForMoverPose();
			physics->setTurning(loco.turnDir > 0 ? TURN_POSITIVE : (loco.turnDir < 0 ? TURN_NEGATIVE : TURN_NONE));
		}
		else
		{
			// OpenCNC (rules 4, E274 12-18, NOPHYS_MOVER: R52-21 = R52A-35, 7DCFD0 writes pose directly via 7E3D00 / 7ADF20, E2)
			Coord3D pose;
			Real ax = 1.0f, ay = 0.0f;
			if (mover->takePose(TheGameLogic->getFrame(), &pose, &ax, &ay))
			{
				Real z = pose.z;
				switch (m_template->m_behaviorZ)
				{
					case Z_SURFACE_RELATIVE_HEIGHT:
					case Z_FIXED_SURFACE_RELATIVE_HEIGHT:
						z = getSurfaceHtAtPt(pose.x, pose.y) + m_template->m_preferredHeight;
						break;
					case Z_ABSOLUTE_HEIGHT:
					case Z_FIXED_ABSOLUTE_HEIGHT:
						z = m_template->m_preferredHeight;
						break;
					default:
						break;
				}
				Matrix3D mtx;
				mtx.Set(ax, -ay, 0.0f, pose.x,
				        ay, ax, 0.0f, pose.y,
				        0.0f, 0.0f, 1.0f, z);
				obj->setTransformMatrix(&mtx);
			}
		}

		// OVER_WATER, as locoUpdate_moveTowardsPosition (R5.12, R10.14)
		// OpenCNC (rules 4, MC-1 L3) the original's 744000 (ra3OverWater744), the ship and hover locomotors too (on this mover
		// their moveTowardsPositionHover does not run). GGC_RA3_OVER_WATER_744_OLD=1: as before (below)
		if (ra3OverWater744On() && LogicPhysics::showsOverWater(obj))
		{
			RA3Mover::countShared(RA3Mover::SHARED_OVER_WATER);
			ra3OverWater744(obj);
		}
		else
		if (LogicPhysics::showsOverWater(obj) && m_template->m_appearance != LOCO_HOVER)
		{
			RA3Mover::countShared(RA3Mover::SHARED_OVER_WATER);
			const Coord3D *at = obj->getPosition();
			const Bool underwater = TheTerrainLogic->isUnderwater(at->x, at->y);
			if ((m_template->m_surfaces & LOCOMOTORSURFACE_WATER) != 0)
			{
				if (underwater)
					obj->setModelConditionState(MODELCONDITION_OVER_WATER);
				else
					obj->clearModelConditionState(MODELCONDITION_OVER_WATER);
			}
			else if (!underwater)
				obj->clearModelConditionState(MODELCONDITION_OVER_WATER);
		}
	}

	// the height: the sea's level, SUBMERGED / SURFACED, the lift (as the old mover: it must run every frame)
	if (physics != nullptr)
	{
		RA3Mover::countShared(RA3Mover::SHARED_BEHAVIOR_Z);
		handleBehaviorZ(obj, physics, goalPos);
	}
	// (777DC0 brakes by its speed: not Zero Hour's BRAKING, which moves the object straight to its goal)
	obj->clearStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_BRAKING ) );
}

//-------------------------------------------------------------------------------------------------
void Locomotor::moveTowardsPositionTreads(Object* obj, PhysicsBehavior *physics, const Coord3D& goalPos, Real onPathDistToGoal, Real desiredSpeed)
{

	// sanity, we cannot use desired speed that is greater than our max speed we are capable of moving at
	BodyDamageType bdt = obj->getBodyModule()->getDamageState();
	Real maxSpeed = getMaxSpeedForCondition(bdt);
	if( desiredSpeed > maxSpeed )
		desiredSpeed = maxSpeed;

	Real maxAcceleration = getMaxAcceleration(bdt);

	// Locomotion for treaded vehicles, ie tanks.

	//
	// Orient toward goal position
	//
//	Real angle = obj->getOrientation();
//	Real relAngle = ThePartitionManager->getRelativeAngle2D( obj, &goalPos );
//	Real desiredAngle = angle + relAngle;
	Real relAngle ;
	PhysicsTurningType rotating = rotateTowardsPosition(obj, goalPos, &relAngle);
	physics->setTurning(rotating);

	//
	// Modulate speed according to turning. The more we have to turn, the slower we go
	//
	const Real QUAETERPI = PI / 4.0f;
	Real angleCoeff = (Real)fabs( relAngle ) / QUAETERPI;
	if (angleCoeff > 1.0f)
		angleCoeff = 1.0;


	Real dx = obj->getPosition()->x - goalPos.x;
	Real dy = obj->getPosition()->y - goalPos.y;


	Real goalSpeed = (1.0f - angleCoeff) * desiredSpeed;


//	if (speed < m_minTurnSpeed)
//		speed = m_minTurnSpeed;

	Real actualSpeed = physics->getForwardSpeed2D();
	Real slowDownTime = actualSpeed / getBraking();
	Real slowDownDist = (actualSpeed/1.50f) * slowDownTime;

	if (sqr(dx)+sqr(dy)<sqr(2*PATHFIND_CELL_SIZE_F) && angleCoeff > 0.05) {
		goalSpeed = actualSpeed*0.6f;
	}

 	if (onPathDistToGoal < slowDownDist && !getFlag(IS_BRAKING) && !getFlag(NO_SLOW_DOWN_AS_APPROACHING_DEST))
	{
		setFlag(IS_BRAKING, true);
		m_brakingFactor = 1.1f;
	}

	if (onPathDistToGoal>PATHFIND_CELL_SIZE_F && onPathDistToGoal > 2.0*slowDownDist)
	{
		setFlag(IS_BRAKING, false);
	}

	if (getFlag(IS_BRAKING))
	{
		m_brakingFactor = slowDownDist/onPathDistToGoal;
		m_brakingFactor *= m_brakingFactor;
		if (m_brakingFactor>MAX_BRAKING_FACTOR) {
			m_brakingFactor = MAX_BRAKING_FACTOR;
		}
		if (slowDownDist>onPathDistToGoal) {
			goalSpeed = actualSpeed-getBraking();
			if (goalSpeed<0.0f) goalSpeed= 0.0f;
		} else if (slowDownDist>onPathDistToGoal*0.75f) {
			goalSpeed = actualSpeed-getBraking()/2.0f;
			if (goalSpeed<0.0f) goalSpeed = 0.0f;
		} else {
			goalSpeed = actualSpeed;
		}
	}


	//DEBUG_LOG(("Actual speed %f, Braking factor %f, slowDownDist %f, Pathdist %f, goalSpeed %f",
	//	actualSpeed, m_brakingFactor, slowDownDist, onPathDistToGoal, goalSpeed));

	//
	// Maintain goal speed
	//
	Real speedDelta = goalSpeed - actualSpeed;
	if (speedDelta != 0.0f)
	{
		Real mass = physics->getMass();
		Real acceleration = (speedDelta > 0.0f) ? maxAcceleration : -m_brakingFactor*getBraking();
		Real accelForce = mass * acceleration;

		/*
			don't accelerate/brake more than necessary. do a quick calc to
			see how much force we really need to achieve our goal speed...
		*/
		Real maxForceNeeded = mass * speedDelta;
		if (fabs(accelForce) > fabs(maxForceNeeded))
			accelForce = maxForceNeeded;

		const Coord3D *dir = obj->getUnitDirectionVector2D();

		Coord3D force;
		force.x = accelForce * dir->x;
		force.y = accelForce * dir->y;
		force.z = 0.0f;

		// apply forces to object
		physics->applyMotiveForce( &force );
	}
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (Red Alert 3, R11.3): the reverse move order. It turns its back to the goal (toward the point as far behind
	it as the goal is ahead), slower the more it has to turn, and pushes itself backwards up to desiredSpeed, braking as
	it comes near. */
void Locomotor::moveTowardsPositionReverse(Object* obj, PhysicsBehavior *physics, const Coord3D& goalPos, Real onPathDistToGoal, Real desiredSpeed)
{
	BodyDamageType bdt = obj->getBodyModule()->getDamageState();
	const Real maxSpeed = getMaxSpeedForCondition(bdt);
	if (desiredSpeed > maxSpeed)
		desiredSpeed = maxSpeed;
	const Real maxAcceleration = getMaxAcceleration(bdt);

	const Coord3D *pos = obj->getPosition();
	Coord3D behind = *pos;
	behind.x -= goalPos.x - pos->x;
	behind.y -= goalPos.y - pos->y;
	Real relAngle = 0.0f;
	PhysicsTurningType rotating = rotateTowardsPosition(obj, behind, &relAngle);
	physics->setTurning(rotating);

	const Real QUARTER_PI = PI / 4.0f;
	Real angleCoeff = (Real)fabs(relAngle) / QUARTER_PI;
	if (angleCoeff > 1.0f)
		angleCoeff = 1.0f;
	Real goalSpeed = (1.0f - angleCoeff) * desiredSpeed;

	// (its speed backwards; braking as the treads do)
	Real backSpeed = -physics->getForwardSpeed2D();
	if (backSpeed < 0.0f)
		backSpeed = 0.0f;
	const Real slowDownTime = backSpeed / getBraking();
	const Real slowDownDist = (backSpeed / 1.50f) * slowDownTime;
	if (onPathDistToGoal < slowDownDist)
	{
		goalSpeed = backSpeed - getBraking();
		if (goalSpeed < 0.0f)
			goalSpeed = 0.0f;
	}

	const Real speedDelta = goalSpeed - backSpeed;
	if (speedDelta != 0.0f)
	{
		const Real mass = physics->getMass();
		const Real acceleration = (speedDelta > 0.0f) ? maxAcceleration : -getBraking();
		Real accelForce = mass * acceleration;
		const Real maxForceNeeded = mass * speedDelta;
		if (fabs(accelForce) > fabs(maxForceNeeded))
			accelForce = maxForceNeeded;
		const Coord3D *dir = obj->getUnitDirectionVector2D();
		Coord3D force;
		force.x = -accelForce * dir->x;
		force.y = -accelForce * dir->y;
		force.z = 0.0f;
		physics->applyMotiveForce(&force);
	}
}

//-------------------------------------------------------------------------------------------------
void Locomotor::moveTowardsPositionWheels(Object* obj, PhysicsBehavior *physics, const Coord3D& goalPos, Real onPathDistToGoal, Real desiredSpeed)
{
	BodyDamageType bdt = obj->getBodyModule()->getDamageState();
	Real maxSpeed = getMaxSpeedForCondition(bdt);
	Real maxTurnRate = getMaxTurnRate(bdt);
	Real maxAcceleration = getMaxAcceleration(bdt);

	// sanity, we cannot use desired speed that is greater than our max speed we are capable of moving at
	if( desiredSpeed > maxSpeed )
		desiredSpeed = maxSpeed;

	// Locomotion for wheeled vehicles, ie trucks.
	//
	// See if we are turning.  If so, use the min turn speed.
	//
	Real turnSpeed = getMinTurnSpeed();
	Real angle = obj->getOrientation();
//	Real relAngle = ThePartitionManager->getRelativeAngle2D( obj, &goalPos );
//	Real desiredAngle = angle + relAngle;
	Real desiredAngle = DETMATH_atan2(goalPos.y - obj->getPosition()->y, goalPos.x - obj->getPosition()->x);
	Real relAngle = stdAngleDiff(desiredAngle, angle);

	Bool moveBackwards = false;

	// Wheeled vehicles can only turn while moving, so make sure the turn speed is reasonable.
	if (turnSpeed < maxSpeed/4.0f)
	{
		turnSpeed = maxSpeed/4.0f;
	}


	Real actualSpeed = physics->getForwardSpeed2D();
	Bool do3pointTurn = false;
#if 1
	if (actualSpeed==0.0f) {
		setFlag(MOVING_BACKWARDS, false);
		if (m_template->m_canMoveBackward && fabs(relAngle) > PI/2) {
			setFlag(MOVING_BACKWARDS, true );
			setFlag(DOING_THREE_POINT_TURN, onPathDistToGoal>5*obj->getGeometryInfo().getMajorRadius());
		}

	}
	if (getFlag(MOVING_BACKWARDS)) {
		if (fabs(relAngle) < PI/2) {
			moveBackwards = false;
			setFlag(MOVING_BACKWARDS, false);
		} else {
			moveBackwards = true;
			setFlag(DOING_THREE_POINT_TURN, onPathDistToGoal>5*obj->getGeometryInfo().getMajorRadius());
			do3pointTurn = getFlag(DOING_THREE_POINT_TURN);
			if (!do3pointTurn) {
				desiredAngle = stdAngleDiff(desiredAngle, PI);
				relAngle = stdAngleDiff(desiredAngle, angle);
			}
		}
	}
#endif

	const Real SMALL_TURN = PI / 20.0f;
	if ((Real)fabs( relAngle ) > SMALL_TURN)
	{
		if (desiredSpeed>turnSpeed)
		{
			desiredSpeed = turnSpeed;
		}
	}

	Real goalSpeed = desiredSpeed;
	if (moveBackwards) {
		actualSpeed = -actualSpeed;
	}



	Real slowDownTime = actualSpeed / getBraking() + 1.0f;
	Real slowDownDist = (actualSpeed/1.5f) * slowDownTime + actualSpeed;
	Real effectiveSlowDownDist = slowDownDist;
	if (effectiveSlowDownDist < 1*PATHFIND_CELL_SIZE) {
		effectiveSlowDownDist = 1*PATHFIND_CELL_SIZE;
	}


	const Real FIFTEEN_DEGREES = PI / 12.0f;
	const Real PROJECT_FRAMES = LOGICFRAMES_PER_SECOND/2; // Project out 1/2 second.
	if (fabs( relAngle ) > FIFTEEN_DEGREES)
	{
		// If we're turning more than 10 degrees, check & see if we're moving into "impassable territory"
		Real distance = PROJECT_FRAMES * (goalSpeed+actualSpeed)/2.0f;
		Real targetAngle = obj->getOrientation();
		Real turnFactor = ((goalSpeed+actualSpeed)/2.0f)/turnSpeed;
		if (turnFactor > 1.0f)
			turnFactor = 1.0f;
		Real turnAmount = PROJECT_FRAMES*turnFactor*maxTurnRate/4.0f;
		if (relAngle < 0)
		{
			targetAngle -= turnAmount;
		}
		else
		{
			targetAngle += turnAmount;
		}
		Coord3D offset;
		offset.x = Cos(targetAngle)*distance;
		offset.y = Sin(targetAngle)*distance;
		offset.z = 0;

		const Coord3D* pos = obj->getPosition();

		Coord3D nextPos;
		nextPos.x = pos->x+offset.x;
		nextPos.y = pos->y+offset.y;
		nextPos.z = pos->z;

		pos = obj->getPosition();

		Coord3D halfPos;
		halfPos.x = pos->x+offset.x/2;
		halfPos.y = pos->y+offset.y/2;
		halfPos.z = pos->z;

		if (!TheAI->pathfinder()->validMovementTerrain(obj->getLayer(), this, &halfPos) ||
			!TheAI->pathfinder()->validMovementTerrain(obj->getLayer(), this, &nextPos))
		{
			PhysicsTurningType rotating = rotateTowardsPosition(obj, goalPos);
			physics->setTurning(rotating);

			// apply a zero force to object so that it acts "driven"
			Coord3D force;
			force.zero();
			physics->applyMotiveForce( &force );
			return;
		}

	}

	if (onPathDistToGoal < effectiveSlowDownDist && !getFlag(IS_BRAKING) && !getFlag(NO_SLOW_DOWN_AS_APPROACHING_DEST))
	{
		setFlag(IS_BRAKING, true);
		m_brakingFactor = 1.1f;
	}


	if (onPathDistToGoal>PATHFIND_CELL_SIZE_F && onPathDistToGoal > 2.0*slowDownDist)
	{
		setFlag(IS_BRAKING, false);
	}

 	if (onPathDistToGoal > DONUT_DISTANCE) {
		m_donutTimer = TheGameLogic->getFrame()+DONUT_TIME_DELAY_SECONDS*LOGICFRAMES_PER_SECOND;
	} else {
		if (m_donutTimer < TheGameLogic->getFrame()) {
			setFlag(IS_BRAKING, true);
		}
	}

	if (getFlag(IS_BRAKING))
	{
		m_brakingFactor = slowDownDist/onPathDistToGoal;
		m_brakingFactor *= m_brakingFactor;
		if (m_brakingFactor>MAX_BRAKING_FACTOR) {
			m_brakingFactor = MAX_BRAKING_FACTOR;
		}
		m_brakingFactor = 1.0f;
		if (slowDownDist>onPathDistToGoal) {
			goalSpeed = actualSpeed-getBraking();
			if (goalSpeed<0.0f) goalSpeed= 0.0f;
		} else if (slowDownDist>onPathDistToGoal*0.75f) {
			goalSpeed = actualSpeed-getBraking()/2.0f;
			if (goalSpeed<0.0f) goalSpeed = 0.0f;
		} else {
			goalSpeed = actualSpeed;
		}
	}


	//DEBUG_LOG(("Actual speed %f, Braking factor %f, slowDownDist %f, Pathdist %f, goalSpeed %f",
	//	actualSpeed, m_brakingFactor, slowDownDist, onPathDistToGoal, goalSpeed));


	// Wheeled can only turn while moving.
	Real turnFactor = actualSpeed/turnSpeed;
	if (turnFactor<0) {
		turnFactor = -turnFactor; // in case we're sliding backwards in a 3 pt turn.
	}
	if (turnFactor > 1.0f)
		turnFactor = 1.0f;
	Real turnAmount = turnFactor*maxTurnRate;

	PhysicsTurningType rotating;
	if (moveBackwards && !do3pointTurn) {
		Coord3D backwardPos = *obj->getPosition();
		backwardPos.x += -(goalPos.x - obj->getPosition()->x);
		backwardPos.y += -(goalPos.y - obj->getPosition()->y);
		rotating = rotateObjAroundLocoPivot(obj, backwardPos, turnAmount);
	} else {
		rotating = rotateObjAroundLocoPivot(obj, goalPos, turnAmount);
	}

	physics->setTurning(rotating);

	//
	// Maintain goal speed
	//
	Real speedDelta = goalSpeed - actualSpeed;
	if (moveBackwards) {
		speedDelta = -goalSpeed+actualSpeed;
	}
	if (speedDelta != 0.0f)
	{
		Real mass = physics->getMass();
		Real acceleration;
		if (moveBackwards) {
			acceleration = (speedDelta < 0.0f) ? -maxAcceleration : m_brakingFactor*getBraking();
		}	else {
			acceleration = (speedDelta > 0.0f) ? maxAcceleration : -m_brakingFactor*getBraking();
		}
		Real accelForce = mass * acceleration;

		/*
			don't accelerate/brake more than necessary. do a quick calc to
			see how much force we really need to achieve our goal speed...
		*/
		Real maxForceNeeded = mass * speedDelta;
		if (fabs(accelForce) > fabs(maxForceNeeded))
			accelForce = maxForceNeeded;

		//DEBUG_LOG(("Braking %d, actualSpeed %f, goalSpeed %f, delta %f, accel %f", getFlag(IS_BRAKING),
			//actualSpeed, goalSpeed, speedDelta, accelForce));

		const Coord3D *dir = obj->getUnitDirectionVector2D();

		Coord3D force;
		force.x = accelForce * dir->x;
		force.y = accelForce * dir->y;
		force.z = 0.0f;

		// apply forces to object
		physics->applyMotiveForce( &force );
	}

}
//-------------------------------------------------------------------------------------------------
Bool Locomotor::fixInvalidPosition(Object* obj, PhysicsBehavior *physics)
{
	if (obj->isKindOf(KINDOF_DOZER)) {
		// don't fix him.
		return false;
	}
#define no_IGNORE_INVALID
#ifdef IGNORE_INVALID
	// Right now we ignore invalid positions, so when units clip the edge of a building or cliff
	// they don't get stuck.  jba. 12SEPT02
	return false;
#else
	Int dx = 0;
	Int dy = 0;
	Int i, j;
	for (j=-1; j<2; j++) {
		for (i=-1; i<2; i++) {
			Coord3D thePos = *obj->getPosition();
			thePos.x += i*PATHFIND_CELL_SIZE_F;
			thePos.y += j*PATHFIND_CELL_SIZE_F;
			if (!TheAI->pathfinder()->validMovementTerrain(obj->getLayer(), this, &thePos)) {
				if (i<0) dx += 1;
				if (i>0) dx -= 1;
				if (j<0) dy += 1;
				if (j>0) dy -= 1;
			}
		}
	}
	if (dx || dy) {

		Coord3D correction;
		correction.x = dx*physics->getMass()/5;
		correction.y = dy*physics->getMass()/5;
		correction.z = 0;

		Coord3D correctionNormalized = correction;
		correctionNormalized.normalize();

		Coord3D velocity;
		// Kill current velocity	in the direction of the correction.
		velocity = *physics->getVelocity();
		Real dot = (velocity.x*correctionNormalized.x) + (velocity.y*correctionNormalized.y);
		if (dot>.25f) {
			// It was already leaving.
			return false;
		}


		// Kill current accel
		//physics->clearAcceleration();

		if (dot<0) {
			dot = sqrt(-dot);
			correctionNormalized.x *= dot*physics->getMass();
			correctionNormalized.y *= dot*physics->getMass();
			physics->applyMotiveForce(&correctionNormalized);
		}

		// apply correction.
		physics->applyMotiveForce(&correction);
		return true;
	}
	return false;
#endif
}

//-------------------------------------------------------------------------------------------------
Real Locomotor::calcMinTurnRadius(BodyDamageType condition, Real* timeToTravelThatDist) const
{
	Real minSpeed = getMinSpeed();								// in dist/frame
	Real maxTurnRate = getMaxTurnRate(condition);	// in rads/frame

	/*
		our minimum circumference will be like so:

		Real minTurnCircum = maxSpeed * (2*PI / maxTurnRate);

		so therefore our minimum turn radius is:

		Real minTurnRadius = minTurnCircum / 2*PI;

		so we just eliminate the middleman:
	*/
	// if we can't turn, return a huge-but-finite radius rather than NAN...
	Real minTurnRadius = (maxTurnRate > 0.0f) ? minSpeed / maxTurnRate : BIGNUM;

	if (timeToTravelThatDist)
		*timeToTravelThatDist = (minSpeed > 0.0f) ? (minTurnRadius / minSpeed) : 0.0f;

	return minTurnRadius;
}


//-------------------------------------------------------------------------------------------------
void Locomotor::moveTowardsPositionLegs(Object* obj, PhysicsBehavior *physics, const Coord3D& goalPos, Real onPathDistToGoal, Real desiredSpeed)
{
	if (getIsDownhillOnly() && obj->getPosition()->z < goalPos.z)
	{
		return;
	}

	Real maxAcceleration = getMaxAcceleration( obj->getBodyModule()->getDamageState() );

	// sanity, we cannot use desired speed that is greater than our max speed we are capable of moving at
	Real maxSpeed = getMaxSpeedForCondition( obj->getBodyModule()->getDamageState() );
	if( desiredSpeed > maxSpeed )
		desiredSpeed = maxSpeed;

	// Locomotion for infantry.
	//
	// Orient toward goal position
	//
	Real actualSpeed = physics->getForwardSpeed2D();
	Real angle = obj->getOrientation();
//	Real relAngle = ThePartitionManager->getRelativeAngle2D( obj, &goalPos );
//	Real desiredAngle = angle + relAngle;
	Real desiredAngle = DETMATH_atan2(goalPos.y - obj->getPosition()->y, goalPos.x - obj->getPosition()->x);

	if (m_template->m_wanderWidthFactor != 0.0f) {
		Real angleLimit = PI/8 * m_template->m_wanderWidthFactor;
		// This is the wander offline code - it forces the desired angle away from the goal, so we wander back & forth.  jba.
		if (getFlag(OFFSET_INCREASING)) {
			m_angleOffset += m_offsetIncrement*actualSpeed;
			if (m_angleOffset > angleLimit) {
				setFlag(OFFSET_INCREASING, false);
			}
		} else {
			m_angleOffset -= m_offsetIncrement*actualSpeed;
			if (m_angleOffset<-angleLimit) {
				setFlag(OFFSET_INCREASING, true);
			}
		}
		desiredAngle = normalizeAngle(desiredAngle+m_angleOffset);
	}

	Real relAngle = stdAngleDiff(desiredAngle, angle);
	locoUpdate_moveTowardsAngle(obj, desiredAngle);

	//
	// Modulate speed according to turning. The more we have to turn, the slower we go
	//
	const Real QUARTERPI = PI / 4.0f;
	Real angleCoeff = (Real)fabs( relAngle ) / (QUARTERPI);
	if (angleCoeff > 1.0f)
		angleCoeff = 1.0;

	Real goalSpeed = (1.0f - angleCoeff) * desiredSpeed;

	//Real slowDownDist = (actualSpeed - m_template->m_minSpeed) / getBraking();
	Real slowDownDist = calcSlowDownDist(actualSpeed, getMinSpeed(), getBraking());
	if (onPathDistToGoal < slowDownDist && !getFlag(NO_SLOW_DOWN_AS_APPROACHING_DEST))
	{
		goalSpeed = getMinSpeed();
	}



	//
	// Maintain goal speed
	//
	Real speedDelta = goalSpeed - actualSpeed;
	if (speedDelta != 0.0f)
	{
		Real mass = physics->getMass();
		Real acceleration = (speedDelta > 0.0f) ? maxAcceleration : -getBraking();
		Real accelForce = mass * acceleration;

		/*
			don't accelerate/brake more than necessary. do a quick calc to
			see how much force we really need to achieve our goal speed...
		*/
		Real maxForceNeeded = mass * speedDelta;
		if (fabs(accelForce) > fabs(maxForceNeeded))
			accelForce = maxForceNeeded;

		const Coord3D *dir = obj->getUnitDirectionVector2D();

		Coord3D force;
		force.x = accelForce * dir->x;
		force.y = accelForce * dir->y;
		force.z = 0.0f;



		// apply forces to object
		physics->applyMotiveForce( &force );
	}
}

//-------------------------------------------------------------------------------------------------
void Locomotor::moveTowardsPositionClimb(Object* obj, PhysicsBehavior *physics, const Coord3D& goalPos, Real onPathDistToGoal, Real desiredSpeed)
{
	Real maxAcceleration = getMaxAcceleration( obj->getBodyModule()->getDamageState() );

	// sanity, we cannot use desired speed that is greater than our max speed we are capable of moving at
	Real maxSpeed = getMaxSpeedForCondition( obj->getBodyModule()->getDamageState() );
	if( desiredSpeed > maxSpeed )
		desiredSpeed = maxSpeed;

	// Locomotion for climbing infantry.


	Bool moveBackwards = false;

	Real dx, dy, dz;

	Coord3D pos = *obj->getPosition();

	dx = pos.x - goalPos.x;
	dy = pos.y - goalPos.y;
	dz = pos.z - goalPos.z;
	if (dz*dz > sqr(PATHFIND_CELL_SIZE_F)) {
		setFlag(CLIMBING, true);
	}
	if (fabs(dz)<1) {
		setFlag(CLIMBING, false);
	}


	//setFlag(CLIMBING, true);

	if (getFlag(CLIMBING)) {
		Coord3D delta = goalPos;
		delta.x -= pos.x;
		delta.y -= pos.y;
		delta.z = 0;
		delta.normalize();
		delta.x += pos.x;
		delta.y += pos.y;
		delta.z = TheTerrainLogic->getGroundHeight(delta.x, delta.y);
		if (delta.z < pos.z-0.1) {
			moveBackwards = true;
		}

		Real groundSlope = fabs(delta.z - pos.z);
		if (groundSlope<1.0f) groundSlope = 1.0f;

		if (groundSlope>1.0f) {
			desiredSpeed /= groundSlope*4;
		}
	}
	setFlag(MOVING_BACKWARDS, moveBackwards);

	//
	// Orient toward goal position
	//
	Real angle = obj->getOrientation();
//	Real relAngle = ThePartitionManager->getRelativeAngle2D( obj, &goalPos );
//	Real desiredAngle = angle + relAngle;
	Real desiredAngle = DETMATH_atan2(goalPos.y - obj->getPosition()->y, goalPos.x - obj->getPosition()->x);
	Real relAngle = stdAngleDiff(desiredAngle, angle);

	if (moveBackwards) {
		desiredAngle = stdAngleDiff(desiredAngle, PI);
		relAngle = stdAngleDiff(desiredAngle, angle);
	}

	locoUpdate_moveTowardsAngle(obj, desiredAngle);

	//
	// Modulate speed according to turning. The more we have to turn, the slower we go
	//
	const Real QUARTERPI = PI / 4.0f;
	Real angleCoeff = (Real)fabs( relAngle ) / (QUARTERPI);
	if (angleCoeff > 1.0f)
		angleCoeff = 1.0;

	Real goalSpeed = (1.0f - angleCoeff) * desiredSpeed;

	Real actualSpeed = physics->getForwardSpeed2D();

	if (moveBackwards) {
		actualSpeed = -actualSpeed;
	}

	//Real slowDownDist = (actualSpeed - m_template->m_minSpeed) / getBraking();
	Real slowDownDist = calcSlowDownDist(actualSpeed, getMinSpeed(), getBraking());
	if (onPathDistToGoal < slowDownDist && !getFlag(NO_SLOW_DOWN_AS_APPROACHING_DEST))
	{
		goalSpeed = getMinSpeed();
	}

	//
	// Maintain goal speed
	//
	Real speedDelta = goalSpeed - actualSpeed;
	if (moveBackwards) {
		speedDelta = -goalSpeed+actualSpeed;
	}
	if (speedDelta != 0.0f)
	{
		Real mass = physics->getMass();
		Real acceleration;
		if (moveBackwards) {
			acceleration = (speedDelta < 0.0f) ? -maxAcceleration : getBraking();
		}	else {
			acceleration = (speedDelta > 0.0f) ? maxAcceleration : -getBraking();
		}
		Real accelForce = mass * acceleration;

		/*
			don't accelerate/brake more than necessary. do a quick calc to
			see how much force we really need to achieve our goal speed...
		*/
		Real maxForceNeeded = mass * speedDelta;
		if (fabs(accelForce) > fabs(maxForceNeeded))
			accelForce = maxForceNeeded;

		const Coord3D *dir = obj->getUnitDirectionVector2D();

		Coord3D force;
		force.x = accelForce * dir->x;
		force.y = accelForce * dir->y;
		force.z = 0.0f;

		// apply forces to object
		physics->applyMotiveForce( &force );
	}
}

//-------------------------------------------------------------------------------------------------
void Locomotor::moveTowardsPositionWings(Object* obj, PhysicsBehavior *physics, const Coord3D& goalPos, Real onPathDistToGoal, Real desiredSpeed)
{
#ifdef CIRCLE_FOR_LANDING
	if (m_circleThresh > 0.0f)
	{
		// if we are going a mostly-vertical maneuver, circle in order to
		// gain/lose altitude, then resume course...
		const Coord3D* pos = obj->getPosition();
		Real dx = goalPos.x - pos->x;
		Real dy = goalPos.y - pos->y;
		Real dz = goalPos.z - pos->z;
		if (fabs(dz) > m_circleThresh)
		{
			// aim for the spot on the opposite side of the circle.

			// find the direction towards our goal pos
			Real angleTowardPos =
					(isNearlyZero(dx) && isNearlyZero(dy)) ?
					obj->getOrientation() :
					DETMATH_atan2(dy, dx);

			Real aimDir = (PI - PI/8);
			angleTowardPos += aimDir;

			BodyDamageType bdt = obj->getBodyModule()->getDamageState();
			Real turnRadius = calcMinTurnRadius(bdt, nullptr) * 4;

			// project a spot "radius" dist away from it, in that dir
			Coord3D desiredPos = goalPos;
			desiredPos.x += Cos(angleTowardPos) * turnRadius;
			desiredPos.y += Sin(angleTowardPos) * turnRadius;
			moveTowardsPositionOther(obj, physics, desiredPos, 0, desiredSpeed);
			return;
		}
	}
#endif

	// handle the 2D component.
	moveTowardsPositionOther(obj, physics, goalPos, onPathDistToGoal, desiredSpeed);
}

//-------------------------------------------------------------------------------------------------
void Locomotor::moveTowardsPositionHover(Object* obj, PhysicsBehavior *physics, const Coord3D& goalPos, Real onPathDistToGoal, Real desiredSpeed)
{
	// handle the 2D component.
	moveTowardsPositionOther(obj, physics, goalPos, onPathDistToGoal, desiredSpeed);

	// Only hover locomotors care about their OverWater special effects.  (OverWater also affects speed, so this is not a client thing)
	Coord3D newPosition = *obj->getPosition();
	if( TheTerrainLogic->isUnderwater( newPosition.x, newPosition.y ) )
	{
		if( ! getFlag( OVER_WATER ) )
		{
			// Change my model condition because I used to not be over water, but now I am
			setFlag( OVER_WATER, TRUE );
			obj->setModelConditionState( MODELCONDITION_OVER_WATER );
		}
	}
	else
	{
		if( getFlag( OVER_WATER ) )
		{
			// Here, I was, but now I'm not
			setFlag( OVER_WATER, FALSE );
			obj->clearModelConditionState( MODELCONDITION_OVER_WATER );
		}
	}
}

//-------------------------------------------------------------------------------------------------
void Locomotor::moveTowardsPositionThrust(Object* obj, PhysicsBehavior *physics, const Coord3D& goalPos, Real onPathDistToGoal, Real desiredSpeed)
{
	BodyDamageType bdt = obj->getBodyModule()->getDamageState();

	Real maxForwardSpeed = getMaxSpeedForCondition(bdt);
	desiredSpeed = clamp(getMinSpeed(), desiredSpeed, maxForwardSpeed);
	Real actualForwardSpeed = physics->getForwardSpeed3D();

	if (getBraking() > 0)
	{
		//Real slowDownDist = (actualForwardSpeed - m_template->m_minSpeed) / getBraking();
		Real slowDownDist = calcSlowDownDist(actualForwardSpeed, getMinSpeed(), getBraking());
		if (onPathDistToGoal < slowDownDist && !getFlag(NO_SLOW_DOWN_AS_APPROACHING_DEST))
			desiredSpeed = getMinSpeed();
	}

	Coord3D localGoalPos = goalPos;
#ifdef USE_ZDIR_DAMPING
	Real zDirDamping = 0.0f;
#endif

	//out of the handleBehaviorZ() function
	Coord3D pos = *obj->getPosition();
	if( m_preferredHeight != 0.0f && !getFlag(PRECISE_Z_POS) )
	{
		// If we have a preferred flight height, and we haven't been told explicitly to ignore it...
		Real surfaceHt =  getSurfaceHtAtPt(pos.x, pos.y);
		localGoalPos.z = m_preferredHeight + surfaceHt;
//		localGoalPos.z = goalPos.z;
		Real delta = localGoalPos.z - pos.z;
		delta *= getPreferredHeightDamping();
		localGoalPos.z = pos.z + delta;

#ifdef USE_ZDIR_DAMPING
		// closer we get to the preferred height, less we adjust z-thrust,
		// so we tend to "level out" at that height. we don't use this till
		// below, but go ahead and calc it now...
		Real MAX_VERTICAL_DAMP_RANGE = m_preferredHeight * 0.5;
		delta = fabs(delta);
		if (delta > MAX_VERTICAL_DAMP_RANGE)
			delta = MAX_VERTICAL_DAMP_RANGE;
		zDirDamping = 1.0f - (delta / MAX_VERTICAL_DAMP_RANGE);
#endif
	}

	Vector3 forwardDir = obj->getTransformMatrix()->Get_X_Vector();

	// Maintain goal speed
	Real forwardSpeedDelta = desiredSpeed - actualForwardSpeed;
	Real maxAccel = (forwardSpeedDelta > 0.0f || getBraking() == 0) ? getMaxAcceleration(bdt) : -getBraking();
	Real maxTurnRate = getMaxTurnRate(bdt);

	// what direction do we need to thrust in, in order to reach the goalpos?
	Vector3 desiredThrustDir;
	calcDirectionToApplyThrust(obj, physics, localGoalPos, maxAccel, desiredThrustDir);

	// we might not be able to thrust in that dir, so thrust as closely as we can
	Real maxThrustAngle =	(maxTurnRate > 0) ? (m_template->m_maxThrustAngle) : 0;
	Vector3 thrustDir;
	Real thrustAngle = tryToRotateVector3D(maxThrustAngle, forwardDir, desiredThrustDir, thrustDir);

	// note that we are trying to orient in the direction of our vel, not the dir of our thrust.
	if (!isNearlyZero(physics->getVelocityMagnitude()))
	{
		const Coord3D* veltmp = physics->getVelocity();
		Vector3 vel(veltmp->x, veltmp->y, veltmp->z);
		Bool adjust = true;
		if( obj->getStatusBits().test( OBJECT_STATUS_BRAKING ) )
		{
			// align to target, cause that's where we're going anyway.

			vel.Set(goalPos.x - pos.x, goalPos.y-pos.y, goalPos.z-pos.z);
			if (isNearlyZero(sqr(vel.X)+sqr(vel.Y)+sqr(vel.Z))) {
				// we are at target.
				adjust = false;
			}
			maxTurnRate = 3*maxTurnRate;
		}
#ifdef USE_ZDIR_DAMPING
		if (zDirDamping != 0.0f)
		{
			Vector3 vel2D(veltmp->x, veltmp->y, 0);
			// no need to normalize -- this call does that internally
			tryToRotateVector3D(-zDirDamping, vel, vel2D, vel);
		}
#endif
		if (adjust) {
			/*Real orient =*/ tryToOrientInThisDirection3D(obj, maxTurnRate, vel);
		}
	}

	if (forwardSpeedDelta != 0.0f || thrustAngle != 0.0f)
	{
		if (maxForwardSpeed <= 0.0f)
		{
			maxForwardSpeed = 0.01f; // In some cases, this is 0, hack for now.  jba.
		}
		Real damping = clamp(0.0f, maxAccel / maxForwardSpeed, 1.0f);
		Vector3 curVel(physics->getVelocity()->x, physics->getVelocity()->y, physics->getVelocity()->z);

		Vector3 accelVec = thrustDir * maxAccel - curVel * damping;
		//DEBUG_LOG(("accel %f (max %f) vel %f (max %f) damping %f",accelVec.Length(),maxAccel,curVel.Length(),maxForwardSpeed,damping));

		Real mass = physics->getMass();

		Coord3D force;
		force.x = mass * accelVec.X;
		force.y = mass * accelVec.Y;
		force.z = mass * accelVec.Z;

		// apply forces to object
		physics->applyMotiveForce( &force );
	}
}

//-------------------------------------------------------------------------------------------------
Bool Locomotor::getSeaLevelZ(Real x, Real y, Real *z) const
{
	if (!LogicPhysics::seaLevelLocomotors(nullptr) || m_template->m_behaviorZ != Z_SEA_LEVEL)
		return FALSE;
	Real waterZ, terrainZ;
	if (!TheTerrainLogic->isUnderwater(x, y, &waterZ, &terrainZ))
		return FALSE;
	// not under the sea's floor where the water is shallow. (R11.2 (6)) from where the surface counts as
	// (WaterSurfaceHeightOffset: the Akula attacking keeps 9 under the water)
	const Real surface = waterZ + (ra3SubmergeOld() ? 0.0f : m_template->m_ra3WaterSurfaceOffset);
	*z = max(surface + m_preferredHeight, terrainZ);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/// OpenCNC (rules 4, E153 12-05, package 9: LC-5; claude_docs/pkg9_1205.md) GGC_RA3_LOCODEAD_OLD (=1: as before)
Bool Locomotor::ra3LocoDeadOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_LOCODEAD_OLD");
	return Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/// OpenCNC (rules 4, E153 12-05, package 9B: ARP-8 / R42B-26)
Real Locomotor::ra3Easing( Real pct ) const
{
	if (pct <= 0.0f || m_template->m_ra3EasingRaw < 0.0f || !Pathfinder::ra3Rules4Game())
		return pct;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_RAWPCT_EASING_OLD");
	return (old != nullptr && old[0] == '1') ? pct : m_template->m_ra3EasingRaw;
}

//-------------------------------------------------------------------------------------------------
Bool Locomotor::ra3SubmergeOld()
{
	const Bool old = GGC_LOGIC_ENV("GGC_RA3_SUBMERGE_OLD") && GGC_LOGIC_ENV("GGC_RA3_SUBMERGE_OLD")[0] == '1';
	return old;
}

//-------------------------------------------------------------------------------------------------
Bool Locomotor::ra3ResubmergeHoldOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_RESUBMERGE_HOLD_OLD");
	return Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/// OpenCNC (rules 4, E210 12-08, the 12-07 order's 9-8 SEA_Z744) see Locomotor.h
Bool Locomotor::ra3SeaStepOn() const
{
	if (!m_template->m_ra3SmoothZ || m_template->m_ra3SeaStepTime < 0.0f || !Pathfinder::ra3Rules4Game() || LogicPhysics::seaZ744Old())
		return FALSE;
	// (E210, the coordinator 12-08) GGC_RA3_SEA_Z744_AKULA_OLD=1: the locomotors without EasingTakeOffAndLanding (the Akula's and the
	// Yari's, every set: E1 + E2 only, no recording) as the HEAD's; the Sea-Wing's (with it: t33c E, E3) not touched
	// (E249 12-13, the third cycle's group 2 no. 20 L9: t50a sz = r50_t50a_result_C R50TC-9, E3: the Akula 1513 leaving its factory
	// (what is left) / 30 a frame, attacking +1.5 a frame halved within 1, stopping at -9.0; our ra3SeaStepOf against it 825 steps,
	// 0 diff) the new way the original's: E1 + E2 -> E3 (the comment only); the sub-switch kept (taking it away is code, not here)
	return !(m_template->m_ra3SeaStepEasing < 0.0f && LogicPhysics::seaZ744AkulaOld());
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E210 12-08, SEA_Z744; ease36.c 6FAF10, E1, R36-09 / R32-22; the drones' and the Sea-Wing's steps E3: t38w, t33c E)
	6FAF10's step for d = T - z left: v = TakeOffAndLandingSpeed / G (G, the game speed: 1, STAND-IN as everywhere); with
	EasingTakeOffAndLanding v = min(v, clamp(EasingPercentage, 0, 1) x |d|); v 0 or |d| within TakeOffAndLandingSlowDownDelta: d /
	ceil(SlowDownTime x G x 15) (at least 1), else v toward T (not bounded by T: the original's) */
//-------------------------------------------------------------------------------------------------
Real Locomotor::ra3SeaStepOf(Real d) const
{
	const Real left = fabs(d);
	Real v = m_template->m_ra3SeaStepSpeed;
	const Real easing = m_template->m_ra3SeaStepEasing;
	if (easing >= 0.0f)
	{
		const Real most = (easing < 1.0f ? easing : 1.0f) * left;
		if (most < v)
			v = most;
	}
	if (v == 0.0f || left <= m_template->m_ra3SeaStepDelta)
	{
		Real frames = ceilf(m_template->m_ra3SeaStepTime * 15.0f);
		if (frames <= 0.0001f)
			frames = 1.0f;
		return d / frames;
	}
	return d < 0.0f ? -v : v;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E210 12-08, the 12-07 order's 9-8 SEA_Z744; r47_result_C 2 (c) / 4, R47C-10; r48_result_C 1, R48C-1 / -3: 744630, E1
	w27 + E2 capstone 744630-7448EB; t33c E: R48T-5 / -6 / -7, R47T5-18 / -19, E3) a SEA_LEVEL_SMOOTH_Z locomotor's step on the sea (the
	caller: not HELD (74464E), over the water (744685; ours getSeaLevelZ: target = its height + S, not under the sea's floor: ours)).
	S = the water + WaterSurfaceHeightOffset; T = z + (target - z) x PreferredHeightDamping; the step: effectively dead (+0x471 bit 0,
	7446DD) -64 / 225 (6D4010: -64 x (1/15)^2, R48C-1), else 6FAF10's (ra3SeaStepOf). A step: down (< 0) before the ResubmergeDelay
	lock's frame (744723, with RESUBMERGE_HOLD) -> FALSE, nothing done (z, SUBMERGED / SURFACED, the lock); else z += it, at least
	AbsoluteMinHeightWorldSpace. |z - S| 0.1 or more: SUBMERGED; else SURFACED and the lock = now + trunc(15 x ResubmergeDelay)
	(74482D). The Sea-Wing (E3, t33c E): up from -6.06 in 13 steps (0.2 of what is left, then halved within 1), from -35 in 32; down
	at the last frame at the surface + 45, -7 then x 0.8 (NORMAL: 10 a frame, 20%); into the water from the air -10 a frame, then 0.2
	of what is left. Not ported: the frames a Sea-Wing falling into the water stops (744723's lock from an old locomotor, R48C-2 /
	R48T-7, the cause E0). GGC_RA3_SEA_LOG=1: [ra3sea] each step (prints only) */
//-------------------------------------------------------------------------------------------------
Bool Locomotor::ra3SeaStep(Object* obj, Coord3D& pos, Real target)
{
	const UnsignedInt now = TheGameLogic->getFrame();
	static const Bool seaLog = getenv("GGC_RA3_SEA_LOG") != nullptr && getenv("GGC_RA3_SEA_LOG")[0] == '1';
	Real seaZ = 0.0f;
	TheTerrainLogic->isUnderwater(pos.x, pos.y, &seaZ);
	const Real surface = seaZ + m_template->m_ra3WaterSurfaceOffset;
	const Real from = pos.z;
	const Real goal = pos.z + (target - pos.z) * m_template->m_ra3SeaDamping;
	Real step;
	if (obj->isEffectivelyDead())
	{
		const Real dt = 1.0f / 15.0f;
		step = -64.0f * (dt * dt);
	}
	else
		step = ra3SeaStepOf(goal - pos.z);
	const Bool hold = ra3ResubmergeHoldOn();
	if (step != 0.0f)
	{
		if (step < 0.0f && hold && now < m_ra3ResubmergeUntil)
		{
			if (seaLog)
				fprintf(stderr, "[ra3sea] frame %u id %u %s z %.4f held (step %.4f T %.4f S %.4f lock %u)\n", now, (unsigned)obj->getID(),
					obj->getTemplate()->getName().str(), from, step, goal, surface, m_ra3ResubmergeUntil);
			return FALSE;
		}
		pos.z = max(pos.z + step, m_template->m_ra3SeaMinZ);
	}
	const Bool under = fabs(pos.z - surface) >= 0.1f;
	if (!under && hold && m_template->m_ra3ResubmergeDelaySeconds >= 0.0f)
		m_ra3ResubmergeUntil = now + (UnsignedInt)(Int)(m_template->m_ra3ResubmergeDelaySeconds * 15.0f);
	if (!ra3SubmergeOld())
	{
		RA3WeaponStatuses::set(obj, "SUBMERGED", under);
		RA3WeaponStatuses::set(obj, "SURFACED", !under);
		const char *akulaDiveOld = GGC_LOGIC_ENV("GGC_RA3_AKULA_EXIT_DIVE_OLD");
		if (TheGlobalData && TheGlobalData->m_ra3Only && !(akulaDiveOld != nullptr && akulaDiveOld[0] == '1'))
		{
			if (under && obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) == FALSE)
				obj->clearModelConditionState(MODELCONDITION_USER_4);
		}
	}
	if (seaLog)
		fprintf(stderr, "[ra3sea] frame %u id %u %s z %.4f -> %.4f step %.4f T %.4f S %.4f lock %u %s%s\n", now, (unsigned)obj->getID(),
			obj->getTemplate()->getName().str(), from, pos.z, step, goal, surface, m_ra3ResubmergeUntil, under ? "SUBMERGED" : "SURFACED",
			obj->isEffectivelyDead() ? " dying" : "");
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool Locomotor::isRA3OnWater() const
{
	// (the original adds another of its numbers to the height, here none)
	const Real RA3_WATER_DEPTH = 19.0f;
	return (m_template->m_surfaces & LOCOMOTORSURFACE_WATER) != 0 && m_preferredHeight > -RA3_WATER_DEPTH;
}

//-------------------------------------------------------------------------------------------------
Real Locomotor::getSurfaceHtAtPt(Real x, Real y)
{
	Real ht = 0;

	Real z,waterZ;
	if (TheTerrainLogic->isUnderwater(x, y, &waterZ, &z)) {
		ht += waterZ;
	} else {
		ht += z;
	}

	return ht;
}

//-------------------------------------------------------------------------------------------------
Real Locomotor::calcLiftToUseAtPt(Object* obj, PhysicsBehavior *physics, Real curZ, Real surfaceAtPt, Real preferredHeight)
{
	/*
		take the classic equation:

			x = x0 + v*t + 0.5*a*t^2

		and solve for acceleration.
	*/
	BodyDamageType bdt = obj->getBodyModule()->getDamageState();
	Real maxGrossLift = getMaxLift(bdt);
	// OpenCNC: the object's own gravity (Red Alert 3's aircraft fall 30 times as fast; Zero Hour's: the world's)
	const Real gravity = physics->getGravity();
	Real maxNetLift = maxGrossLift + gravity;	// note that gravity is always negative.
	if (maxNetLift < 0)
		maxNetLift = 0;
	Real curVelZ = physics->getVelocity()->z;
	// going down, braking is limited by net lift; going up, braking is limited by gravity
	Real maxAccel;
	if (getFlag(ULTRA_ACCURATE))
		maxAccel = (curVelZ < 0) ? 2*maxNetLift : -2*maxNetLift;
	else
		maxAccel = (curVelZ < 0) ? maxNetLift : gravity;
	// see how far we need to slow to dead stop, given max braking
	Real desiredAccel;
	const Real TINY_ACCEL = 0.001f;
	if (fabs(maxAccel) > TINY_ACCEL)
	{
		Real deltaZ = preferredHeight - curZ;
		// calc how far it will take for us to go from cur speed to zero speed, at max accel.
		// Real brakeDist = calcSlowDownDist(curVelZ, 0, maxAccel);
		// in theory, the above is the correct calculation, but in practice,
		// doesn't work in some situations (eg, opening of USA01 map). Why, I dunno.
		// But for now I have gone back to the old, looks-incorrect-to-me-but-works calc. (srj)
		Real brakeDist = (sqr(curVelZ) / fabs(maxAccel));
		if (fabs(brakeDist) > fabs(deltaZ))
		{
			// if the dist-to-accel (or dist-to-brake) is further than the dist-to-go,
			// use the max accel.
			desiredAccel = maxAccel;
		}
		else if (fabs(curVelZ) > m_template->m_speedLimitZ)
		{
			// or, if we're going too fast, limit it here.
			desiredAccel = m_template->m_speedLimitZ - curVelZ;
		}
		else
		{
			// ok, figure out the correct accel to use to get us there at zero.
			//
			// dz = v t + 0.5 a t^2
			//	thus
			// a = 2(dz - v t)/t^2
			//	and
			// t = (-v +- sqrt(v*v + 2*a*dz))/a
			//
			// but if we assume t=1, then
			//	a=2(dz-v)
			// then, plug it back in and see if t is really 1...
			desiredAccel = 2.0f * (deltaZ - curVelZ);
		}
	}
	else
	{
		desiredAccel = 0.0f;
	}
	// OpenCNC (R11.5 (6)): Red Alert 3's logic frames are twice as long (15 a second), and an aircraft's lift and its
	// gravity (30 times the world's) per frame four times as big: the formula above, an acceleration that would get there
	// in a frame of continuous time, overshoots by a frame's worth each time and the aircraft swings round where it
	// should be (by several units: a Vindicator taking off from its pad never got within 3 of its spot). As the physics
	// moves it (the velocity changed by the acceleration, then the position by the velocity), the acceleration that gets
	// there in the next frame is the distance less the velocity; at most what its lift can do (and, going down, gravity
	// with its lift pushing down in ultra-accurate mode), and no faster than its SpeedLimitZ. And one resting on the
	// ground that should stay there gets no lift (no gravity pulls it there: the lift would throw it up).
	// GGC_RA3_LIFT_OLD=1: as before
	const Bool liftOld = GGC_LOGIC_ENV("GGC_RA3_LIFT_OLD") && GGC_LOGIC_ENV("GGC_RA3_LIFT_OLD")[0] == '1';
	if (LogicPhysics::liftReachesHeightNextFrame(obj) && !liftOld)
	{
		const Bool ultra = getFlag(ULTRA_ACCURATE);
		const Real deltaZ = preferredHeight - curZ;
		if (deltaZ <= 0.0f && curZ <= surfaceAtPt + 0.01f && fabs(curVelZ) < 0.01f)
			return 0.0f;
		const Real mostUp = (ultra ? 3.0f * maxGrossLift : maxGrossLift) + gravity;
		const Real mostDown = (ultra ? -maxGrossLift : 0.0f) + gravity;
		desiredAccel = deltaZ - curVelZ;
		if (m_template->m_speedLimitZ > 0.0f)
			desiredAccel = clamp(-m_template->m_speedLimitZ - curVelZ, desiredAccel, m_template->m_speedLimitZ - curVelZ);
		desiredAccel = clamp(mostDown, desiredAccel, max(mostDown, mostUp));
	}
	Real liftToUse = desiredAccel - gravity;
	if (getFlag(ULTRA_ACCURATE))
	{
		// in ultra-accurate mode, we allow cheating.
		const Real UP_FACTOR = 3.0f;
		if (liftToUse > UP_FACTOR*maxGrossLift)
			liftToUse = UP_FACTOR*maxGrossLift;
		// srj sez: we used to clip lift to zero here (not allowing neg lift).
		// however, I now think that allowing neg lift in ultra-accurate mode is
		// a good and desirable thing; in particular, it enables jets to complete
		// "short" landings more accurately (previously they sometimes would "float"
		// down, which sucked.) if you need to bump this back to zero, check it carefully...
		else if (liftToUse < -maxGrossLift)
			liftToUse = -maxGrossLift;
	}
	else
	{
		if (liftToUse > maxGrossLift)
			liftToUse = maxGrossLift;
		else if (liftToUse < 0.0f)
			liftToUse = 0.0f;
	}

	// (R11.5 (6), a test aid) GGC_RA3_LIFTLOG=<object id>: what it is told each frame (reads only)
	static const Int liftLog = getenv("GGC_RA3_LIFTLOG") ? atoi(getenv("GGC_RA3_LIFTLOG")) : 0;
	if (liftLog && (Int)obj->getID() == liftLog)
		fprintf(stderr, "[ra3lift] frame %u z %.2f want %.2f vz %.3f maxLift %.3f g %.3f accel %.3f lift %.3f ultra %d\n",
			TheGameLogic->getFrame(), curZ, preferredHeight, curVelZ, maxGrossLift, gravity, desiredAccel, liftToUse,
			(int)getFlag(ULTRA_ACCURATE));
	return liftToUse;
}

//-------------------------------------------------------------------------------------------------
PhysicsTurningType Locomotor::rotateObjAroundLocoPivot(Object* obj, const Coord3D& goalPos,
																											 Real maxTurnRate, Real *relAngle)
{
	Real angle = obj->getOrientation();
	Real offset = getTurnPivotOffset();

	PhysicsTurningType turn = TURN_NONE;

	if (getFlag(IS_BRAKING)) offset = 0.0f; // When braking we do exact movement towards goal, instead of physics.
	//Rotating about pivot moves the object, and can make us miss our goal, so it is disabled.  jba.
	if (offset != 0.0f)
	{
		Real radius = obj->getGeometryInfo().getBoundingCircleRadius();
		Real turnPointOffset = offset * radius;

		Coord3D turnPos = *obj->getPosition();
		const Coord3D* dir = obj->getUnitDirectionVector2D();
		turnPos.x += dir->x * turnPointOffset;
		turnPos.y += dir->y * turnPointOffset;
		Real dx =goalPos.x - turnPos.x;
		Real dy = goalPos.y - turnPos.y;
		// If we are very close to the goal, we twitch due to rounding error.  So just return. jba.
		if (fabs(dx)<0.1f && fabs(dy)<0.1f) return TURN_NONE;
		Real desiredAngle = DETMATH_atan2(dy, dx);
		Real amount = stdAngleDiff(desiredAngle, angle);
		if (relAngle) *relAngle = amount;
		if (amount>maxTurnRate) {
			amount = maxTurnRate;
			turn = TURN_POSITIVE;
		} else if (amount < -maxTurnRate) {
			amount = -maxTurnRate;
			turn = TURN_NEGATIVE;
		} else {
			turn = TURN_NONE;
		}

#if 0
		Coord3D desiredPos = *obj->getPosition();	// well, desired Dir, anyway
		desiredPos.x += Cos(angle + amount) * radius;
		desiredPos.y += Sin(angle + amount) * radius;


		// so, the thing is, we want to rotate ourselves so that our *center* is rotated
		// by the given amount, but the rotation must be around turnPos. so do a little
		// back-calculation.
		Real angleDesiredForTurnPos = DETMATH_atan2(desiredPos.y - turnPos.y, desiredPos.x - turnPos.x);
		amount = angleDesiredForTurnPos - angle;
#endif
		/// @todo srj -- there's probably a more efficient & more direct way to do this. find it.
		Matrix3D mtx;
		Matrix3D tmp(1);
		tmp.Translate(turnPos.x, turnPos.y, 0);
		tmp.In_Place_Pre_Rotate_Z(amount);
		tmp.Translate(-turnPos.x, -turnPos.y, 0);

		mtx.mul(tmp, *obj->getTransformMatrix());

		obj->setTransformMatrix(&mtx);
	}
	else
	{
		Real desiredAngle = DETMATH_atan2(goalPos.y - obj->getPosition()->y, goalPos.x - obj->getPosition()->x);
		Real amount = stdAngleDiff(desiredAngle, angle);
		if (relAngle) *relAngle = amount;
		if (amount>maxTurnRate) {
			amount = maxTurnRate;
			turn = TURN_POSITIVE;
		} else if (amount < -maxTurnRate) {
			amount = -maxTurnRate;
			turn = TURN_NEGATIVE;
		} else {
			turn = TURN_NONE;
		}
		obj->setOrientation( normalizeAngle(angle + amount) );
	}
	return turn;
}

//-------------------------------------------------------------------------------------------------
/*
	return true if we can maintain the position without being called every frame (eg, we are
	resting on the ground), false if not (eg, we are hovering or circling)
*/
//-------------------------------------------------------------------------------------------------
/** OpenCNC (Red Alert 3, R5.9): a locomotor with EasingTakeOffAndLanding (the Japanese transformers: the Mecha Tengu,
	the Striker-VX) goes up to its preferred height over the surface (a flying one) or down to the surface (a walking
	one) at most at its TakeOffAndLandingSpeed, slower near the end (EasingPercentage), whatever its lift: the
	velocity it should have is given as a motive force against gravity. Returns whether it must keep being called (it is
	not where it should be). */
//-------------------------------------------------------------------------------------------------
Bool Locomotor::handleRA3TakeOffAndLanding(Object* obj, PhysicsBehavior *physics)
{
	const Coord3D *pos = obj->getPosition();
	const Real surface = getSurfaceHtAtPt(pos->x, pos->y);
	const Bool flies = m_template->m_behaviorZ == Z_SURFACE_RELATIVE_HEIGHT;
	const Real effHeight = (flies && ra3LocoXsdOn(obj)) ? ra3EffectivePreferredHeight(obj, *pos, surface) : m_preferredHeight;
	const Real target = surface + (flies ? effHeight : 0.0f);
	const Real d = target - pos->z;
	// on the ground, a walking one rests (and sleeps)
	if (!flies && d > -0.5f && fabs(physics->getVelocity()->z) < 0.01f)
		return FALSE;
	// OpenCNC (rules 4, S5 = SM-14b; IDA round 36 R36-09, E1 + E2: 6FAF10, used by 78D510 -> 744BA0 / 6FB020 / 744630 as
	// "z += 6FAF10(...)"): a step of min(TakeOffAndLandingSpeed, EasingPercentage x what is left) towards the height (or
	// TakeOffAndLandingSpeed when EasingTakeOffAndLanding is false), and dz / max(1, ceil(SlowDownTime x 15)) when v == 0 or
	// within TakeOffAndLandingSlowDownDelta (Phase 1B-3: GGC_RA3_TAKEOFF_SLOWDOWN_OLD; =1: one-step snap inside delta and
	// easing > 0 gate, as before). GGC_RA3_TAKEOFF_EASING_OLD=1: as before
	const Bool easingOld = GGC_LOGIC_ENV("GGC_RA3_TAKEOFF_EASING_OLD") && GGC_LOGIC_ENV("GGC_RA3_TAKEOFF_EASING_OLD")[0] == '1';
	const char *slowEnv = GGC_LOGIC_ENV("GGC_RA3_TAKEOFF_SLOWDOWN_OLD");
	const Bool slowDownNew = TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !(slowEnv != nullptr && slowEnv[0] == '1');
	const Bool droneZ = (RA3Mover::droneHoverMoverOn(obj, this) || (ra3KirovKinematicZOn() && RA3Mover::hoverFlyOn(obj, this))) &&
	                    m_template->m_ra3TakeOffAndLandingSpeed > 0.0f;
	const Real tolSpeed = droneZ ? m_template->m_ra3TakeOffAndLandingSpeed : m_template->m_takeOffAndLandingSpeed;
	if (!easingOld && (m_template->m_takeOffAndLandingEasing > 0.0f || (slowDownNew && tolSpeed > 0.0f)) &&
		Pathfinder::ra3Rules4Game())
	{
		const Real left = fabs(d);
		Real v = tolSpeed;
		if (m_template->m_takeOffAndLandingEasing > 0.0f)
			v = min(v, min(1.0f, ra3Easing(m_template->m_takeOffAndLandingEasing)) * left);	// (E153 12-05, ARP-8)
		Real move = d;
		if (v > 0.0f && left > m_template->m_ra3TakeOffAndLandingSlowDownDelta)
		{
			move = d < 0.0f ? -v : v;
		}
		else if (slowDownNew)
		{
			Real slowFrames = ceilf(m_template->m_ra3TakeOffAndLandingSlowDownTime * 15.0f);
			if (slowFrames <= 0.0001f)
				slowFrames = 1.0f;
			move = d / slowFrames;
		}
		Coord3D at = *pos;
		at.z += move;
		if (ra3LocoXsdOn(obj) && at.z < m_template->m_ra3AbsoluteMinHeightWorldSpace)
			at.z = m_template->m_ra3AbsoluteMinHeightWorldSpace;
		obj->setPosition(&at);
		physics->scrubVelocityZ(0.0f);
		Coord3D hold;
		hold.x = 0.0f;
		hold.y = 0.0f;
		hold.z = -physics->getGravity() * physics->getMass();
		physics->applyMotiveForce(&hold);
		return TRUE;
	}
	Real step = fabs(d);
	const Real easing = m_template->m_takeOffAndLandingEasing;
	if (easing > 0.0f)
	{
		// (our reading of the easing: a part of what is left each frame, a tenth at 100%; at least half a unit)
		const Real eased = step * min(1.0f, 0.1f / easing);
		step = max(eased, min(step, 0.5f));
	}
	step = min(step, tolSpeed);
	const Real wantVelZ = d < 0.0f ? -step : step;
	Coord3D force;
	force.x = 0.0f;
	force.y = 0.0f;
	force.z = (wantVelZ - physics->getVelocity()->z - physics->getGravity()) * physics->getMass();
	physics->applyMotiveForce(&force);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (Red Alert 3, 2026-10-30, test5 f12044): its WaterToAirTransitionFX where its object crosses the water's
	surface into this locomotor's medium: up out of it for an air one (the Sea-Wing's aircraft, the white splash), down
	into it for a water one (the Sea-Wing going back in). A unit away from water: not known. */
//-------------------------------------------------------------------------------------------------
void Locomotor::ra3WaterCrossing(const Object* obj)
{
	const Coord3D *pos = obj->getPosition();
	Real waterZ = 0.0f;
	if (!TheTerrainLogic->isUnderwater(pos->x, pos->y, &waterZ))
	{
		m_ra3WaterSide = -1;
		return;
	}
	Int side = m_ra3WaterSide;
	if (pos->z < waterZ - 1.0f)
		side = 0;
	else if (pos->z > waterZ + 1.0f)
		side = 1;
	const Bool air = (m_template->m_surfaces & LOCOMOTORSURFACE_AIR) != 0;
	if (m_ra3WaterSide >= 0 && side >= 0 && side != m_ra3WaterSide && side == (air ? 1 : 0))
	{
		Coord3D at = *pos;
		at.z = waterZ;
		FXList::doFXPos(m_template->m_ra3WaterTransitionFX, &at);
	}
	m_ra3WaterSide = side;
}

//-------------------------------------------------------------------------------------------------
Bool Locomotor::handleBehaviorZ(Object* obj, PhysicsBehavior *physics, const Coord3D& goalPos)
{
	Bool requiresConstantCalling = TRUE;

	// OpenCNC (Red Alert 3, 2026-10-30): the splash where it leaves or goes into the water
	if (m_template->m_ra3WaterTransitionFX && LogicPhysics::waterCrossingFX(obj))
		ra3WaterCrossing(obj);

	// OpenCNC (Red Alert 3, R5.9): the Japanese transformers take off and land at their own pace;
	// (rules 4, Allies playtest #1a; 78D510 -> 744BA0 -> 6FAF10, E2) RepairDrone airborne HOVER steps Z kinematically by RA3TakeOffAndLandingSpeed
	if (((m_template->m_takeOffAndLandingSpeed > 0.0f && LogicPhysics::ownTakeOffAndLanding(obj)) ||
		 ((RA3Mover::droneHoverMoverOn(obj, this) || (ra3KirovKinematicZOn() && RA3Mover::hoverFlyOn(obj, this))) &&
		  m_template->m_ra3TakeOffAndLandingSpeed > 0.0f)) &&
		(m_template->m_behaviorZ == Z_SURFACE_RELATIVE_HEIGHT || m_template->m_behaviorZ == Z_NO_Z_MOTIVE_FORCE) &&
		!getFlag(PRECISE_Z_POS) &&
		!obj->isDisabledByType(DISABLED_HELD))
		return handleRA3TakeOffAndLanding(obj, physics);

	// keep the agent aligned on the terrain
	switch(m_template->m_behaviorZ)
	{
		case Z_NO_Z_MOTIVE_FORCE:
			// nothing to do.
			requiresConstantCalling = FALSE;
			break;

		case Z_SEA_LEVEL:
			requiresConstantCalling = TRUE;
			if( !obj->isDisabledByType( DISABLED_HELD ) )
			{
				ra3UpdateSpeedHeightOffset(obj, physics);
				const Real speedZOff = ra3LocoXsdOn(obj) ? m_ra3SpeedHeightOffset : 0.0f;
				Coord3D pos = *obj->getPosition();
				Real waterZ;
				if (getSeaLevelZ(pos.x, pos.y, &waterZ)) {
					waterZ += speedZOff;
					// OpenCNC (rules 4, E210 12-08, the 12-07 order's 9-8 SEA_Z744; 744630, E1 + E2, t33c E E3) GGC_RA3_SEA_Z744_OLD unset: a
					// SEA_LEVEL_SMOOTH_Z locomotor steps as the original's (ra3SeaStep: 6FAF10's step to T, the dying sink, the lock, SUBMERGED /
					// SURFACED); held by the lock: nothing this frame. =1: as below
					if (ra3SeaStepOn())
					{
						if (ra3SeaStep(obj, pos, waterZ))
							obj->setPosition(&pos);
						break;
					}
					// OpenCNC (Red Alert 3): on the sea at the locomotor's height (the submarines under it); going up or
					// down to it at SeaLevelZSpeed (a submarine coming up to fire), else at once
					const Real step = m_template->m_seaLevelZSpeed;
					if (step > 0.0f && fabs(waterZ - pos.z) > step)
						pos.z += (waterZ > pos.z) ? step : -step;
					else
						pos.z = waterZ;
					// OpenCNC (rules 4, R42C-3; r42_result_C one-Q1-4: 744630, E1) GGC_RA3_RESUBMERGE_HOLD_OLD unset: a
					// SEA_LEVEL_SMOOTH_Z locomotor's step down before the frame of its ResubmergeDelay lock is not taken, nor
					// anything else of this step (its height, SUBMERGED / SURFACED: 744630 returns); at the surface (within 0.1
					// of the water's height and its WaterSurfaceHeightOffset) each frame locks it for trunc(15 x ResubmergeDelay)
					// frames on (G 1: STAND-IN; 3 s: 45). The next set's locomotor keeps the lock (AIUpdateInterface::
					// chooseLocomotorSet, 7A9750): the Akula back on its NORMAL set stays up 45 frames after it was last at the
					// surface. Its step itself (6FAF10's) is not the original's (R42C-6)
					Real ra3SeaZ = 0.0f;
					const Bool ra3Hold = m_template->m_ra3SmoothZ && ra3ResubmergeHoldOn() &&
					                     TheTerrainLogic->isUnderwater(pos.x, pos.y, &ra3SeaZ);
					if (ra3Hold && pos.z < obj->getPosition()->z && TheGameLogic->getFrame() < m_ra3ResubmergeUntil)
						break;
					if (ra3Hold && m_template->m_ra3ResubmergeDelaySeconds >= 0.0f &&
					    fabs(pos.z - (ra3SeaZ + m_template->m_ra3WaterSurfaceOffset)) < 0.1f)
						m_ra3ResubmergeUntil = TheGameLogic->getFrame() + (UnsignedInt)(Int)(m_template->m_ra3ResubmergeDelaySeconds * 15.0f);
					// (R11.2 (6)) SEA_LEVEL_SMOOTH_Z: SUBMERGED 0.1 or more away from where the surface counts as, else
					// SURFACED (the original's 0x744630)
					Real seaZ;
					if (m_template->m_ra3SmoothZ && !ra3SubmergeOld() && TheTerrainLogic->isUnderwater(pos.x, pos.y, &seaZ))
					{
						const Bool under = fabs(pos.z - (seaZ + m_template->m_ra3WaterSurfaceOffset)) >= 0.1f;
						RA3WeaponStatuses::set(obj, "SUBMERGED", under);
						RA3WeaponStatuses::set(obj, "SURFACED", !under);
						const char *akulaDiveOld = GGC_LOGIC_ENV("GGC_RA3_AKULA_EXIT_DIVE_OLD");
						if (TheGlobalData && TheGlobalData->m_ra3Only && !(akulaDiveOld != nullptr && akulaDiveOld[0] == '1') && under)
							obj->clearModelConditionState(MODELCONDITION_USER_4);
					}
				} else if (TheTerrainLogic->isUnderwater(pos.x, pos.y, &waterZ)) {
					pos.z = waterZ + speedZOff;
				} else {
					pos.z = TheTerrainLogic->getLayerHeight(pos.x, pos.y, obj->getLayer());
				}
				obj->setPosition(&pos);
			}
			break;

		case Z_FIXED_SURFACE_RELATIVE_HEIGHT:
		case Z_FIXED_ABSOLUTE_HEIGHT:
			requiresConstantCalling = TRUE;
			{
				Coord3D pos = *obj->getPosition();
				Bool surfaceRel = (m_template->m_behaviorZ == Z_FIXED_SURFACE_RELATIVE_HEIGHT);
				Real surfaceHt = surfaceRel ? getSurfaceHtAtPt(pos.x, pos.y) : 0.0f;
				const Real basePref = ra3LocoXsdOn(obj) ? ra3EffectivePreferredHeight(obj, pos, surfaceHt) : m_preferredHeight;
				pos.z = basePref + (surfaceRel ? surfaceHt : 0);
				if (ra3LocoXsdOn(obj) && pos.z < m_template->m_ra3AbsoluteMinHeightWorldSpace)
					pos.z = m_template->m_ra3AbsoluteMinHeightWorldSpace;
				obj->setPosition(&pos);
			}
			break;

		case Z_RELATIVE_TO_GROUND_AND_BUILDINGS:
			requiresConstantCalling = TRUE;
			{
				// srj sez: use getGroundOrStructureHeight(), because someday it will cache building heights...
				Coord3D pos = *obj->getPosition();
				Real surfaceHt = ThePartitionManager->getGroundOrStructureHeight(pos.x, pos.y);

					pos.z = m_preferredHeight + surfaceHt;

					obj->setPosition(&pos);

			}
			break;
		case Z_SMOOTH_RELATIVE_TO_HIGHEST_LAYER:
			requiresConstantCalling = TRUE;
			{
				if (m_preferredHeight != 0.0f || getFlag(PRECISE_Z_POS))
				{
					Coord3D pos = *obj->getPosition();

					// srj sez: if we aren't on the ground, never find the ground layer
					PathfindLayerEnum layerAtDest = obj->getLayer();
					if (layerAtDest == LAYER_GROUND)
						layerAtDest = TheTerrainLogic->getHighestLayerForDestination( &pos );

					Real surfaceHt;
					Coord3D normal;
					const Bool clip = false;	// return the height, even if off the edge of the bridge proper.
					surfaceHt = TheTerrainLogic->getLayerHeight( pos.x, pos.y, layerAtDest, &normal, clip );

					Real preferredHeight = m_preferredHeight + surfaceHt;
					if (getFlag(PRECISE_Z_POS))
						preferredHeight = goalPos.z;

					Real delta = preferredHeight - pos.z;
					delta *= getPreferredHeightDamping();
					preferredHeight = pos.z + delta;

					Real liftToUse = calcLiftToUseAtPt(obj, physics, pos.z, surfaceHt, preferredHeight);

					//DEBUG_LOG(("HandleBZ %d LiftToUse %f",TheGameLogic->getFrame(),liftToUse));
					if (liftToUse != 0.0f)
					{
						Coord3D force;
						force.x = 0.0f;
						force.y = 0.0f;
						force.z = liftToUse * physics->getMass();
						physics->applyMotiveForce(&force);
					}
				}
			}
			break;

		case Z_SURFACE_RELATIVE_HEIGHT:
		case Z_ABSOLUTE_HEIGHT:
			requiresConstantCalling = TRUE;
			{
				if (m_preferredHeight != 0.0f || getFlag(PRECISE_Z_POS))
				{
					Coord3D pos = *obj->getPosition();

					Bool surfaceRel = (m_template->m_behaviorZ == Z_SURFACE_RELATIVE_HEIGHT);
					Real surfaceHt = surfaceRel ? getSurfaceHtAtPt(pos.x, pos.y) : 0.0f;
					Bool usedLookAhead = FALSE;
					const Real basePref = ra3LocoXsdOn(obj) ? ra3EffectivePreferredHeight(obj, pos, surfaceHt, &usedLookAhead) : m_preferredHeight;
					Real preferredHeight = basePref + (surfaceRel ? surfaceHt : 0);
					if (getFlag(PRECISE_Z_POS))
						preferredHeight = goalPos.z;
					if (ra3LocoXsdOn(obj) && preferredHeight < m_template->m_ra3AbsoluteMinHeightWorldSpace)
						preferredHeight = m_template->m_ra3AbsoluteMinHeightWorldSpace;

					Real delta = preferredHeight - pos.z;
					delta *= (ra3LocoXsdOn(obj) && !usedLookAhead && m_ra3AttackHeightState != 0) ? 1.0f : getPreferredHeightDamping();
					preferredHeight = pos.z + delta;

					Real liftToUse = calcLiftToUseAtPt(obj, physics, pos.z, surfaceHt, preferredHeight);

					//DEBUG_LOG(("HandleBZ %d LiftToUse %f",TheGameLogic->getFrame(),liftToUse));
					if (liftToUse != 0.0f)
					{
						Coord3D force;
						force.x = 0.0f;
						force.y = 0.0f;
						force.z = liftToUse * physics->getMass();
						physics->applyMotiveForce(&force);
					}
				}
			}
			break;
	}

	return requiresConstantCalling;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (Red Alert 3, 2026-10-29; IDA round 6: 0x79CFA0, 0x79C930, their speed 0x6FAD50): how fast it goes while it
	turns (relAngle: how far it still has to). Slower the more it has to turn: nothing left at 45 degrees, at 15 with
	ClampOrientationToPathTangent (then still 1 a Red Alert 3 frame). The angle counts twice once it goes at its
	MinTurnSpeed or faster (always, with none); below it, once if that is at most a quarter of its speed, else not at all.
	(The test4 Dreadnought turned round from the naval yard almost on the spot; ours went round a circle 130 across,
	full speed.) Near its goal (nearGoal: within 2 cells) it may stop to turn, not crawl on: crawling it went round and
	round the place it was sent to (the test2 Aircraft Carrier at its rally point, 30 frames). */
Real Locomotor::ra3TurnSpeed(Object* obj, PhysicsBehavior *physics, Real relAngle, Real desiredSpeed, Bool nearGoal) const
{
	const BodyDamageType bdt = obj->getBodyModule()->getDamageState();
	const Real maxSpeed = getMaxSpeedForCondition(bdt);
	const Real minTurnSpeed = getMinTurnSpeed();
	Real angle = relAngle * 2.0f;
	if (physics->getForwardSpeed2D() < minTurnSpeed)
		angle = minTurnSpeed <= maxSpeed * 0.25f ? relAngle : 0.0f;
	const Bool clamp = m_template->m_ra3ClampToPathTangent;
	const Real limit = clamp ? PI / 12.0f : PI / 4.0f;
	const Real part = fabs(angle) < limit ? (Real)fabs(angle) / limit : 1.0f;
	Real speed = (1.0f - part) * desiredSpeed;
	const Real least = 15.0f / (Real)LOGICFRAMES_PER_SECOND;	// (1 a Red Alert 3 frame)
	if (clamp && speed < least && !nearGoal)
		speed = desiredSpeed < least ? desiredSpeed : least;
	return speed;
}

//-------------------------------------------------------------------------------------------------
void Locomotor::moveTowardsPositionOther(Object* obj, PhysicsBehavior *physics, const Coord3D& goalPos, Real onPathDistToGoal, Real desiredSpeed)
{
	BodyDamageType bdt = obj->getBodyModule()->getDamageState();
	Real maxAcceleration = getMaxAcceleration(bdt);

	// sanity, we cannot use desired speed that is greater than our max speed we are capable of moving at
	Real maxSpeed = getMaxSpeedForCondition(bdt);
	if( desiredSpeed > maxSpeed )
		desiredSpeed = maxSpeed;

	Real goalSpeed = desiredSpeed;
	Real actualSpeed = physics->getForwardSpeed2D();

	// Locomotion for other things, ie don't know what it is jba :)
	//
	// Orient toward goal position
	// exception: if very close (ie, we could get there in 2 frames or less),\
	// and ULTRA_ACCURATE, just slide into place
	//
	const Coord3D* pos =  obj->getPosition();
	Coord3D dirToApplyForce = *obj->getUnitDirectionVector2D();

//DEBUG_ASSERTLOG(!getFlag(ULTRA_ACCURATE),("thresh %f %f (%f %f)",
//fabs(goalPos.y - pos->y),fabs(goalPos.x - pos->x),
//fabs(goalPos.y - pos->y)/goalSpeed,fabs(goalPos.x - pos->x)/goalSpeed));
	if (getFlag(ULTRA_ACCURATE) &&
				fabs(goalPos.y - pos->y) <= goalSpeed * m_template->m_ultraAccurateSlideIntoPlaceFactor &&
				fabs(goalPos.x - pos->x) <= goalSpeed * m_template->m_ultraAccurateSlideIntoPlaceFactor)
	{
		// don't turn, just slide in the right direction
		physics->setTurning(TURN_NONE);
		dirToApplyForce.x = goalPos.x - pos->x;
		dirToApplyForce.y = goalPos.y - pos->y;
		dirToApplyForce.z = 0.0f;
		dirToApplyForce.normalize();
	}
	else
	{
		Real relAngle = 0.0f;
		PhysicsTurningType rotating = rotateTowardsPosition(obj, goalPos, &relAngle);
		physics->setTurning(rotating);
		// OpenCNC (Red Alert 3, 2026-10-29): a ship slows down to turn
		if (m_template->m_ra3TurnSlowdown)
		{
			// (near the end of its path, not of a leg of it)
			const Bool nearGoal = onPathDistToGoal < 2 * PATHFIND_CELL_SIZE_F;
			goalSpeed = ra3TurnSpeed(obj, physics, relAngle, goalSpeed, nearGoal);
		}
	}

	if (!getFlag(NO_SLOW_DOWN_AS_APPROACHING_DEST))
	{
		Real slowDownDist = calcSlowDownDist(actualSpeed, getMinSpeed(), getBraking());
		if (onPathDistToGoal < slowDownDist)
		{
			goalSpeed = getMinSpeed();
		}
	}

	//
	// Maintain goal speed
	//
	Real speedDelta = goalSpeed - actualSpeed;
	if (speedDelta != 0.0f)
	{
		Real mass = physics->getMass();
		Real acceleration = (speedDelta > 0.0f) ? maxAcceleration : -getBraking();
		Real accelForce = mass * acceleration;

		/*
			don't accelerate/brake more than necessary. do a quick calc to
			see how much force we really need to achieve our goal speed...
		*/
		Real maxForceNeeded = mass * speedDelta;
		if (fabs(accelForce) > fabs(maxForceNeeded))
			accelForce = maxForceNeeded;

		Coord3D force;
		force.x = accelForce * dirToApplyForce.x;
		force.y = accelForce * dirToApplyForce.y;
		force.z = 0.0f;

		// apply forces to object
		physics->applyMotiveForce( &force );
	}

}


//-------------------------------------------------------------------------------------------------
/*
	return true if we can maintain the position without being called every frame (eg, we are
	resting on the ground), false if not (eg, we are hovering or circling)
*/
Bool Locomotor::locoUpdate_maintainCurrentPosition(Object* obj)
{
	if (!getFlag(MAINTAIN_POS_IS_VALID))
	{
		m_maintainPos = *obj->getPosition();
		setFlag(MAINTAIN_POS_IS_VALID, true);
		ra3HoldJoin(obj);	// OpenCNC (rules 4, T22A-4: 7D8120 -> 778800) another's circle?
	}
	// OpenCNC (rules 4, E181 12-06, the aircraft move package; GGC_RA3_HOVER_FLY_MOVER_OLD; r47_result_C (continued) 3 (d), E1: 7D8120's
	// HOVER / HOVER_TANK branch, Locomotor+56 = 0; t47q-a, E3: the frame after its last step its speed 0, it stays, its facing kept)
	// a HOVER flier on the mover stops dead: the mover's speed 0 (its next path from standing); PF-05 leaves it no velocity, so the
	// brake below has nothing to brake
	if (RA3Mover::hoverFlyOn(obj, this))
		if (RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(obj))
			if (RA3Mover *mover = ai->getRA3Mover())
			{
				if (RA3Mover::droneHoverMoverOn(obj, this) && mover->getLoco().speed > 0.0f)
					mover->ra3CarrySpeed(mover->getLoco().speed);
				mover->ra3HoverStop();
			}
	// OpenCNC (rules 4, E197 12-07, the miner's facing 8e; R48A-19, E2: 7D8120 -> 778800 clears Loc64 0x2000 for every locomotor) any unit
	// with a mover: the facing 7159F0 took at its path's first node dropped (its next path takes the facing it has then); speed and
	// braking as they were. GGC_RA3_MOVER_H0_CLEAR_OLD=1: only the HOVER fliers' above, as before
	if (RA3Mover::h0ClearOn(obj))
		if (RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(obj))
			if (RA3Mover *mover = ai->getRA3Mover())
				mover->ra3H0Drop();
	// OpenCNC (rules 4, Allied Playtest-17 #10: ra3_1.12.game.i64 0x7D8120 -> 0x778800, E1 + E2)
	// maintainCurrentPosition zeros Locomotor+56 (m_loco.speed = 0.0f) for non-winged locomotors (ground/water/hover),
	// whereas winged aircraft use maintainCurrentPositionWings to circle at cruising speed.
	// GGC_RA3_LOCO_STOP_SPEED_ZERO_OLD=1: only HOVER fliers zeroed m_loco.speed, as before.
	if (ra3LocoStopSpeedZeroOn() && !RA3Mover::wingsOn(obj))
		if (RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(obj))
			if (RA3Mover *mover = ai->getRA3Mover())
				mover->ra3HoverStop();

	m_donutTimer = TheGameLogic->getFrame()+DONUT_TIME_DELAY_SECONDS*LOGICFRAMES_PER_SECOND;
	setFlag(IS_BRAKING, false);
	PhysicsBehavior *physics = obj->getPhysics();
	if (physics == nullptr)
	{
		if (ra3NoPhysicsMoverOn())
		{
			if (RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(obj))
				if (RA3Mover *mover = ai->getRA3Mover())
					mover->ra3HoverStop();
			return TRUE;
		}
		if (ra3NoPhysicsMoveOn())
			return TRUE;
		DEBUG_CRASH(("you can only apply Locomotors to objects with Physics"));
		return TRUE;
	}

#ifdef DEBUG_OBJECT_ID_EXISTS
//	DEBUG_ASSERTLOG(obj->getID() != TheObjectIDToDebug, ("locoUpdate_maintainCurrentPosition %f %f %f, speed %f (%f)",m_maintainPos.x,m_maintainPos.y,m_maintainPos.z,physics->getSpeed(),physics->getForwardSpeed2D()));
#endif

	Bool requiresConstantCalling = TRUE;	// assume the worst.
	switch (m_template->m_appearance)
	{
		case LOCO_THRUST:
			maintainCurrentPositionThrust(obj, physics);
			requiresConstantCalling = TRUE;
			break;
		case LOCO_LEGS_TWO:
			maintainCurrentPositionLegs(obj, physics);
			requiresConstantCalling = FALSE;
			break;
		case LOCO_CLIMBER:
			maintainCurrentPositionLegs(obj, physics);
			requiresConstantCalling = FALSE;
			break;
		case LOCO_WHEELS_FOUR:
		case LOCO_MOTORCYCLE:
			maintainCurrentPositionWheels(obj, physics);
			requiresConstantCalling = FALSE;
			break;
		case LOCO_TREADS:
			maintainCurrentPositionTreads(obj, physics);
			requiresConstantCalling = FALSE;
			break;
		case LOCO_HOVER:
			maintainCurrentPositionHover(obj, physics);
			requiresConstantCalling = TRUE;
			break;
		case LOCO_WINGS:
			// OpenCNC (Red Alert 3, R6.6): over its pad as a hovering one
			if (isRA3Vertical())
				maintainCurrentPositionHover(obj, physics);
			else
				maintainCurrentPositionWings(obj, physics);
			requiresConstantCalling = TRUE;
			break;
		case LOCO_OTHER:
		default:
			maintainCurrentPositionOther(obj, physics);
			requiresConstantCalling = TRUE;
			break;
	}

	// but we do need to do this even if not moving, for hovering/Thrusting things.
	if (handleBehaviorZ(obj, physics, m_maintainPos))
		requiresConstantCalling = TRUE;

	return requiresConstantCalling;
}

//-------------------------------------------------------------------------------------------------
void Locomotor::maintainCurrentPositionThrust(Object* obj, PhysicsBehavior *physics)
{
	DEBUG_ASSERTCRASH(getFlag(MAINTAIN_POS_IS_VALID), ("invalid maintain pos"));
	/// @todo srj -- should these also use the "circling radius" stuff, like wings?
	moveTowardsPositionThrust(obj, physics, m_maintainPos, 0, getMinSpeed());
}


// (diagnosis, F10 third D-3; prints only) GGC_RA3_FACING_LOG=<object ID>: a facing put more than 30 degrees off at once
static void ra3FacingLog( const Object *obj, Real to, const char *who )
{
	static const UnsignedInt s_id = getenv("GGC_RA3_FACING_LOG") ? (UnsignedInt)atoi(getenv("GGC_RA3_FACING_LOG")) : 0u;
	if (s_id == 0u || obj == nullptr || (UnsignedInt)obj->getID() != s_id)
		return;
	Real d = to - obj->getOrientation();
	while (d > PI)
		d -= 2.0f * PI;
	while (d < -PI)
		d += 2.0f * PI;
	if (fabs(d) > PI / 6.0f)
		fprintf(stderr, "[facing] f%u %u %s: %.0f -> %.0f degrees\n", TheGameLogic->getFrame(), (unsigned)obj->getID(), who,
			obj->getOrientation() * 180.0f / PI, to * 180.0f / PI);
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, T22A-4; IDA R37-45 (r27 sm27.c 26962-27021 778800, 26919-26959 714AB0; r28 w28.c 1219- 7149A0),
	E1 + E2; the original's t22a t39j (R39B-29), E3: at f1499 983's 7149A0(986) = 0, 986 not holding yet; at f1505 986's
	7149A0(983) = 1, then 7772C0 twice on one table, 983's entry first, then its own) the hold record (AI+428) as a winged
	one begins to hold (7D8120 calls 778800 on its first frame): with a CirclingRadius (its locomotor template's +88 above
	0) it looks for a holder to join (714AB0: none when it is in its own table already; else within 300 of it in the plane
	(CB1644, E2), of its player, not itself, the first that 7149A0 takes: an AI and a current locomotor with a
	CirclingRadius, no locomotor goal (AI+548 == 0), a centre (AI+444..452 not all 0), this one's plane distance to that
	centre at most 100 (CB164C; 200, CB1648, when both have the same formation not 0, AI+468: E2), fewer than 4 in its
	table (none counts)). Found: both into that one's table (made if it has none; 7772C0 twice, that one first), its centre
	this one's, which it circles (its maintain point); else its centre is where it began. On the winged mover
	(RA3Mover::wingsOn: rules 4), not over its pad (isRA3Vertical) nor hovering after its take-off (S-E2b: 7DCFD0's case
	2, not 7D8120), unless GGC_RA3_CIRCLE_JOIN_OLD=1. STAND-IN: the query's order (the nearest first here; the
	original's: E0), 714C50's slide from where it began to the table's centre (AI+460 / AI+464, whose writer is not
	exported: none here), 744100's radius factor per member and 7D02D0's follower speed (+28; the tables CB1614 / CB15E4:
	E0; 1 here), an entry added twice (7772C0: once here); the record is the current locomotor's, not saved */
static Bool ra3CircleJoinOn(const Object* obj)
{
	return RA3Mover::wingsOn(obj) && !(GGC_LOGIC_ENV("GGC_RA3_CIRCLE_JOIN_OLD") && GGC_LOGIC_ENV("GGC_RA3_CIRCLE_JOIN_OLD")[0] == '1');
}

void Locomotor::ra3HoldJoin(Object* obj)
{
	if (obj == nullptr || m_template->m_appearance != LOCO_WINGS || isRA3Vertical() || !ra3CircleJoinOn(obj))
		return;
	const RA3JetAIUpdate *jet = RA3JetAIUpdate::of(obj);
	if ((jet != nullptr && jet->ra3Hover(nullptr)) || m_template->m_ra3CirclingRadius <= 0.0f)
		return;
	const ObjectID me = obj->getID();
	Locomotor *found = nullptr;
	Object *other = nullptr;
	const Bool inOwn = m_ra3HoldTable != nullptr &&
		std::find(m_ra3HoldTable->ids.begin(), m_ra3HoldTable->ids.end(), me) != m_ra3HoldTable->ids.end();
	if (!inOwn)
	{
		SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(obj, 300.0f, FROM_CENTER_2D, nullptr, ITER_SORTED_NEAR_TO_FAR);
		MemoryPoolObjectHolder hold(iter);
		for (Object *o = iter->first(); o != nullptr; o = iter->next())
		{
			if (o == obj || o->getControllingPlayer() != obj->getControllingPlayer())
				continue;
			AIUpdateInterface *oai = o->getAI();
			Locomotor *ol = oai != nullptr ? oai->getCurLocomotor() : nullptr;
			if (ol == nullptr || ol->m_template->m_ra3CirclingRadius <= 0.0f || oai->hasLocomotorGoal() || !ol->m_ra3HoldHasCentre)
				continue;
			const Coord3D &centre = ol->m_ra3HoldCentre;
			if (centre.x == 0.0f && centre.y == 0.0f && centre.z == 0.0f)
				continue;
			const Real dx = obj->getPosition()->x - centre.x, dy = obj->getPosition()->y - centre.y;
			const Real within = obj->getFormationID() != NO_FORMATION_ID && obj->getFormationID() == o->getFormationID() ? 200.0f : 100.0f;
			if (dx * dx + dy * dy > within * within)
				continue;
			if (ol->m_ra3HoldTable != nullptr && ol->m_ra3HoldTable->ids.size() >= 4)
				continue;
			found = ol;
			other = o;
			break;
		}
	}
	if (found != nullptr)
	{
		if (found->m_ra3HoldTable == nullptr)
		{
			found->m_ra3HoldTable = new RA3HoldTable;
			found->m_ra3HoldTable->refs = 1;
			found->m_ra3HoldOwner = other->getID();
		}
		RA3HoldTable *table = found->m_ra3HoldTable;
		if (std::find(table->ids.begin(), table->ids.end(), other->getID()) == table->ids.end())
			table->ids.push_back(other->getID());
		if (std::find(table->ids.begin(), table->ids.end(), me) == table->ids.end())
			table->ids.push_back(me);
		if (m_ra3HoldTable != table)
		{
			ra3HoldLeave();
			m_ra3HoldTable = table;
			++table->refs;
		}
		m_ra3HoldOwner = me;
		m_ra3HoldCentre = found->m_ra3HoldCentre;
		m_maintainPos = m_ra3HoldCentre;
	}
	else
		m_ra3HoldCentre = m_maintainPos;
	m_ra3HoldHasCentre = TRUE;
}

/** OpenCNC (rules 4, T22A-4: 75BEF0, E1) out of its hold table (its entry taken off; the table freed by the last one) */
void Locomotor::ra3HoldLeave()
{
	RA3HoldTable *table = m_ra3HoldTable;
	if (table == nullptr)
		return;
	m_ra3HoldTable = nullptr;
	std::vector<ObjectID>::iterator it = std::find(table->ids.begin(), table->ids.end(), m_ra3HoldOwner);
	if (it != table->ids.end())
		table->ids.erase(it);
	if (--table->refs <= 0)
		delete table;
}

Real Locomotor::ra3HoldRadius(Real own) const
{
	if (m_ra3HoldTable == nullptr || m_ra3HoldTable->ids.size() < 2)
		return own;
	Real sum = 0.0f;
	for (std::vector<ObjectID>::const_iterator it = m_ra3HoldTable->ids.begin(); it != m_ra3HoldTable->ids.end(); ++it)
	{
		const Object *o = TheGameLogic->findObjectByID(*it);
		const AIUpdateInterface *ai = o != nullptr ? o->getAI() : nullptr;
		const Locomotor *l = ai != nullptr ? ai->getCurLocomotor() : nullptr;
		if (l != nullptr)
			sum += l->m_template->m_ra3CirclingRadius;
	}
	const Real average = sum / (Real)m_ra3HoldTable->ids.size();
	return average != 0.0f ? average : own;
}

//-------------------------------------------------------------------------------------------------
void Locomotor::ra3UpdateSpeedHeightOffset(const Object *obj, const PhysicsBehavior *physics)
{
	if (obj == nullptr || !ra3LocoXsdOn(obj) || m_template->m_ra3SpeedBasedHeightOffset == 0.0f)
		return;
	const BodyDamageType bdt = obj->getBodyModule() ? obj->getBodyModule()->getDamageState() : BODY_PRISTINE;
	const Real top = getMaxSpeedForCondition(bdt);
	Real cur = physics != nullptr ? fabs(physics->getForwardSpeed2D()) : 0.0f;
	const RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(obj);
	if (RA3Mover::handles(obj, this) && ai != nullptr && ai->getRA3Mover() != nullptr)
	{
		Coord3D pose;
		Real ax = 0.0f, ay = 0.0f;
		const UnsignedInt frame = TheGameLogic != nullptr ? TheGameLogic->getFrame() : 0u;
		cur = ai->getRA3Mover()->takePose(frame, &pose, &ax, &ay) ? ai->getRA3Mover()->getLoco().speed : 0.0f;
	}
	Real ratio = cur / (top + 0.001f);
	if (ratio < 0.0f)
		ratio = 0.0f;
	else if (ratio > 1.0f)
		ratio = 1.0f;
	m_ra3SpeedHeightOffset += (m_template->m_ra3SpeedBasedHeightOffset * ratio - m_ra3SpeedHeightOffset) * 0.1f;
}

Real Locomotor::ra3EffectivePreferredHeight(const Object *obj, const Coord3D &pos, Real surfaceHt, Bool *outUsedLookAhead)
{
	if (outUsedLookAhead != nullptr)
		*outUsedLookAhead = FALSE;
	if (obj == nullptr || !ra3LocoXsdOn(obj))
		return m_preferredHeight;
	const AIUpdateInterface *ai = obj->getAI();
	const Real prefH = m_preferredHeight;
	const Real atkH = m_template->m_ra3PreferredAttackHeight;
	const Real climbDist = m_template->m_ra3AttackPathClimbDistance;
	const Real diveStart = m_template->m_ra3AttackPathDiveDistanceStart;
	const Real diveEnd = m_template->m_ra3AttackPathDiveDistanceEnd;
	if (atkH > 0.0f && ai != nullptr)
	{
		const Object *victim = ai->getCurrentVictim();
		const Coord3D *goal = victim != nullptr ? victim->getPosition() : (ai->isAttacking() ? ai->getGoalPosition() : nullptr);
		const Bool attacking = victim != nullptr || ai->isAttacking();
		const Real radius = fabs(m_template->m_ra3CirclingRadius > 0.0f ? m_template->m_ra3CirclingRadius : m_template->m_circlingRadius);
		Real dist2D = 1.0e9f;
		if (goal != nullptr)
		{
			const Real dx = goal->x - pos.x, dy = goal->y - pos.y;
			dist2D = sqrtf(dx * dx + dy * dy);
		}
		if (climbDist > 0.0f || diveStart > 0.0f)
		{
			if (m_ra3AttackHeightState == 0 && attacking && !getFlag(MAINTAIN_POS_IS_VALID))
				m_ra3AttackHeightState = diveStart > 0.0f && dist2D <= diveStart ? 5 : 4;
			if (m_ra3AttackHeightState == 4)
			{
				if (!attacking)
					m_ra3AttackHeightState = 0;
				else if (diveStart > 0.0f && dist2D <= diveStart)
					m_ra3AttackHeightState = 5;
				else if (climbDist > 0.0f)
				{
					Real t = dist2D / climbDist;
					if (t < 0.0f) t = 0.0f; else if (t > 1.0f) t = 1.0f;
					return atkH + (prefH - atkH) * t;
				}
			}
			if (m_ra3AttackHeightState == 5)
			{
				if (!attacking || dist2D <= diveEnd)
					m_ra3AttackHeightState = 0;
				else if (diveStart > diveEnd)
				{
					Real t = (dist2D - diveEnd) / (diveStart - diveEnd);
					if (t < 0.0f) t = 0.0f; else if (t > 1.0f) t = 1.0f;
					return atkH + (prefH - atkH) * (1.0f - t);
				}
			}
		}
		else if (radius > 0.0f)
		{
			switch (m_ra3AttackHeightState)
			{
			case 0:
				if (!getFlag(MAINTAIN_POS_IS_VALID) && attacking && dist2D < radius)
					m_ra3AttackHeightState = 1;
				break;
			case 1:
				if (!attacking)
					m_ra3AttackHeightState = 2;
				else
				{
					Real t = dist2D / radius;
					if (t < 0.0f) t = 0.0f; else if (t > 1.0f) t = 1.0f;
					return atkH + (prefH - atkH) * t;
				}
				break;
			case 2:
				{
					Real t = (dist2D / radius) * 2.0f;
					if (t >= 1.0f || !attacking)
					{
						m_ra3AttackHeightState = 0;
						return prefH;
					}
					if (t < 0.0f) t = 0.0f;
					return atkH + (prefH - atkH) * t;
				}
			default:
				m_ra3AttackHeightState = 0;
				break;
			}
		}
	}
	else
		m_ra3AttackHeightState = 0;

	if ((m_template->m_surfaces & LOCOMOTORSURFACE_AIR) != 0 && m_template->m_ra3LookAheadMult > 0.0f &&
		!obj->isEffectivelyDead() && (ai == nullptr || !ai->isAttacking()))
	{
		const PhysicsBehavior *physics = obj->getPhysics();
		Real curSpeed = physics != nullptr ? fabs(physics->getForwardSpeed2D()) : 0.0f;
		if (RA3Mover::handles(obj, this) && RA3AIUpdateInterface::fromAI(ai) != nullptr && RA3AIUpdateInterface::fromAI(ai)->getRA3Mover() != nullptr)
			curSpeed = RA3AIUpdateInterface::fromAI(ai)->getRA3Mover()->getLoco().speed;
		const Real lookDist = m_template->m_ra3LookAheadMult * 15.0f * curSpeed;
		if (lookDist > 1.0f)
		{
			Region3D ext;
			TheTerrainLogic->getExtent(&ext);
			const Coord3D *dir = obj->getUnitDirectionVector2D();
			const Real ax = pos.x + dir->x * lookDist, ay = pos.y + dir->y * lookDist;
			const Real mx = pos.x + dir->x * (lookDist * 0.5f), my = pos.y + dir->y * (lookDist * 0.5f);
			Real aheadHt = surfaceHt;
			if (ax > ext.lo.x && ax < ext.hi.x && ay > ext.lo.y && ay < ext.hi.y)
				aheadHt = max(aheadHt, getSurfaceHtAtPt(ax, ay));
			if (mx > ext.lo.x && mx < ext.hi.x && my > ext.lo.y && my < ext.hi.y)
				aheadHt = max(aheadHt, getSurfaceHtAtPt(mx, my));
			const Real rise = aheadHt - surfaceHt;
			const Real tolSpeed = m_template->m_ra3TakeOffAndLandingSpeed > 0.0f ? m_template->m_ra3TakeOffAndLandingSpeed : m_template->m_takeOffAndLandingSpeed;
			if (rise > 0.0f && rise > tolSpeed)
			{
				Real slowFrames = ceilf(m_template->m_ra3TakeOffAndLandingSlowDownTime * 15.0f);
				if (slowFrames < 1.0f)
					slowFrames = 1.0f;
				if (outUsedLookAhead != nullptr)
					*outUsedLookAhead = TRUE;
				return prefH + rise / slowFrames;
			}
		}
	}
	return prefH;
}

Bool Locomotor::ra3ShouldSkipCircleForSpecialPower(const Object *obj) const
{
	if (obj == nullptr || !ra3LocoXsdOn(obj) || !m_template->m_ra3JetNoCircleWhileUsingSpecialPower)
		return FALSE;
	if (obj->getStatusBits().test(OBJECT_STATUS_IS_USING_ABILITY))
		return TRUE;
	static const Int usingAbilityIdx = RA3WeaponStatuses::statusIndex("USING_ABILITY");
	if (usingAbilityIdx >= 0 && RA3WeaponStatuses::isOn(obj, usingAbilityIdx))
		return TRUE;
	static const Int specActIdx = RA3WeaponStatuses::statusIndex("SPECIALABILITY_ACTIVE");
	if (specActIdx >= 0 && RA3WeaponStatuses::isOn(obj, specActIdx))
		return TRUE;
	return FALSE;
}

void Locomotor::maintainCurrentPositionWings(Object* obj, PhysicsBehavior *physics)
{
	DEBUG_ASSERTCRASH(getFlag(MAINTAIN_POS_IS_VALID), ("invalid maintain pos"));
	physics->setTurning(TURN_NONE);
	if (ra3ShouldSkipCircleForSpecialPower(obj))
	{
		Coord3D nullAccel;
		nullAccel.zero();
		physics->applyMotiveForce(&nullAccel);
		return;
	}
	// OpenCNC (rules 4, S-E1 = SM-13 W step 1; IDA round 26 D 26.4.6 (4) / section 8 W-5, E1: 7D8120 -> 7D02D0; 777DC0 without
	// a path) on the winged mover (RA3Mover::wingsOn: rules 4, the native aircraft path): the spot pi - pi/16 round from the
	// centre, 0.75 of its distance plus 0.25 of CirclingRadius (a positive radius clockwise: the sign is the radius's, 7D02D0
	// 2307-2316, r27 C W-4), the facing straight at it (no turn rate: D-3's cap not used) and a straight step to it
	// (RA3Mover::holdStep), Z by the lift as before. The centre is the maintain point: where it began to hold (778800's
	// single rule, r27 C 27.2.2 / r28 C 28.3.2, E1); rules 4 (T22A-4, the air package 4) unless GGC_RA3_CIRCLE_JOIN_OLD=1
	// (as before: never joined), one with a CirclingRadius joins another holder's circle as it begins (ra3HoldJoin: 778800
	// -> 714AB0 -> 7149A0: within 100 / 200 of its centre, fewer than 4) and circles that centre at its table's radius
	// (ra3HoldRadius: 7440D0).
	// W-1 (r27 C, E1: 7D02D0 2185-2194 + 6DCFC0; r34 E R34-46 (7)): at the centre (each axis within 0.001) the direction is
	// the heading plus pi (so the first spot is 0.25 R ahead, 11.25 degrees off the heading); GGC_RA3_W_HOLDFACING_OLD=1:
	// the heading (isNearlyZero), as 11-10's W.
	// W-2 (r27 C, E1: 743CB0, 777DC0 4022-4125 / 4181-4206, 777A80, 777B80): the speed wanted is the undamaged top speed x
	// CirclingSpeed (none: the least speed), capped by the damaged top speed; the mover's speed goes toward it by its
	// acceleration / braking steps (ceil(15 x the seconds)), no braking for the distance left; GGC_RA3_W_HOLDSPEED_OLD=1: the
	// damaged top speed x CirclingSpeed at once, as 11-10's W
	if (RA3Mover::wingsOn(obj))
	{
		RA3AIUpdateInterface *wai = RA3AIUpdateInterface::of(obj);
		RA3Mover *mover = wai != nullptr ? wai->ra3MoverForHold() : nullptr;
		if (mover != nullptr)
		{
			Coord3D nullAccel;
			nullAccel.zero();
			physics->applyMotiveForce(&nullAccel);
			const BodyDamageType wbdt = obj->getBodyModule()->getDamageState();
			// (rules 4, T22A-4: 7440D0, E1) in a table of two or more (ra3HoldJoin): its members' CirclingRadius on average;
			// else as before. STAND-IN: 744100's factor per member (the table CB1614: E0) 1
			Real radius = ra3HoldRadius(m_template->m_circlingRadius);
			if (radius == 0.0f)
				radius = calcMinTurnRadius(wbdt, nullptr);
			Real aim = PI - PI/16;
			if (radius < 0)
			{
				radius = -radius;
				aim = -aim;
			}
			const Coord3D *wpos = obj->getPosition();
			const Real wdx = m_maintainPos.x - wpos->x, wdy = m_maintainPos.y - wpos->y;
			const Bool facingOld = GGC_LOGIC_ENV("GGC_RA3_W_HOLDFACING_OLD") && GGC_LOGIC_ENV("GGC_RA3_W_HOLDFACING_OLD")[0] == '1';
			const Bool atCentre = facingOld ? (isNearlyZero(wdx) && isNearlyZero(wdy)) : (fabs(wdx) < 0.001f && fabs(wdy) < 0.001f);
			Real a = atCentre ? (facingOld ? obj->getOrientation() : obj->getOrientation() + PI) : DETMATH_atan2(wdy, wdx);
			a += aim;
			const Real k = 0.75f * sqrtf(wdx * wdx + wdy * wdy) + 0.25f * radius;
			Coord3D spot = m_maintainPos;
			spot.x += Cos(a) * k;
			spot.y += Sin(a) * k;
			const Bool speedOld = GGC_LOGIC_ENV("GGC_RA3_W_HOLDSPEED_OLD") && GGC_LOGIC_ENV("GGC_RA3_W_HOLDSPEED_OLD")[0] == '1';
			const Real topNow = getMaxSpeedForCondition(wbdt);
			Real want = m_template->m_ra3CirclingSpeed > 0 ? (speedOld ? topNow : getMaxSpeedForCondition(BODY_PRISTINE)) *
				m_template->m_ra3CirclingSpeed : getMinSpeed();
			Real up = 0.0f, down = 0.0f;
			if (!speedOld)
			{
				if (want > topNow)
					want = topNow;
				RA3StepParams sp;
				sp.maxSpeed = topNow;
				sp.accelSeconds = m_template->m_ra3AccelerationSeconds;
				sp.brakeSeconds = m_template->m_ra3BrakingSeconds;
				sp.accelCap = m_maxAccel;
				sp.brakeCap = m_maxBraking;
				sp.stepsPerSecond = (Real)LOGICFRAMES_PER_SECOND;
				up = RA3MoverStep::accelPerStep(sp);
				down = RA3MoverStep::brakePerStep(sp);
			}
			// (S-E2b = SM-13 W-3d; r28 C, E1 + E3: 7DCFD0 case 2 toward the explicit point, never the hold circle; test18-1
			// f7172-f9301: over its master, still) after its take-off it hovers: the step goes to the take-off's top
			// (RA3JetAIUpdate::ra3Hover) and stops there (holdStep holds the step to the distance left). STAND-IN: 7DCFD0 case 2's
			// own step for WINGS on its point (r28 C 8-6) as holdStep's
			Coord3D hoverAt;
			const RA3JetAIUpdate *wjet = wai->getRA3JetAIUpdate();
			if (wjet != nullptr && wjet->ra3Hover(&hoverAt))
				spot = hoverAt;
			mover->holdStep(obj, spot, want, up, down);
			if (RA3PhysicsBehavior *ra3Phys = dynamic_cast<RA3PhysicsBehavior *>(physics))
				ra3Phys->ra3WakeForMoverPose();
			return;
		}
	}
	if (physics->isMotive() && obj->isAboveTerrain())	// no need to stop something that isn't moving (or is just sitting on the ground)
	{

			// aim for the spot on the opposite side of the circle.
		BodyDamageType bdt = obj->getBodyModule()->getDamageState();
		Real turnRadius = m_template->m_circlingRadius;
		if (turnRadius == 0.0f)
			turnRadius = calcMinTurnRadius(bdt, nullptr);

		// find the direction towards our "maintain pos"
		const Coord3D* pos = obj->getPosition();
		Real dx = m_maintainPos.x - pos->x;
		Real dy = m_maintainPos.y - pos->y;
		Real angleTowardMaintainPos =
				(isNearlyZero(dx) && isNearlyZero(dy)) ?
				obj->getOrientation() :
				DETMATH_atan2(dy, dx);

		// OpenCNC (Red Alert 3, IDA round 18 C 18.8.2, E1: 7D02D0; confirmed by round 19 C 19.9.1): the spot is
		// pi - pi/16 round from it (Zero Hour's pi - pi/8), 0.75 of the distance it is at now plus 0.25 of the radius
		// from the centre (Zero Hour's: the radius); a positive radius circles clockwise, as Zero Hour's. And (round 19
		// C 19.9.1, E1: 7D02D0 3274-3279) the heading is put straight onto the spot every frame, without the turn
		// rate's cap (6 degrees a frame for the leeched drone); then it flies on towards it. GGC_RA3_WINGS_CIRCLE_OLD=1:
		// as before (Zero Hour's spot, turned to at the turn rate)
		const Bool s_circleOld = GGC_LOGIC_ENV("GGC_RA3_WINGS_CIRCLE_OLD") && GGC_LOGIC_ENV("GGC_RA3_WINGS_CIRCLE_OLD")[0] == '1';
		const Bool ra3Circle = TheGlobalData->m_ra3Only && !s_circleOld;
		Real aimDir = ra3Circle ? (PI - PI/16) : (PI - PI/8);
		if (turnRadius < 0)
		{
			turnRadius = -turnRadius;
			aimDir = -aimDir;
		}
		angleTowardMaintainPos += aimDir;
		const Real spotDist = ra3Circle ? 0.75f * sqrtf(dx * dx + dy * dy) + 0.25f * turnRadius : turnRadius;

		// project a spot "radius" dist away from it, in that dir
		Coord3D desiredPos = m_maintainPos;
		desiredPos.x += Cos(angleTowardMaintainPos) * spotDist;
		desiredPos.y += Sin(angleTowardMaintainPos) * spotDist;
		if (ra3Circle)
		{
			const Real tx = desiredPos.x - pos->x, ty = desiredPos.y - pos->y;
			if (!isNearlyZero(tx) || !isNearlyZero(ty))
			{
				// OpenCNC (F10 third, IDA round 25 B D-3; the diagnosis GGC_RA3_FACING_LOG found this the writer): as a move
				// ends the maintain point is where the jet is, its heading is then the spot's behind it and the jet turned
				// round at once (169 degrees, twice in two frames: slaves f46 / f47). A WINGS locomotor with a least speed,
				// in the air, turns to the spot at most its turn rate a frame; within it, at once as before (7D02D0). Only
				// on the native aircraft path (rules 4: a SageMachine of an aircraft mode, F10; rules 2 / 3 as before).
				// GGC_RA3_WINGS_IDLE_FACING_OLD=1: at once always, as before
				Real heading = DETMATH_atan2(ty, tx);
				const Bool facingOld = GGC_LOGIC_ENV("GGC_RA3_WINGS_IDLE_FACING_OLD") && GGC_LOGIC_ENV("GGC_RA3_WINGS_IDLE_FACING_OLD")[0] == '1';
				AIUpdateInterface *ra3Ai = obj->getAI();
				const SageMachine *ra3Machine = ra3Ai != nullptr ? dynamic_cast<const SageMachine *>(ra3Ai->getRootStateMachine()) : nullptr;
				const Int ra3Mode = ra3Machine != nullptr ? ra3Machine->getMode() : -1;
				const Bool ra3NativeAir = ra3Mode == 1 || ra3Mode == 2 || ra3Mode == 4 || ra3Mode == 13 || ra3Mode == 14 || ra3Mode == 15 || ra3Mode == 16;
				if (!facingOld && ra3NativeAir && getMinSpeed() > 0 && obj->isAboveTerrain())
				{
					const Real turn = getMaxTurnRate(bdt);
					const Real off = stdAngleDiff(heading, obj->getOrientation());
					if (fabs(off) > turn)
						heading = normalizeAngle(obj->getOrientation() + (off > 0 ? turn : -turn));
				}
				ra3FacingLog(obj, heading, "maintainCurrentPositionWings (7D02D0's circle)");
				obj->setOrientation(heading);
			}
		}
		// OpenCNC (Red Alert 3's CirclingSpeed, test10): at that part of its top speed (the leeched drone circles its master
		// at 75, half its 150, though its least speed is all of it); none: at its least speed, as Zero Hour's
		const Real circlingSpeed = m_template->m_ra3CirclingSpeed > 0 ? getMaxSpeedForCondition(bdt) * m_template->m_ra3CirclingSpeed : getMinSpeed();
		moveTowardsPositionWings(obj, physics, desiredPos, 0, circlingSpeed);
	}
}

//-------------------------------------------------------------------------------------------------
void Locomotor::maintainCurrentPositionHover(Object* obj, PhysicsBehavior *physics)
{
	physics->setTurning(TURN_NONE);
	if (physics->isMotive())	// no need to stop something that isn't moving.
	{
		DEBUG_ASSERTCRASH(m_template->m_minSpeed == 0.0f, ("HOVER should always have zero minSpeeds (otherwise, they WING)"));

		BodyDamageType bdt = obj->getBodyModule()->getDamageState();
		Real maxAcceleration = getMaxAcceleration(bdt);
		Real actualSpeed = physics->getForwardSpeed2D();
		//
		// Stop
		//
		Real minSpeed = max( 1.0E-10f, getMinSpeed() );
		Real speedDelta = minSpeed - actualSpeed;
		if (fabs(speedDelta) > minSpeed)
		{
			Real mass = physics->getMass();
			Real acceleration = (speedDelta > 0.0f) ? maxAcceleration : -getBraking();
			Real accelForce = mass * acceleration;

			/*
				don't accelerate/brake more than necessary. do a quick calc to
				see how much force we really need to achieve our goal speed...
			*/
			Real maxForceNeeded = mass * speedDelta;
			if (fabs(accelForce) > fabs(maxForceNeeded))
				accelForce = maxForceNeeded;

			const Coord3D *dir = obj->getUnitDirectionVector2D();

			Coord3D force;
			force.x = accelForce * dir->x;
			force.y = accelForce * dir->y;
			force.z = 0.0f;

			// apply forces to object
			physics->applyMotiveForce( &force );
		}
	}

}

//-------------------------------------------------------------------------------------------------
void Locomotor::maintainCurrentPositionOther(Object* obj, PhysicsBehavior *physics)
{

	physics->setTurning(TURN_NONE);
	if (physics->isMotive())	// no need to stop something that isn't moving.
	{
		physics->scrubVelocity2D(0); // stop.
	}

}


//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------

//-------------------------------------------------------------------------------------------------
// OpenCNC (e7_surf) the union of its locomotors' Red Alert 3 surface bits (as m_validLocomotorSurfaces is of ours); 0: none given
UnsignedInt LocomotorSet::getValidRA3Surfaces() const
{
	UnsignedInt m = 0;
	for (size_t i = 0; i < m_locomotors.size(); ++i)
		if (m_locomotors[i] != nullptr && m_locomotors[i]->getLocomotorTemplate() != nullptr)
			m |= m_locomotors[i]->getLocomotorTemplate()->getRA3Surfaces();
	return m;
}

LocomotorSet::LocomotorSet()
{
	m_locomotors.clear();
	m_validLocomotorSurfaces = 0;
	m_downhillOnly = FALSE;

}

//-------------------------------------------------------------------------------------------------
LocomotorSet::LocomotorSet(const LocomotorSet& that)
{
	DEBUG_CRASH(("unimplemented"));
}

//-------------------------------------------------------------------------------------------------
LocomotorSet& LocomotorSet::operator=(const LocomotorSet& that)
{
	if (this != &that)
	{
		DEBUG_CRASH(("unimplemented"));
	}
	return *this;
}

//-------------------------------------------------------------------------------------------------
LocomotorSet::~LocomotorSet()
{
	clear();
}

// ------------------------------------------------------------------------------------------------
/** CRC */
// ------------------------------------------------------------------------------------------------
void LocomotorSet::crc( Xfer *xfer )
{

}

// ------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
// ------------------------------------------------------------------------------------------------
void LocomotorSet::xfer( Xfer *xfer )
{
	// version
	const XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	// count of vector
	UnsignedShort count = m_locomotors.size();
	xfer->xferUnsignedShort( &count );

	// data
	if (xfer->getXferMode() == XFER_SAVE)
	{
		for (LocomotorVector::iterator it = m_locomotors.begin(); it != m_locomotors.end(); ++it)
		{
			Locomotor* loco = *it;
			AsciiString name = loco->getTemplateName();
			xfer->xferAsciiString(&name);
			xfer->xferSnapshot(loco);
		}
	}
	else if (xfer->getXferMode() == XFER_LOAD)
	{
		// vector should be empty at this point
		if (m_locomotors.empty() == FALSE)
		{
			DEBUG_CRASH(( "LocomotorSet::xfer - vector is not empty, but should be" ));
			throw XFER_LIST_NOT_EMPTY;
		}

		for (UnsignedShort i = 0; i < count; ++i)
		{
			AsciiString name;
			xfer->xferAsciiString(&name);

			const LocomotorTemplate* lt = TheLocomotorStore->findLocomotorTemplate(NAMEKEY(name));
			if (lt == nullptr)
			{
				DEBUG_CRASH(( "LocomotorSet::xfer - template %s not found", name.str() ));
				throw XFER_UNKNOWN_STRING;
			}

			Locomotor* loco = TheLocomotorStore->newLocomotor(lt);
			xfer->xferSnapshot(loco);
			m_locomotors.push_back(loco);
		}
	}

	xfer->xferInt(&m_validLocomotorSurfaces);
	xfer->xferBool(&m_downhillOnly);

}

// ------------------------------------------------------------------------------------------------
/** Load post process */
// ------------------------------------------------------------------------------------------------
void LocomotorSet::loadPostProcess()
{

}

//-------------------------------------------------------------------------------------------------
void LocomotorSet::xferSelfAndCurLocoPtr(Xfer *xfer, Locomotor** loco)
{
	xfer->xferSnapshot(this);

	if (xfer->getXferMode() == XFER_SAVE)
	{
		AsciiString name;
		if (*loco)
			name = (*loco)->getTemplateName();
		xfer->xferAsciiString(&name);
	}
	else if (xfer->getXferMode() == XFER_LOAD)
	{
		AsciiString name;
		xfer->xferAsciiString(&name);

		if (name.isEmpty())
		{
			*loco = nullptr;
		}
		else
		{
			for (size_t i = 0; i < m_locomotors.size(); ++i)
			{
				if (m_locomotors[i]->getTemplateName() == name)
				{
					*loco = m_locomotors[i];
					return;
				}
			}

			DEBUG_CRASH(( "LocomotorSet::xfer - template %s not found", name.str() ));
			throw XFER_UNKNOWN_STRING;
		}
	}
}

//-------------------------------------------------------------------------------------------------
void LocomotorSet::clear()
{
	for (size_t i = 0; i < m_locomotors.size(); ++i)
	{
		deleteInstance(m_locomotors[i]);
	}
	m_locomotors.clear();
	m_validLocomotorSurfaces = 0;
	m_downhillOnly = FALSE;
}

//-------------------------------------------------------------------------------------------------
void LocomotorSet::addLocomotor(const LocomotorTemplate* lt)
{
	Locomotor* loco = TheLocomotorStore->newLocomotor(lt);
	if (loco)
	{
		m_locomotors.push_back(loco);
		m_validLocomotorSurfaces |= loco->getLegalSurfaces();
		if (loco->getIsDownhillOnly())
		{
			m_downhillOnly = TRUE;
		}
		else // Previous locos were gravity only, but this one isn't!
		{
			DEBUG_ASSERTCRASH(!m_downhillOnly,("LocomotorSet, YOU CAN NOT MIX DOWNHILL-ONLY LOCOMOTORS WITH NON-DOWNHILL-ONLY ONES."));
		}

	}
}

//-------------------------------------------------------------------------------------------------
Locomotor* LocomotorSet::findLocomotor(LocomotorSurfaceTypeMask t)
{
	for (LocomotorVector::iterator it = m_locomotors.begin(); it != m_locomotors.end(); ++it)
	{
		Locomotor* curLocomotor = *it;
		if (curLocomotor && (curLocomotor->getLegalSurfaces() & t))
			return curLocomotor;
	}
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, MC-1 L3): see Locomotor.h */
//-------------------------------------------------------------------------------------------------
Bool Locomotor::ra3OverWater744On()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_OVER_WATER_744_OLD");
	return Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, MC-1 L3; cell37.c 744000, E1): out of the water with the flag on: the flag, the model condition OVER_WATER
    and status 163 off; in the water with the flag off: all three on; else nothing */
//-------------------------------------------------------------------------------------------------
void Locomotor::ra3OverWater744( Object *obj )
{
	const Coord3D *at = obj->getPosition();
	const Bool underwater = TheTerrainLogic->isUnderwater( at->x, at->y );
	if( underwater == getFlag( OVER_WATER ) )
		return;
	setFlag( OVER_WATER, underwater );
	if( underwater )
		obj->setModelConditionState( MODELCONDITION_OVER_WATER );
	else
		obj->clearModelConditionState( MODELCONDITION_OVER_WATER );
	RA3WeaponStatuses::set( obj, "OVER_WATER", underwater );
}


