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

#pragma once

#include "GameLogic/Module/BehaviorModule.h"
#include "GameLogic/Module/CreateModule.h"
#include "GameLogic/Module/DieModule.h"
#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/WeaponEffect.h"

class Player;

//-------------------------------------------------------------------------------------------------
// RA3ParkingPlaceBehavior -- an airfield, or a carrier: ParkingPlaceBehavior (Red Alert 3 1.12: 7E0260, vtable C2F7C0; its places for the
// aircraft C2F628, its way out C2F5F0; 132 bytes)
//-------------------------------------------------------------------------------------------------
class RA3ParkingPlaceBehaviorModuleData : public UpdateModuleData
{
public:
	Real m_healAmount;
	Int m_numRows;
	Int m_numCols;
	Real m_approachHeight;
	Real m_landingDeckHeightOffset;
	Bool m_hasRunways;
	Bool m_parkInHangars;
	Bool m_bones;
	AsciiString m_helipadBone;
	Int m_limitedSpots;
	Real m_queueDistance;
	Real m_producedAboveHeight;
	Bool m_doorsUnpackOpen;
	UnsignedInt m_doorOpenFrames;
	UnsignedInt m_doorCloseFrames;
	WeaponObjectFilter m_canParkFilter;

	static void parseCanParkFilter( INI *ini, void *instance, void * /*store*/, const void * /*userData*/ )
	{
		static_cast<RA3ParkingPlaceBehaviorModuleData *>( instance )->m_canParkFilter.parse( ini );
	}

	RA3ParkingPlaceBehaviorModuleData()
	{
		m_healAmount = 0;
		m_numRows = 0;
		m_numCols = 0;
		m_approachHeight = 0.0f;
		m_landingDeckHeightOffset = 0.0f;
		m_hasRunways = false;
		m_parkInHangars = false;
		m_bones = true;
		m_limitedSpots = 0;
		m_queueDistance = 100.0f;
		m_producedAboveHeight = 300.0f;
		m_doorsUnpackOpen = TRUE;
		m_doorOpenFrames = 0;
		m_doorCloseFrames = 0;
	}

