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

// RA3SpotlightDraw.cpp -- Red Alert 3 1.12 (0xA85F20) / CC3 1.9 (0x7A39BA, 0x794CF4)
// W3DSpotlightDraw.

#include <windows.h>
#include "Common/INI.h"
#include "Common/SageAssetManager.h"
#include "Common/SageAssetStream.h"
#include "Common/SageTokenized.h"
#include "Common/Xfer.h"
#include "W3DDevice/GameClient/Module/RA3SpotlightDraw.h"

void RA3SpotlightDrawModuleData::initFromSageDraw(const AsciiString &gameObject, Int drawModule, const AsciiString &model,
	const AsciiString &turretBone, const AsciiString &turretPitchBone,
	const Int *weaponSlotIds, const Int *weaponOrderings, Int weaponSlotCount)
{
	RA3ScriptedModelDrawModuleData::initFromSageDraw(gameObject, drawModule, model,
		turretBone, turretPitchBone, weaponSlotIds, weaponOrderings, weaponSlotCount);

	SageAssetManager *mgr = (TheRauAssetManager != nullptr && Sage::isDualDrawTag(gameObject.str())) ? TheRauAssetManager : TheSageAssetManager;
	if (mgr != nullptr && gameObject.isNotEmpty() && drawModule >= 0)
	{
		const char *p = Sage::drawObjectName(gameObject.str());
		const uint32_t gid = p[0] == '#' ? (uint32_t)strtoul(p + 1, nullptr, 16) : Sage::instanceHash(p);
		if (const Sage::Asset *go = mgr->find(Sage::hash("GameObject"), gid))
		{
			Sage::ScopedGame sg(mgr->game());
			const std::vector<Sage::TokenObject> dlist = Sage::TokenObject::root(*go).list("Draws");
			if (drawModule < (Int)dlist.size())
			{
				const Sage::TokenObject &dm = dlist[(size_t)drawModule];
				m_refreshTimeSeconds = dm.getFloat("RefreshTime", 2.5f);
				m_sweepTimeSeconds = dm.getFloat("SweepTime", 2.5f);
			}
		}
	}
}

void RA3SpotlightDrawModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	RA3ScriptedModelDrawModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "RefreshTime", INI::parseReal, nullptr, offsetof(RA3SpotlightDrawModuleData, m_refreshTimeSeconds) },
		{ "SweepTime", INI::parseReal, nullptr, offsetof(RA3SpotlightDrawModuleData, m_sweepTimeSeconds) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

RA3SpotlightDraw::RA3SpotlightDraw(Thing *thing, const ModuleData *moduleData)
	: RA3ScriptedModelDraw(thing, moduleData)
{
}

RA3SpotlightDraw::~RA3SpotlightDraw()
{
}

void RA3SpotlightDraw::crc(Xfer *xfer)
{
	RA3ScriptedModelDraw::crc(xfer);
}

void RA3SpotlightDraw::xfer(Xfer *xfer)
{
	RA3ScriptedModelDraw::xfer(xfer);
}

void RA3SpotlightDraw::loadPostProcess()
{
	RA3ScriptedModelDraw::loadPostProcess();
}
