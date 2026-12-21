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

// FILE: Locomotor.h /////////////////////////////////////////////////////////////////////////////////
// Author: Steven Johnson, Feb 2002
// Desc: Locomotor Descriptions
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "Common/NameKeyGenerator.h"
#include "Common/Override.h"
#include "Common/Snapshot.h"
#include "GameLogic/Damage.h"
#include "GameLogic/LocomotorSet.h"
#include "Common/ModelState.h"

#include <vector>

// FORWARD REFERENCES /////////////////////////////////////////////////////////////////////////////
class Locomotor;
class LocomotorTemplate;
class INI;
class PhysicsBehavior;
class FXList;
enum BodyDamageType CPP_11(: Int);
enum PhysicsTurningType CPP_11(: Int);

// if we ever re-enable jets circling for landing, we need this. so keep in around just in case. (srj)
#define NO_CIRCLE_FOR_LANDING

//-------------------------------------------------------------------------------------------------
enum LocomotorAppearance CPP_11(: Int)
{
	LOCO_LEGS_TWO,
	LOCO_WHEELS_FOUR,
	LOCO_TREADS,
	LOCO_HOVER,
	LOCO_THRUST,
	LOCO_WINGS,
	LOCO_CLIMBER,			// human climber - backs down cliffs.
	LOCO_OTHER,
	LOCO_MOTORCYCLE, // Added in Zero Hour

	LOCOMOTOR_APPEARANCE_COUNT
};

enum LocomotorPriority CPP_11(: Int)
{
	LOCO_MOVES_BACK,				// In a group, this one moves toward the back
	LOCO_MOVES_MIDDLE,			// In a group, this one stays in the middle
	LOCO_MOVES_FRONT,				// In a group, this one moves toward the front of the group

	LOCOMOTOR_PRIORITY_COUNT
};

#ifdef DEFINE_LOCO_APPEARANCE_NAMES
static const char *const TheLocomotorAppearanceNames[] =
{
	"TWO_LEGS",
	"FOUR_WHEELS",
	"TREADS",
	"HOVER",
	"THRUST",
	"WINGS",
	"CLIMBER",
	"OTHER",
	"MOTORCYCLE",

	nullptr
};
static_assert(ARRAY_SIZE(TheLocomotorAppearanceNames) == LOCOMOTOR_APPEARANCE_COUNT + 1, "Array size");
#endif

//-------------------------------------------------------------------------------------------------
enum LocomotorBehaviorZ CPP_11(: Int)
{
	Z_NO_Z_MOTIVE_FORCE,							// does whatever physics tells it, but has no z-force of its own.
	Z_SEA_LEVEL,											// keep at surface-of-water level
	Z_SURFACE_RELATIVE_HEIGHT,				// try to follow a specific height relative to terrain/water height
	Z_ABSOLUTE_HEIGHT,								// try follow a specific height regardless of terrain/water height
	Z_FIXED_SURFACE_RELATIVE_HEIGHT,		// stays fixed at surface-rel height, regardless of physics
	Z_FIXED_ABSOLUTE_HEIGHT,						// stays fixed at absolute height, regardless of physics
	Z_RELATIVE_TO_GROUND_AND_BUILDINGS,	// stays fixed at surface-rel height including buildings, regardless of physics
	Z_SMOOTH_RELATIVE_TO_HIGHEST_LAYER,	// try to follow a height relative to the highest layer.

	LOCOMOTOR_BEHAVIOR_Z_COUNT
};

#ifdef DEFINE_LOCO_Z_NAMES
static const char *const TheLocomotorBehaviorZNames[] =
{
	"NO_Z_MOTIVE_FORCE",
	"SEA_LEVEL",
	"SURFACE_RELATIVE_HEIGHT",
	"ABSOLUTE_HEIGHT",
	"FIXED_SURFACE_RELATIVE_HEIGHT",
	"FIXED_ABSOLUTE_HEIGHT",
	"FIXED_RELATIVE_TO_GROUND_AND_BUILDINGS",
	"RELATIVE_TO_HIGHEST_LAYER",

	nullptr
};
static_assert(ARRAY_SIZE(TheLocomotorBehaviorZNames) == LOCOMOTOR_BEHAVIOR_Z_COUNT + 1, "Array size");
#endif

//-------------------------------------------------------------------------------------------------
class LocomotorTemplate : public Overridable
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( LocomotorTemplate, "LocomotorTemplate"  )
	friend class Locomotor;
	friend class SageBinaryBinder;

