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

// RA3DockUpdate.h -- a dock with a line of approach points (DockUpdate; Red Alert 3 1.12: 795E10, vtable C32300; Command &
// Conquer 3 1.9: vtable A92664, the same code). Of its own, not Zero Hour's:
//   - one that leaves the line moves the ones behind it up a point (6EDEA0; 5F2574);
//   - a dock with as many points as come (NumberApproachPositions -1) has them all at DockStart (6EDFA0);
//   - whoever docks has the status DOCKING (739D00, 739DF0, 739ED0; 5FFA61, 5FFAE9, 5FFB52), and DOCKING_ENDING is not used;
//   - a unit that may path through others gets a point over allied units (70C120; 5E8C64).

#pragma once

#include <vector>

#include "Common/GameType.h"
#include "GameLogic/Module/UpdateModule.h"

//-------------------------------------------------------------------------------------------------
class RA3DockUpdateModuleData : public UpdateModuleData
{
public:
	Int m_numberApproachPositions = 0;	///< (+8) -1: as many as come
	Bool m_allowsPassthrough = TRUE;	///< (+24)
	Bool m_goToRallyPointAfterDock = FALSE;	///< (+25: 6D8B90; 5C54F4). Not imported yet: what the docking does with it is not read

	static void buildFieldParse( MultiIniFieldParse &p );
};

//-------------------------------------------------------------------------------------------------
class RA3DockUpdate : public UpdateModule, public DockUpdateInterface
{
	MEMORY_POOL_GLUE_ABC( RA3DockUpdate )
	MAKE_STANDARD_MODULE_MACRO_ABC( RA3DockUpdate )

public:
	RA3DockUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual DockUpdateInterface *getDockUpdateInterface() override { return this; }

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
	virtual void cancelDock( Object *docker ) override;
	virtual Bool isDockOpen() override { return m_dockOpen; }
	virtual void setDockOpen( Bool open ) override { m_dockOpen = open; }
	virtual Bool isAllowPassthroughType() override { return dockData()->m_allowsPassthrough; }
	virtual Bool isRallyPointAfterDockType() override { return dockData()->m_goToRallyPointAfterDock; }
	virtual void setDockCrippled( Bool setting ) override { m_dockCrippled = setting; }

	virtual UpdateSleepTime update() override;

protected:
	Coord3D m_enterPosition;
	Coord3D m_dockPosition;
	Coord3D m_exitPosition;
	Int m_numberApproachPositions;
	Int m_numberApproachPositionBones;	///< made again after loading
	Bool m_positionsLoaded;
	std::vector<Coord3D> m_approachPositions;
	std::vector<ObjectID> m_approachPositionOwners;
	std::vector<Bool> m_approachPositionReached;
	ObjectID m_activeDocker;
	Bool m_dockerInside;
	Bool m_dockCrippled;
	Bool m_dockOpen;

	const RA3DockUpdateModuleData *dockData() const { return static_cast<const RA3DockUpdateModuleData *>( getModuleData() ); }
	void loadDockPositions();

private:
	Coord3D computeApproachPosition( Int positionIndex, Object *forWhom );
	/// where that docker stands in the line; -1: not in it
	Int indexOf( const Object *docker ) const;
	void leaveLine( Int positionIndex );
};
