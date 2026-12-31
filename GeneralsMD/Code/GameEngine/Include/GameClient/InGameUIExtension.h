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

// InGameUIExtension.h -- CustomSageEngine: what a game changes in the engine's in-game interface (InGameUI). The class itself is Zero Hour's
// way: each hook here does and changes nothing. Client only.

#pragma once

#include <list>

#include "Common/AsciiString.h"
#include "Common/MessageStream.h"
#include "GameClient/Color.h"
#include "GameClient/Mouse.h"

class AudioEventRTS;
class CommandButton;
class DisplayString;
class Drawable;
class GameWindow;
class Object;
class Player;
class ThingTemplate;

//-------------------------------------------------------------------------------------------------
class InGameUIExtension
{
public:
	virtual ~InGameUIExtension() { }
	static InGameUIExtension &get();		///< the current game's

	// ---- the cursor
	virtual Bool takesCursor( Mouse::MouseCursor &cursor ) const { return FALSE; }	///< (setMouseCursor) it may change it; TRUE: it has set its own
	virtual void updateCursor() { }													///< each frame
	virtual Bool mouseIsOnInterface() const { return FALSE; }						///< on an interface that is no GameWindow
	/// with several selected: the one an order's hint is for (nullptr: none)
	virtual void pickOfSeveral( const Drawable *&draw, const Object *&obj ) const { }
	/// TRUE: cursor is the one for this hint (obj: what is under the mouse; source: the one selected)
	virtual Bool hintCursor( GameMessage::Type hint, const Object *obj, Bool selectable, const Object *source, GameWindow *window, Mouse::MouseCursor &cursor ) const { return FALSE; }

	// ---- the client (GameClient)
	virtual void beforeMouseMade() { }
	virtual void onMouseMade() { }			///< Mouse.ini is read, no cursor is loaded yet
	virtual void onEvaMade() { }
	virtual void onClientUpdate() { }		///< each client frame
	virtual void onOrderMessage( const GameMessage *msg ) { }	///< outgoing client order message on HintSpyTranslator

	// ---- the selection
	/// the one that is selected and under the mouse for draw (itself, or what it is a part of)
	virtual const Drawable *standIn( const Drawable *draw ) const { return draw; }
	virtual Bool selectionIsLocked() const { return FALSE; }						///< nothing is selected or let go now
	/// the template whose kind says whether draw can be picked (nullptr: the drawable's own)
	virtual Bool pickTypes( UnsignedInt &types ) const { return FALSE; }				///< TRUE: what a click asks for, whatever is selected or to be done
	virtual const ThingTemplate *selectionTemplate( const Drawable *draw ) const { return nullptr; }
	enum PickStep { PICKSTEP_GO_ON, PICKSTEP_LISTED, PICKSTEP_REFUSED };
	/// draw is about to join those picked: it may be changed to what it is a part of; LISTED: that is in the list already
	virtual PickStep beforePicked( Drawable *&draw, const std::list<Drawable *> &picked ) const { return PICKSTEP_GO_ON; }
	/// TRUE: an object in the fog for that player is drawn and picked as it is
	virtual Bool showsInFog( const Object *obj, Int playerIndex ) const { return FALSE; }
	/// selecting the ones like obj: only those of the same type and the same kind (a number of the game's own)
	virtual Int matchingKind( const Object *obj ) const { return 0; }
	// ---- sounds in the world
	/// TRUE: it is not begun, too quiet so far from the listener
	virtual Bool soundIsTooQuiet( const AudioEventRTS *event, Real distance ) const { return FALSE; }
	/// how near a recent "under attack" radar event keeps a new one away (0: the engine's way)
	virtual Real underAttackEventRange() const { return 0.0f; }

	// ---- modes
	virtual void onModesCleared() { }
	virtual void onInputDisabled() { }
	virtual void onTargetPicking( const CommandButton *command ) { }				///< a command's target is to be picked now

	// ---- what is shown
	virtual Bool showsOwnTexts() const { return FALSE; }				///< the subtitle and the timers, not here
	virtual Bool showsObjectTooltips() const { return TRUE; }
	virtual Bool showsPlayerInfoList() const { return TRUE; }
	virtual Int storedSupplies( const Object *obj ) const { return -1; }			///< boxes in a store that is no supply warehouse; -1: none
	/// a message's look; TRUE: size is the one to use, not adjusted to the resolution
	virtual Bool styleMessage( Color &color1, Color &color2, AsciiString &font, Int &size, Bool &bold ) const { return FALSE; }
	virtual Bool placeMessages( Int &x, Int &y ) const { return TRUE; }				///< FALSE: not shown now
	virtual UnsignedInt textFrame( UnsignedInt logicFrame ) const { return logicFrame; }	///< the clock of the messages and the floating texts
	virtual Int messageFrames( Int frames ) const { return frames; }											///< how long a message stays, by that clock
	virtual void styleFloatingText( DisplayString &string, Int &frames ) const { }
	virtual Real floatingTextVanish( Real perFrame ) const { return perFrame; }
	virtual Real floatingTextRise( Real perFrame ) const { return perFrame; }
	virtual void rankOf( const Player *player, UnsignedInt &rank, UnsignedInt &points ) const { }
	virtual Bool runsControlBar() const { return TRUE; }					///< FALSE: Zero Hour's control bar is kept (its commands, who is watched), not updated
	virtual void onControlBarMade() { }									///< made again
	virtual Bool usesRadarWindow() const { return TRUE; }
	virtual Bool announcesRadarEvents() const { return TRUE; }
	virtual Bool usesEngineWindowManager() const { return TRUE; }
	virtual Bool usesEngineShell() const { return TRUE; }
};
