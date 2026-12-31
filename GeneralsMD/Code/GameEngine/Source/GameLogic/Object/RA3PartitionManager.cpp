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

// RA3PartitionManager.cpp -- see RA3PartitionManager.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include <algorithm>
#include <cmath>

#include "Common/GameUtility.h"
#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "Common/MapObject.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/SageEnums.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/RA3MovementSpecialPower.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/LogicRandomValue.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3GeometryInfo.h"
#include "GameLogic/RA3PartitionManager.h"
#include "Common/SageGame.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/RA3PushGame.h"
#include "GameLogic/RA3ShapeTest.h"
#include "GameLogic/RA3Scripts.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/ZHPartitionManager.h"
#include "GameClient/RA3VisualSettings6.h"

//-------------------------------------------------------------------------------------------------
PartitionManager *PartitionManager::create()
{
	if (TheGlobalData && TheGlobalData->m_ra3Only)
		return NEW RA3PartitionManager;
	return NEW ZHPartitionManager;
}

RA3PartitionManager *RA3PartitionManager::get()
{
	return TheGlobalData && TheGlobalData->m_ra3Only ? static_cast<RA3PartitionManager *>( ThePartitionManager ) : nullptr;
}

// Each set to 1: that part as PartitionManager has it, as before
static Bool isSet( const char *value )
{
	return value != nullptr && value[0] == '1';
}

static Bool oldQueries() { return isSet( CSE_LOGIC_ENV("CSE_RA3_PART_QUERY_OLD") ); }
static Bool oldProps() { return !Sage::isRedAlert3Family() || isSet( CSE_LOGIC_ENV("CSE_RA3_PART_PROPS_OLD") ); }
static Bool oldSight() { return isSet( CSE_LOGIC_ENV("CSE_RA3_PART_SIGHT_OLD") ); }
static Bool oldShapes() { return isSet( CSE_LOGIC_ENV("CSE_RA3_PART_GEOM_OLD") ); }
static Bool oldContacts() { return isSet( CSE_LOGIC_ENV("CSE_RA3_PART_CONTACT_OLD") ); }
static Bool oldCover() { return !Sage::isRedAlert3Family() || isSet( CSE_LOGIC_ENV("CSE_RA3_CELL_COVER_OLD") ); }
static Bool oldLineOfSight() { return isSet( CSE_LOGIC_ENV("CSE_RA3_PART_LOS_OLD") ); }

//-------------------------------------------------------------------------------------------------
RA3PartitionManager::~RA3PartitionManager()
{
	PartitionCell::setNeverSeenStatus( CELLSHROUD_SHROUDED );
	for( PartitionData *data = m_moduleList; data; data = data->getNext() )
	{
		delete static_cast<Entry *>( data->friend_getIndexEntry() );
		data->friend_setIndexEntry( nullptr );
	}
}

//-------------------------------------------------------------------------------------------------
Bool RA3PartitionManager::hasNeverSeenStatus()
{
	return Sage::isRedAlert3Family() && !isSet( CSE_LOGIC_ENV("CSE_RA3_SHROUD_UNSEEN_OLD") );
}

/// (993F50 -> D074A4, 98FEF0, E2) W3DDeviceSettings' DefaultShroudStatus: 0 FOGGED (the game's data, and the schema's without one), 1 CLEAR, 3 SHROUDED
static CellShroudStatus neverSeenStatus()
{
	if( !RA3PartitionManager::hasNeverSeenStatus() )
		return CELLSHROUD_SHROUDED;
	const RA3VisualSettings6::W3DDeviceSettingsSpec &device = RA3VisualSettings6::w3dDeviceSettings();
	switch( device.valid ? device.defaultShroudStatus : 0 )
	{
		case 1: return CELLSHROUD_CLEAR;
		case 3: return CELLSHROUD_SHROUDED;
		default: return CELLSHROUD_FOGGED;
	}
}

//-------------------------------------------------------------------------------------------------
/// (6234A0, E1) the shroud's cells over all of the map's areas (each with the ground's height in its middle: 9939D0, 4D5420), the
/// queries' trees over the area that is on
void RA3PartitionManager::init()
{
	PartitionCell::setNeverSeenStatus( neverSeenStatus() );
	PartitionManager::init();
	m_contactsDone = FALSE;
	m_ground.clear();
	if( TheTerrainLogic == nullptr )
		return;
	m_ground.reserve( m_totalCellCount );
	for( Int y = 0; y < m_cellCountY; ++y )
	{
		for( Int x = 0; x < m_cellCountX; ++x )
			m_ground.push_back( TheTerrainLogic->getGroundHeight( (x + 0.5f) * m_cellSize + m_worldExtents.lo.x,
				(y + 0.5f) * m_cellSize + m_worldExtents.lo.y ) );
	}
	noteMapArea();
}

//-------------------------------------------------------------------------------------------------
void RA3PartitionManager::noteMapArea()
{
	Region3D area;
	TheTerrainLogic->getExtent( &area );
	m_tree.setRegion( area );

	// (992920, 991630, E1) a cell whose middle is not in that area is black to all, whoever looks (98FEF0, 9903B0: a cell's +50); then the local
	// player's shroud anew (992120). CSE_RA3_BORDER_SHROUD_OLD=1: the cells know nothing of it
	if( !Sage::isRedAlert3Family() || isSet( CSE_LOGIC_ENV("CSE_RA3_BORDER_SHROUD_OLD") ) )
		return;
	Bool changed = FALSE;
	for( Int i = 0; i < m_totalCellCount; ++i )
	{
		PartitionCell &cell = m_cells[i];
		const Real x = ((Real)cell.getCellX() + 0.5f) * m_cellSize + m_worldExtents.lo.x, y = ((Real)cell.getCellY() + 0.5f) * m_cellSize + m_worldExtents.lo.y;
		const Bool outside = !(x > area.lo.x && x < area.hi.x && y > area.lo.y && y < area.hi.y);
		if( outside == cell.isOutside() )
			continue;
		cell.setOutside( outside );
		changed = TRUE;
		for( Int player = 0; player < MAX_PLAYER_COUNT; ++player )
			cell.invalidateShroudedStatusForAllCois( player );
	}
	if( changed && rts::getObservedOrLocalPlayer() != nullptr )
		refreshShroudForLocalPlayer();
}

