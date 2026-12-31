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
#include "Common/PlayerList.h"
#include "Common/RA3Player.h"
#include "Common/GameState.h"
#include "Common/RandomValue.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/RA3Weapon/RA3WeaponSlots.h"
#include "GameLogic/RA3Weapon/RA3Weapon.h"
#include "GameLogic/RA3Weapon/RA3WeaponSet.h"
#include "GameLogic/RA3Weapon/RA3WeaponTemplate.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/RA3Orders.h"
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

//-------------------------------------------------------------------------------------------------
/// KindOf 266
static Bool isLimited( const ThingTemplate *thing )
{
	return thing != nullptr && RA3GameObjectTemplate::of(thing).hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_LIMITED_PRODUCTION_AIRCRAFT );
}

/// one saved without them: counted once, as it was before each time
static void ra3FillAircraftBook( Object *obj, void *userData )
{
	RA3Player::AircraftBook &book = *static_cast<RA3Player::AircraftBook *>( userData );
	if ( obj == nullptr )
		return;
	if ( isLimited( obj->getTemplate() ) )
	{
		++book.count;
		book.planes.push_back( obj->getID() );
	}
	if ( const ProductionUpdateInterface *pu = obj->getProductionUpdateInterface() )
		for ( const ProductionEntry *e = pu->firstProduction(); e != nullptr; e = pu->nextProduction( e ) )
			if ( e->getProductionType() == PRODUCTION_UNIT && isLimited( e->getProductionObject() ) )
				++book.count;
	for ( BehaviorModule **m = obj->getBehaviorModules(); *m; ++m )
		if ( const RA3ParkingPlaceBehavior *pp = dynamic_cast<const RA3ParkingPlaceBehavior *>( *m ) )
			if ( pp->spotsCounted() )
				book.places += pp->limitedSpots();
}

static RA3Player::AircraftBook *aircraftBookOf( Player *player )
{
	RA3Player *his = RA3Player::of( player );
	if ( his == nullptr )
		return nullptr;
	RA3Player::AircraftBook &book = his->aircraftBook();
	if ( !book.known )
	{
		book = RA3Player::AircraftBook();
		his->iterateObjects( ra3FillAircraftBook, &book );
		std::sort( book.planes.begin(), book.planes.end() );
	}
	return &book;
}

static void addPlaces( Player *player, Int places )
{
	if ( RA3Player::AircraftBook *book = aircraftBookOf( player ) )
		book->places += places;
}

/** (723F50, E1) one more, as it goes into the queue of a building with places for its units; elsewhere it is not counted, though 789BF0 takes it off
	* there too (no such building in the data) */
void RA3ParkingPlaceBehavior::aircraftQueued( Player *player, const ThingTemplate *thing )
{
	if ( !isLimited( thing ) )
		return;
	if ( RA3Player::AircraftBook *book = aircraftBookOf( player ) )
		++book->count;
}

/** (789BF0, E1) one less, as it leaves the queue, made or not. (Not when the building is deleted with it, E2: 789BF0 is called where one is made or
	* given back, and nowhere else) */
void RA3ParkingPlaceBehavior::aircraftUnqueued( Player *player, const ThingTemplate *thing )
{
	if ( !isLimited( thing ) )
		return;
	if ( RA3Player::AircraftBook *book = aircraftBookOf( player ) )
		--book->count;
}

/** (79DFD0, E1) from any team of one player to one of another: off the one's list, onto the other's. The neutral player (index 0) has none */
void RA3ParkingPlaceBehavior::changesHands( Object *obj, Player *from, Player *to )
{
	if ( from == to || !isLimited( obj->getTemplate() ) || ( TheGameState != nullptr && TheGameState->isInLoadGame() ) )
		return;
	RA3Player::AircraftBook *his = from != nullptr && from->getPlayerIndex() != 0 ? aircraftBookOf( from ) : nullptr;
	if ( his != nullptr )
	{
		const std::vector<ObjectID>::iterator it = std::find( his->planes.begin(), his->planes.end(), obj->getID() );
		if ( it != his->planes.end() )
		{
			--his->count;
			his->planes.erase( it );
		}
	}
	RA3Player::AircraftBook *other = to != nullptr && to->getPlayerIndex() != 0 ? aircraftBookOf( to ) : nullptr;
	if ( other != nullptr && std::find( other->planes.begin(), other->planes.end(), obj->getID() ) == other->planes.end() )
	{
		++other->count;
		other->planes.push_back( obj->getID() );
	}
}

/// CSE_RA3_AIRCRAFT_COUNT_OLD=1, or one of the older two that change what is counted: counted anew each time
static Bool ra3KeepsAircraftBook()
{
	return RA3JetAIUpdate::ra3Landing112( CSE_LOGIC_ENV("CSE_RA3_AIRCRAFT_COUNT_OLD") ) &&
		RA3JetAIUpdate::ra3Landing112( CSE_LOGIC_ENV("CSE_RA3_SPOT_TILL_GONE_OLD") ) && RA3JetAIUpdate::ra3Landing112( CSE_LOGIC_ENV("CSE_RA3_SOLD_SPOTS_OLD") );
}

//-------------------------------------------------------------------------------------------------
/** Command & Conquer 3's airfields, and CSE_RA3_PARKING_PLACE_OLD=1: RA3ParkingPlaceBehaviorOld.inl */
Bool RA3ParkingPlaceBehavior::isOld()
{
	return !RA3JetAIUpdate::ra3Landing112( CSE_LOGIC_ENV( "CSE_RA3_PARKING_PLACE_OLD" ) );
}

Bool RA3ParkingPlaceBehavior::parkingDoorsFilterOn()
{
	if ( !TheGlobalData || !TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game() )
		return FALSE;
	const char *v = CSE_LOGIC_ENV( "CSE_RA3_PARKING_DOORS_FILTER_OLD" );
	return !( v != nullptr && v[0] == '1' );
}

//-------------------------------------------------------------------------------------------------
/** (74BF20 and the steady flag after it in 762F20, 7632D0, E1) one that moves that way or stands so already: as it is */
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

static Bool rauGunshipFsmOn()
{
	const char *compatOld = CSE_LOGIC_ENV( "CSE_RAU_COMPAT_OLD" );
	const char *gunshipOld = CSE_LOGIC_ENV( "CSE_RAU_GUNSHIP_FSM_OLD" );
	return !( compatOld && compatOld[0] == '1' ) && !( gunshipOld && gunshipOld[0] == '1' );
}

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
/// (List_collectPoints, E1) a bone in the building; without it: its place 0, its angle 0
static void padBone( const Object *building, const char *name, Coord3D &at, Real &angle )
{
	at.zero();
	angle = 0.0f;
	Matrix3D bone;
	const Drawable *draw = building->getDrawable();
	if ( draw != nullptr && draw->getPristineBonePositions( name, 0, &at, &bone, 1 ) == 1 )
		angle = bone.Get_Z_Rotation();
	else
		at.zero();
}

