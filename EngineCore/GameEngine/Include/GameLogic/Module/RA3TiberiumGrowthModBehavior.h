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
// RA3TiberiumGrowthModBehavior.h -- Red Alert 3 1.12 TiberiumGrowthModBehavior
// (0x7E05C0 create, 0x72ECB0 onBuildComplete, 0x72EB50 findField, 0x72ED10 onDie/onDelete,
// 0x6E6380 xfer; CC3 1.9 0x66F011 create, 0x5F89E8 onBuildComplete, 0x5F88EF findField,
// 0x5F8898 applyMod, 0x5F88C7 clearMod, 0x5F8A35 onDie/onDelete, 0x5D1437 xfer).
// ---------------------------------------------------------------------------

#pragma once

#include "Common/INI.h"
#include "GameLogic/Module/BehaviorModule.h"
#include "GameLogic/Module/CreateModule.h"
#include "GameLogic/Module/RA3DieModule.h"

class DamageInfo;
class Thing;

//-------------------------------------------------------------------------------------------------
class RA3TiberiumGrowthModBehaviorModuleData : public BehaviorModuleData
{
public:
	RA3DieMuxData m_dieMuxData;
	Real m_greenTiberiumMultiplier = 1.0f;
	Real m_blueTiberiumMultiplier = 1.0f;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3TiberiumGrowthModBehavior : public BehaviorModule,
                                     public CreateModuleInterface,
                                     public DieModuleInterface
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3TiberiumGrowthModBehavior, "RA3TiberiumGrowthModBehavior")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3TiberiumGrowthModBehavior, RA3TiberiumGrowthModBehaviorModuleData)

public:
	RA3TiberiumGrowthModBehavior(Thing *thing, const ModuleData *moduleData);
	// virtual destructor prototype provided by memory pool declaration

	static Bool tiberiumGrowthModOn();

	static Int getInterfaceMask() { return (MODULEINTERFACE_CREATE) | (MODULEINTERFACE_DIE); }
	virtual CreateModuleInterface *getCreate() override { return this; }
	virtual DieModuleInterface *getDie() override { return this; }

	// Module lifecycle
	virtual void onObjectCreated() override;
	virtual void onDelete() override;

	// CreateModuleInterface
	virtual void onCreate() override {}
	virtual void onBuildComplete() override;
	virtual Bool shouldDoOnBuildComplete() const override { return m_needToRunOnBuildComplete; }

	// DieModuleInterface
	virtual void onDie(const DamageInfo *damageInfo) override;

	ObjectID getAttachedFieldID() const { return m_fieldID; }

protected:
	const RA3TiberiumGrowthModBehaviorModuleData *getGrowthModData() const { return getRA3TiberiumGrowthModBehaviorModuleData(); }
	virtual void attachToNearestField();
	virtual void detachFromField();

	ObjectID m_fieldID = INVALID_ID;
	Bool m_needToRunOnBuildComplete = TRUE;
};
