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

// PhysicsBehavior.cpp
// Simple rigid body physics
// Author: Michael S. Booth, November 2001

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

// please talk to MDC (x36804) before taking this out
#define NO_DEBUG_CRC

#include "Common/AudioEventRTS.h"
#include "Common/GameAudio.h"
#include "Common/GlobalData.h"
#include "Common/PerfTimer.h"
#include "Common/Player.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/FXList.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/RA3Mover.h"	// OpenCNC (rules 4, M2)
#include "GameLogic/RA3PushGame.h"	// OpenCNC (rules 4, M3)
#include "GameLogic/LogicPhysics.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"	// (PF-05b: Pathfinder::ra3Rules4Game)
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/CrushDie.h"		// for CrushEnum
#include "Common/UnitTrace.h"
#include "Common/LogicSwitch.h"	// OpenCNC (rules 4, PF-05: the stop drift)
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Object.h"
#include "GameClient/Drawable.h"	// (rules 4, E148 12-05, GOA-1: MC JUST_BUILT)
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/LogicRandomValue.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Module/RA3SpecialAbilityUpdate.h"	// (rules 4, E226 12-11, KNOCK_CANCEL_ABILITY) ra3CancelForFreeze
#include "GameLogic/Module/RA3ToggleAbilityUpdate.h"	// (E226 12-11) ra3FlowCancelForFreeze
#include "WWMath/quat.h"

const Real DEFAULT_MASS = 1.0f;

const Real DEFAULT_SHOCK_YAW = 0.05f;
const Real DEFAULT_SHOCK_PITCH = 0.025f;
const Real DEFAULT_SHOCK_ROLL = 0.025f;

const Real DEFAULT_FORWARD_FRICTION = 0.15f;
const Real DEFAULT_LATERAL_FRICTION = 0.15f;
const Real DEFAULT_Z_FRICTION = 0.8f;
const Real DEFAULT_AERO_FRICTION = 0.0f;

// Air friction used to be completely separate and unclamped, so this constant must be split.
// The fact it defaults to 0 shows it.
const Real MIN_AERO_FRICTION = 0.00f;
const Real MIN_NON_AERO_FRICTION = 0.01f;
const Real MAX_FRICTION = 0.99f;

const Real STUN_RELIEF_EPSILON = 0.5f;

// OpenCNC (rules 4, PF-05: the stop drift): GGC_RA3_STOP_DRIFT_OLD=1: the frame after the RA3 mover's last step integrates that
// step's move once more (ra3MoverPose clears it only after the integration), as before
static Bool ra3StopDriftOld()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_STOP_DRIFT_OLD");
	return v != nullptr && v[0] == '1';
}

/// OpenCNC (rules 4, E148 12-05, GOA-1 release list; a2 cal: Zero Hour's physics holds a HELD object still) the factory's HELD (a new
/// unit's JustBuiltTime: timed, with MC JUST_BUILT, not contained) does not stop its integration: the original's units move out
/// through it (R44A-13 / R45B-7 E3). GGC_RA3_JUSTBUILT_HELD_OLD=1: as before
static Bool ra3TimedHeldMoves( const Object *obj )
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_JUSTBUILT_HELD_OLD");
	return Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1') && obj->getDisabledUntil( DISABLED_HELD ) != FOREVER &&
		   obj->getContainedBy() == nullptr && obj->getDrawable() != nullptr &&
		   obj->getDrawable()->getModelConditionFlags().test( MODELCONDITION_JUST_BUILT );
}

// OpenCNC (rules 4, PF-05b: the stop keeps its step; the narrow fix of sub 37 / 40, e11subdiag 11-21): the frame after the
// RA3 mover's last step, a unit that has left the move (no path) stays where that step put it (PF-05's evidence, E3: the
// original's unit stands at 777DC0's last step), not moved back by the brake Zero Hour's locomotor applied against the
// velocity PF-05 cleared. In a rules-4 game (Pathfinder::ra3Rules4Game). GGC_RA3_STOP_KEEP_OLD=1: as before (PF-05 alone)
static Bool ra3StopKeepOn(Object *obj)
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_STOP_KEEP_OLD");
	if (v != nullptr && v[0] == '1')
		return FALSE;
	if (!Pathfinder::ra3Rules4Game())
		return FALSE;
	const AIUpdateInterface *ai = obj->getAI();
	return ai != nullptr && ai->getPath() == nullptr;
}

#include "Common/CRCDebug.h"
#include "WWMath/DetMath.h"	// OpenCNC (M1): the logic's transcendental functions

#define MOTIVE_FRAMES ((Int)(LOGICFRAMES_PER_SECOND / 3))

#define SLEEPY_PHYSICS


//-------------------------------------------------------------------------------------------------
static Real angleBetweenVectors(const Coord3D& inCurDir, const Coord3D& inGoalDir)
{
	Vector3 curDir;
	curDir.X = inCurDir.x;
	curDir.Y = inCurDir.y;
	curDir.Z = inCurDir.z;
	curDir.Normalize();

	Vector3 goalDir;
	goalDir.X = inGoalDir.x;
	goalDir.Y = inGoalDir.y;
	goalDir.Z = inGoalDir.z;
	goalDir.Normalize();

	// dot of two unit vectors is cos of angle between them.
	Real cosine = Vector3::Dot_Product(curDir, goalDir);

	// bound it in case of numerical error
	Real angleBetween = (Real)ACos(clamp(-1.0f, cosine, 1.0f));

	return angleBetween;
}

//-------------------------------------------------------------------------------------------------
static Real heightToSpeed(Real height)
{
	// don't bother trying to remember how far we've fallen; instead,
	// back-calc it from our speed & gravity... v = sqrt(2*g*h)
	return sqrt(fabs(2.0f * TheGlobalData->m_gravity * height));
}

//-------------------------------------------------------------------------------------------------
PhysicsBehaviorModuleData::PhysicsBehaviorModuleData()
{
	m_mass = DEFAULT_MASS;
	m_shockResistance = 0.0f;
	m_shockMaxYaw = DEFAULT_SHOCK_YAW;
	m_shockMaxPitch = DEFAULT_SHOCK_PITCH;
	m_shockMaxRoll = DEFAULT_SHOCK_ROLL;

	m_forwardFriction = DEFAULT_FORWARD_FRICTION;
	m_lateralFriction = DEFAULT_LATERAL_FRICTION;
	m_ZFriction = DEFAULT_Z_FRICTION;
	m_aerodynamicFriction = DEFAULT_AERO_FRICTION;
	m_centerOfMassOffset = 0.0f;
	m_allowBouncing = false;
	m_allowCollideForce = true;
	m_killWhenRestingOnGround = false;
	m_minFallSpeedForDamage = heightToSpeed(40.0f);
	m_fallHeightDamageFactor = 1.0f;	// was 10. now is 1.
	/*
		thru some bizarre editing mishap, we have been double-apply pitch/roll/yaw rates
		to objects for, well, a long time, it looks like. I have corrected that problem
		in the name of efficiency, but to maintain the same visual appearance without having
		to edit every freaking INI in the world at this point, I am just multiplying
		all the results by a factor so that the effect is the same (but with less execution time).
		I have put this factor into INI in the unlikely event we ever need to change it,
		but defaulting it to 2 is, in fact, the right thing for now... (srj)
	*/
	m_pitchRollYawFactor = 2.0f;
	m_gravityMult = 1.0f;
	// OpenCNC (P2): Red Alert 3's ballistic flight (m_ra3Shape has the XSD's defaults)
	m_ra3TumbleRandomly = false;
	m_ra3MaxRotationVelocity[0] = m_ra3MaxRotationVelocity[1] = m_ra3MaxRotationVelocity[2] = 360.0f;
	m_ra3OrientToFlightPath = false;
	m_ra3AllowBouncing = false;
	m_ra3BounceCount = 2;
	m_ra3GroundHitFX = nullptr;
	m_vehicleCrashesIntoBuildingWeaponTemplate = TheWeaponStore->findWeaponTemplate("VehicleCrashesIntoBuildingWeapon");
	m_vehicleCrashesIntoNonBuildingWeaponTemplate = TheWeaponStore->findWeaponTemplate("VehicleCrashesIntoNonBuildingWeapon");

}

//-------------------------------------------------------------------------------------------------
static void parseHeightToSpeed( INI* ini, void * /*instance*/, void *store, const void* /*userData*/ )
{
	// don't bother trying to remember how far we've fallen; instead,
	// back-calc it from our speed & gravity... v = sqrt(2*g*h)
	Real height = INI::scanReal(ini->getNextToken());
	*(Real *)store = heightToSpeed(height);
}

//-------------------------------------------------------------------------------------------------
static void parseFrictionPerSec( INI* ini, void * /*instance*/, void *store, const void* /*userData*/ )
{
	Real fricPerSec = INI::scanReal(ini->getNextToken());
	Real fricPerFrame = fricPerSec * SECONDS_PER_LOGICFRAME_REAL;
	*(Real *)store = fricPerFrame;
}

//-------------------------------------------------------------------------------------------------
/// OpenCNC (P2): n reals in a row (Red Alert 3's curve fields come in pairs, the rotation velocities in threes)
template <int N>
static void parseReals( INI* ini, void * /*instance*/, void *store, const void* /*userData*/ )
{
	for (int i = 0; i < N; ++i)
		((Real *)store)[i] = INI::scanReal(ini->getNextToken());
}

