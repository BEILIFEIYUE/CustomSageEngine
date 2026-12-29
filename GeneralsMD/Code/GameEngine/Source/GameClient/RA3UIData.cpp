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

// RA3UIData.cpp -- OpenCNC (Red Alert 3, R7.6): see RA3UIData.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "GameClient/RA3UIData.h"

#include "Common/SageAssetManager.h"
#include "Common/SageEnums.h"
#include "Common/SageGame.h"
#include "Common/SageSettings/SageUnitAISettings.h"
#include "Common/SageTokenized.h"
#include "Common/NameKeyGenerator.h"	// (E182 12-07, the interface package: the tooltips, the overhead rows)
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/SageXmlView.h"
#include "Common/ThingTemplate.h"
#include "Common/GlobalData.h"	// (E231 12-12, UI-4: the selection flash's SelectionFlashSaturationFactor)
#include "Common/LogicSwitch.h"
#include "GameClient/Display.h"	// (E231 12-12, UI-4: the health bar's scale)
#include "GameClient/Drawable.h"	// (E231 12-12, UI-4: the selection flash)
#include "GameClient/RA3PlayerTechStoreTemplate.h"
#include "GameClient/RA3PurchasePlayerTechButtonTemplate.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3PlayerTech.h"
#include "GameLogic/RA3SpecialPowerTemplate.h"
#include "GameLogic/RA3UpgradeTemplate.h"
#include "GameLogic/RA3LogicCommand.h"
#include "GameLogic/RA3LogicCommandSet.h"
#include "GameLogic/RA3Pathfinder.h"	// OpenCNC (E260 12-14, HEALTHBAR_SCALE) RA3Pathfinder::ra3Rules4Game
#include "GameLogic/Weapon.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/GarrisonContain.h"
#include "GameLogic/Module/OpenContain.h"
#include "GameLogic/Module/ProductionUpdate.h"
#include "GameLogic/Module/RA3GarrisonContain.h"
#include "GameLogic/Module/RA3OpenContain.h"
#include "GameLogic/Module/RA3ProductionUpdate.h"
#include "GameLogic/Module/RA3ConstructionQueue.h"
#include "GameLogic/Module/RA3StructureUnpackUpdate.h"
#include "GameLogic/Module/SupplyTruckAIUpdate.h"
#include "GameLogic/Module/RA3OreNodeBehavior.h"
#include "GameLogic/Module/SupplyWarehouseDockUpdate.h"
#include "GameLogic/RA3Weapon/RA3WeaponSlots.h"
#include "GameLogic/RA3Weapon/RA3Weapon.h"
#include "GameLogic/RA3Weapon/RA3WeaponSet.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"

#include <algorithm>
#include <cstring>
#include <map>
#include <memory>
#include <set>
#include <cstdio>
#include <cstdlib>	// (E231 12-12: getenv)

namespace
{

using Sage::Asset;

const uint32_t BUTTON_STATE = 4;			// ButtonSingleStateData: its State
const uint32_t PURCHASE_STATE = 8;			// PurchasePlayerTechButtonTemplate: StateData
const uint32_t POWER_DATA = 8;				// PlayerPowerButtonTemplate: Data
const uint32_t TARGET_COUNT = 36;			// MultipleTargetsTargetedPlayerPowerButtonTemplateData: TargetCount
const uint32_t TARGET_MARKER = 28;          // (E121 11-30) its TargetMarkerTemplate (a weak reference: the GameObject's hash)
const uint32_t TARGET_MARKER_FX = 32;       // (E121 11-30) its TargetMarkerFXList (a weak reference: the FXList's hash)

Sage::Game gameForDefName(const char *name)
{
	if (Sage::isDualEngineName(name))
		return Sage::dualGame();
	if (Sage::isDualMode() && name && _strnicmp(name, "RA3_", 4) == 0 && TheSageAssetManager)
		return TheSageAssetManager->game();
	return Sage::currentGame();
}

const Asset *findAsset(const char *type, uint32_t instanceId)
{
	if (!instanceId)
		return nullptr;
	SageAssetManager *mgr = SageAssetManager::active();
	const Asset *a = mgr ? mgr->find(Sage::hash(type), instanceId) : nullptr;
	return a ? a : SageAssetManager::findAny(Sage::hash(type), instanceId);
}

/// the instance a reference slot names (a 1-based index into the references, or a weak reference's hash), 0 if none
uint32_t refId(const Asset &a, uint32_t slot, const char *type)
{
	if (!a.data || static_cast<uint64_t>(slot) + 4 > a.size)
		return 0;
	const uint32_t v = a.u32(slot);
	if (v >= 1 && v <= a.refCount && a.refs && a.refs[v - 1].typeId == Sage::hash(type))
		return a.refs[v - 1].instanceId;
	return v;
}

const Asset *refAsset(const Asset &a, uint32_t slot, const char *type)
{
	return findAsset(type, refId(a, slot, type));
}

std::string stringAt(const Asset &a, uint32_t slot)
{
	if (!a.data || static_cast<uint64_t>(slot) + 8 > a.size)
		return std::string();
	const uint32_t len = a.u32(slot), at = a.u32(slot + 4);
	if (!at || static_cast<uint64_t>(at) + len > a.size)
		return std::string();
	return std::string(reinterpret_cast<const char *>(a.data) + at, len);
}

bool cc3TacticalHudOn()
{
	const char *v = getenv("GGC_CC3_TACTICAL_HUD_OLD");
	return Sage::tiberiumGame() && !(v && v[0] == '1');
}

bool buttonStateFromToken(const Sage::TokenObject &st, RA3UIData::Button &out)
{
	if (!st.valid())
		return false;
	const Asset *img = st.getRef("Image");
	if (!img)
		if (const uint32_t imgId = st.getId("Image"))
		{
			img = findAsset("PackedTextureImage", imgId);
			if (!img)
				img = findAsset("OnDemandTextureImage", imgId);
		}
	if (img && img->instanceName())
		out.image = img->instanceName();
	out.title = st.getString("Title");
	out.description = st.getString("Description");
	out.typeDescription = st.getString("TypeDescription");
	return true;
}

/// a ButtonSingleStateData's state
bool stateData(const Asset *a, RA3UIData::Button &out)
{
	if (!a || !a->data || a->size < BUTTON_STATE + 28)
		return false;
	const Asset *image = refAsset(*a, BUTTON_STATE, "PackedTextureImage");
	if (!image && cc3TacticalHudOn())
		image = refAsset(*a, BUTTON_STATE, "OnDemandTextureImage");
	if (image)
		out.image = image->instanceName();
	out.title = stringAt(*a, BUTTON_STATE + 4);
	out.description = stringAt(*a, BUTTON_STATE + 12);
	out.typeDescription = stringAt(*a, BUTTON_STATE + 20);
	return true;
}

/// every asset of a type, by what a reference slot of it names
const std::map<uint32_t, uint32_t> &byReference(const char *type, uint32_t slot, const char *refType,
                                                std::map<uint32_t, uint32_t> (&cache)[2], bool (&made)[2])
{
	const int idx = SageAssetManager::activeIsRau() ? 1 : 0;
	SageAssetManager *mgr = SageAssetManager::active();
	if (!made[idx] && mgr)
	{
		made[idx] = true;
		for (const Asset *a : mgr->database().all(Sage::hash(type)))
			if (a)
				if (const uint32_t id = refId(*a, slot, refType))
					cache[idx][id] = a->instanceId;
	}
	return cache[idx];
}

/// (2026-10-29) the button a power is aimed with (below)
const Asset *aimButton(const char *power);

} // namespace

//-------------------------------------------------------------------------------------------------
bool RA3UIData::powerButton(const char *power, Button &out, int *targets, std::vector<std::string> *steps)
{
	if (targets)
		*targets = 0;
	if (steps)
		steps->clear();
	if (!power)
		return false;
	Sage::ScopedGame sg(gameForDefName(power));
	static std::map<uint32_t, uint32_t> buttons[2];	// special power -> its PlayerPowerButtonTemplate
	static bool made[2] = {false, false};
	const std::map<uint32_t, uint32_t> &all = byReference("PlayerPowerButtonTemplate", 4, "SpecialPowerTemplate", buttons, made);
	const std::string stripped = Sage::stripDefinitionPrefix(power);
	const std::map<uint32_t, uint32_t>::const_iterator it = all.find(Sage::instanceHash(stripped.c_str()));
	const Asset *button = it != all.end() ? findAsset("PlayerPowerButtonTemplate", it->second) : nullptr;
	if ((!button || !button->data || button->size < POWER_DATA + 4) && cc3TacticalHudOn())
	{
		SageAssetManager *mgr = SageAssetManager::active();
		const uint32_t wantId = Sage::instanceHash(stripped.c_str());
		for (const Asset *store : mgr ? mgr->database().all(Sage::hash("PlayerPowerButtonTemplateStore")) : std::vector<const Asset *>())
		{
			if (!store || !store->data)
				continue;
			for (const Sage::TokenObject &elem : Sage::TokenObject::root(*store).list("Templates"))
			{
				if (elem.getId("id") != wantId)
					continue;
				if (targets)
				{
					if (elem.isType("MultipleTargetsTargetedPlayerPowerButtonTemplateData"))
						*targets = elem.getInt("TargetCount", 1);
					else if (!elem.isType("PlayerPowerButtonTemplateData"))
						*targets = 1;
				}
				if (elem.isType("MultiplePowersTargetedPlayerPowerButtonTemplateData"))
				{
					std::vector<std::string> names;
					for (uint32_t id : elem.ids("AdditionalSpecialPowerTemplate"))
						if (const Asset *sp = findAsset("SpecialPowerTemplate", id))
							names.push_back(Sage::definitionPrefix() + sp->instanceName());
					if (!names.empty())
					{
						if (targets)
							*targets = static_cast<int>(names.size());
						if (steps)
							*steps = names;
					}
				}
				return buttonStateFromToken(elem.object("State"), out);
			}
		}
	}
	if (!button || !button->data || button->size < POWER_DATA + 4)
		return false;
	const uint32_t data = button->u32(POWER_DATA);
	if (!data || static_cast<uint64_t>(data) + 8 > button->size)
		return false;
	if (targets)
	{
		const uint32_t kind = button->u32(data);
		if (kind == Sage::hash("MultipleTargetsTargetedPlayerPowerButtonTemplateData") && data + TARGET_COUNT + 4 <= button->size)
			*targets = static_cast<int>(button->u32(data + TARGET_COUNT));
		// (a plain Power has no kind: Yuriko's shield, whose TargetType is NONE)
		else if (kind != 0 && kind != Sage::hash("PlayerPowerButtonTemplateData"))
			*targets = 1;
	}
	// (the user's superweapon fix) the Chronosphere's, the Chrono Swap's button (MultiplePowersTargetedPower): a place
	// for each of its powers in turn (AdditionalSpecialPowerTemplate: the pick, then where it goes)
	if (button->u32(data) == Sage::hash("MultiplePowersTargetedPlayerPowerButtonTemplateData"))
	{
		const Sage::TokenObject d = Sage::TokenObject::root(*button).object("Data");
		std::vector<std::string> names;
		for (uint32_t id : d.valid() ? d.ids("AdditionalSpecialPowerTemplate") : std::vector<uint32_t>())
			if (const Asset *sp = findAsset("SpecialPowerTemplate", id))
				names.push_back(Sage::definitionPrefix() + sp->instanceName());
		if (!names.empty())
		{
			if (targets)
				*targets = static_cast<int>(names.size());
			if (steps)
				*steps = names;
		}
	}
	return stateData(refAsset(*button, data + 4, "ButtonSingleStateData"), out);
}

