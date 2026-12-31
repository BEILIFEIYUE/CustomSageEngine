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

// FILE: OptionsMenu.cpp //////////////////////////////////////////////////////////////////////////
// Author: Colin Day, October 2001
// Description: options menu window callbacks
///////////////////////////////////////////////////////////////////////////////////////////////////

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "gamespy/ghttp/ghttp.h"

#include "Common/AudioAffect.h"
#include "Common/AudioSettings.h"
#include "Common/GameAudio.h"
#include "Common/GameEngine.h"
#include "Common/OptionPreferences.h"
#include "Common/GameLOD.h"
#include "Common/Recorder.h"
#include "Common/Registry.h"
#include "Common/version.h"

#include "GameClient/ClientInstance.h"
#include "GameClient/GameClient.h"
#include "GameClient/InGameUI.h"
#include "GameClient/LookAtXlat.h"
#include "GameClient/WindowLayout.h"
#include "GameClient/Gadget.h"
#include "GameClient/GadgetCheckBox.h"
#include "GameClient/GadgetStaticText.h"
#include "GameClient/GadgetTextEntry.h"
#include "GameClient/GadgetComboBox.h"
#include "GameClient/GadgetListBox.h"
#include "GameClient/GadgetPushButton.h"
#include "GameClient/GadgetRadioButton.h"
#include "GameClient/GadgetSlider.h"
#include "GameClient/HeaderTemplate.h"
#include "GameClient/Shell.h"
#include "GameClient/KeyDefs.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/Mouse.h"
#include "GameClient/GameText.h"
#include "GameClient/Display.h"
#include "GameClient/IMEManager.h"
#include "GameClient/ShellHooks.h"
#include "GameClient/GUICallbacks.h"
#include "GameClient/GlobalLanguage.h"
#include "GameNetwork/FirewallHelper.h"
#include "GameNetwork/IPEnumeration.h"
#include "GameNetwork/GameSpyOverlay.h"
#include "GameNetwork/GameSpy/PeerDefs.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/ScriptEngine.h"
#include "WWDownload/Registry.h"
#include "GameClient/MessageBox.h"

#include "WW3D2/ww3d.h"
#include "WW3D2/texturefilter.h"

// This is for non-RC builds only!!!
#define VERBOSE_VERSION L"Release"



static NameKeyType		comboBoxOnlineIPID	= NAMEKEY_INVALID;
static GameWindow *		comboBoxOnlineIP		= nullptr;

static NameKeyType		comboBoxLANIPID	= NAMEKEY_INVALID;
static GameWindow *		comboBoxLANIP		= nullptr;

static NameKeyType    comboBoxAntiAliasingID   = NAMEKEY_INVALID;
static GameWindow *   comboBoxAntiAliasing     = nullptr;

// CustomSageEngine: the anti-aliasing modes the combo box can offer, with their Options.ini
// "AntiAliasing" values (MSAA keeps the upstream sample-count values).  Modes the
// device cannot use are left out of the list.
struct AntiAliasingChoice
{
	const char *		value;
	const char *		label;
	const WideChar *	fallback;		// when the label is not in the string file
};
static const AntiAliasingChoice s_antiAliasingChoices[] =
{
	{ "0",    "GUI:AntiAliasing0",     L"Off" },
	{ "FXAA", "GUI:AntiAliasingFXAA",  L"FXAA" },
	{ "SMAA", "GUI:AntiAliasingSMAA",  L"SMAA" },
	{ "TAA",  "GUI:AntiAliasingTAA",   L"TAA" },
	{ "2",    "GUI:AntiAliasingMSAA2", L"MSAA 2x" },
	{ "4",    "GUI:AntiAliasingMSAA4", L"MSAA 4x" },
	{ "8",    "GUI:AntiAliasingMSAA8", L"MSAA 8x" },
};
static const Int s_antiAliasingChoiceCount = (Int)(sizeof(s_antiAliasingChoices) / sizeof(s_antiAliasingChoices[0]));
static Int s_antiAliasingEntryChoice[sizeof(s_antiAliasingChoices) / sizeof(s_antiAliasingChoices[0])];	// combo box entry -> choice
static Int s_antiAliasingEntryCount = 0;

// The choice an Options.ini value stands for (unknown values: off).
static Int findAntiAliasingChoice(const AsciiString& value)
{
	for (Int i = 0; i < s_antiAliasingChoiceCount; ++i)
	{
		if (value.compareNoCase(s_antiAliasingChoices[i].value) == 0)
			return i;
	}
	// MSAA as a sample count the upstream menu may have written (e.g. "16" or "3").
	Int samples = atoi(value.str());
	if (samples > 0)
	{
		samples = highestBit(samples);
		for (Int i = 0; i < s_antiAliasingChoiceCount; ++i)
		{
			if (atoi(s_antiAliasingChoices[i].value) == samples)
				return i;
		}
	}
	return 0;
}

static NameKeyType    comboBoxResolutionID      = NAMEKEY_INVALID;
static GameWindow *   comboBoxResolution       = nullptr;

static NameKeyType    comboBoxDetailID      = NAMEKEY_INVALID;
static GameWindow *   comboBoxDetail        = nullptr;

static NameKeyType		checkAlternateMouseID	= NAMEKEY_INVALID;
static GameWindow *		checkAlternateMouse		= nullptr;

static NameKeyType		checkRetaliationID	= NAMEKEY_INVALID;
static GameWindow *		checkRetaliation		= nullptr;

static NameKeyType		checkDoubleClickAttackMoveID	= NAMEKEY_INVALID;
static GameWindow *		checkDoubleClickAttackMove		= nullptr;

static NameKeyType		sliderScrollSpeedID	= NAMEKEY_INVALID;
static GameWindow *		sliderScrollSpeed		= nullptr;

static NameKeyType    checkLanguageFilterID = NAMEKEY_INVALID;
static GameWindow *   checkLanguageFilter   = nullptr;

static NameKeyType		checkUseCameraID		= NAMEKEY_INVALID;
static GameWindow *		checkUseCamera			= nullptr;

static NameKeyType		checkSaveCameraID		= NAMEKEY_INVALID;
static GameWindow *		checkSaveCamera			= nullptr;

static NameKeyType		checkDrawAnchorID		= NAMEKEY_INVALID;
static GameWindow *		checkDrawAnchor			= nullptr;

static NameKeyType		checkMoveAnchorID		= NAMEKEY_INVALID;
static GameWindow *		checkMoveAnchor			= nullptr;

static NameKeyType		buttonFirewallRefreshID	= NAMEKEY_INVALID;
static GameWindow *		buttonFirewallRefresh		= nullptr;
//
//static NameKeyType    checkAudioHardwareID = NAMEKEY_INVALID;
//static GameWindow *   checkAudioHardware   = nullptr;
//
//static NameKeyType    checkAudioSurroundID = NAMEKEY_INVALID;
//static GameWindow *   checkAudioSurround   = nullptr;
////volume controls
//
static NameKeyType    sliderMusicVolumeID = NAMEKEY_INVALID;
static GameWindow *   sliderMusicVolume   = nullptr;

static NameKeyType    sliderSFXVolumeID = NAMEKEY_INVALID;
static GameWindow *   sliderSFXVolume   = nullptr;

static NameKeyType    sliderVoiceVolumeID = NAMEKEY_INVALID;
static GameWindow *   sliderVoiceVolume   = nullptr;

static NameKeyType    sliderGammaID = NAMEKEY_INVALID;
static GameWindow *   sliderGamma = nullptr;

//Advanced Options Screen
static NameKeyType    WinAdvancedDisplayID      = NAMEKEY_INVALID;
static GameWindow *   WinAdvancedDisplay				= nullptr;

static NameKeyType    ButtonAdvancedAcceptID      = NAMEKEY_INVALID;
static GameWindow *   ButtonAdvancedAccept				= nullptr;

static NameKeyType    ButtonAdvancedCancelID      = NAMEKEY_INVALID;
static GameWindow *   ButtonAdvancedCancel				= nullptr;

static NameKeyType    sliderTextureResolutionID = NAMEKEY_INVALID;
static GameWindow *   sliderTextureResolution = nullptr;

static NameKeyType    sliderParticleCapID = NAMEKEY_INVALID;
static GameWindow *   sliderParticleCap = nullptr;

static NameKeyType    check3DShadowsID = NAMEKEY_INVALID;
static GameWindow *   check3DShadows   = nullptr;

static NameKeyType    check2DShadowsID = NAMEKEY_INVALID;
static GameWindow *   check2DShadows   = nullptr;

static NameKeyType    checkCloudShadowsID = NAMEKEY_INVALID;
static GameWindow *   checkCloudShadows   = nullptr;

static NameKeyType    checkGroundLightingID = NAMEKEY_INVALID;
static GameWindow *   checkGroundLighting   = nullptr;

static NameKeyType    checkSmoothWaterID = NAMEKEY_INVALID;
static GameWindow *   checkSmoothWater   = nullptr;

static NameKeyType    checkBuildingOcclusionID = NAMEKEY_INVALID;
static GameWindow *   checkBuildingOcclusion   = nullptr;

static NameKeyType    checkPropsID = NAMEKEY_INVALID;
static GameWindow *   checkProps   = nullptr;

static NameKeyType    checkExtraAnimationsID = NAMEKEY_INVALID;
static GameWindow *   checkExtraAnimations   = nullptr;

static NameKeyType    checkNoDynamicLodID = NAMEKEY_INVALID;
static GameWindow *   checkNoDynamicLod   = nullptr;

static NameKeyType    checkUnlockFpsID = NAMEKEY_INVALID;
static GameWindow *   checkUnlockFps   = nullptr;

static NameKeyType    checkHeatEffectsID = NAMEKEY_INVALID;
static GameWindow *   checkHeatEffects   = nullptr;

/*

static NameKeyType    radioHighID = NAMEKEY_INVALID;
static GameWindow *   radioHigh   = nullptr;
static NameKeyType    radioMediumID = NAMEKEY_INVALID;
static GameWindow *   radioMedium   = nullptr;
static NameKeyType    radioLowID = NAMEKEY_INVALID;
static GameWindow *   radioLow   = nullptr;

*/

DisplaySettings oldDispSettings, newDispSettings;
Bool dispChanged = FALSE;
extern Int timer;
extern void DoResolutionDialog();
static Bool ignoreSelected = FALSE;
WindowLayout *OptionsLayout = nullptr;

static OptionPreferences *pref = nullptr;

//-------------------------------------------------------------------------------------------------
// CustomSageEngine: the graphics panel -- anti-aliasing, render resolution, upscaler, frame generation and
// low latency.  The game's OptionsMenu.wnd has neither the controls nor the room for them (its
// anti-aliasing combo box is hidden), so the panel is made here: in the place of the advanced
// display options window, its controls copying the look of the menu's own (that window, the detail
// combo box and label, its accept / back buttons).  A button beside "Retaliation" opens it.  Like the
// advanced options, what is chosen in it takes effect with the menu's Accept.
//-------------------------------------------------------------------------------------------------
struct GraphicsChoice
{
	const char *		value;			// the Options.ini value
	const char *		label;			// string file label (or nullptr)
	const WideChar *	zh;				// when the label is not there: Chinese game
	const WideChar *	en;				// ... any other
};

static const GraphicsChoice s_renderScaleChoices[] =
{
	{ "native",      nullptr, L"\x539F\x751F (100%)",            L"Native (100%)" },
	{ "quality",     nullptr, L"\x54C1\x8CEA (67%)",             L"Quality (67%)" },
	{ "balanced",    nullptr, L"\x5E73\x8861 (58%)",             L"Balanced (58%)" },
	{ "performance", nullptr, L"\x6548\x80FD (50%)",             L"Performance (50%)" },
	{ "ultra",       nullptr, L"\x6975\x81F4\x6548\x80FD (33%)", L"Ultra Performance (33%)" },
};
static const GraphicsChoice s_upscalerChoices[] =
{
	{ "taau", nullptr, L"TAAU (\x5167\x5EFA)", L"TAAU (built in)" },
	{ "fsr",  nullptr, L"AMD FSR 3",           L"AMD FSR 3" },
	{ "dlss", nullptr, L"NVIDIA DLSS",         L"NVIDIA DLSS" },
};
static const GraphicsChoice s_frameGenerationChoices[] =
{
	{ "off",  "GUI:AntiAliasing0", L"\x95DC", L"Off" },
	{ "fsr",  nullptr, L"AMD FSR 3",   L"AMD FSR 3" },
	{ "dlss", nullptr, L"NVIDIA DLSS", L"NVIDIA DLSS" },
};
static const GraphicsChoice s_lowLatencyChoices[] =
{
	{ "off",   "GUI:AntiAliasing0", L"\x95DC", L"Off" },
	{ "on",    nullptr, L"\x958B",                L"On" },
	{ "boost", nullptr, L"\x958B + \x52A0\x901F", L"On + Boost" },
};

