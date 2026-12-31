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

// FILE: RA3PathGrid.h /////////////////////////////////////////////////////////////////////////////
// Desc:   Red Alert 3's pathfinding grid: its 20-unit cells, the bridges' own cells, and which units claim which cells. The
//         addresses are Red Alert 3 1.12's. Zero Hour's 10-unit cells are PathfindCell
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#include "Lib/BaseType.h"
#include "Common/GameType.h"
#include <map>
#include <vector>

class Object;

//-------------------------------------------------------------------------------------------------
/** One claim of a unit: the cells it stands on, or the cells it goes to (68BF90, E1: the object's +268 record has two, the
	position's at +4 and the goal's at +32, 28 bytes each). The names after the slashes are the claim's own offsets */
//-------------------------------------------------------------------------------------------------
struct RA3PathClaim
{
	enum { NO_CELL = -666666 };

	Int x = NO_CELL, y = NO_CELL;	///< +0 / +4: the cell of its point (68EFE0: an odd width truncated, an even one rounded)
	Int dir = 0;		///< +8: the facing in 12 steps, the position's (the goal's: LARGE_RECTANGLE_PATHFIND alone; else 0)
	Int layer = 1;		///< +12: 1 the ground, 2..15 a bridge's
	Int kind = 0;		///< +16: the chain it is in (RA3PathGrid::ClaimKind)
	Int extra = 0;		///< +20: (the goal's) what the order gave: two units with the same one let each other through (6DD310)
	void *first = nullptr;	///< +24: its nodes, by nextOfUnit (RA3PathGrid's own)
	Int n = 0;			///< (ours) the width it was made with
	Int wide = 0, deep = 0;	///< (ours) its cells along x and y: n each, but a LARGE_RECTANGLE_PATHFIND's

	Bool isSet() const { return x != NO_CELL; }
};

/// The object's +268 record (88 bytes; ours is in RA3AIUpdateInterface). map: the grid's map it was made on (ours; an older one: no claims)
struct RA3PathUnitRec
{
	RA3PathClaim pos;		///< +4
	RA3PathClaim goal;		///< +32
	RA3PathClaim last;		///< +60..+80: the goal noted before it was given back or moved to its feet (its cells are not hung)
	UnsignedInt map = 0;
};

//-------------------------------------------------------------------------------------------------
/** The grid (the pathfinder's +40; 6ADB10 makes it). RA3Pathfinder is one: the searches and the zones use its cells directly */
//-------------------------------------------------------------------------------------------------
class RA3PathGrid
{
public:
	/// A cell's type (48 bytes in the original: +12 bits 0..3; CB122C has the surfaces of each)
	enum { RA3_TYPE_CLEAR = 0, RA3_TYPE_SHALLOW = 1, RA3_TYPE_CLIFF = 2, RA3_TYPE_RUBBLE = 3, RA3_TYPE_OBSTACLE = 4, RA3_TYPE_NO_BRIDGE = 5,
		RA3_TYPE_IMPASSABLE = 6, RA3_TYPE_DEEP = 7, RA3_TYPE_CRUSHABLE = 9, RA3_TYPE_CRUSHABLE_WALL = 10 };
	/// Its flags (+12 bits 16..)
	enum { RA3_CELL_HUMAN_CLOSED = 0x40000, RA3_CELL_PINCHED = 0x10000, RA3_CELL_ROAD = 0x200000, RA3_CELL_SCALEABLE = 0x400000,
		RA3_CELL_WATER_EDGE = 0x800000 };
	struct RA3Cell
	{
		UnsignedByte type;			///< the cell type (above)
		UnsignedByte base;			///< its terrain's type (6891F0's: 0 / 2 / 7), what a structure going leaves
		UnsignedByte ownerBits;		///< 4: its owner is a wall piece (the original's info +36)
		UnsignedInt flags;
		ObjectID owner;				///< the structure on it (info +32)
		UnsignedByte layer;			///< (e6_r30, r30 A B1: cell+12 bits 4-9) 1 the ground; a bridge's layer cell: its layer L (2..15)
		UnsignedByte conn;			///< (bits 10-15) 0 none; a door: the layer cell 1, the ground cell under it L (694DE0)
		Int zone;					///< (cell+8) the raw zone (ra3ZoneRebuild; -1 none)
	};
	// CustomSageEngine (e6_r30; IDA round 30 A B1-B5, 699C60 / 698520 / 694DE0 / 6A54A0) a bridge's layer of the 20-unit cells: its
	// sub-grid (cells by x columns: (x - ox) * h + (y - oy)), its end cells (rec+24..+36: -1 none); slot L = the layer (2..15)
	struct RA3Layer { Int ox, oy, w, h; std::vector<RA3Cell> cells; Int ax, ay, bx, by; Bool on; Int claimBase = 0; };

