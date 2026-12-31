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
// RA3GameAPI.h -- CustomSageEngine (Red Alert 3, R7.5): the game as the interface's Lua scripts see it: the native module
// `game` (GameClient/RA3UI.h opens it with `apt`).
//
// What the scripts read is the game's state as it is now (nothing is changed by reading); what they do goes to the logic
// as the local player's GameMessages (GameLogic/RA3Commands.h), carried out a frame later, so the interface never
// changes the logic directly and replays and network games stay in step. Objects are numbers (their ObjectIDs);
// templates, upgrades, powers and protocols are their engine names ("AlliedPowerPlant", "RA3_Upgrade_AlliedTech2",
// "RA3_SpecialPowerSatelliteSweep", "PlayerTech_Allied_SatelliteSweep"); places are x, y of the map; angles degrees.
//
// State:
//   game.inGame() -> bool              game.frame() -> logic frame         game.localPlayer() -> player index
//   game.player([index]) -> { index, name, side, money, powerProduced, powerConsumed, rank, rankPoints,
//                             rankPointsNext, protocolPoints, threat, threatMax (R7.6), threatLevel, radar, active,
//                             spellBook, color (R7.6: ARGB), defeated, human, observer }
//   game.players() -> { player, ... }  (the playable ones)
//   game.object(id) -> { id, template, owner, x, y, z, angle, health, maxHealth, structure, infantry, vehicle,
//                        aircraft, ship, turretAngle, turretPitch (R10.16: its main turret's, degrees to the hull),
//                        weapon, weaponSlot (R10.16: the weapon it uses now), underConstruction, constructed (0..100), selling, sellable (R10.14: not NOT_SELLABLE), onWater (R7.8: its
//                        OVER_WATER condition: a building floating on the sea), veterancy (0..3),
//                        contained (how many inside), stance (a unit's: "GUARD", "AGGRESSIVE", "HOLD_POSITION",
//                        "HOLD_FIRE"; R7.6), displayName (R7.6), powers = { { name, ready (0..1), readyIn (frames),
//                        usable (R7.6: its player may use it) }, ... }, refinery (R10.11: the game's KindOf REFINERY),
//                        shroud (R10.11: "clear", "fogged", "shrouded" for the local player), canReverse, reversing
//                        (R11.3: its locomotor can drive backwards for the reverse move order; it is doing so), rallyX,
//                        rallyY (R11.3: a building's rally point) }
//   game.objects{ template =, owner =, x =, y =, radius = } -> { id, ... }   (all of them alive, filtered)
//   game.canEnter(unit, target) -> bool   (R10.11: whether the unit may get into it now, as the player orders it)
//   game.selection() -> { id, ... }    (what the local player has selected)
//   game.commands(id) -> { { kind = "unit"|"building"|"upgrade", name, cost, available, why, queue, image }, ... }
//                        its command set (R7.6: a unit's or building's build queue -- its page -- and button image)
//   game.queue(id) -> { { kind = "unit"|"upgrade", name, progress (0..1), held }, ... }  a factory's queue
//   game.construction(id) -> { { queue, name or nil, progress (0..1), ready, held }, ... }  a construction yard's
//   game.protocols([player]) -> { { name, bought, canBuy, cost, unlocked, needs = { protocol, ... } }, ... }
//                        (Red Alert 3's PlayerTech sciences; R7.6: unlocked: the ones it needs are bought)
//   game.hasUpgrade(id, upgrade) -> bool   (an object upgrade: the object's; a player upgrade: its player's)
//   game.pick(x, y) -> { x, y, z (the ground there), object (what selectable is there) }   (R7.6: a window point;
//                        R7.8: on the sea where it is over the ground: z its height, water = true)
//   game.toScreen(x, y [, z]) -> wx, wy (the window point of a place; nil: not in view)   (R7.6; no z: the ground's
//                        height, R7.8: the sea's where it is over the ground)
//   game.template(name) -> { name, displayName, cost, buildTime (seconds), queue (MAIN_STRUCTURE, OTHER_STRUCTURE,
//                            INFANTRY, VEHICLE, AIRCRAFT, WATERCRAFT), image, portrait, structure, infantry, vehicle,
//                            aircraft, ship, placementAngle (R10.12: degrees, how it stands when it is put down:
//                            PlacementViewAngle) }   (R7.6; cost and time: the local player's)
//   game.canPlace(yard, name, x, y [, angle]) -> true, or false and why  (R7.6: would place put it down there)
//   game.ground(x, y) -> z, waterZ   the ground's height there, the sea's when there is water over it (else nil) (R7.8)
//   game.ghost(name, x, y [, angle [, placeable]]) -> true, or false and why   what is being placed, drawn there
//                        see-through (red when not placeable); game.ghost() takes it away   (R7.8; not the game's)
//   game.snap(name, x, y [, angle]) -> x, y   (R10.12) where a building put down there goes: on Red Alert 3's grid,
//                        its footprint over whole cells (RA3PlacementGrid; turned as it stands, PlacementViewAngle:
//                        game.template(name).placementAngle)
//   game.grid(yard, name, x, y [, angle [, placeable]]) -> { cells, footprint, blocked, footprintBlocked }   (R10.12)
//                        Red Alert 3's placement grid shown on the ground around the building there (as snapped):
//                        how many cells, how many under it, how many of those around it and of those under it may not
//                        be built on; game.grid() (and game.ghost()) take it away
//   game.aimCursor(power) -> whether it has one   (R10.15) a player power's radius cursor on the ground under the
//                        mouse while it is aimed (RA3AimCursor: its PlayerPowerButtonTemplate's RadiusCursor, the power's
//                        RadiusCursorRadius); game.aimCursor() takes it away
//   game.commandMode(name, on) -> { forceAttack, waypoint, forceMove }   (R11.3) the click modes of the game's command
//                        translator: the right click on the world force attacks, adds a waypoint, force moves;
//                        game.commandMode() only tells
//   game.rallyMarkers({ {x, y}, ... }) -> how many   (R11.3) Red Alert 3's RallyPointMarker flags there (drawn only, the
//                        local player's colour); game.rallyMarkers({}) takes them away
//   game.lookAt(x, y)   the camera over a place (R7.6; the view, not the game)
//   game.radarToWorld(wx, wy, x0, y0, x1, y1) -> x, y   the place under a window point of the radar drawn in that
//                        rectangle of the window (nil: outside the map's picture)   (R7.6)
//   game.timers() -> { { object, owner, power, image, ready (0..1), readyIn (frames), seconds }, ... }  the countdowns
//                        shown to all (the superweapons' powers), every player's   (R7.6)
//   game.pause(on) -> true, or false and why   the game stopped (or going again) while the interface shows its pause
//                        menu: only against the computer (R7.6; the input goes on, the interface takes it)
//   game.paused() -> bool
//   game.mode() -> "shell" (no game: the front end), "loading", "game"   (R7.7)
//   game.launch() -> { scenario, skirmish (a map), replay, map, headless }: how the game was started (R7.7)
//   game.maps() -> { { file, name, title, players, official, preview (its picture's file), starts = { { x, y }, ... }
//                    (the start positions on the picture, 0..1 from its top left) }, ... }  the multiplayer maps (R7.7)
//   game.factions() -> { { template, name, side, label, image }, ... }  the playable factions, then random (template -1)
//                    and the observer (-2): the skirmish screen's (R7.7)
//   game.colors() -> { { color (0xRRGGBB), label }, ... }  the players' colours (index - 1: startSkirmish's) (R7.7)
//   game.personalities() -> { { name, label (a string key), sides = { "Allies", ... } }, ... }  the skirmish AI's
//                    commanders (R7.7)
//   game.skirmishRules() -> { money = { amount, ... }, defaultMoney }  (R7.7)
//   game.loadInfo() -> { map, preview, players = { { slot, name, team (0 none), faction, side, color, progress (0..100), human,
//                    observer, local }, ... } }  the game being loaded: its load screen's (R7.7)
//   game.postgame() -> nil (no game yet), or { over, map, length (seconds), every (seconds between samples), times
//                    (seconds: when each sample was taken), players =
//                    { { slot, name, faction, side, template, image, color, team, local, human, won, defeated,
//                    defeatedAt, stats = { unitsBuilt, unitsLost, unitsKilled, structuresBuilt, structuresLost,
//                    structuresKilled, structuresCaptured, moneyEarned, moneySpent }, units, structures, money (samples:
//                    alive, alive, earned) }, ... } }  how the last game went: the statistics after it (R7.7)
//   game.options([begin]) -> { [id] = { id, group, kind ("list", "slider", "check"), labels, value (a list's entry from
//                    1), saved, min, max, step, enabled, afterRestart }, ... }  Red Alert 3's settings (its options screen,
//                    GameClient/RA3Options.h); begin: as saved again  game.setOption(id, value)  game.saveOptions()
//                    game.cancelOptions()  game.defaultOptions(group)  game.version() (R7.7)
//   game.music(event) -> true / false  the shell's music (Shell_PlayMusic: MenuTrack, StatsWinTrack ...; nothing when it
//                    plays already; "" stops it)  game.musicEvent(event) runs an event whatever plays (SetPlayerSoviet ...)
//                    game.musicState() -> { event, node, sample, seconds, queued, played, output }  (R7.7,
//                    GameClient/RA3Music.h)
//   game.testDefeatEnemies() -> n  (tests only: a script given with -ra3ui) what keeps the local player's enemies in the
//                    game dies at once (the computer players do not play yet); not a command: never in a real game (R7.7)
//   Replays (R7.8; the user's Replays folder, as Zero Hour's replay menu): game.replays() -> { { file (without .rep),
//                    last (the last game's), name, map, mapName, date, time, seconds, players, playable }, ... }
//                    game.playReplay(file), game.saveReplay(name) (the last game's kept as <name>.rep),
//                    game.deleteReplay(file) -> true, or false and why; game.replay() -> { file, frame, frames,
//                    fastForward } while one is played back, else nil; game.fastForward(on) (played as fast as it can)
//   game.resources() -> { privateMB, handles, gdi, user (the process's), textures, buffers, gpuUsedMB, gpuMB,
//                    pipelines (the renderer's; nil without one) }  what is held now: long runs must not grow (R7.8 (5))
//   game.snapshot(name)  (tests, R7.8 (6)) the next frame shown is saved as <VK8_DUMP_DIR>\<name>.bmp
//   The debug mode (R10.13, GameClient/DebugMode.h): game.debugMode([on]) -> on   game.debugOptions([{ cells, paths,
//                    buildings, selectedOnly }]) -> the options   game.debugPause(on), game.debugStep([frames]) -> true, or
//                    false and why   game.debugText() -> what its window shows   game.debugDrawn() -> { objects, cells,
//                    goalCells, pathPoints, buildingCells } (what the overlay drew last)   game.debugWindowShot(name) (its
//                    window saved as <VK8_DUMP_DIR>\<name>.bmp)
//   game.result() -> "victory", "defeat", "gameover" (an observer's) or nil: how the game has ended for the local player
//                        (R7.6)
//   game.powerButton(power) -> { image, title, description, typeDescription, targets (places to pick: 0 none) }
//   game.protocolButton(protocol) -> { image, title, description, typeDescription }
//   game.protocolStore(faction) -> { { protocol, ... }, ... }  the store's rows ("Allies", "Soviet", "Japan")
//                        (R7.6: Red Alert 3's interface data, GameClient/RA3UIData.h; texts are string keys)
//   game.abilities(id) -> { { command, type ("SPECIAL_POWER", "EVACUATE", ...), target ("position", "object" or nil),
//                        power, upgrade, object, toggle, buttons = { button, ... } (a toggle: one for each state),
//                        image, ready (0..1), readyIn (frames), usable, state (a toggle's: 1, 2, ...) }, ... }
//                        an object's own commands (its Red Alert 3 command set) (R7.6)
// The local network (R9.2; GameClient/RA3Lan.h: Zero Hour's LAN protocol; true, or false and why):
//   game.lan.open() (into the lobby)  game.lan.close()  game.lan.isOpen()  game.lan.name()  game.lan.setName(name)
//   game.lan.players() -> { { name, ip }, ... }  (the lobby's)
//   game.lan.games() -> { { name (its host's), map (file), ip, players, open, inProgress }, ... }
//   game.lan.host()  game.lan.join(index (of games()))  game.lan.chat(text)  game.lan.leave()
//   game.lan.setup() -> nil (not in a game's setup), or { name, map, money, host (we are its host), localSlot, starting
//                    (the host's countdown runs), slots = { { state ("open", "closed", "player", "easy" .. "brutal"), name,
//                    personality, faction, color, team, position (as startSkirmish's: -1 random / none), local, accepted,
//                    hasMap, ip }, ... (16) } }
//   the host's: game.lan.setMap(map)  game.lan.setMoney(n)  game.lan.setSlot(slot, state [, personality])
//               game.lan.setSlotOptions(slot, { faction, color, team, position })  (its own, a computer's; missing:
//               unchanged)  game.lan.start()  game.lan.setSeed(n) (tests)
//   the others': game.lan.setMine{ faction, color, team, position } (asked of the host)  game.lan.accept()
//   game.lan.events() -> { { kind ("lobby", "created", "joined", "joinFailed", "changed", "left", "hostLeft", "chat",
//                    "timer", "start", "error"), player, text, chatType ("normal", "emote", "system"), seconds }, ... }
//                    what happened since the last call
// Commands (true if posted, else false and why):
//   game.build(yard, name)  game.cancelBuild(yard, name)  game.place(yard, name, x, y [, angle])
//   game.placeWall(yard, name, x1, y1, x2, y2)  game.hold(id, name, onHold)  game.produce(factory, name [, count])
//   game.cancelProduce(factory, name)  game.research(id, upgrade)  game.cancelResearch(id, upgrade)
//   game.sell(id)  game.repair(id)  game.stance(id or { ids }, "AGGRESSIVE"|"GUARD"|"HOLD_POSITION"|"HOLD_FIRE")
//   game.power(source, power [, target | x, y [, angle]])  game.rally(id, x, y)  game.buyProtocol(name)
//   game.select({ ids })  game.move(x, y)  game.attackMove(x, y)  game.attack(target)  game.stop()  game.enter(target)
//   game.evacuate()     (the orders are for what game.select chose)
//   game.forceAttack(target)  game.forceAttackGround(x, y)  game.forceMove(x, y)  game.addWaypoint(x, y)
//   game.reverseMove(x, y)   (R11.3, for what game.select chose: the ones that can drive backwards do so)
//   game.exitGame()     (R7.7) leaves the game for the front end (the pause menu's "quit"; R9.3: in a network game the
//                       local player gives up first, its things destroyed, and the others go on)
//   game.network() -> nil (not a network game), or { disconnect (the disconnect screen is wanted: someone is not heard
//                       from), players = { { row, name, seconds (until dropped), votes }, ... }, router (seconds: waiting
//                       for a new packet router) }  (R9.3)
//   game.networkQuit()  (R9.3) the disconnect screen's quit: out of the network game
//   game.chat(text [, allies])  (R9.3) said to everyone in the network game (or the allies); the lines come back as
//                       the game's messages: game.messages() -> { { text, color, frame }, ... } (shown now, newest first)
//   game.startSkirmish{ map (file or name), money, slots = { { state = "player"|"easy"|"medium"|"hard"|"brutal"|
//                       "closed", faction (template), color (from 0; -1 random), team (from 0; -1 none), position
//                       (from 0; -1 random), personality }, ... } }   (R7.7) a skirmish starts (Common/RA3Game.h)
//   Tutorial (Common/RA3Tutorial.h):
//     game.tutorials([test]) -> { { index (1..6), map, titleKey, summaryKey, title, summary, image, completed }, ... }
//     game.setTutorialCompleted(index, completed [, test]) -> bool
//     game.startTutorial(index) -> true, or false and why   game.restartTutorial() -> true, or false and why
//     game.tutorial() -> { active, lesson, wasTutorial, lastLesson, tutorialText, infoBoxes, flashes, disabled,
//                          objectives, popups, hotSpots, letterbox, letterboxRadar, fadeAlpha, inputDisabled, uiHidden,
//                          coopAIEnabled, coopAIOrder, radarMovie, radarMoviePlaying, propositions, events }
//     game.clearTutorialReturn()   game.ackTutorialPopup(serial)   game.setTutorialProposition(name, on)
//     game.triggerTutorialEvent(name)   game.activateHotSpot(id)   game.setCoopAIOrder(order [, x, y, object])
//     game.tutorialConfigure(spec) (for -ra3ui tests and UI preview)
//   Profiles, Career Statistics, Video Archive & Credits (Common/RA3Profile.h):
//     game.profiles([test]) -> { name, ... }               game.currentProfile([test]) -> name
//     game.addProfile(name [, test]) -> true | false, whyKey
//     game.setCurrentProfile(name [, test]) -> true | false, whyKey
//     game.deleteProfile(name [, test]) -> true | false, whyKey
//     game.careerStats([mode [, test]]) -> { { labelKey, label, type, summary, soviet, allies, japan }, ... }
//     game.recordCareerMatch(spec [, test]) -> bool
//     game.movieArchive([faction]) -> { { faction, index, progressLock, fileName, file, files, image, titleKey,
//                                         descriptionKey, title, description, unlocked }, ... }
//     game.startCredits()   game.stopCredits()   game.scrollCredits(delta)
//     game.credits() -> { active, offset, totalHeight, lineCount, speed, scrollDown }
//   Campaign UI & Progress (Common/RA3Profile.h; front-end UI only, does not launch 3D maps):
//     game.campaigns() -> { { faction, displayNameKey, displayName, finalMovieName, finalMovieFiles, missions = {
//                           { id, index, displayNameKey, displayName, shortDisplayNameKey, shortDisplayName,
//                             overviewTalkingHead, talkingHeadFile, talkingHeadFiles, overviewBackground, briefingFLA,
//                             briefingSummaryKey, briefingSummary, mapName, mapPreview, objectiveKeys, objectives,
//                             introMovieName, introMovieFile, introMovieFiles, commanders = {
//                             { portrait, nameKey, name, personality, descriptionKey, description, faction }, ... } }, ... } }, ... }
//     game.campaignState([test]) -> { profile, faction, mission, difficulty, sovietMission, alliesMission, japanMission,
//                                     sovietUnlocked, alliesUnlocked, japanUnlocked, hasContinue, launchCount,
//                                     lastLaunchedFaction, lastLaunchedMission, lastLaunchedDifficulty }
//     game.setCampaignState(spec [, test]) -> bool   (spec: { faction, mission, difficulty, hasContinue, markLaunched })
//     game.campaignSaves([test]) -> { { id, name, faction, mission, missionName, difficulty, time, date }, ... }
//     game.saveCampaignSlot(name, faction, mission, difficulty [, test]) -> bool
//     game.deleteCampaignSave(idOrName [, test]) -> bool
//     game.movieSubtitles(movieName) -> { { startTime, endTime, text }, ... }
//     game.showSubtitles() -> bool
// ---------------------------------------------------------------------------

