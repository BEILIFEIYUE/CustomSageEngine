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

// RA3ContactManager.cpp -- see RA3ContactManager.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include <algorithm>
#include <cmath>

#include "Common/LogicSwitch.h"
#include "Common/LogicSwitch.h"
#include "Common/SageEnums.h"
#include "Common/SageGame.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/Module/CC3Horde.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3ContactManager.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3PartitionManager.h"
#include "GameLogic/RA3PushGame.h"
#include "GameLogic/RA3ShapeTest.h"

//-------------------------------------------------------------------------------------------------
RA3ContactManager::RA3ContactManager() :
	m_all( nullptr ),
	m_count( 0 ),
	m_moved( nullptr ),
	m_nextContact( nullptr ),
	m_updating( FALSE )
{
	m_ends[0] = m_ends[1] = nullptr;
	for( Pair *&list : m_contacts )
		list = nullptr;
}

RA3ContactManager::~RA3ContactManager()
{
	while( m_all )
	{
		removePairs( m_all );
		destroy( m_all );
	}
}

//-------------------------------------------------------------------------------------------------
/// (6FC830, 1.9's 5DF8E6, E1) no INERT nor NO_COLLIDE object. A HORDE only with AIData's HordesWaitForHordes (+210, 1.9's +185): it is on in
/// every game's data
Bool RA3ContactManager::takesPart( const Object *object )
{
	return !object->isKindOf( KINDOF_INERT ) && !object->isKindOf( KINDOF_NO_COLLIDE );
}

//-------------------------------------------------------------------------------------------------
/** 1.9's 5E01FE (E1, E2; Kane's Wrath's 60BA3C the same code) puts each in one group at most, and those of one group do not meet: 1 the
	* IMMOBILE, 2 the props, the infantry, the hordes and their members (status HORDE_MEMBER, which HordeContain gives: 65DB66), 3 the
	* aircraft; what is in none (the vehicles, the projectiles) meets all. As groups and shunned ones here */
//-------------------------------------------------------------------------------------------------
static UnsignedInt tiberiumGroupsOf( const Object *object )
{
	const RA3GameObjectTemplate &t = RA3GameObjectTemplate::of( object->getTemplate() );
	UnsignedInt group = 8, shuns = 0;
	if( object->isKindOf( KINDOF_IMMOBILE ) )
		group = shuns = 1;
	else if( object->isKindOf( KINDOF_INFANTRY ) || t.hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_SIMPLE_OBJECT_PROP ) ||
			t.hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_HORDE ) || CC3HordeMemberUpdate::squadOf( object ) != nullptr )
		group = shuns = 2;
	else if( object->isKindOf( KINDOF_AIRCRAFT ) )
		group = shuns = 4;
	return group | (shuns << 16);
}

//-------------------------------------------------------------------------------------------------
/// (E1; the KindOfs by their numbers there) the group in the low word, the groups it does not meet in the high one
UnsignedInt RA3ContactManager::groupsOf( const Object *object )
{
	if( Sage::tiberiumGame() )
		return tiberiumGroupsOf( object );
	enum { PROP, IMMOBILE, REFINERY, ORE_NODE, AIRFIELD, INFANTRY, VEHICLE, PROJECTILE, HARVESTER, AIRCRAFT, COUNT };
	static const char *const NAMES[COUNT] = { "SIMPLE_OBJECT_PROP", "IMMOBILE", "REFINERY", "ORE_NODE", "AIRFIELD", "INFANTRY", "VEHICLE",
		"PROJECTILE", "HARVESTER", "AIRCRAFT" };
	static const Sage::EnumName *s_kinds = nullptr;
	static Int s_bits[COUNT];
	if( s_kinds != Sage::KindOfNames )
	{
		s_kinds = Sage::KindOfNames;
		for( Int i = 0; i < COUNT; ++i )
			s_bits[i] = RA3GameObjectTemplate::kindOfBit( NAMES[i] );
	}
	const RA3GameObjectTemplate &t = RA3GameObjectTemplate::of( object->getTemplate() );
	auto is = [&t]( Int kind ) { return t.hasKindOfBit( s_bits[kind] ); };

	UnsignedInt group = 0, shuns = 0;
	if( is( PROP ) )
	{
		group = 1;
		shuns = 11;
	}
	else if( is( IMMOBILE ) )
	{
		group = 2;
		shuns = 3;
		if( is( REFINERY ) || is( ORE_NODE ) )
		{
			group = 66;
			shuns = 35;
		}
		else if( is( AIRFIELD ) )
		{
			group = 130;
			shuns = 19;
		}
	}
	else if( is( INFANTRY ) )
	{
		group = 8;
		shuns = 1;
	}
	else if( is( VEHICLE ) || is( PROJECTILE ) )
	{
		group = 4;
		if( is( HARVESTER ) )
		{
			group = 36;
			shuns = 64;
		}
	}
	if( is( AIRCRAFT ) )
	{
		group |= 16;
		shuns |= 128;
	}
	return group | (shuns << 16);
}

