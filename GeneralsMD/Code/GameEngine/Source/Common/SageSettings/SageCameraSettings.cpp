// SageCameraSettings.cpp -- see SageCameraSettings.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/SageSettings/SageCameraSettings.h"

#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "Common/SageGame.h"
#include "Common/SageSettings/SageSettingsSource.h"
#include "GameLogic/RA3Pathfinder.h"

namespace RA3CameraEngine
{
Bool shouldUseDecoupledCamera()
{
	if (!TheGlobalData || !TheGlobalData->m_ra3Only || Sage::tiberiumGame())
		return FALSE;
	if (!RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_CAMERA_ENGINE_OLD");
	return !(old != nullptr && old[0] == '1');
}
}

namespace CC3CameraEngine
{
Bool shouldUseDecoupledCamera()
{
	if (!TheGlobalData || !TheGlobalData->m_ra3Only || !Sage::tiberiumGame())
		return FALSE;
	if (!Sage::cc3Sage2())
		return FALSE;
	const char *old = GGC_LOGIC_ENV("GGC_CC3_CAMERA_ENGINE_OLD");
	return !(old != nullptr && old[0] == '1');
}
}

SageCameraSettings &SageCameraSettings::get()
{
	static SageCameraSettings s_settings;
	return s_settings;
}

void SageCameraSettings::load(SageAssetManager *mgr)
{
	*this = SageCameraSettings();
	const SageSettingsSource s(mgr, "CameraSettings", "Settings_Camera");
	if (!s.isValid())
		return;
	m_loaded = TRUE;
	m_minHeight = s.real("DefaultMinHeight", 0.0f);
	m_maxHeight = s.real("DefaultMaxHeight", 0.0f);
	// (V2 of the comparison with the original) the pitch (52.5) is the view's angle down from the horizon, as the engine's: the
	// original's test2 replay keeps its camera, and the pictures of our view from there are the original's video's.
	// GGC_RA3_CAMERA_OLD=1: from straight down (R10.2)
	const char *old = GGC_LOGIC_ENV("GGC_RA3_CAMERA_OLD");
	const Real pitch = s.real("DefaultPitchAngle", 0.0f);
	m_pitchAngle = old != nullptr && old[0] == '1' ? 90.0f - pitch : pitch;
	m_yawAngle = s.real("DefaultYawAngle", 0.0f);
	m_scrollSpeedScalar = s.real("DefaultScrollSpeedScalar", 1.0f);
	m_heightMapSmoothnessScalar = s.real("DefaultHeightMapSmoothnessScalar", 1.0f);
	m_scrollAmountCutoff = s.real("ScrollAmountCutoff", 0.0f);
	m_scrollPitchMultiplier = s.real("ScrollPitchMultiplier", 0.2f);
	m_adjustSpeed = s.real("CameraAdjustSpeed", 0.0f);
	static const char *const SHAKES[6] = { "ShakeSubtleIntensity", "ShakeNormalIntensity", "ShakeStrongIntensity",
		"ShakeSevereIntensity", "ShakeCineExtremeIntensity", "ShakeCineInsaneIntensity" };
	for (Int i = 0; i < 6; ++i)
		m_shake[i] = s.real(SHAKES[i], 0.0f);
	m_maxShakeIntensity = s.real("MaxShakeIntensity", 0.0f);
	m_maxShakeRange = s.real("MaxShakeRange", 0.0f);
	m_lockHeightDelta = s.real("CameraLockHeightDelta", -1.0f);
	m_terrainSampleRadiusForHeight = s.real("CameraTerrainSampleRadiusForHeight", 1.0f);
	m_easeFactor = s.real("CameraEaseFactor", -1.0f);
}

void SageCameraSettings::setFromGameDataIni(const Sage::GameDataIni::Camera &camera)
{
	*this = SageCameraSettings();
	if (!camera.valid)
		return;
	m_loaded = TRUE;
	m_minHeight = camera.minHeight;
	m_maxHeight = camera.maxHeight;
	const Bool cc3Decoupled = CC3CameraEngine::shouldUseDecoupledCamera();
	m_pitchAngle = cc3Decoupled ? camera.rawPitch : camera.pitch;
	m_yawAngle = camera.yaw;
	m_scrollAmountCutoff = camera.scrollAmountCutoff;
	m_adjustSpeed = camera.adjustSpeed;
	for (Int i = 0; i < 6; ++i)
		m_shake[i] = camera.shake[i];
	m_maxShakeIntensity = camera.maxShakeIntensity;
	m_maxShakeRange = camera.maxShakeRange;
	if (cc3Decoupled)
	{
		m_scrollSpeedScalar = camera.scrollSpeedScalar;
		m_heightMapSmoothnessScalar = camera.heightMapSmoothnessScalar;
		m_scrollPitchMultiplier = camera.scrollPitchMultiplier;
		m_lockHeightDelta = camera.lockHeightDelta;
		m_terrainSampleRadiusForHeight = camera.terrainSampleRadiusForHeight;
		m_easeFactor = camera.easeFactor;
		m_horizontalScrollSpeedFactor = camera.horizontalScrollSpeedFactor;
		m_verticalScrollSpeedFactor = camera.verticalScrollSpeedFactor;
		m_screenEdgeScrollSpeedFactor = camera.screenEdgeScrollSpeedFactor;
		m_screenEdgeScrollRampTime = camera.screenEdgeScrollRampTime;
		m_keyboardScrollSpeedFactor = camera.keyboardScrollSpeedFactor;
		m_keyboardCameraRotateSpeed = camera.keyboardCameraRotateSpeed;
	}
}

void SageCameraSettings::applyToEngine() const
{
	if (!m_loaded || !TheWritableGlobalData)
		return;
	GlobalData &g = *TheWritableGlobalData;
	g.m_minCameraHeight = m_minHeight;
	g.m_maxCameraHeight = m_maxHeight;
	g.m_cameraHeight = m_maxHeight;	// (these games start zoomed out)
	g.m_cameraPitch = m_pitchAngle;
	g.m_cameraYaw = m_yawAngle;
	auto set = [](Real &to, Real v) { if (v >= 0.0f) to = v; };
	set(g.m_scrollAmountCutoff, m_scrollAmountCutoff);
	set(g.m_cameraAdjustSpeed, m_adjustSpeed);
	set(g.m_shakeSubtleIntensity, m_shake[0]);
	set(g.m_shakeNormalIntensity, m_shake[1]);
	set(g.m_shakeStrongIntensity, m_shake[2]);
	set(g.m_shakeSevereIntensity, m_shake[3]);
	set(g.m_shakeCineExtremeIntensity, m_shake[4]);
	set(g.m_shakeCineInsaneIntensity, m_shake[5]);
	set(g.m_maxShakeIntensity, m_maxShakeIntensity);
	set(g.m_maxShakeRange, m_maxShakeRange);
	if (CC3CameraEngine::shouldUseDecoupledCamera())
	{
		g.m_horizontalScrollSpeedFactor = m_horizontalScrollSpeedFactor;
		g.m_verticalScrollSpeedFactor = m_verticalScrollSpeedFactor;
	}
}
