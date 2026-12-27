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
// What both engines' physics answer to: Zero Hour's rigid body is ZHPhysicsBehavior, Red Alert 3's flight RA3PhysicsBehavior
// Author: Michael S. Booth, November 2001

#pragma once

#include "Common/AudioEventRTS.h"
#include "Common/GameAudio.h"
#include "GameLogic/Module/BehaviorModule.h"
#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/Module/CollideModule.h"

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
/**
 * An object's physics as the shared code sees it. What a kind of physics does not have, it answers with nothing:
 * a force, a rate or a friction given to it goes nowhere.
 */
class PhysicsBehavior : public UpdateModule,
												public CollideModuleInterface
{

	MEMORY_POOL_GLUE_ABC( PhysicsBehavior )

public:
	PhysicsBehavior( Thing *thing, const ModuleData* moduleData );
	// virtual destructor prototype defined by MemoryPoolObject

	static Int getInterfaceMask() { return UpdateModule::getInterfaceMask() | (MODULEINTERFACE_COLLIDE); }

	virtual void onObjectCreated() override;

	// BehaviorModule
	virtual CollideModuleInterface* getCollide() override { return this; }

	// CollideModuleInterface (onCollide: each kind's)
	virtual Bool wouldLikeToCollideWith(const Object* other) const override { return false; }
	virtual Bool isCarBombCrateCollide() const override { return false; }
	virtual Bool isHijackedVehicleCrateCollide() const override { return false; }
	virtual Bool isRailroad() const override { return false;}
	virtual Bool isSalvageCrateCollide() const override { return false; }
	virtual Bool isSabotageBuildingCrateCollide() const override { return FALSE; }

	void setIgnoreCollisionsWith(const Object* obj);
	Bool isIgnoringCollisionsWith(ObjectID id) const;

	// what it is doing
	virtual const Coord3D *getAcceleration() const { return &s_none; }		///< get last frame's acceleration
	virtual const Coord3D *getVelocity() const { return &s_none; }			///< get current velocity, distance a frame
	virtual Real getMass() const { return 0.0f; }
	virtual Real getCenterOfMassOffset() const { return 0.0f; }
	virtual Real getVelocityMagnitude() const { return 0.0f; }
	virtual Real getForwardSpeed2D() const { return 0.0f; }
	virtual Real getForwardSpeed3D() const { return 0.0f; }
	virtual ObjectID getCurrentOverlap() const { return INVALID_ID; }
	virtual ObjectID getPreviousOverlap() const { return INVALID_ID; }
	virtual ObjectID getLastCollidee() const { return INVALID_ID; }
	virtual Bool isMotive() const { return FALSE; }
	virtual PhysicsTurningType getTurning() const { return TURN_NONE; }
	virtual Bool getAllowToFall() const { return FALSE; }
	virtual Bool getIsInFreeFall() const { return FALSE; }
	virtual Bool getIsStunned() const { return FALSE; }
	virtual Bool getAllowCollideForce() const { return FALSE; }
	virtual Bool getKillWhenRestingOnGround() const { return FALSE; }
	virtual const AudioEventRTS* getBounceSound() { return TheAudio->getValidSilentAudioEvent(); }

	// what is asked of it
	virtual void applyForce(const Coord3D * /*force*/) { }
	virtual void applyShock(const Coord3D * /*force*/) { }
	virtual void applyRandomRotation() { }
	virtual void addVelocityTo(const Coord3D* /*vel*/) { }
	virtual void applyMotiveForce(const Coord3D * /*force*/) { }
	virtual void clearAcceleration() { }
	virtual void setAngles(Real /*yaw*/, Real /*pitch*/, Real /*roll*/) { }
	virtual void setMass(Real /*mass*/) { }
	virtual void setTurning(PhysicsTurningType /*turning*/) { }
	virtual void scrubVelocity2D(Real /*desiredVelocity*/) { }
	virtual void scrubVelocityZ(Real /*desiredVelocity*/) { }
	virtual void setPitchRate(Real /*pitch*/) { }
	virtual void setRollRate(Real /*roll*/) { }
	virtual void setYawRate(Real /*yaw*/) { }
	virtual void setAllowToFall(Bool /*allow*/) { }
	virtual void setStickToGround(Bool /*allow*/) { }
	virtual void setAllowBouncing(Bool /*allow*/) { }
	virtual void setAllowCollideForce(Bool /*allow*/) { }
	virtual void setAllowAirborneFriction(Bool /*allow*/) { }
	virtual void setImmuneToFallingDamage(Bool /*allow*/) { }
	virtual void setStunned(Bool /*allow*/) { }
	virtual void setIsInFreeFall(Bool /*allow*/) { }
	virtual void setExtraBounciness(Real /*b*/) { }
	virtual void setExtraFriction(Real /*b*/) { }
	virtual void setBounceSound(const AudioEventRTS* /*bounceSound*/) { }
	virtual void resetDynamicPhysics() { }
	virtual void transferVelocityTo(PhysicsBehavior* /*that*/) const { }

protected:

	virtual SleepyUpdatePhase getUpdatePhase() const override { return PHASE_PHYSICS; }

	static const Coord3D s_none;		///< no velocity, no acceleration

	ObjectID										m_ignoreCollisionsWith;
	ProjectileUpdateInterface*	m_pui;
};
