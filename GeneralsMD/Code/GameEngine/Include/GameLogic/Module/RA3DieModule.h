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
// RA3DieModule.h -- Red Alert 3 DieMuxData and abstract RA3DieModule base
// (completely decoupled from Zero Hour DieMuxData / DieModuleData).
// ---------------------------------------------------------------------------

#pragma once

#include "Common/Module.h"
#include "Common/ObjectStatusTypes.h"
#include "GameLogic/Damage.h"
#include "GameLogic/Module/BehaviorModule.h"
#include "GameLogic/Module/DieModule.h"

#include <vector>

//-------------------------------------------------------------------------------------------------
class RA3DieMuxData
{
public:
	DeathTypeFlags m_deathTypes;
	VeterancyLevelFlags m_veterancyLevels;
	ObjectStatusMaskType m_exemptStatus;
	ObjectStatusMaskType m_requiredStatus;
	std::vector<AsciiString> m_ra3ExemptStatus;
	std::vector<AsciiString> m_ra3RequiredStatus;
	std::vector<AsciiString> m_ra3UpgradeRequired;
	std::vector<AsciiString> m_ra3UpgradeForbidden;

	RA3DieMuxData();
	static const FieldParse *getFieldParse();

	Bool isDieApplicable(const Object *obj, const DamageInfo *damageInfo) const;
};

//-------------------------------------------------------------------------------------------------
class RA3DieModuleData : public BehaviorModuleData
{
public:
	RA3DieMuxData m_dieMuxData;

	static void buildFieldParse(MultiIniFieldParse &p)
	{
		BehaviorModuleData::buildFieldParse(p);
		p.add(RA3DieMuxData::getFieldParse(), offsetof(RA3DieModuleData, m_dieMuxData));
	}

	Bool isDieApplicable(const Object *obj, const DamageInfo *damageInfo) const
	{
		return m_dieMuxData.isDieApplicable(obj, damageInfo);
	}
};

//-------------------------------------------------------------------------------------------------
class RA3DieModule : public BehaviorModule, public DieModuleInterface
{
	MEMORY_POOL_GLUE_ABC(RA3DieModule)
	MAKE_STANDARD_MODULE_MACRO_ABC(RA3DieModule)
	MAKE_STANDARD_MODULE_DATA_MACRO_ABC(RA3DieModule, RA3DieModuleData)

public:
	RA3DieModule(Thing *thing, const ModuleData *moduleData) : BehaviorModule(thing, moduleData) {}

	static Int getInterfaceMask() { return MODULEINTERFACE_DIE; }

	virtual DieModuleInterface *getDie() override { return this; }

protected:
	Bool isDieApplicable(const DamageInfo *damageInfo) const
	{
		return getRA3DieModuleData()->isDieApplicable(getObject(), damageInfo);
	}
};
inline RA3DieModule::~RA3DieModule() {}
