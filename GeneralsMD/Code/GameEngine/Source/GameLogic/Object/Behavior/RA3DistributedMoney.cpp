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
// RA3DistributedMoney.cpp -- Red Alert 3 1.12 & Command & Conquer 3 1.9
// DistributedMoneyBehavior (RA3 0x7DFC80, 0x6E22B0, 0x6D4460, 0x6E2240,
// 0x84CB90, 0x8496B0, 0x849220, 0x8493A0, 0x844280; CC3 0x66E36F, 0x5CEEC5,
// 0x5BFE41, 0x5CEE76, 0x5CEF0A, 0x4A4474, 0x4A1F98, 0x4A1D3C, 0x49DEB3).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#define DEFINE_DEATH_NAMES

#include "Common/LogicSwitch.h"
#include "Common/Money.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/SageGame.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/RA3DistributedMoney.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <vector>

namespace
{
bool logTiberium()
{
	static const bool on = getenv("CSE_CC3_TIBERIUM") && getenv("CSE_CC3_TIBERIUM")[0] == '1';
	return on;
}

struct StorageEntry
{
	ObjectID id = INVALID_ID;
	UnsignedInt capacity = 0;
	UnsignedInt stored = 0;
};

struct PlayerDistributedLedger
{
	UnsignedInt distributedMoney = 0;
	UnsignedInt totalCapacity = 0;
	std::vector<StorageEntry> entries;
};

std::map<Int, PlayerDistributedLedger> s_ledgers;
Bool s_suppressWithdrawHook = FALSE;

void applyStorageVisualsAndStatus(Object *obj, UnsignedInt stored, UnsignedInt capacity)
{
	if (obj == nullptr || obj->isDestroyed())
		return;
	static const Int mc1 = ModelConditionFlags::getSingleBitFromName("MONEY_STORED_AMOUNT_1");
	static const Int mc2 = ModelConditionFlags::getSingleBitFromName("MONEY_STORED_AMOUNT_2");
	static const Int mc3 = ModelConditionFlags::getSingleBitFromName("MONEY_STORED_AMOUNT_3");
	static const Int mc4 = ModelConditionFlags::getSingleBitFromName("MONEY_STORED_AMOUNT_4");

	const char *thiefOld = CSE_LOGIC_ENV("CSE_CC3_TIBERIUM_THIEF_OLD");
	if (!(thiefOld != nullptr && thiefOld[0] == '1'))
		RA3WeaponStatuses::set(obj, "DOES_CONTAIN_TIBERIUM", stored > 0);

	const Int conds[4] = { mc1, mc2, mc3, mc4 };
	for (Int c : conds)
		if (c >= 0 && c < MODELCONDITION_COUNT)
			obj->clearModelConditionState((ModelConditionFlagType)c);

	if (stored > 0 && capacity > 0)
	{
		const double ratio = (double)stored / (double)capacity;
		Int pick = -1;
		if (ratio >= 1.0)
			pick = mc4;
		else if (ratio >= 0.75)
			pick = mc3;
		else if (ratio >= 0.5)
			pick = mc2;
		else if (ratio >= 0.25)
			pick = mc1;
		if (pick >= 0 && pick < MODELCONDITION_COUNT)
			obj->setModelConditionState((ModelConditionFlagType)pick);
	}
}

/// 0x844280 (RA3 E2) / 0x49DEB3 (CC3 E2): water-filling even split across entries sorted ascending by capacity:
/// share = min(e.capacity, ceil(rem / leftCount)).
void redistributePlayer(Int playerIndex, UnsignedInt pendingDeposit = 0)
{
	std::map<Int, PlayerDistributedLedger>::iterator it = s_ledgers.find(playerIndex);
	if (it == s_ledgers.end())
		return;
	PlayerDistributedLedger &L = it->second;
	if (L.distributedMoney > L.totalCapacity)
		L.distributedMoney = L.totalCapacity;
	if (ThePlayerList != nullptr)
	{
		if (Player *p = ThePlayerList->getNthPlayer(playerIndex))
		{
			const UnsignedInt cash = p->getMoney()->countMoney() + pendingDeposit;
			if (L.distributedMoney > cash)
				L.distributedMoney = cash;
		}
	}
	UnsignedInt rem = L.distributedMoney;
	UnsignedInt leftCount = (UnsignedInt)L.entries.size();
	for (StorageEntry &e : L.entries)
	{
		UnsignedInt share = leftCount > 0 ? (rem / leftCount + (rem % leftCount != 0 ? 1u : 0u)) : 0u;
		if (leftCount > 0)
			--leftCount;
		if (share >= e.capacity)
			share = e.capacity;
		rem -= share;
		e.stored = share;
		if (TheGameLogic != nullptr && e.id != INVALID_ID)
			applyStorageVisualsAndStatus(TheGameLogic->findObjectByID(e.id), share, e.capacity);
	}
}

/// 0x84CB90 / 0x840880 (RA3 E2) / 0x4A4474 (CC3 E2): register sorted ascending by capacity (upper_bound).
void registerInLedger(Player *player, ObjectID id, UnsignedInt capacity)
{
	if (player == nullptr || id == INVALID_ID)
		return;
	const Int idx = player->getPlayerIndex();
	PlayerDistributedLedger &L = s_ledgers[idx];
	for (const StorageEntry &e : L.entries)
		if (e.id == id)
			return;
	StorageEntry ne;
	ne.id = id;
	ne.capacity = capacity;
	ne.stored = 0;
	std::vector<StorageEntry>::iterator pos = std::upper_bound(
		L.entries.begin(), L.entries.end(), ne,
		[](const StorageEntry &a, const StorageEntry &b) { return a.capacity < b.capacity; });
	L.entries.insert(pos, ne);
	L.totalCapacity += capacity;
	redistributePlayer(idx);
}

/// 0x8496B0 (RA3 E2) / 0x4A1F98 (CC3 E2): unregister storage entry, clear visuals/status,
/// either redistribute (keepMoney=TRUE) or lose stored money (keepMoney=FALSE).
UnsignedInt unregisterFromLedger(Player *player, ObjectID id, Bool keepMoney, Bool withdrawPlayerCash)
{
	if (player == nullptr || id == INVALID_ID)
		return 0;
	const Int idx = player->getPlayerIndex();
	std::map<Int, PlayerDistributedLedger>::iterator lit = s_ledgers.find(idx);
	if (lit == s_ledgers.end())
		return 0;
	PlayerDistributedLedger &L = lit->second;
	for (std::vector<StorageEntry>::iterator it = L.entries.begin(); it != L.entries.end(); ++it)
	{
		if (it->id != id)
			continue;
		const UnsignedInt cap = it->capacity;
		const UnsignedInt had = it->stored;
		if (TheGameLogic != nullptr)
			applyStorageVisualsAndStatus(TheGameLogic->findObjectByID(id), 0, 0);
		L.entries.erase(it);
		L.totalCapacity = L.totalCapacity >= cap ? L.totalCapacity - cap : 0;
		if (had > 0)
		{
			if (keepMoney)
			{
				if (L.distributedMoney > L.totalCapacity)
					L.distributedMoney = L.totalCapacity;
				redistributePlayer(idx);
			}
			else
			{
				L.distributedMoney = L.distributedMoney >= had ? L.distributedMoney - had : 0;
				if (withdrawPlayerCash)
				{
					s_suppressWithdrawHook = TRUE;
					player->getMoney()->withdraw(had, FALSE);
					s_suppressWithdrawHook = FALSE;
				}
				redistributePlayer(idx);
			}
		}
		return had;
	}
	return 0;
}

struct OldStorages
{
	std::vector<RA3DistributedMoney *> list;
};

void collectOldStorage(Object *obj, void *userData)
{
	if (RA3DistributedMoney *s = RA3DistributedMoney::of(obj))
		static_cast<OldStorages *>(userData)->list.push_back(s);
}

std::vector<RA3DistributedMoney *> oldStoragesOf(Player *player)
{
	OldStorages s;
	if (player)
		player->iterateObjects(collectOldStorage, &s);
	return s.list;
}
} // namespace

