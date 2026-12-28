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
// RA3HealContain.cpp -- Red Alert 3 1.12 HealContain (0x7E00A0 create,
// 0x71F3F0 isValidContainerFor, 0x750560 onContaining, 0x7C5CD0 update,
// 0x71F2E0 doHeal, 0x7C5DE0 xfer; CC3 1.9 0x66E993, 0x5FBE70, 0x668F2D).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include <vector>

#include "Common/LogicSwitch.h"
#include "Common/SageGame.h"
#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/RA3HordeContain.h"
#include "GameLogic/Module/RA3HealContain.h"
#include "GameLogic/Object.h"

//-------------------------------------------------------------------------------------------------
void RA3HealContainModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	RA3HordeGarrisonContainModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "TimeForFullHealSeconds", INI::parseReal, nullptr, offsetof(RA3HealContainModuleData, m_timeForFullHealSeconds) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3HealContain::RA3HealContain(Thing *thing, const ModuleData *moduleData)
	: RA3HordeGarrisonContain(thing, moduleData)
{
}

//-------------------------------------------------------------------------------------------------
RA3HealContain::~RA3HealContain()
{
}

//-------------------------------------------------------------------------------------------------
Bool RA3HealContain::healContainOn()
{
	if (Sage::tiberiumGame())
	{
		const char *old = GGC_LOGIC_ENV("GGC_CC3_HEAL_CONTAIN_OLD");
		return !(old != nullptr && old[0] == '1');
	}
	if (Sage::isRedAlert3Family())
	{
		const char *old = GGC_LOGIC_ENV("GGC_RA3_HEAL_CONTAIN_OLD");
		return !(old != nullptr && old[0] == '1');
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
RA3HealContain *RA3HealContain::of(const Object *obj)
{
	if (obj == nullptr || !healContainOn())
		return nullptr;
	return dynamic_cast<RA3HealContain *>(obj->getContain());
}

//-------------------------------------------------------------------------------------------------
Bool RA3HealContain::needsHealing(const Object *obj) const
{
	const BodyModuleInterface *body = obj ? obj->getBodyModule() : nullptr;
	return body != nullptr && body->getMaxHealth() > body->getHealth();
}

//-------------------------------------------------------------------------------------------------
/// 0x5FBE70 (CC3 E2) / 0x71F3F0 (RA3 E2)
Bool RA3HealContain::isValidContainerFor(const Object *obj, Bool checkCapacity) const
{
	if (!healContainOn() || obj == nullptr)
		return FALSE;
	if (!RA3HordeGarrisonContain::isValidContainerFor(obj, checkCapacity))
		return FALSE;
	const Object *me = getObject();
	if (me == nullptr || me->isDisabledByType(DISABLED_EMP) || me->isDisabledByType(DISABLED_UNDERPOWERED))
		return FALSE;
	if (obj->isKindOf(KINDOF_AIRCRAFT))
		return FALSE;
	if (RA3HordeContain::enterOn() && RA3HordeTransportContain::isSquadMember(obj))
		return RA3HordeContain::isMemberOfOneInside(obj, me);
	return needsHealing(obj);
}

//-------------------------------------------------------------------------------------------------
/// 0x5FBD27 (CC3 E2) / 0x750560 (RA3 E2)
void RA3HealContain::onContaining(Object *obj, Bool wasSelected)
{
	RA3HordeGarrisonContain::onContaining(obj, wasSelected);
	const UnsignedInt now = TheGameLogic ? TheGameLogic->getFrame() : 0;
	m_healStartFrame = now;
	if (obj != nullptr && !RA3HordeTransportContain::isSquadMember(obj))
		m_riderEnterFrames[obj->getID()] = now;
}

//-------------------------------------------------------------------------------------------------
void RA3HealContain::onRemoving(Object *obj)
{
	if (obj != nullptr)
		m_riderEnterFrames.erase(obj->getID());
	RA3HordeGarrisonContain::onRemoving(obj);
}

//-------------------------------------------------------------------------------------------------
/// 0x5FBD45 (CC3 E2) / 0x71F2E0 (RA3 E2)
Bool RA3HealContain::tryHealRider(Object *rider, UnsignedInt requiredFrames, UnsignedInt now)
{
	if (rider == nullptr)
		return FALSE;
	UnsignedInt enterFrame = m_healStartFrame;
	std::map<ObjectID, UnsignedInt>::const_iterator it = m_riderEnterFrames.find(rider->getID());
	if (it != m_riderEnterFrames.end())
		enterFrame = it->second;
	if (now < enterFrame || now - enterFrame < requiredFrames)
		return FALSE;
	if (BodyModuleInterface *body = rider->getBodyModule())
		rider->attemptHealing(body->getMaxHealth(), getObject());
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/// 0x668F2D (CC3 E2) / 0x7C5CD0 (RA3 E2)
UpdateSleepTime RA3HealContain::update()
{
	const UpdateSleepTime baseSleep = RA3HordeGarrisonContain::update();
	if (!healContainOn())
		return baseSleep;

	Object *me = getObject();
	if (me == nullptr || me->isEffectivelyDead())
		return UPDATE_SLEEP_NONE;

	if (me->isDisabledByType(DISABLED_EMP) || me->isDisabledByType(DISABLED_UNDERPOWERED))
	{
		++m_healStartFrame;
		for (std::map<ObjectID, UnsignedInt>::iterator it = m_riderEnterFrames.begin(); it != m_riderEnterFrames.end(); ++it)
			++it->second;
		return UPDATE_SLEEP_NONE;
	}

	const ContainedItemsList &containList = getContainList();
	if (containList.empty())
		return UPDATE_SLEEP_NONE;

	const UnsignedInt now = TheGameLogic->getFrame();
	const Real sec = getRA3HealContainModuleData()->m_timeForFullHealSeconds;
	const UnsignedInt reqFrames = sec > 0.0f ? (UnsignedInt)(Int)(sec * (Real)LOGICFRAMES_PER_SECOND) : 0;

	std::vector<ObjectID> riders;
	for (const Object *r : containList)
	{
		if (r != nullptr && !RA3HordeTransportContain::isSquadMember(r))
			riders.push_back(r->getID());
	}

	for (ObjectID id : riders)
	{
		Object *rider = TheGameLogic->findObjectByID(id);
		if (rider == nullptr || !isContained(rider))
			continue;
		if (tryHealRider(rider, reqFrames, now))
		{
			const ExitDoorType door = reserveDoorForExit(rider->getTemplate(), rider);
			if (door != DOOR_NONE_AVAILABLE)
				exitObjectViaDoor(rider, door);
		}
	}

	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
void RA3HealContain::crc(Xfer *xfer)
{
	RA3HordeGarrisonContain::crc(xfer);
}

//-------------------------------------------------------------------------------------------------
/// 0x65F00A (CC3 E2) / 0x7C5DE0 (RA3 E2)
void RA3HealContain::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	RA3HordeGarrisonContain::xfer(xfer);

	xfer->xferUnsignedInt(&m_healStartFrame);
	UnsignedShort count = (UnsignedShort)m_riderEnterFrames.size();
	xfer->xferUnsignedShort(&count);
	if (xfer->getXferMode() == XFER_LOAD)
	{
		m_riderEnterFrames.clear();
		for (UnsignedShort i = 0; i < count; ++i)
		{
			ObjectID id = INVALID_ID;
			UnsignedInt frame = 0;
			xfer->xferObjectID(&id);
			xfer->xferUnsignedInt(&frame);
			if (id != INVALID_ID)
				m_riderEnterFrames[id] = frame;
		}
	}
	else
	{
		for (std::map<ObjectID, UnsignedInt>::iterator it = m_riderEnterFrames.begin(); it != m_riderEnterFrames.end(); ++it)
		{
			ObjectID id = it->first;
			UnsignedInt frame = it->second;
			xfer->xferObjectID(&id);
			xfer->xferUnsignedInt(&frame);
		}
	}
}

//-------------------------------------------------------------------------------------------------
void RA3HealContain::loadPostProcess()
{
	RA3HordeGarrisonContain::loadPostProcess();
}
