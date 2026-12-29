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

// FILE: RA3PlayerState.cpp
// Desc: Red Alert 3's player (RA3Player.h): how he starts, his teams' update, how he is saved

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/BitFlagsIO.h"
#include "Common/GameState.h"
#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "Common/MessageStream.h"
#include "Common/MultiplayerSettings.h"
#include "Common/PlayerList.h"
#include "Common/PlayerTemplate.h"
#include "Common/RA3GlobalSettings1C.h"
#include "Common/RA3Player.h"
#include "Common/ResourceGatheringManager.h"
#include "Common/SageGame.h"
#include "Common/Team.h"
#include "Common/TunnelTracker.h"
#include "Common/Xfer.h"
#include "GameLogic/AIPlayer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/RA3PlayerTemplate.h"
#include "GameLogic/SidesList.h"
#include "GameLogic/SkirmishAI.h"
#include "GameLogic/Squad.h"
#include "GameNetwork/GameInfo.h"
#include <vector>

/// (CB1D70) the colour of one without a template
static const Color NO_TEMPLATE_COLOR = 0xffffffff;

//=============================================================================
Bool RA3Player::startsAsOriginal()
{
	const char *old = GGC_LOGIC_ENV( "GGC_RA3_PLAYER_INIT_OLD" );
	return Sage::isRedAlert3Family() && RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

//=============================================================================
/** (8557A0, E1) everything of the last game goes; then what the template says, or for none the neutral player. His technologies,
	* ranks, protocols and red alert start in initManagers (8550F0). (Not here: +48, set to 50 and 5000 each time, it looks like the CommandPoints the
	* data gives men and vehicles 1 of, and 852670 counts in it whom he was left things by; nobody compares with it, and 83BFB0, which could add the
	* counts, is always asked not to, E2) */
void RA3Player::init( const PlayerTemplate *pt )
{
	DEBUG_ASSERTCRASH(m_playerTeamPrototypes.empty(), ("RA3Player::init - he still has teams"));
	const Bool again = m_currentSelection != nullptr;		// (not when he is made: he has nothing to forget)
	resetExtension();
	m_scriptsHold.clear();

	m_attackedFrame = 0;
	m_isPreorder = FALSE;
	m_isPlayerDead = FALSE;
	m_radarCount = 0;
	m_radarDisabled = FALSE;
	m_energy.init( this );

	deleteInstance(m_pBuildList);
	m_pBuildList = nullptr;
	m_defaultTeam = nullptr;
	deletePlayerAI();
	deleteInstance(m_resourceGatheringManager);
	m_resourceGatheringManager = nullptr;
	for (Int i = 0; i < NUM_HOTKEY_SQUADS; ++i)
	{
		deleteInstance(m_squads[i]);
		m_squads[i] = newInstance( Squad );
	}
	deleteInstance(m_currentSelection);
	m_currentSelection = newInstance( Squad );
	deleteInstance(m_tunnelSystem);
	m_tunnelSystem = nullptr;

	m_canBuildBase = TRUE;
	m_canBuildUnits = TRUE;
	m_observer = FALSE;
	m_cashBountyPercent = 0.0f;
	m_listInScoreScreen = TRUE;
#if defined(RTS_DEBUG)
	m_DEMO_ignorePrereqs = FALSE;
	m_DEMO_freeBuild = FALSE;
#endif
#if defined(RTS_DEBUG) || defined(_ALLOW_DEBUG_CHEATS_IN_RELEASE)
	m_DEMO_instantBuild = FALSE;
#endif

	// (8557A0 makes both relation tables anew, and forgets who attacked him: +252, +256, +269) for the neutral player and those the next
	// game does not have, nobody else does it. GGC_RA3_PLAYER_INIT_OLD=1: they keep the last game's
	if (again && startsAsOriginal())
	{
		m_playerRelations->m_map.clear();
		m_teamRelations->m_map.clear();
		for (Int i = 0; i < MAX_PLAYER_COUNT; ++i)
			m_attackedBy[i] = FALSE;
	}

	if (pt)
		takeTemplate( *pt );
	else
		takeNoTemplate();
	m_scoreKeeper.reset( m_playerIndex );
	m_playerTemplate = pt;
	getAcademyStats()->init( this );
	m_logicalRetaliationModeEnabled = FALSE;

	initManagers( pt );
}

//=============================================================================
/** (8557A0 -> 8523D0, E1) only a template with StartingMoney has any: its Amount, or in a match (GameLogic's modes 1, 2 and 4) what the match
	* was set up with. GGC_RA3_START_MONEY_OLD=1, and the other games: every template, the match's or the default when it has none itself */
static UnsignedInt startingMoney( const PlayerTemplate &pt )
{
	const char *old = GGC_LOGIC_ENV( "GGC_RA3_START_MONEY_OLD" );
	if (Sage::isRedAlert3Family() && TheRA3PlayerTemplateStore != nullptr && !(old != nullptr && old[0] == '1'))
	{
		const RA3PlayerTemplate *data = TheRA3PlayerTemplateStore->findByName( pt.getName() );
		if (data == nullptr || data->getDefaultStartingMoney() == 0)
			return 0;
		return TheGameInfo ? TheGameInfo->getStartingCash().countMoney() : data->getDefaultStartingMoney();
	}
	if (const UnsignedInt own = pt.getMoney()->countMoney())
		return own;
	if (TheGameInfo)
		return TheGameInfo->getStartingCash().countMoney();
	if (const UnsignedInt set = TheGlobalData->m_defaultStartingCash.countMoney())
		return set;
	return TheMultiplayerSettings ? TheMultiplayerSettings->getDefaultStartingMoney().countMoney() : 0;
}

//=============================================================================
/** (8557A0, E1) his side, no name yet, a computer; the template's colour for him and at night; one of an observer's (its Type 2 or 4)
	* looks on, and is out from the start; his money (8523D0: one account; the data's NumberOfResourceAccounts is 1, E2; its cap: underMoneyCap).
	* (Not here: PreferredCampaignRadarColor, +132, as playerRadarColor in initFromDict) */
void RA3Player::takeTemplate( const PlayerTemplate &pt )
{
	m_playerName.clear();
	m_playerNameKey = NAMEKEY_INVALID;
	m_playerDisplayName.clear();
	m_side = pt.getSide();
	m_baseSide = pt.getBaseSide();
	m_playerType = PLAYER_COMPUTER;
	m_nightColor = m_color = 0xff000000 | pt.getPreferredColor()->getAsInt();
	m_isPlayerDead = m_observer = pt.isObserver();
	m_handicap = *pt.getHandicap();
	m_money = *pt.getMoney();
	m_money.setPlayerIndex( getPlayerIndex() );
	const UnsignedInt start = startingMoney( pt ), has = m_money.countMoney();
	if (start < has)
		m_money.withdraw( has - start, FALSE );
	else if (start > has)
		m_money.deposit( start - has, FALSE, FALSE );
}

//=============================================================================
/// (8557A0, E1) the neutral player: names of "", no side, a computer, the colour [CB1D70] three times, his own ally, no money
void RA3Player::takeNoTemplate()
{
	m_playerDisplayName = UnicodeString::TheEmptyString;
	m_playerName = AsciiString::TheEmptyString;
	m_playerNameKey = NAMEKEY( m_playerName );
	m_side = m_baseSide = "";
	m_playerType = PLAYER_COMPUTER;
	m_nightColor = m_color = NO_TEMPLATE_COLOR;
	setPlayerRelationship( this, ALLIES );
	m_money.init();
	m_handicap.init();
}

//=============================================================================
void RA3Player::updateTeams( TeamsOf whose )
{
	for (TeamPrototype *proto : m_playerTeamPrototypes)
	{
		if (whose != ALL_TEAMS && scriptsHold( proto ) != (whose == SCRIPTS_TEAMS))
			continue;
		for (DLINK_ITERATOR<Team> it = proto->iterate_TeamInstanceList(); !it.done(); it.advance())
			it.cur()->updateGenericScripts();
	}
}

//=============================================================================
/** (854400: its template's +342 puts a computer player's team into the engine AI's list; 84B72C-84B756, E2) one of the map's whose
	* teamBuildFromOldBuildSystem is on or not said. "defaultSkirmishTeam<Name>" is none of the map's */
Bool RA3Player::scriptsHold( const TeamPrototype *proto )
{
	const std::map<TeamPrototypeID, Bool>::const_iterator known = m_scriptsHold.find( proto->getID() );
	if (known != m_scriptsHold.end())
		return known->second;
	Bool held = FALSE;
	if (TeamsInfo *info = TheSidesList->findTeamInfo( proto->getName() ))
	{
		Bool said = FALSE;
		const Bool on = info->getDict()->getBool( NAMEKEY( "teamBuildFromOldBuildSystem" ), &said );
		held = on || !said;
	}
	m_scriptsHold[proto->getID()] = held;
	return held;
}

//=============================================================================
/// (854400, E1: the engine AI's list, +140's +20; not his own, +176, where +172 always is: 854C00) one in a team of the map's scripts, a computer player's
Bool RA3Player::isInScriptsTeam( const Object *obj )
{
	Team *team = const_cast<Object *>( obj )->getTeam();
	return m_ai != nullptr && team != nullptr && team != m_defaultTeam && scriptsHold( team->getPrototype() );
}

//=============================================================================
/** (844D10 with the set 15, E1; 4F93E0: a set ordered by the ID) the data's UNITS_AND_STRUCTURES of his: SELECTABLE, STRUCTURE or BEACON.
	* GGC_RA3_PLAYER_INIT_OLD=1, and without the registered sets: each of his objects, team by team, as before */
void RA3Player::forUnitsAndBuildings( ObjectIterateFunc func, void *userData ) const
{
	using namespace RA3GlobalSettings1C;
	if (!startsAsOriginal() || !registeredObjSetOn() || !isSetLoaded( SET_UNITS_AND_STRUCTURES ))
	{
		iterateObjects( func, userData );
		return;
	}
	const std::set<ObjectID> &members = playerObjectSet( getPlayerIndex(), SET_UNITS_AND_STRUCTURES );
	const std::vector<ObjectID> ids( members.begin(), members.end() );
	for (ObjectID id : ids)
		if (Object *obj = TheGameLogic->findObjectByID( id ))
			func( obj, userData );
}

//=============================================================================
/// Our client's option: a command when it is not what the logic has, looked at once a second. Never the neutral player's.
/// Not in Red Alert 3: 4F23E0 has no such order (its cases read, E1), who is hurt answers by his stance (7D2310), and only GGC_RA3_RETALIATE_OLD=1 asks for it.
/// GGC_RA3_RETALIATE_ORDER_OLD=1: it is given all the same, as before (nobody goes by it then, but each one makes an AI group, whose numbers are in the checksum)
void RA3Player::postRetaliationMode()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_RETALIATE_OLD");
	const char *oldOrder = GGC_LOGIC_ENV("GGC_RA3_RETALIATE_ORDER_OLD");
	if (Sage::isRedAlert3Family() && !(old != nullptr && old[0] == '1') && !(oldOrder != nullptr && oldOrder[0] == '1'))
		return;
	if (ThePlayerList->getLocalPlayer() != this || this == ThePlayerList->getNeutralPlayer() || TheGameLogic->getFrame() % LOGICFRAMES_PER_SECOND != 0)
		return;
	const Bool wanted = TheGlobalData->m_clientRetaliationModeEnabled;
	if (wanted == isLogicalRetaliationModeEnabled())
		return;
	if (GameMessage *msg = TheMessageStream->appendMessage( GameMessage::MSG_ENABLE_RETALIATION_MODE ))
	{
#if RETAIL_COMPATIBLE_CRC
		msg->appendIntegerArgument( getPlayerIndex() );
#endif
		msg->appendBooleanArgument( wanted );
	}
}

