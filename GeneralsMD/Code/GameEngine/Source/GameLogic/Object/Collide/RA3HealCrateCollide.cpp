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
// RA3HealCrateCollide.cpp -- 1:1 Red Alert 3 module for HealCrateCollide.xsd
// (1.12: vtable C40228).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "GameLogic/Module/RA3HealCrateCollide.h"

#include "Common/AudioEventRTS.h"
#include "Common/GameAudio.h"
#include "Common/MiscAudio.h"
#include "Common/Xfer.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"

namespace
{
void parseHealCrateFilter(INI *ini, void *, void *store, const void *)
{
	static_cast<WeaponObjectFilter *>(store)->parse(ini);
}

const Real WHOLE_AGAIN = 999999.0f;		// (71E330)

/// (6DE820) it has a body, and less than all its health
Bool isHurt(const Object *obj)
{
	const BodyModuleInterface *body = obj->getBodyModule();
	return body != nullptr && body->getHealth() < body->getMaxHealth();
}
} // namespace

//-------------------------------------------------------------------------------------------------
void RA3HealCrateCollideModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	RA3CrateCollideModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "Range", INI::parseReal, nullptr, offsetof(RA3HealCrateCollideModuleData, m_range) },
		{ "Filter", parseHealCrateFilter, nullptr, offsetof(RA3HealCrateCollideModuleData, m_filter) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

#include "RA3HealCrateCollideOld.inl"

//-------------------------------------------------------------------------------------------------
RA3HealCrateCollide::RA3HealCrateCollide(Thing *thing, const ModuleData *moduleData)
	: RA3CrateCollide(thing, moduleData)
{
}

//-------------------------------------------------------------------------------------------------
RA3HealCrateCollide::~RA3HealCrateCollide()
{
}

//-------------------------------------------------------------------------------------------------
/// (71E330, E1) the hurt ones of the collector's own player within Range of the collector that Filter lets by; without a Range the
/// collector alone. Nobody is named as the healer
Bool RA3HealCrateCollide::executeCrateBehavior(Object *other)
{
	if (!ownEffect())
		return executeCrateBehaviorOld(other);
	if (other == nullptr)
		return TRUE;

	const RA3HealCrateCollideModuleData *d = getRA3HealCrateCollideModuleData();
	if (d->m_range > 0.0f)
	{
		PartitionFilterSamePlayer samePlayer(other->getControllingPlayer());
		PartitionFilterSameMapStatus sameMap(other);
		PartitionFilterAlive alive;
		PartitionFilter *filters[] = { &samePlayer, &sameMap, &alive, nullptr };
		ObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(other->getPosition(), d->m_range, FROM_CENTER_2D, filters);
		MemoryPoolObjectHolder hold(iter);
		for (Object *one = iter->first(); one != nullptr; one = iter->next())
		{
			if (isHurt(one) && (!d->m_filter.isSet() || d->m_filter.matches(one, other)))
				one->attemptHealing(WHOLE_AGAIN, nullptr);
		}
	}
	else if (isHurt(other))
	{
		other->attemptHealing(WHOLE_AGAIN, nullptr);
	}
	soundFor(other);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3HealCrateCollide::crc(Xfer *xfer)
{
	RA3CrateCollide::crc(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3HealCrateCollide::xfer(Xfer *xfer)
{
	XferVersion v = 1;
	xfer->xferVersion(&v, 1);
	RA3CrateCollide::xfer(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3HealCrateCollide::loadPostProcess()
{
	RA3CrateCollide::loadPostProcess();
}
