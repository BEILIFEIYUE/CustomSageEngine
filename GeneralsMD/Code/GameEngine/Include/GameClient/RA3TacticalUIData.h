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

// ---------------------------------------------------------------------------
// RA3TacticalUIData.h -- CustomSageEngine (Red Alert 3, Phase 3 Tactical UI Parity):
// Client-only loader and IDA-verified runtime consumers for all 77 previously
// unwired PC Phase 3 UI, tactical command cursor, hotkey mapping, quick-chat,
// decal grid, radar layer, display setting, and font translation asset types
// (plus UIMouseTacticalUnitIntroButton and UIMouseTacticalDeactivateMissionHotSpotsButton).
//
// Strictly client-side (0-CRC): never touches GameLogic simulation state, Xfer,
// or GgcPoolTable. Gated behind CSE_RA3_TACTICAL_UI_DATA_OLD and
// CSE_RA3_TACTICAL_CURSORS_OLD under TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game().
// ---------------------------------------------------------------------------

#pragma once

#include "Common/SageXmlView.h"
#include "Common/AsciiString.h"
#include "Common/MessageStream.h"
#include "Common/UnicodeString.h"
#include "GameClient/Mouse.h"

#include <cstdint>
#include <map>
#include <string>
#include <vector>

class Object;

namespace RA3TacticalUIData
{

/// Rules-4 switch checks: unset => retail RA3 1.12 parity; "=1" => HEAD behavior
Bool tacticalUIDataOn();
Bool tacticalCursorsOn();

/// Clear cached asset state when streams/game reset
void reset();

/// Lazily load all 77+ Phase 3 tactical UI / cursor / hotkey / quickchat / font assets
void ensureLoaded();

struct SimpleHelp
{
	std::string title;
	std::string description;
	std::string typeDescription;
	std::string instructions;
};

struct FontSpec
{
	std::string name;
	uint32_t size = 12;
	bool bold = false;
};

struct FontDefaultEntry
{
	std::string name;
	bool hasSize = false;
	uint32_t size = 0;
	bool antiAliased = true;
};

struct FontTranslationEntry
{
	std::string name;
	float translateX = 0.0f;
	float translateY = 0.0f;
};

struct QuickChatMessageEntry
{
	std::string id;
	std::string messageText;
	std::string sound;
};

struct QuickChatGroupEntry
{
	int faction = 0;
	std::vector<std::string> messageRefs;
};

struct QuickChatMenuEntry
{
	std::string title;
	bool hasChatDestination = false;
	int chatDestination = 0; // 0 Allies, 1 Everyone
	std::vector<QuickChatGroupEntry> groups;
	std::vector<QuickChatMenuEntry> children;
	std::string closeTitle;
};

struct QuickChatDisplayData
{
	bool valid = false;
	std::string closeKey;
	float delayDurationSec = 0.0f;
	std::vector<QuickChatMenuEntry> items;
	std::string closeTitle;
};

struct DragSelectionData
{
	bool valid = false;
	float boxEdgeWidth = 2.0f;
	float lassoWidth = 2.0f;
	uint32_t boxColorARGB = 0xBBFFB60Eu;
	uint32_t lassoColorARGB = 0xBBFFB60Eu;
};

struct DecalSettingData
{
	std::string validTexture;
	std::string invalidTexture;
	float opacity = 0.5f;
	uint8_t legalColor[3] = {0, 255, 0};
	uint8_t invalidColor[3] = {255, 0, 0};
};

struct DecalGridData
{
	bool valid = false;
	std::string wallTexture;
	float wallOpacity = 0.75f;
	uint8_t wallColor[3] = {50, 150, 50};
	DecalSettingData primary;
	DecalSettingData secondary;
};

struct WorldBuilderDecalGridData
{
	bool valid = false;
	std::string texture;
	float opacity = 0.5f;
	uint8_t color[3] = {155, 155, 155};
};

struct DestinationMarkerRenderData
{
	std::string model;
	float zBias = 0.0f;
	float color[3] = {1.0f, 1.0f, 1.0f};
};

struct DestinationMarkerData
{
	bool valid = false;
	DestinationMarkerRenderData defaultRender;
	std::map<int, DestinationMarkerRenderData> byType; // 0 Normal, 1 Aggressive
};

struct FloatingTextDataSpec
{
	bool valid = false;
	float timeOutSec = 1.0f;
	float moveUpSpeed = 30.0f;
	float moveVanishRate = 3.0f;
	FontSpec font;
};

struct MessageDisplayDataSpec
{
	bool valid = false;
	float delaySec = 75.0f;
	uint8_t color1[3] = {255, 255, 255};
	uint8_t color2[3] = {98, 191, 255};
	FontSpec font;
};

struct SubtitleDisplayDataSpec
{
	bool valid = false;
	float holdTimeSec = 20.0f;
	int lineCount = 8;
	FontSpec font;
	uint32_t panelColorARGB = 0x80000000u;
	uint8_t textColor[3] = {255, 204, 0};
};

struct TimerDisplayDataSpec
{
	bool valid = false;
	float flashDurationSec = 0.5f;
	float posX = 0.0f;
	float posY = 0.0f;
	uint8_t flashColor[3] = {255, 252, 85};
	FontSpec normalFont;
	uint8_t normalColor[3] = {255, 252, 85};
	FontSpec readyFont;
	uint8_t readyColor[3] = {255, 252, 85};
	bool centered = false;
};

struct RadarSpecialIconSpec
{
	std::string image;
	float offsetX = 0.0f;
	float offsetY = 0.0f;
};

struct RadarObjectsLayerSpec
{
	bool valid = false;
	uint32_t minUnitDotSize = 3;
	uint32_t minStructureDotSize = 5;
	uint32_t neutralColorARGB = 0xFFFFFFFFu;
	std::vector<RadarSpecialIconSpec> specialIcons;
};

struct CommandButtonFactionSpec
{
	int faction = 0;
	std::string lockedImage;
	uint8_t tintColor[3] = {255, 255, 255};
};

struct CoopTintingSpec
{
	bool valid = false;
	int fadeInFrames = 3;
	int fadeOutFrames = 3;
	int sustainFrames = 10;
	float tintFrequency = 0.3f;
	float tintAmplitude = 0.5f;
	uint8_t tintColor[3] = {220, 220, 220};
};

struct LocalBuildListMonitorSpec
{
	bool valid = false;
	float timeBetweenUpdatesSec = 0.25f;
	uint32_t updatesToSkipAfterStart = 4;
	uint32_t updatesToSkipAfterSaveFileLoad = 2;
	uint32_t updatesToSkipAfterTargetPlayerChanges = 2;
	bool hasProducerFilter = false;
};

struct ConnectionLineManagerSpec
{
	bool valid = false;
	std::string shaderName;
	std::string techniqueName;
	uint8_t techniqueIndex = 0;
	std::string lineTexture;	///< its shader's LineTexture (Red Alert 3: FX_TechStream, Command & Conquer 3: FXBeam)
};

struct BasicMouseCursorsSpec
{
	bool valid = false;
	std::string normal;
	std::string arrow;
	std::string invalid;
	std::string enterText;
};

struct BeaconTypeCursorSpec
{
	int type = 0;
	std::string unattachedCursor;
	std::string attachedCursor;
	bool canTargetObjects = false;
	bool canTargetPosition = true;
	Sage::XmlView attachable;		///< AttachableObjectFilter
};

struct GroupSelectionSlotSet
{
	std::string createSlot;
	std::string addSlot;
	std::string selectSlot;
	std::string viewSlot;
};

struct ViewBookmarkSlotPair
{
	std::string goToSlot;
	std::string saveSlot;
};

struct LookAtSpec
{
	bool valid = false;
	std::string scrollCursor;
	std::string scrollLeftSlot, scrollRightSlot, scrollUpSlot, scrollDownSlot;
	std::string rotateLeftSlot, rotateRightSlot;
	std::string zoomInSlot, zoomOutSlot;
	float keyScrollFactor = 0.25f;
	float mouseDragScrollFactor = 0.25f;
	float mouseEdgeScrollFactor = 0.25f;
	std::vector<ViewBookmarkSlotPair> bookmarks;
};

struct HotKeyDefEntry
{
	std::string slot;
	std::string key;
	uint32_t modifiers = 0;
};

struct SummaryStats
{
	uint32_t wiredTypesLoaded = 0;
	uint32_t quickChatMessageCount = 0;
	uint32_t mappableKeyCount = 0;
	uint32_t fontDefaultCount = 0;
	uint32_t fontTranslationCount = 0;
	uint32_t hudHotKeyGateCount = 0;
	uint32_t tacticalCommandTypeCount = 0;
	uint32_t tacticalButtonHelpCount = 0;
	uint32_t debugHotKeyCount = 0;
};

/// Accessors for loaded Phase 3 UI singletons and tables
SummaryStats summaryStats();
const DragSelectionData &dragSelection();
const DecalGridData &decalGrid();
const WorldBuilderDecalGridData &worldBuilderDecalGrid();
const DestinationMarkerData &destinationMarker();
const FloatingTextDataSpec &floatingText();
const MessageDisplayDataSpec &messageDisplay();
const SubtitleDisplayDataSpec &subtitleDisplay();
/// UIMouseTacticalCommandPlaceAIBeacon's settings for an AIBeaconType (0 Assault, 1 HoldPosition, 2 HoldObject); nullptr: none
const BeaconTypeCursorSpec *placeAIBeacon(int type);
/// the marks for one's allies (UIMouseTacticalCommandCommunicateWithAllies): the cursors, and what they go on
const BeaconTypeCursorSpec &allySignal();
const TimerDisplayDataSpec &timerDisplay();
const RadarObjectsLayerSpec &radarObjectsLayer();
const CoopTintingSpec &coopTinting();
const LocalBuildListMonitorSpec &localBuildListMonitor();
const ConnectionLineManagerSpec &connectionLineManager();
const BasicMouseCursorsSpec &basicMouseCursors();
const LookAtSpec &lookAt();
const QuickChatDisplayData &quickChatDisplay();
const std::vector<QuickChatMessageEntry> &quickChatMessages();
const QuickChatMessageEntry *findQuickChatMessage(const char *id);
const std::vector<CommandButtonFactionSpec> &commandButtonFactions();
const std::string &fontDirectory();
const std::vector<FontDefaultEntry> &fontDefaults();
bool fontTranslation(const char *fontName, float &outTranslateX, float &outTranslateY);
bool fontAntiAliased(const char *fontName, uint32_t pointSize, bool defaultValue = true);
const std::string &redAlertReadySound();
const std::string &redAlertSound();
const std::string &techPointAwardedSound();
std::string hudElementHotKeySlot(const char *elementName);
bool buttonHelp(const char *buttonAssetName, SimpleHelp &out);
bool buildQueueTabHelp(int queueType, bool subTab, SimpleHelp &out);
bool stanceButtonHelp(int stance, SimpleHelp &out);
const std::vector<std::string> &mainCommandBarButtonSlots();
const std::vector<std::string> &playerPowerSlots();
const std::vector<std::string> &unitAbilitySlots();
const std::vector<GroupSelectionSlotSet> &groupSelectionSlots();
const std::vector<HotKeyDefEntry> &debugHotKeys();
std::string generalHotKeySlot(const char *fieldName);
std::string telestratorDrawCursor();
void radarTelestratorDurations(float &sustainSec, float &fadeSec);

/// Map any RA3 MouseCursor asset name ("ClearGarrison", "Infiltrate_Energy", ...) to Mouse::MouseCursor
Mouse::MouseCursor engineCursorForRA3(const char *ra3CursorName);

/// UIMouseTacticalCommandSell (0xB11B70) & UIMouseTacticalCommandToggleSelfRepair (0xB11C80)
/// Returns engine MouseCursor INI name ("SellSoviet", "CantSellJapan", "DoRepair", "CantRepair")
std::string sellEngineCursorName(const char *faction, bool validTarget);
std::string lockedImageOf(const char *faction);	///< (A8DE80) the picture on a button that is not allowed; "" without one
std::string repairEngineCursorName(bool validTarget);

/// IDA 0xB107E0 (Attack), 0xB10E60 (Enter), 0xB110B0 (GetCrate), 0xB11160 (Dock), 0xB11200 (MineOre),
/// ForceMove, AttackMove: resolve tactical hover cursor in InGameUI::createCommandHint
bool resolveTacticalHintCursor(GameMessage::Type hintType, const Object *targetObj, Mouse::MouseCursor &outCursor);

/// IDA 0xB9A930 + 0x876D50: format a HotKeySlot's localized display label wrapped in TOOLTIP:HotKeyNameFormat ("(%s)")
/// using HOTKEY:Separator and HOTKEY:KEY_* string keys. Returns false if slot is unassigned or unknown.
bool formatHotKeySlot(const char *slot, UnicodeString &outText);
bool formatHotKeySlotUtf8(const char *slot, std::string &outUtf8);

/// Retail 1.12 0x00A8ACA0: scale UIMessageDisplay.Font.Size (768p reference pixels) to GDI 96-DPI point size
Int scaledMessageFontPointSize(Int displayHeight = 0);

} // namespace RA3TacticalUIData
