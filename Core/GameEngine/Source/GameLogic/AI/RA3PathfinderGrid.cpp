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

// FILE: RA3PathfinderGrid.cpp ///////////////////////////////////////////////////////////////////////
// Desc:   what the SAGE games' pathfinder (RA3Pathfinder.h) answers for a unit, a point or a line: the claims, the goal's place, the line
//         and view tests, an aircraft's path. The addresses are Red Alert 3 1.12's
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include <set>
#include <utility>
#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "Common/PerfStats.h"
#include "Common/SageGame.h"
#include "Common/Player.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BehaviorModule.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/Pathfinder/PathfindConstants.h"
#include "GameLogic/Pathfinder/RA3Path.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/SageFsm.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "RA3PathfinderInternal.h"
#include "AIPathfindInternal.h"

namespace RA3AI
{
Bool unitViewBlocked( const Object *obj, const Coord3D &from, const Object *target, const Coord3D &to );	// (RA3FsmTable.cpp)
}

/// The original's way: rules 4, the switch not 1
Bool asOriginal( const char *old )
{
	return RA3Pathfinder::ra3Rules4Game() && !( old != nullptr && old[0] == '1' );
}
/// ... for what Command & Conquer 3 does another way, or was not read in it (its cells are 10 wide: 6F94C2, 6F9460)
Bool asRedAlert3( const char *old )
{
	return asOriginal( old ) && !Sage::tiberiumGame();
}

void RA3Pathfinder::askedCells10( const char *what ) const
{
	enum { FRAMES = 4, MOST = 64 };
	static std::set< std::pair< const char *, void * > > s_said;
	if (ra3Map10() || s_said.size() >= MOST)
		return;
	void *frames[FRAMES] = { };
	CaptureStackBackTrace( 2, FRAMES, frames, nullptr );	// (this and the question itself left out)
	if (!s_said.insert( std::make_pair( what, frames[0] ) ).second)
		return;
	const UnsignedInt64 base = (UnsignedInt64)GetModuleHandleA( nullptr );
	fprintf( stderr, "[cells10] f%u %s: asked of cells this game does not have, from", TheGameLogic != nullptr ? TheGameLogic->getFrame() : 0u, what );
	for (void *frame : frames)
		if (frame != nullptr)
			fprintf( stderr, " %llx", (unsigned long long)((UnsignedInt64)frame - base) );
	fprintf( stderr, "\n" );
}

//-------------------------------------------------------------------------------------------------
Bool RA3Pathfinder::ra3IdleClaimOn() { return asRedAlert3( GGC_LOGIC_ENV("GGC_RA3_IDLE_CLAIM_OLD") ); }
Bool RA3Pathfinder::ra3MoveEndClaimOn() { return asRedAlert3( GGC_LOGIC_ENV("GGC_RA3_MOVEEND_CLAIM_OLD") ); }
Bool RA3Pathfinder::ra3WayPathSnapOn() { return asRedAlert3( GGC_LOGIC_ENV("GGC_RA3_WAYPATH_SNAP_OLD") ); }
Bool RA3Pathfinder::ra3AirAttackSpotOn() { return asRedAlert3( GGC_LOGIC_ENV("GGC_RA3_AIR_ATTACK_SPOT_OLD") ); }
Bool RA3Pathfinder::ra3ExitTerrainOn() { return asRedAlert3( GGC_LOGIC_ENV("GGC_RA3_EXIT_TERRAIN_OLD") ); }
Bool RA3Pathfinder::ra3NavBridgeReachOn() { return asRedAlert3( GGC_LOGIC_ENV("GGC_RA3_NAVBRIDGE_REACH_OLD") ); }

//-------------------------------------------------------------------------------------------------
/// 6FB400 (E1): 6B1B40 with the unit's own place and layer. Not one still at 0 0 0: it is being made (7F8DC0 asks the same)
void RA3Pathfinder::ra3ClaimOwnPlace( Object *obj )
{
	if (obj == nullptr)
		return;
	const Coord3D at = *obj->getPosition();
	if (at.x != 0.0f || at.y != 0.0f || at.z != 0.0f)
		updateGoal( obj, &at, obj->getLayer() );
}

