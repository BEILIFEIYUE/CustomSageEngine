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

#include "GameLogic/RA3AIPlayer.h"
#include "GameLogic/Module/RA3CompositeStructureInfoModule.h"
#include "GameLogic/Module/RA3RepairUpdate.h"
#include "GameLogic/Module/RA3StructureSellUpdate.h"
#include "GameClient/InGameUI.h"
#include "Common/LogicSwitch.h"
#include "Common/AudioEventRTS.h"
#include "Common/BuildAssistant.h"
#include "Common/GameAudio.h"
#include "Common/GlobalData.h"
#include "Common/Money.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/RA3OriginalReplay.h"
#include "Common/RA3Player.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/SageEnums.h"	// (rules 4, E134: KindOf ACTIVATE_AFTER_UNPACK in the current game's table)
#include "Common/SageGame.h"
#include "GameLogic/RA3Object/RA3ObjectResourceInfo.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameClient/RA3Eva.h"
#include "GameClient/RA3VisualSettings6.h"
#include "GameLogic/AI.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/CreateModule.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/ProductionUpdate.h"
#include "GameLogic/Module/QueueProductionExitUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Module/SpawnBehavior.h"	// (the miner package 2, MR-12 / MR-12b: ra3WakeOnUnpack)
#include "GameLogic/Object.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/TerrainLogic.h"
#include <cmath>
#include <algorithm>
#include <string>
#include <utility>
#include <vector>
#include <cstdio>
#include <cstdlib>
#include "WWMath/DetMath.h"	// CustomSageEngine (M1): the logic's transcendental functions

// --- RA3RepairUpdate -----------------------------------------------------------------------------

RA3RepairUpdateModuleData::RA3RepairUpdateModuleData() : m_healPerSecond(10.0f), m_toggleable(TRUE)
{
	for (Real &p : m_costPercent)
		p = 50.0f;
}

void RA3RepairUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "HealPerSecond", INI::parseReal, nullptr, offsetof(RA3RepairUpdateModuleData, m_healPerSecond) },
		{ "CostPercent", RA3RepairUpdateModuleData::parseCostPercent, nullptr, offsetof(RA3RepairUpdateModuleData, m_costPercent) },
		{ "Toggleable", INI::parseBool, nullptr, offsetof(RA3RepairUpdateModuleData, m_toggleable) },
		{ "RepairableWhenDead", INI::parseBool, nullptr, offsetof(RA3RepairUpdateModuleData, m_repairableWhenDead) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

/// CostPercent = <pristine> <damaged> <really damaged> <rubble>
void RA3RepairUpdateModuleData::parseCostPercent(INI *ini, void * /*instance*/, void *store, const void * /*userData*/)
{
	Real *p = static_cast<Real *>(store);
	for (Int i = 0; i < 4; ++i)
		p[i] = INI::scanReal(ini->getNextToken());
}

/// The repair in the original's own steps (789CA0, 772480). CSE_RA3_REPAIR_STEPS_OLD=1, CSE_RA3_REPAIR_SPEED_OLD=1, Command & Conquer 3 and Kane's
/// Wrath: as before (RA3RepairUpdateOld.inl)
static Bool ownStepsOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_REPAIR_STEPS_OLD"), *speed = CSE_LOGIC_ENV("CSE_RA3_REPAIR_SPEED_OLD");
	return Sage::isRedAlert3Family() && RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1') && !(speed != nullptr && speed[0] == '1');
}

/// (6F5290, 772480, E1) nothing asks whether it is being sold: the sale is its death as it is ordered (7BC6E0), and the dead are not repaired.
/// CSE_RA3_REPAIR_SOLD_OLD=1, and where the sale is no death: one that is SOLD is not repaired
static Bool soldStopsIt(const Object *obj)
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_REPAIR_SOLD_OLD");
	const Bool asked = !ownStepsOn() || !RA3StructureSellUpdate::diesAtOrder() || (old != nullptr && old[0] == '1');
	return asked && obj->testStatus(OBJECT_STATUS_SOLD);
}

RA3RepairUpdate::RA3RepairUpdate( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData )
{
	m_active = FALSE;
	m_cost = 0;
	m_owed = 0;
	setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
}

RA3RepairUpdate::~RA3RepairUpdate()
{
}

RA3RepairUpdate *RA3RepairUpdate::of(const Object *obj)
{
	static const NameKeyType key = NAMEKEY("RA3RepairUpdate");
	return obj ? static_cast<RA3RepairUpdate *>(obj->findUpdateModule(key)) : nullptr;
}

