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
#include "GameLogic/Module/DieModule.h"
#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/WeaponEffect.h"

class Player;

//-------------------------------------------------------------------------------------------------
// RA3ParkingPlaceBehavior -- standalone 1:1 module for ParkingPlaceBehavior.xsd (IDA 0x007623B0 / 0x007DF190)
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
                                public ExitInterface
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3ParkingPlaceBehavior, "RA3ParkingPlaceBehavior" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3ParkingPlaceBehavior, RA3ParkingPlaceBehaviorModuleData )

public:
	RA3ParkingPlaceBehavior( Thing *thing, const ModuleData *moduleData );

	static Int getInterfaceMask() { return UpdateModule::getInterfaceMask() | (MODULEINTERFACE_DIE); }

	// BehaviorModule
	virtual DieModuleInterface *getDie() override { return this; }
	virtual ParkingPlaceBehaviorInterface *getParkingPlaceBehaviorInterface() override { return this; }
	virtual ExitInterface *getUpdateExitInterface() override { return this; }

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

	// ParkingPlaceBehaviorInterface
	virtual Bool shouldReserveDoorWhenQueued( const ThingTemplate *thing ) const override;
	virtual Bool hasAvailableSpaceFor( const ThingTemplate *thing ) const override;
	virtual Bool hasReservedSpace( ObjectID id ) const override;
	virtual Int getSpaceIndex( ObjectID id ) const override;
	virtual Bool reserveSpace( ObjectID id, Real parkingOffset, PPInfo *info ) override;
	virtual void releaseSpace( ObjectID id ) override;
	virtual Bool reserveRunway( ObjectID id, Bool forLanding ) override;
	virtual void releaseRunway( ObjectID id ) override;
	virtual void calcPPInfo( ObjectID id, PPInfo *info ) override;
	virtual Int getRunwayIndex( ObjectID id ) override;
	virtual Int getRunwayCount() const override { return m_runways.size(); }
	virtual ObjectID getRunwayReservation( Int r, RunwayReservationType type ) override;
	virtual void transferRunwayReservationToNextInLineForTakeoff( ObjectID id ) override;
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
	virtual ObjectID getSpaceOccupant( Int index ) const override
	{
		return index >= 0 && index < (Int)m_spaces.size() ? m_spaces[index].m_objectInSpace : INVALID_ID;
	}

	Int limitedSpots() const { return getRA3ParkingPlaceBehaviorModuleData()->m_limitedSpots; }
	static Bool aircraftSpotsFull( const Player *player, const ThingTemplate *thing );
	static void wearAircraftWithoutSpots( const Player *player, UnsignedInt &since );
	Bool padNow( ObjectID id, Coord3D *pos, Real *orient ) const;
	Bool requestLanding( Object *jet, Real parkingOffset, Coord3D *point );
	void leaveLandingQueue( ObjectID id );
	static Bool parkingDoorsFilterOn();
	Bool canParkObject( const Object *jet ) const;
	Bool hasEmptySpace() const;
	void transitionDoor( Int doorIndex, Bool open );

private:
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

	struct RunwayInfo
	{
		Coord3D m_start;
		Coord3D m_end;
		ObjectID m_inUseBy;
		ObjectID m_nextInLineForTakeoff;
		Bool m_wasInLine;
	};

	struct HealingInfo
	{
		ObjectID m_gettingHealedID;
		UnsignedInt m_healStartFrame;
	};

	std::vector<ParkingPlaceInfo> m_spaces;
	std::vector<RunwayInfo> m_runways;
	std::list<HealingInfo> m_healing;
	UnsignedInt m_nextHealFrame;
	Bool m_gotInfo;

	Bool postponeRunwayReservation( UnsignedInt spaceIndex, Bool forLanding );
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