//-------------------------------------------------------------------------------------------------
/// (4F81F0, E1) the trees (995250), then the collisions (999000); the cells and the undone looks after them
void RA3PartitionManager::update()
{
	if( !m_contactsDone )
	{
		m_tree.update();
		if( !oldContacts() )
			m_contacts.update();
	}
	PartitionManager::update();
	m_contactsDone = FALSE;
}

void RA3PartitionManager::updateContacts()
{
	m_tree.update();
	m_contacts.update();
	// (7C8940: a ram hears of its contacts as anything else does.) Its own pair looked at once more was for the contacts by cells.
	// CSE_RA3_RAM_SWEEP_OLD=1: after these too
	if( oldContacts() || Sage::tiberiumGame() || isSet( CSE_LOGIC_ENV("CSE_RA3_RAM_SWEEP_OLD") ) )
		RA3MovementSpecialPower::ra3SweepRams();
	m_contactsDone = TRUE;
}

Bool RA3PartitionManager::hasOwnContacts()
{
	return !oldContacts();
}

Bool RA3PartitionManager::findsContactsByCells() const
{
	return oldContacts();
}

//-------------------------------------------------------------------------------------------------
/// neither the trees nor the contacts are in a saved game: everything is put in anew where it is now
void RA3PartitionManager::loadPostProcess()
{
	PartitionManager::loadPostProcess();
	noteMapArea();
	m_contacts.rebuild();
}

//-------------------------------------------------------------------------------------------------
/// 6FC830 (E1): the queries find no INERT object (KindOf 89), nor a projectile (26) but a SMALL_MISSILE (53)
void RA3PartitionManager::onRegistered( PartitionData *data )
{
	Object *obj = data->getObject();
	Entry *entry = NEW Entry();
	if( !obj->isKindOf( KINDOF_INERT ) && (!obj->isKindOf( KINDOF_PROJECTILE ) || obj->isKindOf( KINDOF_SMALL_MISSILE )) )
		entry->node = m_tree.add( obj );
	entry->player = obj->getControllingPlayer();
	if( RA3ContactManager::takesPart( obj ) )
		entry->body = m_contacts.add( obj );
	data->friend_setIndexEntry( entry );
}

void RA3PartitionManager::onUnregister( PartitionData *data )
{
	Entry *entry = static_cast<Entry *>( data->friend_getIndexEntry() );
	if( entry == nullptr )
		return;
	if( entry->node )
		m_tree.remove( entry->node );
	if( entry->body )
		m_contacts.remove( entry->body );
	delete entry;
	data->friend_setIndexEntry( nullptr );
}

void RA3PartitionManager::onMoved( PartitionData *data )
{
	Entry *entry = static_cast<Entry *>( data->friend_getIndexEntry() );
	if( entry == nullptr )
		return;
	if( entry->node )
		m_tree.noteMoved( entry->node );
	if( entry->body )
		m_contacts.noteMoved( entry->body );
}

Bool RA3PartitionManager::findsNewborn()
{
	return RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !isSet( CSE_LOGIC_ENV("CSE_RA3_PART_BIRTH_OLD") );
}

void RA3PartitionManager::madeAt( Object *obj, const Coord3D &at )
{
	PartitionData *data = obj->friend_getPartitionData();
	const Entry *entry = data != nullptr ? static_cast<const Entry *>( data->friend_getIndexEntry() ) : nullptr;
	if( entry != nullptr && entry->node && findsNewborn() )
		m_tree.putAt( entry->node, at );
}

Bool RA3PartitionManager::touchesNothing( Object *obj )
{
	if( Sage::tiberiumGame() || isSet( CSE_LOGIC_ENV("CSE_RA3_TOUCH_NOTHING_OLD") ) )
		return FALSE;
	PartitionData *data = obj->friend_getPartitionData();
	Entry *entry = data != nullptr ? static_cast<Entry *>( data->friend_getIndexEntry() ) : nullptr;
	if( entry != nullptr && entry->body )
	{
		m_contacts.remove( entry->body );
		entry->body = nullptr;
	}
	return TRUE;
}

/// (7AF1F0, E1) it is another player's: it is taken out and put in anew at once, so it is the first of all, whatever its tree is. The same player's whose
/// tree is another one (its team has relations of its own now) goes over with an update (994E50) and keeps its place among all.
/// CSE_RA3_TREE_OWNER_OLD=1: so does another player's
void RA3PartitionManager::onOwnerMayChange( PartitionData *data )
{
	Entry *entry = static_cast<Entry *>( data->friend_getIndexEntry() );
	if( entry == nullptr || entry->node == nullptr )
		return;
	Object *obj = entry->node->object;
	const Player *player = obj->getControllingPlayer();
	const Bool changed = player != entry->player;
	entry->player = player;
	if( !changed || !Sage::isRedAlert3Family() || isSet( CSE_LOGIC_ENV("CSE_RA3_TREE_OWNER_OLD") ) )
	{
		if( entry->node->tree != RA3PartitionTree::treeOf( obj ) )
			m_tree.noteMoved( entry->node );
		return;
	}
	m_tree.remove( entry->node );
	entry->node = m_tree.add( obj );
}

//-------------------------------------------------------------------------------------------------
/** The original's queries are about a place: a caller that is an object has its own radius put to theirs and itself left out by a filter.
	* Here it is done for him, as PartitionManager's callers expect it. The original's measures: 0 and 2 the centres, 1 and 3 less the
	* object's bounding circle and sphere (CB85E0) */
//-------------------------------------------------------------------------------------------------
static RA3PartitionTree::Query queryOf( const Object *obj, const Coord3D *pos, Real maxDist, DistanceCalculationType dc, PartitionFilter **filters )
{
	RA3PartitionTree::Query query;
	query.pos = obj != nullptr ? *obj->getPosition() : *pos;
	query.radius = maxDist;
	query.filters = filters;
	query.except = obj;
	query.box = nullptr;
	query.props = oldProps();
	for( PartitionFilter **filter = filters; filter != nullptr && *filter != nullptr && !query.props; ++filter )
		query.props = (*filter)->takesProps();		// (76C230 no, 7A8B70 yes)
	switch( dc )
	{
		case FROM_CENTER_3D:
			query.measure = RA3PartitionTree::CENTER_3D;
			break;
		case FROM_BOUNDINGSPHERE_2D:
			query.measure = RA3PartitionTree::CIRCLE;
			if( obj != nullptr )
				query.radius += obj->getGeometryInfo().getBoundingCircleRadius();
			break;
		case FROM_BOUNDINGSPHERE_3D:
			query.measure = RA3PartitionTree::SPHERE;
			if( obj != nullptr )
			{
				query.pos.z += obj->getGeometryInfo().getZDeltaToCenterPosition();
				query.radius += obj->getGeometryInfo().getBoundingSphereRadius();
			}
			break;
		default:
			query.measure = RA3PartitionTree::CENTER_2D;
			break;
	}
	return query;
}