	static void buildFieldParse( MultiIniFieldParse &p )
	{
		UpdateModuleData::buildFieldParse( p );

		static const FieldParse dataFieldParse[] =
		{
			{ "NumRows",                             INI::parseInt,                 nullptr, offsetof( RA3ParkingPlaceBehaviorModuleData, m_numRows ) },
			{ "NumCols",                             INI::parseInt,                 nullptr, offsetof( RA3ParkingPlaceBehaviorModuleData, m_numCols ) },
			{ "ApproachHeight",                      INI::parseReal,                nullptr, offsetof( RA3ParkingPlaceBehaviorModuleData, m_approachHeight ) },
			{ "LandingDeckHeightOffset",             INI::parseReal,                nullptr, offsetof( RA3ParkingPlaceBehaviorModuleData, m_landingDeckHeightOffset ) },
			{ "HasRunways",                          INI::parseBool,                nullptr, offsetof( RA3ParkingPlaceBehaviorModuleData, m_hasRunways ) },
			{ "ParkInHangars",                       INI::parseBool,                nullptr, offsetof( RA3ParkingPlaceBehaviorModuleData, m_parkInHangars ) },
			{ "HealAmountPerSecond",                 INI::parseReal,                nullptr, offsetof( RA3ParkingPlaceBehaviorModuleData, m_healAmount ) },
			{ "Bones",                               INI::parseBool,                nullptr, offsetof( RA3ParkingPlaceBehaviorModuleData, m_bones ) },
			{ "RA3Bones",                            INI::parseBool,                nullptr, offsetof( RA3ParkingPlaceBehaviorModuleData, m_bones ) },
			{ "HelipadBoneName",                     INI::parseAsciiString,         nullptr, offsetof( RA3ParkingPlaceBehaviorModuleData, m_helipadBone ) },
			{ "RA3HelipadBone",                      INI::parseAsciiString,         nullptr, offsetof( RA3ParkingPlaceBehaviorModuleData, m_helipadBone ) },
			{ "LimitedProductionAircraftSpots",      INI::parseInt,                 nullptr, offsetof( RA3ParkingPlaceBehaviorModuleData, m_limitedSpots ) },
			{ "RA3LimitedProductionAircraftSpots",   INI::parseInt,                 nullptr, offsetof( RA3ParkingPlaceBehaviorModuleData, m_limitedSpots ) },
			{ "QueueDistance",                       INI::parseReal,                nullptr, offsetof( RA3ParkingPlaceBehaviorModuleData, m_queueDistance ) },
			{ "RA3QueueDistance",                    INI::parseReal,                nullptr, offsetof( RA3ParkingPlaceBehaviorModuleData, m_queueDistance ) },
			{ "ProducedAboveHeight",                 INI::parseReal,                nullptr, offsetof( RA3ParkingPlaceBehaviorModuleData, m_producedAboveHeight ) },
			{ "RA3ProducedAboveHeight",              INI::parseReal,                nullptr, offsetof( RA3ParkingPlaceBehaviorModuleData, m_producedAboveHeight ) },
			{ "DoorsUnpackOpen",                     INI::parseBool,                nullptr, offsetof( RA3ParkingPlaceBehaviorModuleData, m_doorsUnpackOpen ) },
			{ "RA3DoorsUnpackOpen",                  INI::parseBool,                nullptr, offsetof( RA3ParkingPlaceBehaviorModuleData, m_doorsUnpackOpen ) },
			{ "DoorOpenTime",                        INI::parseDurationUnsignedInt, nullptr, offsetof( RA3ParkingPlaceBehaviorModuleData, m_doorOpenFrames ) },
			{ "RA3DoorOpenTime",                     INI::parseDurationUnsignedInt, nullptr, offsetof( RA3ParkingPlaceBehaviorModuleData, m_doorOpenFrames ) },
			{ "DoorCloseTime",                       INI::parseDurationUnsignedInt, nullptr, offsetof( RA3ParkingPlaceBehaviorModuleData, m_doorCloseFrames ) },
			{ "RA3DoorCloseTime",                    INI::parseDurationUnsignedInt, nullptr, offsetof( RA3ParkingPlaceBehaviorModuleData, m_doorCloseFrames ) },
			{ "CanParkHereFilter",                   parseCanParkFilter,            nullptr, 0 },
			{ "RA3CanParkFilter",                    parseCanParkFilter,            nullptr, 0 },
			{ nullptr, nullptr, nullptr, 0 }
		};
		p.add( dataFieldParse );
	}
};

//-------------------------------------------------------------------------------------------------
class RA3ParkingPlaceBehavior : public UpdateModule,
                                public DieModuleInterface,
                                public ParkingPlaceBehaviorInterface,
                                public ExitInterface,
                                public CreateModuleInterface
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3ParkingPlaceBehavior, "RA3ParkingPlaceBehavior" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3ParkingPlaceBehavior, RA3ParkingPlaceBehaviorModuleData )

