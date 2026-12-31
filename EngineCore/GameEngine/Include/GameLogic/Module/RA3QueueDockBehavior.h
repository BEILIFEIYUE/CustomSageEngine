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
// RA3QueueDockBehavior.h -- the dock of an ore mine or a refinery: QueueDockBehavior (Red Alert 3 1.12: 7E0320, 704600, vtable C22768,
// 284 bytes). A table of places, each with the one that has it: 0 the entry, 1 the dock, 2 the exit, 1000 + n the line. It does
// nothing by itself: the miner's states (7EDE70, 7F3E40, 7F3F00, 81F0F0) and the mine's (81F4C0, 81F620) read and write it.
// ---------------------------------------------------------------------------

#pragma once

#include "Common/INI.h"
#include "Common/GameMemory.h"
#include "Common/STLTypedefs.h"
#include "GameLogic/Module/CreateModule.h"
#include "GameLogic/Module/UpdateModule.h"
#include "WWMath/matrix3d.h"
#include <vector>

//-------------------------------------------------------------------------------------------------
class RA3QueueDockBehaviorModuleData : public UpdateModuleData
{
public:
	Int m_numberApproachPositionsData = 5;		///< (CSE_RA3_QUEUE_DOCK_OLD)
	Bool m_isAllowPassthrough = FALSE;			///< (CSE_RA3_QUEUE_DOCK_OLD)
	AsciiString m_queueBonePrefix;
	AsciiString m_turnTableBone;
	AsciiString m_dockStartBone;
	AsciiString m_dockActionBone;
	AsciiString m_dockEndBone;
	ModelConditionFlagType m_dockingCondition = MODELCONDITION_INVALID;

	RA3QueueDockBehaviorModuleData();
	static void buildFieldParse( MultiIniFieldParse &p );
};

//-------------------------------------------------------------------------------------------------
class RA3QueueDockBehavior : public UpdateModule, public DockUpdateInterface, public CreateModuleInterface
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3QueueDockBehavior, "RA3QueueDockBehavior" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3QueueDockBehavior, RA3QueueDockBehaviorModuleData )

