// ---------------------------------------------------------------------------
// SagePathfindSettings.h -- the PathfindSettings asset "Settings_Pathfinder" (System/PathfindSettings.xsd): how much the
// pathfinder may look at. Counted in Red Alert 3's cells, 20 units wide: four of the engine's (ra3_1.12.game: CE3E2C).
// Not held: MaxPathfindCellsPerPhase +8, MaxCellsAdjustToMeleeDestination +32, MaxCellsAdjustToNearestGroundCell +36,
// MaxCellsPatchPath +44, MaxCellsToExamineTowardsGoal +48 (no reader in the original); MaxCellsFindMeleeEngagementLocation
// +12 (6AEDB0), MaxCellsAdjustHordeMeleeDestination +20 (6B2F70: hordes) and
// MaxCellsAdjustToPossibleDestination +28 (6ACAF0; 6A75A0 is RA3Pathfinder::ra3ThrowLanding): what reads them is not made after the original here.
// ---------------------------------------------------------------------------

#pragma once

class SageAssetManager;

class SagePathfindSettings
{
public:
	static SagePathfindSettings &get();
	/// Red Alert 3's and Uprising's; the other games keep the defaults (what the code had for all of them)
	void load(SageAssetManager *mgr);
	void applyToEngine() const;

	/// the engine's cells to one of the original's
	enum { CELLS_PER_CELL = 4 };

	Int m_maxPathfindCellsPerFrame = 2000;				///< +4: 6B3C90, 6B4160, 6B45F0
	Int m_maxCellsAdjustDestination = 400;				///< +16: 693A00
	Int m_maxCellsAdjustTargetDestination = 400;		///< +24: 82B7D0 (spotRoundOwner)
	Int m_maxCellsAdjustToPossibleDestination = 400;	///< +28: 6A75A0
	Int m_maxCellsAdjustToNearestValidCell = 400;		///< +40: 690F20, 6940E0, 694200
	Int m_maxExtraCollisionResponsePathsPerFrame = 5;	///< +52: 6B3C90
	Int m_maxExtraMoveAwayFromPathPathsPerFrame = 1;	///< +56: 6B3C90
	Real m_layerZCloseEnough = 10.0f;					///< +60: 694DE0, 85FC20, 85FD30
};
