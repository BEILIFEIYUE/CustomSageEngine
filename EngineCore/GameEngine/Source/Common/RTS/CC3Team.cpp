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

// FILE: CC3Team.cpp
// Desc: see CC3Team.h (Command & Conquer 3 1.9 IDA: 0x4A9DAD, 0x49CA9B, 0x498D08, 0x49FE10)

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include <algorithm>
#include <cstring>
#include <string>

#include "Common/CC3Team.h"
#include "Common/Dict.h"
#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/SageGame.h"
#include "Common/WellKnownKeys.h"
#include "GameLogic/AIPlayer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Scripts.h"
#include "GameLogic/ScriptEngine.h"

namespace
{

/// (0x49CA9B, E1) counts members for m_scriptOnDestroyed: a HORDE contributes its contained member count (vtable+408)
Int countHordeAwareUnits( const Team *team, Bool ignoreDead )
{
	Int total = 0;
	for (DLINK_ITERATOR<Object> it = team->iterate_TeamMemberList(); !it.done(); it.advance())
	{
		const Object *obj = it.cur();
		if (ignoreDead && obj->isEffectivelyDead())
			continue;
		const ContainModuleInterface *contain = obj->isKindOf( KINDOF_HORDE ) ? obj->getContain() : nullptr;
		total += contain != nullptr ? static_cast<Int>(contain->getContainCount()) : 1;
	}
	return total;
}

}

//-------------------------------------------------------------------------------------------------
Bool CC3Team::active()
{
	const char *old = CSE_LOGIC_ENV("CSE_CC3_TEAM_OLD");
	return TheGlobalData != nullptr && TheGlobalData->m_ra3Only && Sage::tiberiumGame() && !(old != nullptr && old[0] == '1');
}

/// (0x49FE10, E1) teamUnitType1..7 and teamInitialIdleSeconds * 15 (0xB7E748)
void CC3Team::readMapKeys( Dict &team )
{
	Bool exists = FALSE;
	AsciiString key;
	for (Int i = 1; i <= TeamTemplateInfo::MAX_UNIT_TYPES; ++i)
	{
		key.format( "teamUnitType%d", i );
		const NameKeyType type = NAMEKEY( key );
		const AsciiString unit = team.getAsciiString( type, &exists );
		if (!exists || unit.isEmpty())
			continue;
		const char *raw = unit.str();
		if (const char *colon = strchr( raw, ':' ))
			raw = colon + 1;
		if (raw[0] != '\0')
		{
			const std::string mapped = Sage::objectName( Sage::dataObjectName( raw ) );
			team.setAsciiString( type, AsciiString( mapped.c_str() ) );
		}
	}
	const Int seconds = team.getInt( NAMEKEY( "teamInitialIdleSeconds" ), &exists );
	if (exists)
		team.setInt( TheKey_teamInitialIdleFrames, seconds * LOGICFRAMES_PER_SECOND );
}

//-------------------------------------------------------------------------------------------------
// (0x4A9DAD, E1) CC3 Team does not use RA3's 32-slot m_place cap; takeSlot = FALSE keeps m_place = -1
CC3Team::CC3Team( TeamPrototype *proto, TeamID id ) : RA3Team( proto, id, FALSE )
{
}

CC3Team::~CC3Team()
{
}

// (0x49CA9B, 0x498D08, E1)
void CC3Team::updateState()
{
	if (m_proto == nullptr)
		return;
	m_enteredOrExited = FALSE;
	if (!m_active)
		return;

	const TeamTemplateInfo *info = m_proto->getTemplateInfo();
	if (m_created)
	{
		AIPlayer *maker = makerOf( this );
		if (maker != nullptr && maker->isMakingTeam( this ))
			return;
		m_created = FALSE;
		if (info->m_scriptOnCreate.isNotEmpty())
			runScript( info->m_scriptOnCreate );
		giveEventList( this );
		if (info->m_scriptOnDestroyed.isNotEmpty())
		{
			m_curUnits = countHordeAwareUnits( this, FALSE );
			const Int left = static_cast<Int>(static_cast<Real>(m_curUnits) - info->m_destroyedThreshold * static_cast<Real>(m_curUnits));
			m_destroyThreshold = std::max( 0, std::min( left, m_curUnits - 1 ) );
		}
		if (maker != nullptr)
			for (DLINK_ITERATOR<Object> it = iterate_TeamMemberList(); !it.done(); it.advance())
				maker->giveOrdered( it.cur() );
	}

	if (m_checkEnemySighted && ((m_id ^ TheGameLogic->getFrame()) & 7) == 0)
	{
		m_prevSeeEnemy = m_seeEnemy;
		m_seeEnemy = seesEnemy( this );
		if (m_seeEnemy != m_prevSeeEnemy)
			runScript( m_seeEnemy ? info->m_scriptOnEnemySighted : info->m_scriptOnAllClear );
	}

	if (info->m_scriptOnDestroyed.isNotEmpty())
	{
		const Int prevUnits = m_curUnits;
		m_curUnits = countHordeAwareUnits( this, TRUE );
		if (m_curUnits != prevUnits && m_curUnits <= m_destroyThreshold)
		{
			runScript( info->m_scriptOnDestroyed );
			m_destroyThreshold = -1;
		}
	}

	if (info->m_scriptOnIdle.isNotEmpty())
	{
		Bool anyone = FALSE;
		const Bool idle = isIdle( this, anyone );
		if (anyone && idle && m_wasIdle)
			runScript( info->m_scriptOnIdle );
		m_wasIdle = idle;
	}
}

void CC3Team::updateGenericScripts()
{
	if (RA3Scripts::ownsTeamScripts())
	{
		RA3Team::updateGenericScripts();
		return;
	}
	for (Int i = 0; i < MAX_GENERIC_SCRIPTS; ++i)
	{
		if (!m_shouldAttemptGenericScript[i])
			continue;
		Script *script = m_proto->getGenericScript( i );
		if (script == nullptr)
		{
			m_shouldAttemptGenericScript[i] = FALSE;
			continue;
		}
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
}

void CC3Team::runScript( const AsciiString &name )
{
	if (RA3Scripts::ownsTeamScripts())
		RA3Team::runScript( name );
	else
		TheScriptEngine->runScript( name, this );
}

//-------------------------------------------------------------------------------------------------
CC3TeamPrototype::CC3TeamPrototype( TeamFactory *tf, const AsciiString &name, Player *ownerPlayer, Bool isSingleton, Dict *d, TeamPrototypeID id ) :
	RA3TeamPrototype( tf, name, ownerPlayer, isSingleton, d, id )
{
}

CC3TeamPrototype::~CC3TeamPrototype()
{
}

Bool CC3TeamPrototype::hasProductionActions()
{
	if (RA3Scripts::ownsTeamScripts())
		return RA3TeamPrototype::hasProductionActions();
	const Script *script = TheScriptEngine->findScriptByName( m_teamTemplate.m_productionCondition );
	return script != nullptr && script->getAction() != nullptr;
}

void CC3TeamPrototype::runProductionActions( Team *team )
{
	if (RA3Scripts::ownsTeamScripts())
	{
		RA3TeamPrototype::runProductionActions( team );
		return;
	}
	if (const Script *script = TheScriptEngine->findScriptByName( m_teamTemplate.m_productionCondition ))
		TheScriptEngine->friend_executeAction( script->getAction(), team );
}

Bool CC3TeamPrototype::evaluateProductionCondition()
{
	if (RA3Scripts::ownsTeamScripts())
		return RA3TeamPrototype::evaluateProductionCondition();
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
