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

// FILE: RA3NameIndex.h ///////////////////////////////////////////////////////////////////////////
// Desc:   finds a name in one of the tables of SageEnums.h without going through all of it: the first entry of that name, as going through it finds
//         (ours alone; read only once it is made)
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#include "Common/SageEnums.h"

#include <cstring>
#include <vector>

class RA3NameIndex
{
public:
	/// anyCase: capitals or not
	RA3NameIndex( const Sage::EnumName *table, bool anyCase ) : m_anyCase( anyCase )
	{
		size_t count = 0;
		for (const Sage::EnumName *e = table; e->name; ++e)
			++count;
		size_t size = 64;
		while (size < 2 * count)
			size *= 2;
		m_places.assign( size, nullptr );
		for (const Sage::EnumName *e = table; e->name; ++e)
		{
			size_t at = hashOf( e->name ) & (size - 1);
			while (m_places[at] != nullptr)
				at = (at + 1) & (size - 1);
			m_places[at] = e;
		}
	}

	const Sage::EnumName *find( const char *name ) const
	{
		for (size_t at = hashOf( name ) & (m_places.size() - 1); m_places[at] != nullptr; at = (at + 1) & (m_places.size() - 1))
			if (same( m_places[at]->name, name ))
				return m_places[at];
		return nullptr;
	}

private:
	static unsigned char lower( char c ) { return c >= 'A' && c <= 'Z' ? (unsigned char)(c + 32) : (unsigned char)c; }

	size_t hashOf( const char *name ) const
	{
		size_t h = 2166136261u;
		for (; *name; ++name)
			h = (h ^ (m_anyCase ? lower( *name ) : (unsigned char)*name)) * 16777619u;
		return h ^ (h >> 15);
	}

	bool same( const char *a, const char *b ) const
	{
		if (!m_anyCase)
			return std::strcmp( a, b ) == 0;
		for (; *a && lower( *a ) == lower( *b ); ++a, ++b) { }
		return lower( *a ) == lower( *b );
	}

	std::vector<const Sage::EnumName *> m_places;
	bool m_anyCase;
};