public:

	LocomotorTemplate();

	/// field table for loading the values from an INI
	const FieldParse* getFieldParse() const;

	void friend_setName(const AsciiString& n) { m_name = n; }

	/// OpenCNC (Red Alert 3, R11.1): what its object is while this is its locomotor (AIUpdateInterface applies it)
	const std::vector<AsciiString>& getRA3ActiveStatus() const { return m_ra3ActiveStatus; }
	const ModelConditionFlags& getRA3ActiveModelConditions() const { return m_ra3ActiveModelConditions; }
	Bool hasRA3ActiveState() const { return !m_ra3ActiveStatus.empty() || m_ra3ActiveModelConditions.any(); }
	/// OpenCNC (rules 4, MC-1 L3) its ActiveModelConditions has OVER_WATER (applied on the switch, 73AAE0, only under
	/// Locomotor::ra3OverWater744On; the importer keeps it apart)
	Bool getRA3ActiveOverWater() const { return m_ra3ActiveOverWater; }
	Bool getRA3SmoothZ() const { return m_ra3SmoothZ; }
	Real getRA3WaterSurfaceOffset() const { return m_ra3WaterSurfaceOffset; }
	/// OpenCNC (rules 4, the locomotor package: LC-1 / LC-2 / R42C-3; r42_result_C one / two, E1) Red Alert 3's
	/// AirborneTargetingHeight for every locomotor (RA3AirborneTargetingHeight; INT_MIN: not given, as -10 is a value),
	/// its ForbiddenObjectStatus (RA3LocoForbiddenStatus: names) and its ResubmergeDelay in seconds (RA3ResubmergeDelaySeconds;
	/// below 0: not given); read only under rules 4
	Bool hasRA3AirborneTargetingHeight() const { return m_ra3AirborneTargetingHeight != INT_MIN; }
	Int getRA3AirborneTargetingHeight() const { return m_ra3AirborneTargetingHeight; }
	const std::vector<AsciiString>& getRA3LocoForbiddenStatus() const { return m_ra3LocoForbiddenStatus; }
	Real getRA3ResubmergeDelaySeconds() const { return m_ra3ResubmergeDelaySeconds; }

	void validate();

	/// OpenCNC (Red Alert 3, R5.9): the surfaces it can use (can a transformer land here)
	LocomotorSurfaceTypeMask getSurfaceMask() const { return m_surfaces; }
	/// OpenCNC (e7_surf) Red Alert 3's surface bits as its data holds them (RA3Surfaces; 0: not given)
	UnsignedInt getRA3Surfaces() const { return m_ra3Surfaces; }

	/// OpenCNC (rules 4, M0 / M2): Red Alert 3's own values as its data holds them, for the new mover (RA3Mover)
	Real getRA3FastTurnRadius() const { return m_ra3FastTurnRadius; }
	Real getRA3SlowTurnRadius() const { return m_ra3SlowTurnRadius; }
	Real getRA3MinRandomTurnRadiusScale() const { return m_ra3MinRandomTurnRadiusScale; }
	Real getRA3MaxRandomTurnRadiusScale() const { return m_ra3MaxRandomTurnRadiusScale; }
	Real getRA3MaxTurnWithoutReform() const { return m_ra3MaxTurnWithoutReform; }
	Real getRA3TurnThresholdHS() const { return m_ra3TurnThresholdHS; }
	Real getRA3MinSpeed() const { return m_ra3MinSpeed; }
	Real getRA3AccelerationSeconds() const { return m_ra3AccelerationSeconds; }
	Real getRA3BrakingSeconds() const { return m_ra3BrakingSeconds; }
	Bool getRA3TurnWhileMoving() const { return m_ra3TurnWhileMoving; }
	Int getRA3Appearance() const { return m_ra3Appearance; }
	Real getRA3AttackPathStartRunDistance() const { return m_ra3AttackPathStartRunDistance; }
	Int getRA3BehaviorZ() const { return m_ra3BehaviorZ; }
	Bool getRA3CanMoveBackward() const { return m_ra3CanMoveBackward; }
	Bool getRA3ReorientIfTurnTooSharp() const { return m_ra3ReorientIfTurnTooSharp; }
	Bool getRA3ClampOrientationToPathTangent() const { return m_ra3ClampOrientationToPathTangent; }
	Real getRA3TurnTimeSeconds() const { return m_ra3TurnTimeSeconds; }
	Real getRA3TurnTimeDamagedSeconds() const { return m_ra3TurnTimeDamagedSeconds; }
	Real getRA3TurnThreshold() const { return m_ra3TurnThreshold; }
	Real getRA3TurnPivotOffset() const { return m_ra3TurnPivotOffset; }
	Real getRA3BackingUpSpeed() const { return m_ra3BackingUpSpeed; }
	Bool getRA3BackingUpStopWhenTurning() const { return m_ra3BackingUpStopWhenTurning; }
	Real getRA3BackingUpDistanceMin() const { return m_ra3BackingUpDistanceMin; }
	Real getRA3BackingUpDistanceMax() const { return m_ra3BackingUpDistanceMax; }
	Real getRA3BackingUpAngle() const { return m_ra3BackingUpAngle; }
	Real getRA3AccDecTrigger() const { return m_ra3AccDecTrigger; }
	Real getRA3LateralRollFactor() const { return m_ra3LateralRollFactor; }
	Real getRA3UniformAxialDamping() const { return m_ra3UniformAxialDamping; }
	Bool getRA3UseTerrainSmoothing() const { return m_ra3UseTerrainSmoothing; }	///< (E194 12-07, PT7-1) the client's pose
	Real getRA3WalkDistance() const { return m_ra3WalkDistance; }
	Real getRA3CirclingRadius() const { return m_ra3CirclingRadius; }
	Real getCirclingRadius() const { return m_circlingRadius != 0.0f ? m_circlingRadius : m_ra3CirclingRadius; }
	Real getRA3AeleronCorrectionDegree() const { return m_ra3AeleronCorrectionDegree; }
	Real getRA3AeleronCorrectionRate() const { return m_ra3AeleronCorrectionRate; }
	Bool getRA3DontNegateDecelPitch() const { return m_ra3DontNegateDecelPitch; }
	Real getRA3LookAheadMult() const { return m_ra3LookAheadMult; }
	Real getRA3AbsoluteMinHeightWorldSpace() const { return m_ra3AbsoluteMinHeightWorldSpace; }
	Real getRA3SpeedBasedHeightOffset() const { return m_ra3SpeedBasedHeightOffset; }
	Real getRA3PreferredAttackHeight() const { return m_ra3PreferredAttackHeight; }
	Real getRA3PreferredHeightPitchingEpsilon() const { return m_ra3PreferredHeightPitchingEpsilon; }
	Bool getRA3BrakeBeforeReorienting() const { return m_ra3BrakeBeforeReorienting; }
	Bool getRA3IgnoreLowSpeedAngleMultiplier() const { return m_ra3IgnoreLowSpeedAngleMultiplier; }
	Bool getRA3JetNoCircleWhileUsingSpecialPower() const { return m_ra3JetNoCircleWhileUsingSpecialPower; }
	Real getRA3AttackPathClimbDistance() const { return m_ra3AttackPathClimbDistance; }
	Real getRA3AttackPathDiveDistanceStart() const { return m_ra3AttackPathDiveDistanceStart; }
	Real getRA3AttackPathDiveDistanceEnd() const { return m_ra3AttackPathDiveDistanceEnd; }
	Real getRA3BounceKickTerrainMult(Int terrainClass) const;
	static void parseRA3BounceKickTerrainMap(INI* ini, void *instance, void *store, const void* userData);

private:

	/// TheSuperHackers @info Speeds authored in INI are understated by the forward speed the Locomotor measures
	/// itself with, which is what made objects move faster on diagonal headings than on axis aligned ones.
	/// These accessors hand out the authored speed compensated for that, in world distance per logic frame.
	/// They all return the authored value unchanged in retail compatible builds.
	Real getActualMaxSpeed() const;
	Real getActualMaxSpeedDamaged() const;
	Real getActualMinSpeed() const;
	Real getActualMinTurnSpeed() const;

	/// Compensate an authored speed. Returns it unchanged when the mover is commanded with retail speeds.
	Real scaleSpeed(Real speed) const;

	/**
		Units check:

		-- Velocity:			dist/frame
		-- Acceleration:	dist/(frame*frame)
		-- Forces:				(mass*dist)/(frame*frame)
	*/
	AsciiString								m_name;
	LocomotorSurfaceTypeMask	m_surfaces;							///< flags indicating the kinds of surfaces we can use
	Real											m_maxSpeed;							///< max speed
	Real											m_maxSpeedDamaged;			///< max speed when "damaged"
	Real											m_minSpeed;							///< we should never brake past this
	Real											m_maxTurnRate;					///< max rate at which we can turn, in rads/frame
	Real											m_maxTurnRateDamaged;		///< max turn rate when "damaged"
	Real											m_acceleration;					///< max acceleration
	Real											m_accelerationDamaged;	///< max acceleration when damaged
	Real											m_lift;									///< max lifting acceleration (flying objects only)
	Real											m_liftDamaged;					///< max lift when damaged
	Real											m_braking;							///< max braking (deceleration)
	Real											m_minTurnSpeed;					///< we must be going >= this speed in order to turn
#if USE_RETAIL_PHYSICS_FORWARD_SPEED_AVERAGE()
	Real											m_speedScale;						///< factor that turns an authored speed into its compensated speed