//=============================================================================
namespace
{
/// the parts of a save that hold what only Generals' player has
enum GeneralsPart { SCIENCE_LISTS, UPGRADE_MASKS, RANKS, LISTS, BATTLE_PLANS };

/// a count of things that are never there
void xferNoCount( Xfer *xfer, const char *what )
{
	UnsignedShort count = 0;
	xfer->xferUnsignedShort( &count );
	if (count != 0)
	{
		DEBUG_CRASH(("RA3Player::xfer - %d %s", count, what));
		throw SC_INVALID_DATA;
	}
}
}

/// as empty as Generals' player would write them, so that the saves of versions 9 to 16 stay one format
void RA3Player::xferGeneralsNone( Xfer *xfer, Int part )
{
	Int zero = 0;
	switch (part)
	{
		case SCIENCE_LISTS:			// disabled, hidden
			for (Int i = 0; i < 2; ++i)
			{
				ScienceVec sciences;
				xfer->xferScienceVec( &sciences );
			}
			break;
		case UPGRADE_MASKS:			// in progress, complete
			for (Int i = 0; i < 2; ++i)
			{
				UpgradeMaskType mask = UpgradeMaskType();
				xfer->xferUpgradeMask( &mask );
			}
			break;
		case RANKS:
		{
			ScienceVec sciences;
			xfer->xferScienceVec( &sciences );
			Int rank = 1, levelUp = 0x7fffffff;
			xfer->xferInt( &rank );
			xfer->xferInt( &zero );			// skill points
			zero = 0;
			xfer->xferInt( &zero );			// purchase points
			zero = 0;
			xfer->xferInt( &levelUp );
			xfer->xferInt( &zero );			// level down
			UnicodeString generalName;
			xfer->xferUnicodeString( &generalName );
			break;
		}
		case LISTS:
		{
			xferNoCount( xfer, "production changes" );
			UnsignedShort timers = 0;		// (older saves have some)
			xfer->xferUnsignedShort( &timers );
			for (UnsignedShort i = 0; i < timers; ++i)
			{
				SpecialPowerReadyTimerType timer;
				xfer->xferUnsignedInt( &timer.m_templateID );
				xfer->xferUnsignedInt( &timer.m_readyFrame );
			}
			break;
		}
		case BATTLE_PLANS:
		{
			Bool bonuses = FALSE;
			xfer->xferBool( &bonuses );
			if (bonuses)
			{
				DEBUG_CRASH(("RA3Player::xfer - battle plans"));
				throw SC_INVALID_DATA;
			}
			for (Int i = 0; i < 3; ++i)
			{
				zero = 0;
				xfer->xferInt( &zero );
			}
			Bool hunt = FALSE;
			xfer->xferBool( &hunt );
			break;
		}
		default:
			break;
	}
}

