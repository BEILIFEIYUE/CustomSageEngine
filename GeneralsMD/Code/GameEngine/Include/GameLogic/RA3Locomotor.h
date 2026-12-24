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

// ---------------------------------------------------------------------------
// RA3Locomotor.h -- Standalone 1:1 RA3 / Uprising runtime Locomotor instance.
//
// Instantiated from an uncloned RA3LocomotorTemplate plus per-unit
// LocomotorSet.Speed and Physics.GravityMultiplier. Completely decoupled from
// Zero Hour's Locomotor class.
// ---------------------------------------------------------------------------

#pragma once

#include "Common/GameMemory.h"
#include "Common/ModelState.h"
#include "Common/Snapshot.h"
#include "GameLogic/Damage.h"
#include "GameLogic/RA3LocomotorSet.h"
#include "GameLogic/RA3LocomotorTemplate.h"

#include <vector>

class Object;
class Path;
class PhysicsBehavior;
class RA3Mover;
enum BodyDamageType CPP_11(: Int);
enum PhysicsTurningType CPP_11(: Int);

//-------------------------------------------------------------------------------------------------
class RA3Locomotor : public MemoryPoolObject, public Snapshot
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3Locomotor, "RA3Locomotor" )
	friend class RA3LocomotorTemplateStore;

