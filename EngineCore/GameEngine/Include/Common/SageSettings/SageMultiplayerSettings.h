// ---------------------------------------------------------------------------
// SageMultiplayerSettings.h -- the MultiplayerSettings asset "MultiplayerSettings" (AssetTypeMultiplayerSettings.xsd; every
// game of the line has it): the lobby's countdown, beacons, shroud and what "random" shows. InitialCreditsMedium is the
// default starting money of a game whose factions have none (Command & Conquer 3).
// ---------------------------------------------------------------------------

#pragma once

class SageAssetManager;

class SageMultiplayerSettings
{
public:
	static SageMultiplayerSettings &get();
	void load(SageAssetManager *mgr);
	Bool isLoaded() const { return m_loaded; }
	/// into TheMultiplayerSettings
	void applyToEngine() const;

	Int m_initialCreditsMedium = 0;
	Int m_startCountdownTimer = 0;
	Int m_maxBeaconsPerPlayer = 0;
	Bool m_useShroud = FALSE;
	Bool m_showRandomPlayerTemplate = FALSE;
	Bool m_showRandomStartPos = FALSE;
	Bool m_showRandomColor = FALSE;

private:
	Bool m_loaded = FALSE;
};
