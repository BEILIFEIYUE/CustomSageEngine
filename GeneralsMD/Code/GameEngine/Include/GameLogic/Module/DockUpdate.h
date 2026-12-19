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

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// FILE: DockUpdate.h /////////////////////////////////////////////////////////////////////////////
// Author: Graham Smallwood Feb 2002
// Desc:   Behavior common to all DockUpdates is here.  Everything but action()
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "Common/INI.h"
#include "Common/GameMemory.h"
#include "Common/STLTypedefs.h"
#include "GameLogic/Module/UpdateModule.h"
#include <vector>

enum
{
	DEFAULT_APPROACH_VECTOR_SIZE = 10
};

enum
{
	DYNAMIC_APPROACH_VECTOR_FLAG = -1
};

//-------------------------------------------------------------------------------------------------
class ThingTemplate;

class DockUpdateModuleData : public UpdateModuleData
{
public:
	Int m_numberApproachPositionsData; // A positive number is an absolute, DYNAMIC_APPROACH_VECTOR_FLAG means dynamic vector
	Bool m_isAllowPassthrough;
	AsciiString m_approachBonePrefix;  ///< OpenCNC (Red Alert 3, R6.1): the bones of the waiting places, <prefix>01... ("DockWaiting"; RA3's QueueBonePrefix "Que")
	/// OpenCNC (Red Alert 3, the miner module): QueueDockBehavior's TurnTableBoneName. The docker drives in to DockAction
	/// facing in, the turntable (this bone of the dock's model, turned by the code) turns it about to face out while it is
	/// served, and it drives out forward to DockEnd. Empty: none (the engine's docks)
	AsciiString m_ra3TurnTableBone;
	/// OpenCNC (rules 4, Phase 1B-1 QUEUEDOCK_BONES: 0x7047A0 / 0x74CA20, E1 + E2) QueueDockBehavior bone names & timed DockingAnimation
	Bool m_ra3QueueDock;
	AsciiString m_ra3DockStartBone;
	AsciiString m_ra3DockActionBone;
	AsciiString m_ra3DockEndBone;
	ModelConditionFlagType m_ra3DockingCondition;
	/// OpenCNC (rules 4, the dock package W1) the object's assisted placement (Red Alert 3's AssistedPlacementInfoBehavior:
	/// RA3PlacementInfo, its SuggestedOffset RA3PlacementOffset; AssistedPlacementBehavior: RA3AssistedPlacement), for
	/// DockCanGoDirect (81F0F0)
	Bool m_ra3PlacementInfo;
	Coord3D m_ra3PlacementOffset;
	Bool m_ra3AssistedPlacement;
	/// OpenCNC (rules 4, base package 1 / M-43; claude_docs/base1_1123.md) the rest of Red Alert 3's assisted placement, read by
	/// the interface only (RA3PlacementAssist, GameClient/RA3GameAPI.h; under rules 4). An AssistedPlacementInfoBehavior's (an
	/// ore node's): AllowShrouded (RA3PlacementAllowShrouded; the XSD's default true), its PlacementRestriction
	/// (RA3PlacementRestriction = <FilterRadius> <its RestrictedObjectFilter, "-" none>) and its HintObjects in order
	/// (RA3PlacementHintObject = <HintDisplayObject> <HintOpacity> <HintUsesShaders> <PlayerTemplate, "-" any> [<its
	/// ObjectFilter>]). An AssistedPlacementBehavior's (a refinery's): PlacementHint (RA3PlacementHint: the XSD's
	/// AssistanceHintType names, bit i for the i-th of NONE FACING_TOWARDS FACING_AWAY ALLOW_SHROUDED), SnappingDistance
	/// (RA3SnappingDistance), RequirementObjectFilter (RA3PlacementRequirement). The filters are the importer's filter lines
	/// (Importer::objectFilter: Red Alert 3's KindOf names)
	struct RA3HintObject
	{
		AsciiString displayObject;    ///< the template shown ("-": none found when imported)
		Real opacity = 1.0f;
		Bool shaders = FALSE;
		AsciiString playerTemplate;   ///< empty: any player's
		AsciiString filter;           ///< empty: any building
	};
	struct RA3Restriction
	{
		Bool set = FALSE;
		Real radius = 0.0f;
		AsciiString filter;           ///< empty: any object
	};
	Bool m_ra3PlacementAllowShrouded;
	RA3Restriction m_ra3PlacementRestriction;
	std::vector<RA3HintObject> m_ra3PlacementHints;
	UnsignedInt m_ra3PlacementHintFlags;
	Real m_ra3SnappingDistance;
	AsciiString m_ra3PlacementRequirement;   ///< empty: none

