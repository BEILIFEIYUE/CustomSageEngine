/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2025 TheSuperHackers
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

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

//////// FFmpegVideoPlayer.cpp ///////////////////////////
// Stephan Vedder, April 2025
/////////////////////////////////////////////////

//----------------------------------------------------------------------------
//         Includes
//----------------------------------------------------------------------------

#include "Lib/BaseType.h"
#include "VideoDevice/FFmpeg/FFmpegVideoPlayer.h"
#include "Common/AudioAffect.h"
#include "Common/EngineExtension.h"
#include "Common/GameAudio.h"
#include "Common/GameMemory.h"
#include "Common/GlobalData.h"
#include "Common/Registry.h"
#include "Common/FileSystem.h"
#include "Common/SageAssetManager.h"
#include "Common/SageGame.h"

#include "VideoDevice/FFmpeg/FFmpegFile.h"

extern "C" {
	#include <libavcodec/avcodec.h>
	#include <libswscale/swscale.h>
}

#ifdef RTS_HAS_OPENAL
#include "OpenALAudioDevice/OpenALAudioManager.h"
#include "OpenALAudioDevice/OpenALAudioStream.h"
#endif

#ifdef GGC_MILES_EMULATION
#include "MilesAudioDevice/RA3AudioManager.h"
#include "MilesEmulation.h"
#endif

#include <algorithm>
#include <chrono>
#include <cstdlib>

//----------------------------------------------------------------------------
//         Externals
//----------------------------------------------------------------------------



//----------------------------------------------------------------------------
//         Defines
//----------------------------------------------------------------------------
#define VIDEO_LANG_PATH_FORMAT "Data/%s/Movies/%s.%s"
#define VIDEO_PATH	"Data\\Movies"
#define VIDEO_EXT		"bik"



//----------------------------------------------------------------------------
//         Private Types
//----------------------------------------------------------------------------



//----------------------------------------------------------------------------
//         Private Data
//----------------------------------------------------------------------------



//----------------------------------------------------------------------------
//         Public Data
//----------------------------------------------------------------------------



//----------------------------------------------------------------------------
//         Private Prototypes
//----------------------------------------------------------------------------



//----------------------------------------------------------------------------
//         Private Functions
//----------------------------------------------------------------------------



//----------------------------------------------------------------------------
//         Public Functions
//----------------------------------------------------------------------------


//============================================================================
// FFmpegVideoPlayer::FFmpegVideoPlayer
//============================================================================

FFmpegVideoPlayer::FFmpegVideoPlayer()
{

}

//============================================================================
// FFmpegVideoPlayer::~FFmpegVideoPlayer
//============================================================================

FFmpegVideoPlayer::~FFmpegVideoPlayer()
{
	deinit();
}

//============================================================================
// FFmpegVideoPlayer::init
//============================================================================

void	FFmpegVideoPlayer::init()
{
	// Need to load the stuff from the ini file.
	VideoPlayer::init();

	initializeBinkWithMiles();
}

//============================================================================
// FFmpegVideoPlayer::deinit
//============================================================================

void FFmpegVideoPlayer::deinit()
{
	TheAudio->releaseHandleForBink();
	VideoPlayer::deinit();
}

//============================================================================
// FFmpegVideoPlayer::reset
//============================================================================

void	FFmpegVideoPlayer::reset()
{
	VideoPlayer::reset();
}

//============================================================================
// FFmpegVideoPlayer::update
//============================================================================

void	FFmpegVideoPlayer::update()
{
	VideoPlayer::update();

}

//============================================================================
// FFmpegVideoPlayer::loseFocus
//============================================================================

void	FFmpegVideoPlayer::loseFocus()
{
	VideoPlayer::loseFocus();
}

//============================================================================
// FFmpegVideoPlayer::regainFocus
//============================================================================

void	FFmpegVideoPlayer::regainFocus()
{
	VideoPlayer::regainFocus();
}

//============================================================================
// FFmpegVideoPlayer::createStream
//============================================================================

