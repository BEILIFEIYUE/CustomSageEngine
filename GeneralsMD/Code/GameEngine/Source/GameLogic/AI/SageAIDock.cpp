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

// SageAIDock.cpp -- the docking machine of the later SAGE games (from Generals' AIDock.cpp)

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine


#include "Common/Module.h"
#include "Common/Player.h"
#include "GameLogic/GameLogicExtension.h"
#include "GameLogic/Object.h"
#include "GameLogic/SageAIDock.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/SupplyTruckAIUpdate.h"
#include "GameLogic/Module/UpdateModule.h"
#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "Common/CustomSageRules.h"

//----------------------------------------------------------------------------------------------------------
/**
 * Create an AI state machine. Define all of the states the machine
 * can possibly be in, and set the initial (default) state.
 */
SageAIDockMachine::SageAIDockMachine( Object *obj ) : SageStateMachine( obj, "SageAIDockMachine" )
{
	static const StateConditionInfo waitForClearanceConditions[] =
	{
		StateConditionInfo(ableToAdvance, SAGE_DOCK_ADVANCE_POSITION, nullptr),
		StateConditionInfo(nullptr, INVALID_STATE_ID, nullptr)
	};

	// order matters: first state is the default state.
	defineState( SAGE_DOCK_APPROACH,						newInstance(SageAIDockApproachState)( this ), SAGE_DOCK_WAIT_FOR_CLEARANCE, EXIT_MACHINE_WITH_FAILURE );
	defineState( SAGE_DOCK_WAIT_FOR_CLEARANCE,	newInstance(SageAIDockWaitForClearanceState)( this ), SAGE_DOCK_MOVE_TO_ENTRY, EXIT_MACHINE_WITH_FAILURE, waitForClearanceConditions );
	defineState( SAGE_DOCK_ADVANCE_POSITION,		newInstance(SageAIDockAdvancePositionState)( this ), SAGE_DOCK_WAIT_FOR_CLEARANCE, EXIT_MACHINE_WITH_FAILURE );
	defineState( SAGE_DOCK_MOVE_TO_ENTRY,				newInstance(SageAIDockMoveToEntryState)( this ), SAGE_DOCK_MOVE_TO_DOCK, SAGE_DOCK_MOVE_TO_EXIT );
	defineState( SAGE_DOCK_MOVE_TO_DOCK,				newInstance(SageAIDockMoveToDockState)( this ), SAGE_DOCK_PROCESS_DOCK, SAGE_DOCK_MOVE_TO_EXIT );
	defineState( SAGE_DOCK_PROCESS_DOCK,				newInstance(SageAIDockProcessDockState)( this ), SAGE_DOCK_MOVE_TO_EXIT, SAGE_DOCK_MOVE_TO_EXIT );
	defineState( SAGE_DOCK_MOVE_TO_EXIT,				newInstance(SageAIDockMoveToExitState)( this ), SAGE_DOCK_MOVE_TO_RALLY, EXIT_MACHINE_WITH_FAILURE );
	defineState( SAGE_DOCK_MOVE_TO_RALLY,				newInstance(SageAIDockMoveToRallyState)( this ), EXIT_MACHINE_WITH_SUCCESS, EXIT_MACHINE_WITH_FAILURE );

	m_approachPosition = -1;
}

SageAIDockMachine::~SageAIDockMachine()
{
}

//-----------------------------------------------------------------------------
void SageAIDockMachine::halt()
{
	Object *goalObject = getGoalObject();

	// sanity
	if( goalObject != nullptr )
	{
		// get dock update interface
		DockUpdateInterface *dock = goalObject->getDockUpdateInterface();

		// We need to say goodbye, or we will leave our spot taken forever.
		if( dock != nullptr )
			dock->cancelDock( getOwner() );
	}

	SageStateMachine::halt();
}


// ------------------------------------------------------------------------------------------------
/** CRC */
// ------------------------------------------------------------------------------------------------
void SageAIDockMachine::crc( Xfer *xfer )
{
	StateMachine::crc(xfer);
}

// ------------------------------------------------------------------------------------------------
/** Xfer Method */
// ------------------------------------------------------------------------------------------------
void SageAIDockMachine::xfer( Xfer *xfer )
{
	XferVersion cv = 1;
	XferVersion v = cv;
	xfer->xferVersion( &v, cv );

	StateMachine::xfer(xfer);
	xfer->xferInt(&m_approachPosition);
}

