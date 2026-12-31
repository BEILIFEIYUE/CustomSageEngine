/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2025 Electronic Arts Inc.
**
**	This program is free software: you can redistribute it and/or modify
**	it under the terms of the GNU General Public License as published by
**	the Free Software Foundation, either version 3 of the License, or
**	(at your option) any later version.
**
**	This program is distributed in the hope that it will be useful,
**	but WITHOUT ANY WARRANTY; without even the implied warranty of
**	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
**	GNU General Public License for more details.
**
**	You should have received a copy of the GNU General Public License
**	along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

// CC3MultiplayerColor.cpp -- Command & Conquer 3 / Kane's Wrath MultiplayerColor (0x0055D1B1, 0x00547124)

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/SageSettings/CC3MultiplayerColor.h"

#include "Common/MultiplayerSettings.h"
#include "Common/SageAssetManager.h"
#include "Common/SageAssetStream.h"
#include "Common/SageGame.h"
#include "Common/SageTokenized.h"

#include <cstdlib>
#include <set>

Bool CC3MultiplayerColor::isActive(const SageAssetManager *mgr)
{
	static const bool old = getenv("CSE_CC3_RENDER_PARITY_OLD") && getenv("CSE_CC3_RENDER_PARITY_OLD")[0] == '1';
	return mgr != nullptr && Sage::structuredGame(mgr->game()) && !old;
}

void CC3MultiplayerColor::loadColors(SageAssetManager *mgr) const
{
	if (mgr == nullptr || !TheMultiplayerSettings)
		return;
	Sage::AssetDatabase &db = mgr->database();
	const uint32_t mpColorType = Sage::hash("MultiplayerColor");
	// CC3 1.9 IDA 0x0055D1B1 & 0x00547124 (E1 + E2): MultiplayerColor entries register in manifest load order
	// (ColorBlue, ColorGold, ColorGreen, ...) rather than instanceId hash order (where ColorPurple #8301FC sorted first),
	// and campaign-only colors with AvailableInMetaGame="false" (ColorPink, ColorSkyBlue) are excluded from skirmish slots.
	std::set<uint32_t> seenIds;
	for (const Sage::AssetStream *st : db.streams())
	{
		if (!st)
			continue;
		for (size_t i = 0; i < st->getAssetCount(); ++i)
		{
			const Sage::Asset &entry = st->getAsset(i);
			if (entry.typeId != mpColorType || !seenIds.insert(entry.instanceId).second)
				continue;
			const Sage::Asset *listed = db.find(mpColorType, entry.instanceId);
			if (listed == nullptr || !db.ensureData(listed))
				continue;
			const Sage::TokenObject t = Sage::TokenObject::root(*listed);
			if (!t.isStructure())
				continue;
			if (t.has("AvailableInMetaGame") && !t.getBool("AvailableInMetaGame", true))
				continue;
			const AsciiString name(listed->instanceName());
			MultiplayerColorDefinition *def = TheMultiplayerSettings->findMultiplayerColorDefinitionByName(name);
			if (def == nullptr)
				def = TheMultiplayerSettings->newMultiplayerColorDefinition(name);
			const std::string tip = t.getString("TooltipName");
			if (!tip.empty())
				def->setTooltipName(tip.c_str());
			def->setRGBValues(readColor(t, "RGBColor"), readColor(t, "RGBNightColor"));
		}
	}
}
