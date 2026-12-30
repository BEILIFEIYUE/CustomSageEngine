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
// KWMetaGameAPI.h -- Isolated Lua bridge (`game.kwMeta.*`) for OpenCNC SAGE 2.0
// Kane's Wrath 1.02 Global Conquest front-end Lobby (`metagamelobby`), 9-faction
// Custom StrikeForce Editor (`strikeforce`), Global Conquest Save/Load, and
// In-Game Strategic World HUD (`metagamehud`).
// Strictly gated on Sage::kwMetaGameCoreOn() && Sage::kwMetaGameUIOn().
// ---------------------------------------------------------------------------

#pragma once

struct lua_State;

namespace KWMetaGameAPI
{

// Registers `game.kwMeta` onto the `game` table currently on top of the Lua stack.
void registerSubtable(lua_State *L);

// Executes pending between-frame Strategic <-> Tactical Arena or Save/Load transitions.
void processDeferredTransitions();

} // namespace KWMetaGameAPI