//-------------------------------------------------------------------------------------------------
/// where it will be: on along the way it faces (7E2920) at its locomotor's speed (+56; without one 0; one that pauses has kept its own)
static Coord3D placeAhead( const Object *object, Int frames )
{
	Coord3D at = *object->getPosition(), dir;
	object->getUnitDirectionVector3D( dir );
	const Real way = (Real)frames * RA3Push::locomotorSpeed( object );
	at.x += dir.x * way;
	at.y += dir.y * way;
	at.z += dir.z * way;
	return at;
}

Bool RA3ContactManager::meet( const Object *a, const Object *b, Int frames )
{
	return RA3ShapeTest::geometriesTouch( a->getGeometryInfo(), placeAhead( a, frames ), a->getOrientation(), b->getGeometryInfo(),
		placeAhead( b, frames ), b->getOrientation() );
}

//-------------------------------------------------------------------------------------------------
/// 1.9's 80CC43 (E1): a shape's place is on its object's height, its Offset's z only raises its top (80CAC6)
static void placeTiberiumShape( const Object *object, Int i, RA3ShapeTest::Placed &shape )
{
	RA3ShapeTest::placeShape( object, i, shape );
	shape.zLo = object->getPosition()->z;
}

/** 1.9's 5DF45E, 80E1F0 (E1, E2): whether their shapes meet where they are. The second one's sphere reaches as far down as up, the first
	* one's does not reach below its object's place (as the original has it) */
