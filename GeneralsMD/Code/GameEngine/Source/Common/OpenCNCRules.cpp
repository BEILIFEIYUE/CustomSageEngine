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

// OpenCNCRules.cpp -- see OpenCNCRules.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/OpenCNCRules.h"
#include "Common/LogicSwitch.h"
#include "Common/crc.h"
#include "Common/SageAssetManager.h"

#include "Common/GlobalData.h"
#include "Common/SageGame.h"
#include "GameLogic/SageFsm.h"
#include "GameNetwork/GameInfo.h"
#include "WWMath/DetMath.h"

#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <map>
#include <set>
#include <string>

namespace
{

// The rules version from which each feature is on. INT_MAX: still in development, in no rules version yet (on only
// through GGC_RULES_ON). A feature gets its version, and RULES_OPENCNC_CURRENT moves up, when its line lands.
const Int s_since[OpenCNCRules::FEATURE_COUNT] =
{
	RULES_OPENCNC_2,	// FEATURE_DET_MATH (M2, 2026-10-31)
	RULES_OPENCNC_3,	// FEATURE_NEW_PATHFINDING (batch D, 2026-11-01: Red Alert 3's rule set, without the flow fields)
	RULES_OPENCNC_4,	// FEATURE_NEW_PHYSICS (landing L: Red Alert 3's rule set alone, startGame)
	RULES_OPENCNC_4,	// FEATURE_RA3_STATE_MACHINE (landing L: Red Alert 3's rule set alone, startGame)
	RULES_RETAIL,	// FEATURE_RA3_BRIDGES (2026-11-04: in every Red Alert 3 game, whatever the rules version; startGame keeps
					// it to that rule set; off: GGC_RULES_OFF=bridge or GGC_RA3_BRIDGE_OFF=1. Before: rules 4, GGC_RULES_ON=bridge)
};

const char *const s_names[OpenCNCRules::FEATURE_COUNT] = { "math", "path", "physics", "fsm", "bridge" };

Int s_version = RULES_RETAIL;
Bool s_has[OpenCNCRules::FEATURE_COUNT] = {};
Bool s_pathPart[OpenCNCRules::PATH_PART_COUNT] = {};
Bool s_pathFromSwitches = false;	///< (the log) the parts come from the command-line switches

// (rules 4) the rules version from which each part of the new physics is on, with FEATURE_NEW_PHYSICS (INT_MAX: in none
// yet; GGC_RULES_ON=physics turns them all on). Landing L: all three from rules 4, as GGC_RULES_ON=physics had them; a
// part that changes later comes into a later version
const Int s_physSince[OpenCNCRules::PHYS_PART_COUNT] = { RULES_OPENCNC_4, RULES_OPENCNC_4, RULES_OPENCNC_4 };
Bool s_physPart[OpenCNCRules::PHYS_PART_COUNT] = {};

// the features named in a GGC_RULES_* variable ("math,fsm", "all")
UnsignedInt parseFeatures(const char *text)
{
	UnsignedInt mask = 0;
	if (text == nullptr)
		return 0;
	char buf[256];
	strncpy(buf, text, sizeof(buf) - 1);
	buf[sizeof(buf) - 1] = 0;
	for (char *tok = strtok(buf, ", ;"); tok; tok = strtok(nullptr, ", ;"))
	{
		if (strcmp(tok, "all") == 0)
			return (1u << OpenCNCRules::FEATURE_COUNT) - 1;
		Bool known = false;
		for (Int i = 0; i < OpenCNCRules::FEATURE_COUNT; ++i)
		{
			if (strcmp(tok, s_names[i]) == 0)
			{
				mask |= 1u << i;
				known = true;
			}
		}
		if (!known)
			fprintf(stderr, "[rules] unknown feature \"%s\" (math, path, physics, fsm, bridge, all)\n", tok);
	}
	return mask;
}

#if defined(_MSC_VER) && defined(_M_X64)
// (M0, the FMA3 experiment) GGC_FMA3_OFF=1: the C runtime's maths functions do not take their FMA3 code paths
// (the maths library assessment, a project doc: the UCRT computes sinf etc. differently on CPUs with and without FMA3). Test aid only.
const int s_fma3 = []()
{
	const char *e = getenv("GGC_FMA3_OFF");
	if (e && e[0] == '1')
	{
		_set_FMA3_enable(0);
		fprintf(stderr, "[fma3] the C runtime's FMA3 paths are off (now %d)\n", _get_FMA3_enable());
	}
	return 0;
}();
#endif

}