#pragma once

#include "GameClient/RA3UIData.h"

#include <vector>

struct lua_State;
class Object;

namespace RA3GameAPI
{
/// registers the global table `game` in the state
void open(lua_State *L);
}

/// (R10.12) Red Alert 3's placement grid (its UIDecalGrid): while a building is being placed, the cells of the ground
/// around it, each drawn with the texture DecalBuildableSegment (RA3ModelDraw::renderPlacementGrid): under it green
/// where it may be put down, red where not (PrimarySettings), around it grey where the player may build, dark red where
/// not (SecondarySettings). The cells are squares of CELL units along the grid's axes, the map's turned by ANGLE (as the
/// buildings stand: PlacementViewAngle 315, 225, -45 degrees; the original's grid runs along their sides); a building's
/// footprint covers whole cells (game.snap). Set by game.grid (the interface only: nothing of the game's logic).
/// (R10.15, the user's issue 19) the radius cursor of what is aimed now (a player power's: RA3UIData::powerRadiusCursor),
/// drawn on the ground under the mouse (RA3ModelDraw::renderRadiusCursor); set by game.aimCursor(power), none again by
/// game.aimCursor()
class RA3ObjectFilter;
class RA3SpecialPowerTemplate;
enum ObjectID CPP_11(: Int);
namespace RA3AimCursor
{
const std::vector<RA3UIData::DecalComponent> &components();
float radius();     ///< the power's RadiusCursorRadius

/// (2026-10-29) the mouse cursor meanwhile (RA3UIData::powerAimCursors: the engine's cursors, Mouse::MouseCursor): `valid`
/// over what the power can be aimed at, `invalid` elsewhere in the world; what that is (TARGET_*: a place, an object, either;
/// an object's relationship to the player: the LogicCommand's NEED_TARGET_ENEMY/NEUTRAL/ALLY_OBJECT bits 0..2, none: any).
/// Over the interface the interface's own. InGameUI asks pointer() each time it sets the cursor; -1: no aim
enum Target { TARGET_POSITION = 0, TARGET_OBJECT = 1, TARGET_EITHER = 2 };
/// (2026-10-30) `filter`: the power's ObjectFilter (RA3SpecialPowerTemplate::getRA3ObjectFilter), when it has one: over an
/// object it decides (from the first one selected), not `relations`
void setPointer(int valid, int invalid, int target, unsigned relations, const RA3ObjectFilter *filter,
                const RA3SpecialPowerTemplate *powerTmpl = nullptr, ObjectID sourceID = (ObjectID)0);
/// (0xB0ED90, 0xB114A0) an order's beacon is aimed (AIBeaconType; -1: none): its own cursors, and the circle of the partner's
/// personality for that beacon where it would stand
void setBeacon(int type, float radius);
/// (0xB115E0) whether the beacon aimed at it goes on the object, or (nullptr) on the ground
bool beaconTakes(const Object *obj);
/// the cursor for what is under the mouse (hovered: the drawable's object, nullptr none; worldPos: terrain/water aim point), -1 when nothing is aimed
int pointer(const Object *hovered, const Coord3D *worldPos = nullptr);
bool aiming();
/// Retail 1.12 CanAffectObjectFilter target highlight while aiming (0x00AB2450 / 0x00709FD0): returns RA3Render::OUTLINE_* or 0
unsigned highlightOutlineFor(const Object *obj);
/// CustomSageEngine (E262 12-14: the tester's report 8, E3: the original draws no mouse cursor while a building is being placed) a building's
/// ghost (game.ghost) or a wall line's (game.wallGhost) is shown: InGameUI::setMouseCursor takes Mouse::NONE over the world (over
/// the interface its own. Not found where the original puts it away: B14050's mode has B0FD30 and B11FA0 -> B116C0, its drag B13540
/// and B13560, none does). Never under CSE_RA3_PLACE_HIDE_POINTER_OLD=1
bool placing();
}