	/// A cell's five chains of claims (the cell's info, +12..+28)
	enum ClaimKind
	{
		CLAIM_GOAL = 0,			///< the units on the ground: where they go (6B1B40)
		CLAIM_UNUSED = 1,		///< no writer found
		CLAIM_AIR_GOAL = 2,		///< the aircraft that keep a place in the air (6D9430): where they go
		CLAIM_POS = 3,			///< the units on the ground: where they stand or drive (6B1C90)
		CLAIM_HORDE_POS = 4,	///< the HORDE objects': where they are
		CLAIM_KINDS = 5
	};
	/// A unit in a cell's chain (6A77C0; 16 bytes). The last one put in is the first
	struct Claim
	{
		Object *obj;			///< +8 (never a deleted one: ~RA3AIUpdateInterface gives its claims back)
		Claim *next;			///< +0
		Claim *nextOfUnit;		///< +4
		Int cell;				///< +12: the cell (its place in m_claims)
	};

	RA3PathGrid() = default;
	~RA3PathGrid();
	RA3PathGrid( const RA3PathGrid & ) = delete;
	RA3PathGrid &operator=( const RA3PathGrid & ) = delete;

	/// 688230 / 68CDD0 / 68EFE0: a coordinate's cell for a footprint of odd or even width
	static Int ra3CellOf( Real v, Bool odd ) { return odd ? (Int)(v * 0.05f) : (Int)(v * 0.05f + 0.5f); }
	/// 68D0F0: the cell's point for it
	static Real ra3PointOf( Int c, Bool odd ) { return ((Real)c + (odd ? 0.5f : 0.05f)) * 20.0f; }

	// ---- the cells
	Bool ra3In( Int X, Int Y ) const { return !m_ra3Cells.empty() && X >= m_ra3X0 && X <= m_ra3X1 && Y >= m_ra3Y0 && Y <= m_ra3Y1; }
	/// the ground's cell; nullptr off the map or without the classification
	const RA3Cell *ra3Cell( Int X, Int Y ) const { return ra3In( X, Y ) ? &m_ra3Cells[(size_t)ra3Index( X, Y )] : nullptr; }
	RA3Cell *ra3CellW( Int X, Int Y ) { return ra3In( X, Y ) ? &m_ra3Cells[(size_t)ra3Index( X, Y )] : nullptr; }
	/// a bridge's cell; nullptr outside its sub-grid
	RA3Cell *ra3LayerCellW( Int L, Int X, Int Y )
	{
		if (L < 2 || L > 15 || !m_ra3Layer[L].on)
			return nullptr;
		RA3Layer &ly = m_ra3Layer[L];
		if (X < ly.ox || X >= ly.ox + ly.w || Y < ly.oy || Y >= ly.oy + ly.h)
			return nullptr;
		return &ly.cells[(size_t)((X - ly.ox) * ly.h + (Y - ly.oy))];
	}
	/// 544720 + 693DE0: on a layer 2..15 its sub-grid's cell when there and not 5 (no bridge there), else the ground's; a node of
	/// layer L is only where this cell's layer is L
	const RA3Cell *ra3CellL( Int L, Int X, Int Y ) const
	{
		if (L >= 2 && L <= 15 && m_ra3Layer[L].on)
		{
			const RA3Layer &ly = m_ra3Layer[L];
			if (X >= ly.ox && X < ly.ox + ly.w && Y >= ly.oy && Y < ly.oy + ly.h)
			{
				const RA3Cell &lc = ly.cells[(size_t)((X - ly.ox) * ly.h + (Y - ly.oy))];
				if (lc.type != RA3_TYPE_NO_BRIDGE)
					return &lc;
			}
		}
		return ra3Cell( X, Y );
	}