namespace OpenCNCRules
{

void startGame(Int rulesVersion, Bool networkGame)
{
	s_version = rulesVersion;
	for (Int i = 0; i < FEATURE_COUNT; ++i)
		s_has[i] = rulesVersion >= s_since[i];

	const char *offText = getenv("GGC_RULES_OFF");
	const char *onText = getenv("GGC_RULES_ON");
	const UnsignedInt off = parseFeatures(offText);
	const UnsignedInt on = parseFeatures(onText);
	if ((off | on) != 0)
	{
		if (networkGame)
		{
			fprintf(stderr, "[rules] GGC_RULES_OFF / GGC_RULES_ON ignored in a network game\n");
		}
		else
		{
			for (Int i = 0; i < FEATURE_COUNT; ++i)
			{
				if (on & (1u << i))
					s_has[i] = true;
				if (off & (1u << i))
					s_has[i] = false;
			}
		}
	}

	// the new pathfinding's parts (A2, pathfinding bug 10): from the rules version (batch D), Red Alert 3's rule set
	// alone and all but the flow fields; forced on by GGC_RULES_ON=path, all four (as before); on one machine the
	// command-line switches turn it on with just the parts they name (GGC_RULES_OFF=path still wins)
	{
		const Bool pathForcedOff = !networkGame && (off & (1u << FEATURE_NEW_PATHFINDING)) != 0;
		const Bool pathForcedOn = !networkGame && !pathForcedOff && (on & (1u << FEATURE_NEW_PATHFINDING)) != 0;
		if (s_has[FEATURE_NEW_PATHFINDING] && !pathForcedOn && ruleSetOf(nullptr) != RULESET_RA3)
			s_has[FEATURE_NEW_PATHFINDING] = false;	// (the version's: Red Alert 3's rule set alone, for now)
		Bool parts[PATH_PART_COUNT];
		for (Int i = 0; i < PATH_PART_COUNT; ++i)
			parts[i] = s_has[FEATURE_NEW_PATHFINDING] && (i != PATH_FLOWFIELD || pathForcedOn);
		s_pathFromSwitches = false;
		if (!networkGame && !pathForcedOff && TheGlobalData != nullptr)
		{
			const Bool sw[PATH_PART_COUNT] = { TheGlobalData->m_ra3Steering, TheGlobalData->m_ra3Navmesh,
				TheGlobalData->m_ra3NavQuery, TheGlobalData->m_ra3FlowField };
			Bool any = false;
			for (Int i = 0; i < PATH_PART_COUNT; ++i)
				any = any || sw[i];
			if (any)
			{
				for (Int i = 0; i < PATH_PART_COUNT; ++i)
					parts[i] = sw[i];
				s_has[FEATURE_NEW_PATHFINDING] = true;
				s_pathFromSwitches = true;
			}
		}
		else if (networkGame && TheGlobalData != nullptr && (TheGlobalData->m_ra3Steering || TheGlobalData->m_ra3Navmesh
			|| TheGlobalData->m_ra3NavQuery || TheGlobalData->m_ra3FlowField))
		{
			fprintf(stderr, "[rules] -ra3steering / -ra3navmesh / -ra3navquery / -ra3flowfield ignored in a network game\n");
		}
		// the parts were written for the SAGE games' data (m_ra3Only); Generals keeps the old pathfinding for now
		const Bool ruleSetOk = ruleSetOf(nullptr) != RULESET_GENERALS;
		for (Int i = 0; i < PATH_PART_COUNT; ++i)
			s_pathPart[i] = parts[i] && ruleSetOk;
	}

	// rules 4 (F0): the new physics and the SAGE games' state machines are, from their rules version, for Red Alert 3's rule
	// set alone (as the pathfinding's version); forced on by GGC_RULES_ON for any (the physics with all its parts)
	{
		const Bool physForcedOn = !networkGame && (on & (1u << FEATURE_NEW_PHYSICS)) != 0 && (off & (1u << FEATURE_NEW_PHYSICS)) == 0;
		const Bool fsmForcedOn = !networkGame && (on & (1u << FEATURE_RA3_STATE_MACHINE)) != 0 &&
			(off & (1u << FEATURE_RA3_STATE_MACHINE)) == 0;
		if (s_has[FEATURE_NEW_PHYSICS] && !physForcedOn && ruleSetOf(nullptr) != RULESET_RA3)
			s_has[FEATURE_NEW_PHYSICS] = false;
		if (s_has[FEATURE_RA3_STATE_MACHINE] && !fsmForcedOn && ruleSetOf(nullptr) != RULESET_RA3)
			s_has[FEATURE_RA3_STATE_MACHINE] = false;
		// (bridges) Red Alert 3's rule set alone, forced on or not (only its data has the bridges' BridgeBuilder)
		if (s_has[FEATURE_RA3_BRIDGES] && ruleSetOf(nullptr) != RULESET_RA3)
			s_has[FEATURE_RA3_BRIDGES] = false;
		// (2026-11-04) the bridges are in every Red Alert 3 game (s_since); GGC_RA3_BRIDGE_OFF=1 turns them off, as
		// GGC_RULES_OFF=bridge does (one machine only)
		{
			const char *bridgeOff = GGC_LOGIC_ENV("GGC_RA3_BRIDGE_OFF");
			if (bridgeOff != nullptr && bridgeOff[0] == '1')
			{
				if (networkGame)
					fprintf(stderr, "[rules] GGC_RA3_BRIDGE_OFF ignored in a network game\n");
				else
					s_has[FEATURE_RA3_BRIDGES] = false;
			}
		}
		for (Int i = 0; i < PHYS_PART_COUNT; ++i)
			s_physPart[i] = s_has[FEATURE_NEW_PHYSICS] && (physForcedOn || rulesVersion >= s_physSince[i]);

		// Red Alert 3's own units ask none of the new pathfinding's parts (their way is the search on its 20-unit cells; one in
		// the air has no mesh): not made, not kept up. They stay for the command line's switches, GGC_RULES_ON=path, and when one of
		// the switches is set that goes back to a way that asks them. GGC_RA3_NAV_PARTS_OLD=1: made, as before
		const Bool pathForced = !networkGame && (on & (1u << FEATURE_NEW_PATHFINDING)) != 0;
		if (ruleSetOf(nullptr) == RULESET_RA3 && !Sage::tiberiumGame() && s_physPart[PHYS_PUSH] && !pathForced && !s_pathFromSwitches)
		{
			const char *const olds[] = { "GGC_RA3_NAV_PARTS_OLD", "GGC_RA3_PUSH_OFF", "GGC_RA3_PUSH_E1_OLD", "GGC_RA3_YIELD_OLD",
				"GGC_RA3_GRID20_OLD", "GGC_RA3_G20_LAYERS_OLD", "GGC_RA3_NAVAL_GRID20_PATH_OLD", "GGC_RA3_NAVMESH_GOAL_OLD",
				"GGC_RA3_GENERALS_ZONES_OLD", "GGC_RA3_APPROACH_GRID_OLD", "GGC_RA3_PATHCAP_OLD",
				"GGC_RA3_ATTACK_SEARCH_OLD", "GGC_RA3_DECK_GOAL_OLD", "GGC_RA3_DECKSHADE_GOAL_OLD", "GGC_RA3_G20_NET_OLD" };
			Bool asked = false;
			for (const char *name : olds)
			{
				const char *v = ggcLogicEnv(name);
				asked = asked || (v != nullptr && v[0] == '1');
			}
			for (Int i = 0; i < PATH_PART_COUNT && !asked; ++i)
				s_pathPart[i] = false;
		}
	}

	// the logic's transcendental functions: CORE-MATH (the same bits on every CPU) or the C runtime (as before)
	DetMath::setCoreMath(s_has[FEATURE_DET_MATH]);

	static const Bool s_log = getenv("GGC_RULES_LOG") != nullptr;
	if (s_log || (off | on) != 0 || s_pathFromSwitches)
	{
		fprintf(stderr, "[rules] rules version %d (%s), rule set %s, features:", rulesVersion,
			rulesVersion == RULES_RETAIL ? "original" : "OpenCNC", ruleSetName(ruleSetOf(nullptr)));
		for (Int i = 0; i < FEATURE_COUNT; ++i)
			fprintf(stderr, " %s=%s", s_names[i], s_has[i] ? "on" : "off");
		if (s_has[FEATURE_NEW_PATHFINDING])
			fprintf(stderr, " (path parts: steering=%d navmesh=%d navquery=%d flowfield=%d%s)", s_pathPart[PATH_STEERING],
				s_pathPart[PATH_NAVMESH], s_pathPart[PATH_NAVQUERY], s_pathPart[PATH_FLOWFIELD],
				s_pathFromSwitches ? ", from the command line" : "");
		if (s_has[FEATURE_NEW_PHYSICS])
			fprintf(stderr, " (physics parts: mover=%d push=%d shapes=%d)", s_physPart[PHYS_MOVER], s_physPart[PHYS_PUSH],
				s_physPart[PHYS_SHAPES]);
		fprintf(stderr, "%s\n", ((off | on) != 0 || s_pathFromSwitches) && !networkGame ? " (test overrides)" : "");
	}

	// (rules 4, F0) the state machine tables' test switches
	SageFsm::startGame(networkGame);
}

Int version()
{
	return s_version;
}

Int newGameRulesVersion()
{
	// (landing L) rules 4 is Red Alert 3's alone: the other rule sets' new games stay at 3, exactly as before
	return ruleSetOf(nullptr) == RULESET_RA3 ? (Int)RULES_OPENCNC_CURRENT : (Int)RULES_OPENCNC_CURRENT_OTHERS;
}

Bool has(Feature feature)
{
	return feature >= 0 && feature < FEATURE_COUNT && s_has[feature];
}

Bool pathPart(PathPart part)
{
	return part >= 0 && part < PATH_PART_COUNT && s_pathPart[part];
}

Bool physicsPart(PhysicsPart part, const Object *obj)
{
	return part >= 0 && part < PHYS_PART_COUNT && s_physPart[part] && ruleSetOf(obj) == RULESET_RA3;
}

const SageFsm::GameTable *fsmTable(const Object *obj)
{
	if (!s_has[FEATURE_RA3_STATE_MACHINE])
		return nullptr;
	const RuleSet ruleSet = ruleSetOf(obj);
	if (ruleSet == RULESET_GENERALS)
		return nullptr;
	return SageFsm::tableFor(ruleSet, (Int)Sage::currentGame());
}

Int sinceVersion(Feature feature)
{
	return feature >= 0 && feature < FEATURE_COUNT ? s_since[feature] : INT_MAX;
}

const char *featureName(Feature feature)
{
	return feature >= 0 && feature < FEATURE_COUNT ? s_names[feature] : "?";
}

const char *ruleSetName(RuleSet ruleSet)
{
	switch (ruleSet)
	{
	case RULESET_GENERALS: return "Generals";
	case RULESET_RA3: return "SAGE 2.0";
	}
	return "?";
}

RuleSet ruleSetOf(const Object *)
{
	if (TheGlobalData == nullptr || !TheGlobalData->m_ra3Only)
		return RULESET_GENERALS;
	return RULESET_RA3;
}

}