namespace RA3PlacementGrid
{
const float CELL = 30.0f;
const float ANGLE = 0.785398163f;   ///< 45 degrees
enum Kind { NEAR_FREE = 0, NEAR_BLOCKED = 1, FOOT_FREE = 2, FOOT_BLOCKED = 3, WALL = 4 };
struct Cell
{
	float u, v;              ///< its corner nearest the origin, along the grid's axes (multiples of CELL): in the map
	                         ///< x = u cos ANGLE - v sin ANGLE, y = u sin ANGLE + v cos ANGLE
	short gi = 0, gj = 0;    ///< logic 30-unit grid cell indices (i, j) for 2x2 DecalBuildableSegment quadrant UV
	unsigned char kind;      ///< Kind
};
/// the cells shown now (none: no grid)
const std::vector<Cell> &cells();
/// changes whenever the cells are set again
unsigned version();
/// CustomSageEngine (rules 4, E273 12-18, BUILD_RANGE_FRAME: R52-30 = R52C-1 / -2 / -3 + R51-36, ACDC70 / B109E0 / AA2FC0, E1 + E2)
/// mode 0 = BuildTexture (ProjectedBuildabilityInfo union), mode 1 = DefenseTexture (same-WeaponCategory base defense / invisibility range)
struct RangeCircle
{
	float x = 0.0f, y = 0.0f, r = 0.0f;
	int mode = 0;
};
void rangeCircles(std::vector<RangeCircle> &out);
struct RangeBox
{
	int ilo = 0, jlo = 0, ihi = 0, jhi = 0;
	float baseZ = 0.0f, heightVar = 50.0f;
};
void rangeBoxes(std::vector<RangeBox> &out, float &outGridTx);
bool buildCloudBoxAddOn();
bool footprintExitGridOn();
}