//-------------------------------------------------------------------------------------------------
int RA3UIData::powerTargetType(const char *power)
{
	if (!power)
		return -1;
	Sage::ScopedGame sg(gameForDefName(power));
	SageAssetManager *mgr = SageAssetManager::active();
	if (!mgr)
		return -1;
	const std::string stripped = Sage::stripDefinitionPrefix(power);
	const Asset *sp = mgr->find("SpecialPowerTemplate", stripped.c_str());
	return sp && sp->data ? Sage::TokenObject::root(*sp).getInt("TargetType", 4) : -1;
}

//-------------------------------------------------------------------------------------------------
bool RA3UIData::powerTargetMarker(const char *power, std::string &object, uint32_t &fxList)
{
	object.clear();
	fxList = 0;
	if (!power)
		return false;
	Sage::ScopedGame sg(gameForDefName(power));
	static std::map<uint32_t, uint32_t> buttons[2];    // special power -> its PlayerPowerButtonTemplate
	static bool made[2] = {false, false};
	const std::map<uint32_t, uint32_t> &all = byReference("PlayerPowerButtonTemplate", 4, "SpecialPowerTemplate", buttons, made);
	const std::string stripped = Sage::stripDefinitionPrefix(power);
	const std::map<uint32_t, uint32_t>::const_iterator it = all.find(Sage::instanceHash(stripped.c_str()));
	const Asset *button = it != all.end() ? findAsset("PlayerPowerButtonTemplate", it->second) : nullptr;
	if ((!button || !button->data || button->size < POWER_DATA + 4) && cc3TacticalHudOn())
	{
		SageAssetManager *mgr = SageAssetManager::active();
		const uint32_t wantId = Sage::instanceHash(stripped.c_str());
		for (const Asset *store : mgr ? mgr->database().all(Sage::hash("PlayerPowerButtonTemplateStore")) : std::vector<const Asset *>())
		{
			if (!store || !store->data)
				continue;
			for (const Sage::TokenObject &elem : Sage::TokenObject::root(*store).list("Templates"))
			{
				if (elem.getId("id") != wantId)
					continue;
				if (!elem.isType("MultipleTargetsTargetedPlayerPowerButtonTemplateData"))
					return false;
				if (const Asset *go = findAsset("GameObject", elem.getId("TargetMarkerTemplate")))
					object = go->instanceName();
				return !object.empty();
			}
		}
	}
	if (!button || !button->data || button->size < POWER_DATA + 4)
		return false;
	const uint32_t data = button->u32(POWER_DATA);
	if (!data || static_cast<uint64_t>(data) + TARGET_MARKER_FX + 4 > button->size
		|| button->u32(data) != Sage::hash("MultipleTargetsTargetedPlayerPowerButtonTemplateData"))
		return false;
	if (const Asset *go = findAsset("GameObject", refId(*button, data + TARGET_MARKER, "GameObject")))
		object = go->instanceName();
	fxList = refId(*button, data + TARGET_MARKER_FX, "FXList");
	return !object.empty() || fxList != 0;
}

//-------------------------------------------------------------------------------------------------
std::vector<std::string> RA3UIData::playerPowers(const char *spellBook)
{
	std::vector<std::string> out;
	if (!spellBook)
		return out;
	Sage::ScopedGame sg(gameForDefName(spellBook));
	SageAssetManager *mgr = SageAssetManager::active();
	const Asset *go = mgr ? mgr->find("GameObject", Sage::dataObjectName(spellBook).c_str()) : nullptr;
	if (!go || !go->data)
		return out;
	for (const Sage::TokenObject &b : Sage::TokenObject::root(*go).list("Behaviors"))
		if (b.isType("PlayerPowerManagerBehavior") || b.isType("PlayerPowerManager"))
		{
			const Asset *sp = b.getRef("SpecialPowerTemplate");
			if (!sp)
				sp = findAsset("SpecialPowerTemplate", b.getId("SpecialPowerTemplate"));
			if (sp && std::find(out.begin(), out.end(), std::string(sp->instanceName())) == out.end())
				out.push_back(sp->instanceName());
		}
	return out;
}

//-------------------------------------------------------------------------------------------------
bool RA3UIData::powerRadiusCursor(const char *power, std::vector<DecalComponent> &out, int step)
{
	out.clear();
	if (!power)
		return false;
	Sage::ScopedGame sg(gameForDefName(power));
	static std::map<uint32_t, uint32_t> buttons[2];	// special power -> its PlayerPowerButtonTemplate
	static bool made[2] = {false, false};
	const std::map<uint32_t, uint32_t> &all = byReference("PlayerPowerButtonTemplate", 4, "SpecialPowerTemplate", buttons, made);
	const std::string stripped = Sage::stripDefinitionPrefix(power);
	const std::map<uint32_t, uint32_t>::const_iterator it = all.find(Sage::instanceHash(stripped.c_str()));
	const Asset *button = it != all.end() ? findAsset("PlayerPowerButtonTemplate", it->second) : nullptr;
	// (2026-10-29) else a unit ability's button (the Bullfrog's paradrop: Target_Allied_Paradrop)
	if (!button || !button->data)
		button = aimButton(power);
	if (!button || !button->data)
		return false;
	const Sage::TokenObject data = Sage::TokenObject::root(*button).object("Data");
	const Asset *cursor = data.valid() && data.has("RadiusCursor") ? data.getRef("RadiusCursor") : nullptr;
	// (the user's superweapon fix) a button aimed more than once: the cursor of that pick (AdditionalRadiusCursor)
	if (step >= 0 && data.valid() && data.has("AdditionalRadiusCursor"))
	{
		const std::vector<uint32_t> cursors = data.ids("AdditionalRadiusCursor");
		if (step < static_cast<int>(cursors.size()))
			if (const Asset *c = findAsset("RadiusCursor", cursors[step]))
				cursor = c;
	}
	if (!cursor || !cursor->data)
	{
		static std::set<std::string> told;
		if (told.insert(power).second)
			fprintf(stderr, "[ra3ui] radius cursor of %s: its button %s, data %s, RadiusCursor %s (%08x)\n", power, button->name,
			        data.valid() ? "read" : "not read", cursor ? "not loaded" : "none",
			        data.valid() ? data.getId("RadiusCursor") : 0u);
		return false;
	}
	const Sage::TokenObject decal = Sage::TokenObject::root(*cursor).object("DecalTemplate");
	for (const Sage::TokenObject &c : decal.valid() ? decal.list("Component") : std::vector<Sage::TokenObject>())
	{
		DecalComponent d;
		d.texture = c.getRef("Texture");
		const int style = c.getInt("Style");
		d.additive = style == 3 || style == 5;		// ADDITIVE_DECAL, ADDITIVE_DECAL_DYNAMIC (2, 4: ALPHA_DECAL...)
		d.opacityMin = c.getFloat("OpacityMin", 1);
		d.opacityMax = c.getFloat("OpacityMax", 1);
		d.opacityPulses = c.getFloat("OpacityPulsesPerSecond");
		d.rotationPerSecond = c.getFloat("RotationDegreesPerSecond");
		d.radiusMin = c.getFloat("MinRadius");
		d.radiusMax = c.getFloat("MaxRadius");
		d.radiusPulses = c.getFloat("RadiusPulsesPerSecond");
		if (d.radiusMin <= 0 && d.radiusMax <= 0)
			d.radiusMin = d.radiusMax = 1;
		const Sage::TokenObject color = c.object("Color");
		if (color.valid())
		{
			d.color[0] = color.getInt("R", 255) / 255.0f;
			d.color[1] = color.getInt("G", 255) / 255.0f;
			d.color[2] = color.getInt("B", 255) / 255.0f;
			d.color[3] = color.getInt("A", 255) / 255.0f;
		}
		if (d.texture)
			out.push_back(d);
	}
	return !out.empty();
}

