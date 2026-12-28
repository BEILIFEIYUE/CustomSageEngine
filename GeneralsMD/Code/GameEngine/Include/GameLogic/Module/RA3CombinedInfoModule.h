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
// RA3CombinedInfoModule.h -- Red Alert 3 1.12 CombinedInfoModule (0x7E1D80 create,
// 0x6D6CE0 onCreate, 0x6D6D10 getDockTransform; CC3 1.9 0x5D35E0 ctor,
// 0x5C28E7 onCreate, 0x5C2915 getDockTransform).
// ---------------------------------------------------------------------------

#pragma once

#include "Common/AsciiString.h"
#include "Common/INI.h"
#include "GameLogic/Module/CreateModule.h"
#include "WWMath/matrix3d.h"

class Object;
class Thing;

//-------------------------------------------------------------------------------------------------
class RA3CombinedInfoModuleData : public CreateModuleData
{
public:
	AsciiString m_dockingBone;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3CombinedInfoModule : public CreateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3CombinedInfoModule, "RA3CombinedInfoModule")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3CombinedInfoModule, RA3CombinedInfoModuleData)

public:
	enum { MAX_DOCKING_BONES = 8 };

	RA3CombinedInfoModule(Thing *thing, const ModuleData *moduleData);
	// virtual destructor prototype provided by memory pool declaration

	static Bool combinedInfoOn();
	static RA3CombinedInfoModule *of(const Object *obj);

	virtual void onCreate() override;

	/// 0x5C2915 (CC3 E2) / 0x6D6D10 (RA3 E2): compute world position and transform for docking slot.
	Bool getDockTransform(UnsignedInt slotIndex, Coord3D *outWorldPos, Matrix3D *outWorldMtx);
	Int getDockBoneCount();

protected:
	void refreshPristineBones();

	Coord3D m_bonePositions[MAX_DOCKING_BONES];
	Matrix3D m_boneTransforms[MAX_DOCKING_BONES];
	Int m_boneCount = 0;
	Bool m_bonesQueried = FALSE;
};
