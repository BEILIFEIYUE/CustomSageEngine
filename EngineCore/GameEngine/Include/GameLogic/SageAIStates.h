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

// SageAIStates.h -- the root AI machine and the plain AI states of the later SAGE games (Red Alert 3, Uprising, Command &
// Conquer 3, Kane's Wrath, Tiberian Twilight). None of them derives from Generals' AI states (AIStateMachine.h): those run
// Zero Hour. The state machines of the tables (SageFsm.h, RA3FsmTable.cpp) make these for their rows without a class of
// their own, and Red Alert 3's jet, turret and move states are built on them.
//
// Red Alert 3 1.12 has the same classes in its mode 0 machine (AIStateMachine, 816990); the addresses are its. Where ours
// still does something else, SageAIStates.cpp says so at the function.
// The machines inside the dock and the guards: SageAIDock.h, SageAIGuard.h, SageAIGuardRetaliate.h, SageAITNGuard.h.

#pragma once

#include "Common/AudioHandleSpecialValues.h"
#include "GameLogic/AIStateMachine.h"
#include "GameLogic/SageStateMachine.h"

/// Red Alert 3 and Uprising: these states as 1.12 has them where it is not Generals' (each at its place, with the address).
/// CSE_RA3_AISTATE_ZH_OLD=1, or Command & Conquer 3's games (their 1.9 not read yet): Generals' way, as before
Bool sageAIStates112();
/// (so) and its moves as RA3AIStates.cpp has them. CSE_RA3_PLAIN_STATES_OLD=1: as SageAIStates.cpp has, as before
Bool plainStates112();
/// (so) and its 15 AIEnterState. CSE_RA3_PLAIN_ENTER_OLD=1: Zero Hour's
Bool plainEnter112();

class SageAIAttackState;
class SageAttackStateMachine;
class SageAIGuardMachine;
class SageAIGuardRetaliateMachine;
class SageAITNGuardMachine;

/// the conditions of an attack's states (SageAIStates.cpp)
extern Bool sageOutOfWeaponRangeObject( State *thisState, void *userData );
extern Bool sageOutOfWeaponRangePosition( State *thisState, void *userData );
extern Bool sageWantToSquishTarget( State *thisState, void *userData );
extern Bool sageCannotPossiblyAttackObject( State *thisState, void *userData );

//-----------------------------------------------------------------------------------------------------------
/// the root machine of a SAGE game's AI module: what runs it (Red Alert 3 1.12: vtable C528E0's update 8233E0, reset 823630,
/// setState 823680, clear 8235C0). SageMachine (SageFsm.h), RA3StateMachine and the jets' machines are this
class SageAIStateMachine : public SageKernelMachine< AIStateMachine >
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( SageAIStateMachine, "SageAIStateMachine" );

public:
	/// with the states of AIStateType (SageFsm::makeGenerals), under the numbers numberOf gives (nullptr: AIStateType's own)
	SageAIStateMachine( Object *owner, AsciiString name, StateID (*numberOf)( StateID aiStateType ) );

	virtual void clear() override;
	virtual StateReturnType resetToDefaultState() override;
	virtual StateReturnType setState( StateID newStateID ) override;
	virtual StateReturnType setTemporaryState( StateID newStateID, Int frameLimitCoount ) override;
	virtual StateReturnType updateStateMachine() override;

protected:
	/// no states: the machine defines its own (SageMachine, from its game's table)
	SageAIStateMachine( Object *owner, AsciiString name );
};

//-----------------------------------------------------------------------------------------------------------
/// Mode 0's 0 AIIdleState (vtable C52940: enter 7F0400, update 830470), also inside RA3UnitIdleState, the parked and the gap rows
class SageAIIdleState : public State
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(SageAIIdleState, "SageAIIdleState")
private:

	UnsignedShort m_initialSleepOffset;
	Bool m_shouldLookForTargets;
	Bool m_inited;
	Bool m_noEnterDraw;		///< CustomSageEngine (rules 4): no random offset drawn on enter (Red Alert 3's native idle)

	void doInitIdleState();

public:
	enum AIIdleTargetingType
	{
		LOOK_FOR_TARGETS,
		DO_NOT_LOOK_FOR_TARGETS
	};
	virtual Bool isIdle() const override { return true; }
	SageAIIdleState( StateMachine *machine, AIIdleTargetingType shouldLookForTargets);
	/// CustomSageEngine (rules 4): enter without drawing the look's random initial offset (Red Alert 3's idle enter 7EEE50 draws
	/// nothing; RA3UnitIdleState)
	void setNoEnterDraw( Bool on ) { m_noEnterDraw = on; }
	void setLookForTargets( Bool on ) { m_shouldLookForTargets = on; }
	virtual StateReturnType onEnter() override;
	virtual StateReturnType update() override;

protected:
	// snapshot interface
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;
};
EMPTY_DTOR(SageAIIdleState)

//-----------------------------------------------------------------------------------------------------------
/// AIInternalMoveToState (vtable C53BC0: enter 817C90, update 8084B0 -> 7F8FF0, cleanup 808370, compute path 7F0460)
class SageAIInternalMoveToState : public State
{
	MEMORY_POOL_GLUE_ABC(SageAIInternalMoveToState)
public:
	SageAIInternalMoveToState( StateMachine *machine, AsciiString name ) : State( machine, name )
	{
		m_goalPosition.zero();
		m_pathGoalPosition.zero();
		m_pathTimestamp = 0;
		m_blockedRepathTimestamp = 0;
		m_adjustDestinations = true;
		m_goalLayer = LAYER_INVALID;
		m_ambientPlayingHandle = AHSV_Error;
		m_waitingForPath = false;
		m_tryOneMoreRepath = false;
		m_hasPathGoal = FALSE;
		m_turning = FALSE;
		m_turnAngle = 0.0f;
	}

	virtual StateReturnType onEnter() override;
	virtual void onExit( StateExitType status ) override;
	virtual StateReturnType update() override;

protected:

	void setAdjustsDestination(Bool b) { m_adjustDestinations = b; }
	Bool getAdjustsDestination() const;

	void setGoalPos(const Coord3D* pos) { m_goalPosition = *pos; }
	const Coord3D* getGoalPos() const { return &m_goalPosition; }

	virtual Bool computePath();												///< compute the path