VideoStreamInterface* FFmpegVideoPlayer::createStream( File* file, File* soundtrack )
{

	if ( file == nullptr )
	{
		if ( soundtrack )
			soundtrack->close();
		return nullptr;
	}

	FFmpegFile* ffmpegHandle = NEW FFmpegFile();
	if(!ffmpegHandle->open(file))
	{
		delete ffmpegHandle;
		if ( soundtrack )
			soundtrack->close();
		return nullptr;
	}

	// OpenCNC: a soundtrack in a file of its own
	FFmpegFile* soundtrackHandle = nullptr;
	if ( soundtrack )
	{
		soundtrackHandle = NEW FFmpegFile();
		if ( !soundtrackHandle->open(soundtrack) )
		{
			delete soundtrackHandle;
			soundtrackHandle = nullptr;
		}
	}

	FFmpegVideoStream *stream = NEW FFmpegVideoStream(ffmpegHandle, soundtrackHandle);

	if ( stream )
	{

		stream->m_next = m_firstStream;
		stream->m_player = this;
		m_firstStream = stream;

		// never let volume go to 0, as Bink will interpret that as "play at full volume".
		Int mod = (Int) ((TheAudio->getVolume(AudioAffect_Speech) * 0.8f) * 100) + 1;
		[[maybe_unused]]  Int volume = (32768 * mod) / 100;
		DEBUG_LOG(("FFmpegVideoPlayer::createStream() - About to set volume (%g -> %d -> %d",
			TheAudio->getVolume(AudioAffect_Speech), mod, volume));
		//BinkSetVolume( stream->m_handle,0, volume);
		DEBUG_LOG(("FFmpegVideoPlayer::createStream() - set volume"));
	}

	return stream;
}

//============================================================================
// FFmpegVideoPlayer::open
//============================================================================

VideoStreamInterface*	FFmpegVideoPlayer::open( AsciiString movieTitle )
{
	VideoStreamInterface*	stream = nullptr;

	const Video* pVideo = getVideo(movieTitle);
	if (pVideo) {
		DEBUG_LOG(("FFmpegVideoPlayer::createStream() - About to open bink file"));

		if (TheGlobalData->m_modDir.isNotEmpty())
		{
			char filePath[ _MAX_PATH ];
			snprintf( filePath, ARRAY_SIZE(filePath), "%s%s\\%s.%s", TheGlobalData->m_modDir.str(), VIDEO_PATH, pVideo->m_filename.str(), VIDEO_EXT );
			File* file =  TheFileSystem->openFile(filePath);
			DEBUG_ASSERTLOG(!file, ("opened bink file %s", filePath));
			if (file)
			{
				return createStream( file );
			}
		}

		char localizedFilePath[ _MAX_PATH ];
		snprintf( localizedFilePath, ARRAY_SIZE(localizedFilePath), VIDEO_LANG_PATH_FORMAT, GetRegistryLanguage().str(), pVideo->m_filename.str(), VIDEO_EXT );
		File* file =  TheFileSystem->openFile(localizedFilePath);
		DEBUG_ASSERTLOG(!file, ("opened localized bink file %s", localizedFilePath));
		if (!file)
		{
			char filePath[ _MAX_PATH ];
			snprintf( filePath, ARRAY_SIZE(filePath), "%s\\%s.%s", VIDEO_PATH, pVideo->m_filename.str(), VIDEO_EXT );
			file = TheFileSystem->openFile(filePath);
			DEBUG_ASSERTLOG(!file, ("opened bink file %s", filePath));
		}

		DEBUG_LOG(("FFmpegVideoPlayer::createStream() - About to create stream"));
		stream = createStream( file );
	}
	else
	{
		stream = openExternalMovie( movieTitle );
	}

	return stream;
}

VideoStreamInterface* FFmpegVideoPlayer::openExternalMovie( const AsciiString &movieTitle )
{
	File *video = nullptr;
	File *sound = nullptr;
	if ( !EngineExtension::openExternalMovie( movieTitle, video, sound ) )
		return nullptr;
	return createStream( video, sound );
}

//============================================================================
// FFmpegVideoPlayer::load
//============================================================================

VideoStreamInterface*	FFmpegVideoPlayer::load( AsciiString movieTitle )
{
	return open(movieTitle); // load() used to have the same body as open(), so I'm combining them.  Munkee.
}

//============================================================================
//============================================================================
void FFmpegVideoPlayer::notifyVideoPlayerOfNewProvider( Bool nowHasValid )
{
	if (!nowHasValid) {
		TheAudio->releaseHandleForBink();
		//BinkSetSoundTrack(0, 0);
	} else {
		initializeBinkWithMiles();
	}
}

//============================================================================
//============================================================================
void FFmpegVideoPlayer::initializeBinkWithMiles()
{
	Int retVal = 0;
	void *driver = TheAudio->getHandleForBink();

	if ( driver )
	{
		//retVal = BinkSoundUseDirectSound(driver);
	}
	if( !driver || retVal == 0)
	{
		//BinkSetSoundTrack ( 0,0 );
	}
}

//============================================================================
// FFmpegVideoStream::FFmpegVideoStream
//============================================================================

