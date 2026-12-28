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

// CC3StreakDraw.cpp -- Command & Conquer 3 1.9 W3DStreakDraw (0x785F68, 0x78609C)

#include <windows.h>
#include "Common/INI.h"
#include "Common/SageAssetManager.h"
#include "Common/SageAssetStream.h"
#include "Common/SageTokenized.h"
#include "Common/Xfer.h"
#include "W3DDevice/GameClient/Module/CC3StreakDraw.h"

void CC3StreakDrawModuleData::initFromSageDraw(const AsciiString &gameObject, Int drawModule, const AsciiString &model,
	const AsciiString &turretBone, const AsciiString &turretPitchBone,
	const Int *weaponSlotIds, const Int *weaponOrderings, Int weaponSlotCount)
{
	RA3ModelDrawModuleData::initFromSageDraw(gameObject, drawModule, model,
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
				m_length = dm.getFloat("Length", 50.0f);
				m_width = dm.getFloat("Width", 0.5f);
				m_numSegments = (UnsignedInt)dm.getInt("NumSegments", 5);
				m_additive = dm.getBool("Additive", true) ? TRUE : FALSE;
				const Sage::TokenObject col = dm.object("Color");
				if (col.valid())
				{
					m_color.red = col.has("R") ? col.getFloat("R", 1.0f) : col.getFloat("r", 1.0f);
					m_color.green = col.has("G") ? col.getFloat("G", 1.0f) : col.getFloat("g", 1.0f);
					m_color.blue = col.has("B") ? col.getFloat("B", 1.0f) : col.getFloat("b", 1.0f);
				}
			}
		}
	}
}

void CC3StreakDrawModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	RA3ModelDrawModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "Length", INI::parseReal, nullptr, offsetof(CC3StreakDrawModuleData, m_length) },
		{ "Width", INI::parseReal, nullptr, offsetof(CC3StreakDrawModuleData, m_width) },
		{ "NumSegments", INI::parseUnsignedInt, nullptr, offsetof(CC3StreakDrawModuleData, m_numSegments) },
		{ "Additive", INI::parseBool, nullptr, offsetof(CC3StreakDrawModuleData, m_additive) },
		{ "Texture", INI::parseAsciiString, nullptr, offsetof(CC3StreakDrawModuleData, m_texture) },
		{ "WeatherTexture", INI::parseAsciiString, nullptr, offsetof(CC3StreakDrawModuleData, m_weatherTexture) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

CC3StreakDraw::CC3StreakDraw(Thing *thing, const ModuleData *moduleData)
	: DrawModule(thing, moduleData)
{
}

CC3StreakDraw::~CC3StreakDraw()
{
}

void CC3StreakDraw::doDrawModule(const Matrix3D * /*transformMtx*/)
{
}

void CC3StreakDraw::crc(Xfer *xfer)
{
	DrawModule::crc(xfer);
}

void CC3StreakDraw::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	DrawModule::xfer(xfer);
}

void CC3StreakDraw::loadPostProcess()
{
	DrawModule::loadPostProcess();
}