namespace
{
/// (2026-10-29) the button a power is aimed with: the player power's (PlayerPowerButtonTemplate), else a unit ability's
/// (UnitAbilityButtonTemplate of a LogicCommand that uses the power, one with targeted data first); nullptr if none
const Asset *aimButton(const char *power)
{
	if (!power)
		return nullptr;
	Sage::ScopedGame sg(gameForDefName(power));
	SageAssetManager *mgr = SageAssetManager::active();
	if (!mgr)
		return nullptr;
	const int idx = SageAssetManager::activeIsRau() ? 1 : 0;
	const std::string stripped = Sage::stripDefinitionPrefix(power);
	const uint32_t powerId = Sage::instanceHash(stripped.c_str());
	// the player power's button
	static std::map<uint32_t, uint32_t> playerButtons[2];	// special power -> its PlayerPowerButtonTemplate
	static bool madePlayer[2] = {false, false};
	const std::map<uint32_t, uint32_t> &players = byReference("PlayerPowerButtonTemplate", 4, "SpecialPowerTemplate", playerButtons, madePlayer);
	const Asset *button = nullptr;
	std::map<uint32_t, uint32_t>::const_iterator it = players.find(powerId);
	if (it != players.end())
		button = findAsset("PlayerPowerButtonTemplate", it->second);
	// else a unit ability's: the LogicCommands that use the power (via standalone TheRA3LogicCommandStore), their buttons
	if (!button)
	{
		static std::map<uint32_t, uint32_t> abilityButtons[2];	// LogicCommand -> its UnitAbilityButtonTemplate
		static bool madeAbility[2] = {false, false};
		const std::map<uint32_t, uint32_t> &abilities = byReference("UnitAbilityButtonTemplate", 4, "LogicCommand", abilityButtons, madeAbility);
		if (TheRA3LogicCommandStore)
		{
			std::vector<const RA3LogicCommand *> cmdsForPower;
			TheRA3LogicCommandStore->findCommandsForSpecialPower(powerId, mgr->game(), cmdsForPower);
			for (size_t i = 0; i < cmdsForPower.size() && !button; ++i)
			{
				const std::map<uint32_t, uint32_t>::const_iterator b = abilities.find(cmdsForPower[i]->getInstanceId());
				const Asset *a = b != abilities.end() ? findAsset("UnitAbilityButtonTemplate", b->second) : nullptr;
				if (a && a->data && Sage::TokenObject::root(*a).object("Data").has("ValidTargetCursor"))
					button = a;
				else if (a && a->data && !button)
				{
					const Sage::TokenObject d = Sage::TokenObject::root(*a).object("Data");
					if (d.valid() && (d.has("InvalidTargetCursor") || d.has("RadiusCursor")))
						button = a;
				}
			}
		}
		else
		{
			static std::multimap<uint32_t, uint32_t> commands[2];
			static bool madeCommands[2] = {false, false};
			if (!madeCommands[idx])
			{
				madeCommands[idx] = true;
				for (const Asset *cmd : mgr->database().all(Sage::hash("LogicCommand")))
					if (cmd && cmd->data && cmd->size >= 24)
					{
						const uint32_t at = cmd->u32(12);
						const uint32_t sp = at && static_cast<uint64_t>(at) + 4 <= cmd->size ? refId(*cmd, at, "SpecialPowerTemplate") : 0;
						if (sp)
							commands[idx].insert(std::make_pair(sp, cmd->instanceId));
					}
			}
			for (auto c = commands[idx].lower_bound(powerId); c != commands[idx].upper_bound(powerId) && !button; ++c)
			{
				const std::map<uint32_t, uint32_t>::const_iterator b = abilities.find(c->second);
				const Asset *a = b != abilities.end() ? findAsset("UnitAbilityButtonTemplate", b->second) : nullptr;
				if (a && a->data && Sage::TokenObject::root(*a).object("Data").has("ValidTargetCursor"))
					button = a;
				else if (a && a->data && !button)
				{
					const Sage::TokenObject d = Sage::TokenObject::root(*a).object("Data");
					if (d.valid() && (d.has("InvalidTargetCursor") || d.has("RadiusCursor")))
						button = a;
				}
			}
		}
	}
	return button && button->data ? button : nullptr;
}
} // namespace

//-------------------------------------------------------------------------------------------------
bool RA3UIData::powerAimCursors(const char *power, int step, std::string &valid, std::string &invalid)
{
	valid = "Arrow";
	invalid = "Invalid";
	Sage::ScopedGame sg(gameForDefName(power));
	const Asset *button = aimButton(power);
	if (!button)
		return false;
	const Sage::TokenObject data = Sage::TokenObject::root(*button).object("Data");
	if (!data.valid())
		return false;
	auto cursorName = [](uint32_t id) {
		const Asset *c = findAsset("MouseCursor", id);
		return c ? std::string(c->instanceName()) : std::string();
	};
	bool any = false;
	if (data.has("ValidTargetCursor"))
	{
		const std::string v = cursorName(data.getId("ValidTargetCursor"));
		if (!v.empty())
			valid = v, any = true;
	}
	if (data.has("InvalidTargetCursor"))
	{
		const std::string v = cursorName(data.getId("InvalidTargetCursor"));
		if (!v.empty())
			invalid = v, any = true;
	}
	if (step >= 0 && data.has("AdditionalValidTargetCursor"))
	{
		const std::vector<uint32_t> cursors = data.ids("AdditionalValidTargetCursor");
		if (step < static_cast<int>(cursors.size()))
		{
			const std::string v = cursorName(cursors[step]);
			if (!v.empty())
				valid = v, any = true;
		}
	}
	return any || data.has("RadiusCursor");
}

//-------------------------------------------------------------------------------------------------
bool RA3UIData::protocolButton(const char *playerTech, Button &out)
{
	if (!playerTech)
		return false;
	const Sage::Game wantGame = gameForDefName(playerTech);
	if (TheRA3PurchasePlayerTechButtonTemplateStore)
	{
		if (const RA3PurchasePlayerTechButtonTemplate *btn = TheRA3PurchasePlayerTechButtonTemplateStore->findByPlayerTechName(playerTech, wantGame))
		{
			if (btn->hasStateData())
			{
				out.image = btn->getImage();
				out.title = btn->getTitle();
				out.description = btn->getDescription();
				out.typeDescription = btn->getTypeDescription();
				return true;
			}
		}
	}
	Sage::ScopedGame sg(wantGame);
	static std::map<uint32_t, uint32_t> buttons[2];	// PlayerTech -> its PurchasePlayerTechButtonTemplate
	static bool made[2] = {false, false};
	const std::map<uint32_t, uint32_t> &all = byReference("PurchasePlayerTechButtonTemplate", 4, "PlayerTech", buttons, made);
	const std::string stripped = Sage::stripDefinitionPrefix(playerTech);
	const std::map<uint32_t, uint32_t>::const_iterator it = all.find(Sage::instanceHash(stripped.c_str()));
	const Asset *button = it != all.end() ? findAsset("PurchasePlayerTechButtonTemplate", it->second) : nullptr;
	return button && stateData(refAsset(*button, PURCHASE_STATE, "ButtonSingleStateData"), out);
}

//-------------------------------------------------------------------------------------------------
std::vector<std::vector<std::string> > RA3UIData::protocolStore(const char *faction)
{
	std::vector<std::vector<std::string> > rows;
	if (TheRA3PlayerTechStoreTemplateStore)
	{
		if (const RA3PlayerTechStoreTemplate *st = TheRA3PlayerTechStoreTemplateStore->findByFactionName(faction))
		{
			for (const auto &r : st->getRows())
			{
				std::vector<std::string> row;
				for (const RA3PurchasePlayerTechButtonTemplate *btn : r)
				{
					const RA3PlayerTech *pt = btn ? btn->getPlayerTech() : nullptr;
					row.push_back(pt ? pt->getRawName().str() : std::string());
				}
				rows.push_back(row);
			}
			return rows;
		}
	}
	Sage::ScopedGame sg(Sage::isDualRauSide(faction) ? Sage::Game::Uprising : Sage::currentGame());
	const char *baseFaction = Sage::baseSideName(faction);
	// FactionType (by name: Uprising inserts Yuriko before Neutral); RANDOM (-1) has no store
	int wanted = -1;
	for (const Sage::EnumName *e = Sage::FactionNames; e->name; ++e)
		if (baseFaction && _stricmp(baseFaction, e->name) == 0)
			wanted = e->value;
	SageAssetManager *mgr = SageAssetManager::active();
	if (wanted < 0 || !mgr)
		return rows;
	for (const Asset *store : mgr->database().all(Sage::hash("PlayerTechStoreTemplate")))
	{
		if (!store || !store->data || store->size < 16 || static_cast<int>(store->u32(4)) != wanted)
			continue;
		const uint32_t count = store->u32(8), list = store->u32(12);
		for (uint32_t r = 0; r < count && list && static_cast<uint64_t>(list) + 8 * (r + 1) <= store->size; ++r)
		{
			std::vector<std::string> row;
			const uint32_t n = store->u32(list + 8 * r), buttons = store->u32(list + 8 * r + 4);
			for (uint32_t b = 0; b < n && buttons && static_cast<uint64_t>(buttons) + 4 * (b + 1) <= store->size; ++b)
			{
				const Asset *button = refAsset(*store, buttons + 4 * b, "PurchasePlayerTechButtonTemplate");
				const Asset *tech = button ? refAsset(*button, 4, "PlayerTech") : nullptr;
				row.push_back(tech ? tech->instanceName() : std::string());
			}
			rows.push_back(row);
		}
		break;
	}
	return rows;
}

