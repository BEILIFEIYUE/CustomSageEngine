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

// ---------------------------------------------------------------------------
// RA3Construction.h -- OpenCNC (Red Alert 3, R6.4): how Red Alert 3's Allied and Soviet bases are built. A construction
// yard (its CONSTRUCTION_YARD_CONSTRUCT commands) builds a building in one of its queues (a main building, a defence)
// for the building's BuildTime -- the Allies' take some seconds, the Soviets' none -- and the player then puts it down
// where his buildings let him build (ProjectedBuildabilityInfo); there it unpacks (StructureUnpackUpdate): under
// construction for UnpackTime (the Soviets' ten seconds), then finished like a building a dozer has built.
//
//   Behavior = RA3Buildability ModuleTag_RA3Buildability       ; on a building
//     PlacementType = MAIN_STRUCTURE        ; what it is when it is put down (BuildPlacementTypeFlag)
//     QueueType = MAIN_STRUCTURE            ; the construction yard's queue that builds it (ProductionQueueType)
//     Area = 600 600 MAIN_STRUCTURE OTHER_STRUCTURE [EXCEPT <objects> | ONLY <objects>]
//                                           ; where it lets its player put buildings (ProjectedBuildabilityInfo:
//                                           ; Radius, RadiusY in its own frame; AllowedObjectFilter)
//     BuildOn = LAND WATER DEEP_WATER       ; (R7.8 (2)) where it may stand (KindOf CAN_NOT_BUILD_ON_LAND,
//                                           ; CAN_BUILD_ON_WATER, CAN_BUILD_ON_DEEP_WATER); default LAND
//   End
// (R7.8 (2)) On water: a building that may stand on water and is put there (its middle under the sea) floats -- at the
// sea's height, OVER_WATER (its model condition: the platform its draw modules show; and Red Alert 3's status: what
// dies of it), the sea bed under it left as it is. Where it may go: each point of its footprint on land, water (the
// sea over the ground there) or deep water (water the ground units cannot go through) as BuildOn lets it
// (BuildAssistant::isLocationLegalToBuild, Red Alert 3 mode).
//   Behavior = RA3ConstructionQueue ModuleTag_RA3Construction  ; on a construction yard
//     Queues = MAIN_STRUCTURE OTHER_STRUCTURE   ; one building at a time in each
//   End
//   Behavior = RA3StructureUnpackUpdate ModuleTag_RA3Unpack    ; on a building
//     UnpackTime = 10000                    ; ms
//   End
//
// (R6.4 (3)) Selling and repairing. Sold (StructureSellUpdate), a building shows ActiveModelCondition for SellTime, then
// is gone and its player gets back the game data's SellPercentage of its cost (what it was building: all of it).
// Repaired (RepairUpdate, the player switches it on and off), it heals HealAmountPerSecond a second and costs, as it
// heals, PercentOfBuildCostToRebuildInfo of its cost for all of its health (the percentage for how damaged it was when
// the repair began); without the money it waits.
//
//   Behavior = RA3StructureSellUpdate ModuleTag_RA3Sell
//     SellTime = 2000                       ; ms
//     ActiveCondition = SOLD
//   End
//   Behavior = RA3RepairUpdate ModuleTag_RA3Repair
//     HealPerSecond = 10
//     CostPercent = 50 50 50 50             ; pristine, damaged, really damaged, rubble
//     Toggleable = Yes
//   End
//
// (R6.4 (3)) Walls (WallBuilderBehavior). A construction yard builds a wall piece (BuildTime 0, its cost), and the player
// puts down a line of them at once: one every piece's width (its geometry's diameter), each further piece paid as it is
// put down, at most MaxNumSegments, where he may build. A piece between two others in a line is a segment (the wall's
// look: WALL_SEGMENT), the others posts; when one goes, its neighbours become posts.
//
//   Behavior = RA3WallPiece ModuleTag_RA3Wall
//     Connects = SovietWallPiece SovietWallSegmentPiece   ; ConnectingObjectFilter
//     MaxSegments = 10
//     SegmentCondition = WALL_SEGMENT        ; SecondaryModelConditions
//     SegmentStatus = WALL_SEGMENT           ; SecondaryObjectStatus (a Red Alert 3 status)
//     StartAsSegment = No                    ; StartInSecondaryModel
//   End
//
// (R6.4 (3)) A building destroyed (BuildingDestructionBehavior, not when sold): each Item's FX at each of the model's bones
// named BonePrefix01, 02, ... (CONTACT_POINT_: its clouds of debris). Client only: the logic is the same with or without it.
// OpenCNC (rules 4, E48 11-27, M-31 = base package 2b; R39-01 / R39-02, E1 + E3) and its pieces: one at each of those bones
// of each Item, set up as the building is made, each with the building's initial health / (pieces + 1); a hit takes from
// the nearest piece with health left, a piece emptied breaks and makes its Item's CreationObject there (the debris: a
// neutral logic object, it takes an ObjectID), at most one every trunc(15 / MaxDebrisCloudsPerSecond) frames (7); healing
// fills the pieces again in their order and kills the debris of a piece full again. GGC_RA3_BUILDING_DEBRIS_OLD=1: not
//
//   Behavior = RA3BuildingDestruction ModuleTag_RA3Destruction
//     DeathTypes = ALL -SUICIDED
//     Item = CONTACT_POINT_ RA3FX_SovietRefineryHit
//     RA3Debris = CONTACT_POINT_ AlliedBarracks_Debris 100   ; (rules 4) every Item in its order: its BonePrefix, its
//                                           ; CreationObject (None: none) and FlingVelocity (client only, not used yet)
//     RA3DebrisPerSecond = 2                 ; MaxDebrisCloudsPerSecond
//   End
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/DieModule.h"
#include "GameLogic/Module/DamageModule.h"	// (rules 4, E48: RA3BuildingDestruction's pieces)
#include "GameLogic/Module/UpdateModule.h"
#include "WWMath/matrix3d.h"