	// ---- the claims, read
	/// The claims are here (Red Alert 3's rules, its cells made; CSE_RA3_PATHGRID_OLD=1: not). Then every question about units
	/// in cells is these functions'; else the 10-unit cells' (getGoalUnit, getPosUnit), as before
	Bool claimsOn() const { return m_claimsOn; }
	/// The cell's chain: for (const Claim *c = firstClaim( L, X, Y, CLAIM_POS ); c != nullptr; c = c->next). The cell is ra3CellL's.
	/// Do not move or stop units in such a loop (their claims change): claimsInCell first
	const Claim *firstClaim( Int L, Int X, Int Y, ClaimKind kind ) const;
	/// The chain copied, in its order: how many (at most maxOut)
	Int claimsInCell( Int L, Int X, Int Y, ClaimKind kind, Object **out, Int maxOut ) const;
	Int claimsInCell( Int L, Int X, Int Y, ClaimKind kind, ObjectID *out, Int maxOut ) const;
	/// Somebody but this one has a claim of the kind there
	Bool claimedByOther( Int L, Int X, Int Y, ClaimKind kind, const Object *obj ) const;
	/// The unit's claims; nullptr: none
	static const RA3PathClaim *goalClaimOf( const Object *obj );
	static const RA3PathClaim *posClaimOf( const Object *obj );
	/// 6DD350 -> 68C030: its goal's cell is the cell it stands on
	static Bool standsOnGoalCell( const Object *obj );
	/// 6DD2D0 -> 68F110: its goal's point, at its layer's height
	static Bool goalClaimPoint( const Object *obj, Coord3D &out );
	/// Where it is and where it goes in cells of 10 (the save's fields, the debug view): AIUpdateInterface's own where a SageOldCells keeps them, else the
	/// claims'; -1 none
	static void cellsOfTen( const Object *obj, ICoord2D &pos, ICoord2D &goal );
	/// 6DD310: the number of the order that sent it, 0 none. It stays when the claim is given back
	static Int goalClaimExtra( const Object *obj );

	// ---- the claims, written (RA3Pathfinder's updateGoal, updatePos, removeGoal and removePos do; nobody else should need to)
	void claimGoal( Object *obj, const Coord3D &pt, Int layer, Int extra = 0 );	///< 6B1B40 (6B30A0, 6B3100, 6DD230, 6DD270)
	void setGoalExtra( Object *obj, Int extra );									///< 6DD2A0
	void claimPos( Object *obj, const Coord3D &pt, Real facing );				///< 6B1C90 (6DD330)
	void giveBackGoal( Object *obj );												///< 69D5F0 (6DD2C0)
	void giveBackPos( Object *obj );												///< 69D610 (6DD340)
	static Bool ra3ReclaimOn();	///< CSE_RA3_GOAL_RECLAIM_OLD=1: no goal is noted, none claimed again
	void noteGoal( Object *obj );													///< 688470 (6DD320)
	void claimNotedGoal( Object *obj );												///< 6B1E60
	void giveBackAll( RA3PathUnitRec &rec );									///< 6A0980: the object goes
	void giveBackWithoutAI( ObjectID id );										///< the same, of one without an AI
	/// 688590: a facing in 12 steps
	static Int ra3DirTo12( Real facing );
	static Bool layerKeepsClaim();	///< (6DD870) another layer: the claim is not given back first (6B1C90 does what there is to do)

