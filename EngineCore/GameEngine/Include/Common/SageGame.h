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
// SageGame.h -- which SAGE game's data is loaded (CustomSageEngine).
//
// The games share the asset stream format but not everything in it: Uprising (Red Alert 3's
// stand-alone expansion) numbers some enumerations differently (values inserted in the middle:
// KindOf, ObjectStatus, the sound slots...) and lays out some "Xml" asset types differently
// (AttributeModifier, SpecialPowerTemplate, ObjectFilter...). The code that reads them asks for the
// current game's tables: SageEnums.h (enumeration names, switched by selectGame) and SageLayout.h
// (field offsets). See the project notes on reading Uprising's data.
//
// Command & Conquer 3 (Tiberium Wars) and Kane's Wrath (manifest version 5) compile every asset
// type as a plain structure, GameObject and the weapons included: those are read by field name
// through the game's compiled layout (structLayout, Common/SageXmlView.h). Tiberian Twilight
// (version 7) has Red Alert 3's Tokenized types and its own layouts for the others.
//
// The game is set once, when its .skudef is known (SageAssetManager::load, stream_test), with
// selectGame (SageEnums.h). It is Red Alert 3 until then, so nothing changes for Red Alert 3.
//
// Only the standard library is used (tools/sage/stream_test.cpp links it too).
// ---------------------------------------------------------------------------

#pragma once

#include "Common/LogicSwitch.h"
#include <string>

namespace Sage
{

/// the order of the columns of the tables in SageEnums.h and SageLayout.h
enum class Game : unsigned
{
	RedAlert3 = 0,
	Uprising = 1,
	TiberiumWars = 2,		///< Command & Conquer 3
	KanesWrath = 3,
	TiberianTwilight = 4,	///< Command & Conquer 4
};
const unsigned GameCount = 5;

namespace detail
{
inline Game currentGame = Game::RedAlert3;
/// the second game of a dual load (-ra3game with -raugame: Uprising, with -cc4game: Tiberian Twilight); Red Alert 3: none
inline Game dualGame = Game::RedAlert3;
}

inline Game currentGame()
{
	return detail::currentGame;
}

/// the second game loaded beside Red Alert 3 (Game::RedAlert3: none). Its assets are TheRauAssetManager's, its engine
/// names carry its tag (nameTag: "RAU_", "CC4_"; both tags have three letters)
inline void setDualGame(Game g)
{
	detail::dualGame = g;
}
inline Game dualGame()
{
	return detail::dualGame;
}
inline bool isDualMode()
{
	return detail::dualGame != Game::RedAlert3;
}
/// Uprising beside Red Alert 3 (its factions can be played)
inline bool isDualRauMode()
{
	return detail::dualGame == Game::Uprising;
}
/// Tiberian Twilight beside Red Alert 3 (its objects only: no factions, no maps)
inline bool isDualCC4Mode()
{
	return detail::dualGame == Game::TiberianTwilight;
}
/// whether the second game's data is being read
inline bool inDualGame()
{
	return isDualMode() && detail::currentGame == detail::dualGame;
}

inline bool isRedAlert3Family(Game g)
{
	return g == Game::RedAlert3 || g == Game::Uprising;
}
inline bool isRedAlert3Family()
{
	return isRedAlert3Family(currentGame());
}
inline bool sage2Game(Game)
{
	return true;
}
inline bool sage2Game()
{
	return true;
}
inline bool sage2PathsOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_CC3_SAGE2_PATHS_OLD");
	return !(old != nullptr && old[0] == '1');
}
inline bool cc3Sage2()
{
	return (currentGame() == Game::TiberiumWars || currentGame() == Game::KanesWrath) && sage2PathsOn();
}
inline bool cc3CampaignMissionsOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_CC3_CAMPAIGN_MISSIONS_OLD");
	return currentGame() == Game::TiberiumWars && cc3Sage2() && !(old != nullptr && old[0] == '1');
}
inline bool kwCampaignMissionsOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_KW_CAMPAIGN_MISSIONS_OLD");
	return currentGame() == Game::KanesWrath && cc3Sage2() && !(old != nullptr && old[0] == '1');
}
inline bool tiberiumCampaignMissionsOn()
{
	return cc3CampaignMissionsOn() || kwCampaignMissionsOn();
}
inline bool kwMetaGameCoreOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_KW_METAGAME_CORE_OLD");
	return currentGame() == Game::KanesWrath && cc3Sage2() && !(old != nullptr && old[0] == '1');
}
inline bool kwMetaGameWorldOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_KW_METAGAME_WORLD_OLD");
	return kwMetaGameCoreOn() && !(old != nullptr && old[0] == '1');
}
inline bool kwMetaGameOpsOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_KW_METAGAME_OPS_OLD");
	return kwMetaGameCoreOn() && !(old != nullptr && old[0] == '1');
}
inline bool kwMetaGameBattleOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_KW_METAGAME_BATTLE_OLD");
	return kwMetaGameCoreOn() && !(old != nullptr && old[0] == '1');
}
inline bool kwMetaGameAIScriptOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_KW_METAGAME_AI_SCRIPT_OLD");
	return kwMetaGameCoreOn() && !(old != nullptr && old[0] == '1');
}
inline bool kwMetaGameUIOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_KW_METAGAME_UI_OLD");
	return kwMetaGameCoreOn() && !(old != nullptr && old[0] == '1');
}
inline bool cc3HordeMoveAnimOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_CC3_HORDE_MOVE_ANIM_OLD");
	return cc3Sage2() && !(old != nullptr && old[0] == '1');
}
inline bool cc3AutoDepositOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_CC3_AUTODEPOSIT_OLD");
	return cc3Sage2() && !(old != nullptr && old[0] == '1');
}
inline bool cc3UnitAbilityGateOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_CC3_UNIT_ABILITY_GATE_OLD");
	return cc3Sage2() && !(old != nullptr && old[0] == '1');
}
inline bool cc3ExitContainerUIOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_CC3_EXIT_CONTAINER_UI_OLD");
	return cc3Sage2() && !(old != nullptr && old[0] == '1');
}
// Every game read here is a SAGE 2.0 game: Red Alert 3's rules, stores and modules, 15 logic frames a second.
//   Red Alert 3, Uprising: CAF9D0, read by the static initializer BB3090.
//   Command & Conquer 3 1.9: B7E748, read by A1CA14; its locomotors have the same fields at the same offsets and turn 2 pi /
//     ceil(15 x TurnTimeSeconds) a frame (5CA815, 46BD8F, the constructor 5E2AEA; Red Alert 3's 6FAA90).
//   Kane's Wrath 1.2: B72ADC, read at the 88 places paired with Command & Conquer 3's of B7E748, written nowhere; the same
//     turning, height and arrival (5F569C, 472FBB, 60E544, 5F5971, 5ABF4A), every module type of Command & Conquer 3's.
//   Tiberian Twilight: E31168, read by CB1A80; all of Red Alert 3's 350 module types among its 434 (registered by 846F80, Red
//     Alert 3's 7E2000-7EC000).