#endif
	Real											m_preferredHeight;			///< our preferred height (if flying)
	Real											m_preferredHeightDamping;		///< how aggressively to adjust to preferred height: 1.0 = very much so, 0.1 = gradually, etc
	Real											m_circlingRadius;				///< for flying things, the radius at which they circle their "maintain" destination. (pos = cw, neg = ccw, 0 = smallest possible)
	Real											m_speedLimitZ;					///< try to avoid going up or down at more than this speed, if possible
	Real											m_extra2DFriction;			///< extra 2dfriction to apply (via Physics)
	Real											m_maxThrustAngle;				///< THRUST locos only: how much we deflect our thrust angle
	LocomotorBehaviorZ				m_behaviorZ;						///< z-axis behavior
	LocomotorAppearance				m_appearance;						///< how we should diddle the Drawable to imitate this motion
	LocomotorPriority					m_movePriority;					///< Where we move - front, middle, back.

	Real											m_accelPitchLimit;			///< Maximum amount we will pitch up  under acceleration (including recoil.)
	Real											m_decelPitchLimit;			///< Maximum amount we will pitch down under deceleration (including recoil.)
	Real											m_bounceKick;						///< How much simulating rough terrain "bounces" a wheel up.
	Real											m_pitchStiffness;				///< How stiff the springs are forward & back.
	Real											m_rollStiffness;				///< How stiff the springs are side to side.
	Real											m_pitchDamping;					///< How good the shock absorbers are.
	Real											m_rollDamping;					///< How good the shock absorbers are.
	Real											m_pitchByZVelCoef;			///< How much we pitch in response to z-speed.
	Real											m_thrustRoll;						///< Thrust roll around X axis
	Real											m_wobbleRate;						///< how fast thrust things "wobble"
	Real											m_minWobble;						///< how much thrust things "wobble"
	Real											m_maxWobble;						///< how much thrust things "wobble"
	Real											m_forwardVelCoef;				///< How much we pitch in response to speed.
	Real											m_lateralVelCoef;				///< How much we roll in response to speed.
	Real											m_forwardAccelCoef;			///< How much we pitch in response to acceleration.
	Real											m_lateralAccelCoef;			///< How much we roll in response to acceleration.
	Real											m_uniformAxialDamping;	///< For Attenuating the pitch and roll rates
	Real											m_turnPivotOffset;			///< should we pivot around noncenter? (-1.0 = rear, 0.0 = center, 1.0 = front)
	Int												m_airborneTargetingHeight;	///< The height transition at witch I should mark myself as a AA target.

	Real											m_closeEnoughDist;			///< How close we have to approach the end of a path before stopping
	Bool											m_isCloseEnoughDist3D;	///< And is that calculation 3D, for very rare cases that need to move straight down.
	Real											m_ultraAccurateSlideIntoPlaceFactor;			///< how much we can fudge turning when ultra-accurate
	Real											m_seaLevelZSpeed;				///< OpenCNC (Red Alert 3's SEA_LEVEL_SMOOTH_Z): how fast it goes up or down to its height on the sea, per frame (0: at once)
	UnsignedInt								m_resubmergeDelay;			///< OpenCNC (Red Alert 3): frames after its last shot it keeps its ATTACKING locomotor set (a submarine stays up)
	Real											m_ra3WaterSurfaceOffset;	///< OpenCNC (Red Alert 3's WaterSurfaceHeightOffset, R11.2 (6)): where the sea's surface counts as, from the water's height (the Akula attacking: 9 under it)
	Bool											m_ra3StandsOnWater;	///< OpenCNC (2026-11-01): Red Alert 3's SURFACE_RELATIVE_HEIGHT on water without AIR (the Mecha Tengu's water locomotor): it stands on the water's surface, not over the sea's floor
	Bool											m_ra3SmoothZ;				///< OpenCNC (Red Alert 3's SEA_LEVEL_SMOOTH_Z, R11.2 (6)): it sets its object's SUBMERGED / SURFACED (the submarines)
	Real											m_takeOffAndLandingSpeed;	///< OpenCNC (Red Alert 3's EasingTakeOffAndLanding, the Japanese transformers): up to its height or down to the ground at most this fast, per frame, whatever its lift (0: not so)
	Real											m_takeOffAndLandingEasing;	///< OpenCNC (Red Alert 3's EasingPercentage): slower near the end; the more, the slower (0: at full speed)
	std::vector<AsciiString>	m_ra3ActiveStatus;				///< OpenCNC (Red Alert 3's ActiveObjectStatus, R11.1): Red Alert 3 statuses its object has while this is its locomotor (a water one's WATER_LOCOMOTOR_ACTIVE: the Riptide ACV's torpedoes need it)
	ModelConditionFlags				m_ra3ActiveModelConditions;	///< OpenCNC (Red Alert 3's ActiveModelConditions, R11.1): model conditions it has while this is (the Century bomber's FLYING)
	Bool											m_ra3ActiveOverWater;	///< OpenCNC (rules 4, MC-1 L3): getRA3ActiveOverWater
	Int												m_ra3AirborneTargetingHeight;	///< OpenCNC (rules 4, LC-1): getRA3AirborneTargetingHeight (INT_MIN: not given)
	std::vector<AsciiString>	m_ra3LocoForbiddenStatus;			///< OpenCNC (rules 4, LC-2): getRA3LocoForbiddenStatus
	Real											m_ra3ResubmergeDelaySeconds;	///< OpenCNC (rules 4, R42C-3): getRA3ResubmergeDelaySeconds (below 0: not given)
	// OpenCNC (rules 4, E210 12-08, SEA_Z744: 744630 / 6FAF10, E1 + E2) a SEA_LEVEL_SMOOTH_Z locomotor's own step as its data holds it (the
	// import's RA3SeaStep* keys, Red Alert 3 / Uprising): read only by Locomotor::ra3SeaStep (GGC_RA3_SEA_Z744_OLD unset)
	Real m_ra3SeaStepSpeed = 0;	///< (E210) RA3SeaStepSpeed: TakeOffAndLandingSpeed, a logic frame's (6FAF10's +0x134)
	Real m_ra3SeaStepDelta = 0;	///< (E210) RA3SeaStepSlowDownDelta: TakeOffAndLandingSlowDownDelta (+0x138)
	Real m_ra3SeaStepTime = -1.0f;	///< (E210) RA3SeaStepSlowDownTime: TakeOffAndLandingSlowDownTime, seconds (+0x13C); below 0: not imported (the HEAD's step)
	Real m_ra3SeaStepEasing = -1.0f;	///< (E210) RA3SeaStepEasing: with EasingTakeOffAndLanding (+0x188) its EasingPercentage (+0x140); below 0: without
	Real m_ra3SeaDamping = 1.0f;	///< (E210) RA3SeaHeightDamping: PreferredHeightDamping (the locomotor's +0x4C; the XSD's 1.0)
	Real m_ra3SeaMinZ = -1.0e9f;	///< (E210) RA3SeaMinZ: AbsoluteMinHeightWorldSpace (the template's +0x150; the data's -1000); not imported: none

	Bool											m_locomotorWorksWhenDead;	///< should locomotor continue working even when object is "dead"?
	Bool m_ra3LocomotorWorksWhenDead = FALSE;	///< OpenCNC (rules 4, E153 12-05, package 9: LC-5) RA3LocomotorWorksWhenDead (Red Alert 3's LocomotorWorksWhenDead)
	Bool											m_allowMotiveForceWhileAirborne;	///< can we apply motive when airborne?
	Bool											m_apply2DFrictionWhenAirborne;	// apply "2d friction" even when airborne... useful for realistic-looking movement
	Bool											m_downhillOnly;	// pinewood derby, moves only by gravity pulling downhill
	Bool											m_stickToGround;				// if true, can't leave ground
	Bool											m_canMoveBackward;				// if true, can move backwards.
	Bool											m_ra3CanReverseMove;			///< OpenCNC (Red Alert 3's CanReverseMove, R11.3): drives backwards all the way to where it is sent by the reverse move order
	Real											m_ra3ReverseMoveSpeed;		///< OpenCNC (Red Alert 3's ReverseMoveSpeed): its speed then, a part of its own (75%)
	Bool											m_ra3TurnSlowdown;				///< OpenCNC (Red Alert 3, 2026-10-29): a ship slows down to turn as Red Alert 3's (Locomotor::ra3TurnSpeed)
	Bool											m_ra3ClampToPathTangent;	///< OpenCNC (Red Alert 3's ClampOrientationToPathTangent): then at 15 degrees already, at least 1 a Red Alert 3 frame
	Bool											m_ra3ReorientAtStart;		///< OpenCNC (S3-3, Red Alert 3's ReorientIfTurnTooSharp with SlowTurnRadius 0, not flying): a move first turns on the spot to its path (Locomotor::ra3StartTurn)
	Real											m_ra3AttackPathTrailDistance = 0;	///< OpenCNC (F10 S5): Red Alert 3's AttackPathTrailDistance (Locomotor::getRA3AttackPathTrailDistance)
	Real											m_ra3AttackPathTrailMinScale = 1;	///< OpenCNC (S-E3 W-7): Red Alert 3's AttackPathTrailDistanceMinScale (1.0: XSD's default)
	Real											m_ra3AttackPathTrailMaxScale = 1;	///< OpenCNC (S-E3 W-7): Red Alert 3's AttackPathTrailDistanceMaxScale (1.0: XSD's default)
	Real											m_ra3TakeOffAndLandingSpeed = 0;	///< OpenCNC (F10, test16): Red Alert 3's TakeOffAndLandingSpeed, a frame's (Locomotor::getRA3TakeOffAndLandingSpeed; 0: not given)
	Real											m_ra3TakeOffAndLandingSlowDownDelta = 0;	///< OpenCNC (F10, test16): Red Alert 3's TakeOffAndLandingSlowDownDelta
	Real											m_ra3TakeOffAndLandingSlowDownTime = 2.0f;	///< OpenCNC (rules 4, T38-11 / W-05): Red Alert 3's TakeOffAndLandingSlowDownTime, seconds (the XSD's default 2 s; 6FAF10's what is left / ceil(15 x it))
	Real											m_ra3TakeOffAndLandingEasing = -1.0f;	///< OpenCNC (rules 4, T38-11): with EasingTakeOffAndLanding its EasingPercentage (6FAF10); below 0: without
	Real m_ra3EasingRaw = -1.0f;	///< OpenCNC (rules 4, E153 12-05, package 9B: ARP-8 / R42B-26) RA3EasingRaw: EasingPercentage as the data holds it; below 0 none
	Real											m_ra3CirclingSpeed = 0;	///< OpenCNC (Red Alert 3's CirclingSpeed, test10): the speed it circles at with nothing to do (maintainCurrentPositionWings), a part of its top speed (the leeched drone's 50%: 75 of 150, below its least speed); 0: its least speed, as Zero Hour's
	Real											m_ra3FastTurnRadius = 0;	///< OpenCNC (IDA round 14, 14.4.1): Red Alert 3's FastTurnRadius (with RA3ReorientAtStart; Locomotor::ra3NewPath)
	UnsignedInt										m_ra3Surfaces = 0;	///< OpenCNC (e7_surf): Red Alert 3's Surfaces bits (RA3Surfaces; 0: not given, Zero Hour's data)
	// OpenCNC (rules 4, M0): Red Alert 3's own locomotor values as its data holds them, for the new mover (the rules 4 design,
	// 5.1); read by nothing yet. Zero Hour's INI does not set them: the defaults are Red Alert 3's schema's
	Real											m_ra3SlowTurnRadius = 0;						///< SlowTurnRadius
	Real											m_ra3MinRandomTurnRadiusScale = 1;	///< MinRandomTurnRadiusScale
	Real											m_ra3MaxRandomTurnRadiusScale = 1;	///< MaxRandomTurnRadiusScale
	Real											m_ra3MaxTurnWithoutReform = 6.28318531f;	///< MaxTurnWithoutReform, in radians
	Real											m_ra3TurnThresholdHS = 3.14159265f;	///< TurnThresholdHS, in radians
	Real											m_ra3MinSpeed = 0;									///< MinSpeed, a part of its speed (may be above 1; m_minSpeed is clamped to the speed)
	Real											m_ra3AccelerationSeconds = 1;				///< AccelerationSeconds
	Real											m_ra3BrakingSeconds = 1;						///< BrakingSeconds
	Bool											m_ra3TurnWhileMoving = true;				///< TurnWhileMoving
	Int												m_ra3Appearance = -1;								///< Appearance, Red Alert 3's own (TheRA3LocomotorAppearanceNames; -1: not given)
	Real											m_ra3AttackPathStartRunDistance = 0;	///< JetLocomotorData's AttackPathStartRunDistance
	// OpenCNC (rules 4, M2): the rest of Red Alert 3's own values the new mover reads (RA3Mover)
	Int												m_ra3BehaviorZ = 0;									///< BehaviorZ, Red Alert 3's own (TheRA3LocoZNames; FLOATING_Z 9)
	Bool											m_ra3CanMoveBackward = false;				///< CanMoveBackward
	Bool											m_ra3ReorientIfTurnTooSharp = false;	///< ReorientIfTurnTooSharp
	Bool											m_ra3ClampOrientationToPathTangent = false;	///< ClampOrientationToPathTangent (whatever the appearance)
	Real											m_ra3TurnTimeSeconds = 1;						///< TurnTimeSeconds
	Real											m_ra3TurnTimeDamagedSeconds = 0;		///< TurnTimeDamagedSeconds
	Real											m_ra3TurnThreshold = 0.2617994f;			///< TurnThreshold, in radians
	Real											m_ra3TurnPivotOffset = 0;						///< TurnPivotOffset (not clamped)
	Real											m_ra3BackingUpSpeed = 0.75f;					///< BackingUpSpeed, a part of its speed
	Bool											m_ra3BackingUpStopWhenTurning = false;	///< BackingUpStopWhenTurning
	Real											m_ra3BackingUpDistanceMin = 0;				///< BackingUpDistanceMin
	Real											m_ra3BackingUpDistanceMax = 0;				///< BackingUpDistanceMax
	Real											m_ra3BackingUpAngle = 0.5f;					///< BackingUpAngle, a part of pi
	Real											m_ra3AccDecTrigger = 0.5f;						///< AccDecTrigger (a part of its top speed)
	Real											m_ra3LateralRollFactor = 0.0f;	///< (E181 12-06, GGC_RA3_AIR_BANK_OLD) LateralVelocityRollFactor (51E800's roll)
	Real											m_ra3UniformAxialDamping = 1.0f;	///< (E181 12-06) UniformAxialDamping (51E800's)
	Bool											m_ra3UseTerrainSmoothing = FALSE;	///< (E194 12-07, GGC_RA3_WATER_WHEELS_OLD) UseTerrainSmoothing (525AA0's four corners)
	Real											m_ra3WalkDistance = 0;								///< WalkDistance
	Real											m_ra3CirclingRadius = 0;							///< CirclingRadius, Red Alert 3's own
	const FXList*							m_ra3WaterTransitionFX;	///< OpenCNC (Red Alert 3's WaterToAirTransitionFX, 2026-10-30): where its object crosses the water's surface into this locomotor's medium (up for an air one, down for a water one): the Sea-Wing's splashes
	Bool											m_hasSuspension;				///< If true, calculate 4 wheel independent suspension values.
	Real											m_maximumWheelExtension; ///< Maximum distance wheels can move down.  (negative value)
	Real											m_maximumWheelCompression; ///< Maximum distance wheels can move up.  (positive value)
	Real											m_wheelTurnAngle;				///< How far the front wheels can turn.

	// Fields for wander locomotor
	Real											m_wanderWidthFactor;
	Real											m_wanderLengthFactor;
	Real											m_wanderAboutPointRadius;


	Real											m_rudderCorrectionDegree;
	Real											m_rudderCorrectionRate;
	Real											m_elevatorCorrectionDegree;
	Real											m_elevatorCorrectionRate;

	struct RA3BounceKickTerrainEntry
	{
		Int terrainClass = 0;
		Real multiplier = 1.0f;
	};
	Real											m_ra3AeleronCorrectionDegree = 0.0f;
	Real											m_ra3AeleronCorrectionRate = 0.0f;
	Bool											m_ra3DontNegateDecelPitch = FALSE;
	std::vector<RA3BounceKickTerrainEntry>			m_ra3BounceKickTerrainMap;
	Real											m_ra3LookAheadMult = 1.0f;
	Real											m_ra3AbsoluteMinHeightWorldSpace = -1000.0f;
	Real											m_ra3SpeedBasedHeightOffset = 0.0f;
	Real											m_ra3PreferredAttackHeight = 0.0f;
	Real											m_ra3PreferredHeightPitchingEpsilon = 10.0f;
	Bool											m_ra3BrakeBeforeReorienting = FALSE;
	Bool											m_ra3IgnoreLowSpeedAngleMultiplier = FALSE;
	Bool											m_ra3JetNoCircleWhileUsingSpecialPower = FALSE;
	Real											m_ra3AttackPathClimbDistance = 0.0f;
	Real											m_ra3AttackPathDiveDistanceStart = 0.0f;
	Real											m_ra3AttackPathDiveDistanceEnd = 0.0f;
};

