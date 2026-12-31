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

// CommandXlatExtension.h -- CustomSageEngine: what a game changes in how the player's clicks become orders (CommandTranslator,
// SelectionTranslator, LookAtTranslator). The class itself is Zero Hour's way: each hook here does and changes nothing.
// Client only: nothing here is asked by the logic.

#pragma once

#include <list>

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
	/// what a click means to the selected ones
	enum ContextOrder
	{
		CONTEXT_NOT_SAID,				///< Zero Hour's order of questions (CommandTranslator::evaluateContextCommand)
		CONTEXT_NOTHING,
		CONTEXT_SELECT,					///< what is there is selected, it is no order
		CONTEXT_ENTER,
		CONTEXT_ATTACK,
		CONTEXT_FORCE_ATTACK,
		CONTEXT_FORCE_ATTACK_GROUND,
		CONTEXT_DOCK,
		CONTEXT_CRATE,
		CONTEXT_RALLY,
		CONTEXT_REMEMBERED,				///< what is there is only remembered: orderRemembered gives it
		CONTEXT_MOVE
	};
	/// draw: what is under the mouse, or nullptr; selects: the click (or the cursor) is also the one that selects
	virtual ContextOrder contextOrder( const Drawable *draw, const Coord3D *pos, Bool selects ) const { return CONTEXT_NOT_SAID; }
	/// (CONTEXT_REMEMBERED) the hint or the order itself
	virtual GameMessage::Type orderRemembered( CommandTranslator::CommandEvaluateType type ) const { return GameMessage::MSG_INVALID; }
	/// (CONTEXT_RALLY) the rally point of the selected one to pos; under: what is there, or nullptr
	virtual void giveRallyPoint( const Coord3D *pos, const Object *under ) const { }
	/// TRUE: his own units in what is selected, which is not his, take orders
	virtual Bool commandsGuests() const { return FALSE; }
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
	/// an order on target is in msg, whole: what the game says besides goes behind it
	virtual void noteTarget( GameMessage *msg, const Object *target ) const { }
	virtual Bool hintsAttackMoveFirst() const { return FALSE; }		///< the attack move's cursor before the waypoints'
	virtual Bool isCollectableCrate( const Object *obj ) const { return FALSE; }
	virtual Bool canSelectionCollectCrate( const Object *crate ) const { return FALSE; }
	virtual Bool postRallyPointForSelection( const Coord3D *pos ) const { return FALSE; }
	virtual Bool tryRallyOnSelectedFactory( const Object *under, CommandTranslator::CommandEvaluateType type, GameMessage::Type &result ) const { return FALSE; }
	virtual void appendExitContainerArg( GameMessage *exitMsg, const Object *objWantingExit ) const { }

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
	/// how the left button selects
	enum SelectAnswer
	{
		SELECT_NOT_SAID,		///< Zero Hour's rules (SelectionTranslator)
		SELECT_DONE,
		SELECT_NOTHING			///< it is no selection: the click goes on
	};
	/// under: what is under the mouse (isPoint) or in the box drawn with it
	virtual SelectAnswer selects( const std::list<Drawable *> &under, Bool isPoint ) const { return SELECT_NOT_SAID; }
	/// a double click; SELECT_NOTHING: it is a click like any other (1.12's D17930 table)
	virtual SelectAnswer selectsAlike( const ICoord2D &at ) const { return SELECT_NOT_SAID; }
	/// TRUE: a click does not select it (asked last: everything else is for it)
	virtual Bool refusesSelection( const Drawable *draw ) const { return FALSE; }
	virtual Bool windowsHideSelectable() const { return TRUE; }		///< what is behind a window of the interface cannot be selected
	/// a control group's key; FALSE: Zero Hour's way (SelectionTranslator)
	enum GroupKey { GROUP_MAKE, GROUP_SELECT, GROUP_ADD, GROUP_VIEW };
	virtual Bool takesGroupKey( GroupKey key, Int group ) const { return FALSE; }
	virtual Bool selectsAll() const { return FALSE; }		///< the key that selects all; FALSE: Zero Hour's way (CommandTranslator)

	// ---- the view's scrolling
	virtual Bool blocksScrolling() const { return FALSE; }
	virtual Bool stopsOnlyScrolls() const { return FALSE; }				///< stopScrolling does nothing when nothing scrolls
	virtual Bool dragsViewFarther() const { return FALSE; }				///< the right button drags the view only past a click's tolerance
	enum ScrollWay { SCROLLS_BY_DRAG, SCROLLS_BY_KEYS, SCROLLS_AT_EDGE };
	/// how far the view goes in frames (of a thirtieth of a second) that end held frames after the scroll began; toward: the way
	/// (-1, 0, 1), or how far the mouse is from where it began. FALSE: Zero Hour's speeds (LookAtTranslator)
	virtual Bool scrollsBy( ScrollWay way, const Coord2D &toward, Real held, Real frames, Coord2D &offset ) const { return FALSE; }
	/// (a drag) the view does not get farther in x, or in y, of the screen: the drag begins anew there
	virtual void stopsDragAt( Bool &inX, Bool &inY ) const { inX = inY = FALSE; }
	/// how far the view turns for a pixel of the middle button's drag; 0: Zero Hour's way
	virtual Real turnOfPixel() const { return 0.0f; }
	/// the wheel's notches, or a key's frames: closer above 0; FALSE: Zero Hour's way
	virtual Bool zoomsBy( Real steps ) const { return FALSE; }
	virtual void onViewSaved() const { }								///< a place of the view was remembered
};