//-------------------------------------------------------------------------------------------------
/*static*/ void PhysicsBehaviorModuleData::buildFieldParse(MultiIniFieldParse& p)
{
  UpdateModuleData::buildFieldParse(p);

	static const FieldParse dataFieldParse[] =
	{
		{ "Mass",								INI::parsePositiveNonZeroReal,		nullptr, offsetof( PhysicsBehaviorModuleData, m_mass ) },

		{ "ShockResistance",		INI::parsePositiveNonZeroReal,		nullptr, offsetof( PhysicsBehaviorModuleData, m_shockResistance ) },
		{ "ShockMaxYaw",				INI::parsePositiveNonZeroReal,		nullptr, offsetof( PhysicsBehaviorModuleData, m_shockMaxYaw ) },
		{ "ShockMaxPitch",			INI::parsePositiveNonZeroReal,		nullptr, offsetof( PhysicsBehaviorModuleData, m_shockMaxPitch ) },
		{ "ShockMaxRoll",				INI::parsePositiveNonZeroReal,		nullptr, offsetof( PhysicsBehaviorModuleData, m_shockMaxRoll ) },

		{ "ForwardFriction",			parseFrictionPerSec,		nullptr, offsetof( PhysicsBehaviorModuleData, m_forwardFriction ) },
		{ "LateralFriction",			parseFrictionPerSec,		nullptr, offsetof( PhysicsBehaviorModuleData, m_lateralFriction ) },
		{ "ZFriction",						parseFrictionPerSec,		nullptr, offsetof( PhysicsBehaviorModuleData, m_ZFriction ) },
		{ "AerodynamicFriction",	parseFrictionPerSec,		nullptr, offsetof( PhysicsBehaviorModuleData, m_aerodynamicFriction ) },

		{ "CenterOfMassOffset",	INI::parseReal,		nullptr, offsetof( PhysicsBehaviorModuleData, m_centerOfMassOffset ) },
		{ "AllowBouncing",			INI::parseBool,		nullptr, offsetof( PhysicsBehaviorModuleData, m_allowBouncing ) },
		{ "AllowCollideForce",	INI::parseBool,		nullptr, offsetof( PhysicsBehaviorModuleData, m_allowCollideForce ) },
		{ "KillWhenRestingOnGround", INI::parseBool, nullptr, offsetof( PhysicsBehaviorModuleData, m_killWhenRestingOnGround) },

		{ "MinFallHeightForDamage",			parseHeightToSpeed,		nullptr, offsetof( PhysicsBehaviorModuleData, m_minFallSpeedForDamage) },
		{ "FallHeightDamageFactor",			INI::parseReal,		nullptr, offsetof( PhysicsBehaviorModuleData, m_fallHeightDamageFactor) },
		{ "PitchRollYawFactor",			INI::parseReal,		nullptr, offsetof( PhysicsBehaviorModuleData, m_pitchRollYawFactor) },
		{ "GravityMult",			INI::parseReal,		nullptr, offsetof( PhysicsBehaviorModuleData, m_gravityMult) },

		// OpenCNC (P2): Red Alert 3's ballistic flight (only its importer writes these)
		{ "RA3CurveHeights",				parseReals<2>,		nullptr, offsetof( PhysicsBehaviorModuleData, m_ra3Shape.firstHeight ) },
		{ "RA3CurveIndents",				parseReals<2>,		nullptr, offsetof( PhysicsBehaviorModuleData, m_ra3Shape.firstIndent ) },
		{ "RA3BounceHeights",				parseReals<2>,		nullptr, offsetof( PhysicsBehaviorModuleData, m_ra3Shape.bounceFirstHeight ) },
		{ "RA3BounceIndents",				parseReals<2>,		nullptr, offsetof( PhysicsBehaviorModuleData, m_ra3Shape.bounceFirstIndent ) },
		{ "RA3CurvePercentHeights",	parseReals<2>,		nullptr, offsetof( PhysicsBehaviorModuleData, m_ra3Shape.firstPercentHeight ) },
		{ "RA3CurveFlattenMinDist",	INI::parseReal,		nullptr, offsetof( PhysicsBehaviorModuleData, m_ra3Shape.flattenMinDist ) },
		{ "RA3IgnoreTerrainHeight",	INI::parseBool,		nullptr, offsetof( PhysicsBehaviorModuleData, m_ra3Shape.ignoreTerrainHeight ) },
		{ "RA3TumbleRandomly",			INI::parseBool,		nullptr, offsetof( PhysicsBehaviorModuleData, m_ra3TumbleRandomly ) },
		{ "RA3MaxRotationVelocity",	parseReals<3>,		nullptr, offsetof( PhysicsBehaviorModuleData, m_ra3MaxRotationVelocity ) },
		{ "RA3OrientToFlightPath",	INI::parseBool,		nullptr, offsetof( PhysicsBehaviorModuleData, m_ra3OrientToFlightPath ) },
		{ "RA3AllowBouncing",				INI::parseBool,		nullptr, offsetof( PhysicsBehaviorModuleData, m_ra3AllowBouncing ) },
		{ "RA3BounceCount",					INI::parseInt,		nullptr, offsetof( PhysicsBehaviorModuleData, m_ra3BounceCount ) },
		{ "RA3GroundHitFX",					INI::parseFXList,	nullptr, offsetof( PhysicsBehaviorModuleData, m_ra3GroundHitFX ) },

		{ "VehicleCrashesIntoBuildingWeaponTemplate", INI::parseWeaponTemplate, nullptr, offsetof(PhysicsBehaviorModuleData, m_vehicleCrashesIntoBuildingWeaponTemplate) },
		{ "VehicleCrashesIntoNonBuildingWeaponTemplate", INI::parseWeaponTemplate, nullptr, offsetof(PhysicsBehaviorModuleData, m_vehicleCrashesIntoNonBuildingWeaponTemplate) },

		{ nullptr, nullptr, nullptr, 0 }
	};
  p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------

const Real INVALID_VEL_MAG = -1.0f;

//-------------------------------------------------------------------------------------------------
PhysicsBehavior::PhysicsBehavior( Thing *thing, const ModuleData* moduleData ) : UpdateModule( thing, moduleData )
{
	m_accel.zero();
	m_prevAccel = m_accel;
	m_vel.zero();
	m_velMag = 0.0f;
	m_yawRate = 0.0f;
	m_rollRate = 0.0f;
	m_pitchRate = 0.0f;
	m_mass = getPhysicsBehaviorModuleData()->m_mass;
	m_motiveForceExpires = 0;
	m_ra3MotiveAccel.zero();
	m_ra3MotiveFrame = 0;

	m_flags = 0;
	m_extraBounciness = 0.0f;
	m_extraFriction = 0.0f;

	m_currentOverlap = INVALID_ID;
	m_previousOverlap = INVALID_ID;
	m_lastCollidee = INVALID_ID;

	m_ignoreCollisionsWith = INVALID_ID;

	setAllowBouncing(getPhysicsBehaviorModuleData()->m_allowBouncing);
	setAllowCollideForce(getPhysicsBehaviorModuleData()->m_allowCollideForce);

	m_pui = nullptr;
	m_bounceSound = nullptr;
	m_ra3Flight = nullptr;
	m_ra3CrushKillFrame = 0;
	m_ra3CrushKiller = INVALID_ID;

#ifdef SLEEPY_PHYSICS
	setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
#endif
}

//-------------------------------------------------------------------------------------------------
static ProjectileUpdateInterface* getPui(Object* obj)
{
	if (!obj->isKindOf(KINDOF_PROJECTILE))
		return nullptr;

	ProjectileUpdateInterface* objPui = nullptr;
	for (BehaviorModule** u = obj->getBehaviorModules(); *u; ++u)
	{
		if ((objPui = (*u)->getProjectileUpdateInterface()) != nullptr)
			return objPui;
	}
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
void PhysicsBehavior::onObjectCreated()
{
	m_pui = getPui(getObject());
}

//-------------------------------------------------------------------------------------------------
PhysicsBehavior::~PhysicsBehavior()
{
	delete m_ra3Flight;
	m_ra3Flight = nullptr;
}

// ================================================================================================================
// OpenCNC (the four-line plan, P2): Red Alert 3's ballistic flight. claude/P2弹道运动规格.md (IDA round 11, batch 2:
// 757840 the launch, 6F4210 the curve, 7D64E0 the step, 7CE130 a curve's end, 7CDF30 a bounce, 7BA340 the end of it all,
// 6F4050 the tumbling, 771420 the launch by velocity). The arithmetic is GameLogic/RA3Ballistic.h (unit test:
// ra3ballistic_test). Not here (the callers do these as before): the shock mode's lying and getting up (757950: ShockEffect
// keeps its paralysis, timed by the flight's length), the object bits of 7CE130 / 7BA340 whose meaning is open (§5.2), the
// AI check at the end (§5.4); 6A75A0 (the target's correction, not read) stands in as kept on the map, 85A780 (water?) not
// applied.
// ================================================================================================================

struct PhysicsBehavior::RA3Flight
{
	std::vector<RA3Ballistic::Vec> pts;	///< +40: the samples (none: not flying)
	Coord3D start, end;									///< +56, +68
	Real omega[3] = { 0, 0, 0 };				///< +80: the tumbling, radians a logic frame
	Real angle[3] = { 0, 0, 0 };				///< +92: the angles it has tumbled through (along its way)
	Matrix3D startMtx = Matrix3D(true);	///< +104 (with matrixLerp)
	Matrix3D endMtx = Matrix3D(true);		///< +152
	Real speed = 0;											///< +200
	Real apex = 0;											///< +204: the drop plus the apex (a bounce's next apex)
	Int count = 0;											///< +208: the samples' number
	UnsignedInt index = 0;							///< +212: the next sample
	Int bounces = 0;										///< +216
	Bool forceBounce = FALSE;						///< +225
	Bool killOnLand = FALSE;						///< +227
	Bool nearEnd = FALSE;								///< +228 (who sets it is open: §5.3)
	Bool frozen = FALSE;								///< +240
	Bool matrixLerp = FALSE;						///< +241
	Bool tumble = FALSE;								///< +242
	Bool orient = FALSE;								///< (OpenCNC) along its way as OrientToFlightPath
	Bool releaseHeld = FALSE;						///< (OpenCNC) DISABLED_HELD and LIFTED_INTO_AIR off when it lands
	ObjectID launcher = INVALID_ID;			///< +232
	const WeaponTemplate *landWeapon = nullptr;	///< +236
	UnsignedInt launchFrame = 0;				///< (OpenCNC) launched this frame: its update waits for the next

	RA3Flight() { start.zero(); end.zero(); }
};

namespace
{
Bool ra3BallisticLog()
{
	static const Bool on = getenv("GGC_RA3_BALLISTICLOG") != nullptr && getenv("GGC_RA3_BALLISTICLOG")[0] == '1';
	return on;
}

RA3Ballistic::Vec ra3Vec(const Coord3D &c)
{
	RA3Ballistic::Vec v;
	v.x = c.x;
	v.y = c.y;
	v.z = c.z;
	return v;
}

Coord3D ra3Coord(const RA3Ballistic::Vec &v)
{
	Coord3D c;
	c.x = v.x;
	c.y = v.y;
	c.z = v.z;
	return c;
}

/// 6D4010 (§1.10): (dt * dt) * -64, worked out once
Real ra3Gravity()
{
	static Real g = 0.0f;
	static Bool known = FALSE;
	if (!known)
	{
		g = RA3Ballistic::gravity(1.0f / (Real)LOGICFRAMES_PER_SECOND);
		known = TRUE;
	}
	return g;
}

/// 51D7A0 / 51D880 / 51D960: m times a rotation about its x, y or z (DetMath's sine and cosine)
void ra3RotX(Matrix3D &m, Real a) { m.Rotate_X(DETMATH_sinf(a), DETMATH_cosf(a)); }
void ra3RotY(Matrix3D &m, Real a) { m.Rotate_Y(DETMATH_sinf(a), DETMATH_cosf(a)); }
void ra3RotZ(Matrix3D &m, Real a) { m.Rotate_Z(DETMATH_sinf(a), DETMATH_cosf(a)); }

/// 99AF30: the translation linear, the rotation a slerp of their quaternions (Matrix3D::Lerp with DetMath)
void ra3LerpMatrix(const Matrix3D &a, const Matrix3D &b, Real t, Matrix3D &out)
{
	const Vector3 pa = a.Get_Translation(), pb = b.Get_Translation();
	const Vector3 pos(pa.X + (pb.X - pa.X) * t, pa.Y + (pb.Y - pa.Y) * t, pa.Z + (pb.Z - pa.Z) * t);
	const Quaternion p = Build_Quaternion(a), q = Build_Quaternion(b);
	Real cosT = p.X * q.X + p.Y * q.Y + p.Z * q.Z + p.W * q.W;
	Bool flip = FALSE;
	if (cosT < 0.0f)
	{
		cosT = -cosT;
		flip = TRUE;
	}
	Real beta, alpha = t;
	if (1.0f - cosT < WWMATH_EPSILON * WWMATH_EPSILON)
		beta = 1.0f - alpha;
	else
	{
		const Real theta = DETMATH_acosf(cosT > 1.0f ? 1.0f : cosT);
		const Real inv = 1.0f / DETMATH_sinf(theta);
		beta = DETMATH_sinf(theta - alpha * theta) * inv;
		alpha = DETMATH_sinf(alpha * theta) * inv;
	}
	if (flip)
		alpha = -alpha;
	Quaternion r;
	r.X = beta * p.X + alpha * q.X;
	r.Y = beta * p.Y + alpha * q.Y;
	r.Z = beta * p.Z + alpha * q.Z;
	r.W = beta * p.W + alpha * q.W;
	out.Set(r, pos);
}

/// the ground (or bridge) under (x, y) on the layer its height picks (TheTerrainLogic vt 0x1C)
Real ra3LayerGround(Real x, Real y, Real z)
{
	Coord3D at;
	at.x = x;
	at.y = y;
	at.z = z;
	const PathfindLayerEnum layer = TheTerrainLogic->getLayerForDestination(&at);
	return TheTerrainLogic->getLayerHeight(x, y, layer, nullptr, true);
}
} // namespace

//-------------------------------------------------------------------------------------------------
/*static*/ Bool PhysicsBehavior::ra3Ballistic(const Object *obj)
{
	return obj != nullptr && LogicPhysics::ballisticFlight(obj);
}

//-------------------------------------------------------------------------------------------------
PhysicsBehavior::RA3Flight &PhysicsBehavior::ra3Flight()
{
	if (m_ra3Flight == nullptr)
		m_ra3Flight = new RA3Flight;
	return *m_ra3Flight;
}

Bool PhysicsBehavior::ra3InFlight() const { return m_ra3Flight != nullptr && !m_ra3Flight->pts.empty(); }
void PhysicsBehavior::ra3SetTumble(Bool on) { ra3Flight().tumble = on; }
void PhysicsBehavior::ra3SetKillOnLand() { ra3Flight().killOnLand = TRUE; }
void PhysicsBehavior::ra3SetOrientToFlight(Bool on) { ra3Flight().orient = on; }
void PhysicsBehavior::ra3SetReleaseHeldOnLand() { ra3Flight().releaseHeld = TRUE; }

//-------------------------------------------------------------------------------------------------
UnsignedInt PhysicsBehavior::ra3FlightFramesLeft() const
{
	if (!ra3InFlight())
		return 0;
	const UnsignedInt n = (UnsignedInt)m_ra3Flight->pts.size();
	return n >= m_ra3Flight->index ? n - m_ra3Flight->index + 1 : 1;
}

//-------------------------------------------------------------------------------------------------
/** 6F4050 (§1.11): with tumbling, random rates up to Max?RotationVelocity (degrees a second) about x, y, z (the logic's
	random numbers, in that order), the angles back to 0 */
//-------------------------------------------------------------------------------------------------
void PhysicsBehavior::ra3InitTumble()
{
	RA3Flight &f = ra3Flight();
	const PhysicsBehaviorModuleData *d = getPhysicsBehaviorModuleData();
	if (!f.tumble && !d->m_ra3TumbleRandomly)
		return;
	const UnsignedInt fpsI = (UnsignedInt)(Int64)(1.0f * (Real)LOGICFRAMES_PER_SECOND);	// (GameLogic +0x1BC: 1)
	const Real fps = (Real)fpsI;
	for (Int i = 0; i < 3; ++i)
	{
		const Real w = ((d->m_ra3MaxRotationVelocity[i] * 0.0055555557f) * 3.1415927f) * (1.0f / fps);
		f.omega[i] = GameLogicRandomValueReal(-w, w);
	}
	f.angle[0] = f.angle[1] = f.angle[2] = 0.0f;
}

//-------------------------------------------------------------------------------------------------
/** 6F4210 (§1.1, §1.2): the curve from start to end (the ground's highest along it from the partition's estimate), its
	samples */
//-------------------------------------------------------------------------------------------------
void PhysicsBehavior::ra3BuildCurve(Bool recount, Real apex)
{
	RA3Flight &f = ra3Flight();
	const RA3Ballistic::Shape &shape = getPhysicsBehaviorModuleData()->m_ra3Shape;
	Real terrainMax = 0.0f;
	if (!shape.ignoreTerrainHeight)
	{
		// (vt 0x4C, "the terrain line maximum height": the partition's estimate stands in)
		Real lo = 0.0f, hi = 0.0f;
		Coord2D loAt, hiAt;
		if (ThePartitionManager && ThePartitionManager->estimateTerrainExtremesAlongLine(f.start, f.end, &lo, &hi, &loAt, &hiAt))
			terrainMax = hi;
		else
		{
			const Real a = TheTerrainLogic->getGroundHeight(f.start.x, f.start.y);
			const Real b = TheTerrainLogic->getGroundHeight(f.end.x, f.end.y);
			terrainMax = a > b ? a : b;
		}
	}
	RA3Ballistic::Vec cp[4];
	RA3Ballistic::controlPoints(shape, ra3Vec(f.start), ra3Vec(f.end), apex, f.bounces != 0, f.nearEnd != 0, terrainMax, cp,
		&f.apex);
	double length = 0.0;
	if (recount)
	{
		length = RA3Ballistic::approximateLength(cp);
		f.count = RA3Ballistic::sampleCount(length, f.speed);
	}
	else if (f.count < 3)
		f.count = 3;
	RA3Ballistic::samples(cp, f.count, f.pts);
	if (ra3BallisticLog())
		fprintf(stderr, "[ra3ballistic] frame %u %u %s: %s from %.1f %.1f %.1f to %.1f %.1f %.1f apex %.2f speed %.3f, P1 %.1f %.1f %.1f "
			"P2 %.1f %.1f %.1f, ground %.1f, length %.1f, %d samples\n", TheGameLogic->getFrame(), (unsigned)getObject()->getID(),
			getObject()->getTemplate()->getName().str(), f.bounces ? "bounce" : "curve", f.start.x, f.start.y, f.start.z, f.end.x,
			f.end.y, f.end.z, apex, f.speed, cp[1].x, cp[1].y, cp[1].z, cp[2].x, cp[2].y, cp[2].z, terrainMax, length, f.count);
}

//-------------------------------------------------------------------------------------------------
/** 757840 (§1.4): to target with the apex and the speed; its first two samples at once, then one a frame */
//-------------------------------------------------------------------------------------------------
Bool PhysicsBehavior::ra3LaunchCurve(const Coord3D &target, Real apex, Real speed, Object *launcher, const WeaponTemplate *landWeapon)
{
	Object *obj = getObject();
	// (contained: not thrown; the original lets some containers' passengers be: open, §5.5)
	if (obj->getContainedBy() != nullptr)
		return FALSE;
	RA3Flight &f = ra3Flight();
	f.end = target;
	f.start = *obj->getPosition();
	f.speed = speed;
	ra3BuildCurve(TRUE, apex);
	f.index = 0;
	ra3InitTumble();
	if (launcher)
		f.launcher = launcher->getID();
	if (landWeapon)
		f.landWeapon = landWeapon;
	// (no forces meanwhile)
	m_vel.zero();
	m_accel.zero();
	m_prevAccel.zero();
	m_velMag = INVALID_VEL_MAG;
	m_yawRate = m_pitchRate = m_rollRate = 0.0f;
	// (two updates at once, the pose kept between them for the drawing: here the drawing interpolates from where it was)
	ra3Step();
	ra3Step();
	f.launchFrame = TheGameLogic->getFrame();
	setWakeFrame(obj, UPDATE_SLEEP_NONE);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E226 12-11, the third cycle's L2: KNOCK_CANCEL_ABILITY) see ra3LaunchWithVelocity */
//-------------------------------------------------------------------------------------------------
static void ra3KnockCancelAbilities(Object *obj)
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_KNOCK_CANCEL_ABILITY_OLD");
	if (!TheGlobalData->m_ra3Only || !Pathfinder::ra3Rules4Game() || (old != nullptr && old[0] == '1'))
		return;
	// (771420 tests status 73 first; 727AC0 -> 6F6040 itself calls off only the family's machines in 99 .. 102, the ones that put 73 on:
	// 758730 / 774230. Ours: the toggles' flow puts 73 on, RA3SpecialAbilityUpdate's stages do not (STAND-IN), so each module's own
	// stage is the test, as SDT_ENTER's)
	const Bool sa = RA3SpecialAbilityUpdate::ra3CancelForFreeze(obj);
	const Bool tg = RA3ToggleAbilityUpdate::ra3FlowCancelForFreeze(obj);
	static const Bool log = getenv("GGC_RA3_KNOCK_LOG") != nullptr && getenv("GGC_RA3_KNOCK_LOG")[0] == '1';
	if (log && (sa || tg))
		fprintf(stderr, "[ra3knock] frame %u %s %u: thrown: abilities called off:%s%s\n", TheGameLogic->getFrame(),
			obj->getTemplate()->getName().str(), (unsigned)obj->getID(), sa ? " ability" : "", tg ? " toggle" : "");
}

//-------------------------------------------------------------------------------------------------
/** 771420 (§1.12): thrown with velocity v */
//-------------------------------------------------------------------------------------------------
Coord3D PhysicsBehavior::ra3LaunchWithVelocity(const Coord3D &v, Object *launcher, const WeaponTemplate *landWeapon, Bool randomYaw)
{
	Object *obj = getObject();
	const Coord3D pos = *obj->getPosition();
	if (obj->getContainedBy() != nullptr)
		return pos;
	const PhysicsBehaviorModuleData *d = getPhysicsBehaviorModuleData();
	// OpenCNC (rules 4, E226 12-11, the third cycle's L2: KNOCK_CANCEL_ABILITY; R49-12, r49_result_B-cont 10-1: 771420 calls 727AC0 at
	// 7714B9 when the object has status 73 SPECIAL_ABILITY_PACKING_UNPACKING_OR_USING, after its tumble's draws (6F4050) and before its
	// AI's give-back (76D5D0 + command 45), E2 + E1; 727AC0 is the freeze's own call off, SDT_ENTER) thrown: its abilities unpacking ..
	// packing up called off (ra3KnockCancelAbilities). STAND-IN: before our tumble's draws (the calling off draws none).
	// GGC_RA3_KNOCK_CANCEL_ABILITY_OLD=1: not
	ra3KnockCancelAbilities(obj);
	// (IDA round 14, 14.3.1) its AI first: its stored command becomes the pending one
	if (AIUpdateInterface *ai = obj->getAI())
		ai->ra3OnThrown();
	ra3InitTumble();	// (and 757840 again: six random numbers, the last three kept)
	const Real ground = TheTerrainLogic->getLayerHeight(pos.x, pos.y, obj->getLayer(), nullptr, true);
	const Int maxSteps = (Int)(Int64)(1.0f * (Real)LOGICFRAMES_PER_SECOND * 3.0f);
	const RA3Ballistic::VelocityLaunch l = RA3Ballistic::velocityLaunch(ra3Vec(v), pos.z - ground, d->m_gravityMult,
		ra3Gravity(), maxSteps);
	Coord3D tgt;
	tgt.x = pos.x + l.disp.x;
	tgt.y = pos.y + l.disp.y;
	tgt.z = pos.z + l.disp.z;
	// (6A75A0, not read: on the map)
	Region3D extent;
	TheTerrainLogic->getExtent(&extent);
	tgt.x = tgt.x < extent.lo.x ? extent.lo.x : (tgt.x > extent.hi.x ? extent.hi.x : tgt.x);
	tgt.y = tgt.y < extent.lo.y ? extent.lo.y : (tgt.y > extent.hi.y ? extent.hi.y : tgt.y);
	tgt.z = ra3LayerGround(tgt.x, tgt.y, tgt.z + 10.0f);
	if (randomYaw)
	{
		RA3Flight &f = ra3Flight();
		const Real yaw = GameLogicRandomValueReal(0.0f, 6.2831855f);
		Matrix3D end(true);
		ra3RotZ(end, yaw);
		end.Set_Translation(Vector3(tgt.x, tgt.y, tgt.z));
		f.startMtx = *obj->getTransformMatrix();
		f.endMtx = end;
		f.matrixLerp = TRUE;
	}
	if (ra3BallisticLog())
		fprintf(stderr, "[ra3ballistic] frame %u %u: thrown v %.3f %.3f %.3f from %.1f up: down %d, up %d, T %.0f, apex %.2f, speed %.3f%s\n",
			TheGameLogic->getFrame(), (unsigned)obj->getID(), v.x, v.y, v.z, pos.z - ground, l.nDown, l.up, l.T, l.H, l.speed,
			randomYaw ? ", random heading" : "");
	ra3LaunchCurve(tgt, l.H, l.speed, launcher, landWeapon);
	return tgt;
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime PhysicsBehavior::ra3FlightUpdate()
{
	RA3Flight &f = *m_ra3Flight;
	// (launched this frame: its two first steps are taken)
	if (f.launchFrame == TheGameLogic->getFrame())
		return UPDATE_SLEEP_NONE;
	ra3Step();
	m_vel.zero();
	m_accel.zero();
	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
/** 7D64E0 (§1.5) without the shock timer: the next sample; along its way, tumbling, or the matrices interpolated */
//-------------------------------------------------------------------------------------------------
void PhysicsBehavior::ra3Step()
{
	RA3Flight &f = *m_ra3Flight;
	if (f.frozen)
		return;
	const UnsignedInt cnt = (UnsignedInt)f.pts.size();
	if (f.index >= cnt)
	{
		ra3CurveEnd();
		return;
	}
	Object *obj = getObject();
	const PhysicsBehaviorModuleData *d = getPhysicsBehaviorModuleData();
	const Coord3D p = ra3Coord(f.pts[f.index]);
	const Bool tumbling = f.tumble || d->m_ra3TumbleRandomly;
	Bool placed = FALSE;
	if ((d->m_ra3OrientToFlightPath || f.orient) && f.index > 0)
	{
		const RA3Ballistic::Vec &q = f.pts[f.index - 1];
		Vector3 dir(p.x - q.x, p.y - q.y, p.z - q.z);
		if (f.bounces > 0)
			dir.Z = ra3Gravity() * d->m_gravityMult * 100.0f;
		const Real l2 = dir.Z * dir.Z + dir.X * dir.X + dir.Y * dir.Y;
		if (l2 > 9.9999997e-5f)
		{
			const Real inv = 1.0f / sqrtf(l2);
			dir.X *= inv;
			dir.Y *= inv;
			dir.Z *= inv;
			Matrix3D m;
			m.buildTransformMatrix(Vector3(p.x, p.y, p.z), dir);
			if (tumbling)
			{
				f.angle[0] += f.omega[0];
				f.angle[1] = f.omega[1] + f.angle[1];
				f.angle[2] = f.omega[2] + f.angle[2];
				ra3RotZ(m, f.angle[2]);
				ra3RotY(m, f.angle[1]);
				ra3RotX(m, f.angle[0]);
			}
			obj->setTransformMatrix(&m);
			placed = TRUE;
		}
	}
	if (!placed)
	{
		if (tumbling)
		{
			// (a little more each frame on top of how it is)
			Matrix3D m = *obj->getTransformMatrix();
			ra3RotZ(m, f.omega[2]);
			ra3RotY(m, f.omega[1]);
			ra3RotX(m, f.omega[0]);
			obj->setTransformMatrix(&m);
		}
		obj->setPosition(&p);
	}
	if (f.matrixLerp)
	{
		// (over the position: straight on from the start to the end's, which it reaches at the end)
		Matrix3D m;
		ra3LerpMatrix(f.startMtx, f.endMtx, (Real)f.index / (Real)cnt, m);
		obj->setTransformMatrix(&m);
	}
	++f.index;
}

//-------------------------------------------------------------------------------------------------
/** 7CE130 (§1.6): a curve has ended: the ground FX, then a bounce or the end */
//-------------------------------------------------------------------------------------------------
void PhysicsBehavior::ra3CurveEnd()
{
	RA3Flight &f = *m_ra3Flight;
	if (f.pts.empty())
		return;
	const PhysicsBehaviorModuleData *d = getPhysicsBehaviorModuleData();
	if (d->m_ra3GroundHitFX)
		FXList::doFXPos(d->m_ra3GroundHitFX, getObject()->getPosition());
	if ((f.forceBounce || d->m_ra3AllowBouncing) && f.bounces < d->m_ra3BounceCount)
		ra3Bounce();
	else
		ra3Finish(FALSE);
	f.nearEnd = FALSE;
}

//-------------------------------------------------------------------------------------------------
/** 7CDF30 (§1.7): on, half as far again the way it was going, apex x 0.35, speed x 0.85, tumbling x 0.35 */
//-------------------------------------------------------------------------------------------------
void PhysicsBehavior::ra3Bounce()
{
	RA3Flight &f = *m_ra3Flight;
	++f.bounces;
	const size_t cnt = f.pts.size();
	if (cnt < 2)
	{
		ra3Finish(FALSE);
		return;
	}
	Object *obj = getObject();
	Real dx = f.pts[cnt - 1].x - f.pts[cnt - 2].x, dy = f.pts[cnt - 1].y - f.pts[cnt - 2].y;
	const Real l2 = dx * dx + dy * dy;
	if (l2 > 1e-4f)
	{
		const Real inv = 1.0f / sqrtf(l2);
		dx *= inv;
		dy *= inv;
	}
	const Real ex = f.end.x - f.start.x, ey = f.end.y - f.start.y;
	const Real half = (Real)(sqrt((double)ex * ex + (double)ey * ey) * 0.5);
	const Coord3D *at = obj->getPosition();
	Coord3D to;
	to.x = half * dx + at->x;
	to.y = dy * half + at->y;
	to.z = ra3LayerGround(to.x, to.y, at->z);
	if (ra3BallisticLog())
		fprintf(stderr, "[ra3ballistic] frame %u %u: bounce %d\n", TheGameLogic->getFrame(), (unsigned)obj->getID(), f.bounces);
	ra3LaunchCurve(to, f.apex * 0.35f, f.speed * 0.85f, nullptr, nullptr);
	if (f.tumble || getPhysicsBehaviorModuleData()->m_ra3TumbleRandomly)
		for (Int i = 0; i < 3; ++i)
			f.omega[i] *= 0.35f;
}

//-------------------------------------------------------------------------------------------------
/** 7BA340 (§1.8): the flight is over: the end matrix (interpolated), death where it lands, the landing weapon */
//-------------------------------------------------------------------------------------------------
void PhysicsBehavior::ra3Finish(Bool keepMatrix)
{
	RA3Flight &f = *m_ra3Flight;
	Object *obj = getObject();
	f.pts.clear();
	f.index = 0;
	if (f.matrixLerp)
	{
		f.matrixLerp = FALSE;
		if (!keepMatrix)
			obj->setTransformMatrix(&f.endMtx);
	}
	f.bounces = 0;
	if (ra3BallisticLog())
		fprintf(stderr, "[ra3ballistic] frame %u %u: landed at %.1f %.1f %.1f%s\n", TheGameLogic->getFrame(), (unsigned)obj->getID(),
			obj->getPosition()->x, obj->getPosition()->y, obj->getPosition()->z, keepMatrix ? " (taken out of its flight)" : "");
	if (f.releaseHeld)
	{
		f.releaseHeld = FALSE;
		obj->clearDisabled(DISABLED_HELD);
		RA3WeaponStatuses::set(obj, "LIFTED_INTO_AIR", FALSE);
		// OpenCNC (Empire Playtest-2 E7, IDA 0x007D6100 / 0x007D6370 -> 0x00745A50): letGo() launches dropped units on a ballistic
		// fall with STUNNED_FLAILING still active in mid-air; clear STUNNED_FLAILING and IMPENDING_DOOM once the fall finishes/aborts.
		const char *flailClearOld = GGC_LOGIC_ENV("GGC_RA3_YURIKO_DROP_FLAIL_CLEAR_OLD");
		if (TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() &&
		    !(flailClearOld != nullptr && flailClearOld[0] == '1'))
		{
			obj->clearModelConditionState(MODELCONDITION_STUNNED_FLAILING);
			obj->clearModelConditionState(MODELCONDITION_IMPENDING_DOOM);
		}
	}
	if (keepMatrix)
	{
		f.launcher = INVALID_ID;
		return;
	}
	// (as integrateMotion's ground hit: a stunned one lies now; it may fall no further)
	setFlag(ALLOW_TO_FALL, false);
	if (getFlag(IS_STUNNED) ||
	    (LogicPhysics::liesUntilStandUp(obj) && obj->getRA3StandUpFrame() && obj->ra3KnockLies()))	// (E226 12-11: KNOCKDOWN_NODISABLE)
	{
		obj->clearModelConditionState(MODELCONDITION_STUNNED_FLAILING);
		obj->setModelConditionState(MODELCONDITION_STUNNED);
	}
	if ((f.killOnLand || getPhysicsBehaviorModuleData()->m_killWhenRestingOnGround) && !obj->isEffectivelyDead())
		obj->kill();
	if (f.landWeapon)
	{
		const WeaponTemplate *w = f.landWeapon;
		f.landWeapon = nullptr;
		Object *from = TheGameLogic->findObjectByID(f.launcher);
		if (TheWeaponStore && !obj->isDestroyed())
			TheWeaponStore->createAndFireTempWeapon(w, from ? from : obj, obj);
	}
	// OpenCNC (rules 4, IDA displacement package 1: 0x7BA340 lines 564-573 -> 0x70CEB0, E1 + E2): after the landing weapon,
	// non-IMMOBILE object with AI checks 0x70CEB0 (&reclassifyLayer = 1); no valid locomotor surface kills by 0x79EA50(6, 1,
	// launcher). GGC_RA3_LANDING_SURFACE_KILL_OLD=1: HEAD.
	if (TheAI && !obj->isDestroyed() && !obj->isEffectivelyDead())
		TheAI->pathfinder()->ra3CheckLandingSurfaceOrKill(obj, f.launcher, TRUE);
	f.launcher = INVALID_ID;
}

//-------------------------------------------------------------------------------------------------
void PhysicsBehavior::ra3AbortFlight()
{
	if (ra3InFlight())
		ra3Finish(TRUE);
}

//-------------------------------------------------------------------------------------------------
/** the flight in a save (version 3: Red Alert 3's objects only) */
//-------------------------------------------------------------------------------------------------
void PhysicsBehavior::ra3XferFlight(Xfer *xfer)
{
	Bool has = m_ra3Flight != nullptr;
	xfer->xferBool(&has);
	if (!has)
		return;
	RA3Flight &f = ra3Flight();
	UnsignedInt n = (UnsignedInt)f.pts.size();
	xfer->xferUnsignedInt(&n);
	if (xfer->getXferMode() == XFER_LOAD)
		f.pts.resize(n);
	for (RA3Ballistic::Vec &v : f.pts)
	{
		xfer->xferReal(&v.x);
		xfer->xferReal(&v.y);
		xfer->xferReal(&v.z);
	}
	xfer->xferCoord3D(&f.start);
	xfer->xferCoord3D(&f.end);
	for (Int i = 0; i < 3; ++i)
	{
		xfer->xferReal(&f.omega[i]);
		xfer->xferReal(&f.angle[i]);
	}
	xfer->xferMatrix3D(&f.startMtx);
	xfer->xferMatrix3D(&f.endMtx);
	xfer->xferReal(&f.speed);
	xfer->xferReal(&f.apex);
	xfer->xferInt(&f.count);
	xfer->xferUnsignedInt(&f.index);
	xfer->xferInt(&f.bounces);
	xfer->xferBool(&f.forceBounce);
	xfer->xferBool(&f.killOnLand);
	xfer->xferBool(&f.nearEnd);
	xfer->xferBool(&f.frozen);
	xfer->xferBool(&f.matrixLerp);
	xfer->xferBool(&f.tumble);
	xfer->xferBool(&f.orient);
	xfer->xferBool(&f.releaseHeld);
	xfer->xferObjectID(&f.launcher);
	AsciiString w = f.landWeapon ? f.landWeapon->getName() : AsciiString::TheEmptyString;
	xfer->xferAsciiString(&w);
	if (xfer->getXferMode() == XFER_LOAD)
		f.landWeapon = w.isEmpty() ? nullptr : TheWeaponStore->findWeaponTemplate(w);
	xfer->xferUnsignedInt(&f.launchFrame);
}

//-------------------------------------------------------------------------------------------------
void PhysicsBehavior::setIgnoreCollisionsWith(const Object* obj)
{
	m_ignoreCollisionsWith = obj ? obj->getID() : INVALID_ID;
}

//-------------------------------------------------------------------------------------------------
Bool PhysicsBehavior::isIgnoringCollisionsWith(ObjectID id) const
{
	return id != INVALID_ID && id == m_ignoreCollisionsWith;
}

//-------------------------------------------------------------------------------------------------
Real PhysicsBehavior::getAerodynamicFriction() const
{
	Real f = getPhysicsBehaviorModuleData()->m_aerodynamicFriction + m_extraFriction;
	if (f < MIN_AERO_FRICTION) f = MIN_AERO_FRICTION;
	if (f > MAX_FRICTION) f = MAX_FRICTION;
	return f;
}

//-------------------------------------------------------------------------------------------------
Real PhysicsBehavior::getForwardFriction() const
{
	Real f = getPhysicsBehaviorModuleData()->m_forwardFriction + m_extraFriction;
	if (f < MIN_NON_AERO_FRICTION) f = MIN_NON_AERO_FRICTION;
	if (f > MAX_FRICTION) f = MAX_FRICTION;
	return f;
}

//-------------------------------------------------------------------------------------------------
Real PhysicsBehavior::getLateralFriction() const
{
	Real f = getPhysicsBehaviorModuleData()->m_lateralFriction + m_extraFriction;
	if (f < MIN_NON_AERO_FRICTION) f = MIN_NON_AERO_FRICTION;
	if (f > MAX_FRICTION) f = MAX_FRICTION;
	return f;
}

//-------------------------------------------------------------------------------------------------
Real PhysicsBehavior::getZFriction() const
{
	Real f = getPhysicsBehaviorModuleData()->m_ZFriction + m_extraFriction;
	if (f < MIN_NON_AERO_FRICTION) f = MIN_NON_AERO_FRICTION;
	if (f > MAX_FRICTION) f = MAX_FRICTION;
	return f;
}

//-------------------------------------------------------------------------------------------------
/**
 * Apply a force at the object's CG
 */
void PhysicsBehavior::applyForce( const Coord3D *force )
{
// TheSuperHackers @info helmutbuhler 06/05/2025 This debug mutates the code to become CRC incompatible
#if defined(RTS_DEBUG) || !RETAIL_COMPATIBLE_CRC
	DEBUG_ASSERTCRASH(!(_isnan(force->x) || _isnan(force->y) || _isnan(force->z)), ("PhysicsBehavior::applyForce force NAN!"));
#endif
	if (_isnan(force->x) || _isnan(force->y) || _isnan(force->z)) {
		return;
	}
	// F = ma  -->  a = F/m  (divide force by mass)
	Real mass = getMass();
	Coord3D modForce = *force;
	if (isMotive())
	{
		const Coord3D *dir = getObject()->getUnitDirectionVector2D();
		// Only accept the lateral acceleration.
		Real lateralDot = force->x * (-dir->y) + force->y * dir->x;
		modForce.x = lateralDot * -dir->y;
		modForce.y = lateralDot * dir->x;
	}

	Real massInv = 1.0f / mass;
	m_accel.x += modForce.x * massInv;
	m_accel.y += modForce.y * massInv;
	m_accel.z += modForce.z * massInv;

	//DEBUG_ASSERTCRASH(!(_isnan(m_accel.x) || _isnan(m_accel.y) || _isnan(m_accel.z)), ("PhysicsBehavior::applyForce accel NAN!"));
	//DEBUG_ASSERTCRASH(!(_isnan(m_vel.x) || _isnan(m_vel.y) || _isnan(m_vel.z)), ("PhysicsBehavior::applyForce vel NAN!"));
	//DEBUG_ASSERTCRASH(fabs(force->z) < 3, ("unlikely z-force"));
#ifdef SLEEPY_PHYSICS
	if (getFlag(IS_IN_UPDATE))
	{
		// we're applying a force from inside our own update (probably for a bounce or friction).
		// just do nothing, since update will calculate the correct sleep behavior at the end.
	}
	else
	{
		// when a force is applied by an external module, we must wake up, even if the force is zero.
		setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
	}
#endif
}

//-------------------------------------------------------------------------------------------------
/**
 * Apply a shocwave force at the object's CG
 */
void PhysicsBehavior::applyShock( const Coord3D *force )
{
	Coord3D resistedForce = *force;
	resistedForce.scale( 1.0f - min( 1.0f, max( 0.0f, getPhysicsBehaviorModuleData()->m_shockResistance ) ) );

	// Apply the processed shock force to the object
	applyForce(&resistedForce);
}

//-------------------------------------------------------------------------------------------------
/**
 * Apply a random rotation at the object's CG
 */
void PhysicsBehavior::applyRandomRotation()
{
	// Ignore any pitch, roll & yaw rotation if behavior is stick to ground
	if (getFlag(STICK_TO_GROUND))	return;

	// Set bounce to true for a while until the unit is complete bouncing
	setAllowBouncing(true);

	Real randomModifier;

	randomModifier = GameLogicRandomValue(-1.0f, 1.0f);
	m_yawRate += getPhysicsBehaviorModuleData()->m_shockMaxYaw * randomModifier;

	randomModifier = GameLogicRandomValue(-1.0f, 1.0f);
	m_pitchRate += getPhysicsBehaviorModuleData()->m_shockMaxPitch * randomModifier;

	randomModifier = GameLogicRandomValue(-1.0f, 1.0f);
	m_rollRate += getPhysicsBehaviorModuleData()->m_shockMaxRoll * randomModifier;

#ifdef SLEEPY_PHYSICS
	if (getFlag(IS_IN_UPDATE))
	{
		// we're applying a force from inside our own update (probably for a bounce or friction).
		// just do nothing, since update will calculate the correct sleep behavior at the end.
	}
	else
	{
		// when a force is applied by an external module, we must wake up, even if the force is zero.
		setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
	}
#endif
}

//-------------------------------------------------------------------------------------------------
Bool PhysicsBehavior::isMotive() const
{
	return m_motiveForceExpires > TheGameLogic->getFrame();
}

//-------------------------------------------------------------------------------------------------
void PhysicsBehavior::applyMotiveForce( const Coord3D *force )
{
	m_motiveForceExpires = 0; // make it accept this force unquestioningly :)
	// OpenCNC (Red Alert 3, R11.5 (6)): asleep (not moving), it is woken for the next frame by the force; its locomotor,
	// driving it again before it has moved (it sees no speed yet), would give it the same force once more: twice its
	// speed on its first frame (a whole speed in one frame at 15 frames a second). A motive force from an earlier frame
	// not integrated yet is replaced by this one.
	if (LogicPhysics::replacesPendingMotiveForce(getObject()))
	{
		const UnsignedInt now = TheGameLogic->getFrame();
		if (m_ra3MotiveFrame != now)
		{
			m_accel.sub(m_ra3MotiveAccel);
			m_ra3MotiveAccel.zero();
			m_ra3MotiveFrame = now;
		}
		const Coord3D before = m_accel;
		applyForce(force);
		m_ra3MotiveAccel.x += m_accel.x - before.x;
		m_ra3MotiveAccel.y += m_accel.y - before.y;
		m_ra3MotiveAccel.z += m_accel.z - before.z;
	}
	else
		applyForce(force);
	m_motiveForceExpires = TheGameLogic->getFrame() + MOTIVE_FRAMES;
}

//-------------------------------------------------------------------------------------------------
void PhysicsBehavior::resetDynamicPhysics()
{
	m_accel.zero();
	m_ra3MotiveAccel.zero();
	m_prevAccel.zero();
	m_vel.zero();
	m_velMag = 0.0f;
	m_turning = TURN_NONE;
	m_yawRate = 0;
	m_rollRate = 0;
	m_pitchRate = 0;
	setFlag(HAS_PITCHROLLYAW, false);
#ifdef SLEEPY_PHYSICS
	DEBUG_ASSERTCRASH(!getFlag(IS_IN_UPDATE), ("hmm, should not happen, may not work"));
	setWakeFrame(getObject(), calcSleepTime());
#endif
}

//-------------------------------------------------------------------------------------------------
void PhysicsBehavior::applyGravitationalForces()
{
	m_accel.z += getGravity();
}

//-------------------------------------------------------------------------------------------------
Real PhysicsBehavior::getGravity() const
{
	// (times 1, exactly the world's, for Zero Hour's objects)
	return TheGlobalData->m_gravity * getPhysicsBehaviorModuleData()->m_gravityMult;
}

//-------------------------------------------------------------------------------------------------
void PhysicsBehavior::applyFrictionalForces()
{
	//Are we a plane that is taxiing on a deck with a height offset?
	Bool deckTaxiing = getObject()->testStatus( OBJECT_STATUS_DECK_HEIGHT_OFFSET ) &&
										 getObject()->getAI() &&
										 getObject()->getAI()->getCurLocomotorSetType() == LOCOMOTORSET_TAXIING;

	if (getFlag(APPLY_FRICTION2D_WHEN_AIRBORNE) || !getObject()->isSignificantlyAboveTerrain() || deckTaxiing )
	{
		applyYPRDamping(1.0f - DEFAULT_LATERAL_FRICTION);

		if (m_vel.x || m_vel.y)
		{
			const Coord3D *dir = getObject()->getUnitDirectionVector2D();
			Real mass = getMass();

			Real lateralDot = m_vel.x * (-dir->y) + m_vel.y * dir->x;
			Real lateralVel_x = lateralDot * -dir->y;
			Real lateralVel_y = lateralDot * dir->x;

			Real lf = mass * getLateralFriction();

			Coord3D accel;
			accel.x = -(lf * lateralVel_x);
			accel.y = -(lf * lateralVel_y);
			accel.z = 0.0f;

			if (!isMotive())
			{
				Real forwardDot = m_vel.x * dir->x + m_vel.y * dir->y;
				Real forwardVel_x = forwardDot * dir->x;
				Real forwardVel_y = forwardDot * dir->y;
				Real ff = mass * getForwardFriction();
				accel.x += -(ff * forwardVel_x);
				accel.y += -(ff * forwardVel_y);
			}
			applyForce(&accel);
		}
	}
	else
	{
		Real aerodynamics = -getAerodynamicFriction();	// negated!

		// Air resistance is proportional to velocity in the opposite direction
		m_accel.x += m_vel.x * aerodynamics;
		m_accel.y += m_vel.y * aerodynamics;
		m_accel.z += m_vel.z * aerodynamics;

		applyYPRDamping(1.0f + aerodynamics);	// since aero is negated, this results in 1.0-getAerodynamicFriction()
	}
}


//-------------------------------------------------------------------------------------------------
Bool PhysicsBehavior::handleBounce(Real oldZ, Real newZ, Real groundZ, Coord3D* bounceForce)
{
	if (getFlag(ALLOW_BOUNCE) && newZ <= groundZ)
	{
		const Real MIN_STIFF = 0.01f;
		const Real MAX_STIFF = 0.99f;
		Real stiffness = TheGlobalData->m_groundStiffness;
		if (stiffness < MIN_STIFF) stiffness = MIN_STIFF;
		if (stiffness > MAX_STIFF) stiffness = MAX_STIFF;

		Real desiredAccelZ = 0.0f;
		Real vz = getVelocity()->z;
		if (oldZ > groundZ && vz < 0.0f)
		{
			desiredAccelZ = fabs(vz) * stiffness;
		}

		bounceForce->x = 0.0f;
		bounceForce->y = 0.0f;
		bounceForce->z = getMass() * desiredAccelZ;

		const Real DAMPING = 0.7f;
		applyYPRDamping(DAMPING);

		if (vz < 0.0f)
		{
			Vector3 zvec = getObject()->getTransformMatrix()->Get_Z_Vector();
			const Real rollAngle = (zvec.Z > 0) ? 0 : PI;
			// don't flip both pitch and roll... we'll "flip" twice.
			const Real pitchAngle = 0;
			Real yawAngle = getObject()->getTransformMatrix()->Get_Z_Rotation();
			setAngles(yawAngle, pitchAngle, rollAngle);
		}

		if(bounceForce->z > 0.0f)
		{
			testStunnedUnitForDestruction();
			return true;
		}
		else
		{
			setAllowBouncing(m_originalAllowBounce);
			return false;
		}
	}
	else
	{
		bounceForce->zero();
		return false;
	}
}

//-------------------------------------------------------------------------------------------------
inline Bool isVerySmall3D(const Coord3D& v)
{
	const Real THRESH = 0.01f;
	return (fabs(v.x) < THRESH && fabs(v.y) < THRESH && fabs(v.z) < THRESH);
}

//-------------------------------------------------------------------------------------------------
inline Bool isZero3D(const Coord3D& v)
{
	return v.x == 0.0f && v.y == 0.0f && v.z == 0.0f;
}

//-------------------------------------------------------------------------------------------------
void PhysicsBehavior::setPitchRate(Real pitch)
{
	m_pitchRate = pitch;
	setFlag(HAS_PITCHROLLYAW, (m_pitchRate != 0.0f || m_rollRate != 0.0f || m_yawRate != 0.0f));
}

//-------------------------------------------------------------------------------------------------
void PhysicsBehavior::setRollRate(Real roll)
{
	m_rollRate = roll;
	setFlag(HAS_PITCHROLLYAW, (m_pitchRate != 0.0f || m_rollRate != 0.0f || m_yawRate != 0.0f));
}

//-------------------------------------------------------------------------------------------------
void PhysicsBehavior::setYawRate(Real yaw)
{
	m_yawRate = yaw;
	setFlag(HAS_PITCHROLLYAW, (m_pitchRate != 0.0f || m_rollRate != 0.0f || m_yawRate != 0.0f));
}

//-------------------------------------------------------------------------------------------------
void PhysicsBehavior::applyYPRDamping(Real factor)
{
	m_pitchRate *= factor;
	m_rollRate *= factor;
	m_yawRate *= factor;
	setFlag(HAS_PITCHROLLYAW, (m_pitchRate != 0.0f || m_rollRate != 0.0f || m_yawRate != 0.0f));
}

//-------------------------------------------------------------------------------------------------
void PhysicsBehavior::setBounceSound(const AudioEventRTS* bounceSound)
{
	if (bounceSound)
	{
		if (m_bounceSound == nullptr)
			m_bounceSound.Assign_No_Add_Ref(newInstance(DynamicAudioEventRTS));

		*m_bounceSound = *bounceSound;
	}
	else
	{
		m_bounceSound.Clear();
	}
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (P1): one frame of the Euler integrator: gravity and friction into the acceleration, the acceleration into
	the velocity (tiny components clamped to zero), the velocity into mtx's position (a braking locomotor moves its
	object itself: only z then, and not that for a projectile). Returns mtx's height before the move. */
Real PhysicsBehavior::integrateMotion(Matrix3D& mtx)
{
	Object* obj = getObject();

	applyGravitationalForces();
	applyFrictionalForces();

	// integrate acceleration into velocity
	m_vel.x += m_accel.x;
	m_vel.y += m_accel.y;
	m_vel.z += m_accel.z;

	// when vel gets tiny, just clamp to zero
	const Real THRESH = 0.001f;
	if (fabsf(m_vel.x) < THRESH) m_vel.x = 0.0f;
	if (fabsf(m_vel.y) < THRESH) m_vel.y = 0.0f;
	if (fabsf(m_vel.z) < THRESH) m_vel.z = 0.0f;

	m_velMag = INVALID_VEL_MAG;

	const Real oldPosZ = mtx.Get_Z_Translation();

	// integrate velocity into position
	if (obj->testStatus(OBJECT_STATUS_BRAKING))
	{
		// Don't update position if the locomotor is braking.
		if (!obj->isKindOf(KINDOF_PROJECTILE))
		{
			// Things other than projectiles don't cheat in z.  jba.
			mtx.Adjust_Z_Translation(m_vel.z);
		}
	}
	else
	{
		mtx.Adjust_X_Translation(m_vel.x);
		mtx.Adjust_Y_Translation(m_vel.y);
		mtx.Adjust_Z_Translation(m_vel.z);
	}
	return oldPosZ;
}

//-------------------------------------------------------------------------------------------------
// OpenCNC (rules 4, IDA round 25 C (a)): a projectile's PhysicsBehavior is ours (the importer's stand-in: Red Alert 3's
// BezierProjectile has none, its flight sets the position alone): phase 1, so that the projectile behaviour (phase 2)
// has the last word on the position, as with the heap's PHASE_PHYSICS (after it, its gravity took the EMP missile into
// the water on its second frame: navalabilities 57 / 58, upgradevalues 45 / 47); the others 2, as the original's
Int PhysicsBehavior::getRA3UpdatePhase() const
{
	return getObject()->isKindOf(KINDOF_PROJECTILE) ? 1 : 2;
}

//-------------------------------------------------------------------------------------------------
/**
 * Basic rigid body physics using an Euler integrator.
 * @todo Currently, only translations are integrated. Rotations should also be integrated. (MSB)
 */

DECLARE_PERF_TIMER(PhysicsBehavior)
UpdateSleepTime PhysicsBehavior::update()
{
	USE_PERF_TIMER(PhysicsBehavior)
	UnitTrace::PhysScope unitTraceScope(this, getObject());	// OpenCNC (T1): the unit trace, after this update

	// OpenCNC (rules 4, the vehicle-style crush): its time is up: crushed by its crusher
	if (m_ra3CrushKillFrame != 0 && TheGameLogic->getFrame() >= m_ra3CrushKillFrame)
	{
		m_ra3CrushKillFrame = 0;
		Object *victim = getObject();
		// (rules 4, round 26 C 8 (c) c1' / c1'': 7A3AD0) the crusher's CrushWeapon, or the victim's max health
		if (!victim->isEffectivelyDead()
			&& !LogicPhysics::ra3CrushKill(TheGameLogic->findObjectByID(m_ra3CrushKiller), m_ra3CrushKiller, victim, FALSE))
		{
			DamageInfo damageInfo;
			damageInfo.in.m_damageType = DAMAGE_CRUSH;
			damageInfo.in.m_deathType = DEATH_CRUSHED;
			damageInfo.in.m_sourceID = m_ra3CrushKiller;
			damageInfo.in.m_amount = HUGE_DAMAGE_AMOUNT;
			victim->attemptDamage(&damageInfo);
		}
	}

	// OpenCNC (P2): Red Alert 3's ballistic flight: along its curve, nothing else
	if (m_ra3Flight != nullptr && !m_ra3Flight->pts.empty())
		return ra3FlightUpdate();

	Object*														obj = getObject();
	const PhysicsBehaviorModuleData*	d = getPhysicsBehaviorModuleData();
	Bool															airborneAtStart = obj->isAboveTerrain();
	Real															activeVelZ = 0;
	Coord3D														bounceForce;
	Bool															gotBounceForce = false;

	DEBUG_ASSERTCRASH(!getFlag(IS_IN_UPDATE), ("impossible"));
	setFlag(IS_IN_UPDATE, true);

	if (!getFlag(UPDATE_EVER_RUN))
	{
		// set the flag so that we don't get bogus "collisions" on the first frame.
		setFlag(WAS_AIRBORNE_LAST_FRAME, airborneAtStart);
	}

	Coord3D prevPos = *obj->getPosition();
	m_prevAccel = m_accel;
	m_ra3MotiveAccel.zero();	// (Red Alert 3: integrated now)
	// (R11.5 (6), a test aid) GGC_RA3_PROJLOG=1: where each projectile is each frame
	static const Bool projLog = getenv("GGC_RA3_PROJLOG") != nullptr;
	if (projLog && obj->isKindOf(KINDOF_PROJECTILE))
		fprintf(stderr, "[ra3proj] frame %u %u %s at %.1f %.1f %.1f vel %.2f %.2f %.2f\n", TheGameLogic->getFrame(),
			(unsigned)obj->getID(), obj->getTemplate()->getName().str(), prevPos.x, prevPos.y, prevPos.z, m_vel.x, m_vel.y, m_vel.z);

	if (!obj->isDisabledByType(DISABLED_HELD) || ra3TimedHeldMoves(obj))	// (rules 4, E148 12-05, GOA-1: the factory's HELD, above)
	{
		Matrix3D mtx = *obj->getTransformMatrix();

		// OpenCNC (rules 4, PF-05: the stop drift): the frame after the RA3 mover's last step (a pause, a stop, its path made
		// again) its XY velocity is that step's move (ra3MoverPose), no motion of its own: cleared before the integration
		// (this frame's forces still integrate). The original's unit stands where 777DC0's last step put it (T20 P2 D: a at
		// (1545.48, 1952.83); T20 P1: h1 at (1433.24, 1856.91)); ours went one step further (e6g1x). GGC_RA3_STOP_DRIFT_OLD=1:
		// as before
		// (PF-05b) where the mover's last step put it: kept below when it has left the move
		Bool ra3KeepXY = FALSE;
		const Real ra3KeepX = mtx.Get_X_Translation(), ra3KeepY = mtx.Get_Y_Translation();
		if (!ra3StopDriftOld())
		{
			const AIUpdateInterface *ai = obj->getAI();
			const RA3Mover *mover = ai != nullptr ? ai->getRA3Mover() : nullptr;
			// OpenCNC (rules 4, S-E2c) a winged one in the air goes on at its last step's move (the original's one speed,
			// Locomotor+56): not cleared (RA3Mover::wingSpeedCarry)
			if (mover != nullptr && RA3Mover::wingSpeedCarry( obj ))
				mover = nullptr;
			if (mover != nullptr && mover->steppedBefore(TheGameLogic->getFrame()))
			{
				m_vel.x = 0.0f;
				m_vel.y = 0.0f;
				m_velMag = INVALID_VEL_MAG;
				ra3KeepXY = ra3StopKeepOn(obj);	// (PF-05b)
			}
		}

		const Real oldPosZ = integrateMotion(mtx);
		// OpenCNC (rules 4, PF-05b) left the move right after the mover's last step: its XY is that step's (this frame's
		// forces, the old velocity's brake among them, move it no further); its Z as integrated
		if (ra3KeepXY)
		{
			mtx.Set_X_Translation(ra3KeepX);
			mtx.Set_Y_Translation(ra3KeepY);
			m_vel.x = 0.0f;
			m_vel.y = 0.0f;
			m_velMag = INVALID_VEL_MAG;
		}

		if (_isnan(mtx.Get_X_Translation()) || _isnan(mtx.Get_Y_Translation()) ||
			_isnan(mtx.Get_Z_Translation())) {
			DEBUG_CRASH(("Object position is NAN, deleting."));
			TheGameLogic->destroyObject(obj);
		}

		// Check when to clear the stunned status
		if (getIsStunned())
		{
			if ( (fabs(m_vel.x) < STUN_RELIEF_EPSILON &&
				    fabs(m_vel.y) < STUN_RELIEF_EPSILON &&
				    fabs(m_vel.z) < STUN_RELIEF_EPSILON) ||
           obj->isSignificantlyAboveTerrain() == FALSE )
			{
				setStunned(false);
				// (OpenCNC, Red Alert 3: it lies there until it gets up: Object::checkDisabledStatus)
				if (!LogicPhysics::liesUntilStandUp(obj) || !getObject()->ra3KnockLies())	// (E226 12-11: KNOCKDOWN_NODISABLE)
					getObject()->clearModelConditionState(MODELCONDITION_STUNNED);
			}

    }

		if (getFlag(HAS_PITCHROLLYAW))
		{

			/*
				You may be tempted to do something like this:

					Real rollAngle = -mtx.Get_X_Rotation();
					Real pitchAngle = mtx.Get_Y_Rotation();
					Real yawAngle = mtx.Get_Z_Rotation();
					// do stuff to angles, then rebuild the mtx with 'em

				You must resist this temptation, because your code will be wrong!

				The problem is that you can't use these calls to later reconstruct
				the matrix... because doing such a thing is highly order-dependent,
				and furthermore, you'd have to use Euler angles (Not the Get_?_Rotation
				calls) to be able to reconstruct 'em, and that's too slow to do for
				every object every frame.

				The one exception is that it is OK to use Get_Z_Rotation() to get
				the yaw angle.
			*/

			// only update the position if we are not HELD
			// (otherwise, slowdeath sinking into ground won't work)
			Real yawRateToUse = m_yawRate * d->m_pitchRollYawFactor;
			Real pitchRateToUse = m_pitchRate * d->m_pitchRollYawFactor;
			Real rollRateToUse = m_rollRate * d->m_pitchRollYawFactor;

			// With a center of mass listing, pitchRate needs to dampen towards straight down/straight up
			Real offset = getCenterOfMassOffset();

			// Magnitude sets initial rate, here we care about sign
			if (offset != 0.0f)
			{
				Vector3 xvec = mtx.Get_X_Vector();
				Real xy = sqrtf(sqr(xvec.X) + sqr(xvec.Y));
				Real pitchAngle = DETMATH_atan2(xvec.Z, xy);
				Real remainingAngle = (offset > 0) ? ((PI/2) - pitchAngle) : (-(PI/2) + pitchAngle);
				Real s = Sin(remainingAngle);
				pitchRateToUse *= s;
			}

			// update rotation
			/// @todo Rotation should use torques, and integrate just like forces (MSB)
			// note, we DON'T want to Pre-rotate (either inplace or not),
			// since we want to add our mods to the existing matrix.
			mtx.Rotate_X(rollRateToUse);
			mtx.Rotate_Y(pitchRateToUse);
			mtx.Rotate_Z(yawRateToUse);
		}

		// OpenCNC (rules 4, M2): Red Alert 3's mover stepped it on its path this frame: its XY and facing are the pose's,
		// not the integrated velocity's (Z, gravity and a toss as before)
		ra3MoverPose(mtx, prevPos);

		// do not allow object to pass through the ground (OpenCNC, P1: its floor, with the SAGE games' sea and pads)
		const Real groundZ = LogicPhysics::floorHeight(obj, mtx.Get_X_Translation(), mtx.Get_Y_Translation(), oldPosZ);
		gotBounceForce = handleBounce(oldPosZ, mtx.Get_Z_Translation(), groundZ, &bounceForce);

		// remember our z-vel prior to doing ground-slam adjustment
		activeVelZ = m_vel.z;
		if (mtx.Get_Z_Translation() <= groundZ)
		{
			// Note - when vehicles are going down a slope, they will maintain a small negative
			// z velocity as they go down.  So don't slam it to 0 if they aren't slamming into the
			// ground.
			Real dz = groundZ - mtx.Get_Z_Translation();  // Our excess z velocity.
			m_vel.z += dz;							// Remove the excess z velocity.
			if (m_vel.z > 0.0f)
				m_vel.z = 0.0f;

			m_velMag = INVALID_VEL_MAG;

			mtx.Set_Z_Translation(groundZ);

			if (d->m_killWhenRestingOnGround && Pathfinder::ra3Rules4Game() &&
			    !(GGC_LOGIC_ENV("GGC_RA3_FALLING_WRECK_WATER_OLD") && GGC_LOGIC_ENV("GGC_RA3_FALLING_WRECK_WATER_OLD")[0] == '1'))
			{
				Real seaZ = 0.0f;
				if (TheTerrainLogic->isUnderwater(mtx.Get_X_Translation(), mtx.Get_Y_Translation(), &seaZ) && groundZ >= seaZ - 0.1f)
				{
					m_vel.x = 0.0f;
					m_vel.y = 0.0f;
					m_vel.z = 0.0f;
					m_velMag = INVALID_VEL_MAG;
				}
			}

			// this flag is ALWAYS cleared once we hit the ground.
			setFlag(ALLOW_TO_FALL, false);

			// When a stunned object hits the ground the first time, change it's model state from stunned flailing to just stunned.
			if (getFlag(IS_STUNNED))
			{
				obj->clearModelConditionState(MODELCONDITION_STUNNED_FLAILING);
				obj->setModelConditionState(MODELCONDITION_STUNNED);
			}
			// (OpenCNC, Red Alert 3: thrown down, it lies once it is down, until it gets up; the stun relief above
			// often lets go of IS_STUNNED just before it lands)
			else if (LogicPhysics::liesUntilStandUp(obj) && obj->getRA3StandUpFrame() && obj->ra3KnockLies())	// (E226 12-11: KNOCKDOWN_NODISABLE)
			{
				obj->clearModelConditionState(MODELCONDITION_STUNNED_FLAILING);
				obj->setModelConditionState(MODELCONDITION_STUNNED);
			}
		}
		else if (mtx.Get_Z_Translation() > groundZ)
		{
			if (getFlag(IS_IN_FREEFALL))
			{
				obj->setDisabled(DISABLED_FREEFALL);
				obj->setModelConditionState(MODELCONDITION_FREEFALL);
			}
			else if (getFlag(STICK_TO_GROUND) && !getFlag(ALLOW_TO_FALL))
			{
				mtx.Set_Z_Translation(groundZ);

			if (d->m_killWhenRestingOnGround && Pathfinder::ra3Rules4Game() &&
			    !(GGC_LOGIC_ENV("GGC_RA3_FALLING_WRECK_WATER_OLD") && GGC_LOGIC_ENV("GGC_RA3_FALLING_WRECK_WATER_OLD")[0] == '1'))
			{
				Real seaZ = 0.0f;
				if (TheTerrainLogic->isUnderwater(mtx.Get_X_Translation(), mtx.Get_Y_Translation(), &seaZ) && groundZ >= seaZ - 0.1f)
				{
					m_vel.x = 0.0f;
					m_vel.y = 0.0f;
					m_vel.z = 0.0f;
					m_velMag = INVALID_VEL_MAG;
				}
			}
			}
		}

		if (gotBounceForce)
		{
			// Right the object after the bounce since the pitch and roll may have been affected
			Real yawAngle = getObject()->getTransformMatrix()->Get_Z_Rotation();
			setAngles(yawAngle, 0.0f, 0.0f);

			// Set the translation of the after bounce matrix to the one calculated above
			Matrix3D afterBounceMatrix = *getObject()->getTransformMatrix();
			afterBounceMatrix.Set_Translation(mtx.Get_Translation());

			// Set the result of the after bounce matrix as the object's final matrix
			obj->setTransformMatrix(&afterBounceMatrix);
		}
		else
		{
			obj->setTransformMatrix(&mtx);
		}
	}
	else if (Pathfinder::ra3Rules4Game() &&
	         !(GGC_LOGIC_ENV("GGC_RA3_STASIS_VEL_SCRUB_OLD") && GGC_LOGIC_ENV("GGC_RA3_STASIS_VEL_SCRUB_OLD")[0] == '1') &&
	         !RA3Mover::wingSpeedCarry(obj))
	{
		m_vel.x = 0.0f;
		m_vel.y = 0.0f;
		m_velMag = INVALID_VEL_MAG;
	}

	// reset the acceleration for accumulation next frame
	m_accel.zero();

	// clear overlap object, which will be set by PhysicsCollide later
	m_previousOverlap = m_currentOverlap;
	m_currentOverlap = INVALID_ID;

	if (gotBounceForce && getFlag(ALLOW_BOUNCE))
	{
		applyForce(&bounceForce);
	}

	Bool airborneAtEnd = obj->isAboveTerrain();

	// it's not good enough to check for airborne being different between
	// the start and end of this func... we have to compare since last frame,
	// since (if we're held by a parachute, for instance) we might have been
	// moved by other bits of code!
	// OpenCNC (Red Alert 3, R11.5 (6)): what flies takes no falling damage (the war factory's repair drones settling on
	// it took it: 164 of their 200 at 30 frames a second, 336 at 15 -- the speed in it is a frame's -- and died)
	const Bool ra3Flyer = LogicPhysics::flyersTakeNoFallingDamage(obj) && obj->isKindOf(KINDOF_AIRCRAFT);
	if (getFlag(WAS_AIRBORNE_LAST_FRAME) && !airborneAtEnd && !getFlag(IMMUNE_TO_FALLING_DAMAGE) && !ra3Flyer)
	{
		doBounceSound(prevPos);

		// the normal always points straight down, though we could
		// get the alignWithTerrain() normal if it proves interesting
		Coord3D normal;
		normal.x = normal.y = 0.0f;
		normal.z = -1.0f;
		obj->onCollide(nullptr, obj->getPosition(), &normal);

		//
		// don't bother trying to remember how far we've fallen; instead,
		// we back-calc it from our speed & gravity... v = sqrt(2*g*h).
		// (note that m_minFallSpeedForDamage is always POSITIVE.)
		//
		// also note: since projectiles are immune to falling damage, don't
		// even bother doing this check here.
		//
		Real netSpeed = -activeVelZ - d->m_minFallSpeedForDamage;

		// OpenCNC (rules 4, F-17b; IDA round 37 B R37-17, E1 + E2 + E3: 744BA0 / 6FB020 / 744630 add 6FAF10's step to z
		// with no velocity and call no damage, PhysicsBehavior's update 7D64E0 calls none, Red Alert 3's PhysicsBehavior.xsd
		// has no MinFallHeightForDamage / FallHeightDamageFactor; test21 S5's four landings unhurt): the original has no
		// falling damage at all, so in a rules-4 game (Pathfinder::ra3Rules4Game) a Red Alert 3 object (LogicPhysics::sage)
		// takes no DAMAGE_FALLING, whatever it is (thrown, dropped, set down); the landing's sound and onCollide above stay.
		// Generals objects as before. GGC_RA3_FALLDAMAGE_OLD=1: only what flies is spared (ra3Flyer, R11.5 (6)), as before
		const Bool ra3NoFallDamage = Pathfinder::ra3Rules4Game() && LogicPhysics::sage(obj) &&
			!( GGC_LOGIC_ENV("GGC_RA3_FALLDAMAGE_OLD") && GGC_LOGIC_ENV("GGC_RA3_FALLDAMAGE_OLD")[0] == '1' );
		if (netSpeed > 0.0f && m_pui == nullptr && !ra3NoFallDamage)
		{
			// only apply force if it's a pretty steep fall, so that things
			// going down hills don't injure themselves (unless the hill is really steep)
			const Real MIN_ANGLE_TAN = 3.0f;	//	roughly 71 degrees
			const Real TINY_DELTA = 0.01f;
			if ((fabs(m_vel.x) <= TINY_DELTA || fabs(activeVelZ / m_vel.x) >= MIN_ANGLE_TAN) &&
				(fabs(m_vel.y) <= TINY_DELTA || fabs(activeVelZ / m_vel.y) >= MIN_ANGLE_TAN))
			{
				Real damageAmt = netSpeed * getMass() * d->m_fallHeightDamageFactor;

				DamageInfo damageInfo;
				damageInfo.in.m_damageType = DAMAGE_FALLING;
				damageInfo.in.m_deathType = DEATH_SPLATTED;
				damageInfo.in.m_sourceID = obj->getID();
				damageInfo.in.m_amount = damageAmt;
        damageInfo.in.m_shockWaveAmount = 0.0f;
				obj->attemptDamage( &damageInfo );
				//DEBUG_LOG(("Dealing %f (%f %f) points of falling damage to %s!",damageAmt,damageInfo.out.m_actualDamageDealt, damageInfo.out.m_actualDamageClipped,obj->getTemplate()->getName().str()));

				// if this killed us, add SPLATTED to get a cool death.
				if (obj->isEffectivelyDead())
				{
					obj->setModelConditionState(MODELCONDITION_SPLATTED);
				}
			}
		}
	}

	if (!airborneAtEnd)
	{
		// just in case.
		setFlag(IS_IN_FREEFALL, false);
		if (obj->isDisabledByType(DISABLED_FREEFALL))
			obj->clearDisabled(DISABLED_FREEFALL);
		obj->clearModelConditionState(MODELCONDITION_FREEFALL);
	}


	// If we are effectively dead, we shouldn't recall kill.
	if (d->m_killWhenRestingOnGround && !airborneAtEnd && isVerySmall3D(m_vel))
	{
		if( !obj->isKindOf( KINDOF_DRONE ) || obj->isEffectivelyDead() || obj->isDisabledByType( DISABLED_UNMANNED ) )
		{
			//Must be one of the following cases in order to splat:
			//1) Not a drone
			//2) Dead drone
			//3) Unmanned drone
			obj->kill();
		}
	}

	setFlag(UPDATE_EVER_RUN, true);
	setFlag(WAS_AIRBORNE_LAST_FRAME, airborneAtEnd);

	setFlag(IS_IN_UPDATE, false);
	return calcSleepTime();
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, M2): the pose RA3Mover's step made this frame (AIUpdate runs before the physics): its position (XY)
	and a facing without pitch or roll (the original's 78D6C0 / 999A80 matrix, which 7D7BA0's end puts on the object);
	the velocity is the frame's move (for whatever reads it). The frame after its last step (it stopped): no velocity
	left to drift on. */
void PhysicsBehavior::ra3MoverPose(Matrix3D &mtx, const Coord3D &prevPos)
{
	const AIUpdateInterface *ai = getObject()->getAI();
	const RA3Mover *mover = ai ? ai->getRA3Mover() : nullptr;
	if (mover == nullptr)
		return;
	const UnsignedInt frame = TheGameLogic->getFrame();
	Coord3D pos;
	Real ax, ay;
	if (mover->takePose(frame, &pos, &ax, &ay))
	{
		const Real z = mtx.Get_Z_Translation();
		mtx.Set(ax, -ay, 0.0f, pos.x,
		        ay, ax, 0.0f, pos.y,
		        0.0f, 0.0f, 1.0f, z);
		m_vel.x = pos.x - prevPos.x;
		m_vel.y = pos.y - prevPos.y;
		m_velMag = INVALID_VEL_MAG;
	}
	else if (mover->steppedBefore(frame))
	{
		const Coord3D ra3Kept = m_vel;	// (S-E2c) a winged one in the air keeps it (below)
		m_vel.x = 0.0f;
		m_vel.y = 0.0f;
		m_velMag = INVALID_VEL_MAG;
		// OpenCNC (rules 4, S-E2c) a winged one in the air goes on at its last step's move (RA3Mover::wingSpeedCarry)
		if (RA3Mover::wingSpeedCarry( getObject() ))
			m_vel = ra3Kept;
	}
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime PhysicsBehavior::calcSleepTime() const
{
	// OpenCNC (rules 4, the vehicle-style crush): awake until its kill
	if (m_ra3CrushKillFrame != 0)
		return UPDATE_SLEEP_NONE;
#ifdef SLEEPY_PHYSICS
	if (isZero3D(m_vel) &&
			isZero3D(m_accel) &&
			!getFlag(HAS_PITCHROLLYAW) &&
			!isMotive() &&
			(getObject()->getLayer() == LAYER_GROUND && !getObject()->isAboveTerrain()) &&
			getCurrentOverlap() == INVALID_ID &&
			getPreviousOverlap() == INVALID_ID &&
			getFlag(UPDATE_EVER_RUN))
	{
		return UPDATE_SLEEP_FOREVER;
	}
	else
#endif
	{
		return UPDATE_SLEEP_NONE;
	}
}

//-------------------------------------------------------------------------------------------------
Real PhysicsBehavior::getVelocityMagnitude() const
{
	if (m_velMag == INVALID_VEL_MAG)
	{
		m_velMag = (Real)sqrtf( sqr(m_vel.x) + sqr(m_vel.y) + sqr(m_vel.z) );
	}
	return m_velMag;
}

//-------------------------------------------------------------------------------------------------
/**
 * Return the current velocity magnitude in the forward direction.
 * If velocity is opposite facing vector, the returned value will be negative.
 */
Real PhysicsBehavior::getForwardSpeed2D() const
{
	const Coord3D *dir = getObject()->getUnitDirectionVector2D();
	Real vx = m_vel.x * dir->x;
	Real vy = m_vel.y * dir->y;
	Real dot = vx + vy;

	if (useLegacyForwardSpeed())
	{
		Real speed = (Real)sqrtf( vx*vx + vy*vy );
		if (dot >= 0.0f)
			return speed;
		return -speed;
	}

	// TheSuperHackers @bugfix xezon 30/07/2026 Now returns the dot product instead of +-sqrtf(vx*vx+vy*vy).
	// The retail formula understates the forward speed by up to 1/sqrt(2) on diagonal headings, which made
	// the Locomotor overshoot its goal speed there. The dot product is the true projection of the velocity
	// onto the facing vector, so this now reports real distance per logic frame and can be used for distance
	// and time calculations. The speeds the Locomotor commands are compensated to match, in LocomotorTemplate.
	return dot;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC: Red Alert 3 mode (see useLegacyForwardSpeed) */
Bool PhysicsBehavior::isRA3Mode()
{
	return LogicPhysics::forwardSpeedIsProjection(nullptr);
}

//-------------------------------------------------------------------------------------------------
/**
 * Return the current velocity magnitude in the forward direction.
 * If velocity is opposite facing vector, the returned value will be negative.
 */
Real PhysicsBehavior::getForwardSpeed3D() const
{
	Vector3 dir = getObject()->getTransformMatrix()->Get_X_Vector();
	Real vx = m_vel.x * dir.X;
	Real vy = m_vel.y * dir.Y;
	Real vz = m_vel.z * dir.Z;
	Real dot = vx + vy + vz;

	if (useLegacyForwardSpeed())
	{
		Real speed = (Real)sqrtf( vx*vx + vy*vy + vz*vz );
		if (dot >= 0.0f)
			return speed;
		return -speed;
	}

	// TheSuperHackers @bugfix xezon 30/07/2026 Now returns the dot product instead of
	// +-sqrtf(vx*vx+vy*vy+vz*vz). See getForwardSpeed2D for the rationale.
	return dot;
}

#if USE_RETAIL_PHYSICS_FORWARD_SPEED_DISCREPANCY_IN_CINEMATICS()
//-------------------------------------------------------------------------------------------------
Bool PhysicsBehavior::useLegacyForwardSpeedInCinematics()
{
	// TheSuperHackers @info The retail speeds are kept for the duration of a cinematic, because
	// legacy missions time their cinematics against them.
	return TheScriptEngine->isLetterBoxActive();
}
#endif

//-------------------------------------------------------------------------------------------------
Bool PhysicsBehavior::isCurrentlyOverlapped(Object *obj) const
{
	return obj != nullptr && obj->getID() == m_currentOverlap;
}

//-------------------------------------------------------------------------------------------------
Bool PhysicsBehavior::wasPreviouslyOverlapped(Object *obj) const
{
	return obj != nullptr && obj->getID() == m_previousOverlap;
}

//-------------------------------------------------------------------------------------------------
void PhysicsBehavior::scrubVelocityZ( Real desiredVelocity )
{
	if (fabs(desiredVelocity) < 0.001f)
	{
		m_vel.z = 0;
	}
	else
	{
		if ((desiredVelocity < 0 && m_vel.z < desiredVelocity) || (desiredVelocity > 0 && m_vel.z > desiredVelocity))
		{
			m_vel.z = desiredVelocity;
		}
	}
	m_velMag = INVALID_VEL_MAG;
}

//-------------------------------------------------------------------------------------------------
void PhysicsBehavior::scrubVelocity2D( Real desiredVelocity )
{
	if (desiredVelocity < 0.001f)
	{
		m_vel.x = 0;
		m_vel.y = 0;
	}
	else
	{
		Real curVelocity = sqrtf(m_vel.x*m_vel.x + m_vel.y*m_vel.y);
		if (desiredVelocity > curVelocity)
		{
			return;
		}
		desiredVelocity /= curVelocity;
		m_vel.x *= desiredVelocity;
		m_vel.y *= desiredVelocity;
	}
	m_velMag = INVALID_VEL_MAG;
}

//-------------------------------------------------------------------------------------------------
void PhysicsBehavior::addOverlap(Object *obj)
{
	if (obj && !isCurrentlyOverlapped(obj))
	{
		m_currentOverlap = obj->getID();
	}
}

//-------------------------------------------------------------------------------------------------
void PhysicsBehavior::transferVelocityTo(PhysicsBehavior* that) const
{
	if (that != nullptr)
	{
		that->m_vel.add(m_vel);
		that->m_velMag = INVALID_VEL_MAG;
	}
}

//-------------------------------------------------------------------------------------------------
void PhysicsBehavior::addVelocityTo( const Coord3D *vel)
{
	if (vel != nullptr)
		m_vel.add( *vel );
}

//-------------------------------------------------------------------------------------------------
void PhysicsBehavior::setAngles( Real yaw, Real pitch, Real roll )
{
	const Coord3D* pos = getObject()->getPosition();

	Matrix3D xfrm;
	xfrm.Make_Identity();
	xfrm.Translate( pos->x, pos->y, pos->z );
	// here we DO want to use in-place-etc, cuz we're not adding to any existing rot/etc
	xfrm.In_Place_Pre_Rotate_X( -roll );
	xfrm.In_Place_Pre_Rotate_Y( pitch );
	xfrm.In_Place_Pre_Rotate_Z( yaw );
	getObject()->setTransformMatrix( &xfrm );
}

//-------------------------------------------------------------------------------------------------
Real PhysicsBehavior::getMass() const
{
	Real mass = m_mass;
	ContainModuleInterface* contain = getObject()->getContain();
	if (contain)
		mass += contain->getContainedItemsMass();
	return mass;
}

//-----------------------------------------------------------------------------
inline Real calcDistSqr(const Coord3D& a, const Coord3D& b)
{
	return sqr(a.x - b.x) + sqr(a.y - b.y) + sqr(a.z - b.z);
}

//-------------------------------------------------------------------------------------------------
void PhysicsBehavior::doBounceSound(const Coord3D& prevPos)
{
	if (!m_bounceSound)
		return;

	const Real NORMAL_VEL_Z	= 0.25f;
	const Real NORMAL_MASS	= 50.0f;

	// get the per-unit sound for the collision which was stuffed in on Object creation.
	AudioEventRTS collisionSound = *m_bounceSound.Peek();

//Real vel = fabs(getVelocity()->z);
// can't use velocity, because it's already been updated this frame, and will be zero... (srj)
	Real vel = fabs(prevPos.z - getObject()->getPosition()->z);

	Real mass = fabs(getMass());
	if (vel > NORMAL_VEL_Z) {
		vel = NORMAL_VEL_Z;
	}

	if (mass > NORMAL_MASS) {
		mass = NORMAL_MASS;
	}

	if (vel < 0) {
		vel = 0;
	}

	if (mass < 0) {
		mass = 0;
	}

#ifdef FIX_AUDIO
	Real volAdjust = NormalizeToRange(MuLaw(vel, NORMAL_VEL_Z, 500), -1, 1, 0.25, 1.0);
	volAdjust *= NormalizeToRange(MuLaw(mass, NORMAL_MASS, 500), -1, 1, 0.25, 1.0);
	collisionSound.setVolume(volAdjust);
#endif
	collisionSound.setObjectID(getObject()->getID());
	TheAudio->addAudioEvent(&collisionSound);
}

//-------------------------------------------------------------------------------------------------
/**
 * Resolve the collision between getObject() and other by computing
 * the amount the objects have overlapd, and applying proportional forces to
 * push them apart.
 * Note that this call only applies forces to our object, not to "other".  Since the
 * forces should be equal and opposite, this could be optimized.
 * @todo Make this work properly for non-cylindrical objects (MSB)
 * @todo Physics collision resolution is 2D - should it be 3D? (MSB)
 */
//DECLARE_PERF_TIMER(PhysicsBehavioronCollide)
void PhysicsBehavior::onCollide( Object *other, const Coord3D *loc, const Coord3D *normal )
{
	//USE_PERF_TIMER(PhysicsBehavioronCollide)
	if (m_pui != nullptr)
	{
		// projectiles always get a chance to handle their own collisions, and not go thru here
		if (m_pui->projectileHandleCollision(other))
			return;
	}

	Object *obj = getObject();

	Object* objContainedBy = obj->getContainedBy();

	// Note that other == null means "collide with ground"
	if (other == nullptr)
	{
		// if we are in a container, tell the container we collided with the ground.
		// (handy for parachutes.)
		if (objContainedBy)
		{
			objContainedBy->onCollide(other, loc, normal);
		}
		return;
	}

	// if we are containing this object, ignore collisions with it.
	Object* otherContainedBy = other->getContainedBy();
	if (otherContainedBy == obj || objContainedBy == other)
	{
		return;
	}

	// if we're both on parachutes, we never collide with each other.
	/// @todo srj -- ugh, an awful hack for paradrop problems. fix someday.
	if (obj->testStatus(OBJECT_STATUS_PARACHUTING) && other->testStatus(OBJECT_STATUS_PARACHUTING))
	{
		return;
	}

	// ignore collisions with our "ignore" thingy, if any (and vice versa)
	AIUpdateInterface* ai = obj->getAIUpdateInterface();
	if (ai != nullptr  && ai->getIgnoredObstacleID() == other->getID())
	{
/// @todo srj -- what the hell is this code doing here? ack!
		//Before we return, check for a very special case of an infantry colliding with an unmanned vehicle.
		//If this is the case, it'll become its new pilot!
		if( obj->isKindOf( KINDOF_INFANTRY ) && other->isDisabledByType( DISABLED_UNMANNED ) )
		{
			//This is in fact the case, and we are doing it here because it applies to all infantry in any unmanned vehicle.
			//This could be done via a special/new module, but doing it here doesn't require a new module update to every infantry.
			other->clearDisabled( DISABLED_UNMANNED );

			//We need to be able to test whether an object on a team has been captured, so set here that this object
			//was captured.
			other->setCaptured(true);

			other->defect( obj->getTeam(), 0 );
			//other->setTeam( obj->getTeam() );

			//In order to make things easier for the designers, we are going to transfer the name
			//of the infantry to the vehicle... so the designer can control the vehicle with their scripts.
			TheScriptEngine->transferObjectName( obj->getName(), other );

			TheGameLogic->destroyObject( obj );
		}
		return;
	}

	AIUpdateInterface* aiOther = other->getAIUpdateInterface();
	if (aiOther != nullptr  && aiOther->getIgnoredObstacleID() == obj->getID())
	{
		return;
	}

	if (isIgnoringCollisionsWith(other->getID()))
	{
		return;
	}

	Bool immobile = obj->isKindOf( KINDOF_IMMOBILE );
	Bool otherImmobile = other->isKindOf( KINDOF_IMMOBILE );

	// (OpenCNC, Red Alert 3: its buildings have a Physics module; one is not pushed by what bumps into it, a soldier
	// leaving a garrison)
	if (immobile && LogicPhysics::immobileIsNotPushed(obj))
		return;

	if (!immobile && !otherImmobile && Pathfinder::ra3Rules4Game() &&
	    !(GGC_LOGIC_ENV("GGC_RA3_SUBMARINE_MOVE_PATH_OLD") && GGC_LOGIC_ENV("GGC_RA3_SUBMARINE_MOVE_PATH_OLD")[0] == '1'))
	{
		const Bool mySub = RA3WeaponStatuses::isOn(obj, "SUBMERGED") && !RA3WeaponStatuses::isOn(obj, "SURFACED");
		const Bool hisSub = RA3WeaponStatuses::isOn(other, "SUBMERGED") && !RA3WeaponStatuses::isOn(other, "SURFACED");
		if (mySub != hisSub)
			return;
	}

	// Retail RA3 1.12 IDA (0x007B78D0 -> 0x0076CCC0 / 0x00796AA0 / 0x006EFC10):
	// Transforming units in air mode (LOCOMOTORSURFACE_AIR without KINDOF_AIRCRAFT: Jet Tengu, Chopper VX, Sky-Wing)
	// only run AI_aircraftCollide (0x0076CCC0) against other air units and never bounce/entangle with ground units or structures.
	if (Pathfinder::ra3Rules4Game() &&
	    !(GGC_LOGIC_ENV("GGC_RA3_AIRBORNE_TRANSFORM_COLLIDE_OLD") && GGC_LOGIC_ENV("GGC_RA3_AIRBORNE_TRANSFORM_COLLIDE_OLD")[0] == '1'))
	{
		auto isAirMode = [](const Object *u) -> Bool
		{
			if (!u)
				return FALSE;
			if (u->isKindOf(KINDOF_AIRCRAFT))
				return TRUE;
			const AIUpdateInterface *uai = u->getAI();
			const Locomotor *loco = uai ? uai->getCurLocomotor() : nullptr;
			return loco != nullptr && (loco->getLegalSurfaces() & LOCOMOTORSURFACE_AIR) != 0;
		};
		const Bool myAir = isAirMode(obj);
		const Bool hisAir = isAirMode(other);
		if (myAir != hisAir)
			return;
	}

	PhysicsBehavior* otherPhysics = other->getPhysics();
	if (otherPhysics)
	{
		if (otherPhysics->isIgnoringCollisionsWith(obj->getID()))
		{
			return;
		}
	}
	else
	{
		// if the object we have collided with has no physics, it is insubstantial
		// (exception: if it's immobile.)
		if (!otherImmobile)
		{
			return;
		}
	}


	if (checkForOverlapCollision(other))
	{
		// we should overlap them, rather than bounce them, so punt here.
		// (note that we do this prior to checking for Physics update,
		// because Overlap doesn't require 'other' to have Physics...)
		return;
	}

	// OpenCNC (rules 4, M3: physicsPart(PHYS_PUSH)): Red Alert 3's response to the bump first (7B78D0 -> 786210:
	// RA3Push); when it handled it, nothing of Generals' follows (no blocking, no spring)
	if (ai != nullptr && RA3Push::active(obj) && RA3Push::onCollide(obj, other))
		return;

	Real mass = getMass();
	if (immobile)
		mass = 999999.0f;

	if (ai)
	{
		// AI objects move under their own initiative, not by getting bounced.  jba.
		// unless they are dead & colliding with something immobile. (srj)
		// or parachuting and colliding with something immobile. (srj)
		if (!((obj->isEffectivelyDead() || obj->testStatus(OBJECT_STATUS_PARACHUTING)) && otherImmobile))
		{
			Bool doForce = ai->processCollision(this, other);
			if (!doForce)
				return;
		}

	}

	pushApart(other, otherImmobile);
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (the four-line plan, P1): the push apart of two colliding objects, split from onCollide unchanged: against
	an immobile object a bounce that stops our motion (or a crash), otherwise a spring force out of the overlap. Only
	our object is pushed (the other gets its own onCollide). P3 (pushing and giving way, stage 5) gives the SAGE rules
	their response here; Generals' stays as it is. */
void PhysicsBehavior::pushApart( Object *other, Bool otherImmobile )
{
	Object *obj = getObject();

	Coord3D usCenter, themCenter;
	obj->getGeometryInfo().getCenterPosition(*obj->getPosition(), usCenter);
	other->getGeometryInfo().getCenterPosition(*other->getPosition(), themCenter);

	Coord3D delta;
	delta.x = themCenter.x - usCenter.x;
	delta.y = themCenter.y - usCenter.y;
	delta.z = themCenter.z - usCenter.z;

	Real distSqr, usRadius, themRadius;
	if (obj->isAboveTerrain())
	{
		// do 3d testing.
		usRadius = obj->getGeometryInfo().getBoundingSphereRadius();
		themRadius = other->getGeometryInfo().getBoundingSphereRadius();
		distSqr = sqr(delta.x) + sqr(delta.y) + sqr(delta.z);
	}
	else
	{
		// do 2d testing.
		usRadius = obj->getGeometryInfo().getBoundingCircleRadius();
		themRadius = other->getGeometryInfo().getBoundingCircleRadius();
		distSqr = sqr(delta.x) + sqr(delta.y);
		delta.z = 0;
	}

	if (distSqr > sqr(usRadius + themRadius))
	{
		// We don't overlap at all.  How did we get here?
		return;
	}


	m_lastCollidee = other->getID();

	Real dist = sqrtf(distSqr);
	Real overlap = usRadius + themRadius - dist;

	// if objects are coincident, dist is zero, so force would be infinite -- clearly
	// not what we want. so just cap it here for now. (srj)
	if (dist < 1.0f)
		dist = 1.0f;

	if (getAllowCollideForce())
	{
		// OpenCNC nav redesign P1-S4: a unit driven by the steering layer avoids
		// through ORCA only; the spring repulsion here must not fight it (the
		// static-building "nuke the velocity" cheat below stays as the last
		// resort: it only runs into play when steering's obstacle set lags).
		if (LogicPhysics::steeringReplacesPush(getObject(), otherImmobile))
		{
			return;
		}
		Real factor;
		Coord3D force;
		if (otherImmobile && !obj->isDestroyed())
		{
			if (obj->testStatus(OBJECT_STATUS_PARACHUTING))
			{
				// don't let us intersect buildings. cheat. applying a force won't work
				// cuz we are usually braking. jam it.
				Object* objToBounce = obj;
				while (objToBounce->getContainedBy() != nullptr)
					objToBounce = objToBounce->getContainedBy();

				Real bounceOutDist = usRadius * 0.1f;
				Coord3D tmp = *objToBounce->getPosition();
				tmp.x -= bounceOutDist * delta.x / dist;
				tmp.y -= bounceOutDist * delta.y / dist;
				objToBounce->setPosition(&tmp);

				objToBounce->getPhysics()->scrubVelocity2D(0);
				return;
			}

			// if other is immobile, we must apply enough force to at least stop our motion,
			// and preferably negate it, otherwise we will pass thru the object. so cheat,
			// and act like we're bouncing off the ground.

			const Real MIN_STIFF = 0.01f;
			const Real MAX_STIFF = 0.99f;
			Real stiffness = TheGlobalData->m_structureStiffness;
			if (stiffness < MIN_STIFF) stiffness = MIN_STIFF;
			if (stiffness > MAX_STIFF) stiffness = MAX_STIFF;
			// huh huh, he said "stiff"

			Real mag = getVelocityMagnitude();
			const Real MINBOUNCESPEED = 1.0f/(LOGICFRAMES_PER_SECOND*5.0f);
			if (mag < MINBOUNCESPEED)
				mag = MINBOUNCESPEED;
			factor = -mag * getMass() * stiffness;

			// if we are moving down, we may want to blow ourselves into smithereens....
			if (delta.z < 0.0f &&
					obj->getPosition()->z >= TheGlobalData->m_defaultStructureRubbleHeight)
			{
				if (other->isKindOf(KINDOF_STRUCTURE))
				{
					// fall into a building. if a vehicle, blow up. then destroy ourself (not die), regardless.
					if (obj->isKindOf(KINDOF_VEHICLE))
					{
#if RETAIL_COMPATIBLE_CRC
						TheWeaponStore->createAndFireTempWeapon(getPhysicsBehaviorModuleData()->m_vehicleCrashesIntoBuildingWeaponTemplate, obj, obj->getPosition());
#else
						// TheSuperHackers @bugfix Stubbjax 17/05/2026 Prevent building collisions from dealing collateral damage to other objects.
						const WeaponTemplate* weaponTemplate = getPhysicsBehaviorModuleData()->m_vehicleCrashesIntoBuildingWeaponTemplate;
						if (weaponTemplate != nullptr)
						{
							WeaponBonus nullBonus;

							DamageInfo damageInfo;
							damageInfo.in.m_damageType = weaponTemplate->getDamageType();
							damageInfo.in.m_deathType = weaponTemplate->getDeathType();
							damageInfo.in.m_sourceID = obj->getID();
							damageInfo.in.m_sourcePlayerMask = obj->getControllingPlayer() ? obj->getControllingPlayer()->getPlayerMask() : 0;
							damageInfo.in.m_amount = weaponTemplate->getPrimaryDamage(nullBonus);

							other->attemptDamage(&damageInfo);
							FXList::doFXObj(weaponTemplate->getFireFX(obj->getVeterancyLevel()), obj);
						}
#endif
					}
					TheGameLogic->destroyObject(obj);
					return;
				}
				else
				{
					// fall into a nonbuilding -- whatever. if we're a vehicle, quietly do a little damage.
					if (obj->isKindOf(KINDOF_VEHICLE))
					{
#if RETAIL_COMPATIBLE_CRC
						TheWeaponStore->createAndFireTempWeapon(getPhysicsBehaviorModuleData()->m_vehicleCrashesIntoNonBuildingWeaponTemplate, obj, obj->getPosition());
#else
						// TheSuperHackers @bugfix Stubbjax 19/04/2026 Prevent non-building collisions from repeatedly dealing collateral damage to other objects.
						const WeaponTemplate* weaponTemplate = getPhysicsBehaviorModuleData()->m_vehicleCrashesIntoNonBuildingWeaponTemplate;
						if (weaponTemplate != nullptr)
						{
							WeaponBonus nullBonus;

							DamageInfo damageInfo;
							damageInfo.in.m_damageType = weaponTemplate->getDamageType();
							damageInfo.in.m_deathType = weaponTemplate->getDeathType();
							damageInfo.in.m_sourceID = obj->getID();
							damageInfo.in.m_sourcePlayerMask = obj->getControllingPlayer() ? obj->getControllingPlayer()->getPlayerMask() : 0;
							damageInfo.in.m_amount = weaponTemplate->getPrimaryDamage(nullBonus);

							other->attemptDamage(&damageInfo);
							FXList::doFXObj(weaponTemplate->getFireFX(obj->getVeterancyLevel()), obj);
						}
#endif
					}
				}
			}

			// nuke the velocity. why? very simple: we want to ignore the previous vel in favor of
			// this. in theory, we could be clever and calculate the right force to apply to achieve this,
			// but then if we were still colliding next frame, we'd get a sudden 'acceleration' of bounce
			// that would look freakish. so cheat.
			m_vel.x = 0;
			m_vel.y = 0;
			m_vel.z = 0;
			m_velMag = INVALID_VEL_MAG;
		}
		else
		{
			if (overlap > 5.0f)
				overlap = 5.0f;
			factor = -overlap;
		}

		force.x = factor * delta.x / dist;
		force.y = factor * delta.y / dist;
		force.z = factor * delta.z / dist;	// will be zero for 2d case.
		DEBUG_ASSERTCRASH(!(_isnan(force.x) || _isnan(force.y) || _isnan(force.z)), ("PhysicsBehavior::onCollide force NAN!"));

		applyForce( &force );
	}
}

//-------------------------------------------------------------------------------------------------
static Bool perpsLogicallyEqual( Real perpOne, Real perpTwo )
{
	// Equality with a wiggle fudge.
  const Real PERP_RANGE = 0.15f;
	return fabs( perpOne - perpTwo ) <= PERP_RANGE;
}

//-------------------------------------------------------------------------------------------------
/** Do the collision
 *  Cases:
 *  * The crusheeOther is !OVERLAPPABLE or !CRUSHABLE.								Result: return false
 *  * The crusherMe is !CRUSHER.																			Result: return false
 *  * crusher is CRUSHER, crushee is CRUSHABLE but allied.						Result: return false
 *  * crusher is CRUSHER, crushee is OVERLAPPABLE but not CRUSHABLE.  Result: return false
 *  * crushee has no PhysicsBehavior.																	Result: return false
 *  * crusher is CRUSHER, crushee is CRUSHABLE, but is too hard.			Result: return false
 *  * crusher is CRUSHER, crushee is CRUSHABLE, hardness ok.					Result: crush, return true
 *
 * Return true if we want to skip having physics push us apart // LORENZEN
 */

//-------------------------------------------------------------------------------------------------
Bool PhysicsBehavior::checkForOverlapCollision(Object *other)
{
	//This is the most Supreme Truth... that unless I am moving right now, I may not crush anything!
	// OpenCNC (rules 4, round 24 C 24.6.2: 7A34E0) but one with CrushWhileStationary (LogicPhysics::ra3CrushesStationary)
	if ( isVerySmall3D( *getVelocity() ) && !LogicPhysics::ra3CrushesStationary( getObject() ) )
		return false;


  Object* crusherMe = getObject();
  Object* crusheeOther = other;

	//Determine if we can crush the other object.
	// OpenCNC (rules 4, round 24 C 24.6.2, E1: 7A34E0's ally rule, LogicPhysics::ra3MayCrush): no neutral or friend
	// crushed but by its exceptions, an UNMANNED victim (not crusher) the vehicles' exception; Generals' otherwise
	Bool selfCrushingOther = LogicPhysics::ra3MayCrush( crusherMe, crusheeOther, crusherMe->canCrushOrSquish( crusheeOther, TEST_CRUSH_ONLY ) );
	Bool selfBeingCrushed = LogicPhysics::ra3MayCrush( crusheeOther, crusherMe, crusheeOther->canCrushOrSquish( crusherMe, TEST_CRUSH_ONLY ) );
	// OpenCNC (Soviet Playtest-20 S3: 0x007CD250 / 0x0079C1F0) Apocalypse GrapplingHookUpdate handles front-grinder crush via
	// SovietHarpoonCrushWeapon (DelayTimeSeconds="1s") + SovietHarpoonGrindWeapon (25 dmg / 0.25s); suppress instant roadkill crush
	// while either vehicle is active in a harpoon grapple so a decelerating Apocalypse does not insta-kill its hooked target at 0.0s.
	const char *apocRewriteOld = GGC_LOGIC_ENV("GGC_RA3_APOC_HARPOON_REWRITE_OLD");
	if (TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !(apocRewriteOld != nullptr && apocRewriteOld[0] == '1'))
	{
		if (RA3WeaponStatuses::isOn(crusherMe, "GRAPPLE_UPDATE_ACTIVE") || RA3WeaponStatuses::isOn(crusheeOther, "IS_BEING_DRAGGED"))
			selfCrushingOther = FALSE;
		if (RA3WeaponStatuses::isOn(crusheeOther, "GRAPPLE_UPDATE_ACTIVE") || RA3WeaponStatuses::isOn(crusherMe, "IS_BEING_DRAGGED"))
			selfBeingCrushed = FALSE;
	}

	if( selfCrushingOther && selfBeingCrushed )
	{
		//Is it possible to crush and be crushed at the same time?
		DEBUG_CRASH( ("%s (Crusher:%d, Crushable:%d) is attempting to crush %s (Crusher:%d, Crushable:%d) but it is reciprocating -- shouldn't be possible!",
			crusherMe->getTemplate()->getName().str(), crusherMe->getCrusherLevel(), crusherMe->getCrushableLevel(),
			crusheeOther->getTemplate()->getName().str(), crusheeOther->getCrusherLevel(), crusheeOther->getCrushableLevel() ) );
		return false;
	}

	// if we are being crushed, then skip all this and return true;
	// this allows us to NOT react in the normal way and just be passive to the overlap...
	if( selfBeingCrushed )
	{
		return true;
	}

	// grab physics modules if there
	PhysicsBehavior *crusherPhysics = this;
	if( crusherPhysics == nullptr )
	{
		return false;
	}

	if( !selfCrushingOther )
	{
		return false;
	}

	// ok, add this to our list-of-overlapped-things.
	crusherPhysics->addOverlap(crusheeOther);
	if (!crusherPhysics->wasPreviouslyOverlapped(crusheeOther))
	{
		DamageInfo damageInfo;
		damageInfo.in.m_damageType = DAMAGE_CRUSH;
		damageInfo.in.m_deathType = DEATH_CRUSHED;
		damageInfo.in.m_sourceID = crusherMe->getID();
		damageInfo.in.m_amount = 0.0f;	// yes, that's right -- we don't want to do damage, just to trigger the minor DamageFX, if any
		crusheeOther->attemptDamage( &damageInfo );
	}

  const Coord3D *crusheePos = crusheeOther->getPosition();
  const Coord3D *crusherPos = crusherMe->getPosition();

	BodyModuleInterface* crusheeBody = crusheeOther->getBodyModule();
	Bool frontCrushed = crusheeBody->getFrontCrushed();
	Bool backCrushed = crusheeBody->getBackCrushed();
	if( !(frontCrushed && backCrushed) )
	{
		Bool crushIt = FALSE;

		const Coord3D *dir = crusherMe->getUnitDirectionVector2D();
		const Coord3D *crusheeDir = crusheeOther->getUnitDirectionVector2D();
		Real crushPointOffsetDistance = crusheeOther->getGeometryInfo().getMajorRadius() / 2;

		Coord3D crushPointOffset;
		crushPointOffset.x = crusheeDir->x * crushPointOffsetDistance;
		crushPointOffset.y = crusheeDir->y * crushPointOffsetDistance;
		crushPointOffset.z = 0;

		Coord3D comparisonCoord;
		Real dx, dy;

		/// @todo GS To account for different sized crushers, this should be redone as a box or circle test, not a point
		// First decide which crush point has the shortest perp to our direction ray.
//		Real bestPerp = 9999;
		CrushEnum crushTarget = NO_CRUSH;
		const Bool byDistance = LogicPhysics::crushSegmentByDistance(crusherMe);	// OpenCNC (P2)
		if( frontCrushed || backCrushed )
		{
			// Degenerate case; there is only one point to consider.
			// (OpenCNC, P2: Red Alert 3's crushes what is left of it whole)
			if( byDistance )
				crushTarget = TOTAL_CRUSH;
			else if( frontCrushed )
				crushTarget = BACK_END_CRUSH;
			else
				crushTarget = FRONT_END_CRUSH;
		}
		else if( byDistance )
		{
			// OpenCNC (P2, IDA round 11 §11.11): the nearest of its middle, back and front to the crusher (flat)
			const Real cx = crusheePos->x - crusherPos->x, cy = crusheePos->y - crusherPos->y;
			const Real center2 = cx * cx + cy * cy;
			const Real fx = cx + crushPointOffset.x, fy = cy + crushPointOffset.y;
			const Real front2 = fx * fx + fy * fy;
			const Real bx = cx - crushPointOffset.x, by = cy - crushPointOffset.y;
			const Real back2 = bx * bx + by * by;
			if( center2 <= front2 && center2 <= back2 )
				crushTarget = TOTAL_CRUSH;
			else if( back2 <= front2 )
				crushTarget = BACK_END_CRUSH;
			else
				crushTarget = FRONT_END_CRUSH;
		}
		else
		{
			// Else, there are three points.
			Real frontPerpLength, backPerpLength, centerPerpLength;
			Coord3D frontVector, backVector, centerVector;
			{
				comparisonCoord = *crusheePos;
				comparisonCoord.x += crushPointOffset.x;
				comparisonCoord.y += crushPointOffset.y;
				frontVector = comparisonCoord;
				frontVector.x -= crusherPos->x;
				frontVector.y -= crusherPos->y; //vector from me to the front crush point
				frontVector.z = 0;

				Real rayLength = frontVector.x * dir->x + frontVector.y * dir->y;
				Coord3D dirVector;
				dirVector.x = rayLength * dir->x;
				dirVector.y = rayLength * dir->y; //vector from me to point of perp along direction ray
				dirVector.z = 0;

				Coord3D perpVector;
				perpVector.x = dirVector.x - frontVector.x;
				perpVector.y = dirVector.y - frontVector.y; //vector from the front point perp to my direction
				perpVector.z = 0;

				frontPerpLength = perpVector.length();
			}
			{
				comparisonCoord = *crusheePos;
				comparisonCoord.x -= crushPointOffset.x;
				comparisonCoord.y -= crushPointOffset.y;
				backVector = comparisonCoord;
				backVector.x -= crusherPos->x;
				backVector.y -= crusherPos->y; //vector from me to the front crush point
				backVector.z = 0;

				Real rayLength = backVector.x * dir->x + backVector.y * dir->y;
				Coord3D dirVector;
				dirVector.x = rayLength * dir->x;
				dirVector.y = rayLength * dir->y; //vector from me to point of perp along direction ray
				dirVector.z = 0;

				Coord3D perpVector;
				perpVector.x = dirVector.x - backVector.x;
				perpVector.y = dirVector.y - backVector.y; //vector from the front point perp to my direction
				perpVector.z = 0;

				backPerpLength = perpVector.length();
			}
			{
				comparisonCoord = *crusheePos;
				centerVector = comparisonCoord;
				centerVector.x -= crusherPos->x;
				centerVector.y -= crusherPos->y; //vector from me to the front crush point
				centerVector.z = 0;

				Real rayLength = centerVector.x * dir->x + centerVector.y * dir->y;
				Coord3D dirVector;
				dirVector.x = rayLength * dir->x;
				dirVector.y = rayLength * dir->y; //vector from me to point of perp along direction ray
				dirVector.z = 0;

				Coord3D perpVector;
				perpVector.x = dirVector.x - centerVector.x;
				perpVector.y = dirVector.y - centerVector.y; //vector from the front point perp to my direction
				perpVector.z = 0;

				centerPerpLength = perpVector.length();
			}

			// Now find the shortest.  Use the straightline distance to crush point as tie breaker
			if( (frontPerpLength <= centerPerpLength)  && (frontPerpLength <= backPerpLength) )
			{
				if( perpsLogicallyEqual(frontPerpLength, centerPerpLength) ||
					perpsLogicallyEqual(frontPerpLength, backPerpLength)
					)
				{
					Real frontVectorLength = frontVector.length();
					if( perpsLogicallyEqual(frontPerpLength, centerPerpLength) )
					{
						Real centerVectorLength = centerVector.length();
						if( frontVectorLength < centerVectorLength )
							crushTarget = FRONT_END_CRUSH;
						else
							crushTarget = TOTAL_CRUSH;
					}
					else if( perpsLogicallyEqual(frontPerpLength, backPerpLength) )
					{
						Real backVectorLength = backVector.length();
						if( frontVectorLength < backVectorLength )
							crushTarget = FRONT_END_CRUSH;
						else
							crushTarget = BACK_END_CRUSH;
					}
				}
				else
				{
					crushTarget = FRONT_END_CRUSH;
				}
			}
			else if( (backPerpLength <= centerPerpLength)  && (backPerpLength <= frontPerpLength) )
			{
				if( perpsLogicallyEqual(backPerpLength, centerPerpLength) ||
					perpsLogicallyEqual(backPerpLength, frontPerpLength)
					)
				{
					Real backVectorLength = backVector.length();
					if( perpsLogicallyEqual(backPerpLength, centerPerpLength) )
					{
						Real centerVectorLength = centerVector.length();
						if( backVectorLength < centerVectorLength )
							crushTarget = BACK_END_CRUSH;
						else
							crushTarget = TOTAL_CRUSH;
					}
					else if( perpsLogicallyEqual(backPerpLength, frontPerpLength) )
					{
						Real frontVectorLength = frontVector.length();
						if( backVectorLength < frontVectorLength )
							crushTarget = BACK_END_CRUSH;
						else
							crushTarget = FRONT_END_CRUSH;
					}
				}
				else
				{
					crushTarget = BACK_END_CRUSH;
				}
			}
			else // centerperp is shortest
			{
				if( perpsLogicallyEqual(centerPerpLength, backPerpLength) ||
					perpsLogicallyEqual(centerPerpLength, frontPerpLength)
					)
				{
					Real centerVectorLength = centerVector.length();
					if( perpsLogicallyEqual(centerPerpLength, frontPerpLength) )
					{
						Real frontVectorLength = frontVector.length();
						if( centerVectorLength < frontVectorLength )
							crushTarget = TOTAL_CRUSH;
						else
							crushTarget = FRONT_END_CRUSH;
					}
					else if( perpsLogicallyEqual(centerPerpLength, backPerpLength) )
					{
						Real backVectorLength = backVector.length();
						if( centerVectorLength < backVectorLength )
							crushTarget = TOTAL_CRUSH;
						else
							crushTarget = BACK_END_CRUSH;
					}
				}
				else
				{
					crushTarget = TOTAL_CRUSH;
				}
			}
		}

		Real distanceTooFarSquared = 2.25 * crushPointOffsetDistance * crushPointOffsetDistance;
		// And just because there is only one crush point left doesn't
		// mean we automatically get it. (1.5x)^2 means if we are outside the crushed
		//front point, we will not auto get the back point (only 3/8 car spread)

		// Then ask ourselves if we have passed the correct crush point (dot < 0).
		if( crushTarget == TOTAL_CRUSH )
		{
			// Check the middle crush point
			comparisonCoord = *crusheePos; //copy so can move to each crush point

			dx = comparisonCoord.x - crusherPos->x;
			dy = comparisonCoord.y - crusherPos->y;

			Real dot = dir->x * dx + dir->y * dy;
			Real distanceSquared = (dx * dx) + (dy * dy);

			if( LogicPhysics::crushPointPassed(crusherMe, dot, distanceSquared, distanceTooFarSquared, *dir, comparisonCoord, *crusherPos, *getVelocity()) )
			{
				// Past target point, but not too far in distance or angle.
				crushIt = TRUE;
			}
		}
		else if( crushTarget == FRONT_END_CRUSH )
		{
			// Check the front point.
			comparisonCoord = *crusheePos;
			comparisonCoord.x += crushPointOffset.x;
			comparisonCoord.y += crushPointOffset.y;

			dx = comparisonCoord.x - crusherPos->x;
			dy = comparisonCoord.y - crusherPos->y;

			Real dot = dir->x * dx + dir->y * dy;
			Real distanceSquared = (dx * dx) + (dy * dy);

			if( LogicPhysics::crushPointPassed(crusherMe, dot, distanceSquared, distanceTooFarSquared, *dir, comparisonCoord, *crusherPos, *getVelocity()) )
			{
				// Past target point, but not too far in distance or angle.
				crushIt = TRUE;
			}
		}
		else if( crushTarget == BACK_END_CRUSH )
		{
			// Check back point
			comparisonCoord = *crusheePos;
			comparisonCoord.x -= crushPointOffset.x;
			comparisonCoord.y -= crushPointOffset.y;

			dx = comparisonCoord.x - crusherPos->x;
			dy = comparisonCoord.y - crusherPos->y;

			Real dot = dir->x * dx + dir->y * dy;
			Real distanceSquared = (dx * dx) + (dy * dy);

			if( LogicPhysics::crushPointPassed(crusherMe, dot, distanceSquared, distanceTooFarSquared, *dir, comparisonCoord, *crusherPos, *getVelocity()) )
			{
				// Past target point, but not too far in distance or angle.
				crushIt = TRUE;
			}
		}

		// OpenCNC (rules 4; IDA round 23 reader C, 23.6.5: SquishCollide's onCollide 7A34E0, E1 + E2): Red Alert 3 crushes
		// on contact, when the victim is not behind the crusher (LogicPhysics::crushesOnContact, crushDirectionPasses); the
		// passed-point test above is not used then (which end: CrushDie, the nearest now). GGC_RA3_CRUSH_CONTACT_OLD=1: as
		// before
		if( LogicPhysics::crushesOnContact(crusherMe, crusheeOther) )
			crushIt = LogicPhysics::crushDirectionPasses(crusherMe, crusheeOther, *getVelocity(), getForwardSpeed2D() < 0.0f);

		// OpenCNC (rules 4, the vehicle-style crush; 23.6.5: 7A34E0's branch, sh23.c E1 / E2): a vehicle on a vehicle, at the
		// contact (the direction check passing): the victim IMMOBILE, its kill after its CrushKillDelay (the victim's
		// physics, ra3StartVehicleCrush), the crusher's crushing sound then; not the passed-point kill. Not ours (E0):
		// 7A34E0's squish volume handed to the crusher's AI (SquishVolume_ctor / 5F450), its 0x19D for CrushAnimTime, the
		// FX. GGC_RA3_VEHICLE_CRUSH_OLD=1: the passed-point test, as before
		if( LogicPhysics::vehicleStyleCrush(crusherMe, crusheeOther) )
		{
			PhysicsBehavior *victimPhysics = crusheeOther->getPhysics();
			if( victimPhysics != nullptr
				&& LogicPhysics::crushDirectionPasses(crusherMe, crusheeOther, *getVelocity(), getForwardSpeed2D() < 0.0f)
				&& victimPhysics->ra3StartVehicleCrush(crusherMe) )
			{
				LogicPhysics::ra3ApplyCrushDeceleration(crusherMe, crusheeOther);
				if( LogicPhysics::crusherPlaysCrushingSound(crusherMe) )
				{
					AudioEventRTS crushing = *crusherMe->getTemplate()->getPerUnitSound( "SoundCrushing" );
					crushing.setObjectID( crusherMe->getID() );
					TheAudio->addAudioEvent( &crushing );
				}
			}
			// OpenCNC (rules 4, E138 12-01, NBM-2 / R44C-3: 7A34E0 / 7A3AD0) a victim without physics (the crushable obstacles', the
			// parked cars' UseVehicleStyleCrush) the same way, its kill kept by LogicPhysics::ra3StartPendingCrush
			// (GGC_RA3_CRUSH_KILLFLAG_OLD=1: vehicleStyleCrush is not for one without physics, as before)
			else if( victimPhysics == nullptr
				&& LogicPhysics::ra3StartPendingCrush(crusherMe, crusheeOther, *getVelocity(), getForwardSpeed2D() < 0.0f) )
			{
				LogicPhysics::ra3ApplyCrushDeceleration(crusherMe, crusheeOther);
				if( LogicPhysics::crusherPlaysCrushingSound(crusherMe) )
				{
					AudioEventRTS crushing = *crusherMe->getTemplate()->getPerUnitSound( "SoundCrushing" );
					crushing.setObjectID( crusherMe->getID() );
					TheAudio->addAudioEvent( &crushing );
				}
			}
			crushIt = FALSE;
		}

		// OpenCNC (rules 4, round 24 C 24.6.3, E1: 78E220) the kill at once only at MinCrushVelocityPercent of its top speed
		if( crushIt && !LogicPhysics::ra3CrushFastEnough(crusherMe) )
			crushIt = FALSE;

		if( crushIt )
		{
			LogicPhysics::ra3ApplyCrushDeceleration(crusherMe, crusheeOther);
			// OpenCNC (Red Alert 3, R5.12): the crusher's crushing sound (its SoundCrushing), as it crushes
			if( LogicPhysics::crusherPlaysCrushingSound(crusherMe) && !crusheeOther->isEffectivelyDead() )
			{
				AudioEventRTS crushing = *crusherMe->getTemplate()->getPerUnitSound( "SoundCrushing" );
				crushing.setObjectID( crusherMe->getID() );
				TheAudio->addAudioEvent( &crushing );
			}
			// do a boat load of crush damage, and the onDie will handle cases like crushed car object
			// (OpenCNC rules 4, round 26 C 8 (c) c1' / c1'': 7A34E0 LABEL_67) the crusher's CrushWeapon, or the max health
			if( !LogicPhysics::ra3CrushKill( crusherMe, crusherMe->getID(), crusheeOther, TRUE ) )
			{
			DamageInfo damageInfo;
			damageInfo.in.m_damageType = DAMAGE_CRUSH;
			damageInfo.in.m_deathType = DEATH_CRUSHED;
			damageInfo.in.m_sourceID = crusherMe->getID();
			damageInfo.in.m_amount = HUGE_DAMAGE_AMOUNT;			// make sure they die
			crusheeOther->attemptDamage( &damageInfo );
			}
		}

	}

	return true;
}

// ------------------------------------------------------------------------------------------------
/** Test whether unit needs to die because of being on illegal cell, upside down, outside legal bounds **/
// ------------------------------------------------------------------------------------------------
void PhysicsBehavior::testStunnedUnitForDestruction()
{
	// Only do test if unit is stunned
	if (!getFlag(IS_STUNNED))
		return;

	// Grab the object
	Object *obj = getObject();
	const Coord3D *pos = obj->getPosition();

	// If a stunned object is upside down when it hits the ground, kill it
	if(obj->getTransformMatrix()->Get_Z_Vector().Z < 0.0f)
	{
		obj->kill();
		return;
	}

	// Check if unit has exited playable area. If so, kill it
  if (obj->isOffMap())
	{
     obj->kill();
		 return;
  }

	// Check for being in cells that the unit has no locomotor for
	AIUpdateInterface *aiInt = obj->getAI();
	if (!aiInt) return;

	// Check for object being stuck on cliffs. If so kill it
	if (TheTerrainLogic->isCliffCell(pos->x, pos->y) && !aiInt->hasLocomotorForSurface(LOCOMOTORSURFACE_CLIFF))
	{
		obj->kill();
		return;
	}

	// Check for object being stuck on water. If so kill it
	if (TheTerrainLogic->isUnderwater(pos->x, pos->y) && !aiInt->hasLocomotorForSurface(LOCOMOTORSURFACE_WATER))
	{
		obj->kill();
		return;
	}
}

// ------------------------------------------------------------------------------------------------
/** CRC */
// ------------------------------------------------------------------------------------------------
void PhysicsBehavior::crc( Xfer *xfer )
{

	// extend base class
	UpdateModule::crc( xfer );

}

// ------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version
	* 3: OpenCNC (P2): Red Alert 3's ballistic flight (written for Red Alert 3's objects only) */
// ------------------------------------------------------------------------------------------------
void PhysicsBehavior::xfer( Xfer *xfer )
{

	// version (OpenCNC (P2): 3, Red Alert 3's objects only: their ballistic flight; 4: the vehicle-style crush's kill;
	// Generals' saves as they were)
	const XferVersion currentVersion = LogicPhysics::sage(getObject()) ? 4 : 2;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	// extend base class
	UpdateModule::xfer( xfer );

	// yaw rate
	xfer->xferReal( &m_yawRate );

	// roll rate
	xfer->xferReal( &m_rollRate );

	// pitch rate
	xfer->xferReal( &m_pitchRate );

	// we dont' need to mess with sound stuff
	// m_bounceSound <---- do nothing with this

	// accel
	xfer->xferCoord3D( &m_accel );

	// prev accel
	xfer->xferCoord3D( &m_prevAccel );

	// velocity
	xfer->xferCoord3D( &m_vel );

	// prevPos (now defunct)
	if (version < 2)
	{
		Coord3D tmp;
		tmp.zero();
		xfer->xferCoord3D( &tmp );
	}

	// turning
	xfer->xferUser( &m_turning, sizeof( PhysicsTurningType ) );

	// ignore collisions with
	xfer->xferObjectID( &m_ignoreCollisionsWith );

	// flags
	xfer->xferInt( &m_flags );

	// mass
	xfer->xferReal( &m_mass );

	// current overlap
	xfer->xferObjectID( &m_currentOverlap );

	// previous overlap
	xfer->xferObjectID( &m_previousOverlap );

	// motive force applied
	xfer->xferUnsignedInt( &m_motiveForceExpires );

	// extra bounciness
	xfer->xferReal( &m_extraBounciness );

	// extra friction
	xfer->xferReal( &m_extraFriction );

	// we don't need to save/load this, it is acquired on object creation
	// m_pui  <---- do nothing with this

	// mag of current vel
	xfer->xferReal( &m_velMag );

	// OpenCNC (P2): Red Alert 3's ballistic flight
	if (version >= 3)
		ra3XferFlight( xfer );

	// OpenCNC (rules 4): the vehicle-style crush's kill
	if (version >= 4)
	{
		xfer->xferUnsignedInt( &m_ra3CrushKillFrame );
		xfer->xferObjectID( &m_ra3CrushKiller );
	}

}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, the vehicle-style crush; 7A34E0, sh23.c E1): IMMOBILE (status 51: the engine's and Red Alert 3's),
	the kill after LogicPhysics::vehicleCrushKillDelay; once */
//-------------------------------------------------------------------------------------------------
Bool PhysicsBehavior::ra3StartVehicleCrush(Object *crusher)
{
	Object *victim = getObject();
	if (m_ra3CrushKillFrame != 0 || crusher == nullptr || victim->isEffectivelyDead())
		return FALSE;
	victim->setStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_IMMOBILE));
	RA3WeaponStatuses::setByEngine(victim, "IMMOBILE", TRUE);
	m_ra3CrushKillFrame = TheGameLogic->getFrame() + LogicPhysics::vehicleCrushKillDelay(crusher, victim);
	m_ra3CrushKiller = crusher->getID();
	setWakeFrame(victim, UPDATE_SLEEP_NONE);
	return TRUE;
}

// ------------------------------------------------------------------------------------------------
/** Load post process */
// ------------------------------------------------------------------------------------------------
void PhysicsBehavior::loadPostProcess()
{

	// extend base class
	UpdateModule::loadPostProcess();

}
