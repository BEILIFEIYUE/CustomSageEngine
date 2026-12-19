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

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// FILE: ParkingPlaceBehavior.h /////////////////////////////////////////////////////////////////////////
// Author: Steven Johnson, June 2002
// Desc:
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "GameLogic/Module/BehaviorModule.h"
#include "GameLogic/Module/DieModule.h"
#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/WeaponEffect.h"

class Player;	// OpenCNC (rules 4, R38-11 (3)): ra3AircraftSpotsFull

//-------------------------------------------------------------------------------------------------
class ParkingPlaceBehaviorModuleData : public UpdateModuleData
{
public:
	//UnsignedInt		m_framesForFullHeal;
	Real					m_healAmount;
//	Real					m_extraHealAmount4Helicopters;
	Int						m_numRows;
	Int						m_numCols;
	Real					m_approachHeight;
	Real					m_landingDeckHeightOffset;
	Bool					m_hasRunways;			// if true, each col has a runway in front of it
	Bool					m_parkInHangars;	// if true, park at the hangar production spot, not the "real" parking place
	Bool					m_ra3Bones;				// OpenCNC (Red Alert 3, R6.6): its bones are Runway<col>Park<row>Han from 0, those alone
	AsciiString		m_ra3HelipadBone;	// OpenCNC (Red Alert 3, R6.6): where the helipad's aircraft come out (else HeliPark01)
	Int						m_ra3LimitedSpots;	// OpenCNC (rules 4, R38-11 (3)): its LimitedProductionAircraftSpots, its share of its player's limit
	Real					m_ra3QueueDistance;	// OpenCNC (rules 4, PD-2): its QueueDistance (the XSD's 100): the landing queue's points
	Real					m_ra3ProducedAboveHeight;	// OpenCNC (Uprising RU1-22): ProducedAboveHeight (500 on AlliedAirfield) for PRODUCED_FROM_ABOVE
	/// OpenCNC (rules 4, Phase 1B-1 PARKING_DOORS_FILTER: 0x7623B0 / 0x74BF20 / 0x6E3BD0 / 0x6E3B60, E1 + E2)
	Bool					m_ra3DoorsUnpackOpen;
	UnsignedInt				m_ra3DoorOpenFrames;
	UnsignedInt				m_ra3DoorCloseFrames;
	WeaponObjectFilter		m_ra3CanParkFilter;

	static void parseRA3CanParkFilter( INI *ini, void *instance, void * /*store*/, const void * /*userData*/ )
	{
		static_cast<ParkingPlaceBehaviorModuleData *>( instance )->m_ra3CanParkFilter.parse( ini );
	}

	ParkingPlaceBehaviorModuleData()
	{
		//m_framesForFullHeal = 0;
		m_healAmount = 0;
//    m_extraHealAmount4Helicopters = 0;
		m_numRows = 0;
		m_numCols = 0;
		m_approachHeight = 0.0f;
		m_landingDeckHeightOffset = 0.0f;
		m_hasRunways = false;
		m_parkInHangars = false;
		m_ra3Bones = false;
		m_ra3LimitedSpots = 0;
		m_ra3QueueDistance = 100.0f;
		m_ra3ProducedAboveHeight = 300.0f;
		m_ra3DoorsUnpackOpen = TRUE;
		m_ra3DoorOpenFrames = 0;
		m_ra3DoorCloseFrames = 0;
	}