//-------------------------------------------------------------------------------------------------
void RA3PartitionManager::findInRange( const Object *obj, const Coord3D *pos, Real maxDist, DistanceCalculationType dc, PartitionFilter **filters,
	IterOrderType order, SimpleObjectIterator *iter )
{
	if( oldQueries() )
	{
		PartitionManager::findInRange( obj, pos, maxDist, dc, filters, order, iter );
		return;
	}
	std::vector<RA3PartitionTree::Found> found;
	m_tree.findInRange( queryOf( obj, pos, maxDist, dc, filters ), found );
	if( order == ITER_SORTED_NEAR_TO_FAR || order == ITER_SORTED_FAR_TO_NEAR )
		RA3PartitionTree::sort( found, order == ITER_SORTED_FAR_TO_NEAR );
	for( size_t i = found.size(); i-- > 0; )	// (the iterator takes each in at its head)
	{
		Object *other = found[i].object;
		iter->insert( other, obj != nullptr ? getDistanceSquared( obj, other, dc ) : getDistanceSquared( other, pos, dc ) );
	}
	if( order == ITER_SORTED_CHEAP_TO_EXPENSIVE || order == ITER_SORTED_EXPENSIVE_TO_CHEAP )
		iter->sort( order );
}

//-------------------------------------------------------------------------------------------------
Object *RA3PartitionManager::findClosest( const Object *obj, const Coord3D *pos, Real maxDist, DistanceCalculationType dc, PartitionFilter **filters,
	Real *closestDist, Coord3D *closestVec )
{
	if( oldQueries() )
		return PartitionManager::findClosest( obj, pos, maxDist, dc, filters, closestDist, closestVec );
	Object *closest = m_tree.findClosest( queryOf( obj, pos, maxDist, dc, filters ) );
	Real distSqr = maxDist * maxDist;
	Coord3D vec;
	vec.x = vec.y = vec.z = maxDist;
	if( closest != nullptr )
	{
		if( obj != nullptr )
		{
			distSqr = getDistanceSquared( obj, closest, dc, &vec );
		}
		else
		{
			distSqr = getDistanceSquared( closest, pos, dc, &vec );
			vec.x = -vec.x;
			vec.y = -vec.y;
			vec.z = -vec.z;
		}
	}
	if( closestDist != nullptr )
		*closestDist = (Real)sqrtf( distSqr );
	if( closestVec != nullptr )
		*closestVec = vec;
	return closest;
}

//-------------------------------------------------------------------------------------------------
void RA3PartitionManager::findInBox( const Region2D &box, PartitionFilter **filters, std::vector<Object *> &found ) const
{
	const Coord3D nowhere = { 0.0f, 0.0f, 0.0f };
	RA3PartitionTree::Query query = queryOf( nullptr, &nowhere, 0.0f, FROM_CENTER_2D, filters );
	query.box = &box;
	std::vector<RA3PartitionTree::Found> those;
	m_tree.findInBox( query, those );
	for( const RA3PartitionTree::Found &one : those )
		found.push_back( one.object );
}

Object *RA3PartitionManager::findClosestInBox( const Coord3D &at, const Region2D &box, Real radius, PartitionFilter **filters ) const
{
	RA3PartitionTree::Query query = queryOf( nullptr, &at, radius, FROM_BOUNDINGSPHERE_2D, filters );
	query.box = &box;
	return m_tree.findClosest( query );
}

//-------------------------------------------------------------------------------------------------
/// 996FC0 (E1): the one that came last first
SimpleObjectIterator *RA3PartitionManager::iterateAllObjects( PartitionFilter **filters )
{
	if( oldQueries() )
		return PartitionManager::iterateAllObjects( filters );
	std::vector<Object *> all;
	for( const RA3PartitionTree::Node *node = m_tree.getFirst(); node; node = node->nextOfAll )
	{
		PartitionFilter **filter = filters;
		while( filter && *filter && (*filter)->allow( node->object ) )
			++filter;
		if( filter == nullptr || *filter == nullptr )
			all.push_back( node->object );
	}
	SimpleObjectIterator *iter = newInstance( SimpleObjectIterator );
	for( size_t i = all.size(); i-- > 0; )
		iter->insert( all[i] );
	return iter;
}

//-------------------------------------------------------------------------------------------------
Bool RA3PartitionManager::geomCollidesWithGeom( const Coord3D *pos1, const GeometryInfo &geom1, Real angle1, const Coord3D *pos2,
	const GeometryInfo &geom2, Real angle2 ) const
{
	if( oldShapes() )
		return PartitionManager::geomCollidesWithGeom( pos1, geom1, angle1, pos2, geom2, angle2 );
	return RA3ShapeTest::geometriesTouch( geom1, *pos1, angle1, geom2, *pos2, angle2 );
}

/// 7ABC50, 7D3BE0, 7D5BD0, 7D8F00 (E1) ask 6FBE70 with 0: whether they touch where they are, NO_COLLIDE or not
Bool RA3PartitionManager::isColliding( const Object *a, const Object *b ) const
{
	if( oldShapes() )
		return PartitionManager::isColliding( a, b );
	return a != nullptr && b != nullptr && RA3ShapeTest::objectsTouch( a, b );
}

//-------------------------------------------------------------------------------------------------
Bool RA3PartitionManager::isClearLineOfSightTerrain( const Object *obj, const Coord3D &objPos, const Object *other, const Coord3D &otherPos )
{
	if( oldLineOfSight() )
		return PartitionManager::isClearLineOfSightTerrain( obj, objPos, other, otherPos );
	Coord3D from = objPos, to = otherPos;
	if( obj )
	{
		from = *obj->getPosition();
		from.z += obj->getGeometryInfo().getMaxHeightAbovePosition();
	}
	if( other )
	{
		to = *other->getPosition();
		to.z += other->getGeometryInfo().getMaxHeightAbovePosition();
	}
	// 5BA910: from the end of the lower x, then of the lower y
	return to.x > from.x || (to.x == from.x && to.y > from.y) ? isClearOver( from, to ) : isClearOver( to, from );
}

