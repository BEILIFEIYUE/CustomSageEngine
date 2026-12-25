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
#include "Common/LogicSwitch.h"
#include "Common/CRCDebug.h"
#include "Common/Xfer.h"
#include "Common/SageAssetManager.h"
#include "Common/ThingTemplate.h"
#include "GameClient/Drawable.h"
#include "GameLogic/AI.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/Module/RA3ParkingPlaceBehavior.h"
#include "GameLogic/Module/ProductionUpdate.h"
#include "GameLogic/Module/RA3JetAIUpdate.h"
#include "GameLogic/SageFsm.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"
#include "Common/Team.h"
#include "Common/Player.h"
#include "Common/RandomValue.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/RA3Weapon/RA3WeaponSlots.h"
#include "GameLogic/RA3Weapon/RA3Weapon.h"
#include "GameLogic/RA3Weapon/RA3WeaponSet.h"
#include "GameLogic/RA3Weapon/RA3WeaponTemplate.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include <algorithm>

//-------------------------------------------------------------------------------------------------
RA3ParkingPlaceBehavior::RA3ParkingPlaceBehavior( Thing *thing, const ModuleData *moduleData )
	: UpdateModule( thing, moduleData )
{
	m_gotInfo = false;
	m_heliRallyPoint.zero();
	m_heliRallyPointExists = FALSE;
	m_nextHealFrame = FOREVER;
	setWakeFrame( getObject(), UPDATE_SLEEP_NONE );
}

//-------------------------------------------------------------------------------------------------
RA3ParkingPlaceBehavior::~RA3ParkingPlaceBehavior()
{
}

//-------------------------------------------------------------------------------------------------
namespace
{
	static const ModelConditionFlagType kRA3ParkingDoorFlags[5][4] =
	{
		{ MODELCONDITION_PARKINGPLACE_1_DOOR_OPENING, MODELCONDITION_PARKINGPLACE_1_DOOR_OPEN, MODELCONDITION_PARKINGPLACE_1_DOOR_CLOSING, MODELCONDITION_PARKINGPLACE_1_DOOR_CLOSED },
		{ MODELCONDITION_PARKINGPLACE_2_DOOR_OPENING, MODELCONDITION_PARKINGPLACE_2_DOOR_OPEN, MODELCONDITION_PARKINGPLACE_2_DOOR_CLOSING, MODELCONDITION_PARKINGPLACE_2_DOOR_CLOSED },
		{ MODELCONDITION_PARKINGPLACE_3_DOOR_OPENING, MODELCONDITION_PARKINGPLACE_3_DOOR_OPEN, MODELCONDITION_PARKINGPLACE_3_DOOR_CLOSING, MODELCONDITION_PARKINGPLACE_3_DOOR_CLOSED },
		{ MODELCONDITION_PARKINGPLACE_4_DOOR_OPENING, MODELCONDITION_PARKINGPLACE_4_DOOR_OPEN, MODELCONDITION_PARKINGPLACE_4_DOOR_CLOSING, MODELCONDITION_PARKINGPLACE_4_DOOR_CLOSED },
		{ MODELCONDITION_PARKINGPLACE_HELIPAD_DOOR_OPENING, MODELCONDITION_PARKINGPLACE_HELIPAD_DOOR_OPEN, MODELCONDITION_PARKINGPLACE_HELIPAD_DOOR_CLOSING, MODELCONDITION_PARKINGPLACE_HELIPAD_DOOR_CLOSED }
	};

	static void ra3ClearDoorFlags( Object *obj, Int doorIndex )
	{
		if ( obj == nullptr || doorIndex < 0 || doorIndex >= 5 )
			return;
		ModelConditionFlags clr;
		for ( Int c = 0; c < 4; ++c )
			clr.set( kRA3ParkingDoorFlags[doorIndex][c] );
		obj->clearModelConditionFlags( clr );
	}

	static RA3JetAIUpdate *jetAIOf( Object *obj )
	{
		if ( obj == nullptr )
			return nullptr;
		if ( RA3JetAIUpdate *ju = RA3JetAIUpdate::of( obj ) )
			return ju;
		static NameKeyType jetKey = TheNameKeyGenerator->nameToKey( "RA3JetAIUpdate" );
		return (RA3JetAIUpdate *)obj->findUpdateModule( jetKey );
	}
}

Bool RA3ParkingPlaceBehavior::parkingDoorsFilterOn()
{
	if ( !TheGlobalData || !TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game() )
		return FALSE;
	const char *v = GGC_LOGIC_ENV( "GGC_RA3_PARKING_DOORS_FILTER_OLD" );
	return !( v != nullptr && v[0] == '1' );
}

void RA3ParkingPlaceBehavior::transitionDoor( Int doorIndex, Bool open )
{
	if ( doorIndex < 0 || doorIndex >= 5 )
		return;
	Object *obj = getObject();
	Drawable *dr = obj ? obj->getDrawable() : nullptr;
	if ( obj == nullptr )
		return;
	const RA3ParkingPlaceBehaviorModuleData *d = getRA3ParkingPlaceBehaviorModuleData();
	const Int transCol = open ? 0 : 2;
	const Int steadyCol = transCol + 1;
	const ModelConditionFlagType transFlag = kRA3ParkingDoorFlags[doorIndex][transCol];
	const ModelConditionFlagType steadyFlag = kRA3ParkingDoorFlags[doorIndex][steadyCol];
	const Bool alreadyTrans = dr != nullptr && dr->getModelConditionFlags().test( transFlag );
	const Bool alreadySteady = dr != nullptr && dr->getModelConditionFlags().test( steadyFlag );
	if ( !alreadyTrans && !alreadySteady )
	{
		ra3ClearDoorFlags( obj, doorIndex );
		const UnsignedInt frames = open ? d->m_doorOpenFrames : d->m_doorCloseFrames;
		if ( frames > 0 )
			RA3WeaponStatuses::setTimedCondition( obj, transFlag, TheGameLogic->getFrame() + frames );
		else
			obj->setModelConditionState( transFlag );
	}
	if ( dr == nullptr || !dr->getModelConditionFlags().test( steadyFlag ) )
		obj->setModelConditionState( steadyFlag );
}

Bool RA3ParkingPlaceBehavior::hasEmptySpace() const
{
	if ( !m_gotInfo )
		return FALSE;
	for ( std::vector<ParkingPlaceInfo>::const_iterator it = m_spaces.begin(); it != m_spaces.end(); ++it )
	{
		ObjectID id = it->m_objectInSpace;
		if ( id != INVALID_ID )
		{
			Object *obj = TheGameLogic->findObjectByID( id );
			if ( obj == nullptr || obj->isEffectivelyDead() )
				id = INVALID_ID;
		}
		if ( id == INVALID_ID && it->m_reservedForExit == false )
			return TRUE;
	}
	return FALSE;
}

Bool RA3ParkingPlaceBehavior::canParkObject( const Object *jet ) const
{
	if ( jet == nullptr || !m_gotInfo )
		return FALSE;
	if ( RA3WeaponStatuses::isOn( jet, "CLONED" ) )
		return FALSE;
	if ( !shouldReserveDoorWhenQueued( jet->getTemplate() ) )
		return FALSE;
	const RA3ParkingPlaceBehaviorModuleData *d = getRA3ParkingPlaceBehaviorModuleData();
	if ( d->m_canParkFilter.isSet() && !d->m_canParkFilter.matches( jet, getObject() ) )
		return FALSE;
	return TRUE;
}

const char *RA3ParkingPlaceBehavior::helipadBone() const
{
	const AsciiString &bone = getRA3ParkingPlaceBehaviorModuleData()->m_helipadBone;
	return bone.isEmpty() ? "HeliPark01" : bone.str();
}