public:
	enum
	{
		PLACE_ENTER = 0,
		PLACE_DOCK = 1,
		PLACE_EXIT = 2,
		BONES = 3,
		PLACE_LINE = 1000,			///< the line's first
		PLACE_NONE = 2000,
	};

	RA3QueueDockBehavior( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	static Int getInterfaceMask() { return UpdateModule::getInterfaceMask() | MODULEINTERFACE_CREATE; }

	virtual DockUpdateInterface *getDockUpdateInterface() override { return isOld() ? this : nullptr; }
	virtual CreateModuleInterface *getCreate() override { return this; }

	// ObjectModule
	virtual void onObjectCreated() override;
	virtual void onCapture( Player *oldOwner, Player *newOwner ) override;

	// CreateModuleInterface
	virtual void onCreate() override;
	virtual void onBuildComplete() override;
	virtual Bool shouldDoOnBuildComplete() const override { return m_needToRunOnBuildComplete; }

	// UpdateModuleInterface
	virtual UpdateSleepTime update() override;

	/// (79D530: the object keeps it, +916)
	static RA3QueueDockBehavior *of( Object *obj );
	static const RA3QueueDockBehavior *of( const Object *obj );

	/// (6D4D90) the place an object has, PLACE_NONE: none
	UnsignedInt placeOf( ObjectID id ) const;
	/// (6D5080) who has a place
	ObjectID userOf( UnsignedInt place ) const;
	/// (6D4EA0) nobody else has it
	Bool isFreeFor( UnsignedInt place, ObjectID id ) const;
	/// (6D50A0) another has the entry, the dock or the exit
	Bool isInUseByOther( ObjectID id ) const;
	/// (6D4DE0) it leaves the place it has and takes this one, whoever had it
	void take( UnsignedInt place, ObjectID id );
	/// (6D4EF0) where one that wants in should go: the entry, or its place in the line
	UnsignedInt bestPlace( ObjectID id );
	/// (6D4D40) a place in the world
	void getPlace( UnsignedInt place, Coord3D &at );
	/// (6E4590) it has the dock and stands within 20 of it
	Bool serves( const Object *miner );

	/// (74CA20) the dock's look for the time of a load
	void showDocking( UnsignedInt frames );
	/// (71D0B0) the miner stands on the turntable from here
	void putOnTable( const Object *miner );
	/// (7B1790) the turntable where it is at this frame of a turn of so many frames that ends then, the miner on it with it
	void turnTable( Object *miner, UnsignedInt frames, UnsignedInt end );
	/// (6D5160) half a turn is made: the next starts from the other side
	void flipTable() { m_tableFlipped = !m_tableFlipped; }
	/// how the turntable is drawn at a time
	Bool getTurnTable( AsciiString &bone, Real logicFrame, Real &angle ) const;

	Bool hasTurnTable() const { return !getRA3QueueDockBehaviorModuleData()->m_turnTableBone.isEmpty(); }
	Bool getPlacementOffset( Coord3D &offset ) const;
	Bool hasAssistedPlacement() const;

	static Bool ra3RefineLog();

	/// CSE_RA3_QUEUE_DOCK_OLD=1: a dock as Zero Hour's (RA3QueueDockBehaviorOld.inl), and the states that go with it
	static Bool isOld();

	// CSE_RA3_QUEUE_DOCK_OLD=1 only, from here on: RA3QueueDockBehaviorOld.inl

	// DockUpdateInterface
	virtual Bool isClearToApproach( Object const *docker ) const override;
	virtual Bool reserveApproachPosition( Object *docker, Coord3D *position, Int *index ) override;
	virtual Bool advanceApproachPosition( Object *docker, Coord3D *position, Int *index ) override;
	virtual Bool isClearToEnter( Object const *docker ) const override;
	virtual Bool isClearToAdvance( Object const *docker, Int dockerIndex ) const override;
	virtual void getEnterPosition( Object *docker, Coord3D *position ) override;
	virtual void getDockPosition( Object *docker, Coord3D *position ) override;
	virtual void getExitPosition( Object *docker, Coord3D *position ) override;
	virtual void onApproachReached( Object *docker ) override;
	virtual void onEnterReached( Object *docker ) override;
	virtual void onDockReached( Object *docker ) override;
	virtual void onExitReached( Object *docker ) override;
	virtual Bool action( Object *docker, Object *drone = nullptr ) override;
	virtual void cancelDock( Object *docker ) override;
	virtual Bool isDockOpen() override { return m_dockOpen; }
	virtual void setDockOpen( Bool open ) override { m_dockOpen = open; }
	virtual void setDockCrippled( Bool setting ) override;
	virtual Bool isAllowPassthroughType() override { return getRA3QueueDockBehaviorModuleData()->m_isAllowPassthrough; }
	virtual Bool isRallyPointAfterDockType() override { return FALSE; }

	Bool claimDock( Object const *docker );
	Bool lineHeadFree( const Object *docker ) const;
	Bool dockFreeFor( const Object *docker ) const;
	void takeDock( const Object *docker );
	void startTurn( Object *docker, UnsignedInt frames );
	void finishTurn();
	static Bool ra3RefineStepOn();
	static Bool ra3RefineNoFoldOn();
	void ra3FoldLoad( Object *docker );
	void ra3PayStep( Object *docker, Int units );

private:
	struct Place
	{
		ObjectID user = INVALID_ID;
		Matrix3D bone = Matrix3D( true );		///< in the building
	};
	Place *place( UnsignedInt which );
	const Place *place( UnsignedInt which ) const { return const_cast<RA3QueueDockBehavior *>( this )->place( which ); }
	void loadPlaces();
	void findPlaces() { if ( !m_placesFound ) loadPlaces(); }
	Real tableAngle( UnsignedInt frames, UnsignedInt end ) const;

	Place m_bones[BONES];
	std::vector<Place> m_line;
	Bool m_placesFound = FALSE;
	Matrix3D m_tableAt = Matrix3D( true );		///< the turntable's bone in the world (+192)
	Coord3D m_minerOffset = { 0.0f, 0.0f, 0.0f };		///< the miner from it as it got on (+240)
	Bool m_onTable = FALSE;						///< (+280)
	Bool m_tableFlipped = FALSE;				///< (+281)
	Real m_tableDrawn = 0.0f;					///< the turntable's bone as the last turnTable left it
	UnsignedInt m_tableFrame = 0;				///< that turnTable's frame and turn
	UnsignedInt m_tableFrames = 0;

	void initApproachOld();
	void onObjectCreatedOld();
	void onCreateOld();
	void onBuildCompleteOld();
	void xferOld( Xfer *xfer );
	UpdateSleepTime updateOld();
	Bool getTurnTableOld( AsciiString &bone, Real logicFrame, Real &angle ) const;
	void loadDockPositions();
	Coord3D computeApproachPosition( Int positionIndex, Object *forWhom );
	void approachStraightIn( Object *docker, Int positionIndex, Coord3D *position );
	void updateTurn();
	Real tableTurn() const;

	Bool m_needToRunOnBuildComplete = TRUE;
	Coord3D m_enterPosition;
	Coord3D m_dockPosition;
	Coord3D m_exitPosition;
	Int m_numberApproachPositions = 0;
	Int m_numberApproachPositionBones = -1;
	Bool m_positionsLoaded = FALSE;
	std::vector<Coord3D> m_approachPositions;
	std::vector<ObjectID> m_approachPositionOwners;
	std::vector<Bool> m_approachPositionReached;
	ObjectID m_activeDocker = INVALID_ID;
	Bool m_dockerInside = FALSE;
	Bool m_dockOpen = TRUE;
	Bool m_dockCrippled = FALSE;

	ObjectID m_turnDocker = INVALID_ID;
	UnsignedInt m_turnStart = 0;
	UnsignedInt m_turnEnd = 0;
	Real m_turnFrom = 0.0f;
	Real m_turnBy = 0.0f;
	Coord3D m_turnFromPos;
	Real m_tableAngle = 0.0f;
	Real m_tableShown = 0.0f;
};
