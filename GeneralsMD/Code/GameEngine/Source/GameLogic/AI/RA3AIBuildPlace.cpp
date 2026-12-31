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

// RA3AIBuildPlace.cpp -- Red Alert 3's skirmish AI: its bases, where a building goes, the ore mines (RA3AIBuild.h).
//
// A base is a construction yard and what stands round it, or a group of buildings that reach one another (8B5200). A building goes to the
// bases its SkirmishAIInformation takes (ConstructionBaseSelectionCriteria), the best first: four tries at each, one a frame (8D7390), on the
// side its BaseBuildingLocation says; a refinery to the nearest ore mine first (8C2370); in the end anywhere it may stand (8C2F10).

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/SageGame.h"

#include "GameLogic/RA3AIBuild.h"
#include "GameLogic/RA3AIPlayer.h"

#include "Common/BuildAssistant.h"
#include "Common/LogicSwitch.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/CC3BuildAssistant.h"
#include "Common/RA3BuildAssistant.h"
#include "Common/RA3GlobalSettings1C.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/LogicRandomValue.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3Orders.h"
#include "GameLogic/RA3Visibility.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/RA3AssistedPlacementBehavior.h"
#include "GameLogic/Module/RA3OreMinerBehavior.h"
#include "GameLogic/Module/RA3SpecialAbilityUpdate.h"
#include "GameLogic/Module/RA3SpecialPowerModule.h"
#include "GameLogic/Module/RA3StructureUnpackUpdate.h"
#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/SageFsm.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3ProjectedBuildabilityInfo.h"
#include "WWMath/DetMath.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <set>

using RA3AI::distance2;
using RA3AI::reportFrames;
using RA3AI::say;
using namespace RA3GlobalSettings1C;

namespace
{
enum Location { FRONT, SIDE, BACK, SPREAD, CENTER, DEFENSE, NEAR_RESOURCE_NODE };	///< SkirmishAIBaseLocation
enum Order { ANY_ORDER, PREFER_NEWEST, PREFER_LEAST_BUILDINGS, PREFER_MOST_BUILDINGS, PREFER_LAST_ATTACKED, PREFER_LEAST_ATTACKED, PREFER_CLOSEST };
const Int TRIES = 4;
const Real PART_OF_CIRCLE = 0.62831855f;	///< 36 degrees

Bool hasKind( const ThingTemplate *t, const char *kind ) { return RA3AIBuild::isKind( t, kind ); }

Object *living( ObjectID id )
{
	Object *o = TheGameLogic->findObjectByID( id );
	return o != nullptr && !o->isEffectivelyDead() ? o : nullptr;
}

/// (+288, template +60)
Real radiusOf( const Object *o ) { return o->getGeometryInfo().getBoundingCircleRadius(); }
Real radiusOf( const ThingTemplate *t ) { return t->getTemplateGeometryInfo().getBoundingCircleRadius(); }

/// (7DF7D0) the first area it lets its player build in; 0: none
Real buildRadius( const ThingTemplate *t )
{
	const RA3ProjectedBuildabilityInfo *info = RA3GameObjectTemplate::of( t ).getProjectedBuildability();
	return info != nullptr && !info->m_areas.empty() ? info->m_areas.front().radiusX : 0.0f;
}

Real square( const Coord3D &a, const Coord3D &b ) { return sqr( a.x - b.x ) + sqr( a.y - b.y ) + sqr( a.z - b.z ); }

Coord3D onGround( Real x, Real y )
{
	Coord3D at;
	at.set( x, y, TheTerrainLogic->getGroundHeight( x, y ) );
	return at;
}

/// (the terrain's slot 56, 5C6290, E1) all the borders the map has, whichever is in force. CSE_RA3_GRID_BORDER_OLD=1: that one
void wholeMap( Region3D &map )
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_GRID_BORDER_OLD");
	if (!Sage::isRedAlert3Family() || (old != nullptr && old[0] == '1'))
		TheTerrainLogic->getExtent( &map );
	else
		TheTerrainLogic->getMaximumPathfindExtent( &map );
}

/// 85DF00
Coord3D middleOfMap()
{
	Region3D map;
	wholeMap( map );
	return onGround( (map.lo.x + map.hi.x) * 0.5f, (map.lo.y + map.hi.y) * 0.5f );
}

Int bitsOf( UnsignedInt word )
{
	Int n = 0;
	for (; word != 0; word &= word - 1)
		++n;
	return n;
}

Bool wasHit( const Object *o, UnsignedInt seconds )
{
	const BodyModuleInterface *body = o->getBodyModule();
	const UnsignedInt *hit = body ? body->getLastDamageTimestamp() : nullptr;
	return hit != nullptr && *hit != 0xffffffff && *hit + seconds * LOGICFRAMES_PER_SECOND >= TheGameLogic->getFrame();
}

/// (CB85E0's way 1, 9946B0) how its queries measure: on the flat, to the bounding circle of what they look for
Real toCircle( const Coord3D &from, const Object *o )
{
	const Coord3D &at = *o->getPosition();
	return sqrtf( sqr( at.x - from.x ) + sqr( at.y - from.y ) ) - o->getGeometryInfo().getBoundingCircleRadius();
}

/// the nearest of those a test takes, by that; nullptr: none
template <class Test>
Object *nearestOf( const std::set<ObjectID> &ids, const Coord3D &from, Test test )
{
	Object *best = nullptr;
	Real least = FLT_MAX;
	for (const ObjectID id : ids)
	{
		Object *o = living( id );
		if (o == nullptr || o->isOffMap() || !test( o ))
			continue;
		const Real d = toCircle( from, o );
		if (d < least)
		{
			least = d;
			best = o;
		}
	}
	return best;
}

Bool enemyOf( const Player *me, const Object *o, const Object *viewer )
{
	return !o->isEffectivelyDead() && !o->isOffMap() && me->getRelationship( o->getTeam() ) == ENEMIES && (viewer == nullptr || !RA3Visibility::hiddenInScan( o, viewer ));
}

/// the nearest enemy that can attack, capture or steal
const Object *nearestAttacker( const Player *me, const Coord3D &from )
{
	const Object *best = nullptr;
	Real least = FLT_MAX;
	for (const Object *o = TheGameLogic->getFirstObject(); o != nullptr; o = o->getNextObject())
	{
		const ThingTemplate *t = o->getTemplate();
		if (!enemyOf( me, o, nullptr ) || (!hasKind( t, "CAN_ATTACK" ) && !hasKind( t, "ENGINEER" ) && !hasKind( t, "INFILTRATOR" )))
			continue;
		const Real d = toCircle( from, o );
		if (d < least)
		{
			least = d;
			best = o;
		}
	}
	return best;
}
}

//-------------------------------------------------------------------------------------------------
// The bases
//-------------------------------------------------------------------------------------------------
void RA3AIBuild::readCriteria( const Sage::XmlView &v, Criteria &out )
{
	if (!v.valid())
		return;
	auto flags = [&v]( const char *field ) {
		const std::vector<uint32_t> words = v.flagWords( field );
		return words.empty() ? 0u : (UnsignedInt)words[0];
	};
	out.required = flags( "RequiredBaseTypes" );
	out.excluded = flags( "ExcludedBaseTypes" );
	out.preferred = flags( "PreferredBaseTypes" );
	out.preferredNot = flags( "PreferredNotBaseTypes" );
	out.order = v.integer( "SortOrder", PREFER_NEWEST );
}

static RA3AIBuild::Criteria criteriaOf( const RA3AI::SkAIInfo::BaseChoice &c )
{
	RA3AIBuild::Criteria out;
	if (c.given)
	{
		out.required = c.required;
		out.excluded = c.excluded;
		out.preferred = c.preferred;
		out.preferredNot = c.preferredNot;
		out.order = c.order;
	}
	return out;
}

/// old: the value of one's switch, 1: as before (and in the other games)
static Bool newStep( const char *old )
{
	return !Sage::tiberiumGame() && !(old != nullptr && old[0] == '1');
}

/// (887BF0 -> 7E2A60 -> 4D6300, E1/E2) its buildings on the map; !testForAllAndNone({GARRISON, CIVILIAN_BUILDING}, {FS_*})
Bool RA3AIBuild::isBaseBuilding( const Object *o ) const
{
	const ThingTemplate *t = o->getTemplate();
	if (!o->isKindOf( KINDOF_STRUCTURE ) || o->getControllingPlayer() != player() || o->isOffMap())
		return FALSE;
	const Bool kind112 = newStep( CSE_LOGIC_ENV("CSE_RA3_AI_BASE_BLDG_KIND_OLD") );
	if (kind112 ? (!hasKind( t, "GARRISON" ) || !hasKind( t, "CIVILIAN_BUILDING" )) : (!hasKind( t, "GARRISON" ) && !hasKind( t, "CIVILIAN_BUILDING" )))
		return TRUE;
	static const char *const OURS[] = {"FS_AIR_FIELD", "FS_BARRACKS", "FS_BASE_DEFENSE", "FS_CASH_PRODUCER", "FS_FACTORY", "FS_MONEY_STORAGE", "FS_POWER",
		"FS_RADAR", "FS_TECH_CENTER", "FS_TECHNOLOGY", "FS_WAR_FACTORY"};
	return std::any_of( std::begin( OURS ), std::end( OURS ), [t]( const char *kind ) { return hasKind( t, kind ); } );
}

Real RA3AIBuild::buildReach( const Object *o )
{
	return std::max( buildRadius( o->getTemplate() ), hasKind( o->getTemplate(), "CONSTRUCTION_YARD" ) ? 600.0f : 350.0f );
}

Bool RA3AIBuild::reaches( const Object *a, const Object *b )
{
	const Real d = square( *a->getPosition(), *b->getPosition() );
	return d <= sqr( buildReach( a ) + radiusOf( b ) ) || d <= sqr( buildReach( b ) + radiusOf( a ) );
}

Coord3D RA3AIBuild::middleOf( const Base &b ) const
{
	const Object *seat = TheGameLogic->findObjectByID( b.seat );
	return seat ? *seat->getPosition() : b.at;
}

RA3AIBuild::Base &RA3AIBuild::makeBase( UnsignedInt flags, const Coord3D &at )
{
	if (m_nextBase == 0 && newStep( CSE_LOGIC_ENV("CSE_RA3_AI_BASE_NUMBER_OLD") ))
		m_nextBase = 1;		// (893320, 8C7EF0: 0 means no base)
	Base b;
	b.number = m_nextBase++;
	b.flags = flags | BASE_NO_RADIUS;
	b.at = at;
	m_bases.push_back( b );
	settle( m_bases.back() );
	return m_bases.back();
}

void RA3AIBuild::settle( Base &b )
{
	b.at = middleOf( b );
	const Coord3D to = middleOfMap();
	b.ahead.set( to.x - b.at.x, to.y - b.at.y, to.z - b.at.z );
	const Real length = sqrtf( sqr( b.ahead.x ) + sqr( b.ahead.y ) + sqr( b.ahead.z ) );
	if (length > 0.0f)
		b.ahead.set( b.ahead.x / length, b.ahead.y / length, b.ahead.z / length );
	else
		b.ahead.set( 1.0f, 0.0f, 0.0f );
	if (TheTerrainLogic->isUnderwater( b.at.x, b.at.y ))
		b.flags &= ~BASE_LAND;
	else
		b.flags |= BASE_LAND;
}

void RA3AIBuild::addBuilding( Base &b, const Object *o )
{
	b.buildings.push_back( o->getID() );
	if (buildRadius( o->getTemplate() ) > 0.0f)
		b.flags &= ~BASE_NO_RADIUS;
}

