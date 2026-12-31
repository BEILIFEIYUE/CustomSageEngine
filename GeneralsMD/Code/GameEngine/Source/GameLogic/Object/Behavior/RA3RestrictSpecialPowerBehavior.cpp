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

// RA3RestrictSpecialPowerBehavior.cpp -- Red Alert 3 1.12 (0x704B60, 0x704F60,
// 0x7204C0, 0x8479E0) / CC3 1.9 (0x66E915, 0x5BF90F, 0x66E8FD, 0x5E38E7,
// 0x5D04B3, 0x5D058E, 0x5D05EA) AreaRestrictSpecialPowerBehavior &
// RestrictSpecialPowerBehavior.

#include "PreRTS.h"

#include "Common/INI.h"
#include "Common/LogicSwitch.h"
#include "Common/ObjectStatusTypes.h"
#include "Common/Player.h"
#include "Common/SageGame.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/RA3RestrictSpecialPowerBehavior.h"
#include "GameLogic/Object.h"
#include "GameLogic/PolygonTrigger.h"
#include "GameLogic/RA3SpecialPowerTemplate.h"

#include <algorithm>
#include <cmath>

namespace
{
std::vector<RA3SpecialPowerRestrictionInterface *> s_restrictions;

Bool restrictSpecialPowerActive()
{
	if (Sage::tiberiumGame())
	{
		const char *old = CSE_LOGIC_ENV("CSE_CC3_RESTRICT_POWER_OLD");
		return !(old != nullptr && old[0] == '1');
	}
	const char *old = CSE_LOGIC_ENV("CSE_RA3_RESTRICT_POWER_OLD");
	return !(old != nullptr && old[0] == '1');
}
}

//-------------------------------------------------------------------------------------------------
void RA3SpecialPowerRestrictionInterface::registerRestriction(RA3SpecialPowerRestrictionInterface *r)
{
	if (r == nullptr)
		return;
	if (std::find(s_restrictions.begin(), s_restrictions.end(), r) == s_restrictions.end())
		s_restrictions.push_back(r);
}

//-------------------------------------------------------------------------------------------------
void RA3SpecialPowerRestrictionInterface::unregisterRestriction(RA3SpecialPowerRestrictionInterface *r)
{
	auto it = std::find(s_restrictions.begin(), s_restrictions.end(), r);
	if (it != s_restrictions.end())
		s_restrictions.erase(it);
}