public:
	void setPhysicsOptions( Object *obj );

	void locoUpdate_moveTowardsPosition( Object *obj, const Coord3D &goalPos,
	                                     Real onPathDistToGoal, Real desiredSpeed, Bool *blocked );
	void locoUpdate_moveTowardsAngle( Object *obj, Real angle );
	Bool locoUpdate_maintainCurrentPosition( Object *obj );

	Real getSetSpeed() const { return m_setSpeed; }
	Real getGravityMult() const { return m_gravityMult; }

	Real getMaxSpeedForCondition( BodyDamageType condition ) const;
	Real getMaxTurnRate( BodyDamageType condition ) const;
	Real getMaxAcceleration( BodyDamageType condition ) const;
	Real getMaxLift( BodyDamageType condition ) const;
	Real getBraking() const;

	Real getPreferredHeight() const { return m_preferredHeight; }
	void restorePreferredHeightFromTemplate() { m_preferredHeight = m_template->m_preferredHeight; }
	Real getPreferredHeightDamping() const { return m_preferredHeightDamping; }
	LocomotorAppearance getAppearance() const { return m_template->m_appearance; }
	LocomotorPriority getMovePriority() const { return m_template->m_movePriority; }
	LocomotorSurfaceTypeMask getLegalSurfaces() const { return m_template->m_surfaces; }
	UnsignedInt getRA3Surfaces() const { return m_template->m_ra3Surfaces; }

	AsciiString getTemplateName() const { return m_template->m_name; }
	const RA3LocomotorTemplate *getLocomotorTemplate() const { return m_template; }

	const Coord3D *ra3MaintainPos() const { return getFlag( MAINTAIN_POS_IS_VALID ) ? &m_maintainPos : nullptr; }
	void ra3SetMaintainPos( const Coord3D &pos ) { m_maintainPos = pos; setFlag( MAINTAIN_POS_IS_VALID, TRUE ); }
	void ra3HoldJoin( Object *obj );
	void ra3HoldLeave();
	Real ra3HoldRadius( Real own ) const;
	Real getCirclingRadius() const { return m_template->m_circlingRadius; }

	Real getRA3AttackPathTrailDistance() const { return m_template->m_ra3AttackPathTrailDistance; }
	Real getRA3AttackPathTrailMinScale() const { return m_template->m_ra3AttackPathTrailMinScale; }
	Real getRA3AttackPathTrailMaxScale() const { return m_template->m_ra3AttackPathTrailMaxScale; }
	Real getRA3TakeOffAndLandingSpeed() const { return m_template->m_ra3TakeOffAndLandingSpeed; }
	Real getRA3TakeOffAndLandingSlowDownDelta() const { return m_template->m_ra3TakeOffAndLandingSlowDownDelta; }
	Real getRA3TakeOffAndLandingSlowDownTime() const { return m_template->m_ra3TakeOffAndLandingSlowDownTime; }
	Real getRA3TakeOffAndLandingEasing() const { return ra3Easing( m_template->m_ra3TakeOffAndLandingEasing ); }
	Real getRA3TakeOffEasing() const { return ra3Easing( m_template->m_takeOffAndLandingEasing ); }
	Real ra3Easing( Real pct ) const;

	Real getMinSpeed() const;
	Real getMinTurnSpeed() const;
	Real getAccelPitchLimit() const { return m_template->m_accelPitchLimit; }
	Real getDecelPitchLimit() const { return m_template->m_decelPitchLimit; }
	Real getBounceKick() const { return m_template->m_bounceKick; }
	Real getPitchStiffness() const { return m_template->m_pitchStiffness; }
	Real getRollStiffness() const { return m_template->m_rollStiffness; }
	Real getPitchDamping() const { return m_template->m_pitchDamping; }
	Real getRollDamping() const { return m_template->m_rollDamping; }
	Real getPitchByZVelCoef() const { return m_template->m_pitchByZVelCoef; }
	Real getThrustRoll() const { return m_template->m_thrustRoll; }
	Real getWobbleRate() const { return m_template->m_wobbleRate; }
	Real getMaxWobble() const { return m_template->m_maxWobble; }
	Real getMinWobble() const { return m_template->m_minWobble; }

	Real getForwardVelCoef() const { return m_template->m_forwardVelCoef; }
	Real getLateralVelCoef() const { return m_template->m_lateralVelCoef; }
	Real getForwardAccelCoef() const { return m_template->m_forwardAccelCoef; }
	Real getLateralAccelCoef() const { return m_template->m_lateralAccelCoef; }
	Real getUniformAxialDamping() const { return m_template->m_uniformAxialDamping; }
	Real getTurnPivotOffset() const { return m_template->m_turnPivotOffset; }
	Bool getApply2DFrictionWhenAirborne() const { return m_template->m_apply2DFrictionWhenAirborne; }
	Bool getIsDownhillOnly() const { return m_template->m_downhillOnly; }
	Bool getAllowMotiveForceWhileAirborne() const { return m_template->m_allowMotiveForceWhileAirborne; }
	Int getAirborneTargetingHeight() const { return m_template->m_airborneTargetingHeight; }
	Bool getLocomotorWorksWhenDead() const { return m_template->m_locomotorWorksWhenDead; }
	Bool getRA3LocomotorWorksWhenDead() const { return m_template->m_ra3LocomotorWorksWhenDead; }
	static Bool ra3LocoDeadOn();
	Bool getStickToGround() const { return m_template->m_stickToGround; }
	UnsignedInt getResubmergeDelay() const { return m_template->m_resubmergeDelay; }

	Bool isRA3OnWater() const;
	static Bool ra3SubmergeOld();
	static Bool ra3ResubmergeHoldOn();
	Bool ra3SeaStepOn() const;
	Bool hasRA3RawVerticalStep() const { return m_template->m_ra3HasRawVerticalStep; }
	Real getRA3RawTakeOffSpeed() const { return m_template->m_ra3RawTakeOffSpeed; }
	Real getRA3RawSlowDownDelta() const { return m_template->m_ra3RawSlowDownDelta; }
	Real getRA3RawSlowDownTime() const { return m_template->m_ra3RawSlowDownTime; }
	Real getRA3RawTakeOffEasing() const { return m_template->m_ra3RawTakeOffEasing; }
	Real getRA3RawPreferredHeight() const { return m_template->m_ra3RawPreferredHeight; }
	Real getRA3RawPreferredHeightDamping() const { return m_template->m_ra3RawPreferredHeightDamping; }
	UnsignedInt ra3ResubmergeUntil() const { return m_ra3ResubmergeUntil; }
	void ra3SetResubmergeUntil( UnsignedInt frame ) { m_ra3ResubmergeUntil = frame; }
	static Bool ra3OverWater744On();
	void ra3OverWater744( Object *obj );
	Bool getSeaLevelZ( Real x, Real y, Real *z ) const;

	Real getCloseEnoughDist() const { return m_closeEnoughDist; }
	Bool isCloseEnoughDist3D() const { return getFlag( IS_CLOSE_ENOUGH_DIST_3D ); }
	Bool hasSuspension() const { return m_template->m_hasSuspension; }
	Bool canMoveBackwards() const { return m_template->m_canMoveBackward; }
	Bool ra3CanReverseMove() const { return m_template->m_ra3CanReverseMove; }
	Real getMaxWheelExtension() const { return m_template->m_maximumWheelExtension; }
	Real getMaxWheelCompression() const { return m_template->m_maximumWheelCompression; }
	Real getWheelTurnAngle() const { return m_template->m_wheelTurnAngle; }

	Real getRudderCorrectionDegree() const { return m_template->m_rudderCorrectionDegree; }
	Real getRudderCorrectionRate() const { return m_template->m_rudderCorrectionRate; }
	Real getElevatorCorrectionDegree() const { return m_template->m_elevatorCorrectionDegree; }
	Real getElevatorCorrectionRate() const { return m_template->m_elevatorCorrectionRate; }

	Real getWanderWidthFactor() const { return m_template->m_wanderWidthFactor; }
	Real getWanderAboutPointRadius() const { return m_template->m_wanderAboutPointRadius; }

	Real calcMinTurnRadius( BodyDamageType condition, Real *timeToTravelThatDist ) const;

	void setMaxLift( Real lift ) { m_maxLift = lift; }
	void setMaxSpeed( Real speed )
	{
		DEBUG_ASSERTCRASH( !(speed <= 0.0f && m_template->m_appearance == LOCO_THRUST), ("THRUST locos may not have zero speeds!") );
		m_maxSpeed = speed;
	}
	void setMaxSpeedToMinSpeed() { setMaxSpeed( m_baseMinSpeed ); }
	void setSpeedMultiplier( Real m ) { m_speedMultiplier = m; }
	Real getSpeedMultiplier() const { return m_speedMultiplier; }
	void setRA3SpeedFrom( ObjectID id ) { m_ra3SpeedFrom = id; }
	void setRA3SpeedCap( Real cap ) { m_ra3SpeedCap = cap; }
	Real getRA3SpeedCap() const { return m_ra3SpeedCap; }
	Real getRA3TopSpeed( BodyDamageType condition ) const;
	void setMaxAcceleration( Real accel ) { m_maxAccel = accel; }
	void setMaxBraking( Real braking ) { m_maxBraking = braking; }
	void setMaxTurnRate( Real turn ) { m_maxTurnRate = turn; }
	void setAllowInvalidPosition( Bool allow ) { setFlag( ALLOW_INVALID_POSITION, allow ); }
	void setCloseEnoughDist( Real dist ) { m_closeEnoughDist = dist; }
	void setCloseEnoughDist3D( Bool setting ) { setFlag( IS_CLOSE_ENOUGH_DIST_3D, setting ); }
	Bool isInvalidPositionAllowed() const { return getFlag( ALLOW_INVALID_POSITION ); }
	void setPreferredHeight( Real height ) { m_preferredHeight = height; }

