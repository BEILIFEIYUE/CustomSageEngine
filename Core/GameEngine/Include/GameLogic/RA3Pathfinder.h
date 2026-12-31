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

// FILE: RA3Pathfinder.h ///////////////////////////////////////////////////////////////////////////
// Desc:   the pathfinder of a SAGE game (Red Alert 3's, and the others' that run with its rules): Red Alert 3's 20-unit cells,
//         layers, zones, search order and giving way. Zero Hour's is Pathfinder
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#include "GameLogic/AIPathfind.h"
#include "GameLogic/RA3PathGrid.h"
#include "GameLogic/RA3ZoneMap.h"
#include <map>
#include <set>
#include <vector>

class RA3Locomotor;
class RA3LocomotorSet;
class RA3LocomotorTemplate;
class Waypoint;

//-------------------------------------------------------------------------------------------------
/** Made in Pathfinder's place in a SAGE game (AI::AI) */
//-------------------------------------------------------------------------------------------------
class RA3Pathfinder : public Pathfinder, public RA3PathGrid
{
public:

	RA3Pathfinder();
	virtual ~RA3Pathfinder() override { if (s_the == this) s_the = nullptr; }

	/// the pathfinder for the program's start: this one in a SAGE game
	static Pathfinder *create();
	/// (a game's rules are known) the one it is played with: a SageOldCells in its place, or this one again
	static void chooseForGame();
	/// the game's, nullptr in Zero Hour
	static RA3Pathfinder *get() { return s_the; }
	static Snapshot *requestsSnapshot();	///< (689D00) what it has waiting, for a saved game
	void ra3XferRequests( Xfer *xfer );	///< 6B21A0

	/// CustomSageEngine (push E change 1, IDA round 24 A section 7; AIPathfind.cpp): Red Alert 3's unit rule, line query, search
	/// costs, optimizer and path scan on its 20-unit cells, from rules 3 on with its giving way (ra3E1On);
	/// CSE_RA3_PUSH_E1_OLD=1: ours before
	struct RA3CellCtx
	{
		Bool allyPassed;			///< a5[11]: a friend of another group let through
		Bool allyHigherOrEqual;		///< +48: ... whose priority is not below mine
		Bool enemyUncrushable;		///< +49: a unit not friendly that I cannot crush
		Bool goalClaim;				///< +51: a goal claimed in the cell
		Bool otherDepth;			///< a SUBMARINE and a ship, nothing to each other: +51 is taken back
		Int blockedCells;			///< a5[13]: the footprint's cells I cannot stand on
		void clear() { allyPassed = allyHigherOrEqual = enemyUncrushable = goalClaim = otherDepth = FALSE; blockedCells = 0; }
	};
	enum { RA3Q_FRIEND = 0x02, RA3Q_TERRAIN = 0x04, RA3Q_LAYER = 0x08, RA3Q_ENEMY = 0x10, RA3Q_FRIEND_PRIO = 0x20,
		RA3Q_AVOID = 0x40,		///< (e9_stand, 69BBF0's 0x40: 6F04A0) the units of my avoid records (flagged entries) left out
		RA3Q_EXCEPT = 0x80 };	///< (e9_stand, ours) the query's exception (RA3PushState::queryExcept, AI+384) left out too
	/// CustomSageEngine (push E, IDA round 26 A section 8; AIPathfind.cpp): Red Alert 3's own classification of its 20-unit cells (a
	/// block of 2 x 2 of ours): the cell type (0 clear, 1 shallow water, 2 cliff, 4 a structure's, 5 impassable, 7 deep
	/// water, 9 a crushable obstacle's, 10 a wall piece's) and flags (0x10000 by an obstacle, 0x400000 SCALEABLE_WALL,
	/// 0x800000 the deep water's edge band), made with the map (classifyMap: 6891F0 / 6895E0 / 689A00) and kept by the
	/// structures (classifyObjectFootprint: 6A8EB0), read under rules 4 (ra3E1R4) by the NORMAL search, the optimizer's line
	/// test, the box count and the MOVE AWAY FROM search. (SageOldCells' cells of 10 are not changed by it)
	enum : UnsignedInt { RA3_SURF_HUMAN = 0x80000000u };	///< in ra3SurfMask: a human player's unit, while a script closes ground to them
	enum : UnsignedInt { RA3_SURF_SCALES = 0x40000000u };	///< in ra3SurfMask: one of its locomotors has ScalesWalls (AI+0x215)
	// (the cells themselves, RA3Cell, and the bridges', RA3Layer: RA3PathGrid)
	/// CustomSageEngine (rules 4, E161 12-06, the playtest's issue 1: PT6-1) while one made with on TRUE is alive (the interface's reach query,
	/// CommandXlat's ra3SelectionCanReach; CSE_RA3_UI_ZONEBUILD_OLD is read there), a level-1 table part asked for outside the
	/// logic's update is made at once (ra3ZoneMayBuild): the same table the logic would make, so no logic answer changes
	class RA3UiZoneScope
	{
	public:
		explicit RA3UiZoneScope( Bool on );
		~RA3UiZoneScope();
	private:
		Bool m_on;
	};
	/// (GZ5 gzreads, reads only) who reads Generals' zones: the users (each read in PathfindZoneManager counted for the
	/// outermost tag); a rules-4 game prints them at its end (gzReadsPrint, from reset) when any is not 0
	/// CustomSageEngine (e4_r28; the coordinator's (c) of 11-12) ours, off in a rules-4 game (CSE_RA3_G20_NET_OLD=1: on): the 20-unit search's safety net: obj's requests toward goal go
	/// the way before E4 (ra3G20FallbackOn); ra3G20NoteStuck(obj, goal, stuck): a 20-unit path of obj's toward goal, stuck or
	/// not; TRUE when it turns the net on. Not saved. CSE_RA3_G20_FALLBACK_OLD=1: never
	struct RA3G20Fallback { Real gx, gy; Bool on; };
	/// CustomSageEngine (e4_r28; r27 A 2.5) a point of the hierarchical route (goal first), with the next one toward the start (px, py)
	struct RA3RoutePt { Int x, y, px, py; Int l; Real z; };	///< (e6_r30) l: its layer, z: 68D0F0's height on it (6A5550)
	/// CustomSageEngine (e4_r28; r25 C b4's reading on the 20-unit route: 6ABD90 keeps a cut search, 6AB380 / 6AB630 resume it) a route
	/// search's node, its heap entry, and a cut search kept for the unit that asked (its goal cell, start, best node); not saved
	struct RA3RouteNode { Int g, f, parent; UnsignedByte state; };
	struct RA3RouteHeap { Int f, idx; };
	struct RA3RouteSave { Int gX, gY, sX, sY, sL, gL, bestIdx, bestH; Bool done; std::vector<RA3RoutePt> route; std::map<Int, RA3RouteNode> nodes; std::vector<RA3RouteHeap> heap; std::set<Int> closed;
		Bool r169, r181, hasRecord; Real bestD2; };	///< (e5_r29: ra3G20RouteR29) the request's +169 / +181, its record +196 (the lists, best, bestD2)
	/// CustomSageEngine (e5_r29) what ra3G20RouteR29 tells the NORMAL search: cut (6ABD90's ring 1 push), ranV8 (an extend that ran the
	/// hierarchical search: 6AB630's 69DB00 cuts the old path after the cursor's next node), r181 (the request's +181)
	/// ranOut: the lists ran out before the goal, the route goes to the best node (the request's +168 with +169 0: 6ABD90)
	struct RA3RouteOut { Bool cut, ranV8, r181; Bool ranOut = FALSE; };
	// CustomSageEngine (e4_grid20): the 20-unit search's nodes (index (Y - m_ra3Y0) * W + (X - m_ra3X0)), the cells it touched, its heap
	struct RA3G20Node { UnsignedShort g, f; Int parent; UnsignedByte state, mark; UnsignedShort prog; };	///< prog: 693C20's route progress (node +16)
	struct RA3G20Heap { UnsignedShort f; Int idx; };
	/// ignore: whose cells the next question lets through (69C2E0's +24: once found it stays)
	struct RA3G20Ctx { Bool reject; Int blocked; Bool allyPassed; Bool enemyUncrushable; ObjectID ignore = INVALID_ID; };
	/// 68A870 (E1): the cell a search steps to from (X, Y) of layer L at (x, y), and its layer; nullptr: none
	const RA3Cell *ra3StepTo( Int L, Int x, Int y ) const;
	// CustomSageEngine (e6_r30; IDA round 30 A B7.1, B 30.2.4; 6A4430 / 698CE0 / 6A0B70 / 695C10 / 68C950) the zones: the raw zone of each
	// cell (block-local, cells of one class), a block's adjacency (pairs) and bridge doors (door zone, bridge zone), the class
	// words, and the union-find tables (level 0 / 1 by the surface class 0..2)
	struct RA3ZBlock { std::vector<Int> adj; std::vector<Int> edge; std::vector<Int> portals; Bool dirty; };
	// (e6_r30) the bridges in the route searches: 6AE570's test with 6AB7B0 / 6A6520, 6AB630 (AIPathfind.cpp)
	struct RA3RouteBridgeCtx;
	// (A 4.2) ring 2: the units whose 20-unit path it straightens on (path, where it goes on from, done, last position)
	struct RA3Ring2 { ObjectID id; Path *path; PathNode *from; Bool done; Coord3D lastPos; };

