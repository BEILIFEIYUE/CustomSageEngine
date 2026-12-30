// ---------------------------------------------------------------------------
// SageAudioSettings.h -- Binary AudioSettings ("TheAudioSettings") and AudioLOD
// ("High" / "Low") asset loader + device-independent RA3AudioEngine bridge for
// Red Alert 3 and Uprising (Schemas/Includes/AudioSettings.xsd; ra3_1.12.game:
// 0x5B0F80 TheAudioSettings, 0x5B0F90 MicrophoneSettings[0..2], 0x4FEF80 AudioLOD,
// 0xBEBDE0 SageAudioManager).
// ---------------------------------------------------------------------------

#pragma once

#include "Common/AsciiString.h"
#include "Common/AudioEventInfo.h"
#include "Common/GameAudio.h"
#include "Common/GameType.h"

#include <vector>

class SageAssetManager;
struct AudioSettings;

struct SageMicrophoneSettings
{
	Real m_preferredFractionCameraToGround = 0.90f;		///< +4: MicrophonePreferredFractionCameraToGround (RA3 XML: 0.86)
	Real m_volumeMicPullTowardsLookAt = 0.50f;			///< +8: VolumeMicrophonePullTowardsTerrainLookAtPointPercent (RA3 XML: 1.00)
	Real m_panningMicPullTowardsLookAt = 0.50f;			///< +12: PanningMicrophonePullTowardsTerrainLookAtPointPercent (RA3 XML: 0.35)
	Real m_minDistToCamera = 100.0f;					///< +16: MicrophoneMinDistanceToCamera (RA3 XML: 100)
	Real m_maxDistToCamera = 300.0f;					///< +20: MicrophoneMaxDistanceToCamera (RA3 XML: 300)
	Real m_zoomMinDistance = 100.0f;					///< +24: ZoomMinDistance (RA3 XML: 130)
	Real m_zoomMaxDistance = 300.0f;					///< +28: ZoomMaxDistance (RA3 XML: 425)
	Real m_zoomSoundVolumePercentageAmount = 0.20f;		///< +32: ZoomSoundVolumePercentageAmount (RA3 XML: 0.20)
	Real m_zoomFadeDistanceForMaxEffect = 0.0f;			///< +36: ZoomFadeDistanceForMaxEffect (RA3 XML: 200)
	Real m_zoomFadeZeroEffectEdgeLength = 0.0f;			///< +40: ZoomFadeZeroEffectEdgeLength (RA3 XML: 260)
	Real m_zoomFadeFullEffectEdgeLength = 0.0f;			///< +44: ZoomFadeFullEffectEdgeLength (RA3 XML: 135)
};

class SageAudioSettings
{
public:
	enum MicrophoneMode
	{
		MIC_TACTICAL = 0,		///< 0x5B0F90(0) -> +216 TacticalMicSettings
		MIC_LIVING_WORLD = 1,	///< 0x5B0F90(1) -> +264 LivingWorldMicSettings
		MIC_SHELL = 2,			///< 0x5B0F90(2) -> +312 ShellMicSettings
		MIC_MODE_COUNT = 3
	};

	static SageAudioSettings &get();

	void load(SageAssetManager *mgr);
	Bool isLoaded() const { return m_loaded; }

	/// Populates neutral AudioSettings fields (for Options UI / cache footprint queries) without reading INI files.
	void populateEngineAudioSettings(AudioSettings &out) const;

	const SageMicrophoneSettings &micSettings(MicrophoneMode mode) const
	{
		const Int idx = (mode >= MIC_TACTICAL && mode < MIC_MODE_COUNT) ? (Int)mode : 0;
		return m_mic[idx];
	}

	Int m_audioFootprintInBytes = 4194304;				///< AudioFootprintInBytes (RA3 XML: 8388608)
	Real m_minOcclusion = 0.0f;							///< +20: MinOcclusion
	Real m_delayPriorToPlayingToReadSoundFile = 1.0f;	///< +24: DelayPriorToPlayingToReadSoundFile (s)
	Real m_readAheadTime = 3.0f;						///< +28: ReadAheadTime (s)
	Real m_queueAheadTime = 0.5f;						///< +36: QueueAheadTime (s)
	Real m_volumeToGainConversionFactor = 1.66667f;		///< +60: VolumeToGainConversionFactor (0x50EE40 powf exponent, RA3 XML: 1.6667)

