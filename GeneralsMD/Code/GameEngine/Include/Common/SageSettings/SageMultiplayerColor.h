// ---------------------------------------------------------------------------
// SageMultiplayerColor.h -- the MultiplayerColor assets (AssetTypeMultiplayerColor.xsd; every game of the line has them): the
// players' colours, in the order the data lists them (replays and network games keep a colour's number).
// ---------------------------------------------------------------------------

#pragma once

#include "Lib/BaseType.h"

class SageAssetManager;
namespace Sage { class TokenObject; }

class SageMultiplayerColor
{
public:
	virtual ~SageMultiplayerColor() = default;
	/// a colour field: bytes B, G, R(, A)
	static RGBColor readColor(const Sage::TokenObject &t, const char *field);
	/// every colour into TheMultiplayerSettings
	static void loadToEngine(SageAssetManager *mgr);
	virtual void loadColors(SageAssetManager *mgr) const;
};