//-------------------------------------------------------------------------------------------------
/// 85F0C0 (E1), for 85FE30: whether the line through the two points, endless both ways, goes through the bridge's deck; along the deck's
/// plane the original takes the first point's y for how far, and so do we
static Bool crossesDeck( Bridge *bridge, const Coord3D &from, const Coord3D &to )
{
	const BridgeInfo &info = *bridge->peekBridgeInfo();
	const Coord3D &p = info.fromLeft, &q = info.fromRight, &r = info.toLeft;
	const Coord3D u = { q.x - p.x, q.y - p.y, q.z - p.z }, v = { r.x - p.x, r.y - p.y, r.z - p.z };
	const Coord3D n = { u.y * v.z - u.z * v.y, u.z * v.x - u.x * v.z, u.x * v.y - u.y * v.x };
	const Coord3D way = { to.x - from.x, to.y - from.y, to.z - from.z };
	const Real along = n.x * way.x + n.y * way.y + n.z * way.z;
	const Real part = along == 0.0f ? from.y : (n.x * (p.x - from.x) + n.y * (p.y - from.y) + n.z * (p.z - from.z)) / along;
	Coord3D at = { from.x + way.x * part, from.y + way.y * part, from.z + way.z * part };
	return bridge->isPointOnBridge( &at );
}

//-------------------------------------------------------------------------------------------------
/** 8E6F60 (E1): from cell to cell of the height map, 10 a cell, the start's but not the end's: the highest of the cell's four corners not
	* more than 0.5 over the line there, and no bridge's deck over that ground between the line at this cell and at the next; in one cell
	* both ends on the same layer; an end off the map ends the walk. After less than 5 cells and over 50 up or down no deck at all in the
	* line's way. Not here: 690BB0's layers of roofs and walls (17 and up) and 692290's, which our maps have not got */
