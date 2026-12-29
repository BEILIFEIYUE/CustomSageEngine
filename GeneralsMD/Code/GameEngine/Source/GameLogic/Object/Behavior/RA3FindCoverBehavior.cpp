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
// RA3FindCoverBehavior.cpp -- Red Alert 3 1.12 FindCoverBehavior
// (0x7DFF20 create, 0x6E2630 xfer, 0x761C60 update, 0x74BAA0 exitCover,
// 0x703860 findCoverPos; CC3 1.9 0x66E8E5, 0x5CEFF6, 0x612F68, 0x5F68FB,
// 0x5F697B, 0x607412, 0x60534D).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "Common/INI.h"
#include "Common/KindOf.h"
#include "Common/LogicSwitch.h"
#include "Common/NameKeyGenerator.h"
#include "Common/SageGame.h"
#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3HordeContain.h"
#include "GameLogic/Module/RA3FindCoverBehavior.h"
#include "GameLogic/Module/RA3SuppressionUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Module/SageAttributeModifierPool.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "WWMath/DetMath.h"

#include <algorithm>

//-------------------------------------------------------------------------------------------------
void RA3FindCoverBehaviorModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "CoverScanRange", INI::parseReal, nullptr, offsetof(RA3FindCoverBehaviorModuleData, m_range) },
		{ "AttributeModifierInCover", INI::parseAsciiString, nullptr, offsetof(RA3FindCoverBehaviorModuleData, m_modifier) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3FindCoverBehavior::RA3FindCoverBehavior(Thing *thing, const ModuleData *moduleData)
	: UpdateModule(thing, moduleData),
	  m_coverAngle(0.0f),
	  m_coverObjectID(INVALID_ID),
	  m_inCover(FALSE),
	  m_nextCoverVerifyFrame(0)
{
	setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
}

//-------------------------------------------------------------------------------------------------
RA3FindCoverBehavior::~RA3FindCoverBehavior()
{
}

//-------------------------------------------------------------------------------------------------
RA3FindCoverBehavior *RA3FindCoverBehavior::of(const Object *obj)
{
	static const NameKeyType key = NAMEKEY("RA3FindCoverBehavior");
	return obj ? static_cast<RA3FindCoverBehavior *>(obj->findUpdateModule(key)) : nullptr;
}

//-------------------------------------------------------------------------------------------------
Bool RA3FindCoverBehavior::retailFindCoverOn()
{
	if (Sage::tiberiumGame())
	{
		const char *old = GGC_LOGIC_ENV("GGC_CC3_FIND_COVER_OLD");
		return !(old != nullptr && old[0] == '1');
	}
	const char *old = GGC_LOGIC_ENV("GGC_RA3_FIND_COVER_OLD");
	return !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/// 0x5F68FB (CC3 E2): set IN_COVER (0x6D) on self & squad container, orient facing away from cover,
/// apply AttributeModifierInCover.
void RA3FindCoverBehavior::enterCover(Object *coverObj)
{
	Object *obj = getObject();
	if (obj == nullptr || coverObj == nullptr || m_inCover)
		return;
	const RA3FindCoverBehaviorModuleData *d = getRA3FindCoverBehaviorModuleData();
	m_inCover = TRUE;
	m_coverObjectID = coverObj->getID();
	const Coord3D *myPos = obj->getPosition();
	const Coord3D *covPos = coverObj->getPosition();
	const Real dx = myPos->x - covPos->x;
	const Real dy = myPos->y - covPos->y;
	if (dx * dx + dy * dy > 0.0001f)
	{
		m_coverAngle = DETMATH_atan2f(dy, dx);
		obj->setOrientation(m_coverAngle);
	}
	else
	{
		m_coverAngle = obj->getOrientation();
	}
	RA3WeaponStatuses::set(obj, "IN_COVER", TRUE);
	if (Object *squad = RA3HordeMemberUpdate::squadOf(obj))
		RA3WeaponStatuses::set(squad, "IN_COVER", TRUE);
	if (d->m_modifier.isNotEmpty())
	{
		if (SageAttributeModifierPool *pool = SageAttributeModifierPool::of(obj))
			pool->add(d->m_modifier);
	}
	m_nextCoverVerifyFrame = TheGameLogic->getFrame() + (UnsignedInt)std::max(1, LOGICFRAMES_PER_SECOND);
}

//-------------------------------------------------------------------------------------------------
/// 0x5F697B (CC3 E2) / 0x74BAA0 (RA3 E2): clear IN_COVER on self (and squad container if no member
/// remains in cover) and remove AttributeModifierInCover.
void RA3FindCoverBehavior::exitCover()
{
	Object *obj = getObject();
	if (!m_inCover || obj == nullptr)
		return;
	const RA3FindCoverBehaviorModuleData *d = getRA3FindCoverBehaviorModuleData();
	m_inCover = FALSE;
	m_coverObjectID = INVALID_ID;
	RA3WeaponStatuses::set(obj, "IN_COVER", FALSE);
	if (Object *squad = RA3HordeMemberUpdate::squadOf(obj))
	{
		Bool anyStillInCover = FALSE;
		if (const RA3HordeContain *hc = RA3HordeContain::of(squad))
		{
			for (Int i = 0; i < hc->getMemberCount(); ++i)
			{
				const Object *mem = TheGameLogic->findObjectByID(hc->getMember(i));
				if (mem != nullptr && mem != obj && !mem->isEffectivelyDead() && RA3WeaponStatuses::isOn(mem, "IN_COVER"))
				{
					anyStillInCover = TRUE;
					break;
				}
			}
		}
		if (!anyStillInCover)
			RA3WeaponStatuses::set(squad, "IN_COVER", FALSE);
	}
	if (d->m_modifier.isNotEmpty())
	{
		if (SageAttributeModifierPool *pool = SageAttributeModifierPool::of(obj))
			pool->remove(d->m_modifier);
	}
}

//-------------------------------------------------------------------------------------------------
void RA3FindCoverBehavior::onDelete()
{
	if (m_inCover)
		exitCover();
	UpdateModule::onDelete();
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3FindCoverBehavior::update()
{
	const RA3FindCoverBehaviorModuleData *d = getRA3FindCoverBehaviorModuleData();
	Object *obj = getObject();
	if (obj->isEffectivelyDead())
	{
		if (m_inCover && retailFindCoverOn())
			exitCover();
		return UPDATE_SLEEP_FOREVER;
	}

	if (!retailFindCoverOn())
	{
		Bool cover = FALSE;
		if (obj->getContainedBy() == nullptr && !obj->isAirborneTarget() && !d->m_modifier.isEmpty())
		{
			PartitionFilterAcceptByKindOf kind(MAKE_KINDOF_MASK(KINDOF_COVER), KINDOFMASK_NONE);
			PartitionFilter *filters[] = { &kind, nullptr };
			SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(obj, d->m_range, FROM_BOUNDINGSPHERE_2D, filters);
			MemoryPoolObjectHolder hold(iter);
			for (Object *o = iter->first(); o && !cover; o = iter->next())
				cover = o != obj && !o->isEffectivelyDead();
		}
		if (cover != m_inCover)
			if (SageAttributeModifierPool *pool = SageAttributeModifierPool::of(obj))
			{
				if (cover)
					pool->add(d->m_modifier);
				else
					pool->remove(d->m_modifier);
				m_inCover = cover;
			}
		return UPDATE_SLEEP(LOGICFRAMES_PER_SECOND);
	}

	const AIUpdateInterface *ai = obj->getAI();
	const Bool moving = ai != nullptr && ai->isMoving();
	const UnsignedInt now = TheGameLogic->getFrame();

	if (m_inCover)
	{
		// 0x60534D: moving, airborne, or entering a container immediately clears cover
		if (moving || obj->getContainedBy() != nullptr || obj->isAirborneTarget())
		{
			exitCover();
			return UPDATE_SLEEP(LOGICFRAMES_PER_SECOND);
		}
		// 0x612F68: once per second verify the bound KINDOF_COVER object still exists and is within CoverScanRange
		if (now >= m_nextCoverVerifyFrame)
		{
			Object *coverObj = m_coverObjectID != INVALID_ID ? TheGameLogic->findObjectByID(m_coverObjectID) : nullptr;
			Bool stillValid = coverObj != nullptr && !coverObj->isEffectivelyDead() && !coverObj->isDestroyed();
			if (stillValid && ThePartitionManager != nullptr)
			{
				const Real distSq = ThePartitionManager->getDistanceSquared(obj, coverObj, FROM_BOUNDINGSPHERE_2D);
				if (distSq > d->m_range * d->m_range)
					stillValid = FALSE;
			}
			if (!stillValid)
			{
				exitCover();
			}
			else
			{
				m_nextCoverVerifyFrame = now + (UnsignedInt)std::max(1, LOGICFRAMES_PER_SECOND);
				return UPDATE_SLEEP(1);
			}
		}
		else
		{
			return UPDATE_SLEEP(1);
		}
	}

	// 0x703860 / 0x607412 / 0x57BB2D: idle on ground, not contained, not suppressed -> scan CoverScanRange for nearest KINDOF_COVER
	if (!moving && obj->getContainedBy() == nullptr && !obj->isAirborneTarget() &&
	    d->m_range > 0.0f && !RA3Suppression::isSuppressed(obj))
	{
		PartitionFilterAcceptByKindOf kind(MAKE_KINDOF_MASK(KINDOF_COVER), KINDOFMASK_NONE);
		PartitionFilter *filters[] = { &kind, nullptr };
		SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(
			obj, d->m_range, FROM_BOUNDINGSPHERE_2D, filters, ITER_SORTED_NEAR_TO_FAR);
		MemoryPoolObjectHolder hold(iter);
		for (Object *o = iter->first(); o != nullptr; o = iter->next())
		{
			if (o != obj && !o->isEffectivelyDead() && !o->isDestroyed())
			{
				enterCover(o);
				return UPDATE_SLEEP(1);
			}
		}
	}

	return UPDATE_SLEEP(LOGICFRAMES_PER_SECOND);
}

//-------------------------------------------------------------------------------------------------
void RA3FindCoverBehavior::crc(Xfer *xfer)
{
	UpdateModule::crc(xfer);
	xfer->xferBool(&m_inCover);
}

//-------------------------------------------------------------------------------------------------
/// 0x6E2630 (RA3 E2) / 0x5CEFF6 (CC3 E2): coverAngle, coverObjectID, inCover.
void RA3FindCoverBehavior::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 2;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	UpdateModule::xfer(xfer);
	xfer->xferBool(&m_inCover);
	if (version >= 2)
	{
		xfer->xferReal(&m_coverAngle);
		xfer->xferObjectID(&m_coverObjectID);
		xfer->xferUnsignedInt(&m_nextCoverVerifyFrame);
	}
}

//-------------------------------------------------------------------------------------------------
void RA3FindCoverBehavior::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