FFmpegVideoStream::FFmpegVideoStream(FFmpegFile* file, FFmpegFile* soundtrack)
: m_ffmpegFile(file), m_soundtrack(soundtrack), m_soundtrackGood(soundtrack != nullptr)
{
	m_ffmpegFile->setFrameCallback(onFrame);
	m_ffmpegFile->setUserData(this);
	if (m_soundtrack)
	{
		m_soundtrack->setFrameCallback(onFrame);
		m_soundtrack->setUserData(this);
	}

#ifdef RTS_USE_OPENAL
	// Release the audio handle if it's already in use
	OpenALAudioStream* audioStream = (OpenALAudioStream*)TheAudio->getHandleForBink();
	audioStream->reset();
#endif

	// Decode until we have our first video frame
	while (m_good && m_gotFrame == false)
		m_good = m_ffmpegFile->decodePacket();
	pumpSoundtrack();

 #ifdef RTS_USE_OPENAL
	// Start audio playback
	audioStream->play();
#endif

	m_startTime = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
}

//============================================================================
// FFmpegVideoStream::~FFmpegVideoStream
//============================================================================

FFmpegVideoStream::~FFmpegVideoStream()
{
#ifdef GGC_MILES_EMULATION
	if (m_notifiedMovieDucking) {
		RA3AudioEngine::notifyMovieAudioStopped();
		m_notifiedMovieDucking = false;
	}
	MilesEmu::videoAudioClose(static_cast<MilesEmu::VideoAudio *>(m_audioSink));
	m_audioSink = nullptr;
#endif
	av_freep(&m_audioBuffer);
	av_frame_free(&m_frame);
	sws_freeContext(m_swsContext);
	delete m_ffmpegFile;
	delete m_soundtrack;
}

//============================================================================
// FFmpegVideoStream::pumpSoundtrack -- OpenCNC: keeps the separate soundtrack
// about half a second ahead of the picture
//============================================================================

#ifdef GGC_MILES_EMULATION
namespace
{
bool cc3SixChannelDownmixActive()
{
	const Sage::Game g = (TheSageAssetManager != nullptr) ? TheSageAssetManager->game() : Sage::currentGame();
	if (g == Sage::Game::TiberiumWars)
	{
		const char *old = getenv("GGC_CC3_CAMPAIGN_UI_OLD");
		return !(old != nullptr && old[0] == '1');
	}
	if (g == Sage::Game::KanesWrath)
	{
		const char *old = getenv("GGC_CC3_KW_CAMPAIGN_UI_OLD");
		return !(old != nullptr && old[0] == '1');
	}
	return false;
}

Real currentMovieAudioVolume()
{
	if (const RA3AudioManager *ra3 = RA3AudioManager::tryGet())
		return ra3->getEffectiveMovieVolume();
	return TheAudio != nullptr ? TheAudio->getVolume(AudioAffect_Speech) : 1.0f;
}
} // namespace
#endif

void FFmpegVideoStream::pumpSoundtrack()
{
	if (!m_soundtrack)
		return;
	const double pictureSeconds = m_ffmpegFile->getCurrentFrame() * (m_ffmpegFile->getFrameTime() / 1000.0);
	while (m_soundtrackGood && m_audioSeconds < pictureSeconds + 0.5)
		m_soundtrackGood = m_soundtrack->decodePacket();
}

