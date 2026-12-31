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
// TestSkirmish.h -- CustomSageEngine: start a skirmish from the command line.
//
// For testing games bigger than the setup screens can make (up to MAX_SLOTS slots,
// MAX_PLAYING_SLOTS of them playing) and for long unattended runs:
//
//   -skirmish <map>            map file (maps\x\x.map), part of a map's file name ('_'
//                              matches a space), or a number n: the first multiplayer map
//                              with at least n start positions.  Starts the game at once.
//   -skirmishAI <n>            AI opponents (default 1), hard
//   -skirmishTeams <k>         k teams, players dealt round robin (default: free for all)
//   -skirmishObservers <n>     extra observer slots (more Players than slots in use)
//   -skirmishObserve           the local player only watches
//   -skirmishSeed <n>          game seed (default 1234)
//   -skirmishReport <n>        every n logic frames, each playing player's buildings, other
//                              objects and money ([skirmish] lines on stderr)
//   -perfReport <n>            performance statistics every n logic frames and for the whole game
//                              ([perf] lines on stderr, see PerfStats.h)
//   -testLogicFps <n>          game speed in logic frames a second (30 = normal; with -renderFps the
//                              drawing keeps its own rate), e.g. to reach a late game state sooner
//   -testLogicFpsUntil <n>     ... until logic frame n, then the normal speed (to measure from there)
//   -noFPSLimit                (also in release builds) no frame rate limit: with -headless and AI
//                              players only, the game runs as fast as it can.  E.g. 30 minutes of 6v6:
//                              -headless -noFPSLimit -skirmish death_valley_12 -skirmishObserve
//                              -skirmishAI 12 -skirmishTeams 2 -perfReport 1800 -testQuitAtFrame 54000
//
// Test hooks (any game):
//   -testSaveAtFrame <n>       save the game as test_frame<n>.sav when logic frame n is reached
//   -testResaveAfterLoad       with -loadsave <x>.sav: save the loaded game again at once, as
//                              <x>_resave.sav (a load followed by a save must give the same data)
//   -testQuitAtFrame <n>       quit when logic frame n is reached
//   -testHangAtFrame <n>       stop responding at logic frame n (until killed): in a network game the
//                              others see the disconnect screen
//   -testScreen <Menus\x.wnd>  open this shell screen at once (on top of the main menu)
//   -testClick <x.wnd:Name> <n>  press that button at client frame n (e.g. ButtonSlotPage)
//   -testAction <a> <n>        in game, at logic frame n: "diplomacy" opens the diplomacy window,
//                              "endgame" leaves the game for the score screen
//   -multiInstance             allow several game instances on one machine (each has its own
//                              local address 127.0.0.<n>, for the LAN)
//   -lanTest host <n> <map>    LAN game by itself: open the LAN lobby, host a game on <map> (as for
//                              -skirmish), start it when <n> players (with the host) are in and ready
//   -lanTestAI <n>             with -lanTest host: also n hard AI players, in the first slots (so
//                              with 8 AI players, the players joining get slots 10-16)
//   -lanTest join              open the LAN lobby, join the first game listed, accept its options
//                              (R9.1) In Red Alert 3 mode the same through GameClient/RA3Lan.h (no WND screens): the
//                              map a file, a name (map_mp_2_feasel1) or a number; the computers hard and brutal by
//                              turns; slot i's faction Allies, Soviet, Japan by turns, with -skirmishTeams k its team
//                              i % k; the game's seed -skirmishSeed's
//   CSE_CRC_LOG=1              also print the logic CRCs of a game being played ("logic crc frame")
//   CSE_CRC_SECTIONS=1         print the CRC after each part of the logic CRC (objects, partition,
//                              every player, AI pathfinder/data/groups), to find the part that
//                              differs between a game and its replay
//   CSE_AIGROUP_TRACE=1        print every AI group created, with its callers (exe offsets for
//                              llvm-symbolizer) and the message it was created for
//   CSE_SKIRMISH_REPORT=1      also report games played back from replays
//
// The game is set up like one from the skirmish screen: random factions, colours and
// start positions are picked by GameLogic from the seed.  Information about the game
// (players, slot layout) is written to stderr, prefixed with [skirmish].
// ---------------------------------------------------------------------------

#pragma once

namespace TestSkirmish
{
	/// GameEngine::init, at the end: -skirmish
	void start();

	/// GameLogic::update, every frame (reads only; reports the game once it runs)
	void update();

	/// GameLogic::reset
	void reset();

	/// GameClient::update, every frame: the test hooks (save, resave after load, quit)
	void clientUpdate();
}
