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

#include "GameLogic/Module/RA3AddToLiftSpecialPower.h"
#include "GameLogic/Module/RA3FlingStoredSpecialPower.h"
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
#include "GameLogic/Module/RA3StoreObjectsSpecialPower.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "Common/LogicSwitch.h"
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
// 1. RA3AddToLiftSpecialPower (AddObjectsToLiftUpdateSpecialPower, RAU 0x007D9010)
// =================================================================================================
void RA3AddToLiftSpecialPowerModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	RA3SpecialPowerModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "LiftObjectLinkID", INI::parseInt, nullptr, offsetof(RA3AddToLiftSpecialPowerModuleData, m_liftLinkId) },
		{ "StoreObjectsLinkID", INI::parseInt, nullptr, offsetof(RA3AddToLiftSpecialPowerModuleData, m_storeLinkId) },
		{ "Radius", INI::parseReal, nullptr, offsetof(RA3AddToLiftSpecialPowerModuleData, m_radius) },
		{ "Filter", parseWeaponFilter, nullptr, offsetof(RA3AddToLiftSpecialPowerModuleData, m_filter) },
		{ "OCL", RA3ObjectCreationListStore::parseRA3ObjectCreationList, nullptr, offsetof(RA3AddToLiftSpecialPowerModuleData, m_ocl) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

RA3AddToLiftSpecialPower::RA3AddToLiftSpecialPower(Thing *thing, const ModuleData *moduleData)
	: RA3SpecialPowerModule(thing, moduleData)
{
}

RA3AddToLiftSpecialPower::~RA3AddToLiftSpecialPower() {}

void RA3AddToLiftSpecialPower::executeAt(const Coord3D &center)
{
	const RA3AddToLiftSpecialPowerModuleData *d = getRA3AddToLiftSpecialPowerModuleData();
	Object *caster = getObject();
	if (!caster || caster->isEffectivelyDead())
		return;
	if (d->m_ocl)
		RA3ObjectCreationList::create(d->m_ocl, caster, &center, &center, INVALID_ANGLE);

	RA3LiftObjectUpdate *liftMod = RA3LiftObjectUpdate::ofLink(caster, d->m_liftLinkId);
	if (!liftMod)
		return;

	Int liftedCount = 0;
	PartitionFilterAlive filterAlive;
	PartitionFilter *filters[] = { &filterAlive, nullptr };
	ObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(&center, d->m_radius, FROM_CENTER_2D, filters);
	MemoryPoolObjectHolder hold(iter);
	for (Object *u = iter->first(); u; u = iter->next())
	{
		if (u == caster || u->isEffectivelyDead())
			continue;
		if (d->m_filter.isSet() && !d->m_filter.matches(u, caster))
			continue;
		if (std::find(m_stored.begin(), m_stored.end(), u->getID()) == m_stored.end())	// (0x7ABCE0: once)
			m_stored.push_back(u->getID());
		liftMod->addAreaLifted(u);
		++liftedCount;
	}

	// RAU 0x007F8880: unpause/ready paired FlingStoredObjectsSpecialPower on caster
	if (liftedCount > 0)
	{
		for (BehaviorModule **m = caster->getBehaviorModules(); m && *m; ++m)
		{
			if (RA3FlingStoredSpecialPower *fling = dynamic_cast<RA3FlingStoredSpecialPower *>(*m))
			{
				if (fling->getStoreLinkId() == d->m_storeLinkId)
				{
					fling->pauseCountdown(FALSE);
					fling->setReadyFrame(TheGameLogic->getFrame());
				}
			}
		}
	}
}

Bool RA3AddToLiftSpecialPower::ownSteps()
{
	return RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RAU_YURIKO_STORE_OLD"));
}

/// (7D9010 -> 7ABCE0, 7D5FC0) kept once, and lifted. (91F0C0, 91BFE0: a thing with a body of its own is held still first; ours has none)
void RA3AddToLiftSpecialPower::take(Object *obj)
{
	if (std::find(m_stored.begin(), m_stored.end(), obj->getID()) == m_stored.end())
		m_stored.push_back(obj->getID());
	if (RA3LiftObjectUpdate *lift = RA3LiftObjectUpdate::ofLink(getObject(), getRA3AddToLiftSpecialPowerModuleData()->m_liftLinkId))
		lift->addAreaLifted(obj);
}

/// (7F8880) the throw of its link, at no place; then what it kept forgotten
void RA3AddToLiftSpecialPower::giveUp()
{
	for (BehaviorModule **m = getObject()->getBehaviorModules(); m && *m; ++m)
		if (RA3FlingStoredSpecialPower *fling = dynamic_cast<RA3FlingStoredSpecialPower *>(*m))
			if (fling->getStoreLinkId() == getStoreLinkId())
			{
				fling->letFall();
				break;
			}
	m_stored.clear();
	RA3StoreObjectsSpecialPower::readyAgain(getObject(), this);
}

void RA3AddToLiftSpecialPower::doSpecialPower(UnsignedInt commandOptions)
{
	if (ownSteps())
	{
		RA3SpecialPowerModule::doSpecialPower(commandOptions);		// (its table has the common one, C4CA00's like C4C780's: nobody is taken)
		return;
	}
	if (getObject()->isDisabled())
		return;
	RA3SpecialPowerModule::doSpecialPower(commandOptions);
	executeAt(*getObject()->getPosition());
}

/// (7C5990) that one, not looked at
void RA3AddToLiftSpecialPower::doSpecialPowerAtObject(Object *obj, UnsignedInt commandOptions)
{
	if (ownSteps())
	{
		if (obj == nullptr)
			return;
		RA3SpecialPowerModule::doSpecialPowerAtObject(obj, commandOptions);
		m_stored.clear();
		take(obj);
		return;
	}
	if (getObject()->isDisabled())
		return;
	RA3SpecialPowerModule::doSpecialPowerAtObject(obj, commandOptions);
	executeAt(obj ? *obj->getPosition() : *getObject()->getPosition());
}

/// (7C5A20, 769C20)
void RA3AddToLiftSpecialPower::doSpecialPowerAtLocation(const Coord3D *loc, Real angle, UnsignedInt commandOptions)
{
	if (ownSteps())
	{
		if (loc == nullptr)
			return;
		const Coord3D at = *loc;
		RA3SpecialPowerModule::doSpecialPowerAtLocation(&at, angle, commandOptions);
		m_stored.clear();
		for (Object *o : RA3StoreObjectsSpecialPower::takenRound(getObject(), getSpecialPowerTemplate(), at, getRA3AddToLiftSpecialPowerModuleData()->m_radius))
			take(o);
		return;
	}
	if (getObject()->isDisabled())
		return;
	RA3SpecialPowerModule::doSpecialPowerAtLocation(loc, angle, commandOptions);
	executeAt(loc ? *loc : *getObject()->getPosition());
}

void RA3AddToLiftSpecialPower::crc(Xfer *xfer) { RA3SpecialPowerModule::crc(xfer); }
void RA3AddToLiftSpecialPower::xfer(Xfer *xfer)
{
	XferVersion v = 1;
	xfer->xferVersion(&v, 1);
	RA3SpecialPowerModule::xfer(xfer);
}
void RA3AddToLiftSpecialPower::loadPostProcess() { RA3SpecialPowerModule::loadPostProcess(); }

