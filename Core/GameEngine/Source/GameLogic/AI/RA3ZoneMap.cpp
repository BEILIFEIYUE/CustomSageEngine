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

// FILE: RA3ZoneMap.cpp ////////////////////////////////////////////////////////////////////////////
// Desc:   which parts of the map are joined, and for whom (RA3ZoneMap.h)
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "GameLogic/RA3ZoneMap.h"

#include <algorithm>

static const Int MAX_RANK = 0xFE;
static const Int LAYER_LAST_KIND = 17;		// 85F8C0's last answer (ours has no cell of it)

static Int typeOf( UnsignedInt key ) { return (Int)(key & 15); }
static Int layerOf( UnsignedInt key ) { return (Int)((key >> 4) & 63); }
static Int doorOf( UnsignedInt key ) { return (Int)((key >> 10) & 63); }

/// 688F30: the cell types a class of surfaces is for; class 0 (one surface alone) joins equal types
static Bool isForClass( Int surfaceClass, UnsignedInt key )
{
	static const UnsignedInt TYPES[RA3ZoneMap::CLASSES] = { 0xFFFF, 0x83, 0x82, 0x201, 0x283, 0x601, 0x683 };
	return ((TYPES[surfaceClass] >> typeOf( key )) & 1) != 0;
}

/// The first part of 695C10 and 688FE0: one type, and one layer or a door to the other's
static Bool isSameGround( UnsignedInt a, UnsignedInt b )
{
	return typeOf( a ) == typeOf( b ) && (layerOf( a ) == layerOf( b ) || layerOf( a ) == doorOf( b ) || doorOf( a ) == layerOf( b )
		|| (doorOf( a ) == LAYER_LAST_KIND && doorOf( b ) == LAYER_LAST_KIND));
}

static Bool isJoined( Int surfaceClass, UnsignedInt a, UnsignedInt b )
{
	if (surfaceClass == 0)
		return isSameGround( a, b );
	return (layerOf( a ) == layerOf( b ) || isSameGround( a, b )) && isForClass( surfaceClass, a ) && isForClass( surfaceClass, b );
}

/// clear or a structure's; with the water, shallow or deep too
static Bool isTerrain( UnsignedInt key, Bool water )
{
	return (((water ? 0x93u : 0x11u) >> typeOf( key )) & 1) != 0;
}

//-------------------------------------------------------------------------------------------------
void RA3ZoneMap::Sets::allocate()
{
	m_parent.assign( MAX_ZONES, 0 );
	m_next.assign( MAX_ZONES, 0 );
	m_last.assign( MAX_ZONES, 0 );
	m_rank.assign( MAX_ZONES, 0 );
}

void RA3ZoneMap::Sets::setAlone( UnsignedShort z )
{
	m_parent[z] = m_next[z] = m_last[z] = z;
	m_rank[z] = 0;
}

UnsignedShort RA3ZoneMap::Sets::peek( UnsignedShort z ) const
{
	while (m_parent[z] != z)
		z = m_parent[z];
	return z;
}

UnsignedShort RA3ZoneMap::Sets::find( UnsignedShort z )
{
	const UnsignedShort root = peek( z );
	while (m_parent[z] != root)
	{
		const UnsignedShort up = m_parent[z];
		m_parent[z] = root;
		z = up;
	}
	return root;
}

void RA3ZoneMap::Sets::takeApart( UnsignedShort z )
{
	z = find( z );
	for (;;)
	{
		const UnsignedShort next = m_next[z];
		setAlone( z );
		if (next == z)
			break;
		z = next;
	}
}

void RA3ZoneMap::Sets::hang( UnsignedShort child, UnsignedShort parent )
{
	m_parent[child] = parent;
	m_next[m_last[parent]] = child;
	m_last[parent] = m_last[child];
	if (m_rank[child] == m_rank[parent] && m_rank[parent] < MAX_RANK)
		++m_rank[parent];
}

void RA3ZoneMap::Sets::joinByRank( UnsignedShort a, UnsignedShort b )
{
	b = find( b );
	a = find( a );
	if (a == b)
		return;
	if (m_rank[a] > m_rank[b])
		hang( b, a );
	else
		hang( a, b );
}