/// a point in the building, in the world
static Coord3D inWorld( const Object *building, const Coord3D &at )
{
	Coord3D there;
	building->convertBonePosToWorldPos( &at, nullptr, &there, nullptr );
	return there;
}

static Bool isGone( ObjectID id )
{
	const Object *obj = TheGameLogic->findObjectByID( id );
	return obj == nullptr || obj->isEffectivelyDead();
}

//-------------------------------------------------------------------------------------------------
/** (7623B0, 7636E0, 74C0A0, E1) the helipad is the last of its places, with door 4: kept for each that comes out there and never anybody's (6E3B30, 72CF50
	* pass it over); a door that is none (-2) opens nothing; one that is told to come in is told so whatever it comes out of (572100).
	* CSE_RA3_AIRFIELD_DOOR_OLD=1: no place of the list, opened for what comes out by no door, and only an airfield tells its planes to come in */
static Bool doorsOf112() { return RA3JetAIUpdate::ra3Landing112( CSE_LOGIC_ENV("CSE_RA3_AIRFIELD_DOOR_OLD") ); }

//-------------------------------------------------------------------------------------------------
/** (7623B0, E1) once it stands: not while it is built, unpacks, or is sold. A place for each row and column at the bones
	* Runway<column>Park<row>Han and ...Parking<row>, kept in the building's own frame (a carrier moves), its door shut (DoorsUnpackOpen: it
	* closes now). Then the helipad's.
	* (The runways 7623B0 makes from RunwayStart / RunwayEnd are nobody's either: no state of Red Alert 3's takes one) */
void RA3ParkingPlaceBehavior::buildInfo()
{
	if ( isOld() )
	{
		buildInfoOld();
		return;
	}
	Object *obj = getObject();
	if ( m_gotInfo || obj->testStatus( OBJECT_STATUS_UNDER_CONSTRUCTION ) || obj->testStatus( OBJECT_STATUS_SOLD ) )
		return;
	if ( const Drawable *draw = obj->getDrawable() )
		if ( draw->getModelConditionFlags().test( MODELCONDITION_STRUCTURE_UNPACKING ) )
			return;

	const RA3ParkingPlaceBehaviorModuleData *d = getRA3ParkingPlaceBehaviorModuleData();
	m_places.clear();
	m_places.reserve( d->m_numRows * d->m_numCols );
	for ( Int row = 0; row < d->m_numRows; ++row )
	{
		for ( Int col = 0; col < d->m_numCols; ++col )
		{
			Place p;
			AsciiString bone;
			bone.format( "Runway%dPark%dHan", col, row );
			padBone( obj, bone.str(), p.hangar, p.hangarAngle );
			bone.format( "Runway%dParking%d", col, row );
			padBone( obj, bone.str(), p.pad, p.padAngle );
			bone.format( "Runway%dPrep%d", col, row );
			Real unused;
			padBone( obj, bone.str(), p.prep, unused );
			p.door = (Int)m_places.size();
			m_places.push_back( p );
			shutDoorAtFirst( p.door );
		}
	}
	addHelipad();
	shutDoorAtFirst( HELIPAD_DOOR );
	m_gotInfo = TRUE;
}

/// (7623B0, 717B10) its bone, and its way both
void RA3ParkingPlaceBehavior::addHelipad()
{
	if ( !doorsOf112() || std::any_of( m_places.begin(), m_places.end(), []( const Place &p ) { return p.door == HELIPAD_DOOR; } ) )
		return;
	Place p;
	padBone( getObject(), helipadBone(), p.hangar, p.hangarAngle );
	p.pad = p.prep = p.hangar;
	p.padAngle = p.hangarAngle;
	p.door = HELIPAD_DOOR;
	m_places.push_back( p );
}

void RA3ParkingPlaceBehavior::shutDoorAtFirst( Int door )
{
	if ( getRA3ParkingPlaceBehaviorModuleData()->m_doorsUnpackOpen )
		transitionDoor( door, FALSE );
	else if ( door <= HELIPAD_DOOR )
		getObject()->setModelConditionState( kRA3ParkingDoorFlags[door][3] );
}

//-------------------------------------------------------------------------------------------------
/** (762C20, E1) a dead one's place is free, its door closes */
void RA3ParkingPlaceBehavior::purgeDead()
{
	if ( isOld() )
	{
		purgeDeadOld();
		return;
	}
	buildInfo();
	for ( Place &p : m_places )
	{
		if ( p.user == INVALID_ID || !isGone( p.user ) )
			continue;
		p.user = INVALID_ID;
		p.reservedForExit = FALSE;
		transitionDoor( p.door, FALSE );
	}
}

