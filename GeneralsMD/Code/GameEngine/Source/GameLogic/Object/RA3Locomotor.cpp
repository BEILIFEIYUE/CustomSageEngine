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
// RA3Locomotor.cpp -- Standalone 1:1 RA3 / Uprising runtime Locomotor.
// ---------------------------------------------------------------------------

#include "PreRTS.h"
#include "Common/LogicSwitch.h"

#include "GameLogic/RA3Locomotor.h"

#include "Common/SageAssetManager.h"
#include "Common/SageBinaryBinder.h"
#include "Common/SageGame.h"
#include "Common/SageObjectImport.h"
#include "Common/SageSettings/SageUnitAISettings.h"
#include "Common/TerrainTypes.h"
#include "Common/ThingTemplate.h"
#include "Common/UnitTrace.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameClient/RA3FXList/SageFXList.h"
#include "GameClient/TerrainVisual.h"
#include "GameLogic/AI.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/LogicRandomValue.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/SageAttributeModifierPool.h"
#include "GameLogic/Module/RA3JetAIUpdate.h"
#include "GameLogic/Module/RA3PhysicsBehavior.h"
#include "GameLogic/Module/RA3SpecialAbilityUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3Mover.h"
#include "GameLogic/SageFsm.h"
#include "GameLogic/TerrainLogic.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include "WWMath/DetMath.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"

namespace
{

const Real kBignum = 99999.0f;
const Real kDonutTimeDelaySeconds = 2.5f;
const Real kDonutDistance = 4.0f * PATHFIND_CELL_SIZE_F;
const Real kMaxBrakingFactor = 5.0f;

#if USE_RETAIL_PHYSICS_FORWARD_SPEED_AVERAGE()
constexpr const Real kDiagonalCompensation2D = 1.17157288f;
#endif


inline Bool isNearlyZero( Real a )
{
	const Real kTinyEpsilon = 0.001f;
	return fabs( a ) < kTinyEpsilon;
}




Bool ra3LocoNoDraws()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_LOCO_DRAWS_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

Bool ra3WingsRadiusOn( const RA3Locomotor *loco )
{
	const Bool old = GGC_LOGIC_ENV("GGC_RA3_WINGS_RADIUS_OLD") && GGC_LOGIC_ENV("GGC_RA3_WINGS_RADIUS_OLD")[0] == '1';
	return !old && TheGlobalData->m_ra3Only && loco->getAppearance() == LOCO_WINGS &&
	       loco->getLocomotorTemplate()->getRA3FastTurnRadius() > 0.0f;
}

Bool ra3KirovKinematicZOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_KIROV_KINEMATIC_Z_OLD");
	return (TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
	        !(v != nullptr && v[0] == '1')) ? TRUE : FALSE;
}

Bool ra3TakeoffKeepsFacing( Object *obj, const Coord3D &goalPos )
{
	if (!RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	const RA3JetAIUpdate *jet = RA3JetAIUpdate::of( obj );
	if (jet == nullptr || !jet->friend_ra3TakingOff())
		return FALSE;
	const Real dx = goalPos.x - obj->getPosition()->x, dy = goalPos.y - obj->getPosition()->y;
	if (dx * dx + dy * dy > 1.0f)
		return FALSE;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_TAKEOFF_FACE_OLD");
	if (old != nullptr && old[0] == '1')
		return FALSE;
	static const Bool log = getenv("GGC_RA3_TAKEOFF_FACE_LOG") && getenv("GGC_RA3_TAKEOFF_FACE_LOG")[0] == '1';
	if (log)
		fprintf( stderr, "[takeoffface] frame %u id %u %s facing %.4f kept at z %.2f (goal %.2f %.2f %.2f)\n",
			TheGameLogic->getFrame(), (unsigned)obj->getID(), obj->getTemplate()->getName().str(),
			obj->getOrientation(), obj->getPosition()->z, goalPos.x, goalPos.y, goalPos.z );
	return TRUE;
}

Bool ra3LocoStopSpeedZeroOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_LOCO_STOP_SPEED_ZERO_OLD");
	return TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

Real ra3MatchTargetsSpeed( const Object *obj, Real top )
{
	const Bool off = GGC_LOGIC_ENV("GGC_RA3_ATTACK_FIREMOVE_OFF") && GGC_LOGIC_ENV("GGC_RA3_ATTACK_FIREMOVE_OFF")[0] == '1';
	static const Int matchSpeed = RA3WeaponStatuses::statusIndex( "MATCH_TARGETS_SPEED" );
	if (off || matchSpeed < 0 || !RA3WeaponStatuses::isOn( obj, matchSpeed ) || obj->isEffectivelyDead())
		return top;
	const AIUpdateInterface *ai = obj->getAI();
	const Object *target = ai ? ai->getCurrentVictim() : nullptr;
	const RA3AIUpdateInterface *targetAI = RA3AIUpdateInterface::of( target );
	const RA3Mover *targetMover = targetAI ? targetAI->getRA3Mover() : nullptr;
	if (targetMover == nullptr)
		return top;
	const Real tgtSpeed = targetMover->getLoco().speed;
	return tgtSpeed >= top ? top : tgtSpeed;
}


Bool ra3CircleJoinOn( const Object *obj )
{
	return RA3Mover::wingsOn( obj ) && !(GGC_LOGIC_ENV("GGC_RA3_CIRCLE_JOIN_OLD") && GGC_LOGIC_ENV("GGC_RA3_CIRCLE_JOIN_OLD")[0] == '1');
}

} // namespace

//-------------------------------------------------------------------------------------------------
void RA3Locomotor::computeDerivedKinematics()
{
	const float speed = (float)m_setSpeed;
	const float gravityMult = (float)m_gravityMult;
	const float damagedPct = (float)m_template->m_maxSpeedDamagedPct;
	const float accelS = (float)m_template->m_rawAccelSeconds;
	const float brakeS = (float)m_template->m_rawBrakeSeconds;

	const float accel = speed / (accelS > 0.05f ? accelS : 0.05f);
	float brake = speed / (brakeS > 0.05f ? brakeS : 0.05f);
	const bool move14Old = GGC_LOGIC_ENV("GGC_RA3_MOVE14_OLD") && GGC_LOGIC_ENV("GGC_RA3_MOVE14_OLD")[0] == '1';
	if (!move14Old)
	{
		const float steps = ceilf( brakeS * 15.0f );
		brake = steps >= 1.0f ? speed * 15.0f / steps : 0.0f;
	}

	m_baseMaxSpeed = SageBinaryBinder::velocityToPerFrame( speed );
	m_baseMaxSpeedDamaged = SageBinaryBinder::velocityToPerFrame( speed * (damagedPct > 0.0f ? damagedPct : 1.0f) );
	m_baseAcceleration = SageBinaryBinder::accelToPerFrameSq( accel );
	m_baseAccelerationDamaged = SageBinaryBinder::accelToPerFrameSq( accel );
	m_baseBraking = brake > 0.0f ? SageBinaryBinder::accelToPerFrameSq( brake ) : kBignum;
	m_baseMinTurnSpeed = SageBinaryBinder::velocityToPerFrame( speed * (float)m_template->m_minTurnSpeedPct );
	m_baseMinSpeed = 0.0f;
	m_baseLift = 0.0f;
	m_baseLiftDamaged = 0.0f;

	if (m_template->m_isAirSurface)
	{
		const float kRa3Gravity = 64.0f * gravityMult;
		const float lift = (float)m_template->m_liftFactor;
		const float liftDamaged = (float)m_template->m_liftDamagedFactor;
		m_baseLift = SageBinaryBinder::accelToPerFrameSq( lift * kRa3Gravity );
		m_baseLiftDamaged = SageBinaryBinder::accelToPerFrameSq( (liftDamaged > 0.0f ? liftDamaged : lift) * kRa3Gravity );
		if (m_template->m_ra3MinSpeed > 0.0f)
			m_baseMinSpeed = SageBinaryBinder::velocityToPerFrame( speed * std::min( (float)m_template->m_ra3MinSpeed, 1.0f ) );
	}

	if (m_baseMaxSpeedDamaged < 0.0f)
		m_baseMaxSpeedDamaged = m_baseMaxSpeed;
	if (m_baseAccelerationDamaged < 0.0f)
		m_baseAccelerationDamaged = m_baseAcceleration;
	if (m_baseLiftDamaged < 0.0f)
		m_baseLiftDamaged = m_baseLift;

	if (m_template->m_appearance == LOCO_WINGS)
	{
		if (m_baseMinSpeed <= 0.0f)
			m_baseMinSpeed = 0.01f;
		if (m_baseMinTurnSpeed <= 0.0f)
			m_baseMinTurnSpeed = 0.01f;
	}
	else if (m_template->m_appearance == LOCO_THRUST)
	{
		if (m_baseMaxSpeed <= 0.0f)
			m_baseMaxSpeed = 0.01f;
		if (m_baseMaxSpeedDamaged <= 0.0f)
			m_baseMaxSpeedDamaged = 0.01f;
		if (m_baseMinSpeed <= 0.0f)
			m_baseMinSpeed = 0.01f;
	}

#if USE_RETAIL_PHYSICS_FORWARD_SPEED_AVERAGE()
	m_speedScale = (m_template->m_appearance == LOCO_THRUST) ? 1.0f : kDiagonalCompensation2D;
#endif
}

//-------------------------------------------------------------------------------------------------
Real RA3Locomotor::scaleSpeed( Real speed ) const
{
#if USE_RETAIL_PHYSICS_FORWARD_SPEED_AVERAGE()
	return speed * m_speedScale;
#else
	return speed;
#endif
}

//-------------------------------------------------------------------------------------------------
RA3Locomotor::RA3Locomotor( const RA3LocomotorTemplate *tmpl, Real setSpeed, Real gravityMult )
	: m_template( tmpl ),
	  m_setSpeed( setSpeed ),
	  m_gravityMult( gravityMult )
{
	m_maintainPos.zero();
	m_ra3HoldCentre.zero();
	m_brakingFactor = 1.0f;
	m_maxLift = kBignum;
	m_maxSpeed = kBignum;
	m_speedMultiplier = 1.0f;
	m_ra3SpeedCap = -1.0f;
	m_maxAccel = kBignum;
	m_maxBraking = kBignum;
	m_maxTurnRate = kBignum;
	m_flags = 0;
	m_closeEnoughDist = m_template->m_closeEnoughDist;
	setFlag( IS_CLOSE_ENOUGH_DIST_3D, m_template->m_isCloseEnoughDist3D );
#ifdef CIRCLE_FOR_LANDING
	m_circleThresh = 0.0f;
#endif
	m_preferredHeight = m_template->m_preferredHeight;
	m_preferredHeightDamping = m_template->m_preferredHeightDamping;

	computeDerivedKinematics();

	if (ra3LocoNoDraws())
	{
		m_angleOffset = 0.0f;
		m_offsetIncrement = (PI / 40.0f) * (1.0f / m_template->m_wanderLengthFactor);
	}
	else
	{
		m_angleOffset = GameLogicRandomValueReal( -PI / 6.0f, PI / 6.0f );
		m_offsetIncrement = (PI / 40.0f) * (GameLogicRandomValueReal( 0.8f, 1.2f ) / m_template->m_wanderLengthFactor);
		setFlag( OFFSET_INCREASING, GameLogicRandomValue( 0, 1 ) );
	}
	m_donutTimer = (TheGameLogic ? TheGameLogic->getFrame() : 0u) + (UnsignedInt)(kDonutTimeDelaySeconds * LOGICFRAMES_PER_SECOND);
	m_ra3WaterSide = -1;
}

//-------------------------------------------------------------------------------------------------
RA3Locomotor::RA3Locomotor( const RA3Locomotor &that )
{
	m_maintainPos = that.m_maintainPos;
	m_template = that.m_template;
	m_setSpeed = that.m_setSpeed;
	m_gravityMult = that.m_gravityMult;
	computeDerivedKinematics();
	m_brakingFactor = that.m_brakingFactor;
	m_maxLift = that.m_maxLift;
	m_maxSpeed = that.m_maxSpeed;
	m_speedMultiplier = that.m_speedMultiplier;
	m_ra3SpeedCap = that.m_ra3SpeedCap;
	m_ra3SpeedFrom = that.m_ra3SpeedFrom;
	m_maxAccel = that.m_maxAccel;
	m_maxBraking = that.m_maxBraking;
	m_maxTurnRate = that.m_maxTurnRate;
	m_flags = that.m_flags;
	m_closeEnoughDist = that.m_closeEnoughDist;
#ifdef CIRCLE_FOR_LANDING
	m_circleThresh = that.m_circleThresh;
#endif
	m_preferredHeight = that.m_preferredHeight;
	m_preferredHeightDamping = that.m_preferredHeightDamping;
	m_angleOffset = that.m_angleOffset;
	m_offsetIncrement = that.m_offsetIncrement;
	m_donutTimer = that.m_donutTimer;
	m_ra3WaterSide = that.m_ra3WaterSide;
	m_ra3ResubmergeUntil = that.m_ra3ResubmergeUntil;
	m_ra3SpeedHeightOffset = that.m_ra3SpeedHeightOffset;
	m_ra3AttackHeightState = that.m_ra3AttackHeightState;
}

