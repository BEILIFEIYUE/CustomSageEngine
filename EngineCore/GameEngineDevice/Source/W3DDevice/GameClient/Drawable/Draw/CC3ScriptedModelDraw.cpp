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

// CC3ScriptedModelDraw.cpp -- Command & Conquer 3 1.9 W3DScriptedModelDraw

#include <windows.h>

#include "W3DDevice/GameClient/Module/CC3ModelDraw.h"
#include "W3DDevice/GameClient/Module/CC3ScriptedModelDraw.h"

CC3ScriptedModelDraw::CC3ScriptedModelDraw(Thing *thing, const ModuleData *moduleData)
	: RA3ScriptedModelDraw(thing, moduleData)
{
}

CC3ScriptedModelDraw::~CC3ScriptedModelDraw()
{
}

Real CC3ScriptedModelDraw::queryObjectSpeedPerFrame(const Object *obj, const Drawable *draw) const
{
	return CC3ModelDraw::cc3ObjectSpeedPerFrame(obj, draw);
}

Bool CC3ScriptedModelDraw::queryObjectMovingBackwards(const Object *obj) const
{
	return CC3ModelDraw::cc3ObjectMovingBackwards(obj);
}

Bool CC3ScriptedModelDraw::leavesCorneringTrackMarks(const Drawable *draw, const Object *obj, Real maxSpeed) const
{
	return CC3ModelDraw::cc3LeavesCorneringTrackMarks(draw, obj, maxSpeed);
}
