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
// RA3QueueDockBehavior.h -- Standalone 1:1 RA3 QueueDockBehavior
// (retail ctor 0x00704600, sizeof=284, hash=0xAF4C1F21), completely
// independent of ZH DockUpdate / SupplyWarehouseDockUpdate / SupplyCenterDockUpdate.
// ---------------------------------------------------------------------------

#pragma once

#include "Common/INI.h"
#include "Common/GameMemory.h"
#include "Common/STLTypedefs.h"
#include "GameLogic/Module/CreateModule.h"
#include "GameLogic/Module/UpdateModule.h"
#include <vector>

//-------------------------------------------------------------------------------------------------
class RA3QueueDockBehaviorModuleData : public UpdateModuleData
{
public:
	Int m_numberApproachPositionsData = 5;
	Bool m_isAllowPassthrough = FALSE;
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
	RA3QueueDockBehavior( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	static Int getInterfaceMask() { return UpdateModule::getInterfaceMask() | MODULEINTERFACE_CREATE; }

	virtual DockUpdateInterface *getDockUpdateInterface() override { return this; }
	virtual CreateModuleInterface *getCreate() override { return this; }

	// ObjectModule
	virtual void onObjectCreated() override;

	// CreateModuleInterface
	virtual void onCreate() override;
	virtual void onBuildComplete() override;
	virtual Bool shouldDoOnBuildComplete() const override { return m_needToRunOnBuildComplete; }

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

	// UpdateModuleInterface
	virtual UpdateSleepTime update() override;

	static RA3QueueDockBehavior *of( Object *obj );
	static const RA3QueueDockBehavior *of( const Object *obj );

	// RA3 queue-dock & assisted-placement API
	Bool claimDock( Object const *docker );
	Bool lineHeadFree( const Object *docker ) const;
	Bool dockFreeFor( const Object *docker ) const;
	void takeDock( const Object *docker );
	Bool hasTurnTable() const { return !getRA3QueueDockBehaviorModuleData()->m_turnTableBone.isEmpty(); }
	Bool getTurnTable( AsciiString &bone, Real logicFrame, Real &angle ) const;
	Bool getPlacementOffset( Coord3D &offset ) const;
	Bool hasAssistedPlacement() const;

	// Turntable hooks for sibling RA3OreNodeBehavior
	void startTurn( Object *docker, UnsignedInt frames );
	void finishTurn();

	// Refinery step-payment API
	static Bool ra3RefineStepOn();
	static Bool ra3RefineNoFoldOn();
	static Bool ra3RefineLog();
	void ra3FoldLoad( Object *docker );
	void ra3PayStep( Object *docker, Int units );

private:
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
