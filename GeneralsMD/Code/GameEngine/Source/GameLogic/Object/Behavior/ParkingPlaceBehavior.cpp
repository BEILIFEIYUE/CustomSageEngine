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

// FILE: ParkingPlaceBehavior.cpp ///////////////////////////////////////////////////////////////////////
// Author:	Steven Johnson, June 2002
// Desc:
///////////////////////////////////////////////////////////////////////////////////////////////////

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/LogicSwitch.h"
#include "Common/CRCDebug.h"
#include "Common/Xfer.h"
#include "Common/SageAssetManager.h"	// (E265M 12-16) SageAssetManager::gameForEngineName
#include "Common/ThingTemplate.h"
#include "GameClient/Drawable.h"
#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/Module/ParkingPlaceBehavior.h"
#include "GameLogic/Module/ProductionUpdate.h"
#include "GameLogic/Module/JetAIUpdate.h"
#include "GameLogic/SageFsm.h"	// OpenCNC (rules 4, SM-14 1007: SageMachine)
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"
#include "Common/Team.h"
#include "Common/Player.h"	// OpenCNC (rules 4, R38-11 (3)): ra3AircraftSpotsFull
#include "Common/RandomValue.h"	// OpenCNC (rules 4, PD-2): the landing queue's points
#include "GameLogic/Weapon.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include <algorithm>



//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
ParkingPlaceBehavior::ParkingPlaceBehavior( Thing *thing, const ModuleData* moduleData ) : UpdateModule( thing, moduleData )
{
	m_gotInfo = false;
	m_heliRallyPoint.zero();
	m_heliRallyPointExists = FALSE;
	m_nextHealFrame = FOREVER;
	setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
ParkingPlaceBehavior::~ParkingPlaceBehavior()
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
}

Bool ParkingPlaceBehavior::ra3ParkingDoorsFilterOn()
{
	if ( !TheGlobalData || !TheGlobalData->m_ra3Only || !Pathfinder::ra3Rules4Game() )
		return FALSE;
	const char *v = GGC_LOGIC_ENV( "GGC_RA3_PARKING_DOORS_FILTER_OLD" );
	return !( v != nullptr && v[0] == '1' );
}

void ParkingPlaceBehavior::ra3TransitionDoor( Int doorIndex, Bool open )
{
	if ( doorIndex < 0 || doorIndex >= 5 )
		return;
	Object *obj = getObject();
	Drawable *dr = obj ? obj->getDrawable() : nullptr;
	if ( obj == nullptr )
		return;
	const ParkingPlaceBehaviorModuleData *d = getParkingPlaceBehaviorModuleData();
	const Int transCol = open ? 0 : 2;
	const Int steadyCol = transCol + 1;
	const ModelConditionFlagType transFlag = kRA3ParkingDoorFlags[doorIndex][transCol];
	const ModelConditionFlagType steadyFlag = kRA3ParkingDoorFlags[doorIndex][steadyCol];
	const Bool alreadyTrans = dr != nullptr && dr->getModelConditionFlags().test( transFlag );
	const Bool alreadySteady = dr != nullptr && dr->getModelConditionFlags().test( steadyFlag );
	if ( !alreadyTrans && !alreadySteady )
	{
		ra3ClearDoorFlags( obj, doorIndex );
		const UnsignedInt frames = open ? d->m_ra3DoorOpenFrames : d->m_ra3DoorCloseFrames;
		if ( frames > 0 )
			RA3WeaponStatuses::setTimedCondition( obj, transFlag, TheGameLogic->getFrame() + frames );
		else
			obj->setModelConditionState( transFlag );
	}
	if ( dr == nullptr || !dr->getModelConditionFlags().test( steadyFlag ) )
		obj->setModelConditionState( steadyFlag );
}

Bool ParkingPlaceBehavior::ra3HasEmptySpace() const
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