	void forceRepath()
	{
		m_pathGoalPosition.x = m_pathGoalPosition.y = m_pathGoalPosition.z = -100.0f;
		m_pathTimestamp = -MIN_REPATH_TIME;
	}

private:
	void startMoveSound();

protected:
	// snapshot interface
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;

private:
	enum { MIN_REPATH_TIME = 10 };										///< minimum # of frames must elapse before re-pathing
protected:
	Coord3D							m_goalPosition;											///< the goal position to move to
	PathfindLayerEnum		m_goalLayer;										///< The layer we are moving towards.
	Coord3D				m_pathGoalPosition;									///< the position our current path leads to
private:
	AudioHandle		m_ambientPlayingHandle;							///< Audio handle for the looping sound that we may play.
	UnsignedInt		m_pathTimestamp;										///< time of last pathfind
	UnsignedInt		m_blockedRepathTimestamp;						///< time of last blocked pathfind
	Bool					m_adjustDestinations;								///< Adjust destinations to avoid stacking units on top of each other.  Normally true, but
																										//   occasionally false for things like car bombs.
protected:
	Bool					m_waitingForPath;										///< If we are waiting for a path.
	Bool					m_tryOneMoreRepath;									///< If true, after we complete movement do another compute path.

	// 1.12's (RA3AIStates.cpp)
	Bool m_hasPathGoal;		///< (+64) m_pathGoalPosition is a path's
	Bool m_turning;				///< (+79) there, and turning to m_turnAngle (+44)
	Real m_turnAngle;
	StateReturnType enter112();
	StateReturnType update112();
	StateReturnType arrival112();
	void exit112();
	Bool computePath112();
	Bool moveGoal112( Bool anyPlace );
	void startMoveSound112();
	void stopMoveSound112();
	void forgetPathTime112() { m_pathTimestamp = (UnsignedInt)-LOGICFRAMES_PER_SECOND; }
public:
	/// 7F2DD0 (vt+32) a temporary state that ran over it is over
	void temporaryStateOver() { m_waitingForPath = false; }
};
EMPTY_DTOR(SageAIInternalMoveToState)

//-----------------------------------------------------------------------------------------------------------
/// 42 AIBusyState (vtable C530E0: enter and update 8805C0, return 0)
class SageAIBusyState : public State
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(SageAIBusyState, "SageAIBusyState")
public:
	SageAIBusyState( StateMachine *machine ) : State( machine, "SageAIBusyState" ) { }
	virtual StateReturnType onEnter() override { return STATE_CONTINUE; }
	virtual void onExit( StateExitType status ) override { }
	virtual StateReturnType update() override { return STATE_CONTINUE; }
	virtual Bool isBusy() const override { return true; }
protected:
	// snapshot interface STUBBED.
	virtual void crc( Xfer *xfer ) override {};
	virtual void xfer( Xfer *xfer ) override {XferVersion cv = 1;	XferVersion v = cv; xfer->xferVersion( &v, cv );}
	virtual void loadPostProcess() override {};

};
EMPTY_DTOR(SageAIBusyState)

//-----------------------------------------------------------------------------------------------------------
/// 1 AIMoveToState (vtable C55A10: enter 817EC0, update 8089F0, cleanup 8089B0)
class SageAIMoveToState : public SageAIInternalMoveToState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(SageAIMoveToState, "SageAIMoveToState")
protected:
	Bool m_isMoveTo;
public:
	SageAIMoveToState( StateMachine *machine );
	virtual StateReturnType onEnter() override;
	virtual void onExit( StateExitType status ) override;
	virtual StateReturnType update() override;

	StateReturnType enterMove112();
	StateReturnType updateMove112();
	void exitMove112();
};
EMPTY_DTOR(SageAIMoveToState)

//-----------------------------------------------------------------------------------------------------------
/// 26 AIMoveOutOfTheWayState (vtable C55AE0: enter 818070, update 808CD0, cleanup 808CE0, compute path 7F05D0)
class SageAIMoveOutOfTheWayState : public SageAIInternalMoveToState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(SageAIMoveOutOfTheWayState, "SageAIMoveOutOfTheWayState")
public:
	SageAIMoveOutOfTheWayState( StateMachine *machine ) : SageAIInternalMoveToState( machine, "SageAIMoveOutOfTheWayState" ) { }
	virtual StateReturnType onEnter() override;
	virtual void onExit( StateExitType status ) override;
	virtual StateReturnType update() override;
protected:
	virtual Bool computePath() override;												///< compute the path

	StateReturnType enterAside112();
	void exitAside112();
};
EMPTY_DTOR(SageAIMoveOutOfTheWayState)

//-----------------------------------------------------------------------------------------------------------
/// 27 AIMoveAndTightenState (vtable C55B50: enter 8180F0, update 808D60, compute path 7A8B70)
class SageAIMoveAndTightenState : public SageAIInternalMoveToState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(SageAIMoveAndTightenState, "SageAIMoveAndTightenState")
public:
	SageAIMoveAndTightenState( StateMachine *machine ) : SageAIInternalMoveToState( machine, "SageAIMoveAndTightenState" )
	{
		m_checkForPath = false;
		m_okToRepathTimes = 0;
	}
	SageAIMoveAndTightenState( StateMachine *machine, const char *name ) : SageAIInternalMoveToState( machine, name )
	{
		m_checkForPath = false;
		m_okToRepathTimes = 0;
	}
	virtual StateReturnType onEnter() override;
	virtual StateReturnType update() override;
protected:
	virtual Bool computePath() override;												///< compute the path
	Int m_okToRepathTimes;
	Bool m_checkForPath;
protected:
	// snapshot interface
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;

	StateReturnType enterTighten112();
	StateReturnType updateTighten112();
};
EMPTY_DTOR(SageAIMoveAndTightenState)

//-----------------------------------------------------------------------------------------------------------
/// 40 AIMoveAwayFromRepulsorsState (vtable C55C30: enter 8181E0, update 808E00, cleanup 808E50, compute path 7F0860)
class SageAIMoveAwayFromRepulsorsState : public SageAIMoveAndTightenState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(SageAIMoveAwayFromRepulsorsState, "SageAIMoveAwayFromRepulsorsState")
public:
	SageAIMoveAwayFromRepulsorsState( StateMachine *machine ) : SageAIMoveAndTightenState( machine, "AIMoveAwayFromRepulsors" ) { }
	virtual StateReturnType onEnter() override;
	virtual StateReturnType update() override;
	virtual void onExit( StateExitType status ) override;
protected:
	virtual Bool computePath() override;												///< compute the path


	StateReturnType enterAway112();
	StateReturnType updateAway112();
	void exitAway112();
};
EMPTY_DTOR(SageAIMoveAwayFromRepulsorsState)

