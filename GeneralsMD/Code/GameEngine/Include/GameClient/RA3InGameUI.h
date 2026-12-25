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

// RA3InGameUI.h -- Red Alert 3's part of the engine's in-game interface: its cursors over the world, its reverse move mode, its texts.

#pragma once

#include "GameClient/InGameUIExtension.h"

class RA3InGameUI : public InGameUIExtension
{
public:
	static RA3InGameUI *get();			///< nullptr: not Red Alert 3

	static Bool cursorChainOn();		///< rules 4's cursors over the world (GGC_RA3_TACTICAL_CURSOR_CHAIN_OLD=1: Zero Hour's)
	void refreshWorldCursor();			///< the cursor for what is under the mouse now
	Bool isInReverseMoveMode() const { return m_reverseMoveMode; }
	void setReverseMoveMode( Bool enabled ) { m_reverseMoveMode = enabled; }
	/// OpenCNC (Soviet Playtest-20 S16/S20: 0x0086A630 / 0x007A6B00 / 0x007524C0) the "+$%d" that rises where money is earned
	static void addCashFloatingText( const Object *whereObj, Int amount, const Player *cashOwner );

	virtual Bool takesCursor( Mouse::MouseCursor &cursor ) const override;
	virtual void updateCursor() override;
	virtual Bool mouseIsOnInterface() const override;
	virtual void pickOfSeveral( const Drawable *&draw, const Object *&obj ) const override;
	virtual Bool hintCursor( GameMessage::Type hint, const Object *obj, Bool selectable, const Object *source, GameWindow *window, Mouse::MouseCursor &cursor ) const override;
	virtual void beforeMouseMade() override;
	virtual void onMouseMade() override;
	virtual void onEvaMade() override;
	virtual void onClientUpdate() override;
	virtual void onModesCleared() override { m_reverseMoveMode = FALSE; }
	virtual const Drawable *standIn( const Drawable *draw ) const override;
	virtual Bool selectionIsLocked() const override;
	virtual const ThingTemplate *selectionTemplate( const Drawable *draw ) const override;
	virtual PickStep beforePicked( Drawable *&draw, const std::list<Drawable *> &picked ) const override;
	virtual Bool showsInFog( const Object *obj, Int playerIndex ) const override;
	virtual Int matchingKind( const Object *obj ) const override;
	virtual Bool soundIsTooQuiet( const AudioEventRTS *event, Real distance ) const override;
	virtual Real underAttackEventRange() const override;
	virtual void onInputDisabled() override;
	virtual void onTargetPicking( const CommandButton *command ) override;
	virtual Bool showsOwnTexts() const override;
	virtual Bool showsObjectTooltips() const override { return FALSE; }		///< (R7.8) no box over the things in the world
	virtual Bool showsPlayerInfoList() const override { return FALSE; }		///< (R7.8) its observers have a panel of their own
	virtual Int storedSupplies( const Object *obj ) const override;
	virtual Bool styleMessage( Color &color1, Color &color2, AsciiString &font, Int &size, Bool &bold ) const override;
	virtual Bool placeMessages( Int &x, Int &y ) const override;
	virtual void styleFloatingText( DisplayString &string, Int &frames ) const override;
	virtual Real floatingTextRise( Real perFrame ) const override;
	virtual void rankOf( const Player *player, UnsignedInt &rank, UnsignedInt &points ) const override;
	virtual void onControlBarMade() override;

private:
	Bool m_reverseMoveMode = FALSE;
	Bool m_hidForPlacing = FALSE;	///< (updateCursor) the pointer was hidden while a building was being placed
};
