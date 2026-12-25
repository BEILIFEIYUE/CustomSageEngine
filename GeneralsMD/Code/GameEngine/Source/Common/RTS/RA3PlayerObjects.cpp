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

// FILE: RA3PlayerObjects.cpp
// Desc: Red Alert 3's player (RA3Player.h): his start, his objects and teams, his end

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "Common/PlayerList.h"
#include "Common/PlayerTemplate.h"
#include "Common/Radar.h"
#include "Common/RA3Player.h"
#include "Common/ResourceGatheringManager.h"
#include "Common/SageGame.h"
#include "Common/Team.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/TunnelTracker.h"
#include "Common/WellKnownKeys.h"
#include "GameClient/ControlBar.h"
#include "GameClient/Drawable.h"
#include "GameClient/GameClient.h"
#include "GameClient/InGameUI.h"
#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/AIPlayer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/GameLogicExtension.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/RA3TeamState.h"
#include "GameLogic/RA3UpgradeTemplate.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/SidesList.h"
#include "GameLogic/SkirmishAI.h"
#include "GameLogic/Squad.h"
#include <algorithm>
#include <vector>

/// Red Alert 3's and Uprising's data under the original's rules, and the switch not set to 1
static Bool isNew( const char *old )
{
	return Sage::isRedAlert3Family() && RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

//=============================================================================
/** (8562F0, E1) his template, his names, whether a skirmish side has his faction, his colours, a human or a computer with its
	* difficulty, the teams of his skirmish side, the managers, no relations nor attackers, his money, no squads.
	* The names of the skirmish side's teams are still the ones from before: the original keeps them, but for "team<Side>", which
	* becomes "team<Player>", and tells them apart by their owner; our TeamFactory knows a team by its name only */
void RA3Player::initFromDict( const Dict *d )
{
	const PlayerTemplate *pt = ThePlayerTemplateStore->findPlayerTemplate( NAMEKEY( d->getAsciiString( TheKey_playerFaction ) ) );
	DEBUG_ASSERTCRASH(pt != nullptr, ("PlayerTemplate %s not found", d->getAsciiString( TheKey_playerFaction ).str()));
	init( pt );

	m_playerDisplayName = d->getUnicodeString( TheKey_playerDisplayName );
	const AsciiString pname = d->getAsciiString( TheKey_playerName );
	m_playerName = pname;
	m_playerNameKey = NAMEKEY( pname );

	Bool exists;
	Int skirmishNdx = -1;
	if (d->getBool( TheKey_playerIsSkirmish, &exists ))
	{
		for (Int i = 0; i < TheSidesList->getNumSkirmishSides(); ++i)
		{
			const AsciiString faction = TheSidesList->getSkirmishSideInfo( i )->getDict()->getAsciiString( TheKey_playerFaction );
			const PlayerTemplate *spt = ThePlayerTemplateStore->findPlayerTemplate( NAMEKEY( faction ) );
			if (spt && spt->getSide() == getSide())
			{
				skirmishNdx = i;
				break;
			}
		}
	}

	if (d->getBool( TheKey_playerIsHuman ))
	{
		setPlayerType( PLAYER_HUMAN, false );
		if (d->getBool( TheKey_playerIsPreorder, &exists ))
			m_isPreorder = TRUE;
		skirmishNdx = -1;
	}
	else
		setPlayerType( PLAYER_COMPUTER, skirmishNdx >= 0 );

	m_mpStartIndex = d->getInt( TheKey_multiplayerStartIndex, &exists );
	if (skirmishNdx >= 0)
	{
		const Int given = d->getInt( TheKey_skirmishDifficulty, &exists );
		if (m_ai)
			m_ai->setAIDifficulty( exists ? (GameDifficulty)given : TheScriptEngine->getGlobalDifficulty() );
		if (!GameLogicExtension::current().ownsSlotTeams())
			takeSkirmishTeams( skirmishNdx, pname );
	}

	deleteInstance(m_resourceGatheringManager);
	m_resourceGatheringManager = newInstance(ResourceGatheringManager);
	deleteInstance(m_tunnelSystem);
	m_tunnelSystem = newInstance(TunnelTracker);

	m_handicap.readFromDict( d );
	m_playerRelations->m_map.clear();
	m_teamRelations->m_map.clear();
	for (Int i = 0; i < MAX_PLAYER_COUNT; ++i)
		m_attackedBy[i] = false;

	Int c = d->getInt( TheKey_playerColor, &exists );
	if (exists)
	{
		m_color = c | 0xff000000;
		m_nightColor = m_color;
	}
	c = d->getInt( TheKey_playerNightColor, &exists );
	if (exists)
		m_nightColor = c | 0xff000000;

	const Int money = d->getInt( TheKey_playerStartMoney, &exists );
	if (exists)
		m_money.deposit( money );

	for (Int i = 0; i < NUM_HOTKEY_SQUADS; ++i)
	{
		deleteInstance(m_squads[i]);
		m_squads[i] = newInstance( Squad );
	}
	deleteInstance(m_currentSelection);
	m_currentSelection = newInstance( Squad );
}

//=============================================================================
/// (8562F0, E1) his own teams go, those of the skirmish side come, his
void RA3Player::takeSkirmishTeams( Int skirmishNdx, const AsciiString &pname )
{
	const AsciiString sideName = TheSidesList->getSkirmishSideInfo( skirmishNdx )->getDict()->getAsciiString( TheKey_playerName );
	m_playerName.format( "%s%d", sideName.str(), m_mpStartIndex );

	for (Int i = 0; i < TheSidesList->getNumTeams(); ++i)
	{
		if (TheSidesList->getTeamInfo( i )->getDict()->getAsciiString( TheKey_teamOwner ) == pname)
		{
			TheSidesList->removeTeam( i );
			--i;
		}
	}

	for (Int i = 0; i < TheSidesList->getNumSkirmishTeams(); ++i)
	{
		if (!(TheSidesList->getSkirmishTeamInfo( i )->getDict()->getAsciiString( TheKey_teamOwner ) == sideName))
			continue;
		Dict teamDict( *TheSidesList->getSkirmishTeamInfo( i )->getDict() );
		AsciiString name;
		name.format( "%s%d", teamDict.getAsciiString( TheKey_teamName ).str(), m_mpStartIndex );
		if (TheSidesList->findTeamInfo( name ))
			continue;
		teamDict.setAsciiString( TheKey_teamOwner, pname );
		teamDict.setAsciiString( TheKey_teamName, name );

		const NameKeyType scripts[] =
		{
			TheKey_teamOnCreateScript,
			TheKey_teamOnIdleScript,
			TheKey_teamOnUnitDestroyedScript,
			TheKey_teamOnDestroyedScript,
			TheKey_teamEnemySightedScript,
			TheKey_teamAllClearScript,
			TheKey_teamProductionCondition
		};
		for (const NameKeyType key : scripts)
			qualifyScript( teamDict, key );
		for (Int j = 0; j < MAX_GENERIC_SCRIPTS; ++j)
		{
			AsciiString hook;
			hook.format( "%s%d", TheNameKeyGenerator->keyToName( TheKey_teamGenericScriptHook ).str(), j );
			qualifyScript( teamDict, NAMEKEY( hook ) );
		}
		TheSidesList->addTeam( &teamDict );
	}
}

//=============================================================================
void RA3Player::qualifyScript( Dict &teamDict, NameKeyType key ) const
{
	Bool exists;
	const AsciiString script = teamDict.getAsciiString( key, &exists );
	if (!exists || script.isEmpty())
		return;
	AsciiString name;
	name.format( "%s%d", script.str(), m_mpStartIndex );
	teamDict.setAsciiString( key, name );
}

//=============================================================================
/** (78DBB0: 7191D0(object, joins), E1) its power, unless it is being built; what a captured one brings (7AEDB0's). The original has no
	* battle plans here. (OpenCNC: the engine's list of idle workers, for its own button only) */
void RA3Player::becomingTeamMember( Object *obj, Bool yes )
{
	if (!obj)
		return;
	if (!obj->getStatusBits().test( OBJECT_STATUS_UNDER_CONSTRUCTION ))
		obj->friend_adjustPowerForPlayer( yes );
	if (yes && this != ThePlayerList->getNeutralPlayer())
		onObjectCaptured( obj );

	if (obj->isKindOf( KINDOF_DOZER ) && obj->getAIUpdateInterface() && obj->getAIUpdateInterface()->isIdle())
	{
		if (yes)
			TheInGameUI->addIdleWorker( obj );
		else
			TheInGameUI->removeIdleWorker( obj, getPlayerIndex() );
	}
}

//=============================================================================
/** (849E50, E1) for each object: whose a garrisoned one seems to be (its container's +88), and a disguised one in the colour it shows
	* him: its own to its friends and to one who does not play, else the one it is disguised as. (OpenCNC: the radar's and the
	* control bar's refresh are our client's) */
void RA3Player::becomingLocalPlayer( Bool yes )
{
	if (!yes)
		return;
	if (TheGameClient)
	{
		RGBColor rgb;
		rgb.setFromInt( m_color );
		TheGameClient->setTeamColor( REAL_TO_INT(rgb.red*255), REAL_TO_INT(rgb.green*255), REAL_TO_INT(rgb.blue*255) );
	}

	if (ThePartitionManager)
	{
		const Bool night = TheGlobalData->m_timeOfDay == TIME_OF_DAY_NIGHT;
		ObjectIterator *iter = ThePartitionManager->iterateAllObjects();
		for (Object *object = iter->first(); object; object = iter->next())
		{
			Bool changed = FALSE;
			if (ContainModuleInterface *contain = object->getContain())
			{
				contain->recalcApparentControllingPlayer();
				changed = TRUE;
			}
			Drawable *draw = object->isKindOf( KINDOF_DISGUISER ) ? object->getDrawable() : nullptr;
			if (draw && object->isDisguised())
			{
				Player *shown = ThePlayerList->getNthPlayer( object->getDisguisedPlayerIndex() );
				if (shown && getRelationship( object->getTeam() ) != ALLIES && isPlayerActive())
					draw->setIndicatorColor( night ? shown->getPlayerNightColor() : shown->getPlayerColor() );
				else
					draw->setIndicatorColor( night ? object->getNightIndicatorColor() : object->getIndicatorColor() );
				changed = TRUE;
			}
			if (changed)
			{
				TheRadar->removeObject( object );
				TheRadar->addObject( object );
			}
		}
		deleteInstance(iter);
	}

	if (TheControlBar)
		TheControlBar->markUIDirty();
}

//=============================================================================
/** (84D460, E1) the scripts are told, then the engine's AI (+28), then the skirmish AI (890BF0). Not here: his red alert's modifier for
	* it (83C6A0), the lasting effects on what is his (84A020) */
void RA3Player::onUnitCreated( Object *factory, Object *unit )
{
	TheScriptEngine->notifyOfObjectCreationOrDestruction();
	m_scoreKeeper.addObjectBuilt( unit );		// (OpenCNC; the original counts in the object's constructor: 79DCC0 -> 8513A0)
	onObjectBuilt( unit, factory != nullptr );
	if (m_ai)
		m_ai->onUnitProduced( factory, unit );
	if (m_skirmishAI)
		m_skirmishAI->onUnitProduced( factory, unit );
}

//=============================================================================
/** (838AB0, 775270, E1: no call of the pathfinder's 7EF570 / 7EF540 in either; 552920 calls 7EF540 where the building is placed)
	* GGC_RA3_BUILT_FOOTPRINT_OLD=1: taken out and put in again when it is complete, as before */
Bool RA3Player::footprintWhenBuilt()
{
	return !isNew( GGC_LOGIC_ENV( "GGC_RA3_BUILT_FOOTPRINT_OLD" ) );
}

//=============================================================================
/** (838AB0, E1) the scripts are told, its power (7191D0), the engine's AI (+32). The original has no announcement of a superweapon
	* here (RA3Eva has them) */
void RA3Player::onStructureConstructionComplete( Object *builder, Object *structure, Bool isRebuild )
{
	TheScriptEngine->notifyOfObjectCreationOrDestruction();

	if (footprintWhenBuilt())
	{
		TheAI->pathfinder()->removeObjectFromPathfindMap( structure );
		TheAI->pathfinder()->addObjectToPathfindMap( structure );
	}

	if (!isRebuild)
	{
		m_scoreKeeper.addObjectBuilt( structure );
		m_scoreKeeper.addMoneySpent( structure->getTemplate()->calcCostToBuild( this ) );
	}
	onObjectBuilt( structure, builder != nullptr );
	structure->friend_adjustPowerForPlayer( TRUE );
	if (m_ai)
		m_ai->onStructureProduced( builder, structure );
	if (m_skirmishAI)
		m_skirmishAI->onStructureProduced( builder, structure );
	if (TheControlBar)
		TheControlBar->markUIDirty();
}

//=============================================================================
/// each team of the player's, as the lists stand
template <typename Act>
static void forEachTeam( const Player::PlayerTeamList &protos, Act act )
{
	for (TeamPrototype *proto : protos)
		for (DLINK_ITERATOR<Team> it = proto->iterate_TeamInstanceList(); !it.done(); it.advance())
			act( it.cur() );
}

//=============================================================================
/// (839E90 -> 8311B0) a team's things in the order they joined it: its squad's; our list has the last one first
static std::vector<Object *> membersInOrder( Team *team )
{
	std::vector<Object *> members;
	for (DLINK_ITERATOR<Object> it = team->iterate_TeamMemberList(); !it.done(); it.advance())
		members.push_back( it.cur() );
	std::reverse( members.begin(), members.end() );
	return members;
}

//=============================================================================
/** (8480A0, E1) who is inside comes out (847F90); all of the team that are neither dead nor gone die (79EA50 with 6 UNRESISTABLE and
	* 1 NORMAL); then those with the KindOf 199 NEVER_CULL_FOR_MP go to the neutral player, no longer CAPTURED (the model condition 219).
	* In the data only ControlPoint has it: a captured oil derrick dies with its owner.
	* Not here: the ones with the status 65 TEMPORARILY_DEFECTED go back to their team (7D0A00), and the Lua event 15 "neutral" */
static void killTeamOf( Team *team )
{
	RA3TeamState::empty( team );
	std::vector<Object *> dying, kept;
	for (Object *obj : membersInOrder( team ))
	{
		if (obj->isDestroyed() || obj->isEffectivelyDead())
			continue;
		if (RA3GameObjectTemplate::isNamedKindOf( obj->getTemplate(), "NEVER_CULL_FOR_MP" ))
			kept.push_back( obj );
		else if (obj->getTeam() == team)
			dying.push_back( obj );
	}
	for (Object *obj : dying)
		obj->kill();
	for (Object *obj : kept)
	{
		obj->setTeam( ThePlayerList->getNeutralPlayer()->getDefaultTeam() );
		obj->clearModelConditionState( MODELCONDITION_CAPTURED );
	}
}

//=============================================================================
/** (84D4E0, 84AAB0, E1) he is dead first of all; his teams are emptied, then killed; his money goes. No exception for a mission's
	* computer player. (A computer's map teams come after his own there; ours are in one list.) GGC_RA3_KILL_PLAYER_OLD=1: as before */
void RA3Player::killPlayer()
{
	if (isNew( GGC_LOGIC_ENV( "GGC_RA3_KILL_PLAYER_OLD" ) ))
	{
		m_isPlayerDead = TRUE;
		forEachTeam( m_playerTeamPrototypes, []( Team *team ) { RA3TeamState::empty( team ); } );
		forEachTeam( m_playerTeamPrototypes, killTeamOf );
		m_money.withdraw( m_money.countMoney() );
		noteDeath();
		return;
	}
	forEachTeam( m_playerTeamPrototypes, []( Team *team ) { team->evacuateTeam(); } );
	m_isPlayerDead = TRUE;
	forEachTeam( m_playerTeamPrototypes, []( Team *team ) { team->killTeam(); } );
	if (TheGameLogic->isInSinglePlayerGame() && getPlayerType() == PLAYER_COMPUTER && !staysDead())
	{
		m_isPlayerDead = FALSE;
		return;
	}
	noteDeath();
	m_money.withdraw( m_money.countMoney() );
}

//=============================================================================
/// (870E10: the client hears of it) the control bar of one who looks on
void RA3Player::noteDeath()
{
	if (!isLocalPlayer() || TheGameLogic->isInShellGame() || TheControlBar == nullptr)
		return;
	if (isPlayerActive())
		TheControlBar->setControlBarSchemeByPlayer( this );
	else
		TheControlBar->setControlBarSchemeByPlayerTemplate( ThePlayerTemplateStore->findPlayerTemplate( NAMEKEY( "FactionObserver" ) ) );
}

//=============================================================================
/** (852670 -> 8460C0, E1) all of his but the KindOf 89 INERT, 132 MOVE_ONLY and 48 IGNORED_IN_GUI; his finished upgrades; his money.
	* Not here: +0x125C, added to mine and set to 0, whose meaning is not known. GGC_RA3_TRANSFER_ALL_OLD=1: as before (all but his
	* beacons, and the money) */
void RA3Player::transferAssetsFromThat( Player *that )
{
	Team *mine = getDefaultTeam();
	if (!mine)
		return;
	if (isNew( GGC_LOGIC_ENV( "GGC_RA3_TRANSFER_ALL_OLD" ) ))
	{
		RA3Player *giver = RA3Player::of( that );
		std::vector<Object *> all;
		forEachTeam( *that->getPlayerTeams(), [&all, giver]( Team *team )
		{
			for (Object *obj : membersInOrder( team ))
				if (obj->getID() != giver->getRA3SpellBook() && !obj->isKindOf( KINDOF_INERT ) && !obj->isKindOf( KINDOF_IGNORED_IN_GUI )
					&& !RA3GameObjectTemplate::isNamedKindOf( obj->getTemplate(), "MOVE_ONLY" ))
					all.push_back( obj );
		} );
		for (Object *obj : all)
			obj->setTeam( mine );
		if (TheRA3UpgradeCenter)
			for (const RA3UpgradeTemplate *upgrade : TheRA3UpgradeCenter->getAllUpgrades())
				if (upgrade && upgrade->getUpgradeType() == RA3_UPGRADE_TYPE_PLAYER && giver->hasRA3UpgradeComplete( upgrade ))
					addRA3Upgrade( upgrade, RA3_UPGRADE_STATUS_COMPLETE );
		const UnsignedInt sum = that->getMoney()->countMoney();
		that->getMoney()->withdraw( sum );
		getMoney()->deposit( sum, TRUE, FALSE );
		return;
	}
	const ThingTemplate *beacon = TheThingFactory->findTemplate( that->getPlayerTemplate()->getBeaconTemplate() );
	std::vector<Object *> things;
	forEachTeam( *that->getPlayerTeams(), [&things, beacon]( Team *team )
	{
		for (DLINK_ITERATOR<Object> it = team->iterate_TeamMemberList(); !it.done(); it.advance())
			if (!it.cur()->getTemplate()->isEquivalentTo( beacon ))
				things.push_back( it.cur() );
	} );
	for (Object *obj : things)
		obj->setTeam( mine );

	const UnsignedInt money = that->getMoney()->countMoney();
	that->getMoney()->withdraw( money );
	getMoney()->deposit( money, TRUE, FALSE );
}

//=============================================================================
/// who can be told something as one of a selection
static Bool takesOrders( const Object *obj )
{
	return obj->getAIUpdateInterface() != nullptr || obj->isKindOf( KINDOF_STRUCTURE ) || obj->isKindOf( KINDOF_ALWAYS_SELECTABLE );
}

std::vector<ObjectID> RA3Player::getSelectedIDs() const
{
	std::vector<ObjectID> ids;
	if (m_currentSelection == nullptr)
		return ids;
	for (const Object *obj : m_currentSelection->getLiveObjects())
	{
		if (!takesOrders( obj ))
			continue;
		// (one named twice has its later place)
		ids.erase( std::remove( ids.begin(), ids.end(), obj->getID() ), ids.end() );
		ids.push_back( obj->getID() );
	}
	return ids;
}

void RA3Player::selectToo( const Object *obj )
{
	if (m_currentSelection == nullptr)
		setCurrentlySelectedAIGroup( nullptr );		// (makes the list)
	if (takesOrders( obj ))
		m_currentSelection->addObjectID( obj->getID() );
}

void RA3Player::deselect( const Object *obj )
{
	const std::vector<ObjectID> ids = getSelectedIDs();
	setCurrentlySelectedAIGroup( nullptr );
	for (const ObjectID id : ids)
		if (id != obj->getID())
			m_currentSelection->addObjectID( id );
}

void RA3Player::selectOnly( const Object *obj )
{
	setCurrentlySelectedAIGroup( nullptr );
	if (obj != nullptr && takesOrders( obj ))
		m_currentSelection->addObjectID( obj->getID() );
}

//=============================================================================
/** (83ECC0 -> 4D54A0, E1) nothing for an empty one: what is selected stays; else its live ones one by one, the first as a new selection,
	* a building only when it is the first. GGC_RA3_SQUAD_SELECT_OLD=1: Generals' (an empty one deselects all, the buildings too) */
void RA3Player::processSelectTeamGameMessage( Int hotkeyNum )
{
	if (!isNew( GGC_LOGIC_ENV( "GGC_RA3_SQUAD_SELECT_OLD" ) ))
	{
		Player::processSelectTeamGameMessage( hotkeyNum );
		return;
	}
	Squad *squad = getHotkeySquad( hotkeyNum );
	if (squad == nullptr || squad->getSizeOfGroup() == 0)
		return;
	const VecObjectPtr members = squad->getLiveObjects();
	setCurrentlySelectedAIGroup( nullptr );
	for (size_t i = 0; i < members.size(); ++i)
		TheGameLogic->selectObject( members[i], i == 0, getPlayerMask() );
}
