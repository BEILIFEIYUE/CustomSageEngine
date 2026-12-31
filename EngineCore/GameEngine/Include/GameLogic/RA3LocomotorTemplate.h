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
// RA3LocomotorTemplate.h -- Standalone 1:1 RA3 / Uprising LocomotorTemplate
// (AssetTypeLocomotorTemplate.xsd, TypeId=0xECC2A1D3, sizeof=396B).
//
// Stored 1:1 uncloned by genuine asset name in TheRA3LocomotorTemplateStore.
// Per-unit speed (GameObject.LocomotorSet.Speed) and gravity multiplier
// (Physics.GravityMultiplier) live on RA3LocomotorSetTemplateEntry and
// RA3Locomotor, eliminating 1-to-N speed/gravity template cloning and
// completely decoupling RA3 locomotors from Zero Hour's LocomotorTemplate /
// TheLocomotorStore.
// ---------------------------------------------------------------------------

#pragma once

#include "Common/AsciiString.h"
#include "Common/GameMemory.h"
#include "Common/ModelState.h"
#include "Common/NameKeyGenerator.h"
#include "Common/SubsystemInterface.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/LocomotorSet.h"

#include <climits>
#include <map>
#include <vector>

namespace Sage
{
struct Asset;
struct ImportOptions;
}

class SageFXList;
class RA3Locomotor;
class RA3LocomotorTemplateStore;

//-------------------------------------------------------------------------------------------------
class RA3LocomotorTemplate : public MemoryPoolObject
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3LocomotorTemplate, "RA3LocomotorTemplate" )
	friend class RA3Locomotor;
	friend class RA3LocomotorTemplateStore;

public:
	struct RA3BounceKickTerrainEntry
	{
		Int terrainClass = 0;
		Real multiplier = 1.0f;
	};

	RA3LocomotorTemplate();

	void initFromAsset( const Sage::Asset &asset, const Sage::ImportOptions &opt,
	                    const char *engineName, const char *waterTransitionFxName );

	const AsciiString &getName() const { return m_name; }
	NameKeyType getNameKey() const { return m_nameKey; }

	LocomotorSurfaceTypeMask getSurfaceMask() const { return m_surfaces; }
	UnsignedInt getRA3Surfaces() const { return m_ra3Surfaces; }
	Bool isAirSurface() const { return m_isAirSurface; }
	Bool getIsDownhillOnly() const { return m_downhillOnly; }

	LocomotorAppearance getAppearance() const { return m_appearance; }
	LocomotorBehaviorZ getBehaviorZ() const { return m_behaviorZ; }
	LocomotorPriority getMovePriority() const { return m_movePriority; }

	const std::vector<AsciiString> &getRA3ActiveStatus() const { return m_ra3ActiveStatus; }
	const ModelConditionFlags &getRA3ActiveModelConditions() const { return m_ra3ActiveModelConditions; }
	Bool hasRA3ActiveState() const { return !m_ra3ActiveStatus.empty() || m_ra3ActiveModelConditions.any(); }
	Bool getRA3ActiveOverWater() const { return m_ra3ActiveOverWater; }
	Bool getRA3SmoothZ() const { return m_ra3SmoothZ; }
	Real getRA3WaterSurfaceOffset() const { return m_ra3WaterSurfaceOffset; }
	Bool hasRA3AirborneTargetingHeight() const { return m_ra3AirborneTargetingHeight != INT_MIN; }
	Int getRA3AirborneTargetingHeight() const { return m_ra3AirborneTargetingHeight; }
	const std::vector<AsciiString> &getRA3LocoForbiddenStatus() const { return m_ra3LocoForbiddenStatus; }
	Real getRA3ResubmergeDelaySeconds() const { return m_ra3ResubmergeDelaySeconds; }

	Real getRA3FastTurnRadius() const { return m_ra3FastTurnRadius; }
	Real getRA3SlowTurnRadius() const { return m_ra3SlowTurnRadius; }
	Real getRA3MinRandomTurnRadiusScale() const { return m_ra3MinRandomTurnRadiusScale; }
	Real getRA3MaxRandomTurnRadiusScale() const { return m_ra3MaxRandomTurnRadiusScale; }
	Real getRA3MaxTurnWithoutReform() const { return m_ra3MaxTurnWithoutReform; }
	Real getRA3TurnThresholdHS() const { return m_ra3TurnThresholdHS; }
	Real getRA3MinSpeed() const { return m_ra3MinSpeed; }
	Real getRA3MaxSpeedDamagedPct() const { return m_maxSpeedDamagedPct; }
	Real getRA3MinTurnSpeedPct() const { return m_minTurnSpeedPct; }
	Real getRA3AccelerationSeconds() const { return m_ra3AccelerationSeconds; }
	Real getRA3BrakingSeconds() const { return m_ra3BrakingSeconds; }
	Real getRA3LiftFactor() const { return m_liftFactor; }
	Real getRA3LiftDamagedFactor() const { return m_liftDamagedFactor; }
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
	Real getRA3YawStiffness() const { return m_ra3YawStiffness; }
	Real getRA3YawDamping() const { return m_ra3YawDamping; }
	Bool getRA3EnableHighSpeedTurnFlags() const { return m_ra3EnableHighSpeedTurnFlags; }
	Bool getRA3UseTerrainSmoothing() const { return m_ra3UseTerrainSmoothing; }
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
	Bool getRA3ScalesWalls() const { return m_ra3ScalesWalls; }
	Bool getRA3IgnoreLowSpeedAngleMultiplier() const { return m_ra3IgnoreLowSpeedAngleMultiplier; }
	Bool getRA3JetNoCircleWhileUsingSpecialPower() const { return m_ra3JetNoCircleWhileUsingSpecialPower; }
	Real getRA3AttackPathClimbDistance() const { return m_ra3AttackPathClimbDistance; }
	Real getRA3AttackPathDiveDistanceStart() const { return m_ra3AttackPathDiveDistanceStart; }
	Real getRA3AttackPathDiveDistanceEnd() const { return m_ra3AttackPathDiveDistanceEnd; }
	Real getRA3BounceKickTerrainMult( Int terrainClass ) const;