// One combo box of the panel: its Options.ini name, the choices, the choice of each entry.
struct GraphicsSetting
{
	const char *				name;
	const GraphicsChoice *	choices;
	Int									choiceCount;
	const char *				defaultValue;
	GameWindow *				combo;
	Int									entryChoice[8];
	Int									entryCount;
};
static GraphicsSetting s_graphicsSettings[] =
{
	{ "RenderScale",     s_renderScaleChoices,     5, "native", nullptr, {}, 0 },
	{ "Upscaler",        s_upscalerChoices,        3, "taau",   nullptr, {}, 0 },
	{ "FrameGeneration", s_frameGenerationChoices, 3, "off",    nullptr, {}, 0 },
	{ "LowLatency",      s_lowLatencyChoices,      3, "off",    nullptr, {}, 0 },
};
static const Int s_graphicsSettingCount = (Int)(sizeof(s_graphicsSettings) / sizeof(s_graphicsSettings[0]));

static GameWindow *	s_graphicsPanel = nullptr;
static GameWindow *	s_graphicsAntiAliasing = nullptr;	// the panel's anti-aliasing combo box
static GameWindow *	s_graphicsOpenButton = nullptr;
static Int					s_graphicsAntiAliasingEntryChoice[sizeof(s_antiAliasingChoices) / sizeof(s_antiAliasingChoices[0])];
static Int					s_graphicsAntiAliasingEntryCount = 0;
static NameKeyType	s_graphicsOpenID = NAMEKEY_INVALID;
static NameKeyType	s_graphicsAcceptID = NAMEKEY_INVALID;
static NameKeyType	s_graphicsBackID = NAMEKEY_INVALID;

// The game's own text is Chinese: the panel's text too (else English).
static Bool graphicsTextIsChinese()
{
	const UnicodeString text = TheGameText->fetch("GUI:Accept");
	for (Int i = 0; i < text.getLength(); ++i)
	{
		if (text.getCharAt(i) >= 0x2E80)
			return TRUE;
	}
	return FALSE;
}

static UnicodeString graphicsText(const char *label, const WideChar *zh, const WideChar *en)
{
	if (label)
	{
		Bool exists = FALSE;
		UnicodeString text = TheGameText->fetch(label, &exists);
		if (exists)
			return text;
	}
	return UnicodeString(graphicsTextIsChinese() ? zh : en);
}

// The look (images, colours, font) of one window onto another.
static void copyWindowLook(GameWindow *to, GameWindow *from)
{
	if (!to || !from)
		return;
	WinInstanceData *d = to->winGetInstanceData();
	WinInstanceData *s = from->winGetInstanceData();
	for (Int i = 0; i < MAX_DRAW_DATA; ++i)
	{
		d->m_enabledDrawData[i] = s->m_enabledDrawData[i];
		d->m_disabledDrawData[i] = s->m_disabledDrawData[i];
		d->m_hiliteDrawData[i] = s->m_hiliteDrawData[i];
	}
	d->m_imageOffset = s->m_imageOffset;
	to->winSetFont(from->winGetFont());
	to->winSetEnabledTextColors(s->m_enabledText.color, s->m_enabledText.borderColor);
	to->winSetDisabledTextColors(s->m_disabledText.color, s->m_disabledText.borderColor);
	to->winSetHiliteTextColors(s->m_hiliteText.color, s->m_hiliteText.borderColor);
	to->winSetIMECompositeTextColors(s->m_imeCompositeText.color, s->m_imeCompositeText.borderColor);
}

// The window's status bits to copy: its look, not whether it is hidden.
static UnsignedInt graphicsStatus(GameWindow *look)
{
	return (look->winGetStatus() & ~(WIN_STATUS_HIDDEN | WIN_STATUS_ACTIVE)) | WIN_STATUS_ENABLED;
}

static WinInstanceData graphicsInstance(GameWindow *look)
{
	WinInstanceData inst;
	inst.init();
	inst.m_style = look->winGetStyle();
	inst.m_status = graphicsStatus(look);
	inst.m_font = look->winGetFont();
	return inst;
}

static GameWindow *makeGraphicsLabel(GameWindow *parent, GameWindow *look, Int x, Int y, Int w, Int h,
	const UnicodeString &text, Bool centered)
{
	if (!look)
		return nullptr;
	WinInstanceData inst = graphicsInstance(look);
	inst.m_style = GWS_STATIC_TEXT;
	TextData data;
	memset(&data, 0, sizeof(data));
	data.centered = centered;
	data.centeredVertically = TRUE;
	GameWindow *label = TheWindowManager->gogoGadgetStaticText(parent, graphicsStatus(look), x, y, w, h,
		&inst, &data, look->winGetFont(), FALSE);
	if (label)
	{
		copyWindowLook(label, look);
		GadgetStaticTextSetText(label, text);
	}
	return label;
}

static GameWindow *makeGraphicsButton(GameWindow *parent, GameWindow *look, Int x, Int y, Int w, Int h,
	const UnicodeString &text, NameKeyType id)
{
	if (!look)
		return nullptr;
	WinInstanceData inst = graphicsInstance(look);
	GameWindow *button = TheWindowManager->gogoGadgetPushButton(parent, graphicsStatus(look), x, y, w, h,
		&inst, look->winGetFont(), FALSE);
	if (button)
	{
		copyWindowLook(button, look);
		GadgetButtonSetText(button, text);
		button->winSetWindowId(id);
	}
	return button;
}

static GameWindow *makeGraphicsCombo(GameWindow *parent, GameWindow *look, Int x, Int y, Int w, Int h, NameKeyType id)
{
	if (!look)
		return nullptr;
	const ComboBoxData *lookData = (const ComboBoxData *)look->winGetUserData();
	// As the window script loader makes one (GameWindowManagerScript.cpp).
	ComboBoxData data;
	memset(&data, 0, sizeof(data));
	data.isEditable = FALSE;
	data.maxDisplay = lookData ? lookData->maxDisplay : 5;
	data.maxChars = lookData ? lookData->maxChars : 16;
	data.entryData = NEW EntryData;
	memset(data.entryData, 0, sizeof(EntryData));
	data.entryData->maxTextLen = data.maxChars;
	data.listboxData = NEW ListboxData;
	memset(data.listboxData, 0, sizeof(ListboxData));
	data.listboxData->listLength = 10;
	data.listboxData->scrollBar = 1;
	data.listboxData->forceSelect = 1;
	data.listboxData->columns = 1;
	WinInstanceData inst = graphicsInstance(look);
	GameWindow *combo = TheWindowManager->gogoGadgetComboBox(parent, graphicsStatus(look), x, y, w, h,
		&inst, &data, look->winGetFont(), FALSE);
	if (!combo)
		return nullptr;
	combo->winSetWindowId(id);
	copyWindowLook(combo, look);
	copyWindowLook(GadgetComboBoxGetDropDownButton(combo), GadgetComboBoxGetDropDownButton(look));
	copyWindowLook(GadgetComboBoxGetEditBox(combo), GadgetComboBoxGetEditBox(look));
	GameWindow *list = GadgetComboBoxGetListBox(combo);
	GameWindow *lookList = GadgetComboBoxGetListBox(look);
	copyWindowLook(list, lookList);
	if (list && lookList)
	{
		copyWindowLook(GadgetListBoxGetUpButton(list), GadgetListBoxGetUpButton(lookList));
		copyWindowLook(GadgetListBoxGetDownButton(list), GadgetListBoxGetDownButton(lookList));
		GameWindow *slider = GadgetListBoxGetSlider(list);
		GameWindow *lookSlider = GadgetListBoxGetSlider(lookList);
		copyWindowLook(slider, lookSlider);
		if (slider && lookSlider)
			copyWindowLook(slider->winGetChild(), lookSlider->winGetChild());
	}
	return combo;
}

// The value chosen at start-up: the command line's, else Options.ini's.
static AsciiString graphicsCurrentValue(const GraphicsSetting &setting)
{
	AsciiString value;
	const AsciiString name(setting.name);
	if (name == "RenderScale") value = TheGlobalData->m_renderScale;
	else if (name == "Upscaler") value = TheGlobalData->m_upscaler;
	else if (name == "FrameGeneration") value = TheGlobalData->m_frameGeneration;
	else if (name == "LowLatency") value = TheGlobalData->m_lowLatency;
	if (value.isEmpty() && pref)
		value = (*pref)[setting.name];
	if (value.isEmpty())
		value = setting.defaultValue;
	return value;
}

static Int findGraphicsChoice(const GraphicsSetting &setting, const AsciiString &value)
{
	for (Int i = 0; i < setting.choiceCount; ++i)
	{
		if (value.compareNoCase(setting.choices[i].value) == 0)
			return i;
	}
	if (AsciiString(setting.name) == "RenderScale")
	{
		// A number: the nearest level.
		static const Real kScales[] = { 1.0f, 0.67f, 0.58f, 0.5f, 0.33f };
		const Real scale = (Real)atof(value.str());
		Int best = 0;
		for (Int i = 1; i < 5; ++i)
		{
			if (fabs(kScales[i] - scale) < fabs(kScales[best] - scale))
				best = i;
		}
		return scale > 0.0f ? best : 0;
	}
	if (AsciiString(setting.name) == "LowLatency" && value == "1")
		return 1;
	return 0;
}

// The entries of the panel's combo boxes, the current choices selected.
static void fillGraphicsPanel()
{
	if (!s_graphicsPanel)
		return;
	const Color color = GameMakeColor(255, 255, 255, 255);
	const UnicodeString afterRestart = graphicsText(nullptr, L" (\x9700\x91CD\x65B0\x555F\x52D5)", L" (after restart)");

	if (s_graphicsAntiAliasing)
	{
		AsciiString current = TheGlobalData->m_antiAliasing.isEmpty() && pref ? (*pref)["AntiAliasing"] : TheGlobalData->m_antiAliasing;
		const Int selected = findAntiAliasingChoice(current);
		GadgetComboBoxReset(s_graphicsAntiAliasing);
		s_graphicsAntiAliasingEntryCount = 0;
		Int pos = 0;
		for (Int i = 0; i < s_antiAliasingChoiceCount; ++i)
		{
			const AntiAliasingChoice &choice = s_antiAliasingChoices[i];
			if (i != 0 && !(TheDisplay && TheDisplay->isAntiAliasingAvailable(choice.value)))
				continue;
			GadgetComboBoxAddEntry(s_graphicsAntiAliasing, TheGameText->FETCH_OR_SUBSTITUTE(choice.label, choice.fallback), color);
			if (i == selected)
				pos = s_graphicsAntiAliasingEntryCount;
			s_graphicsAntiAliasingEntryChoice[s_graphicsAntiAliasingEntryCount++] = i;
		}
		GadgetComboBoxSetSelectedPos(s_graphicsAntiAliasing, pos);
	}

	for (Int s = 0; s < s_graphicsSettingCount; ++s)
	{
		GraphicsSetting &setting = s_graphicsSettings[s];
		if (!setting.combo)
			continue;
		const Int selected = findGraphicsChoice(setting, graphicsCurrentValue(setting));
		GadgetComboBoxReset(setting.combo);
		setting.entryCount = 0;
		Int pos = 0;
		for (Int i = 0; i < setting.choiceCount; ++i)
		{
			const GraphicsChoice &choice = setting.choices[i];
			const Int state = TheDisplay ? TheDisplay->getRenderOptionState(setting.name, choice.value) : Display::RENDER_OPTION_UNAVAILABLE;
			if (i != 0 && state == Display::RENDER_OPTION_UNAVAILABLE)
				continue;
			UnicodeString text = graphicsText(choice.label, choice.zh, choice.en);
			if (state == Display::RENDER_OPTION_AFTER_RESTART)
				text.concat(afterRestart);
			GadgetComboBoxAddEntry(setting.combo, text, color);
			if (i == selected)
				pos = setting.entryCount;
			setting.entryChoice[setting.entryCount++] = i;
		}
		GadgetComboBoxSetSelectedPos(setting.combo, pos);
	}
}

