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

// ZHPhysicsBehavior.h
// Simple rigid body physics (Generals, Zero Hour)
// Author: Michael S. Booth, November 2001

#pragma once

#include "GameLogic/Module/PhysicsUpdate.h"

//-------------------------------------------------------------------------------------------------
class ZHPhysicsBehaviorModuleData : public UpdateModuleData
{
public:
	Real	m_mass;
	Real	m_shockResistance;
	Real	m_shockMaxYaw;
	Real	m_shockMaxPitch;
	Real	m_shockMaxRoll;
	Real	m_forwardFriction;
	Real	m_lateralFriction;
	Real	m_ZFriction;
	Real	m_aerodynamicFriction;	// The percent of the wind resistance effect you suffer from
	Real	m_centerOfMassOffset;	// Distance the center of mass is from the center of geometry, to control pitch rate
	Bool	m_killWhenRestingOnGround;	// when airborne==false and vel==0, kill it.
	Bool	m_allowBouncing;
	Bool	m_allowCollideForce;
	Real	m_minFallSpeedForDamage;
	Real	m_fallHeightDamageFactor;
	Real	m_pitchRollYawFactor;

	const WeaponTemplate* m_vehicleCrashesIntoBuildingWeaponTemplate;
	const WeaponTemplate* m_vehicleCrashesIntoNonBuildingWeaponTemplate;

	ZHPhysicsBehaviorModuleData();
	static void buildFieldParse(MultiIniFieldParse& p);
};

//-------------------------------------------------------------------------------------------------
/**
 * Simple rigid body physics update module
 */
class ZHPhysicsBehavior : public PhysicsBehavior
{

	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( ZHPhysicsBehavior, "PhysicsBehavior" )

public:
	// (the module's name in the INI files, the saves and the name keys stays PhysicsBehavior: ModuleFactory, Object's constructor)
	static Module* friend_newModuleInstance( Thing *thing, const ModuleData* moduleData ) { return newInstance( ZHPhysicsBehavior )( thing, moduleData ); }
	virtual NameKeyType getModuleNameKey() const override { static NameKeyType nk = NAMEKEY("PhysicsBehavior"); return nk; }
protected:
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;

	MAKE_STANDARD_MODULE_DATA_MACRO_ABC( ZHPhysicsBehavior, ZHPhysicsBehaviorModuleData )

public:
	ZHPhysicsBehavior( Thing *thing, const ModuleData* moduleData );
	// virtual destructor prototype defined by MemoryPoolObject

	// CollideModuleInterface
	virtual void onCollide( Object *other, const Coord3D *loc, const Coord3D *normal ) override;

	// UpdateModuleInterface
	virtual UpdateSleepTime update() override;
	// Disabled conditions to process -- all
	virtual DisabledMaskType getDisabledTypesToProcess() const override { return DISABLEDMASK_ALL; }

	virtual void applyForce( const Coord3D *force ) override;		///< apply a force at the object's CG
	virtual void applyShock( const Coord3D *force ) override;					///< apply a shockwave force against the object's CG
	virtual void applyRandomRotation() override;											  ///< apply a random rotation at the object's CG
	virtual void addVelocityTo(const Coord3D* vel) override;

	/**
		identical to applyForce, except that no forward friction will be applied to the physics
		this frame. (lateral and z-friction will still be applied.)
	*/
	virtual void applyMotiveForce( const Coord3D *force ) override;

	/** This is a force clear for when objects are going out of bounds, so the locomotor
		can push them back into legal space. */
	virtual void clearAcceleration() override { m_accel.zero(); }

	/**
		add the velocity of 'this' to 'that'... useful when a unit disgorges another unit
		and you want to maintain relative velocities
	*/
	virtual void transferVelocityTo(PhysicsBehavior* that) const override;

