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
// RA3AudioManager.h -- Standalone SAGE 2.0 (Red Alert 3 / Uprising) low-level
// audio engine decoupled from Generals Zero Hour's AudioManager/SoundManager/
// MilesAudioManager (ra3_1.12.game: SageAudioManager vtable 0xBEBDE0, update
// 0x518C30, dual-microphone 0x500E10, 3D zoom boost 0x4FE480, stereo panning
// 0x4FF660, linear distance & zoomed-in offscreen attenuation 0x4FEB30/0x5B4260,
// audio gate expansion & pow(vol, 1.6667) gain 0x50EE40/0x50F770, canPlayNow &
// shroud/in-flight culling 0x509BB0/0x4FF920/0x50CD50, dormant 3D loops
// 0x510120/0x513320/0x50DCB0/0x5117D0, and Top-2 AmbientStreams 0x515F10).
// ---------------------------------------------------------------------------

#pragma once

#include "Common/AsciiString.h"
#include "Common/AudioEventInfo.h"
#include "Common/GameAudio.h"
#include "Common/SageSettings/SageAudioSettings.h"
#include "mss/mss.h"
#include "WWLib/mutex.h"

#include <list>
#include <map>
#include <string>
#include <vector>

class DynamicAudioEventRTS;

class RA3AudioManager : public AudioManager
{
public:
	explicit RA3AudioManager(Bool headless = FALSE);
	virtual ~RA3AudioManager() override;

	/// Returns TRUE when the decoupled RA3/Uprising SAGE 2.0 audio engine is active (CSE_RA3_AUDIO_ENGINE_OLD != 1).
	static Bool ra3AudioEngineOn();

	/// Returns the active RA3AudioManager instance when TheAudio is a RA3AudioManager, else nullptr.
	static RA3AudioManager *tryGet();

#if defined(RTS_DEBUG)
	virtual void audioDebugDisplay(DebugDisplayInterface *dd, void *userData, FILE *fp = nullptr) override;
#endif

	// SubsystemInterface
	virtual void init() override;
	virtual void postProcessLoad() override;
	virtual void reset() override;
	virtual void update() override;

	// Playback control
	virtual void stopAudio(AudioAffect which) override;
	virtual void pauseAudio(AudioAffect which) override;
	virtual void resumeAudio(AudioAffect which) override;
	virtual void pauseAmbient(Bool shouldPause) override;

	virtual AudioHandle addAudioEvent(const AudioEventRTS *eventToAdd) override;
	virtual void removeAudioEvent(AudioHandle audioEvent) override;
	virtual void killAudioEventImmediately(AudioHandle audioEvent) override;
	virtual void processRequestList() override;
	virtual Bool isCurrentlyPlaying(AudioHandle handle) override;

	// Music tracks (RA3 uses RA3Music / PathMusic via Sage::setMusicOutput)
	virtual AsciiString nextMusicTrack() override;
	virtual AsciiString prevMusicTrack() override;
	virtual Bool isMusicPlaying() const override;
	virtual Bool hasMusicTrackCompleted(const AsciiString &trackName, Int numberOfTimes) const override;

	// Device lifecycle
	virtual void openDevice() override;
	virtual void closeDevice() override;
	virtual void *getDevice() override { return m_digitalHandle; }
	virtual void notifyOfAudioCompletion(uintptr_t audioCompleted, UnsignedInt flags) override;

	// Provider / speaker queries
	virtual UnsignedInt getProviderCount() const override { return 1; }
	virtual AsciiString getProviderName(UnsignedInt providerNum) const override;
	virtual UnsignedInt getProviderIndex(AsciiString providerName) const override { return 0; }
	virtual void selectProvider(UnsignedInt providerNdx) override {}
	virtual void unselectProvider() override {}
	virtual UnsignedInt getSelectedProvider() const override { return 0; }
	virtual void setSpeakerType(UnsignedInt speakerType) override { m_speakerType = speakerType; }
	virtual UnsignedInt getSpeakerType() override { return m_speakerType; }