void RA3ZoneMap::Sets::joinToHigher( UnsignedShort a, UnsignedShort b )
{
	b = find( b );
	a = find( a );
	if (a != b)
		hang( std::min( a, b ), std::max( a, b ) );
}

//-------------------------------------------------------------------------------------------------
void RA3ZoneMap::clear()
{
	*this = RA3ZoneMap();
}

void RA3ZoneMap::markCell( Int X, Int Y )
{
	if (X >= 0 && Y >= 0 && X / BLOCK_CELLS < m_blocksX && Y / BLOCK_CELLS < m_blocksY)
		blockAt( X / BLOCK_CELLS, Y / BLOCK_CELLS ).dirty = TRUE;
}

Bool RA3ZoneMap::hasDoors( Int bx, Int by ) const
{
	return bx >= 0 && by >= 0 && bx < m_blocksX && by < m_blocksY && !blockAt( bx, by ).doors.empty();
}

Int RA3ZoneMap::root( Bool overMap, Int surfaceClass, Int zone, Bool human ) const
{
	if (surfaceClass == CLASS_AIR)
		return 1;
	if (surfaceClass < 0 || surfaceClass >= CLASSES || zone < 0 || zone >= m_top)
		return 0;
	return m_sets[human && m_humansApart ? 1 : 0][overMap ? 1 : 0][surfaceClass].peek( (UnsignedShort)zone );
}

Int RA3ZoneMap::terrainRoot( Int zone, Bool water ) const
{
	if (zone < 0 || zone >= m_top)
		return 0;
	return (water ? m_terrainWater : m_terrain).peek( (UnsignedShort)zone );
}

Bool RA3ZoneMap::linked( Int surfaceClass, Int from, Int to, Bool human ) const
{
	if (surfaceClass == CLASS_AIR)
		return TRUE;
	if (surfaceClass < 0 || surfaceClass >= CLASSES || from < 0 || to < 0 || from >= m_top || to >= m_top)
		return FALSE;
	const UnsignedInt a = m_keys[(size_t)from], b = m_keys[(size_t)to];
	return !(human && ((a | b) & KEY_HUMAN_CLOSED) != 0) && isJoined( surfaceClass, a, b );
}

//-------------------------------------------------------------------------------------------------
void RA3ZoneMap::update( RA3ZoneCells &cells, Int x0, Int y0, Int x1, Int y1, Bool all )
{
	if (!all && m_built && m_range.x0 == x0 && m_range.y0 == y0 && m_range.x1 == x1 && m_range.y1 == y1)
	{
		makeDirty( cells );
		return;
	}
	// (692150)
	m_range = { x0, y0, x1, y1 };
	m_blocksX = (x1 - x0 + BLOCK_CELLS) / BLOCK_CELLS;
	m_blocksY = (y1 - y0 + BLOCK_CELLS) / BLOCK_CELLS;
	m_blocks.assign( (size_t)(m_blocksX * m_blocksY), Block() );
	m_zones.assign( (size_t)((x1 - x0 + 1) * (y1 - y0 + 1)), 0 );
	makeAll( cells );
	m_built = TRUE;
}

RA3ZoneMap::Rect RA3ZoneMap::rectOf( Int bx, Int by ) const
{
	Rect r;
	r.x0 = m_range.x0 + bx * BLOCK_CELLS;
	r.y0 = m_range.y0 + by * BLOCK_CELLS;
	r.x1 = std::min( r.x0 + BLOCK_CELLS - 1, m_range.x1 );
	r.y1 = std::min( r.y0 + BLOCK_CELLS - 1, m_range.y1 );
	return r;
}

/// With MAX_ZONES in use the last number again and again, as the original
UnsignedShort RA3ZoneMap::takeNumber()
{
	if (m_free < m_top)
	{
		const UnsignedShort z = m_free;
		m_free = m_uses[z];
		m_uses[z] = 1;
		return z;
	}
	if (m_top >= MAX_ZONES)
		return MAX_ZONES - 1;
	m_uses[m_top++] = 1;
	return m_free++;
}

