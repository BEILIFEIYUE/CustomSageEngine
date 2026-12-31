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

// RA3InGameUI.cpp -- see RA3InGameUI.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include <algorithm>
#include <cmath>
#include <cwchar>

#include "Common/AudioEventInfo.h"
#include "Common/AudioEventRTS.h"
#include "Common/AudioSettings.h"
#include "Common/GameAudio.h"
#include "Common/GameUtility.h"
#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/RA3Game.h"
#include "Common/RA3Player.h"
#include "Common/Radar.h"
#include "Common/SageGame.h"

#include "GameClient/CommandXlat.h"
#include "GameClient/ControlBar.h"
#include "GameClient/Display.h"
#include "GameClient/DisplayString.h"
#include "GameClient/Drawable.h"
#include "GameClient/GameClient.h"
#include "GameClient/GameFont.h"
#include "GameClient/GameText.h"
#include "GameClient/InGameUI.h"
#include "GameClient/LookAtXlat.h"
#include "Common/SageSettings/SageAudioSettings.h"
#include "GameClient/RA3AudioSettings4.h"
#include "GameClient/RA3Eva.h"
#include "GameClient/RA3GameAPI.h"
#include "GameClient/RA3InGameUI.h"
#include "GameClient/RA3MouseCursors.h"
#include "GameClient/RA3OrderFeedback.h"
#include "GameClient/RA3Lan.h"
#include "GameClient/RA3TacticalUIData.h"
#include "GameClient/RA3UI.h"
#include "GameClient/SelectionInfo.h"
#include "GameClient/SelectionXlat.h"
#include "GameClient/View.h"

#include "GameLogic/RA3Scripts.h"
#include "GameLogic/RA3Visibility.h"
#include "GameLogic/Module/RA3HordeContain.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/GhostObject.h"
#include "GameLogic/Module/RA3OreNodeBehavior.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3Scripts.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/RA3PlayerTechManager.h"
#include "GameLogic/RA3SpecialPowerTemplate.h"
#include "GameLogic/TerrainLogic.h"

static RA3InGameUI s_ra3InGameUI;

//-------------------------------------------------------------------------------------------------
InGameUIExtension &InGameUIExtension::get()
{
	static InGameUIExtension s_zeroHour;
	if (TheGlobalData && TheGlobalData->m_ra3Only)
		return s_ra3InGameUI;
	return s_zeroHour;
}

//-------------------------------------------------------------------------------------------------
RA3InGameUI *RA3InGameUI::get()
{
	return TheGlobalData && TheGlobalData->m_ra3Only ? &s_ra3InGameUI : nullptr;
}

//-------------------------------------------------------------------------------------------------
Bool RA3InGameUI::cursorChainOn()
{
	if (!TheGlobalData || !TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *env = getenv("CSE_RA3_TACTICAL_CURSOR_CHAIN_OLD");
	return (env && env[0] == '1') ? FALSE : TRUE;
}

static Bool ra3UiSelCursorOverlayOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_UI_SEL_CURSOR_OVERLAY_OLD");
	return (TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
	        !(v != nullptr && v[0] == '1')) ? TRUE : FALSE;
}

