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

// RA3Music.cpp -- OpenCNC (Red Alert 3, R7.7): Red Alert 3's music from its data. See RA3Music.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "GameLogic/RA3Scripts.h"
#include "GameClient/RA3Music.h"

#include "Common/ArchiveFileSystem.h"
#include "Common/AudioAffect.h"
#include "Common/AudioEventRTS.h"
#include "Common/FileSystem.h"
#include "Common/GameAudio.h"
#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "Common/RA3Profile.h"
#include "Common/SageAssetManager.h"
#include "Common/SageAudio.h"
#include "Common/SagePathMusic.h"
#include "Common/SageSettings/SageAudioSettings.h"
#include "Common/file.h"
#include "GameClient/RA3AudioSettings4.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/RA3Pathfinder.h"

#include <algorithm>
#include <condition_variable>
#include <cstdarg>
#include <cstdio>
#include <deque>
#include <memory>
#include <mutex>
#include <thread>

namespace
{
// the value the nodes' branches are chosen by: 0 goes on (a node with two branches goes back round a loop for 1
// and more; the data's loops are not cut to join, what follows is)
const int CONTROL = 0;
// samples made ready ahead of the one playing
const int AHEAD = 2;
const unsigned FADE_MS = 1000;

void say(const char *format, ...)
{
	char buf[512];
	va_list args;
	va_start(args, format);
	vsnprintf(buf, sizeof(buf), format, args);
	va_end(args);
	DEBUG_LOG(("RA3Music: %s", buf));
	fprintf(stderr, "[ra3music] %s\n", buf);
}

unsigned randomBelow(unsigned below)
{
	// (the interface's own: the game's logic has its own random numbers, which this must not touch)
	static unsigned seed = timeGetTime();
	seed = seed * 1103515245u + 12345u;
	return below ? (seed >> 16) % below : 0;
}

struct Track
{
	std::string path;
	File *file = nullptr;
	Sage::PathMusicTrackFile mus;
	uint32_t firstHeader = 0;
	std::vector<uint8_t> headers;   ///< the codec headers from firstHeader * 16 on
};

struct Job
{
	unsigned generation = 0;
	int node = -1;
	std::vector<uint8_t> header, data;
};

struct Ready
{
	unsigned generation = 0;
	int node = -1;
	bool ok = false;
	std::string error;
	Sage::PlayableSound sound;
};

class Music
{
public:
	// (at exit only the thread is stopped: the files and the audio device are gone by then; shutdown did the rest)
	~Music() { stopThread(); }

	bool load();
	bool loaded() const { return m_loaded; }
	int findEvent(const char *name) const;
	bool run(int event, const char *name, bool always);
	void stop(unsigned fadeMs);
	void fadeLevel(bool up, float seconds);
	void setLevel(float level);
	void update();
	void shutdown();
	RA3Music::Status status() const;

private:
	void startPath(int node, const char *event);
	void updateLevel();
	float heardVolume() const { return m_volume < 0 ? 0.0f : m_volume * m_level; }
	void feed(const Sage::MusicOutput *out);
	bool schedule(int node);
	void collect(const Sage::MusicOutput *out);
	void work();
	void stopThread();
	bool readFile(Track &t, uint32_t offset, uint32_t size, std::vector<uint8_t> &out);

	bool m_tried = false;
	bool m_loaded = false;
	Sage::PathMusicMap m_map;
	std::unique_ptr<Sage::PathMusicState> m_state;
	std::vector<Track> m_tracks;
	std::vector<std::pair<int, int>> m_where;   ///< a sample's track and entry

	void *m_sink = nullptr;
	struct Fading
	{
		void *sink;
		UnsignedInt until;
	};
	std::vector<Fading> m_fading;
	std::string m_event;
	unsigned m_generation = 0;
	int m_start = -1;     ///< the node the path starts at (not made ready yet)
	int m_cursor = -1;    ///< the last node made ready
	bool m_ended = true;  ///< the path has no more nodes
	int m_inFlight = 0;   ///< samples the thread makes ready
	int m_playing = -1;   ///< the node playing
	unsigned m_playedMs = 0;
	int m_waiting = 0;
	int m_played = 0;
	float m_volume = -1.0f;
	float m_level = 1.0f;
	float m_levelRate = 0.0f;   ///< a millisecond; 0: it stays
	bool m_levelChanged = false;
	unsigned m_levelTime = 0;
	bool m_wasInGame = false;