//-------------------------------------------------------------------------------------------------
void RA3ParkingPlaceBehavior::buildInfo()
{
	if ( m_gotInfo )
		return;

	if ( getObject()->testStatus( OBJECT_STATUS_UNDER_CONSTRUCTION ) ||
		getObject()->testStatus( OBJECT_STATUS_SOLD ) )
		return;

	const RA3ParkingPlaceBehaviorModuleData *d = getRA3ParkingPlaceBehaviorModuleData();
	ProductionUpdateInterface *pu = getObject()->getProductionUpdateInterface();

	m_spaces.reserve( d->m_numRows * d->m_numCols );

	Int door = 0;
	{
		ParkingPlaceInfo info;
		for ( Int row = 0; row < d->m_numRows; ++row )
		{
			for ( Int col = 0; col < d->m_numCols; ++col )
			{
				AsciiString tmp;
				Matrix3D mtx;

				if ( d->m_bones )
				{
					tmp.format( "Runway%dPark%dHan", col, row );
					getObject()->getSingleLogicalBonePosition( tmp.str(), &info.m_hangarStart, &mtx );
					info.m_hangarStartOrient = mtx.Get_Z_Rotation();
					info.m_location = info.m_hangarStart;
					info.m_orientation = info.m_hangarStartOrient;
					info.m_prep = info.m_hangarStart;
					info.m_runway = col;
					info.m_door = (ExitDoorType)door++;
					info.m_objectInSpace = INVALID_ID;
					info.m_reservedForExit = false;
					if ( pu )
						pu->setHoldDoorOpen( info.m_door, false );
					m_spaces.push_back( info );
					continue;
				}

				tmp.format( "Runway%dPark%dHan", col + 1, row + 1 );
				getObject()->getSingleLogicalBonePosition( tmp.str(), &info.m_hangarStart, &mtx );
				info.m_hangarStartOrient = mtx.Get_Z_Rotation();

				tmp.format( "Runway%dParking%d", col + 1, row + 1 );
				getObject()->getSingleLogicalBonePosition( tmp.str(), &info.m_location, &mtx );
				info.m_orientation = mtx.Get_Z_Rotation();

				tmp.format( "Runway%dPrep%d", col + 1, row + 1 );
				getObject()->getSingleLogicalBonePosition( tmp.str(), &info.m_prep, nullptr );

				info.m_runway = col;
				info.m_door = (ExitDoorType)door++;
				info.m_objectInSpace = INVALID_ID;
				info.m_reservedForExit = false;
				if ( pu )
					pu->setHoldDoorOpen( info.m_door, false );

				m_spaces.push_back( info );
			}
		}
	}

	if ( d->m_hasRunways )
	{
		RunwayInfo info;
		m_runways.reserve( d->m_numCols );
		for ( Int col = 0; col < d->m_numCols; ++col )
		{
			AsciiString tmp;

			tmp.format( "RunwayStart%d", col + 1 );
			getObject()->getSingleLogicalBonePosition( tmp.str(), &info.m_start, nullptr );

			tmp.format( "RunwayEnd%d", col + 1 );
			getObject()->getSingleLogicalBonePosition( tmp.str(), &info.m_end, nullptr );

			info.m_inUseBy = INVALID_ID;
			info.m_nextInLineForTakeoff = INVALID_ID;
			info.m_wasInLine = false;
			m_runways.push_back( info );
		}
	}

	m_gotInfo = true;
	if ( d->m_bones && parkingDoorsFilterOn() )
	{
		const Int hangarCount = std::min( (Int)m_spaces.size(), 4 );
		for ( Int doorIdx = 0; doorIdx <= hangarCount; ++doorIdx )
		{
			const Int tblDoor = doorIdx < hangarCount ? doorIdx : 4;
			if ( d->m_doorsUnpackOpen )
			{
				transitionDoor( tblDoor, FALSE );
			}
			else
			{
				ra3ClearDoorFlags( getObject(), tblDoor );
				getObject()->setModelConditionState( kRA3ParkingDoorFlags[tblDoor][3] );
			}
		}
	}
}

//-------------------------------------------------------------------------------------------------
void RA3ParkingPlaceBehavior::purgeDead()
{
	buildInfo();

	ProductionUpdateInterface *pu = getObject()->getProductionUpdateInterface();
	{
		for ( std::vector<ParkingPlaceInfo>::iterator it = m_spaces.begin(); it != m_spaces.end(); ++it )
		{
			if ( it->m_objectInSpace != INVALID_ID )
			{
				Object *obj = TheGameLogic->findObjectByID( it->m_objectInSpace );
				if ( obj == nullptr || obj->isEffectivelyDead() )
				{
					it->m_objectInSpace = INVALID_ID;
					it->m_reservedForExit = false;
					it->m_postponedRunwayReservationForTakeoff = false;
					if ( pu )
						pu->setHoldDoorOpen( it->m_door, false );
					if ( getRA3ParkingPlaceBehaviorModuleData()->m_bones && parkingDoorsFilterOn() )
						transitionDoor( (Int)it->m_door, FALSE );
				}
			}
		}
	}

	{
		for ( std::vector<RunwayInfo>::iterator it = m_runways.begin(); it != m_runways.end(); ++it )
		{
			if ( it->m_inUseBy != INVALID_ID )
			{
				Object *obj = TheGameLogic->findObjectByID( it->m_inUseBy );
				if ( obj == nullptr || obj->isEffectivelyDead() )
				{
					it->m_inUseBy = INVALID_ID;
					it->m_wasInLine = false;
				}
			}
			if ( it->m_nextInLineForTakeoff != INVALID_ID )
			{
				Object *obj = TheGameLogic->findObjectByID( it->m_nextInLineForTakeoff );
				if ( obj == nullptr || obj->isEffectivelyDead() )
				{
					it->m_nextInLineForTakeoff = INVALID_ID;
				}
			}
		}
	}

	{
		Bool anythingPurged = false;
		for ( std::list<HealingInfo>::iterator it = m_healing.begin(); it != m_healing.end(); )
		{
			if ( it->m_gettingHealedID != INVALID_ID )
			{
				Object *objToHeal = TheGameLogic->findObjectByID( it->m_gettingHealedID );
				if ( objToHeal == nullptr || objToHeal->isEffectivelyDead() )
				{
					it = m_healing.erase( it );
					anythingPurged = true;
				}
				else
				{
					++it;
				}
			}
		}
		if ( anythingPurged )
			resetWakeFrame();
	}
}

//-------------------------------------------------------------------------------------------------
Bool RA3ParkingPlaceBehavior::hasReservedSpace( ObjectID id ) const
{
	if ( !m_gotInfo )
		return false;

	if ( id == INVALID_ID )
		return false;

	for ( std::vector<ParkingPlaceInfo>::const_iterator it = m_spaces.begin(); it != m_spaces.end(); ++it )
	{
		if ( it->m_objectInSpace == id )
			return true;
	}
	return false;
}

//-------------------------------------------------------------------------------------------------
Int RA3ParkingPlaceBehavior::getSpaceIndex( ObjectID id ) const
{
	if ( id == INVALID_ID )
		return -1;

	Int index = 0;
	for ( std::vector<ParkingPlaceInfo>::const_iterator it = m_spaces.begin(); it != m_spaces.end(); it++, index++ )
	{
		if ( it->m_objectInSpace == id )
			return index;
	}
	return -1;
}

//-------------------------------------------------------------------------------------------------
RA3ParkingPlaceBehavior::ParkingPlaceInfo *RA3ParkingPlaceBehavior::findPPI( ObjectID id )
{
	DEBUG_ASSERTCRASH( id != INVALID_ID, ( "call findEmptyPPI instead" ) );

	if ( !m_gotInfo || id == INVALID_ID )
		return nullptr;

	for ( std::vector<ParkingPlaceInfo>::iterator it = m_spaces.begin(); it != m_spaces.end(); ++it )
	{
		if ( it->m_objectInSpace == id )
			return &( *it );
	}

	return nullptr;
}

//-------------------------------------------------------------------------------------------------
RA3ParkingPlaceBehavior::ParkingPlaceInfo *RA3ParkingPlaceBehavior::findEmptyPPI()
{
	if ( !m_gotInfo )
		return nullptr;

	for ( std::vector<ParkingPlaceInfo>::iterator it = m_spaces.begin(); it != m_spaces.end(); ++it )
	{
		if ( it->m_objectInSpace == INVALID_ID && it->m_reservedForExit == false )
			return &( *it );
	}

	return nullptr;
}

