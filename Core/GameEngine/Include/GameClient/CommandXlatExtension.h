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

// CommandXlatExtension.h -- OpenCNC: what a game changes in how the player's clicks become orders (CommandTranslator,
// SelectionTranslator, LookAtTranslator). The class itself is Zero Hour's way: each hook here does and changes nothing.
// Client only: nothing here is asked by the logic.

#pragma once

#include "Common/MessageStream.h"
#include "GameClient/CommandXlat.h"
#include "GameClient/Mouse.h"

class AudioEventRTS;
class Object;

//-------------------------------------------------------------------------------------------------
class CommandXlatExtension
{
public:
	virtual ~CommandXlatExtension() { }
	static CommandXlatExtension &get();		///< the current game's

	// ---- a unit's answer (pickAndPlayUnitVoiceResponse)
	/// the selected ones, the one that speaks first in front (reordered: room for a list of its own)
	virtual const DrawableList *voiceOrder( const DrawableList *list, DrawableList &reordered ) const { return list; }
	virtual Object *speakerOf( Object *obj ) const { return obj; }				///< the one that answers for it
	/// the message whose voice answers msgType
	virtual GameMessage::Type voiceTypeOf( GameMessage::Type msgType ) const { return msgType; }
	/// TRUE: it has answered for this special power, with sound (or none: sound unchanged)
	virtual Bool specialPowerVoice( Object *obj, const PickAndPlayInfo *info, const AudioEventRTS *&sound ) const { return FALSE; }
	/// the voice instead of the one chosen; nullptr: that one
	virtual const AudioEventRTS *voiceOf( const Object *obj, GameMessage::Type msgType, const PickAndPlayInfo *info, const Object *target ) const { return nullptr; }
	/// the message a move given as msgType is answered as
	virtual GameMessage::Type moveVoiceType( GameMessage::Type msgType ) const { return GameMessage::MSG_DO_MOVETO; }

	// ---- orders
	/// an order at pos on obj (its drawable draw): on the part of it that is meant; TRUE: both are changed
	virtual Bool refineTarget( const Coord3D *pos, Drawable *&draw, Object *&obj ) const { return FALSE; }
	/// TRUE: the move, attack move or force move to pos is not given
	virtual Bool refusesMove( GameMessage::Type msgType, const Coord3D *pos ) const { return FALSE; }
	/// TRUE: the selected ones take no order on the ground; result: what the evaluation returns
	virtual Bool refusesGroundOrder( const Coord3D *pos, CommandTranslator::CommandEvaluateType type, GameMessage::Type &result ) const { return FALSE; }
	/// the current mode orders on the ground whatever is under the mouse
	virtual Bool ordersGroundOnly() const { return FALSE; }
	/// TRUE: it has said whether the selected ones reach pos (draw: what is there, or nullptr)
	virtual Bool canReach( const Drawable *draw, const Coord3D *pos, Bool &reaches ) const { return FALSE; }
	/// an order on draw nothing else takes is a move there; endMoveToObject after it (after a move on the ground too)
	virtual Bool beginMoveToObject( const Drawable *draw ) { return FALSE; }
	virtual void endMoveToObject() { }
	virtual Bool hintsAttackMoveFirst() const { return FALSE; }		///< the attack move's cursor before the waypoints'

	/// while an order on an object is weighed
	class WeighingScope
	{
	public:
		explicit WeighingScope( const Object *obj ) : m_token( CommandXlatExtension::get().beginWeighing( obj ) ) { }
		~WeighingScope() { if (m_token) CommandXlatExtension::get().endWeighing(); }
		WeighingScope( const WeighingScope & ) = delete;
		WeighingScope &operator=( const WeighingScope & ) = delete;
	private:
		const Bool m_token;
	};
	virtual Bool beginWeighing( const Object *obj ) { return FALSE; }	///< TRUE: endWeighing is called
	virtual void endWeighing() { }

	virtual Bool ignoresWorldClicks() const { return FALSE; }			///< the interface has the mouse
	virtual Bool changeVeterancy( Object *obj, Bool up ) const { return FALSE; }	///< (a debug command) TRUE: done or refused

	// ---- the cursor and the selection
	virtual Bool hintsOrderFirst() const { return FALSE; }				///< a mode's order is hinted, not the selection
	virtual void setCursor( Mouse::MouseCursor cursor ) const { TheMouse->setCursor( cursor ); }
	virtual void restoreCursor( Mouse::MouseCursor cursor ) const { TheMouse->setCursor( cursor ); }	///< after a scroll
	virtual Bool hidesPointer() const { return FALSE; }
	virtual void onSelectionChanged() const { }

	// ---- the view's scrolling
	virtual Bool blocksScrolling() const { return FALSE; }
	virtual Bool stopsOnlyScrolls() const { return FALSE; }				///< stopScrolling does nothing when nothing scrolls
	virtual Bool dragsViewFarther() const { return FALSE; }				///< the right button drags the view only past a click's tolerance
};