//-------------------------------------------------------------------------------------------------
void RA3DistributedMoneyModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	BehaviorModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "Capacity", INI::parseUnsignedInt, nullptr, offsetof(RA3DistributedMoneyModuleData, m_capacity) },
		{ "OnDieSpawnPercentage", INI::parsePercentToReal, nullptr, offsetof(RA3DistributedMoneyModuleData, m_spill) },
		{ "RedistributeMoneyOnDeathType", INI::parseIndexList, TheDeathNames, offsetof(RA3DistributedMoneyModuleData, m_redistributeOn) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3DistributedMoney::RA3DistributedMoney(Thing *thing, const ModuleData *moduleData)
	: BehaviorModule(thing, moduleData),
	  m_storedOld(0),
	  m_spill(0),
	  m_gone(FALSE),
	  m_registered(FALSE),
	  m_needToRunOnBuildComplete(TRUE)
{
}

//-------------------------------------------------------------------------------------------------
RA3DistributedMoney::~RA3DistributedMoney()
{
}

//-------------------------------------------------------------------------------------------------
RA3DistributedMoney *RA3DistributedMoney::of(const Object *obj)
{
	if (obj == nullptr)
		return nullptr;
	static const NameKeyType key = NAMEKEY("RA3DistributedMoney");
	for (BehaviorModule **m = obj->getBehaviorModules(); m != nullptr && *m != nullptr; ++m)
		if ((*m)->getModuleNameKey() == key)
			return static_cast<RA3DistributedMoney *>(*m);
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
Bool RA3DistributedMoney::retailDistributedOn()
{
	if (Sage::tiberiumGame())
	{
		const char *old = CSE_LOGIC_ENV("CSE_CC3_DISTRIBUTED_MONEY_OLD");
		return !(old != nullptr && old[0] == '1');
	}
	const char *old = CSE_LOGIC_ENV("CSE_RA3_TIBERIUM_ECONOMY_OLD");
	return !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
void RA3DistributedMoney::ensureRegistered()
{
	if (!retailDistributedOn() || m_registered || m_gone)
		return;
	Object *obj = getObject();
	if (obj == nullptr || obj->isEffectivelyDead() ||
	    obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) || obj->testStatus(OBJECT_STATUS_SOLD))
		return;
	if (Player *p = obj->getControllingPlayer())
	{
		registerInLedger(p, obj->getID(), getRA3DistributedMoneyModuleData()->m_capacity);
		m_registered = TRUE;
		m_needToRunOnBuildComplete = FALSE;
	}
}

//-------------------------------------------------------------------------------------------------
/// 0x5CEEC5 (CC3 E2) / 0x6E22B0 (RA3 E2)
void RA3DistributedMoney::onBuildComplete()
{
	m_needToRunOnBuildComplete = FALSE;
	if (!retailDistributedOn())
		return;
	Object *obj = getObject();
	if (obj == nullptr || m_gone || m_registered)
		return;
	if (Player *p = obj->getControllingPlayer())
	{
		registerInLedger(p, obj->getID(), getRA3DistributedMoneyModuleData()->m_capacity);
		m_registered = TRUE;
		m_spill = 0;
	}
}

//-------------------------------------------------------------------------------------------------
/// 0x5BFE41 (CC3 E2) / 0x6D4460 (RA3 E2): transfer stored Tiberium from oldOwner to newOwner on capture.
void RA3DistributedMoney::onCapture(Player *oldOwner, Player *newOwner)
{
	if (!retailDistributedOn() || m_gone)
		return;
	Object *obj = getObject();
	if (obj == nullptr)
		return;
	UnsignedInt had = 0;
	if (m_registered && oldOwner != nullptr)
	{
		had = unregisterFromLedger(oldOwner, obj->getID(), FALSE, TRUE);
		m_registered = FALSE;
	}
	if (newOwner != nullptr && !obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))
	{
		registerInLedger(newOwner, obj->getID(), getRA3DistributedMoneyModuleData()->m_capacity);
		m_registered = TRUE;
		if (had > 0)
		{
			const UnsignedInt put = store(obj, had);
			if (put > 0)
				newOwner->getMoney()->deposit(put, FALSE, FALSE);
		}
	}
}

//-------------------------------------------------------------------------------------------------
void RA3DistributedMoney::onDelete()
{
	if (retailDistributedOn() && m_registered)
	{
		Object *obj = getObject();
		Player *p = obj ? obj->getControllingPlayer() : nullptr;
		const Bool sold = obj != nullptr && obj->testStatus(OBJECT_STATUS_SOLD) &&
			getRA3DistributedMoneyModuleData()->m_redistributeOn == DEATH_SUICIDED;
		unregisterFromLedger(p, obj ? obj->getID() : INVALID_ID, sold, FALSE);
		m_registered = FALSE;
	}
	BehaviorModule::onDelete();
}

//-------------------------------------------------------------------------------------------------
/// 0x849220 (RA3 E2): normal spending withdraws from distributed money FIRST, then undistributed cash.
void RA3DistributedMoney::onPlayerWithdraw(Int playerIndex, UnsignedInt amount)
{
	if (s_suppressWithdrawHook || amount == 0 || !retailDistributedOn())
		return;
	std::map<Int, PlayerDistributedLedger>::iterator it = s_ledgers.find(playerIndex);
	if (it == s_ledgers.end() || it->second.distributedMoney == 0)
		return;
	const UnsignedInt take = std::min(amount, it->second.distributedMoney);
	it->second.distributedMoney -= take;
	redistributePlayer(playerIndex);
}

//-------------------------------------------------------------------------------------------------
void RA3DistributedMoney::onSetStartingCash(Int playerIndex, UnsignedInt amount)
{
	if (!retailDistributedOn())
		return;
	std::map<Int, PlayerDistributedLedger>::iterator it = s_ledgers.find(playerIndex);
	if (it == s_ledgers.end())
		return;
	if (it->second.distributedMoney > amount)
	{
		it->second.distributedMoney = amount;
		redistributePlayer(playerIndex);
	}
}

//-------------------------------------------------------------------------------------------------
void RA3DistributedMoney::reset()
{
	s_ledgers.clear();
	s_suppressWithdrawHook = FALSE;
}

//-------------------------------------------------------------------------------------------------
void RA3DistributedMoney::xferAll(Xfer *xfer)
{
	const Bool loading = xfer->getXferMode() == XFER_LOAD;
	if (loading)
		s_ledgers.clear();
	UnsignedInt numPlayers = (UnsignedInt)s_ledgers.size();
	xfer->xferUnsignedInt(&numPlayers);
	if (loading)
	{
		for (UnsignedInt i = 0; i < numPlayers; ++i)
		{
			Int pIdx = 0;
			xfer->xferInt(&pIdx);
			PlayerDistributedLedger &L = s_ledgers[pIdx];
			xfer->xferUnsignedInt(&L.distributedMoney);
			xfer->xferUnsignedInt(&L.totalCapacity);
			UnsignedInt count = 0;
			xfer->xferUnsignedInt(&count);
			L.entries.resize(count);
			for (StorageEntry &e : L.entries)
			{
				xfer->xferObjectID(&e.id);
				xfer->xferUnsignedInt(&e.capacity);
				xfer->xferUnsignedInt(&e.stored);
			}
		}
	}
	else
	{
		for (std::map<Int, PlayerDistributedLedger>::iterator it = s_ledgers.begin(); it != s_ledgers.end(); ++it)
		{
			Int pIdx = it->first;
			xfer->xferInt(&pIdx);
			PlayerDistributedLedger &L = it->second;
			xfer->xferUnsignedInt(&L.distributedMoney);
			xfer->xferUnsignedInt(&L.totalCapacity);
			UnsignedInt count = (UnsignedInt)L.entries.size();
			xfer->xferUnsignedInt(&count);
			for (StorageEntry &e : L.entries)
			{
				xfer->xferObjectID(&e.id);
				xfer->xferUnsignedInt(&e.capacity);
				xfer->xferUnsignedInt(&e.stored);
			}
		}
	}
}

//-------------------------------------------------------------------------------------------------
Bool RA3DistributedMoney::keepsOld() const
{
	const Object *obj = getObject();
	return !m_gone && !obj->isEffectivelyDead() && !obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) &&
	       !obj->testStatus(OBJECT_STATUS_SOLD);
}