//-------------------------------------------------------------------------------------------------
bool RA3UIData::command(const char *logicCommand, Command &out)
{
	out = Command();
	if (!logicCommand || !*logicCommand)
		return false;

	SageAssetManager *mgr = SageAssetManager::active();
	uint32_t cmdInstanceId = 0;

	if (TheRA3LogicCommandStore)
	{
		const Sage::Game wantGame = mgr ? mgr->game() : Sage::currentGame();
		const RA3LogicCommand *ra3Cmd = TheRA3LogicCommandStore->findLogicCommand(logicCommand, wantGame);
		if (!ra3Cmd)
			return false;
		cmdInstanceId = ra3Cmd->getInstanceId();
		out.name = ra3Cmd->getRawName().str();
		out.type = ra3Cmd->getCommandTypeName();
		out.options = ra3Cmd->getOptions();
		out.power = ra3Cmd->getSpecialPowerRawName().str();
		if (const RA3SpecialPowerTemplate *spt = ra3Cmd->getSpecialPowerTemplate())
			out.targetType = spt->getRA3TargetType();
		out.upgrade = ra3Cmd->getUpgradeRawName().str();
		out.object = ra3Cmd->getObjectRawName().str();
	}
	else
	{
		const Asset *cmd = mgr ? mgr->find("LogicCommand", logicCommand) : nullptr;
		if (!cmd || !cmd->data || cmd->size < 24)
			return false;
		cmdInstanceId = cmd->instanceId;
		out.name = cmd->instanceName();
		const char *type = Sage::enumName(Sage::LogicCommandTypeNames, static_cast<int>(cmd->u32(4)));
		out.type = type ? type : "";
		out.options = cmd->u32(8);
		auto named = [&](uint32_t slot, const char *refType) {
			const uint32_t at = cmd->u32(slot);
			const Asset *a = at && at + 4 <= cmd->size ? refAsset(*cmd, at, refType) : nullptr;
			return a ? std::string(a->instanceName()) : std::string();
		};
		out.power = named(12, "SpecialPowerTemplate");
		{
			const uint32_t at = cmd->u32(12);
			const Asset *sp = at && at + 4 <= cmd->size ? refAsset(*cmd, at, "SpecialPowerTemplate") : nullptr;
			if (sp && sp->data)
				out.targetType = Sage::TokenObject::root(*sp).getInt("TargetType", 4);
		}
		out.upgrade = named(16, "UpgradeTemplate");
		out.object = named(20, "GameObject");
	}

	// its button
	static std::map<uint32_t, uint32_t> buttons[2];	// LogicCommand -> its UnitAbilityButtonTemplate
	static bool made[2] = {false, false};
	const std::map<uint32_t, uint32_t> &all = byReference("UnitAbilityButtonTemplate", 4, "LogicCommand", buttons, made);
	const std::map<uint32_t, uint32_t>::const_iterator it = all.find(cmdInstanceId);
	const Asset *button = it != all.end() ? findAsset("UnitAbilityButtonTemplate", it->second) : nullptr;
	if ((!button || !button->data || button->size < 12) && cc3TacticalHudOn())
	{
		SageAssetManager *mgr = SageAssetManager::active();
		for (const Asset *store : mgr ? mgr->database().all(Sage::hash("UnitAbilityButtonTemplateStore")) : std::vector<const Asset *>())
		{
			if (!store || !store->data)
				continue;
			for (const Sage::TokenObject &elem : Sage::TokenObject::root(*store).list("Templates"))
			{
				if (elem.getId("Id") != cmdInstanceId)
					continue;
				static const char *const CC3_KINDS[] = {
					"TargetedSpecialPower", "SpecialPower", "SingleState", "Evacuate", "ObjectUpgrade",
					"PlayerUpgrade", "BuildWall", "MultiplePowersTargetedSpecialPower", "Stance", "ProductionQueue"
				};
				for (const char *k : CC3_KINDS)
					if (elem.isType((std::string(k) + "UnitAbilityButtonTemplateData").c_str()))
						out.kind = k;
				RA3UIData::Button b;
				if (buttonStateFromToken(elem.object("State"), b))
					out.states.push_back(b);
				return true;
			}
		}
	}
	const uint32_t data = button && button->data && button->size >= 12 ? button->u32(8) : 0;
	if (!data || static_cast<uint64_t>(data) + 8 > button->size)
		return true;
	// OpenCNC (E121 11-30, the interface package BTN-1) its Data's kind, by its type's hash (btn_audit_1130 2.4: the eleven kinds)
	{
		static const char *const KINDS[] = {"TargetedSpecialPower", "SpecialPower", "ToggleSpecialPower", "Unpack", "AssembleStructure",
											"Evacuate", "ObjectUpgrade", "BuildUnit", "PlayerUpgrade", "BuildWall",
											"MultiplePowersTargetedSpecialPower"};
		const uint32_t kindHash = button->u32(data);
		for (const char *k : KINDS)
			if (kindHash == Sage::hash((std::string(k) + "UnitAbilityButtonTemplateData").c_str()))
				out.kind = k;
	}
	if (button->u32(data) == Sage::hash("ToggleSpecialPowerUnitAbilityButtonTemplateData"))
	{
		out.toggle = true;
		const uint32_t n = data + 12 <= button->size ? button->u32(data + 4) : 0, list = n ? button->u32(data + 8) : 0;
		for (uint32_t k = 0; k < n && list && static_cast<uint64_t>(list) + 4 * (k + 1) <= button->size; ++k)
		{
			RA3UIData::Button b;
			if (stateData(refAsset(*button, list + 4 * k, "ButtonSingleStateData"), b))
				out.states.push_back(b);
		}
	}
	else
	{
		RA3UIData::Button b;
		if (stateData(refAsset(*button, data + 4, "ButtonSingleStateData"), b))
			out.states.push_back(b);
	}
	return true;
}

//-------------------------------------------------------------------------------------------------
static void appendRA3LogicCommandSet(const RA3LogicCommandSet *set, std::vector<RA3UIData::Command> &out)
{
	if (!set)
		return;
	for (Int k = 0; k < set->getCommandCount(); ++k)
	{
		const RA3LogicCommand *cmd = set->getCommand(k);
		RA3UIData::Command c;
		if (cmd && RA3UIData::command(cmd->getRawName().str(), c))
			out.push_back(c);
	}
}

static void appendLogicCommandSet(const Asset *set, std::vector<RA3UIData::Command> &out)
{
	if (!set || !set->data || set->size < 12)
		return;
	const uint32_t count = set->u32(4), list = set->u32(8);
	for (uint32_t k = 0; k < count && list && static_cast<uint64_t>(list) + 4 * (k + 1) <= set->size; ++k)
	{
		const Asset *cmd = refAsset(*set, list + 4 * k, "LogicCommand");
		RA3UIData::Command c;
		if (cmd && RA3UIData::command(cmd->instanceName(), c))
			out.push_back(c);
	}
}

std::vector<RA3UIData::Command> RA3UIData::commandSet(const char *gameObject)
{
	std::vector<Command> out;
	if (!gameObject)
		return out;
	const Sage::Game game = gameForDefName(gameObject);
	Sage::ScopedGame sg(game);
	SageAssetManager *mgr = SageAssetManager::active();
	const Asset *go = mgr ? mgr->find("GameObject", Sage::dataObjectName(gameObject).c_str()) : nullptr;
	if (!go || !go->data)
		return out;
	const uint32_t slot = Sage::TokenObject::root(*go).offset("CommandSet");
	if (TheRA3LogicCommandSetStore)
	{
		const uint32_t setId = slot ? refId(*go, slot, "LogicCommandSet") : 0;
		if (const RA3LogicCommandSet *ra3Set = setId ? TheRA3LogicCommandSetStore->findLogicCommandSetById(setId, game) : nullptr)
		{
			appendRA3LogicCommandSet(ra3Set, out);
			return out;
		}
	}
	const Asset *set = slot ? refAsset(*go, slot, "LogicCommandSet") : nullptr;
	appendLogicCommandSet(set, out);
	return out;
}

std::vector<RA3UIData::Command> RA3UIData::commandSetByName(const char *commandSetName, const char *fallbackGameObject)
{
	if (commandSetName && *commandSetName)
	{
		const Sage::Game game = Sage::isDualEngineName(commandSetName)
			? Sage::dualGame()
			: gameForDefName(fallbackGameObject ? fallbackGameObject : commandSetName);
		Sage::ScopedGame sg(game);
		if (TheRA3LogicCommandSetStore)
		{
			if (const RA3LogicCommandSet *ra3Set = TheRA3LogicCommandSetStore->findLogicCommandSet(commandSetName, game))
			{
				std::vector<Command> out;
				appendRA3LogicCommandSet(ra3Set, out);
				return out;
			}
		}
		const char *raw = commandSetName;
		if (_strnicmp(raw, "KWCS_", 5) == 0)
			raw += 5;
		else if (std::strlen(raw) > 6 && (raw[3] | 0x20) == 'c' && (raw[4] | 0x20) == 's' && raw[5] == '_')
			raw += 6;
		SageAssetManager *mgr = SageAssetManager::active();
		const Asset *set = mgr ? mgr->find("LogicCommandSet", raw) : nullptr;
		if (!set)
			set = findAsset("LogicCommandSet", Sage::instanceHash(raw));
		if (set && set->data && set->size >= 12)
		{
			std::vector<Command> out;
			appendLogicCommandSet(set, out);
			return out;
		}
	}
	return commandSet(fallbackGameObject);
}
//=================================================================================================
// OpenCNC (E182 12-07, the interface package no. 6: claude_docs/pkg_ui_1206.md) tooltips and overhead bars (RA3UIData.h)
//=================================================================================================

RA3UIData::OverlayDrawer RA3UIData::overlayDrawer = nullptr;