typedef OVERRIDE<LocomotorTemplate> LocomotorTemplateOverride;

// ---------------------------------------------------------
class Locomotor : public MemoryPoolObject, public Snapshot
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(Locomotor, "Locomotor" )

	friend class LocomotorStore;

public:

	void setPhysicsOptions(Object* obj);

	void locoUpdate_moveTowardsPosition(Object* obj, const Coord3D& goalPos,
		Real onPathDistToGoal, Real desiredSpeed, Bool *blocked);
	void locoUpdate_moveTowardsAngle(Object* obj, Real angle);
	/**
		Kill any current (2D) velocity (but stay at current position, or as close as possible)

		return true if we can maintain the position without being called every frame (eg, we are
		resting on the ground), false if not (eg, we are hovering or circling)
	*/
	Bool locoUpdate_maintainCurrentPosition(Object* obj);

	Real getMaxSpeedForCondition(BodyDamageType condition) const;  ///< get max speed given condition
	Real getMaxTurnRate(BodyDamageType condition) const;  ///< get max turning rate given condition
	Real getMaxAcceleration(BodyDamageType condition) const;  ///< get acceleration given condition
	Real getMaxLift(BodyDamageType condition) const;  ///< get acceleration given condition
	Real getBraking() const;  ///< get braking given condition

	Real getPreferredHeight() const { return m_preferredHeight;} ///< Just return preferredheight, no damage consideration
	void restorePreferredHeightFromTemplate() { m_preferredHeight = m_template->m_preferredHeight; };
	Real getPreferredHeightDamping() const { return m_preferredHeightDamping;}
	LocomotorAppearance getAppearance() const { return m_template->m_appearance; }
	LocomotorPriority getMovePriority() const { return m_template->m_movePriority; }
	LocomotorSurfaceTypeMask getLegalSurfaces() const { return m_template->m_surfaces; }

	AsciiString getTemplateName() const { return m_template->m_name;}
	const LocomotorTemplate* getLocomotorTemplate() const { return m_template; }	///< OpenCNC (R11.1)
	/// OpenCNC (Red Alert 3, test10 D6): the point it circles with nothing to do (none: not yet), and the radius (a slave jet's
	/// centre follows its master: RA3SlavedUpdate)
	const Coord3D* ra3MaintainPos() const { return getFlag(MAINTAIN_POS_IS_VALID) ? &m_maintainPos : nullptr; }
	void ra3SetMaintainPos(const Coord3D& pos) { m_maintainPos = pos; setFlag(MAINTAIN_POS_IS_VALID, true); }
	/// OpenCNC (rules 4, T22A-4; IDA R37-45, E1: 778800 / 714AB0 / 7149A0) a winged holder joins another's circle as it
	/// begins to hold (see the .cpp; GGC_RA3_CIRCLE_JOIN_OLD); out of its table as it moves on (75BEF0) or goes
	void ra3HoldJoin(Object* obj);
	void ra3HoldLeave();
	/// (T22A-4: 7440D0 = 7435B0(record, 1), E1) in a table of two or more: its members' CirclingRadius on average (one not
	/// there: 0); else, or 0, own
	Real ra3HoldRadius(Real own) const;
	Real getCirclingRadius() const { return m_template->m_circlingRadius; }
	/// OpenCNC (rules 4, F10 S5; IDA round 23 B 23.4.5.2): Red Alert 3's AttackPathTrailDistance (the locomotor
	/// template's +324): 80DD30's "too close to strafe" (0.75 of it)
	Real getRA3AttackPathTrailDistance() const { return m_template->m_ra3AttackPathTrailDistance; }
	/// OpenCNC (rules 4, S-E3 W-7; r34 B R34-18, E1 + E2: template +0x148 / +0x14C, 600B10's range) AttackPathTrailDistance's
	/// random scale, MinScale .. MaxScale (both 1.0 when not given)
	Real getRA3AttackPathTrailMinScale() const { return m_template->m_ra3AttackPathTrailMinScale; }
	Real getRA3AttackPathTrailMaxScale() const { return m_template->m_ra3AttackPathTrailMaxScale; }
	/// OpenCNC (rules 4, F10; the original's test16-5,6): Red Alert 3's TakeOffAndLandingSpeed (a logic frame's) and
	/// TakeOffAndLandingSlowDownDelta: its aircraft go straight up and down at that speed, slower near the end
	Real getRA3TakeOffAndLandingSpeed() const { return m_template->m_ra3TakeOffAndLandingSpeed; }
	Real getRA3TakeOffAndLandingSlowDownDelta() const { return m_template->m_ra3TakeOffAndLandingSlowDownDelta; }
	Real getRA3TakeOffAndLandingSlowDownTime() const { return m_template->m_ra3TakeOffAndLandingSlowDownTime; }	///< (rules 4, T38-11) seconds
	Real getRA3TakeOffAndLandingEasing() const { return ra3Easing(m_template->m_ra3TakeOffAndLandingEasing); }	///< (rules 4, T38-11) below 0: no EasingTakeOffAndLanding
	Real getRA3TakeOffEasing() const { return ra3Easing(m_template->m_takeOffAndLandingEasing); }	///< (S-E2b W-3d) EasingPercentage: JetAIUpdate::ra3BornRiseStep
	/// OpenCNC (rules 4, E153 12-05, package 9B: ARP-8 / R42B-26) an EasingPercentage read (pct, the percent read back) as the
	/// data holds it (RA3EasingRaw) when it has one and pct > 0; GGC_RA3_RAWPCT_EASING_OLD=1: pct, as before
	Real ra3Easing( Real pct ) const;
	Real getMinSpeed() const;
	Real getMinTurnSpeed() const;
	Real getAccelPitchLimit() const { return m_template->m_accelPitchLimit;}	///< Maximum amount we will pitch up or down under acceleration (including recoil.)
	Real getDecelPitchLimit() const { return m_template->m_decelPitchLimit;}	///< Maximum amount we will pitch down under deceleration (including recoil.)
	Real getBounceKick() const { return m_template->m_bounceKick;}						///< How much simulating rough terrain "bounces" a wheel up.
	Real getPitchStiffness() const { return m_template->m_pitchStiffness;}			///< How stiff the springs are forward & back.
	Real getRollStiffness() const { return m_template->m_rollStiffness;}				///< How stiff the springs are side to side.
	Real getPitchDamping() const { return m_template->m_pitchDamping;}	///< How good the shock absorbers are.
	Real getRollDamping() const { return m_template->m_rollDamping;}	///< How good the shock absorbers are.
	Real getPitchByZVelCoef() const { return m_template->m_pitchByZVelCoef;}		///< How much we pitch in response to speed.
	Real getThrustRoll() const { return m_template->m_thrustRoll; }  ///< Thrust roll
	Real getWobbleRate() const { return m_template->m_wobbleRate; }  ///< how fast thrust things "wobble"
	Real getMaxWobble() const { return m_template->m_maxWobble; }  ///< how much thrust things "wobble"
	Real getMinWobble() const { return m_template->m_minWobble; }  ///< how much thrust things "wobble"

	Real getForwardVelCoef() const { return m_template->m_forwardVelCoef;}		///< How much we pitch in response to speed.
	Real getLateralVelCoef() const { return m_template->m_lateralVelCoef;}			///< How much we roll in response to speed.
	Real getForwardAccelCoef() const { return m_template->m_forwardAccelCoef;}		///< How much we pitch in response to acceleration.
	Real getLateralAccelCoef() const { return m_template->m_lateralAccelCoef;}			///< How much we roll in response to acceleration.
	Real getUniformAxialDamping() const { return m_template->m_uniformAxialDamping;}			///< How much we roll in response to acceleration.
	Real getTurnPivotOffset() const { return m_template->m_turnPivotOffset;}
	Bool getApply2DFrictionWhenAirborne() const { return m_template->m_apply2DFrictionWhenAirborne; }
	Bool getIsDownhillOnly() const { return m_template->m_downhillOnly; }
	Bool getAllowMotiveForceWhileAirborne() const { return m_template->m_allowMotiveForceWhileAirborne; }
	Int getAirborneTargetingHeight() const { return m_template->m_airborneTargetingHeight; }
	Bool getLocomotorWorksWhenDead() const { return m_template->m_locomotorWorksWhenDead; }
	/// OpenCNC (rules 4, E153 12-05, package 9: LC-5 / M-20; 7DCFD0 E1) Red Alert 3's LocomotorWorksWhenDead (the import's
	/// RA3LocomotorWorksWhenDead), read under rules 4 (ra3LocoDeadOn: GGC_RA3_LOCODEAD_OLD unset)
	Bool getRA3LocomotorWorksWhenDead() const { return m_template->m_ra3LocomotorWorksWhenDead; }
	static Bool ra3LocoDeadOn();
	Bool getStickToGround() const { return m_template->m_stickToGround; }
	UnsignedInt getResubmergeDelay() const { return m_template->m_resubmergeDelay; }
	/// OpenCNC (Red Alert 3, R11.2 (6)): whether its object counts as on the water while this is its locomotor (the
	/// original's 0x6DDAC0: a water surface, and its height not below 19 under the water)
	Bool isRA3OnWater() const;
	/// OpenCNC (Red Alert 3, R11.2 (6)): the submarines' SUBMERGED and SURFACED by their locomotor, not their height
	/// (the original's 0x744630); GGC_RA3_SUBMERGE_OLD=1: by their height (AIUpdate), as before
	static Bool ra3SubmergeOld();
	/// OpenCNC (rules 4, R42C-3; r42_result_C one-Q1-4: 744630, E1) GGC_RA3_RESUBMERGE_HOLD_OLD unset: a SEA_LEVEL_SMOOTH_Z
	/// locomotor's step down waits for its ResubmergeDelay lock, the frame ra3ResubmergeUntil (set at the surface; the next
	/// set's locomotor takes it on: AIUpdateInterface::chooseLocomotorSet, 7A9750)
	static Bool ra3ResubmergeHoldOn();
	/// OpenCNC (rules 4, E210 12-08, SEA_Z744; 744630, E1 + E2) this SEA_LEVEL_SMOOTH_Z locomotor steps to its height on the sea as the
	/// original's (ra3SeaStep): its step imported (RA3SeaStepSlowDownTime), a Red Alert 3 game of rules 4, GGC_RA3_SEA_Z744_OLD unset
	/// (LogicPhysics::seaZ744Old). Its object's physics then keeps it where the step puts it (LogicPhysics::floorHeight)
	Bool ra3SeaStepOn() const;
	UnsignedInt ra3ResubmergeUntil() const { return m_ra3ResubmergeUntil; }
	void ra3SetResubmergeUntil( UnsignedInt frame ) { m_ra3ResubmergeUntil = frame; }
	/// OpenCNC (rules 4, MC-1 L3; cell37.c 744000, E1: the locomotor's own flag, +64 0x20) OVER_WATER changes only as this
	/// locomotor's step goes into or out of the water (85A780; ours isUnderwater): the model condition and status 163 OVER_WATER
	/// with it; a locomotor taken on later starts with its flag off (the water left with another does not clear it), its
	/// ActiveModelConditions' OVER_WATER set and cleared on the switch (73AAE0: AIUpdateInterface::applyRA3LocomotorState). Rules 4
	/// unless GGC_RA3_OVER_WATER_744_OLD=1 (each step by where it is, the model condition alone, not on the mover's ship and
	/// hover locomotors)
	static Bool ra3OverWater744On();
	void ra3OverWater744( Object *obj );
	/// OpenCNC (Red Alert 3): where a ship (SEA_LEVEL) keeps on the sea at (x, y): the water's surface and its preferred
	/// height under or over it (the submarines go under). FALSE when it does not keep to the sea or there is no sea there.
	Bool getSeaLevelZ(Real x, Real y, Real *z) const;
	Real getCloseEnoughDist() const { return m_closeEnoughDist; }
	Bool isCloseEnoughDist3D() const { return getFlag(IS_CLOSE_ENOUGH_DIST_3D); }
	Bool hasSuspension() const {return m_template->m_hasSuspension;}
	Bool canMoveBackwards() const {return m_template->m_canMoveBackward;}
	Bool ra3CanReverseMove() const {return m_template->m_ra3CanReverseMove;}	///< OpenCNC (R11.3)
	Real getMaxWheelExtension() const {return m_template->m_maximumWheelExtension;}
	Real getMaxWheelCompression() const {return m_template->m_maximumWheelCompression;}
	Real getWheelTurnAngle() const {return m_template->m_wheelTurnAngle;}


	Real getRudderCorrectionDegree()	  const { return m_template->m_rudderCorrectionDegree;}			///< How much we roll in response to acceleration.
	Real getRudderCorrectionRate()	    const { return m_template->m_rudderCorrectionRate;}			///< How much we roll in response to acceleration.
	Real getElevatorCorrectionDegree() const { return m_template->m_elevatorCorrectionDegree;}			///< How much we roll in response to acceleration.
	Real getElevatorCorrectionRate()	  const { return m_template->m_elevatorCorrectionRate;}			///< How much we roll in response to acceleration.


	Real getWanderWidthFactor() const {return m_template->m_wanderWidthFactor;}
	Real getWanderAboutPointRadius() const {return m_template->m_wanderAboutPointRadius;}

	Real calcMinTurnRadius(BodyDamageType condition, Real* timeToTravelThatDist) const;

	/// this is handy for doing things like forcing helicopters to crash realistically: cut their lift.
	void setMaxLift(Real lift) { m_maxLift = lift; }
	void setMaxSpeed(Real speed)
	{
		DEBUG_ASSERTCRASH(!(speed <= 0.0f && m_template->m_appearance == LOCO_THRUST), ("THRUST locos may not have zero speeds!"));
		m_maxSpeed = speed;
	}
	void setMaxSpeedToMinSpeed() { setMaxSpeed(m_template->m_minSpeed); }
	/// (OpenCNC, Red Alert 3) times the top speed: the object's attribute modifiers (RA3AttributeModifierPool, SPEED)
	void setSpeedMultiplier(Real m) { m_speedMultiplier = m; }
	Real getSpeedMultiplier() const { return m_speedMultiplier; }
	/// (OpenCNC, rules 4, E92 11-30, AM-5) the object whose attribute modifier pool's SPEED fold getRA3TopSpeed reads when asked
	/// (75C8C0: after the override's cap; no least speed); set by the pool (RA3AttributeModifierPool::apply). Not saved
	void setRA3SpeedFrom(ObjectID id) { m_ra3SpeedFrom = id; }
	/// (OpenCNC, Red Alert 3, rules 4 M3) Loc36, the speed cap Red Alert 3's pushing sets (786210 following another,
	/// 76CCC0 among aircraft: RA3Push; 6FAA50's values: -1 none, else at least 0.1); getMaxSpeedForCondition (777A40, the
	/// step's) keeps within it. Set under rules 4 only. Not saved (the original's 7152B0 saves it)
	void setRA3SpeedCap(Real cap) { m_ra3SpeedCap = cap; }
	Real getRA3SpeedCap() const { return m_ra3SpeedCap; }
	/// 75C8C0: the top speed for the condition without that cap
	Real getRA3TopSpeed(BodyDamageType condition) const;
	void setMaxAcceleration(Real accel) { m_maxAccel = accel; }
	void setMaxBraking(Real braking) { m_maxBraking = braking; }
	void setMaxTurnRate(Real turn) { m_maxTurnRate = turn; }
	void setAllowInvalidPosition(Bool allow) { setFlag(ALLOW_INVALID_POSITION, allow); }
	void setCloseEnoughDist( Real dist ) { m_closeEnoughDist = dist; }
	void setCloseEnoughDist3D( Bool setting ) { setFlag(IS_CLOSE_ENOUGH_DIST_3D, setting); }
	Bool isInvalidPositionAllowed() const { return getFlag( ALLOW_INVALID_POSITION ); }

	void setPreferredHeight( Real height ) { m_preferredHeight = height; }