Bool ParkingPlaceBehavior::ra3CanParkObject( const Object *jet ) const
{
	if ( jet == nullptr || !m_gotInfo )
		return FALSE;
	if ( RA3WeaponStatuses::isOn( jet, "CLONED" ) )
		return FALSE;
	if ( !shouldReserveDoorWhenQueued( jet->getTemplate() ) )
		return FALSE;
	const ParkingPlaceBehaviorModuleData *d = getParkingPlaceBehaviorModuleData();
	if ( d->m_ra3CanParkFilter.isSet() && !d->m_ra3CanParkFilter.matches( jet, getObject() ) )
		return FALSE;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (Red Alert 3, R6.6): the helipad's bone (its RA3HelipadBone, else HeliPark01) */
//-------------------------------------------------------------------------------------------------
const char *ParkingPlaceBehavior::helipadBone() const
{
	const AsciiString &bone = getParkingPlaceBehaviorModuleData()->m_ra3HelipadBone;
	return bone.isEmpty() ? "HeliPark01" : bone.str();
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void ParkingPlaceBehavior::buildInfo()
{
	if (m_gotInfo)
		return;

	if (getObject()->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) ||
			getObject()->testStatus(OBJECT_STATUS_SOLD))
		return;

	const ParkingPlaceBehaviorModuleData* d = getParkingPlaceBehaviorModuleData();
	ProductionUpdateInterface* pu = getObject()->getProductionUpdateInterface();

	m_spaces.reserve(d->m_numRows * d->m_numCols);

	Int door = 0;
	{
		ParkingPlaceInfo info;
		for (Int row = 0; row < d->m_numRows; ++row)
		{
			for (Int col = 0; col < d->m_numCols; ++col)
			{
				AsciiString tmp;
				Matrix3D mtx;

				// OpenCNC (Red Alert 3, R6.6): Red Alert 3's airfields number their pads from 0 and have only them: the
				// aircraft park where they come out
				if (d->m_ra3Bones)
				{
					tmp.format("Runway%dPark%dHan",col,row);
					getObject()->getSingleLogicalBonePosition(tmp.str(), &info.m_hangarStart, &mtx);
					info.m_hangarStartOrient = mtx.Get_Z_Rotation();
					info.m_location = info.m_hangarStart;
					info.m_orientation = info.m_hangarStartOrient;
					info.m_prep = info.m_hangarStart;
					info.m_runway = col;
					info.m_door = (ExitDoorType)door++;
					info.m_objectInSpace = INVALID_ID;
					info.m_reservedForExit = false;
					if (pu)
						pu->setHoldDoorOpen(info.m_door, false);
					m_spaces.push_back(info);
					continue;
				}

				tmp.format("Runway%dPark%dHan",col+1,row+1);
				getObject()->getSingleLogicalBonePosition(tmp.str(), &info.m_hangarStart, &mtx);
				info.m_hangarStartOrient = mtx.Get_Z_Rotation();

				tmp.format("Runway%dParking%d",col+1,row+1);
				getObject()->getSingleLogicalBonePosition(tmp.str(), &info.m_location, &mtx);
				info.m_orientation = mtx.Get_Z_Rotation();

				tmp.format("Runway%dPrep%d",col+1,row+1);
				getObject()->getSingleLogicalBonePosition(tmp.str(), &info.m_prep, nullptr);

				info.m_runway = col;
				info.m_door = (ExitDoorType)door++;
				info.m_objectInSpace = INVALID_ID;
				info.m_reservedForExit = false;
				if (pu)
					pu->setHoldDoorOpen(info.m_door, false);

				m_spaces.push_back(info);
			}
		}
	}

	if (d->m_hasRunways)
	{
		RunwayInfo info;
		m_runways.reserve(d->m_numCols);
		for (Int col = 0; col < d->m_numCols; ++col)
		{
			AsciiString tmp;

			tmp.format("RunwayStart%d",col+1);
			getObject()->getSingleLogicalBonePosition(tmp.str(), &info.m_start, nullptr);

			tmp.format("RunwayEnd%d",col+1);
			getObject()->getSingleLogicalBonePosition(tmp.str(), &info.m_end, nullptr);

			info.m_inUseBy = INVALID_ID;
			info.m_nextInLineForTakeoff = INVALID_ID;
			info.m_wasInLine = false;
			m_runways.push_back(info);
		}
	}

	m_gotInfo = true;
	if (d->m_ra3Bones && ra3ParkingDoorsFilterOn())
	{
		const Int hangarCount = std::min((Int)m_spaces.size(), 4);
		for (Int doorIdx = 0; doorIdx <= hangarCount; ++doorIdx)
		{
			const Int tblDoor = doorIdx < hangarCount ? doorIdx : 4;
			if (d->m_ra3DoorsUnpackOpen)
			{
				ra3TransitionDoor(tblDoor, FALSE);
			}
			else
			{
				ra3ClearDoorFlags(getObject(), tblDoor);
				getObject()->setModelConditionState(kRA3ParkingDoorFlags[tblDoor][3]);
			}
		}
	}
}

//-------------------------------------------------------------------------------------------------
void ParkingPlaceBehavior::purgeDead()
{
	buildInfo();

	ProductionUpdateInterface* pu = getObject()->getProductionUpdateInterface();
	{
		for (std::vector<ParkingPlaceInfo>::iterator it = m_spaces.begin(); it != m_spaces.end(); ++it)
		{
			if (it->m_objectInSpace != INVALID_ID)
			{
				Object* obj = TheGameLogic->findObjectByID(it->m_objectInSpace);
				if (obj == nullptr || obj->isEffectivelyDead())
				{
					it->m_objectInSpace = INVALID_ID;
					it->m_reservedForExit = false;
					it->m_postponedRunwayReservationForTakeoff = false;
					if (pu)
						pu->setHoldDoorOpen(it->m_door, false);
					if (getParkingPlaceBehaviorModuleData()->m_ra3Bones && ra3ParkingDoorsFilterOn())
						ra3TransitionDoor((Int)it->m_door, FALSE);
				}
			}
		}
	}

	{
		for (std::vector<RunwayInfo>::iterator it = m_runways.begin(); it != m_runways.end(); ++it)
		{
			if (it->m_inUseBy != INVALID_ID)
			{
				Object* obj = TheGameLogic->findObjectByID(it->m_inUseBy);
				if (obj == nullptr || obj->isEffectivelyDead())
				{
					it->m_inUseBy = INVALID_ID;
					it->m_wasInLine = false;
				}
			}
			if (it->m_nextInLineForTakeoff != INVALID_ID)
			{
				Object* obj = TheGameLogic->findObjectByID(it->m_nextInLineForTakeoff);
				if (obj == nullptr || obj->isEffectivelyDead())
				{
					it->m_nextInLineForTakeoff = INVALID_ID;
				}
			}
		}
	}

	{
		Bool anythingPurged = false;
		for (std::list<HealingInfo>::iterator it = m_healing.begin(); it != m_healing.end(); /*++it*/)
		{
			if (it->m_gettingHealedID != INVALID_ID)
			{
				Object* objToHeal = TheGameLogic->findObjectByID(it->m_gettingHealedID);
				if (objToHeal == nullptr || objToHeal->isEffectivelyDead())
				{
					it = m_healing.erase(it);
					anythingPurged = true;
				}
				else
				{
					++it;
				}
			}
		}
		if (anythingPurged)
			resetWakeFrame();
	}
}

//-------------------------------------------------------------------------------------------------
// note: called from client, so MUST NOT modify self in any way, or desyncs will occur
Bool ParkingPlaceBehavior::hasReservedSpace(ObjectID id) const
{
	if (!m_gotInfo)
		return false;

	if (id == INVALID_ID)	// shouldn't call this way, but Weapon mistakenly does sometimes, so check for it
		return false;

	for (std::vector<ParkingPlaceInfo>::const_iterator it = m_spaces.begin(); it != m_spaces.end(); ++it)
	{
		if (it->m_objectInSpace == id)
			return true;
	}
	return false;
}

//-------------------------------------------------------------------------------------------------
Int ParkingPlaceBehavior::getSpaceIndex( ObjectID id ) const
{
	if( id == INVALID_ID )
	{
		return -1;
	}

	Int index = 0;
	for( std::vector<ParkingPlaceInfo>::const_iterator it = m_spaces.begin(); it != m_spaces.end(); it++, index++ )
	{
		if (it->m_objectInSpace == id)
		{
			return index;
		}
	}
	return -1;
}

//-------------------------------------------------------------------------------------------------
ParkingPlaceBehavior::ParkingPlaceInfo* ParkingPlaceBehavior::findPPI(ObjectID id)
{
	DEBUG_ASSERTCRASH(id != INVALID_ID, ("call findEmptyPPI instead"));

	if (!m_gotInfo || id == INVALID_ID)
		return nullptr;

	for (std::vector<ParkingPlaceInfo>::iterator it = m_spaces.begin(); it != m_spaces.end(); ++it)
	{
		if (it->m_objectInSpace == id)
			return &(*it);
	}

	return nullptr;
}

//-------------------------------------------------------------------------------------------------
ParkingPlaceBehavior::ParkingPlaceInfo* ParkingPlaceBehavior::findEmptyPPI()
{
	if (!m_gotInfo)
		return nullptr;

	for (std::vector<ParkingPlaceInfo>::iterator it = m_spaces.begin(); it != m_spaces.end(); ++it)
	{
		if (it->m_objectInSpace == INVALID_ID && it->m_reservedForExit == false)
			return &(*it);
	}

	return nullptr;
}

//-------------------------------------------------------------------------------------------------
// note: called from client, so MUST NOT modify self in any way, or desyncs will occur
Bool ParkingPlaceBehavior::shouldReserveDoorWhenQueued(const ThingTemplate* thing) const
{
	if (thing->isKindOf(KINDOF_PRODUCED_AT_HELIPAD))
		return false;

	return true;
}

//-------------------------------------------------------------------------------------------------
// note: called from client, so MUST NOT modify self in any way, or desyncs will occur
Bool ParkingPlaceBehavior::hasAvailableSpaceFor(const ThingTemplate* thing) const
{
	if (!m_gotInfo)	// degenerate case, shouldn't happen, but just in case...
		return false;

	if (thing->isKindOf(KINDOF_PRODUCED_AT_HELIPAD))
		return true;

	if (ra3ParkingDoorsFilterOn())
	{
		const ParkingPlaceBehaviorModuleData *d = getParkingPlaceBehaviorModuleData();
		if (d->m_ra3CanParkFilter.isSet() &&
			!d->m_ra3CanParkFilter.matchesTemplate(thing, getObject()->getControllingPlayer(), getObject()))
			return false;
	}

	return ra3HasEmptySpace();
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, R38-11 (3); IDA round 38 B, E2: 6F48F0 / 723F50 (6F493C / 7240E4), 72413B, 6E3AE0 / 6E3C00 /
	6D4AB0, 789BF0 / 79DFD0) Red Alert 3's LimitedProductionAircraftSpots is a limit of the player's, not of the
	airfield's pads: one more of KindOf LIMITED_PRODUCTION_AIRCRAFT (template +0xE0 bit 10, kindof 266) may not be made
	or queued while the player's count of them (player +0x1318: those it has and those queued) is at least its spots
	(player +0x1314: its airfields' LimitedProductionAircraftSpots together). STAND-IN: both counted here from the
	player's objects, as the original's running sums stand if they are added and taken off as their names say (when:
	E0): an airfield while alive, built (not UNDER_CONSTRUCTION) and not being sold; such an aircraft while alive; each
	queue entry of one (any of the player's factories) as one. Ours still needs a free pad at that airfield to queue
	(reserveDoorForExit), as the original does (IDA round 39 B R39B-17, E1: 723F50 -> the exit's vt+4 7636E0, 6E3B30's
	first free pad; -1: that entry not made; PD-5). Rules 4 (Pathfinder::ra3Rules4Game) unless
	GGC_RA3_AIRCRAFT_SPOTS_OLD=1 (no limit but the pads: as before) */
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
	if ( obj->getTemplate()->hasRA3KindOfExtra( ThingTemplate::RA3_KIND_LIMITED_PRODUCTION_AIRCRAFT ) )
		++n->count;
	if ( const ProductionUpdateInterface *pu = obj->getProductionUpdateInterface() )
	{
		for ( const ProductionEntry *e = pu->firstProduction(); e != nullptr; e = pu->nextProduction( e ) )
		{
			const ThingTemplate *made = e->getProductionObject();
			if ( e->getProductionType() == PRODUCTION_UNIT && made != nullptr &&
			     made->hasRA3KindOfExtra( ThingTemplate::RA3_KIND_LIMITED_PRODUCTION_AIRCRAFT ) )
				++n->count;
		}
	}
	// OpenCNC (rules 4, R40D-12 / PD-4; r40 D-cont 4.3, E2: +0x1314's -= 6E3C00 is the pad module's death interface; r41 B-cont
	// R40D item 5: the sale's own interface 6D4A60 only kills the parked aircraft) a sold airfield's spots counted till it is gone
	// (its death at the sale's end). GGC_RA3_SOLD_SPOTS_OLD=1: none from the sale's start, as before
	const Bool ra3SoldCounts = !( GGC_LOGIC_ENV("GGC_RA3_SOLD_SPOTS_OLD") && GGC_LOGIC_ENV("GGC_RA3_SOLD_SPOTS_OLD")[0] == '1' );
	if ( obj->testStatus( OBJECT_STATUS_UNDER_CONSTRUCTION ) || ( obj->testStatus( OBJECT_STATUS_SOLD ) && !ra3SoldCounts ) )
		return;
	for ( BehaviorModule **m = obj->getBehaviorModules(); *m; ++m )
	{
		if ( (*m)->getParkingPlaceBehaviorInterface() == nullptr )
			continue;
		if ( const ParkingPlaceBehavior *pp = dynamic_cast<const ParkingPlaceBehavior *>( *m ) )
			n->spots += pp->ra3LimitedSpots();
		break;
	}
}

//-------------------------------------------------------------------------------------------------
Bool ParkingPlaceBehavior::ra3AircraftSpotsFull( const Player *player, const ThingTemplate *thing )
{
	if ( player == nullptr || thing == nullptr || !thing->hasRA3KindOfExtra( ThingTemplate::RA3_KIND_LIMITED_PRODUCTION_AIRCRAFT ) )
		return FALSE;
	if ( !Pathfinder::ra3Rules4Game() ||
	     ( GGC_LOGIC_ENV("GGC_RA3_AIRCRAFT_SPOTS_OLD") && GGC_LOGIC_ENV("GGC_RA3_AIRCRAFT_SPOTS_OLD")[0] == '1' ) )
		return FALSE;
	RA3AircraftSpotsCount n = { 0, 0 };
	player->iterateObjects( ra3CountAircraftSpots, &n );
	return n.count >= n.spots;
}

//-------------------------------------------------------------------------------------------------
// OpenCNC (rules 4, F-18 / AIR-6) the pad id holds where buildInfo would put it now (see the header)
Bool ParkingPlaceBehavior::ra3PadNow( ObjectID id, Coord3D *pos, Real *orient ) const
{
	const ParkingPlaceBehaviorModuleData *d = getParkingPlaceBehaviorModuleData();
	const Int index = getSpaceIndex( id );
	if ( !d->m_ra3Bones || index < 0 || d->m_numCols <= 0 )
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
	const char *compatOld = GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD");
	const char *gunshipOld = GGC_LOGIC_ENV("GGC_RAU_GUNSHIP_FSM_OLD");
	return !(compatOld && compatOld[0] == '1') && !(gunshipOld && gunshipOld[0] == '1');
}

Bool ParkingPlaceBehavior::reserveSpace(ObjectID id, Real parkingOffset, ParkingPlaceBehaviorInterface::PPInfo* info)
{
	if (rauGunshipFsmOn())
	{
		const Object *candidate = TheGameLogic->findObjectByID(id);
		if (candidate && candidate->getTemplate()->hasRA3KindOfBit(300))
			return false;
	}
	buildInfo();
	purgeDead();
	if (ra3ParkingDoorsFilterOn() && id != INVALID_ID)
	{
		const Object *candidate = TheGameLogic->findObjectByID(id);
		if (candidate && !ra3CanParkObject(candidate))
			return false;
	}

	const ParkingPlaceBehaviorModuleData* d = getParkingPlaceBehaviorModuleData();

	ParkingPlaceInfo* ppi = findPPI(id);
	if (ppi == nullptr)
	{
		ppi = findEmptyPPI();
		if (ppi == nullptr)
		{
			DEBUG_CRASH(("No parking places!"));
			return false;	// nothing available
		}
	}

	ppi->m_objectInSpace = id;
	ppi->m_reservedForExit = false;

	if( d->m_landingDeckHeightOffset )
	{
		Object *obj = TheGameLogic->findObjectByID( id );
		if( obj )
		{
			obj->setStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_DECK_HEIGHT_OFFSET ) );
		}
	}

	if (info)
	{
		calcPPInfo( id, info );
		if (parkingOffset != 0.0f)
		{
			info->parkingSpace.x += parkingOffset * Cos(ppi->m_orientation);
			info->parkingSpace.y += parkingOffset * Sin(ppi->m_orientation);
		}
	}

	ProductionUpdateInterface* pu = getObject()->getProductionUpdateInterface();
	if (pu)
		pu->setHoldDoorOpen(ppi->m_door, true);
	if (d->m_ra3Bones && ra3ParkingDoorsFilterOn())
		ra3TransitionDoor((Int)ppi->m_door, TRUE);

	return true;
}

