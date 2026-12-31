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
// RA3AudioManager.cpp -- Standalone SAGE 2.0 (Red Alert 3 / Uprising) audio
// subsystem decoupled from Generals Zero Hour's AudioManager/SoundManager/
// MilesAudioManager. See RA3AudioManager.h for full IDA 1.12 address mapping.
// ---------------------------------------------------------------------------

#include "Lib/BaseType.h"
#include "MilesAudioDevice/RA3AudioManager.h"

#include "Common/AudioAffect.h"
#include "Common/GameCommon.h"
#include "GameClient/DebugDisplay.h"
#include "Common/AudioEventInfo.h"
#include "Common/AudioEventRTS.h"
#include "Common/AudioHandleSpecialValues.h"
#include "Common/AudioRandomValue.h"
#include "Common/AudioRequest.h"
#include "Common/AudioSettings.h"
#include "Common/File.h"
#include "Common/FileSystem.h"
#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "Common/CustomSageRules.h"
#include "Common/OptionPreferences.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/SageAssetManager.h"
#include "Common/SageAudio.h"
#include "Common/SageGame.h"
#include "Common/SageSettings/SageAudioSettings.h"
#include "Common/SageSettings/SageCameraSettings.h"
#include "GameClient/ControlBar.h"
#include "GameClient/Display.h"
#include "GameClient/Drawable.h"
#include "GameClient/GameClient.h"
#include "GameClient/View.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3ObjectStatuses.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/TerrainLogic.h"
#include "WWMath/matrix3d.h"

#include "MilesEmulation.h"
#include "MilesLoader.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

namespace
{

enum { MILES_INFINITE_LOOPS = 0 };

static RA3AudioManager *s_activeRA3Audio = nullptr;

inline Real clamp01(Real v)
{
	return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
}

inline Real dist3DSq(const Coord3D &a, const Coord3D &b)
{
	const Real dx = a.x - b.x;
	const Real dy = a.y - b.y;
	const Real dz = a.z - b.z;
	return dx * dx + dy * dy + dz * dz;
}

inline Real dist2DSq(Real ax, Real ay, Real bx, Real by)
{
	const Real dx = ax - bx;
	const Real dy = ay - by;
	return dx * dx + dy * dy;
}

// 2D point-to-segment squared distance used by 0x5B1380 (Point_Math_5B1380).
Real pointToSegment2DSq(Real px, Real py, Real ax, Real ay, Real bx, Real by)
{
	const Real vx = bx - ax;
	const Real vy = by - ay;
	const Real lenSq = vx * vx + vy * vy;
	if (lenSq <= 1.0e-6f)
		return dist2DSq(px, py, ax, ay);
	Real t = ((px - ax) * vx + (py - ay) * vy) / lenSq;
	if (t < 0.0f)
		t = 0.0f;
	else if (t > 1.0f)
		t = 1.0f;
	const Real qx = ax + t * vx;
	const Real qy = ay + t * vy;
	return dist2DSq(px, py, qx, qy);
}

static U32 AILCALLBACK ra3StreamOpen(char const *fileName, void **fileHandle)
{
	if (fileName == nullptr || fileHandle == nullptr || TheFileSystem == nullptr)
		return 0;
	File *f = TheFileSystem->openFile(fileName, File::READ | File::BINARY | File::STREAMING);
	if (f == nullptr)
		return 0;
	*fileHandle = f;
	return 1;
}

static void AILCALLBACK ra3StreamClose(void *fileHandle)
{
	if (fileHandle != nullptr)
		static_cast<File *>(fileHandle)->close();
}

static S32 AILCALLBACK ra3StreamSeek(void *fileHandle, S32 offset, U32 type)
{
	if (fileHandle == nullptr)
		return 0;
	File::seekMode mode = File::START;
	switch (type)
	{
	case AIL_FILE_SEEK_BEGIN: mode = File::START; break;
	case AIL_FILE_SEEK_CURRENT: mode = File::CURRENT; break;
	case AIL_FILE_SEEK_END: mode = File::END; break;
	default: return 0;
	}
	return static_cast<File *>(fileHandle)->seek(offset, mode);
}

static U32 AILCALLBACK ra3StreamRead(void *fileHandle, void *buffer, U32 bytes)
{
	if (fileHandle == nullptr || buffer == nullptr)
		return 0;
	return static_cast<U32>(static_cast<File *>(fileHandle)->read(buffer, bytes));
}

Bool extractAssetStemFromWavPath(const char *path, std::string &outStem)
{
	if (path == nullptr)
		return FALSE;
	const size_t len = strlen(path);
	if (len < 5 || _stricmp(path + len - 4, ".wav") != 0)
		return FALSE;
	const char *base = path;
	for (const char *c = path; *c != '\0'; ++c)
		if (*c == '\\' || *c == '/')
			base = c + 1;
	if (path + len - 4 <= base)
		return FALSE;
	outStem.assign(base, static_cast<size_t>((path + len - 4) - base));
	return TRUE;
}

Real lookupSageAssetDurationMs(SageAssetManager *mgr, const std::string &stem)
{
	if (mgr == nullptr || stem.empty())
		return -1.0f;
	Sage::AssetDatabase &db = mgr->database();
	const Sage::Asset *a = db.find("AudioFile", stem.c_str());
	if (a == nullptr)
		a = db.find("AudioFileMP3Passthrough", stem.c_str());
	if (a == nullptr || !db.ensureData(a))
		return -1.0f;
	Sage::AudioFileInfo info;
	if (Sage::readAudioFileInfo(*a, info) && info.sampleRate > 0 && info.samples > 0)
		return (static_cast<Real>(info.samples) * 1000.0f) / static_cast<Real>(info.sampleRate);
	return -1.0f;
}

Bool isPermanentLoopEvent(const AudioEventRTS *ev, const AudioEventInfo *info)
{
	if (ev != nullptr && ev->isForcedLoop())
		return TRUE;
	return info != nullptr && info->isPermanentSound();
}

AsciiString currentPortionFilename(DynamicAudioEventRTS *event)
{
	if (event == nullptr)
		return AsciiString::TheEmptyString;
	switch (event->getNextPlayPortion())
	{
	case PP_Attack:
		return event->getAttackFilename();
	case PP_Sound:
		return event->getFilename();
	case PP_Decay:
		return event->getDecayFilename();
	default:
		return AsciiString::TheEmptyString;
	}
}

Int getObservedOrLocalPlayerIndex()
{
	if (ThePlayerList == nullptr)
		return -1;
	Player *p = ThePlayerList->getLocalPlayer();
	if (p != nullptr && !p->isPlayerActive() && TheControlBar != nullptr)
	{
		if (Player *obs = TheControlBar->getObserverLookAtPlayer())
			p = obs;
	}
	return p != nullptr ? p->getPlayerIndex() : -1;
}

} // namespace

//-------------------------------------------------------------------------------------------------
Bool RA3AudioManager::ra3AudioEngineOn()
{
	return RA3AudioEngine::shouldUseDecoupledEngine();
}

//-------------------------------------------------------------------------------------------------
RA3AudioManager *RA3AudioManager::tryGet()
{
	return (s_activeRA3Audio != nullptr && TheAudio == s_activeRA3Audio) ? s_activeRA3Audio : nullptr;
}

//-------------------------------------------------------------------------------------------------
RA3AudioManager::RA3AudioManager(Bool headless)
	: m_headless(headless)
{
	for (Int i = 0; i < AVS_COUNT; ++i)
	{
		m_submixSystem[i] = 1.0f;
		m_submixScript[i] = 1.0f;
	}
	for (Int i = 0; i < 4; ++i)
	{
		m_groundCorners[i].zero();
		m_testGroundCorners[i].zero();
	}
	m_zoomVolume = 1.0f;
	s_activeRA3Audio = this;

	RA3AudioEngine::Bridge b;
	b.m_instance = this;
	b.m_setSubmixVolume = [](void *self, AudioVolumeSlider s, Real v, Bool sys) {
		static_cast<RA3AudioManager *>(self)->setSubmixVolume(s, v, sys);
	};
	b.m_getSubmixVolume = [](const void *self, AudioVolumeSlider s) -> Real {
		return static_cast<const RA3AudioManager *>(self)->getSubmixVolume(s);
	};
	b.m_getSubmixDuckMultiplier = [](const void *self, AudioVolumeSlider s) -> Real {
		return static_cast<const RA3AudioManager *>(self)->getSubmixDuckMultiplier(s);
	};
	b.m_notifyMovieAudioStarted = [](void *self) {
		static_cast<RA3AudioManager *>(self)->notifyMovieAudioStarted();
	};
	b.m_notifyMovieAudioStopped = [](void *self) {
		static_cast<RA3AudioManager *>(self)->notifyMovieAudioStopped();
	};
	b.m_getDiagnostics = [](const void *self) -> RA3AudioDiagnostics {
		return static_cast<const RA3AudioManager *>(self)->getDiagnostics();
	};
	b.m_getVoiceByHandle = [](const void *self, AudioHandle h, RA3AudioVoiceSnapshot &out) -> Bool {
		return static_cast<const RA3AudioManager *>(self)->getVoiceSnapshotByHandle(h, out);
	};
	b.m_getVoiceByName = [](const void *self, const AsciiString &n, RA3AudioVoiceSnapshot &out) -> Bool {
		return static_cast<const RA3AudioManager *>(self)->getVoiceSnapshotByName(n, out);
	};
	b.m_setTestCamera = [](void *self, const Coord3D &cam, const Coord3D &lookAt, const Coord3D corners[4], Bool hasCorners) {
		static_cast<RA3AudioManager *>(self)->setTestCameraOverride(cam, lookAt, corners, hasCorners);
	};
	b.m_clearTestCamera = [](void *self) {
		static_cast<RA3AudioManager *>(self)->clearTestCameraOverride();
	};
	b.m_noteAnimPlayed = [](void *self) {
		static_cast<RA3AudioManager *>(self)->noteAnimationSoundPlayed();
	};
	b.m_noteAnimCulled = [](void *self) {
		static_cast<RA3AudioManager *>(self)->noteAnimationSoundCulled();
	};
	RA3AudioEngine::registerBridge(&b);
}

//-------------------------------------------------------------------------------------------------
RA3AudioManager::~RA3AudioManager()
{
	RA3AudioEngine::unregisterBridge(this);
	stopAudio(AudioAffect_All);
	removeAllAudioRequests();
	m_queuedStarts.clear();
	m_trackedLoops.clear();
	m_ambientStreams.clear();
	if (!m_headless)
		Sage::setMusicOutput(nullptr);
	closeDevice();
	clearSampleCache();
	if (s_activeRA3Audio == this)
		s_activeRA3Audio = nullptr;
	if (TheAudio == this)
		TheAudio = nullptr;
}

//-------------------------------------------------------------------------------------------------
#if defined(RTS_DEBUG)
void RA3AudioManager::audioDebugDisplay(DebugDisplayInterface *dd, void *, FILE *fp)
{
	if (dd != nullptr)
	{
		dd->printf("RA3AudioManager (1.12 SageAudioManager): voices=%d/%d loops=%d ambient=%d zoomBoost=%.2f zoomFade=%.2f\n",
			(int)m_activeVoices.size(), (int)m_maxVoicePoolSize, (int)m_trackedLoops.size(),
			(int)m_ambientStreams.size(), m_zoomVolume, m_zoomFade);
		dd->printf("  VolMic=(%.1f, %.1f, %.1f) PanMic=(%.1f, %.1f, %.1f)\n",
			m_volumeMicPos.x, m_volumeMicPos.y, m_volumeMicPos.z,
			m_panningMicPos.x, m_panningMicPos.y, m_panningMicPos.z);
	}
	if (fp != nullptr)
	{
		fprintf(fp, "RA3AudioManager: voices=%d/%d loops=%d ambient=%d\n",
			(int)m_activeVoices.size(), (int)m_maxVoicePoolSize, (int)m_trackedLoops.size(),
			(int)m_ambientStreams.size());
	}
}
#endif

//-------------------------------------------------------------------------------------------------
void RA3AudioManager::init()
{
	// Do NOT call AudioManager::init(): we deliberately do not load ZH's AudioSettings.ini,
	// SoundEffects.ini, Music.ini, Speech.ini, Voice.ini, or MiscAudio.ini, and do not
	// instantiate ZH's SoundManager or MusicManager (m_sound == nullptr, m_music == nullptr).
	if (!SageAudioSettings::get().isLoaded() && TheSageAssetManager != nullptr)
		SageAudioSettings::get().load(TheSageAssetManager);

	const SageAudioSettings &sas = SageAudioSettings::get();
	sas.populateEngineAudioSettings(*m_audioSettings);
	m_maxVoicePoolSize = sas.m_maxVoices > 0 ? sas.m_maxVoices : 36;
	m_maxStreamCount = (sas.m_maximumAmbientStreams > 0 ? sas.m_maximumAmbientStreams : 2) + 4;

	OptionPreferences prefs;
	auto prefOrDefault = [&](const char *key, Real defVal) -> Real
	{
		OptionPreferences::const_iterator it = prefs.find(key);
		if (it == prefs.end())
			return clamp01(defVal);
		return clamp01((Real)atof(it->second.str()) / 100.0f);
	};

	m_submixSystem[AVS_SOUNDFX] = prefOrDefault("SFXVolume", sas.m_defaultSoundVolume);
	if (prefs.find("SFXVolume") == prefs.end() && prefs.find("SFX3DVolume") != prefs.end())
		m_submixSystem[AVS_SOUNDFX] = prefOrDefault("SFX3DVolume", sas.m_defaultSoundVolume);
	m_submixSystem[AVS_VOICE] = prefOrDefault("VoiceVolume", sas.m_defaultVoiceVolume);
	m_submixSystem[AVS_MUSIC] = prefOrDefault("MusicVolume", sas.m_defaultMusicVolume);
	m_submixSystem[AVS_AMBIENT] = prefOrDefault("AmbientVolume", sas.m_defaultAmbientVolume);
	m_submixSystem[AVS_MOVIE] = prefOrDefault("MovieVolume", sas.m_defaultMovieVolume);
	m_submixSystem[AVS_NONE] = 1.0f;

	for (Int i = 0; i < AVS_COUNT; ++i)
		m_submixScript[i] = 1.0f;

	m_audioSettings->m_preferredSoundVolume = m_submixSystem[AVS_SOUNDFX];
	m_audioSettings->m_preferred3DSoundVolume = m_submixSystem[AVS_SOUNDFX];
	m_audioSettings->m_preferredSpeechVolume = m_submixSystem[AVS_VOICE];
	m_audioSettings->m_preferredMusicVolume = m_submixSystem[AVS_MUSIC];

	m_systemMusicVolume = m_submixSystem[AVS_MUSIC];
	m_systemSoundVolume = m_submixSystem[AVS_SOUNDFX];
	m_systemSound3DVolume = m_submixSystem[AVS_SOUNDFX];
	m_systemSpeechVolume = m_submixSystem[AVS_VOICE];

	m_scriptMusicVolume = 1.0f;
	m_scriptSoundVolume = 1.0f;
	m_scriptSound3DVolume = 1.0f;
	m_scriptSpeechVolume = 1.0f;

	m_musicVolume = m_systemMusicVolume;
	m_soundVolume = m_systemSoundVolume;
	m_sound3DVolume = m_systemSound3DVolume;
	m_speechVolume = m_systemSpeechVolume;
	m_zoomVolume = 1.0f;
	m_lastUpdateMs = GetTickCount();

	// Always wire MPEG frame decoding so EALayer3 assets decode cleanly even in headless tools.
	Sage::setMpegDecoder(&MilesEmu::decodeMp3);

	if (!m_headless)
	{
		openDevice();

		struct MusicBridge
		{
			static void *open() { return MilesEmu::musicOpen(); }
			static void queue(void *sink, Sage::PlayableSound &&sound, int tag)
			{
				MilesEmu::MusicSound s;
				s.data.swap(sound.data);
				s.prefix.assign(sound.prefix.begin(), sound.prefix.end());
				s.channels = sound.channels;
				s.sampleRate = sound.sampleRate;
				s.skip = sound.skip;
				s.frames = sound.frames;
				s.tag = tag;
				MilesEmu::musicQueue(static_cast<MilesEmu::MusicSink *>(sink), std::move(s));
			}
			static void clear(void *sink) { MilesEmu::musicClear(static_cast<MilesEmu::MusicSink *>(sink)); }
			static void state(void *sink, int *playing, int *waiting, unsigned *playedMs)
			{
				MilesEmu::musicState(static_cast<MilesEmu::MusicSink *>(sink), playing, waiting, playedMs);
			}
			static void volume(void *sink, float v) { MilesEmu::musicSetVolume(static_cast<MilesEmu::MusicSink *>(sink), v); }
			static void fade(void *sink, float v, unsigned ms)
			{
				MilesEmu::musicFade(static_cast<MilesEmu::MusicSink *>(sink), v, ms);
			}
			static void close(void *sink) { MilesEmu::musicClose(static_cast<MilesEmu::MusicSink *>(sink)); }
		};
		static const Sage::MusicOutput s_musicOutput = {
			&MusicBridge::open, &MusicBridge::queue, &MusicBridge::clear,
			&MusicBridge::state, &MusicBridge::volume, &MusicBridge::fade, &MusicBridge::close
		};
		if (m_deviceOpened)
			Sage::setMusicOutput(&s_musicOutput);
	}
}

//-------------------------------------------------------------------------------------------------
void RA3AudioManager::postProcessLoad()
{
}

