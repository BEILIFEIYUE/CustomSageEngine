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

// FILE: RA3Team.cpp
// Desc: see RA3Team.h

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include <algorithm>
#include <string>
#include <vector>

#include "Common/LogicSwitch.h"
#include "Common/RA3Player.h"
#include "Common/RA3Team.h"
#include "Common/SageGame.h"
#include "Common/SageTeam.h"
#include "GameLogic/AIPlayer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3ObjectStatuses.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/RA3Scripts.h"
#include "GameLogic/ScriptEngine.h"
#include "GameNetwork/GameInfo.h"

namespace
{

class EnemyFilter : public PartitionFilter
{
public:
	explicit EnemyFilter( const Object *looker ) : m_looker( looker ) { }
	virtual Bool allow( Object *other ) override
	{
		return !other->isEffectivelyDead() && other->isOffMap() == m_looker->isOffMap() && m_looker->getRelationship( other ) == ENEMIES
			&& !other->isKindOf( KINDOF_INERT ) && !RA3GameObjectTemplate::isNamedKindOf( other->getTemplate(), "MOVE_ONLY" );
	}
#if defined(RTS_DEBUG)
	virtual const char *debugGetName() override { return "RA3Team"; }
#endif
private:
	const Object *const m_looker;
};

AIPlayer *makerOf( const Team *team )
{
	const RA3Player *player = RA3Player::of( static_cast<const Player *>(team->getControllingPlayer()) );
	return player != nullptr ? player->getEngineAI() : nullptr;
}

Int countMembers( const Team *team )
{
	Int count = 0;
	for (DLINK_ITERATOR<Object> it = team->iterate_TeamMemberList(); !it.done(); it.advance())
		++count;
	return count;
}

}

//-------------------------------------------------------------------------------------------------
RA3Team::RA3Team( TeamPrototype *proto, TeamID id ) : Team( proto, id )
{
}

RA3Team::~RA3Team()
{
	RA3Scripts::notifyTeamDestroyed( this );
}

void RA3Team::updateGenericScripts()
{
	RA3Scripts::updateGenericScripts( this );
}

void RA3Team::runScript( const AsciiString &name )
{
	RA3Scripts::runTeamScript( name, this );
}

//-------------------------------------------------------------------------------------------------
RA3TeamPrototype::RA3TeamPrototype( TeamFactory *tf, const AsciiString &name, Player *ownerPlayer, Bool isSingleton, Dict *d, TeamPrototypeID id ) :
	TeamPrototype( tf, name, ownerPlayer, isSingleton, d, id )
{
}

RA3TeamPrototype::~RA3TeamPrototype()
{
}

Bool RA3TeamPrototype::hasProductionActions()
{
	return RA3Scripts::productionConditionHasActions( this );
}

void RA3TeamPrototype::runProductionActions( Team *team )
{
	RA3Scripts::runProductionActions( this, team );
}

Bool RA3TeamPrototype::evaluateProductionCondition()
{
	return RA3Scripts::evaluateProductionCondition( this );
}

//-------------------------------------------------------------------------------------------------
Team *RA3TeamFactory::makeTeam( TeamPrototype *proto, TeamID id )
{
	if (RA3Team::stepsOwnWay() && RA3Team::targetsOwnWay())
		return newInstance(RA3Team)( proto, id );
	return newInstance(SageTeam)( proto, id );
}

TeamPrototype *RA3TeamFactory::makePrototype( const AsciiString &name, Player *owner, Bool isSingleton, Dict *d, TeamPrototypeID id )
{
	if (RA3Scripts::ownsTeamScripts())
		return newInstance(RA3TeamPrototype)( this, name, owner, isSingleton, d, id );
	return newInstance(SageTeamPrototype)( this, name, owner, isSingleton, d, id );
}

TeamPrototype *RA3TeamFactory::findByFullName( const AsciiString &name )
{
	// (merge 12-14) the maps without a game info only (SidesList::ParseTeamsListDataChunk)
	const char *slash = (TheGameInfo == nullptr || RA3Scripts::uprisingRules()) ? strchr( name.str(), '/' ) : nullptr;
	if (slash == nullptr || slash[1] == '\0')
		return nullptr;
	const TeamPrototypeMap::const_iterator found = m_prototypes.find( NAMEKEY( AsciiString( slash + 1 ) ) );
	if (found == m_prototypes.end() || found->second == nullptr)
		return nullptr;
	const std::string owner( name.str(), static_cast<size_t>(slash - name.str()) );
	const Player *player = found->second->getControllingPlayer();
	return owner.empty() || player == nullptr || player->getPlayerNameKey() == NAMEKEY( AsciiString( owner.c_str() ) ) ? found->second : nullptr;
}

//-------------------------------------------------------------------------------------------------
Bool RA3Team::stepsOwnWay()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_TEAM_STATE_OLD");
	return RA3Pathfinder::ra3Rules4Game() && RA3Scripts::ownsTeamScripts() && !(old != nullptr && old[0] == '1');
}

Bool RA3Team::targetsOwnWay()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_TEAM_TARGET_OLD");
	return Sage::isRedAlert3Family() && RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/// its first script, how many may be left for "destroyed", then what its units were ordered with