//-------------------------------------------------------------------------------------------------
void ParkingPlaceBehavior::calcPPInfo( ObjectID id, PPInfo *info )
{

	ParkingPlaceInfo* ppi = findPPI( id );
	if( !ppi )
	{
		//Utter failure.
		return;
	}
	// OpenCNC (Red Alert 3, R6.6): an airfield without runways (its aircraft go up and down on their pads): the pad is
	// its runway too
	RunwayInfo padRunway;
	if( ppi->m_runway < 0 || ppi->m_runway >= (Int)m_runways.size() )
	{
		padRunway.m_start = ppi->m_hangarStart;
		padRunway.m_end = ppi->m_hangarStart;
		padRunway.m_inUseBy = INVALID_ID;
		padRunway.m_nextInLineForTakeoff = INVALID_ID;
		padRunway.m_wasInLine = false;
	}
	const RunwayInfo& rr = ( ppi->m_runway >= 0 && ppi->m_runway < (Int)m_runways.size() ) ? m_runways[ ppi->m_runway ] : padRunway;

	if( info )
	{
		const ParkingPlaceBehaviorModuleData* d = getParkingPlaceBehaviorModuleData();
		info->parkingSpace = d->m_parkInHangars ? ppi->m_hangarStart : ppi->m_location;
		info->runwayPrep = ppi->m_prep;
		info->parkingOrientation = d->m_parkInHangars ? ppi->m_hangarStartOrient : ppi->m_orientation;
		info->runwayStart = rr.m_start;
		info->runwayEnd = rr.m_end;
		info->runwayApproach = rr.m_end;
		//const Real APPROACH_DIST = 0.5f;	// no, too short, planes may not have enough space to drop altitude
		const Real APPROACH_DIST = 0.75f;
		info->runwayApproach.x += (rr.m_end.x - rr.m_start.x) * APPROACH_DIST;
		info->runwayApproach.y += (rr.m_end.y - rr.m_start.y) * APPROACH_DIST;
		info->runwayApproach.z = rr.m_end.z + d->m_approachHeight + d->m_landingDeckHeightOffset;
		info->runwayExit = info->runwayApproach;
		info->hangarInternal = ppi->m_hangarStart;
		info->hangarInternalOrient = ppi->m_hangarStartOrient;

		//Cache the runway's takeoff distance used by JetAIUpdate for calculating lift.
		Coord3D vector = info->runwayStart;
		vector.sub( info->runwayEnd );
		info->runwayTakeoffDist = vector.length();

		for (std::vector<RunwayInfo>::iterator it = m_runways.begin(); it != m_runways.end(); ++it)
		{
			if (it->m_inUseBy == id)
			{
				if (it->m_wasInLine)
				{
					info->runwayStart = info->runwayPrep;
				}
				break;
			}
		}
	}
}

