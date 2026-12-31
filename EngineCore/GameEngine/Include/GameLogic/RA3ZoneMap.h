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

// FILE: RA3ZoneMap.h //////////////////////////////////////////////////////////////////////////////
// Desc:   which parts of the map are joined, and for whom: Red Alert 3's zones (the pathfinder's +44; the addresses are Red Alert 3
//         1.12's). Zero Hour's is PathfindZoneManager
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#include "Common/GameType.h"
#include <vector>

//-------------------------------------------------------------------------------------------------
/** What the zones are made from: the 20-unit cells and the bridges */
//-------------------------------------------------------------------------------------------------
class RA3ZoneCells
{
public:
	virtual ~RA3ZoneCells() { }

	/// a ground cell: bits 0-3 its type, 4-9 its layer, 10-15 the layer it is a door to, 16 closed to humans, 17-18 the cell's bits
	/// 19-20, 19 a wall that can be scaled (698CE0)
	virtual UnsignedInt keyAt( Int X, Int Y ) const = 0;
	virtual void setZone( Int X, Int Y, Int zone ) = 0;
	virtual void setLayerZone( Int L, Int zone ) = 0;		///< every cell of a bridge's layer (688730)
	virtual Bool isLayerBroken( Int L ) const = 0;			///< (85B5C0) nobody gets over the bridge
};

//-------------------------------------------------------------------------------------------------
/** The map in blocks of 16 x 16 cells. In a block each connected part of cells of one kind is a zone; zones next to each other are
	* joined for a class of surfaces when both are for it, once inside the blocks and once over the whole map. A changed block is made
	* again, and of the joined zones only the ones it touched.
	*
	* The numbers matter: "the terrain's zone" of a structure (terrainRoot) is the highest number of its set, and what that one is joined
	* to is the answer. So the numbers are given and the sets are kept as the original does */
//-------------------------------------------------------------------------------------------------
class RA3ZoneMap
{
public:
	enum { MAX_ZONES = 17000, BLOCK_CELLS = 16, CLASSES = 7, LAYERS = 16 };
	enum { CLASS_AIR = -2, CLASS_NONE = -1 };				///< 688C70's others: joined everywhere, nowhere
	enum : UnsignedInt { KEY_HUMAN_CLOSED = 0x10000 };

	void clear();
	Bool isBuilt() const { return m_built; }
	void markCell( Int X, Int Y );							///< 688ED0: its block made again by the next update
	void update( RA3ZoneCells &cells, Int x0, Int y0, Int x1, Int y1, Bool all );		///< 6A4430

	/// 68C950: the zone all those joined to this one answer with; overMap: across the blocks. human: not through what is closed to them
	Int root( Bool overMap, Int surfaceClass, Int zone, Bool human ) const;
	/// 68C8E0: the same for the ground that would be there without the structures; water: the water too
	Int terrainRoot( Int zone, Bool water ) const;
	/// 689130: a unit gets from a cell of one to a cell of the other
	Bool linked( Int surfaceClass, Int from, Int to, Bool human ) const;
	Bool hasDoors( Int bx, Int by ) const;					///< 68CA00
	Int getZoneLimit() const { return m_top; }

private:
	/// Sets of zones (68A050, 689E20): the parent, the rank, and the members as a chain from the root
	class Sets
	{
	public:
		void allocate();
		void setAlone( UnsignedShort z );
		UnsignedShort find( UnsignedShort z );				///< 689E20 (shortens the way)
		UnsignedShort peek( UnsignedShort z ) const;		///< 689F90
		UnsignedShort nextMember( UnsignedShort z ) const { return m_next[z]; }
		void takeApart( UnsignedShort z );					///< 689E70: everyone in its set alone
		void joinByRank( UnsignedShort a, UnsignedShort b );		///< 692AE0, 68D440
		void joinToHigher( UnsignedShort a, UnsignedShort b );		///< 692B50, 68D4B0
	private:
		void hang( UnsignedShort child, UnsignedShort parent );

		std::vector<UnsignedShort>	m_parent, m_next, m_last;
		std::vector<UnsignedByte>	m_rank;
	};
	struct Near { UnsignedShort zone, sides; };				///< a higher zone beside this one, and along how many cell sides
	struct Door { UnsignedShort zone, layerZone; };
	struct Block { Bool dirty = TRUE; std::vector<Door> doors; };
	struct Rect { Int x0, y0, x1, y1; };

	void makeAll( RA3ZoneCells &cells );
	void makeDirty( RA3ZoneCells &cells );
	void labelBlock( RA3ZoneCells &cells, const Rect &r );									///< 698CE0
	void addBlockSides( RA3ZoneCells &cells, Block &block, const Rect &r, Bool allSides );	///< 6A0B70
	void removeBlock( Block &block, const Rect &r );										///< 699300
	void joinPair( Bool overMap, UnsignedShort a, UnsignedShort b );						///< 695C10
	void joinAgain( Sets &sets, Int surfaceClass, Bool human, Int oldTop );
	void joinTerrainAgain( Int oldTop );
	void collectSet( const Sets &sets, UnsignedShort root );

	Bool canBeBeside( UnsignedShort a, UnsignedShort b ) const;
	void addSide( UnsignedShort a, UnsignedShort b );			///< 6960C0
	void removeSide( UnsignedShort a, UnsignedShort b );		///< 696290
	UnsignedShort takeNumber();
	void setAloneInBlock( UnsignedShort z );
	void setKey( UnsignedShort z, UnsignedInt key );
	void splitHumans();

	Rect rectOf( Int bx, Int by ) const;
	Block &blockAt( Int bx, Int by ) { return m_blocks[(size_t)(bx * m_blocksY + by)]; }
	const Block &blockAt( Int bx, Int by ) const { return m_blocks[(size_t)(bx * m_blocksY + by)]; }
	UnsignedShort &zoneAt( Int X, Int Y ) { return m_zones[(size_t)((X - m_range.x0) * (m_range.y1 - m_range.y0 + 1) + (Y - m_range.y0))]; }

	Bool						m_built = FALSE;
	Rect						m_range = { 0, 0, -1, -1 };
	Int							m_blocksX = 0, m_blocksY = 0;
	std::vector<Block>			m_blocks;					///< by columns
	std::vector<UnsignedShort>	m_zones;					///< the cells'

	std::vector<UnsignedInt>	m_keys;						///< a zone's cells' key
	std::vector<UnsignedShort>	m_uses;						///< a zone's cells; of a number not in use the next one
	UnsignedShort				m_free = 0, m_top = 0;		///< the next number, how many there have been
	UnsignedShort				m_freed = MAX_ZONES;		///< the ones this update gave back, used from the next one on
	UnsignedShort				m_layerZones[LAYERS] = { };
	std::vector<std::vector<Near> >	m_near;					///< by the lower zone, in order
	std::vector<UnsignedByte>	m_changed;					///< this update made it, took it or its neighbours away
	std::vector<UnsignedByte>	m_touched;

	/// [human][over the map][class]. The original has four, by whether the unit opens gates too, which joins nothing. The humans' is
	/// the others' until something is closed to them (m_humansApart)
	Sets						m_sets[2][2][CLASSES];
	Bool						m_humansApart = FALSE;
	Sets						m_terrain, m_terrainWater;	///< structures and clear ground (+85140), and water (+85160)
};
