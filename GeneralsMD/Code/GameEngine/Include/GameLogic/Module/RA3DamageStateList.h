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
// RA3DamageStateList.h -- Red Alert 3 1.12 DamageStateList (0x7E1E80 create,
// 0x734D40 -> 0x734BB0 onDamage/onHealing; CC3 1.9 0x671B48 create,
// 0x5FC6C0 -> 0x5FC5D6 onDamage/onHealing).
// ---------------------------------------------------------------------------

#pragma once

#include <vector>

#include "Common/AsciiString.h"
#include "Common/INI.h"
#include "Common/ModelState.h"
#include "GameLogic/Module/CreateModule.h"
#include "GameLogic/Module/DamageModule.h"

class DamageInfo;
class Thing;

//-------------------------------------------------------------------------------------------------
class RA3DamageStateListModuleData : public DamageModuleData
{
public:
	struct Entry
	{
		Real minHealth = 0.0f;
		Real maxHealth = 1.0f;
		std::vector<AsciiString> objectStatuses;
		ModelConditionFlags modelConditions;
	};

	std::vector<Entry> m_entries;

	static void buildFieldParse(MultiIniFieldParse &p);
	static void parseDataEntry(INI *ini, void *instance, void *store, const void *userData);
};

//-------------------------------------------------------------------------------------------------
class RA3DamageStateList : public DamageModule,
                           public CreateModuleInterface
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3DamageStateList, "RA3DamageStateList")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3DamageStateList, RA3DamageStateListModuleData)

public:
	RA3DamageStateList(Thing *thing, const ModuleData *moduleData);
	// virtual destructor prototype provided by memory pool declaration

	static Bool damageStateListOn();

	static Int getInterfaceMask() { return DamageModule::getInterfaceMask() | (MODULEINTERFACE_CREATE); }
	virtual CreateModuleInterface *getCreate() override { return this; }

	// CreateModuleInterface
	virtual void onCreate() override {}
	virtual void onBuildComplete() override;
	virtual Bool shouldDoOnBuildComplete() const override { return m_needToRunOnBuildComplete; }

	virtual void onDamage(DamageInfo *damageInfo) override;
	virtual void onHealing(DamageInfo *damageInfo) override;
	virtual void onBodyDamageStateChange(const DamageInfo *damageInfo, BodyDamageType oldState, BodyDamageType newState) override {}

protected:
	void applyDamageStates();
	Bool m_needToRunOnBuildComplete = TRUE;
};
