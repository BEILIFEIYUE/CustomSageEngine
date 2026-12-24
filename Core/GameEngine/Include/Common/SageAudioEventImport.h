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

// FILE: SageAudioEventImport.h
// Desc: the later SAGE games' audio event assets into the engine's AudioEventInfo, without a detour over INI text

#pragma once

namespace Sage { struct Asset; }

namespace SageAudioEventImport
{
	/// an AudioEvent, Multisound, AmbientStream, DialogEvent or MusicTrack (and Overridable / MP3) asset, under its name (one
	/// the engine has already is replaced); FALSE: it has nothing to play
	Bool import( const Sage::Asset &asset );
	/// whether import would take it
	Bool hasSound( const Sage::Asset &asset );
}
