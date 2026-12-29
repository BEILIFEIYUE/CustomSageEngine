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
// CC3TankDraw.h -- Command & Conquer 3 1.9 W3DTankDraw (0x007A622D, 0x0077D1AB,
// 0x0078A59F, 0x0078F535), derived from RA3TankDraw.
// ---------------------------------------------------------------------------

#pragma once

#include "W3DDevice/GameClient/Module/RA3TankDraw.h"

class CC3TankDraw : public RA3TankDraw
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(CC3TankDraw, "CC3TankDraw")
	MAKE_CC3_MODULE_MACRO(CC3TankDraw)

public:
	CC3TankDraw(Thing *thing, const ModuleData *moduleData);

protected:
	virtual Real queryObjectSpeedPerFrame(const Object *obj, const Drawable *draw) const override;
	virtual Bool queryObjectMovingBackwards(const Object *obj) const override;
	virtual Bool leavesCorneringTrackMarks(const Drawable *draw, const Object *obj, Real maxSpeed) const override;
	virtual const ExtraDrawConfig *getExtraDrawConfig() const override;

private:
	mutable Bool m_extraResolved = FALSE;
	mutable ExtraDrawConfig m_extra;
};
