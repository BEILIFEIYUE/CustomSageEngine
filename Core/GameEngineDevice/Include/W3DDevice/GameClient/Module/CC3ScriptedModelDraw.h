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
// CC3ScriptedModelDraw.h -- Command & Conquer 3 1.9 W3DScriptedModelDraw,
// derived from RA3ScriptedModelDraw.
// ---------------------------------------------------------------------------

#pragma once

#include "W3DDevice/GameClient/Module/RA3ScriptedModelDraw.h"

class CC3ScriptedModelDraw : public RA3ScriptedModelDraw
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(CC3ScriptedModelDraw, "CC3ScriptedModelDraw")
	MAKE_CC3_MODULE_MACRO(CC3ScriptedModelDraw)

public:
	CC3ScriptedModelDraw(Thing *thing, const ModuleData *moduleData);

protected:
	virtual Real queryObjectSpeedPerFrame(const Object *obj, const Drawable *draw) const override;
	virtual Bool queryObjectMovingBackwards(const Object *obj) const override;
	virtual Bool leavesCorneringTrackMarks(const Drawable *draw, const Object *obj, Real maxSpeed) const override;
};
