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

namespace
{

// The rules version from which each feature is on. INT_MAX: still in development, in no rules version yet (on only
// through GGC_RULES_ON). A feature gets its version, and RULES_OPENCNC_CURRENT moves up, when its line lands.
const Int s_since[OpenCNCRules::FEATURE_COUNT] =
{
	RULES_OPENCNC_2,	// FEATURE_DET_MATH (M2, 2026-10-31)
	RULES_OPENCNC_3,	// FEATURE_NEW_PATHFINDING (batch D, 2026-11-01: Red Alert 3's rule set, without the flow fields)
	INT_MAX,	// FEATURE_NEW_PHYSICS
	INT_MAX,	// FEATURE_RA3_STATE_MACHINE
	RULES_RETAIL,	// FEATURE_RA3_BRIDGES (2026-11-04: in every Red Alert 3 game, whatever the rules version; startGame keeps
					// it to that rule set; off: GGC_RULES_OFF=bridge or GGC_RA3_BRIDGE_OFF=1. Before: rules 4, GGC_RULES_ON=bridge)
};

const char *const s_names[OpenCNCRules::FEATURE_COUNT] = { "math", "path", "physics", "fsm", "bridge" };

Int s_version = RULES_RETAIL;
Bool s_has[OpenCNCRules::FEATURE_COUNT] = {};
Bool s_pathPart[OpenCNCRules::PATH_PART_COUNT] = {};
Bool s_pathFromSwitches = false;	///< (the log) the parts come from the command-line switches

// (rules 4) the rules version from which each part of the new physics is on, with FEATURE_NEW_PHYSICS (INT_MAX: in none
// yet; GGC_RULES_ON=physics turns them all on)
const Int s_physSince[OpenCNCRules::PHYS_PART_COUNT] = { INT_MAX, INT_MAX, INT_MAX };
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
			const char *bridgeOff = getenv("GGC_RA3_BRIDGE_OFF");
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
	case RULESET_RA3: return "Red Alert 3";
	case RULESET_CC3: return "C&C 3";
	case RULESET_CC4: return "C&C 4";
	}
	return "?";
}

RuleSet ruleSetOf(const Object *)
{
	if (TheGlobalData == nullptr || !TheGlobalData->m_ra3Only)
		return RULESET_GENERALS;
	switch (Sage::currentGame())
	{
	case Sage::Game::RedAlert3:
	case Sage::Game::Uprising:
		return RULESET_RA3;
	case Sage::Game::TiberiumWars:
	case Sage::Game::KanesWrath:
		return RULESET_CC3;
	case Sage::Game::TiberianTwilight:
		return RULESET_CC4;
	}
	return RULESET_RA3;
}

}
