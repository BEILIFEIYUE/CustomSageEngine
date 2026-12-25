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

// SageAITNGuard.h -- the machine inside SageAITunnelNetworkGuardState, and its states (from Generals' AITNGuard.h; the addresses: Red Alert 3 1.12)

#pragma once

// INCLUDES ///////////////////////////////////////////////////////////////////
#include "Common/GameMemory.h"
#include "GameLogic/SageAIStates.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/AI.h"

// DEFINES ////////////////////////////////////////////////////////////////////
// TYPE DEFINES ///////////////////////////////////////////////////////////////
enum
{
	// prevent collisions with other states that we might use, (namely AI_IDLE)
	SAGE_TN_GUARD_INNER = 5000,					///< Attack anything within this area till death
	SAGE_TN_GUARD_IDLE,									///< Wait till something shows up to attack.
	SAGE_TN_GUARD_OUTER,									///< Attack anything within this area that has been aggressive, until the timer expires
	SAGE_TN_GUARD_RETURN,								///< Restore to a position within the inner circle
	SAGE_TN_GUARD_GET_CRATE,							///< Pick up a crate from an enemy we killed.
	SAGE_TN_GUARD_ATTACK_AGGRESSOR,			///< Attack something that attacked me (that I can attack)
};

//--------------------------------------------------------------------------------------
class SageTunnelNetworkExitConditions : public AttackExitConditionsInterface
{
public:

	UnsignedInt			m_attackGiveUpFrame;		// frame at which we give up (if using)

	SageTunnelNetworkExitConditions() : m_attackGiveUpFrame(0)
	{
	}

	virtual Bool shouldExit(const StateMachine* machine) const override;
};


// FORWARD DECLARATIONS ///////////////////////////////////////////////////////

//--------------------------------------------------------------------------------------
/// the machine (825410): the same six states as here, but 5000 has the conditions C5ACA0 and 5003 is the first
class SageAITNGuardMachine : public SageStateMachine
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( SageAITNGuardMachine, "SageAITNGuardMachinePool" );

private:
	Coord3D									m_positionToGuard;
	ObjectID								m_nemesisToAttack;
	GuardMode								m_guardMode;

protected:
	// snapshot interface
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;

public:
	/**
	 * The implementation of this constructor defines the states
	 * used by this machine.
	 */
	SageAITNGuardMachine( Object *owner );

	const Coord3D *getPositionToGuard() const { return &m_positionToGuard; }
	void setTargetPositionToGuard( const Coord3D *pos) { m_positionToGuard = *pos; }

	void setNemesisID(ObjectID id) { m_nemesisToAttack = id; }
	ObjectID getNemesisID() const { return m_nemesisToAttack; }

	GuardMode getGuardMode() const { return m_guardMode; }
	void setGuardMode(GuardMode guardMode) { m_guardMode = guardMode; }

	Bool lookForInnerTarget();

	static Real getStdGuardRange(const Object* obj);
};

//--------------------------------------------------------------------------------------
/// 5000 (vtable C539C8: enter 8258C0, update 8259B0, cleanup 7F2090)
class SageAITNGuardInnerState : public State
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(SageAITNGuardInnerState, "SageAITNGuardInnerState")
public:
	SageAITNGuardInnerState( StateMachine *machine ) : State( machine, "AITNGuardInner" )
	{
		m_attackState = nullptr;
	}
	virtual StateReturnType onEnter() override;
	virtual StateReturnType update() override;
	virtual void onExit( StateExitType status ) override;
protected:
	// snapshot interface
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;
private:
	SageAITNGuardMachine* getGuardMachine() { return (SageAITNGuardMachine*)getMachine(); }

	SageTunnelNetworkExitConditions m_exitConditions;
	Bool			m_scanForEnemy;
	SageAIAttackState *m_attackState;
};

