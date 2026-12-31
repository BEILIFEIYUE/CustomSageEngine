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
// CC3ModelDraw.h -- Command & Conquer 3 1.9 W3DModelDraw / distance-scaled
// movement animations & cornering track marks (0x005CAE2E, 0x0078F535),
// derived from RA3ModelDraw.
// ---------------------------------------------------------------------------

#pragma once

#include "W3DDevice/GameClient/Module/RA3ModelDraw.h"

namespace Sage { class TokenObject; struct Asset; }

class CC3ModelDraw : public RA3ModelDraw
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(CC3ModelDraw, "CC3ModelDraw")
	MAKE_CC3_MODULE_MACRO(CC3ModelDraw)

public:
	CC3ModelDraw(Thing *thing, const ModuleData *moduleData);

	static Real cc3ObjectSpeedPerFrame(const Object *obj, const Drawable *draw);
	static Bool cc3ObjectMovingBackwards(const Object *obj);
	static Bool cc3LeavesCorneringTrackMarks(const Drawable *draw, const Object *obj, Real maxSpeed);
	static Sage::TokenObject findDrawModuleToken(const RA3ModelDrawModuleData *md);
	static const Sage::Asset *findReferencedAsset(const Sage::TokenObject &tok, const char *field, const char *typeName);

protected:
	virtual Real queryObjectSpeedPerFrame(const Object *obj, const Drawable *draw) const override;
	virtual Bool queryObjectMovingBackwards(const Object *obj) const override;
	virtual Bool leavesCorneringTrackMarks(const Drawable *draw, const Object *obj, Real maxSpeed) const override;
};
