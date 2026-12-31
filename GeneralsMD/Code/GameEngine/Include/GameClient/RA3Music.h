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
// RA3Music.h -- CustomSageEngine (Red Alert 3, R7.7): Red Alert 3's music played from its data ("Pathfinder",
// Common/SagePathMusic.h): the front end's (MenuTrack on the main menu, StatsWinTrack / StatsLoseTrack after a
// game, by the local player's faction).
//
// An event (a PathMusicEvent, by name) runs its actions: variables set, the node to go to (MenuTrack takes the
// next of its four tracks each time). From that node the path goes on node by node; each plays one sample of a
// track (the music's MUS files), the next ones are made ready on a thread of their own (Sage::makePlayable) and
// queued in the audio device's music sink (Sage::musicOutput), so they follow one another without gaps. A new
// path fades the old one out. The music's volume is the engine's (Options.ini, muted while the window is
// inactive); a game starting stops the music.
// ---------------------------------------------------------------------------

#pragma once

#include <string>

namespace RA3Music
{
/// the shell's music (Red Alert 3's Shell_PlayMusic): an event's path, unless that event's is playing
/// already; "" stops the music. False when there is no such event (or no music).
bool play(const char *event);
/// runs an event whatever plays (SetPlayerSoviet ...): its path when it goes to a node
bool event(const char *event);
/// fades the music out
void stop(unsigned fadeMs = 1000);
/// Red Alert 3's 0x4FC060, 0x5013C0: the level all its music is heard at goes up to 1, or down to 0 where the music stops;
/// it stays there, for the next music too, until it is sent the other way or set
void fadeLevel(bool up, float seconds);
/// 0x4FED70: at once
void setLevel(float level);

struct Status
{
	std::string event;		///< the event whose path plays ("" when none)
	int node = -1;			///< the node playing
	int sample = -1;		///< its sample
	double seconds = 0;		///< of it played
	int queued = 0;			///< samples made ready after it
	int played = 0;			///< samples played since the event
	bool output = false;	///< there is an audio device to play it
};
Status status();

/// every frame (RA3UI::update)
void update();
/// before the audio device goes (RA3UI::shutdown)
void shutdown();
}
