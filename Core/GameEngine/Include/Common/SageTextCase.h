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

// SageTextCase.h -- names in lower or upper case (ASCII), for the readers of the SAGE games' data, which compare them so

#pragma once

#include <cctype>
#include <string>

namespace Sage
{

inline std::string lowerCase(std::string s)
{
	for (char &c : s)
		c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
	return s;
}
inline std::string lowerCase(const char *s)		///< nullptr: ""
{
	return lowerCase(std::string(s ? s : ""));
}
inline std::string upperCase(std::string s)
{
	for (char &c : s)
		c = static_cast<char>(toupper(static_cast<unsigned char>(c)));
	return s;
}

} // namespace Sage