	// what it does in Pathfinder's place
	virtual void gzNoted( const char *what ) const override;
	virtual Path *findPath( Object *obj, const PathfindLocoProps& locomotorSet, const Coord3D *from, const Coord3D *to) override;
	virtual Path *findClosestPath( Object *obj, const PathfindLocoProps& locomotorSet, const Coord3D *from, Coord3D *to, Bool blocked, Real pathCostMultiplier, Bool moveAllies ) override { askedCells10( "findClosestPath" ); return nullptr; }
	virtual Path *findAttackPath( const Object *obj, const PathfindLocoProps& locomotorSet, const Coord3D *from, const Object *victim, const Coord3D* victimPos, const Weapon *weapon ) override;
	virtual Path *findSafePath( const Object *obj, const PathfindLocoProps& locomotorSet, const Coord3D *from, const Coord3D* repulsorPos1, const Coord3D* repulsorPos2, Real repulsorRadius ) override;
	virtual Path *patchPath( const Object *obj, const PathfindLocoProps& locomotorSet, Path *originalPath, Bool blocked ) override;
	virtual void reset() override;
	virtual Bool queueForPath(ObjectID id) override;
	virtual void processPathfindQueue() override;
	virtual void newMap() override;
	virtual void removeGoal( Object *obj) override;
	virtual Bool moveAllies(Object *obj, Path *path) override;
	// (RA3PathfinderGrid.cpp)
	virtual Bool slowDoesPathExist( Object *obj, const Coord3D *from, const Coord3D *to, ObjectID ignoreObject=INVALID_ID ) override;
	virtual Path *getAircraftPath( const Object *obj, const Coord3D *to) override;
	virtual Path *ra3AircraftPath( const Object *obj, const Coord3D *to, Real ahead );	///< (6A56E0) ahead: a first point that far ahead of its nose, 0 none
	Path *ra3WaypointPath( Object *obj, const Waypoint *way, const Coord2D &offset );	///< (6A1B90) from where it is along the waypoints
	Bool ra3NextDoor( Int layer, Int except, ICoord2D from, const ICoord2D &to, ICoord2D &door, Int &beyond ) const;	///< 68D960
	virtual void updateGoal( Object *obj, const Coord3D *newGoalPos, PathfindLayerEnum layer) override;
	virtual void updatePos( Object *obj, const Coord3D *newPos) override;
	virtual void removePos( Object *obj) override;
	using Pathfinder::validMovementPosition;
	virtual Bool validMovementPosition( Bool isCrusher, LocomotorSurfaceTypeMask acceptableSurfaces, PathfindCell *toCell, PathfindCell *fromCell = nullptr ) override { askedCells10( "validMovementPosition" ); return FALSE; }
	using Pathfinder::validMovementTerrain;
	virtual Bool validMovementTerrain( PathfindLayerEnum layer, LocomotorSurfaceTypeMask legalSurfaces, const Coord3D *pos ) override { askedCells10( "validMovementTerrain" ); return FALSE; }
	virtual Bool isAttackViewBlockedByObstacle(const Object* obj, const Coord3D& attackerPos, const Object* victim, const Coord3D& victimPos) override;
	virtual Bool isLinePassable( const Object *obj, LocomotorSurfaceTypeMask acceptableSurfaces, PathfindLayerEnum layer, const Coord3D& startWorld,
		const Coord3D& endWorld, Bool blocked, Bool allowPinched ) override { askedCells10( "isLinePassable" ); return TRUE; }
	virtual Bool adjustDestination(Object *obj, const PathfindLocoProps& locomotorSet, Coord3D *dest, const Coord3D *groupDest=nullptr) override;
	virtual void snapPosition(Object *obj, Coord3D *pos) override;
	virtual void snapClosestGoalPosition(Object *obj, Coord3D *pos) override;
	virtual Bool goalPosition(Object *obj, Coord3D *pos) override;
	virtual void updateLayer(Object *obj, PathfindLayerEnum layer) override;
	virtual Path *getMoveAwayFromPath(Object *obj, Object *otherObj, Path *pathToAvoid, Object *otherObj2, Path *pathToAvoid2) override;
	virtual Bool adjustToPossibleDestination(Object *obj, const PathfindLocoProps& locomotorSet, Coord3D *dest) override { askedCells10( "adjustToPossibleDestination" ); return FALSE; }
	virtual void getRadiusAndCenter(const Object *obj, Int &iRadius, Bool &center) override;
	virtual void classifyObjectFootprint( Object *obj, Bool insert ) override;
	virtual void internal_classifyObjectFootprint( Object *obj, Bool insert ) override { }
	/// Ours: a question of the cells of 10 in a game that has none. Its answer below says nothing about the map: who asks it has another to ask.
	/// Says so once for each question and place it comes from ([cells10]; the addresses are offsets in the exe, as CSE_AIGROUP_TRACE's)
	void askedCells10( const char *what ) const;
	// (Pathfinder's questions of the cells of 10: nobody is there)
	virtual Bool clientSafeQuickDoesPathExist( const PathfindLocoProps& locomotorSet, const Coord3D *from, const Coord3D *to ) override { askedCells10( "clientSafeQuickDoesPathExist" ); return FALSE; }
	virtual Bool clientSafeQuickDoesPathExistForUI( const PathfindLocoProps& locomotorSet, const Coord3D *from, const Coord3D *to ) override { askedCells10( "clientSafeQuickDoesPathExistForUI" ); return FALSE; }
	virtual void forceMapRecalculation() override;
	virtual Path *findGroundPath( const Coord3D *from, const Coord3D *to, Int pathRadius, Bool crusher ) override { askedCells10( "findGroundPath" ); return nullptr; }
	virtual Bool findBrokenBridge( const PathfindLocoProps &locomotorSet, const Coord3D *from, const Coord3D *to, ObjectID *bridgeID ) override { askedCells10( "findBrokenBridge" ); *bridgeID = INVALID_ID; return FALSE; }
	virtual void moveAlliesAwayFromDestination( Object *obj, const Coord3D& destination ) override { askedCells10( "moveAlliesAwayFromDestination" ); }
	virtual Bool isGroundPathPassable( Bool isCrusher, const Coord3D& startWorld, PathfindLayerEnum startLayer, const Coord3D& endWorld, Int pathDiameter ) override { askedCells10( "isGroundPathPassable" ); return TRUE; }
	virtual Bool adjustTargetDestination( const Object *obj, const Object *target, const Coord3D *targetPos, const Weapon *weapon, Coord3D *dest ) override { askedCells10( "adjustTargetDestination" ); return FALSE; }
	virtual Bool isPointOnWall( const Coord3D *pos ) override { return FALSE; }	///< (true here: there are no walls to walk on; 80C280 asks for none)
	virtual PathfindLayerEnum addBridge( Bridge *theBridge ) override;	///< (699C60) the first free layer from 2
	/// CustomSageEngine (0x6A75A0 with 0x6A5F50, 0x6A3540, 0x6A5FC0, 0x6A2E60, 0x69D520, E1) where a thrown object comes down: dest moved to
	/// the nearest cell it may be on (MaxCellsAdjustToPossibleDestination), else to the last good cell of the line from `from`.
	/// CSE_RA3_THROW_LANDCELL_OLD=1: not (ra3ThrowLandCellOn)
	static Bool ra3ThrowLandCellOn();
	void ra3ThrowLanding( const Object *obj, const Coord3D &from, Coord3D &dest ) const;

