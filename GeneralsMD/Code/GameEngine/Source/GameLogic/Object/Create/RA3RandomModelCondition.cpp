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

// RA3RandomModelCondition.cpp -- Red Alert 3 1.12 (0x704A20) / CC3 1.9 (0x67173D, 0x5E3840)
// RandomModelConditionBehavior.

#include "PreRTS.h"

#include "Common/INI.h"
#include "Common/RandomValue.h"
#include "Common/Xfer.h"
#include "GameLogic/Module/RA3RandomModelCondition.h"
#include "GameLogic/Object.h"

//-------------------------------------------------------------------------------------------------
void RA3RandomModelConditionModuleData::parseConditionsEntry(INI *ini, void * /*instance*/, void *store, const void * /*userData*/)
{
	std::vector<ModelConditionFlags> *vec = static_cast<std::vector<ModelConditionFlags> *>(store);
	ModelConditionFlags flags;
	ModelConditionFlags::parseFromINI(ini, nullptr, &flags, nullptr);
	vec->push_back(flags);
}

//-------------------------------------------------------------------------------------------------
void RA3RandomModelConditionModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	CreateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "Conditions", RA3RandomModelConditionModuleData::parseConditionsEntry, nullptr, offsetof(RA3RandomModelConditionModuleData, m_conditionSets) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3RandomModelCondition::RA3RandomModelCondition(Thing *thing, const ModuleData *moduleData)
	: CreateModule(thing, moduleData)
{
}

//-------------------------------------------------------------------------------------------------
RA3RandomModelCondition::~RA3RandomModelCondition()
{
}

//-------------------------------------------------------------------------------------------------
void RA3RandomModelCondition::onCreate()
{
	// Retail CC3 0xA8632C slot [0] is nullsub; condition is chosen on build complete (slot [2] 0x5E3840).
}

//-------------------------------------------------------------------------------------------------
// CC3 1.9 0x5E3840 / RA3 1.12 0x704A20: pick one entry from Conditions uniformly via GameLogicRandomValue.
void RA3RandomModelCondition::onBuildComplete()
{
	if (!shouldDoOnBuildComplete())
		return;
	CreateModule::onBuildComplete();

	Object *obj = getObject();
	if (obj == nullptr)
		return;

	const std::vector<ModelConditionFlags> &sets = getRA3RandomModelConditionModuleData()->m_conditionSets;
	if (sets.empty())
		return;

	const Int idx = GameLogicRandomValue(0, (Int)sets.size() - 1);
	if (idx >= 0 && (size_t)idx < sets.size())
		obj->setModelConditionFlags(sets[(size_t)idx]);
}

//-------------------------------------------------------------------------------------------------
void RA3RandomModelCondition::crc(Xfer *xfer)
{
	CreateModule::crc(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3RandomModelCondition::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	CreateModule::xfer(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3RandomModelCondition::loadPostProcess()
{
	CreateModule::loadPostProcess();
}
