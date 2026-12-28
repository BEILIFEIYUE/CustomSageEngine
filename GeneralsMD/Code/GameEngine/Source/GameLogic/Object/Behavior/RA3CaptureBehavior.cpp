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
// RA3CaptureBehavior.cpp -- Red Alert 3 1.12 CaptureBehavior
// (0x7DFC20 create, 0x6D4390 xfer, 0x7B1180 onCapture; CC3 1.9 0x66E2D9, 0x5BFCCD, 0x651997).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "Common/LogicSwitch.h"
#include "Common/Money.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/SageGame.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/RA3CaptureBehavior.h"
#include "GameLogic/Object.h"

#include <vector>

//-------------------------------------------------------------------------------------------------
void RA3CaptureBehaviorModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	BehaviorModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "GrantMoney", INI::parseUnsignedInt, nullptr, offsetof(RA3CaptureBehaviorModuleData, m_grantMoney) },
		{ "GrantMoneyOneTime", INI::parseBool, nullptr, offsetof(RA3CaptureBehaviorModuleData, m_grantMoneyOneTime) },
		{ "SlavedCaptureObject", INI::parseAsciiString, nullptr, offsetof(RA3CaptureBehaviorModuleData, m_slaved) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3CaptureBehavior::RA3CaptureBehavior(Thing *thing, const ModuleData *moduleData)
	: BehaviorModule(thing, moduleData), m_granted(FALSE)
{
}

//-------------------------------------------------------------------------------------------------
RA3CaptureBehavior::~RA3CaptureBehavior()
{
}

//-------------------------------------------------------------------------------------------------
RA3CaptureBehavior *RA3CaptureBehavior::of(const Object *obj)
{
	if (obj == nullptr)
		return nullptr;
	static const NameKeyType key = NAMEKEY("RA3CaptureBehavior");
	for (BehaviorModule **m = obj->getBehaviorModules(); m != nullptr && *m != nullptr; ++m)
		if ((*m)->getModuleNameKey() == key)
			return static_cast<RA3CaptureBehavior *>(*m);
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
Bool RA3CaptureBehavior::retailCaptureOrderOn()
{
	if (Sage::tiberiumGame())
	{
		const char *old = GGC_LOGIC_ENV("GGC_CC3_CAPTURE_BEHAVIOR_OLD");
		return !(old != nullptr && old[0] == '1');
	}
	const char *old = GGC_LOGIC_ENV("GGC_RA3_CAPTURE_BEHAVIOR_OLD");
	return !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/// 0x7B1180 (RA3 E2) / 0x651997 (CC3 E2): first defect live non-owned SlavedCaptureObject instances
/// to newOwner->getDefaultTeam(), then deposit GrantMoney (honoring GrantMoneyOneTime).
void RA3CaptureBehavior::onCapture(Player *oldOwner, Player *newOwner)
{
	const RA3CaptureBehaviorModuleData *d = getRA3CaptureBehaviorModuleData();
	if (!retailCaptureOrderOn())
	{
		if (newOwner == nullptr || newOwner == oldOwner || (ThePlayerList && newOwner == ThePlayerList->getNeutralPlayer()))
			return;
		if (d->m_grantMoney > 0 && !(d->m_grantMoneyOneTime && m_granted))
		{
			newOwner->getMoney()->deposit(d->m_grantMoney);
			m_granted = TRUE;
		}
		const ThingTemplate *slaved = d->m_slaved.isEmpty() ? nullptr : TheThingFactory->findTemplate(d->m_slaved);
		if (slaved == nullptr)
			return;
		std::vector<Object *> taken;
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
			if (o != getObject() && !o->isEffectivelyDead() && o->getTemplate()->isEquivalentTo(slaved) &&
			    o->getControllingPlayer() != newOwner)
				taken.push_back(o);
		for (Object *o : taken)
			o->setTeam(newOwner->getDefaultTeam());
		return;
	}

	if (newOwner != nullptr && d->m_slaved.isNotEmpty() && TheThingFactory != nullptr && TheGameLogic != nullptr)
	{
		if (const ThingTemplate *slaved = TheThingFactory->findTemplate(d->m_slaved))
		{
			std::vector<Object *> taken;
			for (Object *o = TheGameLogic->getFirstObject(); o != nullptr; o = o->getNextObject())
			{
				if (o != getObject() && !o->isEffectivelyDead() && !o->isDestroyed() &&
				    o->getTemplate()->isEquivalentTo(slaved) && o->getControllingPlayer() != newOwner)
				{
					taken.push_back(o);
				}
			}
			for (Object *o : taken)
				o->setTeam(newOwner->getDefaultTeam());
		}
	}

	if (newOwner != nullptr && newOwner != oldOwner &&
	    (ThePlayerList == nullptr || newOwner != ThePlayerList->getNeutralPlayer()) &&
	    d->m_grantMoney != 0 && (!m_granted || !d->m_grantMoneyOneTime))
	{
		newOwner->getMoney()->deposit(d->m_grantMoney);
		m_granted = TRUE;
	}
}

//-------------------------------------------------------------------------------------------------
void RA3CaptureBehavior::crc(Xfer *xfer)
{
	BehaviorModule::crc(xfer);
	xfer->xferBool(&m_granted);
}

//-------------------------------------------------------------------------------------------------
/// 0x6D4390 (RA3 E2) / 0x5BFCCD (CC3 E2): version 1, m_granted bool.
void RA3CaptureBehavior::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	BehaviorModule::xfer(xfer);
	xfer->xferBool(&m_granted);
}

//-------------------------------------------------------------------------------------------------
void RA3CaptureBehavior::loadPostProcess()
{
	BehaviorModule::loadPostProcess();
}