/// 6A4430 (E1): alone in each of the seven classes' sets inside the blocks, for humans and the others, and in the two of the terrain
void RA3ZoneMap::setAloneInBlock( UnsignedShort z )
{
	for (Int human = 0; human < 2; ++human)
		for (Int k = 0; k < CLASSES; ++k)
			m_sets[human][0][k].setAlone( z );
	m_terrain.setAlone( z );
	m_terrainWater.setAlone( z );
}

/// Ours: what a zone's cells are (6A4430 has it in the zone's own dword, +12); from the first one closed to humans on theirs are kept apart
void RA3ZoneMap::setKey( UnsignedShort z, UnsignedInt key )
{
	m_keys[z] = key;
	if ((key & KEY_HUMAN_CLOSED) != 0 && !m_humansApart)
		splitHumans();
}

/// Until now every join was the same for both
void RA3ZoneMap::splitHumans()
{
	m_humansApart = TRUE;
	for (Int overMap = 0; overMap < 2; ++overMap)
		for (Int k = 0; k < CLASSES; ++k)
			m_sets[1][overMap][k] = m_sets[0][overMap][k];
}

//-------------------------------------------------------------------------------------------------
/** 6A4430's first half (E1), all anew: the bridges' layers 2 to 15 get the first numbers; then the zones of every block (698CE0), then what is
	joined inside and across them (6A0B70); then the sets over the map, from what each zone is next to */
void RA3ZoneMap::makeAll( RA3ZoneCells &cells )
{
	m_free = m_top = 0;
	m_freed = MAX_ZONES;
	m_humansApart = FALSE;
	m_keys.assign( MAX_ZONES, 0 );
	m_uses.assign( MAX_ZONES, 0 );
	m_near.assign( MAX_ZONES, std::vector<Near>() );
	m_changed.assign( MAX_ZONES, 0 );
	for (Int human = 0; human < 2; ++human)
		for (Int overMap = 0; overMap < 2; ++overMap)
			for (Int k = 0; k < CLASSES; ++k)
				m_sets[human][overMap][k].allocate();
	m_terrain.allocate();
	m_terrainWater.allocate();

	for (Int L = 2; L < LAYERS; ++L)
	{
		const UnsignedShort z = takeNumber();
		m_keys[z] = (UnsignedInt)L << 4;
		setAloneInBlock( z );
		m_layerZones[L] = z;
		cells.setLayerZone( L, z );
	}
	for (Int bx = 0; bx < m_blocksX; ++bx)
		for (Int by = 0; by < m_blocksY; ++by)
			labelBlock( cells, rectOf( bx, by ) );
	for (Int bx = 0; bx < m_blocksX; ++bx)
		for (Int by = 0; by < m_blocksY; ++by)
		{
			addBlockSides( cells, blockAt( bx, by ), rectOf( bx, by ), FALSE );
			blockAt( bx, by ).dirty = FALSE;
		}

	for (Int z = 0; z < m_top; ++z)
	{
		for (Int human = 0; human < 2; ++human)
			for (Int k = 0; k < CLASSES; ++k)
				m_sets[human][1][k].setAlone( (UnsignedShort)z );
		m_terrain.setAlone( (UnsignedShort)z );
		m_terrainWater.setAlone( (UnsignedShort)z );
	}
	for (Int z = 0; z < m_top; ++z)
		for (size_t i = 0; i < m_near[(size_t)z].size(); ++i)
			joinPair( TRUE, (UnsignedShort)z, m_near[(size_t)z][i].zone );
}

/** 6A4430's other half (E1), for what has changed: each changed block given up (699300) and made again (698CE0, 6A0B70), and in each set over the
	map only the sets a changed zone was in */
void RA3ZoneMap::makeDirty( RA3ZoneCells &cells )
{
	const Int oldTop = m_top;
	m_changed.assign( MAX_ZONES, 0 );
	for (Int bx = 0; bx < m_blocksX; ++bx)
		for (Int by = 0; by < m_blocksY; ++by)
		{
			Block &block = blockAt( bx, by );
			if (!block.dirty)
				continue;
			const Rect r = rectOf( bx, by );
			removeBlock( block, r );
			labelBlock( cells, r );
			addBlockSides( cells, block, r, TRUE );
			block.dirty = FALSE;
		}
	for (Int human = 0; human < (m_humansApart ? 2 : 1); ++human)
		for (Int k = 0; k < CLASSES; ++k)
			joinAgain( m_sets[human][1][k], k, human != 0, oldTop );
	joinTerrainAgain( oldTop );
	while (m_freed != MAX_ZONES)
	{
		const UnsignedShort z = m_freed;
		m_freed = m_uses[z];
		m_uses[z] = m_free;
		m_free = z;
	}
}