namespace
{

/// the names of the GameObjects or UpgradeTemplates a list field of instance ids names
void namesOf(const Sage::TokenObject &t, const char *field, const char *type, std::vector<std::string> &out)
{
	for (const uint32_t off : t.valueList(field))
		if (const Asset *a = findAsset(type, t.u32At(off)))
			out.push_back(a->instanceName());
}

/// an object's tooltip data, read once (kept by the data's name; nullptr: no such GameObject)
const RA3UIData::ObjectHelp *helpOf(const char *gameObject)
{
	static std::map<std::string, std::unique_ptr<RA3UIData::ObjectHelp>> cache[2];
	if (!gameObject)
		return nullptr;
	Sage::ScopedGame sg(gameForDefName(gameObject));
	const int idx = SageAssetManager::activeIsRau() ? 1 : 0;
	SageAssetManager *mgr = SageAssetManager::active();
	if (!mgr)
		return nullptr;
	const std::string name = Sage::dataObjectName(gameObject);
	std::map<std::string, std::unique_ptr<RA3UIData::ObjectHelp>>::iterator it = cache[idx].find(name);
	if (it != cache[idx].end())
		return it->second.get();
	std::unique_ptr<RA3UIData::ObjectHelp> h;
	const Asset *go = mgr->find("GameObject", name.c_str());
	if (go && go->data)
	{
		h.reset(new RA3UIData::ObjectHelp);
		const Sage::TokenObject t = Sage::TokenObject::root(*go);
		h->displayName = t.getString("DisplayName");
		h->typeDescription = t.getString("TypeDescription");
		h->description = t.getString("Description");
		if (cc3TacticalHudOn())
		{
			h->buttonImage = t.getString("ButtonImage");
			h->selectPortrait = t.getString("SelectPortrait");
		}
		h->displayNameTransformed = t.getString("DisplayNameTransformed");
		h->typeDescriptionTransformed = t.getString("TypeDescriptionTransformed");
		h->descriptionTransformed = t.getString("DescriptionTransformed");
		h->invisibilityOpacityMin = t.getFloat("InvisibilityOpacityMin", 0.4f);
		h->invisibilityOpacityMax = t.getFloat("InvisibilityOpacityMax", 0.9f);
		h->healthBoxScale = t.getFloat("HealthBoxScale", 1.5f);
		h->healthBoxHeightOffset = t.getFloat("HealthBoxHeightOffset", 10.0f);
		auto weakImg = [&](const char *field) -> std::string
		{
			const uint32_t imgId = t.has(field) ? t.getU32(field) : 0;
			const Asset *img = imgId ? findAsset("PackedTextureImage", imgId) : nullptr;
			if (!img && imgId)
				img = findAsset("OnDemandTextureImage", imgId);
			return img ? std::string(img->instanceName()) : std::string();
		};
		h->buttonImageTransformed = weakImg("ButtonImageTransformed");
		h->selectPortraitTransformed = weakImg("SelectPortraitTransformed");
		if (const uint32_t utiSlot = t.offset("UnitTypeIcon"))
		{
			const Asset *uti = t.getRef("UnitTypeIcon");
			if (!uti)
				uti = refAsset(*go, utiSlot, "UnitTypeIcon");
			if (!uti)
				uti = findAsset("UnitTypeIcon", t.getId("UnitTypeIcon"));
			if (uti)
			{
				h->unitTypeIcon = uti->instanceName();
				mgr->database().ensureData(uti);
				if (uti->data)
				{
					const Sage::TokenObject ut = Sage::TokenObject::root(*uti);
					const Asset *img = ut.getRef("Image");
					if (!img)
					{
						const uint32_t imgSlot = ut.isStructure() ? 4u : ut.offset("Image");
						if (imgSlot)
						{
							img = refAsset(*uti, imgSlot, "PackedTextureImage");
							if (!img)
								img = refAsset(*uti, imgSlot, "OnDemandTextureImage");
						}
					}
					if (img)
					{
						mgr->database().ensureData(img);
						h->unitTypeIconAsset = img;
						h->unitTypeIconImage = img->instanceName();
					}
					const Sage::TokenObject off = ut.object("Offset");
					if (off.valid())
					{
						h->unitTypeIconOffX = off.getNumber("x", 0.0f);
						h->unitTypeIconOffY = off.getNumber("y", 0.0f);
					}
				}
			}
		}
		namesOf(t, "DisplayUpgrade", "UpgradeTemplate", h->displayUpgrades);
		h->energy = t.getInt("EnergyProduction", 0);
		const Sage::TokenObject dep = t.object("GameDependency");
		if (dep.valid())
		{
			namesOf(dep, "RequiredObject", "GameObject", h->requiredObjects);
			const Sage::TokenObject filter = dep.object("ObjectFilter");
			if (filter.valid())
				namesOf(filter, "IncludeThing", "GameObject", h->anyOfObjects);
			namesOf(dep, "NeededUpgrade", "UpgradeTemplate", h->neededUpgrades);
		}
		for (const Sage::TokenObject &m : t.list("Behaviors"))
		{
			if (m.isType("ProductionUpdate"))
			{
				// (717A60 takes the types 0..6 of table BED030; INVALID, the default, has none: E2)
				const int q = m.getInt("Type", -1);
				if (q >= 0 && q <= 6 && std::find(h->queues.begin(), h->queues.end(), q) == h->queues.end())
					h->queues.push_back(q);
			}
			else if (m.isType("OreMiner"))
				h->minerCapacity = m.getInt("DeliveryCapacity", 0);
			else if (m.isType("OreNode"))
			{
				h->nodeMaximum = m.getInt("MaximumGatheredValue", 0);
				h->nodeAmount = m.getInt("DeliveryAmount", 0);
			}
		}
	}
	const RA3UIData::ObjectHelp *out = h.get();
	cache[idx][name] = std::move(h);
	return out;
}

/// 70F350's whole percent (E1) as a fraction, 0..1
float wholePercent(float fraction)
{
	const int p = static_cast<int>(fraction * 100.0f);
	return static_cast<float>(p < 0 ? 0 : p > 100 ? 100 : p) * 0.01f;
}

float clamp01(float v)
{
	return v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v;
}

static bool uiPlaceQueueR3On()
{
	const char *v = getenv("GGC_RA3_UI_PLACE_QUEUE_R3_OLD");
	return TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(v && v[0] == '1');
}

/// how far the item of a queue type of an object is (5282A0 -> 717A60 -> 70F350: the queue's current item, else the one put
/// down and unpacking; none: 0). A construction yard's MAIN / OTHER: its RA3ConstructionQueue's slot of that name (withPlaced:
/// one unpacking counts), falling through to ProductionUpdate on its first queue when idle under GGC_RA3_UPGRADE_UI_EVA_BAR_OLD
/// (unset) so an active/held upgrade on the Construction Yard displays its blue progress bar (0x005282A0 / 0x00805320, E1 + E2).
bool upgradeUiEvaBarOn()
{
	const char *v = getenv("GGC_RA3_UPGRADE_UI_EVA_BAR_OLD");
	return TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(v && v[0] == '1');
}

bool unpackProgressBarOn()
{
	const char *v = getenv("GGC_RA3_UNPACK_PROGRESS_BAR_OLD");
	return TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(v && v[0] == '1');
}

bool eggQueueUiOn()
{
	const char *v = getenv("GGC_RA3_EGG_QUEUE_UI_OLD");
	return TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(v && v[0] == '1');
}

float queueProgress(const Object *o, int queue, size_t types, bool hasUpgradeQueue, int firstQueue)
{
	if (queue == 0 || queue == 1)
		if (const RA3ConstructionQueue *cq = RA3ConstructionQueue::of(o))
		{
			for (Int i = 0; i < cq->queueCount(); ++i)
				if (strcmp(cq->queueName(i).str(), RA3UIData::queueTypeName(queue)) == 0)
				{
					Real progress = 0;
					Bool held = FALSE;
					if (cq->queueWhat(i, &progress, &held, TRUE))
						return wholePercent(progress);
					if (!upgradeUiEvaBarOn() && !eggQueueUiOn())
						return 0.0f;
					break;
				}
			if (!upgradeUiEvaBarOn() && !eggQueueUiOn())
				return 0.0f;
		}
	ProductionUpdateInterface *pu = const_cast<Object *>(o)->getProductionUpdateInterface();
	if (!pu)
		return 0.0f;
	if (uiPlaceQueueR3On())
	{
		const char *wantQName = RA3UIData::queueTypeName(queue);
		auto matchesRow = [&](const ProductionEntry *e) -> bool
		{
			if (upgradeUiEvaBarOn() && e->getProductionType() == PRODUCTION_UPGRADE)
				return hasUpgradeQueue ? (queue == 5) : (queue == firstQueue);
			if (types > 1)
			{
				if (queue == 5)
					return e->getProductionType() == PRODUCTION_UPGRADE;
				if (e->getProductionType() != PRODUCTION_UNIT)
					return false;
				const ThingTemplate *ut = e->getProductionObject();
				return !wantQName || !ut || RA3GameObjectTemplate::of(ut).getQueueType().isEmpty()
				       || strcmp(RA3GameObjectTemplate::of(ut).getQueueType().str(), wantQName) == 0;
			}
			return true;
		};
		const ProductionEntry *fallbackHeld = nullptr;
		for (const RA3ProductionUpdate *each : RA3ProductionUpdate::queuesOf(o))
		for (const ProductionEntry *e = each->firstProduction(); e != nullptr; e = each->nextProduction(e))
		{
			if (!matchesRow(e))
				continue;
			if (!RA3ProductionUpdate::isEntryOnHold(e))
				return wholePercent(e->getPercentComplete() * 0.01f);
			if (!fallbackHeld)
				fallbackHeld = e;
		}
		return fallbackHeld ? wholePercent(fallbackHeld->getPercentComplete() * 0.01f) : 0.0f;
	}
	const ProductionEntry *e = pu->firstProduction();
	if (!e)
		return 0.0f;
	if (upgradeUiEvaBarOn() && e->getProductionType() == PRODUCTION_UPGRADE)
	{
		if (!(hasUpgradeQueue ? (queue == 5) : (queue == firstQueue)))
			return 0.0f;
	}
	else if (types > 1 && (e->getProductionType() == PRODUCTION_UPGRADE) != (queue == 5))
		return 0.0f;
	else if (eggQueueUiOn() && types > 1 && e->getProductionType() == PRODUCTION_UNIT)
	{
		const char *wantQName = RA3UIData::queueTypeName(queue);
		const ThingTemplate *ut = e->getProductionObject();
		if (wantQName && ut && !RA3GameObjectTemplate::of(ut).getQueueType().isEmpty() && strcmp(RA3GameObjectTemplate::of(ut).getQueueType().str(), wantQName) != 0)
			return 0.0f;
	}
	return wholePercent(e->getPercentComplete() * 0.01f);
}

} // namespace

//-------------------------------------------------------------------------------------------------
bool RA3UIData::objectHelp(const char *gameObject, ObjectHelp &out)
{
	const ObjectHelp *h = helpOf(gameObject);
	if (h)
		out = *h;
	return h != nullptr;
}