	// Channel pool counts
	virtual UnsignedInt getNum2DSamples() const override { return (UnsignedInt)m_maxVoicePoolSize; }
	virtual UnsignedInt getNum3DSamples() const override { return (UnsignedInt)m_maxVoicePoolSize; }
	virtual UnsignedInt getNumStreams() const override { return (UnsignedInt)m_maxStreamCount; }
	virtual UnsignedInt getNumAvailable2DSamples() const override;
	virtual UnsignedInt getNumAvailable3DSamples() const override;

	// Limit / priority queries
	virtual Bool doesViolateLimit(AudioEventRTS *event) const override;
	virtual Bool isPlayingLowerPriority(AudioEventRTS *event) const override;
	virtual Bool isPlayingAlready(AudioEventRTS *event) const override;
	virtual Bool isObjectPlayingVoice(UnsignedInt objID) const override;

	virtual void adjustVolumeOfPlayingAudio(AsciiString eventName, Real newVolume) override;
	virtual void removePlayingAudio(AsciiString eventName) override;
	virtual void removeAllDisabledAudio() override;

	// Volumes (5 RA3 submixes: SOUNDFX, VOICE, MUSIC, AMBIENT, MOVIE + NONE)
	virtual void setVolume(Real volume, AudioAffect whichToAffect) override;
	virtual Real getVolume(AudioAffect whichToGet) override;
	void setSubmixVolume(AudioVolumeSlider slider, Real volume, Bool systemSetting);
	Real getSubmixVolume(AudioVolumeSlider slider) const;
	Real getSubmixDuckMultiplier(AudioVolumeSlider slider) const;
	void notifyMovieAudioStarted();
	void notifyMovieAudioStopped();
	Real getEffectiveMovieVolume() const;

	// Listener (0x4FCBB0 returns Volume Microphone position)
	virtual void setListenerPosition(const Coord3D *newListenerPos, const Coord3D *newListenerOrientation) override;
	virtual const Coord3D *getListenerPosition() const override;
	const Coord3D &getPanningMicrophonePosition() const { return m_panningMicPos; }

	virtual void *getHandleForBink() override { return nullptr; }
	virtual void releaseHandleForBink() override {}
	virtual void friend_forcePlayAudioEventRTS(const AudioEventRTS *eventToPlay) override;

	virtual void setPreferredProvider(AsciiString providerNdx) override { m_prefProvider = providerNdx; }
	virtual void setPreferredSpeaker(AsciiString speakerType) override { m_prefSpeaker = speakerType; }

	virtual Real getFileLengthMS(AsciiString strToLoad) const override;
	virtual void closeAnySamplesUsingFile(const void *fileToClose) override;

	// Diagnostic & deterministic scenario verification hooks
	RA3AudioDiagnostics getDiagnostics() const;
	Bool getVoiceSnapshotByHandle(AudioHandle handle, RA3AudioVoiceSnapshot &out) const;
	Bool getVoiceSnapshotByName(const AsciiString &eventName, RA3AudioVoiceSnapshot &out) const;
	void setTestCameraOverride(const Coord3D &cameraPos, const Coord3D &lookAtPos, const Coord3D groundCorners[4], Bool hasCorners);
	void clearTestCameraOverride();
	void noteAnimationSoundPlayed() { ++m_animSoundPlayedCount; }
	void noteAnimationSoundCulled() { ++m_animSoundCulledCount; }

protected:
	virtual void setDeviceListenerPosition() override {}

private:
	struct CachedSampleBuffer
	{
		char *m_pcmData = nullptr;
		UnsignedInt m_byteSize = 0;
		Int m_refCount = 0;
		Bool m_milesAllocated = FALSE;
		UnsignedInt m_lastUseTick = 0;
		UnsignedInt m_lastReleaseMs = 0;
	};

