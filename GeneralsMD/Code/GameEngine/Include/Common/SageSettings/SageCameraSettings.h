// ---------------------------------------------------------------------------
// SageCameraSettings.h -- the CameraSettings asset "Settings_Camera" (System/CameraSettings.xsd; Red Alert 3, Uprising,
// Tiberian Twilight; ra3_1.12.game: CE1360). Command & Conquer 3 and Kane's Wrath have theirs in gamedata.ini
// (SageGameData, setFromGameDataIni).
// ---------------------------------------------------------------------------

#pragma once

#include "Common/GameType.h"
#include "Common/SageGameData.h"

class SageAssetManager;

namespace RA3CameraEngine
{
struct Diagnostics
{
	Bool m_decoupled = FALSE;
	Bool m_hasRA3View = FALSE;
	Bool m_hasCC3View = FALSE;
	Coord3D m_pos = { 0.0f, 0.0f, 0.0f };
	Coord3D m_eye = { 0.0f, 0.0f, 0.0f };
	Coord3D m_dir = { 0.0f, 0.0f, -1.0f };
	Coord3D m_offset = { 0.0f, 0.0f, 0.0f };
	Real m_eyePitchDeg = 0.0f;
	Real m_zoom = 1.0f;
	Real m_heightWanted = 0.0f;
	Real m_heightCur = 0.0f;
	Real m_terrainPivot = 0.0f;
	Real m_angleDeg = 0.0f;
	Real m_pitchDeg = 0.0f;
	Real m_defaultPitchDeg = 0.0f;
	Real m_fxPitch = 1.0f;
	Real m_fovDeg = 50.0f;
	Real m_camHorizFovDeg = 0.0f;
	Real m_scrollPitchDeg = 0.0f;
	Real m_altPitch = 1.0f;
	Real m_altZoom = 1.0f;
	Bool m_smoothReady = FALSE;
	Real m_smoothAtPos = 0.0f;
	Real m_fivePtAtPos = 0.0f;
	Real m_areaLoX = 0.0f;
	Real m_areaHiX = 0.0f;
	Real m_areaLoY = 0.0f;
	Real m_areaHiY = 0.0f;
	Bool m_stopX = FALSE;
	Bool m_stopY = FALSE;
	Real m_bookmarkZoom = 0.0f;
	Real m_shakeIntensity = 0.0f;
	Bool m_scriptedActive = FALSE;
};

/// True when Red Alert 3 / Uprising uses the decoupled 1.12 IDA camera engine (!CSE_RA3_CAMERA_ENGINE_OLD).
Bool shouldUseDecoupledCamera();
void probeCommand(const char *op, const Real *args, Int numArgs, const char *strArg = nullptr, ObjectID objArg = INVALID_ID);
Diagnostics getDiagnostics();
}

namespace CC3CameraEngine
{
/// True when Command & Conquer 3 / Kane's Wrath uses the CC3 1.9 IDA camera engine (!CSE_CC3_CAMERA_ENGINE_OLD).
Bool shouldUseDecoupledCamera();
}

class SageCameraSettings
{
public:
	static SageCameraSettings &get();
	void load(SageAssetManager *mgr);
	/// a value it has not got is -1: the engine's stays
	void setFromGameDataIni(const Sage::GameDataIni::Camera &camera);
	Bool isLoaded() const { return m_loaded; }
	void applyToEngine() const;

	Real m_minHeight = 0.0f;					///< +4: 5B7140 (DefaultMinHeight, 350.0; CC3 73E341: 120.0)
	Real m_maxHeight = 0.0f;					///< +8: 5B7180, 5C3130 (DefaultMaxHeight, 550.0; CC3 73E37B: 300.0)
	Real m_pitchAngle = 0.0f;					///< +12: 5B71C0 (DefaultPitchAngle, 52.5; CC3 73E3B5: 37.5 down from horizon)
	Real m_yawAngle = 0.0f;						///< +16: 5B7200 (DefaultYawAngle, 0.0; CC3 73E3EF: 0.0)
	Real m_scrollSpeedScalar = 1.0f;			///< +20: 5B7240, 5EC230 (DefaultScrollSpeedScalar, 1.0; CC3 73E429: 1.0)
	Real m_heightMapSmoothnessScalar = 1.0f;	///< +24: 540860 (DefaultHeightMapSmoothnessScalar, 1.0; CC3 48ABA7: 1.0)
	Real m_scrollAmountCutoff = -1.0f;			///< +28: 5C2AD0 (ScrollAmountCutoff, 50.0)
	Real m_scrollPitchMultiplier = 0.2f;		///< +32: 5C3000 -> 5EAE20 (ScrollPitchMultiplier, 0.2; CC3 75346B: 0.15)
	Real m_adjustSpeed = -1.0f;					///< +36: 5EB7D0 (CameraAdjustSpeed, 0.3; CC3 76C339: 0.3)
	Real m_shake[6] = { -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f };	///< +40..+60: 5C42B0 / CC3 746F31: subtle..cine insane
	Real m_maxShakeIntensity = -1.0f;			///< +64: 5C42B0 (MaxShakeIntensity, 2.0; CC3 746F31: 10.0)
	Real m_maxShakeRange = -1.0f;				///< +68: 5C42B0 (MaxShakeRange, 100.0; CC3 746F31: 150.0)
	Real m_lockHeightDelta = -1.0f;				///< +72: 5EB7D0 (CameraLockHeightDelta, 350.0; CC3 76C339: 150.0)
	Real m_terrainSampleRadiusForHeight = 1.0f;	///< +76: 5C2930 (CameraTerrainSampleRadiusForHeight, 1.0; CC3 7460A3: 1.0)
	Real m_easeFactor = -1.0f;					///< +80: 5EB7D0 (CameraEaseFactor, 0.2; CC3 76C339: 0.2)
	Real m_horizontalScrollSpeedFactor = 1.0f;	///< CC3 1.9 +0xAFC (7BCF3B/7BD138/7BD66E: gamedata.ini 0.4)
	Real m_verticalScrollSpeedFactor = 1.0f;	///< CC3 1.9 +0xB00 (7BCF3B/7BD138/7BD66E: gamedata.ini 0.5)
	Real m_screenEdgeScrollSpeedFactor = 1.0f;	///< CC3 1.9 +0xB04 (7BD138: gamedata.ini 1.0)
	Real m_screenEdgeScrollRampTime = 0.3f;		///< CC3 1.9 +0xB08 (7BD138: gamedata.ini 0.25)
	Real m_keyboardScrollSpeedFactor = 1.0f;	///< CC3 1.9 +0xBF8 (7BCF3B/7BD138/7BD66E: gamedata.ini 1.0)
	Real m_keyboardCameraRotateSpeed = 0.1f;	///< CC3 1.9 +0xD34 (7BCF73: gamedata.ini 0.03)

private:
	Bool m_loaded = FALSE;
};
