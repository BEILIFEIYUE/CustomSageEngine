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
// DebugMode.h -- CustomSageEngine (R10.13): the debug mode. Started with -debugMode, or switched on and off with Ctrl+Shift+D
// in the game (or game.debugMode from the interface's Lua).
//
// Over the view (drawOverlay, under the interface), for the units on the screen (or the selected ones only):
//   - the pathfinding cells (10 x 10) the pathfinder has each unit in (yellow: Pathfinder's position cells, PathfindCell
//     getPosUnit) and those it has it heading for (cyan: its goal cells, getGoalUnit);
//   - its collision geometry (white: its box or circle);
//   - the path it is following (green: from where it is through its path's points to the last, a cross on it);
//   - and, when asked, the cells a building blocks (red: the pathfinder's obstacle cells of it).
// A window of its own, owned by the game's (beside it, on the right if the screen has room):
//   - the logic frame, running or paused; buttons: pause / go on, one frame, ten frames (the game's own pause and
//     STEP_FRAME: GameLogic::setGamePaused, setGamePausedInFrame; not in a network game);
//   - what the overlay shows (cells, paths, buildings' cells, the selected units only);
//   - the selected objects: their ObjectID (the map's id of them), map name, GameObject (template) and display name,
//     Drawable id, owner, place, angle, layer, health, model condition flags, object status flags, KindOf, veterancy,
//     AI state, path, pathfinding cells, geometry.
// While it is on, the mouse is not kept inside the game's window when it is windowed (the window can be used).
//
// Only reads the game: nothing of it reaches the logic but the pause and the steps (as the game's own pause key).
// ---------------------------------------------------------------------------

#pragma once

#include <string>

namespace DebugMode
{
/// -debugMode: on as soon as the game starts
void enableAtStart();
/// each client frame (GameClient::update): its window, Ctrl+Shift+D, its buttons
void update();
/// over the view, under the interface (W3DInGameUI::draw)
void drawOverlay();
/// CSE_WATCH=<part>[,<part>...]: each change of the objects whose template's name has one of those in it (owner,
/// alive, health, status, model condition, drawable hidden, shroud), and when one is gone, with the logic frame; from
/// the logic's update too (GameLogic::update: a replay played back headless has no client updates); reads only
void watch();

bool enabled();
void setEnabled(bool on);

/// what the overlay shows
struct Options
{
	bool cells = true;          ///< the units' pathfinding cells and geometry
	bool paths = true;          ///< their paths
	bool buildings = false;     ///< the cells the buildings block
	bool selectedOnly = false;  ///< only for the selected
};
Options options();
void setOptions(const Options &o);

/// the game paused (or going again); false and why when it cannot be (no game, a network game)
bool pause(bool on, const char **why = nullptr);
/// the game goes on for this many logic frames, then is paused again
bool step(int frames, const char **why = nullptr);

/// what its window shows (UTF-8), made now
std::string text();
/// what the overlay drew the last time: objects, their cells, goal cells, path points, buildings' cells
struct Drawn
{
	int objects = 0, cells = 0, goalCells = 0, pathPoints = 0, buildingCells = 0;
};
Drawn lastDrawn();
/// its window as a picture (a BMP file); false when there is none
bool saveWindow(const char *path);
}
