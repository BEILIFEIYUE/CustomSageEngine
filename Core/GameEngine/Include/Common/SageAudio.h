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
// SageAudio.h -- Red Alert 3 audio for the engine.
//
// Audio data:
//   * An AudioFile asset (audio stream, data\audio.manifest) holds the sample
//     count, rate and channels; the sound itself is a separate file next to the
//     stream: data\<stream>\cdata\<typeId>.<typeHash>.<instanceId>.<instanceHash>.cdata
//     (in <Language>Audio*.big), sometimes RefPack-compressed as a whole.
//   * The sound is in EA's "EAAC" layout: an 8-byte header (codec, channels,
//     rate, sample count; kept in the asset instead for streamed files), then
//     blocks of [flags+size, samples, codec data].
//   * Codecs in RA3 1.12: EA-XAS v1 (ADPCM, 82 %) and EALayer3 (MPEG layer III
//     granules in EA's own framing, used for speech; version 1 for the music).
// Sound definitions:
//   * AudioEvent assets (global stream) are close to the engine's AudioEvent
//     INI blocks; audioEventIni() writes one. A Multisound plays several events
//     at once (written as an AudioEvent with "Subsounds").
//
// Only the standard library is used (tools/sage/stream_test.cpp links it too).
// ---------------------------------------------------------------------------

#pragma once

#include "Common/SageAssetDatabase.h"

#include <string>
#include <vector>

namespace Sage
{

struct AudioFileInfo
{
	unsigned channels = 0;
	unsigned samples = 0;
	unsigned sampleRate = 0;
	const uint8_t *header = nullptr;   ///< codec header kept in the asset (streamed files), else nullptr
	unsigned headerSize = 0;
	std::string subtitle;              ///< string label of the subtitle
};

/// reads an AudioFile asset
bool readAudioFileInfo(const Asset &audioFile, AudioFileInfo &out);

/// archive path of the sound data of an AudioFile asset
std::string audioDataPath(const Asset &audioFile);

/// decodes MPEG audio frames (EALayer3 is turned into standard MPEG layer III frames)
/// into interleaved 16-bit samples; provided by the audio device (miniaudio)
typedef bool (*MpegDecoder)(const uint8_t *frames, size_t size, std::vector<int16_t> &pcm, unsigned &channels,
                            unsigned &sampleRate);
void setMpegDecoder(MpegDecoder decoder);

struct DecodedAudio
{
	std::vector<int16_t> pcm;   ///< interleaved
	unsigned channels = 0;      ///< 1 or 2 (more channels are mixed down to stereo)
	unsigned sampleRate = 0;
	const char *codec = "";
};

/// decodes the sound of an AudioFile asset
bool decodeAudioFile(const Asset &audioFile, FileSource &files, DecodedAudio &out, std::string &error);

/// a RIFF WAVE file (16-bit PCM)
void makeWav(const DecodedAudio &audio, std::vector<uint8_t> &out);

/// A sound made ready to play while it decodes (the samples of a Pathfinder music track, which play one
/// after another without gaps): EALayer3 version 1 as standard MPEG frames, of which the decoder's
/// first `skip` frames of output are dropped and the `prefix` samples (carried as PCM) play instead;
/// anything else decoded whole into a WAV file (no skip, no prefix). `frames` in all, prefix included.
struct PlayableSound
{
	std::vector<uint8_t> data;     ///< MPEG frames, or a WAV file
	bool mpeg = false;
	std::vector<int16_t> prefix;   ///< interleaved
	unsigned skip = 0;
	unsigned frames = 0;
	unsigned channels = 0;
	unsigned sampleRate = 0;
};
/// header: the codec header (EAAC layout: 8 bytes and more); data: the blocks
bool makePlayable(const uint8_t *header, size_t headerSize, const uint8_t *data, size_t size, PlayableSound &out,
                  std::string &error);

/// where such sounds play one after another without gaps (provided by the audio device; nullptr when
/// there is none): a sink plays what is queued, silent in between, until closed. queue may be called
/// from any thread; state gives the tag of the sound playing (-1: none), how many wait, and the
/// milliseconds of it played.
struct MusicOutput
{
	void *(*open)();
	void (*queue)(void *sink, PlayableSound &&sound, int tag);
	void (*clear)(void *sink);
	void (*state)(void *sink, int *playing, int *waiting, unsigned *playedMs);
	void (*volume)(void *sink, float volume);
	void (*fade)(void *sink, float volume, unsigned milliseconds);
	void (*close)(void *sink);
};
void setMusicOutput(const MusicOutput *output);
const MusicOutput *musicOutput();

/// the engine's AudioEvent INI block for an AudioEvent, Multisound, AmbientStream, DialogEvent or MusicTrack asset
/// ("AudioEvent <name> ... End"); empty when the asset has no sound to play
std::string audioEventIni(const Asset &event);

/// duration in milliseconds of an AudioEvent, Multisound, AmbientStream, DialogEvent or MusicTrack asset from its
/// AudioFile metadata (0 when unknown or empty; works without an audio output device)
unsigned audioEventDurationMs(const Asset &event);

} // namespace Sage