/// the middle is that building of its that lets the player build round it, the nearest to the middle there was; else another; else a defense
void RA3AIBuild::chooseSeat( Base &b )
{
	const Object *best = nullptr;
	Int rank = 3;
	Real least = FLT_MAX;
	for (const ObjectID id : b.buildings)
	{
		const Object *o = TheGameLogic->findObjectByID( id );
		if (o == nullptr)
			continue;
		const Int his = hasKind( o->getTemplate(), "FS_BASE_DEFENSE" ) ? 2 : buildRadius( o->getTemplate() ) <= 0.0f ? 1 : 0;
		const Real d = square( *o->getPosition(), b.at );
		if (his < rank || (his == rank && d < least))
		{
			best = o;
			rank = his;
			least = d;
		}
	}
	if (best == nullptr)
		return;
	b.seat = best->getID();
	b.flags &= ~BASE_POINT;
	settle( b );
}

/// (8B45B0, 8B4430) a base with that building in the middle
void RA3AIBuild::makeBaseOf( const Object *o, UnsignedInt flags )
{
	Base &b = makeBase( flags, *o->getPosition() );
	b.seat = o->getID();
	addBuilding( b, o );
	settle( b );
}

/// (8B5770) the scripts' main base: the base that reaches there (a main one first, then the nearest) is moved there, about that point
void RA3AIBuild::scriptedBase( const Coord3D &pos )
{
	Base *best = nullptr;
	Int rank = 2;
	Real least = FLT_MAX;
	for (Base &b : m_bases)
	{
		if ((b.flags & BASE_POINT) != 0)
			continue;
		const Int his = (b.flags & BASE_MAIN) != 0 ? 0 : (b.flags & BASE_EXPANSION) != 0 ? 1 : 2;
		const Real d = square( pos, middleOf( b ) );
		if (his > rank || (his == rank && d >= least))
			continue;
		for (const ObjectID id : b.buildings)
			if (const Object *o = TheGameLogic->findObjectByID( id ))
				if (square( *o->getPosition(), pos ) <= sqr( std::max( buildReach( o ), 600.0f ) + radiusOf( o ) ))
				{
					best = &b;
					rank = his;
					least = d;
					break;
				}
	}
	if (best == nullptr)
	{
		// (8B4620, E1) no base is made at 0, 0, 0
		if (!newStep( CSE_LOGIC_ENV("CSE_RA3_AI_BASE_AT_ZERO_OLD") ) || std::fabs( pos.x ) > FLT_EPSILON || std::fabs( pos.y ) > FLT_EPSILON || std::fabs( pos.z ) > FLT_EPSILON)
			makeBase( BASE_MAIN | BASE_POINT, pos );
		return;
	}
	best->at = pos;
	best->seat = INVALID_ID;
	best->flags |= BASE_POINT;
	settle( *best );
	if ((best->flags & BASE_MAIN) == 0)
		best->flags = (best->flags | BASE_MAIN) & ~(BASE_EXPANSION | BASE_CAPTURED | BASE_OLDEST | BASE_NEWEST);
}

/// (8CCB80) new buildings: a yard joins a main base it reaches that has none, or is one; an outpost is an expansion; the others join a base they reach.
/// Those left make expansions of their own, in groups; defenses alone make none, they wait for one
void RA3AIBuild::addToBases( std::vector<ObjectID> &added )
{
	auto inBase = [this]( ObjectID id ) {
		return std::any_of( m_bases.begin(), m_bases.end(), [id]( const Base &b ) { return std::find( b.buildings.begin(), b.buildings.end(), id ) != b.buildings.end(); } );
	};
	added.erase( std::remove_if( added.begin(), added.end(), inBase ), added.end() );

	std::vector<ObjectID> rest, joined;
	for (const ObjectID id : added)
	{
		const Object *o = TheGameLogic->findObjectByID( id );
		if (o == nullptr)
			continue;
		for (size_t i = 0; i < m_loneDefenses.size();)
		{
			const Object *d = TheGameLogic->findObjectByID( m_loneDefenses[i] );
			if (d != nullptr && !reaches( d, o ))
			{
				++i;
				continue;
			}
			if (d != nullptr)
				joined.push_back( m_loneDefenses[i] );
			m_loneDefenses.erase( m_loneDefenses.begin() + i );
		}
		if (hasKind( o->getTemplate(), "CONSTRUCTION_YARD" ))
		{
			if (!yardJoins( o ))
				makeBaseOf( o, BASE_MAIN );
		}
		else if (hasKind( o->getTemplate(), "OUTPOST" ))
			makeBaseOf( o, BASE_EXPANSION );
		else
			rest.push_back( id );
	}
	rest.insert( rest.end(), joined.begin(), joined.end() );
	joinBases( rest );

	while (!rest.empty())		// (8B5200)
	{
		const Object *last = TheGameLogic->findObjectByID( rest.back() );
		rest.pop_back();
		if (last == nullptr)
			continue;
		std::vector<const Object *> group( 1, last );
		for (size_t before = 0; before != rest.size();)
		{
			before = rest.size();
			for (size_t i = 0; i < rest.size();)
			{
				const Object *o = TheGameLogic->findObjectByID( rest[i] );
				if (o != nullptr && std::any_of( group.begin(), group.end(), [o]( const Object *g ) { return reaches( o, g ); } ))
				{
					group.push_back( o );
					rest.erase( rest.begin() + i );
				}
				else
					++i;
			}
		}
		if (std::all_of( group.begin(), group.end(), []( const Object *g ) { return hasKind( g->getTemplate(), "FS_BASE_DEFENSE" ); } ))
		{
			for (const Object *g : group)
				m_loneDefenses.push_back( g->getID() );
			continue;
		}
		Coord3D middle = {0.0f, 0.0f, 0.0f};
		for (const Object *g : group)
			middle.add( *g->getPosition() );
		middle.scale( 1.0f / (Real)group.size() );
		Base &b = makeBase( BASE_EXPANSION | BASE_POINT, middle );
		for (const Object *g : group)
			addBuilding( b, g );
		chooseSeat( b );
	}
}

/// (8B46E0)
Bool RA3AIBuild::yardJoins( const Object *yard )
{
	for (Base &b : m_bases)
	{
		const Object *seat = TheGameLogic->findObjectByID( b.seat );
		if ((b.flags & BASE_MAIN) == 0 || (seat != nullptr && hasKind( seat->getTemplate(), "CONSTRUCTION_YARD" )))
			continue;
		Bool reached = (b.flags & BASE_POINT) != 0 && square( *yard->getPosition(), middleOf( b ) ) <= sqr( std::max( buildReach( yard ), 600.0f ) + radiusOf( yard ) );
		Bool hasYard = FALSE;
		for (const ObjectID id : b.buildings)
			if (const Object *o = TheGameLogic->findObjectByID( id ))
			{
				reached = reached || reaches( yard, o );
				hasYard = hasYard || hasKind( o->getTemplate(), "CONSTRUCTION_YARD" );
			}
		if (!reached || hasYard)
			continue;
		addBuilding( b, yard );
		if ((b.flags & BASE_POINT) == 0)
		{
			b.seat = yard->getID();
			settle( b );
		}
		return TRUE;
	}
	return FALSE;
}

/// (8B4CA0) the nearest pairs of a building and a base first, again and again until no more join
void RA3AIBuild::joinBases( std::vector<ObjectID> &added )
{
	struct Pair
	{
		size_t base;
		const Object *o;
		Real d;
	};
	std::vector<Pair> pairs;
	for (const ObjectID id : added)
		if (const Object *o = TheGameLogic->findObjectByID( id ))
			for (size_t b = 0; b < m_bases.size(); ++b)
				pairs.push_back( {b, o, square( middleOf( m_bases[b] ), *o->getPosition() )} );
	std::stable_sort( pairs.begin(), pairs.end(), []( const Pair &x, const Pair &y ) { return x.d < y.d; } );
	for (size_t before = ~(size_t)0; before != added.size() && !added.empty();)
	{
		before = added.size();
		for (const Pair &p : pairs)
		{
			const auto at = std::find( added.begin(), added.end(), p.o->getID() );
			if (at == added.end())
				continue;
			Base &b = m_bases[p.base];
			Bool in = (b.flags & BASE_POINT) != 0 && p.d <= sqr( std::max( buildReach( p.o ), 600.0f ) + radiusOf( p.o ) );
			for (const ObjectID id : b.buildings)
				if (const Object *o = in ? nullptr : TheGameLogic->findObjectByID( id ))
					in = reaches( p.o, o );
			if (!in)
				continue;
			addBuilding( b, p.o );
			added.erase( at );
		}
	}
}

/// (8CCC70, 8AC170) a base without buildings is none, unless a script put it there
void RA3AIBuild::takeFromBases( ObjectID id )
{
	for (size_t i = 0; i < m_bases.size(); ++i)
	{
		Base &b = m_bases[i];
		const auto at = std::find( b.buildings.begin(), b.buildings.end(), id );
		if (at == b.buildings.end())
			continue;
		b.buildings.erase( at );
		if (std::none_of( b.buildings.begin(), b.buildings.end(), []( ObjectID other ) {
			const Object *o = TheGameLogic->findObjectByID( other );
			return o != nullptr && buildRadius( o->getTemplate() ) > 0.0f; } ))
			b.flags |= BASE_NO_RADIUS;
		if (b.seat == id && (b.flags & BASE_POINT) == 0)
			chooseSeat( b );
		if (b.buildings.empty() && (b.flags & BASE_POINT) == 0)
			m_bases.erase( m_bases.begin() + i );
		return;
	}
	m_loneDefenses.erase( std::remove( m_loneDefenses.begin(), m_loneDefenses.end(), id ), m_loneDefenses.end() );
}

/// of the main, the expansions and the taken ones, each: which is the oldest and which the newest
void RA3AIBuild::markOldest()
{
	for (const UnsignedInt kind : {BASE_MAIN, BASE_EXPANSION, BASE_CAPTURED})
	{
		Base *oldest = nullptr, *newest = nullptr;
		for (Base &b : m_bases)
		{
			const UnsignedInt his = (b.flags & BASE_MAIN) != 0 ? BASE_MAIN : (b.flags & BASE_EXPANSION) != 0 ? BASE_EXPANSION : BASE_CAPTURED;
			if (his != kind || (b.flags & kind) == 0)
				continue;
			b.flags &= ~(BASE_OLDEST | BASE_NEWEST);
			if (oldest == nullptr || b.number < oldest->number)
				oldest = &b;
			if (newest == nullptr || b.number > newest->number)
				newest = &b;
		}
		if (oldest != nullptr)
			oldest->flags |= BASE_OLDEST;
		if (newest != nullptr)
			newest->flags |= BASE_NEWEST;
	}
}