private:
	AsciiString m_name;
	NameKeyType m_nameKey = NAMEKEY_INVALID;
	LocomotorSurfaceTypeMask m_surfaces = LOCOMOTORSURFACE_GROUND;
	UnsignedInt m_ra3Surfaces = 0;
	Bool m_isAirSurface = FALSE;

	// Pure template ratios / durations (independent of per-unit LocomotorSet.Speed & Physics.GravityMultiplier)
	Real m_maxSpeedDamagedPct = 1.0f;
	Real m_minTurnSpeedPct = 0.0f;
	Real m_rawAccelSeconds = 0.0f;
	Real m_rawBrakeSeconds = 0.0f;
	Real m_liftFactor = 0.0f;
	Real m_liftDamagedFactor = 0.0f;
	Real m_maxTurnRate = 0.0f;
	Real m_maxTurnRateDamaged = 0.0f;

	Real m_preferredHeight = 0.0f;
	Real m_preferredHeightDamping = 1.0f;
	Real m_circlingRadius = 0.0f;
	Real m_speedLimitZ = 999999.0f;
	Real m_extra2DFriction = 0.0f;
	Real m_maxThrustAngle = 0.0f;
	LocomotorBehaviorZ m_behaviorZ = Z_NO_Z_MOTIVE_FORCE;
	LocomotorAppearance m_appearance = LOCO_OTHER;
	LocomotorPriority m_movePriority = LOCO_MOVES_MIDDLE;

	Real m_accelPitchLimit = 0.0f;
	Real m_decelPitchLimit = 0.0f;
	Real m_bounceKick = 0.0f;
	Real m_pitchStiffness = 0.1f;
	Real m_rollStiffness = 0.1f;
	Real m_pitchDamping = 0.9f;
	Real m_rollDamping = 0.9f;
	Real m_pitchByZVelCoef = 0.0f;
	Real m_thrustRoll = 0.0f;
	Real m_wobbleRate = 0.0f;
	Real m_minWobble = 0.0f;
	Real m_maxWobble = 0.0f;
	Real m_forwardVelCoef = 0.0f;
	Real m_lateralVelCoef = 0.0f;
	Real m_forwardAccelCoef = 0.0f;
	Real m_lateralAccelCoef = 0.0f;
	Real m_uniformAxialDamping = 1.0f;
	Real m_turnPivotOffset = 0.0f;
	Int m_airborneTargetingHeight = INT_MAX;

	Real m_closeEnoughDist = 1.0f;
	Bool m_isCloseEnoughDist3D = FALSE;
	Real m_ultraAccurateSlideIntoPlaceFactor = 0.0f;
	Real m_seaLevelZSpeed = 0.0f;
	UnsignedInt m_resubmergeDelay = 0;
	Real m_ra3WaterSurfaceOffset = 0.0f;
	Bool m_ra3StandsOnWater = FALSE;
	Bool m_ra3NoMotiveZ = FALSE;	///< BehaviorZ NO_MOTIVE_FORCE itself, not one of those the engine's has no name for
	Bool m_ra3SmoothZ = FALSE;
	Real m_takeOffAndLandingSpeed = 0.0f;
	Real m_takeOffAndLandingEasing = 0.0f;
	std::vector<AsciiString> m_ra3ActiveStatus;
	ModelConditionFlags m_ra3ActiveModelConditions;
	Bool m_ra3ActiveOverWater = FALSE;
	Int m_ra3AirborneTargetingHeight = INT_MIN;
	std::vector<AsciiString> m_ra3LocoForbiddenStatus;
	Real m_ra3ResubmergeDelaySeconds = -1.0f;

	Real m_ra3SeaStepSpeed = 0.0f;
	Real m_ra3SeaStepDelta = 0.0f;
	Real m_ra3SeaStepTime = -1.0f;
	Real m_ra3SeaStepEasing = -1.0f;
	Real m_ra3SeaDamping = 1.0f;
	Real m_ra3SeaMinZ = -1.0e9f;

	Bool m_ra3HasRawVerticalStep = FALSE;
	Bool m_ra3ZeroHeightToo = FALSE;	///< SURFACE_RELATIVE_HEIGHT_ALLOW_ZERO_HEIGHT
	Bool m_ra3WalksAtHeight = FALSE;	///< (SURFACE_RELATIVE_HEIGHT without the AIR surface: the Tengu and the Striker-VX on the ground) RA3Locomotor::ra3WalkStep
	Real m_ra3WalkHeight = 0.0f;		///< and its PreferredHeight
	Real m_ra3RawTakeOffSpeed = 0.0f;
	Real m_ra3RawSlowDownDelta = 0.0f;
	Real m_ra3RawSlowDownTime = 2.0f;
	Real m_ra3RawTakeOffEasing = -1.0f;
	Real m_ra3RawPreferredHeight = 0.0f;
	Real m_ra3RawPreferredHeightDamping = 1.0f;

	Bool m_locomotorWorksWhenDead = FALSE;
	Bool m_ra3LocomotorWorksWhenDead = FALSE;
	Bool m_allowMotiveForceWhileAirborne = FALSE;	///< (the old update's: TRUE for every one with an AIR surface)
	Bool m_ra3AllowMotiveAirborne = FALSE;			///< +372, as the data has it
	Bool m_apply2DFrictionWhenAirborne = FALSE;
	Bool m_downhillOnly = FALSE;
	Bool m_stickToGround = FALSE;
	Bool m_canMoveBackward = FALSE;
	Bool m_ra3CanReverseMove = FALSE;
	Real m_ra3ReverseMoveSpeed = 0.75f;
	Bool m_ra3TurnSlowdown = FALSE;
	Bool m_ra3ClampToPathTangent = FALSE;
	Bool m_ra3ReorientAtStart = FALSE;
	Real m_ra3AttackPathTrailDistance = 0.0f;
	Real m_ra3AttackPathTrailMinScale = 1.0f;
	Real m_ra3AttackPathTrailMaxScale = 1.0f;
	Real m_ra3TakeOffAndLandingSpeed = 0.0f;
	Real m_ra3TakeOffAndLandingSlowDownDelta = 0.0f;
	Real m_ra3TakeOffAndLandingSlowDownTime = 2.0f;
	Real m_ra3TakeOffAndLandingEasing = -1.0f;
	Real m_ra3EasingRaw = -1.0f;
	Real m_ra3CirclingSpeed = 0.0f;
	Real m_ra3FastTurnRadius = 0.0f;
	Real m_ra3SlowTurnRadius = 0.0f;
	Real m_ra3MinRandomTurnRadiusScale = 1.0f;
	Real m_ra3MaxRandomTurnRadiusScale = 1.0f;
	Real m_ra3MaxTurnWithoutReform = 6.28318531f;
	Real m_ra3TurnThresholdHS = 3.14159265f;
	Real m_ra3MinSpeed = 0.0f;
	Real m_ra3AccelerationSeconds = 1.0f;
	Real m_ra3BrakingSeconds = 1.0f;
	Bool m_ra3TurnWhileMoving = TRUE;
	Int m_ra3Appearance = -1;
	Real m_ra3AttackPathStartRunDistance = 0.0f;
	Int m_ra3BehaviorZ = 0;
	Bool m_ra3CanMoveBackward = FALSE;
	Bool m_ra3ReorientIfTurnTooSharp = FALSE;
	Bool m_ra3ClampOrientationToPathTangent = FALSE;
	Real m_ra3TurnTimeSeconds = 1.0f;
	Real m_ra3TurnTimeDamagedSeconds = 0.0f;
	Real m_ra3TurnThreshold = 0.2617994f;
	Real m_ra3TurnPivotOffset = 0.0f;
	Real m_ra3BackingUpSpeed = 0.75f;
	Bool m_ra3BackingUpStopWhenTurning = FALSE;
	Real m_ra3BackingUpDistanceMin = 0.0f;
	Real m_ra3BackingUpDistanceMax = 0.0f;
	Real m_ra3BackingUpAngle = 0.5f;
	Real m_ra3AccDecTrigger = 0.5f;
	Real m_ra3LateralRollFactor = 0.0f;
	Real m_ra3UniformAxialDamping = 1.0f;
	Real m_ra3YawStiffness = 0.0f;	///< YawStiffness (+164)
	Real m_ra3YawDamping = 0.0f;	///< YawDamping (+168)
	Bool m_ra3EnableHighSpeedTurnFlags = FALSE;	///< EnableHighSpeedTurnFlags (+384)
	Bool m_ra3UseTerrainSmoothing = FALSE;
	Real m_ra3WalkDistance = 0.0f;
	Real m_ra3CirclingRadius = 0.0f;
	const SageFXList *m_ra3WaterTransitionFX = nullptr;
	Bool m_hasSuspension = FALSE;
	Real m_maximumWheelExtension = 0.0f;
	Real m_maximumWheelCompression = 0.0f;
	Real m_wheelTurnAngle = 0.0f;

	Real m_wanderWidthFactor = 0.0f;
	Real m_wanderLengthFactor = 1.0f;
	Real m_wanderAboutPointRadius = 0.0f;

	Real m_rudderCorrectionDegree = 0.0f;
	Real m_rudderCorrectionRate = 0.0f;
	Real m_elevatorCorrectionDegree = 0.0f;
	Real m_elevatorCorrectionRate = 0.0f;
	Real m_ra3AeleronCorrectionDegree = 0.0f;
	Real m_ra3AeleronCorrectionRate = 0.0f;
	Bool m_ra3DontNegateDecelPitch = FALSE;
	std::vector<RA3BounceKickTerrainEntry> m_ra3BounceKickTerrainMap;
	Real m_ra3LookAheadMult = 1.0f;
	Real m_ra3AbsoluteMinHeightWorldSpace = -1000.0f;
	Real m_ra3SpeedBasedHeightOffset = 0.0f;
	Real m_ra3PreferredAttackHeight = 0.0f;
	Real m_ra3PreferredHeightPitchingEpsilon = 10.0f;
	Bool m_ra3FloatingZ = FALSE;	///< BehaviorZ FLOATING_Z (9)
	Bool m_ra3BrakeBeforeReorienting = FALSE;
	Bool m_ra3ScalesWalls = FALSE;	///< ScalesWalls (+387)
	Bool m_ra3IgnoreLowSpeedAngleMultiplier = FALSE;
	Bool m_ra3JetNoCircleWhileUsingSpecialPower = FALSE;
	Real m_ra3AttackPathClimbDistance = 0.0f;
	Real m_ra3AttackPathDiveDistanceStart = 0.0f;
	Real m_ra3AttackPathDiveDistanceEnd = 0.0f;
};