	/// 69AB60 / 69AE20 / 6B0DA0 (one walk, E1): f( X, Y ) on the cells of a line, both ends in it; it stops where f is TRUE
	template <class F> static void ra3WalkLine( Int x, Int y, Int ex, Int ey, F f )
	{
		const Int dx = ex > x ? ex - x : x - ex, dy = ey > y ? ey - y : y - ey;
		const Bool steep = dx < dy;
		const Int longer = steep ? dy : dx, shorter = steep ? dx : dy;
		const Int sx = x > ex ? -1 : 1, sy = y > ey ? -1 : 1;
		Int err = 2 * shorter - longer;
		for (Int i = 0; i <= longer; ++i)
		{
			if (f( x, y ))
				return;
			if (err >= 0)
			{
				err += 2 * (shorter - longer);
				x += sx;
				y += sy;
			}
			else
			{
				err += 2 * shorter;
				if (steep)
					y += sy;
				else
					x += sx;
			}
		}
	}
	/// 693000 -> 68E960 (6AE100 -> 6AA170 for the claims, 6A5B90 -> 6A2FB0 for the goal's test, the same, E1): f( X, Y ) on each cell of a
	/// w x h box round the cell turned by angle: straight at 0 and pi and for a square of 3 or less; else its corners in whole cells and
	/// each row from its left side to its right one, in 1/256 of a cell
	template <class F> static void ra3WalkTurnedBox( Int X, Int Y, Int w, Int h, Real angle, F f )
	{
		if (angle == 0.0f || angle == 3.1415927f || (w <= 3 && w == h))
		{
			for (Int y = Y - h / 2; y < Y - h / 2 + h; ++y)
				for (Int x = X - w / 2; x < X - w / 2 + w; ++x)
					f( x, y );
			return;
		}
		const Real cs = (Real)Cos( angle ), sn = (Real)Sin( angle );
		const Real cx = (Real)X, cy = (Real)Y, hh = (Real)h * 0.5f, hw = (Real)w * 0.5f;
		const Real left = cx - cs * hw, low = cy - cs * hh;
		Int px[4] = { (Int)(sn * hh + left), (Int)(sn * hh + cs * hw + cx), (Int)(cs * hw + cx - sn * hh), (Int)(left - sn * hh) };
		Int py[4] = { (Int)(low - sn * hw), (Int)(sn * hw + low), (Int)(sn * hw + cs * hh + cy), (Int)(cs * hh + cy - sn * hw) };
		// (a corner like the one before it goes, and the last ones like the first)
		Int n = 1;
		for (Int k = 1; k < 4; ++k)
			if (px[k] != px[n - 1] || py[k] != py[n - 1])
			{
				px[n] = px[k];
				py[n] = py[k];
				++n;
			}
		while (n > 2 && px[0] == px[n - 1] && py[0] == py[n - 1])
			--n;
		if (n < 3)
			return;
		Int first = 0, last = 0;	// (the first corner is not looked at for the last row: the original's)
		for (Int k = 1; k < n; ++k)
		{
			if (py[k] < py[first] || (py[k] == py[first] && px[k] < px[first]))
				first = k;
			if (py[k] > last)
				last = py[k];
		}
		Int row = py[first];
		if (row == last)
			return;
		struct Side { Int at, x, step, rows; } l = { first, 0, 0, 0 }, r = { first, 0, 0, 0 };
		// a side's next edge that goes down: FALSE when there is none
		auto next = [&]( Side &s, Int dir ) -> Bool
		{
			for (Int tries = 0; tries < n; ++tries)
			{
				const Int to = (s.at + dir + n) % n, rows = py[to] - py[s.at];
				if (rows < 0)
					return FALSE;
				const Int from = s.at;
				s.at = to;
				if (rows == 0)
					continue;
				s.rows = rows;
				s.step = ((px[to] - px[from]) << 8) / rows;
				s.x = s.step / 2 + (px[from] << 8);
				return TRUE;
			}
			return FALSE;
		};
		next( l, -1 );
		next( r, 1 );
		for (; row <= last; ++row)
		{
			for (Int x = (l.x + 128) / 256; x <= (r.x + 128) / 256; ++x)
				f( x, row );
			l.x += l.step;
			if (--l.rows == 0)
				next( l, -1 );
			r.x += r.step;
			if (--r.rows == 0)
				next( r, 1 );
		}
	}

protected:
	Int ra3Index( Int X, Int Y ) const { return (Y - m_ra3Y0) * (m_ra3X1 - m_ra3X0 + 1) + (X - m_ra3X0); }
	/// The claims' tables for the cells just made; on a map of another size every claim is gone, and no unit's record good any more
	void claimsReset( Bool on );
	void claimsAddLayer( Int L );		///< a bridge's sub-grid made
	void claimsClear();

	// CustomSageEngine (push E, round 26 A section 8): Red Alert 3's cells (ra3Cell), row by row; not saved (made again with the
	// map and the structures)
	std::vector<RA3Cell>	m_ra3Cells;							///< +0 / +4
	Int						m_ra3X0 = 0, m_ra3Y0 = 0, m_ra3X1 = -1, m_ra3Y1 = -1;	///< +12..+24: their range, closed
	RA3Layer				m_ra3Layer[16];						///< +85304 + 60 L
	Bool					m_ra3LayersBuilt = FALSE;	///< made with the cells (rules 4, CSE_RA3_G20_LAYERS_OLD unset)
	Int						m_ra3MaxL = 1;		///< the highest layer with a sub-grid (1: none)

private:
	struct CellClaims { Claim *head[CLAIM_KINDS]; CellClaims *nextFree; };
	/// 6A3E10, 693360 (CE3E20 / CE3EB4 are free lists of 256 and 1024): freed ones are used again, the blocks go with the map
	Claim *newClaim();
	void freeClaim( Claim *c );
	CellClaims *newCellClaims();
	Int claimCell( Int L, Int X, Int Y, Bool own ) const;	///< the place in m_claims, -1 none; own: only a cell whose own layer is L (6A77C0)
	void hang( RA3PathClaim &claim, Object *obj, Bool groundToo );	///< 6B0620 -> 6AE100 -> 6A77C0
	void unhang( RA3PathClaim &claim );						///< 6982C0
	RA3PathUnitRec *recOf( Object *obj ) const;				///< nullptr: none (6B1B40: IMMOBILE, no AI); emptied first when of another map
	const RA3PathUnitRec *peekRec( const Object *obj ) const;	///< nullptr: no claims
	mutable std::map<ObjectID, RA3PathUnitRec> m_recsWithoutAI;	///< (7C1C90: a record is the object's, AI or not) theirs; the others' are their AI's

	std::vector<CellClaims *>	m_claims;			///< by cell: the ground's, then each bridge's (claimBase)
	std::vector<Claim *>		m_claimBlocks;
	std::vector<CellClaims *>	m_cellBlocks;
	Claim						*m_freeClaims = nullptr;
	CellClaims					*m_freeCells = nullptr;
	Bool						m_claimsOn = FALSE;
	UnsignedInt					m_claimsMap = 0;
};