/// (8C48A0) whether it is under attack, whether enemies are in it: every few seconds, by the personality
void RA3AIBuild::watchBase( Base &b )
{
	const UnsignedInt now = TheGameLogic->getFrame();
	const Sage::XmlView &v = personality().view;
	const Real attackEvery = v.real( "BaseBuilderUpdateUnderAttackTime" ), enemiesEvery = v.real( "BaseBuilderUpdateEnemiesInBaseTime" );
	if (now >= b.attackNext)
	{
		const Bool look = now >= b.enemiesNext;
		if (look)
			b.flags &= ~BASE_ENEMIES_IN;
		// (6FE3A0, 6FBA90, E1) only what is out of its player's shroud. CSE_RA3_AI_BASE_FOG_OLD=1: whatever is there
		const char *oldFog = CSE_LOGIC_ENV("CSE_RA3_AI_BASE_FOG_OLD");
		const Bool fogged = !Sage::tiberiumGame() && !(oldFog != nullptr && oldFog[0] == '1');
		const Int me = player()->getPlayerIndex();
		Bool hit = FALSE;
		for (const ObjectID id : b.buildings)
		{
			const Object *o = TheGameLogic->findObjectByID( id );
			if (o == nullptr)
				continue;
			hit = hit || ::wasHit( o, (UnsignedInt)(ceilf( attackEvery + attackEvery ) + 0.1f) );
			if (look && (b.flags & BASE_ENEMIES_IN) == 0)
			{
				SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange( o->getPosition(), std::max( o->getVisionRange(), 300.0f ), FROM_BOUNDINGSPHERE_2D );
				MemoryPoolObjectHolder hold( iter );
				for (const Object *e = iter->first(); e != nullptr; e = iter->next())
					if (enemyOf( player(), e, o ) && (hasKind( e->getTemplate(), "INFANTRY" ) || hasKind( e->getTemplate(), "VEHICLE" ) || hasKind( e->getTemplate(), "AIRCRAFT" ) ||
						hasKind( e->getTemplate(), "FS_BASE_DEFENSE" ) || hasKind( e->getTemplate(), "GARRISON" )) &&
						(!fogged || e->getShroudedStatus( me ) == OBJECTSHROUD_CLEAR))
					{
						b.flags |= BASE_ENEMIES_IN;
						break;
					}
			}
			if (hit && (!look || (b.flags & BASE_ENEMIES_IN) != 0))
				break;
		}
		if (hit)
		{
			b.flags |= BASE_UNDER_ATTACK;
			b.underAttackTill = now + (UnsignedInt)(v.real( "BaseBuilderKeepUnderAttackFlagOnTime" ) * LOGICFRAMES_PER_SECOND);
		}
		b.attackNext = now + (UnsignedInt)(attackEvery * LOGICFRAMES_PER_SECOND) + GameLogicRandomValue( 0, 1 );
		if (look)
			b.enemiesNext = now + (UnsignedInt)(enemiesEvery * LOGICFRAMES_PER_SECOND) + GameLogicRandomValue( 0, 1 );
	}
	if (b.underAttackTill <= now)
		b.flags &= ~BASE_UNDER_ATTACK;
}

/// (893400) while another refinery is made, the refineries without a harvester are sold; then the first outpost that has another building near that
/// lets it build as well (an ally's too), and does not unpack
void RA3AIBuild::cleanUpRefineries()
{
	if (m_cleanUp > 0)
	{
		--m_cleanUp;
		return;
	}
	m_cleanUp = 45;
	static const Int REFINERY[] = {RA3GameObjectTemplate::kindOfBit( "REFINERY" )};
	if (isMaking( REFINERY, 1 ))
		for (const std::pair<const ObjectID, ObjectID> &r : m_refineries)
			if (r.second == INVALID_ID)
				if (Object *o = living( r.first ))
					if (TheBuildAssistant->isSellable( o ))
						TheBuildAssistant->sellObject( o );
	for (const ObjectID id : playerObjectSet( player()->getPlayerIndex(), SET_OUTPOSTS ))
	{
		Object *outpost = living( id );
		if (outpost == nullptr || !TheBuildAssistant->isSellable( outpost ))
			continue;
		const Real reach = buildRadius( outpost->getTemplate() ) * 0.69999999f;
		const Object *other = nullptr;
		Real least = reach;
		for (const Object *o = TheGameLogic->getFirstObject(); o != nullptr; o = o->getNextObject())
		{
			if (o == outpost || o->isOffMap() || player()->getRelationship( o->getTeam() ) != ALLIES || buildRadius( o->getTemplate() ) < radiusOf( o->getTemplate() ) + 50.0f)
				continue;
			const Real d = toCircle( *outpost->getPosition(), o );
			if (d > least)
				continue;
			least = d;
			other = o;
		}
		const RA3StructureUnpackUpdate *u = other ? RA3StructureUnpackUpdate::of( other ) : nullptr;
		if (other == nullptr || (u != nullptr && u->isActive()))
			continue;
		TheBuildAssistant->sellObject( outpost );
		return;
	}
}

/// (893730) with some luck a building an enemy's engineer is about to reach is sold
void RA3AIBuild::saveFromEngineers()
{
	const Int me = player()->getPlayerIndex();
	if (playerObjectSet( me, SET_VICTORY_STRUCTURES ).size() <= 1 || GameLogicRandomValueReal( 0.0f, 1.0f ) > personality().structureSaveChance)
		return;
	const std::set<ObjectID> all = playerObjectSet( me, SET_STRUCTURES );
	for (const ObjectID id : playerObjectSet( me, SET_ENEMY_ENGINEERS ))
	{
		const Object *e = living( id );
		if (e == nullptr || e->getContainedBy() != nullptr)
			continue;
		for (const ObjectID other : all)
		{
			Object *o = living( other );
			if (o != nullptr && !hasKind( o->getTemplate(), "FS_BASE_DEFENSE" ) && distance2( *e->getPosition(), *o->getPosition() ) < 10000.0f && !o->testStatus( OBJECT_STATUS_SOLD ) &&
				TheBuildAssistant->isSellable( o ))
				TheBuildAssistant->sellObject( o );
		}
	}
}

/// (8B5700) what it has taken from another is a base of its own kind
void RA3AIBuild::noteCaptured( const Object *building )
{
	if (!isBaseBuilding( building ))
		return;
	m_known.push_back( building->getID() );
	makeBaseOf( building, BASE_CAPTURED );
	markOldest();
}

/// (8CCDC0) five times a second
void RA3AIBuild::keepBases()
{
	const UnsignedInt now = TheGameLogic->getFrame();
	if (now < m_basesNext || !m_ai.m_mgrEnabled[RA3AIPlayer::MGR_BASE_BUILDER])
		return;
	m_basesNext = now + std::max( (UnsignedInt)(0.2f * LOGICFRAMES_PER_SECOND), 1u );
	updateBases();
}

/// (8B5770) those the scripts have asked for since
void RA3AIBuild::takeScriptedBases()
{
	if (m_scriptedDone >= m_ai.m_scriptedBases.size())
		return;
	for (; m_scriptedDone < m_ai.m_scriptedBases.size(); ++m_scriptedDone)
		scriptedBase( m_ai.m_scriptedBases[m_scriptedDone] );
	markOldest();
}

void RA3AIBuild::updateBases()
{
	takeScriptedBases();
	std::vector<ObjectID> added, gone;
	const std::set<ObjectID> &all = playerObjectSet( player()->getPlayerIndex(), SET_STRUCTURES );
	for (const ObjectID id : all)
	{
		const Object *o = living( id );
		if (o != nullptr && isBaseBuilding( o ) && std::find( m_known.begin(), m_known.end(), id ) == m_known.end())
			added.push_back( id );
	}
	for (const ObjectID id : m_known)
	{
		const Object *o = living( id );
		if (o == nullptr || all.count( id ) == 0 || !isBaseBuilding( o ))
			gone.push_back( id );
	}
	m_known.insert( m_known.end(), added.begin(), added.end() );
	if (!added.empty())
		addToBases( added );
	for (const ObjectID id : gone)
	{
		m_known.erase( std::remove( m_known.begin(), m_known.end(), id ), m_known.end() );
		takeFromBases( id );
	}
	markOldest();
	for (Base &b : m_bases)
		watchBase( b );
	if (personality().view.boolean( "CleanupRefineries" ))
		cleanUpRefineries();
	saveFromEngineers();
}

Bool RA3AIBuild::passes( const Base &b, const Criteria &c )
{
	return (b.flags & c.excluded) == 0 && (b.flags & c.required) == c.required;
}

/// more of what is preferred, less what is not; then by the order
Bool RA3AIBuild::isBetter( const Criteria &c, const Coord3D *from, const Base &a, const Base &b ) const
{
	const Int x = bitsOf( a.flags & c.preferred ) - bitsOf( a.flags & c.preferredNot ), y = bitsOf( b.flags & c.preferred ) - bitsOf( b.flags & c.preferredNot );
	if (x != y)
		return x > y;
	switch (c.order)
	{
		case ANY_ORDER:
			return a.number < b.number;
		case PREFER_LEAST_BUILDINGS:
			return a.buildings.size() == b.buildings.size() ? a.number > b.number : a.buildings.size() < b.buildings.size();
		case PREFER_MOST_BUILDINGS:
			return a.buildings.size() == b.buildings.size() ? a.number < b.number : a.buildings.size() > b.buildings.size();
		case PREFER_LAST_ATTACKED:
			return a.underAttackTill == b.underAttackTill ? a.number > b.number : a.underAttackTill > b.underAttackTill;
		case PREFER_LEAST_ATTACKED:
			return a.underAttackTill == b.underAttackTill ? a.number < b.number : a.underAttackTill < b.underAttackTill;
		case PREFER_CLOSEST:
		{
			const Real p = from ? square( middleOf( a ), *from ) : 0.0f, q = from ? square( middleOf( b ), *from ) : 0.0f;
			return p == q ? a.number < b.number : p < q;
		}
		default:
			return a.number > b.number;
	}
}

Bool RA3AIBuild::baseBy( const Sage::XmlView &criteria, const Coord3D &from, Coord3D &at ) const
{
	Criteria c;
	readCriteria( criteria, c );
	const Base *base = closestBase( c, from );
	if (base != nullptr)
		at = middleOf( *base );
	return base != nullptr;
}

UnsignedInt RA3AIBuild::baseNumberBy( const Sage::XmlView &criteria, const Coord3D &from ) const
{
	Criteria c;
	readCriteria( criteria, c );
	const Base *base = closestBase( c, from );
	return base != nullptr ? base->number : 0;
}

Bool RA3AIBuild::baseNumbered( UnsignedInt number, Coord3D &at ) const
{
	for (const Base &b : m_bases)
		if (number != 0 && b.number == number)
		{
			at = middleOf( b );
			return TRUE;
		}
	return FALSE;
}

Bool RA3AIBuild::baseBy( const RA3AI::TargetDef &def, Coord3D &at ) const
{
	const Coord3D nowhere = {0.0f, 0.0f, 0.0f};
	return baseBy( def.asset ? RA3AI::find( "AITargetingHeuristic", def.asset->instanceId ).child( "BaseSelection" ) : Sage::XmlView(), nowhere, at );
}

const RA3AIBuild::Base *RA3AIBuild::closestBase( const Criteria &c, const Coord3D &from ) const
{
	const Base *best = nullptr;
	for (const Base &b : m_bases)
		if (passes( b, c ) && (best == nullptr || isBetter( c, &from, b, *best )))
			best = &b;
	return best;
}

std::vector<UnsignedInt> RA3AIBuild::basesBy( const Criteria &c ) const
{
	std::vector<const Base *> those;
	for (const Base &b : m_bases)
		if (passes( b, c ))
			those.push_back( &b );
	std::stable_sort( those.begin(), those.end(), [&]( const Base *a, const Base *b ) { return isBetter( c, nullptr, *a, *b ); } );
	std::vector<UnsignedInt> out;
	for (const Base *b : those)
		out.push_back( b->number );
	return out;
}

