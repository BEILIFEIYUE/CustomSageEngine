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
#include "GameLogic/Module/RA3FXListBehavior.h"
#include "GameLogic/Module/RA3JetAIUpdate.h"
#include "GameLogic/Module/RA3PhysicsBehavior.h"
#include "GameLogic/Module/RA3SpecialAbilityUpdate.h"
#include "GameLogic/Module/RA3SpecialDisguiseUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/ObjectIter.h"
#include "GameLogic/SageStateMachine.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3Mover.h"
#include "GameLogic/RA3PushGame.h"
#include "GameLogic/SageFsm.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include "WWMath/DetMath.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"

namespace
{

const Real kBignum = 99999.0f;

inline Bool isNearlyZero( Real a )
{
	const Real kTinyEpsilon = 0.001f;
	return fabs( a ) < kTinyEpsilon;
}




/// Red Alert 3's way; not with that switch at 1, nor in Command & Conquer 3's games
Bool asOriginal( const char *old )
{
	return RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !(old != nullptr && old[0] == '1');
}

Bool ra3LocoNoDraws()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_LOCO_DRAWS_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

Bool ra3WingsRadiusOn( const RA3Locomotor *loco )
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_WINGS_RADIUS_OLD") && CSE_LOGIC_ENV("CSE_RA3_WINGS_RADIUS_OLD")[0] == '1';
	return !old && TheGlobalData->m_ra3Only && loco->getAppearance() == LOCO_WINGS &&
	       loco->getLocomotorTemplate()->getRA3FastTurnRadius() > 0.0f;
}

Bool ra3KirovKinematicZOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_KIROV_KINEMATIC_Z_OLD");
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
	const char *old = CSE_LOGIC_ENV("CSE_RA3_TAKEOFF_FACE_OLD");
	if (old != nullptr && old[0] == '1')
		return FALSE;
	static const Bool log = getenv("CSE_RA3_TAKEOFF_FACE_LOG") && getenv("CSE_RA3_TAKEOFF_FACE_LOG")[0] == '1';
	if (log)
		fprintf( stderr, "[takeoffface] frame %u id %u %s facing %.4f kept at z %.2f (goal %.2f %.2f %.2f)\n",
			TheGameLogic->getFrame(), (unsigned)obj->getID(), obj->getTemplate()->getName().str(),
			obj->getOrientation(), obj->getPosition()->z, goalPos.x, goalPos.y, goalPos.z );
	return TRUE;
}

Bool ra3LocoStopSpeedZeroOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_LOCO_STOP_SPEED_ZERO_OLD");
	return TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

Real ra3MatchTargetsSpeed( const Object *obj, Real top )
{
	const Bool off = CSE_LOGIC_ENV("CSE_RA3_ATTACK_FIREMOVE_OFF") && CSE_LOGIC_ENV("CSE_RA3_ATTACK_FIREMOVE_OFF")[0] == '1';
	static const Int matchSpeed = RA3WeaponStatuses::statusIndex( "MATCH_TARGETS_SPEED" );
	if (off || matchSpeed < 0 || !RA3WeaponStatuses::isOn( obj, matchSpeed ) || obj->isEffectivelyDead())
		return top;
	const AIUpdateInterface *ai = obj->getAI();
	const Object *target = ai ? ai->getCurrentVictim() : nullptr;
	const RA3AIUpdateInterface *targetAI = RA3AIUpdateInterface::of( target );
	const RA3Mover *targetMover = targetAI ? targetAI->getRA3Mover() : nullptr;
	// (75C8C0's end, E1) a target that has no locomotor goes at 0, so it stands too. CSE_RA3_MATCH_STILL_OLD=1: as fast as it can
	if (targetMover == nullptr)
		return target != nullptr && asOriginal( CSE_LOGIC_ENV("CSE_RA3_MATCH_STILL_OLD") ) ? min( top, 0.0f ) : top;
	const Real tgtSpeed = targetMover->getLoco().speed;
	return tgtSpeed >= top ? top : tgtSpeed;
}


Bool ra3CircleJoinOn( const Object *obj )
{
	return RA3Mover::wingsOn( obj ) && !(CSE_LOGIC_ENV("CSE_RA3_CIRCLE_JOIN_OLD") && CSE_LOGIC_ENV("CSE_RA3_CIRCLE_JOIN_OLD")[0] == '1');
}

} // namespace

//-------------------------------------------------------------------------------------------------
/** The set's Speed and the template's shares as a frame's amounts. What Red Alert 3 reads of them: the top speeds, 75C8C0's Speed (the
	locomotor's +8) x 1/15, hurt x MaxSpeedDamaged (+12) (E1); its MinSpeed is 75CC10's, its other steps RA3MoverStep's (777A80, 777B80).
	The rest is for Command & Conquer 3's games and the old switches */
void RA3Locomotor::computeDerivedKinematics()
{
	const float speed = (float)m_setSpeed;
	const float gravityMult = (float)m_gravityMult;
	const float damagedPct = (float)m_template->m_maxSpeedDamagedPct;
	const float accelS = (float)m_template->m_rawAccelSeconds;
	const float brakeS = (float)m_template->m_rawBrakeSeconds;

	const float accel = speed / (accelS > 0.05f ? accelS : 0.05f);
	float brake = speed / (brakeS > 0.05f ? brakeS : 0.05f);
	const bool move14Old = CSE_LOGIC_ENV("CSE_RA3_MOVE14_OLD") && CSE_LOGIC_ENV("CSE_RA3_MOVE14_OLD")[0] == '1';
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
}

//-------------------------------------------------------------------------------------------------
RA3Locomotor::RA3Locomotor( const RA3LocomotorTemplate *tmpl, Real setSpeed, Real gravityMult )
	: m_template( tmpl ),
	  m_setSpeed( setSpeed ),
	  m_gravityMult( gravityMult )
{
	m_maintainPos.zero();
	m_ra3HoldCentre.zero();
	m_ra3HoldFrom.zero();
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
	m_ra3WaterSide = -1;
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
	const XferVersion currentVersion = 3;	// 2: the height it goes over from; 3: the stage of its attack height
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	UnsignedInt nothing = 0;	// (Zero Hour's donut time: the format's)
	xfer->xferUnsignedInt( &nothing );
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
	if (version >= 3)
		xfer->xferInt( &m_ra3AttackHeightState );
}

//-------------------------------------------------------------------------------------------------
void RA3Locomotor::loadPostProcess()
{
}