//-----------------------------------------------------------------------------------------------------------
/// 19 AIMoveAwayPanicState (vtable C55BC0: enter 818160, update 808E00, cleanup 808DA0, compute path 7F0860): away from the machine's goal object
class SageAIMoveAwayPanicState : public SageAIMoveAwayFromRepulsorsState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(SageAIMoveAwayPanicState, "SageAIMoveAwayPanicState")
public:
	SageAIMoveAwayPanicState( StateMachine *machine ) : SageAIMoveAwayFromRepulsorsState( machine ) { }
	virtual StateReturnType onEnter() override;
	virtual StateReturnType update() override { return updateAway112(); }
	virtual void onExit( StateExitType status ) override;
};
EMPTY_DTOR(SageAIMoveAwayPanicState)

//-----------------------------------------------------------------------------------------------------------
/// 20 AIFearState (vtable C55CA8: enter 834C30, update 808EA0, cleanup 809020): a cell farther from it, then it stands and looks at it for a while
class SageAIFearState : public SageAIMoveAwayFromRepulsorsState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(SageAIFearState, "SageAIFearState")
public:
	SageAIFearState( StateMachine *machine ) : SageAIMoveAwayFromRepulsorsState( machine ) { }
	virtual StateReturnType onEnter() override;
	virtual StateReturnType update() override;
	virtual void onExit( StateExitType status ) override;
protected:
	virtual void xfer( Xfer *xfer ) override;

private:
	Bool m_stands = FALSE;		///< (+88)
	UnsignedInt m_until = 0;	///< (+92)
};
EMPTY_DTOR(SageAIFearState)

//-----------------------------------------------------------------------------------------------------------
/// 39 AIPickUpCrateState (vtable C56180: enter 7F09A0, update 81A070, cleanup 808C60, compute path 7F09E0)
class SageAIPickUpCrateState : public SageAIInternalMoveToState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(SageAIPickUpCrateState, "SageAIPickUpCrateState")
public:
	SageAIPickUpCrateState( StateMachine *machine ) :
		SageAIInternalMoveToState( machine, "AIAttackPickUpCrateState" )
	{
		// we're setting m_isInitialApproach to true in the constructor because we want the first pass
		// through this state to allow a unit to attack incidental targets (if it is turreted)
	}
	virtual StateReturnType onEnter() override;
	virtual void onExit( StateExitType status ) override;
	virtual StateReturnType update() override;
protected:
	virtual Bool computePath() override;												///< compute the path

private:
	Int			m_delayCounter;
protected:
	// snapshot interface
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;
};
EMPTY_DTOR(SageAIPickUpCrateState)

//-----------------------------------------------------------------------------------------------------------
/// 33 AIAttackMoveToState (vtable C58A80: enter 81A990, update 823B90, cleanup 80C1E0)
class SageAIAttackMoveToState : public SageAIMoveToState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(SageAIAttackMoveToState, "SageAIAttackMoveToState")
public:
	SageAIAttackMoveToState( StateMachine *machine );
	//virtual ~SageAIAttackMoveToState();

	virtual Bool isAttack() const override { return m_attackMoveMachine ? m_attackMoveMachine->isInAttackState() : FALSE; }
	virtual StateReturnType onEnter() override;
	virtual void onExit( StateExitType status ) override;
	virtual StateReturnType update() override;
#ifdef STATE_MACHINE_DEBUG
	virtual AsciiString getName() const override;
#endif

protected:
	enum {ATTACK_RETRY_COUNT=5};
	enum {ATTACK_CLOSE_ENOUGH_CELLS=8};
	CommandSourceType	m_commandSrc;		// Original command source.  We switch to CMD_FROM_AI when auto-acquiring.
	StateMachine *m_attackMoveMachine;
	UnsignedInt		m_frameToSleepUntil;
	Int						m_retryCount;
protected:
	// snapshot interface
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;

	ObjectID m_orderedObject;			///< (+112) 1.12's: the goal it was ordered to, an object
	Coord3D m_orderedPosition;		///< (+100) or a point
	StateReturnType enterAttackMove112();
	StateReturnType updateAttackMove112();
	void exitAttackMove112();
};

//-----------------------------------------------------------------------------------------------------------
/// 2 / 3 AIFollowWaypointPathState (vtable C563A0: enter 81AB30, update 823F20, cleanup 80C4A0)
class SageAIFollowWaypointPathState : public SageAIInternalMoveToState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(SageAIFollowWaypointPathState, "SageAIFollowWaypointPathState")
public:
	SageAIFollowWaypointPathState( StateMachine *machine, Bool asGroup ) : m_isFollowWaypointPathState(true),
		m_moveAsGroup(asGroup), SageAIInternalMoveToState( machine, "SageAIFollowWaypointPathState" )
	{
		m_angle = 0.0f;
	}
	SageAIFollowWaypointPathState( StateMachine *machine, Bool asGroup, Bool isFollow) :
		m_isFollowWaypointPathState(isFollow), m_moveAsGroup(asGroup), SageAIInternalMoveToState( machine,
																"SageAIFollowWaypointPathState" )
	{
		m_angle = 0.0f;
	}
	virtual StateReturnType onEnter() override;
	virtual void onExit( StateExitType status ) override;
	virtual StateReturnType update() override;

protected:
	// snapshot interface
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;

protected:
	Coord2D m_groupOffset;
	Real		m_angle;
	Int  m_framesSleeping;
	const Waypoint *m_currentWaypoint;
	const Waypoint *m_priorWaypoint;
	Bool m_appendGoalPosition;

	const Bool m_moveAsGroup;
	// this is necessary because we derive from FollowWaypointPathState, but we do not want to incur the
	// expense of checking RTTI to determine whether we are actually a FollowWaypointPathState or not
	const Bool m_isFollowWaypointPathState;	// derived classes should set this false.

protected:
	void computeGoal(Bool useGroupOffsets);
	Real calcExtraPathDistance();
	const Waypoint *getNextWaypoint();
	Bool hasNextWaypoint();

	const Waypoint *nextWaypoint112();
	Real wayOn112() const;
	void goalAtWaypoint112();
	Bool goToWaypoint112();
	StateReturnType enterWay112();
	StateReturnType updateWay112();
	void exitWay112();
};
EMPTY_DTOR(SageAIFollowWaypointPathState)