#ifdef CIRCLE_FOR_LANDING
	inline void setAltitudeChangeThresholdForCircling( Real a ) { m_circleThresh = a; }
#endif

	void setUsePreciseZPos( Bool u ) { setFlag( PRECISE_Z_POS, u ); }
	void setNoSlowDownAsApproachingDest( Bool u ) { setFlag( NO_SLOW_DOWN_AS_APPROACHING_DEST, u ); }
	void setUltraAccurate( Bool u ) { setFlag( ULTRA_ACCURATE, u ); }
	Bool isUltraAccurate() const { return getFlag( ULTRA_ACCURATE ); }
	Bool isRA3Vertical() const;
	Bool isMovingBackwards() const { return getFlag( MOVING_BACKWARDS ); }
	void startMove();

	Real ra3BrakePerStep( const Object *obj ) const;
	static Bool ra3NoPhysicsMoveOn();
	static Bool ra3NoPhysicsMoverOn();
	void ra3StepWithoutPhysics( Object *obj, const Coord3D &goalPos, Real desiredSpeed );
	Real ra3BaseSpeed() const { return getActualMaxSpeed(); }
	static Bool ra3LocoXsdOn( const Object *obj = nullptr );
	Real getRA3SpeedHeightOffset() const { return m_ra3SpeedHeightOffset; }
	void setRA3SpeedHeightOffset( Real off ) { m_ra3SpeedHeightOffset = off; }
	Real getRA3AeleronCorrectionDegree() const { return m_template->m_ra3AeleronCorrectionDegree; }
	Real getRA3AeleronCorrectionRate() const { return m_template->m_ra3AeleronCorrectionRate; }
	Bool getRA3DontNegateDecelPitch() const { return m_template->m_ra3DontNegateDecelPitch; }
	Real getRA3BounceKickTerrainMult( const Coord3D *pos ) const;

	void ra3NewPath( Object *obj, Path *path );
	Real ra3WingsTurnRadius( const Object *obj, Real speed ) const;
	void locoUpdate_ra3Mover( Object *obj, RA3Mover *mover, Real desiredSpeed, Real extraDistance, Bool blocked ,
		const Coord3D *point = nullptr );	///< point: a place given instead of a path (7DCFD0's cases 2 and 4)
	/// every move goes by the original's mover (7DCFD0 -> 7D7BA0). GGC_RA3_MOVE_PHYS_OLD=1: a place given, the hold and the turn by
	/// Zero Hour's motive forces, as before (for comparing only: it goes with them)
	static Bool ra3MoveAllOn();

