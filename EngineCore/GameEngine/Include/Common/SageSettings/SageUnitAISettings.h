// ---------------------------------------------------------------------------
// SageUnitAISettings.h -- the UnitAISettings asset "Settings_UnitAI" (System/UnitAISettings.xsd; Red Alert 3, Uprising,
// Tiberian Twilight): what the units, the economy and the building placement share.
//
// Where the original reads each field (ra3_1.12.game, the asset's pointer CE9808 +offset; Uprising's CFF388, its fields
// after ScatterDistance 4 on): in the comments. "no reader": the original loads it and never looks at it, so nothing here
// does either.
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/RA3ObjectFilter.h"

#include <map>
#include <string>

class Object;
class SageAssetManager;

class SageUnitAISettings
{
public:
	/// the running game's
	static SageUnitAISettings &get();

	/// reads the asset; a game without it: the engine's values, for the fields the engine has
	void load(SageAssetManager *mgr);
	Bool isLoaded() const { return m_loaded; }
	/// what the code shared with Zero Hour reads, into GlobalData
	void applyToEngine() const;

	/// Command & Conquer 3 has no such asset: the same values in the GameData block of its data\ini\gamedata.ini (1.9: parse
	/// table A63D20..), into GlobalData too. CSE_CC3_GAMEDATA_OLD=1: the engine's, as before
	void setFromGameDataIni(const std::map<std::string, float> &values);
	/// (Command & Conquer 3, 5DD99B) with a range multiplied by more than 1 inside a garrison: no farther than it sees, plus
	/// its bounding circle (57AFA2)
	Real garrisonedReach(const Object *obj, Real multiplier, Real reach) const;

	/// 6F9260: a weapon's range (and a blast from the shooter) inside a garrison
	Real garrisonedRange(const Object *obj) const;
	/// the opacity pulse of the hidden (532AC0), as an angle for each logic frame
	Real opacityPhasePerFrame() const;

	Real m_minDistFromEdgeOfMapForBuild = 30.0f;	///< +12: no reader (applyToEngine)
	Real m_supplyBuildBorder = 20.0f;				///< +16: 5535F0
	Int m_maxLineBuildObjects = 50;					///< +20: 546500
	Int m_maxTunnelCapacity = 3;					///< +24: 8403B0
	Real m_minLowEnergyProductionSpeed = 0.5f;		///< +28: 83B0C0
	Real m_maxLowEnergyProductionSpeed = 0.8f;		///< +32: 83B0C0
	Real m_lowEnergyPenaltyModifier = 1.0f;			///< +36: 83B0C0
	Real m_damageRadiusMinimumForSplash = 0.0f;		///< +40: 7BE8D0, 7262D0
	Real m_sellPercentage = 0.5f;					///< +44: 544D10 (a fraction)
	Real m_unlookPersistDuration = 10.0f;			///< +48: 6234A0, seconds
	Real m_defaultStructureRubbleHeight = 8.0f;		///< +52: 77DE00
	Real m_selectionFlashSaturationFactor = 0.5f;	///< +60: 52E680
	Real m_garrisonedRangeMultiplier = 1.0f;		///< +64: 6F9260, 8166A0 (the schema's 1.5, the data's 1.0)
	Real m_groupMoveClickToGatherAreaFactor = 1.0f;	///< +68: 833E80
	Real m_formationMoveClusterRange = 200.0f;		///< +72: 82ADD0
	Int m_invisibilityOpacityCycleFrames = 60;		///< +76: 532AC0, client frames
	Real m_partitionCellSize = 40.0f;				///< +92: 6234A0
	Int m_movementPenaltyDamageState = 2;			///< +104: 6FAA90, 75C8C0 (a BodyDamageType)
	Real m_parachuteDriftSpeed = 4.5f;				///< +108: 7F40D0 (UnitAIDriftState), down a logic frame
	Real m_parachuteLandTime = 1.5f;				///< +112: 7EE000, seconds
	Real m_skipMoveMinDistance = 10.0f;				///< +128: 7F4C20
	Real m_scatterDistance = 35.0f;					///< +136: 82C320
	Int m_attackMovementPersistFrames = 0;			///< Uprising only, +140: 811000
	Real m_aiIgnoreDuplicateMoveCommandDistance = 20.0f;		///< +140: 6EFC50
	Real m_humanIgnoreDuplicateMoveCommandDistance = 5.0f;		///< +144: 6EFC50
	Real m_considerHumanDuplicateMoveCommandDistance = 100.0f;	///< +148: 6EFC50
	Real m_captureWaitDistance = 20.0f;				///< +152: 7F6DB0
	Real m_captureWaitTime = 2.0f;					///< +156: 7F6DB0, 803EC0, seconds
	RA3ObjectFilter m_victoryUnitFilter;			///< +220: 570FF0
	RA3ObjectFilter m_victoryStructureFilter;		///< +332: 570FF0
	Bool m_selectionFlashHouseColor = FALSE;		///< +444: 52E680

	// Not held, as nothing would read them: SupplyBoxesPerTree +4, TimeAfterDamageUntilRepairAllowed +56, DefaultStartingCash
	// +100, LinearDragSubmerged +116, AutomaticReverseAngle +120, AutomaticReverseDistance +124, CaptureWaitModelConditions
	// +160 (no reader in the original); ValuePerSupplyBox +8, BuilderFadeOutTime +80, BuilderFadeInTime +84,
	// BuilderMoveFromNewStructureDistance +88 (the supply warehouse and the dozer, which the game's data has none of);
	// TerrainResourceCellSize +96 (4E9560), ParachuteLandTime +112 (7EE000: model condition 18, not the engine's),
	// CompleteTargetingCompareList +132 (837270), EnableHouseColor +445 (604D90: its default, on, is the engine's way)

private:
	Bool m_loaded = FALSE;
	Bool m_fromGameDataIni = FALSE;	///< (setFromGameDataIni)
	Bool m_ownPlacement = FALSE;	///< Red Alert 3's or Uprising's: the fields the engine had from its INI files too
};
