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
// RA3TiberiumGrowthModBehavior.cpp -- Red Alert 3 1.12 TiberiumGrowthModBehavior
// (0x7E05C0 create, 0x72ECB0 onBuildComplete, 0x72ED10 onDie/onDelete, 0x6E6380 xfer).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "Common/LogicSwitch.h"
#include "Common/SageGame.h"
#include "Common/Xfer.h"
#include "GameLogic/Module/RA3TiberiumGrowthModBehavior.h"
#include "GameLogic/Object.h"

//-------------------------------------------------------------------------------------------------
void RA3TiberiumGrowthModBehaviorModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	BehaviorModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "GreenTiberiumMultiplier", INI::parseReal, nullptr, offsetof(RA3TiberiumGrowthModBehaviorModuleData, m_greenTiberiumMultiplier) },
		{ "BlueTiberiumMultiplier", INI::parseReal, nullptr, offsetof(RA3TiberiumGrowthModBehaviorModuleData, m_blueTiberiumMultiplier) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
	p.add(RA3DieMuxData::getFieldParse(), offsetof(RA3TiberiumGrowthModBehaviorModuleData, m_dieMuxData));
}

//-------------------------------------------------------------------------------------------------
RA3TiberiumGrowthModBehavior::RA3TiberiumGrowthModBehavior(Thing *thing, const ModuleData *moduleData)
	: BehaviorModule(thing, moduleData)
{
}

//-------------------------------------------------------------------------------------------------
RA3TiberiumGrowthModBehavior::~RA3TiberiumGrowthModBehavior()
{
}

//-------------------------------------------------------------------------------------------------
Bool RA3TiberiumGrowthModBehavior::tiberiumGrowthModOn()
{
	if (Sage::tiberiumGame())
	{
		const char *old = GGC_LOGIC_ENV("GGC_CC3_TIBERIUM_GROWTH_MOD_OLD");
		return !(old != nullptr && old[0] == '1');
	}
	if (Sage::isRedAlert3Family())
	{
		const char *old = GGC_LOGIC_ENV("GGC_RA3_TIBERIUM_GROWTH_MOD_OLD");
		return !(old != nullptr && old[0] == '1');
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
void RA3TiberiumGrowthModBehavior::onObjectCreated()
{
}

//-------------------------------------------------------------------------------------------------
/// 0x5F89E8 (CC3 E2) / 0x72ECB0 (RA3 E2)
void RA3TiberiumGrowthModBehavior::onBuildComplete()
{
	if (!m_needToRunOnBuildComplete)
		return;
	m_needToRunOnBuildComplete = FALSE;
	if (!tiberiumGrowthModOn())
		return;
	attachToNearestField();
}

//-------------------------------------------------------------------------------------------------
void RA3TiberiumGrowthModBehavior::attachToNearestField()
{
}

//-------------------------------------------------------------------------------------------------
void RA3TiberiumGrowthModBehavior::detachFromField()
{
	m_fieldID = INVALID_ID;
}

//-------------------------------------------------------------------------------------------------
/// 0x5F8A35 (CC3 E2) / 0x72ED10 (RA3 E2)
void RA3TiberiumGrowthModBehavior::onDie(const DamageInfo *damageInfo)
{
	if (!tiberiumGrowthModOn())
		return;
	if (getRA3TiberiumGrowthModBehaviorModuleData()->m_dieMuxData.isDieApplicable(getObject(), damageInfo))
		detachFromField();
}

//-------------------------------------------------------------------------------------------------
void RA3TiberiumGrowthModBehavior::onDelete()
{
	if (tiberiumGrowthModOn())
		detachFromField();
	BehaviorModule::onDelete();
}

//-------------------------------------------------------------------------------------------------
void RA3TiberiumGrowthModBehavior::crc(Xfer *xfer)
{
	BehaviorModule::crc(xfer);
}

//-------------------------------------------------------------------------------------------------
/// 0x5D1437 (CC3 E2) / 0x6E6380 (RA3 E2)
void RA3TiberiumGrowthModBehavior::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	BehaviorModule::xfer(xfer);

	xfer->xferObjectID(&m_fieldID);
	xfer->xferBool(&m_needToRunOnBuildComplete);
}

//-------------------------------------------------------------------------------------------------
void RA3TiberiumGrowthModBehavior::loadPostProcess()
{
	BehaviorModule::loadPostProcess();
}