//-------------------------------------------------------------------------------------------------
class RA3LocomotorTemplateStore : public SubsystemInterface
{
public:
	RA3LocomotorTemplateStore();
	virtual ~RA3LocomotorTemplateStore() override;

	virtual void init() override { }
	virtual void reset() override { }
	virtual void update() override { }

	const RA3LocomotorTemplate *findLocomotorTemplate( NameKeyType namekey ) const;
	RA3LocomotorTemplate *findLocomotorTemplate( NameKeyType namekey );
	const RA3LocomotorTemplate *findLocomotorTemplate( const char *name ) const;
	RA3LocomotorTemplate *findLocomotorTemplate( const char *name );

	RA3LocomotorTemplate &createOrReplace( const char *name );

	RA3Locomotor *newLocomotor( const RA3LocomotorTemplate *tmpl, Real setSpeed, Real gravityMult ) const;

	Int getTemplateCount() const { return (Int)m_templates.size(); }
	void retireAll();	///< found no more, kept till the end (ThingFactory::retireTemplates: a map with other data)

private:
	void clearAll();

	typedef std::map<NameKeyType, RA3LocomotorTemplate *, std::less<NameKeyType> > TemplateMap;
	TemplateMap m_templates;
	std::vector<RA3LocomotorTemplate *> m_retired;	///< retireAll's
};

extern RA3LocomotorTemplateStore *TheRA3LocomotorTemplateStore;
