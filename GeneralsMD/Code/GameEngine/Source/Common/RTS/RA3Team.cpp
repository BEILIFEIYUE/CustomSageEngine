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

#include "Common/CC3Team.h"
#include "Common/Dict.h"
#include "Common/LogicSwitch.h"
#include "Common/NameKeyGenerator.h"
#include "Common/PlayerList.h"
#include "Common/RA3Player.h"
#include "Common/RA3Team.h"
#include "Common/SageGame.h"
#include "Common/SageTeam.h"
#include "Common/ThingTemplate.h"
#include "Common/WellKnownKeys.h"
#include "GameClient/RA3ObjectScripts.h"
#include "GameLogic/RA3Visibility.h"
#include "GameLogic/AIPlayer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3ObjectStatuses.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/RA3GameLogic.h"
#include "GameLogic/RA3Scripts.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/SidesList.h"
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

Int countMembers( const Team *team )
{
	Int count = 0;
	for (DLINK_ITERATOR<Object> it = team->iterate_TeamMemberList(); !it.done(); it.advance())
		++count;
	return count;
}

}

AIPlayer *RA3Team::makerOf( const Team *team )
{
	const RA3Player *player = RA3Player::of( static_cast<const Player *>(team->getControllingPlayer()) );
	return player != nullptr ? player->getEngineAI() : nullptr;
}

//-------------------------------------------------------------------------------------------------
RA3Team::RA3Team( TeamPrototype *proto, TeamID id ) : RA3Team( proto, id, TRUE )
{
}

RA3Team::RA3Team( TeamPrototype *proto, TeamID id, Bool takeSlot ) : Team( proto, id )
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_TEAM_PLACES_OLD");
	if (takeSlot && proto != nullptr && !(old != nullptr && old[0] == '1'))
		takePlace();
}

/// the first free place, and into the list after the one before it. Only this team's own links change: somebody may be walking the list
void RA3Team::takePlace()
{
	Int place = 0;
	Team *before = nullptr;
	for (DLINK_ITERATOR<Team> it = m_proto->iterate_TeamInstanceList(); !it.done(); it.advance())
	{
		const RA3Team *other = it.cur() != this ? dynamic_cast<const RA3Team *>(it.cur()) : nullptr;
		if (other == nullptr || other->m_place < 0)
			continue;
		if (other->m_place > place)
			break;		// (they stand in their order)
		place = other->m_place + 1;
		before = it.cur();
	}
	m_place = place;
	if (before == nullptr)
		return;			// (Team has put it first)
	m_proto->removeFrom_TeamInstanceList( this );
	Team *after = before->m_dlink_TeamInstanceList.m_next;
	m_dlink_TeamInstanceList.m_prev = before;
	m_dlink_TeamInstanceList.m_next = after;
	before->m_dlink_TeamInstanceList.m_next = this;
	if (after != nullptr)
		after->m_dlink_TeamInstanceList.m_prev = this;
}

namespace
{

template <class Act>
void forEachPrototype( Act act )
{
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
		for (TeamPrototype *proto : *ThePlayerList->getNthPlayer( i )->getPlayerTeams())
			act( proto );
}

}

std::map<TeamID, Int> RA3Team::places()
{
	std::map<TeamID, Int> all;
	forEachPrototype( [&all]( TeamPrototype *proto )
	{
		for (DLINK_ITERATOR<Team> it = proto->iterate_TeamInstanceList(); !it.done(); it.advance())
			if (const RA3Team *team = dynamic_cast<const RA3Team *>(it.cur()))
				if (team->m_place >= 0)
					all[team->getID()] = team->m_place;
	} );
	return all;
}

void RA3Team::setPlaces( const std::map<TeamID, Int> &places )
{
	forEachPrototype( [&places]( TeamPrototype *proto )
	{
		std::vector<RA3Team *> known, others;
		for (DLINK_ITERATOR<Team> it = proto->iterate_TeamInstanceList(); !it.done(); it.advance())
			if (RA3Team *team = dynamic_cast<RA3Team *>(it.cur()))
				if (team->m_place >= 0)
					(places.count( team->getID() ) != 0 ? known : others).push_back( team );
		Int next = 0;
		for (RA3Team *team : known)
		{
			team->m_place = places.find( team->getID() )->second;
			next = std::max( next, team->m_place + 1 );
		}
		std::sort( known.begin(), known.end(), []( const RA3Team *a, const RA3Team *b ) { return a->m_place < b->m_place; } );
		std::sort( others.begin(), others.end(), []( const RA3Team *a, const RA3Team *b ) { return a->getID() < b->getID(); } );
		for (RA3Team *team : others)
		{
			team->m_place = next++;
			known.push_back( team );
		}
		for (RA3Team *team : known)
			proto->removeFrom_TeamInstanceList( team );
		for (size_t i = known.size(); i-- > 0;)
			proto->prependTo_TeamInstanceList( known[i] );
	} );
}