#ifdef CIRCLE_FOR_LANDING
	/**
		if we are climbing/diving more than this, circle as needed rather
		than just diving or climbing directly. (only useful for Winged things)
	*/
	inline void setAltitudeChangeThresholdForCircling(Real a) { m_circleThresh = a; }
#endif

	/**
		when off (the default), things get to adjust their z-pos as their
		loco says (in particular, airborne things tend to try to fly at a preferred height).

		when on, they do their best to reach the specified zpos, even if it's not at their preferred height.
		this is used mainly for force missiles to swoop in on their target, and to force airplane takeoff/landing
		to go smoothly.
	*/
	void setUsePreciseZPos(Bool u) { setFlag(PRECISE_Z_POS, u); }

	/**
    when off (the default), units slow down as they approach their target.

    when on, units go full speed till the end, and may overshoot their target.
    this is useful mainly in some weird, temporary situations where we know we are
    going to follow this move with another one...	or for carbombs.
	*/
	void setNoSlowDownAsApproachingDest(Bool u) { setFlag(NO_SLOW_DOWN_AS_APPROACHING_DEST, u); }

	/**
    when off (the default), units do their normal stuff.

    when on, we cheat and make very precise motion, regardless of loco settings.
    this is accomplished by cranking up the unit's turning rate, friction, lift (for airborne things),
    and possibly other things. This is useful mainly when doing maneuvers where precision
    is VITAL, such as airplane takeoff/landing.

		For ground units, it also allows units to have a destination off of a pathfing grid.

	*/
	void setUltraAccurate(Bool u) { setFlag(ULTRA_ACCURATE, u); }
	Bool isUltraAccurate() const { return getFlag(ULTRA_ACCURATE); }
	/// OpenCNC (Red Alert 3, R6.6): a winged aircraft taking off from or landing on its pad (ultra-accurate) goes up and
	/// down as a hovering one does (the Vindicator, the Century bomber)
	Bool isRA3Vertical() const;

	Bool isMovingBackwards() const {return getFlag(MOVING_BACKWARDS);}

	void startMove(); ///< Indicates that a move is starting, primarily to reset the donut timer. jba.

	/// OpenCNC (rules 4, e14_s56: S6; IDA round 27 777B80, w27.c 4506-4535, E1) Red Alert 3's braking in a step for obj:
	/// as the new mover's step takes it (RA3MoverStep::brakePerStep with locoUpdate_ra3Mover's values)
	Real ra3BrakePerStep(const Object *obj) const;

	/// OpenCNC (rules 4, E257 12-14, the fourth cycle's no. 7 NOPHYS_LOCO: R51-30 = R51C-30-1) a Red Alert 3 game of rules 4 with
	/// GGC_RA3_NOPHYS_LOCO_OLD not 1: a locomotor whose object has no physics moves it all the same (ra3StepWithoutPhysics; the magnetic
	/// satellite's beam), and the computer's steering reads its way (RA3AIPowers velocityOf)
	static Bool ra3NoPhysicsMoveOn();
	/// OpenCNC (rules 4, E274 12-18, NOPHYS_MOVER: R52-21 = R52A-35, 777DC0 / 79CFA0 / 7DCFD0 never read +0x378 physics, E2) under
	/// ra3NoPhysicsMoveOn with GGC_RA3_NOPHYS_MOVER_OLD not 1: a no-physics HOVER locomotor (MagneticSatelliteEffectLvl1..3) runs on
	/// RA3Mover (TurnTime 0.5 s = 45 deg/frame, Speed 70 = 4.67/frame) and writes its pose directly
	static Bool ra3NoPhysicsMoverOn();
	/// (E257, NOPHYS_LOCO) locoUpdate_moveTowardsPosition's step for an object with no physics (used when GGC_RA3_NOPHYS_MOVER_OLD=1)
	void ra3StepWithoutPhysics(Object* obj, const Coord3D& goalPos, Real desiredSpeed);
	/// (E257, SQUEEZE_BASESPEED) its template's undamaged top speed a frame (LocomotorTemplate::getActualMaxSpeed, private to the template:
	/// no damage, no modifier, no cap; 758AE0's +8 over 15)
	Real ra3BaseSpeed() const { return m_template->getActualMaxSpeed(); }
	static Bool ra3LocoXsdOn(const Object *obj = nullptr);
	Real getRA3SpeedHeightOffset() const { return m_ra3SpeedHeightOffset; }
	void setRA3SpeedHeightOffset(Real off) { m_ra3SpeedHeightOffset = off; }
	Real getRA3AeleronCorrectionDegree() const { return m_template->m_ra3AeleronCorrectionDegree; }
	Real getRA3AeleronCorrectionRate() const { return m_template->m_ra3AeleronCorrectionRate; }
	Bool getRA3DontNegateDecelPitch() const { return m_template->m_ra3DontNegateDecelPitch; }
	Real getRA3BounceKickTerrainMult(const Coord3D *pos) const;

