/*
**	CustomSageEngine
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

// FILE: RA3ModuleCast.h ///////////////////////////////////////////////////////////////////////////
// Desc:   dynamic_cast of an object's modules, asked of the runtime once for each kind of module: whoever looks through all the modules of an
//         object for one of a kind asks many thousand times a frame (ours; the answers are dynamic_cast's)
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#include "GameLogic/Module/BehaviorModule.h"

#include <cstddef>
#include <cstring>

/// the module as a TO, or none. The table by which it is called says its kind and which part of it this is, so also how far the TO is from it
template <class TO>
TO *ra3ModuleAs( BehaviorModule *module )
{
	struct Known { const void *kind; std::ptrdiff_t away; bool is; };
	enum { KNOWN = 256 };
	static thread_local Known s_known[KNOWN] = {};
	if (module == nullptr)
		return nullptr;
	const void *kind;
	std::memcpy( &kind, static_cast<const void *>( module ), sizeof( kind ) );
	Known &k = s_known[(reinterpret_cast<std::size_t>( kind ) >> 3) % KNOWN];
	if (k.kind != kind)
	{
		TO *as = dynamic_cast<TO *>( module );
		k.kind = kind;
		k.is = as != nullptr;
		k.away = as != nullptr ? reinterpret_cast<char *>( as ) - reinterpret_cast<char *>( module ) : 0;
		return as;
	}
	return k.is ? reinterpret_cast<TO *>( reinterpret_cast<char *>( module ) + k.away ) : nullptr;
}