	/// CustomSageEngine (rules 4, P2 LINE_NOW; IDA round 27 786940 -> 7866A0 -> 70D310, E1) a request served at once, outside the
	/// batches (AIUpdateInterface::requestPath, its line going through): its entry in the queue (one not yet served) goes,
	/// then its doPathfind as the queue serves one. False: no AI (nothing done)
	Bool ra3ServeNow(ObjectID id);
	Bool ra3HasWaiting(ObjectID id) const;	///< (6B0B10) a request of this one is in the queue
	/// CustomSageEngine (rules 4, the four-switch package A; r31 trace T6 E3, 6B4C00 / 6B4F90 static): Red Alert 3 serves the queue
	/// twice a frame, after the commands and after the objects' updates; GameLogic::update calls this first batch before the
	/// objects (processPathfindQueue, from AI::update, is then the second). ra3PfTwiceOn: rules 4 and not CSE_RA3_PF_TWICE_OLD=1
	void ra3PathfindFirstBatch();
	static Bool ra3PfTwiceOn();
	/// CustomSageEngine (P0-5 path cap, rules 4; IDA round 23 23.1): Red Alert 3's per-search cap, partial path and frame budget
	/// (AIPathfind.cpp, before processPathfindQueue). True under rules 4 unless CSE_RA3_PATHCAP_OLD=1
	static Bool ra3PathCapOn();
	/// CustomSageEngine (rules 4, e14_s56: S6; IDA round 31 A 31.1.4 as the coordinator read it 11-14, E1: 8084B0 ar28.c 185-355,
	/// 786940 pq23.c, 6B0B10 gp27.c) Red Alert 3's rules for asking a path again: AIInternalMoveToState::update's
	/// re-request, requestPath's gate on a special path node, the queue's dedupe. Red Alert 3's ruleset with the new
	/// physics, unless CSE_RA3_REPATH_OLD=1 (Generals', as before)
	static Bool ra3RepathNew();
	/// (path cap) AIUpdateInterface::computePath's main grid search (findPath) may give a partial path (6B26E0)
	void ra3SetWantPartial( Bool want ) { m_ra3WantPartial = want; }
	/// (path cap) the last capped search's path is partial (cut by the cap, or to its best cell); reading clears it
	Bool ra3TakePartial() { const Bool partial = m_ra3LastPartial; m_ra3LastPartial = false; return partial; }
	/// (round 25 C b4) the last hierarchical search for id was cut and saved: an extend is asked for at once (6D9200); read
	/// once
	Bool ra3TakeHierCut( ObjectID id ) { const Bool cut = m_ra3HierCutFor == id && id != INVALID_ID; if (cut) m_ra3HierCutFor = INVALID_ID; return cut; }
	/// CustomSageEngine (rules 4): Red Alert 3's pathfinding width of the object in our cells (688230), 0: Generals' rule
	static Int ra3PathfindWidthCells( const Object *obj );
	/// CustomSageEngine (rules 4, F3-3): iterateCellsAlongLine for Red Alert 3's attack view (RA3FsmTable.cpp: 69FED0's walk,
	/// which gives the blocker's id)
	Int ra3CellsAlongLine( const Coord3D &from, const Coord3D &to, PathfindLayerEnum layer,
		Int (*proc)( Pathfinder *, PathfindCell *, PathfindCell *, Int, Int, void * ), void *userData )
		{ return oldCellsAlongLine( from, to, layer, proc, userData ); }
	/// CustomSageEngine (rules 4, F3-3b): checkDestination for Red Alert 3's attack spot (RA3FsmTable.cpp: 813540's "the unit
	/// fits")
	Bool ra3CellFits( const Object *obj, Int cellX, Int cellY, PathfindLayerEnum layer, Int iRadius, Bool center )
		{ return oldCellFits( obj, cellX, cellY, layer, iRadius, center ); }
	/// CustomSageEngine (P-B PF-08, SPOT20; IDA round 33 R33-11, r33_results_C.md section 2.5, E3) 813540's cell test on Red Alert 3's
	/// 20-unit cells for the attack spot (RA3FsmTable.cpp: 82B560 / 82B7D0): the cell through 696FC0's gate, obj's footprint
	/// there (6AC440 -> 6A6E40 -> 69FCF0's cell types); L: 1 the ground, 2..15 a bridge's layer
	/// noClaims: (7F4310, an ability's place) nobody's place looked at
	Bool ra3Spot20Fits( const Object *obj, Int X, Int Y, Int L, Bool noClaims = FALSE ) const;
	/// (the same) the cell's place (Point_times20 / 68D0F0: an odd footprint the centre, an even 20X + 1) at the layer's height
	Coord3D ra3Spot20Point( const Object *obj, Int X, Int Y, Int L ) const;
	Bool ra3Spot20Cells() const { return !m_ra3Cells.empty(); }
	// CustomSageEngine (23; Red Alert 3, Uprising and Command & Conquer 4, not Command & Conquer 3 / Kane's Wrath) the rest of the original's search
	/// one of the switches below (its value): the original's way
	static Bool ra3Search23( const char *old );
	/// 6A6E40 with 69FCF0: obj's footprint fits at the layer's cell (X, Y): its cells there, their terrain for it, and nobody's
	/// place to go to it may not take. noClaims (AI+1084): nobody's place looked at
	Bool ra3G20Fit( const Object *obj, Int X, Int Y, Int L, Bool noClaims = FALSE ) const;
	/// 6AC440 (6A6E40 with nobody passed over): it may stand where it is, its cell as 68CE40 takes it
	Bool ra3FitsWhereItIs( const Object *obj ) const;
	/// 691120 (690F20): the place nearest dest it may walk out to. CSE_RA3_EXIT_SNAP20_OLD=1: adjustToPossibleDestination
	void adjustExitPoint( Object *obj, const PathfindLocoProps &locomotorSet, Coord3D *dest );
	/// 6ACAF0: the same for a passenger that comes out of a door (767E60, 768570). (adjustToPossibleDestination is Zero Hour's: an old switch asks it)
	Bool ra3PossibleDestination( Object *obj, const PathfindLocoProps &locomotorSet, Coord3D *dest );
	/// 6EC330's test of one point: its cell (on the layer of the point 2 above) is another's, no bridge there or impassable
	Bool ra3PointObstructed( const Coord3D &p ) const;
	/// this game has Zero Hour's cells of 10 (the ground's, the buildings', the bridges', their zones): only a SageOldCells has. Without them
	/// getCell gives nullptr
	virtual Bool ra3Map10() const { return FALSE; }
	virtual Bool ra3KeepsCells10() const { return FALSE; }	///< the units have their places in cells of 10 besides (a SageOldCells: always)
	/// the units' claims are in them too
	Bool ra3Claims10() const { return ra3Map10() || !claimsOn(); }
	/// the type of the cell of 20 at that point of layer L, -1 off the map
	Int ra3TypeAt( Int L, const Coord3D &p ) const;
	/// 690470: the object stands on a cliff's cell
	Bool ra3OnCliff( const Object *obj ) const;
	/// 68CFB0: the ground's cell at p, or the nearest on the map
	const RA3Cell *ra3NearestCell( const Coord3D &p ) const;
	/// 6AFA60: one with these surfaces of the locomotor's (no object, no human player's) gets from here to there
	Bool ra3SurfacesReach( UnsignedInt surfaces, const Coord3D &from, const Coord3D &to, ObjectID ignore ) const;
	Int ra3SurfacesCode( UnsignedInt surfaces, const Coord3D &from, const Coord3D &to, ObjectID ignore ) const;	///< the same, 6AF3A0's own answer
	/// 6B2890: the same, to a place round there from which one fires, inner or else outer away
	Int ra3FireCode( const Object *unit, UnsignedInt surfaces, const Coord3D &from, const Coord3D &to, ObjectID ignore, Real inner, Real outer, Bool byKind = FALSE ) const;
	static Bool ra3IsSurfaceClass( UnsignedInt surfaces ) { return surfaces != 0 && ra3ZoneClassMask( surfaces ) != -1; }	///< 688D80
	virtual void changeBridgeState( PathfindLayerEnum layer, Bool repaired ) override { }	///< (a bridge's cells are its layer's own, 694DE0)
	/// 690C20: nobody else stands in the footprint or has its place there (the end of a partial path)
	Bool ra3G20NobodyIn( const Object *obj, Int X, Int Y, Int L ) const;
	/// 6ACF10: the goal to its cell's place, or to one of the 3 x 3 round it
	void ra3G20Snap3x3( const Object *obj, Coord3D *dest ) const;
	/// 6DD470 with the grid's +28..+40: a human player's unit, and the cells of the map it may use
	Bool ra3HumanCells( const Object *obj, Int &x0, Int &y0, Int &x1, Int &y1 ) const;
	/// 696FC0 with the object: ra3G20GateC, but also through startOwner's cells (69FA40) and a leaving miner's ore node (696E40)
	Int ra3GateObj( const Object *obj, const RA3Cell *c, ObjectID ignore, ObjectID startOwner, LocomotorSurfaceTypeMask surfaces,
		UnsignedInt ra3Surfaces ) const;
	/// 6B3360 (type 5, PATCH): obj's way back onto the path it has; nullptr: none
	Path *ra3G20Patch( const Object *obj, LocomotorSurfaceTypeMask surfaces, Path *old );
	// CustomSageEngine (29) every unit on Red Alert 3's own cells
	/// (6DD310) both sent by the same order. CSE_RA3_ORDER_CLAIM_OLD=1: in the same AIGroup, as before
	static Bool ra3SentTogether( const Object *a, const Object *b );
	static Bool ra3OrderClaimOn();
	/// updateGoal, the order's number kept (801F90, 70D310); updateGoal's own claims have none
	void updateGoalOfOrder( Object *obj, const Coord3D *pos, PathfindLayerEnum layer );
	/// (RA3PathAway.cpp) 6B4CF0 (type 7, MOVE AWAY FROM): obj's way off the asker's path and the one before it; nullptr: none within 500 cells
	Path *ra3AwayPath( Object *obj, const Object *asker, Path *askerPath, Path *path2 );
	Bool ra3TakeAwayOverBudget() { const Bool was = m_ra3AwayOverBudget; m_ra3AwayOverBudget = FALSE; return was; }	///< (6B3C90, a2+184) was the last one refused
	/// (RA3PathAway.cpp) 6B3470 (type 3, SAFE): the way to where both places are further than radius
	Path *ra3SafePath( const Object *obj, const Coord3D &from, const Coord3D &place1, const Coord3D &place2, Real radius );
	/// where such a search ends: asked of each cell taken off its open list
	struct RA3SearchEnd
	{
		virtual ~RA3SearchEnd() {}
		virtual Bool at( Int X, Int Y, Int L ) = 0;
	};
	static Bool ra3PatchSearchOn();		///< CSE_RA3_PATCH_SEARCH_OLD=1: the NORMAL search, as before
	static Bool ra3AttackSearchOn();	///< CSE_RA3_ATTACK_SEARCH_OLD=1: a unit without an attack spot moves to its target, as before
	/// 7A9510's case 3: the request's req+60 (6AEA20: what the way so far counts against a best cell), 0 for the others
	void ra3SetBestFactor( Real f ) { m_ra3BestFactor = f; }
	/// 6B3580 (type 1, ATTACK): what the running search attacks, and AI+396 (7EE790: the cap's scale)
	struct RA3AttackAsk { const Object *victim; Coord3D pos; const Weapon *weapon; Real cap; const WeaponTemplate *asked; };
	/// (6B3580: the request's +0x44) the weapon the next ATTACK search was asked for with; nullptr: the one it is given
	void ra3SetAskedWeapon( const WeaponTemplate *weapon ) { m_ra3AskedWeapon = weapon; }
	/// CustomSageEngine (rules 4, E266 12-16, the fifth cycle's no. 2: AIR_GOAL_SPREAD; R52TA-10 / -12, r52_result_TA 4: 6114D0 -> 693A00 with
	/// 6A6E40 / 6D9430 / 6B1B40, E2; t52a p29's eleven aircraft, E3) an aircraft's move end is picked by the units' spiral on Red
	/// Alert 3's cells, a cell fitting when no cell of its n x n box holds ANOTHER aircraft's goal claim (the cell data's +20: nothing
	/// else is looked at), and claimed (n x n) till its next move, its landing or its death. CSE_RA3_AIR_GOAL_SPREAD_OLD=1: none of it
	static Bool ra3AirGoalSpreadOn();
	/// CustomSageEngine (rules 4, Route 1 R1-4 12-19: AIR_SPREAD_FALLBACK; E266-D4, 6114D0 -> 6D9BC0 -> 693A00 -> 6ACF10 -> 6B1B40, E2)
	/// when the 400-cell spiral exhausts its budget, 6ACF10 snaps by odd/even footprint (3x3 scan) and 6B1B40 still claims list 2 (+20).
	/// CSE_RA3_AIR_SPREAD_FALLBACK_OLD=1: returns FALSE unclaimed, as before
	static Bool ra3AirSpreadFallbackOn();
	/// CustomSageEngine (rules 4, Route 1 R1-4 12-19: EXIT_RALLY_REACH; E265-D2 / D3, 7B6A00 + 76C880 + 73A380 + 8026D0, E2)
	/// CSE_RA3_EXIT_RALLY_REACH_OLD=1: Generals' isDoingGroundMovement + adjustDestination gate and neutral 7 leg advance on failure
	static Bool ra3ExitRallyReachOn();
	/// (Route 1 R1-4, 76C880 -> 73A380 Pack_Op) adjusts or appends the exit path's end ignoring factoryID; FALSE when hard-blocked
	Bool ra3PlaceExitPoint( std::vector<Coord3D> &exitPath, Bool hasRally, Object *obj, ObjectID factoryID );
	Bool ra3PointTakes( const Object *obj, const Coord3D &p, Int layer, ObjectID ignore ) const;	///< 69BB70
	Bool ra3ExitPackAdjust( std::vector<Coord3D> &exitPath, Bool hasRally, Object *obj, const PathfindLocoProps &locoSet, ObjectID factoryID );
	/// (E266 12-16) the pick: *dest (the asked point) moved to the cell's point and claimed; FALSE: no cell in the budget, nothing done
	Bool ra3AirGoalSpread( Object *obj, Coord3D *dest );
	/// (E266 12-16) the claim: the n x n cells (ours: 2n x 2n) around the point's cell, the old claim given back first
	virtual void ra3AirGoalClaim( Object *obj, const Coord3D &pt, Int n ) { }	///< (SageOldCells)
	/// (CustomSageEngine, rules 4 M3 item 3) Red Alert 3's path scan (696570 -> 694930): moveAllies for a unit that gives way as
	/// the original (AIUpdateInterface::ra3YieldOn)
	Bool moveAlliesRA3(Object *obj, Path *path);
	/// CustomSageEngine (rules 4, M3): the path's footprint is over a cell of a standing friendly unit (as the grid's search sees it)
	virtual Bool ra3PathOverStandingAllies(const Object *obj, Path *path) { askedCells10( "ra3PathOverStandingAllies" ); return FALSE; }
	static Bool ra3PushE1Old();
	static Bool ra3E1On( const Object *obj );
	/// (round 25 A section 8.0) the parts of change 1 that hold under rules 4 only (the line query, Red Alert 3's NORMAL
	/// search, its optimizer, the extend's seeds, the count): ra3E1On with the path cap (ra3PathCapOn). Rules 3 has the
	/// scan (moveAlliesRA3E1) and the candidate test (68BCB0) only
	static Bool ra3E1R4( const Object *obj );
	/// (round 25 A 25.1.5) CSE_RA3_EXTEND_SEED_OLD=1: an extend searches afresh from the unit, in the queue's order (HEAD's)
	static Bool ra3ExtendSeedOld();
	/// (round 25 A 25.1.5 (2), 6A61A0) the next search in the cost mode is seeded with path, from node on (one search)
	void ra3SetSeed( Path *path, PathNode *node ) { m_ra3SeedPath = path; m_ra3SeedNode = node; }
	/// (e10_perf; r29 A 29.1.1 (4), 6B1820) the request's extend count (req+152: 6B4830 adds 1 an extend; a new request 0)
	void ra3SetExtendCount( Int n ) { m_ra3ExtendCount = n; }
	/// (diagnosis) the last search's count (our units: Red Alert 3's cells x 4 in the cost mode)
	Int ra3SearchCount() const { return m_ra3FrameCount - m_ra3SearchStart; }
	static Int ra3FootprintN( const Object *obj );
	static void ra3Box( Int n, const Coord3D &pos, Int &x0, Int &y0 );
	Bool ra3CellUnitRule( const Object *obj, Int rx, Int ry, PathfindLayerEnum layer, UnsignedInt flags, Bool movingToo,
		RA3CellCtx &ctx, ObjectID *lastSeen = nullptr );	///< lastSeen: (69BBF0's last argument) the unit just looked at, not again in the box's next cell
	Bool ra3LineQuery( const Object *obj, const Coord3D &from, const Coord3D &to, UnsignedInt flags, Bool optimizer,
		Bool *passedFriends, Bool firstCellExempt = FALSE );
	Bool ra3BandHasStandingFriends( const Object *obj, Path *path );
	/// CustomSageEngine (rules 4, E257 12-14, the fourth cycle's no. 7 SQUEEZE_STEP_TEST: R51-15 = R51B-49 / -50) the magnetic singularity's "may it step
	/// there" (740A10): 690C20's footprint test at to and 6A7380's line query (0x3E) from where it is (RA3SqueezeFlingUpdate's pull)
	Bool ra3SqueezeStepFits( const Object *obj, const Coord3D &to );
	Bool ra3PointOpen( const Object *obj, const Coord3D &p, Int layer, UnsignedInt surfaces ) const;
	Bool ra3MoverCellPassable( const Object *obj, const Coord3D &p, Int layer, UnsignedInt ra3SurfaceMask ) const;
	Bool ra3MoverLineClear( const Object *obj, const Coord3D &a, const Coord3D &b, Int layer, UnsignedInt ra3SurfaceMask, Bool checkMoving );
	virtual RA3Locomotor* ra3ChooseBestLocomotor( const Object *obj, PathfindLayerEnum layer, RA3LocomotorSet *locomotorSet, const Coord3D *pos, RA3Locomotor *curLocomotor ) const;
	virtual Bool ra3LocomotorTemplateWorksAt( PathfindLayerEnum layer, const RA3LocomotorTemplate *lt, const Coord3D *pos ) const;	///< 70CFF0
	Int ra3GroundFor( PathfindLayerEnum layer, const Coord3D &p ) const;
	/// CustomSageEngine (rules 4, IDA displacement package 1: ra3_1.12.game.i64 0x7A7FC0 -> 0x69BB70 -> 0x69BAB0 -> 0x696FC0, E1 + E2)
	/// Chrono arrival cell legality (CSE_RA3_CHRONO_TERRAIN_KILL_OLD unset): non-IMMOBILE object with AI must pass 696FC0 on its
	/// 20-unit cell and layer, with ground cell type 4 (structure obstacle) exempted for KINDOF_HARVESTER.
	static Bool ra3ChronoTerrainKillOn();
	Bool ra3ChronoArrivalLegal( const Object *obj ) const;
	/// CustomSageEngine (rules 4, Allied Playtest-17 #7: ra3_1.12.game.i64 0x7D3E80 -> 0x6EAD20 -> 0x69BB70 -> 0x69BAB0 -> 0x696FC0, E1 + E2)
	/// EjectPassengers drop-cell surface & structure gate on the front FIFO passenger (CSE_RA3_EJECT_SURFACE_FIFO_OLD unset).
	static Bool ra3EjectSurfaceFifoOn();
	Bool ra3EjectDropCellLegal( const Object *caster, const Object *passenger, const Coord3D &dropPos ) const;
	/// CustomSageEngine (rules 4, IDA displacement package 1: ra3_1.12.game.i64 0x7BA340 -> 0x70CEB0 -> 0x6EF430, E1 + E2)
	/// Ballistic / parachute / forced-drop landing surface legality (CSE_RA3_LANDING_SURFACE_KILL_OLD unset): checks 0x70CEB0 on
	/// the 20-unit cell (type 4 mapped to 1 underwater else 0; type 9 rechecked against shallow/deep water depth) and kills with
	/// 0x79EA50(obj, DAMAGE_UNRESISTABLE, DEATH_NORMAL, killerID) when no locomotor in the active LocomotorSet supports it.
	static Bool ra3LandingSurfaceKillOn();
	Bool ra3HasLocomotorForSurfaceAt( const Object *obj, const Coord3D *posOverride = nullptr, Bool classifyPointLayer = TRUE ) const;
	Bool ra3CheckLandingSurfaceOrKill( Object *obj, ObjectID killerID, Bool classifyPointLayer = TRUE ) const;
	/// CustomSageEngine (rules 4, IDA displacement package 1: ra3_1.12.game.i64 TransportContain 0x708940 + 0x68B0B0, E1 + E2)
	/// Rider exit terrain test on Red Alert 3's 20-unit cells (CSE_RA3_TRANSPORT_EXIT_SURF_OLD unset).
	static Bool ra3TransportExitSurfOn();
	Bool ra3TransportRiderCanExitAt( PathfindLayerEnum layer, const RA3Locomotor *locomotor, const Coord3D *pos ) const;
	/// Red Alert 3's own questions where Zero Hour's (goalPosition, snapPosition, adjustTargetDestination, validMovementTerrain) were
	/// put; each with its switch, never for Command & Conquer 3's games (theirs not read)
	static Bool ra3IdleClaimOn();		///< CSE_RA3_IDLE_CLAIM_OLD: an idle one claims where it stands, and is not put on its cell's point
	static Bool ra3MoveEndClaimOn();	///< CSE_RA3_MOVEEND_CLAIM_OLD: the states' entries claim (ra3ClaimOwnPlace), a move's end nothing
	static Bool ra3WayPathSnapOn();		///< CSE_RA3_WAYPATH_SNAP_OLD: a waypoint path's last point by ra3SnapToCell
	static Bool ra3AirAttackSpotOn();	///< CSE_RA3_AIR_ATTACK_SPOT_OLD: an aircraft's place to attack from by ra3AdjustAttackSpot
	static Bool ra3ExitTerrainOn();		///< CSE_RA3_EXIT_TERRAIN_OLD: the way out of a building by ra3MoverMayBeOver
	static Bool ra3NavBridgeReachOn();	///< CSE_RA3_NAVBRIDGE_REACH_OLD: the navigation mesh's bridges by ra3QuickReach
	/// 6FB400: the unit's goal is where it is (what the entries of the states 0, 91, 92 and 1011 do)
	void ra3ClaimOwnPlace( Object *obj );
	/// 7C1C90 -> 6D9220 -> 7EEE50: one made with a place claims that place as its AI enters its first state
	void ra3ClaimBirthPlace( Object *obj, const Coord3D &at );
	/// 691500: the point to its cell's (an odd footprint the cell truncated and its middle, an even one rounded and its corner), on the
	/// point's own layer, at that layer's height
	void ra3SnapToCell( const Object *obj, Coord3D *pos ) const;
	/// 68B0B0: may its current locomotor be over the point's cell: a structure's and an impassable one yes, one of type 0 off the ground
	/// yes, else the locomotor template's own surfaces against the type's
	Bool ra3MoverMayBeOver( PathfindLayerEnum layer, const Object *obj, const Coord3D &pos );
	/// 786C80 -> 690F20 with a weapon: the nearest place to dest for one that keeps clear of the other aircraft's goals alone (6D9430),
	/// from which its weapons reach the target. FALSE: none, dest as it was
	Bool ra3AdjustAttackSpot( Object *obj, const Weapon *weapon, const Object *target, Coord3D *dest );
	Bool moveAlliesRA3E1( Object *obj, Path *path );
	/// (push E change 1) examineNeighboringCells' cost mode: computePath's search past standing friends
	void ra3SetAllyCostMode( Bool on ) { m_ra3AllyCostMode = on; }
	/// the flags of the cell of Red Alert 3 our cell (i, j) is in (off the map: by an obstacle)
	UnsignedInt ra3CellFlagsOf( Int i, Int j ) const;
	/// the classification is there and read (CSE_RA3_PINCH_CLASS_OLD=1: not: by our cells)
	Bool ra3PinchClassOn() const;
	/// (26.1.5) CSE_RA3_E1_NODEBOX_OLD=1: a node's box round the corner nearest its point (e2's ra3Box)
	static Bool ra3NodeBoxOld();
	/// (26.1.5, E1: 69C2E0 / 68F260) the n x n box of a node in our cell (i, j), on its cell of Red Alert 3 (i >> 1, j >> 1):
	/// [X - n / 2, X - n / 2 + n) (n = 2: {X - 1, X}, round the cell's lower-left corner; odd n: round the cell)
	static void ra3NodeBox( Int n, Int i, Int j, Int &x0, Int &y0 ) { x0 = (i >> 1) - n / 2; y0 = (j >> 1) - n / 2; }
	/// (round 26 B 8.1) CSE_RA3_MOVEAWAY_SEARCH_OLD=1: getMoveAwayFromPath's search on our cells, as before
	static Bool ra3MoveAwaySearchOld();
	/// CustomSageEngine (push E rewrite 3, e4_grid20: IDA round 27 A section 8, B 8.2; rules 4 only): Red Alert 3's NORMAL search, line
	/// test (Bresenham, the whole box) and optimizer (mode 0) on its own 20-unit cells (m_ra3Cells) for a unit on the ground
	/// (AIPathfind.cpp, "e4_grid20"). CSE_RA3_GRID20_OLD=1: none of it (E on our 10-unit cells, as before)
	static Bool ra3Grid20Old();
	Bool ra3Grid20On( const Object *obj, LocomotorSurfaceTypeMask surfaces, Bool forSearch = FALSE ) const;
	/// CustomSageEngine (e6_r30; IDA round 30 A section 2, B1-B9) the bridges' layers on the 20-unit cells (rules 4): CSE_RA3_G20_LAYERS_OLD=1
	/// none (a request over a bridge by the way before E4); (B7.1) the zones: CSE_RA3_ZONE_OLD=1 E4's regions (as before)
	static Bool ra3G20LayersOld();
	/// CustomSageEngine (P-D PF-07 (2)) the 20-unit path's node layers as 69A070 (85F8C0 at each node's point; a door cell's two
	/// nodes one) and the optimizer's layer rules as 6A9DE0 (rules 4, the layers on); CSE_RA3_G20_NODE_LAYER_OLD=1: as before
	static Bool ra3G20NodeLayerOld();
	/// CustomSageEngine (P-D PF-07 (1); r31_trace_T2RR section 4, E3) a unit's layer as the original's under rules 4: 7DCFD0's path
	/// case (AIUpdateInterface::doRA3MoverStep: 6D3A60 / 85F8C0 -> 69F000 -> 6DD870 -> 695E80) and its direct move (7DD2B0);
	/// CSE_RA3_UNIT_LAYER_OLD=1: as before (the path nodes' layers, Pathfinder::updateLayer)
	static Bool ra3UnitLayerOld();
	void ra3UnitLayerStep( Object *obj, const Coord3D *sample, Int nodeLayer );
	void ra3DirectLayer( Object *obj );
	Bool ra3BridgeGate( const Object *obj, Int L, Bool endsOnly = FALSE ) const;	///< 85FC20; endsOnly: 85FD30, over its ends alone
	/// Red Alert 3's own claims of the cells (RA3PathGrid: made with the map, claimsOn). CSE_RA3_PATHGRID_OLD=1: the 10-unit cells' alone.
	/// Not Command & Conquer 3's nor Kane's Wrath's: their cells are 10 wide (6F94C2, 6F9460)
	static Bool ra3PathGridWanted();
	/// CustomSageEngine (rules 4; IDA round 22 reader C, 22.7.1 / 22.7.2 item 6, E1: 85F8C0, 85B9D0) the layer pick counts the water:
	/// a point's ground is max(height map, water surface) (ra3PointLayer), and TerrainLogic::getLayerForDestination on a map
	/// with Red Alert 3 bridges is 85F8C0 (ra3PointLayer, its -1 toward a bridge); CSE_RA3_BRIDGE_LAYERPICK_OLD=1: as before
	static Bool ra3LayerPickOn();
	Int ra3LayerOfPoint( const Coord3D &p ) const { return ra3PointLayer( p ); }	///< 85F8C0 (for TerrainLogic)
	static Bool ra3ZoneOld();
	/// CustomSageEngine (e7_surf) obj's Red Alert 3 surface bits (its locomotor set's RA3Surfaces) for 696FC0 / 688C70: rules 4 and
	/// CSE_RA3_SURFACES_OLD unset; else (or none given) 0: by our surfaces, as before
	static Bool ra3SurfacesOld();
	UnsignedInt ra3SurfMask( const Object *obj ) const;
	/// (pt1, E14; the navmesh's paths, which a game with Red Alert 3's cells has none of) CSE_RA3_INVALIDGOAL_SURF_OLD=1: computePath's navmesh path to a goal the unit cannot stand on is
	/// not held to Red Alert 3's cells for its surfaces (ra3HoldPathToSurfaces), as before
	static Bool ra3InvalidGoalSurfOld();
	/// CustomSageEngine (rules 4, SG2 11-22, E30; IDA round 37 batch 1, claude_docs/r37_result_A.md) the goal snap package's switches,
	/// each =1 as before (all five =1: the HEAD's): CSE_RA3_GOAL_SURFGATE_OLD (the snap's box without 696FC0's surface gate),
	/// CSE_RA3_PICK_ASKEDZ_OLD (pick's height the goal's layer's; the formation's slots at the ground's height),
	/// CSE_RA3_MAYADJUST_OLD (no +124 "may adjust" byte on the move machines), CSE_RA3_NAVMESH_GOAL_OLD (computePath's (C3)
	/// navmesh branch for every unit), CSE_RA3_CLOSEST_SURF_OLD (the closest-path fallback not held to the cells)
	static Bool ra3GoalSurfGateOld();
	static Bool ra3PickAskedZOld();
	static Bool ra3MayAdjustOld();
	static Bool ra3NavMeshGoalOld();
	static Bool ra3ClosestSurfOld();
	/// (bridge package 2, E45 11-24) CSE_RA3_DECK_GOAL_OLD: computePath's (C3) navmesh branch kept for a goal on a bridge's
	/// layer, as before (unset: rules 4 gives it the 20-unit layered search, AIUpdate.cpp's ra3NoC3)
	static Bool ra3DeckGoalOld();
	/// (pt1, E14; the navmesh's paths, as there) a path ending on a 20-unit cell whose terrain the unit's surfaces cannot use (696FC0;
	/// types 0 / 1 / 2 / 3 / 5 / 6 / 7) cut before the first such cell past the start's own; none left: nullptr (deleted)
	/// (SG2, CLOSEST_SURF) closest: computePath's closest-path fallback (CSE_RA3_CLOSEST_SURF_OLD=1: not held), else the (C3)
	/// navmesh path (CSE_RA3_INVALIDGOAL_SURF_OLD=1: not held)
	Path *ra3HoldPathToSurfaces( const Object *obj, Path *path, Bool closest = FALSE );
	virtual Path *holdPathToSurfaces( const Object *obj, Path *path ) override { return ra3HoldPathToSurfaces( obj, path ); }
	virtual Bool pickLayer( const Coord3D *pos, PathfindLayerEnum &layer ) override;
	virtual Bool pickHighestLayer( const Coord3D *pos, PathfindLayerEnum &layer ) override;		///< 85FA40
	virtual Int getCustomPathfindWidthCells( const Object *obj ) const override { return ra3PathfindWidthCells( obj ); }
	virtual Bool isCustomBridge( const Bridge *bridge ) const override;
	virtual Bool anyCustomBridge() const override;
	virtual Bool anyCustomBridgeCrossesLine( const Coord3D *from, const Coord3D *to ) const override;
	virtual Bool refusesBridgeNavFallback() const override;
	virtual Bool refusesBridgeNavPartial() const override;
	virtual Bool forcesBridgeNavGridRoute() const override;
	virtual Bool checkBridgeNavReach( const Object *obj, const PathfindLocoProps &set, const Coord3D *a, const Coord3D *b ) override;
	virtual void snapBridgeLegEnd( const Object *obj, Coord3D *pos ) override;
	virtual Path *findBridgeLegPath( Object *obj, const PathfindLocoProps &locomotorSet, const Coord3D *from, const Coord3D *to ) override;
	virtual Bool debugUnitHoldsCell10( const Object *obj, Int x, Int y, Bool goal ) const override;
	virtual Bool debugBuildingHoldsCell10( const Object *obj, Int x, Int y ) const override;
	/// (85FA40) the layer right under a point; overGaps: a broken stretch still counts as the bridge
	static PathfindLayerEnum layerUnder( const Coord3D &pos, Bool overGaps );
	/// (7D7BA0) the bridge is broken under that place
	static Bool isBridgeBrokenUnder( const Coord3D &pos ) { return layerUnder( pos, FALSE ) != layerUnder( pos, TRUE ); }
	Bool ra3G20LayersBuilt() const { return m_ra3LayersBuilt; }	///< (e6_r30) the layers made with the cells (rules 4, not old)
	/// (B 8.2) our cells classified by Red Alert 3's 20-unit rule (no Generals cliff expansion); CSE_RA3_CLASSIFY20_OLD=1: not
	static Bool ra3Classify20On();
	/// (B 8.1) the move goal's snap on Red Alert 3's 20-unit cells (adjustGoalNearestRA3 for a unit ra3Grid20On serves)
	/// (c50) pick: Goal_pickPoint's test (6B1580; 83's goal: requestPath, 85's enter), else 690F20's (6B0180)
	Bool ra3G20AdjustGoal( Object *obj, const PathfindLocoProps& locomotorSet, Coord3D *dest, Bool pick = FALSE );
	/// rules 4 only (decision 5, 11-09): physics on (ra3PathCapOn) and the rules version 3 or later; the E4 defaults' gate
	static Bool ra3Rules4Game();
	/// CustomSageEngine (P-B PF-09, the coordinator 11-16 06:0x step 2; DEFERRED 142-144 / 146) a rules-4 game without Generals' zones:
	/// its findClosestPath, findPath's Generals way and findAttackPath gone (the 20-unit search; the move to the goal), no
	/// calculateZones / updateZonesForModify after the map's, the units the 20-unit search does not serve search our cells
	/// without the zones; CSE_RA3_GENERALS_ZONES_OLD=1: Generals' zones as before
	static Bool ra3NoGeneralsZones();
	/// CustomSageEngine (Route 1 Batch R1-3, 0x6A8EB0 / 0x4F6490, E1 + E2) water-buildable structures stamp/unstamp water cells and check depth
	static Bool ra3WaterStructObstacleOn();
	Real ra3WadeWaterDepth() const { return m_ra3WadeWaterDepth; }
	Real ra3DeepWaterDepth() const { return m_ra3DeepWaterDepth; }
	/// (GZ2) rules 4 (CSE_RA3_GZ_QUICK_OLD unset): a quick path from a to b is 6AF940 (6AF3A0 + 68B050) for obj; else Generals'
	/// zones' (clientSafeQuickDoesPathExist). site: who asks (the diagnosis's)
	Bool ra3QuickReach( const char *site, const Object *obj, const PathfindLocoProps &set, const Coord3D *a, const Coord3D *b,
		ObjectID ignore = INVALID_ID );
	/// (Phase 3, 0x796D50) UI reach query with explicit override surface mask (TransportShipLocomotorForUnitInteraction: GROUND|WATER|DEEP_WATER)
	Bool ra3QuickReachInteraction( const Object *obj, LocomotorSurfaceTypeMask surfaces, UnsignedInt ra3SurfaceMask,
		const Coord3D *a, const Coord3D *b, ObjectID ignore = INVALID_ID ) const;
	static Bool ra3GZQuickNew();
	/// (GZ5 B) the contact weapon's spot (isPathAvailable, PartitionManager::findPositionAround's quick path) by 6AF940
	/// (ra3QuickReach) under rules 4; CSE_RA3_GZ_QUICK2_OLD=1: Generals' zones' quick path
	static Bool ra3GZQuick2New();
	/// (GZ5 A) RA3AIPlayer::findPath on Red Alert 3's zones (rules 4; CSE_RA3_AI_REACH_OLD=1: Generals' zones' quick path)
	static Bool ra3AIReachNew();
	/// (GZ5 A) a way for a kind of unit (its locomotor set, no object) from one point to the other: each moved to the nearest
	/// 20-unit cell it may stand on (ra3NearestStand20), then 6AF3A0 + 68B050 (ra3PointFindChainCore, ignore 0, not human)
	Bool ra3AIReach( const PathfindLocoProps &set, const Coord3D &from, const Coord3D &to ) const;
	/// CustomSageEngine (rules 4, E89 11-29, R42A-2; CSE_RA3_AI_MICRO_STATE_OLD) 6AF910 (fc31.c, E1: 6AF3A0 with the object's own locomotor
	/// set, ignore 0): ra3PointFindChain's code for obj from one point to the other (1: no way there; a building's centre cell: 1).
	/// The skirmish AI's micromanager's walls test (8A4CB0)
	Int ra3FindChainCode( const Object *obj, const Coord3D &from, const Coord3D &to ) const
	 { return ra3PointFindChain( obj, from, to, nullptr, INVALID_ID ); }
	/// 6AFAE0: can obj get to an object, whose own cells it may not stand on. 6AF3A0's codes, and 3 from one of those cells. (One that takes obj in is
	/// asked for the place where, its contain's +324, 6E88A0: its own place, as here; a SHIP's the shore's, and none takes others in)
	Int ra3ObjectFindChain( const Object *obj, const Object *target, ObjectID ignore = INVALID_ID ) const;
	/// 6AFAE0 with the surfaces the asker gives, no player's; portals: asked for a unit (6AFF90), not for its kind (6B0000)
	Int ra3ObjectSurfacesCode( UnsignedInt surfaces, const Coord3D &from, const Object *target, ObjectID ignore, Bool portals ) const;
	/// 6AFFC0: that, then 68B050
	Bool ra3ObjectReach( const Object *obj, const Object *target, ObjectID ignore = INVALID_ID ) const
		{ return ra3FindChainReached( ra3ObjectFindChain( obj, target, ignore ), obj ); }
	static Bool ra3ObjectReachOn();		///< CSE_RA3_OBJECT_REACH_OLD unset (Command & Conquer 3 and Kane's Wrath: never)
	/// (GZ5 A) the nearest 20-unit cell around p (within radius) whose cell 69BAB0 lets these surfaces stand on (ignore 0): its
	/// centre; FALSE when none. Ours, for CSE_RA3_AI_WAY_OLD=1's ra3AIReach; with radius 0 a test of p's own cell (rings out from p's cell, the nearest centre wins, the first found on a tie)
	Bool ra3NearestStand20( LocomotorSurfaceTypeMask surfaces, UnsignedInt mask, const Coord3D &p, Real radius, Coord3D &out ) const;
	/// (690AD0 with layer 1) the ground's cell there is open ground (type 0): no cliff, water, building or rubble
	Bool ra3OpenGroundAt( const Coord3D &p ) const;
	/// CustomSageEngine (e4_r28; IDA round 28 B 8.8) the running request's req+56 (its line tests look at moving friends too: 69BBF0's
	/// ctx+17) for the unit id (INVALID_ID: none); AIUpdateInterface::computePath. CSE_RA3_LINE_MOVING_OLD=1: never
	void ra3SetLineMoving( ObjectID id ) { m_ra3LineMovingId = id; }
	ObjectID ra3LineMovingId() const { return m_ra3LineMovingId; }
	static Bool ra3LineMovingOld();
	Bool ra3LineMovingFor( const Object *obj ) const;
	Bool ra3G20FallbackOn( const Object *obj, const Coord3D *goal ) const;
	/// CustomSageEngine (e5_r29; r29 A 29.1.1) a cut 20-unit route search's extend goes to ring 1 (ra3PushRing1) and runs in the same
	/// frame: unless CSE_RA3_ROUTE_RESUME_OLD=1 (E4's, no ring 1, asked for at once through the queue; on by default in a
	/// rules-4 game since the four-switch package B: ra3FourDefaultOld)
	static Bool ra3Ring1On();
	Bool ra3PushRing1( ObjectID id );	///< (692830) it is in it; FALSE: full
	/// (698960 -> 6D9200) a path about to run out waits in that ring too. CSE_RA3_EXTEND_RING_OLD=1: a request of the queue, as before
	static Bool ra3ExtendRingOn();
	Bool ra3InRing1( ObjectID id ) const;
	/// (the request's +0xB5) its route was looked for: its start was not in a structure
	Bool ra3RouteLookedFor( ObjectID id ) const;
	/// CustomSageEngine (e5_r29; r29 A 29.1.3, 6B26E0 / 6988B0) CSE_RA3_G20_COMPLETE_OLD (=1 / anything but 0 the way before, a 20-unit
	/// partial path complete when it ends within 40 of the unit, P0-5's rule, with E4's safety net; =0 6B26E0 / 6988B0's
	/// rule; unset: 6B26E0's in a rules-4 game since the four-switch package B, the way before elsewhere: ra3FourDefaultOld)
	static Bool ra3G20CompleteOld();
	/// CustomSageEngine (the four-switch package B, the coordinator 11-16) the four route switches' (and CSE_RA3_PARTIAL_ARRIVE_OLD's)
	/// reading of their value v: set, anything but "0" the way before and "0" the E1 way; unset, the E1 way in a rules-4
	/// game (ra3Rules4Game) and the way before elsewhere (r4g2: rules 2 with the physics forced)
	static Bool ra3FourDefaultOld( const char *v );
	/// CustomSageEngine (the four-switch package B; r32 B R32-06 / 07) T6-1 (the root point) and T6-2 (the seeds from the path's cursor,
	/// the 600 rule from it in the move step): a rules-4 game and CSE_RA3_G20_SEED_OLD not =1
	static Bool ra3SeedCursorOn();
	/// (B; r32 B R32-06 4 / R32-08 5: 69D770 -> 695BE0, 6B1F50) ring 2 as the original's: pushed by the move steps (the 600 rule
	/// not met, the path not done), popped when run, its window from the path's cursor, the cursor then back to the head and
	/// projected; a rules-4 game and CSE_RA3_RING2_CURSOR_OLD not =1 (=1: A 4.2's)
	static Bool ra3Ring2CursorOn();
	/// CustomSageEngine (P-D PF-04) the curve in the path (6AD3A0: one chain, one cursor for 69D770 / 691A70 / 68C720 / 6B1F50 / 777DC0;
	/// Path::ra3TakeCurve, RA3Mover): a rules-4 game and CSE_RA3_RING2_CURVE_OLD not =1 (=1: the curve the mover's own)
	static Bool ra3Ring2CurveOn();
	void ra3PushRing2Cursor( ObjectID id );
	/// (e5_r29; for the net alone, off in a rules-4 game) the last 20-unit search's partial path was made complete by 6B26E0 (no way on); read once
	Bool ra3TakeG20NoProgress() { const Bool b = m_ra3G20NoProgress; m_ra3G20NoProgress = FALSE; return b; }
	/// CustomSageEngine (rules 4, the pathfinding small package, E49 11-27; claude_docs/pf3_1127.md) the last 20-unit search gave no path
	/// for want of a best cell (6B26E0: best 0, no path): 1; 2 when its count had reached the cap (69B68D: n 501 > 500); else
	/// 0. Read once (AIUpdateInterface::computePath: CSE_RA3_EXTEND_NONE_KEEP_OLD / CSE_RA3_NEWREQ_FAIL_IDLE_OLD)
	Int ra3TakeG20NoBest() { const Int b = m_ra3G20NoBest; m_ra3G20NoBest = 0; return b; }
	Bool ra3G20NoteStuck( const Object *obj, const Coord3D *goal, Bool stuck );
	static Bool ra3G20FallbackOld();
	/// CustomSageEngine (e4_bridge; only with CSE_RA3_G20_LAYERS_OLD=1) the running request of unit id needs a bridge's layer (the 20-unit cells have none then): it takes
	/// the way before E4 (ra3G20FallbackOn says yes for it); AIUpdateInterface::computePath sets it for its own request.
	/// CSE_RA3_G20_BRIDGE_OLD=1: never (as before)
	void ra3SetBridgeRequest( ObjectID id ) { m_ra3BridgeReqFor = id; }
	ObjectID ra3BridgeRequestId() const { return m_ra3BridgeReqFor; }
	static Bool ra3G20BridgeOld();
	/// CustomSageEngine (IDA round 28 A 6.4, e4_r28) 69D240: obj may stand at p (the N x N box of Red Alert 3's cells round p's cell;
	/// ignoreAvoid: the units of its avoid records left out). RA3PushGame.cpp: 76F200's point and the pause's early end
	Bool ra3CanStandAt( Object *obj, const Coord3D &p, Bool ignoreAvoid );
	/// 6A2A70: the tall building on the way whose circle the way's end is in, or nullptr
	Object *ra3TallBuildingAtEnd( const Coord3D &from, const Coord3D &to ) const;
	/// CustomSageEngine (e9_stand; IDA round 29 B 29.2.1, round 30 B 30.3.2 / 30.3.3) CSE_RA3_CANSTAND_OLD=1: 69D240 (ra3CanStandAt),
	/// the cap's release, 76F200's type 10 unit rule and 6EF7A0's step 2 (694AA0) as before e9_stand
	static Bool ra3CanStandOld();
	/// CustomSageEngine (e9_stand; round 29 B 29.2.1 (2)-(4)) 690680: the unit rule of the box [c - h, c + h2)^2 of Red Alert 3's cells
	/// (skip: the box of the same size round that cell left out; noHorde: a7, the HORDE chain not read; a8: the unit left out
	/// of the first two chains): -1 a hard block, else the soft count (+2 / +4 each), 0 none
	Int ra3Units690680( Object *obj, const ICoord2D *skip, Int cX, Int cY, PathfindLayerEnum layer, Int h, Int h2, Bool noHorde,
		ObjectID a8 );
	/// CustomSageEngine (e9_stand; round 30 B 30.3.3) 694AA0: x stands on y's goal (x's position claim's footprint holds a cell of
	/// y's goal claim, by x's layer, within (N + 2) x 20 of y's goal point)
	Bool ra3OnGoalOf( const Object *x, const Object *y );
	/// (RA3PathDetour.cpp) 76F200's way round to tgt (6B4E90), put before what is left of obj's path (69E810) and straightened (6B0AE0);
	/// ignore: the unit left out. nullptr: none, and why
	enum DetourAnswer
	{
		DETOUR_FOUND,
		DETOUR_NONE,
		DETOUR_NOT_NOW,		///< (6B3C90) too much searched this frame already
		DETOUR_PATH_KEPT	///< (69E810) obj is on its path's last node: it stays as it is
	};
	Path *ra3DetourPath( Object *obj, const Coord3D &tgt, ObjectID ignore, DetourAnswer &answer );
	Bool ra3DetourSearch( Object *obj, const Coord3D &tgt, ObjectID ignore, std::vector<ICoord3D> &cells );
	Bool ra3DetourAllowed();
	void ra3CountSearched( Int cells );		///< of Red Alert 3's cells, in the frame's budget
	/// CustomSageEngine (IDA round 28 A 6.1, e4_r28) the same as it was before (CSE_RA3_DETOUR_SEARCH_OLD=1; Command & Conquer 3)
	Path *ra3Detour76F( Object *obj, const Coord3D &tgt );
	/// CustomSageEngine (Red Alert 3, bridge 7 crossing, 2026-11-04): the grid's path (findPath: the services interface's, private
	/// here), for NavMeshSystem::findPathOverRA3Bridge's leg over a bridge
	Path *findGridPathRA3(Object *obj, const PathfindLocoProps& locomotorSet, const Coord3D *from, const Coord3D *to)
	{
		return findPath(obj, locomotorSet, from, to);
	}
	/// CustomSageEngine (rules 4, P0-4: aitransport, 2026-11-06) the point nearest pos where obj may stand (checkDestination on pos's
	/// layer: its cell, then the rings round it, 3 cells out at most); FALSE (pos unchanged) when none. For such a leg's goal
	virtual Bool nearestStandableRA3(const Object *obj, Coord3D *pos) { askedCells10( "nearestStandableRA3" ); return FALSE; }

