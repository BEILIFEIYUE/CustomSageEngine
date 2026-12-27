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

// FILE: SageStateMachine.h
// Desc: what runs the machines of a SAGE 2.0 game (Red Alert 3 1.12: 60D7C0 the machine, 609B20 a change of state, 6039A0 a frame, 6149D0 the
//       reset). SageStateKernel has the rules; SageKernelMachine puts them under a machine class in place of StateMachine's

#pragma once

#include "Common/StateMachine.h"

//-------------------------------------------------------------------------------------------------
/// What a machine of Red Alert 3's has besides StateMachine's: the point it was given itself (1.12: +44, by 603A70). A goal object is another thing (+40, 603A40)
/// and does not move it; StateMachine's own point goes to the object's place. A class that has one saves it
struct SageOwnPoint
{
	SageOwnPoint() { m_ownPoint.zero(); }
	Coord3D m_ownPoint;
};

//-------------------------------------------------------------------------------------------------
class SageStateKernel
{
public:
	static void define( StateMachine &machine, StateID id, State *state, StateID successID, StateID failureID, const StateConditionInfo *conditions );
	static State *find( StateMachine &machine, StateID id );		///< nullptr: it has none of that number (609B20)

	static StateReturnType start( StateMachine &machine );			///< into the default state, once
	static void goOnFromStart( StateMachine &machine );			///< one still in its default state: what follows that one's enter, its conditions (609B20 -> 6016A0)
	static StateReturnType update( StateMachine &machine );
	static StateReturnType enter( StateMachine &machine, StateID id );		///< locked or not

	// from outside: a locked machine takes none of these
	static StateReturnType setState( StateMachine &machine, StateID id );
	static StateReturnType reset( StateMachine &machine );
	static void clear( StateMachine &machine );
	static void setGoalObject( StateMachine &machine, const Object *object );
	static void setGoalPosition( StateMachine &machine, const Coord3D *at );

	/// (its +44) the point it was given, wherever its goal object is or was. A machine without one of its own (SageOwnPoint), and any with
	/// GGC_RA3_OWN_POINT_OLD=1: StateMachine's
	static const Coord3D *point( const StateMachine &machine );
	static void forgetPoint( StateMachine &machine );		///< (614950) as an order empties it; not a locked machine's
	static Bool hasOwnPoints();

	static void halt( StateMachine &machine );
	static Object *goalObject( const StateMachine &machine );
	static ObjectID goalObjectID( const StateMachine &machine ) { return machine.m_goalObjectID; }		///< (its +40) also of one that is gone
	static Bool isGoalObjectGone( const StateMachine &machine );
	/// (an old save) without an exit or an enter
	static void putInDefaultFor( StateMachine &machine, const State *gone )
	{
		if ( machine.m_currentState == gone )
			machine.m_currentState = find( machine, machine.m_defaultStateID );
	}
	static Bool isStarted( const StateMachine &machine ) { return machine.m_defaultStateInited; }		///< (machine+122)
	/// (a save) StateMachine's own cannot write a machine that is in no state: its first one stands there while it does. No exit, no enter
	static void standInFirst( StateMachine &machine ) { machine.m_currentState = find( machine, machine.m_defaultStateID ); }
	static void beInNone( StateMachine &machine ) { machine.m_currentState = nullptr; }

private:
	enum { MOST_NESTED = 20 };		///< (6016A0, 601720) states that change in each other's enter

	static StateReturnType settle( StateMachine &machine, State *before, StateReturnType status );
	static StateReturnType leave( State &state, StateID to );
	static StateReturnType finish( State &state, StateReturnType status );
	static StateReturnType askConditions( State &state, StateReturnType otherwise );
	static void forgetGoal( StateMachine &machine );
};

//-------------------------------------------------------------------------------------------------
/// Base: StateMachine, or a machine class that keeps more data
template< class Base >
class SageKernelMachine : public Base
{
public:
	virtual StateReturnType updateStateMachine() override { return runUpdate(); }
	Bool isRunning() const { return m_running; }		///< (6039A0, +121) in its own update
	virtual void clear() override { SageStateKernel::clear( *this ); }
	virtual StateReturnType resetToDefaultState() override { return SageStateKernel::reset( *this ); }
	virtual StateReturnType initDefaultState() override { return SageStateKernel::start( *this ); }
	virtual StateReturnType setState( StateID newStateID ) override { return SageStateKernel::setState( *this, newStateID ); }
	virtual void setGoalObject( const Object *obj ) override { SageStateKernel::setGoalObject( *this, obj ); }
	virtual Object *getGoalObject() override { return SageStateKernel::goalObject( *this ); }
	virtual const Object *getGoalObject() const override { return SageStateKernel::goalObject( *this ); }
	virtual void setGoalPosition( const Coord3D *pos ) override { SageStateKernel::setGoalPosition( *this, pos ); }
	virtual Bool isGoalObjectDestroyed() const override { return SageStateKernel::isGoalObjectGone( *this ); }
	virtual void halt() override { SageStateKernel::halt( *this ); }
	virtual StateReturnType internalSetState( StateID newStateID ) override { return SageStateKernel::enter( *this, newStateID ); }

protected:
	SageKernelMachine( Object *owner, AsciiString name ) : Base( owner, name ) { }

	/// (6039A0) one update may start another of the same machine: the mark is put back as it was
	StateReturnType runUpdate()
	{
		RefCountPtr<StateMachine> hold( this );		// (its owner may go meanwhile)
		const Bool was = m_running;
		m_running = TRUE;
		const StateReturnType result = SageStateKernel::update( *this );
		m_running = was;
		return result;
	}

	virtual void defineState( StateID id, State *state, StateID successID, StateID failureID, const StateConditionInfo *conditions = nullptr ) override
	{
		SageStateKernel::define( *this, id, state, successID, failureID, conditions );
	}
	virtual State *internalGetState( StateID id ) override { return SageStateKernel::find( *this, id ); }

private:
	Bool m_running = FALSE;		///< (not saved: only within a call)
};

typedef SageKernelMachine< StateMachine > SageStateMachine;