/** 7C1C90 (E1): the constructor puts the object where its maker says, then starts its AI (6D9220), whose first state claims that place (7EEE50, 6FB400),
	* on the ground's layer (+1108 is 1). Ours is put there after its AI has begun, so its maker says it here: the map's objects (616390), a factory's
	* (73E390), those of an object creation list (7C0650: the place it is all about, not where its Offset puts it), of a SpawnBehavior (77CC40) and of
	* 5978B0. Not a script's of 597690 or 58D8E0: 1.12 gives those none. Mode 0's AIs do it at their first update (7F8DC0). While the map loads its
	* cells are not there yet: newMap. GGC_RA3_GOAL_CHAIN_OLD=1: not (who stands there counts without it) */
void RA3Pathfinder::ra3ClaimBirthPlace( Object *obj, const Coord3D &at )
{
	if (obj == nullptr || !m_isMapReady || !claimsOn() || !ra3Search23( GGC_LOGIC_ENV("GGC_RA3_GOAL_CHAIN_OLD") ))
		return;
	AIUpdateInterface *ai = obj->getAI();
	const SageMachine *root = ai != nullptr ? dynamic_cast<const SageMachine *>( ai->getRootStateMachine() ) : nullptr;
	// (a miner begins in 2000, which claims nothing)
	if (root != nullptr && root->getMode() != 0 && root->getCurrentStateID() == AI_IDLE && goalClaimOf( obj ) == nullptr)
		updateGoal( obj, &at, LAYER_GROUND );
}

/// 691500 (E1): on the point of its cell, by its footprint
void RA3Pathfinder::snapPosition( Object *obj, Coord3D *pos )
{
	ra3SnapToCell( obj, pos );
}

/// 691690 -> 68F110 (E1): the point of the cell it goes to (its record's +32, on the layer +44), by the footprint it has now; FALSE without one
Bool RA3Pathfinder::goalPosition( Object *obj, Coord3D *pos )
{
	const RA3PathClaim *goal = goalClaimOf( obj );
	if (goal == nullptr)
		return FALSE;
	*pos = ra3Spot20Point( obj, goal->x, goal->y, goal->layer );
	return TRUE;
}

/// 6ACF10 (E1): the point's cell, else one of the 3 x 3 round it (x outer, y inner), else for a one-cell unit the first of them that is nobody
/// else's place to go to, else the first where nobody else stands on his. Whatever unit it is. GGC_RA3_SNAP_ANYUNIT_OLD=1: one the 20-unit search does
/// not serve on a cell of 10, as before
void RA3Pathfinder::adjustGoalRA3v23( Object *obj, Coord3D *dest )
{
	if (obj != nullptr && dest != nullptr && !m_ra3Cells.empty())
		ra3G20Snap3x3( obj, dest );
}

void RA3Pathfinder::snapClosestGoalPosition( Object *obj, Coord3D *pos )
{
	adjustGoalRA3v23( obj, pos );
}

/// 691120 -> 690F20 (E1): the nearest free cell round the point, with no weapon to bring to bear (no group's place in it).
/// GGC_RA3_ADJUST_SHELL_OLD=1: a projectile is let through as it is, as before
Bool RA3Pathfinder::adjustDestination( Object *obj, const PathfindLocoProps& locomotorSet, Coord3D *dest, const Coord3D *groupDest )
{
	PerfStats::PathScope perfScope( PerfStats::PP_ADJUST );	// (-perfReport: reads only)
	return adjustGoalNearestRA3( obj, locomotorSet, dest );
}