RA3Team::~RA3Team()
{
	RA3Scripts::notifyTeamDestroyed( this );
}

std::vector<Object *> RA3Team::membersInOrder( const Team *team )
{
	std::vector<Object *> members;
	if (team == nullptr)
		return members;
	for (DLINK_ITERATOR<Object> it = team->iterate_TeamMemberList(); !it.done(); it.advance())
		members.push_back( it.cur() );
	const char *old = CSE_LOGIC_ENV("CSE_RA3_TEAM_ORDER_OLD");
	if (RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !(old != nullptr && old[0] == '1'))
		std::reverse( members.begin(), members.end() );
	return members;
}

void RA3Team::updateGenericScripts()
{
	if (!hasPlace())
		return;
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
	if (CC3Team::active())
		return newInstance(CC3Team)( proto, id );
	if (RA3Team::stepsOwnWay() && RA3Team::targetsOwnWay())
		return newInstance(RA3Team)( proto, id );
	return newInstance(SageTeam)( proto, id );
}

/// its maps name a team's units "GameObject:<name>", and its time limit is teamInitialIdleSeconds: 84B820 makes frames of it
static void readMapKeys( Dict &team )
{
	Bool exists = FALSE;
	AsciiString key;
	for (Int i = 1; i <= TeamTemplateInfo::MAX_UNIT_TYPES; ++i)
	{
		key.format( "teamUnitType%d", i );
		const NameKeyType type = NAMEKEY( key );
		const AsciiString unit = team.getAsciiString( type, &exists );
		if (const char *colon = exists ? strchr( unit.str(), ':' ) : nullptr)
			team.setAsciiString( type, AsciiString( colon + 1 ) );
	}
	const Int seconds = team.getInt( NAMEKEY( "teamInitialIdleSeconds" ), &exists );
	if (exists)
		team.setInt( TheKey_teamInitialIdleFrames, seconds * LOGICFRAMES_PER_SECOND );
}

TeamPrototype *RA3TeamFactory::makePrototype( const AsciiString &name, Player *owner, Bool isSingleton, Dict *d, TeamPrototypeID id )
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_TEAM_MAP_KEYS_OLD");
	Dict own;
	if (CC3Team::active())
	{
		if (d != nullptr)
		{
			own = *d;
			CC3Team::readMapKeys( own );
			d = &own;
		}
		return newInstance(CC3TeamPrototype)( this, name, owner, isSingleton, d, id );
	}
	if (d != nullptr && Sage::isRedAlert3Family() && !(old != nullptr && old[0] == '1'))
	{
		own = *d;
		readMapKeys( own );
		d = &own;
	}
	if (RA3Scripts::ownsTeamScripts())
		return newInstance(RA3TeamPrototype)( this, name, owner, isSingleton, d, id );
	return newInstance(SageTeamPrototype)( this, name, owner, isSingleton, d, id );
}

TeamPrototype *RA3TeamFactory::findByFullName( const AsciiString &name )
{
	// (merge 12-14) the maps without a game info only (SidesList::ParseTeamsListDataChunk)
	const char *slash = (TheGameInfo == nullptr || RA3GameLogic::namesByStart()) ? strchr( name.str(), '/' ) : nullptr;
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
namespace
{

Bool queriesAsBefore()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_TEAM_QUERIES_OLD");
	return old != nullptr && old[0] == '1';
}

/// somebody of the team who is there and passes
template <class Passes>
Bool anyMember( const Team *team, Passes passes )
{
	for (DLINK_ITERATOR<Object> it = team->iterate_TeamMemberList(); !it.done(); it.advance())
		if (!it.cur()->isEffectivelyDead() && !it.cur()->isDestroyed() && passes( it.cur() ))
			return TRUE;
	return FALSE;
}

}

