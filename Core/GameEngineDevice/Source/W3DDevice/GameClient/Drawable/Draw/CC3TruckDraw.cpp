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

// CC3TruckDraw.cpp -- Command & Conquer 3 1.9 W3DTruckDraw (0x007A6516, 0x0078A7F1)

#include <windows.h>

#include "W3DDevice/GameClient/Module/CC3ModelDraw.h"
#include "W3DDevice/GameClient/Module/CC3TruckDraw.h"

#include "Common/SageAssetManager.h"
#include "Common/SageGame.h"
#include "Common/SageTokenized.h"
#include "W3DDevice/GameClient/RA3/RA3Particles.h"

CC3TruckDraw::CC3TruckDraw(Thing *thing, const ModuleData *moduleData)
	: RA3TruckDraw(thing, moduleData)
{
}

CC3TruckDraw::~CC3TruckDraw()
{
}

Real CC3TruckDraw::queryObjectSpeedPerFrame(const Object *obj, const Drawable *draw) const
{
	return CC3ModelDraw::cc3ObjectSpeedPerFrame(obj, draw);
}

Bool CC3TruckDraw::queryObjectMovingBackwards(const Object *obj) const
{
	return CC3ModelDraw::cc3ObjectMovingBackwards(obj);
}

Bool CC3TruckDraw::leavesCorneringTrackMarks(const Drawable *draw, const Object *obj, Real maxSpeed) const
{
	return CC3ModelDraw::cc3LeavesCorneringTrackMarks(draw, obj, maxSpeed);
}

const RA3ModelDraw::ExtraDrawConfig *CC3TruckDraw::getExtraDrawConfig() const
{
	if (!m_extraResolved)
	{
		m_extraResolved = TRUE;
		Sage::ScopedGame sg(TheSageAssetManager ? TheSageAssetManager->game() : Sage::currentGame());
		const Sage::TokenObject d = CC3ModelDraw::findDrawModuleToken(static_cast<const RA3ModelDrawModuleData *>(getModuleData()));
		if (d.valid())
		{
			// CC3 1.9 IDA 0x0078A7F1 / 0x0078A987 (E1 + E2): W3DTruckDraw Dust / DirtSpray emitters
			const Sage::Asset *dustA = CC3ModelDraw::findReferencedAsset(d, "Dust", "FXParticleSystemTemplate");
			if (!dustA)
				dustA = CC3ModelDraw::findReferencedAsset(d, "DirtSpray", "FXParticleSystemTemplate");
			if (const RA3Particles::Template *dustSys = dustA ? RA3Particles::findTemplate(dustA->instanceId) : nullptr)
			{
				m_extra.leftDebrisSys = dustSys;
				m_extra.rightDebrisSys = dustSys;
			}
		}
	}
	return &m_extra;
}