/// 57EDC0 -> 6AF940 (E1): the scripts ask the zones whether it gets there; nothing is searched
Bool RA3Pathfinder::slowDoesPathExist( Object *obj, const Coord3D *from, const Coord3D *to, ObjectID ignoreObject )
{
	return obj->getAI() != nullptr && ra3FindChainReached( ra3PointFindChain( obj, *from, *to, nullptr, ignoreObject ), obj );
}

/// 69F000 (E1): the layer it is on now that its path's is this one
void RA3Pathfinder::updateLayer( Object *obj, PathfindLayerEnum layer )
{
	ra3UnitLayerStep( obj, nullptr, (Int)layer );
}

/// 6B1B40 (E1): the place it goes to is claimed
void RA3Pathfinder::updateGoal( Object *obj, const Coord3D *newGoalPos, PathfindLayerEnum layer )
{
	if (m_isMapReady)
		claimGoal( obj, *newGoalPos, (Int)layer );
}

/// 6B1C90 (E1): the place it is at is claimed
void RA3Pathfinder::updatePos( Object *obj, const Coord3D *newPos )
{
	if (m_isMapReady)
		claimPos( obj, *newPos, obj->getOrientation() );
}

/// 69D610 (E1)
void RA3Pathfinder::removePos( Object *obj )
{
	giveBackPos( obj );
}

Bool RA3Pathfinder::isAttackViewBlockedByObstacle(const Object* attacker, const Coord3D& attackerPos, const Object* victim, const Coord3D& victimPos)
{
	if (asOriginal( GGC_LOGIC_ENV("GGC_RA3_UNIT_VIEW_OLD") ))
		return RA3AI::unitViewBlocked( attacker, attackerPos, victim, victimPos );
	return oldViewBlocked( attacker, attackerPos, victim, victimPos );
}

Path *RA3Pathfinder::getAircraftPath( const Object *obj, const Coord3D *to )
{
	return ra3AircraftPath( obj, to, 0.0f );
}

/** (68D960 with 689DC0, E1) the first door on the cells between, on that layer: a cell that joins another (its conn), not the same one as the
	cell before it, the first cell not one that joins except. beyond: the layer it joins. FALSE: none, or off the cells before one */
Bool RA3Pathfinder::ra3NextDoor( Int layer, Int except, ICoord2D from, const ICoord2D &to, ICoord2D &door, Int &beyond ) const
{
	const Int dx = abs( to.x - from.x ), dy = abs( to.y - from.y );
	const Bool alongX = dx >= dy;
	const Int farther = alongX ? dx : dy, nearer = alongX ? dy : dx;
	const Int stepX = from.x > to.x ? -1 : 1, stepY = from.y > to.y ? -1 : 1;
	Int off = 2 * nearer - farther;
	const RA3Cell *before = nullptr;
	for (Int i = 0; i <= farther; ++i)
	{
		const RA3Cell *cell = ra3CellL( layer, from.x, from.y );
		if (cell == nullptr)
			return FALSE;
		const Int joins = cell->conn;
		if (joins != 0 && joins != ( before != nullptr ? (Int)before->conn : except ))
		{
			door = from;
			beyond = joins;
			return TRUE;
		}
		before = cell;
		if (off >= 0)
		{
			off += 2 * ( nearer - farther );
			from.x += stepX;
			from.y += stepY;
		}
		else
		{
			off += 2 * nearer;
			if (alongX)
				from.x += stepX;
			else
				from.y += stepY;
		}
	}
	return FALSE;
}

/** (6A1B90, E1) from where it is, on its layer, straight to each waypoint (with the offset; the first link of each), 1025 at most; where the
	way there goes up on a bridge or down from it, a node in the middle of its door on the layer it leaves (its height: the layer before
	that one's, as the original), the rest on the other layer. The last one on a cell of its own (691500). Neither rounded nor straightened */