//-------------------------------------------------------------------------------------------------
/// Ours, no function of the original's: the template's fields read as SAGE 2.0's schema has them; the switches take that back
Bool RA3Locomotor::ra3LocoXsdOn( const Object *obj )
{
	if (!RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	if (CSE_LOGIC_ENV("CSE_RA3_LOCO_XSD_OLD") && CSE_LOGIC_ENV("CSE_RA3_LOCO_XSD_OLD")[0] == '1')
		return FALSE;
	const Bool isRau = (obj != nullptr && obj->getTemplate() != nullptr)
		? (SageAssetManager::gameForEngineName( obj->getTemplate()->getName().str() ) == Sage::Game::Uprising)
		: Sage::isUprisingData();
	if (isRau &&
		((CSE_LOGIC_ENV("CSE_RAU_COMPAT_OLD") && CSE_LOGIC_ENV("CSE_RAU_COMPAT_OLD")[0] == '1') ||
		 (CSE_LOGIC_ENV("CSE_RAU_LOCOMOTOR_OLD") && CSE_LOGIC_ENV("CSE_RAU_LOCOMOTOR_OLD")[0] == '1')))
		return FALSE;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/// (5269C0, E1) the ground's Class where it is, as the map's TerrainAsset has it, looked up in BounceKickTerrainMap. The picture only.
/// CSE_RA3_BOUNCE_CLASS_OLD=1: guessed from Generals' class of the tile
Real RA3Locomotor::getRA3BounceKickTerrainMult( const Coord3D *pos ) const
{
	if (pos == nullptr || m_template->m_ra3BounceKickTerrainMap.empty() || TheTerrainVisual == nullptr)
		return 1.0f;
	if (const RA3SpecialDisguiseUpdate::TerrainClassQuery classAt = RA3SpecialDisguiseUpdate::terrainClassQuery())
		if (asOriginal( getenv("CSE_RA3_BOUNCE_CLASS_OLD") ))
			return m_template->getRA3BounceKickTerrainMult( classAt( pos->x, pos->y ) );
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
/// (6FAA30, E1) a move begins: its +64 bit 0x2000 and +192, the angle it set out at, are its mover's (RA3Mover::ra3StartMove). Nothing else
void RA3Locomotor::startMove()
{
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
/** 6AD3A0 (E1): the path becomes its curve, and the chance of its radius (Min / MaxRandomTurnRadiusScale) is drawn there, once: in the mover.
	CSE_RA3_WINGS_DRAW_OLD=1: a winged one draws one more before that, for the turns of the old physics */
void RA3Locomotor::ra3NewPath( Object *obj, Path *path )
{
	if (!RA3Mover::handles( obj, this ) || !asOriginal( CSE_LOGIC_ENV("CSE_RA3_WINGS_DRAW_OLD") ))
	{
		ra3OldNewPath( obj, path );
		return;
	}
	if (RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( obj ))
		ai->ra3MoverNewPath( path );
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
/** 75C8C0 (E1): Speed, less when hurt (MovementPenaltyDamageState), at most the locomotor's own limit (+32: SetLocomotorSpeed's), then what
	the modifiers make of it. (Not done: the river's share +304, the charge's +240 and +382, +383: each is 1 or off in all of the
	data. Those that circle together: ra3HoldPace) */
Real RA3Locomotor::getRA3TopSpeed( BodyDamageType condition, Real share ) const
{
	Real speed = IS_CONDITION_BETTER( condition, (BodyDamageType)SageUnitAISettings::get().m_movementPenaltyDamageState )
		? getActualMaxSpeed()
		: getActualMaxSpeedDamaged();
	// RING_SPEED (75C8C0, 7435B0, E1): the mean of Speed over those it circles with. CSE_RA3_RING_SPEED_OLD=1: its own
	const Real ringSpeed = asOriginal( CSE_LOGIC_ENV("CSE_RA3_RING_SPEED_OLD") ) ? ra3HoldMean( HOLD_SPEED ) : 0.0f;
	if (ringSpeed != 0.0f && m_baseMaxSpeed != 0.0f)
		speed *= ringSpeed / m_baseMaxSpeed;
	speed *= share;		// (what it goes at in reverse: before the limit)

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
	return m_maxSpeed;
}

//-------------------------------------------------------------------------------------------------
/// 75CC10 (E1), as 7F1D40 asks it whether it may turn where it is: a winged one with no MinSpeed (the carrier's drone) may. CSE_RA3_LEAST_SPEED_OLD=1: a winged
/// one never may, and MinSpeed counts for no more than the whole of its Speed
Real RA3Locomotor::getMinSpeed() const
{
	if (asOriginal( CSE_LOGIC_ENV("CSE_RA3_LEAST_SPEED_OLD") ))
		return ra3SlowestStep();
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
	kept for Command & Conquer 3's games (theirs not read) and with CSE_RA3_PARKED_TURN_OLD=1 */
static Bool parkedOrLanding( const Object *obj, Bool before )
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_PARKED_TURN_OLD");
	if (!Sage::isRedAlert3Family() || (old != nullptr && old[0] == '1'))
		return before;
	static const Int parked = RA3WeaponStatuses::statusIndex( "PARKED_AT_AIRFIELD" );
	static const Int landing = RA3WeaponStatuses::statusIndex( "LANDING_IN_PROGRESS" );
	const RA3JetAIUpdate *jet = RA3JetAIUpdate::of( obj );
	// (a transformer has it from its AttributeModifier for a second and a half, and goes up undamped meanwhile)
	const Drawable *draw = obj->getDrawable();
	if (draw != nullptr && draw->getModelConditionFlags().test( MODELCONDITION_TAKING_OFF ))
		return TRUE;
	return (parked >= 0 && RA3WeaponStatuses::isOn( obj, parked )) || (landing >= 0 && RA3WeaponStatuses::isOn( obj, landing )) ||
		(jet != nullptr && jet->friend_isTakeoffOrLandingInProgress());
}

//-------------------------------------------------------------------------------------------------
/// 75CC10 (E1 + E2): the least it goes in a frame: its set's speed (+8) times MinSpeed (template +16) over the frames a second; no cap
Real RA3Locomotor::ra3SlowestStep() const
{
	return m_template->m_ra3MinSpeed * m_setSpeed / (Real)LOGICFRAMES_PER_SECOND;
}

//-------------------------------------------------------------------------------------------------
/// (6FAD50, E1) backing up it stops when its last step left it a TURN_LEFT or TURN_RIGHT condition (7788C0), not whenever that step turned.
/// CSE_RA3_TURN_SHOWN_OLD=1: whenever it turned; the short first leg of a path (7D7BA0's +161) counts for nothing
static Bool turnShownOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_TURN_SHOWN_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/// NOSE_KEPT (79C870, 78D1D0, E1): a step or a turn turns the object's own matrix about the map's upright, all of it, so an aircraft's nose and wings stay as
/// far up or down as they were, until its path (78D6C0) or its climb (7D7BA0's end) sets them. Ours: aircraft only, nothing else has it so by its
/// locomotor. CSE_RA3_NOSE_KEPT_OLD=1: level
static Bool isTilted( const Object *obj )
{
	const Matrix3D &is = *obj->getTransformMatrix();
	return ( is[2][0] != 0.0f || is[2][1] != 0.0f ) && asOriginal( CSE_LOGIC_ENV("CSE_RA3_NOSE_KEPT_OLD") );
}

static void facesAt( Object *obj, const Coord3D &at, Real axisX, Real axisY, Bool staysTilted )
{
	Matrix3D mtx;
	if (!staysTilted || !isTilted( obj ))
		mtx.Set( axisX, -axisY, 0.0f, at.x,
		         axisY,  axisX, 0.0f, at.y,
		         0.0f, 0.0f, 1.0f, at.z );
	else
	{
		const Matrix3D &was = *obj->getTransformMatrix();
		const Coord3D faced = *obj->getUnitDirectionVector2D();
		mtx = was;
		if (axisX != faced.x || axisY != faced.y)
		{
			const Real c = faced.x * axisX + faced.y * axisY, s = faced.x * axisY - faced.y * axisX;
			for (Int k = 0; k < 3; ++k)
			{
				mtx[0][k] = c * was[0][k] - s * was[1][k];
				mtx[1][k] = c * was[1][k] + s * was[0][k];
			}
		}
		mtx.Set_Translation( Vector3( at.x, at.y, at.z ) );
	}
	obj->setTransformMatrix( &mtx );
}

//-------------------------------------------------------------------------------------------------
/// (6FAA90, 78D1D0) what a turn needs of a step: the time of a whole turn, the damaged one's from the penalty's state on; the pivot; the angle
/// from which it shows that it turns; half of it at a special node of its path (the AI's +632, 6EFAC0)
RA3StepParams RA3Locomotor::ra3TurnParams( const Object *obj ) const
{
	RA3StepParams p;
	const BodyModuleInterface *body = obj->getBodyModule();
	const Bool damaged = body != nullptr &&
		!IS_CONDITION_BETTER( body->getDamageState(), (BodyDamageType)SageUnitAISettings::get().m_movementPenaltyDamageState );
	p.appearance = m_template->m_ra3Appearance;
	p.turnSeconds = damaged ? m_template->m_ra3TurnTimeDamagedSeconds : m_template->m_ra3TurnTimeSeconds;
	p.turnCap = m_maxTurnRate;
	p.turnThreshold = m_template->m_ra3TurnThreshold;
	p.pivot = obj->getGeometryInfo().getBoundingCircleRadius() * m_template->m_ra3TurnPivotOffset;
	p.halfTurn = RA3Push::onSpecialNode( obj ) != FALSE;
	p.noTurnFlags = p.halfTurn;
	p.fastTurnFlags = m_template->m_ra3EnableHighSpeedTurnFlags != FALSE;
	// (7788C0, E1) its cap (+36) counts here. CSE_RA3_REVERSE_CAP_OLD=1: not
	p.maxSpeed = asOriginal( CSE_LOGIC_ENV("CSE_RA3_REVERSE_CAP_OLD") ) ? ra3PaceNow( obj ) : ra3TopSpeedNow( obj );
	p.stepsPerSecond = (Real)LOGICFRAMES_PER_SECOND;
	if (ra3LocoXsdOn( obj ))
	{
		Real sizeScale = 1.0f;
		if (const SageAttributeModifierPool *pool = RA3ObjectExtension::attributeModifierPool(obj))
			pool->fold( SageAttributeModifierPool::COLLISION_GEOMETRY_SIZE_MULT, sizeScale );
		p.turnSizeScale = sizeScale;
	}
	return p;
}

//-------------------------------------------------------------------------------------------------
/** 7DB200 (E1), to an angle: out of the circle it held (+64 bit 2, AI+428); a stunned one does nothing. With a least speed (75CC10), and
	neither parked, landing nor taking off (6FDE10): a step (7D7BA0) toward the point two of those ahead at that angle, no faster. Else it turns
	where it is (7C1330) to a point 1000 off, and its height (78D510). Not here: a squad's men turned about (template +132, +132).
	CSE_RA3_MOVE_ANGLE_OLD=1: MinSpeed alone the least speed, a fraction of one; it stays in its circle */
void RA3Locomotor::locoUpdate_moveTowardsAngle( Object *obj, Real goalAngle )
{
	setFlag( MAINTAIN_POS_IS_VALID, FALSE );
	if (obj == nullptr || m_template == nullptr)
		return;
	const char *v = CSE_LOGIC_ENV("CSE_RA3_MOVE_ANGLE_OLD");
	const Bool old = Sage::tiberiumGame() || (v != nullptr && v[0] == '1');
	if (!old)
		ra3HoldLeave();
	PhysicsBehavior *physics = obj->getPhysics();
	DEBUG_ASSERTCRASH( physics != nullptr || ra3NoPhysicsMoverOn(), ("you can only apply RA3Locomotors to objects with Physics") );
	if (physics != nullptr ? physics->getIsStunned() : !ra3NoPhysicsMoverOn())
		return;
	const AIUpdateInterface *turnAi = obj->getAI();
	const RA3JetAIUpdate *jet = RA3JetAIUpdate::of( obj );
	// (CC3 1.9, 669D31 -> 672C28: turned where it is) a glider that comes down too
	const Bool standing = physics == nullptr || RA3SpecialAbilityUpdate::cc3ComingDown( obj ) ||
		parkedOrLanding( obj, (turnAi != nullptr && turnAi->isAttacking()) || (jet != nullptr && jet->friend_isTakeoffOrLandingInProgress()) );
	const Real least = standing ? 0.0f : old ? m_template->m_ra3MinSpeed / (Real)LOGICFRAMES_PER_SECOND : ra3SlowestStep();
	const Real ahead = least > 0.0f ? least * 2.0f : 1000.0f;
	Coord3D to = *obj->getPosition();
	to.x += Cos( goalAngle ) * ahead;
	to.y += Sin( goalAngle ) * ahead;
	if (least > 0.0f)
	{
		if (RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( obj ))
			locoUpdate_ra3Mover( obj, ai->ra3MoverForHold(), least, 99999.0f, FALSE, &to );
		return;
	}
	const PhysicsTurningType turning = rotateTowardsPosition( obj, to );
	if (physics != nullptr)
	{
		physics->setTurning( turning );
		// TURN_HEIGHT (7DB3B6 - 7DB443, E2) the turn is on the object (7C1330) before its height is worked out (78D510), and nothing puts that on it after:
		// while it turns where it is it stays as high as it was (a submarine comes up only when it has turned). E3: t50e, Twinblades coming down
		// a thirtieth of the way a frame: 21 of 21 frames they turn in keep z, 289 of 289 others go on; t51a, an Akula at f47193: 161.5002 worked out, 160.0002 kept. What the height shows (CLIMBING,
		// SURFACED, the speed it goes up at) is there all the same. CSE_RA3_TURN_HEIGHT_OLD=1: up or down as it turns
		const Real was = obj->getPosition()->z;
		handleBehaviorZ( obj, physics, *obj->getPosition() );
		if (asOriginal( CSE_LOGIC_ENV("CSE_RA3_TURN_HEIGHT_OLD") ) && obj->getPosition()->z != was)
			obj->setPositionZ( was );
	}
}

//-------------------------------------------------------------------------------------------------
/** 7C1330 -> 79C870 -> 78D1D0 (E1), a turn where it stands: about its own place, by at most the frame's (6FAA90), until it faces the point as
	seen from its pivot (TurnPivotOffset times its radius ahead); a point within 0.1 of that each way: none. It shows a turn (+184) from
	TurnThreshold on. RA3MoverStep::turnToward has it.
	CSE_RA3_TURN_PLACE_OLD=1, and Command & Conquer 3's games: about the pivot, twice as fast when accurate */
PhysicsTurningType RA3Locomotor::rotateTowardsPosition( Object *obj, const Coord3D &goalPos, Real *relAngle )
{
	if (ra3TakeoffKeepsFacing( obj, goalPos ))
	{
		if (relAngle)
			*relAngle = 0.0f;
		return TURN_NONE;
	}
	const char *old = CSE_LOGIC_ENV("CSE_RA3_TURN_PLACE_OLD");
	RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( obj );
	RA3Mover *mover = ai != nullptr ? ai->ra3MoverForHold() : nullptr;
	if (mover == nullptr || Sage::tiberiumGame() || !RA3Pathfinder::ra3Rules4Game() || (old != nullptr && old[0] == '1'))
		return ra3OldRotateTowards( obj, goalPos, relAngle );
	const RA3StepParams p = ra3TurnParams( obj );
	const Coord3D *pos = obj->getPosition(), *dir = obj->getUnitDirectionVector2D();
	RA3StepObject at;
	at.pos = { pos->x, pos->y, pos->z };
	at.angle = obj->getOrientation();
	at.dir = { dir->x, dir->y, 0.0f };
	RA3MoverLoco &loco = mover->getLoco();
	loco.m00 = dir->x;
	loco.m10 = dir->y;
	loco.pos = at.pos;
	const RA3MoverVec goal = { goalPos.x, goalPos.y, goalPos.z };
	RA3MoverStep::turnToward( loco, p, at, goal, RA3MoverStep::turnPerStep( p ), relAngle );
	mover->ra3TurnedInPlace( TheGameLogic->getFrame() );
	const Coord3D here = *pos;
	facesAt( obj, here, loco.m00, loco.m10, m_template->m_isAirSurface );
	return loco.turnDir > 0 ? TURN_POSITIVE : loco.turnDir < 0 ? TURN_NEGATIVE : TURN_NONE;
}

//-------------------------------------------------------------------------------------------------
/// nothing of the original's: its physics has no friction, and nothing holds a unit to the ground but its locomotor's height (78D510). Where
/// the old steps are asked for (RA3PhysicsBehavior::ra3KeepsForces): theirs
void RA3Locomotor::setPhysicsOptions( Object *obj )
{
	PhysicsBehavior *physics = obj->getPhysics();
	if (physics == nullptr || !RA3PhysicsBehavior::ra3KeepsForces())
		return;
	physics->setExtraFriction( m_template->m_extra2DFriction + (getFlag( ULTRA_ACCURATE ) ? 0.5f : 0.0f) );
	physics->setAllowAirborneFriction( getApply2DFrictionWhenAirborne() );
	physics->setStickToGround( getStickToGround() );
}

//-------------------------------------------------------------------------------------------------
/** (7D02D0, E1) the circle its least speed (75CC10) and its turn (6FAA90) make: the one it holds when its locomotor has no CirclingRadius;
	99999 when it cannot turn. obj: who turns; one that is shrunk (COLLISION_GEOMETRY_SIZE_MULT) turns that much faster (6FAA90), so its circle is
	as much smaller. CSE_RA3_TURN_RADIUS_SIZE_OLD=1: as wide as ever. CSE_RA3_TURN_RADIUS_OLD=1, and Command & Conquer 3's games: by the capped least speed and the doubled turn */
Real RA3Locomotor::calcMinTurnRadius( BodyDamageType condition, Real *timeToTravelThatDist, const Object *obj ) const
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_TURN_RADIUS_OLD");
	Real least, turn;
	if (Sage::tiberiumGame() || (old != nullptr && old[0] == '1'))
	{
		least = getMinSpeed();
		turn = getMaxTurnRate( condition );
	}
	else
	{
		RA3StepParams p;
		p.turnSeconds = IS_CONDITION_BETTER( condition, (BodyDamageType)SageUnitAISettings::get().m_movementPenaltyDamageState )
			? m_template->m_ra3TurnTimeSeconds : m_template->m_ra3TurnTimeDamagedSeconds;
		p.stepsPerSecond = (Real)LOGICFRAMES_PER_SECOND;
		const char *sizeOld = CSE_LOGIC_ENV("CSE_RA3_TURN_RADIUS_SIZE_OLD");
		const SageAttributeModifierPool *pool = obj != nullptr && !Sage::tiberiumGame() && !(sizeOld != nullptr && sizeOld[0] == '1') ?
			RA3ObjectExtension::attributeModifierPool( obj ) : nullptr;
		if (pool != nullptr)
			pool->fold( SageAttributeModifierPool::COLLISION_GEOMETRY_SIZE_MULT, p.turnSizeScale );
		least = ra3SlowestStep();
		turn = RA3MoverStep::turnPerStep( p );
	}
	const Real radius = turn > 0.0f ? least / turn : kBignum;
	if (timeToTravelThatDist != nullptr)
		*timeToTravelThatDist = least > 0.0f ? radius / least : 0.0f;
	return radius;
}

//-------------------------------------------------------------------------------------------------
Bool RA3Locomotor::ra3NoPhysicsMoveOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_NOPHYS_LOCO_OLD");
	return TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
Bool RA3Locomotor::ra3NoPhysicsMoverOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_NOPHYS_MOVER_OLD");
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
/// 777B80 (E1): its top speed (75C8C0, at most +36) over BrakingSeconds' whole frames, at most +44
Real RA3Locomotor::ra3BrakePerStep( const Object *obj ) const
{
	RA3StepParams p;
	p.maxSpeed = ra3PaceNow( obj );
	p.brakeSeconds = m_template->m_ra3BrakingSeconds;
	p.brakeCap = m_maxBraking;
	p.stepsPerSecond = (Real)LOGICFRAMES_PER_SECOND;
	return RA3MoverStep::brakePerStep( p );
}

//-------------------------------------------------------------------------------------------------
/** (7D7BA0, 777A80, 777B80, E1) how fast it may go now: 75C8C0, which has ReverseMoveSpeed and the target's speed in it, then the cap (+36).
	CSE_RA3_REVERSE_CAP_OLD=1: ReverseMoveSpeed's part of the capped one, so one that backs away under a cap is slower than the cap.
	(Uprising's +40 in place of both: as it was) */
Real RA3Locomotor::ra3PaceNow( const Object *obj ) const
{
	if (m_rauSpeedOverride == -1.0f && asOriginal( CSE_LOGIC_ENV("CSE_RA3_REVERSE_CAP_OLD") ))
	{
		const Real top = ra3TopSpeedNow( obj );
		return m_ra3SpeedCap != -1.0f && m_ra3SpeedCap <= top ? m_ra3SpeedCap : top;
	}
	const BodyModuleInterface *body = obj->getBodyModule();
	const RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( obj );
	Real pace = getMaxSpeedForCondition( body ? body->getDamageState() : BODY_PRISTINE );
	if (m_template->m_ra3CanReverseMove && ai && ai->isRA3ReverseMove())
		pace *= m_template->m_ra3ReverseMoveSpeed;
	return ra3MatchTargetsSpeed( obj, pace );
}

//-------------------------------------------------------------------------------------------------
Real RA3Locomotor::ra3TopSpeedNow( const Object *obj ) const
{
	const BodyModuleInterface *body = obj->getBodyModule();
	const RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( obj );
	const Real share = m_template->m_ra3CanReverseMove && ai && ai->isRA3ReverseMove() ? m_template->m_ra3ReverseMoveSpeed : 1.0f;
	// (75C8C0, E1) CSE_RA3_REVERSE_LIMIT_OLD=1, and the other games: the share of what the limit leaves
	const Bool first = asOriginal( CSE_LOGIC_ENV("CSE_RA3_REVERSE_LIMIT_OLD") ) && !Sage::tiberiumGame();
	Real top = getRA3TopSpeed( body ? body->getDamageState() : BODY_PRISTINE, first ? share : 1.0f );
	if (!first)
		top *= share;
	return ra3MatchTargetsSpeed( obj, top * ra3HoldPart( obj ) );
}

//-------------------------------------------------------------------------------------------------
/// (75C8C0, E1) the part of its top speed one in a ring has while the first of the ring circles: by the room it needs (744100) and the way to its place
/// (AI+456). CSE_RA3_RING_SPEED_OLD=1: only its circling itself counts it
Real RA3Locomotor::ra3HoldPart( const Object *obj ) const
{
	if (m_ra3HoldTable == nullptr || m_ra3HoldTable->ids.empty() || !ra3HoldRingOn() || !asOriginal( CSE_LOGIC_ENV("CSE_RA3_RING_SPEED_OLD") ))
		return 1.0f;
	const std::vector<ObjectID> &ids = m_ra3HoldTable->ids;
	const RA3AIUpdateInterface *first = RA3AIUpdateInterface::of( TheGameLogic->findObjectByID( ids[0] ) );
	if (first == nullptr || first->hasLocomotorGoal() || std::find( ids.begin(), ids.end(), obj->getID() ) == ids.end())
		return 1.0f;
	return ra3HoldWider( obj, ra3HoldRadius( m_template->m_circlingRadius ) ) * m_ra3HoldPace;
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
/// PITCH_KEPT (744BA0, 7D7BA0; E1): whether it faces along its climb (+64 bit 0x1000) is settled anew only where its height is its own to choose; going
/// to a given height (bit 3) it stays as it was. CSE_RA3_PITCH_KEPT_OLD=1: level then
static Bool pitchKept()
{
	return asOriginal( CSE_LOGIC_ENV("CSE_RA3_PITCH_KEPT_OLD") ) && !Sage::tiberiumGame();
}

//-------------------------------------------------------------------------------------------------
/// the template's values and the locomotor's caps, as 7D7BA0 and what it calls read them (the offsets: RA3StepParams)
RA3StepParams RA3Locomotor::ra3StepParams( const Object *obj ) const
{
	const BodyModuleInterface *body = obj->getBodyModule();
	const BodyDamageType state = body ? body->getDamageState() : BODY_PRISTINE;		// (by itself: the macro puts nothing round what it is given)
	const Bool damaged = !IS_CONDITION_BETTER( state, (BodyDamageType)SageUnitAISettings::get().m_movementPenaltyDamageState );
	RA3StepParams p;
	p.appearance = m_template->m_ra3Appearance;
	p.maxSpeed = ra3PaceNow( obj );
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
	p.shortLegs = asOriginal( CSE_LOGIC_ENV("CSE_RA3_TURN_SHORT_OLD") ) && !Sage::tiberiumGame();
	p.halfTurn = asOriginal( CSE_LOGIC_ENV("CSE_RA3_TURN_SPECIAL_OLD") ) && !Sage::tiberiumGame() && RA3Push::onSpecialNode( obj );
	p.pivot = obj->getGeometryInfo().getBoundingCircleRadius() * m_template->m_ra3TurnPivotOffset;
	p.backingUpStopWhenTurning = m_template->m_ra3BackingUpStopWhenTurning;
	p.noTurnFlags = RA3Push::onSpecialNode( obj ) != FALSE;
	p.fastTurnFlags = m_template->m_ra3EnableHighSpeedTurnFlags != FALSE;
	p.shownTurns = turnShownOn();
	p.legAtCursor = p.shortLegs && p.shownTurns && asOriginal( CSE_LOGIC_ENV("CSE_RA3_SHORT_LEG_OLD") );
	p.stepsPerSecond = (Real)LOGICFRAMES_PER_SECOND;
	if (ra3LocoXsdOn( obj ))
	{
		if (const SageAttributeModifierPool *pool = RA3ObjectExtension::attributeModifierPool( obj ))
			pool->fold( SageAttributeModifierPool::COLLISION_GEOMETRY_SIZE_MULT, p.turnSizeScale );
		p.ignoreLowSpeedAngleMultiplier = m_template->m_ra3IgnoreLowSpeedAngleMultiplier != FALSE;
		p.brakeBeforeReorienting = m_template->m_ra3BrakeBeforeReorienting != FALSE;
	}
	// CSE_RA3_WINGS_TURN_TWICE_OLD=1: a winged one that sets out from standing turns once in that step, as before
	p.turnShownFirst = asOriginal( CSE_LOGIC_ENV("CSE_RA3_WINGS_TURN_TWICE_OLD") );
	return p;
}

//-------------------------------------------------------------------------------------------------
/// (6D3AD0, E1) its way leads next to a waypoint (a portal's): 7D7BA0 leaves its height as it is then
static Bool leadsToWaypoint( RA3Mover *mover )
{
	const RA3MoverPath &path = mover->getPath();
	if (path.head() < 0 || path.cursor() < 0)
		return FALSE;
	const Int next = path.node( path.cursor() ).next;
	return path.node( next >= 0 ? next : path.cursor() ).special != RA3_NODE_NORMAL;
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
	// (7D7BA0, E1) nor one who fights for the building he is in. CSE_RA3_CONTEST_STILL_OLD=1: he goes on
	if (asOriginal( CSE_LOGIC_ENV("CSE_RA3_CONTEST_STILL_OLD") ) && !Sage::tiberiumGame() && RA3WeaponStatuses::isOn( obj, "CONTESTING_BUILDING" ))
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
			const Bool subMoveOld = (CSE_LOGIC_ENV("CSE_RA3_SUBMERGE_MOVE_OLD") && CSE_LOGIC_ENV("CSE_RA3_SUBMERGE_MOVE_OLD")[0] == '1') ||
				(CSE_LOGIC_ENV("CSE_RA3_SUBMARINE_MOVE_PATH_OLD") && CSE_LOGIC_ENV("CSE_RA3_SUBMARINE_MOVE_PATH_OLD")[0] == '1');
			Real waterZ = seaZ;
			if (!subMoveOld && RA3Pathfinder::ra3Rules4Game() && TheTerrainLogic->isUnderwater( pos.x, pos.y, &waterZ ) && waterZ > seaZ)
				seaZ = waterZ;
			heightAboveSurface = pos.z - (seaZ + (ra3LocoXsdOn( obj ) ? m_ra3SpeedHeightOffset : 0.0f));
		}
		else if (m_template->m_ra3StandsOnWater && obj->getLayer() == LAYER_GROUND)
		{
			RA3Mover::countShared( RA3Mover::SHARED_SURFACE_REL );
			const Bool surfaceRelOld = CSE_LOGIC_ENV("CSE_RA3_SURFACEREL_OLD") && CSE_LOGIC_ENV("CSE_RA3_SURFACEREL_OLD")[0] == '1';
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
	const Bool turning = turnShownOn() ? mover->steppedBefore( TheGameLogic->getFrame() ) &&
			(mover->getLoco().turnShown & (RA3_TURN_SHOWN_LEFT | RA3_TURN_SHOWN_RIGHT)) != 0
		: physics != nullptr ? (physics->getTurning() != TURN_NONE) : (mover->getLoco().turnDir != 0);
	if (physics != nullptr)
		physics->setTurning( TURN_NONE );

	Coord3D goalPos = pos;
	// (79C870 copies the object's matrix, 78D6C0 makes a level one)
	const Real noseWas = m_template->m_ra3ClampOrientationToPathTangent ? 0.0f : obj->getTransformMatrix()->Get_X_Vector().Z;
	if (!pitchKept())
		m_ra3Pitches = FALSE;
	if (getAllowMotiveForceWhileAirborne() || !treatAsAirborne)
	{
		const RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( obj );
		RA3MoverLoco &loco = mover->getLoco();
		loco.reverse = m_template->m_ra3CanReverseMove && ai && ai->isRA3ReverseMove();
		RA3StepParams p = ra3StepParams( obj );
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
					z = getSurfaceHtAtPt( pose.x, pose.y, pose.z ) + m_template->m_preferredHeight;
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
				ra3NoteNextPlace( obj );
			}
		}

		if (ra3OverWater744On())
		{
			RA3Mover::countShared( RA3Mover::SHARED_OVER_WATER );
			ra3OverWater744( obj, &pos );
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
		Coord3D next = pos;
		if (point == nullptr && asOriginal( CSE_LOGIC_ENV("CSE_RA3_PORTAL_STEP_OLD") ) && leadsToWaypoint( mover ) &&
			mover->ra3StepsNextTo( TheGameLogic->getFrame(), next ))
			RA3ObjectExtension::setNextPlace( obj, next );
		else
			handleBehaviorZ( obj, physics, goalPos );
		ra3PitchAlong( obj, pos, noseWas );
	}
	obj->clearStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_BRAKING ) );
}

//-------------------------------------------------------------------------------------------------
/// The height 778AA0 and 744630 put it at (ra3SeaLevelStep), for those that ask (what is under it, RA3PhysicsBehavior::floorHeight)
Bool RA3Locomotor::getSeaLevelZ( Real x, Real y, Real *z ) const
{
	if (m_template->m_behaviorZ != Z_SEA_LEVEL)
		return FALSE;
	Real waterZ, terrainZ;
	if (!TheTerrainLogic->isUnderwater( x, y, &waterZ, &terrainZ ))
		return FALSE;
	// (WaterSurfaceHeightOffset is 744630's alone, SEA_LEVEL_SMOOTH_Z; 778AA0 has none. No SEA_LEVEL one of the data writes it.) CSE_RA3_SEA_OFFSET_OLD=1:
	// both have it
	const Bool noOffset = !m_template->m_ra3SmoothZ && !Sage::tiberiumGame() && asOriginal( CSE_LOGIC_ENV("CSE_RA3_SEA_OFFSET_OLD") );
	const Real surface = waterZ + (ra3SubmergeOld() || noOffset ? 0.0f : m_template->m_ra3WaterSurfaceOffset);
	if (ra3SeaLevelNew())
	{
		*z = surface + m_preferredHeight;
		return TRUE;
	}
	*z = max( surface + m_preferredHeight, terrainZ );
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3Locomotor::ra3LocoDeadOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_LOCODEAD_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
Real RA3Locomotor::ra3Easing( Real pct ) const
{
	if (pct <= 0.0f || m_template->m_ra3EasingRaw < 0.0f || !RA3Pathfinder::ra3Rules4Game())
		return pct;
	const char *old = CSE_LOGIC_ENV("CSE_RA3_RAWPCT_EASING_OLD");
	return (old != nullptr && old[0] == '1') ? pct : m_template->m_ra3EasingRaw;
}

//-------------------------------------------------------------------------------------------------
Bool RA3Locomotor::ra3SubmergeOld()
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_SUBMERGE_OLD") && CSE_LOGIC_ENV("CSE_RA3_SUBMERGE_OLD")[0] == '1';
	return old;
}

//-------------------------------------------------------------------------------------------------
Bool RA3Locomotor::ra3BreachShownOld()
{
	return !asOriginal( CSE_LOGIC_ENV("CSE_RA3_AKULA_BREACH_OLD") );
}

//-------------------------------------------------------------------------------------------------
Bool RA3Locomotor::ra3ResubmergeHoldOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_RESUBMERGE_HOLD_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/// CustomSageEngine (rules 4, E210 12-08, the 12-07 order's 9-8 SEA_Z744; claude_docs/r47_result_C.md 4, r48_result_C.md 1: 744630 / 6FAF10, E1 + E2;
/// t33c E, E3) CSE_RA3_SEA_Z744_OLD=1: a SEA_LEVEL_SMOOTH_Z locomotor goes up and down on the sea at SeaLevelZSpeed's even pace, and its
/// physics lets it fall to the sea's level below it, as before; unset (a Red Alert 3 game of rules 4): 744630's step
/// (ra3SeaStepOn / ra3SeaStep) and the floor where it is (RA3PhysicsBehavior::floorHeight)
static Bool seaZ744Old()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_SEA_Z744_OLD");
	return v != nullptr && v[0] == '1';
}
/// CustomSageEngine (rules 4, E210 12-08, the coordinator's sub-switch of SEA_Z744) CSE_RA3_SEA_Z744_AKULA_OLD=1: the sea-level locomotors without
/// EasingTakeOffAndLanding (the Akula's and the Yari's sets: NORMAL / LeavingFactory TakeOffAndLandingSpeed 0 -> 6FAF10's what is left /
/// 30 a frame, ATTACKING 1.5 halved within 1; E1 + E2 only, no recording) step as before (at once / SeaLevelZSpeed, the HEAD's floor);
/// the Sea-Wing's (with it; t33c E, E3) still 744630's. Asked only under SEA_Z744 (ra3SeaStepOn)
static Bool seaZ744AkulaOld()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_SEA_Z744_AKULA_OLD");
	return v != nullptr && v[0] == '1';
}

