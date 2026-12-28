// ---------------------------------------------------------------------------
// RA3Commander.h -- what the computer commanders of a skirmish (and a Commander's Challenge) say to the local player.
//
// Red Alert 3 1.12 0x923AA0 -> 0x923430; Uprising 0x937240 -> 0x936B70, the same: a personality's SkirmishGameEventFeedback
// names a FeedbackKey for the event, one of its FeedbackEntry of that key is taken: a film on the radar, an announcement, or
// both. The client's only: nothing of the game's logic reads it.
// ---------------------------------------------------------------------------

#pragma once

#include "Lib/BaseType.h"

class Object;
class Player;

namespace RA3Commander
{

/// AIFeedbackWorthySkirmishGameEvent
enum Event { START_GAME = 0, IN_TROUBLE, FIRST_SEEN, DEFEATED_LOCAL_PLAYER, DEFEATED_BY_LOCAL_PLAYER, LOST };

/// true: he had something to say, and says it
Bool say( Player *commander, Event event );
/// an object of a player's has been hit (its health is what is left)
void noteHit( const Object *victim, const Player *by, Bool killed );
/// a player is out (0x57E7C0); what is said of it waits for the announcer (0x5764A0)
void notePlayerDefeated( const Player *player );
/// each client frame
void update();
void reset();
/// the announcer or the commander is still speaking: the end screen waits (0x5764A0, 0x930AA0)
Bool holdsEndScreen();

} // namespace RA3Commander
