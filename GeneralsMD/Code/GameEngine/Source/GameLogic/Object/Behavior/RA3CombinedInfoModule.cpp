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
// RA3CombinedInfoModule.cpp -- Red Alert 3 1.12 CombinedInfoModule (0x7E1D80,
// 0x6D6CE0, 0x6D6D10; CC3 1.9 0x5D35E0, 0x5C28E7, 0x5C2915).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "Common/LogicSwitch.h"
#include "Common/NameKeyGenerator.h"
#include "Common/SageGame.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameLogic/Module/RA3CombinedInfoModule.h"
#include "GameLogic/Object.h"

//-------------------------------------------------------------------------------------------------
void RA3CombinedInfoModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	CreateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "DockingBone", INI::parseAsciiString, nullptr, offsetof(RA3CombinedInfoModuleData, m_dockingBone) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3CombinedInfoModule::RA3CombinedInfoModule(Thing *thing, const ModuleData *moduleData)
	: CreateModule(thing, moduleData)
{
	for (Int i = 0; i < MAX_DOCKING_BONES; ++i)
	{
		m_bonePositions[i].zero();
		m_boneTransforms[i].Make_Identity();
	}
}

//-------------------------------------------------------------------------------------------------
RA3CombinedInfoModule::~RA3CombinedInfoModule()
{
}

//-------------------------------------------------------------------------------------------------
Bool RA3CombinedInfoModule::combinedInfoOn()
{
	if (Sage::tiberiumGame())
	{
		const char *old = GGC_LOGIC_ENV("GGC_CC3_COMBINED_INFO_OLD");
		return !(old != nullptr && old[0] == '1');
	}
	if (Sage::isRedAlert3Family())
	{
		const char *old = GGC_LOGIC_ENV("GGC_RA3_COMBINED_INFO_OLD");
		return !(old != nullptr && old[0] == '1');
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
RA3CombinedInfoModule *RA3CombinedInfoModule::of(const Object *obj)
{
	if (obj == nullptr || !combinedInfoOn())
		return nullptr;
	static const NameKeyType ra3Key = NAMEKEY("RA3CombinedInfoModule");
	static const NameKeyType cc3Key = NAMEKEY("CC3CombinedInfoModule");
	for (BehaviorModule **m = obj->getBehaviorModules(); m != nullptr && *m != nullptr; ++m)
	{
		const NameKeyType k = (*m)->getModuleNameKey();
		if (k == ra3Key || k == cc3Key)
			return static_cast<RA3CombinedInfoModule *>(*m);
	}
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
/// 0x5C28E7 (CC3 E2) / 0x6D6CE0 (RA3 E2): query up to 8 pristine bones matching DockingBone prefix (1-based).
void RA3CombinedInfoModule::refreshPristineBones()
{
	const Object *obj = getObject();
	const Drawable *draw = obj ? obj->getDrawable() : nullptr;
	if (draw == nullptr)
		return;
	m_bonesQueried = TRUE;
	const AsciiString &prefix = getRA3CombinedInfoModuleData()->m_dockingBone;
	if (prefix.isEmpty())
	{
		m_boneCount = 0;
		return;
	}
	m_boneCount = draw->getPristineBonePositions(prefix.str(), 1, m_bonePositions, m_boneTransforms, MAX_DOCKING_BONES);
	if (m_boneCount < 0)
		m_boneCount = 0;
}

//-------------------------------------------------------------------------------------------------
void RA3CombinedInfoModule::onCreate()
{
	if (combinedInfoOn())
		refreshPristineBones();
}

//-------------------------------------------------------------------------------------------------
Int RA3CombinedInfoModule::getDockBoneCount()
{
	if (!m_bonesQueried)
		refreshPristineBones();
	return m_boneCount;
}

//-------------------------------------------------------------------------------------------------
/// 0x5C2915 (CC3 E2) / 0x6D6D10 (RA3 E2): convert bone slot position & transform to parent world space.
Bool RA3CombinedInfoModule::getDockTransform(UnsignedInt slotIndex, Coord3D *outWorldPos, Matrix3D *outWorldMtx)
{
	if (!combinedInfoOn())
		return FALSE;
	const Object *obj = getObject();
	if (obj == nullptr)
		return FALSE;
	if (!m_bonesQueried)
		refreshPristineBones();
	if (slotIndex >= (UnsignedInt)m_boneCount)
		return FALSE;
	obj->convertBonePosToWorldPos(&m_bonePositions[slotIndex], &m_boneTransforms[slotIndex], outWorldPos, outWorldMtx);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3CombinedInfoModule::crc(Xfer *xfer)
{
	CreateModule::crc(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3CombinedInfoModule::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	CreateModule::xfer(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3CombinedInfoModule::loadPostProcess()
{
	CreateModule::loadPostProcess();
	m_bonesQueried = FALSE;
}
