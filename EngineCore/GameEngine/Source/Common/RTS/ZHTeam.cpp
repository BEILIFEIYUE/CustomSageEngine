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

// FILE: ZHTeam.cpp
// Desc: see ZHTeam.h (its functions were Team.cpp's)

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/Player.h"
#include "Common/ThingTemplate.h"
#include "Common/ZHTeam.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/SidesList.h"

//-------------------------------------------------------------------------------------------------
ZHTeam::ZHTeam( TeamPrototype *proto, TeamID id ) : Team( proto, id )
{
}

ZHTeam::~ZHTeam()
{
}

ZHTeamPrototype::ZHTeamPrototype( TeamFactory *tf, const AsciiString &name, Player *ownerPlayer, Bool isSingleton, Dict *d, TeamPrototypeID id ) :
	TeamPrototype( tf, name, ownerPlayer, isSingleton, d, id )
{
}

ZHTeamPrototype::~ZHTeamPrototype()
{
}

//-------------------------------------------------------------------------------------------------
Team *ZHTeamFactory::makeTeam( TeamPrototype *proto, TeamID id )
{
	return newInstance(ZHTeam)( proto, id );
}

TeamPrototype *ZHTeamFactory::makePrototype( const AsciiString &name, Player *owner, Bool isSingleton, Dict *d, TeamPrototypeID id )
{
	return newInstance(ZHTeamPrototype)( this, name, owner, isSingleton, d, id );
}

//-------------------------------------------------------------------------------------------------
void ZHTeam::runScript( const AsciiString &name )
{
	TheScriptEngine->runScript( name, this );
}

// ------------------------------------------------------------------------
Object *ZHTeam::getTeamTargetObject()
{
	if (m_commonAttackTarget == INVALID_ID) {
		return nullptr;
	}
	Object *target = TheGameLogic->findObjectByID(m_commonAttackTarget);
	if (target) {
		//If the enemy unit is stealthed and not detected, then we can't attack it!
	if( target->testStatus( OBJECT_STATUS_STEALTHED ) &&
			!target->testStatus( OBJECT_STATUS_DETECTED ) &&
			!target->testStatus( OBJECT_STATUS_DISGUISED ) )
		{
			target = nullptr;
		}
	}
	if (target && target->isEffectivelyDead()) {
		target = nullptr;
	}
	if (target && target->getContainedBy()) {
		target = nullptr; // target entered a building or vehicle, so stop targeting.
	}
	if (target && target->isKindOf(KINDOF_AIRCRAFT)) {
		// It is just generally bad to have an aircraft as the team target.
		// Let team members acquire aircraft individually.  jba. [8/27/2003]
		target = nullptr;
	}
	if (target == nullptr) {
		m_commonAttackTarget = INVALID_ID;
	}
	return target;
}

// ------------------------------------------------------------------------
/** Clears m_enteredExited, checks & clears m_created. */
void ZHTeam::updateState()
{
	m_enteredOrExited = false;
	if (!m_active) {
		return;
	}
	const TeamTemplateInfo *pInfo = m_proto->getTemplateInfo();
	if (m_created)
	{
		m_created = false;
		// Run the on create script, if any.
		if (!pInfo->m_scriptOnCreate.isEmpty())
		{
			runScript(pInfo->m_scriptOnCreate);
		}

		// Set up info for the onDestroyed script, if needed.
		if (!pInfo->m_scriptOnDestroyed.isEmpty() )
		{
			for (DLINK_ITERATOR<Object> iter = iterate_TeamMemberList(); !iter.done(); iter.advance())
			{
				m_curUnits++;
			}
			m_destroyThreshold = m_curUnits - (m_curUnits * pInfo->m_destroyedThreshold);
			if (m_destroyThreshold>m_curUnits-1) m_destroyThreshold = m_curUnits-1;
			if (m_destroyThreshold<0) m_destroyThreshold = 0;
		}
	}

	// Do enemy sighted/on clear checks.
	if (m_checkEnemySighted) {
		m_prevSeeEnemy = m_seeEnemy;
		m_seeEnemy = false;
		Bool anyAliveInTeam = false; // If we're all dead, don't do all clear.
		// only consider enemies.
		for (DLINK_ITERATOR<Object> iter = iterate_TeamMemberList(); !iter.done(); iter.advance())
		{
			if (iter.cur()->isEffectivelyDead())
				continue;

			PartitionFilterRelationship	filterTeam(iter.cur(), PartitionFilterRelationship::ALLOW_ENEMIES);

			// and only stuff that is not dead
			PartitionFilterAlive filterAlive;
			PartitionFilterSameMapStatus filterMapStatus(iter.cur());

			PartitionFilter *filters[] = { &filterTeam, &filterAlive, &filterMapStatus, nullptr };
			Real visionRange = iter.cur()->getVisionRange();
			anyAliveInTeam = true;
			Object *pObj = ThePartitionManager->getClosestObject( iter.cur(), visionRange,
				FROM_CENTER_2D, filters );
			if (pObj) {
				m_seeEnemy = true;
				break;
			}
		}
		if (anyAliveInTeam) {
			if (m_prevSeeEnemy != m_seeEnemy)
			{
				if (m_seeEnemy)
				{
					// fire onEnemySighted
					runScript(pInfo->m_scriptOnEnemySighted);
				} else {
					// fire on all clear.
					runScript(pInfo->m_scriptOnAllClear);
				}
			}
		}
	}

	// Do onDestroyed checks.
	if (!pInfo->m_scriptOnDestroyed.isEmpty())
	{
		Int prevUnits = m_curUnits;
		m_curUnits = 0;
		for (DLINK_ITERATOR<Object> iter = iterate_TeamMemberList(); !iter.done(); iter.advance())
		{
			if (iter.cur()->isEffectivelyDead())
				continue;

			m_curUnits++;
		}
		if (m_curUnits != prevUnits && m_curUnits <= m_destroyThreshold)
		{
			runScript(pInfo->m_scriptOnDestroyed);
			m_destroyThreshold = -1; // don't trigger again.
		}
	}

	// Do onIdle checks.
	if (!pInfo->m_scriptOnIdle.isEmpty())
	{
		Bool isIdle = true;
		Bool anyAliveInTeam = false; // If we're all dead, don't do all clear.
		for (DLINK_ITERATOR<Object> iter = iterate_TeamMemberList(); !iter.done(); iter.advance())
		{
			if (iter.cur()->isEffectivelyDead()) {
				continue;
			}
			AIUpdateInterface *ai = iter.cur()->getAIUpdateInterface();
			if (!ai) continue;
			anyAliveInTeam = true;
			if (!ai->isIdle()) {
				isIdle = false;
			}
		}
		if (anyAliveInTeam && isIdle && m_wasIdle)
		{
			runScript(pInfo->m_scriptOnIdle);
		}
		m_wasIdle = isIdle;
	}
}