public:
	RA3ParkingPlaceBehavior( Thing *thing, const ModuleData *moduleData );

	static Int getInterfaceMask() { return UpdateModule::getInterfaceMask() | (MODULEINTERFACE_DIE) | (MODULEINTERFACE_CREATE); }

	// BehaviorModule
	virtual DieModuleInterface *getDie() override { return this; }
	virtual CreateModuleInterface *getCreate() override { return this; }
	virtual ParkingPlaceBehaviorInterface *getParkingPlaceBehaviorInterface() override { return this; }
	virtual ExitInterface *getUpdateExitInterface() override { return this; }
	virtual void onCapture( Player *oldOwner, Player *newOwner ) override;

	// ExitInterface
	virtual Bool isExitBusy() const override { return FALSE; }
	virtual ExitDoorType reserveDoorForExit( const ThingTemplate *objType, Object *specificObject ) override;
	virtual void exitObjectViaDoor( Object *newObj, ExitDoorType exitDoor ) override;
	virtual void unreserveDoorForExit( ExitDoorType exitDoor ) override;
	virtual void exitObjectByBudding( Object *newObj, Object *budHost ) override {}

	virtual Bool getExitPosition( Coord3D &rallyPoint ) const override;
	virtual Bool getNaturalRallyPoint( Coord3D &rallyPoint, Bool offset = TRUE ) const override;
	virtual void setRallyPoint( const Coord3D *pos ) override;
	virtual const Coord3D *getRallyPoint() const override;

	// UpdateModule
	virtual UpdateSleepTime update() override;

	// DieModule
	virtual void onDie( const DamageInfo *damageInfo ) override;

	// CreateModuleInterface
	virtual void onCreate() override {}
	virtual void onBuildComplete() override;
	virtual Bool shouldDoOnBuildComplete() const override { return TRUE; }		// (7A8B70)

	// ParkingPlaceBehaviorInterface
	virtual Bool shouldReserveDoorWhenQueued( const ThingTemplate *thing ) const override;
	virtual Bool hasAvailableSpaceFor( const ThingTemplate *thing ) const override;
	virtual Bool hasReservedSpace( ObjectID id ) const override;
	virtual Int getSpaceIndex( ObjectID id ) const override;
	virtual Bool reserveSpace( ObjectID id, Real parkingOffset, PPInfo *info ) override;
	virtual void releaseSpace( ObjectID id ) override;
	virtual Bool reserveRunway( ObjectID id, Bool forLanding ) override;
	virtual void releaseRunway( ObjectID id ) override { purgeDead(); }
	virtual void calcPPInfo( ObjectID id, PPInfo *info ) override;
	virtual Int getRunwayIndex( ObjectID id ) override;
	virtual Int getRunwayCount() const override { return 0; }
	virtual ObjectID getRunwayReservation( Int r, RunwayReservationType type ) override { purgeDead(); return INVALID_ID; }
	virtual void transferRunwayReservationToNextInLineForTakeoff( ObjectID id ) override { purgeDead(); }
	virtual Real getApproachHeight() const override { return getRA3ParkingPlaceBehaviorModuleData()->m_approachHeight; }
	virtual Real getLandingDeckHeightOffset() const override { return getRA3ParkingPlaceBehaviorModuleData()->m_landingDeckHeightOffset; }
	virtual void setHealee( Object *healee, Bool add ) override;
	virtual void killAllParkedUnits() override;
	virtual void defectAllParkedUnits( Team *newTeam, UnsignedInt detectionTime ) override;
	virtual Bool calcBestParkingAssignment( ObjectID id, Coord3D *pos, Int *oldIndex = nullptr, Int *newIndex = nullptr ) override { return FALSE; }
	virtual const std::vector<Coord3D> *getTaxiLocations( ObjectID id ) const override { return nullptr; }
	virtual const std::vector<Coord3D> *getCreationLocations( ObjectID id ) const override { return nullptr; }
	virtual Int getSpaceCount() const override
	{
		return getRA3ParkingPlaceBehaviorModuleData()->m_numRows * getRA3ParkingPlaceBehaviorModuleData()->m_numCols;
	}
	virtual ObjectID getSpaceOccupant( Int index ) const override;

	Int limitedSpots() const { return getRA3ParkingPlaceBehaviorModuleData()->m_limitedSpots; }
	static Bool aircraftSpotsFull( const Player *player, const ThingTemplate *thing );
	static Bool aircraftSpotsExceeded( const Player *player );		///< more of them than places
	static void wearAircraftWithoutSpots( const Player *player, UnsignedInt &since );
	/// (723F50, 789BF0) one is in a building's queue now, or no longer: made, given back or taken off it
	static void aircraftQueued( Player *player, const ThingTemplate *thing );
	static void aircraftUnqueued( Player *player, const ThingTemplate *thing );
	/// (79DFD0) an object goes from one player's teams (nullptr: from none) to another's (nullptr: to none, it is deleted)
	static void changesHands( Object *obj, Player *from, Player *to );
	Bool spotsCounted() const { return m_spotsCounted; }
	Bool padNow( ObjectID id, Coord3D *pos, Real *orient ) const;
	Bool requestLanding( Object *jet, Real parkingOffset, Coord3D *point );
	void leaveLandingQueue( ObjectID id );
	static Bool parkingDoorsFilterOn();
	Bool canParkObject( const Object *jet ) const;
	Bool hasEmptySpace() const;
	void transitionDoor( Int doorIndex, Bool open );
	Bool isInPlace( const Object *jet ) const;
	Bool takes( const Object *jet ) const;
	/// (6E3BD0) no clone; one made at the helipad always, any other with a free place its filter takes
	Bool hasRoomFor( const Object *jet ) const;
	static Bool isOld();

