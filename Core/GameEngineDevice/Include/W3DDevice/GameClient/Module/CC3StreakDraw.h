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
// CC3StreakDraw.h -- Command & Conquer 3 1.9 W3DStreakDraw (0x785F68, 0x78609C)
// CC3-only draw module for W3DStreakDraw.xsd.
// ---------------------------------------------------------------------------

#pragma once

#include "Common/DrawModule.h"
#include "W3DDevice/GameClient/Module/RA3ModelDraw.h"

class CC3StreakDrawModuleData : public RA3ModelDrawModuleData
{
public:
	Real m_length = 50.0f;
	Real m_width = 0.5f;
	UnsignedInt m_numSegments = 5;
	RGBColor m_color = { 1.0f, 1.0f, 1.0f };
	Bool m_additive = TRUE;
	AsciiString m_texture;
	AsciiString m_weatherTexture;

	CC3StreakDrawModuleData() = default;
	virtual void initFromSageDraw(const AsciiString &gameObject, Int drawModule, const AsciiString &model,
		const AsciiString &turretBone, const AsciiString &turretPitchBone,
		const Int *weaponSlotIds, const Int *weaponOrderings, Int weaponSlotCount) override;
	static void buildFieldParse(MultiIniFieldParse &p);
};

class CC3StreakDraw : public DrawModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(CC3StreakDraw, "CC3StreakDraw")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(CC3StreakDraw, CC3StreakDrawModuleData)

public:
	CC3StreakDraw(Thing *thing, const ModuleData *moduleData);

	virtual void doDrawModule(const Matrix3D *transformMtx) override;
	virtual void setShadowsEnabled(Bool /*enable*/) override {}
	virtual void releaseShadows() override {}
	virtual void allocateShadows() override {}
	virtual void setFullyObscuredByShroud(Bool fullyObscured) override { m_obscured = fullyObscured; }
	virtual void reactToTransformChange(const Matrix3D * /*oldMtx*/, const Coord3D * /*oldPos*/, Real /*oldAngle*/) override {}
	virtual void reactToGeometryChange() override {}

private:
	Bool m_obscured = FALSE;
};