	virtual void setAngles( Real yaw, Real pitch, Real roll ) override;
	virtual Real getMass() const override;
	virtual Real getGravity() const;
	virtual void setMass( Real mass ) override { m_mass = mass; }
	virtual Real getCenterOfMassOffset() const override { return getZHPhysicsBehaviorModuleData()->m_centerOfMassOffset; }

	virtual const Coord3D *getAcceleration() const override { return &m_prevAccel; }		///< get last frame's acceleration
	virtual const Coord3D *getVelocity() const override { return &m_vel; }			///< get current velocity
	virtual Real getVelocityMagnitude() const override;																		///< return velocity magnitude (speed)
	virtual Real getForwardSpeed2D() const override;															///< compute speed along object's 2d direction vector
	virtual Real getForwardSpeed3D() const override;															///< compute speed along object's 3d direction vector

#if USE_RETAIL_PHYSICS_FORWARD_SPEED_DISCREPANCY_IN_CINEMATICS()
	static Bool useLegacyForwardSpeedInCinematics();
#endif

	static Bool useLegacyForwardSpeed();
	virtual Bool hasLegacyForwardSpeed() const { return useLegacyForwardSpeed(); }	///< this object's

	virtual ObjectID getCurrentOverlap() const override;					///< return object(s) being overlapped
	virtual ObjectID getPreviousOverlap() const override;					///< return object(s) that were overlapped last frame
	virtual ObjectID getLastCollidee() const override;					///< return object that was last collided with... can be quite old
	Bool isCurrentlyOverlapped(Object *obj) const;
	Bool wasPreviouslyOverlapped(Object *obj) const;
	void addOverlap(Object *obj);

	virtual Bool isMotive() const override;

	virtual PhysicsTurningType getTurning() const override { return m_turning; }		///< 0 = not turning, -1 = turn negative, 1 = turn positive.
	virtual void setTurning(PhysicsTurningType turning) override { m_turning = turning; }

	/** This is a force scrub for velocity when ai objects are colliding. */
	virtual void scrubVelocity2D( Real desiredVelocity ) override;

	// note that, unlike scrubVelocity2D(), this is a signed limit
	virtual void scrubVelocityZ( Real desiredVelocity ) override;

	virtual void setPitchRate(Real pitch) override;
	virtual void setRollRate(Real roll) override;
	virtual void setYawRate(Real yaw) override;

	virtual void setAllowToFall(Bool allow) override { setFlag(ALLOW_TO_FALL, allow); }
	virtual void setStickToGround(Bool allow) override { setFlag(STICK_TO_GROUND, allow); }
	virtual void setAllowBouncing(Bool allow) override { setFlag(ALLOW_BOUNCE, allow); }
	virtual void setAllowCollideForce(Bool allow) override { setFlag(ALLOW_COLLIDE_FORCE, allow); }
	virtual void setAllowAirborneFriction(Bool allow) override { setFlag(APPLY_FRICTION2D_WHEN_AIRBORNE, allow); }
	virtual void setImmuneToFallingDamage(Bool allow) override { setFlag(IMMUNE_TO_FALLING_DAMAGE, allow); }
	virtual void setStunned(Bool allow) override { setFlag(IS_STUNNED, allow); }

	virtual Bool getAllowToFall() const override { return getFlag(ALLOW_TO_FALL); }

	virtual void setIsInFreeFall(Bool allow) override { setFlag(IS_IN_FREEFALL, allow); }
	virtual Bool getIsInFreeFall() const override { return getFlag(IS_IN_FREEFALL); }

	virtual Bool getIsStunned() const override { return getFlag(IS_STUNNED); }

	virtual void setExtraBounciness(Real b) override { m_extraBounciness = b; }
	virtual void setExtraFriction(Real b) override { m_extraFriction = b; }

	virtual void setBounceSound(const AudioEventRTS* bounceSound) override;
	virtual const AudioEventRTS* getBounceSound() override { return m_bounceSound ? m_bounceSound.Peek() : TheAudio->getValidSilentAudioEvent(); }

	virtual void resetDynamicPhysics() override;

