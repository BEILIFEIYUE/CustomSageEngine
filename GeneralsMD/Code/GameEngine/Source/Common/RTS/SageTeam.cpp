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

// FILE: SageTeam.cpp
// Desc: see SageTeam.h

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/Player.h"
#include "Common/RA3Team.h"
#include "Common/SageTeam.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3Scripts.h"
#include "GameLogic/ScriptEngine.h"

//-------------------------------------------------------------------------------------------------
SageTeam::SageTeam( TeamPrototype *proto, TeamID id ) : Team( proto, id )
{
}

SageTeam::~SageTeam()
{
	if (RA3Scripts::ownsTeamScripts())
		RA3Scripts::notifyTeamDestroyed( this );
}

void SageTeam::updateState()
{
	if (RA3Team::stepsOwnWay())
	{
		RA3Team::step( this );
		return;
	}

	m_enteredOrExited = FALSE;
	if (!m_active)
		return;

	const TeamTemplateInfo *pInfo = m_proto->getTemplateInfo();
	if (m_created)
	{
		m_created = FALSE;
		if (!pInfo->m_scriptOnCreate.isEmpty())
			runScript( pInfo->m_scriptOnCreate );

		if (!pInfo->m_scriptOnDestroyed.isEmpty())
		{
			for (DLINK_ITERATOR<Object> iter = iterate_TeamMemberList(); !iter.done(); iter.advance())
				m_curUnits++;
			m_destroyThreshold = m_curUnits - (m_curUnits * pInfo->m_destroyedThreshold);
			if (m_destroyThreshold > m_curUnits - 1)
				m_destroyThreshold = m_curUnits - 1;
			if (m_destroyThreshold < 0)
				m_destroyThreshold = 0;
		}
	}

	if (m_checkEnemySighted)
	{
		m_prevSeeEnemy = m_seeEnemy;
		m_seeEnemy = FALSE;
		Bool anyAliveInTeam = FALSE;
		for (DLINK_ITERATOR<Object> iter = iterate_TeamMemberList(); !iter.done(); iter.advance())
		{
			if (iter.cur()->isEffectivelyDead())
				continue;

			PartitionFilterRelationship filterTeam( iter.cur(), PartitionFilterRelationship::ALLOW_ENEMIES );
			PartitionFilterAlive filterAlive;
			PartitionFilterSameMapStatus filterMapStatus( iter.cur() );
			PartitionFilter *filters[] = { &filterTeam, &filterAlive, &filterMapStatus, nullptr };
			anyAliveInTeam = TRUE;
			if (ThePartitionManager->getClosestObject( iter.cur(), iter.cur()->getVisionRange(), FROM_CENTER_2D, filters ) != nullptr)
			{
				m_seeEnemy = TRUE;
				break;
			}
		}
		if (anyAliveInTeam && m_prevSeeEnemy != m_seeEnemy)
			runScript( m_seeEnemy ? pInfo->m_scriptOnEnemySighted : pInfo->m_scriptOnAllClear );
	}

	if (!pInfo->m_scriptOnDestroyed.isEmpty())
	{
		const Int prevUnits = m_curUnits;
		m_curUnits = 0;
		for (DLINK_ITERATOR<Object> iter = iterate_TeamMemberList(); !iter.done(); iter.advance())
			if (!iter.cur()->isEffectivelyDead())
				m_curUnits++;
		if (m_curUnits != prevUnits && m_curUnits <= m_destroyThreshold)
		{
			runScript( pInfo->m_scriptOnDestroyed );
			m_destroyThreshold = -1;
		}
	}

	if (!pInfo->m_scriptOnIdle.isEmpty())
	{
		Bool isIdle = TRUE;
		Bool anyAliveInTeam = FALSE;
		for (DLINK_ITERATOR<Object> iter = iterate_TeamMemberList(); !iter.done(); iter.advance())
		{
			if (iter.cur()->isEffectivelyDead())
				continue;
			AIUpdateInterface *ai = iter.cur()->getAIUpdateInterface();
			if (ai == nullptr)
				continue;
			anyAliveInTeam = TRUE;
			if (!ai->isIdle())
				isIdle = FALSE;
		}
		if (anyAliveInTeam && isIdle && m_wasIdle)
			runScript( pInfo->m_scriptOnIdle );
		m_wasIdle = isIdle;
	}
}

