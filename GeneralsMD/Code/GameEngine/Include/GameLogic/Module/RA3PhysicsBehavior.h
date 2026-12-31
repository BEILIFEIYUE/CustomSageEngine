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

// FILE: RA3PhysicsBehavior.h
// Standalone Red Alert 3 / Uprising PhysicsBehavior module (PhysicsBehavior.xsd).

#pragma once

#include "GameLogic/Module/RA3PhysicsOldSteps.h"
#include "GameLogic/RA3Ballistic.h"

class SageFXList;
class Object;
class WeaponTemplate;

//-------------------------------------------------------------------------------------------------
class RA3PhysicsBehaviorModuleData : public UpdateModuleData
{
public:
	Bool m_killWhenRestingOnGround;         ///< KillWhenRestingOnGround
	Real m_gravityMultiplier;               ///< GravityMultiplier (1.0; aircraft 30.0)
	RA3Ballistic::Shape m_shape;            ///< FirstHeight/SecondHeight, FirstPercentIndent/SecondPercentIndent, Bounce*, CurveFlattenMinDist, IgnoreTerrainHeight
	Bool m_tumbleRandomly;                  ///< TumbleRandomly
	Real m_maxRotationVelocity[3];          ///< MaxXRotationVelocity, MaxYRotationVelocity, MaxZRotationVelocity (degrees/sec, default 360)
	Bool m_orientToFlightPath;              ///< OrientToFlightPath
	Bool m_ra3AllowBouncing;                ///< AllowBouncing (RA3 ballistic curve bounce)
	Int m_bounceCount;                      ///< BounceCount (default 2)
	Real m_bounceDistance;                  ///< BounceDistance (default 5.0)
	const SageFXList *m_groundHitFX;            ///< GroundHitFX
	const SageFXList *m_groundBounceFX;         ///< GroundBounceFX
	UnsignedInt m_shockStunnedTimeLow;      ///< ShockStunnedTimeLow
	UnsignedInt m_shockStunnedTimeHigh;     ///< ShockStunnedTimeHigh
	UnsignedInt m_shockStandingTime;        ///< ShockStandingTime

	RA3PhysicsOldStepsData m_old;           ///< the old update's (CSE_RA3_PHYS_UPDATE_OLD=1); not Red Alert 3's

	RA3PhysicsBehaviorModuleData();
	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3PhysicsBehavior : public RA3PhysicsOldSteps
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3PhysicsBehavior, "RA3PhysicsBehavior" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3PhysicsBehavior, RA3PhysicsBehaviorModuleData )