//-------------------------------------------------------------------------------------------------
void ParkingPlaceBehavior::releaseSpace(ObjectID id)
{
	buildInfo();
	purgeDead();

	ProductionUpdateInterface* pu = getObject()->getProductionUpdateInterface();
	for (std::vector<ParkingPlaceInfo>::iterator it = m_spaces.begin(); it != m_spaces.end(); ++it)
	{
		if (it->m_objectInSpace == id)
		{
			it->m_objectInSpace = INVALID_ID;
			it->m_reservedForExit = false;
			it->m_postponedRunwayReservationForTakeoff = false;
			if (pu)
				pu->setHoldDoorOpen(it->m_door, false);
			if (getParkingPlaceBehaviorModuleData()->m_ra3Bones && ra3ParkingDoorsFilterOn())
				ra3TransitionDoor((Int)it->m_door, FALSE);
			break;
		}
	}

	Object *obj = TheGameLogic->findObjectByID( id );
	if( obj )
	{
		obj->clearStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_DECK_HEIGHT_OFFSET ) );
	}

}

//-------------------------------------------------------------------------------------------------
Int ParkingPlaceBehavior::getRunwayIndex(ObjectID id)
{
	purgeDead();

	for (std::vector<ParkingPlaceInfo>::iterator it = m_spaces.begin(); it != m_spaces.end(); ++it)
	{
		if (it->m_objectInSpace == id)
		{
			return it->m_runway;
		}
	}
	return InvalidRunway;
}

//-------------------------------------------------------------------------------------------------
ObjectID ParkingPlaceBehavior::getRunwayReservation( Int runway, RunwayReservationType type )
{
	//Note: We don't care about type because these runways share the runway for taking off and landing.
	buildInfo();
	purgeDead();
	// (OpenCNC: an airfield without runways has none to reserve)
	if( runway < 0 || runway >= (Int)m_runways.size() )
		return INVALID_ID;
	return m_runways[runway].m_inUseBy;
}