// ------------------------------------------------------------------------------------------------
/** Load post process */
// ------------------------------------------------------------------------------------------------
void SageAIDockMachine::loadPostProcess()
{
	StateMachine::loadPostProcess();
}

// State transition conditions ----------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
/* static */ Bool SageAIDockMachine::ableToAdvance( State *thisState, void* userData )
{
	Object *goalObject = thisState->getMachineGoalObject();
	SageAIDockMachine *myMachine = (SageAIDockMachine *)thisState->getMachine();

	if( goalObject == nullptr )
		return FALSE;

	DockUpdateInterface *dock = goalObject->getDockUpdateInterface();

	// if we have nothing to dock with, fail
	if( dock == nullptr )
		return FALSE;

	// if the dock says we can advance, then sidetrack to the scoot forward state
	if( dock->isClearToAdvance( thisState->getMachineOwner(), myMachine->m_approachPosition ) )
		return TRUE;

	// continue to wait
	return FALSE;
}


//----------------------------------------------------------------------------------------------
//----------------------------------------------------------------------------------------------
//----------------------------------------------------------------------------------------------

// ------------------------------------------------------------------------------------------------
/** Xfer Method */
// ------------------------------------------------------------------------------------------------
void SageAIDockApproachState::xfer( Xfer *xfer )
{
  // version
  XferVersion currentVersion = 2;
  XferVersion version = currentVersion;
  xfer->xferVersion( &version, currentVersion );

	if (version>=2) {
		SageAIInternalMoveToState::xfer(xfer);
	}

}

//----------------------------------------------------------------------------------------------
/**
 * Approach our waiting spot next to the dock.
 */
StateReturnType SageAIDockApproachState::onEnter()
{
	Object *goalObject = getMachineGoalObject();

	// sanity
	if( goalObject == nullptr )
		return STATE_FAILURE;

	// get dock update interface
	DockUpdateInterface *dock = goalObject->getDockUpdateInterface();

	// if we have nothing to dock with, fail
	if (dock == nullptr)
		return STATE_FAILURE;

	// fail if the dock is closed
	if( dock->isDockOpen() == FALSE )
	{
		dock->cancelDock( getMachineOwner() );
		return STATE_FAILURE;
	}

	// get a good place to wait from the dock
	Bool reserved = dock->reserveApproachPosition( getMachineOwner(), &m_goalPosition, &(( (SageAIDockMachine*)getMachine() )->m_approachPosition) );
	if( reserved == FALSE )
	{
		// dock is full
		return STATE_FAILURE;
	}

	AIUpdateInterface *ai = getMachineOwner()->getAIUpdateInterface();
	if (ai) {
		ai->ignoreObstacle( nullptr );
	}
	// this behavior is an extension of basic MoveTo
	return SageAIInternalMoveToState::onEnter();
}

//----------------------------------------------------------------------------------------------
StateReturnType SageAIDockApproachState::update()
{
	Object *goalObject = getMachineGoalObject();

	// if we have nothing to dock with, fail
	if (goalObject == nullptr)
		return STATE_FAILURE;

	// this behavior is an extension of basic MoveTo
	return SageAIInternalMoveToState::update();
}

//----------------------------------------------------------------------------------------------
void SageAIDockApproachState::onExit( StateExitType status )
{
	Object *goalObject = getMachineGoalObject();

	DockUpdateInterface *dock = nullptr;
	if( goalObject )
		dock = goalObject->getDockUpdateInterface();

	// tell the dock we have approached
	if (dock)
	{
		// if we were interrupted, let the dock know we're not coming
		if (status == EXIT_RESET || dock->isDockOpen() == FALSE)
			dock->cancelDock( getMachineOwner() );
		else
			dock->onApproachReached( getMachineOwner() );
	}

	// this behavior is an extension of basic MoveTo
	SageAIInternalMoveToState::onExit( status );
}

//----------------------------------------------------------------------------------------------
//----------------------------------------------------------------------------------------------
//----------------------------------------------------------------------------------------------
//----------------------------------------------------------------------------------------------
/**
 * We have approached, now wait at our queue position until the dock says we can enter.
 */
StateReturnType SageAIDockWaitForClearanceState::onEnter()
{
	m_enterFrame = TheGameLogic->getFrame();
	return STATE_CONTINUE;
}

/**
 * We have approached, now wait at our queue position until the dock says we can enter.
 * @todo What if we are pushed off of our queue spot? We need to move back on... (MSB)
 */