//-------------------------------------------------------------------------------------------------
// Where a building goes
//-------------------------------------------------------------------------------------------------
/** (8D7390) a frame's part of the search. 0: it is put down; 10: again the next frame; 9: nowhere */
Int RA3AIBuild::place( Item &item )
{
	Object *yard = living( item.producer );
	if (yard == nullptr)
		return 9;
	const ThingTemplate *t = item.what;
	const RA3AI::SkAIInfo &info = RA3AI::skaiOf( t );
	if (m_ai.m_useRebuildSystem && newStep( CSE_LOGIC_ENV("CSE_RA3_AI_REBUILD_PLACE_OLD") ))
	{
		// (8D7820 -> 89FCA0, E1) campaign rebuild places directly onto the matching empty RebuildSlot
		if (!item.placed)
		{
			for (const RA3AIPlayer::RebuildSlot &r : m_ai.m_rebuildSlots)
				if (r.liveId == INVALID_ID && r.tmpl == t && !TheTerrainLogic->isNoBuildCell( r.pos.x, r.pos.y ) &&
				    (CC3BuildAssistant::freePlacementOn()
				         ? TheBuildAssistant->isLocationLegalToBuild( &r.pos, t, r.angle, CC3BuildAssistant::CC3_AI_PLACE_OPTIONS, yard, player() ) == LBC_OK
				         : RA3BuildAssistant::placeCode( r.pos, t, r.angle, PLACE_BY_AI, yard, player() ) == 0))
				{
					item.at = r.pos;
					item.angle = r.angle;
					item.placed = TRUE;
					break;
				}
			if (!item.placed)
				return 9;
		}
		if (RA3Orders::aiYardPlace( yard, t, item.at, item.angle ) != nullptr)
		{
			item.placed = FALSE;
			return 9;
		}
		return 0;
	}
	if (!item.placed)
	{
		Site s;
		s.what = t;
		s.builder = yard;
		s.options = PLACE_BY_AI | (personality().canBuildInAlliedBuildRadii || hasKind( t, "FS_BASE_DEFENSE" ) ? 0 : PLACE_NOT_BY_HUMANS);
		s.attempts = TRIES;
		if (item.bases.empty())
			item.bases = basesBy( criteriaOf( info.construction ) );
		const Base *base = nullptr;
		while (base == nullptr && item.base < (Int)item.bases.size())
		{
			for (const Base &b : m_bases)
				if (b.number == item.bases[item.base])
					base = &b;
			if (base == nullptr)
			{
				++item.base;
				item.tries = 0;
			}
		}
		if (base == nullptr)
			item.placed = findAnySite( s );
		else
		{
			s.base = base;
			s.attempt = item.tries;
			s.byNode = item.tries == 0 && item.base == 0;
			for (Int k = 0; k <= 4 && !item.placed; ++k)
			{
				s.center = middleOf( *base );
				s.turned = FALSE;
				const Object *host = hostFor( s, *base, wayFor( s ), k );
				if (host == nullptr)
					continue;
				s.center = *host->getPosition();
				s.turned = FALSE;
				s.least = radiusOf( host ) + radiusOf( t );
				s.most = buildRadius( host->getTemplate() );
				s.byNode = s.byNode && k == 0;
				item.placed = findSite( s );
			}
		}
		if (!item.placed)
		{
			if (base == nullptr)
			{
				say( "%s: no place for %s", TheNameKeyGenerator->keyToName( player()->getPlayerNameKey() ).str(), t->getName().str() );
				return 9;
			}
			if (++item.tries >= TRIES)
			{
				++item.base;
				item.tries = 0;
			}
			return 10;
		}
		item.at = s.at;
		item.angle = s.angle;
	}
	if (const char *why = RA3Orders::aiYardPlace( yard, t, item.at, item.angle ))
	{
		// (the yard has a say of its own: another place then)
		if (reportFrames())
			say( "%s: %s not at %.0f %.0f: %s", TheNameKeyGenerator->keyToName( player()->getPlayerNameKey() ).str(), t->getName().str(), item.at.x, item.at.y, why );
		item.placed = FALSE;
		if (++item.tries >= TRIES)
		{
			++item.base;
			item.tries = 0;
		}
		return item.base > (Int)item.bases.size() ? 9 : 10;
	}
	if (reportFrames())
		say( "%s: puts down %s at %.0f %.0f", TheNameKeyGenerator->keyToName( player()->getPlayerNameKey() ).str(), t->getName().str(), item.at.x, item.at.y );
	return 0;
}

/// the nearest building of its that lets it build far enough for this one; from the second look on from a place out in the base's direction, further each time
const Object *RA3AIBuild::hostFor( const Site &s, const Base &b, Real way, Int k ) const
{
	Coord3D from = middleOf( b );
	if (k >= 1)
	{
		const Real a = GameLogicRandomValueReal( -0.39269909f, 0.39269909f ) + way;
		const Real spread = personality().view.real( "BaseCompactness" ) + GameLogicRandomValueReal( -0.050000001f, 0.050000001f );
		const Real d = spread * (k == 4 ? 9999.0f : 400.0f) * (Real)k;
		from.x += DETMATH_cosf( a ) * d;
		from.y += DETMATH_sinf( a ) * d;
	}
	const Real size = radiusOf( s.what );
	// (89F480, E1) its query asks for his, a STRUCTURE and that radius, not whether it is alive: one that falls down counts.
	// CSE_RA3_AI_HOST_DYING_OLD=1: it does not
	if (newStep( CSE_LOGIC_ENV("CSE_RA3_AI_HOST_DYING_OLD") ))
	{
		const Object *best = nullptr;
		Real least = 99999.0f;
		for (const ObjectID id : playerObjectSet( player()->getPlayerIndex(), SET_STRUCTURES ))
		{
			const Object *o = TheGameLogic->findObjectByID( id );
			if (o == nullptr || o->isDestroyed() || buildRadius( o->getTemplate() ) < radiusOf( o->getTemplate() ) + size)
				continue;
			const Real d = toCircle( from, o );
			if (d < least)
			{
				least = d;
				best = o;
			}
		}
		return best;
	}
	return nearestOf( playerObjectSet( player()->getPlayerIndex(), SET_STRUCTURES ), from,
		[size]( const Object *o ) { return buildRadius( o->getTemplate() ) >= radiusOf( o->getTemplate() ) + size; } );
}

/// (89FF20) no query: in space, to the middle
const Object *RA3AIBuild::nearestNode( const Coord3D &from ) const
{
	const Object *best = nullptr;
	Real least = FLT_MAX;
	for (const ObjectID id : globalObjectSet( SET_ORE_MINES ))
	{
		const Object *o = living( id );
		if (o != nullptr && !o->isOffMap() && square( *o->getPosition(), from ) < least)
		{
			least = square( *o->getPosition(), from );
			best = o;
		}
	}
	return best;
}

/// (8A00D0) the direction to go from the middle. The later tries turn it by 45 degrees more each time, to either side
Real RA3AIBuild::wayFor( Site &s ) const
{
	if (s.turned)
		return s.way;
	const RA3AI::SkAIInfo &info = RA3AI::skaiOf( s.what );
	s.turned = TRUE;
	s.way = 0.0f;
	if (!info.present)
		return s.way;
	Real ahead = 0.0f;
	if (s.base != nullptr)
		ahead = DETMATH_atan2f( s.base->ahead.y, s.base->ahead.x );
	else if (s.center.x != 0.0f || s.center.y != 0.0f || s.center.z != 0.0f)
	{
		const Coord3D to = middleOfMap();
		ahead = DETMATH_atan2f( to.y - s.center.y, to.x - s.center.x );
	}
	switch (info.location)
	{
		case FRONT:
			s.way = ahead;
			break;
		case SIDE:
			s.way = (Real)GameLogicRandomValue( 0, 1 ) * PI + ahead + PI / 2;
			break;
		case BACK:
			s.way = ahead + PI;
			break;
		case SPREAD:
		case CENTER:
			s.way = (Real)GameLogicRandomValue( 0, 9 ) * PART_OF_CIRCLE + ahead;
			break;
		case DEFENSE:
		{
			const Object *enemy = nearestAttacker( player(), s.center );
			s.way = enemy != nullptr ? DETMATH_atan2f( enemy->getPosition()->y - s.center.y, enemy->getPosition()->x - s.center.x )
				: (Real)GameLogicRandomValue( 0, 9 ) * PART_OF_CIRCLE;
			break;
		}
		case NEAR_RESOURCE_NODE:		// (not kept)
		{
			s.turned = FALSE;
			const Object *node = nearestNode( s.center );
			return node ? DETMATH_atan2f( node->getPosition()->y - s.center.y, node->getPosition()->x - s.center.x ) : PI;
		}
		default:
			break;
	}
	s.way += (Real)(s.attempt * (2 * GameLogicRandomValue( 0, 1 ) - 1)) * 0.78539819f;
	return s.way;
}

/// (8A95E0) which way it faces: one in front away from the base, a refinery its mine, the others as their data says
Real RA3AIBuild::facingAt( const Site &s, const Coord3D &at ) const
{
	const RA3AI::SkAIInfo &info = RA3AI::skaiOf( s.what );
	if (!info.present)
		return 0.0f;
	Real a = s.what->getPlacementViewAngle();
	if (info.location == FRONT)
	{
		if (s.base != nullptr)
			a = DETMATH_atan2f( s.base->ahead.y, s.base->ahead.x );
		else if (at.x != 0.0f || at.y != 0.0f || at.z != 0.0f)
		{
			const Coord3D to = middleOfMap();
			a = DETMATH_atan2f( to.y - at.y, to.x - at.x );
		}
	}
	else if (info.location == NEAR_RESOURCE_NODE)
	{
		const Object *node = nearestNode( at );
		a = node != nullptr && square( *node->getPosition(), at ) > 0.0001f ? DETMATH_atan2f( node->getPosition()->y - at.y, node->getPosition()->x - at.x ) : PI;
	}
	a += info.rotation;
	if (!CC3BuildAssistant::freePlacementOn())
	{
		Coord3D none = at;
		RA3BuildabilityGrid::snapToGrid( none, a );		// (544E30: to 45 + 90 n degrees)
	}
	return a;
}

/// (89F360, 5BA720, E1) its middle on a cell of the map where nothing may be built: not there, and no word of the cells, so it is not pushed on from
/// there. CSE_RA3_AI_SITE_NOBUILD_OLD=1, and the other games: only the cells tell
static Bool middleMayNotBeBuiltOn( const Coord3D &at )
{
	return RA3ObjectExtension::isNew( CSE_LOGIC_ENV( "CSE_RA3_AI_SITE_NOBUILD_OLD" ) ) && TheTerrainLogic->isNoBuildCell( at.x, at.y );
}

/// (89F360) on the grid, and free. cells: those it takes, and which of them are not
Bool RA3AIBuild::fits( Site &s, Coord3D &at, Real &angle, Cells *cells ) const
{
	if (CC3BuildAssistant::freePlacementOn())
	{
		if (cells != nullptr)
			cells->clear();
		if (s.unit != nullptr)
			return fitsUnpacked( s, at, angle, nullptr );
		// CC3 1.9 0x6E44AB lines 2375-2376: isNoBuildCell + TheBuildAssistant->isLocationLegalToBuild (options 0x0405)
		if (TheTerrainLogic->isNoBuildCell( at.x, at.y ))
			return FALSE;
		return TheBuildAssistant->isLocationLegalToBuild(
			&at, s.what, angle, CC3BuildAssistant::CC3_AI_PLACE_OPTIONS, s.builder, player() ) == LBC_OK;
	}
	RA3BuildabilityGrid::snapToGrid( s.what, at, angle );
	if (s.unit != nullptr)
		return fitsUnpacked( s, at, angle, cells );
	if (middleMayNotBeBuiltOn( at ))
		return FALSE;
	const Bool free = RA3BuildAssistant::placeCode( at, s.what, angle, s.options, s.builder, player() ) == RA3BuildAssistant::PLACE_OK;
	if (cells != nullptr)
	{
		std::vector<std::pair<Int, Int> > his;
		std::vector<UnsignedByte> verdicts;
		RA3BuildabilityGrid::footprintCells( s.what, at, angle, his );
		RA3BuildabilityGrid::cellVerdicts( s.what, player(), at, angle, his, verdicts );
		cells->clear();
		for (size_t i = 0; i < his.size(); ++i)
			cells->push_back( {his[i], !free && verdicts[i] != 0} );
	}
	return free;
}

/// (8C2290) not on a refinery's place; pushed off what is in its way when it is asked to
Bool RA3AIBuild::fitsNear( Site &s, Coord3D &at, Real &angle, Bool nudge ) const
{
	if (!hasKind( s.what, "REFINERY" ) && onRefinerySite( s, at, angle ))
		return FALSE;
	Cells cells;
	if (fits( s, at, angle, nudge ? &cells : nullptr ))
		return TRUE;
	return nudge && cells.size() > 1 && nudged( s, at, angle, cells );
}