void FFmpegVideoStream::onFrame(AVFrame *frame, int stream_idx, int stream_type, void *user_data)
{
	FFmpegVideoStream *videoStream = static_cast<FFmpegVideoStream *>(user_data);
	if (stream_type == AVMEDIA_TYPE_VIDEO) {
		av_frame_free(&videoStream->m_frame);
		videoStream->m_frame = av_frame_clone(frame);
		videoStream->m_gotFrame = true;
	}
#ifdef GGC_MILES_EMULATION
	else if (stream_type == AVMEDIA_TYPE_AUDIO) {
		// x64: convert to interleaved float and feed the miniaudio soundtrack sink.
		const int channels = frame->ch_layout.nb_channels;
		const int frames = frame->nb_samples;
		if (channels <= 0 || frames <= 0)
			return;
		const bool downmixEa51 = (channels == 6 && cc3SixChannelDownmixActive());
		const int outChannels = downmixEa51 ? 2 : channels;
		if (videoStream->m_audioSink == nullptr) {
			videoStream->m_audioSink = MilesEmu::videoAudioOpen(outChannels, frame->sample_rate);
			if (videoStream->m_audioSink == nullptr)
				return;
			if (!videoStream->m_notifiedMovieDucking && RA3AudioEngine::duckingOn()) {
				RA3AudioEngine::notifyMovieAudioStarted();
				videoStream->m_notifiedMovieDucking = true;
			}
			MilesEmu::videoAudioSetVolume(static_cast<MilesEmu::VideoAudio *>(videoStream->m_audioSink),
				currentMovieAudioVolume());
		}
		const size_t bytes = size_t(frames) * outChannels * sizeof(float);
		videoStream->m_audioBuffer = static_cast<uint8_t *>(av_realloc(videoStream->m_audioBuffer, bytes));
		if (videoStream->m_audioBuffer == nullptr)
			return;
		float *out = reinterpret_cast<float *>(videoStream->m_audioBuffer);
		const AVSampleFormat fmt = static_cast<AVSampleFormat>(frame->format);
		auto readSample = [&](int c, int i, bool &ok) -> float {
			ok = true;
			switch (fmt) {
				case AV_SAMPLE_FMT_FLTP: return reinterpret_cast<const float *>(frame->extended_data[c])[i];
				case AV_SAMPLE_FMT_FLT:  return reinterpret_cast<const float *>(frame->extended_data[0])[i * channels + c];
				case AV_SAMPLE_FMT_S16P: return reinterpret_cast<const int16_t *>(frame->extended_data[c])[i] / 32768.0f;
				case AV_SAMPLE_FMT_S16:  return reinterpret_cast<const int16_t *>(frame->extended_data[0])[i * channels + c] / 32768.0f;
				case AV_SAMPLE_FMT_S32P: return reinterpret_cast<const int32_t *>(frame->extended_data[c])[i] / 2147483648.0f;
				case AV_SAMPLE_FMT_S32:  return reinterpret_cast<const int32_t *>(frame->extended_data[0])[i * channels + c] / 2147483648.0f;
				default: ok = false; return 0.0f;
			}
		};
		if (downmixEa51) {
			// EA GSTR 6-channel movies use [0]=FL, [1]=FC (dialogue), [2]=FR, [3]=BL, [4]=BR, [5]=LFE.
			constexpr float kMix = 0.70710678f;
			for (int i = 0; i < frames; ++i) {
				bool ok = true;
				const float fl = readSample(0, i, ok);
				if (!ok)
					return;
				const float fc = readSample(1, i, ok);
				const float fr = readSample(2, i, ok);
				const float bl = readSample(3, i, ok);
				const float br = readSample(4, i, ok);
				out[i * 2 + 0] = std::max(-1.0f, std::min(1.0f, fl + kMix * (fc + bl)));
				out[i * 2 + 1] = std::max(-1.0f, std::min(1.0f, fr + kMix * (fc + br)));
			}
		} else {
			for (int i = 0; i < frames; ++i) {
				for (int c = 0; c < channels; ++c) {
					bool ok = true;
					const float v = readSample(c, i, ok);
					if (!ok)
						return;
					out[i * channels + c] = v;
				}
			}
		}
		MilesEmu::videoAudioPush(static_cast<MilesEmu::VideoAudio *>(videoStream->m_audioSink), out, unsigned(frames));
		if (frame->sample_rate > 0)
			videoStream->m_audioSeconds += double(frames) / frame->sample_rate;
	}
#endif
#ifdef RTS_USE_OPENAL
	else if (stream_type == AVMEDIA_TYPE_AUDIO) {
		OpenALAudioStream* audioStream = (OpenALAudioStream*)TheAudio->getHandleForBink();
		audioStream->update();
		AVSampleFormat sampleFmt = static_cast<AVSampleFormat>(frame->format);
		const int bytesPerSample = av_get_bytes_per_sample(sampleFmt);
		const int frameSize = av_samples_get_buffer_size(nullptr, frame->ch_layout.nb_channels, frame->nb_samples, sampleFmt, 1);
		uint8_t* frameData = frame->data[0];
		// The format is planar - convert it to interleaved
		if (av_sample_fmt_is_planar(sampleFmt))
		{
			videoStream->m_audioBuffer = static_cast<uint8_t*>(av_realloc(videoStream->m_audioBuffer, frameSize));
			if (videoStream->m_audioBuffer == nullptr)
			{
				DEBUG_LOG(("Failed to allocate audio buffer"));
				return;
			}

			// Write the samples into our audio buffer
			for (int sample_idx = 0; sample_idx < frame->nb_samples; sample_idx++)
			{
				int byte_offset = sample_idx * bytesPerSample;
				for (int channel_idx = 0; channel_idx < frame->ch_layout.nb_channels; channel_idx++)
				{
					uint8_t* dst = &videoStream->m_audioBuffer[byte_offset * frame->ch_layout.nb_channels + channel_idx * bytesPerSample];
					uint8_t* src = &frame->data[channel_idx][byte_offset];
					memcpy(dst, src, bytesPerSample);
				}
			}
			frameData = videoStream->m_audioBuffer;
		}

		ALenum format = OpenALAudioManager::getALFormat(frame->ch_layout.nb_channels, bytesPerSample * 8);
		audioStream->bufferData(frameData, frameSize, format, frame->sample_rate);
	}
#endif
}


