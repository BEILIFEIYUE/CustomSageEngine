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
// RA3Tutorial.h -- CustomSageEngine (Red Alert 3, Tutorial Module):
//
// Front-end lesson catalogue and completion persistence (TutorialMapData:TutorialMaps,
// RA3Tutorial.ini in the user's data folder), plus the in-game tutorial / mission UI
// state shared between the map script engine (T2/T3) and the Lua TacticalHUD (T4):
//   - tutorial prompt text (NotificationPopUp: DISPLAY_TUTORIAL_TEXT / HIDE_TUTORIAL_TEXT)
//   - world-attached unit info boxes (ig_InfoBox: NAMED_SHOW_INFOBOX / NAMED_REMOVE_INFOBOX)
//   - 9-slice HUD gadget flashing and button disabling (igm_GadgetFlashStage:
//     FLASH_MOUSE_HUD_FIXED_ELEMENT, FLASH_UI_BUILD_BUTTON, FLASH_UI_UNIT_ABILITY_BUTTON,
//     FLASH_UI_PLAYER_POWER_BUTTON, and their DISABLE_* counterparts)
//   - mission objectives, intro/completed banners, radar markers, and pause-menu lines
//   - mission hotspots (TacticalMissionHotSpotPopUp: Lesson 6 Twinblade strike)
//   - Co-Op AI order panel (TacticalHUDCoOpAIOrderPanel: Lesson 6)
//   - cinematic presentation (letterbox with/without radar, fade to/from black,
//     input shield, HIDE_UI / SHOW_UI, radar VP6 video playback)
//   - UI propositions (UI_STATE_PROPOSITION_STATE) and UI script events
//     (PLAYER_TRIGGERED_SCRIPT_EVENT: WAYPOINT_MODE_ENTERED, CONTROL_GROUP_CREATED).
// ---------------------------------------------------------------------------

#pragma once

#include "Common/GameType.h"

#include <set>
#include <string>
#include <vector>

class AsciiString;
class RA3AptCanvas;

namespace RA3Tutorial
{

struct Lesson
{
	int index = 0;				///< 1..6 (1-based for Lua; 0..5 in TutorialMaps)
	std::string map;			///< VFS path ("data\\maps\\official\\tutorial_controls_smith\\tutorial_controls_smith.map")
	std::string titleKey;		///< CSF key ("MAP:TUTORIAL_CONTROLS_SMITH")
	std::string summaryKey;		///< CSF key ("APT:LESSONSUMMARY_1")
	std::string image;			///< PackedTextureImage / OnDemandTextureImage ("Tutorial1")
	bool completed = false;		///< completion star earned
};

struct InfoBox
{
	std::string key;			///< script object name (or "#<ObjectID>")
	ObjectID objectId = INVALID_ID;
	bool hasPos = false;
	Coord3D pos = {0.0f, 0.0f, 0.0f};
	std::string message;		///< CSF key or literal text
	std::string image;			///< optional PackedTextureImage ("AUA_Clearance_Upgrade1")
	unsigned expireFrame = 0;	///< 0 = until removed
};

enum ObjectiveStatus
{
	OBJECTIVE_HIDDEN = 0,
	OBJECTIVE_ACTIVE = 1,
	OBJECTIVE_COMPLETED = 2,
	OBJECTIVE_FAILED = 3,
};

/// where a mission objective or a hot spot is: an object, or a place on the map
struct MissionLink
{
	ObjectID objectId = INVALID_ID;
	bool hasPos = false;
	Coord3D pos = {0.0f, 0.0f, 0.0f};
	std::string category;		///< (0x4EA670, 0x4EA720: optional per-link category override)