//-----------------------------------------------------------------------------------------------------------
/// 4 / 5 AIFollowWaypointPathExactState (vtable C56410: enter 81ADD0, update 80C570, cleanup 80C520)
class SageAIFollowWaypointPathExactState : public SageAIInternalMoveToState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(SageAIFollowWaypointPathExactState, "SageAIFollowWaypointPathExactState")
public:
	SageAIFollowWaypointPathExactState( StateMachine *machine, Bool asGroup ) : m_moveAsGroup(asGroup),
		m_lastWaypoint(nullptr),
		SageAIInternalMoveToState( machine, "SageAIFollowWaypointPathExactState" ) { }
	virtual StateReturnType onEnter() override;
	virtual void onExit( StateExitType status ) override;
	virtual StateReturnType update() override;

protected:
	// snapshot interface
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;

protected:
	const Waypoint *m_lastWaypoint;
	const Bool m_moveAsGroup;

	StateReturnType enterExact112();
	StateReturnType updateExact112();
	void exitExact112();
};
EMPTY_DTOR(SageAIFollowWaypointPathExactState)

//-----------------------------------------------------------------------------------------------------------
/// 34 / 35 AIAttackFollowWaypointPathState (vtable C58AE8: enter 81AF40, update 8241F0, cleanup 80C660)
class SageAIAttackFollowWaypointPathState : public SageAIFollowWaypointPathState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(SageAIAttackFollowWaypointPathState, "SageAIAttackFollowWaypointPathState")
public:
	SageAIAttackFollowWaypointPathState( StateMachine *machine, Bool asGroup );
	//virtual ~SageAIAttackFollowWaypointPathState();

	virtual Bool isAttack() const override { return m_attackFollowMachine ? m_attackFollowMachine->isInAttackState() : FALSE; }

	virtual StateReturnType onEnter() override;
	virtual void onExit( StateExitType status ) override;
	virtual StateReturnType update() override;
#ifdef STATE_MACHINE_DEBUG
	virtual AsciiString getName() const override;
#endif

protected:
	// We can (and want to) use the attack-move-to logic for when to attack and when to do a normal attack.
	StateMachine *m_attackFollowMachine;
protected:
	// snapshot interface
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;

	StateReturnType enterAttackWay112();
	StateReturnType updateAttackWay112();
	void exitAttackWay112();
};

//-----------------------------------------------------------------------------------------------------------
/// 17 AIWanderState (vtable C58B60: enter 81AF70, update 80C6B0, cleanup 80C830)
class SageAIWanderState : public SageAIFollowWaypointPathState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(SageAIWanderState, "SageAIWanderState")
public:
	SageAIWanderState( StateMachine *machine ) : SageAIFollowWaypointPathState( machine, false )
	{
#ifdef STATE_MACHINE_DEBUG
		setName("SageAIWanderState");
#endif
		m_timer = 0;
		m_waitFrames = 0;
	}
	virtual StateReturnType onEnter() override;
	virtual void onExit( StateExitType status ) override;
	virtual StateReturnType update() override;

protected:
	// snapshot interface
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;

protected:
	Int		m_waitFrames;
	Int		m_timer;

	StateReturnType enterWander112();
	StateReturnType updateWander112();
	void exitWander112();
};
EMPTY_DTOR(SageAIWanderState)

//-----------------------------------------------------------------------------------------------------------
/// 41 AIWanderInPlaceState (vtable C56488: enter 81B0A0, update 81B1C0, cleanup 80C8B0)
class SageAIWanderInPlaceState : public SageAIInternalMoveToState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(SageAIWanderInPlaceState, "SageAIWanderInPlaceState")
public:
	SageAIWanderInPlaceState( StateMachine *machine ) : SageAIInternalMoveToState( machine, "SageAIWanderInPlaceState" )
	{
		m_origin.zero();
		m_waitFrames = 0;
		m_timer = 0;
	}
	virtual StateReturnType onEnter() override;
	virtual void onExit( StateExitType status ) override;
	virtual StateReturnType update() override;

protected:
	// snapshot interface
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;

protected:
	void computeWanderGoal();
	Coord3D m_origin;									///< The point we're wandering around.
	Int		m_waitFrames;
	Int		m_timer;

	void pickPlace112();
	StateReturnType enterPlace112();
	StateReturnType updatePlace112();
	void exitPlace112();
};
EMPTY_DTOR(SageAIWanderInPlaceState)

//-----------------------------------------------------------------------------------------------------------
/// 18 AIPanicState (vtable C58BC8: enter 81B300, update 80C8F0, cleanup 80CA30)
class SageAIPanicState : public SageAIFollowWaypointPathState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(SageAIPanicState, "SageAIPanicState")
public:
	SageAIPanicState( StateMachine *machine ) : SageAIFollowWaypointPathState( machine, false)
	{
#ifdef STATE_MACHINE_DEBUG
		setName("SageAIPanicState");
#endif
	}
	virtual StateReturnType onEnter() override;
	virtual StateReturnType update() override;
	virtual void onExit( StateExitType status ) override;
protected:
	// snapshot interface
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;

protected:
	Int		m_waitFrames;
	Int		m_timer;

	StateReturnType enterPanic112();
	StateReturnType updatePanic112();
	void exitPanic112();
};
EMPTY_DTOR(SageAIPanicState)

//-----------------------------------------------------------------------------------------------------------
/// 6 / 7 AIFollowPathState (vtable C561E8: enter 81A090, update 80BB10, cleanup 80BA70)
class SageAIFollowPathState : public SageAIInternalMoveToState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(SageAIFollowPathState, "SageAIFollowPathState")
public:
	SageAIFollowPathState( StateMachine *machine, AsciiString name = "SageAIFollowPathState" ) :
		m_adjustFinal(true),
		m_adjustFinalOverride(false),
		m_index(0),
		m_retryCount(10),
		SageAIInternalMoveToState( machine, name ) { }
	virtual StateReturnType onEnter() override;
	virtual void onExit( StateExitType status ) override;
	virtual StateReturnType update() override;

protected:

	Int getCurPathIndex() const { return m_index; }
	void setAdjustFinalDestination(Bool b) { m_adjustFinal = b; }
	void setAdjustFinalDestinationEvenIfNotDoingGroundMovement(Bool b) { m_adjustFinalOverride = b; }

protected:
	// snapshot interface
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;

private:
	Int m_index;																		///< current path index
	Bool m_adjustFinal;
	Bool m_adjustFinalOverride;
	Int m_retryCount;

	StateReturnType enterPath112();
	StateReturnType updatePath112();
	void exitPath112();
};
EMPTY_DTOR(SageAIFollowPathState)

