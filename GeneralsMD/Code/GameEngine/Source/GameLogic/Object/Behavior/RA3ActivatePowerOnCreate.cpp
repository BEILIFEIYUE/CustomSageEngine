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

#include "PreRTS.h"

#include "GameLogic/Module/RA3ActivatePowerOnCreate.h"
#include "Common/Energy.h"
#include "Common/GameAudio.h"
#include "Common/GlobalData.h"
#include "Common/INI.h"
#include "Common/LogicSwitch.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/RandomValue.h"
#include "Common/Team.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/SageAttributeModifierPool.h"
#include "GameLogic/Module/RA3LiftObjectUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Module/ToppleUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/Module/RA3SpecialPowerModule.h"
#include "GameLogic/RA3SpecialPowerTemplate.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3Orders.h"
#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/TerrainLogic.h"
#include <algorithm>
#include <cmath>
#include "WWMath/DetMath.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"

// =================================================================================================
// 15. RA3ActivatePowerOnCreate (ActivateSpecialPowerOnCreate, RAU 0x007200D0)
// =================================================================================================
void RA3ActivatePowerOnCreateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	CreateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "SpecialPowerTemplate", RA3SpecialPowerStore::parseRA3SpecialPowerTemplateINI, nullptr, offsetof(RA3ActivatePowerOnCreateModuleData, m_specialPowerTemplate) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

RA3ActivatePowerOnCreate::RA3ActivatePowerOnCreate(Thing *thing, const ModuleData *moduleData)
	: CreateModule(thing, moduleData)
{
}

RA3ActivatePowerOnCreate::~RA3ActivatePowerOnCreate() {}

void RA3ActivatePowerOnCreate::onBuildComplete()
{
	if (!shouldDoOnBuildComplete())
		return;
	CreateModule::onBuildComplete();
	const RA3SpecialPowerTemplate *sp = getRA3ActivatePowerOnCreateModuleData()->m_specialPowerTemplate;
	Object *obj = getObject();
	if (sp && obj)
	{
		if (RA3SpecialPowerModule *spm = RA3ObjectExtension::specialPowerModule(obj, sp))
			spm->doSpecialPower(0);
	}
}

void RA3ActivatePowerOnCreate::crc(Xfer *xfer) { CreateModule::crc(xfer); }
void RA3ActivatePowerOnCreate::xfer(Xfer *xfer)
{
	XferVersion v = 1;
	xfer->xferVersion(&v, 1);
	CreateModule::xfer(xfer);
}
void RA3ActivatePowerOnCreate::loadPostProcess() { CreateModule::loadPostProcess(); }