#include <vector>

class Player;
class ThingTemplate;

//-------------------------------------------------------------------------------------------------
class RA3BuildabilityModuleData : public UpdateModuleData
{
public:
	struct Area
	{
		Real radiusX = 0, radiusY = 0;
		Real heightVariation = 50;           ///< (IDA round 12) AllowedBuildabilityHeightVariation: a cell whose ground is
		                                     ///< further from the building's height is not in the area; negative: no limit
		std::vector<AsciiString> types;      ///< the placement types it allows
		std::vector<AsciiString> objects;    ///< EXCEPT / ONLY these objects
		Bool only = FALSE;
	};
	enum { BUILD_ON_LAND = 1, BUILD_ON_WATER = 2, BUILD_ON_DEEP_WATER = 4 };
	AsciiString m_placementType;
	AsciiString m_queueType;
	std::vector<Area> m_areas;
	UnsignedInt m_buildOn = BUILD_ON_LAND;
	/// OpenCNC (rules 4, base package 1 / M-43) StructurePlacementBehavior's RestrictedAreaShape (the refineries': a box 30 by
	/// 45, 5 high, 90 ahead of the building, the ground in front of its door): RA3RestrictedArea = <BOX | CYLINDER | SPHERE>
	/// <major> <minor> <height> <x> <y> <z> (its Offset in the building's frame); none: shape 0. RA3Buildability::restrictedBy
	struct RestrictedArea
	{
		Int shape = 0;                         ///< 0 none, 1 sphere, 2 cylinder, 3 box
		Real major = 0, minor = 0, height = 0;
		Real x = 0, y = 0, z = 0;
	};
	RestrictedArea m_restrictedArea;
	/// OpenCNC (rules 4, terrain package R40C-5 / M-42; IDA round 40 4F6940 / 98C300 / 4F6490, E1) Geometry's PlacementShape:
	/// RA3PlacementShape = <BOX | CYLINDER | SPHERE> <major> <minor> <height> <x> <y> <z> (its Offset in the building's frame);
	/// none: shape 0. Under rules 4 the building's footprint on the placement grid in place of all its Shapes
	/// (RA3BuildGrid::footprint; GGC_RA3_PLACESHAPE_OLD=1: the Shapes, as before)
	RestrictedArea m_placementShape;

	static void buildFieldParse(MultiIniFieldParse &p);
	static void parseArea(INI *ini, void *instance, void *store, const void *userData);
	static void parseBuildOn(INI *ini, void *instance, void *store, const void *userData);
	static void parseRestrictedArea(INI *ini, void *instance, void *store, const void *userData);
};

class RA3Buildability : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3Buildability, "RA3Buildability" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3Buildability, RA3BuildabilityModuleData )