Path *RA3Pathfinder::ra3WaypointPath( Object *obj, const Waypoint *way, const Coord2D &offset )
{
	const Real CELLS_PER_UNIT = 0.05f;	// (CB11F4)
	const Int MOST_WAYPOINTS = 1025;
	Int layer = (Int)obj->getLayer();
	if (layer == 0)
		layer = 1;
	const Coord3D *at = obj->getPosition();
	Path *path = Path::create();
	path->prependNode( at, (PathfindLayerEnum)layer );
	path->markOptimized();
	ICoord2D cell;
	cell.x = (Int)( at->x * CELLS_PER_UNIT );
	cell.y = (Int)( at->y * CELLS_PER_UNIT );
	Int except = layer;
	for (Int count = 0; way != nullptr && count < MOST_WAYPOINTS; ++count)
	{
		Coord3D next = *way->getLocation();
		next.x += offset.x;
		next.y += offset.y;
		ICoord2D nextCell, door;
		nextCell.x = (Int)( next.x * CELLS_PER_UNIT );
		nextCell.y = (Int)( next.y * CELLS_PER_UNIT );
		Int beyond = 0;
		Bool found = ra3NextDoor( layer, except, cell, nextCell, door, beyond );
		while (found)
		{
			Coord3D middle;
			middle.x = ( (Real)door.x + 0.5f ) * 20.0f;
			middle.y = ( (Real)door.y + 0.5f ) * 20.0f;
			middle.z = ra3NodeZ( door.x, door.y, except );
			path->appendNode( &middle, (PathfindLayerEnum)layer );
			except = layer;
			layer = beyond;
			found = !( door.x == nextCell.x && door.y == nextCell.y ) && ra3NextDoor( layer, except, door, nextCell, door, beyond );
		}
		if (way->getLink( 0 ) == nullptr)
		{
			if (ra3WayPathSnapOn())
				ra3SnapToCell( obj, &next );	// (691500)
			else
				snapPosition( obj, &next );
		}
		path->appendNode( &next, (PathfindLayerEnum)layer );
		cell = nextCell;
		way = way->getLink( 0 );
	}
	RA3Path::of( path )->ra3KeepAsIs();
	return path;
}

/// (6A26F0, 692910, E1) how far off a tall building's own circle it is gone round
static const Real RA3_TALL_MARGIN = 40.0f;

/// 68F680 (E1): the point beside the building, square to the way and radius from its middle, on the side of the way it is not on
static void besideBuilding( const Coord3D &from, const Coord3D &to, const Object *building, Real radius, Coord3D &out )
{
	const Real NOTHING = 0.00000011920929f;
	const Coord3D *middle = building->getPosition();
	const Real wayX = to.x - from.x, wayY = to.y - from.y;
	const Bool onLeft = (middle->y - from.y) * wayX - (middle->x - from.x) * wayY > 0.0f;
	Real x = onLeft ? wayY : -wayY;
	Real y = onLeft ? -wayX : wayX;
	if (x > NOTHING || x < -NOTHING || y > NOTHING || y < -NOTHING)
	{
		const Real square = y * y + x * x;
		const Real scale = square != 0.0f ? (Real)(1.0 / sqrt( (double)square )) : 0.0f;
		x = scale * x;
		y = y * scale;
	}
	out = *middle;
	out.x = x * radius + out.x;
	out.y = y * radius + out.y;
}

/// (6A26F0, E1) a point too near the middle put on the circle, straight out from where it is (from the very middle: along x)
static void ontoCircle( const Coord3D &middle, Real radius, Coord3D &p )
{
	Real x = p.x - middle.x;
	const Real y = p.y - middle.y;
	if (x * x + y * y < 0.01f)
		x = 1.0f;
	const Real square = x * x + y * y;
	const Real scale = square != 0.0f ? (Real)(1.0 / sqrt( (double)square )) : 0.0f;
	p.x = scale * x * radius + middle.x;
	p.y = y * scale * radius + middle.y;
}