protected:
	void computeDerivedKinematics();
	Real scaleSpeed( Real speed ) const;
	Real getActualMaxSpeed() const { return scaleSpeed( m_baseMaxSpeed ); }
	Real getActualMaxSpeedDamaged() const { return scaleSpeed( m_baseMaxSpeedDamaged ); }
	Real getActualMinSpeed() const { return scaleSpeed( m_baseMinSpeed ); }
	Real getActualMinTurnSpeed() const { return scaleSpeed( m_baseMinTurnSpeed ); }

	Real getMaxSpeedOverride() const;

	void moveTowardsPositionLegs( Object *obj, PhysicsBehavior *physics, const Coord3D &goalPos, Real onPathDistToGoal, Real desiredSpeed );
	void moveTowardsPositionClimb( Object *obj, PhysicsBehavior *physics, const Coord3D &goalPos, Real onPathDistToGoal, Real desiredSpeed );
	void moveTowardsPositionWheels( Object *obj, PhysicsBehavior *physics, const Coord3D &goalPos, Real onPathDistToGoal, Real desiredSpeed );
	void moveTowardsPositionTreads( Object *obj, PhysicsBehavior *physics, const Coord3D &goalPos, Real onPathDistToGoal, Real desiredSpeed );
	void moveTowardsPositionReverse( Object *obj, PhysicsBehavior *physics, const Coord3D &goalPos, Real onPathDistToGoal, Real desiredSpeed );
	void moveTowardsPositionOther( Object *obj, PhysicsBehavior *physics, const Coord3D &goalPos, Real onPathDistToGoal, Real desiredSpeed );
	Real ra3TurnSpeed( Object *obj, PhysicsBehavior *physics, Real relAngle, Real desiredSpeed, Bool nearGoal ) const;
	void moveTowardsPositionHover( Object *obj, PhysicsBehavior *physics, const Coord3D &goalPos, Real onPathDistToGoal, Real desiredSpeed );
	void moveTowardsPositionThrust( Object *obj, PhysicsBehavior *physics, const Coord3D &goalPos, Real onPathDistToGoal, Real desiredSpeed );
	void moveTowardsPositionWings( Object *obj, PhysicsBehavior *physics, const Coord3D &goalPos, Real onPathDistToGoal, Real desiredSpeed );

	void maintainCurrentPositionThrust( Object *obj, PhysicsBehavior *physics );
	void maintainCurrentPositionOther( Object *obj, PhysicsBehavior *physics );
	void maintainCurrentPositionLegs( Object *obj, PhysicsBehavior *physics ) { maintainCurrentPositionOther( obj, physics ); }
	void maintainCurrentPositionWheels( Object *obj, PhysicsBehavior *physics ) { maintainCurrentPositionOther( obj, physics ); }
	void maintainCurrentPositionTreads( Object *obj, PhysicsBehavior *physics ) { maintainCurrentPositionOther( obj, physics ); }
	void maintainCurrentPositionHover( Object *obj, PhysicsBehavior *physics );
	void maintainCurrentPositionWings( Object *obj, PhysicsBehavior *physics );

	PhysicsTurningType rotateTowardsPosition( Object *obj, const Coord3D &goalPos, Real *relAngle = nullptr );
	Bool ra3StartTurn( Object *obj, PhysicsBehavior *physics, const Coord3D &goalPos, Bool skip );

	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;

	RA3Locomotor( const RA3LocomotorTemplate *tmpl, Real setSpeed, Real gravityMult );
	RA3Locomotor( const RA3Locomotor &that );
	RA3Locomotor &operator=( const RA3Locomotor &that );

