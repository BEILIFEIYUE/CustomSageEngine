// SageMultiplayerSettings.cpp -- see SageMultiplayerSettings.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/SageSettings/SageMultiplayerSettings.h"

#include "Common/MultiplayerSettings.h"
#include "Common/SageSettings/SageSettingsSource.h"

SageMultiplayerSettings &SageMultiplayerSettings::get()
{
	static SageMultiplayerSettings s_settings;
	return s_settings;
}

void SageMultiplayerSettings::load(SageAssetManager *mgr)
{
	*this = SageMultiplayerSettings();
	const SageSettingsSource s(mgr, "MultiplayerSettings", "MultiplayerSettings", TRUE);
	if (!s.isValid())
		return;
	m_loaded = TRUE;
	m_initialCreditsMedium = s.integer("InitialCreditsMedium", 0);
	m_startCountdownTimer = s.integer("StartCountdownTimer", 0);
	m_maxBeaconsPerPlayer = s.integer("MaxBeaconsPerPlayer", 0);
	m_useShroud = s.boolean("UseShroud", FALSE);
	m_showRandomPlayerTemplate = s.boolean("ShowRandomPlayerTemplate", FALSE);
	m_showRandomStartPos = s.boolean("ShowRandomStartPos", FALSE);
	m_showRandomColor = s.boolean("ShowRandomColor", FALSE);
}

void SageMultiplayerSettings::applyToEngine() const
{
	if (m_loaded && TheMultiplayerSettings)
		TheMultiplayerSettings->setRules(m_startCountdownTimer, m_maxBeaconsPerPlayer, m_useShroud, m_showRandomPlayerTemplate,
			m_showRandomStartPos, m_showRandomColor);
}
