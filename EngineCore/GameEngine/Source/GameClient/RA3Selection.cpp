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

// RA3Selection.cpp -- what the left button (B11AD0, AA3670, AC3290, AC9CB0) and the control groups' keys (A9A5E0, ABC2B0, ABC450, A8D180)
// select in Red Alert 3 and Uprising. Who can be selected at all, and
// who with others (A86A00: nobody but one's own, no building): CanSelectDrawable, RA3ObjectExtension::canBeSelected. Client only.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameClient/RA3Selection.h"

#include <vector>

#include "Common/GlobalData.h"
#include "Common/MessageStream.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"

#include "GameClient/Drawable.h"
#include "GameClient/GameClient.h"
#include "GameClient/InGameUI.h"
#include "GameClient/InGameUIExtension.h"
#include "GameClient/RA3InGameUI.h"
#include "GameClient/SelectionXlat.h"
#include "GameClient/View.h"

#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/Squad.h"

namespace
{

/// 501: these, instead of what was selected or with it
void select( const std::vector<Drawable *> &draws, Bool instead )
{
	if (instead)
		TheInGameUI->deselectAllDrawables();
	if (draws.empty())
		return;
	GameMessage *msg = TheMessageStream->appendMessage( GameMessage::MSG_CREATE_SELECTED_GROUP );
	msg->appendBooleanArgument( instead );
	for (Drawable *draw : draws)
	{
		msg->appendObjectIDArgument( draw->getObject()->getID() );
		TheInGameUI->selectDrawable( draw );
	}
}

/// 505 (A8D9E0)
void deselect( Drawable *draw )
{
	TheMessageStream->appendMessage( GameMessage::MSG_REMOVE_FROM_SELECTED_GROUP )->appendObjectIDArgument( draw->getObject()->getID() );
	TheInGameUI->deselectDrawable( draw );
}

/** AA3670 (E1), the PreferSelection key held. One that is selected is let go. The first is just taken. One that can be with others (his own unit) joins
	* them, but for a single one that cannot (a building, a stranger's): he takes its place. One that cannot takes a single one's place, never several' */
void clickToo( Drawable *draw )
{
	const std::vector<Drawable *> one( 1, draw );
	const Int count = TheInGameUI->getSelectCount();
	if (draw->isSelected())
		deselect( draw );
	else if (count == 0)
		select( one, FALSE );
	else if (!CanSelectDrawable( draw, TRUE ))
	{
		if (count == 1)
			select( one, TRUE );
	}
	else
		select( one, count == 1 && !CanSelectDrawable( TheInGameUI->getFirstSelectedDrawable(), TRUE ) );
}

}	// namespace

//-------------------------------------------------------------------------------------------------
/// B11AD0 (E1). With the orders on the left button too, what AB5180 asks before the selection comes first
CommandXlatExtension::SelectAnswer RA3Selection::click( const std::list<Drawable *> &under )
{
	if (!RA3ObjectExtension::isNew( getenv("CSE_RA3_SELECT_CLICK_OLD") ))
		return CommandXlatExtension::SELECT_NOT_SAID;
	Drawable *draw = under.empty() ? nullptr : under.front();
	if (draw == nullptr || draw->getObject() == nullptr || !CanSelectDrawable( draw, FALSE ))
		return CommandXlatExtension::SELECT_NOTHING;
	if (!TheGlobalData->m_useAlternateMouse && TheInGameUI->getSelectCount() > 0 && TheGameClient->evaluateContextCommand( draw, draw->getPosition(),
		CommandTranslator::EVALUATE_ONLY ) != GameMessage::MSG_INVALID)
		return CommandXlatExtension::SELECT_NOTHING;
	if (TheInGameUI->isInPreferSelectionMode())
		clickToo( draw );
	else
		select( std::vector<Drawable *>( 1, draw ), TRUE );
	return CommandXlatExtension::SELECT_DONE;
}

//-------------------------------------------------------------------------------------------------
/** AC3290, ABA900, AB7850 (E1 + E2): his own units, no building; the HARVESTERs only when there is nobody else. Nobody there: nobody is selected any more,
	* unless the PreferSelection key is held */
CommandXlatExtension::SelectAnswer RA3Selection::box( const std::list<Drawable *> &inside )
{
	if (!RA3ObjectExtension::isNew( getenv("CSE_RA3_SELECT_BOX_OLD") ))
		return CommandXlatExtension::SELECT_NOT_SAID;
	std::vector<Drawable *> units, harvesters;
	for (Drawable *draw : inside)
		if (draw != nullptr && draw->getObject() != nullptr && CanSelectDrawable( draw, TRUE ))
			( draw->getObject()->isKindOf( KINDOF_HARVESTER ) ? harvesters : units ).push_back( draw );
	select( units.empty() ? harvesters : units, !TheInGameUI->isInPreferSelectionMode() );
	return CommandXlatExtension::SELECT_DONE;
}