// Made when the options menu opens (its windows go with the menu's layout).
static void createGraphicsPanel()
{
	s_graphicsPanel = nullptr;
	s_graphicsAntiAliasing = nullptr;
	s_graphicsOpenButton = nullptr;
	for (Int s = 0; s < s_graphicsSettingCount; ++s)
		s_graphicsSettings[s].combo = nullptr;
	s_graphicsOpenID = NAMEKEY("OptionsMenu.wnd:ButtonCustomSageEngineGraphics");
	s_graphicsAcceptID = NAMEKEY("OptionsMenu.wnd:ButtonCustomSageEngineGraphicsAccept");
	s_graphicsBackID = NAMEKEY("OptionsMenu.wnd:ButtonCustomSageEngineGraphicsBack");

	GameWindow *labelLook = TheWindowManager->winGetWindowFromId(nullptr, NAMEKEY("OptionsMenu.wnd:DetailLabel"));
	GameWindow *buttonLook = TheWindowManager->winGetWindowFromId(nullptr, NAMEKEY("OptionsMenu.wnd:ButtonDefaults"));
	GameWindow *lineLook = TheWindowManager->winGetWindowFromId(nullptr, NAMEKEY("OptionsMenu.wnd:AdvanceOptionsLine"));
	GameWindow *retaliation = checkRetaliation;
	GameWindow *doubleClick = checkDoubleClickAttackMove;
	if (!WinAdvancedDisplay || !WinAdvancedDisplay->winGetParent() || !comboBoxDetail || !labelLook ||
		!ButtonAdvancedAccept || !ButtonAdvancedCancel || !buttonLook || !retaliation || !doubleClick ||
		retaliation->winGetParent() != doubleClick->winGetParent())
	{
		DEBUG_LOG(("OptionsMenu: the graphics panel's model windows are missing; no panel"));
		return;
	}

	// The panel: where the advanced display options window is, with its look.
	Int px, py, pw, ph;
	WinAdvancedDisplay->winGetPosition(&px, &py);
	WinAdvancedDisplay->winGetSize(&pw, &ph);
	WinInstanceData inst = graphicsInstance(WinAdvancedDisplay);
	s_graphicsPanel = TheWindowManager->winCreate(WinAdvancedDisplay->winGetParent(), graphicsStatus(WinAdvancedDisplay),
		px, py, pw, ph, WinAdvancedDisplay->winGetSystemFunc(), &inst);
	if (!s_graphicsPanel)
		return;
	s_graphicsPanel->winSetDrawFunc(WinAdvancedDisplay->winGetDrawFunc());
	s_graphicsPanel->winSetInputFunc(WinAdvancedDisplay->winGetInputFunc());
	copyWindowLook(s_graphicsPanel, WinAdvancedDisplay);

	// Positions in the window file's units (the advanced window is 485 x 492 there).
	const Real sx = (Real)pw / 485.0f, sy = (Real)ph / 492.0f;
	#define GX(v) REAL_TO_INT((v) * sx)
	#define GY(v) REAL_TO_INT((v) * sy)
	Int lookW, rowH, buttonW, buttonH;
	comboBoxDetail->winGetSize(&lookW, &rowH);
	ButtonAdvancedAccept->winGetSize(&buttonW, &buttonH);

	// Children are drawn and clicked last-made first: the bottom first, so a list
	// that drops down covers the rows below it.
	makeGraphicsButton(s_graphicsPanel, ButtonAdvancedCancel, GX(315), GY(453), buttonW, buttonH,
		ButtonAdvancedCancel->winGetText(), s_graphicsBackID);
	makeGraphicsButton(s_graphicsPanel, ButtonAdvancedAccept, GX(144), GY(453), buttonW, buttonH,
		ButtonAdvancedAccept->winGetText(), s_graphicsAcceptID);
	makeGraphicsLabel(s_graphicsPanel, labelLook, GX(24), GY(302), GX(440), rowH,
		graphicsText(nullptr, L"\x6A19\x6709\x300C\x9700\x91CD\x65B0\x555F\x52D5\x300D\x7684\x9078\x9805\xFF0C\x91CD\x65B0\x555F\x52D5\x904A\x6232\x5F8C\x624D\x80FD\x4F7F\x7528\x3002",
			L"Choices marked \"after restart\" can be used once the game is started again."), FALSE);
	makeGraphicsLabel(s_graphicsPanel, labelLook, GX(24), GY(274), GX(440), rowH,
		graphicsText(nullptr, L"\x6E32\x67D3\x89E3\x6790\x5EA6\x3001\x8D85\x89E3\x6790\x5EA6\x3001\x756B\x683C\x751F\x6210\x50C5\x5728\x6297\x92F8\x9F52\x70BA TAA \x6642\x751F\x6548\x3002",
			L"Render resolution, upscaler and frame generation work with TAA."), FALSE);

	struct Row { const char *label; const WideChar *zh; const WideChar *en; GameWindow **combo; const char *id; };
	UnicodeString lowLatencyLabel = graphicsText(nullptr, L"\x4F4E\x5EF6\x9072", L"Low latency");
	const AsciiString technique = TheDisplay ? TheDisplay->getRenderOptionNote("LowLatency") : AsciiString::TheEmptyString;
	if (technique.isNotEmpty())
	{
		UnicodeString t;
		t.translate(technique);
		lowLatencyLabel.concat(L" (");
		lowLatencyLabel.concat(t);
		lowLatencyLabel.concat(L")");
	}
	const Row rows[] =
	{
		{ "GUI:AntiAliasing", L"\x6297\x92F8\x9F52", L"Anti-aliasing", &s_graphicsAntiAliasing, "OptionsMenu.wnd:ComboBoxCustomSageEngineAntiAliasing" },
		{ nullptr, L"\x6E32\x67D3\x89E3\x6790\x5EA6", L"Render resolution", &s_graphicsSettings[0].combo, "OptionsMenu.wnd:ComboBoxCustomSageEngineRenderScale" },
		{ nullptr, L"\x8D85\x89E3\x6790\x5EA6", L"Upscaler", &s_graphicsSettings[1].combo, "OptionsMenu.wnd:ComboBoxCustomSageEngineUpscaler" },
		{ nullptr, L"\x756B\x683C\x751F\x6210", L"Frame generation", &s_graphicsSettings[2].combo, "OptionsMenu.wnd:ComboBoxCustomSageEngineFrameGeneration" },
		{ nullptr, nullptr, nullptr, &s_graphicsSettings[3].combo, "OptionsMenu.wnd:ComboBoxCustomSageEngineLowLatency" },
	};
	const Int rowCount = (Int)(sizeof(rows) / sizeof(rows[0]));
	for (Int r = rowCount - 1; r >= 0; --r)
	{
		const Int y = GY(56 + 40 * r);
		*rows[r].combo = makeGraphicsCombo(s_graphicsPanel, comboBoxDetail, GX(220), y, GX(240), rowH, NAMEKEY(rows[r].id));
		makeGraphicsLabel(s_graphicsPanel, labelLook, GX(24), y, GX(190), rowH,
			rows[r].zh ? graphicsText(rows[r].label, rows[r].zh, rows[r].en) : lowLatencyLabel, FALSE);
	}

	// The title and the line under it, as in the advanced options window.
	GameWindow *titleLook = nullptr;
	for (GameWindow *child = WinAdvancedDisplay->winGetChild(); child; child = child->winGetNext())
	{
		Int cx, cy, ty;
		if (!BitIsSet(child->winGetStyle(), GWS_STATIC_TEXT))
			continue;
		child->winGetPosition(&cx, &cy);
		if (titleLook)
			titleLook->winGetPosition(&cx, &ty);
		if (!titleLook || cy < ty)
			titleLook = child;
	}
	if (lineLook)
	{
		Int lw, lh;
		lineLook->winGetSize(&lw, &lh);
		WinInstanceData lineInst = graphicsInstance(lineLook);
		GameWindow *line = TheWindowManager->winCreate(s_graphicsPanel, graphicsStatus(lineLook), 0, GY(37), pw, lh, nullptr, &lineInst);
		if (line)
		{
			line->winSetDrawFunc(lineLook->winGetDrawFunc());
			copyWindowLook(line, lineLook);
		}
	}
	makeGraphicsLabel(s_graphicsPanel, titleLook ? titleLook : labelLook, GX(11), GY(6), GX(414), GY(28),
		graphicsText(nullptr, L"\x756B\x9762\x589E\x5F37", L"Graphics"), FALSE);
	#undef GX
	#undef GY

	// The button that opens it: beside "Retaliation", under "Double click attack move".
	Int bx, by, bw, bh, unused;
	doubleClick->winGetPosition(&bx, &unused);
	doubleClick->winGetSize(&bw, &unused);
	retaliation->winGetPosition(&unused, &by);
	retaliation->winGetSize(&unused, &bh);
	s_graphicsOpenButton = makeGraphicsButton(retaliation->winGetParent(), buttonLook, bx, by, bw, bh,
		graphicsText(nullptr, L"\x756B\x9762\x589E\x5F37...", L"Graphics..."), s_graphicsOpenID);

	s_graphicsPanel->winHide(TRUE);
	fillGraphicsPanel();
}

static void showGraphicsPanel()
{
	if (s_graphicsPanel)
		s_graphicsPanel->winHide(FALSE);
}

static void acceptGraphicsPanel()
{
	if (s_graphicsPanel)
		s_graphicsPanel->winHide(TRUE);
}

static void cancelGraphicsPanel()
{
	if (!s_graphicsPanel)
		return;
	fillGraphicsPanel();		// back to the current choices
	s_graphicsPanel->winHide(TRUE);
}

// The menu's Accept: the panel's choices into Options.ini and into effect (from the next frame).
static void saveGraphicsPanel()
{
	for (Int s = 0; s < s_graphicsSettingCount; ++s)
	{
		GraphicsSetting &setting = s_graphicsSettings[s];
		if (!setting.combo)
			continue;
		Int index = -1;
		GadgetComboBoxGetSelectedPos(setting.combo, &index);
		if (index < 0 || index >= setting.entryCount)
			continue;
		const char *value = setting.choices[setting.entryChoice[index]].value;
		(*pref)[setting.name] = value;
		const AsciiString name(setting.name);
		if (name == "RenderScale") TheWritableGlobalData->m_renderScale = value;		// (over the command line from now on)
		else if (name == "Upscaler") TheWritableGlobalData->m_upscaler = value;
		else if (name == "FrameGeneration") TheWritableGlobalData->m_frameGeneration = value;
		else if (name == "LowLatency") TheWritableGlobalData->m_lowLatency = value;
		if (TheDisplay)
			TheDisplay->setRenderOption(setting.name, value);
	}
}

static void setDefaults()
{
	constexpr const Bool ModifyDisplaySettings = FALSE;

	//-------------------------------------------------------------------------------------------------
	// provider type
//	GadgetCheckBoxSetChecked(checkAudioHardware, FALSE);

	//-------------------------------------------------------------------------------------------------
	// speaker type
//	GadgetCheckBoxSetChecked(checkAudioSurround, FALSE);

	//-------------------------------------------------------------------------------------------------
	// language filter
	GadgetCheckBoxSetChecked( checkLanguageFilter, TRUE );

	if constexpr (ModifyDisplaySettings)
	{
	//-------------------------------------------------------------------------------------------------
	// LOD
	if ((TheGameLogic->isInGame() == FALSE) || (TheGameLogic->isInShellGame() == TRUE))
	{
		GadgetComboBoxSetSelectedPos(comboBoxDetail, (Int)TheGameLODManager->getRecommendedStaticLODLevel());
	}

	//-------------------------------------------------------------------------------------------------
	// Resolution
	//Find index of 800x600 mode.
	if ((TheGameLogic->isInGame() == FALSE || TheGameLogic->isInShellGame() == TRUE) && !TheGameSpyInfo) {
		Int numResolutions = TheDisplay->getDisplayModeCount();
		Int defaultResIndex=0;
		for( Int i = 0; i < numResolutions; ++i )
		{	Int xres,yres,bitDepth;
			TheDisplay->getDisplayModeDescription(i,&xres,&yres,&bitDepth);
			if (xres == DEFAULT_DISPLAY_WIDTH && yres == DEFAULT_DISPLAY_HEIGHT)	//keep track of default mode in case we need it.
			{	defaultResIndex=i;
				break;
			}
		}
		GadgetComboBoxSetSelectedPos( comboBoxResolution, defaultResIndex );	//should be 800x600 (our lowest supported mode)
	}
	}

	//-------------------------------------------------------------------------------------------------
	// Mouse Mode
	GadgetCheckBoxSetChecked(checkAlternateMouse, FALSE);
	GadgetCheckBoxSetChecked(checkRetaliation, TRUE );
	GadgetCheckBoxSetChecked( checkDoubleClickAttackMove, FALSE );

	//-------------------------------------------------------------------------------------------------
//	// scroll speed val
	Int scrollPos = (Int)(TheGlobalData->m_keyboardDefaultScrollFactor*100.0f);
	GadgetSliderSetPosition( sliderScrollSpeed, scrollPos );


	Int valMin, valMax;

	//-------------------------------------------------------------------------------------------------
	// slider music volume
	GadgetSliderGetMinMax(sliderMusicVolume,&valMin, &valMax);
	GadgetSliderSetPosition(sliderMusicVolume,REAL_TO_INT(TheAudio->getAudioSettings()->m_defaultMusicVolume * 100.0f));

	//-------------------------------------------------------------------------------------------------
	// slider SFX volume
	GadgetSliderGetMinMax(sliderSFXVolume,&valMin, &valMax);
	Real maxVolume = MAX( TheAudio->getAudioSettings()->m_defaultSoundVolume, TheAudio->getAudioSettings()->m_default3DSoundVolume );
	GadgetSliderSetPosition( sliderSFXVolume, REAL_TO_INT( maxVolume * 100.0f ) );

	//-------------------------------------------------------------------------------------------------
	// slider Voice volume
	GadgetSliderGetMinMax(sliderVoiceVolume,&valMin, &valMax);
	GadgetSliderSetPosition(sliderVoiceVolume, REAL_TO_INT(TheAudio->getAudioSettings()->m_defaultSpeechVolume * 100.0f));

	//-------------------------------------------------------------------------------------------------
 	// slider Gamma
 	GadgetSliderGetMinMax(sliderGamma,&valMin, &valMax);
 	GadgetSliderSetPosition(sliderGamma, ((valMax - valMin) / 2 + valMin));

	if constexpr (ModifyDisplaySettings)
	{
	if ((TheGameLogic->isInGame() == FALSE) || (TheGameLogic->isInShellGame() == TRUE))
	{
		//-------------------------------------------------------------------------------------------------
		// Texture resolution slider
		//
		Int	txtFact=TheGameLODManager->getRecommendedTextureReduction();

		GadgetSliderSetPosition( sliderTextureResolution, 2-txtFact);

		//-------------------------------------------------------------------------------------------------
 		// 3D Shadows checkbox
		//
		GadgetCheckBoxSetChecked( check3DShadows, TheGlobalData->m_useShadowVolumes);

		//-------------------------------------------------------------------------------------------------
 		// 2D Shadows checkbox
		//
		GadgetCheckBoxSetChecked( check2DShadows, TheGlobalData->m_useShadowDecals);

		//-------------------------------------------------------------------------------------------------
 		// Cloud Shadows checkbox
		//
		GadgetCheckBoxSetChecked( checkCloudShadows, TheGlobalData->m_useCloudMap);

		//-------------------------------------------------------------------------------------------------
 		// Ground Lighting (lightmap) checkbox
		//
		GadgetCheckBoxSetChecked( checkGroundLighting, TheGlobalData->m_useLightMap);

		//-------------------------------------------------------------------------------------------------
 		// Smooth Water Border checkbox
		//
		GadgetCheckBoxSetChecked( checkSmoothWater, TheGlobalData->m_showSoftWaterEdge);

		//-------------------------------------------------------------------------------------------------
 		// Extra Animations (tree sway and buildups) checkbox
		//
		GadgetCheckBoxSetChecked( checkExtraAnimations, !TheGlobalData->m_useDrawModuleLOD);

		//-------------------------------------------------------------------------------------------------
 		// DisableDynamicLOD
		//
		GadgetCheckBoxSetChecked( checkNoDynamicLod, !TheGlobalData->m_enableDynamicLOD);

		//-------------------------------------------------------------------------------------------------
 		// Disable FPS Limit
		//
		GadgetCheckBoxSetChecked( checkUnlockFps, !TheGlobalData->m_useFpsLimit);

		//-------------------------------------------------------------------------------------------------
 		// Heat Effects
		//
		GadgetCheckBoxSetChecked( checkHeatEffects, TheGlobalData->m_useHeatEffects);

		//-------------------------------------------------------------------------------------------------
 		// Building Occlusion checkbox
		//
		GadgetCheckBoxSetChecked( checkBuildingOcclusion, TheGlobalData->m_enableBehindBuildingMarkers);

		//-------------------------------------------------------------------------------------------------
 		// Particle Cap slider
		//
		GadgetSliderSetPosition( sliderParticleCap, TheGlobalData->m_maxParticleCount);

		//-------------------------------------------------------------------------------------------------
 		// Trees and Shrubs
		//
		GadgetCheckBoxSetChecked( checkProps, TheGlobalData->m_useTrees);
	}
	}
}

