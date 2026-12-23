// ---------------------------------------------------------------------------
// SageBuildSystemSettings.h -- the BuildSystemSettings asset "Settings_BuildSystem" (System/BuildSystemSettings.xsd):
// placing buildings. Red Alert 3's and Uprising's data write nothing in it: the schema's defaults (ra3_1.12.game: CE97FC).
// Not held: BuildabilityDisplayShape +16 (4F6940), the decal's fields +20..+32 (AAB2E0).
// ---------------------------------------------------------------------------

#pragma once

class SageAssetManager;

class SageBuildSystemSettings
{
public:
	static SageBuildSystemSettings &get();
	/// Red Alert 3's and Uprising's; the other games keep the defaults (what the code had for all of them)
	void load(SageAssetManager *mgr);

	Real m_allowedHeightVariation = 3.0f;		///< +4: 4E7590, a cell's centre against its eight neighbours'
	Real m_rotationalSnapIterations = 4.0f;		///< +8: 7D9670, 7BDA90, the steps a unit that becomes a building turns in
	Real m_buildabilityDisplayRadius = 90.0f;	///< +12: AA8B40
};