	Real m_defaultSoundVolume = 0.80f;					///< +68: DefaultSoundVolume (RA3 XML: 0.75)
	Real m_defaultVoiceVolume = 0.80f;					///< +72: DefaultVoiceVolume (RA3 XML: 0.70)
	Real m_defaultMusicVolume = 0.80f;					///< +76: DefaultMusicVolume (RA3 XML: 0.50)
	Real m_defaultMovieVolume = 0.80f;					///< +80: DefaultMovieVolume (RA3 XML: 0.70)
	Real m_defaultAmbientVolume = 0.80f;				///< +84: DefaultAmbientVolume (RA3 XML: 0.60)

	Real m_panRadiusScaleValue = 1.0f;					///< +92: PanRadiusScaleValue (0x4FF660, RA3 XML: 900.0)
	Real m_panSize = 1.0f;								///< +96: PanSize (0x50F030, RA3 XML: 0.75)
	Real m_minSampleVolume = 0.0001f;					///< +100: MinSampleVolume (0x509BB0 / 0x515F10, RA3 XML: 0.02)
	Real m_timeToFadeAudio = 1.0f;						///< +108: TimeToFadeAudio (s, 0x50F770 / 0x515F10, RA3 XML: 2.0)
	Int m_ambientStreamHysteresisVolume = 5;			///< +112: AmbientStreamHysteresisVolume (SageInt, 0x515F10 * 0.01f, RA3 XML: 10 -> 0.10)
	Real m_volumeMultiplierFor2DSounds = 1.0f;			///< +116: VolumeMultiplierFor2DSounds (RA3 XML: 1.0)
	Real m_volumeMultiplierFor3DSounds = 1.0f;			///< +120: VolumeMultiplierFor3DSounds (RA3 XML: 1.0)
	Real m_minVolumeBeforeFade = 0.10f;					///< +160: MinVolumeBeforeFade (0x509BB0 / 0x50EE40, RA3 XML: 0.10)
	Real m_maxVolumeBeforeFade = 0.20f;					///< +164: MaxVolumeBeforeFade (0x50EE40, RA3 XML: 0.20)
	Bool m_suppressOcclusion = FALSE;					///< +380: SuppressOcclusion (0x4FF440)

	// AudioLOD (0x4FEF80 / 0x515F10; High LOD defaults on modern x64)
	Int m_maxVoices = 36;								///< AudioLOD.MaxVoices (High: 36, Low: 20)
	Int m_maximumAmbientStreams = 2;					///< AudioLOD.MaximumAmbientStreams (High: 2, Low: 1)
	Int m_outputBitRate = 44100;						///< AudioLOD.OutputBitRate (High: 44100, Low: 22050)
	Bool m_allowReverb = TRUE;							///< AudioLOD.AllowReverb (High: true, Low: false)

	SageMicrophoneSettings m_mic[MIC_MODE_COUNT];
	std::vector<AudioVolumeSliderMultiplierEntry> m_volumeSliderMultipliersForMovie;	///< +208/+212: VolumeSliderMultiplierForMovie (0x4FE2F0)

private:
	Bool m_loaded = FALSE;
};

struct RA3AudioVoiceSnapshot
{
	Bool m_found = FALSE;
	Bool m_isPlaying = FALSE;
	Bool m_isDormantLoop = FALSE;
	Bool m_isAmbientStream = FALSE;
	Bool m_isGatedQuiet = FALSE;
	Bool m_isShroudCulled = FALSE;
	AudioHandle m_handle = 0;
	AsciiString m_eventName;
	Coord3D m_position = { 0.0f, 0.0f, 0.0f };
	Real m_distanceFactor = 1.0f;
	Real m_perceptualVolume = 0.0f;
	Real m_fadeFactor = 1.0f;
	Real m_finalGain = 0.0f;
	Real m_pan = 0.5f;
	Real m_lowPassCutoffHz = 96000.0f;
};

