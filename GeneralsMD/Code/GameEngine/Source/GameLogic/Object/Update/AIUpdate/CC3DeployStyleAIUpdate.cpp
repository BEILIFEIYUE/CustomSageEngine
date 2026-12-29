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

// CC3DeployStyleAIUpdate.cpp -- Command & Conquer 3's units that unpack to fight (CC3DeployStyleAIUpdate.h)

#include "PreRTS.h"

#include "Common/NameKeyGenerator.h"
#include "Common/Xfer.h"
#include "GameLogic/SageAIStates.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/CC3KWBodyFilterExtensions.h"
#include "GameLogic/Module/CC3DeployStyleAIUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3StateMachine.h"
#include "GameLogic/SageFsm.h"
#include "GameLogic/Weapon.h"

//-------------------------------------------------------------------------------------------------
/// what the two states share: a time, then over (57F806)
class CC3PackState : public State
{
	MEMORY_POOL_GLUE_ABC( CC3PackState )
public:
	CC3PackState( StateMachine *machine, const char *name ) : State( machine, name ), m_until( 0 ) { }
	virtual StateReturnType update() override { return TheGameLogic->getFrame() < m_until ? STATE_CONTINUE : STATE_SUCCESS; }
protected:
	virtual void crc( Xfer *xfer ) override { xfer->xferUnsignedInt( &m_until ); }
	virtual void xfer( Xfer *xfer ) override
	{
		XferVersion currentVersion = 1;
		XferVersion version = currentVersion;
		xfer->xferVersion( &version, currentVersion );
		xfer->xferUnsignedInt( &m_until );
	}
	virtual void loadPostProcess() override { }

	UnsignedInt m_until;
};
CC3PackState::~CC3PackState() { }

//-------------------------------------------------------------------------------------------------
/// AIDeployState (58C272, 58C2FF)
class CC3DeployState : public CC3PackState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3DeployState, "CC3DeployState" )
public:
	CC3DeployState( StateMachine *machine ) : CC3PackState( machine, "AIDeployState" ) { }
	virtual StateReturnType onEnter() override
	{
		Object *obj = getMachineOwner();
		const CC3DeployStyleAIUpdate *ai = CC3DeployStyleAIUpdate::of( obj );
		if (ai == nullptr)
			return STATE_FAILURE;
		if (RA3WeaponStatuses::isOn( obj, "DEPLOYED" ))
			return STATE_SUCCESS;
		m_until = TheGameLogic->getFrame() + ai->getUnpackFrames();
		obj->setModelConditionState( MODELCONDITION_UNPACKING );
		RA3WeaponStatuses::set( obj, "DEPLOYING", TRUE );
		return STATE_CONTINUE;
	}
	virtual void onExit( StateExitType status ) override
	{
		Object *obj = getMachineOwner();
		obj->clearModelConditionState( MODELCONDITION_UNPACKING );
		obj->setModelConditionState( MODELCONDITION_DEPLOYED );
		RA3WeaponStatuses::set( obj, "DEPLOYING", FALSE );
		RA3WeaponStatuses::set( obj, "DEPLOYED", TRUE );
	}
};
CC3DeployState::~CC3DeployState() { }

//-------------------------------------------------------------------------------------------------
/// AIUnDeployState (58C368, 58C42C)
class CC3UnDeployState : public CC3PackState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3UnDeployState, "CC3UnDeployState" )
public:
	CC3UnDeployState( StateMachine *machine ) : CC3PackState( machine, "AIUnDeployState" ) { }
	virtual StateReturnType onEnter() override
	{
		Object *obj = getMachineOwner();
		CC3DeployStyleAIUpdate *ai = CC3DeployStyleAIUpdate::of( obj );
		if (ai == nullptr)
			return STATE_FAILURE;
		if (!RA3WeaponStatuses::isOn( obj, "DEPLOYED" ))
			return RA3WeaponStatuses::isOn( obj, "DEPLOYING" ) ? STATE_CONTINUE : STATE_FAILURE;
		RA3WeaponStatuses::set( obj, "DEPLOYED", FALSE );
		RA3WeaponStatuses::set( obj, "DEPLOYING", TRUE );
		m_until = TheGameLogic->getFrame() + ai->getPackFrames();
		obj->setModelConditionState( MODELCONDITION_PACKING );
		ai->setPacking( m_until );
		return STATE_CONTINUE;
	}
	virtual void onExit( StateExitType status ) override
	{
		Object *obj = getMachineOwner();
		obj->clearModelConditionState( MODELCONDITION_PACKING );
		obj->clearModelConditionState( MODELCONDITION_DEPLOYED );
		RA3WeaponStatuses::set( obj, "DEPLOYED", FALSE );
		RA3WeaponStatuses::set( obj, "DEPLOYING", FALSE );
		if (CC3DeployStyleAIUpdate *ai = CC3DeployStyleAIUpdate::of( obj ))
			ai->setPacking( 0 );
	}
};
CC3UnDeployState::~CC3UnDeployState() { }

