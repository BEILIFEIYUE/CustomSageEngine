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

// SageAIDock.h -- the machine inside SageAIDockState, and its states (from Generals' AIDock.h; the addresses: Red Alert 3 1.12)

#pragma once

#include "Common/GameMemory.h"
#include "GameLogic/SageAIStates.h"

/**
 * The states of the Docking state machine.
 */
enum
{
	SAGE_DOCK_APPROACH,									///< given a queue pos, move to it
	SAGE_DOCK_WAIT_FOR_CLEARANCE,				///< wait for dock to give us enter clearance
	SAGE_DOCK_ADVANCE_POSITION,					///< Advance in approach position as line moves forward
	SAGE_DOCK_MOVE_TO_ENTRY,						///< move to the dock entrance
	SAGE_DOCK_MOVE_TO_DOCK,							///< move to the actual dock position
	SAGE_DOCK_PROCESS_DOCK,							///< invoke the dock's action until it is done
	SAGE_DOCK_MOVE_TO_EXIT,							///< move to the dock exit, can exit the dock machine
	SAGE_DOCK_MOVE_TO_RALLY						  ///< Move to rally if desired, exit the dock machine no matter what
};

//-----------------------------------------------------------------------------------------------------------
/**
 * The docking state machine.
 */
/// AIDockMachine (8148D0, vtable C51F00): 0 -> 1, 1 -> 3, 2 -> 1, 3 -> 4 / 7, 4 AIFaceState -> 5 / 7, 5 -> 6 / 7, 6 -> 7, 7 -> out; no rally state
class SageAIDockMachine : public SageStateMachine
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( SageAIDockMachine, "SageAIDockMachinePool" );

public:
	/**
	 * The implementation of this constructor defines the states
	 * used by this machine.
	 */
	SageAIDockMachine( Object *owner );

	static Bool ableToAdvance( State *thisState, void* userData ); // Condition for scooting forward in line while waiting
	virtual void halt() override; ///< Stops the state machine & disables it in preparation for deleting it.

	Int m_approachPosition;	///< The Approach Position I am holding, to make scoot forward checks quicker.

protected:
	// snapshot interface
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;

};

// Please do not use these states in some other machine.  I know that wouldn't even make sense, but they
// cast their getMachine to an AIDock machine to store stuff across states so you'd crash.
//-----------------------------------------------------------------------------------------------------------
/// 0 (vtable C58390: enter 821370, update 814AB0, cleanup 814B70)
class SageAIDockApproachState : public SageAIInternalMoveToState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(SageAIDockApproachState, "SageAIDockApproachState")
public:
	SageAIDockApproachState( StateMachine *machine ) : SageAIInternalMoveToState( machine, "SageAIDockApproachState" ) { }
	virtual StateReturnType onEnter() override;
	virtual void onExit( StateExitType status ) override;
	virtual StateReturnType update() override;
protected:
	// snapshot interface STUBBED.
	virtual void crc( Xfer *xfer ) override {};
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override {};
};
EMPTY_DTOR(SageAIDockApproachState)

//-----------------------------------------------------------------------------------------------------------
/// 1 (vtable C51F60: enter 7EF780, update 7F7B60, cleanup 7F7CE0; no 30 seconds' limit there)
class SageAIDockWaitForClearanceState : public State
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(SageAIDockWaitForClearanceState, "SageAIDockWaitForClearanceState")
public:
	SageAIDockWaitForClearanceState( StateMachine *machine ) : State( machine, "SageAIDockWaitForClearanceState" ), m_enterFrame(0) { }
	virtual StateReturnType onEnter() override;
	virtual StateReturnType update() override;
	virtual void onExit( StateExitType status ) override;
protected:
	UnsignedInt m_enterFrame;
protected:
	// snapshot interface STUBBED.
	virtual void crc( Xfer *xfer ) override {};
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override {};
};
EMPTY_DTOR(SageAIDockWaitForClearanceState)

//-----------------------------------------------------------------------------------------------------------
/// 2 (vtable C583F8: enter 821420, update 814C00, cleanup 814B70)
class SageAIDockAdvancePositionState : public SageAIInternalMoveToState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(SageAIDockAdvancePositionState, "SageAIDockAdvancePositionState")
public:
	SageAIDockAdvancePositionState( StateMachine *machine ) : SageAIInternalMoveToState( machine, "SageAIDockApproachState" ) { }
	virtual StateReturnType onEnter() override;
	virtual void onExit( StateExitType status ) override;
	virtual StateReturnType update() override;
};
EMPTY_DTOR(SageAIDockAdvancePositionState)

