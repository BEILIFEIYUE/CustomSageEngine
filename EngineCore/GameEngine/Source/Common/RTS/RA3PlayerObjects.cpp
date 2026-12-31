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
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/RA3RedAlertManager.h"
#include "Common/GameUtility.h"
#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "Common/PlayerList.h"
#include "Common/PlayerTemplate.h"
#include "Common/Radar.h"
#include "Common/RA3Player.h"
#include "Common/RA3Team.h"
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
#include "GameLogic/Module/RA3InfiltratorContain.h"
#include "GameLogic/Module/RA3LureObjectsUpdate.h"
#include "GameLogic/Module/RA3ProductionUpdate.h"
#include "GameLogic/Module/RA3StructureUnpackUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/RA3Scripts.h"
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
/** (8562F0, E1) his template, his names, whether a skirmish side has his faction (844A70: his very template), his colours, a human or a
	* computer with its difficulty (the game's, when his side says none), the managers, no relations nor attackers, his money, no squads. The
	* teams and the scripts of his skirmish side: RA3GameLogic's giveSkirmishSides, before there are players.
	* Not here: playerRadarColor (+132, which only the radar's picture of a bridge asks for, A98E70), playerFactionIcon (+4672), and the place of
	* his Player_N_Start (+4900), which ours looks up when it is asked for */