	/// (CustomSageEngine, rules 4 M3 item 3) ra3Reject: Red Alert 3's rejections too (6AE650, 17.1.3.4): no spot whose box covers
	/// either asker's centre (the others, the paths' segments and the start cell, are Generals' as well)
	Path *getMoveAwayFromPath(Object *obj, Object *otherObj, Path *pathToAvoid, Object *otherObj2, Path *pathToAvoid2,
		Bool ra3Reject);
	/// CustomSageEngine (Red Alert 3, rules 4, M3 commit D2; IDA round 21 B D-4) the original's goal adjust 6ACF10: the cell's centre,
	/// or the first of the 3 x 3 cells round it that fits with no other claim (never fails). RA3Push::goalAdjust3x3 says when
	virtual void adjustGoalRA3(Object *obj, Coord3D *dest) { askedCells10( "adjustGoalRA3" ); }
	/// CustomSageEngine (Red Alert 3, rules 4; IDA round 23 23.2.1-23.2.3) the original's "the footprint fits" for a goal (6A6E40 ->
	/// 69FCF0): an ally's goal claim refuses, an enemy's or a neutral's only when it stands at its goal, obj cannot crush it
	/// (RA3Push::crushes) and not PATH_THROUGH_INFANTRY against INFANTRY; cliffs refuse; no status test
	virtual Bool ra3GoalFits(const Object *obj, Int cellX, Int cellY, PathfindLayerEnum layer, Int iRadius, Bool centerInCell) { askedCells10( "ra3GoalFits" ); return FALSE; }
	/// CustomSageEngine (rules 4; round 23 23.2.4) 6ACF10 as round 23 reads it: ra3GoalFits alone (its count n is 0), the one-cell
	/// passes no other goal claim then no other unit; never fails. RA3Push::goalAdjust23 says when
	virtual void adjustGoalRA3v23(Object *obj, Coord3D *dest);
	/// CustomSageEngine (rules 4; round 23 23.2.4) 690F20: the nearest cell where the goal may be (68A130's lap spiral, 400 cells,
	/// 6B1A30 -> 6B0180's checks); FALSE, dest unchanged, when none (then adjustGoalRA3v23)
	/// (c50) pick: as Goal_pickPoint (6114D0 -> 6D9BC0 -> 693A00, its test 6B1580) does it for 83's goal
	Bool adjustGoalNearestRA3(Object *obj, const PathfindLocoProps& locomotorSet, Coord3D *dest, Bool pick = FALSE);
	/// CustomSageEngine (Red Alert 3, bridges, commit 3): a Red Alert 3 bridge's layer (TerrainLogic::addRA3BridgeToLogic): as
	/// addBridge; added after newMap (CSE_RA3_BRIDGE_AFTER=1, a load) its cells allocated and classified here
	PathfindLayerEnum addRA3Bridge(Bridge *theBridge);
	/// CustomSageEngine (Red Alert 3, bridges, commit 4): a Red Alert 3 bridge's layer's cells classified again (its broken
	/// stretches changed: TerrainLogic::setRA3BridgeGaps), the zones marked dirty (as changeBridgeState)
	virtual void reclassifyRA3Bridge(Bridge *theBridge);
	/// CustomSageEngine (Red Alert 3, bridges; IDA round 23 reader C, 23.7.1: 6A8EB0 / 6A7900): a bridge's centre pieces and end caps
	/// take the water cells under them (at most 30 over the water's surface or the ground: test13's T7).
	/// Every Red Alert 3 game with the bridges; CSE_RA3_BRIDGE_PIECE_FOOTPRINT_RULES4=1: rules 4 alone;
	/// CSE_RA3_BRIDGE_PIECE_FOOTPRINT_OLD=1 or CSE_RA3_BRIDGE_FOOTPRINT_OLD=1: not (as before)
	static Bool ra3BridgePieceFootprint();
	void ra3BuildCells();
	void ra3ClassifyObject( Object *obj, Bool insert );
	void ra3StructureCells( Object *obj, Bool insert );		///< 6A8EB0: a structure on its cells, or off them
	Bool ra3StampRA3Cell( RA3Cell &c, const Object *obj, Bool bridgePiece, Bool wallPiece );
	Int ra3G20Gate( Int X, Int Y, ObjectID ignore, LocomotorSurfaceTypeMask surfaces, UnsignedInt ra3Surfaces = 0 ) const;
	void ra3G20Box( const Object *obj, Int n, Int X, Int Y, Bool hasP, Int pX, Int pY, UnsignedInt unitFlags, Bool movingToo,
		Bool gateCount, Bool wholeBox, ObjectID ignore, LocomotorSurfaceTypeMask surfaces, RA3G20Ctx &out, Int L = 1,
		UnsignedInt ra3SurfOverride = 0 );
	Bool ra3G20Line( const Object *obj, const Coord3D &a, const Coord3D &b, Bool anySuccess, Bool pinchCheck,
		LocomotorSurfaceTypeMask surfaces, Bool *allyPassed, Int L = 1,
		UnsignedInt flags = RA3Q_TERRAIN | RA3Q_LAYER | RA3Q_ENEMY | RA3Q_FRIEND_PRIO,
		Int moving = -1, Bool road = TRUE, UnsignedInt ra3Mask = 0 );	///< moving: 1 / 0, -1 as the request has it; road: (68B140's +92); ra3Mask: 0 the unit's own
	Int ra3G20GateC( const RA3Cell *c, ObjectID ignore, LocomotorSurfaceTypeMask surfaces, UnsignedInt ra3Surfaces = 0 ) const;
	Bool ra3LayersActive() const { return m_ra3LayersBuilt && m_ra3MaxL >= 2; }
	Path *ra3SearchOut( const Object *obj, const Coord3D &from, RA3SearchEnd &end, Bool toCorner );
	/// (6A2350) the route search that comes before a search, for one with no grid search of ours; heights as that has them
	void ra3RouteFor( const Object *obj, const Coord3D &from, const Coord3D &to, Int sX, Int sY, Int sL, Int gX, Int gY, Int gL,
		std::vector<RA3RoutePt> &route, RA3RouteOut &out );
	/// 693C20's part for the route, and the progress there; 68C0C0: the progress a search begins with
	static Int ra3RouteCost( const std::vector<RA3RoutePt> &route, Int X, Int Y, Bool hasParent, UnsignedShort parentProg, UnsignedShort &prog, Bool exact );
	UnsignedShort ra3RouteStart( const std::vector<RA3RoutePt> &route, Int X, Int Y, Int L, Bool ofCursor = FALSE ) const;
	Bridge *ra3BridgeOfLayer( Int L ) const;
	void ra3LayerAlloc( Int L );
	void ra3PaveLayer( Int L );
	Int ra3PointLayer( const Coord3D &p ) const;	///< 85F8C0
	Real ra3NodeZ( Int X, Int Y, Int L ) const;	///< 68D0F0 at the cell's centre on the layer
	void ra3ZoneLevel1();
	void ra3ZoneLevel1Class( Int k );
	void ra3ZoneHumanScan();
	void ra3ZoneLevel1Human( Int k );
	void ra3ZoneAux();
	void ra3ZoneEnsureClass( Int k );
	void ra3ZoneEnsureHuman( Int k );
	void ra3ZoneEnsureAux();
	Bool ra3ZoneMayBuild() const;	///< in the logic's update (else counted, not made)
	static Bool ra3ZL1Lazy();		///< CSE_RA3_ZL1_LAZY_OLD unset
	static Int ra3ZoneClassMask( UnsignedInt ra3Surfaces );	///< 688C70 on Red Alert 3's surface bits (e7_surf)
	void ra3ZoneMarkCell( Int X, Int Y );
public:
	void closeToHumans( const PolygonTrigger *area, Bool closed );
protected:
	Bool m_humanClosed = FALSE;		///< some cell has RA3_CELL_HUMAN_CLOSED, or had
	void ra3ZoneRebuild();
	void ra3ZoneMapUpdate();		///< the same with m_ra3ZoneMap
	void ra3ZoneLabelBlock( Int b );
	void ra3ZoneEdges( Int b );
	Int ra3ZoneRoot( Int level, Int cls, Int zone ) const;	///< 68C950
	// CustomSageEngine (S2, e22_reach; IDA round 31 A _p1 A / B / E, the coordinator 11-15) level 1 by tier: 68C950's tiers 0..3 come down
	// to two (0 / 1 join alike: non-human, ra3ZoneRoot; 2 / 3 (human) also keep a zone of 0x40000 out of every join: m_ra3ZParH,
	// the same as the non-human's while no zone has 0x40000: m_ra3ZHumanSame); 695C10's two extra tables at level 1 (+85140:
	// one layer, both types in {0, 4}; +85160: one layer, both in {0, 1, 4, 7}) and 68C8E0 over them (TZ)
	Int ra3ZoneRootH( Int level, Int cls, Int zone, Bool human ) const;
	Int ra3ZoneTZ( Int zone, UnsignedInt mask ) const;	///< 68C8E0
	// CustomSageEngine (S1, e22_reach; IDA round 31 A _p1 B / C, _p3 (4)) 6AF3A0 Point_findChain (codes 0..9; detail 13: 6AC480 too,
	// ra3PortalsJoin: no), 68B050 (reached: 0 / 3 / 8 / 9, or 7 without ATTACHED), 68CC50 (the start and goal cells clipped to
	// the grid); CSE_RA3_REACH_ZONES_OLD=1: 6B1820 as before (s_gx2)
	Int ra3PointFindChain( const Object *obj, const Coord3D &from, const Coord3D &to, const PathfindLocoProps *locoSet, ObjectID ignore,
		Int *detail = nullptr ) const;
	static Bool ra3FindChainReached( Int code, const Object *obj );
	/// 6ADB10's last step but one: the map's waypoints of the kinds 6AC480 goes by, and which of them each leads to
	void ra3NotePortals();
	/// 6AC480 (E1): can one get from one zone to the other by them. CSE_RA3_PORTAL_ZONES_OLD=1: no, as before
	Bool ra3PortalsJoin( Int from, Int to, Int cls, Bool human ) const;
	/// (GZ2) 6AF3A0's part after the object's tests (the same code; ra3PointFindChain's rest)
	Int ra3ReachSurfaces( const Object *obj, const PathfindLocoProps *locoSet, LocomotorSurfaceTypeMask &surfaces, UnsignedInt &mask,
		Int &cls, Bool &human ) const;		///< its first part: what obj goes on; not 0: the answer already
	Int ra3ObjectFindChainCore( const Coord3D &from, const Object *target, ObjectID ignore, LocomotorSurfaceTypeMask surfaces, UnsignedInt mask, Int cls,
		Bool human, Bool portals ) const;		///< 6AFAE0's part after the object's tests
	Int ra3PointFindChainCore( const Coord3D &from, const Coord3D &to, ObjectID ignore, Int *detail, LocomotorSurfaceTypeMask surfaces,
		UnsignedInt mask, Int cls, Bool human, Bool forObject = FALSE ) const;	///< forObject FALSE: asked for no object, the portals do not count

