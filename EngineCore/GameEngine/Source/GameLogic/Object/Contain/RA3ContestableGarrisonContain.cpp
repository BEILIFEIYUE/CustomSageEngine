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
#include "GameLogic/Module/RA3ContestableGarrisonContain.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/Object.h"

//-------------------------------------------------------------------------------------------------
RA3ContestableGarrisonContainModuleData::RA3ContestableGarrisonContainModuleData()
	: m_ejectSpeed( 1.0f )
{
	m_forbiddenContainerStatus.push_back( "UNDER_IRON_CURTAIN" );
}

/** ContestableGarrisonContain.xsd, by the importer's names */
void RA3ContestableGarrisonContainModuleData::buildFieldParse( MultiIniFieldParse &p )
{
	RA3GarrisonContainModuleData::buildFieldParse( p );
	typedef RA3ContestableGarrisonContainModuleData D;
	static const FieldParse fields[] =
	{
		{ "RA3RequiredClearingStatus", INI::parseAsciiStringVector, nullptr, offsetof( D, m_requiredClearingStatus ) },
		{ "RA3ForbiddenContainerStatus", INI::parseAsciiStringVector, nullptr, offsetof( D, m_forbiddenContainerStatus ) },
		{ "RA3EjectSpeed", INI::parseReal, nullptr, offsetof( D, m_ejectSpeed ) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add( fields );
}

namespace
{
Bool ra3ContestGarrisonEnabled()
{
	const char *old = CSE_LOGIC_ENV( "CSE_RA3_CONTEST_GARRISON_OLD" );
	return TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !( old && old[0] == '1' );
}

/// CSE_RA3_CONTEST_FIGHT_OLD=1: who may fight for it, and how they do, as before
Bool fightOn()
{
	return ra3ContestGarrisonEnabled() && RA3ObjectExtension::isNew( CSE_LOGIC_ENV( "CSE_RA3_CONTEST_FIGHT_OLD" ) );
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

//-------------------------------------------------------------------------------------------------
/** (71F240, E1) the building has none of ForbiddenContainerStatus, he has all of RequiredClearingStatus, and those in it are none of his (708530) */
Bool RA3ContestableGarrisonContain::canContest( const Object *obj ) const
{
	if ( !fightOn() )
		return canContestOld( obj );
	const RA3ContestableGarrisonContainModuleData *d = getRA3ContestableGarrisonContainModuleData();
	for ( const AsciiString &status : d->m_forbiddenContainerStatus )
		if ( ra3ContestHasStatusName( getObject(), status ) )
			return FALSE;
	return hasRequired( obj ) && !passengerRelationshipAllowed( obj );
}

Bool RA3ContestableGarrisonContain::hasRequired( const Object *obj ) const
{
	if ( obj == nullptr )
		return FALSE;
	for ( const AsciiString &status : getRA3ContestableGarrisonContainModuleData()->m_requiredClearingStatus )
		if ( !ra3ContestHasStatusName( obj, status ) )
			return FALSE;
	return TRUE;		// (6DEE80)
}

//-------------------------------------------------------------------------------------------------
Bool RA3ContestableGarrisonContain::canAlwaysEnter( const Object *obj ) const
{
	return canContest( obj ) || RA3GarrisonContain::canAlwaysEnter( obj );
}

//-------------------------------------------------------------------------------------------------
/** (71F2A0, 750180, E1) as any garrison, but for one that fights for it neither room nor whose it is counts */
Bool RA3ContestableGarrisonContain::isValidContainerFor( const Object *obj, Bool checkCapacity ) const
{
	if ( !fightOn() || !whoOn() )
		return isValidContainerForOld( obj, checkCapacity );
	return RA3GarrisonContain::isValidContainerFor( obj, checkCapacity && !canContest( obj ) );
}

//-------------------------------------------------------------------------------------------------
/** (7C5850, E1) one with RequiredClearingStatus and the first of those in it who is alive and no ally kill each other, the one inside first, and
	* both are thrown out. CSE_RA3_CONTEST_FIGHT_OLD=1: as before */
void RA3ContestableGarrisonContain::addToContain( Object *rider )
{
	if ( !fightOn() )
	{
		addToContainOld( rider );
		return;
	}
	if ( rider == nullptr )
		return;
	if ( hasRequired( rider ) )
		for ( Object *inside : getContainList() )
		{
			if ( inside->isEffectivelyDead() || inside == rider || rider->getRelationship( inside ) == ALLIES )
				continue;
			killFor( inside, rider );
			killFor( rider, inside );
			if ( inside->getContainedBy() == getObject() )		// (dead he is out already: 79ECB0)
				removeFromContain( inside, FALSE );
			throwOut( inside );
			throwOut( rider );
			return;
		}
	RA3GarrisonContain::addToContain( rider );
}

/// (79EA50, E1) UNRESISTABLE, NORMAL, all its health
void RA3ContestableGarrisonContain::killFor( Object *who, const Object *killer )
{
	DamageInfo kill;
	kill.in.m_damageType = DAMAGE_UNRESISTABLE;
	kill.in.m_deathType = DEATH_NORMAL;
	kill.in.m_sourceID = killer->getID();
	kill.in.m_amount = who->getBodyModule()->getMaxHealth();
	kill.in.m_kill = TRUE;
	who->attemptDamage( &kill );
}

//-------------------------------------------------------------------------------------------------
/** (782700, E1) from a random one of the garrison's points the way it faces; without a point from the middle of the building, any way and up. By
	* EjectSpeed. (The original's own: without a point its height is the middle's over the ground, not added to the ground's.) Random numbers: one
	* with more than one point; without a point two */
void RA3ContestableGarrisonContain::throwOut( Object *who )
{
	RA3PhysicsBehavior *physics = RA3PhysicsBehavior::of( who );
	if ( physics == nullptr )
		return;
	const Object *us = getObject();
	const Coord3D *points = nullptr, *facing = nullptr;
	const Int count = getGarrisonPoints( points, facing );
	Coord3D from = *us->getPosition(), way;
	if ( count > 0 )
	{
		const Int one = count > 1 ? GameLogicRandomValue( 0, count - 1 ) : 0;
		from = points[one];
		way = facing[one];
	}
	else
	{
		from.z = us->getGeometryInfo().getZDeltaToCenterPosition();
		way.x = GameLogicRandomValueReal( -1.0f, 1.0f );
		way.y = GameLogicRandomValueReal( -1.0f, 1.0f );
		way.z = 1.0f;
	}
	const Real square = way.x * way.x + way.y * way.y + way.z * way.z;
	way.scale( ( square == 0.0f ? 0.0f : 1.0f / sqrtf( square ) ) * getRA3ContestableGarrisonContainModuleData()->m_ejectSpeed );
	placeAt( who, from );
	physics->ra3LaunchWithVelocity( way, nullptr, nullptr, FALSE );
}

//-------------------------------------------------------------------------------------------------
// as before CSE_RA3_CONTEST_FIGHT_OLD
//-------------------------------------------------------------------------------------------------
Bool RA3ContestableGarrisonContain::canContestOld( const Object *obj ) const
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

void RA3ContestableGarrisonContain::addToContainOld( Object *rider )
{
	if ( rider && canContestOld( rider ) )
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
				RA3PhysicsBehavior::ra3Throw( u, ejVel );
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

Bool RA3ContestableGarrisonContain::isValidContainerForOld( const Object *obj, Bool checkCapacity ) const
{
	if ( canContestOld( obj ) )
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