//=============================================================================
void RA3Player::xferTeamPrototypes( Xfer *xfer )
{
	UnsignedShort count = m_playerTeamPrototypes.size();
	xfer->xferUnsignedShort( &count );
	TeamPrototypeID id;
	if (xfer->getXferMode() == XFER_SAVE)
	{
		for (TeamPrototype *proto : m_playerTeamPrototypes)
		{
			id = proto->getID();
			xfer->xferUser( &id, sizeof( TeamPrototypeID ) );
		}
		return;
	}
	m_playerTeamPrototypes.clear();
	for (UnsignedShort i = 0; i < count; ++i)
	{
		xfer->xferUser( &id, sizeof( TeamPrototypeID ) );
		TeamPrototype *proto = TheTeamFactory->findTeamPrototypeByID( id );
		if (proto == nullptr)
		{
			DEBUG_CRASH(("RA3Player::xfer - no such team prototype"));
			throw SC_INVALID_DATA;
		}
		m_playerTeamPrototypes.push_back( proto );
	}
}

//=============================================================================
void RA3Player::xferBuildList( Xfer *xfer )
{
	UnsignedShort count = 0;
	for (BuildListInfo *info = m_pBuildList; info; info = info->getNext())
		++count;
	xfer->xferUnsignedShort( &count );
	if (xfer->getXferMode() == XFER_SAVE)
	{
		for (BuildListInfo *info = m_pBuildList; info; info = info->getNext())
			xfer->xferSnapshot( info );
		return;
	}
	deleteInstance(m_pBuildList);	// (the map's, and what follows it)
	m_pBuildList = nullptr;
	BuildListInfo *last = nullptr;
	for (UnsignedShort i = 0; i < count; ++i)
	{
		BuildListInfo *info = newInstance( BuildListInfo );
		info->setNextBuildList( nullptr );
		if (last)
			last->setNextBuildList( info );
		else
			m_pBuildList = info;
		last = info;
		xfer->xferSnapshot( info );
	}
}