//-----------------------------------------------------------------------------------------------------------
/// 3 (vtable C58450: enter 8214C0, update 814C30, cleanup 814C80)
class SageAIDockMoveToEntryState : public SageAIInternalMoveToState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(SageAIDockMoveToEntryState, "SageAIDockMoveToEntryState")
public:
	SageAIDockMoveToEntryState( StateMachine *machine ) : SageAIInternalMoveToState( machine, "SageAIDockMoveToEntryState" ) { }
	virtual StateReturnType onEnter() override;
	virtual void onExit( StateExitType status ) override;
	virtual StateReturnType update() override;
};
EMPTY_DTOR(SageAIDockMoveToEntryState)

//-----------------------------------------------------------------------------------------------------------
/// 5 (vtable C584A8: enter 821570, update 814D10, cleanup 814D80)
class SageAIDockMoveToDockState : public SageAIInternalMoveToState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(SageAIDockMoveToDockState, "SageAIDockMoveToDockState")
public:
	SageAIDockMoveToDockState( StateMachine *machine ) : SageAIInternalMoveToState( machine, "SageAIDockMoveToDockState" ) { }
	virtual StateReturnType onEnter() override;
	virtual void onExit( StateExitType status ) override;
	virtual StateReturnType update() override;
};
EMPTY_DTOR(SageAIDockMoveToDockState)

//-----------------------------------------------------------------------------------------------------------
/// Generals' last one: not in 8148D0
class SageAIDockMoveToRallyState : public SageAIInternalMoveToState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(SageAIDockMoveToRallyState, "SageAIDockMoveToRallyState")
public:
	SageAIDockMoveToRallyState( StateMachine *machine ) : SageAIInternalMoveToState( machine, "SageAIDockMoveToRallyState" ) { }
	virtual StateReturnType onEnter() override;
	virtual void onExit( StateExitType status ) override;
	virtual StateReturnType update() override;
};
EMPTY_DTOR(SageAIDockMoveToRallyState)

//-----------------------------------------------------------------------------------------------------------
/// 6 (vtable C51FD0: enter 7F7D40, update 8276E0, cleanup 7EF890)
class SageAIDockProcessDockState : public State
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(SageAIDockProcessDockState, "SageAIDockProcessDockState")
public:
	SageAIDockProcessDockState( StateMachine *machine );
	virtual StateReturnType onEnter() override;
	virtual void onExit( StateExitType status ) override;
	virtual StateReturnType update() override;

	void setNextDockActionFrame();//This puts a delay between callings of Action to tweak the speed of docking.
	UnsignedInt m_nextDockActionFrame;// In the unlikely event of saving a game in the middle of docking, you may
	// complete a Action a few frames sooner than you would have: It does not need to be saved.
	Object* findMyDrone();

protected:
	// snapshot interface STUBBED.
	virtual void crc( Xfer *xfer ) override {};
	virtual void xfer( Xfer *xfer ) override {XferVersion cv = 1;	XferVersion v = cv; xfer->xferVersion( &v, cv );}
	virtual void loadPostProcess() override {};

private:
	ObjectID m_droneID;			///< If I have a drone, the drone will get repaired too.

};
EMPTY_DTOR(SageAIDockProcessDockState)

//-----------------------------------------------------------------------------------------------------------
/// 7 (vtable C58500: enter 821700, update 814E40, cleanup 814E90)
class SageAIDockMoveToExitState : public SageAIInternalMoveToState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(SageAIDockMoveToExitState, "SageAIDockMoveToExitState")
public:
	SageAIDockMoveToExitState( StateMachine *machine ) : SageAIInternalMoveToState( machine, "SageAIDockMoveToExitState" ) { }
	virtual StateReturnType onEnter() override;
	virtual void onExit( StateExitType status ) override;
	virtual StateReturnType update() override;
};
EMPTY_DTOR(SageAIDockMoveToExitState)

//-----------------------------------------------------------------------------------------------------------