/// (851B40, E1) neither +172, the default team, nor +16 of his +140. Both are singletons (865770, 854C00), so it is said twice, as there
Bool RA3Team::staysWhenEmpty() const
{
	const RA3Player *owner = RA3Player::of( getControllingPlayer() );
	return Team::staysWhenEmpty() || (owner != nullptr && owner->getScriptTeam() == this);
}

Bool RA3Team::hasAnyUnits() const
{
	if (queriesAsBefore())
		return Team::hasAnyUnits();
	return anyMember( this, []( const Object *obj )
	{
		return !obj->isKindOf( KINDOF_STRUCTURE ) && !obj->isKindOf( KINDOF_PROJECTILE )
			&& !RA3GameObjectTemplate::isNamedKindOf( obj->getTemplate(), "IGNORE_FOR_VICTORY" );
	} );
}

Bool RA3Team::hasAnyObjects() const
{
	if (queriesAsBefore())
		return Team::hasAnyObjects();
	return anyMember( this, []( const Object *obj ) { return !obj->isKindOf( KINDOF_PROJECTILE ) && !obj->isKindOf( KINDOF_INERT ); } );
}

void RA3Team::countObjectsByThingTemplate( Int numTmplates, const ThingTemplate* const* things, Bool ignoreDead, Int *counts, Bool ignoreUnderConstruction ) const
{
	if (queriesAsBefore())
	{
		Team::countObjectsByThingTemplate( numTmplates, things, ignoreDead, counts, ignoreUnderConstruction );
		return;
	}
	for (DLINK_ITERATOR<Object> it = iterate_TeamMemberList(); !it.done(); it.advance())
	{
		const Object *obj = it.cur();
		if (RA3WeaponStatuses::isOn( obj, "CLONED" ) || (ignoreDead && obj->isEffectivelyDead())
			|| (ignoreUnderConstruction && obj->testStatus( OBJECT_STATUS_UNDER_CONSTRUCTION )))
			continue;
		for (Int i = 0; i < numTmplates; ++i)
			if (obj->getTemplate()->isEquivalentTo( things[i] ))
			{
				++counts[i];
				break;
			}
	}
}

//-------------------------------------------------------------------------------------------------
Bool RA3Team::stepsOwnWay()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_TEAM_STATE_OLD");
	return RA3Pathfinder::ra3Rules4Game() && RA3Scripts::ownsTeamScripts() && !(old != nullptr && old[0] == '1');
}

Bool RA3Team::targetsOwnWay()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_TEAM_TARGET_OLD");
	return Sage::isRedAlert3Family() && RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/// (842910's first part, E1) its first script, how many may be left for "destroyed", then what its units were ordered with. (83D080 also waits, for a
/// team a computer makes, until none of it is under construction and its hordes are full: what a factory lets go is complete, and the data's
/// one HORDE is the kit's example Squad, which nothing names, E2)
void RA3Team::begin( Team *team )
{
	runCreated( team );
	giveEventList( team );
	countDown( team );
	if (AIPlayer *maker = makerOf( team ))
		for (DLINK_ITERATOR<Object> it = team->iterate_TeamMemberList(); !it.done(); it.advance())
			maker->giveOrdered( it.cur() );
}

/// (842910; 84B68E: teamEventsList) those that live have the list the map names for the team's events. No official map names one
void RA3Team::giveEventList( const Team *team )
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_TEAM_EVENTS_OLD");
	TeamsInfo *info = TheSidesList != nullptr ? TheSidesList->findTeamInfo( team->m_proto->getName() ) : nullptr;
	if (info == nullptr || (old != nullptr && old[0] == '1'))
		return;
	Bool exists = FALSE;
	const AsciiString list = info->getDict()->getAsciiString( NAMEKEY( "teamEventsList" ), &exists );
	if (!exists || list.isEmpty())
		return;
	for (DLINK_ITERATOR<Object> it = team->iterate_TeamMemberList(); !it.done(); it.advance())
		if (!it.cur()->isEffectivelyDead())
			RA3ObjectScripts::givenLists()[it.cur()->getID()] = list;
}

void RA3Team::runCreated( Team *team )
{
	const TeamTemplateInfo *info = team->m_proto->getTemplateInfo();
	team->m_created = FALSE;
	if (info->m_scriptOnCreate.isNotEmpty())
		team->runScript( info->m_scriptOnCreate );
}

