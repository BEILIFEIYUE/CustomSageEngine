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
// CC3RebuildHoleBehavior.h -- Command & Conquer 3 1.9 RebuildHoleBehavior
// (0x66ED65 / 0x5D02A9 ctor, 0x5F7B34 dtor, 0x5F7B93 newWorkerRespawnProcess,
// 0x65B8F2 update, 0x5F7C19 startRebuildProcess, 0x5F7CFA onDie, 0x5F7D56 xfer).
// Standalone CC3 module (not present in Red Alert 3 XSD).
// ---------------------------------------------------------------------------

#pragma once

#include "Common/AsciiString.h"
#include "Common/DisabledTypes.h"
#include "GameLogic/Module/DieModule.h"
#include "GameLogic/Module/RebuildHoleBehavior.h"
#include "GameLogic/Module/UpdateModule.h"

class DamageInfo;
class Object;
class Thing;
class ThingTemplate;

//-------------------------------------------------------------------------------------------------
class CC3RebuildHoleBehaviorModuleData : public UpdateModuleData
{
public:
	Real m_workerRespawnDelaySeconds = 0.0f;
	Real m_holeHealthRegenPercentPerSecond = 0.0f;
	AsciiString m_workerTemplateName;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class CC3RebuildHoleBehavior : public UpdateModule,
                               public DieModuleInterface,
                               public RebuildHoleBehaviorInterface
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(CC3RebuildHoleBehavior, "CC3RebuildHoleBehavior")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(CC3RebuildHoleBehavior, CC3RebuildHoleBehaviorModuleData)

public:
	CC3RebuildHoleBehavior(Thing *thing, const ModuleData *moduleData);
	// virtual destructor prototype provided by memory pool declaration

	static CC3RebuildHoleBehavior *of(const Object *obj);

	static Int getInterfaceMask() { return UpdateModule::getInterfaceMask() | MODULEINTERFACE_DIE; }

	virtual RebuildHoleBehaviorInterface *getRebuildHoleBehaviorInterface() override { return this; }
	virtual DieModuleInterface *getDie() override { return this; }
	virtual DisabledMaskType getDisabledTypesToProcess() const override { return DISABLEDMASK_ALL; }

	virtual UpdateSleepTime update() override;
	virtual void onDie(const DamageInfo *damageInfo) override;

	virtual void startRebuildProcess(const ThingTemplate *rebuild, ObjectID spawnerID) override;
	virtual ObjectID getSpawnerID() override { return m_spawnerObjectID; }
	virtual ObjectID getReconstructedBuildingID() override { return m_reconstructingID; }
	virtual const ThingTemplate *getRebuildTemplate() const override { return m_rebuildTemplate; }

	void setSpawnerPurchasePrice(Real price) { m_spawnerPurchasePrice = price; }
	void setTransferBombs(Bool transfer) { m_transferBombs = transfer; }

private:
	void newWorkerRespawnProcess(Object *existingWorker);

	ObjectID m_workerID = INVALID_ID;              ///< +48
	ObjectID m_reconstructingID = INVALID_ID;      ///< +52
	ObjectID m_spawnerObjectID = INVALID_ID;       ///< +56
	UnsignedInt m_workerRespawnFrame = 0;          ///< +60
	const ThingTemplate *m_workerTemplate = nullptr;  ///< +64
	const ThingTemplate *m_rebuildTemplate = nullptr; ///< +68
	Real m_spawnerPurchasePrice = 0.0f;            ///< +72
	Bool m_transferBombs = TRUE;                   ///< +76
};
