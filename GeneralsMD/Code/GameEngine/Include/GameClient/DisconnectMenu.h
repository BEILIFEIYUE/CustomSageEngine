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

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

#pragma once

#include "GameNetwork/DisconnectManager.h"

enum DisconnectMenuStateType CPP_11(: Int) {
	DISCONNECTMENUSTATETYPE_SCREENON,
	DISCONNECTMENUSTATETYPE_SCREENOFF
};

class DisconnectMenu {
public:
	DisconnectMenu();
	virtual ~DisconnectMenu();

	void init();

	void attachDisconnectManager(DisconnectManager *disconnectManager);

	void showScreen();
	void hideScreen();
	Bool isScreenVisible() { return m_menuState == DISCONNECTMENUSTATETYPE_SCREENON; }

	void showPlayerControls(Int slot);
	void hidePlayerControls(Int slot);
	void showPacketRouterTimeout();
	void hidePacketRouterTimeout();

	void setPlayerName(Int playerNum, UnicodeString name);
	void setPlayerTimeoutTime(Int playerNum, time_t newTime);
	void setPacketRouterTimeoutTime(time_t newTime);

	void sendChat(UnicodeString text);
	void showChat(UnicodeString text);

	void quitGame();
	void removePlayer(Int slot, UnicodeString playerName);
	void voteForPlayer(Int slot);
	void updateVotes(Int slot, Int votes);

	// CustomSageEngine (R9.3): what the screen shows, for a front end of its own (Red Alert 3 mode's feg_m_disconnect: game.network,
	// GameClient/RA3GameAPI.h): the players not heard from (by slot), the seconds until they are dropped, their votes;
	// the packet router's seconds (-1: not shown)
	struct Row
	{
		UnicodeString name;
		Int seconds = -1;
		Int votes = 0;
		Bool shown = FALSE;
	};
	const Row &row(Int slot) const { return m_rows[slot]; }
	Int packetRouterSeconds() const { return m_routerSeconds; }

protected:
	DisconnectManager *m_disconnectManager;		///< For retrieving status updates from the disconnect manager.
	DisconnectMenuStateType m_menuState;			///< The current state of the menu screen.
	Row m_rows[MAX_SLOTS];										///< CustomSageEngine (R9.3): see row()
	Int m_routerSeconds;											///< CustomSageEngine (R9.3): see packetRouterSeconds()

	// CustomSageEngine: the layout has rows for 7 other players; the entries past them are null.
	static const char *const m_playerNameTextControlNames[MAX_SLOTS];	///< names of the player name controls in the window.
	static const char *const m_playerTimeoutTextControlNames[MAX_SLOTS]; ///< names of the timeout controls in the window.
	static const char *const m_playerVoteButtonControlNames[MAX_SLOTS];	///< names of the vote button controls in the window.
	static const char *const m_playerVoteCountControlNames[MAX_SLOTS];	///< names of the vote count static text controls in the window.
	static const char *const m_packetRouterTimeoutControlName;	///< name of the packet router timeout control window.
	static const char *const m_packetRouterTimeoutLabelControlName; ///< name of the packet router timeout label control window.
	static const char *const m_textDisplayControlName;	///< name of the text display listbox control window.
};

extern DisconnectMenu *TheDisconnectMenu;