	virtual Bool getAllowCollideForce() const override { return getFlag(ALLOW_COLLIDE_FORCE); }
	virtual Bool getKillWhenRestingOnGround() const override { return getZHPhysicsBehaviorModuleData()->m_killWhenRestingOnGround; }

protected:

	Real getAerodynamicFriction() const;
	Real getForwardFriction() const;
	Real getLateralFriction() const;
	Real getZFriction() const;

	void applyGravitationalForces();
	void applyFrictionalForces();
	Real integrateMotion(Matrix3D& mtx);
	Bool handleBounce(Real oldZ, Real newZ, Real groundZ, Coord3D* bounceForce);
	void applyYPRDamping(Real factor);
	virtual UpdateSleepTime calcSleepTime() const;

	void doBounceSound(const Coord3D& prevPos);

	Bool checkForOverlapCollision(Object *other);
	void pushApart(Object *other, Bool otherImmobile);

	void testStunnedUnitForDestruction();

	enum PhysicsFlagsType
	{
		// Note - written out in save/load xfer; don't change these numbers.
		STICK_TO_GROUND									= 0x0001,
		ALLOW_BOUNCE										= 0x0002,
		APPLY_FRICTION2D_WHEN_AIRBORNE	= 0x0004,
		UPDATE_EVER_RUN									= 0x0008,
		WAS_AIRBORNE_LAST_FRAME					= 0x0010,
		ALLOW_COLLIDE_FORCE							= 0x0020,
		ALLOW_TO_FALL										= 0x0040,
		HAS_PITCHROLLYAW								= 0x0080,
		IMMUNE_TO_FALLING_DAMAGE				= 0x0100,
		IS_IN_FREEFALL									= 0x0200,
		IS_IN_UPDATE										= 0x0400,
		IS_STUNNED											= 0x0800, // Added in Zero Hour
	};

	Real												m_yawRate;								///< rate of rotation around up vector
	Real												m_rollRate;								///< rate of rotation around forward vector
	Real												m_pitchRate;							///< rate or rotation around side vector
	RefCountPtr<DynamicAudioEventRTS> m_bounceSound;			///< The sound for when this thing bounces, or nullptr
	Coord3D											m_accel;									///< current acceleration
	Coord3D											m_prevAccel;							///< last frame's acceleration
	Coord3D											m_vel;										///< current velocity
	PhysicsTurningType					m_turning;								///< 0 = not turning, -1 = turn negative, 1 = turn positive.
	Int													m_flags;
	Real												m_mass;
	ObjectID										m_currentOverlap;					///< object(s) being overlapped, if any
	ObjectID										m_previousOverlap;				///< last frame's object(s) being overlapped
	ObjectID										m_lastCollidee;						///< ID of the last object I collided with, can be quite old.
	UnsignedInt									m_motiveForceExpires;			///< frames at which "recent" applyMotiveForce is no longer considered
	Real												m_extraBounciness;				///< modifier to ground stiffness
	Real												m_extraFriction;					///< modifier to friction(s)
	mutable Real								m_velMag;									///< magnitude of cur vel (recalced when m_vel changes)

	Bool												m_originalAllowBounce;		///< original state of allow bounce

	void setFlag(PhysicsFlagsType f, Bool set) { if (set) m_flags |= f; else m_flags &= ~f; }
	Bool getFlag(PhysicsFlagsType f) const { return (m_flags & f) != 0; }
};

//-------------------------------------------------------------------------------------------------
inline ObjectID ZHPhysicsBehavior::getCurrentOverlap() const
{
	return m_currentOverlap;
}

//-------------------------------------------------------------------------------------------------
inline ObjectID ZHPhysicsBehavior::getPreviousOverlap() const
{
	return m_previousOverlap;
}

//-------------------------------------------------------------------------------------------------
inline ObjectID ZHPhysicsBehavior::getLastCollidee() const
{
	return m_lastCollidee;
}