//--------------------------------------------------------------------------------------
/// 5001 (vtable C56810: enter 7F2150, update 825E20)
class SageAITNGuardIdleState : public State
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(SageAITNGuardIdleState, "SageAITNGuardIdleState")
public:
	SageAITNGuardIdleState( StateMachine *machine ) : State( machine, "SageAITNGuardIdleState" ) { }
	virtual StateReturnType onEnter() override;
	virtual StateReturnType update() override;
	virtual void onExit( StateExitType status ) override;
protected:
	// snapshot interface
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;
private:
	SageAITNGuardMachine* getGuardMachine() { return (SageAITNGuardMachine*)getMachine(); }

	UnsignedInt m_nextEnemyScanTime;
	Coord3D			m_guardeePos;						///< Where the object we are guarding was last.
};
EMPTY_DTOR(SageAITNGuardIdleState)

//--------------------------------------------------------------------------------------
/// 5002 (vtable C53A30: enter 825B50, update 825C50, cleanup 7F20D0)
class SageAITNGuardOuterState : public State
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(SageAITNGuardOuterState, "SageAITNGuardOuterState")
public:
	SageAITNGuardOuterState( StateMachine *machine ) : State( machine, "AITNGuardOuter" )
	{
		m_attackState = nullptr;
	}
	virtual StateReturnType onEnter() override;
	virtual StateReturnType update() override;
	virtual void onExit( StateExitType status ) override;
protected:
	// snapshot interface
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;
private:
	SageAITNGuardMachine* getGuardMachine() { return (SageAITNGuardMachine*)getMachine(); }

	SageTunnelNetworkExitConditions m_exitConditions;
	SageAIAttackState *m_attackState;
};

//--------------------------------------------------------------------------------------
/// 5003 (vtable C5A1E0: enter 825D40, update 831130, cleanup 825E10)
class SageAITNGuardReturnState : public SageAIEnterState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(SageAITNGuardReturnState, "SageAITNGuardReturnState")
private:
	SageAITNGuardMachine* getGuardMachine() { return (SageAITNGuardMachine*)getMachine(); }
public:
	SageAITNGuardReturnState( StateMachine *machine ) : SageAIEnterState(machine )
	{
		m_nextReturnScanTime = 0;
	}
	virtual StateReturnType onEnter() override;
	virtual StateReturnType update() override;
	virtual void onExit( StateExitType status ) override;

protected:
	UnsignedInt m_nextReturnScanTime;

protected:
	// snapshot interface
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;
};
EMPTY_DTOR(SageAITNGuardReturnState)


//--------------------------------------------------------------------------------------
/// 5004 (vtable C56878: enter 7F21E0, update 81A070)
class SageAITNGuardPickUpCrateState : public SageAIPickUpCrateState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(SageAITNGuardPickUpCrateState, "SageAITNGuardPickUpCrateState")
public:
	SageAITNGuardPickUpCrateState( StateMachine *machine );
	virtual StateReturnType onEnter() override;
	virtual StateReturnType update() override;
	virtual void onExit( StateExitType status ) override;
};
EMPTY_DTOR(SageAITNGuardPickUpCrateState)

//--------------------------------------------------------------------------------------
/// 5005 (vtable C53AF8: enter 825FF0, update 826130, cleanup 7F2250)
class SageAITNGuardAttackAggressorState : public State
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(SageAITNGuardAttackAggressorState, "SageAITNGuardAttackAggressorState")
public:
	SageAITNGuardAttackAggressorState( StateMachine *machine );
	virtual StateReturnType onEnter() override;
	virtual StateReturnType update() override;
	virtual void onExit( StateExitType status ) override;
protected:
	// snapshot interface
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;
private:
	SageAITNGuardMachine* getGuardMachine() { return (SageAITNGuardMachine*)getMachine(); }
	SageTunnelNetworkExitConditions m_exitConditions;
	SageAIAttackState *m_attackState;
};

//--------------------------------------------------------------------------------------
