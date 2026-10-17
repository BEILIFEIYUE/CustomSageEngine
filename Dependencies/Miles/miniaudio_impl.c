/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2026 TheSuperHackers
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

// The one translation unit that compiles the miniaudio implementation for the
// x64 Miles emulation (MilesEmulation.cpp). It is C on purpose: C translation
// units do not get the engine's force-included C++ headers.
//
// Only playback and decoding are needed; the game decodes WAV (PCM and IMA
// ADPCM) and MP3.

#define MA_NO_ENCODING
#define MA_NO_GENERATION
#define MA_NO_FLAC
#define MINIAUDIO_IMPLEMENTATION

#if defined(_MSC_VER)
#pragma warning(push, 0)
#endif

#include "miniaudio.h"

#if defined(_MSC_VER)
#pragma warning(pop)
#endif