//-------------------------------------------------------------------------------------------------
Bool RA3PartitionManager::isClearOver( const Coord3D &from, const Coord3D &to ) const
{
	const Int startX = -(Int)(from.x * -0.1f), startY = -(Int)(from.y * -0.1f);
	const Int endX = -(Int)(to.x * -0.1f), endY = -(Int)(to.y * -0.1f);
	const Int wayX = endX >= startX ? endX - startX : startX - endX, wayY = endY >= startY ? endY - startY : startY - endY;
	const Int signX = endX >= startX ? 1 : -1, signY = endY >= startY ? 1 : -1;
	const Bool byX = wayX >= wayY;
	const Int steps = byX ? wayX : wayY, across = byX ? wayY : wayX;
	if( steps == 0 )
	{
		const Coord3D over = { from.x, from.y, to.z };
		return TheTerrainLogic->getLayerForDestination( &from ) == TheTerrainLogic->getLayerForDestination( &over );
	}

	Region3D all;
	TheTerrainLogic->getExtentIncludingBorder( &all );
	const Int loX = REAL_TO_INT_FLOOR( all.lo.x / MAP_XY_FACTOR + 0.5f ), loY = REAL_TO_INT_FLOOR( all.lo.y / MAP_XY_FACTOR + 0.5f );
	const Int hiX = REAL_TO_INT_FLOOR( all.hi.x / MAP_XY_FACTOR + 0.5f ), hiY = REAL_TO_INT_FLOOR( all.hi.y / MAP_XY_FACTOR + 0.5f );
	const Real rise = (to.z - from.z) * (1.0f / (Real)steps);
	Real z = from.z;
	Int x = startX, y = startY, part = steps / 2;
	for( Int i = 0; i < steps; ++i )
	{
		if( x < loX || y < loY || x >= hiX - 1 || y >= hiY - 1 )
			break;
		const Real cornerX = x * MAP_XY_FACTOR, cornerY = y * MAP_XY_FACTOR;
		Real ground = TheTerrainLogic->getGroundHeight( cornerX, cornerY );
		ground = std::max( ground, TheTerrainLogic->getGroundHeight( cornerX + MAP_XY_FACTOR, cornerY ) );
		ground = std::max( ground, TheTerrainLogic->getGroundHeight( cornerX, cornerY + MAP_XY_FACTOR ) );
		ground = std::max( ground, TheTerrainLogic->getGroundHeight( cornerX + MAP_XY_FACTOR, cornerY + MAP_XY_FACTOR ) );
		if( ground > z + 0.5f )
			return FALSE;
		const Coord3D middle = { cornerX + 5.0f, cornerY + 5.0f, z };
		const PathfindLayerEnum layer = TheTerrainLogic->getLayerForDestination( &middle );
		if( layer != LAYER_GROUND )
		{
			const Real deck = TheTerrainLogic->getLayerHeight( middle.x, middle.y, layer );
			if( deck > ground && (deck > z) != (deck > z + rise) )
				return FALSE;
		}
		z += rise;
		part += across;
		if( part >= steps )
		{
			part -= steps;
			if( byX )
				y += signY;
			else
				x += signX;
		}
		if( byX )
			x += signX;
		else
			y += signY;
	}
	if( steps < 5 && fabs( from.z - to.z ) > 50.0f )
	{
		for( Bridge *bridge = TheTerrainLogic->getFirstBridge(); bridge; bridge = bridge->getNext() )
		{
			if( crossesDeck( bridge, from, to ) )
				return FALSE;
		}
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** 6FCD90 (E1), asked by 9903B0 of what has a ghost, an IMMOBILE object: DONT_HIDE_IF_FOGGED (KindOf 203) never hides, HIDE_IF_FOGGED (170)
	* always, a neutral one does not, another's does until it was seen. A mine is no exception */
//-------------------------------------------------------------------------------------------------
Bool RA3PartitionManager::isHiddenInFog( const Object *obj, Int playerIndex, Bool everSeen ) const
{
	if( oldSight() )
		return PartitionManager::isHiddenInFog( obj, playerIndex, everSeen );
	static const Sage::EnumName *s_kinds = nullptr;
	static Int s_never = -1, s_always = -1;
	if( s_kinds != Sage::KindOfNames )
	{
		s_kinds = Sage::KindOfNames;
		s_never = RA3GameObjectTemplate::kindOfBit( "DONT_HIDE_IF_FOGGED" );
		s_always = RA3GameObjectTemplate::kindOfBit( "HIDE_IF_FOGGED" );
	}
	const RA3GameObjectTemplate &t = RA3GameObjectTemplate::of( obj->getTemplate() );
	if( t.hasKindOfBit( s_never ) )
		return FALSE;
	if( !obj->isKindOf( KINDOF_IMMOBILE ) || t.hasKindOfBit( s_always ) )
		return TRUE;
	return !everSeen && ThePlayerList->getNthPlayer( playerIndex )->getRelationship( obj->getTeam() ) != NEUTRAL;
}

//-------------------------------------------------------------------------------------------------
/// 717F70 (E1): how high it is over the ground and its VisionInfo's ShroudClearingHeight (50 without one)
Real RA3PartitionManager::getEyeHeight( const Object *obj ) const
{
	if( oldSight() )
		return SightingInfo::CIRCLE_SIGHT;
	const Coord3D &at = *obj->getPosition();
	return at.z - TheTerrainLogic->getGroundHeight( at.x, at.y ) + RA3VisionInfo::of( obj->getTemplate() ).getShroudClearingHeight();
}

//-------------------------------------------------------------------------------------------------
/** 992160 / 992410 with one radius, 9917E0, 98FFD0 (E1): the radius in whole cells, up; each row out to where the circle was when it left
	* the row; at one cell the middle row is wider, a cross and not Zero Hour's three cells in a column. 9907D0 (E1): a cell the eyes are not
	* over is left out, by its middle's ground less that of the cell the looker is in (0 off the map). CIRCLE_SIGHT: Zero Hour's circle, a
	* look of CSE_RA3_PART_SIGHT_OLD or of a game saved before there were eye heights */
//-------------------------------------------------------------------------------------------------
/// (990830, 991C60) the rows of a circle that reaches so many cells out: how far the row goes to each side, and which it is, counted from the middle
template< class Row >
static void eachRowOfCircle( Int reach, Row row )
{
	Int x = 0, y = reach, d = 2 - 2 * reach;
	for( ;; )
	{
		if( d + y > 0 )
		{
			row( y == 0 && reach == 1 ? x + 1 : x, y );
			if( y == 0 )
				return;
			row( x, -y );
			--y;
			d += 1 - 2 * y;
		}
		if( x > d )
		{
			++x;
			d += 2 * x + 1;
		}
	}
}

//-------------------------------------------------------------------------------------------------
/// (98FFD0) those of a row that are on the map
void RA3PartitionManager::coverRow( Int fromX, Int toX, Int y, std::vector<PartitionCell *> &cells )
{
	for( Int x = std::max<Int>( fromX, 0 ); x <= toX && x < m_cellCountX; ++x )
		if( PartitionCell *cell = getCellAt( x, y ) )
			cells.push_back( cell );
}

/// (990A80) points half a cell apart over the box, from a corner; the cell of each
void RA3PartitionManager::coverBox( Real major, Real minor, const Coord3D &pos, Real angle, std::vector<PartitionCell *> &cells )
{
	const Real c = (Real)Cos( angle ), s = (Real)Sin( angle );
	const Real along = m_cellSize * c, across = m_cellSize * s;
	const Coord2D step = { along * 0.5f, across * 0.5f };			// to the next point of a row
	const Coord2D nextRow = { across * 0.5f, along * -0.5f };
	const Int points = (Int)ceil( m_cellSizeInv * major * 4.0 ), rows = (Int)ceil( m_cellSizeInv * minor * 4.0 );
	Coord2D rowAt = { (pos.x - c * major) - s * minor, (c * minor + pos.y) - s * major };
	for( Int j = 0; j < rows; ++j, rowAt.x += nextRow.x, rowAt.y += nextRow.y )
	{
		Coord2D at = rowAt;
		for( Int i = 0; i < points; ++i, at.x += step.x, at.y += step.y )
		{
			PartitionCell *cell = getCellAt( (Int)((at.x - m_worldExtents.lo.x) * m_cellSizeInv), (Int)((at.y - m_worldExtents.lo.y) * m_cellSizeInv) );
			if( cell != nullptr && std::find( cells.rbegin(), cells.rend(), cell ) == cells.rend() )
				cells.push_back( cell );
		}
	}
}

/** (993010, E1) the cells one covers. (Not here: its mark for one that reaches off the map, +249, which makes "seen whole" into "seen in part";
	* nothing of ours tells the two apart) */
Bool RA3PartitionManager::findCellsCovered( const GeometryInfo *whole, GeometryType type, Bool isSmall, Real major, Real minor, const Coord3D &pos,
	Real angle, std::vector<PartitionCell *> &cells )
{
	if( oldCover() )
		return FALSE;
	if( whole != nullptr )
		RA3GeometryInfo::asOneShape( *whole, type, major, minor );
	auto cellX = [this]( Real x ) { return (Int)((x - m_worldExtents.lo.x) * m_cellSizeInv); };
	auto cellY = [this]( Real y ) { return (Int)((y - m_worldExtents.lo.y) * m_cellSizeInv); };
	if( isSmall )
	{
		const Real reach = std::min<Real>( major, m_cellSize * 0.5f );
		const Int loX = cellX( pos.x - reach ), loY = cellY( pos.y - reach );
		const Int hiX = std::min<Int>( cellX( pos.x + reach ), loX + 1 ), hiY = std::min<Int>( cellY( pos.y + reach ), loY + 1 );
		for( Int y = loY; y <= hiY; ++y )
			coverRow( loX, hiX, y, cells );
		return TRUE;
	}
	if( type == GEOMETRY_BOX )
	{
		coverBox( major, minor, pos, angle, cells );
		return TRUE;
	}
	const Int atX = cellX( pos.x ), atY = cellY( pos.y ), reach = (Int)ceil( m_cellSizeInv * major ) - 1;		// (990CA0)
	if( reach < 1 )
		coverRow( atX, atX, atY, cells );
	else
		eachRowOfCircle( reach, [&]( Int half, Int row ) { coverRow( atX - half, atX + half, atY + row, cells ); } );
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3PartitionManager::lookAround( Real centerX, Real centerY, Real radius, PlayerMaskType playerMask, Real eyeHeight, Bool look )
{
	if( eyeHeight == SightingInfo::CIRCLE_SIGHT )
	{
		if( look )
			PartitionManager::doShroudReveal( centerX, centerY, radius, playerMask, eyeHeight );
		else
			PartitionManager::undoShroudReveal( centerX, centerY, radius, playerMask, eyeHeight );
		return;
	}
	const Int cells = worldToCellDist( radius );
	if( cells < 0 || playerMask == 0 )
		return;
	std::vector<Int> players;
	for( Int i = ThePlayerList->getPlayerCount() - 1; i >= 0; --i )
	{
		if( BitIsSet( playerMask, ThePlayerList->getNthPlayer( i )->getPlayerMask() ) )
			players.push_back( i );
	}
	Int atX, atY;
	worldToCell( centerX, centerY, &atX, &atY );
	// (993010, 992960, E1) toward 0: from less than a cell off the map's low edges it looks out of the first cell. CSE_RA3_LOOK_CELL_OLD=1: from the one before
	if( Sage::isRedAlert3Family() && !isSet( CSE_LOGIC_ENV("CSE_RA3_LOOK_CELL_OLD") ) )
	{
		atX = (Int)((centerX - m_worldExtents.lo.x) * m_cellSizeInv);
		atY = (Int)((centerY - m_worldExtents.lo.y) * m_cellSizeInv);
	}
	const Real ground = getCellAt( atX, atY ) != nullptr ? m_ground[atY * m_cellCountX + atX] : 0.0f;

	eachRowOfCircle( cells, [&]( Int half, Int up )
	{
		const Int y = atY + up;
		for( Int x = atX - half; x <= atX + half; ++x )
		{
			PartitionCell *cell = getCellAt( x, y );
			if( cell == nullptr || !(eyeHeight > m_ground[y * m_cellCountX + x] - ground) )
				continue;
			for( Int player : players )
			{
				if( look )
					cell->addLooker( player );
				else
					cell->removeLooker( player );
			}
		}
	} );
}

//-------------------------------------------------------------------------------------------------
/// a look without eyes (a script's, a shot's): over everything, or with CSE_RA3_PART_SIGHT_OLD a circle
static Real sightOf( Real eyeHeight )
{
	return eyeHeight == PartitionManager::UNLIMITED_EYE_HEIGHT && oldSight() ? SightingInfo::CIRCLE_SIGHT : eyeHeight;
}

void RA3PartitionManager::doShroudReveal( Real centerX, Real centerY, Real radius, PlayerMaskType playerMask, Real eyeHeight )
{
	lookAround( centerX, centerY, radius, playerMask, sightOf( eyeHeight ), TRUE );
}

void RA3PartitionManager::undoShroudReveal( Real centerX, Real centerY, Real radius, PlayerMaskType playerMask, Real eyeHeight )
{
	lookAround( centerX, centerY, radius, playerMask, sightOf( eyeHeight ), FALSE );
}

/// 992DF0, 992BC0 (E1): undone by the first update after UnlookPersistDuration, as it was looked
void RA3PartitionManager::queueUndoShroudReveal( Real centerX, Real centerY, Real radius, PlayerMaskType playerMask, Real eyeHeight )
{
	PartitionManager::queueUndoShroudReveal( centerX, centerY, radius, playerMask, sightOf( eyeHeight ) );
}

void RA3PartitionManager::undoSight( const SightingInfo &sight )
{
	lookAround( sight.m_where.x, sight.m_where.y, sight.m_howFar, sight.m_forWhom, sight.m_eyeHeight, FALSE );
}

//-------------------------------------------------------------------------------------------------
Bool PartitionFilterRA3AutoAcquire::appliesTo(const Object *shooter)
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_AUTOACQ_KIND_OLD");
	return shooter != nullptr && RA3GameObjectTemplate::of(shooter->getTemplate()).hasKindOf() && RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

//-----------------------------------------------------------------------------
PartitionFilterRA3AutoAcquire::PartitionFilterRA3AutoAcquire(const Object *shooter) :
	m_on(appliesTo(shooter)),
	m_shooterMay(false),
	m_notAutoBit(-1),
	m_byAIBit(-1)
{
	if (!m_on)
		return;
	// the bits and the status's index, once for each game's tables (Sage::KindOfNames / ObjectStatusNames are the current
	// game's: Common/SageGame.h selectGame)
	static const Sage::EnumName *s_kinds = nullptr;
	static const Sage::EnumName *s_statuses = nullptr;
	static Int s_notAuto = -1, s_byAI = -1, s_forceAttackMoving = -1;
	if (s_kinds != Sage::KindOfNames)
	{
		s_kinds = Sage::KindOfNames;
		s_notAuto = RA3GameObjectTemplate::kindOfBit("NOT_AUTOACQUIRABLE");
		s_byAI = RA3GameObjectTemplate::kindOfBit("AUTO_ACQUIRABLE_BY_AI");
	}
	if (s_statuses != Sage::ObjectStatusNames)
	{
		s_statuses = Sage::ObjectStatusNames;
		s_forceAttackMoving = RA3WeaponStatuses::statusIndex("FORCE_ATTACK_MOVING");
	}
	m_notAutoBit = s_notAuto;
	m_byAIBit = s_byAI;
	// 717540: AGGRESSIVE (the StancesBehavior's +0x38 == 1: our AI keeps the stance its StancesBehavior sets, GUARD without
	// one) or status 143 (a force attack-move under way: SageAIAttackMoveToState, 80C1E0) or the scripts' allowance (Object +0x4DD, a
	// player's +0x109: RA3Scripts, 57B170, 584220, 5841B0)
	const RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(shooter);
	m_shooterMay = (ai != nullptr && ai->getRA3Stance() == RA3AIUpdateInterface::RA3_STANCE_AGGRESSIVE)
		|| RA3WeaponStatuses::isOn(shooter, s_forceAttackMoving) || RA3Scripts::mayAutoAcquire(shooter);
}

//-----------------------------------------------------------------------------
Bool PartitionFilterRA3AutoAcquire::allow( Object *other )
{
	// C1CC34 (6FE340: KindOf 128 not set -> taken) or, with the allowance, BEF940 (6DE760: 230 set -> taken, else 128 set ->
	// refused)
	const ThingTemplate *t = other->getTemplate();
	if (!RA3GameObjectTemplate::of(t).hasKindOfBit(m_notAutoBit))
		return true;
	return m_shooterMay && RA3GameObjectTemplate::of(t).hasKindOfBit(m_byAIBit);
}

//-------------------------------------------------------------------------------------------------
Bool RA3PartitionManager::isTiberium( const Object *obj )
{
	const RA3GameObjectTemplate &t = RA3GameObjectTemplate::of( obj->getTemplate() );
	return t.hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_HARVESTABLE ) || t.hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_TIBERIUM_FIELD );
}

//-------------------------------------------------------------------------------------------------
PartitionFilter *RA3PartitionManager::newAutoAcquireFilter( const Object *shooter ) const
{
	return PartitionFilterRA3AutoAcquire::appliesTo( shooter ) ? NEW PartitionFilterRA3AutoAcquire( shooter ) : nullptr;
}

//-------------------------------------------------------------------------------------------------
/// CustomSageEngine (rules 4; IDA round 28 A 6.6, e4_r28): Red Alert 3's contact manager reports the pair from farther off
/// (RA3Push::contactBound: the shapes swept along their steps); their shapes apart, only their physics' onCollide
/// (the push's response, RA3Push::onCollide), each way. CSE_RA3_CONTACT_BOUND_OLD=1: not
Bool RA3PartitionManager::isNearContact( Object *a, Object *b ) const
{
	return RA3Push::contactBound( a, b );
}

/// (CSE_RA3_PART_CONTACT_OLD=1 only: the contacts by cells. RA3ContactManager's are its own)
void RA3PartitionManager::onNearContact( Object *ra, Object *rb ) const
{
	Coord3D loc = *ra->getPosition(), nrm = *rb->getPosition();
	loc.x = (loc.x + nrm.x) * 0.5f;
	loc.y = (loc.y + nrm.y) * 0.5f;
	loc.z = (loc.z + nrm.z) * 0.5f;
	nrm.x -= ra->getPosition()->x;
	nrm.y -= ra->getPosition()->y;
	nrm.z = 0.0f;
	const Real len = (Real)sqrt( (double)(nrm.x * nrm.x + nrm.y * nrm.y) );
	if (len > 0.0f)
	{
		nrm.x /= len;
		nrm.y /= len;
	}
	onContact( ra, rb );
	ra->getPhysics()->onCollide( rb, &loc, &nrm );
	nrm.x = -nrm.x;
	nrm.y = -nrm.y;
	nrm.z = -nrm.z;
	if (!ra->isDestroyed() && !rb->isDestroyed() && rb->getPhysics() != nullptr)
		rb->getPhysics()->onCollide( ra, &loc, &nrm );
}

//-------------------------------------------------------------------------------------------------
/// CustomSageEngine (rules 4, E258 12-14, RAM_COLLIDE_FIRE: R51-68, 7C8940 the MovementSpecialPower's collide interface, E2) a ram's
/// contact, each way (nothing unless a ram is armed: RA3MovementAbilityUpdate::ra3OnContact)
void RA3PartitionManager::onContact( Object *a, Object *b ) const
{
	RA3MovementSpecialPower::ra3OnContact( a, b );
	RA3MovementSpecialPower::ra3OnContact( b, a );
}

//-------------------------------------------------------------------------------------------------
/// CustomSageEngine (rules 4, E269 12-16, the fifth cycle's no. 5: RAM_CONTACT_PAIR; R52A-7, D0_result 3-B) the armed rams' own pairs the
/// cells did not bring into the list (nothing while no ram is armed, or with CSE_RA3_RAM_CONTACT_PAIR_OLD=1)
void RA3PartitionManager::afterContacts() const
{
	if( !m_contactsDone )
		RA3MovementSpecialPower::ra3SweepRams();
}

//-------------------------------------------------------------------------------------------------
/// CustomSageEngine (rules 4, E88 11-29, R41C-5; 8642C0's filter (refuses KindOf 105), E2; 72E6C0, E1) findPositionAround's object test does
/// not see an object of IGNORED_IN_FINDPOSITIONAROUND (105: the Nanoswarm Hive's dome). CSE_RA3_FINDPOS_IGNORE_OLD=1: it does,
/// as before
Bool RA3PartitionManager::isNoBlocker( const Object *obj )
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_FINDPOS_IGNORE_OLD");
	return !(v != nullptr && v[0] == '1') && RA3Pathfinder::ra3Rules4Game() && RA3GameObjectTemplate::of(obj->getTemplate()).hasKindOfBit( 105 );
}

