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
// RA3LocomotorTemplate.cpp -- Standalone 1:1 RA3 / Uprising LocomotorTemplate
// & RA3LocomotorTemplateStore implementation.
// ---------------------------------------------------------------------------

#include "PreRTS.h"
#include "Common/LogicSwitch.h"

#include "GameLogic/RA3LocomotorTemplate.h"
#include "GameLogic/RA3Locomotor.h"

#include "Common/SageAssetManager.h"
#include "Common/SageBinaryBinder.h"
#include "Common/SageEnums.h"
#include "Common/SageGame.h"
#include "Common/SageObjectImport.h"
#include "Common/SageTokenized.h"
#include "GameClient/RA3FXList/SageFXList.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include "WWMath/DetMath.h"

RA3LocomotorTemplateStore *TheRA3LocomotorTemplateStore = nullptr;

namespace
{

const float kRa3Pi = 3.14159265358979f;

const char *const kRA3LocomotorAppearanceNames[] =
{
	"TWO_LEGS", "FOUR_WHEELS", "HOVER", "HOVER_TANK", "WINGS", "HORDE", "HUGE_TWO_LEGS", "TREADS", "SHIP", "OTHER",
	nullptr
};

const char *const kRA3LocoZNames[] =
{
	"NO_MOTIVE_FORCE", "SEA_LEVEL", "SURFACE_RELATIVE_HEIGHT_ALLOW_ZERO_HEIGHT", "SURFACE_RELATIVE_HEIGHT", "ABSOLUTE_HEIGHT",
	"FIXED_SURFACE_RELATIVE_HEIGHT", "FIXED_ABSOLUTE_HEIGHT", "RELATIVE_TO_GROUND_AND_BUILDINGS", "SMOOTH_RELATIVE_TO_HIGHEST_LAYER",
	"FLOATING_Z", "SCALING_WALLS", "DO_NOT_MODIFY_HEIGHT", "SEA_LEVEL_SMOOTH_Z",
	nullptr
};

bool flagBitSet( const std::vector<uint32_t> &words, int bit )
{
	return bit >= 0 && (size_t)(bit / 32) < words.size() && ((words[bit / 32] >> (bit % 32)) & 1u) != 0;
}

int sageEnumVal( const Sage::EnumName *table, const char *name )
{
	for (; table && table->name; ++table)
	{
		if (strcmp( table->name, name ) == 0)
			return table->value;
	}
	return -1;
}

int indexInList( const char *name, const char *const *list )
{
	if (!name || !list)
		return -1;
	for (int i = 0; list[i] != nullptr; ++i)
	{
		if (_stricmp( name, list[i] ) == 0)
			return i;
	}
	return -1;
}

const Sage::Asset *resolveTypedRef( const Sage::TokenObject &o, const char *field, const char *type, const Sage::ImportOptions &opt )
{
	if (const Sage::Asset *a = o.getRef( field ))
	{
		if (a->typeId == Sage::hash( type ))
			return a;
	}
	if (!opt.find)
		return nullptr;
	const uint32_t id = o.getU32( field );
	return id ? opt.find( type, id ) : nullptr;
}

bool ra3LocoXsdBindOn()
{
	if (GGC_LOGIC_ENV("GGC_RA3_LOCO_XSD_OLD") && GGC_LOGIC_ENV("GGC_RA3_LOCO_XSD_OLD")[0] == '1')
		return false;
	if (Sage::isUprisingData() &&
		((GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD") && GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD")[0] == '1') ||
		 (GGC_LOGIC_ENV("GGC_RAU_LOCOMOTOR_OLD") && GGC_LOGIC_ENV("GGC_RAU_LOCOMOTOR_OLD")[0] == '1')))
		return false;
	return true;
}

} // namespace

//-------------------------------------------------------------------------------------------------
RA3LocomotorTemplate::RA3LocomotorTemplate()
{
}

//-------------------------------------------------------------------------------------------------
RA3LocomotorTemplate::~RA3LocomotorTemplate()
{
}

//-------------------------------------------------------------------------------------------------
Real RA3LocomotorTemplate::getRA3BounceKickTerrainMult( Int terrainClass ) const
{
	for (size_t i = 0; i < m_ra3BounceKickTerrainMap.size(); ++i)
		if (m_ra3BounceKickTerrainMap[i].terrainClass == terrainClass)
			return m_ra3BounceKickTerrainMap[i].multiplier;
	return 1.0f;
}