void RA3Player::initFromDict( const Dict *d )
{
	const PlayerTemplate *pt = ThePlayerTemplateStore->findPlayerTemplate( NAMEKEY( d->getAsciiString( TheKey_playerFaction ) ) );
	DEBUG_ASSERTCRASH(pt != nullptr, ("PlayerTemplate %s not found", d->getAsciiString( TheKey_playerFaction ).str()));
	init( pt );

	m_playerDisplayName = d->getUnicodeString( TheKey_playerDisplayName );
	const AsciiString pname = d->getAsciiString( TheKey_playerName );
	m_playerName = pname;
	m_playerNameKey = NAMEKEY( pname );

	const Bool teamsAreGiven = GameLogicExtension::current().ownsSlotTeams();	// (giveSkirmishSides; else the way before it)
	Bool exists;
	Int skirmishNdx = -1;
	if (d->getBool( TheKey_playerIsSkirmish, &exists ))
	{
		for (Int i = 0; i < TheSidesList->getNumSkirmishSides(); ++i)
		{
			const AsciiString faction = TheSidesList->getSkirmishSideInfo( i )->getDict()->getAsciiString( TheKey_playerFaction );
			const PlayerTemplate *spt = ThePlayerTemplateStore->findPlayerTemplate( NAMEKEY( faction ) );
			if (spt && (teamsAreGiven ? spt == pt : spt->getSide() == getSide()))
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
	if (skirmishNdx >= 0 || teamsAreGiven)
	{
		const Int given = d->getInt( TheKey_skirmishDifficulty, &exists );
		if (m_ai)
			m_ai->setAIDifficulty( exists ? (GameDifficulty)given : TheScriptEngine->getGlobalDifficulty() );
	}
	if (skirmishNdx >= 0 && !teamsAreGiven)
		takeSkirmishTeams( skirmishNdx, pname );

	deleteInstance(m_resourceGatheringManager);
	m_resourceGatheringManager = newInstance(ResourceGatheringManager);
	deleteInstance(m_tunnelSystem);
	m_tunnelSystem = newInstance(TunnelTracker);

	m_handicap.readFromDict( d );
	if (d->getType( NAMEKEY( "playerHandicap" ) ) == Dict::DICT_INT)
		setRA3HandicapPercent( d->getInt( NAMEKEY( "playerHandicap" ) ) );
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
/// (CSE_RA3_SIDES_OLD=1, and the other games) his own teams go, those of the skirmish side come, each with his place's number behind its name and its
/// scripts'. Red Alert 3's own way: RA3GameLogic's giveSkirmishSides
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
	* battle plans here. (CustomSageEngine: the engine's list of idle workers, for its own button only) */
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
/** (849E50 -> 6D76C0, 7201B0, E1) a disguised one shows its own colour to its friends and to one who does not play, else the colour of whom
	* it is disguised as */
void RA3Player::showDisguise( Object *disguised ) const
{
	Drawable *draw = disguised->getDrawable();
	if (draw == nullptr)
		return;
	const Bool night = TheGlobalData->m_timeOfDay == TIME_OF_DAY_NIGHT;
	const Bool fooled = isPlayerActive() && getRelationship( disguised->getTeam() ) != ALLIES;
	const Player *shown = fooled ? ThePlayerList->getNthPlayer( disguised->getDisguisedPlayerIndex() ) : nullptr;
	if (shown != nullptr)
		draw->setIndicatorColor( night ? shown->getPlayerNightColor() : shown->getPlayerColor() );
	else
		draw->setIndicatorColor( night ? disguised->getNightIndicatorColor() : disguised->getIndicatorColor() );
}

//=============================================================================
/** (849E50, E1) each object of the world: who a garrisoned one seems to belong to (its container's +88), then a disguised one's colour. The
	* radar takes either of them anew. (Not here: 716E00 marks a CLONED one's drawable, +332's 0x10, for its friends; our Drawable has no
	* such mark. CustomSageEngine: the team's colour and the control bar are our client's) */
void RA3Player::becomingLocalPlayer( Bool yes )
{
	if (!yes)
		return;
	if (TheGameClient)
	{
		RGBColor mine;
		mine.setFromInt( m_color );
		TheGameClient->setTeamColor( REAL_TO_INT(mine.red*255), REAL_TO_INT(mine.green*255), REAL_TO_INT(mine.blue*255) );
	}
	if (ThePartitionManager)
	{
		ObjectIterator *world = ThePartitionManager->iterateAllObjects();
		MemoryPoolObjectHolder hold( world );
		for (Object *obj = world->first(); obj; obj = world->next())
		{
			ContainModuleInterface *contain = obj->getContain();
			const Bool disguised = obj->isKindOf( KINDOF_DISGUISER ) && obj->getDrawable() != nullptr && obj->isDisguised();
			if (contain)
				contain->recalcApparentControllingPlayer();
			if (disguised)
				showDisguise( obj );
			if (contain || disguised)
			{
				TheRadar->removeObject( obj );
				TheRadar->addObject( obj );
			}
		}
	}
	if (TheControlBar)
		TheControlBar->markUIDirty();
}

//=============================================================================
void RA3Player::addLastingParalysis( const Object *building, const WeaponObjectFilter *units, UnsignedInt until )
{
	m_ra3LastingParalysis.push_back( LastingParalysis{ building->getTemplate()->getName(), units, until } );
}

/// CSE_RA3_SPY_DARK_OLD=1: what he gets meanwhile is stopped but does not show it, and one without energy is not told apart
static Bool lateOnesShow()
{
	return RA3ObjectExtension::isNew( CSE_LOGIC_ENV( "CSE_RA3_SPY_DARK_OLD" ) );
}

/// (7B4770, E1)
void RA3Player::addLastingDark( const Object *building, const WeaponObjectFilter *structures, UnsignedInt until )
{
	if (lateOnesShow())
		m_ra3LastingParalysis.push_back( LastingParalysis{ building->getTemplate()->getName(), structures, until, TRUE } );
}

/** (84A020 -> 7B4A30, E1) what joins him while a spy's paralysis lasts (its kinds 6 and 7) stops as long as the others, unless it is stopped for
	* longer already; what is over leaves the list. CSE_RA3_LASTING_PARALYSIS_OLD=1: only those he had when the spy went in.
	* (Its kind 4, the energy's: the status 0x1B3 only, INFILTRATED_ENERGY's display) */
void RA3Player::applyLastingEffects( Object *joined )
{
	if (joined == nullptr || !isNew( CSE_LOGIC_ENV( "CSE_RA3_LASTING_PARALYSIS_OLD" ) ))
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	const DisabledType stopped = RA3InfiltratorContain::stoppedBy();
	for (size_t i = 0; i < m_ra3LastingParalysis.size(); )
	{
		const LastingParalysis &effect = m_ra3LastingParalysis[i];
		if (effect.until < now)
		{
			m_ra3LastingParalysis.erase( m_ra3LastingParalysis.begin() + i );
			continue;
		}
		// (7B4A30, E1) it shows for as long as is left
		const Bool taken = effect.units != nullptr && effect.units->matches( joined, nullptr );
		const UnsignedInt left = effect.until > now ? effect.until - now : 0;
		if (effect.dark)
		{
			if (taken && left > 0)
				RA3Scripts::setBuildingState( joined, "INFILTRATED_ENERGY", left );
		}
		else if (taken && joined->getDisabledUntil( stopped ) < effect.until)
		{
			if (left > 0 && lateOnesShow())
				RA3Scripts::setBuildingState( joined, "INFILTRATED_DISABLE", left );
			joined->setDisabledUntil( stopped, effect.until );
			if (stopped != DISABLED_PARALYZED && joined->isKindOf( KINDOF_AIRCRAFT ))
				joined->kill();		// (7B4A30)
		}
		++i;
	}
}

/// the filter of a template's paralysing infiltration
static const WeaponObjectFilter *paralysisFilterOf( const AsciiString &building, Bool &dark )
{
	dark = FALSE;
	const ThingTemplate *tt = TheThingFactory->findTemplate( building );
	const ModuleInfo *modules = tt ? &tt->getBehaviorModuleInfo() : nullptr;
	for (Int i = 0; modules != nullptr && i < modules->getCount(); ++i)
		if (modules->getNthName( i ) == "RA3InfiltratorContain")
		{
			const RA3InfiltratorContainModuleData *d = static_cast<const RA3InfiltratorContainModuleData *>( modules->getNthData( i ) );
			if (d->m_effect == RA3InfiltratorContainModuleData::PARALYZE)
				return &d->m_units;
			if (d->m_effect == RA3InfiltratorContainModuleData::VISION_UNITS)
				return &d->m_structures;
			if (d->m_effect == RA3InfiltratorContainModuleData::ENERGY)
			{
				dark = TRUE;
				return &d->m_structures;
			}
		}
	return nullptr;
}

void RA3Player::xferLastingEffects( Xfer *xfer )
{
	UnsignedShort count = (UnsignedShort)m_ra3LastingParalysis.size();
	xfer->xferUnsignedShort( &count );
	if (xfer->getXferMode() == XFER_LOAD)
		m_ra3LastingParalysis.assign( count, LastingParalysis{ AsciiString::TheEmptyString, nullptr, 0 } );
	for (LastingParalysis &effect : m_ra3LastingParalysis)
	{
		xfer->xferAsciiString( &effect.building );
		xfer->xferUnsignedInt( &effect.until );
		if (xfer->getXferMode() == XFER_LOAD)
			effect.units = paralysisFilterOf( effect.building, effect.dark );
	}
}

//=============================================================================
Bool RA3Player::countsWhenPaid()
{
	return isNew( CSE_LOGIC_ENV( "CSE_RA3_SPENT_WHEN_PAID_OLD" ) );
}

/// (849220: its +8 in the tally)
UnsignedInt RA3Player::pay( Player *player, UnsignedInt money, Bool playSound )
{
	const UnsignedInt paid = player->getMoney()->withdraw( money, playSound );
	if (countsWhenPaid() && TheGameLogic->isScoringEnabled())
		player->getScoreKeeper()->addMoneySpent( (Int)paid );
	return paid;
}

/// what he got of it: his income's scale and his cap are in the deposit
static Int putIn( Player *player, UnsignedInt money, Bool playSound, Bool trackIncome )
{
	const UnsignedInt before = player->getMoney()->countMoney();
	player->getMoney()->deposit( money, playSound, trackIncome );
	return RA3Player::countsWhenPaid() && TheGameLogic->isScoringEnabled() ? (Int)( player->getMoney()->countMoney() - before ) : 0;
}

/// (8493A0 with the kind 9)
void RA3Player::payBack( Player *player, UnsignedInt money, Bool playSound, Bool trackIncome )
{
	player->getScoreKeeper()->addMoneySpent( -putIn( player, money, playSound, trackIncome ) );
}

/// (8493A0 -> 839B10)
void RA3Player::gain( Player *player, UnsignedInt money, Bool playSound, Bool trackIncome )
{
	player->getScoreKeeper()->addMoneyEarned( putIn( player, money, playSound, trackIncome ) );
}

//=============================================================================
/// (84A0B0, E1) what lasts on him takes the building too. (842660, the red alert's part: RA3RedAlertManager works on all he has, new or not.)
/// The area effect of his threat level is a new unit's alone (83C6A0, called by 84D460; 552920 tells the two apart by KindOf STRUCTURE): a building has it only from
/// the next change of the level on (83C530). CSE_RA3_THREAT_BUILDING_OLD=1: at once
void RA3Player::onStructureCreated( Object *builder, Object *structure )
{
	Player::onStructureCreated( builder, structure );
	applyLastingEffects( structure );
	if (m_ra3RedAlertManager)
	{
		m_ra3RedAlertManager->onStructureCreated( structure );		// (842660)
		// (83C6A0, E1: called from 84D460 only) his threat level's modifier is for units. CSE_RA3_THREAT_BUILT_OLD=1 / CSE_RA3_THREAT_BUILDING_OLD=1: buildings had it too
		if (!isNew( CSE_LOGIC_ENV( "CSE_RA3_THREAT_BUILT_OLD" ) ) || !isNew( CSE_LOGIC_ENV( "CSE_RA3_THREAT_BUILDING_OLD" ) ))
			m_ra3RedAlertManager->onObjectCreated( structure );
	}
}

//=============================================================================
/** (84D460, E1) the scripts are told, then his engine AI (+28), his skirmish AI (890BF0), and last what lasts on him (84A020). (83C6A0 gives it the
	* modifier of his threat level: RA3RedAlertManager::getThreatModifier is asked for all he has. CustomSageEngine: the original counts it for the score in
	* the object's constructor, 79DCC0 -> 8513A0) */
void RA3Player::onUnitCreated( Object *factory, Object *unit )
{
	if (pausePersonalityOn() && factory != nullptr && unit != nullptr && TheGlobalData != nullptr && TheGlobalData->m_shroudOn)
	{
		// (0x7BA770 ProductionUpdate / 0x77CC40 SpawnBehavior, E1 + E2) a unit created from a shrouded/fogged producer starts
		// obscured (+318 bit 0x20 = TRUE) so emerging into clear vision triggers setFullyObscuredByShroud(FALSE) -> 0x538540
		const Player *viewer = rts::getObservedOrLocalPlayer();
		Drawable *draw = unit->getDrawable();
		if (viewer != nullptr && draw != nullptr && factory->getShroudedStatus( viewer->getPlayerIndex() ) >= OBJECTSHROUD_FOGGED)
			draw->setFullyObscuredByShroud( TRUE );
	}
	TheScriptEngine->notifyOfObjectCreationOrDestruction();
	m_scoreKeeper.addObjectBuilt( unit );
	onObjectBuilt( unit, factory != nullptr );
	AIPlayer *engine = m_ai;
	if (engine)
		engine->onUnitProduced( factory, unit );
	SkirmishAI *skirmish = m_skirmishAI;
	if (skirmish)
		skirmish->onUnitProduced( factory, unit );
	if (m_ra3RedAlertManager)
		m_ra3RedAlertManager->onObjectCreated( unit );		// (83C6A0)
	applyLastingEffects( unit );
}

//=============================================================================
/** (838AB0, 775270, E1: no call of the pathfinder's 7EF570 / 7EF540 in either; 552920 calls 7EF540 where the building is placed)
	* CSE_RA3_BUILT_FOOTPRINT_OLD=1: taken out and put in again when it is complete, as before */
Bool RA3Player::footprintWhenBuilt()
{
	return !isNew( CSE_LOGIC_ENV( "CSE_RA3_BUILT_FOOTPRINT_OLD" ) );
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
		if (!countsWhenPaid())
			m_scoreKeeper.addMoneySpent( structure->getTemplate()->calcCostToBuild( this ) );
	}
	onObjectBuilt( structure, builder != nullptr );
	structure->friend_adjustPowerForPlayer( TRUE );
	if (m_ai && !RA3StructureUnpackUpdate::wasAssembled( structure ))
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
		for (DLINK_ITERATOR<Team> it = proto->iterate_TeamInstanceList(); !it.done() && it.cur()->hasPlace(); it.advance())
			act( it.cur() );
}

//=============================================================================
Bool RA3Player::standsTo( Player *other, Relationship what ) const
{
	if (m_teamRelations->m_map.empty())
		return getRelationship( givenTeam( other ) ) == what;
	Bool one = FALSE;
	forEachTeam( *other->getPlayerTeams(), [this, what, &one]( const Team *team ) { one = one || getRelationship( team ) == what; } );
	return one;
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

/// (7D0A00) those of them that still are lured away, back to their own teams
static void sendLuredHome( const std::vector<ObjectID> &lured )
{
	for (const ObjectID id : lured)
		if (Object *obj = TheGameLogic->findObjectByID( id ))
			RA3LureObjectsUpdate::sendHome( obj );
}

//=============================================================================
/** (8480A0, E1) who is inside comes out (847F90); all of the team that are neither dead nor gone die (79EA50 with 6 UNRESISTABLE and
	* 1 NORMAL); then those with the KindOf 199 NEVER_CULL_FOR_MP go to the neutral player, no longer CAPTURED (the model condition 219).
	* In the data only ControlPoint has it: a captured oil derrick dies with its owner.
	* Last, the ones lured away, with the status 65 TEMPORARILY_DEFECTED, go back to their team (7D0A00). Not here: the Lua event 15 "neutral" */
static void killTeamOf( Team *team )
{
	RA3Team::empty( team );
	std::vector<Object *> dying, kept;
	std::vector<ObjectID> lured;
	for (Object *obj : membersInOrder( team ))
	{
		if (obj->isDestroyed() || obj->isEffectivelyDead())
			continue;
		if (RA3GameObjectTemplate::isNamedKindOf( obj->getTemplate(), "NEVER_CULL_FOR_MP" ))
			kept.push_back( obj );
		else if (RA3LureObjectsUpdate::isLured( obj ))
			lured.push_back( obj->getID() );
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
	sendLuredHome( lured );
}

//=============================================================================
/** (84D4E0, 84AAB0, E1) he is dead first of all; his teams are emptied, then killed; his money goes. No exception for a mission's
	* computer player. (A computer's map teams come after his own there; ours are in one list.) CSE_RA3_KILL_PLAYER_OLD=1: as before */
void RA3Player::killPlayer()
{
	if (isNew( CSE_LOGIC_ENV( "CSE_RA3_KILL_PLAYER_OLD" ) ))
	{
		m_isPlayerDead = TRUE;
		forEachTeam( m_playerTeamPrototypes, []( Team *team ) { RA3Team::empty( team ); } );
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
/** (852670 -> 8460C0, E1) all of his but the KindOf 89 INERT, 132 MOVE_ONLY and 48 IGNORED_IN_GUI, each one's first queue given up while it is
	* still his (73E2F0; CSE_RA3_TRANSFER_QUEUE_OLD=1: it goes on); his finished upgrades; his money. (Not here: the status 83
	* INHERITED_FROM_ALLY_TEAM each gets: nothing reads it. +0x125C, how many EMOTION_DISSIDENT ones he has, 8387F0, added to mine: nothing
	* puts that condition on; one with the status 65 TEMPORARILY_DEFECTED goes back to its team instead,
	* 7D0A00, after the others) CSE_RA3_TRANSFER_ALL_OLD=1: as before (all but his beacons, and the money).
	* (8526C3-8526E5, E2: both calls of 8460C0 are given his +176, his own list, never the one his engine AI holds, +140's +20, 854400) what is in a
	* computer's teams of the map stays his. (846359, E2: the list's +4, here +172) mine go into my default team, in a mission too.
	* CSE_RA3_TRANSFER_LISTS_OLD=1: all his teams' things, into the team getSpareTeam gives */
void RA3Player::transferAssetsFromThat( Player *that )
{
	Team *mine = getSpareTeam();
	if (!mine)
		return;
	if (isNew( CSE_LOGIC_ENV( "CSE_RA3_TRANSFER_ALL_OLD" ) ))
	{
		RA3Player *giver = RA3Player::of( that );
		const Bool ownList = isNew( CSE_LOGIC_ENV( "CSE_RA3_TRANSFER_LISTS_OLD" ) );
		const Bool mapsStay = ownList && giver->m_ai != nullptr;
		if (ownList)
			mine = getDefaultTeam();
		std::vector<Object *> all;
		std::vector<ObjectID> lured;
		forEachTeam( *that->getPlayerTeams(), [&all, &lured, giver, mapsStay]( Team *team )
		{
			if (mapsStay && team != giver->m_defaultTeam && giver->scriptsHold( team->getPrototype() ))
				return;
			for (Object *obj : membersInOrder( team ))
				if (obj->getID() != giver->getRA3SpellBook() && !obj->isKindOf( KINDOF_INERT ) && !obj->isKindOf( KINDOF_IGNORED_IN_GUI )
					&& !RA3GameObjectTemplate::isNamedKindOf( obj->getTemplate(), "MOVE_ONLY" ))
				{
					if (RA3LureObjectsUpdate::isLured( obj ))
						lured.push_back( obj->getID() );
					else
						all.push_back( obj );
				}
		} );
		const Bool queuesStop = isNew( CSE_LOGIC_ENV( "CSE_RA3_TRANSFER_QUEUE_OLD" ) );
		for (Object *obj : all)
		{
			if (queuesStop)
				RA3ProductionUpdate::giveUpFirstQueue( obj );
			obj->setTeam( mine );
		}
		sendLuredHome( lured );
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
/** (845810, E1) the group is emptied, then takes the objects named, each out of the group it was in; the scripts are told, whatever came of
	* it. (The original keeps 85 groups; the interface's messages here name the first ten, the only ones it takes an object out of) */
void RA3Player::processCreateTeamGameMessage( Int hotkeyNum, const GameMessage *msg )
{
	Squad *made = getHotkeySquad( hotkeyNum );
	if (made == nullptr)
		return;
	made->clearSquad();
	for (Int i = 0; i < msg->getArgumentCount(); ++i)
	{
		Object *member = TheGameLogic->findObjectByID( msg->getArgument( i )->objectID );
		if (member == nullptr)
			continue;
		removeObjectFromHotkeySquad( member );
		made->addObject( member );
	}
	RA3Scripts::noteControlGroupMade( this );
}

/// (83EDD0, E1) each living member is one of the selected, and is then selected as any other is: that may refuse it, but it stays among them
void RA3Player::processAddTeamGameMessage( Int hotkeyNum )
{
	if (!isNew( CSE_LOGIC_ENV( "CSE_RA3_GROUP_ADD_OLD" ) ))
	{
		Player::processAddTeamGameMessage( hotkeyNum );
		return;
	}
	Squad *group = getHotkeySquad( hotkeyNum );
	if (group == nullptr)
		return;
	const VecObjectPtr members = group->getLiveObjects();
	for (Object *member : members)
	{
		TheGameLogic->selectObject( member, FALSE, getPlayerMask() );
		const std::vector<ObjectID> selected = getSelectedIDs();
		if (std::find( selected.begin(), selected.end(), member->getID() ) == selected.end())
			selectToo( member );
	}
}

//=============================================================================
/** (83ECC0 -> 4D54A0, E1) nothing for an empty one: what is selected stays; else its live ones one by one, the first as a new selection,
	* a building only when it is the first. CSE_RA3_SQUAD_SELECT_OLD=1: Generals' (an empty one deselects all, the buildings too) */
void RA3Player::processSelectTeamGameMessage( Int hotkeyNum )
{
	if (!isNew( CSE_LOGIC_ENV( "CSE_RA3_SQUAD_SELECT_OLD" ) ))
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
