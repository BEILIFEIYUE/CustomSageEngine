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

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameClient/DisconnectMenu.h"
#include "GameClient/GUICallbacks.h"
#include "Common/NameKeyGenerator.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/GadgetStaticText.h"
#include "GameClient/GadgetListBox.h"
#include "GameClient/GameText.h"
#include "GameNetwork/NetworkInterface.h"
#include "GameClient/WindowSlotRows.h"

const char *const DisconnectMenu::m_playerNameTextControlNames[MAX_SLOTS] = {
	"DisconnectScreen.wnd:StaticPlayer1Name",
	"DisconnectScreen.wnd:StaticPlayer2Name",
	"DisconnectScreen.wnd:StaticPlayer3Name",
	"DisconnectScreen.wnd:StaticPlayer4Name",
	"DisconnectScreen.wnd:StaticPlayer5Name",
	"DisconnectScreen.wnd:StaticPlayer6Name",
	"DisconnectScreen.wnd:StaticPlayer7Name",
	"DisconnectScreen.wnd:StaticPlayer8Name",
	"DisconnectScreen.wnd:StaticPlayer9Name",
	"DisconnectScreen.wnd:StaticPlayer10Name",
	"DisconnectScreen.wnd:StaticPlayer11Name",
	"DisconnectScreen.wnd:StaticPlayer12Name",
	"DisconnectScreen.wnd:StaticPlayer13Name",
	"DisconnectScreen.wnd:StaticPlayer14Name",
	"DisconnectScreen.wnd:StaticPlayer15Name",
	nullptr
};

const char *const DisconnectMenu::m_playerTimeoutTextControlNames[MAX_SLOTS] = {
	"DisconnectScreen.wnd:StaticPlayer1Timeout",
	"DisconnectScreen.wnd:StaticPlayer2Timeout",
	"DisconnectScreen.wnd:StaticPlayer3Timeout",
	"DisconnectScreen.wnd:StaticPlayer4Timeout",
	"DisconnectScreen.wnd:StaticPlayer5Timeout",
	"DisconnectScreen.wnd:StaticPlayer6Timeout",
	"DisconnectScreen.wnd:StaticPlayer7Timeout",
	"DisconnectScreen.wnd:StaticPlayer8Timeout",
	"DisconnectScreen.wnd:StaticPlayer9Timeout",
	"DisconnectScreen.wnd:StaticPlayer10Timeout",
	"DisconnectScreen.wnd:StaticPlayer11Timeout",
	"DisconnectScreen.wnd:StaticPlayer12Timeout",
	"DisconnectScreen.wnd:StaticPlayer13Timeout",
	"DisconnectScreen.wnd:StaticPlayer14Timeout",
	"DisconnectScreen.wnd:StaticPlayer15Timeout",
	nullptr
};

const char *const DisconnectMenu::m_playerVoteButtonControlNames[MAX_SLOTS] = {
	"DisconnectScreen.wnd:ButtonKickPlayer1",
	"DisconnectScreen.wnd:ButtonKickPlayer2",
	"DisconnectScreen.wnd:ButtonKickPlayer3",
	"DisconnectScreen.wnd:ButtonKickPlayer4",
	"DisconnectScreen.wnd:ButtonKickPlayer5",
	"DisconnectScreen.wnd:ButtonKickPlayer6",
	"DisconnectScreen.wnd:ButtonKickPlayer7",
	"DisconnectScreen.wnd:ButtonKickPlayer8",
	"DisconnectScreen.wnd:ButtonKickPlayer9",
	"DisconnectScreen.wnd:ButtonKickPlayer10",
	"DisconnectScreen.wnd:ButtonKickPlayer11",
	"DisconnectScreen.wnd:ButtonKickPlayer12",
	"DisconnectScreen.wnd:ButtonKickPlayer13",
	"DisconnectScreen.wnd:ButtonKickPlayer14",
	"DisconnectScreen.wnd:ButtonKickPlayer15",
	nullptr
};