/// (8C2140) out of the way of the cells it may not take, over whole cells: along one axis, then along the other; the nearest of all these places first,
/// at most BaseBuildingMaxNudges one after another
Bool RA3AIBuild::nudged( Site &s, Coord3D &at, Real &angle, Cells &cells ) const
{
	enum { UP_I, DOWN_I, UP_J, DOWN_J, NO_WAY };
	struct Step
	{
		Coord3D at;
		Int way, left;
	};
	const Coord3D from = at;
	std::vector<Step> steps;		// (the nearest last)
	Coord3D zero, i1, j1;
	const Real tx = RA3BuildabilityGrid::gridTranslation();
	RA3BuildabilityGrid::gridToWorld( 0.0f, 0.0f, tx, zero.x, zero.y );
	RA3BuildabilityGrid::gridToWorld( 30.0f, 0.0f, tx, i1.x, i1.y );
	RA3BuildabilityGrid::gridToWorld( 0.0f, 30.0f, tx, j1.x, j1.y );

	auto push = [&]( const Coord3D &p, Int di, Int dj, Int way, Int left ) {		// (8B2160)
		Int n = 1;
		for (;; ++n)
			if (std::none_of( cells.begin(), cells.end(), [&]( const Cells::value_type &c ) {
				if (!c.second)
					return FALSE;
				const std::pair<Int, Int> before( c.first.first - di * n, c.first.second - dj * n );
				return std::any_of( cells.begin(), cells.end(), [&before]( const Cells::value_type &o ) { return o.first == before; } ) ? TRUE : FALSE; } ))
				break;
		const Step step = {onGround( p.x + (Real)(n * di) * (i1.x - zero.x) + (Real)(n * dj) * (j1.x - zero.x),
			p.y + (Real)(n * di) * (i1.y - zero.y) + (Real)(n * dj) * (j1.y - zero.y) ), way, left};
		const Real d = square( step.at, from );
		size_t k = 0;
		while (k < steps.size() && square( steps[k].at, from ) > d)
			++k;
		if (k == steps.size() || square( steps[k].at, from ) != d)
			steps.insert( steps.begin() + k, step );
	};
	auto around = [&]( const Coord3D &p, Int came, Int left ) {		// (8C1F70)
		// the cell it stands on, the middle one of those it takes
		const Real x = p.x - zero.x, y = p.y - zero.y;
		const Real ii = sqr( i1.x - zero.x ) + sqr( i1.y - zero.y ), jj = sqr( j1.x - zero.x ) + sqr( j1.y - zero.y );
		const Int ci = (Int)floorf( (x * (i1.x - zero.x) + y * (i1.y - zero.y)) / ii ), cj = (Int)floorf( (x * (j1.x - zero.x) + y * (j1.y - zero.y)) / jj );
		Bool down = came != UP_I, up = came != DOWN_I, back = came != UP_J, on = came != DOWN_J, any = FALSE;
		for (const Cells::value_type &c : cells)
		{
			if (!c.second)
				continue;
			if (c.first.first == ci && c.first.second == cj)
				return;
			any = TRUE;
			if (c.first.first >= ci)
				up = FALSE;
			if (c.first.first <= ci)
				down = FALSE;
			if (c.first.second >= cj)
				on = FALSE;
			if (c.first.second <= cj)
				back = FALSE;
		}
		if (!any)
			return;
		if (down)
			push( p, -1, 0, DOWN_I, left );
		else if (up)
			push( p, 1, 0, UP_I, left );
		if (back)
			push( p, 0, -1, DOWN_J, left );
		else if (on)
			push( p, 0, 1, UP_J, left );
	};

	around( at, NO_WAY, RA3AI::skaiOf( s.what ).maxNudges );
	while (!steps.empty())
	{
		const Step step = steps.back();
		steps.pop_back();
		Coord3D p = step.at;
		if (fits( s, p, angle, &cells ))
		{
			at = p;
			return TRUE;
		}
		if (step.left > 0 && cells.size() > 1)
			around( p, step.way, step.left - 1 );
	}
	return FALSE;
}

/** (8B2330) where a refinery would go at each ore mine; the first computer's faction's refinery, for all of them, as the original has one list for all */
std::vector<std::pair<Coord3D, Real> > RA3AIBuild::refinerySites( const ThingTemplate *&refinery ) const
{
	std::vector<std::pair<Coord3D, Real> > out;
	refinery = nullptr;
	for (const RA3AIPlayer *ai : RA3AIPlayer::livePlayers())
		if (ai->m_army != nullptr && ai->m_army->primaryCollector != nullptr)
		{
			refinery = ai->m_army->primaryCollector;
			break;
		}
	if (refinery == nullptr || RA3AssistedPlacementBehavior::dataOf( refinery ) == nullptr)
		return out;
	for (const ObjectID id : globalObjectSet( SET_ORE_MINES ))
	{
		const Object *node = living( id );
		Coord3D at;
		Real angle = 0.0f;
		if (node == nullptr || !m_ai.ra3SuggestedSpot( refinery, node, at, angle ))
			continue;
		if (!CC3BuildAssistant::freePlacementOn())
			RA3BuildabilityGrid::snapToGrid( refinery, at, angle );
		out.push_back( {at, angle} );
	}
	return out;
}

/// (88BD30) it would stand there, or near the way in to the mine: 300 during the opening, else 150
Bool RA3AIBuild::onRefinerySite( const Site &s, const Coord3D &at, Real angle ) const
{
	const ThingTemplate *refinery = nullptr;
	const std::vector<std::pair<Coord3D, Real> > sites = refinerySites( refinery );
	const Real clear = openingRunning() ? 300.0f : 150.0f;
	for (const std::pair<Coord3D, Real> &site : sites)
	{
		if (distance2( at, site.first ) < sqr( radiusOf( s.what ) + radiusOf( refinery ) ) &&
			ThePartitionManager->geomCollidesWithGeom( &site.first, refinery->getTemplateGeometryInfo(), site.second, &at, s.what->getTemplateGeometryInfo(), angle ))
			return TRUE;
		Coord3D ahead = site.first;
		ahead.x += DETMATH_cosf( site.second ) * (radiusOf( refinery ) + 20.0f);
		ahead.y += DETMATH_sinf( site.second ) * (radiusOf( refinery ) + 20.0f);
		if (distance2( at, ahead ) < sqr( clear ))
			return TRUE;
	}
	return FALSE;
}

/// (8C2AD0) at the mine; else five directions, first the one it is to go, then to its sides; nearer the middle with every try
Bool RA3AIBuild::findSite( Site &s )
{
	const RA3BuildabilityGrid::Search search;		// (nothing changes while it looks: the areas are gathered once, not for each place it tries)
	const RA3AI::SkAIInfo &info = RA3AI::skaiOf( s.what );
	const Bool nearNode = info.present && info.location == NEAR_RESOURCE_NODE;
	if (nearNode && s.byNode && findNodeSite( s ))
		return TRUE;
	Real way = wayFor( s ), step = PART_OF_CIRCLE;
	for (Int k = 0; k < 5; ++k)
	{
		const Real spread = personality().view.real( "BaseCompactness" ) + GameLogicRandomValueReal( -0.050000001f, 0.050000001f );
		const Real part = (Real)(s.attempts - s.attempt) / (Real)s.attempts;
		Real d = spread * s.most;
		if (info.present && info.location == CENTER)
			d *= 0.5f;
		d = part * d;
		d = d < s.least ? s.least : d > s.most ? s.most : d;
		if (nearNode)
			d = s.most * part;
		Coord3D at = onGround( s.center.x + DETMATH_cosf( way ) * d, s.center.y + DETMATH_sinf( way ) * d );
		way += step;
		step = -(step <= 0.0f ? step - PART_OF_CIRCLE : step + PART_OF_CIRCLE);
		Real angle = facingAt( s, at );
		if (fitsNear( s, at, angle, TRUE ))
		{
			s.at = at;
			s.angle = angle;
			return TRUE;
		}
	}
	return FALSE;
}

/** (8C2370) at an ore mine: those near a base first, then those with no refinery of its own near, then the nearest to a base. At each its own place for a
	* refinery; those where that is not free once more, round the mine */
Bool RA3AIBuild::findNodeSite( Site &s )
{
	const RA3AI::SkAIInfo &info = RA3AI::skaiOf( s.what );
	const RA3AI::Personality &p = personality();
	if (info.nodeType != 1)		// (ORE; the program has no list of the others)
		return FALSE;
	struct Mine
	{
		const Object *node;
		Bool inBase, again, nearOwn;
		Real d;
	};
	const Criteria closeness = criteriaOf( info.closeness );
	const Real reach = p.view.real( "ResourceNodeSearchRadius" );
	std::vector<Mine> mines;
	// (882550, E1) only those that have room for one more harvester, and none that is off the map. CSE_RA3_AI_SITE_OPEN_NODE_OLD=1: all, as before
	const char *oldNodes = CSE_LOGIC_ENV("CSE_RA3_AI_SITE_OPEN_NODE_OLD");
	const Bool openOnly = !Sage::tiberiumGame() && !(oldNodes != nullptr && oldNodes[0] == '1');
	for (const ObjectID id : globalObjectSet( SET_ORE_MINES ))
	{
		const Object *node = living( id );
		if (node != nullptr && openOnly && (node->isOffMap() || !nodeIsOpen( node )))
			continue;
		if (node == nullptr || RA3WeaponStatuses::isOn( node, "SKIRMISH_AI_DO_NOT_TAKE" ) || (s.fromEnemy > 0.0f && enemyNearNode( node, s.fromEnemy )))
			continue;
		const Base *b = closestBase( closeness, *node->getPosition() );
		Mine m = {node, FALSE, FALSE, FALSE, b != nullptr ? distance2( middleOf( *b ), *node->getPosition() ) : FLT_MAX};
		m.inBase = b != nullptr && m.d < reach * reach;
		for (const ObjectID own : playerObjectSet( player()->getPlayerIndex(), SET_ORE_COLLECTORS ))
			if (const Object *o = TheGameLogic->findObjectByID( own ))
				m.nearOwn = m.nearOwn || square( *o->getPosition(), *node->getPosition() ) < 40000.0f;
		mines.push_back( m );
	}
	const auto before = []( const Mine &a, const Mine &b ) -> Bool {
		if (a.inBase != b.inBase)
			return a.inBase;
		if (a.again != b.again)
			return !a.again;
		if (a.nearOwn != b.nearOwn)
			return !a.nearOwn;
		return a.d < b.d;
	};
	const Bool hints = RA3AssistedPlacementBehavior::dataOf( s.what ) != nullptr;
	while (!mines.empty())
	{
		const auto head = std::min_element( mines.begin(), mines.end(), before );
		Mine m = *head;
		mines.erase( head );
		if (!m.again)
		{
			if (hints && m_ai.ra3SuggestedSpot( s.what, m.node, s.at, s.angle ) && fitsNear( s, s.at, s.angle, FALSE ))
				return TRUE;
			m.again = TRUE;
			mines.push_back( m );
			continue;
		}
		const Coord3D &from = *m.node->getPosition();
		for (Int k = 0; k < p.view.integer( "RefineryPlacementNumberOfIncreaseTicksBeforeGivingUp" ); ++k)
		{
			const Real d = (Real)k * p.view.real( "RefineryPlacementIncreaseTickAmount" ) + p.view.real( "RefineryPlacementStartDistanceDelta" ) + radiusOf( m.node ) + radiusOf( s.what );
			for (Int i = 0; i < 4; ++i)
				for (Int side = -1; side <= 1; side += 2)
				{
					const Real a = (Real)side * (PI / 16) * (Real)i + m.node->getOrientation();
					s.at = onGround( from.x + DETMATH_cosf( a ) * d, from.y + DETMATH_sinf( a ) * d );
					s.angle = facingAt( s, s.at );
					if (fitsNear( s, s.at, s.angle, TRUE ))
						return TRUE;
				}
		}
	}
	return FALSE;
}

typedef std::pair<Int, std::pair<Int, Int> > FarCell;		///< how far, squared; the cell

