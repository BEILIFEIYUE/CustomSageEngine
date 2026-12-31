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

// FILE: DisconnectControls.cpp ///////////////////////////////////////////////////////////////////////
// Author: Bryan Cleveland - March 2001
// Desc: GUI menu for network disconnects
///////////////////////////////////////////////////////////////////////////////////////////////////

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameClient/GameWindow.h"
#include "GameClient/GameText.h"
#include "GameClient/Gadget.h"
#include "GameClient/GadgetTextEntry.h"
#include "GameClient/GadgetListBox.h"
#include "GameClient/GameClient.h"
#include "GameClient/DisconnectMenu.h"
#include "GameClient/GameWindowManager.h"
#include "Common/NameKeyGenerator.h"
#include "GameNetwork/NetworkDefs.h"

// Private Data -----------------------------
static WindowLayout *disconnectMenuLayout;

static NameKeyType textEntryID = NAMEKEY_INVALID;
static NameKeyType textDisplayID = NAMEKEY_INVALID;

static GameWindow *textEntryWindow = nullptr;
static GameWindow *textDisplayWindow = nullptr;

static NameKeyType buttonQuitID = NAMEKEY_INVALID;
static GameWindow *buttonQuitWindow = nullptr;

// CustomSageEngine: a kick button per other player: 15 for 16 slots (the layout has 7, the rows of the later
// slots are added when it is read, GameClient/WindowSlotRows.h).  Button n is ButtonKickPlayer<n+1>.
enum { DISCONNECT_VOTE_BUTTONS = MAX_SLOTS - 1 };
static NameKeyType buttonVotePlayerID[DISCONNECT_VOTE_BUTTONS];
static GameWindow *buttonVotePlayerWindow[DISCONNECT_VOTE_BUTTONS] = { nullptr };

static void InitDisconnectWindow() {
	textEntryID = TheNameKeyGenerator->nameToKey( "DisconnectScreen.wnd:TextEntry");
	textDisplayID = TheNameKeyGenerator->nameToKey( "DisconnectScreen.wnd:ListboxTextDisplay");

	textEntryWindow = TheWindowManager->winGetWindowFromId(nullptr, textEntryID);
	textDisplayWindow = TheWindowManager->winGetWindowFromId(nullptr, textDisplayID);

	if (textEntryWindow != nullptr) {
		GadgetTextEntrySetText(textEntryWindow, UnicodeString::TheEmptyString);
		TheWindowManager->winSetFocus(textEntryWindow);
	}

	buttonQuitID = TheNameKeyGenerator->nameToKey( "DisconnectScreen.wnd:ButtonQuitGame");
	buttonQuitWindow = TheWindowManager->winGetWindowFromId(nullptr, buttonQuitID);

	for (Int i = 0; i < DISCONNECT_VOTE_BUTTONS; ++i)
	{
		AsciiString name;
		name.format("DisconnectScreen.wnd:ButtonKickPlayer%d", i + 1);
		buttonVotePlayerID[i] = TheNameKeyGenerator->nameToKey(name);
		buttonVotePlayerWindow[i] = TheWindowManager->winGetWindowFromId(nullptr, buttonVotePlayerID[i]);
	}
}

//------------------------------------------------------
/** Show the Disconnect Screen */
//------------------------------------------------------
void ShowDisconnectWindow()
{

	// load the quit menu from the layout file if needed
	if( disconnectMenuLayout == nullptr )
	{

		// load layout from disk
		disconnectMenuLayout = TheWindowManager->winCreateLayout( "Menus/DisconnectScreen.wnd" );

		// init it
		InitDisconnectWindow();

		// show it
		disconnectMenuLayout->hide( FALSE );

	}
	else
	{

		disconnectMenuLayout->hide( FALSE );

	}

	for (Int i = 0; i < DISCONNECT_VOTE_BUTTONS; ++i)
	{
		if (buttonVotePlayerWindow[i])
			buttonVotePlayerWindow[i]->winEnable(TRUE);
	}
	buttonQuitWindow->winEnable(TRUE);
	disconnectMenuLayout->bringForward();

	GadgetListBoxReset(textDisplayWindow);
	GadgetListBoxAddEntryText(textDisplayWindow, TheGameText->fetch("GUI:InternetDisconnectionMenuBody1"),
		GameMakeColor(255,255,255,255), -1);

}

//------------------------------------------------------
/** Hide the Disconnect Screen */
//------------------------------------------------------
void HideDisconnectWindow()
{

	// load the quit menu from the layout file if needed
	if( disconnectMenuLayout == nullptr )
	{

		// load layout from disk
		disconnectMenuLayout = TheWindowManager->winCreateLayout( "Menus/DisconnectScreen.wnd" );

		// init it
		InitDisconnectWindow();

		// show it
		disconnectMenuLayout->hide( TRUE );

	}
	else
	{

		disconnectMenuLayout->hide( TRUE );

	}

}

//-------------------------------------------------------------------------------------------------
/** Input callback for the control bar parent */
//-------------------------------------------------------------------------------------------------
WindowMsgHandledType DisconnectControlInput( GameWindow *window, UnsignedInt msg,
																						WindowMsgData mData1, WindowMsgData mData2 )
{

	return MSG_IGNORED;

}

//-------------------------------------------------------------------------------------------------
/** System callback for the control bar parent */
//-------------------------------------------------------------------------------------------------
WindowMsgHandledType DisconnectControlSystem( GameWindow *window, UnsignedInt msg,
																			 WindowMsgData mData1, WindowMsgData mData2 )
{
	switch( msg )
	{

		//---------------------------------------------------------------------------------------------
		case GBM_SELECTED:
		{

			GameWindow *control = (GameWindow *) mData1;
			Int controlID = control->winGetWindowId();

			if (controlID == buttonQuitID) {
				TheDisconnectMenu->quitGame();
				buttonQuitWindow->winEnable(FALSE);
			} else {
				for (Int i = 0; i < DISCONNECT_VOTE_BUTTONS; ++i) {
					if (controlID == buttonVotePlayerID[i] && buttonVotePlayerWindow[i] != nullptr) {
						TheDisconnectMenu->voteForPlayer(i);
						buttonVotePlayerWindow[i]->winEnable(FALSE);
						break;
					}
				}
			}

			break;

		}

		case GEM_EDIT_DONE:
		{
//			DEBUG_LOG(("DisconnectControlSystem - got GEM_EDIT_DONE."));
			GameWindow *control = (GameWindow *)mData1;
			Int controlID = control->winGetWindowId();

			// Take the user's input and echo it into the chat window as well as
			// send it to the other clients on the lan
			if ( controlID == textEntryID )
			{
				UnicodeString txtInput;

//				DEBUG_LOG(("DisconnectControlSystem - GEM_EDIT_DONE was from the text entry control."));

				// read the user's input
				txtInput.set(GadgetTextEntryGetText( textEntryWindow ));
				// Clear the text entry line
				GadgetTextEntrySetText(textEntryWindow, UnicodeString::TheEmptyString);
				// Clean up the text (remove leading/trailing chars, etc)
				txtInput.trim();
				// Echo the user's input to the chat window
				if (!txtInput.isEmpty()) {
//					DEBUG_LOG(("DisconnectControlSystem - sending string %ls", txtInput.str()));
					TheDisconnectMenu->sendChat(txtInput);
				}

			}
			break;
		}

		//---------------------------------------------------------------------------------------------
		default:
			return MSG_IGNORED;

	}

	return MSG_HANDLED;

}