//-------------------------------------------------------------------------------------------------
/** Ours: the compiled asset's fields into our members (the original uses the asset as it is). Offsets of the template read so far (E1): +8 Surfaces,
	+12 MaxSpeedDamaged, +16 MinSpeed, +20 / +24 TurnTimeSeconds, +52 AccelerationSeconds, +64 BrakingSeconds, +72 PreferredHeight,
	+76 PreferredAttackHeight, +80 PreferredHeightDamping, +88 CirclingRadius, +92 CirclingSpeed, +96 BehaviorZ, +100 Appearance,
	+108 ActiveModelConditions, +112 ActiveObjectStatus, +208 ReverseMoveSpeed, +308 TakeOffAndLandingSpeed, +312 ...SlowDownDelta,
	+316 ...SlowDownTime, +320 EasingPercentage, +336 AbsoluteMinHeightWorldSpace, +340 SpeedBasedHeightOffset, +344 ResubmergeDelay,
	+352 WaterSurfaceHeightOffset, +356 ForbiddenObjectStatus, +364 JetLocomotorData, +371 LocomotorWorksWhenDead, +392 EasingTakeOffAndLanding */
void RA3LocomotorTemplate::initFromAsset( const Sage::Asset &asset, const Sage::ImportOptions &opt,
                                          const char *engineName, const char *waterTransitionFxName )
{
	m_name = AsciiString( engineName ? engineName : "" );
	m_nameKey = TheNameKeyGenerator ? TheNameKeyGenerator->nameToKey( m_name ) : NAMEKEY_INVALID;

	const Sage::TokenObject t = asset.data ? Sage::TokenObject::root( asset ) : Sage::TokenObject();
	auto f = [&]( const char *field ) { return t.getFloat( field ); };
	auto b = [&]( const char *field ) { return t.getBool( field ); };

	const uint32_t surfaces = t.getU32( "Surfaces", 1 );
	const int appearance = t.getInt( "Appearance", 1 );
	const char *app = Sage::enumName( Sage::AppearanceNames, appearance );

	const int deepWaterBit = sageEnumVal( Sage::LocomotorSurfaceNames, "DEEP_WATER" );
	const int waterBit = sageEnumVal( Sage::LocomotorSurfaceNames, "WATER" );
	const int airBit = sageEnumVal( Sage::LocomotorSurfaceNames, "AIR" );
	LocomotorSurfaceTypeMask surfMask = 0;
	for (int bit = 0; bit < 5; ++bit)
	{
		if (((surfaces >> bit) & 1u) != 0 || (bit == 1 && deepWaterBit >= 0 && ((surfaces >> deepWaterBit) & 1u) != 0))
			surfMask |= (1 << bit);
	}
	if (surfMask == 0)
		surfMask = LOCOMOTORSURFACE_GROUND;
	m_surfaces = surfMask;
	m_ra3Surfaces = surfaces;
	m_ra3ScalesWalls = b( "ScalesWalls" ) ? TRUE : FALSE;

	const int behaviorZ = t.getInt( "BehaviorZ" );
	const char *zName = Sage::enumName( Sage::LocoZNames, behaviorZ );
	m_ra3FloatingZ = zName != nullptr && strcmp( zName, "FLOATING_Z" ) == 0;
	const bool air = airBit >= 0 && ((surfaces >> airBit) & 1u) != 0;
	m_isAirSurface = air ? TRUE : FALSE;

	const bool isUprisingAsset = (SageAssetManager::gameForEngineName( m_name.str() ) == Sage::Game::Uprising) || Sage::isUprisingData();
	const bool rauShipSeaLevel = isUprisingAsset && !air && app && strcmp( app, "SHIP" ) == 0 &&
		zName && strcmp( zName, "SURFACE_RELATIVE_HEIGHT" ) == 0 &&
		!(GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD") && GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD")[0] == '1') &&
		!(GGC_LOGIC_ENV("GGC_RAU_UNIT_UNPACK_OLD") && GGC_LOGIC_ENV("GGC_RAU_UNIT_UNPACK_OLD")[0] == '1');
	const bool seaLevel = (zName && (strcmp( zName, "SEA_LEVEL" ) == 0 || strcmp( zName, "SEA_LEVEL_SMOOTH_Z" ) == 0)) || rauShipSeaLevel;

	LocomotorBehaviorZ engineZ = seaLevel ? Z_SEA_LEVEL : Z_NO_Z_MOTIVE_FORCE;
	if (air && zName)
	{
		m_ra3ZeroHeightToo = strcmp( zName, "SURFACE_RELATIVE_HEIGHT_ALLOW_ZERO_HEIGHT" ) == 0;
		if (strcmp( zName, "SURFACE_RELATIVE_HEIGHT" ) == 0 || m_ra3ZeroHeightToo)
			engineZ = Z_SURFACE_RELATIVE_HEIGHT;
		else if (strcmp( zName, "ABSOLUTE_HEIGHT" ) == 0)
			engineZ = Z_ABSOLUTE_HEIGHT;
		else if (strcmp( zName, "FIXED_SURFACE_RELATIVE_HEIGHT" ) == 0)
			engineZ = Z_FIXED_SURFACE_RELATIVE_HEIGHT;
		else if (strcmp( zName, "FIXED_ABSOLUTE_HEIGHT" ) == 0)
			engineZ = Z_FIXED_ABSOLUTE_HEIGHT;
		else if (strcmp( zName, "RELATIVE_TO_GROUND_AND_BUILDINGS" ) == 0)
			engineZ = Z_RELATIVE_TO_GROUND_AND_BUILDINGS;
		else if (strcmp( zName, "SMOOTH_RELATIVE_TO_HIGHEST_LAYER" ) == 0)
			engineZ = Z_SMOOTH_RELATIVE_TO_HIGHEST_LAYER;
	}
	m_behaviorZ = engineZ;
	m_ra3WalksAtHeight = !air && !seaLevel && zName != nullptr && strcmp( zName, "SURFACE_RELATIVE_HEIGHT" ) == 0;
	m_ra3WalkHeight = m_ra3WalksAtHeight ? f( "PreferredHeight" ) : 0.0f;
	m_ra3NoMotiveZ = zName != nullptr && strcmp( zName, "NO_MOTIVE_FORCE" ) == 0;

	LocomotorAppearance engineApp = LOCO_TREADS;
	if (app)
	{
		if (strcmp( app, "TWO_LEGS" ) == 0 || strcmp( app, "HUGE_TWO_LEGS" ) == 0 || strcmp( app, "HORDE" ) == 0)
			engineApp = LOCO_LEGS_TWO;
		else if (strcmp( app, "FOUR_WHEELS" ) == 0)
			engineApp = LOCO_WHEELS_FOUR;
		else if (strcmp( app, "HOVER" ) == 0 || strcmp( app, "HOVER_TANK" ) == 0 || strcmp( app, "SHIP" ) == 0)
			engineApp = LOCO_HOVER;
		else if (strcmp( app, "WINGS" ) == 0)
			engineApp = LOCO_WINGS;
		else if (strcmp( app, "OTHER" ) == 0)
			engineApp = LOCO_OTHER;
	}
	m_appearance = engineApp;

	m_maxSpeedDamagedPct = f( "MaxSpeedDamaged" );
	m_minTurnSpeedPct = f( "MinTurnSpeed" );
	m_rawAccelSeconds = f( "AccelerationSeconds" );
	m_rawBrakeSeconds = f( "BrakingSeconds" );
	m_liftFactor = f( "Lift" );
	m_liftDamagedFactor = f( "LiftDamaged" );

	const float turnTime = f( "TurnTimeSeconds" );
	const float turnTimeDamaged = f( "TurnTimeDamagedSeconds" );
	const bool turnOld = GGC_LOGIC_ENV("GGC_RA3_TURNTIME_OLD") && GGC_LOGIC_ENV("GGC_RA3_TURNTIME_OLD")[0] == '1';
	const bool wholeTurn = !turnOld;
	auto rateOf = [wholeTurn]( float seconds, float fallback ) -> float
	{
		if (seconds <= 0.01f)
			return fallback;
		if (!wholeTurn)
			return 180.0f / seconds;
		const float steps = ceilf( seconds * 15.0f );
		return 360.0f / steps * 15.0f;
	};
	const float turnRate = rateOf( turnTime, 360.0f );
	const float turnRateDamaged = rateOf( turnTimeDamaged, turnRate );
	m_maxTurnRate = SageBinaryBinder::degPerSecToRadPerFrame( turnRate );
	m_maxTurnRateDamaged = SageBinaryBinder::degPerSecToRadPerFrame( turnRateDamaged );
	if (m_maxTurnRateDamaged < 0.0f)
		m_maxTurnRateDamaged = m_maxTurnRate;

	if (!air && zName && strcmp( zName, "SURFACE_RELATIVE_HEIGHT" ) == 0 &&
		((waterBit >= 0 && ((surfaces >> waterBit) & 1u) != 0) ||
		 (deepWaterBit >= 0 && ((surfaces >> deepWaterBit) & 1u) != 0)))
	{
		m_ra3StandsOnWater = TRUE;
	}

	if (seaLevel && f( "PreferredHeight" ) != 0.0f)
		m_preferredHeight = SageBinaryBinder::iniQuantizeNum( f( "PreferredHeight" ) );
	if (seaLevel)
	{
		const float takeOffAndLanding = f( "TakeOffAndLandingSpeed" );
		if (zName && strcmp( zName, "SEA_LEVEL_SMOOTH_Z" ) == 0 && takeOffAndLanding > 0.0f)
			m_seaLevelZSpeed = SageBinaryBinder::velocityToPerFrame( takeOffAndLanding * 15.0f );
		if (t.has( "ResubmergeDelay" ))
		{
			const float delayMs = SageBinaryBinder::iniQuantizeNum( f( "ResubmergeDelay" ) * 1000.0f );
			const UnsignedInt uMs = delayMs > 0.0f ? (UnsignedInt)delayMs : 0u;
			m_resubmergeDelay = (UnsignedInt)ceilf( ConvertDurationFromMsecsToFrames( (Real)uMs ) );
			m_ra3ResubmergeDelaySeconds = f( "ResubmergeDelay" );
		}
		if (f( "WaterSurfaceHeightOffset" ) != 0.0f)
			m_ra3WaterSurfaceOffset = SageBinaryBinder::iniQuantizeNum( f( "WaterSurfaceHeightOffset" ) );
		if (zName && strcmp( zName, "SEA_LEVEL_SMOOTH_Z" ) == 0)
		{
			m_ra3SmoothZ = TRUE;
			m_ra3SeaStepSpeed = t.getFloat( "TakeOffAndLandingSpeed" );
			m_ra3SeaStepDelta = t.getFloat( "TakeOffAndLandingSlowDownDelta" );
			m_ra3SeaStepTime = t.getFloat( "TakeOffAndLandingSlowDownTime", 2.0f );
			if (t.getBool( "EasingTakeOffAndLanding" ))
				m_ra3SeaStepEasing = t.getFloat( "EasingPercentage" );
			m_ra3SeaDamping = t.getFloat( "PreferredHeightDamping", 1.0f );
			m_ra3SeaMinZ = t.getFloat( "AbsoluteMinHeightWorldSpace", -1000.0f );
		}
		const bool seaFrictionOld = GGC_LOGIC_ENV("GGC_RA3_SEA_FRICTION_OLD") && GGC_LOGIC_ENV("GGC_RA3_SEA_FRICTION_OLD")[0] == '1';
		if (!air && !seaFrictionOld)
			m_apply2DFrictionWhenAirborne = TRUE;
	}

	if (air)
	{
		if (f( "PreferredHeight" ) != 0.0f)
			m_preferredHeight = SageBinaryBinder::iniQuantizeNum( f( "PreferredHeight" ) );
		if (f( "PreferredHeightDamping" ) > 0.0f)
			m_preferredHeightDamping = SageBinaryBinder::iniQuantizeNum( f( "PreferredHeightDamping" ) );
		m_allowMotiveForceWhileAirborne = TRUE;
		m_apply2DFrictionWhenAirborne = TRUE;
		if (t.has( "AirborneTargetingHeight" ))
			m_airborneTargetingHeight = t.getInt( "AirborneTargetingHeight" );
		if (f( "CirclingRadius" ) != 0.0f)
			m_circlingRadius = SageBinaryBinder::iniQuantizeNum( f( "CirclingRadius" ) );
		const bool circlingSpeedOld = GGC_LOGIC_ENV("GGC_RA3_CIRCLING_SPEED_OLD") && GGC_LOGIC_ENV("GGC_RA3_CIRCLING_SPEED_OLD")[0] == '1';
		if (f( "CirclingSpeed" ) > 0.0f && !circlingSpeedOld)
			m_ra3CirclingSpeed = SageBinaryBinder::iniQuantizeNum( f( "CirclingSpeed" ) );
		if (f( "AttackPathTrailDistance" ) > 0.0f)
			m_ra3AttackPathTrailDistance = SageBinaryBinder::iniQuantizeNum( f( "AttackPathTrailDistance" ) );
		if (t.has( "AttackPathTrailDistanceMinScale" ))
			m_ra3AttackPathTrailMinScale = SageBinaryBinder::iniQuantizeNum( f( "AttackPathTrailDistanceMinScale" ) );
		if (t.has( "AttackPathTrailDistanceMaxScale" ))
			m_ra3AttackPathTrailMaxScale = SageBinaryBinder::iniQuantizeNum( f( "AttackPathTrailDistanceMaxScale" ) );
		if (f( "TakeOffAndLandingSpeed" ) > 0.0f)
		{
			m_ra3TakeOffAndLandingSpeed = SageBinaryBinder::velocityToPerFrame( f( "TakeOffAndLandingSpeed" ) * 15.0f );
			m_ra3TakeOffAndLandingSlowDownDelta = SageBinaryBinder::iniQuantizeNum( f( "TakeOffAndLandingSlowDownDelta" ) );
			m_ra3TakeOffAndLandingSlowDownTime = SageBinaryBinder::iniQuantizeNum( f( "TakeOffAndLandingSlowDownTime" ) );
			if (b( "EasingTakeOffAndLanding" ))
				m_ra3TakeOffAndLandingEasing = SageBinaryBinder::percentToReal( f( "EasingPercentage" ) );
		}
	}

	const bool hasWaterFx = waterTransitionFxName != nullptr && waterTransitionFxName[0] != '\0';
	if (hasWaterFx && TheSageFXListStore)
		m_ra3WaterTransitionFX = TheSageFXListStore->findFXList( waterTransitionFxName );
	if ((b( "EasingTakeOffAndLanding" ) || (hasWaterFx && air)) && f( "TakeOffAndLandingSpeed" ) > 0.0f && engineZ != Z_SEA_LEVEL)
	{
		m_takeOffAndLandingSpeed = SageBinaryBinder::velocityToPerFrame( f( "TakeOffAndLandingSpeed" ) * 15.0f );
		if (f( "EasingPercentage" ) > 0.0f)
			m_takeOffAndLandingEasing = SageBinaryBinder::percentToReal( f( "EasingPercentage" ) );
		const bool takeOffSlowOld = GGC_LOGIC_ENV("GGC_RA3_TAKEOFF_SLOWDOWN_OLD") && GGC_LOGIC_ENV("GGC_RA3_TAKEOFF_SLOWDOWN_OLD")[0] == '1';
		if (!air && !isUprisingAsset && !takeOffSlowOld)
		{
			m_ra3TakeOffAndLandingSlowDownDelta = SageBinaryBinder::iniQuantizeNum( f( "TakeOffAndLandingSlowDownDelta" ) );
			m_ra3TakeOffAndLandingSlowDownTime = SageBinaryBinder::iniQuantizeNum( f( "TakeOffAndLandingSlowDownTime" ) );
		}
	}
	if (f( "EasingPercentage" ) > 0.0f)
		m_ra3EasingRaw = f( "EasingPercentage" );

	const bool startTurnOld = GGC_LOGIC_ENV("GGC_RA3_STARTTURN_OLD") && GGC_LOGIC_ENV("GGC_RA3_STARTTURN_OLD")[0] == '1';
	if (!startTurnOld && !air && b( "ReorientIfTurnTooSharp" ) && f( "SlowTurnRadius" ) == 0.0f)
		m_ra3ReorientAtStart = TRUE;

	m_ra3FastTurnRadius = f( "FastTurnRadius" );
	m_ra3SlowTurnRadius = f( "SlowTurnRadius" );
	m_ra3MinRandomTurnRadiusScale = t.getFloat( "MinRandomTurnRadiusScale", 1.0f );
	m_ra3MaxRandomTurnRadiusScale = t.getFloat( "MaxRandomTurnRadiusScale", 1.0f );
	m_ra3MaxTurnWithoutReform = t.getFloat( "MaxTurnWithoutReform", 2.0f * kRa3Pi );
	m_ra3TurnThresholdHS = t.getFloat( "TurnThresholdHS", kRa3Pi );
	m_ra3MinSpeed = f( "MinSpeed" );
	m_ra3AccelerationSeconds = t.getFloat( "AccelerationSeconds", 1.0f );
	m_ra3BrakingSeconds = t.getFloat( "BrakingSeconds", 1.0f );
	m_ra3TurnWhileMoving = t.getBool( "TurnWhileMoving", true ) ? TRUE : FALSE;
	if (app)
	{
		const int appIdx = indexInList( app, kRA3LocomotorAppearanceNames );
		if (appIdx >= 0)
			m_ra3Appearance = appIdx;
	}
	const Sage::TokenObject jet = t.object( "JetLocomotorData" );
	if (jet.valid() && jet.has( "AttackPathStartRunDistance" ))
		m_ra3AttackPathStartRunDistance = jet.getFloat( "AttackPathStartRunDistance" );
	if (zName)
	{
		const int zIdx = indexInList( zName, kRA3LocoZNames );
		if (zIdx >= 0)
			m_ra3BehaviorZ = zIdx;
	}
	m_ra3CanMoveBackward = b( "CanMoveBackward" ) ? TRUE : FALSE;
	m_ra3ReorientIfTurnTooSharp = b( "ReorientIfTurnTooSharp" ) ? TRUE : FALSE;
	m_ra3ClampOrientationToPathTangent = b( "ClampOrientationToPathTangent" ) ? TRUE : FALSE;
	m_ra3TurnTimeSeconds = t.getFloat( "TurnTimeSeconds", 1.0f );
	m_ra3TurnTimeDamagedSeconds = t.getFloat( "TurnTimeDamagedSeconds", 0.0f );
	m_ra3TurnThreshold = t.getFloat( "TurnThreshold", kRa3Pi / 12.0f );
	m_ra3TurnPivotOffset = f( "TurnPivotOffset" );
	m_ra3BackingUpSpeed = t.getFloat( "BackingUpSpeed", 0.75f );
	m_ra3BackingUpStopWhenTurning = b( "BackingUpStopWhenTurning" ) ? TRUE : FALSE;
	m_ra3BackingUpDistanceMin = f( "BackingUpDistanceMin" );
	m_ra3BackingUpDistanceMax = f( "BackingUpDistanceMax" );
	m_ra3BackingUpAngle = t.getFloat( "BackingUpAngle", 0.5f );
	m_ra3AccDecTrigger = t.getFloat( "AccDecTrigger", 0.5f );
	m_ra3WalkDistance = f( "WalkDistance" );
	m_ra3CirclingRadius = f( "CirclingRadius" );
	m_ra3LateralRollFactor = t.getFloat( "LateralVelocityRollFactor", 0.0f );
	m_ra3UniformAxialDamping = t.getFloat( "UniformAxialDamping", 1.0f );
	m_ra3YawStiffness = t.getFloat( "YawStiffness", 0.0f );
	m_ra3YawDamping = t.getFloat( "YawDamping", 0.0f );
	m_ra3EnableHighSpeedTurnFlags = t.getBool( "EnableHighSpeedTurnFlags" ) ? TRUE : FALSE;
	m_ra3AllowMotiveAirborne = b( "AllowMotiveForceWhileAirborne" ) ? TRUE : FALSE;
	m_ra3HasRawVerticalStep = TRUE;
	m_ra3RawTakeOffSpeed = f( "TakeOffAndLandingSpeed" );
	m_ra3RawSlowDownDelta = f( "TakeOffAndLandingSlowDownDelta" );
	m_ra3RawSlowDownTime = t.getFloat( "TakeOffAndLandingSlowDownTime", 2.0f );
	m_ra3RawTakeOffEasing = b( "EasingTakeOffAndLanding" ) ? f( "EasingPercentage" ) : -1.0f;
	m_ra3RawPreferredHeight = f( "PreferredHeight" );
	m_ra3RawPreferredHeightDamping = t.getFloat( "PreferredHeightDamping", 1.0f );

	const bool shipTurnOld = GGC_LOGIC_ENV("GGC_RA3_SHIP_TURN_OLD") && GGC_LOGIC_ENV("GGC_RA3_SHIP_TURN_OLD")[0] == '1';
	if (!air && engineApp == LOCO_HOVER && !shipTurnOld)
	{
		m_ra3TurnSlowdown = TRUE;
		if (b( "ClampOrientationToPathTangent" ))
			m_ra3ClampToPathTangent = TRUE;
	}
	m_accelPitchLimit = SageBinaryBinder::degToRad( f( "AccelPitchLimit" ) * 180.0f / kRa3Pi );
	m_pitchStiffness = SageBinaryBinder::iniQuantizeNum( f( "PitchStiffness" ) );
	m_rollStiffness = SageBinaryBinder::iniQuantizeNum( f( "RollStiffness" ) );
	m_pitchDamping = SageBinaryBinder::iniQuantizeNum( f( "PitchDamping" ) );
	m_rollDamping = SageBinaryBinder::iniQuantizeNum( f( "RollDamping" ) );
	m_forwardAccelCoef = SageBinaryBinder::iniQuantizeNum( f( "ForwardAccelerationPitchFactor" ) );
	m_lateralAccelCoef = SageBinaryBinder::iniQuantizeNum( f( "LateralAccelerationRollFactor" ) );
	m_turnPivotOffset = SageBinaryBinder::iniQuantizeNum( std::max( -1.0f, std::min( 1.0f, f( "TurnPivotOffset" ) ) ) );
	m_hasSuspension = b( "HasSuspension" ) ? TRUE : FALSE;
	if (b( "UseTerrainSmoothing" ))
		m_ra3UseTerrainSmoothing = TRUE;
	m_canMoveBackward = b( "CanMoveBackward" ) ? TRUE : FALSE;
	if (b( "LocomotorWorksWhenDead" ))
		m_ra3LocomotorWorksWhenDead = TRUE;
	if (b( "CanReverseMove" ))
	{
		m_ra3CanReverseMove = TRUE;
		m_ra3ReverseMoveSpeed = SageBinaryBinder::percentToReal( t.getFloat( "ReverseMoveSpeed", 0.75f ) );
	}

	{
		const std::vector<uint32_t> stWords = t.getFlags( "ActiveObjectStatus", Sage::ObjectStatusWords );
		std::vector<AsciiString> activeSt;
		for (const Sage::EnumName *e = Sage::ObjectStatusNames; e->name; ++e)
		{
			if (flagBitSet( stWords, e->value ) && strcmp( e->name, "SUBMERGED" ) != 0 && strcmp( e->name, "SURFACED" ) != 0)
				activeSt.push_back( AsciiString( e->name ) );
		}
		if (!activeSt.empty())
			m_ra3ActiveStatus = std::move( activeSt );

		const std::vector<uint32_t> mcWords = t.getFlags( "ActiveModelConditions", Sage::ModelConditionWords );
		ModelConditionFlags mcFlags;
		bool hadOverWater = false;
		for (const Sage::EnumName *e = Sage::ModelConditionNames; e->name; ++e)
		{
			if (!flagBitSet( mcWords, e->value ))
				continue;
			if (opt.knowsModelCondition && !opt.knowsModelCondition( e->name ))
				continue;
			if (strcmp( e->name, "OVER_WATER" ) == 0)
			{
				hadOverWater = true;
				continue;
			}
			const Int bit = ModelConditionFlags::getSingleBitFromName( e->name );
			if (bit >= 0)
				mcFlags.set( bit, TRUE );
		}
		if (mcFlags.any())
			m_ra3ActiveModelConditions = mcFlags;
		if (hadOverWater)
			m_ra3ActiveOverWater = TRUE;
	}

	if (t.has( "AirborneTargetingHeight" ))
		m_ra3AirborneTargetingHeight = t.getInt( "AirborneTargetingHeight" );
	{
		const std::vector<uint32_t> forbWords = t.getFlags( "ForbiddenObjectStatus", Sage::ObjectStatusWords );
		std::vector<AsciiString> forbSt;
		for (const Sage::EnumName *e = Sage::ObjectStatusNames; e->name; ++e)
		{
			if (flagBitSet( forbWords, e->value ))
				forbSt.push_back( AsciiString( e->name ) );
		}
		if (!forbSt.empty())
			m_ra3LocoForbiddenStatus = std::move( forbSt );
	}

	if (ra3LocoXsdBindOn())
	{
		const float accelPitchDeg = t.getFloat( "AccelPitchLimit" ) * 180.0f / kRa3Pi;
		if (accelPitchDeg != 0.0f)
			m_decelPitchLimit = SageBinaryBinder::degToRad( accelPitchDeg );
		if (t.getBool( "DontNegateDeceleratePitchFactor" ))
			m_ra3DontNegateDecelPitch = TRUE;
		const float bounceDeg = t.getFloat( "BounceKick" ) * 180.0f / kRa3Pi;
		if (bounceDeg != 0.0f)
			m_bounceKick = SageBinaryBinder::degPerSecToRadPerFrame( bounceDeg );
		if (t.getFloat( "PitchByZVelCoef" ) != 0.0f)
			m_pitchByZVelCoef = t.getFloat( "PitchByZVelCoef" );
		if (t.getFloat( "ForwardVelocityPitchFactor" ) != 0.0f)
			m_forwardVelCoef = t.getFloat( "ForwardVelocityPitchFactor" );
		const float wheelTurnDeg = t.getFloat( "WheelTurnAngle" ) * 180.0f / kRa3Pi;
		if (wheelTurnDeg != 0.0f)
			m_wheelTurnAngle = SageBinaryBinder::degToRad( wheelTurnDeg );
		if (t.getFloat( "MaximumWheelExtension" ) != 0.0f)
			m_maximumWheelExtension = t.getFloat( "MaximumWheelExtension" );
		if (t.getFloat( "MaximumWheelCompression" ) != 0.0f)
			m_maximumWheelCompression = t.getFloat( "MaximumWheelCompression" );
		if (t.getFloat( "RudderCorrectionDegree" ) != 0.0f)
			m_rudderCorrectionDegree = t.getFloat( "RudderCorrectionDegree" );
		if (t.getFloat( "RudderCorrectionRate" ) != 0.0f)
			m_rudderCorrectionRate = t.getFloat( "RudderCorrectionRate" );
		if (t.getFloat( "ElevatorCorrectionDegree" ) != 0.0f)
			m_elevatorCorrectionDegree = t.getFloat( "ElevatorCorrectionDegree" );
		if (t.getFloat( "ElevatorCorrectionRate" ) != 0.0f)
			m_elevatorCorrectionRate = t.getFloat( "ElevatorCorrectionRate" );
		if (t.getFloat( "AeleronCorrectionDegree" ) != 0.0f)
			m_ra3AeleronCorrectionDegree = t.getFloat( "AeleronCorrectionDegree" );
		if (t.getFloat( "AeleronCorrectionRate" ) != 0.0f)
			m_ra3AeleronCorrectionRate = t.getFloat( "AeleronCorrectionRate" );
		if (const Sage::Asset *bktm = resolveTypedRef( t, "BounceKickTerrainMap", "BounceKickTerrainMapping", opt ))
		{
			if (bktm->data && bktm->size >= 12)
			{
				const uint32_t cnt = bktm->u32( 4 );
				const uint32_t off = bktm->u32( 8 );
				if (cnt > 0 && (uint64_t)off + (uint64_t)cnt * 8 <= bktm->size)
				{
					m_ra3BounceKickTerrainMap.clear();
					for (uint32_t i = 0; i < cnt; ++i)
					{
						RA3BounceKickTerrainEntry entry;
						entry.terrainClass = (Int)(int32_t)bktm->u32( off + i * 8 );
						float mult = 1.0f;
						memcpy( &mult, bktm->data + off + i * 8 + 4, 4 );
						entry.multiplier = mult;
						m_ra3BounceKickTerrainMap.push_back( entry );
					}
				}
			}
		}
		m_ra3LookAheadMult = t.getFloat( "LookAheadMult", 1.0f );
		m_ra3AbsoluteMinHeightWorldSpace = t.getFloat( "AbsoluteMinHeightWorldSpace", -1000.0f );
		if (t.getFloat( "SpeedBasedHeightOffset" ) != 0.0f)
			m_ra3SpeedBasedHeightOffset = t.getFloat( "SpeedBasedHeightOffset" );
		if (t.getFloat( "PreferredAttackHeight" ) != 0.0f)
			m_ra3PreferredAttackHeight = t.getFloat( "PreferredAttackHeight" );
		if (t.getFloat( "PreferredHeightPitchingEpsilon", 10.0f ) != 10.0f)
			m_ra3PreferredHeightPitchingEpsilon = t.getFloat( "PreferredHeightPitchingEpsilon", 10.0f );
		if (t.getBool( "BrakeBeforeReorienting" ))
			m_ra3BrakeBeforeReorienting = TRUE;
		if (t.has( "IgnoreLowSpeedAngleMultiplier" ) && t.getBool( "IgnoreLowSpeedAngleMultiplier" ))
			m_ra3IgnoreLowSpeedAngleMultiplier = TRUE;
		if (jet.valid())
		{
			const std::vector<uint32_t> opts = jet.getFlags( "Options", 1 );
			if (!opts.empty() && (opts[0] & 1u) != 0)
				m_ra3JetNoCircleWhileUsingSpecialPower = TRUE;
			if (jet.getFloat( "AttackPathClimbDistance" ) != 0.0f)
				m_ra3AttackPathClimbDistance = jet.getFloat( "AttackPathClimbDistance" );
			if (jet.getFloat( "AttackPathDiveDistanceStart" ) != 0.0f)
				m_ra3AttackPathDiveDistanceStart = jet.getFloat( "AttackPathDiveDistanceStart" );
			if (jet.getFloat( "AttackPathDiveDistanceEnd" ) != 0.0f)
				m_ra3AttackPathDiveDistanceEnd = jet.getFloat( "AttackPathDiveDistanceEnd" );
		}
	}