//-------------------------------------------------------------------------------------------------
/** A part gets its number by the order of the labels that end up its root, which is why these are joined by rank too */
//-------------------------------------------------------------------------------------------------
void RA3ZoneMap::labelBlock( RA3ZoneCells &cells, const Rect &r )
{
	enum { CELLS = BLOCK_CELLS * BLOCK_CELLS };
	UnsignedInt keys[BLOCK_CELLS][BLOCK_CELLS];
	Int labels[BLOCK_CELLS][BLOCK_CELLS];
	Int parent[CELLS], rank[CELLS];
	Int count = 0;
	auto rootOf = [&]( Int label ) -> Int
	{
		while (parent[label] != label)
			label = parent[label];
		return label;
	};
	const Int w = r.x1 - r.x0 + 1, h = r.y1 - r.y0 + 1;
	for (Int x = 0; x < w; ++x)
		for (Int y = 0; y < h; ++y)
		{
			keys[x][y] = cells.keyAt( r.x0 + x, r.y0 + y );
			Int label = -1;
			if (x > 0 && keys[x - 1][y] == keys[x][y])
				label = labels[x - 1][y];
			if (y > 0 && keys[x][y - 1] == keys[x][y])
			{
				if (label < 0)
					label = labels[x][y - 1];
				else
				{
					Int up = rootOf( label ), down = rootOf( labels[x][y - 1] );
					if (up != down)
					{
						if (rank[down] > rank[up])
							std::swap( up, down );
						parent[down] = up;
						if (rank[down] == rank[up])
							++rank[up];
					}
				}
			}
			if (label < 0)
			{
				label = count++;
				parent[label] = label;
				rank[label] = 0;
			}
			labels[x][y] = label;
		}

	UnsignedShort numbers[CELLS];
	Bool seen[CELLS];
	for (Int label = 0; label < count; ++label)
	{
		seen[label] = FALSE;
		if (parent[label] != label)
			continue;
		numbers[label] = takeNumber();
		m_changed[numbers[label]] = 1;
		setAloneInBlock( numbers[label] );
	}
	for (Int x = 0; x < w; ++x)
		for (Int y = 0; y < h; ++y)
		{
			const Int label = rootOf( labels[x][y] );
			const UnsignedShort z = numbers[label];
			if (seen[label])
				++m_uses[z];
			else
			{
				seen[label] = TRUE;
				setKey( z, keys[x][y] );
			}
			zoneAt( r.x0 + x, r.y0 + y ) = z;
			cells.setZone( r.x0 + x, r.y0 + y, z );
			if (x > 0 && zoneAt( r.x0 + x - 1, r.y0 + y ) != z)
				joinPair( FALSE, z, zoneAt( r.x0 + x - 1, r.y0 + y ) );
			if (y > 0 && zoneAt( r.x0 + x, r.y0 + y - 1 ) != z)
				joinPair( FALSE, z, zoneAt( r.x0 + x, r.y0 + y - 1 ) );
		}
}

//-------------------------------------------------------------------------------------------------
/** Zones of two layers and two types are never joined: not kept. (A door's cell has its bridge's layer noted, so the two go together) */
//-------------------------------------------------------------------------------------------------
Bool RA3ZoneMap::canBeBeside( UnsignedShort a, UnsignedShort b ) const
{
	return a != b && (layerOf( m_keys[a] ) == layerOf( m_keys[b] ) || typeOf( m_keys[a] ) == typeOf( m_keys[b] ));
}

void RA3ZoneMap::addSide( UnsignedShort a, UnsignedShort b )
{
	std::vector<Near> &beside = m_near[std::min( a, b )];
	const UnsignedShort other = std::max( a, b );
	std::vector<Near>::iterator it = beside.begin();
	while (it != beside.end() && it->zone < other)
		++it;
	if (it != beside.end() && it->zone == other)
	{
		++it->sides;
		return;
	}
	const Near n = { other, 1 };
	beside.insert( it, n );
	m_changed[a] = m_changed[b] = 1;
}