protected:
	Real getMaxSpeedOverride() const;

	void moveTowardsPositionLegs(Object* obj, PhysicsBehavior *physics, const Coord3D& goalPos, Real onPathDistToGoal, Real desiredSpeed);
	void moveTowardsPositionClimb(Object* obj, PhysicsBehavior *physics, const Coord3D& goalPos, Real onPathDistToGoal, Real desiredSpeed);
	void moveTowardsPositionWheels(Object* obj, PhysicsBehavior *physics, const Coord3D& goalPos, Real onPathDistToGoal, Real desiredSpeed);
	void moveTowardsPositionTreads(Object* obj, PhysicsBehavior *physics, const Coord3D& goalPos, Real onPathDistToGoal, Real desiredSpeed);
	/// OpenCNC (Red Alert 3, R11.3): backwards, its back to the goal (the reverse move order)
	void moveTowardsPositionReverse(Object* obj, PhysicsBehavior *physics, const Coord3D& goalPos, Real onPathDistToGoal, Real desiredSpeed);
	void moveTowardsPositionOther(Object* obj, PhysicsBehavior *physics, const Coord3D& goalPos, Real onPathDistToGoal, Real desiredSpeed);
	Real ra3TurnSpeed(Object* obj, PhysicsBehavior *physics, Real relAngle, Real desiredSpeed, Bool nearGoal) const;	///< OpenCNC (Red Alert 3, 2026-10-29)
	void moveTowardsPositionHover(Object* obj, PhysicsBehavior *physics, const Coord3D& goalPos, Real onPathDistToGoal, Real desiredSpeed);
	void moveTowardsPositionThrust(Object* obj, PhysicsBehavior *physics, const Coord3D& goalPos, Real onPathDistToGoal, Real desiredSpeed);
	void moveTowardsPositionWings(Object* obj, PhysicsBehavior *physics, const Coord3D& goalPos, Real onPathDistToGoal, Real desiredSpeed);

	void maintainCurrentPositionThrust(Object* obj, PhysicsBehavior *physics);
	void maintainCurrentPositionOther(Object* obj, PhysicsBehavior *physics);
	void maintainCurrentPositionLegs(Object* obj, PhysicsBehavior *physics) { maintainCurrentPositionOther(obj, physics); }
	void maintainCurrentPositionWheels(Object* obj, PhysicsBehavior *physics) { maintainCurrentPositionOther(obj, physics); }
	void maintainCurrentPositionTreads(Object* obj, PhysicsBehavior *physics) { maintainCurrentPositionOther(obj, physics); }
	void maintainCurrentPositionHover(Object* obj, PhysicsBehavior *physics);
	void maintainCurrentPositionWings(Object* obj, PhysicsBehavior *physics);

	PhysicsTurningType rotateTowardsPosition(Object* obj, const Coord3D& goalPos, Real *relAngle=nullptr);
	Bool ra3StartTurn(Object* obj, PhysicsBehavior *physics, const Coord3D& goalPos, Bool skip);	///< (S3-3) turning on the spot to its path