//-----------------------------------------------------------------------------------------------------------
/// 28 / 29 AIMoveAndEvacuateState (vtable C562C0: enter 81A910, update 830680, cleanup 80C080)
class SageAIMoveAndEvacuateState : public SageAIInternalMoveToState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(SageAIMoveAndEvacuateState, "SageAIMoveAndEvacuateState")
public:
	SageAIMoveAndEvacuateState( StateMachine *machine ) : SageAIInternalMoveToState( machine, "SageAIMoveAndEvacuateState" )
	{
		m_origin.zero();
	}
	virtual StateReturnType onEnter() override;
	virtual void onExit( StateExitType status ) override;
	virtual StateReturnType update() override;
protected:
	// snapshot interface
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;

private:
	Coord3D m_origin;													///< current position - set as goal on exit in case we follow with MoveToAndDelete.

	StateReturnType enterEvacuate112();
	StateReturnType updateEvacuate112();
	void exitEvacuate112();
};
EMPTY_DTOR(SageAIMoveAndEvacuateState)

//-----------------------------------------------------------------------------------------------------------
/// 30 AIMoveAndDeleteState (vtable C56330: enter 81AA70, update 823E70, cleanup 80D4D0)
class SageAIMoveAndDeleteState : public SageAIInternalMoveToState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(SageAIMoveAndDeleteState, "SageAIMoveAndDeleteState")
public:
	SageAIMoveAndDeleteState( StateMachine *machine ) : SageAIInternalMoveToState( machine, "SageAIMoveAndDeleteState" )
	{
		m_appendGoalPosition = FALSE;
	}
	virtual StateReturnType onEnter() override;
	virtual void onExit( StateExitType status ) override;
	virtual StateReturnType update() override;
protected:
	// snapshot interface
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;

protected:
	Bool m_appendGoalPosition;

	StateReturnType enterDelete112();
	StateReturnType updateDelete112();
	void exitDelete112();
};
EMPTY_DTOR(SageAIMoveAndDeleteState)

//-----------------------------------------------------------------------------------------------------------
/// 8 AIWaitState (vtable C52F28: enter and update 8805C0, return 0)
class SageAIWaitState : public State
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(SageAIWaitState, "SageAIWaitState")
public:
	SageAIWaitState( StateMachine *machine ) : State( machine,"SageAIWaitState" ) { }
	virtual StateReturnType update() override;
protected:
	// snapshot interface STUBBED.
	virtual void crc( Xfer *xfer ) override {};
	virtual void xfer( Xfer *xfer ) override {XferVersion cv = 1;	XferVersion v = cv; xfer->xferVersion( &v, cv );}
	virtual void loadPostProcess() override {};
};
EMPTY_DTOR(SageAIWaitState)

//-----------------------------------------------------------------------------------------------------------
/// AIAttackFireWeaponState (vtable C52E48: enter 7FBC90, update 7FBE90, cleanup 7F0D00)
class SageAIAttackFireWeaponState : public State
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(SageAIAttackFireWeaponState, "SageAIAttackFireWeaponState")
public:
	SageAIAttackFireWeaponState( StateMachine *machine, NotifyWeaponFiredInterface* att ) :
		State( machine, "SageAIAttackFireWeaponState" ),
		m_att(att)
	{
	}
	virtual Bool isAttack() const override { return TRUE; }
	virtual StateReturnType update() override;
	virtual void onExit( StateExitType status ) override;
	virtual StateReturnType onEnter() override;
protected:
	// snapshot interface STUBBED.
	virtual void crc( Xfer *xfer ) override {};
	virtual void xfer( Xfer *xfer ) override {XferVersion cv = 1;	XferVersion v = cv; xfer->xferVersion( &v, cv );}
	virtual void loadPostProcess() override {};
private:
	NotifyWeaponFiredInterface *const m_att;		// this is NOT owned by us and should not be freed
};
EMPTY_DTOR(SageAIAttackFireWeaponState)

//-----------------------------------------------------------------------------------------------------------
/// 13 AIDeadState (vtable C529A0: enter 8082B0, update 7EE860, cleanup 8020F0; mode 7's UnitAIDeadState C51020: enter 801FF0, the same two)
class SageAIDeadState : public State
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(SageAIDeadState, "SageAIDeadState")
public:
	SageAIDeadState( StateMachine *machine ) : State( machine, "SageAIDeadState" ) { }
	virtual StateReturnType onEnter() override;
	virtual StateReturnType update() override;
	virtual void onExit( StateExitType status ) override;
protected:
	// snapshot interface STUBBED.
	virtual void crc( Xfer *xfer ) override {};
	virtual void xfer( Xfer *xfer ) override {XferVersion cv = 1;	XferVersion v = cv; xfer->xferVersion( &v, cv );}
	virtual void loadPostProcess() override {};
};
EMPTY_DTOR(SageAIDeadState)

//-----------------------------------------------------------------------------------------------------------
/// 15 AIEnterState (vtable C564F8: enter 81B9B0, update 830760, cleanup 824D40)
/// 0 of the machine inside 33, 34 and 35 (8088E0): AIIdleState (C52940) with its +36 0, which does not look for anything; and it is never stepped (823B90,
/// 8241F0 step the machine only out of it)
class RA3AttackMoveRestState : public State
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3AttackMoveRestState, "RA3AttackMoveRestState")
public:
	RA3AttackMoveRestState( StateMachine *machine ) : State( machine, "AIIdleState" ) { }
	virtual StateReturnType onEnter() override { return STATE_CONTINUE; }
	virtual StateReturnType update() override { return STATE_CONTINUE; }
	virtual void onExit( StateExitType status ) override { }
	virtual Bool isIdle() const override { return TRUE; }
protected:
	virtual void crc( Xfer *xfer ) override { }
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override { }
};
EMPTY_DTOR(RA3AttackMoveRestState)

//-----------------------------------------------------------------------------------------------------------
class SageAIEnterState : public SageAIInternalMoveToState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(SageAIEnterState, "SageAIEnterState")
protected:
	ObjectID m_entryToClear;
	UnsignedInt m_letsGoAt = 0;		///< (+84) from this frame on it goes in wherever its way has ended
protected:
	// snapshot interface
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;
public:
	SageAIEnterState( StateMachine *machine ) : SageAIInternalMoveToState( machine, "SageAIEnterState" ) { }
	virtual StateReturnType onEnter() override;
	virtual StateReturnType update() override;
	virtual void onExit( StateExitType status ) override;

	StateReturnType enterEnter112();
	StateReturnType updateEnter112();
	void exitEnter112();
};
EMPTY_DTOR(SageAIEnterState)