	DockUpdateModuleData();
	static void buildFieldParse(MultiIniFieldParse& p);
	static void parseRA3HintObject( INI *ini, void *instance, void *store, const void *userData );
	static void parseRA3Restriction( INI *ini, void *instance, void *store, const void *userData );
	static void parseRA3HintFlags( INI *ini, void *instance, void *store, const void *userData );
	static void parseRA3Rest( INI *ini, void *instance, void *store, const void *userData );
};

//-------------------------------------------------------------------------------------------------
class DockUpdate : public UpdateModule , public DockUpdateInterface
{

	MEMORY_POOL_GLUE_ABC( DockUpdate )
	MAKE_STANDARD_MODULE_MACRO_ABC( DockUpdate )
	MAKE_STANDARD_MODULE_DATA_MACRO_ABC( DockUpdate, DockUpdateModuleData )

public:

	DockUpdate( Thing *thing, const ModuleData* moduleData );
	// virtual destructor provided by memory pool object

	/** Returns true if it is okay for the docker to approach and prepare to dock.
			False could mean the queue is full, for example.
	*/
	virtual Bool isClearToApproach( Object const* docker ) const override;

	/** Give me a Queue point to drive to, and record that that point is taken.
			Returning null means there are none free
	*/
	virtual Bool reserveApproachPosition( Object* docker, Coord3D *position, Int *index ) override;

	/** Give me the next Queue point to drive to, and record that that point is taken.
	*/
	virtual Bool advanceApproachPosition( Object* docker, Coord3D *position, Int *index ) override;

	/** Return true when it is OK for docker to begin entering the dock
			The Dock will lift the restriction on one particular docker on its own,
			so you must continually ask.
	*/
	virtual Bool isClearToEnter( Object const* docker ) const override;
	/// OpenCNC (rules 4, F11 follow-up): with no active docker (and not crippled) this one becomes it; TRUE when it is it
	virtual Bool ra3ClaimDock( Object const* docker ) override;
	/// OpenCNC (rules 4, M3 / MR-5; IDA round 38 R38-09, 6D4EF0, E1) the line as 6D4EF0 reads it for the enter bone: the docker
	/// holds no place but the first, the first is free or its, and (one place, or it holds the first, or) the second is free
	Bool ra3LineHeadFree( const Object *docker ) const;
	/// OpenCNC (rules 4, M3b) the dock's bones free for the docker, read only: no other active docker, not crippled (the
	/// claim, ra3ClaimDock, at the entry)
	Bool ra3DockFreeFor( const Object *docker ) const;
	/// OpenCNC (rules 4, T22C-5 = R39B-28; 6D4DE0, E1 + E3) the docker takes the dock at its dock bone, from whoever had it (not
	/// crippled): RA3FsmTable's UpdateNode with GGC_RA3_DOCK_REGISTER_OLD unset
	void ra3TakeDock( const Object *docker );

	/** Return true when it is OK for docker to request a new Approach position.  The dock is in
			charge of keeping track of holes in the line, but the docker will remind us of their spot.
	*/
	virtual Bool isClearToAdvance( Object const* docker, Int dockerIndex ) const override;

	/** Give me the point that is the start of your docking path
			Returning null means there is none free
			All functions take docker as arg so we could have multiple docks on a building.
			Docker is not assumed, it is recorded and checked.
	*/
	virtual void getEnterPosition( Object* docker, Coord3D *position ) override;

	/** Give me the middle point of the dock process where the action() happens */
	virtual void getDockPosition( Object* docker, Coord3D *position ) override;

	/** Give me the point to drive to when I am done */
	virtual void getExitPosition( Object* docker, Coord3D *position ) override;

	virtual void onApproachReached( Object* docker ) override;		///< I have reached the Approach Point.
	virtual void onEnterReached( Object* docker ) override;			///< I have reached the Enter Point.
	virtual void onDockReached( Object* docker ) override;				///< I have reached the Dock point
	virtual void onExitReached( Object* docker ) override;				///< I have reached the exit.  You are no longer busy
	virtual void onObjectCreated() override;