public:
	/// OpenCNC (IDA round 14, 14.4.1: 6AD3A0, 777DC0): a new path for a Red Alert 3 RA3ReorientAtStart locomotor. The
	/// original makes the path a curve of the turning radius it has then (FastTurnRadius above a quarter of its top
	/// speed, else SlowTurnRadius); with none (Slow 0, or Fast 0) it keeps the straight lines and marks the path
	/// (Path+32), and its next step stops it dead (speed 0) when the path a step ahead is more than 45 degrees off its
	/// heading. GGC_RA3_MOVE14_OLD=1: not
	void ra3NewPath(Object* obj, class Path* path);
	/// OpenCNC (IDA round 17, 17.3.2.1, E1: 6AD3A0 / 6FAA90; round 15, 15.4.1; test10, test11b D1): the turning radius a
	/// Red Alert 3 winged locomotor (FastTurnRadius above 0) moves by: the one picked with its random scale when its path
	/// was built (ra3NewPath); none built yet, as one built at this speed would have it (unscaled); 0: none (the turn
	/// rate as before: not Red Alert 3, not WINGS, SlowTurnRadius 0 picked, standing; GGC_RA3_WINGS_RADIUS_OLD=1)
	Real ra3WingsTurnRadius(const Object* obj, Real speed) const;
	/// OpenCNC (rules 4, M2): Red Alert 3's mover moves the object on its path this frame (RA3Mover::handles: physics'
	/// mover part, a first-batch locomotor) -- its step (7D7BA0 for the ground appearances) instead of the appearance's
	/// moveTowardsPosition; what both share runs as in locoUpdate_moveTowardsPosition (the height over the water, the
	/// motive mark, OVER_WATER, handleBehaviorZ: the sea's level, submerging, the lift)
	void locoUpdate_ra3Mover(Object* obj, class RA3Mover* mover, Real desiredSpeed, Real extraDistance, Bool blocked);