//-------------------------------------------------------------------------------------------------
void RA3DistributedMoney::syncContainTiberiumStatusOld()
{
	const char *old = CSE_LOGIC_ENV("CSE_CC3_TIBERIUM_THIEF_OLD");
	if (old != nullptr && old[0] == '1')
		return;
	RA3WeaponStatuses::set(getObject(), "DOES_CONTAIN_TIBERIUM", keepsOld() && m_storedOld > 0);
}

//-------------------------------------------------------------------------------------------------
void RA3DistributedMoney::clampToMoneyOld(Player *player)
{
	if (player == nullptr)
		return;
	std::vector<RA3DistributedMoney *> list = oldStoragesOf(player);
	UnsignedInt stored = 0;
	for (RA3DistributedMoney *s : list)
		if (s->keepsOld())
			stored += s->m_storedOld;
	const UnsignedInt money = player->getMoney()->countMoney();
	if (stored <= money)
		return;
	UnsignedInt excess = stored - money;
	for (std::vector<RA3DistributedMoney *>::reverse_iterator it = list.rbegin(); it != list.rend() && excess > 0; ++it)
	{
		if (!(*it)->keepsOld())
			continue;
		const UnsignedInt take = std::min(excess, (*it)->m_storedOld);
		(*it)->m_storedOld -= take;
		(*it)->syncContainTiberiumStatusOld();
		excess -= take;
	}
}

