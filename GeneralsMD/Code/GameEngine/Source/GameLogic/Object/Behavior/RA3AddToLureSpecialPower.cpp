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

#include "GameLogic/Module/RA3AddToLureSpecialPower.h"
#include "GameLogic/Module/RA3LureObjectsUpdate.h"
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
#include "GameLogic/Module/RA3AddToLiftSpecialPower.h"
#include "GameLogic/Module/RA3StoreObjectsSpecialPower.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Module/ToppleUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3OCL/RA3ObjectCreationList.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3Orders.h"
#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/TerrainLogic.h"
#include <algorithm>
#include <cmath>
#include "WWMath/DetMath.h"

namespace
{
void parseWeaponFilter(INI *ini, void *, void *store, const void *)
{
	static_cast<WeaponObjectFilter *>(store)->parse(ini);
}
} // namespace

// =================================================================================================
// 4. RA3AddToLureSpecialPower (AddObjectsToLureUpdateSpecialPower, RAU 0x007FA760)
// =================================================================================================
void RA3AddToLureSpecialPowerModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	RA3SpecialPowerModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "LureObjectLinkID", INI::parseInt, nullptr, offsetof(RA3AddToLureSpecialPowerModuleData, m_lureLinkId) },
		{ "Radius", INI::parseReal, nullptr, offsetof(RA3AddToLureSpecialPowerModuleData, m_radius) },
		{ "Filter", parseWeaponFilter, nullptr, offsetof(RA3AddToLureSpecialPowerModuleData, m_filter) },
		{ "OCL", RA3ObjectCreationListStore::parseRA3ObjectCreationList, nullptr, offsetof(RA3AddToLureSpecialPowerModuleData, m_ocl) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

RA3AddToLureSpecialPower::RA3AddToLureSpecialPower(Thing *thing, const ModuleData *moduleData)
	: RA3SpecialPowerModule(thing, moduleData)
{
}

RA3AddToLureSpecialPower::~RA3AddToLureSpecialPower() {}

void RA3AddToLureSpecialPower::executeAt(const Coord3D &center, Object *explicitTarget)
{
	const RA3AddToLureSpecialPowerModuleData *d = getRA3AddToLureSpecialPowerModuleData();
	Object *caster = getObject();
	if (!caster || caster->isEffectivelyDead())
		return;
	if (d->m_ocl)
		RA3ObjectCreationList::create(d->m_ocl, caster, &center, &center, INVALID_ANGLE);

	RA3LureObjectsUpdate *lureMod = RA3LureObjectsUpdate::ofLink(caster, d->m_lureLinkId);
	if (!lureMod)
		return;

	if (explicitTarget && d->m_radius <= 0.0f)
	{
		if (!d->m_filter.isSet() || d->m_filter.matches(explicitTarget, caster))
			lureMod->addLuredVictim(explicitTarget);
		return;
	}

	PartitionFilterAlive filterAlive;
	PartitionFilter *filters[] = { &filterAlive, nullptr };
	ObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(&center, std::max(1.0f, d->m_radius), FROM_CENTER_2D, filters);
	MemoryPoolObjectHolder hold(iter);
	for (Object *u = iter->first(); u; u = iter->next())
	{
		if (u == caster || u->isEffectivelyDead())
			continue;
		if (d->m_filter.isSet() && !d->m_filter.matches(u, caster))
			continue;
		lureMod->addLuredVictim(u);
	}
}

/// (7FA760 -> 6E9DF0, 7FA460)
void RA3AddToLureSpecialPower::take(Object *obj)
{
	if (RA3LureObjectsUpdate *lure = RA3LureObjectsUpdate::ofLink(getObject(), getRA3AddToLureSpecialPowerModuleData()->m_lureLinkId))
		lure->addLuredVictim(obj);
}

void RA3AddToLureSpecialPower::giveUp()
{
	RA3StoreObjectsSpecialPower::readyAgain(getObject(), this);
}

void RA3AddToLureSpecialPower::doSpecialPower(UnsignedInt commandOptions)
{
	if (RA3AddToLiftSpecialPower::ownSteps())
	{
		RA3SpecialPowerModule::doSpecialPower(commandOptions);		// (nobody is taken)
		return;
	}
	if (getObject()->isDisabled())
		return;
	RA3SpecialPowerModule::doSpecialPower(commandOptions);
	executeAt(*getObject()->getPosition(), nullptr);
}

/// (7C5990) that one, not looked at
void RA3AddToLureSpecialPower::doSpecialPowerAtObject(Object *obj, UnsignedInt commandOptions)
{
	if (RA3AddToLiftSpecialPower::ownSteps())
	{
		if (obj == nullptr)
			return;
		RA3SpecialPowerModule::doSpecialPowerAtObject(obj, commandOptions);
		take(obj);
		return;
	}
	if (getObject()->isDisabled())
		return;
	RA3SpecialPowerModule::doSpecialPowerAtObject(obj, commandOptions);
	executeAt(obj ? *obj->getPosition() : *getObject()->getPosition(), obj);
}

/// (7C5A20, 769C20)
void RA3AddToLureSpecialPower::doSpecialPowerAtLocation(const Coord3D *loc, Real angle, UnsignedInt commandOptions)
{
	if (RA3AddToLiftSpecialPower::ownSteps())
	{
		if (loc == nullptr)
			return;
		const Coord3D at = *loc;
		RA3SpecialPowerModule::doSpecialPowerAtLocation(&at, angle, commandOptions);
		for (Object *o : RA3StoreObjectsSpecialPower::takenRound(getObject(), getSpecialPowerTemplate(), at, getRA3AddToLureSpecialPowerModuleData()->m_radius))
			take(o);
		return;
	}
	if (getObject()->isDisabled())
		return;
	RA3SpecialPowerModule::doSpecialPowerAtLocation(loc, angle, commandOptions);
	executeAt(loc ? *loc : *getObject()->getPosition(), nullptr);
}

void RA3AddToLureSpecialPower::crc(Xfer *xfer) { RA3SpecialPowerModule::crc(xfer); }
void RA3AddToLureSpecialPower::xfer(Xfer *xfer)
{
	XferVersion v = 1;
	xfer->xferVersion(&v, 1);
	RA3SpecialPowerModule::xfer(xfer);
}
void RA3AddToLureSpecialPower::loadPostProcess() { RA3SpecialPowerModule::loadPostProcess(); }