	struct ActiveVoice
	{
		AudioHandle m_handle = 0;
		RefCountPtr<DynamicAudioEventRTS> m_event;
		HSAMPLE m_sample = nullptr;
		HSTREAM m_stream = nullptr;
		AsciiString m_cachedFileKey;
		const void *m_fileBuffer = nullptr;
		Bool m_isPositional = FALSE;
		Bool m_isLooping = FALSE;
		Bool m_isAmbientStream = FALSE;
		Bool m_paused = FALSE;
		Bool m_gatedQuiet = FALSE;			///< 0x50EE40: perceptual volume fell below MinVolumeBeforeFade (0.10)
		Bool m_fadingIn = FALSE;			///< 0x50F770: fading toward 1.0 over TimeToFadeAudio
		Bool m_fadingOutToStop = FALSE;		///< 0x50DCB0 / AC_FADE_ON_KILL: fading toward 0.0 then stopping
		Bool m_stopLeavesDormantLoop = FALSE;
		Real m_fadeFactor = 1.0f;			///< 0.0 .. 1.0 envelope
		Real m_lastDistanceFactor = 1.0f;
		Real m_lastPerceptualVolume = 0.0f;
		Real m_lastGain = 0.0f;
		Real m_lastPan = 0.5f;
		Real m_lowPassCutoffHz = 96000.0f;
		UnsignedInt m_startTimeMs = 0;
		Real m_nonInterruptibleMs = 0.0f;
		Real m_virtualRemainingMs = 0.0f;	///< Headless one-shot portion timer
	};

	struct TrackedLoop
	{
		AudioHandle m_handle = 0;
		RefCountPtr<DynamicAudioEventRTS> m_event;
		Bool m_active = FALSE;
		Bool m_shroudCulled = FALSE;
	};

	struct TrackedAmbientStream
	{
		AudioHandle m_handle = 0;
		RefCountPtr<DynamicAudioEventRTS> m_event;
		Bool m_playing = FALSE;
		Bool m_removing = FALSE;
		Real m_evalVolume = 0.0f;
	};

	struct QueuedStart
	{
		AudioHandle m_handle = 0;
		RefCountPtr<DynamicAudioEventRTS> m_event;
		Real m_delayRemainingMs = 0.0f;
	};

	// Dual-microphone & frustum update (0x500E10, 0x4FE480)
	void updateMicrophonesAndZoom();
	Bool synthesizeHeadlessCamera(Coord3D &outCamPos, Coord3D &outLookAt, Coord3D outCorners[4]) const;
	Bool isPointInsideGroundViewPolygon(const Coord3D &pos) const;
	Real distanceSqToGroundViewPolygon(const Coord3D &pos) const;

	// Owner / position / shroud helpers (0x5B3A10, 0x5B3B20, 0x5B37F0, 0x5B3920, 0x4FF920)
	Bool resolveEventPosition(DynamicAudioEventRTS *event, Coord3D &outPos) const;
	Bool isEventOwnerDead(const DynamicAudioEventRTS *event) const;
	Bool isEventOwnerMuted(const DynamicAudioEventRTS *event) const;
	Real calcEffectiveBaseVolume(const DynamicAudioEventRTS *event) const;
	Real calcEffectiveMinVolume(const DynamicAudioEventRTS *event) const;
	Bool isEventShrouded(const DynamicAudioEventRTS *event, const Coord3D &pos) const;

	// Attenuation, panning, low-pass & submix math (0x4FEB30, 0x5B4260, 0x50EE40, 0x4FF660, 0x4FF440, 0x503980)
	Real calcLinearDistanceFactor(const DynamicAudioEventRTS *event, const Coord3D &pos) const;
	Real calcPerceptualVolume(DynamicAudioEventRTS *event, const Coord3D *knownPos = nullptr, Real *outDistFactor = nullptr) const;
	Real calcSubmixMultiplier(const AudioEventInfo *info, Bool isPositional, const AsciiString &eventName) const;
	Real calcStereoPan(const Coord3D &pos) const;
	Real calcLowPassCutoffHz(const AudioEventInfo *info, const Coord3D &pos, Real distFactor) const;

	// Gate & voice pool management (0x509BB0, 0x507E90, 0x508550, 0x4FEF80, 0x50CD50, 0x513320, 0x515F10)
	Bool canPlayNow(DynamicAudioEventRTS *event, Bool *outShroudCulled, AudioHandle *outKillHandle) const;
	Bool checkLimitAndInterrupt(AudioEventRTS *event, AudioHandle *outKillHandle) const;
	ActiveVoice *findPreemptableVoice(AudioPriority incomingPriority);
	Bool startVoiceForEvent(RefCountPtr<DynamicAudioEventRTS> event, AudioHandle handle, Bool fadeInOnStart, Bool isAmbientStream);
	Bool startCurrentPortionOnVoice(ActiveVoice &voice);
	void applyVoiceMix(ActiveVoice &voice, Real dtSec);
	void refreshActiveVoiceSubmixGains();
	void stopAndReleaseVoice(size_t index, Bool allowDecay);
	void processCompletedCallbacks();
	void updateQueuedStarts(Real dtMs);
	void updateActiveVoices(Real dtSec, Real dtMs);
	void updateTrackedLoops();
	void updateAmbientStreams();

