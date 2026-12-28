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

// CC3TiberiumThiefSpecialAbilityUpdate.cpp -- Command & Conquer 3 1.9
// TiberiumThiefSpecialAbilityUpdate (0x6701CE, 0x631F85, 0x660D4A, 0x660CE3,
// 0x5FD932, 0x5FD87E, 0x5FD8FD, 0x417A82, 0x5FD9CB, 0x63204C).

#include "PreRTS.h"

#include "Common/INI.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3DistributedMoney.h"
#include "GameLogic/Module/RA3TiberiumCrystalBehavior.h"
#include "GameLogic/Module/CC3TiberiumThiefSpecialAbilityUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"

#include <algorithm>

namespace
{
// CC3 1.9 0x46BD8F(seconds, 0): truncate seconds * 15.0f to whole logic frames (minimum 1 for update sleep).
UnsignedInt delayFramesOf(Real seconds)
{
	const UnsignedInt f = seconds > 0.0f ? (UnsignedInt)(seconds * LOGICFRAMES_PER_SECOND) : 0;
	return f > 0 ? f : 1;
}
}

//-------------------------------------------------------------------------------------------------
void CC3TiberiumThiefSpecialAbilityUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	RA3SpecialAbilityUpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "TiberiumStolenPerUpdate", INI::parseInt, nullptr, offsetof(CC3TiberiumThiefSpecialAbilityUpdateModuleData, m_tiberiumStolenPerUpdate) },
		{ "DelayBetweenTheftsSeconds", INI::parseReal, nullptr, offsetof(CC3TiberiumThiefSpecialAbilityUpdateModuleData, m_delayBetweenTheftsSeconds) },
		{ "TiberiumCapacity", INI::parseInt, nullptr, offsetof(CC3TiberiumThiefSpecialAbilityUpdateModuleData, m_tiberiumCapacity) },
		{ "ObjectStatusWhenNotEmpty", INI::parseAsciiStringVector, nullptr, offsetof(CC3TiberiumThiefSpecialAbilityUpdateModuleData, m_objectStatusWhenNotEmpty) },
		{ "ModelConditionWhenNotEmpty", ModelConditionFlags::parseFromINI, nullptr, offsetof(CC3TiberiumThiefSpecialAbilityUpdateModuleData, m_modelConditionWhenNotEmpty) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
CC3TiberiumThiefSpecialAbilityUpdate::CC3TiberiumThiefSpecialAbilityUpdate(Thing *thing, const ModuleData *moduleData)
	: RA3SpecialAbilityUpdate(thing, moduleData)
{
}

//-------------------------------------------------------------------------------------------------
CC3TiberiumThiefSpecialAbilityUpdate::~CC3TiberiumThiefSpecialAbilityUpdate()
{
}

//-------------------------------------------------------------------------------------------------
// CC3 1.9 0x5D5DEF: find TiberiumThiefSpecialAbilityUpdate on object.
CC3TiberiumThiefSpecialAbilityUpdate *CC3TiberiumThiefSpecialAbilityUpdate::of(const Object *obj)
{
	static const NameKeyType key = NAMEKEY("CC3TiberiumThiefSpecialAbilityUpdate");
	return obj ? static_cast<CC3TiberiumThiefSpecialAbilityUpdate *>(obj->findUpdateModule(key)) : nullptr;
}

//-------------------------------------------------------------------------------------------------
// CC3 1.9 0x5FD7A5: crystal target exists, has TiberiumCrystalBehavior with boxes > 0, and is not held by another unit.
Bool CC3TiberiumThiefSpecialAbilityUpdate::validCrystalTarget(ObjectID id) const
{
	if (id == INVALID_ID)
		return FALSE;
	Object *target = TheGameLogic->findObjectByID(id);
	if (target == nullptr || target->isEffectivelyDead())
		return FALSE;
	RA3TiberiumCrystalBehavior *crystal = RA3TiberiumCrystalBehavior::of(target);
	if (crystal == nullptr || crystal->getBoxes() == 0)
		return FALSE;
	if (crystal->isHeld() && crystal->getHeldBy() != getObject()->getID())
		return FALSE;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
// CC3 1.9 0x5FD755: money storage target exists, has RA3DistributedMoney, and currently holds stored Tiberium > 0.
Bool CC3TiberiumThiefSpecialAbilityUpdate::validStorageTarget(ObjectID id) const
{
	if (id == INVALID_ID)
		return FALSE;
	Object *target = TheGameLogic->findObjectByID(id);
	if (target == nullptr || target->isEffectivelyDead())
		return FALSE;
	RA3DistributedMoney *storage = RA3DistributedMoney::of(target);
	return storage != nullptr && storage->getStored() > 0;
}

//-------------------------------------------------------------------------------------------------
void CC3TiberiumThiefSpecialAbilityUpdate::releaseHeldCrystal()
{
	if (m_stealTargetID == INVALID_ID)
		return;
	if (Object *target = TheGameLogic->findObjectByID(m_stealTargetID))
	{
		if (RA3TiberiumCrystalBehavior *crystal = RA3TiberiumCrystalBehavior::of(target))
		{
			if (crystal->getHeldBy() == getObject()->getID())
				crystal->letGo();
		}
	}
}

//-------------------------------------------------------------------------------------------------
// CC3 1.9 0x417A82: toggle ObjectStatusWhenNotEmpty and ModelConditionWhenNotEmpty on owner.
void CC3TiberiumThiefSpecialAbilityUpdate::updateNotEmptyFlags(Bool notEmpty)
{
	Object *me = getObject();
	const CC3TiberiumThiefSpecialAbilityUpdateModuleData *d = getCC3TiberiumThiefSpecialAbilityUpdateModuleData();
	if (me == nullptr)
		return;

	for (const AsciiString &st : d->m_objectStatusWhenNotEmpty)
		setNamedStatus(me, st.str(), notEmpty);

	if (d->m_modelConditionWhenNotEmpty.any())
	{
		if (notEmpty)
			me->setModelConditionFlags(d->m_modelConditionWhenNotEmpty);
		else
			me->clearModelConditionFlags(d->m_modelConditionWhenNotEmpty);
	}
}

//-------------------------------------------------------------------------------------------------
// CC3 1.9 0x5FD87E: transition thief state (0=empty, 1=partial, 2=full, 3=crystal, 4=storage).
void CC3TiberiumThiefSpecialAbilityUpdate::setThiefState(ThiefState newState)
{
	Object *me = getObject();
	const CC3TiberiumThiefSpecialAbilityUpdateModuleData *d = getCC3TiberiumThiefSpecialAbilityUpdateModuleData();
	if (me == nullptr)
		return;

	m_thiefState = newState;
	switch (newState)
	{
	case THIEF_EMPTY:
		m_stolenAmount = 0;
		updateNotEmptyFlags(FALSE);
		if (RA3SpecialPowerModule *pm = powerModule())
			pm->pauseCountdown(FALSE);
		break;

	case THIEF_PARTIAL:
		updateNotEmptyFlags(TRUE);
		if (RA3SpecialPowerModule *pm = powerModule())
			pm->pauseCountdown(FALSE);
		break;

	case THIEF_FULL:
		m_stolenAmount = (UnsignedInt)std::max(0, d->m_tiberiumCapacity);
		updateNotEmptyFlags(TRUE);
		break;

	case THIEF_STEALING_CRYSTAL:
	case THIEF_STEALING_STORAGE:
		updateNotEmptyFlags(FALSE);
		break;

	default:
		updateNotEmptyFlags(FALSE);
		m_thiefState = THIEF_EMPTY;
		m_stolenAmount = 0;
		break;
	}
}

//-------------------------------------------------------------------------------------------------
// CC3 1.9 0x5FD8FD: conclude active theft or update state after spending stolen Tiberium.
void CC3TiberiumThiefSpecialAbilityUpdate::stopStealing(Bool clearTarget)
{
	const CC3TiberiumThiefSpecialAbilityUpdateModuleData *d = getCC3TiberiumThiefSpecialAbilityUpdateModuleData();
	const Bool wasStealing = (m_thiefState == THIEF_STEALING_CRYSTAL || m_thiefState == THIEF_STEALING_STORAGE);

	if (clearTarget)
	{
		releaseHeldCrystal();
		m_stealTargetID = INVALID_ID;
	}

	const UnsignedInt cap = (UnsignedInt)std::max(1, d->m_tiberiumCapacity);
	if (m_stolenAmount < cap)
		setThiefState(m_stolenAmount != 0 ? THIEF_PARTIAL : THIEF_EMPTY);
	else
		setThiefState(THIEF_FULL);

	if (wasStealing && !m_stoppingAbility && isActive())
	{
		m_stoppingAbility = TRUE;
		if (!ownMachine() && m_state == STATE_PACK)
			m_stateEnd = TheGameLogic->getFrame() + d->m_packTime;
		if (m_thiefState == THIEF_FULL)
		{
			if (RA3SpecialPowerModule *pm = powerModule())
				pm->pauseCountdown(TRUE);
		}
		m_stoppingAbility = FALSE;
	}
}

//-------------------------------------------------------------------------------------------------
// CC3 1.9 0x631F85: called when ability triggers on target object.
void CC3TiberiumThiefSpecialAbilityUpdate::onTriggered(Object *target, const Coord3D & /*at*/)
{
	Object *me = getObject();
	if (me == nullptr || target == nullptr)
		return;

	const ObjectID tid = target->getID();
	if (RA3GameObjectTemplate::isNamedKindOf(target->getTemplate(), "TIBERIUM") || RA3TiberiumCrystalBehavior::of(target) != nullptr)
	{
		if (!validCrystalTarget(tid))
		{
			stopStealing(TRUE);
			return;
		}
		if (RA3TiberiumCrystalBehavior *crystal = RA3TiberiumCrystalBehavior::of(target))
			crystal->hold(me->getID());
		setThiefState(THIEF_STEALING_CRYSTAL);
	}
	else
	{
		if (!validStorageTarget(tid))
		{
			stopStealing(TRUE);
			return;
		}
		setThiefState(THIEF_STEALING_STORAGE);
	}

	m_stealTargetID = tid;
	m_stealStartFrame = TheGameLogic->getFrame();
	updateNotEmptyFlags(FALSE);

	if (RA3SpecialPowerModule *pm = powerModule())
	{
		pm->startPowerRecharge();
		pm->pauseCountdown(TRUE);
	}
	setWakeFrame(me, UPDATE_SLEEP(1));
}

//-------------------------------------------------------------------------------------------------
void CC3TiberiumThiefSpecialAbilityUpdate::onEnded()
{
	if (!m_stoppingAbility && (m_thiefState == THIEF_STEALING_CRYSTAL || m_thiefState == THIEF_STEALING_STORAGE))
	{
		m_stoppingAbility = TRUE;
		stopStealing(TRUE);
		m_stoppingAbility = FALSE;
	}
	if (m_thiefState == THIEF_FULL)
	{
		if (RA3SpecialPowerModule *pm = powerModule())
			pm->pauseCountdown(TRUE);
	}
}

//-------------------------------------------------------------------------------------------------
// CC3 1.9 0x660CE3: steal TiberiumStolenPerUpdate per DelayBetweenThefts; consume crystal when full.
UpdateSleepTime CC3TiberiumThiefSpecialAbilityUpdate::stealFromCrystal()
{
	const CC3TiberiumThiefSpecialAbilityUpdateModuleData *d = getCC3TiberiumThiefSpecialAbilityUpdateModuleData();
	if (!validCrystalTarget(m_stealTargetID))
	{
		stopStealing(TRUE);
		return UPDATE_SLEEP(delayFramesOf(d->m_delayBetweenTheftsSeconds));
	}

	m_stolenAmount += (UnsignedInt)std::max(0, d->m_tiberiumStolenPerUpdate);
	const UnsignedInt cap = (UnsignedInt)std::max(1, d->m_tiberiumCapacity);
	if (m_stolenAmount >= cap)
	{
		if (Object *target = TheGameLogic->findObjectByID(m_stealTargetID))
		{
			if (RA3TiberiumCrystalBehavior *crystal = RA3TiberiumCrystalBehavior::of(target))
			{
				// CC3 1.9 0x660CE3 -> 0x65C64C(1) / 0x5F83C8(0): consume crystal completely (or boxes) and release.
				crystal->letGo();
				crystal->takeBoxes(crystal->getBoxes());
			}
		}
		stopStealing(TRUE);
		return UPDATE_SLEEP(delayFramesOf(d->m_delayBetweenTheftsSeconds));
	}

	return UPDATE_SLEEP(delayFramesOf(d->m_delayBetweenTheftsSeconds));
}

//-------------------------------------------------------------------------------------------------
// CC3 1.9 0x5FD932: withdraw min(available, TiberiumStolenPerUpdate) from storage per DelayBetweenThefts.
UpdateSleepTime CC3TiberiumThiefSpecialAbilityUpdate::stealFromStorage()
{
	const CC3TiberiumThiefSpecialAbilityUpdateModuleData *d = getCC3TiberiumThiefSpecialAbilityUpdateModuleData();
	if (!validStorageTarget(m_stealTargetID))
	{
		stopStealing(TRUE);
		return UPDATE_SLEEP(delayFramesOf(d->m_delayBetweenTheftsSeconds));
	}

	Object *target = TheGameLogic->findObjectByID(m_stealTargetID);
	const UnsignedInt perTick = (UnsignedInt)std::max(0, d->m_tiberiumStolenPerUpdate);
	const UnsignedInt cap = (UnsignedInt)std::max(1, d->m_tiberiumCapacity);
	const UnsignedInt room = cap > m_stolenAmount ? (cap - m_stolenAmount) : 0;
	const UnsignedInt want = std::min(perTick, room);

	const UnsignedInt got = RA3DistributedMoney::stealFrom(target, want);
	m_stolenAmount += got;

	if (got == 0 || m_stolenAmount >= cap || !validStorageTarget(m_stealTargetID))
	{
		stopStealing(TRUE);
		return UPDATE_SLEEP(delayFramesOf(d->m_delayBetweenTheftsSeconds));
	}

	return UPDATE_SLEEP(delayFramesOf(d->m_delayBetweenTheftsSeconds));
}

//-------------------------------------------------------------------------------------------------
// CC3 1.9 0x660D4A: dispatch crystal/storage theft ticks while in state 3 or 4, else base update.
UpdateSleepTime CC3TiberiumThiefSpecialAbilityUpdate::update()
{
	if (getObject()->isEffectivelyDead())
	{
		if (m_thiefState == THIEF_STEALING_CRYSTAL || m_thiefState == THIEF_STEALING_STORAGE)
			releaseHeldCrystal();
		return UPDATE_SLEEP_FOREVER;
	}
	if (m_thiefState == THIEF_STEALING_CRYSTAL)
		return stealFromCrystal();
	if (m_thiefState == THIEF_STEALING_STORAGE)
		return stealFromStorage();
	return RA3SpecialAbilityUpdate::update();
}

//-------------------------------------------------------------------------------------------------
// CC3 1.9 0x5FD9CB: deduct up to amount from m_stolenAmount and refresh empty/partial/full state.
UnsignedInt CC3TiberiumThiefSpecialAbilityUpdate::spendStolenTiberium(UnsignedInt amount)
{
	const UnsignedInt taken = std::min(m_stolenAmount, amount);
	m_stolenAmount -= taken;
	stopStealing(FALSE);
	return taken;
}

//-------------------------------------------------------------------------------------------------
void CC3TiberiumThiefSpecialAbilityUpdate::crc(Xfer *xfer)
{
	RA3SpecialAbilityUpdate::crc(xfer);
	xfer->xferObjectID(&m_stealTargetID);
	Int st = (Int)m_thiefState;
	xfer->xferInt(&st);
	xfer->xferUnsignedInt(&m_stolenAmount);
	xfer->xferUnsignedInt(&m_stealStartFrame);
}

//-------------------------------------------------------------------------------------------------
// CC3 1.9 0x63204C: xfer version 1.
void CC3TiberiumThiefSpecialAbilityUpdate::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	RA3SpecialAbilityUpdate::xfer(xfer);

	xfer->xferObjectID(&m_stealTargetID);
	Int st = (Int)m_thiefState;
	xfer->xferInt(&st);
	m_thiefState = (ThiefState)st;
	xfer->xferUnsignedInt(&m_stolenAmount);
	xfer->xferUnsignedInt(&m_stealStartFrame);
}

//-------------------------------------------------------------------------------------------------
void CC3TiberiumThiefSpecialAbilityUpdate::loadPostProcess()
{
	RA3SpecialAbilityUpdate::loadPostProcess();
}
