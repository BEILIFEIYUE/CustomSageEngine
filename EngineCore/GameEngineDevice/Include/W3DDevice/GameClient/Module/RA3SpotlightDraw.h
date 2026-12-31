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
// RA3SpotlightDraw.h -- Red Alert 3 1.12 W3DSpotlightDraw (0xA85F20) /
// SAGE 2.0 base module for W3DSpotlightDraw.xsd (inherits RA3ScriptedModelDraw).
// ---------------------------------------------------------------------------

#pragma once

#include "W3DDevice/GameClient/Module/RA3ScriptedModelDraw.h"

class RA3SpotlightDrawModuleData : public RA3ScriptedModelDrawModuleData
{
public:
	Real m_refreshTimeSeconds = 2.5f;
	Real m_sweepTimeSeconds = 2.5f;

	RA3SpotlightDrawModuleData() = default;
	virtual void initFromSageDraw(const AsciiString &gameObject, Int drawModule, const AsciiString &model,
		const AsciiString &turretBone, const AsciiString &turretPitchBone,
		const Int *weaponSlotIds, const Int *weaponOrderings, Int weaponSlotCount) override;
	static void buildFieldParse(MultiIniFieldParse &p);
};

class RA3SpotlightDraw : public RA3ScriptedModelDraw
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3SpotlightDraw, "RA3SpotlightDraw")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3SpotlightDraw, RA3SpotlightDrawModuleData)

public:
	RA3SpotlightDraw(Thing *thing, const ModuleData *moduleData);
};