/// (8A2180: 881A40, 892380) quick sort down to 28; a depth of 0 (892420) takes what is left as it is, sorted
static void sortCellsPart( FarCell *first, FarCell *last, Int depth )
{
	while (last - first > 28 && depth > 0)
	{
		const Int a = first->first, b = first[(last - first) / 2].first, c = last[-1].first;
		const Int middle = a < b ? (b < c ? b : a < c ? c : a) : (a < c ? a : b < c ? c : b);
		--depth;
		FarCell *low = first, *high = last;
		for (;; ++low)
		{
			while (low->first < middle)
				++low;
			do
				--high;
			while (middle < high->first);
			if (low >= high)
				break;
			std::swap( *low, *high );
		}
		sortCellsPart( low, last, depth );
		last = low;
	}
	if (depth == 0)
		std::stable_sort( first, last, []( const FarCell &a, const FarCell &b ) { return a.first < b.first; } );
}

/// (8AA9B0: 8816C0, 881730) the nearest first; those as far as each other as the original's sort leaves them
static void sortCells( std::vector<FarCell> &cells )
{
	if (cells.empty())
		return;
	Int bits = 0;
	for (size_t n = cells.size(); n != 0; n >>= 1)
		++bits;
	sortCellsPart( cells.data(), cells.data() + cells.size(), 2 * bits - 2 );
	for (size_t i = 1; i < cells.size(); ++i)
	{
		const FarCell c = cells[i];
		size_t k = i;
		for (; k > 0 && c.first < cells[k - 1].first; --k)
			cells[k] = cells[k - 1];
		cells[k] = c;
	}
}

/** (8C2F10) anywhere it may build: the cells by their distance from its main building, its four sides. A large one tries every second cell. (The original goes
	* through all the map's cells; those outside its buildings' areas are none.) byChance (4E7870): all the map's, but only one in five of them, drawn;
	* its areas do not matter */