	//The fact that action() is not here is intentional.  This object cannot exist.  You must
	//derive off it and implement action().

	virtual void cancelDock( Object* docker ) override;	///< Clear me from any reserved points, and if I was the reason you were Busy, you aren't anymore.

	virtual Bool isDockOpen() override { return m_dockOpen; }				///< Is the dock open to accepting dockers
	virtual void setDockOpen( Bool open ) override { m_dockOpen = open; }	///< Open/Close the dock

	virtual Bool isAllowPassthroughType() override;	///< Not all docks allow you to path through them in your AIDock machine

	virtual Bool isRallyPointAfterDockType() override {return FALSE;} ///< A minority of docks want to give you a final command to their rally point

	virtual void setDockCrippled( Bool setting ) override; ///< Game Logic can set me as inoperative.  I get to decide what that means.

	virtual UpdateSleepTime update() override;	///< In charge of lifting dock restriction for one registered as Approached if all is ready

	virtual Bool getRA3TurnTable( AsciiString &bone, Real logicFrame, Real &angle ) const override;
	virtual Bool getRA3PlacementOffset( Coord3D &offset ) const override;
	virtual Bool hasRA3AssistedPlacement() const override { return getDockUpdateModuleData()->m_ra3AssistedPlacement; }
	/// OpenCNC (rules 4, base package 1) a template's dock module data (its first DockUpdate's: the assisted placement in it);
	/// nullptr: none
	static const DockUpdateModuleData *ra3PlacementDataOf( const ThingTemplate *t );

protected:

	/// OpenCNC (Red Alert 3, the miner module): the turntable (m_ra3TurnTableBone)
	Bool hasRA3TurnTable() const { return !getDockUpdateModuleData()->m_ra3TurnTableBone.isEmpty(); }
	void ra3StartTurn( Object *docker, UnsignedInt frames );	///< turn the docker on the table about to face out over these frames
	void ra3UpdateTurn();										///< each frame: the docker turned (and drawn to the table's middle) as far as the time says
	void ra3FinishTurn();										///< at the end (or the docker gone): where it ends
	void ra3ApproachStraightIn( Object *docker, Int positionIndex, Coord3D *position );	///< a free dock's first comer: its entry
	// (not saved: Red Alert 3 has no saves here; a turn cut short leaves the table where it got to)
	ObjectID m_ra3TurnDocker;		///< the one being turned, INVALID_ID: none
	UnsignedInt m_ra3TurnStart;		///< logic frames of the turn
	UnsignedInt m_ra3TurnEnd;
	Real m_ra3TurnFrom;				///< its facing when it starts
	Real m_ra3TurnBy;				///< how far it turns (about half a turn: from facing in to facing out)
	Coord3D m_ra3TurnFromPos;		///< where it was then (it is drawn to the dock position meanwhile)
	Real m_ra3TableAngle;			///< how far the table is turned after the turns done
	Real m_ra3TableShown;			///< OpenCNC (rules 4, E169 12-06, tbl47) where the table's bone stands between turns (half-way after one cut short)
	Real ra3TableTurn() const;		///< (2026-10-29) how far the table turns this time: a whole half turn (or none)

	// These are const data read from the drawable when first asked for them
	Coord3D m_enterPosition;
	Coord3D m_dockPosition;
	Coord3D m_exitPosition;
	Int m_numberApproachPositions;
	Int m_numberApproachPositionBones; ///< Recomputed after loading; does not need serialization.

	// These are real variables local to my specific needs here in DockUpdate
	Bool m_positionsLoaded;	///< FALSE until we have loaded all the docking positions

	VecCoord3D m_approachPositions;
	ObjectIDVector m_approachPositionOwners;	///< Who is in or at least reserved each spot
	BoolVector m_approachPositionReached;			///< Which positions have actually been reached

	ObjectID m_activeDocker;	///< we could expand this to multiple dock paths since we always get docker in our methods
	Bool m_dockerInside; ///< This is true while our active docker is between Enter and Exit. This is shorter than activeDocker's lifetime as it doesn't include approach to enter
	Bool m_dockCrippled; ///< Has game logic set me as crippled?

	Bool m_dockOpen;  ///< Is the dock open for dockers

	void loadDockPositions();  ///< load all the dock positions
	Coord3D computeApproachPosition( Int positionIndex, Object *forWhom ); ///< Do a smart lookup of this bone position
};
