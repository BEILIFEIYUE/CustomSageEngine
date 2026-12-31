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

// CC3AIUpdateInterface.cpp -- Command & Conquer 3: the units' AI module (AIUpdate)

#include "PreRTS.h"

#include "Common/ActionManager.h"
#include "Common/CustomSageRules.h"
#include "Common/Xfer.h"
#include "GameLogic/SageAIStates.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/CC3AIUpdateInterface.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/RA3CreateAndEnterObjectSpecialPower.h"
#include "GameLogic/Module/RA3HordeContain.h"
#include "GameLogic/Module/RA3TransportHelicopterAIUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Orders.h"
#include "GameLogic/SageFsm.h"

#include <vector>

//-------------------------------------------------------------------------------------------------
/// 56 AIMoveToPositionAndEnterState (59155D, 5A48B0, 598E69): it tells the transport that it wants to get in, goes there, and gets
/// in once that has landed. (Not here: letting an enemy's passengers out of it first)
class CC3MoveToPositionAndEnterState : public SageAIMoveToState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3MoveToPositionAndEnterState, "CC3MoveToPositionAndEnterState" )
public:
	enum { ID = 56 };
	CC3MoveToPositionAndEnterState( StateMachine *machine ) : SageAIMoveToState( machine ), m_told( INVALID_ID ) { }
	virtual StateReturnType onEnter() override;
	virtual StateReturnType update() override;
	virtual void onExit( StateExitType status ) override;

protected:
	virtual void xfer( Xfer *xfer ) override
	{
		XferVersion currentVersion = 1;
		XferVersion version = currentVersion;
		xfer->xferVersion( &version, currentVersion );
		SageAIMoveToState::xfer( xfer );
		xfer->xferObjectID( &m_told );
	}

private:
	ObjectID m_told;	///< whom it has told
};
CC3MoveToPositionAndEnterState::~CC3MoveToPositionAndEnterState() { }

StateReturnType CC3MoveToPositionAndEnterState::onEnter()
{
	Object *obj = getMachineOwner(), *target = getMachineGoalObject();
	if (target == nullptr || target->getContain() == nullptr)
		return STATE_FAILURE;
	obj->getAI()->ignoreObstacle( target );
	const StateReturnType status = SageAIMoveToState::onEnter();
	target->getContain()->onObjectWantsToEnterOrExit( obj, WANTS_TO_ENTER );
	m_told = target->getID();
	return status == STATE_SUCCESS ? STATE_CONTINUE : status;
}

StateReturnType CC3MoveToPositionAndEnterState::update()
{
	Object *obj = getMachineOwner(), *target = getMachineGoalObject();
	AIUpdateInterface *ai = obj->getAI();
	if (target == nullptr || target->isEffectivelyDead() ||
	    !TheActionManager->canEnterObject( obj, target, ai->getLastCommandSource(), CHECK_CAPACITY ))
		return STATE_FAILURE;
	StateReturnType status = SageAIMoveToState::update();
	const RA3TransportHelicopterAIUpdate *flies = RA3TransportHelicopterAIUpdate::of( target );
	if (flies != nullptr && !flies->isLanded())
		return STATE_CONTINUE;
	RA3HordeContain *horde = RA3HordeContain::of( obj );
	if (status == STATE_CONTINUE && horde != nullptr && horde->isMemberWithin( *target->getPosition(), target->getGeometryInfo().getBoundingCircleRadius() ))
		status = STATE_SUCCESS;
	if (status != STATE_SUCCESS)
		return status;
	const CommandSourceType source = ai->getLastCommandSource();
	if (horde != nullptr)
		horde->enter( target, source );
	else
		RA3Orders::aiEnter( ai, RA3Orders::ORIGIN_TRANSPORT, target, source );
	return STATE_SUCCESS;
}

void CC3MoveToPositionAndEnterState::onExit( StateExitType status )
{
	Object *obj = getMachineOwner();
	RA3WeaponStatuses::set( obj, "CAN_ENTER_ANYTHING", FALSE );
	if (AIUpdateInterface *ai = obj->getAI())
		ai->ignoreObstacle( nullptr );
	const Object *target = TheGameLogic->findObjectByID( m_told );
	if (target != nullptr && target->getContain() != nullptr)
		target->getContain()->onObjectWantsToEnterOrExit( obj, WANTS_NEITHER );
	m_told = INVALID_ID;
	SageAIMoveToState::onExit( status );
}

