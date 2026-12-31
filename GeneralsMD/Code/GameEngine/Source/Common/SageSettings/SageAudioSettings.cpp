// SageAudioSettings.cpp -- see SageAudioSettings.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/SageSettings/SageAudioSettings.h"

#include "Common/AudioSettings.h"
#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "Common/CustomSageRules.h"
#include "Common/SageAssetManager.h"
#include "Common/SageGame.h"
#include "Common/SageSettings/SageSettingsSource.h"
#include "Common/SageTokenized.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameNetwork/GameInfo.h"

#include <cstdlib>
#include <cstring>

namespace
{

static RA3AudioEngine::Bridge s_bridge;

void readMicSettings(const Sage::TokenObject &t, SageMicrophoneSettings &out)
{
	if (!t.valid())
		return;
	out.m_preferredFractionCameraToGround =
		t.getFloat("MicrophonePreferredFractionCameraToGround", out.m_preferredFractionCameraToGround);
	out.m_volumeMicPullTowardsLookAt =
		t.getFloat("VolumeMicrophonePullTowardsTerrainLookAtPoint", out.m_volumeMicPullTowardsLookAt);
	out.m_panningMicPullTowardsLookAt =
		t.getFloat("PanningMicrophonePullTowardsTerrainLookAtPoint", out.m_panningMicPullTowardsLookAt);
	out.m_minDistToCamera = t.getFloat("MicrophoneMinDistanceToCamera", out.m_minDistToCamera);
	out.m_maxDistToCamera = t.getFloat("MicrophoneMaxDistanceToCamera", out.m_maxDistToCamera);
	out.m_zoomMinDistance = t.getFloat("ZoomMinDistance", out.m_zoomMinDistance);
	out.m_zoomMaxDistance = t.getFloat("ZoomMaxDistance", out.m_zoomMaxDistance);
	out.m_zoomSoundVolumePercentageAmount =
		t.getFloat("ZoomSoundVolumePercentageAmount", out.m_zoomSoundVolumePercentageAmount);
	out.m_zoomFadeDistanceForMaxEffect =
		t.getFloat("ZoomFadeDistanceForMaxEffect", out.m_zoomFadeDistanceForMaxEffect);
	out.m_zoomFadeZeroEffectEdgeLength =
		t.getFloat("ZoomFadeZeroEffectEdgeLength", out.m_zoomFadeZeroEffectEdgeLength);
	out.m_zoomFadeFullEffectEdgeLength =
		t.getFloat("ZoomFadeFullEffectEdgeLength", out.m_zoomFadeFullEffectEdgeLength);
}

} // namespace

SageAudioSettings &SageAudioSettings::get()
{
	static SageAudioSettings s_settings;
	return s_settings;
}

void SageAudioSettings::load(SageAssetManager *mgr)
{
	*this = SageAudioSettings();
	if (mgr == nullptr)
		return;

	const SageSettingsSource s(mgr, "AudioSettings", "TheAudioSettings", TRUE);
	if (!s.isValid())
		return;

	m_loaded = TRUE;
	m_audioFootprintInBytes = s.integer("AudioFootprintInBytes", m_audioFootprintInBytes);
	m_minOcclusion = s.real("MinOcclusion", m_minOcclusion);
	m_delayPriorToPlayingToReadSoundFile =
		s.real("DelayPriorToPlayingToReadSoundFile", m_delayPriorToPlayingToReadSoundFile);
	m_readAheadTime = s.real("ReadAheadTime", m_readAheadTime);
	m_queueAheadTime = s.real("QueueAheadTime", m_queueAheadTime);
	m_volumeToGainConversionFactor =
		s.real("VolumeToGainConversionFactor", m_volumeToGainConversionFactor);

	m_defaultSoundVolume = s.real("DefaultSoundVolume", m_defaultSoundVolume);
	m_defaultVoiceVolume = s.real("DefaultVoiceVolume", m_defaultVoiceVolume);
	m_defaultMusicVolume = s.real("DefaultMusicVolume", m_defaultMusicVolume);
	m_defaultMovieVolume = s.real("DefaultMovieVolume", m_defaultMovieVolume);
	m_defaultAmbientVolume = s.real("DefaultAmbientVolume", m_defaultAmbientVolume);

	m_panRadiusScaleValue = s.real("PanRadiusScaleValue", m_panRadiusScaleValue);
	m_panSize = s.real("PanSize", m_panSize);
	m_minSampleVolume = s.real("MinSampleVolume", m_minSampleVolume);
	m_timeToFadeAudio = s.real("TimeToFadeAudio", m_timeToFadeAudio);
	m_ambientStreamHysteresisVolume =
		s.integer("AmbientStreamHysteresisVolume", m_ambientStreamHysteresisVolume);
	m_volumeMultiplierFor2DSounds =
		s.real("VolumeMultiplierFor2DSounds", m_volumeMultiplierFor2DSounds);
	m_volumeMultiplierFor3DSounds =
		s.real("VolumeMultiplierFor3DSounds", m_volumeMultiplierFor3DSounds);
	m_minVolumeBeforeFade = s.real("MinVolumeBeforeFade", m_minVolumeBeforeFade);
	m_maxVolumeBeforeFade = s.real("MaxVolumeBeforeFade", m_maxVolumeBeforeFade);
	m_suppressOcclusion = s.boolean("SuppressOcclusion", m_suppressOcclusion);

	const Sage::TokenObject &root = s.root();
	readMicSettings(root.object("TacticalMicSettings"), m_mic[MIC_TACTICAL]);
	readMicSettings(root.object("LivingWorldMicSettings"), m_mic[MIC_LIVING_WORLD]);
	readMicSettings(root.object("ShellMicSettings"), m_mic[MIC_SHELL]);

	for (const Sage::TokenObject &vm : root.list("VolumeSliderMultiplierForMovie"))
	{
		AudioVolumeSliderMultiplierEntry m;
		m.m_slider = (Int)vm.getU32("Slider");
		m.m_multiplier = vm.getFloat("Multiplier");
		if (m.m_slider >= 0 && m.m_slider < AVS_COUNT)
			m_volumeSliderMultipliersForMovie.push_back(m);
	}

	// Load highest-level AudioLOD ("High" = Level 1: MaxVoices=36, MaximumAmbientStreams=2, OutputBitRate=44100).
	Sage::AssetDatabase &db = mgr->database();
	Int bestLevel = -1;
	for (const Sage::Asset *listed : db.all(Sage::hash("AudioLOD")))
	{
		const Sage::Asset *a = db.find(listed->typeId, listed->instanceId);
		if (a == nullptr || !db.ensureData(a))
			continue;
		const Sage::TokenObject lod = Sage::TokenObject::root(*a);
		if (!lod.valid())
			continue;
		const Int level = (Int)lod.getInt("Level", 0);
		if (level >= bestLevel)
		{
			bestLevel = level;
			m_maxVoices = (Int)lod.getInt("MaxVoices", m_maxVoices);
			m_maximumAmbientStreams = (Int)lod.getInt("MaximumAmbientStreams", m_maximumAmbientStreams);
			m_outputBitRate = (Int)lod.getInt("OutputBitRate", m_outputBitRate);
			m_allowReverb = lod.getBool("AllowReverb", m_allowReverb != FALSE) ? TRUE : FALSE;
		}
	}
}