static void saveOptions()
{
	Int index;
	Int val;
	//-------------------------------------------------------------------------------------------------
//	// provider type
//	Bool isChecked = GadgetCheckBoxIsChecked(checkAudioHardware);
//	TheAudio->setHardwareAccelerated(isChecked);
//	(*pref)["3DAudioProvider"] = TheAudio->getProviderName(TheAudio->getSelectedProvider());
//
	//-------------------------------------------------------------------------------------------------
//	// speaker type
	//	isChecked = GadgetCheckBoxIsChecked(checkAudioSurround);
	//	TheAudio->setSpeakerSurround(isChecked);
	//	(*pref)["SpeakerType"] = TheAudio->translateUnsignedIntToSpeakerType(TheAudio->getSpeakerType());
	//
	//-------------------------------------------------------------------------------------------------
	// language filter
	if( GadgetCheckBoxIsChecked( checkLanguageFilter ) )
	{
			//GadgetCheckBoxSetChecked( checkLanguageFilter, true);
			TheWritableGlobalData->m_languageFilterPref = true;
			(*pref)["LanguageFilter"] = "true";
	}
	else
	{
			//GadgetCheckBoxSetChecked( checkLanguageFilter, false);
			TheWritableGlobalData->m_languageFilterPref = false;
			(*pref)["LanguageFilter"] = "false";
	}


	//-------------------------------------------------------------------------------------------------
	// Custom game detail settings.
	GadgetComboBoxGetSelectedPos( comboBoxDetail, &index );
	if (index == STATIC_GAME_LOD_CUSTOM)
	{
 		//-------------------------------------------------------------------------------------------------
 		// Texture resolution slider
		{
		 		val = 2 - GadgetSliderGetPosition(sliderTextureResolution);

				AsciiString prefString;
				prefString.format("%d",val);
				(*pref)["TextureReduction"] = prefString;

				TheWritableGlobalData->m_textureReductionFactor = val;
				TheGameClient->setTextureLOD(val);
		}

		TheWritableGlobalData->m_useShadowVolumes = GadgetCheckBoxIsChecked( check3DShadows );
		(*pref)["UseShadowVolumes"] = TheWritableGlobalData->m_useShadowVolumes ? "yes" : "no";

		TheWritableGlobalData->m_useShadowDecals = GadgetCheckBoxIsChecked( check2DShadows );
		(*pref)["UseShadowDecals"] = TheWritableGlobalData->m_useShadowDecals ? "yes" : "no";

		TheWritableGlobalData->m_useCloudMap = GadgetCheckBoxIsChecked( checkCloudShadows );
		(*pref)["UseCloudMap"] = TheGlobalData->m_useCloudMap ? "yes" : "no";

		TheWritableGlobalData->m_useLightMap = GadgetCheckBoxIsChecked( checkGroundLighting );
		(*pref)["UseLightMap"] = TheGlobalData->m_useLightMap ? "yes" : "no";

		TheWritableGlobalData->m_showSoftWaterEdge = GadgetCheckBoxIsChecked( checkSmoothWater );
		(*pref)["ShowSoftWaterEdge"] = TheGlobalData->m_showSoftWaterEdge ? "yes" : "no";

		TheWritableGlobalData->m_useDrawModuleLOD = !GadgetCheckBoxIsChecked( checkExtraAnimations );
		TheWritableGlobalData->m_useTreeSway = !TheWritableGlobalData->m_useDrawModuleLOD;	//borrow same setting.
		(*pref)["ExtraAnimations"] = TheGlobalData->m_useDrawModuleLOD ? "no" : "yes";

		TheWritableGlobalData->m_enableDynamicLOD = !GadgetCheckBoxIsChecked( checkNoDynamicLod );
		(*pref)["DynamicLOD"] = TheGlobalData->m_enableDynamicLOD ? "yes" : "no";

		TheWritableGlobalData->m_useHeatEffects = GadgetCheckBoxIsChecked( checkHeatEffects );
		(*pref)["HeatEffects"] = TheGlobalData->m_useHeatEffects ? "yes" : "no";

		// Never write this out
		//TheWritableGlobalData->m_useFpsLimit = !GadgetCheckBoxIsChecked( checkUnlockFps );
		//(*pref)["FPSLimit"] = TheGlobalData->m_useFpsLimit ? "yes" : "no";

		TheWritableGlobalData->m_enableBehindBuildingMarkers = GadgetCheckBoxIsChecked( checkBuildingOcclusion );
		(*pref)["BuildingOcclusion"] = TheWritableGlobalData->m_enableBehindBuildingMarkers ? "yes" : "no";

		TheWritableGlobalData->m_useTrees = GadgetCheckBoxIsChecked( checkProps);
		(*pref)["ShowTrees"] = TheWritableGlobalData->m_useTrees ? "yes" : "no";

 		//-------------------------------------------------------------------------------------------------
		// Particle Cap slider
		{
				AsciiString prefString;

		 		val = GadgetSliderGetPosition(sliderParticleCap);

				prefString.format("%d",val);
				(*pref)["MaxParticleCount"] = prefString;

				TheWritableGlobalData->m_maxParticleCount = val;
		}
	}

	//-------------------------------------------------------------------------------------------------
	// LOD
	if (comboBoxDetail && comboBoxDetail->winGetEnabled())
	{
		GadgetComboBoxGetSelectedPos( comboBoxDetail, &index );
		const Bool levelChanged = TheGameLODManager->setStaticLODLevel((StaticGameLODLevel)index);

		if (levelChanged)
			(*pref)["StaticGameLOD"] = TheGameLODManager->getStaticGameLODLevelName(TheGameLODManager->getStaticLODLevel());
	}

	//-------------------------------------------------------------------------------------------------
	// IP address
	if (comboBoxLANIP && comboBoxLANIP->winGetEnabled())
	{
		UnsignedInt ip;
		GadgetComboBoxGetSelectedPos(comboBoxLANIP, &index);
		if (index>=0 && TheGlobalData)
		{
			ip = (UnsignedInt)(intptr_t)GadgetComboBoxGetItemData(comboBoxLANIP, index);
			TheWritableGlobalData->m_defaultIP = ip;
			pref->setLANIPAddress(ip);
		}
	}

	if (comboBoxOnlineIP && comboBoxOnlineIP->winGetEnabled())
	{
		UnsignedInt ip;
		GadgetComboBoxGetSelectedPos(comboBoxOnlineIP, &index);
		if (index>=0)
		{
			ip = (UnsignedInt)(intptr_t)GadgetComboBoxGetItemData(comboBoxOnlineIP, index);
			pref->setOnlineIPAddress(ip);
		}
	}

	//-------------------------------------------------------------------------------------------------
	// Firewall Port Override
	GameWindow *textEntryFirewallPortOverride = TheWindowManager->winGetWindowFromId(nullptr, NAMEKEY("OptionsMenu.wnd:TextEntryFirewallPortOverride"));
	if (textEntryFirewallPortOverride && textEntryFirewallPortOverride->winGetEnabled())
	{
		UnicodeString uStr = GadgetTextEntryGetText(textEntryFirewallPortOverride);
		AsciiString aStr;
		aStr.translate(uStr);
		Int portOverride = atoi(aStr.str());
		if (portOverride < 0 || portOverride > 65535)
			portOverride = 0;
		if (TheGlobalData->m_firewallPortOverride != portOverride)
		{	TheWritableGlobalData->m_firewallPortOverride = portOverride;
		    aStr.format("%d", portOverride);
			(*pref)["FirewallPortOverride"] = aStr;
		}
	}

	//-------------------------------------------------------------------------------------------------
	// antialiasing
	// CustomSageEngine: the entry stands for one of s_antiAliasingChoices.  MSAA modes keep the
	// upstream sample-count value (and m_antiAliasLevel); the others are stored by
	// name.  The new mode is used from the next frame on.
	// The graphics panel's combo box when there is one (the window file's is hidden).
	const Bool panelAntiAliasing = s_graphicsAntiAliasing != nullptr;
	GadgetComboBoxGetSelectedPos(panelAntiAliasing ? s_graphicsAntiAliasing : comboBoxAntiAliasing, &index);
  if( index >= 0 && index < (panelAntiAliasing ? s_graphicsAntiAliasingEntryCount : s_antiAliasingEntryCount) )
  {
		const AntiAliasingChoice& choice = s_antiAliasingChoices[panelAntiAliasing ? s_graphicsAntiAliasingEntryChoice[index] : s_antiAliasingEntryChoice[index]];
		TheWritableGlobalData->m_antiAliasLevel = atoi(choice.value);
		TheWritableGlobalData->m_antiAliasing = choice.value;	// overrides -aa from now on
		(*pref)["AntiAliasing"] = choice.value;
		if (TheDisplay)
			TheDisplay->setAntiAliasing(choice.value);
  }
	// CustomSageEngine: render resolution, upscaler, frame generation, low latency
	saveGraphicsPanel();

	//-------------------------------------------------------------------------------------------------
	// texture filter mode
	val = pref->getTextureFilterMode();
	if (val >= 0)
	{
		val = clamp((int)TextureFilterClass::TEXTURE_FILTER_NONE, val, (int)TextureFilterClass::TEXTURE_FILTER_ANISOTROPIC);

		TheWritableGlobalData->m_textureFilteringMode = val;
		AsciiString prefString;
		prefString = TextureFilterClass::TextureFilterModeString[val];
		(*pref)["TextureFilter"] = prefString;
	}

	//-------------------------------------------------------------------------------------------------
	// anisotropy level
	val = pref->getTextureAnisotropyLevel();
	if (val >= 0)
	{
		val = clamp((int)TextureFilterClass::TEXTURE_FILTER_ANISOTROPIC_2X, val, (int)TextureFilterClass::TEXTURE_FILTER_ANISOTROPIC_16X);

		TheWritableGlobalData->m_textureAnisotropyLevel = val;
		AsciiString prefString;
		prefString.format("%d", val);
		(*pref)["AnisotropyLevel"] = prefString;
	}

	//-------------------------------------------------------------------------------------------------
	// mouse mode
	TheWritableGlobalData->m_useAlternateMouse = GadgetCheckBoxIsChecked(checkAlternateMouse);
	(*pref)["UseAlternateMouse"] = TheWritableGlobalData->m_useAlternateMouse ? "yes" : "no";

	// TheSuperHackers @todo Add check box ?
	{
		Bool useRightMouseScrollWithAlternateMouse = pref->getRightMouseScrollWithAlternateMouseEnabled();
		(*pref)["UseRightMouseScrollWithAlternateMouse"] = useRightMouseScrollWithAlternateMouse ? "yes" : "no";
		TheWritableGlobalData->m_useRightMouseScrollWithAlternateMouse = useRightMouseScrollWithAlternateMouse;
	}

	TheWritableGlobalData->m_clientRetaliationModeEnabled = GadgetCheckBoxIsChecked(checkRetaliation);
	(*pref)["Retaliation"] = TheWritableGlobalData->m_clientRetaliationModeEnabled? "yes" : "no";

	TheWritableGlobalData->m_doubleClickAttackMove = GadgetCheckBoxIsChecked( checkDoubleClickAttackMove );
	(*pref)["UseDoubleClickAttackMove"] = TheWritableGlobalData->m_doubleClickAttackMove ? "yes" : "no";

	// TheSuperHackers @todo Add combo box ?
	{
		CursorCaptureMode mode = pref->getCursorCaptureMode();
		(*pref)["CursorCaptureEnabledInWindowedGame"] = (mode & CursorCaptureMode_EnabledInWindowedGame) ? "yes" : "no";
		(*pref)["CursorCaptureEnabledInWindowedMenu"] = (mode & CursorCaptureMode_EnabledInWindowedMenu) ? "yes" : "no";
		(*pref)["CursorCaptureEnabledInFullscreenGame"] = (mode & CursorCaptureMode_EnabledInFullscreenGame) ? "yes" : "no";
		(*pref)["CursorCaptureEnabledInFullscreenMenu"] = (mode & CursorCaptureMode_EnabledInFullscreenMenu) ? "yes" : "no";
		TheMouse->setCursorCaptureMode(mode);
	}

	// TheSuperHackers @todo Add combo box ?
	{
		ScreenEdgeScrollMode mode = pref->getScreenEdgeScrollMode();
		(*pref)["ScreenEdgeScrollEnabledInWindowedApp"] = (mode & ScreenEdgeScrollMode_EnabledInWindowedApp) ? "yes" : "no";
		(*pref)["ScreenEdgeScrollEnabledInFullscreenApp"] = (mode & ScreenEdgeScrollMode_EnabledInFullscreenApp) ? "yes" : "no";
		TheLookAtTranslator->setScreenEdgeScrollMode(mode);
	}

	// TheSuperHackers @todo Add checkbox ?
	{
		Bool enabled = pref->getPlayerObserverEnabled();
		(*pref)["PlayerObserverEnabled"] = enabled ? "yes" : "no";
		TheWritableGlobalData->m_enablePlayerObserver = enabled;
	}

	// TheSuperHackers @todo Add checkbox ?
	{
		Bool enabled = pref->getArchiveReplaysEnabled();
		(*pref)["ArchiveReplays"] = enabled ? "yes" : "no";
		TheRecorder->setArchiveEnabled(enabled);
	}

	//-------------------------------------------------------------------------------------------------
	// scroll speed val
	val = GadgetSliderGetPosition(sliderScrollSpeed);
	if(val > 0)
	{
		TheWritableGlobalData->m_keyboardScrollFactor = val/100.0f;
		DEBUG_LOG(("Scroll Speed val %d, keyboard scroll factor %f", val, TheGlobalData->m_keyboardScrollFactor));
		AsciiString prefString;
		prefString.format("%d", val);
		(*pref)["ScrollFactor"] = prefString;
	}

	//-------------------------------------------------------------------------------------------------
	// draw scroll anchor
	{
		if( TheInGameUI->getDrawRMBScrollAnchor() )
				(*pref)["DrawScrollAnchor"] = "yes";
		else
				(*pref)["DrawScrollAnchor"] = "no";
	}

	//-------------------------------------------------------------------------------------------------
	// move scroll anchor
	{
		if( TheInGameUI->getMoveRMBScrollAnchor() )
				(*pref)["MoveScrollAnchor"] = "yes";
		else
				(*pref)["MoveScrollAnchor"] = "no";
	}

	//-------------------------------------------------------------------------------------------------
	// slider music volume
	val = GadgetSliderGetPosition(sliderMusicVolume);
	if(val != -1)
	{
    AsciiString prefString;
    prefString.format("%d", val);
    (*pref)["MusicVolume"] = prefString;
    TheAudio->setVolume(val / 100.0f, (AudioAffect) (AudioAffect_Music | AudioAffect_SystemSetting));
	}

	//-------------------------------------------------------------------------------------------------
	// slider SFX volume
	val = GadgetSliderGetPosition(sliderSFXVolume);
	if(val != -1)
	{
		//Both 2D and 3D sound effects are sharing the same slider. However, there is a
		//relative slider that gets applied to one of these values to lower that sound volume.
		Real sound2DVolume = val / 100.0f;
		Real sound3DVolume = val / 100.0f;
		Real relative2DVolume = TheAudio->getAudioSettings()->m_relative2DVolume;
		relative2DVolume = MIN( 1.0f, MAX( -1.0, relative2DVolume ) );
		if( relative2DVolume < 0.0f )
		{
			//Lower the 2D volume
			sound2DVolume *= 1.0f + relative2DVolume;
		}
		else
		{
			//Lower the 3D volume
			sound3DVolume *= 1.0f - relative2DVolume;
		}

		//Apply the sound volumes in the audio system now.
    TheAudio->setVolume( sound2DVolume, (AudioAffect) (AudioAffect_Sound | AudioAffect_SystemSetting) );
		TheAudio->setVolume( sound3DVolume, (AudioAffect) (AudioAffect_Sound3D | AudioAffect_SystemSetting) );

		//Save the settings in the options.ini.
    AsciiString prefString;
    prefString.format("%d", REAL_TO_INT( sound2DVolume * 100.0f ) );
    (*pref)["SFXVolume"] = prefString;
    prefString.format("%d", REAL_TO_INT( sound3DVolume * 100.0f ) );
		(*pref)["SFX3DVolume"] = prefString;
	}

	//-------------------------------------------------------------------------------------------------
	// slider Voice volume
	val = GadgetSliderGetPosition(sliderVoiceVolume);
	if(val != -1)
	{
    AsciiString prefString;
    prefString.format("%d", val);
    (*pref)["VoiceVolume"] = prefString;
    TheAudio->setVolume(val / 100.0f, (AudioAffect) (AudioAffect_Speech | AudioAffect_SystemSetting));
	}

	//-------------------------------------------------------------------------------------------------
	// Money tick volume
	// TheSuperHackers @todo Add options slider ?
	{
		val = pref->getMoneyTransactionVolume();
		AsciiString prefString;
		prefString.format("%d", val);
		(*pref)["MoneyTransactionVolume"] = prefString;
		TheAudio->friend_getAudioSettings()->m_preferredMoneyTransactionVolume = val / 100.0f;
	}

 	//-------------------------------------------------------------------------------------------------
 	// slider Gamma
 	val = GadgetSliderGetPosition(sliderGamma);
 	if(val != -1)
 	{
		Real gammaval=1.0f;
		//generate a value between 0.6 and 2.0.
		if (val < 50)
		{
			//darker gamma
			if (val <= 0)
				gammaval = 0.6f;
			else
				gammaval=1.0f-(0.4f) * (Real)(50-val)/50.0f;
		}
		else
		if (val > 50)
			gammaval=1.0f+(1.0f) * (Real)(val-50)/50.0f;

 		AsciiString prefString;
 		prefString.format("%d", val);
 		(*pref)["Gamma"] = prefString;

		if (TheGlobalData->m_displayGamma != gammaval)
		{	TheWritableGlobalData->m_displayGamma = gammaval;
			TheDisplay->setGamma(TheGlobalData->m_displayGamma,0.0f, 1.0f, FALSE);
		}
 	}

	//-------------------------------------------------------------------------------------------------
	// Set Network Latency Font Size
	val = pref->getNetworkLatencyFontSize();
	if (val >= 0)
	{
		AsciiString prefString;
		prefString.format("%d", val);
		(*pref)["NetworkLatencyFontSize"] = prefString;
		TheInGameUI->refreshNetworkLatencyResources();
	}

	//-------------------------------------------------------------------------------------------------
	// Set Render FPS Font Size
	val = pref->getRenderFpsFontSize();
	if (val >= 0)
	{
		AsciiString prefString;
		prefString.format("%d", val);
		(*pref)["RenderFpsFontSize"] = prefString;
		TheInGameUI->refreshRenderFpsResources();
	}

	//-------------------------------------------------------------------------------------------------
	// Set System Time Font Size
	val = pref->getSystemTimeFontSize(); // TheSuperHackers @todo replace with options input when applicable
	if (val >= 0)
	{
		AsciiString prefString;
		prefString.format("%d", val);
		(*pref)["SystemTimeFontSize"] = prefString;
		TheInGameUI->refreshSystemTimeResources();
	}

	//-------------------------------------------------------------------------------------------------
	// Set Game Time Font Size
	val = pref->getGameTimeFontSize(); // TheSuperHackers @todo replace with options input when applicable
	if (val >= 0)
	{
		AsciiString prefString;
		prefString.format("%d", val);
		(*pref)["GameTimeFontSize"] = prefString;
		TheInGameUI->refreshGameTimeResources();
	}

	//-------------------------------------------------------------------------------------------------
	// Set Player Info List Font Size
	val = pref->getPlayerInfoListFontSize();
	if (val >= 0)
	{
		AsciiString prefString;
		prefString.format("%d", val);
		(*pref)["PlayerInfoListFontSize"] = prefString;
		TheInGameUI->refreshPlayerInfoListResources();
	}

	//-------------------------------------------------------------------------------------------------
	// Set User Font Scaling Percentage
	val = pref->getResolutionFontAdjustment() * 100.0f; // TheSuperHackers @todo replace with options input when applicable
	if (val >= 0 || val == -100)
	{
		AsciiString prefString;
		prefString.format("%d", REAL_TO_INT( val ) );
		(*pref)["ResolutionFontAdjustment"] = prefString;
		TheGlobalLanguageData->m_userResolutionFontSizeAdjustment = (Real)val / 100.0f;
	}

	//-------------------------------------------------------------------------------------------------
	// Set Money Per Minute
	{
		Bool show = pref->getShowMoneyPerMinute();
		AsciiString prefString;
		prefString = show ? "yes" : "no";
		(*pref)["ShowMoneyPerMinute"] = prefString;
		TheWritableGlobalData->m_showMoneyPerMinute = show;
	}

	//-------------------------------------------------------------------------------------------------
	// Set Game Window Transition Speed Multiplier
	{
		Real speed = pref->getGameWindowTransitionSpeedMultiplier();
		AsciiString prefString;
		prefString.format("%g", speed);
		(*pref)["GameWindowTransitionSpeedMultiplier"] = prefString;
		TheWritableGlobalData->m_gameWindowTransitionSpeedMultiplier = speed;
	}

	//-------------------------------------------------------------------------------------------------
	// Set JPEG screenshot quality
	{
		Int quality = pref->getJpegQuality();
		AsciiString prefString;
		prefString.format("%d", quality);
		(*pref)["JpegQuality"] = prefString;
		TheWritableGlobalData->m_jpegQuality = quality;
	}

	//-------------------------------------------------------------------------------------------------
	// Resolution
	//
	// TheSuperHackers @bugfix xezon 12/06/2025 Now performs the resolution change at the very end of
	// processing all the options. This is necessary, because recreating the Shell will destroy the
	// Options Menu and therefore prevent any further ui gadget interactions afterwards.

	GadgetComboBoxGetSelectedPos( comboBoxResolution, &index );
	Int xres, yres, bitDepth;

	oldDispSettings.xRes = TheDisplay->getWidth();
	oldDispSettings.yRes = TheDisplay->getHeight();
	oldDispSettings.bitDepth = TheDisplay->getBitDepth();
	oldDispSettings.windowed = TheDisplay->getWindowed();

	if (comboBoxResolution && comboBoxResolution->winGetEnabled() && index < TheDisplay->getDisplayModeCount() && index >= 0)
	{
		TheDisplay->getDisplayModeDescription(index,&xres,&yres,&bitDepth);
		if (TheGlobalData->m_xResolution != xres || TheGlobalData->m_yResolution != yres)
		{
			if (TheDisplay->setDisplayMode(xres,yres,bitDepth,TheDisplay->getWindowed()))
			{
				dispChanged = TRUE;
				TheWritableGlobalData->m_xResolution = xres;
				TheWritableGlobalData->m_yResolution = yres;

				TheHeaderTemplateManager->onResolutionChanged();
				TheMouse->onResolutionChanged();

				//Save new settings for a dialog box confirmation after options are accepted
				newDispSettings.xRes = xres;
				newDispSettings.yRes = yres;
				newDispSettings.bitDepth = bitDepth;
				newDispSettings.windowed = TheDisplay->getWindowed();

				AsciiString prefString;
				prefString.format("%d %d", xres, yres );
				(*pref)["Resolution"] = prefString;

				TheShell->recreateWindowLayouts();

				TheInGameUI->recreateControlBar();
				TheInGameUI->refreshCustomUiResources();
			}
		}
	}

	// MUST NEVER ADD ANOTHER OPTION HERE AT THE END !
}

