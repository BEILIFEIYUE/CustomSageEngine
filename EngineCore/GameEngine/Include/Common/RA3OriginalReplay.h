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

// RA3OriginalReplay.h -- CustomSageEngine (Red Alert 3, V1 of the comparison with the original): one player's commands from an
// original Red Alert 3 replay, played in our engine.
//
// tools/ra3/ra3orig.py turns the .RA3Replay into an orders file: which object each of the original's object ids is
// (the n-th of a kind made for the player, or a map object near a place), then the orders by the original's logic frame
// (15 a second). A scenario's line "original: <orders file>" loads it; each logic frame the orders of that frame go to
// the logic as the local player's GameMessages (GameLogic/RA3Commands.h), as the interface would send them: a new
// selection, then the order for it. An id not known (the computer's units), or not there (not made yet, dead), leaves
// the order out; what was carried out and what was not goes to the scenario's log ("[ra3original]").
// ---------------------------------------------------------------------------

#pragma once

#include "Lib/BaseType.h"

namespace RA3OriginalReplay
{

/// reads the orders file; FALSE (and why, to log) if it cannot be read
Bool load(const char *path, void (*log)(const char *text));
/// (test9) another player's orders (an original replay of two humans): those of the scenario's slot (1: the second
/// player, "player1"), sent as his messages
Bool loadFor(Int slot, const char *path, void (*log)(const char *text));
/// whether orders are loaded
Bool active();
/// at the logic frame t (counted from the scenario's start): the orders of that frame
void step(UnsignedInt t);
/// the summary: orders carried out, left out, the ids never found
void report();
/// (E113 11-30, SD-1 of claude_docs/seed_1130.md) the replay header's seed: "seed <SD>" in the local player's orders file
/// (tools/ra3/ra3orig.py writes SD= as the header has it); FALSE when the file has none (every orders file before it)
Bool originalSeed(UnsignedInt &seed);
/// (E131 12-01, SD-2 of claude_docs/seed_1130.md 4.2) one of the replay header's slots: "slot <i> human|computer|commentator
/// color <c> template <t> start <s> team <k>" in the local player's orders file (tools/ra3/ra3orig.py writes S= as the header
/// has it; -1: random / none; tmpl: the original's template number)
struct OriginalSlot
{
	enum Kind { HUMAN, COMPUTER, COMMENTATOR };
	Int index;
	Int kind;
	Int color, tmpl, start, team;
};
/// how many "slot" lines; the k-th of them (FALSE: none)
Int originalSlotCount();
Bool originalSlot(Int k, OriginalSlot &out);

} // namespace RA3OriginalReplay