//-------------------------------------------------------------------------------------------------
// LogicSwitch (Common/LogicSwitch.h; net0, P0-7 and P0-8 of the network test plan)
//-------------------------------------------------------------------------------------------------
namespace LogicSwitch
{

unsigned g_generation = 0;

namespace
{

bool s_network = false;		// the game being played is a network game or the replay of one
bool s_ignoring = false;	// ...and reads the logic switches as not set

// the logic switches read as set (name=value), and those this game has ignored (each said once a game)
// (functions: read from the start-up's static initializers too)
std::map<std::string, std::string> &usedSwitches()
{
	static std::map<std::string, std::string> s_used;
	return s_used;
}

std::set<std::string> &ignoredSwitches()
{
	static std::set<std::string> s_ignored;
	return s_ignored;
}

std::string &fingerprintTextBuffer()
{
	static std::string s_text;
	return s_text;
}

/// GGC_NET_ALLOW_SWITCHES=1: network games read the switches too (a local multi-instance test; LogicSwitch.h)
bool allowedInNetworkGames()
{
	static const bool allow = []()
	{
		const char *v = getenv("GGC_NET_ALLOW_SWITCHES");
		return v != nullptr && v[0] == '1';
	}();
	return allow;
}

/// a GGC_* / RA3_* variable GGC_NET_ALLOW_SWITCHES does not count: one whose name has a word (between underscores) that
/// is or ends in LOG, TRACE, DUMP, REPORT, STATS, DEBUG, DIAG, TIMING or PROFILE, or is CRC, HANG, CRASH, WATCH, PERF;
/// GGC_NEW_GAME_RULES (the host's setting, it goes with the game options) and GGC_NET_ALLOW_SWITCHES itself
bool notCounted(const std::string &name)
{
	if (name == "GGC_NEW_GAME_RULES" || name == "GGC_NET_ALLOW_SWITCHES")
		return true;
	static const char *const endings[] = { "LOG", "TRACE", "DUMP", "REPORT", "STATS", "DEBUG", "DIAG", "TIMING", "PROFILE" };
	static const char *const words[] = { "CRC", "HANG", "CRASH", "WATCH", "PERF" };
	size_t start = 0;
	while (start <= name.size())
	{
		size_t end = name.find('_', start);
		if (end == std::string::npos)
			end = name.size();
		const std::string word = name.substr(start, end - start);
		for (const char *e : endings)
		{
			const size_t n = strlen(e);
			if (word.size() >= n && word.compare(word.size() - n, n, e) == 0)
				return true;
		}
		for (const char *w : words)
			if (word == w)
				return true;
		start = end + 1;
	}
	return false;
}

}

const char *read(const char *name)
{
	const char *v = getenv(name);
	if (v == nullptr)
		return nullptr;
	if (s_ignoring)
	{
		if (ignoredSwitches().insert(name).second)
			fprintf(stderr, "[switch] %s=%s ignored in a network game (Common/LogicSwitch.h)\n", name, v);
		return nullptr;
	}
	usedSwitches()[name] = v;
	return v;
}

void startGame(bool networkGame, bool networkReplay)
{
	++g_generation;
	if (g_generation == ~0u)
		g_generation = 1;	// (never the sites' "not read yet")
	s_network = networkGame || networkReplay;
	s_ignoring = s_network && !allowedInNetworkGames();
	ignoredSwitches().clear();
	if (s_network)
	{
		const unsigned print = fingerprint();
		if (!s_ignoring)
			fprintf(stderr, "[switch] GGC_NET_ALLOW_SWITCHES=1: this %s reads the logic switches (%08X: %s)\n",
				networkGame ? "network game" : "network game's replay", print, fingerprintText());
		else if (print != 0)
			fprintf(stderr, "[switch] this program read logic switches before this %s; what was made from them stays (%08X: %s)\n",
				networkGame ? "network game" : "network game's replay", print, fingerprintText());
	}
}

bool isNetworkGame()
{
	return s_network;
}

bool ignoring()
{
	return s_ignoring;
}

unsigned fingerprint()
{
	std::map<std::string, std::string> counted = usedSwitches();
	if (allowedInNetworkGames())
	{
		counted["GGC_NET_ALLOW_SWITCHES"] = "1";
		if (char *env = GetEnvironmentStringsA())
		{
			for (const char *e = env; *e != 0; e += strlen(e) + 1)
			{
				const char *eq = strchr(e, '=');
				if (eq == nullptr || eq == e)
					continue;
				const std::string name(e, eq - e);
				if ((name.compare(0, 4, "GGC_") == 0 || name.compare(0, 4, "RA3_") == 0) && !notCounted(name))
					counted[name] = eq + 1;
			}
			FreeEnvironmentStringsA(env);
		}
	}
	std::string &text = fingerprintTextBuffer();
	text.clear();
	if (counted.empty())
		return 0;
	CRC crc;
	crc.clear();
	for (std::map<std::string, std::string>::const_iterator it = counted.begin(); it != counted.end(); ++it)
	{
		const std::string item = it->first + "=" + it->second;
		crc.computeCRC(item.data(), (Int)item.size() + 1);
		if (!text.empty())
			text += ' ';
		text += item;
	}
	const unsigned value = crc.get();
	return value != 0 ? value : 1;
}

const char *fingerprintText()
{
	return fingerprintTextBuffer().c_str();
}

unsigned dataFingerprint()
{
	if (TheSageAssetManager == nullptr)
		return 0;
	CRC crc;
	crc.clear();
	unsigned streams = 0;
	for (const Sage::AssetStream *s : TheSageAssetManager->database().streams())
	{
		const std::string &name = s->getName();	// (lower case: AssetDatabase::loadStream)
		if (s->isLazy() || name.find("\\maps\\") != std::string::npos || name.find("/maps/") != std::string::npos ||
			name.find("locale") != std::string::npos || name.find("audio") != std::string::npos)
			continue;
		crc.computeCRC(name.data(), (Int)name.size() + 1);
		const UnsignedInt head[4] = { s->getChecksum(), s->getAllTypesHash(), (UnsignedInt)s->getAssetCount(), s->getVersion() };
		crc.computeCRC(head, sizeof(head));
		for (size_t i = 0; i < s->getAssetCount(); ++i)
		{
			const Sage::Asset &a = s->getAsset(i);
			const UnsignedInt ids[3] = { a.typeId, a.instanceId, a.instanceHash };
			crc.computeCRC(ids, sizeof(ids));
		}
		++streams;
	}
	if (streams == 0)
		return 0;
	const unsigned value = crc.get();
	return value != 0 ? value : 1;
}

}
