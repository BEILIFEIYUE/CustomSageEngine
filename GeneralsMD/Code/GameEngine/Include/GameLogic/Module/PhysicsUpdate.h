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

// PhysicsUpdate.h
// Simple rigid body physics
// Author: Michael S. Booth, November 2001

#pragma once

#include "Common/AudioEventRTS.h"
#include "Common/GameAudio.h"
#include "GameLogic/Module/BehaviorModule.h"
#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/Module/CollideModule.h"
#include "GameLogic/RA3Ballistic.h"	// OpenCNC (P2): Red Alert 3's ballistic flight

class Matrix3D;
class FXList;
class WeaponTemplate;

enum ObjectID CPP_11(: Int);

enum PhysicsTurningType CPP_11(: Int)
{
	TURN_NEGATIVE = -1,
	TURN_NONE = 0,
	TURN_POSITIVE = 1
};

//-------------------------------------------------------------------------------------------------
class PhysicsBehaviorModuleData : public UpdateModuleData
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
	Real	m_gravityMult;	///< OpenCNC (Red Alert 3's GravityMultiplier): this object's gravity, in parts of the world's (1)

	// OpenCNC (P2): Red Alert 3's ballistic flight (claude/P2弹道运动规格.md §0.1; only Red Alert 3's importer writes these;
	// the XSD's defaults): the curve's shape, the tumbling, along the way, the bounces, the FX where each curve ends
	RA3Ballistic::Shape m_ra3Shape;            ///< RA3CurveHeights, RA3CurveIndents, RA3BounceHeights, ...
	Bool	m_ra3TumbleRandomly;                ///< RA3TumbleRandomly
	Real	m_ra3MaxRotationVelocity[3];        ///< RA3MaxRotationVelocity: degrees a second about x, y, z (360)
	Bool	m_ra3OrientToFlightPath;            ///< RA3OrientToFlightPath
	Bool	m_ra3AllowBouncing;                 ///< RA3AllowBouncing (not Generals' AllowBouncing)
	Int		m_ra3BounceCount;                   ///< RA3BounceCount (2)
	const FXList* m_ra3GroundHitFX;            ///< RA3GroundHitFX

	const WeaponTemplate* m_vehicleCrashesIntoBuildingWeaponTemplate;
	const WeaponTemplate* m_vehicleCrashesIntoNonBuildingWeaponTemplate;

	PhysicsBehaviorModuleData();
	static void buildFieldParse(MultiIniFieldParse& p);
};

//-------------------------------------------------------------------------------------------------
/**
 * Simple rigid body physics update module
 */