void RA3InGameUI::refreshWorldCursor()
{
	if (!cursorChainOn() || !TheMouse || !TheGameClient || !TheInGameUI || TheInGameUI->isScrolling() || TheInGameUI->isSelecting())
		return;
	if (RA3UI::mouseOverInterface())
	{
		TheInGameUI->setMouseCursor(Mouse::ARROW);
		return;
	}
	if (RA3AimCursor::aiming() || RA3AimCursor::placing())
	{
		TheInGameUI->setMouseCursor(Mouse::ARROW);
		return;
	}

	const Bool selCurFix = ra3UiSelCursorOverlayOn();
	const MouseIO *io = TheMouse->getMouseStatus();
	Coord3D worldPos = {0.0f, 0.0f, 0.0f};
	if (!TheGlobalData || !TheGlobalData->m_headless)
	{
		Drawable *draw = nullptr;
		if (io && TheTacticalView)
		{
			if (selCurFix)
			{
				const Bool forceAtk = TheInGameUI->isInForceAttackMode();
				draw = TheTacticalView->pickDrawable(&io->pos, forceAtk, (PickType)getPickTypesForContext(forceAtk));
				const Object *pickedObj = draw ? draw->getObject() : nullptr;
				if (!pickedObj || (pickedObj->isEffectivelyDead() && !pickedObj->isKindOf(KINDOF_ALWAYS_SELECTABLE)))
					draw = nullptr;
			}
			else
			{
				draw = TheTacticalView->pickDrawable(&io->pos, FALSE, PICK_TYPE_SELECTABLE);
			}
			TheTacticalView->screenToTerrain(&io->pos, &worldPos);
		}
		if (draw)
		{
			const Object *dObj = draw->getObject();
			if (dObj && dObj->isKindOf(KINDOF_IGNORED_IN_GUI))
			{
				const Drawable *squadDraw = RA3HordeMemberUpdate::standIn(static_cast<const Drawable *>(draw));
				TheInGameUI->setMousedOverDrawableID((squadDraw != draw && squadDraw) ? squadDraw->getID() : INVALID_DRAWABLE_ID);
			}
			else
			{
				TheInGameUI->setMousedOverDrawableID(draw->getID());
			}
		}
		else
		{
			TheInGameUI->setMousedOverDrawableID(INVALID_DRAWABLE_ID);
		}
	}

	const Drawable * effDraw = TheGameClient->findDrawableByID(TheInGameUI->getMousedOverDrawableID());
	const Object *effObj = effDraw ? effDraw->getObject() : nullptr;
	const GameMessage::Type cmdType = TheGameClient->evaluateContextCommand(
		const_cast<Drawable *>(effDraw),
		effDraw ? effDraw->getPosition() : &worldPos,
		CommandTranslator::EVALUATE_ONLY);

	GameMessage::Type hintType = GameMessage::MSG_INVALID;
	switch (cmdType)
	{
	case GameMessage::MSG_DO_MOVETO:
	case GameMessage::MSG_DO_FORCEMOVETO:
	case GameMessage::MSG_RA3_REVERSE_MOVE:
		hintType = GameMessage::MSG_DO_MOVETO_HINT;
		break;
	case GameMessage::MSG_DO_ATTACKMOVETO:
		hintType = GameMessage::MSG_DO_ATTACKMOVETO_HINT;
		break;
	case GameMessage::MSG_ADD_WAYPOINT:
		hintType = GameMessage::MSG_ADD_WAYPOINT_HINT;
		break;
	case GameMessage::MSG_DO_ATTACK_OBJECT:
		hintType = GameMessage::MSG_DO_ATTACK_OBJECT_HINT;
		break;
	case GameMessage::MSG_DO_FORCE_ATTACK_OBJECT:
		hintType = GameMessage::MSG_DO_FORCE_ATTACK_OBJECT_HINT;
		break;
	case GameMessage::MSG_DO_FORCE_ATTACK_GROUND:
		hintType = GameMessage::MSG_DO_FORCE_ATTACK_GROUND_HINT;
		break;
	case GameMessage::MSG_ENTER:
		hintType = GameMessage::MSG_ENTER_HINT;
		break;
	case GameMessage::MSG_DOCK:
		hintType = GameMessage::MSG_DOCK_HINT;
		break;
	case GameMessage::MSG_GET_REPAIRED:
		hintType = GameMessage::MSG_GET_REPAIRED_HINT;
		break;
	case GameMessage::MSG_GET_HEALED:
		hintType = GameMessage::MSG_GET_HEALED_HINT;
		break;
	case GameMessage::MSG_DO_REPAIR:
		hintType = GameMessage::MSG_DO_REPAIR_HINT;
		break;
	case GameMessage::MSG_RESUME_CONSTRUCTION:
		hintType = GameMessage::MSG_RESUME_CONSTRUCTION_HINT;
		break;
	case GameMessage::MSG_CAPTUREBUILDING:
		hintType = GameMessage::MSG_CAPTUREBUILDING_HINT;
		break;
	case GameMessage::MSG_SET_RALLY_POINT:
		hintType = GameMessage::MSG_SET_RALLY_POINT_HINT;
		break;
	case GameMessage::MSG_DO_INVALID_HINT:		// (AC2F50: something is selected and none of them does anything here)
		hintType = GameMessage::MSG_DO_INVALID_HINT;
		break;
	default:
		break;
	}

	if (selCurFix && hintType == GameMessage::MSG_DO_MOVETO_HINT &&
	    !TheInGameUI->isInAttackMoveToMode() && !TheInGameUI->isInForceMoveToMode() && !m_reverseMoveMode && !m_placeRallyPointMode)
	{
		if (effDraw && CanSelectDrawable(effDraw, FALSE) && effObj && effObj->isLocallyControlled() && !effObj->isKindOf(KINDOF_MINE))
		{
			TheInGameUI->setMouseCursor(Mouse::SELECTING);
			return;
		}
		Bool anyLocal = FALSE, anyMobile = FALSE;
		if (const DrawableList *selList = TheInGameUI->getAllSelectedDrawables())
		{
			for (const Drawable *d : *selList)
			{
				const Object *u = d ? d->getObject() : nullptr;
				if (!u || !u->isLocallyControlled())
					continue;
				anyLocal = TRUE;
				if (!u->isKindOf(KINDOF_STRUCTURE))
				{
					anyMobile = TRUE;
					break;
				}
			}
		}
		if (anyLocal && !anyMobile)
		{
			TheInGameUI->setMouseCursor((effDraw && CanSelectDrawable(effDraw, FALSE)) ? Mouse::SELECTING : Mouse::ARROW);
			return;
		}
	}

	if (hintType != GameMessage::MSG_INVALID && RA3TacticalUIData::tacticalCursorsOn())
	{
		Mouse::MouseCursor ra3Cur = Mouse::INVALID_MOUSE_CURSOR;
		if (RA3TacticalUIData::resolveTacticalHintCursor(hintType, effObj, ra3Cur))
		{
			TheInGameUI->setMouseCursor(ra3Cur);
			return;
		}
	}
	if (selCurFix && hintType != GameMessage::MSG_INVALID)
	{
		switch (hintType)
		{
		case GameMessage::MSG_DO_MOVETO_HINT: TheInGameUI->setMouseCursor(Mouse::MOVETO); return;
		case GameMessage::MSG_DO_ATTACKMOVETO_HINT: TheInGameUI->setMouseCursor(Mouse::ATTACKMOVETO); return;
		case GameMessage::MSG_ADD_WAYPOINT_HINT: TheInGameUI->setMouseCursor(Mouse::WAYPOINT); return;
		case GameMessage::MSG_DO_ATTACK_OBJECT_HINT: TheInGameUI->setMouseCursor(Mouse::ATTACK_OBJECT); return;
		case GameMessage::MSG_DO_FORCE_ATTACK_OBJECT_HINT: TheInGameUI->setMouseCursor(Mouse::FORCE_ATTACK_OBJECT); return;
		case GameMessage::MSG_DO_FORCE_ATTACK_GROUND_HINT: TheInGameUI->setMouseCursor(Mouse::FORCE_ATTACK_GROUND); return;
		case GameMessage::MSG_ENTER_HINT: TheInGameUI->setMouseCursor(Mouse::ENTER_FRIENDLY); return;
		case GameMessage::MSG_DOCK_HINT: TheInGameUI->setMouseCursor(Mouse::DOCK); return;
		case GameMessage::MSG_GET_REPAIRED_HINT: TheInGameUI->setMouseCursor(Mouse::GET_REPAIRED); return;
		case GameMessage::MSG_GET_HEALED_HINT: TheInGameUI->setMouseCursor(Mouse::GET_HEALED); return;
		case GameMessage::MSG_DO_REPAIR_HINT: TheInGameUI->setMouseCursor(Mouse::DO_REPAIR); return;
		case GameMessage::MSG_RESUME_CONSTRUCTION_HINT: TheInGameUI->setMouseCursor(Mouse::RESUME_CONSTRUCTION); return;
		case GameMessage::MSG_CAPTUREBUILDING_HINT: TheInGameUI->setMouseCursor(Mouse::CAPTUREBUILDING); return;
		case GameMessage::MSG_SET_RALLY_POINT_HINT: TheInGameUI->setMouseCursor(Mouse::SET_RALLY_POINT); return;
		default: break;
		}
	}
	if (effDraw && CanSelectDrawable(effDraw, FALSE))
		TheInGameUI->setMouseCursor(Mouse::SELECTING);
	else
		TheInGameUI->setMouseCursor(Mouse::ARROW);
}

