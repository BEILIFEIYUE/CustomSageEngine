// SageMultiplayerColor.cpp -- see SageMultiplayerColor.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/SageSettings/SageMultiplayerColor.h"

#include "Common/MultiplayerSettings.h"
#include "Common/SageAssetManager.h"
#include "Common/SageTokenized.h"

RGBColor SageMultiplayerColor::readColor(const Sage::TokenObject &t, const char *field)
{
	RGBColor c = { 0.0f, 0.0f, 0.0f };
	const uint32_t at = t.offset(field);
	const Sage::Asset *a = t.asset();
	if (at && a && a->data && at + 3 <= a->size)
	{
		c.red = (Real)a->data[at + 2] / 255.0f;
		c.green = (Real)a->data[at + 1] / 255.0f;
		c.blue = (Real)a->data[at + 0] / 255.0f;
	}
	return c;
}

void SageMultiplayerColor::loadToEngine(SageAssetManager *mgr)
{
	if (mgr == nullptr || !TheMultiplayerSettings)
		return;
	Sage::AssetDatabase &db = mgr->database();
	for (const Sage::Asset *listed : db.all(Sage::hash("MultiplayerColor")))
	{
		if (listed == nullptr || !db.ensureData(listed))
			continue;
		const Sage::TokenObject t = Sage::TokenObject::root(*listed);
		if (!t.isStructure())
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
