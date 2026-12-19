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

// FILE: OCLSpecialPower.cpp //////////////////////////////////////////////////////////////////////
// Author: Colin Day, April 2002
// Desc:   Special powers that are driven by object creation lists
///////////////////////////////////////////////////////////////////////////////////////////////////

// USER INCLUDES //////////////////////////////////////////////////////////////////////////////////
#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/Player.h"
#include "Common/RandomValue.h"
#include "Common/ThingFactory.h"
#include "Common/Xfer.h"
#include "GameLogic/Object.h"
#include "GameLogic/ObjectCreationList.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Module/OCLSpecialPower.h"
#include "GameLogic/Module/RA3PlayerPowers.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"	// OpenCNC (rules 4, E150 12-05, the OCL package 2 6B) InvalidTargetsDeathUpdate
#include "Common/GlobalData.h"	// (rules 4, E133 12-01: the path line)
#include "Common/LogicSwitch.h"	// OpenCNC (rules 4, E270 12-16, PP_SECONDARY) GGC_LOGIC_ENV
#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/GameLogic.h"
#include <cstdio>

#include <algorithm>
#include <cmath>
#include "WWMath/DetMath.h"	// OpenCNC (M1): the logic's transcendental functions

///////////////////////////////////////////////////////////////////////////////////////////////////
// MODULE DATA ////////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////


enum
{
	CREATE_ABOVE_LOCATION_HEIGHT = 300,
	MAX_ADJUST_RADIUS = 500
};

/// OpenCNC (rules 4, E133 12-01) the path line's power at P2 from ra3DoSpecialPowerAtPoints (not one place's: no line printed)
static Bool s_ra3AtPoints = FALSE;

enum
{
	RA3_PATH_CELL_SEARCH = 5    ///< (E133, STAND-IN for 68E310) how many rings of 20-unit cells ra3SnapToPathCell looks out
};

