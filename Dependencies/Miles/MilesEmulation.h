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

#pragma once

// The subset of the Miles Sound System API that the game uses, implemented on
// top of miniaudio for builds that cannot load mss32.dll (it only exists as a
// 32-bit DLL). MilesLoader binds these in place of the DLL exports, so the
// engine's MilesAudioManager runs unchanged.
//
// Coverage: digital driver startup, 2D samples (WAV images in memory, PCM),
// "Fast 2D positional" 3D samples (distance attenuation and panning against
// the listener), streams opened through the file callbacks (WAV incl. IMA
// ADPCM, MP3) with loop counts, the quick play API used by mission briefings,
// AIL_WAV_info and AIL_decompress_ADPCM. End-of-sample and end-of-stream
// callbacks are delivered on a service thread, like the Miles timer thread.
// Not emulated: MIDI, DirectSound access, filters (none are enumerated, so
// the game skips its delay filter), 3D providers other than one stereo one.

#include "mss/mss.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace MilesEmu
{

bool isAvailable();

S32 AIL_startup(void);
void AIL_shutdown(void);
char *AIL_set_redist_directory(const char *dir);
S32 AIL_quick_startup(S32 use_digital, S32 use_MIDI, U32 output_rate, S32 output_bits, S32 output_channels);
void AIL_quick_handles(HDIGDRIVER *pdig, HMDIDRIVER *pmdi, HDLSDEVICE *pdls);
U32 AIL_get_timer_highest_delay(void);
void AIL_get_DirectSound_info(HSAMPLE sample, AILLPDIRECTSOUND *lplpDS, AILLPDIRECTSOUNDBUFFER *lplpDSB);
char *AIL_last_error(void);
void AIL_set_file_callbacks(AIL_file_open_callback opencb, AIL_file_close_callback closecb, AIL_file_seek_callback seekcb, AIL_file_read_callback readcb);
void AIL_mem_free_lock(void *ptr);
S32 AIL_WAV_info(const void *data, AILSOUNDINFO *info);
S32 AIL_decompress_ADPCM(const AILSOUNDINFO *info, void **outdata, U32 *outsize);
S32 AIL_enumerate_filters(HPROENUM *next, HPROVIDER *dest, char **name);

// 2D samples
HSAMPLE AIL_allocate_sample_handle(HDIGDRIVER dig);
void AIL_release_sample_handle(HSAMPLE sample);
void AIL_init_sample(HSAMPLE sample);
S32 AIL_set_sample_file(HSAMPLE sample, const void *file_image, S32 block);
S32 AIL_set_named_sample_file(HSAMPLE sample, const char *file_name, const void *file_image, S32 file_size, S32 block);
void AIL_start_sample(HSAMPLE sample);
void AIL_stop_sample(HSAMPLE sample);
void AIL_resume_sample(HSAMPLE sample);
void AIL_end_sample(HSAMPLE sample);
// (not part of Miles) whether it plays, or was paused while it did: not once its end was told; how long before the end it is told
bool AIL_sample_started(HSAMPLE sample);
void AIL_set_sample_end_notice(HSAMPLE sample, S32 milliseconds);
void AIL_set_sample_volume_pan(HSAMPLE sample, F32 volume, F32 pan);
void AIL_sample_volume_pan(HSAMPLE sample, F32 *volume, F32 *pan);
void AIL_set_sample_playback_rate(HSAMPLE sample, S32 playback_rate);
S32 AIL_sample_playback_rate(HSAMPLE sample);
void AIL_set_sample_loop_count(HSAMPLE sample, S32 count);
S32 AIL_sample_loop_count(HSAMPLE sample);
void AIL_sample_ms_position(HSAMPLE sample, S32 *total_ms, S32 *current_ms);
void AIL_set_sample_ms_position(HSAMPLE sample, S32 pos);
void AIL_set_sample_user_data(HSAMPLE sample, U32 index, S32 value);
S32 AIL_sample_user_data(HSAMPLE sample, U32 index);
AIL_sample_callback AIL_register_EOS_callback(HSAMPLE sample, AIL_sample_callback EOS);
HPROVIDER AIL_set_sample_processor(HSAMPLE sample, SAMPLESTAGE pipeline_stage, HPROVIDER provider);
void AIL_set_filter_sample_preference(HSAMPLE sample, const char *name, const void *val);

// 3D providers, listener and samples
S32 AIL_enumerate_3D_providers(HPROENUM *next, HPROVIDER *dest, char **name);
M3DRESULT AIL_open_3D_provider(HPROVIDER lib);
void AIL_close_3D_provider(HPROVIDER lib);
void AIL_set_3D_speaker_type(HPROVIDER lib, S32 speaker_type);
H3DPOBJECT AIL_open_3D_listener(HPROVIDER lib);
void AIL_close_3D_listener(H3DPOBJECT listener);
H3DSAMPLE AIL_allocate_3D_sample_handle(HPROVIDER lib);
void AIL_release_3D_sample_handle(H3DSAMPLE sample);
S32 AIL_set_3D_sample_file(H3DSAMPLE sample, const void *file_image);
void AIL_start_3D_sample(H3DSAMPLE sample);
void AIL_stop_3D_sample(H3DSAMPLE sample);
void AIL_resume_3D_sample(H3DSAMPLE sample);
void AIL_end_3D_sample(H3DSAMPLE sample);
bool AIL_3D_sample_started(H3DSAMPLE sample);
void AIL_set_3D_sample_end_notice(H3DSAMPLE sample, S32 milliseconds);
void AIL_set_3D_sample_volume(H3DSAMPLE sample, F32 volume);
F32 AIL_3D_sample_volume(H3DSAMPLE sample);
void AIL_set_3D_sample_playback_rate(H3DSAMPLE sample, S32 playback_rate);
S32 AIL_3D_sample_playback_rate(H3DSAMPLE sample);
void AIL_set_3D_sample_distances(H3DSAMPLE sample, F32 max_dist, F32 min_dist);
void AIL_set_3D_sample_occlusion(H3DSAMPLE sample, F32 occlusion);
void AIL_set_3D_sample_effects_level(H3DSAMPLE sample, F32 effect_level);
void AIL_set_3D_sample_loop_count(H3DSAMPLE sample, U32 count);
U32 AIL_3D_sample_loop_count(H3DSAMPLE sample);
U32 AIL_3D_sample_length(H3DSAMPLE sample);
U32 AIL_3D_sample_offset(H3DSAMPLE sample);
void AIL_set_3D_sample_offset(H3DSAMPLE sample, U32 offset);
AIL_3dsample_callback AIL_register_3D_EOS_callback(H3DSAMPLE sample, AIL_3dsample_callback EOS);
void AIL_set_3D_position(H3DPOBJECT obj, F32 X, F32 Y, F32 Z);
void AIL_set_3D_orientation(H3DPOBJECT obj, F32 X_face, F32 Y_face, F32 Z_face, F32 X_up, F32 Y_up, F32 Z_up);
void AIL_set_3D_velocity_vector(H3DPOBJECT obj, F32 x, F32 y, F32 z);
void AIL_set_3D_user_data(H3DPOBJECT obj, U32 index, S32 value);
S32 AIL_3D_user_data(H3DPOBJECT obj, U32 index);

// streams
HSTREAM AIL_open_stream(HDIGDRIVER dig, const char *filename, S32 stream_mem);
void AIL_close_stream(HSTREAM stream);
void AIL_start_stream(HSTREAM stream);
bool AIL_stream_started(HSTREAM stream);
void AIL_pause_stream(HSTREAM stream, S32 onoff);
void AIL_set_stream_volume_pan(HSTREAM stream, F32 volume, F32 pan);
void AIL_stream_volume_pan(HSTREAM stream, F32 *volume, F32 *pan);
void AIL_set_stream_loop_count(HSTREAM stream, S32 count);
S32 AIL_stream_loop_count(HSTREAM stream);
void AIL_set_stream_loop_block(HSTREAM stream, S32 loop_start, S32 loop_end);
void AIL_stream_ms_position(HSTREAM stream, S32 *total_milliseconds, S32 *current_milliseconds);
void AIL_set_stream_ms_position(HSTREAM stream, S32 pos);
void AIL_set_stream_playback_rate(HSTREAM stream, S32 rate);
S32 AIL_stream_playback_rate(HSTREAM stream);
AIL_stream_callback AIL_register_stream_callback(HSTREAM stream, AIL_stream_callback callback);

// Video soundtrack sink (not part of Miles): the FFmpeg video player pushes the
// decoded movie audio here. Interleaved float samples; underruns play silence.
struct VideoAudio;
VideoAudio *videoAudioOpen(int channels, int sampleRate);
void videoAudioPush(VideoAudio *audio, const float *interleaved, unsigned frames);
void videoAudioSetVolume(VideoAudio *audio, float volume);
void videoAudioClose(VideoAudio *audio);

// Music sink (not part of Miles): sounds played one after another without gaps (Red Alert 3's
// Pathfinder music queues the samples of its path here). Each is MPEG frames or a WAV file in
// memory, decoded on the audio thread as it plays: the decoder's first `skip` frames are dropped
// and the `prefix` samples play instead, `frames` in all (prefix included, at sampleRate).
// Between and after the sounds it is silent; it never ends by itself.
struct MusicSink;
struct MusicSound
{
	std::vector<unsigned char> data;
	std::vector<short> prefix;      // interleaved, `channels` of them
	unsigned channels = 2;
	unsigned sampleRate = 44100;
	unsigned skip = 0;
	unsigned frames = 0;
	int tag = 0;                    // reported while it plays
};
MusicSink *musicOpen();
void musicQueue(MusicSink *sink, MusicSound &&sound);   // (from any thread)
void musicClear(MusicSink *sink);                       // the sounds waiting are dropped
// the tag of the sound playing (-1: none), how many wait, milliseconds of it played
void musicState(MusicSink *sink, int *playing, int *waiting, unsigned *playedMs);
void musicSetVolume(MusicSink *sink, float volume);
void musicFade(MusicSink *sink, float volume, unsigned milliseconds);
void musicClose(MusicSink *sink);

// MPEG audio (not part of Miles): decodes MP3 frames to interleaved 16-bit samples; the engine
// uses it for Red Alert 3's EALayer3 sounds (Common/SageAudio.h)
bool decodeMp3(const uint8_t *data, size_t size, std::vector<int16_t> &pcm, unsigned &channels, unsigned &sampleRate);

// quick API (mission briefings)
HAUDIO AIL_quick_load_and_play(const char *filename, U32 loop_count, S32 wait_request);
void AIL_quick_set_volume(HAUDIO audio, F32 volume, F32 extravol);
void AIL_quick_unload(HAUDIO audio);

} // namespace MilesEmu