/// 69AE20 -> 69A430 (E1): the first building aircraft go round whose cells lie on the straight way between the two; not the one let through
Object *RA3Pathfinder::ra3TallBuildingOn( const Coord3D &from, const Coord3D &to, ObjectID through ) const
{
	const Real CELLS_PER_UNIT = 0.05f;	// (CB11F4)
	Object *found = nullptr;
	ra3WalkLine( (Int)(CELLS_PER_UNIT * from.x), (Int)(from.y * CELLS_PER_UNIT), (Int)(CELLS_PER_UNIT * to.x), (Int)(to.y * CELLS_PER_UNIT),
		[&]( Int X, Int Y ) -> Bool
		{
			const RA3Cell *cell = ra3Cell( X, Y );
			if (cell == nullptr)
				return TRUE;	// (off the map: no further)
			if (cell->type != RA3_TYPE_OBSTACLE || cell->owner == INVALID_ID)
				return FALSE;
			Object *building = TheGameLogic->findObjectByID( cell->owner );
			if (building != nullptr && building->isKindOf( KINDOF_AIRCRAFT_PATH_AROUND ) && building->getID() != through)
				found = building;
			return found != nullptr;
		} );
	return found;
}

/// 6A2A70 (E1): the first tall building on the way (69F380), when the way's end is within 0.98 of the circle it is gone round by; else nullptr
Object *RA3Pathfinder::ra3TallBuildingAtEnd( const Coord3D &from, const Coord3D &to ) const
{
	Object *building = ra3TallBuildingOn( from, to, INVALID_ID );
	if (building == nullptr)
		return nullptr;
	const Real reach = (building->getGeometryInfo().getBoundingCircleRadius() + RA3_TALL_MARGIN) * 0.98f;
	const Real dx = to.x - building->getPosition()->x, dy = to.y - building->getPosition()->y;
	return reach * reach >= dy * dy + dx * dx ? building : nullptr;
}

/// 6A26F0 (E1): three points round the tall building between two nodes. An end inside its circle is moved out of it first and the way looked at
/// once more; a start inside it only counts as on it
Bool RA3Pathfinder::ra3RoundTallBuilding( const PathNode *start, PathNode *end, ObjectID through, Coord3D round[3] ) const
{
	Coord3D from = *start->getPosition(), to = *end->getPosition();
	for (Int look = 0; look < 2; ++look)
	{
		const Object *building = ra3TallBuildingOn( from, to, through );
		if (building == nullptr)
			continue;
		const Coord3D &middle = *building->getPosition();
		const Real radius = building->getGeometryInfo().getBoundingCircleRadius() + RA3_TALL_MARGIN;
		const Real inside = (radius * 0.98f) * (radius * 0.98f);
		Real x = to.x - middle.x, y = to.y - middle.y;
		if (inside >= x * x + y * y)
		{
			ontoCircle( middle, radius, to );
			end->setPosition( &to );
			continue;
		}
		x = from.x - middle.x;
		y = from.y - middle.y;
		if (inside >= y * y + x * x)
			ontoCircle( middle, radius, from );
		besideBuilding( from, to, building, radius, round[1] );
		besideBuilding( from, round[1], building, radius, round[0] );
		besideBuilding( round[1], to, building, radius, round[2] );
		return TRUE;
	}
	return FALSE;
}

/// (996020 with 9946B0, E1) the tall building whose circle is nearest within range, or that at is deepest in; of equals the last
static const Object *tallBuildingBy( const Coord3D &at, Real range )
{
	PartitionFilterAcceptByKindOf goneRound( MAKE_KINDOF_MASK(KINDOF_AIRCRAFT_PATH_AROUND), KINDOFMASK_NONE );
	PartitionFilter *filters[] = { &goneRound, nullptr };
	const char *old = GGC_LOGIC_ENV("GGC_RA3_TALL_NEAREST_OLD");
	if (!Sage::isRedAlert3Family() || (old != nullptr && old[0] == '1'))
		return ThePartitionManager->getClosestObject( &at, range, FROM_BOUNDINGSPHERE_2D, filters );
	SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange( &at, range, FROM_BOUNDINGSPHERE_2D, filters );
	MemoryPoolObjectHolder hold( iter );
	const Object *best = nullptr;
	Real nearest = 0.0f;
	for (const Object *building = iter->first(); building != nullptr; building = iter->next())
	{
		const Real x = building->getPosition()->x - at.x, y = building->getPosition()->y - at.y;
		const Real away = (Real)sqrt( (double)( x * x + y * y ) ) - building->getGeometryInfo().getBoundingCircleRadius();
		if (best != nullptr && away > nearest)
			continue;
		best = building;
		nearest = away;
	}
	return best;
}