//-------------------------------------------------------------------------------------------------
void RA3DistributedMoney::totals(Player *player, UnsignedInt *stored, UnsignedInt *capacity)
{
	if (retailDistributedOn())
	{
		if (player != nullptr)
		{
			for (RA3DistributedMoney *s : oldStoragesOf(player))
				s->ensureRegistered();
			std::map<Int, PlayerDistributedLedger>::const_iterator it = s_ledgers.find(player->getPlayerIndex());
			if (it != s_ledgers.end())
			{
				if (stored)
					*stored = it->second.distributedMoney;
				if (capacity)
					*capacity = it->second.totalCapacity;
				return;
			}
		}
		if (stored)
			*stored = 0;
		if (capacity)
			*capacity = 0;
		return;
	}

	UnsignedInt st = 0, cap = 0;
	for (RA3DistributedMoney *s : oldStoragesOf(player))
		if (s->keepsOld())
		{
			st += s->m_storedOld;
			cap += s->getRA3DistributedMoneyModuleData()->m_capacity;
		}
	if (stored)
		*stored = st;
	if (capacity)
		*capacity = cap;
}

//-------------------------------------------------------------------------------------------------
UnsignedInt RA3DistributedMoney::store(Object *refinery, UnsignedInt value)
{
	RA3DistributedMoney *own = of(refinery);
	Player *player = refinery ? refinery->getControllingPlayer() : nullptr;
	if (own == nullptr || player == nullptr)
		return value;

	if (retailDistributedOn())
	{
		for (RA3DistributedMoney *s : oldStoragesOf(player))
			s->ensureRegistered();
		PlayerDistributedLedger &L = s_ledgers[player->getPlayerIndex()];
		const UnsignedInt room = L.totalCapacity > L.distributedMoney ? L.totalCapacity - L.distributedMoney : 0;
		const UnsignedInt put = std::min(value, room);
		if (put > 0)
		{
			L.distributedMoney += put;
			redistributePlayer(player->getPlayerIndex(), put);
		}
		return put;
	}

	clampToMoneyOld(player);
	std::vector<RA3DistributedMoney *> list = oldStoragesOf(player);
	std::stable_partition(list.begin(), list.end(), [own](RA3DistributedMoney *s) { return s == own; });
	UnsignedInt left = value;
	for (RA3DistributedMoney *s : list)
	{
		if (!s->keepsOld() || left == 0)
			continue;
		const UnsignedInt cap = s->getRA3DistributedMoneyModuleData()->m_capacity;
		const UnsignedInt room = cap > s->m_storedOld ? cap - s->m_storedOld : 0;
		const UnsignedInt put = std::min(room, left);
		s->m_storedOld += put;
		s->syncContainTiberiumStatusOld();
		left -= put;
	}
	if (logTiberium())
	{
		UnsignedInt stored = 0, capacity = 0;
		totals(player, &stored, &capacity);
		fprintf(stderr, "[cc3tiberium] frame %u %s %u: %u brought, %u kept (%u of %u kept in all)\n",
			TheGameLogic->getFrame(), refinery->getTemplate()->getName().str(), (unsigned)refinery->getID(),
			value, value - left, stored, capacity);
	}
	return value - left;
}