inline bool isUprisingData(Game g)
{
	return g == Game::Uprising;
}
inline bool isUprisingData()
{
	return currentGame() == Game::Uprising;
}

inline unsigned gameIndex()
{
	return static_cast<unsigned>(detail::currentGame);
}

inline const char *gameName(Game g)
{
	switch (g)
	{
	case Game::Uprising: return "Uprising";
	case Game::TiberiumWars: return "Command & Conquer 3";
	case Game::KanesWrath: return "Kane's Wrath";
	case Game::TiberianTwilight: return "Tiberian Twilight";
	default: return "Red Alert 3";
	}
}

/// whether the game compiles every asset type as a plain structure (manifest version 5: no Tokenized types)
inline bool structuredGame(Game g)
{
	return g == Game::TiberiumWars || g == Game::KanesWrath;
}
/// Command & Conquer 3 or Kane's Wrath: the CC3* classes and Command & Conquer 3's own rules (the same two as structuredGame)
inline bool tiberiumGame()
{
	return structuredGame(currentGame());
}
/// the game's string table in its archives: Command & Conquer 3's and Kane's Wrath's cnc3.csf (Kane's Wrath kept
/// the name), the others' data\gamestrings.csf
inline const char *stringFileName(Game g)
{
	return g == Game::TiberiumWars || g == Game::KanesWrath ? "cnc3.csf" : "data\\gamestrings.csf";
}

// (0.5) The engine names of a game's definitions. Red Alert 3's and Uprising's are as they were: objects (units,
// buildings, projectiles, map objects) by their own name; RA3_<name> weapons, armors, locomotors, upgrades, special
// powers and sciences; RA3FX_ FXLists, RA3OCL_ object creation lists, RA3CS_ / RA3CB_ command sets and buttons. The
// other games' carry their tag instead: CC3_GDIPredator, CC3_GDIPredatorTankCannon, CC3FX_..., KW_..., CC4_... The data
// (maps, scenarios, the games' own references) names them as the game does: objectName gives the engine's name.
// Not prefixed yet: audio events, particle systems, attribute modifiers, models and textures, factions (one game's data
// at a time cannot clash; several games at once is the extra project, E1-E3).

