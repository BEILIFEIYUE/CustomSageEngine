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

// SageAIGuardRetaliate.h -- the machine inside SageAIGuardRetaliateState, and its states (from Generals' AIGuardRetaliate.h; the addresses: Red Alert 3 1.12)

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
	SAGE_GUARD_RETALIATE_INNER = 5000,					///< Attack anything within this area till death
	SAGE_GUARD_RETALIATE_IDLE,									///< Wait till something shows up to attack.
	SAGE_GUARD_RETALIATE_OUTER,									///< Attack anything within this area that has been aggressive, until the timer expires
	SAGE_GUARD_RETALIATE_RETURN,								///< Restore to a position within the inner circle
	SAGE_GUARD_RETALIATE_GET_CRATE,							///< Pick up a crate from an enemy we killed.
	SAGE_GUARD_RETALIATE_ATTACK_AGGRESSOR,			///< Attack something that attacked me (that I can attack)
};

//--------------------------------------------------------------------------------------
class SageGuardRetaliateExitConditions : public AttackExitConditionsInterface
{
public:

	enum ExitConditionsEnum
	{
		ATTACK_ExitIfOutsideRadius		= 0x01,
		ATTACK_ExitIfExpiredDuration	= 0x02,
		ATTACK_ExitIfNoUnitFound			= 0x04
	};

	Int							m_conditionsToConsider;
	Coord3D					m_center;								// can be updated at any time by owner
	Real						m_radiusSqr;						// can be updated at any time by owner
	UnsignedInt			m_attackGiveUpFrame;		// frame at which we give up (if using)

	SageGuardRetaliateExitConditions() : m_attackGiveUpFrame(0), m_conditionsToConsider(0), m_radiusSqr(0.0f)
	{
		m_center.zero();
	}

	virtual Bool shouldExit(const StateMachine* machine) const override;
};


// FORWARD DECLARATIONS ///////////////////////////////////////////////////////

//--------------------------------------------------------------------------------------
/// the machine (815320) has two states: 5005 the attack, 5003 the way back, with the conditions C5A024
class SageAIGuardRetaliateMachine : public SageStateMachine
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( SageAIGuardRetaliateMachine, "SageAIGuardRetaliateMachinePool" );

private:
	Coord3D									m_positionToGuard;
	ObjectID								m_nemesisToAttack;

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
	SageAIGuardRetaliateMachine( Object *owner );

	virtual Bool isIdle() const;

	const Coord3D *getPositionToGuard() const { return &m_positionToGuard; }
	void setTargetPositionToGuard( const Coord3D *pos) { m_positionToGuard = *pos; }

	void setNemesisID(ObjectID id) { m_nemesisToAttack = id; }
	ObjectID getNemesisID() const { return m_nemesisToAttack; }

	Bool lookForInnerTarget();

	static Real getStdGuardRange(const Object* obj);
};

//--------------------------------------------------------------------------------------
/// not in 815320
class SageAIGuardRetaliateInnerState : public State
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(SageAIGuardRetaliateInnerState, "SageAIGuardRetaliateInnerState")
public:
	SageAIGuardRetaliateInnerState( StateMachine *machine ) : State( machine, "AIGuardRetaliateInner" )
	{
		m_attackState = 0;
		m_enterState = 0;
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
	SageAIGuardRetaliateMachine* getGuardMachine() { return (SageAIGuardRetaliateMachine*)getMachine(); }

	SageGuardRetaliateExitConditions m_exitConditions;
	SageAIAttackState *m_attackState;
	SageAIEnterState *m_enterState;
};

//--------------------------------------------------------------------------------------
/// not in 815320
class SageAIGuardRetaliateIdleState : public State
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(SageAIGuardRetaliateIdleState, "SageAIGuardRetaliateIdleState")
public:
	SageAIGuardRetaliateIdleState( StateMachine *machine ) : State( machine, "SageAIGuardRetaliateIdleState" ) { }
	virtual StateReturnType onEnter() override;
	virtual StateReturnType update() override;
	virtual void onExit( StateExitType status ) override;
protected:
	// snapshot interface
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;
private:
	SageAIGuardRetaliateMachine* getGuardMachine() { return (SageAIGuardRetaliateMachine*)getMachine(); }

	UnsignedInt m_nextEnemyScanTime;
	Coord3D			m_guardeePos;						///< Where the object we are guarding was last.
};
EMPTY_DTOR(SageAIGuardRetaliateIdleState)

//--------------------------------------------------------------------------------------
/// not in 815320
class SageAIGuardRetaliateOuterState : public State
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(SageAIGuardRetaliateOuterState, "SageAIGuardRetaliateOuterState")
public:
	SageAIGuardRetaliateOuterState( StateMachine *machine ) : State( machine, "AIGuardRetaliateOuter" )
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
	SageAIGuardRetaliateMachine* getGuardMachine() { return (SageAIGuardRetaliateMachine*)getMachine(); }

	SageGuardRetaliateExitConditions m_exitConditions;
	SageAIAttackState *m_attackState;
};

//--------------------------------------------------------------------------------------
/// 5003 (vtable C586D8: enter 821E40, update 821F60, cleanup 808C60)
class SageAIGuardRetaliateReturnState : public SageAIInternalMoveToState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(SageAIGuardRetaliateReturnState, "SageAIGuardRetaliateReturnState")
private:
	SageAIGuardRetaliateMachine* getGuardMachine() { return (SageAIGuardRetaliateMachine*)getMachine(); }
public:
	SageAIGuardRetaliateReturnState( StateMachine *machine ) : SageAIInternalMoveToState( machine, "AIGuardRetaliateReturn" )
	{
		m_nextReturnScanTime = 0;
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
	UnsignedInt m_nextReturnScanTime;
};
EMPTY_DTOR(SageAIGuardRetaliateReturnState)


//--------------------------------------------------------------------------------------
/// not in 815320
class SageAIGuardRetaliatePickUpCrateState : public SageAIPickUpCrateState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(SageAIGuardRetaliatePickUpCrateState, "SageAIGuardRetaliatePickUpCrateState")
public:
	SageAIGuardRetaliatePickUpCrateState( StateMachine *machine );
	virtual StateReturnType onEnter() override;
	virtual StateReturnType update() override;
	virtual void onExit( StateExitType status ) override;
};
EMPTY_DTOR(SageAIGuardRetaliatePickUpCrateState)

//--------------------------------------------------------------------------------------
/// 5005 (vtable C55970: enter 822180, update 822440, cleanup 7EFB70)
class SageAIGuardRetaliateAttackAggressorState : public State
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(SageAIGuardRetaliateAttackAggressorState, "SageAIGuardRetaliateAttackAggressorState")
public:
	SageAIGuardRetaliateAttackAggressorState( StateMachine *machine );
	virtual StateReturnType onEnter() override;
	virtual StateReturnType update() override;
	virtual void onExit( StateExitType status ) override;
#ifdef STATE_MACHINE_DEBUG
	virtual AsciiString getName() const override;
#endif
protected:
	// snapshot interface
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;
private:
	SageAIGuardRetaliateMachine* getGuardMachine() { return (SageAIGuardRetaliateMachine*)getMachine(); }
	SageGuardRetaliateExitConditions m_exitConditions;
	SageAIAttackState *m_attackState;
};

//--------------------------------------------------------------------------------------