//-------------------------------------------------------------------------------------------------
/** AC9CB0, AC90F0, AC8D50 (E1): in no mode, on one that can be with others: everybody on the screen like any one that is selected (ACA8D0, 502). That is
	* the one the first click left, and with the PreferSelection key held those before him too */
CommandXlatExtension::SelectAnswer RA3Selection::doubleClick( const ICoord2D &at )
{
	if (!RA3ObjectExtension::isNew( getenv("CSE_RA3_SELECT_ALIKE_OLD") ))
		return CommandXlatExtension::SELECT_NOT_SAID;
	if (TheInGameUI->getGUICommand() != nullptr || TheInGameUI->isInAttackMoveToMode() || TheInGameUI->isInForceMoveToMode()
		|| ( RA3InGameUI::get() != nullptr && RA3InGameUI::get()->isInReverseMoveMode() ))
		return CommandXlatExtension::SELECT_NOTHING;
	Drawable *draw = const_cast<Drawable *>( InGameUIExtension::get().standIn( TheTacticalView->pickDrawable( &at, FALSE, PICK_TYPE_SELECTABLE ) ) );
	if (draw == nullptr || !CanSelectDrawable( draw, TRUE ))
		return CommandXlatExtension::SELECT_NOTHING;
	if (!TheInGameUI->isInPreferSelectionMode())
		TheInGameUI->deselectAllDrawables();
	if (!draw->isSelected())
	{
		GameMessage *msg = TheMessageStream->appendMessage( GameMessage::MSG_CREATE_SELECTED_GROUP_NO_SOUND );
		msg->appendBooleanArgument( TheInGameUI->getSelectCount() == 0 );
		msg->appendObjectIDArgument( draw->getObject()->getID() );
		TheInGameUI->selectDrawable( draw );
	}
	TheInGameUI->selectMatchingAcrossScreen();
	TheMessageStream->appendMessage( GameMessage::MSG_END_AREA_SELECTION_HINT )->appendDrawableIDArgument( draw->getID() );
	return CommandXlatExtension::SELECT_DONE;
}

//-------------------------------------------------------------------------------------------------
namespace
{

/// the group whose key was the last one pressed (selected or added), and when: ABC2B0's +12 and +8
Int s_lastGroup = -1;
UnsignedInt s_lastTime = 0;

/// 8351F0: those of the group that live and can be selected
std::vector<Object *> membersOf( Int group )
{
	std::vector<Object *> members;
	Player *me = ThePlayerList->getLocalPlayer();
	Squad *squad = me != nullptr ? me->getHotkeySquad( group ) : nullptr;
	if (squad != nullptr)
		for (Object *obj : squad->getLiveObjects())
			if (obj != nullptr && obj->isSelectable() && obj->getDrawable() != nullptr)
				members.push_back( obj );
	return members;
}

/// A8D180, A86190: the view goes to the one nearest to the middle of them all
void viewGroup( Int group )
{
	const std::vector<Object *> members = membersOf( group );
	if (members.empty())
		return;
	Coord3D middle = { 0.0f, 0.0f, 0.0f };
	for (const Object *obj : members)
		middle.add( *obj->getPosition() );
	middle.scale( 1.0f / (Real)members.size() );
	const auto distance = [&middle]( const Object *obj )
	{
		Coord3D way = *obj->getPosition();
		way.sub( middle );
		return way.lengthSqr();
	};
	const Object *nearest = members[0];
	for (const Object *obj : members)
		if (distance( obj ) < distance( nearest ))
			nearest = obj;
	TheTacticalView->userLookAt( nearest->getDrawable()->getPosition() );
}

/// the same key again within a double click's time
Bool isAgain( Int group, UnsignedInt now )
{
	return group == s_lastGroup && now - s_lastTime < TheGlobalData->m_doubleClickTimeMS;
}

/// (what the logic does with the message, 83ECC0, 83EDD0: one that cannot be with others only as the first)
void showSelected( const std::vector<Object *> &members )
{
	for (Object *obj : members)
		if (TheInGameUI->getSelectCount() == 0 || CanSelectDrawable( obj->getDrawable(), TRUE ))
			TheInGameUI->selectDrawable( obj->getDrawable() );
}

}	// namespace

//-------------------------------------------------------------------------------------------------
/** (E1) A9A5E0: a group is made of his own selected ones; with none it stays as it is. ABC2B0: the group is selected; its key again shows it, while all of
	* it are still selected. ABC450: the group is added; its key again shows it */