static void DestroyOptionsLayout() {

	SignalUIInteraction(SHELL_SCRIPT_HOOK_OPTIONS_CLOSED);

	TheShell->destroyOptionsLayout();
	OptionsLayout = nullptr;
}

static void showAdvancedOptions()
{
	WinAdvancedDisplay->winHide(FALSE);
}

static void acceptAdvancedOptions()
{
	WinAdvancedDisplay->winHide(TRUE);
}

static void cancelAdvancedOptions()
{
	//restore the detail selection back to initial state
	GadgetComboBoxSetSelectedPos(comboBoxDetail, (Int)TheGameLODManager->getStaticLODLevel());

	WinAdvancedDisplay->winHide(TRUE);
}

// TheSuperHackers @tweak Now prints additional version information in the version label.
static void initLabelVersion()
{
	NameKeyType versionID = TheNameKeyGenerator->nameToKey( "OptionsMenu.wnd:LabelVersion" );
	GameWindow *labelVersion = TheWindowManager->winGetWindowFromId( nullptr, versionID );

	if (labelVersion)
	{
		if (TheVersion && TheGlobalData)
		{
			UnicodeString text = TheVersion->getUnicodeProductVersionHashString();
			GadgetStaticTextSetText( labelVersion, text );
		}
		else
		{
			labelVersion->winHide( TRUE );
		}
	}
}

