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
// CC3SpotlightDraw.h -- Command & Conquer 3 1.9 W3DSpotlightDraw
// (0x7A39BA, 0x794CF4), derived from RA3SpotlightDraw.
// ---------------------------------------------------------------------------

#pragma once

#include "W3DDevice/GameClient/Module/RA3SpotlightDraw.h"

class CC3SpotlightDraw : public RA3SpotlightDraw
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(CC3SpotlightDraw, "CC3SpotlightDraw")
	MAKE_CC3_MODULE_MACRO(CC3SpotlightDraw)

public:
	CC3SpotlightDraw(Thing *thing, const ModuleData *moduleData);
};