public:
	RA3Buildability( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	/// a template's (its placement and queue types), if it has one
	static const RA3BuildabilityModuleData *dataOf(const ThingTemplate *t);
	/// whether the player's finished buildings let him put that building there, facing angle (IDA round 12: every cell of
	/// its footprint on the placement grid in one of their areas)
	static Bool canPlace(const ThingTemplate *what, const Coord3D &pos, const Player *player, Real angle = 0.0f);
	/// (2026-11-02) while one is alive, canPlace gathers the areas that take a building once (per player and building)
	/// and answers from them, instead of going through all the player's objects for each place: for a caller that asks
	/// about many places in a row with nothing built, sold or destroyed between (the computer's search for a place).
	/// The same answers
	class Search
	{
	public:
		Search();
		~Search();
		Search(const Search &) = delete;
		Search &operator=(const Search &) = delete;
	};
	/// (IDA round 12) whether the placement grid's cell at pos is in one of the player's areas for that building (the
	/// interface's grid of where the player may build)
	static Bool coversCell(const ThingTemplate *what, const Coord3D &pos, const Player *player);
	/// (IDA round 12) the placement grid's x translation (the map's playable height times sin 45)
	static Real gridTranslation();
	/// (IDA round 12, 12.2.2) where the original's interface and computer put a building: on the nearest point of the
	/// grid, turned to the nearest of 45 + 90 n degrees. GGC_RA3_BUILDGRID_OLD=1 or GGC_RA3_BUILDSNAP_OLD=1: as it is
	static void snapToGrid(Coord3D &pos, Real &angle);
	/// (IDA round 12, 12.2.5) the ground: no cell of its footprint more than AllowedHeightVariationForBuildingPlacement
	/// (3.0; the data never sets it) above or below any of its 8 neighbours (their centres; the sea's surface over the
	/// ground), every cell's corners inside the map. Instead of Generals' flatness (the whole footprint within 10)
	static Bool groundFlatEnough(const ThingTemplate *what, const Coord3D &pos, Real angle);
	/// whether the ground rule above stands in for Generals' flatness (Red Alert 3 mode; GGC_RA3_BUILDGRID_OLD=1 or
	/// GGC_RA3_BUILDGROUND_OLD=1: not)
	static Bool gridGroundRule();
	/// whether the placement grid is the original's (Red Alert 3 mode; GGC_RA3_BUILDGRID_OLD=1: not)
	static Bool gridRule();
	/// OpenCNC (rules 4, base package 1 / M-43) the live object whose StructurePlacementBehavior area keeps that building out
	/// there (a cell of its footprint among the area's cells on the placement grid), nullptr: none. Rules 4 only (else
	/// nullptr); GGC_RA3_REFINERY_ZONE_OLD=1: none, as before
	static const Object *restrictedBy(const ThingTemplate *what, const Coord3D &pos, Real angle);
	/// OpenCNC (rules 4, base package 1, BASE1-5; the interface's placement grid) the live object whose StructurePlacementBehavior
	/// area takes the placement grid's cell at pos (restrictedBy's test, for that one cell), nullptr: none. As restrictedBy: rules 4
	/// only, GGC_RA3_REFINERY_ZONE_OLD=1: none. Reads only
	static const Object *restrictedCellAt(const Coord3D &pos);
	/// OpenCNC (rules 4, the terrain package; claude_docs/terrain_1128.md; IDA round 40 C, claude_docs/r40_result_C.md and its second part)
	/// (R40C-1) the placement grid's cells of that building's footprint there (RA3BuildGrid::footprint: its PlacementShape
	/// under rules 4, R40C-5), in the original's order (by j, then by i)
	static void footprintCells(const ThingTemplate *what, const Coord3D &pos, Real angle, std::vector<std::pair<Int, Int> > &out);
	/// OpenCNC (Allied Playtest-17 #2, GGC_RA3_FOOTPRINT_EXIT_GRID_OLD: 0x004D9430 / 0x004F6940 / 0x004F6490, E1 + E2)
	/// whether retail PlacementShape/multi-shape corner snap, DecalBuildableSegment 2x2 half-UV, and QueueProductionExitUpdate exit cells are active
	static Bool footprintExitGridOn();
	/// (0x004D9430, E1 + E2) extra placement-grid cells of QueueProductionExitUpdate's exit box (create->rally midpoint, MajorRadius=len, MinorRadius=15)
	/// outside primary footprintCells, in (j, i) order
	static void exitCells(const ThingTemplate *what, const Coord3D &pos, Real angle, std::vector<std::pair<Int, Int> > &out);
	/// (0x004F6940 a6 | 0x18800, E1 + E2) verdicts for QueueProductionExitUpdate exit cells (skips build-area range 0x800, ore BLOCKED 0x8000, and Chain-2 restricted 0x10000)
	static void exitCellVerdicts(const ThingTemplate *what, const Coord3D &pos, Real angle,
	                             const std::vector<std::pair<Int, Int> > &cells, std::vector<UnsignedByte> &out);
	/// (R40C-1; 4F6940, E1) the display cells round it: the cells of the circle of its bounding radius (ours: its geometry's
	/// bounding circle, STAND-IN, R40C-16) + BuildabilityDisplayRadius (90; BuildabilityDisplayShape CYLINDER) whose centres
	/// are in it, less its footprint's, by j then i
	static void displayCells(const ThingTemplate *what, const Coord3D &pos, Real angle, std::vector<std::pair<Int, Int> > &out);
	/// (R40C-1; 4E7590 / 4EFEC0, E1 + E2) each cell's verdict for that building as the original's: 3 not in an area of the
	/// player's that takes it, 1 kept out (another building's footprint cell, a StructurePlacementBehavior area, an ore node's
	/// BLOCKED area that refuses it), 1 a corner off the map, 2 the slope, 1 the 30 -> 20 ground (R40C-4; not looked at under
	/// GGC_RA3_BUILD_CELL20_OLD=1: the caller's), else 0. What stands in the cell: not looked at (the caller's). Reads only
	/// OpenCNC (E229 12-11, UI-3: the playtest 12-09 issue 21) anyRange: the player's build areas not looked at (no 3): the
	/// interface's grid of a unit placing what it unpacks into (RA3GameAPI makeGridCells); the logic never asks so
	static void cellVerdicts(const ThingTemplate *what, const Player *player, const Coord3D &pos, Real angle,
	                          const std::vector<std::pair<Int, Int> > &cells, std::vector<UnsignedByte> &out,
	                          Bool anyRange = FALSE);
	/// (R40C-4) the ground test is the original's 30 -> 20 one (rules 4, the ground rule, GGC_RA3_BUILD_CELL20_OLD not 1)
	static Bool cell20On();
	/// (R40C-4; 4E7590 / 4E08F0 / 4DD250 / 4D9550, E1) the footprint's cells one by one, by j then i: the four corners inside
	/// the map, the slope (3.0 against the 8 neighbours), the 20-unit cells the corners span (the map's buildability plane,
	/// R40C-3; their type against where it may stand): 0 it may stand, 1 restricted terrain, 2 not flat enough
	static Int terrainCells(const ThingTemplate *what, const Coord3D &pos, Real angle);
	/// (R40C-17; 4F6490 / 4E7480, E1) the live structure one of whose footprint cells that building's footprint there takes,
	/// nullptr: none. Rules 4 only; GGC_RA3_FOOTPRINT_BLOCK_OLD=1: none, as before
	static const Object *footprintBlockedBy(const ThingTemplate *what, const Coord3D &pos, Real angle);
	/// OpenCNC (rules 4, E88 11-29, R41C-4; 79ECB0 / 7AE580, E1: 7EF570 only without KindOf 129) a dead object of KEEP_CLASSIFIED_WHEN_DEAD
	/// (129: the civilian buildings) keeps its cells on the pathfinding grid (ActiveBody: no rubble re-classification) and the
	/// placement grid (footprintBlockedBy) until it is deleted. Rules 4 only; GGC_RA3_KEEP_CLASSIFIED_OLD=1: no, as before
	static Bool keepsClassifiedWhenDead(const Object *obj);
	/// (R40C-6; 4EFCC0 / 4E7480 / 4DFF50, E1 + E2) the object (an ore node) whose BLOCKED area's cells that building's footprint
	/// there takes, its filter refusing it (the three refineries), nullptr: none. Rules 4 only; GGC_RA3_ORE_BLOCKED_OLD=1: none
	static const Object *oreBlockedBy(const ThingTemplate *what, const Coord3D &pos, Real angle);
	/// whether an area takes that building (its placement type, the area's filter)
	static Bool areaTakes(const RA3BuildabilityModuleData::Area &a, const ThingTemplate *what, const AsciiString &placementType);
	/// whether this building's areas take that building there (its centre in one: the rule before IDA round 12)
	Bool allows(const ThingTemplate *what, const AsciiString &placementType, const Coord3D &pos) const;
	/// (R7.8 (2)) where a template may stand (BUILD_ON_* bits; LAND when it has no RA3Buildability)
	static UnsignedInt buildOnOf(const ThingTemplate *t);
	/// (R7.8 (2)) a building put down where the sea is over the ground: at the sea's height, OVER_WATER; FALSE when
	/// it is not on water
	static Bool settleOnWater(Object *obj);

	/// (once, after it was put down, when it may stand on water: settleOnWater)
	virtual UpdateSleepTime update() override;
};