//-------------------------------------------------------------------------------------------------
/** Initialize the options menu */
//-------------------------------------------------------------------------------------------------
void OptionsMenuInit( WindowLayout *layout, void *userData )
{
	ignoreSelected = TRUE;
	if (TheGameEngine->getQuitting())
		return;
	OptionsLayout = layout;
	if (!pref)
	{
		pref = NEW OptionPreferences;
	}

	SignalUIInteraction(SHELL_SCRIPT_HOOK_OPTIONS_OPENED);

	comboBoxLANIPID				 = TheNameKeyGenerator->nameToKey( "OptionsMenu.wnd:ComboBoxIP" );
	comboBoxLANIP					 = TheWindowManager->winGetWindowFromId( nullptr,  comboBoxLANIPID);
	comboBoxOnlineIPID		 = TheNameKeyGenerator->nameToKey( "OptionsMenu.wnd:ComboBoxOnlineIP" );
	comboBoxOnlineIP			 = TheWindowManager->winGetWindowFromId( nullptr,  comboBoxOnlineIPID);
	checkAlternateMouseID  = TheNameKeyGenerator->nameToKey( "OptionsMenu.wnd:CheckAlternateMouse" );
	checkAlternateMouse	   = TheWindowManager->winGetWindowFromId( nullptr, checkAlternateMouseID);
	checkRetaliationID		 = TheNameKeyGenerator->nameToKey( "OptionsMenu.wnd:Retaliation" );
	checkRetaliation	     = TheWindowManager->winGetWindowFromId( nullptr, checkRetaliationID);
	checkDoubleClickAttackMoveID = TheNameKeyGenerator->nameToKey( "OptionsMenu.wnd:CheckDoubleClickAttackMove" );
	checkDoubleClickAttackMove   = TheWindowManager->winGetWindowFromId( nullptr, checkDoubleClickAttackMoveID );
	sliderScrollSpeedID	   = TheNameKeyGenerator->nameToKey( "OptionsMenu.wnd:SliderScrollSpeed" );
	sliderScrollSpeed		   = TheWindowManager->winGetWindowFromId( nullptr,  sliderScrollSpeedID);
	comboBoxAntiAliasingID = TheNameKeyGenerator->nameToKey( "OptionsMenu.wnd:ComboBoxAntiAliasing" );
	comboBoxAntiAliasing   = TheWindowManager->winGetWindowFromId( nullptr, comboBoxAntiAliasingID );
	comboBoxResolutionID   = TheNameKeyGenerator->nameToKey( "OptionsMenu.wnd:ComboBoxResolution" );
	comboBoxResolution     = TheWindowManager->winGetWindowFromId( nullptr, comboBoxResolutionID );
	comboBoxDetailID			 = TheNameKeyGenerator->nameToKey( "OptionsMenu.wnd:ComboBoxDetail" );
	comboBoxDetail		   = TheWindowManager->winGetWindowFromId( nullptr, comboBoxDetailID );

	checkLanguageFilterID  = TheNameKeyGenerator->nameToKey( "OptionsMenu.wnd:CheckLanguageFilter" );
	checkLanguageFilter    = TheWindowManager->winGetWindowFromId( nullptr, checkLanguageFilterID );
	buttonFirewallRefreshID	= TheNameKeyGenerator->nameToKey( "OptionsMenu.wnd:ButtonFirewallRefresh" );
	buttonFirewallRefresh		= TheWindowManager->winGetWindowFromId( nullptr, buttonFirewallRefreshID);

#if ENABLE_GUI_HACKS
	// TheSuperHackers @tweak 26/07/2026 The Send Delay feature was obsoleted because it only worked around
	// a source port remapping bug in early 2000s Netgear firewalls. Hide the obsoleted UI element accordingly.
	GameWindow *checkSendDelay = TheWindowManager->winGetWindowFromId(nullptr, NAMEKEY("OptionsMenu.wnd:CheckSendDelay"));
	if (checkSendDelay)
		checkSendDelay->winHide(TRUE);
#endif

	checkDrawAnchorID       = TheNameKeyGenerator->nameToKey( "OptionsMenu.wnd:CheckBoxDrawAnchor" );
	checkDrawAnchor				 = TheWindowManager->winGetWindowFromId( nullptr, checkDrawAnchorID);
	checkMoveAnchorID       = TheNameKeyGenerator->nameToKey( "OptionsMenu.wnd:CheckBoxMoveAnchor" );
	checkMoveAnchor				 = TheWindowManager->winGetWindowFromId( nullptr, checkMoveAnchorID);

	// Replay camera
	checkSaveCameraID      = TheNameKeyGenerator->nameToKey( "OptionsMenu.wnd:CheckBoxSaveCamera" );
	checkSaveCamera        = TheWindowManager->winGetWindowFromId( nullptr, checkSaveCameraID );
	checkUseCameraID       = TheNameKeyGenerator->nameToKey( "OptionsMenu.wnd:CheckBoxUseCamera" );
	checkUseCamera         = TheWindowManager->winGetWindowFromId( nullptr, checkUseCameraID );

//	// Speakers and 3-D Audio
//	checkAudioSurroundID   = TheNameKeyGenerator->nameToKey( "OptionsMenu.wnd:CheckAudioSurround" );
//	checkAudioSurround     = TheWindowManager->winGetWindowFromId( nullptr, checkAudioSurroundID );
//	checkAudioHardwareID   = TheNameKeyGenerator->nameToKey( "OptionsMenu.wnd:CheckAudioHardware" );
//	checkAudioHardware     = TheWindowManager->winGetWindowFromId( nullptr, checkAudioHardwareID );
//
	// Volume Controls
	sliderMusicVolumeID    = TheNameKeyGenerator->nameToKey( "OptionsMenu.wnd:SliderMusicVolume" );
	sliderMusicVolume      = TheWindowManager->winGetWindowFromId( nullptr, sliderMusicVolumeID );
	sliderSFXVolumeID      = TheNameKeyGenerator->nameToKey( "OptionsMenu.wnd:SliderSFXVolume" );
	sliderSFXVolume        = TheWindowManager->winGetWindowFromId( nullptr, sliderSFXVolumeID );
	sliderVoiceVolumeID    = TheNameKeyGenerator->nameToKey( "OptionsMenu.wnd:SliderVoiceVolume" );
	sliderVoiceVolume      = TheWindowManager->winGetWindowFromId( nullptr, sliderVoiceVolumeID );
 	sliderGammaID    = TheNameKeyGenerator->nameToKey( "OptionsMenu.wnd:SliderGamma" );
 	sliderGamma      = TheWindowManager->winGetWindowFromId( nullptr, sliderGammaID );

//	checkBoxLowTextureDetailID = TheNameKeyGenerator->nameToKey( "OptionsMenu.wnd:CheckLowTextureDetail" );
//	checkBoxLowTextureDetail      = TheWindowManager->winGetWindowFromId( nullptr, checkBoxLowTextureDetailID );

	WinAdvancedDisplayID		= TheNameKeyGenerator->nameToKey( "OptionsMenu.wnd:WinAdvancedDisplayOptions" );
	WinAdvancedDisplay      = TheWindowManager->winGetWindowFromId( nullptr, WinAdvancedDisplayID );

	ButtonAdvancedAcceptID		= TheNameKeyGenerator->nameToKey( "OptionsMenu.wnd:ButtonAdvanceAccept" );
	ButtonAdvancedAccept      = TheWindowManager->winGetWindowFromId( nullptr, ButtonAdvancedAcceptID );

	ButtonAdvancedCancelID		= TheNameKeyGenerator->nameToKey( "OptionsMenu.wnd:ButtonAdvanceBack" );
	ButtonAdvancedCancel      = TheWindowManager->winGetWindowFromId( nullptr, ButtonAdvancedCancelID );

	sliderTextureResolutionID = TheNameKeyGenerator->nameToKey( "OptionsMenu.wnd:LowResSlider" );
	sliderTextureResolution = TheWindowManager->winGetWindowFromId( nullptr, sliderTextureResolutionID );

	check3DShadowsID = TheNameKeyGenerator->nameToKey( "OptionsMenu.wnd:Check3DShadows" );
	check3DShadows   = TheWindowManager->winGetWindowFromId( nullptr, check3DShadowsID);

	check2DShadowsID = TheNameKeyGenerator->nameToKey( "OptionsMenu.wnd:Check2DShadows" );
	check2DShadows   = TheWindowManager->winGetWindowFromId( nullptr, check2DShadowsID);

	checkCloudShadowsID = TheNameKeyGenerator->nameToKey( "OptionsMenu.wnd:CheckCloudShadows" );
	checkCloudShadows   = TheWindowManager->winGetWindowFromId( nullptr, checkCloudShadowsID);

	checkGroundLightingID = TheNameKeyGenerator->nameToKey( "OptionsMenu.wnd:CheckGroundLighting" );
	checkGroundLighting   = TheWindowManager->winGetWindowFromId( nullptr, checkGroundLightingID);

	checkSmoothWaterID = TheNameKeyGenerator->nameToKey( "OptionsMenu.wnd:CheckSmoothWater" );
	checkSmoothWater   = TheWindowManager->winGetWindowFromId( nullptr, checkSmoothWaterID);

	checkExtraAnimationsID = TheNameKeyGenerator->nameToKey( "OptionsMenu.wnd:CheckExtraAnimations" );
	checkExtraAnimations   = TheWindowManager->winGetWindowFromId( nullptr, checkExtraAnimationsID);

	checkNoDynamicLodID = TheNameKeyGenerator->nameToKey( "OptionsMenu.wnd:CheckNoDynamicLOD" );
	checkNoDynamicLod   = TheWindowManager->winGetWindowFromId( nullptr, checkNoDynamicLodID);

	checkHeatEffectsID = TheNameKeyGenerator->nameToKey( "OptionsMenu.wnd:CheckHeatEffects" );
	checkHeatEffects   = TheWindowManager->winGetWindowFromId( nullptr, checkHeatEffectsID);

	checkUnlockFpsID = TheNameKeyGenerator->nameToKey( "OptionsMenu.wnd:CheckUnlockFPS" );
	checkUnlockFps   = TheWindowManager->winGetWindowFromId( nullptr, checkUnlockFpsID);

	checkBuildingOcclusionID = TheNameKeyGenerator->nameToKey( "OptionsMenu.wnd:CheckBehindBuilding" );
	checkBuildingOcclusion   = TheWindowManager->winGetWindowFromId( nullptr, checkBuildingOcclusionID);

	checkPropsID = TheNameKeyGenerator->nameToKey( "OptionsMenu.wnd:CheckShowProps" );
	checkProps   = TheWindowManager->winGetWindowFromId( nullptr, checkPropsID);

	sliderParticleCapID = TheNameKeyGenerator->nameToKey( "OptionsMenu.wnd:ParticleCapSlider" );
  sliderParticleCap = TheWindowManager->winGetWindowFromId( nullptr, sliderParticleCapID );

	WinAdvancedDisplay->winHide(TRUE);

	// CustomSageEngine: the graphics panel (anti-aliasing, render resolution, upscaler, frame generation, low latency)
	createGraphicsPanel();

	Color color =  GameMakeColor(255,255,255,255);

	initLabelVersion();

	// Choose an IP address, then initialize the IP combo box
	UnsignedInt selectedIP = pref->getLANIPAddress();

	UnicodeString str;
	IPEnumeration IPs;
	EnumeratedIP *IPlist = IPs.getAddresses();
	Int index;
	Int selectedIndex = -1;
	Int count = 0;
	GadgetComboBoxReset(comboBoxLANIP);
	while (IPlist)
	{
		count++;
		str.translate(IPlist->getIPstring());
		index = GadgetComboBoxAddEntry(comboBoxLANIP, str, color);
		GadgetComboBoxSetItemData(comboBoxLANIP, index, (void *)(intptr_t)(IPlist->getIP()));
		if (selectedIP == IPlist->getIP())
		{
			selectedIndex = index;
		}
		IPlist = IPlist->getNext();
	}
	if (selectedIndex >= 0)
	{
		GadgetComboBoxSetSelectedPos(comboBoxLANIP, selectedIndex);
	}
	else
	{
		GadgetComboBoxSetSelectedPos(comboBoxLANIP, 0);
		if (IPs.getAddresses())
		{
			pref->setLANIPAddress(IPs.getAddresses()->getIPstring());
		}
	}

	// And now the GameSpy one
	if (comboBoxOnlineIP)
	{
		UnsignedInt selectedIP = pref->getOnlineIPAddress();
		UnicodeString str;
		IPEnumeration IPs;
		EnumeratedIP *IPlist = IPs.getAddresses();
		Int index;
		Int selectedIndex = -1;
		Int count = 0;
		GadgetComboBoxReset(comboBoxOnlineIP);
		while (IPlist)
		{
			count++;
			str.translate(IPlist->getIPstring());
			index = GadgetComboBoxAddEntry(comboBoxOnlineIP, str, color);
			GadgetComboBoxSetItemData(comboBoxOnlineIP, index, (void *)(intptr_t)(IPlist->getIP()));
			if (selectedIP == IPlist->getIP())
			{
				selectedIndex = index;
			}
			IPlist = IPlist->getNext();
		}
		if (selectedIndex >= 0)
		{
			GadgetComboBoxSetSelectedPos(comboBoxOnlineIP, selectedIndex);
		}
		else
		{
			GadgetComboBoxSetSelectedPos(comboBoxOnlineIP, 0);
			if (IPs.getAddresses())
			{
				pref->setOnlineIPAddress(IPs.getAddresses()->getIPstring());
			}
		}
	}

#if ENABLE_GUI_HACKS
	// TheSuperHackers @tweak 26/07/2026 The http proxy feature was obsoleted because it did nothing for the UDP game traffic or match sockets.
	// Hide the relevant obsoleted UI elements accordingly.
	NameKeyType textEntryHTTPProxyID = TheNameKeyGenerator->nameToKey("OptionsMenu.wnd:TextEntryHTTPProxy");
	GameWindow *textEntryHTTPProxy = TheWindowManager->winGetWindowFromId(nullptr, textEntryHTTPProxyID);
	if (textEntryHTTPProxy)
		textEntryHTTPProxy->winHide(TRUE);

	NameKeyType staticTextHTTPProxyID = TheNameKeyGenerator->nameToKey("OptionsMenu.wnd:StaticTextHTTPProxy");
	GameWindow *staticTextHTTPProxy = TheWindowManager->winGetWindowFromId(nullptr, staticTextHTTPProxyID);
	if (staticTextHTTPProxy)
		staticTextHTTPProxy->winHide(TRUE);
#endif

	// Firewall Port Override
	GameWindow *textEntryFirewallPortOverride = TheWindowManager->winGetWindowFromId(nullptr, NAMEKEY("OptionsMenu.wnd:TextEntryFirewallPortOverride"));
	if (textEntryFirewallPortOverride)
	{
			UnicodeString uStr;
			if (TheGlobalData->m_firewallPortOverride != 0)
			{	AsciiString aStr;
				aStr.format("%d",TheGlobalData->m_firewallPortOverride);
				uStr.translate(aStr);
			}
			GadgetTextEntrySetText(textEntryFirewallPortOverride,uStr);
	}

	// populate anti aliasing modes
	// CustomSageEngine: off, FXAA, SMAA, TAA and MSAA 2x/4x/8x -- those the device can use.
	// The current mode is the -aa command line choice, else Options.ini's.
	AsciiString selectedAliasingMode = TheGlobalData->m_antiAliasing.isEmpty() ? (*pref)["AntiAliasing"] : TheGlobalData->m_antiAliasing;
	const Int selectedChoice = findAntiAliasingChoice(selectedAliasingMode);
	GadgetComboBoxReset(comboBoxAntiAliasing);
	s_antiAliasingEntryCount = 0;
	Int pos = 0;
	for (Int i = 0; i < s_antiAliasingChoiceCount; ++i)
	{
		const AntiAliasingChoice& choice = s_antiAliasingChoices[i];
		if (i != 0 && !(TheDisplay && TheDisplay->isAntiAliasingAvailable(choice.value)))
			continue;
		str = TheGameText->FETCH_OR_SUBSTITUTE(choice.label, choice.fallback);
		GadgetComboBoxAddEntry(comboBoxAntiAliasing, str, color);
		if (i == selectedChoice)
			pos = s_antiAliasingEntryCount;
		s_antiAliasingEntryChoice[s_antiAliasingEntryCount++] = i;
	}
	GadgetComboBoxSetSelectedPos(comboBoxAntiAliasing, pos);

	Int i = 0;
	// get resolution from saved preferences file
	AsciiString selectedResolution = (*pref) ["Resolution"];
	Int selectedXRes=DEFAULT_DISPLAY_WIDTH;
	Int selectedYRes=DEFAULT_DISPLAY_HEIGHT;
	Int selectedResIndex=-1;
	if (!selectedResolution.isEmpty())
	{
		//try to parse 2 integers out of string
		if (sscanf(selectedResolution.str(),"%d%d", &selectedXRes, &selectedYRes) != 2)
		{
			selectedXRes=DEFAULT_DISPLAY_WIDTH;
			selectedYRes=DEFAULT_DISPLAY_HEIGHT;
		}
	}

	// populate resolution modes
	GadgetComboBoxReset(comboBoxResolution);
	Int numResolutions = TheDisplay->getDisplayModeCount();
	UnsignedInt displayWidth = TheDisplay->getWidth();
	UnsignedInt displayHeight = TheDisplay->getHeight();

	for( i = 0; i < numResolutions; ++i )
	{	Int xres,yres,bitDepth;
		TheDisplay->getDisplayModeDescription(i,&xres,&yres,&bitDepth);
		str.format(L"%d x %d",xres,yres);
		GadgetComboBoxAddEntry( comboBoxResolution, str, color);
		// TheSuperHackers @bugfix xezon 12/06/2025 Now makes a selection with the active display resolution
		// instead of the resolution read from the Option Preferences, because the active display resolution
		// is the most relevant to make a selection with and the Option Preferences could be wrong.
		if ( xres == displayWidth && yres == displayHeight )
			selectedResIndex=i;
	}

	if (selectedResIndex == -1)
	{
		// TheSuperHackers @bugfix xezon 08/06/2025 Now adds the current resolution instead of defaulting to 800 x 600.
		// This avoids force changing the resolution when the user has set a custom resolution in the Option Preferences.
		Int xres = displayWidth;
		Int yres = displayHeight;
		str.format(L"%d x %d",xres,yres);
		GadgetComboBoxAddEntry( comboBoxResolution, str, color );
		selectedResIndex = GadgetComboBoxGetLength( comboBoxResolution ) - 1;
	}

	GadgetComboBoxSetSelectedPos( comboBoxResolution, selectedResIndex );

	// set the display detail
	// TheSuperHackers @tweak xezon 24/09/2025 The Detail Combo Box now has the same value order as StaticGameLODLevel for simplicity.
	// TheSuperHackers @feature xezon 24/09/2025 The Detail Combo Box now has a new options for "Very High".
	GadgetComboBoxReset(comboBoxDetail);
#if ENABLE_GUI_HACKS
	// TheSuperHackers @tweak xezon 24/09/2025 Show max 4 rows because with the original layout it cannot possibly show 5.
	GadgetComboBoxSetMaxDisplay(comboBoxDetail, 4);
#endif
	GadgetComboBoxAddEntry(comboBoxDetail, TheGameText->fetch("GUI:Low"), color);
	GadgetComboBoxAddEntry(comboBoxDetail, TheGameText->fetch("GUI:Medium"), color);
	GadgetComboBoxAddEntry(comboBoxDetail, TheGameText->fetch("GUI:High"), color);
	GadgetComboBoxAddEntry(comboBoxDetail, TheGameText->FETCH_OR_SUBSTITUTE("GUI:VeryHigh", L"Very High"), color);
	GadgetComboBoxAddEntry(comboBoxDetail, TheGameText->fetch("GUI:Custom"), color);
	static_assert(STATIC_GAME_LOD_COUNT == 5, "Wrong combo box count");

	//Check if level was never set and default to setting most suitable for system.
	if (TheGameLODManager->getStaticLODLevel() == STATIC_GAME_LOD_UNKNOWN)
	{
		TheGameLODManager->setStaticLODLevel(TheGameLODManager->getRecommendedStaticLODLevel());
	}

	GadgetComboBoxSetSelectedPos(comboBoxDetail, (Int)TheGameLODManager->getStaticLODLevel());

	GadgetSliderSetPosition( sliderTextureResolution, 2-WW3D::Get_Texture_Reduction());

	GadgetCheckBoxSetChecked( check3DShadows, TheGlobalData->m_useShadowVolumes);

	GadgetCheckBoxSetChecked( check2DShadows, TheGlobalData->m_useShadowDecals);

	GadgetCheckBoxSetChecked( checkCloudShadows, TheGlobalData->m_useCloudMap);

	GadgetCheckBoxSetChecked( checkGroundLighting, TheGlobalData->m_useLightMap);

	GadgetCheckBoxSetChecked( checkSmoothWater, TheGlobalData->m_showSoftWaterEdge);

	GadgetCheckBoxSetChecked( checkExtraAnimations, !TheGlobalData->m_useDrawModuleLOD);

	GadgetCheckBoxSetChecked( checkNoDynamicLod, !TheGlobalData->m_enableDynamicLOD);

	GadgetCheckBoxSetChecked( checkHeatEffects, TheGlobalData->m_useHeatEffects);

	GadgetCheckBoxSetChecked( checkUnlockFps, !TheGlobalData->m_useFpsLimit);

	GadgetCheckBoxSetChecked( checkBuildingOcclusion, TheGlobalData->m_enableBehindBuildingMarkers);

	GadgetCheckBoxSetChecked( checkProps, TheGlobalData->m_useTrees);
	//checkProps->winEnable(false);	//gray out the option for now.

	GadgetSliderSetPosition( sliderParticleCap, TheGlobalData->m_maxParticleCount );

	//set language filter
	AsciiString languageFilter = (*pref)["LanguageFilter"];
	if (languageFilter == "true" )
	{
		GadgetCheckBoxSetChecked( checkLanguageFilter, true);
		TheWritableGlobalData->m_languageFilterPref = true;
	}
	else
	{
		GadgetCheckBoxSetChecked( checkLanguageFilter, false);
		TheWritableGlobalData->m_languageFilterPref = false;
	}

	//set replay camera
	if (pref->saveCameraInReplays())
	{
		GadgetCheckBoxSetChecked( checkSaveCamera, true);
		TheWritableGlobalData->m_saveCameraInReplay = true;
	}
	else
	{
		GadgetCheckBoxSetChecked( checkSaveCamera, false);
		TheWritableGlobalData->m_saveCameraInReplay = false;
	}
	if (pref->useCameraInReplays())
	{
		GadgetCheckBoxSetChecked( checkUseCamera, true);
		TheWritableGlobalData->m_useCameraInReplay = true;
	}
	else
	{
		GadgetCheckBoxSetChecked( checkUseCamera, false);
		TheWritableGlobalData->m_useCameraInReplay = false;
	}

	//set scroll options
	AsciiString test = (*pref)["DrawScrollAnchor"];
	DEBUG_LOG(("DrawScrollAnchor == [%s]", test.str()));
	if (test == "yes" || (test.isEmpty() && TheInGameUI->getDrawRMBScrollAnchor()))
	{
		GadgetCheckBoxSetChecked( checkDrawAnchor, true);
		TheInGameUI->setDrawRMBScrollAnchor(true);
	}
	else
	{
		GadgetCheckBoxSetChecked( checkDrawAnchor, false);
		TheInGameUI->setDrawRMBScrollAnchor(false);
	}
	test = (*pref)["MoveScrollAnchor"];
	DEBUG_LOG(("MoveScrollAnchor == [%s]", test.str()));
	if (test == "yes" || (test.isEmpty() && TheInGameUI->getMoveRMBScrollAnchor()))
	{
		GadgetCheckBoxSetChecked( checkMoveAnchor, true);
		TheInGameUI->setMoveRMBScrollAnchor(true);
	}
	else
	{
		GadgetCheckBoxSetChecked( checkMoveAnchor, false);
		TheInGameUI->setMoveRMBScrollAnchor(false);
	}

//	// Audio Init shiznat
//	GadgetCheckBoxSetChecked(checkAudioHardware, TheAudio->getHardwareAccelerated());
//	GadgetCheckBoxSetChecked(checkAudioSurround, TheAudio->getSpeakerSurround());

	// set the mouse mode
	GadgetCheckBoxSetChecked(checkAlternateMouse, TheGlobalData->m_useAlternateMouse);
	GadgetCheckBoxSetChecked(checkRetaliation, TheGlobalData->m_clientRetaliationModeEnabled);
	GadgetCheckBoxSetChecked( checkDoubleClickAttackMove, TheGlobalData->m_doubleClickAttackMove );

	// set scroll speed slider
	// TheSuperHackers @tweak xezon 11/07/2025 No longer sets the slider position if the user setting
	// is set beyond the slider limits. This gives the user more freedom to customize the scroll
	// speed. The slider value remains 0.
	Int scrollPos = (Int)(TheGlobalData->m_keyboardScrollFactor*100.0f);
	Int scrollMin, scrollMax;
	GadgetSliderGetMinMax( sliderScrollSpeed, &scrollMin, &scrollMax );
	if (scrollPos >= scrollMin && scrollPos <= scrollMax)
	{
		GadgetSliderSetPosition( sliderScrollSpeed, scrollPos );
	}
	DEBUG_LOG(("Scroll Speed %d", scrollPos));

 	// set volume sliders

	// set music volume slider
	GadgetSliderSetPosition( sliderMusicVolume, REAL_TO_INT(pref->getMusicVolume()) );

	//set SFX volume slider
	Real maxVolume = MAX( pref->getSoundVolume(), pref->get3DSoundVolume() );
	GadgetSliderSetPosition( sliderSFXVolume, REAL_TO_INT( maxVolume ) );

	//set voice volume slider
	GadgetSliderSetPosition( sliderVoiceVolume, REAL_TO_INT(pref->getSpeechVolume()) );

	// set the gamma slider
 	GadgetSliderSetPosition( sliderGamma, REAL_TO_INT(pref->getGammaValue()) );

	// show menu
	layout->hide( FALSE );

	// set keyboard focus to main parent
	NameKeyType parentID = TheNameKeyGenerator->nameToKey( "OptionsMenu.wnd:OptionsMenuParent" );
	GameWindow *parent = TheWindowManager->winGetWindowFromId( nullptr, parentID );
	TheWindowManager->winSetFocus( parent );

	if( (TheGameLogic->isInGame() && TheGameLogic->getGameMode() != GAME_SHELL) || TheGameSpyInfo )
	{
		// disable controls that you can't change the options for in game
		comboBoxLANIP->winEnable(FALSE);

		if (comboBoxOnlineIP)
			comboBoxOnlineIP->winEnable(FALSE);

		buttonFirewallRefresh->winEnable(FALSE);

		if (comboBoxDetail)
			comboBoxDetail->winEnable(FALSE);

		if (comboBoxResolution)
			comboBoxResolution->winEnable(FALSE);

		if (textEntryFirewallPortOverride)
			textEntryFirewallPortOverride->winEnable(FALSE);

//		if (checkAudioSurround)
//			checkAudioSurround->winEnable(FALSE);
//
//		if (checkAudioHardware)
//			checkAudioHardware->winEnable(FALSE);
	}


	TheWindowManager->winSetModal(parent);
	ignoreSelected = FALSE;

	// CustomSageEngine test hook (see MainMenu.cpp): CSE_TEST_OPTIONS=graphics shows the graphics panel;
	// graphics:<n> also drops down its n-th list (0 = anti-aliasing ... 4 = low latency).
	char testValue[32];
	if (GetEnvironmentVariableA("CSE_TEST_OPTIONS", testValue, sizeof(testValue)) > 0 && strstr(testValue, "graphics"))
	{
		showGraphicsPanel();
		const char *colon = strchr(testValue, ':');
		const Int list = colon ? atoi(colon + 1) : -1;
		GameWindow *combo = list == 0 ? s_graphicsAntiAliasing :
			(list >= 1 && list <= s_graphicsSettingCount) ? s_graphicsSettings[list - 1].combo : nullptr;
		GameWindow *dropDown = combo ? GadgetComboBoxGetDropDownButton(combo) : nullptr;
		if (dropDown)
			TheWindowManager->winSendSystemMsg(combo, GBM_SELECTED, (WindowMsgData)dropDown, dropDown->winGetWindowId());
	}
}