//-------------------------------------------------------------------------------------------------
/// 0x602246 + 0x5C8043 (CC3 E2)
Bool RA3RepairUpdate::isRepairing() const
{
	if (m_active)
		return TRUE;
	if (!RA3CompositeStructureInfoModule::compositeHuskOn() || TheGameLogic == nullptr)
		return FALSE;
	if (const RA3CompositeStructureInfoModule *comp = RA3CompositeStructureInfoModule::of(getObject()))
	{
		for (ObjectID cid : comp->getChildren())
		{
			const Object *child = TheGameLogic->findObjectByID(cid);
			if (const RA3RepairUpdate *cr = child ? RA3RepairUpdate::of(child) : nullptr)
				if (cr->m_active)
					return TRUE;
		}
	}
	return FALSE;
}

/// 0x622260 + 0x5DAF8F (CC3 E2) / 0x789CA0 + 0x6F5290 (RA3 E2)
Bool RA3RepairUpdate::startFromHusk( Bool freeRepair, const Player *payer )
{
	Object *obj = getObject();
	if (obj == nullptr)
		return FALSE;

	Bool anyStarted = FALSE;
	if (RA3CompositeStructureInfoModule::compositeHuskOn() && TheGameLogic != nullptr)
	{
		if (const RA3CompositeStructureInfoModule *comp = RA3CompositeStructureInfoModule::of(obj))
		{
			for (ObjectID cid : comp->getChildren())
			{
				Object *child = TheGameLogic->findObjectByID(cid);
				if (child != nullptr && !child->isEffectivelyDead())
				{
					if (RA3RepairUpdate *cr = RA3RepairUpdate::of(child))
						if (cr->startFromHusk(freeRepair, payer))
							anyStarted = TRUE;
				}
			}
		}
	}

	const RA3RepairUpdateModuleData *d = getRA3RepairUpdateModuleData();
	BodyModuleInterface *body = obj->getBodyModule();
	Player *player = obj->getControllingPlayer();
	if (m_active || m_forbidden || body == nullptr || player == nullptr || soldStopsIt(obj) ||
	    RA3WeaponStatuses::isOn(obj, "USER_PARALYZED") || stepOf(*body) <= 0.0f)
		return anyStarted;

	const Bool wasDead = obj->isEffectivelyDead();
	if (wasDead && !(RA3CompositeStructureInfoModule::compositeHuskOn() && d->m_repairableWhenDead))
		return anyStarted;
	if (!wasDead && (body->getHealth() >= body->getMaxHealth() || (!ownStepsOn() && obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))))
		return anyStarted;

	const BodyDamageType state = body->getDamageState();
	const Real pct = d->m_costPercent[state == BODY_PRISTINE ? 0 : state == BODY_DAMAGED ? 1 : state == BODY_REALLYDAMAGED ? 2 : 3] / 100.0f;
	const Real buildCost = ownStepsOn() ? (Real)RA3ObjectResourceInfo::of(obj->getTemplate()).getBuildCost() : (Real)obj->getTemplate()->calcCostToBuild(player);
	const Real curFrac = (!wasDead && body->getMaxHealth() > 0.0f) ? std::min(std::max(body->getHealth() / body->getMaxHealth(), 0.0f), 1.0f) : 0.0f;
	m_cost = freeRepair ? 0 : (ownStepsOn() ? (Int)(pct * (1.0f - curFrac) * buildCost) : REAL_TO_INT_FLOOR(buildCost * pct));
	m_owed = 0.0f;
	m_pendingHeal = 0.0f;
	m_payer = (!freeRepair && payer != nullptr && payer != player) ? payer->getPlayerIndex() : -1;
	if (wasDead)
		RA3ObjectExtension::resurrectHusk(obj, 0);
	m_active = TRUE;
	obj->setStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_UNDERGOING_REPAIR));
	setWakeFrame(obj, UPDATE_SLEEP(1));
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/// The player's switch (orders 552 and 553)
const char *RA3RepairUpdate::toggle( const Player *payer )
{
	if (isRepairing())
	{
		if (!ownStepsOn() && !RA3CompositeStructureInfoModule::compositeHuskOn())
			return toggleOld();
		if (!getRA3RepairUpdateModuleData()->m_toggleable)
			return "it cannot be stopped";
		stop();
		return nullptr;
	}
	if (RA3CompositeStructureInfoModule::compositeHuskOn())
	{
		const Object *obj = getObject();
		if (RA3CompositeStructureInfoModule::of(obj) != nullptr ||
		    (obj != nullptr && obj->isEffectivelyDead() && getRA3RepairUpdateModuleData()->m_repairableWhenDead))
		{
			if (!startFromHusk(FALSE, payer))
				return "nothing to repair";
			if (TheEva && obj->getControllingPlayer())
				RA3Eva::get()->playRA3Of(obj->getTemplate(), "repairingOwner", obj->getControllingPlayer(), obj->getPosition());
			return nullptr;
		}
	}
	const char *refused = ownStepsOn() ? start() : toggleOld();
	if (refused == nullptr)
		m_payer = payer != nullptr && payer != getObject()->getControllingPlayer() ? payer->getPlayerIndex() : -1;
	return refused;
}

