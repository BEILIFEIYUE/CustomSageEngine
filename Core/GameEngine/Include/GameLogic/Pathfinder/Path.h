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

#pragma once

#include "Common/GameMemory.h"
#include "Common/Snapshot.h"
#include "GameLogic/LocomotorSet.h"

class Object;
class PathNode;

struct PathfindLocoProps
{
	LocomotorSurfaceTypeMask m_surfaces;
	Bool m_downhillOnly;

	PathfindLocoProps( LocomotorSurfaceTypeMask surfaces = NO_SURFACES, Bool downhillOnly = FALSE )
		: m_surfaces( surfaces ), m_downhillOnly( downhillOnly ) { }
	PathfindLocoProps( const LocomotorSet &set )
		: m_surfaces( set.getValidSurfaces() ), m_downhillOnly( set.isDownhillOnly() ) { }

	LocomotorSurfaceTypeMask getValidSurfaces() const { return m_surfaces; }
	Bool isDownhillOnly() const { return m_downhillOnly; }
};

struct ClosestPointOnPathInfo
{
	Real								distAlongPath;
	Coord3D							posOnPath;
	PathfindLayerEnum		layer;
};

/**
 * This class encapsulates a "path" returned by the Pathfinder.
 */
class Path : public MemoryPoolObject, public Snapshot
{
public:
	Path();

	PathNode *getFirstNode() { return m_path; }
	PathNode *getLastNode() { return m_pathTail; }

	void updateLastNode( const Coord3D *pos );

	void prependNode( const Coord3D *pos, PathfindLayerEnum layer );				///< Create a new node at the head of the path
	void appendNode( const Coord3D *pos, PathfindLayerEnum layer );				///< Create a new node at the end of the path
	void setBlockedByAlly(Bool blocked) {m_blockedByAlly = blocked;}
	Bool getBlockedByAlly() {return m_blockedByAlly;}
	void optimize( const Object *obj, LocomotorSurfaceTypeMask acceptableSurfaces, Bool blocked );			///< Optimize the path to discard redundant nodes

	void optimizeGroundPath( Bool crusher, Int diameter );			///< Optimize the ground path to discard redundant nodes

	/// Given a location, return nearest location on path, and along-path dist to end as function result
	void computePointOnPath( const Object *obj, const PathfindLocoProps& locomotorSet, const Coord3D& pos, ClosestPointOnPathInfo& out);

	/// Given a location, return nearest location on path, and along-path dist to end as function result
	void peekCachedPointOnPath( Coord3D& pos ) const {pos = m_cpopOut.posOnPath;}

	/// Given a flight path, compute the distance to goal (0 if we are past it) & return the goal pos.
	Real computeFlightDistToGoal( const Coord3D *pos, Coord3D& goalPos );

	/// Given a location, return closest location on path, and along-path dist to end as function result
	void markOptimized() {m_isOptimized = true;}

	/// OpenCNC (rules 4, the four-switch package B; r32 B R32-06, E1 + E2) Red Alert 3's cursor on the path (+0x24 the node,
	/// +0x28 its t), moved on by 69D770 only (each move step: AIUpdateInterface::ra3PathStepped); a new path: none (the head),
	/// t 0. Not saved (as the path's other rules-4 state: a loaded game's cursor is the head)
	PathNode *ra3CursorNode() { return m_ra3Cursor != nullptr ? m_ra3Cursor : m_path; }
	Real ra3CursorT() const { return m_ra3CursorT; }
	void ra3ResetCursor() { m_ra3Cursor = m_path; m_ra3CursorT = 0.0f; }
	/// 691A70: the point R on along the optimized chain from the cursor (no special nodes here: STAND-IN, as the mover's)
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
	/// OpenCNC (rules 4, P-D PF-04; Pathfinder::ra3Ring2CurveOn, GGC_RA3_RING2_CURVE_OLD) 6AD3A0 (goal20.c) builds the curve in
	/// the path itself: the nodes before it become the +0x40 / +0x44 copy (698B70 along +0; here the nodes themselves, their
	/// links kept: the seed cursor's and the seeds' raw chain), the path's chain the curve's points (698A40 / 6967B0: +0 and
	/// +8 linear, +28 = canOpt), the cursor the head, ring 2's state anew. out: the nodes made, in order. Again on a curved
	/// path: its curve replaced, the copy kept
	void ra3TakeCurve( const Coord3D *pos, const Int *layer, const unsigned char *canOpt, Int count, PathNode **out );
	Bool ra3Curved() const { return m_ra3Curved; }
	/// (P-D PF-04) bumped when the chain or its cursor changes in place (ring 2, 6B1F50): the mover takes them again
	UnsignedInt ra3Serial() const { return m_ra3Serial; }
	void ra3NoteChanged() { ++m_ra3Serial; }
	/// (P-D PF-04) the cursor put on a node of the path (the mover's: one cursor, AIUpdateInterface::ra3PathStepped)
	void ra3SetCursor( PathNode *n, Real t ) { m_ra3Cursor = n; m_ra3CursorT = t; }

protected:
	// snapshot interface
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;

protected:
	enum {MAX_CPOP=20};			///< Max times we will return the cached cpop.
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( Path, "PathPool" );							///< @todo Set real numbers for mem alloc

	PathNode*		m_path;															///< The list of PathNode objects that define the path
	PathNode*		m_pathTail;
	Bool				m_isOptimized;											///< True if the path has been optimized
	Bool				m_blockedByAlly;										///< An ally needs to move off of this path.
	// caching info for computePointOnPath.
	Bool										m_cpopValid;
	Int											m_cpopCountdown;				///< We only return the same cpop MAX_CPOP times.  It is occasionally possible to get stuck.
	Coord3D									m_cpopIn;
	ClosestPointOnPathInfo	m_cpopOut;
	const PathNode*					m_cpopRecentStart;
	PathNode*								m_ra3Cursor;					///< OpenCNC (B) +0x24 (nullptr: the head)
	Real										m_ra3CursorT;					///< +0x28
	Bool										m_ra3Ring2Done;				///< +0x1E
	PathNode*								m_ra3Ring2From;
	PathNode*								m_ra3SeedCursor;			///< (B) the raw chain's cursor (nullptr: the head)
	Real										m_ra3SeedT;
	Path*										m_ra3Raw;					///< (P-D PF-04) the +0x40 / +0x44 copy, owned (nullptr: none: the path is its own)
	Bool										m_ra3Curved;				///< (P-D PF-04) its chain is the curve (saved: version 2)
	UnsignedInt							m_ra3Serial;				///< (P-D PF-04) ra3NoteChanged
};