//-------------------------------------------------------------------------------------------------
class RA3ConstructionQueueModuleData : public UpdateModuleData
{
public:
	std::vector<AsciiString> m_queues;

	static void buildFieldParse(MultiIniFieldParse &p);
};

class RA3ConstructionQueue : public UpdateModule, public DieModuleInterface
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3ConstructionQueue, "RA3ConstructionQueue" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3ConstructionQueue, RA3ConstructionQueueModuleData )

public:
	enum { MAX_QUEUES = 4 };
	enum State { NONE, BUILDING, READY };

	RA3ConstructionQueue( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	static RA3ConstructionQueue *of(const Object *obj);
	/// OpenCNC (rules 4, E134 12-01, the yard package; r43_result_C-cont 9 / r44_result_A-cont 9S; 723F50 / 70F440 / 7993D0 /
	/// 7BA770 / 7CE3C0 / 7ABA60 / 757AD0 E1 + E2, t42u / t43y / t24-y / t44y E3) a building paid for as it is built, one step
	/// a frame (GGC_RA3_YARD_PAY_OLD=1: all of it when it starts, as before); a BuildTime 0 one (the Soviets') paid as it unpacks
	/// once put down, its entry kept till then (GGC_RA3_YARD_UNPACK_OLD=1, or YARD_PAY's: as before)
	static Bool ra3YardPayOn();
	static Bool ra3YardUnpackOn();
	/// OpenCNC (Allied Playtest-17 #1, GGC_RA3_INSTANT_BUILD_PLACE_OLD: 0x723F50 / 0x70F440, E1 + E2)
	/// BuildTime <= 0 buildings become immediately ready on start() so 1 click enters placement mode
	static Bool instantBuildPlaceOn();
	/// (E134; 757AD0, E2) the player's left click on the building's button (MSG_RA3_CONSTRUCT): under ra3YardPayOn one paused
	/// (the yard's queue: its unpacking building; one on hold) goes on first, nothing queued then; else start
	const char *ra3LeftClick(const ThingTemplate *what);

	/// starts building it (its queue free, a command for it, the prerequisites, the money: taken now); null when it
	/// does, else why not. (R6.10 (3)) The announcer: its queue busy (cannotBuildDueToFullBuildQueue)
	const char *start(const ThingTemplate *what);
	/// (R7.5) why start would not build it now (nullptr: it would); slotIndex: its queue
	const char *whyNot(const ThingTemplate *what, Int *slotIndex = nullptr) const;
	/// puts the built one down there (where the player may build, the ground free); null when it does, else why not.
	/// (R6.10 (3)) The announcer: not there (placementFailed)
	const char *place(const ThingTemplate *what, const Coord3D &pos, Real angle, Object **placed);
	/// (R7.6) why place would not put it down there (nullptr: it would, once it is built; the interface's placing)
	const char *whyNotHere(const ThingTemplate *what, const Coord3D &pos, Real angle) const;
	/// (R6.4 (3)) a wall: puts the built piece down at 'from' and more of them on the way to 'to' (each paid as it is
	/// put down); null when it does (how many: 'count'), else why not
	const char *placeLine(const ThingTemplate *what, const Coord3D &from, const Coord3D &to, Object **first, Int *count);
	/// what has become of it, and how far it is
	State stateOf(const ThingTemplate *what, Real *progress = nullptr) const;
	/// (R6.4 (3)) stops building it, its money back; null when it does, else why not
	const char *cancel(const ThingTemplate *what);
	/// (R6.4 (3)) stops building everything, the money back (the yard sold)
	void cancelAll();
	/// (V4) ACTIVELY_CONSTRUCTING on the yard while a queue holds a building (built or not, until it is put down): the
	/// Allied yard's steam from its two chimneys (its animation state of that condition), as the original's in test3
	void refreshConstructing();
	/// (R6.10 (3)) puts building it on hold (the announcer: buildOnHold), or goes on with it; null when it does, else
	/// why not
	const char *hold(const ThingTemplate *what, Bool onHold);
	/// (R6.10 (3)) whether building it is on hold
	Bool isOnHold(const ThingTemplate *what) const;
	/// (R6.5) whether its first queue (the main buildings) is busy: an upgrade it researches (its ProductionUpdate) waits
	/// for it, and it for the upgrade
	Bool mainBusy() const { return m_slotCount > 0 && m_slots[0].what != nullptr; }
	/// (R7.5) its queues (the interface): how many, and what each builds (nullptr: nothing), how far (0..1), on hold
	Int queueCount() const { return m_slotCount; }
	const AsciiString &queueName(Int i) const { return m_slots[i].queue; }
	/// (E134) withPlaced: also one put down and unpacking (its entry kept: ra3YardUnpackOn), as the interface shows it; else
	/// none there (the building itself counts)
	const ThingTemplate *queueWhat(Int i, Real *progress = nullptr, Bool *held = nullptr, Bool withPlaced = FALSE) const;

	virtual UpdateSleepTime update() override;
	/// (rules 4, E134; 6DA9A0 / 7993D0 with +0x113, E2) the yard destroyed: everything cancelled (a = 3; GGC_RA3_YARD_PAY_OLD=1:
	/// nothing, as before)
	virtual DieModuleInterface* getDie() override { return this; }
	virtual void onDie( const DamageInfo *damageInfo ) override;

private:
	struct Slot
	{
		AsciiString queue;
		const ThingTemplate *what;
		Real progress;   ///< 0..1
		Bool held;       ///< (R6.10 (3)) on hold
		// (rules 4, E134) the original's entry: p 0..100 (+0x1C), the price when queued (+0x30), paid (+0x68), the building put
		// down (+0xEC), the entry's number (+24) and the queue's next; the gate (the module's +0x130: 0 = paused for the money)
		Real ra3P = 0.0f;
		UnsignedInt ra3Cost = 0;
		UnsignedInt ra3Paid = 0;
		ObjectID ra3Placed = INVALID_ID;
		UnsignedInt ra3Entry = 0;
		UnsignedInt ra3Gate = 0;
		UnsignedInt ra3NextEntry = 0;
	};
	Slot m_slots[MAX_QUEUES];
	Int m_slotCount;
	UnsignedInt m_ra3StepFrame = ~0u;	///< (E134) the frame its queues were last stepped

	UpdateSleepTime ra3Update();
	Bool ra3HasWork() const;
	void ra3StepQueues();
	void ra3StepPlaced(Slot &s, Player *player);
	Bool ra3PlacedPaused(const Slot &s) const;
	Slot *ra3SlotFor(const ThingTemplate *what);
	const char *ra3RightClick(Slot &s);
	Bool ra3Resume757(const ThingTemplate *what);
	void ra3Cancel(Slot &s, Int a);
	void ra3CancelOrPause(Slot &s, Int a);
	static void ra3ClearSlot(Slot &s);
};