//-------------------------------------------------------------------------------------------------
/// AttackDeployMachine (59C537): 100 / 101 the way there, 102 it unpacks, 104 it fires (its AIAimFireState is our aim and fire),
/// 106 it packs up. Its shots over, or its target out of reach (59104B): 106
class CC3AttackDeployMachine : public SageAttackStateMachine
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3AttackDeployMachine, "CC3AttackDeployMachine" )
public:
	enum { DEPLOY = 102, UNDEPLOY = 106 };
	CC3AttackDeployMachine( Object *owner, SageAIAttackState *attack, Bool follow, Bool attackingObject, Bool forceAttacking ) :
		SageAttackStateMachine( owner, "AIAttackDeployMachine" )
	{
		static const StateConditionInfo OBJECT_CONDITIONS[] =	// (A71F2C)
		{
			StateConditionInfo( sageOutOfWeaponRangeObject, UNDEPLOY, nullptr ),
			StateConditionInfo( sageWantToSquishTarget, CHASE_TARGET, nullptr ),
			StateConditionInfo( sageCannotPossiblyAttackObject, EXIT_MACHINE_WITH_FAILURE, (void *)ATTACK_CONTINUED_TARGET ),
			StateConditionInfo( nullptr, INVALID_STATE_ID, nullptr )
		};
		static const StateConditionInfo FORCED_CONDITIONS[] =	// (A71F5C)
		{
			StateConditionInfo( sageOutOfWeaponRangeObject, UNDEPLOY, nullptr ),
			StateConditionInfo( sageCannotPossiblyAttackObject, EXIT_MACHINE_WITH_FAILURE, (void *)ATTACK_CONTINUED_TARGET_FORCED ),
			StateConditionInfo( sageWantToSquishTarget, CHASE_TARGET, nullptr ),
			StateConditionInfo( nullptr, INVALID_STATE_ID, nullptr )
		};
		static const StateConditionInfo POSITION_CONDITIONS[] =	// (A71F14)
		{
			StateConditionInfo( sageOutOfWeaponRangePosition, UNDEPLOY, nullptr ),
			StateConditionInfo( nullptr, INVALID_STATE_ID, nullptr )
		};
		const StateConditionInfo *conditions = !attackingObject ? POSITION_CONDITIONS : forceAttacking ? FORCED_CONDITIONS : OBJECT_CONDITIONS;
		if (attackingObject)
		{
			defineState( CHASE_TARGET, newInstance(SageAIAttackPursueTargetState)( this, follow, attackingObject, forceAttacking ),
				APPROACH_TARGET, APPROACH_TARGET );
			defineState( APPROACH_TARGET, newInstance(SageAIAttackApproachTargetState)( this, follow, attackingObject, forceAttacking ),
				DEPLOY, UNDEPLOY );
		}
		else
			defineState( CHASE_TARGET, newInstance(SageAIAttackApproachTargetState)( this, follow, attackingObject, forceAttacking ),
				DEPLOY, UNDEPLOY );
		defineState( DEPLOY, newInstance(CC3DeployState)( this ), AIM_AT_TARGET, UNDEPLOY );
		defineState( AIM_AT_TARGET, newInstance(SageAIAttackAimAtTargetState)( this, attackingObject, forceAttacking ), FIRE_WEAPON, UNDEPLOY,
			conditions );
		defineState( FIRE_WEAPON, newInstance(SageAIAttackFireWeaponState)( this, attack ), AIM_AT_TARGET, AIM_AT_TARGET, conditions );
		defineState( UNDEPLOY, newInstance(CC3UnDeployState)( this ), EXIT_MACHINE_WITH_FAILURE, EXIT_MACHINE_WITH_FAILURE );
	}
};
CC3AttackDeployMachine::~CC3AttackDeployMachine() { }