//-------------------------------------------------------------------------------------------------
RA3Locomotor &RA3Locomotor::operator=( const RA3Locomotor &that )
{
	if (this != &that)
	{
		m_template = that.m_template;
		m_setSpeed = that.m_setSpeed;
		m_gravityMult = that.m_gravityMult;
		computeDerivedKinematics();
		m_brakingFactor = that.m_brakingFactor;
		m_maxLift = that.m_maxLift;
		m_maxSpeed = that.m_maxSpeed;
		m_speedMultiplier = that.m_speedMultiplier;
		m_ra3SpeedCap = that.m_ra3SpeedCap;
		m_ra3SpeedFrom = that.m_ra3SpeedFrom;
		m_maxAccel = that.m_maxAccel;
		m_maxBraking = that.m_maxBraking;
		m_maxTurnRate = that.m_maxTurnRate;
		m_flags = that.m_flags;
		m_closeEnoughDist = that.m_closeEnoughDist;
#ifdef CIRCLE_FOR_LANDING
		m_circleThresh = that.m_circleThresh;
#endif
		m_preferredHeight = that.m_preferredHeight;
		m_preferredHeightDamping = that.m_preferredHeightDamping;
		m_ra3WaterSide = that.m_ra3WaterSide;
		m_ra3ResubmergeUntil = that.m_ra3ResubmergeUntil;
		m_ra3SpeedHeightOffset = that.m_ra3SpeedHeightOffset;
		m_ra3AttackHeightState = that.m_ra3AttackHeightState;
	}
	return *this;
}

//-------------------------------------------------------------------------------------------------
RA3Locomotor::~RA3Locomotor()
{
	ra3HoldLeave();
}

//-------------------------------------------------------------------------------------------------
void RA3Locomotor::crc( Xfer * /*xfer*/ )
{
	// Empty, matching retail Locomotor::crc so Object::crc remains unchanged.
}

//-------------------------------------------------------------------------------------------------
void RA3Locomotor::xfer( Xfer *xfer )
{
	const XferVersion currentVersion = 2;	// 2: the height it goes over from
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	xfer->xferUnsignedInt( &m_donutTimer );
	xfer->xferCoord3D( &m_maintainPos );
	xfer->xferReal( &m_brakingFactor );
	xfer->xferReal( &m_maxLift );
	xfer->xferReal( &m_maxSpeed );
	xfer->xferReal( &m_maxAccel );
	xfer->xferReal( &m_maxBraking );
	xfer->xferReal( &m_maxTurnRate );
	xfer->xferReal( &m_closeEnoughDist );
	xfer->xferUnsignedInt( &m_flags );
	xfer->xferReal( &m_preferredHeight );
	xfer->xferReal( &m_preferredHeightDamping );
	xfer->xferReal( &m_angleOffset );
	xfer->xferReal( &m_offsetIncrement );
	xfer->xferUnsignedInt( &m_ra3ResubmergeUntil );
	if (version >= 2)
	{
		xfer->xferReal( &m_ra3BlendFrom );
		xfer->xferReal( &m_ra3BlendNow );
		xfer->xferReal( &m_ra3BlendFrames );
	}
}

//-------------------------------------------------------------------------------------------------
void RA3Locomotor::loadPostProcess()
{
}

//-------------------------------------------------------------------------------------------------
Bool RA3Locomotor::ra3LocoXsdOn( const Object *obj )
{
	if (!RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	if (GGC_LOGIC_ENV("GGC_RA3_LOCO_XSD_OLD") && GGC_LOGIC_ENV("GGC_RA3_LOCO_XSD_OLD")[0] == '1')
		return FALSE;
	const Bool isRau = (obj != nullptr && obj->getTemplate() != nullptr)
		? (SageAssetManager::gameForEngineName( obj->getTemplate()->getName().str() ) == Sage::Game::Uprising)
		: Sage::isUprisingData();
	if (isRau &&
		((GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD") && GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD")[0] == '1') ||
		 (GGC_LOGIC_ENV("GGC_RAU_LOCOMOTOR_OLD") && GGC_LOGIC_ENV("GGC_RAU_LOCOMOTOR_OLD")[0] == '1')))
		return FALSE;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Real RA3Locomotor::getRA3BounceKickTerrainMult( const Coord3D *pos ) const
{
	if (pos == nullptr || m_template->m_ra3BounceKickTerrainMap.empty() || TheTerrainVisual == nullptr)
		return 1.0f;
	TerrainType *tile = TheTerrainVisual->getTerrainTile( pos->x, pos->y );
	if (tile == nullptr)
		return 1.0f;
	Int ra3Cls = 0;
	switch (tile->getClass())
	{
	case TERRAIN_DIRT: ra3Cls = 2; break;
	case TERRAIN_CLIFF: ra3Cls = 3; break;
	case TERRAIN_GRASS:
	case TERRAIN_COBBLESTONE_GRASS:
	case TERRAIN_ACCENT_GRASS:
	case TERRAIN_FIELD: ra3Cls = 4; break;
	case TERRAIN_ROCK:
	case TERRAIN_ACCENT_ROCK:
	case TERRAIN_RUGGED_MOUNTAIN: ra3Cls = 5; break;
	case TERRAIN_ASPHALT:
	case TERRAIN_CONCRETE:
	case TERRAIN_RESIDENTIAL:
	case TERRAIN_URBAN: ra3Cls = 6; break;
	case TERRAIN_SAND:
	case TERRAIN_ACCENT_SAND:
	case TERRAIN_LIVE_DESERT:
	case TERRAIN_DRY_DESERT:
	case TERRAIN_TROPICAL_BEACH:
	case TERRAIN_BEACH_PARK:
	case TERRAIN_DESERT_1:
	case TERRAIN_DESERT_2:
	case TERRAIN_DESERT_3: ra3Cls = 8; break;
	case TERRAIN_SNOW_1:
	case TERRAIN_SNOW_2:
	case TERRAIN_SNOW_3:
	case TERRAIN_RUGGED_SNOW:
	case TERRAIN_FLAT_SNOW: ra3Cls = 10; break;
	default: ra3Cls = 1; break;
	}
	return m_template->getRA3BounceKickTerrainMult( ra3Cls );
}

//-------------------------------------------------------------------------------------------------
void RA3Locomotor::startMove()
{
	m_donutTimer = TheGameLogic->getFrame() + (UnsignedInt)(kDonutTimeDelaySeconds * LOGICFRAMES_PER_SECOND);
	if (m_template->m_ra3ReorientAtStart)
		m_ra3StartTurn = TRUE;
}

//-------------------------------------------------------------------------------------------------
Real RA3Locomotor::ra3WingsTurnRadius( const Object *obj, Real speed ) const
{
	if (!ra3WingsRadiusOn( this ) || obj == nullptr || speed <= 0.01f)
		return 0.0f;
	if (m_ra3WingsRadius >= 0.0f)
		return m_ra3WingsRadius;
	const Real top = getMaxSpeedForCondition( obj->getBodyModule() ? obj->getBodyModule()->getDamageState() : BODY_PRISTINE );
	Real base = speed > 0.25f * top ? m_template->m_ra3FastTurnRadius : m_template->m_ra3SlowTurnRadius;
	if (ra3LocoXsdOn( obj ))
	{
		Real sizeScale = 1.0f;
		if (const SageAttributeModifierPool *pool = RA3ObjectExtension::attributeModifierPool(obj))
			pool->fold( SageAttributeModifierPool::COLLISION_GEOMETRY_SIZE_MULT, sizeScale );
		base *= sizeScale;
	}
	return base;
}

//-------------------------------------------------------------------------------------------------
void RA3Locomotor::ra3NewPath( Object *obj, Path *path )
{
	if (obj && ra3WingsRadiusOn( this ))
	{
		const Real speed = obj->getPhysics() ? obj->getPhysics()->getForwardSpeed2D() : 0.0f;
		const Real top = getMaxSpeedForCondition( obj->getBodyModule() ? obj->getBodyModule()->getDamageState() : BODY_PRISTINE );
		Real base = speed > 0.25f * top ? m_template->m_ra3FastTurnRadius : m_template->m_ra3SlowTurnRadius;
		if (ra3LocoXsdOn( obj ))
		{
			Real sizeScale = 1.0f;
			if (const SageAttributeModifierPool *pool = RA3ObjectExtension::attributeModifierPool(obj))
				pool->fold( SageAttributeModifierPool::COLLISION_GEOMETRY_SIZE_MULT, sizeScale );
			base *= sizeScale;
		}
		const Real scale = GameLogicRandomValueReal( m_template->m_ra3MinRandomTurnRadiusScale, m_template->m_ra3MaxRandomTurnRadiusScale );
		m_ra3WingsRadius = base * scale;
		static const Int wingsLog = getenv("GGC_RA3_WINGS_LOG") ? atoi( getenv("GGC_RA3_WINGS_LOG") ) : 0;
		if (wingsLog && (wingsLog == 1 || wingsLog == (Int)obj->getID()))
			fprintf( stderr, "[ra3wings] frame %u id %u %s new path: speed %.1f of %.1f, %s radius %.1f, scale %.3f (%.2f-%.2f)\n",
				TheGameLogic->getFrame(), (unsigned)obj->getID(), obj->getTemplate()->getName().str(),
				speed * LOGICFRAMES_PER_SECOND, top * LOGICFRAMES_PER_SECOND,
				speed > 0.25f * top ? "fast" : "slow", m_ra3WingsRadius, scale,
				m_template->m_ra3MinRandomTurnRadiusScale, m_template->m_ra3MaxRandomTurnRadiusScale );
	}
	if (RA3Mover::handles( obj, this ))
	{
		if (RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( obj ))
			ai->ra3MoverNewPath( path );
		return;
	}
	const Bool old = GGC_LOGIC_ENV("GGC_RA3_MOVE14_OLD") && GGC_LOGIC_ENV("GGC_RA3_MOVE14_OLD")[0] == '1';
	if (old || !m_template->m_ra3ReorientAtStart || !path || !obj || !obj->getPhysics() || !path->getFirstNode())
		return;
	PhysicsBehavior *physics = obj->getPhysics();
	const Real speed = physics->getForwardSpeed2D();
	if (speed <= 0.0f)
		return;
	const Real top = getMaxSpeedForCondition( obj->getBodyModule() ? obj->getBodyModule()->getDamageState() : BODY_PRISTINE );
	if (speed > 0.25f * top && m_template->m_ra3FastTurnRadius > 0.0f)
		return;
	PathNode *first = path->getFirstNode();
	const PathNode *next = first->getNextOptimized();
	if (!next)
		return;
	const Real dx = next->getPosition()->x - obj->getPosition()->x;
	const Real dy = next->getPosition()->y - obj->getPosition()->y;
	if (dx * dx + dy * dy < 0.01f)
		return;
	const Real off = stdAngleDiff( DETMATH_atan2( dy, dx ), obj->getOrientation() );
	if (fabs( off ) > PI / 4.0f)
		physics->scrubVelocity2D( 0.0f );
}

//-------------------------------------------------------------------------------------------------
Real RA3Locomotor::getMaxSpeedForCondition( BodyDamageType condition ) const
{
	Real speed = getRA3TopSpeed( condition );
	if (m_ra3SpeedCap != -1.0f && speed > m_ra3SpeedCap)
		speed = m_ra3SpeedCap;
	if (m_rauSpeedOverride != -1.0f)	// (Uprising 0x788420: +40 in place of the top speed and its cap +36)
		return m_rauSpeedOverride;
	return speed;
}

//-------------------------------------------------------------------------------------------------
Real RA3Locomotor::getRA3TopSpeed( BodyDamageType condition ) const
{
	Real speed = IS_CONDITION_BETTER( condition, (BodyDamageType)SageUnitAISettings::get().m_movementPenaltyDamageState )
		? getActualMaxSpeed()
		: getActualMaxSpeedDamaged();

	if (SageAttributeModifierPool::zeroOn())
	{
		const Real cap = getMaxSpeedOverride();
		if (speed > cap)
			speed = cap;
		if (m_ra3SpeedFrom != INVALID_ID)
			if (const SageAttributeModifierPool *pool = SageAttributeModifierPool::of( TheGameLogic->findObjectByID( m_ra3SpeedFrom ) ))
			{
				Real fold = 1.0f;
				if (pool->fold( SageAttributeModifierPool::SPEED, fold ))
					speed = fold * speed;
			}
		return speed;
	}

	if (m_speedMultiplier != 1.0f)
		speed *= m_speedMultiplier;

	const Real maxSpeed = getMaxSpeedOverride();
	if (speed > maxSpeed)
		speed = maxSpeed;

	return speed;
}

//-------------------------------------------------------------------------------------------------
Real RA3Locomotor::getMaxSpeedOverride() const
{
	return scaleSpeed( m_maxSpeed );
}

//-------------------------------------------------------------------------------------------------
Real RA3Locomotor::getMinSpeed() const
{
	if (isRA3Vertical())
		return 0.0f;
	return getActualMinSpeed();
}

//-------------------------------------------------------------------------------------------------
Bool RA3Locomotor::isRA3Vertical() const
{
	return m_template->m_appearance == LOCO_WINGS && getFlag( ULTRA_ACCURATE );
}

//-------------------------------------------------------------------------------------------------
Real RA3Locomotor::getMaxTurnRate( BodyDamageType condition ) const
{
	Real turn = IS_CONDITION_BETTER( condition, (BodyDamageType)SageUnitAISettings::get().m_movementPenaltyDamageState )
		? m_template->m_maxTurnRate
		: m_template->m_maxTurnRateDamaged;

	if (turn > m_maxTurnRate)
		turn = m_maxTurnRate;

	if (getFlag( ULTRA_ACCURATE ))
		turn *= 2.0f;

	return turn;
}

//-------------------------------------------------------------------------------------------------
Real RA3Locomotor::getMaxAcceleration( BodyDamageType condition ) const
{
	Real accel = IS_CONDITION_BETTER( condition, (BodyDamageType)SageUnitAISettings::get().m_movementPenaltyDamageState )
		? m_baseAcceleration
		: m_baseAccelerationDamaged;

	if (accel > m_maxAccel)
		accel = m_maxAccel;

	return accel;
}

//-------------------------------------------------------------------------------------------------
Real RA3Locomotor::getMaxLift( BodyDamageType condition ) const
{
	Real lift;
	if (IS_CONDITION_BETTER( condition, (BodyDamageType)SageUnitAISettings::get().m_movementPenaltyDamageState ) ||
	    (ra3KirovKinematicZOn() && (m_template->m_surfaces & LOCOMOTORSURFACE_AIR) != 0 && m_baseLiftDamaged < m_baseLift))
		lift = m_baseLift;
	else
		lift = m_baseLiftDamaged;

	if (lift > m_maxLift)
		lift = m_maxLift;

	return lift;
}

//-------------------------------------------------------------------------------------------------
/** 6FDE10 (E1): the object has one of the statuses of the mask CE5A0C, which BB5DC0 fills with 173 PARKED_AT_AIRFIELD and 207
	LANDING_IN_PROGRESS (E2), or the model condition 165, on while it takes off (8006A0). Asked by 7DB200 (it turns where it is),
	744BA0 (no look ahead for its height) and 7D02A0. It has nothing to do with an attack, as we had read it: `before` is that answer,
	kept for Command & Conquer 3's games (theirs not read) and with GGC_RA3_PARKED_TURN_OLD=1 */
static Bool parkedOrLanding( const Object *obj, Bool before )
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_PARKED_TURN_OLD");
	if (!Sage::isRedAlert3Family() || (old != nullptr && old[0] == '1'))
		return before;
	static const Int parked = RA3WeaponStatuses::statusIndex( "PARKED_AT_AIRFIELD" );
	static const Int landing = RA3WeaponStatuses::statusIndex( "LANDING_IN_PROGRESS" );
	const RA3JetAIUpdate *jet = RA3JetAIUpdate::of( obj );
	return (parked >= 0 && RA3WeaponStatuses::isOn( obj, parked )) || (landing >= 0 && RA3WeaponStatuses::isOn( obj, landing )) ||
		(jet != nullptr && jet->friend_isTakeoffOrLandingInProgress());
}