void SageAudioSettings::populateEngineAudioSettings(AudioSettings &out) const
{
	// Virtual path and ".wav" suffix required by AudioEventRTS::generateFilename() so
	// SageAssetManager::openAudioFile() and extractAssetStemFromWavPath() resolve RA3 AudioFile assets.
	out.m_audioRoot = "Data\\Audio";
	out.m_soundsFolder = "Sounds";
	out.m_musicFolder = "Tracks";
	out.m_streamingFolder = "Speech";
	out.m_soundsExtension = "wav";
	out.m_useDigital = TRUE;
	out.m_useMidi = FALSE;
	out.m_outputRate = m_outputBitRate > 0 ? m_outputBitRate : 44100;
	out.m_outputBits = 16;
	out.m_outputChannels = 2;
	out.m_sampleCount2D = m_maxVoices > 0 ? m_maxVoices : 36;
	out.m_sampleCount3D = m_maxVoices > 0 ? m_maxVoices : 36;
	out.m_streamCount = (m_maximumAmbientStreams > 0 ? m_maximumAmbientStreams : 2) + 4;
	out.m_globalMinRange = 100;
	out.m_globalMaxRange = 600;
	out.m_drawableAmbientFrames = 0;
	out.m_fadeAudioFrames = REAL_TO_INT(m_timeToFadeAudio * (Real)LOGICFRAMES_PER_SECOND);
	out.m_maxCacheSize = (UnsignedInt)(m_audioFootprintInBytes > 0 ? m_audioFootprintInBytes : 8388608);
	out.m_minVolume = m_minSampleVolume;
	out.m_relative2DVolume = 0.0f;
	out.m_defaultSoundVolume = m_defaultSoundVolume;
	out.m_default3DSoundVolume = m_defaultSoundVolume;
	out.m_defaultSpeechVolume = m_defaultVoiceVolume;
	out.m_defaultMusicVolume = m_defaultMusicVolume;
	out.m_defaultMoneyTransactionVolume = m_defaultSoundVolume;
	out.m_defaultSpeakerType2D = 0;
	out.m_defaultSpeakerType3D = 0;
	for (Int i = 0; i < MAX_HW_PROVIDERS + 1; ++i)
		out.m_preferred3DProvider[i] = "Miles Fast 2D Positional Audio";

	const SageMicrophoneSettings &tac = m_mic[MIC_TACTICAL];
	out.m_microphoneDesiredHeightAboveTerrain = tac.m_minDistToCamera;
	out.m_microphoneMaxPercentageBetweenGroundAndCamera = tac.m_preferredFractionCameraToGround;
	out.m_zoomMinDistance = tac.m_zoomMinDistance;
	out.m_zoomMaxDistance = tac.m_zoomMaxDistance;
	out.m_zoomSoundVolumePercentageAmount = tac.m_zoomSoundVolumePercentageAmount;
}

