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


// SageGameData.cpp -- the global game data of a SAGE game as engine INI blocks. See SageGameData.h.
//
// The assets are read by field name, through the current game's compiled layout (TokenObject::root,
// Common/SageXmlView.h), so the same code reads Red Alert 3's, Uprising's and Command & Conquer 3's.

#include "Common/SageGameData.h"
#include "Common/LogicSwitch.h"
#include "Common/SageGame.h"
#include "Common/SageTokenized.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <set>

namespace Sage
{

namespace
{

/// an asset as a structure of the current game's layout; invalid when it is not loaded
TokenObject view(const Asset *a)
{
	return a && a->data ? TokenObject::root(*a) : TokenObject();
}

/// Color3 / Color4 values are stored as bytes B, G, R(, A)
std::string rgb(const TokenObject &t, const char *field)
{
	const uint32_t off = t.offset(field);
	const Asset *a = t.asset();
	char buf[48];
	if (!off || !a || off + 3 > a->size)
		return "R:0 G:0 B:0";
	snprintf(buf, sizeof(buf), "R:%u G:%u B:%u", a->data[off + 2], a->data[off + 1], a->data[off + 0]);
	return buf;
}

// PlayerTemplate Type (PlayerTemplateType: NONPLAYABLE, PLAYABLE, OBSERVER, RANDOM, COMMENTATOR, NULL)
enum
{
	PT_NONPLAYABLE = 0,
	PT_PLAYABLE = 1,
	PT_OBSERVER = 2,
};

/// "PlayerTemplate <name>" ... "End" blocks of an INI text: name, then key = value (comments and #defines left out; 1.1.5:
/// a block with no name, "GameData", too)
struct IniBlock
{
	std::string name;
	std::vector<std::pair<std::string, std::string>> fields;
	std::string get(const char *key) const
	{
		for (const auto &f : fields)
			if (strcmp(f.first.c_str(), key) == 0)
				return f.second;
		return std::string();
	}
};

std::vector<IniBlock> iniBlocks(const std::string &text, const char *kind)
{
	std::vector<IniBlock> out;
	IniBlock *cur = nullptr;
	size_t pos = 0;
	auto trim = [](std::string s)
	{
		const size_t a = s.find_first_not_of(" \t\r");
		const size_t b = s.find_last_not_of(" \t\r");
		return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
	};
	while (pos < text.size())
	{
		size_t eol = text.find('\n', pos);
		if (eol == std::string::npos)
			eol = text.size();
		std::string line = text.substr(pos, eol - pos);
		pos = eol + 1;
		const size_t comment = line.find_first_of(";");
		if (comment != std::string::npos)
			line.erase(comment);
		const size_t slashes = line.find("//");
		if (slashes != std::string::npos)
			line.erase(slashes);
		line = trim(line);
		if (line.empty() || line[0] == '#')
			continue;
		if (!cur)
		{
			const size_t n = strlen(kind);
			if (line.compare(0, n, kind) == 0 && (line.size() == n || line[n] == ' ' || line[n] == '\t'))
			{
				out.push_back(IniBlock());
				cur = &out.back();
				cur->name = trim(line.substr(n));
			}
			continue;
		}
		if (line == "End" || line == "END")
		{
			cur = nullptr;
			continue;
		}
		const size_t eq = line.find('=');
		if (eq != std::string::npos)
			cur->fields.push_back(std::make_pair(trim(line.substr(0, eq)), trim(line.substr(eq + 1))));
	}
	return out;
}

void appendIniMouseCursors(const std::string &mouseIniText, GameDataIni &out);

} // namespace

void writeGameDataIni(AssetDatabase &db, const AssetFinder &find, GameDataIni &out, const std::string *playerTemplateIni,
                      const std::string *gameDataIni, const std::string *mouseIni)
{
	// --- factions: Tiberian Twilight's from its PlayerTemplate assets, Command & Conquer 3's and Kane's Wrath's from their INI
	// file. Red Alert 3's and Uprising's are not made here (RA3PlayerTemplate::makeEngineFactions)
	const bool cc4 = currentGame() == Game::TiberianTwilight;
	unsigned startMoney = 0;
	if (!playerTemplateIni && cc4)
	{
		struct Faction
		{
			const char *ra3;
			const char *engine;
			const char *side;
		};
		static const Faction cc4Factions[] = {
			{"GDI", "FactionGDI", "GDI"},
			{"NOD", "FactionNOD", "NOD"},
			{"Alien", "FactionAlien", "Alien"},
			{"Civilian", "FactionCivilian", "Civilian"},
			{"Observer", "FactionObserver", "Observer"},
		};
		for (const Faction &f : cc4Factions)
		{
			const Asset *pa = db.find("PlayerTemplate", f.ra3);
			const TokenObject pt = view(pa);
			if (!pt.isStructure())
			{
				out.notes.push_back(std::string("PlayerTemplate:") + f.ra3 + " not found");
				continue;
			}
			const uint32_t type = pt.getU32("Type");
			std::string s = std::string("PlayerTemplate ") + f.engine + "\n";
			s += std::string("  Side = ") + f.side + "\n";
			s += std::string("  PlayableSide = ") + (type == PT_PLAYABLE || type == PT_OBSERVER ? "Yes" : "No") + "\n";
			if (type == PT_OBSERVER)
				s += "  IsObserver = Yes\n";
			const std::string name = pt.getString("DisplayNameToken");
			if (!name.empty() && type != PT_NONPLAYABLE)
				s += "  DisplayName = " + name + "\n";
			s += "  PreferredColor = " + rgb(pt, "PreferredColor") + "\n";
			const std::vector<TokenObject> money = pt.list("StartingMoney");
			if (!money.empty() && type == PT_PLAYABLE && !startMoney)
				startMoney = money.front().getU32("Amount");
			if (type == PT_PLAYABLE && find)
			{
				const std::string crawler = std::string(f.ra3) + "CrawlerAVehicle";
				if (const Asset *go = find("GameObject", instanceHash(crawler.c_str())))
				{
					s += "  StartingBuilding = " + objectName(go->instanceName()) + "\n";
					out.startingBuildings.push_back(go->instanceName());
					out.notes.push_back(std::string(f.engine) + ": starts with " + go->instanceName() + " (the offense crawler)");
				}
				else
					out.notes.push_back(std::string(f.engine) + ": no " + crawler);
			}
			s += "End\n\n";
			out.playerTemplates += s;
		}
	}

	// --- Command & Conquer 3 and Kane's Wrath keep their factions in an INI file (data\ini\playertemplate.ini, the
	// engine's own format): the fields the engine has, its starting building when that is loaded (FactionRandom is the
	// engine's own choice)
	if (playerTemplateIni)
		for (const IniBlock &b : iniBlocks(*playerTemplateIni, "PlayerTemplate"))
		{
			if (b.get("IsRandom") == "Yes")
				continue;
			std::string s = "PlayerTemplate " + b.name + "\n";
			for (const char *key : {"Side", "PlayableSide", "IsObserver", "DisplayName", "PreferredColor"})
			{
				const std::string v = b.get(key);
				if (!v.empty())
					s += std::string("  ") + key + " = " + v + "\n";
			}
			const std::string building = b.get("StartingBuilding");
			if (!building.empty())
			{
				if (find && find("GameObject", instanceHash(building.c_str())))
				{
					s += "  StartingBuilding = " + objectName(building) + "\n";
					out.startingBuildings.push_back(building);
				}
				else
					out.notes.push_back(b.name + ": its starting building " + building + " is not loaded");
			}
			s += "End\n\n";
			out.playerTemplates += s;
		}

	if (gameDataIni)
	{
		// (1.1.5) Command & Conquer 3, Kane's Wrath: the GameData block of data\ini\gamedata.ini (after default\gamedata.ini's):
		// DefaultCameraMinHeight, DefaultCameraMaxHeight, DefaultCameraPitchAngle (from straight down, as Red Alert 3's),
		// DefaultCameraYawAngle, CameraAdjustSpeed, the shake intensities, MaxShakeIntensity, MaxShakeRange; no
		// ScrollAmountCutoff (the engine's stays: -1)
		std::map<std::string, float> v;
		for (const IniBlock &b : iniBlocks(*gameDataIni, "GameData"))
			for (const auto &f : b.fields)
			{
				char *end = nullptr;
				const float x = strtof(f.second.c_str(), &end);
				if (end != f.second.c_str())
					v[f.first] = x;
			}
		out.gameData = v;
		static const char *const NEEDED[] = {"DefaultCameraMinHeight", "DefaultCameraMaxHeight", "DefaultCameraPitchAngle"};
		bool all = true;
		for (const char *k : NEEDED)
			all = all && v.count(k);
		if (all)
		{
			GameDataIni::Camera &cam = out.camera;
			auto get = [&v](const char *k, float def) { const auto it = v.find(k); return it == v.end() ? def : it->second; };
			cam.valid = true;
			cam.minHeight = v["DefaultCameraMinHeight"];
			cam.maxHeight = v["DefaultCameraMaxHeight"];
			cam.rawPitch = v["DefaultCameraPitchAngle"];
			cam.pitch = 90.0f - cam.rawPitch;
			cam.yaw = get("DefaultCameraYawAngle", 0);
			cam.scrollAmountCutoff = get("ScrollAmountCutoff", -1);
			cam.adjustSpeed = get("CameraAdjustSpeed", -1);
			// CC3 1.9 GlobalData FieldParse 0xA639E0 + ctor 0x5643E4 camera & scroll fields (E1 + E2):
			cam.scrollSpeedScalar = get("DefaultCameraScrollSpeedScalar", 1.0f);
			cam.heightMapSmoothnessScalar = get("DefaultCameraMapHeightSmoothnessScalar", 1.0f);
			cam.scrollPitchMultiplier = get("ScrollPitchMultiplier", 0.15f);
			cam.lockHeightDelta = get("CameraLockHeightDelta", 250.0f);
			cam.terrainSampleRadiusForHeight = get("CameraTerrainSampleRadiusForHeight", 0.0f);
			cam.easeFactor = get("CameraEaseFactor", 0.2f);
			cam.horizontalScrollSpeedFactor = get("HorizontalScrollSpeedFactor", 1.0f);
			cam.verticalScrollSpeedFactor = get("VerticalScrollSpeedFactor", 1.0f);
			cam.screenEdgeScrollSpeedFactor = get("ScreenEdgeScrollSpeedFactor", 1.0f);
			cam.screenEdgeScrollRampTime = get("ScreenEdgeScrollRampTime", 0.3f);
			cam.keyboardScrollSpeedFactor = get("KeyboardScrollSpeedFactor", 1.0f);
			cam.keyboardCameraRotateSpeed = get("KeyboardCameraRotateSpeed", 0.1f);
			static const char *const SHAKES[6] = {"ShakeSubtleIntensity", "ShakeNormalIntensity", "ShakeStrongIntensity",
			                                      "ShakeSevereIntensity", "ShakeCineExtremeIntensity", "ShakeCineInsaneIntensity"};
			for (int i = 0; i < 6; ++i)
				cam.shake[i] = get(SHAKES[i], -1);
			cam.maxShakeIntensity = get("MaxShakeIntensity", -1);
			cam.maxShakeRange = get("MaxShakeRange", -1);
			out.notes.push_back("camera: from data\\ini\\gamedata.ini");
		}
		else
			out.notes.push_back(gameDataIni->empty() ? "camera: no data\\ini\\gamedata.ini"
			                                          : "camera: gamedata.ini has no DefaultCameraMinHeight/MaxHeight/PitchAngle");
	}

	// --- (R10.1) the mouse (Mouse: DragTolerance): without a "Mouse" block the engine's drag tolerances are 0 and no real
	// click is a click (every press that lasts a millisecond or moves a pixel is a drag: no orders). How far a click may
	// move is the game's; how long it may last is the engine's own (250 ms, as Zero Hour: Red Alert 3's DragThreshold,
	// 100 ms, would turn ordinary clicks into drags), the camera's tolerance too
	{
		int tolerance = 0;
		for (const Asset *listed : db.all(hash("Mouse")))
		{
			const TokenObject m = view(db.find(listed->typeId, listed->instanceId));
			if (m.isStructure())
			{
				tolerance = (int)m.getU32("DragTolerance");
				break;
			}
		}
		const bool own = tolerance > 0 && tolerance <= 200;
		char buf[192];
		snprintf(buf, sizeof(buf), "Mouse\n  DragTolerance = %d\n  DragTolerance3D = 25\n  DragToleranceMS = 250\nEnd\n\n",
		         own ? tolerance : 25);
		out.mouse += buf;
		char whose[64];
		snprintf(whose, sizeof(whose), " (%s's)", gameName(currentGame()));
		snprintf(buf, sizeof(buf), "mouse: a click moves at most %d pixels%s", own ? tolerance : 25,
		         own ? whose : " (no Mouse asset: the engine's own)");
		out.notes.push_back(buf);
	}

	// --- (R10.1) the cursors (MouseCursor: File, NumDirections) for the engine's: which of the game's cursors each of the
	// engine's is. The engine's that the game has none for take its Normal one (Command & Conquer 3 has no MouseCursor
	// assets: none)
	if (!db.all(hash("MouseCursor")).empty())
	{
		struct Cursor
		{
			const char *engine;
			const char *ra3;
		};
		static const Cursor cursors[] = {
			{"Normal", "Normal"}, {"Arrow", "Arrow"}, {"Scroll", "Scroll"}, {"Target", "TargetAbility"},
			{"Move", "MoveTo"}, {"AttackMove", "AttackMoveTo"}, {"AttackObj", "AttackObject"},
			{"ForceAttackObj", "ForceAttackObject"}, {"ForceAttackGround", "ForceAttackGround"}, {"Build", "Normal"},
			{"InvalidBuild", "Invalid"}, {"GenericInvalid", "Invalid"}, {"Select", "Selecting"},
			{"EnterFriendly", "Enter"}, {"EnterAggressive", "Enter"}, {"SetRallyPoint", "SetRallyPoint"},
			{"GetRepaired", "ToggleRepair"}, {"GetHealed", "ToggleRepair"}, {"DoRepair", "ToggleRepair"},
			{"ResumeConstruction", "Normal"}, {"CaptureBuilding", "CaptureBuilding"}, {"SnipeVehicle", "TargetAbility"},
			{"LaserGuidedMissiles", "TargetAbility"}, {"TankHunterTNTAttack", "ExplosiveCharge"},
			{"StabAttack", "TargetAbility"}, {"PlaceRemoteCharge", "ExplosiveCharge"}, {"PlaceTimedCharge", "ExplosiveCharge"},
			{"Defector", "TargetAbility"}, {"Dock", "Dock"}, {"FireFlame", "TargetAbility"}, {"FireBomb", "TargetAbility"},
			{"PlaceBeacon", "PlaceMpBeacon"}, {"DisguiseAsVehicle", "Disguise"}, {"Waypoint", "Waypoint"},
			// (R10.4) "OutRange": what is out of reach is attacked after moving (the engine's own look for it); Red Alert 3
			// shows its attack cursor for that too
			{"OutRange", "AttackObject"}, {"StabAttackInvalid", "Invalid"}, {"PlaceChargeInvalid", "Invalid"},
			{"Hack", "TargetAbility"}, {"ParticleUplinkCannon", "TargetAbility"},
			// (R10.2) the command modes
			{"SellAllies", "SellAllies"}, {"SellSoviet", "SellSoviet"}, {"SellJapan", "SellJapan"},
			{"CantSellAllies", "CantSellAllies"}, {"CantSellSoviet", "CantSellSoviet"}, {"CantSellJapan", "CantSellJapan"},
			{"CantRepair", "CantToggleRepair"},
			// (2026-10-29) a power's aim (its button's ValidTargetCursor, AdditionalValidTargetCursor)
			{"RA3ChronoSwapSelect", "ChronoSwapSelect"}, {"RA3ChronoSwapTeleport", "ChronoSwapTeleport"},
			// (Phase 3 Tactical UI & Cursors) remaining retail MouseCursors.xml cursors
			{"RA3ClearGarrison", "ClearGarrison"}, {"RA3CallAirstrike", "CallAirstrike"},
			{"RA3GetCrate", "GetCrate"}, {"RA3MineOre", "MineOre"},
			{"RA3ForceMoveTo", "ForceMoveTo"}, {"RA3ForceAttackMoveTo", "ForceAttackMoveTo"},
			{"RA3ReverseMoveTo", "ReverseMoveTo"}, {"RA3ChargeDefenses", "ChargeDefenses"},
			{"RA3TelestratorDraw", "TelestratorDraw"}, {"RA3PingRadar", "PingRadar"},
			{"RA3EnterText", "EnterText"}, {"RA3PlaceMpBeaconAttached", "PlaceMpBeaconAttached"},
			{"RA3PlaceAssaultBeacon", "PlaceAssaultBeacon"}, {"RA3PlaceAssaultBeaconAttached", "PlaceAssaultBeaconAttached"},
			{"RA3PlaceHoldBeacon", "PlaceHoldBeacon"}, {"RA3PlaceHoldBeaconAttached", "PlaceHoldBeaconAttached"},
			{"RA3InfiltrateVisionStructure", "Infiltrate_VisionStructure"}, {"RA3InfiltrateEnergy", "Infiltrate_Energy"},
			{"RA3InfiltrateStealMoney", "Infiltrate_StealMoney"}, {"RA3InfiltrateVisionUnits", "Infiltrate_VisionUnits"},
			{"RA3InfiltrateResetTimer", "Infiltrate_ResetTimer"},
		};
		auto file = [&db](const char *ra3, unsigned &directions) {
			directions = 1;
			const TokenObject c = view(db.find("MouseCursor", ra3));
			if (!c.isStructure())
				return std::string();
			directions = std::max(1u, std::min(8u, c.getU32("NumDirections")));
			return c.getString("File");
		};
		unsigned normalDirections = 1, own = 0;
		const std::string normal = file("Normal", normalDirections);
		for (const Cursor &c : cursors)
		{
			unsigned directions = 1;
			std::string f = file(c.ra3, directions);
			if (f.empty())
				f = normal, directions = normalDirections;
			else
				++own;
			if (f.empty())
				continue;
			char buf[160];
			snprintf(buf, sizeof(buf), "MouseCursor %s\n  Texture = %s\n  Directions = %u\nEnd\n\n", c.engine, f.c_str(), directions);
			out.mouse += buf;
		}
		char note[128];
		snprintf(note, sizeof(note), "cursors: %u of the engine's %u from %s's own%s", own,
		         (unsigned)(sizeof(cursors) / sizeof(cursors[0])), gameName(currentGame()),
		         normal.empty() ? " (no Normal cursor)" : "");
		out.notes.push_back(note);
	}
	else if (mouseIni && !mouseIni->empty())
	{
		appendIniMouseCursors(*mouseIni, out);
	}

	out.startMoney = startMoney;
}

bool readGameIni(FileSource &files, const char *path, std::string &text)
{
	std::vector<uint8_t> raw, plain;
	std::string error;
	if (!files.read(path, raw))
	{
		// (a folder of loose files: forward slashes)
		std::string p = path;
		std::replace(p.begin(), p.end(), '\\', '/');
		if (!files.read(p, raw))
			return false;
	}
	if (isRefPack(raw.data(), raw.size()) && refPackDecompress(raw.data(), raw.size(), plain, error))
		raw.swap(plain);
	text.assign(raw.begin(), raw.end());
	return true;
}

namespace
{

/// the lines of an INI text without comments (";", "//") and blanks, trimmed; #define NAME value lines become macros, and
/// a value that is a macro's name is its value
struct IniLines
{
	std::vector<std::string> lines;
	std::map<std::string, std::string> macros;

