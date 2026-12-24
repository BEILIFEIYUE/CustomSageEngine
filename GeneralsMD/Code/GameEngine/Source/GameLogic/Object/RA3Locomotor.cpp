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
#include "Common/SageObjectImport.h"
#include "Common/SageSettings/SageUnitAISettings.h"
#include "Common/TerrainTypes.h"
#include "Common/ThingTemplate.h"
#include "Common/UnitTrace.h"
#include "Common/Xfer.h"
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

Real calcSlowDownDist( Real curSpeed, Real desiredSpeed, Real maxBraking )
{
	const Real delta = curSpeed - desiredSpeed;
	if (delta <= 0.0f)
		return 0.0f;
	const Real dist = (sqr( delta ) / fabs( maxBraking )) * 0.5f;
	const Real kFudge = 1.05f;
	return dist * kFudge;
}

inline Bool isNearlyZero( Real a )
{
	const Real kTinyEpsilon = 0.001f;
	return fabs( a ) < kTinyEpsilon;
}

Real tryToRotateVector3D( Real maxAngle, const Vector3 &inCurDir, const Vector3 &inGoalDir, Vector3 &actualDir )
{
	if (isNearlyZero( maxAngle ))
	{
		actualDir = inCurDir;
		return 0.0f;
	}
	Vector3 curDir = inCurDir;
	curDir.Normalize();
	Vector3 goalDir = inGoalDir;
	goalDir.Normalize();

	const Real cosine = Vector3::Dot_Product( curDir, goalDir );
	Real angleBetween = (Real)ACos( clamp( -1.0f, cosine, 1.0f ) );
	if (maxAngle < 0.0f)
	{
		maxAngle = -maxAngle * angleBetween;
		if (isNearlyZero( maxAngle ))
		{
			actualDir = inCurDir;
			return 0.0f;
		}
	}
	if (fabs( angleBetween ) <= maxAngle)
	{
		actualDir = goalDir;
	}
	else
	{
		Vector3 objCrossGoal;
		Vector3::Normalized_Cross_Product( curDir, goalDir, &objCrossGoal );
		angleBetween = maxAngle;
		Matrix3D rotMtx( objCrossGoal, angleBetween );
		actualDir = rotMtx.Rotate_Vector( curDir );
	}
	return angleBetween;
}

Real tryToOrientInThisDirection3D( Object *obj, Real maxTurnRate, const Vector3 &desiredDir )
{
	Vector3 actualDir;
	const Real relAngle = tryToRotateVector3D( maxTurnRate, obj->getTransformMatrix()->Get_X_Vector(), desiredDir, actualDir );
	if (relAngle != 0.0f)
	{
		Vector3 objPos( obj->getPosition()->x, obj->getPosition()->y, obj->getPosition()->z );
		Matrix3D newXform;
		newXform.buildTransformMatrix( objPos, actualDir );
		obj->setTransformMatrix( &newXform );
	}
	return relAngle;
}