//-------------------------------------------------------------------------------------------------
/// CustomSageEngine (rules 4, the dock package) its last rules-4 user, the dock's line, takes its bones now: noted once if a
/// rules-4 game still gets here (a contact weapon's spot, after isPathAvailable; Generals' dozers)
/// (GZ5 B, rules 4) by 6AF940, as the original asks last (8649FE); CSE_RA3_GZ_QUICK2_OLD=1: Generals' zones' quick path, noted once
Bool RA3PartitionManager::mayReach( const Object *obj, const AIUpdateInterface *ai, const Coord3D &pos ) const
{
	if( !RA3Pathfinder::ra3GZQuick2New() )
	{
		Pathfinder::GZTag gzTag( Pathfinder::GZT_PARTITION );	// (GZ5 gzreads)
		TheAI->pathfinder()->gzNoted( "PartitionManager::findPositionAround's quick path" );
		return TheAI->pathfinder()->clientSafeQuickDoesPathExist( ai->getPathfindLocoProps(), obj->getPosition(), &pos );
	}
	return RA3Pathfinder::get()->ra3QuickReach( "findPositionAround", obj, ai->getPathfindLocoProps(), obj->getPosition(), &pos );
}

//-------------------------------------------------------------------------------------------------
/// (995260, 992920, E1) the cells stay when the map's border is switched, only their region changes: they hold all of its areas
void RA3PartitionManager::getGridExtent( Region3D *extent ) const
{
	if (RA3Scripts::mapBordersOn())
		TheTerrainLogic->getMaximumPathfindExtent( extent );
	else
		TheTerrainLogic->getExtent( extent );
}