//-------------------------------------------------------------------------------------------------
Bool RA3ParkingPlaceBehavior::shouldReserveDoorWhenQueued( const ThingTemplate *thing ) const
{
	if ( thing->isKindOf( KINDOF_PRODUCED_AT_HELIPAD ) )
		return false;

	return true;
}

//-------------------------------------------------------------------------------------------------
Bool RA3ParkingPlaceBehavior::hasAvailableSpaceFor( const ThingTemplate *thing ) const
{
	if ( !m_gotInfo )
		return false;

	if ( thing->isKindOf( KINDOF_PRODUCED_AT_HELIPAD ) )
		return true;

	if ( parkingDoorsFilterOn() )
	{
		const RA3ParkingPlaceBehaviorModuleData *d = getRA3ParkingPlaceBehaviorModuleData();
		if ( d->m_canParkFilter.isSet() &&
			!d->m_canParkFilter.matchesTemplate( thing, getObject()->getControllingPlayer(), getObject() ) )
			return false;
	}

	return hasEmptySpace();
}

//-------------------------------------------------------------------------------------------------
namespace
{
	struct RA3AircraftSpotsCount
	{
		Int spots;
		Int count;
	};
}

static void ra3CountAircraftSpots( Object *obj, void *userData )
{
	RA3AircraftSpotsCount *n = static_cast<RA3AircraftSpotsCount *>( userData );
	if ( obj == nullptr || obj->isEffectivelyDead() )
		return;
	if ( RA3GameObjectTemplate::of(obj->getTemplate()).hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_LIMITED_PRODUCTION_AIRCRAFT ) )
		++n->count;
	if ( const ProductionUpdateInterface *pu = obj->getProductionUpdateInterface() )
	{
		for ( const ProductionEntry *e = pu->firstProduction(); e != nullptr; e = pu->nextProduction( e ) )
		{
			const ThingTemplate *made = e->getProductionObject();
			if ( e->getProductionType() == PRODUCTION_UNIT && made != nullptr &&
				RA3GameObjectTemplate::of(made).hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_LIMITED_PRODUCTION_AIRCRAFT ) )
				++n->count;
		}
	}
	const Bool ra3SoldCounts = !( GGC_LOGIC_ENV( "GGC_RA3_SOLD_SPOTS_OLD" ) && GGC_LOGIC_ENV( "GGC_RA3_SOLD_SPOTS_OLD" )[0] == '1' );
	if ( obj->testStatus( OBJECT_STATUS_UNDER_CONSTRUCTION ) || ( obj->testStatus( OBJECT_STATUS_SOLD ) && !ra3SoldCounts ) )
		return;
	for ( BehaviorModule **m = obj->getBehaviorModules(); *m; ++m )
	{
		if ( ( *m )->getParkingPlaceBehaviorInterface() == nullptr )
			continue;
		if ( const RA3ParkingPlaceBehavior *pp = dynamic_cast<const RA3ParkingPlaceBehavior *>( *m ) )
			n->spots += pp->limitedSpots();
		break;
	}
}

Bool RA3ParkingPlaceBehavior::aircraftSpotsFull( const Player *player, const ThingTemplate *thing )
{
	if ( player == nullptr || thing == nullptr || !RA3GameObjectTemplate::of(thing).hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_LIMITED_PRODUCTION_AIRCRAFT ) )
		return FALSE;
	if ( !RA3Pathfinder::ra3Rules4Game() ||
		( GGC_LOGIC_ENV( "GGC_RA3_AIRCRAFT_SPOTS_OLD" ) && GGC_LOGIC_ENV( "GGC_RA3_AIRCRAFT_SPOTS_OLD" )[0] == '1' ) )
		return FALSE;
	RA3AircraftSpotsCount n = { 0, 0 };
	player->iterateObjects( ra3CountAircraftSpots, &n );
	return n.count >= n.spots;
}

//-------------------------------------------------------------------------------------------------
static void ra3CollectLimitedAircraft( Object *obj, void *userData )
{
	if ( obj != nullptr && !obj->isEffectivelyDead() &&
		RA3GameObjectTemplate::of(obj->getTemplate()).hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_LIMITED_PRODUCTION_AIRCRAFT ) )
		static_cast<std::vector<Object *> *>( userData )->push_back( obj );
}

/** 845ED0 (each frame of the player, after his red alert), 7A8D20, 7A8DD0, E1: as long as he has more planes (KindOf 266, the ones he makes
	too) than places for them, as many as are too many wear out, the oldest first: one with a JetAIUpdate, not parked (status 173), whose
	weapons that load at the base are all empty (7A8B90). A frame's OutOfAmmoDamagePerSecond of its greatest health, unresistable. The
	first frame of it none (7A8D20: more than OutOfAmmoDamageDelay past; no unit of the data sets that or OutOfAmmoEvaEvent, not read).
	GGC_RA3_AIRCRAFT_WEAR_OLD=1: one waiting in 8 wears out, whatever places there are, as before */
void RA3ParkingPlaceBehavior::wearAircraftWithoutSpots( const Player *player, UnsignedInt &since )
{
	if ( player == nullptr || !RA3JetAIUpdate::ra3Landing112( GGC_LOGIC_ENV("GGC_RA3_AIRCRAFT_WEAR_OLD") ) )
		return;
	std::vector<Object *> planes;
	player->iterateObjects( ra3CollectLimitedAircraft, &planes );
	RA3AircraftSpotsCount n = { 0, 0 };
	if ( !planes.empty() )
		player->iterateObjects( ra3CountAircraftSpots, &n );
	if ( n.spots >= n.count )
	{
		since = 0;
		return;
	}
	const UnsignedInt now = TheGameLogic->getFrame();
	if ( since == 0 )
		since = now;
	if ( now <= since )
		return;
	std::sort( planes.begin(), planes.end(), []( const Object *a, const Object *b ) { return a->getID() < b->getID(); } );
	static const Int parked = RA3WeaponStatuses::statusIndex( "PARKED_AT_AIRFIELD" );
	Int left = n.count - n.spots;
	for ( size_t i = 0; i < planes.size() && left > 0; ++i )
	{
		Object *plane = planes[i];
		const RA3JetAIUpdate *jet = RA3JetAIUpdate::of( plane );
		if ( jet == nullptr || ( parked >= 0 && RA3WeaponStatuses::isOn( plane, parked ) ) || !jet->isOutOfSpecialReloadAmmo() )
			continue;
		--left;
		const Real share = jet->friend_getOutOfAmmoDamagePerSecond();
		if ( share <= 0.0f || plane->getBodyModule() == nullptr )
			continue;
		DamageInfo damageInfo;
		damageInfo.in.m_damageType = DAMAGE_UNRESISTABLE;
		damageInfo.in.m_deathType = DEATH_NORMAL;
		damageInfo.in.m_sourceID = INVALID_ID;
		damageInfo.in.m_amount = share * SECONDS_PER_LOGICFRAME_REAL * plane->getBodyModule()->getMaxHealth();
		plane->attemptDamage( &damageInfo );
	}
}