	static Bool ra3ReachZonesOld();
	/// (c50) CSE_RA3_ADJUST_REACH_OLD=1: the goal snap's reach tests (690F20 / 693A00) on our zones' quick path, as before
	static Bool ra3AdjustReachOld();
	/// (c50) CSE_RA3_PICK_POINT_OLD=1: Goal_pickPoint's snap with 690F20's test (6B0180), as before
	static Bool ra3PickPointOld();
	void ra3Clip68CC50( Coord3D &from, Coord3D &to ) const;
	Int ra3Zone0( Int cls, Int X, Int Y, Bool human = FALSE ) const;	///< 68CD90
	Bool ra3ZoneBlockPortal( Int bx, Int by ) const;	///< 68CA00
	static Int ra3ZoneClass( LocomotorSurfaceTypeMask surfaces );	///< 688C70 by our surfaces (CSE_RA3_SURFACES_OLD=1; else ra3ZoneClassMask)
	void ra3G20Optimize( const Object *obj, Path *path, LocomotorSurfaceTypeMask surfaces );
	Path *ra3Grid20Search( Object *obj, LocomotorSurfaceTypeMask surfaces, const Coord3D *from, const Coord3D *to, Bool &partial );
	void ra3G20Route( ObjectID who, Bool extend, Int sX, Int sY, Int gX, Int gY, LocomotorSurfaceTypeMask surfaces,
		ObjectID ignore, std::vector<RA3RoutePt> &route, Bool &cut, Int sL = 1, Int gL = 1 );
	void ra3G20RouteR29( ObjectID who, Bool extend, Int sX, Int sY, Int gX, Int gY, LocomotorSurfaceTypeMask surfaces,
		ObjectID ignore, std::vector<RA3RoutePt> &route, RA3RouteOut &out, Int sL = 1, Int gL = 1 );
	Bool ra3RouteSuccess( RA3RouteBridgeCtx &b, Int key, Int &count );
	void ra3RoutePlace( RA3RouteBridgeCtx &b, Int fx, Int fy, Int nx, Int ny, Int k, Int parent, Int flag, Int &count );
	void ra3Ring1Run();
	Int ra3G20Window( const Object *obj, const std::vector<PathNode *> &v, Int anchor, Int W, Bool anySuccess, Path *path,
		LocomotorSurfaceTypeMask surfaces, std::vector<Int> &opt, Bool *toTheEnd = nullptr );
	void ra3Ring2Run();
	Bool ra3MoveAwayAllowed();

protected:
	static RA3Pathfinder *s_the;


