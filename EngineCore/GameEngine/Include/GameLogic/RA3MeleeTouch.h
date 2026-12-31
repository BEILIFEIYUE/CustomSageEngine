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

// RA3MeleeTouch.h -- a unit with a MeleeWeapon that comes to stand beside an enemy (Red Alert 3 1.12: 4EDE70, 79E5C0; E1)

#pragma once

#include "Lib/BaseType.h"

class Object;

namespace RA3MeleeTouch
{
	/// (78E670 -> 4EDE70) its cells have changed. Not in a game's first three frames
	void noteMoved( Object *obj );
	/// (4F81F0) at the end of a segment: those noted, in their order, look whom they touch; then none is noted
	void lookAll();
	/// (4F81F0) a segment begins: what was noted since the last one's end is forgotten
	void forget();
}
