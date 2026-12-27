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
#include "Common/SageGame.h"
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
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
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
		if( best == 0 && RA3ObjectExtension::isNew( GGC_LOGIC_ENV( "GGC_RA3_SNAP_NOWHERE_OLD" ) ) )
			return;		// (6940E0) no free one as far as it looks: the point stays. GGC_RA3_SNAP_NOWHERE_OLD=1: the middle of its own cell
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
		{ "Place",                       INI::parseInt,               nullptr,                      offsetof( RA3OCLSpecialPowerModuleData, m_place ) },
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
void RA3OCLSpecialPower::doSpecialPowerAtPoints( const Coord3D *points, Int count, UnsignedInt commandOptions )
{
	const RA3OCLSpecialPowerModuleData *modData = getRA3OCLSpecialPowerModuleData();
	if( modData->m_createLoc != RA3_OCL_CREATE_AT_EDGE_ALONG_PATH_LINE && ownSteps() )
	{
		// (709EB0, E1) used at each of them. (The data's only power with two, the satellite sweep's, is made along the line)
		for( Int i = 0; points != nullptr && i < count; ++i )
			doSpecialPowerAtLocation( &points[i], INVALID_ANGLE, commandOptions );
		return;
	}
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

#include "RA3OCLSpecialPowerOld.inl"

//-------------------------------------------------------------------------------------------------
Bool RA3OCLSpecialPower::ownSteps()
{
	const char *old = GGC_LOGIC_ENV( "GGC_RA3_OCL_POWER_OLD" );
	return TheGlobalData->m_ra3Only && !Sage::tiberiumGame() && RA3Pathfinder::ra3Rules4Game() && !( old != nullptr && old[0] == '1' );
}

RA3OCLSpecialPower::Place RA3OCLSpecialPower::place() const
{
	const RA3OCLSpecialPowerModuleData *d = getRA3OCLSpecialPowerModuleData();
	if( d->m_place >= 0 )
		return (Place)d->m_place;
	static const Place OURS[RA3_OCL_CREATE_LOC_COUNT] = { EDGE_NEAR_SOURCE, EDGE_NEAR_TARGET, AT_TARGET, AT_OWNER, ABOVE_TARGET, EDGE_FARTHEST,
		EDGE_ALONG_PATH_LINE, EDGE_NEAR_TARGET_AND_MOVE };
	return OURS[d->m_createLoc];
}

/// (703910, 6FDF40) its list, for the object it is a module of. second: where what is made goes to, or comes from
void RA3OCLSpecialPower::make( const Coord3D &where, const Coord3D *second )
{
	if( const RA3ObjectCreationList *list = getRA3OCLSpecialPowerModuleData()->m_defaultOCL )
		RA3ObjectCreationList::create( list, getObject(), &where, second, INVALID_ANGLE );
}

/// the nearest its NearestSecondaryObjectFilter takes, on the ground; nullptr: none, or no filter
const Object *RA3OCLSpecialPower::nearestSecondary( const Coord3D &from ) const
{
	const RA3ObjectFilter &takes = getRA3OCLSpecialPowerModuleData()->m_nearestSecondary;
	const Object *nearest = nullptr;
	Real best = 0.0f;
	if( takes.isSet() )
		for( const Object *o = TheGameLogic->getFirstObject(); o != nullptr; o = o->getNextObject() )
		{
			const Real dx = o->getPosition()->x - from.x, dy = o->getPosition()->y - from.y, off = dx * dx + dy * dy;
			if( ( nearest != nullptr && off >= best ) || o->isEffectivelyDead() || !takes.matches( o, getObject() ) )
				continue;
			nearest = o;
			best = off;
		}
	return nearest;
}

/// the nearest of the map's four spawn points for an army, by the longer way and a quarter of the other
Bool RA3OCLSpecialPower::nearestSpawnPoint( const Coord3D &from, Coord3D &spot ) const
{
	static const char *const NAMES[] = { "TopArmySpawnPoint", "BottomArmySpawnPoint", "LeftArmySpawnPoint", "RightArmySpawnPoint" };
	Real best = 99999.0f;
	Bool found = FALSE;
	for( const char *name : NAMES )
		if( const Waypoint *point = TheTerrainLogic->getWaypointByName( name ) )
		{
			const Real dx = fabsf( point->getLocation()->x - from.x ), dy = fabsf( point->getLocation()->y - from.y );
			const Real off = dx > dy ? dx + dy * 0.25f : dy + dx * 0.25f;
			if( off >= best )
				continue;
			best = off;
			found = TRUE;
			spot = *point->getLocation();
		}
	return found;
}

/// (709D90) CreateLocationOffset from the target towards that place, in space; on a cell that can be stood on
Coord3D RA3OCLSpecialPower::offsetTowards( const Coord3D &target, const Coord3D &to ) const
{
	const Real dx = to.x - target.x, dy = to.y - target.y, dz = to.z - target.z, len = sqrtf( dx * dx + dy * dy + dz * dz );
	const Real by = len != 0.0f ? getRA3OCLSpecialPowerModuleData()->m_createOffset / len : 0.0f;
	Coord3D at = target;
	at.x += dx * by;
	at.y += dy * by;
	at.z += dz * by;
	ra3SnapStartCell( &at );
	return at;
}

//-------------------------------------------------------------------------------------------------
/** (7C8BB0) where it is made, and the place it is given besides: the target, to go to; or, FROM_SECONDARY (the airstrikes), where it comes from:
	* the nearest of its secondary objects, if there is one. The two along the map's path line and at each secondary object make nothing here */
void RA3OCLSpecialPower::makeAt( const Coord3D &target )
{
	const Coord3D own = *getObject()->getPosition();
	Coord3D start;
	const Place where = place();
	const Object *secondary = where == FROM_SECONDARY || where == EDGE_NEAR_SECONDARY || where == OFFSET_TO_SECONDARY_AND_MOVE ? nearestSecondary( target ) : nullptr;
	const Coord3D other = secondary != nullptr ? *secondary->getPosition() : own;
	switch( where )
	{
		case EDGE_NEAR_SOURCE:
		case EDGE_NEAR_TARGET:
		case EDGE_NEAR_TARGET_AND_MOVE:
		case EDGE_NEAR_SECONDARY:
			start = TheTerrainLogic->findClosestEdgePoint( where == EDGE_NEAR_SOURCE ? &own : where == EDGE_NEAR_SECONDARY ? &other : &target );
			ra3SnapStartCell( &start );
			make( start, where == EDGE_NEAR_TARGET ? nullptr : &target );
			return;
		case AT_TARGET:
			make( target, nullptr );
			return;
		case AT_OWNER:
			make( target, &target );
			return;
		case ABOVE_TARGET:
			start = target;
			start.z += (Real)RA3_OCL_CREATE_ABOVE_LOCATION_HEIGHT;
			make( start, nullptr );
			return;
		case EDGE_FARTHEST:
			start = TheTerrainLogic->findFarthestEdgePoint( &target );
			start.z += (Real)RA3_OCL_CREATE_ABOVE_LOCATION_HEIGHT;
			ra3SnapStartCell( &start );
			make( start, &target );
			return;
		case NEAREST_SPAWN_POINT:
			if( nearestSpawnPoint( target, start ) )
			{
				start.z += (Real)RA3_OCL_CREATE_ABOVE_LOCATION_HEIGHT;
				make( start, &target );
			}
			return;
		case FROM_SECONDARY:
			make( target, secondary != nullptr ? &other : nullptr );
			return;
		case OFFSET:
			make( offsetTowards( target, own ), nullptr );
			return;
		case OFFSET_AND_MOVE:
		case OFFSET_TO_SECONDARY_AND_MOVE:
			start = offsetTowards( target, other );
			RA3StrafeAreaUpdate::s_ra3SecondaryMade = TRUE;		// (its squad starts where it is made)
			make( start, &target );
			RA3StrafeAreaUpdate::s_ra3SecondaryMade = FALSE;
			return;
		default:
			return;
	}
}

//-------------------------------------------------------------------------------------------------
/** (7C8BB0; with an angle 6D74D0: it is dropped) the power goes off; what it makes there; then DestinationOCL, always at the target. The objects made
	* are its ability's or its monitor's, the beacon's those of the first list. (Not here, for no data of Red Alert 3 has them: the upgrades given
	* besides, +488; UpgradeOCL, which the original reads and never uses. Whether it may be used there: 736ED0 asks each thing it makes too, and for the
	* data's one building, the nanoswarm's, that is always so: DO_NOT_TREAT_AS_STRUCTURE) */
void RA3OCLSpecialPower::doSpecialPowerAtLocation( const Coord3D *loc, Real angle, UnsignedInt commandOptions )
{
	if( !ownSteps() )
	{
		doSpecialPowerAtLocationOld( loc, angle, commandOptions );
		return;
	}
	if( loc == nullptr )
		return;
	const Coord3D target = *loc;
	RA3SpecialPowerModule::doSpecialPowerAtLocation( &target, INVALID_ANGLE, commandOptions );
	const ObjectID first = TheGameLogic->getObjectIDCounter();
	makeAt( target );
	const std::vector<ObjectID> made = keepMade( first );
	const RA3ObjectCreationList *beacon = getRA3OCLSpecialPowerModuleData()->m_destinationOCL;
	if( beacon == nullptr )
		return;
	const ObjectID second = TheGameLogic->getObjectIDCounter();
	RA3ObjectCreationList::create( beacon, getObject(), &target, nullptr, INVALID_ANGLE );
	if( RA3InvalidTargetsDeathUpdate::ra3BeaconDeathOn() )
		for( ObjectID id = second; id < TheGameLogic->getObjectIDCounter(); id = (ObjectID)( (Int)id + 1 ) )
			if( Object *its = TheGameLogic->findObjectByID( id ) )
				RA3InvalidTargetsDeathUpdate::ra3BeaconTake( its, made );
}

/// (784940) what has been made since: its ability of the same power keeps it, if it has one that does; else its monitor
std::vector<ObjectID> RA3OCLSpecialPower::keepMade( ObjectID first )
{
	std::vector<ObjectID> made;
	RA3OCLMonitorSpecialAbilityUpdate *keeper = RA3OCLMonitorSpecialAbilityUpdate::of( getObject(), getRA3OCLSpecialPowerModuleData()->m_specialPowerTemplate );
	for( ObjectID id = first; id < TheGameLogic->getObjectIDCounter(); id = (ObjectID)( (Int)id + 1 ) )
		if( Object *its = TheGameLogic->findObjectByID( id ) )
		{
			made.push_back( id );
			if( keeper != nullptr )
				keeper->take( its );
			else
				RA3OCLMonitorUpdate::ra3MonitorTake( getObject(), its );
		}
	return made;
}

//-------------------------------------------------------------------------------------------------
/// (6D74F0) where that object is
void RA3OCLSpecialPower::doSpecialPowerAtObject( Object *obj, UnsignedInt commandOptions )
{
	if( !ownSteps() )
	{
		doSpecialPowerAtObjectOld( obj, commandOptions );
		return;
	}
	if( obj == nullptr )
		return;
	RA3ParabolicCurveUpdate::setPowerTarget( obj->getID() );
	doSpecialPowerAtLocation( obj->getPosition(), INVALID_ANGLE, commandOptions );
	RA3ParabolicCurveUpdate::setPowerTarget( INVALID_ID );
}

//-------------------------------------------------------------------------------------------------
/** (7C92B0) at no place: it goes off where it stands, and makes things there; at the nearest secondary object with FROM_SECONDARY, 300 above the
	* nearest spawn point with NEAREST_SPAWN_POINT. (AT_EACH_SECONDARY, NumberToSpawn at each: in no data) */
void RA3OCLSpecialPower::doSpecialPower( UnsignedInt commandOptions )
{
	if( !ownSteps() )
	{
		doSpecialPowerOld( commandOptions );
		return;
	}
	const Coord3D own = *getObject()->getPosition();
	RA3SpecialPowerModule::doSpecialPowerAtLocation( &own, INVALID_ANGLE, commandOptions );
	const ObjectID first = TheGameLogic->getObjectIDCounter();
	Coord3D spot;
	switch( place() )
	{
		case FROM_SECONDARY:
			if( const Object *secondary = nearestSecondary( own ) )
				make( *secondary->getPosition(), secondary->getPosition() );
			break;
		case AT_EACH_SECONDARY:
			break;
		case NEAREST_SPAWN_POINT:
			if( nearestSpawnPoint( own, spot ) )
			{
				spot.z += (Real)RA3_OCL_CREATE_ABOVE_LOCATION_HEIGHT;
				make( spot, &spot );
			}
			break;
		default:
			make( own, nullptr );
			break;
	}
	keepMade( first );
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