//-------------------------------------------------------------------------------------------------
UnsignedInt RA3DistributedMoney::stealFrom(Object *storage, UnsignedInt amount)
{
	RA3DistributedMoney *own = of(storage);
	Player *player = storage ? storage->getControllingPlayer() : nullptr;
	if (own == nullptr || player == nullptr || amount == 0)
		return 0;

	if (retailDistributedOn())
	{
		own->ensureRegistered();
		const UnsignedInt avail = own->getStored();
		const UnsignedInt taken = std::min(amount, avail);
		if (taken == 0)
			return 0;
		PlayerDistributedLedger &L = s_ledgers[player->getPlayerIndex()];
		L.distributedMoney = L.distributedMoney >= taken ? L.distributedMoney - taken : 0;
		s_suppressWithdrawHook = TRUE;
		player->getMoney()->withdraw(taken, FALSE);
		s_suppressWithdrawHook = FALSE;
		redistributePlayer(player->getPlayerIndex());
		return taken;
	}

	if (!own->keepsOld())
		return 0;
	clampToMoneyOld(player);
	const UnsignedInt taken = std::min(amount, own->m_storedOld);
	if (taken == 0)
	{
		own->syncContainTiberiumStatusOld();
		return 0;
	}
	own->m_storedOld -= taken;
	own->syncContainTiberiumStatusOld();
	player->getMoney()->withdraw(taken, FALSE);
	return taken;
}

