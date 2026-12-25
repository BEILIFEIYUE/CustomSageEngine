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

// FILE: RA3PhysicsOldSteps.cpp
// A copy of ZHPhysicsBehavior's steps for RA3PhysicsBehavior's old update (RA3PhysicsOldSteps.h)

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/AudioEventRTS.h"
#include "Common/GameAudio.h"
#include "Common/GlobalData.h"
#include "Common/Player.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/FXList.h"
#include "GameLogic/AI.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/AI/Steering/SteeringSystem.h"
#include "GameLogic/LogicRandomValue.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/RA3PhysicsOldSteps.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"
#include "WWMath/DetMath.h"

const Real DEFAULT_MASS = 1.0f;

const Real DEFAULT_SHOCK_YAW = 0.05f;
const Real DEFAULT_SHOCK_PITCH = 0.025f;
const Real DEFAULT_SHOCK_ROLL = 0.025f;

const Real DEFAULT_FORWARD_FRICTION = 0.15f;
const Real DEFAULT_LATERAL_FRICTION = 0.15f;
const Real DEFAULT_Z_FRICTION = 0.8f;
const Real DEFAULT_AERO_FRICTION = 0.0f;

const Real MIN_AERO_FRICTION = 0.00f;
const Real MIN_NON_AERO_FRICTION = 0.01f;
const Real MAX_FRICTION = 0.99f;

#define MOTIVE_FRAMES ((Int)(LOGICFRAMES_PER_SECOND / 3))

#define SLEEPY_PHYSICS

//-------------------------------------------------------------------------------------------------
static Real heightToSpeed(Real height)
{
	return sqrt(fabs(2.0f * TheGlobalData->m_gravity * height));
}

//-------------------------------------------------------------------------------------------------
RA3PhysicsOldStepsData::RA3PhysicsOldStepsData()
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
	m_fallHeightDamageFactor = 1.0f;
	m_pitchRollYawFactor = 2.0f;
	m_vehicleCrashesIntoBuildingWeaponTemplate = TheWeaponStore->findWeaponTemplate("VehicleCrashesIntoBuildingWeapon");
	m_vehicleCrashesIntoNonBuildingWeaponTemplate = TheWeaponStore->findWeaponTemplate("VehicleCrashesIntoNonBuildingWeapon");
}