	// Sample buffer cache
	const void *acquireSampleBuffer(const AsciiString &filename, const AudioEventInfo *info, AsciiString &outKey);
	void releaseSampleBuffer(const AsciiString &key);
	void evictUnusedSampleBuffers(UnsignedInt maxBytes);
	void clearSampleCache();

	static void AILCALLBACK onMilesSampleCompleted(HSAMPLE sample);
	static void AILCALLBACK onMilesStreamCompleted(HSTREAM stream);

	Bool m_headless = FALSE;
	Bool m_deviceOpened = FALSE;
	Bool m_closingDevice = FALSE;
	Bool m_milesLoaded = FALSE;
	Bool m_ambientPaused = FALSE;
	Int m_activeMovieCount = 0;
	HDIGDRIVER m_digitalHandle = nullptr;
	UnsignedInt m_speakerType = 0;
	AsciiString m_prefProvider;
	AsciiString m_prefSpeaker;
	Int m_maxVoicePoolSize = 36;
	Int m_maxStreamCount = 6;
	UnsignedInt m_lastUpdateMs = 0;
	UnsignedInt m_cacheUseCounter = 0;
	UnsignedInt m_cachedSampleBytes = 0;

	// 5 RA3 submix sliders + NONE (0=SOUNDFX, 1=VOICE, 2=MUSIC, 3=AMBIENT, 4=MOVIE, 5=NONE)
	Real m_submixSystem[AVS_COUNT];
	Real m_submixScript[AVS_COUNT];

	// Dual-microphone & view polygon state (0x500E10, 0x4FE480)
	Coord3D m_cameraPos = { 0.0f, 0.0f, 0.0f };
	Coord3D m_lookAtPos = { 0.0f, 0.0f, 0.0f };
	Coord3D m_volumeMicPos = { 0.0f, 0.0f, 0.0f };
	Coord3D m_panningMicPos = { 0.0f, 0.0f, 0.0f };
	Real m_panningMicFacingRad = 0.0f;
	Real m_zoomFade = 0.0f;
	Real m_minGroundEdgeLength = 0.0f;
	Bool m_hasGroundPolygon = FALSE;
	Coord3D m_groundCorners[4];

	Bool m_hasTestCameraOverride = FALSE;
	Coord3D m_testCameraPos = { 0.0f, 0.0f, 0.0f };
	Coord3D m_testLookAtPos = { 0.0f, 0.0f, 0.0f };
	Bool m_testHasGroundCorners = FALSE;
	Coord3D m_testGroundCorners[4];

	std::vector<HSAMPLE> m_freeSamples;
	std::vector<ActiveVoice> m_activeVoices;
	std::vector<TrackedLoop> m_trackedLoops;
	std::vector<TrackedAmbientStream> m_ambientStreams;
	std::list<QueuedStart> m_queuedStarts;
	std::map<std::string, CachedSampleBuffer> m_sampleCache;

	struct CompletedHandle
	{
		uintptr_t m_handle = 0;
		Bool m_isStream = FALSE;
	};
	std::vector<CompletedHandle> m_completedHandles;
	CriticalSectionClass m_completedCS;

	// Diagnostic counters
	mutable UnsignedInt m_culledOnAddCount = 0;
	UnsignedInt m_culledInFlightCount = 0;
	mutable UnsignedInt m_shroudCulledCount = 0;
	UnsignedInt m_loopWakeCount = 0;
	UnsignedInt m_loopSleepCount = 0;
	UnsignedInt m_animSoundPlayedCount = 0;
	UnsignedInt m_animSoundCulledCount = 0;
};

class RA3AudioManagerDummy : public RA3AudioManager
{
public:
	RA3AudioManagerDummy() : RA3AudioManager(TRUE) {}
};