//-------------------------------------------------------------------------------------------------
class RA3StructureUnpackUpdateModuleData : public UpdateModuleData
{
public:
	UnsignedInt m_unpackTime;   ///< frames
	UnsignedInt m_unpackTimeR4 = ~0u;   ///< (S-A3) rules 4: the original's truncated frames (~0u: not given)
	Bool m_unitUnpack = FALSE;          ///< Uprising UnitUnpackUpdate (Giga-Fortress on water)
	Real m_offsetHeightAboveWater = 0.0f;
	AsciiString m_unpackCompleteSound;

	RA3StructureUnpackUpdateModuleData() : m_unpackTime(0) {}
	static void buildFieldParse(MultiIniFieldParse &p);
};

class RA3StructureUnpackUpdate : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3StructureUnpackUpdate, "RA3StructureUnpackUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3StructureUnpackUpdate, RA3StructureUnpackUpdateModuleData )

public:
	RA3StructureUnpackUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	static RA3StructureUnpackUpdate *of(const Object *obj);
	static const RA3StructureUnpackUpdateModuleData *dataOf(const ThingTemplate *t);
	/// it has just been put down (under construction): it unpacks (for its UnpackTime, or that many frames)
	/// OpenCNC (rules 4, E147 12-04, the RP11 package 12; 758F70 / 775270 leave the health, E1) whose unpack it is, for its health:
	/// RA3_FULLHP_SOVIET a BuildTime 0 building put down by its yard or crane (the user's test 12-04, E3; GGC_RA3_UNPACK_FULLHP_OLD),
	/// RA3_FULLHP_OTHER a BuildTime > 0 one put down, or what a ReplaceSelf becomes (GGC_RA3_UNPACK_FULLHP_ALL_OLD): its health
	/// as made (full) through the unpack, not from 1 up; RA3_FULLHP_NONE (wall pieces, the bunker; or the switch =1) as before
	enum { RA3_FULLHP_NONE, RA3_FULLHP_SOVIET, RA3_FULLHP_OTHER };
	/// OpenCNC (rules 4, E218 12-08, 10'-c; R47B-8: the bunker's 7C6690 -> 7694F0 Object_create writes no health, E1; R48C-27: the wall
	/// pieces' 7CE3C0 -> 7AB840 none either, E1) RA3_FULLHP_ASSEMBLE the bunker an AssembleStructure ability puts up
	/// (GGC_RA3_ASSEMBLE_FULLHP_OLD), RA3_FULLHP_WALL a wall piece a yard puts down along a line (GGC_RA3_WALL_FULLHP_OLD): full too
	enum { RA3_FULLHP_ASSEMBLE = RA3_FULLHP_OTHER + 1, RA3_FULLHP_WALL };
	void begin(Object *builder, UnsignedInt frames = 0, Int ra3FullHealth = RA3_FULLHP_NONE);
	/// a building put down under construction is finished (as a dozer finishes one)
	static void complete(Object *obj, Object *builder);

	virtual UpdateSleepTime update() override;
	/// (it goes on unpacking at low power, as a dozer goes on building; S-A3c: rules 4, the original's types only)
	virtual DisabledMaskType getDisabledTypesToProcess() const override;
	/// (S-A3c; 741020 / 7410F0) a disable of that type has begun (on) / ended on obj (Object::setDisabledUntil, clearDisabled)
	static void ra3NoteDisabled( Object *obj, DisabledType type, Bool on );
	/// (rules 4, E134; 6F6E80, E1 + E2) how far it has unpacked, 0..1: (now - its begin, or the pause's frame - its begin while
	/// paused) / its frames; 0 not begun
	Real ra3Fraction() const;
	/// Retail RA3 1.12 client render unpack interpolation (0x006FD550 -> 0x006F6CB0 a3=0 & 0x008F3850 -> 0x006DD920 -> 0x007E2E90):
	/// read-only client query using sub-frame fraction alpha in [0, 1] without touching GameLogic state.
	Real ra3ClientSmoothFraction(Real subFrameAlpha) const;
	Real ra3ClientPercentPerFrame() const;
	Bool isActive() const { return m_active; }
	/// (E134; 746730 -> 6F70D0 / 7467A0 -> 6F7160, E1) the yard's pause (the money short, or the player's right click) and its
	/// end: the same fields as a disable's (S-A3c)
	void ra3YardPause();
	void ra3YardResume();
	Bool ra3YardPaused() const { return m_paused; }
	/// OpenCNC (Phase 1B-3, GGC_RA3_UNPACK_LOWPOWER_OLD: 6F6E80 / 6F6F20 / 83B0C0, E1 + E2) recompute active unpack duration and start frame by power rate
	void ra3RecomputeForPower();
	/// (E134, STAND-IN) the health it would have now undamaged: ours grows from 1 as it unpacks (the original's 758F70 / 775270
	/// do not touch it, r35 B R35-07); the cancel's health ratio against it (7ABA60's current / full)
	Real ra3UndamagedHealth() const;