struct RA3AudioDiagnostics
{
	Coord3D m_cameraPos = { 0.0f, 0.0f, 0.0f };
	Coord3D m_lookAtPos = { 0.0f, 0.0f, 0.0f };
	Coord3D m_volumeMicPos = { 0.0f, 0.0f, 0.0f };
	Coord3D m_panningMicPos = { 0.0f, 0.0f, 0.0f };
	Real m_panningMicFacingRad = 0.0f;
	Real m_zoomBoost = 1.0f;
	Real m_zoomFade = 0.0f;
	Real m_minGroundEdgeLength = 0.0f;
	Int m_activeVoices = 0;
	Int m_trackedLoops = 0;
	Int m_dormantLoops = 0;
	Int m_registeredAmbientStreams = 0;
	Int m_playingAmbientStreams = 0;
	UnsignedInt m_culledOnAddCount = 0;
	UnsignedInt m_culledInFlightCount = 0;
	UnsignedInt m_shroudCulledCount = 0;
	UnsignedInt m_loopWakeCount = 0;
	UnsignedInt m_loopSleepCount = 0;
	UnsignedInt m_animSoundPlayedCount = 0;
	UnsignedInt m_animSoundCulledCount = 0;
	Int m_activeMovieCount = 0;
	Real m_duckMultiplier[AVS_COUNT] = { 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f };
};

namespace RA3AudioEngine
{

struct Bridge
{
	void *m_instance = nullptr;
	void (*m_setSubmixVolume)(void *self, AudioVolumeSlider slider, Real volume, Bool systemSetting) = nullptr;
	Real (*m_getSubmixVolume)(const void *self, AudioVolumeSlider slider) = nullptr;
	Real (*m_getSubmixDuckMultiplier)(const void *self, AudioVolumeSlider slider) = nullptr;
	void (*m_notifyMovieAudioStarted)(void *self) = nullptr;
	void (*m_notifyMovieAudioStopped)(void *self) = nullptr;
	RA3AudioDiagnostics (*m_getDiagnostics)(const void *self) = nullptr;
	Bool (*m_getVoiceByHandle)(const void *self, AudioHandle handle, RA3AudioVoiceSnapshot &out) = nullptr;
	Bool (*m_getVoiceByName)(const void *self, const AsciiString &name, RA3AudioVoiceSnapshot &out) = nullptr;
	void (*m_setTestCamera)(void *self, const Coord3D &cam, const Coord3D &lookAt, const Coord3D corners[4], Bool hasCorners) = nullptr;
	void (*m_clearTestCamera)(void *self) = nullptr;
	void (*m_noteAnimPlayed)(void *self) = nullptr;
	void (*m_noteAnimCulled)(void *self) = nullptr;
};

/// Returns TRUE when SAGE 2.0 Red Alert 3 / Uprising should instantiate RA3AudioManager (GGC_RA3_AUDIO_ENGINE_OLD != 1).
Bool shouldUseDecoupledEngine();

/// Returns TRUE when retail 1.12 submix ducking & exemption is active (shouldUseDecoupledEngine() && GGC_RA3_AUDIO_DUCKING_OLD != 1).
Bool duckingOn();

/// Returns TRUE when TheAudio is currently an active RA3AudioManager / RA3AudioManagerDummy instance.
Bool isActive();

void registerBridge(const Bridge *bridge);
void unregisterBridge(const void *instance);

void setSubmixVolume(AudioVolumeSlider slider, Real volume, Bool systemSetting);
Real getSubmixVolume(AudioVolumeSlider slider);
Real getSubmixDuckMultiplier(AudioVolumeSlider slider);
void notifyMovieAudioStarted();
void notifyMovieAudioStopped();
RA3AudioDiagnostics getDiagnostics();
Bool getVoiceSnapshotByHandle(AudioHandle handle, RA3AudioVoiceSnapshot &out);
Bool getVoiceSnapshotByName(const AsciiString &eventName, RA3AudioVoiceSnapshot &out);
void setTestCameraOverride(const Coord3D &cameraPos, const Coord3D &lookAtPos, const Coord3D groundCorners[4], Bool hasCorners);
void clearTestCameraOverride();
void noteAnimationSoundPlayed();
void noteAnimationSoundCulled();

} // namespace RA3AudioEngine