static State *makeMoveAndEnter( StateMachine *machine, const SageFsm::StateDef & ) { return newInstance(CC3MoveToPositionAndEnterState)( machine ); }

//-------------------------------------------------------------------------------------------------
AIStateMachine *CC3AIUpdateInterface::makeCC3EnterStateMachine( Object *obj, const ModuleData *moduleData, Bool &outCalls )
{
	outCalls = RA3CreateAndEnterObjectSpecialPower::of( obj, FALSE ) != nullptr;
	const SageFsm::GameTable *table = CustomSageRules::fsmTable( obj );
	if (!outCalls || !RA3CreateAndEnterObjectSpecialPower::entersLater() || table == nullptr || table->root[0] == nullptr ||
	    static_cast<const RA3AIUpdateModuleData *>( moduleData )->m_stateMachineMode != 0)
		return nullptr;
	static std::vector<SageFsm::StateDef> s_rows;
	static SageFsm::MachineDef s_machine;
	if (s_rows.empty())
	{
		const SageFsm::StateDef enter = { CC3MoveToPositionAndEnterState::ID, "AIMoveToPositionAndEnterState", makeMoveAndEnter, 0, 0, 0, nullptr, 0, nullptr, 0 };
		s_rows.assign( table->root[0]->rows, table->root[0]->rows + table->root[0]->count );
		s_rows.push_back( enter );
		s_machine = *table->root[0];
		s_machine.rows = &s_rows[0];
		s_machine.count = (UnsignedShort)s_rows.size();
	}
	return newInstance(SageMachine)( obj, table, 0, &s_machine, "AIUpdateInterfaceMachine" );
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime CC3AIUpdateInterface::updateCC3CalledTransport( RA3AIUpdateInterface *self, Object *obj, AIStateMachine *stateMachine, SetCommandSourceFn setCmdSrc, Bool calls, UpdateSleepTime baseSleep )
{
	RA3CreateAndEnterObjectSpecialPower *power = calls ? RA3CreateAndEnterObjectSpecialPower::of( obj, TRUE ) : nullptr;
	if (power == nullptr)
		return baseSleep;
	if (!self->isIdle() || obj->isEffectivelyDead())
		return UPDATE_SLEEP_NONE;
	Object *called = TheGameLogic->findObjectByID( power->getCalled() );
	power->setCalled( INVALID_ID );
	SageMachine *machine = dynamic_cast<SageMachine *>( stateMachine );
	if (called == nullptr || machine == nullptr)
		return baseSleep;
	machine->clear();
	machine->setGoalObject( called );
	setCmdSrc( self, CMD_FROM_PLAYER );
	machine->enterGameState( CC3MoveToPositionAndEnterState::ID );
	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
CC3AIUpdateInterface::CC3AIUpdateInterface( Thing *thing, const ModuleData *moduleData )
	: RA3AIUpdateInterface( thing, moduleData )
{
}

//-------------------------------------------------------------------------------------------------
CC3AIUpdateInterface::~CC3AIUpdateInterface()
{
}

//-------------------------------------------------------------------------------------------------
/// one that calls a transport has 56 too
AIStateMachine *CC3AIUpdateInterface::makeStateMachine()
{
	if (AIStateMachine *sm = makeCC3EnterStateMachine( getObject(), getModuleData(), m_calls ))
		return sm;
	return RA3AIUpdateInterface::makeStateMachine();
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime CC3AIUpdateInterface::update()
{
	const UpdateSleepTime sleep = RA3AIUpdateInterface::update();
	return updateCC3CalledTransport( this, getObject(), getStateMachine(),
		+[]( RA3AIUpdateInterface *s, CommandSourceType src ) { static_cast<CC3AIUpdateInterface *>( s )->setLastCommandSource( src ); },
		m_calls, sleep );
}
