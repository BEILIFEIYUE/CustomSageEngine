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

// RA3OCLSpecialPower.cpp -- 1:1 module for OCLSpecialPower.xsd

#include "PreRTS.h"

#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "Common/Player.h"
#include "Common/RA3Player.h"
#include "Common/RandomValue.h"
#include "Common/ThingFactory.h"
#include "Common/Xfer.h"
#include "GameLogic/AI.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/RA3InvalidTargetsDeathUpdate.h"
#include "GameLogic/Module/RA3OCLMonitorUpdate.h"
#include "GameLogic/Module/RA3OCLMonitorSpecialAbilityUpdate.h"
#include "GameLogic/Module/RA3OCLSpecialPower.h"
#include "GameLogic/Module/RA3ParabolicCurveUpdate.h"
#include "GameLogic/Module/RA3StrafeAreaUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3OCL/RA3ObjectCreationList.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3PlayerTech.h"
#include "GameLogic/TerrainLogic.h"
#include "WWMath/DetMath.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace
{
enum
{
	RA3_OCL_CREATE_ABOVE_LOCATION_HEIGHT = 300,
	RA3_OCL_MAX_ADJUST_RADIUS = 500,
	RA3_PATH_CELL_SEARCH = 5
};

Bool s_ra3AtPoints = FALSE;

const char *const TheRA3OCLCreateLocTypeNames[] =
{
	"CREATE_AT_EDGE_NEAR_SOURCE",
	"CREATE_AT_EDGE_NEAR_TARGET",
	"CREATE_AT_LOCATION",
	"USE_OWNER_OBJECT",
	"CREATE_ABOVE_LOCATION",
	"CREATE_AT_EDGE_FARTHEST_FROM_TARGET",
	"RA3_CREATE_AT_EDGE_ALONG_PATH_LINE",
	"CREATE_AT_EDGE_NEAR_TARGET_AND_MOVE_TO_LOCATION",
	nullptr
};
static_assert(ARRAY_SIZE(TheRA3OCLCreateLocTypeNames) == RA3_OCL_CREATE_LOC_COUNT + 1, "Incorrect array size");

void parseRA3OCLUpgradePair( INI *ini, void *, void *store, const void * )
{
	RA3OCLSpecialPowerModuleData::Upgrades up;
	const char *techTok = ini->getNextToken();
	if (techTok && TheRA3PlayerTechStore)
		up.m_playerTech = TheRA3PlayerTechStore->findPlayerTech(techTok);
	RA3ObjectCreationListStore::parseRA3ObjectCreationList(ini, nullptr, &up.m_ocl, nullptr);
	static_cast<std::vector<RA3OCLSpecialPowerModuleData::Upgrades> *>(store)->push_back(up);
}

void parseRA3OCLNearestSecondary( INI *ini, void *, void *store, const void * )
{
	static_cast<RA3ObjectFilter *>( store )->parse( ini );
}

Bool ra3ChronoOclSnapOn()
{
	const char *old = GGC_LOGIC_ENV( "GGC_RA3_CHRONO_OCL_SNAP_OLD" );
	return TheGlobalData != nullptr && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !( old != nullptr && old[0] == '1' );
}

/// 6940E0 -> 692F00 -> 68E310 (E1) on the cells of 20 themselves. GGC_RA3_OCL_CELL20_OLD=1: by ours of 10 in them, as before
Bool ra3SnapCells20()
{
	const RA3Pathfinder *grid = RA3Pathfinder::get();
	return grid != nullptr && grid->ra3Spot20Cells() && ra3ChronoOclSnapOn() && RA3Pathfinder::ra3Search23( GGC_LOGIC_ENV("GGC_RA3_OCL_CELL20_OLD") );
}

void ra3SnapStartCell( Coord3D *p )
{
	if( p == nullptr || TheAI == nullptr || TheAI->pathfinder() == nullptr || TheTerrainLogic == nullptr )
		return;
	const Int cx = (Int)( p->x * 0.05f ), cy = (Int)( p->y * 0.05f );
	const Bool cells20 = ra3SnapCells20();
	if( cells20 && RA3Pathfinder::get()->ra3Cell( cx, cy ) == nullptr )
		return;
	auto state = [cells20]( Int x, Int y ) -> Int
	{
		if( cells20 )
		{
			// (692F00: water, a cliff, a structure's, 5, one closed to human players; 68E310: one off the map is as good as a free one)
			const RA3Pathfinder::RA3Cell *cell = RA3Pathfinder::get()->ra3Cell( x, y );
			return cell != nullptr && ( cell->type == 1 || cell->type == 2 || cell->type == 4 || cell->type == 5 ||
				( cell->flags & RA3Pathfinder::RA3_CELL_HUMAN_CLOSED ) != 0 ) ? 1 : 0;
		}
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
} // namespace

//-------------------------------------------------------------------------------------------------
RA3OCLSpecialPowerModuleData::RA3OCLSpecialPowerModuleData()
{
}

//-------------------------------------------------------------------------------------------------
/* static */ void RA3OCLSpecialPowerModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	RA3SpecialPowerModuleData::buildFieldParse( p );

	static const FieldParse dataFieldParse[] =
	{
		{ "UpgradeOCL",                  parseRA3OCLUpgradePair,      nullptr,                      offsetof( RA3OCLSpecialPowerModuleData, m_upgradeOCL ) },
		{ "OCL",                         RA3ObjectCreationListStore::parseRA3ObjectCreationList, nullptr, offsetof( RA3OCLSpecialPowerModuleData, m_defaultOCL ) },
		{ "CreateLocation",              INI::parseIndexList,         TheRA3OCLCreateLocTypeNames,  offsetof( RA3OCLSpecialPowerModuleData, m_createLoc ) },
		{ "ReferenceObject",             INI::parseAsciiString,       nullptr,                      offsetof( RA3OCLSpecialPowerModuleData, m_referenceThingName ) },
		{ "OCLAdjustPositionToPassable", INI::parseBool,              nullptr,                      offsetof( RA3OCLSpecialPowerModuleData, m_isOCLAdjustPositionToPassable ) },
		{ "DestinationOCL",              RA3ObjectCreationListStore::parseRA3ObjectCreationList, nullptr, offsetof( RA3OCLSpecialPowerModuleData, m_destinationOCL ) },
		{ "RA3DestinationOCL",           RA3ObjectCreationListStore::parseRA3ObjectCreationList, nullptr, offsetof( RA3OCLSpecialPowerModuleData, m_destinationOCL ) },
		{ "CreateLocationOffset",        INI::parseReal,              nullptr,                      offsetof( RA3OCLSpecialPowerModuleData, m_createOffset ) },
		{ "RA3CreateLocationOffset",     INI::parseReal,              nullptr,                      offsetof( RA3OCLSpecialPowerModuleData, m_createOffset ) },
		{ "NearestSecondary",            parseRA3OCLNearestSecondary, nullptr,                      offsetof( RA3OCLSpecialPowerModuleData, m_nearestSecondary ) },
		{ "RA3NearestSecondary",         parseRA3OCLNearestSecondary, nullptr,                      offsetof( RA3OCLSpecialPowerModuleData, m_nearestSecondary ) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3OCLSpecialPower::RA3OCLSpecialPower( Thing *thing, const ModuleData *moduleData )
	: RA3SpecialPowerModule( thing, moduleData )
{
}

//-------------------------------------------------------------------------------------------------
RA3OCLSpecialPower::~RA3OCLSpecialPower()
{
}

//-------------------------------------------------------------------------------------------------
const RA3ObjectCreationList *RA3OCLSpecialPower::findOCL() const
{
	const RA3OCLSpecialPowerModuleData *d = getRA3OCLSpecialPowerModuleData();
	const Player *controller = getObject()->getControllingPlayer();
	if (controller != nullptr)
	{
		for (const auto &up : d->m_upgradeOCL)
		{
			if (up.m_playerTech != nullptr && RA3Player::of(controller)->hasRA3Tech(up.m_playerTech))
				return up.m_ocl;
		}
	}
	return d->m_defaultOCL;
}

//-------------------------------------------------------------------------------------------------
void RA3OCLSpecialPower::doSpecialPowerAtLocation( const Coord3D *loc, Real angle, UnsignedInt commandOptions )
{
	if (getObject()->isDisabled())
		return;
	if (!ra3ConditionsAllow( nullptr ))
		return;
	if( loc == nullptr )
		return;

	const RA3OCLSpecialPowerModuleData *modData = getRA3OCLSpecialPowerModuleData();
	Coord3D targetCoord = *loc;

	if( modData->m_isOCLAdjustPositionToPassable )
	{
		FindPositionOptions fpOptions;
		fpOptions.flags = FPF_CLEAR_CELLS_ONLY;
		fpOptions.maxRadius = RA3_OCL_MAX_ADJUST_RADIUS;
		if ( !ThePartitionManager->findPositionAround(&targetCoord, &fpOptions, &targetCoord) )
			targetCoord = *loc;
	}

	RA3SpecialPowerModule::doSpecialPowerAtLocation( &targetCoord, angle, commandOptions );

#if RETAIL_COMPATIBLE_CRC
	if (m_availableOnFrame == 0xFFFFFFFF)
		return;
#endif

	const ObjectID ra3First = TheGameLogic->getObjectIDCounter();
	const RA3ObjectCreationList *ocl = findOCL();

	Coord3D creationCoord;
	switch (modData->m_createLoc)
	{
		case RA3_OCL_CREATE_AT_EDGE_NEAR_SOURCE:
			creationCoord = TheTerrainLogic->findClosestEdgePoint( getObject()->getPosition() );
			snapEdgePlace( &creationCoord );
			RA3ObjectCreationList::create( ocl, getObject(), &creationCoord, &targetCoord, angle );
			break;
		case RA3_OCL_CREATE_AT_EDGE_NEAR_TARGET:
		case RA3_OCL_CREATE_AT_EDGE_NEAR_TARGET_AND_MOVE:
			// (7C8BB0: 1 and 2) only the second tells what it makes where the target is
			creationCoord = TheTerrainLogic->findClosestEdgePoint(&targetCoord);
			snapEdgePlace( &creationCoord );
			RA3ObjectCreationList::create( ocl, getObject(), &creationCoord,
				modData->m_createLoc == RA3_OCL_CREATE_AT_EDGE_NEAR_TARGET ? nullptr : &targetCoord, angle );
			break;
		case RA3_OCL_CREATE_AT_EDGE_FARTHEST_FROM_TARGET:
			creationCoord = TheTerrainLogic->findFarthestEdgePoint(&targetCoord);
			creationCoord.z += (Real)RA3_OCL_CREATE_ABOVE_LOCATION_HEIGHT;
			RA3ObjectCreationList::create( ocl, getObject(), &creationCoord, &targetCoord, angle );
			break;
		case RA3_OCL_CREATE_AT_LOCATION:
			if( ra3OffsetStart( targetCoord, &creationCoord ) )
			{
				RA3StrafeAreaUpdate::s_ra3SecondaryMade = TRUE;
				RA3ObjectCreationList::create( ocl, getObject(), &creationCoord, &targetCoord, angle );
				RA3StrafeAreaUpdate::s_ra3SecondaryMade = FALSE;
				break;
			}
			creationCoord = targetCoord;
			RA3ObjectCreationList::create( ocl, getObject(), &creationCoord, &targetCoord, angle );
			break;
		case RA3_OCL_USE_OWNER_OBJECT:
			creationCoord.set( targetCoord );
			RA3ObjectCreationList::create( ocl, getObject(), &creationCoord, &targetCoord, angle, false );
			break;
		case RA3_OCL_CREATE_ABOVE_LOCATION:
			creationCoord = targetCoord;
			creationCoord.z += (Real)RA3_OCL_CREATE_ABOVE_LOCATION_HEIGHT;
			RA3ObjectCreationList::create( ocl, getObject(), &creationCoord, &targetCoord, angle );
			break;
		case RA3_OCL_CREATE_AT_EDGE_ALONG_PATH_LINE:
		{
			if( ra3PathLineOn() && !s_ra3FromAI )
			{
				if( !s_ra3AtPoints )
					fprintf( stderr, "[ra3power] frame %u: %s: path-line power with one point: nothing made (the original's 7C8BB0 has no case 10)\n",
							 TheGameLogic != nullptr ? TheGameLogic->getFrame() : 0u, getPowerName().str() );
				break;
			}
			if( ra3PathLineOn() )
				fprintf( stderr, "[ra3power] frame %u: %s: path-line power with one point from the AI: made as before (STAND-IN till the AI sends two places, SWP12)\n",
						 TheGameLogic != nullptr ? TheGameLogic->getFrame() : 0u, getPowerName().str() );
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
			RA3ObjectCreationList::create( ocl, getObject(), &creationCoord, &targetCoord, angle );
			break;
		}
	}

	std::vector<ObjectID> ra3Made;
	// (784940) its ability of the same power keeps them, if it has one that does; else its monitor
	RA3OCLMonitorSpecialAbilityUpdate *const keeper = RA3OCLMonitorSpecialAbilityUpdate::of( getObject(), modData->m_specialPowerTemplate );
	if( keeper != nullptr || RA3InvalidTargetsDeathUpdate::ra3BeaconDeathOn() || RA3OCLMonitorUpdate::ra3MonitorOn() )
		for( ObjectID id = ra3First; id < TheGameLogic->getObjectIDCounter(); id = (ObjectID)( (Int)id + 1 ) )
			if( Object *made = TheGameLogic->findObjectByID( id ) )
			{
				ra3Made.push_back( id );
				if( keeper != nullptr )
					keeper->take( made );
				else
					RA3OCLMonitorUpdate::ra3MonitorTake( getObject(), made );
			}
	const ObjectID ra3DestFirst = TheGameLogic->getObjectIDCounter();
	if( modData->m_destinationOCL )
		RA3ObjectCreationList::create( modData->m_destinationOCL, getObject(), &targetCoord, &targetCoord, angle );
	if( RA3InvalidTargetsDeathUpdate::ra3BeaconDeathOn() )
		for( ObjectID id = ra3DestFirst; id < TheGameLogic->getObjectIDCounter(); id = (ObjectID)( (Int)id + 1 ) )
			if( Object *made = TheGameLogic->findObjectByID( id ) )
				RA3InvalidTargetsDeathUpdate::ra3BeaconTake( made, ra3Made );
}

//-------------------------------------------------------------------------------------------------
void RA3OCLSpecialPower::doSpecialPowerAtPoints( const Coord3D *points, Int count, UnsignedInt commandOptions )
{
	const RA3OCLSpecialPowerModuleData *modData = getRA3OCLSpecialPowerModuleData();
	if( modData->m_createLoc != RA3_OCL_CREATE_AT_EDGE_ALONG_PATH_LINE || !ra3PathLineOn() )
	{
		RA3SpecialPowerModule::doSpecialPowerAtPoints( points, count, commandOptions );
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
	RA3StrafeAreaUpdate::s_ra3PathLineMade = TRUE;
	if( const RA3ObjectCreationList *ocl = findOCL() )
		RA3ObjectCreationList::create( ocl, getObject(), &start, &points[1], INVALID_ANGLE );
	RA3StrafeAreaUpdate::s_ra3PathLineMade = FALSE;
	s_ra3AtPoints = TRUE;
	doSpecialPowerAtLocation( &points[1], INVALID_ANGLE, commandOptions );
	s_ra3AtPoints = FALSE;
}

//-------------------------------------------------------------------------------------------------
void RA3OCLSpecialPower::ra3SnapToPathCell( Coord3D *p )
{
	if( p == nullptr || TheAI == nullptr || TheAI->pathfinder() == nullptr || TheTerrainLogic == nullptr )
		return;
	if( ra3SnapCells20() )
	{
		ra3SnapStartCell( p );	// (the same 6940E0)
		return;
	}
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

//-------------------------------------------------------------------------------------------------
Bool RA3OCLSpecialPower::ra3SecondaryOn()
{
	const char *old = GGC_LOGIC_ENV( "GGC_RA3_PP_SECONDARY_OLD" );
	return TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !( old != nullptr && old[0] == '1' );
}

//-------------------------------------------------------------------------------------------------
Bool RA3OCLSpecialPower::ra3OffsetStart( const Coord3D &target, Coord3D *start ) const
{
	const RA3OCLSpecialPowerModuleData *modData = getRA3OCLSpecialPowerModuleData();
	if( start == nullptr || modData->m_createOffset <= 0.0f || !ra3SecondaryOn() || TheGameLogic == nullptr )
		return FALSE;
	const Object *book = getObject();
	Coord3D second = *book->getPosition();
	Object *found = nullptr;
	Real best = 0.0f;
	if( modData->m_nearestSecondary.isSet() )
		for( Object *o = TheGameLogic->getFirstObject(); o != nullptr; o = o->getNextObject() )
		{
			if( o == book || o->isEffectivelyDead() || !modData->m_nearestSecondary.matches( o, book ) )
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
	}
	else
	{
		at.x += modData->m_createOffset * ux / len;
		at.y += modData->m_createOffset * uy / len;
		at.z += modData->m_createOffset * uz / len;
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

//-------------------------------------------------------------------------------------------------
void RA3OCLSpecialPower::doSpecialPowerAtObject( Object *obj, UnsignedInt commandOptions )
{
	if (getObject()->isDisabled())
		return;
	if( !obj )
		return;
	if (!ra3ConditionsAllow( obj ))
		return;
	RA3ParabolicCurveUpdate::setPowerTarget( obj->getID() );
	doSpecialPowerAtLocation( obj->getPosition(), INVALID_ANGLE, commandOptions );
	RA3ParabolicCurveUpdate::setPowerTarget( INVALID_ID );
}

//-------------------------------------------------------------------------------------------------
void RA3OCLSpecialPower::doSpecialPower( UnsignedInt commandOptions )
{
	if (getObject()->isDisabled())
		return;
	if (!ra3ConditionsAllow( nullptr ))
		return;

	Coord3D creationCoord;
	creationCoord.set( *getObject()->getPosition() );

	RA3SpecialPowerModule::doSpecialPowerAtLocation( &creationCoord, INVALID_ANGLE, commandOptions );

	const RA3ObjectCreationList *ocl = findOCL();
	const ObjectID first = TheGameLogic->getObjectIDCounter();
	RA3ObjectCreationList::create( ocl, getObject(), &creationCoord, &creationCoord, false );
	if( RA3OCLMonitorSpecialAbilityUpdate *keeper = RA3OCLMonitorSpecialAbilityUpdate::of( getObject(), getRA3OCLSpecialPowerModuleData()->m_specialPowerTemplate ) )
		for( ObjectID id = first; id < TheGameLogic->getObjectIDCounter(); id = (ObjectID)( (Int)id + 1 ) )
			if( const Object *made = TheGameLogic->findObjectByID( id ) )
				keeper->take( made );
}

//-------------------------------------------------------------------------------------------------
const ThingTemplate *RA3OCLSpecialPower::getReferenceThingTemplate() const
{
	return TheThingFactory->findTemplate( getRA3OCLSpecialPowerModuleData()->m_referenceThingName );
}

//-------------------------------------------------------------------------------------------------
void RA3OCLSpecialPower::crc( Xfer *xfer )
{
	RA3SpecialPowerModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3OCLSpecialPower::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	RA3SpecialPowerModule::xfer( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3OCLSpecialPower::loadPostProcess()
{
	RA3SpecialPowerModule::loadPostProcess();
}