/// 73E6E0, 6F5290 (E1) / 60219B, 5DAF8F (CC3 E2): what start would say, without starting
Bool RA3RepairUpdate::canToggle() const
{
	const RA3RepairUpdateModuleData *d = getRA3RepairUpdateModuleData();
	if (isRepairing())
		return d->m_toggleable;
	const Object *obj = getObject();
	if (RA3CompositeStructureInfoModule::compositeHuskOn() && TheGameLogic != nullptr)
	{
		if (const RA3CompositeStructureInfoModule *comp = RA3CompositeStructureInfoModule::of(obj))
		{
			for (ObjectID cid : comp->getChildren())
			{
				const Object *child = TheGameLogic->findObjectByID(cid);
				if (child == nullptr || child->isEffectivelyDead())
					continue;
				const RA3RepairUpdate *cr = RA3RepairUpdate::of(child);
				const BodyModuleInterface *cb = child->getBodyModule();
				if (cr != nullptr && !cr->m_forbidden && cb != nullptr && !soldStopsIt(child) &&
				    cb->getHealth() < cb->getMaxHealth() && !RA3WeaponStatuses::isOn(child, "USER_PARALYZED"))
					return TRUE;
			}
		}
	}
	const BodyModuleInterface *body = obj->getBodyModule();
	const Bool allowDead = RA3CompositeStructureInfoModule::compositeHuskOn() && d->m_repairableWhenDead && d->m_toggleable;
	if (m_forbidden || body == nullptr || (obj->isEffectivelyDead() && !allowDead) || soldStopsIt(obj) || body->getHealth() >= body->getMaxHealth())
		return FALSE;
	return ownStepsOn() ? stepOf(*body) > 0.0f && !RA3WeaponStatuses::isOn(obj, "USER_PARALYZED") : !obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION);
}

/// (772480) the one who began it, or its owner
Player *RA3RepairUpdate::payingPlayer() const
{
	return m_payer >= 0 ? ThePlayerList->getNthPlayer(m_payer) : getObject()->getControllingPlayer();
}

/// 789CA0 with 6F5290 (E1), for one that lives: it has a body that is not whole, and is not USER_PARALYZED (73E6E0: nor forbidden, by a red alert).
/// Whether it still unpacks is not asked. Its price: the part of its cost that its health lacks, by the state it is in (6F52E0)
const char *RA3RepairUpdate::start()
{
	Object *obj = getObject();
	const Player *player = obj->getControllingPlayer();
	const BodyModuleInterface *body = obj->getBodyModule();
	if (m_forbidden)
		return "red alert";
	if (body == nullptr || player == nullptr || obj->isEffectivelyDead() || soldStopsIt(obj))
		return "nothing to repair";
	if (RA3WeaponStatuses::isOn(obj, "USER_PARALYZED"))
		return "paralyzed";
	if (stepOf(*body) <= 0.0f || body->getHealth() / body->getMaxHealth() >= 1.0f)
		return "not damaged";

	const BodyDamageType state = body->getDamageState();
	const Real percent = getRA3RepairUpdateModuleData()->m_costPercent[state == BODY_PRISTINE ? 0 : state == BODY_DAMAGED ? 1 : state == BODY_REALLYDAMAGED ? 2 : 3];
	const Real lacks = 1.0f - std::min(std::max(body->getHealth() / body->getMaxHealth(), 0.0f), 1.0f);
	m_cost = (Int)(percent / 100.0f * (lacks * (Real)RA3ObjectResourceInfo::of(obj->getTemplate()).getBuildCost()));
	m_owed = 0.0f;
	m_pendingHeal = 0.0f;
	m_active = TRUE;
	obj->setStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_UNDERGOING_REPAIR));		// (ours: the sign over it, 8946C0, asks the module)
	setWakeFrame(obj, UPDATE_SLEEP(1));
	if (TheEva)		// (the order's, 552)
		RA3Eva::get()->playRA3Of(obj->getTemplate(), "repairingOwner", player, obj->getPosition());
	return nullptr;
}

/// 6DABA0 (E1): the part of its health a frame gives back
Real RA3RepairUpdate::stepOf(const BodyModuleInterface &body) const
{
	const Real whole = body.getMaxHealth();
	return whole > 0.0f ? getRA3RepairUpdateModuleData()->m_healPerSecond / whole / LOGICFRAMES_PER_SECOND : 0.0f;
}