//-------------------------------------------------------------------------------------------------
Bool RA3ParkingPlaceBehavior::padNow( ObjectID id, Coord3D *pos, Real *orient ) const
{
	const RA3ParkingPlaceBehaviorModuleData *d = getRA3ParkingPlaceBehaviorModuleData();
	const Int index = getSpaceIndex( id );
	if ( !d->m_bones || index < 0 || d->m_numCols <= 0 )
		return FALSE;
	AsciiString bone;
	bone.format( "Runway%dPark%dHan", index % d->m_numCols, index / d->m_numCols );
	Matrix3D mtx;
	getObject()->getSingleLogicalBonePosition( bone.str(), pos, &mtx );
	*orient = mtx.Get_Z_Rotation();
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
static Bool rauGunshipFsmOn()
{
	const char *compatOld = GGC_LOGIC_ENV( "GGC_RAU_COMPAT_OLD" );
	const char *gunshipOld = GGC_LOGIC_ENV( "GGC_RAU_GUNSHIP_FSM_OLD" );
	return !( compatOld && compatOld[0] == '1' ) && !( gunshipOld && gunshipOld[0] == '1' );
}

Bool RA3ParkingPlaceBehavior::reserveSpace( ObjectID id, Real parkingOffset, ParkingPlaceBehaviorInterface::PPInfo *info )
{
	if ( rauGunshipFsmOn() )
	{
		const Object *candidate = TheGameLogic->findObjectByID( id );
		if ( candidate && RA3GameObjectTemplate::of(candidate->getTemplate()).hasKindOfBit( 300 ) )
			return false;
	}
	buildInfo();
	purgeDead();
	if ( parkingDoorsFilterOn() && id != INVALID_ID )
	{
		const Object *candidate = TheGameLogic->findObjectByID( id );
		if ( candidate && !canParkObject( candidate ) )
			return false;
	}

	const RA3ParkingPlaceBehaviorModuleData *d = getRA3ParkingPlaceBehaviorModuleData();

	ParkingPlaceInfo *ppi = findPPI( id );
	if ( ppi == nullptr )
	{
		ppi = findEmptyPPI();
		if ( ppi == nullptr )
		{
			DEBUG_CRASH( ( "No parking places!" ) );
			return false;
		}
	}

	ppi->m_objectInSpace = id;
	ppi->m_reservedForExit = false;

	if ( d->m_landingDeckHeightOffset )
	{
		Object *obj = TheGameLogic->findObjectByID( id );
		if ( obj )
		{
			obj->setStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_DECK_HEIGHT_OFFSET ) );
		}
	}

	if ( info )
	{
		calcPPInfo( id, info );
		if ( parkingOffset != 0.0f )
		{
			info->parkingSpace.x += parkingOffset * Cos( ppi->m_orientation );
			info->parkingSpace.y += parkingOffset * Sin( ppi->m_orientation );
		}
	}

	ProductionUpdateInterface *pu = getObject()->getProductionUpdateInterface();
	if ( pu )
		pu->setHoldDoorOpen( ppi->m_door, true );
	if ( d->m_bones && parkingDoorsFilterOn() )
		transitionDoor( (Int)ppi->m_door, TRUE );

	return true;
}

//-------------------------------------------------------------------------------------------------
void RA3ParkingPlaceBehavior::calcPPInfo( ObjectID id, PPInfo *info )
{
	ParkingPlaceInfo *ppi = findPPI( id );
	if ( !ppi )
		return;

	RunwayInfo padRunway;
	if ( ppi->m_runway < 0 || ppi->m_runway >= (Int)m_runways.size() )
	{
		padRunway.m_start = ppi->m_hangarStart;
		padRunway.m_end = ppi->m_hangarStart;
		padRunway.m_inUseBy = INVALID_ID;
		padRunway.m_nextInLineForTakeoff = INVALID_ID;
		padRunway.m_wasInLine = false;
	}
	const RunwayInfo &rr = ( ppi->m_runway >= 0 && ppi->m_runway < (Int)m_runways.size() ) ? m_runways[ppi->m_runway] : padRunway;

	if ( info )
	{
		const RA3ParkingPlaceBehaviorModuleData *d = getRA3ParkingPlaceBehaviorModuleData();
		info->parkingSpace = d->m_parkInHangars ? ppi->m_hangarStart : ppi->m_location;
		info->runwayPrep = ppi->m_prep;
		info->parkingOrientation = d->m_parkInHangars ? ppi->m_hangarStartOrient : ppi->m_orientation;
		info->runwayStart = rr.m_start;
		info->runwayEnd = rr.m_end;
		info->runwayApproach = rr.m_end;
		const Real APPROACH_DIST = 0.75f;
		info->runwayApproach.x += ( rr.m_end.x - rr.m_start.x ) * APPROACH_DIST;
		info->runwayApproach.y += ( rr.m_end.y - rr.m_start.y ) * APPROACH_DIST;
		info->runwayApproach.z = rr.m_end.z + d->m_approachHeight + d->m_landingDeckHeightOffset;
		info->runwayExit = info->runwayApproach;
		info->hangarInternal = ppi->m_hangarStart;
		info->hangarInternalOrient = ppi->m_hangarStartOrient;

		Coord3D vector = info->runwayStart;
		vector.sub( info->runwayEnd );
		info->runwayTakeoffDist = vector.length();

		for ( std::vector<RunwayInfo>::iterator it = m_runways.begin(); it != m_runways.end(); ++it )
		{
			if ( it->m_inUseBy == id )
			{
				if ( it->m_wasInLine )
				{
					info->runwayStart = info->runwayPrep;
				}
				break;
			}
		}
	}
}

//-------------------------------------------------------------------------------------------------
void RA3ParkingPlaceBehavior::releaseSpace( ObjectID id )
{
	buildInfo();
	purgeDead();

	ProductionUpdateInterface *pu = getObject()->getProductionUpdateInterface();
	for ( std::vector<ParkingPlaceInfo>::iterator it = m_spaces.begin(); it != m_spaces.end(); ++it )
	{
		if ( it->m_objectInSpace == id )
		{
			it->m_objectInSpace = INVALID_ID;
			it->m_reservedForExit = false;
			it->m_postponedRunwayReservationForTakeoff = false;
			if ( pu )
				pu->setHoldDoorOpen( it->m_door, false );
			if ( getRA3ParkingPlaceBehaviorModuleData()->m_bones && parkingDoorsFilterOn() )
				transitionDoor( (Int)it->m_door, FALSE );
			break;
		}
	}

	Object *obj = TheGameLogic->findObjectByID( id );
	if ( obj )
	{
		obj->clearStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_DECK_HEIGHT_OFFSET ) );
	}
}

//-------------------------------------------------------------------------------------------------
Int RA3ParkingPlaceBehavior::getRunwayIndex( ObjectID id )
{
	purgeDead();

	for ( std::vector<ParkingPlaceInfo>::iterator it = m_spaces.begin(); it != m_spaces.end(); ++it )
	{
		if ( it->m_objectInSpace == id )
			return it->m_runway;
	}
	return InvalidRunway;
}

//-------------------------------------------------------------------------------------------------
ObjectID RA3ParkingPlaceBehavior::getRunwayReservation( Int runway, RunwayReservationType type )
{
	buildInfo();
	purgeDead();
	if ( runway < 0 || runway >= (Int)m_runways.size() )
		return INVALID_ID;
	return m_runways[runway].m_inUseBy;
}

//-------------------------------------------------------------------------------------------------
void RA3ParkingPlaceBehavior::transferRunwayReservationToNextInLineForTakeoff( ObjectID id )
{
	buildInfo();
	purgeDead();
	for ( std::vector<RunwayInfo>::iterator it = m_runways.begin(); it != m_runways.end(); ++it )
	{
		if ( it->m_inUseBy == id )
		{
			if ( it->m_nextInLineForTakeoff != INVALID_ID )
			{
				it->m_inUseBy = it->m_nextInLineForTakeoff;
				it->m_wasInLine = true;
				it->m_nextInLineForTakeoff = INVALID_ID;
			}
			break;
		}
	}
}

//-------------------------------------------------------------------------------------------------
Bool RA3ParkingPlaceBehavior::postponeRunwayReservation( UnsignedInt spaceIndex, Bool forLanding )
{
	if ( m_spaces.size() > m_runways.size() && spaceIndex >= m_runways.size() )
	{
		Bool &postponed = m_spaces[spaceIndex].m_postponedRunwayReservationForTakeoff;
		if ( forLanding )
		{
			postponed = false;
		}
		else if ( !postponed )
		{
			postponed = true;
			return true;
		}
	}

	return false;
}

