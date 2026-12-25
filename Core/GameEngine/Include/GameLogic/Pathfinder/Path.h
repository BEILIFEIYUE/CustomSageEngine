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
 * This class encapsulates a "path" returned by the Pathfinder: its nodes, their optimized links, its save. How it is straightened and
 * followed is each game's: ZHPath (below), RA3Path. (optimizeGroundPath: findGroundPath's, not cut yet)
 */
class Path : public MemoryPoolObject, public Snapshot
{
public:
	Path();
	static Path *create();		///< the current game's kind of path

	PathNode *getFirstNode() { return m_path; }
	PathNode *getLastNode() { return m_pathTail; }

	void updateLastNode( const Coord3D *pos );

	void prependNode( const Coord3D *pos, PathfindLayerEnum layer );				///< Create a new node at the head of the path
	void appendNode( const Coord3D *pos, PathfindLayerEnum layer );				///< Create a new node at the end of the path
	void setBlockedByAlly(Bool blocked) {m_blockedByAlly = blocked;}
	Bool getBlockedByAlly() {return m_blockedByAlly;}
	virtual void optimize( const Object *obj, LocomotorSurfaceTypeMask acceptableSurfaces, Bool blocked ) = 0;			///< Optimize the path to discard redundant nodes

	void optimizeGroundPath( Bool crusher, Int diameter );			///< Optimize the ground path to discard redundant nodes

	/// Given a location, return nearest location on path, and along-path dist to end as function result
	virtual void computePointOnPath( const Object *obj, const PathfindLocoProps& locomotorSet, const Coord3D& pos, ClosestPointOnPathInfo& out) = 0;

	/// Given a location, return nearest location on path, and along-path dist to end as function result
	void peekCachedPointOnPath( Coord3D& pos ) const {pos = m_cpopOut.posOnPath;}

	/// Given a flight path, compute the distance to goal (0 if we are past it) & return the goal pos.
	virtual Real computeFlightDistToGoal( const Coord3D *pos, Coord3D& goalPos ) = 0;

	/// Given a location, return closest location on path, and along-path dist to end as function result
	void markOptimized() {m_isOptimized = true;}

protected:
	// snapshot interface
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;
	/// the version read (up to it) or written, and what comes after the nodes from version 2 on
	virtual XferVersion getXferVersion( Bool load ) const { return 1; }
	virtual void xferExtension( Xfer *xfer, XferVersion version ) { }

protected:
	enum {MAX_CPOP=20};			///< Max times we will return the cached cpop.
	MEMORY_POOL_GLUE_ABC( Path );
protected:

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
};

/** Zero Hour's */
class ZHPath : public Path
{
public:
	ZHPath() { }

	virtual void optimize( const Object *obj, LocomotorSurfaceTypeMask acceptableSurfaces, Bool blocked ) override;
	virtual void computePointOnPath( const Object *obj, const PathfindLocoProps& locomotorSet, const Coord3D& pos, ClosestPointOnPathInfo& out) override;
	virtual Real computeFlightDistToGoal( const Coord3D *pos, Coord3D& goalPos ) override;

protected:
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( ZHPath, "PathPool" );							///< @todo Set real numbers for mem alloc
};
