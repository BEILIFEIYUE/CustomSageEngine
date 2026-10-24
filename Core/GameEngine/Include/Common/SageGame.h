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
};
const unsigned GameCount = 2;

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
	return g == Game::Uprising ? "Uprising" : "Red Alert 3";
}

} // namespace Sage