/// 692910 (E1): the end put beside the tall building within range of it (to its circle: 996960, 9946B0), and beside another one that is then
static void clearOfTallBuildings( const Coord3D &from, const Coord3D &to, Real range, Coord3D &out )
{
	const Object *first = tallBuildingBy( to, range );
	if (first == nullptr)
		return;
	besideBuilding( from, to, first, first->getGeometryInfo().getBoundingCircleRadius() + RA3_TALL_MARGIN + range, out );
	const Object *second = tallBuildingBy( out, range );
	if (second == nullptr || second == first)
		return;
	const Coord3D beside = out;
	besideBuilding( from, beside, second, second->getGeometryInfo().getBoundingCircleRadius() + RA3_TALL_MARGIN + range, out );
}

/** 6A56E0 (E1): straight there, round the tall buildings between. One on wings circles where it goes: not where a building is within 100. ahead: a
	first point that far before its nose. With DO_NOT_AVOID_TALLBUILDING (197): straight. The leg to the first of three points round a building
	is looked at again, and so on, 21 looks in all. GGC_RA3_AIRPATH_STEPS_OLD=1: the same way in Zero Hour's steps, as before (SageOldCells) */
Path *RA3Pathfinder::ra3AircraftPath( const Object *obj, const Coord3D *to, Real ahead )
{
	const AIUpdateInterface *ai = obj->getAI();
	const ObjectID through = ai != nullptr ? ai->getBuildingToNotPathAround() : INVALID_ID;	// (AI vt+516)
	Coord3D end = *to;
	if (ai != nullptr && ai->hasCurLocomotor() && ai->getCurLocomotorAppearance() == LOCO_WINGS)
		clearOfTallBuildings( *obj->getPosition(), *to, 100.0f, end );

	Path *path = Path::create();
	path->prependNode( &end, LAYER_GROUND );
	Coord3D start = *obj->getPosition();
	start.z = to->z;
	if (ahead > 0.0f)
	{
		const Coord3D *nose = obj->getUnitDirectionVector2D();
		Coord3D brake = start;
		brake.x += nose->x * ahead;
		brake.y += nose->y * ahead;
		path->prependNode( &brake, LAYER_GROUND );
	}
	path->prependNode( &start, LAYER_GROUND );

	static const Int straightOn = RA3WeaponStatuses::statusIndex( "DO_NOT_AVOID_TALLBUILDING" );
	const Bool straight = straightOn >= 0 && RA3WeaponStatuses::isOn( obj, straightOn );
	PathNode *node = path->getFirstNode();
	for (Int looks = 20; node != nullptr && node->getNext() != nullptr && looks >= 0; --looks)
	{
		Coord3D round[3];
		if (straight || !ra3RoundTallBuilding( node, node->getNext(), through, round ))
		{
			node = node->getNext();
			continue;
		}
		for (Int i = 2; i >= 0; --i)
		{
			PathNode *point = newInstance(PathNode);
			point->setPosition( &round[i] );
			point->setLayer( LAYER_GROUND );
			node->append( point );
		}
	}
	for (node = path->getFirstNode(); node->getNext() != nullptr; node = node->getNext())
		node->setNextOptimized( node->getNext() );
	path->markOptimized();
	if (TheGlobalData->m_debugAI == AI_DEBUG_PATHS)
		setDebugPath( path );
	return path;
}