//-------------------------------------------------------------------------------------------------
Bool RA3InGameUI::mouseIsOnInterface() const
{
	const char *hudResetOld = CSE_LOGIC_ENV("CSE_RA3_HUD_CURSOR_RESET_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(hudResetOld != nullptr && hudResetOld[0] == '1') && RA3UI::mouseOverInterface();
}

//-------------------------------------------------------------------------------------------------
Bool RA3InGameUI::takesCursor( Mouse::MouseCursor &c ) const
{
	if (mouseIsOnInterface() && c != Mouse::SCROLL)
	{
		const Mouse::MouseCursor savedOverride = TheMouse->getCursorOverride();
		TheMouse->setCursorOverride(Mouse::INVALID_MOUSE_CURSOR);
		TheMouse->setCursor(Mouse::ARROW);
		TheMouse->setCursorOverride(savedOverride);
		return TRUE;
	}

	// CustomSageEngine (Red Alert 3, 2026-10-29): a power or an ability aimed through the interface (game.aimCursor): its button's
	// cursors over the world, the valid one over what it can be aimed at, else the invalid one (the stop sign)
	if (RA3AimCursor::aiming() && c != Mouse::SCROLL && !RA3UI::mouseOverInterface() && TheGameClient)
	{
		const Drawable *hovered = nullptr;
		Coord3D aimWorldPos = {0.0f, 0.0f, 0.0f};
		Bool hasAimWorldPos = FALSE;
		if (cursorChainOn() && TheTacticalView && (!TheGlobalData || !TheGlobalData->m_headless))
		{
			const MouseIO *mio = TheMouse->getMouseStatus();
			if (mio)
			{
				const Drawable *picked = TheTacticalView->pickDrawable(&mio->pos, FALSE, PICK_TYPE_SELECTABLE);
				if (picked && picked->getObject() && picked->getObject()->isKindOf(KINDOF_IGNORED_IN_GUI))
					picked = RA3HordeMemberUpdate::standIn(picked);
				hovered = picked;
				if (TheTacticalView->screenToTerrain(&mio->pos, &aimWorldPos))
				{
					Real waterZ = 0.0f;
					if (TheTerrainLogic && TheTerrainLogic->isUnderwater(aimWorldPos.x, aimWorldPos.y, &waterZ) && waterZ > aimWorldPos.z)
						aimWorldPos.z = waterZ;
					hasAimWorldPos = TRUE;
				}
			}
		}
		else
		{
			hovered = TheGameClient->findDrawableByID(TheInGameUI->getMousedOverDrawableID());
		}
		const Int p = RA3AimCursor::pointer(hovered ? hovered->getObject() : nullptr, hasAimWorldPos ? &aimWorldPos : nullptr);
		if (p > Mouse::NONE && p < Mouse::getCursorCount())
			c = (Mouse::MouseCursor)p;
		// CustomSageEngine (E229 12-11, UI-3: the playtest 12-09 issue 35) none while a radius cursor is drawn (RA3AimCursor::pointer's
		// Mouse::NONE; CSE_RA3_AIM_HIDE_POINTER_OLD=1: never)
		else if (p == Mouse::NONE)
			c = Mouse::NONE;
	}
	// CustomSageEngine (E262 12-14: the tester's report 8, E3: the original draws no mouse cursor while a building is being placed) the ghost
	// shown (RA3AimCursor::placing: game.ghost's, a wall line's) and the mouse over the world: none. Over the interface its own
	// (where the original puts it away: not found, RA3GameAPI.h). CSE_RA3_PLACE_HIDE_POINTER_OLD=1: placing() never, as before
	else if (RA3AimCursor::placing() && c != Mouse::SCROLL && !RA3UI::mouseOverInterface())
		c = Mouse::NONE;
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
void RA3InGameUI::updateCursor()
{
	// CustomSageEngine (Red Alert 3, 2026-10-29): while something is aimed through the interface (game.aimCursor), its cursor each
	// frame: over the world setMouseCursor makes it the aim's, over the interface the pointer
	if (RA3AimCursor::aiming() && TheMouse)
		TheInGameUI->setMouseCursor(RA3UI::mouseOverInterface() ? Mouse::ARROW : TheMouse->getMouseCursor());
	// CustomSageEngine (E262 12-14: the tester's report 8) while a building is being placed (the interface has the mouse: nothing else sets
	// the cursor) each frame: none over the world, the pointer over the interface; placed no more: a cursor hidden for it comes back
	// (nothing else sets one until the mouse moves). CSE_RA3_PLACE_HIDE_POINTER_OLD=1: placing() never, nothing done
	else if (TheMouse)
	{
		if (RA3AimCursor::placing())
		{
			m_hidForPlacing = TRUE;
			TheInGameUI->setMouseCursor(RA3UI::mouseOverInterface() ? Mouse::ARROW : TheMouse->getMouseCursor());
		}
		else if (m_hidForPlacing)
		{
			m_hidForPlacing = FALSE;
			if (TheMouse->getMouseCursor() == Mouse::NONE)
				TheMouse->setCursor(Mouse::ARROW);
		}
	}
}

//-------------------------------------------------------------------------------------------------
/// (CSE_RA3_UI_SEL_CURSOR_OVERLAY_OLD) a unit of the player's, not a structure where there is one
void RA3InGameUI::pickOfSeveral( const Drawable *&draw, const Object *&obj ) const
{
	const DrawableList *selected = TheInGameUI->getAllSelectedDrawables();
	if (!ra3UiSelCursorOverlayOn() || TheInGameUI->getSelectCount() <= 1 || !selected)
		return;
	for (const Drawable *d : *selected)
	{
		const Object *u = d ? d->getObject() : nullptr;
		if (u && u->isLocallyControlled() && (!obj || (obj->isKindOf(KINDOF_STRUCTURE) && !u->isKindOf(KINDOF_STRUCTURE))))
		{
			draw = d;
			obj = u;
		}
	}
}

/// source: pickOfSeveral's (a structure only when all of the player's are) or the only one
static Bool allSelectedAreStructures( const Object *source )
{
	return source == nullptr ? TheInGameUI->getSelectCount() != 1 : source->isKindOf(KINDOF_STRUCTURE);
}

//-------------------------------------------------------------------------------------------------
Bool RA3InGameUI::hintCursor( GameMessage::Type hint, const Object *obj, Bool selectable, const Object *source, GameWindow *window, Mouse::MouseCursor &cursor ) const
{
	if (RA3TacticalUIData::tacticalCursorsOn())
	{
		const Bool inGroundOrderMode = cursorChainOn() &&
			(TheInGameUI->isInAttackMoveToMode() || TheInGameUI->isInForceMoveToMode() || m_reverseMoveMode);
		const Bool skipForLocalSelect =
			(hint == GameMessage::MSG_DO_MOVETO_HINT && !inGroundOrderMode && !selectable && source && source->isLocallyControlled() && allSelectedAreStructures( source )) ||
			(hint == GameMessage::MSG_DO_MOVETO_HINT && !inGroundOrderMode && selectable && obj->isLocallyControlled() && !obj->isKindOf(KINDOF_MINE)) ||
			(hint == GameMessage::MSG_DO_MOVETO_HINT && TheRadar->isRadarWindow(window) && !rts::localPlayerHasRadar()) ||
			(hint == GameMessage::MSG_DO_ATTACKMOVETO_HINT && !inGroundOrderMode && selectable && obj->isLocallyControlled());
		return !skipForLocalSelect && RA3TacticalUIData::resolveTacticalHintCursor(hint, obj, cursor);
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
void RA3InGameUI::onInputDisabled()
{
	const char *uiOld = CSE_LOGIC_ENV("CSE_RA3_UI_INPUT_CAM_LETTERBOX_OLD");
	if (TheLookAtTranslator && RA3Pathfinder::ra3Rules4Game() && !(uiOld != nullptr && uiOld[0] == '1'))
		TheLookAtTranslator->stopScrolling();
}

//-------------------------------------------------------------------------------------------------
/// CustomSageEngine (Red Alert 3, R6.8 (2)): a power's announcement when its target is to be picked
/// (EvaEventToPlayWhenSelectingTarget), when it was not being picked already
void RA3InGameUI::onTargetPicking( const CommandButton *command )
{
	const AsciiString &name = command->getTextLabel();
	const RA3SpecialPowerTemplate *power = (TheEva && TheRA3SpecialPowerStore && name.isNotEmpty())
		? TheRA3SpecialPowerStore->findSpecialPowerTemplate(name) : nullptr;
	if (power)
		RA3Eva::get()->playRA3( power->getRA3EvaSelectingTarget() );
}

//-------------------------------------------------------------------------------------------------
Bool RA3InGameUI::showsOwnTexts() const
{
	return RA3UI::instance() != nullptr;	// (TacticalHUDSpecialPowerTimers renders the public timers)
}

//-------------------------------------------------------------------------------------------------
Int RA3InGameUI::storedSupplies( const Object *obj ) const
{
	const RA3OreNodeBehavior *oreNode = RA3OreNodeBehavior::of( obj );
	return oreNode != nullptr ? oreNode->getBoxesStored() : -1;
}

//-------------------------------------------------------------------------------------------------
Bool RA3InGameUI::styleMessage( Color &color1, Color &color2, AsciiString &font, Int &size, Bool &bold ) const
{
	Bool direct = FALSE;
	if (RA3TacticalUIData::tacticalUIDataOn())
	{
		const RA3TacticalUIData::MessageDisplayDataSpec &md = RA3TacticalUIData::messageDisplay();
		if (md.valid)
		{
			color1 = GameMakeColor(md.color1[0], md.color1[1], md.color1[2], 255);
			color2 = GameMakeColor(md.color2[0], md.color2[1], md.color2[2], 255);
			if (!md.font.name.empty())
				font = md.font.name.c_str();
			const char *fontScaleOld = CSE_LOGIC_ENV("CSE_RA3_MSG_FONT_SCALE_OLD");
			if (RA3Pathfinder::ra3Rules4Game() &&
			    !(fontScaleOld != nullptr && fontScaleOld[0] == '1'))
			{
				size = RA3TacticalUIData::scaledMessageFontPointSize();
				direct = TRUE;
			}
			else
			{
				size = static_cast<Int>(md.font.size);
			}
			bold = md.font.bold ? TRUE : FALSE;
		}
	}
	return direct;
}

//-------------------------------------------------------------------------------------------------
Bool RA3InGameUI::placeMessages( Int &x, Int &y ) const
{
	if (!cursorChainOn())
		return TRUE;
	Int aptX = 0, aptY = 0;
	Bool aptHidden = FALSE;
	if (RA3UI::tacticalMessagePosition(aptX, aptY, aptHidden))
	{
		x = aptX;
		y = aptY;
		return !aptHidden;
	}
	if (TheDisplay)
	{
		// TacticalHUD.apt (1365 x 768) places main.messageSurface at (10.0, 523.0).
		const Real scale = static_cast<Real>(TheDisplay->getHeight()) / 768.0f;
		x = std::max(10, static_cast<Int>(floorf(10.0f * scale + 0.5f)));
		y = static_cast<Int>(floorf(523.0f * scale + 0.5f));
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
// Messages (A8ACA0, A923F0) and floating texts (A9E080, A988B0, A8AB30, A9DF40), E1: by the client's frames, 30 a second
//-------------------------------------------------------------------------------------------------
Bool RA3InGameUI::screenTextOn()
{
	static const Bool s_old = getenv("CSE_RA3_SCREEN_TEXT_OLD") != nullptr && getenv("CSE_RA3_SCREEN_TEXT_OLD")[0] == '1';
	return !s_old && RA3TacticalUIData::tacticalUIDataOn();
}

static const Real CLIENT_FRAMES = 30.0f;		// (CAF9D4)

UnsignedInt RA3InGameUI::textFrame( UnsignedInt logicFrame ) const
{
	return screenTextOn() ? m_textFrame : logicFrame;
}

/// (A923F0) UIMessageDisplay's Delay, 60 without one; then it fades
Int RA3InGameUI::messageFrames( Int frames ) const
{
	if (!screenTextOn())
		return frames;
	const RA3TacticalUIData::MessageDisplayDataSpec &md = RA3TacticalUIData::messageDisplay();
	return (Int)(CLIENT_FRAMES * (md.valid ? md.delaySec : 60.0f));
}

/// (A988B0) UIFloatingTextDisplay's MoveVanishRate, 3 without one, a second
Real RA3InGameUI::floatingTextVanish( Real perFrame ) const
{
	if (!screenTextOn())
		return perFrame;
	const RA3TacticalUIData::FloatingTextDataSpec &ft = RA3TacticalUIData::floatingText();
	return (ft.valid ? ft.moveVanishRate : 3.0f) / CLIENT_FRAMES;
}

//-------------------------------------------------------------------------------------------------
void RA3InGameUI::styleFloatingText( DisplayString &string, Int &frames ) const
{
	if (RA3TacticalUIData::tacticalUIDataOn())
	{
		const RA3TacticalUIData::FloatingTextDataSpec &ft = RA3TacticalUIData::floatingText();
		if (ft.valid && screenTextOn())
		{
			// (A9DF40: Size x the display's height / 768, cut to whole pixels, three quarters of a point each; A9E080: TimeOut)
			const Int pixels = (Int)(ft.font.size * (Real)(TheDisplay ? TheDisplay->getHeight() : 768) / 768.0f);
			if (!ft.font.name.empty() && TheFontLibrary)
				string.setFont(TheFontLibrary->getFont(AsciiString(ft.font.name.c_str()), (Int)(pixels * 0.75f + 0.5f), ft.font.bold ? TRUE : FALSE));
			frames = (Int)(CLIENT_FRAMES * ft.timeOutSec);
			return;
		}
		if (ft.valid)
		{
			if (!ft.font.name.empty() && TheFontLibrary)
				string.setFont(TheFontLibrary->getFont(AsciiString(ft.font.name.c_str()),
				                                                   static_cast<Int>(ft.font.size),
				                                                   ft.font.bold ? TRUE : FALSE));
			frames = std::max(1, REAL_TO_INT(ft.timeOutSec * LOGICFRAMES_PER_SECOND));
		}
	}
}

//-------------------------------------------------------------------------------------------------
Real RA3InGameUI::floatingTextRise( Real perFrame ) const
{
	if (RA3TacticalUIData::tacticalUIDataOn())
	{
		const RA3TacticalUIData::FloatingTextDataSpec &ft = RA3TacticalUIData::floatingText();
		if (screenTextOn())		// (A8AB30: 30 without data)
			return (ft.valid ? ft.moveUpSpeed : 30.0f) / CLIENT_FRAMES;
		if (ft.valid && ft.moveUpSpeed > 0.0f)
			return std::max(1.0f, ft.moveUpSpeed / (Real)LOGICFRAMES_PER_SECOND);
	}
	return perFrame;
}

//-------------------------------------------------------------------------------------------------
/// (A81DC0, E1) whether the player at the screen is not to know of what happens to it: it is hidden from him and no ally's. Who only watches knows all
static Bool isKeptFromViewer( const Object *obj )
{
	const Player *viewer = rts::getObservedOrLocalPlayer();
	return viewer != nullptr && !viewer->isPlayerObserver() && RA3Visibility::hiddenFrom( obj, viewer ) && viewer->getRelationship( obj->getTeam() ) != ALLIES;
}

//-------------------------------------------------------------------------------------------------
/** (ABF1B0, ABEBC0, E1 + E2) in its owner's colour, the amount without its sign: money a power brings is told with the words of a loss too, as in the
	* original (no power of Red Alert 3's brings any) */
void RA3InGameUI::addPowerCashText( const Object *user, Int money, const Coord3D &at )
{
	const char *cashOld = CSE_LOGIC_ENV( "CSE_RA3_CASH_FLOATING_TEXT_OLD" );
	const Player *owner = user != nullptr ? user->getControllingPlayer() : nullptr;
	if (owner == nullptr || money == 0 || TheInGameUI == nullptr || TheGameText == nullptr || !Sage::isRedAlert3Family() || !screenTextOn() ||
		(cashOld != nullptr && cashOld[0] == '1') || isKeptFromViewer( user ))
		return;
	Coord3D rises = at;
	rises.z += user->getGeometryInfo().getMaxHeightAbovePosition();
	UnicodeString cash;
	cash.format( TheGameText->fetch( "GUI:LoseCash" ), money < 0 ? -money : money );
	TheInGameUI->addFloatingText( cash, &rises, owner->getPlayerColor() | GameMakeColor( 0, 0, 0, 230 ) );
}

//-------------------------------------------------------------------------------------------------
void RA3InGameUI::addCashFloatingText(const Object *whereObj, Int amount, const Player *cashOwner, CashPlace place, const Object *at)
{
	if (whereObj == nullptr || cashOwner == nullptr || amount <= 0 || !TheInGameUI || !TheGlobalData || !TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return;
	const char *cashOld = CSE_LOGIC_ENV("CSE_RA3_CASH_FLOATING_TEXT_OLD");
	if (cashOld != nullptr && cashOld[0] == '1')
		return;
	if (screenTextOn())
	{
		// (A81DC0, E1) not to a player from whom it is hidden, but an ally's; who only watches sees them all
		if (isKeptFromViewer(whereObj))
			return;
		const Object *over = at != nullptr ? at : whereObj;
		Coord3D rises = *over->getPosition();
		if (place == CASH_ABOUT)
		{
			rises.x += GameClientRandomValueReal(-10.0f, 10.0f);
			rises.y += GameClientRandomValueReal(-10.0f, 10.0f);
			rises.z += GameClientRandomValueReal(10.0f, 20.0f);
		}
		else
			rises.z += place == CASH_AT_TOP ? over->getGeometryInfo().getMaxHeightAbovePosition() : 10.0f;
		UnicodeString cash;		// (ABEB30)
		cash.format(TheGameText->fetch("GUI:AddCash"), amount);
		TheInGameUI->addFloatingText(cash, &rises, cashOwner->getPlayerColor() | GameMakeColor(0, 0, 0, 230));
		return;
	}
	// 0-CRC visibility guard (0x0086A630): show when local player is the earner, or when the object is visible to the observed/local player
	const Player *localP = rts::getObservedOrLocalPlayer();
	if (localP != nullptr && localP != cashOwner)
	{
		const Int pIdx = localP->getPlayerIndex();
		if (whereObj->getShroudedStatus(pIdx) > OBJECTSHROUD_PARTIAL_CLEAR)
			return;
		if (whereObj->testStatus(OBJECT_STATUS_STEALTHED) && !whereObj->testStatus(OBJECT_STATUS_DETECTED) &&
		    localP->getRelationship(whereObj->getTeam()) != ALLIES)
			return;
	}
	UnicodeString text;
	UnicodeString fmt = TheGameText ? TheGameText->fetch("GUI:AddCash") : UnicodeString::TheEmptyString;
	if (!fmt.isEmpty() && wcschr(fmt.str(), L'%') != nullptr)
		text.format(fmt.str(), amount);
	else
		text.format(L"+$%d", amount);
	Coord3D pos = *whereObj->getPosition();
	whereObj->getGeometryInfo().getCenterPosition(*whereObj->getPosition(), pos);
	pos.z = whereObj->getPosition()->z + whereObj->getGeometryInfo().getMaxHeightAbovePosition() + 10.0f;
	const Color rawCol = cashOwner->getPlayerColor();
	UnsignedByte r = 255, g = 220, b = 64, a = 230;
	GameGetColorComponents(rawCol, &r, &g, &b, &a);
	TheInGameUI->addFloatingText(text, &pos, GameMakeColor(r, g, b, 230));
}

//-------------------------------------------------------------------------------------------------
void RA3InGameUI::rankOf( const Player *player, UnsignedInt &rank, UnsignedInt &points ) const
{
	if (const RA3PlayerTechManager *manager = RA3Player::techManagerOf(player))
	{
		rank = static_cast<UnsignedInt>(manager->getRankLevel());
		points = static_cast<UnsignedInt>(manager->getRankPoints());
	}
}

//-------------------------------------------------------------------------------------------------
/// Its command bar is its own (hud/commandbar.lua). Zero Hour's fills windows that are not there, and read the UpgradeTemplate of a queue
/// entry that has a RA3UpgradeTemplate: a crash when a building at work on an upgrade was selected. CSE_RA3_CONTROL_BAR_OLD=1: updated as before
Bool RA3InGameUI::runsControlBar() const
{
	static const char *old = getenv( "CSE_RA3_CONTROL_BAR_OLD" );
	return old && old[0] == '1';
}

//-------------------------------------------------------------------------------------------------
/// (R6.3) the imported objects' command sets again
void RA3InGameUI::onControlBarMade()
{
	RA3Game::importCommands(true);
}

//-------------------------------------------------------------------------------------------------
void RA3InGameUI::beforeMouseMade()
{
	RA3Cursor::add();
}

/// CustomSageEngine (R10.1): its cursors
void RA3InGameUI::onMouseMade()
{
	RA3Game::importMouse();
}

/// CustomSageEngine (R6.8 (2)): its announcements, when its data is loaded
void RA3InGameUI::onEvaMade()
{
	RA3Game::importEva();
}

/// CustomSageEngine (R9.1) the local network's lobby and game setup (GameClient/RA3Lan.h)
void RA3InGameUI::onClientUpdate()
{
	const UnsignedInt time = timeGetTime();
	if (time - m_textTime >= 33)
	{
		m_textTime = time - m_textTime >= 66 ? time : m_textTime + 33;
		++m_textFrame;
	}
	RA3Lan::update();
	RA3OrderFeedback::update();
	RA3Scripts::updateRadarWaits();
	RA3Scripts::makeAskedSave();
	RA3SavedGames::loadAsked();
}

void RA3InGameUI::onOrderMessage( const GameMessage *msg )
{
	RA3OrderFeedback::onClientOrderMessage( msg );
}

//-------------------------------------------------------------------------------------------------
/// (Uprising) TheDrawableSelection's lock (+0x68): what a player selects (0x546B70), lets go (0x53D4D0) or clears (0x548A20)
Bool RA3InGameUI::selectionIsLocked() const
{
	return RA3Scripts::isSelectionLocked();
}

//-------------------------------------------------------------------------------------------------
/** (ABFD00 -> A82250, E2) always the same: one's own, others and what the scripts made a target (0xA2). Its question to the mode (D179A4) is answered by none, so
	* neither the forced attack nor a command adds anything. CSE_RA3_PICK_TYPES_OLD=1: they do */
Bool RA3InGameUI::pickTypes( UnsignedInt &types ) const
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_PICK_TYPES_OLD");
	if (!Sage::isRedAlert3Family() || (old != nullptr && old[0] == '1'))
		return FALSE;
	types = PICK_TYPE_SELECTABLE;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/// CustomSageEngine (multi-game 1.3.4): a Command & Conquer 3 squad's member is selected as its squad (whatever selects it)
const Drawable *RA3InGameUI::standIn( const Drawable *draw ) const
{
	return RA3HordeMemberUpdate::standIn( draw );
}

//-------------------------------------------------------------------------------------------------
/// (R10.14) a disguised unit of the local player's: its own, not the one it looks like
const ThingTemplate *RA3InGameUI::selectionTemplate( const Drawable *draw ) const
{
	const Object *obj = draw->getObject();
	return obj && obj->isLocallyControlled() && obj->isDisguised() ? obj->getTemplate() : nullptr;
}

//-------------------------------------------------------------------------------------------------
/// (multi-game 1.3.4) a Command & Conquer 3 squad's member is picked as its squad, each squad once (a click on a member, a
/// box around the formation: never a member alone)
InGameUIExtension::PickStep RA3InGameUI::beforePicked( Drawable *&draw, const std::list<Drawable *> &picked ) const
{
	Drawable *squad = RA3HordeMemberUpdate::standIn( draw );
	if (squad != draw)
	{
		if (draw->getFullyObscuredByShroud() || draw->isDrawableEffectivelyHidden())
			return PICKSTEP_REFUSED;
		if (std::find( picked.begin(), picked.end(), squad ) != picked.end())
			return PICKSTEP_LISTED;
		draw = squad;
	}
	else if (draw->getObject() && draw->getObject()->isKindOf( KINDOF_MOB_NEXUS ) &&
	         std::find( picked.begin(), picked.end(), draw ) != picked.end())
		return PICKSTEP_LISTED;
	return PICKSTEP_GO_ON;
}

//-------------------------------------------------------------------------------------------------
/// (R10.10) a building the fog shows (a neutral one, or one seen before: the logic gave it a ghost object and left it fogged) is
/// drawn itself, darkened by the fog, and can be picked. (R11.4) Unless the client has the picture the player last saw of it
/// (RA3GhostSnapshot, drawn and picked instead)
Bool RA3InGameUI::showsInFog( const Object *obj, Int playerIndex ) const
{
	if (!obj->hasGhostObject())
		return FALSE;
	const PartitionData *pd = obj->friend_getConstPartitionData();
	const GhostObject *ghost = pd ? pd->getGhostObject() : nullptr;
	return !ghost || !ghost->hasClientSnapshot( playerIndex );
}

//-------------------------------------------------------------------------------------------------
/// (B186D0 through B187A0, E1) another one of the last 10 seconds within 600 keeps it away, not one anywhere on the map.
/// CSE_RA3_RADAR_EVENT_MERGE_OLD=1: as before
Real RA3InGameUI::underAttackEventRange() const
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_RADAR_EVENT_MERGE_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !(old != nullptr && old[0] == '1') ? 600.0f : 0.0f;
}

//-------------------------------------------------------------------------------------------------
/// (ACA8D0, E1) a unit and a copy of one (CLONED) are not selected with each other. CSE_RA3_SELECT_CLONES_OLD=1: they are
Int RA3InGameUI::matchingKind( const Object *obj ) const
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_SELECT_CLONES_OLD");
	if (!RA3Pathfinder::ra3Rules4Game() || Sage::tiberiumGame() || (old != nullptr && old[0] == '1'))
		return 0;
	return RA3WeaponStatuses::isOn( obj, "CLONED" ) ? 1 : 0;
}

//-------------------------------------------------------------------------------------------------
/// (509BB0, E1) a sound is not begun below AudioSettings' MinVolumeBeforeFade, the player's sliders not counted. Its volume so far
/// away is the mixer's own (MilesAudioManager::getEffectiveVolume). CSE_RA3_SOUND_QUIET_OLD=1: it is begun
Bool RA3InGameUI::soundIsTooQuiet( const AudioEventRTS *event, Real distance ) const
{
	// Used only in CSE_RA3_AUDIO_ENGINE_OLD=1 rollback mode; default decoupled RA3AudioManager
	// runs native 0x509BB0 / 0x50EE40 perceptual gating directly without SoundManager.
	if (RA3AudioEngine::isActive())
		return FALSE;
	const char *old = CSE_LOGIC_ENV("CSE_RA3_SOUND_QUIET_OLD");
	if (!RA3Pathfinder::ra3Rules4Game() || Sage::tiberiumGame() || (old != nullptr && old[0] == '1'))
		return FALSE;
	const AudioEventInfo *info = event->getAudioEventInfo();
	const AudioSettings *settings = TheAudio->getAudioSettings();
	Real volume = event->getVolume() * event->getVolumeShift();
	const Real nearest = event->getEffectiveMinDistance();
	const Real farthest = event->getEffectiveMaxDistance();
	if (settings->m_use3DSoundRangeVolumeFade && farthest > nearest && distance > nearest)
		volume *= distance < farthest ? 1.0f - powf( (distance - nearest) / (farthest - nearest), settings->m_3DSoundRangeVolumeFadeExponent ) : 0.0f;
	if (volume < info->m_minVolume)
		volume = info->m_minVolume;
	return volume < RA3AudioSettings4::quietestSoundBegun();
}