private:

	/*
		return true if we can maintain the position without being called every frame (eg, we are
		resting on the ground), false if not (eg, we are hovering or circling)
	*/
	Bool handleBehaviorZ(Object* obj, PhysicsBehavior *physics, const Coord3D& goalPos);
	Bool handleRA3TakeOffAndLanding(Object* obj, PhysicsBehavior *physics);	///< OpenCNC (Red Alert 3, R5.9)
	void ra3WaterCrossing(const Object* obj);	///< OpenCNC (2026-10-30): its RA3WaterTransitionFX when its object crosses the water's surface
	Bool ra3SeaStep(Object* obj, Coord3D& pos, Real target);	///< OpenCNC (E210 12-08, SEA_Z744) 744630's step; FALSE: the ResubmergeDelay lock held it (nothing done)
	Real ra3SeaStepOf(Real d) const;	///< OpenCNC (E210 12-08, SEA_Z744) 6FAF10's step for d (T - z) left
	void ra3UpdateSpeedHeightOffset(const Object *obj, const PhysicsBehavior *physics);
	Real ra3EffectivePreferredHeight(const Object *obj, const Coord3D &pos, Real surfaceHt, Bool *outUsedLookAhead = nullptr);
	Bool ra3ShouldSkipCircleForSpecialPower(const Object *obj) const;
	PhysicsTurningType rotateObjAroundLocoPivot(Object* obj, const Coord3D& goalPos, Real maxTurnRate, Real *relAngle = nullptr);

	Real getSurfaceHtAtPt(Real x, Real y);
	Real calcLiftToUseAtPt(Object* obj, PhysicsBehavior *physics, Real curZ, Real surfaceAtPt, Real preferredHeight);

	Bool fixInvalidPosition(Object* obj, PhysicsBehavior *physics);

protected:
	// snapshot methods
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;

protected:

	Locomotor(const LocomotorTemplate* tmpl);

	// Note, "Law of the Big Three" applies here
	//Locomotor(); -- nope, we don't have a default ctor. (srj)
	Locomotor(const Locomotor& that);
	Locomotor& operator=(const Locomotor& that);
	//~Locomotor();

private:

	//
	// Note: these values are saved in save files, so you MUST NOT REMOVE OR CHANGE
	// existing values!
	//
	enum LocoFlag
	{
		IS_BRAKING = 0,
		ALLOW_INVALID_POSITION,
		MAINTAIN_POS_IS_VALID,
		PRECISE_Z_POS,
		NO_SLOW_DOWN_AS_APPROACHING_DEST,
		OVER_WATER,					// To allow things to move slower/faster over water and do special effects
		ULTRA_ACCURATE,
		MOVING_BACKWARDS,				// If we are moving backwards.
		DOING_THREE_POINT_TURN,	// If we are doing a 3 pt turn.
		CLIMBING,								// If we are in the process of climbing.
		IS_CLOSE_ENOUGH_DIST_3D,
		OFFSET_INCREASING
	};

	Bool getFlag(LocoFlag f) const { return (m_flags & (1 << f)) != 0; }
	void setFlag(LocoFlag f, Bool b) { if (b) m_flags |= (1<<f); else m_flags &= ~(1<<f); }

	LocomotorTemplateOverride m_template;		///< the kind of Locomotor this is
	Coord3D			m_maintainPos;
	Real				m_brakingFactor;
	Real				m_maxLift;
	Real				m_maxSpeed;
	Real				m_speedMultiplier;			///< (Red Alert 3) setSpeedMultiplier; 1 for Zero Hour's
	Real				m_ra3SpeedCap;				///< (Red Alert 3, rules 4 M3) setRA3SpeedCap; -1: none
	ObjectID			m_ra3SpeedFrom = INVALID_ID;	///< (rules 4, E92 11-30, AM-5) setRA3SpeedFrom; INVALID_ID: none
	Real				m_maxAccel;
	Real				m_maxBraking;
	Real				m_maxTurnRate;
	Real				m_closeEnoughDist;
#ifdef CIRCLE_FOR_LANDING
	Real				m_circleThresh;
#endif
	UnsignedInt	m_flags;
	Real				m_preferredHeight;
	Real				m_preferredHeightDamping;

	Real				m_angleOffset;
	Real				m_offsetIncrement;
	UnsignedInt m_donutTimer;				///< Frame time to keep units from doing the donut. jba.
	Int m_ra3WaterSide;							///< OpenCNC (2026-10-30): its object under the water's surface (0), over it (1), not known (-1); not saved
	UnsignedInt m_ra3ResubmergeUntil = 0;	///< OpenCNC (rules 4, R42C-3): the frame its ResubmergeDelay lock holds till (744630's +0xA8); saved (version 3), not in the CRC
	Bool m_ra3StartTurn = FALSE;				///< OpenCNC (S3-3): a move has started: it turns to its path first (ra3StartTurn); not saved
	Real m_ra3WingsRadius = -1.0f;			///< OpenCNC (round 17, E1: 6AD3A0): its turning radius times its scale, picked when its path was built (ra3NewPath); -1: none yet; not saved
	Bool m_ra3WingsMove = FALSE;				///< OpenCNC (round 17): moving on wings now (locoUpdate_moveTowardsPosition): it turns by ra3WingsTurnRadius
	/// OpenCNC (rules 4, T22A-4; IDA R37-45, E1: the hold record AI+428) the table of the holders that share its circle
	/// (+0: their IDs; shared by its holders, freed by the last one out), whose it is (to leave it), its centre (+16..+24)
	/// once set; not saved, not in the CRC
	struct RA3HoldTable { std::vector<ObjectID> ids; Int refs; };
	RA3HoldTable* m_ra3HoldTable = nullptr;
	ObjectID m_ra3HoldOwner = INVALID_ID;
	Bool m_ra3HoldHasCentre = FALSE;
	Coord3D m_ra3HoldCentre;
	Real m_ra3SpeedHeightOffset = 0.0f;
	Int m_ra3AttackHeightState = 0;


};

//-------------------------------------------------------------------------------------------------
/**
	The "store" used to hold all the LocomotorTemplates in existence. This is usually used when creating
	an Object, but can be used at any time after that. (It is explicitly
	OK to swap an Object's Locomotor out at any given time.)
*/
//-------------------------------------------------------------------------------------------------
class LocomotorStore : public SubsystemInterface
{
	friend class SageBinaryBinder;
public:

	LocomotorStore();
	virtual ~LocomotorStore() override;

	virtual void init() override { };
	virtual void reset() override;
	virtual void update() override;

	/**
		Find the LocomotorTemplate with the given name. If no such LocomotorTemplate exists, return null.
	*/
	const LocomotorTemplate* findLocomotorTemplate(NameKeyType namekey) const;
	LocomotorTemplate* findLocomotorTemplate(NameKeyType namekey);

	Locomotor* newLocomotor(const LocomotorTemplate *tmpl) const
	{
		return newInstance(Locomotor)(tmpl);	// my, that was easy
	}

	// locoTemplate is who we're overriding
	LocomotorTemplate *newOverride(LocomotorTemplate *locoTemplate);


	static void parseLocomotorTemplateDefinition(INI* ini);

protected:

private:

	typedef std::map< NameKeyType, LocomotorTemplate*, std::less<NameKeyType>/**/> LocomotorTemplateMap;

	LocomotorTemplateMap m_locomotorTemplates;

};

// EXTERNALS //////////////////////////////////////////////////////////////////////////////////////
extern LocomotorStore *TheLocomotorStore;