//-------------------------------------------------------------------------------------------------
void RA3Locomotor::locoUpdate_moveTowardsAngle( Object *obj, Real goalAngle )
{
	setFlag( MAINTAIN_POS_IS_VALID, FALSE );

	if (obj == nullptr || m_template == nullptr)
		return;

	PhysicsBehavior *physics = obj->getPhysics();
	if (physics == nullptr)
	{
		if (ra3NoPhysicsMoverOn())
		{
			Coord3D desiredPos = *obj->getPosition();
			desiredPos.x += Cos( goalAngle ) * 1000.0f;
			desiredPos.y += Sin( goalAngle ) * 1000.0f;
			rotateTowardsPosition( obj, desiredPos );
			return;
		}
		DEBUG_CRASH(( "you can only apply RA3Locomotors to objects with Physics" ));
		return;
	}

	if (physics->getIsStunned())
		return;

	Real minSpeed = getMinSpeed();
	{
		// (7DB200) the data's MinSpeed over the frames a second (75CC10); parked, landing (1013 and 1010 too) or taking off it turns where
		// it is (6FDE10)
		const AIUpdateInterface *turnAi = obj->getAI();
		const RA3JetAIUpdate *jet = RA3JetAIUpdate::of( obj );
		minSpeed = m_template->m_ra3MinSpeed / (Real)LOGICFRAMES_PER_SECOND;
		// (CC3 1.9, 669D31 -> 672C28: turned where it is) a glider that comes down too
		if (parkedOrLanding( obj, (turnAi != nullptr && turnAi->isAttacking()) || (jet != nullptr && jet->friend_isTakeoffOrLandingInProgress()) ) ||
			RA3SpecialAbilityUpdate::cc3ComingDown( obj ))
			minSpeed = 0.0f;
	}
	if (minSpeed > 0.0f)
	{
		Coord3D desiredPos = *obj->getPosition();
		desiredPos.x += Cos( goalAngle ) * minSpeed * 2.0f;
		desiredPos.y += Sin( goalAngle ) * minSpeed * 2.0f;
		if (RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( obj ))
			locoUpdate_ra3Mover( obj, ai->ra3MoverForHold(), minSpeed, 99999.0f, FALSE, &desiredPos );
		return;
	}
	else
	{
		DEBUG_ASSERTCRASH( m_template->m_appearance != LOCO_THRUST, ("THRUST should always have minspeeds!") );
		Coord3D desiredPos = *obj->getPosition();
		desiredPos.x += Cos( goalAngle ) * 1000.0f;
		desiredPos.y += Sin( goalAngle ) * 1000.0f;
		const PhysicsTurningType rotating = rotateTowardsPosition( obj, desiredPos );
		physics->setTurning( rotating );
		handleBehaviorZ( obj, physics, *obj->getPosition() );
	}
}

//-------------------------------------------------------------------------------------------------
PhysicsTurningType RA3Locomotor::rotateTowardsPosition( Object *obj, const Coord3D &goalPos, Real *relAngle )
{
	if (ra3TakeoffKeepsFacing( obj, goalPos ))
	{
		if (relAngle)
			*relAngle = 0.0f;
		return TURN_NONE;
	}
	const BodyDamageType bdt = obj->getBodyModule()->getDamageState();
	Real turnRate = getMaxTurnRate( bdt );
	if (m_ra3WingsMove && obj->getPhysics())
	{
		const Coord3D *vel = obj->getPhysics()->getVelocity();
		const Real speed = sqrtf( vel->x * vel->x + vel->y * vel->y );
		const Real radius = ra3WingsTurnRadius( obj, speed );
		if (radius > 0.0f && speed / radius < turnRate)
			turnRate = speed / radius;
		static const Int wingsLog = getenv("GGC_RA3_WINGS_LOG") ? atoi( getenv("GGC_RA3_WINGS_LOG") ) : 0;
		if (wingsLog && (wingsLog == 1 || wingsLog == (Int)obj->getID()))
			fprintf( stderr, "[ra3wings] frame %u id %u %s at %.1f %.1f facing %.4f speed %.1f radius %.1f rate %.1f deg/s (TurnRate %.1f)\n",
				TheGameLogic->getFrame(), (unsigned)obj->getID(), obj->getTemplate()->getName().str(),
				obj->getPosition()->x, obj->getPosition()->y, obj->getOrientation(),
				speed * LOGICFRAMES_PER_SECOND, radius, turnRate * LOGICFRAMES_PER_SECOND * 180.0f / PI,
				getMaxTurnRate( bdt ) * LOGICFRAMES_PER_SECOND * 180.0f / PI );
	}
	return rotateObjAroundLocoPivot( obj, goalPos, turnRate, relAngle );
}

//-------------------------------------------------------------------------------------------------
void RA3Locomotor::setPhysicsOptions( Object *obj )
{
	PhysicsBehavior *physics = obj->getPhysics();
	if (physics == nullptr)
	{
		if (ra3NoPhysicsMoveOn())
			return;
		DEBUG_CRASH(( "you can only apply RA3Locomotors to objects with Physics" ));
		return;
	}
	const Real extraExtraFriction = getFlag( ULTRA_ACCURATE ) ? 0.5f : 0.0f;
	physics->setExtraFriction( m_template->m_extra2DFriction + extraExtraFriction );
	physics->setAllowAirborneFriction( getApply2DFrictionWhenAirborne() );
	physics->setStickToGround( getStickToGround() );
}

//-------------------------------------------------------------------------------------------------
Bool RA3Locomotor::ra3NoPhysicsMoveOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_NOPHYS_LOCO_OLD");
	return TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
Bool RA3Locomotor::ra3NoPhysicsMoverOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_NOPHYS_MOVER_OLD");
	return ra3NoPhysicsMoveOn() && !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
Real RA3Locomotor::ra3BrakeDistance( const Object *obj, Real speed ) const
{
	const Real over = speed - m_template->m_ra3MinSpeed;
	if (over <= 0.0f)
		return 0.0f;
	return ((over / ra3BrakePerStep( obj ) + 1.0f) * (over * 0.5f + m_template->m_ra3MinSpeed)) * 1.05f;
}

//-------------------------------------------------------------------------------------------------
Real RA3Locomotor::ra3BrakePerStep( const Object *obj ) const
{
	const BodyModuleInterface *body = obj->getBodyModule();
	const BodyDamageType bdt = body ? body->getDamageState() : BODY_PRISTINE;
	const RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( obj );
	RA3StepParams p;
	p.maxSpeed = getMaxSpeedForCondition( bdt );
	if (m_template->m_ra3CanReverseMove && ai && ai->isRA3ReverseMove())
		p.maxSpeed *= m_template->m_ra3ReverseMoveSpeed;
	p.maxSpeed = ra3MatchTargetsSpeed( obj, p.maxSpeed );
	p.brakeSeconds = m_template->m_ra3BrakingSeconds;
	p.brakeCap = m_maxBraking;
	p.stepsPerSecond = (Real)LOGICFRAMES_PER_SECOND;
	return RA3MoverStep::brakePerStep( p );
}

//-------------------------------------------------------------------------------------------------
Real RA3Locomotor::ra3TopSpeedNow( const Object *obj ) const
{
	const BodyModuleInterface *body = obj->getBodyModule();
	const RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( obj );
	Real top = getRA3TopSpeed( body ? body->getDamageState() : BODY_PRISTINE );
	if (m_template->m_ra3CanReverseMove && ai && ai->isRA3ReverseMove())
		top *= m_template->m_ra3ReverseMoveSpeed;
	return ra3MatchTargetsSpeed( obj, top );
}

//-------------------------------------------------------------------------------------------------
Real RA3Locomotor::ra3AccelPerStep( const Object *obj ) const
{
	RA3StepParams p;
	p.maxSpeed = ra3TopSpeedNow( obj );
	if (m_ra3SpeedCap != -1.0f && m_ra3SpeedCap <= p.maxSpeed)
		p.maxSpeed = m_ra3SpeedCap;
	p.accelSeconds = m_template->m_ra3AccelerationSeconds;
	p.accelCap = m_maxAccel;
	p.stepsPerSecond = (Real)LOGICFRAMES_PER_SECOND;
	return RA3MoverStep::accelPerStep( p );
}