#if RTS_GENERALS
	if (m_decelPitchLimit == 0.0f)
		m_decelPitchLimit = m_accelPitchLimit;
#endif
}

//-------------------------------------------------------------------------------------------------
RA3LocomotorTemplateStore::RA3LocomotorTemplateStore()
{
}

//-------------------------------------------------------------------------------------------------
RA3LocomotorTemplateStore::~RA3LocomotorTemplateStore()
{
	clearAll();
}

//-------------------------------------------------------------------------------------------------
void RA3LocomotorTemplateStore::clearAll()
{
	for (TemplateMap::iterator it = m_templates.begin(); it != m_templates.end(); ++it)
		deleteInstance( it->second );
	m_templates.clear();
	for (RA3LocomotorTemplate *retired : m_retired)
		deleteInstance( retired );
	m_retired.clear();
}

//-------------------------------------------------------------------------------------------------
void RA3LocomotorTemplateStore::retireAll()
{
	for (TemplateMap::iterator it = m_templates.begin(); it != m_templates.end(); ++it)
		m_retired.push_back( it->second );
	m_templates.clear();
}

//-------------------------------------------------------------------------------------------------
const RA3LocomotorTemplate *RA3LocomotorTemplateStore::findLocomotorTemplate( NameKeyType namekey ) const
{
	if (namekey == NAMEKEY_INVALID)
		return nullptr;
	TemplateMap::const_iterator it = m_templates.find( namekey );
	return it != m_templates.end() ? it->second : nullptr;
}