//-------------------------------------------------------------------------------------------------
/// (8645F0, E1: after its query) the caller's own two objects and those its flags leave out do not count; a unit is KindOf INFANTRY
/// or VEHICLE there (and CAVALRY, which nothing has). The original asks about the one that is to path there last of all
Bool RA3PartitionManager::isInTheWay( const Object *obj, const FindPositionOptions &options ) const
{
	if( obj == options.ignoreObject || isNoBlocker( obj ) )
		return FALSE;
	if( options.relationshipObject != nullptr )
	{
		const Bool enemy = options.relationshipObject->getRelationship( obj ) == ENEMIES;
		if( !enemy && BitIsSet( options.flags, FPF_IGNORE_TIBERIUM ) && isTiberium( obj ) )
			return FALSE;
		if( BitIsSet( options.flags, enemy ? FPF_IGNORE_ENEMY_UNITS : FPF_IGNORE_ALLY_OR_NEUTRAL_UNITS ) &&
			(obj->isKindOf( KINDOF_INFANTRY ) || obj->isKindOf( KINDOF_VEHICLE )) )
			return FALSE;
		if( BitIsSet( options.flags, enemy ? FPF_IGNORE_ENEMY_STRUCTURES : FPF_IGNORE_ALLY_OR_NEUTRAL_STRUCTURES ) &&
			obj->isKindOf( KINDOF_STRUCTURE ) )
			return FALSE;
	}
	return obj != options.sourceToPathToDest;
}

