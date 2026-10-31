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

// OpenCNCRules.h -- OpenCNC: which game rules the running game plays by (the four-line plan, a project doc, T4).
//
// A game plays by a rules version (GameInfo's RulesVersion, recorded in the slot list as "RV=", in OCNREP replays and in
// skirmish saves). Each new system that changes game results (deterministic maths, the new pathfinding, the new logic
// physics, Red Alert 3's own state machine) is a Feature that is on from some rules version; game logic asks has(feature)
// and keeps the old behaviour otherwise, so the original rules (and their replays) stay exactly as they were.
//
// For tests on one machine (never in a network game) a feature can be forced off or on:
//   GGC_RULES_OFF=math,path,physics,fsm   GGC_RULES_ON=...   (names as in featureName; "all")
// GGC_RULES_LOG=1 prints the rules a game starts with.
//
// ruleSetOf(object): which game's rules an object follows (Generals, Red Alert 3 / Uprising, C&C 3 / Kane's Wrath,
// C&C 4). For now the whole game has one rule set; when games of several C&C titles share a match it becomes per object,
// so new code asks it instead of TheGlobalData->m_ra3Only or Sage::currentGame().

#pragma once

#include "Lib/BaseType.h"

class Object;

namespace OpenCNCRules
{

enum Feature
{
	FEATURE_DET_MATH = 0,			///< "math": transcendental functions through DetMath (CORE-MATH), M2
	FEATURE_NEW_PATHFINDING,		///< "path": navmesh / flow fields / RVO2, N1
	FEATURE_NEW_PHYSICS,			///< "physics": the new logic physics, P2
	FEATURE_RA3_STATE_MACHINE,		///< "fsm": RA3StateMachine, S3
	FEATURE_COUNT
};

enum RuleSet
{
	RULESET_GENERALS = 0,	///< Generals / Zero Hour
	RULESET_RA3,			///< Red Alert 3, Uprising
	RULESET_CC3,			///< Tiberium Wars, Kane's Wrath
	RULESET_CC4				///< Tiberian Twilight
};

/// GameLogic::startNewGame: the game's rules version (TheGameInfo's, RULES_RETAIL without one) and whether it is a
/// network game (no test overrides then)
void startGame(Int rulesVersion, Bool networkGame);

/// the rules version of the running game
Int version();

/// is this feature on in the running game (its rules version, then the test overrides)
Bool has(Feature feature);

/// the rules version from which a feature is on (a value above RULES_OPENCNC_CURRENT: not yet in any version)
Int sinceVersion(Feature feature);

const char *featureName(Feature feature);

const char *ruleSetName(RuleSet ruleSet);

/// which game's rules this object follows (may be null: the game's)
RuleSet ruleSetOf(const Object *obj);

}