//-------------------------------------------------------------------------------------------------
// RA3 1.12 0x7204C0 -> 0x8479E0: returns TRUE if any active restriction blocks targeting `at`.
Bool RA3SpecialPowerRestrictionInterface::anyRestrictsLocation(const RA3SpecialPowerTemplate *sp, const Coord3D &at)
{
	if (sp == nullptr || sp->getRestrictionType() == 0 || !restrictSpecialPowerActive())
		return FALSE;
	for (const RA3SpecialPowerRestrictionInterface *r : s_restrictions)
	{
		if (r != nullptr && r->isSpecialPowerLocationRestricted(sp, at))
			return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
void RA3AreaRestrictSpecialPowerBehaviorModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	BehaviorModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "RestrictionType", INI::parseInt, nullptr, offsetof(RA3AreaRestrictSpecialPowerBehaviorModuleData, m_restrictionType) },
		{ "AreaName", INI::parseAsciiString, nullptr, offsetof(RA3AreaRestrictSpecialPowerBehaviorModuleData, m_areaName) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3AreaRestrictSpecialPowerBehavior::RA3AreaRestrictSpecialPowerBehavior(Thing *thing, const ModuleData *moduleData)
	: BehaviorModule(thing, moduleData)
{
	registerRestriction(this);
}

//-------------------------------------------------------------------------------------------------
RA3AreaRestrictSpecialPowerBehavior::~RA3AreaRestrictSpecialPowerBehavior()
{
	unregisterRestriction(this);
}

//-------------------------------------------------------------------------------------------------
void RA3AreaRestrictSpecialPowerBehavior::onDelete()
{
	unregisterRestriction(this);
	BehaviorModule::onDelete();
}

//-------------------------------------------------------------------------------------------------
// CC3 1.9 0x5BF90F / RA3 1.12 0x704B60: restricted when matching RestrictionType and `at` lies outside AreaName trigger.
Bool RA3AreaRestrictSpecialPowerBehavior::isSpecialPowerLocationRestricted(const RA3SpecialPowerTemplate *sp, const Coord3D &at) const
{
	const Object *obj = getObject();
	if (obj == nullptr || obj->isEffectivelyDead())
		return FALSE;
	const RA3AreaRestrictSpecialPowerBehaviorModuleData *d = getRA3AreaRestrictSpecialPowerBehaviorModuleData();
	if (sp == nullptr || d->m_restrictionType == 0 || d->m_restrictionType != sp->getRestrictionType())
		return FALSE;
	if (d->m_areaName.isEmpty())
		return FALSE;
	const PolygonTrigger *trig = PolygonTrigger::getPolygonTriggerByName(d->m_areaName);
	if (trig == nullptr)
		return FALSE;
	ICoord3D pt;
	pt.x = REAL_TO_INT_FLOOR(at.x + 0.5f);
	pt.y = REAL_TO_INT_FLOOR(at.y + 0.5f);
	pt.z = REAL_TO_INT_FLOOR(at.z + 0.5f);
	return !trig->pointInTrigger(pt) ? TRUE : FALSE;
}

//-------------------------------------------------------------------------------------------------
void RA3AreaRestrictSpecialPowerBehavior::crc(Xfer *xfer)
{
	BehaviorModule::crc(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3AreaRestrictSpecialPowerBehavior::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	BehaviorModule::xfer(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3AreaRestrictSpecialPowerBehavior::loadPostProcess()
{
	BehaviorModule::loadPostProcess();
}

//-------------------------------------------------------------------------------------------------
void RA3RestrictSpecialPowerBehaviorModuleData::parseRealAppend(INI *ini, void * /*instance*/, void *store, const void * /*userData*/)
{
	std::vector<Real> *vec = static_cast<std::vector<Real> *>(store);
	Real val = 0.0f;
	INI::parseReal(ini, nullptr, &val, nullptr);
	vec->push_back(val);
}

//-------------------------------------------------------------------------------------------------
void RA3RestrictSpecialPowerBehaviorModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	BehaviorModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "RestrictionType", INI::parseInt, nullptr, offsetof(RA3RestrictSpecialPowerBehaviorModuleData, m_restrictionType) },
		{ "DependentObject", INI::parseAsciiString, nullptr, offsetof(RA3RestrictSpecialPowerBehaviorModuleData, m_dependentObjectName) },
		{ "DependentObjectRadius", RA3RestrictSpecialPowerBehaviorModuleData::parseRealAppend, nullptr, offsetof(RA3RestrictSpecialPowerBehaviorModuleData, m_dependentObjectRadii) },
		{ "ConsiderSpecialPowerRadius", INI::parseBool, nullptr, offsetof(RA3RestrictSpecialPowerBehaviorModuleData, m_considerSpecialPowerRadius) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3RestrictSpecialPowerBehavior::RA3RestrictSpecialPowerBehavior(Thing *thing, const ModuleData *moduleData)
	: BehaviorModule(thing, moduleData)
{
	registerRestriction(this);
}

//-------------------------------------------------------------------------------------------------
RA3RestrictSpecialPowerBehavior::~RA3RestrictSpecialPowerBehavior()
{
	unregisterRestriction(this);
}

//-------------------------------------------------------------------------------------------------
void RA3RestrictSpecialPowerBehavior::onDelete()
{
	unregisterRestriction(this);
	BehaviorModule::onDelete();
}

//-------------------------------------------------------------------------------------------------
// CC3 1.9 0x5D058E + 0x5D05EA: count completed alive DependentObjects of owner and sum DependentObjectRadius[0..count-1].
Real RA3RestrictSpecialPowerBehavior::currentRestrictedRadius() const
{
	const Object *self = getObject();
	if (self == nullptr || self->isEffectivelyDead() || self->getStatusBits().test(OBJECT_STATUS_UNDER_CONSTRUCTION))
		return 0.0f;

	const RA3RestrictSpecialPowerBehaviorModuleData *d = getRA3RestrictSpecialPowerBehaviorModuleData();
	if (d->m_dependentObjectRadii.empty())
		return 0.0f;

	Int count = 0;
	if (d->m_dependentObjectName.isEmpty())
	{
		count = 1;
	}
	else if (TheGameLogic != nullptr && TheThingFactory != nullptr)
	{
		const Player *owner = self->getControllingPlayer();
		const ThingTemplate *depTmpl = TheThingFactory->findTemplate(d->m_dependentObjectName);
		if (owner != nullptr && depTmpl != nullptr)
		{
			for (Object *o = TheGameLogic->getFirstObject(); o != nullptr; o = o->getNextObject())
			{
				if (o->getControllingPlayer() != owner || o->isEffectivelyDead())
					continue;
				if (o->getStatusBits().test(OBJECT_STATUS_UNDER_CONSTRUCTION))
					continue;
				if (o->getTemplate() != nullptr && o->getTemplate()->isEquivalentTo(depTmpl))
					++count;
			}
		}
	}

	if (count <= 0)
		return 0.0f;

	Real total = 0.0f;
	for (Int i = 0; i < count; ++i)
	{
		const size_t idx = (size_t)i < d->m_dependentObjectRadii.size()
			? (size_t)i
			: (d->m_dependentObjectRadii.size() - 1);
		total += d->m_dependentObjectRadii[idx];
	}
	return total;
}

//-------------------------------------------------------------------------------------------------
// CC3 1.9 0x5D04B3 / RA3 1.12 0x704F60: check 3D distance against summed DependentObjectRadius.
Bool RA3RestrictSpecialPowerBehavior::isSpecialPowerLocationRestricted(const RA3SpecialPowerTemplate *sp, const Coord3D &at) const
{
	const Object *self = getObject();
	if (self == nullptr || sp == nullptr)
		return FALSE;
	const RA3RestrictSpecialPowerBehaviorModuleData *d = getRA3RestrictSpecialPowerBehaviorModuleData();
	if (d->m_restrictionType == 0 || d->m_restrictionType != sp->getRestrictionType())
		return FALSE;

	const Real radius = currentRestrictedRadius();
	if (radius < 0.0001f)
		return FALSE;

	const Coord3D *pos = self->getPosition();
	const Real dx = at.x - pos->x;
	const Real dy = at.y - pos->y;
	const Real dz = at.z - pos->z;
	const Real distSq = dx * dx + dy * dy + dz * dz;

	if (!d->m_considerSpecialPowerRadius)
		return distSq <= radius * radius ? TRUE : FALSE;

	return (sqrtf(distSq) - sp->getRadiusCursorRadius() <= radius) ? TRUE : FALSE;
}

//-------------------------------------------------------------------------------------------------
void RA3RestrictSpecialPowerBehavior::crc(Xfer *xfer)
{
	BehaviorModule::crc(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3RestrictSpecialPowerBehavior::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	BehaviorModule::xfer(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3RestrictSpecialPowerBehavior::loadPostProcess()
{
	BehaviorModule::loadPostProcess();
}
