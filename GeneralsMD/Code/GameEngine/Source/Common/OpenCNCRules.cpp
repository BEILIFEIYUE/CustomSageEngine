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
	INT_MAX,	// FEATURE_NEW_PATHFINDING
	INT_MAX,	// FEATURE_NEW_PHYSICS
	INT_MAX,	// FEATURE_RA3_STATE_MACHINE
};

const char *const s_names[OpenCNCRules::FEATURE_COUNT] = { "math", "path", "physics", "fsm" };

Int s_version = RULES_RETAIL;
Bool s_has[OpenCNCRules::FEATURE_COUNT] = {};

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
			fprintf(stderr, "[rules] unknown feature \"%s\" (math, path, physics, fsm, all)\n", tok);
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

	// the logic's transcendental functions: CORE-MATH (the same bits on every CPU) or the C runtime (as before)
	DetMath::setCoreMath(s_has[FEATURE_DET_MATH]);

	static const Bool s_log = getenv("GGC_RULES_LOG") != nullptr;
	if (s_log || (off | on) != 0)
	{
		fprintf(stderr, "[rules] rules version %d (%s), rule set %s, features:", rulesVersion,
			rulesVersion == RULES_RETAIL ? "original" : "OpenCNC", ruleSetName(ruleSetOf(nullptr)));
		for (Int i = 0; i < FEATURE_COUNT; ++i)
			fprintf(stderr, " %s=%s", s_names[i], s_has[i] ? "on" : "off");
		fprintf(stderr, "%s\n", (off | on) != 0 && !networkGame ? " (test overrides)" : "");
	}
}

Int version()
{
	return s_version;
}

Bool has(Feature feature)
{
	return feature >= 0 && feature < FEATURE_COUNT && s_has[feature];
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