void calcDirectionToApplyThrust( const Object *obj, const PhysicsBehavior *physics,
                                 const Coord3D &ingoalPos, Real maxAccel, Vector3 &goalDir )
{
	Vector3 objPos( obj->getPosition()->x, obj->getPosition()->y, obj->getPosition()->z );
	Vector3 goalPos( ingoalPos.x, ingoalPos.y, ingoalPos.z );
	Vector3 vecToGoal = goalPos - objPos;
	if (isNearlyZero( vecToGoal.Length2() ))
	{
		goalDir = obj->getTransformMatrix()->Get_X_Vector();
		return;
	}
	Vector3 curVel( physics->getVelocity()->x, physics->getVelocity()->y, physics->getVelocity()->z );
	curVel.Z += TheGlobalData->m_gravity;

	Bool foundSolution = FALSE;
	const Real distToGoalSqr = vecToGoal.Length2();
	const Real distToGoal = sqrt( distToGoalSqr );
	const Real curVelMagSqr = curVel.Length2();
	const Real curVelMag = sqrt( curVelMagSqr );
	const Real maxAccelSqr = sqr( maxAccel );
	const Real denom = curVelMagSqr - maxAccelSqr;
	if (!isNearlyZero( denom ))
	{
		Real t = (distToGoal * (curVelMag + maxAccel)) / denom;
		const Real t2 = (distToGoal * (curVelMag - maxAccel)) / denom;
		if (t >= 0.0f || t2 >= 0.0f)
		{
			if (t < 0.0f || (t2 >= 0.0f && t2 < t))
				t = t2;
			if (!isNearlyZero( t ))
			{
				goalDir.X = (vecToGoal.X / (0.5f * maxAccel * t * t)) - ((2.0f * curVel.X) / (maxAccel * t));
				goalDir.Y = (vecToGoal.Y / (0.5f * maxAccel * t * t)) - ((2.0f * curVel.Y) / (maxAccel * t));
				goalDir.Z = (vecToGoal.Z / (0.5f * maxAccel * t * t)) - ((2.0f * curVel.Z) / (maxAccel * t));
				goalDir.Normalize();
				foundSolution = TRUE;
			}
		}
	}
	if (!foundSolution)
	{
		goalDir = vecToGoal;
		goalDir.Normalize();
	}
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

void ra3FacingLog( const Object *obj, Real to, const char *who )
{
	static const UnsignedInt s_id = getenv("GGC_RA3_FACING_LOG") ? (UnsignedInt)atoi( getenv("GGC_RA3_FACING_LOG") ) : 0u;
	if (s_id == 0u || obj == nullptr || (UnsignedInt)obj->getID() != s_id)
		return;
	Real d = to - obj->getOrientation();
	while (d > PI)
		d -= 2.0f * PI;
	while (d < -PI)
		d += 2.0f * PI;
	if (fabs( d ) > PI / 6.0f)
		fprintf( stderr, "[facing] f%u %u %s: %.0f -> %.0f degrees\n",
			TheGameLogic->getFrame(), (unsigned)obj->getID(), who,
			obj->getOrientation() * 180.0f / PI, to * 180.0f / PI );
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
	const XferVersion currentVersion = 1;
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
Bool RA3Locomotor::ra3StartTurn( Object *obj, PhysicsBehavior *physics, const Coord3D &goalPos, Bool skip )
{
	const Real dx = goalPos.x - obj->getPosition()->x;
	const Real dy = goalPos.y - obj->getPosition()->y;
	if (skip || (fabs( dx ) < 0.1f && fabs( dy ) < 0.1f))
	{
		m_ra3StartTurn = FALSE;
		return FALSE;
	}
	const Real rel = stdAngleDiff( DETMATH_atan2( dy, dx ), obj->getOrientation() );
	if (fabs( rel ) < PI / 20.0f)
	{
		obj->setOrientation( normalizeAngle( obj->getOrientation() + rel ) );
		m_ra3StartTurn = FALSE;
		return FALSE;
	}
	const Real speed = physics->getForwardSpeed2D();
	const Real braking = getBraking();
	physics->scrubVelocity2D( speed > braking ? speed - braking : 0.0f );
	const PhysicsTurningType turning = rotateTowardsPosition( obj, goalPos );
	physics->setTurning( turning );
	if (turning == TURN_NONE)
		m_ra3StartTurn = FALSE;
	return TRUE;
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
Real RA3Locomotor::getMinTurnSpeed() const
{
	return getActualMinTurnSpeed();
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
Real RA3Locomotor::getBraking() const
{
	Real braking = m_baseBraking;
	if (braking > m_maxBraking)
		braking = m_maxBraking;
	return braking;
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
	if (ra3MoveAllOn())
	{
		// (7DB200) the data's MinSpeed over the frames a second (75CC10); while it attacks it turns where it is. So does one lining up
		// with its pad: that state (RA3JetParkOrientState) is Zero Hour's and holds it there; the original has none like it
		const AIUpdateInterface *turnAi = obj->getAI();
		const RA3JetAIUpdate *jet = RA3JetAIUpdate::of( obj );
		minSpeed = m_template->m_ra3MinSpeed / (Real)LOGICFRAMES_PER_SECOND;
		if ((turnAi != nullptr && turnAi->isAttacking()) || (jet != nullptr && jet->friend_isTakeoffOrLandingInProgress()))
			minSpeed = 0.0f;
	}
	if (minSpeed > 0.0f)
	{
		Coord3D desiredPos = *obj->getPosition();
		desiredPos.x += Cos( goalAngle ) * minSpeed * 2.0f;
		desiredPos.y += Sin( goalAngle ) * minSpeed * 2.0f;
		RA3AIUpdateInterface *ai = ra3MoveAllOn() ? RA3AIUpdateInterface::of( obj ) : nullptr;
		if (ai != nullptr)
		{
			locoUpdate_ra3Mover( obj, ai->ra3MoverForHold(), minSpeed, 99999.0f, FALSE, &desiredPos );
			return;
		}
		Bool blocked = FALSE;
		locoUpdate_moveTowardsPosition( obj, desiredPos, 99999.0f, minSpeed, &blocked );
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
void RA3Locomotor::locoUpdate_moveTowardsPosition( Object *obj, const Coord3D &goalPos,
                                                   Real onPathDistToGoal, Real desiredSpeed, Bool *blocked )
{
	setFlag( MAINTAIN_POS_IS_VALID, FALSE );
	ra3HoldLeave();
	if (UnitTrace::g_enabled)
		UnitTrace::locoMove( obj, goalPos, onPathDistToGoal, desiredSpeed );

	const BodyDamageType bdt = obj->getBodyModule()->getDamageState();
	const Real maxSpeed = getMaxSpeedForCondition( bdt );
	if (desiredSpeed > maxSpeed)
		desiredSpeed = maxSpeed;

	const Real distToStopAtMaxSpeed = (maxSpeed / getBraking()) * (maxSpeed) / 2.0f;
	if (onPathDistToGoal > PATHFIND_CELL_SIZE_F && onPathDistToGoal > distToStopAtMaxSpeed)
	{
		setFlag( IS_BRAKING, FALSE );
		m_brakingFactor = 1.0f;
	}
	PhysicsBehavior *physics = obj->getPhysics();
	if (physics == nullptr)
	{
		if (ra3NoPhysicsMoveOn())
		{
			ra3StepWithoutPhysics( obj, goalPos, desiredSpeed );
			return;
		}
		DEBUG_CRASH(( "you can only apply RA3Locomotors to objects with Physics" ));
		return;
	}
	if (physics->getIsStunned())
		return;

	if (!BitIsSet( m_template->m_surfaces, LOCOMOTORSURFACE_AIR ) &&
	    !TheAI->pathfinder()->validMovementTerrain( obj->getLayer(), m_template->m_surfaces, obj->getPosition() ) &&
	    !getFlag( ALLOW_INVALID_POSITION ))
	{
		if (fixInvalidPosition( obj, physics ))
			return;
	}

	Real dx = goalPos.x - obj->getPosition()->x;
	Real dy = goalPos.y - obj->getPosition()->y;
	Real dz = goalPos.z - obj->getPosition()->z;
	Real dist = sqrt( dx * dx + dy * dy );
	if (dist > onPathDistToGoal)
	{
		if (!obj->isKindOf( KINDOF_PROJECTILE ) && dist > 2.0f * onPathDistToGoal)
			setFlag( IS_BRAKING, TRUE );
		onPathDistToGoal = dist;
	}

	Bool treatAsAirborne = FALSE;
	Coord3D pos = *obj->getPosition();
	Real heightAboveSurface = pos.z - TheTerrainLogic->getLayerHeight( pos.x, pos.y, obj->getLayer() );
	Real seaZ;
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
		const Bool surfaceRelOld = GGC_LOGIC_ENV("GGC_RA3_SURFACEREL_OLD") && GGC_LOGIC_ENV("GGC_RA3_SURFACEREL_OLD")[0] == '1';
		Real waterZ, floorZ;
		if (!surfaceRelOld && TheTerrainLogic->isUnderwater( pos.x, pos.y, &waterZ, &floorZ ))
			heightAboveSurface = pos.z - waterZ;
	}

	if (obj->getStatusBits().test( OBJECT_STATUS_DECK_HEIGHT_OFFSET ))
		heightAboveSurface -= obj->getCarrierDeckHeight();

	if (heightAboveSurface > -(3 * 3) * TheGlobalData->m_gravity)
		treatAsAirborne = TRUE;

	Coord3D nullAccel;
	nullAccel.zero();
	physics->applyMotiveForce( &nullAccel );

	if (*blocked)
	{
		if (desiredSpeed > physics->getVelocityMagnitude())
			*blocked = FALSE;
		if (treatAsAirborne && BitIsSet( m_template->m_surfaces, LOCOMOTORSURFACE_AIR ))
			*blocked = FALSE;
	}

	if (*blocked)
	{
		physics->scrubVelocity2D( desiredSpeed );
		const Real turnRate = getMaxTurnRate( obj->getBodyModule()->getDamageState() );
		if (m_template->m_wanderWidthFactor == 0.0f)
			*blocked = (TURN_NONE != rotateObjAroundLocoPivot( obj, goalPos, turnRate ));
		handleBehaviorZ( obj, physics, goalPos );
		return;
	}

	if (m_template->m_appearance == LOCO_WINGS && !isRA3Vertical())
		setFlag( IS_BRAKING, FALSE );

	const Bool wasBraking = obj->getStatusBits().test( OBJECT_STATUS_BRAKING );
	static const Int locoLog = getenv("GGC_RA3_LOCOLOG") ? atoi( getenv("GGC_RA3_LOCOLOG") ) : 0;
	if (locoLog && (Int)obj->getID() == locoLog)
		fprintf( stderr, "[ra3loco] frame %u at %.2f %.2f facing %.4f vel %.3f %.3f fwd %.3f want %.3f dist %.1f braking %d/%d air %d h %.2f start %d\n",
			TheGameLogic->getFrame(), obj->getPosition()->x, obj->getPosition()->y, obj->getOrientation(),
			physics->getVelocity()->x, physics->getVelocity()->y, physics->getForwardSpeed2D(), desiredSpeed, onPathDistToGoal,
			(int)wasBraking, (int)getFlag( IS_BRAKING ), (int)treatAsAirborne, heightAboveSurface, (int)m_ra3StartTurn );

	physics->setTurning( TURN_NONE );
	const RA3AIUpdateInterface *reverseAI = m_template->m_ra3CanReverseMove ? RA3AIUpdateInterface::of( obj ) : nullptr;
	const Bool reverse = reverseAI && reverseAI->isRA3ReverseMove() && m_template->m_appearance != LOCO_WINGS &&
	                     m_template->m_appearance != LOCO_THRUST;
	const Bool turningOnSpot = m_ra3StartTurn && !RA3Mover::handles( obj, this ) &&
		ra3StartTurn( obj, physics, goalPos, reverse || treatAsAirborne );
	if (!turningOnSpot && reverse && (getAllowMotiveForceWhileAirborne() || !treatAsAirborne))
		moveTowardsPositionReverse( obj, physics, goalPos, onPathDistToGoal, desiredSpeed * m_template->m_ra3ReverseMoveSpeed );
	if (!turningOnSpot && !reverse && (getAllowMotiveForceWhileAirborne() || !treatAsAirborne))
	{
		switch (m_template->m_appearance)
		{
		case LOCO_LEGS_TWO:
			moveTowardsPositionLegs( obj, physics, goalPos, onPathDistToGoal, desiredSpeed );
			break;
		case LOCO_CLIMBER:
			moveTowardsPositionClimb( obj, physics, goalPos, onPathDistToGoal, desiredSpeed );
			break;
		case LOCO_WHEELS_FOUR:
		case LOCO_MOTORCYCLE:
			moveTowardsPositionWheels( obj, physics, goalPos, onPathDistToGoal, desiredSpeed );
			break;
		case LOCO_TREADS:
			moveTowardsPositionTreads( obj, physics, goalPos, onPathDistToGoal, desiredSpeed );
			break;
		case LOCO_HOVER:
			moveTowardsPositionHover( obj, physics, goalPos, onPathDistToGoal, desiredSpeed );
			break;
		case LOCO_WINGS:
			if (isRA3Vertical())
				moveTowardsPositionHover( obj, physics, goalPos, onPathDistToGoal, desiredSpeed );
			else
			{
				m_ra3WingsMove = TRUE;
				moveTowardsPositionWings( obj, physics, goalPos, onPathDistToGoal, desiredSpeed );
				m_ra3WingsMove = FALSE;
			}
			break;
		case LOCO_THRUST:
			moveTowardsPositionThrust( obj, physics, goalPos, onPathDistToGoal, desiredSpeed );
			break;
		case LOCO_OTHER:
		default:
			moveTowardsPositionOther( obj, physics, goalPos, onPathDistToGoal, desiredSpeed );
			break;
		}
	}
	if (getAllowMotiveForceWhileAirborne() || !treatAsAirborne)
	{
		if (ra3OverWater744On() && m_template->m_appearance != LOCO_HOVER)
			ra3OverWater744( obj );
		else if (m_template->m_appearance != LOCO_HOVER)
		{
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

	handleBehaviorZ( obj, physics, goalPos );
	obj->setStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_BRAKING ), getFlag( IS_BRAKING ) );

	if (wasBraking)
	{
		const Real kMinVel = PATHFIND_CELL_SIZE_F / (Real)LOGICFRAMES_PER_SECOND;
		Coord3D curPos = *obj->getPosition();
		if (obj->isKindOf( KINDOF_PROJECTILE ))
		{
			obj->setStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_BRAKING ) );
			dist = sqrt( dx * dx + dy * dy + dz * dz );
			Real vel = physics->getVelocityMagnitude();
			if (vel < kMinVel)
				vel = kMinVel;
			if (vel > dist)
				vel = dist;
			if (dist > 0.001f)
			{
				dist = 1.0f / dist;
				dx *= dist;
				dy *= dist;
				dz *= dist;
				curPos.x += dx * vel;
				curPos.y += dy * vel;
				curPos.z += dz * vel;
			}
		}
		else if (dist > 0.001f)
		{
			Real vel = fabs( physics->getForwardSpeed2D() );
			if (vel < kMinVel)
				vel = kMinVel;
			const Bool crawlOld = GGC_LOGIC_ENV("GGC_RA3_BRAKE_CRAWL_OLD") && GGC_LOGIC_ENV("GGC_RA3_BRAKE_CRAWL_OLD")[0] == '1';
			if (!crawlOld && !RA3Mover::handles( obj, this ) &&
			    getBraking() >= maxSpeed && vel < maxSpeed)
				vel = maxSpeed;
			if (vel > dist)
				vel = dist;
			dist = 1.0f / dist;
			dx *= dist;
			dy *= dist;
			curPos.x += dx * vel;
			curPos.y += dy * vel;
		}
		obj->setPosition( &curPos );
	}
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
void RA3Locomotor::ra3StepWithoutPhysics( Object *obj, const Coord3D &goalPos, Real desiredSpeed )
{
	Coord3D to = *obj->getPosition();
	const Real dx = goalPos.x - to.x, dy = goalPos.y - to.y;
	const Real dist = sqrtf( dx * dx + dy * dy );
	if (dist > 0.0f && desiredSpeed > 0.0f)
	{
		const Real step = desiredSpeed < dist ? desiredSpeed : dist;
		to.x += dx / dist * step;
		to.y += dy / dist * step;
		obj->setOrientation( DETMATH_atan2( dy, dx ) );
	}
	switch (m_template->m_behaviorZ)
	{
	case Z_SURFACE_RELATIVE_HEIGHT:
	case Z_FIXED_SURFACE_RELATIVE_HEIGHT:
		to.z = getSurfaceHtAtPt( to.x, to.y ) + m_template->m_preferredHeight;
		break;
	case Z_ABSOLUTE_HEIGHT:
	case Z_FIXED_ABSOLUTE_HEIGHT:
		to.z = m_template->m_preferredHeight;
		break;
	default:
		break;
	}
	obj->setPosition( &to );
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
Bool RA3Locomotor::ra3MoveAllOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_MOVE_PHYS_OLD");
	return !(old != nullptr && old[0] == '1');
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
		if (heightAboveSurface > -(3 * 3) * TheGlobalData->m_gravity)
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
void RA3Locomotor::moveTowardsPositionTreads( Object *obj, PhysicsBehavior *physics, const Coord3D &goalPos, Real onPathDistToGoal, Real desiredSpeed )
{
	const BodyDamageType bdt = obj->getBodyModule()->getDamageState();
	const Real maxSpeed = getMaxSpeedForCondition( bdt );
	if (desiredSpeed > maxSpeed)
		desiredSpeed = maxSpeed;
	const Real maxAcceleration = getMaxAcceleration( bdt );

	Real relAngle = 0.0f;
	const PhysicsTurningType rotating = rotateTowardsPosition( obj, goalPos, &relAngle );
	physics->setTurning( rotating );

	Real angleCoeff = (Real)fabs( relAngle ) / (PI / 4.0f);
	if (angleCoeff > 1.0f)
		angleCoeff = 1.0f;

	const Real dx = obj->getPosition()->x - goalPos.x;
	const Real dy = obj->getPosition()->y - goalPos.y;
	Real goalSpeed = (1.0f - angleCoeff) * desiredSpeed;

	const Real actualSpeed = physics->getForwardSpeed2D();
	const Real slowDownTime = actualSpeed / getBraking();
	const Real slowDownDist = (actualSpeed / 1.50f) * slowDownTime;

	if (sqr( dx ) + sqr( dy ) < sqr( 2.0f * PATHFIND_CELL_SIZE_F ) && angleCoeff > 0.05f)
		goalSpeed = actualSpeed * 0.6f;

	if (onPathDistToGoal < slowDownDist && !getFlag( IS_BRAKING ) && !getFlag( NO_SLOW_DOWN_AS_APPROACHING_DEST ))
	{
		setFlag( IS_BRAKING, TRUE );
		m_brakingFactor = 1.1f;
	}
	if (onPathDistToGoal > PATHFIND_CELL_SIZE_F && onPathDistToGoal > 2.0f * slowDownDist)
		setFlag( IS_BRAKING, FALSE );

	if (getFlag( IS_BRAKING ))
	{
		m_brakingFactor = slowDownDist / onPathDistToGoal;
		m_brakingFactor *= m_brakingFactor;
		if (m_brakingFactor > kMaxBrakingFactor)
			m_brakingFactor = kMaxBrakingFactor;
		if (slowDownDist > onPathDistToGoal)
		{
			goalSpeed = actualSpeed - getBraking();
			if (goalSpeed < 0.0f)
				goalSpeed = 0.0f;
		}
		else if (slowDownDist > onPathDistToGoal * 0.75f)
		{
			goalSpeed = actualSpeed - getBraking() / 2.0f;
			if (goalSpeed < 0.0f)
				goalSpeed = 0.0f;
		}
		else
		{
			goalSpeed = actualSpeed;
		}
	}

	const Real speedDelta = goalSpeed - actualSpeed;
	if (speedDelta != 0.0f)
	{
		const Real mass = physics->getMass();
		const Real acceleration = (speedDelta > 0.0f) ? maxAcceleration : -m_brakingFactor * getBraking();
		Real accelForce = mass * acceleration;
		const Real maxForceNeeded = mass * speedDelta;
		if (fabs( accelForce ) > fabs( maxForceNeeded ))
			accelForce = maxForceNeeded;

		const Coord3D *dir = obj->getUnitDirectionVector2D();
		Coord3D force;
		force.x = accelForce * dir->x;
		force.y = accelForce * dir->y;
		force.z = 0.0f;
		physics->applyMotiveForce( &force );
	}
}

//-------------------------------------------------------------------------------------------------
void RA3Locomotor::moveTowardsPositionReverse( Object *obj, PhysicsBehavior *physics, const Coord3D &goalPos, Real onPathDistToGoal, Real desiredSpeed )
{
	const BodyDamageType bdt = obj->getBodyModule()->getDamageState();
	const Real maxSpeed = getMaxSpeedForCondition( bdt );
	if (desiredSpeed > maxSpeed)
		desiredSpeed = maxSpeed;
	const Real maxAcceleration = getMaxAcceleration( bdt );

	const Coord3D *pos = obj->getPosition();
	Coord3D behind = *pos;
	behind.x -= goalPos.x - pos->x;
	behind.y -= goalPos.y - pos->y;
	Real relAngle = 0.0f;
	const PhysicsTurningType rotating = rotateTowardsPosition( obj, behind, &relAngle );
	physics->setTurning( rotating );

	Real angleCoeff = (Real)fabs( relAngle ) / (PI / 4.0f);
	if (angleCoeff > 1.0f)
		angleCoeff = 1.0f;
	Real goalSpeed = (1.0f - angleCoeff) * desiredSpeed;

	Real backSpeed = -physics->getForwardSpeed2D();
	if (backSpeed < 0.0f)
		backSpeed = 0.0f;
	const Real slowDownTime = backSpeed / getBraking();
	const Real slowDownDist = (backSpeed / 1.50f) * slowDownTime;
	if (onPathDistToGoal < slowDownDist)
	{
		goalSpeed = backSpeed - getBraking();
		if (goalSpeed < 0.0f)
			goalSpeed = 0.0f;
	}

	const Real speedDelta = goalSpeed - backSpeed;
	if (speedDelta != 0.0f)
	{
		const Real mass = physics->getMass();
		const Real acceleration = (speedDelta > 0.0f) ? maxAcceleration : -getBraking();
		Real accelForce = mass * acceleration;
		const Real maxForceNeeded = mass * speedDelta;
		if (fabs( accelForce ) > fabs( maxForceNeeded ))
			accelForce = maxForceNeeded;
		const Coord3D *dir = obj->getUnitDirectionVector2D();
		Coord3D force;
		force.x = -accelForce * dir->x;
		force.y = -accelForce * dir->y;
		force.z = 0.0f;
		physics->applyMotiveForce( &force );
	}
}

//-------------------------------------------------------------------------------------------------
void RA3Locomotor::moveTowardsPositionWheels( Object *obj, PhysicsBehavior *physics, const Coord3D &goalPos, Real onPathDistToGoal, Real desiredSpeed )
{
	const BodyDamageType bdt = obj->getBodyModule()->getDamageState();
	const Real maxSpeed = getMaxSpeedForCondition( bdt );
	const Real maxTurnRate = getMaxTurnRate( bdt );
	const Real maxAcceleration = getMaxAcceleration( bdt );
	if (desiredSpeed > maxSpeed)
		desiredSpeed = maxSpeed;

	Real turnSpeed = getMinTurnSpeed();
	const Real angle = obj->getOrientation();
	Real desiredAngle = DETMATH_atan2( goalPos.y - obj->getPosition()->y, goalPos.x - obj->getPosition()->x );
	Real relAngle = stdAngleDiff( desiredAngle, angle );

	Bool moveBackwards = FALSE;
	if (turnSpeed < maxSpeed / 4.0f)
		turnSpeed = maxSpeed / 4.0f;

	Real actualSpeed = physics->getForwardSpeed2D();
	Bool do3pointTurn = FALSE;
	if (actualSpeed == 0.0f)
	{
		setFlag( MOVING_BACKWARDS, FALSE );
		if (m_template->m_canMoveBackward && fabs( relAngle ) > PI / 2.0f)
		{
			setFlag( MOVING_BACKWARDS, TRUE );
			setFlag( DOING_THREE_POINT_TURN, onPathDistToGoal > 5.0f * obj->getGeometryInfo().getMajorRadius() );
		}
	}
	if (getFlag( MOVING_BACKWARDS ))
	{
		if (fabs( relAngle ) < PI / 2.0f)
		{
			moveBackwards = FALSE;
			setFlag( MOVING_BACKWARDS, FALSE );
		}
		else
		{
			moveBackwards = TRUE;
			setFlag( DOING_THREE_POINT_TURN, onPathDistToGoal > 5.0f * obj->getGeometryInfo().getMajorRadius() );
			do3pointTurn = getFlag( DOING_THREE_POINT_TURN );
			if (!do3pointTurn)
			{
				desiredAngle = stdAngleDiff( desiredAngle, PI );
				relAngle = stdAngleDiff( desiredAngle, angle );
			}
		}
	}

	if ((Real)fabs( relAngle ) > (PI / 20.0f) && desiredSpeed > turnSpeed)
		desiredSpeed = turnSpeed;

	Real goalSpeed = desiredSpeed;
	if (moveBackwards)
		actualSpeed = -actualSpeed;

	const Real slowDownTime = actualSpeed / getBraking() + 1.0f;
	const Real slowDownDist = (actualSpeed / 1.5f) * slowDownTime + actualSpeed;
	Real effectiveSlowDownDist = slowDownDist;
	if (effectiveSlowDownDist < 1.0f * PATHFIND_CELL_SIZE)
		effectiveSlowDownDist = 1.0f * PATHFIND_CELL_SIZE;

	const Real kProjectFrames = LOGICFRAMES_PER_SECOND / 2.0f;
	if (fabs( relAngle ) > (PI / 12.0f))
	{
		const Real distance = kProjectFrames * (goalSpeed + actualSpeed) / 2.0f;
		Real targetAngle = obj->getOrientation();
		Real turnFactor = ((goalSpeed + actualSpeed) / 2.0f) / turnSpeed;
		if (turnFactor > 1.0f)
			turnFactor = 1.0f;
		const Real turnAmount = kProjectFrames * turnFactor * maxTurnRate / 4.0f;
		targetAngle += (relAngle < 0.0f) ? -turnAmount : turnAmount;

		Coord3D offset;
		offset.x = Cos( targetAngle ) * distance;
		offset.y = Sin( targetAngle ) * distance;
		offset.z = 0.0f;
		const Coord3D *pos = obj->getPosition();
		Coord3D nextPos = { pos->x + offset.x, pos->y + offset.y, pos->z };
		Coord3D halfPos = { pos->x + offset.x / 2.0f, pos->y + offset.y / 2.0f, pos->z };

		if (!TheAI->pathfinder()->validMovementTerrain( obj->getLayer(), m_template->m_surfaces, &halfPos ) ||
		    !TheAI->pathfinder()->validMovementTerrain( obj->getLayer(), m_template->m_surfaces, &nextPos ))
		{
			const PhysicsTurningType rotating = rotateTowardsPosition( obj, goalPos );
			physics->setTurning( rotating );
			Coord3D force;
			force.zero();
			physics->applyMotiveForce( &force );
			return;
		}
	}

	if (onPathDistToGoal < effectiveSlowDownDist && !getFlag( IS_BRAKING ) && !getFlag( NO_SLOW_DOWN_AS_APPROACHING_DEST ))
	{
		setFlag( IS_BRAKING, TRUE );
		m_brakingFactor = 1.1f;
	}
	if (onPathDistToGoal > PATHFIND_CELL_SIZE_F && onPathDistToGoal > 2.0f * slowDownDist)
		setFlag( IS_BRAKING, FALSE );

	if (onPathDistToGoal > kDonutDistance)
		m_donutTimer = TheGameLogic->getFrame() + (UnsignedInt)(kDonutTimeDelaySeconds * LOGICFRAMES_PER_SECOND);
	else if (m_donutTimer < TheGameLogic->getFrame())
		setFlag( IS_BRAKING, TRUE );

	if (getFlag( IS_BRAKING ))
	{
		m_brakingFactor = 1.0f;
		if (slowDownDist > onPathDistToGoal)
		{
			goalSpeed = actualSpeed - getBraking();
			if (goalSpeed < 0.0f)
				goalSpeed = 0.0f;
		}
		else if (slowDownDist > onPathDistToGoal * 0.75f)
		{
			goalSpeed = actualSpeed - getBraking() / 2.0f;
			if (goalSpeed < 0.0f)
				goalSpeed = 0.0f;
		}
		else
		{
			goalSpeed = actualSpeed;
		}
	}

	Real turnFactor = actualSpeed / turnSpeed;
	if (turnFactor < 0.0f)
		turnFactor = -turnFactor;
	if (turnFactor > 1.0f)
		turnFactor = 1.0f;
	const Real turnAmount = turnFactor * maxTurnRate;

	PhysicsTurningType rotating;
	if (moveBackwards && !do3pointTurn)
	{
		Coord3D backwardPos = *obj->getPosition();
		backwardPos.x += -(goalPos.x - obj->getPosition()->x);
		backwardPos.y += -(goalPos.y - obj->getPosition()->y);
		rotating = rotateObjAroundLocoPivot( obj, backwardPos, turnAmount );
	}
	else
	{
		rotating = rotateObjAroundLocoPivot( obj, goalPos, turnAmount );
	}
	physics->setTurning( rotating );

	Real speedDelta = moveBackwards ? (-goalSpeed + actualSpeed) : (goalSpeed - actualSpeed);
	if (speedDelta != 0.0f)
	{
		const Real mass = physics->getMass();
		Real acceleration;
		if (moveBackwards)
			acceleration = (speedDelta < 0.0f) ? -maxAcceleration : m_brakingFactor * getBraking();
		else
			acceleration = (speedDelta > 0.0f) ? maxAcceleration : -m_brakingFactor * getBraking();
		Real accelForce = mass * acceleration;
		const Real maxForceNeeded = mass * speedDelta;
		if (fabs( accelForce ) > fabs( maxForceNeeded ))
			accelForce = maxForceNeeded;

		const Coord3D *dir = obj->getUnitDirectionVector2D();
		Coord3D force;
		force.x = accelForce * dir->x;
		force.y = accelForce * dir->y;
		force.z = 0.0f;
		physics->applyMotiveForce( &force );
	}
}

//-------------------------------------------------------------------------------------------------
Bool RA3Locomotor::fixInvalidPosition( Object *obj, PhysicsBehavior *physics )
{
	if (obj->isKindOf( KINDOF_DOZER ))
		return FALSE;

	Int dx = 0;
	Int dy = 0;
	for (Int j = -1; j < 2; ++j)
	{
		for (Int i = -1; i < 2; ++i)
		{
			Coord3D thePos = *obj->getPosition();
			thePos.x += i * PATHFIND_CELL_SIZE_F;
			thePos.y += j * PATHFIND_CELL_SIZE_F;
			if (!TheAI->pathfinder()->validMovementTerrain( obj->getLayer(), m_template->m_surfaces, &thePos ))
			{
				if (i < 0) dx += 1;
				if (i > 0) dx -= 1;
				if (j < 0) dy += 1;
				if (j > 0) dy -= 1;
			}
		}
	}
	if (dx || dy)
	{
		Coord3D correction;
		correction.x = dx * physics->getMass() / 5.0f;
		correction.y = dy * physics->getMass() / 5.0f;
		correction.z = 0.0f;

		Coord3D correctionNormalized = correction;
		correctionNormalized.normalize();

		const Coord3D velocity = *physics->getVelocity();
		Real dot = (velocity.x * correctionNormalized.x) + (velocity.y * correctionNormalized.y);
		if (dot > 0.25f)
			return FALSE;
		if (dot < 0.0f)
		{
			dot = sqrt( -dot );
			correctionNormalized.x *= dot * physics->getMass();
			correctionNormalized.y *= dot * physics->getMass();
			physics->applyMotiveForce( &correctionNormalized );
		}
		physics->applyMotiveForce( &correction );
		return TRUE;
	}
	return FALSE;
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
void RA3Locomotor::moveTowardsPositionLegs( Object *obj, PhysicsBehavior *physics, const Coord3D &goalPos, Real onPathDistToGoal, Real desiredSpeed )
{
	if (getIsDownhillOnly() && obj->getPosition()->z < goalPos.z)
		return;

	const Real maxAcceleration = getMaxAcceleration( obj->getBodyModule()->getDamageState() );
	const Real maxSpeed = getMaxSpeedForCondition( obj->getBodyModule()->getDamageState() );
	if (desiredSpeed > maxSpeed)
		desiredSpeed = maxSpeed;

	const Real actualSpeed = physics->getForwardSpeed2D();
	const Real angle = obj->getOrientation();
	Real desiredAngle = DETMATH_atan2( goalPos.y - obj->getPosition()->y, goalPos.x - obj->getPosition()->x );

	if (m_template->m_wanderWidthFactor != 0.0f)
	{
		const Real angleLimit = (PI / 8.0f) * m_template->m_wanderWidthFactor;
		if (getFlag( OFFSET_INCREASING ))
		{
			m_angleOffset += m_offsetIncrement * actualSpeed;
			if (m_angleOffset > angleLimit)
				setFlag( OFFSET_INCREASING, FALSE );
		}
		else
		{
			m_angleOffset -= m_offsetIncrement * actualSpeed;
			if (m_angleOffset < -angleLimit)
				setFlag( OFFSET_INCREASING, TRUE );
		}
		desiredAngle = normalizeAngle( desiredAngle + m_angleOffset );
	}

	const Real relAngle = stdAngleDiff( desiredAngle, angle );
	locoUpdate_moveTowardsAngle( obj, desiredAngle );

	Real angleCoeff = (Real)fabs( relAngle ) / (PI / 4.0f);
	if (angleCoeff > 1.0f)
		angleCoeff = 1.0f;

	Real goalSpeed = (1.0f - angleCoeff) * desiredSpeed;
	const Real slowDownDist = calcSlowDownDist( actualSpeed, getMinSpeed(), getBraking() );
	if (onPathDistToGoal < slowDownDist && !getFlag( NO_SLOW_DOWN_AS_APPROACHING_DEST ))
		goalSpeed = getMinSpeed();

	const Real speedDelta = goalSpeed - actualSpeed;
	if (speedDelta != 0.0f)
	{
		const Real mass = physics->getMass();
		const Real acceleration = (speedDelta > 0.0f) ? maxAcceleration : -getBraking();
		Real accelForce = mass * acceleration;
		const Real maxForceNeeded = mass * speedDelta;
		if (fabs( accelForce ) > fabs( maxForceNeeded ))
			accelForce = maxForceNeeded;

		const Coord3D *dir = obj->getUnitDirectionVector2D();
		Coord3D force;
		force.x = accelForce * dir->x;
		force.y = accelForce * dir->y;
		force.z = 0.0f;
		physics->applyMotiveForce( &force );
	}
}

//-------------------------------------------------------------------------------------------------
void RA3Locomotor::moveTowardsPositionClimb( Object *obj, PhysicsBehavior *physics, const Coord3D &goalPos, Real onPathDistToGoal, Real desiredSpeed )
{
	const Real maxAcceleration = getMaxAcceleration( obj->getBodyModule()->getDamageState() );
	const Real maxSpeed = getMaxSpeedForCondition( obj->getBodyModule()->getDamageState() );
	if (desiredSpeed > maxSpeed)
		desiredSpeed = maxSpeed;

	Bool moveBackwards = FALSE;
	const Coord3D pos = *obj->getPosition();
	const Real dz = pos.z - goalPos.z;
	if (dz * dz > sqr( PATHFIND_CELL_SIZE_F ))
		setFlag( CLIMBING, TRUE );
	if (fabs( dz ) < 1.0f)
		setFlag( CLIMBING, FALSE );

	if (getFlag( CLIMBING ))
	{
		Coord3D delta = goalPos;
		delta.x -= pos.x;
		delta.y -= pos.y;
		delta.z = 0.0f;
		delta.normalize();
		delta.x += pos.x;
		delta.y += pos.y;
		delta.z = TheTerrainLogic->getGroundHeight( delta.x, delta.y );
		if (delta.z < pos.z - 0.1f)
			moveBackwards = TRUE;
		Real groundSlope = fabs( delta.z - pos.z );
		if (groundSlope < 1.0f)
			groundSlope = 1.0f;
		if (groundSlope > 1.0f)
			desiredSpeed /= groundSlope * 4.0f;
	}
	setFlag( MOVING_BACKWARDS, moveBackwards );

	const Real angle = obj->getOrientation();
	Real desiredAngle = DETMATH_atan2( goalPos.y - obj->getPosition()->y, goalPos.x - obj->getPosition()->x );
	Real relAngle = stdAngleDiff( desiredAngle, angle );
	if (moveBackwards)
	{
		desiredAngle = stdAngleDiff( desiredAngle, PI );
		relAngle = stdAngleDiff( desiredAngle, angle );
	}
	locoUpdate_moveTowardsAngle( obj, desiredAngle );

	Real angleCoeff = (Real)fabs( relAngle ) / (PI / 4.0f);
	if (angleCoeff > 1.0f)
		angleCoeff = 1.0f;

	Real goalSpeed = (1.0f - angleCoeff) * desiredSpeed;
	Real actualSpeed = physics->getForwardSpeed2D();
	if (moveBackwards)
		actualSpeed = -actualSpeed;

	const Real slowDownDist = calcSlowDownDist( actualSpeed, getMinSpeed(), getBraking() );
	if (onPathDistToGoal < slowDownDist && !getFlag( NO_SLOW_DOWN_AS_APPROACHING_DEST ))
		goalSpeed = getMinSpeed();

	const Real speedDelta = moveBackwards ? (-goalSpeed + actualSpeed) : (goalSpeed - actualSpeed);
	if (speedDelta != 0.0f)
	{
		const Real mass = physics->getMass();
		const Real acceleration = moveBackwards
			? ((speedDelta < 0.0f) ? -maxAcceleration : getBraking())
			: ((speedDelta > 0.0f) ? maxAcceleration : -getBraking());
		Real accelForce = mass * acceleration;
		const Real maxForceNeeded = mass * speedDelta;
		if (fabs( accelForce ) > fabs( maxForceNeeded ))
			accelForce = maxForceNeeded;

		const Coord3D *dir = obj->getUnitDirectionVector2D();
		Coord3D force;
		force.x = accelForce * dir->x;
		force.y = accelForce * dir->y;
		force.z = 0.0f;
		physics->applyMotiveForce( &force );
	}
}

//-------------------------------------------------------------------------------------------------
void RA3Locomotor::moveTowardsPositionWings( Object *obj, PhysicsBehavior *physics, const Coord3D &goalPos, Real onPathDistToGoal, Real desiredSpeed )
{
#ifdef CIRCLE_FOR_LANDING
	if (m_circleThresh > 0.0f)
	{
		const Coord3D *pos = obj->getPosition();
		const Real dx = goalPos.x - pos->x;
		const Real dy = goalPos.y - pos->y;
		const Real dz = goalPos.z - pos->z;
		if (fabs( dz ) > m_circleThresh)
		{
			Real angleTowardPos = (isNearlyZero( dx ) && isNearlyZero( dy )) ? obj->getOrientation() : DETMATH_atan2( dy, dx );
			angleTowardPos += (PI - PI / 8.0f);
			const BodyDamageType bdt = obj->getBodyModule()->getDamageState();
			const Real turnRadius = calcMinTurnRadius( bdt, nullptr ) * 4.0f;
			Coord3D desiredPos = goalPos;
			desiredPos.x += Cos( angleTowardPos ) * turnRadius;
			desiredPos.y += Sin( angleTowardPos ) * turnRadius;
			moveTowardsPositionOther( obj, physics, desiredPos, 0.0f, desiredSpeed );
			return;
		}
	}
#endif
	moveTowardsPositionOther( obj, physics, goalPos, onPathDistToGoal, desiredSpeed );
}

//-------------------------------------------------------------------------------------------------
void RA3Locomotor::moveTowardsPositionHover( Object *obj, PhysicsBehavior *physics, const Coord3D &goalPos, Real onPathDistToGoal, Real desiredSpeed )
{
	moveTowardsPositionOther( obj, physics, goalPos, onPathDistToGoal, desiredSpeed );

	const Coord3D newPosition = *obj->getPosition();
	if (TheTerrainLogic->isUnderwater( newPosition.x, newPosition.y ))
	{
		if (!getFlag( OVER_WATER ))
		{
			setFlag( OVER_WATER, TRUE );
			obj->setModelConditionState( MODELCONDITION_OVER_WATER );
		}
	}
	else if (getFlag( OVER_WATER ))
	{
		setFlag( OVER_WATER, FALSE );
		obj->clearModelConditionState( MODELCONDITION_OVER_WATER );
	}
}

//-------------------------------------------------------------------------------------------------
void RA3Locomotor::moveTowardsPositionThrust( Object *obj, PhysicsBehavior *physics, const Coord3D &goalPos, Real onPathDistToGoal, Real desiredSpeed )
{
	const BodyDamageType bdt = obj->getBodyModule()->getDamageState();
	Real maxForwardSpeed = getMaxSpeedForCondition( bdt );
	desiredSpeed = clamp( getMinSpeed(), desiredSpeed, maxForwardSpeed );
	const Real actualForwardSpeed = physics->getForwardSpeed3D();

	if (getBraking() > 0.0f)
	{
		const Real slowDownDist = calcSlowDownDist( actualForwardSpeed, getMinSpeed(), getBraking() );
		if (onPathDistToGoal < slowDownDist && !getFlag( NO_SLOW_DOWN_AS_APPROACHING_DEST ))
			desiredSpeed = getMinSpeed();
	}

	Coord3D localGoalPos = goalPos;
	const Coord3D pos = *obj->getPosition();
	if (m_preferredHeight != 0.0f && !getFlag( PRECISE_Z_POS ))
	{
		const Real surfaceHt = getSurfaceHtAtPt( pos.x, pos.y );
		localGoalPos.z = m_preferredHeight + surfaceHt;
		Real delta = localGoalPos.z - pos.z;
		delta *= getPreferredHeightDamping();
		localGoalPos.z = pos.z + delta;
	}

	const Vector3 forwardDir = obj->getTransformMatrix()->Get_X_Vector();
	const Real forwardSpeedDelta = desiredSpeed - actualForwardSpeed;
	const Real maxAccel = (forwardSpeedDelta > 0.0f || getBraking() == 0.0f) ? getMaxAcceleration( bdt ) : -getBraking();
	Real maxTurnRate = getMaxTurnRate( bdt );

	Vector3 desiredThrustDir;
	calcDirectionToApplyThrust( obj, physics, localGoalPos, maxAccel, desiredThrustDir );
	const Real maxThrustAngle = (maxTurnRate > 0.0f) ? m_template->m_maxThrustAngle : 0.0f;
	Vector3 thrustDir;
	const Real thrustAngle = tryToRotateVector3D( maxThrustAngle, forwardDir, desiredThrustDir, thrustDir );

	if (!isNearlyZero( physics->getVelocityMagnitude() ))
	{
		const Coord3D *veltmp = physics->getVelocity();
		Vector3 vel( veltmp->x, veltmp->y, veltmp->z );
		Bool adjust = TRUE;
		if (obj->getStatusBits().test( OBJECT_STATUS_BRAKING ))
		{
			vel.Set( goalPos.x - pos.x, goalPos.y - pos.y, goalPos.z - pos.z );
			if (isNearlyZero( sqr( vel.X ) + sqr( vel.Y ) + sqr( vel.Z ) ))
				adjust = FALSE;
			maxTurnRate *= 3.0f;
		}
		if (adjust)
			tryToOrientInThisDirection3D( obj, maxTurnRate, vel );
	}

	if (forwardSpeedDelta != 0.0f || thrustAngle != 0.0f)
	{
		if (maxForwardSpeed <= 0.0f)
			maxForwardSpeed = 0.01f;
		const Real damping = clamp( 0.0f, maxAccel / maxForwardSpeed, 1.0f );
		const Vector3 curVel( physics->getVelocity()->x, physics->getVelocity()->y, physics->getVelocity()->z );
		const Vector3 accelVec = thrustDir * maxAccel - curVel * damping;
		const Real mass = physics->getMass();
		Coord3D force = { mass * accelVec.X, mass * accelVec.Y, mass * accelVec.Z };
		physics->applyMotiveForce( &force );
	}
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
Real RA3Locomotor::calcLiftToUseAtPt( Object *obj, PhysicsBehavior *physics, Real curZ, Real surfaceAtPt, Real preferredHeight )
{
	const BodyDamageType bdt = obj->getBodyModule()->getDamageState();
	const Real maxGrossLift = getMaxLift( bdt );
	const Real gravity = physics->getGravity();
	Real maxNetLift = maxGrossLift + gravity;
	if (maxNetLift < 0.0f)
		maxNetLift = 0.0f;
	const Real curVelZ = physics->getVelocity()->z;
	Real maxAccel;
	if (getFlag( ULTRA_ACCURATE ))
		maxAccel = (curVelZ < 0.0f) ? (2.0f * maxNetLift) : (-2.0f * maxNetLift);
	else
		maxAccel = (curVelZ < 0.0f) ? maxNetLift : gravity;

	Real desiredAccel;
	if (fabs( maxAccel ) > 0.001f)
	{
		const Real deltaZ = preferredHeight - curZ;
		const Real brakeDist = sqr( curVelZ ) / fabs( maxAccel );
		if (fabs( brakeDist ) > fabs( deltaZ ))
			desiredAccel = maxAccel;
		else if (fabs( curVelZ ) > m_template->m_speedLimitZ)
			desiredAccel = m_template->m_speedLimitZ - curVelZ;
		else
			desiredAccel = 2.0f * (deltaZ - curVelZ);
	}
	else
	{
		desiredAccel = 0.0f;
	}

	const Bool liftOld = GGC_LOGIC_ENV("GGC_RA3_LIFT_OLD") && GGC_LOGIC_ENV("GGC_RA3_LIFT_OLD")[0] == '1';
	if (!liftOld)
	{
		const Bool ultra = getFlag( ULTRA_ACCURATE );
		const Real deltaZ = preferredHeight - curZ;
		if (deltaZ <= 0.0f && curZ <= surfaceAtPt + 0.01f && fabs( curVelZ ) < 0.01f)
			return 0.0f;
		const Real mostUp = (ultra ? 3.0f * maxGrossLift : maxGrossLift) + gravity;
		const Real mostDown = (ultra ? -maxGrossLift : 0.0f) + gravity;
		desiredAccel = deltaZ - curVelZ;
		if (m_template->m_speedLimitZ > 0.0f)
			desiredAccel = clamp( -m_template->m_speedLimitZ - curVelZ, desiredAccel, m_template->m_speedLimitZ - curVelZ );
		desiredAccel = clamp( mostDown, desiredAccel, max( mostDown, mostUp ) );
	}
	Real liftToUse = desiredAccel - gravity;
	if (getFlag( ULTRA_ACCURATE ))
	{
		if (liftToUse > 3.0f * maxGrossLift)
			liftToUse = 3.0f * maxGrossLift;
		else if (liftToUse < -maxGrossLift)
			liftToUse = -maxGrossLift;
	}
	else
	{
		if (liftToUse > maxGrossLift)
			liftToUse = maxGrossLift;
		else if (liftToUse < 0.0f)
			liftToUse = 0.0f;
	}

	static const Int liftLog = getenv("GGC_RA3_LIFTLOG") ? atoi( getenv("GGC_RA3_LIFTLOG") ) : 0;
	if (liftLog && (Int)obj->getID() == liftLog)
		fprintf( stderr, "[ra3lift] frame %u z %.2f want %.2f vz %.3f maxLift %.3f g %.3f accel %.3f lift %.3f ultra %d\n",
			TheGameLogic->getFrame(), curZ, preferredHeight, curVelZ, maxGrossLift, gravity, desiredAccel, liftToUse,
			(int)getFlag( ULTRA_ACCURATE ) );
	return liftToUse;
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
		physics->scrubVelocityZ( 0.0f );
		Coord3D hold = { 0.0f, 0.0f, -physics->getGravity() * physics->getMass() };
		physics->applyMotiveForce( &hold );
		return TRUE;
	}
	Real step = fabs( d );
	const Real easing = m_template->m_takeOffAndLandingEasing;
	if (easing > 0.0f)
	{
		const Real eased = step * min( 1.0f, 0.1f / easing );
		step = max( eased, min( step, 0.5f ) );
	}
	step = min( step, tolSpeed );
	const Real wantVelZ = d < 0.0f ? -step : step;
	Coord3D force = { 0.0f, 0.0f, (wantVelZ - physics->getVelocity()->z - physics->getGravity()) * physics->getMass() };
	physics->applyMotiveForce( &force );
	return TRUE;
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
	if (!getFlag( PRECISE_Z_POS ))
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
	physics->scrubVelocityZ( 0.0f );
	Coord3D hold = { 0.0f, 0.0f, -physics->getGravity() * physics->getMass() };
	physics->applyMotiveForce( &hold );
	obj->clearAndSetModelConditionFlags( MAKE_MODELCONDITION_MASK2( MODELCONDITION_CLIMBING, MODELCONDITION_RAPPELLING ),
		step > 0.5f ? MAKE_MODELCONDITION_MASK( MODELCONDITION_CLIMBING ) :
		step < -0.5f ? MAKE_MODELCONDITION_MASK( MODELCONDITION_RAPPELLING ) : ModelConditionFlags() );
}

//-------------------------------------------------------------------------------------------------
Bool RA3Locomotor::ra3FlyZOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_FLY_Z_PHYS_OLD");
	return !(old != nullptr && old[0] == '1');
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
		if (obj->testStatus( OBJECT_STATUS_AIRBORNE_TARGET ) && m_template->m_ra3LookAheadMult != 0.0f && (ai == nullptr || !ai->isAttacking()))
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
Bool RA3Locomotor::handleBehaviorZ( Object *obj, PhysicsBehavior *physics, const Coord3D &goalPos )
{
	Bool requiresConstantCalling = TRUE;

	if (cc3KeepsHeight( obj ))
	{
		if (m_template->m_ra3WaterTransitionFX)
			ra3WaterCrossing( obj );
		cc3KeepHeight( obj, physics, goalPos );
		return TRUE;
	}

	if (m_template->m_ra3WaterTransitionFX)
		ra3WaterCrossing( obj );

	if (ra3FlyZOn() && !obj->isDisabledByType( DISABLED_HELD ) && (m_template->m_behaviorZ == Z_SURFACE_RELATIVE_HEIGHT ||
		m_template->m_behaviorZ == Z_ABSOLUTE_HEIGHT || m_template->m_behaviorZ == Z_SMOOTH_RELATIVE_TO_HIGHEST_LAYER))
	{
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

	case Z_SMOOTH_RELATIVE_TO_HIGHEST_LAYER:
		requiresConstantCalling = TRUE;
		if (m_preferredHeight != 0.0f || getFlag( PRECISE_Z_POS ))
		{
			const Coord3D pos = *obj->getPosition();
			PathfindLayerEnum layerAtDest = obj->getLayer();
			if (layerAtDest == LAYER_GROUND)
				layerAtDest = TheTerrainLogic->getHighestLayerForDestination( &pos );
			Coord3D normal;
			const Real surfaceHt = TheTerrainLogic->getLayerHeight( pos.x, pos.y, layerAtDest, &normal, FALSE );
			Real preferredHeight = getFlag( PRECISE_Z_POS ) ? goalPos.z : (m_preferredHeight + surfaceHt);
			Real delta = (preferredHeight - pos.z) * getPreferredHeightDamping();
			preferredHeight = pos.z + delta;
			const Real liftToUse = calcLiftToUseAtPt( obj, physics, pos.z, surfaceHt, preferredHeight );
			if (liftToUse != 0.0f)
			{
				Coord3D force = { 0.0f, 0.0f, liftToUse * physics->getMass() };
				physics->applyMotiveForce( &force );
			}
		}
		break;

	case Z_SURFACE_RELATIVE_HEIGHT:
	case Z_ABSOLUTE_HEIGHT:
		requiresConstantCalling = TRUE;
		if (m_preferredHeight != 0.0f || getFlag( PRECISE_Z_POS ))
		{
			const Coord3D pos = *obj->getPosition();
			const Bool surfaceRel = (m_template->m_behaviorZ == Z_SURFACE_RELATIVE_HEIGHT);
			const Real surfaceHt = surfaceRel ? getSurfaceHtAtPt( pos.x, pos.y ) : 0.0f;
			Bool usedLookAhead = FALSE;
			const Real basePref = ra3LocoXsdOn( obj ) ? ra3EffectivePreferredHeight( obj, pos, surfaceHt, &usedLookAhead ) : m_preferredHeight;
			Real preferredHeight = basePref + (surfaceRel ? surfaceHt : 0.0f);
			if (getFlag( PRECISE_Z_POS ))
				preferredHeight = goalPos.z;
			if (ra3LocoXsdOn( obj ) && preferredHeight < m_template->m_ra3AbsoluteMinHeightWorldSpace)
				preferredHeight = m_template->m_ra3AbsoluteMinHeightWorldSpace;

			Real delta = preferredHeight - pos.z;
			delta *= (ra3LocoXsdOn( obj ) && !usedLookAhead && m_ra3AttackHeightState != 0) ? 1.0f : getPreferredHeightDamping();
			preferredHeight = pos.z + delta;

			const Real liftToUse = calcLiftToUseAtPt( obj, physics, pos.z, surfaceHt, preferredHeight );
			if (liftToUse != 0.0f)
			{
				Coord3D force = { 0.0f, 0.0f, liftToUse * physics->getMass() };
				physics->applyMotiveForce( &force );
			}
		}
		break;
	}

	return requiresConstantCalling;
}

//-------------------------------------------------------------------------------------------------
Real RA3Locomotor::ra3TurnSpeed( Object *obj, PhysicsBehavior *physics, Real relAngle, Real desiredSpeed, Bool nearGoal ) const
{
	const BodyDamageType bdt = obj->getBodyModule()->getDamageState();
	const Real maxSpeed = getMaxSpeedForCondition( bdt );
	const Real minTurnSpeed = getMinTurnSpeed();
	Real angle = relAngle * 2.0f;
	if (physics->getForwardSpeed2D() < minTurnSpeed)
		angle = minTurnSpeed <= maxSpeed * 0.25f ? relAngle : 0.0f;
	const Bool clampToPath = m_template->m_ra3ClampToPathTangent;
	const Real limit = clampToPath ? (PI / 12.0f) : (PI / 4.0f);
	const Real part = fabs( angle ) < limit ? ((Real)fabs( angle ) / limit) : 1.0f;
	Real speed = (1.0f - part) * desiredSpeed;
	const Real least = 15.0f / (Real)LOGICFRAMES_PER_SECOND;
	if (clampToPath && speed < least && !nearGoal)
		speed = desiredSpeed < least ? desiredSpeed : least;
	return speed;
}

//-------------------------------------------------------------------------------------------------
void RA3Locomotor::moveTowardsPositionOther( Object *obj, PhysicsBehavior *physics, const Coord3D &goalPos, Real onPathDistToGoal, Real desiredSpeed )
{
	const BodyDamageType bdt = obj->getBodyModule()->getDamageState();
	const Real maxAcceleration = getMaxAcceleration( bdt );
	const Real maxSpeed = getMaxSpeedForCondition( bdt );
	if (desiredSpeed > maxSpeed)
		desiredSpeed = maxSpeed;

	Real goalSpeed = desiredSpeed;
	const Real actualSpeed = physics->getForwardSpeed2D();
	const Coord3D *pos = obj->getPosition();
	Coord3D dirToApplyForce = *obj->getUnitDirectionVector2D();

	if (getFlag( ULTRA_ACCURATE ) &&
	    fabs( goalPos.y - pos->y ) <= goalSpeed * m_template->m_ultraAccurateSlideIntoPlaceFactor &&
	    fabs( goalPos.x - pos->x ) <= goalSpeed * m_template->m_ultraAccurateSlideIntoPlaceFactor)
	{
		physics->setTurning( TURN_NONE );
		dirToApplyForce.x = goalPos.x - pos->x;
		dirToApplyForce.y = goalPos.y - pos->y;
		dirToApplyForce.z = 0.0f;
		dirToApplyForce.normalize();
	}
	else
	{
		Real relAngle = 0.0f;
		const PhysicsTurningType rotating = rotateTowardsPosition( obj, goalPos, &relAngle );
		physics->setTurning( rotating );
		if (m_template->m_ra3TurnSlowdown)
		{
			const Bool nearGoal = onPathDistToGoal < 2.0f * PATHFIND_CELL_SIZE_F;
			goalSpeed = ra3TurnSpeed( obj, physics, relAngle, goalSpeed, nearGoal );
		}
	}

	if (!getFlag( NO_SLOW_DOWN_AS_APPROACHING_DEST ))
	{
		const Real slowDownDist = calcSlowDownDist( actualSpeed, getMinSpeed(), getBraking() );
		if (onPathDistToGoal < slowDownDist)
			goalSpeed = getMinSpeed();
	}

	const Real speedDelta = goalSpeed - actualSpeed;
	if (speedDelta != 0.0f)
	{
		const Real mass = physics->getMass();
		const Real acceleration = (speedDelta > 0.0f) ? maxAcceleration : -getBraking();
		Real accelForce = mass * acceleration;
		const Real maxForceNeeded = mass * speedDelta;
		if (fabs( accelForce ) > fabs( maxForceNeeded ))
			accelForce = maxForceNeeded;

		Coord3D force = { accelForce * dirToApplyForce.x, accelForce * dirToApplyForce.y, 0.0f };
		physics->applyMotiveForce( &force );
	}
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
	if (ra3MoveAllOn() && !(m_template->m_appearance == LOCO_WINGS && !isRA3Vertical()))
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
	switch (m_template->m_appearance)
	{
	case LOCO_THRUST:
		maintainCurrentPositionThrust( obj, physics );
		requiresConstantCalling = TRUE;
		break;
	case LOCO_LEGS_TWO:
	case LOCO_CLIMBER:
		maintainCurrentPositionLegs( obj, physics );
		requiresConstantCalling = FALSE;
		break;
	case LOCO_WHEELS_FOUR:
	case LOCO_MOTORCYCLE:
		maintainCurrentPositionWheels( obj, physics );
		requiresConstantCalling = FALSE;
		break;
	case LOCO_TREADS:
		maintainCurrentPositionTreads( obj, physics );
		requiresConstantCalling = FALSE;
		break;
	case LOCO_HOVER:
		maintainCurrentPositionHover( obj, physics );
		requiresConstantCalling = TRUE;
		break;
	case LOCO_WINGS:
		if (isRA3Vertical())
			maintainCurrentPositionHover( obj, physics );
		else
			maintainCurrentPositionWings( obj, physics );
		requiresConstantCalling = TRUE;
		break;
	case LOCO_OTHER:
	default:
		maintainCurrentPositionOther( obj, physics );
		requiresConstantCalling = TRUE;
		break;
	}

	if (handleBehaviorZ( obj, physics, m_maintainPos ))
		requiresConstantCalling = TRUE;

	return requiresConstantCalling;
}

//-------------------------------------------------------------------------------------------------
void RA3Locomotor::maintainCurrentPositionThrust( Object *obj, PhysicsBehavior *physics )
{
	DEBUG_ASSERTCRASH( getFlag( MAINTAIN_POS_IS_VALID ), ("invalid maintain pos") );
	moveTowardsPositionThrust( obj, physics, m_maintainPos, 0.0f, getMinSpeed() );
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
		!obj->isEffectivelyDead() && (ai == nullptr || !ai->isAttacking()))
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
	if (ra3MoveAllOn() ? obj->isAboveTerrain() : RA3Mover::wingsOn( obj ))	// (7D02D0: above 0.0001, else it stands)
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
			return;
		}
	}
	if (ra3MoveAllOn())
	{
		if (RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( obj ))
			ai->ra3MoverForHold()->ra3HoverStop();
		return;
	}
	if (physics->isMotive() && obj->isAboveTerrain())
	{
		const BodyDamageType bdt = obj->getBodyModule()->getDamageState();
		Real turnRadius = m_template->m_circlingRadius;
		if (turnRadius == 0.0f)
			turnRadius = calcMinTurnRadius( bdt, nullptr );

		const Coord3D *pos = obj->getPosition();
		const Real dx = m_maintainPos.x - pos->x;
		const Real dy = m_maintainPos.y - pos->y;
		Real angleTowardMaintainPos = (isNearlyZero( dx ) && isNearlyZero( dy )) ? obj->getOrientation() : DETMATH_atan2( dy, dx );

		const Bool s_circleOld = GGC_LOGIC_ENV("GGC_RA3_WINGS_CIRCLE_OLD") && GGC_LOGIC_ENV("GGC_RA3_WINGS_CIRCLE_OLD")[0] == '1';
		const Bool ra3Circle = TheGlobalData->m_ra3Only && !s_circleOld;
		Real aimDir = ra3Circle ? (PI - PI / 16.0f) : (PI - PI / 8.0f);
		if (turnRadius < 0.0f)
		{
			turnRadius = -turnRadius;
			aimDir = -aimDir;
		}
		angleTowardMaintainPos += aimDir;
		const Real spotDist = ra3Circle ? (0.75f * sqrtf( dx * dx + dy * dy ) + 0.25f * turnRadius) : turnRadius;

		Coord3D desiredPos = m_maintainPos;
		desiredPos.x += Cos( angleTowardMaintainPos ) * spotDist;
		desiredPos.y += Sin( angleTowardMaintainPos ) * spotDist;
		if (ra3Circle)
		{
			const Real tx = desiredPos.x - pos->x, ty = desiredPos.y - pos->y;
			if (!isNearlyZero( tx ) || !isNearlyZero( ty ))
			{
				Real heading = DETMATH_atan2( ty, tx );
				const Bool facingOld = GGC_LOGIC_ENV("GGC_RA3_WINGS_IDLE_FACING_OLD") && GGC_LOGIC_ENV("GGC_RA3_WINGS_IDLE_FACING_OLD")[0] == '1';
				AIUpdateInterface *ra3Ai = obj->getAI();
				const SageMachine *ra3Machine = ra3Ai != nullptr ? dynamic_cast<const SageMachine *>( ra3Ai->getRootStateMachine() ) : nullptr;
				const Int ra3Mode = ra3Machine != nullptr ? ra3Machine->getMode() : -1;
				const Bool ra3NativeAir = ra3Mode == 1 || ra3Mode == 2 || ra3Mode == 4 || ra3Mode == 13 || ra3Mode == 14 || ra3Mode == 15 || ra3Mode == 16;
				if (!facingOld && ra3NativeAir && getMinSpeed() > 0.0f && obj->isAboveTerrain())
				{
					const Real turn = getMaxTurnRate( bdt );
					const Real off = stdAngleDiff( heading, obj->getOrientation() );
					if (fabs( off ) > turn)
						heading = normalizeAngle( obj->getOrientation() + (off > 0.0f ? turn : -turn) );
				}
				ra3FacingLog( obj, heading, "maintainCurrentPositionWings (7D02D0's circle)" );
				obj->setOrientation( heading );
			}
		}
		const Real circlingSpeed = m_template->m_ra3CirclingSpeed > 0.0f
			? (getMaxSpeedForCondition( bdt ) * m_template->m_ra3CirclingSpeed)
			: getMinSpeed();
		moveTowardsPositionWings( obj, physics, desiredPos, 0.0f, circlingSpeed );
	}
}

//-------------------------------------------------------------------------------------------------
void RA3Locomotor::maintainCurrentPositionHover( Object *obj, PhysicsBehavior *physics )
{
	physics->setTurning( TURN_NONE );
	if (physics->isMotive())
	{
		DEBUG_ASSERTCRASH( m_baseMinSpeed == 0.0f, ("HOVER should always have zero minSpeeds (otherwise, they WING)") );
		const BodyDamageType bdt = obj->getBodyModule()->getDamageState();
		const Real maxAcceleration = getMaxAcceleration( bdt );
		const Real actualSpeed = physics->getForwardSpeed2D();
		const Real minSpeed = max( 1.0E-10f, getMinSpeed() );
		const Real speedDelta = minSpeed - actualSpeed;
		if (fabs( speedDelta ) > minSpeed)
		{
			const Real mass = physics->getMass();
			const Real acceleration = (speedDelta > 0.0f) ? maxAcceleration : -getBraking();
			Real accelForce = mass * acceleration;
			const Real maxForceNeeded = mass * speedDelta;
			if (fabs( accelForce ) > fabs( maxForceNeeded ))
				accelForce = maxForceNeeded;

			const Coord3D *dir = obj->getUnitDirectionVector2D();
			Coord3D force = { accelForce * dir->x, accelForce * dir->y, 0.0f };
			physics->applyMotiveForce( &force );
		}
	}
}

//-------------------------------------------------------------------------------------------------
void RA3Locomotor::maintainCurrentPositionOther( Object * /*obj*/, PhysicsBehavior *physics )
{
	physics->setTurning( TURN_NONE );
	if (physics->isMotive())
		physics->scrubVelocity2D( 0.0f );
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
