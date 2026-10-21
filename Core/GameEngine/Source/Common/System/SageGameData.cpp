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

// SageGameData.cpp -- Red Alert 3's global game data as engine INI blocks. See SageGameData.h.

#include "Common/SageGameData.h"

#include <cstdio>
#include <cstring>

namespace Sage
{

namespace
{

std::string str(const Asset &a, uint32_t off)
{
	if (off + 8 > a.size)
		return std::string();
	const uint32_t len = a.u32(off);
	const char *p = static_cast<const char *>(a.pointer(off + 4));
	if (!p || a.u32(off + 4) + len > a.size)
		return std::string();
	return std::string(p, len);
}

/// Color3 / Color4 values are stored as bytes B, G, R(, A)
std::string rgb(const Asset &a, uint32_t off)
{
	char buf[48];
	snprintf(buf, sizeof(buf), "R:%u G:%u B:%u", a.data[off + 2], a.data[off + 1], a.data[off + 0]);
	return buf;
}

// PlayerTemplate (runtime layout from the SDK schema): +4 Type (PlayerTemplateType: NONPLAYABLE,
// PLAYABLE, OBSERVER, RANDOM, COMMENTATOR, NULL), +8 DisplayNameToken, +48 Side (FactionType:
// RANDOM = -1, Allies, Soviet, Japan, Neutral), +52 StartingBuilding (GameObject name hash),
// +116 PreferredColor, +144 StartingMoney[] ({account, amount}).
enum
{
	PT_NONPLAYABLE = 0,
	PT_PLAYABLE = 1,
	PT_OBSERVER = 2,
};

} // namespace

void writeGameDataIni(AssetDatabase &db, const AssetFinder &find, GameDataIni &out)
{
	// --- factions: the engine knows a few by name (FactionCivilian, FactionObserver)
	struct Faction
	{
		const char *ra3;
		const char *engine;
		const char *side;
	};
	static const Faction factions[] = {
		{"Allies", "FactionAllies", "Allies"},
		{"Soviet", "FactionSoviet", "Soviet"},
		{"Japan", "FactionJapan", "Japan"},
		{"Civilian", "FactionCivilian", "Civilian"},
		{"Observer", "FactionObserver", "Observer"},
	};
	unsigned startMoney = 0;
	for (const Faction &f : factions)
	{
		const Asset *pt = db.find("PlayerTemplate", f.ra3);
		if (!pt || pt->size < 152)
		{
			out.notes.push_back(std::string("PlayerTemplate:") + f.ra3 + " not found");
			continue;
		}
		const uint32_t type = pt->u32(4);
		std::string s = std::string("PlayerTemplate ") + f.engine + "\n";
		s += std::string("  Side = ") + f.side + "\n";
		s += std::string("  PlayableSide = ") + (type == PT_PLAYABLE || type == PT_OBSERVER ? "Yes" : "No") + "\n";
		if (type == PT_OBSERVER)
			s += "  IsObserver = Yes\n";
		const std::string name = str(*pt, 8);
		if (!name.empty())
			s += "  DisplayName = " + name + "\n";
		s += "  PreferredColor = " + rgb(*pt, 116) + "\n";
		const uint32_t count = pt->u32(144), at = pt->u32(148);
		if (count && at + 8 <= pt->size)
		{
			char buf[32];
			snprintf(buf, sizeof(buf), "%u", pt->u32(at + 4));
			s += std::string("  StartMoney = ") + buf + "\n";
			if (type == PT_PLAYABLE && !startMoney)
				startMoney = pt->u32(at + 4);
		}
		if (const uint32_t building = pt->u32(52))
		{
			const Asset *go = find ? find("GameObject", building) : nullptr;
			if (go)
			{
				s += std::string("  StartingBuilding = ") + go->instanceName() + "\n";
				out.startingBuildings.push_back(go->instanceName());
			}
			else
				out.notes.push_back(std::string(f.engine) + ": its starting building is not loaded");
		}
		s += "End\n\n";
		out.playerTemplates += s;
	}

	// --- colours: MultiplayerColor: +4 RGBColor, +8 RGBColorT, +12 RGBNightColor, +16 TooltipName
	for (const Asset *c : db.all(hash("MultiplayerColor")))
	{
		if (c->size < 24)
			continue;
		std::string s = std::string("MultiplayerColor ") + c->instanceName() + "\n";
		s += "  RGBColor = " + rgb(*c, 4) + "\n";
		s += "  RGBNightColor = " + rgb(*c, 12) + "\n";
		const std::string tip = str(*c, 16);
		if (!tip.empty())
			s += "  TooltipName = " + tip + "\n";
		s += "End\n\n";
		out.multiplayer += s;
	}

	// --- MultiplayerSettings: +24 StartCountdownTimer, +28 MaxBeaconsPerPlayer, +40 UseShroud,
	// +41 ShowRandomPlayerTemplate, +42 ShowRandomStartPos, +43 ShowRandomColor
	if (const Asset *m = db.find("MultiplayerSettings", "MultiplayerSettings"))
		if (m->size >= 44)
		{
			char buf[256];
			snprintf(buf, sizeof(buf),
			         "MultiplayerSettings\n  StartCountdownTimer = %u\n  MaxBeaconsPerPlayer = %u\n  UseShroud = %s\n"
			         "  ShowRandomPlayerTemplate = %s\n  ShowRandomStartPos = %s\n  ShowRandomColor = %s\nEnd\n\n",
			         m->u32(24), m->u32(28), m->data[40] ? "Yes" : "No", m->data[41] ? "Yes" : "No",
			         m->data[42] ? "Yes" : "No", m->data[43] ? "Yes" : "No");
			out.multiplayer += buf;
		}

	// --- CameraSettings: +4 DefaultMinHeight, +8 DefaultMaxHeight, +12 DefaultPitchAngle, +16 DefaultYawAngle,
	// +28 ScrollAmountCutoff, +36 CameraAdjustSpeed, +40..+60 the shake intensities (subtle, normal, strong,
	// severe, cine extreme, cine insane), +64 MaxShakeIntensity, +68 MaxShakeRange
	if (const Asset *c = db.find("CameraSettings", "Settings_Camera"))
		if (c->size >= 72)
		{
			auto f = [c](uint32_t off) { float v; memcpy(&v, c->data + off, 4); return v; };
			GameDataIni::Camera &cam = out.camera;
			cam.valid = true;
			cam.minHeight = f(4);
			cam.maxHeight = f(8);
			cam.pitch = f(12);
			cam.yaw = f(16);
			cam.scrollAmountCutoff = f(28);
			cam.adjustSpeed = f(36);
			for (int i = 0; i < 6; ++i)
				cam.shake[i] = f(40 + 4 * i);
			cam.maxShakeIntensity = f(64);
			cam.maxShakeRange = f(68);
		}

	// --- UnitAISettings (tools/sage/layout.py UnitAISettings): +28 MinLowEnergyProductionSpeed,
	// +32 MaxLowEnergyProductionSpeed, +36 LowEnergyPenaltyModifier, +44 SellPercentage (a fraction)
	if (const Asset *u = db.find("UnitAISettings", "Settings_UnitAI"))
		if (u->size >= 48)
		{
			auto f = [u](uint32_t off) { float v; memcpy(&v, u->data + off, 4); return v; };
			GameDataIni::UnitAI &ai = out.unitAI;
			ai.valid = true;
			ai.minLowEnergyProductionSpeed = f(28);
			ai.maxLowEnergyProductionSpeed = f(32);
			ai.lowEnergyPenaltyModifier = f(36);
			ai.sellPercentage = f(44);
		}

	// --- AIData (tools/sage/layout.py AIData): the fields the engine's AIData has too. Times are milliseconds (the
	// engine's durations), GuardChaseUnitFrames too (15000: as Red Alert 3's own scan rates, 500 and 1000)
	if (const Asset *a = db.find("AIData", "AIData"))
		if (a->size >= 212)
		{
			auto f = [a](uint32_t off) { float v; memcpy(&v, a->data + off, 4); return v; };
			auto yes = [a](uint32_t off) { return a->data[off] ? "Yes" : "No"; };
			char buf[2048];
			snprintf(buf, sizeof(buf),
			         "AIData\n"
			         "  StructureSeconds = %g\n  TeamSeconds = %g\n  Wealthy = %u\n  Poor = %u\n"
			         "  StructuresWealthyRate = %g\n  TeamsWealthyRate = %g\n  StructuresPoorRate = %g\n  TeamsPoorRate = %g\n"
			         "  TeamResourcesToStart = %g\n"
			         "  GuardChaseUnitsDuration = %u\n  GuardEnemyScanRate = %u\n  GuardEnemyReturnScanRate = %u\n"
			         "  WallHeight = %g\n  SkirmishGroupFudgeDistance = %g\n  MaxRecruitRadius = %g\n  RepulsedDistance = %g\n"
			         "  MinDistanceForGroup = %g\n  RebuildDelayTimeSeconds = %d\n  SupplyCenterSafeRadius = %g\n"
			         "  AIDozerBoredRadiusModifier = %g\n  MaxRetaliationDistance = %g\n  RetaliationFriendsRadius = %g\n"
			         "  EnableRepulsors = %s\n  ForceSkirmishAI = %s\n  RotateSkirmishBases = %s\n  AttackUsesLineOfSight = %s\n"
			         "  AICrushesInfantry = %s\n"
			         "End\n\n",
			         f(4), f(8), a->u32(12), a->u32(16), f(20), f(24), f(28), f(32), f(36),
			         a->u32(40), a->u32(44), a->u32(48),
			         f(52), f(56), f(60), f(64), f(68), (int)a->u32(76), f(80), f(84), f(132), f(136),
			         yes(204), yes(205), yes(206), yes(207), yes(208));
			out.aiData = buf;
		}

	// --- the starting money of the factions is the default choice
	if (startMoney)
	{
		char buf[96];
		snprintf(buf, sizeof(buf), "MultiplayerStartingMoneyChoice\n  Value = %u\n  Default = Yes\nEnd\n\n", startMoney);
		out.multiplayer += buf;
	}
}

} // namespace Sage