//-------------------------------------------------------------------------------------------------
bool RA3UIData::upgradeHelp(const char *upgrade, UpgradeHelp &out)
{
	if (!upgrade)
		return false;
	const Sage::Game wantGame = gameForDefName(upgrade);
	if (TheRA3UpgradeCenter)
	{
		if (const RA3UpgradeTemplate *ut = TheRA3UpgradeCenter->findUpgrade(upgrade, wantGame))
		{
			out.displayName = ut->getDisplayName().str();
			out.description = ut->getDescription().str();
			out.typeDescription = ut->getTypeDescription().str();
			out.acquireHint = ut->getAcquireHint().str();
			out.evaStarted = ut->getLocalPlayerProductionStartedEvaEvent().str();
			out.evaOnHold = ut->getLocalPlayerBuildOnHoldEvaEvent().str();
			out.evaCancelled = ut->getLocalPlayerBuildCancelledEvaEvent().str();
			if (cc3TacticalHudOn())
			{
				Sage::ScopedGame sgUpg(wantGame);
				SageAssetManager *mgrUpg = SageAssetManager::active();
				const std::string rawUpg = Sage::stripDefinitionPrefix(upgrade);
				if (const Asset *ua = mgrUpg ? mgrUpg->find("UpgradeTemplate", rawUpg.c_str()) : nullptr)
					if (ua->data)
						out.iconImage = Sage::TokenObject::root(*ua).getString("IconImage");
			}
			return true;
		}
	}
	Sage::ScopedGame sg(wantGame);
	SageAssetManager *mgr = SageAssetManager::active();
	if (!mgr)
		return false;
	const std::string stripped = Sage::stripDefinitionPrefix(upgrade);
	const Asset *u = mgr->find("UpgradeTemplate", stripped.c_str());
	if (!u || !u->data)
		return false;
	const Sage::TokenObject t = Sage::TokenObject::root(*u);
	out.displayName = t.getString("DisplayName");
	out.description = t.getString("Description");
	out.typeDescription = t.getString("TypeDescription");
	out.acquireHint = t.getString("AcquireHint");
	if (cc3TacticalHudOn())
		out.iconImage = t.getString("IconImage");
	auto evaRef = [&](const char *field) -> std::string
	{
		const Asset *ev = t.getRef(field);
		if (!ev)
			if (const uint32_t slot = t.offset(field))
				ev = refAsset(*u, slot, "EvaEvent");
		if (!ev)
			ev = findAsset("EvaEvent", t.getId(field));
		return ev ? ev->instanceName() : std::string();
	};
	out.evaStarted = evaRef("LocalPlayerProductionStartedEvaEvent");
	out.evaOnHold = evaRef("LocalPlayerBuildOnHoldEvaEvent");
	out.evaCancelled = evaRef("LocalPlayerBuildCancelledEvaEvent");
	return true;
}

//-------------------------------------------------------------------------------------------------
const RA3UIData::OverlayIcons &RA3UIData::overlayIcons()
{
	static OverlayIcons icons;
	static UnsignedInt tried = ~0u;
	// (read once it is there; looked for again at most every 10 s of the game until then)
	const UnsignedInt now = TheGameLogic ? TheGameLogic->getFrame() : 0;
	if (!icons.valid && TheSageAssetManager && (tried == ~0u || now < tried || now - tried >= 300))
	{
		tried = now;
		const Asset *a = TheSageAssetManager->find("UnitOverlayIconSettings", "UnitOverlayIconSettings");
		const Sage::XmlLayout *layout = Sage::structLayout();
		const Sage::XmlView v = a && a->data && layout ? Sage::XmlView::of(a, *layout) : Sage::XmlView();
		if (v.valid())
		{
			icons.valid = true;
			icons.ammoPip = v.ref("AmmoPipImage");
			icons.ammoPipFrame = v.ref("AmmoPipFrameImage");
			icons.ammoPipScale = v.real("AmmoPipScale", 1.0f);
			icons.ammoPipRange = v.integer("AmmoPipRange", 10);
			icons.containPip = v.ref("ContainPipImage");
			icons.containPipFrame = v.ref("ContainPipFrameImage");
			icons.garrisonPipFrame = v.ref("GarrisonPipImage");
			icons.unitTypeIconBg = v.ref("UnitTypeIconBackgroundImage");
			icons.containPipScale = v.real("ContainPipScale", 0.6f);
			icons.garrisonPipScale = v.real("GarrisonPipScale", 0.6f);
			icons.unitTypeIconScale = v.real("UnitTypeIconScale", 0.6f);
			// OpenCNC (E260 12-14, HEAL_ICON: R51-35 = 527900, E2) the heal / repair icons: each sequence's images (the ImageSequence's
			// Image references, in order), the scale, the time (read for any game; drawn under rules 4 only: Drawable.cpp)
			for (int k = 0; k < 4; ++k)
			{
				const char *seqField = (k == 0) ? "HealUnitIconImageSequence"
				                     : (k == 1) ? "RepairVehicleIconImageSequence"
				                     : (k == 2) ? "RepairIconImageSequence"
				                                : "PowerIconImageSequence";
				std::vector<const Sage::Asset *> &dst = (k == 0) ? icons.healUnit
				                                      : (k == 1) ? icons.repairVehicle
				                                      : (k == 2) ? icons.repairStructure
				                                                 : icons.powerStructure;
				if (const Asset *seq = v.ref(seqField))
				{
					const Sage::XmlView sv = seq->data ? Sage::XmlView::of(seq, *layout) : Sage::XmlView();
					if (sv.valid())
						for (uint32_t off : sv.itemOffsets("Image"))
							if (const Asset *img = seq->reference(off))
								dst.push_back(img);
				}
			}
			icons.healingIconScale = v.real("HealingIconScale", 1.0f);
			icons.statusIconScale = v.real("StatusIconScale", 1.0f);
			icons.veterancyIconScale = v.real("VeterancyIconScale", 0.75f);
			icons.healingIconDisplayTime = v.real("HealingIconDisplayTime", 0.0f);
			icons.factionVeterancy.clear();
			const Sage::TokenObject tokRoot = Sage::TokenObject::root(*a);
			for (const Sage::TokenObject &fv : tokRoot.list("FactionVeterancy"))
			{
				const std::string fac = fv.getString("Faction");
				for (const Sage::TokenObject &ri : fv.list("RankIcon"))
				{
					const int rk = ri.getInt("Rank", 0);
					const Asset *img = ri.getRef("Image");
					if (!img)
						img = findAsset("PackedTextureImage", ri.getId("Image"));
					if (!img)
						img = findAsset("OnDemandTextureImage", ri.getId("Image"));
					if (rk > 0 && img)
					{
						OverlayIcons::FactionRankIcon entry;
						entry.faction = fac;
						entry.rank = rk;
						entry.image = img;
						icons.factionVeterancy.push_back(entry);
					}
				}
			}
		}
	}
	return icons;
}

//-------------------------------------------------------------------------------------------------
bool RA3UIData::packedImage(const Sage::Asset *image, const Sage::Asset *&texture, float rect[4])
{
	texture = nullptr;
	// PackedTextureImage (and OnDemandTextureImage), 36 bytes: +4 its texture (a reference), +8 width, +12 height, +16 left, +20
	// top (pixels of the texture: as RA3AptPlayer::gameImage reads them)
	if (!image || !image->data || image->size < 32 ||
	    (image->typeId != Sage::hash("PackedTextureImage") && image->typeId != Sage::hash("OnDemandTextureImage")))
		return false;
	texture = image->reference(4);
	rect[0] = static_cast<float>(image->u32(16));
	rect[1] = static_cast<float>(image->u32(20));
	rect[2] = static_cast<float>(image->u32(8));
	rect[3] = static_cast<float>(image->u32(12));
	return texture != nullptr && rect[2] > 0 && rect[3] > 0;
}

bool RA3UIData::packedImage(const char *image, const Sage::Asset *&texture, float rect[4])
{
	texture = nullptr;
	if (!image)
		return false;
	SageAssetManager *mgr = SageAssetManager::active();
	const Asset *a = mgr ? mgr->find("PackedTextureImage", image) : nullptr;
	if (!a || !a->data)
		a = mgr ? mgr->find("OnDemandTextureImage", image) : nullptr;
	if (!a || !a->data)
		a = SageAssetManager::findAny("PackedTextureImage", image);
	if (!a || !a->data)
		a = SageAssetManager::findAny("OnDemandTextureImage", image);
	return packedImage(a, texture, rect);
}

//-------------------------------------------------------------------------------------------------
const char *RA3UIData::queueTypeName(int queue)
{
	static const char *const NAMES[] = {"MAIN_STRUCTURE", "OTHER_STRUCTURE", "INFANTRY", "VEHICLE", "AIRCRAFT", "UPGRADE", "WATERCRAFT"};
	return queue >= 0 && queue <= 6 ? NAMES[queue] : nullptr;
}

//-------------------------------------------------------------------------------------------------
void RA3UIData::invisibilityOpacity(const ThingTemplate *what, float &low, float &high)
{
	const ObjectHelp *h = what ? helpOf(what->getName().str()) : nullptr;
	low = h ? h->invisibilityOpacityMin : 0.4f;
	high = h ? h->invisibilityOpacityMax : 0.9f;
}

void RA3UIData::cc3HealthBoxParams(const ThingTemplate *what, float &outScale, float &outHeightOffset)
{
	const ObjectHelp *h = what ? helpOf(what->getName().str()) : nullptr;
	outScale = h ? h->healthBoxScale : 1.5f;
	outHeightOffset = h ? h->healthBoxHeightOffset : 10.0f;
}

const Sage::Asset *RA3UIData::cc3VeterancyIcon(const char *side, int rank)
{
	if (!side || rank < 2)
		return nullptr;
	const OverlayIcons &icons = overlayIcons();
	auto baseSide = [](const char *s) -> const char *
	{
		if (!s || !*s)
			return "GDI";
		if (_stricmp(s, "SteelTalons") == 0 || _stricmp(s, "ZOCOM") == 0 || _strnicmp(s, "GDI", 3) == 0)
			return "GDI";
		if (_stricmp(s, "BlackHand") == 0 || _stricmp(s, "MarkedOfKane") == 0 || _strnicmp(s, "NOD", 3) == 0)
			return "NOD";
		if (_stricmp(s, "Reaper17") == 0 || _stricmp(s, "Traveler59") == 0 || _strnicmp(s, "Alien", 5) == 0)
			return "Alien";
		return s;
	};
	for (const OverlayIcons::FactionRankIcon &e : icons.factionVeterancy)
		if (e.rank == rank && _stricmp(e.faction.c_str(), side) == 0)
			return e.image;
	const char *mapped = baseSide(side);
	for (const OverlayIcons::FactionRankIcon &e : icons.factionVeterancy)
		if (e.rank == rank && _stricmp(e.faction.c_str(), mapped) == 0)
			return e.image;
	char fallbackName[64];
	snprintf(fallbackName, sizeof(fallbackName), "VeterancyRank%d_%s", rank, mapped);
	SageAssetManager *mgr = SageAssetManager::active();
	const Asset *img = mgr ? mgr->find("PackedTextureImage", fallbackName) : nullptr;
	if (!img)
		img = SageAssetManager::findAny("PackedTextureImage", fallbackName);
	return img;
}