//-------------------------------------------------------------------------------------------------
void RA3AudioManager::reset()
{
	stopAudio(AudioAffect_All);
	removeAllAudioRequests();
	m_queuedStarts.clear();
	m_trackedLoops.clear();
	m_ambientStreams.clear();
	m_adjustedVolumes.clear();
	removeLevelSpecificAudioEventInfos();
	clearTestCameraOverride();

	for (Int i = 0; i < AVS_COUNT; ++i)
		m_submixScript[i] = 1.0f;

	m_scriptMusicVolume = 1.0f;
	m_scriptSoundVolume = 1.0f;
	m_scriptSound3DVolume = 1.0f;
	m_scriptSpeechVolume = 1.0f;

	m_musicVolume = m_systemMusicVolume;
	m_soundVolume = m_systemSoundVolume;
	m_sound3DVolume = m_systemSound3DVolume;
	m_speechVolume = m_systemSpeechVolume;
	m_disallowSpeech = FALSE;
	m_ambientPaused = FALSE;

	m_culledOnAddCount = 0;
	m_culledInFlightCount = 0;
	m_shroudCulledCount = 0;
	m_loopWakeCount = 0;
	m_loopSleepCount = 0;
	m_animSoundPlayedCount = 0;
	m_animSoundCulledCount = 0;
}

//-------------------------------------------------------------------------------------------------
void RA3AudioManager::openDevice()
{
	if (m_headless || m_deviceOpened)
		return;
	if (TheGlobalData != nullptr && !TheGlobalData->m_audioOn)
	{
		setOn(FALSE, AudioAffect_All);
		return;
	}
	if (!MilesLoader::load())
	{
		setOn(FALSE, AudioAffect_All);
		return;
	}
	m_milesLoaded = TRUE;
	AIL_set_redist_directory("MSS\\");
	AIL_startup();

	// Initialize the x64 miniaudio/MilesEmu engine via AIL_quick_startup + AIL_quick_handles
	// (AIL_waveOutOpen is unbound on x64 and returns failure without initializing MilesEmu::g_engine).
	const Int started = AIL_quick_startup(
		m_audioSettings->m_useDigital,
		m_audioSettings->m_useMidi,
		m_audioSettings->m_outputRate,
		m_audioSettings->m_outputBits,
		m_audioSettings->m_outputChannels);
	AIL_quick_handles(&m_digitalHandle, nullptr, nullptr);
	if (!started || m_digitalHandle == nullptr)
	{
		m_digitalHandle = nullptr;
		AIL_shutdown();
		MilesLoader::unload();
		m_milesLoaded = FALSE;
		setOn(FALSE, AudioAffect_All);
		return;
	}

	AIL_set_file_callbacks(ra3StreamOpen, ra3StreamClose, ra3StreamSeek, ra3StreamRead);
	m_deviceOpened = TRUE;
	m_freeSamples.clear();
	// Allocate all pool voices as 2D HSAMPLE handles (MA_SOUND_FLAG_NO_SPATIALIZATION) so
	// RA3AudioManager directly controls retail linear attenuation, power-law gain, and
	// Panning-Microphone stereo pan without MilesEmu's 1/r positionalGain interfering.
	for (Int i = 0; i < m_maxVoicePoolSize; ++i)
	{
		HSAMPLE s = AIL_allocate_sample_handle(m_digitalHandle);
		if (s != nullptr)
		{
			AIL_init_sample(s);
			m_freeSamples.push_back(s);
		}
	}
}

//-------------------------------------------------------------------------------------------------
void RA3AudioManager::closeDevice()
{
	m_closingDevice = TRUE;
	while (!m_activeVoices.empty())
		stopAndReleaseVoice(m_activeVoices.size() - 1, FALSE);
	m_closingDevice = FALSE;

	for (size_t i = 0; i < m_freeSamples.size(); ++i)
	{
		if (m_freeSamples[i] != nullptr)
			AIL_release_sample_handle(m_freeSamples[i]);
	}
	m_freeSamples.clear();

	m_digitalHandle = nullptr;
	m_deviceOpened = FALSE;
	if (m_milesLoaded)
	{
		AIL_shutdown();
		MilesLoader::unload();
		m_milesLoaded = FALSE;
	}
}

//-------------------------------------------------------------------------------------------------
void AILCALLBACK RA3AudioManager::onMilesSampleCompleted(HSAMPLE sample)
{
	if (s_activeRA3Audio == nullptr || sample == nullptr)
		return;
	CriticalSectionClass::LockClass lock(s_activeRA3Audio->m_completedCS);
	CompletedHandle ch;
	ch.m_handle = reinterpret_cast<uintptr_t>(sample);
	ch.m_isStream = FALSE;
	s_activeRA3Audio->m_completedHandles.push_back(ch);
}

//-------------------------------------------------------------------------------------------------
void AILCALLBACK RA3AudioManager::onMilesStreamCompleted(HSTREAM stream)
{
	if (s_activeRA3Audio == nullptr || stream == nullptr)
		return;
	CriticalSectionClass::LockClass lock(s_activeRA3Audio->m_completedCS);
	CompletedHandle ch;
	ch.m_handle = reinterpret_cast<uintptr_t>(stream);
	ch.m_isStream = TRUE;
	s_activeRA3Audio->m_completedHandles.push_back(ch);
}

//-------------------------------------------------------------------------------------------------
void RA3AudioManager::notifyOfAudioCompletion(uintptr_t audioCompleted, UnsignedInt flags)
{
	CriticalSectionClass::LockClass lock(m_completedCS);
	CompletedHandle ch;
	ch.m_handle = audioCompleted;
	ch.m_isStream = (flags != 0) ? TRUE : FALSE;
	m_completedHandles.push_back(ch);
}

