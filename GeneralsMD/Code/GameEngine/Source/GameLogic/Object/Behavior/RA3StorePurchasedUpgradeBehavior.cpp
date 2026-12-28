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

// RA3StorePurchasedUpgradeBehavior.cpp -- Red Alert 3 1.12 (0x77D2A0, 0x7642B0,
// 0x77D3D0, 0x6E5610, 0xA87550) / CC3 1.9 (0x66E2F1, 0x5D0D8E, 0x6146E7,
// 0x607F97, 0x64D2EC, 0x7B9852) StorePurchasedUpgradeBehavior.

#include "PreRTS.h"

#include "Common/INI.h"
#include "Common/LogicSwitch.h"
#include "Common/RA3Player.h"
#include "Common/SageGame.h"
#include "Common/Xfer.h"
#include "GameLogic/Module/RA3StorePurchasedUpgradeBehavior.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3UpgradeTemplate.h"

namespace
{
Bool storePurchasedUpgradeActive()
{
	if (Sage::tiberiumGame())
	{
		const char *old = GGC_LOGIC_ENV("GGC_CC3_STORE_PURCHASED_UPGRADE_OLD");
		return !(old != nullptr && old[0] == '1');
	}
	const char *old = GGC_LOGIC_ENV("GGC_RA3_STORE_PURCHASED_UPGRADE_OLD");
	return !(old != nullptr && old[0] == '1');
}
}

//-------------------------------------------------------------------------------------------------
void RA3StorePurchasedUpgradeBehaviorModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	BehaviorModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "MaxPlayerUpgrades", INI::parseUnsignedInt, nullptr, offsetof(RA3StorePurchasedUpgradeBehaviorModuleData, m_maxPlayerUpgrades) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3StorePurchasedUpgradeBehavior::RA3StorePurchasedUpgradeBehavior(Thing *thing, const ModuleData *moduleData)
	: BehaviorModule(thing, moduleData)
{
}

//-------------------------------------------------------------------------------------------------
RA3StorePurchasedUpgradeBehavior::~RA3StorePurchasedUpgradeBehavior()
{
}

//-------------------------------------------------------------------------------------------------
RA3StorePurchasedUpgradeBehavior *RA3StorePurchasedUpgradeBehavior::of(const Object *obj)
{
	if (obj == nullptr || !storePurchasedUpgradeActive())
		return nullptr;
	for (BehaviorModule **m = obj->getBehaviorModules(); m != nullptr && *m != nullptr; ++m)
	{
		if (RA3StorePurchasedUpgradeBehavior *spu = dynamic_cast<RA3StorePurchasedUpgradeBehavior *>(*m))
			return spu;
	}
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
// CC3 1.9 0x5D0D8E / RA3 1.12 0x7642B0: true while stored player upgrades < MaxPlayerUpgrades.
Bool RA3StorePurchasedUpgradeBehavior::hasRoomForUpgrade() const
{
	return (UnsignedInt)m_storedUpgrades.size() < getRA3StorePurchasedUpgradeBehaviorModuleData()->m_maxPlayerUpgrades;
}

//-------------------------------------------------------------------------------------------------
// CC3 1.9 0x6146E7 / RA3 1.12 0x77D3D0: record completed player upgrade on this structure.
void RA3StorePurchasedUpgradeBehavior::recordPurchasedUpgrade(const RA3UpgradeTemplate *upgrade)
{
	if (upgrade == nullptr || upgrade->getUpgradeType() != RA3_UPGRADE_TYPE_PLAYER)
		return;
	if (!hasRoomForUpgrade())
		return;
	const AsciiString &name = upgrade->getUpgradeName();
	for (const AsciiString &existing : m_storedUpgrades)
	{
		if (existing == name)
			return;
	}
	m_storedUpgrades.push_back(name);
}

//-------------------------------------------------------------------------------------------------
// CC3 1.9 0x607F97 / RA3 1.12 0x6E5610: revoke stored player upgrades when structure dies or is sold/deleted.
void RA3StorePurchasedUpgradeBehavior::clearStoredUpgrades()
{
	if (m_storedUpgrades.empty())
		return;
	Object *obj = getObject();
	RA3Player *owner = obj != nullptr ? RA3Player::of(obj->getControllingPlayer()) : nullptr;
	if (owner != nullptr && TheRA3UpgradeCenter != nullptr)
	{
		for (const AsciiString &name : m_storedUpgrades)
		{
			if (const RA3UpgradeTemplate *upg = TheRA3UpgradeCenter->findUpgrade(name))
				owner->removeRA3Upgrade(upg);
		}
	}
	m_storedUpgrades.clear();
}

//-------------------------------------------------------------------------------------------------
void RA3StorePurchasedUpgradeBehavior::onDie(const DamageInfo * /*damageInfo*/)
{
	clearStoredUpgrades();
}

//-------------------------------------------------------------------------------------------------
void RA3StorePurchasedUpgradeBehavior::onDelete()
{
	clearStoredUpgrades();
	BehaviorModule::onDelete();
}

//-------------------------------------------------------------------------------------------------
void RA3StorePurchasedUpgradeBehavior::crc(Xfer *xfer)
{
	BehaviorModule::crc(xfer);
}

//-------------------------------------------------------------------------------------------------
// CC3 1.9 0x7B9852 / RA3 1.12 0xA87550: serialize stored upgrade template names.
void RA3StorePurchasedUpgradeBehavior::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	BehaviorModule::xfer(xfer);

	UnsignedShort count = (UnsignedShort)m_storedUpgrades.size();
	xfer->xferUnsignedShort(&count);
	if (xfer->getXferMode() == XFER_LOAD)
		m_storedUpgrades.resize(count);
	for (UnsignedShort i = 0; i < count; ++i)
		xfer->xferAsciiString(&m_storedUpgrades[i]);
}

//-------------------------------------------------------------------------------------------------
void RA3StorePurchasedUpgradeBehavior::loadPostProcess()
{
	BehaviorModule::loadPostProcess();
}
