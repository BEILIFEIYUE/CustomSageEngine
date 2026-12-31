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

// SageCC3Modules.h -- which engine modules the objects of Command & Conquer 3 get. They have modules of
// their own (CC3*, each in its own file), made from Red Alert 3's where the two games' modules have the same parameters.
// The importer writes Red Alert 3's class with its parameters; the module made is the CC3 one (CC3Modules::engineClass).

#pragma once

#include <string>

#include "Common/SageGame.h"

namespace CC3Modules
{

/// the class to make for one the importer names: the game's own when it has one, else the same
const char *engineClass(const char *className);

/// the same for imported INI text (the modules' lines)
std::string engineIni(const std::string &text);

}