StateReturnType SageAIDockWaitForClearanceState::update()
{
	Object *goalObject = getMachineGoalObject();

	if( goalObject == nullptr )
		return STATE_FAILURE;

	DockUpdateInterface *dock = goalObject->getDockUpdateInterface();

	// if we have nothing to dock with, fail
	if (dock == nullptr)
		return STATE_FAILURE;

	// fail if the dock is closed
	if( dock->isDockOpen() == FALSE )
	{
		dock->cancelDock( getMachineOwner() );
		return STATE_FAILURE;
	}

	// if the dock says we can enter, our wait is over
	if (dock->isClearToEnter( getMachineOwner() ))
		return STATE_SUCCESS;

	if (m_enterFrame + 30*LOGICFRAMES_PER_SECOND < TheGameLogic->getFrame()) {
		return STATE_FAILURE;
	}
	// continue to wait
	return STATE_CONTINUE;
}

//----------------------------------------------------------------------------------------------
void SageAIDockWaitForClearanceState::onExit( StateExitType status )
{
	Object *goalObject = getMachineGoalObject();

	DockUpdateInterface *dock = nullptr;
	if( goalObject )
		dock = goalObject->getDockUpdateInterface();

	// if we were interrupted, let the dock know we're not coming
	if (dock && (dock->isDockOpen() == FALSE || status == EXIT_RESET))
		dock->cancelDock( getMachineOwner() );
}

//----------------------------------------------------------------------------------------------
void SageAIDockWaitForClearanceState::xfer(Xfer *xfer )
{
	XferVersion cv = 2;
	XferVersion v = cv;
	xfer->xferVersion( &v, cv );
	if (v >= 2) {
		xfer->xferUnsignedInt(&m_enterFrame);
	} else {
		m_enterFrame = TheGameLogic->getFrame();
	}
}
//----------------------------------------------------------------------------------------------
//----------------------------------------------------------------------------------------------
//----------------------------------------------------------------------------------------------

//----------------------------------------------------------------------------------------------
/**
 * Advance to our next waiting spot next to the dock.
 */
StateReturnType SageAIDockAdvancePositionState::onEnter()
{
	Object *goalObject = getMachineGoalObject();

	// sanity
	if( goalObject == nullptr )
		return STATE_FAILURE;

	// get dock update interface
	DockUpdateInterface *dock = goalObject->getDockUpdateInterface();

	// if we have nothing to dock with, fail
	if (dock == nullptr)
		return STATE_FAILURE;

	// fail if the dock is closed
	if( dock->isDockOpen() == FALSE )
	{
		dock->cancelDock( getMachineOwner() );
		return STATE_FAILURE;
	}

	// get a good place to wait from the dock
	Bool reserved = dock->advanceApproachPosition( getMachineOwner(), &m_goalPosition, &(( (SageAIDockMachine*)getMachine() )->m_approachPosition) );
	if( reserved == FALSE )
	{
		// dock is full
		return STATE_FAILURE;
	}

	AIUpdateInterface *ai = getMachineOwner()->getAIUpdateInterface();
	if (ai) {
		ai->ignoreObstacle( nullptr );
	}
	// this behavior is an extension of basic MoveTo
	return SageAIInternalMoveToState::onEnter();
}

//----------------------------------------------------------------------------------------------
StateReturnType SageAIDockAdvancePositionState::update()
{
	Object *goalObject = getMachineGoalObject();

	// if we have nothing to dock with, fail
	if (goalObject == nullptr)
		return STATE_FAILURE;

	// this behavior is an extension of basic MoveTo
	return SageAIInternalMoveToState::update();
}

//----------------------------------------------------------------------------------------------
void SageAIDockAdvancePositionState::onExit( StateExitType status )
{
	Object *goalObject = getMachineGoalObject();

	DockUpdateInterface *dock = nullptr;
	if( goalObject )
		dock = goalObject->getDockUpdateInterface();

	// tell the dock we have approached
	if (dock)
	{
		// if we were interrupted, let the dock know we're not coming
		if (status == EXIT_RESET || dock->isDockOpen() == FALSE)
			dock->cancelDock( getMachineOwner() );
		else
			dock->onApproachReached( getMachineOwner() );
	}

	// this behavior is an extension of basic MoveTo
	SageAIInternalMoveToState::onExit( status );
}

//----------------------------------------------------------------------------------------------
//----------------------------------------------------------------------------------------------
//----------------------------------------------------------------------------------------------

//----------------------------------------------------------------------------------------------
/**
 * Move to the dock's entry position.
 */