static Bool tiberiumShapesMeet( const Object *a, const Object *b )
{
	RA3ShapeTest::Placed pa, pb;
	for( Int i = 0, na = RA3ShapeTest::shapeCount( a ); i < na; ++i )
	{
		placeTiberiumShape( a, i, pa );
		for( Int j = 0, nb = RA3ShapeTest::shapeCount( b ); j < nb; ++j )
		{
			placeTiberiumShape( b, j, pb );
			if( pb.type == GEOMETRY_SPHERE )
				pb.zLo -= pb.zHi - pb.zLo;
			if( RA3ShapeTest::touch( pa, pb ) )
				return TRUE;
		}
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
RA3ContactManager::Body *RA3ContactManager::add( Object *object )
{
	// taken out and put in again while the contacts were handled: as if nothing had been
	for( Body *body = m_moved; body; body = body->nextMoved )
	{
		if( body->object == object && body->going )
		{
			unlinkMoved( body );
			body->going = FALSE;
			return body;
		}
	}
	Body *body = NEW Body();
	body->object = object;
	body->id = (UnsignedInt)object->getID();
	const UnsignedInt groups = groupsOf( object );
	body->group = (UnsignedShort)groups;
	body->shuns = (UnsignedShort)(groups >> 16);
	for( Int way = 0; way < WAYS; ++way )
	{
		for( Int side = 0; side < 2; ++side )
		{
			body->ends[way][side].body = body;
			body->ends[way][side].isMax = side == 1;
		}
	}
	body->next = m_all;
	body->link = &m_all;
	if( m_all )
		m_all->link = &body->next;
	m_all = body;
	++m_count;
	noteMoved( body );
	return body;
}

void RA3ContactManager::remove( Body *body )
{
	if( m_updating )
	{
		body->going = TRUE;
		noteMoved( body );
		return;
	}
	removePairs( body );
	destroy( body );
}

void RA3ContactManager::noteMoved( Body *body )
{
	if( body->linkMoved )
		return;
	body->nextMoved = m_moved;
	body->linkMoved = &m_moved;
	if( m_moved )
		m_moved->linkMoved = &body->nextMoved;
	m_moved = body;
}

void RA3ContactManager::unlinkMoved( Body *body )
{
	if( body->linkMoved == nullptr )
		return;
	if( body->nextMoved )
		body->nextMoved->linkMoved = body->linkMoved;
	*body->linkMoved = body->nextMoved;
	body->linkMoved = nullptr;
}

void RA3ContactManager::destroy( Body *body )
{
	--m_count;
	if( body->next )
		body->next->link = body->link;
	*body->link = body->next;
	takeOutEnds( body );
	unlinkMoved( body );
	delete body;
}

//-------------------------------------------------------------------------------------------------
void RA3ContactManager::rebuild()
{
	m_unsorted = TRUE;
	for( Body *body = m_all; body; body = body->next )
	{
		removePairs( body );
		takeOutEnds( body );
		body->id = (UnsignedInt)body->object->getID();
		noteMoved( body );
	}
}

//-------------------------------------------------------------------------------------------------
void RA3ContactManager::update()
{
	if( m_all == nullptr )
		return;
	m_updating = TRUE;
	askAgain();
	findContacts();
	tellContacts();
	m_updating = FALSE;
}

//-------------------------------------------------------------------------------------------------
/// a contact of one that has moved is asked again
void RA3ContactManager::askAgain()
{
	for( Pair *list : m_contacts )
	{
		for( Pair *pair = list; pair; pair = pair->nextContact )
		{
			if( pair->body[0]->linkMoved || pair->body[1]->linkMoved )
				pair->state = NOT_ASKED;
		}
	}
}

//-------------------------------------------------------------------------------------------------
/** 6FCEC0, 6FCFA0 (E1): the bounding circle's box round the place two frames ahead; one without a height gets a box of 1 from its lower
	* corner. The cost: 1, and for a move of over 50 11 and 1 more for each 100 past that, at most 10000. 1.9's (5CBC21, 5CBC71, E1): round
	* the place where it is, and only a sphere (its radius) reaches below that (80CDAA) */
//-------------------------------------------------------------------------------------------------
Int RA3ContactManager::box( Body *body )
{
	const Object *object = body->object;
	const Bool tiberium = Sage::tiberiumGame();
	const Coord3D at = placeAhead( object, tiberium ? 0 : 2 );
	const Real r = object->getGeometryInfo().getBoundingCircleRadius();
	Real below = 0.0f, above = 0.0f;
	const Coord3D origin = { 0.0f, 0.0f, 0.0f };
	for( Int i = RA3ShapeTest::shapeCount( object->getGeometryInfo() ); i-- > 0; )
	{
		RA3ShapeTest::Placed shape;
		RA3ShapeTest::placeShape( object->getGeometryInfo(), origin, 0.0f, i, shape );
		below = std::max( below, tiberium ? (shape.type == GEOMETRY_SPHERE ? shape.major : 0.0f) : -shape.zLo );
		above = std::max( above, shape.zHi );
	}
	const Real minX = at.x - r, minY = at.y - r;
	Real maxX = at.x + r, maxY = at.y + r;
	if( minX >= maxX || minY >= maxY || at.z - below >= at.z + above )
	{
		maxX = minX + 1.0f;
		maxY = minY + 1.0f;
	}
	const Real moved = std::max( (Real)fabs( body->ends[0][1].at - maxX ), (Real)fabs( body->ends[1][1].at - maxY ) );
	Int cost = 1;
	if( moved > 50.0f )
		cost = moved >= 1000000.0f ? 10000 : std::min( 11 + (Int)((moved - 50.0f) * 0.01f), 10000 );
	body->ends[0][0].at = minX;
	body->ends[0][1].at = maxX;
	body->ends[1][0].at = minY;
	body->ends[1][1].at = maxY;
	return cost;
}

//-------------------------------------------------------------------------------------------------
static void linkEnd( RA3ContactManager::End *&head, RA3ContactManager::End *end, RA3ContactManager::End *prev )
{
	end->prev = prev;
	end->next = prev ? prev->next : head;
	if( end->next )
		end->next->prev = end;
	if( prev )
		prev->next = end;
	else
		head = end;
}

static void unlinkEnd( RA3ContactManager::End *&head, RA3ContactManager::End *end )
{
	if( end->next )
		end->next->prev = end->prev;
	if( end->prev )
		end->prev->next = end->next;
	else
		head = end->next;
	end->prev = end->next = nullptr;
}

/// those open, the last one opened first
static void openBody( RA3ContactManager::Body *&head, RA3ContactManager::Body *body )
{
	body->nextOpen = head;
	body->linkOpen = &head;
	if( head )
		head->linkOpen = &body->nextOpen;
	head = body;
}

static void closeBody( RA3ContactManager::Body *body )
{
	if( body->nextOpen )
		body->nextOpen->linkOpen = body->linkOpen;
	*body->linkOpen = body->nextOpen;
	body->linkOpen = nullptr;
}

//-------------------------------------------------------------------------------------------------
static Bool sortsAsOriginal()
{
	const char *old = GGC_LOGIC_ENV( "GGC_RA3_END_SORT_OLD" );
	return Sage::isRedAlert3Family() && !( old != nullptr && old[0] == '1' );
}

/// (998AF1 - 998C37, E2) its ends among the others', and it overlaps those open where it begins and those that begin before it ends
void RA3ContactManager::insertEnds( Body *body )
{
	const Bool gatherOnly = m_unsorted && sortsAsOriginal();
	for( Int way = 0; way < WAYS; ++way )
	{
		End &begin = body->ends[way][0], &end = body->ends[way][1];
		if( gatherOnly )
		{
			linkEnd( m_ends[way], &end, nullptr );
			linkEnd( m_ends[way], &begin, nullptr );
			continue;
		}
		Body *opened = nullptr;
		End *prev = nullptr, *at = m_ends[way];
		for( ; at && at->at <= begin.at; prev = at, at = at->next )
		{
			if( at->isMax )
				closeBody( at->body );
			else
				openBody( opened, at->body );
		}
		linkEnd( m_ends[way], &begin, prev );
		prev = &begin;
		if( at )
		{
			while( opened )
			{
				Body *other = opened;
				join( other, body );
				closeBody( other );
			}
			for( ; at && end.at > at->at; prev = at, at = at->next )
			{
				if( !at->isMax )
					join( at->body, body );
			}
		}
		linkEnd( m_ends[way], &end, prev );
	}
	body->placed = TRUE;
}

/// 997DD0 (E1): its ends out of the lists of both ways
void RA3ContactManager::takeOutEnds( Body *body )
{
	if( !body->placed )
		return;
	for( Int way = 0; way < WAYS; ++way )
	{
		unlinkEnd( m_ends[way], &body->ends[way][1] );
		unlinkEnd( m_ends[way], &body->ends[way][0] );
	}
	body->placed = FALSE;
}

//-------------------------------------------------------------------------------------------------
/** The new ones and those of another group are put in where they belong; the others that have moved get their new boxes, and all is sorted
	* again from where it was; if the moves cost more than there are bodies (a game's first update too, 997DA0), all anew */
//-------------------------------------------------------------------------------------------------
void RA3ContactManager::findContacts()
{
	UnsignedInt cost = 0;
	for( Body *body = m_moved, *next; body; body = next )
	{
		next = body->nextMoved;
		if( body->going )
		{
			++cost;
			removePairs( body );
			destroy( body );
			continue;
		}
		const UnsignedInt groups = groupsOf( body->object );
		const Bool same = body->group == (UnsignedShort)groups && body->shuns == (UnsignedShort)(groups >> 16);
		if( same && body->placed )
			continue;
		cost += box( body );
		removePairs( body );
		takeOutEnds( body );
		body->group = (UnsignedShort)groups;
		body->shuns = (UnsignedShort)(groups >> 16);
		insertEnds( body );
		unlinkMoved( body );
	}
	while( m_moved )
	{
		cost += box( m_moved );
		unlinkMoved( m_moved );
	}
	const Bool first = m_unsorted && sortsAsOriginal();
	m_unsorted = FALSE;
	if( first || cost > (UnsignedInt)m_count )
		sortAll();
	else
		sortAgain();
}

//-------------------------------------------------------------------------------------------------
/// (998D36 - 998E20) each end that is before the one before it goes back; a beginning past another's end: they overlap, an end past
/// another's beginning: no more
void RA3ContactManager::sortAgain()
{
	for( Int way = 0; way < WAYS; ++way )
	{
		if( m_ends[way] == nullptr )
			continue;
		for( End *end = m_ends[way]->next, *next; end; end = next )
		{
			next = end->next;
			if( end->at >= end->prev->at )
				continue;
			End *before = end->prev;
			for( ; before && before->at > end->at; before = before->prev )
			{
				if( before->isMax && !end->isMax )
					join( before->body, end->body );
				else if( !before->isMax && end->isMax )
					part( before->body, end->body );
			}
			unlinkEnd( m_ends[way], end );
			linkEnd( m_ends[way], end, before );
		}
	}
}

//-------------------------------------------------------------------------------------------------
/// 9979C0: the ends dealt out to two lists, each the last one first; then runs of the two merged, twice as long each time, each merged run to the one
/// and the other list by turns. Of two at the same place the first list's goes first (so they do not keep their order)
static void sortEnds( std::vector<RA3ContactManager::End *> &ends )
{
	std::vector<RA3ContactManager::End *> from[2], to[2];
	for( size_t i = ends.size(); i-- > 0; )
		from[i & 1].push_back( ends[i] );
	for( size_t run = 1; !from[1].empty(); run *= 2 )
	{
		to[0].clear();
		to[1].clear();
		size_t at[2] = { 0, 0 };
		for( Int out = 0; at[0] < from[0].size(); out ^= 1 )
		{
			size_t stop[2];
			for( Int i = 0; i < 2; ++i )
				stop[i] = at[i] + run < from[i].size() ? at[i] + run : from[i].size();
			while( at[0] < stop[0] || at[1] < stop[1] )
			{
				const Bool second = at[0] == stop[0] || (at[1] < stop[1] && from[0][at[0]]->at > from[1][at[1]]->at);
				to[out].push_back( from[second ? 1 : 0][at[second ? 1 : 0]++] );
			}
		}
		from[0].swap( to[0] );
		from[1].swap( to[1] );
	}
	ends.swap( from[0] );
}

/// sortEnds, then every pair and contact anew
void RA3ContactManager::sortAll()
{
	for( Body *body = m_all; body; body = body->next )
		removePairs( body );
	std::vector<End *> ends;
	for( Int way = 0; way < WAYS; ++way )
	{
		ends.clear();
		for( End *end = m_ends[way]; end; end = end->next )
			ends.push_back( end );
		if( sortsAsOriginal() )
			sortEnds( ends );
		else
			std::stable_sort( ends.begin(), ends.end(), []( const End *a, const End *b ) { return a->at < b->at; } );
		m_ends[way] = nullptr;
		End *prev = nullptr;
		for( End *end : ends )
		{
			end->prev = end->next = nullptr;
			linkEnd( m_ends[way], end, prev );
			prev = end;
		}
		Body *opened = nullptr;
		for( End *end : ends )
		{
			if( end->isMax )
			{
				closeBody( end->body );
				continue;
			}
			for( Body *other = opened; other; other = other->nextOpen )
				join( other, end->body );
			openBody( opened, end->body );
		}
	}
}

//-------------------------------------------------------------------------------------------------
static Bool mayMeet( const RA3ContactManager::Body *a, const RA3ContactManager::Body *b )
{
	return a->group != 0 && b->group != 0 && (b->group & a->shuns) == 0 && (a->group & b->shuns) == 0;
}

static UnsignedInt64 pairKey( const RA3ContactManager::Body *a, const RA3ContactManager::Body *b )
{
	return a->id > b->id ? ((UnsignedInt64)b->id << 32) | a->id : ((UnsignedInt64)a->id << 32) | b->id;
}

void RA3ContactManager::join( Body *a, Body *b )
{
	if( !mayMeet( a, b ) )
		return;
	Pair *&pair = m_pairs[pairKey( a, b )];
	if( pair != nullptr )
	{
		if( ++pair->ways == WAYS )
			addContact( pair );
		return;
	}
	pair = NEW Pair();
	pair->body[0] = a->id > b->id ? b : a;
	pair->body[1] = a->id > b->id ? a : b;
	pair->ways = 1;
	for( Int i = 0; i < 2; ++i )
	{
		pair->next[i] = pair->body[i]->pairs;
		pair->link[i] = &pair->body[i]->pairs;
		if( pair->next[i] )
			pair->next[i]->link[pair->next[i]->body[0] == pair->body[i] ? 0 : 1] = &pair->next[i];
		pair->body[i]->pairs = pair;
	}
}

void RA3ContactManager::part( Body *a, Body *b )
{
	if( !mayMeet( a, b ) )
		return;
	const auto it = m_pairs.find( pairKey( a, b ) );
	if( it == m_pairs.end() )
		return;
	Pair *pair = it->second;
	if( pair->ways == WAYS )
		removeContact( pair );
	if( --pair->ways == 0 )
		freePair( pair );
}

void RA3ContactManager::removePairs( Body *body )
{
	while( body->pairs )
	{
		removeContact( body->pairs );
		freePair( body->pairs );
	}
}

/// 998490 (E1): out of both bodies' lists and out of the table
void RA3ContactManager::freePair( Pair *pair )
{
	for( Int i = 0; i < 2; ++i )
	{
		if( pair->next[i] )
			pair->next[i]->link[pair->next[i]->body[0] == pair->body[i] ? 0 : 1] = pair->link[i];
		*pair->link[i] = pair->next[i];
	}
	m_pairs.erase( pairKey( pair->body[0], pair->body[1] ) );
	delete pair;
}

//-------------------------------------------------------------------------------------------------
void RA3ContactManager::addContact( Pair *pair )
{
	Pair *&list = m_contacts[(pair->body[1]->id + (pair->body[0]->id << 16)) % CONTACT_LISTS];
	pair->state = NOT_ASKED;
	pair->nextContact = list;
	pair->linkContact = &list;
	if( list )
		list->linkContact = &pair->nextContact;
	list = pair;
}

void RA3ContactManager::removeContact( Pair *pair )
{
	if( pair->linkContact == nullptr )
		return;
	if( m_nextContact == pair )
		m_nextContact = pair->nextContact;
	if( pair->nextContact )
		pair->nextContact->linkContact = pair->linkContact;
	*pair->linkContact = pair->nextContact;
	pair->linkContact = nullptr;
}

//-------------------------------------------------------------------------------------------------
/** 9980E0 (E1), 6FD190 (E1): neither is told while one of them has the status NO_COLLISIONS; 1.9's 80172C, 5EE2A8 (E1, E2): only the one that
	* has it is not (its other two conditions are of a field, +1012, that nothing sets). The point and the normal are not set by the
	* original (no collision there reads them): here the middle between the two and the way from the one to the other. Not the original's: a
	* destroyed object is left out, as our collisions have always been (PartitionContactList::processContactList) */
//-------------------------------------------------------------------------------------------------
void RA3ContactManager::tellContacts()
{
	const Bool tiberium = Sage::tiberiumGame();
	// (6FD190, E1) the second one is asked when its turn comes: what the first one did may have given either NO_COLLISIONS.
	// GGC_RA3_CONTACT_RECHECK_OLD=1: both asked before the first is told, as before
	const char *const old = GGC_LOGIC_ENV("GGC_RA3_CONTACT_RECHECK_OLD");
	const Bool askTwice = !tiberium && (old == nullptr || atoi( old ) == 0);
	for( Pair *&list : m_contacts )
	{
		for( Pair *pair = list; pair; pair = m_nextContact )
		{
			m_nextContact = pair->nextContact;
			Object *a = pair->body[0]->object, *b = pair->body[1]->object;
			if( a->isDestroyed() || b->isDestroyed() )
				continue;
			if( pair->state == NOT_ASKED )
				pair->state = (tiberium ? tiberiumShapesMeet( a, b ) : meet( a, b, 2 )) ? MEET : APART;
			if( pair->state == APART )
				continue;
			const Bool tellA = !a->getStatusBits().test( OBJECT_STATUS_NO_COLLISIONS ), tellB = !b->getStatusBits().test( OBJECT_STATUS_NO_COLLISIONS );
			if( tiberium ? !tellA && !tellB : !tellA || !tellB )
				continue;
			const Coord3D &pa = *a->getPosition(), &pb = *b->getPosition();
			Coord3D middle = { (pa.x + pb.x) * 0.5f, (pa.y + pb.y) * 0.5f, (pa.z + pb.z) * 0.5f };
			Coord3D normal = { pb.x - pa.x, pb.y - pa.y, 0.0f };
			const Real length = (Real)sqrt( (double)(normal.x * normal.x + normal.y * normal.y) );
			if( length > 0.0f )
			{
				normal.x /= length;
				normal.y /= length;
			}
			if( tellA && tellB )
				RA3PartitionManager::get()->onContact( a, b );
			if( tellA )
				a->onCollide( b, &middle, &normal );
			normal.x = -normal.x;
			normal.y = -normal.y;
			if( askTwice && (a->getStatusBits().test( OBJECT_STATUS_NO_COLLISIONS ) || b->getStatusBits().test( OBJECT_STATUS_NO_COLLISIONS )) )
				continue;
			if( tellB && !a->isDestroyed() && !b->isDestroyed() )
				b->onCollide( a, &middle, &normal );
		}
	}
	m_nextContact = nullptr;
}
