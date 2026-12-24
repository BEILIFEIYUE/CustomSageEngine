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

// ElimVictoryConditions.h -- the victory conditions of a multiplayer game (VictoryConditionsInterface): the last alliance left wins.

#pragma once

#include "GameLogic/VictoryConditions.h"

class Player;

class VictoryConditions : public VictoryConditionsInterface
{
public:
	VictoryConditions();
	static VictoryConditions *create();		///< OpenCNC: the current game's

	virtual void init() override;
	virtual void reset() override;
	virtual void update() override;

	virtual Bool hasAchievedVictory(Player *player) override;					///< has a specific player and his allies won?
	virtual Bool hasBeenDefeated(Player *player) override;							///< has a specific player and his allies lost?
	virtual Bool hasSinglePlayerBeenDefeated(Player *player) override;	///< has a specific player lost?

	virtual void cachePlayerPtrs() override;											///< players have been created - cache the ones of interest

	virtual Bool isLocalAlliedVictory() override;								///< convenience function
	virtual Bool isLocalAlliedDefeat() override;									///< convenience function
	virtual Bool isLocalDefeat() override;												///< convenience function
	virtual Bool amIObserver() override { return m_isObserver;} 	///< Am I an observer?( need this for scripts )
	virtual UnsignedInt getEndFrame() override { return m_endFrame; }	///< on which frame was the game effectively over?
private:
	Player* findFirstUndefeatedPlayer(); ///< Find the first player that has not been defeated.
	void markAllianceVictorious(Player* victoriousPlayer); ///< Mark the victorious player and his allies as victorious.
	Bool multipleAlliancesExist(); ///< Are there multiple alliances still alive?
	Bool multipleAlliancesAtAll(); ///< (OpenCNC) are there multiple alliances, alive or not?

	Player*				m_players[MAX_PLAYER_COUNT];
	Int						m_localSlotNum;
	UnsignedInt		m_endFrame;
	Bool					m_isDefeated[MAX_PLAYER_COUNT];
	Bool					m_isVictorious[MAX_PLAYER_COUNT];
	Bool					m_localPlayerDefeated;												///< prevents condition from being signaled each frame
	Bool					m_singleAllianceRemaining;										///< prevents condition from being signaled each frame
	Bool					m_isObserver;
	Bool					m_alliancesCounted;										///< (OpenCNC) m_oneAllianceAtStart is known
	Bool					m_oneAllianceAtStart;									///< (OpenCNC) one side only (needsOpponent): nobody to beat

protected:

	// OpenCNC: what a game changes; Zero Hour's here
	virtual Bool areScriptsDeciding() const { return FALSE; }		///< the map's scripts end the game, not these rules
	virtual Bool needsOpponent() const { return FALSE; }			///< a game begun with one alliance is not won for being the last one
	virtual Bool showsDefeatMessage() const { return TRUE; }
	virtual void announce(Player *player, Bool won) { }				///< a player is out, or his side has won
};
