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

// CC3TankDraw.cpp -- Command & Conquer 3 1.9 W3DTankDraw (0x007A622D, 0x0078A59F)

#include <windows.h>
#include <algorithm>
#include <cstdio>

#include "W3DDevice/GameClient/Module/CC3ModelDraw.h"
#include "W3DDevice/GameClient/Module/CC3TankDraw.h"

#include "Common/SageAssetManager.h"
#include "Common/SageGame.h"
#include "Common/SageTokenized.h"
#include "W3DDevice/GameClient/RA3/RA3Particles.h"

namespace
{

std::string trimQuotes(std::string s)
{
	while (!s.empty() && (s.front() == '"' || s.front() == ' '))
		s.erase(s.begin());
	while (!s.empty() && (s.back() == '"' || s.back() == ' '))
		s.pop_back();
	return s;
}

std::string boneNameOrHash(const Sage::TokenObject &o, const char *field)
{
	const std::string s = trimQuotes(o.getString(field));
	if (!s.empty())
		return s;
	if (const uint32_t id = o.getId(field))
	{
		char buf[16];
		snprintf(buf, sizeof(buf), "#%08x", id);
		return buf;
	}
	return std::string();
}

} // namespace

CC3TankDraw::CC3TankDraw(Thing *thing, const ModuleData *moduleData)
	: RA3TankDraw(thing, moduleData)
{
}

CC3TankDraw::~CC3TankDraw()
{
}

Real CC3TankDraw::queryObjectSpeedPerFrame(const Object *obj, const Drawable *draw) const
{
	return CC3ModelDraw::cc3ObjectSpeedPerFrame(obj, draw);
}

Bool CC3TankDraw::queryObjectMovingBackwards(const Object *obj) const
{
	return CC3ModelDraw::cc3ObjectMovingBackwards(obj);
}

Bool CC3TankDraw::leavesCorneringTrackMarks(const Drawable *draw, const Object *obj, Real maxSpeed) const
{
	return CC3ModelDraw::cc3LeavesCorneringTrackMarks(draw, obj, maxSpeed);
}

const RA3ModelDraw::ExtraDrawConfig *CC3TankDraw::getExtraDrawConfig() const
{
	if (!m_extraResolved)
	{
		m_extraResolved = TRUE;
		Sage::ScopedGame sg(TheSageAssetManager ? TheSageAssetManager->game() : Sage::currentGame());
		const Sage::TokenObject d = CC3ModelDraw::findDrawModuleToken(static_cast<const RA3ModelDrawModuleData *>(getModuleData()));
		if (d.valid())
		{
			// CC3 1.9 IDA 0x0078A59F: TreadDebrisLeft / TreadDebrisRight FXParticleSystemTemplate emitters
			if (const Sage::Asset *la = CC3ModelDraw::findReferencedAsset(d, "TreadDebrisLeft", "FXParticleSystemTemplate"))
				m_extra.leftDebrisSys = RA3Particles::findTemplate(la->instanceId);
			if (const Sage::Asset *ra = CC3ModelDraw::findReferencedAsset(d, "TreadDebrisRight", "FXParticleSystemTemplate"))
				m_extra.rightDebrisSys = RA3Particles::findTemplate(ra->instanceId);

			// CC3 1.9 IDA 0x007A622D & 0x0077D1AB: LeftTread / RightTread sub-mesh pairs + TreadAnimationRate UV scroll
			std::vector<std::string> lefts, rights;
			for (uint32_t off : d.valueList("LeftTread"))
			{
				const std::string v = trimQuotes(d.stringAt(off));
				if (!v.empty())
					lefts.push_back(v);
			}
			for (uint32_t off : d.valueList("RightTread"))
			{
				const std::string v = trimQuotes(d.stringAt(off));
				if (!v.empty())
					rights.push_back(v);
			}
			const float rate = d.getFloat("TreadAnimationRate", 0.0f);
			const size_t nTreads = std::max(lefts.size(), rights.size());
			if (rate > 0.0f && nTreads > 0)
			{
				for (size_t ti = 0; ti < nTreads; ++ti)
				{
					ExtraTreadSpec te;
					if (ti < lefts.size())
						te.leftTrack = lefts[ti];
					if (ti < rights.size())
						te.rightTrack = rights[ti];
					te.speedMult = rate;
					te.pivotSpeedFrac = d.getFloat("TreadPivotSpeedFraction", 0.6f);
					te.driveSpeedFrac = d.getFloat("TreadDriveSpeedFraction", 0.3f);
					m_extra.treads.push_back(te);
				}
			}

			// CC3 ArticulationBone BoneName + ArticulationHelperBoneName
			for (const Sage::TokenObject &ab : d.list("ArticulationBone"))
			{
				std::string bone = boneNameOrHash(ab, "ArticulationBoneName");
				if (bone.empty())
					bone = boneNameOrHash(ab, "BoneName");
				const std::string helper = boneNameOrHash(ab, "ArticulationHelperBoneName");
				if (!bone.empty() && !helper.empty())
					m_extra.extraArticulationBones.push_back(std::make_pair(bone, helper));
			}
		}
	}
	return &m_extra;
}