//-------------------------------------------------------------------------------------------------
/// Ours: whether 744630's steps are taken (SEA_LEVEL_SMOOTH_Z, not with their switches at 1)
Bool RA3Locomotor::ra3SeaStepOn() const
{
	if (!m_template->m_ra3SmoothZ || m_template->m_ra3SeaStepTime < 0.0f || !RA3Pathfinder::ra3Rules4Game() || seaZ744Old())
		return FALSE;
	return !(m_template->m_ra3SeaStepEasing < 0.0f && seaZ744AkulaOld());
}

//-------------------------------------------------------------------------------------------------
/// 6FAF10 (E1), as ra3HeightStep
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
/** 744630 (E1): PreferredHeightDamping's part of the way to that height, at 6FAF10's step; a dead one goes down by 64 / 225 a frame. Not down
	until ResubmergeDelay after it was last at the surface, and then nothing else either; not below AbsoluteMinHeightWorldSpace. Within 0.1 of
	the surface it is SURFACED, else SUBMERGED */
Bool RA3Locomotor::ra3SeaStep( Object *obj, Coord3D &pos, Real target )
{
	const UnsignedInt now = TheGameLogic->getFrame();
	static const Bool seaLog = getenv("CSE_RA3_SEA_LOG") != nullptr && getenv("CSE_RA3_SEA_LOG")[0] == '1';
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
		RA3FXListBehavior::playSeaFX( obj, under );
		RA3WeaponStatuses::set( obj, "SUBMERGED", under );
		RA3WeaponStatuses::set( obj, "SURFACED", !under );
		const char *akulaDiveOld = CSE_LOGIC_ENV("CSE_RA3_AKULA_EXIT_DIVE_OLD");
		if (ra3BreachShownOld() && TheGlobalData && TheGlobalData->m_ra3Only && !(akulaDiveOld != nullptr && akulaDiveOld[0] == '1'))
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
/// 6DDAC0 (E1): a locomotor for WATER or DEEP_WATER whose height, with what is left of the one it goes over from (+84), is above -19.
/// CSE_RA3_SHIP_DEPTH_OLD=1: its own height alone
Bool RA3Locomotor::isRA3OnWater() const
{
	const Real deepest = -19.0f, over = asOriginal( CSE_LOGIC_ENV("CSE_RA3_SHIP_DEPTH_OLD") ) ? m_ra3BlendNow : 0.0f;
	return (m_template->m_surfaces & LOCOMOTORSURFACE_WATER) != 0 && over + m_preferredHeight > deepest;
}

//-------------------------------------------------------------------------------------------------
/** 6FAE90 (E1): the height under a point: on the layer it is over (85F8C0: a bridge's when it is nearer that than the ground), that layer's; on
	the ground the water's where there is water, else the ground's. CSE_RA3_SURFACE_LAYER_OLD=1, and Command & Conquer 3's games: as if there
	were no bridge */
Real RA3Locomotor::getSurfaceHtAtPt( Real x, Real y, Real z )
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_SURFACE_LAYER_OLD");
	if (!Sage::tiberiumGame() && RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1'))
	{
		const Coord3D at = { x, y, z };
		const PathfindLayerEnum layer = TheTerrainLogic->getLayerForDestination( &at );
		if (layer != LAYER_GROUND)
			return TheTerrainLogic->getLayerHeight( x, y, layer, nullptr, TRUE );
	}
	Real groundZ = 0.0f, waterZ = 0.0f;
	return TheTerrainLogic->isUnderwater( x, y, &waterZ, &groundZ ) ? waterZ : groundZ;
}

//-------------------------------------------------------------------------------------------------
Bool RA3Locomotor::handleRA3TakeOffAndLanding( Object *obj, PhysicsBehavior *physics )
{
	const Coord3D *pos = obj->getPosition();
	const Real surface = getSurfaceHtAtPt( pos->x, pos->y, pos->z );
	const Bool flies = m_template->m_behaviorZ == Z_SURFACE_RELATIVE_HEIGHT;
	const Real effHeight = (flies && ra3LocoXsdOn( obj )) ? ra3EffectivePreferredHeight( obj, *pos, surface ) : m_preferredHeight;
	const Real target = surface + (flies ? effHeight : 0.0f);
	const Real d = target - pos->z;
	if (!flies && d > -0.5f && fabs( physics->getVelocity()->z ) < 0.01f)
		return FALSE;

	const Bool easingOld = CSE_LOGIC_ENV("CSE_RA3_TAKEOFF_EASING_OLD") && CSE_LOGIC_ENV("CSE_RA3_TAKEOFF_EASING_OLD")[0] == '1';
	const char *slowEnv = CSE_LOGIC_ENV("CSE_RA3_TAKEOFF_SLOWDOWN_OLD");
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
/// 73AEA0 (E1): the locomotor's WaterToAirTransitionFX (+348, read there alone), on its object, as it becomes an airborne target and as it stops
/// being one. CSE_RA3_WATER_FX_OLD=1, and Command & Conquer 3's games: ra3WaterCrossing
static Bool transitionByStatus()
{
	return asOriginal( CSE_LOGIC_ENV("CSE_RA3_WATER_FX_OLD") );
}

void RA3Locomotor::ra3PlayTransitionFX( Object *obj ) const
{
	if (m_template->m_ra3WaterTransitionFX != nullptr && transitionByStatus())
		SageFXList::doFXObj( m_template->m_ra3WaterTransitionFX, obj );
}

/// Not the original's: played at the water's surface, as it comes up through it or goes down
void RA3Locomotor::ra3WaterCrossing( const Object *obj )
{
	if (transitionByStatus())
		return;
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
/// CSE_CC3_FLY_Z_OLD=1: held up by its Lift against the gravity, as before
Bool RA3Locomotor::cc3KeepsHeight( const Object *obj ) const
{
	if (m_template->m_behaviorZ != Z_SURFACE_RELATIVE_HEIGHT && m_template->m_behaviorZ != Z_ABSOLUTE_HEIGHT)
		return FALSE;
	if (!Sage::tiberiumGame() || !m_template->m_ra3HasRawVerticalStep)
		return FALSE;
	const char *old = CSE_LOGIC_ENV("CSE_CC3_FLY_Z_OLD");
	return !(old != nullptr && old[0] == '1') && !obj->isEffectivelyDead() && !obj->isDisabledByType( DISABLED_HELD );
}

void RA3Locomotor::cc3KeepHeight( Object *obj, PhysicsBehavior *physics, const Coord3D &goalPos )
{
	if (m_preferredHeight == 0.0f && !m_template->m_ra3ZeroHeightToo && !getFlag( PRECISE_Z_POS ))
		return;
	Coord3D pos = *obj->getPosition();
	const Real surface = m_template->m_behaviorZ == Z_SURFACE_RELATIVE_HEIGHT ? getSurfaceHtAtPt( pos.x, pos.y, pos.z ) : 0.0f;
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
	surface's and the preferred one, or more (ra3HeightOver); PreferredHeightDamping only when it looks ahead, and with 6FB020
	always. A precise z (the locomotor's +64 bit 3) is the goal's. Never below AbsoluteMinHeightWorldSpace. A dead one whose
	locomotor does not work when dead falls by 64 / 225 a frame. CSE_RA3_FLY_HEIGHT_OLD=1: as before (ra3EffectivePreferredHeight:
	PreferredAttackHeight near what it attacks, and two places looked at ahead) */
void RA3Locomotor::ra3FlyStep( Object *obj, PhysicsBehavior *physics, const Coord3D &goalPos )
{
	if (!pitchKept())
		m_ra3Pitches = FALSE;
	const Bool precise = getFlag( PRECISE_Z_POS );
	const Bool smooth = m_template->m_behaviorZ == Z_SMOOTH_RELATIVE_TO_HIGHEST_LAYER;
	if (RA3PhysicsBehavior *ra3Phys = dynamic_cast<RA3PhysicsBehavior *>( physics ))
		ra3Phys->ra3HoldHeight();
	if (m_preferredHeight == 0.0f && !m_template->m_ra3ZeroHeightToo && !precise)
		return;
	if (!precise)
		m_ra3Pitches = FALSE;	// (set below when it looks ahead)
	Coord3D pos = *obj->getPosition();
	Real wanted = goalPos.z;
	Real damping = smooth ? m_template->m_ra3RawPreferredHeightDamping : 1.0f;
	const Bool heightNew = asOriginal( CSE_LOGIC_ENV("CSE_RA3_FLY_HEIGHT_OLD") );
	if (smooth)
	{
		PathfindLayerEnum layer = obj->getLayer();
		if (layer == LAYER_GROUND)
			layer = TheTerrainLogic->getHighestLayerForDestination( &pos );
		if (!precise)
			wanted = m_preferredHeight + TheTerrainLogic->getLayerHeight( pos.x, pos.y, layer, nullptr, FALSE );
	}
	else if (!precise && heightNew)
	{
		const Real surface = m_template->m_behaviorZ == Z_SURFACE_RELATIVE_HEIGHT ? getSurfaceHtAtPt( pos.x, pos.y, pos.z ) : 0.0f;
		Bool ahead = FALSE;
		wanted = surface + ra3HeightOver( obj, pos, surface, ahead );
		if (!ahead && m_template->m_ra3PreferredAttackHeight > 0.0f && asOriginal( CSE_LOGIC_ENV("CSE_RA3_ATTACK_HEIGHT_OLD") ))
			wanted = surface + ra3HeightByAttack( obj, pos.z - surface );
		if (ahead)
		{
			damping = m_template->m_ra3RawPreferredHeightDamping;
			// (744BA0, E1: +372 AllowMotiveForceWhileAirborne, +56 above 1)
			const RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( obj );
			const RA3Mover *mover = ai != nullptr ? ai->getRA3Mover() : nullptr;
			// CSE_RA3_PITCH_ALLOW_OLD=1: every one with an AIR surface, as before
			m_ra3Pitches = (asOriginal( CSE_LOGIC_ENV("CSE_RA3_PITCH_ALLOW_OLD") ) ? m_template->m_ra3AllowMotiveAirborne :
				m_template->m_allowMotiveForceWhileAirborne) && mover != nullptr && mover->getLoco().speed > 1.0f;
		}
	}
	else if (!precise)
	{
		const Real surface = m_template->m_behaviorZ == Z_SURFACE_RELATIVE_HEIGHT ? getSurfaceHtAtPt( pos.x, pos.y, pos.z ) : 0.0f;
		wanted = surface + (ra3LocoXsdOn( obj ) ? ra3EffectivePreferredHeight( obj, pos, surface ) : m_preferredHeight);
		const AIUpdateInterface *ai = obj->getAI();
		if (obj->testStatus( OBJECT_STATUS_AIRBORNE_TARGET ) && m_template->m_ra3LookAheadMult != 0.0f &&
			!parkedOrLanding( obj, ai != nullptr && ai->isAttacking() ))
			damping = m_template->m_ra3RawPreferredHeightDamping;
	}
	Real step = ra3HeightStep( (wanted - pos.z) * damping );
	if (heightNew && !smooth && obj->isEffectivelyDead() && !m_template->m_ra3LocomotorWorksWhenDead)
		step = -64.0f / (Real)(LOGICFRAMES_PER_SECOND * LOGICFRAMES_PER_SECOND);
	if (step != 0.0f)
	{
		pos.z += step;
		if (!smooth && pos.z < m_template->m_ra3AbsoluteMinHeightWorldSpace)
			pos.z = m_template->m_ra3AbsoluteMinHeightWorldSpace;
		obj->setPosition( &pos );
	}
	if (!smooth && asOriginal( CSE_LOGIC_ENV("CSE_RA3_FLY_CLIMB_OLD") ))
	{
		// (744E08 - 744E5B, E2) it looks as if it climbs while it goes up by more than half a unit a frame
		obj->clearAndSetModelConditionFlags( MAKE_MODELCONDITION_MASK2( MODELCONDITION_CLIMBING, MODELCONDITION_RAPPELLING ),
			step > 0.5f ? MAKE_MODELCONDITION_MASK( MODELCONDITION_CLIMBING ) : ModelConditionFlags() );
	}
}

//-------------------------------------------------------------------------------------------------
/** the end of 7D7BA0 (E1), with +64 bit 0x1000 (ra3FlyStep): the object faces along the way it went this frame. The climb counted is the mean of
	this frame's and the last one's. Steeper than level flight, or no farther than PreferredHeightPitchingEpsilon in the frame: it keeps the
	heading of its step, and half of the pitch it had, which a step along its path's tangent (78D6C0) has made level already.
	CSE_RA3_FLY_PITCH_OLD=1, and Command & Conquer 3's games: level */
void RA3Locomotor::ra3PitchAlong( Object *obj, const Coord3D &from, Real noseWas ) const
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_FLY_PITCH_OLD");
	if (!m_ra3Pitches || Sage::tiberiumGame() || (old != nullptr && old[0] == '1'))
		return;
	const Coord3D at = *obj->getPosition();
	const Real climb = at.z - from.z, climbBefore = from.z - RA3ObjectExtension::poseLast( obj ).z;
	const Real flat = sqr( at.x - from.x ) + sqr( at.y - from.y );
	const Coord3D *heading = obj->getUnitDirectionVector2D();
	Vector3 nose( heading->x, heading->y, noseWas * 0.5f );
	if (asOriginal( CSE_LOGIC_ENV("CSE_RA3_NOSE_KEPT_OLD") ))
	{
		nose = obj->getTransformMatrix()->Get_X_Vector();	// (+112, +128, half of +144)
		nose.Z *= 0.5f;
	}
	if (flat >= climb * climb && flat > sqr( m_template->m_ra3PreferredHeightPitchingEpsilon ))
		nose.Set( at.x - from.x, at.y - from.y, (climb + climbBefore) * 0.5f );
	if (nose.Length2() <= 0.0f)
		return;
	nose.Normalize();
	Matrix3D mtx;
	mtx.buildTransformMatrix( Vector3( at.x, at.y, at.z ), nose );
	obj->setTransformMatrix( &mtx );
}

//-------------------------------------------------------------------------------------------------
/// (7D7BA0 -> 7C1300) the pose of this frame's step, at once; its height is handleBehaviorZ's (78D510). The old update: its physics did it.
/// aboutItself (7D02D0 -> 51D960, E1 + E2): one that circles was turned by that much about its own upright, not the map's: with its nose up or down it goes
/// round on a slant, now its nose up, now a wing
void RA3Locomotor::ra3PlacePose( Object *obj, const RA3Mover *mover, Real aboutItself ) const
{
	Coord3D pose;
	Real ax = 1.0f, ay = 0.0f;
	if (!RA3PhysicsBehavior::ra3NewUpdate() || !mover->takePose( TheGameLogic->getFrame(), &pose, &ax, &ay ))
		return;
	pose.z = obj->getPosition()->z;
	if (aboutItself != 0.0f && m_template->m_isAirSurface && isTilted( obj ))
	{
		Matrix3D mtx = *obj->getTransformMatrix();
		mtx.Rotate_Z( aboutItself );
		mtx.Set_Translation( Vector3( pose.x, pose.y, pose.z ) );
		obj->setTransformMatrix( &mtx );
		return;
	}
	facesAt( obj, pose, ax, ay, m_template->m_isAirSurface && !mover->getLoco().level );
}

//-------------------------------------------------------------------------------------------------
/// 73ABC0's end (E1): from where the one before kept it (+84, +68), in half a second (+80, +88)
void RA3Locomotor::ra3BlendHeightFrom( const RA3Locomotor *was )
{
	if (!RA3PhysicsBehavior::ra3NewUpdate() || was == nullptr)
		return;
	m_ra3BlendFrom = was->m_ra3BlendNow + (was->m_template->m_ra3NoMotiveZ ? 0.0f : was->m_preferredHeight);
	m_ra3BlendFrames = (Real)LOGICFRAMES_PER_SECOND * 0.5f;
}

//-------------------------------------------------------------------------------------------------
/** (715ED0) NO_MOTIVE_FORCE: at its layer's height, whatever the slope; more than 40 above a bridge's, once the game runs, it stays where
	it is. Come from another locomotor, that one's height goes in half a second (73ABC0). Not a held one, nor one that throws itself (FALSE).
	Not done: PreferredHeight (+68), which no NO_MOTIVE_FORCE locomotor of the four games sets; 715500, the looks of wading (+378, on no template).
	CSE_RA3_GROUND_LAYER_OLD=1: RA3PhysicsBehavior::floorHeight, with ours for what is not a ground unit's (a pad, a deck, the sea under an aircraft) */
Bool RA3Locomotor::ra3GroundStep( Object *obj )
{
	if (obj->isDisabledByType( DISABLED_HELD ))
		return FALSE;
	if (obj->getDrawable() != nullptr && obj->getDrawable()->getModelConditionFlags().test( MODELCONDITION_THROWN_PROJECTILE ))
		return FALSE;
	const Coord3D pos = *obj->getPosition();
	Real z = asOriginal( CSE_LOGIC_ENV("CSE_RA3_GROUND_LAYER_OLD") ) ? TheTerrainLogic->getLayerHeight( pos.x, pos.y, obj->getLayer() ) :
		RA3PhysicsBehavior::floorHeight( obj, pos.x, pos.y, pos.z );
	if ((Int)obj->getLayer() >= 2 && TheGameLogic->getFrame() > (UnsignedInt)LOGICFRAMES_PER_SECOND && pos.z - z > 40.0f)
		z = pos.z;
	ra3BlendStep( 0.0f );
	if (m_template->m_ra3NoMotiveZ)
		z += m_ra3BlendNow;
	if (z != pos.z)
		obj->setPositionZ( z );
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3Locomotor::ra3SeaLevelNew() const
{
	static const Int SEA_LEVEL = 1, SEA_LEVEL_SMOOTH_Z = 12;	// (the locomotors' BehaviorZ, the schema's order)
	const Int z = m_template->getRA3BehaviorZ();
	return (z == SEA_LEVEL || (z == SEA_LEVEL_SMOOTH_Z && ra3SeaStepOn())) && RA3PhysicsBehavior::ra3NewUpdate() &&
		asOriginal( CSE_LOGIC_ENV("CSE_RA3_SEA_LEVEL_OLD") );
}

/// 73ABC0's height to go over from, less this locomotor's own, less a part of it each frame for half a second (715ED0, 778AA0, E1)
void RA3Locomotor::ra3BlendStep( Real own )
{
	if (m_ra3BlendFrames == 0.0f)
		return;
	m_ra3BlendNow = (m_ra3BlendFrom - own) / ((Real)LOGICFRAMES_PER_SECOND * 0.5f) * m_ra3BlendFrames;
	m_ra3BlendFrames -= 1.0f;
	if (m_ra3BlendFrames <= 0.0f)
		m_ra3BlendNow = m_ra3BlendFrom = m_ra3BlendFrames = 0.0f;
}

/** 778AA0 (E1), SEA_LEVEL: at its PreferredHeight over the water, or over the ground where there is none: a ship in shallow water goes into the
	ground as deep as it lies. SpeedBasedHeightOffset's part (777D00), and what is left of the height of the locomotor before it. 744630 (E1),
	SEA_LEVEL_SMOOTH_Z: over the water its own steps, to that height and WaterSurfaceHeightOffset's; on the ground no more than on it. A held one
	stays. CSE_RA3_SEA_LEVEL_OLD=1: never under the ground, no height to go over from, and on the ground without its PreferredHeight */
void RA3Locomotor::ra3SeaLevelStep( Object *obj, PhysicsBehavior *physics )
{
	if (obj->isDisabledByType( DISABLED_HELD ))
		return;
	Coord3D pos = *obj->getPosition();
	Real level = 0.0f;
	const Bool onWater = TheTerrainLogic->isUnderwater( pos.x, pos.y, &level );
	if (!onWater)
		level = TheTerrainLogic->getLayerHeight( pos.x, pos.y, obj->getLayer() );
	if (!m_template->m_ra3SmoothZ)
	{
		ra3BlendStep( m_preferredHeight );
		ra3UpdateSpeedHeightOffset( obj, physics );
		pos.z = m_ra3SpeedHeightOffset + level + (m_ra3BlendNow + m_preferredHeight);
	}
	else if (!onWater)
		pos.z = level;
	else if (!ra3SeaStep( obj, pos, m_preferredHeight + (m_template->m_ra3WaterSurfaceOffset + level) ))
		return;
	obj->setPosition( &pos );
}

//-------------------------------------------------------------------------------------------------
/** 78D510 (E1): the height by BehaviorZ: NO_MOTIVE_FORCE 778AA0's (ra3GroundStep); SURFACE_RELATIVE_HEIGHT and ABSOLUTE_HEIGHT 744BA0,
	SMOOTH_RELATIVE_TO_HIGHEST_LAYER 6FB020 (ra3FlyStep); SEA_LEVEL and SEA_LEVEL_SMOOTH_Z 744630 (ra3SeaLevelStep); 7448F0 and 726FE0
	(ra3FixedHeight). TRUE: each frame. Old switches and Command & Conquer 3's games: ra3OldHeight */
Bool RA3Locomotor::handleBehaviorZ( Object *obj, PhysicsBehavior *physics, const Coord3D &goalPos )
{
	const Bool again = ra3HeightStep( obj, physics, goalPos );
	ra3NoteNextPlace( obj );
	return again;
}

/** (78D510's end, E1; 715E40) where it will be next, for its speed (6FD340): what its step in this frame says (777DC0), else where it is; as much
	higher or lower again as since the frame began. One with FLOATING_Z: where it is, so it has none */
void RA3Locomotor::ra3NoteNextPlace( Object *obj ) const
{
	if (!RA3ObjectExtension::nextPlaceOn())
		return;
	Coord3D next = *obj->getPosition();
	if (!m_template->m_ra3FloatingZ)
	{
		const RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( obj );
		if (ai != nullptr && ai->getRA3Mover() != nullptr)
			ai->getRA3Mover()->ra3StepsNextTo( TheGameLogic->getFrame(), next );
		next.z = next.z * 2.0f - RA3ObjectExtension::poseSaved( obj ).z;
	}
	RA3ObjectExtension::setNextPlace( obj, next );
}

/** (E1) 744BA0 and 744170 do not ask whether it is held (+620 bit 3; 715ED0, 778AA0 and 744630 do), and a held one's AI runs (7114B0). So one held for a
	time, as its factory makes it (7BA770, at 7BB3F4) or as its power goes off (7B5A80, at 7B5C3C), goes to its height meanwhile. Ours holds with HELD too what the original has in FREEFALL (bit 7, whose AI does not
	run: 7CDE50, 7D42E0, 7D6100): those are held with no end, and stay. CSE_RA3_HELD_HEIGHT_OLD=1: every held one stays */
static Bool heldThere( const Object *obj )
{
	return obj->isDisabledByType( DISABLED_HELD ) &&
		!( asOriginal( CSE_LOGIC_ENV("CSE_RA3_HELD_HEIGHT_OLD") ) && obj->getDisabledUntil( DISABLED_HELD ) != FOREVER && obj->getContainedBy() == nullptr );
}

Bool RA3Locomotor::ra3HeightStep( Object *obj, PhysicsBehavior *physics, const Coord3D &goalPos )
{
	enum { GROUND, FLIES, SEA, FIXED } kind = FIXED;
	switch (m_template->m_behaviorZ)
	{
		case Z_NO_Z_MOTIVE_FORCE:				kind = GROUND; break;
		case Z_SURFACE_RELATIVE_HEIGHT:
		case Z_ABSOLUTE_HEIGHT:
		case Z_SMOOTH_RELATIVE_TO_HIGHEST_LAYER:	kind = FLIES; break;
		case Z_SEA_LEVEL:						kind = SEA; break;
		default:								break;
	}
	const char *fixedOld = CSE_LOGIC_ENV("CSE_RA3_HEIGHT_FIXED_OLD");
	if (Sage::tiberiumGame() || !RA3PhysicsBehavior::ra3NewUpdate() || (kind == SEA && !ra3SeaLevelNew()) ||
		(kind == FIXED && fixedOld != nullptr && fixedOld[0] == '1'))
		return ra3OldHeight( obj, physics, goalPos );

	if (m_template->m_ra3WaterTransitionFX)
		ra3WaterCrossing( obj );
	const char *floatingOld = CSE_LOGIC_ENV("CSE_RA3_FLOATING_Z_OLD");
	if (m_template->m_ra3FloatingZ && !(floatingOld != nullptr && floatingOld[0] == '1'))
	{
		// (715E40, E1) as high as the place it goes to; one that goes nowhere has the place it stopped at for that (714C50), so it stays as high as
		// its landing left it (7F3980: within 1 of its pad). CSE_RA3_FLOATING_Z_OLD=1: on the floor under it
		if (goalPos.z != obj->getPosition()->z)
			obj->setPositionZ( goalPos.z );
		return FALSE;
	}
	if (kind == GROUND && m_template->m_ra3WalksAtHeight && asOriginal( CSE_LOGIC_ENV("CSE_RA3_WALK_HEIGHT_OLD") ))
	{
		ra3WalkStep( obj, goalPos );
		return TRUE;
	}
	// (78D510, E1: whether it is to be called again where it stands) no for 715ED0, but for one that is held or throws itself; no for 778AA0 and 744630;
	// yes for the rest. CSE_RA3_STAND_SLEEP_OLD=1: 715ED0's while the height of the locomotor before it goes over; 778AA0 and 744630 always
	const Bool sleeps = asOriginal( CSE_LOGIC_ENV("CSE_RA3_STAND_SLEEP_OLD") );
	if (kind == GROUND)
		return ra3GroundStep( obj ) ? !sleeps && m_ra3BlendFrames != 0.0f : sleeps || m_ra3BlendFrames != 0.0f;
	if (kind == SEA)
		ra3SeaLevelStep( obj, physics );
	else if (kind == FIXED)
		ra3FixedHeight( obj );
	else if (!heldThere( obj ))
		ra3FlyStep( obj, physics, goalPos );
	return !(sleeps && kind == SEA);
}

/** 744BA0, 744170, 6FAF10 (E1), SURFACE_RELATIVE_HEIGHT for one that does not fly (the Tengu's and the Striker-VX's sets for the ground and the
	water): PreferredHeight over what is under it (6FAE90: a bridge, the water, the ground), by the same steps as in the air
	(TakeOffAndLandingSpeed, EasingPercentage): one that has just folded its wings comes down in them. With no PreferredHeight its height is left
	alone. CSE_RA3_WALK_HEIGHT_OLD=1: on the ground at once, as NO_MOTIVE_FORCE */
void RA3Locomotor::ra3WalkStep( Object *obj, const Coord3D &goalPos )
{
	const Bool precise = getFlag( PRECISE_Z_POS );
	if (heldThere( obj ) || (!precise && m_template->m_ra3WalkHeight == 0.0f))
		return;
	Coord3D pos = *obj->getPosition();
	const Real wanted = precise ? goalPos.z : getSurfaceHtAtPt( pos.x, pos.y, pos.z ) + m_template->m_ra3WalkHeight;
	const Real step = obj->isEffectivelyDead() && !m_template->m_ra3LocomotorWorksWhenDead
		? -64.0f / (Real)(LOGICFRAMES_PER_SECOND * LOGICFRAMES_PER_SECOND) : ra3HeightStep( wanted - pos.z );
	if (step != 0.0f)
	{
		pos.z = max( pos.z + step, m_template->m_ra3AbsoluteMinHeightWorldSpace );
		obj->setPosition( &pos );
	}
	obj->clearAndSetModelConditionFlags( MAKE_MODELCONDITION_MASK2( MODELCONDITION_CLIMBING, MODELCONDITION_RAPPELLING ),
		step > 0.5f ? MAKE_MODELCONDITION_MASK( MODELCONDITION_CLIMBING ) : ModelConditionFlags() );	// (744E08 - 744E5B, E2)
}

/** at its preferred height at once, no steps. 7448F0 (E1): FIXED_SURFACE_RELATIVE_HEIGHT above the surface under it (6FAE90), and on the layer that
	is; FIXED_ABSOLUTE_HEIGHT that height itself. 726FE0 (E1): RELATIVE_TO_GROUND_AND_BUILDINGS above the ground and the highest STRUCTURE within
	1 of it. No locomotor of Red Alert 3's has one of the three. (7435B0's mean over those it circles with: not here) */
void RA3Locomotor::ra3FixedHeight( Object *obj )
{
	const Coord3D at = *obj->getPosition();
	Real under = 0.0f;
	if (m_template->m_behaviorZ == Z_FIXED_SURFACE_RELATIVE_HEIGHT)
	{
		const PathfindLayerEnum layer = TheTerrainLogic->getLayerForDestination( &at );
		if (layer != obj->getLayer())
			obj->setLayer( layer );
		under = getSurfaceHtAtPt( at.x, at.y, at.z );
	}
	else if (m_template->m_behaviorZ == Z_RELATIVE_TO_GROUND_AND_BUILDINGS)
	{
		Real highest = 0.0f;
		ObjectIterator *iter = ThePartitionManager->iterateObjectsInRange( &at, 1.0f, FROM_BOUNDINGSPHERE_2D, nullptr );
		MemoryPoolObjectHolder hold( iter );
		for (Object *other = iter->first(); other != nullptr; other = iter->next())
			if (other->isKindOf( KINDOF_STRUCTURE ))
				highest = max( highest, other->getGeometryInfo().getMaxHeightAbovePosition() );
		under = TheTerrainLogic->getGroundHeight( at.x, at.y ) + highest;
	}
	else if (m_template->m_behaviorZ != Z_FIXED_ABSOLUTE_HEIGHT)
		return;
	obj->setPositionZ( under + m_preferredHeight );
}

//-------------------------------------------------------------------------------------------------
static Bool hoverAlone();

Bool RA3Locomotor::locoUpdate_maintainCurrentPosition( Object *obj )
{
	if (RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( obj ))
		if (RA3Mover *mover = ai->getRA3Mover())
			mover->ra3Stands( obj, m_template->m_appearance == LOCO_WINGS && !isRA3Vertical() && obj->isAboveTerrain() && !ra3StaysInHold( obj ) );
	// (7D8120 -> 71BE50, E1) nor is it MOVING, but for a HOVER one and a winged one; that goes after the others, which stay a frame longer so (ra3Stands).
	// CSE_RA3_STAND_LOOK_OLD=1: as its state left it
	const Int kind = m_template->m_ra3Appearance;
	if (kind >= 0 && kind != RA3_APP_HOVER && kind != RA3_APP_HOVER_TANK && kind != RA3_APP_WINGS && asOriginal( CSE_LOGIC_ENV("CSE_RA3_STAND_LOOK_OLD") ))
		if (const Drawable *draw = obj->getDrawable())
			if (draw->getModelConditionFlags().test( MODELCONDITION_MOVING ))
				obj->clearModelConditionState( MODELCONDITION_MOVING );
	if (hoverAlone() && ra3OverWater744On())
		ra3OverWater744( obj );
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
				// (7D8120, E1) one that has no goal stands like any other, if only for a frame. E3 (t47q-a, the airfield's repair drones 979 to 981): 49 of 49
				// times it comes to 7D8120 with 1.25, stands there for one to three frames, and its next way begins from 0. Whom it reaches: HOVER in the air
				// with an AIUpdate and the unit machine: the repair drones, the Rocket Angel, the Burst Drone, the Striker-VX, the point defence drone, the
				// flying effects. CSE_RA3_DRONE_CARRY_OLD=1: it goes on from its speed
				if (!asOriginal( CSE_LOGIC_ENV("CSE_RA3_DRONE_CARRY_OLD") ) && RA3Mover::droneHoverMoverOn( obj, this ) && mover->getLoco().speed > 0.0f)
					mover->ra3CarrySpeed( mover->getLoco().speed );
				mover->ra3HoverStop();
			}
	if (RA3Mover::h0ClearOn( obj ))
		if (RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( obj ))
			if (RA3Mover *mover = ai->getRA3Mover())
				mover->ra3H0Drop();
	// (7D8120's case 4, 7D02D0, E1: HOLD_BY_STEP) nothing takes a winged one's speed, whatever its machine, on the ground or over it
	const Bool keepsSpeed = m_template->m_appearance == LOCO_WINGS && !isRA3Vertical() && asOriginal( CSE_LOGIC_ENV("CSE_RA3_HOLD_BY_STEP_OLD") );
	if (ra3LocoStopSpeedZeroOn() && !RA3Mover::wingsOn( obj ) && !keepsSpeed)
		if (RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( obj ))
			if (RA3Mover *mover = ai->getRA3Mover())
				mover->ra3HoverStop();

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
/** (E1: 7F3980, 812C80, 8009F0, 812610) nothing hovers in the original after a take-off: the top of it is left as the goal (+548 = 2), nothing clears that
	till the next move, and the mover steps to where it is. Ours keeps that goal as well (RA3JetAIUpdate::ra3VerticalByMover), so the note of a
	hover only kept it from its ring once the goal had gone (a shot, a push, a temporary state). CSE_RA3_HOVER_BY_GOAL_OLD=1: noted, as before;
	and with the switches that leave no such goal */
static Bool hoversByNote( const RA3JetAIUpdate *jet, Coord3D *at )
{
	if (jet == nullptr || (asOriginal( CSE_LOGIC_ENV("CSE_RA3_HOVER_BY_GOAL_OLD") ) && RA3JetAIUpdate::ra3VerticalByMover() &&
			RA3JetAIUpdate::ra3Landing112( CSE_LOGIC_ENV("CSE_RA3_BORN_RISE_OLD") ) &&
			RA3JetAIUpdate::ra3Landing112( CSE_LOGIC_ENV("CSE_RA3_AIR_BORN_STATE_OLD") )))
		return FALSE;
	return jet->ra3Hover( at );
}

/** 778800, 714AB0 (E1): it stops, and the place is the one it circles round. The nearest other of its player's within 300 that circles (7149A0:
	a CirclingRadius, no goal, a place of its own, fewer than 4 with it) and whose place is within 100 of it (200 in one formation): it joins
	that one's ring, and its place goes over to that one's in two seconds (714C50) */
void RA3Locomotor::ra3HoldJoin( Object *obj )
{
	m_ra3HoldFrom = m_maintainPos;
	m_ra3HoldLeft = 2.0f * (Real)LOGICFRAMES_PER_SECOND;	// (714BA0, E2: 2 x 15)
	if (obj == nullptr || m_template->m_appearance != LOCO_WINGS || isRA3Vertical() || !ra3CircleJoinOn( obj ))
		return;
	const RA3JetAIUpdate *jet = RA3JetAIUpdate::of( obj );
	if (hoversByNote( jet, nullptr ) || m_template->m_ra3CirclingRadius <= 0.0f)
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
			if (o == obj || o->getControllingPlayer() != obj->getControllingPlayer() || (o->isEffectivelyDead() && ra3HoldRingOn()))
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
/// 75BEF0 (E1): out of the ring, the others move up; the last one out ends it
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

/// 76D470 (E1): one with a CirclingRadius; its place goes too (AI+432 to 460), so that nobody joins it where it was
void RA3Locomotor::ra3HoldForget()
{
	if (m_template->m_ra3CirclingRadius <= 0.0f)
		return;
	ra3HoldLeave();
	m_ra3HoldFrom.zero();
	m_ra3HoldCentre.zero();
	m_ra3HoldHasCentre = FALSE;
	m_ra3HoldPace = 1.0f;
	m_ra3HoldLeft = 0.0f;
}

//-------------------------------------------------------------------------------------------------
/** 7435B0 (E1): the mean over those of its ring (their PreferredHeight with what is left to go over, CirclingRadius, CirclingSpeed, Speed); one
	alone has none: 0 */
Real RA3Locomotor::ra3HoldMean( HoldValue which ) const
{
	if (m_ra3HoldTable == nullptr || m_ra3HoldTable->ids.size() < 2)
		return 0.0f;
	Real sum = 0.0f;
	for (const ObjectID id : m_ra3HoldTable->ids)
	{
		const RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( TheGameLogic->findObjectByID( id ) );
		const RA3Locomotor *l = ai != nullptr ? ai->getRA3CurLocomotor() : nullptr;
		if (l == nullptr)
			continue;
		switch (which)
		{
		case HOLD_HEIGHT:		sum += l->m_ra3BlendNow + l->m_preferredHeight; break;
		case HOLD_RADIUS:		sum += l->m_template->m_ra3CirclingRadius; break;
		case HOLD_SPEED_SHARE:	sum += l->m_template->m_ra3CirclingSpeed; break;
		case HOLD_SPEED:		sum += l->m_baseMaxSpeed; break;
		}
	}
	return sum / (Real)m_ra3HoldTable->ids.size();
}

/// 7440D0 (E1): the ring's mean CirclingRadius, or its own
Real RA3Locomotor::ra3HoldRadius( Real own ) const
{
	const Real mean = ra3HoldMean( HOLD_RADIUS );
	return mean != 0.0f ? mean : own;
}

Bool RA3Locomotor::ra3HoldRingOn()
{
	return asOriginal( CSE_LOGIC_ENV("CSE_RA3_HOLD_RING_OLD") );
}

/// Its place in the ring, 0 the first
Int RA3Locomotor::ra3HoldPlace( ObjectID id ) const
{
	if (m_ra3HoldTable == nullptr)
		return 0;
	const std::vector<ObjectID> &ids = m_ra3HoldTable->ids;
	const std::vector<ObjectID>::const_iterator it = std::find( ids.begin(), ids.end(), id );
	return it != ids.end() ? (Int)(it - ids.begin()) : 0;
}

/// 7434B0 (E1): the bounding circles of those in these places, together
Real RA3Locomotor::ra3HoldRadii( const HoldPlaces &places ) const
{
	Real sum = 0.0f;
	for (Int i = 0; i < places.count; ++i)
		if (places.of[i] < (Int)m_ra3HoldTable->ids.size())
			if (const Object *o = TheGameLogic->findObjectByID( m_ra3HoldTable->ids[(size_t)places.of[i]] ))
				sum += o->getGeometryInfo().getBoundingCircleRadius();
	return sum;
}

/// 744100 (E1; its table CB1614, E2): how much wider, and faster, the one in that place circles, for the first ones to have room
Real RA3Locomotor::ra3HoldWider( const Object *obj, Real radius ) const
{
	static const HoldPlaces ROOM_FOR[4] = { { {0, 1}, 1 }, { {0, 0}, 0 }, { {0, 1}, 2 }, { {0, 1}, 1 } };
	if (m_ra3HoldTable == nullptr || radius == 0.0f)
		return 1.0f;
	const Int place = ra3HoldPlace( obj->getID() );
	return place < 4 ? (ra3HoldRadii( ROOM_FOR[place] ) + radius) / radius : 1.0f;
}

/** 7D02D0's middle (E1): a place in the ring is 1.5 times the bounding circles of those before it (743570, CB15E4, E2) behind the first one. One
	that is on the wrong side of the ring goes at half the speed (the fourth at half as much more), the others slower or faster by how much
	that place lies ahead of them. The first at its own; when the first is gone each keeps what it had */
void RA3Locomotor::ra3HoldKeepPlace( const Object *obj, const Coord3D &centre )
{
	static const HoldPlaces BEFORE[4] = { { {0, 0}, 0 }, { {0, 0}, 1 }, { {0, 0}, 1 }, { {1, 0}, 2 } };
	const auto along = []( Real x, Real y, Real noneX, Real noneY )
	{
		const Real far2 = x * x + y * y;
		Coord2D way = { noneX, noneY };
		if (far2 > 0.0001f)
		{
			const Real one = 1.0f / sqrtf( far2 );
			way.x = x * one;
			way.y = y * one;
		}
		return way;
	};
	if (m_ra3HoldTable == nullptr || m_ra3HoldTable->ids.empty())
		return;
	if (m_ra3HoldTable->ids[0] == obj->getID())
	{
		m_ra3HoldPace = 1.0f;
		return;
	}
	const Object *first = TheGameLogic->findObjectByID( m_ra3HoldTable->ids[0] );
	if (first == nullptr)
		return;
	const Int place = min( ra3HoldPlace( obj->getID() ), 3 );
	const Real behind = place != 0 ? ra3HoldRadii( BEFORE[place] ) * -1.5f : 0.0f;
	const Coord3D *itsWay = first->getUnitDirectionVector2D(), *myWay = obj->getUnitDirectionVector2D(), *at = obj->getPosition();
	const Real x = first->getPosition()->x + itsWay->x * behind, y = first->getPosition()->y + itsWay->y * behind;
	const Coord2D toPlace = along( x - at->x, y - at->y, -1.0f, 0.0f );
	const Coord2D placeOut = along( x - centre.x, y - centre.y, 1.0f, 0.0f );
	const Coord2D meOut = along( at->x - centre.x, at->y - centre.y, 0.7f, 0.7f );
	if (meOut.x * placeOut.x + meOut.y * placeOut.y <= 0.0f)
		m_ra3HoldPace = place <= 2 ? 0.5f : 1.5f;
	else
		m_ra3HoldPace = myWay->x * toPlace.x + myWay->y * toPlace.y + 1.0f;
}

/// 714C50 (E1): the place it circles round, on its way from its own to its ring's; 7DCFD0 counts the frames
Coord3D RA3Locomotor::ra3HoldCentreNow() const
{
	Coord3D c = m_maintainPos;
	if (m_ra3HoldLeft > 0.0f)
	{
		const Real part = m_ra3HoldLeft / (2.0f * (Real)LOGICFRAMES_PER_SECOND);
		c.x += (m_ra3HoldFrom.x - c.x) * part;
		c.y += (m_ra3HoldFrom.y - c.y) * part;
		c.z += (m_ra3HoldFrom.z - c.z) * part;
	}
	return c;
}

//-------------------------------------------------------------------------------------------------
/** 777D00 (E1), the hydrofoil's SpeedBasedHeightOffset: a tenth of the way each frame to its share by the speed it has (+56), of what it may go at now
	(75C8C0, its cap). CSE_RA3_RISE_PACE_OLD=1: of its top speed, neither its reverse nor its target's counted, and none but in a frame it steps in */
void RA3Locomotor::ra3UpdateSpeedHeightOffset( const Object *obj, const PhysicsBehavior *physics )
{
	if (obj == nullptr || !ra3LocoXsdOn( obj ) || m_template->m_ra3SpeedBasedHeightOffset == 0.0f)
		return;
	const RA3AIUpdateInterface *its = RA3AIUpdateInterface::of( obj );
	if (its != nullptr && its->getRA3Mover() != nullptr && RA3Mover::handles( obj, this ) && asOriginal( CSE_LOGIC_ENV("CSE_RA3_RISE_PACE_OLD") ))
	{
		const Real part = its->getRA3Mover()->getLoco().speed / (ra3PaceNow( obj ) + 0.001f);
		const Real height = m_template->m_ra3SpeedBasedHeightOffset * (part >= 0.0f ? min( part, 1.0f ) : 0.0f);
		m_ra3SpeedHeightOffset = (height - m_ra3SpeedHeightOffset) * 0.1f + m_ra3SpeedHeightOffset;
		return;
	}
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
/// 8E7400 (E1): the highest corner of the ground's 10-unit squares on the way from one place to another, the last one's not among them
static Real ra3HighestGround( const Coord3D &from, const Coord3D &to )
{
	Int x = (Int)(from.x * 0.1f), y = (Int)(from.y * 0.1f);
	const Int wayX = (Int)(to.x * 0.1f) - x, wayY = (Int)(to.y * 0.1f) - y;
	const Int squares = max( abs( wayX ), abs( wayY ) ), side = min( abs( wayX ), abs( wayY ) );
	const Bool alongX = abs( wayX ) >= abs( wayY );
	const Int stepX = wayX < 0 ? -1 : 1, stepY = wayY < 0 ? -1 : 1;
	if (squares == 0)
		return TheTerrainLogic->getGroundHeight( x * 10.0f, y * 10.0f );
	Real highest = 0.0f;
	Int rest = squares / 2;
	for (Int i = 0; i < squares; ++i)
	{
		for (Int corner = 0; corner < 4; ++corner)
			highest = max( highest, TheTerrainLogic->getGroundHeight( (x + (corner & 1)) * 10.0f, (y + (corner >> 1)) * 10.0f ) );
		rest += side;
		if (rest >= squares)
		{
			rest -= squares;
			if (alongX)
				y += stepY;
			else
				x += stepX;
		}
		if (alongX)
			x += stepX;
		else
			y += stepY;
	}
	return highest;
}

/** 716050 (E1, E2): the highest ground from there to so far on the way it faces, or the surface under it when that is off the map; itself off
	the map: its own height. (Of the ground only: the water ahead does not count.) While it turns, a second place too: meant to be 45 degrees to
	that side, but the turn is made about the x axis (6FFF50's axis is 1, 0, 0), so it is the first with its y shortened, for either side */
static Real ra3HighestAhead( const Object *obj, const Coord3D &pos, Real surface, Real reach, Bool turning )
{
	Region3D map;
	TheTerrainLogic->getExtent( &map );
	const auto isOn = [&map]( const Coord3D &p ) { return map.lo.x < p.x && p.x < map.hi.x && map.lo.y < p.y && p.y < map.hi.y; };
	if (!isOn( pos ))
		return obj->getPosition()->z;
	Real highest = surface;
	const Coord3D *way = obj->getUnitDirectionVector2D();
	Coord3D to = pos;
	to.x += way->x * reach;
	to.y += way->y * reach;
	if (isOn( to ))
		highest = ra3HighestGround( pos, to );
	if (turning)
	{
		to.y = pos.y + way->y * reach * Cos( PI / 4.0f );
		if (isOn( to ))
			highest = max( highest, ra3HighestGround( pos, to ) );
	}
	return highest;
}

//-------------------------------------------------------------------------------------------------
/** 744BA0 (E1): how high over the surface it wants to be. An airborne target that is not parked, landing or coming down to let its riders
	out looks ahead (LookAheadMult, a second of its speed): over what rises by more than TakeOffAndLandingSpeed it goes up in good time, a part
	of the rise in each of TakeOffAndLandingSlowDownTime's frames (7449C0). Any other, and one that looks at nothing: its PreferredHeight
	(744170). Those that circle together: the mean of theirs.
	One with a PreferredAttackHeight that does not look ahead: ra3HeightByAttack. In the air an attack never changes the height.
	Not done: 744170 with MOVING_TO_DISMOUNT, to the ground: only SwitchLocomotorsSpecialAbilityUpdate sets it (C44054: 76BC40, 785330, E2), which no
	data of Red Alert 3 or Uprising has; a transport that lets its riders out does not */
Real RA3Locomotor::ra3HeightOver( const Object *obj, const Coord3D &pos, Real surface, Bool &ahead ) const
{
	static const Int lettingOut = RA3WeaponStatuses::statusIndex( "MOVING_TO_DISMOUNT" );
	const Real mean = ra3HoldMean( HOLD_HEIGHT );
	const Real height = mean != 0.0f ? mean : m_preferredHeight;
	ahead = obj->testStatus( OBJECT_STATUS_AIRBORNE_TARGET ) && !parkedOrLanding( obj, FALSE ) && m_template->m_ra3LookAheadMult != 0.0f &&
		!(lettingOut >= 0 && RA3WeaponStatuses::isOn( obj, lettingOut ));
	if (!ahead)
		return m_template->m_ra3PreferredAttackHeight > 0.0f && obj->isEffectivelyDead() ? 0.0f : height;
	const RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( obj );
	const RA3Mover *mover = ai != nullptr ? ai->getRA3Mover() : nullptr;
	const Real speed = mover != nullptr ? mover->getLoco().speed : 0.0f;
	// LOOK_TURN (716050, E1): while it has TURN_LEFT or TURN_RIGHT, which over half its top speed it has only with EnableHighSpeedTurnFlags (7788C0).
	// CSE_RA3_LOOK_TURN_OLD=1: as it turns or circles at all
	const Bool turning = mover != nullptr && (asOriginal( CSE_LOGIC_ENV("CSE_RA3_LOOK_TURN_OLD") ) && turnShownOn()
		? (mover->getLoco().turnShown & (RA3_TURN_SHOWN_LEFT | RA3_TURN_SHOWN_RIGHT)) != 0
		: getFlag( MAINTAIN_POS_IS_VALID ) || mover->getLoco().turnDir != 0);
	const Real rise = ra3HighestAhead( obj, pos, surface, m_template->m_ra3LookAheadMult * (Real)LOGICFRAMES_PER_SECOND * speed, turning ) - surface;
	if (rise <= m_template->m_ra3RawTakeOffSpeed)
		return height;
	return height + rise / (m_template->m_ra3RawSlowDownTime == 0.0f ? 1.0f : ceilf( m_template->m_ra3RawSlowDownTime * (Real)LOGICFRAMES_PER_SECOND ));
}

//-------------------------------------------------------------------------------------------------
/// (744170 -> 6D9520, E2) an attack it makes as it moves: one ordered to attack something does not count. CSE_RA3_HEIGHT_ORDERED_OLD=1: any attack
static Bool attacksFromOnHigh( const Object *obj )
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_HEIGHT_ORDERED_OLD");
	return Sage::tiberiumGame() || (old != nullptr && old[0] == '1') ? obj->getAI()->isAttacking() : RA3Push::attacksOnItsWay( obj );
}

//-------------------------------------------------------------------------------------------------
/** ATTACK_HEIGHT (744170, E1): how high over the surface one with a PreferredAttackHeight wants to be while it is no airborne target yet (in the data the
	drone a Hammer Tank sends out, as it takes off). It needs a weapon and a CirclingRadius. Attacking within that radius of its goal it
	comes near: from PreferredHeight at the radius to PreferredAttackHeight at the goal. Its weapon no longer ready, or no attack any more: it goes
	away, back at PreferredHeight at half the radius; as high as that, it may begin again. Never the mean of those it circles with. (Its
	stages 4 and 5, by its JetLocomotorData, nothing enters.) A dead one: down, SPLATTED once at the surface.
	CSE_RA3_ATTACK_HEIGHT_OLD=1: its PreferredHeight */
Real RA3Locomotor::ra3HeightByAttack( Object *obj, Real over )
{
	enum { FAR_OFF, COMES_NEAR, GOES_AWAY };
	if (obj->isEffectivelyDead())
	{
		if (over <= 0.0f)
			obj->setModelConditionState( MODELCONDITION_SPLATTED );
		return 0.0f;
	}
	const AIUpdateInterface *ai = obj->getAI();
	if (ai == nullptr)
		return m_preferredHeight;
	const Weapon *weapon = obj->getCurrentWeapon();
	const Real radius = m_template->m_ra3CirclingRadius;
	if (weapon == nullptr || radius <= 0.0f)
	{
		m_ra3AttackHeightState = FAR_OFF;
		return m_preferredHeight;
	}
	const Coord3D *goal = SageStateKernel::point( *ai->getRootStateMachine() );
	const Real dx = goal->x - obj->getPosition()->x, dy = goal->y - obj->getPosition()->y;
	const Real off = sqrtf( dy * dy + dx * dx );
	const Real attackHeight = m_template->m_ra3PreferredAttackHeight;
	const auto at = [this, attackHeight]( Real part ) { return min( part, 1.0f ) * (m_preferredHeight - attackHeight) + attackHeight; };
	switch (m_ra3AttackHeightState)
	{
		case COMES_NEAR:
			if (weapon->getStatus() != READY_TO_FIRE || !attacksFromOnHigh( obj ))
				m_ra3AttackHeightState = GOES_AWAY;
			return at( off / radius );
		case GOES_AWAY:
			if (over >= m_preferredHeight)
				m_ra3AttackHeightState = FAR_OFF;
			return at( off / radius * 2.0f );
		default:
			if (!getFlag( MAINTAIN_POS_IS_VALID ) && radius > off && attacksFromOnHigh( obj ))
				m_ra3AttackHeightState = COMES_NEAR;
			return m_preferredHeight;
	}
}

//-------------------------------------------------------------------------------------------------
/** 7D02D0's beginning (E1): it does not circle, and stays where it is and as fast as it was: parked, landing or taking off (6FDE10), coming down
	to let its riders out, just built, carried as a part of another (COMBINED_CHILD), or at its ability with NO_CIRCLE_WHILE_USING_SPECIALPOWER */
Bool RA3Locomotor::ra3StaysInHold( const Object *obj ) const
{
	static const Int lettingOut = RA3WeaponStatuses::statusIndex( "MOVING_TO_DISMOUNT" );
	static const Int atAbility = RA3WeaponStatuses::statusIndex( "SPECIAL_ABILITY_PACKING_UNPACKING_OR_USING" );
	const auto is = [obj]( Int status ) { return status >= 0 && RA3WeaponStatuses::isOn( obj, status ); };
	const Drawable *draw = obj->getDrawable();
	return parkedOrLanding( obj, FALSE ) || is( lettingOut ) ||
		(draw != nullptr && (draw->getModelConditionFlags().test( MODELCONDITION_JUST_BUILT ) ||
			draw->getModelConditionFlags().test( MODELCONDITION_COMBINED_CHILD ))) ||
		(m_template->m_ra3JetNoCircleWhileUsingSpecialPower && is( atAbility ));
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
/** 7D02D0 (E1): round its place: to a point three quarters of its distance and a quarter of the radius out from it, 11.25 degrees short of the far
	side, its nose straight there. No radius: as narrow as it can turn. CSE_RA3_HOLD_RING_OLD=1: those in one ring do not mind each other, and
	their place is the ring's at once */
void RA3Locomotor::maintainCurrentPositionWings( Object *obj, PhysicsBehavior *physics )
{
	DEBUG_ASSERTCRASH( getFlag( MAINTAIN_POS_IS_VALID ), ("invalid maintain pos") );
	physics->setTurning( TURN_NONE );
	const Bool ring = ra3HoldRingOn();
	const Coord3D centre = ring ? ra3HoldCentreNow() : m_maintainPos;
	m_ra3HoldLeft = max( m_ra3HoldLeft - 1.0f, 0.0f );
	// (CSE_RA3_HOLD_STAY_OLD=1: only at an ability, and by the ability's other statuses)
	const Bool stayNew = asOriginal( CSE_LOGIC_ENV("CSE_RA3_HOLD_STAY_OLD") );
	if (stayNew ? ra3StaysInHold( obj ) : ra3ShouldSkipCircleForSpecialPower( obj ))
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
			const Real wider = ring ? ra3HoldWider( obj, radius ) : 1.0f;
			radius *= wider;
			if (radius == 0.0f)
				radius = calcMinTurnRadius( wbdt, nullptr, obj );
			Real aim = PI - PI / 16.0f;
			if (radius < 0.0f)
			{
				radius = -radius;
				aim = -aim;
			}
			const Coord3D *wpos = obj->getPosition();
			const Real wdx = centre.x - wpos->x, wdy = centre.y - wpos->y;
			const Bool facingOld = CSE_LOGIC_ENV("CSE_RA3_W_HOLDFACING_OLD") && CSE_LOGIC_ENV("CSE_RA3_W_HOLDFACING_OLD")[0] == '1';
			const Bool atCentre = facingOld ? (isNearlyZero( wdx ) && isNearlyZero( wdy )) : (fabs( wdx ) < 0.001f && fabs( wdy ) < 0.001f);
			Real a = atCentre ? (facingOld ? obj->getOrientation() : (obj->getOrientation() + PI)) : DETMATH_atan2( wdy, wdx );
			a += aim;
			const Real k = 0.75f * sqrtf( wdx * wdx + wdy * wdy ) + 0.25f * radius;
			Coord3D spot = centre;
			spot.x += Cos( a ) * k;
			spot.y += Sin( a ) * k;
			const Bool speedOld = CSE_LOGIC_ENV("CSE_RA3_W_HOLDSPEED_OLD") && CSE_LOGIC_ENV("CSE_RA3_W_HOLDSPEED_OLD")[0] == '1';
			Real topNow = getMaxSpeedForCondition( wbdt );
			Real want = m_template->m_ra3CirclingSpeed > 0.0f
				? ((speedOld ? topNow : getMaxSpeedForCondition( BODY_PRISTINE )) * m_template->m_ra3CirclingSpeed)
				: getMinSpeed();
			if (ring)
			{
				// (743CB0, E1) CirclingSpeed's part of Speed, not counting what the modifiers make of it, by its place in the ring; the top
				// speed too while the first one circles (75C8C0)
				ra3HoldKeepPlace( obj, centre );
				const Real share = ra3HoldMean( HOLD_SPEED_SHARE ), speed = ra3HoldMean( HOLD_SPEED );
				if (!speedOld)
					want = (share != 0.0f ? share : m_template->m_ra3CirclingSpeed) * (speed != 0.0f ? speed : m_baseMaxSpeed);
				want *= m_ra3HoldPace * wider;
				const Object *first = m_ra3HoldTable != nullptr && !m_ra3HoldTable->ids.empty() ? TheGameLogic->findObjectByID( m_ra3HoldTable->ids[0] ) : nullptr;
				const RA3AIUpdateInterface *firstAI = RA3AIUpdateInterface::of( first );
				if (firstAI != nullptr && !firstAI->hasLocomotorGoal())
					topNow *= m_ra3HoldPace * wider;
			}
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
			const Bool hovers = hoversByNote( wjet, &hoverAt );
			if (hovers)
				spot = hoverAt;
			else if (ring && !facingOld && !speedOld && stayNew && asOriginal( CSE_LOGIC_ENV("CSE_RA3_CIRCLE_TURN_LOOK_OLD") ) &&
				asOriginal( CSE_LOGIC_ENV("CSE_RA3_HOLD_BY_STEP_OLD") ))
			{
				RA3StepParams p = ra3StepParams( obj );
				if (!asOriginal( CSE_LOGIC_ENV("CSE_RA3_RING_SPEED_OLD") ))
					p.maxSpeed = topNow;
				p.toPoint = true;
				p.clamp = true;		// (+162 on for it, whatever its ClampOrientationToPathTangent)
				const Real turned = mover->circleStep( obj, spot, want, p );
				if (RA3PhysicsBehavior *ra3Phys = dynamic_cast<RA3PhysicsBehavior *>( physics ))
					ra3Phys->ra3WakeForMoverPose();
				ra3PlacePose( obj, mover, turned );
				return;
			}
			mover->holdStep( obj, spot, want, up, down, ra3TurnParams( obj ) );
			// (7D02D0's end -> 7788C0, E1) it shows that it turns to the right, whichever way it circles; over half its top speed only with
			// EnableHighSpeedTurnFlags. CSE_RA3_CIRCLE_TURN_LOOK_OLD=1: no turn, as before
			if (asOriginal( CSE_LOGIC_ENV("CSE_RA3_CIRCLE_TURN_LOOK_OLD") ))
			{
				RA3MoverLoco &circling = mover->getLoco();
				circling.turnDir = -1;
				circling.shortLeg = false;
				RA3MoverStep::showTurn( circling, ra3TurnParams( obj ) );
			}
			if (RA3PhysicsBehavior *ra3Phys = dynamic_cast<RA3PhysicsBehavior *>( physics ))
				ra3Phys->ra3WakeForMoverPose();
			ra3PlacePose( obj, mover );
			return;
		}
	}
	// (7D02D0, E1: nothing) on the ground it does not circle, and its speed stays as it was
	if (stayNew && !obj->isAboveTerrain() && asOriginal( CSE_LOGIC_ENV("CSE_RA3_HOLD_BY_STEP_OLD") ))
		return;
	if (RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( obj ))
		ai->ra3MoverForHold()->ra3HoverStop();
	return;
}

//-------------------------------------------------------------------------------------------------
Bool RA3Locomotor::ra3OverWater744On()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_OVER_WATER_744_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/// OVER_WATER_HOVER (744000's two callers, 79CFA0 and 744150 of 7D8120; E1): only a HOVER one asks for the water under it, as it moves and as it stands. Any
/// other is over water by its locomotor's ActiveModelConditions and ActiveObjectStatus alone. CSE_RA3_OVER_WATER_HOVER_OLD=1: all ask, as they
/// move (so one on a bridge is over water)
static Bool hoverAlone()
{
	return asOriginal( CSE_LOGIC_ENV("CSE_RA3_OVER_WATER_HOVER_OLD") );
}

void RA3Locomotor::ra3OverWater744( Object *obj, const Coord3D *was )
{
	if (hoverAlone() && m_template->m_ra3Appearance != RA3_APP_HOVER && m_template->m_ra3Appearance != RA3_APP_HOVER_TANK)
		return;
	// (79CFA0, E1) asked with the place its step began at: a frame later than it gets there. CSE_RA3_OVER_WATER_WAS_OLD=1: where the step put it
	const Coord3D *at = was != nullptr && asOriginal( CSE_LOGIC_ENV("CSE_RA3_OVER_WATER_WAS_OLD") ) ? was : obj->getPosition();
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

#include "RA3LocomotorOld.inl"	// (the switches' and Command & Conquer 3's ways)
