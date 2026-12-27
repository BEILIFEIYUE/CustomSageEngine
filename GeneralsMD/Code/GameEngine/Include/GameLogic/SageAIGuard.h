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

// SageAIGuard.h -- the machine inside SageAIGuardState, and its states (from Generals' AIGuard.h; the addresses: Red Alert 3 1.12)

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
	SAGE_GUARD_INNER = 5000,					///< Attack anything within this area till death
	SAGE_GUARD_IDLE,									///< Wait till something shows up to attack.
	SAGE_GUARD_OUTER,									///< Attack anything within this area that has been aggressive, until the timer expires
	SAGE_GUARD_RETURN,								///< Restore to a position within the inner circle
	SAGE_GUARD_GET_CRATE,							///< Pick up a crate from an enemy we killed.
	SAGE_GUARD_ATTACK_AGGRESSOR,			///< Attack something that attacked me (that I can attack)
};

//--------------------------------------------------------------------------------------
class SageGuardExitConditions : public AttackExitConditionsInterface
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

	SageGuardExitConditions() : m_attackGiveUpFrame(0), m_conditionsToConsider(0), m_radiusSqr(0.0f)
	{
		m_center.zero();
	}

	virtual Bool shouldExit(const StateMachine* machine) const override;
};


// FORWARD DECLARATIONS ///////////////////////////////////////////////////////

//--------------------------------------------------------------------------------------
/// AIGuardMachine (827A90, vtable C52108) is built otherwise: 4 AIGuardReturnState, 6 AIGuardGoingIdleState, 1 AIGuardIdleState, 2 AIGuardMoveToAttack, 3 AIAimFireState, 5 AIMoveToCoverState
class SageAIGuardMachine : public SageStateMachine
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( SageAIGuardMachine, "SageAIGuardMachinePool" );

private:
	ObjectID								m_targetToGuard;
	const PolygonTrigger *	m_areaToGuard;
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
	SageAIGuardMachine( Object *owner );
	Object* findTargetToGuardByID() { return TheGameLogic->findObjectByID(m_targetToGuard); }
	void setTargetToGuard( const Object *object ) { m_targetToGuard = object ? object->getID() : INVALID_ID; }

	const Coord3D *getPositionToGuard() const { return &m_positionToGuard; }
	void setTargetPositionToGuard( const Coord3D *pos) { m_positionToGuard = *pos; }

	const PolygonTrigger *getAreaToGuard() const { return m_areaToGuard; }
	void setAreaToGuard( const PolygonTrigger *area) { m_areaToGuard = area; }

	void setNemesisID(ObjectID id) { m_nemesisToAttack = id; }
	ObjectID getNemesisID() const { return m_nemesisToAttack; }

	GuardMode getGuardMode() const { return m_guardMode; }
	void setGuardMode(GuardMode guardMode) { m_guardMode = guardMode; }

	Bool lookForInnerTarget();

	static Real getStdGuardRange(const Object* obj);
};

//--------------------------------------------------------------------------------------
/// not in 827A90 (its 2 and 3 instead)
class SageAIGuardInnerState : public State
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(SageAIGuardInnerState, "SageAIGuardInnerState")
public:
	SageAIGuardInnerState( StateMachine *machine ) : State( machine, "AIGuardInner" )
	{
		m_attackState = nullptr;
		m_enterState = nullptr;
	}
	virtual Bool isAttack() const override { return m_attackState ? m_attackState->isAttack() : FALSE; }
	virtual StateReturnType onEnter() override;
	virtual StateReturnType update() override;
	virtual void onExit( StateExitType status ) override;
protected:
	// snapshot interface
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;
private:
	SageAIGuardMachine* getGuardMachine() { return (SageAIGuardMachine*)getMachine(); }

	SageGuardExitConditions m_exitConditions;
	SageAIAttackState *m_attackState;
	SageAIEnterState *m_enterState;
};