//-----------------------------------------------------------------------------------------------------------
/// 54 AIMoveToPositionAndEnterState (vtable C568D0: enter 81C020, update 830BE0, cleanup 825120), the plain root's
class SageAIMoveToAndEnterState : public SageAIInternalMoveToState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(SageAIMoveToAndEnterState, "SageAIMoveToAndEnterState")
protected:
	virtual void crc( Xfer *xfer ) override { SageAIInternalMoveToState::crc( xfer ); }
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override { SageAIInternalMoveToState::loadPostProcess(); }
public:
	SageAIMoveToAndEnterState( StateMachine *machine ) : SageAIInternalMoveToState( machine, "SageAIMoveToAndEnterState" ) { }
	virtual StateReturnType onEnter() override;
	virtual StateReturnType update() override;
	virtual void onExit( StateExitType status ) override;
private:
	ObjectID m_entryToClear = INVALID_ID;	///< (+84) who has been told that it wants in
};
EMPTY_DTOR(SageAIMoveToAndEnterState)

//-----------------------------------------------------------------------------------------------------------
/// 38 AIExitState (vtable C53410: enter 7F1580, update 7F15D0, cleanup 824F20)
class SageAIExitState : public State
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(SageAIExitState, "SageAIExitState")
protected:
	ObjectID m_entryToClear;
protected:
	// snapshot interface
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;
public:
	SageAIExitState( StateMachine *machine ) : State( machine, "SageAIExitState" ) { }
	virtual StateReturnType onEnter() override;
	virtual StateReturnType update() override;
	virtual void onExit( StateExitType status ) override;

	StateReturnType enterExit112();
	StateReturnType updateExit112();
	void exitExit112();
};
EMPTY_DTOR(SageAIExitState)

//-----------------------------------------------------------------------------------------------------------
/// 36 / 37 AIFaceState (vtable C53E50: enter 7F1D40, update 830B40)
class SageAIFaceState : public State
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(SageAIFaceState, "SageAIFaceState")
public:
	SageAIFaceState( StateMachine *machine, Bool obj ) : State( machine, "SageAIFaceState" ), m_canTurnInPlace(false), m_obj(obj) { }
	virtual StateReturnType onEnter() override;
	virtual void onExit( StateExitType status ) override;
	virtual StateReturnType update() override;
protected:
	// snapshot interface .
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;

protected:
	const Bool m_obj;
	Bool m_canTurnInPlace;

	StateReturnType enterFace112();
	StateReturnType updateFace112();
};
EMPTY_DTOR(SageAIFaceState)

//-----------------------------------------------------------------------------------------------------------
/// the machine of an attack (822F20: 100 the way there, 101 the approach, 103 AIAimFireState; it has no state that only fires)
class SageAttackStateMachine : public SageStateMachine
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( SageAttackStateMachine, "SageAttackStateMachine" );

public:
// Attack states.
enum StateType CPP_11(: Int)
	{
		CHASE_TARGET,													///< Chase a moving target (optionally following it)
		APPROACH_TARGET,											///< Approach a non-moving target.
		AIM_AT_TARGET,												///< rotate to face GoalObject or GoalPosition
		FIRE_WEAPON,													///< fire the machine owner's current weapon
	};
	SageAttackStateMachine( Object *owner, SageAIAttackState* att, AsciiString name, Bool follow, Bool attackingObject, Bool forceAttacking );

protected:
	/// CustomSageEngine: no states yet, another machine of an attack puts its own (CC3DeployStyleAIUpdate)
	SageAttackStateMachine( Object *owner, AsciiString name ) : SageStateMachine( owner, name ) { }

	// snapshot interface
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;
};

//-----------------------------------------------------------------------------------------------------------
/// AIAttackApproachTargetState (vtable C55DE0: enter 818330, update 818D50, cleanup 809AD0)
class SageAIAttackApproachTargetState : public SageAIInternalMoveToState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(SageAIAttackApproachTargetState, "SageAIAttackApproachTargetState")
public:
	SageAIAttackApproachTargetState( StateMachine *machine, Bool follow, Bool attackingObject, Bool forceAttacking ) :
		SageAIInternalMoveToState( machine, "SageAIAttackApproachTargetState" ),
		m_follow(follow),
		m_isAttackingObject(attackingObject),
		m_isInitialApproach(true),
		m_isForceAttacking(forceAttacking)
	{
		// we're setting m_isInitialApproach to true in the constructor because we want the first pass
		// through this state to allow a unit to attack incidental targets (if it is turreted)
	}
	virtual Bool isAttack() const override { return TRUE; }
	virtual StateReturnType onEnter() override;
	virtual void onExit( StateExitType status ) override;
	virtual StateReturnType update() override;
protected:
	virtual Bool computePath() override;												///< compute the path

protected:
	// snapshot interface
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;

private:

	enum { MIN_RECOMPUTE_TIME = 10 };

	StateReturnType updateInternal();

	Coord3D				m_prevVictimPos;									///< Where we think our victim is
	UnsignedInt		m_approachTimestamp;							///< When we last computed an approach goal
	Bool					m_follow;													///< If true, follow object until it dies
	Bool					m_isAttackingObject;							///< If false, attacking position
	Bool					m_stopIfInRange;									///< If true, we check and stop as soon we can fire.  Used when we have to path to the object instead of to a firing position.
	Bool					m_isInitialApproach;							///< If true, we can attack other units along the way. We will check for them every N frames (N specified in AI.ini)
	Bool					m_isForceAttacking;
};
EMPTY_DTOR(SageAIAttackApproachTargetState)

//-----------------------------------------------------------------------------------------------------------
/// AIAttackPursueTargetState (vtable C55F48: enter 819830, update 80AB40, cleanup 80AB50)
class SageAIAttackPursueTargetState : public SageAIInternalMoveToState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(SageAIAttackPursueTargetState, "SageAIAttackPursueTargetState")
public:
	SageAIAttackPursueTargetState( StateMachine *machine, Bool follow, Bool attackingObject, Bool forceAttacking ) :
		SageAIInternalMoveToState( machine, "SageAIAttackPursueTargetState" ),
		m_follow(follow),
		m_isAttackingObject(attackingObject),
		m_isInitialApproach(true),
		m_isForceAttacking(forceAttacking),
		m_approachTimestamp(0),
		m_stopIfInRange(false)
	{
		// we're setting m_isInitialApproach to true in the constructor because we want the first pass
		// through this state to allow a unit to attack incidental targets (if it is turreted)
	}
	virtual Bool isAttack() const override { return TRUE; }
	virtual StateReturnType onEnter() override;
	virtual void onExit( StateExitType status ) override;
	virtual StateReturnType update() override;
protected:
	virtual Bool computePath() override;												///< compute the path

protected:
	// snapshot interface
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;

