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

// RA3AllySignals.h -- the marks a player sets for his allies in Red Alert 3 and Uprising: on an object or at a place, so many at a time
// (the player template's MaxMpBeacons), seen by his allies. CSE_RA3_ALLY_SIGNAL_OLD=1, and every other game: there are none.

#pragma once

#include "GameLogic/Object.h"

class GameMessage;
class Player;

namespace RA3AllySignals
{

Bool isOn();
Bool mayUse( const Player *player );			///< he is there, and it is not lost for him
Bool sees( const Player *viewer, const Player *owner );		///< his own and his allies' marks

// --- the interface: sent as an order, carried out by every machine in the same frame ---
void post( const Object *on, const Coord3D &at );
void postRemove( Int number );
void postText( Int number, const UnicodeString &text );
Int numberOf( const Player *player, ObjectID marker );	///< -1: none of his

// --- the logic ---
void execute( const GameMessage *msg, Player *player );
void dropUnseen( Player *player );			///< each frame of his

}