static const char* const TheOCLCreateLocTypeNames[] =
{
	"CREATE_AT_EDGE_NEAR_SOURCE",
	"CREATE_AT_EDGE_NEAR_TARGET",
	"CREATE_AT_LOCATION",
	"USE_OWNER_OBJECT",
	"CREATE_ABOVE_LOCATION",
	"CREATE_AT_EDGE_FARTHEST_FROM_TARGET",
	"RA3_CREATE_AT_EDGE_ALONG_PATH_LINE",
	nullptr
};
static_assert(ARRAY_SIZE(TheOCLCreateLocTypeNames) == OCL_CREATE_LOC_COUNT + 1, "Incorrect array size");

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
OCLSpecialPowerModuleData::OCLSpecialPowerModuleData()
{
	m_defaultOCL = nullptr;
	m_ra3DestinationOCL = nullptr;
	m_upgradeOCL.clear();
	m_createLoc = CREATE_AT_EDGE_NEAR_SOURCE;
	m_isOCLAdjustPositionToPassable = FALSE;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
static void parseOCLUpgradePair( INI* ini, void * /*instance*/, void *store, const void* /*userData*/ )
{
	OCLSpecialPowerModuleData::Upgrades up;

	INI::parseScience(ini, nullptr, &up.m_science, nullptr);
	INI::parseObjectCreationList(ini, nullptr, &up.m_ocl, nullptr);

	std::vector<OCLSpecialPowerModuleData::Upgrades>* s = (std::vector<OCLSpecialPowerModuleData::Upgrades>*)store;
	s->push_back(up);
}

//-------------------------------------------------------------------------------------------------
/// OpenCNC (rules 4, E270 12-16, PP_SECONDARY) RA3NearestSecondary: the rest of the line is the filter (the importer's objectFilter)
static void parseRA3NearestSecondary( INI* ini, void * /*instance*/, void *store, const void* /*userData*/ )
{
	static_cast<WeaponObjectFilter *>( store )->parse( ini );
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
/* static */ void OCLSpecialPowerModuleData::buildFieldParse(MultiIniFieldParse& p)
{
	SpecialPowerModuleData::buildFieldParse( p );

	static const FieldParse dataFieldParse[] =
	{
		{ "UpgradeOCL", parseOCLUpgradePair, nullptr, offsetof( OCLSpecialPowerModuleData, m_upgradeOCL ) },
		{ "OCL", INI::parseObjectCreationList, nullptr, offsetof( OCLSpecialPowerModuleData, m_defaultOCL ) },
		{ "CreateLocation", INI::parseIndexList, TheOCLCreateLocTypeNames, offsetof( OCLSpecialPowerModuleData, m_createLoc ) },
		{ "ReferenceObject", INI::parseAsciiString, nullptr, offsetof( OCLSpecialPowerModuleData, m_referenceThingName ) },
		{ "OCLAdjustPositionToPassable", INI::parseBool, nullptr, offsetof( OCLSpecialPowerModuleData, m_isOCLAdjustPositionToPassable ) },
		{ "RA3DestinationOCL", INI::parseObjectCreationList, nullptr, offsetof( OCLSpecialPowerModuleData, m_ra3DestinationOCL ) },
		// OpenCNC (rules 4, E270 12-16, PP_SECONDARY: R52B-3) the importer's two lines for 7C8BB0's case 14
		{ "RA3CreateLocationOffset", INI::parseReal, nullptr, offsetof( OCLSpecialPowerModuleData, m_ra3CreateOffset ) },
		{ "RA3NearestSecondary", parseRA3NearestSecondary, nullptr, offsetof( OCLSpecialPowerModuleData, m_ra3NearestSecondary ) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);

}

///////////////////////////////////////////////////////////////////////////////////////////////////
// MODULE /////////////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
OCLSpecialPower::OCLSpecialPower( Thing *thing, const ModuleData *moduleData )
							 : SpecialPowerModule( thing, moduleData )
{

}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
const ObjectCreationList* OCLSpecialPower::findOCL() const
{
	const OCLSpecialPowerModuleData* d = getOCLSpecialPowerModuleData();
	const Player* controller = getObject()->getControllingPlayer();
	if (controller != nullptr)
	{
		for (std::vector<OCLSpecialPowerModuleData::Upgrades>::const_iterator it = d->m_upgradeOCL.begin();
					it != d->m_upgradeOCL.end();
					++it)
		{
			if (controller->hasScience(it->m_science))
				return it->m_ocl;
		}
	}
	return d->m_defaultOCL;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
OCLSpecialPower::~OCLSpecialPower()
{

}

//-------------------------------------------------------------------------------------------------
/** Execute the power */
//-------------------------------------------------------------------------------------------------
void OCLSpecialPower::doSpecialPowerAtLocation( const Coord3D *loc, Real angle, UnsignedInt commandOptions )
{
	if (getObject()->isDisabled())
		return;
	// (OpenCNC, Red Alert 3, R11.2 (7): its conditions; the base class's refusal would not stop what follows here)
	if (!ra3ConditionsAllow( nullptr ))
		return;

	// sanity
	if( loc == nullptr )
		return;

	// get the module data
	const OCLSpecialPowerModuleData *modData = getOCLSpecialPowerModuleData();

	Coord3D targetCoord = *loc;

	if( modData->m_isOCLAdjustPositionToPassable )
	{
		FindPositionOptions fpOptions;
		fpOptions.flags = FPF_CLEAR_CELLS_ONLY;
		fpOptions.maxRadius = MAX_ADJUST_RADIUS;
		if ( ! ThePartitionManager->findPositionAround(&targetCoord, &fpOptions, &targetCoord) )
    {
    	// if findPosition() fails, then don't monkey with target Coord!
    	targetCoord = *loc;
    }


	}

	// call the base class action cause we are *EXTENDING* functionality
	SpecialPowerModule::doSpecialPowerAtLocation( &targetCoord, angle, commandOptions );

#if RETAIL_COMPATIBLE_CRC
	// TheSuperHackers @info we need to leave early if we are in the MissileLauncherBuildingUpdate crash fix codepath
	if (m_availableOnFrame == 0xFFFFFFFF)
		return;
#endif

	// OpenCNC (rules 4, E150 12-05, the OCL package 2 6B) the ids its OCL gives out from here (784940 hears each object made)
	const ObjectID ra3First = TheGameLogic->getObjectIDCounter();
	const ObjectCreationList* ocl = findOCL();

	// at what point will the "deliverer" come in
	Coord3D creationCoord;
	switch (modData->m_createLoc)
	{
		case CREATE_AT_EDGE_NEAR_SOURCE:
			creationCoord = TheTerrainLogic->findClosestEdgePoint( getObject()->getPosition() );
			ObjectCreationList::create( ocl, getObject(), &creationCoord, &targetCoord, angle );
			break;
		case CREATE_AT_EDGE_NEAR_TARGET:
			creationCoord = TheTerrainLogic->findClosestEdgePoint(&targetCoord);
			ObjectCreationList::create( ocl, getObject(), &creationCoord, &targetCoord, angle );
			break;
		case CREATE_AT_EDGE_FARTHEST_FROM_TARGET:
			creationCoord = TheTerrainLogic->findFarthestEdgePoint(&targetCoord);
			creationCoord.z += CREATE_ABOVE_LOCATION_HEIGHT;
			ObjectCreationList::create( ocl, getObject(), &creationCoord, &targetCoord, angle );
			break;
		case CREATE_AT_LOCATION:
			// this is the case where the special power stuff originates at the location of the mouse click
			// OpenCNC (rules 4, E270 12-16, the fifth cycle's no. 6 PP_SECONDARY: R52-26 = R52B-3; 7C8BB0 case 14, E2) the importer's
			// CREATE_AT_OFFSET_FROM_TARGET_ALONG_SECONDARY_OBJECT_VECTOR_AND_MOVE_TO_TARGET (RA3CreateLocationOffset: the Final Squadron's
			// three): its OCL from the offset start (ra3OffsetStart) to the target, position 1 the start, position 2 the target.
			// GGC_RA3_PP_SECONDARY_OLD=1: at the target, as before (the squad finds its own start, 1500 behind)
			if( ra3OffsetStart( targetCoord, &creationCoord ) )
			{
				RA3StrafeAreaUpdate::s_ra3SecondaryMade = TRUE;
				ObjectCreationList::create( ocl, getObject(), &creationCoord, &targetCoord, angle );
				RA3StrafeAreaUpdate::s_ra3SecondaryMade = FALSE;
				break;
			}
			creationCoord = targetCoord;
			ObjectCreationList::create( ocl, getObject(), &creationCoord, &targetCoord, angle );
			break;
		case USE_OWNER_OBJECT:
			creationCoord.set( targetCoord );
			ObjectCreationList::create( ocl, getObject(), &creationCoord, &targetCoord, angle, false );
			break;
		case CREATE_ABOVE_LOCATION:
			// this is the case where the special power stuff originates above the location of the mouse click
			creationCoord = targetCoord;
			creationCoord.z += CREATE_ABOVE_LOCATION_HEIGHT;
			ObjectCreationList::create( ocl, getObject(), &creationCoord, &targetCoord, angle );
			break;
		case RA3_CREATE_AT_EDGE_ALONG_PATH_LINE:
		{
			// OpenCNC (rules 4, E133 12-01, BTN-2's logic half: r44_result_A-cont 8.3; 7C8BB0's switch has no case 10, E1;
			// GGC_RA3_SWEEP_PATHLINE_OLD) a place alone (a command at one place) makes nothing: the recharge and the DestinationOCL
			// only, as the original's; the sweep is made from two places (ra3DoSpecialPowerAtPoints)
			if( ra3PathLineOn() && !s_ra3FromAI )
			{
				if( !s_ra3AtPoints )
					fprintf( stderr, "[ra3power] frame %u: %s: path-line power with one point: nothing made (the original's 7C8BB0 has no case 10)\n",
							 TheGameLogic != nullptr ? TheGameLogic->getFrame() : 0u, getPowerName().str() );
				break;
			}
			// (rules 4, E133 12-01, SWP12; a STAND-IN till the AI sends two places: then take this out) the AI player's at one place
			// (RA3Orders, s_ra3FromAI): made as before (the original's AI sends two, 899060 / 8A5670 562, and the sweep is made)
			if( ra3PathLineOn() )
				fprintf( stderr, "[ra3power] frame %u: %s: path-line power with one point from the AI: made as before (STAND-IN till the AI sends two places, SWP12)\n",
						 TheGameLogic != nullptr ? TheGameLogic->getFrame() : 0u, getPowerName().str() );
			// OpenCNC (Red Alert 3, R6.7 (5)): the Surveillance Sweep comes from the map's edge, along the line through the
			// target the power goes (its angle; else from the user to the target)
			Real dirX = 1, dirY = 0;
			if (angle != INVALID_ANGLE)
			{
				dirX = DETMATH_cosf(angle);
				dirY = DETMATH_sinf(angle);
			}
			else
			{
				const Real dx = targetCoord.x - getObject()->getPosition()->x, dy = targetCoord.y - getObject()->getPosition()->y;
				const Real len = sqrtf(dx * dx + dy * dy);
				if (len > 1.0f)
				{
					dirX = dx / len;
					dirY = dy / len;
				}
			}
			Region3D ext;
			TheTerrainLogic->getExtent(&ext);
			// back from the target along the line till the edge: the nearest crossing
			Real back = 1e9f;
			if (dirX > 0.001f) back = std::min(back, (targetCoord.x - ext.lo.x) / dirX);
			if (dirX < -0.001f) back = std::min(back, (targetCoord.x - ext.hi.x) / dirX);
			if (dirY > 0.001f) back = std::min(back, (targetCoord.y - ext.lo.y) / dirY);
			if (dirY < -0.001f) back = std::min(back, (targetCoord.y - ext.hi.y) / dirY);
			if (back > 1e8f || back < 0)
				back = 0;
			creationCoord.x = targetCoord.x - dirX * back;
			creationCoord.y = targetCoord.y - dirY * back;
			creationCoord.z = TheTerrainLogic->getGroundHeight(creationCoord.x, creationCoord.y);
			ObjectCreationList::create( ocl, getObject(), &creationCoord, &targetCoord, angle );
			break;
		}
	}

	// OpenCNC (rules 4, E150 12-05, the OCL package 2 6B; R45A-13: 784940 -> 770720, E1) each object its OCL made (784940 hears them;
	// ours, STAND-IN: the ids given out meanwhile), kept for its DestinationOCL. GGC_RA3_PP_BEACONDEATH_OLD=1: not
	std::vector<ObjectID> ra3Made;
	// OpenCNC (rules 4, E154 12-06, the package 10D: BHR-11; R45A-13: 784940 -> 771310, E1) each also goes to its owner's OCLMonitorUpdate
	// (watched, or destroyed while another one is: Natasha's bombing run). GGC_RA3_OCLMONITOR_OLD=1: not
	if( RA3WeaponStatuses::ra3BeaconDeathOn() || RA3WeaponStatuses::ra3MonitorOn() )
		for( ObjectID id = ra3First; id < TheGameLogic->getObjectIDCounter(); id = (ObjectID)( (Int)id + 1 ) )
			if( Object *made = TheGameLogic->findObjectByID( id ) )
			{
				ra3Made.push_back( id );
				RA3WeaponStatuses::ra3MonitorTake( getObject(), made );
			}
	const ObjectID ra3DestFirst = TheGameLogic->getObjectIDCounter();
	// OpenCNC (Red Alert 3, R6.7): DestinationOCL, always at the target (the beacon where the protocol strikes)
	if( modData->m_ra3DestinationOCL )
		ObjectCreationList::create( modData->m_ra3DestinationOCL, getObject(), &targetCoord, &targetCoord, angle );
	// OpenCNC (rules 4, E150 12-05, the OCL package 2 6B; 784940 -> 770720, E1) its DestinationOCL's objects with an InvalidTargetsDeathUpdate
	// get the ids its OCL made (the Desolator airstrike's beacon: its bomber). GGC_RA3_PP_BEACONDEATH_OLD=1: not
	if( RA3WeaponStatuses::ra3BeaconDeathOn() )
		for( ObjectID id = ra3DestFirst; id < TheGameLogic->getObjectIDCounter(); id = (ObjectID)( (Int)id + 1 ) )
			if( Object *made = TheGameLogic->findObjectByID( id ) )
				RA3WeaponStatuses::ra3BeaconTake( made, ra3Made );
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E133 12-01, BTN-2's logic half / R44A-15: r44_result_A-cont 8.3, r44_result_A 5-(b); 709EB0 / 85BC70 /
	5C61A0 / 6940E0 / 6FDF40 E1 + E2, t24 part S E3; GGC_RA3_SWEEP_PATHLINE_OLD) the power at more places than one (the original's
	562 -> +0x3C). CreateLocation not RA3_CREATE_AT_EDGE_ALONG_PATH_LINE: each place in turn (709EB0's other branch: +0x34 at
	each). The path line: its first two places P1, P2 (the count not looked at; fewer than two: nothing, STAND-IN: the original
	reads on past the list): the start where the line from P1 away from P2 leaves the playable area (85BC70(a = P2, b = P1); P1
	not strictly inside: nothing made, no recharge, the power still ready: 6D4B00 clears its "going" byte), put on the original's
	20-unit cell (6940E0); the OCL made there to P2 first (6FDF40(owner, start, P2, 0): its objects' draws first), then the power
	at P2 (+0x34 = 7C8BB0: the recharge, no case 10: nothing more made, the DestinationOCL at P2). The OCL is made before the
	disabled / conditions checks doSpecialPowerAtLocation makes (as 709EB0, which asks neither) */
// ------------------------------------------------------------------------------------------------
void OCLSpecialPower::ra3DoSpecialPowerAtPoints( const Coord3D *points, Int count, UnsignedInt commandOptions )
{
	const OCLSpecialPowerModuleData *modData = getOCLSpecialPowerModuleData();
	if( modData->m_createLoc != RA3_CREATE_AT_EDGE_ALONG_PATH_LINE || !ra3PathLineOn() )
	{
		SpecialPowerModule::ra3DoSpecialPowerAtPoints( points, count, commandOptions );
		return;
	}
	if( points == nullptr || count < 2 )
		return;
	const UnsignedInt frame = TheGameLogic != nullptr ? TheGameLogic->getFrame() : 0u;
	Coord3D start;
	if( !RA3StrafeAreaUpdate::ra3ClipRayToPlayable( &start, points[1], points[0] ) )
	{
		fprintf( stderr, "[ra3power] frame %u: %s: the path line's first point %.2f %.2f not strictly inside the playable area: nothing made, not charged (85BC70 / 6D4B00)\n",
				 frame, getPowerName().str(), points[0].x, points[0].y );
		return;
	}
	const Coord3D edge = start;
	ra3SnapToPathCell( &start );
	static const Bool tell = getenv( "GGC_RA3_CMD_LOG" ) != nullptr && getenv( "GGC_RA3_CMD_LOG" )[0] == '1';
	if( tell )
		fprintf( stderr, "[ra3power] frame %u: %s: path line %.2f %.2f -> %.2f %.2f: the edge %.2f %.2f, the start %.2f %.2f %.2f\n",
				 frame, getPowerName().str(), points[0].x, points[0].y, points[1].x, points[1].y, edge.x, edge.y, start.x, start.y, start.z );
	// (its objects sent with their RA3StrafeAreaUpdate get their way out's end: RA3StrafeAreaUpdate::s_ra3PathLineMade)
	RA3StrafeAreaUpdate::s_ra3PathLineMade = TRUE;
	if( const ObjectCreationList *ocl = findOCL() )
		ObjectCreationList::create( ocl, getObject(), &start, &points[1], INVALID_ANGLE );
	RA3StrafeAreaUpdate::s_ra3PathLineMade = FALSE;
	s_ra3AtPoints = TRUE;
	doSpecialPowerAtLocation( &points[1], INVALID_ANGLE, commandOptions );
	s_ra3AtPoints = FALSE;
}

// ------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E133 12-01; 6940E0, E1 + E2: r44_result_A-cont 8.5) a place put on the original's pathfinding cell of 20:
	the cell (trunc(x * 0.05f), trunc(y * 0.05f)); off the grid (a negative cell, or no ground cell of ours there): left as it
	is; a cell not to be walked (the original: +0xC with 0x40000, or its low 4 bits 1 / 2 / 4 / 5; ours, STAND-IN: our ground
	cell at the point water / cliff / obstacle / impassable bridge, as Generals' numbers) -> the nearest that is (68E310, E0;
	ours, STAND-IN: rings of cells round it, RA3_PATH_CELL_SEARCH out, the first found in the ring's order; none: the cell
	itself); then (cell x * 20 + 2, cell y * 20 + 2, the ground there) ([BE6630] 20.0, [BE6180] 2.0, E2). Our pathfinding
	cells are 10: this point alone goes by 20 */
// ------------------------------------------------------------------------------------------------
static Bool ra3ChronoOclSnapOn()
{
	const char *old = GGC_LOGIC_ENV( "GGC_RA3_CHRONO_OCL_SNAP_OLD" );
	return TheGlobalData != nullptr && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !( old != nullptr && old[0] == '1' );
}

void OCLSpecialPower::ra3SnapToPathCell( Coord3D *p )
{
	if( p == nullptr || TheAI == nullptr || TheAI->pathfinder() == nullptr || TheTerrainLogic == nullptr )
		return;
	Int cx = (Int)( p->x * 0.05f ), cy = (Int)( p->y * 0.05f );
	auto cellOf = []( Int x, Int y ) -> PathfindCell *
	{
		if( x < 0 || y < 0 )
			return nullptr;
		Coord3D c;
		c.set( x * 20.0f + 2.0f, y * 20.0f + 2.0f, 0.0f );
		return TheAI->pathfinder()->getCell( LAYER_GROUND, &c );
	};
	auto blocked = []( const PathfindCell *c ) -> Bool
	{
		const Int t = (Int)c->getType();
		return t == PathfindCell::CELL_WATER || t == PathfindCell::CELL_CLIFF || t == PathfindCell::CELL_OBSTACLE ||
			   t == PathfindCell::CELL_BRIDGE_IMPASSABLE;
	};
	const PathfindCell *here = cellOf( cx, cy );
	if( here == nullptr )
		return;
	if( blocked( here ) )
	{
		// OpenCNC (rules 4, Route 1 R1-1 CHRONO_OCL_SNAP: 0x6940E0 -> 0x692F00 -> 0x68E310 uses the 400-cell spiral lap min-d^2 search;
		// if all 400 cells are unwalkable, 0x68E310 returns 0 and 0x6940E0 leaves *p untouched; =1: 5-ring box scan as before, E1 + E2)
		if( ra3ChronoOclSnapOn() )
		{
			static const Int dirX[4] = { 1, 0, -1, 0 };
			static const Int dirY[4] = { 0, 1, 0, -1 };
			Int budget = 400, dx = 0, dy = 0, best = 0, bestX = cx, bestY = cy;
			for( Int s = 1; best == 0 && budget > 0; s += 2 )
			{
				budget -= 2 + 4 * s;
				for( Int run = 0; run < 4; ++run )
				{
					const Int len = run < 2 ? s : s + 1;
					for( Int k = 0; k < len; ++k )
					{
						dx += dirX[run];
						dy += dirY[run];
						const Int d2 = dx * dx + dy * dy;
						if( best == 0 || d2 < best )
						{
							const PathfindCell *c = cellOf( cx + dx, cy + dy );
							if( c != nullptr && !blocked( c ) )
							{
								best = d2;
								bestX = cx + dx;
								bestY = cy + dy;
							}
						}
					}
				}
			}
			if( best != 0 )
			{
				cx = bestX;
				cy = bestY;
			}
		}
		else
		{
			Bool found = FALSE;
			for( Int r = 1; r <= RA3_PATH_CELL_SEARCH && !found; ++r )
				for( Int dy = -r; dy <= r && !found; ++dy )
					for( Int dx = -r; dx <= r && !found; ++dx )
					{
						if( dx != -r && dx != r && dy != -r && dy != r )
							continue;
						const PathfindCell *c = cellOf( cx + dx, cy + dy );
						if( c != nullptr && !blocked( c ) )
						{
							cx += dx;
							cy += dy;
							found = TRUE;
						}
					}
		}
	}
	p->x = cx * 20.0f + 2.0f;
	p->y = cy * 20.0f + 2.0f;
	p->z = TheTerrainLogic->getGroundHeight( p->x, p->y );
}

// ------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E270 12-16, the fifth cycle's no. 6 PP_SECONDARY: R52-26 = R52B-3, r52_result_B 1-1) see the header */
// ------------------------------------------------------------------------------------------------
Bool OCLSpecialPower::ra3SecondaryOn()
{
	const char *old = GGC_LOGIC_ENV( "GGC_RA3_PP_SECONDARY_OLD" );
	return TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !( old != nullptr && old[0] == '1' );
}

// ------------------------------------------------------------------------------------------------
/** (E270 12-16, PP_SECONDARY: 6940E0, E2 + E1 (68E310's laps as 68D810's, r52_result_B 1-1 (3)); t51e fs-2's (47, 58) -> (48, 58), R52B-5,
	E3 by the command list) a start put on the original's pathfinding cell of 20: the cell (trunc(x * 0.05f), trunc(y * 0.05f)); off
	the grid: left as it is; a cell not to be walked -> the nearest that is: the laps round it (+x s, +y s, -x s + 1, -y s + 1 steps,
	s = 1, 3, 5 ...: the first step +x; the nearest of a whole lap, the first of equals); then (20 X + 2, 20 Y + 2, the ground there).
	STAND-IN: "not to be walked" is ours (one of our four ground cells in it water / cliff / obstacle / an impassable bridge; the
	original's +0xC with 0x40000 or its low 4 bits 1 / 2 / 4 / 5); 400 cells looked at, none: the cell itself (E0).
	ra3SnapToPathCell (E133, the Surveillance Sweep's) keeps its own rings: not changed here */
// ------------------------------------------------------------------------------------------------
static void ra3SnapStartCell( Coord3D *p )
{
	if( p == nullptr || TheAI == nullptr || TheAI->pathfinder() == nullptr || TheTerrainLogic == nullptr )
		return;
	const Int cx = (Int)( p->x * 0.05f ), cy = (Int)( p->y * 0.05f );
	// -1: off the grid; 0: to be walked; 1: not
	auto state = []( Int x, Int y ) -> Int
	{
		if( x < 0 || y < 0 )
			return -1;
		Int barred = 0;
		for( Int k = 0; k < 4; ++k )
		{
			Coord3D c;
			c.set( x * 20.0f + ( ( k & 1 ) != 0 ? 15.0f : 5.0f ), y * 20.0f + ( ( k & 2 ) != 0 ? 15.0f : 5.0f ), 0.0f );
			const PathfindCell *cell = TheAI->pathfinder()->getCell( LAYER_GROUND, &c );
			if( cell == nullptr )
				return -1;
			const Int t = (Int)cell->getType();
			if( t == PathfindCell::CELL_WATER || t == PathfindCell::CELL_CLIFF || t == PathfindCell::CELL_OBSTACLE ||
				t == PathfindCell::CELL_BRIDGE_IMPASSABLE )
				barred = 1;
		}
		return barred;
	};
	const Int here = state( cx, cy );
	if( here < 0 )
		return;
	Int X = cx, Y = cy;
	if( here != 0 )
	{
		static const Int dirX[4] = { 1, 0, -1, 0 };
		static const Int dirY[4] = { 0, 1, 0, -1 };
		Int budget = 400, dx = 0, dy = 0, best = 0;
		for( Int s = 1; best == 0 && budget > 0; s += 2 )
		{
			budget -= 2 + 4 * s;
			for( Int run = 0; run < 4; ++run )
			{
				const Int len = run < 2 ? s : s + 1;
				for( Int k = 0; k < len; ++k )
				{
					dx += dirX[run];
					dy += dirY[run];
					const Int d2 = dx * dx + dy * dy;
					if( ( best == 0 || d2 < best ) && state( cx + dx, cy + dy ) == 0 )
					{
						best = d2;
						X = cx + dx;
						Y = cy + dy;
					}
				}
			}
		}
	}
	p->x = X * 20.0f + 2.0f;
	p->y = Y * 20.0f + 2.0f;
	p->z = TheTerrainLogic->getGroundHeight( p->x, p->y );
}

// ------------------------------------------------------------------------------------------------
/** (E270 12-16, PP_SECONDARY: 7C8BB0 case 14 -> 709D90, E2) the secondary object: the one passing NearestSecondaryObjectFilter (from the
	spell book: SAME_PLAYER JapanConstructionYard) whose centre is nearest the target in the plane, no radius; none: the spell book's
	own place. The start: the target + CreateLocationOffset x the 3-D unit vector (the secondary - the target), then on its cell
	(ra3SnapStartCell). STAND-IN: one effectively dead is not taken, equals go to the first in the objects' order (both E0); the
	target on the secondary (no vector): FALSE, at the target as before (E0) */
// ------------------------------------------------------------------------------------------------
Bool OCLSpecialPower::ra3OffsetStart( const Coord3D &target, Coord3D *start ) const
{
	const OCLSpecialPowerModuleData *modData = getOCLSpecialPowerModuleData();
	if( start == nullptr || modData->m_ra3CreateOffset <= 0.0f || !ra3SecondaryOn() || TheGameLogic == nullptr )
		return FALSE;
	const Object *book = getObject();
	Coord3D second = *book->getPosition();
	Object *found = nullptr;
	Real best = 0.0f;
	if( modData->m_ra3NearestSecondary.isSet() )
		for( Object *o = TheGameLogic->getFirstObject(); o != nullptr; o = o->getNextObject() )
		{
			if( o == book || o->isEffectivelyDead() || !modData->m_ra3NearestSecondary.matches( o, book ) )
				continue;
			const Real dx = o->getPosition()->x - target.x, dy = o->getPosition()->y - target.y;
			const Real d2 = dx * dx + dy * dy;
			if( found == nullptr || d2 < best )
			{
				found = o;
				best = d2;
			}
		}
	if( found != nullptr )
		second = *found->getPosition();
	const Real ux = second.x - target.x, uy = second.y - target.y, uz = second.z - target.z;
	const Real len = sqrtf( ux * ux + uy * uy + uz * uz );
	Coord3D at = target;
	if( len <= 0.001f )
	{
		if( !ra3ChronoOclSnapOn() )
			return FALSE;
		// OpenCNC (rules 4, Route 1 R1-1 CHRONO_OCL_SNAP: 0x709D90 sets unit scale v7 = 0 when len == 0 and still runs 0x6940E0 on target, E1 + E2)
	}
	else
	{
		at.x += modData->m_ra3CreateOffset * ux / len;
		at.y += modData->m_ra3CreateOffset * uy / len;
		at.z += modData->m_ra3CreateOffset * uz / len;
	}
	const Coord3D raw = at;
	ra3SnapStartCell( &at );
	static const Bool tell = getenv( "GGC_RA3_CMD_LOG" ) != nullptr && getenv( "GGC_RA3_CMD_LOG" )[0] == '1';
	if( tell )
		fprintf( stderr, "[ra3power] frame %u: %s: offset start: target %.2f %.2f, secondary %u at %.2f %.2f, raw %.2f %.2f -> %.2f %.2f %.2f (PP_SECONDARY)\n",
				 TheGameLogic->getFrame(), getPowerName().str(), target.x, target.y, found != nullptr ? (unsigned)found->getID() : 0u,
				 second.x, second.y, raw.x, raw.y, at.x, at.y, at.z );
	*start = at;
	return TRUE;
}

// ------------------------------------------------------------------------------------------------
void OCLSpecialPower::doSpecialPowerAtObject( Object *obj, UnsignedInt commandOptions )
{
	if (getObject()->isDisabled())
		return;

	// convert to a location
	if( !obj )
		return;
	// (OpenCNC, Red Alert 3, R11.2 (7): its target's conditions)
	if (!ra3ConditionsAllow( obj ))
		return;
	// OpenCNC (Red Alert 3, R6.7 (4)): the object it is used on, for the OCL's nuggets that follow it (a ParabolicCurve
	// with TRACK_TARGET_OBJECT: Natasha's bombing run)
	RA3ParabolicCurveUpdate::setPowerTarget( obj->getID() );
	doSpecialPowerAtLocation( obj->getPosition(), INVALID_ANGLE, commandOptions );
	RA3ParabolicCurveUpdate::setPowerTarget( INVALID_ID );
}

// ------------------------------------------------------------------------------------------------
void OCLSpecialPower::doSpecialPower( UnsignedInt commandOptions )
{
	if (getObject()->isDisabled())
		return;
	// (OpenCNC, Red Alert 3, R11.2 (7): its conditions)
	if (!ra3ConditionsAllow( nullptr ))
		return;

	Coord3D creationCoord;
	creationCoord.set( *getObject()->getPosition() );

	// call the base class action cause we are *EXTENDING* functionality
	SpecialPowerModule::doSpecialPowerAtLocation( &creationCoord, INVALID_ANGLE, commandOptions );

	const ObjectCreationList* ocl = findOCL();
	ObjectCreationList::create( ocl, getObject(), &creationCoord, &creationCoord, false );
}

// ------------------------------------------------------------------------------------------------
const ThingTemplate* OCLSpecialPower::getReferenceThingTemplate() const
{
	return TheThingFactory->findTemplate( getOCLSpecialPowerModuleData()->m_referenceThingName );
}

// ------------------------------------------------------------------------------------------------
/** CRC */
// ------------------------------------------------------------------------------------------------
void OCLSpecialPower::crc( Xfer *xfer )
{

	// extend base class
	SpecialPowerModule::crc( xfer );

}

// ------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
// ------------------------------------------------------------------------------------------------
void OCLSpecialPower::xfer( Xfer *xfer )
{

	// version
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	// extend base class
	SpecialPowerModule::xfer( xfer );

}

// ------------------------------------------------------------------------------------------------
/** Load post process */
// ------------------------------------------------------------------------------------------------
void OCLSpecialPower::loadPostProcess()
{

	// extend base class
	SpecialPowerModule::loadPostProcess();

}

