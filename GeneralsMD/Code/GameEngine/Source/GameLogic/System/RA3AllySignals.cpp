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

// RA3AllySignals.cpp -- see the header. The rules are those of ra3_1.12.game's orders 587, 588 and 589, by the addresses given (E1, E2).
// Their signs on the screen and the radar, and the box for the text: hud/allysignals.lua.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameLogic/RA3AllySignals.h"

#include <algorithm>

#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "Common/MessageStream.h"
#include "Common/PlayerList.h"
#include "Common/PlayerTemplate.h"
#include "Common/RA3Player.h"
#include "Common/ThingFactory.h"
#include "GameClient/RA3Eva.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/RA3AttachUpdate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/RA3PlayerTemplate.h"
#include "GameLogic/RA3Scripts.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/VictoryConditions.h"

namespace RA3AllySignals
{

typedef std::vector<RA3Player::AllySignal> Signals;

//-------------------------------------------------------------------------------------------------
Bool isOn()
{
	return RA3ObjectExtension::isNew( CSE_LOGIC_ENV( "CSE_RA3_ALLY_SIGNAL_OLD" ) );
}

/// 838E70, and (4F53CD, E2) in a skirmish or over a network whether he is defeated (5583E0); in a mission whether the scripts have it lost
/// and not won (575C20, 575C30)
Bool mayUse( const Player *player )
{
	if (!isOn() || player == nullptr || player->isPlayerObserver() || player->isPlayerDead())
		return FALSE;
	if (TheGameLogic->isInMultiplayerGame() || TheGameLogic->isInSkirmishGame())
		return TheVictoryConditions == nullptr || !TheVictoryConditions->hasSinglePlayerBeenDefeated( const_cast<Player *>( player ) );
	const char *result = RA3Scripts::scriptVictoryResult();
	return result == nullptr || strcmp( result, "defeat" ) != 0;
}

/// ACC490, B19240
Bool sees( const Player *viewer, const Player *owner )
{
	return viewer != nullptr && owner != nullptr && (viewer == owner || viewer->getRelationship( owner->getDefaultTeam() ) == ALLIES);
}

static const RA3PlayerTemplate *dataOf( const Player *player )
{
	const PlayerTemplate *side = player->getPlayerTemplate();
	if (side == nullptr || TheRA3PlayerTemplateStore == nullptr)
		return nullptr;
	const RA3PlayerTemplate *data = TheRA3PlayerTemplateStore->findByName( side->getName() );
	return data != nullptr ? data : TheRA3PlayerTemplateStore->findBySide( side->getSide() );
}

/// a mark that is gone (what it was on is dead: its AttachUpdate) counts no more (84A840)
static void dropDead( Signals &signals )
{
	signals.erase( std::remove_if( signals.begin(), signals.end(), []( const RA3Player::AllySignal &signal )
	{
		const Object *marker = TheGameLogic->findObjectByID( signal.marker );
		return marker == nullptr || marker->isEffectivelyDead();
	} ), signals.end() );
}

static void remove( Signals &signals, Signals::iterator which )
{
	Object *marker = TheGameLogic->findObjectByID( which->marker );
	signals.erase( which );
	if (marker != nullptr)
		TheGameLogic->destroyObject( marker );
}

/// 539690: the announcer, to him, to his allies and to who only watches
static void announce( const Player *player, const Object *marker )
{
	const Player *local = ThePlayerList->getLocalPlayer();
	if (TheEva == nullptr || local == nullptr)
		return;
	const Bool ally = player->getRelationship( local->getDefaultTeam() ) == ALLIES;
	if (player == local)
		RA3Eva::get()->playRA3Misc( "BeaconPlacedPlayer", marker->getPosition() );
	else if ((ally || local->isPlayerObserver()) && local->getRelationship( player->getDefaultTeam() ) == ALLIES)
		RA3Eva::get()->playRA3Misc( "BeaconPlacedAlly", marker->getPosition() );
}

/// CSE_RA3_SIGNAL_PLACE_OLD=1: a mark on the ground, on a bridge too; his default team's
static Bool placeOld()
{
	return !RA3ObjectExtension::isNew( CSE_LOGIC_ENV( "CSE_RA3_SIGNAL_PLACE_OLD" ) );
}

/// 84DA20 with 845CC0 (at a place) and 845DB0 (on an object): the new one comes first; when that is one too many the oldest goes
static void place( Player *player, Object *on, Coord3D at )
{
	const RA3PlayerTemplate *data = dataOf( player );
	if (data == nullptr || data->getMaxMpBeacons() == 0)
		return;
	const ThingTemplate *kind = TheThingFactory->findTemplate( on != nullptr ? data->getAttachedMpBeaconTemplate() : data->getUnattachedMpBeaconTemplate() );
	// (845CC0, 845DB0, E1: as anything made for him, 83B300)
	Object *marker = kind != nullptr ? TheThingFactory->newObject( kind, placeOld() ? player->getDefaultTeam() : RA3Player::givenTeam( player ) ) : nullptr;
	if (marker == nullptr)
		return;
	marker->setPosition( on != nullptr ? on->getPosition() : &at );
	if (on != nullptr)
		if (RA3AttachUpdate *attach = RA3AttachUpdate::of( marker ))
			attach->attachTo( on );

	RA3Player *his = RA3Player::of( player );
	Signals &signals = his->m_allySignals;
	dropDead( signals );
	while (signals.size() >= data->getMaxMpBeacons())
		remove( signals, signals.end() - 1 );
	signals.insert( signals.begin(), RA3Player::AllySignal{ his->m_nextSignal++, marker->getID() } );
	announce( player, marker );
}

//-------------------------------------------------------------------------------------------------
/// (84A700, E1; 859D50: each frame, after his planes) a mark on something he does not see any more goes, those at a place stay.
/// CSE_RA3_SIGNAL_LOST_OLD=1: it stays on it
void dropUnseen( Player *player )
{
	Signals &signals = RA3Player::of( player )->m_allySignals;
	if (signals.empty() || !RA3ObjectExtension::isNew( CSE_LOGIC_ENV( "CSE_RA3_SIGNAL_LOST_OLD" ) ))
		return;
	for (size_t i = 0; i < signals.size(); )
	{
		const RA3AttachUpdate *attach = RA3AttachUpdate::of( TheGameLogic->findObjectByID( signals[i].marker ) );
		const Object *on = attach != nullptr ? TheGameLogic->findObjectByID( attach->getParentID() ) : nullptr;
		if (on != nullptr && on->getShroudedStatus( player->getPlayerIndex() ) >= OBJECTSHROUD_FOGGED)
			remove( signals, signals.begin() + i );
		else
			++i;
	}
}

//-------------------------------------------------------------------------------------------------
/// (4F53CD, E2) 587 asks whether he is still in it; 588 and 589 (84A800, 83BE70, 841330) only that he is there: who has just lost may still take one away or
/// write on it, if the order was given before. CSE_RA3_SIGNAL_ALWAYS_OLD=1: all three ask
void execute( const GameMessage *msg, Player *player )
{
	const Bool asks = msg->getType() == GameMessage::MSG_RA3_SIGNAL || !RA3ObjectExtension::isNew( CSE_LOGIC_ENV( "CSE_RA3_SIGNAL_ALWAYS_OLD" ) );
	if (!isOn() || player == nullptr || (asks && !mayUse( player )))
		return;
	if (msg->getType() == GameMessage::MSG_RA3_SIGNAL_REMOVE)		// 84A800
	{
		if (msg->getArgumentCount() < 1)
			return;
		const Int number = msg->getArgument( 0 )->integer;
		Signals &signals = RA3Player::of( player )->m_allySignals;
		const Signals::iterator it = std::find_if( signals.begin(), signals.end(), [number]( const RA3Player::AllySignal &signal ) { return signal.number == number; } );
		if (it != signals.end())
			remove( signals, it );
		return;
	}
	if (msg->getType() == GameMessage::MSG_RA3_SIGNAL_TEXT)			// 83BE70, 841330
	{
		if (msg->getArgumentCount() < 1)
			return;
		for (RA3Player::AllySignal &signal : RA3Player::of( player )->m_allySignals)
			if (signal.number == msg->getArgument( 0 )->integer)
			{
				signal.text.clear();
				for (Int i = 1; i < msg->getArgumentCount(); ++i)
					signal.text.concat( msg->getArgument( i )->wChar );
			}
		return;
	}
	if (msg->getArgumentCount() < 2)
		return;
	const ObjectID id = msg->getArgument( 0 )->objectID;
	if (id != INVALID_ID)
	{
		Object *on = TheGameLogic->findObjectByID( id );
		if (on != nullptr && !on->isEffectivelyDead())
			place( player, on, *on->getPosition() );
		return;
	}
	Coord3D at = msg->getArgument( 1 )->location;		// (85C400: on the map)
	Region3D map;
	TheTerrainLogic->getExtent( &map );
	if (!placeOld())
	{
		// (85C400, E1) as it was pointed at, a bridge too; one off the map or on its very edge: the nearest on the edge (the terrain's +60)
		if (at.x <= map.lo.x || map.hi.x <= at.x || at.y <= map.lo.y || map.hi.y <= at.y)
			at = TheTerrainLogic->findClosestEdgePoint( &at );
		place( player, nullptr, at );
		return;
	}
	at.x = std::min( std::max( at.x, map.lo.x ), map.hi.x );
	at.y = std::min( std::max( at.y, map.lo.y ), map.hi.y );
	at.z = TheTerrainLogic->getGroundHeight( at.x, at.y );
	place( player, nullptr, at );
}

//-------------------------------------------------------------------------------------------------
void post( const Object *on, const Coord3D &at )
{
	if (TheMessageStream == nullptr || !mayUse( ThePlayerList->getLocalPlayer() ))
		return;
	GameMessage *msg = TheMessageStream->appendMessage( GameMessage::MSG_RA3_SIGNAL );
	msg->appendObjectIDArgument( on != nullptr ? on->getID() : INVALID_ID );
	msg->appendLocationArgument( at );
}

void postRemove( Int number )
{
	if (TheMessageStream != nullptr && mayUse( ThePlayerList->getLocalPlayer() ))
		TheMessageStream->appendMessage( GameMessage::MSG_RA3_SIGNAL_REMOVE )->appendIntegerArgument( number );
}

void postText( Int number, const UnicodeString &text )
{
	const Int LONGEST = 200;		// (ours: an order holds 255 arguments)
	if (TheMessageStream == nullptr || !mayUse( ThePlayerList->getLocalPlayer() ))
		return;
	GameMessage *msg = TheMessageStream->appendMessage( GameMessage::MSG_RA3_SIGNAL_TEXT );
	msg->appendIntegerArgument( number );
	for (Int i = 0; i < text.getLength() && i < LONGEST; ++i)
		msg->appendWideCharArgument( text.getCharAt( i ) );
}

Int numberOf( const Player *player, ObjectID marker )
{
	if (player != nullptr && isOn())
		for (const RA3Player::AllySignal &signal : RA3Player::of( player )->m_allySignals)
			if (signal.marker == marker)
				return signal.number;
	return -1;
}

}