//============================================================================
// FFmpegVideoStream::update
//============================================================================

void FFmpegVideoStream::update()
{
#ifdef GGC_MILES_EMULATION
	if (m_audioSink != nullptr)
		MilesEmu::videoAudioSetVolume(static_cast<MilesEmu::VideoAudio *>(m_audioSink), currentMovieAudioVolume());
#endif
#ifdef RTS_USE_OPENAL
	// Start audio playback
	OpenALAudioStream* audioStream = (OpenALAudioStream*)TheAudio->getHandleForBink();
	audioStream->play();
#endif
	//BinkWait( m_handle );
}

//============================================================================
// FFmpegVideoStream::isFrameReady
//============================================================================

Bool FFmpegVideoStream::isFrameReady()
{
	uint64_t time = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
	bool ready = (time - m_startTime) >= m_ffmpegFile->getFrameTime() * frameIndex();
	return ready;

	//return !BinkWait( m_handle );
}

//============================================================================
// FFmpegVideoStream::frameDecompress
//============================================================================

void FFmpegVideoStream::frameDecompress()
{
	//BinkDoFrame( m_handle );
}

//============================================================================
// FFmpegVideoStream::frameRender
//============================================================================

void FFmpegVideoStream::frameRender( VideoBuffer *buffer )
{
	if (buffer == nullptr) {
		return;
	}

	if (m_frame == nullptr) {
		return;
	}

	if (m_frame->data == nullptr) {
		return;
	}

	AVPixelFormat dst_pix_fmt;

	switch (buffer->format()) {
		case VideoBuffer::TYPE_R8G8B8:
			dst_pix_fmt = AV_PIX_FMT_RGB24;
			break;
		case VideoBuffer::TYPE_X8R8G8B8:
			dst_pix_fmt = AV_PIX_FMT_BGRA;
			break;
		case VideoBuffer::TYPE_R5G6B5:
			dst_pix_fmt = AV_PIX_FMT_RGB565;
			break;
		case VideoBuffer::TYPE_X1R5G5B5:
			dst_pix_fmt = AV_PIX_FMT_RGB555;
			break;
		default:
			return;
	}

	m_swsContext = sws_getCachedContext(m_swsContext,
		width(),
		height(),
		static_cast<AVPixelFormat>(m_frame->format),
		buffer->width(),
		buffer->height(),
		dst_pix_fmt,
		SWS_BICUBIC,
		nullptr,
		nullptr,
		nullptr);

	uint8_t *buffer_data = static_cast<uint8_t *>(buffer->lock());
	if (buffer_data == nullptr) {
		DEBUG_LOG(("Failed to lock videobuffer"));
		return;
	}

	int dst_strides[] = { (int)buffer->pitch() };
	uint8_t *dst_data[] = { buffer_data };
	[[maybe_unused]] int result =
		sws_scale(m_swsContext, m_frame->data, m_frame->linesize, 0, height(), dst_data, dst_strides);
	DEBUG_ASSERTLOG(result >= 0, ("Failed to scale frame"));
	buffer->unlock();
}

//============================================================================
// FFmpegVideoStream::frameNext
//============================================================================

void FFmpegVideoStream::frameNext()
{
	m_gotFrame = false;
	// Decode until we have our next video frame
	while (m_good && m_gotFrame == false)
		m_good = m_ffmpegFile->decodePacket();
	pumpSoundtrack();
}

//============================================================================
// FFmpegVideoStream::frameIndex
//============================================================================

Int FFmpegVideoStream::frameIndex()
{
	return m_ffmpegFile->getCurrentFrame();
}

//============================================================================
// FFmpegVideoStream::totalFrames
//============================================================================

Int	FFmpegVideoStream::frameCount()
{
	return m_ffmpegFile->getNumFrames();
}

//============================================================================
// FFmpegVideoStream::frameGoto
//============================================================================

void FFmpegVideoStream::frameGoto( Int index )
{
	m_ffmpegFile->seekFrame(index);
}

//============================================================================
// VideoStream::height
//============================================================================

Int		FFmpegVideoStream::height()
{
	return m_ffmpegFile->getHeight();
}

//============================================================================
// VideoStream::width
//============================================================================

Int		FFmpegVideoStream::width()
{
	return m_ffmpegFile->getWidth();
}