//--------------------------------------------------------------------------------------
/// 1 (vtable C52038: enter 7EF930, update 7F7E40)
class SageAIGuardIdleState : public State
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(SageAIGuardIdleState, "SageAIGuardIdleState")
public:
	SageAIGuardIdleState( StateMachine *machine ) : State( machine, "SageAIGuardIdleState" ) { }
	virtual Bool isAttack() const override { return FALSE; }
	virtual Bool isGuardIdle() const override { return TRUE; }
	virtual StateReturnType onEnter() override;
	virtual StateReturnType update() override;
	virtual void onExit( StateExitType status ) override;
protected:
	// snapshot interface
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;
private:
	SageAIGuardMachine* getGuardMachine() { return (SageAIGuardMachine*)getMachine(); }

	UnsignedInt m_nextEnemyScanTime;
	Coord3D			m_guardeePos;						///< Where the object we are guarding was last.
};
EMPTY_DTOR(SageAIGuardIdleState)

//--------------------------------------------------------------------------------------
/// not in 827A90 (its 2 and 3 instead)
class SageAIGuardOuterState : public State
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(SageAIGuardOuterState, "SageAIGuardOuterState")
public:
	SageAIGuardOuterState( StateMachine *machine ) : State( machine, "AIGuardOuter" )
	{
		m_attackState = nullptr;
	}
	virtual Bool isAttack() const override { return m_attackState ? m_attackState->isAttack() : FALSE; }
	virtual StateReturnType onEnter() override;
	virtual StateReturnType update() override;
	virtual void onExit( StateExitType status ) override;
protected:
	// snapshot interface
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;
private:
	SageAIGuardMachine* getGuardMachine() { return (SageAIGuardMachine*)getMachine(); }

	SageGuardExitConditions m_exitConditions;
	SageAIAttackState *m_attackState;
};

//--------------------------------------------------------------------------------------
/// 4 (vtable C58610: enter 8278B0, update 8152F0, cleanup 808C60)
class SageAIGuardReturnState : public SageAIInternalMoveToState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(SageAIGuardReturnState, "SageAIGuardReturnState")
private:
	SageAIGuardMachine* getGuardMachine() { return (SageAIGuardMachine*)getMachine(); }
public:
	SageAIGuardReturnState( StateMachine *machine ) : SageAIInternalMoveToState( machine, "AIGuardReturn" )
	{
		m_nextReturnScanTime = 0;
	}
	virtual Bool isAttack() const override { return FALSE; }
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
EMPTY_DTOR(SageAIGuardReturnState)


//--------------------------------------------------------------------------------------
/// not in 827A90
class SageAIGuardPickUpCrateState : public SageAIPickUpCrateState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(SageAIGuardPickUpCrateState, "SageAIGuardPickUpCrateState")
public:
	SageAIGuardPickUpCrateState( StateMachine *machine );
	virtual Bool isAttack() const override { return FALSE; }
	virtual StateReturnType onEnter() override;
	virtual StateReturnType update() override;
	virtual void onExit( StateExitType status ) override;
};
EMPTY_DTOR(SageAIGuardPickUpCrateState)

//--------------------------------------------------------------------------------------
/// not in 827A90
class SageAIGuardAttackAggressorState : public State
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(SageAIGuardAttackAggressorState, "SageAIGuardAttackAggressorState")
public:
	SageAIGuardAttackAggressorState( StateMachine *machine );
	virtual Bool isAttack() const override { return m_attackState ? m_attackState->isAttack() : FALSE; }
	virtual StateReturnType onEnter() override;
	virtual StateReturnType update() override;
	virtual void onExit( StateExitType status ) override;
protected:
	// snapshot interface
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;
private:
	SageAIGuardMachine* getGuardMachine() { return (SageAIGuardMachine*)getMachine(); }
	SageGuardExitConditions m_exitConditions;
	SageAIAttackState *m_attackState;
};

//--------------------------------------------------------------------------------------
