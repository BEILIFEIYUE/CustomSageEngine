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

// CC3StrafeAreaUpdate.cpp -- Command & Conquer 3's StrafeAreaUpdate (CC3StrafeAreaUpdate.h)

#include "PreRTS.h"

#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/CC3StrafeAreaUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/RA3RunOffMapBehavior.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Locomotor.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"
#include "WWMath/DetMath.h"

//-------------------------------------------------------------------------------------------------
CC3StrafeAreaUpdate::CC3StrafeAreaUpdate( Thing *thing, const ModuleData *moduleData ) : RA3StrafeAreaUpdate( thing, moduleData )
{
	m_target.zero();
	m_exit.zero();
	m_diveStart.zero();
	m_climbStart.zero();
}
CC3StrafeAreaUpdate::~CC3StrafeAreaUpdate()
{
	deleteInstance( m_weapon );
}

//-------------------------------------------------------------------------------------------------
static Real distance2D( const Coord3D &a, const Coord3D &b )
{
	return sqrtf( (a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) );
}

//-------------------------------------------------------------------------------------------------
static void setCondition( Object *obj, const char *name, Bool on )
{
	const Int bit = ModelConditionFlags::getSingleBitFromName( name );
	if (bit < 0)
		return;
	if (on)
		obj->setModelConditionState( (ModelConditionFlagType)bit );
	else
		obj->clearModelConditionState( (ModelConditionFlagType)bit );
}

//-------------------------------------------------------------------------------------------------
const RA3StrafeAreaUpdateModuleData *CC3StrafeAreaUpdate::data() const
{
	return static_cast<const RA3StrafeAreaUpdateModuleData *>( getModuleData() );
}

//-------------------------------------------------------------------------------------------------
static RA3Locomotor *locomotorOf( Object *obj )
{
	RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( obj );
	return ai != nullptr ? ai->getRA3CurLocomotor() : nullptr;
}

//-------------------------------------------------------------------------------------------------
Weapon *CC3StrafeAreaUpdate::ownWeapon()
{
	const AsciiString &name = data()->m_weaponName;
	if (m_weapon == nullptr && !name.isEmpty())
		if (const WeaponTemplate *tmpl = TheWeaponStore->findWeaponTemplate( name ))
		{
			m_weapon = TheWeaponStore->allocateNewWeapon( tmpl, PRIMARY_WEAPON );
			m_weapon->loadAmmoNow( getObject() );
		}
	return m_weapon;
}

//-------------------------------------------------------------------------------------------------
/// (6245F1)
void CC3StrafeAreaUpdate::strafe( const Coord3D &, const Coord3D &aim, Real, Real, Real, Int, const Coord3D * )
{
	AIUpdateInterface *ai = getObject()->getAI();
	if (ai == nullptr)
		return;
	m_stage = COMING;
	m_target = aim;
	m_exit = TheTerrainLogic->findClosestEdgePoint( &m_target );
	ai->aiMoveToPosition( &m_target, CMD_FROM_AI );
	setWakeFrame( getObject(), UPDATE_SLEEP_NONE );
}

//-------------------------------------------------------------------------------------------------
/// (5DC054)
UpdateSleepTime CC3StrafeAreaUpdate::update()
{
	Object *obj = getObject();
	if (obj->isEffectivelyDead() || obj->getAI() == nullptr || m_stage == WAITING)
		return UPDATE_SLEEP_FOREVER;
	switch (m_stage)
	{
		case COMING:
			comingFrame();
			break;
		case STRAFING:
			strafingFrame();
			break;
		case PULLING_UP:
			pullingUpFrame();
			break;
		default:
			leave();
			return UPDATE_SLEEP_FOREVER;
	}
	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
/// (602C95)
void CC3StrafeAreaUpdate::comingFrame()
{
	Object *obj = getObject();
	if (data()->m_preattackDistance < distance2D( *obj->getPosition(), m_target ))
		return;
	setCondition( obj, "ATTACKING", TRUE );
	obj->setStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_IS_ATTACKING ) );
	m_stage = STRAFING;
	m_diveStart = *obj->getPosition();
}

//-------------------------------------------------------------------------------------------------
/// (5C855E) not past it yet, the way it faces
Bool CC3StrafeAreaUpdate::isAhead( const Coord3D &at ) const
{
	const Coord3D &pos = *getObject()->getPosition();
	const Real facing = getObject()->getOrientation();
	return DETMATH_cosf( facing ) * (pos.x - at.x) + DETMATH_sinf( facing ) * (pos.y - at.y) < 0.0f;
}

