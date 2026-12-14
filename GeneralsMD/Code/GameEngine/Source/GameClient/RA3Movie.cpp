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

// RA3Movie.cpp -- OpenCNC (Red Alert 3, R11.3): see RA3Movie.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "GameClient/RA3Movie.h"

#include "Common/AudioEventRTS.h"
#include "Common/GameAudio.h"
#include "Common/GlobalData.h"
#include "GameClient/Display.h"
#include "GameClient/VideoPlayer.h"

#include <chrono>
#include <cstdio>
#include <string>

namespace
{
VideoStreamInterface *g_stream = nullptr;
VideoBuffer *g_buffer = nullptr;
Bool g_ended = FALSE;
Bool g_haveFrame = FALSE;
std::string g_name;
std::string g_sound;
AudioHandle g_soundHandle = 0;
std::chrono::steady_clock::time_point g_startTime;
double g_endSeconds = 0.0;

void playSound()
{
	if (g_soundHandle && TheAudio)
		TheAudio->removeAudioEvent(g_soundHandle);
	g_soundHandle = 0;
	if (g_sound.empty() || !TheAudio)
		return;
	AudioEventRTS ev((AsciiString(g_sound.c_str())));
	if (TheAudio->isValidAudioEvent(&ev))
		g_soundHandle = TheAudio->addAudioEvent(&ev);
}
}

namespace RA3Movie
{

Bool play(const char *name, const char *sound)
{
	stop();
	g_sound = sound ? sound : "";
	playSound();
	if (!name || !*name || !TheVideoPlayer || !TheDisplay || (TheGlobalData && TheGlobalData->m_headless))
		return FALSE;
	g_stream = TheVideoPlayer->open(AsciiString(name));
	if (!g_stream)
	{
		fprintf(stderr, "[ra3movie] no movie %s\n", name);
		return FALSE;
	}
	g_buffer = TheDisplay->createVideoBuffer();
	if (!g_buffer || !g_buffer->allocate(g_stream->width(), g_stream->height()))
	{
		delete g_buffer;
		g_buffer = nullptr;
		g_stream->close();
		g_stream = nullptr;
		return FALSE;
	}
	g_name = name;
	g_startTime = std::chrono::steady_clock::now();
	g_endSeconds = 0.0;
	fprintf(stderr, "[ra3movie] %s: %d x %d, %d frames\n", name, g_stream->width(), g_stream->height(),
	        g_stream->frameCount());
	return TRUE;
}

void replaySound()
{
	playSound();
}

const char *name()
{
	return g_name.c_str();
}

void stop()
{
	if (g_soundHandle && TheAudio)
		TheAudio->removeAudioEvent(g_soundHandle);
	g_soundHandle = 0;
	g_sound.clear();
	g_name.clear();
	if (g_stream)
		g_stream->close();
	g_stream = nullptr;
	delete g_buffer;
	g_buffer = nullptr;
	g_ended = FALSE;
	g_haveFrame = FALSE;
	g_endSeconds = 0.0;
}

Bool shown()
{
	return g_buffer != nullptr;
}

Bool ended()
{
	return g_ended;
}

Int frame()
{
	return g_stream ? g_stream->frameIndex() : 0;
}

Int frameCount()
{
	return g_stream ? g_stream->frameCount() : 0;
}

double seconds()
{
	if (!g_buffer)
		return 0.0;
	if (g_ended)
		return g_endSeconds;
	return std::chrono::duration<double>(std::chrono::steady_clock::now() - g_startTime).count();
}

void update()
{
	if (!g_stream || !g_buffer || g_ended)
		return;
	if (!g_stream->isFrameReady())
		return;
	g_stream->frameDecompress();
	g_stream->frameRender(g_buffer);
	g_haveFrame = TRUE;
	// (the last frame shown: it stays; a stream that does not know how many it has wraps to 0 after its last)
	const Int count = g_stream->frameCount();
	if (count > 0 && g_stream->frameIndex() + 1 >= count)
	{
		g_endSeconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - g_startTime).count();
		g_ended = TRUE;
		return;
	}
	g_stream->frameNext();
	if (count <= 0 && g_stream->frameIndex() == 0)
	{
		g_endSeconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - g_startTime).count();
		g_ended = TRUE;
	}
}

void draw(Int x0, Int y0, Int x1, Int y1)
{
	if (g_buffer && g_haveFrame && TheDisplay && x1 > x0 && y1 > y0)
		TheDisplay->drawVideoBuffer(g_buffer, x0, y0, x1, y1);
}

} // namespace RA3Movie