//-------------------------------------------------------------------------------------------------
Real RA3Locomotor::ra3FastTurnRadiusNow( const Object *obj ) const
{
	Real scale = 1.0f;
	if (const SageAttributeModifierPool *pool = RA3ObjectExtension::attributeModifierPool( obj ))
		pool->fold( SageAttributeModifierPool::COLLISION_GEOMETRY_SIZE_MULT, scale );
	return m_template->m_ra3FastTurnRadius * scale;
}

//-------------------------------------------------------------------------------------------------
void RA3Locomotor::locoUpdate_ra3Mover( Object *obj, RA3Mover *mover, Real desiredSpeed, Real extraDistance, Bool blocked,
	const Coord3D *point )
{
	setFlag( MAINTAIN_POS_IS_VALID, FALSE );
	ra3HoldLeave();
	PhysicsBehavior *physics = obj->getPhysics();
	const Bool noPhysMover = physics == nullptr && ra3NoPhysicsMoverOn();
	if ((physics == nullptr && !noPhysMover) || mover == nullptr)
		return;
	if (physics != nullptr && physics->getIsStunned())
		return;

	Bool treatAsAirborne = FALSE;
	const Coord3D pos = *obj->getPosition();
	if (!noPhysMover)
	{
		Real heightAboveSurface = pos.z - TheTerrainLogic->getLayerHeight( pos.x, pos.y, obj->getLayer() );
		Real seaZ;
		RA3Mover::countShared( RA3Mover::SHARED_SEA_LEVEL );
		if (getSeaLevelZ( pos.x, pos.y, &seaZ ) && obj->getLayer() == LAYER_GROUND)
		{
			const Bool subMoveOld = (GGC_LOGIC_ENV("GGC_RA3_SUBMERGE_MOVE_OLD") && GGC_LOGIC_ENV("GGC_RA3_SUBMERGE_MOVE_OLD")[0] == '1') ||
				(GGC_LOGIC_ENV("GGC_RA3_SUBMARINE_MOVE_PATH_OLD") && GGC_LOGIC_ENV("GGC_RA3_SUBMARINE_MOVE_PATH_OLD")[0] == '1');
			Real waterZ = seaZ;
			if (!subMoveOld && RA3Pathfinder::ra3Rules4Game() && TheTerrainLogic->isUnderwater( pos.x, pos.y, &waterZ ) && waterZ > seaZ)
				seaZ = waterZ;
			heightAboveSurface = pos.z - (seaZ + (ra3LocoXsdOn( obj ) ? m_ra3SpeedHeightOffset : 0.0f));
		}
		else if (m_template->m_ra3StandsOnWater && obj->getLayer() == LAYER_GROUND)
		{
			RA3Mover::countShared( RA3Mover::SHARED_SURFACE_REL );
			const Bool surfaceRelOld = GGC_LOGIC_ENV("GGC_RA3_SURFACEREL_OLD") && GGC_LOGIC_ENV("GGC_RA3_SURFACEREL_OLD")[0] == '1';
			Real waterZ, floorZ;
			if (!surfaceRelOld && TheTerrainLogic->isUnderwater( pos.x, pos.y, &waterZ, &floorZ ))
				heightAboveSurface = pos.z - waterZ;
		}
		if (obj->getStatusBits().test( OBJECT_STATUS_DECK_HEIGHT_OFFSET ))
			heightAboveSurface -= obj->getCarrierDeckHeight();
		// (7D7BA0 has no such test: a unit in the air is a stunned one or its locomotor's)
		if (heightAboveSurface > -(3 * 3) * TheGlobalData->m_gravity && !RA3PhysicsBehavior::ra3NewUpdate())
			treatAsAirborne = TRUE;
	}

	Coord3D nullAccel;
	nullAccel.zero();
	if (physics != nullptr)
		physics->applyMotiveForce( &nullAccel );
	const Bool turning = physics != nullptr ? (physics->getTurning() != TURN_NONE) : (mover->getLoco().turnDir != 0);
	if (physics != nullptr)
		physics->setTurning( TURN_NONE );

	Coord3D goalPos = pos;
	if (getAllowMotiveForceWhileAirborne() || !treatAsAirborne)
	{
		const BodyModuleInterface *body = obj->getBodyModule();
		const BodyDamageType bdt = body ? body->getDamageState() : BODY_PRISTINE;
		const Bool damaged = !IS_CONDITION_BETTER( bdt, (BodyDamageType)SageUnitAISettings::get().m_movementPenaltyDamageState );
		const RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( obj );
		RA3MoverLoco &loco = mover->getLoco();
		loco.reverse = m_template->m_ra3CanReverseMove && ai && ai->isRA3ReverseMove();
		RA3StepParams p;
		p.appearance = m_template->m_ra3Appearance;
		p.maxSpeed = getMaxSpeedForCondition( bdt );
		if (loco.reverse)
			p.maxSpeed *= m_template->m_ra3ReverseMoveSpeed;
		p.maxSpeed = ra3MatchTargetsSpeed( obj, p.maxSpeed );
		p.accelSeconds = m_template->m_ra3AccelerationSeconds;
		p.brakeSeconds = m_template->m_ra3BrakingSeconds;
		p.accelCap = m_maxAccel;
		p.brakeCap = m_maxBraking;
		p.turnSeconds = damaged ? m_template->m_ra3TurnTimeDamagedSeconds : m_template->m_ra3TurnTimeSeconds;
		p.turnCap = m_maxTurnRate;
		p.minSpeed = m_template->m_ra3MinSpeed;
		p.accDecTrigger = m_template->m_ra3AccDecTrigger;
		p.walkDistance = m_template->m_ra3WalkDistance;
		p.circlingRadius = m_template->m_ra3CirclingRadius;
		p.clamp = m_template->m_ra3ClampOrientationToPathTangent;
		p.turnThreshold = m_template->m_ra3TurnThreshold;
		p.pivot = obj->getGeometryInfo().getBoundingCircleRadius() * m_template->m_ra3TurnPivotOffset;
		p.backingUpStopWhenTurning = m_template->m_ra3BackingUpStopWhenTurning;
		p.stepsPerSecond = (Real)LOGICFRAMES_PER_SECOND;
		p.segmentTangent = RA3Mover::segmentTangent();
		if (ra3LocoXsdOn( obj ))
		{
			Real sizeScale = 1.0f;
			if (const SageAttributeModifierPool *pool = RA3ObjectExtension::attributeModifierPool(obj))
				pool->fold( SageAttributeModifierPool::COLLISION_GEOMETRY_SIZE_MULT, sizeScale );
			p.turnSizeScale = sizeScale;
			p.ignoreLowSpeedAngleMultiplier = m_template->m_ra3IgnoreLowSpeedAngleMultiplier != FALSE;
			p.brakeBeforeReorienting = m_template->m_ra3BrakeBeforeReorienting != FALSE;
		}
		p.toPoint = point != nullptr;
		mover->step( obj, p, desiredSpeed, extraDistance, blocked, turning, point );
		goalPos = mover->getGoal();
		if (physics != nullptr)
		{
			if (RA3PhysicsBehavior *ra3Phys = dynamic_cast<RA3PhysicsBehavior *>( physics ))
				ra3Phys->ra3WakeForMoverPose();
			ra3PlacePose( obj, mover );
			physics->setTurning( loco.turnDir > 0 ? TURN_POSITIVE : (loco.turnDir < 0 ? TURN_NEGATIVE : TURN_NONE) );
		}
		else
		{
			Coord3D pose;
			Real ax = 1.0f, ay = 0.0f;
			if (mover->takePose( TheGameLogic->getFrame(), &pose, &ax, &ay ))
			{
				Real z = pose.z;
				switch (m_template->m_behaviorZ)
				{
				case Z_SURFACE_RELATIVE_HEIGHT:
				case Z_FIXED_SURFACE_RELATIVE_HEIGHT:
					z = getSurfaceHtAtPt( pose.x, pose.y ) + m_template->m_preferredHeight;
					break;
				case Z_ABSOLUTE_HEIGHT:
				case Z_FIXED_ABSOLUTE_HEIGHT:
					z = m_template->m_preferredHeight;
					break;
				default:
					break;
				}
				Matrix3D mtx;
				mtx.Set( ax, -ay, 0.0f, pose.x,
				         ay,  ax, 0.0f, pose.y,
				         0.0f, 0.0f, 1.0f, z );
				obj->setTransformMatrix( &mtx );
			}
		}

		if (ra3OverWater744On())
		{
			RA3Mover::countShared( RA3Mover::SHARED_OVER_WATER );
			ra3OverWater744( obj );
		}
		else if (m_template->m_appearance != LOCO_HOVER)
		{
			RA3Mover::countShared( RA3Mover::SHARED_OVER_WATER );
			const Coord3D *at = obj->getPosition();
			const Bool underwater = TheTerrainLogic->isUnderwater( at->x, at->y );
			if ((m_template->m_surfaces & LOCOMOTORSURFACE_WATER) != 0)
			{
				if (underwater)
					obj->setModelConditionState( MODELCONDITION_OVER_WATER );
				else
					obj->clearModelConditionState( MODELCONDITION_OVER_WATER );
			}
			else if (!underwater)
				obj->clearModelConditionState( MODELCONDITION_OVER_WATER );
		}
	}

	if (physics != nullptr)
	{
		RA3Mover::countShared( RA3Mover::SHARED_BEHAVIOR_Z );
		handleBehaviorZ( obj, physics, goalPos );
	}
	obj->clearStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_BRAKING ) );
}

//-------------------------------------------------------------------------------------------------
Real RA3Locomotor::calcMinTurnRadius( BodyDamageType condition, Real *timeToTravelThatDist ) const
{
	const Real minSpeed = getMinSpeed();
	const Real maxTurnRate = getMaxTurnRate( condition );
	const Real minTurnRadius = (maxTurnRate > 0.0f) ? (minSpeed / maxTurnRate) : kBignum;
	if (timeToTravelThatDist)
		*timeToTravelThatDist = (minSpeed > 0.0f) ? (minTurnRadius / minSpeed) : 0.0f;
	return minTurnRadius;
}

//-------------------------------------------------------------------------------------------------
Bool RA3Locomotor::getSeaLevelZ( Real x, Real y, Real *z ) const
{
	if (m_template->m_behaviorZ != Z_SEA_LEVEL)
		return FALSE;
	Real waterZ, terrainZ;
	if (!TheTerrainLogic->isUnderwater( x, y, &waterZ, &terrainZ ))
		return FALSE;
	const Real surface = waterZ + (ra3SubmergeOld() ? 0.0f : m_template->m_ra3WaterSurfaceOffset);
	*z = max( surface + m_preferredHeight, terrainZ );
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3Locomotor::ra3LocoDeadOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_LOCODEAD_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
Real RA3Locomotor::ra3Easing( Real pct ) const
{
	if (pct <= 0.0f || m_template->m_ra3EasingRaw < 0.0f || !RA3Pathfinder::ra3Rules4Game())
		return pct;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_RAWPCT_EASING_OLD");
	return (old != nullptr && old[0] == '1') ? pct : m_template->m_ra3EasingRaw;
}

//-------------------------------------------------------------------------------------------------
Bool RA3Locomotor::ra3SubmergeOld()
{
	const Bool old = GGC_LOGIC_ENV("GGC_RA3_SUBMERGE_OLD") && GGC_LOGIC_ENV("GGC_RA3_SUBMERGE_OLD")[0] == '1';
	return old;
}

//-------------------------------------------------------------------------------------------------
Bool RA3Locomotor::ra3ResubmergeHoldOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_RESUBMERGE_HOLD_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/// OpenCNC (rules 4, E210 12-08, the 12-07 order's 9-8 SEA_Z744; claude_docs/r47_result_C.md 4, r48_result_C.md 1: 744630 / 6FAF10, E1 + E2;
/// t33c E, E3) GGC_RA3_SEA_Z744_OLD=1: a SEA_LEVEL_SMOOTH_Z locomotor goes up and down on the sea at SeaLevelZSpeed's even pace, and its
/// physics lets it fall to the sea's level below it, as before; unset (a Red Alert 3 game of rules 4): 744630's step
/// (ra3SeaStepOn / ra3SeaStep) and the floor where it is (RA3PhysicsBehavior::floorHeight)
static Bool seaZ744Old()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_SEA_Z744_OLD");
	return v != nullptr && v[0] == '1';
}
/// OpenCNC (rules 4, E210 12-08, the coordinator's sub-switch of SEA_Z744) GGC_RA3_SEA_Z744_AKULA_OLD=1: the sea-level locomotors without
/// EasingTakeOffAndLanding (the Akula's and the Yari's sets: NORMAL / LeavingFactory TakeOffAndLandingSpeed 0 -> 6FAF10's what is left /
/// 30 a frame, ATTACKING 1.5 halved within 1; E1 + E2 only, no recording) step as before (at once / SeaLevelZSpeed, the HEAD's floor);
/// the Sea-Wing's (with it; t33c E, E3) still 744630's. Asked only under SEA_Z744 (ra3SeaStepOn)
static Bool seaZ744AkulaOld()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_SEA_Z744_AKULA_OLD");
	return v != nullptr && v[0] == '1';
}