	bool operator==(const MissionLink &other) const
	{
		return objectId == other.objectId && hasPos == other.hasPos && (!hasPos || (pos.x == other.pos.x && pos.y == other.pos.y));
	}
};

struct Objective
{
	std::string id;				///< mission objective ID ("Obj_1", ...)
	std::string title;			///< CSF key or literal title
	std::string description;	///< CSF key or literal description
	std::string category;		///< "Attack", "Protect", "Capture", "Build", "Move"
	bool bonus = false;
	ObjectiveStatus status = OBJECTIVE_HIDDEN;
	ObjectID objectId = INVALID_ID;
	bool hasPos = false;
	Coord3D pos = {0.0f, 0.0f, 0.0f};
	std::vector<MissionLink> links;	///< all its places (0x4EA670); objectId / pos: the last of them
	int ordinal = 1;			///< 1-based display number among shown objectives
	int activationOrder = 0;	///< monotonic 1-based order assigned when first shown
};

struct ObjectivePopup
{
	unsigned serial = 0;		///< monotonic popup ID (acknowledged via ackPopup)
	std::string objectiveId;
	std::string title;			///< banner header ("GUI:NEWPRIMARYTACTICALOBJECTIVE", "GUI:TACTICALOBJECTIVECOMPLETE", ...)
	std::string text;			///< objective title/summary shown in the banner
	std::string category;		///< "Attack", "Protect", "Capture", "Build", "Move"
	bool bonus = false;
};

struct HotSpot
{
	std::string id;				///< hotspot ID ("HOTSPOT:TwinbladeAttack", ...)
	std::string title;			///< CSF key or literal
	std::string description;	///< CSF key or literal
	bool visible = false;
	bool active = false;		///< true once the player clicked EXECUTE
	ObjectID objectId = INVALID_ID;
	bool hasPos = false;
	Coord3D pos = {0.0f, 0.0f, 0.0f};
	std::vector<MissionLink> links;	///< all its places (0x4E7100); objectId / pos: the last of them
};

struct AbilityRef
{
	std::string unitName;		///< script unit name ("" = any selected unit)
	ObjectID objectId = INVALID_ID;
	std::string command;		///< LogicCommand / CommandButton name ("Command_UnPackAlliedMCV", ...)
};

struct DisplayedTimer
{
	std::string key;			///< normalized timer/counter key
	std::string rawName;		///< raw script timer/counter name
	std::string labelKey;		///< CSF localized label ("SCRIPT:A01_TIMER_01")
};

struct DisplayedCounter
{
	std::string key;			///< normalized counter key
	std::string rawName;		///< raw script counter name
	std::string labelKey;		///< CSF localized label ("SCRIPT:A01_Javelin_Counter")
};

/// a countdown or a counter the scripts show, in the order they came (0xA92E60)
struct CounterRow
{
	std::string name;			///< the scripts', normalized
	std::string labelKey;
	std::string counterKey;		///< the scripts' counter it shows
	bool timer = false;			///< frames, shown as minutes and seconds
};

struct SubtitleLine
{
	std::string keyOrText;		///< CSF key ("<key>#<n>": the n-th part of a film's) or literal subtitle text
	unsigned addedMs = 0;		///< wall-clock timestamp when pushed (for smooth upward scroll)
	unsigned expireFrame = 0;	///< 0 = until cleared
};

struct State
{
	bool active = false;		///< true while a tutorial mission (or preview) is running
	int lesson = 0;				///< 1..6 when started from tutorial menu, 0 otherwise
	bool wasTutorial = false;	///< true after exiting a tutorial until the front end returns to tutorial menu
	int lastLesson = 0;			///< 1..6 of the tutorial just left

	std::string tutorialText;	///< current DISPLAY_TUTORIAL_TEXT string key/text ("" = hidden)
	std::string subtitle;		///< latest dialog subtitle CSF key or literal text ("" = hidden)
	unsigned subtitleExpireFrame = 0;
	std::vector<CounterRow> counterRows;
	std::vector<SubtitleLine> subtitleLines; ///< UISubtitleDisplay scrolling history (up to LineCount=8, HoldTime=20s)
	int nextObjectiveOrder = 1;
	std::vector<InfoBox> infoBoxes;

