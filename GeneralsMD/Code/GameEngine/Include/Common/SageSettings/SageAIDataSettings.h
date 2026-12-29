// ---------------------------------------------------------------------------
// SageAIDataSettings.h -- the AIData asset "AIData" (AssetTypeAIData.xsd; Red Alert 3, Uprising, Tiberian Twilight): the
// fields Zero Hour's AIData (TAiData) has too, and the water depths of the pathfinder. The original reads it through
// **(CE8908 + 52) (ra3_1.12.game).
//
// The guard's times are logic frames: the original adds them to the frame it is as they are (7F2150, 821E40, 8258C0,
// 825E20; the scan rates times the game's time scale, 1: 4D5840), although the data's 500 and 1000 look like
// milliseconds. Zero Hour's INI has milliseconds, so they do not go through its parser.
// ---------------------------------------------------------------------------

#pragma once

class SageAssetManager;

class SageAIDataSettings
{
public:
	static SageAIDataSettings &get();
	void load(SageAssetManager *mgr);
	Bool isLoaded() const { return m_loaded; }
	/// into TheAI's TAiData (once TheAI is there)
	void applyToEngine() const;
	/// from TheAI's TAiData for SAGE 2.0 games whose AIData comes from Data\INI\AIData.ini (CC3, KW)
	void syncFromEngine();

	Real m_structureSeconds = 0.0f;
	Real m_teamSeconds = 0.0f;					///< +8: 815790
	Int m_resourcesWealthy = 0;
	Int m_resourcesPoor = 0;
	Real m_structuresWealthyMod = 0.0f;
	Real m_teamWealthyMod = 0.0f;
	Real m_structuresPoorMod = 0.0f;
	Real m_teamPoorMod = 0.0f;
	Real m_teamResourcesToBuild = 0.0f;			///< +36: 7F8300
	UnsignedInt m_guardChaseUnitFrames = 0;		///< +40: 8258C0, 8259B0, 825B50, 825FF0, 822180
	UnsignedInt m_guardEnemyScanRate = 7;		///< +44: 7F2150, 825E20, 8255F0
	UnsignedInt m_guardEnemyReturnScanRate = 15;	///< +48: 821E40, 821F60, 825D40
	Real m_wallHeight = 0.0f;
	Real m_skirmishGroupFudgeValue = 0.0f;		///< +56: 823F20
	Real m_maxRecruitDistance = 0.0f;			///< +60: 82F5A0
	Real m_repulsedDistance = 0.0f;				///< +64: 73A920
	Real m_minDistanceForGroup = 100.0f;
	Int m_rebuildDelaySeconds = 10;				///< +76: 82E5C0
	Real m_supplyCenterSafeRadius = 250.0f;		///< +80: 806280
	Real m_aiDozerBoredRadiusModifier = 2.0f;	///< +84: 6ED9E0
	Real m_wadeWaterDepth = 0.0f;				///< +96: 6891F0, 6EF430, 715500 (no asset: 0)
	Real m_deepWaterDepth = -1.0f;				///< +100: 6891F0, 6EF430 (no asset: all water is deep)
	Real m_altCameraZoomOverride = 0.5f;		///< +124: 5EB7D0 (AltCameraZoomOverride, RA3 binary: 0.5)
	Real m_altCameraPitchOverride = 1.4f;		///< +128: 5EB7D0 (AltCameraPitchOverride, RA3 binary: 1.4)
	Int m_numTeamsToRecruit = 10;				///< +176: 8DB240
	Real m_timeToKeepMayBoard = 2.0f;			///< +184: 8A89C0
	Real m_timeToKeepWayToMobile = 1.0f;		///< +188: 8AFB70
	Real m_timeToKeepWayToImmobile = 1.0f;		///< +192
	Real m_timeToKeepMetrics = 3.0f;			///< +196: 86D060
	Real m_tacticsEmergencyKickPeriod = 4.0f;	///< +200: 8C9290, 8C95A0
	Real m_maxRetaliateDistance = 200.0f;		///< +132: 7EFA70, 8058D0
	Real m_retaliateFriendsRadius = 120.0f;
	Bool m_enableRepulsors = FALSE;				///< +204: 7D2310
	Bool m_forceSkirmishAI = FALSE;				///< +205: 844850
	Bool m_rotateSkirmishBases = FALSE;
	Bool m_attackUsesLineOfSight = TRUE;		///< +207: 69FED0
	Bool m_aiCrushesInfantry = TRUE;

private:
	Bool m_loaded = FALSE;
};