	void newMap20();				///< (6ADB10) but for the zones
	Object *ra3TallBuildingOn( const Coord3D &from, const Coord3D &to, ObjectID through ) const;	///< 69AE20
	Bool ra3RoundTallBuilding( const PathNode *start, PathNode *end, ObjectID through, Coord3D round[3] ) const;	///< 6A26F0
	void ra3ResetGrid();			///< 6ADA80
	void ra3ResetRequests();		///< 6B3BD0
	virtual void crc( Xfer *xfer ) override;
	std::vector<ObjectID>	m_ra3Requests;		///< (6B0B10: +4) the units whose paths are asked for, the next first
	virtual Bool ra3NoRequests() const { return m_ra3Requests.empty(); }
	virtual Int ra3RequestCount() const { return (Int)m_ra3Requests.size(); }
	virtual void ra3TakeRequest( ObjectID id );
	virtual ObjectID ra3NextRequest();
	virtual void ra3RequestDone() { }		///< the one ra3NextRequest gave has been served
	virtual void ra3RequestsFirst( const std::vector<ObjectID> &ids, size_t from );	///< these before the others, in their order
	Bool					m_ra3AllyCostMode;	///< CustomSageEngine (push E change 1): ra3SetAllyCostMode; not saved
	Real					m_ra3WadeWaterDepth = 0.0f;
	Real					m_ra3DeepWaterDepth = 35.0f;
	Path					*m_ra3SeedPath;		///< ra3SetSeed
	PathNode				*m_ra3SeedNode;
	std::vector<RA3G20Node> m_ra3G20Nodes;
	std::vector<Int> m_ra3G20Touched;
	std::vector<RA3G20Heap> m_ra3G20Heap;
	struct RA3Portal { Coord3D at; std::vector<Int> to; };	///< to: which of them its links lead to
	std::vector<RA3Portal> m_ra3Portals;	///< ra3NotePortals; the map's, not saved
	Bool m_ra3Repave;			///< pf+86264: all the layers paved again before the next frame's searches
	RA3ZoneMap m_ra3ZoneMap;		///< (+44) the zones; not built with CSE_RA3_ZONE_TABLES_OLD=1, then the ones below
	std::vector<RA3ZBlock> m_ra3ZBlocks;
	Int m_ra3ZBX, m_ra3ZBY;
	std::vector<UnsignedInt> m_ra3ZKey;
	std::vector<Int> m_ra3ZPar[2][7];	///< (e7_surf: the classes 0..6)
	Bool m_ra3ZLevel1Dirty;	///< (e7_surf) level 1 made again when first asked (ra3ZoneLevel1)
	// (GZ1, a pure optimization) level 1 by part, each made when a logic path first asks for it: a class's table, the human
	// tier's scan and a class's table of it, the two extra tables (the same code as ra3ZoneLevel1, which makes all of them)
	Bool m_ra3ZL1Dirty[7], m_ra3ZL1HDirty[7], m_ra3ZHumanDirty, m_ra3ZAuxDirty;
	Bool m_ra3ZoneBuilt, m_ra3ZoneFull, m_ra3ZoneSome;
	std::vector<Int> m_ra3ZParH[7];
	Bool m_ra3ZHumanSame;
	std::vector<Int> m_ra3ZT140, m_ra3ZT160;
	// (e5_r29; r29 A 29.1.1 (2), 6D9200 -> 692830 -> 6B45F0) ring 1: the units whose cut route search is extended at once,
	// after the frame's requests, while the frame's count is under its budget (ra3Ring1Run); not saved
	std::vector<ObjectID> m_ra3Ring1;
	Bool m_ra3G20NoProgress;	///< (e5_r29) ra3TakeG20NoProgress
	Int m_ra3G20NoBest;	///< (the pathfinding small package, E49 11-27) ra3TakeG20NoBest
	std::vector<RA3Ring2> m_ra3Ring2;