private:
	Bool m_active;
	ObjectID m_builder;
	UnsignedInt m_frames;	///< how long it unpacks this time (0: its UnpackTime)
	UnsignedInt m_startFrame;	///< (S-A3b) the frame begin() ran (rules 4: finished at it + the time; ~0u: not known, a version 1 save)
	Bool m_paused;	///< (S-A3c) paused by a disable (the original's +0x45)
	UnsignedInt m_pauseFrame;	///< (S-A3c) the frame the pause began (+0x40; 0: none)
	Real m_ra3RampHealth = 0.0f;	///< (E134) its health undamaged: 1 at the begin, the steps added
	Bool m_ra3FullHealth = FALSE;	///< (rules 4, E147 RP11 12) this unpack at its full health (begin's ra3FullHealth, its switch on)
	UnsignedInt m_ra3BaseFrames = 0;	///< (Phase 1B-3: 6F6F20) unscaled base unpack frames
};

//-------------------------------------------------------------------------------------------------
class RA3StructureSellUpdateModuleData : public UpdateModuleData
{
public:
	UnsignedInt m_sellTime;        ///< frames
	UnsignedInt m_sellTimeR4 = ~0u;      ///< (S-A3) rules 4: the original's truncated frames (~0u: not given)
	AsciiString m_activeCondition; ///< the model condition while it is being sold

