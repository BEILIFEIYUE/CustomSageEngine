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
// SageGame.h -- which SAGE game's data is loaded (OpenCNC).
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
}

inline Game currentGame()
{
	return detail::currentGame;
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
/// the game's string table in its archives: Command & Conquer 3's and Kane's Wrath's cnc3.csf (Kane's Wrath kept
/// the name), the others' data\gamestrings.csf
inline const char *stringFileName(Game g)
{
	return g == Game::TiberiumWars || g == Game::KanesWrath ? "cnc3.csf" : "data\\gamestrings.csf";
}

} // namespace Sage