Bool RA3Selection::groupKey( CommandXlatExtension::GroupKey key, Int group )
{
	if (!RA3ObjectExtension::isNew( getenv("CSE_RA3_GROUP_KEYS_OLD") ) || group < 0 || group > 9)
		return FALSE;
	const UnsignedInt now = timeGetTime();
	switch (key)
	{
		case CommandXlatExtension::GROUP_MAKE:
		{
			GameMessage *msg = nullptr;
			for (const Drawable *draw : *TheInGameUI->getAllSelectedDrawables())
				if (draw != nullptr && draw->getObject() != nullptr && draw->getObject()->isLocallyControlled())
				{
					if (msg == nullptr)
						msg = TheMessageStream->appendMessage( (GameMessage::Type)( GameMessage::MSG_CREATE_TEAM0 + group ) );
					msg->appendObjectIDArgument( draw->getObject()->getID() );
				}
			break;
		}
		case CommandXlatExtension::GROUP_SELECT:
		{
			const std::vector<Object *> members = membersOf( group );
			Bool shows = isAgain( group, now );
			for (const Object *obj : members)
				shows = shows && obj->getDrawable()->isSelected();
			if (shows)
				viewGroup( group );
			else
			{
				TheInGameUI->deselectAllDrawables();
				TheMessageStream->appendMessage( (GameMessage::Type)( GameMessage::MSG_SELECT_TEAM0 + group ) );
				showSelected( members );
				CommandXlatExtension::get().onSelectionChanged();
			}
			s_lastGroup = group;
			s_lastTime = now;
			break;
		}
		case CommandXlatExtension::GROUP_ADD:
			if (isAgain( group, now ))
				viewGroup( group );
			else
			{
				TheMessageStream->appendMessage( (GameMessage::Type)( GameMessage::MSG_ADD_TEAM0 + group ) );
				showSelected( membersOf( group ) );
				CommandXlatExtension::get().onSelectionChanged();
			}
			s_lastGroup = group;
			s_lastTime = now;
			break;
		case CommandXlatExtension::GROUP_VIEW:
			viewGroup( group );
			break;
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
namespace
{

Bool hasKind( const Object *obj, const char *kind )
{
	const RA3GameObjectTemplate &t = RA3GameObjectTemplate::of( obj->getTemplate() );
	const Int bit = RA3GameObjectTemplate::kindOfBit( kind );
	return bit >= 0 && t.hasKindOf() && t.hasKindOfBit( bit );
}

/// 4D98D0: one that can move and can be with others; no harvester (nor DOZER, ENGINEER), unless it CAN_ATTACK
Bool isOfAll( const Object *obj )
{
	if (!obj->isMobile() || !obj->isLocallyControlled() || obj->getContainedBy() != nullptr || obj->isEffectivelyDead() || !obj->isMassSelectable())
		return FALSE;
	if (hasKind( obj, "IGNORES_SELECT_ALL" ) || hasKind( obj, "BEACON" ) || RA3WeaponStatuses::isOn( obj, "CARRYING_FLAG" ))
		return FALSE;
	return hasKind( obj, "CAN_ATTACK" ) || !( hasKind( obj, "DOZER" ) || hasKind( obj, "HARVESTER" ) || hasKind( obj, "ENGINEER" ) );
}

}	// namespace

//-------------------------------------------------------------------------------------------------
/** AC2980, 4F23E0's 554 (E1): all of the map, wherever the view is, in the order of the objects, instead of what was selected; nobody: that stays. (Ours says
	* who with the message of any selection; the original's logic finds them itself) */
Bool RA3Selection::all()
{
	if (!RA3ObjectExtension::isNew( getenv("CSE_RA3_SELECT_ALL_OLD") ))
		return FALSE;
	std::vector<Drawable *> draws;
	for (const Object *obj = TheGameLogic->getFirstObject(); obj != nullptr; obj = obj->getNextObject())
		if (obj->getDrawable() != nullptr && isOfAll( obj ))
			draws.push_back( obj->getDrawable() );
	if (!draws.empty())
	{
		select( draws, TRUE );
		CommandXlatExtension::get().onSelectionChanged();
		TheInGameUI->message( "GUI:SelectedAcrossMap" );
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3Selection::asksWindows()
{
	return !RA3ObjectExtension::isNew( getenv("CSE_RA3_SELECT_WINDOW_OLD") );
}

//-------------------------------------------------------------------------------------------------
Bool RA3Selection::refuses( const Drawable *draw )
{
	const Object *obj = draw->getObject();
	if (obj == nullptr || !RA3ObjectExtension::isNew( getenv("CSE_RA3_SELECT_BRIDGE_OLD") ))
		return FALSE;
	if (hasKind( obj, "MOVE_ONLY" ))
		return TRUE;
	const Drawable *first = hasKind( obj, "BRIDGE" ) ? TheInGameUI->getFirstSelectedDrawable() : nullptr;
	return first != nullptr && first->getObject() != nullptr && first->getObject()->isLocallyControlled();
}