private:
	Bool handleBehaviorZ( Object *obj, PhysicsBehavior *physics, const Coord3D &goalPos );
	/// what flies goes to its height by the original's step (78D510's 2 to 4 and 8). GGC_RA3_FLY_Z_PHYS_OLD=1: Zero Hour's lift
	/// against its gravity, as before (for comparing only: it goes with them)
	static Bool ra3FlyZOn();
	Real ra3HeightStep( Real left ) const;	///< (6FAF10) this frame's part of the way
	void ra3FlyStep( Object *obj, PhysicsBehavior *physics, const Coord3D &goalPos );
	Bool handleRA3TakeOffAndLanding( Object *obj, PhysicsBehavior *physics );
	Bool cc3KeepsHeight( const Object *obj ) const;
	void cc3KeepHeight( Object *obj, PhysicsBehavior *physics, const Coord3D &goalPos );
	void ra3WaterCrossing( const Object *obj );
	Bool ra3SeaStep( Object *obj, Coord3D &pos, Real target );
	Real ra3SeaStepOf( Real d ) const;
	void ra3UpdateSpeedHeightOffset( const Object *obj, const PhysicsBehavior *physics );
	Real ra3EffectivePreferredHeight( const Object *obj, const Coord3D &pos, Real surfaceHt, Bool *outUsedLookAhead = nullptr );
	Bool ra3ShouldSkipCircleForSpecialPower( const Object *obj ) const;
	PhysicsTurningType rotateObjAroundLocoPivot( Object *obj, const Coord3D &goalPos, Real maxTurnRate, Real *relAngle = nullptr );

	Real getSurfaceHtAtPt( Real x, Real y );
	Real calcLiftToUseAtPt( Object *obj, PhysicsBehavior *physics, Real curZ, Real surfaceAtPt, Real preferredHeight );
	Bool fixInvalidPosition( Object *obj, PhysicsBehavior *physics );

	enum LocoFlag
	{
		IS_BRAKING = 0,
		ALLOW_INVALID_POSITION,
		MAINTAIN_POS_IS_VALID,
		PRECISE_Z_POS,
		NO_SLOW_DOWN_AS_APPROACHING_DEST,
		OVER_WATER,
		ULTRA_ACCURATE,
		MOVING_BACKWARDS,
		DOING_THREE_POINT_TURN,
		CLIMBING,
		IS_CLOSE_ENOUGH_DIST_3D,
		OFFSET_INCREASING
	};

	Bool getFlag( LocoFlag f ) const { return (m_flags & (1 << f)) != 0; }
	void setFlag( LocoFlag f, Bool b ) { if (b) m_flags |= (1 << f); else m_flags &= ~(1 << f); }

	const RA3LocomotorTemplate *m_template = nullptr;
	Real m_setSpeed = 30.0f;
	Real m_gravityMult = 1.0f;

	// Per-instance base kinematic quantities derived from (m_template, m_setSpeed, m_gravityMult)
	Real m_baseMaxSpeed = 0.0f;
	Real m_baseMaxSpeedDamaged = 0.0f;
	Real m_baseMinSpeed = 0.0f;
	Real m_baseMinTurnSpeed = 0.0f;
	Real m_baseAcceleration = 0.0f;
	Real m_baseAccelerationDamaged = 0.0f;
	Real m_baseBraking = 0.0f;
	Real m_baseLift = 0.0f;
	Real m_baseLiftDamaged = 0.0f;
#if USE_RETAIL_PHYSICS_FORWARD_SPEED_AVERAGE()
	Real m_speedScale = 1.0f;
#endif

	Coord3D m_maintainPos;
	Real m_brakingFactor = 1.0f;
	Real m_maxLift = 0.0f;
	Real m_maxSpeed = 0.0f;
	Real m_speedMultiplier = 1.0f;
	Real m_ra3SpeedCap = -1.0f;
	ObjectID m_ra3SpeedFrom = INVALID_ID;
	Real m_maxAccel = 0.0f;
	Real m_maxBraking = 0.0f;
	Real m_maxTurnRate = 0.0f;
	Real m_closeEnoughDist = 1.0f;
#ifdef CIRCLE_FOR_LANDING
	Real m_circleThresh = 0.0f;
#endif
	UnsignedInt m_flags = 0;
	Real m_preferredHeight = 0.0f;
	Real m_preferredHeightDamping = 1.0f;

	Real m_angleOffset = 0.0f;
	Real m_offsetIncrement = 0.0f;
	UnsignedInt m_donutTimer = 0;
	Int m_ra3WaterSide = -1;
	UnsignedInt m_ra3ResubmergeUntil = 0;
	Bool m_ra3StartTurn = FALSE;
	Real m_ra3WingsRadius = -1.0f;
	Bool m_ra3WingsMove = FALSE;

	struct RA3HoldTable { std::vector<ObjectID> ids; Int refs; };
	RA3HoldTable *m_ra3HoldTable = nullptr;
	ObjectID m_ra3HoldOwner = INVALID_ID;
	Bool m_ra3HoldHasCentre = FALSE;
	Coord3D m_ra3HoldCentre;
	Real m_ra3SpeedHeightOffset = 0.0f;
	Int m_ra3AttackHeightState = 0;
};