/// 78DBB0 -> 86BCD0 -> 758150 (E1): it stops as it goes to another player
void RA3RepairUpdate::onCapture(Player *oldOwner, Player *newOwner)
{
	if (isRepairing() && (ownStepsOn() || RA3CompositeStructureInfoModule::compositeHuskOn()) && oldOwner != newOwner)
		stop();
}

DisabledMaskType RA3RepairUpdate::getDisabledTypesToProcess() const
{
	if (TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game())
	{
		const char *v = CSE_LOGIC_ENV("CSE_RA3_REPAIR_SPEED_OLD");
		if (!(v && v[0] == '1'))
			return MAKE_DISABLED_MASK(DISABLED_UNDERPOWERED); // 0x0070E190: 0x40 (DISABLED_UNDERPOWERED only)
	}
	return DISABLEDMASK_ALL;
}

void RA3RepairUpdate::stop()
{
	m_active = FALSE;
	m_cost = 0;
	m_owed = 0;
	m_pendingHeal = 0.0f;
	getObject()->clearStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_UNDERGOING_REPAIR));
	if (RA3CompositeStructureInfoModule::compositeHuskOn() && TheGameLogic != nullptr)
	{
		if (const RA3CompositeStructureInfoModule *comp = RA3CompositeStructureInfoModule::of(getObject()))
		{
			for (ObjectID cid : comp->getChildren())
			{
				Object *child = TheGameLogic->findObjectByID(cid);
				if (RA3RepairUpdate *cr = child ? RA3RepairUpdate::of(child) : nullptr)
					cr->stop();
			}
		}
	}
}

//-------------------------------------------------------------------------------------------------
/// 772480 (E1), a frame of it: its part of the health, and of the price. The two add up till there is a whole dollar to pay; then so much is healed as
/// is paid for. Without the money nothing is healed, and what had added up is lost (as in the original). The frame that would make it whole heals its
/// part with less than a dollar owed, too
UpdateSleepTime RA3RepairUpdate::update()
{
	if (!ownStepsOn())
		return updateOld();
	if (!m_active)
		return UPDATE_SLEEP_FOREVER;
	Object *obj = getObject();
	BodyModuleInterface *body = obj->getBodyModule();
	Player *player = payingPlayer();
	if (body == nullptr || player == nullptr || obj->isEffectivelyDead() || soldStopsIt(obj) || m_forbidden)
	{
		stop();
		return UPDATE_SLEEP_FOREVER;
	}

	const Real has = body->getHealth() / body->getMaxHealth();
	const Real will = std::min(has + stepOf(*body), 1.0f);
	const Real part = will - has;
	Real heals = body->getMaxHealth() * part;
	const Real owed = (Real)m_cost * part + m_owed, waits = m_pendingHeal + heals;
	m_owed = owed;
	m_pendingHeal = waits;
	if (owed >= 1.0f)
	{
		const Int pays = (Int)owed;
		heals = (Real)((double)pays / (double)owed * (double)waits);
		m_owed = owed - (Real)pays;
		m_pendingHeal = waits - heals;
		if (player->getMoney()->countMoney() < (UnsignedInt)pays)
			return UPDATE_SLEEP_NONE;
		RA3Player::pay(player, pays, FALSE);
		if (RA3AIPlayer::yardPaysByAccount())		// (8878E0: neither 15 nor 21, the slush fund's, at once)
			RA3AIPlayer::notePayment(player, nullptr, FALSE, (UnsignedInt)pays);
	}
	else if (heals > 0.0f && will != 1.0f)
		return UPDATE_SLEEP_NONE;

	obj->attemptHealing(heals, obj);
	body->evaluateVisualCondition();
	if (body->getHealth() < body->getMaxHealth())		// (7580F0)
		return UPDATE_SLEEP_NONE;
	stop();
	return UPDATE_SLEEP_FOREVER;
}

void RA3RepairUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
	xfer->xferBool( &m_active );
	xfer->xferInt( &m_cost );
}

/** Xfer method
	* Version Info:
	* 1: Initial version: repairing, its price, what is owed
	* 2: whether a red alert forbids it
	* 3: the health that waits for a whole dollar
	* 4: who pays */
void RA3RepairUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 4;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	xfer->xferBool( &m_active );
	xfer->xferInt( &m_cost );
	xfer->xferReal( &m_owed );
	if (version >= 2)
		xfer->xferBool( &m_forbidden );
	if (version >= 3)
		xfer->xferReal( &m_pendingHeal );
	if (version >= 4)
		xfer->xferInt( &m_payer );
}

void RA3RepairUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}

//-------------------------------------------------------------------------------------------------
// CSE_RA3_REPAIR_STEPS_OLD=1, Command & Conquer 3 and Kane's Wrath
#include "RA3RepairUpdateOld.inl"
