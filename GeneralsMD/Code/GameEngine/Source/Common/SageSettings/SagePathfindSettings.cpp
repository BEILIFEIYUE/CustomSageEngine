// SagePathfindSettings.cpp -- see SagePathfindSettings.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/SageSettings/SagePathfindSettings.h"

#include "Common/SageGame.h"
#include "Common/SageSettings/SageSettingsSource.h"
#include "GameLogic/TerrainLogic.h"

SagePathfindSettings &SagePathfindSettings::get()
{
	static SagePathfindSettings s_settings;
	return s_settings;
}

void SagePathfindSettings::load(SageAssetManager *mgr)
{
	*this = SagePathfindSettings();
	if (!Sage::isRedAlert3Family())
		return;
	const SageSettingsSource s(mgr, "PathfindSettings", "Settings_Pathfinder");
	if (!s.isValid())
		return;
	m_maxPathfindCellsPerFrame = s.integer("MaxPathfindCellsPerFrame", 2000);
	m_maxCellsAdjustDestination = s.integer("MaxCellsAdjustDestination", 400);
	m_maxCellsAdjustTargetDestination = s.integer("MaxCellsAdjustTargetDestination", 400);
	m_maxCellsAdjustToPossibleDestination = s.integer("MaxCellsAdjustToPossibleDestination", 400);
	m_maxCellsAdjustToNearestValidCell = s.integer("MaxCellsAdjustToNearestValidCell", 400);
	m_maxExtraCollisionResponsePathsPerFrame = s.integer("MaxExtraCollisionResponsePathsPerFrame", 5);
	m_maxExtraMoveAwayFromPathPathsPerFrame = s.integer("MaxExtraMoveAwayFromPathPathsPerFrame", 1);
	m_layerZCloseEnough = (Real)s.integer("LayerZCloseEnough", 10);
}

void SagePathfindSettings::applyToEngine() const
{
	TerrainLogic::setLayerZCloseEnough(m_layerZCloseEnough);
}