//-------------------------------------------------------------------------------------------------
Bool RA3ParkingPlaceBehavior::reserveRunway( ObjectID id, Bool forLanding )
{
	buildInfo();
	purgeDead();

	Int runway = -1;
	for ( UnsignedInt i = 0; i < m_spaces.size(); ++i )
	{
		if ( m_spaces[i].m_objectInSpace == id )
		{
#if !RETAIL_COMPATIBLE_CRC
			if ( postponeRunwayReservation( i, forLanding ) )
				return false;
#endif
			runway = m_spaces[i].m_runway;
			break;
		}
	}

	if ( runway == -1 )
	{
		DEBUG_CRASH( ( "only planes with reserved spaces can reserve runways" ) );
		return false;
	}

	if ( runway >= (Int)m_runways.size() )
		return true;

	RunwayInfo &info = m_runways[runway];
	if ( info.m_inUseBy == id )
	{
		return true;
	}
	else if ( info.m_inUseBy == INVALID_ID )
	{
		info.m_inUseBy = id;

		if ( info.m_nextInLineForTakeoff == id )
		{
			info.m_nextInLineForTakeoff = INVALID_ID;
			info.m_wasInLine = true;
		}
		else
		{
			info.m_wasInLine = false;
		}

		return true;
	}
	else if ( !forLanding && info.m_nextInLineForTakeoff == INVALID_ID )
	{
		info.m_nextInLineForTakeoff = id;
		return false;
	}

	return false;
}

//-------------------------------------------------------------------------------------------------
void RA3ParkingPlaceBehavior::releaseRunway( ObjectID id )
{
	buildInfo();
	purgeDead();

	for ( std::vector<RunwayInfo>::iterator it = m_runways.begin(); it != m_runways.end(); ++it )
	{
		if ( it->m_inUseBy == id )
		{
			it->m_inUseBy = INVALID_ID;
			it->m_wasInLine = false;
		}
		if ( it->m_nextInLineForTakeoff == id )
		{
			it->m_nextInLineForTakeoff = INVALID_ID;
		}
	}
}

//-------------------------------------------------------------------------------------------------
#define RA3_HEAL_RATE_FRAMES ((Int)(LOGICFRAMES_PER_SECOND / 5))

//-------------------------------------------------------------------------------------------------
void RA3ParkingPlaceBehavior::resetWakeFrame()
{
	if ( m_healing.empty() )
	{
		m_nextHealFrame = FOREVER;
	}
	else
	{
		m_nextHealFrame = TheGameLogic->getFrame() + RA3_HEAL_RATE_FRAMES;
	}
}

//-------------------------------------------------------------------------------------------------
void RA3ParkingPlaceBehavior::setHealee( Object *healee, Bool add )
{
	if ( add )
	{
		for ( std::list<HealingInfo>::const_iterator it = m_healing.begin(); it != m_healing.end(); ++it )
		{
			if ( it->m_gettingHealedID == healee->getID() )
				return;
		}
		HealingInfo info;
		info.m_gettingHealedID = healee->getID();
		info.m_healStartFrame = TheGameLogic->getFrame();
		m_healing.push_back( info );
		resetWakeFrame();
	}
	else
	{
		for ( std::list<HealingInfo>::iterator it = m_healing.begin(); it != m_healing.end(); )
		{
			if ( it->m_gettingHealedID == healee->getID() )
			{
				it = m_healing.erase( it );
				resetWakeFrame();
			}
			else
			{
				++it;
			}
		}
	}
}

//-------------------------------------------------------------------------------------------------
void RA3ParkingPlaceBehavior::defectAllParkedUnits( Team *newTeam, UnsignedInt detectionTime )
{
	buildInfo();
	purgeDead();

	for ( std::vector<ParkingPlaceInfo>::iterator it = m_spaces.begin(); it != m_spaces.end(); ++it )
	{
		if ( it->m_objectInSpace != INVALID_ID )
		{
			Object *obj = TheGameLogic->findObjectByID( it->m_objectInSpace );
			if ( obj == nullptr || obj->isEffectivelyDead() )
				continue;

			RA3JetAIUpdate *ju = jetAIOf( obj );
			Bool takeoffOrLanding = ju ? ju->friend_isTakeoffOrLandingInProgress() : false;

			if ( obj->isAboveTerrain() && !takeoffOrLanding )
			{
				if ( newTeam->getControllingPlayer() != obj->getControllingPlayer() )
				{
					releaseSpace( obj->getID() );
					if ( obj->getProducerID() == getObject()->getID() )
						obj->setProducer( nullptr );
				}
			}
			else
			{
				obj->defect( newTeam, detectionTime );
			}
		}
	}

	purgeDead();
}

//-------------------------------------------------------------------------------------------------
void RA3ParkingPlaceBehavior::killAllParkedUnits()
{
	buildInfo();
	purgeDead();

	for ( std::vector<ParkingPlaceInfo>::iterator it = m_spaces.begin(); it != m_spaces.end(); ++it )
	{
		if ( it->m_objectInSpace != INVALID_ID )
		{
			Object *obj = TheGameLogic->findObjectByID( it->m_objectInSpace );
			if ( obj == nullptr || obj->isEffectivelyDead() )
				continue;

			RA3JetAIUpdate *ju = jetAIOf( obj );
			Bool takeoffOrLanding = ju ? ju->friend_isTakeoffOrLandingInProgress() : false;

			if ( obj->isAboveTerrain() && !takeoffOrLanding )
				continue;

			obj->kill();
		}
	}

	purgeDead();
}

