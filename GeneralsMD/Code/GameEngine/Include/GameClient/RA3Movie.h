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
// RA3Movie.h -- CustomSageEngine (Red Alert 3, R11.3): a movie the interface shows in a box of its own (the unit profile's,
// igm_UnitIntroDialog's "movieSurfaceMC": a rendering surface the game draws in), not over the whole screen as the
// in-game movies (InGameUI::playMovie). The video player's Red Alert 3 movies: Data\Movies\<name>.vp6 and their sound.
// One at a time; its last frame stays shown when it has ended. With it a sound may be played (the unit profile's
// narration, an AudioEvent), stopped with it. The interface's object with surface "movie" shows it (RA3AptRender); the
// scripts: game.playMovie(name [, sound]), game.stopMovie(), game.movie().
// ---------------------------------------------------------------------------

#pragma once

#include "Lib/BaseType.h"

namespace RA3Movie
{

/// the movie from its start (and the sound, when given); false: there is no such movie (or no video player, or no
/// window; the sound is played all the same)
Bool play(const char *name, const char *sound = nullptr);
/// the sound again from its start (the unit profile's audio button)
void replaySound();
void stop();
/// the movie's name (empty: none)
const char *name();
/// a movie is shown (playing, or ended: its last frame)
Bool shown();
Bool ended();
Int frame();
Int frameCount();
double seconds();
/// its frames as they are due (each client frame)
void update();
/// in the window's rectangle (the interface's surface)
void draw(Int x0, Int y0, Int x1, Int y1);

} // namespace RA3Movie
