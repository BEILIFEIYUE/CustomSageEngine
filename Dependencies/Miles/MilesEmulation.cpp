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

// Miles Sound System subset on top of miniaudio. See MilesEmulation.h.
//
// Threads:
//  * the game thread(s) call the AIL_* functions;
//  * miniaudio's audio thread mixes, and only flags voices that reached their end;
//  * a service thread (the stand-in for the Miles timer thread) turns those flags
//    into loop restarts and end-of-sample/stream callbacks.
// All voice state is guarded by one recursive mutex. Callbacks are invoked with
// that mutex released, because they call back into the game, which takes its own
// locks and then calls AIL_* functions again.
//
// Diagnostics: MILES_EMU_TRACE=1 prints device, stream and error information to
// stderr.

#include "MilesEmulation.h"

#include <algorithm>
#include <atomic>
#include <cstdarg>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <thread>
#include <vector>

#if defined(_MSC_VER)
#pragma warning(push, 0)
#endif
#include "miniaudio.h"
#if defined(_MSC_VER)
#pragma warning(pop)
#endif

// The opaque Miles handle types the engine passes around. HSAMPLE, HSTREAM and
// HAUDIO are pointers to these; H3DSAMPLE and the listener are H3DPOBJECTs and
// point to the same Voice structure (whose first member is an int, like the
// placeholder h3DPOBJECT in mss.h).
struct _SAMPLE;
struct _STREAM;
struct _AUDIO;

namespace MilesEmu
{
namespace
{

enum VoiceKind
{
	VK_SAMPLE = 0x53414d31,     // 2D sample
	VK_SAMPLE3D = 0x53414d33,   // 3D sample
	VK_STREAM = 0x5354524d,     // stream (also used for HAUDIO)
	VK_LISTENER = 0x4c49534e,   // 3D listener
};

enum { USER_DATA_SLOTS = 8 };

// One sound being played by a voice. A voice has two, so that the next sound of
// a chain (the game plays looping and multi-part sounds as a series of samples
// on the same handle) can be scheduled to start exactly where the previous one
// ends while that one plays out its last milliseconds.
struct Playback
{
	ma_sound sound;
	bool soundInit = false;
	ma_audio_buffer_ref buffer;   // samples: the PCM inside the game's WAV image
	bool bufferInit = false;
	ma_decoder decoder;           // streams
	bool decoderInit = false;
	std::vector<unsigned char> streamData;   // streams: the whole compressed file
	float appliedGain = -1.0f;    // last target gain sent to this slot's fader
	ma_uint64 fadeInEndFrame = 0; // engine frame at which initial anti-click fade-in completes
};

struct Voice
{
	int kind = 0;

	Playback slot[2];
	int cur = 0;
	Playback &pb() { return slot[cur]; }
	void *file = nullptr;         // unused (kept for releaseSound)

	bool endNotified = false;     // end callback already sent ahead of the real end
	ma_uint64 endTime = 0;        // engine time (frames) at which the current sound ends
	bool chainPending = false;    // next start continues seamlessly at endTime
	double endNotice = 0.030;     // seconds before its end the game is told of it

	float volume = 1.0f;
	float pan = 0.5f;
	float lastGain = 1.0f;        // gain last handed to the fader
	S32 nativeRate = 22050;
	S32 playbackRate = 22050;
	S32 loopCount = 1;            // Miles: 0 = forever, n = play n times
	S32 userData[USER_DATA_SLOTS] = {};
	bool started = false;         // started and not stopped
	bool paused = false;
	std::atomic<bool> ended{false};

	AIL_sample_callback eos = nullptr;
	AIL_3dsample_callback eos3D = nullptr;
	AIL_stream_callback streamCallback = nullptr;

	// 3D
	float position[3] = { 0.0f, 0.0f, 0.0f };
	float face[3] = { 0.0f, 1.0f, 0.0f };
	float minDistance = 1.0f;
	float maxDistance = 1000.0f;
	float occlusion = 0.0f;
};

typedef std::recursive_mutex Mutex;
typedef std::lock_guard<Mutex> Lock;

Mutex &mutex()
{
	static Mutex m;
	return m;
}

ma_engine g_engine;
bool g_engineInit = false;
DIG_DRIVER g_driver;
bool g_driverOpen = false;
Voice *g_listener = nullptr;
std::vector<Voice *> g_voices;          // every live voice, for listener updates and the service thread
std::vector<Voice *> g_dead;            // closed voices, freed by the service thread once no callback can reference them
std::thread g_service;
std::atomic<bool> g_serviceStop{false};
HANDLE g_wake = nullptr;
char g_lastError[256] = "";
char g_redistDir[260] = "";

AIL_file_open_callback g_fileOpen = nullptr;
AIL_file_close_callback g_fileClose = nullptr;
AIL_file_seek_callback g_fileSeek = nullptr;
AIL_file_read_callback g_fileRead = nullptr;

// The one 3D provider: the game selects "Miles Fast 2D Positional Audio"
// whenever DirectSound reports a stereo setup, and falls back to it otherwise.
char g_providerName[] = "Miles Fast 2D Positional Audio";
HPROVIDER const g_provider = reinterpret_cast<HPROVIDER>(static_cast<uintptr_t>(0x4d334431));

bool traceOn()
{
	static int s_on = -1;
	if (s_on < 0) {
		const char *v = std::getenv("MILES_EMU_TRACE");
		s_on = (v != nullptr && v[0] == '1') ? 1 : 0;
	}
	return s_on == 1;
}

void trace(const char *fmt, ...)
{
	if (!traceOn())
		return;
	va_list ap;
	va_start(ap, fmt);
	std::fputs("miles: ", stderr);
	std::vfprintf(stderr, fmt, ap);
	std::fputc('\n', stderr);
	std::fflush(stderr);
	va_end(ap);
}

void setError(const char *msg)
{
	std::snprintf(g_lastError, sizeof(g_lastError), "%s", msg);
	trace("error: %s", msg);
}

// --- handles ------------------------------------------------------------------
Voice *voiceOf(const void *handle, int kind)
{
	Voice *v = const_cast<Voice *>(static_cast<const Voice *>(handle));
	return (v != nullptr && v->kind == kind) ? v : nullptr;
}

Voice *sampleOf(HSAMPLE s) { return voiceOf(s, VK_SAMPLE); }
Voice *sample3DOf(H3DSAMPLE s) { return voiceOf(s, VK_SAMPLE3D); }
Voice *streamOf(HSTREAM s) { return voiceOf(s, VK_STREAM); }
Voice *streamOf(HAUDIO a) { return voiceOf(a, VK_STREAM); }

Voice *object3DOf(H3DPOBJECT o)
{
	Voice *v = reinterpret_cast<Voice *>(o);
	return (v != nullptr && (v->kind == VK_SAMPLE3D || v->kind == VK_LISTENER)) ? v : nullptr;
}

void registerVoice(Voice *v) { g_voices.push_back(v); }

void unregisterVoice(Voice *v)
{
	g_voices.erase(std::remove(g_voices.begin(), g_voices.end(), v), g_voices.end());
}

// --- master output --------------------------------------------------------------
// Runs on the audio thread after all voices are mixed.
//
// The game's mix runs hot: in heavy combat, simultaneous cannon fire and multi-layer
// explosions easily sum to 2x-4x full scale. A zero-lookahead limiter lets the first
// 1-2 ms of every transient hit the hard clamp (audible crackle) and modulates low-
// frequency explosion waveforms across zero crossings. Instead we use a fixed 0.70
// headroom followed by a true 4 ms lookahead stereo/multichannel-linked peak limiter
// with a 20 ms peak-hold window and 150 ms smooth release: gain glides down cleanly
// over the 4 ms preceding any transient peak so zero samples ever clip, while the
// 20 ms hold prevents audio-rate waveform riding on bass booms and concurrent loops.
const float kMasterGain = 0.7f;
const float kCeiling = 0.95f;

enum
{
	MAX_LIMITER_CHANNELS = 8,
	MAX_LOOKAHEAD_FRAMES = 1024,   // >= 4 ms up to 192 kHz (192 frames at 48 kHz)
};

struct LookaheadLimiter
{
	float audioRing[MAX_LOOKAHEAD_FRAMES * MAX_LIMITER_CHANNELS] = {};
	float targetRing[MAX_LOOKAHEAD_FRAMES] = {};
	ma_uint32 lookaheadFrames = 0;
	ma_uint32 holdFrames = 0;
	ma_uint32 ringPos = 0;
	ma_uint32 overCeilingCount = 0;
	ma_uint32 holdRemaining = 0;
	ma_uint32 configuredRate = 0;
	ma_uint32 configuredChannels = 0;
	float gain = 1.0f;