//-------------------------------------------------------------------------------------------------
void RA3ParkingPlaceBehavior::onDie( const DamageInfo *damageInfo )
{
	killAllParkedUnits();
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3ParkingPlaceBehavior::update()
{
	buildInfo();
	purgeDead();
	if ( !m_landingQueue.empty() && RA3JetAIUpdate::ra3LandingQueueOn() )
		serveLandingQueue();

	UnsignedInt now = TheGameLogic->getFrame();
	if ( now >= m_nextHealFrame )
	{
		m_nextHealFrame = now + RA3_HEAL_RATE_FRAMES;
		const RA3ParkingPlaceBehaviorModuleData *d = getRA3ParkingPlaceBehaviorModuleData();
		for ( std::list<HealingInfo>::iterator it = m_healing.begin(); it != m_healing.end(); )
		{
			if ( it->m_gettingHealedID != INVALID_ID )
			{
				Object *objToHeal = TheGameLogic->findObjectByID( it->m_gettingHealedID );
				if ( objToHeal == nullptr || objToHeal->isEffectivelyDead() )
				{
					it = m_healing.erase( it );
				}
				else
				{
					DamageInfo healInfo;
					healInfo.in.m_damageType = DAMAGE_HEALING;
					healInfo.in.m_deathType = DEATH_NONE;
					healInfo.in.m_sourceID = getObject()->getID();
					healInfo.in.m_amount = RA3_HEAL_RATE_FRAMES * d->m_healAmount * SECONDS_PER_LOGICFRAME_REAL;

					BodyModuleInterface *body = objToHeal->getBodyModule();
					body->attemptHealing( &healInfo );
					++it;
				}
			}
		}
	}

	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
static Bool ra3AmmoShort( const Object *obj )
{
	for ( Int i = 0; i < RA3_WEAPONSLOT_COUNT; ++i )
	{
		const Weapon *w = obj->getWeaponInWeaponSlot( (WeaponSlotType)i );
		if ( w == nullptr || w->getClipSize() <= 0 )
			continue;
		if ( RA3Weapon::ra3ReadsClipRounds( obj ) ? (Int)RA3Weapon::orNone(w).ra3ClipRounds() < w->getClipSize()
			: ( (Int)w->getRemainingAmmo() < w->getClipSize() || w->getStatus() == RELOADING_CLIP ) )
			return TRUE;
	}
	return FALSE;
}

static Int ra3QueueKey( const Object *obj, const Player *owner )
{
	if ( obj == nullptr )
		return 0;
	Int key = 0;
	const BodyModuleInterface *body = obj->getBodyModule();
	if ( body != nullptr && body->getHealth() < body->getMaxHealth() )
		++key;
	if ( ra3AmmoShort( obj ) )
		++key;
	if ( obj->getControllingPlayer() == owner )
		++key;
	return key;
}

//-------------------------------------------------------------------------------------------------
Coord3D RA3ParkingPlaceBehavior::queuePoint() const
{
	Coord3D at = *getObject()->getPosition();
	const Int q = (Int)getRA3ParkingPlaceBehaviorModuleData()->m_queueDistance;
	at.x += (Real)GameLogicRandomValue( -q, q );
	at.y += (Real)GameLogicRandomValue( -q, q );
	return at;
}

//-------------------------------------------------------------------------------------------------
Bool RA3ParkingPlaceBehavior::requestLanding( Object *jet, Real parkingOffset, Coord3D *point )
{
	if ( parkingDoorsFilterOn() )
	{
		buildInfo();
		if ( !canParkObject( jet ) )
			return FALSE;
	}
	const ObjectID id = jet->getID();
	if ( ( m_landingQueue.empty() && ( parkingDoorsFilterOn() ? hasEmptySpace() : hasAvailableSpaceFor( jet->getTemplate() ) ) ) || hasReservedSpace( id ) )
	{
		PPInfo info;
		*point = *getObject()->getPosition();
		if ( reserveSpace( id, parkingOffset, &info ) )
			*point = info.parkingSpace;
		RA3WeaponStatuses::set( jet, "CLEARED_FOR_LANDING", TRUE );
		return TRUE;
	}
	if ( std::find( m_landingQueue.begin(), m_landingQueue.end(), id ) == m_landingQueue.end() )
		m_landingQueue.push_back( id );
	*point = queuePoint();
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
void RA3ParkingPlaceBehavior::leaveLandingQueue( ObjectID id )
{
	m_landingQueue.erase( std::remove( m_landingQueue.begin(), m_landingQueue.end(), id ), m_landingQueue.end() );
}

//-------------------------------------------------------------------------------------------------
void RA3ParkingPlaceBehavior::serveLandingQueue()
{
	const Player *owner = getObject()->getControllingPlayer();
	std::vector<std::pair<Int, ObjectID> > keyed;
	keyed.reserve( m_landingQueue.size() );
	for ( std::vector<ObjectID>::const_iterator it = m_landingQueue.begin(); it != m_landingQueue.end(); ++it )
		keyed.push_back( std::make_pair( ra3QueueKey( TheGameLogic->findObjectByID( *it ), owner ), *it ) );
	std::stable_sort( keyed.begin(), keyed.end(),
		[]( const std::pair<Int, ObjectID> &a, const std::pair<Int, ObjectID> &b ) { return a.first > b.first; } );
	for ( size_t n = 0; n < keyed.size(); ++n )
		m_landingQueue[n] = keyed[n].second;
	if ( findEmptyPPI() == nullptr )
	{
		makeRoom();
		return;
	}
	const ObjectID id = m_landingQueue.front();
	m_landingQueue.erase( m_landingQueue.begin() );
	Object *obj = TheGameLogic->findObjectByID( id );
	if ( obj != nullptr && !obj->isEffectivelyDead() && reserveSpace( id, 0.0f, nullptr ) )
		RA3WeaponStatuses::set( obj, "CLEARED_FOR_LANDING", TRUE );
}

//-------------------------------------------------------------------------------------------------
void RA3ParkingPlaceBehavior::makeRoom()
{
	static const Int parked = RA3WeaponStatuses::statusIndex( "PARKED_AT_AIRFIELD" );
	for ( std::vector<ParkingPlaceInfo>::const_iterator it = m_spaces.begin(); it != m_spaces.end(); ++it )
	{
		Object *obj = it->m_objectInSpace != INVALID_ID ? TheGameLogic->findObjectByID( it->m_objectInSpace ) : nullptr;
		if ( obj == nullptr || obj->isEffectivelyDead() || parked < 0 || !RA3WeaponStatuses::isOn( obj, parked ) )
			continue;
		const BodyModuleInterface *body = obj->getBodyModule();
		if ( body == nullptr || body->getHealth() < body->getMaxHealth() || ra3AmmoShort( obj ) )
			continue;
		AIUpdateInterface *ai = obj->getAI();
		if ( ai == nullptr )
			continue;
		const Coord3D at = queuePoint();
		ai->aiMoveToPosition( &at, CMD_FROM_AI );
		return;
	}
}

//-------------------------------------------------------------------------------------------------
ExitDoorType RA3ParkingPlaceBehavior::reserveDoorForExit( const ThingTemplate *objType, Object *specificObject )
{
	buildInfo();
	purgeDead();

	if ( objType == nullptr || objType->isKindOf( KINDOF_PRODUCED_AT_HELIPAD ) )
	{
		return DOOR_NONE_NEEDED;
	}

	if ( parkingDoorsFilterOn() )
	{
		const RA3ParkingPlaceBehaviorModuleData *d = getRA3ParkingPlaceBehaviorModuleData();
		if ( d->m_canParkFilter.isSet() &&
			!d->m_canParkFilter.matchesTemplate( objType, getObject()->getControllingPlayer(), getObject() ) )
		{
			return DOOR_NONE_AVAILABLE;
		}
	}

	ParkingPlaceInfo *ppi = findEmptyPPI();
	if ( ppi )
	{
		ppi->m_objectInSpace = INVALID_ID;
		ppi->m_reservedForExit = true;
		return ppi->m_door;
	}

	return DOOR_NONE_AVAILABLE;
}

//-------------------------------------------------------------------------------------------------
void RA3ParkingPlaceBehavior::exitObjectViaDoor( Object *newObj, ExitDoorType exitDoor )
{
	if ( exitDoor != DOOR_NONE_NEEDED )
	{
		ParkingPlaceInfo *ppi = nullptr;
		for ( std::vector<ParkingPlaceInfo>::iterator it = m_spaces.begin(); it != m_spaces.end(); ++it )
		{
			if ( it->m_objectInSpace == INVALID_ID && it->m_reservedForExit == TRUE && it->m_door == exitDoor )
			{
				ppi = &( *it );
				break;
			}
		}

		if ( !ppi )
		{
			DEBUG_CRASH( ( "could not find the space. what?" ) );
			return;
		}

		ppi->m_objectInSpace = newObj->getID();
		ppi->m_reservedForExit = false;
	}

	RA3JetAIUpdate *ju = jetAIOf( newObj );
	Real parkingOffset = ju ? ju->friend_getParkingOffset() : 0.0f;
	Bool producedAtHelipad = newObj->isKindOf( KINDOF_PRODUCED_AT_HELIPAD );
	const Bool ra3Slave = !producedAtHelipad && exitDoor == DOOR_NONE_NEEDED && ju == nullptr;
	if ( ra3Slave )
		producedAtHelipad = TRUE;

	PPInfo ppinfo;
	DUMPMATRIX3D( getObject()->getTransformMatrix() );
	DUMPCOORD3D( getObject()->getPosition() );
	if ( producedAtHelipad )
	{
		CRCDEBUG_LOG( ( "Produced at helipad (door = %d)", exitDoor ) );
		DEBUG_ASSERTCRASH( exitDoor == DOOR_NONE_NEEDED, ( "Hmm, unlikely" ) );
		const Bool ra3HelipadExitExact = TheGlobalData != nullptr && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
			!( GGC_LOGIC_ENV( "GGC_RA3_PARKING_HELIPAD_EXIT_OLD" ) && GGC_LOGIC_ENV( "GGC_RA3_PARKING_HELIPAD_EXIT_OLD" )[0] == '1' );
		const Bool producedFromAbove = rauGunshipFsmOn() && RA3GameObjectTemplate::of(newObj->getTemplate()).hasKindOfBit( 300 );
		Matrix3D mtx( 1 );
		Bool boneOk = !producedFromAbove && getObject()->getSingleLogicalBonePosition( helipadBone(), &ppinfo.hangarInternal, &mtx );
		if ( boneOk || ( !producedFromAbove && !ra3HelipadExitExact &&
			SageAssetManager::gameForEngineName( newObj->getTemplate()->getName().str() ) != Sage::Game::Uprising ) )
		{
			ppinfo.hangarInternalOrient = mtx.Get_Z_Rotation();
		}
		else
		{
			ppinfo.hangarInternal = *getObject()->getPosition();
			ppinfo.hangarInternalOrient = getObject()->getOrientation();
			if ( producedFromAbove )
			{
				if ( AIUpdateInterface *newAi = newObj->getAIUpdateInterface() )
					newAi->chooseLocomotorSet( LOCOMOTORSET_NORMAL );
				const Real aboveH = getRA3ParkingPlaceBehaviorModuleData()->m_producedAboveHeight > 0.0f
					? getRA3ParkingPlaceBehaviorModuleData()->m_producedAboveHeight : 300.0f;
				ppinfo.hangarInternal.z = getObject()->getPosition()->z + aboveH;
				newObj->setStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_AIRBORNE_TARGET ) );
			}
			else if ( !ra3HelipadExitExact )
			{
				DEBUG_ASSERTCRASH( boneOk, ( "Could not get bone!" ) );
			}
		}
		ppinfo.parkingSpace = ppinfo.hangarInternal;
		ppinfo.parkingOrientation = ppinfo.hangarInternalOrient;
		if ( !producedFromAbove && getRA3ParkingPlaceBehaviorModuleData()->m_bones && parkingDoorsFilterOn() )
		{
			const RA3ParkingPlaceBehaviorModuleData *d = getRA3ParkingPlaceBehaviorModuleData();
			Object *host = getObject();
			Drawable *dr = host ? host->getDrawable() : nullptr;
			if ( host != nullptr )
			{
				const ModelConditionFlagType openTrans = kRA3ParkingDoorFlags[4][0];
				const ModelConditionFlagType openSteady = kRA3ParkingDoorFlags[4][1];
				const ModelConditionFlagType closeTrans = kRA3ParkingDoorFlags[4][2];
				const ModelConditionFlagType closeSteady = kRA3ParkingDoorFlags[4][3];
				if ( dr == nullptr || ( !dr->getModelConditionFlags().test( openTrans ) && !dr->getModelConditionFlags().test( openSteady ) ) )
				{
					ra3ClearDoorFlags( host, 4 );
					if ( d->m_doorOpenFrames > 0 )
						RA3WeaponStatuses::setTimedCondition( host, openTrans, TheGameLogic->getFrame() + d->m_doorOpenFrames );
					else
						host->setModelConditionState( openTrans );
				}
				const UnsignedInt totalClose = d->m_doorOpenFrames + d->m_doorCloseFrames;
				if ( dr == nullptr || ( !dr->getModelConditionFlags().test( closeTrans ) && !dr->getModelConditionFlags().test( closeSteady ) ) )
				{
					if ( totalClose > 0 )
						RA3WeaponStatuses::setTimedCondition( host, closeTrans, TheGameLogic->getFrame() + totalClose );
					else
						host->setModelConditionState( closeTrans );
				}
				if ( dr == nullptr || !dr->getModelConditionFlags().test( closeSteady ) )
					host->setModelConditionState( closeSteady );
			}
		}
	}
	else
	{
		CRCDEBUG_LOG( ( "Produced at hangar (door = %d)", exitDoor ) );
		DEBUG_ASSERTCRASH( exitDoor != DOOR_NONE_NEEDED, ( "Hmm, unlikely" ) );
		if ( !reserveSpace( newObj->getID(), parkingOffset, &ppinfo ) )
		{
			DEBUG_CRASH( ( "no spaces available, how did we get here?" ) );
			ppinfo.parkingSpace = *getObject()->getPosition();
			ppinfo.parkingOrientation = getObject()->getOrientation();
		}
	}
	DUMPCOORD3D( &ppinfo.hangarInternal );
	DUMPREAL( ppinfo.hangarInternalOrient );
	DUMPCOORD3D( &ppinfo.parkingSpace );
	DUMPREAL( ppinfo.parkingOrientation );

	newObj->setPosition( &ppinfo.hangarInternal );
	newObj->setOrientation( ppinfo.hangarInternalOrient );
	TheAI->pathfinder()->addObjectToPathfindMap( newObj );

	AIUpdateInterface *ai = newObj->getAIUpdateInterface();
	if ( ai && !ra3Slave )
	{
		Bool movedToRallyPoint = FALSE;
		if ( producedAtHelipad )
		{
			const Coord3D *rallyPoint = getRallyPoint();
			if ( rallyPoint )
			{
				ai->aiMoveToPosition( rallyPoint, CMD_FROM_AI );
				movedToRallyPoint = TRUE;
			}
		}
		if ( !movedToRallyPoint && ju != nullptr && getRA3ParkingPlaceBehaviorModuleData()->m_bones && RA3Pathfinder::ra3Rules4Game() &&
			!( GGC_LOGIC_ENV( "GGC_RA3_AIRFIELD_RALLY_OLD" ) && GGC_LOGIC_ENV( "GGC_RA3_AIRFIELD_RALLY_OLD" )[0] == '1' ) )
		{
			const Coord3D *rallyPoint = getRallyPoint();
			if ( rallyPoint )
			{
				SageMachine *sage = dynamic_cast<SageMachine *>( ai->getRootStateMachine() );
				if ( sage != nullptr && sage->isNative( 1007 ) && !( GGC_LOGIC_ENV( "GGC_RA3_RALLY1007_OLD" ) && GGC_LOGIC_ENV( "GGC_RA3_RALLY1007_OLD" )[0] == '1' ) )
				{
					ju->ra3TakeProducerLocation();
					sage->setGoalObject( nullptr );
					sage->setGoalPosition( rallyPoint );
					sage->enterGameState( 1007 );
				}
				else
					ai->aiMoveToPosition( rallyPoint, CMD_FROM_AI );
				movedToRallyPoint = TRUE;
			}
		}
		Bool enteredAirfield = FALSE;
		if ( !movedToRallyPoint && ju != nullptr && !newObj->isKindOf( KINDOF_PRODUCED_AT_HELIPAD ) &&
			getRA3ParkingPlaceBehaviorModuleData()->m_bones && getObject()->isKindOf( KINDOF_FS_AIRFIELD ) &&
			RA3Pathfinder::ra3Rules4Game() &&
			!( GGC_LOGIC_ENV( "GGC_RA3_EXIT_CMD61_OLD" ) && GGC_LOGIC_ENV( "GGC_RA3_EXIT_CMD61_OLD" )[0] == '1' ) )
		{
			ju->ra3TakeProducerLocation();
			enteredAirfield = ju->ra3EnterAtExit( getObject() );
		}
		if ( !movedToRallyPoint && !enteredAirfield )
		{
			if ( !newObj->isKindOf( KINDOF_PRODUCED_AT_HELIPAD ) && ju != nullptr && SageFsm::nativeRow( newObj, 54 ) &&
				RA3JetAIUpdate::ra3Landing112( GGC_LOGIC_ENV("GGC_RA3_EXIT_TAXI_OLD") ) )
			{
				// (796E70, E1: command 61 at a field that does not take it is command 0 to where the field is; nothing of 1.12's
				// enters 1001 UnitAITaxiFromHangerState). GGC_RA3_EXIT_TAXI_OLD=1: Zero Hour's way out of the hangar, as before
				ai->aiMoveToPosition( getObject()->getPosition(), CMD_FROM_AI );
			}
			else if ( !newObj->isKindOf( KINDOF_PRODUCED_AT_HELIPAD ) )
			{
				std::vector<Coord3D> exitPath;
				exitPath.push_back( ppinfo.parkingSpace );
				ai->aiFollowExitProductionPath( &exitPath, getObject(), CMD_FROM_AI );
			}
			else
			{
				const Bool heliExitOld = GGC_LOGIC_ENV( "GGC_RA3_HELI_EXIT_OLD" ) && GGC_LOGIC_ENV( "GGC_RA3_HELI_EXIT_OLD" )[0] == '1';
				const Bool ra3HelipadExitExact = TheGlobalData != nullptr && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
					!( GGC_LOGIC_ENV( "GGC_RA3_PARKING_HELIPAD_EXIT_OLD" ) && GGC_LOGIC_ENV( "GGC_RA3_PARKING_HELIPAD_EXIT_OLD" )[0] == '1' );
				const Bool leaveOnComplete = !ra3HelipadExitExact ||
					( rauGunshipFsmOn() && RA3GameObjectTemplate::of(newObj->getTemplate()).hasKindOfBit( 300 ) ) ||
					!RA3GameObjectTemplate::of(newObj->getTemplate()).hasKindOf() ||
					RA3GameObjectTemplate::of(newObj->getTemplate()).hasKindOfBit( 267 );
				if ( TheGlobalData->m_ra3Only && !heliExitOld && leaveOnComplete )
				{
					const Real queueDist = ra3HelipadExitExact
						? getRA3ParkingPlaceBehaviorModuleData()->m_queueDistance : 100.0f;
					Vector3 ahead( queueDist, 0.0f, 0.0f ), world;
					getObject()->getTransformMatrix()->Transform_Vector( *getObject()->getTransformMatrix(), ahead, &world );
					Coord3D dest;
					dest.set( world.X, world.Y, ra3HelipadExitExact ? world.Z : TheTerrainLogic->getGroundHeight( world.X, world.Y ) );
					ai->aiMoveToPosition( &dest, CMD_FROM_AI );
				}
				else
				{
					ai->aiMoveToPosition( &ppinfo.parkingSpace, CMD_FROM_AI );
				}
			}
		}
	}
}

//-------------------------------------------------------------------------------------------------
void RA3ParkingPlaceBehavior::unreserveDoorForExit( ExitDoorType exitDoor )
{
	if ( exitDoor != DOOR_NONE_NEEDED )
	{
		for ( std::vector<ParkingPlaceInfo>::iterator it = m_spaces.begin(); it != m_spaces.end(); ++it )
		{
			if ( it->m_door == exitDoor )
			{
				it->m_objectInSpace = INVALID_ID;
				it->m_reservedForExit = false;
				return;
			}
		}

		DEBUG_CRASH( ( "RA3ParkingPlaceBehavior::unreserveDoorForExit: door %d was not found", exitDoor ) );
	}
}

//-------------------------------------------------------------------------------------------------
void RA3ParkingPlaceBehavior::setRallyPoint( const Coord3D *pos )
{
	m_heliRallyPointExists = TRUE;
	m_heliRallyPoint.set( *pos );
}

//-------------------------------------------------------------------------------------------------
const Coord3D *RA3ParkingPlaceBehavior::getRallyPoint() const
{
	if ( m_heliRallyPointExists )
		return &m_heliRallyPoint;
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
Bool RA3ParkingPlaceBehavior::getExitPosition( Coord3D &exitPosition ) const
{
	Matrix3D mtx;
	return getObject()->getSingleLogicalBonePosition( helipadBone(), &exitPosition, &mtx );
}

//-------------------------------------------------------------------------------------------------
Bool RA3ParkingPlaceBehavior::getNaturalRallyPoint( Coord3D &rallyPoint, Bool offset ) const
{
	Matrix3D mtx;
	return getObject()->getSingleLogicalBonePosition( helipadBone(), &rallyPoint, &mtx );
}

//-------------------------------------------------------------------------------------------------
void RA3ParkingPlaceBehavior::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3ParkingPlaceBehavior::xfer( Xfer *xfer )
{
	Int i;

	const XferVersion currentVersion = 4;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	UpdateModule::xfer( xfer );

	if ( xfer->getXferMode() == XFER_LOAD )
	{
		buildInfo();
	}

	UnsignedByte spacesCount = m_spaces.size();
	xfer->xferUnsignedByte( &spacesCount );
	if ( xfer->getXferMode() == XFER_SAVE )
	{
		std::vector<ParkingPlaceInfo>::iterator it;
		for ( it = m_spaces.begin(); it != m_spaces.end(); ++it )
		{
			xfer->xferObjectID( &( ( *it ).m_objectInSpace ) );
			xfer->xferBool( &( ( *it ).m_reservedForExit ) );
		}
	}
	else if ( xfer->getXferMode() == XFER_LOAD )
	{
		ObjectID objectID;
		Bool reservedForExit;

		std::vector<ParkingPlaceInfo>::iterator it = m_spaces.begin();
		for ( i = 0; i < spacesCount; ++i )
		{
			xfer->xferObjectID( &objectID );
			xfer->xferBool( &reservedForExit );

			if ( it != m_spaces.end() )
			{
				( *it ).m_objectInSpace = objectID;
				( *it ).m_reservedForExit = reservedForExit;
				++it;
			}
		}
	}

	UnsignedByte runwaysCount = m_runways.size();
	xfer->xferUnsignedByte( &runwaysCount );
	if ( xfer->getXferMode() == XFER_SAVE )
	{
		std::vector<RunwayInfo>::iterator it;
		for ( it = m_runways.begin(); it != m_runways.end(); ++it )
		{
			xfer->xferObjectID( &( ( *it ).m_inUseBy ) );
			xfer->xferObjectID( &( ( *it ).m_nextInLineForTakeoff ) );
			xfer->xferBool( &( ( *it ).m_wasInLine ) );
		}
	}
	else if ( xfer->getXferMode() == XFER_LOAD )
	{
		std::vector<RunwayInfo>::iterator it = m_runways.begin();
		for ( i = 0; i < runwaysCount; ++i )
		{
			ObjectID inUseBy;
			ObjectID nextInLineForTakeoff;
			Bool wasInLine;

			xfer->xferObjectID( &inUseBy );
			xfer->xferObjectID( &nextInLineForTakeoff );
			xfer->xferBool( &wasInLine );

			if ( it != m_runways.end() )
			{
				( *it ).m_inUseBy = inUseBy;
				( *it ).m_nextInLineForTakeoff = nextInLineForTakeoff;
				( *it ).m_wasInLine = wasInLine;
				++it;
			}
		}
	}

	UnsignedByte healCount = m_healing.size();
	xfer->xferUnsignedByte( &healCount );
	if ( xfer->getXferMode() == XFER_SAVE )
	{
		std::list<HealingInfo>::iterator it;
		for ( it = m_healing.begin(); it != m_healing.end(); ++it )
		{
			xfer->xferObjectID( &( ( *it ).m_gettingHealedID ) );
			xfer->xferUnsignedInt( &( ( *it ).m_healStartFrame ) );
		}
	}
	else if ( xfer->getXferMode() == XFER_LOAD )
	{
		m_healing.clear();
		for ( i = 0; i < healCount; ++i )
		{
			HealingInfo info;
			xfer->xferObjectID( &info.m_gettingHealedID );
			xfer->xferUnsignedInt( &info.m_healStartFrame );
			m_healing.push_back( info );
		}
	}

	if ( version >= 2 )
	{
		xfer->xferCoord3D( &m_heliRallyPoint );
		xfer->xferBool( &m_heliRallyPointExists );
	}

	if ( version >= 3 )
	{
		xfer->xferUnsignedInt( &m_nextHealFrame );
	}
	else if ( xfer->getXferMode() == XFER_LOAD )
	{
		m_nextHealFrame = 0;
	}

	if ( version >= 4 )
	{
		UnsignedShort queued = (UnsignedShort)m_landingQueue.size();
		xfer->xferUnsignedShort( &queued );
		if ( xfer->getXferMode() == XFER_LOAD )
			m_landingQueue.assign( queued, INVALID_ID );
		for ( UnsignedShort n = 0; n < queued; ++n )
			xfer->xferObjectID( &m_landingQueue[n] );
	}
	else if ( xfer->getXferMode() == XFER_LOAD )
	{
		m_landingQueue.clear();
	}
}

//-------------------------------------------------------------------------------------------------
void RA3ParkingPlaceBehavior::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