namespace RA3AudioEngine
{

Bool shouldUseDecoupledEngine()
{
	if (TheGlobalData == nullptr || !TheGlobalData->m_ra3Only || Sage::tiberiumGame())
		return FALSE;
	const char *old = CSE_LOGIC_ENV("CSE_RA3_AUDIO_ENGINE_OLD");
	if (old != nullptr && old[0] == '1')
		return FALSE;
	if (TheGameLogic != nullptr && TheGameLogic->isInGame())
		return RA3Pathfinder::ra3Rules4Game();

	const char *pathCapOld = CSE_LOGIC_ENV("CSE_RA3_PATHCAP_OLD");
	if (pathCapOld != nullptr && pathCapOld[0] == '1')
		return FALSE;
	const char *rulesOff = getenv("CSE_RULES_OFF");
	if (rulesOff != nullptr && (strstr(rulesOff, "physics") != nullptr || strstr(rulesOff, "all") != nullptr))
		return FALSE;
	const char *forcedVer = getenv("CSE_NEW_GAME_RULES");
	const Int upcomingVer = (forcedVer != nullptr && *forcedVer != '\0')
		? atoi(forcedVer)
		: CustomSageRules::newGameRulesVersion();
	return upcomingVer >= RULES_CSE_4;
}

Bool duckingOn()
{
	if (!shouldUseDecoupledEngine())
		return FALSE;
	const char *old = CSE_LOGIC_ENV("CSE_RA3_AUDIO_DUCKING_OLD");
	return !(old != nullptr && old[0] == '1');
}

Bool isActive()
{
	return s_bridge.m_instance != nullptr && TheAudio == s_bridge.m_instance;
}

void registerBridge(const Bridge *bridge)
{
	if (bridge != nullptr)
		s_bridge = *bridge;
}

void unregisterBridge(const void *instance)
{
	if (s_bridge.m_instance == instance)
		s_bridge = Bridge();
}

void setSubmixVolume(AudioVolumeSlider slider, Real volume, Bool systemSetting)
{
	if (isActive() && s_bridge.m_setSubmixVolume != nullptr)
		s_bridge.m_setSubmixVolume(s_bridge.m_instance, slider, volume, systemSetting);
}

Real getSubmixVolume(AudioVolumeSlider slider)
{
	if (isActive() && s_bridge.m_getSubmixVolume != nullptr)
		return s_bridge.m_getSubmixVolume(s_bridge.m_instance, slider);
	return 1.0f;
}

Real getSubmixDuckMultiplier(AudioVolumeSlider slider)
{
	if (isActive() && s_bridge.m_getSubmixDuckMultiplier != nullptr)
		return s_bridge.m_getSubmixDuckMultiplier(s_bridge.m_instance, slider);
	return 1.0f;
}

void notifyMovieAudioStarted()
{
	if (isActive() && s_bridge.m_notifyMovieAudioStarted != nullptr)
		s_bridge.m_notifyMovieAudioStarted(s_bridge.m_instance);
}

void notifyMovieAudioStopped()
{
	if (isActive() && s_bridge.m_notifyMovieAudioStopped != nullptr)
		s_bridge.m_notifyMovieAudioStopped(s_bridge.m_instance);
}

RA3AudioDiagnostics getDiagnostics()
{
	if (isActive() && s_bridge.m_getDiagnostics != nullptr)
		return s_bridge.m_getDiagnostics(s_bridge.m_instance);
	return RA3AudioDiagnostics();
}

Bool getVoiceSnapshotByHandle(AudioHandle handle, RA3AudioVoiceSnapshot &out)
{
	if (isActive() && s_bridge.m_getVoiceByHandle != nullptr)
		return s_bridge.m_getVoiceByHandle(s_bridge.m_instance, handle, out);
	out = RA3AudioVoiceSnapshot();
	return FALSE;
}

Bool getVoiceSnapshotByName(const AsciiString &eventName, RA3AudioVoiceSnapshot &out)
{
	if (isActive() && s_bridge.m_getVoiceByName != nullptr)
		return s_bridge.m_getVoiceByName(s_bridge.m_instance, eventName, out);
	out = RA3AudioVoiceSnapshot();
	return FALSE;
}

void setTestCameraOverride(const Coord3D &cameraPos, const Coord3D &lookAtPos, const Coord3D groundCorners[4], Bool hasCorners)
{
	if (isActive() && s_bridge.m_setTestCamera != nullptr)
		s_bridge.m_setTestCamera(s_bridge.m_instance, cameraPos, lookAtPos, groundCorners, hasCorners);
}

void clearTestCameraOverride()
{
	if (isActive() && s_bridge.m_clearTestCamera != nullptr)
		s_bridge.m_clearTestCamera(s_bridge.m_instance);
}

void noteAnimationSoundPlayed()
{
	if (isActive() && s_bridge.m_noteAnimPlayed != nullptr)
		s_bridge.m_noteAnimPlayed(s_bridge.m_instance);
}

void noteAnimationSoundCulled()
{
	if (isActive() && s_bridge.m_noteAnimCulled != nullptr)
		s_bridge.m_noteAnimCulled(s_bridge.m_instance);
}

} // namespace RA3AudioEngine