StateReturnType SageAIDockMoveToEntryState::onEnter()
{
	Object *goalObject = getMachineGoalObject();

  DockUpdateInterface *dock = nullptr;
	if( goalObject )
		dock = goalObject->getDockUpdateInterface();

	// if we have nothing to dock with, fail
	if (dock == nullptr)
		return STATE_FAILURE;

	// fail if the dock is closed
	if( dock->isDockOpen() == FALSE )
	{
		dock->cancelDock( getMachineOwner() );
		return STATE_FAILURE;
	}

	AIUpdateInterface *ai = getMachineOwner()->getAIUpdateInterface();
	if( ai  &&  ( dock->isAllowPassthroughType() || GameLogicExtension::current().ignoresDockItself() ) )
	{
		ai->ignoreObstacle( getMachineGoalObject() );
	}

	// get the enter position and set as our goal position
	dock->getEnterPosition( getMachineOwner(), &m_goalPosition );

	( (SageAIDockMachine*)getMachine() )->m_approachPosition = -1;

	// this behavior is an extension of basic MoveTo
	return SageAIInternalMoveToState::onEnter();
}

//----------------------------------------------------------------------------------------------
StateReturnType SageAIDockMoveToEntryState::update()
{
	// if we have nothing to dock with, fail
	if (getMachineGoalObject() == nullptr)
		return STATE_FAILURE;

	// this behavior is an extension of basic MoveTo
	return SageAIInternalMoveToState::update();
}

//----------------------------------------------------------------------------------------------
void SageAIDockMoveToEntryState::onExit( StateExitType status )
{
	Object *goalObject = getMachineGoalObject();

	DockUpdateInterface *dock = nullptr;
	if( goalObject )
		dock = goalObject->getDockUpdateInterface();

	if (dock)
	{
		if (dock->isDockOpen() == FALSE || status == EXIT_RESET)
		{
			// if we were interrupted, let the dock know we're not coming
			dock->cancelDock( getMachineOwner() );
		}
		else
		{
			// tell the dock we are at the entrance
			dock->onEnterReached( getMachineOwner() );
		}
	}

	// this behavior is an extension of basic MoveTo
	SageAIInternalMoveToState::onExit( status );
}

//----------------------------------------------------------------------------------------------
//----------------------------------------------------------------------------------------------
//----------------------------------------------------------------------------------------------

//----------------------------------------------------------------------------------------------
/**
 * Move to the dock's docking position.
 */
StateReturnType SageAIDockMoveToDockState::onEnter()
{
	Object *goalObject = getMachineGoalObject();

	DockUpdateInterface *dock = nullptr;
	if( goalObject )
		dock = goalObject->getDockUpdateInterface();

	// if we have nothing to dock with, fail
	if (dock == nullptr)
		return STATE_FAILURE;

	// fail if the dock is closed
	if( dock->isDockOpen() == FALSE )
	{
		dock->cancelDock( getMachineOwner() );
		return STATE_FAILURE;
	}

	// get the docking position
	dock->getDockPosition( getMachineOwner(), &m_goalPosition );

	AIUpdateInterface *ai = getMachineOwner()->getAIUpdateInterface();
	if( ai  &&  dock->isAllowPassthroughType() )
	{
		ai->ignoreObstacle( getMachineGoalObject() );
		setAdjustsDestination(false);
	}
	else if( ai  &&  GameLogicExtension::current().ignoresDockItself() )
	{
		ai->ignoreObstacle( getMachineGoalObject() );
	}

	// since we are moving inside the dock, disallow interruptions
	getMachine()->lock("SageAIDockMoveToDockState::onEnter");

	if( ai && getMachineGoalObject() && GameLogicExtension::current().drivesOnInDock( getMachineGoalObject() ) )
		ai->friend_forgetPathTime();

	// this behavior is an extension of basic MoveTo
	return SageAIInternalMoveToState::onEnter();
}

//----------------------------------------------------------------------------------------------
StateReturnType SageAIDockMoveToDockState::update()
{
	Object *goalObject = getMachineGoalObject();

	// if we have nothing to dock with, fail
	if (goalObject == nullptr)
		return STATE_FAILURE;

	DockUpdateInterface *dock = goalObject->getDockUpdateInterface();
	if( dock->isDockOpen() == FALSE )
		return STATE_FAILURE;

	// this behavior is an extension of basic MoveTo
	return SageAIInternalMoveToState::update();
}

