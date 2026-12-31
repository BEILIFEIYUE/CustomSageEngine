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

// LogicSwitch.h -- CustomSageEngine (net0, P0-7 of the network test plan, claude_docs, the network readiness note of 11-05): the game logic's
// test switches.
//
// A logic switch is an environment variable that changes what the game logic does, and so the CRC: the *_OLD, *_OFF and
// *_ON switches and the value switches such as CSE_RA3_BRIDGE_CLEARANCE=<v>. They are read through CSE_LOGIC_ENV("NAME")
// (a literal name) or ggcLogicEnv(name) (a name in a variable), not through getenv. Diagnostic switches (logs, traces,
// dumps, reports: CSE_CRC_LOG, CSE_HANG_DUMP, CSE_CRASH_TRACE...) and the drawing's own switches are still plain getenv;
// the list of which is which: ~/p2tools/net0/classify.py.
//
// In a network game, and in the replay of one (the replay's header says it was a LAN or internet game), every logic
// switch reads as not set: the defaults, the same on every machine. The first time a game finds one set it says so,
// once per switch: "[switch] CSE_RA3_X=1 ignored in a network game". Single-player games, skirmishes, the scenario tool
// and the replays of those read the switches as before.
//
// Each read site keeps what it read for the game it is in: startGame (GameLogic::tryStartNewGame, before the game reads
// anything) starts a new generation, and each site reads again at its first use in it. So a switch read in a skirmish
// does not stay on in a network game started later by the same program (a `static const Bool x = getenv(...)` kept its
// first answer for good; those are plain consts now, read through their site, which is as cheap).
//
// What was made from a switch outside a network game cannot be undone by that: the import of the game's data when the
// program starts (Common/System/SageObjectImport.cpp), the logic frame rate (BIGFileSystem.cpp), a map's objects kept from
// an earlier game. So every logic switch this program has read as set goes into fingerprint(), and the LAN join check
// (LANAPIhandlers.cpp, SAGE games) compares the fingerprints: a player who has used a logic switch cannot join a host who
// has not (or another one), and is told which; start the game again without it.
//
// For tests on one machine, CSE_NET_ALLOW_SWITCHES=1 lets network games read the switches. It goes into the fingerprint
// with every CSE_* / RA3_* variable set that is not a log, trace, dump or report, so the join check refuses a player whose
// variables are not the host's: in practice it only works for a local multi-instance test (all instances started from the
// same environment). The rules' own switches (CSE_RULES_ON / OFF, CSE_FSM_ONLY, CSE_FSM_CRC_OFF, CSE_RA3_BRIDGE_OFF and
// the command line's path switches: CustomSageRules::startGame) stay refused in network games with it too.
//
// The read sites are for the game logic's thread (a site's cache is not locked).

#pragma once

namespace LogicSwitch
{

/// counts the games started (startGame); a read site reads again when it has changed
extern unsigned g_generation;

/// the switch as this game sees it: getenv(name), or nullptr in a network game (or the replay of one)
const char *read(const char *name);

/// a read site's cache: what it read in which generation
struct Site
{
	unsigned generation = ~0u;
	const char *value = nullptr;
};

inline const char *at(Site &site, const char *name)
{
	if (site.generation != g_generation)
	{
		site.value = read(name);
		site.generation = g_generation;
	}
	return site.value;
}

/// GameLogic::tryStartNewGame, first thing: a new generation; whether this game ignores the logic switches (networkGame:
/// TheNetwork; networkReplay: a replay whose original game was a LAN or internet game)
void startGame(bool networkGame, bool networkReplay);

/// whether the game being played is a network game or the replay of one
bool isNetworkGame();

/// whether the game being played reads the logic switches as not set
bool ignoring();

/// whether this game goes back to an old way anywhere: a CSE_*_OLD variable is 1 and the game reads it. For what only the old
/// ways need and is not made without them (Zero Hour's cells of 10, the navmesh)
bool anyOld();

/// for the join check: 0 when this program has read no logic switch as set and CSE_NET_ALLOW_SWITCHES is not set; else a
/// CRC of the switches read as set (name=value) and, with CSE_NET_ALLOW_SWITCHES=1, of every CSE_* / RA3_* variable set
/// that is not a log, trace, dump or report
unsigned fingerprint();

/// what fingerprint() counted, for a message: "CSE_RA3_SPEED_OLD=1 CSE_NET_ALLOW_SWITCHES=1"; empty when nothing
const char *fingerprintText();

/// (P0-8) the SAGE game's data this program plays by: a CRC of the game's asset streams (each stream's name, checksum,
/// types hash, asset count and every asset's type, name and contents hash; not a map's streams, the world builder's
/// library, the language's or the audio's). 0 when no SAGE game's data is loaded
unsigned dataFingerprint();

}

/// a logic switch by its literal name: getenv's answer, or nullptr in a network game (each site reads once per game)
#define CSE_LOGIC_ENV(name) ([]() -> const char * { static LogicSwitch::Site s_ggcLogicSite; return LogicSwitch::at(s_ggcLogicSite, name); }())

/// a logic switch by a name in a variable (no cache: getenv each time, unless the game ignores the switches)
inline const char *ggcLogicEnv(const char *name) { return LogicSwitch::read(name); }