/// CustomSageEngine (rules 4, base package 1 / M-43; claude_docs/base1_1123.md) Red Alert 3's placement assistance, the interface's only
/// (nothing of the game's logic: the place and the angle go out in the player's command, as the original's player sends
/// them). While a building is being placed (game.placementHints) each object with AssistedPlacementInfoBehavior (the ore
/// nodes) shows a hint (AA31C0, IDA r27 sm27.c, E1: its transform x SuggestedOffset, facing the node, through 544E30 / 544E40;
/// the first HintObject the player and the building take, 6E0740; none where an object PlacementRestriction takes is near,
/// 71BC40), and game.snap takes a cursor's point as the original's B126E0: the footprint's corner on the logic's 30-unit grid
/// (544E40 = 4E0720 / 4DC9E0, E2; CSE_RA3_PLACE_CORNER_OLD=1: its centre, RA3BuildabilityGrid::snapToGrid, as before), then the
/// first hint within the building's SnappingDistance (3D) gives the place and the angle (A867A0, IDA r38 B R38-12, E2; the
/// building needs an AssistedPlacementBehavior: the refineries). CSE_RA3_ASSIST_PLACE_OLD=1: no hints, as before. Rules 4 only
class Player;
class ThingTemplate;
namespace RA3PlacementAssist
{
struct Hint
{
	const ThingTemplate *hint = nullptr;   ///< what is shown there (the HintObject's HintDisplayObject)
	unsigned node = 0;                     ///< the object whose AssistedPlacementInfoBehavior made it (its id)
	Coord3D pos;                           ///< where (z: the node's transform's)
	float angle = 0.0f;                    ///< facing the node, 45 + 90 k degrees
	float opacity = 1.0f;                  ///< HintOpacity
	bool shaders = false;                  ///< HintUsesShaders
};
/// the hints are made (rules 4, CSE_RA3_ASSIST_PLACE_OLD not 1)
bool on();
/// the cursor's footprint corner goes on the grid (rules 4, the grid rule, CSE_RA3_PLACE_CORNER_OLD not 1)
bool cornerOn();
/// AA31C0: the hints for that player placing that building, in the original's table order (the nodes', each one at most)
void build(const ThingTemplate *placed, const Player *player, std::vector<Hint> &out);
/// 544E30 (4D6180): the angle to the nearest of 45 + 90 k degrees, in (-pi, pi]
float snapAngle(float a);
/// 544E40 (4E0720): the place moved so that the footprint's (+major, +minor) corner, turned by angle, is on the grid
void snapCorner(const ThingTemplate *t, Coord3D &pos, float angle);
void snapCornerWithScaleForTest(float majorR, float minorR, float assetScale, Coord3D &pos, float angle);
/// A867A0: the first hint within the building's SnappingDistance (3D): its place and angle; false: none
bool snapToHint(const ThingTemplate *placed, const std::vector<Hint> &hints, Coord3D &pos, float &angle);
/// B126E0, what game.snap does with a cursor's point (x, y; z made here: the ground, or the sea over it): the grid, then the
/// hints (the table game.placementHints made for that building, else one made now); true: on a hint
bool cursor(const ThingTemplate *placed, const Player *player, Coord3D &pos, float &angle);
/// game.placementHints: the local player's hints for placing that building shown (see-through drawables of no object);
/// nullptr: none shown. How many
int show(const ThingTemplate *placed);
/// (BASE1-6) a drag turns the building being placed (rules 4, the grid rule, CSE_RA3_PLACE_DRAGROT_OLD not 1)
bool dragOn();
/// (rules 4, terrain package, BASE1-6: the user's decision of 11-27 23:51; IDA round 40 R40D-14, E2: B129E0 has no distance gate)
/// whether a move of dx, dy pixels from where the building being placed was pressed turns it: any move (atOnce: the release
/// turns it once more, the original's B0F0B0); CSE_RA3_DRAG_START_OLD=1: 6 pixels or more, as before; client only
bool dragStarts(double dx, double dy, bool *atOnce = nullptr);
/// B129E0 (E2): the building at pos turned toward the ground point to: the angle (fpatan) through 544E30, pos through 544E40
/// again, then A867A0 (on a hint: its place and angle); true: on a hint. pos.z made here (the ground, or the sea over it)
bool rotate(const ThingTemplate *placed, const Player *player, Coord3D &pos, const Coord3D &to, float &angle);
}


