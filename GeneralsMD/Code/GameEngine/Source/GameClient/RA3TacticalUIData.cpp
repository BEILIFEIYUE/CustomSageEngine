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

// ---------------------------------------------------------------------------
// RA3TacticalUIData.cpp -- OpenCNC (Red Alert 3, Phase 3 Tactical UI Parity):
// Client-only loader and IDA-verified runtime dispatch for all 77+ Phase 3
// tactical UI, cursor, hotkey, quick-chat, decal, display, and font assets.
// ---------------------------------------------------------------------------

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "GameClient/RA3ContextOrders.h"
#include "GameClient/RA3InGameUI.h"
#include "GameClient/RA3MouseCursors.h"
#include "GameClient/RA3TacticalUIData.h"

#include "Common/ActionManager.h"
#include "Common/SageTextCase.h"
#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/SageAssetManager.h"
#include "Common/SageXmlView.h"
#include "Common/ThingTemplate.h"
#include "GameClient/Drawable.h"
#include "GameClient/Display.h"
#include "GameClient/GameText.h"
#include "GameClient/InGameUI.h"
#include "GameClient/KeyDefs.h"
#include "GameClient/MetaEvent.h"
#include "GameClient/RA3HotKeys.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/RA3OpenContain.h"
#include "GameLogic/Module/RA3EngineerContain.h"
#include "GameLogic/Module/RA3InfiltratorContain.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <unordered_map>

namespace RA3TacticalUIData
{

namespace
{

const Sage::Asset *newestAsset(Sage::AssetDatabase &db, const Sage::Asset *listed)
{
	if (!listed)
		return nullptr;
	const Sage::Asset *a = db.find(listed->typeId, listed->instanceId);
	if (!a || !db.ensureData(a))
		return nullptr;
	return a;
}

const Sage::Asset *firstOfType(Sage::AssetDatabase &db, const char *typeName)
{
	const std::vector<const Sage::Asset *> &all = db.all(Sage::hash(typeName));
	if (all.empty())
		return nullptr;
	return newestAsset(db, all.back());
}

std::string refInstanceName(Sage::AssetDatabase &db, const Sage::XmlView &v, const char *field)
{
	(void)db;
	const Sage::Asset *r = v.ref(field);
	if (r)
	{
		const char *in = r->instanceName();
		if (in && *in)
			return std::string(in);
		if (r->name && *r->name)
			return std::string(r->name);
	}
	const Sage::XmlField *f = v.field(field);
	if (f && v.asset())
	{
		const uint32_t iid = v.id(field);
		if (iid != 0)
		{
			for (uint32_t i = 0; i < v.asset()->refCount; ++i)
			{
				if (v.asset()->refs[i].instanceId == iid)
				{
					const Sage::Asset *found = db.find(v.asset()->refs[i].typeId, iid);
					if (found && found->instanceName() && *found->instanceName())
						return std::string(found->instanceName());
				}
			}
		}
	}
	return std::string();
}

std::string hotKeySlotNameById(Sage::AssetDatabase &db, const Sage::XmlLayout &layout, uint32_t iid)
{
	if (iid == 0)
		return std::string();
	const Sage::Asset *a = newestAsset(db, db.find(Sage::hash("HotKeySlot"), iid));
	if (!a)
		return std::string();
	const Sage::XmlView sv = Sage::XmlView::of(a, layout);
	if (sv.valid())
	{
		const std::string n = sv.string("Name");
		if (!n.empty())
			return n;
	}
	const char *in = a->instanceName();
	return (in && *in) ? std::string(in) : std::string();
}

void readColor3(const Sage::XmlView &c, uint8_t out[3])
{
	if (!c.valid())
		return;
	out[0] = static_cast<uint8_t>(c.integer("R", out[0]));
	out[1] = static_cast<uint8_t>(c.integer("G", out[1]));
	out[2] = static_cast<uint8_t>(c.integer("B", out[2]));
}

uint32_t readColor4ARGB(const Sage::XmlView &c, uint32_t defARGB)
{
	if (!c.valid())
		return defARGB;
	const uint32_t r = static_cast<uint32_t>(c.integer("R", (defARGB >> 16) & 0xFFu)) & 0xFFu;
	const uint32_t g = static_cast<uint32_t>(c.integer("G", (defARGB >> 8) & 0xFFu)) & 0xFFu;
	const uint32_t b = static_cast<uint32_t>(c.integer("B", defARGB & 0xFFu)) & 0xFFu;
	const uint32_t a = static_cast<uint32_t>(c.integer("A", (defARGB >> 24) & 0xFFu)) & 0xFFu;
	return (a << 24) | (r << 16) | (g << 8) | b;
}

FontSpec readFontDesc(const Sage::XmlView &f, const char *defName, uint32_t defSize, bool defBold)
{
	FontSpec out;
	out.name = defName;
	out.size = defSize;
	out.bold = defBold;
	if (!f.valid())
		return out;
	const std::string n = f.string("Name");
	if (!n.empty())
		out.name = n;
	out.size = static_cast<uint32_t>(std::max<int32_t>(1, f.integer("Size", static_cast<int32_t>(defSize))));
	out.bold = f.boolean("Bold", defBold);
	return out;
}

SimpleHelp readSimpleHelp(const Sage::XmlView &h)
{
	SimpleHelp out;
	if (!h.valid())
		return out;
	out.title = h.string("Title");
	out.description = h.string("Description");
	out.typeDescription = h.string("TypeDescription");
	out.instructions = h.string("Instructions");
	return out;
}

struct TacticalAttackCursors
{
	bool valid = false;
	std::string attackObject = "AttackObject";
	std::string forceAttackObject = "ForceAttackObject";
	std::string forceAttackGround = "ForceAttackGround";
	std::string explosiveCharge = "ExplosiveCharge";
	std::string clearGarrison = "ClearGarrison";
	std::string disguise = "Disguise";
	std::string callAirstrike = "CallAirstrike";
};

struct TacticalEnterCursors
{
	bool valid = false;
	std::string defaultCursor = "Enter";
	std::string contestCursor = "ClearGarrison";
	std::map<int, std::string> infiltratorByEffect;
};

struct TacticalSellCursors
{
	bool valid = false;
	std::string defaultValid = "SellAllies";
	std::string defaultInvalid = "CantSellAllies";
	std::map<int, std::pair<std::string, std::string>> byFaction; // 0 Allies, 1 Soviet, 2 Japan
};

struct TacticalState
{
	bool loaded = false;
	const SageAssetManager *loadedMgr = nullptr;
	SummaryStats stats;

	std::vector<QuickChatMessageEntry> quickChatList;
	std::unordered_map<std::string, size_t> quickChatById;
	std::unordered_map<uint32_t, size_t> quickChatByHash;
	QuickChatDisplayData quickChatMenu;

	std::unordered_map<std::string, std::string> mappableKeys; // lower id -> KeyDef
	std::string fontDir;
	std::vector<FontDefaultEntry> fontDefaults;
	std::unordered_map<std::string, FontTranslationEntry> fontTranslations; // lower name -> entry

	BasicMouseCursorsSpec basicCursors;
	ConnectionLineManagerSpec connLineMgr;
	std::vector<HotKeyDefEntry> debugHotKeys;
	std::string takeScreenShotSlot;
	std::string reloadRapidIterationSlot;
	LocalBuildListMonitorSpec buildListMonitor;
	std::vector<CommandButtonFactionSpec> cmdButtonFactions;
	CoopTintingSpec coopTint;
	DestinationMarkerData destMarker;
	DecalGridData grid;
	WorldBuilderDecalGridData wbGrid;
	FloatingTextDataSpec floating;
	MessageDisplayDataSpec message;
	SubtitleDisplayDataSpec subtitle;
	TimerDisplayDataSpec timer;
	DragSelectionData drag;
	RadarObjectsLayerSpec radarLayer;

	std::unordered_map<std::string, std::string> hudElementSlots; // lower ElementId enum name -> HotKeySlot
	std::unordered_map<std::string, SimpleHelp> buttonHelps;      // lower type name -> SimpleHelp
	std::map<int, SimpleHelp> buildQueueSubTabHelp;
	std::map<int, SimpleHelp> buildQueueTypeTabHelp;
	std::map<int, SimpleHelp> stanceHelp;
	std::string exitContainerTitleFmt;
	std::string exitContainerDesc;
	std::string techPointSound = "U_PowerPointReceived";
	std::string redAlertReadySound, redAlertSound;	///< Uprising's (0xACC030)
	std::string voiceToggleSlot, voiceTalkSlot;
	SimpleHelp voiceModeHelp, voiceTalkHelp;

	TacticalAttackCursors cmdAttack;
	std::string cmdAttackMoveNormal = "AttackMoveTo";
	std::string cmdAttackMoveForced = "ForceAttackMoveTo";
	std::string cmdCommUnattachedBeacon = "PlaceMpBeacon";
	std::string cmdCommAttachedBeacon = "PlaceMpBeaconAttached";
	std::string cmdCommPingRadar = "PingRadar";
	bool cmdCommHasFilter = false;
	BeaconTypeCursorSpec allySignal;
	std::string cmdDockCursor = "Dock";
	TacticalEnterCursors cmdEnter;
	std::string cmdForceAttackObj = "ForceAttackObject";
	std::string cmdForceAttackGnd = "ForceAttackGround";
	std::string cmdForceMoveCursor = "ForceMoveTo";
	std::string cmdGetCrateCursor = "GetCrate";
	std::string cmdHarvestCursor;
	std::string cmdMineOreCursor = "MineOre";
	std::string cmdMiscCombine, cmdMiscChargeDefenses = "ChargeDefenses", cmdMiscConversionBeam;
	std::string cmdMoveForward = "MoveTo", cmdMoveReverse = "ReverseMoveTo";
	std::vector<BeaconTypeCursorSpec> cmdPlaceAIBeacons;
	std::string cmdPlaceRallyCursor = "SetRallyPoint";
	std::string cmdPlaceWallCursor;
	std::string cmdReverseMoveCursor = "ReverseMoveTo";
	std::string cmdSelectCursor = "Selecting";
	std::string cmdSelectTakeAllySlot, cmdSelectGiveAllySlot;
	TacticalSellCursors cmdSell;
	std::string cmdSetRallyCursor = "SetRallyPoint";
	std::string cmdRepairValid = "ToggleRepair", cmdRepairInvalid = "CantToggleRepair";

	std::string telestratorCursor = "TelestratorDraw";
	float radarTelestratorSustainSec = 10.0f;
	float radarTelestratorFadeSec = 2.0f;

