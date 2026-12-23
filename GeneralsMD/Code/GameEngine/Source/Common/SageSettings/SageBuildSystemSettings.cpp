// SageBuildSystemSettings.cpp -- see SageBuildSystemSettings.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/SageSettings/SageBuildSystemSettings.h"

#include "Common/SageGame.h"
#include "Common/SageSettings/SageSettingsSource.h"

#include <algorithm>

SageBuildSystemSettings &SageBuildSystemSettings::get()
{
	static SageBuildSystemSettings s_settings;
	return s_settings;
}

void SageBuildSystemSettings::load(SageAssetManager *mgr)
{
	*this = SageBuildSystemSettings();
	if (!Sage::isRedAlert3Family())
		return;
	const SageSettingsSource s(mgr, "BuildSystemSettings", "Settings_BuildSystem");
	if (!s.isValid())
		return;
	m_allowedHeightVariation = s.real("AllowedHeightVariationForBuildingPlacement", 3.0f);
	m_rotationalSnapIterations = std::max(1.0f, s.real("RotationalSnapIterations", 4.0f));
	m_buildabilityDisplayRadius = s.real("BuildabilityDisplayRadius", 90.0f);
}