public:
	RA3PhysicsBehavior( Thing *thing, const ModuleData *moduleData );
	virtual Bool worksWhileBusy() const override { return FALSE; }		///< (70F090: PARALYZED and FREEFALL alone; the others: ra3Halted)
	// virtual destructor prototype defined by MemoryPoolObject

	static Int getInterfaceMask() { return PhysicsBehavior::getInterfaceMask(); }

	static RA3PhysicsBehavior *of(Object *obj);
	static const RA3PhysicsBehavior *of(const Object *obj);

	/// (7D64E0) the flight's points and the stun's frames, nothing else. CSE_RA3_PHYS_UPDATE_OLD=1: forces, velocity and frictions, as before
	static Bool ra3NewUpdate();

	// PhysicsBehavior / UpdateModule / CollideModuleInterface overrides
	virtual UpdateSleepTime update() override;
	virtual void onCollide( Object *other, const Coord3D *loc, const Coord3D *normal ) override;
	virtual void applyMotiveForce( const Coord3D *force ) override;
	virtual void resetDynamicPhysics() override;
	/// (771A20, all the original's saves: a flight and a stun) no force, velocity, turning rate, mass or friction is kept: what sets them does
	/// nothing, but where the old steps are asked for (ra3KeepsForces)
	static Bool ra3KeepsForces();
	/// one of 1.12's ways its switch leaves on: not Command & Conquer 3's games
	static Bool ra3Own(const char *old);
	/// (757950, 778D00, E1) stunned again, one that lies or gets up goes on counting from where it was, and looks so. CSE_RA3_STUN_KEEPS_FRAMES_OLD=1:
	/// it begins anew
	static Bool ra3StunKeepsFrames();
	virtual void applyForce( const Coord3D *force ) override { if (ra3KeepsForces()) RA3PhysicsOldSteps::applyForce( force ); }
	virtual void applyShock( const Coord3D *force ) override { if (ra3KeepsForces()) RA3PhysicsOldSteps::applyShock( force ); }
	virtual void applyRandomRotation() override { if (ra3KeepsForces()) RA3PhysicsOldSteps::applyRandomRotation(); }
	virtual void addVelocityTo( const Coord3D *vel ) override { if (ra3KeepsForces()) RA3PhysicsOldSteps::addVelocityTo( vel ); }
	virtual void transferVelocityTo( PhysicsBehavior *that ) const override { if (ra3KeepsForces()) RA3PhysicsOldSteps::transferVelocityTo( that ); }
	virtual void clearAcceleration() override { if (ra3KeepsForces()) RA3PhysicsOldSteps::clearAcceleration(); }
	virtual void scrubVelocity2D( Real desiredVelocity ) override { if (ra3KeepsForces()) RA3PhysicsOldSteps::scrubVelocity2D( desiredVelocity ); }
	virtual void scrubVelocityZ( Real desiredVelocity ) override { if (ra3KeepsForces()) RA3PhysicsOldSteps::scrubVelocityZ( desiredVelocity ); }
	virtual void setPitchRate( Real pitch ) override { if (ra3KeepsForces()) RA3PhysicsOldSteps::setPitchRate( pitch ); }
	virtual void setRollRate( Real roll ) override { if (ra3KeepsForces()) RA3PhysicsOldSteps::setRollRate( roll ); }
	virtual void setYawRate( Real yaw ) override { if (ra3KeepsForces()) RA3PhysicsOldSteps::setYawRate( yaw ); }
	virtual void setMass( Real mass ) override { if (ra3KeepsForces()) RA3PhysicsOldSteps::setMass( mass ); }
	virtual Real getMass() const override { return ra3KeepsForces() ? RA3PhysicsOldSteps::getMass() : 1.0f; }
	virtual void setExtraBounciness( Real b ) override { if (ra3KeepsForces()) RA3PhysicsOldSteps::setExtraBounciness( b ); }
	virtual void setExtraFriction( Real b ) override { if (ra3KeepsForces()) RA3PhysicsOldSteps::setExtraFriction( b ); }
	virtual Real getGravity() const override;
	virtual Bool getKillWhenRestingOnGround() const override { return getRA3PhysicsBehaviorModuleData()->m_killWhenRestingOnGround; }
	/// (6FD340) how far it moved in the last frame
	virtual const Coord3D *getVelocity() const override;
	virtual Real getVelocityMagnitude() const override;
	/// its mover's speed (AI+540 -> +56), below 0 backwards; one no mover moves: its velocity along its front
	virtual Real getForwardSpeed2D() const override;
	virtual Real getForwardSpeed3D() const override;
	virtual Bool isMotive() const override;
	virtual void setStunned(Bool on) override;
	virtual ObjectID getCurrentOverlap() const override;
	virtual ObjectID getPreviousOverlap() const override;

	// Red Alert 3 ballistic flight (P2, 1.12 PhysicsBehavior) & FlingObject / FALL_TO_GROUND descent
	static Bool ra3Ballistic(const Object *obj);
	/// where this object's physics may stand at (x, y) this frame: its layer's height (with a carrier deck's offset) and, in
	/// the SAGE games, the sea, a floating building's water or its airfield pad. oldZ: its height before this frame's move
	/// (a submarine coming up keeps its floor where it is, below the sea's, rising at its locomotor's pace)
	/// (rules 4, E210 12-08, SEA_Z744: Locomotor::ra3SeaStepOn) and a sea-level locomotor stepping as the original's 744630 keeps its floor
	/// where it is above the sea's level too: the step changes z directly, without a velocity (no fall to the sea's level below)
	static Real floorHeight(Object *obj, Real x, Real y, Real oldZ);
	Bool ra3LaunchCurve(const Coord3D &target, Real apex, Real speed, Object *launcher = nullptr, const WeaponTemplate *landWeapon = nullptr);
	Coord3D ra3LaunchWithVelocity(const Coord3D &v, Object *launcher, const WeaponTemplate *landWeapon, Bool randomYaw);
	/// (777400) a throw by a velocity, distance a frame, of an object whose physics carries it: 771420. FALSE: it has no such
	/// physics, or a projectile module moves it
	static Bool ra3Throw(Object *obj, const Coord3D &v);
	/// (7CDEB0: +228, by 7D3E80 before it is thrown out) FREEFALL and an AIRBORNE_TARGET from now on; at the end of its curve it is told to come
	/// down by parachute. FALSE: its AI has no such state, whoever threw it takes it down
	Bool ra3SetUnderChute();
	void ra3NotUnderChute();	///< (7D2150: its +228 off)
	/// the current locomotor's speed, distance a frame, 0 or more (AI +540 -> +56, as 7BF320 and 7B6A00 read it)
	static Real ra3CarrierSpeed(const Object *obj);
	/// (6DDA50) its locomotor's speed is above that
	static Bool ra3Moves(const Object *obj, Real above);
	/// (7E30A0) where the object's front points, a unit vector
	static Coord3D ra3Facing(const Object *obj);
	/// (757840 with 6F4640) down to a place, turning to a heading drawn
	void ra3DropOnto(const Coord3D &to, Real speed);
	void ra3LaunchFlung(const Coord3D &to, Real speed, UnsignedInt delayFrames = 0, Bool straightOnly = FALSE);
	Bool ra3FlungTo(Coord3D &out) const;
	Bool ra3CanLocomotorDescend() const;
	void ra3StartLocomotorDescent(const Coord3D &goal);
	void ra3AbortFlight();
	Bool ra3InFlight() const;
	/// in a flight of any kind, or stunned (7A9870, 7D7BA0): no locomotor moves it
	Bool ra3MovesItself() const;
	UnsignedInt ra3FlightFramesLeft() const;
	void ra3SetTumble(Bool on);
	void ra3SetKillOnLand();
	void ra3SpareOnLand();	///< (7D6370: +227 off) it no longer dies where it lands
	void ra3SetOrientToFlight(Bool on);
	void ra3SetReleaseHeldOnLand();

	// Red Alert 3 mover pose wakeup & vehicle-style crush timer
	/// the locomotor put the object at its height this frame (78D510): nothing pulls it down in this frame's update
	void ra3HoldHeight();
	void ra3WakeForMoverPose() { if (!ra3NewUpdate()) setWakeFrame(getObject(), (UpdateSleepTime)0); }
	/// a dead one its locomotor no longer holds up (ra3FallsAsBefore)
	void ra3WakeToFall();
	/// (C33E58: 6D8CF0, empty) a contact is the other modules' (CSE_RA3_COLLIDE_OLD=1, and Command & Conquer 3's games: not)
	static Bool ra3AsksModules();
	/// (7A34E0) that one's SquishCollide told of this one
	void ra3CrushOver(Object *victim);
	Bool ra3StartVehicleCrush(Object *crusher);