//-------------------------------------------------------------------------------------------------
/** options menu shutdown method */
//-------------------------------------------------------------------------------------------------
void OptionsMenuShutdown( WindowLayout *layout, void *userData )
{
/* moved into the back button stuff
	if (pref)
	{
		pref->write();
		delete pref;
		pref = nullptr;
	}

	comboBoxIP = nullptr;

	// hide menu
	layout->hide( TRUE );

	// our shutdown is complete
	TheShell->shutdownComplete( layout );
*/

}

//-------------------------------------------------------------------------------------------------
/** options menu update method */
//-------------------------------------------------------------------------------------------------
void OptionsMenuUpdate( WindowLayout *layout, void *userData )
{

}

//-------------------------------------------------------------------------------------------------
/** Options menu input callback */
//-------------------------------------------------------------------------------------------------
WindowMsgHandledType OptionsMenuInput( GameWindow *window, UnsignedInt msg,
																			 WindowMsgData mData1, WindowMsgData mData2 )
{

	switch( msg )
	{

		// --------------------------------------------------------------------------------------------
		case GWM_CHAR:
		{
			UnsignedByte key = mData1;
			UnsignedByte state = mData2;

			switch( key )
			{

				// ----------------------------------------------------------------------------------------
				case KEY_ESC:
				{

					//
					// send a simulated selected event to the parent window of the
					// back/exit button
					//
					if( BitIsSet( state, KEY_STATE_UP ) )
					{
						NameKeyType buttonID = TheNameKeyGenerator->nameToKey( "OptionsMenu.wnd:ButtonBack" );
						GameWindow *button = TheWindowManager->winGetWindowFromId( window, buttonID );

						TheWindowManager->winSendSystemMsg( window, GBM_SELECTED,
																								(WindowMsgData)button, buttonID );

					}

					// don't let key fall through anywhere else
					return MSG_HANDLED;

				}

			}

		}

	}

	return MSG_IGNORED;

}