	std::set<std::string> flashElements;	///< lowercase fixed HUD element IDs
	std::set<std::string> flashBuilds;		///< normalized lowercase template names ("alliedpowerplant")
	std::vector<AbilityRef> flashAbilities;
	std::set<std::string> flashPowers;		///< normalized lowercase power names ("specialpowersatellitesweep")

	std::set<std::string> disabledElements;	///< lowercase fixed HUD element IDs
	std::set<std::string> disabledBuilds;	///< normalized lowercase template names
	std::vector<AbilityRef> disabledAbilities;
	std::set<std::string> disabledPowers;

	std::vector<Objective> objectives;
	std::vector<ObjectivePopup> popups;
	std::vector<HotSpot> hotSpots;

	bool letterbox = false;
	bool letterboxRadar = false;

	float fadeFrom = 0.0f;
	float fadeTo = 0.0f;
	unsigned fadeStartMs = 0;
	unsigned fadeDurationMs = 0;

	bool inputDisabled = false;
	bool uiHidden = false;
	bool uiShown = false;	///< (0xAB54F0) SHOW_UI after the bars came: the panel is there with them

	bool coopAIEnabled = false;
	std::string coopAIOrder = "normal";		///< "normal", "assault", "holdObject", "holdPosition"
	bool coopAIHasTarget = false;
	Coord3D coopAITargetPos = {0.0f, 0.0f, 0.0f};
	ObjectID coopAITargetObject = INVALID_ID;

	std::string radarMovie;					///< current/last radar movie name ("S00TH01")
	bool radarMoviePlaying = false;
	std::set<std::string> finishedVideos;	///< lowercase movie names finished in this mission

	std::set<std::string> propositions;		///< active UI_STATE_PROPOSITION_STATE names
	std::set<std::string> triggeredEvents;	///< PLAYER_TRIGGERED_SCRIPT_EVENT names fired

	bool countdownTimerDisplayEnabled = true;
	std::vector<DisplayedTimer> displayedTimers;
	std::vector<DisplayedCounter> displayedCounters;
	std::string militaryCaption;
	unsigned militaryCaptionExpireFrame = 0;		///< (0xA78170) as the scripts have it now: the milliseconds it still has, 0: it stays