private:
	enum { HELIPAD_DOOR = 4 };
	struct Place
	{
		Coord3D hangar = { 0.0f, 0.0f, 0.0f };		///< in the building's frame, as the next three
		Real hangarAngle = 0.0f;
		Coord3D pad = { 0.0f, 0.0f, 0.0f };
		Real padAngle = 0.0f;
		Coord3D prep = { 0.0f, 0.0f, 0.0f };
		Int door = 0;
		ObjectID user = INVALID_ID;
		Bool reservedForExit = FALSE;
	};
	Place *placeOf( ObjectID id );
	Place *freePlace();
	void shutDoorAtFirst( Int door );
	void addHelipad();
	void fillInfo( const Place &p, Real parkingOffset, PPInfo &info ) const;
	void killParked( ObjectID by );
	void comeFromAbove( Object *newObj, Coord3D &at ) const;
	void openHelipad();

	std::vector<Place> m_places;
	Bool m_spotsCounted = FALSE;				///< (+129) its player has its places for aircraft
	Bool m_spotsSaved = TRUE;					///< loaded from a save that says so
	ObjectID m_toRally = INVALID_ID;			///< the last one that came out: sent to the rally point
	UnsignedInt m_rallyWait = 0;				///< in so many updates

	// RA3ParkingPlaceBehaviorOld.inl's, from here on
	Bool hasEmptySpaceOld() const;
	Bool canParkObjectOld( const Object *jet ) const;
	void buildInfoOld();
	void purgeDeadOld();
	Bool hasReservedSpaceOld( ObjectID id ) const;
	Int getSpaceIndexOld( ObjectID id ) const;
	Bool hasAvailableSpaceForOld( const ThingTemplate *thing ) const;
	Bool padNowOld( ObjectID id, Coord3D *pos, Real *orient ) const;
	Bool reserveSpaceOld( ObjectID id, Real parkingOffset, PPInfo *info );
	void calcPPInfoOld( ObjectID id, PPInfo *info );
	void releaseSpaceOld( ObjectID id );
	void setHealeeOld( Object *healee, Bool add );
	void defectAllParkedUnitsOld( Team *newTeam, UnsignedInt detectionTime );
	void killAllParkedUnitsOld();
	UpdateSleepTime updateOld();
	Bool requestLandingOld( Object *jet, Real parkingOffset, Coord3D *point );
	void makeRoomOld();
	ExitDoorType reserveDoorForExitOld( const ThingTemplate *objType, Object *specificObject );
	void exitObjectViaDoorOld( Object *newObj, ExitDoorType exitDoor );
	void unreserveDoorForExitOld( ExitDoorType exitDoor );
	void xferOld( Xfer *xfer, XferVersion version );

	struct ParkingPlaceInfo
	{
		Coord3D m_hangarStart;
		Real m_hangarStartOrient;
		Coord3D m_location;
		Coord3D m_prep;
		Real m_orientation;
		Int m_runway;
		ExitDoorType m_door;
		ObjectID m_objectInSpace;
		Bool m_reservedForExit;
		Bool m_postponedRunwayReservationForTakeoff;

		ParkingPlaceInfo()
		{
			m_hangarStart.zero();
			m_hangarStartOrient = 0;
			m_location.zero();
			m_prep.zero();
			m_orientation = 0;
			m_runway = 0;
			m_door = DOOR_NONE_AVAILABLE;
			m_objectInSpace = INVALID_ID;
			m_reservedForExit = false;
			m_postponedRunwayReservationForTakeoff = false;
		}
	};

	struct HealingInfo
	{
		ObjectID m_gettingHealedID;
		UnsignedInt m_healStartFrame;
	};

	std::vector<ParkingPlaceInfo> m_spaces;
	std::list<HealingInfo> m_healing;
	UnsignedInt m_nextHealFrame;
	Bool m_gotInfo;

	void buildInfo();
	const char *helipadBone() const;
	void purgeDead();
	void resetWakeFrame();

	ParkingPlaceInfo *findPPI( ObjectID id );
	ParkingPlaceInfo *findEmptyPPI();

	Coord3D m_heliRallyPoint;
	Bool m_heliRallyPointExists;

	void serveLandingQueue();
	void makeRoom();
	Coord3D queuePoint() const;
	std::vector<ObjectID> m_landingQueue;
};
