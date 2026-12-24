// ---------------------------------------------------------------------------
// SageCameraSettings.h -- the CameraSettings asset "Settings_Camera" (System/CameraSettings.xsd; Red Alert 3, Uprising,
// Tiberian Twilight; ra3_1.12.game: CE1360). Command & Conquer 3 and Kane's Wrath have theirs in gamedata.ini
// (SageGameData, setFromGameDataIni).
// Not held, as the engine's view has nothing of the kind: DefaultScrollSpeedScalar +20 (5B7240),
// DefaultHeightMapSmoothnessScalar +24 (540860), CameraTerrainSampleRadiusForHeight +76 (5C2930: the highest ground of
// the point and four about it). ScrollPitchMultiplier +32: 5C3000 works out a value from it that nothing reads.
// ---------------------------------------------------------------------------

#pragma once

#include "Common/SageGameData.h"

class SageAssetManager;

class SageCameraSettings
{
public:
	static SageCameraSettings &get();
	void load(SageAssetManager *mgr);
	/// a value it has not got is -1: the engine's stays
	void setFromGameDataIni(const Sage::GameDataIni::Camera &camera);
	Bool isLoaded() const { return m_loaded; }
	void applyToEngine() const;

	Real m_minHeight = 0.0f;			///< +4: 5B7140
	Real m_maxHeight = 0.0f;			///< +8: 5B7180, 5C3130
	Real m_pitchAngle = 0.0f;			///< +12: 5B71C0, down from the horizon
	Real m_yawAngle = 0.0f;				///< +16: 5B7200
	Real m_scrollAmountCutoff = -1.0f;	///< +28: 5C2AD0
	Real m_adjustSpeed = -1.0f;			///< +36: 5EB7D0
	Real m_shake[6] = { -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f };	///< +40..+60: 5C42B0: subtle, normal, strong, severe, cine extreme, cine insane
	Real m_maxShakeIntensity = -1.0f;	///< +64: 5C42B0
	Real m_maxShakeRange = -1.0f;		///< +68: 5C42B0
	Real m_lockHeightDelta = -1.0f;		///< +72: 5EB7D0, the camera over what it is locked to
	Real m_easeFactor = -1.0f;			///< +80: 5EB7D0, how much of the way a tethered camera goes a frame

private:
	Bool m_loaded = FALSE;
};
