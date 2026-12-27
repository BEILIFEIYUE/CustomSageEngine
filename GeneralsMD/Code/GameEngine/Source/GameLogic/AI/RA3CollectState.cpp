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

// RA3CollectState.cpp -- fetching a crate (1.12's state 55).
// Three things send a unit to it, by command 62: the player's click on a crate (B0EA50, message 529 with the crate's id, 4F23E0,
// 4EC890, 82A8F0), a computer player (8C5850: the same message), and a LogicCommand of the type COLLECT (7904E0; no button of the data
// has it). A plain move, a script's too, ends beside or on the crate and gets nothing.

#include "PreRTS.h"

#include "GameLogic/RA3CollectState.h"

#include "Common/LogicSwitch.h"
#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/RA3CrateCollide.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/RA3StateMachine.h"

namespace
{
Bool s_built = FALSE;

/// (79EC40) every crate module of an object
template <class Fn> Bool eachCrateModule( const Object *obj, Fn fn )
{
	Bool any = FALSE;
	for (BehaviorModule **m = obj != nullptr ? obj->getBehaviorModules() : nullptr; m != nullptr && *m != nullptr; ++m)
	{
		if (RA3CrateCollide *crate = dynamic_cast<RA3CrateCollide *>( *m ))
		{
			fn( crate );
			any = TRUE;
		}
	}
	return any;
}
} // namespace

//-------------------------------------------------------------------------------------------------
/// (8208F0) without a goal object it fails; the crate now expects this one; then a move like any other
StateReturnType RA3CollectState::onEnter()
{
	const Object *crate = getMachineGoalObject();
	if (crate == nullptr)
		return STATE_FAILURE;
	m_crate = crate->getID();
	const ObjectID me = getMachineOwner()->getID();
	eachCrateModule( crate, [me]( RA3CrateCollide *module ) { module->expect( me ); } );
	setGoalPos( crate->getPosition() );
	return SageAIInternalMoveToState::onEnter();
}

//-------------------------------------------------------------------------------------------------
/// (8089F0) after the crate where it is now; when it is gone, on to its last place. (Its height rules for a PROJECTILE are not here:
/// none collects)
StateReturnType RA3CollectState::update()
{
	if (const Object *crate = getMachineGoalObject())
		setGoalPos( crate->getPosition() );
	return SageAIInternalMoveToState::update();
}

//-------------------------------------------------------------------------------------------------
/// (8138C0) the crate does not wait for it any more
void RA3CollectState::onExit( StateExitType status )
{
	const ObjectID me = getMachineOwner()->getID();
	eachCrateModule( TheGameLogic->findObjectByID( m_crate ), [me]( RA3CrateCollide *module ) { module->forget( me ); } );
	m_crate = INVALID_ID;
	SageAIInternalMoveToState::onExit( status );
	if (AIUpdateInterface *ai = getMachineOwner()->getAI())
		ai->destroyPath();		// (70D440: its path none)
}

//-------------------------------------------------------------------------------------------------
void RA3CollectState::crc( Xfer *xfer )
{
	SageAIInternalMoveToState::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3CollectState::xfer( Xfer *xfer )
{
	XferVersion version = 1;
	xfer->xferVersion( &version, 1 );
	SageAIInternalMoveToState::xfer( xfer );
	xfer->xferObjectID( &m_crate );
}

//-------------------------------------------------------------------------------------------------
void RA3CollectState::loadPostProcess()
{
	SageAIInternalMoveToState::loadPostProcess();
}

//-------------------------------------------------------------------------------------------------
State *RA3Collect::makeState( StateMachine *machine, const SageFsm::StateDef & )
{
	return newInstance(RA3CollectState)( machine );
}

//-------------------------------------------------------------------------------------------------
void RA3Collect::setBuilt()
{
	s_built = TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3Collect::on()
{
	return s_built && RA3ObjectExtension::isNew( GGC_LOGIC_ENV("GGC_RA3_CRATE_COLLECT_OLD") );
}

//-------------------------------------------------------------------------------------------------
Bool RA3Collect::isCrate( const Object *obj )
{
	return eachCrateModule( obj, []( RA3CrateCollide * ) { } );
}

//-------------------------------------------------------------------------------------------------
Bool RA3Collect::send( Object *unit, Object *crate, CommandSourceType source )
{
	AIUpdateInterface *ai = unit != nullptr ? unit->getAI() : nullptr;
	if (ai == nullptr || !on() || !isCrate( crate ))
		return FALSE;
	return RA3AIUpdateInterface::fromAI( ai )->collect( crate, source );
}