	static void buildFieldParse(MultiIniFieldParse& p)
	{
		UpdateModuleData::buildFieldParse(p);

		static const FieldParse dataFieldParse[] =
		{
			{ "NumRows",						     INI::parseInt,	 nullptr, offsetof( ParkingPlaceBehaviorModuleData, m_numRows ) },
			{ "NumCols",						     INI::parseInt,	 nullptr, offsetof( ParkingPlaceBehaviorModuleData, m_numCols ) },
			{ "ApproachHeight",			     INI::parseReal, nullptr, offsetof( ParkingPlaceBehaviorModuleData, m_approachHeight ) },
			{ "LandingDeckHeightOffset", INI::parseReal, nullptr, offsetof( ParkingPlaceBehaviorModuleData, m_landingDeckHeightOffset ) },
			{ "HasRunways",					     INI::parseBool, nullptr, offsetof( ParkingPlaceBehaviorModuleData, m_hasRunways ) },
			{ "ParkInHangars",			     INI::parseBool, nullptr, offsetof( ParkingPlaceBehaviorModuleData, m_parkInHangars ) },
			{ "HealAmountPerSecond",     INI::parseReal, nullptr, offsetof( ParkingPlaceBehaviorModuleData, m_healAmount ) },
			{ "RA3Bones",					     INI::parseBool, nullptr, offsetof( ParkingPlaceBehaviorModuleData, m_ra3Bones ) },
			{ "RA3HelipadBone",			     INI::parseAsciiString, nullptr, offsetof( ParkingPlaceBehaviorModuleData, m_ra3HelipadBone ) },
			{ "RA3LimitedProductionAircraftSpots", INI::parseInt, nullptr, offsetof( ParkingPlaceBehaviorModuleData, m_ra3LimitedSpots ) },
			{ "RA3QueueDistance", INI::parseReal, nullptr, offsetof( ParkingPlaceBehaviorModuleData, m_ra3QueueDistance ) },
			{ "RA3ProducedAboveHeight", INI::parseReal, nullptr, offsetof( ParkingPlaceBehaviorModuleData, m_ra3ProducedAboveHeight ) },
			{ "RA3DoorsUnpackOpen", INI::parseBool, nullptr, offsetof( ParkingPlaceBehaviorModuleData, m_ra3DoorsUnpackOpen ) },
			{ "RA3DoorOpenTime", INI::parseDurationUnsignedInt, nullptr, offsetof( ParkingPlaceBehaviorModuleData, m_ra3DoorOpenFrames ) },
			{ "RA3DoorCloseTime", INI::parseDurationUnsignedInt, nullptr, offsetof( ParkingPlaceBehaviorModuleData, m_ra3DoorCloseFrames ) },
			{ "RA3CanParkFilter", parseRA3CanParkFilter, nullptr, 0 },
//			{ "ExtraHealAmount4Helicopters",  INI::parseReal, nullptr, offsetof( ParkingPlaceBehaviorModuleData, m_extraHealAmount4Helicopters ) },



			//{ "TimeForFullHeal",	INI::parseDurationUnsignedInt,	nullptr, offsetof( ParkingPlaceBehaviorModuleData, m_framesForFullHeal ) },
			{ nullptr, nullptr, nullptr, 0 }
		};
		p.add(dataFieldParse);
	}

private:

};

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
class ParkingPlaceBehavior : public UpdateModule,
														 public DieModuleInterface,
														 public ParkingPlaceBehaviorInterface,
														 public ExitInterface
{

	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( ParkingPlaceBehavior, "ParkingPlaceBehavior" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( ParkingPlaceBehavior, ParkingPlaceBehaviorModuleData )

public:

	ParkingPlaceBehavior( Thing *thing, const ModuleData* moduleData );
	// virtual destructor prototype provided by memory pool declaration

	static Int getInterfaceMask() { return UpdateModule::getInterfaceMask() | (MODULEINTERFACE_DIE); }

	// BehaviorModule
	virtual DieModuleInterface *getDie() override { return this; }
	virtual ParkingPlaceBehaviorInterface* getParkingPlaceBehaviorInterface() override { return this; }
	virtual ExitInterface* getUpdateExitInterface() override { return this; }

	// ExitInterface
	virtual Bool isExitBusy() const override {return FALSE;}	///< Contain style exiters are getting the ability to space out exits, so ask this before reserveDoor as a kind of no-commitment check.
	virtual ExitDoorType reserveDoorForExit( const ThingTemplate* objType, Object *specificObject ) override;
	virtual void exitObjectViaDoor( Object *newObj, ExitDoorType exitDoor ) override;
	virtual void unreserveDoorForExit( ExitDoorType exitDoor ) override;
	virtual void exitObjectByBudding( Object *newObj, Object *budHost ) override { return; }

	virtual Bool getExitPosition( Coord3D& rallyPoint ) const override;
	virtual Bool getNaturalRallyPoint( Coord3D& rallyPoint, Bool offset = TRUE ) const override;
	virtual void setRallyPoint( const Coord3D *pos ) override;			///< define a "rally point" for units to move towards
	virtual const Coord3D *getRallyPoint() const override;			///< define a "rally point" for units to move towards

	// UpdateModule
	virtual UpdateSleepTime update() override;

	// DieModule
	virtual void onDie( const DamageInfo *damageInfo ) override;

	// ParkingPlaceBehaviorInterface
	virtual Bool shouldReserveDoorWhenQueued(const ThingTemplate* thing) const override;
	virtual Bool hasAvailableSpaceFor(const ThingTemplate* thing) const override;
	virtual Bool hasReservedSpace(ObjectID id) const override;
	virtual Int  getSpaceIndex( ObjectID id ) const override;
	virtual Bool reserveSpace(ObjectID id, Real parkingOffset, PPInfo* info) override;
	virtual void releaseSpace(ObjectID id) override;
	virtual Bool reserveRunway(ObjectID id, Bool forLanding) override;
	virtual void releaseRunway(ObjectID id) override;
	virtual void calcPPInfo( ObjectID id, PPInfo *info ) override;
	virtual Int getRunwayIndex(ObjectID id) override;
	virtual Int getRunwayCount() const override { return m_runways.size(); }
	virtual ObjectID getRunwayReservation( Int r, RunwayReservationType type ) override;
	virtual void transferRunwayReservationToNextInLineForTakeoff(ObjectID id) override;
	virtual Real getApproachHeight() const override { return getParkingPlaceBehaviorModuleData()->m_approachHeight; }
	virtual Real getLandingDeckHeightOffset() const override { return getParkingPlaceBehaviorModuleData()->m_landingDeckHeightOffset; }
	virtual void setHealee(Object* healee, Bool add) override;
	virtual void killAllParkedUnits() override;
	virtual void defectAllParkedUnits(Team* newTeam, UnsignedInt detectionTime) override;
	virtual Bool calcBestParkingAssignment( ObjectID id, Coord3D *pos, Int *oldIndex = nullptr, Int *newIndex = nullptr ) override { return FALSE; }
	virtual const std::vector<Coord3D>* getTaxiLocations( ObjectID id ) const override { return nullptr; }
	virtual const std::vector<Coord3D>* getCreationLocations( ObjectID id ) const override { return nullptr; }
	virtual Int getSpaceCount() const override
	{
		return getParkingPlaceBehaviorModuleData()->m_numRows * getParkingPlaceBehaviorModuleData()->m_numCols;
	}
	virtual ObjectID getSpaceOccupant( Int index ) const override
	{
		return index >= 0 && index < (Int)m_spaces.size() ? m_spaces[index].m_objectInSpace : INVALID_ID;
	}
	/// OpenCNC (rules 4, R38-11 (3)) its LimitedProductionAircraftSpots (the import's; 0: none)
	Int ra3LimitedSpots() const { return getParkingPlaceBehaviorModuleData()->m_ra3LimitedSpots; }
	/// OpenCNC (rules 4, R38-11 (3); IDA round 38 B, E2: 6F48F0 / 723F50) whether the player may not make or queue one
	/// more of this thing: of KindOf LIMITED_PRODUCTION_AIRCRAFT, its count of them (those it has and those queued) at
	/// least its airfields' LimitedProductionAircraftSpots together. FALSE: another thing, not rules 4, or
	/// GGC_RA3_AIRCRAFT_SPOTS_OLD=1. Reads only (the client asks it too)
	static Bool ra3AircraftSpotsFull( const Player *player, const ThingTemplate *thing );
	/// OpenCNC (rules 4, F-18 / AIR-6; JetAIUpdate's ra3HostPadOf) the pad id holds where buildInfo would put it now: with
	/// RA3Bones its bone Runway<col>Park<row>Han on the object as it stands this frame (buildInfo keeps the places of the
	/// object's first update: a carrier moves; without the bone, the object's place, as buildInfo). FALSE: not RA3Bones, or
	/// id holds no pad. Reads only
	Bool ra3PadNow( ObjectID id, Coord3D *pos, Real *orient ) const;
	/// OpenCNC (rules 4, PD-2; IDA round 39 B R39B-15, E1 + E2: 763790, park34.c) an aircraft's 1020 asks to land here: its
	/// pad already, or (the queue empty and a pad free for it): a pad reserved (as reserveSpace), *point on it, its status
	/// 171 CLEARED_FOR_LANDING on, TRUE; else it joins the queue (at its end, once) and *point is this airfield's place +-
	/// QueueDistance in x, then in y (the logic's random integers, Rand_rangeInt(-Q, Q)), FALSE (JetAIUpdate::ra3RequestLanding)
	Bool ra3RequestLanding( Object *jet, Real parkingOffset, Coord3D *point );
	/// (PD-2: 74C5F0, rally36.c 1348-1371, E1) id out of the landing queue (54's exit)
	void ra3LeaveLandingQueue( ObjectID id );
	/// OpenCNC (rules 4, Phase 1B-1 PARKING_DOORS_FILTER: 0x6E3BD0 / 0x6E3B60 / 0x74BF20, E1 + E2)
	static Bool ra3ParkingDoorsFilterOn();
	Bool ra3CanParkObject( const Object *jet ) const;
	Bool ra3HasEmptySpace() const;
	void ra3TransitionDoor( Int doorIndex, Bool open );

private:

	struct ParkingPlaceInfo
	{
		Coord3D      m_hangarStart;
		Real         m_hangarStartOrient;
		Coord3D      m_location;
		Coord3D      m_prep;
		Real         m_orientation;
		Int          m_runway;
		ExitDoorType m_door;
		ObjectID     m_objectInSpace;
		Bool         m_reservedForExit;
		Bool         m_postponedRunwayReservationForTakeoff;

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
		Coord3D		m_start;
		Coord3D		m_end;
		ObjectID	m_inUseBy;
		ObjectID	m_nextInLineForTakeoff;
		Bool			m_wasInLine;
	};

	struct HealingInfo
	{
		ObjectID		m_gettingHealedID;
		UnsignedInt	m_healStartFrame;
	};

	std::vector<ParkingPlaceInfo>	m_spaces;
	std::vector<RunwayInfo>				m_runways;
	std::list<HealingInfo>				m_healing;	// note, this list can vary in size, and be larger than the parking space count
	UnsignedInt										m_nextHealFrame;
	Bool													m_gotInfo;

	Bool postponeRunwayReservation(UnsignedInt spaceIndex, Bool forLanding);
	void buildInfo();
	const char *helipadBone() const;	///< OpenCNC (Red Alert 3, R6.6)
	void purgeDead();
	void resetWakeFrame();

	ParkingPlaceInfo* findPPI(ObjectID id);
	ParkingPlaceInfo* findEmptyPPI();

	Coord3D m_heliRallyPoint;
	Bool m_heliRallyPointExists;				///< Only move to the rally point if this is true

	void ra3ServeLandingQueue();				///< OpenCNC (rules 4, PD-2: 7DEE00) see the .cpp
	void ra3MakeRoom();							///< OpenCNC (rules 4, PD-2: 7B1590) see the .cpp
	Coord3D ra3QueuePoint() const;			///< OpenCNC (rules 4, PD-2) its place +- QueueDistance (two random integers)
	std::vector<ObjectID> m_ra3LandingQueue;	///< OpenCNC (rules 4, PD-2: the module's +0x58) the aircraft waiting to land, in order
};