protected:
	virtual Int getUpdatePhaseSlot() const override;
	virtual UpdateSleepTime calcSleepTime() const override;

	Bool checkForRA3OverlapCollision(Object *other);
	void ra3OldCollide(Object *other, const Coord3D *loc, const Coord3D *normal);
	void ra3SlowForCrush(Object *victim);
	Bool ra3NewCrew(Object *pilot);

	struct RA3Flight;
	RA3Flight &ra3Flight();
	UpdateSleepTime ra3OldUpdate();
	void ra3CrushTimer();
	void ra3StunStep();
	void ra3EndFlailing();
	Bool ra3Halted() const;
	void ra3RaiseToFloor();
	Bool ra3FallsAsBefore() const;
	void ra3StepOfCurve();
	void ra3LaunchStep();
	Coord3D ra3MovedNow() const;
	void ra3AddOverlap(Object *obj);
	Bool ra3WasOverlapped(Object *obj) const;
	UpdateSleepTime ra3FlightUpdate();
	UpdateSleepTime ra3SpecialFlightUpdate();
	void ra3StartCurveInternal(const Coord3D &target, Real apex, Real speed, Object *launcher, const WeaponTemplate *landWeapon);
	void ra3BuildCurve(Bool recount, Real apex);
	void ra3InitTumble();
	void ra3Step();
	void ra3CurveEnd();
	void ra3Bounce();
	void ra3Finish(Bool keepMatrix);
	void ra3XferFlight(Xfer *xfer);
	void ra3MoverPose(Matrix3D &mtx, const Coord3D &prevPos);

private:
	Coord3D m_motiveAccel;
	UnsignedInt m_motiveFrame;
	RA3Flight *m_flight;
	UnsignedInt m_crushKillFrame;
	ObjectID m_crushKiller;
	Bool m_ra3HeightHeld = FALSE;	///< ra3HoldHeight's, until the update
	Int m_ra3StunFrames = 0;		///< (+220) what is left of the lying, then of the getting up
	UnsignedInt m_ra3OverlapFrame = 0;	///< the frame of m_currentOverlap
	mutable Coord3D m_ra3PoseVel = { 0.0f, 0.0f, 0.0f };	///< getVelocity's
};