//-------------------------------------------------------------------------------------------------
RA3LocomotorTemplate *RA3LocomotorTemplateStore::findLocomotorTemplate( NameKeyType namekey )
{
	if (namekey == NAMEKEY_INVALID)
		return nullptr;
	TemplateMap::iterator it = m_templates.find( namekey );
	return it != m_templates.end() ? it->second : nullptr;
}

//-------------------------------------------------------------------------------------------------
const RA3LocomotorTemplate *RA3LocomotorTemplateStore::findLocomotorTemplate( const char *name ) const
{
	if (!name || !name[0] || !TheNameKeyGenerator)
		return nullptr;
	return findLocomotorTemplate( TheNameKeyGenerator->nameToKey( name ) );
}

//-------------------------------------------------------------------------------------------------
RA3LocomotorTemplate *RA3LocomotorTemplateStore::findLocomotorTemplate( const char *name )
{
	if (!name || !name[0] || !TheNameKeyGenerator)
		return nullptr;
	return findLocomotorTemplate( TheNameKeyGenerator->nameToKey( name ) );
}

//-------------------------------------------------------------------------------------------------
/// Ours: our table by name (the original refers to the asset itself)
RA3LocomotorTemplate &RA3LocomotorTemplateStore::createOrReplace( const char *name )
{
	const NameKeyType key = TheNameKeyGenerator->nameToKey( name );
	RA3LocomotorTemplate *existing = findLocomotorTemplate( key );
	if (existing)
		return *existing;
	RA3LocomotorTemplate *created = newInstance( RA3LocomotorTemplate )();
	created->m_name = AsciiString( name );
	created->m_nameKey = key;
	m_templates[key] = created;
	return *created;
}

//-------------------------------------------------------------------------------------------------
RA3Locomotor *RA3LocomotorTemplateStore::newLocomotor( const RA3LocomotorTemplate *tmpl, Real setSpeed, Real gravityMult ) const
{
	return tmpl ? newInstance( RA3Locomotor )( tmpl, setSpeed, gravityMult ) : nullptr;
}