//----------------------------------------------------------------------------------------------
void SageAIDockMoveToDockState::onExit( StateExitType status )
{
	Object *goalObject = getMachineGoalObject();

	DockUpdateInterface *dock = nullptr;
	if( goalObject )
		dock = goalObject->getDockUpdateInterface();

	// tell the dock we are at the docking point
	if (dock)
	{

		// if we were interrupted, let the dock know we're not coming
		if (status == EXIT_RESET || dock->isDockOpen() == FALSE )
			dock->cancelDock( getMachineOwner() );
		else
			dock->onDockReached( getMachineOwner() );

	}

	if (AIUpdateInterface *ai = GameLogicExtension::current().dockBlocksAgain() ? getMachineOwner()->getAIUpdateInterface() : nullptr)
		ai->ignoreObstacle( nullptr );

	// unlock the machine
	getMachine()->unlock();

	// this behavior is an extension of basic MoveTo
	SageAIInternalMoveToState::onExit( status );
}

//----------------------------------------------------------------------------------------------
//----------------------------------------------------------------------------------------------
SageAIDockProcessDockState::SageAIDockProcessDockState( StateMachine *machine ) : State( machine, "SageAIDockProcessDockState" )
{
	m_nextDockActionFrame = 0;
}

//----------------------------------------------------------------------------------------------
//----------------------------------------------------------------------------------------------
void SageAIDockProcessDockState::setNextDockActionFrame()
{
	// If we have a SupplyTruck Interface, then we will ask for our specific delay time
	SupplyTruckAIInterface *supplyTruck = getMachineOwner()->getAI()->getSupplyTruckAIInterface();
	if( supplyTruck )
	{
		m_nextDockActionFrame = TheGameLogic->getFrame() + supplyTruck->getActionDelayForDock( getMachineGoalObject() );
		return;
	}

	// The default is that it is simply okay to Action right away
	m_nextDockActionFrame = TheGameLogic->getFrame();
}

//----------------------------------------------------------------------------------------------
//----------------------------------------------------------------------------------------------
StateReturnType SageAIDockProcessDockState::onEnter()
{
	Object *goalObject = getMachineGoalObject();

	DockUpdateInterface *dock = nullptr;
	if( goalObject )
		dock = goalObject->getDockUpdateInterface();

	// if we have nothing to dock with, fail
	if (dock == nullptr)
		return STATE_FAILURE;

	setNextDockActionFrame();

	return STATE_CONTINUE;
}

//----------------------------------------------------------------------------------------------
//----------------------------------------------------------------------------------------------
/**
 * We are now docked. Invoke the dock's action() method until it returns false.
 */
StateReturnType SageAIDockProcessDockState::update()
{
	Object *goalObject = getMachineGoalObject();

	DockUpdateInterface *dock = nullptr;
	if( goalObject )
		dock = goalObject->getDockUpdateInterface();

	// if we have nothing to dock with, fail
	if (dock == nullptr)
		return STATE_FAILURE;

	// Some dockers can have a delay built in
	if( TheGameLogic->getFrame() < m_nextDockActionFrame )
		return STATE_CONTINUE;
	setNextDockActionFrame();

	Object *drone = findMyDrone();

	// invoke the dock's action until it tells us it is done or the dock becomes closed
	if( dock->isDockOpen() == false || dock->action( getMachineOwner(), drone ) == false )
		return STATE_SUCCESS;

	return STATE_CONTINUE;
}

//----------------------------------------------------------------------------------------------
namespace
{
struct DroneInfo
{
	Object *owner;
	Object *drone;
	Bool found;
};

void findDrone( Object *obj, void *droneInfo )
{
	DroneInfo *dInfo = (DroneInfo*)droneInfo;

	if( !dInfo->found )
	{
		if( obj->isKindOf( KINDOF_DRONE ) && obj->getProducerID() == dInfo->owner->getID() )
		{
			dInfo->found = TRUE;
			dInfo->drone = obj;
		}
	}
}
}

//----------------------------------------------------------------------------------------------
Object* SageAIDockProcessDockState::findMyDrone()
{
	//First do the fast cached check.
	Object *drone = TheGameLogic->findObjectByID( m_droneID );
	if( drone )
	{
		return drone;
	}

	//Nope... look for a drone (perhaps we just finished building one after docking?)
	Object *self = getMachineOwner();
	Player *player = self->getControllingPlayer();
	DroneInfo dInfo;
	dInfo.found = FALSE;
	dInfo.drone = nullptr;
	dInfo.owner = self;

	//Iterate the objects in search for a drone with a producer ID of me.
	if( player )
	{
		player->iterateObjects( findDrone, &dInfo );
	}

	//If we found a drone, store it's ID as cached.
	if( dInfo.drone )
	{
		m_droneID = dInfo.drone->getID();
	}
	return dInfo.drone;
}

