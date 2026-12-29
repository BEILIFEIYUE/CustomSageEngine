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
// RA3InitiateRepairDie.h -- Red Alert 3 1.12 InitiateRepairDie (0x7E12A0 ctor,
// 0x73CC60 onDie, 0x798A10 update, 0x6F2E90 xfer; CC3 1.9 0x67082B ctor,
// 0x6012AC onDie, 0x634454 update, 0x5D977F xfer, 0x5E9BF5 disabledMask).
// ---------------------------------------------------------------------------

#pragma once

#include "Common/DisabledTypes.h"
#include "Common/ModelState.h"
#include "GameLogic/Module/DieModule.h"
#include "GameLogic/Module/RA3DieModule.h"
#include "GameLogic/Module/UpdateModule.h"

class DamageInfo;
class SageFXList;
class Thing;

//-------------------------------------------------------------------------------------------------
class RA3InitiateRepairDieModuleData : public UpdateModuleData
{
public:
	Bool m_hasDieMux = FALSE;
	RA3DieMuxData m_dieMuxData;
	Real m_delayTimeSeconds = 0.0f;
	const SageFXList *m_masterDeadDieFX = nullptr;
	Bool m_repairInstant = FALSE;
	ModelConditionFlagType m_instantRepairModelCondition = MODELCONDITION_INVALID;
	Real m_instantRepairAnimDurationSeconds = 0.0f;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3InitiateRepairDie : public UpdateModule, public DieModuleInterface
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3InitiateRepairDie, "RA3InitiateRepairDie")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3InitiateRepairDie, RA3InitiateRepairDieModuleData)

public:
	RA3InitiateRepairDie(Thing *thing, const ModuleData *moduleData);
	// virtual destructor prototype provided by memory pool declaration

	static Int getInterfaceMask() { return UpdateModule::getInterfaceMask() | MODULEINTERFACE_DIE; }

	virtual DieModuleInterface *getDie() override { return this; }
	virtual void onDie(const DamageInfo *damageInfo) override;
	virtual UpdateSleepTime update() override;
	virtual DisabledMaskType getDisabledTypesToProcess() const override;

protected:
	UnsignedInt m_repairFrame = 0;       ///< +44
	UnsignedInt m_dieFrame = 0;          ///< +48
	Bool m_masterDeadDestroyed = FALSE;  ///< +52
};