//=============================================================================
/// whether a part is there must be the same as when it was saved
template <class Part>
static Bool xferPresent( Xfer *xfer, const Part *part )
{
	Bool present = part != nullptr;
	xfer->xferBool( &present );
	if (present != (part != nullptr))
	{
		DEBUG_CRASH(("RA3Player::xfer - a part is there now and not in the save, or the other way round"));
		throw SC_INVALID_DATA;
	}
	return present;
}

//=============================================================================
/** Versions 9 to 19 (xferExtension's). The fields are in the order Generals' player has them (ZHPlayer::xfer, version 8), the ones only it
	* has written empty (xferGeneralsNone) */
void RA3Player::xfer( Xfer *xfer )
{
	const XferVersion currentVersion = 24;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	xfer->xferSnapshot( &m_money );
	UnsignedShort upgrades = 0;
	xfer->xferUnsignedShort( &upgrades );
	xfer->xferBool( &m_isPreorder );
	xferGeneralsNone( xfer, SCIENCE_LISTS );
	if (upgrades != 0)
	{
		DEBUG_CRASH(("RA3Player::xfer - %d of Generals' upgrades", upgrades));
		throw SC_INVALID_DATA;
	}

	xfer->xferInt( &m_radarCount );
	xfer->xferBool( &m_isPlayerDead );
	Int disableProofRadars = 0;
	xfer->xferInt( &disableProofRadars );
	xfer->xferBool( &m_radarDisabled );
	xferGeneralsNone( xfer, UPGRADE_MASKS );
	xfer->xferSnapshot( &m_energy );

	xferTeamPrototypes( xfer );
	xferBuildList( xfer );

	// with a skirmish AI, that one's state is the one saved
	xferPresent( xfer, m_ai );
	if (m_skirmishAI)
		xfer->xferSnapshot( m_skirmishAI );
	else if (m_ai)
		xfer->xferSnapshot( m_ai );
	if (xferPresent( xfer, m_resourceGatheringManager ))
		xfer->xferSnapshot( m_resourceGatheringManager );
	if (xferPresent( xfer, m_tunnelSystem ))
		xfer->xferSnapshot( m_tunnelSystem );

	TeamID teamID = m_defaultTeam ? m_defaultTeam->getID() : TEAM_ID_INVALID;
	xfer->xferUser( &teamID, sizeof( TeamID ) );
	if (xfer->getXferMode() == XFER_LOAD)
		m_defaultTeam = TheTeamFactory->findTeamByID( teamID );

	xferGeneralsNone( xfer, RANKS );
	xfer->xferSnapshot( m_playerRelations );
	xfer->xferSnapshot( m_teamRelations );
	xfer->xferBool( &m_canBuildUnits );
	xfer->xferBool( &m_canBuildBase );
	xfer->xferBool( &m_observer );
	Real skillPointsModifier = 1.0f;
	xfer->xferReal( &skillPointsModifier );
	xfer->xferBool( &m_listInScoreScreen );
	xfer->xferPlayerArray( m_attackedBy, sizeof( Bool ) );
	xfer->xferReal( &m_cashBountyPercent );
	xfer->xferSnapshot( &m_scoreKeeper );
	xferGeneralsNone( xfer, LISTS );

	UnsignedShort squads = NUM_HOTKEY_SQUADS;
	xfer->xferUnsignedShort( &squads );
	if (squads != NUM_HOTKEY_SQUADS)
	{
		DEBUG_CRASH(("RA3Player::xfer - %d squads", squads));
		throw SC_INVALID_DATA;
	}
	for (Int i = 0; i < NUM_HOTKEY_SQUADS; ++i)
		xfer->xferSnapshot( m_squads[i] );
	Bool selection = m_currentSelection != nullptr;
	xfer->xferBool( &selection );
	if (selection)
	{
		if (m_currentSelection == nullptr && xfer->getXferMode() == XFER_LOAD)
			m_currentSelection = newInstance( Squad );
		xfer->xferSnapshot( m_currentSelection );
	}

	xferGeneralsNone( xfer, BATTLE_PLANS );
	xferExtension( xfer, version );
}