	std::vector<GroupSelectionSlotSet> groupSlots;
	LookAtSpec lookAt;
	std::string mainBarRefinementSlot;
	std::map<int, std::string> mainBarQueueSlots;
	std::vector<std::string> mainBarButtonSlots;
	std::unordered_map<std::string, std::string> miscHotKeySlots;
	std::map<int, std::string> miscStanceSlots;
	std::vector<std::string> powerSlots;
	std::vector<std::string> abilitySlots;
};

TacticalState g_ui;

QuickChatMenuEntry readQuickChatMenuItem(Sage::AssetDatabase &db, const Sage::XmlView &item,
                                         const std::unordered_map<uint32_t, size_t> &byHash)
{
	QuickChatMenuEntry out;
	out.title = item.string("Title");
	if (item.has("ChatDestination"))
	{
		out.hasChatDestination = true;
		out.chatDestination = item.integer("ChatDestination", 0);
	}
	for (const Sage::XmlView &grp : item.list("ChatMessageGroup"))
	{
		QuickChatGroupEntry g;
		g.faction = grp.integer("Faction", 0);
		for (const Sage::XmlView &cm : grp.list("ChatMessage"))
		{
			const uint32_t refHash = cm.id("MessageRef");
			if (refHash == 0)
				continue;
			auto it = byHash.find(refHash);
			if (it != byHash.end() && it->second < g_ui.quickChatList.size())
				g.messageRefs.push_back(g_ui.quickChatList[it->second].id);
			else if (const Sage::Asset *qa = db.find(Sage::hash("UIQuickChatMessage"), refHash))
				if (qa->instanceName() && *qa->instanceName())
					g.messageRefs.push_back(qa->instanceName());
		}
		out.groups.push_back(g);
	}
	for (const Sage::XmlView &sub : item.list("MenuItem"))
		out.children.push_back(readQuickChatMenuItem(db, sub, byHash));
	const Sage::XmlView closeV = item.child("CloseMenuItem");
	if (closeV.valid())
		out.closeTitle = closeV.string("Title");
	return out;
}

DecalSettingData readDecalSettings(Sage::AssetDatabase &db, const Sage::XmlView &v,
                                   uint8_t defLegalR, uint8_t defLegalG, uint8_t defLegalB,
                                   uint8_t defInvR, uint8_t defInvG, uint8_t defInvB)
{
	DecalSettingData d;
	d.legalColor[0] = defLegalR; d.legalColor[1] = defLegalG; d.legalColor[2] = defLegalB;
	d.invalidColor[0] = defInvR; d.invalidColor[1] = defInvG; d.invalidColor[2] = defInvB;
	if (!v.valid())
		return d;
	d.validTexture = refInstanceName(db, v, "ValidTexture");
	d.invalidTexture = refInstanceName(db, v, "InvalidTexture");
	d.opacity = v.real("Opacity", 0.5f);
	readColor3(v.child("LegalColor"), d.legalColor);
	readColor3(v.child("InvalidColor"), d.invalidColor);
	return d;
}

DestinationMarkerRenderData readDestRenderInfo(Sage::AssetDatabase &db, const Sage::XmlView &v)
{
	DestinationMarkerRenderData r;
	if (!v.valid())
		return r;
	r.model = refInstanceName(db, v, "Model");
	r.zBias = v.real("ZBias", 0.0f);
	const Sage::XmlView c = v.child("Color");
	if (c.valid())
	{
		r.color[0] = c.real("R", 1.0f);
		r.color[1] = c.real("G", 1.0f);
		r.color[2] = c.real("B", 1.0f);
	}
	return r;
}

int factionIndexOfName(const char *faction)
{
	if (!faction)
		return -1;
	if (_stricmp(faction, "Allies") == 0)
		return 0;
	if (_stricmp(faction, "Soviet") == 0)
		return 1;
	if (_stricmp(faction, "Japan") == 0)
		return 2;
	return -1;
}

} // namespace

//-------------------------------------------------------------------------------------------------
Bool tacticalUIDataOn()
{
	const char *v = getenv("GGC_RA3_TACTICAL_UI_DATA_OLD");
	return TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

//-------------------------------------------------------------------------------------------------
Bool tacticalCursorsOn()
{
	const char *v = getenv("GGC_RA3_TACTICAL_CURSORS_OLD");
	return TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

//-------------------------------------------------------------------------------------------------
void reset()
{
	g_ui = TacticalState();
}

//-------------------------------------------------------------------------------------------------
void ensureLoaded()
{
	if (!TheGlobalData || !TheGlobalData->m_ra3Only || !TheSageAssetManager)
		return;
	if (g_ui.loaded && g_ui.loadedMgr == TheSageAssetManager)
		return;

	g_ui = TacticalState();
	g_ui.loaded = true;
	g_ui.loadedMgr = TheSageAssetManager;

	const Sage::XmlLayout *layout = Sage::structLayout();
	if (!layout)
		return;
	Sage::AssetDatabase &db = TheSageAssetManager->database();
	uint32_t typesLoaded = 0;

	// 1. UIQuickChatMessage (228)
	{
		const std::vector<const Sage::Asset *> &all = db.all(Sage::hash("UIQuickChatMessage"));
		if (!all.empty())
			++typesLoaded;
		for (const Sage::Asset *listed : all)
		{
			const Sage::Asset *a = newestAsset(db, listed);
			const Sage::XmlView v = Sage::XmlView::of(a, *layout);
			if (!v.valid())
				continue;
			QuickChatMessageEntry e;
			e.id = a->instanceName() ? a->instanceName() : "";
			e.messageText = v.string("MessageText");
			e.sound = refInstanceName(db, v, "Sound");
			const size_t idx = g_ui.quickChatList.size();
			g_ui.quickChatList.push_back(e);
			if (!e.id.empty())
				g_ui.quickChatById[Sage::lowerCase(e.id)] = idx;
			g_ui.quickChatByHash[a->instanceId] = idx;
		}
	}

	// 2. MappableKey (92)
	{
		const std::vector<const Sage::Asset *> &all = db.all(Sage::hash("MappableKey"));
		if (!all.empty())
			++typesLoaded;
		for (const Sage::Asset *listed : all)
		{
			const Sage::Asset *a = newestAsset(db, listed);
			const Sage::XmlView v = Sage::XmlView::of(a, *layout);
			if (!v.valid())
				continue;
			const std::string kd = v.string("KeyDef");
			const char *an = a->instanceName();
			if (an && *an && !kd.empty())
				g_ui.mappableKeys[Sage::lowerCase(an)] = kd;
		}
	}

	// 3. FontDefaultSetting (3)
	{
		const std::vector<const Sage::Asset *> &all = db.all(Sage::hash("FontDefaultSetting"));
		if (!all.empty())
			++typesLoaded;
		for (const Sage::Asset *listed : all)
		{
			const Sage::Asset *a = newestAsset(db, listed);
			const Sage::XmlView v = Sage::XmlView::of(a, *layout);
			if (!v.valid())
				continue;
			FontDefaultEntry e;
			e.name = v.string("Name");
			e.hasSize = v.has("Size");
			if (e.hasSize)
				e.size = static_cast<uint32_t>(std::max<int32_t>(0, v.integer("Size", 0)));
			const Sage::XmlView s = v.child("Settings");
			e.antiAliased = s.valid() ? s.boolean("AntiAliased", true) : true;
			if (!e.name.empty())
				g_ui.fontDefaults.push_back(e);
		}
	}

	// 4. FontTranslation (2)
	{
		const std::vector<const Sage::Asset *> &all = db.all(Sage::hash("FontTranslation"));
		if (!all.empty())
			++typesLoaded;
		for (const Sage::Asset *listed : all)
		{
			const Sage::Asset *a = newestAsset(db, listed);
			const Sage::XmlView v = Sage::XmlView::of(a, *layout);
			if (!v.valid())
				continue;
			FontTranslationEntry e;
			e.name = v.string("Name");
			e.translateX = v.real("TranslateX", 0.0f);
			e.translateY = v.real("TranslateY", 0.0f);
			if (!e.name.empty())
				g_ui.fontTranslations[Sage::lowerCase(e.name)] = e;
		}
	}

	// 5. FontDirectory (1)
	if (const Sage::Asset *a = firstOfType(db, "FontDirectory"))
	{
		const Sage::XmlView v = Sage::XmlView::of(a, *layout);
		if (v.valid())
		{
			++typesLoaded;
			g_ui.fontDir = v.string("Path");
		}
	}

	// 6. BasicMouseCursors (1)
	if (const Sage::Asset *a = firstOfType(db, "BasicMouseCursors"))
	{
		const Sage::XmlView v = Sage::XmlView::of(a, *layout);
		if (v.valid())
		{
			++typesLoaded;
			g_ui.basicCursors.valid = true;
			g_ui.basicCursors.normal = refInstanceName(db, v, "Normal");
			g_ui.basicCursors.arrow = refInstanceName(db, v, "Arrow");
			g_ui.basicCursors.invalid = refInstanceName(db, v, "Invalid");
			g_ui.basicCursors.enterText = refInstanceName(db, v, "EnterText");
		}
	}

	// 7. ConnectionLineManager (1)
	if (const Sage::Asset *a = firstOfType(db, "ConnectionLineManager"))
	{
		const Sage::XmlView v = Sage::XmlView::of(a, *layout);
		if (v.valid())
		{
			++typesLoaded;
			g_ui.connLineMgr.valid = true;
			const Sage::XmlView fx = v.child("FXShader");
			if (fx.valid())
			{
				g_ui.connLineMgr.shaderName = fx.string("ShaderName");
				g_ui.connLineMgr.techniqueName = fx.string("TechniqueName");
				g_ui.connLineMgr.techniqueIndex = static_cast<uint8_t>(fx.integer("TechniqueIndex", 0));
				for (const Sage::XmlView &c : fx.list("Constants"))
					if (c.string("Name") == "LineTexture")
						g_ui.connLineMgr.lineTexture = refInstanceName(db, c, "Value");
			}
		}
	}

	// 8. DebugHotKeys (1)
	if (const Sage::Asset *a = firstOfType(db, "DebugHotKeys"))
	{
		const Sage::XmlView v = Sage::XmlView::of(a, *layout);
		if (v.valid())
		{
			++typesLoaded;
			for (const Sage::XmlView &hk : v.child("Map").list("HotKey"))
			{
				HotKeyDefEntry e;
				e.slot = refInstanceName(db, hk, "Slot");
				e.key = refInstanceName(db, hk, "Key");
				const std::vector<uint32_t> fw = hk.flagWords("Modifiers");
				e.modifiers = fw.empty() ? 0u : fw[0];
				g_ui.debugHotKeys.push_back(e);
			}
		}
	}

	// 9. GeneralHotKeySlots (1)
	if (const Sage::Asset *a = firstOfType(db, "GeneralHotKeySlots"))
	{
		const Sage::XmlView v = Sage::XmlView::of(a, *layout);
		if (v.valid())
		{
			++typesLoaded;
			g_ui.takeScreenShotSlot = refInstanceName(db, v, "TakeScreenShot");
			g_ui.reloadRapidIterationSlot = refInstanceName(db, v, "ReloadRapidIterationFeature");
		}
	}

	// 10. LocalBuildListMonitor (1)
	if (const Sage::Asset *a = firstOfType(db, "LocalBuildListMonitor"))
	{
		const Sage::XmlView v = Sage::XmlView::of(a, *layout);
		if (v.valid())
		{
			++typesLoaded;
			g_ui.buildListMonitor.valid = true;
			g_ui.buildListMonitor.timeBetweenUpdatesSec = v.real("TimeBetweenUpdates", 0.25f);
			g_ui.buildListMonitor.updatesToSkipAfterStart = static_cast<uint32_t>(v.integer("UpdatesToSkipAfterStart", 4));
			g_ui.buildListMonitor.updatesToSkipAfterSaveFileLoad = static_cast<uint32_t>(v.integer("UpdatesToSkipAfterSaveFileLoad", 2));
			g_ui.buildListMonitor.updatesToSkipAfterTargetPlayerChanges = static_cast<uint32_t>(v.integer("UpdatesToSkipAfterTargetPlayerChanges", 2));
			g_ui.buildListMonitor.hasProducerFilter = v.child("ProducerObjectFilter").valid();
		}
	}

	// 11. UICommandButton (1)
	if (const Sage::Asset *a = firstOfType(db, "UICommandButton"))
	{
		const Sage::XmlView v = Sage::XmlView::of(a, *layout);
		if (v.valid())
		{
			++typesLoaded;
			for (const Sage::XmlView &fs : v.list("FactionSettings"))
			{
				CommandButtonFactionSpec f;
				f.faction = fs.integer("Faction", 0);
				f.lockedImage = refInstanceName(db, fs, "LockedImage");
				readColor3(fs.child("ImageTintColor"), f.tintColor);
				g_ui.cmdButtonFactions.push_back(f);
			}
		}
	}

	// 12. UICoopTinting (1)
	if (const Sage::Asset *a = firstOfType(db, "UICoopTinting"))
	{
		const Sage::XmlView v = Sage::XmlView::of(a, *layout);
		if (v.valid())
		{
			++typesLoaded;
			g_ui.coopTint.valid = true;
			g_ui.coopTint.fadeInFrames = v.integer("FadeInFrames", 3);
			g_ui.coopTint.fadeOutFrames = v.integer("FadeOutFrames", 3);
			g_ui.coopTint.sustainFrames = v.integer("SustainFrames", 10);
			g_ui.coopTint.tintFrequency = v.real("TintFrequency", 0.3f);
			g_ui.coopTint.tintAmplitude = v.real("TintAmplitude", 0.5f);
			readColor3(v.child("TintColor"), g_ui.coopTint.tintColor);
		}
	}

	// 13. UIDecalDestinationMarker (1)
	if (const Sage::Asset *a = firstOfType(db, "UIDecalDestinationMarker"))
	{
		const Sage::XmlView v = Sage::XmlView::of(a, *layout);
		if (v.valid())
		{
			++typesLoaded;
			g_ui.destMarker.valid = true;
			g_ui.destMarker.defaultRender = readDestRenderInfo(db, v.child("DefaultRenderInfo"));
			for (const Sage::XmlView &dt : v.list("DestinationTypeSettings"))
			{
				const int dtype = dt.integer("DestinationType", 0);
				g_ui.destMarker.byType[dtype] = readDestRenderInfo(db, dt.child("RenderInfo"));
			}
		}
	}

	// 14. UIDecalGrid (1)
	if (const Sage::Asset *a = firstOfType(db, "UIDecalGrid"))
	{
		const Sage::XmlView v = Sage::XmlView::of(a, *layout);
		if (v.valid())
		{
			++typesLoaded;
			g_ui.grid.valid = true;
			g_ui.grid.wallTexture = refInstanceName(db, v, "WallTexture");
			g_ui.grid.wallOpacity = v.real("WallOpacity", 0.75f);
			readColor3(v.child("WallDecalColor"), g_ui.grid.wallColor);
			g_ui.grid.primary = readDecalSettings(db, v.child("PrimarySettings"), 0, 255, 0, 255, 0, 0);
			g_ui.grid.secondary = readDecalSettings(db, v.child("SecondarySettings"), 155, 155, 155, 155, 0, 0);
		}
	}

	// 15. UIWorldBuilderDecalGrid (1)
	if (const Sage::Asset *a = firstOfType(db, "UIWorldBuilderDecalGrid"))
	{
		const Sage::XmlView v = Sage::XmlView::of(a, *layout);
		if (v.valid())
		{
			++typesLoaded;
			g_ui.wbGrid.valid = true;
			g_ui.wbGrid.texture = refInstanceName(db, v, "Texture");
			g_ui.wbGrid.opacity = v.real("Opacity", 0.5f);
			readColor3(v.child("Color"), g_ui.wbGrid.color);
		}
	}

	// 16. UIFloatingTextDisplay (1)
	if (const Sage::Asset *a = firstOfType(db, "UIFloatingTextDisplay"))
	{
		const Sage::XmlView v = Sage::XmlView::of(a, *layout);
		if (v.valid())
		{
			++typesLoaded;
			g_ui.floating.valid = true;
			g_ui.floating.timeOutSec = v.real("TimeOut", 1.0f);
			g_ui.floating.moveUpSpeed = v.real("MoveUpSpeed", 2.0f);
			g_ui.floating.moveVanishRate = v.real("MoveVanishRate", 0.2f);
			g_ui.floating.font = readFontDesc(v.child("Font"), "Lucida Sans", 18, true);
		}
	}

	// 17. UIMessageDisplay (1)
	if (const Sage::Asset *a = firstOfType(db, "UIMessageDisplay"))
	{
		const Sage::XmlView v = Sage::XmlView::of(a, *layout);
		if (v.valid())
		{
			++typesLoaded;
			g_ui.message.valid = true;
			g_ui.message.delaySec = v.real("Delay", 75.0f);
			readColor3(v.child("Color1"), g_ui.message.color1);
			readColor3(v.child("Color2"), g_ui.message.color2);
			g_ui.message.font = readFontDesc(v.child("Font"), "Lucida Sans", 12, true);
		}
	}

	// 16b/17b. CC3 1.9 / KW 1.02 InGameUISettings FloatingText & Message (0x007F1CEC, InGameUISettingsCommon.xml)
	if (Sage::cc3AutoDepositOn() && (!g_ui.floating.valid || !g_ui.message.valid))
	{
		if (const Sage::Asset *a = firstOfType(db, "InGameUISettings"))
		{
			const Sage::XmlView v = Sage::XmlView::of(a, *layout);
			if (v.valid())
			{
				if (!g_ui.floating.valid)
				{
					const Sage::XmlView ft = v.child("FloatingText");
					if (ft.valid())
					{
						++typesLoaded;
						g_ui.floating.valid = true;
						g_ui.floating.timeOutSec = ft.real("TimeOut", 1.0f);
						g_ui.floating.moveUpSpeed = ft.real("MoveUpSpeed", 30.0f);
						g_ui.floating.moveVanishRate = ft.real("MoveVanishRate", 3.0f);
						g_ui.floating.font = readFontDesc(ft.child("Font"), "RussellSquare", 18, true);
					}
				}
				if (!g_ui.message.valid)
				{
					const Sage::XmlView msg = v.child("Message");
					if (msg.valid())
					{
						++typesLoaded;
						g_ui.message.valid = true;
						g_ui.message.delaySec = msg.real("Delay", 5.0f);
						readColor3(msg.child("Color1"), g_ui.message.color1);
						readColor3(msg.child("Color2"), g_ui.message.color2);
						g_ui.message.font = readFontDesc(msg.child("Font"), "RussellSquare", 12, false);
					}
				}
			}
		}
	}

	// 18. UISubtitleDisplay (1)
	if (const Sage::Asset *a = firstOfType(db, "UISubtitleDisplay"))
	{
		const Sage::XmlView v = Sage::XmlView::of(a, *layout);
		if (v.valid())
		{
			++typesLoaded;
			g_ui.subtitle.valid = true;
			g_ui.subtitle.holdTimeSec = v.real("HoldTime", 20.0f);
			g_ui.subtitle.lineCount = v.integer("LineCount", 8);
			g_ui.subtitle.font = readFontDesc(v.child("Font"), "Lucida Sans", 14, false);
			g_ui.subtitle.panelColorARGB = readColor4ARGB(v.child("PanelColor"), 0x80000000u);
			readColor3(v.child("TextColor"), g_ui.subtitle.textColor);
		}
	}

	// 19. UITimerDisplay (1)
	if (const Sage::Asset *a = firstOfType(db, "UITimerDisplay"))
	{
		const Sage::XmlView v = Sage::XmlView::of(a, *layout);
		if (v.valid())
		{
			++typesLoaded;
			g_ui.timer.valid = true;
			g_ui.timer.flashDurationSec = v.real("FlashDuration", 0.5f);
			const Sage::XmlView p = v.child("Position");
			if (p.valid())
			{
				g_ui.timer.posX = p.real("x", 0.0f);
				g_ui.timer.posY = p.real("y", 0.0f);
			}
			readColor3(v.child("FlashColor"), g_ui.timer.flashColor);
			g_ui.timer.normalFont = readFontDesc(v.child("NormalFont"), "Lucida Sans", 18, true);
			readColor3(v.child("NormalColor"), g_ui.timer.normalColor);
			g_ui.timer.readyFont = readFontDesc(v.child("ReadyFont"), "Lucida Sans", 18, true);
			readColor3(v.child("ReadyColor"), g_ui.timer.readyColor);
			g_ui.timer.centered = v.boolean("Centered", false);
		}
	}

	// 20. UIMouseDragSelectionFeedback (1)
	if (const Sage::Asset *a = firstOfType(db, "UIMouseDragSelectionFeedback"))
	{
		const Sage::XmlView v = Sage::XmlView::of(a, *layout);
		if (v.valid())
		{
			++typesLoaded;
			g_ui.drag.valid = true;
			g_ui.drag.boxEdgeWidth = v.real("BoxEdgeWidth", 2.0f);
			g_ui.drag.lassoWidth = v.real("LassoWidth", 2.0f);
			g_ui.drag.boxColorARGB = readColor4ARGB(v.child("BoxColor"), 0xBBFFB60Eu);
			g_ui.drag.lassoColorARGB = readColor4ARGB(v.child("LassoColor"), 0xBBFFB60Eu);
		}
	}

	// 21. UIRadarObjectsLayer (1)
	if (const Sage::Asset *a = firstOfType(db, "UIRadarObjectsLayer"))
	{
		const Sage::XmlView v = Sage::XmlView::of(a, *layout);
		if (v.valid())
		{
			++typesLoaded;
			g_ui.radarLayer.valid = true;
			g_ui.radarLayer.minUnitDotSize = static_cast<uint32_t>(std::max<int32_t>(1, v.integer("MinUnitDotSize", 3)));
			g_ui.radarLayer.minStructureDotSize = static_cast<uint32_t>(std::max<int32_t>(1, v.integer("MinStructureDotSize", 5)));
			g_ui.radarLayer.neutralColorARGB = readColor4ARGB(v.child("NeutralColor"), 0xFFFFFFFFu);
			for (const Sage::XmlView &si : v.list("SpecialIcon"))
			{
				RadarSpecialIconSpec icon;
				icon.image = refInstanceName(db, si, "Image");
				const Sage::XmlView off = si.child("ImageOffset");
				if (off.valid())
				{
					icon.offsetX = off.real("x", 0.0f);
					icon.offsetY = off.real("y", 0.0f);
				}
				g_ui.radarLayer.specialIcons.push_back(icon);
			}
		}
	}

	// 22. UIMouseHUDElementHotKeyGate (1)
	if (const Sage::Asset *a = firstOfType(db, "UIMouseHUDElementHotKeyGate"))
	{
		const Sage::XmlView v = Sage::XmlView::of(a, *layout);
		if (v.valid())
		{
			++typesLoaded;
			for (const Sage::XmlView &m : v.list("ElementHotKeyMapping"))
			{
				const char *ename = m.enumName("ElementId");
				const std::string slot = refInstanceName(db, m, "HotKeySlot");
				if (ename && *ename && !slot.empty())
					g_ui.hudElementSlots[Sage::lowerCase(ename)] = slot;
			}
		}
	}

	// 23..42: All simple MouseOverHelp button types (18 Phase 3 + 2 Phase 4/5 HUD buttons in Settings.xml)
	static const char *const kSimpleHelpButtonTypes[] = {
		"UIMouseTacticalAttackMoveButton",
		"UIMouseTacticalCoOpAIButtonsAssaultButton",
		"UIMouseTacticalCoOpAIButtonsHelpButton",
		"UIMouseTacticalCoOpAIButtonsHoldObjectButton",
		"UIMouseTacticalCoOpAIButtonsHoldPositionButton",
		"UIMouseTacticalCoOpAIButtonsNormalButton",
		"UIMouseTacticalFastForwardButton",
		"UIMouseTacticalForceAttackButton",
		"UIMouseTacticalForceAttackMoveButton",
		"UIMouseTacticalForceMoveButton",
		"UIMouseTacticalOpenAdvancedCommandsButton",
		"UIMouseTacticalPauseButton",
		"UIMouseTacticalPlanningModeButton",
		"UIMouseTacticalReverseMoveButton",
		"UIMouseTacticalSelectionRefinementTab",
		"UIMouseTacticalSellModeButton",
		"UIMouseTacticalStopButton",
		"UIMouseTacticalThreatMeter",
		"UIMouseTacticalToggleRepairModeButton",
		"UIMouseTacticalWaypointModeButton",
		"UIMouseTacticalUnitIntroButton",
		"UIMouseTacticalDeactivateMissionHotSpotsButton",
	};
	uint32_t buttonHelpCount = 0;
	for (const char *typeName : kSimpleHelpButtonTypes)
	{
		if (const Sage::Asset *a = firstOfType(db, typeName))
		{
			const Sage::XmlView v = Sage::XmlView::of(a, *layout);
			if (v.valid())
			{
				++typesLoaded;
				++buttonHelpCount;
				g_ui.buttonHelps[Sage::lowerCase(typeName)] = readSimpleHelp(v.child("MouseOverHelp"));
			}
		}
	}

	// UIMouseTacticalBuildQueueTab & UIMouseTacticalBuildQueueTypeTab
	if (const Sage::Asset *a = firstOfType(db, "UIMouseTacticalBuildQueueTab"))
	{
		const Sage::XmlView v = Sage::XmlView::of(a, *layout);
		if (v.valid())
		{
			++typesLoaded;
			++buttonHelpCount;
			for (const Sage::XmlView &q : v.list("QueueTypeSettings"))
				g_ui.buildQueueSubTabHelp[q.integer("QueueType", 0)] = readSimpleHelp(q.child("MouseOverHelp"));
		}
	}
	if (const Sage::Asset *a = firstOfType(db, "UIMouseTacticalBuildQueueTypeTab"))
	{
		const Sage::XmlView v = Sage::XmlView::of(a, *layout);
		if (v.valid())
		{
			++typesLoaded;
			++buttonHelpCount;
			for (const Sage::XmlView &q : v.list("QueueTypeSettings"))
				g_ui.buildQueueTypeTabHelp[q.integer("QueueType", 0)] = readSimpleHelp(q.child("MouseOverHelp"));
		}
	}

	// UIMouseTacticalSetStanceButton
	if (const Sage::Asset *a = firstOfType(db, "UIMouseTacticalSetStanceButton"))
	{
		const Sage::XmlView v = Sage::XmlView::of(a, *layout);
		if (v.valid())
		{
			++typesLoaded;
			++buttonHelpCount;
			for (const Sage::XmlView &st : v.list("StanceSettings"))
				g_ui.stanceHelp[st.integer("Stance", 0)] = readSimpleHelp(st.child("MouseOverHelp"));
		}
	}

	// UIMouseTacticalExitContainerButton
	if (const Sage::Asset *a = firstOfType(db, "UIMouseTacticalExitContainerButton"))
	{
		const Sage::XmlView v = Sage::XmlView::of(a, *layout);
		if (v.valid())
		{
			++typesLoaded;
			++buttonHelpCount;
			g_ui.exitContainerTitleFmt = v.string("HelpTitleFormat");
			g_ui.exitContainerDesc = v.string("HelpDescription");
		}
	}

	if (const Sage::Asset *a = firstOfType(db, "MiscAudio"))
	{
		const Sage::XmlView v = Sage::XmlView::of(a, *layout);
		if (v.valid() && Sage::isUprisingData())
		{
			g_ui.redAlertReadySound = refInstanceName(db, v, "GuiRedAlertAvailableSound");
			g_ui.redAlertSound = refInstanceName(db, v, "GuiRedAlertActivatedSound");
		}
	}

	// UIMouseTacticalPlayerTechStoreButton
	if (const Sage::Asset *a = firstOfType(db, "UIMouseTacticalPlayerTechStoreButton"))
	{
		const Sage::XmlView v = Sage::XmlView::of(a, *layout);
		if (v.valid())
		{
			++typesLoaded;
			++buttonHelpCount;
			g_ui.buttonHelps[Sage::lowerCase("UIMouseTacticalPlayerTechStoreButton")] = readSimpleHelp(v.child("MouseOverHelp"));
			const std::string snd = refInstanceName(db, v, "TechPointAwardedSound");
			if (!snd.empty())
				g_ui.techPointSound = snd;
		}
	}

	// UIMouseVoiceChat
	if (const Sage::Asset *a = firstOfType(db, "UIMouseVoiceChat"))
	{
		const Sage::XmlView v = Sage::XmlView::of(a, *layout);
		if (v.valid())
		{
			++typesLoaded;
			++buttonHelpCount;
			g_ui.voiceToggleSlot = refInstanceName(db, v, "ToggleModeHotKeySlot");
			g_ui.voiceTalkSlot = refInstanceName(db, v, "TalkHotKeySlot");
			g_ui.voiceModeHelp = readSimpleHelp(v.child("ModeButtonHelp"));
			g_ui.voiceTalkHelp = readSimpleHelp(v.child("TalkButtonHelp"));
		}
	}

	// All 20 UIMouseTacticalCommand* asset types
	uint32_t tacticalCmdLoaded = 0;
	if (const Sage::Asset *a = firstOfType(db, "UIMouseTacticalCommandAttack"))
	{
		const Sage::XmlView v = Sage::XmlView::of(a, *layout);
		if (v.valid())
		{
			++typesLoaded; ++tacticalCmdLoaded;
			g_ui.cmdAttack.valid = true;
			auto setIf = [&](const char *field, std::string &dst) {
				const std::string s = refInstanceName(db, v, field);
				if (!s.empty()) dst = s;
			};
			setIf("AttackObjectCursor", g_ui.cmdAttack.attackObject);
			setIf("ForceAttackObjectCursor", g_ui.cmdAttack.forceAttackObject);
			setIf("ForceAttackGroundCursor", g_ui.cmdAttack.forceAttackGround);
			setIf("ExplosiveChargeCursor", g_ui.cmdAttack.explosiveCharge);
			setIf("ClearGarrisonCursor", g_ui.cmdAttack.clearGarrison);
			setIf("DisguiseCursor", g_ui.cmdAttack.disguise);
			setIf("CallAirstrikeCursor", g_ui.cmdAttack.callAirstrike);
		}
	}
	if (const Sage::Asset *a = firstOfType(db, "UIMouseTacticalCommandAttackMove"))
	{
		const Sage::XmlView v = Sage::XmlView::of(a, *layout);
		if (v.valid())
		{
			++typesLoaded; ++tacticalCmdLoaded;
			const std::string n = refInstanceName(db, v, "NormalCursor");
			const std::string f = refInstanceName(db, v, "ForcedCursor");
			if (!n.empty()) g_ui.cmdAttackMoveNormal = n;
			if (!f.empty()) g_ui.cmdAttackMoveForced = f;
		}
	}
	if (const Sage::Asset *a = firstOfType(db, "UIMouseTacticalCommandCommunicateWithAllies"))
	{
		const Sage::XmlView v = Sage::XmlView::of(a, *layout);
		if (v.valid())
		{
			++typesLoaded; ++tacticalCmdLoaded;
			const std::string u = refInstanceName(db, v, "PlaceUnattachedBeaconCursor");
			const std::string at = refInstanceName(db, v, "PlaceAttachedBeaconCursor");
			const std::string pr = refInstanceName(db, v, "PingRadarCursor");
			if (!u.empty()) g_ui.cmdCommUnattachedBeacon = u;
			if (!at.empty()) g_ui.cmdCommAttachedBeacon = at;
			if (!pr.empty()) g_ui.cmdCommPingRadar = pr;
			g_ui.cmdCommHasFilter = v.child("BeaconAttachableObjectFilter").valid();
			g_ui.allySignal.unattachedCursor = g_ui.cmdCommUnattachedBeacon;
			g_ui.allySignal.attachedCursor = g_ui.cmdCommAttachedBeacon;
			g_ui.allySignal.canTargetObjects = true;
			g_ui.allySignal.attachable = v.child("BeaconAttachableObjectFilter");
		}
	}
	if (const Sage::Asset *a = firstOfType(db, "UIMouseTacticalCommandDock"))
	{
		const Sage::XmlView v = Sage::XmlView::of(a, *layout);
		if (v.valid())
		{
			++typesLoaded; ++tacticalCmdLoaded;
			const std::string c = refInstanceName(db, v, "Cursor");
			if (!c.empty()) g_ui.cmdDockCursor = c;
		}
	}
	if (const Sage::Asset *a = firstOfType(db, "UIMouseTacticalCommandEnter"))
	{
		const Sage::XmlView v = Sage::XmlView::of(a, *layout);
		if (v.valid())
		{
			++typesLoaded; ++tacticalCmdLoaded;
			g_ui.cmdEnter.valid = true;
			const std::string d = refInstanceName(db, v, "DefaultCursor");
			const std::string c = refInstanceName(db, v, "ContestCursor");
			if (!d.empty()) g_ui.cmdEnter.defaultCursor = d;
			if (!c.empty()) g_ui.cmdEnter.contestCursor = c;
			for (const Sage::XmlView &ie : v.list("InfiltratorEffectTypeSettings"))
			{
				const int eff = ie.integer("Effect", -1);
				const std::string cur = refInstanceName(db, ie, "Cursor");
				if (eff >= 0 && !cur.empty())
					g_ui.cmdEnter.infiltratorByEffect[eff] = cur;
			}
		}
	}
	if (const Sage::Asset *a = firstOfType(db, "UIMouseTacticalCommandForceAttack"))
	{
		const Sage::XmlView v = Sage::XmlView::of(a, *layout);
		if (v.valid())
		{
			++typesLoaded; ++tacticalCmdLoaded;
			const std::string oc = refInstanceName(db, v, "ObjectCursor");
			const std::string gc = refInstanceName(db, v, "GroundCursor");
			if (!oc.empty()) g_ui.cmdForceAttackObj = oc;
			if (!gc.empty()) g_ui.cmdForceAttackGnd = gc;
		}
	}
	if (const Sage::Asset *a = firstOfType(db, "UIMouseTacticalCommandForceMove"))
	{
		const Sage::XmlView v = Sage::XmlView::of(a, *layout);
		if (v.valid())
		{
			++typesLoaded; ++tacticalCmdLoaded;
			const std::string c = refInstanceName(db, v, "Cursor");
			if (!c.empty()) g_ui.cmdForceMoveCursor = c;
		}
	}
	if (const Sage::Asset *a = firstOfType(db, "UIMouseTacticalCommandGetCrate"))
	{
		const Sage::XmlView v = Sage::XmlView::of(a, *layout);
		if (v.valid())
		{
			++typesLoaded; ++tacticalCmdLoaded;
			const std::string c = refInstanceName(db, v, "Cursor");
			if (!c.empty()) g_ui.cmdGetCrateCursor = c;
		}
	}
	if (const Sage::Asset *a = firstOfType(db, "UIMouseTacticalCommandHarvest"))
	{
		const Sage::XmlView v = Sage::XmlView::of(a, *layout);
		if (v.valid())
		{
			++typesLoaded; ++tacticalCmdLoaded;
			g_ui.cmdHarvestCursor = refInstanceName(db, v, "Cursor");
		}
	}
	if (const Sage::Asset *a = firstOfType(db, "UIMouseTacticalCommandMineOre"))
	{
		const Sage::XmlView v = Sage::XmlView::of(a, *layout);
		if (v.valid())
		{
			++typesLoaded; ++tacticalCmdLoaded;
			const std::string c = refInstanceName(db, v, "Cursor");
			if (!c.empty()) g_ui.cmdMineOreCursor = c;
		}
	}
	if (const Sage::Asset *a = firstOfType(db, "UIMouseTacticalCommandMisc"))
	{
		const Sage::XmlView v = Sage::XmlView::of(a, *layout);
		if (v.valid())
		{
			++typesLoaded; ++tacticalCmdLoaded;
			g_ui.cmdMiscCombine = refInstanceName(db, v, "CombineCursor");
			const std::string cd = refInstanceName(db, v, "ChargeDefensesCursor");
			if (!cd.empty()) g_ui.cmdMiscChargeDefenses = cd;
			g_ui.cmdMiscConversionBeam = refInstanceName(db, v, "ConversionBeamCursor");
		}
	}
	if (const Sage::Asset *a = firstOfType(db, "UIMouseTacticalCommandMove"))
	{
		const Sage::XmlView v = Sage::XmlView::of(a, *layout);
		if (v.valid())
		{
			++typesLoaded; ++tacticalCmdLoaded;
			const std::string f = refInstanceName(db, v, "ForwardCursor");
			const std::string r = refInstanceName(db, v, "ReverseCursor");
			if (!f.empty()) g_ui.cmdMoveForward = f;
			if (!r.empty()) g_ui.cmdMoveReverse = r;
		}
	}
	if (const Sage::Asset *a = firstOfType(db, "UIMouseTacticalCommandPlaceAIBeacon"))
	{
		const Sage::XmlView v = Sage::XmlView::of(a, *layout);
		if (v.valid())
		{
			++typesLoaded; ++tacticalCmdLoaded;
			for (const Sage::XmlView &bt : v.list("BeaconTypeSettings"))
			{
				BeaconTypeCursorSpec b;
				b.type = bt.integer("Type", 0);
				b.unattachedCursor = refInstanceName(db, bt, "PlaceUnattachedCursor");
				b.attachedCursor = refInstanceName(db, bt, "PlaceAttachedCursor");
				b.canTargetObjects = bt.boolean("CanTargetObjects", false);
				b.canTargetPosition = bt.boolean("CanTargetPosition", true);
				b.attachable = bt.child("AttachableObjectFilter");
				g_ui.cmdPlaceAIBeacons.push_back(b);
			}
		}
	}
	if (const Sage::Asset *a = firstOfType(db, "UIMouseTacticalCommandPlaceRallyPoint"))
	{
		const Sage::XmlView v = Sage::XmlView::of(a, *layout);
		if (v.valid())
		{
			++typesLoaded; ++tacticalCmdLoaded;
			const std::string c = refInstanceName(db, v, "Cursor");
			if (!c.empty()) g_ui.cmdPlaceRallyCursor = c;
		}
	}
	if (const Sage::Asset *a = firstOfType(db, "UIMouseTacticalCommandPlaceWall"))
	{
		const Sage::XmlView v = Sage::XmlView::of(a, *layout);
		if (v.valid())
		{
			++typesLoaded; ++tacticalCmdLoaded;
			g_ui.cmdPlaceWallCursor = refInstanceName(db, v, "ValidPlacementCursor");
		}
	}
	if (const Sage::Asset *a = firstOfType(db, "UIMouseTacticalCommandReverseMove"))
	{
		const Sage::XmlView v = Sage::XmlView::of(a, *layout);
		if (v.valid())
		{
			++typesLoaded; ++tacticalCmdLoaded;
			const std::string c = refInstanceName(db, v, "Cursor");
			if (!c.empty()) g_ui.cmdReverseMoveCursor = c;
		}
	}
	if (const Sage::Asset *a = firstOfType(db, "UIMouseTacticalCommandSelect"))
	{
		const Sage::XmlView v = Sage::XmlView::of(a, *layout);
		if (v.valid())
		{
			++typesLoaded; ++tacticalCmdLoaded;
			const std::string c = refInstanceName(db, v, "Cursor");
			if (!c.empty()) g_ui.cmdSelectCursor = c;
			g_ui.cmdSelectTakeAllySlot = refInstanceName(db, v, "TakeUnitsFromAllyHotKeySlot");
			g_ui.cmdSelectGiveAllySlot = refInstanceName(db, v, "GiveUnitsToAllyHotKeySlot");
		}
	}
	if (const Sage::Asset *a = firstOfType(db, "UIMouseTacticalCommandSell"))
	{
		const Sage::XmlView v = Sage::XmlView::of(a, *layout);
		if (v.valid())
		{
			++typesLoaded; ++tacticalCmdLoaded;
			g_ui.cmdSell.valid = true;
			const Sage::XmlView dc = v.child("DefaultCursors");
			if (dc.valid())
			{
				const std::string val = refInstanceName(db, dc, "ValidTarget");
				const std::string inv = refInstanceName(db, dc, "InvalidTarget");
				if (!val.empty()) g_ui.cmdSell.defaultValid = val;
				if (!inv.empty()) g_ui.cmdSell.defaultInvalid = inv;
			}
			for (const Sage::XmlView &fc : v.list("FactionCursors"))
			{
				const int fac = fc.integer("Faction", 0);
				const Sage::XmlView cs = fc.child("Cursors");
				if (cs.valid())
				{
					const std::string val = refInstanceName(db, cs, "ValidTarget");
					const std::string inv = refInstanceName(db, cs, "InvalidTarget");
					g_ui.cmdSell.byFaction[fac] = std::make_pair(val, inv);
				}
			}
		}
	}
	if (const Sage::Asset *a = firstOfType(db, "UIMouseTacticalCommandSetRallyPoint"))
	{
		const Sage::XmlView v = Sage::XmlView::of(a, *layout);
		if (v.valid())
		{
			++typesLoaded; ++tacticalCmdLoaded;
			const std::string c = refInstanceName(db, v, "Cursor");
			if (!c.empty()) g_ui.cmdSetRallyCursor = c;
		}
	}
	if (const Sage::Asset *a = firstOfType(db, "UIMouseTacticalCommandToggleSelfRepair"))
	{
		const Sage::XmlView v = Sage::XmlView::of(a, *layout);
		if (v.valid())
		{
			++typesLoaded; ++tacticalCmdLoaded;
			const std::string val = refInstanceName(db, v, "ValidTargetCursor");
			const std::string inv = refInstanceName(db, v, "InvalidTargetCursor");
			if (!val.empty()) g_ui.cmdRepairValid = val;
			if (!inv.empty()) g_ui.cmdRepairInvalid = inv;
		}
	}

	// Telestrator & RadarTelestrator
	if (const Sage::Asset *a = firstOfType(db, "UIMouseTacticalTelestrator"))
	{
		const Sage::XmlView v = Sage::XmlView::of(a, *layout);
		if (v.valid())
		{
			++typesLoaded;
			const std::string c = refInstanceName(db, v, "DrawCursor");
			if (!c.empty()) g_ui.telestratorCursor = c;
		}
	}
	if (const Sage::Asset *a = firstOfType(db, "UIMouseTacticalRadarTelestrator"))
	{
		const Sage::XmlView v = Sage::XmlView::of(a, *layout);
		if (v.valid())
		{
			++typesLoaded;
			g_ui.radarTelestratorSustainSec = v.real("StrokeSustainDuration", 10.0f);
			g_ui.radarTelestratorFadeSec = v.real("StrokeFadeDuration", 2.0f);
		}
	}

	// GroupSelection, LookAt, MainCommandBarHotKeys, MiscHotKeys, PlayerPowerHotKeys, SelectionDetailsButtonHotKeys
	if (const Sage::Asset *a = firstOfType(db, "UIMouseTacticalGroupSelection"))
	{
		const Sage::XmlView v = Sage::XmlView::of(a, *layout);
		if (v.valid())
		{
			++typesLoaded;
			for (const Sage::XmlView &g : v.list("Group"))
			{
				GroupSelectionSlotSet gs;
				gs.createSlot = refInstanceName(db, g, "CreateHotKeySlot");
				gs.addSlot = refInstanceName(db, g, "AddToHotKeySlot");
				gs.selectSlot = refInstanceName(db, g, "SelectHotKeySlot");
				gs.viewSlot = refInstanceName(db, g, "ViewHotKeySlot");
				g_ui.groupSlots.push_back(gs);
			}
		}
	}
	if (const Sage::Asset *a = firstOfType(db, "UIMouseTacticalLookAt"))
	{
		const Sage::XmlView v = Sage::XmlView::of(a, *layout);
		if (v.valid())
		{
			++typesLoaded;
			g_ui.lookAt.valid = true;
			g_ui.lookAt.scrollCursor = refInstanceName(db, v, "ScrollCursor");
			g_ui.lookAt.scrollLeftSlot = refInstanceName(db, v, "ScrollLeftHotKeySlot");
			g_ui.lookAt.scrollRightSlot = refInstanceName(db, v, "ScrollRightHotKeySlot");
			g_ui.lookAt.scrollUpSlot = refInstanceName(db, v, "ScrollUpHotKeySlot");
			g_ui.lookAt.scrollDownSlot = refInstanceName(db, v, "ScrollDownHotKeySlot");
			g_ui.lookAt.rotateLeftSlot = refInstanceName(db, v, "RotateLeftHotKeySlot");
			g_ui.lookAt.rotateRightSlot = refInstanceName(db, v, "RotateRightHotKeySlot");
			g_ui.lookAt.zoomInSlot = refInstanceName(db, v, "ZoomInHotKeySlot");
			g_ui.lookAt.zoomOutSlot = refInstanceName(db, v, "ZoomOutHotKeySlot");
			g_ui.lookAt.keyScrollFactor = v.real("KeyScrollFactor", 0.25f);
			g_ui.lookAt.mouseDragScrollFactor = v.real("MouseDragScrollFactor", 0.25f);
			g_ui.lookAt.mouseEdgeScrollFactor = v.real("MouseEdgeScrollFactor", 0.25f);
			for (const Sage::XmlView &bm : v.list("ViewBookmark"))
			{
				ViewBookmarkSlotPair p;
				p.goToSlot = refInstanceName(db, bm, "GoToHotKeySlot");
				p.saveSlot = refInstanceName(db, bm, "SaveHotKeySlot");
				g_ui.lookAt.bookmarks.push_back(p);
			}
		}
	}
	if (const Sage::Asset *a = firstOfType(db, "UIMouseTacticalMainCommandBarHotKeys"))
	{
		const Sage::XmlView v = Sage::XmlView::of(a, *layout);
		if (v.valid())
		{
			++typesLoaded;
			g_ui.mainBarRefinementSlot = refInstanceName(db, v, "SelectionRefinementPageSlot");
			for (const Sage::XmlView &bq : v.list("BuildQueuePage"))
				g_ui.mainBarQueueSlots[bq.integer("QueueType", 0)] = refInstanceName(db, bq, "Slot");
			for (uint32_t iid : v.ids("ButtonSlot"))
			{
				const std::string sn = hotKeySlotNameById(db, *layout, iid);
				if (!sn.empty())
					g_ui.mainBarButtonSlots.push_back(sn);
			}
		}
	}
	if (const Sage::Asset *a = firstOfType(db, "UIMouseTacticalMiscHotKeys"))
	{
		const Sage::XmlView v = Sage::XmlView::of(a, *layout);
		if (v.valid())
		{
			++typesLoaded;
			static const char *const kMiscFields[] = {
				"AllCheer", "AttackMove", "CameraReset", "ChatWithAllies", "ChatWithBuddies", "ChatWithEveryone",
				"CommunicateWithAlliesMode", "CreateFormation", "CycleHarvesters", "DeleteBeacon", "ForceAttack",
				"ForceAttackMove", "ForceMove", "GoToNextBuildQueue", "GoToPriorBuildQueue", "GoToNextSubGroup",
				"GoToPriorSubGroup", "OpenAdvancedCommands", "OpenLoadGameScreen", "OpenMessenger", "OpenPauseScreen",
				"OpenPlayerTechStore", "OpenSaveGameScreen", "OpenStatusScreen", "PlaceRallyPoint", "PlanningMode",
				"PreferSelection", "QuickChatMenu", "ReverseMove", "Scatter", "SelectAll", "SelectMatchingUnits",
				"SellMode", "ShowAllHealthBars", "Stop", "TelestratorErase", "TelestratorNextColor",
				"TelestratorNextLineWidth", "TelestratorPriorColor", "TelestratorToggle", "ToggleFastForwardMode",
				"ToggleHUD", "TogglePowerMode", "ToggleRepairMode", "ViewHomeBase", "ViewLastEvaEvent", "WaypointMode",
			};
			for (const char *fn : kMiscFields)
			{
				const std::string slot = refInstanceName(db, v, fn);
				if (!slot.empty())
					g_ui.miscHotKeySlots[Sage::lowerCase(fn)] = slot;
			}
			for (const Sage::XmlView &st : v.list("StanceSettings"))
				g_ui.miscStanceSlots[st.integer("Stance", 0)] = refInstanceName(db, st, "Slot");
		}
	}
	if (const Sage::Asset *a = firstOfType(db, "UIMouseTacticalPlayerPowerHotKeys"))
	{
		const Sage::XmlView v = Sage::XmlView::of(a, *layout);
		if (v.valid())
		{
			++typesLoaded;
			for (uint32_t iid : v.ids("Slot"))
			{
				const std::string sn = hotKeySlotNameById(db, *layout, iid);
				if (!sn.empty())
					g_ui.powerSlots.push_back(sn);
			}
		}
	}
	if (const Sage::Asset *a = firstOfType(db, "UIMouseTacticalSelectionDetailsButtonHotKeys"))
	{
		const Sage::XmlView v = Sage::XmlView::of(a, *layout);
		if (v.valid())
		{
			++typesLoaded;
			for (uint32_t iid : v.ids("UnitAbilitySlot"))
			{
				const std::string sn = hotKeySlotNameById(db, *layout, iid);
				if (!sn.empty())
					g_ui.abilitySlots.push_back(sn);
			}
		}
	}

	// UIMouseTacticalQuickChatDisplay (1)
	if (const Sage::Asset *a = firstOfType(db, "UIMouseTacticalQuickChatDisplay"))
	{
		const Sage::XmlView v = Sage::XmlView::of(a, *layout);
		if (v.valid())
		{
			++typesLoaded;
			g_ui.quickChatMenu.valid = true;
			g_ui.quickChatMenu.closeKey = refInstanceName(db, v, "CloseKey");
			g_ui.quickChatMenu.delayDurationSec = v.real("DelayDuration", 0.0f);
			for (const Sage::XmlView &mi : v.list("MenuItem"))
				g_ui.quickChatMenu.items.push_back(readQuickChatMenuItem(db, mi, g_ui.quickChatByHash));
			const Sage::XmlView closeV = v.child("CloseMenuItem");
			if (closeV.valid())
				g_ui.quickChatMenu.closeTitle = closeV.string("Title");
		}
	}

	g_ui.stats.wiredTypesLoaded = typesLoaded;
	g_ui.stats.quickChatMessageCount = static_cast<uint32_t>(g_ui.quickChatList.size());
	g_ui.stats.mappableKeyCount = static_cast<uint32_t>(g_ui.mappableKeys.size());
	g_ui.stats.fontDefaultCount = static_cast<uint32_t>(g_ui.fontDefaults.size());
	g_ui.stats.fontTranslationCount = static_cast<uint32_t>(g_ui.fontTranslations.size());
	g_ui.stats.hudHotKeyGateCount = static_cast<uint32_t>(g_ui.hudElementSlots.size());
	g_ui.stats.tacticalCommandTypeCount = tacticalCmdLoaded;
	g_ui.stats.tacticalButtonHelpCount = buttonHelpCount;
	g_ui.stats.debugHotKeyCount = static_cast<uint32_t>(g_ui.debugHotKeys.size());
}

//-------------------------------------------------------------------------------------------------
SummaryStats summaryStats()
{
	ensureLoaded();
	return g_ui.stats;
}

const DragSelectionData &dragSelection() { ensureLoaded(); return g_ui.drag; }
const DecalGridData &decalGrid() { ensureLoaded(); return g_ui.grid; }
const WorldBuilderDecalGridData &worldBuilderDecalGrid() { ensureLoaded(); return g_ui.wbGrid; }
const DestinationMarkerData &destinationMarker() { ensureLoaded(); return g_ui.destMarker; }
const FloatingTextDataSpec &floatingText() { ensureLoaded(); return g_ui.floating; }
const MessageDisplayDataSpec &messageDisplay() { ensureLoaded(); return g_ui.message; }
const SubtitleDisplayDataSpec &subtitleDisplay() { ensureLoaded(); return g_ui.subtitle; }
const BeaconTypeCursorSpec *placeAIBeacon(int type)
{
	ensureLoaded();
	for (const BeaconTypeCursorSpec &b : g_ui.cmdPlaceAIBeacons)
		if (b.type == type)
			return &b;
	return nullptr;
}
const TimerDisplayDataSpec &timerDisplay() { ensureLoaded(); return g_ui.timer; }
const RadarObjectsLayerSpec &radarObjectsLayer() { ensureLoaded(); return g_ui.radarLayer; }
const CoopTintingSpec &coopTinting() { ensureLoaded(); return g_ui.coopTint; }
const LocalBuildListMonitorSpec &localBuildListMonitor() { ensureLoaded(); return g_ui.buildListMonitor; }
const ConnectionLineManagerSpec &connectionLineManager() { ensureLoaded(); return g_ui.connLineMgr; }
const BasicMouseCursorsSpec &basicMouseCursors() { ensureLoaded(); return g_ui.basicCursors; }
const BeaconTypeCursorSpec &allySignal() { ensureLoaded(); return g_ui.allySignal; }
const LookAtSpec &lookAt() { ensureLoaded(); return g_ui.lookAt; }
const QuickChatDisplayData &quickChatDisplay() { ensureLoaded(); return g_ui.quickChatMenu; }
const std::vector<QuickChatMessageEntry> &quickChatMessages() { ensureLoaded(); return g_ui.quickChatList; }
const std::vector<CommandButtonFactionSpec> &commandButtonFactions() { ensureLoaded(); return g_ui.cmdButtonFactions; }
const std::string &fontDirectory() { ensureLoaded(); return g_ui.fontDir; }
const std::vector<FontDefaultEntry> &fontDefaults() { ensureLoaded(); return g_ui.fontDefaults; }
const std::string &redAlertReadySound() { ensureLoaded(); return g_ui.redAlertReadySound; }
const std::string &redAlertSound() { ensureLoaded(); return g_ui.redAlertSound; }
const std::string &techPointAwardedSound() { ensureLoaded(); return g_ui.techPointSound; }
const std::vector<std::string> &mainCommandBarButtonSlots() { ensureLoaded(); return g_ui.mainBarButtonSlots; }
const std::vector<std::string> &playerPowerSlots() { ensureLoaded(); return g_ui.powerSlots; }
const std::vector<std::string> &unitAbilitySlots() { ensureLoaded(); return g_ui.abilitySlots; }
const std::vector<GroupSelectionSlotSet> &groupSelectionSlots() { ensureLoaded(); return g_ui.groupSlots; }
const std::vector<HotKeyDefEntry> &debugHotKeys() { ensureLoaded(); return g_ui.debugHotKeys; }

const QuickChatMessageEntry *findQuickChatMessage(const char *id)
{
	if (!id || !*id)
		return nullptr;
	ensureLoaded();
	auto it = g_ui.quickChatById.find(Sage::lowerCase(id));
	if (it == g_ui.quickChatById.end() || it->second >= g_ui.quickChatList.size())
		return nullptr;
	return &g_ui.quickChatList[it->second];
}

bool fontTranslation(const char *fontName, float &outTranslateX, float &outTranslateY)
{
	outTranslateX = 0.0f;
	outTranslateY = 0.0f;
	if (!fontName || !*fontName)
		return false;
	ensureLoaded();
	auto it = g_ui.fontTranslations.find(Sage::lowerCase(fontName));
	if (it == g_ui.fontTranslations.end())
		return false;
	outTranslateX = it->second.translateX;
	outTranslateY = it->second.translateY;
	return true;
}

bool fontAntiAliased(const char *fontName, uint32_t pointSize, bool defaultValue)
{
	if (!fontName || !*fontName)
		return defaultValue;
	ensureLoaded();
	for (const FontDefaultEntry &e : g_ui.fontDefaults)
	{
		if (_stricmp(e.name.c_str(), fontName) == 0 && (!e.hasSize || e.size == pointSize))
			return e.antiAliased;
	}
	return defaultValue;
}

std::string hudElementHotKeySlot(const char *elementName)
{
	if (!elementName || !*elementName)
		return std::string();
	ensureLoaded();
	auto it = g_ui.hudElementSlots.find(Sage::lowerCase(elementName));
	return it != g_ui.hudElementSlots.end() ? it->second : std::string();
}

bool buttonHelp(const char *buttonAssetName, SimpleHelp &out)
{
	if (!buttonAssetName || !*buttonAssetName)
		return false;
	ensureLoaded();
	auto it = g_ui.buttonHelps.find(Sage::lowerCase(buttonAssetName));
	if (it == g_ui.buttonHelps.end())
		return false;
	out = it->second;
	return true;
}

bool buildQueueTabHelp(int queueType, bool subTab, SimpleHelp &out)
{
	ensureLoaded();
	const std::map<int, SimpleHelp> &m = subTab ? g_ui.buildQueueSubTabHelp : g_ui.buildQueueTypeTabHelp;
	auto it = m.find(queueType);
	if (it == m.end())
		return false;
	out = it->second;
	return true;
}

bool stanceButtonHelp(int stance, SimpleHelp &out)
{
	ensureLoaded();
	auto it = g_ui.stanceHelp.find(stance);
	if (it == g_ui.stanceHelp.end())
		return false;
	out = it->second;
	return true;
}

std::string generalHotKeySlot(const char *fieldName)
{
	if (!fieldName)
		return std::string();
	ensureLoaded();
	if (_stricmp(fieldName, "TakeScreenShot") == 0)
		return g_ui.takeScreenShotSlot;
	if (_stricmp(fieldName, "ReloadRapidIterationFeature") == 0)
		return g_ui.reloadRapidIterationSlot;
	return std::string();
}

std::string telestratorDrawCursor()
{
	ensureLoaded();
	return g_ui.telestratorCursor;
}

void radarTelestratorDurations(float &sustainSec, float &fadeSec)
{
	ensureLoaded();
	sustainSec = g_ui.radarTelestratorSustainSec;
	fadeSec = g_ui.radarTelestratorFadeSec;
}

//-------------------------------------------------------------------------------------------------
Mouse::MouseCursor engineCursorForRA3(const char *ra3CursorName)
{
	if (!ra3CursorName || !*ra3CursorName)
		return Mouse::INVALID_MOUSE_CURSOR;
	struct Pair
	{
		const char *ra3;
		Mouse::MouseCursor engine;
	};
	static const Pair kMap[] = {
		{"Arrow", Mouse::ARROW},
		{"Normal", Mouse::NORMAL},
		{"Scroll", Mouse::SCROLL},
		{"Selecting", Mouse::SELECTING},
		{"TargetAbility", Mouse::CROSS},
		{"Invalid", Mouse::GENERIC_INVALID},
		{"AttackObject", Mouse::ATTACK_OBJECT},
		{"ForceAttackObject", Mouse::FORCE_ATTACK_OBJECT},
		{"ForceAttackGround", Mouse::FORCE_ATTACK_GROUND},
		{"MoveTo", Mouse::MOVETO},
		{"AttackMoveTo", Mouse::ATTACKMOVETO},
		{"Enter", Mouse::ENTER_FRIENDLY},
		{"CaptureBuilding", Mouse::CAPTUREBUILDING},
		{"Dock", Mouse::DOCK},
		{"ToggleRepair", Mouse::DO_REPAIR},
		{"CantToggleRepair", (Mouse::MouseCursor)RA3Cursor::CANT_REPAIR},
		{"ExplosiveCharge", Mouse::PLACE_REMOTE_CHARGE},
		{"Disguise", Mouse::DISGUISE_AS_VEHICLE},
		{"Waypoint", Mouse::WAYPOINT},
		{"SetRallyPoint", Mouse::SET_RALLY_POINT},
		{"PlaceMpBeacon", Mouse::PLACE_BEACON},
		{"SellAllies", (Mouse::MouseCursor)RA3Cursor::SELL_ALLIES},
		{"SellSoviet", (Mouse::MouseCursor)RA3Cursor::SELL_SOVIET},
		{"SellJapan", (Mouse::MouseCursor)RA3Cursor::SELL_JAPAN},
		{"CantSellAllies", (Mouse::MouseCursor)RA3Cursor::CANT_SELL_ALLIES},
		{"CantSellSoviet", (Mouse::MouseCursor)RA3Cursor::CANT_SELL_SOVIET},
		{"CantSellJapan", (Mouse::MouseCursor)RA3Cursor::CANT_SELL_JAPAN},
		{"ChronoSwapSelect", (Mouse::MouseCursor)RA3Cursor::CHRONO_SWAP_SELECT},
		{"ChronoSwapTeleport", (Mouse::MouseCursor)RA3Cursor::CHRONO_SWAP_TELEPORT},
		{"ClearGarrison", (Mouse::MouseCursor)RA3Cursor::CLEAR_GARRISON},
		{"CallAirstrike", (Mouse::MouseCursor)RA3Cursor::CALL_AIRSTRIKE},
		{"GetCrate", (Mouse::MouseCursor)RA3Cursor::GET_CRATE},
		{"MineOre", (Mouse::MouseCursor)RA3Cursor::MINE_ORE},
		{"ForceMoveTo", (Mouse::MouseCursor)RA3Cursor::FORCE_MOVETO},
		{"ForceAttackMoveTo", (Mouse::MouseCursor)RA3Cursor::FORCE_ATTACKMOVETO},
		{"ReverseMoveTo", (Mouse::MouseCursor)RA3Cursor::REVERSE_MOVETO},
		{"ChargeDefenses", (Mouse::MouseCursor)RA3Cursor::CHARGE_DEFENSES},
		{"TelestratorDraw", (Mouse::MouseCursor)RA3Cursor::TELESTRATOR_DRAW},
		{"PingRadar", (Mouse::MouseCursor)RA3Cursor::PING_RADAR},
		{"EnterText", (Mouse::MouseCursor)RA3Cursor::ENTER_TEXT},
		{"PlaceMpBeaconAttached", (Mouse::MouseCursor)RA3Cursor::PLACE_MP_BEACON_ATTACHED},
		{"PlaceAssaultBeacon", (Mouse::MouseCursor)RA3Cursor::PLACE_ASSAULT_BEACON},
		{"PlaceAssaultBeaconAttached", (Mouse::MouseCursor)RA3Cursor::PLACE_ASSAULT_BEACON_ATTACHED},
		{"PlaceHoldBeacon", (Mouse::MouseCursor)RA3Cursor::PLACE_HOLD_BEACON},
		{"PlaceHoldBeaconAttached", (Mouse::MouseCursor)RA3Cursor::PLACE_HOLD_BEACON_ATTACHED},
		{"Infiltrate_VisionStructure", (Mouse::MouseCursor)RA3Cursor::INFILTRATE_VISION_STRUCTURE},
		{"Infiltrate_Energy", (Mouse::MouseCursor)RA3Cursor::INFILTRATE_ENERGY},
		{"Infiltrate_StealMoney", (Mouse::MouseCursor)RA3Cursor::INFILTRATE_STEAL_MONEY},
		{"Infiltrate_VisionUnits", (Mouse::MouseCursor)RA3Cursor::INFILTRATE_VISION_UNITS},
		{"Infiltrate_ResetTimer", (Mouse::MouseCursor)RA3Cursor::INFILTRATE_RESET_TIMER},
	};
	for (const Pair &p : kMap)
		if (_stricmp(p.ra3, ra3CursorName) == 0)
			return p.engine;
	return Mouse::INVALID_MOUSE_CURSOR;
}

//-------------------------------------------------------------------------------------------------
std::string lockedImageOf(const char *faction)
{
	ensureLoaded();
	const int which = factionIndexOfName(faction);
	for (const CommandButtonFactionSpec &f : g_ui.cmdButtonFactions)
		if (f.faction == which)
			return f.lockedImage;
	return std::string();
}

//-------------------------------------------------------------------------------------------------
std::string sellEngineCursorName(const char *faction, bool validTarget)
{
	ensureLoaded();
	std::string ra3Name = validTarget ? g_ui.cmdSell.defaultValid : g_ui.cmdSell.defaultInvalid;
	const int fac = factionIndexOfName(faction);
	if (fac >= 0)
	{
		auto it = g_ui.cmdSell.byFaction.find(fac);
		if (it != g_ui.cmdSell.byFaction.end())
		{
			const std::string &cand = validTarget ? it->second.first : it->second.second;
			if (!cand.empty())
				ra3Name = cand;
		}
	}
	const Mouse::MouseCursor mc = engineCursorForRA3(ra3Name.c_str());
	const char *iniName = Mouse::getCursorName(mc);
	return iniName ? std::string(iniName) : (validTarget ? "SellAllies" : "CantSellAllies");
}

//-------------------------------------------------------------------------------------------------
std::string repairEngineCursorName(bool validTarget)
{
	ensureLoaded();
	const std::string &ra3Name = validTarget ? g_ui.cmdRepairValid : g_ui.cmdRepairInvalid;
	const Mouse::MouseCursor mc = engineCursorForRA3(ra3Name.c_str());
	const char *iniName = Mouse::getCursorName(mc);
	return iniName ? std::string(iniName) : (validTarget ? "DoRepair" : "CantRepair");
}

//-------------------------------------------------------------------------------------------------
namespace
{

bool hasRA3Kind(const Object *obj, const char *ra3KindName, KindOfType fallbackEngineKind = KINDOF_INVALID)
{
	if (!obj)
		return false;
	const ThingTemplate *t = obj->getTemplate();
	if (t && RA3GameObjectTemplate::of(t).hasKindOf())
	{
		const Int bit = RA3GameObjectTemplate::kindOfBit(ra3KindName);
		if (bit >= 0)
			return RA3GameObjectTemplate::of(t).hasKindOfBit(bit) != FALSE;
	}
	return fallbackEngineKind != KINDOF_INVALID && obj->isKindOf(fallbackEngineKind);
}

bool unitUsesAirLocomotor(const Object *obj)
{
	if (!obj)
		return false;
	const AIUpdateInterface *ai = obj->getAI();
	if (ai && ai->hasCurLocomotor())
		return (ai->getCurLocomotorLegalSurfaces() & LOCOMOTORSURFACE_AIR) != 0;
	if (ai)
		return (ai->getLocomotorSetValidSurfaces() & LOCOMOTORSURFACE_AIR) != 0;
	return obj->isKindOf(KINDOF_AIRCRAFT) != FALSE;
}

/// GGC_RA3_ORDER_CURSOR_OLD=1, Command & Conquer 3, Kane's Wrath: whether a unit can attack what is there is not asked for its cursor, and any unit's
/// is shown
bool orderCursorsAsOriginal()
{
	return RA3ObjectExtension::isNew(getenv("GGC_RA3_ORDER_CURSOR_OLD")) != FALSE;
}

/// (6FBA30) a unit of the local player's that can attack target (83AEE0)
bool attacks(const Object *unit, const Object *target)
{
	if (!unit || !unit->isLocallyControlled() || hasRA3Kind(unit, "HORDE"))
		return false;
	const CanAttackResult can = TheActionManager->getCanAttackObject(unit, target, CMD_FROM_PLAYER, ATTACK_NEW_TARGET);
	return can == ATTACKRESULT_POSSIBLE || can == ATTACKRESULT_POSSIBLE_AFTER_MOVING;
}

template <typename Test>
bool anySelected(const DrawableList &selected, Test test)
{
	for (const Drawable *d : selected)
		if (d && d->getObject() && test(d->getObject()))
			return true;
	return false;
}

/** B107E0 (E1): the DisguiseCursor when all that are selected (B106A0) are DISGUISERs without CAN_ATTACK that can attack it; with the force attack
	* its own; on a building, a vehicle or a VALID_TARGET_FOR_C4 the airstrike (B10510: a SNIPER who places charges) before the charge (B105E0);
	* on a GARRISON the clearing (B10740); else the attack */
std::pair<std::string, Mouse::MouseCursor> attackCursor(const Object *target, bool force, const DrawableList &selected)
{
	if (!anySelected(selected, [target](const Object *u)
		{ return hasRA3Kind(u, "CAN_ATTACK", KINDOF_CAN_ATTACK) || !hasRA3Kind(u, "DISGUISER", KINDOF_DISGUISER) || !attacks(u, target); }))
		return {g_ui.cmdAttack.disguise, Mouse::DISGUISE_AS_VEHICLE};
	if (force)
		return {g_ui.cmdAttack.forceAttackObject, Mouse::FORCE_ATTACK_OBJECT};
	if (hasRA3Kind(target, "STRUCTURE", KINDOF_STRUCTURE) || hasRA3Kind(target, "VEHICLE", KINDOF_VEHICLE) || hasRA3Kind(target, "VALID_TARGET_FOR_C4"))
	{
		if (anySelected(selected, [target](const Object *u) { return hasRA3Kind(u, "CAN_PLACE_CHARGE") && hasRA3Kind(u, "SNIPER") && attacks(u, target); }))
			return {g_ui.cmdAttack.callAirstrike, (Mouse::MouseCursor)RA3Cursor::CALL_AIRSTRIKE};
		if (anySelected(selected, [target](const Object *u) { return hasRA3Kind(u, "CAN_PLACE_CHARGE") && attacks(u, target); }))
			return {g_ui.cmdAttack.explosiveCharge, Mouse::PLACE_REMOTE_CHARGE};
	}
	if (hasRA3Kind(target, "GARRISON", KINDOF_GARRISON)
		&& anySelected(selected, [target](const Object *u) { return RA3WeaponStatuses::isOn(u, "ANTI_GARRISON") && attacks(u, target); }))
		return {g_ui.cmdAttack.clearGarrison, (Mouse::MouseCursor)RA3Cursor::CLEAR_GARRISON};
	return {g_ui.cmdAttack.attackObject, Mouse::ATTACK_OBJECT};
}

/// what a spy does in target; -1: nothing of the kind
int infiltratorEffect(const Object *target, const Object *unit)
{
	for (ContainModuleInterface *c : target->getContains())
		if (c && RA3OpenContain::isInfiltratorContain(c))
		{
			const Int effect = static_cast<const RA3InfiltratorContain *>(c)->getInfiltratorEffectFor(unit);
			if (effect >= 0)
				return effect;
		}
	return -1;
}

/** B10E60 (E1): the cursor of what the spies do there, when it is the same for all (A872C0, A82690: the first one's; one of another player's ends the
	* list); an enemy's GARRISON and one selected that CAN_CONTEST_GARRISON (A8E240): the contest's; else the plain one */
std::pair<std::string, Mouse::MouseCursor> enterCursor(const Object *target, const DrawableList &selected)
{
	int effect = -1;
	for (const Drawable *d : selected)
	{
		const Object *u = d ? d->getObject() : nullptr;
		if (!u || !u->isLocallyControlled())
			break;
		const int his = infiltratorEffect(target, u);
		const bool isSame = effect == -1 || his == effect;
		effect = isSame ? his : -1;
		if (effect == -1)
			break;
	}
	const auto it = g_ui.cmdEnter.infiltratorByEffect.find(effect);
	if (effect != -1 && it != g_ui.cmdEnter.infiltratorByEffect.end())
		return {it->second, Mouse::ENTER_AGGRESSIVELY};
	const Player *me = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
	const Player *owner = target->getControllingPlayer();
	if (hasRA3Kind(target, "GARRISON", KINDOF_GARRISON) && me && owner && me->getRelationship(owner->getDefaultTeam()) == ENEMIES
		&& anySelected(selected, [](const Object *u) { return u->isLocallyControlled() && RA3WeaponStatuses::isOn(u, "CAN_CONTEST_GARRISON"); }))
		return {g_ui.cmdEnter.contestCursor, (Mouse::MouseCursor)RA3Cursor::CLEAR_GARRISON};
	return {g_ui.cmdEnter.defaultCursor, Mouse::ENTER_FRIENDLY};
}

} // namespace

//-------------------------------------------------------------------------------------------------
// IDA 0xB107E0 (UIMouseTacticalCommandAttack), 0xB10E60 (UIMouseTacticalCommandEnter),
// 0xB110B0 (UIMouseTacticalCommandGetCrate), 0xB11160 (Dock), 0xB11200 (MineOre),
// UIMouseTacticalCommandForceMove, UIMouseTacticalCommandAttackMove
bool resolveTacticalHintCursor(GameMessage::Type hintType, const Object *targetObj, Mouse::MouseCursor &outCursor)
{
	if (!tacticalCursorsOn() || !TheInGameUI)
		return false;
	ensureLoaded();

	const DrawableList *selected = TheInGameUI->getAllSelectedDrawables();
	if (!selected || selected->empty())
		return false;

	auto cursorOf = [](const std::string &ra3Name, Mouse::MouseCursor fallback) -> Mouse::MouseCursor {
		const Mouse::MouseCursor c = engineCursorForRA3(ra3Name.c_str());
		return c != Mouse::INVALID_MOUSE_CURSOR ? c : fallback;
	};

	if (targetObj && orderCursorsAsOriginal())
	{
		const bool force = hintType == GameMessage::MSG_DO_FORCE_ATTACK_OBJECT_HINT;
		std::pair<std::string, Mouse::MouseCursor> cursor;
		if (force || hintType == GameMessage::MSG_DO_ATTACK_OBJECT_HINT || hintType == GameMessage::MSG_DO_ATTACK_OBJECT_AFTER_MOVING_HINT)
			cursor = attackCursor(targetObj, force, *selected);
		else if (hintType == GameMessage::MSG_ENTER_HINT)
			cursor = enterCursor(targetObj, *selected);
		if (!cursor.first.empty())
		{
			outCursor = cursorOf(cursor.first, cursor.second);
			return true;
		}
	}

	// (B10E60 of a picture in the fog whose building is gone)
	RA3ContextOrders::RememberedEntry entry;
	if (targetObj == nullptr && hintType == GameMessage::MSG_ENTER_HINT && orderCursorsAsOriginal() && RA3ContextOrders::rememberedEntry(entry))
	{
		const auto effect = g_ui.cmdEnter.infiltratorByEffect.find(entry.effect);
		if (entry.effect != -1 && effect != g_ui.cmdEnter.infiltratorByEffect.end())
			outCursor = cursorOf(effect->second, Mouse::ENTER_AGGRESSIVELY);
		else if (entry.isContested)
			outCursor = cursorOf(g_ui.cmdEnter.contestCursor, (Mouse::MouseCursor)RA3Cursor::CLEAR_GARRISON);
		else
			outCursor = cursorOf(g_ui.cmdEnter.defaultCursor, Mouse::ENTER_FRIENDLY);
		return true;
	}

	// 1. Attack / ForceAttack family (0xB107E0)
	if (hintType == GameMessage::MSG_DO_ATTACK_OBJECT_HINT ||
	    hintType == GameMessage::MSG_DO_ATTACK_OBJECT_AFTER_MOVING_HINT ||
	    hintType == GameMessage::MSG_DO_FORCE_ATTACK_OBJECT_HINT ||
	    hintType == GameMessage::MSG_DO_FORCE_ATTACK_GROUND_HINT)
	{
		if (hintType == GameMessage::MSG_DO_FORCE_ATTACK_GROUND_HINT)
		{
			outCursor = cursorOf(g_ui.cmdAttack.forceAttackGround, Mouse::FORCE_ATTACK_GROUND);
			return true;
		}
		// 0xB106A0: all selected local units lack CAN_ATTACK and have DISGUISER -> DisguiseCursor
		bool anyLocal = false;
		bool allDisguisersNoAttack = true;
		bool anyNatashaC4 = false;
		bool anyPlaceCharge = false;
		bool anyAntiGarrison = false;
		for (const Drawable *d : *selected)
		{
			const Object *u = d ? d->getObject() : nullptr;
			if (!u || !u->isLocallyControlled())
				continue;
			anyLocal = true;
			const bool canAttack = hasRA3Kind(u, "CAN_ATTACK", KINDOF_CAN_ATTACK);
			const bool disguiser = hasRA3Kind(u, "DISGUISER", KINDOF_DISGUISER);
			if (canAttack || !disguiser)
				allDisguisersNoAttack = false;
			if (hasRA3Kind(u, "CAN_PLACE_CHARGE"))
			{
				if (hasRA3Kind(u, "SNIPER"))
					anyNatashaC4 = true;
				else
					anyPlaceCharge = true;
			}
			if (RA3WeaponStatuses::isOn(u, "ANTI_GARRISON"))
				anyAntiGarrison = true;
		}
		if (anyLocal && allDisguisersNoAttack)
		{
			outCursor = cursorOf(g_ui.cmdAttack.disguise, Mouse::DISGUISE_AS_VEHICLE);
			return true;
		}
		if (hintType == GameMessage::MSG_DO_FORCE_ATTACK_OBJECT_HINT)
		{
			outCursor = cursorOf(g_ui.cmdAttack.forceAttackObject, Mouse::FORCE_ATTACK_OBJECT);
			return true;
		}
		if (targetObj)
		{
			const bool validForC4 = hasRA3Kind(targetObj, "STRUCTURE", KINDOF_STRUCTURE) ||
			                        hasRA3Kind(targetObj, "VEHICLE", KINDOF_VEHICLE) ||
			                        hasRA3Kind(targetObj, "VALID_TARGET_FOR_C4");
			if (validForC4 && anyNatashaC4)
			{
				outCursor = cursorOf(g_ui.cmdAttack.callAirstrike, (Mouse::MouseCursor)RA3Cursor::CALL_AIRSTRIKE);
				return true;
			}
			if (validForC4 && anyPlaceCharge)
			{
				outCursor = cursorOf(g_ui.cmdAttack.explosiveCharge, Mouse::PLACE_REMOTE_CHARGE);
				return true;
			}
			if (anyAntiGarrison && hasRA3Kind(targetObj, "GARRISON", KINDOF_GARRISON))
			{
				outCursor = cursorOf(g_ui.cmdAttack.clearGarrison, (Mouse::MouseCursor)RA3Cursor::CLEAR_GARRISON);
				return true;
			}
		}
		outCursor = cursorOf(g_ui.cmdAttack.attackObject, Mouse::ATTACK_OBJECT);
		return true;
	}

	// 2. Enter / Infiltrate / Contest Garrison family (0xB10E60)
	if (hintType == GameMessage::MSG_ENTER_HINT ||
	    hintType == GameMessage::MSG_SABOTAGE_HINT ||
	    hintType == GameMessage::MSG_HIJACK_HINT ||
	    hintType == GameMessage::MSG_CAPTUREBUILDING_HINT)
	{
		if (targetObj)
		{
			for (ContainModuleInterface *c : targetObj->getContains())
			{
				if (!c || !RA3OpenContain::isInfiltratorContain(c))
					continue;
				const RA3InfiltratorContain *infContain = static_cast<const RA3InfiltratorContain *>(c);
				for (const Drawable *d : *selected)
				{
					const Object *u = d ? d->getObject() : nullptr;
					if (!u || !u->isLocallyControlled())
						continue;
					const Int eff = infContain->getInfiltratorEffectFor(u);
					if (eff >= 0)
					{
						auto it = g_ui.cmdEnter.infiltratorByEffect.find(eff);
						if (it != g_ui.cmdEnter.infiltratorByEffect.end())
						{
							outCursor = cursorOf(it->second, Mouse::ENTER_AGGRESSIVELY);
							return true;
						}
					}
				}
			}
			const ContainModuleInterface *contain = targetObj->getContain();
			// 0xA8E240: enemy-occupied GARRISON and a selected local unit has CAN_CONTEST_GARRISON
			if (hasRA3Kind(targetObj, "GARRISON", KINDOF_GARRISON) && contain && contain->getContainCount() > 0)
			{
				const Player *me = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
				const Player *appOwner = me ? contain->getApparentControllingPlayer(me) : nullptr;
				if (!appOwner)
					appOwner = targetObj->getControllingPlayer();
				if (me && appOwner && appOwner != me && me->getRelationship(appOwner->getDefaultTeam()) != ALLIES)
				{
					for (const Drawable *d : *selected)
					{
						const Object *u = d ? d->getObject() : nullptr;
						if (u && u->isLocallyControlled() && RA3WeaponStatuses::isOn(u, "CAN_CONTEST_GARRISON"))
						{
							outCursor = cursorOf(g_ui.cmdEnter.contestCursor, (Mouse::MouseCursor)RA3Cursor::CLEAR_GARRISON);
							return true;
						}
					}
				}
			}
		}
		if (hintType == GameMessage::MSG_CAPTUREBUILDING_HINT)
		{
			outCursor = Mouse::CAPTUREBUILDING;
			return true;
		}
		outCursor = cursorOf(g_ui.cmdEnter.defaultCursor, Mouse::ENTER_FRIENDLY);
		return true;
	}

	// 3. Dock vs MineOre (0xB11160 & 0xB11200)
	if (hintType == GameMessage::MSG_DOCK_HINT)
	{
		if (targetObj && hasRA3Kind(targetObj, "ORE_NODE"))
			outCursor = cursorOf(g_ui.cmdMineOreCursor, (Mouse::MouseCursor)RA3Cursor::MINE_ORE);
		else
			outCursor = cursorOf(g_ui.cmdDockCursor, Mouse::DOCK);
		return true;
	}

	// 4. Crate pickup (0xB110B0) & ForceMove / Harvester over OreNode on MSG_DO_MOVETO_HINT / MSG_DO_SALVAGE_HINT
	if (hintType == GameMessage::MSG_DO_MOVETO_HINT || hintType == GameMessage::MSG_DO_SALVAGE_HINT)
	{
		const char *tactModesOld = GGC_LOGIC_ENV("GGC_RA3_TACTICAL_CMD_MODES_OLD");
		const bool modalGroundFirst = TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
		                              !(tactModesOld != nullptr && tactModesOld[0] == '1');
		if (modalGroundFirst)
		{
			if (RA3InGameUI::cursorChainOn() && RA3InGameUI::get()->isInReverseMoveMode())
			{
				outCursor = cursorOf(g_ui.cmdReverseMoveCursor, (Mouse::MouseCursor)RA3Cursor::REVERSE_MOVETO);
				return true;
			}
			if (TheInGameUI->isInForceMoveToMode())
			{
				outCursor = cursorOf(g_ui.cmdForceMoveCursor, (Mouse::MouseCursor)RA3Cursor::FORCE_MOVETO);
				return true;
			}
		}
		if (targetObj && hasRA3Kind(targetObj, "CRATE", KINDOF_CRATE))
		{
			for (const Drawable *d : *selected)
			{
				const Object *u = d ? d->getObject() : nullptr;
				if (u && u->isLocallyControlled() && !unitUsesAirLocomotor(u) && !RA3WeaponStatuses::isOn(u, "CLONED"))
				{
					outCursor = cursorOf(g_ui.cmdGetCrateCursor, (Mouse::MouseCursor)RA3Cursor::GET_CRATE);
					return true;
				}
			}
		}
		if (targetObj && hasRA3Kind(targetObj, "ORE_NODE"))
		{
			for (const Drawable *d : *selected)
			{
				const Object *u = d ? d->getObject() : nullptr;
				if (u && u->isLocallyControlled() && hasRA3Kind(u, "HARVESTER", KINDOF_HARVESTER))
				{
					outCursor = cursorOf(g_ui.cmdMineOreCursor, (Mouse::MouseCursor)RA3Cursor::MINE_ORE);
					return true;
				}
			}
		}
		if (RA3InGameUI::cursorChainOn() && RA3InGameUI::get()->isInReverseMoveMode())
		{
			outCursor = cursorOf(g_ui.cmdReverseMoveCursor, (Mouse::MouseCursor)RA3Cursor::REVERSE_MOVETO);
			return true;
		}
		if (TheInGameUI->isInForceMoveToMode())
		{
			outCursor = cursorOf(g_ui.cmdForceMoveCursor, (Mouse::MouseCursor)RA3Cursor::FORCE_MOVETO);
			return true;
		}
		const char *selCurOld = GGC_LOGIC_ENV("GGC_RA3_UI_SEL_CURSOR_OVERLAY_OLD");
		if (TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
		    !(selCurOld != nullptr && selCurOld[0] == '1'))
		{
			outCursor = cursorOf(g_ui.cmdMoveForward, Mouse::MOVETO);
			return true;
		}
	}

	if (hintType == GameMessage::MSG_DO_ATTACKMOVETO_HINT)
	{
		const bool forced = TheInGameUI->isInForceAttackMode() || TheInGameUI->isInForceMoveToMode();
		outCursor = cursorOf(forced ? g_ui.cmdAttackMoveForced : g_ui.cmdAttackMoveNormal,
		                     forced ? (Mouse::MouseCursor)RA3Cursor::FORCE_ATTACKMOVETO : Mouse::ATTACKMOVETO);
		return true;
	}

	const char *selCurOld = GGC_LOGIC_ENV("GGC_RA3_UI_SEL_CURSOR_OVERLAY_OLD");
	if (TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
	    !(selCurOld != nullptr && selCurOld[0] == '1'))
	{
		if (hintType == GameMessage::MSG_ADD_WAYPOINT_HINT)
		{
			outCursor = Mouse::WAYPOINT;
			return true;
		}
		if (hintType == GameMessage::MSG_SET_RALLY_POINT_HINT)
		{
			const char *hudResetOld = GGC_LOGIC_ENV("GGC_RA3_HUD_CURSOR_RESET_OLD");
			if (!(hudResetOld != nullptr && hudResetOld[0] == '1'))
			{
				outCursor = cursorOf(g_ui.cmdSetRallyCursor, Mouse::SET_RALLY_POINT);
				return true;
			}
		}
		if (hintType == GameMessage::MSG_GET_REPAIRED_HINT)
		{
			outCursor = Mouse::GET_REPAIRED;
			return true;
		}
		if (hintType == GameMessage::MSG_GET_HEALED_HINT)
		{
			outCursor = Mouse::GET_HEALED;
			return true;
		}
		if (hintType == GameMessage::MSG_DO_REPAIR_HINT || hintType == GameMessage::MSG_RESUME_CONSTRUCTION_HINT)
		{
			outCursor = cursorOf(g_ui.cmdRepairValid,
			                     hintType == GameMessage::MSG_RESUME_CONSTRUCTION_HINT ? Mouse::RESUME_CONSTRUCTION : Mouse::DO_REPAIR);
			return true;
		}
		if (hintType == GameMessage::MSG_DO_INVALID_HINT)
		{
			outCursor = Mouse::GENERIC_INVALID;
			return true;
		}
	}

	return false;
}

//-------------------------------------------------------------------------------------------------
namespace
{

// IDA 0x876D50: exact 44 DirectInput key codes that look up "HOTKEY:<KeyDef>" in TheGameText
bool isLocalizedHotKeyCode(Int keyCode)
{
	switch (keyCode)
	{
	case 1: case 14: case 15: case 28: case 29: case 42: case 54: case 55: case 56: case 57: case 58:
	case 69: case 70: case 71: case 72: case 73: case 74: case 75: case 76: case 77: case 78: case 79:
	case 80: case 81: case 82: case 83: case 156: case 157: case 181: case 183: case 184: case 197:
	case 199: case 200: case 201: case 203: case 205: case 207: case 208: case 209: case 210: case 211:
	case 245: case 246:
		return true;
	default:
		return false;
	}
}

const char *keyDefNameForCode(Int keyCode)
{
	for (const LookupListRec *k = KeyNames; k->name; ++k)
		if (k->value == keyCode)
			return k->name;
	return nullptr;
}

const char *fallbackPrintableKeyLabel(Int keyCode, const char *keyDef)
{
	switch (keyCode)
	{
	case 41: return "`";
	case 12: return "-";
	case 13: return "=";
	case 26: return "[";
	case 27: return "]";
	case 43: return "\\";
	case 39: return ";";
	case 40: return "'";
	case 51: return ",";
	case 52: return ".";
	case 53: return "/";
	case 29: case 157: return "Ctrl";
	case 56: case 184: return "Alt";
	case 42: case 54: return "Shift";
	case 15: return "Tab";
	case 57: return "Space";
	case 14: return "Backspace";
	case 28: case 156: return "Enter";
	case 1: return "Esc";
	case 211: return "Delete";
	case 210: return "Insert";
	case 199: return "Home";
	case 207: return "End";
	case 201: return "Page Up";
	case 209: return "Page Down";
	case 200: return "Up";
	case 208: return "Down";
	case 203: return "Left";
	case 205: return "Right";
	default:
		if (keyDef && strncmp(keyDef, "KEY_", 4) == 0)
			return keyDef + 4;
		return keyDef ? keyDef : "";
	}
}

bool fetchGameTextIfPresent(const char *label, UnicodeString &out)
{
	if (!TheGameText || !label || !*label)
		return false;
	Bool exists = FALSE;
	UnicodeString s = TheGameText->fetch(label, &exists);
	if (!exists || s.isEmpty())
		return false;
	out = s;
	return true;
}

UnicodeString formatSingleKey876D50(Int keyCode, const char *explicitKeyDef)
{
	if (keyCode == KEY_NONE || keyCode <= 0)
		return UnicodeString::TheEmptyString;
	const char *kd = (explicitKeyDef && *explicitKeyDef) ? explicitKeyDef : keyDefNameForCode(keyCode);
	if (isLocalizedHotKeyCode(keyCode) && kd && *kd)
	{
		std::string label = std::string("HOTKEY:") + kd;
		UnicodeString loc;
		if (fetchGameTextIfPresent(label.c_str(), loc))
			return loc;
	}
	UnicodeString fb;
	fb.translate(fallbackPrintableKeyLabel(keyCode, kd));
	return fb;
}

std::string wideToUtf8(const UnicodeString &u)
{
	std::string out;
	const WideChar *w = u.str();
	if (!w)
		return out;
	for (; *w; ++w)
	{
		const uint32_t cp = static_cast<uint16_t>(*w);
		if (cp < 0x80)
			out.push_back(static_cast<char>(cp));
		else if (cp < 0x800)
		{
			out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
			out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
		}
		else
		{
			out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
			out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
			out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
		}
	}
	return out;
}

} // namespace

//-------------------------------------------------------------------------------------------------
// IDA 0xB9A930 + 0x876D50 + TOOLTIP:HotKeyNameFormat
bool formatHotKeySlot(const char *slot, UnicodeString &outText)
{
	outText.clear();
	if (!slot || !*slot)
		return false;
	const RA3HotKeys::Binding *b = RA3HotKeys::find(slot);
	if (!b || (b->key == KEY_NONE && b->mods == 0))
		return false;

	UnicodeString sep;
	if (!fetchGameTextIfPresent("HOTKEY:Separator", sep))
		sep.translate("+");

	UnicodeString inner;
	static const struct { Int bit; Int keyCode; const char *keyDef; } kMods[3] = {
		{RA3HotKeys::HOTKEY_CTRL, 29, "KEY_LCTRL"},
		{RA3HotKeys::HOTKEY_ALT, 56, "KEY_LALT"},
		{RA3HotKeys::HOTKEY_SHIFT, 42, "KEY_LSHIFT"},
	};
	int activeMods = 0;
	for (int i = 0; i < 3; ++i)
		if ((b->mods & kMods[i].bit) != 0)
			++activeMods;
	int seenMods = 0;
	for (int i = 0; i < 3; ++i)
	{
		if ((b->mods & kMods[i].bit) == 0)
			continue;
		++seenMods;
		inner.concat(formatSingleKey876D50(kMods[i].keyCode, kMods[i].keyDef));
		// 0xB9A930 appends HOTKEY:Separator after each modifier when key != KEY_NONE (and between multi-modifiers)
		if (b->key != KEY_NONE || seenMods < activeMods)
			inner.concat(sep);
	}
	if (b->key != KEY_NONE)
		inner.concat(formatSingleKey876D50(b->key, b->keyName.str()));
	if (inner.isEmpty())
		return false;

	UnicodeString fmt;
	if (!fetchGameTextIfPresent("TOOLTIP:HotKeyNameFormat", fmt))
		fmt.translate("(%s)");

	const std::string fmtUtf8 = wideToUtf8(fmt);
	const std::string innerUtf8 = wideToUtf8(inner);
	std::string formatted;
	const size_t posLs = fmtUtf8.find("%ls");
	const size_t posS = fmtUtf8.find("%s");
	if (posLs != std::string::npos)
		formatted = fmtUtf8.substr(0, posLs) + innerUtf8 + fmtUtf8.substr(posLs + 3);
	else if (posS != std::string::npos)
		formatted = fmtUtf8.substr(0, posS) + innerUtf8 + fmtUtf8.substr(posS + 2);
	else
		formatted = "(" + innerUtf8 + ")";

	// Re-build UnicodeString preserving wide characters directly without codepage loss
	const WideChar *fw = fmt.str();
	bool replaced = false;
	for (int i = 0; fw && fw[i]; ++i)
	{
		if (!replaced && fw[i] == L'%' && fw[i + 1] == L's')
		{
			outText.concat(inner);
			++i;
			replaced = true;
			continue;
		}
		if (!replaced && fw[i] == L'%' && fw[i + 1] == L'l' && fw[i + 2] == L's')
		{
			outText.concat(inner);
			i += 2;
			replaced = true;
			continue;
		}
		outText.concat(fw[i]);
	}
	if (!replaced)
	{
		outText.clear();
		outText.concat(L'(');
		outText.concat(inner);
		outText.concat(L')');
	}
	return !outText.isEmpty();
}

//-------------------------------------------------------------------------------------------------
bool formatHotKeySlotUtf8(const char *slot, std::string &outUtf8)
{
	UnicodeString u;
	if (!formatHotKeySlot(slot, u))
	{
		outUtf8.clear();
		return false;
	}
	outUtf8 = wideToUtf8(u);
	return !outUtf8.empty();
}

Int scaledMessageFontPointSize(Int displayHeight)
{
	ensureLoaded();
	const Int basePx = g_ui.message.valid ? static_cast<Int>(g_ui.message.font.size) : 12;
	const Int h = displayHeight > 0 ? displayHeight
	                                : ((TheDisplay && TheDisplay->getHeight() > 0) ? TheDisplay->getHeight() : 768);
	const Real px = static_cast<Real>(basePx) * (static_cast<Real>(h) / 768.0f);
	return std::max<Int>(6, static_cast<Int>(REAL_TO_INT_FLOOR(px * 0.75f + 0.5f)));
}

} // namespace RA3TacticalUIData