private:

	enum { MIN_RECOMPUTE_TIME = 10 };

	StateReturnType updateInternal();

	Coord3D				m_prevVictimPos;									///< Where we think our victim is
	UnsignedInt		m_approachTimestamp;							///< When we last computed an approach goal
	Bool					m_follow;													///< If true, follow object until it dies
	Bool					m_isAttackingObject;							///< If false, attacking position
	Bool					m_stopIfInRange;									///< If true, we check and stop as soon we can fire.  Used when we have to path to the object instead of to a firing position.
	Bool					m_isInitialApproach;							///< If true, we can attack other units along the way. We will check for them every N frames (N specified in AI.ini)
	Bool					m_isForceAttacking;
};
EMPTY_DTOR(SageAIAttackPursueTargetState)

//-----------------------------------------------------------------------------------------------------------
/// AIAttackAimAtTargetState (vtable C52CF8: enter 828F50, update 8290A0, cleanup 7F0B10; the attack machine has AIAimFireState there, C52D68: 81B5B0 / 81B610 / 7F0BD0)
class SageAIAttackAimAtTargetState : public State
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(SageAIAttackAimAtTargetState, "SageAIAttackAimAtTargetState")
public:
	SageAIAttackAimAtTargetState( StateMachine *machine, Bool attackingObject, Bool forceAttacking ) :
		State( machine, "SageAIAttackAimAtTargetState" ),
		m_isAttackingObject(attackingObject),
		m_canTurnInPlace(false),
		m_isForceAttacking(forceAttacking),
		m_setLocomotor(false)
	{
	}
	virtual Bool isAttack() const override { return TRUE; }
	virtual StateReturnType onEnter() override;
	virtual void onExit( StateExitType status ) override;
	virtual StateReturnType update() override;
protected:
	// snapshot interface
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;
private:
	const Bool m_isAttackingObject;
	Bool m_canTurnInPlace;
	Bool m_setLocomotor;
	Bool m_isForceAttacking;
	Int m_keptLocomotorSet = -1;	///< CustomSageEngine (rules 4, LC-3): the locomotor set kept at the enter (-1, LOCOMOTORSET_INVALID: none); not saved
};
EMPTY_DTOR(SageAIAttackAimAtTargetState)

//-----------------------------------------------------------------------------------------------------------
/// 9 / 12 / 48 / 49 AIAttackState (vtable C53168: enter 824A30, update 80CBB0, cleanup 80CF20), and 10 / 11 AIStartAttackObjState (C53078: 7FC500) before them
class SageAIAttackState : public State, public NotifyWeaponFiredInterface
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(SageAIAttackState, "SageAIAttackState")
public:

	SageAIAttackState( StateMachine *machine, Bool follow, Bool attackingObject, Bool forceAttacking, AttackExitConditionsInterface* attackParameters);
	//~SageAIAttackState();

	virtual Bool isAttack() const override { return TRUE; }
	virtual StateReturnType onEnter() override;
	virtual void onExit( StateExitType status ) override;
	virtual StateReturnType update() override;

	virtual void notifyFired() override { /* nothing */ }
	virtual void notifyNewVictimChosen(Object* victim) override;
	virtual const Coord3D* getOriginalVictimPos() const override { return &m_originalVictimPos; }
	virtual Bool isWeaponSlotOkToFire(WeaponSlotType wslot) const override { return true; }
	virtual Bool firesOnEntry() override;		///< (S3-2) the owner's body aim (AIUpdateInterface)
	virtual void notePermitted() override;
	virtual Bool isAttackingObject() const override { return m_isAttackingObject; }
	virtual Bool isForceAttacking() const { return m_isForceAttacking; }
#ifdef STATE_MACHINE_DEBUG
	virtual AsciiString getName() const override;
#endif

protected:
	// snapshot interface
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;

private:

	Bool chooseWeapon();

	SageAttackStateMachine*							m_attackMachine;						///< state sub-machine for attack behavior
	AttackExitConditionsInterface*	m_attackParameters;					///< these are not owned by this, and will not be deleted on destruction
	Team*														m_victimTeam;								///< recorded onEnter because if it changes during attack , it may no longer be a valid target.
	Coord3D													m_originalVictimPos;				///< position of first obj/pos attacked... used for ContinueAttackRange.
	const Weapon*						m_lockedWeaponOnEnter;
	const Bool							m_follow;
	const Bool							m_isAttackingObject;								// if false, attacking position
	const Bool							m_isForceAttacking;
};

//-----------------------------------------------------------------------------------------------------------
/// 22 / 23 AIAttackSquadState (vtable C53218: enter 837380, update 837460, cleanup 7F10C0)
class SageAIAttackSquadState : public State
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(SageAIAttackSquadState, "SageAIAttackSquadState")
public:
	SageAIAttackSquadState( StateMachine *machine, AttackExitConditionsInterface *attackParameters = nullptr) :
			State( machine , "SageAIAttackSquadState") {	}
	//~SageAIAttackSquadState();

	virtual Bool isAttack() const override { return m_attackSquadMachine ? m_attackSquadMachine->isInAttackState() : FALSE; }
	virtual StateReturnType onEnter() override;
	virtual void onExit( StateExitType status ) override;
	virtual StateReturnType update() override;
	Object *chooseVictim();
#ifdef STATE_MACHINE_DEBUG
	virtual AsciiString getName() const override;
#endif


protected:
	// snapshot interface
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;

private:
	StateMachine *m_attackSquadMachine;						///< state sub-machine for attack behavior
};

//-----------------------------------------------------------------------------------------------------------
/// 14 AIDockState (vtable C53280: enter 81B790, update 7F1180, cleanup 7F1120)
class SageAIDockState : public State
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(SageAIDockState, "SageAIDockState")
public:
	SageAIDockState( StateMachine *machine ) : State( machine, "SageAIDockState" ), m_dockMachine(nullptr), m_usingPrecisionMovement(FALSE) { }
	//~SageAIDockState();
	virtual Bool isAttack() const override { return m_dockMachine ? m_dockMachine->isInAttackState() : FALSE; }
	virtual StateReturnType onEnter() override;
	virtual void onExit( StateExitType status ) override;
	virtual StateReturnType update() override;
#ifdef STATE_MACHINE_DEBUG
	virtual AsciiString getName() const override;
#endif

protected:
	// snapshot interface
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;

private:
	StateMachine *m_dockMachine;				///< state sub-machine for docking behavior
	Bool m_usingPrecisionMovement;			///< keep a record of precision movement so we can restore the right state on exit
};

