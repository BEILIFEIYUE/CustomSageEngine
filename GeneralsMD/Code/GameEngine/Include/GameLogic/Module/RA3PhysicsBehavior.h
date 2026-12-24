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

#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/RA3Ballistic.h"

class SageFXList;
class Object;
class WeaponTemplate;

//-------------------------------------------------------------------------------------------------
class RA3PhysicsBehaviorModuleData : public PhysicsBehaviorModuleData
{
public:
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

	RA3PhysicsBehaviorModuleData();
	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3PhysicsBehavior : public PhysicsBehavior
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3PhysicsBehavior, "RA3PhysicsBehavior" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3PhysicsBehavior, RA3PhysicsBehaviorModuleData )

public:
	RA3PhysicsBehavior( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype defined by MemoryPoolObject

	static Int getInterfaceMask() { return PhysicsBehavior::getInterfaceMask(); }

	static RA3PhysicsBehavior *of(Object *obj);
	static const RA3PhysicsBehavior *of(const Object *obj);

	// PhysicsBehavior / UpdateModule / CollideModuleInterface overrides
	virtual UpdateSleepTime update() override;
	virtual void onCollide( Object *other, const Coord3D *loc, const Coord3D *normal ) override;
	virtual void applyMotiveForce( const Coord3D *force ) override;
	virtual void resetDynamicPhysics() override;
	virtual Real getGravity() const override;
	/// the velocity's projection on the facing (Generals' measure understates it on the diagonals: R5.13)
	virtual Bool hasLegacyForwardSpeed() const override { return FALSE; }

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
	/// whether what is thrown goes along the original's flight (771420) instead of Zero Hour's forces. GGC_RA3_THROW_PHYS_OLD=1:
	/// as before (for comparing only: it goes with those forces)
	static Bool ra3ThrowOn();
	/// (777400) a throw by a velocity, distance a frame, of an object whose physics carries it: 771420. FALSE: it has no such
	/// physics, or a projectile module moves it
	static Bool ra3Throw(Object *obj, const Coord3D &v);
	/// the current locomotor's speed, distance a frame, 0 or more (AI +540 -> +56, as 7BF320 and 7B6A00 read it)
	static Real ra3CarrierSpeed(const Object *obj);
	/// (7E30A0) where the object's front points, a unit vector
	static Coord3D ra3Facing(const Object *obj);
	void ra3LaunchFlung(const Coord3D &to, Real speed, UnsignedInt delayFrames = 0, Bool straightOnly = FALSE);
	Bool ra3FlungTo(Coord3D &out) const;
	Bool ra3CanLocomotorDescend() const;
	void ra3StartLocomotorDescent(const Coord3D &goal);
	void ra3AbortFlight();
	Bool ra3InFlight() const;
	UnsignedInt ra3FlightFramesLeft() const;
	void ra3SetTumble(Bool on);
	void ra3SetKillOnLand();
	void ra3SetOrientToFlight(Bool on);
	void ra3SetReleaseHeldOnLand();

	// Red Alert 3 mover pose wakeup & vehicle-style crush timer
	/// the locomotor put the object at its height this frame (78D510): nothing pulls it down in this frame's update
	void ra3HoldHeight();
	void ra3WakeForMoverPose() { setWakeFrame(getObject(), (UpdateSleepTime)0); }
	Bool ra3StartVehicleCrush(Object *crusher);

protected:
	virtual Int getUpdatePhaseSlot() const override;
	virtual UpdateSleepTime calcSleepTime() const override;

	Bool checkForRA3OverlapCollision(Object *other);

	struct RA3Flight;
	RA3Flight &ra3Flight();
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
};