class PhysicsBehavior : public UpdateModule,
												public CollideModuleInterface
{

	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( PhysicsBehavior, "PhysicsBehavior" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( PhysicsBehavior, PhysicsBehaviorModuleData )

public:
	PhysicsBehavior( Thing *thing, const ModuleData* moduleData );
	// virtual destructor prototype defined by MemoryPoolObject

	static Int getInterfaceMask() { return UpdateModule::getInterfaceMask() | (MODULEINTERFACE_COLLIDE); }

	virtual void onObjectCreated() override;

	// BehaviorModule
	virtual CollideModuleInterface* getCollide() override { return this; }

	// CollideModuleInterface
	virtual void onCollide( Object *other, const Coord3D *loc, const Coord3D *normal ) override;
	virtual Bool wouldLikeToCollideWith(const Object* other) const override { return false; }
	virtual Bool isCarBombCrateCollide() const override { return false; }
	virtual Bool isHijackedVehicleCrateCollide() const override { return false; }
	virtual Bool isRailroad() const override { return false;}
	virtual Bool isSalvageCrateCollide() const override { return false; }
	virtual Bool isSabotageBuildingCrateCollide() const override { return FALSE; }

	// UpdateModuleInterface
	virtual UpdateSleepTime update() override;
	// Disabled conditions to process -- all
	virtual DisabledMaskType getDisabledTypesToProcess() const override { return DISABLEDMASK_ALL; }

	void applyForce( const Coord3D *force );		///< apply a force at the object's CG
	void applyShock( const Coord3D *force );					///< apply a shockwave force against the object's CG
	void applyRandomRotation();											  ///< apply a random rotation at the object's CG
	void addVelocityTo(const Coord3D* vel) ;

	/**
		identical to applyForce, except that no forward friction will be applied to the physics
		this frame. (lateral and z-friction will still be applied.)
	*/
	void applyMotiveForce( const Coord3D *force );

	/** This is a force clear for when objects are going out of bounds, so the locomotor
		can push them back into legal space. */
	void clearAcceleration() { m_accel.zero(); }

	/**
		add the velocity of 'this' to 'that'... useful when a unit disgorges another unit
		and you want to maintain relative velocities
	*/
	void transferVelocityTo(PhysicsBehavior* that) const;

	/// @todo Rotations should be handled by this system as well (MSB)

	void setAngles( Real yaw, Real pitch, Real roll );
	Real getMass() const;
	Real getGravity() const;	///< OpenCNC: the world's gravity times its GravityMult (Red Alert 3's aircraft: 30)
	void setMass( Real mass ) { m_mass = mass; }
	Real getCenterOfMassOffset() const { return getPhysicsBehaviorModuleData()->m_centerOfMassOffset; }

	const Coord3D *getAcceleration() const { return &m_prevAccel; }		///< get last frame's acceleration
	const Coord3D *getVelocity() const { return &m_vel; }			///< get current velocity
	Real getVelocityMagnitude() const;																		///< return velocity magnitude (speed)
	Real getForwardSpeed2D() const;															///< compute speed along object's 2d direction vector
	Real getForwardSpeed3D() const;															///< compute speed along object's 3d direction vector

#if USE_RETAIL_PHYSICS_FORWARD_SPEED_DISCREPANCY_IN_CINEMATICS()
	static Bool useLegacyForwardSpeedInCinematics();
#endif

	static Bool isRA3Mode();
	static Bool useLegacyForwardSpeed()
	{
#if USE_RETAIL_PHYSICS_FORWARD_SPEED_DISCREPANCY()
		// OpenCNC (Red Alert 3, R5.13): not in Red Alert 3 mode. The retail measure understates the forward speed on
		// the diagonals, so units went up to sqrt(2) times their speed there; Red Alert 3's units keep it on every heading
		return !isRA3Mode();
#elif USE_RETAIL_PHYSICS_FORWARD_SPEED_DISCREPANCY_IN_CINEMATICS()
		return useLegacyForwardSpeedInCinematics();
#else
		return false;
#endif
	}

	// OpenCNC (P2): Red Alert 3's ballistic flight (claude/P2弹道运动规格.md; 1.12's PhysicsBehavior). The object goes along a
	// precomputed cubic Bezier, one sample a logic frame, with none of the forces, the integration or the pushing apart
	// meanwhile. Only for Red Alert 3's objects (ra3Ballistic: LogicPhysics::ballisticFlight; GGC_RA3_BALLISTIC_OLD=1 off)
	static Bool ra3Ballistic(const Object *obj);
	/// 757840: to target, the apex (over the higher end, the ground along the way), speed (a sample's arc). Its first two
	/// samples are taken at once (it is at the second when this returns); then one each frame. FALSE: contained, not thrown
	Bool ra3LaunchCurve(const Coord3D &target, Real apex, Real speed, Object *launcher = nullptr, const WeaponTemplate *landWeapon = nullptr);
	/// 771420: thrown with velocity v (a logic frame): where it lands (on the ground under T steps of v), the apex and the
	/// speed from v and its height. randomYaw: straight from where it is to there, turning to a random heading on the
	/// way (the matrices interpolated). Returns where it will land
	Coord3D ra3LaunchWithVelocity(const Coord3D &v, Object *launcher, const WeaponTemplate *landWeapon, Bool randomYaw);
	void ra3AbortFlight();					///< 7BA340 (a3 0, a4 1): out of its flight where it is (its matrix kept)
	Bool ra3InFlight() const;
	UnsignedInt ra3FlightFramesLeft() const;	///< the frames till it lands (0: not flying)
	void ra3SetTumble(Bool on);			///< +242: it tumbles as TumbleRandomly makes it (the Magnetic Satellite's)
	void ra3SetKillOnLand();				///< +227: it dies where it lands
	void ra3SetOrientToFlight(Bool on);	///< along its way as OrientToFlightPath (a FlingObject's projectile)
	void ra3SetReleaseHeldOnLand();		///< (OpenCNC) DISABLED_HELD and LIFTED_INTO_AIR cleared when it lands

	ObjectID getCurrentOverlap() const;					///< return object(s) being overlapped
	ObjectID getPreviousOverlap() const;					///< return object(s) that were overlapped last frame
	ObjectID getLastCollidee() const;					///< return object that was last collided with... can be quite old
	Bool isCurrentlyOverlapped(Object *obj) const;
	Bool wasPreviouslyOverlapped(Object *obj) const;
	void addOverlap(Object *obj);

	Bool isMotive() const;

	PhysicsTurningType getTurning() const { return m_turning; }		///< 0 = not turning, -1 = turn negative, 1 = turn positive.
	/// OpenCNC (rules 4, M2): RA3Mover's step made a pose this frame: the physics runs this frame to put it on (the AI runs
	/// first; asleep, a force would wake it only for the next frame and the pose would be lost)
	void ra3WakeForMoverPose() { setWakeFrame(getObject(), (UpdateSleepTime)0); }
	/// OpenCNC (rules 4, the vehicle-style crush, LogicPhysics::vehicleStyleCrush): this vehicle is crushed by another:
	/// IMMOBILE now, killed (crushed, by it) after LogicPhysics::vehicleCrushKillDelay; FALSE when it already is
	Bool ra3StartVehicleCrush(Object *crusher);
	void setTurning(PhysicsTurningType turning) { m_turning = turning; }

	/** This is a force scrub for velocity when ai objects are colliding. */
	void scrubVelocity2D( Real desiredVelocity );

	// note that, unlike scrubVelocity2D(), this is a signed limit
	void scrubVelocityZ( Real desiredVelocity );

	void setPitchRate(Real pitch);
	void setRollRate(Real roll);
	void setYawRate(Real yaw);

	/*
		stickToGround and allowToFall seem contradictory... here's the deal.

		if stickToGround is true, you stick to the ground, otherwise your z isn't messed with.

		HOWEVER, if allowToFall is true, stickToGround is ignored, and z is never messed with.
		Also, allowToFall is reset to "false" when you hit the ground, so you can set it with
		(relatively) little fear.
	*/
	void setAllowToFall(Bool allow) { setFlag(ALLOW_TO_FALL, allow); }
	void setStickToGround(Bool allow) { setFlag(STICK_TO_GROUND, allow); }
	void setAllowBouncing(Bool allow) { setFlag(ALLOW_BOUNCE, allow); }
	void setAllowCollideForce(Bool allow) { setFlag(ALLOW_COLLIDE_FORCE, allow); }
	void setAllowAirborneFriction(Bool allow) { setFlag(APPLY_FRICTION2D_WHEN_AIRBORNE, allow); }
	void setImmuneToFallingDamage(Bool allow) { setFlag(IMMUNE_TO_FALLING_DAMAGE, allow); }
	void setStunned(Bool allow) { setFlag(IS_STUNNED, allow); }

	Bool getAllowToFall() const { return getFlag(ALLOW_TO_FALL); }

	void setIsInFreeFall(Bool allow) { setFlag(IS_IN_FREEFALL, allow); }
	Bool getIsInFreeFall() const { return getFlag(IS_IN_FREEFALL); }

	Bool getIsStunned() const { return getFlag(IS_STUNNED); }

	void setExtraBounciness(Real b) { m_extraBounciness = b; }
	void setExtraFriction(Real b) { m_extraFriction = b; }

	void setBounceSound(const AudioEventRTS* bounceSound);
	const AudioEventRTS* getBounceSound() { return m_bounceSound ? m_bounceSound.Peek() : TheAudio->getValidSilentAudioEvent(); }

	/**
		Reset all values (vel, accel, etc) to starting values.
		You should ALMOST NEVER use this; it's intended for cases where you need
		to nuke everything, like when an existing object goes off the map and you
		want to bring it back on with all-new values, and want to start with a clean
		slate. Rule of thumb: if the object was in existence on the map in the previous
		frame, don't call this... apply forces instead!
	*/
	void resetDynamicPhysics();

	void setIgnoreCollisionsWith(const Object* obj);
	Bool isIgnoringCollisionsWith(ObjectID id) const;

	Bool getAllowCollideForce() const { return getFlag(ALLOW_COLLIDE_FORCE); }
	Bool getKillWhenRestingOnGround() const { return getPhysicsBehaviorModuleData()->m_killWhenRestingOnGround; }

protected:

	/*
		Physics runs in its own phase, after AI, but before all others.
		It's actually quite important that AI (the thing that drives Locomotors) and Physics
		run in the same order, relative to each other, for a given object; otherwise,
		interesting oscillations can occur in some situations, with friction being applied
		either before or after the locomotive force, making for huge stuttery messes. (srj)
	*/
	virtual SleepyUpdatePhase getUpdatePhase() const override { return PHASE_PHYSICS; }
	/// OpenCNC (rules 4, IDA round 25 C (a)): Red Alert 3's update phase (UpdateModule::getRA3UpdatePhase): 2 as the
	/// original's; a projectile's 1 (PhysicsUpdate.cpp)
	virtual Int getRA3UpdatePhase() const override;

	Real getAerodynamicFriction() const;
	Real getForwardFriction() const;
	Real getLateralFriction() const;
	Real getZFriction() const;

	void applyGravitationalForces();
	void applyFrictionalForces();
	Real integrateMotion(Matrix3D& mtx);	///< OpenCNC (P1): one frame of the integrator; mtx's height before the move
	Bool handleBounce(Real oldZ, Real newZ, Real groundZ, Coord3D* bounceForce);
	void applyYPRDamping(Real factor);
	UpdateSleepTime calcSleepTime() const;

	void doBounceSound(const Coord3D& prevPos);

	Bool checkForOverlapCollision(Object *other);
	void pushApart(Object *other, Bool otherImmobile);	///< OpenCNC (P1): onCollide's push apart (P3 changes it for SAGE)

	void testStunnedUnitForDestruction();

	// OpenCNC (P2): Red Alert 3's ballistic flight (PhysicsUpdate.cpp)
	struct RA3Flight;
	RA3Flight &ra3Flight();
	UpdateSleepTime ra3FlightUpdate();
	void ra3BuildCurve(Bool recount, Real apex);	///< 6F4210
	void ra3InitTumble();							///< 6F4050
	void ra3Step();									///< 7D64E0's step
	void ra3CurveEnd();								///< 7CE130
	void ra3Bounce();								///< 7CDF30
	void ra3Finish(Bool keepMatrix);				///< 7BA340
	void ra3XferFlight(Xfer *xfer);
	void ra3MoverPose(Matrix3D &mtx, const Coord3D &prevPos);	///< OpenCNC (rules 4, M2): RA3Mover's pose

private:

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

	/*
		Note: these are private because you should never manipulate these directly,
		even if you are a subclass... if you want to change the acceleration, you
		MUST call applyForce().
	*/
	Real												m_yawRate;								///< rate of rotation around up vector
	Real												m_rollRate;								///< rate of rotation around forward vector
	Real												m_pitchRate;							///< rate or rotation around side vector
	RefCountPtr<DynamicAudioEventRTS> m_bounceSound;			///< The sound for when this thing bounces, or nullptr
	Coord3D											m_accel;									///< current acceleration
	Coord3D											m_prevAccel;							///< last frame's acceleration
	Coord3D											m_vel;										///< current velocity
	PhysicsTurningType					m_turning;								///< 0 = not turning, -1 = turn negative, 1 = turn positive.
	ObjectID										m_ignoreCollisionsWith;
	Int													m_flags;
	Real												m_mass;
	ObjectID										m_currentOverlap;					///< object(s) being overlapped, if any
	ObjectID										m_previousOverlap;				///< last frame's object(s) being overlapped
	ObjectID										m_lastCollidee;						///< ID of the last object I collided with, can be quite old.
	UnsignedInt									m_motiveForceExpires;			///< frames at which "recent" applyMotiveForce is no longer considered
	Coord3D											m_ra3MotiveAccel;					///< OpenCNC (Red Alert 3): the motive acceleration not integrated yet
	UnsignedInt									m_ra3MotiveFrame;					///< OpenCNC (Red Alert 3): the frame it was given on
	Real												m_extraBounciness;				///< modifier to ground stiffness
	Real												m_extraFriction;					///< modifier to friction(s)
	ProjectileUpdateInterface*	m_pui;
	mutable Real								m_velMag;									///< magnitude of cur vel (recalced when m_vel changes)

	Bool												m_originalAllowBounce;		///< original state of allow bounce
	RA3Flight*									m_ra3Flight;							///< OpenCNC (P2): Red Alert 3's ballistic flight (none till one is asked)
	UnsignedInt									m_ra3CrushKillFrame;			///< OpenCNC (rules 4): the vehicle-style crush's kill (0: none)
	ObjectID										m_ra3CrushKiller;					///< OpenCNC (rules 4): who crushes it

	void setFlag(PhysicsFlagsType f, Bool set) { if (set) m_flags |= f; else m_flags &= ~f; }
	Bool getFlag(PhysicsFlagsType f) const { return (m_flags & f) != 0; }


};

//-------------------------------------------------------------------------------------------------
inline ObjectID PhysicsBehavior::getCurrentOverlap() const
{
	return m_currentOverlap;
}

//-------------------------------------------------------------------------------------------------
inline ObjectID PhysicsBehavior::getPreviousOverlap() const
{
	return m_previousOverlap;
}

//-------------------------------------------------------------------------------------------------
inline ObjectID PhysicsBehavior::getLastCollidee() const
{
	return m_lastCollidee;
}