/// "RA3" (Red Alert 3 and pure Uprising), "RAU" (Uprising in dual RA3+RAU mode), "CC3", "KW", "CC4"
inline const char *nameTag(Game g)
{
	switch (g)
	{
	case Game::Uprising: return isDualRauMode() ? "RAU" : "RA3";
	case Game::TiberiumWars: return "CC3";
	case Game::KanesWrath: return "KW";
	case Game::TiberianTwilight: return "CC4";
	default: return "RA3";
	}
}
inline const char *nameTag()
{
	return nameTag(currentGame());
}
/// the prefix of the weapons, armors, locomotors, upgrades, special powers and sciences: "RA3_", "RAU_", "CC3_"...
inline std::string definitionPrefix()
{
	return std::string(nameTag()) + "_";
}
/// whether the current game's objects carry the prefix (all but Red Alert 3's and pure Uprising's)
inline bool prefixedObjects()
{
	return (!isRedAlert3Family()) || inDualGame();
}
/// the tag of the second game's names (of a dual load), "RAU" or "CC4"
inline const char *dualTag()
{
	return nameTag(detail::dualGame);
}
/// whether the name starts with the second game's tag
inline bool hasDualTag(const char *name)
{
	if (!isDualMode() || !name)
		return false;
	const char *tag = dualTag();
	return (name[0] | 0x20) == (tag[0] | 0x20) && (name[1] | 0x20) == (tag[1] | 0x20) && (name[2] | 0x20) == (tag[2] | 0x20);
}
/// whether an engine definition or template name belongs to the second game of a dual load
inline bool isDualEngineName(const char *name)
{
	if (!hasDualTag(name))
		return false;
	if (name[3] == '_' || name[3] == ':')
		return true;
	if ((name[3] | 0x20) == 'c' && ((name[4] | 0x20) == 'b' || (name[4] | 0x20) == 's') && name[5] == '_')
		return true;
	if ((name[3] | 0x20) == 'f' && (name[4] | 0x20) == 'x' && name[5] == '_')
		return true;
	if ((name[3] | 0x20) == 'o' && (name[4] | 0x20) == 'c' && (name[5] | 0x20) == 'l' && name[6] == '_')
		return true;
	return false;
}
inline bool isDualRauSide(const char *side)
{
	return isDualRauMode() && side &&
	       (side[0] | 0x20) == 'r' && (side[1] | 0x20) == 'a' && (side[2] | 0x20) == 'u' && side[3] != 0;
}
inline const char *baseSideName(const char *side)
{
	return isDualRauSide(side) ? side + 3 : (side ? side : "");
}
inline std::string modifierName(const std::string &raw)
{
	if (raw.empty() || raw == "-")
		return raw;
	return inDualGame() ? (std::string(dualTag()) + ":" + raw) : raw;
}
inline std::string modifierName(const char *raw)
{
	return modifierName(std::string(raw ? raw : ""));
}
inline std::string drawGameObjectTag(const std::string &raw)
{
	return inDualGame() ? (std::string(dualTag()) + ":" + raw) : raw;
}
/// whether a draw module's GameObject (drawGameObjectTag) is the second game's: "RAU:<name>", "CC4:<name>"
inline bool isDualDrawTag(const char *tag)
{
	return hasDualTag(tag) && tag[3] == ':';
}
/// the GameObject's name in it
inline const char *drawObjectName(const char *tag)
{
	return isDualDrawTag(tag) ? tag + 4 : (tag ? tag : "");
}
inline const char *stripDefinitionPrefix(const char *engineName)
{
	if (!engineName)
		return "";
	if (hasDualTag(engineName) && engineName[3] == '_')
		return engineName + 4;
	const std::string p = definitionPrefix();
	size_t i = 0;
	for (; i < p.size() && engineName[i]; ++i)
		if ((engineName[i] | 0x20) != (p[i] | 0x20))
			break;
	return i == p.size() ? engineName + p.size() : engineName;
}
inline const char *stripAnyDefinitionPrefix(const char *engineName)
{
	if (!engineName)
		return "";
	if (!sage2PathsOn())
		return stripDefinitionPrefix(engineName);
	static const char *const kPrefixes[] = { "ra3_", "rau_", "cc3_", "kw_", "cc4_" };
	for (const char *p : kPrefixes)
	{
		size_t i = 0;
		for (; p[i] && engineName[i]; ++i)
			if ((engineName[i] | 0x20) != (p[i] | 0x20))
				break;
		if (!p[i])
			return engineName + i;
	}
	return stripDefinitionPrefix(engineName);
}
/// the engine's name of one of the current game's objects
inline std::string objectName(const char *dataName)
{
	return prefixedObjects() ? definitionPrefix() + dataName : std::string(dataName);
}
inline std::string objectName(const std::string &dataName)
{
	return objectName(dataName.c_str());
}
/// the game's own name of an object the engine names (the prefix taken off; a name without it as it is)
inline std::string dataObjectName(const char *engineName)
{
	if (!engineName)
		return std::string();
	if (hasDualTag(engineName) && engineName[3] == '_')
		return std::string(engineName + 4);
	if (prefixedObjects())
	{
		const std::string p = definitionPrefix();
		size_t i = 0;
		for (; i < p.size() && engineName[i]; ++i)
			if ((engineName[i] | 0x20) != (p[i] | 0x20))   // (letters in any case; the prefix is letters, digits and _)
				break;
		if (i == p.size())
			return std::string(engineName + p.size());
	}
	return std::string(engineName);
}

} // namespace Sage