/// CustomSageEngine (rules 4, terrain package R40C-1; claude_docs/terrain_1128.md) the placement grid game.grid makes, its cells judged
/// (the scenarios' placegrid)
namespace RA3PlacementGrid
{
/// a cell: the logic's cell (i, j), its verdict (RA3BuildabilityGrid::cellVerdicts, what stands in it added: 0 good, 1 refused,
/// 2 the slope, 3 out of range; -1 not known: the old grid), how it is drawn (Kind; -1 not drawn: its centre off the map), a
/// footprint cell or not
struct Judged
{
	int i = 0, j = 0;
	int code = -1;
	int kind = -1;
	bool foot = false;
};
/// the grid game.grid makes for that building there for that player (ok: whyNotHere's answer, the old grid's footprint
/// colour), its cells in their order; false: the old grid (CSE_RA3_GRID_CELLCHECK_OLD=1, or not rules 4): its cells' (i, j)
/// and kind only
bool judge(const ThingTemplate *t, Player *player, const Coord3D &at, float angle, bool ok, std::vector<Judged> &out);
}

/// CustomSageEngine: the saved games of Red Alert 3's front end (game.savedGames, game.loadSavedGame)
namespace RA3SavedGames
{
/// (once a frame) goes on with the saved game the front end asked for
void loadAsked();
}