//-------------------------------------------------------------------------------------------------
UnsignedInt RA3DistributedMoney::getStored() const
{
	if (retailDistributedOn())
	{
		const Object *obj = getObject();
		const Player *player = obj ? obj->getControllingPlayer() : nullptr;
		if (obj == nullptr || player == nullptr || m_gone)
			return 0;
		std::map<Int, PlayerDistributedLedger>::const_iterator it = s_ledgers.find(player->getPlayerIndex());
		if (it == s_ledgers.end())
			return 0;
		for (const StorageEntry &e : it->second.entries)
			if (e.id == obj->getID())
				return e.stored;
		return 0;
	}
	return m_storedOld;
}

//-------------------------------------------------------------------------------------------------
UnsignedInt RA3DistributedMoney::getSpill() const
{
	if (m_gone)
		return m_spill;
	return (UnsignedInt)floorf((Real)getStored() * getRA3DistributedMoneyModuleData()->m_spill);
}

//-------------------------------------------------------------------------------------------------
/// 0x5CEE76 (CC3 E2) / 0x6E2240 (RA3 E2)
void RA3DistributedMoney::onDie(const DamageInfo *damageInfo)
{
	if (m_gone)
		return;
	const RA3DistributedMoneyModuleData *d = getRA3DistributedMoneyModuleData();
	Player *player = getObject()->getControllingPlayer();
	const Bool sold = damageInfo && damageInfo->in.m_deathType == d->m_redistributeOn;

	if (retailDistributedOn())
	{
		UnsignedInt had = 0;
		if (m_registered && player != nullptr)
		{
			had = unregisterFromLedger(player, getObject()->getID(), sold, !sold);
			m_registered = FALSE;
		}
		m_spill = sold ? 0 : (UnsignedInt)floorf((Real)had * d->m_spill);
		m_gone = TRUE;
		return;
	}

	clampToMoneyOld(player);
	const UnsignedInt had = m_storedOld;
	m_spill = sold ? 0 : (UnsignedInt)floorf((Real)had * d->m_spill);
	m_gone = TRUE;
	m_storedOld = 0;
	syncContainTiberiumStatusOld();
	if (player == nullptr || had == 0)
		return;
	if (sold)
	{
		UnsignedInt left = had;
		for (RA3DistributedMoney *s : oldStoragesOf(player))
		{
			if (!s->keepsOld() || left == 0)
				continue;
			const UnsignedInt cap = s->getRA3DistributedMoneyModuleData()->m_capacity;
			const UnsignedInt put = std::min(cap > s->m_storedOld ? cap - s->m_storedOld : 0, left);
			s->m_storedOld += put;
			left -= put;
		}
	}
	else
	{
		player->getMoney()->withdraw(had, FALSE);
	}
}

//-------------------------------------------------------------------------------------------------
void RA3DistributedMoney::crc(Xfer *xfer)
{
	BehaviorModule::crc(xfer);
	UnsignedInt st = getStored();
	xfer->xferUnsignedInt(&st);
}

//-------------------------------------------------------------------------------------------------
/// 0x5CEF0A (CC3 E2)
void RA3DistributedMoney::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 2;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	BehaviorModule::xfer(xfer);
	xfer->xferUnsignedInt(&m_storedOld);
	xfer->xferUnsignedInt(&m_spill);
	xfer->xferBool(&m_gone);
	if (version >= 2)
	{
		xfer->xferBool(&m_registered);
		xfer->xferBool(&m_needToRunOnBuildComplete);
	}
}

//-------------------------------------------------------------------------------------------------
void RA3DistributedMoney::loadPostProcess()
{
	BehaviorModule::loadPostProcess();
}
