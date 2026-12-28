// Desc: what the computer commanders of a skirmish say to the local player (RA3Commander.h)

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/GameUtility.h"
#include "Common/GlobalData.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/RA3Tutorial.h"
#include "Common/Recorder.h"
#include "GameClient/RA3Commander.h"
#include "GameClient/RA3Eva.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3AIPlayer.h"

namespace RA3Commander
{

namespace
{

struct State
{
	UnsignedInt structureHit[MAX_PLAYER_COUNT][MAX_PLAYER_COUNT] = {};	///< [whose][by whom]: the frame of the last hit (player's +296, 0x84A910)
	Int destroyer[MAX_PLAYER_COUNT];		///< who last destroyed something of his (the score's +296, 0x85C840)
	Int lastOut = -1;						///< the victory conditions' +192
	Int winnerOverLocal = -1;		///< +196
	Bool waits = FALSE;					///< something above is to be said once the announcer is done

	State() { for (Int &d : destroyer) d = -1; }
};

State g_state;

/// (mode 2 of the game: a skirmish; a challenge is one)
Bool speaksHere()
{
	return TheGlobalData && TheGlobalData->m_ra3Only && TheGameLogic && TheGameLogic->isInGame() && !TheGameLogic->isInShellGame() &&
		TheGameLogic->isInSkirmishGame() && !RA3Tutorial::isActive() && !(TheRecorder && TheRecorder->isPlaybackMode()) &&
		ThePlayerList && RA3Eva::get();
}

Bool isIndex( Int player )
{
	return player >= 0 && player < MAX_PLAYER_COUNT;
}

} // namespace

Bool say( Player *commander, Event event )
{
	RA3AIPlayer *ai = speaksHere() ? RA3AIPlayer::of(commander) : nullptr;
	return ai && ai->sayOfEvent(event);
}

void noteHit( const Object *victim, const Player *by, Bool killed )
{
	const Player *whose = victim ? victim->getControllingPlayer() : nullptr;
	if (!whose || !by || !isIndex(whose->getPlayerIndex()) || !isIndex(by->getPlayerIndex()) || !TheGameLogic)
		return;
	if (victim->isKindOf(KINDOF_STRUCTURE))
		g_state.structureHit[whose->getPlayerIndex()][by->getPlayerIndex()] = TheGameLogic->getFrame();
	if (killed && by != whose)
		g_state.destroyer[whose->getPlayerIndex()] = by->getPlayerIndex();
}

void notePlayerDefeated( const Player *player )
{
	if (!speaksHere() || !player || !isIndex(player->getPlayerIndex()))
		return;
	g_state.lastOut = player->getPlayerIndex();
	if (player == ThePlayerList->getLocalPlayer())
		g_state.winnerOverLocal = g_state.destroyer[player->getPlayerIndex()];
	g_state.waits = TRUE;
}

/// 0x5764A0, once the announcements of who is out, of the victory and of the defeat are over
void update()
{
	if (!g_state.waits)
		return;
	if (!speaksHere())
	{
		g_state.waits = FALSE;
		return;
	}
	if (RA3Eva::get()->isTellingResult())
		return;
	g_state.waits = FALSE;
	Player *local = ThePlayerList->getLocalPlayer();
	if (g_state.winnerOverLocal >= 0)
	{
		say(ThePlayerList->getNthPlayer(g_state.winnerOverLocal), DEFEATED_LOCAL_PLAYER);
		g_state.winnerOverLocal = -1;
		return;
	}
	Player *out = ThePlayerList->getNthPlayer(g_state.lastOut);
	if (!out || !local || out == local)
		return;
	say(out, LOST);
	const UnsignedInt hit = g_state.structureHit[out->getPlayerIndex()][local->getPlayerIndex()];
	if (!local->isPlayerDead() && hit != 0 && hit + 120 * LOGICFRAMES_PER_SECOND > TheGameLogic->getFrame())
		say(out, DEFEATED_BY_LOCAL_PLAYER);
}

void reset()
{
	g_state = State();
}

Bool holdsEndScreen()
{
	return speaksHere() && (g_state.waits || RA3Eva::get()->isTellingResult() || RA3Tutorial::state().radarMoviePlaying);
}

} // namespace RA3Commander