//----------------------------------------------------------------------------------------------
void SageAIDockProcessDockState::onExit( StateExitType status )
{
	// unlock the machine
	getMachine()->unlock();
}

//----------------------------------------------------------------------------------------------
//----------------------------------------------------------------------------------------------
//----------------------------------------------------------------------------------------------

//----------------------------------------------------------------------------------------------
/**
 * Move to the dock's exit position.
 */
StateReturnType SageAIDockMoveToExitState::onEnter()
{
	Object *goalObject = getMachineGoalObject();

	DockUpdateInterface *dock = nullptr;
	if( goalObject )
		dock = goalObject->getDockUpdateInterface();

	// if we have nothing to dock with, fail
	if (dock == nullptr)
		return STATE_FAILURE;

	// get the exit position
	dock->getExitPosition( getMachineOwner(), &m_goalPosition );

	AIUpdateInterface *ai = getMachineOwner()->getAIUpdateInterface();
	if( ai  &&  dock->isAllowPassthroughType() )
	{
		ai->ignoreObstacle( getMachineGoalObject() );
		setAdjustsDestination(false);
	}
	else if( ai  &&  GameLogicExtension::current().ignoresDockItself() )
	{
		ai->ignoreObstacle( getMachineGoalObject() );
	}

	// this behavior is an extension of basic MoveTo
	return SageAIInternalMoveToState::onEnter();
}

//----------------------------------------------------------------------------------------------
StateReturnType SageAIDockMoveToExitState::update()
{
	// if we have nothing to dock with, fail
	if (getMachineGoalObject() == nullptr)
		return STATE_FAILURE;

	// this behavior is an extension of basic MoveTo
	return SageAIInternalMoveToState::update();
}

//----------------------------------------------------------------------------------------------
void SageAIDockMoveToExitState::onExit( StateExitType status )
{
	Object *goalObject = getMachineGoalObject();

	DockUpdateInterface *dock = nullptr;
	if( goalObject )
		dock = goalObject->getDockUpdateInterface();

	// tell the dock we have exited
	if (dock)
		dock->onExitReached( getMachineOwner() );

	if (AIUpdateInterface *ai = GameLogicExtension::current().dockBlocksAgain() ? getMachineOwner()->getAIUpdateInterface() : nullptr)
		ai->ignoreObstacle( nullptr );

	// unlock the machine
	getMachine()->unlock();

	// this behavior is an extension of basic MoveTo
	SageAIInternalMoveToState::onExit( status );
}

//----------------------------------------------------------------------------------------------
//----------------------------------------------------------------------------------------------
//----------------------------------------------------------------------------------------------

//----------------------------------------------------------------------------------------------
/**
 * Move to the dock's rally position, if he wants me to.
 */
StateReturnType SageAIDockMoveToRallyState::onEnter()
{
	Object *goalObject = getMachineGoalObject();

  DockUpdateInterface *dock = nullptr;
	if( goalObject )
		dock = goalObject->getDockUpdateInterface();

	// if we have nothing to dock with, fail
	if (dock == nullptr)
		return STATE_FAILURE;

	// if they don't have anywhere to send us, then we are good
	if( ! dock->isRallyPointAfterDockType() ||															//Chooses not to
		goalObject->getObjectExitInterface() == nullptr ||										//or can't
		goalObject->getObjectExitInterface()->getRallyPoint() == nullptr	//or can't right now.
		)
	{
		return STATE_SUCCESS; // Success in an Enter is like success in an update.  We're all fine here
	}

	// get the rally point and set as our goal position
	m_goalPosition = *goalObject->getObjectExitInterface()->getRallyPoint();

	// this behavior is an extension of basic MoveTo
	return SageAIInternalMoveToState::onEnter();
}

//----------------------------------------------------------------------------------------------
StateReturnType SageAIDockMoveToRallyState::update()
{
	// This state is fine with the loss of the goal object after the move starts

	// this behavior is an extension of basic MoveTo
	return SageAIInternalMoveToState::update();
}

//----------------------------------------------------------------------------------------------
void SageAIDockMoveToRallyState::onExit( StateExitType status )
{
	// This state is fine with the loss of the goal object after the move starts

	// this behavior is an extension of basic MoveTo
	SageAIInternalMoveToState::onExit( status );
}