void RA3Team::begin( Team *team )
{
	const TeamTemplateInfo *info = team->m_proto->getTemplateInfo();
	team->m_created = FALSE;
	if (info->m_scriptOnCreate.isNotEmpty())
		RA3Scripts::runTeamScript( info->m_scriptOnCreate, team );
	if (info->m_scriptOnDestroyed.isNotEmpty())
	{
		const Int count = countMembers( team );
		const Int left = static_cast<Int>(static_cast<Real>(count) - info->m_destroyedThreshold * static_cast<Real>(count));
		team->m_destroyThreshold = std::max( 0, std::min( left, count - 1 ) );
	}
	if (AIPlayer *maker = makerOf( team ))
		for (DLINK_ITERATOR<Object> it = team->iterate_TeamMemberList(); !it.done(); it.advance())
			maker->giveOrdered( it.cur() );
}

//-------------------------------------------------------------------------------------------------
Bool RA3Team::seesEnemy( const Team *team )
{
	for (DLINK_ITERATOR<Object> it = team->iterate_TeamMemberList(); !it.done(); it.advance())
	{
		const Object *member = it.cur();
		if (member->isEffectivelyDead())
			continue;
		EnemyFilter enemy( member );
		PartitionFilter *filters[] = { &enemy, nullptr };
		if (ThePartitionManager->getClosestObject( member, member->getVisionRange(), FROM_CENTER_2D, filters ) != nullptr)
			return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3Team::isIdle( const Team *team, Bool &anyone )
{
	Bool idle = TRUE;
	anyone = FALSE;
	for (DLINK_ITERATOR<Object> it = team->iterate_TeamMemberList(); !it.done(); it.advance())
	{
		const AIUpdateInterface *ai = it.cur()->isEffectivelyDead() ? nullptr : it.cur()->getAIUpdateInterface();
		if (ai == nullptr)
			continue;
		anyone = TRUE;
		idle = idle && ai->isIdle();
	}
	return idle;
}

//-------------------------------------------------------------------------------------------------
void RA3Team::empty( const Team *team )
{
	std::vector<Object *> full;
	for (DLINK_ITERATOR<Object> it = team->iterate_TeamMemberList(); !it.done(); it.advance())
	{
		Object *member = it.cur();
		const ContainModuleInterface *contain = member->isDestroyed() || member->isEffectivelyDead() ? nullptr : member->getContain();
		if (contain != nullptr && contain->getContainCount() > 0)
			full.push_back( member );
	}
	for (Object *member : full)
		if (ContainModuleInterface *contain = member->getContain())
			contain->removeAllContained();
}

//-------------------------------------------------------------------------------------------------
void RA3Team::step( Team *team )
{
	team->m_enteredOrExited = FALSE;
	if (!team->m_active)
		return;
	if (team->m_created)
	{
		const AIPlayer *maker = makerOf( team );
		if (maker != nullptr && maker->isMakingTeam( team ))
			return;
		begin( team );
	}

	const TeamTemplateInfo *info = team->m_proto->getTemplateInfo();
	if (team->m_checkEnemySighted && ((team->m_id ^ TheGameLogic->getFrame()) & 7) == 0)
	{
		team->m_prevSeeEnemy = team->m_seeEnemy;
		team->m_seeEnemy = seesEnemy( team );
		if (team->m_seeEnemy != team->m_prevSeeEnemy)
			RA3Scripts::runTeamScript( team->m_seeEnemy ? info->m_scriptOnEnemySighted : info->m_scriptOnAllClear, team );
	}
	if (info->m_scriptOnDestroyed.isNotEmpty())
	{
		team->m_curUnits = countMembers( team );
		if (team->m_curUnits <= team->m_destroyThreshold)
		{
			RA3Scripts::runTeamScript( info->m_scriptOnDestroyed, team );
			team->m_destroyThreshold = -1;		// (once)
		}
	}
	if (info->m_scriptOnIdle.isNotEmpty())
	{
		Bool anyone = FALSE;
		const Bool idle = isIdle( team, anyone );
		if (anyone && idle && team->m_wasIdle)
			RA3Scripts::runTeamScript( info->m_scriptOnIdle, team );
		team->m_wasIdle = idle;
	}
}

//-------------------------------------------------------------------------------------------------
/// 7185B0
static Bool isHiddenFrom( const Object *target, const Player *player )
{
	if (player && player->seesStealthed(target))
		return FALSE;
	for (const char *seen : { "INVISIBLE_DETECTED", "INVISIBLE_DETECTED_BY_FRIEND", "DETECTED" })
		if (RA3WeaponStatuses::isOn(target, seen))
			return FALSE;
	return RA3WeaponStatuses::isOn(target, "STEALTHED") || RA3WeaponStatuses::isOn(target, "CAN_STEALTH_FROM_PRODUCER");
}

Object *RA3Team::target( Team *team )
{
	Object *it = team->m_commonAttackTarget != INVALID_ID ? TheGameLogic->findObjectByID( team->m_commonAttackTarget ) : nullptr;
	if (it != nullptr && (isHiddenFrom( it, team->getControllingPlayer() ) || it->isEffectivelyDead() || it->getContainedBy() != nullptr))
		it = nullptr;
	if (it == nullptr)
		team->m_commonAttackTarget = INVALID_ID;
	return it;
}