	std::string requestedQueueTab;					///< SWITCH_TO_PRODUCTION_QUEUE_TAB (0x57E290)
	unsigned requestedQueueTabSerial = 0;
	std::string lastNewIntelEntryId;				///< ADD_TO_INTELL_DATABASE tactical popup
	unsigned newIntelPopupSerial = 0;
};

// --- Front-end catalogue & persistence ---
std::vector<Lesson> lessons(bool testFile = false);
bool setLessonCompleted(int index1Based, bool completed, bool testFile = false);
bool startLesson(int index1Based, AsciiString &why);
bool restartLesson(AsciiString &why);
void clearReturnToMenu();

// --- Frame & lifecycle hooks (RA3Game::update / reset) ---
void beginMission(int index1Based);
void update();
void onGameReset();

// --- Read access ---
const State &state();
State &savedState();			///< (saved games: RA3Scripts' ScriptStateSnapshot)
bool isActive();
bool wasTutorial();
float currentFadeAlpha();
bool isInputDisabled();
bool isHudElementDisabled(const char *elementId);
bool isHotKeySlotBlocked(const char *slot);
bool hasProposition(const char *name);
bool hasTriggeredEvent(const char *name);
bool hasFinishedVideo(const char *movieName);
/// as hasFinishedVideo, and it is not so again until the film has played again (0x573820)
bool takeFinishedVideo(const char *movieName);
bool isHotSpotActive(const char *id);

// --- Script / UI mutators (used by T3 script actions and T4 Lua hooks/tests) ---
void resetMissionState();
void setActive(bool on, int lesson1Based = 0);

void showTutorialText(const char *keyOrText);
void hideTutorialText();

void showSubtitle(const char *keyOrText, unsigned durationFrames);
void clearSubtitle();
/// the text of a film's part ("<key>#<n>") as UTF-8; false: it is not one
bool movieSubtitleText(const std::string &keyOrText, std::string &out);
bool hasVisibleSubtitles();
void showCounterRow(const char *name, const char *labelKey, const std::string &counterKey, bool timer);
void hideCounterRow(const char *name);
void drawCounterRows(RA3AptCanvas &canvas, float x0, float y0, float y1, unsigned int color);
void drawSubtitles(RA3AptCanvas &canvas, float x0, float y0, float x1, float y1, unsigned int color);

void showInfoBox(const char *key, ObjectID objectId, const Coord3D *pos, const char *message, float durationSec, const char *image);
void removeInfoBox(const char *key, ObjectID objectId = INVALID_ID);

void setFlashHudElement(const char *elementId, bool flash);
void setFlashBuildButton(const char *templateName, bool flash);
void setFlashAbilityButton(const char *unitName, ObjectID objectId, const char *commandName, bool flash);
void setFlashPowerButton(const char *powerName, bool flash);
void stopAllFlashing();

void setDisableHudElement(const char *elementId, bool disable);
void setDisableBuildButton(const char *templateName, bool disable);
void setDisableAbilityButton(const char *unitName, ObjectID objectId, const char *commandName, bool disable);
void setDisablePowerButton(const char *powerName, bool disable);

void defineObjective(const char *id, const char *title, const char *description, const char *category, bool bonus, bool initialActive = false);
void setObjectiveStatus(const char *id, ObjectiveStatus status, bool emitPopup = true);
void setObjectiveCategory(const char *id, const char *category);
void linkObjectiveObject(const char *id, ObjectID objectId);
void linkObjectivePosition(const char *id, const Coord3D &pos);
void unlinkObjective(const char *id);
void ackPopup(unsigned serial);

void defineHotSpot(const char *id, const char *title, const char *description);
void setHotSpotVisible(const char *id, bool visible);
void setHotSpotActiveness(const char *id, bool active);
void linkHotSpotObject(const char *id, ObjectID objectId);
void linkHotSpotPosition(const char *id, const Coord3D &pos);
void unlinkHotSpot(const char *id);
/// one place more or less, the others stay; nothing for an id the map does not have (0x4DFC60, 0x4E7200)
void setObjectiveLink(const char *id, const MissionLink &link, bool on);
/// (4EA7D0, E1) each objective linked to that object is linked to this one now, the last of its places
void replaceObjectiveObject(ObjectID was, ObjectID now);
void setHotSpotLink(const char *id, const MissionLink &link, bool on);
/// 0x4F5F50: seen or not, its activation stays
void showHotSpot(const char *id, bool visible);
bool activateHotSpot(const char *id);
void deactivateHotSpot(const char *id);

void showCountdownTimer(const char *timerName, const char *labelKey);
void hideCountdownTimer(const char *timerName);
void setCountdownTimerDisplayEnabled(bool enabled);
void showCounter(const char *counterName, const char *labelKey);
void hideCounter(const char *counterName);
void showMilitaryCaption(const char *keyOrText, float durationSec);

void setLetterbox(bool on, bool withRadar);
void fadeToBlack(float seconds);
void fadeInFromBlack(float seconds);
void setFadeImmediate(float alpha);
void setInputDisabled(bool disabled);
void setUIHidden(bool hidden);

void setCoopAIEnabled(bool enabled);
void setCoopAIOrder(const char *order, const Coord3D *pos = nullptr, ObjectID targetObj = INVALID_ID);

void playRadarMovie(const char *movieName);
void notifyMovieFinished(const char *movieName);

void setProposition(const char *name, bool on);
void triggerScriptEvent(const char *name);
void clearScriptEvent(const char *name);

void requestProductionQueueTab(const char *tabName, int tabIndex);
void pushNewIntelPopup(const char *entryId);
void ackNewIntelPopup(unsigned serial);

/// Canonical lowercase helper stripping optional "RA3_" prefix for template/power matching
std::string normalizeName(const char *name);

} // namespace RA3Tutorial