	static std::string trim(const std::string &s)
	{
		const size_t a = s.find_first_not_of(" \t\r");
		const size_t b = s.find_last_not_of(" \t\r");
		return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
	}
	void add(const std::string &text)
	{
		size_t pos = 0;
		while (pos < text.size())
		{
			size_t eol = text.find('\n', pos);
			if (eol == std::string::npos)
				eol = text.size();
			std::string line = text.substr(pos, eol - pos);
			pos = eol + 1;
			const size_t comment = line.find(';');
			if (comment != std::string::npos)
				line.erase(comment);
			const size_t slashes = line.find("//");
			if (slashes != std::string::npos)
				line.erase(slashes);
			line = trim(line);
			if (line.empty())
				continue;
			if (line.compare(0, 8, "#define ") == 0 || line.compare(0, 8, "#define\t") == 0)
			{
				const std::string rest = trim(line.substr(8));
				const size_t sp = rest.find_first_of(" \t");
				if (sp != std::string::npos)
					macros[rest.substr(0, sp)] = trim(rest.substr(sp));
				continue;
			}
			if (line[0] == '#')
				continue;
			lines.push_back(line);
		}
	}
	std::string value(const std::string &v) const
	{
		const std::map<std::string, std::string>::const_iterator it = macros.find(v);
		return it == macros.end() ? v : it->second;
	}
};

/// "Key = value" (false when the line is not one)
bool keyValue(const std::string &line, std::string &key, std::string &value)
{
	const size_t eq = line.find('=');
	if (eq == std::string::npos)
		return false;
	key = IniLines::trim(line.substr(0, eq));
	value = IniLines::trim(line.substr(eq + 1));
	return true;
}

/// the first word of a line, and the rest
void firstWord(const std::string &line, std::string &word, std::string &rest)
{
	const size_t sp = line.find_first_of(" \t");
	word = sp == std::string::npos ? line : line.substr(0, sp);
	rest = sp == std::string::npos ? std::string() : IniLines::trim(line.substr(sp));
}

std::string toLowerAscii(std::string s)
{
	for (char &ch : s)
		if (ch >= 'A' && ch <= 'Z')
			ch = static_cast<char>(ch - 'A' + 'a');
	return s;
}

std::string stripCursorExt(const std::string &tex)
{
	const std::string low = toLowerAscii(tex);
	if (low.size() > 4 && (low.compare(low.size() - 4, 4, ".cur") == 0 || low.compare(low.size() - 4, 4, ".ani") == 0))
		return tex.substr(0, tex.size() - 4);
	return tex;
}

void appendIniMouseCursors(const std::string &mouseIniText, GameDataIni &out)
{
	struct ParsedCursor
	{
		std::string texture;
		std::string hotSpot;
		unsigned directions = 1;
	};
	IniLines in;
	in.add(mouseIniText);
	std::map<std::string, ParsedCursor> parsed;
	std::string currentName;
	ParsedCursor current;
	for (size_t i = 0; i < in.lines.size(); ++i)
	{
		std::string word, rest;
		firstWord(in.lines[i], word, rest);
		const std::string wlow = toLowerAscii(word);
		if (currentName.empty())
		{
			if (wlow == "mousecursor" && !rest.empty())
			{
				currentName = toLowerAscii(rest);
				current = ParsedCursor();
			}
			continue;
		}
		if (wlow == "end")
		{
			if (!current.texture.empty())
				parsed[currentName] = current;
			currentName.clear();
			continue;
		}
		std::string k, v;
		if (!keyValue(in.lines[i], k, v))
			continue;
		v = in.value(v);
		const std::string klow = toLowerAscii(k);
		if (klow == "texture" || (klow == "image" && current.texture.empty()))
			current.texture = stripCursorExt(v);
		else if (klow == "directions")
		{
			const int d = std::atoi(v.c_str());
			current.directions = d < 1 ? 1u : (d > 8 ? 8u : static_cast<unsigned>(d));
		}
		else if (klow == "hotspot")
			current.hotSpot = v;
	}
	if (!currentName.empty() && !current.texture.empty())
		parsed[currentName] = current;
	if (parsed.empty())
		return;

	struct CursorMap
	{
		const char *engine;
		const char *iniName;
	};
	static const CursorMap cursors[] = {
		{"Normal", "normal"}, {"Arrow", "arrow"}, {"Scroll", "scroll"}, {"Target", "target"},
		{"Move", "move"}, {"AttackMove", "attackmove"}, {"AttackObj", "attackobj"},
		{"ForceAttackObj", "forceattackobj"}, {"ForceAttackGround", "forceattackground"}, {"Build", "normal"},
		{"InvalidBuild", "genericinvalid"}, {"GenericInvalid", "genericinvalid"}, {"Select", "select"},
		{"EnterFriendly", "enterfriendly"}, {"EnterAggressive", "enteraggressive"}, {"SetRallyPoint", "setrallypoint"},
		{"GetRepaired", "getrepaired"}, {"GetHealed", "gethealed"}, {"DoRepair", "togglerepair"},
		{"ResumeConstruction", "normal"}, {"CaptureBuilding", "capturebuilding"}, {"SnipeVehicle", "evilabilityobj"},
		{"LaserGuidedMissiles", "evilabilityobj"}, {"TankHunterTNTAttack", "explosivecharge"},
		{"StabAttack", "stabattack"}, {"PlaceRemoteCharge", "explosivecharge"}, {"PlaceTimedCharge", "explosivecharge"},
		{"Defector", "evilabilityobj"}, {"Dock", "dock"}, {"FireFlame", "evilabilityobj"}, {"FireBomb", "evilabilityobj"},
		{"PlaceBeacon", "placebeacon"}, {"DisguiseAsVehicle", "evilabilityobj"}, {"Waypoint", "waypoint"},
		{"OutRange", "outrange"}, {"StabAttackInvalid", "genericinvalid"}, {"PlaceChargeInvalid", "genericinvalid"},
		{"Hack", "evilabilityobj"}, {"ParticleUplinkCannon", "evilabilityobj"},
		{"SellAllies", "sell"}, {"SellSoviet", "sell"}, {"SellJapan", "sell"},
		{"CantSellAllies", "cantsell"}, {"CantSellSoviet", "cantsell"}, {"CantSellJapan", "cantsell"},
		{"CantRepair", "canttogglerepair"},
		{"RA3ChronoSwapSelect", "evilabilityobj"}, {"RA3ChronoSwapTeleport", "evilabilityobj"},
		{"RA3ClearGarrison", "cleargarrison"}, {"RA3CallAirstrike", "bombard"},
		{"RA3GetCrate", "select"}, {"RA3MineOre", "axe"},
		{"RA3ForceMoveTo", "forcemove"}, {"RA3ForceAttackMoveTo", "forceattackmove"},
		{"RA3ReverseMoveTo", "reversemove"}, {"RA3ChargeDefenses", "chargedefenses"},
		{"RA3TelestratorDraw", "telestratordraw"}, {"RA3PingRadar", "placebeacon"},
		{"RA3EnterText", "normal"}, {"RA3PlaceMpBeaconAttached", "placebeacon"},
		{"RA3PlaceAssaultBeacon", "placebeacon"}, {"RA3PlaceAssaultBeaconAttached", "placebeacon"},
		{"RA3PlaceHoldBeacon", "placebeacon"}, {"RA3PlaceHoldBeaconAttached", "placebeacon"},
		{"RA3InfiltrateVisionStructure", "enteraggressive"}, {"RA3InfiltrateEnergy", "enteraggressive"},
		{"RA3InfiltrateStealMoney", "enteraggressive"}, {"RA3InfiltrateVisionUnits", "enteraggressive"},
		{"RA3InfiltrateResetTimer", "enteraggressive"},
	};

	const ParsedCursor *fallback = nullptr;
	std::map<std::string, ParsedCursor>::const_iterator fit = parsed.find("normal");
	if (fit == parsed.end())
		fit = parsed.find("arrow");
	if (fit != parsed.end())
		fallback = &fit->second;

	unsigned own = 0;
	for (const CursorMap &c : cursors)
	{
		const ParsedCursor *chosen = nullptr;
		std::map<std::string, ParsedCursor>::const_iterator it = parsed.find(c.iniName);
		if (it != parsed.end() && !it->second.texture.empty())
		{
			chosen = &it->second;
			++own;
		}
		else
		{
			chosen = fallback;
		}
		if (!chosen || chosen->texture.empty())
			continue;
		char buf[224];
		if (!chosen->hotSpot.empty())
			snprintf(buf, sizeof(buf), "MouseCursor %s\n  Texture = %s\n  Directions = %u\n  HotSpot = %s\nEnd\n\n",
			         c.engine, chosen->texture.c_str(), chosen->directions, chosen->hotSpot.c_str());
		else
			snprintf(buf, sizeof(buf), "MouseCursor %s\n  Texture = %s\n  Directions = %u\nEnd\n\n",
			         c.engine, chosen->texture.c_str(), chosen->directions);
		out.mouse += buf;
	}
	char note[128];
	snprintf(note, sizeof(note), "cursors: %u of the engine's %u from %s's mouse.ini%s", own,
	         (unsigned)(sizeof(cursors) / sizeof(cursors[0])), gameName(currentGame()),
	         fallback == nullptr ? " (no Normal cursor)" : "");
	out.notes.push_back(note);
}

} // namespace

std::vector<EvaEventData> readEvaIni(const std::string &defaults, const std::string &text, std::vector<std::string> *notes)
{
	IniLines in;
	in.add(defaults);
	const size_t defaultLines = in.lines.size();
	in.add(text);
	EvaEventData base;              // DefaultEvaEvent's values
	base.priority = 5;
	base.timeBetween = 20;
	base.expiration = 1.5f;
	std::vector<EvaEventData> out;
	std::map<std::string, size_t> index;
	unsigned unknown = 0;
	for (size_t i = 0; i < in.lines.size(); ++i)
	{
		std::string word, name;
		firstWord(in.lines[i], word, name);
		const bool predefined = word == "PredefinedEvaEvent";
		if ((!predefined && word != "NewEvaEvent") || name.empty())
			continue;   // (MiscEvaData, EvaEventForwardReference...: below, their lines are skipped as the blocks' are not)
		EvaEventData e = base;
		e.name = name;
		e.predefined = predefined;
		e.sideSounds.clear();
		e.blocks.clear();
		int depth = 1;
		std::string side, sound;
		for (++i; i < in.lines.size() && depth > 0; ++i)
		{
			const std::string &line = in.lines[i];
			std::string key, value;
			if (line == "End" || line == "END")
			{
				if (--depth == 1 && !side.empty())
				{
					// (a SideSound: its sound for each of its sides)
					if (!sound.empty())
						e.sideSounds.push_back(std::make_pair(side, sound));
					side.clear();
					sound.clear();
				}
				continue;
			}
			if (line == "SideSound")
			{
				++depth;
				side = "?";
				sound.clear();
				continue;
			}
			if (!keyValue(line, key, value))
				continue;
			value = in.value(value);
			if (depth == 2)
			{
				if (key == "Side")
					side = value;
				else if (key == "Sound")
					sound = value;
				continue;
			}
			if (key == "Priority")
				e.priority = atoi(value.c_str());
			else if (key == "TimeBetweenEventsMS")
				e.timeBetween = (float)atof(value.c_str()) / 1000;
			else if (key == "ExpirationTimeMS")
				e.expiration = (float)atof(value.c_str()) / 1000;
			else if (key == "QuietTimeMS")
				e.quiet = (float)atof(value.c_str()) / 1000;
			else if (key == "OtherEvaEventsToBlock")
			{
				std::string w, rest = value;
				while (!rest.empty())
				{
					firstWord(rest, w, rest);
					if (!w.empty())
						e.blocks.push_back(w);
				}
			}
			else if (key != "CountAsJumpToLocation" && key != "AlwaysPlayFromHomeBase" && key != "SuppressOnPC" &&
			         key != "SuppressOn360")
				++unknown;
		}
		--i;
		if (i < defaultLines || e.name == "DefaultEvaEvent")
		{
			// (default\eva.ini: the values the others start with)
			if (e.name == "DefaultEvaEvent")
			{
				base = e;
				base.name.clear();
				base.sideSounds.clear();
			}
			continue;
		}
		const std::map<std::string, size_t>::const_iterator it = index.find(e.name);
		if (it != index.end())
			out[it->second] = e;
		else
		{
			index[e.name] = out.size();
			out.push_back(e);
		}
	}
	if (notes && unknown)
		notes->push_back("eva.ini: " + std::to_string(unknown) + " settings the engine has no use for");
	return out;
}

std::vector<EvaEventData> readEvaEvents(AssetDatabase &db, const AssetFinder &find, std::vector<std::string> *notes)
{
	std::vector<EvaEventData> out;
	unsigned noSide = 0, silent = 0;
	for (const Asset *a : db.all(hash("EvaEvent")))
	{
		const TokenObject e = a->data && a->size >= 44 ? TokenObject::root(*a) : TokenObject();
		if (!e.isStructure())
			continue;
		EvaEventData d;
		d.name = a->instanceName();
		d.priority = (int)e.getU32("Priority");
		d.timeBetween = e.getFloat("TimeBetweenEvents");
		d.expiration = e.getFloat("ExpirationTime");
		d.quiet = e.getFloat("QuietTime");
		d.wait = e.getFloat("TimeToWaitBeforePlaying");
		for (const TokenObject &ss : e.list("SideSound"))
		{
			const Asset *sound = ss.getRef("Sound");
			if (!ss.getId("Sound"))
			{
				++silent;   // (no sound for that side in the data: Tiberian Twilight's Alien, often)
				continue;
			}
			std::string side;
			const XmlField *f = ss.view().field("Side");
			if (f && f->value == XV_ENUM)
			{
				// (Tiberian Twilight: a FactionType)
				const char *n = ss.view().enumName("Side");
				side = n ? n : "";
			}
			else if (const Asset *pt = find ? find("PlayerTemplate", ss.getId("Side")) : nullptr)
				side = pt->instanceName();
			if (!sound || side.empty())
			{
				++noSide;
				continue;
			}
			d.sideSounds.push_back(std::make_pair(side, std::string(sound->instanceName())));
		}
		for (uint32_t id : e.ids("OtherEvaEventToBlock"))
			if (const Asset *b = find ? find("EvaEvent", id) : nullptr)
				d.blocks.push_back(b->instanceName());
		out.push_back(d);
	}
	if (notes && silent)
		notes->push_back("EvaEvent: " + std::to_string(silent) + " sides with no sound in the data");
	if (notes && noSide)
		notes->push_back("EvaEvent: " + std::to_string(noSide) + " sounds by side whose sound or side is not loaded");
	return out;
}

} // namespace Sage