	RA3StructureSellUpdateModuleData() : m_sellTime(0) {}
	static void buildFieldParse(MultiIniFieldParse &p);
};

class RA3StructureSellUpdate : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3StructureSellUpdate, "RA3StructureSellUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3StructureSellUpdate, RA3StructureSellUpdateModuleData )

public:
	RA3StructureSellUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	static RA3StructureSellUpdate *of(const Object *obj);
	/// it is being sold (BuildAssistant::sellObject: the player's sell command); FALSE when it already is
	Bool begin();
	Bool isSelling() const { return m_doneFrame != 0; }

	virtual UpdateSleepTime update() override;
	virtual DisabledMaskType getDisabledTypesToProcess() const override { return DISABLEDMASK_ALL; }

private:
	UnsignedInt m_doneFrame;	///< when it is gone (0: not being sold)
};

//-------------------------------------------------------------------------------------------------
class RA3RepairUpdateModuleData : public UpdateModuleData
{
public:
	Real m_healPerSecond;
	Real m_costPercent[4];      ///< of its cost for all of its health: pristine, damaged, really damaged, rubble
	Bool m_toggleable;

	RA3RepairUpdateModuleData();
	static void buildFieldParse(MultiIniFieldParse &p);
	static void parseCostPercent(INI *ini, void *instance, void *store, const void *userData);
};

class RA3RepairUpdate : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3RepairUpdate, "RA3RepairUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3RepairUpdate, RA3RepairUpdateModuleData )

public:
	RA3RepairUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	static RA3RepairUpdate *of(const Object *obj);
	/// the player's repair switch: starts (damaged, finished, not being sold) or stops it; null when it does, else why not
	const char *toggle();
	Bool isRepairing() const { return m_active; }

	virtual UpdateSleepTime update() override;
	/// (0x0070E190: repair continues at low power, but pauses while EMP'd / frozen / paralyzed under !GGC_RA3_REPAIR_SPEED_OLD)
	virtual DisabledMaskType getDisabledTypesToProcess() const override;

private:
	void stop();

	Bool m_active;
	Int m_cost;        ///< the money for this repair session
	Real m_owed;       ///< what it has cost that is not taken yet (less than 1)
	Real m_pendingHeal = 0.0f; ///< (0x00772480) accumulated HP waiting for the next 1-credit deduction
};

//-------------------------------------------------------------------------------------------------
class RA3WallPieceModuleData : public UpdateModuleData
{
public:
	std::vector<AsciiString> m_connects;
	Int m_maxSegments;
	AsciiString m_segmentCondition;
	AsciiString m_segmentStatus;
	Bool m_startAsSegment;

	RA3WallPieceModuleData() : m_maxSegments(5), m_startAsSegment(FALSE) {}
	static void buildFieldParse(MultiIniFieldParse &p);
};

class RA3WallPiece : public UpdateModule, public DieModuleInterface
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3WallPiece, "RA3WallPiece" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3WallPiece, RA3WallPieceModuleData )

public:
	RA3WallPiece( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	static RA3WallPiece *of(const Object *obj);
	static const RA3WallPieceModuleData *dataOf(const ThingTemplate *t);
	/// OpenCNC (Allied Playtest-17 #4, GGC_RA3_WALL_BUILDER_CONNECT_OLD: 0x793400 / 0x71DAF0 / 0x6E6900 / 0x77DAF0 / 0x764990 / 0x77DA30, E1 + E2)
	static Bool wallBuilderConnectOn();
	/// how far apart the pieces of a line are (the piece's diameter)
	static Real spacingOf(const ThingTemplate *t);
	/// the player's pieces round a place look again whether they are segments or posts
	static void refreshAround(Player *player, const Coord3D &pos, Real radius);
	/// (0x77DA30, E1 + E2) grid cells (i, j) of intermediate wall segments that would auto-connect if `what` were placed at `pos`
	static void previewAutoConnectCells(const ThingTemplate *what, const Coord3D &pos, Player *player,
	                                    std::vector<std::pair<Int, Int> > &outCells);
	/// (0x793400 -> 0x77DAF0, E1 + E2) auto-connect newly placed wall hub `hub` to aligned hubs within MaxNumSegments * 2 * MajorRadius
	static void autoConnectPlacedHub(Object *hub, Object *yard);

	Bool isSegment() const { return m_segment; }
	/// (0x746730 / 0x7467A0 / 0x7A3130, E1 + E2) propagate yard unpack pause, resume, and cancel+refund to spawned intermediate wall segments
	void pauseSpawnedSegments();
	void resumeSpawnedSegments();
	void cancelSpawnedSegments();
	/// a segment between two others in a line, else a post
	void refresh();
	/// just put down: next frame (once the partition knows it) it and its neighbours look again
	void wake();

	virtual void onObjectCreated() override;
	virtual UpdateSleepTime update() override;
	virtual DieModuleInterface* getDie() override { return this; }
	/// (its neighbours become posts)
	virtual void onDie( const DamageInfo *damageInfo ) override;

private:
	Bool connectsTo(const Object *other) const;
	void setSegment(Bool segment);

	Bool m_segment;
	ObjectID m_neighbors[4];
	std::vector<ObjectID> m_spawnedSegments;
};