	void reset(ma_uint32 rate, ma_uint32 channels)
	{
		configuredRate = rate;
		configuredChannels = channels;
		ma_uint32 la = rate > 0 ? (rate * 4u + 500u) / 1000u : 192u;
		if (la < 16u) la = 16u;
		if (la > MAX_LOOKAHEAD_FRAMES) la = MAX_LOOKAHEAD_FRAMES;
		lookaheadFrames = la;
		holdFrames = rate > 0 ? (rate * 20u + 500u) / 1000u : 960u;
		ringPos = 0;
		overCeilingCount = 0;
		holdRemaining = 0;
		gain = 1.0f;
		std::memset(audioRing, 0, sizeof(audioRing));
		for (ma_uint32 i = 0; i < MAX_LOOKAHEAD_FRAMES; ++i)
			targetRing[i] = 1.0f;
	}
};

LookaheadLimiter g_limiter;

FILE *g_record = nullptr;   // MILES_EMU_RECORD=<file.raw>: final output, f32 interleaved
bool g_mute = false;        // MILES_EMU_MUTE=1: everything plays, but the device gets silence (tests)

// Mixer timing (MILES_EMU_TRACE): a callback that arrives much later than one
// period after the previous one means the device ran dry (an audible dropout).
// Sub-millisecond back-to-back split chunks from miniaudio's stack converter
// are coalesced into one device wakeup period.
LARGE_INTEGER g_lastCallback = {};
ma_uint64 g_wakeupFrames = 0;
unsigned g_lateCallbacks = 0, g_callbacks = 0, g_limitedFrames = 0;
double g_worstGapMs = 0.0;

void noteCallbackTiming(ma_uint64 frameCount)
{
	LARGE_INTEGER now, freq;
	::QueryPerformanceCounter(&now);
	::QueryPerformanceFrequency(&freq);
	if (g_lastCallback.QuadPart != 0) {
		const double gapMs = double(now.QuadPart - g_lastCallback.QuadPart) * 1000.0 / double(freq.QuadPart);
		if (gapMs < 2.0) {
			g_wakeupFrames += frameCount;
			g_lastCallback = now;
		} else {
			const double chunkMs = double(g_wakeupFrames > 0 ? g_wakeupFrames : frameCount)
				* 1000.0 / double(ma_engine_get_sample_rate(&g_engine));
			const double periodMs = chunkMs > 20.0 ? chunkMs : 20.0;
			if (gapMs > g_worstGapMs) g_worstGapMs = gapMs;
			if (gapMs > periodMs * 2.5) ++g_lateCallbacks;
			g_wakeupFrames = frameCount;
			g_lastCallback = now;
		}
	} else {
		g_wakeupFrames = frameCount;
		g_lastCallback = now;
	}
	if (++g_callbacks % 500 == 0)
		trace("mixer: %u callbacks, %u late, worst gap %.1f ms, %u frames limited",
			g_callbacks, g_lateCallbacks, g_worstGapMs, g_limitedFrames);
}

void masterOutput(void *, float *frames, ma_uint64 frameCount)
{
	if (traceOn())
		noteCallbackTiming(frameCount);
	const ma_uint32 channels = ma_engine_get_channels(&g_engine);
	const ma_uint32 rateU32 = ma_engine_get_sample_rate(&g_engine);
	if (channels == 0 || channels > MAX_LIMITER_CHANNELS || rateU32 == 0)
		return;
	if (g_limiter.configuredRate != rateU32 || g_limiter.configuredChannels != channels || g_limiter.lookaheadFrames == 0)
		g_limiter.reset(rateU32, channels);

	const float rate = float(rateU32);
	const float release = 1.0f - std::exp(-1.0f / (0.150f * rate));
	const ma_uint32 L = g_limiter.lookaheadFrames;
	ma_uint32 pos = g_limiter.ringPos;
	ma_uint32 overCount = g_limiter.overCeilingCount;
	ma_uint32 holdRem = g_limiter.holdRemaining;
	float g = g_limiter.gain;

	for (ma_uint64 f = 0; f < frameCount; ++f) {
		float *x = frames + f * channels;
		float inSamples[MAX_LIMITER_CHANNELS];
		float peak = 0.0f;
		for (ma_uint32 c = 0; c < channels; ++c) {
			const float v = x[c] * kMasterGain;
			inSamples[c] = v;
			const float a = v < 0.0f ? -v : v;
			if (a > peak) peak = a;
		}
		const float inTarget = peak > kCeiling ? (kCeiling / peak) : 1.0f;

		float *slotAudio = g_limiter.audioRing + size_t(pos) * channels;
		const float outTarget = g_limiter.targetRing[pos];
		if (outTarget < 1.0f && overCount > 0)
			--overCount;
		if (g > outTarget)
			g = outTarget;
		if (g < 0.999f)
			++g_limitedFrames;
		for (ma_uint32 c = 0; c < channels; ++c) {
			const float y = slotAudio[c] * g;
			x[c] = y > 1.0f ? 1.0f : (y < -1.0f ? -1.0f : y);
			slotAudio[c] = inSamples[c];
		}
		g_limiter.targetRing[pos] = inTarget;
		if (inTarget < 1.0f)
			++overCount;
		if (++pos >= L)
			pos = 0;

		float minTarget = 1.0f;
		float minSlope = 0.0f;
		if (overCount > 0) {
			ma_uint32 idx = pos;
			for (ma_uint32 d = 1; d <= L; ++d) {
				const float t = g_limiter.targetRing[idx];
				if (t < minTarget)
					minTarget = t;
				if (t < g) {
					const float s = (t - g) / float(d);
					if (s < minSlope)
						minSlope = s;
				}
				if (++idx >= L)
					idx = 0;
			}
		}

		if (minSlope < 0.0f) {
			g += minSlope;
			if (g < minTarget)
				g = minTarget;
			holdRem = g_limiter.holdFrames;
		} else if (minTarget <= g + 1.0e-5f) {
			g = minTarget;
			holdRem = g_limiter.holdFrames;
		} else if (holdRem > 0) {
			--holdRem;
		} else {
			g += release * (minTarget - g);
			if (g > minTarget)
				g = minTarget;
		}
	}

	g_limiter.ringPos = pos;
	g_limiter.overCeilingCount = overCount;
	g_limiter.holdRemaining = holdRem;
	g_limiter.gain = g;

	if (g_record != nullptr)
		std::fwrite(frames, sizeof(float), size_t(frameCount * channels), g_record);
	if (g_mute)
		std::memset(frames, 0, size_t(frameCount * channels) * sizeof(float));
}

// --- sound lifetime -----------------------------------------------------------
void releasePlayback(Playback &p)
{
	if (p.soundInit) {
		ma_sound_stop(&p.sound);
		ma_sound_uninit(&p.sound);
		p.soundInit = false;
	}
	if (p.bufferInit) {
		ma_audio_buffer_ref_uninit(&p.buffer);
		p.bufferInit = false;
	}
	if (p.decoderInit) {
		ma_decoder_uninit(&p.decoder);
		p.decoderInit = false;
	}
	std::vector<unsigned char>().swap(p.streamData);
	p.appliedGain = -1.0f;
	p.fadeInEndFrame = 0;
}

// Releases both playbacks of the voice (hard stop).
void releaseSound(Voice *v)
{
	releasePlayback(v->slot[0]);
	releasePlayback(v->slot[1]);
	v->started = false;
	v->paused = false;
	v->ended = false;
	v->endNotified = false;
	v->chainPending = false;
}

// Ends a sound with a 5 ms fade instead of cutting the waveform mid-cycle,
// which clicks. Also fades any still-audible retired chain tail in the other slot.
void stopWithFade(Voice *v)
{
	const ma_uint64 fadeFrames = std::max<ma_uint32>(1u, ma_engine_get_sample_rate(&g_engine) / 200u);
	const ma_uint64 now = ma_engine_get_time_in_pcm_frames(&g_engine);
	Playback &cur = v->pb();
	if (cur.soundInit) {
		if (ma_node_get_state_time(&cur.sound, ma_node_state_started) > now)
			ma_sound_stop(&cur.sound);
		else if (ma_sound_is_playing(&cur.sound))
			ma_sound_stop_with_fade_in_pcm_frames(&cur.sound, fadeFrames);
	}
	Playback &other = v->slot[v->cur ^ 1];
	if (other.soundInit && ma_sound_is_playing(&other.sound)) {
		if (ma_node_get_state_time(&other.sound, ma_node_state_stopped) > now + fadeFrames)
			ma_sound_stop_with_fade_in_pcm_frames(&other.sound, fadeFrames);
	}
}

// The previous sound is still playing out its tail and a new one is about to be
// attached: keep the old one in the other slot (silencing its end callback) and
// free whatever that slot held before.
bool retireForChain(Voice *v)
{
	Playback &old = v->pb();
	if (!old.soundInit || !ma_sound_is_playing(&old.sound))
		return false;
	const bool chain = v->endNotified;
	if (!chain && v->started)
		return false;   // still really playing: the caller replaces it outright
	// Either the tail after the early end notification (continue gaplessly),
	// or a sound the game just ended that is still fading out (let the fade
	// finish; cutting it here is what made stolen voices pop).
	ma_sound_set_end_callback(&old.sound, nullptr, nullptr);
	v->cur ^= 1;
	releasePlayback(v->pb());
	v->started = false;
	v->paused = false;
	v->ended = false;
	v->endNotified = false;
	v->chainPending = chain;
	return true;
}

void onSoundEnd(void *userData, ma_sound *)
{
	// Audio thread: only flag it; the service thread does the rest.
	Voice *v = static_cast<Voice *>(userData);
	v->ended = true;
	if (g_wake != nullptr)
		::SetEvent(g_wake);
}

bool initSound(Voice *v, ma_data_source *source)
{
	if (!g_engineInit) {
		setError("no audio device");
		return false;
	}
	// 3D samples are panned by miniaudio's spatializer, which interpolates the
	// channel gains as the direction changes (stepping the pan every frame for a
	// fast helicopter or a shell flying past clicked). Distance attenuation is
	// done here instead (applyMix), to keep the Miles min/max distance model.
	const bool spatial = v->kind == VK_SAMPLE3D;
	const ma_uint32 flags = spatial ? 0 : MA_SOUND_FLAG_NO_SPATIALIZATION;
	Playback &p = v->pb();
	if (ma_sound_init_from_data_source(&g_engine, source, flags, nullptr, &p.sound) != MA_SUCCESS) {
		setError("ma_sound_init_from_data_source failed");
		return false;
	}
	p.soundInit = true;
	// Initialize the node's fader to 0 while still stopped so a subsequent relative
	// fade (-1 -> target) before the audio thread's first pass can never read
	// ma_fader_init's default 1.0f and blast a 10 ms full-scale spike.
	ma_fader_set_fade(&p.sound.engineNode.fader, 0.0f, 0.0f, 0);
	p.appliedGain = -1.0f;
	p.fadeInEndFrame = 0;
	// Use balance mode (attenuate opposite channel, <= 1.0x gain), matching Miles'
	// AIL_set_sample_volume_pan; ma_pan_mode_pan folds the opposite channel in on
	// top of the panned channel, boosting panned mono/stereo sounds up to 2.0x (+6 dB).
	ma_sound_set_pan_mode(&p.sound, ma_pan_mode_balance);
	if (spatial) {
		ma_sound_set_attenuation_model(&p.sound, ma_attenuation_model_none);
		ma_sound_set_doppler_factor(&p.sound, 0.0f);
		ma_sound_set_position(&p.sound, v->position[0], v->position[1], v->position[2]);
	}
	ma_sound_set_end_callback(&p.sound, onSoundEnd, v);
	return true;
}

// --- mixing parameters ----------------------------------------------------------
float clamp01(float x) { return x < 0.0f ? 0.0f : (x > 1.0f ? 1.0f : x); }

// "Miles Fast 2D Positional Audio": full volume inside the minimum distance,
// 1/r falloff beyond it, silent beyond the maximum distance; panned by the
// direction to the sample relative to the listener's facing.
float positionalGain(const Voice *v)
{
	if (g_listener == nullptr)
		return 1.0f;
	const float dx = v->position[0] - g_listener->position[0];
	const float dy = v->position[1] - g_listener->position[1];
	const float dz = v->position[2] - g_listener->position[2];
	const float dist = std::sqrt(dx * dx + dy * dy + dz * dz);
	if (dist > v->maxDistance)
		return 0.0f;
	if (dist > v->minDistance && dist > 0.0f)
		return v->minDistance / dist;
	return 1.0f;
}

float computeVoiceGain(const Voice *v)
{
	float gain = v->volume;
	if (v->kind == VK_SAMPLE3D)
		gain *= positionalGain(v) * (1.0f - 0.5f * clamp01(v->occlusion));
	return clamp01(gain);
}

void applyMix(Voice *v)
{
	Playback &p = v->pb();
	if (!p.soundInit)
		return;
	if (v->kind == VK_SAMPLE3D)
		ma_sound_set_position(&p.sound, v->position[0], v->position[1], v->position[2]);
	const float target = computeVoiceGain(v);
	v->lastGain = target;
	if (v->started && !v->paused) {
		const ma_uint64 now = ma_engine_get_time_in_pcm_frames(&g_engine);
		if ((ma_sound_is_playing(&p.sound) || now < p.fadeInEndFrame)
			&& std::fabs(target - p.appliedGain) > 1.0e-4f) {
			const ma_uint32 rate = ma_engine_get_sample_rate(&g_engine);
			if (now < p.fadeInEndFrame) {
				// Preserve the 0.0f start of an in-flight or scheduled anti-click fade-in.
				const ma_uint64 startFrame = ma_node_get_state_time(&p.sound, ma_node_state_started);
				const ma_uint64 baseFrame = startFrame > now ? startFrame : now;
				const ma_uint64 rem = p.fadeInEndFrame > baseFrame ? (p.fadeInEndFrame - baseFrame) : 1;
				ma_sound_set_fade_in_pcm_frames(&p.sound, 0.0f, target, rem);
			} else {
				ma_sound_set_fade_in_pcm_frames(&p.sound, -1.0f, target, std::max<ma_uint32>(1u, rate / 100u));
			}
			p.appliedGain = target;
		}
	} else if (v->started && v->paused) {
		ma_sound_set_fade_in_pcm_frames(&p.sound, target, target, 0);
		p.appliedGain = target;
	} else {
		p.appliedGain = -1.0f;
	}
	if (v->kind != VK_SAMPLE3D)
		ma_sound_set_pan(&p.sound, clamp01(v->pan) * 2.0f - 1.0f);
	if (v->nativeRate > 0 && v->playbackRate > 0)
		ma_sound_set_pitch(&p.sound, static_cast<float>(v->playbackRate) / static_cast<float>(v->nativeRate));
}

// --- WAV images -------------------------------------------------------------------
U32 readU32(const unsigned char *p) { return U32(p[0]) | U32(p[1]) << 8 | U32(p[2]) << 16 | U32(p[3]) << 24; }
unsigned readU16(const unsigned char *p) { return unsigned(p[0]) | unsigned(p[1]) << 8; }

// Parses a RIFF WAVE image. The image has no size argument (Miles does not get
// one either), so the RIFF length is trusted.
bool parseWav(const void *image, AILSOUNDINFO *info)
{
	std::memset(info, 0, sizeof(*info));
	const unsigned char *p = static_cast<const unsigned char *>(image);
	if (p == nullptr || std::memcmp(p, "RIFF", 4) != 0 || std::memcmp(p + 8, "WAVE", 4) != 0)
		return false;
	const U32 riffEnd = 8 + readU32(p + 4);
	U32 off = 12;
	bool haveFmt = false, haveData = false;
	U32 factSamples = 0;
	while (off + 8 <= riffEnd) {
		const unsigned char *chunk = p + off;
		const U32 size = readU32(chunk + 4);
		if (std::memcmp(chunk, "fmt ", 4) == 0 && size >= 16) {
			info->format = S32(readU16(chunk + 8));
			info->channels = S32(readU16(chunk + 10));
			info->rate = readU32(chunk + 12);
			info->block_size = readU16(chunk + 20);
			info->bits = S32(readU16(chunk + 22));
			haveFmt = true;
		} else if (std::memcmp(chunk, "fact", 4) == 0 && size >= 4) {
			factSamples = readU32(chunk + 8);
		} else if (std::memcmp(chunk, "data", 4) == 0) {
			info->data_ptr = chunk + 8;
			info->data_len = size;
			info->initial_ptr = chunk + 8;
			haveData = true;
		}
		off += 8 + size + (size & 1);
	}
	if (!haveFmt || !haveData || info->channels <= 0)
		return false;
	if (info->format == WAVE_FORMAT_PCM && info->bits > 0) {
		info->samples = info->data_len / U32((info->bits / 8) * info->channels);
	} else if (info->format == WAVE_FORMAT_IMA_ADPCM && info->block_size > U32(4 * info->channels)) {
		const U32 perBlock = (info->block_size - 4 * info->channels) * 8 / (4 * info->channels) + 1;
		info->samples = factSamples != 0 ? factSamples : (info->data_len / info->block_size) * perBlock;
	}
	return true;
}

// --- IMA ADPCM --------------------------------------------------------------------
const int kImaIndex[16] = { -1, -1, -1, -1, 2, 4, 6, 8, -1, -1, -1, -1, 2, 4, 6, 8 };
const int kImaStep[89] = {
	7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45,
	50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307,
	337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066,
	2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899,
	15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767 };

struct ImaState { int predictor; int index; };

short imaNibble(ImaState &s, unsigned nibble)
{
	const int step = kImaStep[s.index];
	int diff = step >> 3;
	if (nibble & 1) diff += step >> 2;
	if (nibble & 2) diff += step >> 1;
	if (nibble & 4) diff += step;
	if (nibble & 8) s.predictor -= diff; else s.predictor += diff;
	s.predictor = std::min(32767, std::max(-32768, s.predictor));
	s.index = std::min(88, std::max(0, s.index + kImaIndex[nibble & 15]));
	return short(s.predictor);
}

// Microsoft IMA ADPCM (WAVE_FORMAT_IMA_ADPCM) to interleaved 16-bit PCM.
std::vector<short> decodeImaAdpcm(const AILSOUNDINFO &info)
{
	std::vector<short> out;
	const unsigned ch = unsigned(info.channels);
	const unsigned block = info.block_size;
	if (ch == 0 || ch > 2 || block <= 4 * ch)
		return out;
	const unsigned perBlock = (block - 4 * ch) * 8 / (4 * ch) + 1;
	const unsigned char *data = static_cast<const unsigned char *>(info.data_ptr);
	U32 remaining = info.data_len;
	const U32 totalSamples = info.samples;
	out.reserve(size_t(totalSamples ? totalSamples : (remaining / block) * perBlock) * ch);
	while (remaining >= 4 * ch) {
		const unsigned blockLen = std::min<U32>(block, remaining);
		const unsigned char *b = data;
		ImaState st[2];
		size_t base = out.size();
		const unsigned samplesHere = (blockLen - 4 * ch) * 8 / (4 * ch) + 1;
		out.resize(base + size_t(samplesHere) * ch, 0);
		for (unsigned c = 0; c < ch; ++c) {
			st[c].predictor = short(readU16(b + 4 * c));
			st[c].index = std::min(88, int(b[4 * c + 2]));
			out[base + c] = short(st[c].predictor);
		}
		// After the headers: per channel, 4 bytes (8 samples) at a time, interleaved.
		const unsigned char *d = b + 4 * ch;
		const unsigned char *end = b + blockLen;
		unsigned sampleIndex = 1;
		while (d + 4 * ch <= end && sampleIndex < samplesHere) {
			for (unsigned c = 0; c < ch; ++c) {
				for (unsigned k = 0; k < 4; ++k) {
					const unsigned char byte = d[c * 4 + k];
					const unsigned s0 = sampleIndex + k * 2, s1 = s0 + 1;
					if (s0 < samplesHere) out[base + size_t(s0) * ch + c] = imaNibble(st[c], byte & 15);
					if (s1 < samplesHere) out[base + size_t(s1) * ch + c] = imaNibble(st[c], byte >> 4);
				}
			}
			d += 4 * ch;
			sampleIndex += 8;
		}
		data += blockLen;
		remaining -= blockLen;
		(void)perBlock;
	}
	if (totalSamples != 0 && out.size() > size_t(totalSamples) * ch)
		out.resize(size_t(totalSamples) * ch);
	return out;
}

// --- file access for streams ------------------------------------------------------
void *openFile(const char *name)
{
	if (g_fileOpen != nullptr) {
		void *h = nullptr;
		if (g_fileOpen(name, &h) != 0 && h != nullptr)
			return h;
		return nullptr;
	}
	return std::fopen(name, "rb");
}

// Reads a whole file through the game's file callbacks (or stdio).
bool readWholeFile(const char *filename, std::vector<unsigned char> &out)
{
	void *file = openFile(filename);
	if (file == nullptr)
		return false;
	out.clear();
	unsigned char chunk[65536];
	for (;;) {
		U32 n = 0;
		if (g_fileRead != nullptr)
			n = g_fileRead(file, chunk, U32(sizeof(chunk)));
		else
			n = U32(std::fread(chunk, 1, sizeof(chunk), static_cast<FILE *>(file)));
		if (n == 0 || n > sizeof(chunk))
			break;
		out.insert(out.end(), chunk, chunk + n);
	}
	if (g_fileClose != nullptr)
		g_fileClose(file);
	else
		std::fclose(static_cast<FILE *>(file));
	return !out.empty();
}

// Streams (music, speech) are read into memory when opened and decoded from
// there. Decoding runs on the audio thread, which must never wait on file I/O:
// reading .big archives from the mixer caused audible dropouts.
Voice *openStreamVoice(const char *filename)
{
	if (filename == nullptr || !g_engineInit)
		return nullptr;
	Voice *v = new Voice;
	v->kind = VK_STREAM;
	if (!readWholeFile(filename, v->pb().streamData)) {
		setError("stream file not found");
		trace("open_stream: cannot open '%s'", filename);
		delete v;
		return nullptr;
	}
	ma_decoder_config cfg = ma_decoder_config_init(ma_format_f32, 0, 0);
	if (ma_decoder_init_memory(v->pb().streamData.data(), v->pb().streamData.size(), &cfg, &v->pb().decoder) != MA_SUCCESS) {
		setError("unsupported stream format");
		trace("open_stream: cannot decode '%s'", filename);
		releaseSound(v);
		delete v;
		return nullptr;
	}
	v->pb().decoderInit = true;
	v->nativeRate = v->playbackRate = S32(v->pb().decoder.outputSampleRate);
	if (!initSound(v, &v->pb().decoder)) {
		releaseSound(v);
		delete v;
		return nullptr;
	}
	registerVoice(v);
	applyMix(v);
	trace("open_stream: '%s' %u Hz %u ch, %zu bytes", filename, v->pb().decoder.outputSampleRate, v->pb().decoder.outputChannels, v->pb().streamData.size());
	return v;
}

void closeVoice(Voice *v)
{
	unregisterVoice(v);
	releaseSound(v);
	v->kind = 0;
	// The service thread may be about to pass this handle to an end callback, so
	// the memory is only freed once it has finished its current round.
	if (g_service.joinable())
		g_dead.push_back(v);
	else
		delete v;
}

void freeDeadVoices()
{
	for (Voice *v : g_dead)
		delete v;
	g_dead.clear();
}

// Makes the current slot free for a new sound without cutting what is audible:
// a chain tail or a fading sound moves to the other slot and finishes there; a
// sound that is still really playing is faded out there.
void detachForNewSound(Voice *v)
{
	if (retireForChain(v))
		return;
	Playback &cur = v->pb();
	if (cur.soundInit && ma_sound_is_playing(&cur.sound)) {
		stopWithFade(v);
		v->started = false;
		retireForChain(v);
		return;
	}
	// Only the current slot: the other one may hold a tail or a fade-out.
	releasePlayback(cur);
	v->started = false;
	v->paused = false;
	v->ended = false;
	v->endNotified = false;
}

// Attaches a PCM WAV image to a sample voice (the game keeps the image alive
// while the sample plays).
bool attachImage(Voice *v, const void *image)
{
	detachForNewSound(v);
	AILSOUNDINFO info;
	if (!parseWav(image, &info) || info.format != WAVE_FORMAT_PCM || (info.bits != 8 && info.bits != 16)) {
		char msg[128];
		std::snprintf(msg, sizeof(msg), "sample is not a PCM WAV image (format %d, %d bit, %d ch)", int(info.format), int(info.bits), int(info.channels));
		setError(msg);
		return false;
	}
	const ma_format fmt = info.bits == 8 ? ma_format_u8 : ma_format_s16;
	if (ma_audio_buffer_ref_init(fmt, ma_uint32(info.channels), info.data_ptr, info.samples, &v->pb().buffer) != MA_SUCCESS) {
		setError("ma_audio_buffer_ref_init failed");
		return false;
	}
	v->pb().bufferInit = true;
	v->pb().buffer.sampleRate = info.rate;
	v->nativeRate = v->playbackRate = S32(info.rate);
	if (!initSound(v, &v->pb().buffer)) {
		releaseSound(v);
		return false;
	}
	applyMix(v);
	return true;
}

void startVoice(Voice *v)
{
	Playback &p = v->pb();
	if (!p.soundInit)
		return;
	v->ended = false;
	v->started = false;
	v->paused = false;
	ma_sound_set_stop_time_in_pcm_frames(&p.sound, ~ma_uint64(0));
	if (v->kind == VK_SAMPLE3D)
		ma_sound_set_position(&p.sound, v->position[0], v->position[1], v->position[2]);
	if (v->kind != VK_SAMPLE3D)
		ma_sound_set_pan(&p.sound, clamp01(v->pan) * 2.0f - 1.0f);
	if (v->nativeRate > 0 && v->playbackRate > 0)
		ma_sound_set_pitch(&p.sound, static_cast<float>(v->playbackRate) / static_cast<float>(v->nativeRate));

	const float target = computeVoiceGain(v);
	v->lastGain = target;
	const ma_uint32 rate = ma_engine_get_sample_rate(&g_engine);
	const ma_uint64 fadeFrames = std::max<ma_uint32>(1u, rate / 500u);   // 2 ms anti-click ramp
	const ma_uint64 now = ma_engine_get_time_in_pcm_frames(&g_engine);

	if (v->chainPending) {
		v->chainPending = false;
		Playback &old = v->slot[v->cur ^ 1];
		if (v->endTime > now + fadeFrames && old.soundInit && ma_sound_is_playing(&old.sound)) {
			// Seamless 2 ms constant-gain micro-crossfade across the splice point so
			// multi-part and loop chains (e.g. tank treads) never click or drop out.
			const ma_uint64 chainStart = v->endTime - fadeFrames;
			ma_sound_set_stop_time_with_fade_in_pcm_frames(&old.sound, v->endTime, fadeFrames);
			ma_sound_set_start_time_in_pcm_frames(&p.sound, chainStart);
			ma_sound_set_fade_in_pcm_frames(&p.sound, 0.0f, target, fadeFrames);
			p.fadeInEndFrame = v->endTime;
		} else {
			if (old.soundInit && ma_sound_is_playing(&old.sound))
				ma_sound_stop_with_fade_in_pcm_frames(&old.sound, fadeFrames);
			ma_sound_set_start_time_in_pcm_frames(&p.sound, 0);
			ma_sound_set_fade_in_pcm_frames(&p.sound, 0.0f, target, fadeFrames);
			p.fadeInEndFrame = now + fadeFrames;
		}
	} else {
		// Fade in over 2 ms: samples rarely start at a zero crossing, and a hard
		// start clicks.
		ma_sound_set_start_time_in_pcm_frames(&p.sound, 0);
		ma_sound_set_fade_in_pcm_frames(&p.sound, 0.0f, target, fadeFrames);
		p.fadeInEndFrame = now + fadeFrames;
	}
	p.appliedGain = target;
	v->endNotified = false;
	v->started = true;
	// Miles loop count 0 = forever: let miniaudio loop without a gap.
	ma_sound_set_looping(&p.sound, v->loopCount == 0 ? MA_TRUE : MA_FALSE);
	ma_sound_seek_to_pcm_frame(&p.sound, 0);
	ma_sound_start(&p.sound);
}

// --- service thread -----------------------------------------------------------------
struct PendingCallback
{
	int kind;
	void *handle;
	void *callback;
};

void serviceThread()
{
	std::vector<PendingCallback> pending;
	while (!g_serviceStop) {
		::WaitForSingleObject(g_wake, 5);
		pending.clear();
		{
			Lock lock(mutex());
			// Callbacks of the previous round are done; closed voices can go now.
			freeDeadVoices();
			for (Voice *v : g_voices) {
				// Free chain tails that have finished.
				Playback &other = v->slot[v->cur ^ 1];
				if (other.soundInit && !ma_sound_is_playing(&other.sound))
					releasePlayback(other);
				const bool ended = v->ended.exchange(false);
				if (!v->started || v->paused)
					continue;
				if (v->endNotified)
					continue;   // already told the game, ahead of the end
				// Samples that play once: tell the game shortly before the end, so
				// the next sound of a chain can be scheduled gaplessly.
				if (!ended && v->loopCount == 1 && v->pb().bufferInit && v->pb().soundInit && v->kind != VK_STREAM) {
					ma_uint64 cursor = 0;
					ma_sound_get_cursor_in_pcm_frames(&v->pb().sound, &cursor);
					const ma_uint64 total = v->pb().buffer.sizeInFrames;
					const double srcRate = double(v->playbackRate > 0 ? v->playbackRate : v->nativeRate);
					const double engRate = double(ma_engine_get_sample_rate(&g_engine));
					const double remaining = cursor < total ? double(total - cursor) * engRate / srcRate : 0.0;
					if (!ma_sound_is_playing(&v->pb().sound) || remaining > engRate * v->endNotice)
						continue;
					v->endNotified = true;
					v->endTime = ma_engine_get_time_in_pcm_frames(&g_engine) + ma_uint64(remaining);
					v->started = false;
					PendingCallback cb = { v->kind, v, nullptr };
					cb.callback = v->kind == VK_SAMPLE ? reinterpret_cast<void *>(v->eos) : reinterpret_cast<void *>(v->eos3D);
					if (cb.callback != nullptr)
						pending.push_back(cb);
					continue;
				}
				if (!ended)
					continue;
				// Loop counts: 0 loops forever, n plays n times in total.
				if (v->loopCount == 0 || v->loopCount > 1) {
					if (v->loopCount > 1)
						--v->loopCount;
					ma_sound_seek_to_pcm_frame(&v->pb().sound, 0);
					ma_sound_start(&v->pb().sound);
					continue;
				}
				v->started = false;
				PendingCallback cb = { v->kind, v, nullptr };
				if (v->kind == VK_SAMPLE) cb.callback = reinterpret_cast<void *>(v->eos);
				else if (v->kind == VK_SAMPLE3D) cb.callback = reinterpret_cast<void *>(v->eos3D);
				else if (v->kind == VK_STREAM) cb.callback = reinterpret_cast<void *>(v->streamCallback);
				if (cb.callback != nullptr)
					pending.push_back(cb);
			}
		}
		// Outside the lock: the callbacks re-enter the game and the AIL_* API.
		for (const PendingCallback &cb : pending) {
			if (cb.kind == VK_SAMPLE)
				reinterpret_cast<AIL_sample_callback>(cb.callback)(static_cast<HSAMPLE>(cb.handle));
			else if (cb.kind == VK_SAMPLE3D)
				reinterpret_cast<AIL_3dsample_callback>(cb.callback)(reinterpret_cast<H3DSAMPLE>(cb.handle));
			else
				reinterpret_cast<AIL_stream_callback>(cb.callback)(static_cast<HSTREAM>(cb.handle));
		}
	}
}

} // namespace

// =====================================================================================
// driver
// =====================================================================================
bool isAvailable()
{
	return true;
}

S32 AIL_startup(void)
{
	Lock lock(mutex());
	if (g_wake == nullptr)
		g_wake = ::CreateEventA(nullptr, FALSE, FALSE, nullptr);
	if (!g_service.joinable()) {
		g_serviceStop = false;
		g_service = std::thread(serviceThread);
	}
	return 1;
}

namespace
{
void closeAllMusic();   // (music sink, below)
}

void AIL_shutdown(void)
{
	{
		Lock lock(mutex());
		closeAllMusic();
		std::vector<Voice *> voices = g_voices;
		for (Voice *v : voices)
			closeVoice(v);
		g_voices.clear();
		if (g_listener != nullptr) {
			delete g_listener;
			g_listener = nullptr;
		}
	}
	if (g_service.joinable()) {
		g_serviceStop = true;
		::SetEvent(g_wake);
		g_service.join();
	}
	Lock lock(mutex());
	freeDeadVoices();
	if (g_engineInit) {
		ma_engine_uninit(&g_engine);
		g_engineInit = false;
	}
	if (g_callbacks > 0) {
		trace("mixer: %u callbacks, %u late, worst gap %.1f ms, %u frames limited (final)",
			g_callbacks, g_lateCallbacks, g_worstGapMs, g_limitedFrames);
	}
	g_lastCallback = {};
	g_wakeupFrames = 0;
	g_lateCallbacks = 0;
	g_callbacks = 0;
	g_limitedFrames = 0;
	g_worstGapMs = 0.0;
	if (g_record != nullptr) {
		std::fclose(g_record);
		g_record = nullptr;
	}
	g_limiter.configuredRate = 0;
	g_driverOpen = false;
	if (g_wake != nullptr) {
		::CloseHandle(g_wake);
		g_wake = nullptr;
	}
}

char *AIL_set_redist_directory(const char *dir)
{
	std::snprintf(g_redistDir, sizeof(g_redistDir), "%s", dir != nullptr ? dir : "");
	return g_redistDir;
}

S32 AIL_quick_startup(S32 use_digital, S32 use_MIDI, U32 output_rate, S32 output_bits, S32 output_channels)
{
	(void)use_MIDI;
	(void)output_bits;
	Lock lock(mutex());
	if (!use_digital)
		return 0;
	if (!g_engineInit) {
		ma_engine_config cfg = ma_engine_config_init();
		cfg.onProcess = masterOutput;
		cfg.periodSizeInMilliseconds = 20;   // CustomSageEngine E261: miniaudio's default is 10 ms, which runs dry on a busy system (crackles)
		// Let the device run at its native rate and channel count; miniaudio
		// resamples every voice, so the game's 22/44 kHz requests need no match.
		(void)output_rate;
		(void)output_channels;
		if (ma_engine_init(&cfg, &g_engine) != MA_SUCCESS) {
			setError("no audio device");
			return 0;
		}
		g_engineInit = true;
		if (const char *rec = std::getenv("MILES_EMU_RECORD"))
			g_record = std::fopen(rec, "wb");
		if (const char *mute = std::getenv("MILES_EMU_MUTE"))
			g_mute = mute[0] == '1';
		trace("device: %u Hz, %u channels (game asked for %u Hz, %d ch)",
			ma_engine_get_sample_rate(&g_engine), ma_engine_get_channels(&g_engine), output_rate, output_channels);
	}
	std::memset(&g_driver, 0, sizeof(g_driver));
	g_driver.emulated_ds = 0;
	g_driverOpen = true;
	return 1;
}

void AIL_quick_handles(HDIGDRIVER *pdig, HMDIDRIVER *pmdi, HDLSDEVICE *pdls)
{
	if (pdig != nullptr) *pdig = g_driverOpen ? &g_driver : nullptr;
	if (pmdi != nullptr) *pmdi = nullptr;
	if (pdls != nullptr) *pdls = nullptr;
}

U32 AIL_get_timer_highest_delay(void) { return 0; }

void AIL_get_DirectSound_info(HSAMPLE, AILLPDIRECTSOUND *lplpDS, AILLPDIRECTSOUNDBUFFER *lplpDSB)
{
	if (lplpDS != nullptr) *lplpDS = nullptr;
	if (lplpDSB != nullptr) *lplpDSB = nullptr;
}

char *AIL_last_error(void) { return g_lastError; }

void AIL_set_file_callbacks(AIL_file_open_callback opencb, AIL_file_close_callback closecb, AIL_file_seek_callback seekcb, AIL_file_read_callback readcb)
{
	Lock lock(mutex());
	g_fileOpen = opencb;
	g_fileClose = closecb;
	g_fileSeek = seekcb;
	g_fileRead = readcb;
}

void AIL_mem_free_lock(void *ptr) { std::free(ptr); }

S32 AIL_WAV_info(const void *data, AILSOUNDINFO *info)
{
	if (info == nullptr)
		return 0;
	return parseWav(data, info) ? 1 : 0;
}

S32 AIL_decompress_ADPCM(const AILSOUNDINFO *info, void **outdata, U32 *outsize)
{
	if (outdata != nullptr) *outdata = nullptr;
	if (outsize != nullptr) *outsize = 0;
	if (info == nullptr || outdata == nullptr || outsize == nullptr || info->format != WAVE_FORMAT_IMA_ADPCM)
		return 0;
	const std::vector<short> pcm = decodeImaAdpcm(*info);
	if (pcm.empty()) {
		setError("AIL_decompress_ADPCM: cannot decode");
		return 0;
	}
	// A complete 16-bit PCM WAV image, like Miles returns.
	const U32 dataBytes = U32(pcm.size() * sizeof(short));
	const U32 total = 44 + dataBytes;
	unsigned char *w = static_cast<unsigned char *>(std::malloc(total));
	if (w == nullptr)
		return 0;
	auto put32 = [](unsigned char *p, U32 v) { p[0] = (unsigned char)v; p[1] = (unsigned char)(v >> 8); p[2] = (unsigned char)(v >> 16); p[3] = (unsigned char)(v >> 24); };
	auto put16 = [](unsigned char *p, unsigned v) { p[0] = (unsigned char)v; p[1] = (unsigned char)(v >> 8); };
	const unsigned ch = unsigned(info->channels);
	std::memcpy(w, "RIFF", 4); put32(w + 4, total - 8); std::memcpy(w + 8, "WAVE", 4);
	std::memcpy(w + 12, "fmt ", 4); put32(w + 16, 16);
	put16(w + 20, WAVE_FORMAT_PCM); put16(w + 22, ch); put32(w + 24, info->rate);
	put32(w + 28, info->rate * ch * 2); put16(w + 32, ch * 2); put16(w + 34, 16);
	std::memcpy(w + 36, "data", 4); put32(w + 40, dataBytes);
	std::memcpy(w + 44, pcm.data(), dataBytes);
	*outdata = w;
	*outsize = total;
	return 1;
}

S32 AIL_enumerate_filters(HPROENUM *, HPROVIDER *, char **)
{
	return 0;   // no filters: the game then plays without its delay effect
}

// =====================================================================================
// 2D samples
// =====================================================================================
HSAMPLE AIL_allocate_sample_handle(HDIGDRIVER dig)
{
	Lock lock(mutex());
	if (dig == nullptr || !g_engineInit)
		return nullptr;
	Voice *v = new Voice;
	v->kind = VK_SAMPLE;
	registerVoice(v);
	return reinterpret_cast<HSAMPLE>(v);
}

void AIL_release_sample_handle(HSAMPLE sample)
{
	Lock lock(mutex());
	if (Voice *v = sampleOf(sample))
		closeVoice(v);
}

void AIL_init_sample(HSAMPLE sample)
{
	Lock lock(mutex());
	if (Voice *v = sampleOf(sample)) {
		detachForNewSound(v);
		v->volume = 1.0f;
		v->pan = 0.5f;
		v->loopCount = 1;
	}
}

S32 AIL_set_sample_file(HSAMPLE sample, const void *file_image, S32)
{
	Lock lock(mutex());
	Voice *v = sampleOf(sample);
	return (v != nullptr && attachImage(v, file_image)) ? 1 : 0;
}

S32 AIL_set_named_sample_file(HSAMPLE sample, const char *, const void *file_image, S32, S32 block)
{
	return MilesEmu::AIL_set_sample_file(sample, file_image, block);
}

void AIL_start_sample(HSAMPLE sample)
{
	Lock lock(mutex());
	if (Voice *v = sampleOf(sample))
		startVoice(v);
}

void AIL_stop_sample(HSAMPLE sample)
{
	Lock lock(mutex());
	if (Voice *v = sampleOf(sample)) {
		if (v->eos == nullptr) {
			// MilesAudioManager clears the EOS callback right before stopping a voice
			// to release it: fade out over 5 ms instead of cutting mid-cycle.
			if (v->pb().soundInit && !v->endNotified)
				stopWithFade(v);
			v->started = false;
			v->paused = false;
		} else {
			if (v->pb().soundInit)
				ma_sound_stop(&v->pb().sound);
			v->paused = v->started;
		}
	}
}

void AIL_resume_sample(HSAMPLE sample)
{
	Lock lock(mutex());
	if (Voice *v = sampleOf(sample)) {
		if (v->pb().soundInit && v->started) {
			v->paused = false;
			ma_sound_start(&v->pb().sound);
			applyMix(v);
		}
	}
}

void AIL_end_sample(HSAMPLE sample)
{
	Lock lock(mutex());
	if (Voice *v = sampleOf(sample)) {
		// After the early end notification the sound only has its last few
		// milliseconds left: let it finish rather than cutting it.
		if (v->pb().soundInit && !v->endNotified)
			stopWithFade(v);
		v->started = false;
		v->paused = false;
	}
}

bool AIL_sample_started(HSAMPLE sample)
{
	Lock lock(mutex());
	const Voice *v = sampleOf(sample);
	return v != nullptr && v->started;
}

void AIL_set_sample_end_notice(HSAMPLE sample, S32 milliseconds)
{
	Lock lock(mutex());
	if (Voice *v = sampleOf(sample))
		v->endNotice = milliseconds / 1000.0;
}

void AIL_set_sample_volume_pan(HSAMPLE sample, F32 volume, F32 pan)
{
	Lock lock(mutex());
	if (Voice *v = sampleOf(sample)) {
		v->volume = volume;
		v->pan = pan;
		applyMix(v);
	}
}

void AIL_sample_volume_pan(HSAMPLE sample, F32 *volume, F32 *pan)
{
	Lock lock(mutex());
	Voice *v = sampleOf(sample);
	if (volume != nullptr) *volume = v != nullptr ? v->volume : 0.0f;
	if (pan != nullptr) *pan = v != nullptr ? v->pan : 0.5f;
}

void AIL_set_sample_playback_rate(HSAMPLE sample, S32 playback_rate)
{
	Lock lock(mutex());
	if (Voice *v = sampleOf(sample)) {
		v->playbackRate = playback_rate;
		applyMix(v);
	}
}

S32 AIL_sample_playback_rate(HSAMPLE sample)
{
	Lock lock(mutex());
	Voice *v = sampleOf(sample);
	return v != nullptr ? v->playbackRate : 0;
}

void AIL_set_sample_loop_count(HSAMPLE sample, S32 count)
{
	Lock lock(mutex());
	if (Voice *v = sampleOf(sample))
		v->loopCount = count;
}

S32 AIL_sample_loop_count(HSAMPLE sample)
{
	Lock lock(mutex());
	Voice *v = sampleOf(sample);
	return v != nullptr ? v->loopCount : 0;
}

namespace
{
void msPosition(Voice *v, S32 *total_ms, S32 *current_ms)
{
	S32 total = 0, current = 0;
	if (v != nullptr && v->pb().soundInit && v->nativeRate > 0) {
		ma_uint64 len = 0, cur = 0;
		ma_sound_get_length_in_pcm_frames(&v->pb().sound, &len);
		ma_sound_get_cursor_in_pcm_frames(&v->pb().sound, &cur);
		total = S32(len * 1000 / ma_uint64(v->nativeRate));
		current = S32(cur * 1000 / ma_uint64(v->nativeRate));
	}
	if (total_ms != nullptr) *total_ms = total;
	if (current_ms != nullptr) *current_ms = current;
}

void setMsPosition(Voice *v, S32 pos)
{
	if (v != nullptr && v->pb().soundInit && v->nativeRate > 0 && pos >= 0)
		ma_sound_seek_to_pcm_frame(&v->pb().sound, ma_uint64(pos) * ma_uint64(v->nativeRate) / 1000);
}
} // namespace

void AIL_sample_ms_position(HSAMPLE sample, S32 *total_ms, S32 *current_ms)
{
	Lock lock(mutex());
	msPosition(sampleOf(sample), total_ms, current_ms);
}

void AIL_set_sample_ms_position(HSAMPLE sample, S32 pos)
{
	Lock lock(mutex());
	setMsPosition(sampleOf(sample), pos);
}

void AIL_set_sample_user_data(HSAMPLE sample, U32 index, S32 value)
{
	Lock lock(mutex());
	if (Voice *v = sampleOf(sample))
		if (index < USER_DATA_SLOTS) v->userData[index] = value;
}

S32 AIL_sample_user_data(HSAMPLE sample, U32 index)
{
	Lock lock(mutex());
	Voice *v = sampleOf(sample);
	return (v != nullptr && index < USER_DATA_SLOTS) ? v->userData[index] : 0;
}

AIL_sample_callback AIL_register_EOS_callback(HSAMPLE sample, AIL_sample_callback EOS)
{
	Lock lock(mutex());
	Voice *v = sampleOf(sample);
	if (v == nullptr)
		return nullptr;
	AIL_sample_callback old = v->eos;
	v->eos = EOS;
	return old;
}

HPROVIDER AIL_set_sample_processor(HSAMPLE, SAMPLESTAGE, HPROVIDER) { return nullptr; }
void AIL_set_filter_sample_preference(HSAMPLE, const char *, const void *) {}

// =====================================================================================
// 3D
// =====================================================================================
S32 AIL_enumerate_3D_providers(HPROENUM *next, HPROVIDER *dest, char **name)
{
	if (next == nullptr || *next != HPROENUM_FIRST)
		return 0;
	*next = 1;
	if (dest != nullptr) *dest = g_provider;
	if (name != nullptr) *name = g_providerName;
	return 1;
}

M3DRESULT AIL_open_3D_provider(HPROVIDER lib) { return lib == g_provider ? M3D_NOERR : 1; }
void AIL_close_3D_provider(HPROVIDER) {}
void AIL_set_3D_speaker_type(HPROVIDER, S32) {}

H3DPOBJECT AIL_open_3D_listener(HPROVIDER lib)
{
	Lock lock(mutex());
	if (lib != g_provider)
		return nullptr;
	if (g_listener == nullptr) {
		g_listener = new Voice;
		g_listener->kind = VK_LISTENER;
	}
	return reinterpret_cast<H3DPOBJECT>(g_listener);
}

void AIL_close_3D_listener(H3DPOBJECT listener)
{
	Lock lock(mutex());
	Voice *v = object3DOf(listener);
	if (v != nullptr && v == g_listener) {
		delete g_listener;
		g_listener = nullptr;
	}
}

H3DSAMPLE AIL_allocate_3D_sample_handle(HPROVIDER lib)
{
	Lock lock(mutex());
	if (lib != g_provider || !g_engineInit)
		return nullptr;
	Voice *v = new Voice;
	v->kind = VK_SAMPLE3D;
	registerVoice(v);
	return reinterpret_cast<H3DSAMPLE>(v);
}

void AIL_release_3D_sample_handle(H3DSAMPLE sample)
{
	Lock lock(mutex());
	if (Voice *v = sample3DOf(sample))
		closeVoice(v);
}

S32 AIL_set_3D_sample_file(H3DSAMPLE sample, const void *file_image)
{
	Lock lock(mutex());
	Voice *v = sample3DOf(sample);
	if (v == nullptr)
		return 0;
	v->loopCount = 1;
	return attachImage(v, file_image) ? 1 : 0;
}

void AIL_start_3D_sample(H3DSAMPLE sample)
{
	Lock lock(mutex());
	if (Voice *v = sample3DOf(sample)) {
		applyMix(v);
		startVoice(v);
	}
}

void AIL_stop_3D_sample(H3DSAMPLE sample)
{
	Lock lock(mutex());
	if (Voice *v = sample3DOf(sample)) {
		if (v->eos3D == nullptr) {
			// MilesAudioManager clears the 3D EOS callback right before stopping a voice
			// to release it: fade out over 5 ms instead of cutting mid-cycle.
			if (v->pb().soundInit && !v->endNotified)
				stopWithFade(v);
			v->started = false;
			v->paused = false;
		} else {
			if (v->pb().soundInit)
				ma_sound_stop(&v->pb().sound);
			v->paused = v->started;
		}
	}
}

void AIL_resume_3D_sample(H3DSAMPLE sample)
{
	Lock lock(mutex());
	if (Voice *v = sample3DOf(sample)) {
		if (v->pb().soundInit && v->started) {
			v->paused = false;
			ma_sound_start(&v->pb().sound);
			applyMix(v);
		}
	}
}

void AIL_end_3D_sample(H3DSAMPLE sample)
{
	Lock lock(mutex());
	if (Voice *v = sample3DOf(sample)) {
		// After the early end notification the sound only has its last few
		// milliseconds left: let it finish rather than cutting it.
		if (v->pb().soundInit && !v->endNotified)
			stopWithFade(v);
		v->started = false;
		v->paused = false;
	}
}

bool AIL_3D_sample_started(H3DSAMPLE sample)
{
	Lock lock(mutex());
	const Voice *v = sample3DOf(sample);
	return v != nullptr && v->started;
}

void AIL_set_3D_sample_end_notice(H3DSAMPLE sample, S32 milliseconds)
{
	Lock lock(mutex());
	if (Voice *v = sample3DOf(sample))
		v->endNotice = milliseconds / 1000.0;
}

void AIL_set_3D_sample_volume(H3DSAMPLE sample, F32 volume)
{
	Lock lock(mutex());
	if (Voice *v = sample3DOf(sample)) {
		v->volume = volume;
		applyMix(v);
	}
}

F32 AIL_3D_sample_volume(H3DSAMPLE sample)
{
	Lock lock(mutex());
	Voice *v = sample3DOf(sample);
	return v != nullptr ? v->volume : 0.0f;
}

void AIL_set_3D_sample_playback_rate(H3DSAMPLE sample, S32 playback_rate)
{
	Lock lock(mutex());
	if (Voice *v = sample3DOf(sample)) {
		v->playbackRate = playback_rate;
		applyMix(v);
	}
}

S32 AIL_3D_sample_playback_rate(H3DSAMPLE sample)
{
	Lock lock(mutex());
	Voice *v = sample3DOf(sample);
	return v != nullptr ? v->playbackRate : 0;
}

void AIL_set_3D_sample_distances(H3DSAMPLE sample, F32 max_dist, F32 min_dist)
{
	Lock lock(mutex());
	if (Voice *v = sample3DOf(sample)) {
		v->maxDistance = max_dist;
		v->minDistance = min_dist;
		applyMix(v);
	}
}

void AIL_set_3D_sample_occlusion(H3DSAMPLE sample, F32 occlusion)
{
	Lock lock(mutex());
	if (Voice *v = sample3DOf(sample)) {
		v->occlusion = occlusion;
		applyMix(v);
	}
}

void AIL_set_3D_sample_effects_level(H3DSAMPLE, F32) {}

void AIL_set_3D_sample_loop_count(H3DSAMPLE sample, U32 count)
{
	Lock lock(mutex());
	if (Voice *v = sample3DOf(sample))
		v->loopCount = S32(count);
}

U32 AIL_3D_sample_loop_count(H3DSAMPLE sample)
{
	Lock lock(mutex());
	Voice *v = sample3DOf(sample);
	return v != nullptr ? U32(v->loopCount) : 0;
}

U32 AIL_3D_sample_length(H3DSAMPLE sample)
{
	Lock lock(mutex());
	Voice *v = sample3DOf(sample);
	if (v == nullptr || !v->pb().bufferInit)
		return 0;
	return U32(v->pb().buffer.sizeInFrames * ma_get_bytes_per_frame(v->pb().buffer.format, v->pb().buffer.channels));
}

U32 AIL_3D_sample_offset(H3DSAMPLE sample)
{
	Lock lock(mutex());
	Voice *v = sample3DOf(sample);
	if (v == nullptr || !v->pb().soundInit || !v->pb().bufferInit)
		return 0;
	ma_uint64 cur = 0;
	ma_sound_get_cursor_in_pcm_frames(&v->pb().sound, &cur);
	return U32(cur * ma_get_bytes_per_frame(v->pb().buffer.format, v->pb().buffer.channels));
}

void AIL_set_3D_sample_offset(H3DSAMPLE sample, U32 offset)
{
	Lock lock(mutex());
	Voice *v = sample3DOf(sample);
	if (v == nullptr || !v->pb().soundInit || !v->pb().bufferInit)
		return;
	const ma_uint32 bpf = ma_get_bytes_per_frame(v->pb().buffer.format, v->pb().buffer.channels);
	if (bpf != 0)
		ma_sound_seek_to_pcm_frame(&v->pb().sound, offset / bpf);
}

AIL_3dsample_callback AIL_register_3D_EOS_callback(H3DSAMPLE sample, AIL_3dsample_callback EOS)
{
	Lock lock(mutex());
	Voice *v = sample3DOf(sample);
	if (v == nullptr)
		return nullptr;
	AIL_3dsample_callback old = v->eos3D;
	v->eos3D = EOS;
	return old;
}

void AIL_set_3D_position(H3DPOBJECT obj, F32 X, F32 Y, F32 Z)
{
	Lock lock(mutex());
	Voice *v = object3DOf(obj);
	if (v == nullptr)
		return;
	v->position[0] = X;
	v->position[1] = Y;
	v->position[2] = Z;
	if (v == g_listener && g_engineInit)
		ma_engine_listener_set_position(&g_engine, 0, X, Y, Z);
	if (v == g_listener) {
		for (Voice *s : g_voices)
			if (s->kind == VK_SAMPLE3D)
				applyMix(s);
	} else {
		applyMix(v);
	}
}

void AIL_set_3D_orientation(H3DPOBJECT obj, F32 X_face, F32 Y_face, F32 Z_face, F32, F32, F32)
{
	Lock lock(mutex());
	Voice *v = object3DOf(obj);
	if (v == nullptr)
		return;
	v->face[0] = X_face;
	v->face[1] = Y_face;
	v->face[2] = Z_face;
	if (v == g_listener && g_engineInit) {
		// The game passes up = (0,0,-1) in Miles' left-handed convention; in
		// miniaudio's right-handed one the same "right" comes from up = +z.
		ma_engine_listener_set_direction(&g_engine, 0, X_face, Y_face, Z_face);
		ma_engine_listener_set_world_up(&g_engine, 0, 0.0f, 0.0f, 1.0f);
	}
	if (v == g_listener) {
		for (Voice *s : g_voices)
			if (s->kind == VK_SAMPLE3D)
				applyMix(s);
	}
}

void AIL_set_3D_velocity_vector(H3DPOBJECT, F32, F32, F32) {}

void AIL_set_3D_user_data(H3DPOBJECT obj, U32 index, S32 value)
{
	Lock lock(mutex());
	if (Voice *v = object3DOf(obj))
		if (index < USER_DATA_SLOTS) v->userData[index] = value;
}

S32 AIL_3D_user_data(H3DPOBJECT obj, U32 index)
{
	Lock lock(mutex());
	Voice *v = object3DOf(obj);
	return (v != nullptr && index < USER_DATA_SLOTS) ? v->userData[index] : 0;
}

// =====================================================================================
// streams
// =====================================================================================
HSTREAM AIL_open_stream(HDIGDRIVER dig, const char *filename, S32)
{
	Lock lock(mutex());
	if (dig == nullptr)
		return nullptr;
	return reinterpret_cast<HSTREAM>(openStreamVoice(filename));
}

void AIL_close_stream(HSTREAM stream)
{
	Lock lock(mutex());
	if (Voice *v = streamOf(stream))
		closeVoice(v);
}

bool AIL_stream_started(HSTREAM stream)
{
	Lock lock(mutex());
	const Voice *v = streamOf(stream);
	return v != nullptr && v->started;
}

void AIL_start_stream(HSTREAM stream)
{
	Lock lock(mutex());
	if (Voice *v = streamOf(stream))
		startVoice(v);
}

void AIL_pause_stream(HSTREAM stream, S32 onoff)
{
	Lock lock(mutex());
	Voice *v = streamOf(stream);
	if (v == nullptr || !v->pb().soundInit)
		return;
	if (onoff) {
		ma_sound_stop(&v->pb().sound);
		v->paused = true;
	} else if (v->paused && v->started) {
		v->paused = false;
		ma_sound_start(&v->pb().sound);
	}
}

void AIL_set_stream_volume_pan(HSTREAM stream, F32 volume, F32 pan)
{
	Lock lock(mutex());
	if (Voice *v = streamOf(stream)) {
		v->volume = volume;
		v->pan = pan;
		applyMix(v);
	}
}

void AIL_stream_volume_pan(HSTREAM stream, F32 *volume, F32 *pan)
{
	Lock lock(mutex());
	Voice *v = streamOf(stream);
	if (volume != nullptr) *volume = v != nullptr ? v->volume : 0.0f;
	if (pan != nullptr) *pan = v != nullptr ? v->pan : 0.5f;
}

void AIL_set_stream_loop_count(HSTREAM stream, S32 count)
{
	Lock lock(mutex());
	if (Voice *v = streamOf(stream))
		v->loopCount = count;
}

S32 AIL_stream_loop_count(HSTREAM stream)
{
	Lock lock(mutex());
	Voice *v = streamOf(stream);
	return v != nullptr ? v->loopCount : 0;
}

void AIL_set_stream_loop_block(HSTREAM, S32, S32) {}

void AIL_stream_ms_position(HSTREAM stream, S32 *total_milliseconds, S32 *current_milliseconds)
{
	Lock lock(mutex());
	msPosition(streamOf(stream), total_milliseconds, current_milliseconds);
}

void AIL_set_stream_ms_position(HSTREAM stream, S32 pos)
{
	Lock lock(mutex());
	setMsPosition(streamOf(stream), pos);
}

void AIL_set_stream_playback_rate(HSTREAM stream, S32 rate)
{
	Lock lock(mutex());
	if (Voice *v = streamOf(stream)) {
		v->playbackRate = rate;
		applyMix(v);
	}
}

S32 AIL_stream_playback_rate(HSTREAM stream)
{
	Lock lock(mutex());
	Voice *v = streamOf(stream);
	return v != nullptr ? v->playbackRate : 0;
}

AIL_stream_callback AIL_register_stream_callback(HSTREAM stream, AIL_stream_callback callback)
{
	Lock lock(mutex());
	Voice *v = streamOf(stream);
	if (v == nullptr)
		return nullptr;
	AIL_stream_callback old = v->streamCallback;
	v->streamCallback = callback;
	return old;
}

// =====================================================================================
// video soundtrack sink
// =====================================================================================
struct VideoAudio
{
	ma_data_source_base ds;          // must be first: this struct is the data source
	ma_pcm_rb rb;
	ma_uint32 channels = 2;
	ma_uint32 sampleRate = 44100;
	ma_sound sound;
	bool soundInit = false;
};

namespace
{
ma_result videoAudioRead(ma_data_source *src, void *out, ma_uint64 frameCount, ma_uint64 *framesRead)
{
	VideoAudio *a = static_cast<VideoAudio *>(src);
	float *dst = static_cast<float *>(out);
	ma_uint64 done = 0;
	while (done < frameCount) {
		ma_uint32 n = ma_uint32(std::min<ma_uint64>(frameCount - done, 4096));
		void *p = nullptr;
		if (ma_pcm_rb_acquire_read(&a->rb, &n, &p) != MA_SUCCESS || n == 0)
			break;
		std::memcpy(dst + done * a->channels, p, size_t(n) * a->channels * sizeof(float));
		ma_pcm_rb_commit_read(&a->rb, n);
		done += n;
	}
	// Never report the end: an empty buffer is silence until the video pushes more.
	if (done < frameCount)
		std::memset(dst + done * a->channels, 0, size_t(frameCount - done) * a->channels * sizeof(float));
	if (framesRead != nullptr)
		*framesRead = frameCount;
	return MA_SUCCESS;
}

ma_result videoAudioSeek(ma_data_source *, ma_uint64) { return MA_NOT_IMPLEMENTED; }

ma_result videoAudioFormat(ma_data_source *src, ma_format *format, ma_uint32 *channels, ma_uint32 *sampleRate, ma_channel *channelMap, size_t channelMapCap)
{
	VideoAudio *a = static_cast<VideoAudio *>(src);
	if (format != nullptr) *format = ma_format_f32;
	if (channels != nullptr) *channels = a->channels;
	if (sampleRate != nullptr) *sampleRate = a->sampleRate;
	if (channelMap != nullptr)
		ma_channel_map_init_standard(ma_standard_channel_map_default, channelMap, channelMapCap, a->channels);
	return MA_SUCCESS;
}

ma_result videoAudioCursor(ma_data_source *, ma_uint64 *cursor) { *cursor = 0; return MA_SUCCESS; }
ma_result videoAudioLength(ma_data_source *, ma_uint64 *length) { *length = 0; return MA_SUCCESS; }

const ma_data_source_vtable g_videoAudioVtable = {
	videoAudioRead, videoAudioSeek, videoAudioFormat, videoAudioCursor, videoAudioLength, nullptr, 0
};
} // namespace

VideoAudio *videoAudioOpen(int channels, int sampleRate)
{
	Lock lock(mutex());
	if (!g_engineInit || channels <= 0 || channels > 8 || sampleRate <= 0)
		return nullptr;
	VideoAudio *a = new VideoAudio;
	a->channels = ma_uint32(channels);
	a->sampleRate = ma_uint32(sampleRate);
	ma_data_source_config cfg = ma_data_source_config_init();
	cfg.vtable = &g_videoAudioVtable;
	// Two seconds of buffer: the player decodes audio only slightly ahead of the picture.
	if (ma_data_source_init(&cfg, &a->ds) != MA_SUCCESS
		|| ma_pcm_rb_init(ma_format_f32, a->channels, a->sampleRate * 2, nullptr, nullptr, &a->rb) != MA_SUCCESS) {
		delete a;
		return nullptr;
	}
	if (ma_sound_init_from_data_source(&g_engine, &a->ds, MA_SOUND_FLAG_NO_SPATIALIZATION, nullptr, &a->sound) != MA_SUCCESS) {
		ma_pcm_rb_uninit(&a->rb);
		ma_data_source_uninit(&a->ds);
		delete a;
		return nullptr;
	}
	a->soundInit = true;
	ma_sound_start(&a->sound);
	trace("video audio: %d Hz %d ch", sampleRate, channels);
	return a;
}

void videoAudioPush(VideoAudio *a, const float *interleaved, unsigned frames)
{
	if (a == nullptr || interleaved == nullptr)
		return;
	while (frames > 0) {
		ma_uint32 n = frames;
		void *p = nullptr;
		if (ma_pcm_rb_acquire_write(&a->rb, &n, &p) != MA_SUCCESS || n == 0)
			return;   // buffer full: drop the rest
		std::memcpy(p, interleaved, size_t(n) * a->channels * sizeof(float));
		ma_pcm_rb_commit_write(&a->rb, n);
		interleaved += size_t(n) * a->channels;
		frames -= n;
	}
}

void videoAudioSetVolume(VideoAudio *a, float volume)
{
	if (a != nullptr && a->soundInit)
		ma_sound_set_volume(&a->sound, clamp01(volume));
}

void videoAudioClose(VideoAudio *a)
{
	if (a == nullptr)
		return;
	Lock lock(mutex());
	if (a->soundInit) {
		ma_sound_stop(&a->sound);
		ma_sound_uninit(&a->sound);
	}
	ma_pcm_rb_uninit(&a->rb);
	ma_data_source_uninit(&a->ds);
	delete a;
}

// =====================================================================================
// music sink
// =====================================================================================
struct MusicSink
{
	ma_data_source_base ds;          // must be first: this struct is the data source
	ma_sound sound;
	bool soundInit = false;
	ma_uint32 sampleRate = 44100;
	std::mutex lock;                 // guards waiting, done
	std::vector<MusicSound *> waiting;
	std::vector<MusicSound *> done;  // played; freed on the game's side
	// the audio thread's
	MusicSound *current = nullptr;
	ma_decoder decoder;
	bool decoderInit = false;
	ma_uint64 position = 0;          // frames of the current sound played (at the output rate)
	ma_uint64 length = 0;            // its frames at the output rate
	ma_uint64 prefixFrames = 0;      // its prefix at the output rate
	std::atomic<int> playing{-1};
	std::atomic<unsigned> playedMs{0};
};

namespace
{
void musicFinish(MusicSink *m)
{
	if (m->decoderInit) {
		ma_decoder_uninit(&m->decoder);
		m->decoderInit = false;
	}
	if (m->current != nullptr) {
		std::lock_guard<std::mutex> g(m->lock);
		m->done.push_back(m->current);
	}
	m->current = nullptr;
	m->playing = -1;
	m->playedMs = 0;
}

// the next sound waiting, its decoder set up; false when none waits
bool musicNext(MusicSink *m)
{
	for (;;) {
		MusicSound *s = nullptr;
		{
			std::lock_guard<std::mutex> g(m->lock);
			if (m->waiting.empty())
				return false;
			s = m->waiting.front();
			m->waiting.erase(m->waiting.begin());
		}
		m->current = s;
		const double ratio = s->sampleRate ? double(m->sampleRate) / double(s->sampleRate) : 1.0;
		m->position = 0;
		m->length = ma_uint64(double(s->frames) * ratio + 0.5);
		m->prefixFrames = s->channels ? ma_uint64(double(s->prefix.size() / s->channels) * ratio + 0.5) : 0;
		ma_decoder_config cfg = ma_decoder_config_init(ma_format_f32, 2, m->sampleRate);
		if (!s->data.empty() && ma_decoder_init_memory(s->data.data(), s->data.size(), &cfg, &m->decoder) == MA_SUCCESS) {
			m->decoderInit = true;
			const ma_uint64 skip = ma_uint64(double(s->skip) * ratio + 0.5);
			if (skip > 0)
				ma_decoder_seek_to_pcm_frame(&m->decoder, skip);
			m->playing = s->tag;
			return true;
		}
		trace("music: a sound could not be decoded");
		musicFinish(m);
	}
}

ma_result musicRead(ma_data_source *src, void *out, ma_uint64 frameCount, ma_uint64 *framesRead)
{
	MusicSink *m = static_cast<MusicSink *>(src);
	float *dst = static_cast<float *>(out);
	ma_uint64 done = 0;
	while (done < frameCount) {
		if (m->current == nullptr && !musicNext(m))
			break;
		MusicSound *s = m->current;
		ma_uint64 want = std::min<ma_uint64>(frameCount - done, m->length - std::min(m->position, m->length));
		if (want == 0) {
			musicFinish(m);
			continue;
		}
		if (m->position < m->prefixFrames) {
			// the prefix (nearest sample when the rates differ)
			want = std::min<ma_uint64>(want, m->prefixFrames - m->position);
			const size_t have = s->prefix.size() / s->channels;
			for (ma_uint64 i = 0; i < want; ++i) {
				size_t at = size_t(double(m->position + i) * double(have) / double(m->prefixFrames));
				at = std::min(at, have - 1);
				const short *p = &s->prefix[at * s->channels];
				dst[(done + i) * 2] = p[0] / 32768.0f;
				dst[(done + i) * 2 + 1] = (s->channels > 1 ? p[1] : p[0]) / 32768.0f;
			}
		} else {
			ma_uint64 got = 0;
			if (m->decoderInit)
				ma_decoder_read_pcm_frames(&m->decoder, dst + done * 2, want, &got);
			if (got < want) {
				// (the decoder ran out early: silence for the rest of the sound's length)
				std::memset(dst + (done + got) * 2, 0, size_t(want - got) * 2 * sizeof(float));
			}
		}
		done += want;
		m->position += want;
		m->playedMs = unsigned(m->position * 1000 / m->sampleRate);
	}
	if (done < frameCount)
		std::memset(dst + done * 2, 0, size_t(frameCount - done) * 2 * sizeof(float));
	if (framesRead != nullptr)
		*framesRead = frameCount;
	return MA_SUCCESS;
}

ma_result musicSeek(ma_data_source *, ma_uint64) { return MA_NOT_IMPLEMENTED; }

ma_result musicFormat(ma_data_source *src, ma_format *format, ma_uint32 *channels, ma_uint32 *sampleRate, ma_channel *channelMap, size_t channelMapCap)
{
	MusicSink *m = static_cast<MusicSink *>(src);
	if (format != nullptr) *format = ma_format_f32;
	if (channels != nullptr) *channels = 2;
	if (sampleRate != nullptr) *sampleRate = m->sampleRate;
	if (channelMap != nullptr)
		ma_channel_map_init_standard(ma_standard_channel_map_default, channelMap, channelMapCap, 2);
	return MA_SUCCESS;
}

ma_result musicCursor(ma_data_source *, ma_uint64 *cursor) { *cursor = 0; return MA_SUCCESS; }
ma_result musicLength(ma_data_source *, ma_uint64 *length) { *length = 0; return MA_SUCCESS; }

const ma_data_source_vtable g_musicVtable = {
	musicRead, musicSeek, musicFormat, musicCursor, musicLength, nullptr, 0
};

void musicFree(std::vector<MusicSound *> &list)
{
	for (MusicSound *s : list)
		delete s;
	list.clear();
}

std::vector<MusicSink *> g_musicSinks;   // open (guarded by mutex())

void closeAllMusic()
{
	std::vector<MusicSink *> open = g_musicSinks;
	for (MusicSink *m : open)
		musicClose(m);
}
} // namespace

MusicSink *musicOpen()
{
	Lock lock(mutex());
	if (!g_engineInit)
		return nullptr;
	MusicSink *m = new MusicSink;
	ma_data_source_config cfg = ma_data_source_config_init();
	cfg.vtable = &g_musicVtable;
	if (ma_data_source_init(&cfg, &m->ds) != MA_SUCCESS) {
		delete m;
		return nullptr;
	}
	if (ma_sound_init_from_data_source(&g_engine, &m->ds, MA_SOUND_FLAG_NO_SPATIALIZATION, nullptr, &m->sound) != MA_SUCCESS) {
		ma_data_source_uninit(&m->ds);
		delete m;
		return nullptr;
	}
	m->soundInit = true;
	ma_sound_start(&m->sound);
	g_musicSinks.push_back(m);
	trace("music: sink opened");
	return m;
}

void musicQueue(MusicSink *m, MusicSound &&sound)
{
	if (m == nullptr)
		return;
	MusicSound *s = new MusicSound(std::move(sound));
	if (s->channels == 0 || s->channels > 2)
		s->prefix.clear();
	std::vector<MusicSound *> played;
	{
		std::lock_guard<std::mutex> g(m->lock);
		m->waiting.push_back(s);
		played.swap(m->done);
	}
	musicFree(played);
}

void musicClear(MusicSink *m)
{
	if (m == nullptr)
		return;
	std::vector<MusicSound *> dropped;
	{
		std::lock_guard<std::mutex> g(m->lock);
		dropped.swap(m->waiting);
		dropped.insert(dropped.end(), m->done.begin(), m->done.end());
		m->done.clear();
	}
	musicFree(dropped);
}

void musicState(MusicSink *m, int *playing, int *waiting, unsigned *playedMs)
{
	if (m == nullptr) {
		if (playing != nullptr) *playing = -1;
		if (waiting != nullptr) *waiting = 0;
		if (playedMs != nullptr) *playedMs = 0;
		return;
	}
	std::vector<MusicSound *> played;
	{
		std::lock_guard<std::mutex> g(m->lock);
		if (waiting != nullptr) *waiting = int(m->waiting.size());
		played.swap(m->done);
	}
	musicFree(played);
	if (playing != nullptr) *playing = m->playing;
	if (playedMs != nullptr) *playedMs = m->playedMs;
}

void musicSetVolume(MusicSink *m, float volume)
{
	if (m != nullptr && m->soundInit)
		ma_sound_set_volume(&m->sound, clamp01(volume));
}

void musicFade(MusicSink *m, float volume, unsigned milliseconds)
{
	if (m != nullptr && m->soundInit)
		ma_sound_set_fade_in_milliseconds(&m->sound, -1.0f, clamp01(volume), milliseconds);
}

void musicClose(MusicSink *m)
{
	if (m == nullptr)
		return;
	Lock lock(mutex());
	g_musicSinks.erase(std::remove(g_musicSinks.begin(), g_musicSinks.end(), m), g_musicSinks.end());
	if (m->soundInit) {
		ma_sound_stop(&m->sound);
		ma_sound_uninit(&m->sound);
	}
	// (the audio thread no longer reads it)
	if (m->decoderInit)
		ma_decoder_uninit(&m->decoder);
	delete m->current;
	ma_data_source_uninit(&m->ds);
	musicFree(m->waiting);
	musicFree(m->done);
	delete m;
}

// =====================================================================================
// MPEG audio decoding for the engine (Red Alert 3's EALayer3 sounds, Common/SageAudio.h)
// =====================================================================================
bool decodeMp3(const uint8_t *data, size_t size, std::vector<int16_t> &pcm, unsigned &channels, unsigned &sampleRate)
{
	ma_decoder_config cfg = ma_decoder_config_init(ma_format_s16, 0, 0);
	cfg.encodingFormat = ma_encoding_format_mp3;
	ma_decoder decoder;
	if (ma_decoder_init_memory(data, size, &cfg, &decoder) != MA_SUCCESS)
		return false;
	channels = decoder.outputChannels;
	sampleRate = decoder.outputSampleRate;
	pcm.clear();
	std::vector<int16_t> chunk(size_t(4096) * (channels ? channels : 1));
	for (;;) {
		ma_uint64 got = 0;
		const ma_result r = ma_decoder_read_pcm_frames(&decoder, chunk.data(), 4096, &got);
		pcm.insert(pcm.end(), chunk.begin(), chunk.begin() + ptrdiff_t(got * channels));
		if (r != MA_SUCCESS || got < 4096)
			break;
	}
	ma_decoder_uninit(&decoder);
	return channels > 0 && !pcm.empty();
}

// =====================================================================================
// quick API
// =====================================================================================
HAUDIO AIL_quick_load_and_play(const char *filename, U32 loop_count, S32)
{
	Lock lock(mutex());
	Voice *v = openStreamVoice(filename);
	if (v == nullptr)
		return nullptr;
	v->loopCount = S32(loop_count);
	startVoice(v);
	return reinterpret_cast<HAUDIO>(v);
}

void AIL_quick_set_volume(HAUDIO audio, F32 volume, F32 extravol)
{
	Lock lock(mutex());
	if (Voice *v = streamOf(audio)) {
		v->volume = volume;
		v->pan = extravol;   // the game passes the pan (0.5) here
		applyMix(v);
	}
}

void AIL_quick_unload(HAUDIO audio)
{
	Lock lock(mutex());
	if (Voice *v = streamOf(audio))
		closeVoice(v);
}

} // namespace MilesEmu