//-------------------------------------------------------------------------------------------------
/** options menu window system callback */
//-------------------------------------------------------------------------------------------------
WindowMsgHandledType OptionsMenuSystem( GameWindow *window, UnsignedInt msg,
																				WindowMsgData mData1, WindowMsgData mData2 )
{
	static NameKeyType buttonBack = NAMEKEY_INVALID;
	static NameKeyType buttonDefaults = NAMEKEY_INVALID;
	static NameKeyType buttonAccept = NAMEKEY_INVALID;
	static NameKeyType buttonReplayMenu = NAMEKEY_INVALID;
	static NameKeyType buttonKeyboardOptionsMenu = NAMEKEY_INVALID;

	switch( msg )
	{

		// --------------------------------------------------------------------------------------------
		case GWM_CREATE:
		{

			// get ids for our children controls
			buttonBack = TheNameKeyGenerator->nameToKey( "OptionsMenu.wnd:ButtonBack" );
			buttonDefaults = TheNameKeyGenerator->nameToKey( "OptionsMenu.wnd:ButtonDefaults" );
			buttonAccept = TheNameKeyGenerator->nameToKey( "OptionsMenu.wnd:ButtonAccept" );
			buttonKeyboardOptionsMenu = TheNameKeyGenerator->nameToKey( "OptionsMenu.wnd:ButtonKeyboardOptions" );

			break;

		}

		//---------------------------------------------------------------------------------------------
		case GWM_DESTROY:
		{

			break;

		}

		// --------------------------------------------------------------------------------------------
		case GWM_INPUT_FOCUS:
		{

			// if we're givin the opportunity to take the keyboard focus we must say we want it
			if( mData1 == TRUE )
				*(Bool *)mData2 = TRUE;

			return MSG_HANDLED;

		}

		//---------------------------------------------------------------------------------------------
		case GCM_SELECTED:
			{
				if(ignoreSelected)
					break;
				GameWindow *control = (GameWindow *)mData1;
				Int controlID = control->winGetWindowId();

				if (controlID == comboBoxDetailID)
				{
					Int index;
					GadgetComboBoxGetSelectedPos( comboBoxDetail, &index );
					if(index != STATIC_GAME_LOD_CUSTOM)
						break;

					showAdvancedOptions();
				}
			break;
		}

		//---------------------------------------------------------------------------------------------
		case GBM_SELECTED:
		{
			if(ignoreSelected)
				break;
			GameWindow *control = (GameWindow *)mData1;
			Int controlID = control->winGetWindowId();

			if( controlID == buttonBack )
			{
				// go back one screen
				//TheShell->pop();

				delete pref;
				pref = nullptr;

				comboBoxLANIP = nullptr;
				comboBoxOnlineIP = nullptr;

				if(GameSpyIsOverlayOpen(GSOVERLAY_OPTIONS))
					GameSpyCloseOverlay(GSOVERLAY_OPTIONS);
				else
				{
					DestroyOptionsLayout();
				}

			}
			else if (controlID == buttonAccept )
			{
				saveOptions();

				if (pref)
				{
					pref->write();
					delete pref;
					pref = nullptr;
				}

				comboBoxLANIP = nullptr;
				comboBoxOnlineIP = nullptr;

				if(!TheGameLogic->isInGame() || TheGameLogic->isInShellGame())
					destroyQuitMenu(); // if we're in a game, the change res then enter the same kind of game, we nee the quit menu to be gone.


				if(GameSpyIsOverlayOpen(GSOVERLAY_OPTIONS))
					GameSpyCloseOverlay(GSOVERLAY_OPTIONS);
				else
				{
					DestroyOptionsLayout();
					if (dispChanged)
					{
						DoResolutionDialog();
					}
				}

			}
			else if (controlID == buttonDefaults )
			{
				setDefaults();
			}
			else if (controlID == ButtonAdvancedAcceptID )
			{
				acceptAdvancedOptions();

			}
			else if (controlID == ButtonAdvancedCancelID )
			{
				cancelAdvancedOptions();
			}
			else if (controlID == s_graphicsOpenID )
			{
				showGraphicsPanel();
			}
			else if (controlID == s_graphicsAcceptID )
			{
				acceptGraphicsPanel();
			}
			else if (controlID == s_graphicsBackID )
			{
				cancelGraphicsPanel();
			}
			else if ( controlID == buttonKeyboardOptionsMenu )
			{
				TheShell->push( "Menus/KeyboardOptionsMenu.wnd" );
			}
			else if(controlID == checkDrawAnchorID )
      {
        if( GadgetCheckBoxIsChecked( control ) )
        {
          	TheInGameUI->setDrawRMBScrollAnchor(true);
          	(*pref)["DrawScrollAnchor"] = "yes";
        }
				else
        {
          	TheInGameUI->setDrawRMBScrollAnchor(false);
          	(*pref)["DrawScrollAnchor"] = "no";
        }
      }
			else if(controlID == checkMoveAnchorID )
      {
        if( GadgetCheckBoxIsChecked( control ) )
        {
          	TheInGameUI->setMoveRMBScrollAnchor(true);
          	(*pref)["MoveScrollAnchor"] = "yes";
        }
				else
        {
          	TheInGameUI->setMoveRMBScrollAnchor(false);
          	(*pref)["MoveScrollAnchor"] = "no";
        }
      }
			else if(controlID == checkSaveCameraID )
      {
        if( GadgetCheckBoxIsChecked( control ) )
        {
          	TheWritableGlobalData->m_saveCameraInReplay = true;
          	(*pref)["SaveCameraInReplays"] = "yes";
        }
				else
        {
          	TheWritableGlobalData->m_saveCameraInReplay = false;
          	(*pref)["SaveCameraInReplays"] = "no";
        }
      }
			else if(controlID == checkUseCameraID )
      {
        if( GadgetCheckBoxIsChecked( control ) )
        {
          	TheWritableGlobalData->m_useCameraInReplay = true;
          	(*pref)["UseCameraInReplays"] = "yes";
        }
				else
        {
          	TheWritableGlobalData->m_useCameraInReplay = false;
          	(*pref)["UseCameraInReplays"] = "no";
        }
      }
			else if (controlID == buttonFirewallRefreshID)
			{
				// setting the behavior to unknown will force the firewall helper to detect the firewall behavior
				// the next time we log into gamespy/WOL/whatever.
				char num[16];
				num[0] = 0;
				TheWritableGlobalData->m_firewallBehavior = FirewallHelperClass::FIREWALL_TYPE_UNKNOWN;
				itoa(TheGlobalData->m_firewallBehavior, num, 10);
				AsciiString numstr;
				numstr = num;
				(*pref)["FirewallBehavior"] = numstr;
			}
			break;

		}

		default:
			return MSG_IGNORED;

	}

	return MSG_HANDLED;

}