const char *const DisconnectMenu::m_playerVoteCountControlNames[MAX_SLOTS] = {
	"DisconnectScreen.wnd:StaticPlayer1Votes",
	"DisconnectScreen.wnd:StaticPlayer2Votes",
	"DisconnectScreen.wnd:StaticPlayer3Votes",
	"DisconnectScreen.wnd:StaticPlayer4Votes",
	"DisconnectScreen.wnd:StaticPlayer5Votes",
	"DisconnectScreen.wnd:StaticPlayer6Votes",
	"DisconnectScreen.wnd:StaticPlayer7Votes",
	"DisconnectScreen.wnd:StaticPlayer8Votes",
	"DisconnectScreen.wnd:StaticPlayer9Votes",
	"DisconnectScreen.wnd:StaticPlayer10Votes",
	"DisconnectScreen.wnd:StaticPlayer11Votes",
	"DisconnectScreen.wnd:StaticPlayer12Votes",
	"DisconnectScreen.wnd:StaticPlayer13Votes",
	"DisconnectScreen.wnd:StaticPlayer14Votes",
	"DisconnectScreen.wnd:StaticPlayer15Votes",
	nullptr
};

const char *const DisconnectMenu::m_packetRouterTimeoutControlName = "DisconnectScreen.wnd:StaticPacketRouterTimeout";
const char *const DisconnectMenu::m_packetRouterTimeoutLabelControlName = "DisconnectScreen.wnd:StaticPacketRouterTimeoutLabel";
const char *const DisconnectMenu::m_textDisplayControlName = "DisconnectScreen.wnd:ListboxTextDisplay";

static const Color chatNormalColor =  GameMakeColor(255,0,0,255);

// CustomSageEngine: the control of disconnect screen row slot, or null when the layout has no such row.  The
// layout has rows for 7 other players; the rows for the other players of 16 slots (15) are added
// when it is read (GameClient/WindowSlotRows.h).
static GameWindow *getPlayerControl(const char *const controlNames[MAX_SLOTS], Int slot) {
	if (slot < 0 || slot >= MAX_SLOTS || controlNames[slot] == nullptr) {
		return nullptr;
	}
	NameKeyType id = TheNameKeyGenerator->nameToKey(controlNames[slot]);
	return TheWindowManager->winGetWindowFromId(nullptr, id);
}

// CustomSageEngine: more than 7 rows (other players) go in the space of the original 7 (WindowSlotRows.h).
// The rows in use are the ones up to the last one with a visible name.
static void fitPlayerRows(const char *const nameControlNames[MAX_SLOTS]) {
	GameWindow *root = TheWindowManager->winGetWindowFromId(nullptr, TheNameKeyGenerator->nameToKey("DisconnectScreen.wnd:DisconnectWindow"));
	if (root == nullptr) {
		return;
	}
	Int rowsUsed = 0;
	for (Int i = 0; i < MAX_SLOTS; ++i) {
		GameWindow *control = getPlayerControl(nameControlNames, i);
		if (control != nullptr && !control->winIsHidden()) {
			rowsUsed = i + 1;
		}
	}
	FitSlotRows(root, "DisconnectScreen.wnd", rowsUsed);
}

DisconnectMenu *TheDisconnectMenu = nullptr;

DisconnectMenu::DisconnectMenu() {
	m_disconnectManager = nullptr;
	m_routerSeconds = -1;
}

DisconnectMenu::~DisconnectMenu() {
}

void DisconnectMenu::init() {
	m_disconnectManager = nullptr;
	for (Int i = 0; i < MAX_SLOTS; ++i)
		m_rows[i] = Row();
	m_routerSeconds = -1;
	HideDisconnectWindow();
	m_menuState = DISCONNECTMENUSTATETYPE_SCREENOFF;
}