//-----------------------------------------------------------------------------------------------------------
/// Generals' "exit now": 1.12 has no such state (neither 816990 nor 810BD0 makes one)
class SageAIExitInstantlyState : public State
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(SageAIExitInstantlyState, "SageAIExitInstantlyState")
protected:
	ObjectID m_entryToClear;
protected:
	// snapshot interface
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;
public:
	SageAIExitInstantlyState( StateMachine *machine ) : State( machine, "SageAIExitInstantlyState" ) { }
	virtual StateReturnType onEnter() override;
	virtual StateReturnType update() override;
	virtual void onExit( StateExitType status ) override;
};
EMPTY_DTOR(SageAIExitInstantlyState)

//-----------------------------------------------------------------------------------------------------------
/// 16 AIGuardState (vtable C534E8: enter 7F1790, update 7F1830, cleanup 7F17F0); 79 AIGuardAreaState and 80 AIGuardObjectState are states of their own there
class SageAIGuardState : public State
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(SageAIGuardState, "SageAIGuardState")
public:
	SageAIGuardState( StateMachine *machine ) : State( machine, "SageAIGuardState" ), m_guardMachine(nullptr)
	{
		m_guardMachine = nullptr;
	}
	//~SageAIGuardState();
	virtual Bool isAttack() const override;
	virtual Bool isGuardIdle() const override;
	virtual StateReturnType onEnter() override;
	virtual void onExit( StateExitType status ) override;
	virtual StateReturnType update() override;
#ifdef STATE_MACHINE_DEBUG
	virtual AsciiString getName() const override;
#endif
protected:
	// snapshot interface
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;

private:
	SageAIGuardMachine *m_guardMachine;					///< state sub-machine for guard behavior
};

//-----------------------------------------------------------------------------------------------------------
/// 60 AIGuardRetaliateState (vtable C53698: enter 81BCB0, update 7F1B80, cleanup 7F1B40)
class SageAIGuardRetaliateState : public State
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(SageAIGuardRetaliateState, "SageAIGuardRetaliateState")
public:
	SageAIGuardRetaliateState( StateMachine *machine ) : State( machine, "SageAIGuardRetaliateState" ), m_guardRetaliateMachine(nullptr) {}
	//~SageAIGuardRetaliateState();
	virtual Bool isAttack() const override;
	virtual StateReturnType onEnter() override;
	virtual void onExit( StateExitType status ) override;
	virtual StateReturnType update() override;
#ifdef STATE_MACHINE_DEBUG
	virtual AsciiString getName() const override;
#endif
protected:
	// snapshot interface
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;

private:
	SageAIGuardRetaliateMachine *m_guardRetaliateMachine;					///< state sub-machine for retaliate behavior
};

//-----------------------------------------------------------------------------------------------------------
/// 24 AITunnelNetworkGuardState (vtable C53700: enter 829190, update 7FD000, cleanup 7F1B40)
class SageAITunnelNetworkGuardState : public State
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(SageAITunnelNetworkGuardState, "SageAITunnelNetworkGuardState")
public:
	SageAITunnelNetworkGuardState( StateMachine *machine ) : State( machine, "SageAITunnelNetworkGuardState" ), m_guardMachine(nullptr)
	{
		m_guardMachine = nullptr;
	}
	//~SageAIGuardState();
	virtual Bool isAttack() const override;
	virtual StateReturnType onEnter() override;
	virtual void onExit( StateExitType status ) override;
	virtual StateReturnType update() override;
#ifdef STATE_MACHINE_DEBUG
	virtual AsciiString getName() const override;
#endif
protected:
	// snapshot interface
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;

private:
	SageAITNGuardMachine *m_guardMachine;					///< state sub-machine for guard behavior
};

//-----------------------------------------------------------------------------------------------------------
/// Generals' hunt: 1.12 has no such state (neither 816990 nor 810BD0 makes one)
class SageAIHuntState : public State
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(SageAIHuntState, "SageAIHuntState")
public:
	SageAIHuntState( StateMachine *machine ) : State( machine, "SageAIHuntState" ), m_huntMachine(nullptr)
	{
		m_nextEnemyScanTime = 0;
	}
	//~SageAIHuntState();
	virtual Bool isAttack() const override;
	virtual StateReturnType onEnter() override;
	virtual void onExit( StateExitType status ) override;
	virtual StateReturnType update() override;
#ifdef STATE_MACHINE_DEBUG
	virtual AsciiString getName() const override;
#endif

protected:
	// snapshot interface
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;

private:
	StateMachine* m_huntMachine;					///< state sub-machine for hunt behavior
	UnsignedInt m_nextEnemyScanTime;			///< time of last enemy scan
	static UnsignedInt enemyScanRate() { return LOGICFRAMES_PER_SECOND; }	// CustomSageEngine (R11.5 (6)): was a constant
};

//-----------------------------------------------------------------------------------------------------------
/// 31 AIAttackAreaState (vtable C53770: enter 7F1C80, update 81BD30, cleanup 7F73C0)
class SageAIAttackAreaState : public State
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(SageAIAttackAreaState, "SageAIAttackAreaState")
public:
	SageAIAttackAreaState( StateMachine *machine ) : State( machine, "SageAIAttackAreaState" ), m_attackMachine(nullptr),
		m_nextEnemyScanTime(0) { }
	//~SageAIAttackAreaState();
	virtual Bool isAttack() const override { return m_attackMachine ? m_attackMachine->isInAttackState() : FALSE; }
	virtual StateReturnType onEnter() override;
	virtual void onExit( StateExitType status ) override;
	virtual StateReturnType update() override;
#ifdef STATE_MACHINE_DEBUG
	virtual AsciiString getName() const override;
#endif

protected:
	// snapshot interface
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;

private:
	StateMachine *m_attackMachine;					///< state sub-machine for attack behavior
	UnsignedInt m_nextEnemyScanTime;			///< time of last enemy scan
	static UnsignedInt enemyScanRate() { return LOGICFRAMES_PER_SECOND; }	// CustomSageEngine (R11.5 (6)): was a constant
};

//-----------------------------------------------------------------------------------------------------------
/// Generals' rappel: 1.12 has no such state (neither 816990 nor 810BD0 makes one)
class SageAIRappelState : public State
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(SageAIRappelState, "SageAIRappelState")
protected:
	Real m_rappelRate;
	Real m_destZ;
	Bool m_targetIsBldg;
protected:
	// snapshot interface
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;

public:
	SageAIRappelState( StateMachine *machine );
	virtual StateReturnType onEnter() override;
	virtual void onExit( StateExitType status ) override;
	virtual StateReturnType update() override;
};
EMPTY_DTOR(SageAIRappelState)