//-------------------------------------------------------------------------------------------------
class FXList;
class WeaponTemplate;

class RA3BuildingDestructionModuleData : public DieModuleData
{
public:
	struct Item
	{
		AsciiString bonePrefix;
		const FXList *fx = nullptr;
	};
	std::vector<Item> m_items;
	/// (rules 4, E48 11-27, M-31) RA3Debris: every Item of the original's, in its order (its pieces: the bones <bonePrefix>01,
	/// 02 ...; the debris a piece makes when it breaks: object, none when empty); RA3DebrisPerSecond: MaxDebrisCloudsPerSecond
	struct Debris
	{
		AsciiString bonePrefix;
		AsciiString object;
		Real fling = 1.0f;	///< FlingVelocity (the debris' DynamicsDraw: client only, not used yet)
	};
	std::vector<Debris> m_debris;
	Real m_debrisPerSecond = 2.0f;
	/// OpenCNC (rules 4, E154 12-05, the package 10 A2: DRW-9; 703200 / 6E1E20, E1) RA3DebrisDraw: the draw module its pieces' bones
	/// come from (its AssociatedModule's place in the GameObject's Draws; not written: 0, the first)
	Int m_debrisDraw = 0;
	/// OpenCNC (Phase 6, GGC_RA3_DRAW_PARITY_P6_OLD: 703200 / 71BFD0 / 7A0810 / 6E1E80, E1) FillerMesh sub-object hidden while all pieces intact
	AsciiString m_fillerMesh;

	static void buildFieldParse(MultiIniFieldParse &p);
	static void parseItem(INI *ini, void *instance, void *store, const void *userData);
	static void parseDebris(INI *ini, void *instance, void *store, const void *userData);
};

class RA3BuildingDestruction : public DieModule, public DamageModuleInterface
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3BuildingDestruction, "RA3BuildingDestruction" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3BuildingDestruction, RA3BuildingDestructionModuleData )

public:
	RA3BuildingDestruction( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual void onDie( const DamageInfo *damageInfo ) override;

	// (rules 4, E48 11-27, M-31) a damage module too (the original's 6E1BA0: C20ED0's 74B900 / 7C3860)
	static Int getInterfaceMask() { return DieModule::getInterfaceMask() | MODULEINTERFACE_DAMAGE; }
	virtual DamageModuleInterface* getDamage() override { return this; }
	/// 74B900: the damage (its amount after the armour) to the piece nearest the hit point, the rest to the next ...
	virtual void onDamage( DamageInfo *damageInfo ) override;
	/// 7C3860: the healing (its amount asked) to the pieces in their order; a piece full again kills its debris
	virtual void onHealing( DamageInfo *damageInfo ) override;
	virtual void onBodyDamageStateChange( const DamageInfo *, BodyDamageType, BodyDamageType ) override {}

	/// ThingFactory::newObject, after the create modules (703200, Object_create's second module loop): the object's pieces
	static void setUpPieces( Object *obj );
	/// the debris objects (RA3Debris) a template's RA3BuildingDestruction modules name (RA3Game imports them)
	static std::vector<AsciiString> debrisObjectsOf( const ThingTemplate *tt );
	/// WeaponEffect's DamageEffect::deal: where the damage it deals lands (75B330's DamageInfo +0x24), for that DamageInfo
	/// only, while it lives (other damage: the world's origin, as the original's that leave it 0)
	class HitScope
	{
	public:
		HitScope( const DamageInfo *info, const Coord3D &at );
		~HitScope();
		static Bool hitPointFor( const DamageInfo *info, Coord3D &out );
	private:
		const DamageInfo *m_prevInfo;
		Coord3D m_prevAt;
	};
	/// Weapon.cpp, a weapon centred on its shooter (DamageDealtAtSelfPosition: its damage has no victim): the object it was
	/// fired at (75B330's target), for that weapon and shooter only, while it lives (aimedFor: none for any other)
	class AimScope
	{
	public:
		AimScope( const WeaponTemplate *weapon, ObjectID source, ObjectID aimed );
		~AimScope();
		static ObjectID aimedFor( const WeaponTemplate *weapon, ObjectID source );
	private:
		const WeaponTemplate *m_prevWeapon;
		ObjectID m_prevSource;
		ObjectID m_prevAimed;
	};

private:
	struct Piece
	{
		ObjectID debris = INVALID_ID;	///< what it made when it broke (none: not made, or killed when healed)
		Real health = 0.0f;
		Int item = 0;					///< its Item (m_debris)
		Int bone = 0;					///< <bonePrefix><bone>
		Coord3D local;					///< its bone's place in the object's frame
		Matrix3D mtx;					///< and its bone's transform
	};
	void setUp();
	void breakPiece( Int index );

	std::vector<Piece> m_pieces;
	Real m_pieceHealth;				///< each piece's full health
	UnsignedInt m_nextDebrisFrame;	///< no debris before this frame (71BFD0's +0x28)
};