void RA3ZoneMap::removeSide( UnsignedShort a, UnsignedShort b )
{
	std::vector<Near> &beside = m_near[std::min( a, b )];
	const UnsignedShort other = std::max( a, b );
	for (std::vector<Near>::iterator it = beside.begin(); it != beside.end(); ++it)
		if (it->zone == other)
		{
			if (--it->sides == 0)
			{
				beside.erase( it );
				m_changed[a] = m_changed[b] = 1;
			}
			return;
		}
}

/// allSides: the left and the lower neighbour's too (the others are not made again)
void RA3ZoneMap::addBlockSides( RA3ZoneCells &cells, Block &block, const Rect &r, Bool allSides )
{
	auto add = [&]( UnsignedShort a, UnsignedShort b )
	{
		if (canBeBeside( a, b ))
			addSide( a, b );
	};
	block.doors.clear();
	for (Int X = r.x0; X <= r.x1; ++X)
		for (Int Y = r.y0; Y <= r.y1; ++Y)
		{
			const UnsignedShort z = zoneAt( X, Y );
			if (X < r.x1)
				add( z, zoneAt( X + 1, Y ) );
			if (Y < r.y1)
				add( z, zoneAt( X, Y + 1 ) );
			const Int L = doorOf( m_keys[z] );
			if (L >= 2 && L < LAYERS && typeOf( m_keys[z] ) == 0 && !cells.isLayerBroken( L ))
			{
				const Door door = { z, m_layerZones[L] };
				block.doors.push_back( door );
				addSide( door.zone, door.layerZone );
			}
		}
	for (Int Y = r.y0; Y <= r.y1; ++Y)
	{
		if (allSides && r.x0 > m_range.x0)
			add( zoneAt( r.x0, Y ), zoneAt( r.x0 - 1, Y ) );
		if (r.x1 < m_range.x1)
			add( zoneAt( r.x1, Y ), zoneAt( r.x1 + 1, Y ) );
	}
	for (Int X = r.x0; X <= r.x1; ++X)
	{
		if (allSides && r.y0 > m_range.y0)
			add( zoneAt( X, r.y0 ), zoneAt( X, r.y0 - 1 ) );
		if (r.y1 < m_range.y1)
			add( zoneAt( X, r.y1 ), zoneAt( X, r.y1 + 1 ) );
	}
}

void RA3ZoneMap::removeBlock( Block &block, const Rect &r )
{
	auto remove = [&]( UnsignedShort a, UnsignedShort b )
	{
		if (canBeBeside( a, b ))
			removeSide( a, b );
	};
	while (!block.doors.empty())
	{
		const Door door = block.doors.back();
		block.doors.pop_back();
		removeSide( door.zone, door.layerZone );
	}
	for (Int X = r.x0; X <= r.x1; ++X)
		for (Int Y = r.y0; Y <= r.y1; ++Y)
		{
			const UnsignedShort z = zoneAt( X, Y );
			if (X < r.x1)
				remove( z, zoneAt( X + 1, Y ) );
			if (Y < r.y1)
				remove( z, zoneAt( X, Y + 1 ) );
			if (z == MAX_ZONES - 1 || --m_uses[z] != 0)		// (the last number: shared when they ran out; never given back)
				continue;
			m_uses[z] = m_freed;
			m_freed = z;
			m_changed[z] = 1;
			for (Int human = 0; human < (m_humansApart ? 2 : 1); ++human)
				for (Int k = 0; k < CLASSES; ++k)
					m_sets[human][0][k].takeApart( z );
		}
	for (Int Y = r.y0; Y <= r.y1; ++Y)
	{
		if (r.x0 > m_range.x0)
			remove( zoneAt( r.x0, Y ), zoneAt( r.x0 - 1, Y ) );
		if (r.x1 < m_range.x1)
			remove( zoneAt( r.x1, Y ), zoneAt( r.x1 + 1, Y ) );
	}
	for (Int X = r.x0; X <= r.x1; ++X)
	{
		if (r.y0 > m_range.y0)
			remove( zoneAt( X, r.y0 ), zoneAt( X, r.y0 - 1 ) );
		if (r.y1 < m_range.y1)
			remove( zoneAt( X, r.y1 ), zoneAt( X, r.y1 + 1 ) );
	}
}

