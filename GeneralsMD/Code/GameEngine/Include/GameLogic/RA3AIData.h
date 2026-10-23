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
// RA3AIData.h -- OpenCNC (R8.1): Red Alert 3's skirmish AI data, as the game has it.
//
// The skirmish AI is data (SageXml/SkirmishAI in the SDK; compiled into the "global" stream):
//
//   AIPersonalityDefinition    a personality: the strategic, budget and build states it may be in (each with the
//                              difficulties it is for), its openings, unit caps, the protocols it chooses, the
//                              money cheat, and many parameters. One serves all four difficulties.
//   AIStrategicStateDefinition when to do something (heuristics), on what (target heuristics) and how (tactics,
//                              each with a team template: who joins, its micro manager)
//   AIBuildStateDefinition     when to build (heuristics) and what (build entries)
//   AIBudgetStateDefinition    how the money is split between the accounts
//   AIMicroManagerData         how a team behaves (retreat, gather, crush, garrison, abilities...)
//   AITargetingHeuristic       what a target is and how targets are sorted
//   SkirmishOpeningMove        what is built first
//   ArmyDefinition             a faction's builder, gatherer, power, repair...
//   AIStrategicStateName, AIData
//
// They are "Xml"-group assets: read with Sage::XmlView through their compiled layout
// (GameLogic/AI/RA3AILayout.inl, made by tools/ra3/gen_ai_layout.py from the SDK's schemas).
//
// -ra3aidump <file>: writes every such asset as XML (as tools/sage/xmldecode.py does), then the program quits;
// tools/ra3/aicheck.py compares it with what tools/sage decodes from the game's streams.
// ---------------------------------------------------------------------------

#pragma once

#include "Common/SageXmlView.h"

#include <vector>

namespace RA3AI
{

/// the layout of the AI's asset types
const Sage::XmlLayout &layout();

/// the asset types of the AI (the layout's roots), in their dump order
extern const char *const ROOT_TYPES[];
extern const int ROOT_TYPE_COUNT;

/// an AI asset (newest version); invalid when there is none
Sage::XmlView find(const char *type, const char *name);
Sage::XmlView find(const char *type, UnsignedInt instanceId);
/// every asset of an AI type (newest versions), by name
std::vector<Sage::XmlView> all(const char *type);

/// -ra3aidump: writes every AI asset to a file as XML; the number written (-1: the file could not be written)
Int dump(const char *path);

/// GameEngine::init: -ra3aidump given: dumps; TRUE when the program is to quit
Bool runDump();

} // namespace RA3AI