//-------------------------------------------------------------------------------------------------
static void parseHeightToSpeed( INI* ini, void * /*instance*/, void *store, const void* /*userData*/ )
{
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
/*static*/ void RA3PhysicsOldStepsData::buildFieldParse(MultiIniFieldParse& p)
{
  UpdateModuleData::buildFieldParse(p);

	static const FieldParse dataFieldParse[] =
	{
		{ "Mass",								INI::parsePositiveNonZeroReal,		nullptr, offsetof( RA3PhysicsOldStepsData, m_mass ) },

		{ "ShockResistance",		INI::parsePositiveNonZeroReal,		nullptr, offsetof( RA3PhysicsOldStepsData, m_shockResistance ) },
		{ "ShockMaxYaw",				INI::parsePositiveNonZeroReal,		nullptr, offsetof( RA3PhysicsOldStepsData, m_shockMaxYaw ) },
		{ "ShockMaxPitch",			INI::parsePositiveNonZeroReal,		nullptr, offsetof( RA3PhysicsOldStepsData, m_shockMaxPitch ) },
		{ "ShockMaxRoll",				INI::parsePositiveNonZeroReal,		nullptr, offsetof( RA3PhysicsOldStepsData, m_shockMaxRoll ) },

		{ "ForwardFriction",			parseFrictionPerSec,		nullptr, offsetof( RA3PhysicsOldStepsData, m_forwardFriction ) },
		{ "LateralFriction",			parseFrictionPerSec,		nullptr, offsetof( RA3PhysicsOldStepsData, m_lateralFriction ) },
		{ "ZFriction",						parseFrictionPerSec,		nullptr, offsetof( RA3PhysicsOldStepsData, m_ZFriction ) },
		{ "AerodynamicFriction",	parseFrictionPerSec,		nullptr, offsetof( RA3PhysicsOldStepsData, m_aerodynamicFriction ) },

		{ "CenterOfMassOffset",	INI::parseReal,		nullptr, offsetof( RA3PhysicsOldStepsData, m_centerOfMassOffset ) },
		{ "AllowBouncing",			INI::parseBool,		nullptr, offsetof( RA3PhysicsOldStepsData, m_allowBouncing ) },
		{ "AllowCollideForce",	INI::parseBool,		nullptr, offsetof( RA3PhysicsOldStepsData, m_allowCollideForce ) },
		{ "KillWhenRestingOnGround", INI::parseBool, nullptr, offsetof( RA3PhysicsOldStepsData, m_killWhenRestingOnGround) },

		{ "MinFallHeightForDamage",			parseHeightToSpeed,		nullptr, offsetof( RA3PhysicsOldStepsData, m_minFallSpeedForDamage) },
		{ "FallHeightDamageFactor",			INI::parseReal,		nullptr, offsetof( RA3PhysicsOldStepsData, m_fallHeightDamageFactor) },
		{ "PitchRollYawFactor",			INI::parseReal,		nullptr, offsetof( RA3PhysicsOldStepsData, m_pitchRollYawFactor) },

		{ "VehicleCrashesIntoBuildingWeaponTemplate", INI::parseWeaponTemplate, nullptr, offsetof(RA3PhysicsOldStepsData, m_vehicleCrashesIntoBuildingWeaponTemplate) },
		{ "VehicleCrashesIntoNonBuildingWeaponTemplate", INI::parseWeaponTemplate, nullptr, offsetof(RA3PhysicsOldStepsData, m_vehicleCrashesIntoNonBuildingWeaponTemplate) },

		{ nullptr, nullptr, nullptr, 0 }
	};
  p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
const Real INVALID_VEL_MAG = -1.0f;

//-------------------------------------------------------------------------------------------------
RA3PhysicsOldSteps::RA3PhysicsOldSteps( Thing *thing, const ModuleData* moduleData ) : PhysicsBehavior( thing, moduleData )
{
	m_accel.zero();
	m_prevAccel = m_accel;
	m_vel.zero();
	m_velMag = 0.0f;
	m_yawRate = 0.0f;
	m_rollRate = 0.0f;
	m_pitchRate = 0.0f;
	m_mass = getRA3PhysicsOldStepsData()->m_mass;
	m_motiveForceExpires = 0;
	m_turning = TURN_NONE;

	m_flags = 0;
	m_extraBounciness = 0.0f;
	m_extraFriction = 0.0f;

	m_currentOverlap = INVALID_ID;
	m_previousOverlap = INVALID_ID;
	m_lastCollidee = INVALID_ID;

	// OpenCNC: the original never sets m_originalAllowBounce (the pool's zeroes: FALSE), so a bounce that ends always
	// turns bouncing off, also with AllowBouncing = Yes. The module data's value here changed 6v6 replays from frame 5006
	m_originalAllowBounce = FALSE;
	setAllowBouncing(getRA3PhysicsOldStepsData()->m_allowBouncing);
	setAllowCollideForce(getRA3PhysicsOldStepsData()->m_allowCollideForce);

	m_bounceSound = nullptr;

#ifdef SLEEPY_PHYSICS
	setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
#endif
}

//-------------------------------------------------------------------------------------------------
RA3PhysicsOldSteps::~RA3PhysicsOldSteps()
{
}

//-------------------------------------------------------------------------------------------------
Real RA3PhysicsOldSteps::getAerodynamicFriction() const
{
	Real f = getRA3PhysicsOldStepsData()->m_aerodynamicFriction + m_extraFriction;
	if (f < MIN_AERO_FRICTION) f = MIN_AERO_FRICTION;
	if (f > MAX_FRICTION) f = MAX_FRICTION;
	return f;
}

//-------------------------------------------------------------------------------------------------
Real RA3PhysicsOldSteps::getForwardFriction() const
{
	Real f = getRA3PhysicsOldStepsData()->m_forwardFriction + m_extraFriction;
	if (f < MIN_NON_AERO_FRICTION) f = MIN_NON_AERO_FRICTION;
	if (f > MAX_FRICTION) f = MAX_FRICTION;
	return f;
}

//-------------------------------------------------------------------------------------------------
Real RA3PhysicsOldSteps::getLateralFriction() const
{
	Real f = getRA3PhysicsOldStepsData()->m_lateralFriction + m_extraFriction;
	if (f < MIN_NON_AERO_FRICTION) f = MIN_NON_AERO_FRICTION;
	if (f > MAX_FRICTION) f = MAX_FRICTION;
	return f;
}

//-------------------------------------------------------------------------------------------------
Real RA3PhysicsOldSteps::getZFriction() const
{
	Real f = getRA3PhysicsOldStepsData()->m_ZFriction + m_extraFriction;
	if (f < MIN_NON_AERO_FRICTION) f = MIN_NON_AERO_FRICTION;
	if (f > MAX_FRICTION) f = MAX_FRICTION;
	return f;
}

//-------------------------------------------------------------------------------------------------
void RA3PhysicsOldSteps::applyForce( const Coord3D *force )
{
#if defined(RTS_DEBUG) || !RETAIL_COMPATIBLE_CRC
	DEBUG_ASSERTCRASH(!(_isnan(force->x) || _isnan(force->y) || _isnan(force->z)), ("RA3PhysicsOldSteps::applyForce force NAN!"));
#endif
	if (_isnan(force->x) || _isnan(force->y) || _isnan(force->z)) {
		return;
	}
	Real mass = getMass();
	Coord3D modForce = *force;
	if (isMotive())
	{
		const Coord3D *dir = getObject()->getUnitDirectionVector2D();
		Real lateralDot = force->x * (-dir->y) + force->y * dir->x;
		modForce.x = lateralDot * -dir->y;
		modForce.y = lateralDot * dir->x;
	}

	Real massInv = 1.0f / mass;
	m_accel.x += modForce.x * massInv;
	m_accel.y += modForce.y * massInv;
	m_accel.z += modForce.z * massInv;

#ifdef SLEEPY_PHYSICS
	if (!getFlag(IS_IN_UPDATE))
	{
		setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
	}
#endif
}

//-------------------------------------------------------------------------------------------------
void RA3PhysicsOldSteps::applyShock( const Coord3D *force )
{
	Coord3D resistedForce = *force;
	resistedForce.scale( 1.0f - min( 1.0f, max( 0.0f, getRA3PhysicsOldStepsData()->m_shockResistance ) ) );
	applyForce(&resistedForce);
}

//-------------------------------------------------------------------------------------------------
void RA3PhysicsOldSteps::applyRandomRotation()
{
	if (getFlag(STICK_TO_GROUND))	return;

	setAllowBouncing(true);

	Real randomModifier;

	randomModifier = GameLogicRandomValue(-1.0f, 1.0f);
	m_yawRate += getRA3PhysicsOldStepsData()->m_shockMaxYaw * randomModifier;

	randomModifier = GameLogicRandomValue(-1.0f, 1.0f);
	m_pitchRate += getRA3PhysicsOldStepsData()->m_shockMaxPitch * randomModifier;

	randomModifier = GameLogicRandomValue(-1.0f, 1.0f);
	m_rollRate += getRA3PhysicsOldStepsData()->m_shockMaxRoll * randomModifier;

#ifdef SLEEPY_PHYSICS
	if (!getFlag(IS_IN_UPDATE))
	{
		setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
	}
#endif
}

//-------------------------------------------------------------------------------------------------
Bool RA3PhysicsOldSteps::isMotive() const
{
	return m_motiveForceExpires > TheGameLogic->getFrame();
}

//-------------------------------------------------------------------------------------------------
void RA3PhysicsOldSteps::applyMotiveForce( const Coord3D *force )
{
	m_motiveForceExpires = 0;
	applyForce(force);
	m_motiveForceExpires = TheGameLogic->getFrame() + MOTIVE_FRAMES;
}

//-------------------------------------------------------------------------------------------------
void RA3PhysicsOldSteps::resetDynamicPhysics()
{
	m_accel.zero();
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
void RA3PhysicsOldSteps::applyGravitationalForces()
{
	m_accel.z += getGravity();
}

//-------------------------------------------------------------------------------------------------
Real RA3PhysicsOldSteps::getGravity() const
{
	return TheGlobalData->m_gravity;
}

//-------------------------------------------------------------------------------------------------
void RA3PhysicsOldSteps::applyFrictionalForces()
{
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
		Real aerodynamics = -getAerodynamicFriction();

		m_accel.x += m_vel.x * aerodynamics;
		m_accel.y += m_vel.y * aerodynamics;
		m_accel.z += m_vel.z * aerodynamics;

		applyYPRDamping(1.0f + aerodynamics);
	}
}

//-------------------------------------------------------------------------------------------------
Bool RA3PhysicsOldSteps::handleBounce(Real oldZ, Real newZ, Real groundZ, Coord3D* bounceForce)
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
void RA3PhysicsOldSteps::setPitchRate(Real pitch)
{
	m_pitchRate = pitch;
	setFlag(HAS_PITCHROLLYAW, (m_pitchRate != 0.0f || m_rollRate != 0.0f || m_yawRate != 0.0f));
}

//-------------------------------------------------------------------------------------------------
void RA3PhysicsOldSteps::setRollRate(Real roll)
{
	m_rollRate = roll;
	setFlag(HAS_PITCHROLLYAW, (m_pitchRate != 0.0f || m_rollRate != 0.0f || m_yawRate != 0.0f));
}

//-------------------------------------------------------------------------------------------------
void RA3PhysicsOldSteps::setYawRate(Real yaw)
{
	m_yawRate = yaw;
	setFlag(HAS_PITCHROLLYAW, (m_pitchRate != 0.0f || m_rollRate != 0.0f || m_yawRate != 0.0f));
}

//-------------------------------------------------------------------------------------------------
void RA3PhysicsOldSteps::applyYPRDamping(Real factor)
{
	m_pitchRate *= factor;
	m_rollRate *= factor;
	m_yawRate *= factor;
	setFlag(HAS_PITCHROLLYAW, (m_pitchRate != 0.0f || m_rollRate != 0.0f || m_yawRate != 0.0f));
}

//-------------------------------------------------------------------------------------------------
void RA3PhysicsOldSteps::setBounceSound(const AudioEventRTS* bounceSound)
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
Real RA3PhysicsOldSteps::integrateMotion(Matrix3D& mtx)
{
	Object* obj = getObject();

	applyGravitationalForces();
	applyFrictionalForces();

	m_vel.x += m_accel.x;
	m_vel.y += m_accel.y;
	m_vel.z += m_accel.z;

	const Real THRESH = 0.001f;
	if (fabsf(m_vel.x) < THRESH) m_vel.x = 0.0f;
	if (fabsf(m_vel.y) < THRESH) m_vel.y = 0.0f;
	if (fabsf(m_vel.z) < THRESH) m_vel.z = 0.0f;

	m_velMag = INVALID_VEL_MAG;

	const Real oldPosZ = mtx.Get_Z_Translation();

	if (obj->testStatus(OBJECT_STATUS_BRAKING))
	{
		if (!obj->isKindOf(KINDOF_PROJECTILE))
		{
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
UpdateSleepTime RA3PhysicsOldSteps::calcSleepTime() const
{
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
Real RA3PhysicsOldSteps::getVelocityMagnitude() const
{
	if (m_velMag == INVALID_VEL_MAG)
	{
		m_velMag = (Real)sqrtf( sqr(m_vel.x) + sqr(m_vel.y) + sqr(m_vel.z) );
	}
	return m_velMag;
}

//-------------------------------------------------------------------------------------------------
Real RA3PhysicsOldSteps::getForwardSpeed2D() const
{
	const Coord3D *dir = getObject()->getUnitDirectionVector2D();
	Real vx = m_vel.x * dir->x;
	Real vy = m_vel.y * dir->y;
	Real dot = vx + vy;

	return dot;
}

//-------------------------------------------------------------------------------------------------
Real RA3PhysicsOldSteps::getForwardSpeed3D() const
{
	Vector3 dir = getObject()->getTransformMatrix()->Get_X_Vector();
	Real vx = m_vel.x * dir.X;
	Real vy = m_vel.y * dir.Y;
	Real vz = m_vel.z * dir.Z;
	Real dot = vx + vy + vz;

	return dot;
}

//-------------------------------------------------------------------------------------------------
Bool RA3PhysicsOldSteps::isCurrentlyOverlapped(Object *obj) const
{
	return obj != nullptr && obj->getID() == m_currentOverlap;
}

//-------------------------------------------------------------------------------------------------
Bool RA3PhysicsOldSteps::wasPreviouslyOverlapped(Object *obj) const
{
	return obj != nullptr && obj->getID() == m_previousOverlap;
}

//-------------------------------------------------------------------------------------------------
void RA3PhysicsOldSteps::scrubVelocityZ( Real desiredVelocity )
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
void RA3PhysicsOldSteps::scrubVelocity2D( Real desiredVelocity )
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
void RA3PhysicsOldSteps::addOverlap(Object *obj)
{
	if (obj && !isCurrentlyOverlapped(obj))
	{
		m_currentOverlap = obj->getID();
	}
}

//-------------------------------------------------------------------------------------------------
void RA3PhysicsOldSteps::transferVelocityTo(PhysicsBehavior* that) const
{
	if (that != nullptr)
	{
		// (one game's objects all have the same kind)
		RA3PhysicsOldSteps* to = static_cast<RA3PhysicsOldSteps*>(that);
		to->m_vel.add(m_vel);
		to->m_velMag = INVALID_VEL_MAG;
	}
}

//-------------------------------------------------------------------------------------------------
void RA3PhysicsOldSteps::addVelocityTo( const Coord3D *vel)
{
	if (vel != nullptr)
		m_vel.add( *vel );
}

//-------------------------------------------------------------------------------------------------
void RA3PhysicsOldSteps::setAngles( Real yaw, Real pitch, Real roll )
{
	const Coord3D* pos = getObject()->getPosition();

	Matrix3D xfrm;
	xfrm.Make_Identity();
	xfrm.Translate( pos->x, pos->y, pos->z );
	xfrm.In_Place_Pre_Rotate_X( -roll );
	xfrm.In_Place_Pre_Rotate_Y( pitch );
	xfrm.In_Place_Pre_Rotate_Z( yaw );
	getObject()->setTransformMatrix( &xfrm );
}

//-------------------------------------------------------------------------------------------------
Real RA3PhysicsOldSteps::getMass() const
{
	Real mass = m_mass;
	ContainModuleInterface* contain = getObject()->getContain();
	if (contain)
		mass += contain->getContainedItemsMass();
	return mass;
}

//-------------------------------------------------------------------------------------------------
void RA3PhysicsOldSteps::doBounceSound(const Coord3D& prevPos)
{
	if (!m_bounceSound)
		return;

	const Real NORMAL_VEL_Z	= 0.25f;
	const Real NORMAL_MASS	= 50.0f;

	AudioEventRTS collisionSound = *m_bounceSound.Peek();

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
void RA3PhysicsOldSteps::pushApart( Object *other, Bool otherImmobile )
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
		usRadius = obj->getGeometryInfo().getBoundingSphereRadius();
		themRadius = other->getGeometryInfo().getBoundingSphereRadius();
		distSqr = sqr(delta.x) + sqr(delta.y) + sqr(delta.z);
	}
	else
	{
		usRadius = obj->getGeometryInfo().getBoundingCircleRadius();
		themRadius = other->getGeometryInfo().getBoundingCircleRadius();
		distSqr = sqr(delta.x) + sqr(delta.y);
		delta.z = 0;
	}

	if (distSqr > sqr(usRadius + themRadius))
	{
		return;
	}

	m_lastCollidee = other->getID();

	Real dist = sqrtf(distSqr);
	Real overlap = usRadius + themRadius - dist;

	if (dist < 1.0f)
		dist = 1.0f;

	if (getAllowCollideForce())
	{
		// OpenCNC (nav redesign P1): a unit the steering drives avoids the others through it, not by the push (but off immobile ones)
		if (!otherImmobile && TheSteering != nullptr && TheSteering->isSteered(getObject()->getID()))
		{
			return;
		}
		Real factor;
		Coord3D force;
		if (otherImmobile && !obj->isDestroyed())
		{
			if (obj->testStatus(OBJECT_STATUS_PARACHUTING))
			{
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

			const Real MIN_STIFF = 0.01f;
			const Real MAX_STIFF = 0.99f;
			Real stiffness = TheGlobalData->m_structureStiffness;
			if (stiffness < MIN_STIFF) stiffness = MIN_STIFF;
			if (stiffness > MAX_STIFF) stiffness = MAX_STIFF;

			Real mag = getVelocityMagnitude();
			const Real MINBOUNCESPEED = 1.0f/(LOGICFRAMES_PER_SECOND*5.0f);
			if (mag < MINBOUNCESPEED)
				mag = MINBOUNCESPEED;
			factor = -mag * getMass() * stiffness;

			if (delta.z < 0.0f &&
					obj->getPosition()->z >= TheGlobalData->m_defaultStructureRubbleHeight)
			{
				if (other->isKindOf(KINDOF_STRUCTURE))
				{
					if (obj->isKindOf(KINDOF_VEHICLE))
					{
#if RETAIL_COMPATIBLE_CRC
						TheWeaponStore->createAndFireTempWeapon(getRA3PhysicsOldStepsData()->m_vehicleCrashesIntoBuildingWeaponTemplate, obj, obj->getPosition());
#else
						const WeaponTemplate* weaponTemplate = getRA3PhysicsOldStepsData()->m_vehicleCrashesIntoBuildingWeaponTemplate;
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
					if (obj->isKindOf(KINDOF_VEHICLE))
					{
#if RETAIL_COMPATIBLE_CRC
						TheWeaponStore->createAndFireTempWeapon(getRA3PhysicsOldStepsData()->m_vehicleCrashesIntoNonBuildingWeaponTemplate, obj, obj->getPosition());
#else
						const WeaponTemplate* weaponTemplate = getRA3PhysicsOldStepsData()->m_vehicleCrashesIntoNonBuildingWeaponTemplate;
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
		force.z = factor * delta.z / dist;
		DEBUG_ASSERTCRASH(!(_isnan(force.x) || _isnan(force.y) || _isnan(force.z)), ("RA3PhysicsOldSteps::onCollide force NAN!"));

		applyForce( &force );
	}
}

// ------------------------------------------------------------------------------------------------
void RA3PhysicsOldSteps::testStunnedUnitForDestruction()
{
	if (!getFlag(IS_STUNNED))
		return;

	Object *obj = getObject();
	const Coord3D *pos = obj->getPosition();

	if(obj->getTransformMatrix()->Get_Z_Vector().Z < 0.0f)
	{
		obj->kill();
		return;
	}

  if (obj->isOffMap())
	{
     obj->kill();
		 return;
  }

	AIUpdateInterface *aiInt = obj->getAI();
	if (!aiInt) return;

	if (TheTerrainLogic->isCliffCell(pos->x, pos->y) && !aiInt->hasLocomotorForSurface(LOCOMOTORSURFACE_CLIFF))
	{
		obj->kill();
		return;
	}

	if (TheTerrainLogic->isUnderwater(pos->x, pos->y) && !aiInt->hasLocomotorForSurface(LOCOMOTORSURFACE_WATER))
	{
		obj->kill();
		return;
	}
}

// ------------------------------------------------------------------------------------------------
void RA3PhysicsOldSteps::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

// ------------------------------------------------------------------------------------------------
void RA3PhysicsOldSteps::xfer( Xfer *xfer )
{
	const XferVersion currentVersion = 2;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	UpdateModule::xfer( xfer );

	xfer->xferReal( &m_yawRate );
	xfer->xferReal( &m_rollRate );
	xfer->xferReal( &m_pitchRate );
	xfer->xferCoord3D( &m_accel );
	xfer->xferCoord3D( &m_prevAccel );
	xfer->xferCoord3D( &m_vel );

	if (version < 2)
	{
		Coord3D tmp;
		tmp.zero();
		xfer->xferCoord3D( &tmp );
	}

	xfer->xferUser( &m_turning, sizeof( PhysicsTurningType ) );
	xfer->xferObjectID( &m_ignoreCollisionsWith );
	xfer->xferInt( &m_flags );
	xfer->xferReal( &m_mass );
	xfer->xferObjectID( &m_currentOverlap );
	xfer->xferObjectID( &m_previousOverlap );
	xfer->xferUnsignedInt( &m_motiveForceExpires );
	xfer->xferReal( &m_extraBounciness );
	xfer->xferReal( &m_extraFriction );
	xfer->xferReal( &m_velMag );
}

// ------------------------------------------------------------------------------------------------
void RA3PhysicsOldSteps::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