	// CustomSageEngine (P0-5 path cap, rules 4): AIPathfind.cpp, before processPathfindQueue. Not saved, not in the CRC
	Int m_ra3FrameCount;					///< this frame's counted cells, every search's (RA3's pathfinder +24)
	Int m_ra3ExtraMoveAway;					///< move-away searches let through over the frame's budget (+32)
	Bool m_ra3AwayOverBudget = FALSE;		///< the last move-away search was refused for it
	Int m_ra3ExtraCollision;				///< (four-switch package B) detours (type 10) let through over the budget (+28)
	Int m_ra3Batch;							///< (four-switch package A) 1 while ra3PathfindFirstBatch runs, else 0
	UnsignedInt m_ra3ZonesSkipFrame;		///< (A) the frame Generals' zones were made in and its requests skipped (+1)
	Int m_ra3SearchStart;					///< m_ra3FrameCount when it began
	Bool m_ra3WantPartial;					///< computePath's main findPath: a partial path is wanted
	ObjectID m_ra3LineMovingId;				///< (e4_r28, r28 B 8.8) the unit whose request has req+56 (ra3SetLineMoving); not saved
	std::map<ObjectID, RA3RouteSave> m_ra3RouteSaved;	///< (e4_r28) the cut 20-unit route searches by unit (ra3G20Route); not saved
	std::map<ObjectID, RA3G20Fallback> m_ra3G20Fallback;	///< (e4_r28) the 20-unit search's safety net by unit; not saved
	ObjectID m_ra3BridgeReqFor;				///< (e4_bridge) the unit whose running request needs a bridge (ra3SetBridgeRequest)
	Bool m_ra3LastPartial;					///< the last capped search's path is partial (ra3TakePartial)
	ObjectID m_ra3HierCutFor;				///< ra3TakeHierCut
	Int m_ra3ExtendCount;					///< (e10_perf) the running request's req+152 (ra3SetExtendCount)
	Coord3D m_ra3RouteFrom, m_ra3RouteTo;	///< (e10_perf) the request's start and goal points (6AB380's this+20 / +32) for the route search
	Int m_ra3DiagHier;						///< (e5_r29, CSE_RA3_PFFRAME_LOG only) this frame's route search count
	Int m_ra3DiagExtends;					///< (e5_r29, CSE_RA3_PFFRAME_LOG only) this frame's extends run (put aside, ring 1)
	const WeaponTemplate	*m_ra3AskedWeapon = nullptr;	///< ra3SetAskedWeapon
	const RA3AttackAsk		*m_ra3Attack = nullptr;			///< (23) the running 20-unit search is an ATTACK one
	Real					m_ra3BestFactor = 0.0f;			///< (23) ra3SetBestFactor