//-------------------------------------------------------------------------------------------------
bool RA3UIData::oreLeft(const Object *o, int &left, int &maximum)
{
	const ObjectHelp *h = o ? helpOf(o->getTemplate()->getName().str()) : nullptr;
	if (!h || h->nodeMaximum <= 0)
		return false;
	const RA3OreNodeBehavior *oreNode = RA3OreNodeBehavior::of(o);
	if (!oreNode)
		return false;
	const Int startBoxes = oreNode->getStartingBoxes();
	const Int curBoxes = oreNode->getBoxesStored();
	const Int valGiven = oreNode->ra3ValueGiven();
	const int taken = (startBoxes > curBoxes ? startBoxes - curBoxes : 0) *
	                  (h->nodeAmount > 0 ? h->nodeAmount : 1);
	maximum = h->nodeMaximum;
	left = maximum > taken ? maximum - taken : 0;
	static const bool oreStepOld = getenv("GGC_RA3_ORE_LEFT_STEP_OLD") && getenv("GGC_RA3_ORE_LEFT_STEP_OLD")[0] == '1';
	const int giving = !oreStepOld && curBoxes > 0 ? valGiven : 0;
	if (giving > 0)
		left = left > giving ? left - giving : 0;
	return true;
}

//-------------------------------------------------------------------------------------------------
bool RA3UIData::minerLoad(const Object *o, int &load, int &capacity)
{
	const ObjectHelp *h = o ? helpOf(o->getTemplate()->getName().str()) : nullptr;
	const AIUpdateInterface *ai = h && h->minerCapacity > 0 ? o->getAI() : nullptr;
	const SupplyTruckAIInterface *truck = ai ? ai->getSupplyTruckAIInterface() : nullptr;
	if (!truck)
		return false;
	// (6E39B0: the sum of its cargo's records, E2; ours: what its load is worth, ra3Cargo)
	load = truck->getCargoValue();
	capacity = h->minerCapacity;
	return true;
}

//-------------------------------------------------------------------------------------------------
bool RA3UIData::panelAmmo(const Object *o, int &clip, int &left)
{
	const Player *me = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
	if (!o || !me || o->getControllingPlayer() != me)
		return false;
	for (Int slot = 0; slot < RA3_WEAPONSLOT_COUNT; ++slot)
	{
		const Weapon *w = o->getWeaponInWeaponSlot(static_cast<WeaponSlotType>(slot));
		if (w && w->getReloadType() == RETURN_TO_BASE_TO_RELOAD && w->getClipSize() > 0)
		{
			clip = w->getClipSize();
			left = static_cast<int>(RA3Weapon::orNone(w).ra3ShownAmmo(TheGameLogic ? TheGameLogic->getFrame() : 0));
			return true;
		}
	}
	return false;
}