//-------------------------------------------------------------------------------------------------
Bool RA3Locomotor::ra3SeaStepOn() const
{
	if (!m_template->m_ra3SmoothZ || m_template->m_ra3SeaStepTime < 0.0f || !RA3Pathfinder::ra3Rules4Game() || seaZ744Old())
		return FALSE;
	return !(m_template->m_ra3SeaStepEasing < 0.0f && seaZ744AkulaOld());
}

//-------------------------------------------------------------------------------------------------
Real RA3Locomotor::ra3SeaStepOf( Real d ) const
{
	const Real left = fabs( d );
	Real v = m_template->m_ra3SeaStepSpeed;
	const Real easing = m_template->m_ra3SeaStepEasing;
	if (easing >= 0.0f)
	{
		const Real most = (easing < 1.0f ? easing : 1.0f) * left;
		if (most < v)
			v = most;
	}
	if (v == 0.0f || left <= m_template->m_ra3SeaStepDelta)
	{
		Real frames = ceilf( m_template->m_ra3SeaStepTime * 15.0f );
		if (frames <= 0.0001f)
			frames = 1.0f;
		return d / frames;
	}
	return d < 0.0f ? -v : v;
}

//-------------------------------------------------------------------------------------------------
Bool RA3Locomotor::ra3SeaStep( Object *obj, Coord3D &pos, Real target )
{
	const UnsignedInt now = TheGameLogic->getFrame();
	static const Bool seaLog = getenv("GGC_RA3_SEA_LOG") != nullptr && getenv("GGC_RA3_SEA_LOG")[0] == '1';
	Real seaZ = 0.0f;
	TheTerrainLogic->isUnderwater( pos.x, pos.y, &seaZ );
	const Real surface = seaZ + m_template->m_ra3WaterSurfaceOffset;
	const Real from = pos.z;
	const Real goal = pos.z + (target - pos.z) * m_template->m_ra3SeaDamping;
	Real step;
	if (obj->isEffectivelyDead())
	{
		const Real dt = 1.0f / 15.0f;
		step = -64.0f * (dt * dt);
	}
	else
		step = ra3SeaStepOf( goal - pos.z );
	const Bool hold = ra3ResubmergeHoldOn();
	if (step != 0.0f)
	{
		if (step < 0.0f && hold && now < m_ra3ResubmergeUntil)
		{
			if (seaLog)
				fprintf( stderr, "[ra3sea] frame %u id %u %s z %.4f held (step %.4f T %.4f S %.4f lock %u)\n",
					now, (unsigned)obj->getID(), obj->getTemplate()->getName().str(), from, step, goal, surface, m_ra3ResubmergeUntil );
			return FALSE;
		}
		pos.z = max( pos.z + step, m_template->m_ra3SeaMinZ );
	}
	const Bool under = fabs( pos.z - surface ) >= 0.1f;
	if (!under && hold && m_template->m_ra3ResubmergeDelaySeconds >= 0.0f)
		m_ra3ResubmergeUntil = now + (UnsignedInt)(Int)(m_template->m_ra3ResubmergeDelaySeconds * 15.0f);
	if (!ra3SubmergeOld())
	{
		RA3WeaponStatuses::set( obj, "SUBMERGED", under );
		RA3WeaponStatuses::set( obj, "SURFACED", !under );
		const char *akulaDiveOld = GGC_LOGIC_ENV("GGC_RA3_AKULA_EXIT_DIVE_OLD");
		if (TheGlobalData && TheGlobalData->m_ra3Only && !(akulaDiveOld != nullptr && akulaDiveOld[0] == '1'))
		{
			if (under && obj->testStatus( OBJECT_STATUS_UNDER_CONSTRUCTION ) == FALSE)
				obj->clearModelConditionState( MODELCONDITION_USER_4 );
		}
	}
	if (seaLog)
		fprintf( stderr, "[ra3sea] frame %u id %u %s z %.4f -> %.4f step %.4f T %.4f S %.4f lock %u %s%s\n",
			now, (unsigned)obj->getID(), obj->getTemplate()->getName().str(), from, pos.z, step, goal, surface,
			m_ra3ResubmergeUntil, under ? "SUBMERGED" : "SURFACED", obj->isEffectivelyDead() ? " dying" : "" );
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3Locomotor::isRA3OnWater() const
{
	const Real kRa3WaterDepth = 19.0f;
	return (m_template->m_surfaces & LOCOMOTORSURFACE_WATER) != 0 && m_preferredHeight > -kRa3WaterDepth;
}

//-------------------------------------------------------------------------------------------------
Real RA3Locomotor::getSurfaceHtAtPt( Real x, Real y )
{
	Real z = 0.0f, waterZ = 0.0f;
	return TheTerrainLogic->isUnderwater( x, y, &waterZ, &z ) ? waterZ : z;
}

//-------------------------------------------------------------------------------------------------
PhysicsTurningType RA3Locomotor::rotateObjAroundLocoPivot( Object *obj, const Coord3D &goalPos,
                                                           Real maxTurnRate, Real *relAngle )
{
	const Real angle = obj->getOrientation();
	Real offset = getTurnPivotOffset();
	PhysicsTurningType turn = TURN_NONE;

	if (getFlag( IS_BRAKING ))
		offset = 0.0f;
	if (offset != 0.0f)
	{
		const Real radius = obj->getGeometryInfo().getBoundingCircleRadius();
		const Real turnPointOffset = offset * radius;
		Coord3D turnPos = *obj->getPosition();
		const Coord3D *dir = obj->getUnitDirectionVector2D();
		turnPos.x += dir->x * turnPointOffset;
		turnPos.y += dir->y * turnPointOffset;
		const Real dx = goalPos.x - turnPos.x;
		const Real dy = goalPos.y - turnPos.y;
		if (fabs( dx ) < 0.1f && fabs( dy ) < 0.1f)
			return TURN_NONE;
		const Real desiredAngle = DETMATH_atan2( dy, dx );
		Real amount = stdAngleDiff( desiredAngle, angle );
		if (relAngle)
			*relAngle = amount;
		if (amount > maxTurnRate)
		{
			amount = maxTurnRate;
			turn = TURN_POSITIVE;
		}
		else if (amount < -maxTurnRate)
		{
			amount = -maxTurnRate;
			turn = TURN_NEGATIVE;
		}
		else
		{
			turn = TURN_NONE;
		}
		Matrix3D mtx;
		Matrix3D tmp( 1 );
		tmp.Translate( turnPos.x, turnPos.y, 0.0f );
		tmp.In_Place_Pre_Rotate_Z( amount );
		tmp.Translate( -turnPos.x, -turnPos.y, 0.0f );
		mtx.mul( tmp, *obj->getTransformMatrix() );
		obj->setTransformMatrix( &mtx );
	}
	else
	{
		const Real desiredAngle = DETMATH_atan2( goalPos.y - obj->getPosition()->y, goalPos.x - obj->getPosition()->x );
		Real amount = stdAngleDiff( desiredAngle, angle );
		if (relAngle)
			*relAngle = amount;
		if (amount > maxTurnRate)
		{
			amount = maxTurnRate;
			turn = TURN_POSITIVE;
		}
		else if (amount < -maxTurnRate)
		{
			amount = -maxTurnRate;
			turn = TURN_NEGATIVE;
		}
		else
		{
			turn = TURN_NONE;
		}
		obj->setOrientation( normalizeAngle( angle + amount ) );
	}
	return turn;
}

//-------------------------------------------------------------------------------------------------
Bool RA3Locomotor::handleRA3TakeOffAndLanding( Object *obj, PhysicsBehavior *physics )
{
	const Coord3D *pos = obj->getPosition();
	const Real surface = getSurfaceHtAtPt( pos->x, pos->y );
	const Bool flies = m_template->m_behaviorZ == Z_SURFACE_RELATIVE_HEIGHT;
	const Real effHeight = (flies && ra3LocoXsdOn( obj )) ? ra3EffectivePreferredHeight( obj, *pos, surface ) : m_preferredHeight;
	const Real target = surface + (flies ? effHeight : 0.0f);
	const Real d = target - pos->z;
	if (!flies && d > -0.5f && fabs( physics->getVelocity()->z ) < 0.01f)
		return FALSE;

	const Bool easingOld = GGC_LOGIC_ENV("GGC_RA3_TAKEOFF_EASING_OLD") && GGC_LOGIC_ENV("GGC_RA3_TAKEOFF_EASING_OLD")[0] == '1';
	const char *slowEnv = GGC_LOGIC_ENV("GGC_RA3_TAKEOFF_SLOWDOWN_OLD");
	const Bool slowDownNew = TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(slowEnv != nullptr && slowEnv[0] == '1');
	const Bool droneZ = (RA3Mover::droneHoverMoverOn( obj, this ) || (ra3KirovKinematicZOn() && RA3Mover::hoverFlyOn( obj, this ))) &&
	                    m_template->m_ra3TakeOffAndLandingSpeed > 0.0f;
	const Real tolSpeed = droneZ ? m_template->m_ra3TakeOffAndLandingSpeed : m_template->m_takeOffAndLandingSpeed;
	if (!easingOld && (m_template->m_takeOffAndLandingEasing > 0.0f || (slowDownNew && tolSpeed > 0.0f)) &&
		RA3Pathfinder::ra3Rules4Game())
	{
		const Real left = fabs( d );
		Real v = tolSpeed;
		if (m_template->m_takeOffAndLandingEasing > 0.0f)
			v = min( v, min( 1.0f, ra3Easing( m_template->m_takeOffAndLandingEasing ) ) * left );
		Real move = d;
		if (v > 0.0f && left > m_template->m_ra3TakeOffAndLandingSlowDownDelta)
		{
			move = d < 0.0f ? -v : v;
		}
		else if (slowDownNew)
		{
			Real slowFrames = ceilf( m_template->m_ra3TakeOffAndLandingSlowDownTime * 15.0f );
			if (slowFrames <= 0.0001f)
				slowFrames = 1.0f;
			move = d / slowFrames;
		}
		Coord3D at = *pos;
		at.z += move;
		if (ra3LocoXsdOn( obj ) && at.z < m_template->m_ra3AbsoluteMinHeightWorldSpace)
			at.z = m_template->m_ra3AbsoluteMinHeightWorldSpace;
		obj->setPosition( &at );
		if (RA3PhysicsBehavior *ra3Phys = dynamic_cast<RA3PhysicsBehavior *>( physics ))
			ra3Phys->ra3HoldHeight();
		return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
void RA3Locomotor::ra3WaterCrossing( const Object *obj )
{
	const Coord3D *pos = obj->getPosition();
	Real waterZ = 0.0f;
	if (!TheTerrainLogic->isUnderwater( pos->x, pos->y, &waterZ ))
	{
		m_ra3WaterSide = -1;
		return;
	}
	Int side = m_ra3WaterSide;
	if (pos->z < waterZ - 1.0f)
		side = 0;
	else if (pos->z > waterZ + 1.0f)
		side = 1;
	const Bool air = (m_template->m_surfaces & LOCOMOTORSURFACE_AIR) != 0;
	if (m_ra3WaterSide >= 0 && side >= 0 && side != m_ra3WaterSide && side == (air ? 1 : 0))
	{
		Coord3D at = *pos;
		at.z = waterZ;
		SageFXList::doFXPos( m_template->m_ra3WaterTransitionFX, &at );
	}
	m_ra3WaterSide = side;
}

//-------------------------------------------------------------------------------------------------
/// Command & Conquer 3's (1.9: 6390DA, its cases 2 to 4): what flies is put at its height, step by step; its Lift plays no part.
/// (A dead one falls as before: the original's way down for it, the GameData's gravity a frame, is not done.)
/// GGC_CC3_FLY_Z_OLD=1: held up by its Lift against the gravity, as before
Bool RA3Locomotor::cc3KeepsHeight( const Object *obj ) const
{
	if (m_template->m_behaviorZ != Z_SURFACE_RELATIVE_HEIGHT && m_template->m_behaviorZ != Z_ABSOLUTE_HEIGHT)
		return FALSE;
	if (!Sage::tiberiumGame() || !m_template->m_ra3HasRawVerticalStep)
		return FALSE;
	const char *old = GGC_LOGIC_ENV("GGC_CC3_FLY_Z_OLD");
	return !(old != nullptr && old[0] == '1') && !obj->isEffectivelyDead() && !obj->isDisabledByType( DISABLED_HELD );
}

void RA3Locomotor::cc3KeepHeight( Object *obj, PhysicsBehavior *physics, const Coord3D &goalPos )
{
	if (m_preferredHeight == 0.0f && !m_template->m_ra3ZeroHeightToo && !getFlag( PRECISE_Z_POS ))
		return;
	Coord3D pos = *obj->getPosition();
	const Real surface = m_template->m_behaviorZ == Z_SURFACE_RELATIVE_HEIGHT ? getSurfaceHtAtPt( pos.x, pos.y ) : 0.0f;
	Real wanted = goalPos.z;
	// (6395B5: 6267AE; Red Alert 3's 744170 the same, E1) coming down to land: none. Not done: only within 3 x PreferredHeight (390) of the
	// goal it holds, or with none held (LandingRange is 320 in all the data)
	if (!getFlag( PRECISE_Z_POS ) && RA3SpecialAbilityUpdate::cc3ComingDown( obj ))
		wanted = surface;
	else if (!getFlag( PRECISE_Z_POS ))
		wanted = surface + (ra3LocoXsdOn( obj ) ? ra3EffectivePreferredHeight( obj, pos, surface ) : m_preferredHeight);
	const Real left = (wanted - pos.z) * getPreferredHeightDamping();
	// (5CAAEA) TakeOffAndLandingSpeed a frame; within TakeOffAndLandingSlowDownDelta, or with no such speed, what is left over
	// the frames of TakeOffAndLandingSlowDownTime (cut, at least 1)
	const Real speed = m_template->m_ra3RawTakeOffSpeed;
	Real step;
	if (speed == 0.0f || fabs( left ) <= m_template->m_ra3RawSlowDownDelta)
	{
		const Int frames = (Int)(m_template->m_ra3RawSlowDownTime * (Real)LOGICFRAMES_PER_SECOND);
		step = left / (Real)max( frames, 1 );
	}
	else
	{
		step = left < 0.0f ? -speed : speed;
	}
	if (step != 0.0f)
	{
		pos.z = max( pos.z + step, m_template->m_ra3AbsoluteMinHeightWorldSpace );
		obj->setPosition( &pos );
	}
	if (RA3PhysicsBehavior *ra3Phys = dynamic_cast<RA3PhysicsBehavior *>( physics ))
		ra3Phys->ra3HoldHeight();
	obj->clearAndSetModelConditionFlags( MAKE_MODELCONDITION_MASK2( MODELCONDITION_CLIMBING, MODELCONDITION_RAPPELLING ),
		step > 0.5f ? MAKE_MODELCONDITION_MASK( MODELCONDITION_CLIMBING ) :
		step < -0.5f ? MAKE_MODELCONDITION_MASK( MODELCONDITION_RAPPELLING ) : ModelConditionFlags() );
}

//-------------------------------------------------------------------------------------------------
/// (6FAF10, E1) TakeOffAndLandingSpeed a frame, with EasingTakeOffAndLanding at most EasingPercentage of the way left; within
/// TakeOffAndLandingSlowDownDelta, or with no speed, what is left over the frames of TakeOffAndLandingSlowDownTime
Real RA3Locomotor::ra3HeightStep( Real left ) const
{
	const Real way = fabs( left );
	Real speed = m_template->m_ra3RawTakeOffSpeed;
	if (m_template->m_ra3RawTakeOffEasing >= 0.0f)
	{
		const Real most = min( m_template->m_ra3RawTakeOffEasing, 1.0f ) * way;
		if (speed > most)
			speed = most;
	}
	if (speed == 0.0f || way <= m_template->m_ra3RawSlowDownDelta)
	{
		const Real frames = ceilf( m_template->m_ra3RawSlowDownTime * (Real)LOGICFRAMES_PER_SECOND );
		return left / (frames <= 0.0001f ? 1.0f : frames);
	}
	return left < 0.0f ? -speed : speed;
}

//-------------------------------------------------------------------------------------------------
/** (E1) 744BA0: SURFACE_RELATIVE_HEIGHT and ABSOLUTE_HEIGHT; 6FB020: SMOOTH_RELATIVE_TO_HIGHEST_LAYER. The height wanted is the
	surface's and the preferred one (744170 while it attacks or dismounts, 7449C0 by what lies ahead once it is an airborne
	target); PreferredHeightDamping only with 7449C0's, and with 6FB020 always. A precise z (the locomotor's +64 bit 3) is the
	goal's. Never below AbsoluteMinHeightWorldSpace. */
void RA3Locomotor::ra3FlyStep( Object *obj, PhysicsBehavior *physics, const Coord3D &goalPos )
{
	const Bool precise = getFlag( PRECISE_Z_POS );
	const Bool smooth = m_template->m_behaviorZ == Z_SMOOTH_RELATIVE_TO_HIGHEST_LAYER;
	if (RA3PhysicsBehavior *ra3Phys = dynamic_cast<RA3PhysicsBehavior *>( physics ))
		ra3Phys->ra3HoldHeight();
	if (m_preferredHeight == 0.0f && !m_template->m_ra3ZeroHeightToo && !precise)
		return;
	Coord3D pos = *obj->getPosition();
	Real wanted = goalPos.z;
	Real damping = smooth ? m_template->m_ra3RawPreferredHeightDamping : 1.0f;
	if (smooth)
	{
		PathfindLayerEnum layer = obj->getLayer();
		if (layer == LAYER_GROUND)
			layer = TheTerrainLogic->getHighestLayerForDestination( &pos );
		if (!precise)
			wanted = m_preferredHeight + TheTerrainLogic->getLayerHeight( pos.x, pos.y, layer, nullptr, FALSE );
	}
	else if (!precise)
	{
		const Real surface = m_template->m_behaviorZ == Z_SURFACE_RELATIVE_HEIGHT ? getSurfaceHtAtPt( pos.x, pos.y ) : 0.0f;
		wanted = surface + (ra3LocoXsdOn( obj ) ? ra3EffectivePreferredHeight( obj, pos, surface ) : m_preferredHeight);
		const AIUpdateInterface *ai = obj->getAI();
		if (obj->testStatus( OBJECT_STATUS_AIRBORNE_TARGET ) && m_template->m_ra3LookAheadMult != 0.0f &&
			!parkedOrLanding( obj, ai != nullptr && ai->isAttacking() ))
			damping = m_template->m_ra3RawPreferredHeightDamping;
	}
	const Real step = ra3HeightStep( (wanted - pos.z) * damping );
	if (step != 0.0f)
	{
		pos.z += step;
		if (!smooth && pos.z < m_template->m_ra3AbsoluteMinHeightWorldSpace)
			pos.z = m_template->m_ra3AbsoluteMinHeightWorldSpace;
		obj->setPosition( &pos );
	}
}

//-------------------------------------------------------------------------------------------------
/// (7D7BA0 -> 7C1300) the pose of this frame's step, at once; its height is handleBehaviorZ's (78D510). The old update: its physics did it
void RA3Locomotor::ra3PlacePose( Object *obj, const RA3Mover *mover ) const
{
	Coord3D pose;
	Real ax = 1.0f, ay = 0.0f;
	if (!RA3PhysicsBehavior::ra3NewUpdate() || !mover->takePose( TheGameLogic->getFrame(), &pose, &ax, &ay ))
		return;
	Matrix3D mtx;
	mtx.Set( ax, -ay, 0.0f, pose.x,
	         ay,  ax, 0.0f, pose.y,
	         0.0f, 0.0f, 1.0f, obj->getPosition()->z );
	obj->setTransformMatrix( &mtx );
}

//-------------------------------------------------------------------------------------------------
void RA3Locomotor::ra3BlendHeightFrom( const RA3Locomotor *was )
{
	if (!RA3PhysicsBehavior::ra3NewUpdate() || was == nullptr)
		return;
	m_ra3BlendFrom = was->m_ra3BlendNow + (was->m_template->m_ra3NoMotiveZ ? 0.0f : was->m_preferredHeight);
	m_ra3BlendFrames = (Real)LOGICFRAMES_PER_SECOND * 0.5f;
}

//-------------------------------------------------------------------------------------------------
/** (715ED0) NO_MOTIVE_FORCE: at its layer's height, whatever the slope; more than 40 above a bridge's, once the game runs, it stays where
	it is. Come from another locomotor, that one's height goes in half a second (73ABC0). Not a held one, nor one that throws itself. The
	floor: RA3PhysicsBehavior::floorHeight, the layer's height with ours (an airfield's pad, a carrier's deck, the sea under an aircraft).
	Not done: PreferredHeight (+68), which no NO_MOTIVE_FORCE locomotor of the four games sets */
void RA3Locomotor::ra3GroundStep( Object *obj )
{
	if (obj->isDisabledByType( DISABLED_HELD ))
		return;
	if (obj->getDrawable() != nullptr && obj->getDrawable()->getModelConditionFlags().test( MODELCONDITION_THROWN_PROJECTILE ))
		return;
	const Coord3D pos = *obj->getPosition();
	Real z = RA3PhysicsBehavior::floorHeight( obj, pos.x, pos.y, pos.z );
	if ((Int)obj->getLayer() >= 2 && TheGameLogic->getFrame() > (UnsignedInt)LOGICFRAMES_PER_SECOND && pos.z - z > 40.0f)
		z = pos.z;
	if (m_ra3BlendFrames != 0.0f)
	{
		m_ra3BlendNow = m_ra3BlendFrom / ((Real)LOGICFRAMES_PER_SECOND * 0.5f) * m_ra3BlendFrames;
		m_ra3BlendFrames -= 1.0f;
		if (m_ra3BlendFrames <= 0.0f)
			m_ra3BlendNow = m_ra3BlendFrom = m_ra3BlendFrames = 0.0f;
	}
	if (m_template->m_ra3NoMotiveZ)
		z += m_ra3BlendNow;
	if (z != pos.z)
		obj->setPositionZ( z );
}

//-------------------------------------------------------------------------------------------------
Bool RA3Locomotor::handleBehaviorZ( Object *obj, PhysicsBehavior *physics, const Coord3D &goalPos )
{
	Bool requiresConstantCalling = TRUE;

	if (m_template->m_behaviorZ == Z_NO_Z_MOTIVE_FORCE && RA3PhysicsBehavior::ra3NewUpdate())
	{
		if (m_template->m_ra3WaterTransitionFX)
			ra3WaterCrossing( obj );
		ra3GroundStep( obj );
		return m_ra3BlendFrames != 0.0f;
	}

	if (cc3KeepsHeight( obj ))
	{
		if (m_template->m_ra3WaterTransitionFX)
			ra3WaterCrossing( obj );
		cc3KeepHeight( obj, physics, goalPos );
		return TRUE;
	}

	if (m_template->m_ra3WaterTransitionFX)
		ra3WaterCrossing( obj );

	if ((m_template->m_behaviorZ == Z_SURFACE_RELATIVE_HEIGHT ||
		m_template->m_behaviorZ == Z_ABSOLUTE_HEIGHT || m_template->m_behaviorZ == Z_SMOOTH_RELATIVE_TO_HIGHEST_LAYER))
	{
		if (!obj->isDisabledByType( DISABLED_HELD ))
			ra3FlyStep( obj, physics, goalPos );
		return TRUE;
	}

	if ((m_template->m_takeOffAndLandingSpeed > 0.0f ||
		 ((RA3Mover::droneHoverMoverOn( obj, this ) || (ra3KirovKinematicZOn() && RA3Mover::hoverFlyOn( obj, this ))) &&
		  m_template->m_ra3TakeOffAndLandingSpeed > 0.0f)) &&
		(m_template->m_behaviorZ == Z_SURFACE_RELATIVE_HEIGHT || m_template->m_behaviorZ == Z_NO_Z_MOTIVE_FORCE) &&
		!getFlag( PRECISE_Z_POS ) &&
		!obj->isDisabledByType( DISABLED_HELD ))
		return handleRA3TakeOffAndLanding( obj, physics );

	switch (m_template->m_behaviorZ)
	{
	case Z_NO_Z_MOTIVE_FORCE:
		requiresConstantCalling = FALSE;
		break;

	case Z_SEA_LEVEL:
		requiresConstantCalling = TRUE;
		if (!obj->isDisabledByType( DISABLED_HELD ))
		{
			ra3UpdateSpeedHeightOffset( obj, physics );
			const Real speedZOff = ra3LocoXsdOn( obj ) ? m_ra3SpeedHeightOffset : 0.0f;
			Coord3D pos = *obj->getPosition();
			Real waterZ;
			if (getSeaLevelZ( pos.x, pos.y, &waterZ ))
			{
				waterZ += speedZOff;
				if (ra3SeaStepOn())
				{
					if (ra3SeaStep( obj, pos, waterZ ))
						obj->setPosition( &pos );
					break;
				}
				const Real step = m_template->m_seaLevelZSpeed;
				if (step > 0.0f && fabs( waterZ - pos.z ) > step)
					pos.z += (waterZ > pos.z) ? step : -step;
				else
					pos.z = waterZ;
				Real ra3SeaZ = 0.0f;
				const Bool ra3Hold = m_template->m_ra3SmoothZ && ra3ResubmergeHoldOn() &&
				                     TheTerrainLogic->isUnderwater( pos.x, pos.y, &ra3SeaZ );
				if (ra3Hold && pos.z < obj->getPosition()->z && TheGameLogic->getFrame() < m_ra3ResubmergeUntil)
					break;
				if (ra3Hold && m_template->m_ra3ResubmergeDelaySeconds >= 0.0f &&
				    fabs( pos.z - (ra3SeaZ + m_template->m_ra3WaterSurfaceOffset) ) < 0.1f)
					m_ra3ResubmergeUntil = TheGameLogic->getFrame() + (UnsignedInt)(Int)(m_template->m_ra3ResubmergeDelaySeconds * 15.0f);
				Real seaZ;
				if (m_template->m_ra3SmoothZ && !ra3SubmergeOld() && TheTerrainLogic->isUnderwater( pos.x, pos.y, &seaZ ))
				{
					const Bool under = fabs( pos.z - (seaZ + m_template->m_ra3WaterSurfaceOffset) ) >= 0.1f;
					RA3WeaponStatuses::set( obj, "SUBMERGED", under );
					RA3WeaponStatuses::set( obj, "SURFACED", !under );
					const char *akulaDiveOld = GGC_LOGIC_ENV("GGC_RA3_AKULA_EXIT_DIVE_OLD");
					if (TheGlobalData && TheGlobalData->m_ra3Only && !(akulaDiveOld != nullptr && akulaDiveOld[0] == '1') && under)
						obj->clearModelConditionState( MODELCONDITION_USER_4 );
				}
			}
			else if (TheTerrainLogic->isUnderwater( pos.x, pos.y, &waterZ ))
			{
				pos.z = waterZ + speedZOff;
			}
			else
			{
				pos.z = TheTerrainLogic->getLayerHeight( pos.x, pos.y, obj->getLayer() );
			}
			obj->setPosition( &pos );
		}
		break;

	case Z_FIXED_SURFACE_RELATIVE_HEIGHT:
	case Z_FIXED_ABSOLUTE_HEIGHT:
		requiresConstantCalling = TRUE;
		{
			Coord3D pos = *obj->getPosition();
			const Bool surfaceRel = (m_template->m_behaviorZ == Z_FIXED_SURFACE_RELATIVE_HEIGHT);
			const Real surfaceHt = surfaceRel ? getSurfaceHtAtPt( pos.x, pos.y ) : 0.0f;
			const Real basePref = ra3LocoXsdOn( obj ) ? ra3EffectivePreferredHeight( obj, pos, surfaceHt ) : m_preferredHeight;
			pos.z = basePref + (surfaceRel ? surfaceHt : 0.0f);
			if (ra3LocoXsdOn( obj ) && pos.z < m_template->m_ra3AbsoluteMinHeightWorldSpace)
				pos.z = m_template->m_ra3AbsoluteMinHeightWorldSpace;
			obj->setPosition( &pos );
		}
		break;

	case Z_RELATIVE_TO_GROUND_AND_BUILDINGS:
		requiresConstantCalling = TRUE;
		{
			Coord3D pos = *obj->getPosition();
			const Real surfaceHt = ThePartitionManager->getGroundOrStructureHeight( pos.x, pos.y );
			pos.z = m_preferredHeight + surfaceHt;
			obj->setPosition( &pos );
		}
		break;

	default:
		break;
	}

	return requiresConstantCalling;
}

//-------------------------------------------------------------------------------------------------
Bool RA3Locomotor::locoUpdate_maintainCurrentPosition( Object *obj )
{
	if (!getFlag( MAINTAIN_POS_IS_VALID ))
	{
		m_maintainPos = *obj->getPosition();
		setFlag( MAINTAIN_POS_IS_VALID, TRUE );
		ra3HoldJoin( obj );
	}
	if (RA3Mover::hoverFlyOn( obj, this ))
		if (RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( obj ))
			if (RA3Mover *mover = ai->getRA3Mover())
			{
				if (RA3Mover::droneHoverMoverOn( obj, this ) && mover->getLoco().speed > 0.0f)
					mover->ra3CarrySpeed( mover->getLoco().speed );
				mover->ra3HoverStop();
			}
	if (RA3Mover::h0ClearOn( obj ))
		if (RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( obj ))
			if (RA3Mover *mover = ai->getRA3Mover())
				mover->ra3H0Drop();
	if (ra3LocoStopSpeedZeroOn() && !RA3Mover::wingsOn( obj ))
		if (RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( obj ))
			if (RA3Mover *mover = ai->getRA3Mover())
				mover->ra3HoverStop();

	m_donutTimer = TheGameLogic->getFrame() + (UnsignedInt)(kDonutTimeDelaySeconds * LOGICFRAMES_PER_SECOND);
	setFlag( IS_BRAKING, FALSE );
	PhysicsBehavior *physics = obj->getPhysics();
	if (physics == nullptr)
	{
		if (ra3NoPhysicsMoverOn())
		{
			if (RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( obj ))
				if (RA3Mover *mover = ai->getRA3Mover())
					mover->ra3HoverStop();
			return TRUE;
		}
		if (ra3NoPhysicsMoveOn())
			return TRUE;
		DEBUG_CRASH(( "you can only apply RA3Locomotors to objects with Physics" ));
		return TRUE;
	}

	Bool requiresConstantCalling = TRUE;
	if (!(m_template->m_appearance == LOCO_WINGS && !isRA3Vertical()))
	{
		// (7D8120) all but the winged ones stand: the speed 0
		if (RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( obj ))
			ai->ra3MoverForHold()->ra3HoverStop();
		physics->setTurning( TURN_NONE );
		physics->scrubVelocity2D( 0.0f );
		requiresConstantCalling = m_template->m_appearance == LOCO_HOVER || m_template->m_appearance == LOCO_WINGS ||
			m_template->m_appearance == LOCO_OTHER;
		if (handleBehaviorZ( obj, physics, m_maintainPos ))
			requiresConstantCalling = TRUE;
		return requiresConstantCalling;
	}
	maintainCurrentPositionWings( obj, physics );
	handleBehaviorZ( obj, physics, m_maintainPos );
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3Locomotor::ra3HoldJoin( Object *obj )
{
	if (obj == nullptr || m_template->m_appearance != LOCO_WINGS || isRA3Vertical() || !ra3CircleJoinOn( obj ))
		return;
	const RA3JetAIUpdate *jet = RA3JetAIUpdate::of( obj );
	if ((jet != nullptr && jet->ra3Hover( nullptr )) || m_template->m_ra3CirclingRadius <= 0.0f)
		return;
	const ObjectID me = obj->getID();
	RA3Locomotor *found = nullptr;
	Object *other = nullptr;
	const Bool inOwn = m_ra3HoldTable != nullptr &&
		std::find( m_ra3HoldTable->ids.begin(), m_ra3HoldTable->ids.end(), me ) != m_ra3HoldTable->ids.end();
	if (!inOwn)
	{
		SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange( obj, 300.0f, FROM_CENTER_2D, nullptr, ITER_SORTED_NEAR_TO_FAR );
		MemoryPoolObjectHolder hold( iter );
		for (Object *o = iter->first(); o != nullptr; o = iter->next())
		{
			if (o == obj || o->getControllingPlayer() != obj->getControllingPlayer())
				continue;
			RA3AIUpdateInterface *oai = RA3AIUpdateInterface::of( o );
			RA3Locomotor *ol = oai != nullptr ? oai->getRA3CurLocomotor() : nullptr;
			if (ol == nullptr || ol->m_template->m_ra3CirclingRadius <= 0.0f || oai->hasLocomotorGoal() || !ol->m_ra3HoldHasCentre)
				continue;
			const Coord3D &centre = ol->m_ra3HoldCentre;
			if (centre.x == 0.0f && centre.y == 0.0f && centre.z == 0.0f)
				continue;
			const Real dx = obj->getPosition()->x - centre.x, dy = obj->getPosition()->y - centre.y;
			const Real within = obj->getFormationID() != NO_FORMATION_ID && obj->getFormationID() == o->getFormationID() ? 200.0f : 100.0f;
			if (dx * dx + dy * dy > within * within)
				continue;
			if (ol->m_ra3HoldTable != nullptr && ol->m_ra3HoldTable->ids.size() >= 4)
				continue;
			found = ol;
			other = o;
			break;
		}
	}
	if (found != nullptr)
	{
		if (found->m_ra3HoldTable == nullptr)
		{
			found->m_ra3HoldTable = new RA3HoldTable;
			found->m_ra3HoldTable->refs = 1;
			found->m_ra3HoldOwner = other->getID();
		}
		RA3HoldTable *table = found->m_ra3HoldTable;
		if (std::find( table->ids.begin(), table->ids.end(), other->getID() ) == table->ids.end())
			table->ids.push_back( other->getID() );
		if (std::find( table->ids.begin(), table->ids.end(), me ) == table->ids.end())
			table->ids.push_back( me );
		if (m_ra3HoldTable != table)
		{
			ra3HoldLeave();
			m_ra3HoldTable = table;
			++table->refs;
		}
		m_ra3HoldOwner = me;
		m_ra3HoldCentre = found->m_ra3HoldCentre;
		m_maintainPos = m_ra3HoldCentre;
	}
	else
	{
		m_ra3HoldCentre = m_maintainPos;
	}
	m_ra3HoldHasCentre = TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3Locomotor::ra3HoldLeave()
{
	RA3HoldTable *table = m_ra3HoldTable;
	if (table == nullptr)
		return;
	m_ra3HoldTable = nullptr;
	std::vector<ObjectID>::iterator it = std::find( table->ids.begin(), table->ids.end(), m_ra3HoldOwner );
	if (it != table->ids.end())
		table->ids.erase( it );
	if (--table->refs <= 0)
		delete table;
}

//-------------------------------------------------------------------------------------------------
Real RA3Locomotor::ra3HoldRadius( Real own ) const
{
	if (m_ra3HoldTable == nullptr || m_ra3HoldTable->ids.size() < 2)
		return own;
	Real sum = 0.0f;
	for (std::vector<ObjectID>::const_iterator it = m_ra3HoldTable->ids.begin(); it != m_ra3HoldTable->ids.end(); ++it)
	{
		const Object *o = TheGameLogic->findObjectByID( *it );
		const RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( o );
		const RA3Locomotor *l = ai != nullptr ? ai->getRA3CurLocomotor() : nullptr;
		if (l != nullptr)
			sum += l->m_template->m_ra3CirclingRadius;
	}
	const Real average = sum / (Real)m_ra3HoldTable->ids.size();
	return average != 0.0f ? average : own;
}

//-------------------------------------------------------------------------------------------------
void RA3Locomotor::ra3UpdateSpeedHeightOffset( const Object *obj, const PhysicsBehavior *physics )
{
	if (obj == nullptr || !ra3LocoXsdOn( obj ) || m_template->m_ra3SpeedBasedHeightOffset == 0.0f)
		return;
	const BodyDamageType bdt = obj->getBodyModule() ? obj->getBodyModule()->getDamageState() : BODY_PRISTINE;
	const Real top = getMaxSpeedForCondition( bdt );
	Real cur = physics != nullptr ? fabs( physics->getForwardSpeed2D() ) : 0.0f;
	const RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( obj );
	if (RA3Mover::handles( obj, this ) && ai != nullptr && ai->getRA3Mover() != nullptr)
	{
		Coord3D pose;
		Real ax = 0.0f, ay = 0.0f;
		const UnsignedInt frame = TheGameLogic != nullptr ? TheGameLogic->getFrame() : 0u;
		cur = ai->getRA3Mover()->takePose( frame, &pose, &ax, &ay ) ? ai->getRA3Mover()->getLoco().speed : 0.0f;
	}
	Real ratio = cur / (top + 0.001f);
	if (ratio < 0.0f)
		ratio = 0.0f;
	else if (ratio > 1.0f)
		ratio = 1.0f;
	m_ra3SpeedHeightOffset += (m_template->m_ra3SpeedBasedHeightOffset * ratio - m_ra3SpeedHeightOffset) * 0.1f;
}

//-------------------------------------------------------------------------------------------------
Real RA3Locomotor::ra3EffectivePreferredHeight( const Object *obj, const Coord3D &pos, Real surfaceHt, Bool *outUsedLookAhead )
{
	if (outUsedLookAhead != nullptr)
		*outUsedLookAhead = FALSE;
	if (obj == nullptr || !ra3LocoXsdOn( obj ))
		return m_preferredHeight;
	const AIUpdateInterface *ai = obj->getAI();
	const Real prefH = m_preferredHeight;
	const Real atkH = m_template->m_ra3PreferredAttackHeight;
	const Real climbDist = m_template->m_ra3AttackPathClimbDistance;
	const Real diveStart = m_template->m_ra3AttackPathDiveDistanceStart;
	const Real diveEnd = m_template->m_ra3AttackPathDiveDistanceEnd;
	if (atkH > 0.0f && ai != nullptr)
	{
		const Object *victim = ai->getCurrentVictim();
		const Coord3D *goal = victim != nullptr ? victim->getPosition() : (ai->isAttacking() ? ai->getGoalPosition() : nullptr);
		const Bool attacking = victim != nullptr || ai->isAttacking();
		const Real radius = fabs( m_template->m_ra3CirclingRadius > 0.0f ? m_template->m_ra3CirclingRadius : m_template->m_circlingRadius );
		Real dist2D = 1.0e9f;
		if (goal != nullptr)
		{
			const Real dx = goal->x - pos.x, dy = goal->y - pos.y;
			dist2D = sqrtf( dx * dx + dy * dy );
		}
		if (climbDist > 0.0f || diveStart > 0.0f)
		{
			if (m_ra3AttackHeightState == 0 && attacking && !getFlag( MAINTAIN_POS_IS_VALID ))
				m_ra3AttackHeightState = diveStart > 0.0f && dist2D <= diveStart ? 5 : 4;
			if (m_ra3AttackHeightState == 4)
			{
				if (!attacking)
					m_ra3AttackHeightState = 0;
				else if (diveStart > 0.0f && dist2D <= diveStart)
					m_ra3AttackHeightState = 5;
				else if (climbDist > 0.0f)
				{
					Real t = dist2D / climbDist;
					if (t < 0.0f) t = 0.0f; else if (t > 1.0f) t = 1.0f;
					return atkH + (prefH - atkH) * t;
				}
			}
			if (m_ra3AttackHeightState == 5)
			{
				if (!attacking || dist2D <= diveEnd)
					m_ra3AttackHeightState = 0;
				else if (diveStart > diveEnd)
				{
					Real t = (dist2D - diveEnd) / (diveStart - diveEnd);
					if (t < 0.0f) t = 0.0f; else if (t > 1.0f) t = 1.0f;
					return atkH + (prefH - atkH) * (1.0f - t);
				}
			}
		}
		else if (radius > 0.0f)
		{
			switch (m_ra3AttackHeightState)
			{
			case 0:
				if (!getFlag( MAINTAIN_POS_IS_VALID ) && attacking && dist2D < radius)
					m_ra3AttackHeightState = 1;
				break;
			case 1:
				if (!attacking)
					m_ra3AttackHeightState = 2;
				else
				{
					Real t = dist2D / radius;
					if (t < 0.0f) t = 0.0f; else if (t > 1.0f) t = 1.0f;
					return atkH + (prefH - atkH) * t;
				}
				break;
			case 2:
				{
					Real t = (dist2D / radius) * 2.0f;
					if (t >= 1.0f || !attacking)
					{
						m_ra3AttackHeightState = 0;
						return prefH;
					}
					if (t < 0.0f) t = 0.0f;
					return atkH + (prefH - atkH) * t;
				}
			default:
				m_ra3AttackHeightState = 0;
				break;
			}
		}
	}
	else
	{
		m_ra3AttackHeightState = 0;
	}

	if ((m_template->m_surfaces & LOCOMOTORSURFACE_AIR) != 0 && m_template->m_ra3LookAheadMult > 0.0f &&
		!obj->isEffectivelyDead() && !parkedOrLanding( obj, ai != nullptr && ai->isAttacking() ))
	{
		const PhysicsBehavior *physics = obj->getPhysics();
		Real curSpeed = physics != nullptr ? fabs( physics->getForwardSpeed2D() ) : 0.0f;
		if (RA3Mover::handles( obj, this ) && RA3AIUpdateInterface::fromAI( ai ) != nullptr && RA3AIUpdateInterface::fromAI( ai )->getRA3Mover() != nullptr)
			curSpeed = RA3AIUpdateInterface::fromAI( ai )->getRA3Mover()->getLoco().speed;
		const Real lookDist = m_template->m_ra3LookAheadMult * 15.0f * curSpeed;
		if (lookDist > 1.0f)
		{
			Region3D ext;
			TheTerrainLogic->getExtent( &ext );
			const Coord3D *dir = obj->getUnitDirectionVector2D();
			const Real ax = pos.x + dir->x * lookDist, ay = pos.y + dir->y * lookDist;
			const Real mx = pos.x + dir->x * (lookDist * 0.5f), my = pos.y + dir->y * (lookDist * 0.5f);
			Real aheadHt = surfaceHt;
			if (ax > ext.lo.x && ax < ext.hi.x && ay > ext.lo.y && ay < ext.hi.y)
				aheadHt = max( aheadHt, getSurfaceHtAtPt( ax, ay ) );
			if (mx > ext.lo.x && mx < ext.hi.x && my > ext.lo.y && my < ext.hi.y)
				aheadHt = max( aheadHt, getSurfaceHtAtPt( mx, my ) );
			const Real rise = aheadHt - surfaceHt;
			const Real tolSpeed = m_template->m_ra3TakeOffAndLandingSpeed > 0.0f ? m_template->m_ra3TakeOffAndLandingSpeed : m_template->m_takeOffAndLandingSpeed;
			if (rise > 0.0f && rise > tolSpeed)
			{
				Real slowFrames = ceilf( m_template->m_ra3TakeOffAndLandingSlowDownTime * 15.0f );
				if (slowFrames < 1.0f)
					slowFrames = 1.0f;
				if (outUsedLookAhead != nullptr)
					*outUsedLookAhead = TRUE;
				return prefH + rise / slowFrames;
			}
		}
	}
	return prefH;
}

//-------------------------------------------------------------------------------------------------
Bool RA3Locomotor::ra3ShouldSkipCircleForSpecialPower( const Object *obj ) const
{
	if (obj == nullptr || !ra3LocoXsdOn( obj ) || !m_template->m_ra3JetNoCircleWhileUsingSpecialPower)
		return FALSE;
	if (obj->getStatusBits().test( OBJECT_STATUS_IS_USING_ABILITY ))
		return TRUE;
	static const Int usingAbilityIdx = RA3WeaponStatuses::statusIndex( "USING_ABILITY" );
	if (usingAbilityIdx >= 0 && RA3WeaponStatuses::isOn( obj, usingAbilityIdx ))
		return TRUE;
	static const Int specActIdx = RA3WeaponStatuses::statusIndex( "SPECIALABILITY_ACTIVE" );
	if (specActIdx >= 0 && RA3WeaponStatuses::isOn( obj, specActIdx ))
		return TRUE;
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
void RA3Locomotor::maintainCurrentPositionWings( Object *obj, PhysicsBehavior *physics )
{
	DEBUG_ASSERTCRASH( getFlag( MAINTAIN_POS_IS_VALID ), ("invalid maintain pos") );
	physics->setTurning( TURN_NONE );
	if (ra3ShouldSkipCircleForSpecialPower( obj ))
	{
		Coord3D nullAccel;
		nullAccel.zero();
		physics->applyMotiveForce( &nullAccel );
		return;
	}
	// (7D02D0: above 0.0001, else it stands; CC3 1.9's 66465C: nor one that comes down to land)
	if (obj->isAboveTerrain() && !RA3SpecialAbilityUpdate::cc3ComingDown( obj ))
	{
		RA3AIUpdateInterface *wai = RA3AIUpdateInterface::of( obj );
		RA3Mover *mover = wai != nullptr ? wai->ra3MoverForHold() : nullptr;
		if (mover != nullptr)
		{
			Coord3D nullAccel;
			nullAccel.zero();
			physics->applyMotiveForce( &nullAccel );
			const BodyDamageType wbdt = obj->getBodyModule()->getDamageState();
			Real radius = ra3HoldRadius( m_template->m_circlingRadius );
			if (radius == 0.0f)
				radius = calcMinTurnRadius( wbdt, nullptr );
			Real aim = PI - PI / 16.0f;
			if (radius < 0.0f)
			{
				radius = -radius;
				aim = -aim;
			}
			const Coord3D *wpos = obj->getPosition();
			const Real wdx = m_maintainPos.x - wpos->x, wdy = m_maintainPos.y - wpos->y;
			const Bool facingOld = GGC_LOGIC_ENV("GGC_RA3_W_HOLDFACING_OLD") && GGC_LOGIC_ENV("GGC_RA3_W_HOLDFACING_OLD")[0] == '1';
			const Bool atCentre = facingOld ? (isNearlyZero( wdx ) && isNearlyZero( wdy )) : (fabs( wdx ) < 0.001f && fabs( wdy ) < 0.001f);
			Real a = atCentre ? (facingOld ? obj->getOrientation() : (obj->getOrientation() + PI)) : DETMATH_atan2( wdy, wdx );
			a += aim;
			const Real k = 0.75f * sqrtf( wdx * wdx + wdy * wdy ) + 0.25f * radius;
			Coord3D spot = m_maintainPos;
			spot.x += Cos( a ) * k;
			spot.y += Sin( a ) * k;
			const Bool speedOld = GGC_LOGIC_ENV("GGC_RA3_W_HOLDSPEED_OLD") && GGC_LOGIC_ENV("GGC_RA3_W_HOLDSPEED_OLD")[0] == '1';
			const Real topNow = getMaxSpeedForCondition( wbdt );
			Real want = m_template->m_ra3CirclingSpeed > 0.0f
				? ((speedOld ? topNow : getMaxSpeedForCondition( BODY_PRISTINE )) * m_template->m_ra3CirclingSpeed)
				: getMinSpeed();
			Real up = 0.0f, down = 0.0f;
			if (!speedOld)
			{
				if (want > topNow)
					want = topNow;
				RA3StepParams sp;
				sp.maxSpeed = topNow;
				sp.accelSeconds = m_template->m_ra3AccelerationSeconds;
				sp.brakeSeconds = m_template->m_ra3BrakingSeconds;
				sp.accelCap = m_maxAccel;
				sp.brakeCap = m_maxBraking;
				sp.stepsPerSecond = (Real)LOGICFRAMES_PER_SECOND;
				up = RA3MoverStep::accelPerStep( sp );
				down = RA3MoverStep::brakePerStep( sp );
			}
			Coord3D hoverAt;
			const RA3JetAIUpdate *wjet = wai->getRA3JetAIUpdate();
			if (wjet != nullptr && wjet->ra3Hover( &hoverAt ))
				spot = hoverAt;
			mover->holdStep( obj, spot, want, up, down );
			if (RA3PhysicsBehavior *ra3Phys = dynamic_cast<RA3PhysicsBehavior *>( physics ))
				ra3Phys->ra3WakeForMoverPose();
			ra3PlacePose( obj, mover );
			return;
		}
	}
	if (RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( obj ))
		ai->ra3MoverForHold()->ra3HoverStop();
	return;
}

//-------------------------------------------------------------------------------------------------
Bool RA3Locomotor::ra3OverWater744On()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_OVER_WATER_744_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

//-------------------------------------------------------------------------------------------------
void RA3Locomotor::ra3OverWater744( Object *obj )
{
	const Coord3D *at = obj->getPosition();
	const Bool underwater = TheTerrainLogic->isUnderwater( at->x, at->y );
	if (underwater == getFlag( OVER_WATER ))
		return;
	setFlag( OVER_WATER, underwater );
	if (underwater)
		obj->setModelConditionState( MODELCONDITION_OVER_WATER );
	else
		obj->clearModelConditionState( MODELCONDITION_OVER_WATER );
	RA3WeaponStatuses::set( obj, "OVER_WATER", underwater );
}