void DisconnectMenu::attachDisconnectManager(DisconnectManager *disconnectManager) {
	m_disconnectManager = disconnectManager;
}

void DisconnectMenu::showScreen() {
	HideDiplomacy();
	HideInGameChat();
	HideQuitMenu();
	ShowDisconnectWindow();
	m_menuState = DISCONNECTMENUSTATETYPE_SCREENON;
	fitPlayerRows(m_playerNameTextControlNames);
}

void DisconnectMenu::hideScreen() {
	HideDisconnectWindow();
	m_menuState = DISCONNECTMENUSTATETYPE_SCREENOFF;
}

void DisconnectMenu::setPlayerName(Int playerNum, UnicodeString name) {
	if (playerNum >= 0 && playerNum < MAX_SLOTS)
	{
		m_rows[playerNum].name = name;
		m_rows[playerNum].seconds = -1;
	}
	GameWindow *control = getPlayerControl(m_playerNameTextControlNames, playerNum);

	if (control != nullptr) {
		if (!name.isEmpty()) {
			GadgetStaticTextSetText(control, name);
//			showPlayerControls(playerNum);
		}
	}

	control = getPlayerControl(m_playerTimeoutTextControlNames, playerNum);

	if (control != nullptr) {
		if (!name.isEmpty()) {
			GadgetStaticTextSetText(control, L"");
		}
	}

	if (!name.isEmpty()) {
		showPlayerControls(playerNum);
	} else {
		hidePlayerControls(playerNum);
	}
	fitPlayerRows(m_playerNameTextControlNames);
}

void DisconnectMenu::setPlayerTimeoutTime(Int playerNum, time_t newTime) {
	if (playerNum >= 0 && playerNum < MAX_SLOTS)
		m_rows[playerNum].seconds = static_cast<Int>(newTime);
	GameWindow *control = getPlayerControl(m_playerTimeoutTextControlNames, playerNum);

	char str[33]; // itoa uses a max of 33 bytes.
	itoa(newTime, str, 10);
	AsciiString asciiNum;
	asciiNum.set(str);
	UnicodeString uninum;
	uninum.translate(asciiNum);
	if (control != nullptr) {
		GadgetStaticTextSetText(control, uninum);
	}
}

void DisconnectMenu::showPlayerControls(Int slot) {
	if (slot >= 0 && slot < MAX_SLOTS)
		m_rows[slot].shown = TRUE;
	GameWindow *control = getPlayerControl(m_playerNameTextControlNames, slot);
	if (control != nullptr) {
		control->winHide(FALSE);
	}

	control = getPlayerControl(m_playerTimeoutTextControlNames, slot);
	if (control != nullptr) {
		control->winHide(FALSE);
	}

	control = getPlayerControl(m_playerVoteButtonControlNames, slot);
	if (control != nullptr) {
		control->winHide(FALSE);
		control->winEnable(TRUE);
	}

	control = getPlayerControl(m_playerVoteCountControlNames, slot);
	if (control != nullptr) {
		control->winHide(FALSE);
	}
}

void DisconnectMenu::hidePlayerControls(Int slot) {
	if (slot >= 0 && slot < MAX_SLOTS)
		m_rows[slot].shown = FALSE;
	GameWindow *control = getPlayerControl(m_playerNameTextControlNames, slot);
	if (control != nullptr) {
		control->winHide(TRUE);
	}

	control = getPlayerControl(m_playerTimeoutTextControlNames, slot);
	if (control != nullptr) {
		control->winHide(TRUE);
	}

	control = getPlayerControl(m_playerVoteButtonControlNames, slot);
	if (control != nullptr) {
		control->winHide(TRUE);
		control->winEnable(TRUE);
	}

	control = getPlayerControl(m_playerVoteCountControlNames, slot);
	if (control != nullptr) {
		control->winHide(TRUE);
	}
}