bool RA3UIData::overlayPipsTypeIconOn()
{
	const char *v = getenv("GGC_RA3_OVERLAY_PIPS_TYPEICON_OLD");
	return TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

bool RA3UIData::unitTypeIconOf(const Object *o, const Sage::Asset *&outImage, float &outOffX, float &outOffY)
{
	outImage = nullptr;
	outOffX = outOffY = 0.0f;
	if (!o || !o->getTemplate())
		return false;
	const ObjectHelp *h = helpOf(o->getTemplate()->getName().str());
	if (!h || !h->unitTypeIconAsset)
		return false;
	outImage = h->unitTypeIconAsset;
	outOffX = h->unitTypeIconOffX;
	outOffY = h->unitTypeIconOffY;
	return true;
}

bool RA3UIData::containPipsOf(const Object *o, bool &outIsGarrison, std::vector<ContainPipSlot> &outSlots)
{
	outIsGarrison = false;
	outSlots.clear();
	if (!o || o->isEffectivelyDead())
		return false;
	const ContainModuleInterface *contain = const_cast<Object *>(o)->getContain();
	const RA3OpenContain *ra3Oc = contain ? dynamic_cast<const RA3OpenContain *>(contain) : nullptr;
	const OpenContain *zhOc = (!ra3Oc && contain) ? dynamic_cast<const OpenContain *>(contain) : nullptr;
	if ((!ra3Oc && !zhOc) || (ra3Oc && !ra3Oc->showsPips()))
		return false;
	const char *pipsOld = GGC_LOGIC_ENV("GGC_RA3_CONTAIN_PIPS_REPAIR_ANCHOR_OLD");
	const bool pipsParityOn = TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
		!(pipsOld != nullptr && pipsOld[0] == '1');
	if (pipsParityOn && (RA3OpenContain::isEngineerContain(contain) || RA3OpenContain::isInfiltratorContain(contain)))
		return false;
	const Int maxSlots = contain->getContainMax();
	if (maxSlots <= 0 || maxSlots > 20)
		return false;
	const bool isGarr = dynamic_cast<const RA3GarrisonContain *>(contain) != nullptr ||
		dynamic_cast<const GarrisonContain *>(contain) != nullptr;
	const Player *me = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
	if (me && !me->isPlayerObserver() && o->getControllingPlayer() != me && me->getRelationship(o->getTeam()) != ALLIES)
	{
		// Enemy non-garrison transports (e.g. disguised Sudden Transport) do not reveal their passenger pips to enemies
		if (!isGarr)
			return false;
	}
	outIsGarrison = isGarr;
	outSlots.assign(static_cast<size_t>(maxSlots), ContainPipSlot());
	const ContainedItemsList *items = contain->getContainedItemsList();
	if (items)
	{
		size_t idx = 0;
		for (ContainedItemsList::const_iterator it = items->begin(); it != items->end() && idx < outSlots.size(); ++it)
		{
			const Object *rider = *it;
			if (!rider)
				continue;
			const Sage::Asset *icon = nullptr;
			float ox = 0.0f, oy = 0.0f;
			unitTypeIconOf(rider, icon, ox, oy);
			const Int slotSpan = std::max(1, rider->getTransportSlotCount());
			for (Int s = 0; s < slotSpan && idx < outSlots.size(); ++s, ++idx)
			{
				outSlots[idx].occupied = true;
				outSlots[idx].icon = icon;
				outSlots[idx].offX = ox;
				outSlots[idx].offY = oy;
			}
		}
	}
	return true;
}

//-------------------------------------------------------------------------------------------------
void RA3UIData::overheadRows(const Object *o, std::vector<BarRow> &out)
{
	out.clear();
	if (!o || !o->getTemplate())
		return;
	// 5389D0 -> 5280C0 -> 6FD550 -> 6F6CB0 (E2): StructureUnpackUpdate progress bar (anyone's), drawn right above production rows
	if (unpackProgressBarOn())
	{
		if (const RA3StructureUnpackUpdate *u = RA3StructureUnpackUpdate::of(o))
		{
			if (u->isActive())
			{
				BarRow r;
				r.kind = BarRow::UNPACK;
				r.queue = -1;
				r.ratio = clamp01(u->ra3Fraction());
				out.push_back(r);
			}
		}
	}
	const Player *me = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
	const ObjectHelp *h = helpOf(o->getTemplate()->getName().str());
	// 5282A0: the local player's (or, watching, anyone's): a row for each queue type it has, in the table's order, idle ones empty
	if (h && !h->queues.empty() && me && (me->isPlayerObserver() || o->getControllingPlayer() == me))
	{
		const bool hasUpgradeQueue = std::find(h->queues.begin(), h->queues.end(), 5) != h->queues.end();
		int firstQueue = -1;
		for (int q = 0; q <= 6; ++q)
			if (std::find(h->queues.begin(), h->queues.end(), q) != h->queues.end())
			{
				firstQueue = q;
				break;
			}
		for (int q = 0; q <= 6; ++q)
			if (std::find(h->queues.begin(), h->queues.end(), q) != h->queues.end())
			{
				BarRow r;
				r.kind = BarRow::PRODUCTION;
				r.queue = q;
				r.ratio = queueProgress(o, q, h->queues.size(), hasUpgradeQueue, firstQueue);
				out.push_back(r);
			}
	}
	// 528500: a miner's load of its DeliveryCapacity, else an ore node's ore left of its MaximumGatheredValue, never less than
	// trunc(0.05 x it) (an empty one still shows 5 %); anyone's
	int a = 0, b = 0;
	if (minerLoad(o, a, b) && b > 0)
	{
		BarRow r;
		r.kind = BarRow::CARGO;
		r.ratio = clamp01(static_cast<float>(a) / static_cast<float>(b));
		out.push_back(r);
	}
	else if (oreLeft(o, a, b) && b > 0)
	{
		const int least = static_cast<int>(static_cast<float>(b) * 0.05f);
		BarRow r;
		r.kind = BarRow::CARGO;
		r.ratio = clamp01(static_cast<float>(a > least ? a : least) / static_cast<float>(b));
		out.push_back(r);
	}
	// 528680: the local player's own (no watching); every weapon of RETURN_TO_BASE reload: a bar when its clip is larger than
	// AmmoPipRange, else pips; none without UnitOverlayIconSettings' two images
	const OverlayIcons &icons = overlayIcons();
	if (me && o->getControllingPlayer() == me && icons.ammoPip && icons.ammoPipFrame)
		for (Int slot = 0; slot < RA3_WEAPONSLOT_COUNT; ++slot)
		{
			const Weapon *w = o->getWeaponInWeaponSlot(static_cast<WeaponSlotType>(slot));
			if (!w || w->getReloadType() != RETURN_TO_BASE_TO_RELOAD || w->getClipSize() <= 0)
				continue;
			BarRow r;
			r.clip = w->getClipSize();
			r.left = static_cast<int>(RA3Weapon::orNone(w).ra3ShownAmmo(TheGameLogic ? TheGameLogic->getFrame() : 0));
			r.kind = r.clip > icons.ammoPipRange ? BarRow::AMMO_BAR : BarRow::AMMO_PIPS;
			r.ratio = clamp01(static_cast<float>(r.left) / static_cast<float>(r.clip));
			out.push_back(r);
		}
}

namespace
{

/// (E231 12-12, UI-4) a HealthBarTemplate's Length, the template a reference field of t names (strong, else by its instance id); 0: none
int barLength(const Sage::TokenObject &t, const char *field)
{
	const Asset *a = t.getRef(field);
	if (!a)
		a = findAsset("HealthBarTemplate", t.getId(field));
	if (!a || !a->data)
		return 0;
	return static_cast<int>(Sage::TokenObject::root(*a).getU32("Length", 0));
}

/// (E231 12-12, UI-4) whether an ObjectMapping's ObjectFilter takes a GameObject (WeaponObjectFilter::matchesRA3's steps on a template,
/// as RA3GameAPI's templatePasses: the named things take it, the excluded refuse it, then the rule on the kinds by the game's names;
/// relationships and statuses not looked at: the health bars' filters have none)
bool barFilterTakes(const Sage::TokenObject &f, const Asset &go, const char *engineName)
{
	for (const uint32_t id : f.ids("IncludeThing"))
		if (id == go.instanceId)
			return true;
	for (const uint32_t id : f.ids("ExcludeThing"))
		if (id == go.instanceId)
			return false;
	const std::vector<uint32_t> inc = f.getFlags("Include", Sage::KindOfWords), exc = f.getFlags("Exclude", Sage::KindOfWords);
	auto on = [](const std::vector<uint32_t> &words, int bit)
	{
		return bit >= 0 && static_cast<size_t>(bit / 32) < words.size() && ((words[bit / 32] >> (bit % 32)) & 1u) != 0;
	};
	const int rule = f.has("Rule") ? f.getInt("Rule", 3) : 3;
	SageAssetManager *mgr = SageAssetManager::active();
	int wanted = 0, had = 0;
	for (const Sage::EnumName *e = Sage::KindOfNames; e && e->name; ++e)
	{
		if (on(exc, e->value) && mgr && mgr->gameObjectKindOf(engineName, e->name))
			return false;
		if (on(inc, e->value))
		{
			++wanted;
			if (mgr && mgr->gameObjectKindOf(engineName, e->name))
				++had;
		}
	}
	// (0 UNPARSED, 1 ALL, 2 ANY, 3 NONE: as templatePasses takes them)
	return rule == 1 ? true : rule == 0 ? false : rule == 2 ? had > 0 : wanted > 0 && had == wanted;
}

} // namespace

//-------------------------------------------------------------------------------------------------
int RA3UIData::healthBarLength(const Object *o)
{
	static const bool old = getenv("GGC_RA3_HEALTHBAR_TEMPLATE_OLD") && getenv("GGC_RA3_HEALTHBAR_TEMPLATE_OLD")[0] == '1';
	if (old || !o || !o->getTemplate() || (!TheSageAssetManager && !TheRauAssetManager))
		return 0;
	static std::map<std::string, int> cache;
	const char *engineName = o->getTemplate()->getName().str();
	const std::map<std::string, int>::const_iterator it = cache.find(engineName);
	if (it != cache.end())
		return it->second;
	Sage::ScopedGame sg(gameForDefName(engineName));
	SageAssetManager *mgr = SageAssetManager::active();
	const Asset *settings = mgr ? mgr->find("HealthBarSettings", "HealthBarSettings") : nullptr;
	if (!settings || !settings->data)
		return 0;    // (not kept: looked for again)
	int length = 0;
	const Asset *go = mgr->find("GameObject", Sage::dataObjectName(engineName).c_str());
	if (go && go->data)
		length = barLength(Sage::TokenObject::root(*go), "HealthBar");
	const Sage::TokenObject s = Sage::TokenObject::root(*settings);
	if (length <= 0 && go && go->data)
		for (const Sage::TokenObject &m : s.list("ObjectMapping"))
		{
			const Sage::TokenObject f = m.object("ObjectFilter");
			if (f.valid() && barFilterTakes(f, *go, engineName))
			{
				length = barLength(m, "HealthBar");
				break;
			}
		}
	if (length <= 0)
		length = barLength(s, "DefaultHealthBar");
	cache[engineName] = length;
	return length;
}

//-------------------------------------------------------------------------------------------------
/// OpenCNC (rules 4, E260 12-14, the fourth cycle's no. 10 HEALTHBAR_SCALE) a game of rules 4 with GGC_RA3_HEALTHBAR_SCALE_OLD unset (the
/// client's look only)
static bool healthBarScaleOn()
{
	static const bool old = getenv("GGC_RA3_HEALTHBAR_SCALE_OLD") && getenv("GGC_RA3_HEALTHBAR_SCALE_OLD")[0] == '1';
	return !old && RA3Pathfinder::ra3Rules4Game();
}

//-------------------------------------------------------------------------------------------------
float RA3UIData::interfaceScale()
{
	// (E260 12-14, R51-54 = R51E-3: 51A3B0, 51A3DF-51A3FE: v0 = the display's vt+68 (its width: the user's 1080p 1.41, E3), v1 = vt+72;
	// 768 v0 < 1024 v1 ? v0 / 1024 (BEC2B4) : v1 / 768 (BEC2B8), E2): 1920 x 1080 1.406, 1680 x 1050 1.367, 1024 x 768 1.0
	const float w = TheDisplay && TheDisplay->getWidth() > 0 ? static_cast<float>(TheDisplay->getWidth()) / 1024.0f : 1.0f;
	const float h = TheDisplay && TheDisplay->getHeight() > 0 ? static_cast<float>(TheDisplay->getHeight()) / 768.0f : 1.0f;
	return w < h ? w : h;
}

//-------------------------------------------------------------------------------------------------
float RA3UIData::healthBarWidth(const Object *o)
{
	const int length = healthBarLength(o);
	if (length <= 0)
		return 0.0f;
	// (the user's 12-06 shots at 1920 x 1080: the yard's 198, the small units' 56: 140 and 40 times 1.41)
	// OpenCNC (rules 4, E260 12-14, the fourth cycle's no. 10 HEALTHBAR_SCALE: R51-54 = R51E-3, E2) 52EA60's scale is 51A3B0's (interfaceScale):
	// 1920 x 1080 the same 1.406; 16:10 1.367, 4:3 1.0 where the HUD's 1365 gave 1.23 / 0.75 (E231-BAR-SCALE, our mistake). The client's
	// look only. GGC_RA3_HEALTHBAR_SCALE_OLD=1 (and rules 2 / 3): the HUD's 1365 below, as before
	if (healthBarScaleOn())
		return static_cast<float>(length) * interfaceScale();
	const float w = TheDisplay && TheDisplay->getWidth() > 0 ? static_cast<float>(TheDisplay->getWidth()) / 1365.0f : 1.0f;
	const float h = TheDisplay && TheDisplay->getHeight() > 0 ? static_cast<float>(TheDisplay->getHeight()) / 768.0f : 1.0f;
	return static_cast<float>(length) * (w < h ? w : h);
}

//-------------------------------------------------------------------------------------------------
bool RA3UIData::hoverOutlined(const Object *o)
{
	if (!o || !o->isSelectable())
		return false;
	if (o->isLocallyControlled())
		return true;
	// OpenCNC (rules 4, E273 12-18, HOVER_ENEMY: R52-52 = R52C-24, test29-1-p40 E3) any selectable object under the mouse gets a hover
	// outline (white, or red when attackable); GGC_RA3_HOVER_ENEMY_OLD=1: local and neutral only, as before
	static const bool hoverEnemyOld = getenv("GGC_RA3_HOVER_ENEMY_OLD") && getenv("GGC_RA3_HOVER_ENEMY_OLD")[0] == '1';
	if (!hoverEnemyOld && TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game())
		return true;
	static const bool old = getenv("GGC_RA3_OUTLINE_NEUTRAL_OLD") && getenv("GGC_RA3_OUTLINE_NEUTRAL_OLD")[0] == '1';
	const Player *me = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
	return !old && me && o->getTeam() && me->getRelationship(o->getTeam()) == NEUTRAL;
}

//-------------------------------------------------------------------------------------------------
bool RA3UIData::selectionFlash(const Drawable *d, float out[3])
{
	static const bool old = getenv("GGC_RA3_SELECT_FLASH_OLD") && getenv("GGC_RA3_SELECT_FLASH_OLD")[0] == '1';
	static const bool multOld = getenv("GGC_RA3_SELECT_FLASH_MULT_OLD") && getenv("GGC_RA3_SELECT_FLASH_MULT_OLD")[0] == '1';
	const Object *o = d && !old ? d->getObject() : nullptr;
	const Vector3 *c = o ? d->getSelectionColor() : nullptr;
	if (!c || !TheGlobalData)
		return false;
	// (the peak flashAsSelected plays: white, or the house colour with SelectionFlashHouseColor, times the factor less half of it)
	RGBColor peak;
	peak.setFromInt(SageUnitAISettings::get().m_selectionFlashHouseColor ? o->getIndicatorColor() : 0xffffffff);
	const Real f = SageUnitAISettings::get().m_selectionFlashSaturationFactor;
	const Real p[3] = {peak.red * f - f * 0.5f, peak.green * f - f * 0.5f, peak.blue * f - f * 0.5f};
	const Real peakRgb[3] = {peak.red, peak.green, peak.blue};
	const Real v[3] = {c->X, c->Y, c->Z};
	const bool linearMult = !multOld && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game();
	bool any = false;
	for (int k = 0; k < 3; ++k)
	{
		Real g = 0.0f;
		if (p[k] != 0.0f)
		{
			if (linearMult)
			{
				// (E273 12-18, SELECT_FLASH_MULT: R52-52 = R52C-25, 5261A0 / 52E844 / 529450(color, 0, 4, 1), E2) peak multiplier
				// 1 + SelectionFlashSaturationFactor (1.5), linear 4-step decay back to 1 at 30 client steps/s
				const Real ratio = v[k] / p[k];
				const Real clamped = ratio < 0.0f ? 0.0f : ratio > 1.0f ? 1.0f : ratio;
				g = peakRgb[k] * f * clamped;
			}
			else
			{
				const Real a = 2.0f * (v[k] / p[k] - 0.25f);
				g = p[k] * (a < 0.0f ? 0.0f : a > 1.0f ? 1.0f : a);
			}
		}
		out[k] = static_cast<float>(g);
		any = any || g != 0.0f;
	}
	return any;
}