//-------------------------------------------------------------------------------------------------
CC3DeployStyleAIUpdate::CC3DeployStyleAIUpdate( Thing *thing, const ModuleData *moduleData ) : RA3DeployStyleAIUpdate( thing, moduleData ) { }
CC3DeployStyleAIUpdate::~CC3DeployStyleAIUpdate() { }

//-------------------------------------------------------------------------------------------------
CC3DeployStyleAIUpdate *CC3DeployStyleAIUpdate::of( const Object *obj )
{
	return obj != nullptr ? dynamic_cast<CC3DeployStyleAIUpdate *>( const_cast<Object *>( obj )->getAI() ) : nullptr;
}

//-------------------------------------------------------------------------------------------------
SageAttackStateMachine *CC3DeployStyleAIUpdate::makeAttackMachine( Object *owner, SageAIAttackState *attack, Bool follow, Bool attackingObject,
	Bool forceAttacking )
{
	if (of( owner ) == nullptr)
		return nullptr;
	return newInstance(CC3AttackDeployMachine)( owner, attack, follow, attackingObject, forceAttacking );
}

Bool CC3DeployStyleAIUpdate::packsUpAfter( const SageAttackStateMachine *machine )
{
	return dynamic_cast<const CC3AttackDeployMachine *>( machine ) != nullptr;
}

State *CC3DeployStyleAIUpdate::makeUnDeployState( StateMachine *machine )
{
	return newInstance(CC3UnDeployState)( machine );
}

//-------------------------------------------------------------------------------------------------
void CC3DeployStyleAIUpdate::setPacking( UnsignedInt until )
{
	if (until > TheGameLogic->getFrame())
		ra3StartFreeze( until );
	else
		m_ra3FreezeUntil = 0;
}

//-------------------------------------------------------------------------------------------------
/// (5E7FC1) told to attack what it attacks already, or something within its reach
Bool CC3DeployStyleAIUpdate::staysFor( const AICommandParms *parms ) const
{
	if (CC3KWBodyFilterExtensions::deployStyleCannotUndeploy( cannotUndeploy() ))
		return TRUE;
	const Object *obj = getObject();
	const Weapon *weapon = obj->getCurrentWeapon();
	if (parms->m_cmd == AICMD_ATTACK_OBJECT || parms->m_cmd == AICMD_FORCE_ATTACK_OBJECT)
		return parms->m_obj != nullptr && (parms->m_obj == getCurrentVictim() ||
			(weapon != nullptr && weapon->isWithinAttackRange( obj, parms->m_obj )));
	if (parms->m_cmd == AICMD_ATTACK_POSITION)
		return weapon != nullptr && weapon->isWithinAttackRange( obj, &parms->m_pos );
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/// (61B22D) unpacked, or on its way to it: up again first. It is TEMPORARILY_BUSY then: what it is told waits till that is over
/// (60B7B9, 60BFC4: RA3AIUpdateInterface's)
void CC3DeployStyleAIUpdate::aiDoCommand( const AICommandParms *parms )
{
	const Object *obj = getObject();
	if (isAllowedToRespondToAiCommands( parms ) && !ra3FrozenNow() &&
	    (RA3WeaponStatuses::isOn( obj, "DEPLOYED" ) || RA3WeaponStatuses::isOn( obj, "DEPLOYING" )) && !staysFor( parms ))
		if (SageMachine *machine = dynamic_cast<SageMachine *>( getStateMachine() ))
			if (machine->isNative( RA3States::UNDEPLOY ))
				machine->enterGameState( RA3States::UNDEPLOY );
	RA3DeployStyleAIUpdate::aiDoCommand( parms );
}