//-------------------------------------------------------------------------------------------------
void ParkingPlaceBehavior::transferRunwayReservationToNextInLineForTakeoff(ObjectID id)
{
	buildInfo();
	purgeDead();
	for (std::vector<RunwayInfo>::iterator it = m_runways.begin(); it != m_runways.end(); ++it)
	{
		if (it->m_inUseBy == id)
		{
			if (it->m_nextInLineForTakeoff != INVALID_ID)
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
Bool ParkingPlaceBehavior::postponeRunwayReservation(UnsignedInt spaceIndex, Bool forLanding)
{
	// TheSuperHackers @tweak Block the first attempt to reserve a runway for 'upper' space indices.
	// This allows 'lower' space indices to reserve a runway first to ensure deterministic takeoff ordering.

	if (m_spaces.size() > m_runways.size() && spaceIndex >= m_runways.size())
	{
		Bool& postponed = m_spaces[spaceIndex].m_postponedRunwayReservationForTakeoff;
		if (forLanding)
		{
			postponed = false;
		}
		else if (!postponed)
		{
			postponed = true;
			return true;
		}
	}

	return false;
}

//-------------------------------------------------------------------------------------------------
Bool ParkingPlaceBehavior::reserveRunway(ObjectID id, Bool forLanding)
{
	buildInfo();
	purgeDead();

	Int runway = -1;
	for (UnsignedInt i = 0; i < m_spaces.size(); ++i)
	{
		if (m_spaces[i].m_objectInSpace == id)
		{
#if !RETAIL_COMPATIBLE_CRC
			if (postponeRunwayReservation(i, forLanding))
				return false;
#endif

			runway = m_spaces[i].m_runway;
			break;
		}
	}

	if (runway == -1)
	{
		DEBUG_CRASH(("only planes with reserved spaces can reserve runways"));
		return false;
	}

	// (OpenCNC: an airfield without runways: nothing to wait for)
	if (runway >= (Int)m_runways.size())
		return true;

	RunwayInfo& info = m_runways[runway];
	if (info.m_inUseBy == id)
	{
		return true;
	}
	else if (info.m_inUseBy == INVALID_ID)
	{
		info.m_inUseBy = id;

		if (info.m_nextInLineForTakeoff == id)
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
	else if (!forLanding && info.m_nextInLineForTakeoff == INVALID_ID)
	{
		info.m_nextInLineForTakeoff = id;
		return false;	// yes, that's right
	}

	return false;
}

//-------------------------------------------------------------------------------------------------
void ParkingPlaceBehavior::releaseRunway(ObjectID id)
{
	buildInfo();
	purgeDead();

	for (std::vector<RunwayInfo>::iterator it = m_runways.begin(); it != m_runways.end(); ++it)
	{
		if (it->m_inUseBy == id)
		{
			it->m_inUseBy = INVALID_ID;
			it->m_wasInLine = false;
		}
		if (it->m_nextInLineForTakeoff == id)
		{
			it->m_nextInLineForTakeoff = INVALID_ID;
		}
	}
}

//-------------------------------------------------------------------------------------------------
// don't really need to autoheal every frame....
#define HEAL_RATE_FRAMES ((Int)(LOGICFRAMES_PER_SECOND / 5))

//-------------------------------------------------------------------------------------------------
void ParkingPlaceBehavior::resetWakeFrame()
{
	if (m_healing.empty())
	{
		m_nextHealFrame = FOREVER;
	}
	else
	{
		m_nextHealFrame = TheGameLogic->getFrame() + HEAL_RATE_FRAMES;
	}
}

//-------------------------------------------------------------------------------------------------
void ParkingPlaceBehavior::setHealee(Object* healee, Bool add)
{
	if (add)
	{
		for (std::list<HealingInfo>::const_iterator it = m_healing.begin(); it != m_healing.end(); ++it)
		{
			if (it->m_gettingHealedID == healee->getID())
				return;
		}
		HealingInfo info;
		info.m_gettingHealedID = healee->getID();
		info.m_healStartFrame = TheGameLogic->getFrame();
		m_healing.push_back(info);
		resetWakeFrame();
	}
	else
	{
		for (std::list<HealingInfo>::iterator it = m_healing.begin(); it != m_healing.end(); /*++it*/)
		{
			if (it->m_gettingHealedID == healee->getID())
			{
				it = m_healing.erase(it);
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
void ParkingPlaceBehavior::defectAllParkedUnits(Team* newTeam, UnsignedInt detectionTime)
{
	buildInfo();
	purgeDead();

	for (std::vector<ParkingPlaceInfo>::iterator it = m_spaces.begin(); it != m_spaces.end(); ++it)
	{
		if (it->m_objectInSpace != INVALID_ID)
		{
			Object* obj = TheGameLogic->findObjectByID(it->m_objectInSpace);
			if (obj == nullptr || obj->isEffectivelyDead())
				continue;

			// srj sez: evil. fix better someday.
			static NameKeyType jetKey = TheNameKeyGenerator->nameToKey("JetAIUpdate");
			JetAIUpdate* ju = (JetAIUpdate *)obj->findUpdateModule(jetKey);
			Bool takeoffOrLanding = ju ? ju->friend_isTakeoffOrLandingInProgress() : false;

			if (obj->isAboveTerrain() && !takeoffOrLanding)
			{
				// if the new team is a different controlling player, this guys loses his space.
				if (newTeam->getControllingPlayer() != obj->getControllingPlayer())
				{
					releaseSpace(obj->getID());
					if (obj->getProducerID() == getObject()->getID())
						obj->setProducer(nullptr);
				}
			}
			else
			{
				obj->defect(newTeam, detectionTime);
			}
		}
	}

	purgeDead();
}

//-------------------------------------------------------------------------------------------------
void ParkingPlaceBehavior::killAllParkedUnits()
{
	buildInfo();
	purgeDead();

	for (std::vector<ParkingPlaceInfo>::iterator it = m_spaces.begin(); it != m_spaces.end(); ++it)
	{
		if (it->m_objectInSpace != INVALID_ID)
		{
			Object* obj = TheGameLogic->findObjectByID(it->m_objectInSpace);
			if (obj == nullptr || obj->isEffectivelyDead())
				continue;

			// srj sez: evil. fix better someday.
			static NameKeyType jetKey = TheNameKeyGenerator->nameToKey("JetAIUpdate");
			JetAIUpdate* ju = (JetAIUpdate *)obj->findUpdateModule(jetKey);
			Bool takeoffOrLanding = ju ? ju->friend_isTakeoffOrLandingInProgress() : false;

			if (obj->isAboveTerrain() && !takeoffOrLanding)
				continue;

			obj->kill();
		}
	}

	purgeDead();
}

//-------------------------------------------------------------------------------------------------
void ParkingPlaceBehavior::onDie( const DamageInfo *damageInfo )
{
	killAllParkedUnits();
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime ParkingPlaceBehavior::update()
{
	// alas, we need to keep the buildInfo and dead-purged stuff pretty much up to date, for
	// the client to be able to peek at. at this late date, the most expedient way is to ensure
	// our update is run every frame, and do this manually. the extra cost should be trivial, since
	// there are generally at most only a few airfields at any given time.
	buildInfo();
	purgeDead();
	// OpenCNC (rules 4, PD-2; IDA round 39 B R39B-15, E1: 7DF190 -> 7DEE00) its landing queue served each update
	// (JetAIUpdate::ra3LandingQueueOn). STAND-IN: where in 7DF190 (before or after the heal): E0, first here
	if ( !m_ra3LandingQueue.empty() && JetAIUpdate::ra3LandingQueueOn() )
		ra3ServeLandingQueue();

	UnsignedInt now = TheGameLogic->getFrame();
	if (now >= m_nextHealFrame)
	{
		m_nextHealFrame = now + HEAL_RATE_FRAMES;
		const ParkingPlaceBehaviorModuleData* d = getParkingPlaceBehaviorModuleData();
		for (std::list<HealingInfo>::iterator it = m_healing.begin(); it != m_healing.end(); /*++it*/)
		{
			if (it->m_gettingHealedID != INVALID_ID)
			{
				Object* objToHeal = TheGameLogic->findObjectByID(it->m_gettingHealedID);
				if (objToHeal == nullptr || objToHeal->isEffectivelyDead())
				{
					it = m_healing.erase(it);
				}
				else
				{
					DamageInfo healInfo;
					healInfo.in.m_damageType = DAMAGE_HEALING;
					healInfo.in.m_deathType = DEATH_NONE;
					healInfo.in.m_sourceID = getObject()->getID();
  				healInfo.in.m_amount = HEAL_RATE_FRAMES * d->m_healAmount * SECONDS_PER_LOGICFRAME_REAL;

//          if ( objToHeal->isKindOf( KINDOF_PRODUCED_AT_HELIPAD ) )
//            healInfo.in.m_amount += HEAL_RATE_FRAMES * d->m_extraHealAmount4Helicopters * SECONDS_PER_LOGICFRAME_REAL;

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
/** OpenCNC (rules 4, PD-2; IDA round 39 B R39B-15, capstone 7A1EF0 / 7A1E10) a weapon with a clip (the template's +0x70)
	not full: its ammo below its clip, or reloading it (as RA3FsmTable's 80DDD0 weaponNotFull) */
static Bool ra3AmmoShort( const Object *obj )
{
	for ( Int i = 0; i < WEAPONSLOT_COUNT; ++i )
	{
		const Weapon *w = obj->getWeaponInWeaponSlot( (WeaponSlotType)i );
		if ( w == nullptr || w->getClipSize() <= 0 )
			continue;
		// (rules 4, E253 12-14, BIRTH_RELOAD_ALL: the clip's +0x1C as 80DDD0 reads it, full while it reloads, E2) the clip's rounds
		// (Weapon::ra3ReadsClipRounds); =1: as before
		if ( Weapon::ra3ReadsClipRounds( obj ) ? (Int)w->ra3ClipRounds() < w->getClipSize()
			 : ( (Int)w->getRemainingAmmo() < w->getClipSize() || w->getStatus() == RELOADING_CLIP ) )
			return TRUE;
	}
	return FALSE;
}

/** OpenCNC (rules 4, PD-2: 7A1EF0, capstone, E1) the landing queue's key: none (gone) 0; damaged (health below its
	maximum) +1; a weapon with a clip not full +1; its owner the airfield's +1. The larger first */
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
Coord3D ParkingPlaceBehavior::ra3QueuePoint() const
{
	// (763790 / 7B1590, E1: Rand_rangeInt(-Q, Q) for x, then for y; Q the module data's +28, QueueDistance, E2) z its own
	Coord3D at = *getObject()->getPosition();
	const Int q = (Int)getParkingPlaceBehaviorModuleData()->m_ra3QueueDistance;
	at.x += (Real)GameLogicRandomValue( -q, q );
	at.y += (Real)GameLogicRandomValue( -q, q );
	return at;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, PD-2; IDA round 39 B R39B-15, E1: 763790) see the header. STAND-IN: an id already queued is not
	added twice (the original appends; ours never asks twice in one 54) */
Bool ParkingPlaceBehavior::ra3RequestLanding( Object *jet, Real parkingOffset, Coord3D *point )
{
	if ( ra3ParkingDoorsFilterOn() )
	{
		buildInfo();
		if ( !ra3CanParkObject( jet ) )
			return FALSE;
	}
	const ObjectID id = jet->getID();
	if ( ( m_ra3LandingQueue.empty() && ( ra3ParkingDoorsFilterOn() ? ra3HasEmptySpace() : hasAvailableSpaceFor( jet->getTemplate() ) ) ) || hasReservedSpace( id ) )
	{
		PPInfo info;
		*point = *getObject()->getPosition();
		if ( reserveSpace( id, parkingOffset, &info ) )
			*point = info.parkingSpace;
		RA3WeaponStatuses::set( jet, "CLEARED_FOR_LANDING", TRUE );
		return TRUE;
	}
	if ( std::find( m_ra3LandingQueue.begin(), m_ra3LandingQueue.end(), id ) == m_ra3LandingQueue.end() )
		m_ra3LandingQueue.push_back( id );
	*point = ra3QueuePoint();
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
void ParkingPlaceBehavior::ra3LeaveLandingQueue( ObjectID id )
{
	m_ra3LandingQueue.erase( std::remove( m_ra3LandingQueue.begin(), m_ra3LandingQueue.end(), id ), m_ra3LandingQueue.end() );
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, PD-2; IDA round 39 B R39B-15, E1: 7DEE00, park34.c 113-145) the queue (not empty) sorted by its key
	(7DE060 with 7A1EF0, the larger first; stable: 7AFCC0's insertion sort up to 28; STAND-IN past 28, the introsort's
	order: E0); a pad free (6E3B30): the head out of the queue (74C560) and, there and alive, a pad reserved for it (vt+0x14
	= reserveSpace, offset 0) and its status 171 on (1009 goes on); no pad free: room made (7B1590) */
void ParkingPlaceBehavior::ra3ServeLandingQueue()
{
	const Player *owner = getObject()->getControllingPlayer();
	std::vector< std::pair<Int, ObjectID> > keyed;
	keyed.reserve( m_ra3LandingQueue.size() );
	for ( std::vector<ObjectID>::const_iterator it = m_ra3LandingQueue.begin(); it != m_ra3LandingQueue.end(); ++it )
		keyed.push_back( std::make_pair( ra3QueueKey( TheGameLogic->findObjectByID( *it ), owner ), *it ) );
	std::stable_sort( keyed.begin(), keyed.end(),
		[]( const std::pair<Int, ObjectID> &a, const std::pair<Int, ObjectID> &b ) { return a.first > b.first; } );
	for ( size_t n = 0; n < keyed.size(); ++n )
		m_ra3LandingQueue[n] = keyed[n].second;
	if ( findEmptyPPI() == nullptr )
	{
		ra3MakeRoom();
		return;
	}
	const ObjectID id = m_ra3LandingQueue.front();
	m_ra3LandingQueue.erase( m_ra3LandingQueue.begin() );
	Object *obj = TheGameLogic->findObjectByID( id );
	if ( obj != nullptr && !obj->isEffectivelyDead() && reserveSpace( id, 0.0f, nullptr ) )
		RA3WeaponStatuses::set( obj, "CLEARED_FOR_LANDING", TRUE );
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, PD-2; IDA round 39 B R39B-15, E1: 7B1590 with 7A1E10, capstone) no pad free for the queue: the
	first aircraft on a pad (the pads' order) that is PARKED_AT_AIRFIELD (status 173: the object's +0x94 bit 13), at full
	health and with every weapon with a clip full is sent (cmd 0, 571D90, source 2: CMD_FROM_AI) to this airfield's place
	+- QueueDistance; its pad goes as it leaves 54 (7F38B0). Only it, this update */
void ParkingPlaceBehavior::ra3MakeRoom()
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
		const Coord3D at = ra3QueuePoint();
		ai->aiMoveToPosition( &at, CMD_FROM_AI );
		return;
	}
}

//-------------------------------------------------------------------------------------------------
ExitDoorType ParkingPlaceBehavior::reserveDoorForExit( const ThingTemplate* objType, Object *specificObject )
{
	buildInfo();
	purgeDead();

	// OpenCNC (Red Alert 3, R6.6): a SpawnBehavior's slave (asked with no template: the airfield's repair drones) comes
	// out at the helipad too
	if (objType == nullptr || objType->isKindOf(KINDOF_PRODUCED_AT_HELIPAD))
	{
		return DOOR_NONE_NEEDED;
	}

	if (ra3ParkingDoorsFilterOn())
	{
		const ParkingPlaceBehaviorModuleData *d = getParkingPlaceBehaviorModuleData();
		if (d->m_ra3CanParkFilter.isSet() &&
			!d->m_ra3CanParkFilter.matchesTemplate(objType, getObject()->getControllingPlayer(), getObject()))
		{
			return DOOR_NONE_AVAILABLE;
		}
	}

	// note that this never allocates a per-unit parking space, even if specificObject is null.
	// this is by design and is assumed by exitObjectViaDoor.
	ParkingPlaceInfo* ppi = findEmptyPPI();
	if (ppi)
	{
		ppi->m_objectInSpace = INVALID_ID;
		ppi->m_reservedForExit = true;
		return ppi->m_door;
	}

	return DOOR_NONE_AVAILABLE;
}

//-------------------------------------------------------------------------------------------------
void ParkingPlaceBehavior::exitObjectViaDoor( Object *newObj, ExitDoorType exitDoor ) ///< Here is the thing I want you to exit
{
	if (exitDoor != DOOR_NONE_NEEDED)
	{
		ParkingPlaceInfo* ppi = nullptr;
		for (std::vector<ParkingPlaceInfo>::iterator it = m_spaces.begin(); it != m_spaces.end(); ++it)
		{
			if (it->m_objectInSpace == INVALID_ID && it->m_reservedForExit == TRUE && it->m_door == exitDoor)
			{
				ppi = &(*it);
				break;
			}
		}

		if (!ppi)
		{
			DEBUG_CRASH(("could not find the space. what?"));
			return;
		}

		ppi->m_objectInSpace = newObj->getID();
		ppi->m_reservedForExit = false;
	}

	/// @todo srj -- this is evil. fix.
	static NameKeyType jetKey = TheNameKeyGenerator->nameToKey( "JetAIUpdate" );
	JetAIUpdate* ju = (JetAIUpdate *)newObj->findUpdateModule( jetKey );
	Real parkingOffset = ju ? ju->friend_getParkingOffset() : 0.0f;
	Bool producedAtHelipad = newObj->isKindOf(KINDOF_PRODUCED_AT_HELIPAD);
	// OpenCNC (Red Alert 3, R6.6): a slave that is no aircraft (the repair drones): at the helipad, left to its master
	const Bool ra3Slave = !producedAtHelipad && exitDoor == DOOR_NONE_NEEDED && ju == nullptr;
	if (ra3Slave)
		producedAtHelipad = TRUE;

	PPInfo ppinfo;
	DUMPMATRIX3D(getObject()->getTransformMatrix());
	DUMPCOORD3D(getObject()->getPosition());
	if (producedAtHelipad)
	{
		CRCDEBUG_LOG(("Produced at helipad (door = %d)", exitDoor));
		DEBUG_ASSERTCRASH(exitDoor == DOOR_NONE_NEEDED, ("Hmm, unlikely"));
		const Bool ra3HelipadExitExact = TheGlobalData != nullptr && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() &&
			!(GGC_LOGIC_ENV("GGC_RA3_PARKING_HELIPAD_EXIT_OLD") && GGC_LOGIC_ENV("GGC_RA3_PARKING_HELIPAD_EXIT_OLD")[0] == '1');
		const Bool producedFromAbove = rauGunshipFsmOn() && newObj->getTemplate()->hasRA3KindOfBit(300);
		Matrix3D mtx(1);
		Bool boneOk = !producedFromAbove && getObject()->getSingleLogicalBonePosition(helipadBone(), &ppinfo.hangarInternal, &mtx);
		// OpenCNC (Route 1 Batch R1-3, GGC_RA3_PARKING_HELIPAD_EXIT_OLD: 0x74C0A0 lines 1251-1267, E1 + E2)
		// retail 0x74C0A0 falls back to host position and host orientation whenever the helipad bone is missing.
		if (boneOk || (!producedFromAbove && !ra3HelipadExitExact &&
			SageAssetManager::gameForEngineName(newObj->getTemplate()->getName().str()) != Sage::Game::Uprising))
		{
			ppinfo.hangarInternalOrient = mtx.Get_Z_Rotation();
		}
		else
		{
			// Uprising PRODUCED_FROM_ABOVE (0x00762CF0, canonical RA3 KindOf bit 300, Harbinger Gunship at AlliedAirfield):
			// spawn airborne directly above the airfield at airfield.z + ProducedAboveHeight (500) without occupying any pad.
			ppinfo.hangarInternal = *getObject()->getPosition();
			ppinfo.hangarInternalOrient = getObject()->getOrientation();
			if (producedFromAbove)
			{
				if (AIUpdateInterface *newAi = newObj->getAIUpdateInterface())
					newAi->chooseLocomotorSet(LOCOMOTORSET_NORMAL);
				const Real aboveH = getParkingPlaceBehaviorModuleData()->m_ra3ProducedAboveHeight > 0.0f
					? getParkingPlaceBehaviorModuleData()->m_ra3ProducedAboveHeight : 300.0f;
				ppinfo.hangarInternal.z = getObject()->getPosition()->z + aboveH;
				newObj->setStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_AIRBORNE_TARGET));
			}
			else if (!ra3HelipadExitExact)
			{
				DEBUG_ASSERTCRASH(boneOk, ("Could not get bone!"));
			}
		}
		ppinfo.parkingSpace = ppinfo.hangarInternal;
		ppinfo.parkingOrientation = ppinfo.hangarInternalOrient;
		if (!producedFromAbove && getParkingPlaceBehaviorModuleData()->m_ra3Bones && ra3ParkingDoorsFilterOn())
		{
			const ParkingPlaceBehaviorModuleData *d = getParkingPlaceBehaviorModuleData();
			Object *host = getObject();
			Drawable *dr = host ? host->getDrawable() : nullptr;
			if (host != nullptr)
			{
				const ModelConditionFlagType openTrans = kRA3ParkingDoorFlags[4][0];
				const ModelConditionFlagType openSteady = kRA3ParkingDoorFlags[4][1];
				const ModelConditionFlagType closeTrans = kRA3ParkingDoorFlags[4][2];
				const ModelConditionFlagType closeSteady = kRA3ParkingDoorFlags[4][3];
				if (dr == nullptr || (!dr->getModelConditionFlags().test(openTrans) && !dr->getModelConditionFlags().test(openSteady)))
				{
					ra3ClearDoorFlags(host, 4);
					if (d->m_ra3DoorOpenFrames > 0)
						RA3WeaponStatuses::setTimedCondition(host, openTrans, TheGameLogic->getFrame() + d->m_ra3DoorOpenFrames);
					else
						host->setModelConditionState(openTrans);
				}
				const UnsignedInt totalClose = d->m_ra3DoorOpenFrames + d->m_ra3DoorCloseFrames;
				if (dr == nullptr || (!dr->getModelConditionFlags().test(closeTrans) && !dr->getModelConditionFlags().test(closeSteady)))
				{
					if (totalClose > 0)
						RA3WeaponStatuses::setTimedCondition(host, closeTrans, TheGameLogic->getFrame() + totalClose);
					else
						host->setModelConditionState(closeTrans);
				}
				if (dr == nullptr || !dr->getModelConditionFlags().test(closeSteady))
					host->setModelConditionState(closeSteady);
			}
		}
	}
	else
	{
		CRCDEBUG_LOG(("Produced at hangar (door = %d)", exitDoor));
		DEBUG_ASSERTCRASH(exitDoor != DOOR_NONE_NEEDED, ("Hmm, unlikely"));
		if (!reserveSpace(newObj->getID(), parkingOffset, &ppinfo)) //&loc, &orient, nullptr, nullptr, nullptr, nullptr, &hangarInternal, &hangOrient))
		{
			DEBUG_CRASH(("no spaces available, how did we get here?"));
			ppinfo.parkingSpace = *getObject()->getPosition();
			ppinfo.parkingOrientation = getObject()->getOrientation();
		}
	}
	DUMPCOORD3D(&ppinfo.hangarInternal);
	DUMPREAL(ppinfo.hangarInternalOrient);
	DUMPCOORD3D(&ppinfo.parkingSpace);
	DUMPREAL(ppinfo.parkingOrientation);

	newObj->setPosition( &ppinfo.hangarInternal );
	newObj->setOrientation( ppinfo.hangarInternalOrient );
	TheAI->pathfinder()->addObjectToPathfindMap( newObj );

	AIUpdateInterface  *ai = newObj->getAIUpdateInterface();
	if( ai && !ra3Slave )
	{
		Bool movedToRallyPoint = FALSE;
		if( producedAtHelipad )
		{
			const Coord3D *rallyPoint = getRallyPoint();
			if( rallyPoint )
			{
				ai->aiMoveToPosition( rallyPoint, CMD_FROM_AI );
				movedToRallyPoint = TRUE;
			}
		}
		// OpenCNC (rules 4, SM-14 E3 / air_rally; the original's test16-5,6, E3: an airfield's Vindicator with a rally point
		// goes up from its pad and circles the point) an aircraft made at a Red Alert 3 airfield (RA3Bones: its pads only) is
		// sent to the rally point too. (rules 4, SM-14 1007) through its machine's native 1007 UnitAIMoveToRallyPointState
		// (812850: take off, then the move; RA3FsmTable) with the machine's goal at the rally point (STAND-IN: who enters 1007
		// and when is not in the exports, E0); GGC_RA3_RALLY1007_OLD=1 or no such row: the move at once, CMD_FROM_AI as a
		// helipad's (STAND-IN: the original's chain, 93 IS_LEAVING_FACTORY and 1020's condition 93 -> 1011, not built).
		// GGC_RA3_AIRFIELD_RALLY_OLD=1: to its space, as before
		if( !movedToRallyPoint && ju != nullptr && getParkingPlaceBehaviorModuleData()->m_ra3Bones && Pathfinder::ra3Rules4Game() &&
			!( GGC_LOGIC_ENV("GGC_RA3_AIRFIELD_RALLY_OLD") && GGC_LOGIC_ENV("GGC_RA3_AIRFIELD_RALLY_OLD")[0] == '1' ) )
		{
			const Coord3D *rallyPoint = getRallyPoint();
			if( rallyPoint )
			{
				SageMachine *sage = dynamic_cast<SageMachine *>( ai->ra3RootMachine() );
				if( sage != nullptr && sage->isNative( 1007 ) && !( GGC_LOGIC_ENV("GGC_RA3_RALLY1007_OLD") && GGC_LOGIC_ENV("GGC_RA3_RALLY1007_OLD")[0] == '1' ) )
				{
					// (E13 11-21, e13sm14diag) its parked start first (JetAIUpdate::getProducerLocation: ALLOW_AIR_LOCO off,
					// TAXIING), as its first update would do it after 1002 chose the air set (the take-off then never ends:
					// the taxi locomotor has no RA3TakeOffAndLandingSpeed)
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
		// OpenCNC (rules 4, T38-14 / AIR3-1; IDA round 38 R38-18 and round 35 R35-33, E1: the exit 74C0A0 -> 762F20 -> command
		// 61, source 2, the airfield -> 796E70 -> setState(54); the original's t38k, E3: 1398 / 1401, made with no rally point,
		// go 0 -> 16 -> 54 as they are made, 1020 -> 1019 -> 1013 -> 1010 (both points on the pad) -> 1014, 1011 the next
		// frame, and stay in 54 parked) an aircraft made at a Red Alert 3 airfield (RA3Bones, FS_AIRFIELD: not the carrier,
		// whose drones go straight to their attack) with no rally point enters its airfield as it is made: 796E70's branch for
		// the jets (vt+0x1CC: JetAIUpdate::ra3EnterAtExit, doLandingCommand -> RETURNING_FOR_LANDING, the native 54
		// UnitAIReturnForLandingState; not through aiDoCommand, whose Generals rule ignores an enter of the airfield it is
		// parked at), its parked start taken first (as SM-14's 1007 above), so that its first sortie leaves 54 and lets its
		// pad go as the later ones do (7F38B0, GGC_RA3_PAD_KEPT_OLD). STAND-IN: the original's 0 -> 16 before 54 in that frame
		// is not made (16's take-off is put off by 54 there: the same end), nor command 61 kept in the AI's command slots
		// (787500); its machine not gone on (no pad of its own there): the exit path as before. GGC_RA3_EXIT_CMD61_OLD=1: the
		// exit path to its pad (7, then 0), as before
		Bool enteredAirfield = FALSE;
		if( !movedToRallyPoint && ju != nullptr && !newObj->isKindOf( KINDOF_PRODUCED_AT_HELIPAD ) &&
			getParkingPlaceBehaviorModuleData()->m_ra3Bones && getObject()->isKindOf( KINDOF_FS_AIRFIELD ) &&
			Pathfinder::ra3Rules4Game() &&
			!( GGC_LOGIC_ENV("GGC_RA3_EXIT_CMD61_OLD") && GGC_LOGIC_ENV("GGC_RA3_EXIT_CMD61_OLD")[0] == '1' ) )
		{
			ju->ra3TakeProducerLocation();
			enteredAirfield = ju->ra3EnterAtExit( getObject() );
		}
		if( !movedToRallyPoint && !enteredAirfield )
		{
			if( !newObj->isKindOf( KINDOF_PRODUCED_AT_HELIPAD ) )
			{
				std::vector<Coord3D> exitPath;
				exitPath.push_back(ppinfo.parkingSpace);
				ai->aiFollowExitProductionPath( &exitPath, getObject(), CMD_FROM_AI );
			}
			else
			{
				// OpenCNC (Red Alert 3, IDA round 9, 9.2.2 + Route 1 Batch R1-3: 0x74C0A0 lines 1309-1327, E1 + E2)
				// LEAVE_PARKING_ON_BUILD_COMPLETE (KindOf bit 267: Cryocopter, Twinblade, Kirov) leaves for local offset
				// (m_ra3QueueDistance, 0, 0) transformed by 0x7E2BD0 (*getObject()->getTransformMatrix()).
				const Bool heliExitOld = GGC_LOGIC_ENV("GGC_RA3_HELI_EXIT_OLD") && GGC_LOGIC_ENV("GGC_RA3_HELI_EXIT_OLD")[0] == '1';
				const Bool ra3HelipadExitExact = TheGlobalData != nullptr && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() &&
					!(GGC_LOGIC_ENV("GGC_RA3_PARKING_HELIPAD_EXIT_OLD") && GGC_LOGIC_ENV("GGC_RA3_PARKING_HELIPAD_EXIT_OLD")[0] == '1');
				const Bool leaveOnComplete = !ra3HelipadExitExact ||
					(rauGunshipFsmOn() && newObj->getTemplate()->hasRA3KindOfBit(300)) ||
					!newObj->getTemplate()->hasRA3KindOf() ||
					newObj->getTemplate()->hasRA3KindOfBit(267);
				if( TheGlobalData->m_ra3Only && !heliExitOld && leaveOnComplete )
				{
					const Real queueDist = ra3HelipadExitExact
						? getParkingPlaceBehaviorModuleData()->m_ra3QueueDistance : 100.0f;
					Vector3 ahead( queueDist, 0.0f, 0.0f ), world;
					getObject()->getTransformMatrix()->Transform_Vector( *getObject()->getTransformMatrix(), ahead, &world );
					Coord3D dest;
					dest.set( world.X, world.Y, ra3HelipadExitExact ? world.Z : TheTerrainLogic->getGroundHeight( world.X, world.Y ) );
					ai->aiMoveToPosition( &dest, CMD_FROM_AI );
				}
				else
				// Lorenzen sez: aiMoveToPosition has an added benefit.
				// It invokes the pathfinder to find a vacant destination.
	      ai->aiMoveToPosition( &ppinfo.parkingSpace, CMD_FROM_AI );
			}
		}
	}
}

//-------------------------------------------------------------------------------------------------
void ParkingPlaceBehavior::unreserveDoorForExit( ExitDoorType exitDoor )
{
	if (exitDoor != DOOR_NONE_NEEDED)
	{
		for (std::vector<ParkingPlaceInfo>::iterator it = m_spaces.begin(); it != m_spaces.end(); ++it)
		{
			if (it->m_door == exitDoor)
			{
				//DEBUG_ASSERTCRASH(it->m_reservedForExit, ("ParkingPlaceBehavior::unreserveDoorForExit: door %d was not reserved",exitDoor));
				it->m_objectInSpace = INVALID_ID;
				it->m_reservedForExit = false;
				return;
			}
		}

		DEBUG_CRASH(("ParkingPlaceBehavior::unreserveDoorForExit: door %d was not found",exitDoor));
	}
}

//-------------------------------------------------------------------------------------------------
void ParkingPlaceBehavior::setRallyPoint( const Coord3D *pos )
{
	m_heliRallyPointExists = TRUE;
	m_heliRallyPoint.set( *pos );
	// nothing
}

//-------------------------------------------------------------------------------------------------
const Coord3D* ParkingPlaceBehavior::getRallyPoint() const
{
	if( m_heliRallyPointExists )
	{
		return &m_heliRallyPoint;
	}
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
//We only use this for the helipad -- therefore the exit position is the helipad creation point.
//-------------------------------------------------------------------------------------------------
Bool ParkingPlaceBehavior::getExitPosition( Coord3D& exitPosition ) const
{
	Matrix3D mtx;
	return getObject()->getSingleLogicalBonePosition(helipadBone(), &exitPosition, &mtx );
}

//-------------------------------------------------------------------------------------------------
Bool ParkingPlaceBehavior::getNaturalRallyPoint( Coord3D& rallyPoint, Bool offset ) const
{
	Matrix3D mtx;
	return getObject()->getSingleLogicalBonePosition(helipadBone(), &rallyPoint, &mtx );
}

// ------------------------------------------------------------------------------------------------
/** CRC */
// ------------------------------------------------------------------------------------------------
void ParkingPlaceBehavior::crc( Xfer *xfer )
{

	// extend base class
	UpdateModule::crc( xfer );

}

// ------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
// ------------------------------------------------------------------------------------------------
void ParkingPlaceBehavior::xfer( Xfer *xfer )
{
	Int i;

	// version
	const XferVersion currentVersion = 4;	// OpenCNC (rules 4, PD-2): 4, the landing queue
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	// extend base class
	UpdateModule::xfer( xfer );

	if( xfer->getXferMode() == XFER_LOAD )
	{
		// first, build our info, so it won't be overwritten later.
		buildInfo();
	}

	// spaces info count and data
	UnsignedByte spacesCount = m_spaces.size();
	xfer->xferUnsignedByte( &spacesCount );
	if( xfer->getXferMode() == XFER_SAVE )
	{

		// save all elements
		std::vector< ParkingPlaceInfo >::iterator it;
		for( it = m_spaces.begin(); it != m_spaces.end(); ++it )
		{

			// object in this space
			xfer->xferObjectID( &((*it).m_objectInSpace) );

			// reserved for exit
			xfer->xferBool( &((*it).m_reservedForExit) );

		}

	}
	else if( xfer->getXferMode() == XFER_LOAD )
	{
		ObjectID objectID;
		Bool reservedForExit;

		// read all elements
		std::vector< ParkingPlaceInfo >::iterator it;
		it = m_spaces.begin();
		for( i = 0; i < spacesCount; ++i )
		{

			// read object id
			xfer->xferObjectID( &objectID );

			// read reserved flag
			xfer->xferBool( &reservedForExit );

			// store in vector if the vector does indeed still have room for this entry
			if( it != m_spaces.end() )
			{

				(*it).m_objectInSpace = objectID;
				(*it).m_reservedForExit = reservedForExit;
				++it;

			}

		}

	}

	// runways could and info
	UnsignedByte runwaysCount = m_runways.size();
	xfer->xferUnsignedByte( &runwaysCount );
	if( xfer->getXferMode() == XFER_SAVE )
	{

		// save all elements
		std::vector< RunwayInfo >::iterator it;
		for( it = m_runways.begin(); it != m_runways.end(); ++it )
		{

			// save object ID
			xfer->xferObjectID( &((*it).m_inUseBy) );
			xfer->xferObjectID( &((*it).m_nextInLineForTakeoff) );
			xfer->xferBool( &((*it).m_wasInLine) );

		}

	}
	else if( xfer->getXferMode() == XFER_LOAD )
	{
		// read all elements
		std::vector< RunwayInfo >::iterator it;
		it = m_runways.begin();
		for( i = 0; i < runwaysCount; ++i )
		{

			ObjectID inUseBy;
			ObjectID nextInLineForTakeoff;
			Bool wasInLine;

			// read object ID
			xfer->xferObjectID( &inUseBy );
			xfer->xferObjectID( &nextInLineForTakeoff );
			xfer->xferBool( &wasInLine );

			// store in vector if the vector does indeed still have room for this entry
			if( it != m_runways.end() )
			{

				(*it).m_inUseBy = inUseBy;
				(*it).m_nextInLineForTakeoff = nextInLineForTakeoff;
				(*it).m_wasInLine = wasInLine;
				++it;

			}

		}

	}

	// healees
	UnsignedByte healCount = m_healing.size();
	xfer->xferUnsignedByte( &healCount );
	if( xfer->getXferMode() == XFER_SAVE )
	{

		// save all elements
		std::list< HealingInfo >::iterator it;
		for( it = m_healing.begin(); it != m_healing.end(); ++it )
		{

			// save object ID
			xfer->xferObjectID( &((*it).m_gettingHealedID) );
			xfer->xferUnsignedInt( &((*it).m_healStartFrame) );

		}

	}
	else if( xfer->getXferMode() == XFER_LOAD )
	{
		// read all elements
		m_healing.clear();
		for( i = 0; i < healCount; ++i )
		{
			HealingInfo info;

			// read object ID
			xfer->xferObjectID( &info.m_gettingHealedID );
			xfer->xferUnsignedInt( &info.m_healStartFrame );
			m_healing.push_back(info);

		}

	}

	if (version >= 2)
	{
		xfer->xferCoord3D(&m_heliRallyPoint);
		xfer->xferBool(&m_heliRallyPointExists);
	}

	if (version >= 3)
	{
		xfer->xferUnsignedInt(&m_nextHealFrame);
	}
	else
	{
		// old file .. just wake it up right away, and it will fall into the correct pattern
		if (xfer->getXferMode() == XFER_LOAD)
		{
			m_nextHealFrame = 0;
		}
	}

	// OpenCNC (rules 4, PD-2) the landing queue (empty in an older file)
	if (version >= 4)
	{
		UnsignedShort queued = (UnsignedShort)m_ra3LandingQueue.size();
		xfer->xferUnsignedShort( &queued );
		if( xfer->getXferMode() == XFER_LOAD )
			m_ra3LandingQueue.assign( queued, INVALID_ID );
		for( UnsignedShort n = 0; n < queued; ++n )
			xfer->xferObjectID( &m_ra3LandingQueue[n] );
	}
	else if( xfer->getXferMode() == XFER_LOAD )
	{
		m_ra3LandingQueue.clear();
	}

}

// ------------------------------------------------------------------------------------------------
/** Load post process */
// ------------------------------------------------------------------------------------------------
void ParkingPlaceBehavior::loadPostProcess()
{

	// extend base class
	UpdateModule::loadPostProcess();

	// no, this is bad.. it is NOT SAFE to call setWakeFrame from the xfer system. crap. (srj)
	// make sure we are awake... old save games let us sleep
	//setWakeFrame(getObject(), UPDATE_SLEEP_NONE);

}