	// What a game with the cells of 10 (SageOldCells) does or answers at these places; here, without them, nothing
public:
	virtual Bool oldGoalCellOf( const Object *u, Int &gX, Int &gY ) const { askedCells10( "oldGoalCellOf" ); return FALSE; }
	virtual PathfindLayerEnum oldAddRA3Bridge( PathfindLayerEnum layer ) { return layer; }
	virtual Bool oldCellsReady() const { return TRUE; }
	virtual void oldSample( Int X, Int Y, Bool &cliff, Bool &water ) const { }
	virtual Bool oldStampedBy( ObjectID id, Int X, Int Y ) { return FALSE; }
	virtual Bool oldZonesMade() { return FALSE; }
	virtual Bool oldAirGoalFree( Int X, Int Y, Int h, Bool odd, ObjectID me ) { askedCells10( "oldAirGoalFree" ); return FALSE; }
	virtual Bool oldAirCellFree( const Object *obj, Int i, Int j ) const { askedCells10( "oldAirCellFree" ); return TRUE; }
	virtual Bool oldAirSpotFree( const Object *obj, Int i, Int j ) { askedCells10( "oldAirSpotFree" ); return TRUE; }
	virtual Int oldUnitsInCell( Int rx, Int ry, PathfindLayerEnum layer, ObjectID *out, Int maxOut ) { askedCells10( "oldUnitsInCell" ); return 0; }
	virtual Int oldGoalUnitsInCell( Int rx, Int ry, PathfindLayerEnum layer, ObjectID *out, Int maxOut ) { askedCells10( "oldGoalUnitsInCell" ); return 0; }
	virtual Bool oldSqueezeStepFits( const Object *obj, PathfindLayerEnum layer, Int n, Int x0, Int y0, const Object *rideIn, Bool horde, Bool throughInfantry, Bool throughEnemyVehicles ) { askedCells10( "oldSqueezeStepFits" ); return FALSE; }
	virtual Bool oldStandClaim( Object *obj, Int stCi, Int stCj, PathfindLayerEnum stLayer, ObjectID ignore, Bool standPTI, Bool standPTEV ) { askedCells10( "oldStandClaim" ); return FALSE; }
	virtual const char *oldGoalClaimed( Object *obj, PathfindLayerEnum bl, Int i, Int j ) { askedCells10( "oldGoalClaimed" ); return nullptr; }
	virtual Bool oldAdjustGoalNearestRA3( Object *obj, const PathfindLocoProps& locomotorSet, Coord3D *dest, Bool pick ) { askedCells10( "oldAdjustGoalNearestRA3" ); return FALSE; }
	virtual Bool oldLineQuery( const Object *obj, const Coord3D &from, const Coord3D &to, UnsignedInt flags, Bool optimizer, Bool *passedFriends, Bool firstCellExempt, Bool lineMoving, PathfindLayerEnum layer, LocomotorSurfaceTypeMask surfaces ) { askedCells10( "oldLineQuery" ); return FALSE; }
	virtual Int oldCellsAlongLine( const Coord3D &from, const Coord3D &to, PathfindLayerEnum layer, Int (*proc)( Pathfinder *, PathfindCell *, PathfindCell *, Int, Int, void * ), void *userData ) { askedCells10( "oldCellsAlongLine" ); return 0; }
	virtual Bool oldCellFits( const Object *obj, Int cellX, Int cellY, PathfindLayerEnum layer, Int iRadius, Bool center ) { askedCells10( "oldCellFits" ); return FALSE; }
	virtual Bool oldViewBlocked( const Object *attacker, const Coord3D &attackerPos, const Object *victim, const Coord3D &victimPos ) { askedCells10( "oldViewBlocked" ); return FALSE; }
	virtual Bool oldMoveAllies( Object *obj, Path *path ) { askedCells10( "oldMoveAllies" ); return FALSE; }
	virtual Bool oldMoveAlliesRA3( Object *obj, Path *path ) { askedCells10( "oldMoveAlliesRA3" ); return FALSE; }
	virtual Path *oldFindPath( Object *obj, const PathfindLocoProps& locomotorSet, const Coord3D *from, const Coord3D *rawTo, Bool ra3NoGZ ) { askedCells10( "oldFindPath" ); return nullptr; }
	virtual Path *oldMoveAwayFromPath( Object *obj, Object *otherObj, Path *pathToAvoid, Object *otherObj2, Path *pathToAvoid2, Bool ra3Reject ) { askedCells10( "oldMoveAwayFromPath" ); return nullptr; }
	virtual Path *oldFindAttackPath( const Object *obj, const PathfindLocoProps& locomotorSet, const Coord3D *from, const Object *victim, const Coord3D *victimPos, const Weapon *weapon ) { askedCells10( "oldFindAttackPath" ); return nullptr; }
	virtual Path *oldFindSafePath( const Object *obj, const PathfindLocoProps& locomotorSet, const Coord3D *from, const Coord3D *repulsorPos1, const Coord3D *repulsorPos2, Real repulsorRadius ) { askedCells10( "oldFindSafePath" ); return nullptr; }
protected:
	Bridge					*m_ra3LayerBridge[LAYER_LAST + 1];		///< (699C60) who has each bridge's layer
};
