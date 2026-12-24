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

#include "PreRTS.h"

#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "Common/RandomValue.h"
#include "Common/Xfer.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/Damage.h"
#include "GameLogic/Module/RA3PhysicsBehavior.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/RA3ContestableGarrisonContain.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"

//-------------------------------------------------------------------------------------------------
RA3ContestableGarrisonContainModuleData::RA3ContestableGarrisonContainModuleData()
	: m_ejectSpeed( 1.0f )
{
	m_forbiddenContainerStatus.push_back( "UNDER_IRON_CURTAIN" );
}

void RA3ContestableGarrisonContainModuleData::buildFieldParse( MultiIniFieldParse &p )
{
	RA3GarrisonContainModuleData::buildFieldParse( p );

	static const FieldParse dataFieldParse[] =
	{
		{ "RequiredClearingStatus",      INI::parseAsciiStringVector, nullptr, offsetof( RA3ContestableGarrisonContainModuleData, m_requiredClearingStatus ) },
		{ "RA3RequiredClearingStatus",   INI::parseAsciiStringVector, nullptr, offsetof( RA3ContestableGarrisonContainModuleData, m_requiredClearingStatus ) },
		{ "ForbiddenContainerStatus",    INI::parseAsciiStringVector, nullptr, offsetof( RA3ContestableGarrisonContainModuleData, m_forbiddenContainerStatus ) },
		{ "RA3ForbiddenContainerStatus", INI::parseAsciiStringVector, nullptr, offsetof( RA3ContestableGarrisonContainModuleData, m_forbiddenContainerStatus ) },
		{ "EjectSpeed",                  INI::parseReal,              nullptr, offsetof( RA3ContestableGarrisonContainModuleData, m_ejectSpeed ) },
		{ "RA3EjectSpeed",               INI::parseReal,              nullptr, offsetof( RA3ContestableGarrisonContainModuleData, m_ejectSpeed ) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add( dataFieldParse );
}

namespace
{
Bool ra3ContestGarrisonEnabled()
{
	const char *old = GGC_LOGIC_ENV( "GGC_RA3_CONTEST_GARRISON_OLD" );
	return TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !( old && old[0] == '1' );
}

Bool ra3ContestHasStatusName( const Object *obj, const AsciiString &st )
{
	if ( !obj || st.isEmpty() )
		return FALSE;
	return RA3WeaponStatuses::has( obj, st.str() );
}
}

//-------------------------------------------------------------------------------------------------
RA3ContestableGarrisonContain::RA3ContestableGarrisonContain( Thing *thing, const ModuleData *moduleData )
	: RA3GarrisonContain( thing, moduleData )
{
}

RA3ContestableGarrisonContain::~RA3ContestableGarrisonContain()
{
}

Bool RA3ContestableGarrisonContain::canContest( const Object *obj ) const
{
	if ( !obj || !ra3ContestGarrisonEnabled() )
		return FALSE;
	const RA3ContestableGarrisonContainModuleData *modData = getRA3ContestableGarrisonContainModuleData();
	if ( modData->m_requiredClearingStatus.empty() )
		return FALSE;
	const Object *us = getObject();
	if ( !us || us->isEffectivelyDead() )
		return FALSE;
	for ( const AsciiString &fs : modData->m_forbiddenContainerStatus )
		if ( ra3ContestHasStatusName( us, fs ) )
			return FALSE;
	for ( const AsciiString &rs : modData->m_requiredClearingStatus )
		if ( !ra3ContestHasStatusName( obj, rs ) )
			return FALSE;
	if ( getContainCount() <= 0 )
		return FALSE;
	const ContainedItemsList &containList = getContainList();
	for ( ContainedItemsList::const_iterator it = containList.begin(); it != containList.end(); ++it )
	{
		const Object *occ = *it;
		if ( occ && !occ->isEffectivelyDead() && occ->getID() != obj->getID() && obj->getRelationship( occ ) != ALLIES )
			return TRUE;
	}
	return FALSE;
}

Bool RA3ContestableGarrisonContain::canAlwaysEnter( const Object *obj ) const
{
	return canContest( obj ) || RA3GarrisonContain::canAlwaysEnter( obj );
}

void RA3ContestableGarrisonContain::addToContain( Object *rider )
{
	if ( rider && canContest( rider ) )
	{
		const RA3ContestableGarrisonContainModuleData *modData = getRA3ContestableGarrisonContainModuleData();
		Object *us = getObject();
		Object *occ = nullptr;
		const ContainedItemsList &containList = getContainList();
		for ( ContainedItemsList::const_iterator it = containList.begin(); it != containList.end(); ++it )
		{
			Object *cand = *it;
			if ( cand && !cand->isEffectivelyDead() && cand->getID() != rider->getID() && rider->getRelationship( cand ) != ALLIES )
			{
				occ = cand;
				break;
			}
		}
		if ( occ )
		{
			removeFromContain( occ, FALSE );
			auto ejectUnit = [&]( Object *u )
			{
				Coord3D ejPos = *us->getPosition();
				Real vx = GameLogicRandomValueReal( -1.0f, 1.0f );
				Real vy = GameLogicRandomValueReal( -1.0f, 1.0f );
				Real vz = 1.0f;
				const Real len = sqrtf( vx * vx + vy * vy + vz * vz );
				if ( len > 0.0001f )
				{
					vx = vx / len * modData->m_ejectSpeed;
					vy = vy / len * modData->m_ejectSpeed;
					vz = vz / len * modData->m_ejectSpeed;
				}
				ejPos.z += us->getGeometryInfo().getMaxHeightAbovePosition() * 0.5f;
				u->setPosition( &ejPos );
				// (782700 -> 771420) thrown by that velocity
				Coord3D ejVel;
				ejVel.x = vx;
				ejVel.y = vy;
				ejVel.z = vz;
				if ( RA3PhysicsBehavior::ra3ThrowOn() && RA3PhysicsBehavior::ra3Throw( u, ejVel ) )
					return;
				if ( PhysicsBehavior *phys = u->getPhysics() )
				{
					Coord3D force;
					force.x = vx * phys->getMass();
					force.y = vy * phys->getMass();
					force.z = vz * phys->getMass();
					phys->applyMotiveForce( &force );
				}
			};
			const ObjectID occID = occ->getID();
			const ObjectID riderID = rider->getID();
			ejectUnit( occ );
			ejectUnit( rider );
			{
				DamageInfo dmg;
				dmg.in.m_damageType = DAMAGE_UNRESISTABLE;
				dmg.in.m_deathType = DEATH_NORMAL;
				dmg.in.m_sourceID = riderID;
				dmg.in.m_amount = HUGE_DAMAGE_AMOUNT;
				dmg.in.m_kill = TRUE;
				occ->attemptDamage( &dmg );
			}
			{
				DamageInfo dmg;
				dmg.in.m_damageType = DAMAGE_UNRESISTABLE;
				dmg.in.m_deathType = DEATH_NORMAL;
				dmg.in.m_sourceID = occID;
				dmg.in.m_amount = HUGE_DAMAGE_AMOUNT;
				dmg.in.m_kill = TRUE;
				rider->attemptDamage( &dmg );
			}
			recalcApparentControllingPlayer();
			return;
		}
	}
	RA3GarrisonContain::addToContain( rider );
}

Bool RA3ContestableGarrisonContain::isValidContainerFor( const Object *obj, Bool checkCapacity ) const
{
	if ( canContest( obj ) )
	{
		const RA3ContestableGarrisonContainModuleData *modData = getRA3ContestableGarrisonContainModuleData();
		const Object *us = getObject();
		if ( obj->isAnyKindOf( modData->m_allowInsideKindOf ) == FALSE ||
			obj->isAnyKindOf( modData->m_forbidInsideKindOf ) == TRUE )
			return false;
		if ( modData->m_passengerFilter.isSet() && !modData->m_passengerFilter.matches( obj, us ) )
			return false;
		if ( us->getBodyModule()->getHealth() <= 0.0f )
			return false;
		if ( us->getBodyModule()->getDamageState() == BODY_REALLYDAMAGED && !us->isKindOf( KINDOF_GARRISONABLE_UNTIL_DESTROYED ) )
			return false;
		return !obj->isKindOf( KINDOF_NO_GARRISON );
	}
	return RA3GarrisonContain::isValidContainerFor( obj, checkCapacity );
}

void RA3ContestableGarrisonContain::crc( Xfer *xfer ) { RA3GarrisonContain::crc( xfer ); }

void RA3ContestableGarrisonContain::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	RA3GarrisonContain::xfer( xfer );
}

void RA3ContestableGarrisonContain::loadPostProcess() { RA3GarrisonContain::loadPostProcess(); }
