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
// The new pathfinding (FEATURE_NEW_PATHFINDING) has four parts, asked through pathPart(): the ORCA steering, the Detour
// navmesh, unit path queries served by the navmesh, and flow fields. From rules version 3 (2026-11-01, batch D) a Red
// Alert 3 game has the first three (not the flow fields: they come with the formations, stage 5); a Generals game has
// none of them yet (the user's decision of 11-01: Red Alert 3 first), nor C&C 3 / Kane's Wrath / C&C 4. For tests on one
// machine GGC_RULES_ON=path turns all four on (any rule set but Generals), and the old command-line switches
// -ra3steering, -ra3navmesh, -ra3navquery, -ra3flowfield turn on just the parts they name; like GGC_RULES_ON they are
// ignored in a network game, and a replay needs the same switches to play back the same.
//
// ruleSetOf(object): which game's rules an object follows (Generals, Red Alert 3 / Uprising, C&C 3 / Kane's Wrath,
// C&C 4). For now the whole game has one rule set; when games of several C&C titles share a match it becomes per object,
// so new code asks it instead of TheGlobalData->m_ra3Only or Sage::currentGame().
//
// Rules 4 (RULES_OPENCNC_4; landing L: the default of new Red Alert 3 games, newGameRulesVersion; before it only through
// GGC_RULES_ON on one machine, which still forces them; GGC_NEW_GAME_RULES=3 plays a new game by rules 3): "fsm", the SAGE games' own
// state machines built from each game's table (GameLogic/SageFsm.h; fsmTable), and "physics", the new movement, in
// parts like the pathfinding (physicsPart). From their rules version both are for Red Alert 3's rule set alone.
// "bridge" (rules 4 too): Red Alert 3's bridges built from the map's bridge points (GameLogic/Module/
// RA3BridgeBuilderBehavior.h), for Red Alert 3's rule set alone even when GGC_RULES_ON forces it.

#pragma once

#include "Lib/BaseType.h"

class Object;
namespace SageFsm { struct GameTable; }

namespace OpenCNCRules
{

enum Feature
{
	FEATURE_DET_MATH = 0,			///< "math": transcendental functions through DetMath (CORE-MATH), M2
	FEATURE_NEW_PATHFINDING,		///< "path": navmesh / flow fields / RVO2, N1
	FEATURE_NEW_PHYSICS,			///< "physics": the new logic physics, P2
	FEATURE_RA3_STATE_MACHINE,		///< "fsm": the SAGE games' state machines from their tables (SageFsm, rules 4)
	FEATURE_RA3_BRIDGES,			///< "bridge": Red Alert 3's bridges (RA3BridgeBuilderBehavior; every Red Alert 3 game since 2026-11-04)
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

/// the rules version of a new game (GameInfo::getRulesVersion without a recorded one, GGC_NEW_GAME_RULES unset):
/// RULES_OPENCNC_CURRENT for Red Alert 3's rule set, RULES_OPENCNC_CURRENT_OTHERS for the others (landing L)
Int newGameRulesVersion();

/// is this feature on in the running game (its rules version, then the test overrides)
Bool has(Feature feature);

/// the new pathfinding's parts (see above)
enum PathPart
{
	PATH_STEERING = 0,	///< ORCA steering of ground units (SteeringSystem)
	PATH_NAVMESH,		///< the Detour navmesh is built and kept up to date (NavMeshSystem)
	PATH_NAVQUERY,		///< unit path queries go to the navmesh first (AIUpdate::computePath)
	PATH_FLOWFIELD,		///< flow fields steer large groups with a shared goal (inside the steering)
	PATH_PART_COUNT
};

/// is this part of the new pathfinding on in the running game
Bool pathPart(PathPart part);

/// the new physics' parts (rules 4): each comes into a rules version of its own (the pushing may come later)
enum PhysicsPart
{
	PHYS_MOVER = 0,		///< the units' movement
	PHYS_PUSH,			///< units pushing each other
	PHYS_SHAPES,		///< the collision shapes
	PHYS_PART_COUNT
};

/// is this part of the new physics on for this object: physics on, the part in the game's rules version (every part when
/// GGC_RULES_ON forces physics on), and the object follows Red Alert 3's rules
Bool physicsPart(PhysicsPart part, const Object *obj);

/// the table SageFsm builds this object's AI machine from: fsm on and a table registered for its rule set and variant;
/// nullptr: the engine's machines, as before
const SageFsm::GameTable *fsmTable(const Object *obj);

/// the rules version from which a feature is on (a value above RULES_OPENCNC_CURRENT: not yet in any version)
Int sinceVersion(Feature feature);

const char *featureName(Feature feature);

const char *ruleSetName(RuleSet ruleSet);

/// which game's rules this object follows (may be null: the game's)
RuleSet ruleSetOf(const Object *obj);

}