/// how many may be left for its "destroyed"
void RA3Team::countDown( Team *team )
{
	const TeamTemplateInfo *info = team->m_proto->getTemplateInfo();
	if (info->m_scriptOnDestroyed.isNotEmpty())
	{
		const Int count = countMembers( team );
		const Int left = static_cast<Int>(static_cast<Real>(count) - info->m_destroyedThreshold * static_cast<Real>(count));
		team->m_destroyThreshold = std::max( 0, std::min( left, count - 1 ) );
	}
}

//-------------------------------------------------------------------------------------------------
/// (842910's second part, E1) one of it that lives has an enemy in its sight, from centre to centre: the first one found ends the look
Bool RA3Team::seesEnemy( const Team *team )
{
	Bool seen = FALSE;
	for (DLINK_ITERATOR<Object> it = team->iterate_TeamMemberList(); !seen && !it.done(); it.advance())
	{
		const Object *looker = it.cur();
		if (looker->isEffectivelyDead())
			continue;
		EnemyFilter enemies( looker );
		PartitionFilter *filters[] = { &enemies, nullptr };
		seen = ThePartitionManager->getClosestObject( looker, looker->getVisionRange(), FROM_CENTER_2D, filters ) != nullptr;
	}
	return seen;
}

//-------------------------------------------------------------------------------------------------
/// (842910's last part, E1) all of it that live and have an AI stand idle; anyone: there is one such
Bool RA3Team::isIdle( const Team *team, Bool &anyone )
{
	Int thinkers = 0, idlers = 0;
	for (DLINK_ITERATOR<Object> it = team->iterate_TeamMemberList(); !it.done(); it.advance())
	{
		if (it.cur()->isEffectivelyDead())
			continue;
		if (const AIUpdateInterface *ai = it.cur()->getAIUpdateInterface())
		{
			++thinkers;
			idlers += ai->isIdle() ? 1 : 0;
		}
	}
	anyone = thinkers > 0;
	return idlers == thinkers;
}

//-------------------------------------------------------------------------------------------------
/// (847F90, E1) those of it that are there, live and carry somebody are found first, then each lets all of them out
void RA3Team::empty( const Team *team )
{
	std::vector<Object *> carriers;
	for (DLINK_ITERATOR<Object> it = team->iterate_TeamMemberList(); !it.done(); it.advance())
	{
		Object *carrier = it.cur();
		if (carrier->isDestroyed() || carrier->isEffectivelyDead())
			continue;
		const ContainModuleInterface *hold = carrier->getContain();
		if (hold != nullptr && hold->getContainCount() != 0)
			carriers.push_back( carrier );
	}
	for (Object *carrier : carriers)
		if (ContainModuleInterface *hold = carrier->getContain())
			hold->removeAllContained();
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
			team->runScript( team->m_seeEnemy ? info->m_scriptOnEnemySighted : info->m_scriptOnAllClear );
	}
	if (info->m_scriptOnDestroyed.isNotEmpty())
	{
		team->m_curUnits = countMembers( team );
		if (team->m_curUnits <= team->m_destroyThreshold)
		{
			team->runScript( info->m_scriptOnDestroyed );
			team->m_destroyThreshold = -1;		// (once)
		}
	}
	if (info->m_scriptOnIdle.isNotEmpty())
	{
		Bool anyone = FALSE;
		const Bool idle = isIdle( team, anyone );
		if (anyone && idle && team->m_wasIdle)
			team->runScript( info->m_scriptOnIdle );
		team->m_wasIdle = idle;
	}
}

//-------------------------------------------------------------------------------------------------
/// 7185B0 (E1): the statuses and how it shows (6FDA40), so a spy in disguise is not hidden: the engine's STEALTHED is on him all the same.
/// CSE_RA3_TEAM_TARGET_HIDDEN_OLD=1: the statuses alone, the team gave him up
static Bool isHiddenFrom( const Object *target, const Player *player )
{
	const char *old = CSE_LOGIC_ENV( "CSE_RA3_TEAM_TARGET_HIDDEN_OLD" );
	if (Sage::isRedAlert3Family() && !(old != nullptr && old[0] == '1'))
		return RA3Visibility::hiddenFrom( target, player );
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