//-------------------------------------------------------------------------------------------------
// 0x518C30 SageAudioManager::update
void RA3AudioManager::update()
{
	const UnsignedInt nowMs = GetTickCount();
	Real dtMs = MSEC_PER_LOGICFRAME_REAL;
	if (!m_headless && m_lastUpdateMs != 0)
	{
		const UnsignedInt rawDelta = nowMs - m_lastUpdateMs;
		if (rawDelta > 0 && rawDelta < 250)
			dtMs = static_cast<Real>(rawDelta);
		else if (rawDelta >= 250)
			dtMs = 250.0f;
	}
	m_lastUpdateMs = nowMs;
	const Real dtSec = dtMs * 0.001f;

	// 1. Update dual microphones (Volume Mic & Panning Mic), 3D zoom boost, and screen footprint zoom fade.
	updateMicrophonesAndZoom();

	// 2. Process stop/pause requests queued through AudioManager::m_audioRequests.
	processRequestList();

	// 3. Process hardware EOS completions from MilesEmu worker callbacks.
	processCompletedCallbacks();

	// 4. Advance delayed audio starts (InitialDelay / Delay).
	updateQueuedStarts(dtMs);

	// 5. Update active voices (0x50FAD0 -> 0x50CD50 max-range cull, 0x50EE40 gate/gain, 0x4FF660 pan, 0x4FF440 LPF).
	updateActiveVoices(dtSec, dtMs);

	// 6. Sleep/wake tracked permanent 3D loops across range and shroud transitions (0x513320).
	updateTrackedLoops();

	// 7. Evaluate and play Top-N (High LOD: 2) AmbientStreams with +10% hysteresis (0x515F10).
	updateAmbientStreams();

	m_volumeHasChanged = FALSE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3AudioManager::synthesizeHeadlessCamera(Coord3D &outCamPos, Coord3D &outLookAt, Coord3D outCorners[4]) const
{
	if (TheTacticalView == nullptr)
		return FALSE;

	outLookAt = TheTacticalView->getPosition();
	if (outLookAt.z == 0.0f && TheTerrainLogic != nullptr)
		outLookAt.z = TheTerrainLogic->getGroundHeight(outLookAt.x, outLookAt.y);

	const Real zoom = TheTacticalView->getZoom() > 0.01f ? TheTacticalView->getZoom() : 1.0f;
	const Real angle = TheTacticalView->getAngle();
	const Real defaultPitchDeg = (TheGlobalData != nullptr && TheGlobalData->m_cameraPitch > 1.0f)
		? TheGlobalData->m_cameraPitch
		: (SageCameraSettings::get().isLoaded() && SageCameraSettings::get().m_pitchAngle > 1.0f
			? SageCameraSettings::get().m_pitchAngle
			: 52.5f);
	const Real defaultPitch = DEG_TO_RADF(defaultPitchDeg);
	const Real pitch = TheTacticalView->getPitch() > 0.01f ? TheTacticalView->getPitch() : defaultPitch;
	const Real maxCamHeight = (TheGlobalData != nullptr && TheGlobalData->m_maxCameraHeight > 1.0f)
		? TheGlobalData->m_maxCameraHeight
		: 300.0f;

	Vector3 sourcePos(0.0f, 0.0f, maxCamHeight);
	const Real tanDefPitch = tanf(defaultPitch);
	sourcePos.Y = -(sourcePos.Z / (fabsf(tanDefPitch) > 1.0e-4f ? tanDefPitch : 1.0f));
	sourcePos.X = 0.0f;
	sourcePos *= zoom;

	const Real heightScale = (fabsf(sourcePos.Z) > 1.0e-4f) ? (1.0f - (outLookAt.z / sourcePos.Z)) : 1.0f;
	const Matrix3D pitchTransform(Vector3(-1.0f, 0.0f, 0.0f), pitch - defaultPitch);
	const Matrix3D angleTransform(Vector3(0.0f, 0.0f, 1.0f), angle);
	pitchTransform.mulVector3(sourcePos);
	angleTransform.mulVector3(sourcePos);
	sourcePos *= heightScale;

	outCamPos.x = outLookAt.x + sourcePos.X;
	outCamPos.y = outLookAt.y + sourcePos.Y;
	outCamPos.z = outLookAt.z + sourcePos.Z;

	// Synthesize the 4 ground-plane (z = outLookAt.z) frustum corners using RA3View's 50 deg FOV (4:3 default).
	Vector3 fwd(outLookAt.x - outCamPos.x, outLookAt.y - outCamPos.y, outLookAt.z - outCamPos.z);
	const Real fwdLen = fwd.Length();
	if (fwdLen <= 1.0e-4f)
		return FALSE;
	fwd /= fwdLen;

	Vector3 worldUp(0.0f, 0.0f, 1.0f);
	Vector3 right;
	Vector3::Cross_Product(fwd, worldUp, &right);
	Real rightLen = right.Length();
	if (rightLen <= 1.0e-4f)
	{
		right.Set(1.0f, 0.0f, 0.0f);
		rightLen = 1.0f;
	}
	right /= rightLen;
	Vector3 up;
	Vector3::Cross_Product(right, fwd, &up);

	const Int vw = TheTacticalView->getWidth() > 0 ? TheTacticalView->getWidth() : 1024;
	const Int vh = TheTacticalView->getHeight() > 0 ? TheTacticalView->getHeight() : 768;
	const Real aspect = static_cast<Real>(vw) / static_cast<Real>(vh);
	const Bool wide = (vh * 4 < vw * 3);
	const Real fovAcross = 0.87266463f * (wide ? 1.33f : 1.0f);
	const Real tanHalfH = tanf(fovAcross * 0.5f);
	const Real tanHalfV = tanHalfH / (aspect > 0.1f ? aspect : 1.3333334f);

	// Clockwise order matching View::getScreenCornerWorldPointsAtZ: TopLeft, TopRight, BottomRight, BottomLeft.
	const Real sx[4] = { -1.0f, +1.0f, +1.0f, -1.0f };
	const Real sy[4] = { +1.0f, +1.0f, -1.0f, -1.0f };
	for (Int i = 0; i < 4; ++i)
	{
		const Vector3 rayDir = fwd + right * (sx[i] * tanHalfH) + up * (sy[i] * tanHalfV);
		if (rayDir.Z >= -1.0e-4f)
			return FALSE;
		const Real t = (outLookAt.z - outCamPos.z) / rayDir.Z;
		if (t <= 0.0f)
			return FALSE;
		outCorners[i].x = outCamPos.x + rayDir.X * t;
		outCorners[i].y = outCamPos.y + rayDir.Y * t;
		outCorners[i].z = outLookAt.z;
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
// 0x500E10 Audio_calcMicrophones + 0x4FE480 Audio_calcZoomVolume
void RA3AudioManager::updateMicrophonesAndZoom()
{
	const SageAudioSettings &sas = SageAudioSettings::get();
	const Bool inGame = (TheGameLogic != nullptr && TheGameLogic->isInGame());
	const SageMicrophoneSettings &mic = sas.micSettings(
		inGame ? SageAudioSettings::MIC_TACTICAL : SageAudioSettings::MIC_SHELL);

	Coord3D camPos = m_cameraPos;
	Coord3D lookAtPos = m_lookAtPos;
	Bool hasLookAt = FALSE;
	m_hasGroundPolygon = FALSE;

	if (m_hasTestCameraOverride)
	{
		camPos = m_testCameraPos;
		lookAtPos = m_testLookAtPos;
		hasLookAt = TRUE;
		if (m_testHasGroundCorners)
		{
			for (Int i = 0; i < 4; ++i)
				m_groundCorners[i] = m_testGroundCorners[i];
			m_hasGroundPolygon = TRUE;
		}
	}
	else if (TheTacticalView != nullptr)
	{
		if (!m_headless)
		{
			lookAtPos = TheTacticalView->getPosition();
			camPos = TheTacticalView->get3DCameraPosition();
			hasLookAt = TRUE;
			if (TheTacticalView->getScreenCornerWorldPointsAtZ(
					&m_groundCorners[0], &m_groundCorners[1], &m_groundCorners[2], &m_groundCorners[3], lookAtPos.z)
				== PlaneClass::INSIDE_SEGMENT)
			{
				m_hasGroundPolygon = TRUE;
			}
		}
		else
		{
			if (synthesizeHeadlessCamera(camPos, lookAtPos, m_groundCorners))
			{
				hasLookAt = TRUE;
				m_hasGroundPolygon = TRUE;
			}
			else
			{
				lookAtPos = TheTacticalView->getPosition();
				camPos = lookAtPos;
				camPos.z += 300.0f;
				hasLookAt = TRUE;
			}
		}
	}

	m_cameraPos = camPos;
	m_lookAtPos = lookAtPos;

	if (hasLookAt)
	{
		// 0x500E10 lines 250-308: ray fraction t from camPos toward lookAtPos clamped to [minDist, maxDist].
		const Real dx = camPos.x - lookAtPos.x;
		const Real dy = camPos.y - lookAtPos.y;
		const Real dz = camPos.z - lookAtPos.z;
		const Real lenSq = dx * dx + dy * dy + dz * dz;
		const Real pref = mic.m_preferredFractionCameraToGround;
		const Real prefSqLenSq = (pref * pref) * lenSq;
		const Real minDist = mic.m_minDistToCamera;
		const Real maxDist = mic.m_maxDistToCamera;
		const Real minDistSq = minDist * minDist;
		const Real maxDistSq = maxDist * maxDist;

		Real t = 0.0f;
		if (lenSq > 1.0e-6f)
		{
			if (prefSqLenSq >= maxDistSq)
				t = maxDist / sqrtf(lenSq);
			else if (minDistSq >= lenSq)
				t = 1.0f;
			else if (minDistSq < prefSqLenSq)
				t = pref;
			else
				t = minDist / sqrtf(lenSq);
		}

		const Coord3D rayPt = {
			camPos.x - t * dx,
			camPos.y - t * dy,
			camPos.z - t * dz
		};

		m_volumeMicPos.x = rayPt.x + mic.m_volumeMicPullTowardsLookAt * (lookAtPos.x - rayPt.x);
		m_volumeMicPos.y = rayPt.y + mic.m_volumeMicPullTowardsLookAt * (lookAtPos.y - rayPt.y);
		m_volumeMicPos.z = rayPt.z;

		m_panningMicPos.x = rayPt.x + mic.m_panningMicPullTowardsLookAt * (lookAtPos.x - rayPt.x);
		m_panningMicPos.y = rayPt.y + mic.m_panningMicPullTowardsLookAt * (lookAtPos.y - rayPt.y);
		m_panningMicPos.z = rayPt.z;

		if (dx != 0.0f || dy != 0.0f)
			m_panningMicFacingRad = atan2f(-dy, -dx);
	}
	else
	{
		m_volumeMicPos = camPos;
		m_panningMicPos = camPos;
	}

	// 0x4FCBB0: getListenerPosition() returns Volume Microphone position.
	m_listenerPosition = m_volumeMicPos;
	m_listenerOrientation.set(cosf(m_panningMicFacingRad), sinf(m_panningMicFacingRad), 0.0f);

	// 0x4FE480: 3D zoom volume multiplier from ||camPos - volMicPos|| against [ZoomMinDistance, ZoomMaxDistance].
	const Real boost = mic.m_zoomSoundVolumePercentageAmount;
	const Real zMin = mic.m_zoomMinDistance;
	const Real zMax = mic.m_zoomMaxDistance;
	Real newZoomVol = 1.0f;
	if (boost > 0.0f)
	{
		const Real camToMicSq = dist3DSq(camPos, m_volumeMicPos);
		if (camToMicSq < zMin * zMin)
		{
			newZoomVol = 1.0f;
		}
		else if (camToMicSq >= zMax * zMax || zMax <= zMin)
		{
			newZoomVol = 1.0f - boost;
		}
		else
		{
			const Real d = sqrtf(camToMicSq);
			newZoomVol = 1.0f - ((d - zMin) / (zMax - zMin)) * boost;
		}
	}
	if (m_zoomVolume != newZoomVol)
	{
		m_zoomVolume = newZoomVol;
		m_volumeHasChanged = TRUE;
	}

	// 0x500E10 lines 313-326: Zoomed-in screen footprint fade factor (dword_CAD538).
	// Retail quirk reproduced faithfully (CLAUDE.local.md Rule 10):
	// 0x500E10 compares minEdgeSq < fullEdge * zeroEdge (135 * 260 = 35100) rather than zeroEdge * zeroEdge.
	m_zoomFade = 0.0f;
	m_minGroundEdgeLength = 0.0f;
	if (m_hasGroundPolygon)
	{
		Real minEdgeSq = 1.0e30f;
		for (Int i = 0; i < 4; ++i)
		{
			const Coord3D &a = m_groundCorners[i];
			const Coord3D &b = m_groundCorners[(i + 1) & 3];
			const Real eSq = dist2DSq(a.x, a.y, b.x, b.y);
			if (eSq < minEdgeSq)
				minEdgeSq = eSq;
		}
		m_minGroundEdgeLength = minEdgeSq < 1.0e29f ? sqrtf(minEdgeSq) : 0.0f;

		const Real fullEdge = mic.m_zoomFadeFullEffectEdgeLength;
		const Real zeroEdge = mic.m_zoomFadeZeroEffectEdgeLength;
		if (zeroEdge > fullEdge && fullEdge > 0.0f && minEdgeSq < fullEdge * zeroEdge)
		{
			if (minEdgeSq <= fullEdge * fullEdge)
				m_zoomFade = 1.0f;
			else
				m_zoomFade = (zeroEdge - sqrtf(minEdgeSq)) / (zeroEdge - fullEdge);
		}
	}
}

//-------------------------------------------------------------------------------------------------
// 0x5B1660 Poly_acceptOrEmpty: returns TRUE if ground polygon is absent or 2D point lies inside it.
Bool RA3AudioManager::isPointInsideGroundViewPolygon(const Coord3D &pos) const
{
	if (!m_hasGroundPolygon)
		return TRUE;

	Bool hasPos = FALSE;
	Bool hasNeg = FALSE;
	for (Int i = 0; i < 4; ++i)
	{
		const Coord3D &a = m_groundCorners[i];
		const Coord3D &b = m_groundCorners[(i + 1) & 3];
		const Real cross = (b.x - a.x) * (pos.y - a.y) - (b.y - a.y) * (pos.x - a.x);
		if (cross > 1.0e-3f)
			hasPos = TRUE;
		else if (cross < -1.0e-3f)
			hasNeg = TRUE;
		if (hasPos && hasNeg)
			return FALSE;
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
// 0x5B1380 Point_Math_5B1380: minimum 2D squared distance from pos to the 4 edges of ground polygon.
Real RA3AudioManager::distanceSqToGroundViewPolygon(const Coord3D &pos) const
{
	if (!m_hasGroundPolygon)
		return 0.0f;
	Real bestSq = 1.0e30f;
	for (Int i = 0; i < 4; ++i)
	{
		const Coord3D &a = m_groundCorners[i];
		const Coord3D &b = m_groundCorners[(i + 1) & 3];
		const Real dSq = pointToSegment2DSq(pos.x, pos.y, a.x, a.y, b.x, b.y);
		if (dSq < bestSq)
			bestSq = dSq;
	}
	return bestSq;
}

//-------------------------------------------------------------------------------------------------
// 0x5B3A10 Point_resolve56
Bool RA3AudioManager::resolveEventPosition(DynamicAudioEventRTS *event, Coord3D &outPos) const
{
	if (event == nullptr)
	{
		outPos.zero();
		return FALSE;
	}
	const Coord3D *p = event->getCurrentPosition();
	if (p == nullptr)
	{
		outPos.zero();
		return FALSE;
	}
	outPos = *p;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
// 0x5B3B20 Apt_helper_5B3B20
Bool RA3AudioManager::isEventOwnerDead(const DynamicAudioEventRTS *event) const
{
	if (event == nullptr)
		return TRUE;
	DynamicAudioEventRTS *ev = const_cast<DynamicAudioEventRTS *>(event);
	switch (ev->getOwnerType())
	{
	case OT_Dead:
		return TRUE;
	case OT_Drawable:
	{
		const DrawableID did = ev->getDrawableID();
		if (did == INVALID_DRAWABLE_ID || TheGameClient == nullptr)
			return TRUE;
		return TheGameClient->findDrawableByID(did) == nullptr;
	}
	case OT_Object:
	{
		const ObjectID oid = ev->getObjectID();
		if (oid == INVALID_ID || TheGameLogic == nullptr)
			return TRUE;
		const Object *obj = TheGameLogic->findObjectByID(oid);
		return obj == nullptr || obj->isDestroyed();
	}
	default:
		return FALSE;
	}
}

//-------------------------------------------------------------------------------------------------
// 0x5B37F0 & 0x5B3920 owner mute checks: hidden Drawable (!(draw+317 & 0x10)) or Object status 56 INAUDIBLE (obj+135 & 1).
Bool RA3AudioManager::isEventOwnerMuted(const DynamicAudioEventRTS *event) const
{
	if (event == nullptr)
		return TRUE;
	DynamicAudioEventRTS *ev = const_cast<DynamicAudioEventRTS *>(event);
	if (ev->getOwnerType() == OT_Drawable && TheGameClient != nullptr)
	{
		const Drawable *d = TheGameClient->findDrawableByID(ev->getDrawableID());
		if (d != nullptr && d->isDrawableEffectivelyHidden())
			return TRUE;
	}
	else if (ev->getOwnerType() == OT_Object && TheGameLogic != nullptr)
	{
		const Object *o = TheGameLogic->findObjectByID(ev->getObjectID());
		if (o != nullptr && RA3WeaponStatuses::has(o, "INAUDIBLE"))
			return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
// 0x5B37F0 Rec_Free_5B37F0
Real RA3AudioManager::calcEffectiveBaseVolume(const DynamicAudioEventRTS *event) const
{
	if (event == nullptr || isEventOwnerMuted(event))
		return 0.0f;
	return event->getVolume() * event->getVolumeShift();
}

//-------------------------------------------------------------------------------------------------
// 0x5B3920 Point_Free_5B3920
Real RA3AudioManager::calcEffectiveMinVolume(const DynamicAudioEventRTS *event) const
{
	if (event == nullptr || isEventOwnerMuted(event))
		return 0.0f;
	const AudioEventInfo *info = event->getAudioEventInfo();
	const Real minVol = info != nullptr ? info->m_minVolume : 0.0f;
	return minVol * event->getVolumeShift();
}

//-------------------------------------------------------------------------------------------------
// 0x4FF920 Audio_isShrouded
Bool RA3AudioManager::isEventShrouded(const DynamicAudioEventRTS *event, const Coord3D &pos) const
{
	if (event == nullptr || TheGameLogic == nullptr || !TheGameLogic->isInGame() || ThePartitionManager == nullptr)
		return FALSE;
	const AudioEventInfo *info = event->getAudioEventInfo();
	if (info == nullptr || !BitIsSet(info->m_type, ST_SHROUDED))
		return FALSE;
	const Int playerIdx = getObservedOrLocalPlayerIndex();
	if (playerIdx < 0)
		return FALSE;
	return ThePartitionManager->getShroudStatusForPlayer(playerIdx, &pos) != CELLSHROUD_CLEAR;
}

//-------------------------------------------------------------------------------------------------
// 0x4FEB30 Audio_calcDistanceAttenuation: linear falloff between [effectiveMinRange, effectiveMaxRange].
Real RA3AudioManager::calcLinearDistanceFactor(const DynamicAudioEventRTS *event, const Coord3D &pos) const
{
	if (event == nullptr)
		return 0.0f;
	const Real rMin = event->getEffectiveMinDistance();
	const Real rMax = event->getEffectiveMaxDistance();
	const Real dSq = dist3DSq(m_volumeMicPos, pos);
	if (dSq >= rMax * rMax)
		return 0.0f;
	if (dSq <= rMin * rMin || rMax <= rMin)
		return 1.0f;
	const Real d = sqrtf(dSq);
	return (rMax - d) / (rMax - rMin);
}

//-------------------------------------------------------------------------------------------------
// 0x5B4260 AudioEventRTS_calcPerceptualVolume
Real RA3AudioManager::calcPerceptualVolume(DynamicAudioEventRTS *event, const Coord3D *knownPos, Real *outDistFactor) const
{
	if (event == nullptr)
	{
		if (outDistFactor != nullptr)
			*outDistFactor = 0.0f;
		return 0.0f;
	}
	const AudioEventInfo *info = event->getAudioEventInfo();
	const Real baseVol = calcEffectiveBaseVolume(event);
	const Real baseMinVol = calcEffectiveMinVolume(event);

	if (!event->isPositionalAudio())
	{
		if (outDistFactor != nullptr)
			*outDistFactor = 1.0f;
		return baseVol > baseMinVol ? baseVol : baseMinVol;
	}

	Coord3D pos;
	if (knownPos != nullptr)
		pos = *knownPos;
	else if (!resolveEventPosition(event, pos))
	{
		if (outDistFactor != nullptr)
			*outDistFactor = 0.0f;
		return baseMinVol;
	}

	const Real distFactor = calcLinearDistanceFactor(event, pos);
	if (outDistFactor != nullptr)
		*outDistFactor = distFactor;

	Real vol = baseVol * distFactor;
	Real minVol = baseMinVol;

	// Zoomed-in offscreen attenuation on both Volume and MinVolume (0x5B4260 lines 1697-1725).
	if (m_zoomFade > 0.0f && info != nullptr)
	{
		const Real offVolPct = info->m_zoomedInOffscreenVolumePercent;
		const Real offMinPct = info->m_zoomedInOffscreenMinVolumePercent;
		if (((vol > 0.0f && offVolPct != 1.0f) || (minVol > 0.0f && offMinPct != 1.0f))
			&& !isPointInsideGroundViewPolygon(pos))
		{
			const SageMicrophoneSettings &mic = SageAudioSettings::get().micSettings(SageAudioSettings::MIC_TACTICAL);
			const Real maxEffectDist = mic.m_zoomFadeDistanceForMaxEffect;
			Real fEdge = 1.0f;
			if (maxEffectDist > 0.0f)
			{
				const Real edgeDistSq = distanceSqToGroundViewPolygon(pos);
				if (edgeDistSq < maxEffectDist * maxEffectDist)
					fEdge = sqrtf(edgeDistSq) / maxEffectDist;
			}
			const Real fade = fEdge * m_zoomFade;
			vol *= 1.0f - (1.0f - offVolPct) * fade;
			minVol *= 1.0f - (1.0f - offMinPct) * fade;
		}
	}

	return vol > minVol ? vol : minVol;
}

//-------------------------------------------------------------------------------------------------
// 0x004FE2F0 Apt_Process_4FE2F0: per-slider ducking multiplier from active voices' VolumeSliderMultiplier
// entries (0x00509880 on start, 0x00507A20 on stop, 0x005078B0 on stopAudio) and active movie soundtracks'
// AudioSettings.VolumeSliderMultiplierForMovie entries (0x004FE840 / 0x004FE8B0 dword_CDAEC0 > 0).
Real RA3AudioManager::getSubmixDuckMultiplier(AudioVolumeSlider slider) const
{
	if (!RA3AudioEngine::duckingOn() || slider < 0 || slider >= AVS_NONE)
		return 1.0f;

	Real duck = 1.0f;
	const Int targetSlider = static_cast<Int>(slider);
	for (size_t i = 0; i < m_activeVoices.size(); ++i)
	{
		const ActiveVoice &v = m_activeVoices[i];
		if (v.m_event == nullptr)
			continue;
		const AudioEventInfo *vInfo = v.m_event->getAudioEventInfo();
		if (vInfo == nullptr)
			continue;
		for (size_t mi = 0; mi < vInfo->m_volumeSliderMultipliers.size(); ++mi)
		{
			const AudioVolumeSliderMultiplierEntry &entry = vInfo->m_volumeSliderMultipliers[mi];
			if (entry.m_slider == targetSlider)
				duck *= entry.m_multiplier;
		}
	}

	if (m_activeMovieCount > 0)
	{
		const std::vector<AudioVolumeSliderMultiplierEntry> &movieMults =
			SageAudioSettings::get().m_volumeSliderMultipliersForMovie;
		for (size_t mi = 0; mi < movieMults.size(); ++mi)
		{
			const AudioVolumeSliderMultiplierEntry &entry = movieMults[mi];
			if (entry.m_slider == targetSlider)
				duck *= entry.m_multiplier;
		}
	}

	return clamp01(duck);
}

//-------------------------------------------------------------------------------------------------
// 0x004FE840 Apt_Process_4FE840: increment active movie-with-audio count (dword_CDAEC0).
void RA3AudioManager::notifyMovieAudioStarted()
{
	++m_activeMovieCount;
	if (RA3AudioEngine::duckingOn() && m_activeMovieCount == 1)
		refreshActiveVoiceSubmixGains();
}

//-------------------------------------------------------------------------------------------------
// 0x004FE8B0 Apt_Process_4FE8B0: decrement active movie-with-audio count (dword_CDAEC0).
void RA3AudioManager::notifyMovieAudioStopped()
{
	if (m_activeMovieCount > 0)
	{
		--m_activeMovieCount;
		if (RA3AudioEngine::duckingOn() && m_activeMovieCount == 0)
			refreshActiveVoiceSubmixGains();
	}
}

//-------------------------------------------------------------------------------------------------
// 0x503980 + 0x4FE180 + 0x5B1140 submix slider, 2D/3D global multiplier, 3D zoom boost, ducking/exemption, and script fade.
Real RA3AudioManager::calcSubmixMultiplier(const AudioEventInfo *info, Bool isPositional, const AsciiString &eventName) const
{
	if (m_muteReasonBits != 0)
		return 0.0f;

	const SageAudioSettings &sas = SageAudioSettings::get();
	if (!RA3AudioEngine::duckingOn())
	{
		Int slider = AVS_SOUNDFX;
		if (info != nullptr)
		{
			if (info->m_submixSlider >= 0 && info->m_submixSlider < AVS_COUNT)
				slider = info->m_submixSlider;
			else if (info->m_soundType == AT_Music)
				slider = AVS_MUSIC;
			else if (info->m_isAmbientStream)
				slider = AVS_AMBIENT;
			else if (info->m_soundType == AT_Streaming || BitIsSet(info->m_type, ST_VOICE))
				slider = AVS_VOICE;
		}

		Real mult = getSubmixVolume(static_cast<AudioVolumeSlider>(slider));
		if (info != nullptr)
		{
			for (size_t i = 0; i < info->m_volumeSliderMultipliers.size(); ++i)
			{
				const AudioVolumeSliderMultiplierEntry &m = info->m_volumeSliderMultipliers[i];
				if (m.m_slider >= 0 && m.m_slider < AVS_COUNT)
				{
					const Real sv = getSubmixVolume(static_cast<AudioVolumeSlider>(m.m_slider));
					mult *= clamp01(sv * m.m_multiplier);
				}
			}
		}

		if (isPositional || (info != nullptr && info->m_isAmbientStream))
			mult *= sas.m_volumeMultiplierFor3DSounds * m_zoomVolume;
		else
			mult *= sas.m_volumeMultiplierFor2DSounds;

		if (TheAudioLevel != nullptr && !eventName.isEmpty())
			mult *= clamp01(TheAudioLevel(eventName));

		return clamp01(mult);
	}

	// 0x005B1140 Point_Accessor_5B1140: explicit SubmixSlider -> ST_VOICE (1) -> Music (2) / Dialog (1) / Ambient (3) / SoundFX (0).
	Int slider = AVS_SOUNDFX;
	if (info != nullptr)
	{
		if (info->m_submixSlider >= 0 && info->m_submixSlider < AVS_COUNT)
			slider = info->m_submixSlider;
		else if (BitIsSet(info->m_type, ST_VOICE))
			slider = AVS_VOICE;
		else if (info->m_soundType == AT_Music)
			slider = AVS_MUSIC;
		else if (info->m_isAmbientStream)
			slider = AVS_AMBIENT;
		else if (info->m_soundType == AT_Streaming)
			slider = AVS_VOICE;
	}

	// 0x004FE180 audio_Math: slider == AVS_NONE (5) sets all 4 submix entries v8[0..3] = 1.0f,
	// bypassing slider volume, 2D/3D global multiplier, zoom boost, ducking, and script fade.
	if (slider == AVS_NONE)
		return 1.0f;

	Real mult = getSubmixVolume(static_cast<AudioVolumeSlider>(slider));
	if (isPositional || (info != nullptr && info->m_isAmbientStream))
		mult *= sas.m_volumeMultiplierFor3DSounds * m_zoomVolume;
	else
		mult *= sas.m_volumeMultiplierFor2DSounds;

	// 0x00503980 AptRenderItem_Op_503980: if (v7[60] == v7[61]) v5 |= 2u.
	// Only sounds with empty m_volumeSliderMultipliers receive duckMultiplier[slider];
	// sounds with any VolumeSliderMultiplier entry (including Slider="NONE" Multiplier="1.0") are exempt.
	if (info == nullptr || info->m_volumeSliderMultipliers.empty())
		mult *= getSubmixDuckMultiplier(static_cast<AudioVolumeSlider>(slider));

	if (TheAudioLevel != nullptr && !eventName.isEmpty())
		mult *= clamp01(TheAudioLevel(eventName));

	return clamp01(mult);
}

//-------------------------------------------------------------------------------------------------
// 0x4FF660 Audio_updatePanning: stereo pan in [0.0, 1.0] (0.5 = center, > 0.5 = right, < 0.5 = left)
// computed from the Panning Microphone position, PanRadiusScaleValue (900), and PanSize (0.75).
Real RA3AudioManager::calcStereoPan(const Coord3D &pos) const
{
	const SageAudioSettings &sas = SageAudioSettings::get();
	const Real radiusScale = sas.m_panRadiusScaleValue > 1.0e-4f ? sas.m_panRadiusScaleValue : 1.0f;
	const Real panSize = clamp01(sas.m_panSize);

	const Real dx = pos.x - m_panningMicPos.x;
	const Real dy = pos.y - m_panningMicPos.y;
	const Real dz = pos.z - m_panningMicPos.z;
	const Real dist3D = sqrtf(dx * dx + dy * dy + dz * dz);
	if (dist3D <= 1.0e-4f || (fabsf(dx) <= 1.0e-5f && fabsf(dy) <= 1.0e-5f))
		return 0.5f;

	const Real normRadius = std::min(1.0f, dist3D / radiusScale);
	const Real angleToSound = atan2f(dy, dx);
	// Retail 0x4FF660: angleDelta = panMicFacingRad - atan2(dy, dx); positive = right of camera look ray.
	const Real angleDelta = m_panningMicFacingRad - angleToSound;
	const Real panOffset = 0.5f * panSize * normRadius * sinf(angleDelta);
	return clamp01(0.5f + panOffset);
}

//-------------------------------------------------------------------------------------------------
// 0x4FF440 Audio_calcLowPassCutoffHz: retail low-pass filter cutoff frequency calculation.
Real RA3AudioManager::calcLowPassCutoffHz(const AudioEventInfo *info, const Coord3D &pos, Real distFactor) const
{
	const SageAudioSettings &sas = SageAudioSettings::get();
	Real factor = 1.0f;
	if (info != nullptr && info->m_lowPassFreq > 0.0f)
		factor = 1.0f - (1.0f - distFactor) * (1.0f - info->m_lowPassFreq);

	if (!sas.m_suppressOcclusion && m_zoomFade > 0.0f && info != nullptr)
	{
		const Real offOcc = info->m_zoomedInOffscreenOcclusionPercent;
		if (offOcc > 0.0f && !isPointInsideGroundViewPolygon(pos))
		{
			const SageMicrophoneSettings &mic = sas.micSettings(SageAudioSettings::MIC_TACTICAL);
			const Real maxEffectDist = mic.m_zoomFadeDistanceForMaxEffect;
			Real fEdge = 1.0f;
			if (maxEffectDist > 0.0f)
			{
				const Real edgeDistSq = distanceSqToGroundViewPolygon(pos);
				if (edgeDistSq < maxEffectDist * maxEffectDist)
					fEdge = sqrtf(edgeDistSq) / maxEffectDist;
			}
			Real occ = offOcc * fEdge * m_zoomFade;
			if (occ < sas.m_minOcclusion)
				occ = sas.m_minOcclusion;
			factor *= (1.0f - clamp01(occ));
		}
	}

	if (factor >= 0.9999f)
		return 96000.0f;
	const Real rate = static_cast<Real>(sas.m_outputBitRate > 0 ? sas.m_outputBitRate : 44100);
	return std::max(20.0f, rate * factor * 0.5f);
}

//-------------------------------------------------------------------------------------------------
// 0x508550 Audio_checkLimitAndInterrupt
Bool RA3AudioManager::checkLimitAndInterrupt(AudioEventRTS *event, AudioHandle *outKillHandle) const
{
	if (outKillHandle != nullptr)
		*outKillHandle = 0;
	if (event == nullptr)
		return FALSE;
	const AudioEventInfo *info = event->getAudioEventInfo();
	if (info == nullptr)
		return TRUE;

	const Bool canInterrupt = BitIsSet(info->m_control, AC_INTERRUPT);
	const UnsignedInt nowMs = GetTickCount();

	// 1. Per-event Limit check.
	if (info->m_limit > 0)
	{
		Int sameCount = 0;
		AudioHandle interruptCandidate = 0;
		UnsignedInt oldestStartMs = 0xFFFFFFFFu;
		Real candidateVol = 1.0e9f;

		for (size_t i = 0; i < m_activeVoices.size(); ++i)
		{
			const ActiveVoice &v = m_activeVoices[i];
			if (v.m_fadingOutToStop || v.m_event == nullptr)
				continue;
			if (v.m_event->getEventName() == event->getEventName())
			{
				++sameCount;
				const Bool pastNonInterruptible = (v.m_nonInterruptibleMs <= 0.0f)
					|| (static_cast<Real>(nowMs - v.m_startTimeMs) >= v.m_nonInterruptibleMs);
				if (canInterrupt && pastNonInterruptible)
				{
					if (BitIsSet(info->m_control, AC_SMART_LIMITING))
					{
						if (v.m_lastPerceptualVolume < candidateVol)
						{
							candidateVol = v.m_lastPerceptualVolume;
							interruptCandidate = v.m_handle;
						}
					}
					else if (v.m_startTimeMs <= oldestStartMs)
					{
						oldestStartMs = v.m_startTimeMs;
						interruptCandidate = v.m_handle;
					}
				}
			}
		}

		if (sameCount >= info->m_limit)
		{
			if (!canInterrupt || interruptCandidate == 0)
				return FALSE;
			if (BitIsSet(info->m_control, AC_SMART_LIMITING))
			{
				RefCountPtr<DynamicAudioEventRTS> tmp;
				tmp.Assign_No_Add_Ref(newInstance(DynamicAudioEventRTS)(*event));
				const Real newVol = calcPerceptualVolume(tmp.Peek());
				if (newVol <= candidateVol)
					return FALSE;
			}
			if (outKillHandle != nullptr)
				*outKillHandle = interruptCandidate;
		}
	}

	// 2. LimitGroup checks (AudioLimitGroupEntry).
	for (size_t gi = 0; gi < info->m_limitGroups.size(); ++gi)
	{
		const AudioLimitGroupEntry &lg = info->m_limitGroups[gi];
		if (lg.m_limit <= 0 || lg.m_name.isEmpty())
			continue;
		Int groupCount = 0;
		AudioHandle groupCandidate = 0;
		UnsignedInt oldestStartMs = 0xFFFFFFFFu;
		for (size_t vi = 0; vi < m_activeVoices.size(); ++vi)
		{
			const ActiveVoice &v = m_activeVoices[vi];
			if (v.m_fadingOutToStop || v.m_event == nullptr || v.m_event->getAudioEventInfo() == nullptr)
				continue;
			const AudioEventInfo *vInfo = v.m_event->getAudioEventInfo();
			Bool inGroup = FALSE;
			for (size_t vgi = 0; vgi < vInfo->m_limitGroups.size(); ++vgi)
			{
				if (vInfo->m_limitGroups[vgi].m_name == lg.m_name)
				{
					inGroup = TRUE;
					break;
				}
			}
			if (inGroup)
			{
				++groupCount;
				const Bool pastNonInterruptible = (v.m_nonInterruptibleMs <= 0.0f)
					|| (static_cast<Real>(nowMs - v.m_startTimeMs) >= v.m_nonInterruptibleMs);
				if (canInterrupt && pastNonInterruptible && v.m_startTimeMs <= oldestStartMs)
				{
					oldestStartMs = v.m_startTimeMs;
					groupCandidate = v.m_handle;
				}
			}
		}
		if (groupCount >= lg.m_limit)
		{
			if (!canInterrupt || groupCandidate == 0)
				return FALSE;
			if (outKillHandle != nullptr && *outKillHandle == 0)
				*outKillHandle = groupCandidate;
		}
	}

	return TRUE;
}

//-------------------------------------------------------------------------------------------------
// 0x509BB0 SageAudioManager::canPlayNow
Bool RA3AudioManager::canPlayNow(DynamicAudioEventRTS *event, Bool *outShroudCulled, AudioHandle *outKillHandle) const
{
	if (outShroudCulled != nullptr)
		*outShroudCulled = FALSE;
	if (outKillHandle != nullptr)
		*outKillHandle = 0;
	if (event == nullptr)
		return FALSE;

	const AudioEventInfo *info = event->getAudioEventInfo();
	if (info == nullptr)
		return FALSE;

	const SageAudioSettings &sas = SageAudioSettings::get();
	const AudioPriority prio = event->getAudioPriority();

	// 1. Positional culling: MinVolumeBeforeFade (0.10), MaxRange (exempt if MinVolume >= MinSampleVolume=0.02 or CRITICAL), and Shroud (0x4FF920).
	if (event->isPositionalAudio())
	{
		Coord3D pos;
		const Bool hasPos = resolveEventPosition(event, pos);

		if (prio < AP_CRITICAL)
		{
			const Real percVol = calcPerceptualVolume(event, hasPos ? &pos : nullptr);
			if (percVol < sas.m_minVolumeBeforeFade)
				return FALSE;
		}

		if (prio != AP_CRITICAL && info->m_minVolume < sas.m_minSampleVolume)
		{
			if (!hasPos)
				return FALSE;
			const Real maxRange = event->getEffectiveMaxDistance();
			if (dist3DSq(m_volumeMicPos, pos) >= maxRange * maxRange)
				return FALSE;
		}

		if (hasPos && isEventShrouded(event, pos))
		{
			if (outShroudCulled != nullptr)
				*outShroudCulled = TRUE;
			++m_shroudCulledCount;
			return FALSE;
		}
	}
	else
	{
		// Non-positional mute gate against MinSampleVolume (unless permanent loop).
		if (prio < AP_CRITICAL && !isPermanentLoopEvent(event, info))
		{
			if (calcEffectiveBaseVolume(event) < sas.m_minSampleVolume)
				return FALSE;
		}
	}

	// 2. Per-object ST_VOICE conflict check (0x507E90).
	if (BitIsSet(info->m_type, ST_VOICE) && !BitIsSet(info->m_control, AC_INTERRUPT))
	{
		if (event->getOwnerType() == OT_Object)
		{
			const ObjectID oid = event->getObjectID();
			if (oid != INVALID_ID && isObjectPlayingVoice(oid))
				return FALSE;
		}
	}

	// 3. Per-event Limit / LimitGroup / NonInterruptibleTime check (0x508550).
	AudioHandle killHandle = 0;
	if (!checkLimitAndInterrupt(event, &killHandle))
		return FALSE;

	// 4. Voice pool capacity (AudioLOD.MaxVoices = 36) or lower-priority preemption (0x4FEF80).
	Int nonAmbientVoices = 0;
	Bool hasLowerPriority = FALSE;
	for (size_t i = 0; i < m_activeVoices.size(); ++i)
	{
		const ActiveVoice &v = m_activeVoices[i];
		if (v.m_isAmbientStream)
			continue;
		++nonAmbientVoices;
		if (v.m_event != nullptr && !v.m_event->getUninterruptible() && v.m_event->getAudioPriority() < prio)
			hasLowerPriority = TRUE;
	}
	if (nonAmbientVoices >= m_maxVoicePoolSize && killHandle == 0 && !hasLowerPriority)
		return FALSE;

	if (outKillHandle != nullptr)
		*outKillHandle = killHandle;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
RA3AudioManager::ActiveVoice *RA3AudioManager::findPreemptableVoice(AudioPriority incomingPriority)
{
	ActiveVoice *best = nullptr;
	AudioPriority lowestPrio = incomingPriority;
	Real quietest = 1.0e9f;
	for (size_t i = 0; i < m_activeVoices.size(); ++i)
	{
		ActiveVoice &v = m_activeVoices[i];
		if (v.m_isAmbientStream || v.m_event == nullptr || v.m_event->getUninterruptible())
			continue;
		const AudioPriority vp = v.m_event->getAudioPriority();
		if (vp < lowestPrio || (vp == lowestPrio && best != nullptr && v.m_lastPerceptualVolume < quietest))
		{
			lowestPrio = vp;
			quietest = v.m_lastPerceptualVolume;
			best = &v;
		}
	}
	return best;
}

//-------------------------------------------------------------------------------------------------
const void *RA3AudioManager::acquireSampleBuffer(const AsciiString &filename, const AudioEventInfo *info, AsciiString &outKey)
{
	outKey.clear();
	if (filename.isEmpty() || TheFileSystem == nullptr)
		return nullptr;

	const std::string key(filename.str());
	std::map<std::string, CachedSampleBuffer>::iterator it = m_sampleCache.find(key);
	if (it != m_sampleCache.end())
	{
		++it->second.m_refCount;
		it->second.m_lastUseTick = ++m_cacheUseCounter;
		outKey = filename;
		return it->second.m_pcmData;
	}

	File *file = TheFileSystem->openFile(filename.str(), File::READ | File::BINARY);
	if (file == nullptr)
		return nullptr;

	UnsignedInt fileSize = file->size();
	char *buffer = file->readEntireAndClose();
	if (buffer == nullptr)
		return nullptr;

	AILSOUNDINFO soundInfo;
	if (!AIL_WAV_info(buffer, &soundInfo))
	{
		delete [] buffer;
		return nullptr;
	}

	CachedSampleBuffer entry;
	entry.m_lastUseTick = ++m_cacheUseCounter;
	if (soundInfo.format == WAVE_FORMAT_IMA_ADPCM)
	{
		void *decomp = nullptr;
		U32 decompSize = 0;
		AIL_decompress_ADPCM(&soundInfo, &decomp, &decompSize);
		delete [] buffer;
		if (decomp == nullptr)
			return nullptr;
		entry.m_pcmData = static_cast<char *>(decomp);
		entry.m_byteSize = decompSize;
		entry.m_milesAllocated = TRUE;
	}
	else if (soundInfo.format == WAVE_FORMAT_PCM)
	{
		entry.m_pcmData = buffer;
		entry.m_byteSize = fileSize;
		entry.m_milesAllocated = FALSE;
	}
	else
	{
		delete [] buffer;
		return nullptr;
	}

	entry.m_refCount = 1;
	m_cachedSampleBytes += entry.m_byteSize;
	// Retail AudioFootprintInBytes (8 MB) measures ~10:1 compressed EALayer3/XAS assets, whereas
	// m_sampleCache holds decoded 16-bit PCM WAV buffers. Scale the decoded-PCM cache budget accordingly.
	const UnsignedInt rawFootprint = (UnsignedInt)(SageAudioSettings::get().m_audioFootprintInBytes > 0
		? SageAudioSettings::get().m_audioFootprintInBytes
		: 8388608);
	const UnsignedInt maxPcmBytes = std::max<UnsignedInt>(rawFootprint * 12u, 96u * 1024u * 1024u);
	if (m_cachedSampleBytes > maxPcmBytes)
		evictUnusedSampleBuffers(maxPcmBytes);

	(void)info;
	m_sampleCache[key] = entry;
	outKey = filename;
	return entry.m_pcmData;
}

//-------------------------------------------------------------------------------------------------
void RA3AudioManager::releaseSampleBuffer(const AsciiString &key)
{
	if (key.isEmpty())
		return;
	std::map<std::string, CachedSampleBuffer>::iterator it = m_sampleCache.find(key.str());
	if (it != m_sampleCache.end() && it->second.m_refCount > 0)
	{
		--it->second.m_refCount;
		if (it->second.m_refCount == 0)
			it->second.m_lastReleaseMs = GetTickCount();
	}
}

//-------------------------------------------------------------------------------------------------
void RA3AudioManager::evictUnusedSampleBuffers(UnsignedInt maxBytes)
{
	const UnsignedInt nowMs = GetTickCount();
	while (m_cachedSampleBytes > maxBytes)
	{
		std::map<std::string, CachedSampleBuffer>::iterator victim = m_sampleCache.end();
		UnsignedInt oldestTick = 0xFFFFFFFFu;
		for (std::map<std::string, CachedSampleBuffer>::iterator it = m_sampleCache.begin(); it != m_sampleCache.end(); ++it)
		{
			// Wait at least 250 ms after the last voice releases the buffer so miniaudio's
			// 5 ms fade-out / early-EOS tail on ma_audio_buffer_ref never reads freed PCM data.
			if (it->second.m_refCount == 0
				&& (nowMs - it->second.m_lastReleaseMs) >= 250u
				&& it->second.m_lastUseTick < oldestTick)
			{
				oldestTick = it->second.m_lastUseTick;
				victim = it;
			}
		}
		if (victim == m_sampleCache.end())
			break;
		if (victim->second.m_pcmData != nullptr)
		{
			if (victim->second.m_milesAllocated)
				AIL_mem_free_lock(victim->second.m_pcmData);
			else
				delete [] victim->second.m_pcmData;
		}
		if (m_cachedSampleBytes >= victim->second.m_byteSize)
			m_cachedSampleBytes -= victim->second.m_byteSize;
		else
			m_cachedSampleBytes = 0;
		m_sampleCache.erase(victim);
	}
}

//-------------------------------------------------------------------------------------------------
void RA3AudioManager::clearSampleCache()
{
	for (std::map<std::string, CachedSampleBuffer>::iterator it = m_sampleCache.begin(); it != m_sampleCache.end(); ++it)
	{
		if (it->second.m_pcmData != nullptr)
		{
			if (it->second.m_milesAllocated)
				AIL_mem_free_lock(it->second.m_pcmData);
			else
				delete [] it->second.m_pcmData;
			it->second.m_pcmData = nullptr;
		}
	}
	m_sampleCache.clear();
	m_cachedSampleBytes = 0;
}

//-------------------------------------------------------------------------------------------------
Bool RA3AudioManager::startCurrentPortionOnVoice(ActiveVoice &voice)
{
	if (voice.m_event == nullptr)
		return FALSE;
	const AudioEventInfo *info = voice.m_event->getAudioEventInfo();
	if (info == nullptr)
		return FALSE;

	if (!voice.m_cachedFileKey.isEmpty())
	{
		releaseSampleBuffer(voice.m_cachedFileKey);
		voice.m_cachedFileKey.clear();
		voice.m_fileBuffer = nullptr;
	}

	const AsciiString fileToPlay = currentPortionFilename(voice.m_event.Peek());
	if (fileToPlay.isEmpty())
		return FALSE;

	const Real pitch = std::max(0.05f, voice.m_event->getPitchShift());

	if (m_headless || !m_deviceOpened)
	{
		const Real lenMs = getFileLengthMS(fileToPlay);
		voice.m_virtualRemainingMs = (lenMs > 0.0f ? lenMs : 350.0f) / pitch;
		return TRUE;
	}

	// Streamed speech/ambient/music tracks vs sample pool voices.
	if (info->m_soundType == AT_Streaming || info->m_soundType == AT_Music || voice.m_isAmbientStream)
	{
		if (voice.m_stream != nullptr)
		{
			AIL_close_stream(voice.m_stream);
			voice.m_stream = nullptr;
		}
		HSTREAM stream = AIL_open_stream(m_digitalHandle, fileToPlay.str(), 0);
		if (stream != nullptr)
		{
			voice.m_stream = stream;
			const Bool loopThisPortion = (voice.m_event->getNextPlayPortion() == PP_Sound) && voice.m_isLooping;
			AIL_set_stream_loop_count(stream, loopThisPortion ? MILES_INFINITE_LOOPS : 1);
			AIL_register_stream_callback(stream, onMilesStreamCompleted);
			if (pitch != 1.0f)
			{
				const S32 baseRate = AIL_stream_playback_rate(stream);
				if (baseRate > 0)
					AIL_set_stream_playback_rate(stream, REAL_TO_INT(static_cast<Real>(baseRate) * pitch));
			}
			applyVoiceMix(voice, 0.0f);
			AIL_start_stream(stream);
			return TRUE;
		}
	}

	if (voice.m_sample == nullptr)
	{
		if (m_freeSamples.empty())
			return FALSE;
		voice.m_sample = m_freeSamples.back();
		m_freeSamples.pop_back();
	}

	AsciiString cacheKey;
	const void *pcmBuf = acquireSampleBuffer(fileToPlay, info, cacheKey);
	if (pcmBuf == nullptr)
		return FALSE;

	voice.m_cachedFileKey = cacheKey;
	voice.m_fileBuffer = pcmBuf;

	AIL_init_sample(voice.m_sample);
	AIL_register_EOS_callback(voice.m_sample, onMilesSampleCompleted);
	AIL_set_sample_file(voice.m_sample, pcmBuf, 0);

	if (pitch != 1.0f)
	{
		const S32 baseRate = AIL_sample_playback_rate(voice.m_sample);
		if (baseRate > 0)
			AIL_set_sample_playback_rate(voice.m_sample, REAL_TO_INT(static_cast<Real>(baseRate) * pitch));
	}

	const Bool infinitePortion = (voice.m_event->getNextPlayPortion() == PP_Sound)
		&& isPermanentLoopEvent(voice.m_event.Peek(), info)
		&& info->m_sounds.size() <= 1
		&& info->m_delayMax <= 0;
	AIL_set_sample_loop_count(voice.m_sample, infinitePortion ? MILES_INFINITE_LOOPS : 1);
	MilesEmu::AIL_set_sample_end_notice(voice.m_sample, infinitePortion ? 120 : 30);

	applyVoiceMix(voice, 0.0f);
	AIL_start_sample(voice.m_sample);

	if (BitIsSet(info->m_control, AC_RANDOMSTART))
	{
		S32 totalMs = 0;
		AIL_sample_ms_position(voice.m_sample, &totalMs, nullptr);
		if (totalMs > 50)
		{
			const S32 startMs = GameAudioRandomValue(0, static_cast<Int>(totalMs) - 1);
			AIL_set_sample_ms_position(voice.m_sample, startMs);
		}
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3AudioManager::startVoiceForEvent(
	RefCountPtr<DynamicAudioEventRTS> event,
	AudioHandle handle,
	Bool fadeInOnStart,
	Bool isAmbientStream)
{
	if (event == nullptr)
		return FALSE;
	const AudioEventInfo *info = event->getAudioEventInfo();
	if (info == nullptr)
		return FALSE;

	if (!isAmbientStream)
	{
		Int nonAmbientCount = 0;
		for (size_t i = 0; i < m_activeVoices.size(); ++i)
			if (!m_activeVoices[i].m_isAmbientStream)
				++nonAmbientCount;
		if (nonAmbientCount >= m_maxVoicePoolSize)
		{
			ActiveVoice *victim = findPreemptableVoice(event->getAudioPriority());
			if (victim == nullptr)
				return FALSE;
			const size_t victimIdx = static_cast<size_t>(victim - &m_activeVoices[0]);
			stopAndReleaseVoice(victimIdx, FALSE);
		}
	}

	ActiveVoice voice;
	voice.m_handle = handle;
	voice.m_event = event;
	voice.m_isPositional = event->isPositionalAudio();
	voice.m_isLooping = isPermanentLoopEvent(event.Peek(), info) || (info->m_loopCount > 1);
	voice.m_isAmbientStream = isAmbientStream;
	voice.m_startTimeMs = GetTickCount();
	voice.m_nonInterruptibleMs = event->getNonInterruptibleDurationMs();

	if (fadeInOnStart || event->getShouldFade() || BitIsSet(info->m_control, AC_FADE_ON_START))
	{
		voice.m_fadeFactor = 0.0f;
		voice.m_fadingIn = TRUE;
	}
	else
	{
		voice.m_fadeFactor = 1.0f;
		voice.m_fadingIn = FALSE;
	}

	if (!startCurrentPortionOnVoice(voice))
	{
		if (voice.m_sample != nullptr)
			m_freeSamples.push_back(voice.m_sample);
		return FALSE;
	}

	applyVoiceMix(voice, 0.0f);
	m_activeVoices.push_back(voice);
	if (RA3AudioEngine::duckingOn() && !info->m_volumeSliderMultipliers.empty())
		refreshActiveVoiceSubmixGains();
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
// 0x50EE40 + 0x50F770 + 0x4FF660 + 0x4FF440 per-frame voice gain, gate hysteresis, pan, and LPF update.
void RA3AudioManager::applyVoiceMix(ActiveVoice &voice, Real dtSec)
{
	if (voice.m_event == nullptr)
		return;
	const AudioEventInfo *info = voice.m_event->getAudioEventInfo();
	const SageAudioSettings &sas = SageAudioSettings::get();
	const Real fadeDur = sas.m_timeToFadeAudio > 1.0e-3f ? sas.m_timeToFadeAudio : 1.0f;
	const Real fadeStep = dtSec > 0.0f ? (dtSec / fadeDur) : 0.0f;

	Coord3D pos = { 0.0f, 0.0f, 0.0f };
	const Bool hasPos = voice.m_isPositional ? resolveEventPosition(voice.m_event.Peek(), pos) : FALSE;
	Real distFactor = 1.0f;
	const Real percVol = calcPerceptualVolume(voice.m_event.Peek(), hasPos ? &pos : nullptr, &distFactor);
	voice.m_lastDistanceFactor = distFactor;
	voice.m_lastPerceptualVolume = percVol;

	// 0x50EE40: Audio Gate Expansion (MinVolumeBeforeFade = 0.10 -> MaxVolumeBeforeFade = 0.20 hysteresis).
	if (voice.m_isPositional && !voice.m_fadingOutToStop && voice.m_event->getAudioPriority() < AP_CRITICAL)
	{
		if (!voice.m_gatedQuiet)
		{
			if (percVol < sas.m_minVolumeBeforeFade)
			{
				if (voice.m_isLooping)
				{
					voice.m_gatedQuiet = TRUE;
					voice.m_fadingIn = FALSE;
				}
				else
				{
					voice.m_fadingOutToStop = TRUE;
					voice.m_fadeFactor = 0.0f;
				}
			}
		}
		else
		{
			if (percVol > sas.m_maxVolumeBeforeFade)
			{
				voice.m_gatedQuiet = FALSE;
				voice.m_fadingIn = TRUE;
			}
		}
	}

	// 0x50F770: Fade envelope progression over TimeToFadeAudio (2.0s in RA3).
	if (voice.m_fadingOutToStop || voice.m_gatedQuiet)
	{
		voice.m_fadeFactor = std::max(0.0f, voice.m_fadeFactor - fadeStep);
	}
	else if (voice.m_fadingIn)
	{
		voice.m_fadeFactor = std::min(1.0f, voice.m_fadeFactor + fadeStep);
		if (voice.m_fadeFactor >= 1.0f)
			voice.m_fadingIn = FALSE;
	}

	const Real submixGain = calcSubmixMultiplier(info, voice.m_isPositional, voice.m_event->getEventName());
	const Real linearVol = clamp01(percVol * submixGain * voice.m_fadeFactor);

	// 0x50EE40 line 1179: gain = powf(linearVol, VolumeToGainConversionFactor = 1.6667f).
	const Real exponent = sas.m_volumeToGainConversionFactor > 0.01f ? sas.m_volumeToGainConversionFactor : 1.0f;
	const Real finalGain = linearVol > 0.0f ? clamp01(powf(linearVol, exponent)) : 0.0f;
	const Real pan = (voice.m_isPositional && hasPos) ? calcStereoPan(pos) : 0.5f;
	const Real cutoffHz = (voice.m_isPositional && hasPos)
		? calcLowPassCutoffHz(info, pos, distFactor)
		: 96000.0f;

	voice.m_lastGain = finalGain;
	voice.m_lastPan = pan;
	voice.m_lowPassCutoffHz = cutoffHz;

	if (!m_headless && m_deviceOpened)
	{
		if (voice.m_sample != nullptr)
			AIL_set_sample_volume_pan(voice.m_sample, finalGain, pan);
		if (voice.m_stream != nullptr)
			AIL_set_stream_volume_pan(voice.m_stream, finalGain, pan);
	}
}

//-------------------------------------------------------------------------------------------------
void RA3AudioManager::refreshActiveVoiceSubmixGains()
{
	const SageAudioSettings &sas = SageAudioSettings::get();
	const Real exponent = sas.m_volumeToGainConversionFactor > 0.01f ? sas.m_volumeToGainConversionFactor : 1.0f;
	for (size_t i = 0; i < m_activeVoices.size(); ++i)
	{
		ActiveVoice &v = m_activeVoices[i];
		if (v.m_event == nullptr || v.m_paused)
			continue;
		const AudioEventInfo *vInfo = v.m_event->getAudioEventInfo();
		const Real submixGain = calcSubmixMultiplier(vInfo, v.m_isPositional, v.m_event->getEventName());
		const Real linearVol = clamp01(v.m_lastPerceptualVolume * submixGain * v.m_fadeFactor);
		const Real finalGain = linearVol > 0.0f ? clamp01(powf(linearVol, exponent)) : 0.0f;
		v.m_lastGain = finalGain;
		if (!m_headless && m_deviceOpened)
		{
			if (v.m_sample != nullptr)
				AIL_set_sample_volume_pan(v.m_sample, finalGain, v.m_lastPan);
			if (v.m_stream != nullptr)
				AIL_set_stream_volume_pan(v.m_stream, finalGain, v.m_lastPan);
		}
	}
}

//-------------------------------------------------------------------------------------------------
void RA3AudioManager::stopAndReleaseVoice(size_t index, Bool allowDecay)
{
	if (index >= m_activeVoices.size())
		return;

	ActiveVoice &v = m_activeVoices[index];
	if (allowDecay && v.m_event != nullptr && v.m_event->getNextPlayPortion() < PP_Decay
		&& !v.m_event->getDecayFilename().isEmpty())
	{
		v.m_event->setNextPlayPortion(PP_Decay);
		v.m_isLooping = FALSE;
		v.m_fadingOutToStop = FALSE;
		if (startCurrentPortionOnVoice(v))
			return;
	}

	const AudioHandle stoppedHandle = v.m_handle;
	const Bool keepLoopDormant = v.m_stopLeavesDormantLoop;
	const Bool wasDucker = !m_closingDevice && RA3AudioEngine::duckingOn()
		&& v.m_event != nullptr && v.m_event->getAudioEventInfo() != nullptr
		&& !v.m_event->getAudioEventInfo()->m_volumeSliderMultipliers.empty();

	if (!m_headless && m_deviceOpened)
	{
		if (v.m_sample != nullptr)
		{
			AIL_register_EOS_callback(v.m_sample, nullptr);
			AIL_end_sample(v.m_sample);
			m_freeSamples.push_back(v.m_sample);
			v.m_sample = nullptr;
		}
		if (v.m_stream != nullptr)
		{
			AIL_register_stream_callback(v.m_stream, nullptr);
			AIL_close_stream(v.m_stream);
			v.m_stream = nullptr;
		}
	}
	if (!v.m_cachedFileKey.isEmpty())
	{
		releaseSampleBuffer(v.m_cachedFileKey);
		v.m_cachedFileKey.clear();
		v.m_fileBuffer = nullptr;
	}

	m_activeVoices.erase(m_activeVoices.begin() + static_cast<std::ptrdiff_t>(index));

	if (keepLoopDormant)
	{
		for (size_t i = 0; i < m_trackedLoops.size(); ++i)
		{
			if (m_trackedLoops[i].m_handle == stoppedHandle)
			{
				m_trackedLoops[i].m_active = FALSE;
				break;
			}
		}
	}

	if (wasDucker)
		refreshActiveVoiceSubmixGains();
}

//-------------------------------------------------------------------------------------------------
void RA3AudioManager::processCompletedCallbacks()
{
	std::vector<CompletedHandle> done;
	{
		CriticalSectionClass::LockClass lock(m_completedCS);
		done.swap(m_completedHandles);
	}
	for (size_t ci = 0; ci < done.size(); ++ci)
	{
		const CompletedHandle &ch = done[ci];
		if (!ch.m_isStream && MilesEmu::AIL_sample_started(reinterpret_cast<HSAMPLE>(ch.m_handle)))
			continue;
		if (ch.m_isStream && MilesEmu::AIL_stream_started(reinterpret_cast<HSTREAM>(ch.m_handle)))
			continue;

		for (size_t vi = 0; vi < m_activeVoices.size(); ++vi)
		{
			ActiveVoice &v = m_activeVoices[vi];
			const Bool match = ch.m_isStream
				? (reinterpret_cast<uintptr_t>(v.m_stream) == ch.m_handle)
				: (reinterpret_cast<uintptr_t>(v.m_sample) == ch.m_handle);
			if (!match)
				continue;

			if (v.m_fadingOutToStop || v.m_event == nullptr)
			{
				stopAndReleaseVoice(vi, FALSE);
				break;
			}

			// Advance Attack -> Sound -> next loop / Delay -> Decay -> Done.
			if (v.m_event->getNextPlayPortion() == PP_Attack)
			{
				v.m_event->advanceNextPlayPortion();
				if (!startCurrentPortionOnVoice(v))
					stopAndReleaseVoice(vi, FALSE);
			}
			else if (v.m_event->getNextPlayPortion() == PP_Sound)
			{
				v.m_event->decreaseLoopCount();
				if (v.m_event->hasMoreLoops())
				{
					v.m_event->generateFilename();
					if (v.m_event->getDelay() > MSEC_PER_LOGICFRAME_REAL)
					{
						QueuedStart qs;
						qs.m_handle = v.m_handle;
						qs.m_event = v.m_event;
						qs.m_delayRemainingMs = v.m_event->getDelay();
						m_queuedStarts.push_back(qs);
						stopAndReleaseVoice(vi, FALSE);
					}
					else if (!startCurrentPortionOnVoice(v))
					{
						stopAndReleaseVoice(vi, FALSE);
					}
				}
				else
				{
					v.m_event->advanceNextPlayPortion();
					if (v.m_event->getNextPlayPortion() == PP_Decay && !v.m_event->getDecayFilename().isEmpty())
					{
						if (!startCurrentPortionOnVoice(v))
							stopAndReleaseVoice(vi, FALSE);
					}
					else
					{
						stopAndReleaseVoice(vi, FALSE);
					}
				}
			}
			else
			{
				stopAndReleaseVoice(vi, FALSE);
			}
			break;
		}
	}
}

//-------------------------------------------------------------------------------------------------
void RA3AudioManager::updateQueuedStarts(Real dtMs)
{
	for (std::list<QueuedStart>::iterator it = m_queuedStarts.begin(); it != m_queuedStarts.end(); )
	{
		if (it->m_event == nullptr || isEventOwnerDead(it->m_event.Peek()))
		{
			it = m_queuedStarts.erase(it);
			continue;
		}
		it->m_delayRemainingMs -= dtMs;
		if (it->m_delayRemainingMs > 0.0f)
		{
			++it;
			continue;
		}

		Bool shroudCulled = FALSE;
		AudioHandle killHandle = 0;
		if (canPlayNow(it->m_event.Peek(), &shroudCulled, &killHandle))
		{
			if (killHandle != 0)
				killAudioEventImmediately(killHandle);
			startVoiceForEvent(it->m_event, it->m_handle, FALSE, FALSE);
		}
		else
		{
			++m_culledOnAddCount;
		}
		it = m_queuedStarts.erase(it);
	}
}

//-------------------------------------------------------------------------------------------------
// 0x50FAD0 -> 0x50CD50 in-flight max-range culling + 0x50EE40/0x4FF660 per-frame mix update.
void RA3AudioManager::updateActiveVoices(Real dtSec, Real dtMs)
{
	for (size_t i = 0; i < m_activeVoices.size(); )
	{
		ActiveVoice &v = m_activeVoices[i];
		if (v.m_event == nullptr || isEventOwnerDead(v.m_event.Peek()))
		{
			stopAndReleaseVoice(i, FALSE);
			continue;
		}
		if (v.m_paused || (m_ambientPaused && (v.m_isAmbientStream || v.m_isLooping)))
		{
			++i;
			continue;
		}

		const AudioEventInfo *info = v.m_event->getAudioEventInfo();

		// 0x50CD50 Point_Op_50CD50: in-flight max-possible-range cull when effective MinVolume == 0 and priority < CRITICAL.
		if (!v.m_isAmbientStream && v.m_isPositional && !v.m_fadingOutToStop
			&& v.m_event->getAudioPriority() < AP_CRITICAL
			&& calcEffectiveMinVolume(v.m_event.Peek()) == 0.0f)
		{
			Coord3D pos;
			if (!resolveEventPosition(v.m_event.Peek(), pos))
			{
				++m_culledInFlightCount;
				v.m_stopLeavesDormantLoop = isPermanentLoopEvent(v.m_event.Peek(), info);
				if (v.m_stopLeavesDormantLoop)
					++m_loopSleepCount;
				stopAndReleaseVoice(i, FALSE);
				continue;
			}
			const Real maxPossibleRange = info != nullptr
				? (info->m_maxDistance + info->m_maxRangeShiftMax)
				: v.m_event->getEffectiveMaxDistance();
			if (dist3DSq(m_volumeMicPos, pos) >= maxPossibleRange * maxPossibleRange)
			{
				++m_culledInFlightCount;
				v.m_stopLeavesDormantLoop = isPermanentLoopEvent(v.m_event.Peek(), info);
				if (v.m_stopLeavesDormantLoop)
					++m_loopSleepCount;
				stopAndReleaseVoice(i, FALSE);
				continue;
			}
		}

		applyVoiceMix(v, dtSec);

		// Finish fade-out-to-stop voices (or one-shots gated below MinVolumeBeforeFade in 0x50EE40).
		if (v.m_fadingOutToStop && v.m_fadeFactor <= 0.0001f)
		{
			if (!v.m_isLooping && !v.m_stopLeavesDormantLoop)
				++m_culledInFlightCount;
			stopAndReleaseVoice(i, FALSE);
			continue;
		}

		// Headless virtual timer progression for non-permanent sounds.
		if (m_headless || !m_deviceOpened)
		{
			const Bool permanentSound = (v.m_event->getNextPlayPortion() == PP_Sound)
				&& (v.m_isAmbientStream || isPermanentLoopEvent(v.m_event.Peek(), info));
			if (!permanentSound)
			{
				v.m_virtualRemainingMs -= dtMs;
				if (v.m_virtualRemainingMs <= 0.0f)
				{
					if (v.m_event->getNextPlayPortion() == PP_Attack)
					{
						v.m_event->advanceNextPlayPortion();
						if (!startCurrentPortionOnVoice(v))
						{
							stopAndReleaseVoice(i, FALSE);
							continue;
						}
					}
					else if (v.m_event->getNextPlayPortion() == PP_Sound)
					{
						v.m_event->decreaseLoopCount();
						if (v.m_event->hasMoreLoops())
						{
							v.m_event->generateFilename();
							if (!startCurrentPortionOnVoice(v))
							{
								stopAndReleaseVoice(i, FALSE);
								continue;
							}
						}
						else
						{
							v.m_event->advanceNextPlayPortion();
							if (v.m_event->getNextPlayPortion() == PP_Decay && !v.m_event->getDecayFilename().isEmpty())
							{
								if (!startCurrentPortionOnVoice(v))
								{
									stopAndReleaseVoice(i, FALSE);
									continue;
								}
							}
							else
							{
								stopAndReleaseVoice(i, FALSE);
								continue;
							}
						}
					}
					else
					{
						stopAndReleaseVoice(i, FALSE);
						continue;
					}
				}
			}
		}

		++i;
	}
}

//-------------------------------------------------------------------------------------------------
// 0x513320 Audio_Op_513320: dormant/virtual 3D loop lifecycle across shroud & distance transitions.
void RA3AudioManager::updateTrackedLoops()
{
	for (size_t i = 0; i < m_trackedLoops.size(); )
	{
		TrackedLoop &tl = m_trackedLoops[i];
		if (tl.m_event == nullptr || isEventOwnerDead(tl.m_event.Peek()))
		{
			for (size_t vi = 0; vi < m_activeVoices.size(); ++vi)
			{
				if (m_activeVoices[vi].m_handle == tl.m_handle)
				{
					stopAndReleaseVoice(vi, FALSE);
					break;
				}
			}
			m_trackedLoops.erase(m_trackedLoops.begin() + static_cast<std::ptrdiff_t>(i));
			continue;
		}

		// Sync active flag with actual voice presence.
		ActiveVoice *activeVoice = nullptr;
		size_t activeIdx = 0;
		for (size_t vi = 0; vi < m_activeVoices.size(); ++vi)
		{
			if (m_activeVoices[vi].m_handle == tl.m_handle)
			{
				activeVoice = &m_activeVoices[vi];
				activeIdx = vi;
				break;
			}
		}
		tl.m_active = (activeVoice != nullptr);

		if (activeVoice != nullptr)
		{
			// If an active positional loop enters shroud (0x4FF920 -> 0x50DCB0), fade/stop it into dormant state.
			if (tl.m_event->isPositionalAudio() && !activeVoice->m_fadingOutToStop)
			{
				Coord3D pos;
				if (resolveEventPosition(tl.m_event.Peek(), pos) && isEventShrouded(tl.m_event.Peek(), pos))
				{
					tl.m_shroudCulled = TRUE;
					++m_shroudCulledCount;
					++m_loopSleepCount;
					activeVoice->m_fadingOutToStop = TRUE;
					activeVoice->m_fadingIn = FALSE;
					activeVoice->m_stopLeavesDormantLoop = TRUE;
					(void)activeIdx;
				}
			}
		}
		else
		{
			// Dormant loop: wake via 0x5117D0 as soon as canPlayNow returns TRUE!
			const AudioHandle loopHandle = tl.m_handle;
			RefCountPtr<DynamicAudioEventRTS> loopEvent = tl.m_event;
			const Bool wasShroudCulled = tl.m_shroudCulled;
			Bool shroudCulled = FALSE;
			AudioHandle killHandle = 0;
			if (canPlayNow(loopEvent.Peek(), &shroudCulled, &killHandle))
			{
				if (killHandle != 0)
					killAudioEventImmediately(killHandle);
				const Bool fadeIn = wasShroudCulled
					|| BitIsSet(loopEvent->getAudioEventInfo()->m_control, AC_FADE_ON_START);
				const Bool started = startVoiceForEvent(loopEvent, loopHandle, fadeIn, FALSE);
				for (size_t li = 0; li < m_trackedLoops.size(); ++li)
				{
					if (m_trackedLoops[li].m_handle == loopHandle)
					{
						if (started)
						{
							m_trackedLoops[li].m_active = TRUE;
							m_trackedLoops[li].m_shroudCulled = FALSE;
							++m_loopWakeCount;
						}
						break;
					}
				}
			}
			else
			{
				tl.m_shroudCulled = shroudCulled;
			}
		}

		++i;
	}
}

//-------------------------------------------------------------------------------------------------
// 0x515F10 Audio_Op_515F10: Top-N (MaximumAmbientStreams = 2 on High LOD) AmbientStream selector
// with deduplication per AudioEventInfo and +10% (AmbientStreamHysteresisVolume * 0.01f) hysteresis.
void RA3AudioManager::updateAmbientStreams()
{
	if (m_ambientStreams.empty())
		return;

	const SageAudioSettings &sas = SageAudioSettings::get();
	const Int maxStreams = std::max(0, sas.m_maximumAmbientStreams);
	const Real minSampleVol = sas.m_minSampleVolume;
	const Real hysteresis = static_cast<Real>(sas.m_ambientStreamHysteresisVolume) * 0.01f;

	// Prune dead or finished-removing ambient streams first.
	for (size_t i = 0; i < m_ambientStreams.size(); )
	{
		TrackedAmbientStream &as = m_ambientStreams[i];
		Bool hasVoice = FALSE;
		for (size_t vi = 0; vi < m_activeVoices.size(); ++vi)
		{
			if (m_activeVoices[vi].m_handle == as.m_handle)
			{
				hasVoice = TRUE;
				break;
			}
		}
		as.m_playing = hasVoice;

		if (as.m_event == nullptr || isEventOwnerDead(as.m_event.Peek()) || (as.m_removing && !hasVoice))
		{
			for (size_t vi = 0; vi < m_activeVoices.size(); ++vi)
			{
				if (m_activeVoices[vi].m_handle == as.m_handle)
				{
					stopAndReleaseVoice(vi, FALSE);
					break;
				}
			}
			m_ambientStreams.erase(m_ambientStreams.begin() + static_cast<std::ptrdiff_t>(i));
			continue;
		}
		++i;
	}

	if (m_ambientStreams.empty())
		return;

	// Evaluate perceptual volume for each candidate ambient stream and pick loudest per AudioEventInfo.
	struct Candidate
	{
		size_t m_index = 0;
		Real m_score = 0.0f;
	};
	std::map<const AudioEventInfo *, Candidate> bestPerInfo;
	for (size_t i = 0; i < m_ambientStreams.size(); ++i)
	{
		TrackedAmbientStream &as = m_ambientStreams[i];
		if (as.m_removing || as.m_event == nullptr || m_ambientPaused || !isOn(AudioAffect_Sound3D))
		{
			as.m_evalVolume = 0.0f;
			continue;
		}
		Coord3D pos;
		if (as.m_event->isPositionalAudio())
		{
			if (!resolveEventPosition(as.m_event.Peek(), pos) || isEventShrouded(as.m_event.Peek(), pos))
			{
				as.m_evalVolume = 0.0f;
				continue;
			}
		}
		const Real vol = calcPerceptualVolume(as.m_event.Peek(), as.m_event->isPositionalAudio() ? &pos : nullptr);
		as.m_evalVolume = vol;
		if (vol < minSampleVol)
			continue;

		const Real score = vol + (as.m_playing ? hysteresis : 0.0f);
		const AudioEventInfo *info = as.m_event->getAudioEventInfo();
		std::map<const AudioEventInfo *, Candidate>::iterator it = bestPerInfo.find(info);
		if (it == bestPerInfo.end() || score > it->second.m_score)
		{
			Candidate c;
			c.m_index = i;
			c.m_score = score;
			bestPerInfo[info] = c;
		}
	}

	std::vector<Candidate> ranked;
	ranked.reserve(bestPerInfo.size());
	for (std::map<const AudioEventInfo *, Candidate>::const_iterator it = bestPerInfo.begin(); it != bestPerInfo.end(); ++it)
		ranked.push_back(it->second);
	std::sort(ranked.begin(), ranked.end(), [](const Candidate &a, const Candidate &b) {
		return a.m_score > b.m_score;
	});

	std::vector<Bool> chosen(m_ambientStreams.size(), FALSE);
	for (size_t ri = 0; ri < ranked.size() && static_cast<Int>(ri) < maxStreams; ++ri)
		chosen[ranked[ri].m_index] = TRUE;

	// Fade out deselected playing ambient streams; start newly selected ones (fading in over TimeToFadeAudio).
	for (size_t i = 0; i < m_ambientStreams.size(); ++i)
	{
		TrackedAmbientStream &as = m_ambientStreams[i];
		if (!chosen[i] && as.m_playing)
		{
			for (size_t vi = 0; vi < m_activeVoices.size(); ++vi)
			{
				if (m_activeVoices[vi].m_handle == as.m_handle)
				{
					m_activeVoices[vi].m_fadingOutToStop = TRUE;
					m_activeVoices[vi].m_fadingIn = FALSE;
					break;
				}
			}
		}
	}

	for (size_t i = 0; i < m_ambientStreams.size(); ++i)
	{
		TrackedAmbientStream &as = m_ambientStreams[i];
		if (!chosen[i])
			continue;
		ActiveVoice *existing = nullptr;
		for (size_t vi = 0; vi < m_activeVoices.size(); ++vi)
		{
			if (m_activeVoices[vi].m_handle == as.m_handle)
			{
				existing = &m_activeVoices[vi];
				break;
			}
		}
		if (existing != nullptr)
		{
			if (existing->m_fadingOutToStop && !as.m_removing)
			{
				existing->m_fadingOutToStop = FALSE;
				existing->m_fadingIn = TRUE;
			}
		}
		else
		{
			if (startVoiceForEvent(as.m_event, as.m_handle, TRUE, TRUE))
				as.m_playing = TRUE;
		}
	}
}

//-------------------------------------------------------------------------------------------------
// 0x518400 / 0x518030 / 0x5102B0 SageAudioManager::addAudioEvent
AudioHandle RA3AudioManager::addAudioEvent(const AudioEventRTS *eventToAdd)
{
	if (eventToAdd == nullptr || eventToAdd->getEventName().isEmpty() || eventToAdd->getEventName() == "NoSound")
		return AHSV_NoSound;

	if (TheAudioRequestFilter != nullptr && !TheAudioRequestFilter(eventToAdd->getEventName()))
		return AHSV_NoSound;

	if (TheAudioRequestObserver != nullptr)
		TheAudioRequestObserver(eventToAdd);

	if (eventToAdd->getAudioEventInfo() == nullptr)
	{
		getInfoForAudioEvent(eventToAdd);
		if (eventToAdd->getAudioEventInfo() == nullptr)
			return AHSV_Error;
	}

	const AudioEventInfo *info = eventToAdd->getAudioEventInfo();

	// PlayPercent gate (AssetTypeAudio.xsd).
	const Real playPct = eventToAdd->getEffectivePlayPercent();
	if (!eventToAdd->getIsLogicalAudio() && playPct < 1.0f
		&& (playPct <= 0.0f || GameAudioRandomValueReal(0.0f, 0.9999f) >= playPct))
	{
		return AHSV_NoSound;
	}

	// Multisound / MultisoundOverridable expansion (PLAY_ONE or simultaneous subsounds).
	if (!info->m_subsoundEntries.empty())
	{
		const Bool parentLoops = BitIsSet(info->m_control, AC_LOOP) ? TRUE : FALSE;
		if (BitIsSet(info->m_control, AC_PLAY_ONE))
		{
			const size_t n = info->m_subsoundEntries.size();
			Int picked = 0;
			if (n > 1)
			{
				UnsignedInt total = 0;
				size_t posCount = 0;
				for (size_t i = 0; i < n; ++i)
				{
					const UnsignedInt w = info->m_subsoundEntries[i].m_weight;
					if (w > 0)
						++posCount;
					if (static_cast<Int>(i) != info->m_lastMultisoundIndex)
						total += w;
				}
				const Int avoid = (posCount > 1 && total > 0) ? info->m_lastMultisoundIndex : -1;
				if (avoid < 0)
				{
					total = 0;
					for (size_t i = 0; i < n; ++i)
						total += info->m_subsoundEntries[i].m_weight;
				}
				if (total > 0)
				{
					UnsignedInt roll = static_cast<UnsignedInt>(GameAudioRandomValue(0, static_cast<Int>(total) - 1));
					for (size_t i = 0; i < n; ++i)
					{
						if (static_cast<Int>(i) == avoid)
							continue;
						const UnsignedInt w = info->m_subsoundEntries[i].m_weight;
						if (roll < w)
						{
							picked = static_cast<Int>(i);
							break;
						}
						roll -= w;
					}
				}
				else
				{
					picked = GameAudioRandomValue(0, static_cast<Int>(n) - 1);
					if (picked == info->m_lastMultisoundIndex)
						picked = (picked + 1) % static_cast<Int>(n);
				}
			}
			info->m_lastMultisoundIndex = picked;
			const MultisoundSubsoundEntry &entry = info->m_subsoundEntries[static_cast<size_t>(picked)];
			if (entry.m_name == eventToAdd->getEventName())
				return AHSV_NoSound;
			AudioEventRTS part(*eventToAdd);
			part.setEventName(entry.m_name);
			part.setAudioEventInfo(nullptr);
			part.applySubsoundOverrides(entry, parentLoops);
			return addAudioEvent(&part);
		}

		AudioHandle first = AHSV_NoSound;
		for (size_t i = 0; i < info->m_subsoundEntries.size(); ++i)
		{
			const MultisoundSubsoundEntry &entry = info->m_subsoundEntries[i];
			if (entry.m_name == eventToAdd->getEventName())
				continue;
			AudioEventRTS part(*eventToAdd);
			part.setEventName(entry.m_name);
			part.setAudioEventInfo(nullptr);
			part.applySubsoundOverrides(entry, parentLoops);
			const AudioHandle h = addAudioEvent(&part);
			if (first == AHSV_NoSound)
				first = h;
		}
		return first;
	}

	if (!info->m_subsounds.empty())
	{
		AudioHandle first = AHSV_NoSound;
		for (size_t i = 0; i < info->m_subsounds.size(); ++i)
		{
			if (info->m_subsounds[i] == eventToAdd->getEventName())
				continue;
			AudioEventRTS part(*eventToAdd);
			part.setEventName(info->m_subsounds[i]);
			part.setAudioEventInfo(nullptr);
			const AudioHandle h = addAudioEvent(&part);
			if (first == AHSV_NoSound)
				first = h;
		}
		return first;
	}

	switch (info->m_soundType)
	{
	case AT_Music:
		if (!isOn(AudioAffect_Music))
			return AHSV_NoSound;
		break;
	case AT_SoundEffect:
		if (!isOn(AudioAffect_Sound) || !isOn(AudioAffect_Sound3D))
			return AHSV_NoSound;
		break;
	case AT_Streaming:
		if (getDisallowSpeech() || !isOn(AudioAffect_Speech))
			return AHSV_NoSound;
		break;
	default:
		break;
	}

	if (!eventToAdd->getUninterruptible() && !shouldPlayLocally(eventToAdd))
		return AHSV_NotForLocal;

	RefCountPtr<DynamicAudioEventRTS> audioEvent;
	audioEvent.Assign_No_Add_Ref(newInstance(DynamicAudioEventRTS)(*eventToAdd));
	const AudioHandle handle = allocateNewHandle();
	audioEvent->setPlayingHandle(handle);

	const Bool wasLogical = audioEvent->getIsLogicalAudio();
	audioEvent->generatePlayInfo();
	if (wasLogical)
		audioEvent->setIsLogicalAudio(TRUE);
	audioEvent->generateFilename();
	audioEvent->setIsLogicalAudio(FALSE);
	eventToAdd->setPlayingAudioIndex(audioEvent->getPlayingAudioIndex());

	for (std::list<std::pair<AsciiString, Real> >::const_iterator it = m_adjustedVolumes.begin();
	     it != m_adjustedVolumes.end(); ++it)
	{
		if (it->first == audioEvent->getEventName())
		{
			audioEvent->setVolume(it->second);
			break;
		}
	}

	if (audioEvent->getHandleToKill() >= AHSV_FirstHandle)
		killAudioEventImmediately(audioEvent->getHandleToKill());

	// 1. AmbientStream assets go to the Top-2 AmbientStream manager (0x515F10).
	if (info->m_isAmbientStream)
	{
		TrackedAmbientStream as;
		as.m_handle = handle;
		as.m_event = audioEvent;
		m_ambientStreams.push_back(as);
		updateAmbientStreams();
		return handle;
	}

	const Bool permanentLoop = isPermanentLoopEvent(audioEvent.Peek(), info);
	Bool shroudCulled = FALSE;
	AudioHandle killHandle = 0;
	const Bool allowedNow = canPlayNow(audioEvent.Peek(), &shroudCulled, &killHandle);

	// 2. Permanent looping sounds (0x510120 -> 0x513320): keep handle tracked in m_trackedLoops even
	// if initially out of range, below MinVolumeBeforeFade (0.10), or in shroud, waking when audible!
	if (permanentLoop)
	{
		TrackedLoop tl;
		tl.m_handle = handle;
		tl.m_event = audioEvent;
		tl.m_shroudCulled = shroudCulled;
		if (allowedNow)
		{
			if (killHandle != 0)
				killAudioEventImmediately(killHandle);
			if (audioEvent->getDelay() > MSEC_PER_LOGICFRAME_REAL)
			{
				QueuedStart qs;
				qs.m_handle = handle;
				qs.m_event = audioEvent;
				qs.m_delayRemainingMs = audioEvent->getDelay();
				m_queuedStarts.push_back(qs);
				tl.m_active = FALSE;
			}
			else
			{
				tl.m_active = startVoiceForEvent(audioEvent, handle, FALSE, FALSE);
			}
		}
		else
		{
			++m_culledOnAddCount;
			tl.m_active = FALSE;
		}
		m_trackedLoops.push_back(tl);
		return handle;
	}

	// 3. One-shot / finite-loop sound: if canPlayNow rejects it, cull immediately without consuming a voice.
	if (!allowedNow)
	{
		++m_culledOnAddCount;
		return AHSV_Muted;
	}

	if (killHandle != 0)
		killAudioEventImmediately(killHandle);

	if (audioEvent->getDelay() > MSEC_PER_LOGICFRAME_REAL)
	{
		QueuedStart qs;
		qs.m_handle = handle;
		qs.m_event = audioEvent;
		qs.m_delayRemainingMs = audioEvent->getDelay();
		m_queuedStarts.push_back(qs);
		return handle;
	}

	if (!startVoiceForEvent(audioEvent, handle, FALSE, FALSE))
		return AHSV_NoSound;
	return handle;
}

//-------------------------------------------------------------------------------------------------
void RA3AudioManager::removeAudioEvent(AudioHandle audioEvent)
{
	if (audioEvent == AHSV_StopTheMusic || audioEvent == AHSV_StopTheMusicFade)
	{
		stopAudio(AudioAffect_Music);
		return;
	}
	if (audioEvent < AHSV_FirstHandle)
		return;

	AudioRequest *req = allocateAudioRequest();
	req->m_handleToInteractOn = audioEvent;
	req->m_request = AR_Stop;
	appendAudioRequest(req);
}

//-------------------------------------------------------------------------------------------------
void RA3AudioManager::processRequestList()
{
	for (std::list<AudioRequest *>::iterator it = m_audioRequests.begin(); it != m_audioRequests.end(); )
	{
		AudioRequest *req = *it;
		if (req != nullptr)
		{
			if (req->m_request == AR_Stop)
			{
				const AudioHandle h = req->m_handleToInteractOn;

				for (std::list<QueuedStart>::iterator qit = m_queuedStarts.begin(); qit != m_queuedStarts.end(); )
				{
					if (qit->m_handle == h)
						qit = m_queuedStarts.erase(qit);
					else
						++qit;
				}

				for (size_t li = 0; li < m_trackedLoops.size(); ++li)
				{
					if (m_trackedLoops[li].m_handle == h)
					{
						m_trackedLoops.erase(m_trackedLoops.begin() + static_cast<std::ptrdiff_t>(li));
						break;
					}
				}

				for (size_t ai = 0; ai < m_ambientStreams.size(); ++ai)
				{
					if (m_ambientStreams[ai].m_handle == h)
					{
						m_ambientStreams[ai].m_removing = TRUE;
						break;
					}
				}

				for (size_t vi = 0; vi < m_activeVoices.size(); ++vi)
				{
					ActiveVoice &v = m_activeVoices[vi];
					if (v.m_handle == h)
					{
						v.m_stopLeavesDormantLoop = FALSE;
						const AudioEventInfo *info = v.m_event != nullptr ? v.m_event->getAudioEventInfo() : nullptr;
						if (v.m_isAmbientStream || (info != nullptr && BitIsSet(info->m_control, AC_FADE_ON_KILL)))
						{
							v.m_fadingOutToStop = TRUE;
							v.m_fadingIn = FALSE;
						}
						else
						{
							const Bool allowDecay = (info != nullptr)
								&& (BitIsSet(info->m_control, AC_IMMEDIATE_DECAY_ON_KILL) || !v.m_event->getDecayFilename().isEmpty());
							stopAndReleaseVoice(vi, allowDecay);
						}
						break;
					}
				}
			}
			releaseAudioRequest(req);
		}
		it = m_audioRequests.erase(it);
	}
}

//-------------------------------------------------------------------------------------------------
void RA3AudioManager::killAudioEventImmediately(AudioHandle audioEvent)
{
	if (audioEvent < AHSV_FirstHandle)
		return;

	for (std::list<QueuedStart>::iterator qit = m_queuedStarts.begin(); qit != m_queuedStarts.end(); )
	{
		if (qit->m_handle == audioEvent)
			qit = m_queuedStarts.erase(qit);
		else
			++qit;
	}
	for (size_t li = 0; li < m_trackedLoops.size(); ++li)
	{
		if (m_trackedLoops[li].m_handle == audioEvent)
		{
			m_trackedLoops.erase(m_trackedLoops.begin() + static_cast<std::ptrdiff_t>(li));
			break;
		}
	}
	for (size_t ai = 0; ai < m_ambientStreams.size(); ++ai)
	{
		if (m_ambientStreams[ai].m_handle == audioEvent)
		{
			m_ambientStreams.erase(m_ambientStreams.begin() + static_cast<std::ptrdiff_t>(ai));
			break;
		}
	}
	for (size_t vi = 0; vi < m_activeVoices.size(); ++vi)
	{
		if (m_activeVoices[vi].m_handle == audioEvent)
		{
			m_activeVoices[vi].m_stopLeavesDormantLoop = FALSE;
			stopAndReleaseVoice(vi, FALSE);
			break;
		}
	}
}

//-------------------------------------------------------------------------------------------------
Bool RA3AudioManager::isCurrentlyPlaying(AudioHandle handle)
{
	if (handle < AHSV_FirstHandle)
		return FALSE;
	for (size_t vi = 0; vi < m_activeVoices.size(); ++vi)
		if (m_activeVoices[vi].m_handle == handle)
			return TRUE;
	for (std::list<QueuedStart>::const_iterator qit = m_queuedStarts.begin(); qit != m_queuedStarts.end(); ++qit)
		if (qit->m_handle == handle)
			return TRUE;
	for (size_t li = 0; li < m_trackedLoops.size(); ++li)
		if (m_trackedLoops[li].m_handle == handle)
			return TRUE;
	for (size_t ai = 0; ai < m_ambientStreams.size(); ++ai)
		if (m_ambientStreams[ai].m_handle == handle && !m_ambientStreams[ai].m_removing)
			return TRUE;
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
void RA3AudioManager::stopAudio(AudioAffect which)
{
	for (size_t vi = m_activeVoices.size(); vi > 0; --vi)
	{
		const size_t idx = vi - 1;
		ActiveVoice &v = m_activeVoices[idx];
		const AudioEventInfo *info = v.m_event != nullptr ? v.m_event->getAudioEventInfo() : nullptr;
		const AudioType st = info != nullptr ? info->m_soundType : AT_SoundEffect;
		const Bool match =
			((which & AudioAffect_Music) && st == AT_Music) ||
			((which & AudioAffect_Speech) && st == AT_Streaming && !v.m_isAmbientStream) ||
			((which & AudioAffect_Sound3D) && (v.m_isPositional || v.m_isAmbientStream)) ||
			((which & AudioAffect_Sound) && st == AT_SoundEffect && !v.m_isPositional);
		if (match)
		{
			v.m_stopLeavesDormantLoop = FALSE;
			stopAndReleaseVoice(idx, FALSE);
		}
	}
	if (which & (AudioAffect_Sound | AudioAffect_Sound3D))
	{
		m_trackedLoops.clear();
		m_ambientStreams.clear();
		m_queuedStarts.clear();
	}
}

//-------------------------------------------------------------------------------------------------
void RA3AudioManager::pauseAudio(AudioAffect which)
{
	for (size_t vi = 0; vi < m_activeVoices.size(); ++vi)
	{
		ActiveVoice &v = m_activeVoices[vi];
		const AudioEventInfo *info = v.m_event != nullptr ? v.m_event->getAudioEventInfo() : nullptr;
		const AudioType st = info != nullptr ? info->m_soundType : AT_SoundEffect;
		const Bool match =
			((which & AudioAffect_Music) && st == AT_Music) ||
			((which & AudioAffect_Speech) && st == AT_Streaming && !v.m_isAmbientStream) ||
			((which & AudioAffect_Sound3D) && (v.m_isPositional || v.m_isAmbientStream)) ||
			((which & AudioAffect_Sound) && st == AT_SoundEffect && !v.m_isPositional);
		if (match && !v.m_paused)
		{
			v.m_paused = TRUE;
			if (!m_headless && m_deviceOpened)
			{
				if (v.m_sample != nullptr)
					AIL_stop_sample(v.m_sample);
				if (v.m_stream != nullptr)
					AIL_pause_stream(v.m_stream, 1);
			}
		}
	}
}

//-------------------------------------------------------------------------------------------------
void RA3AudioManager::resumeAudio(AudioAffect which)
{
	for (size_t vi = 0; vi < m_activeVoices.size(); ++vi)
	{
		ActiveVoice &v = m_activeVoices[vi];
		const AudioEventInfo *info = v.m_event != nullptr ? v.m_event->getAudioEventInfo() : nullptr;
		const AudioType st = info != nullptr ? info->m_soundType : AT_SoundEffect;
		const Bool match =
			((which & AudioAffect_Music) && st == AT_Music) ||
			((which & AudioAffect_Speech) && st == AT_Streaming && !v.m_isAmbientStream) ||
			((which & AudioAffect_Sound3D) && (v.m_isPositional || v.m_isAmbientStream)) ||
			((which & AudioAffect_Sound) && st == AT_SoundEffect && !v.m_isPositional);
		if (match && v.m_paused)
		{
			v.m_paused = FALSE;
			if (!m_headless && m_deviceOpened)
			{
				if (v.m_sample != nullptr)
					AIL_resume_sample(v.m_sample);
				if (v.m_stream != nullptr)
					AIL_pause_stream(v.m_stream, 0);
			}
		}
	}
}

//-------------------------------------------------------------------------------------------------
void RA3AudioManager::pauseAmbient(Bool shouldPause)
{
	m_ambientPaused = shouldPause;
	for (size_t vi = 0; vi < m_activeVoices.size(); ++vi)
	{
		ActiveVoice &v = m_activeVoices[vi];
		if (!v.m_isAmbientStream && !v.m_isLooping)
			continue;
		if (!m_headless && m_deviceOpened)
		{
			if (v.m_sample != nullptr)
			{
				if (shouldPause)
					AIL_stop_sample(v.m_sample);
				else if (!v.m_paused)
					AIL_resume_sample(v.m_sample);
			}
			if (v.m_stream != nullptr)
				AIL_pause_stream(v.m_stream, shouldPause ? 1 : 0);
		}
	}
}

//-------------------------------------------------------------------------------------------------
AsciiString RA3AudioManager::nextMusicTrack()
{
	return nextTrackName(AsciiString::TheEmptyString);
}

//-------------------------------------------------------------------------------------------------
AsciiString RA3AudioManager::prevMusicTrack()
{
	return prevTrackName(AsciiString::TheEmptyString);
}

//-------------------------------------------------------------------------------------------------
Bool RA3AudioManager::isMusicPlaying() const
{
	for (size_t vi = 0; vi < m_activeVoices.size(); ++vi)
	{
		const ActiveVoice &v = m_activeVoices[vi];
		if (v.m_event != nullptr && v.m_event->getAudioEventInfo() != nullptr
			&& v.m_event->getAudioEventInfo()->m_soundType == AT_Music)
			return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3AudioManager::hasMusicTrackCompleted(const AsciiString &trackName, Int numberOfTimes) const
{
	(void)trackName;
	return numberOfTimes <= 0 ? TRUE : FALSE;
}

//-------------------------------------------------------------------------------------------------
AsciiString RA3AudioManager::getProviderName(UnsignedInt providerNum) const
{
	return providerNum == 0 ? AsciiString("Miles Fast 2D Positional Audio") : AsciiString::TheEmptyString;
}

//-------------------------------------------------------------------------------------------------
UnsignedInt RA3AudioManager::getNumAvailable2DSamples() const
{
	Int used = 0;
	for (size_t i = 0; i < m_activeVoices.size(); ++i)
		if (!m_activeVoices[i].m_isAmbientStream)
			++used;
	return used < m_maxVoicePoolSize ? static_cast<UnsignedInt>(m_maxVoicePoolSize - used) : 0u;
}

//-------------------------------------------------------------------------------------------------
UnsignedInt RA3AudioManager::getNumAvailable3DSamples() const
{
	return getNumAvailable2DSamples();
}

//-------------------------------------------------------------------------------------------------
Bool RA3AudioManager::doesViolateLimit(AudioEventRTS *event) const
{
	if (event == nullptr)
		return FALSE;
	AudioHandle killHandle = 0;
	return !checkLimitAndInterrupt(event, &killHandle);
}

//-------------------------------------------------------------------------------------------------
Bool RA3AudioManager::isPlayingLowerPriority(AudioEventRTS *event) const
{
	if (event == nullptr)
		return FALSE;
	const AudioPriority prio = event->getAudioPriority();
	for (size_t i = 0; i < m_activeVoices.size(); ++i)
	{
		const ActiveVoice &v = m_activeVoices[i];
		if (!v.m_isAmbientStream && v.m_event != nullptr && !v.m_event->getUninterruptible()
			&& v.m_event->getAudioPriority() < prio)
			return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3AudioManager::isPlayingAlready(AudioEventRTS *event) const
{
	if (event == nullptr)
		return FALSE;
	for (size_t i = 0; i < m_activeVoices.size(); ++i)
	{
		const ActiveVoice &v = m_activeVoices[i];
		if (v.m_event != nullptr && v.m_event->getEventName() == event->getEventName())
			return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3AudioManager::isObjectPlayingVoice(UnsignedInt objID) const
{
	if (objID == INVALID_ID)
		return FALSE;
	for (size_t i = 0; i < m_activeVoices.size(); ++i)
	{
		const ActiveVoice &v = m_activeVoices[i];
		if (v.m_event == nullptr || v.m_event->getAudioEventInfo() == nullptr)
			continue;
		DynamicAudioEventRTS *ev = const_cast<DynamicAudioEventRTS *>(v.m_event.Peek());
		if (BitIsSet(ev->getAudioEventInfo()->m_type, ST_VOICE)
			&& ev->getOwnerType() == OT_Object
			&& ev->getObjectID() == static_cast<ObjectID>(objID))
		{
			return TRUE;
		}
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
void RA3AudioManager::adjustVolumeOfPlayingAudio(AsciiString eventName, Real newVolume)
{
	for (size_t i = 0; i < m_activeVoices.size(); ++i)
	{
		ActiveVoice &v = m_activeVoices[i];
		if (v.m_event != nullptr && v.m_event->getEventName() == eventName)
		{
			v.m_event->setVolume(newVolume);
			applyVoiceMix(v, 0.0f);
		}
	}
	for (size_t i = 0; i < m_trackedLoops.size(); ++i)
		if (m_trackedLoops[i].m_event != nullptr && m_trackedLoops[i].m_event->getEventName() == eventName)
			m_trackedLoops[i].m_event->setVolume(newVolume);
	for (size_t i = 0; i < m_ambientStreams.size(); ++i)
		if (m_ambientStreams[i].m_event != nullptr && m_ambientStreams[i].m_event->getEventName() == eventName)
			m_ambientStreams[i].m_event->setVolume(newVolume);
}

//-------------------------------------------------------------------------------------------------
void RA3AudioManager::removePlayingAudio(AsciiString eventName)
{
	for (std::list<QueuedStart>::iterator qit = m_queuedStarts.begin(); qit != m_queuedStarts.end(); )
	{
		if (qit->m_event != nullptr && qit->m_event->getEventName().compareNoCase(eventName) == 0)
			qit = m_queuedStarts.erase(qit);
		else
			++qit;
	}
	for (size_t li = m_trackedLoops.size(); li > 0; --li)
	{
		const size_t idx = li - 1;
		if (m_trackedLoops[idx].m_event != nullptr
			&& m_trackedLoops[idx].m_event->getEventName().compareNoCase(eventName) == 0)
		{
			m_trackedLoops.erase(m_trackedLoops.begin() + static_cast<std::ptrdiff_t>(idx));
		}
	}
	for (size_t ai = m_ambientStreams.size(); ai > 0; --ai)
	{
		const size_t idx = ai - 1;
		if (m_ambientStreams[idx].m_event != nullptr
			&& m_ambientStreams[idx].m_event->getEventName().compareNoCase(eventName) == 0)
		{
			m_ambientStreams.erase(m_ambientStreams.begin() + static_cast<std::ptrdiff_t>(idx));
		}
	}
	for (size_t vi = m_activeVoices.size(); vi > 0; --vi)
	{
		const size_t idx = vi - 1;
		if (m_activeVoices[idx].m_event != nullptr
			&& m_activeVoices[idx].m_event->getEventName().compareNoCase(eventName) == 0)
		{
			m_activeVoices[idx].m_stopLeavesDormantLoop = FALSE;
			stopAndReleaseVoice(idx, FALSE);
		}
	}
}

//-------------------------------------------------------------------------------------------------
void RA3AudioManager::removeAllDisabledAudio()
{
	for (size_t vi = m_activeVoices.size(); vi > 0; --vi)
	{
		const size_t idx = vi - 1;
		if (m_activeVoices[idx].m_event != nullptr && m_activeVoices[idx].m_event->getVolume() == 0.0f)
		{
			m_activeVoices[idx].m_stopLeavesDormantLoop = FALSE;
			stopAndReleaseVoice(idx, FALSE);
		}
	}
}

//-------------------------------------------------------------------------------------------------
void RA3AudioManager::setSubmixVolume(AudioVolumeSlider slider, Real volume, Bool systemSetting)
{
	if (slider < 0 || slider >= AVS_COUNT || slider == AVS_NONE)
		return;
	const Real v = clamp01(volume);
	if (systemSetting)
		m_submixSystem[slider] = v;
	else
		m_submixScript[slider] = v;
	m_volumeHasChanged = TRUE;

	// Mirror the 3 legacy AudioManager volume channels for callers inspecting getVolume(AudioAffect_*).
	if (slider == AVS_MUSIC)
	{
		if (systemSetting) m_systemMusicVolume = v; else m_scriptMusicVolume = v;
		m_musicVolume = m_systemMusicVolume * m_scriptMusicVolume;
	}
	else if (slider == AVS_SOUNDFX)
	{
		if (systemSetting)
		{
			m_systemSoundVolume = v;
			m_systemSound3DVolume = v;
		}
		else
		{
			m_scriptSoundVolume = v;
			m_scriptSound3DVolume = v;
		}
		m_soundVolume = m_systemSoundVolume * m_scriptSoundVolume;
		m_sound3DVolume = m_systemSound3DVolume * m_scriptSound3DVolume;
	}
	else if (slider == AVS_VOICE)
	{
		if (systemSetting) m_systemSpeechVolume = v; else m_scriptSpeechVolume = v;
		m_speechVolume = m_systemSpeechVolume * m_scriptSpeechVolume;
	}

	if (RA3AudioEngine::duckingOn())
		refreshActiveVoiceSubmixGains();
}

//-------------------------------------------------------------------------------------------------
Real RA3AudioManager::getSubmixVolume(AudioVolumeSlider slider) const
{
	if (slider < 0 || slider >= AVS_COUNT || slider == AVS_NONE)
		return 1.0f;
	return clamp01(m_submixSystem[slider] * m_submixScript[slider]);
}

//-------------------------------------------------------------------------------------------------
Real RA3AudioManager::getEffectiveMovieVolume() const
{
	if (m_muteReasonBits != 0 || !isOn(AudioAffect_Speech))
		return 0.0f;
	if (RA3AudioEngine::duckingOn())
	{
		return clamp01(getSubmixVolume(AVS_MOVIE)
			* SageAudioSettings::get().m_volumeMultiplierFor2DSounds
			* getSubmixDuckMultiplier(AVS_MOVIE));
	}
	return getSubmixVolume(AVS_MOVIE);
}

//-------------------------------------------------------------------------------------------------
void RA3AudioManager::setVolume(Real volume, AudioAffect whichToAffect)
{
	const Bool sys = (whichToAffect & AudioAffect_SystemSetting) != 0;
	if (whichToAffect & AudioAffect_Music)
		setSubmixVolume(AVS_MUSIC, volume, sys);
	if (whichToAffect & (AudioAffect_Sound | AudioAffect_Sound3D))
		setSubmixVolume(AVS_SOUNDFX, volume, sys);
	if (whichToAffect & AudioAffect_Speech)
		setSubmixVolume(AVS_VOICE, volume, sys);
}

//-------------------------------------------------------------------------------------------------
Real RA3AudioManager::getVolume(AudioAffect whichToGet)
{
	if (whichToGet & AudioAffect_Music)
		return getSubmixVolume(AVS_MUSIC);
	if (whichToGet & (AudioAffect_Sound | AudioAffect_Sound3D))
		return getSubmixVolume(AVS_SOUNDFX);
	return getSubmixVolume(AVS_VOICE);
}

//-------------------------------------------------------------------------------------------------
void RA3AudioManager::setListenerPosition(const Coord3D *newListenerPos, const Coord3D *newListenerOrientation)
{
	if (newListenerPos != nullptr)
	{
		m_listenerPosition = *newListenerPos;
		m_volumeMicPos = *newListenerPos;
	}
	if (newListenerOrientation != nullptr)
		m_listenerOrientation = *newListenerOrientation;
}

//-------------------------------------------------------------------------------------------------
const Coord3D *RA3AudioManager::getListenerPosition() const
{
	return &m_volumeMicPos;
}

//-------------------------------------------------------------------------------------------------
void RA3AudioManager::friend_forcePlayAudioEventRTS(const AudioEventRTS *eventToPlay)
{
	if (eventToPlay != nullptr)
		addAudioEvent(eventToPlay);
}

//-------------------------------------------------------------------------------------------------
Real RA3AudioManager::getFileLengthMS(AsciiString strToLoad) const
{
	if (strToLoad.isEmpty())
		return 0.0f;

	// 1. O(1) metadata lookup from loaded SAGE 2.0 AudioFile assets (works in both GUI and -headless without decoding).
	std::string stem;
	if (extractAssetStemFromWavPath(strToLoad.str(), stem))
	{
		Real ms = lookupSageAssetDurationMs(TheSageAssetManager, stem);
		if (ms < 0.0f && TheRauAssetManager != nullptr)
			ms = lookupSageAssetDurationMs(TheRauAssetManager, stem);
		if (ms >= 0.0f)
			return ms;
	}

	// 2. Fallback: open via TheFileSystem and parse RIFF WAV header duration.
	if (TheFileSystem != nullptr)
	{
		if (File *f = TheFileSystem->openFile(strToLoad.str(), File::READ | File::BINARY))
		{
			char *buf = f->readEntireAndClose();
			if (buf != nullptr)
			{
				AILSOUNDINFO info;
				Real ms = 0.0f;
				if (AIL_WAV_info(buf, &info) && info.rate > 0 && info.channels > 0 && info.bits > 0)
				{
					const double bytesPerSampleFrame = static_cast<double>(info.channels) * (static_cast<double>(info.bits) / 8.0);
					if (bytesPerSampleFrame > 0.0)
						ms = static_cast<Real>((static_cast<double>(info.data_len) / bytesPerSampleFrame) * 1000.0 / static_cast<double>(info.rate));
				}
				delete [] buf;
				if (ms > 0.0f)
					return ms;
			}
		}
	}

	// 3. Final fallback if Miles driver is open for non-WAV streams.
	if (!m_headless && m_deviceOpened && m_digitalHandle != nullptr)
	{
		HSTREAM stream = AIL_open_stream(m_digitalHandle, strToLoad.str(), 0);
		if (stream != nullptr)
		{
			long totalMs = 0;
			AIL_stream_ms_position(stream, &totalMs, nullptr);
			AIL_close_stream(stream);
			if (totalMs > 0)
				return static_cast<Real>(totalMs);
		}
	}

	return 0.0f;
}

//-------------------------------------------------------------------------------------------------
void RA3AudioManager::closeAnySamplesUsingFile(const void *fileToClose)
{
	if (fileToClose == nullptr)
		return;
	for (size_t vi = m_activeVoices.size(); vi > 0; --vi)
	{
		const size_t idx = vi - 1;
		if (m_activeVoices[idx].m_fileBuffer == fileToClose)
			stopAndReleaseVoice(idx, FALSE);
	}
}

//-------------------------------------------------------------------------------------------------
RA3AudioDiagnostics RA3AudioManager::getDiagnostics() const
{
	RA3AudioDiagnostics d;
	d.m_cameraPos = m_cameraPos;
	d.m_lookAtPos = m_lookAtPos;
	d.m_volumeMicPos = m_volumeMicPos;
	d.m_panningMicPos = m_panningMicPos;
	d.m_panningMicFacingRad = m_panningMicFacingRad;
	d.m_zoomBoost = m_zoomVolume;
	d.m_zoomFade = m_zoomFade;
	d.m_minGroundEdgeLength = m_minGroundEdgeLength;
	d.m_activeVoices = static_cast<Int>(m_activeVoices.size());
	d.m_trackedLoops = static_cast<Int>(m_trackedLoops.size());
	Int dormant = 0;
	for (size_t i = 0; i < m_trackedLoops.size(); ++i)
		if (!m_trackedLoops[i].m_active)
			++dormant;
	d.m_dormantLoops = dormant;
	d.m_registeredAmbientStreams = static_cast<Int>(m_ambientStreams.size());
	Int playingAmb = 0;
	for (size_t i = 0; i < m_activeVoices.size(); ++i)
		if (m_activeVoices[i].m_isAmbientStream && !m_activeVoices[i].m_fadingOutToStop)
			++playingAmb;
	d.m_playingAmbientStreams = playingAmb;
	d.m_culledOnAddCount = m_culledOnAddCount;
	d.m_culledInFlightCount = m_culledInFlightCount;
	d.m_shroudCulledCount = m_shroudCulledCount;
	d.m_loopWakeCount = m_loopWakeCount;
	d.m_loopSleepCount = m_loopSleepCount;
	d.m_animSoundPlayedCount = m_animSoundPlayedCount;
	d.m_animSoundCulledCount = m_animSoundCulledCount;
	d.m_activeMovieCount = m_activeMovieCount;
	for (Int i = 0; i < AVS_COUNT; ++i)
		d.m_duckMultiplier[i] = getSubmixDuckMultiplier(static_cast<AudioVolumeSlider>(i));
	return d;
}

//-------------------------------------------------------------------------------------------------
Bool RA3AudioManager::getVoiceSnapshotByHandle(AudioHandle handle, RA3AudioVoiceSnapshot &out) const
{
	out = RA3AudioVoiceSnapshot();
	if (handle < AHSV_FirstHandle)
		return FALSE;

	for (size_t i = 0; i < m_activeVoices.size(); ++i)
	{
		const ActiveVoice &v = m_activeVoices[i];
		if (v.m_handle == handle && v.m_event != nullptr)
		{
			out.m_found = TRUE;
			out.m_isPlaying = TRUE;
			out.m_isAmbientStream = v.m_isAmbientStream;
			out.m_isGatedQuiet = v.m_gatedQuiet;
			out.m_handle = v.m_handle;
			out.m_eventName = v.m_event->getEventName();
			resolveEventPosition(const_cast<DynamicAudioEventRTS *>(v.m_event.Peek()), out.m_position);
			out.m_distanceFactor = v.m_lastDistanceFactor;
			out.m_perceptualVolume = v.m_lastPerceptualVolume;
			out.m_fadeFactor = v.m_fadeFactor;
			out.m_finalGain = v.m_lastGain;
			out.m_pan = v.m_lastPan;
			out.m_lowPassCutoffHz = v.m_lowPassCutoffHz;
			return TRUE;
		}
	}

	for (size_t i = 0; i < m_trackedLoops.size(); ++i)
	{
		const TrackedLoop &tl = m_trackedLoops[i];
		if (tl.m_handle == handle && tl.m_event != nullptr)
		{
			out.m_found = TRUE;
			out.m_isPlaying = FALSE;
			out.m_isDormantLoop = TRUE;
			out.m_isShroudCulled = tl.m_shroudCulled;
			out.m_handle = tl.m_handle;
			out.m_eventName = tl.m_event->getEventName();
			DynamicAudioEventRTS *ev = const_cast<DynamicAudioEventRTS *>(tl.m_event.Peek());
			resolveEventPosition(ev, out.m_position);
			out.m_perceptualVolume = calcPerceptualVolume(ev, nullptr, &out.m_distanceFactor);
			out.m_fadeFactor = 0.0f;
			out.m_finalGain = 0.0f;
			out.m_pan = ev->isPositionalAudio() ? calcStereoPan(out.m_position) : 0.5f;
			return TRUE;
		}
	}

	for (size_t i = 0; i < m_ambientStreams.size(); ++i)
	{
		const TrackedAmbientStream &as = m_ambientStreams[i];
		if (as.m_handle == handle && as.m_event != nullptr)
		{
			out.m_found = TRUE;
			out.m_isPlaying = FALSE;
			out.m_isAmbientStream = TRUE;
			out.m_handle = as.m_handle;
			out.m_eventName = as.m_event->getEventName();
			DynamicAudioEventRTS *ev = const_cast<DynamicAudioEventRTS *>(as.m_event.Peek());
			resolveEventPosition(ev, out.m_position);
			out.m_perceptualVolume = as.m_evalVolume;
			out.m_fadeFactor = 0.0f;
			out.m_finalGain = 0.0f;
			out.m_pan = ev->isPositionalAudio() ? calcStereoPan(out.m_position) : 0.5f;
			return TRUE;
		}
	}

	return FALSE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3AudioManager::getVoiceSnapshotByName(const AsciiString &eventName, RA3AudioVoiceSnapshot &out) const
{
	out = RA3AudioVoiceSnapshot();
	if (eventName.isEmpty())
		return FALSE;
	for (size_t i = 0; i < m_activeVoices.size(); ++i)
	{
		if (m_activeVoices[i].m_event != nullptr
			&& m_activeVoices[i].m_event->getEventName().compareNoCase(eventName) == 0)
			return getVoiceSnapshotByHandle(m_activeVoices[i].m_handle, out);
	}
	for (size_t i = 0; i < m_trackedLoops.size(); ++i)
	{
		if (m_trackedLoops[i].m_event != nullptr
			&& m_trackedLoops[i].m_event->getEventName().compareNoCase(eventName) == 0)
			return getVoiceSnapshotByHandle(m_trackedLoops[i].m_handle, out);
	}
	for (size_t i = 0; i < m_ambientStreams.size(); ++i)
	{
		if (m_ambientStreams[i].m_event != nullptr
			&& m_ambientStreams[i].m_event->getEventName().compareNoCase(eventName) == 0)
			return getVoiceSnapshotByHandle(m_ambientStreams[i].m_handle, out);
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
void RA3AudioManager::setTestCameraOverride(
	const Coord3D &cameraPos,
	const Coord3D &lookAtPos,
	const Coord3D groundCorners[4],
	Bool hasCorners)
{
	m_hasTestCameraOverride = TRUE;
	m_testCameraPos = cameraPos;
	m_testLookAtPos = lookAtPos;
	m_testHasGroundCorners = hasCorners;
	if (hasCorners && groundCorners != nullptr)
	{
		for (Int i = 0; i < 4; ++i)
			m_testGroundCorners[i] = groundCorners[i];
	}
	updateMicrophonesAndZoom();
}

//-------------------------------------------------------------------------------------------------
void RA3AudioManager::clearTestCameraOverride()
{
	m_hasTestCameraOverride = FALSE;
	m_testHasGroundCorners = FALSE;
}
