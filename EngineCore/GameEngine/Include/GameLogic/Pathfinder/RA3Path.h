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

// FILE: RA3Path.h
// Desc: Red Alert 3's path: its cursor, its raw chain under the curve, ring 2's state

#pragma once

#include "GameLogic/Pathfinder/Path.h"

//-------------------------------------------------------------------------------------------------
class RA3Path : public Path
{
public:
	RA3Path();

	/// (SageOldCells.cpp) the straightening on the cells of 10 (the original's: 6A9DE0, RA3Pathfinder::ra3G20Optimize)
	virtual void optimize( const Object *obj, LocomotorSurfaceTypeMask acceptableSurfaces, Bool blocked ) override;
	/// (SageOldCells.cpp) for Command & Conquer 3 and the old switches (the original's cursor and point ahead: ra3UpdateCursor, ra3Lookahead)
	virtual void computePointOnPath( const Object *obj, const PathfindLocoProps& locomotorSet, const Coord3D& pos, ClosestPointOnPathInfo& out) override;
	virtual Real computeFlightDistToGoal( const Coord3D *pos, Coord3D& goalPos ) override;	///< 691F30

	/// (every path of a Red Alert 3 game is one: Path::create)
	static RA3Path *of( Path *path ) { return static_cast<RA3Path *>( path ); }
	static const RA3Path *of( const Path *path ) { return static_cast<const RA3Path *>( path ); }