//-------------------------------------------------------------------------------------------------
/** (8645F0's middle, E1) no cliff on the ground, no impassable cell (690540: off the map's cells of 20, or its type 5), and the water as the
	* flags want it. As the original: FPF_WATER_ONLY never finds a place, for what is under water is refused next.
	* Not here: the original's flag 0x100 lets a cliff do; only the OCLs' USE_CLIFF sets it (7C0650), and no data has that. FPF_CLEAR_CELLS_ONLY
	* is ours, for the powers that put their target where one can go */
Bool RA3PartitionManager::groundWillDo( const Coord3D &pos, Int layer, const FindPositionOptions &options )
{
	const Bool onGround = layer == LAYER_GROUND;
	if( onGround && TheTerrainLogic->isCliffCell( pos.x, pos.y ) )
		return FALSE;

	const Bool clearOnly = BitIsSet( options.flags, FPF_CLEAR_CELLS_ONLY );
	const RA3Pathfinder *grid = RA3Pathfinder::get();
	if( grid != nullptr && grid->ra3Spot20Cells() && RA3Pathfinder::ra3Search23( CSE_LOGIC_ENV("CSE_RA3_FINDPOS_CELL20_OLD") ) )
	{
		const Int type = grid->ra3TypeAt( layer, pos );
		if( type < 0 || type == 5 || ( clearOnly && type != 0 ) )
			return FALSE;
	}
	else	// (CSE_RA3_FINDPOS_CELL20_OLD=1) by our cells of 10, as before
	{
		const PathfindCell *cell = TheAI->pathfinder()->getCell( (PathfindLayerEnum)layer, REAL_TO_INT_FLOOR( pos.x / PATHFIND_CELL_SIZE ),
			REAL_TO_INT_FLOOR( pos.y / PATHFIND_CELL_SIZE ) );
		if( cell == nullptr || cell->getType() == PathfindCell::CELL_IMPASSABLE || ( clearOnly && cell->getType() != PathfindCell::CELL_CLEAR ) )
			return FALSE;
	}

	if( BitIsSet( options.flags, FPF_IGNORE_WATER ) )
		return TRUE;
	return !BitIsSet( options.flags, FPF_WATER_ONLY ) && !( onGround && TheTerrainLogic->isUnderwater( pos.x, pos.y ) );
}

//-------------------------------------------------------------------------------------------------
/// (8645F0, E1) a ball of 5 there touches nothing that counts (its query looks 5.5 around, then 6DE4F0 asks the ball)
Bool RA3PartitionManager::isFree( const Coord3D &pos, Real angle, const FindPositionOptions &options )
{
	const GeometryInfo ball( GEOMETRY_SPHERE, TRUE, 5.0f, 5.0f, 5.0f );
	ObjectIterator *touched = iteratePotentialCollisions( &pos, ball, angle, true );
	MemoryPoolObjectHolder hold( touched );
	for( const Object *obj = touched->first(); obj; obj = touched->next() )
		if( isInTheWay( obj, options ) )
			return FALSE;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** (8645F0, E1) one place: on the ground, or with FPF_USE_HIGHEST_LAYER on the highest layer there and 1 above it; not more than maxZDelta higher or
	* lower than the centre; the ground as it should be; nothing in the way; and last whether the one who is to go there can (6AF940) */
Bool RA3PartitionManager::tryPosition( const Coord3D &center, Real dist, Real angle, const FindPositionOptions &options, Coord3D *result )
{
	Coord3D pos;
	pos.x = dist * Cos( angle ) + center.x;
	pos.y = dist * Sin( angle ) + center.y;
	PathfindLayerEnum layer = LAYER_GROUND;
	if( !BitIsSet( options.flags, FPF_USE_HIGHEST_LAYER ) )
		pos.z = TheTerrainLogic->getGroundHeight( pos.x, pos.y );
	else
	{
		pos.z = 99999.0f;
		layer = TheTerrainLogic->getHighestLayerForDestination( &pos );
		pos.z = TheTerrainLogic->getLayerHeight( pos.x, pos.y, layer ) + ( layer != LAYER_GROUND ? 1.0f : 0.0f );
	}
	if( fabs( pos.z - center.z ) > options.maxZDelta || !groundWillDo( pos, layer, options ) )
		return FALSE;
	if( !BitIsSet( options.flags, FPF_IGNORE_ALL_OBJECTS ) && !isFree( pos, angle, options ) )
		return FALSE;
	const Object *goer = options.sourceToPathToDest;
	const AIUpdateInterface *ai = goer ? goer->getAIUpdateInterface() : nullptr;
	if( ai != nullptr && !mayReach( goer, ai, pos ) )
		return FALSE;
	*result = pos;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/// 866350 (E1; CB1E0C = 5, CB1E18 = 2 pi): a centre off the map as it is; else ring by ring, 5 apart, each from the start angle out to
/// both sides, one try on the first
Bool RA3PartitionManager::findPositionAround( const Coord3D *center, const FindPositionOptions *options, Coord3D *result )
{
	if( center == nullptr || result == nullptr || options == nullptr )
		return FALSE;
	Region3D map;
	TheTerrainLogic->getMaximumPathfindExtent( &map );
	if( !map.containsWithin( center->asCoord2D() ) )
	{
		*result = *center;
		return TRUE;
	}
	const Real RING = 5.0f;
	const Real first = options->startAngle != RANDOM_START_ANGLE ? options->startAngle : GameLogicRandomValueReal( 0.0f, TWO_PI );
	for( Real radius = options->minRadius; radius <= options->maxRadius; radius += RING )
	{
		// (the first ring: one place)
		const Real step = radius == options->minRadius ? TWO_PI : (RING / (radius + 1.0f)) * (TWO_PI / 6.0f);
		const Int places = REAL_TO_INT_CEIL( (TWO_PI / step) / 2.0f );
		for( Int k = 0; k < places; ++k )
			if( tryPosition( *center, radius, first + step * k, *options, result ) ||
				( k > 0 && tryPosition( *center, radius, first - step * k, *options, result ) ) )
				return TRUE;
	}
	return FALSE;
}