	std::thread m_thread;
	std::mutex m_lock;
	std::condition_variable m_wake;
	std::deque<Job> m_jobs;
	std::deque<Ready> m_ready;
	bool m_stopThread = false;
};

Music g_music;

bool Music::readFile(Track &t, uint32_t offset, uint32_t size, std::vector<uint8_t> &out)
{
	if (!t.file)
	{
		// (streaming: straight from the archive, the file is 240 MB)
		t.file = TheArchiveFileSystem ? TheArchiveFileSystem->openFile(t.path.c_str(), File::READ | File::BINARY | File::STREAMING, 0)
		                              : nullptr;
		if (!t.file)
			t.file = TheFileSystem->openFile(t.path.c_str(), File::READ | File::BINARY | File::STREAMING);
		if (!t.file)
			return false;
	}
	if (offset > 0x7FFFFFFFu || t.file->seek(static_cast<Int>(offset), File::START) != static_cast<Int>(offset))
		return false;
	out.resize(size);
	Int got = 0;
	while (got < static_cast<Int>(size))
	{
		const Int n = t.file->read(out.data() + got, static_cast<Int>(size) - got);
		if (n <= 0)
			break;
		got += n;
	}
	return got == static_cast<Int>(size);
}

bool Music::load()
{
	if (m_tried)
		return m_loaded;
	m_tried = true;
	if (!TheSageAssetManager)
		return false;
	Sage::AssetDatabase &db = TheSageAssetManager->database();
	const std::vector<const Sage::Asset *> maps = db.all(Sage::hash("PathMusicMap"));
	if (maps.empty() || !maps.front()->data)
	{
		say("no music map (PathMusicMap)");
		return false;
	}
	const Sage::Asset &m = *maps.front();
	const uint8_t *data = static_cast<const uint8_t *>(m.pointer(4));
	const uint32_t size = m.size >= 12 ? m.u32(8) : 0;
	std::string error;
	if (!data || data + size > m.data + m.size || !m_map.load(data, size, error))
	{
		say("the music map %s cannot be read: %s", m.name, error.c_str());
		return false;
	}

	// the tracks, in the order of their handles (their samples follow one another in the map's list)
	std::vector<const Sage::Asset *> tracks = db.all(Sage::hash("PathMusicTrack"));
	std::sort(tracks.begin(), tracks.end(), [](const Sage::Asset *a, const Sage::Asset *b) {
		const uint32_t ha = a->data && a->size >= 0x1C ? a->u32(0x18) & 0xFF : 0;
		const uint32_t hb = b->data && b->size >= 0x1C ? b->u32(0x18) & 0xFF : 0;
		return ha < hb;
	});
	for (const Sage::Asset *a : tracks)
	{
		Track t;
		t.path = Sage::cdataPath(*a);
		std::vector<uint8_t> head;
		if (!readFile(t, 0, 8, head) || !readFile(t, 0, static_cast<uint32_t>(Sage::PathMusicTrackFile::headSize(head.data(), head.size())), head)
		    || !t.mus.load(head.data(), head.size(), error) || t.mus.entries.empty())
		{
			say("the music track %s (%s) cannot be read %s", a->name, t.path.c_str(), error.c_str());
			if (t.file)
				t.file->close();
			continue;
		}
		uint32_t lo = 0xFFFFFFFFu, hi = 0;
		for (const Sage::PathMusicTrackFile::Entry &e : t.mus.entries)
		{
			lo = std::min(lo, e.headerId);
			hi = std::max(hi, e.headerId);
		}
		t.firstHeader = lo;
		if (!readFile(t, lo * 16, (hi - lo + 1) * 16, t.headers))
		{
			say("the music track %s: its codec headers cannot be read", a->name);
			t.file->close();
			continue;
		}
		for (size_t i = 0; i < t.mus.entries.size(); ++i)
			m_where.push_back(std::make_pair(static_cast<int>(m_tracks.size()), static_cast<int>(i)));
		m_tracks.push_back(std::move(t));
	}
	// (each sample of the map's list where its track has it)
	size_t mismatched = 0;
	for (size_t i = 0; i < m_map.samples().size() && i < m_where.size(); ++i)
		if (m_tracks[m_where[i].first].mus.entries[m_where[i].second].offset != m_map.samples()[i].offset)
			++mismatched;
	if (m_where.size() != m_map.samples().size() || mismatched)
		say("the music map has %u samples, its tracks %u (%u in other places)", (unsigned)m_map.samples().size(),
		    (unsigned)m_where.size(), (unsigned)mismatched);
	m_state.reset(new Sage::PathMusicState(m_map));
	m_loaded = !m_tracks.empty();
	m_thread = std::thread([this] { work(); });
	say("music: %u nodes, %u events, %u samples in %u tracks", (unsigned)m_map.nodes().size(),
	    (unsigned)m_map.events().size(), (unsigned)m_where.size(), (unsigned)m_tracks.size());
	return m_loaded;
}

int Music::findEvent(const char *name) const
{
	if (!name || !*name || !TheSageAssetManager)
		return -1;
	const Sage::Asset *a = TheSageAssetManager->find("PathMusicEvent", name);
	if (!a || !a->data || a->size < 8)
		return -1;
	return m_map.findEvent(a->u32(4));
}

bool Music::run(int event, const char *name, bool always)
{
	if (event < 0)
		return false;
	if (!always && m_event == name && !m_ended)
		return true;
	const int node = m_state->trigger(event, &randomBelow);
	if (node == -2 && Sage::PathMusicMap::pathMusicDecodeNewOn())
		stop(FADE_MS);
	else if (node >= 0)
		startPath(node, name);
	return true;
}

void Music::startPath(int node, const char *event)
{
	const Sage::MusicOutput *out = Sage::musicOutput();
	if (m_sink && out)
	{
		out->fade(m_sink, 0.0f, FADE_MS);
		m_fading.push_back(Fading{m_sink, timeGetTime() + FADE_MS + 100});
	}
	m_sink = out ? out->open() : nullptr;
	if (m_sink)
		out->volume(m_sink, heardVolume());
	{
		std::lock_guard<std::mutex> g(m_lock);
		++m_generation;
		m_jobs.clear();
	}
	m_inFlight = 0;
	m_start = node;
	m_cursor = -1;
	m_ended = false;
	m_event = event;
	m_playing = -1;
	m_playedMs = 0;
	m_waiting = 0;
	m_played = 0;
	say("%s: from node %d", event, node);
}

void Music::stop(unsigned fadeMs)
{
	const Sage::MusicOutput *out = Sage::musicOutput();
	if (m_sink && out)
	{
		out->fade(m_sink, 0.0f, fadeMs);
		m_fading.push_back(Fading{m_sink, timeGetTime() + fadeMs + 100});
	}
	m_sink = nullptr;
	{
		std::lock_guard<std::mutex> g(m_lock);
		++m_generation;
		m_jobs.clear();
	}
	m_inFlight = 0;
	m_ended = true;
	m_start = m_cursor = -1;
	if (!m_event.empty())
		say("%s: stopped", m_event.c_str());
	m_event.clear();
	m_playing = -1;
	m_playedMs = 0;
	m_waiting = 0;
}

// a node's sample read and given to the thread
bool Music::schedule(int node)
{
	const int sample = m_map.nodes()[node].sample;
	if (sample < 0 || static_cast<size_t>(sample) >= m_where.size())
	{
		say("node %d: no sample %d", node, sample);
		return false;
	}
	Track &t = m_tracks[m_where[sample].first];
	const Sage::PathMusicTrackFile::Entry &e = t.mus.entries[m_where[sample].second];
	Job job;
	job.node = node;
	const size_t at = size_t(e.headerId - t.firstHeader) * 16;
	if (at + 16 > t.headers.size())
		return false;
	job.header.assign(t.headers.begin() + at, t.headers.begin() + at + 16);
	if (!readFile(t, e.offset * 128, e.size, job.data))
	{
		say("node %d: sample %d cannot be read", node, sample);
		return false;
	}
	{
		std::lock_guard<std::mutex> g(m_lock);
		job.generation = m_generation;
		m_jobs.push_back(std::move(job));
	}
	m_wake.notify_one();
	++m_inFlight;
	return true;
}

void Music::feed(const Sage::MusicOutput *out)
{
	int playing = -1, waiting = 0;
	unsigned ms = 0;
	out->state(m_sink, &playing, &waiting, &ms);
	if (playing >= 0 && playing != m_playing)
		++m_played;
	m_playing = playing;
	m_playedMs = ms;
	m_waiting = waiting;
	for (int guard = 0; !m_ended && waiting + m_inFlight < AHEAD && guard < 8; ++guard)
	{
		int node = -1;
		if (Sage::PathMusicMap::pathMusicDecodeNewOn())
		{
			if (m_start >= 0)
			{
				node = m_start;
				m_start = -1;
			}
			else
			{
				node = m_state->stepNext(&randomBelow);
			}
		}
		else
		{
			node = m_start >= 0 ? m_start : m_state->next(m_cursor, CONTROL);
			m_start = -1;
			node = m_state->playable(node, CONTROL);
		}
		if (node < 0)
		{
			m_ended = true;
			say("%s: the path ends after node %d", m_event.c_str(), m_cursor);
			break;
		}
		m_cursor = node;
		if (!schedule(node))
			continue;
	}
}

void Music::collect(const Sage::MusicOutput *out)
{
	std::deque<Ready> ready;
	{
		std::lock_guard<std::mutex> g(m_lock);
		ready.swap(m_ready);
	}
	for (Ready &r : ready)
	{
		if (r.generation != m_generation)
			continue;
		--m_inFlight;
		if (!r.ok)
		{
			say("node %d: %s", r.node, r.error.c_str());
			continue;
		}
		if (m_sink)
			out->queue(m_sink, std::move(r.sound), r.node);
	}
}

void Music::work()
{
	for (;;)
	{
		Job job;
		{
			std::unique_lock<std::mutex> g(m_lock);
			m_wake.wait(g, [this] { return m_stopThread || !m_jobs.empty(); });
			if (m_stopThread)
				return;
			job = std::move(m_jobs.front());
			m_jobs.pop_front();
		}
		Ready r;
		r.generation = job.generation;
		r.node = job.node;
		r.ok = Sage::makePlayable(job.header.data(), job.header.size(), job.data.data(), job.data.size(), r.sound, r.error);
		std::lock_guard<std::mutex> g(m_lock);
		m_ready.push_back(std::move(r));
	}
}

static bool scriptOpParityOn()
{
	if (!TheGlobalData || !TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return false;
	const char *v = GGC_LOGIC_ENV("GGC_RA3_SCRIPT_OP_PARITY_OLD");
	return !(v != nullptr && v[0] == '1');
}

void Music::fadeLevel(bool up, float seconds)
{
	if (seconds <= 0.0f)
	{
		if (scriptOpParityOn())
			setLevel(up ? 1.0f : 0.0f);		// (0x4FCFA0 / 0x4FCFD0: <= 0s snaps gain immediately)
		return;
	}
	m_levelRate = (up ? 1.0f : -1.0f) / (seconds * 1000.0f);
	m_levelTime = timeGetTime();
}

void Music::setLevel(float level)
{
	m_levelChanged = m_levelChanged || level != m_level;
	m_level = level;
	m_levelRate = 0.0f;
}

void Music::updateLevel()
{
	if (m_levelRate == 0.0f)
		return;
	const unsigned now = timeGetTime();
	const float level = m_level + m_levelRate * static_cast<float>(now - m_levelTime);
	const bool up = m_levelRate > 0.0f;
	m_levelTime = now;
	m_levelChanged = true;
	if (up ? level < 1.0f : level > 0.0f)
	{
		m_level = level;
		return;
	}
	m_level = up ? 1.0f : 0.0f;
	m_levelRate = 0.0f;
	if (!up && !scriptOpParityOn())
		stop(0);
}

void Music::update()
{
	updateLevel();
	if (!m_loaded)
		return;
	const Sage::MusicOutput *out = Sage::musicOutput();
	if (!out)
	{
		// (the device is gone: what was open went with it)
		m_sink = nullptr;
		m_fading.clear();
		return;
	}
	// a game starting stops shell music only when the in-game dynamic PathMusic state machine is disabled
	const bool inGame = TheGameLogic && TheGameLogic->isInGame() && !TheGameLogic->isInShellGame();
	if (inGame && !m_wasInGame && !m_event.empty() && !RA3AudioSettings4::pathMusicDynamicOn())
		stop(FADE_MS);
	if (m_wasInGame && !inGame)
		setLevel(1.0f);
	m_wasInGame = inGame;

	float volume = 0.0f;
	if (TheAudio && TheAudio->isOn(AudioAffect_Music))
	{
		volume = TheAudio->getVolume(AudioAffect_Music) * RA3Scripts::soundLevel(AsciiString::TheEmptyString);
		if (RA3AudioEngine::isActive() && RA3AudioEngine::duckingOn())
		{
			// 0x00504840 AudioPath_gain multiplies PathMusic by dword_CDB0CC (submix[AVS_MUSIC][2D][duck|fade]).
			volume *= SageAudioSettings::get().m_volumeMultiplierFor2DSounds
				* RA3AudioEngine::getSubmixDuckMultiplier(AVS_MUSIC);
		}
	}
	if (volume != m_volume || m_levelChanged)
	{
		m_volume = volume;
		m_levelChanged = false;
		if (m_sink)
			out->volume(m_sink, heardVolume());
	}

	const UnsignedInt now = timeGetTime();
	for (size_t i = 0; i < m_fading.size();)
	{
		if (static_cast<Int>(now - m_fading[i].until) >= 0)
		{
			out->close(m_fading[i].sink);
			m_fading.erase(m_fading.begin() + i);
		}
		else
			++i;
	}

	collect(out);
	if (m_sink)
		feed(out);
}

void Music::stopThread()
{
	if (m_thread.joinable())
	{
		{
			std::lock_guard<std::mutex> g(m_lock);
			m_stopThread = true;
		}
		m_wake.notify_all();
		m_thread.join();
	}
}

void Music::shutdown()
{
	stopThread();
	if (const Sage::MusicOutput *out = Sage::musicOutput())
	{
		if (m_sink)
			out->close(m_sink);
		for (const Fading &f : m_fading)
			out->close(f.sink);
	}
	m_sink = nullptr;
	m_fading.clear();
	for (Track &t : m_tracks)
		if (t.file)
		{
			t.file->close();
			t.file = nullptr;
		}
	m_tracks.clear();
	m_loaded = false;
}

RA3Music::Status Music::status() const
{
	RA3Music::Status s;
	s.event = m_event;
	s.output = m_sink != nullptr;
	int activeNode = m_playing;
	if (activeNode < 0 && !m_ended && Sage::PathMusicMap::pathMusicDecodeNewOn())
		activeNode = (m_cursor >= 0) ? m_cursor : m_start;
	s.node = activeNode;
	s.sample = activeNode >= 0 && static_cast<size_t>(activeNode) < m_map.nodes().size() ? m_map.nodes()[activeNode].sample : -1;
	s.seconds = m_playedMs / 1000.0;
	s.queued = m_waiting + m_inFlight;
	s.played = m_played;
	return s;
}
} // namespace

namespace
{
struct DirectTrackState
{
	std::string event;
	AudioHandle handle = 0;
	bool playing = false;
	unsigned startMs = 0;
	int played = 0;
};
DirectTrackState g_directTrack;

void stopDirectTrack()
{
	if (g_directTrack.playing && g_directTrack.handle != 0 && TheAudio)
		TheAudio->removeAudioEvent(g_directTrack.handle);
	g_directTrack.handle = 0;
	g_directTrack.playing = false;
	g_directTrack.event.clear();
}

bool playDirectTrack(const char *event, bool forceRestart)
{
	if (!event || !*event)
	{
		stopDirectTrack();
		return true;
	}
	const bool validateCc3 = RA3Profile::tiberiumCampaignUiActive();
	if (!forceRestart && g_directTrack.event == event && g_directTrack.playing)
	{
		if (!validateCc3 || !TheAudio || TheAudio->isCurrentlyPlaying(g_directTrack.handle))
			return true;
	}
	if (validateCc3 && TheAudio)
	{
		AudioEventRTS probe{AsciiString(event)};
		if (!TheAudio->isValidAudioEvent(&probe))
			return false;
	}
	stopDirectTrack();
	g_directTrack.event = event;
	g_directTrack.startMs = timeGetTime();
	++g_directTrack.played;
	if (TheAudio)
	{
		AudioEventRTS ev{AsciiString(event)};
		g_directTrack.handle = TheAudio->addAudioEvent(&ev);
		g_directTrack.playing = true;
	}
	return true;
}
} // namespace

namespace RA3Music
{
bool play(const char *event)
{
	if (!event || !*event)
	{
		stopDirectTrack();
		g_music.stop(FADE_MS);
		return true;
	}
	if (!g_music.load())
	{
		if (Sage::tiberiumGame())
			return playDirectTrack(event, false);
		return false;
	}
	const int e = g_music.findEvent(event);
	if (e < 0)
		say("no music event %s", event);
	return g_music.run(e, event, false);
}

bool event(const char *event)
{
	if (!g_music.load())
	{
		if (Sage::tiberiumGame())
			return playDirectTrack(event, true);
		return false;
	}
	const int e = g_music.findEvent(event);
	if (e < 0)
		say("no music event %s", event ? event : "");
	return g_music.run(e, event ? event : "", true);
}

void stop(unsigned fadeMs)
{
	stopDirectTrack();
	g_music.stop(fadeMs);
}

void fadeLevel(bool up, float seconds)
{
	g_music.fadeLevel(up, seconds);
}

void setLevel(float level)
{
	g_music.setLevel(level);
}

Status status()
{
	Status s = g_music.status();
	if (s.event.empty() && !g_directTrack.event.empty())
	{
		s.event = g_directTrack.event;
		s.output = g_directTrack.playing;
		s.seconds = (timeGetTime() - g_directTrack.startMs) / 1000.0;
		s.played = g_directTrack.played;
	}
	return s;
}

void update()
{
	g_music.update();
}

void shutdown()
{
	g_music.shutdown();
}
} // namespace RA3Music