//-------------------------------------------------------------------------------------------------
/// (62466D)
void CC3StrafeAreaUpdate::strafingFrame()
{
	Object *obj = getObject();
	const RA3StrafeAreaUpdateModuleData *d = data();
	const Coord3D pos = *obj->getPosition();
	const Real away = distance2D( pos, m_target );
	if (d->m_ra3DivingFloor > 0.0001f)
		if (RA3Locomotor *loco = locomotorOf( obj ))
		{
			// (5DC0BB) down half a wave over the way from PreattackDistance to Radius
			loco->restorePreferredHeightFromTemplate();
			const Real half = (loco->getPreferredHeight() - d->m_ra3DivingFloor) * 0.5f;
			const Real wave = DETMATH_cosf( distance2D( pos, m_diveStart ) * PI / (d->m_preattackDistance - d->m_radius) );
			loco->setPreferredHeight( wave * half + d->m_ra3DivingFloor + half );
		}
	Weapon *weapon = ownWeapon();
	if (weapon != nullptr && weapon->getStatus() == READY_TO_FIRE && weapon->isWithinAttackRange( obj, &m_target ))
	{
		// (5C85F9) TargetJitterOffset: anywhere in the square of that side round it
		Coord3D at = m_target;
		const Real jitter = d->m_ra3JitterOffset;
		if (jitter > 0.0001f)
		{
			at.x += GameLogicRandomValueReal( 0.0f, jitter ) - jitter * 0.5f;
			at.y += GameLogicRandomValueReal( 0.0f, jitter ) - jitter * 0.5f;
		}
		at.z = TheTerrainLogic->getGroundHeight( at.x, at.y );
		for (Int shot = 0; shot < d->m_ra3ShotsPerFrame; ++shot)
			weapon->fireWeapon( obj, &at );
	}
	if (d->m_radius <= away && (away <= distance2D( pos, m_exit ) || isAhead( m_target )))
		return;
	setCondition( obj, "ATTACKING", FALSE );
	obj->clearStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_IS_ATTACKING ) );
	RA3WeaponStatuses::set( obj, "OCLMONITOR_COMPLETED_TASK", TRUE );
	setCondition( obj, "RELOADING_A", TRUE );
	m_climbStart = *obj->getPosition();
	m_stage = PULLING_UP;
	obj->getAI()->aiMoveToPosition( &m_exit, CMD_FROM_AI );
}

//-------------------------------------------------------------------------------------------------
/// (5EB3D5, 5DC151)
void CC3StrafeAreaUpdate::pullingUpFrame()
{
	Object *obj = getObject();
	const RA3StrafeAreaUpdateModuleData *d = data();
	const Coord3D pos = *obj->getPosition();
	if (RA3Locomotor *loco = locomotorOf( obj ))
	{
		loco->restorePreferredHeightFromTemplate();
		const Real full = loco->getPreferredHeight();
		const Real half = (full - d->m_ra3DivingFloor) * 0.5f, over = d->m_radius - d->m_ra3MinRadius;
		const Real gone = distance2D( pos, m_climbStart );
		const Real height = DETMATH_cosf( (gone / over + 1.0f) * PI ) * half + d->m_ra3DivingFloor + half;
		if (fabsf( full - height ) < 1.0f || gone > over)
			m_stage = LEAVING;
		else
			loco->setPreferredHeight( height );
	}
	const Real dx = pos.x - m_target.x, dy = pos.y - m_target.y, dz = pos.z - m_target.z;
	if (dx * dx + dy * dy + dz * dz > d->m_preattackDistance * d->m_preattackDistance || d->m_radius > distance2D( pos, m_exit ))
		m_stage = LEAVING;
}

//-------------------------------------------------------------------------------------------------
/// (5EB45C)
void CC3StrafeAreaUpdate::leave()
{
	Object *obj = getObject();
	if (RA3Locomotor *loco = locomotorOf( obj ))
		loco->restorePreferredHeightFromTemplate();
	if (RA3RunOffMapBehavior *off = RA3RunOffMapBehavior::of( obj ))
		off->runOffMapTo( m_exit );
	setCondition( obj, "RELOADING_A", FALSE );
}

//-------------------------------------------------------------------------------------------------
void CC3StrafeAreaUpdate::crc( Xfer *xfer )
{
	RA3StrafeAreaUpdate::crc( xfer );
	xfer->xferInt( &m_stage );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method: version 1, initial version (5DC23B; and its weapon) */
//-------------------------------------------------------------------------------------------------
void CC3StrafeAreaUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	RA3StrafeAreaUpdate::xfer( xfer );
	xfer->xferInt( &m_stage );
	xfer->xferCoord3D( &m_target );
	xfer->xferCoord3D( &m_exit );
	xfer->xferCoord3D( &m_diveStart );
	xfer->xferCoord3D( &m_climbStart );
	Bool armed = m_weapon != nullptr;
	xfer->xferBool( &armed );
	if (armed && ownWeapon() != nullptr)
		xfer->xferSnapshot( m_weapon );
}
