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
#include "Common/SageTokenized.h"

#include <algorithm>
#include <cstring>
#include <map>
#include <set>
#include <cstdio>

namespace
{

using Sage::Asset;

const uint32_t BUTTON_STATE = 4;			// ButtonSingleStateData: its State
const uint32_t PURCHASE_STATE = 8;			// PurchasePlayerTechButtonTemplate: StateData
const uint32_t POWER_DATA = 8;				// PlayerPowerButtonTemplate: Data
const uint32_t TARGET_COUNT = 36;			// MultipleTargetsTargetedPlayerPowerButtonTemplateData: TargetCount
const uint32_t TARGET_MARKER = 28;          // (E121 11-30) its TargetMarkerTemplate (a weak reference: the GameObject's hash)
const uint32_t TARGET_MARKER_FX = 32;       // (E121 11-30) its TargetMarkerFXList (a weak reference: the FXList's hash)

const Asset *findAsset(const char *type, uint32_t instanceId)
{
	return TheSageAssetManager && instanceId ? TheSageAssetManager->find(Sage::hash(type), instanceId) : nullptr;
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

/// a ButtonSingleStateData's state
bool stateData(const Asset *a, RA3UIData::Button &out)
{
	if (!a || !a->data || a->size < BUTTON_STATE + 28)
		return false;
	if (const Asset *image = refAsset(*a, BUTTON_STATE, "PackedTextureImage"))
		out.image = image->instanceName();
	out.title = stringAt(*a, BUTTON_STATE + 4);
	out.description = stringAt(*a, BUTTON_STATE + 12);
	out.typeDescription = stringAt(*a, BUTTON_STATE + 20);
	return true;
}

/// every asset of a type, by what a reference slot of it names
const std::map<uint32_t, uint32_t> &byReference(const char *type, uint32_t slot, const char *refType,
                                                std::map<uint32_t, uint32_t> &cache, bool &made)
{
	if (!made && TheSageAssetManager)
	{
		made = true;
		for (const Asset *a : TheSageAssetManager->database().all(Sage::hash(type)))
			if (a)
				if (const uint32_t id = refId(*a, slot, refType))
					cache[id] = a->instanceId;
	}
	return cache;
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
	static std::map<uint32_t, uint32_t> buttons;	// special power -> its PlayerPowerButtonTemplate
	static bool made = false;
	const std::map<uint32_t, uint32_t> &all = byReference("PlayerPowerButtonTemplate", 4, "SpecialPowerTemplate", buttons, made);
	const std::string prefix = Sage::definitionPrefix();
	const char *name = strncmp(power, prefix.c_str(), prefix.size()) == 0 ? power + prefix.size() : power;
	const std::map<uint32_t, uint32_t>::const_iterator it = all.find(Sage::instanceHash(name));
	const Asset *button = it != all.end() ? findAsset("PlayerPowerButtonTemplate", it->second) : nullptr;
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
		else if (kind != Sage::hash("PlayerPowerButtonTemplateData"))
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
	if (!power || !TheSageAssetManager)
		return -1;
	const std::string prefix = Sage::definitionPrefix();
	const char *name = strncmp(power, prefix.c_str(), prefix.size()) == 0 ? power + prefix.size() : power;
	const Asset *sp = TheSageAssetManager->find("SpecialPowerTemplate", name);
	return sp && sp->data ? Sage::TokenObject::root(*sp).getInt("TargetType", 4) : -1;
}

//-------------------------------------------------------------------------------------------------
bool RA3UIData::powerTargetMarker(const char *power, std::string &object, uint32_t &fxList)
{
	object.clear();
	fxList = 0;
	if (!power)
		return false;
	static std::map<uint32_t, uint32_t> buttons;    // special power -> its PlayerPowerButtonTemplate
	static bool made = false;
	const std::map<uint32_t, uint32_t> &all = byReference("PlayerPowerButtonTemplate", 4, "SpecialPowerTemplate", buttons, made);
	const std::string prefix = Sage::definitionPrefix();
	const char *name = strncmp(power, prefix.c_str(), prefix.size()) == 0 ? power + prefix.size() : power;
	const std::map<uint32_t, uint32_t>::const_iterator it = all.find(Sage::instanceHash(name));
	const Asset *button = it != all.end() ? findAsset("PlayerPowerButtonTemplate", it->second) : nullptr;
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
	const Asset *go = spellBook && TheSageAssetManager ? TheSageAssetManager->find("GameObject", Sage::dataObjectName(spellBook).c_str()) : nullptr;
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
	static std::map<uint32_t, uint32_t> buttons;	// special power -> its PlayerPowerButtonTemplate
	static bool made = false;
	const std::map<uint32_t, uint32_t> &all = byReference("PlayerPowerButtonTemplate", 4, "SpecialPowerTemplate", buttons, made);
	const std::string prefix = Sage::definitionPrefix();
	const char *name = strncmp(power, prefix.c_str(), prefix.size()) == 0 ? power + prefix.size() : power;
	const std::map<uint32_t, uint32_t>::const_iterator it = all.find(Sage::instanceHash(name));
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
	if (!power || !TheSageAssetManager)
		return nullptr;
	const std::string prefix = Sage::definitionPrefix();
	const char *name = strncmp(power, prefix.c_str(), prefix.size()) == 0 ? power + prefix.size() : power;
	const uint32_t powerId = Sage::instanceHash(name);
	// the player power's button
	static std::map<uint32_t, uint32_t> playerButtons;	// special power -> its PlayerPowerButtonTemplate
	static bool madePlayer = false;
	const std::map<uint32_t, uint32_t> &players = byReference("PlayerPowerButtonTemplate", 4, "SpecialPowerTemplate", playerButtons, madePlayer);
	const Asset *button = nullptr;
	std::map<uint32_t, uint32_t>::const_iterator it = players.find(powerId);
	if (it != players.end())
		button = findAsset("PlayerPowerButtonTemplate", it->second);
	// else a unit ability's: the LogicCommands that use the power (their +12: the offset of its reference), their buttons
	if (!button)
	{
		static std::multimap<uint32_t, uint32_t> commands;	// special power -> LogicCommand
		static bool madeCommands = false;
		if (!madeCommands)
		{
			madeCommands = true;
			for (const Asset *cmd : TheSageAssetManager->database().all(Sage::hash("LogicCommand")))
				if (cmd && cmd->data && cmd->size >= 24)
				{
					const uint32_t at = cmd->u32(12);
					const uint32_t sp = at && static_cast<uint64_t>(at) + 4 <= cmd->size ? refId(*cmd, at, "SpecialPowerTemplate") : 0;
					if (sp)
						commands.insert(std::make_pair(sp, cmd->instanceId));
				}
		}
		static std::map<uint32_t, uint32_t> abilityButtons;	// LogicCommand -> its UnitAbilityButtonTemplate
		static bool madeAbility = false;
		const std::map<uint32_t, uint32_t> &abilities = byReference("UnitAbilityButtonTemplate", 4, "LogicCommand", abilityButtons, madeAbility);
		for (auto c = commands.lower_bound(powerId); c != commands.upper_bound(powerId) && !button; ++c)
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
	return button && button->data ? button : nullptr;
}
} // namespace

//-------------------------------------------------------------------------------------------------
bool RA3UIData::powerAimCursors(const char *power, int step, std::string &valid, std::string &invalid)
{
	valid = "Arrow";
	invalid = "Invalid";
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
	static std::map<uint32_t, uint32_t> buttons;	// PlayerTech -> its PurchasePlayerTechButtonTemplate
	static bool made = false;
	const std::map<uint32_t, uint32_t> &all = byReference("PurchasePlayerTechButtonTemplate", 4, "PlayerTech", buttons, made);
	const std::map<uint32_t, uint32_t>::const_iterator it = all.find(Sage::instanceHash(playerTech));
	const Asset *button = it != all.end() ? findAsset("PurchasePlayerTechButtonTemplate", it->second) : nullptr;
	return button && stateData(refAsset(*button, PURCHASE_STATE, "ButtonSingleStateData"), out);
}

//-------------------------------------------------------------------------------------------------
std::vector<std::vector<std::string> > RA3UIData::protocolStore(const char *faction)
{
	std::vector<std::vector<std::string> > rows;
	// FactionType (by name: Uprising inserts Yuriko before Neutral); RANDOM (-1) has no store
	int wanted = -1;
	for (const Sage::EnumName *e = Sage::FactionNames; e->name; ++e)
		if (faction && _stricmp(faction, e->name) == 0)
			wanted = e->value;
	if (wanted < 0 || !TheSageAssetManager)
		return rows;
	for (const Asset *store : TheSageAssetManager->database().all(Sage::hash("PlayerTechStoreTemplate")))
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
	const Asset *cmd = logicCommand && TheSageAssetManager ? TheSageAssetManager->find("LogicCommand", logicCommand) : nullptr;
	if (!cmd || !cmd->data || cmd->size < 24)
		return false;
	out.name = cmd->instanceName();
	const char *type = Sage::enumName(Sage::LogicCommandTypeNames, static_cast<int>(cmd->u32(4)));
	out.type = type ? type : "";
	out.options = cmd->u32(8);
	// (each an offset of a reference slot)
	auto named = [&](uint32_t slot, const char *refType) {
		const uint32_t at = cmd->u32(slot);
		const Asset *a = at && at + 4 <= cmd->size ? refAsset(*cmd, at, refType) : nullptr;
		return a ? std::string(a->instanceName()) : std::string();
	};
	out.power = named(12, "SpecialPowerTemplate");
	// (the user's ability fix) what it is aimed at: Red Alert 3's special power commands mostly leave LogicCommandOptions
	// empty, their power's TargetType says it (the MCVs' unpack: LOCATION_AND_ANGLE; the carrier's EMP missile:
	// OBJECT_OR_LOCATION)
	{
		const uint32_t at = cmd->u32(12);
		const Asset *sp = at && at + 4 <= cmd->size ? refAsset(*cmd, at, "SpecialPowerTemplate") : nullptr;
		if (sp && sp->data)
			out.targetType = Sage::TokenObject::root(*sp).getInt("TargetType", 4);
	}
	out.upgrade = named(16, "UpgradeTemplate");
	out.object = named(20, "GameObject");
	// its button
	static std::map<uint32_t, uint32_t> buttons;	// LogicCommand -> its UnitAbilityButtonTemplate
	static bool made = false;
	const std::map<uint32_t, uint32_t> &all = byReference("UnitAbilityButtonTemplate", 4, "LogicCommand", buttons, made);
	const std::map<uint32_t, uint32_t>::const_iterator it = all.find(cmd->instanceId);
	const Asset *button = it != all.end() ? findAsset("UnitAbilityButtonTemplate", it->second) : nullptr;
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
std::vector<RA3UIData::Command> RA3UIData::commandSet(const char *gameObject)
{
	std::vector<Command> out;
	const Asset *go = gameObject && TheSageAssetManager ? TheSageAssetManager->find("GameObject", gameObject) : nullptr;
	if (!go || !go->data)
		return out;
	const uint32_t slot = Sage::TokenObject::root(*go).offset("CommandSet");
	const Asset *set = slot ? refAsset(*go, slot, "LogicCommandSet") : nullptr;
	if (!set || !set->data || set->size < 12)
		return out;
	const uint32_t count = set->u32(4), list = set->u32(8);
	for (uint32_t k = 0; k < count && list && static_cast<uint64_t>(list) + 4 * (k + 1) <= set->size; ++k)
	{
		const Asset *cmd = refAsset(*set, list + 4 * k, "LogicCommand");
		Command c;
		if (cmd && command(cmd->instanceName(), c))
			out.push_back(c);
	}
	return out;
}