//-------------------------------------------------------------------------------------------------
void RA3ZoneMap::joinPair( Bool overMap, UnsignedShort a, UnsignedShort b )
{
	const UnsignedInt ka = m_keys[a], kb = m_keys[b];
	for (Int human = 0; human < (m_humansApart ? 2 : 1); ++human)
	{
		if (human != 0 && ((ka | kb) & KEY_HUMAN_CLOSED) != 0)
			continue;
		for (Int k = 0; k < CLASSES; ++k)
			if (isJoined( k, ka, kb ))
				m_sets[human][overMap ? 1 : 0][k].joinByRank( a, b );
	}
	if (!overMap || layerOf( ka ) != layerOf( kb ))
		return;
	if (isTerrain( ka, FALSE ) && isTerrain( kb, FALSE ))
		m_terrain.joinToHigher( a, b );
	if (isTerrain( ka, TRUE ) && isTerrain( kb, TRUE ))
		m_terrainWater.joinToHigher( a, b );
}

void RA3ZoneMap::collectSet( const Sets &sets, UnsignedShort root )
{
	m_touched[root] = 1;
	for (UnsignedShort z = root; sets.nextMember( z ) != z; )
	{
		z = sets.nextMember( z );
		m_touched[z] = 1;
	}
}

/// (6A4430) the sets the changed zones were in: apart, and joined again by what is beside what now
void RA3ZoneMap::joinAgain( Sets &sets, Int surfaceClass, Bool human, Int oldTop )
{
	m_touched.assign( MAX_ZONES, 0 );
	for (Int i = 0; i < m_top; ++i)
	{
		if (!m_changed[(size_t)i])
			continue;
		const UnsignedShort z = (UnsignedShort)i;
		if (i >= oldTop)
		{
			sets.setAlone( z );
			m_touched[z] = 1;
			continue;
		}
		collectSet( sets, sets.find( z ) );
		sets.takeApart( z );
	}
	for (Int i = 0; i < m_top; ++i)
	{
		if (!m_touched[(size_t)i])
			continue;
		const std::vector<Near> &beside = m_near[(size_t)i];
		for (size_t n = 0; n < beside.size(); ++n)
			if (linked( surfaceClass, i, beside[n].zone, human ))
				sets.joinByRank( (UnsignedShort)i, beside[n].zone );
	}
}

/// (6A4430) Unlike joinPair, water next to water is not joined again: only from the ground and the structures on. As the original
void RA3ZoneMap::joinTerrainAgain( Int oldTop )
{
	m_touched.assign( MAX_ZONES, 0 );
	for (Int i = 0; i < m_top; ++i)
	{
		if (!m_changed[(size_t)i])
			continue;
		const UnsignedShort z = (UnsignedShort)i;
		if (i >= oldTop)
		{
			m_terrain.setAlone( z );
			m_terrainWater.setAlone( z );
			m_touched[z] = 1;
			continue;
		}
		collectSet( m_terrain, m_terrain.find( z ) );
		collectSet( m_terrainWater, m_terrainWater.find( z ) );
		m_terrain.takeApart( z );
		m_terrainWater.takeApart( z );
	}
	for (Int i = 0; i < m_top; ++i)
	{
		const UnsignedInt key = m_keys[(size_t)i];
		if (!m_touched[(size_t)i] || !isTerrain( key, FALSE ))
			continue;
		const std::vector<Near> &beside = m_near[(size_t)i];
		for (size_t n = 0; n < beside.size(); ++n)
		{
			const UnsignedInt other = m_keys[beside[n].zone];
			if (layerOf( key ) != layerOf( other ))
				continue;
			if (isTerrain( other, FALSE ))
				m_terrain.joinToHigher( (UnsignedShort)i, beside[n].zone );
			if (isTerrain( other, TRUE ))
				m_terrainWater.joinToHigher( (UnsignedShort)i, beside[n].zone );
		}
	}
}