void SageTeam::updateGenericScripts()
{
	if (RA3Scripts::ownsTeamScripts())
	{
		RA3Scripts::updateGenericScripts( this );
		return;
	}
	for (Int i = 0; i < MAX_GENERIC_SCRIPTS; ++i)
	{
		if (!m_shouldAttemptGenericScript[i])
			continue;
		Script *script = m_proto->getGenericScript( i );
		if (script != nullptr)
		{
			if (TheScriptEngine->evaluateConditions( script, this ))
			{
				if (script->isOneShot())
					m_shouldAttemptGenericScript[i] = FALSE;
				TheScriptEngine->friend_executeAction( script->getAction(), this );
				AsciiString msg = "Generic script '";
				msg.concat( script->getName() );
				msg.concat( "' run on team " );
				msg.concat( getName() );
				TheScriptEngine->AppendDebugMessage( msg, FALSE );
			}
		}
		else
		{
			m_shouldAttemptGenericScript[i] = FALSE;
		}
	}
}

Object *SageTeam::getTeamTargetObject()
{
	if (RA3Team::targetsOwnWay())
		return RA3Team::target( this );
	if (m_commonAttackTarget == INVALID_ID)
		return nullptr;
	Object *target = TheGameLogic->findObjectByID( m_commonAttackTarget );
	if (target != nullptr &&
	    target->testStatus( OBJECT_STATUS_STEALTHED ) &&
	    !target->testStatus( OBJECT_STATUS_DETECTED ) &&
	    !target->testStatus( OBJECT_STATUS_DISGUISED ))
		target = nullptr;
	if (target != nullptr && target->isEffectivelyDead())
		target = nullptr;
	if (target != nullptr && target->getContainedBy() != nullptr)
		target = nullptr;
	if (target != nullptr && target->isKindOf( KINDOF_AIRCRAFT ))
		target = nullptr;
	if (target == nullptr)
		m_commonAttackTarget = INVALID_ID;
	return target;
}

void SageTeam::runScript( const AsciiString &name )
{
	if (RA3Scripts::ownsTeamScripts())
		RA3Scripts::runTeamScript( name, this );
	else
		TheScriptEngine->runScript( name, this );
}

//-------------------------------------------------------------------------------------------------
SageTeamPrototype::SageTeamPrototype( TeamFactory *tf, const AsciiString &name, Player *ownerPlayer, Bool isSingleton, Dict *d, TeamPrototypeID id ) :
	TeamPrototype( tf, name, ownerPlayer, isSingleton, d, id )
{
}

SageTeamPrototype::~SageTeamPrototype()
{
}

Bool SageTeamPrototype::hasProductionActions()
{
	if (RA3Scripts::ownsTeamScripts())
		return RA3Scripts::productionConditionHasActions( this );
	const Script *script = TheScriptEngine->findScriptByName( m_teamTemplate.m_productionCondition );
	return script != nullptr && script->getAction() != nullptr;
}

void SageTeamPrototype::runProductionActions( Team *team )
{
	if (RA3Scripts::ownsTeamScripts())
	{
		RA3Scripts::runProductionActions( this, team );
		return;
	}
	if (const Script *script = TheScriptEngine->findScriptByName( m_teamTemplate.m_productionCondition ))
		TheScriptEngine->friend_executeAction( script->getAction(), team );
}

Bool SageTeamPrototype::evaluateProductionCondition()
{
	if (RA3Scripts::ownsTeamScripts())
		return RA3Scripts::evaluateProductionCondition( this );
	if (m_productionConditionAlwaysFalse)
		return FALSE;
	if (m_productionConditionScript != nullptr)
	{
		if (TheGameLogic->getFrame() < m_productionConditionScript->getFrameToEvaluate())
			return FALSE;
		const Int delaySeconds = m_productionConditionScript->getDelayEvalSeconds();
		if (delaySeconds > 0)
			m_productionConditionScript->setFrameToEvaluate( TheGameLogic->getFrame() + delaySeconds * LOGICFRAMES_PER_SECOND );
		return TheScriptEngine->evaluateConditions( m_productionConditionScript, nullptr, getControllingPlayer() );
	}
	if (m_teamTemplate.m_productionCondition.isEmpty())
	{
		m_productionConditionAlwaysFalse = TRUE;
		return FALSE;
	}
	const Script *pScript = TheScriptEngine->findScriptByName( m_teamTemplate.m_productionCondition );
	if (pScript != nullptr)
	{
		switch (getControllingPlayer()->getPlayerDifficulty())
		{
			case DIFFICULTY_EASY:
				if (!pScript->isEasy())
				{
					m_productionConditionAlwaysFalse = TRUE;
					return FALSE;
				}
				break;
			case DIFFICULTY_NORMAL:
				if (!pScript->isNormal())
				{
					m_productionConditionAlwaysFalse = TRUE;
					return FALSE;
				}
				break;
			case DIFFICULTY_HARD:
				if (!pScript->isHard())
				{
					m_productionConditionAlwaysFalse = TRUE;
					return FALSE;
				}
				break;
		}
		m_productionConditionScript = pScript->duplicate();
		return TheScriptEngine->evaluateConditions( m_productionConditionScript, nullptr, getControllingPlayer() );
	}
	m_productionConditionAlwaysFalse = TRUE;
	return FALSE;
}