void DisconnectMenu::showPacketRouterTimeout() {
	m_routerSeconds = 0;
	NameKeyType id = TheNameKeyGenerator->nameToKey(m_packetRouterTimeoutLabelControlName);
	GameWindow *control = TheWindowManager->winGetWindowFromId(nullptr, id);

	if (control != nullptr) {
		control->winHide(FALSE);
	}

	id = TheNameKeyGenerator->nameToKey(m_packetRouterTimeoutControlName);
	control = TheWindowManager->winGetWindowFromId(nullptr, id);

	if (control != nullptr) {
		GadgetStaticTextSetText(control, L""); // start it off with a blank string.
		control->winHide(FALSE);
	}
}

void DisconnectMenu::hidePacketRouterTimeout() {
	m_routerSeconds = -1;
	NameKeyType id = TheNameKeyGenerator->nameToKey(m_packetRouterTimeoutLabelControlName);
	GameWindow *control = TheWindowManager->winGetWindowFromId(nullptr, id);

	if (control != nullptr) {
		control->winHide(TRUE);
	}

	id = TheNameKeyGenerator->nameToKey(m_packetRouterTimeoutControlName);
	control = TheWindowManager->winGetWindowFromId(nullptr, id);

	if (control != nullptr) {
		control->winHide(TRUE);
	}
}

void DisconnectMenu::setPacketRouterTimeoutTime(time_t newTime) {
	m_routerSeconds = static_cast<Int>(newTime);
	NameKeyType id = TheNameKeyGenerator->nameToKey(m_packetRouterTimeoutControlName);
	GameWindow *control = TheWindowManager->winGetWindowFromId(nullptr, id);

	char str[33]; // itoa uses a max of 33 bytes.
	itoa(newTime, str, 10);
	AsciiString asciiNum;
	asciiNum.set(str);
	UnicodeString uninum;
	uninum.translate(asciiNum);
	if (control != nullptr) {
		GadgetStaticTextSetText(control, uninum);
	}
}

void DisconnectMenu::sendChat(UnicodeString text) {
	TheNetwork->sendDisconnectChat(text);
}

void DisconnectMenu::showChat(UnicodeString text) {
	NameKeyType displayID = TheNameKeyGenerator->nameToKey(m_textDisplayControlName);
	GameWindow *displayControl = TheWindowManager->winGetWindowFromId(nullptr, displayID);

	if (displayControl != nullptr) {
		GadgetListBoxAddEntryText(displayControl, text, chatNormalColor, -1, -1);
	}
}

void DisconnectMenu::quitGame() {
	TheNetwork->quitGame();
}

void DisconnectMenu::removePlayer(Int slot, UnicodeString playerName) {
	hidePlayerControls(slot);

	NameKeyType displayID = TheNameKeyGenerator->nameToKey(m_textDisplayControlName);
	GameWindow *displayControl = TheWindowManager->winGetWindowFromId(nullptr, displayID);

	UnicodeString text;
//	UnicodeString name;
//	name.translate(playerName);
	text.format(TheGameText->fetch("Network:PlayerLeftGame"), playerName.str());

	if (displayControl != nullptr) {
		GadgetListBoxAddEntryText(displayControl, text, chatNormalColor, -1, -1);
	}
}

void DisconnectMenu::voteForPlayer(Int slot) {
	DEBUG_LOG(("Casting vote for disconnect slot %d", slot));
	TheNetwork->voteForPlayerDisconnect(slot); // Do this next.
}

void DisconnectMenu::updateVotes(Int slot, Int votes) {
	if (slot >= 0 && slot < MAX_SLOTS)
		m_rows[slot].votes = votes;
	GameWindow *control = getPlayerControl(m_playerVoteCountControlNames, slot);

	if (control != nullptr) {
		char votestr[16];
		itoa(votes, votestr, 10);
		AsciiString asciivotes;
		asciivotes.set(votestr);
		UnicodeString unistr;
		unistr.translate(asciivotes);

		GadgetStaticTextSetText(control, unistr);
	}
}