// ------------------------------------------------------------------------
//DECLARE_PERF_TIMER(updateGenericScripts)
void ZHTeam::updateGenericScripts()
{
	//USE_PERF_TIMER(updateGenericScripts)
	for (Int i = 0; i < MAX_GENERIC_SCRIPTS; ++i) {
		if (m_shouldAttemptGenericScript[i]) {
			// Does the condition succeed? If so, run it. If it is a run once script, also mark that we
			// shouldn't run it again.
			Script *script = m_proto->getGenericScript(i);
			if (script) {
				if (TheScriptEngine->evaluateConditions(script, this)) {
					// It was successful.
					if (script->isOneShot()) {
						m_shouldAttemptGenericScript[i] = false;
					}
					TheScriptEngine->friend_executeAction(script->getAction(), this);
					AsciiString msg = "Generic script '";
					msg.concat(script->getName());
					msg.concat("' run on team ");
					msg.concat(getName());
					TheScriptEngine->AppendDebugMessage(msg, false);
				}
			} else {
				m_shouldAttemptGenericScript[i] = false;
			}
		}
	}
}

// ------------------------------------------------------------------------
Bool ZHTeamPrototype::hasProductionActions()
{
	const Script *script = TheScriptEngine->findScriptByName(m_teamTemplate.m_productionCondition);
	return script && script->getAction();
}

// ------------------------------------------------------------------------
void ZHTeamPrototype::runProductionActions(Team *team)
{
	const Script *script = TheScriptEngine->findScriptByName(m_teamTemplate.m_productionCondition);
	if (script) {
		TheScriptEngine->friend_executeAction(script->getAction(), team);
	}
}

// ------------------------------------------------------------------------
Bool ZHTeamPrototype::evaluateProductionCondition()
{
	if (m_productionConditionAlwaysFalse) {
		// Set if we don't have a script.
		return false;
	}
	if (m_productionConditionScript) {
		// If we are doing periodic evaluation, check the frame.
		if (TheGameLogic->getFrame()<m_productionConditionScript->getFrameToEvaluate()) {
			return false;
		}
		Int delaySeconds = m_productionConditionScript->getDelayEvalSeconds();

		if (delaySeconds>0) {
			m_productionConditionScript->setFrameToEvaluate(TheGameLogic->getFrame()+delaySeconds*LOGICFRAMES_PER_SECOND);
		}
		return TheScriptEngine->evaluateConditions(m_productionConditionScript, nullptr, getControllingPlayer());
	}
	// We don't have a script yet, so check for one.
	if (m_teamTemplate.m_productionCondition.isEmpty()) {
		// No script defined.
		m_productionConditionAlwaysFalse = true;
		return false;
	}
	const Script *pScript = TheScriptEngine->findScriptByName(m_teamTemplate.m_productionCondition);
	if (pScript) {
		// Check difficulty.
		switch (getControllingPlayer()->getPlayerDifficulty() ) {
			case DIFFICULTY_EASY:
				if (!pScript->isEasy()) {
					m_productionConditionAlwaysFalse = true;
					return false;
				}
				break;
			case DIFFICULTY_NORMAL:
				if (!pScript->isNormal()) {
					m_productionConditionAlwaysFalse = true;
					return false;
				}
				break;
			case DIFFICULTY_HARD:
				if (!pScript->isHard()) {
					m_productionConditionAlwaysFalse = true;
					return false;
				}
				break;
		}

		// Make a copy of the script locally, just for paranoia's sake.  We can't be sure
		// exactly what order the teams & scripts will get reset, so be safe.
		m_productionConditionScript = pScript->duplicate();
		return TheScriptEngine->evaluateConditions(m_productionConditionScript, nullptr, getControllingPlayer());
	}
	// Couldn't find a script.
	m_productionConditionAlwaysFalse = true;
	return false;
}