//-------------------------------------------------------------------------------------------------
RA3ParkingPlaceBehavior::Place *RA3ParkingPlaceBehavior::placeOf( ObjectID id )
{
	if ( m_gotInfo && id != INVALID_ID )
		for ( Place &p : m_places )
			if ( p.user == id )
				return &p;
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
/** (6E3B30, E1) the first nobody has or waits to come out at */
RA3ParkingPlaceBehavior::Place *RA3ParkingPlaceBehavior::freePlace()
{
	if ( m_gotInfo )
		for ( Place &p : m_places )
			if ( p.user == INVALID_ID && !p.reservedForExit && p.door != HELIPAD_DOOR )
				return &p;
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
/** (6E3B00, E1) */
Bool RA3ParkingPlaceBehavior::hasReservedSpace( ObjectID id ) const
{
	if ( isOld() )
		return hasReservedSpaceOld( id );
	return const_cast<RA3ParkingPlaceBehavior *>( this )->placeOf( id ) != nullptr;
}

//-------------------------------------------------------------------------------------------------
/** (72CF50, E1) a dead one's place counts as free */
Bool RA3ParkingPlaceBehavior::hasEmptySpace() const
{
	if ( isOld() )
		return hasEmptySpaceOld();
	for ( const Place &p : m_places )
		if ( ( p.user == INVALID_ID || isGone( p.user ) ) && !p.reservedForExit && p.door != HELIPAD_DOOR )
			return TRUE;
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/** (6E3B60, E1) one that is made at the helipad: always; else its CanParkHereFilter and a free place */
Bool RA3ParkingPlaceBehavior::hasAvailableSpaceFor( const ThingTemplate *thing ) const
{
	if ( isOld() )
		return hasAvailableSpaceForOld( thing );
	if ( !m_gotInfo )
		return FALSE;
	if ( thing->isKindOf( KINDOF_PRODUCED_AT_HELIPAD ) )
		return TRUE;
	const WeaponObjectFilter &filter = getRA3ParkingPlaceBehaviorModuleData()->m_canParkFilter;
	return filter.isSet() && filter.matchesTemplate( thing, getObject()->getControllingPlayer(), getObject() ) && hasEmptySpace();
}

//-------------------------------------------------------------------------------------------------
/** (6E3BD0, E1) not a clone (its status 76). Who asks looks for a free place himself. (716480 asks 6E3B60 and 6E3BD0 besides for a TRANSPORT, KindOf 22, when the
	* airfield's own container says yes to its +28. An airfield's is an EngineerContain, whose +28 is a plain no: C30F80, 76C230, E2) */
Bool RA3ParkingPlaceBehavior::canParkObject( const Object *jet ) const
{
	if ( isOld() )
		return canParkObjectOld( jet );
	if ( RA3JetAIUpdate::ra3OwnFields() )
		return jet != nullptr && takes( jet );		// (716480, who asks for the player's pointer, asks 6E3DA0 and nothing more)
	if ( jet == nullptr || !m_gotInfo || RA3WeaponStatuses::isOn( jet, "CLONED" ) || jet->isKindOf( KINDOF_PRODUCED_AT_HELIPAD ) )
		return FALSE;
	return takes( jet );
}

/** (6E3BD0, 6E3B60, E1) its CanParkHereFilter asks whose the aircraft is, not whose the airfield (Uprising's Soviet one takes no ally's).
	* CSE_RA3_JET_FIELD_OLD=1: the airfield's own, whoever asks */
Bool RA3ParkingPlaceBehavior::hasRoomFor( const Object *jet ) const
{
	if ( RA3WeaponStatuses::isOn( jet, "CLONED" ) )
		return FALSE;
	if ( isOld() || !RA3JetAIUpdate::ra3OwnFields() )
		return hasAvailableSpaceFor( jet->getTemplate() );
	if ( !m_gotInfo )
		return FALSE;
	if ( jet->isKindOf( KINDOF_PRODUCED_AT_HELIPAD ) )
		return TRUE;
	const WeaponObjectFilter &filter = getRA3ParkingPlaceBehaviorModuleData()->m_canParkFilter;
	return filter.isSet() && filter.matchesTemplate( jet->getTemplate(), jet->getControllingPlayer(), getObject() ) && hasEmptySpace();
}

/** (6E3DA0, E1) its CanParkHereFilter */
Bool RA3ParkingPlaceBehavior::takes( const Object *jet ) const
{
	const WeaponObjectFilter &filter = getRA3ParkingPlaceBehaviorModuleData()->m_canParkFilter;
	return !filter.isSet() || filter.matches( jet, getObject() );
}

//-------------------------------------------------------------------------------------------------
/** (6D6530, E1) */
Bool RA3ParkingPlaceBehavior::shouldReserveDoorWhenQueued( const ThingTemplate *thing ) const
{
	return !isOld() || !thing->isKindOf( KINDOF_PRODUCED_AT_HELIPAD );
}

//-------------------------------------------------------------------------------------------------
Int RA3ParkingPlaceBehavior::getSpaceIndex( ObjectID id ) const
{
	if ( isOld() )
		return getSpaceIndexOld( id );
	const Place *p = const_cast<RA3ParkingPlaceBehavior *>( this )->placeOf( id );
	return p != nullptr ? (Int)( p - &m_places[0] ) : -1;
}

ObjectID RA3ParkingPlaceBehavior::getSpaceOccupant( Int index ) const
{
	if ( isOld() )
		return index >= 0 && index < (Int)m_spaces.size() ? m_spaces[index].m_objectInSpace : INVALID_ID;
	return index >= 0 && index < (Int)m_places.size() ? m_places[index].user : INVALID_ID;
}

//-------------------------------------------------------------------------------------------------
/** (6E3C90) where its place is now: the hangar's bone or the pad's (ParkInHangars) */
Bool RA3ParkingPlaceBehavior::padNow( ObjectID id, Coord3D *pos, Real *orient ) const
{
	if ( isOld() )
		return padNowOld( id, pos, orient );
	const Place *p = const_cast<RA3ParkingPlaceBehavior *>( this )->placeOf( id );
	if ( p == nullptr )
		return FALSE;
	const Bool inside = getRA3ParkingPlaceBehaviorModuleData()->m_parkInHangars;
	*pos = inWorld( getObject(), inside ? p->hangar : p->pad );
	*orient = getObject()->getOrientation() + ( inside ? p->hangarAngle : p->padAngle );
	return TRUE;
}

/** (6E3C90, E1) it has a place and stands within 1 of it, in space */
Bool RA3ParkingPlaceBehavior::isInPlace( const Object *jet ) const
{
	Coord3D at;
	Real angle;
	if ( !m_gotInfo || !padNow( jet->getID(), &at, &angle ) )
		return FALSE;
	const Coord3D *is = jet->getPosition();
	return sqrtf( sqr( is->z - at.z ) + sqr( is->y - at.y ) + sqr( is->x - at.x ) ) <= 1.0f;
}

//-------------------------------------------------------------------------------------------------
/** (762F20, E1) the one it has, else the first free one; its door opens. (The filter is asked there and not heeded) */
Bool RA3ParkingPlaceBehavior::reserveSpace( ObjectID id, Real parkingOffset, ParkingPlaceBehaviorInterface::PPInfo *info )
{
	if ( isOld() )
		return reserveSpaceOld( id, parkingOffset, info );
	if ( rauGunshipFsmOn() )
	{
		const Object *candidate = TheGameLogic->findObjectByID( id );
		if ( candidate && RA3GameObjectTemplate::of(candidate->getTemplate()).hasKindOfBit( 300 ) )
			return FALSE;		// (Uprising's gunship)
	}
	purgeDead();
	Place *p = placeOf( id );
	if ( p == nullptr )
		p = freePlace();
	if ( p == nullptr )
		return FALSE;
	p->user = id;
	p->reservedForExit = FALSE;
	if ( info != nullptr )
		fillInfo( *p, parkingOffset, *info );
	transitionDoor( p->door, TRUE );
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** (762F20's record, E1) without runways: its runway starts and ends at the building's own place, and is come to ApproachHeight above */
void RA3ParkingPlaceBehavior::fillInfo( const Place &p, Real parkingOffset, PPInfo &info ) const
{
	const RA3ParkingPlaceBehaviorModuleData *d = getRA3ParkingPlaceBehaviorModuleData();
	const Object *obj = getObject();
	const Real facing = obj->getOrientation();
	info.parkingSpace = inWorld( obj, d->m_parkInHangars ? p.hangar : p.pad );
	if ( parkingOffset != 0.0f )
	{
		info.parkingSpace.x += Cos( facing + p.padAngle ) * parkingOffset;
		info.parkingSpace.y += Sin( facing + p.padAngle ) * parkingOffset;
	}
	info.parkingOrientation = facing + ( d->m_parkInHangars ? p.hangarAngle : p.padAngle );
	info.runwayPrep = inWorld( obj, p.prep );
	info.runwayStart = info.runwayEnd = info.runwayApproach = *obj->getPosition();
	info.runwayApproach.z += d->m_approachHeight;
	info.runwayExit = info.runwayApproach;
	info.runwayTakeoffDist = 0.0f;
	info.hangarInternal = inWorld( obj, p.hangar );
	info.hangarInternalOrient = facing + p.hangarAngle;
}

//-------------------------------------------------------------------------------------------------
void RA3ParkingPlaceBehavior::calcPPInfo( ObjectID id, PPInfo *info )
{
	if ( isOld() )
	{
		calcPPInfoOld( id, info );
		return;
	}
	const Place *p = placeOf( id );
	if ( p != nullptr && info != nullptr )
		fillInfo( *p, 0.0f, *info );
}

//-------------------------------------------------------------------------------------------------
/** (7632D0, E1) out of every place it has; its door closes */
void RA3ParkingPlaceBehavior::releaseSpace( ObjectID id )
{
	if ( isOld() )
	{
		releaseSpaceOld( id );
		return;
	}
	purgeDead();
	for ( Place &p : m_places )
	{
		if ( p.user != id )
			continue;
		p.user = INVALID_ID;
		p.reservedForExit = FALSE;
		transitionDoor( p.door, FALSE );
	}
}

//-------------------------------------------------------------------------------------------------
/// No airfield of a SAGE 2 game has runways (HasRunways is not in its XSD; the importer writes No): one with a place has the way free
Int RA3ParkingPlaceBehavior::getRunwayIndex( ObjectID id )
{
	purgeDead();
	if ( isOld() )
	{
		const ParkingPlaceInfo *ppi = findPPI( id );
		return ppi != nullptr ? ppi->m_runway : InvalidRunway;
	}
	return hasReservedSpace( id ) ? 0 : InvalidRunway;
}

Bool RA3ParkingPlaceBehavior::reserveRunway( ObjectID id, Bool /*forLanding*/ )
{
	purgeDead();
	return hasReservedSpace( id );
}

//-------------------------------------------------------------------------------------------------
/// Nothing heals at a SAGE 2 airfield by itself (7DF190, E1; HealAmountPerSecond is not in its XSD): its drones do
void RA3ParkingPlaceBehavior::setHealee( Object *healee, Bool add )
{
	if ( isOld() )
		setHealeeOld( healee, add );
}

//-------------------------------------------------------------------------------------------------
/** (7B14A0, E1) one that stands in its place goes over with it; one that is out is told to stop, if it does not belong to them. Its place
	* stays its */
void RA3ParkingPlaceBehavior::defectAllParkedUnits( Team *newTeam, UnsignedInt detectionTime )
{
	if ( isOld() )
	{
		defectAllParkedUnitsOld( newTeam, detectionTime );
		return;
	}
	for ( size_t i = 0; i < m_places.size(); ++i )
	{
		Object *jet = TheGameLogic->findObjectByID( m_places[i].user );
		if ( jet == nullptr || jet->isEffectivelyDead() )
			continue;
		if ( isInPlace( jet ) )
			RA3ObjectExtension::defectWith( jet, newTeam, detectionTime, FALSE, FALSE );
		else if ( jet->getControllingPlayer() != newTeam->getControllingPlayer() && jet->getAI() != nullptr )
			{
				const RA3Orders::AsCommand asCommand;	// (7B14A0 -> 787500)
				jet->getAI()->aiIdle( CMD_FROM_PLAYER );
			}
	}
}

//-------------------------------------------------------------------------------------------------
/** (7A1D20, E1) those that stand in their places die, by whoever did it (its sale: nobody). Nobody's are lost twice in the tally: 7A1D20
	* counts them, and so does their death (7D2310). The original's; CSE_RA3_SOLD_PLANES_TALLY_OLD=1: once */
void RA3ParkingPlaceBehavior::killParked( ObjectID by )
{
	purgeDead();
	for ( size_t i = 0; i < m_places.size(); ++i )
	{
		Object *jet = TheGameLogic->findObjectByID( m_places[i].user );
		if ( jet == nullptr || jet->isEffectivelyDead() || !isInPlace( jet ) )
			continue;
		if ( by == INVALID_ID && jet->getControllingPlayer() != nullptr && RA3JetAIUpdate::ra3Landing112( CSE_LOGIC_ENV( "CSE_RA3_SOLD_PLANES_TALLY_OLD" ) ) )
			jet->getControllingPlayer()->getScoreKeeper()->addObjectLost( jet );
		DamageInfo damage;		// (79EA50)
		damage.in.m_damageType = DAMAGE_UNRESISTABLE;
		damage.in.m_deathType = DEATH_NORMAL;
		damage.in.m_sourceID = by;
		damage.in.m_amount = jet->getBodyModule()->getMaxHealth();
		damage.in.m_kill = TRUE;
		jet->attemptDamage( &damage );
	}
	purgeDead();
}

/** (6D4A60) its sale */
void RA3ParkingPlaceBehavior::killAllParkedUnits()
{
	if ( isOld() )
		killAllParkedUnitsOld();
	else
		killParked( INVALID_ID );
}

/** (6E3C00) its death */
void RA3ParkingPlaceBehavior::onDie( const DamageInfo *damageInfo )
{
	if ( isOld() )
		killAllParkedUnitsOld();
	else
		killParked( damageInfo != nullptr ? damageInfo->in.m_sourceID : INVALID_ID );
	// (6E3C00, E1) its places for aircraft are gone. Nothing else takes them off: one that goes without dying (a script's deletion) leaves them to
	// its player for good (704590, its destructor, does not look at them, E2; an error of the original's, kept)
	if ( m_spotsCounted )
	{
		addPlaces( getObject()->getControllingPlayer(), -limitedSpots() );
		m_spotsCounted = FALSE;
	}
}

//-------------------------------------------------------------------------------------------------
/** (6E3AE0, E1) its player has so many places more for aircraft. It is the create interface's third function, which 727270 calls for what is finished
	* as it is put there, and 775270 for a building when it has unpacked (6FB280, by the statuses 134 and 165) */
void RA3ParkingPlaceBehavior::onBuildComplete()
{
	const Object *obj = getObject();
	if ( m_spotsCounted || obj->testStatus( OBJECT_STATUS_UNDER_CONSTRUCTION ) || RA3WeaponStatuses::isOn( obj, "UNPACKING" ) )
		return;
	addPlaces( obj->getControllingPlayer(), limitedSpots() );
	m_spotsCounted = TRUE;
}

//-------------------------------------------------------------------------------------------------
/** (6D4AB0, E1) whoever takes it over sets a rally point of his own; its places for aircraft go with it */
void RA3ParkingPlaceBehavior::onCapture( Player *oldOwner, Player *newOwner )
{
	UpdateModule::onCapture( oldOwner, newOwner );
	if ( !isOld() )
		m_heliRallyPointExists = FALSE;
	if ( m_spotsCounted )
	{
		// (who is not counted yet after an old save will be with the airfield where it is now)
		if ( RA3Player *his = RA3Player::of( oldOwner ) )
			if ( his->aircraftBook().known )
				addPlaces( oldOwner, -limitedSpots() );
		if ( RA3Player *his = RA3Player::of( newOwner ) )
			if ( his->aircraftBook().known )
				addPlaces( newOwner, limitedSpots() );
	}
}

//-------------------------------------------------------------------------------------------------
/** (7DF190, E1) those that wait to land; the new one that is sent to the rally point, five frames after it came out (74C0A0) */
UpdateSleepTime RA3ParkingPlaceBehavior::update()
{
	if ( isOld() )
		return updateOld();
	purgeDead();
	serveLandingQueue();
	if ( m_toRally != INVALID_ID )
	{
		if ( m_rallyWait > 0 )
		{
			--m_rallyWait;
			return UPDATE_SLEEP_NONE;
		}
		Object *jet = TheGameLogic->findObjectByID( m_toRally );
		const Coord3D *rally = getRallyPoint();
		if ( jet != nullptr && jet->getAI() != nullptr && rally != nullptr )
			{
				const RA3Orders::AsCommand asCommand;	// (7DF190 -> 787500)
				jet->getAI()->aiMoveToPosition( rally, CMD_FROM_AI );
			}
		m_toRally = INVALID_ID;
	}
	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
/** (763790, 7B1590: Rand_rangeInt, x then y) somewhere within QueueDistance */
Coord3D RA3ParkingPlaceBehavior::queuePoint() const
{
	Coord3D at = *getObject()->getPosition();
	const Int q = (Int)getRA3ParkingPlaceBehaviorModuleData()->m_queueDistance;
	at.x += (Real)GameLogicRandomValue( -q, q );
	at.y += (Real)GameLogicRandomValue( -q, q );
	return at;
}

//-------------------------------------------------------------------------------------------------
/** (763790, E1) nobody waits and there is a place, or it has one: cleared to land (171), there; else it waits, about the airfield */
Bool RA3ParkingPlaceBehavior::requestLanding( Object *jet, Real parkingOffset, Coord3D *point )
{
	if ( isOld() )
		return requestLandingOld( jet, parkingOffset, point );
	const ObjectID id = jet->getID();
	if ( ( m_landingQueue.empty() && freePlace() != nullptr ) || hasReservedSpace( id ) )
	{
		PPInfo info;
		*point = *getObject()->getPosition();
		if ( reserveSpace( id, parkingOffset, &info ) )
			*point = info.parkingSpace;
		RA3WeaponStatuses::set( jet, "CLEARED_FOR_LANDING", TRUE );
		return TRUE;
	}
	m_landingQueue.push_back( id );
	*point = queuePoint();
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/** (74C5F0, E1) */
void RA3ParkingPlaceBehavior::leaveLandingQueue( ObjectID id )
{
	const std::vector<ObjectID>::iterator it = std::find( m_landingQueue.begin(), m_landingQueue.end(), id );
	if ( it != m_landingQueue.end() )
		m_landingQueue.erase( it );
	if ( isOld() )
		m_landingQueue.erase( std::remove( m_landingQueue.begin(), m_landingQueue.end(), id ), m_landingQueue.end() );
}

//-------------------------------------------------------------------------------------------------
/** (7DEE00, 7DE060, 7A1EF0, E1) one a frame: those that wait in order (hurt, short of ammunition, its player's: each counts one; the most
	* first, else as they came), the first gets the place that is free; none free: one that is done leaves (7B1590) */
void RA3ParkingPlaceBehavior::serveLandingQueue()
{
	if ( m_landingQueue.empty() )
		return;
	const Player *owner = getObject()->getControllingPlayer();
	std::vector<std::pair<Int, ObjectID> > keyed;
	keyed.reserve( m_landingQueue.size() );
	for ( ObjectID id : m_landingQueue )
		keyed.push_back( std::make_pair( ra3QueueKey( TheGameLogic->findObjectByID( id ), owner ), id ) );
	std::stable_sort( keyed.begin(), keyed.end(),
		[]( const std::pair<Int, ObjectID> &a, const std::pair<Int, ObjectID> &b ) { return a.first > b.first; } );
	for ( size_t n = 0; n < keyed.size(); ++n )
		m_landingQueue[n] = keyed[n].second;
	if ( isOld() ? findEmptyPPI() == nullptr : freePlace() == nullptr )
	{
		makeRoom();
		return;
	}
	const ObjectID id = m_landingQueue.front();
	m_landingQueue.erase( m_landingQueue.begin() );		// (74C560)
	Object *obj = TheGameLogic->findObjectByID( id );
	if ( obj != nullptr && !obj->isEffectivelyDead() && reserveSpace( id, 0.0f, nullptr ) )
		RA3WeaponStatuses::set( obj, "CLEARED_FOR_LANDING", TRUE );
}

//-------------------------------------------------------------------------------------------------
/** (7B1590, 7A1E10, E1) the first that stands in its place, parked (173), whole and with all its ammunition, goes to wait outside */
void RA3ParkingPlaceBehavior::makeRoom()
{
	if ( isOld() )
	{
		makeRoomOld();
		return;
	}
	static const Int parked = RA3WeaponStatuses::statusIndex( "PARKED_AT_AIRFIELD" );
	for ( const Place &p : m_places )
	{
		Object *jet = p.user != INVALID_ID ? TheGameLogic->findObjectByID( p.user ) : nullptr;
		if ( jet == nullptr || parked < 0 || !RA3WeaponStatuses::isOn( jet, parked ) )
			continue;
		const BodyModuleInterface *body = jet->getBodyModule();
		if ( body->getHealth() < body->getMaxHealth() || ra3AmmoShort( jet ) || jet->getAI() == nullptr )
			continue;
		const Coord3D at = queuePoint();
		{
			const RA3Orders::AsCommand asCommand;	// (7B1590 -> 787500)
			jet->getAI()->aiMoveToPosition( &at, CMD_FROM_AI );
		}
		return;
	}
}

//-------------------------------------------------------------------------------------------------
/** (7636E0, E1) what the filter does not take comes out without a place (-2); nothing said, or one made at the helipad: the helipad's place, door 4,
	* kept (Uprising's gunship, 7788E2, E2: a door that is none); else the first free place, kept for it */
ExitDoorType RA3ParkingPlaceBehavior::reserveDoorForExit( const ThingTemplate *objType, Object *specificObject )
{
	if ( isOld() )
		return reserveDoorForExitOld( objType, specificObject );
	const Bool helipad = objType == nullptr || objType->isKindOf( KINDOF_PRODUCED_AT_HELIPAD );
	const WeaponObjectFilter &filter = getRA3ParkingPlaceBehaviorModuleData()->m_canParkFilter;
	if ( !helipad && filter.isSet() && !filter.matchesTemplate( objType, getObject()->getControllingPlayer(), getObject() ) )
		return DOOR_NONE_NEEDED;
	purgeDead();
	if ( helipad && doorsOf112() )
	{
		if ( objType != nullptr && rauGunshipFsmOn() && RA3GameObjectTemplate::of(objType).hasKindOfBit( 300 ) )
			return m_gotInfo ? DOOR_NONE_NEEDED : DOOR_NONE_AVAILABLE;
		for ( Place &p : m_places )
		{
			if ( !m_gotInfo || p.door != HELIPAD_DOOR )
				continue;
			p.user = INVALID_ID;
			p.reservedForExit = TRUE;
			return (ExitDoorType)p.door;
		}
		return DOOR_NONE_AVAILABLE;
	}
	if ( helipad )
		return m_gotInfo ? DOOR_NONE_NEEDED : DOOR_NONE_AVAILABLE;
	Place *p = freePlace();
	if ( p == nullptr )
		return DOOR_NONE_AVAILABLE;
	p->user = INVALID_ID;
	p->reservedForExit = TRUE;
	return (ExitDoorType)p->door;
}

//-------------------------------------------------------------------------------------------------
/** (6E3C40, E1) */
void RA3ParkingPlaceBehavior::unreserveDoorForExit( ExitDoorType exitDoor )
{
	if ( isOld() )
	{
		unreserveDoorForExitOld( exitDoor );
		return;
	}
	if ( exitDoor == DOOR_NONE_NEEDED )
		return;
	for ( Place &p : m_places )
	{
		if ( p.door != (Int)exitDoor )
			continue;
		p.user = INVALID_ID;
		p.reservedForExit = FALSE;
		return;
	}
}

//-------------------------------------------------------------------------------------------------
/** (74C0A0, E1) one that comes out takes the place kept for it. It stands at the helipad's bone (made there), in its place's hangar, or, when
	* the airfield does not take it or has none, at the building's own place. Then: one that is to leave at once (KindOf 267) goes to the rally
	* point, else QueueDistance ahead; any other parks here, and goes to the rally point five frames later (update). The doors last */
void RA3ParkingPlaceBehavior::exitObjectViaDoor( Object *newObj, ExitDoorType exitDoor )
{
	if ( isOld() )
	{
		exitObjectViaDoorOld( newObj, exitDoor );
		return;
	}
	Object *field = getObject();
	const Bool taken = takes( newObj );
	const Bool helipad = newObj->isKindOf( KINDOF_PRODUCED_AT_HELIPAD );
	if ( taken && exitDoor != DOOR_NONE_NEEDED && (Int)exitDoor != HELIPAD_DOOR )
	{
		Place *kept = nullptr;
		for ( Place &p : m_places )
			if ( p.user == INVALID_ID && p.reservedForExit && p.door == (Int)exitDoor )
			{
				kept = &p;
				break;
			}
		if ( kept == nullptr )
			return;
		kept->user = newObj->getID();
		kept->reservedForExit = FALSE;
	}

	RA3JetAIUpdate *jet = jetAIOf( newObj );
	Coord3D at = *field->getPosition();
	Real facing = field->getOrientation();
	const Bool fromAbove = rauGunshipFsmOn() && RA3GameObjectTemplate::of(newObj->getTemplate()).hasKindOfBit( 300 );
	if ( fromAbove )
		comeFromAbove( newObj, at );
	else if ( helipad )
	{
		Matrix3D bone;
		if ( field->getSingleLogicalBonePosition( helipadBone(), &at, &bone ) )
			facing = bone.Get_Z_Rotation();
		else
			at = *field->getPosition();
	}
	else if ( taken )
	{
		PPInfo info;
		if ( reserveSpace( newObj->getID(), jet != nullptr ? jet->friend_getParkingOffset() : 0.0f, &info ) )
		{
			at = info.hangarInternal;
			facing = info.hangarInternalOrient;
		}
	}
	newObj->setPosition( &at );
	newObj->setOrientation( facing );
	TheAI->pathfinder()->addObjectToPathfindMap( newObj );

	if ( AIUpdateInterface *ai = newObj->getAIUpdateInterface() )
	{
		const Coord3D *rally = getRallyPoint();
		if ( RA3GameObjectTemplate::of(newObj->getTemplate()).hasKindOfBit( 267 ) || fromAbove )
		{
			Coord3D to;
			if ( rally != nullptr )
				to = *rally;
			else
			{
				Coord3D ahead;
				ahead.set( getRA3ParkingPlaceBehaviorModuleData()->m_queueDistance, 0.0f, 0.0f );
				to = inWorld( field, ahead );
			}
			{
				const RA3Orders::AsCommand asCommand;	// (74C0A0 -> 787500)
				ai->aiMoveToPosition( &to, CMD_FROM_AI );
			}
		}
		else
		{
			// (572100: command 61, whatever it comes out of)
			Bool entered = FALSE;
			if ( jet != nullptr && ( doorsOf112() || field->isKindOf( KINDOF_FS_AIRFIELD ) ) )
			{
				jet->ra3TakeProducerLocation();
				entered = jet->ra3EnterAtExit( field );
			}
			// (796E70, E1) only a jet's AI that it does not take just goes there; any other (its repair drones) is told to go in like anyone.
			// CSE_RA3_AIRFIELD_EXIT_ENTER_OLD=1: all go there, as before
			const char *enterOld = CSE_LOGIC_ENV( "CSE_RA3_AIRFIELD_EXIT_ENTER_OLD" );
			if ( !entered && jet == nullptr && RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !( enterOld != nullptr && enterOld[0] == '1' ) )
				{
					const RA3Orders::AsCommand asCommand;	// (74C0A0 -> 787500)
					ai->aiEnter( field, CMD_FROM_AI );
				}
			else if ( !entered )
				{
					const RA3Orders::AsCommand asCommand;	// (796E70 -> 787500)
					ai->aiMoveToPosition( field->getPosition(), CMD_FROM_AI );	// (796E70: one it does not take)
				}
			if ( rally != nullptr )
			{
				m_toRally = newObj->getID();
				m_rallyWait = 5;
			}
		}
	}

	if ( (Int)exitDoor == HELIPAD_DOOR )
		openHelipad();
	else if ( exitDoor != DOOR_NONE_NEEDED )
		transitionDoor( (Int)exitDoor, TRUE );
	else if ( !doorsOf112() && ( taken || helipad ) )
		openHelipad();
}

//-------------------------------------------------------------------------------------------------
/// (Uprising's gunship, KindOf 285, here 300; ra3ep1_1.0 762E85, E2) out of the sky, ProducedAboveHeight over its factory, facing as it does
void RA3ParkingPlaceBehavior::comeFromAbove( Object *newObj, Coord3D &at ) const
{
	if ( AIUpdateInterface *ai = newObj->getAIUpdateInterface() )
		ai->chooseLocomotorSet( LOCOMOTORSET_NORMAL );
	const Real height = getRA3ParkingPlaceBehaviorModuleData()->m_producedAboveHeight;
	at.z += height > 0.0f || doorsOf112() ? height : 300.0f;
	newObj->setStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_AIRBORNE_TARGET ) );
}

//-------------------------------------------------------------------------------------------------
/** (74C0A0's door 4, E1) it opens for DoorOpenTime, closes for that and DoorCloseTime, and is closed */
void RA3ParkingPlaceBehavior::openHelipad()
{
	Object *field = getObject();
	const Drawable *draw = field->getDrawable();
	if ( draw == nullptr )
		return;
	const RA3ParkingPlaceBehaviorModuleData *d = getRA3ParkingPlaceBehaviorModuleData();
	const ModelConditionFlagType *f = kRA3ParkingDoorFlags[HELIPAD_DOOR];
	const auto on = [draw]( ModelConditionFlagType c ) { return draw->getModelConditionFlags().test( c ) != 0; };
	const auto start = [field]( ModelConditionFlagType c, UnsignedInt frames )
	{
		if ( frames > 0 )
			RA3WeaponStatuses::setTimedCondition( field, c, TheGameLogic->getFrame() + frames );
		else
			field->setModelConditionState( c );
	};
	if ( !on( f[0] ) && !on( f[1] ) )
	{
		ra3ClearDoorFlags( field, HELIPAD_DOOR );
		start( f[0], d->m_doorOpenFrames );
	}
	if ( !on( f[2] ) && !on( f[3] ) )
		start( f[2], d->m_doorOpenFrames + d->m_doorCloseFrames );
	if ( !on( f[3] ) )
		field->setModelConditionState( f[3] );
}

const char *RA3ParkingPlaceBehavior::helipadBone() const
{
	const AsciiString &bone = getRA3ParkingPlaceBehaviorModuleData()->m_helipadBone;
	return bone.isEmpty() ? "HeliPark01" : bone.str();
}

//-------------------------------------------------------------------------------------------------
/** (6D4A70, E1) */
void RA3ParkingPlaceBehavior::setRallyPoint( const Coord3D *pos )
{
	m_heliRallyPointExists = pos != nullptr;		// (4D84C0: none any more)
	if (pos != nullptr)
		m_heliRallyPoint.set( *pos );
}

//-------------------------------------------------------------------------------------------------
/** (6D4A90, E1). It asks for GameLogic +164 besides, which is always 1: all that write it are 4E2D39, 4F7ACC and 4F7D38, and they write 1 (E2) */
const Coord3D *RA3ParkingPlaceBehavior::getRallyPoint() const
{
	return m_heliRallyPointExists ? &m_heliRallyPoint : nullptr;
}

//-------------------------------------------------------------------------------------------------
/** (71CBD0, E1) the bone HeliPark01, whatever HelipadBoneName says; without it the building's place, and no */
Bool RA3ParkingPlaceBehavior::getExitPosition( Coord3D &exitPosition ) const
{
	Matrix3D mtx;
	if ( isOld() )
		return getObject()->getSingleLogicalBonePosition( helipadBone(), &exitPosition, &mtx );
	if ( getObject()->getSingleLogicalBonePosition( "HeliPark01", &exitPosition, &mtx ) )
		return TRUE;
	exitPosition = *getObject()->getPosition();
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/** (71CAD0, E1) as getExitPosition; without the bone, where the one that is about to come out will stand */
Bool RA3ParkingPlaceBehavior::getNaturalRallyPoint( Coord3D &rallyPoint, Bool offset ) const
{
	Matrix3D mtx;
	if ( isOld() )
		return getObject()->getSingleLogicalBonePosition( helipadBone(), &rallyPoint, &mtx );
	if ( getObject()->getSingleLogicalBonePosition( "HeliPark01", &rallyPoint, &mtx ) )
		return TRUE;
	rallyPoint = *getObject()->getPosition();
	for ( const Place &p : m_places )
		if ( m_gotInfo && p.user == INVALID_ID && p.reservedForExit )
		{
			rallyPoint = inWorld( getObject(), p.hangar );
			break;
		}
	return TRUE;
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

/// (79DFD0, E1) the player's planes (+4888, his list +4852) lose one as it leaves his teams, and a dead one leaves them when it is deleted (7C2700): one
/// that is still falling has its place. CSE_RA3_SPOT_TILL_GONE_OLD=1: till it dies
static Bool ra3HasAircraftSpot( const Object *obj )
{
	return RA3GameObjectTemplate::of(obj->getTemplate()).hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_LIMITED_PRODUCTION_AIRCRAFT ) &&
		( !obj->isEffectivelyDead() || RA3JetAIUpdate::ra3Landing112( CSE_LOGIC_ENV("CSE_RA3_SPOT_TILL_GONE_OLD") ) );
}

static void ra3CountAircraftSpots( Object *obj, void *userData )
{
	RA3AircraftSpotsCount *n = static_cast<RA3AircraftSpotsCount *>( userData );
	if ( obj == nullptr )
		return;
	if ( ra3HasAircraftSpot( obj ) )
		++n->count;
	if ( obj->isEffectivelyDead() )
		return;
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
	const Bool ra3SoldCounts = !( CSE_LOGIC_ENV( "CSE_RA3_SOLD_SPOTS_OLD" ) && CSE_LOGIC_ENV( "CSE_RA3_SOLD_SPOTS_OLD" )[0] == '1' );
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

/// how many places the player has for them, how many he has and makes
static RA3AircraftSpotsCount aircraftSpotsOf( const Player *player )
{
	RA3AircraftSpotsCount n = { 0, 0 };
	if ( player == nullptr )
		return n;
	if ( ra3KeepsAircraftBook() )
	{
		if ( const RA3Player::AircraftBook *book = aircraftBookOf( const_cast<Player *>( player ) ) )
		{
			n.spots = book->places;
			n.count = book->count;
		}
	}
	else
		player->iterateObjects( ra3CountAircraftSpots, &n );
	return n;
}

/** (6F48F0, 723F50, E1) as many as places, or more: no other. (Besides that 6F48F0 wants a free place at the very building, 6E3B60 -> 72CF50, and
	* 7636E0 keeps it as the aircraft is ordered: RA3ProductionUpdate::canQueueCreateUnit) */
Bool RA3ParkingPlaceBehavior::aircraftSpotsFull( const Player *player, const ThingTemplate *thing )
{
	if ( player == nullptr || thing == nullptr || !RA3GameObjectTemplate::of(thing).hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_LIMITED_PRODUCTION_AIRCRAFT ) )
		return FALSE;
	if ( !RA3Pathfinder::ra3Rules4Game() ||
		( CSE_LOGIC_ENV( "CSE_RA3_AIRCRAFT_SPOTS_OLD" ) && CSE_LOGIC_ENV( "CSE_RA3_AIRCRAFT_SPOTS_OLD" )[0] == '1' ) )
		return FALSE;
	const RA3AircraftSpotsCount n = aircraftSpotsOf( player );
	return n.count >= n.spots;
}

//-------------------------------------------------------------------------------------------------
/// 7BA770 (E1): Player +4888 over +4884, fewer places than it has or makes (one of its airfields went)
Bool RA3ParkingPlaceBehavior::aircraftSpotsExceeded( const Player *player )
{
	const RA3AircraftSpotsCount n = aircraftSpotsOf( player );
	return n.count > n.spots;
}

//-------------------------------------------------------------------------------------------------
static void ra3CollectLimitedAircraft( Object *obj, void *userData )
{
	if ( obj != nullptr && ra3HasAircraftSpot( obj ) )
		static_cast<std::vector<Object *> *>( userData )->push_back( obj );
}

/** 845ED0 (each frame of the player, after his red alert), 7A8D20, 7A8DD0, E1: as long as he has more planes (KindOf 266, the ones he makes
	too) than places for them, as many as are too many wear out, those he had first first: one with a JetAIUpdate, not parked (status 173), whose
	weapons that load at the base are all empty (7A8B90). A frame's OutOfAmmoDamagePerSecond of its greatest health, unresistable. The
	first frame of it none (7A8D20: more than OutOfAmmoDamageDelay past; no unit of the data sets that or OutOfAmmoEvaEvent, not read).
	CSE_RA3_AIRCRAFT_WEAR_OLD=1: one waiting in 8 wears out, whatever places there are, as before */
void RA3ParkingPlaceBehavior::wearAircraftWithoutSpots( const Player *player, UnsignedInt &since )
{
	if ( player == nullptr || !RA3JetAIUpdate::ra3Landing112( CSE_LOGIC_ENV("CSE_RA3_AIRCRAFT_WEAR_OLD") ) )
		return;
	std::vector<Object *> planes;
	const Bool kept = ra3KeepsAircraftBook();
	RA3AircraftSpotsCount n = { 0, 0 };
	if ( kept )
		n = aircraftSpotsOf( player );
	else
	{
		player->iterateObjects( ra3CollectLimitedAircraft, &planes );
		if ( !planes.empty() )
			player->iterateObjects( ra3CountAircraftSpots, &n );
	}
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
	if ( kept )		// (845ED0: his list, in the order they came to him)
	{
		if ( const RA3Player::AircraftBook *book = aircraftBookOf( const_cast<Player *>( player ) ) )
			for ( ObjectID id : book->planes )
				if ( Object *plane = TheGameLogic->findObjectByID( id ) )
					planes.push_back( plane );
	}
	else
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
void RA3ParkingPlaceBehavior::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** (7638F0) Version Info:
	* 1 - 4: RA3ParkingPlaceBehaviorOld.inl
	* 5: the places as they are kept, and the new one on its way to the rally point
	* 6: the helipad's among them
	* 7: whether its player has its places for aircraft */
void RA3ParkingPlaceBehavior::xfer( Xfer *xfer )
{
	const XferVersion newest = 7;
	XferVersion version = isOld() ? 4 : doorsOf112() ? newest : 5;
	xfer->xferVersion( &version, newest );
	UpdateModule::xfer( xfer );
	if ( version >= 7 )
		xfer->xferBool( &m_spotsCounted );
	else if ( xfer->getXferMode() == XFER_LOAD )
		m_spotsSaved = FALSE;
	if ( version < 5 )
	{
		xferOld( xfer, version );
		return;
	}

	xfer->xferBool( &m_gotInfo );
	UnsignedShort count = (UnsignedShort)m_places.size();
	xfer->xferUnsignedShort( &count );
	m_places.resize( count );
	for ( Place &p : m_places )
	{
		xfer->xferCoord3D( &p.hangar );
		xfer->xferReal( &p.hangarAngle );
		xfer->xferCoord3D( &p.pad );
		xfer->xferReal( &p.padAngle );
		xfer->xferCoord3D( &p.prep );
		xfer->xferInt( &p.door );
		xfer->xferObjectID( &p.user );
		xfer->xferBool( &p.reservedForExit );
	}
	xfer->xferCoord3D( &m_heliRallyPoint );
	xfer->xferBool( &m_heliRallyPointExists );
	UnsignedShort queued = (UnsignedShort)m_landingQueue.size();
	xfer->xferUnsignedShort( &queued );
	m_landingQueue.resize( queued, INVALID_ID );
	for ( ObjectID &id : m_landingQueue )
		xfer->xferObjectID( &id );
	xfer->xferObjectID( &m_toRally );
	xfer->xferUnsignedInt( &m_rallyWait );
}

//-------------------------------------------------------------------------------------------------
/** one saved with the old places: those that had one keep it */
void RA3ParkingPlaceBehavior::loadPostProcess()
{
	UpdateModule::loadPostProcess();
	if ( !m_spotsSaved )
		m_spotsCounted = !getObject()->testStatus( OBJECT_STATUS_UNDER_CONSTRUCTION ) && !getObject()->isEffectivelyDead();
	m_spotsSaved = TRUE;
	if ( !isOld() && m_gotInfo && m_spaces.empty() )
		addHelipad();		// (one saved without it)
	if ( isOld() || m_spaces.empty() )
		return;
	m_gotInfo = FALSE;
	buildInfo();
	for ( size_t i = 0; i < m_spaces.size() && i < m_places.size(); ++i )
	{
		m_places[i].user = m_spaces[i].m_objectInSpace;
		m_places[i].reservedForExit = m_spaces[i].m_reservedForExit;
	}
	m_spaces.clear();
}

#include "RA3ParkingPlaceBehaviorOld.inl"