Bool RA3AIBuild::findAnySite( Site &s, Bool byChance )
{
	const RA3BuildabilityGrid::Search search;		// (nothing changes while it looks: the areas are gathered once, not for each place it tries)
	const Real tx = RA3BuildabilityGrid::gridTranslation();
	Coord3D zero, i1, j1;
	RA3BuildabilityGrid::gridToWorld( 0.0f, 0.0f, tx, zero.x, zero.y );
	RA3BuildabilityGrid::gridToWorld( 30.0f, 0.0f, tx, i1.x, i1.y );
	RA3BuildabilityGrid::gridToWorld( 0.0f, 30.0f, tx, j1.x, j1.y );
	auto cellAt = [&]( const Coord3D &p, Real more ) {
		const Real x = p.x - zero.x, y = p.y - zero.y;
		return std::pair<Int, Int>( (Int)((x * (i1.x - zero.x) + y * (i1.y - zero.y)) / 900.0f + more), (Int)((x * (j1.x - zero.x) + y * (j1.y - zero.y)) / 900.0f + more) );
	};
	const Object *seat = nullptr;		// (844B20) its first construction yard, else its dearest building
	std::set<std::pair<Int, Int> > open;
	for (const ObjectID id : playerObjectSet( player()->getPlayerIndex(), SET_STRUCTURES ))
	{
		const Object *o = living( id );
		if (o == nullptr || o->isOffMap())
			continue;
		const Bool yard = hasKind( o->getTemplate(), "CONSTRUCTION_YARD" ), had = seat != nullptr && hasKind( seat->getTemplate(), "CONSTRUCTION_YARD" );
		if (seat == nullptr || (yard && !had) || (!had && RA3ObjectResourceInfo::of( o->getTemplate() ).getBuildCost() > RA3ObjectResourceInfo::of( seat->getTemplate() ).getBuildCost()))
			seat = o;
		const Real reach = buildRadius( o->getTemplate() );
		const std::pair<Int, Int> c = cellAt( *o->getPosition(), 0.0f );
		const Int n = reach > 0.0f && !byChance ? (Int)(reach / 30.0f) + 1 : -1;
		for (Int i = -n; i <= n; ++i)
			for (Int j = -n; j <= n; ++j)
				if (i * i + j * j <= (n + 1) * (n + 1))
					open.insert( {c.first + i, c.second + j} );
	}
	const std::pair<Int, Int> middle = seat ? cellAt( *seat->getPosition(), 0.50999999f ) : std::pair<Int, Int>( 0, 0 );
	const Bool every = radiusOf( s.what ) * 2.0f <= 33.0f;
	std::vector<std::pair<Int, Int> > cells( open.begin(), open.end() );
	std::vector<UnsignedByte> verdicts;
	if (byChance)
	{
		// (4FB2C0) the grid is as wide as it is high; a draw for every cell
		Region3D map;
		wholeMap( map );
		const Int n = 1 + (Int)(((map.hi.x - map.lo.x) + (map.hi.y - map.lo.y)) * 0.70710677f / 30.0f);
		for (Int i = 0; i < n; ++i)
			for (Int j = 0; j < n; ++j)
				if (GameLogicRandomValue( 0, 4 ) == 0)
					cells.push_back( {i, j} );
		verdicts.assign( cells.size(), 0 );		// (each asked below, when its turn comes)
	}
	else
		RA3BuildabilityGrid::cellVerdicts( s.what, player(), s.center, 0.0f, cells, verdicts );
	std::vector<std::pair<Int, std::pair<Int, Int> > > order;
	for (size_t i = 0; i < cells.size(); ++i)
		if (verdicts[i] == 0 && (every || ((cells[i].first + cells[i].second) & 1) == 0))
			order.push_back( {(middle.first - cells[i].first) * (middle.first - cells[i].first) + (middle.second - cells[i].second) * (middle.second - cells[i].second), cells[i]} );
	sortCells( order );

	Site here = s;
	here.base = nullptr;
	for (const std::pair<Int, std::pair<Int, Int> > &o : order)
	{
		Coord3D p;
		RA3BuildabilityGrid::gridToWorld( 30.0f * o.second.first, 30.0f * o.second.second, tx, p.x, p.y );
		p = onGround( p.x, p.y );
		if (byChance)
		{
			RA3BuildabilityGrid::cellVerdicts( s.what, player(), p, 0.0f, {o.second}, verdicts, TRUE );
			if (verdicts.front() != 0)
				continue;
		}
		const Real facing = facingAt( here, p );
		for (const Real turn : {0.0f, PI / 2, -PI / 2, PI})
		{
			Coord3D at = p;
			Real angle = facing + turn;
			while (angle > PI)
				angle -= 2 * PI;
			while (angle <= -PI)
				angle += 2 * PI;
			if (!hasKind( s.what, "REFINERY" ) && onRefinerySite( s, at, angle ))
				continue;
			if (fits( s, at, angle, nullptr ))
			{
				s.at = at;
				s.angle = angle;
				return TRUE;
			}
		}
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
// Where a nanocore, or an MCV, unpacks
//-------------------------------------------------------------------------------------------------
/** (8BD240) a place for one that unpacks: what its ability says of it there; not within reach of a construction yard's way out; not where another one is
	* on its way to; and there is a way */
Bool RA3AIBuild::fitsUnpacked( Site &s, Coord3D &at, Real &angle, Cells *cells ) const
{
	const RA3SpecialAbilityUpdate *ability = RA3SpecialAbilityUpdate::replacingInto( s.unit, s.what );
	const Bool free = ability != nullptr && ability->canReplaceAt( at, angle );
	const Bool byExit = std::any_of( s.exits.begin(), s.exits.end(), [&]( const Coord3D &e ) { return square( e, at ) < sqr( s.clear ); } );
	if (CC3BuildAssistant::freePlacementOn())
	{
		if (cells != nullptr)
			cells->clear();
		if (!free || byExit)
			return FALSE;
		for (const std::pair<const ObjectID, Unpacking> &u : m_unpacking)
		{
			if (u.first == s.unit->getID() || u.second.building == nullptr)
				continue;
			if (ThePartitionManager->geomCollidesWithGeom(
					&at, s.what->getTemplateGeometryInfo(), angle,
					&u.second.at, u.second.building->getTemplateGeometryInfo(), u.second.angle ))
				return FALSE;
		}
		return const_cast<Object *>(s.unit)->getAI() != nullptr && const_cast<Object *>(s.unit)->getAI()->isQuickPathAvailable( &at );
	}
	std::vector<std::pair<Int, Int> > his;
	RA3BuildabilityGrid::footprintCells( s.what, at, angle, his );
	std::vector<UnsignedByte> verdicts( his.size(), 0 );
	if (!free && cells != nullptr)
		RA3BuildabilityGrid::cellVerdicts( s.what, player(), at, angle, his, verdicts, TRUE );
	Bool kept = FALSE;
	if (cells != nullptr)
		cells->clear();
	for (size_t i = 0; i < his.size(); ++i)
	{
		const Bool taken = free && !byExit && s.kept.count( his[i] ) != 0;
		kept = kept || taken;
		if (cells != nullptr)
			cells->push_back( {his[i], verdicts[i] != 0 || taken} );
	}
	return free && !byExit && !kept && const_cast<Object *>(s.unit)->getAI() != nullptr && const_cast<Object *>(s.unit)->getAI()->isQuickPathAvailable( &at );
}

/** (8D0590, 8C9CD0, 8C9DD0) round where it stands, further out with every BuildingPlacementDistance; a base defense round that building of its an enemy is
	* nearest to; a refinery at an ore mine first; when all of that fails, anywhere on the map. The campaign's rebuilding: only where one of that kind stood */
Bool RA3AIBuild::placeToUnpack( Object *unit, const ThingTemplate *building, const RA3AI::TargetDef &def, Coord3D &at, Real &angle )
{
	const RA3BuildabilityGrid::Search search;		// (nothing changes while it looks: the areas are gathered once, not for each place it tries)
	Site s;
	s.what = building;
	s.unit = unit;
	for (const std::pair<const ObjectID, Unpacking> &u : m_unpacking)
		if (u.first != unit->getID() && (!RA3AIPlayer::tacticsAsOriginal() || std::any_of( m_ai.m_slots.begin(), m_ai.m_slots.end(),
			[&u]( const RA3AIPlayer::TargetSlot &slot ) { return slot.valid && !slot.expired && slot.tactic != 0 && square( slot.at, u.second.at ) == 0.0f; } )))
		{
			std::vector<std::pair<Int, Int> > his;
			RA3BuildabilityGrid::footprintCells( u.second.building, u.second.at, u.second.angle, his );
			s.kept.insert( his.begin(), his.end() );
		}
	if (m_ai.m_useRebuildSystem)
	{
		for (const RA3AIPlayer::RebuildSlot &r : m_ai.m_rebuildSlots)
			if (r.liveId == INVALID_ID && r.tmpl == building)
			{
				at = r.pos;
				angle = r.angle;
				if (fitsUnpacked( s, at, angle, nullptr ))
					return TRUE;
			}
		return FALSE;
	}
	// (8C9B70, E2) one that may unpack beside a construction yard (kind 143: the refinery's core) does not mind its way out.
	// CSE_RA3_AI_UNPACK_YARD_OLD=1: it does, as before
	const char *oldYard = CSE_LOGIC_ENV("CSE_RA3_AI_UNPACK_YARD_OLD");
	const Bool besideYard = !Sage::tiberiumGame() && !(oldYard != nullptr && oldYard[0] == '1') && hasKind( unit->getTemplate(), "AI_CAN_UNPACK_NEAR_CONYARD" );
	if (!besideYard && m_ai.m_buildStarted && started() > def.ignoreConyardEntranceTime)
		for (const ObjectID id : playerObjectSet( player()->getPlayerIndex(), SET_CONYARDS ))
			if (Object *yard = living( id ))
				if (const ExitInterface *exit = yard->getObjectExitInterface())
				{
					Coord3D out;
					if (exit->getNaturalRallyPoint( out, TRUE ))
						s.exits.push_back( out );
				}
	s.clear = def.minDistanceFromConyardEntrance;
	s.fromEnemy = def.minDistanceFromEnemy;

	s.center = *unit->getPosition();
	const RA3AI::SkAIInfo &info = RA3AI::skaiOf( building );
	if (info.present && info.location == DEFENSE)
	{
		Real least = FLT_MAX;
		for (const ObjectID id : playerObjectSet( player()->getPlayerIndex(), SET_STRUCTURES ))
			if (const Object *o = living( id ))
				if (const Object *enemy = nearestAttacker( player(), *o->getPosition() ))
					if (distance2( *o->getPosition(), *enemy->getPosition() ) < least)
					{
						least = distance2( *o->getPosition(), *enemy->getPosition() );
						s.center = *o->getPosition();
					}
	}
	const std::vector<Real> &far_ = def.placementDistances;
	s.most = far_.empty() ? 500.0f : far_.front();
	s.attempts = std::max( (Int)far_.size(), 1 );
	for (; s.attempt < s.attempts; )
	{
		if (findSite( s ))
		{
			at = s.at;
			angle = s.angle;
			return TRUE;
		}
		++s.attempt;
		s.turned = FALSE;
		s.byNode = FALSE;
		if (s.attempt < (Int)far_.size())
		{
			s.least = s.most;
			s.most = far_[s.attempt];
		}
	}
	if (!findAnySite( s, TRUE ))
		return FALSE;
	at = s.at;
	angle = s.angle;
	return TRUE;
}

Bool RA3AIBuild::takesUnpacker( const RA3AI::TeamDef &team, const Object *unit ) const
{
	const ThingTemplate *t = unit->getTemplate();
	return (!team.includeRA3.any() || team.includeRA3.anyOf( t )) && !team.excludeRA3.anyOf( t ) && (!team.filter.isSet() || team.filter.matches( unit, player() ));
}

Bool RA3AIBuild::isStuck( const Object *unit )
{
	const AIUpdateInterface *ai = unit->getAI();
	if (ai == nullptr || !ai->isIdle() || RA3AI::usingPower( unit ))
	{
		m_standing.erase( unit->getID() );
		return FALSE;
	}
	Standing &s = m_standing[unit->getID()];
	if (s.steps > 30 && distance2( *unit->getPosition(), s.at ) < 400.0f)
	{
		m_standing.erase( unit->getID() );
		return TRUE;
	}
	++s.steps;
	s.at = *unit->getPosition();
	return FALSE;
}

Bool RA3AIBuild::placeFor( Object *unit, const RA3AI::TargetDef &def, Coord3D &at )
{
	for (auto it = m_unpacking.begin(); it != m_unpacking.end();)
		it = living( it->first ) == nullptr ? m_unpacking.erase( it ) : std::next( it );
	Unpacking u;
	u.building = RA3AI::unpacksOf( unit->getTemplate() ).building;
	if (!placeToUnpack( unit, u.building, def, u.at, u.angle ))
		return FALSE;
	at = u.at;
	m_unpacking[unit->getID()] = u;
	return TRUE;
}

Bool RA3AIBuild::tellToUnpack( Object *unit )
{
	const auto it = m_unpacking.find( unit->getID() );
	if (it == m_unpacking.end() || unit->getAI() == nullptr)		// (a load: its angle is not kept; its tactic begins anew)
		return FALSE;
	Unpacking &u = it->second;
	const RA3AI::Unpacks &into = RA3AI::unpacksOf( unit->getTemplate() );
	RA3SpecialPowerModule *power = RA3ObjectExtension::specialPowerModule( unit, into.power );
	const RA3SpecialAbilityUpdate *ability = RA3SpecialAbilityUpdate::replacingInto( unit, u.building );
	if (power != nullptr && power->isReady() && ability != nullptr && ability->canReplaceAt( u.at, u.angle ))
	{
		RA3Orders::aiPlayerPowerAtLocation( unit, power, &u.at, u.angle, 0 );
		noteExpander( unit );
	}
	else		// (while it can not do it there yet it walks there)
		RA3Orders::aiMoveToPosition( unit->getAI(), RA3Orders::ORIGIN_AI_PLAYER, &u.at, CMD_FROM_AI );
	if (u.toldAt == 0)
	{
		u.lookedAt = TheGameLogic->getFrame();
		if (reportFrames())
			say( "%s: %s to unpack at %.0f %.0f", TheNameKeyGenerator->keyToName( player()->getPlayerNameKey() ).str(), unit->getTemplate()->getName().str(), u.at.x, u.at.y );
	}
	u.toldAt = TheGameLogic->getFrame();
	return TRUE;
}

Bool RA3AIBuild::goesOnUnpacking( Object *unit, Bool anew )
{
	const UnsignedInt now = TheGameLogic->getFrame();
	const auto it = m_unpacking.find( unit->getID() );
	if (it == m_unpacking.end() || unit->getAI() == nullptr || isStuck( unit ))
		return FALSE;
	Unpacking &u = it->second;
	if (RA3AI::usingPower( unit ))
		return TRUE;
	if (now > u.lookedAt + 2 * LOGICFRAMES_PER_SECOND)
	{
		u.lookedAt = now;
		const RA3SpecialAbilityUpdate *ability = RA3SpecialAbilityUpdate::replacingInto( unit, u.building );
		if (ability == nullptr || !ability->canReplaceAt( u.at, u.angle ))
			return FALSE;
	}
	return !anew && (now <= u.toldAt + 4 || !unit->getAI()->isIdle()) ? TRUE : tellToUnpack( unit );
}

/** (8C84E0) the units that unpack and no other team wants (JapanEggUnpacker: the nanocores, the MCVs), as many at a time as the state has MaxTargets: one. A step
	* is every 0.2 seconds, as the tactics' are. Each is told the place and how it is turned, and again when it has nothing to do; every 2 seconds it is asked whether
	* it can still go there. If not, or when it is stuck, it is given another place */
void RA3AIBuild::unpackCores()
{
	const UnsignedInt now = TheGameLogic->getFrame();
	if (now < m_unpackStep)
		return;
	m_unpackStep = now + LOGICFRAMES_PER_SECOND / 5;
	std::vector<RA3AIPlayer::EggOrder> &told = m_ai.m_eggs;		// (what the others go by: nodeTaken)
	const auto forget = [&told]( ObjectID id ) {
		told.erase( std::remove_if( told.begin(), told.end(), [id]( const RA3AIPlayer::EggOrder &e ) { return e.egg == id; } ), told.end() );
	};
	for (auto it = m_unpacking.begin(); it != m_unpacking.end();)
	{
		Unpacking &u = it->second;
		Object *unit = living( it->first );
		const RA3SpecialAbilityUpdate *ability = unit ? RA3SpecialAbilityUpdate::replacingInto( unit, u.building ) : nullptr;
		Bool goes = ability != nullptr && unit->getAI() != nullptr && unit->getControllingPlayer() == player() && !isStuck( unit );
		if (goes && now > u.lookedAt + 2 * LOGICFRAMES_PER_SECOND)
		{
			u.lookedAt = now;
			goes = RA3AI::usingPower( unit ) || ability->canReplaceAt( u.at, u.angle );
		}
		if (goes)
		{
			if (now > u.toldAt + 4 && unit->getAI()->isIdle() && !RA3AI::usingPower( unit ))
			{
				const RA3AI::Unpacks &into = RA3AI::unpacksOf( unit->getTemplate() );
				RA3SpecialPowerModule *power = RA3ObjectExtension::specialPowerModule( unit, into.power );
				// (8AE090) while it can not do it there yet it walks there
				if (power != nullptr && power->isReady() && ability->canReplaceAt( u.at, u.angle ))
					RA3Orders::aiPlayerPowerAtLocation( unit, power, &u.at, u.angle, 0 );
				else
					RA3Orders::aiMoveToPosition( unit->getAI(), RA3Orders::ORIGIN_AI_PLAYER, &u.at, CMD_FROM_AI );
				u.toldAt = now;
			}
			++it;
			continue;
		}
		forget( it->first );
		it = m_unpacking.erase( it );
	}
	if (now < m_unpackNext)
		return;
	m_unpackNext = now + LOGICFRAMES_PER_SECOND;

	const std::vector<const RA3AI::StateDef *> &states = personality().strategicStates;
	for (size_t i = 0; i < states.size() && i < m_ai.m_strategicOn.size(); ++i)
	{
		const RA3AI::StateDef &state = *states[i];
		if (!m_ai.m_strategicOn[i] || state.targets.empty() || state.targets.front().def->kind != RA3AI::T_UNPACK_PLACEMENT)
			continue;
		for (const RA3AI::TacticDef &tactic : state.tactics)
		{
			if (tactic.kind != RA3AI::TK_EXACT_EXPANSION || (tactic.difficulties & (1 << m_ai.m_level)) == 0 || tactic.teams.empty() || !tactic.teams.front().create.empty())
				continue;
			Int busy = 0;
			for (const std::pair<const ObjectID, Unpacking> &u : m_unpacking)
				busy += u.second.state == (Int)i ? 1 : 0;
			for (const ObjectID id : playerObjectSet( player()->getPlayerIndex(), SET_UNPACKING_UNITS ))
			{
				Object *unit = busy < state.maxTargets ? living( id ) : nullptr;
				if (unit == nullptr || unit->getAI() == nullptr || unit->isDisabled() || m_unpacking.count( id ) != 0 || m_ai.inOperation( id ) || !m_ai.isUnitRecruitable( unit ) ||
					unit->getContainedBy() != nullptr || RA3AI::usingPower( unit ) || !takesUnpacker( tactic.teams.front(), unit ))
					continue;
				const RA3AI::Unpacks &into = RA3AI::unpacksOf( unit->getTemplate() );
				RA3SpecialPowerModule *power = into.building ? RA3ObjectExtension::specialPowerModule( unit, into.power ) : nullptr;
				Unpacking u;
				if (power == nullptr || !power->isReady() || !placeToUnpack( unit, into.building, *state.targets.front().def, u.at, u.angle ))
					continue;
				u.building = into.building;
				u.state = (Int)i;
				u.toldAt = u.lookedAt = now;
				m_unpacking[id] = u;
				forget( id );
				told.push_back( {id, u.at, now} );
				RA3Orders::aiPlayerPowerAtLocation( unit, power, &u.at, u.angle, 0 );
				noteExpander( unit );
				++busy;
				if (reportFrames())
					say( "%s: %s to unpack at %.0f %.0f", TheNameKeyGenerator->keyToName( player()->getPlayerNameKey() ).str(), unit->getTemplate()->getName().str(), u.at.x, u.at.y );
			}
		}
	}
}

/// (8AE090, 8C8790) the time of the last expansion: when the army's expander is told to unpack
void RA3AIBuild::noteExpander( const Object *unit )
{
	if (m_ai.m_army != nullptr && m_ai.m_army->expander == unit->getTemplate())
		m_ai.m_lastExpansionFrame = TheGameLogic->getFrame();
}

/** (8893F0) one that unpacks by itself, where it has gone (SimpleExpansion): turned as it is, a factory towards the nearest enemy, to 45 + 90 n degrees. By the
	* nearest ore mine no one has within 400 there are two places, to its left and to its right: the nearer it may use, and without one where it stands */
void RA3AIBuild::whereToUnpack( Object *unit, const RA3SpecialPowerTemplate *power, const ThingTemplate *building, Coord3D &at, Real &angle ) const
{
	const Coord3D from = *unit->getPosition();
	angle = unit->getOrientation();
	if (hasKind( building, "FS_FACTORY" ))
	{
		const Object *nearest = nullptr;
		Real least = 9999.0f;
		for (const Object *o = TheGameLogic->getFirstObject(); o != nullptr; o = o->getNextObject())
			if (!o->isOffMap() && player()->getRelationship( o->getTeam() ) == ENEMIES && toCircle( from, o ) < least)
			{
				least = toCircle( from, o );
				nearest = o;
			}
		if (nearest != nullptr)
			angle = DETMATH_atan2f( nearest->getPosition()->y - from.y, nearest->getPosition()->x - from.x );
	}
	if (!CC3BuildAssistant::freePlacementOn())
	{
		Coord3D none = from;
		RA3BuildabilityGrid::snapToGrid( none, angle );		// (its angle)
	}

	at = from;
	const Object *node = nullptr;
	Real least = 400.0f;
	for (const ObjectID id : globalObjectSet( SET_ORE_MINES ))
		if (const Object *o = living( id ))
			if (!o->isOffMap() && hasKind( o->getTemplate(), "ORE_NODE" ) && player()->getRelationship( o->getTeam() ) == NEUTRAL && toCircle( from, o ) < least)
			{
				least = toCircle( from, o );
				node = o;
			}
	const RA3SpecialAbilityUpdate *ability = RA3SpecialAbilityUpdate::replacingInto( unit, building );
	// (8893F0 with 83FA00, E1) each side is asked for as an order there would be. CSE_RA3_AI_NODE_USABLE_OLD=1: once, and neither the clock, the money,
	// what disables it nor what it carries
	const char *old = CSE_LOGIC_ENV("CSE_RA3_AI_NODE_USABLE_OLD");
	const Bool asOrder = !Sage::tiberiumGame() && !(old != nullptr && old[0] == '1');
	if (node == nullptr || ability == nullptr || TheRA3SpecialPowerStore == nullptr || (!asOrder && !TheRA3SpecialPowerStore->canUseSpecialPower( unit, power )))
		return;
	Real best = FLT_MAX;
	for (const Real side : {PI / 2, -PI / 2})
	{
		const Real a = node->getOrientation() + side, d = radiusOf( node ) + 15.0f;
		Coord3D c = *node->getPosition();
		c.x += DETMATH_cosf( a ) * d;
		c.y += DETMATH_sinf( a ) * d;
		Real turned = unit->getOrientation();
		if (!CC3BuildAssistant::freePlacementOn())
			RA3BuildabilityGrid::snapToGrid( unit->getTemplate(), c, turned );
		if ((!asOrder || RA3SpecialPowerModule::usableAt( unit, power, &c, angle )) && ability->canReplaceAt( c, angle ) && square( c, from ) <= best)
		{
			best = square( c, from );
			at = c;
		}
	}
}

//-------------------------------------------------------------------------------------------------
// The ore mines, their refineries, their harvesters
//-------------------------------------------------------------------------------------------------
/** (8A3FF0, 8A4790) a new refinery has no harvester; the one it makes is its own, and when that is gone it has none again. (A harvester's mine: the original's
	* miner keeps it, ours only the way it goes now: the last one it went to is remembered here) */
void RA3AIBuild::updateRefineries()
{
	const UnsignedInt now = TheGameLogic->getFrame();
	const Int me = player()->getPlayerIndex();
	if (!m_nodesFound)
	{
		m_nodesFound = TRUE;
		for (const ObjectID id : globalObjectSet( SET_ORE_MINES ))
			m_nodes.push_back( id );
	}
	const std::set<ObjectID> &mine = playerObjectSet( me, SET_REFINERIES );
	for (auto it = m_refineries.begin(); it != m_refineries.end();)
	{
		const Object *his = living( it->second );
		if (it->second != INVALID_ID && (his == nullptr || his->getControllingPlayer() != player()))
			it->second = INVALID_ID;
		it = mine.count( it->first ) == 0 || living( it->first ) == nullptr ? m_refineries.erase( it ) : std::next( it );
	}
	for (const ObjectID id : mine)
	{
		const Object *o = living( id );
		if (o == nullptr)
			continue;
		if (m_refineries.insert( {id, INVALID_ID} ).second)
			m_refineryFrame = now;
		const RA3StructureUnpackUpdate *u = RA3StructureUnpackUpdate::of( o );
		if (u == nullptr || !u->isActive())
			m_refineryDone.insert( {id, now <= m_ai.m_startFrame + 1 ? 0 : now} );
	}
	for (auto it = m_harvesters.begin(); it != m_harvesters.end();)
		it = living( *it ) == nullptr ? m_harvesters.erase( it ) : std::next( it );
	for (const ObjectID id : playerObjectSet( me, SET_HARVESTERS ))
	{
		const Object *o = living( id );
		if (o == nullptr || !m_harvesters.insert( id ).second)
			continue;
		m_refineryFrame = now;
		const auto home = m_refineries.find( o->getProducerID() );
		if (home != m_refineries.end() && home->second == INVALID_ID)
			home->second = id;
	}

}

Int RA3AIBuild::harvestersAt( const Object *node, const Player **first ) const
{
	Int n = 0;
	if (first != nullptr)
		*first = nullptr;
	for (const ObjectID id : globalObjectSet( SET_GLOBAL_HARVESTERS ))
	{
		const Object *o = TheGameLogic->findObjectByID( id );
		const RA3OreMinerBehavior *miner = o ? RA3OreMinerBehavior::of( o ) : nullptr;
		if (miner == nullptr)
			continue;
		// (the module's +52: where it was loaded last; +32: where it went to its place last, a mine or a refinery)
		const SageMachine *root = o->getAI() ? dynamic_cast<const SageMachine *>( o->getAI()->getRootStateMachine() ) : nullptr;
		const Bool loaded = root != nullptr && root->getRA3OreNode() == node->getID();
		n += loaded || miner->getLastDock() == node->getID() ? 1 : 0;
		if (loaded && first != nullptr && *first == nullptr)
			*first = o->getControllingPlayer();
	}
	return n;
}

Int RA3AIBuild::nodeState( const Object *node ) const
{
	Real size = radiusOf( node );
	if (const RA3ProjectedBuildabilityInfo *info = RA3GameObjectTemplate::of( node->getTemplate() ).getProjectedBuildability())
		for (const RA3ProjectedBuildabilityInfo::Area &a : info->m_areas)
			size = std::max( size, a.radiusX );
	Bool near_ = FALSE;
	for (const ObjectID id : globalObjectSet( SET_ORE_REFINERIES ))
	{
		const Object *o = living( id );
		if (o == nullptr || square( *o->getPosition(), *node->getPosition() ) > sqr( radiusOf( o ) + size + 150.0f ))
			continue;
		const RA3StructureUnpackUpdate *u = RA3StructureUnpackUpdate::of( o );
		if (u != nullptr && u->isActive())
			return 1;
		near_ = TRUE;
	}
	return near_ ? 0 : 2;
}

/// one more harvester may go there
Bool RA3AIBuild::nodeIsOpen( const Object *node ) const
{
	const Int state = nodeState( node );
	return state == 2 || (state == 0 && harvestersAt( node, nullptr ) < 1);
}

/// something of an enemy's but his walls
Bool RA3AIBuild::enemyNearNode( const Object *node, Real reach ) const
{
	// (C202E4 in all four: 88848F, 88A485, 8A84E6, 8A98B4; E2) only what it sees. CSE_RA3_AI_NODE_HIDDEN_OLD=1: hidden or not
	const char *old = CSE_LOGIC_ENV("CSE_RA3_AI_NODE_HIDDEN_OLD");
	const Bool seenOnly = !Sage::tiberiumGame() && !(old != nullptr && old[0] == '1');
	SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange( node->getPosition(), reach, FROM_BOUNDINGSPHERE_2D );
	MemoryPoolObjectHolder hold( iter );
	for (const Object *o = iter->first(); o != nullptr; o = iter->next())
		if (enemyOf( player(), o, nullptr ) && !hasKind( o->getTemplate(), "WALL_PIECE" ) && !hasKind( o->getTemplate(), "WALL_HUB" ) && !hasKind( o->getTemplate(), "WALL_SEGMENT" )
			&& !(seenOnly && RA3Visibility::hiddenInScan( o, player() )))
			return TRUE;
	return FALSE;
}

Bool RA3AIBuild::openNodeExists( Real fromEnemy ) const
{
	for (const ObjectID id : m_nodes)
	{
		const Object *node = living( id );
		if (node == nullptr || !nodeIsOpen( node ) || node->isOffMap() || RA3WeaponStatuses::isOn( node, "SKIRMISH_AI_DO_NOT_TAKE" ))
			continue;
		if (fromEnemy <= 0.0f || !enemyNearNode( node, fromEnemy ))
			return TRUE;
	}
	return FALSE;
}

/// (893320) the base the Expansion and the Point heuristics of the data name: rather a main one, rather none it captured, the oldest
const Coord3D *RA3AIBuild::home( Coord3D &at ) const
{
	Criteria c;
	c.excluded = 0;
	c.preferred = BASE_MAIN;
	c.preferredNot = BASE_CAPTURED;
	c.order = ANY_ORDER;		// (0: PREFER_OLDEST, the lowest number)
	const Base *b = closestBase( c, at );
	if (b == nullptr)
		return nullptr;
	at = middleOf( *b );
	return &at;
}

Bool RA3AIBuild::mainBaseAttacked() const
{
	return std::any_of( m_bases.begin(), m_bases.end(), []( const Base &b ) { return (b.flags & BASE_MAIN) != 0 && (b.flags & BASE_UNDER_ATTACK) != 0; } );
}

Object *RA3AIBuild::nodeToExpandTo( const RA3AI::TargetDef &def ) const
{
	Coord3D from = {0.0f, 0.0f, 0.0f};
	Object *best = nullptr;
	Real least = FLT_MAX;
	if (!baseBy( def, from ))
		return nullptr;
	for (const ObjectID id : m_nodes)
	{
		Object *node = living( id );
		if (node == nullptr || node->isOffMap() || !nodeIsOpen( node ) || RA3WeaponStatuses::isOn( node, "SKIRMISH_AI_DO_NOT_TAKE" ) ||
			(def.minDistanceFromEnemy > 0.0f && enemyNearNode( node, def.minDistanceFromEnemy )))
			continue;
		const Coord3D &p = *node->getPosition();
		const Real d = distance2( p, from );
		if (d < least && (def.location & (TheTerrainLogic->isUnderwater( p.x, p.y ) ? RA3AI::LOCATION_WATER : RA3AI::LOCATION_LAND)) != 0)
		{
			least = d;
			best = node;
		}
	}
	return best;
}

/// none is left where it may build: the place ahead of the mine in one of its buildings' areas, not higher or lower than 35
Bool RA3AIBuild::nearbyNodesFull() const
{
	for (const ObjectID id : m_nodes)
	{
		const Object *node = living( id );
		if (node == nullptr || node->isOffMap() || !nodeIsOpen( node ))
			continue;
		const Real d = radiusOf( node ) + 75.0f, a = node->getOrientation();
		Coord3D ahead = *node->getPosition();
		ahead.x += DETMATH_cosf( a ) * d;
		ahead.y += DETMATH_sinf( a ) * d;
		for (const ObjectID other : playerObjectSet( player()->getPlayerIndex(), SET_STRUCTURES ))
		{
			const Object *o = living( other );
			const RA3ProjectedBuildabilityInfo *info = o ? RA3GameObjectTemplate::of( o->getTemplate() ).getProjectedBuildability() : nullptr;
			if (info != nullptr && fabsf( node->getPosition()->z - o->getPosition()->z ) <= 35.0f && sqr( buildRadius( o->getTemplate() ) + 75.0f ) > square( *o->getPosition(), ahead ))
				return FALSE;
		}
	}
	return TRUE;
}

/// (8824F0, E2) whose the first harvester at a mine is, his is the mine. (It asks too that no refinery of his that is up stands by it, 8A3E60; but it
/// looks for them in the player's own list 8, GLOBAL_ORE_REFINERIES, which no player has, so that is always so. A bug of the original's)
Int RA3AIBuild::nodesHeld() const
{
	Int n = 0;
	for (const ObjectID id : m_nodes)
		if (const Object *node = living( id ))
		{
			const Player *first = nullptr;
			n += harvestersAt( node, &first ) > 0 && first == player() ? 1 : 0;
		}
	return n;
}