	/// CustomSageEngine (rules 4, the four-switch package B; r32 B R32-06, E1 + E2) Red Alert 3's cursor on the path (+0x24 the node,
	/// +0x28 its t), moved on by 69D770 only (each move step: AIUpdateInterface::ra3PathStepped); a new path: none (the head),
	/// t 0. Saved (version 3)
	PathNode *ra3CursorNode() { return m_ra3Cursor != nullptr ? m_ra3Cursor : m_path; }
	Real ra3CursorT() const { return m_ra3CursorT; }
	void ra3ResetCursor() { m_ra3Cursor = m_path; m_ra3CursorT = 0.0f; }
	/// 691A70: the point R on along the optimized chain from the cursor. (It has two kinds of leg of its own, to a node with a waypoint's
	/// number, +0x20, of type 1 or 3. In Red Alert 3 no node has one: 69A070 gives it only where the cell's info +8 is set, which nothing in the
	/// pathfinder writes (E1), 73B200 and 73ACC0 are called by a HordeContain alone (E2: 706EC0, 7A4570, 74EB20), and no object has that)
	void ra3Lookahead( Real R, Coord3D &out );
	/// 69D770 without its tail (the 600 rule / ring 2: the caller's): the cursor to P's segment, from the cursor on only
	/// (a tie: the later segment); opt: along the optimized chain (else the nodes)
	Bool ra3UpdateCursor( const Coord3D &P, Bool opt );
	/// 698960's 68C720: from P to the cursor's next optimized node, then along the optimized chain, each piece max + min / 4
	Real ra3LenFromCursor( const Coord3D &P );
	/// (B; r32 B section 6, E1 + E3) the seed cursor: the original's path +0x44 (6AD3A0's copy of the raw chain, made before
	/// the curve; its next and nextOpt linear) and its cursor. Ours: this path's raw chain (getNext: the curve is the mover's
	/// own), a new path's from its head. 6B4830 before an extend: 69D770 with the unit's position, speed 0, on that chain
	/// from the seed cursor (ra3UpdateSeedCursor); the seeds from the node it gives (an extend that finds none keeps it)
	/// (P-D PF-04) the raw chain: the +0x44 copy once the curve went into the path (ra3TakeCurve), else the path's own
	PathNode *ra3SeedCursorNode() { return m_ra3SeedCursor != nullptr ? m_ra3SeedCursor : ( m_ra3Raw != nullptr && m_ra3Raw->m_path != nullptr ? m_ra3Raw->m_path : m_path ); }
	Bool ra3UpdateSeedCursor( const Coord3D &P );
	/// (B, 6B1F50 / 695BE0) path +0x1E: ring 2 found no more to do (no more pushes); where its last window ended
	Bool ra3Ring2Done() const { return m_ra3Ring2Done; }
	void ra3SetRing2Done() { m_ra3Ring2Done = TRUE; }
	PathNode *ra3Ring2From() const { return m_ra3Ring2From; }
	void ra3SetRing2From( PathNode *n ) { m_ra3Ring2From = n; }
	/// (+0x1D) this walk over the path, in as many windows as it takes, has changed something
	Bool ra3Ring2Changed() const { return m_ra3Ring2Changed; }
	void ra3SetRing2Changed( Bool changed ) { m_ra3Ring2Changed = changed; }
	/// (its request's +56, E1: 6B4830 copies the request, 6B1F50 reads it) the lines tested for it look at moving friends too
	Bool ra3LineMoving() const { return m_ra3LineMoving; }
	void ra3SetLineMoving( Bool moving ) { m_ra3LineMoving = moving; }
	/// CustomSageEngine (rules 4, P-D PF-04; RA3Pathfinder::ra3Ring2CurveOn, CSE_RA3_RING2_CURVE_OLD) 6AD3A0 (goal20.c) builds the curve in
	/// the path itself: the nodes before it become the +0x40 / +0x44 copy (698B70 along +0; here the nodes themselves, their
	/// links kept: the seed cursor's and the seeds' raw chain), the path's chain the curve's points (698A40 / 6967B0: +0 and
	/// +8 linear, +28 = canOpt), the cursor the head, ring 2's state anew. out: the nodes made, in order. Again on a curved
	/// path: its curve replaced, the copy kept
	void ra3TakeCurve( const Coord3D *pos, const Int *layer, const unsigned char *canOpt, Int count, PathNode **out );
	Bool ra3Curved() const { return m_ra3Curved; }
	/// (6AD3A0's callers, E2: 6B20A0, 6B22E0, 6B26E0, 76F200, 7866A0, 786C80 for WINGS) a path made another way is followed as it is: the
	/// mover rounds none of its corners. ring2: may it straighten it: a searched one (6A3CD0's); else not (6B1F50: its request has no object)
	void ra3KeepAsIs( Bool ring2 = FALSE );
	/// (+0x21: 6A56E0 with 1) its first leg is there to brake on: 777DC0 brakes on it, 8084B0 asks for the path again after it
	void ra3SetBrakesFirst() { m_ra3BrakesFirst = TRUE; }
	Bool ra3BrakesFirst() const { return m_ra3BrakesFirst; }
	/// (0x691DA0, E1) what is left of it, from the cursor's node on along the optimized chain, comes within r of p (3D)
	Bool ra3PassesWithin( const Coord3D &p, Real r );
	/// (P-D PF-04) bumped when the chain or its cursor changes in place (ring 2, 6B1F50): the mover takes them again
	UnsignedInt ra3Serial() const { return m_ra3Serial; }
	void ra3NoteChanged() { ++m_ra3Serial; }
	/// (P-D PF-04) the cursor put on a node of the path (the mover's: one cursor, AIUpdateInterface::ra3PathStepped)
	void ra3SetCursor( PathNode *n, Real t ) { m_ra3Cursor = n; m_ra3CursorT = t; }

protected:
	Real oldFlightDistToGoal( const Coord3D *pos, Coord3D& goalPos );	///< (SageOldCells.cpp)
	void xferNode( Xfer *xfer, PathNode *&node, Bool takes );		///< by its place among the path's nodes; -1: none
	virtual XferVersion getXferVersion( Bool load ) const override;
	virtual void xferExtension( Xfer *xfer, XferVersion version ) override;

	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3Path, "RA3Path" );

	PathNode*								m_ra3Cursor;					///< CustomSageEngine (B) +0x24 (nullptr: the head)
	Real										m_ra3CursorT;					///< +0x28
	Bool										m_ra3Ring2Done;				///< +0x1E
	PathNode*								m_ra3Ring2From;
	Bool										m_ra3Ring2Changed = FALSE;
	Bool										m_ra3LineMoving = FALSE;
	PathNode*								m_ra3SeedCursor;			///< (B) the raw chain's cursor (nullptr: the head)
	Real										m_ra3SeedT;
	RA3Path*								m_ra3Raw;					///< (P-D PF-04) the +0x40 / +0x44 copy, owned (nullptr: none: the path is its own)
	Bool										m_ra3Curved;				///< (P-D PF-04) its chain is the curve (saved: version 2)
	UnsignedInt							m_ra3Serial;				///< (P-D PF-04) ra3NoteChanged
	Bool										m_ra3BrakesFirst = FALSE;	///< ra3SetBrakesFirst
};
